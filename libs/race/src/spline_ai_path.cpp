#include "race/race_director.h"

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

}  // namespace race
