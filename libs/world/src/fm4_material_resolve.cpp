// FM4 `.fxobj`-driven world material resolver (verified against 421 unpacked FM4 `.fxobj` CTABs).
#include "fm4_material_resolve.h"

#include <cmath>

#include "fm3_material_resolve.h"

namespace world {
namespace {

bool starts_with(std::string_view s, std::string_view pfx) {
  return s.size() >= pfx.size() && s.compare(0, pfx.size(), pfx) == 0;
}

bool has_tok(std::string_view s, std::string_view needle) {
  return s.find(needle) != std::string_view::npos;
}

bool ends_with(std::string_view s, std::string_view sfx) {
  return s.size() >= sfx.size() && s.compare(s.size() - sfx.size(), sfx.size(), sfx) == 0;
}

bool fm4_finite_pos(float v, float lo = 0.01f, float hi = 256.0f) {
  return std::isfinite(v) && v >= lo && v <= hi;
}

float fm4_pc(const std::vector<std::array<float, 4>>& pc, size_t r, size_t c, float fb = 1.0f, float lo = 0.01f,
             float hi = 256.0f) {
  return (pc.size() > r && fm4_finite_pos(pc[r][c], lo, hi)) ? pc[r][c] : fb;
}

void copy_fm4_consts(const std::vector<std::array<float, 4>>& pc, MeshMaterial& mm) {
  auto ok4 = [](const std::array<float, 4>& a) {
    return std::isfinite(a[0]) && std::isfinite(a[1]) && std::isfinite(a[2]) && std::isfinite(a[3]);
  };
  if (pc.size() > 0u && ok4(pc[0])) mm.mat_consts.c0 = pc[0];
  if (pc.size() > 1u && ok4(pc[1])) mm.mat_consts.c1 = pc[1];
  if (pc.size() > 2u && ok4(pc[2])) mm.mat_consts.c2 = pc[2];
  if (pc.size() > 3u && ok4(pc[3])) mm.mat_consts.c3 = pc[3];
  if (pc.size() > 4u && ok4(pc[4])) mm.mat_consts.c4 = pc[4];
  if (pc.size() > 5u && ok4(pc[5])) mm.mat_consts.c5 = pc[5];
}

void bind_if_valid(uint32_t& dst, uint32_t tok) {
  if (tok != kNoTexture) dst = tok;
}

uint32_t classify_fm4_effect_family(std::string_view norm_eff, bool is_sky_model) {
  if (has_tok(norm_eff, "HS_SKY_DIFF_HDRI") || has_tok(norm_eff, "SKY_DIFF_HDRI")) {
    return static_cast<uint32_t>(WorldEffectFamilyId::kFm4HomespaceHdriSky);
  }
  if (is_sky_model || has_tok(norm_eff, "SKY_DIFF") || starts_with(norm_eff, "SKY_")) {
    return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Sky);
  }
  if (starts_with(norm_eff, "SHLDR_")) return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Shoulder);
  if (starts_with(norm_eff, "ROAD_") || starts_with(norm_eff, "RDEDG_") || starts_with(norm_eff, "RDLINE_") ||
      starts_with(norm_eff, "RDDET_") || starts_with(norm_eff, "HS_RDBLND_")) {
    return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Road);
  }
  if (starts_with(norm_eff, "TERR_")) return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Terrain);
  if (starts_with(norm_eff, "BARR_")) return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Barrier);
  if (starts_with(norm_eff, "TREE_") || has_tok(norm_eff, "FOLIAGE") || starts_with(norm_eff, "GRASS_")) {
    return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Foliage);
  }
  if (starts_with(norm_eff, "WATER_") || starts_with(norm_eff, "LAKE_") || starts_with(norm_eff, "OCEAN_") ||
      starts_with(norm_eff, "RIVER_")) {
    return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Water);
  }
  if (has_tok(norm_eff, "DECAL") || has_tok(norm_eff, "SKID")) {
    return static_cast<uint32_t>(WorldEffectFamilyId::kFm4Decal);
  }
  return static_cast<uint32_t>(WorldEffectFamilyId::kGeneric);
}

// Binds FM4 water shaders verified against retail LAKE_/OCEAN_/RIVER_ .fxobj CTABs.
bool bind_fm4_water_ctab(std::string_view eff, const std::array<uint32_t, 8>& s, MeshMaterial& mm,
                         WorldVisualBatch& batch) {
  if (eff == "OCEAN_ANIM_NORM_REFL_5" || eff == "LAKE_ANIM_NORM_OPAC_REFL_3") {
    mm.is_water = 1u;
    mm.albedo = kNoTexture;
    bind_if_valid(mm.mat_consts.cubemap_tex_record, s[0]);
    bind_if_valid(mm.normal_map, s[1]);
    if (eff == "LAKE_ANIM_NORM_OPAC_REFL_3") {
      bind_if_valid(mm.layer_b, s[2]);
      if (mm.layer_b != kNoTexture) mm.mat_consts.shader_flags |= kWmfWaterNormalB;
    }
    if (mm.mat_consts.cubemap_tex_record != kNoTexture) mm.mat_consts.shader_flags |= kWmfWaterCube;
    batch.material_flags |= kMatWater;
    return true;
  }
  if (eff == "RIVER_ANIM_REFL_NORM_5") {
    // Retail RIVER_ANIM_REFL_NORM_5.fxobj: s0=Rapids, s1=CubeMap, s2=NormalB, s3=NormalA, s7=Light_Map.
    mm.is_water = 1u;
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.mat_consts.cubemap_tex_record, s[1]);
    bind_if_valid(mm.layer_b, s[2]);
    bind_if_valid(mm.normal_map, s[3]);
    if (mm.mat_consts.cubemap_tex_record != kNoTexture) mm.mat_consts.shader_flags |= kWmfWaterCube;
    if (mm.layer_b != kNoTexture) mm.mat_consts.shader_flags |= kWmfWaterNormalB;
    batch.material_flags |= kMatWater;
    return true;
  }
  return false;
}

// Binds FM4 road / road-edge / road-line shaders verified against retail .fxobj CTABs.
bool bind_fm4_road_ctab(std::string_view eff, const std::array<uint32_t, 8>& s,
                        const std::vector<std::array<float, 4>>& pc, MeshMaterial& mm) {
  if (eff == "ROAD_VCLR_1") {
    // Retail FM4 ROAD_VCLR_1.fxobj: s0=Road(world.xz*c1.x), s7=v3lighting; Road*COLOR0.rgb + c0.rgb.
    bind_if_valid(mm.albedo, s[0]);
    mm.layers = Layers::kOne;
    mm.layer_b = kNoTexture;
    mm.is_road = kRoadSurface;
    mm.anim_flag = 7u;
    mm.mat_consts.c0 = {0.0f, 0.0f, 0.0f, 0.0f};
    mm.mat_consts.c1 = {1.0f, 1.0f, 1.0f, 1.0f};
    copy_fm4_consts(pc, mm);
    const float sc = (pc.size() > 1u && fm4_finite_pos(pc[1][0], 0.005f, 64.0f)) ? (pc[1][0] / 1.25f) : (1.0f / 1.25f);
    mm.tiling = {sc, sc, 1.0f, 1.0f};
    mm.mat_consts.shader_flags_hi |= kWmfHiFm4RoadVclr1;
    return true;
  }
  if (eff == "ROAD_BLND_2" || eff == "ROAD_BLND_TRILIN_2" || eff == "ROAD_4CLR_BLND_2" || eff == "SHLDR_BLND_2" ||
      eff == "ROAD_BLND_NORM_ANI3_4" || eff == "ROAD_BLND_REFL_NORM_4" || eff == "ROAD_BLND_REFL_NORM_ANI3_VCLR_4" ||
      eff == "ROAD_BLND_REFL_NORM_NOCUBE_4" || eff == "HS_RDBLND_REFLNORM_ANISO_VALPHA_4") {
    // Retail CTAB: s0=Blend_B, s1=Blend_Value, optional s2=CubeMap (or NormalMap on NOCUBE), s3=NormalMap.
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[0]);
    bind_if_valid(mm.splat, s[1]);
    bind_if_valid(mm.spec_map, s[1]);
    if (eff == "ROAD_BLND_REFL_NORM_NOCUBE_4") {
      bind_if_valid(mm.normal_map, s[2]);
    } else if (eff == "ROAD_BLND_NORM_ANI3_4") {
      bind_if_valid(mm.normal_map, s[3]);
    } else {
      bind_if_valid(mm.mat_consts.cubemap_tex_record, s[2]);
      bind_if_valid(mm.normal_map, s[3]);
    }
    return true;
  }
  if (eff == "ROAD_2BLND_3" || eff == "ROAD_2BLND_TRILIN_3" || eff == "ROAD_2BLND_UV3_3") {
    // Retail CTAB: s0=Blend_B/Detail, s1=Blend_A/Color, s2=Blend_Value.
    bind_if_valid(mm.albedo, s[1]);
    bind_if_valid(mm.layer_b, s[0]);
    bind_if_valid(mm.splat, s[2]);
    mm.layers = Layers::kSplat;
    return true;
  }
  if (eff == "ROAD_BLND_DIFF_SPEC_3" || eff == "ROAD_BLND_DIFF_LOCALSPEC_3" || eff == "ROAD_BLND_DIFF_SPEC_TRILIN_3" ||
      eff == "ROAD_BLND_DIFF_SPEC_UNLIT_3") {
    // Retail FM4 CTAB: s0=Road(world.xz*c2.x), s1=BumpBlend(TC1.x, TC1.y*c2.y; world.xz*c2.z), s2=Skids(TC2),
    // s7=v3lighting(TC2); c0.rgb=skid_tint, c1.rgb=road_add, c2=(road_sc, bb_vy, bb_gz).
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.splat, s[1]);
    bind_if_valid(mm.spec_map, s[2]);
    mm.layers = Layers::kOne;
    mm.layer_b = kNoTexture;
    mm.is_road = kRoadSurface | kRoadModulate | kRoadNoise;
    mm.anim_flag = 7u;
    mm.mat_consts.shader_flags |= (kWmfFm3RoadModulate | kWmfFm3RoadDiffSpec3);
    const float r_sc = (pc.size() > 2u && fm4_finite_pos(pc[2][0], 0.005f, 128.0f)) ? pc[2][0] : 1.0f;
    const float bb_y = (pc.size() > 2u && fm4_finite_pos(pc[2][1], 0.005f, 128.0f)) ? pc[2][1] : 1.0f;
    const float bb_z = (pc.size() > 2u && fm4_finite_pos(pc[2][2], 0.005f, 128.0f)) ? pc[2][2] : 1.0f;
    mm.tiling = {r_sc / 1.25f, r_sc / 1.25f, 1.0f, 1.0f};
    mm.mat_consts.c0 = {r_sc, bb_y, bb_z, bb_z};
    mm.mat_consts.c1 = (pc.size() > 1u) ? pc[1] : std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f};
    mm.mat_consts.c2 = (!pc.empty()) ? pc[0] : std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c4 = {1.0f, 1.0f, 0.0f, 0.0f};
    return true;
  }
  if (eff == "ROAD_DIFF_SPEC_OVLY_2" || eff == "ROAD_DIFF_SPEC_OVLY_DETAILSCALE_2") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.spec_map, s[1]);
    return true;
  }
  return false;
}

bool bind_fm4_rdedg_rdline_ctab(std::string_view eff, const std::array<uint32_t, 8>& s,
                                const std::vector<std::array<float, 4>>& pc, MeshMaterial& mm) {
  if (eff == "RDEDG_BLND_DIFF_LOCALSPEC_BUMP_4" || eff == "RDEDG_BLND_DIFF_SPEC_BUMP_4" ||
      eff == "RDEDG_BLND_DIFF_SPEC_BUMP_5") {
    // Retail FM4 CTAB: s0=Shoulder(TC0*c0.xy), s1=Road(world.xz*c0.z), s2=Skids(TC2), s4=BumpBlend(TC1*c3.z, xz*c0.w).
    // Remap onto kWmfHiFm3RdedgBump4 (albedo=Road, layer_b=Shoulder, spec_map=Skids, splat=BumpBlend).
    bind_if_valid(mm.albedo, s[1]);
    bind_if_valid(mm.layer_b, s[0]);
    bind_if_valid(mm.spec_map, s[2]);
    bind_if_valid(mm.splat, s[4]);
    mm.blend = Blend::kOpaque;
    mm.is_road = kRoadSurface;
    mm.anim_flag = 0u;
    const float sx = (!pc.empty() && fm4_finite_pos(pc[0][0])) ? pc[0][0] : 1.0f;
    const float sy = (!pc.empty() && fm4_finite_pos(pc[0][1])) ? pc[0][1] : 1.0f;
    const float r_sc = (!pc.empty() && fm4_finite_pos(pc[0][2], 0.005f, 128.0f)) ? pc[0][2] : 1.0f;
    const float bb_z = (!pc.empty() && fm4_finite_pos(pc[0][3], 0.005f, 128.0f)) ? pc[0][3] : 1.0f;
    const float bb_y = (pc.size() > 3u && fm4_finite_pos(pc[3][2], 0.005f, 128.0f)) ? pc[3][2] : 1.0f;
    mm.tiling = {1.0f, 1.0f, sx, sy};
    mm.mat_consts.c0 = {r_sc, sx, sy, 1.0f};
    mm.mat_consts.c1 = (pc.size() > 2u) ? pc[2] : std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f};
    mm.mat_consts.c2 = (pc.size() > 1u) ? pc[1] : std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c3 = {1.0f, bb_y, bb_z, 1.0f};
    mm.mat_consts.c4 = {1.0f, 1.0f, 0.0f, 0.0f};
    if (mm.albedo != kNoTexture && mm.layer_b != kNoTexture && mm.splat != kNoTexture) {
      mm.layers = Layers::kSplat;
      mm.mat_consts.shader_flags_hi |= kWmfHiFm3RdedgBump4;
    }
    return true;
  }
  if (eff == "RDEDG_BLND_DIFF_OPAC_3") {
    // Retail CTAB: s0=Diff_Texture_DetailGrain, s1=Blend_Value, s2=Opacity.
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[0]);
    bind_if_valid(mm.splat, s[1]);
    bind_if_valid(mm.spec_map, s[2]);
    return true;
  }
  if (eff == "RDEDG_BLND_DIFF_SPEC_DECAL_MIX_5" || eff == "RDEDG_BLND_DIFF_SPEC_MIX_4") {
    // Retail CTAB: s0=OffsetMixMap, s1=Blend_A, s2=Blend_B, [s3=RoadDecal], s3/s4=Blend_Value.
    bind_if_valid(mm.albedo, s[1]);
    bind_if_valid(mm.layer_b, s[2]);
    const bool has_decal = (eff == "RDEDG_BLND_DIFF_SPEC_DECAL_MIX_5");
    bind_if_valid(mm.splat, has_decal ? s[4] : s[3]);
    bind_if_valid(mm.spec_map, has_decal ? s[3] : s[0]);
    mm.layers = Layers::kSplat;
    return true;
  }
  if (eff == "RDEDG_BLND_DIFF_SPEC_OVLY_BLUR_4") {
    // Retail CTAB: s0=SHLDR_Blend, s1=DetailGrain, s2=RoadOverlay, s3=EdgeBlend.
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.layer_c, s[2]);
    bind_if_valid(mm.splat, s[3]);
    return true;
  }
  if (eff == "RDEDG_BLND_DIFF_SPEC_SKID_4") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.spec_map, s[2]);
    bind_if_valid(mm.splat, s[3]);
    mm.layers = Layers::kSplat;
    return true;
  }
  if (eff == "RDEDG_BLND_REFL_NORM_6" || eff == "RDEDG_BLND_UV2_REFL_NORM_6") {
    // Retail CTAB: s0=Blend_B, s1=Skids, s2=Shoulder, s3/s4=NormalMap, s4/s5=Blend_Value.
    const bool uv2 = (eff == "RDEDG_BLND_UV2_REFL_NORM_6");
    bind_if_valid(mm.albedo, s[2]);
    bind_if_valid(mm.layer_b, s[0]);
    bind_if_valid(mm.spec_map, s[1]);
    bind_if_valid(mm.normal_map, uv2 ? s[3] : s[4]);
    bind_if_valid(mm.splat, uv2 ? s[4] : s[5]);
    return true;
  }
  if (eff == "RDEDG_OVLY_BLND_DIFF_SPEC_3" || eff == "RDEDG_SHLDR_BLND_DIFF_SPEC_5") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.splat, s[2]);
    mm.layers = Layers::kSplat;
    return true;
  }
  if (eff == "RDEDG_DIFF_OPAC_2_HQ" || eff == "RDLINE_BLND_DIFF_OPAC_2_HQ") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.splat, s[1]);
    bind_if_valid(mm.mat_consts.cubemap_tex_record, s[2]);
    bind_if_valid(mm.normal_map, s[3]);
    return true;
  }
  if (eff == "RDLINE_BLND_SPEC_OPAC_3" || eff == "RDLINE_BLND_SPEC_OPAC_3_HQ") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.splat, s[1]);
    bind_if_valid(mm.spec_map, s[2]);
    if (ends_with(eff, "_HQ")) {
      bind_if_valid(mm.mat_consts.cubemap_tex_record, s[3]);
      bind_if_valid(mm.normal_map, s[4]);
    }
    return true;
  }
  if (eff == "RDDET_DIFF_OPAC_NORM_3" || eff == "RDDET_DIFF_OPAC_NORM_ALPHA_3") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.normal_map, s[2]);
    return true;
  }
  return false;
}

// Binds FM4 shoulder & terrain multi-layer blend shaders verified against retail .fxobj CTABs.
bool bind_fm4_shldr_terr_ctab(std::string_view eff, const std::array<uint32_t, 8>& s,
                              const std::vector<std::array<float, 4>>& pc, MeshMaterial& mm) {
  if (eff == "SHLDR_4CLR_BLND_MASK_2" || eff == "SHLDR_4CLR_BLND_MASK_HDR_2") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.spec_map, s[1]);
    bind_if_valid(mm.splat, s[2]);
    mm.is_road |= (kRoadModulate | kRoadNoise);
    return true;
  }
  if (eff == "SHLDR_BLND_SPEC_2" || eff == "SHLDR_BLND_SPEC_2_VCOLOR" || eff == "SHLDR_BLND_SKIDSPEC_2" ||
      eff == "SHLDR_BLND_UV2_SPEC_2") {
    // Retail FM4 SHLDR_BLND_SPEC_2.fxobj: multiplicative Blend_A(TC0*c1.xy) * Blend_B(TC2*c0.xy) * c0.z.
    bind_if_valid(mm.albedo, s[1]);
    bind_if_valid(mm.layer_b, s[0]);
    mm.layers = Layers::kVertexBlend;
    mm.mat_consts.c0 = mm.mat_consts.c1 = {1.0f, 1.0f, 1.0f, 1.0f};
    copy_fm4_consts(pc, mm);
    mm.tiling = {fm4_pc(pc, 1, 0), fm4_pc(pc, 1, 1), fm4_pc(pc, 0, 0), fm4_pc(pc, 0, 1)};
    mm.mat_consts.shader_flags_hi |= (kWmfHiFm4ShldrMul2 | kWmfHiSumoLayerBUv1);
    return true;
  }
  if (eff == "SHLDR_BLND_3") {
    // Retail FM4 SHLDR_BLND_3.fxobj PS[3]: Blend_A(TC0*c0.xy), Blend_B(TC1*c2.xy)*c1.rgb, Blend_Value(TC2).g;
    // albedo = (mix(A, B*c1.rgb, bv) * COLOR0.rgb + COLOR0.a * c3.rgb) * c0.z (c2.z is spec power, NOT blue tint).
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.splat, s[5]);
    mm.mat_consts.shader_flags |= kWmfSplatGreen;
    if (mm.layer_b != kNoTexture && mm.splat != kNoTexture) mm.layers = Layers::kSplat;
    mm.tiling = {fm4_pc(pc, 0, 0), fm4_pc(pc, 0, 1), fm4_pc(pc, 2, 0), fm4_pc(pc, 2, 1)};
    mm.mat_consts.c0 = {1.0f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c1 = {1.0f, 1.0f, fm4_pc(pc, 0, 2, 1.0f, 0.0f, 16.0f), 1.0f};
    mm.mat_consts.c2 = (pc.size() > 1u) ? pc[1] : std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c3 = (pc.size() > 3u) ? pc[3] : std::array<float, 4>{0.0f, 0.0f, 0.0f, 0.0f};
    mm.mat_consts.c4 = {1.0f, 1.0f, 0.0f, 0.0f};
    mm.mat_consts.shader_flags_hi |= (kWmfHiFm4TerrVclrMul | kWmfHiSumoLayerBUv1);
    return true;
  }
  if (eff == "SHLDR_BLND_SPEC_3" || eff == "SHLDR_BLND_UV2_SPEC_3" || eff == "TERR_BLND_3" ||
      eff == "TERR_BLND_SPEC_3" || eff == "TERR_2_BLND_SPEC_3" || eff == "TERR_2_BLND_SPEC_VCLR_3" ||
      eff == "TERR_BLNDUV2_SPEC_3" || eff == "TERR_BLND_SPEC_LIT_3") {
    // Retail FM4 CTAB: s0=Blend_A, s1=Blend_B, s5=Blend_Value(.y green channel), s7=Light_Map.
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.splat, s[5]);
    mm.mat_consts.shader_flags |= kWmfSplatGreen;
    if (mm.layer_b != kNoTexture && mm.splat != kNoTexture) mm.layers = Layers::kSplat;
    if (starts_with(eff, "SHLDR_")) {
      mm.mat_consts.c0 = mm.mat_consts.c1 = mm.mat_consts.c2 = {1.0f, 1.0f, 1.0f, 1.0f};
      copy_fm4_consts(pc, mm);
      mm.tiling = {fm4_pc(pc, 1, 0), fm4_pc(pc, 1, 1), fm4_pc(pc, 3, 0), fm4_pc(pc, 3, 1)};
      mm.mat_consts.c3 = {0.0f, 0.0f, 0.0f, 0.0f};
      mm.mat_consts.shader_flags_hi |= kWmfHiFm4TerrVclrMul;
    } else if (eff != "TERR_2_BLND_SPEC_VCLR_3") {
      mm.mat_consts.c1[2] = 1.0f;
      mm.mat_consts.c2 = {1.0f, 1.0f, 1.0f, 1.0f};
      mm.mat_consts.c3 = {0.0f, 0.0f, 0.0f, 0.0f};
      mm.mat_consts.shader_flags_hi |= kWmfHiFm4TerrVclrMul;
    } else {
      // Retail FM4 TERR_2_BLND_SPEC_VCLR_3.fxobj PS[3]: Blend_B uses TC1*c1.xy, Blend_Value uses TC2(.y).
      mm.mat_consts.c4 = {1.0f, 1.0f, 0.0f, 0.0f};
      mm.mat_consts.shader_flags_hi |= kWmfHiSumoLayerBUv1;
    }
    return true;
  }
  if (eff == "SHLDR_BLND_SPEC_6") {
    // Retail FM4 SHLDR_BLND_spec_6.fx: s0=Blend_A(c1.xy), s1=Blend_B(c2.xy), s2=Skid_Map, s6=Blend_Value(.y).
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.spec_map, s[2]);
    bind_if_valid(mm.splat, s[6]);
    mm.mat_consts.c0 = mm.mat_consts.c1 = mm.mat_consts.c2 = {1.0f, 1.0f, 1.0f, 1.0f};
    copy_fm4_consts(pc, mm);
    mm.tiling = {fm4_pc(pc, 1, 0), fm4_pc(pc, 1, 1), fm4_pc(pc, 2, 0), fm4_pc(pc, 2, 1)};
    mm.mat_consts.shader_flags |= kWmfSplatGreen;
    mm.mat_consts.shader_flags_hi |= kWmfHiFm4ShldrSpec6;
    if (mm.layer_b != kNoTexture && mm.splat != kNoTexture) mm.layers = Layers::kSplat;
    return true;
  }
  if (eff == "TERR_3_BLND_SPEC_4" || eff == "TERR_BLND_SPEC_4") {
    // Retail CTAB: s0=Blend_A, s1=Blend_B, s2=Blend_C, s6=Blend_Value.
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.layer_c, s[2]);
    bind_if_valid(mm.splat, s[6]);
    if (mm.layer_b != kNoTexture && mm.splat != kNoTexture) mm.layers = Layers::kSplat;
    return true;
  }
  if (eff == "TERR_BLND_SPEC_5") {
    // Retail CTAB: s0=Blend_A, s1=Blend_B, s2=Blend_Value, s3=Blend_C.
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.splat, s[2]);
    bind_if_valid(mm.layer_c, s[3]);
    if (mm.layer_b != kNoTexture && mm.splat != kNoTexture) mm.layers = Layers::kSplat;
    return true;
  }
  return false;
}

bool bind_fm4_shldr_deposit_ctab(std::string_view eff, const std::array<uint32_t, 8>& s,
                                 const std::vector<std::array<float, 4>>& pc, MeshMaterial& mm) {
  if (eff == "SHLDR_BLND_SPEC_DEPOSIT_5") {
    // Retail FM4 SHLDR_BLND_SPEC_DEPOSIT_5.fxobj PS[3]: s0=Blend_A(TC0*c0.yz), s1=Blend_B(TC0*c1.xy),
    // s2=BlendVal(TC2,.y), s3=Deposit(TC1*c2.xy), s4=heightMap(TC0*c3.xy,.y), s7=Light_Map(TC2).
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.splat, s[2]);
    bind_if_valid(mm.layer_c, s[3]);
    bind_if_valid(mm.spec_map, s[4]);
    mm.mat_consts.c0 = {1.0f, 1.0f, 1.0f, 10.0f};
    mm.mat_consts.c1 = mm.mat_consts.c2 = mm.mat_consts.c3 = {1.0f, 1.0f, 1.0f, 1.0f};
    copy_fm4_consts(pc, mm);
    mm.tiling = {fm4_pc(pc, 0, 1), fm4_pc(pc, 0, 2), fm4_pc(pc, 1, 0), fm4_pc(pc, 1, 1)};
    mm.tiling_c = {fm4_pc(pc, 2, 0), fm4_pc(pc, 2, 1)};
    mm.mat_consts.c4 = {1.0f, 1.0f, 0.0f, 0.0f};
    mm.mat_consts.shader_flags |= kWmfSplatGreen;
    mm.mat_consts.shader_flags_hi |= kWmfHiFm4ShldrDeposit5;
    if (mm.layer_b != kNoTexture && mm.splat != kNoTexture) mm.layers = Layers::kSplat;
    return true;
  }
  if (eff == "SHLDR_DIFF_SPEC_DEPOSIT_UV2_5") {
    // Retail FM4 SHLDR_DIFF_SPEC_DEPOSIT_UV2_5.fxobj PS[3]: s0=Base(TC0*c0.yz), s1=Deposit(TC1*c1.xy),
    // s5=heightMap(TC0*c4.xy,.y), s7=Light_Map(TC2).
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[0]);
    bind_if_valid(mm.layer_c, s[1]);
    bind_if_valid(mm.spec_map, s[5]);
    const float ax = fm4_pc(pc, 0, 1), ay = fm4_pc(pc, 0, 2);
    mm.tiling = {ax, ay, 1.0f, 1.0f};
    mm.tiling_c = {fm4_pc(pc, 1, 0), fm4_pc(pc, 1, 1)};
    mm.mat_consts.c0 = {fm4_pc(pc, 0, 0, 1.0f, 0.0f, 16.0f), ax, ay, fm4_pc(pc, 1, 3, 10.0f, 0.01f, 256.0f)};
    mm.mat_consts.c3 = (pc.size() > 4u) ? pc[4] : std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c4 = {1.0f, 1.0f, 0.0f, 0.0f};
    mm.mat_consts.shader_flags_hi |= kWmfHiFm4ShldrDeposit5;
    if (mm.layer_c != kNoTexture) mm.layers = Layers::kSplat;
    return true;
  }
  return false;
}

bool bind_fm4_shldr_detail_ctab(std::string_view eff, const std::array<uint32_t, 8>& s,
                                const std::vector<std::array<float, 4>>& pc, MeshMaterial& mm) {
  if (bind_fm4_shldr_deposit_ctab(eff, s, pc, mm)) return true;
  if (eff == "SHLDR_BLND_SPEC_5" || eff == "SHLDR_BLND_SPEC_NOROTATE_5" || eff == "SHLDR_BLND_SPEC_NOROTATE_UV2_5" ||
      eff == "TERR_BLND_SPEC_NOROTATE_5") {
    // Retail CTAB: s0=Diffuse_A, s1=Diffuse_B, s2=Blend_A, s3=Diffuse_C, s4=Blend_B.
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[4] != kNoTexture ? s[4] : s[1]);
    bind_if_valid(mm.splat, s[2]);
    bind_if_valid(mm.layer_c, s[3]);
    return true;
  }
  if (eff == "SHLDR_BLND_SPEC_DECAL_NORM_5" || eff == "SHLDR_BLND_SPEC_DECAL_NORM_NOCUBE_5" ||
      eff == "SHLDR_BLND_SPEC_DECAL_UV2_NORM_5") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.layer_c, s[2]);
    bind_if_valid(mm.splat, s[3]);
    if (eff == "SHLDR_BLND_SPEC_DECAL_NORM_5") bind_if_valid(mm.mat_consts.cubemap_tex_record, s[4]);
    bind_if_valid(mm.normal_map, s[5]);
    mm.layers = Layers::kSplat;
    return true;
  }
  if (eff == "SHLDR_BLND_SPEC_NORM_4" || eff == "SHLDR_BLND_SPEC_NORM_NOCUBE_4" ||
      eff == "SHLDR_BLND_SPEC_NORM_NOCUBE_6") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    if (eff == "SHLDR_BLND_SPEC_NORM_4") {
      bind_if_valid(mm.mat_consts.cubemap_tex_record, s[2]);
      bind_if_valid(mm.normal_map, s[3]);
    } else if (eff == "SHLDR_BLND_SPEC_NORM_NOCUBE_6") {
      bind_if_valid(mm.normal_map, s[2]);
      bind_if_valid(mm.spec_map, s[3]);
    } else {
      bind_if_valid(mm.normal_map, s[3]);
    }
    bind_if_valid(mm.splat, s[4]);
    mm.layers = Layers::kSplat;
    return true;
  }
  if (eff == "SHLDR_BLND_SPEC_VCLR_DUALMIX_4") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.spec_map, s[3]);
    bind_if_valid(mm.splat, s[6]);
    mm.mat_consts.c0 = mm.mat_consts.c1 = mm.mat_consts.c2 = mm.mat_consts.c3 = {1.0f, 1.0f, 1.0f, 1.0f};
    copy_fm4_consts(pc, mm);
    mm.tiling = {fm4_pc(pc, 1, 0), fm4_pc(pc, 1, 1), fm4_pc(pc, 3, 0), fm4_pc(pc, 3, 1)};
    mm.mat_consts.c1[2] = 1.0f;
    mm.mat_consts.c3 = {0.0f, 0.0f, 0.0f, 0.0f};
    mm.mat_consts.shader_flags |= kWmfSplatGreen;
    mm.mat_consts.shader_flags_hi |= kWmfHiFm4TerrVclrMul;
    mm.layers = Layers::kSplat;
    return true;
  }
  if (eff == "SHLDR_BLND_SKID_SPEC_4") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.spec_map, s[2]);
    bind_if_valid(mm.splat, s[6]);
    mm.layers = Layers::kSplat;
    return true;
  }
  if (eff == "SHLDR_BLND_DIFF_SPEC_VCLR_RNDM_3") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.splat, s[3]);
    return true;
  }
  if (eff == "SHLDR_DIFF_SPEC_DECAL_4" || eff == "SHLDR_DIFF_SPEC_MULT_NORM_4") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.normal_map, s[3]);
    return true;
  }
  if (eff == "SHLDR_DIFF_SPEC_DECAL_MULT_NORM_5") {
    // Retail FM4 SHLDR_DIFF_SPEC_DECAL_MULT_NORM_5.fxobj PS[3]: s1=Diffuse(TC0*c1.xy), s2=Decal(TC1*c2.xy), s0=Mask.
    bind_if_valid(mm.splat, s[0]);
    bind_if_valid(mm.albedo, s[1]);
    bind_if_valid(mm.layer_b, s[2]);
    mm.tiling = {fm4_pc(pc, 1, 0), fm4_pc(pc, 1, 1), fm4_pc(pc, 2, 0), fm4_pc(pc, 2, 1)};
    return true;
  }
  if (eff == "SHLDR_DIFF_SPEC_OVLY_VENDOR_2") {
    bind_if_valid(mm.spec_map, s[0]);
    bind_if_valid(mm.albedo, s[1]);
    return true;
  }
  return false;
}

// Binds FM4 prop / barrier / sign / chain / anim / Homespace CTABs (REFL, HQ, CMS, SPEC_OPAC, CLR, NORM).
void bind_fm4_prop_and_hq_ctab(std::string_view eff, const std::array<uint32_t, 8>& s, MeshMaterial& mm) {
  if (eff == "ANIM_WINDSOCK_DIFF_SPEC_NORM_3_NOLM" || eff == "ANIM_FLAG_DIFF_SPEC_NORM_3_NOLM") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.normal_map, s[1]);
    bind_if_valid(mm.spec_map, s[2]);
    if (mm.spec_map != kNoTexture) mm.mat_consts.shader_flags |= kWmfSpecIsNormB;
    return;
  }
  if (eff == "DIFF_OPAC_REFL_2") {
    bind_if_valid(mm.mat_consts.cubemap_tex_record, s[0]);
    bind_if_valid(mm.albedo, s[1]);
    return;
  }
  if (eff == "HS_DIFFSPECR_OPAC_NORM_SHAD_ALPHA" || eff == "ANIM_FERRIS_CAR_DIFF_SPEC_REFL_2" ||
      eff == "ANIM_GONDOLA_DIFF_SPEC_REFL_3" || (starts_with(eff, "DIFF_") && has_tok(eff, "_REFL"))) {
    // Retail CTAB: s0=SPEC/SPECR, s1=Cube_Map/ReflCubemap, s2=Diffuse_Texture, [s3=Normal_Map or Paint_Mask].
    bind_if_valid(mm.spec_map, s[0]);
    bind_if_valid(mm.mat_consts.cubemap_tex_record, s[1]);
    bind_if_valid(mm.albedo, s[2]);
    if (eff == "DIFF_CLR_SPEC_OPAC_REFL_4") {
      bind_if_valid(mm.splat, s[3]);
      bind_if_valid(mm.layer_b, s[4]);
    } else if (has_tok(eff, "_NORM")) {
      bind_if_valid(mm.normal_map, s[3]);
    }
    return;
  }
  if (eff == "DIFF_SPEC_DIST_OVLY_2") {
    bind_if_valid(mm.layer_b, s[0]);
    bind_if_valid(mm.albedo, s[1]);
    return;
  }
  if (eff == "DIFF_SPEC_DECAL_3") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    return;
  }
  if (eff == "DIFF_SPEC_DEPOSIT_4" || eff == "DIFF_SPEC_DEPOSIT_UV2_4") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.splat, s[2]);
    return;
  }
  if (eff == "DIFF_CLR_SPEC_2" || eff == "DIFF_CLR_OPAC_3" || eff == "BARR_SHAD_DIFF_CLR_SPEC_2") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.spec_map, s[1]);
    bind_if_valid(mm.layer_b, s[2]);
    return;
  }
  if (eff == "DIFF_CLR_SPEC_OPAC_3") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.splat, s[1]);
    bind_if_valid(mm.layer_b, s[2]);
    bind_if_valid(mm.spec_map, s[3]);
    return;
  }
  if (eff == "DIFF_SPEC_NORM_SHAD_3" || eff == "DIFF_SPEC_NORM_SHAD_VLIT_3") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.normal_map, s[2]);
    return;
  }
  if (eff == "DIFF_SPEC_OPAC_NORM_SHAD_3_2SD") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.spec_map, s[1]);
    bind_if_valid(mm.normal_map, s[3]);
    return;
  }
  if (eff == "CHAIN_DIFF_OPAC_2_2SD_CMS" || eff == "SIGN_DIFF_SPEC_1_CMS" || eff == "SIGN_DIFF_SPEC_SHAD_1_CMS") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.mat_consts.cubemap_tex_record, s[1]);
    return;
  }
  if (eff == "CHAIN_DIFF_SPEC_OPAC_3_2SD_CMS") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.spec_map, s[1]);
    bind_if_valid(mm.mat_consts.cubemap_tex_record, s[2]);
    return;
  }
  // FM4 *_HQ shaders: s0=Diffuse, [s1=SPEC on SPEC_OPAC], s1/s2=CubeMap, s2/s3=NormalMap.
  if (ends_with(eff, "_HQ")) {
    const bool has_spec_s1 = has_tok(eff, "SPEC_OPAC");
    bind_if_valid(mm.albedo, s[0]);
    if (has_spec_s1) {
      bind_if_valid(mm.spec_map, s[1]);
      if (eff != "DIFF_SPEC_OPAC_2_HQ") {
        bind_if_valid(mm.mat_consts.cubemap_tex_record, s[2]);
        bind_if_valid(mm.normal_map, s[3]);
      }
    } else {
      bind_if_valid(mm.mat_consts.cubemap_tex_record, s[1]);
      bind_if_valid(mm.normal_map, s[2]);
    }
    return;
  }
  // Remaining s1=SPEC/Paint_Mask/Specular shaders (DIFF_SPEC_OPAC_2*, BARR_SHAD_DIFF_*_2, CHAIN_*, SIGN_*, ANIM_*).
  if (has_tok(eff, "SPEC_OPAC") || has_tok(eff, "TINT_SPEC_2") || eff == "BARR_SHAD_DIFF_SPEC_NOLM_2") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.spec_map, s[1]);
  }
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

  // Homespace HDRI sky (`HS_SKY_DIFF_HDRI_1` / `HS_SKY_DIFF_HDRI_SHAD_1` PS[1]): LogLuv HDRI decode + world stage.
  if (fam == static_cast<uint32_t>(WorldEffectFamilyId::kFm4HomespaceHdriSky)) {
    mm.mat_consts.shader_flags_hi |= kWmfHiFm4HdriLogLuv;
    // Retail HS_SKY_DIFF_HDRI_SHAD_1 (live Xenos HomeSpace03 Draw #524): shadow floor c240 = 0.41.
    mm.mat_consts.c0[3] = has_tok(norm_eff, "_SHAD_") ? 0.41f : 0.0f;
    if (file_slot_tokens[0] != kNoTexture) mm.albedo = file_slot_tokens[0];
    mm.light_map = kNoTexture;
    mm.normal_map = kNoTexture;
    mm.spec_map = kNoTexture;
    mm.blend = Blend::kOpaque;
    mm.anim_flag = 5u;
    mm.tiling = {1.0f, 1.0f, 1.0f, -1.0f};
    batch.tint_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
    batch.material_flags |= kMatSky;
    return;
  }

  // Whole-track projected lightmap shaders (`projTrackLightmap` s13 / c212).
  if (has_tok(norm_eff, "PROJLM") || has_tok(norm_eff, "PROJ_LM")) {
    mm.mat_consts.shader_flags_hi |= kWmfHiFm4ProjLightmap;
  }

  if (is_sky_model || starts_with(norm_eff, "SKY_")) return;
  const std::string_view eff = starts_with(norm_eff, "UI_") ? norm_eff.substr(3) : norm_eff;

  // Ensure s7 Light_Map / v3lighting is bound whenever present on non-_NOLM/_VLIT FM4 effects.
  const bool is_vlit_or_nolm = has_tok(eff, "_NOLM") || has_tok(eff, "_VLIT");
  if (is_vlit_or_nolm) {
    mm.light_map = kNoTexture;
    if (starts_with(eff, "DIFF_") || starts_with(eff, "BARR_") || starts_with(eff, "CHAIN_") ||
        starts_with(eff, "SIGN_")) {
      mm.anim_flag = 8u;
    }
  } else if (mm.light_map == kNoTexture && file_slot_tokens[7] != kNoTexture) {
    mm.light_map = file_slot_tokens[7];
  }

  // Retail FM4 DIFF_SPEC_TINT_1 / DIFF_SPEC_TINT_VLIT_1 / DIFF_TINT_VLIT_1_2SD: Diffuse(TC0*c1.xy) * c0.rgb * c1.z.
  if (starts_with(eff, "DIFF_") && has_tok(eff, "_TINT_")) {
    mm.mat_consts.c0 = {1.0f, 1.0f, 1.0f, 1.0f};
    mm.mat_consts.c1 = {1.0f, 1.0f, 1.0f, 1.0f};
    copy_fm4_consts(pixel_constants, mm);
    if (pixel_constants.size() > 1u && fm4_finite_pos(pixel_constants[1][0]) && fm4_finite_pos(pixel_constants[1][1])) {
      mm.tiling[0] = pixel_constants[1][0];
      mm.tiling[1] = pixel_constants[1][1];
    }
    mm.mat_consts.shader_flags_hi |= kWmfHiFm4TintC0C1z;
  } else if ((starts_with(eff, "DIFF_") && !has_tok(eff, "_REFL")) || starts_with(eff, "CHAIN_")) {
    if (!pixel_constants.empty() && fm4_finite_pos(pixel_constants[0][0]) && fm4_finite_pos(pixel_constants[0][1])) {
      mm.tiling[0] = pixel_constants[0][0];
      mm.tiling[1] = pixel_constants[0][1];
    }
  }

  if (!bind_fm4_water_ctab(eff, file_slot_tokens, mm, batch) &&
      !bind_fm4_road_ctab(eff, file_slot_tokens, pixel_constants, mm) &&
      !bind_fm4_rdedg_rdline_ctab(eff, file_slot_tokens, pixel_constants, mm) &&
      !bind_fm4_shldr_terr_ctab(eff, file_slot_tokens, pixel_constants, mm) &&
      !bind_fm4_shldr_detail_ctab(eff, file_slot_tokens, pixel_constants, mm)) {
    bind_fm4_prop_and_hq_ctab(eff, file_slot_tokens, mm);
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
