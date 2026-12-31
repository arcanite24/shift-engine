// Smooth high-FPS bone interpolation (3x3 rotation NLERP + translation lerp)
// for 30 Hz guest-authoritative skinned `.pgeo` actors (cutscenes & NPCs).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "world/pgeo_skinning.h"
#include "world/world_anim.h"

namespace shift::forzatech_render {

namespace detail {

inline uint16_t float_to_pgeo_half(float v) noexcept {
  uint32_t f = 0u;
  std::memcpy(&f, &v, sizeof(f));
  const uint32_t sign = (f >> 16u) & 0x8000u;
  const int32_t exp = int32_t((f >> 23u) & 0xFFu) - 127 + 15;
  uint32_t mant = f & 0x007FFFFFu;
  if (exp <= 0) {
    if (exp < -10) return uint16_t(sign);
    mant = (mant | 0x00800000u) >> uint32_t(1 - exp);
    return uint16_t(sign | ((mant + 0x00001000u) >> 13u));
  }
  if (exp >= 31) return uint16_t(sign | 0x7C00u);
  return uint16_t(sign | (uint32_t(exp) << 10u) | ((mant + 0x00001000u) >> 13u));
}

inline uint64_t hash_bone_span(const world::PgeoBone32* bones, uint16_t count) noexcept {
  const auto* q = reinterpret_cast<const uint64_t*>(bones);
  const size_t n64 = size_t(count) * (sizeof(world::PgeoBone32) / sizeof(uint64_t));
  uint64_t h = 14695981039346656037ull ^ (uint64_t(count) << 32u);
  for (size_t i = 0u; i < n64; ++i) {
    h ^= q[i];
    h *= 1099511628211ull;
  }
  return h;
}

inline bool is_orthonormal_rot3x3(const float r[9]) noexcept {
  const float l0 = r[0] * r[0] + r[1] * r[1] + r[2] * r[2];
  const float l1 = r[3] * r[3] + r[4] * r[4] + r[5] * r[5];
  const float l2 = r[6] * r[6] + r[7] * r[7] + r[8] * r[8];
  if (std::fabs(l0 - 1.0f) > 0.12f || std::fabs(l1 - 1.0f) > 0.12f || std::fabs(l2 - 1.0f) > 0.12f) return false;
  const float det =
      r[0] * (r[4] * r[8] - r[5] * r[7]) - r[3] * (r[1] * r[8] - r[2] * r[7]) + r[6] * (r[1] * r[5] - r[2] * r[4]);
  return det > 0.85f && det < 1.15f;
}

inline std::array<float, 4> mat3_to_quat(const float r[9]) noexcept {
  // Row-vector 3x3 layout matching pgeo_skinning: row0=(r0,r1,r2), row1=(r3,r4,r5), row2=(r6,r7,r8).
  // Transpose into standard column-major m[row][col] = r[col*3 + row] for Shepperd extraction.
  const float m00 = r[0], m01 = r[3], m02 = r[6];
  const float m10 = r[1], m11 = r[4], m12 = r[7];
  const float m20 = r[2], m21 = r[5], m22 = r[8];
  const float tr = m00 + m11 + m22;
  float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
  if (tr > 0.0f) {
    const float s = std::sqrt(tr + 1.0f) * 2.0f;
    w = 0.25f * s;
    x = (m21 - m12) / s;
    y = (m02 - m20) / s;
    z = (m10 - m01) / s;
  } else if (m00 > m11 && m00 > m22) {
    const float s = std::sqrt(std::max(1.0f + m00 - m11 - m22, 1e-8f)) * 2.0f;
    w = (m21 - m12) / s;
    x = 0.25f * s;
    y = (m01 + m10) / s;
    z = (m02 + m20) / s;
  } else if (m11 > m22) {
    const float s = std::sqrt(std::max(1.0f + m11 - m00 - m22, 1e-8f)) * 2.0f;
    w = (m02 - m20) / s;
    x = (m01 + m10) / s;
    y = 0.25f * s;
    z = (m12 + m21) / s;
  } else {
    const float s = std::sqrt(std::max(1.0f + m22 - m00 - m11, 1e-8f)) * 2.0f;
    w = (m10 - m01) / s;
    x = (m02 + m20) / s;
    y = (m12 + m21) / s;
    z = 0.25f * s;
  }
  const float inv = 1.0f / std::max(std::sqrt(x * x + y * y + z * z + w * w), 1e-8f);
  return {x * inv, y * inv, z * inv, w * inv};
}

inline void quat_to_mat3(const std::array<float, 4>& q, float r[9]) noexcept {
  const float x = q[0], y = q[1], z = q[2], w = q[3];
  const float xx = x * x, yy = y * y, zz = z * z;
  const float xy = x * y, xz = x * z, yz = y * z;
  const float wx = w * x, wy = w * y, wz = w * z;
  // Store transposed back into row-vector PgeoUnpackedBone layout.
  r[0] = 1.0f - 2.0f * (yy + zz);
  r[1] = 2.0f * (xy + wz);
  r[2] = 2.0f * (xz - wy);
  r[3] = 2.0f * (xy - wz);
  r[4] = 1.0f - 2.0f * (xx + zz);
  r[5] = 2.0f * (yz + wx);
  r[6] = 2.0f * (xz + wy);
  r[7] = 2.0f * (yz - wx);
  r[8] = 1.0f - 2.0f * (xx + yy);
}

inline world::PgeoBone32 lerp_bone32(const world::PgeoBone32& a, const world::PgeoBone32& b, float alpha) noexcept {
  world::PgeoBone32 out{};
  const float t = std::clamp(alpha, 0.0f, 1.0f);
  const float omt = 1.0f - t;
  out.trans[0] = a.trans[0] * omt + b.trans[0] * t;
  out.trans[1] = a.trans[1] * omt + b.trans[1] * t;
  out.trans[2] = a.trans[2] * omt + b.trans[2] * t;
  float ra[9], rb[9], ro[9];
  for (int k = 0; k < 9; ++k) {
    ra[k] = world::pgeo_half_to_float(a.rot_f16[k]);
    rb[k] = world::pgeo_half_to_float(b.rot_f16[k]);
  }
  if (is_orthonormal_rot3x3(ra) && is_orthonormal_rot3x3(rb)) {
    const auto qa = mat3_to_quat(ra);
    auto qb = mat3_to_quat(rb);
    if (qa[0] * qb[0] + qa[1] * qb[1] + qa[2] * qb[2] + qa[3] * qb[3] < 0.0f) {
      for (float& c : qb) c = -c;
    }
    std::array<float, 4> q{qa[0] * omt + qb[0] * t, qa[1] * omt + qb[1] * t, qa[2] * omt + qb[2] * t,
                           qa[3] * omt + qb[3] * t};
    const float inv = 1.0f / std::max(std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]), 1e-8f);
    for (float& c : q) c *= inv;
    quat_to_mat3(q, ro);
  } else {
    for (int k = 0; k < 9; ++k) ro[k] = ra[k] * omt + rb[k] * t;
  }
  for (int k = 0; k < 9; ++k) out.rot_f16[k] = float_to_pgeo_half(ro[k]);
  out.pad = b.pad;
  return out;
}

}  // namespace detail

class AnimBoneInterpolator {
 public:
  void clear() {
    tracks_.clear();
    any_blending_ = false;
  }

  bool has_active_blend() const noexcept { return any_blending_; }

  // Interpolates skinned `.pgeo` bone palettes per `instance_id` and rebinds
  // `inst.skin_bones` to persistent blended storage owned by this interpolator.
  void apply(std::vector<world::AnimatedPgeoInstance>& instances, float dt_s, bool snap_cut) {
    ++frame_epoch_;
    any_blending_ = false;
    std::unordered_map<uint64_t, const world::PgeoBone32*> updated_this_frame;
    for (auto& inst : instances) {
      if (!inst.skin_bones || inst.skin_bone_count == 0u || inst.instance_id == 0u) continue;
      if (const auto uit = updated_this_frame.find(inst.instance_id); uit != updated_this_frame.end()) {
        inst.skin_bones = uit->second;
        continue;
      }
      const auto* src = static_cast<const world::PgeoBone32*>(inst.skin_bones);
      const uint16_t bc = inst.skin_bone_count;
      const uint64_t h = detail::hash_bone_span(src, bc);
      Track& tr = tracks_[inst.instance_id];
      tr.last_epoch = frame_epoch_;

      bool need_snap = snap_cut || tr.curr.size() != size_t(bc);
      if (!need_snap && !tr.curr.empty()) {
        const float dx = src[0].trans[0] - tr.curr[0].trans[0];
        const float dy = src[0].trans[1] - tr.curr[0].trans[1];
        const float dz = src[0].trans[2] - tr.curr[0].trans[2];
        if (dx * dx + dy * dy + dz * dz > 25.0f) need_snap = true;
      }
      if (need_snap) {
        tr.prev.assign(src, src + bc);
        tr.curr.assign(src, src + bc);
        tr.out.assign(src, src + bc);
        tr.curr_hash = h;
        tr.elapsed_s = tr.cadence_s;
        tr.alpha = 1.0f;
      } else {
        if (h != tr.curr_hash) {
          if (tr.elapsed_s > 0.004f && tr.elapsed_s < 0.12f) {
            tr.cadence_s = std::clamp(tr.cadence_s * 0.7f + tr.elapsed_s * 0.3f, 1.0f / 65.0f, 1.0f / 20.0f);
          }
          tr.prev = (tr.alpha >= 0.85f) ? tr.curr : tr.out;
          tr.curr.assign(src, src + bc);
          tr.curr_hash = h;
          tr.elapsed_s = 0.0f;
        }
        if (dt_s > 0.0f) tr.elapsed_s += dt_s;
        tr.alpha = std::clamp(tr.elapsed_s / std::max(tr.cadence_s, 1.0f / 120.0f), 0.0f, 1.0f);
        tr.out.resize(bc);
        if (tr.alpha >= 0.999f) {
          std::memcpy(tr.out.data(), tr.curr.data(), size_t(bc) * sizeof(world::PgeoBone32));
        } else {
          any_blending_ = true;
          for (uint16_t bi = 0u; bi < bc; ++bi) tr.out[bi] = detail::lerp_bone32(tr.prev[bi], tr.curr[bi], tr.alpha);
        }
      }
      updated_this_frame.emplace(inst.instance_id, tr.out.data());
      inst.skin_bones = tr.out.data();
    }
    if ((frame_epoch_ & 63u) == 0u && tracks_.size() > 64u) {
      for (auto it = tracks_.begin(); it != tracks_.end();) {
        if (frame_epoch_ - it->second.last_epoch > 120u)
          it = tracks_.erase(it);
        else
          ++it;
      }
    }
  }

 private:
  struct Track {
    std::vector<world::PgeoBone32> prev;
    std::vector<world::PgeoBone32> curr;
    std::vector<world::PgeoBone32> out;
    uint64_t curr_hash = 0u;
    uint64_t last_epoch = 0u;
    float elapsed_s = 0.0f;
    float cadence_s = 1.0f / 30.0f;
    float alpha = 1.0f;
  };

  std::unordered_map<uint64_t, Track> tracks_;
  uint64_t frame_epoch_ = 0u;
  bool any_blending_ = false;
};

}  // namespace shift::forzatech_render
