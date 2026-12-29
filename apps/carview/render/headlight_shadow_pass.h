// FH2 Xbox One (Durango ForzaTech) clean-room headlight spot-shadow atlas & frustum math.
// Selects up to 2 (PlayerOnly) or 4 (PlayerAndNearest) active vehicle headlight projectors,
// packs them into a 2x2 512x512 D32 spot-shadow atlas, and provides reference PCF visibility evaluation.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "render/nextgen_settings.h"

namespace carview::modern {

struct HeadlightBeamDesc {
  std::array<float, 3> origin{0.0f, 0.7f, 0.0f};
  std::array<float, 3> dir{0.0f, -0.08f, 1.0f};
  float range_m = 65.0f;
  float fov_rad = 0.85f;
  float power = 1.0f;
  bool is_player = false;
};

struct HeadlightSpotShadowTile {
  uint32_t beam_index = 0;
  uint32_t tile_x = 0;  // 0 or 1 in 2x2 atlas
  uint32_t tile_y = 0;  // 0 or 1 in 2x2 atlas
  float near_m = 0.35f;
  float far_m = 65.0f;
  float view_proj[16]{};  // Column-major perspective spotlight matrix (NDC xy in [-1,1], z in [0,1])
};

// Maximum number of shadow-casting headlight beams allowed by the selected quality tier.
uint32_t max_headlight_shadow_casters(HeadlightShadowsQuality q);

// Builds a column-major perspective view-projection matrix for a headlight spotlight projector.
void build_headlight_spot_frustum(const HeadlightBeamDesc& beam, float near_m, float out_vp[16]);

// Builds an asymmetric-FOV column-major perspective spotlight matrix matching retail automotive
// headlight cookies (tan_x = horizontal half-tan, tan_y = vertical half-tan, NDC z in [0,1]).
void build_headlight_spot_frustum_asym(const std::array<float, 3>& origin, const std::array<float, 3>& dir,
                                       const std::array<float, 3>& up_hint, float near_m, float far_m, float tan_x,
                                       float tan_y, float out_vp[16]);

// Selects and packs up to 2 or 4 prioritized headlight beams into 2x2 atlas tiles.
std::vector<HeadlightSpotShadowTile> select_headlight_shadow_tiles(HeadlightShadowsQuality q,
                                                                   std::span<const HeadlightBeamDesc> beams,
                                                                   const std::array<float, 3>& eye_pos);

// Projects a world-space point into a spotlight tile and evaluates 4-tap PCF depth comparison
// against a single tile depth buffer (tile_res x tile_res linear depth in [0,1]).
float eval_headlight_spot_shadow_pcf(const HeadlightSpotShadowTile& tile, const std::array<float, 3>& world_pos,
                                     std::span<const float> tile_depth, uint32_t tile_res, float bias = 0.002f);

}  // namespace carview::modern
