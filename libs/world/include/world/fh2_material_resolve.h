#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include "world/world.h"

namespace world {

// Refines FH2 Sumo & extended world effects (H_VBLND3_*_SUMO, SEA_ANIM*, foliage,
// _LM_* variant suffixes, and slot-3 emissive maps) strictly per verified .fxobj CTAB
// and pixel-shader microcode contracts.
void refine_fh2_sumo_material(std::string_view norm_eff, std::string_view sub_mat_lower,
                              const std::array<uint32_t, 8>& slot_tokens,
                              const std::array<uint32_t, 8>& file_slot_tokens,
                              const std::vector<std::array<float, 4>>& pixel_constants,
                              const TrackMaterialSettings& track_settings, MeshMaterial& mm);

}  // namespace world
