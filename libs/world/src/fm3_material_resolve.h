#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include "world/world.h"
#include "world/world_backend.h"

namespace world {

// Refines resolved world material and batch properties for FM3 circuit track shaders
// (ROAD_*, RDEDG_*, RDLINE_*, SHLDR_*, TERR_*, BARR_SHAD_*, SKY_DIFF_1) that predate FH1's H_* naming.
void refine_fm3_material_and_batch(std::string_view norm_eff, std::string_view sub_mat_lower,
                                   const std::array<uint32_t, 8>& file_slot_tokens,
                                   const std::vector<std::array<float, 4>>& pixel_constants,
                                   const TrackMaterialSettings& track_settings, bool is_sky_model, MeshMaterial& mm,
                                   WorldVisualBatch& batch);

}  // namespace world
