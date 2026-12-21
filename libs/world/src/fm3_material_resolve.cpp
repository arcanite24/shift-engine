#include "fm3_material_resolve.h"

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

bool finite_pos(float v, float lo = 0.05f, float hi = 64.0f) {
  return std::isfinite(v) && v >= lo && v <= hi;
}

void apply_fm3_terrain_splat(std::string_view norm_eff, const std::array<uint32_t, 8>& file_slot_tokens,
                             const std::vector<std::array<float, 4>>& pixel_constants, MeshMaterial& mm) {
  const uint32_t lb = file_slot_tokens[1];
  const uint32_t sp = file_slot_tokens[2];
  const bool is_vclr = has_sub(norm_eff, "_VCLR");
  const size_t idx_a = is_vclr ? 0u : 1u;
  const size_t idx_b = is_vclr ? 1u : 2u;
  float ax = 1.0f, ay = 1.0f, bx = 1.0f, by = 1.0f;
  if (pixel_constants.size() > idx_a && finite_pos(pixel_constants[idx_a][0]) &&
      finite_pos(pixel_constants[idx_a][1])) {
    ax = pixel_constants[idx_a][0];
    ay = pixel_constants[idx_a][1];
  }
  if (pixel_constants.size() > idx_b && finite_pos(pixel_constants[idx_b][0]) &&
      finite_pos(pixel_constants[idx_b][1])) {
    bx = pixel_constants[idx_b][0];
    by = pixel_constants[idx_b][1];
  }
  mm.tiling = {ax, ay, bx, by};
  if (lb != kNoTexture && lb != mm.albedo && sp != kNoTexture) {
    mm.layers = Layers::kSplat;
    mm.layer_b = lb;
    mm.splat = sp;
  }
}

}  // namespace

void refine_fm3_material_and_batch(std::string_view norm_eff, std::string_view sub_mat_lower,
                                   const std::array<uint32_t, 8>& file_slot_tokens,
                                   const std::vector<std::array<float, 4>>& pixel_constants,
                                   const TrackMaterialSettings& track_settings, bool is_sky_model, MeshMaterial& mm,
                                   WorldVisualBatch& batch) {
  (void)sub_mat_lower;
  if (is_sky_model || starts_with(norm_eff, "SKY_")) {
    mm.blend = Blend::kOpaque;
    mm.anim_flag = 5u;
    mm.tiling = {1.0f, 1.0f, 1.0f, -1.0f};
    batch.tint_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
    return;
  }

  // Only handle FM3 circuit shader families (FH1/FH2 use H_* prefixes).
  if (starts_with(norm_eff, "H_")) return;
  // FM3 showroom tracks (e.g. UITrack) prefix track shaders with UI_ (UI_ROAD_*, UI_RDEDG_*, UI_RDDET_*).
  const std::string_view eff = starts_with(norm_eff, "UI_") ? norm_eff.substr(3) : norm_eff;

  // FM3 overlay props (e.g. grandstand tensioned canopy `Burlap` using DIFF_SPEC_OVLY_2):
  // slot[0] is a 32x32 micro-weave detail tile while slot[1] is the full 512x512 diffuse canopy texture.
  if (eff == "DIFF_SPEC_OVLY_2" && file_slot_tokens[1] != kNoTexture) {
    mm.albedo = file_slot_tokens[1];
    return;
  }

  const bool is_road = starts_with(eff, "ROAD_");
  const bool is_rdedg = starts_with(eff, "RDEDG_");
  const bool is_rdline = starts_with(eff, "RDLINE_") || starts_with(eff, "RDDET_");
  const bool is_shldr = starts_with(eff, "SHLDR_");
  const bool is_terr = starts_with(eff, "TERR_");

  if (is_rdline) {
    mm.blend = Blend::kAlpha;
    mm.is_road = kRoadSurface;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    return;
  }

  // FM3 chain-link track catch fences (`CHAIN_DIFF_SPEC_OPAC_2_2SD_NOLM`): cutout alpha mask.
  if (starts_with(eff, "CHAIN_") && has_sub(eff, "OPAC")) {
    mm.blend = Blend::kCoverage;
    return;
  }

  // FM3 baked-vertex-color building/prop effects (`DIFF_NOLM_VCLR_1`, `DIFF_OPAC_*_NOLM_VCLR_1`,
  // `DIFF_SPEC_REFL_NOLM_VCLR_2`): multiply albedo by vertex colour (`anim_flag = 8` -> kFlagVertexLit).
  if (has_sub(eff, "_NOLM_VCLR")) {
    mm.anim_flag = 8u;
    if (has_sub(eff, "OPAC")) mm.blend = Blend::kCoverage;
    return;
  }

  // FM3 reflective building/window shaders (`DIFF_SPEC_REFL_*`, `DIFF_CLR_SPEC_OPAC_REFL_*`):
  // slot[1] carries the specular/reflection mask (slot[4] is empty on FM3), preventing blown-out white glass.
  if (starts_with(eff, "DIFF_") && has_sub(eff, "_REFL")) {
    if (mm.spec_map == kNoTexture && file_slot_tokens[1] != kNoTexture && file_slot_tokens[1] != mm.albedo) {
      mm.spec_map = file_slot_tokens[1];
    }
    if (mm.refl_strength > 0.30f) {
      mm.refl_strength = 0.30f;
      if (mm.decal_noise_c4[1] < -0.01f) mm.decal_noise_c4[1] = -mm.refl_strength;
    }
    return;
  }

  // Painted asphalt shoulder / road stripes (e.g. Ladera red/orange/white pit-exit & shoulder bands).
  // pc[2] carries the stripe paint color blended over the base asphalt texture (slot 0).
  if (eff == "SHLDR_4CLR_BLND_MASK_2" || eff == "ROAD_4CLR_BLND_2") {
    mm.is_road = kRoadSurface;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    if (pixel_constants.size() >= 3u) {
      const auto& pc2 = pixel_constants[2];
      const float lum = pc2[0] * 0.299f + pc2[1] * 0.587f + pc2[2] * 0.114f;
      if (std::isfinite(lum) && lum > 0.05f) {
        mm.anim_flag = 6u;
        batch.tint_rgba = {
            std::pow(std::clamp(pc2[0], 0.0f, 1.0f), 1.35f),
            std::pow(std::clamp(pc2[1], 0.0f, 1.0f), 1.35f),
            std::pow(std::clamp(pc2[2], 0.0f, 1.0f), 1.35f),
            1.0f,
        };
      }
    }
    return;
  }

  // FM3 ROAD_BLND_*: slot[0] is micro-grain asphalt (world-tiled) and slot[1] is the 0..1 macro
  // road wear / skid-mark texture (sampled via kRoadModulate on unscaled uv1).
  if (starts_with(eff, "ROAD_BLND_")) {
    mm.is_road = kRoadSurface;
    mm.anim_flag = 7u;  // signals world_backend.cpp to use world-space asphalt UV0 + original UV1
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    if (file_slot_tokens[1] != kNoTexture && file_slot_tokens[1] != mm.albedo) {
      mm.spec_map = file_slot_tokens[1];
      mm.is_road |= kRoadModulate;
      mm.mat_consts.shader_flags |= kWmfFm3RoadModulate;
    }
    return;
  }

  if (is_road || is_rdedg || is_shldr) {
    mm.is_road = kRoadSurface;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    if (is_rdedg && has_sub(norm_eff, "BLND") && file_slot_tokens[1] != kNoTexture &&
        file_slot_tokens[1] != mm.albedo) {
      mm.anim_flag = 7u;
      mm.spec_map = file_slot_tokens[1];
      mm.is_road |= kRoadModulate;
      mm.mat_consts.shader_flags |= kWmfFm3RoadModulate;
    }
    return;
  }

  // FM3 terrain shaders: slot[0] = Blend_A, slot[1] = Blend_B, slot[2] = Blend_Value splat mask.
  if (is_terr && has_sub(norm_eff, "BLND")) {
    apply_fm3_terrain_splat(norm_eff, file_slot_tokens, pixel_constants, mm);
  }
}

}  // namespace world
