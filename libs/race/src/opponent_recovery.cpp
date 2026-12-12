#include "race/race_director.h"

#include <algorithm>
#include <cmath>

#include "race/session.h"

namespace race {

void RaceDirector::update_direction(RacerProgress& r, const drive::Vehicle& car, double dt) const {
  const auto& limits = *rules_.wrong_way;
  const size_t i = r.spline_index;
  const auto& a = points_[i];
  const auto& b = points_[i + 1 < points_.size() ? i + 1 : closed_ ? 0 : i];
  const drive::Vec3 tangent{b.x - a.x, b.y - a.y, b.z - a.z};
  const auto velocity = car.velocity();
  const auto forward = drive::rotate(car.orientation(), {0, 0, 1});
  const bool against = drive::dot(velocity, velocity) > limits.min_speed_mps * limits.min_speed_mps &&
                       drive::dot(velocity, tangent) < 0 && drive::dot(forward, tangent) < 0;
  // Before the first violation the correct-time counter is already saturated.
  if (!against && !r.wrong_way && r.wrong_s == 0) return;
  r.wrong_s = against ? r.wrong_s + dt : 0;
  r.correct_s = against ? 0 : r.correct_s + dt;
  r.wrong_way = !r.finished && (r.wrong_s >= limits.activation_s || r.correct_s < limits.deactivation_s);
}

const char* RaceDirector::opponent_recovery(size_t slot, const drive::Vehicle& car, double dt, GridSlotPose& pose) {
  if (!rules_.ai_reset || phase_ != RacePhase::kRacing || slot >= racers_.size() ||
      slot >= checkpoint_tracking_.size() || points_.size() < 2 || dt <= 0)
    return nullptr;
  const auto& r = racers_[slot];
  if (r.car_index != slot || r.is_player || r.finished || r.eliminated) return nullptr;
  auto& tracking = checkpoint_tracking_[slot];
  const auto pos = car.position();
  const auto vel = car.velocity();
  CarSample q{};
  q.x1 = pos.x;
  q.z1 = pos.z;
  const auto& rules = *rules_.ai_reset;
  const bool falling = rules.falling_speed <= 0 || vel.y <= -rules.falling_speed;
  q.y = falling ? pos.y : rules.fell_low;
  q.speed = std::hypot(vel.x, vel.z);
  q.up_y = drive::rotate(car.orientation(), {0, 1, 0}).y;
  // The circuit grid starts just before the seam. Do not anchor the first lap at its final waypoint.
  if (r.total_distance_m >= 0) q.waypoint = double(r.lap - 1) * double(points_.size()) + double(r.spline_index);
  const bool on_ground = std::ranges::any_of(car.wheels(), [](const auto& w) { return w.contact; });
  if (on_ground && !r.missed_checkpoint) tracking.last_grounded = r.spline_index;
  const char* reason = Session::step_ai_rules(tracking.ai, q, dt, rules);
  if (needs_checkpoint_reset(slot)) reason = "missed checkpoint";
  if (!tracking.recovery_pending) {
    if (!*reason) return nullptr;
    tracking.recovery_pending = true;
    tracking.recovery_index = r.missed_checkpoint                 ? reset_pose_for_missed_checkpoint(slot).spline_index
                              : falling && pos.y < rules.fell_low ? tracking.last_grounded
                                                                  : r.spline_index;
  } else if (!*reason) {
    reason = "pending";
  }
  // Follow the dense line tangent. Do not advance through an unearned gate on placement.
  const size_t i = tracking.recovery_index;
  if (i >= points_.size()) return nullptr;
  const auto& a = points_[i];
  const auto& before = points_[i > 0 ? i - 1 : (closed_ ? points_.size() - 1 : 0)];
  const auto& after = points_[i + 1 < points_.size() ? i + 1 : (closed_ ? 0 : i)];
  const drive::Vec3 delta{after.x - before.x, after.y - before.y, after.z - before.z};
  const double length = std::sqrt(drive::dot(delta, delta));
  if (!(length > 0)) return nullptr;
  const auto offset = delta * (0.01 / length);
  pose = {a.x + offset.x, a.y + offset.y, a.z + offset.z, std::atan2(delta.x, delta.z), i};
  return reason;
}

void RaceDirector::clear_missed_checkpoint(size_t car_index) {
  for (size_t i = 0; i < racers_.size(); ++i) {
    if (racers_[i].car_index == car_index) {
      racers_[i].recovery = {};
      if (racers_[i].is_player && rules_.player_reset) {
        racers_[i].recovery.fade_in_s = rules_.player_reset->fade_in;
        racers_[i].recovery.non_contact_s = rules_.player_reset->collisions_off;
      }
      racers_[i].wrong_way = false;
      racers_[i].wrong_s = racers_[i].correct_s = 0;
      racers_[i].missed_checkpoint = false;
      racers_[i].missed_checkpoint_timer_s = 0.0;
      if (i < checkpoint_tracking_.size()) {
        checkpoint_tracking_[i].ai = {};
        checkpoint_tracking_[i].recovery_pending = false;
        checkpoint_tracking_[i].has_prev_pos = false;
        checkpoint_tracking_[i].crossed_gate_plane_wide = false;
      }
      break;
    }
  }
}

}  // namespace race
