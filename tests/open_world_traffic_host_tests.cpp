// Unit tests for Pillar 3:
//  1. traffic::Roads dual FH1/FH2 `.nav` schema parsing (`traffic_density_name`,
//     node-level `oneway_forward`, `roundabout`, `give_way`, `no_give_way`,
//     `deadend`, `ai_disabled`, and `road_type="none"` exclusion).
//  2. Junction flag avoidance (`ai_disabled`, `deadend`), `give_way` / `no_give_way`
//     yielding, and smooth kinematic lateral body roll (`car.roll`).
//  3. Shared carview::OpenWorldTrafficHost: traffic + Drivatar spawning, physics
//     promotion near player, per-model `scene_asset_idx` & wheel poses, tunnel
//     headlamps, hidden Drivatar filtering, HUD/audio accessors, and rewind.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "drive/vehicle.h"
#include "freeroam/festival_ai.h"
#include "runtime/open_world_traffic_host.h"
#include "traffic/config.h"
#include "traffic/nav.h"
#include "traffic/population.h"
#include "traffic/roads.h"

namespace {

int g_failures = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

struct NavBuilder {
  traffic::NavMap map;

  uint32_t intern_key(const std::string& k) {
    for (uint32_t i = 0; i < map.keys.size(); ++i)
      if (map.keys[i] == k) return i;
    map.keys.push_back(k);
    return uint32_t(map.keys.size() - 1);
  }

  uint32_t intern_val(const std::string& v) {
    for (uint32_t i = 0; i < map.values.size(); ++i)
      if (map.values[i] == v) return i;
    map.values.push_back(v);
    return uint32_t(map.values.size() - 1);
  }

  uint32_t add_node(float x, float y, float z, const std::vector<std::pair<std::string, std::string>>& tags = {}) {
    traffic::NavNode n{};
    n.id = uint32_t(map.nodes.size());
    n.x = x;
    n.y = y;
    n.z = z;
    n.tag_first = uint32_t(map.tags.size());
    n.tag_count = uint32_t(tags.size());
    for (const auto& [k, v] : tags) map.tags.push_back({intern_key(k), intern_val(v)});
    map.nodes.push_back(n);
    return n.id;
  }

  uint32_t add_way(const std::vector<uint32_t>& nodes, const std::vector<std::pair<std::string, std::string>>& tags) {
    traffic::NavWay w{};
    w.node_first = uint32_t(map.way_nodes.size());
    w.node_count = uint32_t(nodes.size());
    for (uint32_t nid : nodes) map.way_nodes.push_back(nid);
    w.tag_first = uint32_t(map.tags.size());
    w.tag_count = uint32_t(tags.size());
    for (const auto& [k, v] : tags) map.tags.push_back({intern_key(k), intern_val(v)});
    map.ways.push_back(w);
    return uint32_t(map.ways.size() - 1);
  }
};

drive::CarParams make_car_params(double length_m, double radius_m) {
  drive::CarParams p{};
  p.wheel_centres = {drive::Vec3{-0.76, radius_m, length_m * 0.30}, drive::Vec3{0.76, radius_m, length_m * 0.30},
                     drive::Vec3{-0.76, radius_m, -length_m * 0.30}, drive::Vec3{0.76, radius_m, -length_m * 0.30}};
  p.tyre_radius = {radius_m, radius_m, radius_m, radius_m};
  p.centre_of_mass = {0.0, 0.50, 0.05};
  p.size = {1.82, 1.40, length_m};
  p.mass = 1420.0;
  return p;
}

class TunnelFlatGround final : public drive::Ground {
 public:
  explicit TunnelFlatGround(double roof_y) : roof_y_(roof_y) {}
  bool raycast(const drive::Vec3& o, const drive::Vec3& d, double max_d, drive::Hit& out) const override {
    if (d.y < -1e-6) {
      const double t = -o.y / d.y;
      if (t >= 0.0 && t <= max_d) {
        out = {t, {0.0, 1.0, 0.0}, 0};
        return true;
      }
    } else if (d.y > 1e-6 && roof_y_ > 0.0) {
      const double t = (roof_y_ - o.y) / d.y;
      if (t >= 0.0 && t <= max_d) {
        out = {t, {0.0, -1.0, 0.0}, 0};
        return true;
      }
    }
    return false;
  }

 private:
  double roof_y_ = 0.0;
};

class StackedRoadGround final : public drive::Ground {
 public:
  bool raycast(const drive::Vec3& origin, const drive::Vec3& dir, double max_distance, drive::Hit& hit) const override {
    if (dir.y >= 0.0) return false;
    const double height = origin.y >= 3.0 ? 3.0 : 0.0;
    const double distance = (height - origin.y) / dir.y;
    if (distance < 0.0 || distance > max_distance) return false;
    hit = {distance, {0.0, 1.0, 0.0}, 0};
    return true;
  }
};

void test_fh2_nav_schema_and_flags() {
  NavBuilder b;
  // Way 0: traffic_density_name="b", node-level oneway_forward on 2/3 nodes -> oneway=true
  const uint32_t n0 = b.add_node(0, 0, 0, {{"oneway_forward", "true"}, {"give_way", "true"}});
  const uint32_t n1 = b.add_node(0, 0, 50, {{"oneway_forward", "true"}, {"roundabout", "true"}});
  const uint32_t n2 = b.add_node(0, 0, 100, {{"no_give_way", "true"}});
  b.add_way({n0, n1, n2}, {{"road_type", "b"}, {"traffic_density_name", "b"}});

  // Way 1: traffic_density_name="freeway_large", way-level roundabout=true
  const uint32_t n3 = b.add_node(100, 0, 0, {{"deadend", "true"}});
  const uint32_t n4 = b.add_node(100, 0, 60, {{"ai_disabled", "true"}});
  b.add_way({n3, n4}, {{"road_type", "freeway"}, {"traffic_density_name", "freeway_large"}, {"roundabout", "true"}});

  // Way 2: road_type="none" (plaza/parking) with density_name="a" -> excluded from traffic & drivable
  const uint32_t n5 = b.add_node(200, 0, 0);
  const uint32_t n6 = b.add_node(200, 0, 40);
  b.add_way({n5, n6}, {{"road_type", "none"}, {"traffic_density_name", "a"}});

  // Way 3: traffic_density_name="open_world" -> density 0, not civilian traffic
  const uint32_t n7 = b.add_node(300, 0, 0);
  const uint32_t n8 = b.add_node(300, 0, 40);
  b.add_way({n7, n8}, {{"road_type", "a"}, {"traffic_density_name", "open_world"}});

  // Way 4: ai_disabled="true" way -> disabled=true, drivable=false
  const uint32_t n9 = b.add_node(400, 0, 0);
  const uint32_t n10 = b.add_node(400, 0, 40);
  b.add_way({n9, n10}, {{"road_type", "a"}, {"traffic_density_name", "freeway"}, {"ai_disabled", "true"}});

  traffic::Roads roads;
  roads.build(b.map);
  check(roads.roads().size() == 5u, "5 roads built from FH2 schema");
  if (roads.roads().size() != 5u) return;

  check(roads.roads()[0].density == 2 && roads.roads()[0].density_name == "b", "density_name 'b' maps to 2");
  check(roads.roads()[0].oneway, "majority node oneway_forward marks way oneway");
  check(roads.roads()[0].traffic && roads.roads()[0].drivable, "way 0 is drivable traffic road");
  check(roads.is_give_way(n0) && !roads.is_no_give_way(n0), "node 0 give_way flag parsed");
  check(roads.is_roundabout(n1), "node-level roundabout=true sets is_roundabout");
  check(roads.is_no_give_way(n2) && !roads.is_give_way(n2), "node 2 no_give_way flag parsed");

  check(roads.roads()[1].density == 4, "density_name 'freeway_large' maps to 4");
  check(roads.is_roundabout(n3) && roads.is_roundabout(n4), "way-level roundabout=true propagates to nodes");
  check(roads.is_deadend(n3), "node deadend flag parsed");
  check(roads.is_ai_disabled(n4), "node ai_disabled flag parsed");

  check(!roads.roads()[2].drivable && !roads.roads()[2].traffic, "road_type='none' excluded from drivable & traffic");
  check(roads.roads()[3].density == 0 && !roads.roads()[3].traffic && roads.roads()[3].drivable,
        "density_name='open_world' maps to density 0");
  check(roads.roads()[4].disabled && !roads.roads()[4].drivable && !roads.roads()[4].traffic,
        "way ai_disabled=true disables road");

  check(traffic::density_id_for_name("b_high") == 11, "b_high -> 11");
  check(traffic::density_id_for_name("b_large") == 16, "b_large -> 16");
  check(traffic::density_id_for_name("a") == 3, "a -> 3");
  check(traffic::density_id_for_name("a_high") == 5 && traffic::density_id_for_name("a_large") == 5,
        "a_high & a_large -> 5");
  check(traffic::density_id_for_name("freeway") == 9, "freeway -> 9");
  check(traffic::density_id_for_name("dirt") == 12 && traffic::density_id_for_name("festival") == 8,
        "dirt -> 12, festival -> 8");
  check(traffic::density_id_for_name("none") == 0 && traffic::density_id_for_name("shortcut") == 0,
        "none & shortcut -> 0");

  // nearest(traffic_only=true) must ignore road_type="none" and disabled ways.
  const auto hit_plaza = roads.nearest(200.0, 20.0, true, 30.0);
  check(hit_plaza.road < 0, "nearest(traffic_only=true) skips road_type='none'");
  const auto hit_disabled = roads.nearest(400.0, 20.0, true, 30.0);
  check(hit_disabled.road < 0, "nearest(traffic_only=true) skips ai_disabled way");
  const auto hit_valid = roads.nearest(0.0, 20.0, true, 30.0);
  check(hit_valid.road == 0, "nearest(traffic_only=true) hits valid FH2 traffic way");
}

void test_junction_flags_yield_and_roll() {
  // 1. Branch avoidance: junction at (0,0,100) has 3 outgoing branches:
  //    - straight +z to ai_disabled node (must be skipped)
  //    - right +x to deadend node (must be avoided when non-deadend exists)
  //    - left -x to clean continuation (must be picked by both Population and FestivalManager)
  NavBuilder b;
  const uint32_t j_start = b.add_node(0, 0, 0);
  const uint32_t j_mid = b.add_node(0, 0, 100);
  const uint32_t j_disabled = b.add_node(0, 0, 200, {{"ai_disabled", "true"}});
  const uint32_t j_dead = b.add_node(100, 0, 100, {{"deadend", "true"}});
  const uint32_t j_open = b.add_node(-100, 0, 100);
  const uint32_t j_open2 = b.add_node(-200, 0, 100);
  b.add_way({j_start, j_mid}, {{"road_type", "a"}, {"traffic_density_name", "a"}});          // road 0
  b.add_way({j_mid, j_disabled}, {{"road_type", "a"}, {"traffic_density_name", "a"}});       // road 1 (ai_disabled)
  b.add_way({j_mid, j_dead}, {{"road_type", "a"}, {"traffic_density_name", "a"}});           // road 2 (deadend)
  b.add_way({j_mid, j_open, j_open2}, {{"road_type", "b"}, {"traffic_density_name", "b"}});  // road 3 (valid)

  traffic::Roads roads;
  roads.build(b.map);
  check(roads.branch_is_ai_disabled(1, 0, 1), "branch_is_ai_disabled detects ai_disabled next node");
  check(roads.branch_is_deadend(2, 0, 1), "branch_is_deadend detects deadend branch");
  check(!roads.branch_is_deadend(3, 0, 1), "open branch is not deadend");

  traffic::TrafficConfig cfg;
  cfg.initial_cars = 0;
  traffic::DensityEntry de;
  de.id = 3;
  de.speed_mph = 35;
  cfg.traffic[3] = de;
  de.id = 2;
  de.speed_mph = 25;
  cfg.traffic[2] = de;
  cfg.models = {{101, 0, false, false}};
  traffic::Population pop(roads, cfg, 11);
  traffic::Car c{};
  c.model = 101;
  c.base_speed = c.speed = c.target = 14.0;
  pop.add(c, 0, 60.0, 1);

  double max_abs_roll = 0.0;
  for (int i = 0; i < 600; ++i) {
    pop.step(1.0 / 60.0, {0.0, 0.0, -200.0}, {0.0, 0.0, 0.0});
    if (!pop.cars().empty()) max_abs_roll = std::max(max_abs_roll, std::fabs(pop.cars()[0].roll));
  }
  check(!pop.cars().empty() && pop.cars()[0].road == 3,
        "traffic car skips ai_disabled & deadend branches and takes clean left turn onto road 3");
  check(!pop.cars().empty() && std::fabs(pop.cars()[0].base_speed - 10.0) < 0.01,
        "traffic follows the new road's speed profile after a junction");
  check(max_abs_roll > 0.01 && max_abs_roll <= 0.11, "kinematic traffic car exhibits smooth bounded lateral body roll");

  // 2. Give-way vs no-give-way node flag test on a straight crossing.
  auto run_junction_speed_test = [](bool give_way_flag, bool no_give_way_flag, bool force_cfg) {
    NavBuilder gb;
    std::vector<std::pair<std::string, std::string>> jtags;
    if (give_way_flag) jtags.emplace_back("give_way", "true");
    if (no_give_way_flag) jtags.emplace_back("no_give_way", "true");
    const uint32_t g0 = gb.add_node(0, 0, 0);
    const uint32_t gj = gb.add_node(0, 0, 100, jtags);
    const uint32_t g2 = gb.add_node(0, 0, 200);
    // One-way cross-arm entering `gj` keeps degree(gj) == 3 while ensuring the straight car
    // always continues straight onto `g2` (no 90-degree turn speed cap).
    const uint32_t gx0 = gb.add_node(-100, 0, 100, {{"oneway_forward", "true"}});
    gb.add_way({g0, gj, g2}, {{"road_type", "a"}, {"traffic_density_name", "a"}});
    gb.add_way({gx0, gj}, {{"road_type", "a"}, {"traffic_density_name", "a"}});
    traffic::Roads gr;
    gr.build(gb.map);
    traffic::TrafficConfig gc;
    gc.initial_cars = 0;
    gc.junction_force_give_way = force_cfg;
    gc.giveway_speed = 6.0;
    traffic::DensityEntry gde;
    gde.id = 3;
    gde.speed_mph = 45;
    gc.traffic[3] = gde;
    gc.models = {{101, 0, false, false}};
    traffic::Population gp(gr, gc, 3);
    traffic::Car car{};
    car.model = 101;
    car.base_speed = car.speed = car.target = 18.0;
    gp.add(car, 0, 75.0, 1);  // 25 m from junction
    gp.step(1.0 / 60.0, {0.0, 0.0, -250.0}, {0.0, 0.0, 0.0});
    return gp.cars().empty() ? 0.0 : gp.cars()[0].target;
  };
  const double tgt_gw = run_junction_speed_test(true, false, false);
  const double tgt_ngw = run_junction_speed_test(false, true, true);
  check(tgt_gw < 15.0, "give_way=true junction slows straight-approaching traffic toward giveway_speed");
  check(tgt_ngw > 17.0, "no_give_way=true junction bypasses forced give-way slowdown");
}

traffic::NavMap make_open_world_test_nav() {
  NavBuilder b;
  // Road 0: 800 m straight highway along +z (x = 0)
  std::vector<uint32_t> main_nodes;
  for (int i = 0; i <= 16; ++i) main_nodes.push_back(b.add_node(0.0f, 0.0f, float(i * 50)));
  b.add_way(main_nodes, {{"road_type", "a"}, {"traffic_density_name", "a"}});

  // Road 1: cross road along x at z = 300 meeting main_nodes[6]
  const uint32_t c0 = b.add_node(-300.0f, 0.0f, 300.0f);
  const uint32_t c1 = b.add_node(-150.0f, 0.0f, 300.0f);
  const uint32_t c2 = b.add_node(150.0f, 0.0f, 300.0f);
  const uint32_t c3 = b.add_node(300.0f, 0.0f, 300.0f);
  b.add_way({c0, c1, main_nodes[6], c2, c3}, {{"road_type", "b"}, {"traffic_density_name", "b"}});

  // Road 2: parallel connector road looping back at z = 500
  const uint32_t p0 = b.add_node(-150.0f, 0.0f, 500.0f);
  const uint32_t p1 = b.add_node(150.0f, 0.0f, 500.0f);
  b.add_way({c1, p0, main_nodes[10], p1, c2}, {{"road_type", "b"}, {"traffic_density_name", "b"}});
  return b.map;
}

traffic::TrafficConfig make_open_world_test_config() {
  traffic::TrafficConfig cfg;
  cfg.initial_cars = 4;
  cfg.initial_max_cars = 6;
  cfg.initial_festival_cars = 2;
  cfg.min_traffic = 6;
  cfg.max_traffic = 12;
  cfg.min_festival = 2;
  cfg.max_festival = 4;
  cfg.high_lod_distance = 30.0;
  cfg.models = {{101, 0, false, false}, {202, 0, false, false}};

  traffic::DensityEntry da;
  da.id = 3;
  da.min = 1.2;
  da.max = 2.0;
  da.speed_mph = 40.0;
  cfg.traffic[3] = da;
  cfg.festival[3] = da;

  traffic::DensityEntry db;
  db.id = 2;
  db.min = 1.0;
  db.max = 1.6;
  db.speed_mph = 35.0;
  cfg.traffic[2] = db;
  cfg.festival[2] = db;
  return cfg;
}

void test_open_world_traffic_host_pipeline() {
  const traffic::NavMap nav = make_open_world_test_nav();
  traffic::Roads roads;
  roads.build(nav);
  const traffic::TrafficConfig cfg = make_open_world_test_config();
  const std::vector<freeroam::FestivalRacerSpec> roster = {
      {202, "racer_coupe", "ALEX RIVA", "S1", 840, 1460.0},
      {202, "racer_coupe", "CLAIRE VAL", "A", 760, 1420.0},
  };

  carview::OpenWorldTrafficHost host;
  host.configure(&roads, &nav, cfg, roster, 42);

  carview::TrafficModelSlot slot_sedan{};
  slot_sedan.car_id = 101;
  slot_sedan.scene_asset_idx = 3;
  slot_sedan.media_name = "city_sedan";
  slot_sedan.params = make_car_params(4.3, 0.32);
  slot_sedan.oem_paints = {{0.85f, 0.85f, 0.88f}};
  slot_sedan.wheel_centres_body = {
      {{-0.76f, 0.32f, 1.29f}, {0.76f, 0.32f, 1.29f}, {-0.76f, 0.32f, -1.29f}, {0.76f, 0.32f, -1.29f}}};
  slot_sedan.wheel_radius = 0.32f;
  slot_sedan.has_wheel_centres = true;
  host.register_model(slot_sedan);

  carview::TrafficModelSlot slot_coupe{};
  slot_coupe.car_id = 202;
  slot_coupe.scene_asset_idx = 7;
  slot_coupe.media_name = "racer_coupe";
  slot_coupe.params = make_car_params(4.5, 0.35);
  slot_coupe.oem_paints = {{0.90f, 0.14f, 0.12f}};
  slot_coupe.wheel_centres_body = {
      {{-0.82f, 0.35f, 1.38f}, {0.82f, 0.35f, 1.38f}, {-0.82f, 0.35f, -1.38f}, {0.82f, 0.35f, -1.38f}}};
  slot_coupe.wheel_radius = 0.35f;
  slot_coupe.has_wheel_centres = true;
  host.register_model(slot_coupe);

  const drive::FlatGround flat;
  const double noon_sec = 12.0 * 3600.0;
  const double night_sec = 22.0 * 3600.0;

  host.repopulate({2.2, 0.0, 200.0}, {0.0, 0.0, 1.0}, flat, noon_sec);
  check(host.traffic_count() >= 2u, "repopulate spawns initial traffic on FH2-schema road graph");
  check(host.drivatar_count() >= 1u, "repopulate spawns roaming Festival Drivatars");

  // Add a traffic car 18 m ahead of player so it promotes to full 4-wheel drive::Vehicle physics.
  traffic::Car near_car{};
  near_car.model = 101;
  near_car.base_speed = near_car.speed = near_car.target = 14.0;
  host.population_mut()->add(near_car, 0, 218.0, 1);

  drive::Vehicle player(make_car_params(4.4, 0.33));
  player.launch({2.2, 0.0, 200.0}, 0.0, 16.0);

  double sim_t = 0.0;
  bool promoted_seen = false;
  for (int i = 0; i < 120; ++i) {
    drive::Input in{};
    in.throttle = 0.25;
    player.step(in, flat);
    sim_t += drive::Vehicle::kStep;
    host.step(drive::Vehicle::kStep, sim_t, player, flat, {}, false, night_sec, false);
    if (host.physics_body_count() >= 1u) promoted_seen = true;
  }
  check(promoted_seen && host.physics_body_count() >= 1u,
        "nearby traffic car promotes to full 4-wheel drive::Vehicle physics body");

  std::vector<carview::GpuCarPose> poses;
  host.append_gpu_poses(player.position(), night_sec, 0.5f, poses);
  check(poses.size() >= 3u, "append_gpu_poses emits traffic and Drivatar GPU poses");
  std::set<size_t> asset_indices;
  bool any_spinning = false;
  bool any_headlamps = false;
  for (const auto& p : poses) {
    asset_indices.insert(p.asset_index);
    if (std::fabs(p.wheels[0].spin_rad) > 0.05f && std::fabs(p.wheels[0].omega_rad_s) > 1.0f) any_spinning = true;
    if (p.headlights_on) any_headlamps = true;
  }
  check(asset_indices.count(3u) > 0 && asset_indices.count(7u) > 0,
        "append_gpu_poses preserves distinct per-model scene_asset_idx values");
  check(any_spinning, "emitted GPU poses have non-zero spinning wheel pose & omega");
  check(any_headlamps, "nighttime step activates per-car headlamps");

  // Hidden Drivatar filtering.
  const uint32_t first_driv_id = host.festival()->cars().front().id;
  host.set_hidden_drivatar(int(first_driv_id));
  std::vector<carview::OpenWorldDrivatarTag> tags;
  host.collect_drivatar_tags(tags);
  bool found_hidden = false;
  for (const auto& t : tags)
    if (t.id == first_driv_id) found_hidden = true;
  check(!found_hidden, "set_hidden_drivatar hides matching roaming Drivatar from tags");
  host.set_hidden_drivatar(-1);

  std::vector<carview::OpenWorldMapMarker> markers;
  host.collect_minimap_markers(markers);
  check(markers.size() == host.traffic_count() + host.drivatar_count(), "minimap markers match active actors");

  std::vector<carview::OpenWorldNearMissActor> nm_actors;
  host.collect_near_miss_actors(nm_actors);
  check(nm_actors.size() == host.traffic_count() + host.drivatar_count(), "near-miss actors match active actors");

  const auto doppler = host.compute_doppler_passby(player.position(), player.velocity());
  check(doppler.nearest_dist_m < 1e9, "Doppler pass-by evaluates nearby traffic/Drivatars");

  // Tunnel roof probe turns headlamps on even at noon.
  TunnelFlatGround tunnel_ground(6.0);
  host.repopulate({2.2, 0.0, 200.0}, {0.0, 0.0, 1.0}, tunnel_ground, noon_sec);
  std::vector<carview::GpuCarPose> tunnel_poses;
  host.append_gpu_poses({2.2, 0.0, 200.0}, noon_sec, 1.0f, tunnel_poses);
  bool tunnel_lit = false;
  for (const auto& tp : tunnel_poses)
    if (tp.headlights_on) tunnel_lit = true;
  check(tunnel_lit, "35 m upward tunnel roof probe turns on daytime headlamps");
}

void test_open_world_traffic_host_rewind_and_suppression() {
  const traffic::NavMap nav = make_open_world_test_nav();
  traffic::Roads roads;
  roads.build(nav);
  const traffic::TrafficConfig cfg = make_open_world_test_config();
  const std::vector<freeroam::FestivalRacerSpec> roster = {{202, "racer_coupe", "MARCO", "A", 780, 1450.0}};

  carview::OpenWorldTrafficHost host;
  host.configure(&roads, &nav, cfg, roster, 99);
  carview::TrafficModelSlot slot{};
  slot.car_id = 101;
  slot.scene_asset_idx = 5;
  slot.media_name = "city_sedan";
  slot.params = make_car_params(4.3, 0.32);
  host.register_model(slot);
  slot.car_id = 202;
  slot.scene_asset_idx = 6;
  slot.media_name = "racer_coupe";
  host.register_model(slot);

  const drive::FlatGround flat;
  const double noon_sec = 12.0 * 3600.0;
  host.repopulate({2.2, 0.0, 200.0}, {0.0, 0.0, 1.0}, flat, noon_sec);

  drive::Vehicle player(make_car_params(4.4, 0.33));
  player.launch({2.2, 0.0, 200.0}, 0.0, 12.0);
  double sim_t = 0.0;
  for (int i = 0; i < 30; ++i) {
    player.step({}, flat);
    sim_t += drive::Vehicle::kStep;
    host.step(drive::Vehicle::kStep, sim_t, player, flat, {}, false, noon_sec, false);
  }

  const auto snap = host.capture_rewind();
  check(snap.valid, "capture_rewind returns valid snapshot");
  const size_t saved_t_count = host.traffic_count();
  const size_t saved_d_count = host.drivatar_count();
  const traffic::P3 saved_pos0 = host.population()->cars().front().position;

  for (int i = 0; i < 90; ++i) {
    player.step({}, flat);
    sim_t += drive::Vehicle::kStep;
    host.step(drive::Vehicle::kStep, sim_t, player, flat, {}, false, noon_sec, false);
  }
  const traffic::P3 moved_pos0 = host.population()->cars().front().position;
  check(std::hypot(moved_pos0.x - saved_pos0.x, moved_pos0.z - saved_pos0.z) > 2.0,
        "traffic advances measurably after snapshot");

  host.restore_rewind(snap);
  check(host.traffic_count() == saved_t_count && host.drivatar_count() == saved_d_count,
        "restore_rewind restores exact traffic & Drivatar counts");
  const traffic::P3 restored_pos0 = host.population()->cars().front().position;
  check(std::hypot(restored_pos0.x - saved_pos0.x, restored_pos0.z - saved_pos0.z) < 1e-6,
        "restore_rewind restores exact car world position");

  host.step(drive::Vehicle::kStep, sim_t, player, flat, {}, false, noon_sec, true);
  check(host.traffic_count() == 0u && host.drivatar_count() == 0u && host.physics_body_count() == 0u,
        "suppressed step cleanly clears active traffic, Drivatars, and physics bodies");
  host.step(drive::Vehicle::kStep, sim_t + 1.0, player, flat, {&player}, false, noon_sec, true);
  std::vector<carview::OpenWorldMapMarker> markers;
  std::vector<carview::OpenWorldDrivatarTag> tags;
  host.collect_minimap_markers(markers);
  host.collect_drivatar_tags(tags);
  check(markers.empty() && tags.empty(), "traffic and Drivatar HUD actors stay absent during a race or garage visit");

  host.step(drive::Vehicle::kStep, sim_t + 1.1, player, flat, {}, false, noon_sec);
  check(host.traffic_count() >= 2u && host.drivatar_count() >= 1u, "return to freeroam runs both initial spawn passes");

  const drive::Vec3 destination{2.2, 0.0, 730.0};
  const StackedRoadGround stacked_road;
  host.repopulate(destination, {0.0, 0.0, 1.0}, stacked_road, noon_sec);
  check(host.traffic_count() >= 2u && host.drivatar_count() >= 1u, "fast travel repopulates at the destination");
  host.collect_minimap_markers(markers);
  for (const auto& marker : markers) {
    const double gap = std::hypot(marker.world_x - destination.x, marker.world_z - destination.z);
    check(gap >= 40.0 && gap <= cfg.spawn_in + 5.0, "fast-travel actors spawn in the destination road annulus");
  }
  for (const auto& car : host.population()->cars())
    check(std::fabs(car.position.y) < 0.01, "civilian traffic stays on the lower road deck");
  for (const auto& car : host.festival()->cars())
    check(std::fabs(car.position.y) < 0.01, "roaming Drivatars stay on the lower road deck");
}

void test_traffic_wheel_sync_and_drivatar_avoidance() {
  const traffic::NavMap nav = make_open_world_test_nav();
  traffic::Roads roads;
  roads.build(nav);

  traffic::TrafficConfig cfg = make_open_world_test_config();
  cfg.initial_cars = 0;
  cfg.high_lod_distance = 55.0;
  cfg.initial_festival_cars = 1;
  cfg.max_festival = 1;
  cfg.fade_in_time = 0.05;
  cfg.models = {{901, 0, false, false}};

  carview::OpenWorldTrafficHost host;
  carview::TrafficModelSlot van{};
  van.car_id = 901;
  van.scene_asset_idx = 2;
  van.media_name = "FOR_Transit_11";
  van.params = make_car_params(4.4, 0.33);  // deliberately mismatched sedan params
  van.wheel_centres_body = {
      {{-0.96f, 0.39f, 1.88f}, {0.96f, 0.39f, 1.88f}, {-0.96f, 0.39f, -1.88f}, {0.96f, 0.39f, -1.88f}}};
  van.wheel_radius = 0.39f;
  van.has_wheel_centres = true;
  host.register_model(van);

  std::vector<freeroam::FestivalRacerSpec> roster{
      {0, "FOR_Transit_11", "LUCA ROSSI", "B", 650, 1500.0},
  };
  host.configure(&roads, &nav, cfg, roster, 4242u);

  const drive::FlatGround flat;
  const double noon_sec = 12.0 * 3600.0;
  drive::Vehicle player(make_car_params(4.4, 0.33));
  player.launch({2.2, 0.0, 150.0}, 0.0, 0.0);

  // Add a van traffic car directly inside physics promotion range.
  traffic::Car tc{};
  tc.model = 901;
  tc.base_speed = tc.speed = tc.target = 12.0;
  const_cast<traffic::Population*>(host.population())->add(tc, 0, 175.0, 1);
  host.step(drive::Vehicle::kStep, drive::Vehicle::kStep, player, flat, {}, false, noon_sec, false);
  host.step(drive::Vehicle::kStep, 2.0 * drive::Vehicle::kStep, player, flat, {}, false, noon_sec, false);

  std::vector<carview::GpuCarPose> poses;
  host.append_gpu_poses(player.position(), noon_sec, 1.0f, poses);
  check(!poses.empty(), "promoted van produces GPU pose");
  if (!poses.empty()) {
    const auto& p0 = poses.front();
    check(std::fabs(p0.wheels[0].local_centre[0] - (-0.96f)) < 0.05f &&
              std::fabs(p0.wheels[0].local_centre[2] - 1.88f) < 0.05f && std::fabs(p0.wheels[0].radius - 0.39f) < 0.02f,
          "promoted physics traffic body preserves exact .carbin wheel hub & radius alignment");
  }
}

void test_barrier_avoidance() {
  class TransverseWallGround final : public drive::Ground {
   public:
    bool raycast(const drive::Vec3& o, const drive::Vec3& d, double max_d, drive::Hit& out) const override {
      if (d.z > 1e-6 && o.z < 12.0) {
        const double t = (12.0 - o.z) / d.z;
        if (t >= 0.0 && t <= max_d) {
          out = {t, {0.0, 0.0, -1.0}, 4};
          return true;
        }
      }
      return false;
    }
  };
  TransverseWallGround wall;
  const traffic::ScopedWallGround guard(&wall);
  double dist = 0.0;
  check(traffic::lane_blocked_by_barrier({0.0, 0.0, 0.0}, 0.0, 1.0, 20.0, &dist) && std::fabs(dist - 12.0) < 1e-3,
        "transverse .fiz barrier ahead is detected");
  check(!traffic::lane_blocked_by_barrier({0.0, 0.0, 0.0}, 1.0, 0.0, 20.0, &dist),
        "parallel lateral direction is not flagged as a transverse barrier");
  traffic::Road r{};
  r.oneway = false;
  r.points = {{0.0, 0.0, 0.0}, {0.0, 0.0, 25.0}};
  check(traffic::road_branch_blocked_by_barrier(r, 0, 1, 30.0), "blocked junction branch is detected");
  traffic::Car c{};
  c.road = 0;
  c.dir = 1;
  c.position = {0.0, 0.0, 5.0};
  c.speed = 6.0;
  double tgt = 12.0;
  bool ebrake = false;
  traffic::apply_traffic_barrier_avoidance(c, r, 0.0, 1.0, tgt, ebrake);
  check(c.dir == -1 && ebrake && tgt == 0.0, "traffic car turns around cleanly before ramming closed barrier");
}

}  // namespace

int main() {
  test_fh2_nav_schema_and_flags();
  test_junction_flags_yield_and_roll();
  test_open_world_traffic_host_pipeline();
  test_open_world_traffic_host_rewind_and_suppression();
  test_traffic_wheel_sync_and_drivatar_avoidance();
  test_barrier_avoidance();
  if (g_failures > 0) {
    std::fprintf(stderr, "open_world_traffic_host_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("open_world_traffic_host_tests: ALL PASS\n");
  return 0;
}
