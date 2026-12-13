#include "drive/ai_driver.h"
#include "race/race_director.h"
#include "race/session.h"

#include <algorithm>
#include <cmath>

namespace race {

void RaceDirector::sync_ai_brain(size_t car_index, UnifiedSplineAiBrain& brain) const {
  const auto* progress = racer(car_index);
  const bool finished = progress && progress->finished && !progress->is_player && !brain.remaining_m_.empty();
  brain.runout_rank_ = finished ? 1u : 0u;
  if (!finished) brain.parked_ = false;
  brain.set_ai_difficulty(ai_difficulty_);
  brain.set_rubberbanding(rubberband_enabled_);
  brain.set_distance_gap_to_player(distance_gap_to_player_m(car_index));
}

UnifiedSplineAiBrain::UnifiedSplineAiBrain(const IRacingLineProvider& line_provider, AiDriverProfile profile)
    : points_(line_provider.ai_line().points),
      course_size_(points_.size()),
      closed_(line_provider.is_closed_circuit()),
      pit_lane_(line_provider.pit_lane()),
      profile_(profile),
      rubberband_enabled_(profile.rubberband_enabled) {
  const auto& runout = line_provider.ai_line().runout;
  if (profile_.hold_grid_lane && !closed_ && !runout.empty() && course_size_ > 0) {
    points_.insert(points_.end(), runout.begin(), runout.end());
    remaining_m_.resize(points_.size());
    for (size_t i = points_.size() - 1; i > 0; --i) {
      const auto& a = points_[i - 1];
      const auto& b = points_[i];
      remaining_m_[i - 1] = remaining_m_[i] + std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
    }
  }
  // Keep the centre and cross section intact for progress and traffic queries.
  // A v2 route supplies a continuous line between the two edges of the road.
  if (profile_.hold_grid_lane && line_provider.ai_line().version != 2) {
    for (auto& point : points_) point.offset = float(profile_.preferred_lane);
  }
  rebuild_target_speeds();
}

drive::Input UnifiedSplineAiBrain::finish_controls(drive::Input in, const drive::Vehicle& car) const {
  if (last_idx_ >= remaining_m_.size()) return in;
  const double speed = std::fabs(car.speed());
  double remaining = remaining_m_[last_idx_];
  if (last_idx_ + 1 < points_.size()) {
    const auto& a = points_[last_idx_];
    const auto& b = points_[last_idx_ + 1];
    const drive::Vec3 offset = car.position() - drive::Vec3{a.x, a.y, a.z};
    const double length = remaining - remaining_m_[last_idx_ + 1];
    if (length > 0) remaining -= drive::dot(offset, {b.x - a.x, b.y - a.y, b.z - a.z}) / length;
  } else {
    in.steer = 0.0;
  }
  const auto decel = [&](double v) {
    const double capacity = vehicle_capacity_.braking[size_t(drive::AiCapacity::index(v))];
    return has_vehicle_params_ && capacity > 0 ? capacity : vehicle_brake_decel_mps2_;
  };
  constexpr double spacing_m = 15.0;
  const double stopping_m = speed * speed / (decel(speed) + decel(0.0));
  if (stopping_m + spacing_m * runout_rank_ > remaining) {
    in.throttle = 0.0;
    in.brake = 1.0;
  }
  return in;
}

size_t UnifiedSplineAiBrain::find_nearest_index(const drive::Vec3& pos) const {
  const size_t n = runout_rank_ ? points_.size() : course_size_;
  if (n == 0) return 0;
  size_t best = std::min(last_idx_, n - 1);
  double best_d2 = 1e30;
  const size_t win = std::min<size_t>(n, 48);
  const size_t start = closed_ ? (best + n - win / 4) % n : std::min(n - win, best - std::min(best, win / 4));
  for (size_t k = 0; k < win; ++k) {
    const size_t idx = (start + k) % n;
    const double dx = double(points_[idx].x) - pos.x;
    const double dz = double(points_[idx].z) - pos.z;
    const double d2 = dx * dx + dz * dz;
    if (d2 < best_d2) {
      best_d2 = d2;
      best = idx;
    }
  }
  if (best_d2 > 35.0 * 35.0) {
    for (size_t idx = 0; idx < n; ++idx) {
      const double dx = double(points_[idx].x) - pos.x;
      const double dz = double(points_[idx].z) - pos.z;
      const double d2 = dx * dx + dz * dz;
      if (d2 < best_d2) {
        best_d2 = d2;
        best = idx;
      }
    }
  }
  return best;
}

void UnifiedSplineAiBrain::apply_pace(drive::Input& in, double spd, double v_target, double dt,
                                      const AiDifficultyTuning& tuning) {
  double raw_throttle = 0.0;
  if (spd < v_target - 1.2) {
    raw_throttle = std::clamp((v_target - spd) * 0.18 + 0.35, 0.35, 1.0);
    in.brake = 0.0;
  } else if (spd > v_target + 1.5) {
    raw_throttle = 0.0;
    in.brake = std::clamp((spd - v_target) * 0.14, 0.15, 0.95);
  } else {
    raw_throttle = 0.30;
    in.brake = 0.0;
  }

  if (difficulty_configured_ && dt > 0.0) {
    const double throttle_rate = 4.0 + 18.0 * tuning.throttle_smoothness;
    const double t_blend = std::clamp(dt * throttle_rate, 0.0, 1.0);
    smoothed_throttle_ += (raw_throttle - smoothed_throttle_) * t_blend;
    in.throttle = (in.brake > 0.0) ? 0.0 : std::clamp(smoothed_throttle_, 0.0, 1.0);
  } else {
    smoothed_throttle_ = raw_throttle;
    in.throttle = raw_throttle;
  }
}

double UnifiedSplineAiBrain::corner_curvature_at(size_t i) const {
  const size_t n = points_.size();
  if (n < 4) return 0.0;
  const bool wrap = closed_ || !profile_.hold_grid_lane;
  const auto lane_pose = [&](size_t idx) {
    const auto& p = points_[idx];
    const double lane = profile_.hold_grid_lane ? double(p.offset) : 0.0;
    return drive::Vec3{p.x + lane * p.lx, 0.0, p.z + lane * p.lz};
  };
  auto span_kappa = [&](size_t step) {
    const size_t i0 = wrap ? (i + n - step) % n : (i > step ? i - step : 0);
    const size_t i2 = wrap ? (i + step) % n : std::min(i + step, n - 1);
    const auto a = lane_pose(i) - lane_pose(i0);
    const auto b = lane_pose(i2) - lane_pose(i);
    const double la = std::max(0.5, std::hypot(a.x, a.z));
    const double lb = std::max(0.5, std::hypot(b.x, b.z));
    const double cross = std::fabs(a.x * b.z - a.z * b.x);
    const double chord = profile_.hold_grid_lane ? std::hypot(a.x + b.x, a.z + b.z) : std::max(2.0, la + lb);
    return chord > 0.0 ? 2.0 * cross / (la * lb * chord) : 0.0;
  };
  double kappa = span_kappa(3);
  if (profile_.hold_grid_lane && n >= 14) {
    // Also probe a wider chord so tight hairpins/chicanes with dense OWT spacing brake in time.
    kappa = std::max(kappa, span_kappa(6));
  }
  return kappa;
}

void UnifiedSplineAiBrain::apply_pack_stability(const drive::Vehicle& car, double dt, double v_target, double lat_err,
                                                drive::Input& in) {
  if (dt <= 0.0) return;
  // Wall-stuck 3-point reverse recovery: if pinned below 1.5 m/s for >= 1.5 s while clear ahead,
  // back away from the barrier while counter-steering back toward the track centerline.
  if (recovery_timer_s_ >= 1.5 && v_target > 4.0) {
    const double cyc = std::fmod(recovery_timer_s_ - 1.5, 3.0);
    if (cyc < 1.5) {
      in.throttle = 0.0;
      in.brake = 0.85;
      in.handbrake = 0.0;
      in.steer = (lat_err >= 0.0) ? -0.95 : 0.95;
      return;
    }
    in.throttle = std::min(in.throttle, 0.55);
    in.brake = 0.0;
  }
  drive::ai_traction(car, traction_cap_, dt, in, /*steer_guard=*/true);
  const double spd = std::fabs(car.speed());
  const double yaw_rate = car.angular_velocity().y;
  if (spd > 10.0 && std::fabs(yaw_rate) > 0.35) {
    const double lock = std::max(0.05, car.steer_lock());
    const double damp = std::copysign(std::fabs(yaw_rate) - 0.35, yaw_rate);
    in.steer = std::clamp(in.steer - 0.08 * damp / lock, -1.0, 1.0);
  }
}

double UnifiedSplineAiBrain::pack_peer_speed_cap(const drive::Vehicle& self, const drive::Vehicle& peer, double lon,
                                                 double lat, double my_lane) const {
  const double width = 0.5 * (self.params().size.x + peer.params().size.x);
  const auto& pt = points_[find_nearest_index(peer.position())];
  const double hw = pt.half_width();
  const double peer_lane =
      hw > 1e-4 ? ((peer.position().x - pt.x) * pt.lx + (peer.position().z - pt.z) * pt.lz) / hw : 0.0;
  const double peer_spd = std::fabs(peer.speed());
  const bool stalled_bypass =
      peer_spd < 4.0 && std::fabs(avoid_offset_m_) > 1.2 && std::fabs(lat - avoid_offset_m_) >= width;
  if (stalled_bypass || (std::fabs(peer_lane - my_lane) >= width + 0.25 && (lon >= 6.0 || std::fabs(lat) >= width)))
    return 1e9;
  const double gap = lon - 0.5 * (self.params().size.z + peer.params().size.z);
  return pack_follow_speed_cap(gap, peer_spd);
}

double UnifiedSplineAiBrain::stalled_pack_avoid_m(size_t self_index, const drive::Vehicle& self,
                                                  std::span<const drive::Vehicle* const> field, const drive::Vec3& fwd,
                                                  const drive::Vec3& right, double my_lane) const {
  const drive::Vec3 pos = self.position();
  double nearest_lon = 24.0;
  double bypass = 0.0;
  for (size_t i = 0; i < field.size(); ++i) {
    if (i == self_index || !field[i]) continue;
    const auto& peer = *field[i];
    if (std::fabs(peer.speed()) >= 4.0) continue;
    const drive::Vec3 d = peer.position() - pos;
    if (std::fabs(d.y) >= 3.0) continue;
    const double lon = d.x * fwd.x + d.z * fwd.z;
    const double lat = d.x * right.x + d.z * right.z;
    const double width = 0.5 * (self.params().size.x + peer.params().size.x);
    if (lon <= 0.5 || lon >= nearest_lon || std::fabs(lat) >= width + 0.6) continue;
    nearest_lon = lon;
    const size_t pidx = find_nearest_index(peer.position());
    const double hw = std::max(3.0, double(points_[pidx].half_width()) - 1.1);
    const double shift = std::min(3.2, width + 0.9);
    const double left_target = std::clamp(my_lane + shift, -hw, hw);
    const double right_target = std::clamp(my_lane - shift, -hw, hw);
    const double left_clear = std::fabs(left_target - (my_lane - lat));
    const double right_clear = std::fabs(right_target - (my_lane - lat));
    const double chosen = (left_clear >= right_clear) ? (left_target - my_lane) : (right_target - my_lane);
    bypass = (lat >= 0.0 ? -shift : shift);
    if (std::fabs(chosen) >= width * 0.65) bypass = -chosen;
  }
  return std::clamp(bypass, -3.2, 3.2);
}

}  // namespace race
