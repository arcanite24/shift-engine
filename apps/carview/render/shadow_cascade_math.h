// Double-precision world-space shadow cascade stabilization, sun hysteresis latch, and retail ShadowNear radii.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace carview::shadow_cascade {

struct ShadowCascadeRadii {
  float near_r = 16.0f;
  float mid_r = 56.0f;
  float far_r = 202.0f;
  float ahead_near = 0.18f;
  float ahead_mid = 0.45f;
  float ahead_far = 0.50f;
};

// Computes stabilized CSM cascade radii honoring retail TrackSettings.xml ShadowNear (25 m) and
// InGameShadowEnd (202 m), while tightening 3-cascade Near around the player car (16 m chase / 10 m cockpit).
inline ShadowCascadeRadii compute_cascade_radii(bool three_cascades, bool tod_active, float tod_near, float tod_far,
                                                float fallback_radius, bool cockpit, bool ultra_pcss, float dist_scale,
                                                bool is_mobile) {
  ShadowCascadeRadii out{};
  const float parsed_near = tod_active ? std::clamp(tod_near, 14.0f, 32.0f) : std::clamp(fallback_radius, 16.0f, 32.0f);
  const float parsed_far = tod_active ? std::clamp(tod_far, 180.0f, 360.0f)
                                      : (three_cascades ? 320.0f : std::max(fallback_radius * 3.5f, 210.0f));
  float base_near = 25.0f;
  float base_far = parsed_far;
  if (is_mobile) {
    base_near = three_cascades ? std::min(parsed_near, 22.0f) : std::min(fallback_radius, 24.0f);
    base_far = three_cascades ? (ultra_pcss ? std::max(parsed_far, 260.0f) : parsed_far)
                              : std::max(fallback_radius * 5.5f, parsed_far);
    out.near_r = base_near * std::clamp(0.85f + 0.15f * dist_scale, 0.85f, 1.35f);
    out.far_r = std::clamp(base_far * dist_scale, 140.0f, 1150.0f);
    out.mid_r = std::clamp(std::sqrt(out.near_r * out.far_r), out.near_r * 2.2f, out.far_r * 0.55f);
  } else if (three_cascades) {
    base_near = cockpit ? 10.0f : 16.0f;
    base_far = ultra_pcss ? std::max(parsed_far, 260.0f) : parsed_far;
    out.near_r = base_near * std::clamp(0.85f + 0.15f * dist_scale, 0.85f, 1.125f);
    out.far_r = std::clamp(base_far * dist_scale, 140.0f, 1150.0f);
    out.mid_r = std::clamp(std::max(parsed_near * 2.2f, std::sqrt(out.near_r * out.far_r)), 48.0f, out.far_r * 0.50f);
  } else {
    base_near = tod_active ? std::clamp(tod_near, 20.0f, 28.0f) : std::min(fallback_radius, 25.0f);
    base_far = std::max(fallback_radius * 3.5f, parsed_far);
    out.near_r = base_near * std::clamp(0.85f + 0.15f * dist_scale, 0.85f, 1.15f);
    out.far_r = std::clamp(base_far * dist_scale, 140.0f, 1150.0f);
    out.mid_r = std::clamp(std::sqrt(out.near_r * out.far_r), out.near_r * 2.2f, out.far_r * 0.55f);
  }
  out.ahead_near = cockpit ? 0.05f : 0.18f;
  out.ahead_mid = 0.45f;
  out.ahead_far = 0.50f;
  return out;
}

struct SunHysteresisLatch {
  double dir[3]{0.0, 1.0, 0.0};
  bool valid = false;
  uint64_t world_gen = 0u;
};

// cos(0.0015 rad) ~= 0.086 deg: suppresses continuous ~1e-5 rad/frame ToD shadow grid crawl while
// tracking genuine sun travel cleanly and snapping instantly on world reload or large ToD jumps.
inline constexpr double kDefaultSunCosThresh = 0.999998875;

inline bool normalize3_d(double v[3]) {
  const double l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (!std::isfinite(l) || l < 1e-12) return false;
  v[0] /= l;
  v[1] /= l;
  v[2] /= l;
  return true;
}

inline double dot3_d(const double a[3], const double b[3]) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline void cross3_d(const double a[3], const double b[3], double out[3]) {
  out[0] = a[1] * b[2] - a[2] * b[1];
  out[1] = a[2] * b[0] - a[0] * b[2];
  out[2] = a[0] * b[1] - a[1] * b[0];
}

// Returns true when latched direction changed (invalidating cached shadow cascades).
inline bool update_sun_hysteresis(SunHysteresisLatch& st, const double raw_sun_w[3], uint64_t world_gen,
                                  double cos_thresh = kDefaultSunCosThresh) {
  double n[3] = {raw_sun_w[0], raw_sun_w[1], raw_sun_w[2]};
  if (!normalize3_d(n)) {
    n[0] = 0.0;
    n[1] = 1.0;
    n[2] = 0.0;
  }
  if (!st.valid || st.world_gen != world_gen || dot3_d(n, st.dir) < cos_thresh) {
    st.dir[0] = n[0];
    st.dir[1] = n[1];
    st.dir[2] = n[2];
    st.world_gen = world_gen;
    st.valid = true;
    return true;
  }
  return false;
}

// Builds light-space ortho matrix anchored to absolute double-precision world origin (0,0,0),
// then composes M_car = L_world * model_to_world_d in double so large world coordinates cancel
// before float32 cast (zero texel crawl at 5 km and zero phase jump across world_origin_ swaps).
inline void build_stabilized_world_cascade(const double sun_w_in[3], const double eye_w[3], const double ahead_w[3],
                                           const double model_to_world_d[16], double radius, double ahead_bias,
                                           double depth_span, uint32_t shadow_size, bool snap_to_texels,
                                           float out_m_car[16], float& out_texel) {
  double sun_w[3] = {sun_w_in[0], sun_w_in[1], sun_w_in[2]};
  if (!normalize3_d(sun_w)) {
    sun_w[0] = 0.0;
    sun_w[1] = 1.0;
    sun_w[2] = 0.0;
  }
  const double fwd[3] = {-sun_w[0], -sun_w[1], -sun_w[2]};
  const double up_y[3] = {0.0, 1.0, 0.0};
  double right_w[3]{};
  cross3_d(fwd, up_y, right_w);
  if (!normalize3_d(right_w)) {
    const double up_x[3] = {1.0, 0.0, 0.0};
    cross3_d(fwd, up_x, right_w);
    normalize3_d(right_w);
  }
  double across_w[3]{};
  cross3_d(right_w, fwd, across_w);
  normalize3_d(across_w);

  const double safe_r = std::max(radius, 1.0);
  const double safe_d = std::max(depth_span, 100.0);
  const double texel_d = (2.0 * safe_r) / double(std::max(1u, shadow_size));
  out_texel = float(texel_d);

  const double centre_w[3] = {
      eye_w[0] + ahead_w[0] * safe_r * ahead_bias,
      eye_w[1] + ahead_w[1] * safe_r * ahead_bias,
      eye_w[2] + ahead_w[2] * safe_r * ahead_bias,
  };
  double cx_w = dot3_d(centre_w, right_w);
  double cy_w = dot3_d(centre_w, across_w);
  double cz_w = dot3_d(centre_w, sun_w);
  if (snap_to_texels) {
    cx_w = std::round(cx_w / texel_d) * texel_d;
    cy_w = std::round(cy_w / texel_d) * texel_d;
    const double depth_step_d = (2.0 * safe_d) / 1048576.0;
    cz_w = std::round(cz_w / depth_step_d) * depth_step_d;
  }

  const double inv_r = 1.0 / safe_r;
  const double inv_2d = 1.0 / (2.0 * safe_d);
  std::memset(out_m_car, 0, 16u * sizeof(float));
  for (int col = 0; col < 3; ++col) {
    const double b[3] = {model_to_world_d[col * 4 + 0], model_to_world_d[col * 4 + 1], model_to_world_d[col * 4 + 2]};
    out_m_car[col * 4 + 0] = float(dot3_d(right_w, b) * inv_r);
    out_m_car[col * 4 + 1] = float(dot3_d(across_w, b) * inv_r);
    out_m_car[col * 4 + 2] = float(-dot3_d(sun_w, b) * inv_2d);
    out_m_car[col * 4 + 3] = 0.0f;
  }
  const double t_w[3] = {model_to_world_d[12], model_to_world_d[13], model_to_world_d[14]};
  out_m_car[12] = float((dot3_d(right_w, t_w) - cx_w) * inv_r);
  out_m_car[13] = float((dot3_d(across_w, t_w) - cy_w) * inv_r);
  out_m_car[14] = float(0.5 + (cz_w - dot3_d(sun_w, t_w)) * inv_2d);
  out_m_car[15] = 1.0f;
}

struct ShadowWorldPose {
  double model_to_world[16]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  double eye_w[3]{};
  double sun_w[3]{0.0, 1.0, 0.0};
  bool valid = false;
};

struct ShadowPoseRegistry {
  std::mutex mutex;
  std::unordered_map<const void*, ShadowWorldPose> poses;
  std::unordered_map<const void*, SunHysteresisLatch> sun_latches;
};

inline ShadowPoseRegistry& pose_registry() {
  static ShadowPoseRegistry reg;
  return reg;
}

inline void set_world_pose(const void* key, const double model_to_world[16], const double eye_w[3],
                           const float sun_w[3]) {
  if (!key || !model_to_world || !eye_w || !sun_w) return;
  ShadowWorldPose p{};
  std::memcpy(p.model_to_world, model_to_world, sizeof(p.model_to_world));
  for (int k = 0; k < 3; ++k) {
    p.eye_w[k] = eye_w[k];
    p.sun_w[k] = double(sun_w[k]);
  }
  p.valid = true;
  auto& reg = pose_registry();
  std::lock_guard<std::mutex> lk(reg.mutex);
  reg.poses[key] = p;
}

inline bool get_world_pose(const void* key, ShadowWorldPose& out) {
  if (!key) return false;
  auto& reg = pose_registry();
  std::lock_guard<std::mutex> lk(reg.mutex);
  const auto it = reg.poses.find(key);
  if (it == reg.poses.end() || !it->second.valid) return false;
  out = it->second;
  return true;
}

inline bool update_host_sun_latch(const void* key, const double raw_sun_w[3], uint64_t world_gen, double out_sun_w[3]) {
  auto& reg = pose_registry();
  std::lock_guard<std::mutex> lk(reg.mutex);
  auto& st = reg.sun_latches[key];
  const bool changed = update_sun_hysteresis(st, raw_sun_w, world_gen);
  for (int k = 0; k < 3; ++k) out_sun_w[k] = st.dir[k];
  return changed;
}

inline void clear_world_pose(const void* key) {
  if (!key) return;
  auto& reg = pose_registry();
  std::lock_guard<std::mutex> lk(reg.mutex);
  reg.poses.erase(key);
  reg.sun_latches.erase(key);
}

}  // namespace carview::shadow_cascade
