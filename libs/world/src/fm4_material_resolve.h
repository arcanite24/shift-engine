// FM4 `.fxobj`-driven world material resolver (421 retail Disc 1 + TU4 shaders).
#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include "world/world.h"
#include "world/world_backend.h"

namespace world {

// Refines resolved world material and batch properties for FM4 circuit & Homespace `.fxobj`
// shaders (`ROAD_*`, `RDEDG_*`, `RDLINE_*`, `SHLDR_*`, `TERR_*`, `BARR_*`, `SKY_DIFF_1`,
// `HS_SKY_DIFF_HDRI_1`, `PROJ_*`, `TREE_*`, `WATER_*`), populating `shader_flags_hi` and
// `effect_family_id` cleanly without colliding with FM3's linear-fog shader path.
void refine_fm4_material_and_batch(std::string_view norm_eff, std::string_view sub_mat_lower,
                                   const std::array<uint32_t, 8>& file_slot_tokens,
                                   const std::vector<std::array<float, 4>>& pixel_constants,
                                   const TrackMaterialSettings& track_settings, bool is_sky_model, MeshMaterial& mm,
                                   WorldVisualBatch& batch);

// Dispatches circuit material refinement to FM4 or FM3 without growing world_backend.cpp.
void refine_circuit_material_and_batch(bool is_fm4, std::string_view norm_eff, std::string_view sub_mat_lower,
                                       const std::array<uint32_t, 8>& file_slot_tokens,
                                       const std::vector<std::array<float, 4>>& pixel_constants,
                                       const TrackMaterialSettings& track_settings, bool is_sky_model, MeshMaterial& mm,
                                       WorldVisualBatch& batch);

}  // namespace world
