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

// Parses retail FM3 TrackSettings.xml <ToneMappingLevels>, <TrackLumLimits>, and <ToneMapeDelay>.
bool parse_fm3_tonemap_xml(std::string_view clean_xml, CircuitTrackLighting& out);

inline std::array<float, 2> apply_uv_atlas_rect(const std::array<float, 2>& uv, const std::array<float, 4>& rect) {
  return {uv[0] * rect[0] + rect[2], uv[1] * rect[1] + rect[3]};
}

inline size_t find_slot_index_for_token(const std::array<uint32_t, 8>& slot_tokens, uint32_t tok, size_t fallback) {
  if (tok == kNoTexture) return fallback;
  for (size_t sl = 0u; sl < 8u; ++sl) {
    if (slot_tokens[sl] == tok) return sl;
  }
  return fallback;
}

// Computes exact secondary-slot UV remap from atlased v_uv2 (Light_Map) for FM3 multi-slot road/shoulder shaders:
//   - SHLDR_4CLR_BLND_MASK_2: remaps s2 Blend_Value into c5[2..3] (scale) and c3[2..3] (offset).
//   - RDEDG_BLND_DIFF_SPEC_LOW_3: remaps s2 Blend_Value into c4[0..1] (scale) and c4[2..3] (offset).
//   - UI_/RDEDG_BLND_DIFF_SPEC_BUMP_4: remaps s1 Skids into c4[0..1] (scale) and c4[2..3] (offset).
inline void apply_fm3_shldr_blend_uv_remap(const std::array<uint32_t, 8>& slot_tokens,
                                           const std::array<std::array<float, 4>, 8>& slot_atlas_uv,
                                           const MeshMaterial& mm, size_t lm_sl, WorldVisualBatch& batch) {
  auto compute_remap = [&](size_t target_sl, float sx_in, float sy_in, float& kx, float& ky, float& ox, float& oy) {
    const auto& lm_r = slot_atlas_uv[lm_sl];
    const auto& tv_r = slot_atlas_uv[target_sl];
    const float lsx = (lm_r[0] > 1e-5f || lm_r[0] < -1e-5f) ? lm_r[0] : 1.0f;
    const float lsy = (lm_r[1] > 1e-5f || lm_r[1] < -1e-5f) ? lm_r[1] : 1.0f;
    kx = (tv_r[0] * sx_in) / lsx;
    ky = (tv_r[1] * sy_in) / lsy;
    ox = tv_r[2] - lm_r[2] * kx;
    oy = tv_r[3] - lm_r[3] * ky;
  };
  if ((batch.mat_consts.shader_flags & kWmfFm3Shldr4ClrMask) != 0u && mm.splat != kNoTexture) {
    const size_t bv_sl = find_slot_index_for_token(slot_tokens, mm.splat, 2u);
    float kx = 1.0f, ky = 1.0f, ox = 0.0f, oy = 0.0f;
    compute_remap(bv_sl, batch.mat_consts.c5[2], batch.mat_consts.c5[3], kx, ky, ox, oy);
    batch.mat_consts.c5[2] = kx;
    batch.mat_consts.c5[3] = ky;
    batch.mat_consts.c3[2] = ox;
    batch.mat_consts.c3[3] = oy;
  } else if ((batch.mat_consts.shader_flags_hi & kWmfHiFm3RdedgLow3) != 0u && mm.splat != kNoTexture) {
    const size_t bv_sl = find_slot_index_for_token(slot_tokens, mm.splat, 2u);
    compute_remap(bv_sl, 1.0f, 1.0f, batch.mat_consts.c4[0], batch.mat_consts.c4[1], batch.mat_consts.c4[2],
                  batch.mat_consts.c4[3]);
  } else if ((batch.mat_consts.shader_flags_hi & kWmfHiFm3RdedgBump4) != 0u && mm.spec_map != kNoTexture) {
    const size_t sk_sl = find_slot_index_for_token(slot_tokens, mm.spec_map, 1u);
    compute_remap(sk_sl, 1.0f, 1.0f, batch.mat_consts.c4[0], batch.mat_consts.c4[1], batch.mat_consts.c4[2],
                  batch.mat_consts.c4[3]);
  } else if ((batch.mat_consts.shader_flags & kWmfFm3RoadDiffSpec3) != 0u &&
             (batch.mat_consts.shader_flags_hi & kWmfHiFm4Circuit) != 0u && mm.spec_map != kNoTexture) {
    const size_t sk_sl = find_slot_index_for_token(slot_tokens, mm.spec_map, 2u);
    compute_remap(sk_sl, 1.0f, 1.0f, batch.mat_consts.c4[0], batch.mat_consts.c4[1], batch.mat_consts.c4[2],
                  batch.mat_consts.c4[3]);
  } else if ((((batch.mat_consts.shader_flags_hi & kWmfHiFm4ShldrDeposit5) != 0u) ||
              (((batch.mat_consts.shader_flags_hi & (kWmfHiFm4Circuit | kWmfHiSumoLayerBUv1)) ==
                (kWmfHiFm4Circuit | kWmfHiSumoLayerBUv1)) &&
               (((batch.mat_consts.shader_flags_hi & kWmfHiFm4TerrVclrMul) != 0u) ||
                ((batch.mat_consts.shader_flags & kWmfFm3TerrVclr) != 0u)))) &&
             mm.splat != kNoTexture) {
    const size_t sp_sl = find_slot_index_for_token(slot_tokens, mm.splat, 2u);
    compute_remap(sp_sl, 1.0f, 1.0f, batch.mat_consts.c4[0], batch.mat_consts.c4[1], batch.mat_consts.c4[2],
                  batch.mat_consts.c4[3]);
  }
}

inline int resolve_fm3_world_road_uv1_slot(const WorldMaterialConstants& mc, int last_tc) {
  const bool use_tc0 =
      ((mc.shader_flags & kWmfFm3Shldr4ClrMask) != 0u) || ((mc.shader_flags_hi & kWmfHiFm3RdedgLow3) != 0u) ||
      (((mc.shader_flags & kWmfFm3RoadDiffSpec3) != 0u) && ((mc.shader_flags_hi & kWmfHiFm4Circuit) != 0u)) ||
      (((mc.shader_flags_hi & kWmfHiFm3RoadOvly2) != 0u) && mc.c1[2] > 0.5f);
  return use_tc0 ? 0 : last_tc;
}

inline int resolve_fm3_world_road_uv1_atlas_slot(const WorldMaterialConstants& mc, int uv1_sl) {
  return (((mc.shader_flags & kWmfFm3RoadDiffSpec3) != 0u) && ((mc.shader_flags_hi & kWmfHiFm4Circuit) != 0u)) ? -1
                                                                                                               : uv1_sl;
}

inline int resolve_fm3_uv1_atlas_slot(uint32_t shader_flags_hi, int uv1_sl) {
  constexpr uint32_t kNoAtlasMask =
      kWmfHiSumoLayerBUv1 | kWmfHiSumoLayerCUv1 | kWmfHiSumoModUv1 | kWmfHiFm3RdedgBump4 | kWmfHiFm4ShldrDeposit5;
  return ((shader_flags_hi & kNoAtlasMask) != 0u) ? -1 : uv1_sl;
}

inline void resolve_fm3_cubemap_vpath(const shift::vfs::VirtualFileSystem& vfs, WorldManifest& manifest) {
  auto low = [](std::string_view s) {
    std::string out(s);
    for (char& c : out) {
      if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    }
    return out;
  };
  if (!manifest.world_name.empty() && !manifest.ribbon_name.empty()) {
    const std::string rib =
        "media/tracks/" + low(manifest.world_name) + "/" + low(manifest.ribbon_name) + "/staticcarcubemap.xpr";
    if (vfs.exists(rib)) {
      manifest.cubemap_vpath = rib;
      return;
    }
  }
  const std::string base_cm =
      !manifest.cubemap_vpath.empty()
          ? low(manifest.cubemap_vpath)
          : (!manifest.world_name.empty() ? ("media/tracks/" + low(manifest.world_name) + "/staticcarcubemap.xpr")
                                          : std::string());
  if (!base_cm.empty() && vfs.exists(base_cm)) {
    manifest.cubemap_vpath = base_cm;
  } else if (vfs.exists("media/tracks/staticcarcubemap.xpr")) {
    manifest.cubemap_vpath = "media/tracks/staticcarcubemap.xpr";
  }
}

// Retail FM3 terr_blnd_spec_norm_5 / terr_blnduv2_spec_3 and FH2 H_VBLND3_112/122_*_SUMO sample
// secondary detail / Blend_Value from TEXCOORD1 while keeping Light_Map / AO on TEXCOORD2.
inline int resolve_fm3_uv1_slot(std::string_view norm_eff, uint32_t shader_flags, int lightmap_slot, int tc1, int tc2,
                                int last_tc, uint32_t shader_flags_hi = 0u) {
  const bool sumo_detail_uv1 =
      (shader_flags_hi & (kWmfHiSumoLayerBUv1 | kWmfHiSumoLayerCUv1 | kWmfHiSumoModUv1 | kWmfHiFm3RdlineBlnd |
                          kWmfHiFm3RdedgBump4 | kWmfHiFm3RdedgOvly3 | kWmfHiFm4ShldrDeposit5)) != 0u;
  if (sumo_detail_uv1 && tc1 >= 0) return 1;
  if ((shader_flags & kWmfFm3BarrOvrly) != 0u && tc1 >= 0) return 1;
  const bool terr_uv1_splat =
      ((shader_flags & (kWmfFm3TerrBlend | kWmfSplatGreen)) == (kWmfFm3TerrBlend | kWmfSplatGreen)) ||
      (norm_eff.find("BLNDUV2") != std::string_view::npos);
  if (terr_uv1_splat && tc1 >= 0 && tc2 >= 0) return 1;
  return (lightmap_slot >= 0) ? lightmap_slot : ((tc1 >= 0) ? 1 : last_tc);
}

}  // namespace world
