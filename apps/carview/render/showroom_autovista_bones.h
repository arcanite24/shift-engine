// FM4 Autovista *_SLOD articulated bone transforms and distance-tiered guest AI car LOD policy.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace carview {

// Column-major 4x4 articulated part transform decoded from a 32-byte ShiftAnimBone32.
struct AutovistaBoneMatrix {
  float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

// Decodes IEEE-754 binary16 3x3 rotation + float3 translation into a column-major 4x4 matrix.
// Returns false and resets `out` to identity if any component is non-finite.
bool decode_autovista_bone_matrix(const float trans[3], const uint16_t rot_f16[9], AutovistaBoneMatrix& out);

// Maps an articulated Showroom::Draw role (`anim_part`: 11=hood, 13=door_l, 14=door_r, 15=trunk,
// 1=active_spoiler, 2=popup_lamp, 7=engine_vent) to a canonical guest bone slot index, or -1 if rigid.
int autovista_bone_slot_for_anim_part(int8_t anim_part);

// Distance-tiered LOD selection for instanced guest AI cars vs player hero car.
// Guarantees Desktop Preset 4 (`force_max_lod == true`) preserves full LOD0 on the player car
// and close hero opponents while distant AI opponents (LOD1..LOD4) still tier down cleanly.
struct GuestCarLodDecision {
  bool use_far_lod = false;
  bool lod_mid = false;
  bool lod_far = false;
  bool skip_interior = false;
  bool skip_caliper = false;
};

GuestCarLodDecision select_guest_car_lod_tier(bool is_guest, bool force_max_lod, bool low_memory_mode,
                                              bool has_far_draws, float model_lod_scale, float min_inst_d2);

}  // namespace carview
