// FM4 `.fxobj`-driven world material resolver (verified against 421 unpacked FM4 `.fxobj` CTABs).
#include "fm4_material_resolve.h"

#include "fm3_material_resolve.h"

namespace world {
namespace {

bool has_tok(std::string_view s, std::string_view needle) {
  return s.find(needle) != std::string_view::npos;
}

uint32_t classify_fm4_effect_family(std::string_view norm_eff, bool is_sky_model) {
  if (has_tok(norm_eff, "HS_SKY_DIFF_HDRI") || has_tok(norm_eff, "SKY_DIFF_HDRI")) {
    return static_cast<uint32_t>(WorldEffectFamilyId::kFm4HomespaceHdriSky);
  }
  if (is_sky_model || has_tok(norm_eff, "SKY_DIFF") || has_tok(norm_eff, "SKY_")) {
    return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Sky);
  }
  if (has_tok(norm_eff, "SHLDR_")) return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Shoulder);
  if (has_tok(norm_eff, "ROAD_") || has_tok(norm_eff, "RDEDG_") || has_tok(norm_eff, "RDLINE_")) {
    return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Road);
  }
  if (has_tok(norm_eff, "TERR_")) return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Terrain);
  if (has_tok(norm_eff, "BARR_")) return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Barrier);
  if (has_tok(norm_eff, "TREE_") || has_tok(norm_eff, "FOLIAGE") || has_tok(norm_eff, "GRASS")) {
    return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Foliage);
  }
  if (has_tok(norm_eff, "WATER_") || has_tok(norm_eff, "LAKE_")) {
    return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Water);
  }
  if (has_tok(norm_eff, "DECAL") || has_tok(norm_eff, "SKID")) {
    return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Decal);
  }
  return static_cast<uint32_t>(WorldEffectFamilyId::kGeneric);
}

}  // namespace

void refine_fm4_material_and_batch(std::string_view norm_eff, std::string_view sub_mat_lower,
                                   const std::array<uint32_t, 8>& file_slot_tokens,
                                   const std::vector<std::array<float, 4>>& pixel_constants,
                                   const TrackMaterialSettings& track_settings, bool is_sky_model, MeshMaterial& mm,
                                   WorldVisualBatch& batch) {
  // Reuse shared ForzaTech circuit slot bindings (ROAD_BLND_DIFF_SPEC_3, SHLDR_4CLR_BLND_MASK_2,
  // TERR_BLND_*, BARR_SHAD_*, SKY_DIFF_1) verified identical across FM3/FM4 track `.fxobj` CTABs.
  refine_fm3_material_and_batch(norm_eff, sub_mat_lower, file_slot_tokens, pixel_constants, track_settings,
                                is_sky_model, mm, batch);

  mm.mat_consts.shader_flags_hi |= kWmfHiFm4Circuit;
  const uint32_t fam = classify_fm4_effect_family(norm_eff, is_sky_model);
  mm.mat_consts.effect_family_id = fam;

  // Homespace HDRI sky (`HS_SKY_DIFF_HDRI_1` PS[1]/[2]): LogLuv HDRI decode + sky dome pass.
  if (fam == static_cast<uint32_t>(WorldEffectFamilyId::kFm4HomespaceHdriSky)) {
    mm.mat_consts.shader_flags_hi |= kWmfHiFm4HdriLogLuv;
    if (file_slot_tokens[0] != kNoTexture) mm.albedo = file_slot_tokens[0];
    mm.light_map = kNoTexture;
    mm.normal_map = kNoTexture;
    mm.spec_map = kNoTexture;
    mm.blend = Blend::kOpaque;
    batch.material_flags |= kMatSky;
  }

  // Whole-track projected lightmap shaders (`projTrackLightmap` s13 / c212).
  if (has_tok(norm_eff, "PROJLM") || has_tok(norm_eff, "PROJ_LM")) {
    mm.mat_consts.shader_flags_hi |= kWmfHiFm4ProjLightmap;
  }
}

void refine_circuit_material_and_batch(bool is_fm4, std::string_view norm_eff, std::string_view sub_mat_lower,
                                       const std::array<uint32_t, 8>& file_slot_tokens,
                                       const std::vector<std::array<float, 4>>& pixel_constants,
                                       const TrackMaterialSettings& track_settings, bool is_sky_model, MeshMaterial& mm,
                                       WorldVisualBatch& batch) {
  if (is_fm4) {
    refine_fm4_material_and_batch(norm_eff, sub_mat_lower, file_slot_tokens, pixel_constants, track_settings,
                                  is_sky_model, mm, batch);
  } else {
    refine_fm3_material_and_batch(norm_eff, sub_mat_lower, file_slot_tokens, pixel_constants, track_settings,
                                  is_sky_model, mm, batch);
  }
}

}  // namespace world
