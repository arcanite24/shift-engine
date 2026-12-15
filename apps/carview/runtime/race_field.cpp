#include "runtime/race_field.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

#include "runtime/game_session.h"
#include "shift/core/string_utils.h"
#include "wave_d_physics_bridge.h"
#include "world/collision.h"
#include "world/collision_trace.h"
#include "world/open_world_async_streamer.h"

namespace carview {
namespace {

bool load_reset_rules(GameSession& s, std::string_view settings, race::AiResetRules& rules,
                      race::RaceRulesConfig& config) {
  std::vector<uint8_t> bytes;
  shift::vfs::StreamingZipArchive zip;
  const auto read = [&](std::string_view name) {
    if (s.vfs.read_file("media/gametunablesettings/" + std::string(name), bytes)) return true;
    return (zip.is_open() || zip.open(s.vfs, "media/gametunablesettings.zip", nullptr)) && zip.read_member(name, bytes);
  };
  const auto text = [&bytes]() { return std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()); };
  std::string error;
  std::map<std::string, double> registry;
  race::HandOfGodReset reset;
  if (read("GameTunableSettings.ini") && race::parse_hand_of_god_reset(text(), reset, &error) &&
      std::isfinite(reset.missed_checkpoint_time) && reset.missed_checkpoint_time > 0)
    config.player_reset = reset;
  if (read("GlobalRegistry.xml") && race::parse_global_registry(text(), registry, &error)) {
    const auto speed = registry.find("WrongWay/MinSpeedToShowIndicator");
    const auto activation = registry.find("WrongWay/MinTimeBeforeActivation");
    if (speed != registry.end() && activation != registry.end() && std::isfinite(speed->second) &&
        std::isfinite(activation->second) && speed->second >= 0 && activation->second > 0)
      config.wrong_way = race::WrongWayRules{speed->second, activation->second};
    if (!read("AIRacing.xml") || !race::parse_ai_reset_rules(text(), settings, rules, &error)) return false;
    const auto found = registry.find("AI/Recovery/MinDistanceFromHumanForReset");
    if (found == registry.end() || !std::isfinite(found->second) || found->second < 0) return false;
    rules.min_human_clearance_m = found->second;
    return true;
  }
  std::fprintf(stderr, "[Race] %s\n", error.c_str());
  return false;
}

void reset_opponent(GameSession& s, size_t i) {
  auto& sys = s.sys;
  auto& car = *sys.vehicles[i];
  race::GridSlotPose pose{};
  const char* reason = sys.director.opponent_recovery(i, car, drive::Vehicle::kStep, pose);
  if (!reason) return;
  double height = pose.y;
  if (!world::road_ground_height(*sys.ground, pose.x, pose.z, pose.y, height)) return;
  const double clearance = sys.director.rules().ai_reset->min_human_clearance_m;
  const auto human = sys.vehicles.front()->position();
  const auto source = car.position() - human;
  const auto target = drive::Vec3{pose.x, height, pose.z} - human;
  if (drive::dot(source, source) < clearance * clearance || drive::dot(target, target) < clearance * clearance) return;
  std::fprintf(stderr, "[Race] Recovery car=%zu t=%.3f reason=%s at=(%.1f, %.1f, %.1f)\n", i,
               sys.director.race_clock_s(), reason, pose.x, height, pose.z);
  world::collision_trace::recovery(i, sys.director.race_clock_s(), reason, car.position(),
                                   {pose.x, height + 0.18, pose.z});
  car.reset({pose.x, height + 0.18, pose.z}, pose.heading_rad);
  car.settle_on_ground(*sys.ground);
  sys.director.clear_missed_checkpoint(i);
  auto state = sys.brains[i]->capture_snapshot();
  state.last_idx = pose.spline_index;
  state.avoid_offset_m = state.recovery_timer_s = state.smoothed_throttle = 0;
  sys.brains[i]->restore_snapshot(state);
}

}  // namespace

bool prepare_race_field(GameSession& s, int route, const drive::Vec3& start, const race::AiLineFile& line,
                        std::string_view settings, race::RaceRulesConfig& rules) {
  if (!s.backend || line.points.empty()) return false;
  race::AiResetRules ai{};
  if (load_reset_rules(s, settings, ai, rules)) {
    rules.ai_reset = ai;
    std::fprintf(stderr, "[Race] AI recovery route=%d fall_y=%g downward=%g clearance=%g\n", route, ai.fell_low,
                 ai.falling_speed, ai.min_human_clearance_m);
  } else
    std::fprintf(stderr, "[Race] No AI recovery settings available for route %d\n", route);

  std::vector<drive::Vec3> samples;
  samples.reserve(line.points.size() + line.runout.size());
  for (const auto& p : line.points) samples.push_back({p.x, p.y, p.z});
  for (const auto& p : line.runout) samples.push_back({p.x, p.y, p.z});
  s.sys.gpu_host.shutdown_async_world_stream();
  s.backend->set_active_route(route);
  world::collision_trace::begin_route(route);
  if (!s.backend->pin_route_collision(samples)) {
    std::fprintf(stderr, "[Race] Missing course collision for route %d\n", route);
    return false;
  }
  if (s.cfg && !s.cfg->headless && s.backend->kind() == world::WorldKind::kOpenWorld) {
    world::OpenWorldCollisionSnapshot csnap;
    if (s.backend->gather_collision_snapshot_async(start.x, start.z, 350.0, csnap) && csnap.valid) {
      (void)s.backend->commit_collision_snapshot(std::move(csnap));
    }
    const auto* ground = s.backend->collision().ground();
    if (!ground) return false;
    s.sys.ground = ground;
    s.sys.gpu_host.invalidate_async_world_live_keys();
    (void)s.sys.gpu_host.request_async_world_stream(s.backend.get(), start.x, start.z, 0.0, 0.0,
                                                    kDefaultOpenWorldStreamRadiusM);
    return true;
  }
  s.sys.renderer.wait_idle();
  s.backend->update_streaming(start.x, start.z, 500.0);
  const auto* ground = s.backend->collision().ground();
  if (!ground) return false;
  s.sys.ground = ground;
  size_t tris = 0, textures = 0;
  std::string error;
  if (!s.sys.gpu_host.upload_world(*s.backend, s.mat_profile, nullptr, s.vfs, tris, textures, error)) {
    std::fprintf(stderr, "[Race] upload_world failed for route %d: %s\n", route, error.c_str());
  }
  s.uploaded_world_gen = s.backend->visual_generation();
  return true;
}

void recover_race_field(GameSession& s) {
  auto& sys = s.sys;
  if (sys.vehicles.empty() || !sys.ground) return;
  if (sys.director.rules().ai_reset) {
    for (size_t i = 1; i < sys.vehicles.size() && i < sys.brains.size(); ++i)
      if (sys.vehicles[i] && sys.brains[i]) reset_opponent(s, i);
  }
  race::GridSlotPose pose{};
  const auto& car = *sys.vehicles.front();
  const double throttle = car.pedal_swap_active() ? 0.0 : car.shaped_input().throttle;
  const char* reason = sys.director.player_recovery(car, throttle, drive::Vehicle::kStep, pose);
  if (!reason) return;
  double height = pose.y;
  if (!world::road_ground_height(*sys.ground, pose.x, pose.z, pose.y, height)) {
    // Keep the earned checkpoint as the safe fallback if the current road is not resident.
    pose = sys.director.reset_pose_for_missed_checkpoint(0);
    height = pose.y;
    (void)world::road_ground_height(*sys.ground, pose.x, pose.z, pose.y, height);
  }
  world::collision_trace::recovery(0, sys.director.race_clock_s(), reason, sys.vehicles[0]->position(),
                                   {pose.x, height + 0.18, pose.z});
  sys.vehicles[0]->reset({pose.x, height + 0.18, pose.z}, pose.heading_rad);
  sys.vehicles[0]->settle_on_ground(*sys.ground);
  s.skid_sys.break_vehicle(0);
  sys.director.clear_missed_checkpoint(0u);
  sys.drive_cam.reset();
  sys.drive_cam_stepped = false;
  sys.has_vehicle_poses_before = false;
}

namespace {

constexpr std::array<std::array<float, 3>, 8> kRaceGridPaints{{
    {0.80f, 0.10f, 0.12f},
    {0.10f, 0.36f, 0.86f},
    {0.94f, 0.72f, 0.08f},
    {0.92f, 0.92f, 0.94f},
    {0.14f, 0.64f, 0.28f},
    {0.95f, 0.42f, 0.08f},
    {0.22f, 0.24f, 0.28f},
    {0.58f, 0.14f, 0.76f},
}};

std::array<float, 3> pick_rival_oem_paint(const shift::catalog::IRacingCatalog* catalog, std::string_view media,
                                          size_t slot_index) {
  if (catalog && !media.empty()) {
    if (const auto* cc = catalog->find_car_by_media(media)) {
      const auto swatches = catalog->query_car_oem_paints(cc->id);
      if (!swatches.empty()) return swatches[(slot_index * 3u) % swatches.size()].rgb;
    }
  }
  return resolve_oem_paint_for_car(catalog, media, kRaceGridPaints[slot_index % kRaceGridPaints.size()]);
}

}  // namespace

void rebuild_race_ai_roster(GameSession& s, size_t target_cars, const std::vector<std::string>& candidate_media,
                            const std::vector<std::pair<size_t, std::string>>& preloaded_pool,
                            size_t max_distinct_models) {
  if (s.showroom_mode || s.sys.vehicles.empty() || target_cars <= 1u) return;
  if (s.sys.vehicles.size() > 1u) {
    s.sys.vehicles.resize(1u);
    auto trim1 = [](auto&... vs) { ((vs.size() > 1u ? vs.resize(1u) : void()), ...); };
    trim1(s.car_asset_indices, s.car_media_names, s.sys.car_paints, s.sys.car_half_extents,
          s.sys.car_offroad_front_grip, s.sys.car_offroad_rear_grip, s.sys.car_offroad_power, s.sys.car_sim_damage,
          s.sys.consumables, s.sys.pit_ctrls, s.sys.field_fx, s.sys.grid_class_tiers);
  }
  const size_t distinct_goal = std::min(target_cars - 1u, std::max<size_t>(1u, max_distinct_models));
  std::vector<std::pair<size_t, std::string>> pool;
  pool.reserve(distinct_goal);
  auto push_unique = [&](size_t aidx, std::string_view media) {
    if (media.empty() || pool.size() >= distinct_goal) return;
    const std::string lo = shift::core::lower_ascii(media);
    if (std::ranges::any_of(
            pool, [&](const auto& e) { return e.first == aidx || shift::core::lower_ascii(e.second) == lo; })) {
      return;
    }
    pool.emplace_back(aidx, std::string(media));
  };
  if (s.catalog) {
    for (const auto& media : candidate_media) {
      if (pool.size() >= distinct_goal) break;
      LoadedCarStats stats{};
      size_t asset_idx = 0;
      std::string err;
      if (s.sys.gpu_host.load_and_upload_car(s.vfs, *s.catalog, media, s.default_car, s.mat_profile, stats, asset_idx,
                                             err)) {
        push_unique(asset_idx, stats.media_name.empty() ? std::string_view(media) : std::string_view(stats.media_name));
      }
    }
  }
  for (const auto& [aidx, media] : preloaded_pool) push_unique(aidx, media);
  if (pool.empty()) pool.emplace_back(s.player_asset_idx, s.car_stats.media_name);

  while (s.sys.vehicles.size() < target_cars) {
    const size_t i = s.sys.vehicles.size();
    const auto& entry = pool[(i - 1u) % pool.size()];
    s.car_asset_indices.push_back(entry.first);
    s.car_media_names.push_back(entry.second);
    s.sys.car_paints.push_back(pick_rival_oem_paint(s.catalog.get(), entry.second, i));
    s.sys.grid_class_tiers.push_back(0);

    WaveDVehicleBuildDetails rdet{};
    const drive::CarParams rival_params = build_vehicle_params_from_catalog_detailed(
        s.catalog.get(), s.vfs, entry.second, nullptr, nullptr, s.sys.handling_policy.substep_hz, s.badge, &rdet);
    s.sys.car_half_extents.push_back(rdet.half_extents);
    s.sys.car_offroad_front_grip.push_back(rdet.offroad_front_grip);
    s.sys.car_offroad_rear_grip.push_back(rdet.offroad_rear_grip);
    s.sys.car_offroad_power.push_back(rdet.offroad_power);
    s.sys.car_sim_damage.push_back(drive::Vehicle::DamageMods{});
    s.sys.vehicles.push_back(std::make_unique<drive::Vehicle>(rival_params));
    s.sys.consumables.push_back(drive::ConsumablesState{});
    s.sys.pit_ctrls.push_back(drive::PitStopController{});
    s.sys.field_fx.push_back(VehicleVisualEffectsState{});
  }
  s.total_cars = s.sys.vehicles.size();
  std::string summary;
  for (size_t k = 0; k < pool.size(); ++k) {
    if (k > 0) summary += ", ";
    summary += pool[k].second;
  }
  std::printf("[%s] dynamic-ai-grid: spawned field -> total_cars=%zu distinct=%zu [%s]\n", s.badge.c_str(),
              s.total_cars, pool.size(), summary.c_str());
}

}  // namespace carview
