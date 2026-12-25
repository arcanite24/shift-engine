// Pure Vulkan-free 4-bone linear-blend skinning for kind-4 animated `.pgeo` meshes.
// Matches retail 32-byte bone palette layout (float32[3] translation + float16[9] row-major 3x3).
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "world/world_anim.h"

namespace world {

struct PgeoBone32 {
  float trans[3]{};
  uint16_t rot_f16[9]{};
  uint16_t pad = 0u;
};
static_assert(sizeof(PgeoBone32) == 32u, "PgeoBone32 must match retail 32-byte bone layout");

struct PgeoUnpackedBone {
  float r[9]{1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f};
  float t[3]{0.0f, 0.0f, 0.0f};
};

struct SkinnedPgeoVertex {
  std::array<float, 3> pos{};
  std::array<float, 3> normal{0.0f, 1.0f, 0.0f};
  std::array<float, 2> uv{0.0f, 0.0f};
};

inline float pgeo_half_to_float(uint16_t h) noexcept {
  const uint32_t sign = uint32_t(h >> 15) << 31;
  const uint32_t exp = (h >> 10) & 0x1Fu;
  const uint32_t mant = h & 0x3FFu;
  uint32_t bits = 0u;
  if (exp == 0u) {
    if (mant == 0u) {
      bits = sign;
    } else {
      const float v = std::ldexp(float(mant), -24);
      std::memcpy(&bits, &v, 4);
      bits |= sign;
    }
  } else if (exp == 31u) {
    bits = sign | 0x7F800000u | (mant << 13);
  } else {
    bits = sign | ((exp + 112u) << 23) | (mant << 13);
  }
  float out = 0.0f;
  std::memcpy(&out, &bits, 4);
  return out;
}

inline uint16_t pgeo_float_to_half(float f) noexcept {
  uint32_t bits = 0u;
  std::memcpy(&bits, &f, 4);
  const uint32_t sign = (bits >> 16) & 0x8000u;
  const int32_t exp = int32_t((bits >> 23) & 0xFFu) - 127 + 15;
  const uint32_t mant = bits & 0x007FFFFFu;
  if (exp <= 0) return uint16_t(sign);
  if (exp >= 31) return uint16_t(sign | 0x7C00u);
  return uint16_t(sign | (uint32_t(exp) << 10) | (mant >> 13));
}

// Evaluates exact retail row-vector 4-bone LBS in object space (before m_scene).
// Returns 0 (failing loudly, never silently falling back to unskinned bind pose) when
// the bone palette is missing or any referenced active bone index is out of range.
inline size_t skin_pgeo_submesh(const AnimatedPgeoSubmesh& sm, const PgeoBone32* bones, uint32_t bone_count,
                                std::vector<SkinnedPgeoVertex>& out, float* out_max_radius = nullptr) {
  out.clear();
  if (out_max_radius) *out_max_radius = 0.0f;
  if (!bones || bone_count == 0u || bone_count > 256u || sm.vertices.empty()) return 0u;

  std::array<PgeoUnpackedBone, 256> palette{};
  for (uint32_t bi = 0u; bi < bone_count; ++bi) {
    PgeoUnpackedBone& dst = palette[bi];
    dst.t[0] = bones[bi].trans[0];
    dst.t[1] = bones[bi].trans[1];
    dst.t[2] = bones[bi].trans[2];
    for (int k = 0; k < 9; ++k) dst.r[k] = pgeo_half_to_float(bones[bi].rot_f16[k]);
  }

  out.resize(sm.vertices.size());
  float max_r2 = 0.25f;
  for (size_t vi = 0u; vi < sm.vertices.size(); ++vi) {
    const auto& v = sm.vertices[vi];
    float ox = 0.0f, oy = 0.0f, oz = 0.0f;
    float onx = 0.0f, ony = 0.0f, onz = 0.0f;
    float w_sum = 0.0f;
    for (int k = 0; k < 4; ++k) {
      const uint8_t wb = v.bone_weights[size_t(k)];
      if (wb == 0u) continue;
      const uint8_t bi = v.bone_indices[size_t(k)];
      if (bi >= bone_count) {
        out.clear();
        return 0u;
      }
      const float w = float(wb) * (1.0f / 255.0f);
      w_sum += w;
      const PgeoUnpackedBone& b = palette[bi];
      const float px = v.pos[0], py = v.pos[1], pz = v.pos[2];
      ox += w * (px * b.r[0] + py * b.r[3] + pz * b.r[6] + b.t[0]);
      oy += w * (px * b.r[1] + py * b.r[4] + pz * b.r[7] + b.t[1]);
      oz += w * (px * b.r[2] + py * b.r[5] + pz * b.r[8] + b.t[2]);
      const float nx = v.normal[0], ny = v.normal[1], nz = v.normal[2];
      onx += w * (nx * b.r[0] + ny * b.r[3] + nz * b.r[6]);
      ony += w * (nx * b.r[1] + ny * b.r[4] + nz * b.r[7]);
      onz += w * (nx * b.r[2] + ny * b.r[5] + nz * b.r[8]);
    }
    if (w_sum <= 1e-4f) {
      out.clear();
      return 0u;
    }
    const float inv_w = (std::fabs(w_sum - 1.0f) > 0.02f) ? (1.0f / w_sum) : 1.0f;
    ox *= inv_w;
    oy *= inv_w;
    oz *= inv_w;
    const float nl = std::sqrt(onx * onx + ony * ony + onz * onz);
    const float inv_n = (nl > 1e-5f) ? (1.0f / nl) : 0.0f;
    out[vi].pos = {ox, oy, oz};
    out[vi].normal = (inv_n > 0.0f) ? std::array<float, 3>{onx * inv_n, ony * inv_n, onz * inv_n}
                                    : std::array<float, 3>{0.0f, 1.0f, 0.0f};
    out[vi].uv = v.uv;
    max_r2 = std::max(max_r2, ox * ox + oy * oy + oz * oz);
  }
  if (out_max_radius) *out_max_radius = std::sqrt(max_r2) + 0.5f;
  return out.size();
}

}  // namespace world
