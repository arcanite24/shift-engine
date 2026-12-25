// Camera-relative wheel stereo panning helpers for ForzaTech tyre/suspension audio.
#pragma once

#include <algorithm>
#include <cmath>

#include "audio/event_configs.h"

namespace audio {

struct TireCameraBasis {
  float rel_right = 1.0f;  // dot(listener_right_xz, car_right_xz): +1 forward cam, -1 look-back
  float rel_fwd = 0.0f;    // dot(listener_right_xz, car_fwd_xz): +1 cam looking at car's right side
};

inline TireCameraBasis compute_tire_camera_basis(Vec3f listener_right, Vec3f car_right, Vec3f car_forward) noexcept {
  auto norm_xz = [](Vec3f v, Vec3f fallback) -> Vec3f {
    const float len = std::hypot(v.x, v.z);
    if (std::isfinite(len) && len > 1e-4f) return {v.x / len, 0.0f, v.z / len};
    return fallback;
  };
  const Vec3f lr = norm_xz(listener_right, {1.0f, 0.0f, 0.0f});
  const Vec3f cr = norm_xz(car_right, {1.0f, 0.0f, 0.0f});
  const Vec3f cf = norm_xz(car_forward, {0.0f, 0.0f, 1.0f});
  const float rr = std::clamp(lr.x * cr.x + lr.z * cr.z, -1.0f, 1.0f);
  const float rf = std::clamp(lr.x * cf.x + lr.z * cf.z, -1.0f, 1.0f);
  return {rr, rf};
}

// Rotates a wheel's equal-power stereo pan from car frame into listener frame.
// Wheel order: 0=FL, 1=FR, 2=RL, 3=RR.
// At default forward camera (rel_right=+1, rel_fwd=0), returns the exact base pan (base_pl, base_pr).
inline void rotate_wheel_stereo_pan(int wheel, float base_pl, float base_pr, float rel_right, float rel_fwd,
                                    float& out_pl, float& out_pr) noexcept {
  constexpr float kPiOver4 = 0.7853981633974483f;
  const float base_angle = std::atan2(std::max(0.0f, base_pr), std::max(0.0f, base_pl));
  const float spread = std::fabs((base_angle / kPiOver4) - 1.0f);
  const float lat_sign = (wheel == 0 || wheel == 2) ? -1.0f : 1.0f;
  const float ax_sign = (wheel < 2) ? 1.0f : -1.0f;
  const float safe_rr = std::isfinite(rel_right) ? std::clamp(rel_right, -1.0f, 1.0f) : 1.0f;
  const float safe_rf = std::isfinite(rel_fwd) ? std::clamp(rel_fwd, -1.0f, 1.0f) : 0.0f;
  const float pan = std::clamp(spread * (lat_sign * safe_rr + ax_sign * safe_rf), -1.0f, 1.0f);
  const float angle = (pan + 1.0f) * kPiOver4;
  out_pl = std::cos(angle);
  out_pr = std::sin(angle);
}

}  // namespace audio
