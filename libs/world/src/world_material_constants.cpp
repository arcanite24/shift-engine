#include "world/world.h"

#include <algorithm>
#include <cmath>

namespace world {
namespace {

constexpr uint32_t kGrassTextureId = 0x00005007u;

inline std::array<float, 4> get_const(const std::vector<std::array<float, 4>>& v, size_t i,
                                      std::array<float, 4> fallback = {1.0f, 1.0f, 1.0f, 1.0f}) {
  return i < v.size() ? v[i] : fallback;
}

inline float finite_nz(float v, float fallback) {
  return (std::isfinite(v) && std::fabs(v) > 1e-4f) ? v : fallback;
}

inline float finite_or(float v, float fallback) {
  return std::isfinite(v) ? v : fallback;
}

inline bool starts_with(const std::string& s, const char* prefix) {
  return s.rfind(prefix, 0) == 0;
}

inline bool has_token(const std::string& s, const char* tok) {
  return s.find(tok) != std::string::npos;
}

void resolve_sea_anim_water(MeshMaterial& mm, const std::array<uint32_t, 8>& file_slot_records,
                            const std::vector<std::array<float, 4>>& pc, std::span<const std::array<float, 4>> vc) {
  auto& mc = mm.mat_consts;
  // Retail FH2 sea_anim_norm_grad_refl_2/3.fxobj: s0=CubeMapSampler, s1=NormalMapSampler,
  // s2=NoiseMapSampler (bound to splat), pc[0..2]=c0..c2, vc[0]=vc3 (uvScale/scroll), vc[1]=vc4 (noiseScale).
  mm.splat = file_slot_records[2];
  mc.shader_flags_hi |= kWmfHiSeaAnim;
  if (has_token(mm.effect, "_3")) mc.shader_flags_hi |= kWmfHiSeaAnimFoam;
  mc.c0 = pc.size() > 0 ? pc[0] : std::array<float, 4>{1.0f, 0.85f, 1.0f, 0.45f};
  mc.c1 = pc.size() > 1 ? pc[1] : std::array<float, 4>{0.008f, 0.032f, 0.055f, 1.0f};
  mc.c2 = pc.size() > 2 ? pc[2] : std::array<float, 4>{0.25f, 0.95f, 0.03f, 1.0f};
  mc.c3 = vc.size() > 0 ? vc[0] : std::array<float, 4>{12.0f, 18.0f, 0.015f, -0.012f};
  mc.c4 = vc.size() > 1 ? vc[1] : std::array<float, 4>{2.5f, 1.0f, 0.0f, 0.0f};
  mc.wave_vs = {0.0f, 1.0f};
  mc.shader_flags |= kWmfHasWaterConst;
}

void resolve_fm3_ocean_anim_water(MeshMaterial& mm, const std::vector<std::array<float, 4>>& pc,
                                  std::span<const std::array<float, 4>> vc) {
  auto& mc = mm.mat_consts;
  // Retail FM3 OCEAN_ANIM_NORM_REFL_5.fxobj [0] VS + [1] PS:
  //   s0=CubeMapSampler, s1=NormalMapASampler (dual-sampled), NO second normal map, NO lightmap.
  //   pc[0]=c360_0 (grazing color), pc[1]=c360_1 (deep color), pc[2]=c360_2 (refl, spec, power, fresnel).
  //   vc[4]=vc360_7 (normStr, scroll2*100, uvScale2), vc[5]=vc360_8 (rot, scroll1*100, uvScale1).
  mm.layer_b = kNoTexture;
  mc.shader_flags &= ~kWmfWaterNormalB;
  mc.shader_flags_hi |= kWmfHiFm3OceanAnim;
  mc.c0 = pc.size() > 0 ? pc[0] : std::array<float, 4>{0.08f, 0.28f, 0.34f, 1.0f};
  mc.c1 = pc.size() > 1 ? pc[1] : std::array<float, 4>{0.01f, 0.08f, 0.14f, 1.0f};
  mc.c2 = pc.size() > 2 ? pc[2] : std::array<float, 4>{0.65f, 0.45f, 80.0f, 1.0f};
  mc.c3 = vc.size() > 4 ? vc[4] : std::array<float, 4>{0.5f, 0.5f, 0.5f, 1.0f};
  mc.c4 = vc.size() > 5 ? vc[5] : std::array<float, 4>{0.0f, -0.5f, 0.5f, 1.0f};
  mc.wave_vs = {0.0f, 1.0f};
  mc.shader_flags |= kWmfHasWaterConst;
}

void resolve_tree_constants(MeshMaterial& mm, const std::vector<std::array<float, 4>>& pc,
                            std::span<const std::array<float, 4>> vc) {
  auto& mc = mm.mat_consts;
  const bool is_anim = !has_token(mm.effect, "NOANIM");
  if (is_anim) mm.anim_flag = kAnimTreeSway;
  // Retail .rmb.bin vertex constants start at c3 (vc[i] == vc360_{i+3}).
  if (starts_with(mm.effect, "DIFF_TREEBEND")) {
    if (is_anim) mc.shader_flags |= kWmfTreeTrunkBend;
    if (!is_anim && pc.size() <= 2 && vc.size() <= 2) {
      // Retail FH2 DIFF_TREEBEND_1_NOANIM.fxobj VS [0] + PS [3]/[4]:
      //   vc[0] = {height_scale, ao_center_y, ao_str, ao_y_scale}, vc[1] = {ao_radius, ...}
      //   pc[0] = {uv_scale_x, uv_scale_y, diffuse_scale, spec_str}
      //   pc[1] = {amb_w, sun_w, spec_pow_scale, height_pow}
      //   s13 ShadowMaskSamp is log2-decoded deferred headlight radiance, not a sun shadow map.
      const auto vc3 = (vc.size() > 0) ? vc[0] : std::array<float, 4>{7.3f, 0.0f, 0.0f, 1.0f};
      const auto vc4 = (vc.size() > 1) ? vc[1] : std::array<float, 4>{5.0f, 0.0f, 0.0f, 0.0f};
      const float amb_w = (pc.size() > 1 && std::isfinite(pc[1][0])) ? pc[1][0] : 1.0f;
      const float sun_w = (pc.size() > 1 && std::isfinite(pc[1][1])) ? pc[1][1] : 1.0f;
      const float height_pow =
          (pc.size() > 1 && std::isfinite(pc[1][3]) && pc[1][3] > 1e-4f) ? std::clamp(pc[1][3], 0.05f, 4.0f) : 0.8f;
      const float height_scale = std::max(finite_or(vc3[0], 7.3f), 0.5f);
      const float ao_base = finite_or(vc3[1], 0.0f);
      const float ao_str = std::clamp(finite_or(vc3[2], 0.0f), 0.0f, 1.0f);
      const float ao_y_scale = std::max(finite_or(vc3[3], 1.0f), 0.1f);
      const float ao_radius = std::max(finite_or(vc4[0], 5.0f), 0.1f);
      mc.shader_flags_hi |= kWmfHiFh2TreeTrunkNoShadow;
      mc.c1 = {amb_w, sun_w, ao_base, ao_y_scale};
      mc.c3 = {1.0f, height_pow, 1.0f, 0.0f};
      mc.c4 = {0.0f, 0.0f, height_scale, ao_base};
      mc.c5 = {ao_str, ao_y_scale, ao_radius, ao_str};
    } else {
      const auto vc3 = (vc.size() > 0) ? vc[0] : std::array<float, 4>{0.0f, 0.0f, 7.3f, 0.0f};
      const auto vc4 = (vc.size() > 1) ? vc[1] : std::array<float, 4>{0.0f, 1.0f, 5.0f, 0.0f};
      const float amb_w = (pc.size() > 1 && std::isfinite(pc[1][0])) ? pc[1][0] : 1.0f;
      const float sun_w = (pc.size() > 2 && std::isfinite(pc[2][0])) ? pc[2][0] : 1.0f;
      const float ao_base = finite_or(vc3[3], 0.0f);
      const float ao_str = std::clamp(finite_or(vc4[0], 0.0f), 0.0f, 1.0f);
      const float ao_y_scale = std::max(finite_or(vc4[1], 1.0f), 0.1f);
      const float ao_radius = std::max(finite_or(vc4[2], 5.0f), 0.1f);
      mc.c1 = {amb_w, sun_w, ao_base, ao_y_scale};
      mc.c4 = vc3;
      mc.c5 = {ao_str, ao_y_scale, ao_radius, ao_str};
    }
    return;
  }
  if (is_anim) mc.shader_flags |= kWmfTreeLeafFlutter;
  if (!is_anim && vc.size() <= 4) {
    // Retail FH2 tree_diff_opac_dirlight_2_2sd_noanim.fxobj VS [0] + PS [4]/[5]:
    // packs all 6 canopy params into 2 vertex constants; s13 ShadowMaskSamp is log2-decoded
    // deferred headlight radiance (NOT CSM sun shadow).
    const float amb_w = (vc.size() > 0 && std::isfinite(vc[0][0])) ? vc[0][0] : 1.0f;
    const float sun_w = (vc.size() > 0 && std::isfinite(vc[0][1])) ? vc[0][1] : 1.0f;
    const float canopy_center_y = (vc.size() > 0) ? finite_or(vc[0][2], 0.0f) : 0.0f;
    const float ao_str = (vc.size() > 0) ? std::clamp(finite_or(vc[0][3], 0.0f), 0.0f, 1.0f) : 0.0f;
    const float ao_y_scale = (vc.size() > 1) ? std::max(finite_or(vc[1][0], 1.0f), 0.1f) : 1.0f;
    const float ao_radius = (vc.size() > 1) ? std::max(finite_or(vc[1][1], 5.0f), 0.1f) : 5.0f;
    mc.c1 = {amb_w, sun_w, canopy_center_y, ao_y_scale};
    mc.c4 = {1.0f, 0.0f, 0.0f, 0.0f};
    mc.c5 = {0.0f, 0.0f, ao_radius, ao_str};
  } else {
    const float amb_w = (vc.size() > 0 && std::isfinite(vc[0][0])) ? vc[0][0] : 1.0f;
    const float sun_w = (vc.size() > 1 && std::isfinite(vc[1][0])) ? vc[1][0] : 1.0f;
    const float canopy_center_y = (vc.size() > 2) ? finite_or(vc[2][0], 0.0f) : 0.0f;
    const auto vc7 = (vc.size() > 4) ? vc[4] : std::array<float, 4>{1.0f, 0.0f, 0.0f, 0.0f};
    const auto vc8 = (vc.size() > 5) ? vc[5] : std::array<float, 4>{0.0f, 0.0f, 0.0f, 0.0f};
    const float ao_y_scale = (vc.size() > 6) ? std::max(finite_or(vc[6][0], 1.0f), 0.1f) : 1.0f;
    const float ao_radius = (vc.size() > 6) ? std::max(finite_or(vc[6][1], 5.0f), 0.1f) : 5.0f;
    const float ao_str = std::clamp(finite_or(vc8[3], 0.0f), 0.0f, 1.0f);
    mc.c1 = {amb_w, sun_w, canopy_center_y, ao_y_scale};
    mc.c4 = vc7;
    mc.c5 = {vc8[0], vc8[1], ao_radius, ao_str};
  }
}

void resolve_water_and_anim(MeshMaterial& mm, const std::array<uint32_t, 8>& slot_records,
                            const std::array<uint32_t, 8>& file_slot_records,
                            const std::vector<std::array<float, 4>>& pc, std::span<const std::array<float, 4>> vc,
                            uint32_t albedo_tex_id) {
  auto& mc = mm.mat_consts;
  if (is_water_effect(mm.effect)) {
    mm.albedo = kNoTexture;
    mm.is_water = 1;
    mm.normal_map = file_slot_records[1];
    mc.cubemap_tex_record = file_slot_records[0] != kNoTexture ? file_slot_records[0] : slot_records[0];
    if (mc.cubemap_tex_record != kNoTexture) mc.shader_flags |= kWmfWaterCube;
    if (starts_with(mm.effect, "SEA_")) {
      resolve_sea_anim_water(mm, file_slot_records, pc, vc);
    } else if (starts_with(mm.effect, "OCEAN_")) {
      resolve_fm3_ocean_anim_water(mm, pc, vc);
    } else {
      mm.layer_b = file_slot_records[2];
      if (mm.layer_b != kNoTexture) mc.shader_flags |= kWmfWaterNormalB;
      mc.wave_vs = (vc.size() > 3) ? std::array<float, 2>{finite_or(vc[3][0], 0.05f), finite_or(vc[3][1], 1.0f)}
                                   : std::array<float, 2>{0.0f, 1.0f};
      if (pc.size() >= 5) {
        mc.c0 = pc[0], mc.c1 = pc[1], mc.c2 = pc[2], mc.c3 = pc[3], mc.c4 = pc[4];
        mc.shader_flags |= kWmfHasWaterConst;
      }
    }
  } else if (starts_with(mm.effect, "ADD_")) {
    mm.layers = Layers::kVertexBlend;
    mm.layer_b = file_slot_records[1];
    if (!pc.empty()) {
      mc.c0 = {finite_nz(pc[0][0], 1.0f), finite_nz(pc[0][1], 1.0f), 1.0f, 1.0f};
      mc.shader_flags |= kWmfAddScroll;
    }
  }
  if (has_token(mm.effect, "BUNTING")) {
    mm.anim_flag = kAnimFlagCloth;
    mc.shader_flags |= kWmfBuntingWave;
    mc.c4 = (vc.size() > 4) ? vc[4] : std::array<float, 4>{0.15f, 0.30f, 0.20f, 0.05f};
    mc.c5 = (vc.size() > 5) ? vc[5] : std::array<float, 4>{12.0f, 0.0f, 0.0f, 0.0f};
  } else if ((has_token(mm.effect, "ANIM_FLAG") || has_token(mm.effect, "FLAG")) && !has_token(mm.effect, "FLAGPOLE")) {
    mm.anim_flag = kAnimFlagCloth;
    mc.shader_flags |= kWmfAnimFlagWave;
    if (vc.size() > 3) mc.c3 = vc[3];
    if (vc.size() > 4) mc.c4 = vc[4];
    if (vc.size() > 5) mc.c5 = vc[5];
  } else if (starts_with(mm.effect, "TREE_") || starts_with(mm.effect, "DIFF_TREEBEND")) {
    resolve_tree_constants(mm, pc, vc);
  }
  if (starts_with(mm.effect, "TREE_") || starts_with(mm.effect, "DIFF_TREEBEND") || has_token(mm.effect, "FOLIAGE") ||
      has_token(mm.effect, "GRASS")) {
    mc.shader_flags |= kWmfFoliage;
  }
  if (has_token(mm.effect, "COUNTDOWN") || has_token(mm.effect, "FLIPBOOK")) {
    const bool is_flip = has_token(mm.effect, "FLIPBOOK");
    mm.anim_flag = is_flip ? kAnimFlipbookLed : kAnimCountdownLed;
    mm.blend = Blend::kOpaque;
    mm.layer_b = file_slot_records[1];
    const float raw =
        (pc.size() > 1 && std::isfinite(pc[1][0]) && pc[1][0] > 1.0f) ? pc[1][0] : (is_flip ? 20.0f : 24.0f);
    mm.tiling = {1.0f, 1.0f, std::clamp(raw, 4.0f, 128.0f), is_flip ? 2.0f : 1.0f};
  }
  if ((mm.albedo != kNoTexture && albedo_tex_id == kGrassTextureId) || has_token(mm.effect, "GRASS")) {
    mm.is_grass = 1;
    mc.shader_flags |= kWmfFoliage;
  }
}

void resolve_road_and_decal(ResolvedMaterialSlots& out, const std::array<uint32_t, 8>& file_slot_records,
                            const std::vector<std::array<float, 4>>& pc, const TrackMaterialSettings& track_settings,
                            bool road, bool decal, bool has_noise, bool has_modulate, bool has_mask) {
  MeshMaterial& mm = out.material;
  auto& mc = mm.mat_consts;
  if (road) {
    mm.is_road = kRoadSurface;
    if (has_token(mm.effect, "_BLEND_")) mc.shader_flags |= kWmfRoadBlend;
    const bool road_diff3 = has_token(mm.effect, "DIFF3");
    if (has_token(mm.effect, "DIFF2") || road_diff3) {
      if (file_slot_records[1] != kNoTexture) {
        mm.layers = Layers::kVertexBlend;
        mm.layer_b = file_slot_records[1];
        if (road_diff3 && file_slot_records[5] != kNoTexture) {
          mm.layer_c = file_slot_records[5];
          const auto c1 = get_const(pc, 1);
          mm.tiling_c = {finite_nz(c1[0], mm.tiling[2]), finite_nz(c1[1], mm.tiling[3])};
        }
      }
    }
    if (has_noise && file_slot_records[2] != kNoTexture) {
      mm.splat = file_slot_records[2];
      mm.is_road |= kRoadNoise;
      mc.shader_flags |= kWmfRoadNoise;
    }
    if (has_modulate && file_slot_records[6] != kNoTexture) {
      mm.spec_map = file_slot_records[6];
      mm.is_road |= kRoadModulate;
      out.splat_uv = 1;
      out.splat_tiling = {1.0f, 1.0f};
      mc.shader_flags |= kWmfRoadModulate;
    }
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
  }
  if (!decal) return;
  mm.layers = Layers::kVertexFade;
  out.decal_fade = true;
  if (has_noise) {
    mm.splat = file_slot_records[2];
    if (mm.splat != kNoTexture) mc.shader_flags |= kWmfDecalNoise;
    const auto c1 = get_const(pc, 1);
    mm.tiling = {1.0f, 1.0f, finite_nz(c1[2], 1.0f), finite_nz(c1[3], 1.0f)};
    if (pc.size() > 4 && std::isfinite(pc[4][0]) && std::isfinite(pc[4][1])) {
      mm.decal_noise_c4 = {pc[4][0], pc[4][1]};
      mc.c4 = {pc[4][0], pc[4][1], finite_or(pc[4][2], 0.0f), finite_or(pc[4][3], 0.0f)};
      mc.shader_flags |= kWmfHasRoadC4;
    }
  } else if (has_mask) {
    uint32_t mask_tex = file_slot_records[2] != kNoTexture ? file_slot_records[2] : file_slot_records[1];
    if (mask_tex != kNoTexture) {
      mm.splat = mask_tex;
      mm.material_flags |= kMatFlagDecalMask;
      mc.shader_flags |= (kWmfDecalMask | kWmfDecalNoise);
      const auto c0 = get_const(pc, 0);
      const auto c1 = get_const(pc, 1);
      mm.tiling = {finite_nz(c0[0], 1.0f), finite_nz(c0[1], 1.0f), finite_nz(c1[2], 1.0f), finite_nz(c1[3], 1.0f)};
      if (pc.size() > 4 && std::isfinite(pc[4][0]) && std::isfinite(pc[4][1])) {
        // Retail H_VBLND_DECAL_MASK_BIAS_LM uses c4.xy verbatim, including c4=(0,0) -> fade=0.5.
        mm.decal_noise_c4 = {pc[4][0], pc[4][1]};
        mc.c4 = {pc[4][0], pc[4][1], finite_or(pc[4][2], 0.0f), finite_or(pc[4][3], 0.0f)};
        mc.shader_flags |= kWmfHasRoadC4;
      } else {
        mm.decal_noise_c4 = {1.0f, -1.0f};
      }
    }
  } else {
    const float c4x = (pc.size() > 4 && std::isfinite(pc[4][0]) && pc[4][0] > 1e-4f) ? pc[4][0] : 1.0f;
    mm.decal_noise_c4 = {c4x, 0.0f};
  }
}

void resolve_lm_refl_interior(MeshMaterial& mm, const std::array<uint32_t, 8>& file_slot_records,
                              const std::vector<std::array<float, 4>>& pc, const TrackMaterialSettings& track_settings,
                              bool road, bool decal, bool has_norm, bool has_lm, bool has_emis, bool has_refl) {
  auto& mc = mm.mat_consts;
  if (has_lm) {
    mm.light_map = file_slot_records[7];
    if (pc.size() > 3) mm.emissive_force = std::clamp(pc[3][3], 0.0f, 1.0f);
    mm.lightmap_scale = track_settings.lightmap_scale;
    mm.lightmap_ao_floor = track_settings.lightmap_ao_floor;
    mm.material_flags |= kMatFlagHasLmParams;
    mc.shader_flags |= kWmfHasLmParams;
    if (!road && !decal && mm.layer_c == kNoTexture) {
      mm.decal_noise_c4 = {track_settings.lightmap_scale, track_settings.lightmap_ao_floor};
    }
  }
  if (has_refl && !mm.is_water && !starts_with(mm.effect, "H_INT_")) {
    const float raw_refl = (pc.size() > 2 && std::isfinite(pc[2][0]) && pc[2][0] > 0.01f) ? pc[2][0] : 1.0f;
    mm.refl_strength = std::clamp(raw_refl, 0.15f, 4.0f);
    mm.material_flags |= kMatFlagRefl;
    mc.shader_flags |= kWmfRefl;
    // Retail H_DIFF_*_REFL_* .fxobj binds s2 = Cube_MapSampler.
    if (file_slot_records[2] != kNoTexture) {
      mc.cubemap_tex_record = file_slot_records[2];
    }
    if (!road && !decal && mm.layer_c == kNoTexture) {
      mm.decal_noise_c4 = {track_settings.lightmap_scale, -mm.refl_strength};
    }
  }
  if (starts_with(mm.effect, "H_INT_")) {
    mm.material_flags |= kMatFlagInterior;
    mc.shader_flags |= kWmfInterior;
    const auto c0 = get_const(pc, 0);
    if (has_token(mm.effect, "_ROAD_")) {
      mm.tiling = {finite_nz(c0[0], 1.0f), finite_nz(c0[1], 1.0f), finite_nz(c0[2], 1.0f), finite_nz(c0[3], 1.0f)};
      if (has_token(mm.effect, "DIFF2") && file_slot_records[1] != kNoTexture) {
        mm.layers = Layers::kVertexBlend;
        mm.layer_b = file_slot_records[1];
      }
      mm.decal_noise_c4 = {1.0f, 0.0f};
    } else {
      mm.tiling = {finite_nz(c0[0], 1.0f), finite_nz(c0[1], 1.0f), 1.0f, 1.0f};
      const float diffuse = std::isfinite(c0[2]) ? std::max(c0[2], 0.0f) : 1.0f;
      const float reflect = std::isfinite(get_const(pc, 2)[0]) ? std::max(get_const(pc, 2)[0], 0.0f) : 0.0f;
      mm.decal_noise_c4 = {diffuse, has_lm ? reflect : 0.0f};
      if (has_norm) mm.normal_map = file_slot_records[1];
      if (has_lm && mm.light_map == kNoTexture && mm.ao_map != kNoTexture) mm.light_map = mm.ao_map;
    }
  }
  if (has_emis && has_refl) {
    // Retail H_DIFF_SPEC_REFL_EMISSIVE_AO_4[_LM].fxobj has no s3 EmissiveMapSampler;
    // window glow is driven strictly by SpecularMap.g (even when slot 3 carries a 2x2 dummy).
    mc.shader_flags_hi |= kWmfHiReflEmissive;
  } else if (has_emis && file_slot_records[3] != kNoTexture) {
    const uint32_t em = file_slot_records[3];
    if (mm.light_map == kNoTexture) {
      mm.light_map = em;
      mm.is_emissive_map = kEmissiveOnly;
    } else if (mm.layer_c == kNoTexture) {
      mm.layer_c = em;
      mm.is_emissive_map = kEmissiveDualLm;
    }
    if (pc.size() > 3) mm.emissive_force = std::clamp(pc[3][3], 0.0f, 1.0f);
  }
}

void populate_rmb_constants(MeshMaterial& mm, const std::vector<std::array<float, 4>>& pc, bool road, bool splat,
                            bool vblend, bool decal, bool has_mask) {
  if (mm.is_water) return;
  auto& mc = mm.mat_consts;
  const bool blnd_any = splat || starts_with(mm.effect, "H_BLND1");
  if ((mc.shader_flags & kWmfAnimFlagWave) != 0u && !pc.empty()) {
    mc.c0 = {finite_or(pc[0][0], 0.5f), finite_or(pc[0][1], 0.8f), finite_or(pc[0][2], 0.01f),
             finite_or(pc[0][3], 60.0f)};
  } else if ((mc.shader_flags & kWmfAddScroll) == 0u) {
    mc.c0 = mm.tiling;
  }
  const bool is_tree_fx = starts_with(mm.effect, "TREE_") || starts_with(mm.effect, "DIFF_TREEBEND");
  if (!is_tree_fx && pc.size() > 1) {
    const auto& p1 = pc[1];
    mc.c1 = {finite_nz(p1[0], 1.0f), finite_nz(p1[1], 1.0f), finite_nz(p1[2], 1.0f), finite_nz(p1[3], 1.0f)};
  }
  if (pc.size() > 2) {
    const auto& p2 = pc[2];
    mc.c2 = {finite_nz(p2[0], 1.0f), finite_nz(p2[1], 1.0f), finite_or(p2[2], 0.0f), finite_or(p2[3], 0.0f)};
  }
  if (pc.size() > 3) {
    const auto& p3 = pc[3];
    const float nstr = (std::isfinite(p3[2]) && p3[2] > 1e-4f) ? std::clamp(p3[2], 0.05f, 4.0f) : 1.0f;
    mc.c3 = {finite_or(p3[0], 1.0f), finite_or(p3[1], 0.0f), nstr, std::clamp(finite_or(p3[3], 0.0f), 0.0f, 1.0f)};
    if (std::isfinite(p3[2]) && p3[2] > 1e-4f) mc.shader_flags |= kWmfHasNormalStr;
  }
  if ((road || (vblend && !decal)) && pc.size() > 4) {
    const auto& p4 = pc[4];
    const bool valid_c4 = std::isfinite(p4[0]) && std::isfinite(p4[1]) && std::isfinite(p4[2]) && std::isfinite(p4[3]);
    if (valid_c4 && (std::fabs(p4[0]) > 1e-4f || std::fabs(p4[1]) > 1e-4f || std::fabs(p4[2]) > 1e-4f)) {
      mc.c4 = p4;
      mc.shader_flags |= kWmfHasRoadC4;
    }
  }
  if ((blnd_any || road || (vblend && !decal)) && pc.size() > 5 && !has_token(mm.effect, "_BLEND_")) {
    const auto& p5 = pc[5];
    if (std::isfinite(p5[0]) && std::isfinite(p5[1]) && std::isfinite(p5[2])) {
      mc.c5 = {std::max(p5[0], 0.0f), std::max(p5[1], 0.0f), std::max(p5[2], 0.0f), finite_or(p5[3], 0.0f)};
      mc.shader_flags |= kWmfHasC5Spec;
    }
  }
  if (starts_with(mm.effect, "H_BLND2B")) mc.shader_flags |= kWmfSplatGreen;
  if (splat && has_token(mm.effect, "_NM1")) mc.shader_flags |= kWmfNm1Only;
  if (vblend && !decal && has_token(mm.effect, "_OVLY") && has_mask) mc.shader_flags |= kWmfVblndOvly;
}

void resolve_normal_ao_spec(MeshMaterial& mm, const std::array<uint32_t, 8>& file_slot_records, bool road, bool splat,
                            bool blnd3, bool vblend, bool decal, bool prop_diff, bool has_norm, bool has_ao,
                            bool has_spec, bool has_modulate, bool has_mask, bool has_refl) {
  // Retail .fxobj audit: H_BLND*_NORM1/2 without _NM1/_MASK AND H_VBLND_NORM* (FH1) without _MASK have stripped normals.
  const bool stripped_blnd_norm = ((splat || starts_with(mm.effect, "H_BLND1")) && has_token(mm.effect, "_NORM") &&
                                   !has_token(mm.effect, "_NM1") && !has_mask) ||
                                  (starts_with(mm.effect, "H_VBLND_NORM") && !has_mask);
  const bool is_anim_flag_norm = starts_with(mm.effect, "ANIM_FLAG_") && !starts_with(mm.effect, "ANIM_FLAGPOLE");
  if (has_norm && !mm.is_water && !stripped_blnd_norm) {
    mm.normal_map = (prop_diff || is_anim_flag_norm) ? file_slot_records[1] : file_slot_records[3];
  }
  // ANIM_FLAG_DIFF_SPEC_NORM_3_LM (#1961): binds s1 FlagNormalASampler + s2 FlagNormalBSampler (no SpecularMap).
  if (is_anim_flag_norm && has_norm && file_slot_records[2] != kNoTexture) {
    mm.spec_map = file_slot_records[2];
    mm.material_flags |= kMatFlagSpecIsNormB;
    mm.mat_consts.shader_flags |= kWmfSpecIsNormB;
  }
  if (has_ao) {
    if (road && has_token(mm.effect, "DIFF3") && has_modulate) {
      mm.ao_map = file_slot_records[4];
    } else if (blnd3 || (road && has_token(mm.effect, "DIFF3"))) {
      mm.ao_map = file_slot_records[6];
    } else {
      mm.ao_map = file_slot_records[5];
    }
  }
  const bool slot4_is_ao = (road && has_token(mm.effect, "DIFF3") && has_modulate);
  if (has_spec && !is_anim_flag_norm && mm.spec_map == kNoTexture && !mm.is_water) {
    uint32_t sp = slot4_is_ao ? kNoTexture : file_slot_records[4];
    if (sp == kNoTexture && starts_with(mm.effect, "H_BLND1") && !has_norm && !has_refl) {
      const uint32_t cand = file_slot_records[1];
      if (cand != kNoTexture && cand != mm.ao_map && cand != mm.normal_map) sp = cand;
    }
    mm.spec_map = sp;
  } else if ((has_token(mm.effect, "_NORM2") || has_token(mm.effect, "_NM2") ||
              (has_norm && (splat || (vblend && !decal)))) &&
             !has_spec && !is_anim_flag_norm && !slot4_is_ao && mm.spec_map == kNoTexture && !mm.is_water &&
             !stripped_blnd_norm && mm.layer_b != kNoTexture) {
    const uint32_t nb = file_slot_records[4];
    if (nb != kNoTexture && nb != mm.ao_map && nb != mm.normal_map) {
      mm.spec_map = nb;
      mm.material_flags |= kMatFlagSpecIsNormB;
      mm.mat_consts.shader_flags |= kWmfSpecIsNormB;
    }
  }
}

}  // namespace

ResolvedMaterialSlots resolve_effect_material(const std::string& effect, const std::array<uint32_t, 8>& slot_records,
                                              const std::array<uint32_t, 8>& file_slot_records,
                                              const std::vector<std::array<float, 4>>& pixel_constants,
                                              const TrackMaterialSettings& track_settings, uint32_t albedo_tex_id,
                                              std::span<const std::array<float, 4>> vertex_constants) {
  ResolvedMaterialSlots out;
  MeshMaterial& mm = out.material;
  mm.effect = effect;
  mm.blend = effect_blend(effect);
  mm.albedo = slot_records[0];

  resolve_water_and_anim(mm, slot_records, file_slot_records, pixel_constants, vertex_constants, albedo_tex_id);

  const bool vblend = starts_with(mm.effect, "H_VBLND");
  const bool vblend_opac = vblend && has_token(mm.effect, "_OPAC");
  const bool decal = starts_with(mm.effect, "H_VBLND_DECAL") || vblend_opac;
  const bool blnd3 = starts_with(mm.effect, "H_BLND3");
  const bool splat = starts_with(mm.effect, "H_BLND2") || blnd3;
  const bool road = starts_with(mm.effect, "H_ROAD");
  const bool prop_diff = starts_with(mm.effect, "H_DIFF");
  const bool has_norm = has_token(mm.effect, "_NORM") || has_token(mm.effect, "_NM1") || has_token(mm.effect, "_NM2");
  const bool has_ao = has_token(mm.effect, "_AO");
  const bool has_lm = mm.effect.ends_with("_LM");
  const bool has_emis = has_token(mm.effect, "EMIS");
  const bool has_spec = has_token(mm.effect, "_SPEC");
  const bool has_noise = has_token(mm.effect, "_NOISE");
  const bool has_modulate = has_token(mm.effect, "_MODULATE");
  const bool has_mask = has_token(mm.effect, "_MASK");
  const bool has_refl = has_token(mm.effect, "_REFL");

  out.vblend_opac = vblend_opac;
  if (vblend_opac) mm.mat_consts.shader_flags |= kWmfVblndOpac;
  const auto c4_raw = get_const(pixel_constants, 4);
  if (vblend && !starts_with(mm.effect, "H_VBLND3") && !has_mask && !has_noise && !vblend_opac &&
      pixel_constants.size() > 4 && std::isfinite(c4_raw[0]) && c4_raw[0] > 1e-4f) {
    out.weight_gain = c4_raw[0];
  } else if (vblend_opac && !has_mask) {
    out.weight_gain = (pixel_constants.size() > 4 && std::isfinite(c4_raw[0])) ? c4_raw[0] : 1.0f;
  }
  if ((vblend && !decal) || splat || starts_with(mm.effect, "H_BLND1") || (road && !pixel_constants.empty())) {
    auto c0 = get_const(pixel_constants, 0);
    for (float& v : c0) v = finite_nz(v, 1.0f);
    mm.tiling = c0;
  }

  resolve_road_and_decal(out, file_slot_records, pixel_constants, track_settings, road, decal, has_noise, has_modulate,
                         has_mask);

  if (vblend && !decal && has_token(mm.effect, "_OVLY")) {
    mm.is_road = kRoadSurface;
    mm.layers = Layers::kVertexBlend;
    mm.layer_b = file_slot_records[1] != kNoTexture ? file_slot_records[1] : slot_records[1];
    if (file_slot_records[5] != kNoTexture) {
      mm.layer_c = file_slot_records[5];
      const auto c1 = get_const(pixel_constants, 1);
      mm.tiling_c = {finite_nz(c1[0], mm.tiling[2]), finite_nz(c1[1], mm.tiling[3])};
    }
    if (file_slot_records[2] != kNoTexture) {
      mm.splat = file_slot_records[2];
      mm.is_road |= kRoadNoise;
      mm.mat_consts.shader_flags |= kWmfRoadNoise;
    }
    if (file_slot_records[6] != kNoTexture) {
      mm.spec_map = file_slot_records[6];
      mm.is_road |= kRoadModulate;
      out.splat_uv = 1;
      out.splat_tiling = {1.0f, 1.0f};
      mm.mat_consts.shader_flags |= kWmfRoadModulate;
    }
    mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
  } else if (vblend && !decal) {
    mm.layers = Layers::kVertexBlend;
    mm.layer_b = slot_records[1];
    // Retail .fxobj: H_VBLND_NORM*_MASK_* (non-_OVLY) also bind s2 Noise_Sampler and s6 Modulate_Sampler.
    if (has_mask) {
      if (file_slot_records[2] != kNoTexture) {
        mm.splat = file_slot_records[2];
        mm.is_road |= kRoadNoise;
        mm.mat_consts.shader_flags |= kWmfRoadNoise;
      }
      if (file_slot_records[6] != kNoTexture && !has_token(mm.effect, "_NORM_MASK")) {
        mm.spec_map = file_slot_records[6];
        mm.is_road |= kRoadModulate;
        out.splat_uv = 1;
        out.splat_tiling = {1.0f, 1.0f};
        mm.mat_consts.shader_flags |= kWmfRoadModulate;
      }
    }
  } else if (splat) {
    mm.layers = Layers::kSplat;
    mm.layer_b = slot_records[1];
    mm.splat = slot_records[2];
    out.splat_uv = 1;
    out.splat_tiling = {get_const(pixel_constants, 1)[2], get_const(pixel_constants, 1)[3]};
    if (blnd3) {
      mm.layer_c = file_slot_records[5];
      mm.tiling_c = {get_const(pixel_constants, 1)[0], get_const(pixel_constants, 1)[1]};
    }
  }

  resolve_lm_refl_interior(mm, file_slot_records, pixel_constants, track_settings, road, decal, has_norm, has_lm,
                           has_emis, has_refl);
  resolve_normal_ao_spec(mm, file_slot_records, road, splat, blnd3, vblend, decal, prop_diff, has_norm, has_ao,
                         has_spec, has_modulate, has_mask, has_refl);
  populate_rmb_constants(mm, pixel_constants, road, splat, vblend, decal, has_mask);
  if (has_emis && !pixel_constants.empty() && std::isfinite(pixel_constants[0][2]) && pixel_constants[0][2] > 0.0f) {
    // Preserve retail c360_0.z emissive gain (mm.tiling[2] defaults to 1.0 when not road/vblend).
    mm.mat_consts.c0[2] = pixel_constants[0][2];
  }
  return out;
}

}  // namespace world
