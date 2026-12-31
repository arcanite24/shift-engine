// FM4 Autovista *_SLOD articulated bone transforms and distance-tiered guest AI car LOD policy.
#include "render/showroom_autovista_bones.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#ifndef SHIFT_AUTOVISTA_BONES_NO_SHOWROOM
#include "showroom.h"
#endif

namespace carview {
namespace {

float half_to_f32(uint16_t h) {
  const uint32_t sign = (uint32_t(h & 0x8000u)) << 16;
  const uint32_t exp = (h >> 10) & 0x1Fu;
  const uint32_t mant = h & 0x03FFu;
  uint32_t bits = 0u;
  if (exp == 0u) {
    if (mant == 0u) {
      bits = sign;
    } else {
      uint32_t m = mant;
      int e = -14;
      while ((m & 0x0400u) == 0u) {
        m <<= 1;
        --e;
      }
      m &= 0x03FFu;
      bits = sign | (uint32_t(e + 127) << 23) | (m << 13);
    }
  } else if (exp == 31u) {
    bits = sign | 0x7F800000u | (mant << 13);
  } else {
    bits = sign | ((exp + 112u) << 23) | (mant << 13);
  }
  float out = 0.0f;
  std::memcpy(&out, &bits, sizeof(out));
  return out;
}

void mul_mat4(const float a[16], const float b[16], float out[16]) {
  float tmp[16];
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      tmp[c * 4 + r] = a[0 * 4 + r] * b[c * 4 + 0] + a[1 * 4 + r] * b[c * 4 + 1] + a[2 * 4 + r] * b[c * 4 + 2] +
                       a[3 * 4 + r] * b[c * 4 + 3];
    }
  }
  std::memcpy(out, tmp, sizeof(tmp));
}

}  // namespace

bool decode_autovista_bone_matrix(const float trans[3], const uint16_t rot_f16[9], AutovistaBoneMatrix& out) {
  out = AutovistaBoneMatrix{};
  if (!trans || !rot_f16) return false;
  if (!std::isfinite(trans[0]) || !std::isfinite(trans[1]) || !std::isfinite(trans[2])) return false;

  float r[9]{};
  for (int i = 0; i < 9; ++i) {
    r[i] = half_to_f32(rot_f16[i]);
    if (!std::isfinite(r[i])) return false;
  }

  // Row-major 3x3 rotation stored in ShiftAnimBone32 -> column-major 4x4 Vulkan model matrix.
  out.m[0] = r[0];
  out.m[1] = r[3];
  out.m[2] = r[6];
  out.m[3] = 0.0f;
  out.m[4] = r[1];
  out.m[5] = r[4];
  out.m[6] = r[7];
  out.m[7] = 0.0f;
  out.m[8] = r[2];
  out.m[9] = r[5];
  out.m[10] = r[8];
  out.m[11] = 0.0f;
  out.m[12] = trans[0];
  out.m[13] = trans[1];
  out.m[14] = trans[2];
  out.m[15] = 1.0f;
  return true;
}

int autovista_bone_slot_for_anim_part(int8_t anim_part) {
  switch (anim_part) {
    case 11:
      return 0;  // hood / bonnet
    case 13:
      return 1;  // left door
    case 14:
      return 2;  // right door
    case 15:
      return 3;  // trunk / boot / engine cover
    case 1:
      return 4;  // active spoiler / wing
    case 2:
      return 5;  // pop-up lamp pod
    case 7:
      return 6;  // active engine vent
    default:
      return -1;
  }
}

GuestCarLodDecision select_guest_car_lod_tier(bool is_guest, bool force_max_lod, bool low_memory_mode,
                                              bool has_far_draws, float model_lod_scale, float min_inst_d2) {
  GuestCarLodDecision out{};
  const float scale = std::max(model_lod_scale, 0.25f);
#ifdef __ANDROID__
  const float mid_dist = (low_memory_mode ? 32.0f : 55.0f) * scale;
  const float far_dist = (low_memory_mode ? 90.0f : 140.0f) * scale;
  const float far_lod_d = (low_memory_mode ? 24.0f : 45.0f) * scale;
  const float interior_dist = (low_memory_mode ? 28.0f : 48.0f) * scale;
  const float caliper_dist = (low_memory_mode ? 12.0f : 22.0f) * scale;
#elif defined(__APPLE__)
  const float mid_dist = 36.0f * scale;
  const float far_dist = 110.0f * scale;
  const float far_lod_d = 28.0f * scale;
  const float interior_dist = 35.0f * scale;
  const float caliper_dist = 18.0f * scale;
#else
  const float mid_dist = (low_memory_mode ? 48.0f : 90.0f) * scale;
  const float far_dist = (low_memory_mode ? 120.0f : 180.0f) * scale;
  const float far_lod_d = (low_memory_mode ? 40.0f : 75.0f) * scale;
  const float interior_dist = (low_memory_mode ? 42.0f : 75.0f) * scale;
  const float caliper_dist = (low_memory_mode ? 26.0f : 45.0f) * scale;
#endif

  if (force_max_lod && !is_guest) {
    return out;
  }

  // Desktop Preset 4 (`force_max_lod == true`) still tiers distant instanced AI opponents
  // (`is_guest == true`) onto LOD1..LOD4 beyond close-hero range so 12-16 car fields never
  // force full LOD0 geometry across every shadow/env/mirror pass.
  const float eff_far_lod = force_max_lod ? std::max(far_lod_d, 90.0f) : far_lod_d;
  const float eff_mid = force_max_lod ? std::max(mid_dist, 110.0f) : mid_dist;
  const float eff_far = force_max_lod ? std::max(far_dist, 190.0f) : far_dist;
  const float eff_interior = force_max_lod ? 90.0f : interior_dist;
  const float eff_caliper = force_max_lod ? 45.0f : caliper_dist;

  out.use_far_lod = has_far_draws && min_inst_d2 > eff_far_lod * eff_far_lod;
  out.lod_mid = min_inst_d2 > eff_mid * eff_mid;
  out.lod_far = min_inst_d2 > eff_far * eff_far;
  out.skip_interior = is_guest && min_inst_d2 > eff_interior * eff_interior;
  out.skip_caliper = is_guest && min_inst_d2 > eff_caliper * eff_caliper;
  return out;
}

#ifndef SHIFT_AUTOVISTA_BONES_NO_SHOWROOM
size_t Showroom::apply_autovista_bones(std::span<const AutovistaBoneMatrix> bones) {
  size_t updated = 0u;
  auto apply_list = [&](std::vector<Draw>& list) {
    for (auto& d : list) {
      if (d.wheel >= 0 || d.cockpit_role >= 0) continue;
      const int slot = autovista_bone_slot_for_anim_part(d.anim_part);
      if (slot < 0) continue;
      if (bones.empty()) {
        std::memcpy(d.push.model, d.rest_model, sizeof(d.push.model));
        ++updated;
        continue;
      }
      if (size_t(slot) < bones.size()) {
        mul_mat4(bones[size_t(slot)].m, d.rest_model, d.push.model);
        ++updated;
      }
    }
  };
  apply_list(draws_);
  apply_list(far_draws_);
  return updated;
}
#endif

}  // namespace carview
