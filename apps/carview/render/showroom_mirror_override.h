// Guest-authoritative rearview mirror camera override (per-Showroom) kept outside showroom.h.
// When the guest supplies mirror_vp and mirror_eye (transformed into car-model space by SceneHost),
// the mirror pass uses them verbatim; otherwise falls back to retail FH1 Draw #996 cabin-eye +5.7 deg frustum.
#pragma once

#include <array>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace carview {

class Showroom;

struct ShowroomMirrorOverride {
  bool valid = false;
  float vp[16]{};
  std::array<float, 3> eye{0.0f, 1.08f, 0.25f};
};

namespace detail {

inline std::mutex& mirror_override_mutex() {
  static std::mutex m;
  return m;
}

inline std::unordered_map<const Showroom*, ShowroomMirrorOverride>& mirror_override_map() {
  static std::unordered_map<const Showroom*, ShowroomMirrorOverride> map;
  return map;
}

inline void make_mirror_fallback_vp(const std::array<float, 3>& eye, const std::array<float, 3>& right,
                                    const std::array<float, 3>& up, const std::array<float, 3>& fwd, float tx, float ty,
                                    float out[16], float z_near) {
  float view[16]{};
  view[0] = right[0];
  view[4] = right[1];
  view[8] = right[2];
  view[12] = -(right[0] * eye[0] + right[1] * eye[1] + right[2] * eye[2]);
  view[1] = up[0];
  view[5] = up[1];
  view[9] = up[2];
  view[13] = -(up[0] * eye[0] + up[1] * eye[1] + up[2] * eye[2]);
  view[2] = -fwd[0];
  view[6] = -fwd[1];
  view[10] = -fwd[2];
  view[14] = fwd[0] * eye[0] + fwd[1] * eye[1] + fwd[2] * eye[2];
  view[15] = 1.0f;

  // Vulkan reversed-Z infinite far plane (matches showroom_env.cpp make_view_proj).
  float proj[16]{};
  proj[0] = 1.0f / tx;
  proj[5] = -1.0f / ty;
  proj[11] = -1.0f;
  proj[14] = z_near;
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      out[c * 4 + r] = proj[0 * 4 + r] * view[c * 4 + 0] + proj[1 * 4 + r] * view[c * 4 + 1] +
                       proj[2 * 4 + r] * view[c * 4 + 2] + proj[3 * 4 + r] * view[c * 4 + 3];
    }
  }
}

}  // namespace detail

inline void set_showroom_mirror_override(const Showroom* owner, const float vp_model[16],
                                         const std::array<float, 3>& eye_model) {
  if (!owner || !vp_model) return;
  ShowroomMirrorOverride ov{};
  ov.valid = true;
  std::memcpy(ov.vp, vp_model, sizeof(ov.vp));
  ov.eye = eye_model;
  std::lock_guard<std::mutex> lk(detail::mirror_override_mutex());
  detail::mirror_override_map()[owner] = ov;
}

inline void clear_showroom_mirror_override(const Showroom* owner) {
  if (!owner) return;
  std::lock_guard<std::mutex> lk(detail::mirror_override_mutex());
  detail::mirror_override_map().erase(owner);
}

inline void store_guest_mirror_vp(bool enabled, const float mirror_vp[16], const std::array<float, 3>& mirror_eye,
                                  bool& out_valid, float out_vp[16], std::array<float, 3>& out_eye) {
  out_valid = false;
  if (!enabled || !mirror_vp) return;
  float norm = 0.0f;
  for (int i = 0; i < 16; ++i) norm += std::isfinite(mirror_vp[i]) ? std::fabs(mirror_vp[i]) : -1e9f;
  if (norm <= 1e-3f) return;
  std::memcpy(out_vp, mirror_vp, 16u * sizeof(float));
  out_eye = mirror_eye;
  out_valid = true;
}

inline void update_showroom_mirror_from_world(const Showroom* owner, bool enabled, bool has_guest_vp,
                                              const float guest_vp[16], const std::array<float, 3>& guest_eye,
                                              const double m_d[16], const double m_inv_d[16]) {
  if (!owner || !enabled || !has_guest_vp) {
    clear_showroom_mirror_override(owner);
    return;
  }
  float vp_model[16]{};
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      double s = 0.0;
      for (int k = 0; k < 4; ++k) s += double(guest_vp[k * 4 + r]) * m_d[c * 4 + k];
      vp_model[c * 4 + r] = float(s);
    }
  }
  const std::array<float, 3> eye_model{
      float(m_inv_d[0] * guest_eye[0] + m_inv_d[4] * guest_eye[1] + m_inv_d[8] * guest_eye[2] + m_inv_d[12]),
      float(m_inv_d[1] * guest_eye[0] + m_inv_d[5] * guest_eye[1] + m_inv_d[9] * guest_eye[2] + m_inv_d[13]),
      float(m_inv_d[2] * guest_eye[0] + m_inv_d[6] * guest_eye[1] + m_inv_d[10] * guest_eye[2] + m_inv_d[14]),
  };
  set_showroom_mirror_override(owner, vp_model, eye_model);
}

inline bool apply_showroom_mirror_camera(const Showroom* owner, bool have_bounds,
                                         const std::array<float, 3>& bounds_max, bool cockpit_camera_active,
                                         float out_eye[4], float out_vp[16]) {
  ShowroomMirrorOverride ov{};
  {
    std::lock_guard<std::mutex> lk(detail::mirror_override_mutex());
    if (auto it = detail::mirror_override_map().find(owner); it != detail::mirror_override_map().end()) {
      ov = it->second;
    }
  }
  if (ov.valid) {
    out_eye[0] = ov.eye[0];
    out_eye[1] = ov.eye[1];
    out_eye[2] = ov.eye[2];
    out_eye[3] = 1.0f;
    std::memcpy(out_vp, ov.vp, 16u * sizeof(float));
    return true;
  }
  // Retail FH1 Draw #996 fallback: cabin mirror height, +5.7 deg upward pitch, tx=0.59244, ty=0.13165.
  const std::array<float, 3> rear_eye = {
      0.0f, have_bounds ? (bounds_max[1] - 0.14f) : 1.08f,
      have_bounds ? (cockpit_camera_active ? bounds_max[2] * 0.20f : bounds_max[2] + 0.15f) : 0.25f};
  const std::array<float, 3> rear_fwd = {0.0f, 0.09932f, 0.99506f};
  const std::array<float, 3> rear_up = {0.0f, 0.99506f, -0.09932f};
  const std::array<float, 3> mright = {-1.0f, 0.0f, 0.0f};
  out_eye[0] = rear_eye[0];
  out_eye[1] = rear_eye[1];
  out_eye[2] = rear_eye[2];
  out_eye[3] = 1.0f;
  detail::make_mirror_fallback_vp(rear_eye, mright, rear_up, rear_fwd, 0.59244f, 0.13165f, out_vp, 0.20f);
  return false;
}

}  // namespace carview
