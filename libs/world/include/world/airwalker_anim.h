#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "world/world_anim.h"

namespace world {

// Disjoint world-texture record ID for retail animatedobjects.zip
// Textures/OBJ_FEST_Airdancer.xds (above kSmashTexBase = 0xC0000000u).
inline constexpr uint32_t kAirwalkerTexRecord = 0xC8000001u;

struct AirwalkerEmitParams {
  float world_x = 0.0f;
  float world_y = 0.0f;
  float world_z = 0.0f;
  float yaw = 0.0f;
  float scale = 1.0f;
  float phase = 0.0f;
  float time_sec = 0.0f;
  float wind_x = 1.0f;
  float wind_z = 0.0f;
  float wind_amp = 0.25f;
  double dist_m = 0.0;
  std::array<float, 3> bounds_min{};
  std::array<float, 3> bounds_max{};
  size_t max_verts_budget = 56000u;
};

// Emits articulated, textured inflatable tube-man (ANIM_Airwalker_001/002.pgeo)
// triangles with pinned base, multi-harmonic S-curve torso sway/twist, raised
// waving "Y" arms, recomputed normals, and preserved retail UV coordinates.
void emit_airwalker_debris(const AnimatedPgeoObject& obj, const AirwalkerEmitParams& params,
                           std::vector<DebrisVertex>& out);

}  // namespace world
