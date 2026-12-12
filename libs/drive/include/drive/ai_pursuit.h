#pragma once

#include <algorithm>
#include <cmath>

#include "drive/ai_driver.h"

namespace drive {

// Road-wheel angle for an aim point in the car's horizontal frame. Keep the
// front tyre slip allowance and speed cap shared across both line drivers.
inline float pursuit_wheel_angle(const AiCarState& car, float lateral, float forward) {
  const float distance = std::sqrt(lateral * lateral + forward * forward);
  if (distance <= 1e-4f) return 0.0f;
  const float alpha = std::atan2(lateral, forward);
  const float cap = std::min(car.steer_lock, std::max(car.max_delta * 1.55f, 0.08f));
  return std::clamp(1.55f * std::atan(2 * car.wheelbase * std::sin(alpha) / distance), -cap, cap);
}

inline double pack_steering_input(const Vehicle& vehicle, double lateral, double forward) {
  const auto car = ai_state(vehicle);
  if (car.steer_lock <= 0.0f) return 0.0;
  // Some synthetic vehicles have no axle geometry. Retain bearing steering
  // for those and during recovery when the target is behind the vehicle.
  if (car.wheelbase <= 0.0f || forward <= 0.0) {
    return std::clamp(std::atan2(lateral, std::max(1.0, forward)) * 1.55, -0.95, 0.95);
  }
  return pursuit_wheel_angle(car, float(lateral), float(forward)) / car.steer_lock;
}

}  // namespace drive
