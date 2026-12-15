#include "runtime/race_field.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

#include "runtime/game_session.h"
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

}  // namespace carview
