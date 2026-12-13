#pragma once

#include <algorithm>
#include <cstdio>
#include <map>
#include <vector>

#include "drive/mesh_ground.h"
#include "fh1data/collision.h"
#include "games/fh2/fh2_progression.h"
#include "games/fh2/fh2_session.h"
#include "race/reset_rules.h"
#include "race/route_grid_builder.h"
#include "shift/catalog/sqlite_columns.h"
#include "shift/vfs/vfs.h"
#include "world/collision.h"
#include "world/open_world_async_streamer.h"
#include "world/world_decoded_batch_cache.h"

namespace fh2_test {

// D'oro at 16.4 race seconds. The previous visual window is still on screen while the next one builds.
inline bool check_streamed_road(const shift::vfs::VirtualFileSystem& vfs) {
  world::OpenWorldBackend backend;
  if (!backend.open_from_vfs(vfs, world::make_fh2_anthem_manifest(), 8847.51, -6589.75, 500)) return false;
  backend.set_active_route(4251);
  world::OpenWorldStreamSnapshot snapshot;
  if (!backend.gather_stream_snapshot_async(9134.983, -6933.762, 500, snapshot) || !snapshot.ground) return false;
  const drive::Vec3 above{9264.41, 55.10, -6981.02};
  std::vector<std::array<float, 3>> vertices;
  auto collect_batch = [&](const world::WorldVisualBatch& b) {
    if (above.x < b.aabb_min[0] || above.x > b.aabb_max[0] || above.z < b.aabb_min[2] || above.z > b.aabb_max[2])
      return;
    for (const auto index : b.indices) vertices.push_back(b.vertices.at(index).pos);
  };
  for (const auto& g : snapshot.cached_batch_groups) {
    if (g)
      for (const auto& b : g->batches) collect_batch(b);
  }
  for (const auto& b : snapshot.visual_batches) collect_batch(b);
  if (vertices.empty()) return false;
  drive::MeshGround visual(std::move(vertices));
  drive::Hit drawn{}, physical{};
  return snapshot.ground->raycast(above, {0, -1, 0}, 4, physical) && visual.raycast(above, {0, -1, 0}, 4, drawn) &&
         std::abs(physical.distance - drawn.distance) < 0.1;
}

// At this D'oro sample a top-down query finds the tunnel ceiling almost seven metres above the road.
inline bool check_tunnel_surface(const shift::vfs::VirtualFileSystem& vfs, const shift::vfs::StreamingZipArchive& bin) {
  race::AiLineFile line;
  std::vector<uint8_t> data;
  fh1::FizTile tile;
  std::string error;
  if (!race::load_owt_route(vfs, 4251, "Anthem", "Ribbon_00", {}, line, &error) || !bin.read_member("332.fiz", data) ||
      !fh1::parse_fiz(data, tile, &error))
    return false;
  const auto it =
      std::ranges::find_if(line.points, [](const auto& p) { return std::hypot(p.x - 10209.22, p.z + 7608.72) < 0.1; });
  if (it == line.points.end()) return false;
  std::vector<std::array<float, 3>> vertices;
  for (const auto& t : tile.triangles) {
    if (!(t.word & 0x8000) || !(t.flags & 8)) continue;
    for (auto index : t.v) vertices.push_back(tile.vertices.at(index));
  }
  drive::MeshGround mesh(std::move(vertices));
  double height = it->y;
  drive::Hit roof;
  if (!mesh.raycast({it->x, 2000, it->z}, {0, -1, 0}, 4000, roof) || 2000 - roof.distance < height + 6) return false;
  return world::road_ground_height(mesh, it->x, it->z, height, height) && std::abs(height - it->y) < 0.05;
}

inline bool check_recovery_settings(const shift::vfs::VirtualFileSystem& vfs) {
  shift::vfs::StreamingZipArchive zip;
  std::string error;
  std::vector<uint8_t> data;
  if (!zip.open(vfs, "media/gametunablesettings.zip", &error)) return false;
  const auto read = [&](const std::string& name) {
    if (!vfs.read_file("media/gametunablesettings/" + name, data) && !zip.read_member(name, data)) return std::string{};
    return std::string(data.begin(), data.end());
  };
  race::HandOfGodReset reset;
  std::map<std::string, double> registry;
  return race::parse_hand_of_god_reset(read("GameTunableSettings.ini"), reset, &error) &&
         reset.missed_checkpoint_time == 2 &&
         race::parse_global_registry(read("GlobalRegistry.xml"), registry, &error) &&
         registry["WrongWay/MinSpeedToShowIndicator"] == 4.4704 && registry["WrongWay/MinTimeBeforeActivation"] == 2;
}

// Mounted opening start and waypoint. The first bend in the live trace lies west of the start.
inline bool check_opening_direction(shift::games::fh2::Fh2NavigationSystem& nav) {
  const auto route = [&](traffic::GpsRouting mode) {
    nav.set_gps_destination(6084.03, -5939.193, traffic::GpsDestKind::kFestival, "Festival", 9466.825, -7882.693, mode);
    const auto& path = nav.gps_navigator().route();
    if (!path.valid || path.points.size() < 2) return 0.0;
    std::printf("  Festival route %.1f m, first segment X %.2f to %.2f\n", path.total_length, path.points[0].x,
                path.points[1].x);
    return path.points[1].x - path.points[0].x;
  };
  return route(traffic::GpsRouting::kInitialExperience) < 0 && route(traffic::GpsRouting::kNormal) > 0;
}

// Stationary after Dâ€™oro. The mounted festival_autoshow target was 5.5 km away
// on the original HUD even though the direct distance was only 4.29 km.
inline bool check_festival_distance(shift::games::fh2::Fh2NavigationSystem& nav) {
  const traffic::P3 player{10098.5, 3.3486, -7761.4062};
  nav.set_gps_destination(6176, -6024, traffic::GpsDestKind::kAutoshow, "Autoshow", player.x, player.z);
  const auto& gps = nav.gps_navigator();
  const double distance = gps.remaining_distance(player);
  std::printf("  GPS to festival autoshow: %.1f m\n", distance);
  nav.clear_gps();
  return distance >= 5450 && distance < 5550 && gps.remaining_distance(player) == 0;
}

// The four offline eighth-place credit deltas were observed in separate
// Lavender races. Finish XP excludes skill and clean-driving components.
inline bool check_destination_awards(const shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& state) {
  if (!check_recovery_settings(vfs)) return false;
  auto session = std::make_unique<shift::games::fh2::Fh2OpenWorldSession>();
  if (!session->init(vfs, state) || !check_opening_direction(session->navigation()) ||
      !check_festival_distance(session->navigation()))
    return false;
  const auto& catalog = session->catalog();
  shift::games::fh2::Fh2ProgressionSystem driver;
  driver.init(catalog);
  if (driver.add_xp(9999, false).new_level != 1 || driver.add_xp(1, false).new_level != 2 ||
      driver.add_xp(10000, false).new_level != 3 || catalog.levels.driver_level_for_xp(9980000) != 999)
    return false;
  struct Expected {
    int event, credits, finish_xp, start_seconds;
    bool point_to_point;
  };
  constexpr Expected observed[] = {{217, 4469, 8100, 63000, false},
                                   {240, 2458, 4500, 64800, true},
                                   {223, 2936, 5400, 52200, true},
                                   {5, 2635, 4500, 31440, true}};
  const auto& series = catalog.championships;
  const auto it = std::ranges::find(series, 1, &shift::games::fh2::Fh2ChampionshipDef::destination_event_set_id);
  if (it == series.end()) return false;
  for (const auto& expected : observed) {
    shift::games::fh2::Fh2ChampionshipSession championship;
    if (!championship.start(*it, nullptr, {}, nullptr, nullptr, expected.event)) return false;
    const auto* stage = championship.current_stage();
    const auto& triggers = catalog.event_triggers;
    const auto trigger = std::ranges::find(triggers, expected.event, &shift::games::fh2::Fh2EventTriggerDef::event_id);
    if (!stage || stage->point_to_point != expected.point_to_point || trigger == triggers.end() ||
        trigger->tod_start_s != expected.start_seconds)
      return false;
    const auto award = championship.complete_current_stage(8, {}, 1, 1, nullptr, 35);
    std::printf("  event %d P8: %lld CR and %d finish XP\n", expected.event, (long long)award.credits, award.xp);
    if (award.credits != expected.credits || award.xp != expected.finish_xp) return false;
  }
  auto& progress = session->progression();
  const auto before = progress.credits();
  progress.add_xp(2000, false);
  if (!session->championship().start(*it, nullptr, {}, &vfs, nullptr, 217)) return false;
  const auto paid = session->complete_championship_stage(8, {}, 35);
  const auto after = before + 4469 + 2500;
  if (paid.credits != after - before || progress.credits() != after || progress.driver_level() != 2) return false;
  session->championship().suspend();
  if (!session->save()) return false;
  auto resumed = std::make_unique<shift::games::fh2::Fh2OpenWorldSession>();
  if (!resumed->init(vfs, state)) return false;
  auto& loaded = resumed->progression();
  if (loaded.driver_xp() != 10100 || loaded.driver_level() != 2 || loaded.credits() != after ||
      loaded.add_xp(1, false).levels_gained != 0 || loaded.credits() != after)
    return false;

  // A retry discards race XP but keeps tokens. Two partial thousands count together on the next attempt.
  auto& attempt = resumed->championship();
  if (!attempt.start(*it, nullptr, {}, &vfs, nullptr, 217)) return false;
  const int tokens = loaded.skill_points();
  const auto abandoned = loaded.bank_skill_chain(20000, 1, false, true);
  attempt.cancel();
  if (abandoned.xp_awarded || loaded.skill_points() != tokens + 1 || loaded.driver_xp() != 10101) return false;
  if (!attempt.start(*it, nullptr, {}, &vfs, nullptr, 217)) return false;
  const auto first = loaded.bank_skill_chain(9500, 1, false, true);
  const auto second = loaded.bank_skill_chain(10500, 1, false, true);
  if (first.xp_awarded || second.xp_awarded || loaded.driver_xp() != 10101 || loaded.credits() != after) return false;
  const auto retry = resumed->complete_championship_stage(8, {}, 25, first.banked_points + second.banked_points);
  return retry.xp == 8100 + 3000 && loaded.driver_xp() == 21201 && loaded.driver_level() == 3 &&
         retry.credits == 3535 + 2500 && loaded.credits() == after + retry.credits &&
         loaded.skill_points() == tokens + 2;
}

// Use the mounted database independently of career eligibility and map filters.
// A missing join must fail the audit even if the title catalog omitted the event.
inline bool check_destination_routes(const shift::vfs::VirtualFileSystem& vfs) {
  std::vector<uint8_t> bytes;
  if (!vfs.read_file("media/db/gamedb.slt", bytes)) return false;
  sqlite3* raw = nullptr;
  const int rc = sqlite3_open(":memory:", &raw);
  std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(raw, sqlite3_close);
  if (rc != SQLITE_OK || !shift::catalog::deserialize_into(db.get(), "main", bytes, nullptr)) return false;
  constexpr auto query =
      "SELECT d.EventId, t.RouteId FROM DestinationEvents d LEFT JOIN Races r ON r.EventId=d.EventId "
      "LEFT JOIN Tracks t ON t.Id=r.TrackId ORDER BY d.Id";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db.get(), query, -1, &stmt, nullptr) != SQLITE_OK) return false;
  std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> rows(stmt, sqlite3_finalize);
  size_t events = 0, flags = 0, resolved = 0;
  int step;
  while ((step = sqlite3_step(rows.get())) == SQLITE_ROW) {
    ++events;
    const int event = sqlite3_column_int(stmt, 0);
    const int id = sqlite3_column_int(stmt, 1);
    race::Route route;
    race::AiLineFile line;
    if (!race::load_route(vfs, id, route, "Anthem", "Ribbon_00") ||
        !race::load_owt_route(vfs, id, "Anthem", "Ribbon_00", {}, line, nullptr) || line.points.empty()) {
      std::fprintf(stderr, "Missing XML or OWT for event %d route %d\n", event, id);
      continue;
    }
    if (id == 4251) {
      // Independent full-physics opponent samples at approach, apex and exit.
      const auto near_line = [&line](size_t i, double x, double z) {
        return i < line.points.size() && std::hypot(line.points[i].race_x() - x, line.points[i].race_z() - z) < 1.0;
      };
      if (!near_line(490, 9313.14, -7021.62) || !near_line(506, 9342.98, -7030.94) ||
          !near_line(520, 9366.72, -7019.57)) {
        std::fprintf(stderr, "Unexpected D'oro racing line at first sharp turn\n");
        return false;
      }
    }
    const auto gates = race::route_checkpoint_gates(route, 4.0);
    const auto marked = std::ranges::count_if(route.transforms, &race::RouteTransform::is_checkpoint);
    if (gates.empty() || gates.size() != size_t(marked) || !gates.back().is_finish ||
        std::ranges::count_if(gates, &race::CheckpointGate::is_finish) != 1) {
      std::fprintf(stderr, "Invalid checkpoint sequence for event %d route %d\n", event, id);
      continue;
    }
    if (event == 240 || event == 223 || event == 5 || event == 217) {
      race::align_racing_line_to_route(route, line);
      if (line.runout.empty() != (event == 217)) return false;
    }
    ++resolved;
    flags += gates.size();
  }
  std::printf("  destination routes: %zu/%zu, %zu authored gates including finishes\n", resolved, events, flags);
  return step == SQLITE_DONE && events > 0 && events == resolved;
}

}  // namespace fh2_test
