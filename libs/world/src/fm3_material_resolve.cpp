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

void copy_fm3_consts(const std::vector<std::array<float, 4>>& pc, MeshMaterial& mm) {
  auto valid4 = [](const std::array<float, 4>& a) {
    return std::isfinite(a[0]) && std::isfinite(a[1]) && std::isfinite(a[2]) && std::isfinite(a[3]);
  };
  if (pc.size() > 0u && valid4(pc[0])) mm.mat_consts.c0 = pc[0];
  if (pc.size() > 1u && valid4(pc[1])) mm.mat_consts.c1 = pc[1];
  if (pc.size() > 2u && valid4(pc[2])) mm.mat_consts.c2 = pc[2];
  if (pc.size() > 3u && valid4(pc[3])) mm.mat_consts.c3 = pc[3];
  if (pc.size() > 4u && valid4(pc[4])) mm.mat_consts.c4 = pc[4];
  if (pc.size() > 5u && valid4(pc[5])) mm.mat_consts.c5 = pc[5];
}

void apply_fm3_terrain_splat(std::string_view norm_eff, const std::array<uint32_t, 8>& file_slot_tokens,
                             const std::vector<std::array<float, 4>>& pixel_constants, MeshMaterial& mm) {
  const uint32_t lb = file_slot_tokens[1];
  const uint32_t sp = file_slot_tokens[2];
  const bool is_norm5 = has_sub(norm_eff, "_NORM_5");
  if (is_norm5) {
    // Retail terr_blnd_spec_norm_5.fxobj [2] PS: s0=Blend_A (c1.xx), s1=Blend_B (c1.yy),
    // s2=Blend_Value (TEXCOORD1: R=AO, G=B weight, B=C weight), s3=Blend_C (c1.zz), s4=NormalMap (c2.yy).
    float ax = 1.0f, bx = 1.0f, cx = 1.0f;
    if (pixel_constants.size() > 1u) {
      if (finite_pos(pixel_constants[1][0])) ax = pixel_constants[1][0];
      if (finite_pos(pixel_constants[1][1])) bx = pixel_constants[1][1];
      if (finite_pos(pixel_constants[1][2])) cx = pixel_constants[1][2];
    }
    mm.tiling = {ax, ax, bx, bx};
    mm.tiling_c = {cx, cx};
    copy_fm3_consts(pixel_constants, mm);
    mm.mat_consts.shader_flags |= (kWmfFm3TerrBlend | kWmfSplatGreen);
    if (lb != kNoTexture && lb != mm.albedo && sp != kNoTexture) {
      mm.layers = Layers::kSplat;
      mm.layer_b = lb;
      mm.splat = sp;
      if (file_slot_tokens[3] != kNoTexture && file_slot_tokens[3] != mm.albedo && file_slot_tokens[3] != lb) {
        mm.layer_c = file_slot_tokens[3];
      }
    }
    if (file_slot_tokens[4] != kNoTexture && file_slot_tokens[4] != mm.albedo) {
      mm.normal_map = file_slot_tokens[4];
    }
    return;
  }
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
  copy_fm3_consts(pixel_constants, mm);
  if (is_vclr) {
    mm.mat_consts.shader_flags |= kWmfFm3TerrVclr;
  } else {
    mm.mat_consts.shader_flags |= kWmfFm3TerrBlend;
  }
  if (lb != kNoTexture && lb != mm.albedo && sp != kNoTexture) {
    mm.layers = Layers::kSplat;
    mm.layer_b = lb;
    mm.splat = sp;
  }
}

void apply_fm3_4clr_stripe_tint(const std::vector<std::array<float, 4>>& pixel_constants,
                                const TrackMaterialSettings& track_settings, MeshMaterial& mm,
                                WorldVisualBatch& batch) {
  mm.blend = Blend::kOpaque;
  mm.is_road = kRoadSurface;
  mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
  if (pixel_constants.size() < 3u) return;
  const auto& pc2 = pixel_constants[2];
  const float lum = pc2[0] * 0.299f + pc2[1] * 0.587f + pc2[2] * 0.114f;
  if (!std::isfinite(lum) || lum <= 0.05f) return;
  mm.anim_flag = 6u;
  batch.tint_rgba = {
      std::pow(std::clamp(pc2[0], 0.0f, 1.0f), 1.35f),
      std::pow(std::clamp(pc2[1], 0.0f, 1.0f), 1.35f),
      std::pow(std::clamp(pc2[2], 0.0f, 1.0f), 1.35f),
      1.0f,
  };
}

bool apply_fm3_road_material(std::string_view eff, std::string_view norm_eff,
                             const std::array<uint32_t, 8>& file_slot_tokens,
                             const std::vector<std::array<float, 4>>& pixel_constants,
                             const TrackMaterialSettings& track_settings, MeshMaterial& mm, WorldVisualBatch& batch) {
  const bool is_road = starts_with(eff, "ROAD_");
  const bool is_rdedg = starts_with(eff, "RDEDG_");
  const bool is_rdline = starts_with(eff, "RDLINE_") || starts_with(eff, "RDDET_");
  const bool is_shldr = starts_with(eff, "SHLDR_");
  if (!is_road && !is_rdedg && !is_rdline && !is_shldr) return false;

  if (is_rdline) {
    mm.blend = Blend::kAlpha;
    mm.is_road = kRoadSurface;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    return true;
  }
  if (eff == "SHLDR_4CLR_BLND_MASK_2") {
    // Retail shldr_4clr_blnd_mask_2.fxobj: s0=Diff_Spec (world.xz*c1.x), s1=Paint_Mask (TEXCOORD0*c3.xy),
    // s2=Blend_Value (TEXCOORD1*c5.xy), s7=Light_Map; base=sat(mask*c2+s0), mix(base*c0, base+c4, s2).
    mm.blend = Blend::kOpaque;
    mm.is_road = kRoadSurface;
    mm.anim_flag = 7u;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    mm.mat_consts.c0 = {1.0f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c1 = {1.25f, 0.0f, 1.0f, 1.0f};
    mm.mat_consts.c2 = {0.0f, 0.0f, 0.0f, 0.0f};
    mm.mat_consts.c3 = {1.0f, 1.0f, 0.0f, 0.0f};
    mm.mat_consts.c4 = {0.0f, 0.0f, 0.0f, 0.0f};
    mm.mat_consts.c5 = {1.0f, 1.0f, 1.0f, 1.0f};
    copy_fm3_consts(pixel_constants, mm);
    mm.mat_consts.c3[2] = 0.0f;
    mm.mat_consts.c3[3] = 0.0f;
    mm.mat_consts.c5[2] = finite_pos(mm.mat_consts.c5[0], 0.01f, 64.0f) ? mm.mat_consts.c5[0] : 1.0f;
    mm.mat_consts.c5[3] = finite_pos(mm.mat_consts.c5[1], 0.01f, 64.0f) ? mm.mat_consts.c5[1] : 1.0f;
    if (pixel_constants.size() > 1u && finite_pos(pixel_constants[1][0], 0.01f, 64.0f)) {
      const float sc = pixel_constants[1][0] / 1.25f;
      mm.tiling = {sc, sc, 1.0f, 1.0f};
    }
    if (file_slot_tokens[1] != kNoTexture && file_slot_tokens[1] != mm.albedo) {
      mm.spec_map = file_slot_tokens[1];
      mm.is_road |= kRoadModulate;
      mm.mat_consts.shader_flags |= (kWmfFm3RoadModulate | kWmfFm3Shldr4ClrMask);
      if (file_slot_tokens[2] != kNoTexture && file_slot_tokens[2] != mm.albedo) {
        mm.splat = file_slot_tokens[2];
        mm.is_road |= kRoadNoise;
      }
    } else {
      apply_fm3_4clr_stripe_tint(pixel_constants, track_settings, mm, batch);
    }
    return true;
  }
  if (eff == "ROAD_BLND_DIFF_SPEC_3") {
    // Retail road_blnd_diff_spec_3 / ui_road_blnd_diff_spec_3.fxobj:
    // s0=Road (world.xz*c0.x), s1=Skids (TEXCOORD1), s2=BumpBlend (world.xz*c0.z), s7=v3lighting.
    mm.is_road = kRoadSurface;
    mm.anim_flag = 7u;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    mm.mat_consts.c4 = {0.0f, 0.0f, 0.0f, 0.0f};
    copy_fm3_consts(pixel_constants, mm);
    mm.mat_consts.c4[0] = (norm_eff == "UI_ROAD_BLND_DIFF_SPEC_3") ? 1.0f : 0.0f;
    if (!pixel_constants.empty() && finite_pos(pixel_constants[0][0], 0.01f, 128.0f)) {
      const float sc = pixel_constants[0][0] / 1.25f;
      mm.tiling = {sc, sc, 1.0f, 1.0f};
    }
    if (file_slot_tokens[1] != kNoTexture && file_slot_tokens[1] != mm.albedo) {
      mm.spec_map = file_slot_tokens[1];
      mm.is_road |= kRoadModulate;
      mm.mat_consts.shader_flags |= (kWmfFm3RoadModulate | kWmfFm3RoadDiffSpec3);
      if (file_slot_tokens[2] != kNoTexture && file_slot_tokens[2] != mm.albedo) {
        mm.splat = file_slot_tokens[2];
        mm.is_road |= kRoadNoise;
      }
    }
    return true;
  }
  if (starts_with(eff, "ROAD_BLND_") || eff == "ROAD_4CLR_BLND_2") {
    // Retail road_blnd_2.fxobj: s0=Blend_B (world.xz*c1.x), s1=Blend_Value (TEXCOORD2*c1.yz), s7=Light_Map.
    mm.is_road = kRoadSurface;
    mm.anim_flag = 7u;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    mm.mat_consts.c0 = {0.75f, 0.75f, 0.75f, 1.0f};
    mm.mat_consts.c1 = {1.25f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c2 = {0.0f, 0.0f, 0.0f, 0.0f};
    copy_fm3_consts(pixel_constants, mm);
    if (pixel_constants.size() > 1u && finite_pos(pixel_constants[1][0], 0.01f, 64.0f)) {
      const float sc = pixel_constants[1][0] / 1.25f;
      mm.tiling = {sc, sc, 1.0f, 1.0f};
    }
    if (file_slot_tokens[1] != kNoTexture && file_slot_tokens[1] != mm.albedo) {
      mm.spec_map = file_slot_tokens[1];
      mm.is_road |= kRoadModulate;
      mm.mat_consts.shader_flags |= kWmfFm3RoadModulate;
    }
    return true;
  }
  mm.is_road = kRoadSurface;
  mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
  if (is_rdedg && has_sub(norm_eff, "BLND") && file_slot_tokens[1] != kNoTexture && file_slot_tokens[1] != mm.albedo) {
    mm.anim_flag = 7u;
    mm.mat_consts.c0 = {0.75f, 0.75f, 0.75f, 1.0f};
    mm.mat_consts.c1 = {1.25f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c2 = {0.0f, 0.0f, 0.0f, 0.0f};
    copy_fm3_consts(pixel_constants, mm);
    mm.spec_map = file_slot_tokens[1];
    mm.is_road |= kRoadModulate;
    mm.mat_consts.shader_flags |= kWmfFm3RoadModulate;
  }
  return true;
}

}  // namespace

void refine_fm3_material_and_batch(std::string_view norm_eff, std::string_view sub_mat_lower,
                                   const std::array<uint32_t, 8>& file_slot_tokens,
                                   const std::vector<std::array<float, 4>>& pixel_constants,
                                   const TrackMaterialSettings& track_settings, bool is_sky_model, MeshMaterial& mm,
                                   WorldVisualBatch& batch) {
  (void)sub_mat_lower;
  if (is_sky_model || starts_with(norm_eff, "SKY_")) {
    if (!starts_with(norm_eff, "SKY_") && !starts_with(norm_eff, "UI_SKY_") && !has_sub(norm_eff, "_NOLM") &&
        mm.light_map == kNoTexture && file_slot_tokens[7] != kNoTexture) {
      mm.light_map = file_slot_tokens[7];
    }
    mm.blend = Blend::kOpaque;
    mm.anim_flag = 5u;
    mm.tiling = {1.0f, 1.0f, 1.0f, -1.0f};
    batch.tint_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
    return;
  }
  // Only handle FM3 circuit shader families (FH1/FH2 use H_* prefixes).
  if (starts_with(norm_eff, "H_")) return;
  const std::string_view eff = starts_with(norm_eff, "UI_") ? norm_eff.substr(3) : norm_eff;

  // Retail CLR_0 (untextured solid-color pit trusses/wires/antennas, verified clr_0.fxobj):
  // diffuse albedo comes directly from pixel_constants[0].rgb (never fall back to debug purple).
  if (eff == "CLR_0") {
    mm.blend = Blend::kOpaque;
    mm.anim_flag = 6u;
    if (!pixel_constants.empty() && std::isfinite(pixel_constants[0][0]) && std::isfinite(pixel_constants[0][1]) &&
        std::isfinite(pixel_constants[0][2])) {
      batch.tint_rgba = {std::clamp(pixel_constants[0][0], 0.0f, 4.0f), std::clamp(pixel_constants[0][1], 0.0f, 4.0f),
                         std::clamp(pixel_constants[0][2], 0.0f, 4.0f), 1.0f};
    } else {
      batch.tint_rgba = {0.15f, 0.15f, 0.15f, 1.0f};
    }
    return;
  }

  // FM3 baked daytime Light_Map (slot 7): every non-_NOLM FM3 track effect samples s7 Light_MapSampler.
  if (!has_sub(eff, "_NOLM") && mm.light_map == kNoTexture && file_slot_tokens[7] != kNoTexture) {
    mm.light_map = file_slot_tokens[7];
  }
  if (eff == "DIFF_SPEC_OVLY_2" && file_slot_tokens[1] != kNoTexture) {
    mm.albedo = file_slot_tokens[1];
    return;
  }
  if (apply_fm3_road_material(eff, norm_eff, file_slot_tokens, pixel_constants, track_settings, mm, batch)) return;
  if (starts_with(eff, "CHAIN_") && has_sub(eff, "OPAC")) {
    mm.blend = Blend::kCoverage;
    return;
  }
  if (starts_with(eff, "DIFF_") && has_sub(eff, "_REFL")) {
    // Retail FM3 diff_*_refl* .fxobj: s0=SPECSampler, s1=Cube_MapSampler, s2=Diffuse_TextureSampler,
    // s3=NormalSampler (on _NORM), s7=Light_MapSampler; Diffuse UV tiling sits in c1.xy.
    if (file_slot_tokens[2] != kNoTexture) {
      mm.albedo = file_slot_tokens[2];
      if (file_slot_tokens[0] != kNoTexture && file_slot_tokens[0] != mm.albedo) {
        mm.spec_map = file_slot_tokens[0];
      }
      if (has_sub(eff, "_NORM") && file_slot_tokens[3] != kNoTexture && file_slot_tokens[3] != mm.albedo) {
        mm.normal_map = file_slot_tokens[3];
      }
      if (pixel_constants.size() > 1u && finite_pos(pixel_constants[1][0]) && finite_pos(pixel_constants[1][1])) {
        mm.tiling[0] = pixel_constants[1][0];
        mm.tiling[1] = pixel_constants[1][1];
      }
    }
    if (mm.refl_strength > 0.30f) {
      mm.refl_strength = 0.30f;
      if (mm.decal_noise_c4[1] < -0.01f) mm.decal_noise_c4[1] = -mm.refl_strength;
    }
    if (has_sub(eff, "_NOLM_VCLR")) mm.anim_flag = 8u;
    if (has_sub(eff, "OPAC")) mm.blend = Blend::kCoverage;
    return;
  }
  if (has_sub(eff, "_NOLM_VCLR") || (starts_with(eff, "TREE_") && has_sub(eff, "_VCLR"))) {
    mm.anim_flag = 8u;
    if (has_sub(eff, "OPAC")) mm.blend = Blend::kCoverage;
    return;
  }
  if (starts_with(eff, "BARR_")) {
    if (has_sub(eff, "_OVRLY") && file_slot_tokens[1] != kNoTexture) {
      // Retail barr_shad_diff_spec_ovrly_nolm_1.fxobj: s0=Skid_Texture (TEXCOORD1*c0.xy),
      // s1=Diffuse_Texture (TEXCOORD0*c1.xy); albedo = s0.rgb * s1.rgb.
      mm.albedo = file_slot_tokens[1];
      copy_fm3_consts(pixel_constants, mm);
      if (pixel_constants.size() > 1u && finite_pos(pixel_constants[1][0]) && finite_pos(pixel_constants[1][1])) {
        mm.tiling[0] = pixel_constants[1][0];
        mm.tiling[1] = pixel_constants[1][1];
      }
      if (file_slot_tokens[0] != kNoTexture && file_slot_tokens[0] != mm.albedo) {
        mm.spec_map = file_slot_tokens[0];
        mm.mat_consts.shader_flags |= kWmfFm3BarrOvrly;
      }
    }
    if (has_sub(eff, "_NORM") && mm.normal_map == kNoTexture && file_slot_tokens[1] != kNoTexture &&
        file_slot_tokens[1] != mm.albedo) {
      mm.normal_map = file_slot_tokens[1];
    }
    if (has_sub(eff, "_NOLM")) mm.anim_flag = 8u;
    return;
  }
  if (starts_with(eff, "TERR_") && has_sub(norm_eff, "BLND")) {
    apply_fm3_terrain_splat(norm_eff, file_slot_tokens, pixel_constants, mm);
  }
}

void apply_fm3_4clr_stripe_tint(const std::vector<std::array<float, 4>>& pixel_constants,
                                const TrackMaterialSettings& track_settings, MeshMaterial& mm,
                                WorldVisualBatch& batch) {
  mm.blend = Blend::kOpaque;
  mm.is_road = kRoadSurface;
  mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
  if (pixel_constants.size() < 3u) return;
  const auto& pc2 = pixel_constants[2];
  const float lum = pc2[0] * 0.299f + pc2[1] * 0.587f + pc2[2] * 0.114f;
  if (!std::isfinite(lum) || lum <= 0.05f) return;
  mm.anim_flag = 6u;
  batch.tint_rgba = {
      std::pow(std::clamp(pc2[0], 0.0f, 1.0f), 1.35f),
      std::pow(std::clamp(pc2[1], 0.0f, 1.0f), 1.35f),
      std::pow(std::clamp(pc2[2], 0.0f, 1.0f), 1.35f),
      1.0f,
  };
}

}  // namespace world
