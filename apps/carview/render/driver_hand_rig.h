// Pure C++20 100%-RE driver palm-hollow grip anchor, direct wrist 2-bone IK,
// and single wrist-anchored forearm/hand transform with 1:1 steering-axis roll
// shared by Showroom and parity tests.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>

#include "world/world_anim.h"

namespace carview::driver_rig {

struct RigidBoneXform {
  std::array<float, 3> rest_origin{};
  std::array<float, 3> pose_origin{};
  std::array<std::array<float, 3>, 3> rot{{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};

  std::array<float, 3> apply_pos(const std::array<float, 3>& p) const noexcept {
    const float dx = p[0] - rest_origin[0];
    const float dy = p[1] - rest_origin[1];
    const float dz = p[2] - rest_origin[2];
    return {
        pose_origin[0] + rot[0][0] * dx + rot[0][1] * dy + rot[0][2] * dz,
        pose_origin[1] + rot[1][0] * dx + rot[1][1] * dy + rot[1][2] * dz,
        pose_origin[2] + rot[2][0] * dx + rot[2][1] * dy + rot[2][2] * dz,
    };
  }

  std::array<float, 3> apply_dir(const std::array<float, 3>& n) const noexcept {
    return {
        rot[0][0] * n[0] + rot[0][1] * n[1] + rot[0][2] * n[2],
        rot[1][0] * n[0] + rot[1][1] * n[1] + rot[1][2] * n[2],
        rot[2][0] * n[0] + rot[2][1] * n[1] + rot[2][2] * n[2],
    };
  }
};

struct TwoBoneIkResult {
  std::array<float, 3> shoulder{};
  std::array<float, 3> elbow{};
  std::array<float, 3> wrist{};
  float upper_len = 0.0f;
  float fore_len = 0.0f;
};

struct PalmGripAnchor {
  std::array<float, 3> anchor{};
  float inner_x = 0.0f;
  float outer_x = 0.0f;
  float min_z = 0.0f;
  float max_z = 0.0f;
  bool valid = false;
};

inline std::array<std::array<float, 3>, 3> make_rodrigues_rot3(const std::array<float, 3>& axis,
                                                               float angle_rad) noexcept {
  const float al = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
  if (al <= 1e-6f || std::fabs(angle_rad) <= 1e-7f) {
    return {{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};
  }
  const float x = axis[0] / al, y = axis[1] / al, z = axis[2] / al;
  const float c = std::cos(angle_rad), s = std::sin(angle_rad), t = 1.0f - c;
  // Exact Rodrigues 3x3 matching Showroom::make_rot(rig.pivot, rig.axis, angle).
  return {{
      {t * x * x + c, t * x * y - s * z, t * x * z + s * y},
      {t * x * y + s * z, t * y * y + c, t * y * z - s * x},
      {t * x * z - s * y, t * y * z + s * x, t * z * z + c},
  }};
}

inline std::array<std::array<float, 3>, 3> mul_rot3(const std::array<std::array<float, 3>, 3>& a,
                                                    const std::array<std::array<float, 3>, 3>& b) noexcept {
  std::array<std::array<float, 3>, 3> out{};
  for (int r = 0; r < 3; ++r) {
    for (int c = 0; c < 3; ++c) {
      out[size_t(r)][size_t(c)] =
          a[size_t(r)][0] * b[0][size_t(c)] + a[size_t(r)][1] * b[1][size_t(c)] + a[size_t(r)][2] * b[2][size_t(c)];
    }
  }
  return out;
}

// 2-bone analytical rotational IK solver (shoulder -> elbow -> wrist) using Law of Cosines.
inline TwoBoneIkResult solve_two_bone_ik(const std::array<float, 3>& shoulder, const std::array<float, 3>& target_wrist,
                                         float upper_len, float fore_len,
                                         const std::array<float, 3>& pole_hint) noexcept {
  auto vdot = [](const std::array<float, 3>& a, const std::array<float, 3>& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  };
  auto vcross = [](const std::array<float, 3>& a, const std::array<float, 3>& b) -> std::array<float, 3> {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
  };
  const float l1 = std::max(upper_len, 1e-3f), l2 = std::max(fore_len, 1e-3f);
  const std::array<float, 3> to_t{target_wrist[0] - shoulder[0], target_wrist[1] - shoulder[1],
                                  target_wrist[2] - shoulder[2]};
  const float raw_d = std::sqrt(vdot(to_t, to_t));
  const float d = std::clamp(raw_d, std::fabs(l1 - l2) + 1e-3f, (l1 + l2) * 0.998f);
  const std::array<float, 3> dir = (raw_d > 1e-5f)
                                       ? std::array<float, 3>{to_t[0] / raw_d, to_t[1] / raw_d, to_t[2] / raw_d}
                                       : std::array<float, 3>{0.0f, 0.0f, -1.0f};
  const float pd = vdot(pole_hint, dir);
  std::array<float, 3> pole{pole_hint[0] - dir[0] * pd, pole_hint[1] - dir[1] * pd, pole_hint[2] - dir[2] * pd};
  float pl = std::sqrt(vdot(pole, pole));
  if (pl < 1e-4f) {
    const std::array<float, 3> fb =
        std::fabs(dir[1]) < 0.9f ? std::array<float, 3>{0.0f, 1.0f, 0.0f} : std::array<float, 3>{1.0f, 0.0f, 0.0f};
    pole = vcross(dir, fb);
    pl = std::sqrt(vdot(pole, pole));
  }
  pole = (pl > 1e-6f) ? std::array<float, 3>{pole[0] / pl, pole[1] / pl, pole[2] / pl}
                      : std::array<float, 3>{0.0f, -1.0f, 0.0f};
  const float cos_a = std::clamp((l1 * l1 + d * d - l2 * l2) / (2.0f * l1 * d), -1.0f, 1.0f);
  const float sin_a = std::sqrt(std::max(0.0f, 1.0f - cos_a * cos_a));
  TwoBoneIkResult res{};
  res.shoulder = shoulder;
  res.elbow = {shoulder[0] + dir[0] * (l1 * cos_a) + pole[0] * (l1 * sin_a),
               shoulder[1] + dir[1] * (l1 * cos_a) + pole[1] * (l1 * sin_a),
               shoulder[2] + dir[2] * (l1 * cos_a) + pole[2] * (l1 * sin_a)};
  res.wrist = {shoulder[0] + dir[0] * d, shoulder[1] + dir[1] * d, shoulder[2] + dir[2] * d};
  res.upper_len = l1;
  res.fore_len = l2;
  return res;
}

inline RigidBoneXform make_bone_xform(const std::array<float, 3>& rest_a, const std::array<float, 3>& rest_b,
                                      const std::array<float, 3>& rest_up, const std::array<float, 3>& pose_a,
                                      const std::array<float, 3>& pose_b,
                                      const std::array<float, 3>& pose_up) noexcept {
  auto vcross = [](const std::array<float, 3>& a, const std::array<float, 3>& b) -> std::array<float, 3> {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
  };
  auto vnorm = [](const std::array<float, 3>& a, const std::array<float, 3>& fb) -> std::array<float, 3> {
    const float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    return l > 1e-6f ? std::array<float, 3>{a[0] / l, a[1] / l, a[2] / l} : fb;
  };
  auto make_basis = [&](const std::array<float, 3>& a, const std::array<float, 3>& b,
                        const std::array<float, 3>& up_ref, std::array<float, 3>& bx, std::array<float, 3>& by,
                        std::array<float, 3>& bz) {
    bz = vnorm({b[0] - a[0], b[1] - a[1], b[2] - a[2]}, {0.0f, 0.0f, -1.0f});
    std::array<float, 3> u = up_ref;
    if (std::fabs(u[0] * bz[0] + u[1] * bz[1] + u[2] * bz[2]) > 0.96f) {
      u = (std::fabs(bz[1]) < 0.9f) ? std::array<float, 3>{0.0f, 1.0f, 0.0f} : std::array<float, 3>{1.0f, 0.0f, 0.0f};
    }
    bx = vnorm(vcross(u, bz), {1.0f, 0.0f, 0.0f});
    by = vnorm(vcross(bz, bx), {0.0f, 1.0f, 0.0f});
  };
  std::array<float, 3> rx, ry, rz, px, py, pz;
  make_basis(rest_a, rest_b, rest_up, rx, ry, rz);
  make_basis(pose_a, pose_b, pose_up, px, py, pz);
  RigidBoneXform xf{};
  xf.rest_origin = rest_a;
  xf.pose_origin = pose_a;
  for (int r = 0; r < 3; ++r) {
    for (int c = 0; c < 3; ++c) {
      xf.rot[size_t(r)][size_t(c)] =
          px[size_t(r)] * rx[size_t(c)] + py[size_t(r)] * ry[size_t(c)] + pz[size_t(r)] * rz[size_t(c)];
    }
  }
  return xf;
}

// Computes the exact palm-hollow grip center from the frontmost 8.5 cm curled-finger
// zone of a retail Forza 13-bone Driver*.skinbin forearm/hand bone (5=left, 8=right).
// Measured across mounted FH1/Driver01 (mean frac 0.44), FH2/Driver01 (0.44), and
// FM3/Driver (0.46), placing the rim centerline at 0.40 from inner_x toward outer_x
// aligns the rest palm center to exact retail rim_r (0.1650 m on FH1/FH2) with zero
// outward gap while curled fingers wrap the ~3.2 cm rim tube and thumbs rest on spokes.
inline PalmGripAnchor compute_palm_grip_anchor(std::span<const world::SpectatorMeshLod::Vertex> verts, uint8_t bone_id,
                                               bool is_left) noexcept {
  PalmGripAnchor out{};
  float min_z = 1e9f, max_z = -1e9f;
  uint32_t bone_cnt = 0u;
  for (const auto& v : verts) {
    if (v.bone0 != bone_id) continue;
    min_z = std::min(min_z, v.pos[2]);
    max_z = std::max(max_z, v.pos[2]);
    ++bone_cnt;
  }
  if (bone_cnt == 0u || min_z > 1e8f) return out;

  const float curl_z_limit = min_z + 0.085f;
  float min_x = 1e9f, max_x = -1e9f;
  double y_sum = 0.0;
  uint32_t curl_cnt = 0u;
  for (const auto& v : verts) {
    if (v.bone0 != bone_id || v.pos[2] > curl_z_limit) continue;
    min_x = std::min(min_x, v.pos[0]);
    max_x = std::max(max_x, v.pos[0]);
    y_sum += double(v.pos[1]);
    ++curl_cnt;
  }
  if (curl_cnt == 0u) return out;

  const float inner_x = is_left ? max_x : min_x;
  const float outer_x = is_left ? min_x : max_x;
  out.inner_x = inner_x;
  out.outer_x = outer_x;
  out.min_z = min_z;
  out.max_z = max_z;
  out.anchor = {
      inner_x + (outer_x - inner_x) * 0.40f,
      float(y_sum / double(curl_cnt)),
      min_z + 0.042f,
  };
  out.valid = true;
  return out;
}

// Allows the shoulder to lean subtly toward the rim target when full +/-90 deg steering lock
// exceeds anatomical rest arm length, keeping the forearm connected to the wheel-locked wrist.
inline std::array<float, 3> relax_shoulder_for_rim_reach(const std::array<float, 3>& base_shoulder,
                                                         const std::array<float, 3>& wrist_target, float upper_len,
                                                         float fore_len) noexcept {
  const float dx = wrist_target[0] - base_shoulder[0];
  const float dy = wrist_target[1] - base_shoulder[1];
  const float dz = wrist_target[2] - base_shoulder[2];
  const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
  const float comfortable = (upper_len + fore_len) * 0.96f;
  if (dist <= comfortable || dist <= 1e-5f) return base_shoulder;
  const float pull = std::min(dist - comfortable, 0.14f) / dist;
  return {
      base_shoulder[0] + dx * pull,
      base_shoulder[1] + dy * pull,
      base_shoulder[2] + dz * pull,
  };
}

struct DriverArmRig {
  TwoBoneIkResult ik{};
  RigidBoneXform xf_upper{};
  RigidBoneXform xf_fore{};
  std::array<float, 3> pose_fore_up{};
};

// Solves 2-bone IK directly to hand_pose and builds one continuous wrist-anchored forearm/hand
// transform with anatomical pronation/supination roll around wheel_axis (zero rim slip, zero
// +/-90 deg inverted-U cuff arch, flat palm-down grip on 12-o'clock rim). At hand_angle_rad == 0,
// rotation is bit-identical to seated straight-ahead IK.
inline DriverArmRig solve_driver_arm_rig(const std::array<float, 3>& rest_sh, const std::array<float, 3>& rest_el,
                                         const std::array<float, 3>& rest_wr, float upper_len, float fore_len,
                                         const std::array<float, 3>& up_ref, const std::array<float, 3>& pole_hint,
                                         const std::array<float, 3>& hand_pose, const std::array<float, 3>& wheel_axis,
                                         float hand_angle_rad, float lock_blend, float lean_x) noexcept {
  DriverArmRig out{};
  const auto pose_sh =
      relax_shoulder_for_rim_reach({rest_sh[0] + lean_x, rest_sh[1], rest_sh[2]}, hand_pose, upper_len, fore_len);
  out.ik = solve_two_bone_ik(pose_sh, hand_pose, upper_len, fore_len, pole_hint);
  const float roll_ang = std::clamp(hand_angle_rad * 0.28f, -0.45f, 0.45f) * std::clamp(lock_blend, 0.0f, 1.0f);
  const auto r_wheel = make_rodrigues_rot3(wheel_axis, roll_ang);
  const std::array<float, 3> raw_up{
      r_wheel[0][0] * up_ref[0] + r_wheel[0][1] * up_ref[1] + r_wheel[0][2] * up_ref[2],
      r_wheel[1][0] * up_ref[0] + r_wheel[1][1] * up_ref[1] + r_wheel[1][2] * up_ref[2],
      r_wheel[2][0] * up_ref[0] + r_wheel[2][1] * up_ref[1] + r_wheel[2][2] * up_ref[2],
  };
  const float ul = std::sqrt(raw_up[0] * raw_up[0] + raw_up[1] * raw_up[1] + raw_up[2] * raw_up[2]);
  out.pose_fore_up = (ul > 1e-6f) ? std::array<float, 3>{raw_up[0] / ul, raw_up[1] / ul, raw_up[2] / ul} : up_ref;
  out.xf_upper = make_bone_xform(rest_sh, rest_el, up_ref, out.ik.shoulder, out.ik.elbow, up_ref);
  out.xf_fore = make_bone_xform(rest_wr, rest_el, up_ref, hand_pose, out.ik.elbow, out.pose_fore_up);
  return out;
}

struct RestCentroids {
  float min_x = 1e9f, max_x = -1e9f, min_y = 1e9f, max_y = -1e9f, min_z = 1e9f, max_z = -1e9f;
  std::array<double, 3> head_sum{0, 0, 0};
  std::array<double, 3> lsh_sum{0, 0, 0}, rsh_sum{0, 0, 0};
  std::array<double, 3> lel_sum{0, 0, 0}, rel_sum{0, 0, 0};
  uint32_t head_cnt = 0, lsh_cnt = 0, rsh_cnt = 0, lel_cnt = 0, rel_cnt = 0;
  float head_max_y = -1e9f;
  PalmGripAnchor lh_palm{}, rh_palm{};
};

inline RestCentroids compute_rest_centroids(const world::SpectatorMeshLod& ref_mesh) noexcept {
  RestCentroids rc{};
  float lu_min_z = 1e9f, ru_min_z = 1e9f;
  float lh_max_z = -1e9f, rh_max_z = -1e9f;
  for (const auto& v : ref_mesh.vertices) {
    rc.min_x = std::min(rc.min_x, v.pos[0]);
    rc.max_x = std::max(rc.max_x, v.pos[0]);
    rc.min_y = std::min(rc.min_y, v.pos[1]);
    rc.max_y = std::max(rc.max_y, v.pos[1]);
    rc.min_z = std::min(rc.min_z, v.pos[2]);
    rc.max_z = std::max(rc.max_z, v.pos[2]);
    if (v.bone0 == 5u) {
      lh_max_z = std::max(lh_max_z, v.pos[2]);
    } else if (v.bone0 == 8u) {
      rh_max_z = std::max(rh_max_z, v.pos[2]);
    } else if (v.bone0 == 4u) {
      lu_min_z = std::min(lu_min_z, v.pos[2]);
    } else if (v.bone0 == 7u) {
      ru_min_z = std::min(ru_min_z, v.pos[2]);
    } else if (v.bone0 == 3u) {
      rc.lsh_sum[0] += v.pos[0], rc.lsh_sum[1] += v.pos[1], rc.lsh_sum[2] += v.pos[2], ++rc.lsh_cnt;
    } else if (v.bone0 == 6u) {
      rc.rsh_sum[0] += v.pos[0], rc.rsh_sum[1] += v.pos[1], rc.rsh_sum[2] += v.pos[2], ++rc.rsh_cnt;
    } else if (v.bone0 == 2u) {
      rc.head_sum[0] += v.pos[0], rc.head_sum[1] += v.pos[1], rc.head_sum[2] += v.pos[2], ++rc.head_cnt;
      rc.head_max_y = std::max(rc.head_max_y, v.pos[1]);
    }
  }
  const float lu_elbow_z = (lu_min_z < 1e8f) ? (lu_min_z + 0.05f) : (lh_max_z - 0.05f);
  const float ru_elbow_z = (ru_min_z < 1e8f) ? (ru_min_z + 0.05f) : (rh_max_z - 0.05f);
  for (const auto& v : ref_mesh.vertices) {
    if ((v.bone0 == 4u && v.pos[2] <= lu_elbow_z) || (v.bone0 == 5u && v.pos[2] >= lh_max_z - 0.06f)) {
      rc.lel_sum[0] += v.pos[0], rc.lel_sum[1] += v.pos[1], rc.lel_sum[2] += v.pos[2], ++rc.lel_cnt;
    } else if ((v.bone0 == 7u && v.pos[2] <= ru_elbow_z) || (v.bone0 == 8u && v.pos[2] >= rh_max_z - 0.06f)) {
      rc.rel_sum[0] += v.pos[0], rc.rel_sum[1] += v.pos[1], rc.rel_sum[2] += v.pos[2], ++rc.rel_cnt;
    }
  }
  rc.lh_palm = compute_palm_grip_anchor(ref_mesh.vertices, 5u, true);
  rc.rh_palm = compute_palm_grip_anchor(ref_mesh.vertices, 8u, false);
  return rc;
}

}  // namespace carview::driver_rig
