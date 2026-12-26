// FM4 `.fxobj`-driven world material resolver (verified against 421 unpacked FM4 `.fxobj` CTABs).
#include "fm4_material_resolve.h"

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
bool bind_fm4_road_ctab(std::string_view eff, const std::array<uint32_t, 8>& s, MeshMaterial& mm) {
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
  if (eff == "ROAD_BLND_DIFF_LOCALSPEC_3" || eff == "ROAD_BLND_DIFF_SPEC_TRILIN_3" ||
      eff == "ROAD_BLND_DIFF_SPEC_UNLIT_3") {
    // Retail CTAB: s0=Road, s1=BumpBlend, s2=Skids, s7=v3lighting.
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.splat, s[1]);
    bind_if_valid(mm.spec_map, s[2]);
    mm.is_road |= (kRoadModulate | kRoadNoise);
    return true;
  }
  if (eff == "ROAD_DIFF_SPEC_OVLY_2" || eff == "ROAD_DIFF_SPEC_OVLY_DETAILSCALE_2") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.spec_map, s[1]);
    return true;
  }
  return false;
}

bool bind_fm4_rdedg_rdline_ctab(std::string_view eff, const std::array<uint32_t, 8>& s, MeshMaterial& mm) {
  if (eff == "RDEDG_BLND_DIFF_LOCALSPEC_BUMP_4" || eff == "RDEDG_BLND_DIFF_SPEC_BUMP_4" ||
      eff == "RDEDG_BLND_DIFF_SPEC_BUMP_5") {
    // Retail CTAB: s0=Shoulder, s1=Road, s2=Skids, s4=BumpBlend, s7=v3lighting.
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.spec_map, s[2]);
    bind_if_valid(mm.splat, s[4]);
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
bool bind_fm4_shldr_terr_ctab(std::string_view eff, const std::array<uint32_t, 8>& s, MeshMaterial& mm) {
  if (eff == "SHLDR_4CLR_BLND_MASK_2" || eff == "SHLDR_4CLR_BLND_MASK_HDR_2") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.spec_map, s[1]);
    bind_if_valid(mm.splat, s[2]);
    mm.is_road |= (kRoadModulate | kRoadNoise);
    return true;
  }
  if (eff == "SHLDR_BLND_SPEC_2" || eff == "SHLDR_BLND_SPEC_2_VCOLOR" || eff == "SHLDR_BLND_SKIDSPEC_2" ||
      eff == "SHLDR_BLND_UV2_SPEC_2") {
    // Retail CTAB: s0=Blend_B, s1=Blend_A.
    bind_if_valid(mm.albedo, s[1]);
    bind_if_valid(mm.layer_b, s[0]);
    mm.layers = Layers::kVertexBlend;
    return true;
  }
  if (eff == "SHLDR_BLND_3" || eff == "SHLDR_BLND_SPEC_3" || eff == "SHLDR_BLND_UV2_SPEC_3" || eff == "TERR_BLND_3" ||
      eff == "TERR_BLND_SPEC_3" || eff == "TERR_2_BLND_SPEC_3" || eff == "TERR_2_BLND_SPEC_VCLR_3" ||
      eff == "TERR_BLNDUV2_SPEC_3" || eff == "TERR_BLND_SPEC_LIT_3") {
    // Retail CTAB: s0=Blend_A, s1=Blend_B, s5=Blend_Value, s7=Light_Map.
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.splat, s[5]);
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

bool bind_fm4_shldr_detail_ctab(std::string_view eff, const std::array<uint32_t, 8>& s, MeshMaterial& mm) {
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
  if (eff == "SHLDR_BLND_SPEC_DEPOSIT_5") {
    bind_if_valid(mm.albedo, s[0]);
    bind_if_valid(mm.layer_b, s[1]);
    bind_if_valid(mm.splat, s[2]);
    bind_if_valid(mm.layer_c, s[3]);
    bind_if_valid(mm.spec_map, s[4]);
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
    bind_if_valid(mm.splat, s[0]);
    bind_if_valid(mm.albedo, s[1]);
    bind_if_valid(mm.layer_b, s[2]);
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

  // Homespace HDRI sky (`HS_SKY_DIFF_HDRI_1` PS[1]/[2]): LogLuv HDRI decode + sky dome pass.
  if (fam == static_cast<uint32_t>(WorldEffectFamilyId::kFm4HomespaceHdriSky)) {
    mm.mat_consts.shader_flags_hi |= kWmfHiFm4HdriLogLuv;
    if (file_slot_tokens[0] != kNoTexture) mm.albedo = file_slot_tokens[0];
    mm.light_map = kNoTexture;
    mm.normal_map = kNoTexture;
    mm.spec_map = kNoTexture;
    mm.blend = Blend::kOpaque;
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
  if (!has_tok(eff, "_NOLM") && !has_tok(eff, "_VLIT") && mm.light_map == kNoTexture &&
      file_slot_tokens[7] != kNoTexture) {
    mm.light_map = file_slot_tokens[7];
  }

  if (!bind_fm4_water_ctab(eff, file_slot_tokens, mm, batch) && !bind_fm4_road_ctab(eff, file_slot_tokens, mm) &&
      !bind_fm4_rdedg_rdline_ctab(eff, file_slot_tokens, mm) && !bind_fm4_shldr_terr_ctab(eff, file_slot_tokens, mm) &&
      !bind_fm4_shldr_detail_ctab(eff, file_slot_tokens, mm)) {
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
