#include "world/fh2_material_resolve.h"

#include <algorithm>
#include <cmath>

namespace world {
namespace {

bool starts_with(std::string_view s, std::string_view prefix) {
  return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

bool has_sub(std::string_view s, std::string_view tok) {
  return s.find(tok) != std::string_view::npos;
}

bool is_bark_material(std::string_view sub_mat_lower) {
  return has_sub(sub_mat_lower, "bark") || has_sub(sub_mat_lower, "trunk") || has_sub(sub_mat_lower, "wood") ||
         has_sub(sub_mat_lower, "log") || has_sub(sub_mat_lower, "stump");
}

void refine_sumo_vblnd3(std::string_view norm_eff, const std::array<uint32_t, 8>& slot_tokens,
                        const std::array<uint32_t, 8>& file_slot_tokens,
                        const std::vector<std::array<float, 4>>& pixel_constants,
                        const TrackMaterialSettings& track_settings, MeshMaterial& mm) {
  mm.layers = Layers::kVertexBlend;
  mm.mat_consts.shader_flags_hi |= kWmfHiSumoVblnd3;
  // None of the FH2 H_VBLND3_*_SUMO shaders bind a Layer-B normal map at slot 4.
  mm.material_flags &= ~kMatFlagSpecIsNormB;
  mm.mat_consts.shader_flags &= ~kWmfSpecIsNormB;

  if (mm.layer_b == kNoTexture) {
    mm.layer_b = (file_slot_tokens[1] != kNoTexture) ? file_slot_tokens[1] : slot_tokens[1];
  }

  const bool is_112 = has_sub(norm_eff, "_112_");
  const bool is_122 = has_sub(norm_eff, "_122_");
  if (is_112) {
    mm.mat_consts.shader_flags_hi |= kWmfHiSumoLayerCUv1;
  } else if (is_122) {
    mm.mat_consts.shader_flags_hi |= (kWmfHiSumoLayerBUv1 | kWmfHiSumoLayerCUv1);
  }

  const bool has_noise = has_sub(norm_eff, "_NOISE");
  const bool has_mask = has_sub(norm_eff, "_MASK");
  const bool has_noise_or_mask = has_noise || has_mask;
  const bool is_modulate = has_sub(norm_eff, "_MODULATE") || has_sub(norm_eff, "_MOD_");
  const bool has_norm = has_sub(norm_eff, "_NORM");
  const bool has_norm1fade = has_sub(norm_eff, "_NORM1FADE");
  const bool has_ao = has_sub(norm_eff, "_AO");

  // Exact CTAB s5 = Blend_CSampler: always bind even when layer_c shares a texture token with A or B.
  uint32_t lc = file_slot_tokens[5];
  if (lc == kNoTexture && !has_noise_or_mask) lc = file_slot_tokens[2];
  if (lc != kNoTexture) {
    mm.layer_c = lc;
    if (pixel_constants.size() > 1u) {
      const auto& c1 = pixel_constants[1];
      const float cx =
          (std::fabs(c1[0]) > 1e-4f && std::fabs(c1[0]) <= 16.0f && std::isfinite(c1[0])) ? c1[0] : mm.tiling[2];
      const float cy =
          (std::fabs(c1[1]) > 1e-4f && std::fabs(c1[1]) <= 16.0f && std::isfinite(c1[1])) ? c1[1] : mm.tiling[3];
      mm.tiling_c = {cx, cy};
    } else {
      mm.tiling_c = {mm.tiling[2], mm.tiling[3]};
    }
  }

  // Exact CTAB s2 = Noise_Sampler on _NOISE/_MASK variants (c4 contrast/noise blend).
  if (has_noise_or_mask && file_slot_tokens[2] != kNoTexture) {
    mm.splat = file_slot_tokens[2];
    mm.is_road |= (kRoadSurface | kRoadNoise);
    mm.mat_consts.shader_flags |= kWmfRoadNoise;
  } else if (!has_noise_or_mask) {
    // Non-NOISE H_VBLND3_*_SUMO shaders have no c4 register and use linear saturate(COLOR0.rg).
    mm.mat_consts.shader_flags &= ~kWmfHasRoadC4;
  }

  // Exact CTAB s3 = NormalMapSampler on _NORM* variants; _NORM1FADE multiplies strength by (1-wb)*(1-wc).
  if (has_norm && file_slot_tokens[3] != kNoTexture) {
    mm.normal_map = file_slot_tokens[3];
    if (has_norm1fade) mm.mat_consts.shader_flags |= kWmfNm1Only;
  }

  // Exact CTAB split:
  //   MODULATE/_MOD_: s4 = AO_Sampler, s6 = Modulate_Sampler ((2*mod - 1)*COLOR0.a + 1).
  //   Non-MODULATE:   s6 = AO_Sampler, no Modulate_Sampler.
  if (is_modulate) {
    mm.is_road |= kRoadSurface;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    mm.mat_consts.shader_flags_hi |= kWmfHiSumoModulate2x;
    if (is_122) mm.mat_consts.shader_flags_hi |= kWmfHiSumoModUv1;
    if (file_slot_tokens[6] != kNoTexture) {
      mm.spec_map = file_slot_tokens[6];
      mm.is_road |= kRoadModulate;
      mm.mat_consts.shader_flags |= kWmfRoadModulate;
    } else {
      mm.spec_map = kNoTexture;
    }
    if (has_ao) mm.ao_map = file_slot_tokens[4];
  } else {
    mm.spec_map = kNoTexture;
    if (has_ao) {
      mm.ao_map = (file_slot_tokens[6] != kNoTexture) ? file_slot_tokens[6] : kNoTexture;
    }
  }
}

}  // namespace

void refine_fh2_sumo_material(std::string_view norm_eff, std::string_view sub_mat_lower,
                              const std::array<uint32_t, 8>& slot_tokens,
                              const std::array<uint32_t, 8>& file_slot_tokens,
                              const std::vector<std::array<float, 4>>& pixel_constants,
                              const TrackMaterialSettings& track_settings, MeshMaterial& mm) {
  // 1. Lightmap suffixes followed by variant tags (e.g. *_LM_SUMO_2) or non-trailing _LM.
  const bool eff_has_lm = norm_eff.ends_with("_LM") || has_sub(norm_eff, "_LM_");
  if (eff_has_lm && mm.light_map == kNoTexture) {
    const uint32_t lm_tok = (file_slot_tokens[7] != kNoTexture) ? file_slot_tokens[7] : slot_tokens[7];
    if (lm_tok != kNoTexture) {
      mm.light_map = lm_tok;
      if (pixel_constants.size() > 3u) {
        mm.emissive_force = std::clamp(pixel_constants[3][3], 0.0f, 1.0f);
      }
      mm.lightmap_scale = track_settings.lightmap_scale;
      mm.lightmap_ao_floor = track_settings.lightmap_ao_floor;
      mm.material_flags |= kMatFlagHasLmParams;
    }
  }

  // 2. 3-layer Sumo vertex-blended terrain/road shaders (H_VBLND3_*_SUMO).
  if (starts_with(norm_eff, "H_VBLND3")) {
    refine_sumo_vblnd3(norm_eff, slot_tokens, file_slot_tokens, pixel_constants, track_settings, mm);
  }

  // 3. FH2 Mediterranean coastal water (SEA_ANIM_NORM_GRAD_REFL_2/3: s0=cube, s1=normal, s2=NoiseMapSampler->splat).
  if (has_sub(norm_eff, "SEA_ANIM")) {
    mm.albedo = kNoTexture;
    mm.is_water = 1u;
    mm.blend = Blend::kAlpha;
    if (mm.normal_map == kNoTexture) mm.normal_map = file_slot_tokens[1];
    if (mm.splat == kNoTexture) mm.splat = file_slot_tokens[2];
    mm.layer_b = kNoTexture;
    mm.mat_consts.shader_flags &= ~kWmfWaterNormalB;
    if (mm.mat_consts.cubemap_tex_record == kNoTexture && file_slot_tokens[0] != kNoTexture) {
      mm.mat_consts.cubemap_tex_record = file_slot_tokens[0];
      mm.mat_consts.shader_flags |= kWmfWaterCube;
    }
    mm.mat_consts.shader_flags_hi |= kWmfHiSeaAnim;
    if (has_sub(norm_eff, "_3")) mm.mat_consts.shader_flags_hi |= kWmfHiSeaAnimFoam;
  }

  // 4. FH2 foliage effects (H_FOLIAGE*, DIFF_TREEBEND*, TREE_DIFF_*); keep bark/trunks opaque.
  if (has_sub(norm_eff, "FOLIAGE") || has_sub(norm_eff, "TREE")) {
    if (!is_bark_material(sub_mat_lower) && mm.blend == Blend::kOpaque) mm.blend = Blend::kCoverage;
    if (has_sub(norm_eff, "_NORM") && mm.normal_map == kNoTexture && file_slot_tokens[1] != kNoTexture) {
      mm.normal_map = file_slot_tokens[1];
    }
  }

  // 5. Day/night emissive effects: bind strictly from EmissiveMapSampler (slot 3),
  // never stealing slot 2 (Cube_MapSampler on H_DIFF_SPEC_REFL_EMISSIVE_AO_4_LM).
  if (has_sub(norm_eff, "EMIS") && mm.is_emissive_map == kEmissiveNone) {
    const uint32_t em = file_slot_tokens[3];
    if (em != kNoTexture) {
      if (mm.light_map == kNoTexture) {
        mm.light_map = em;
        mm.is_emissive_map = kEmissiveOnly;
      } else if (mm.layer_c == kNoTexture) {
        mm.layer_c = em;
        mm.is_emissive_map = kEmissiveDualLm;
      }
      if (pixel_constants.size() > 3u) {
        mm.emissive_force = std::clamp(pixel_constants[3][3], 0.0f, 1.0f);
      }
    }
  }
}

}  // namespace world
