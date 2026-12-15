// Synthetic unit tests for FH2 Free-Roam Road Gameplay Systems:
//  1. Shared-core OpenWorldTrafficHost (spawning, stepping, physics promotion & collision, poses, rewind)
//  2. Physical Fh2HeadToHeadDuel (real drive::Vehicle + race::UnifiedSplineAiBrain, player vs rival win)
//  3. Shared freeroam::SkillTracker (HorizonFeats defaults, Extra Life, Skill Song 2x, perk +1x cap, 5.0 s bank)
//  4. Rewind snapshot capture & restore across all 3 systems.
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "drive/vehicle.h"
#include "runtime/driving_skill_input.h"
#include "runtime/open_world_h2h.h"
#include "runtime/open_world_traffic_host.h"
#include "traffic/config.h"
#include "traffic/gps.h"
#include "traffic/nav.h"
#include "traffic/roads.h"

namespace {

using Fh2HeadToHeadDuel = carview::OpenWorldHeadToHeadDuel;

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

void test_gps_route_lifecycle() {
  using Prompt = traffic::GpsPromptEvent::Kind;
  using Dest = traffic::GpsDestKind;
  traffic::NavMap map;
  map.keys = {"road_type"};
  map.values = {"a"};
  map.tags = {{0, 0}};
  map.nodes = {{.z = 0},
               {.z = 200},
               {.z = 400},
               {.x = 100, .z = 100},
               {.x = 100, .z = 300},
               {.x = 300, .z = 100},
               {.x = 300, .z = 200}};
  map.way_nodes = {0, 1, 1, 2, 0, 3, 4, 2, 5, 6};
  map.ways = {{2, 0, 1, 0}, {2, 2, 1, 0}, {4, 4, 1, 0}, {2, 8, 1, 0}};
  traffic::GpsSolver solver;
  solver.build(map);
  traffic::GpsNavigator gps(&solver);
  check(gps.set_destination(0, 375, Dest::kFestival, "Festival", 0, 25).kind == Prompt::kDestinationSet,
        "connected destination sets a route");
  check(gps.route().valid && std::abs(gps.route().total_length - 350.0) < 0.01,
        "A* takes the shorter path through the shared junction");

  check(gps.update(300, 150, 0, 25, 3.0).kind != Prompt::kRecalculating && gps.active(),
        "deviation onto a disconnected road keeps the previous guidance");
  check(gps.update(100, 150, 0, 25, 2.5).kind == Prompt::kRecalculating, "a connected deviation reroutes");
  check(gps.update(0, 200, 0, 25, 0.1).kind != Prompt::kRecalculating && !gps.route().points.empty() &&
            gps.route().points.front().x > 90,
        "the reroute cooldown suppresses an immediate second solve from another road");
  check(gps.update(100, 290, 0, 50, 0.1).kind != Prompt::kRecalculating,
        "continued driving on the new route does not recalculate again");
  check(gps.guidance().route_progress_m > 130.0 && std::isfinite(gps.guidance().dist_to_dest_m) &&
            gps.guidance().dist_to_dest_m > 0.0 && gps.guidance().dist_to_dest_m < gps.route().total_length,
        "one large move advances route progress and reduces remaining distance");

  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  check(!solver.solve(nan, 25, 0, 375).valid && !solver.solve(0, 25, inf, 375).valid,
        "non-finite start and destination do not produce routes");
  check(gps.update(0, 375, 0, 10, 0.1).kind == Prompt::kArrived && gps.guidance().arrived && !gps.active() &&
            !gps.route().valid && gps.guidance().dist_to_dest_m == 0.0,
        "arrival clears route and remaining distance");
  std::vector<std::array<double, 2>> remaining = {{0, 375}};
  gps.remaining_polyline(remaining);
  check(remaining.empty(), "arrival clears the remaining map polyline");
  check(gps.set_destination(0, 375, Dest::kFestival, "Festival", 0, 375).kind == Prompt::kDestinationSet &&
            gps.update(0, 375, 0, 0, 0.1).kind == Prompt::kArrived,
        "starting at the destination still completes arrival");
  check(gps.set_destination(0, 375, Dest::kFestival, "Festival", 0, 25).kind == Prompt::kDestinationSet &&
            gps.set_destination(300, 150, Dest::kGeneric, "Island", 0, 25).kind == Prompt::kDestinationCannotBeSet &&
            !gps.active() && !gps.route().valid,
        "a disconnected replacement clears the old route and reports failure");
  check(gps.set_destination(inf, 375, Dest::kFestival, "Invalid", 0, 25).kind == Prompt::kDestinationCannotBeSet &&
            !gps.active(),
        "a non-finite destination is rejected");
  solver.build({});
  check(gps.set_destination(0, 375, Dest::kFestival, "Empty", 0, 25).kind == Prompt::kDestinationCannotBeSet &&
            !gps.active() && !gps.route().valid,
        "empty graph rejects the destination with no retained route");
}

drive::CarParams make_test_car(double torque_scale = 420.0) {
  drive::CarParams p{};
  const double r = 0.32;
  p.wheel_centres = {drive::Vec3{-0.78, r, 1.30}, drive::Vec3{0.78, r, 1.30}, drive::Vec3{-0.79, r, -1.25},
                     drive::Vec3{0.79, r, -1.25}};
  p.tyre_radius = {r, r, r, r};
  p.centre_of_mass = {0.0, 0.50, 0.05};
  p.size = {1.84, 1.44, 4.40};
  p.mass = 1400.0;
  p.torque_scale = torque_scale;
  return p;
}

struct SyntheticRoadHarness {
  traffic::NavMap nav;
  traffic::Roads roads;
  traffic::TrafficConfig cfg;
  std::vector<freeroam::FestivalRacerSpec> roster;

  SyntheticRoadHarness() {
    nav.keys = {"road_type", "traffic_density"};
    nav.values = {"asphalt", "3"};
    nav.tags = {{0u, 0u}, {1u, 1u}};
    constexpr uint32_t kNodes = 101u;
    nav.nodes.reserve(kNodes);
    nav.way_nodes.reserve(kNodes);
    nav.node_ways.reserve(kNodes);
    for (uint32_t i = 0; i < kNodes; ++i) {
      traffic::NavNode nd{};
      nd.id = i + 1u;
      nd.x = 0.0f;
      nd.y = 0.0f;
      nd.z = -1000.0f + float(i) * 20.0f;
      nd.way_ref_first = i;
      nd.way_ref_count = 1u;
      nav.nodes.push_back(nd);
      nav.way_nodes.push_back(i);
      nav.node_ways.push_back({0u, i});
    }
    traffic::NavWay w{};
    w.node_first = 0u;
    w.node_count = kNodes;
    w.tag_first = 0u;
    w.tag_count = 2u;
    nav.ways.push_back(w);
    roads.build(nav);

    cfg.models = {{1001, 0, false, false}};
    traffic::DensityEntry te{};
    te.id = 3;
    te.min = 2.5;
    te.max = 4.5;
    te.speed_mph = 45.0;
    te.away_chance = 0.5;
    cfg.traffic[3] = te;
    traffic::DensityEntry fe{};
    fe.id = 3;
    fe.min = 1.5;
    fe.max = 3.0;
    fe.speed_mph = 55.0;
    fe.away_chance = 0.5;
    cfg.festival[3] = fe;
    cfg.min_traffic = 6;
    cfg.max_traffic = 12;
    cfg.initial_cars = 4;
    cfg.initial_max_cars = 6;
    cfg.initial_min_distance = 35.0;
    cfg.spawn_in = 220.0;
    cfg.spawn_out = 280.0;
    cfg.min_festival = 2;
    cfg.max_festival = 4;
    cfg.initial_festival_cars = 2;
    cfg.high_lod_distance = 45.0;

    roster = {
        {0, "LAM_Huracan_14", "LUCA ROSSI", "S1", 865, 1422.0},
        {0, "FER_458Italia_09", "CAMILLE LAURENT", "S1", 850, 1485.0},
    };
  }

  void configure_host(carview::OpenWorldTrafficHost& host, const drive::CarParams& car_p) const {
    carview::TrafficModelSlot tslot{};
    tslot.car_id = 1001;
    tslot.scene_asset_idx = 3u;
    tslot.media_name = "FOR_Fiesta_09";
    tslot.params = car_p;
    carview::TrafficModelSlot dslot{};
    dslot.car_id = 0;
    dslot.scene_asset_idx = 4u;
    dslot.media_name = "LAM_Huracan_14";
    dslot.params = car_p;
    host.clear_models();
    host.register_model(tslot);
    host.register_model(dslot);
    host.configure(&roads, &nav, cfg, roster, 2014u);
  }
};

void test_open_world_traffic_host_spawning_collision_and_outputs() {
  using namespace carview;

  const drive::FlatGround ground(0.0);
  const drive::CarParams car_p = make_test_car();
  SyntheticRoadHarness h;
  OpenWorldTrafficHost host;
  h.configure_host(host, car_p);
  check(host.configured(), "OpenWorldTrafficHost configured with synthetic road network");
  check(host.model_count() == 2u, "OpenWorldTrafficHost registers traffic and drivatar model slots");

  constexpr double kNoonSec = 14.0 * 3600.0;
  host.repopulate({0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, ground, kNoonSec);
  drive::Vehicle player(car_p);
  player.reset({0.0, 0.0, 0.0}, 0.0);
  player.settle_on_ground(ground);

  double sim_t = 0.0;
  for (int i = 0; i < 60; ++i) {
    sim_t += drive::Vehicle::kStep;
    (void)host.step(drive::Vehicle::kStep, sim_t, player, ground, {}, false, kNoonSec, false);
  }
  check(host.traffic_count() > 0u, "OpenWorldTrafficHost spawns open-world traffic cars");
  check(host.drivatar_count() > 0u, "OpenWorldTrafficHost spawns roaming Drivatars");

  std::vector<OpenWorldMapMarker> markers;
  std::vector<OpenWorldDrivatarTag> tags;
  std::vector<OpenWorldNearMissActor> actors;
  std::vector<GpuCarPose> poses;
  host.collect_minimap_markers(markers);
  host.collect_drivatar_tags(tags);
  host.collect_near_miss_actors(actors);
  host.append_gpu_poses(player.position(), kNoonSec, 1.0f, poses);
  check(markers.size() == host.traffic_count() + host.drivatar_count(),
        "minimap markers match active traffic+drivatars");
  check(tags.size() == host.drivatar_count(), "drivatar HUD tags match active drivatars");
  check(actors.size() == host.traffic_count() + host.drivatar_count(), "near-miss actors match active road agents");
  check(!poses.empty(), "append_gpu_poses emits GPU car poses for open-world traffic/drivatars");

  // Verify hidden drivatar filtering (used when a Drivatar is promoted into a physical H2H duel).
  if (!tags.empty()) {
    const uint32_t hid = tags.front().id;
    host.set_hidden_drivatar(int(hid));
    std::vector<OpenWorldDrivatarTag> filtered_tags;
    host.collect_drivatar_tags(filtered_tags);
    check(filtered_tags.size() + 1u == tags.size(), "set_hidden_drivatar hides active H2H drivatar from HUD tags");
    host.set_hidden_drivatar(-1);
  }

  // Physics body promotion & player collision impulse test: launch player into nearest traffic car.
  if (host.population() && !host.population()->cars().empty()) {
    const auto target = host.population()->cars().front();
    const double fx = std::sin(target.heading);
    const double fz = std::cos(target.heading);
    player.launch({target.position.x - fx * 6.0, 0.0, target.position.z - fz * 6.0}, target.heading,
                  std::max(30.0, target.speed + 22.0));
    double max_impulse = 0.0;
    size_t max_bodies = 0u;
    drive::Input full_gas{};
    full_gas.throttle = 1.0;
    for (int i = 0; i < 90; ++i) {
      sim_t += drive::Vehicle::kStep;
      player.step(full_gas, ground);
      const auto res = host.step(drive::Vehicle::kStep, sim_t, player, ground, {}, false, kNoonSec, false);
      max_bodies = std::max(max_bodies, host.physics_body_count());
      max_impulse = std::max(max_impulse, res.traffic_player_impulse);
      if (max_impulse > 500.0) break;
    }
    check(max_bodies > 0u, "nearby traffic car promotes into a 4-wheel drive::Vehicle physics body");
    check(max_impulse > 500.0, "high-speed impact with promoted traffic body imparts player collision impulse");
  }

  // Verify suppression cleanly clears all open-world traffic & Drivatars during scripted races.
  sim_t += drive::Vehicle::kStep;
  (void)host.step(drive::Vehicle::kStep, sim_t, player, ground, {}, false, kNoonSec, /*suppressed=*/true);
  check(host.traffic_count() == 0u && host.drivatar_count() == 0u && host.physics_body_count() == 0u,
        "suppressed=true clears active traffic, drivatars, and physics bodies");
}

void test_head_to_head_physical_duel() {
  using namespace carview;

  const drive::FlatGround ground(0.0);
  const drive::CarParams car_p = make_test_car(460.0);

  // Build straight road spline from z=0 to z=200.
  std::vector<std::array<float, 3>> route;
  for (int i = 0; i <= 20; ++i) {
    route.push_back({0.0f, 0.0f, float(i * 10)});
  }

  // Scenario A: Rival wins against stationary player.
  {
    Fh2HeadToHeadDuel duel;
    duel.start(car_p, {3.0, 0.0, 0.0}, 0.0, {0.0, 0.0, 200.0}, route, "CAMILLE LAURENT", 5000, 85);
    check(duel.active() && !duel.finished(), "H2H duel starts active and unfinished");
    check(duel.rival_vehicle() != nullptr, "H2H exposes physical rival drive::Vehicle pointer");
    check(duel.rival_name() == "CAMILLE LAURENT" && duel.stake_cr() == 5000, "H2H stores rival metadata");

    drive::Vehicle player(car_p);
    player.reset({-3.0, 0.0, 0.0}, 0.0);
    player.settle_on_ground(ground);

    double max_rival_speed = 0.0;
    for (int i = 0; i < 1800 && duel.active(); ++i) {  // up to 15 s
      duel.step(drive::Vehicle::kStep, ground, player);
      if (duel.rival_vehicle()) {
        max_rival_speed = std::max(max_rival_speed, std::fabs(duel.rival_vehicle()->speed()));
      }
    }
    check(max_rival_speed > 20.0, "physical H2H rival accelerates above 20 m/s under UnifiedSplineAiBrain");
    check(duel.rival_vehicle()->wheels()[2].omega > 40.0, "physical H2H rival wheels spin while driving");
    check(duel.finished() && !duel.active(), "H2H finishes when rival crosses finish arch");
    check(duel.rival_won() && duel.winner() == H2hWinner::kRival, "H2H detects rival victory");
    check(duel.player_lead_m() < -100.0, "H2H reports negative player lead (deficit) when player is behind");
  }

  // Scenario B: Fast player beats rival to finish arch.
  {
    Fh2HeadToHeadDuel duel;
    duel.start(car_p, {3.0, 0.0, 0.0}, 0.0, {0.0, 0.0, 200.0}, route, "ELENA RICCI", 7500, 30);

    drive::Vehicle player(car_p);
    player.launch({-3.0, 0.0, 20.0}, 0.0, 48.0);  // flying start for player
    drive::Input full_gas{};
    full_gas.throttle = 1.0;

    for (int i = 0; i < 1200 && duel.active(); ++i) {
      player.step(full_gas, ground);
      duel.step(drive::Vehicle::kStep, ground, player);
    }
    check(duel.finished() && !duel.active(), "H2H finishes when player crosses finish arch");
    check(duel.player_won() && duel.winner() == H2hWinner::kPlayer, "H2H detects player victory");
    check(duel.player_lead_m() > 10.0, "H2H reports positive player lead when player wins");
  }
}

void test_skill_tracker_base_skills() {
  const freeroam::SkillsData sd = freeroam::SkillsData::make_default(5.0);
  check(std::fabs(sd.bank_timeout - 5.0) < 1e-6 && sd.skill_def_count() >= 20u,
        "SkillsData::make_default populates HorizonFeats tables and 5.0 s bank timeout");

  auto make_in = [](double t, double dt = drive::Vehicle::kStep) {
    freeroam::SkillInput in{};
    in.dt = dt;
    in.time = t;
    in.wheels_on_ground = 4;
    return in;
  };

  // 1. Clean Speed (>100 mph over 450 m)
  {
    freeroam::SkillTracker tr(sd, 0.0, 0);
    bool got_speed = false;
    for (int i = 1; i <= 120; ++i) {
      auto in = make_in(double(i) * 0.1, 0.1);
      in.speed_ms = in.forward_speed_ms = 55.0;  // ~123 mph -> 5.5 m/step -> >450 m in 82 steps
      for (const auto& ev : tr.step(in))
        if (ev.kind == freeroam::SkillEvent::kSkillAwarded && ev.skill_id == "CleanSpeed") got_speed = true;
    }
    check(got_speed && tr.hud().chain_points > 0, "SkillTracker awards CleanSpeed above 100 mph");
  }

  // 2. Drift & E-Drift
  {
    freeroam::SkillTracker tr(sd, 0.0, 0);
    bool got_drift = false;
    for (int i = 1; i <= 25; ++i) {
      auto in = make_in(double(i) * 0.1, 0.1);
      in.speed_ms = 25.0;
      in.forward_speed_ms = 22.0;
      in.lateral_speed_ms = 10.0;  // ~24 deg slip
      (void)tr.step(in);
    }
    auto end_in = make_in(2.6, 0.1);
    end_in.speed_ms = end_in.forward_speed_ms = 22.0;
    for (const auto& ev : tr.step(end_in))
      if (ev.kind == freeroam::SkillEvent::kSkillAwarded && ev.skill_id == "Drift") got_drift = true;
    check(got_drift, "SkillTracker awards Drift on sustained slip angle");
  }

  // 3. Near Miss & Draft & Pass & Trading Paint
  {
    freeroam::SkillTracker tr(sd, 0.0, 0);
    auto nm = make_in(1.0, 0.1);
    nm.speed_ms = nm.forward_speed_ms = 32.0;  // ~71.5 mph
    nm.nearest_car_dist = 2.0;
    bool got_nm = false, got_draft = false, got_pass = false, got_paint = false;
    for (const auto& ev : tr.step(nm))
      if (ev.skill_id == "NearMiss") got_nm = true;
    check(got_nm, "SkillTracker awards NearMiss passing traffic closely at >50 mph");

    for (int i = 1; i <= 12; ++i) {
      auto dr = make_in(2.0 + double(i) * 0.1, 0.1);
      dr.speed_ms = dr.forward_speed_ms = 35.0;
      dr.draft_factor = 0.6;
      (void)tr.step(dr);
    }
    auto dr_end = make_in(3.3, 0.1);
    dr_end.speed_ms = dr_end.forward_speed_ms = 35.0;
    for (const auto& ev : tr.step(dr_end))
      if (ev.skill_id == "Draft") got_draft = true;
    check(got_draft, "SkillTracker awards Draft after trailing in slipstream");

    auto ps = make_in(5.0, 0.1);
    ps.speed_ms = ps.forward_speed_ms = 35.0;
    ps.passed_opponent = true;
    ps.pass_speed_diff_mph = 20.0;
    for (const auto& ev : tr.step(ps))
      if (ev.skill_id == "Pass") got_pass = true;
    check(got_pass, "SkillTracker awards Pass when overtaking cleanly");

    auto tp = make_in(7.0, 0.1);
    tp.speed_ms = tp.forward_speed_ms = 32.0;
    tp.nearest_car_dist = 2.0;
    tp.car_impact_ms = 2.5;
    for (const auto& ev : tr.step(tp))
      if (ev.skill_id == "TradingPaint") got_paint = true;
    check(got_paint, "SkillTracker awards TradingPaint on light side brush");
  }

  // 4. Air & Kangaroo (3 hops -> Kangaroo combo) + Destruction/Landscaping + Burnout/Donut
  {
    freeroam::SkillTracker tr(sd, 0.0, 0);
    bool got_air = false, got_kangaroo = false, got_wreck = false, got_land = false;
    double t = 1.0;
    for (int hop = 0; hop < 3; ++hop) {
      for (int i = 0; i < 5; ++i) {
        t += 0.1;
        auto in = make_in(t, 0.1);
        in.speed_ms = in.forward_speed_ms = 25.0;
        in.wheels_on_ground = 0;
        (void)tr.step(in);
      }
      t += 0.1;
      auto land = make_in(t, 0.1);
      land.speed_ms = land.forward_speed_ms = 25.0;
      for (const auto& ev : tr.step(land)) {
        if (ev.skill_id == "Air") got_air = true;
        if (ev.skill_id == "Kangaroo") got_kangaroo = true;
      }
    }
    check(got_air && got_kangaroo, "SkillTracker awards Air and 3-hop Kangaroo combo");

    auto sm = make_in(t + 0.2, 0.1);
    sm.speed_ms = sm.forward_speed_ms = 20.0;
    sm.smashed_count = 2;
    sm.smashed_types[0] = freeroam::SmashObjectType::kGeneric;
    sm.smashed_types[1] = freeroam::SmashObjectType::kFence;
    for (const auto& ev : tr.step(sm)) {
      if (ev.skill_id == "Destruction") got_wreck = true;
      if (ev.skill_id == "Landscaping") got_land = true;
    }
    check(got_wreck && got_land, "SkillTracker awards Destruction and Landscaping on smashables");
  }
}

void test_skill_eligibility_at_green_and_rewind() {
  using carview::driving_skills_eligible;
  check(!driving_skills_eligible(true, true, true, false, false), "Grid and countdown suppress skill sampling");
  check(!driving_skills_eligible(false, true, true, true, false), "Scripted driving suppresses skill sampling");
  check(!driving_skills_eligible(true, true, true, true, true), "Finished racers stop sampling skills");
  check(!driving_skills_eligible(true, false, false, false, false), "Locked career skills cannot score");
  check(driving_skills_eligible(true, true, true, true, false), "Player-controlled racing enables skills");
  check(driving_skills_eligible(true, true, false, false, false), "Player-controlled free roam enables skills");

  const auto data = freeroam::SkillsData::make_default(5.0);
  freeroam::SkillTracker tracker(data, 0.0, 0);
  carview::DrivingSkillSampling sampling;
  int near_misses = 0;
  bool draft = false;
  bool lucky_escape = false;
  auto step = [&](double time, double traffic_gap, double draft_factor, double lateral_speed = 0.0) {
    freeroam::SkillInput input{};
    input.time = time;
    input.dt = 0.1;
    input.speed_ms = 32.0;
    input.forward_speed_ms = lateral_speed == 0.0 ? 32.0 : 22.0;
    input.lateral_speed_ms = lateral_speed;
    input.draft_factor = draft_factor;
    input.nearest_car_dist = sampling.traffic_near_miss_gap(traffic_gap, data.near_miss.param_b);
    for (const auto& event : tracker.step(input)) {
      if (event.skill_id == "NearMiss") ++near_misses;
      if (event.skill_id == "Draft") draft = true;
      if (event.skill_id == "LuckyEscape") lucky_escape = true;
    }
  };

  for (int i = 1; i <= 12; ++i) step(i * 0.1, 2.0, 0.6);
  step(1.3, 10.0, 0.0);
  check(near_misses == 0 && !lucky_escape, "Existing proximity at green is ignored until separation");
  check(draft, "Drafting accrues during eligible race samples even with proximity suppressed");
  for (int i = 14; i <= 38; ++i) step(i * 0.1, 10.0, 0.0, 10.0);
  step(3.9, 10.0, 0.0);
  step(4.3, 2.0, 0.0);
  step(4.7, 2.0, 0.0);
  check(near_misses == 1 && lucky_escape, "A fresh near miss after drifting still earns Lucky Escape");

  const auto saved = tracker.capture_rewind();
  tracker.restore_rewind(saved);
  sampling.reset();
  step(4.8, 2.0, 0.0);
  step(5.3, 2.0, 0.0);
  check(near_misses == 1, "Rewinding into an existing close encounter does not duplicate its near miss");
  check(sampling.body_impact_speed(42, 10.0) == 0.0 && sampling.body_impact_speed(43, 6.0) == 6.0,
        "Resume discards a pre-existing body impact and detects a new one");
}

void test_skill_tracker_perks_extra_life_song_and_bank() {
  const freeroam::SkillsData sd = freeroam::SkillsData::make_default(5.0);
  freeroam::SkillTracker tr(sd, 0.0, 0);
  tr.set_max_multiplier_bonus(1.0f);  // 6.0x base cap
  for (int i = 0; i < 55; ++i) tr.award_custom("Drift", "DRIFT", 100, 1, 1.0 + double(i) * 0.05);
  check(std::fabs(tr.chain_multiplier() - 6.0f) < 1e-4f, "Perk +1x cap raises base multiplier to 6.0x");
  tr.set_skill_song_active(true);
  check(std::fabs(tr.effective_multiplier() - 12.0f) < 1e-4f, "Skill Song doubles 6.0x perk multiplier to 12.0x");

  // Light bump (< 12 m/s) does not consume Extra Life or break chain.
  const int pts_before = tr.hud().chain_points;
  freeroam::SkillInput bump{};
  bump.dt = 0.1;
  bump.time = 4.0;
  bump.wheels_on_ground = 4;
  bump.world_impact_ms = 8.5;
  bump.has_extra_life = true;
  (void)tr.step(bump);
  check(!tr.extra_life_used() && tr.hud().chain_points == pts_before, "Light bump does not consume Extra Life");

  // 1st hard crash (>= 12 m/s) with Extra Life emits kExtraLifeSaved and preserves chain.
  freeroam::SkillInput crash1 = bump;
  crash1.time = 4.2;
  crash1.world_impact_ms = 14.5;
  bool saved_ev = false;
  for (const auto& ev : tr.step(crash1))
    if (ev.kind == freeroam::SkillEvent::kExtraLifeSaved) saved_ev = true;
  check(saved_ev && tr.extra_life_used() && tr.hud().chain_points == pts_before,
        "1st hard crash absorbed by Extra Life perk");

  // 2nd hard crash breaks the chain.
  freeroam::SkillInput crash2 = crash1;
  crash2.time = 4.4;
  crash2.world_impact_ms = 15.0;
  bool lost_ev = false;
  for (const auto& ev : tr.step(crash2))
    if (ev.kind == freeroam::SkillEvent::kChainLost) lost_ev = true;
  check(lost_ev && tr.hud().chain_points == 0 && !tr.extra_life_used(), "2nd hard crash cancels chain cleanly");

  // Skill Song 2x idle banking after 5.0 s (base cap 5.0x -> 10.0x with Skill Song).
  freeroam::SkillTracker tr2(sd, 0.0, 0);
  tr2.set_max_multiplier_bonus(0.0f);
  for (int i = 0; i < 45; ++i) tr2.award_custom("CleanSpeed", "SPEED", 100, 1, 1.0 + double(i) * 0.02);
  check(std::fabs(tr2.chain_multiplier() - 5.0f) < 1e-4f, "Normal base multiplier caps at 5.0x");
  tr2.set_skill_song_active(true);
  int banked_pts = 0;
  bool banked = false;
  for (int i = 1; i <= 60; ++i) {
    freeroam::SkillInput idle{};
    idle.dt = 0.1;
    idle.time = 2.0 + double(i) * 0.1;
    idle.wheels_on_ground = 4;
    for (const auto& ev : tr2.step(idle)) {
      if (ev.kind == freeroam::SkillEvent::kChainBanked) {
        banked = true;
        banked_pts = ev.points;
      }
    }
    if (banked) break;
  }
  check(banked && banked_pts == 45000, "SkillTracker auto-banks at 5.0 s with Skill Song 10.0x (4500 * 10 = 45000)");
  check(tr2.hud().chain_points == 0, "Chain resets cleanly after banking");

  // Direct bank_now() banks immediately.
  tr2.award_custom("BonusBoard", "BONUS BOARD", 1000, 3, 20.0);
  const auto imm = tr2.bank_now(20.5);
  check(!imm.empty() && imm.front().kind == freeroam::SkillEvent::kChainBanked && tr2.hud().chain_points == 0,
        "bank_now() banks active chain immediately");
}

void test_rewind_snapshots_all_three_systems() {
  using namespace carview;

  const drive::FlatGround ground(0.0);
  const drive::CarParams car_p = make_test_car(450.0);

  // 1. OpenWorldTrafficHost rewind snapshot
  SyntheticRoadHarness h;
  OpenWorldTrafficHost host;
  h.configure_host(host, car_p);
  constexpr double kNoonSec = 14.0 * 3600.0;
  host.repopulate({0.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, ground, kNoonSec);
  drive::Vehicle rw_player(car_p);
  rw_player.reset({0.0, 0.0, 0.0}, 0.0);
  rw_player.settle_on_ground(ground);
  double sim_t = 0.0;
  for (int i = 0; i < 30; ++i) {
    sim_t += drive::Vehicle::kStep;
    (void)host.step(drive::Vehicle::kStep, sim_t, rw_player, ground, {}, false, kNoonSec, false);
  }
  const OpenWorldTrafficHost::RewindSnapshot host_snap = host.capture_rewind();
  check(host_snap.valid && host.traffic_count() > 0u, "OpenWorldTrafficHost captures valid rewind snapshot");
  const size_t saved_t_count = host.traffic_count();
  const size_t saved_d_count = host.drivatar_count();
  const double saved_t0_z = host.population()->cars().front().position.z;

  // Advance heavily so traffic cars move significantly before rewind.
  for (int i = 0; i < 180; ++i) {
    sim_t += drive::Vehicle::kStep;
    (void)host.step(drive::Vehicle::kStep, sim_t, rw_player, ground, {}, false, kNoonSec, false);
  }
  check(
      !host.population()->cars().empty() && std::fabs(host.population()->cars().front().position.z - saved_t0_z) > 2.0,
      "traffic advances significantly before rewind");
  host.restore_rewind(host_snap);
  check(host.traffic_count() == saved_t_count && host.drivatar_count() == saved_d_count,
        "OpenWorldTrafficHost::RewindSnapshot restores exact traffic and drivatar counts");
  check(
      !host.population()->cars().empty() && std::fabs(host.population()->cars().front().position.z - saved_t0_z) < 1e-9,
      "OpenWorldTrafficHost::RewindSnapshot restores traffic position exactly");

  // 2. Fh2HeadToHeadDuel snapshot
  Fh2HeadToHeadDuel duel;
  std::vector<std::array<float, 3>> route{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 160.0f}};
  duel.start(car_p, {2.0, 0.0, 0.0}, 0.0, {0.0, 0.0, 160.0}, route, "MATTEO CONTI", 5000, 75);
  drive::Vehicle player(car_p);
  player.reset({-2.0, 0.0, 0.0}, 0.0);
  for (int i = 0; i < 120; ++i) duel.step(drive::Vehicle::kStep, ground, player);
  const H2hSnapshot h2h_snap = duel.capture_snapshot();
  const double saved_rival_z = duel.rival_vehicle()->position().z;
  const double saved_elapsed = duel.elapsed_s();

  // Advance until rival wins
  for (int i = 0; i < 1800 && duel.active(); ++i) duel.step(drive::Vehicle::kStep, ground, player);
  check(duel.finished() && duel.rival_won(), "H2H finishes before rewind");

  duel.restore_snapshot(h2h_snap);
  check(duel.active() && !duel.finished() && duel.winner() == H2hWinner::kNone,
        "H2hSnapshot restores active unfinished duel from finished state");
  check(duel.rival_vehicle() != nullptr && std::fabs(duel.rival_vehicle()->position().z - saved_rival_z) < 1e-9 &&
            std::fabs(duel.elapsed_s() - saved_elapsed) < 1e-9,
        "H2hSnapshot restores physical rival vehicle pose and elapsed time exactly");
  // Confirm restored duel continues simulating cleanly
  for (int i = 0; i < 60; ++i) duel.step(drive::Vehicle::kStep, ground, player);
  check(duel.rival_vehicle()->position().z > saved_rival_z + 1.0,
        "H2H rival resumes driving cleanly after snapshot restore");

  // 3. Shared freeroam::SkillTracker rewind snapshot
  const freeroam::SkillsData sd = freeroam::SkillsData::make_default(5.0);
  freeroam::SkillTracker tr(sd, 0.0, 0);
  tr.set_max_multiplier_bonus(1.0f);
  tr.set_skill_song_active(true);
  tr.award_custom("Drift", "AWESOME DRIFT", 500, 3, 1.0);
  tr.award_custom("NearMiss", "NEAR MISS", 500, 1, 1.5);
  freeroam::SkillInput crash1{};
  crash1.dt = 0.1;
  crash1.time = 2.0;
  crash1.wheels_on_ground = 4;
  crash1.world_impact_ms = 13.5;
  crash1.has_extra_life = true;
  (void)tr.step(crash1);  // consumes Extra Life
  const auto sc_snap = tr.capture_rewind();

  // Break the chain after snapshot
  freeroam::SkillInput crash2 = crash1;
  crash2.time = 2.2;
  crash2.world_impact_ms = 15.0;
  (void)tr.step(crash2);
  check(tr.hud().chain_points == 0 && !tr.extra_life_used(), "2nd hard crash breaks chain before rewind");

  tr.restore_rewind(sc_snap);
  check(tr.hud().chain_points == 1000 && std::fabs(tr.chain_multiplier() - 1.1f) < 1e-4f && tr.extra_life_used() &&
            tr.skill_song_active() && std::fabs(tr.effective_multiplier() - 2.2f) < 1e-4f,
        "SkillTracker::RewindSnapshot restores score, multiplier, Extra Life, and Skill Song state");
}

}  // namespace

int main() {
  test_gps_route_lifecycle();
  test_open_world_traffic_host_spawning_collision_and_outputs();
  test_head_to_head_physical_duel();
  test_skill_tracker_base_skills();
  test_skill_eligibility_at_green_and_rewind();
  test_skill_tracker_perks_extra_life_song_and_bank();
  test_rewind_snapshots_all_three_systems();

  if (g_fail != 0) {
    std::fprintf(stderr, "fh2_road_gameplay_test: %d failure(s)\n", g_fail);
    return 1;
  }
  std::printf("fh2_road_gameplay_test: all checks passed\n");
  return 0;
}
