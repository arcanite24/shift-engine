#include "fm3_material_resolve.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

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

void apply_fm3_rdline_or_rddet(std::string_view eff, const std::array<uint32_t, 8>& file_slot_tokens,
                               const std::vector<std::array<float, 4>>& pixel_constants,
                               const TrackMaterialSettings& track_settings, MeshMaterial& mm) {
  // Retail FM3 RDDET_DIFF_OPAC_2 (#605) & RDLINE_BLND_DIFF_OPAC_2 (#607):
  // Z=on/ro decal blend with oC0.w = s0.a (kWmfHiFm3RoadOpac), RDDET UV *= c0.xy,
  // and RDLINE_BLND binds s1 Road_AlphaSampler (DXT5A/BC4) -> mix(c0.rgb, s0.rgb, s1.r) * c1.z.
  mm.layers = Layers::kOne;
  mm.layer_b = kNoTexture;
  mm.blend = Blend::kAlpha;
  mm.is_road = kRoadSurface;
  mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
  mm.mat_consts.c0 = {1.0f, 1.0f, 1.0f, 1.0f};
  mm.mat_consts.c1 = {1.0f, 1.0f, 1.0f, 1.0f};
  mm.mat_consts.c2 = {1.0f, 1.0f, 1.0f, 0.0f};
  copy_fm3_consts(pixel_constants, mm);
  mm.mat_consts.shader_flags_hi |= kWmfHiFm3RoadOpac;
  if ((starts_with(eff, "RDDET_") || eff == "RDLINE_DIFF_OPAC_2") && !pixel_constants.empty() &&
      finite_pos(pixel_constants[0][0], 0.01f, 512.0f) && finite_pos(pixel_constants[0][1], 0.01f, 512.0f)) {
    mm.tiling[0] = pixel_constants[0][0];
    mm.tiling[1] = pixel_constants[0][1];
  } else if (eff == "RDLINE_BLND_SPEC_OPAC_3" && pixel_constants.size() > 1u &&
             finite_pos(pixel_constants[1][0], 0.01f, 512.0f) && finite_pos(pixel_constants[1][1], 0.01f, 512.0f)) {
    // Retail rdline_blnd_spec_opac_3.fxobj PS: s0=Diffuse (TC0*c1.xy, e.g. UITrack 3.9x150), s1=Road_Alpha (TC2*c2.xy).
    mm.tiling[0] = pixel_constants[1][0];
    mm.tiling[1] = pixel_constants[1][1];
  }
  if (eff == "RDDET_DIFF_OPAC_NORM_3") {
    if (file_slot_tokens[1] != kNoTexture && file_slot_tokens[1] != mm.albedo) mm.normal_map = file_slot_tokens[1];
    mm.mat_consts.shader_flags_hi |= kWmfHiFm3BarrWrapSun;
  }
  if (starts_with(eff, "RDLINE_") && has_sub(eff, "BLND") && file_slot_tokens[1] != kNoTexture &&
      file_slot_tokens[1] != mm.albedo) {
    mm.spec_map = file_slot_tokens[1];
    mm.is_road |= kRoadModulate;
    mm.mat_consts.shader_flags |= kWmfFm3RoadModulate;
    mm.mat_consts.shader_flags_hi |= kWmfHiFm3RdlineBlnd;
  }
}

bool apply_fm3_rdedg_detail(std::string_view eff, const std::array<uint32_t, 8>& file_slot_tokens,
                            const std::vector<std::array<float, 4>>& pixel_constants,
                            const TrackMaterialSettings& track_settings, MeshMaterial& mm) {
  if (eff == "RDEDG_BLND_DIFF_SPEC_LOW_3") {
    // Retail rdedg_blnd_diff_spec_low_3.fxobj (Fujimi shoulders): s0=Blend_A (world.xz*c1.x),
    // s1=Blend_B (TC0*c1.yz), s2=Blend_Value (TC2; .r = A->B mix), s7=Light_Map.
    mm.layers = Layers::kOne;
    mm.layer_b = kNoTexture;
    mm.blend = Blend::kOpaque;
    mm.is_road = kRoadSurface;
    mm.anim_flag = 7u;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    mm.mat_consts.c0 = {0.0f, 0.0f, 0.0f, 1.0f};
    mm.mat_consts.c1 = {1.0f, 1.0f, 1.0f, 0.2f};
    mm.mat_consts.c2 = {1.0f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c4 = {1.0f, 1.0f, 0.0f, 0.0f};
    copy_fm3_consts(pixel_constants, mm);
    mm.mat_consts.c4 = {1.0f, 1.0f, 0.0f, 0.0f};
    const float sc = (pixel_constants.size() > 1u && finite_pos(pixel_constants[1][0], 0.01f, 64.0f))
                         ? (pixel_constants[1][0] / 1.25f)
                         : (1.0f / 1.25f);
    mm.tiling = {sc, sc, 1.0f, 1.0f};
    if (file_slot_tokens[1] != kNoTexture && file_slot_tokens[1] != mm.albedo) {
      mm.spec_map = file_slot_tokens[1];
      mm.is_road |= kRoadModulate;
      mm.mat_consts.shader_flags |= kWmfFm3RoadModulate;
      mm.mat_consts.shader_flags_hi |= kWmfHiFm3RdedgLow3;
      if (file_slot_tokens[2] != kNoTexture && file_slot_tokens[2] != mm.albedo) {
        mm.splat = file_slot_tokens[2];
        mm.is_road |= kRoadNoise;
      }
    }
    return true;
  }
  if (eff == "RDEDG_BLND_DIFF_SPEC_BUMP_4") {
    // Retail ui_rdedg_blnd_diff_spec_bump_4 / rdedg_blnd_diff_spec_bump_4.fxobj:
    // s0=Road (world.xz*c0.x), s1=Skids (TC2), s2=Shoulder (TC0*c0.yz), s3=BumpBlend (TC1*c3.y & world.xz*c3.z).
    mm.blend = Blend::kOpaque;
    mm.is_road = kRoadSurface;
    mm.anim_flag = 0u;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    mm.mat_consts.c0 = {1.0f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c1 = {0.0f, 0.0f, 0.0f, 1.0f};
    mm.mat_consts.c2 = {1.0f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c3 = {1.0f, 1.0f, 1.0f, 1.0f};
    copy_fm3_consts(pixel_constants, mm);
    mm.mat_consts.c4 = {1.0f, 1.0f, 0.0f, 0.0f};
    const float sy =
        (!pixel_constants.empty() && finite_pos(pixel_constants[0][1], 0.01f, 256.0f)) ? pixel_constants[0][1] : 1.0f;
    const float sz =
        (!pixel_constants.empty() && finite_pos(pixel_constants[0][2], 0.01f, 256.0f)) ? pixel_constants[0][2] : 1.0f;
    mm.tiling = {1.0f, 1.0f, sy, sz};
    if (file_slot_tokens[2] != kNoTexture && file_slot_tokens[3] != kNoTexture) {
      mm.layers = Layers::kSplat;
      mm.layer_b = file_slot_tokens[2];
      mm.splat = file_slot_tokens[3];
      if (file_slot_tokens[1] != kNoTexture) mm.spec_map = file_slot_tokens[1];
      mm.mat_consts.shader_flags_hi |= kWmfHiFm3RdedgBump4;
    }
    return true;
  }
  if (eff == "RDEDG_OVLY_BLND_DIFF_SPEC_3") {
    // Retail rdedg_ovly_blnd_diff_spec_3.fxobj: s0=Blend_A (TC0*c0.xy), s1=Blend_B (TC0*c1.xy),
    // s2=Blend_Value (TC1*c2.xy), s7=Light_Map (TC2); base=mix(A,B,s2.a), albedo=overlay(base,s2.rgb).
    mm.blend = Blend::kOpaque;
    mm.is_road = kRoadSurface;
    mm.anim_flag = 0u;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    mm.mat_consts.c0 = {1.0f, 1.0f, 0.0f, 0.0f};
    mm.mat_consts.c1 = {1.0f, 1.0f, 0.0f, 0.0f};
    mm.mat_consts.c2 = {1.0f, 1.0f, 0.0f, 0.0f};
    copy_fm3_consts(pixel_constants, mm);
    const float ax =
        (!pixel_constants.empty() && finite_pos(pixel_constants[0][0], 0.01f, 256.0f)) ? pixel_constants[0][0] : 1.0f;
    const float ay =
        (!pixel_constants.empty() && finite_pos(pixel_constants[0][1], 0.01f, 256.0f)) ? pixel_constants[0][1] : 1.0f;
    const float bx = (pixel_constants.size() > 1u && finite_pos(pixel_constants[1][0], 0.01f, 256.0f))
                         ? pixel_constants[1][0]
                         : 1.0f;
    const float by = (pixel_constants.size() > 1u && finite_pos(pixel_constants[1][1], 0.01f, 256.0f))
                         ? pixel_constants[1][1]
                         : 1.0f;
    mm.tiling = {ax, ay, bx, by};
    if (file_slot_tokens[1] != kNoTexture && file_slot_tokens[2] != kNoTexture) {
      mm.layers = Layers::kSplat;
      mm.layer_b = file_slot_tokens[1];
      mm.splat = file_slot_tokens[2];
      mm.mat_consts.shader_flags_hi |= kWmfHiFm3RdedgOvly3;
    }
    return true;
  }
  return false;
}

bool apply_fm3_road_overlay(std::string_view eff, const std::array<uint32_t, 8>& file_slot_tokens,
                            const std::vector<std::array<float, 4>>& pixel_constants,
                            const TrackMaterialSettings& track_settings, MeshMaterial& mm) {
  const bool is_blur = (eff == "ROAD_DIFF_SPEC_OVLY_BLUR_DETAILSCALE_2");
  const bool is_road_ovly = (eff == "ROAD_DIFF_SPEC_OVLY_2");
  const bool is_shldr_vendor = (eff == "SHLDR_DIFF_SPEC_OVLY_VENDOR_2");
  if (!is_blur && !is_road_ovly && !is_shldr_vendor) return false;
  mm.layers = Layers::kOne;
  mm.layer_b = kNoTexture;
  mm.blend = Blend::kOpaque;
  mm.is_road = kRoadSurface;
  mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
  mm.mat_consts.c0 = {1.0f, 1.0f, 1.0f, 1.0f};
  mm.mat_consts.c1 = {1.0f, 1.0f, 0.0f, 0.0f};
  copy_fm3_consts(pixel_constants, mm);
  if (is_blur) {
    // Retail road_diff_spec_ovly_blur_detailscale_2.fxobj: s0=world.xz*c0.x, s1=TC2*c0.yz, overlay(s0, s1).
    mm.anim_flag = 7u;
    const float sc = (!pixel_constants.empty() && finite_pos(pixel_constants[0][0], 0.01f, 128.0f))
                         ? pixel_constants[0][0] / 1.25f
                         : 1.0f / 1.25f;
    mm.tiling = {sc, sc, 1.0f, 1.0f};
    const float s1x =
        (!pixel_constants.empty() && finite_pos(pixel_constants[0][1], 0.01f, 256.0f)) ? pixel_constants[0][1] : 1.0f;
    const float s1y =
        (!pixel_constants.empty() && finite_pos(pixel_constants[0][2], 0.01f, 256.0f)) ? pixel_constants[0][2] : 1.0f;
    mm.mat_consts.c1 = {s1x, s1y, 0.0f, 0.0f};
    if (file_slot_tokens[1] != kNoTexture && file_slot_tokens[1] != mm.albedo) {
      mm.spec_map = file_slot_tokens[1];
      mm.is_road |= kRoadModulate;
      mm.mat_consts.shader_flags |= kWmfFm3RoadModulate;
      mm.mat_consts.shader_flags_hi |= kWmfHiFm3RoadOvly2;
    }
    return true;
  }
  if (is_shldr_vendor) {
    // Retail shldr_diff_spec_ovly_vendor_2.fxobj: s0=Diff_Spec02 (TC1*c0.xy), s1=Diff_spec (world.xz*c0.z),
    // albedo = overlay(s0, s1). Swap albedo=s1 (world.xz) & spec_map=s0 (TC1), c1.z=1 swaps overlay operands.
    mm.anim_flag = 7u;
    const float sc = (!pixel_constants.empty() && finite_pos(pixel_constants[0][2], 0.01f, 128.0f))
                         ? pixel_constants[0][2] / 1.25f
                         : 1.0f / 1.25f;
    mm.tiling = {sc, sc, 1.0f, 1.0f};
    const float s0x =
        (!pixel_constants.empty() && finite_pos(pixel_constants[0][0], 0.01f, 256.0f)) ? pixel_constants[0][0] : 1.0f;
    const float s0y =
        (!pixel_constants.empty() && finite_pos(pixel_constants[0][1], 0.01f, 256.0f)) ? pixel_constants[0][1] : 1.0f;
    mm.mat_consts.c1 = {s0x, s0y, 1.0f, 0.0f};
    if (file_slot_tokens[1] != kNoTexture) {
      mm.albedo = file_slot_tokens[1];
      if (file_slot_tokens[0] != kNoTexture && file_slot_tokens[0] != mm.albedo) {
        mm.spec_map = file_slot_tokens[0];
        mm.is_road |= kRoadModulate;
        mm.mat_consts.shader_flags |= kWmfFm3RoadModulate;
        mm.mat_consts.shader_flags_hi |= kWmfHiFm3RoadOvly2;
      }
    }
    return true;
  }
  // Retail road_diff_spec_ovly_2.fxobj: s0=TC0*c0.xy, s1=TC2*c1.xy, overlay(s0, s1), skid=s1.r (c1.w=1).
  mm.anim_flag = 0u;
  if (!pixel_constants.empty() && finite_pos(pixel_constants[0][0], 0.01f, 256.0f) &&
      finite_pos(pixel_constants[0][1], 0.01f, 256.0f)) {
    mm.tiling = {pixel_constants[0][0], pixel_constants[0][1], 1.0f, 1.0f};
  }
  const float s1x =
      (pixel_constants.size() > 1u && finite_pos(pixel_constants[1][0], 0.01f, 256.0f)) ? pixel_constants[1][0] : 1.0f;
  const float s1y =
      (pixel_constants.size() > 1u && finite_pos(pixel_constants[1][1], 0.01f, 256.0f)) ? pixel_constants[1][1] : 1.0f;
  mm.mat_consts.c1 = {s1x, s1y, 0.0f, 1.0f};
  if (file_slot_tokens[1] != kNoTexture && file_slot_tokens[1] != mm.albedo) {
    mm.spec_map = file_slot_tokens[1];
    mm.is_road |= kRoadModulate;
    mm.mat_consts.shader_flags |= kWmfFm3RoadModulate;
    mm.mat_consts.shader_flags_hi |= kWmfHiFm3RoadOvly2;
  }
  return true;
}

bool apply_fm3_shldr_detail(std::string_view eff, const std::array<uint32_t, 8>& file_slot_tokens,
                            const std::vector<std::array<float, 4>>& pixel_constants,
                            const TrackMaterialSettings& track_settings, MeshMaterial& mm) {
  if (eff == "SHLDR_DIFF_SPEC_1") {
    // Retail shldr_diff_spec_1.fxobj: s0=Diffuse_Texture (TC0*c0.xy), albedo = s0.rgb * c0.z.
    mm.layers = Layers::kOne;
    mm.layer_b = kNoTexture;
    mm.is_road = kRoadSurface;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    mm.mat_consts.c0 = {1.0f, 1.0f, 1.0f, 0.2f};
    copy_fm3_consts(pixel_constants, mm);
    if (!pixel_constants.empty() && finite_pos(pixel_constants[0][0], 0.01f, 256.0f) &&
        finite_pos(pixel_constants[0][1], 0.01f, 256.0f)) {
      mm.tiling[0] = pixel_constants[0][0];
      mm.tiling[1] = pixel_constants[0][1];
    }
    mm.mat_consts.shader_flags_hi |= kWmfHiFm3ShldrDiffSpec1;
    return true;
  }
  if (eff == "SHLDR_BLND_SPEC_VCLR_MIX_3") {
    // Retail shldr_blnd_spec_vclr_mix_3.fxobj: s0=Blend_A (TC0*c0.xy), s1=Blend_A1 (rot c0.z rad),
    // s2=Blend_Value (TC2; .b=A/A1, .r=A/B), s3=Blend_B (TC0*c3.xy), s7=Light_Map.
    mm.blend = Blend::kOpaque;
    mm.is_road = kRoadSurface;
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
    mm.mat_consts.c0 = {1.0f, 1.0f, 0.0f, 1.0f};
    mm.mat_consts.c1 = {0.0f, 0.0f, 0.0f, 1.0f};
    mm.mat_consts.c2 = {1.0f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c3 = {1.0f, 1.0f, 1.0f, 0.0f};
    copy_fm3_consts(pixel_constants, mm);
    const float ax =
        (!pixel_constants.empty() && finite_pos(pixel_constants[0][0], 0.01f, 256.0f)) ? pixel_constants[0][0] : 1.0f;
    const float ay =
        (!pixel_constants.empty() && finite_pos(pixel_constants[0][1], 0.01f, 256.0f)) ? pixel_constants[0][1] : 1.0f;
    const float bx = (pixel_constants.size() > 3u && finite_pos(pixel_constants[3][0], 0.01f, 256.0f))
                         ? pixel_constants[3][0]
                         : 1.0f;
    const float by = (pixel_constants.size() > 3u && finite_pos(pixel_constants[3][1], 0.01f, 256.0f))
                         ? pixel_constants[3][1]
                         : 1.0f;
    mm.tiling = {ax, ay, bx, by};
    if (file_slot_tokens[2] != kNoTexture && file_slot_tokens[3] != kNoTexture) {
      mm.layers = Layers::kSplat;
      mm.splat = file_slot_tokens[2];
      mm.layer_b = file_slot_tokens[3];
      if (file_slot_tokens[1] != kNoTexture && file_slot_tokens[1] != mm.albedo) mm.spec_map = file_slot_tokens[1];
      mm.mat_consts.shader_flags_hi |= kWmfHiFm3ShldrVclrMix3;
    }
    return true;
  }
  return false;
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
    apply_fm3_rdline_or_rddet(eff, file_slot_tokens, pixel_constants, track_settings, mm);
    return true;
  }
  if (eff == "SHLDR_4CLR_BLND_MASK_2") {
    // Retail shldr_4clr_blnd_mask_2.fxobj: s0=Diff_Spec (world.xz*c1.x), s1=Paint_Mask (TEXCOORD0*c3.xy),
    // s2=Blend_Value (TEXCOORD1*c5.xy), s7=Light_Map; base=sat(mask*c2+s0), mix(base*c0, base+c4, s2).
    mm.layers = Layers::kOne;
    mm.layer_b = kNoTexture;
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
  if (eff == "ROAD_BLND_DIFF_SPEC_3" || starts_with(eff, "ROAD_BLND_DIFF_SPEC_")) {
    // Retail road_blnd_diff_spec_3 / ui_road_blnd_diff_spec_3.fxobj:
    // s0=Road (world.xz*c0.x), s1=Skids (TEXCOORD1; .r/.a only), s2=BumpBlend (world.xz*c0.y/.z; .a/.g only), s7=v3lighting.
    mm.layers = Layers::kOne;
    mm.layer_b = kNoTexture;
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
    mm.layers = Layers::kOne;
    mm.layer_b = kNoTexture;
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
  if (apply_fm3_road_overlay(eff, file_slot_tokens, pixel_constants, track_settings, mm) ||
      apply_fm3_rdedg_detail(eff, file_slot_tokens, pixel_constants, track_settings, mm) ||
      apply_fm3_shldr_detail(eff, file_slot_tokens, pixel_constants, track_settings, mm)) {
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

void apply_fm3_barr_material(std::string_view eff, std::string_view norm_eff,
                             const std::array<uint32_t, 8>& file_slot_tokens,
                             const std::vector<std::array<float, 4>>& pixel_constants, MeshMaterial& mm) {
  const bool is_ovrly = has_sub(eff, "_OVRLY");
  if (is_ovrly && file_slot_tokens[1] != kNoTexture) {
    // Retail barr_shad_diff_spec_ovrly_nolm_1/2.fxobj: s0=Skid_Texture (TEXCOORD1*c0.xy),
    // s1=Diffuse_Texture (TEXCOORD0*c1.xy), s2=NormalMap (on _NORM); albedo = s0.rgb * s1.rgb.
    mm.albedo = file_slot_tokens[1];
    copy_fm3_consts(pixel_constants, mm);
    if (pixel_constants.size() > 1u && finite_pos(pixel_constants[1][0], 0.01f, 256.0f) &&
        finite_pos(pixel_constants[1][1], 0.01f, 256.0f)) {
      mm.tiling[0] = pixel_constants[1][0];
      mm.tiling[1] = pixel_constants[1][1];
    }
    if (file_slot_tokens[0] != kNoTexture && file_slot_tokens[0] != mm.albedo) {
      mm.spec_map = file_slot_tokens[0];
      mm.mat_consts.shader_flags |= kWmfFm3BarrOvrly;
    }
    if (has_sub(eff, "_NORM") && file_slot_tokens[2] != kNoTexture && file_slot_tokens[2] != mm.albedo) {
      mm.normal_map = file_slot_tokens[2];
    }
  } else if (!pixel_constants.empty() && finite_pos(pixel_constants[0][0], 0.01f, 256.0f) &&
             finite_pos(pixel_constants[0][1], 0.01f, 256.0f)) {
    mm.tiling[0] = pixel_constants[0][0];
    mm.tiling[1] = pixel_constants[0][1];
  }
  if (!is_ovrly && has_sub(eff, "_NORM") && mm.normal_map == kNoTexture && file_slot_tokens[1] != kNoTexture &&
      file_slot_tokens[1] != mm.albedo) {
    mm.normal_map = file_slot_tokens[1];
  }
  if (has_sub(eff, "_NOLM")) {
    mm.anim_flag = 8u;
    if (has_sub(eff, "_NORM") && starts_with(norm_eff, "UI_")) {
      // Retail ui_barr_shad_diff_spec_norm*_nolm_2.fxobj: sunColor * (sat(N.L + 0.25) + sat(-N.L + 0.25)).
      mm.mat_consts.shader_flags_hi |= kWmfHiFm3BarrWrapSun;
    }
  }
}

void apply_fm3_diff_spec_ovly2(const std::array<uint32_t, 8>& file_slot_tokens,
                               const std::vector<std::array<float, 4>>& pixel_constants, MeshMaterial& mm) {
  // Retail FM3 diff_spec_ovly_2.fxobj: s0=Overlay (TC0*c0.xy), s1=Diffuse (TC1*c1.xy), s7=Light_Map (TC2).
  mm.albedo = file_slot_tokens[1];
  if (pixel_constants.size() > 1u && finite_pos(pixel_constants[1][0], 0.01f, 256.0f) &&
      finite_pos(pixel_constants[1][1], 0.01f, 256.0f)) {
    mm.tiling[0] = pixel_constants[1][0];
    mm.tiling[1] = pixel_constants[1][1];
  }
  copy_fm3_consts(pixel_constants, mm);
  if (file_slot_tokens[0] != kNoTexture && file_slot_tokens[0] != mm.albedo) {
    mm.spec_map = file_slot_tokens[0];
    mm.mat_consts.shader_flags |= kWmfFm3BarrOvrly;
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
    if (!starts_with(norm_eff, "SKY_") && !starts_with(norm_eff, "UI_SKY_") && !has_sub(norm_eff, "_NOLM") &&
        mm.light_map == kNoTexture && file_slot_tokens[7] != kNoTexture) {
      mm.light_map = file_slot_tokens[7];
    }
    mm.blend = Blend::kOpaque;
    mm.anim_flag = 5u;
    const bool ok_uv = !pixel_constants.empty() && finite_pos(pixel_constants[0][0], 0.0f, 64.0f) &&
                       finite_pos(pixel_constants[0][1], 0.0f, 64.0f);
    mm.tiling = {ok_uv ? pixel_constants[0][0] : 1.0f, ok_uv ? pixel_constants[0][1] : 1.0f, 1.0f, -1.0f};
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

  // Retail FM3 OCEAN_ANIM_NORM_REFL_5 (and water effects): handled by resolve_water_and_anim (no slot-7 Light_Map).
  if (starts_with(eff, "OCEAN_") || mm.is_water != 0u) return;

  // FM3 baked daytime Light_Map (slot 7): every non-_NOLM FM3 track effect samples s7 Light_MapSampler.
  if (!has_sub(eff, "_NOLM") && mm.light_map == kNoTexture && file_slot_tokens[7] != kNoTexture) {
    mm.light_map = file_slot_tokens[7];
  }
  if (starts_with(eff, "ANIM_FLAG_") && !starts_with(eff, "ANIM_FLAGPOLE") && has_sub(eff, "_BUMP")) {
    // Retail FM3 ANIM_FLAG_DIFF_SPEC_BUMP_2_noLM & ANIM_FLAG_DIFF_SPEC_BUMP_SWING_2:
    // s0 = FlagBumpSampler (grey height/bump), s1 = Diffuse_TextureSampler (flag albedo).
    if (file_slot_tokens[1] != kNoTexture) {
      mm.albedo = file_slot_tokens[1];
      if (file_slot_tokens[0] != kNoTexture && file_slot_tokens[0] != mm.albedo) mm.normal_map = file_slot_tokens[0];
    }
    if (has_sub(eff, "_NOLM")) mm.light_map = kNoTexture;
    return;
  }
  if (eff == "DIFF_SPEC_OVLY_2" && file_slot_tokens[1] != kNoTexture) {
    apply_fm3_diff_spec_ovly2(file_slot_tokens, pixel_constants, mm);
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
  if (starts_with(eff, "TREECARD_") || starts_with(eff, "BUSH_") || starts_with(eff, "GRASS_") ||
      (starts_with(eff, "TREE_") && has_sub(eff, "_OPAC_"))) {
    // Retail FM3 treecard/bush/grass/tree_diff_opac_2_2sd*: V2Lightmap alpha cutout without FH1 wind-bend vc360_7/8.
    mm.blend = Blend::kCoverage;
    if (!has_sub(eff, "_VCLR")) mm.anim_flag = 0u;
    mm.mat_consts.shader_flags &= ~(kWmfTreeTrunkBend | kWmfTreeLeafFlutter);
    if (!pixel_constants.empty() && finite_pos(pixel_constants[0][0], 0.01f, 256.0f) &&
        finite_pos(pixel_constants[0][1], 0.01f, 256.0f)) {
      mm.tiling[0] = pixel_constants[0][0];
      mm.tiling[1] = pixel_constants[0][1];
    }
    if (has_sub(eff, "_VCLR")) mm.anim_flag = 8u;
    return;
  }
  if (has_sub(eff, "_NOLM_VCLR") || has_sub(eff, "_VERT_NOLM") ||
      (starts_with(eff, "TREE_") && has_sub(eff, "_VCLR"))) {
    mm.anim_flag = 8u;
    if (has_sub(eff, "OPAC")) mm.blend = Blend::kCoverage;
    return;
  }
  if (starts_with(eff, "BARR_")) {
    apply_fm3_barr_material(eff, norm_eff, file_slot_tokens, pixel_constants, mm);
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

bool parse_fm3_tonemap_xml(std::string_view clean_xml, CircuitTrackLighting& out) {
  auto low = [](std::string_view s) {
    std::string r(s);
    for (char& c : r) c = char(std::tolower(static_cast<unsigned char>(c)));
    return r;
  };
  const std::string lc = low(clean_xml);
  auto find_tag = [&](std::string_view tag) -> std::string_view {
    const std::string needle = "<" + low(tag);
    size_t p = lc.find(needle);
    while (p != std::string::npos) {
      const size_t after = p + needle.size();
      if (after < lc.size() && (lc[after] == ' ' || lc[after] == '\t' || lc[after] == '\r' || lc[after] == '\n' ||
                                lc[after] == '/' || lc[after] == '>')) {
        const size_t end = lc.find('>', after);
        if (end != std::string::npos) return clean_xml.substr(after, end - after);
      }
      p = lc.find(needle, after);
    }
    return {};
  };
  auto parse_attr = [&](std::string_view attrs, std::string_view name, float& dst) -> bool {
    const std::string la = low(attrs);
    const std::string key = low(name) + "=";
    const size_t p = la.find(key);
    if (p == std::string::npos) return false;
    size_t v0 = p + key.size();
    while (v0 < attrs.size() && (attrs[v0] == ' ' || attrs[v0] == '\"' || attrs[v0] == '\'')) ++v0;
    const char* s = attrs.data() + v0;
    char* e = nullptr;
    const float val = std::strtof(s, &e);
    if (e == s || !std::isfinite(val)) return false;
    dst = val;
    return true;
  };
  bool any = false;
  if (const std::string_view tm = find_tag("ToneMappingLevels"); !tm.empty()) {
    any |= parse_attr(tm, "LightCurveWhitePoint", out.tone_map_white_point);
    any |= parse_attr(tm, "DarkCurveWhitePoint", out.tone_map_dark_white_point);
    any |= parse_attr(tm, "LightCurveBlackPoint", out.tone_map_black_point);
    any |= parse_attr(tm, "DarkCurveBlackPoint", out.tone_map_dark_black_point);
    any |= parse_attr(tm, "LightCurveGamma", out.tone_map_gamma);
    any |= parse_attr(tm, "DarkCurveGamma", out.tone_map_dark_gamma);
  }
  if (const std::string_view lim = find_tag("TrackLumLimits"); !lim.empty()) {
    any |= parse_attr(lim, "min", out.track_lum_min);
    any |= parse_attr(lim, "max", out.track_lum_max);
  }
  if (const std::string_view clim = find_tag("TrackCockpitLumLimits"); !clim.empty()) {
    any |= parse_attr(clim, "min", out.track_cockpit_lum_min);
    any |= parse_attr(clim, "max", out.track_cockpit_lum_max);
  }
  if (const std::string_view del = find_tag("ToneMapeDelay"); !del.empty()) {
    any |= parse_attr(del, "val", out.tone_map_delay);
  }
  return any;
}

}  // namespace world
