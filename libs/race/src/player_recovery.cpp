#include "race/race_director.h"

#include <algorithm>
#include <cmath>

namespace race {
namespace {

constexpr double kMpsPerMph = 0.44704;

double beyond_road(const AiLinePoint& p, const drive::Vec3& position) {
  const double width = p.half_width();
  if (width <= 0) return 0;
  const drive::Vec3 lateral{p.lx, p.ly, p.lz};
  const drive::Vec3 offset = position - drive::Vec3{p.x, p.y, p.z};
  return std::max(0.0, std::abs(drive::dot(offset, lateral)) / width - width);
}

RecoveryCause evaluate(PlayerRecovery& state, const HandOfGodReset& limits, const drive::Vehicle& car,
                       const AiLinePoint& current, const drive::Vec3& tangent, bool missed, double throttle,
                       double dt) {
  const double facing = drive::dot(drive::rotate(car.orientation(), {0, 0, 1}), tangent);
  const auto velocity = car.velocity();
  const double speed = std::sqrt(drive::dot(velocity, velocity));
  const bool misaligned = !missed && facing < limits.facing_cos && speed < limits.facing_speed_mph * kMpsPerMph;
  state.facing_s = misaligned ? state.facing_s + dt : 0;
  if (misaligned && state.facing_s >= limits.facing_time) return RecoveryCause::kFacing;

  const bool stalled = !missed && throttle > 0 && facing < limits.progress_cos &&
                       drive::dot(velocity, tangent) < limits.progress_mph * kMpsPerMph;
  state.progress_s = stalled ? state.progress_s + dt : 0;
  if (state.progress_s > limits.progress_time) return RecoveryCause::kProgress;

  const double distance = beyond_road(current, car.position());
  if (distance <= limits.off_track_m0 || limits.off_track_m1 <= limits.off_track_m0) {
    state.off_route_s = 0;
    return RecoveryCause::kNone;
  }
  state.off_route_s += dt;
  const double t = std::min(1.0, (distance - limits.off_track_m0) / (limits.off_track_m1 - limits.off_track_m0));
  const double duration = std::lerp(limits.off_track_time0, limits.off_track_time1, t);
  return state.off_route_s > duration ? RecoveryCause::kOffRoute : RecoveryCause::kNone;
}

}  // namespace

double RaceDirector::player_fade() const {
  if (!rules_.player_reset || racers_.empty() || phase_ != RacePhase::kRacing) return 0;
  const auto& state = racers_.front().recovery;
  const auto& limits = *rules_.player_reset;
  if (state.cause != RecoveryCause::kNone && limits.fade_out > 0)
    return std::clamp(state.fade_out_s / limits.fade_out, 0.0, 1.0);
  return limits.fade_in > 0 ? std::clamp(state.fade_in_s / limits.fade_in, 0.0, 1.0) : 0;
}

const char* RaceDirector::player_recovery(const drive::Vehicle& car, double throttle, double dt, GridSlotPose& pose) {
  if (phase_ != RacePhase::kRacing || racers_.empty() || dt <= 0) return nullptr;
  auto& r = racers_.front();
  if (!r.is_player || r.finished || r.eliminated) return nullptr;
  if (!rules_.player_reset || points_.size() < 2) {
    if (!needs_checkpoint_reset(0)) return nullptr;
    pose = reset_pose_for_missed_checkpoint(0);
    return "missed_checkpoint";
  }
  const auto& limits = *rules_.player_reset;
  auto& state = r.recovery;
  state.non_contact_s = std::max(0.0, state.non_contact_s - dt);
  state.fade_in_s = std::max(0.0, state.fade_in_s - dt);
  const size_t i = r.spline_index;
  if (i >= points_.size()) return nullptr;
  const auto& current = points_[i];
  const auto& before = points_[i ? i - 1 : closed_ ? points_.size() - 1 : 0];
  const auto& after = points_[i + 1 < points_.size() ? i + 1 : closed_ ? 0 : i];
  const drive::Vec3 delta{after.x - before.x, after.y - before.y, after.z - before.z};
  const double length = std::sqrt(drive::dot(delta, delta));
  if (state.cause == RecoveryCause::kNone) {
    if (needs_checkpoint_reset(0))
      state.cause = RecoveryCause::kMissedGate;
    else if (length > 0 && state.fade_in_s == 0)
      state.cause = evaluate(state, limits, car, current, delta * (1 / length), r.missed_checkpoint, throttle, dt);
    return nullptr;
  }
  state.fade_out_s += dt;
  if (state.fade_out_s < limits.fade_out) return nullptr;
  if (state.cause == RecoveryCause::kMissedGate || r.missed_checkpoint) {
    pose = reset_pose_for_missed_checkpoint(0);
    return "missed_checkpoint";
  }
  pose = {current.x, current.y, current.z, std::atan2(delta.x, delta.z), i};
  if (state.cause == RecoveryCause::kProgress) return "no_progress";
  return state.cause == RecoveryCause::kFacing ? "facing" : "off_route";
}

}  // namespace race
