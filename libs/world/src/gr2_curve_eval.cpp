// Clean-room Granny2 v7 6-format curve evaluators and hierarchical skeleton FK.
#include "world/gr2_curve_eval.h"

#include <algorithm>
#include <cmath>

namespace world {
namespace {

constexpr float kInvSqrt2 = 0.70710678118654752440f;

std::array<float, 4> normalize_quat(std::array<float, 4> q) {
  const float len2 = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
  if (!std::isfinite(len2) || len2 < 1e-12f) return {0.0f, 0.0f, 0.0f, 1.0f};
  const float inv = 1.0f / std::sqrt(len2);
  return {q[0] * inv, q[1] * inv, q[2] * inv, q[3] * inv};
}

std::array<float, 4> nlerp_quat(const std::array<float, 4>& a, const std::array<float, 4>& b, float t) {
  const float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
  const float sign = (dot < 0.0f) ? -1.0f : 1.0f;
  const float u = 1.0f - t;
  return normalize_quat({
      a[0] * u + b[0] * (t * sign),
      a[1] * u + b[1] * (t * sign),
      a[2] * u + b[2] * (t * sign),
      a[3] * u + b[3] * (t * sign),
  });
}

std::array<float, 4> reconstruct_smallest_three(int selector, bool neg_dropped, float a, float b, float c) {
  const float sum_sq = a * a + b * b + c * c;
  const float dropped = std::sqrt(std::max(0.0f, 1.0f - sum_sq)) * (neg_dropped ? -1.0f : 1.0f);
  std::array<float, 4> q{};
  const float vals[3] = {a, b, c};
  int vi = 0;
  for (int comp = 0; comp < 4; ++comp) {
    q[size_t(comp)] = (comp == selector) ? dropped : vals[vi++];
  }
  return normalize_quat(q);
}

template <typename ReadKnotFn>
void find_knot_segment(size_t count, float time_s, ReadKnotFn read_knot, size_t& i0, size_t& i1, float& alpha) {
  if (count <= 1u) {
    i0 = i1 = 0u;
    alpha = 0.0f;
    return;
  }
  if (time_s <= read_knot(0u)) {
    i0 = i1 = 0u;
    alpha = 0.0f;
    return;
  }
  const float last_t = read_knot(count - 1u);
  if (time_s >= last_t) {
    i0 = i1 = count - 1u;
    alpha = 0.0f;
    return;
  }
  size_t lo = 0u, hi = count - 1u;
  while (lo + 1u < hi) {
    const size_t mid = lo + ((hi - lo) >> 1u);
    if (read_knot(mid) <= time_s) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  i0 = lo;
  i1 = hi;
  const float t0 = read_knot(i0);
  const float t1 = read_knot(i1);
  const float dt = t1 - t0;
  alpha = (dt > 1e-6f) ? std::clamp((time_s - t0) / dt, 0.0f, 1.0f) : 0.0f;
}

std::array<float, 16> trs_to_mat4(const Gr2BoneLocalPose& p) {
  const auto q = normalize_quat(p.orientation);
  const float x = q[0], y = q[1], z = q[2], w = q[3];
  const float xx = x * x, yy = y * y, zz = z * z;
  const float xy = x * y, xz = x * z, yz = y * z;
  const float wx = w * x, wy = w * y, wz = w * z;
  const float sx = p.scale[0], sy = p.scale[1], sz = p.scale[2];
  return {
      (1.0f - 2.0f * (yy + zz)) * sx,
      (2.0f * (xy + wz)) * sx,
      (2.0f * (xz - wy)) * sx,
      0.0f,
      (2.0f * (xy - wz)) * sy,
      (1.0f - 2.0f * (xx + zz)) * sy,
      (2.0f * (yz + wx)) * sy,
      0.0f,
      (2.0f * (xz + wy)) * sz,
      (2.0f * (yz - wx)) * sz,
      (1.0f - 2.0f * (xx + yy)) * sz,
      0.0f,
      p.position[0],
      p.position[1],
      p.position[2],
      1.0f,
  };
}

std::array<float, 16> mul_mat4(const std::array<float, 16>& a, const std::array<float, 16>& b) {
  std::array<float, 16> out{};
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      out[size_t(col * 4 + row)] =
          a[size_t(0 * 4 + row)] * b[size_t(col * 4 + 0)] + a[size_t(1 * 4 + row)] * b[size_t(col * 4 + 1)] +
          a[size_t(2 * 4 + row)] * b[size_t(col * 4 + 2)] + a[size_t(3 * 4 + row)] * b[size_t(col * 4 + 3)];
    }
  }
  return out;
}

}  // namespace

std::array<float, 4> decode_gr2_quat_c15u(uint16_t c0, uint16_t c1, uint16_t c2) {
  // Smallest-three 15-bit encoding: top bit of c0 is dropped-component sign,
  // top bits of c1/c2 encode the 2-bit selector [0..3], lower 15 bits hold each component in [-1/sqrt(2), +1/sqrt(2)].
  const bool neg_dropped = (c0 & 0x8000u) != 0u;
  const int selector = int(((c1 >> 15u) & 1u) << 1u) | int((c2 >> 15u) & 1u);
  constexpr float kScale = (2.0f * kInvSqrt2) / 32767.0f;
  const float a = float(c0 & 0x7FFFu) * kScale - kInvSqrt2;
  const float b = float(c1 & 0x7FFFu) * kScale - kInvSqrt2;
  const float c = float(c2 & 0x7FFFu) * kScale - kInvSqrt2;
  return reconstruct_smallest_three(selector, neg_dropped, a, b, c);
}

std::array<float, 4> decode_gr2_quat_c7u(uint8_t c0, uint8_t c1, uint8_t c2) {
  // Smallest-three 7-bit encoding: top bit of c0 is dropped-component sign,
  // top bits of c1/c2 encode the 2-bit selector [0..3], lower 7 bits hold each component in [-1/sqrt(2), +1/sqrt(2)].
  const bool neg_dropped = (c0 & 0x80u) != 0u;
  const int selector = int(((c1 >> 7u) & 1u) << 1u) | int((c2 >> 7u) & 1u);
  constexpr float kScale = (2.0f * kInvSqrt2) / 127.0f;
  const float a = float(c0 & 0x7Fu) * kScale - kInvSqrt2;
  const float b = float(c1 & 0x7Fu) * kScale - kInvSqrt2;
  const float c = float(c2 & 0x7Fu) * kScale - kInvSqrt2;
  return reconstruct_smallest_three(selector, neg_dropped, a, b, c);
}

std::array<float, 3> eval_gr2_curve_vec3(const Gr2CurveData& curve, float time_s,
                                         const std::array<float, 3>& identity) {
  switch (curve.format) {
    case Gr2CurveFormat::kDaIdentity:
      return identity;
    case Gr2CurveFormat::kD3Constant32f:
      if (curve.controls.size() >= 3u) return {curve.controls[0], curve.controls[1], curve.controls[2]};
      return identity;
    case Gr2CurveFormat::kDaK32fC32f: {
      const size_t dim = std::max<size_t>(curve.dim, 3u);
      const size_t n = std::min(curve.knots.size(), curve.controls.size() / dim);
      if (n == 0u) return identity;
      size_t i0 = 0u, i1 = 0u;
      float alpha = 0.0f;
      find_knot_segment(n, time_s, [&](size_t i) { return curve.knots[i]; }, i0, i1, alpha);
      const float u = 1.0f - alpha;
      return {
          curve.controls[i0 * dim + 0u] * u + curve.controls[i1 * dim + 0u] * alpha,
          curve.controls[i0 * dim + 1u] * u + curve.controls[i1 * dim + 1u] * alpha,
          curve.controls[i0 * dim + 2u] * u + curve.controls[i1 * dim + 2u] * alpha,
      };
    }
    default:
      return identity;
  }
}

std::array<float, 4> eval_gr2_curve_quat(const Gr2CurveData& curve, float time_s) {
  constexpr std::array<float, 4> kIdent{0.0f, 0.0f, 0.0f, 1.0f};
  switch (curve.format) {
    case Gr2CurveFormat::kDaIdentity:
      return kIdent;
    case Gr2CurveFormat::kD4Constant32f:
      if (curve.controls.size() >= 4u) {
        return normalize_quat({curve.controls[0], curve.controls[1], curve.controls[2], curve.controls[3]});
      }
      return kIdent;
    case Gr2CurveFormat::kDaK32fC32f: {
      const size_t n = std::min(curve.knots.size(), curve.controls.size() / 4u);
      if (n == 0u) return kIdent;
      size_t i0 = 0u, i1 = 0u;
      float alpha = 0.0f;
      find_knot_segment(n, time_s, [&](size_t i) { return curve.knots[i]; }, i0, i1, alpha);
      const std::array<float, 4> q0{curve.controls[i0 * 4u + 0u], curve.controls[i0 * 4u + 1u],
                                    curve.controls[i0 * 4u + 2u], curve.controls[i0 * 4u + 3u]};
      const std::array<float, 4> q1{curve.controls[i1 * 4u + 0u], curve.controls[i1 * 4u + 1u],
                                    curve.controls[i1 * 4u + 2u], curve.controls[i1 * 4u + 3u]};
      return nlerp_quat(q0, q1, alpha);
    }
    case Gr2CurveFormat::kD4nK16uC15u: {
      const size_t n = std::min(curve.knots_u16.size(), curve.controls_u16.size() / 3u);
      if (n == 0u) return kIdent;
      const float kscale = (std::isfinite(curve.one_over_knot_scale) && curve.one_over_knot_scale > 0.0f)
                               ? curve.one_over_knot_scale
                               : 1.0f;
      size_t i0 = 0u, i1 = 0u;
      float alpha = 0.0f;
      find_knot_segment(n, time_s, [&](size_t i) { return float(curve.knots_u16[i]) * kscale; }, i0, i1, alpha);
      const auto q0 = decode_gr2_quat_c15u(curve.controls_u16[i0 * 3u], curve.controls_u16[i0 * 3u + 1u],
                                           curve.controls_u16[i0 * 3u + 2u]);
      const auto q1 = decode_gr2_quat_c15u(curve.controls_u16[i1 * 3u], curve.controls_u16[i1 * 3u + 1u],
                                           curve.controls_u16[i1 * 3u + 2u]);
      return nlerp_quat(q0, q1, alpha);
    }
    case Gr2CurveFormat::kD4nK8uC7u: {
      const size_t n = std::min(curve.knots_u8.size(), curve.controls_u8.size() / 3u);
      if (n == 0u) return kIdent;
      const float kscale = (std::isfinite(curve.one_over_knot_scale) && curve.one_over_knot_scale > 0.0f)
                               ? curve.one_over_knot_scale
                               : 1.0f;
      size_t i0 = 0u, i1 = 0u;
      float alpha = 0.0f;
      find_knot_segment(n, time_s, [&](size_t i) { return float(curve.knots_u8[i]) * kscale; }, i0, i1, alpha);
      const auto q0 = decode_gr2_quat_c7u(curve.controls_u8[i0 * 3u], curve.controls_u8[i0 * 3u + 1u],
                                          curve.controls_u8[i0 * 3u + 2u]);
      const auto q1 = decode_gr2_quat_c7u(curve.controls_u8[i1 * 3u], curve.controls_u8[i1 * 3u + 1u],
                                          curve.controls_u8[i1 * 3u + 2u]);
      return nlerp_quat(q0, q1, alpha);
    }
    default:
      return kIdent;
  }
}

void compute_gr2_skeleton_fk(std::span<const Gr2SkeletonBone> skeleton, std::span<const Gr2BoneLocalPose> local_poses,
                             std::vector<std::array<float, 16>>& out_world_mats) {
  const size_t n = skeleton.size();
  out_world_mats.resize(n);
  for (size_t i = 0u; i < n; ++i) {
    const Gr2BoneLocalPose& lp = (i < local_poses.size()) ? local_poses[i] : skeleton[i].rest_pose;
    const auto local_m = trs_to_mat4(lp);
    const int32_t parent = skeleton[i].parent_index;
    if (parent >= 0 && size_t(parent) < i) {
      out_world_mats[i] = mul_mat4(out_world_mats[size_t(parent)], local_m);
    } else {
      out_world_mats[i] = local_m;
    }
  }
}

}  // namespace world
