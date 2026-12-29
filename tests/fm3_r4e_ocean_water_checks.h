#pragma once
// Wave P1-C Slice FM3-R4E: 100%-RE FM3 OCEAN_ANIM_NORM_REFL_5 water shader parity checks & FH1/FH2 negative controls.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "fh1data/rmb.h"
#include "fm3_material_resolve.h"
#include "shift/vfs/vfs.h"
#include "world/world.h"
#include "world/world_backend.h"

namespace fm3_test {

inline bool r4e_near(float a, float b, float eps = 1e-4f) {
  return std::fabs(a - b) <= eps;
}

inline std::string r4e_read_file(const char* rel_path) {
  std::ifstream in(std::string(SHIFT_SOURCE_DIR) + "/" + rel_path, std::ios::binary);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

template <typename CheckFn>
inline void verify_fm3_r4e_ocean_water_contracts(CheckFn&& check) {
  // 1. Water classification, blend mode, and 28-byte VS vdecl layout (POSITION0@0, TC0@12, COLOR0@16, TANGENT0@20).
  check(world::is_water_effect("OCEAN_ANIM_NORM_REFL_5") &&
            world::effect_blend("OCEAN_ANIM_NORM_REFL_5") == world::Blend::kAlpha,
        "FM3-R4E: OCEAN_ANIM_NORM_REFL_5 classifies as water + Blend::kAlpha (routes to water pass)");
  const fh1::RmbVertexLayout vl = fh1::rmb_vertex_layout("OCEAN_ANIM_NORM_REFL_5", 28u);
  check(vl.known && vl.normal == -1 && vl.texcoord[0] == 12 && vl.colour == 16 && vl.tangent == 20,
        "FM3-R4E: OCEAN_ANIM_NORM_REFL_5 stride-28 layout matches retail VS vdecl");

  // 2. Material slot + constant packing (s0=CubeMap, s1=NormalMapA, pc[0..2]=c0..c2, vc[4..5]=vc360_7/8 -> c3..c4).
  const std::array<uint32_t, 8> slots{
      100u, 101u, 102u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, 107u};
  const std::vector<std::array<float, 4>> pc{
      {0.10f, 0.32f, 0.42f, 1.0f},
      {0.01f, 0.09f, 0.16f, 1.0f},
      {0.75f, 0.50f, 64.0f, 1.15f},
  };
  const std::vector<std::array<float, 4>> vc{
      {1.0f, 2.0f, 0.1f, 0.5f},    // vc360_3
      {1.0f, 2.0f, 0.1f, 0.5f},    // vc360_4
      {1.0f, 2.0f, 0.1f, 0.5f},    // vc360_5
      {1.0f, 2.0f, 0.1f, 0.5f},    // vc360_6
      {0.45f, 1.5f, -0.8f, 6.0f},  // vc360_7 -> c3
      {0.0f, -1.2f, 0.9f, 4.0f},   // vc360_8 -> c4
  };
  auto res = world::resolve_effect_material("OCEAN_ANIM_NORM_REFL_5", slots, slots, pc, {}, 100u, vc);
  world::MeshMaterial& mm = res.material;
  world::WorldVisualBatch batch{};
  world::refine_fm3_material_and_batch("OCEAN_ANIM_NORM_REFL_5", "ocean", slots, pc, {}, false, mm, batch);
  check(mm.is_water == 1u && mm.albedo == world::kNoTexture && mm.normal_map == 101u &&
            mm.layer_b == world::kNoTexture && mm.light_map == world::kNoTexture &&
            mm.mat_consts.cubemap_tex_record == 100u,
        "FM3-R4E: OCEAN_ANIM_NORM_REFL_5 binds s0=CubeMap, s1=NormalMapA, clears albedo/layer_b/light_map");
  check((mm.mat_consts.shader_flags & (world::kWmfWaterCube | world::kWmfHasWaterConst)) ==
                (world::kWmfWaterCube | world::kWmfHasWaterConst) &&
            (mm.mat_consts.shader_flags & world::kWmfWaterNormalB) == 0u &&
            (mm.mat_consts.shader_flags_hi & world::kWmfHiFm3OceanAnim) != 0u &&
            (mm.mat_consts.shader_flags_hi & world::kWmfHiSeaAnim) == 0u,
        "FM3-R4E: OCEAN_ANIM_NORM_REFL_5 sets kWmfWaterCube|kWmfHasWaterConst|kWmfHiFm3OceanAnim only");
  check(r4e_near(mm.mat_consts.c0[1], 0.32f) && r4e_near(mm.mat_consts.c1[2], 0.16f) &&
            r4e_near(mm.mat_consts.c2[2], 64.0f) && r4e_near(mm.mat_consts.c3[3], 6.0f) &&
            r4e_near(mm.mat_consts.c4[3], 4.0f),
        "FM3-R4E: OCEAN_ANIM_NORM_REFL_5 packs pc[0..2]->c0..c2 and vc360_7/8->c3..c4");

  // 3. FH1 & FH2 negative controls: LAKE_* and SEA_ANIM_* must remain untouched (zero kWmfHiFm3OceanAnim).
  const auto res_fh1 = world::resolve_effect_material(
      "LAKE_ANIM_NORM_OPAC_REFL_3", slots, slots,
      {{1, 1, 0.85f, 1}, {0, 0, 0, 1}, {0, 0, 0, 1}, {65, 0, 50, 0}, {0, 30, 0, 0.1f}}, {}, 100u, vc);
  const auto res_fh2 = world::resolve_effect_material("SEA_ANIM_NORM_GRAD_REFL_3", slots, slots, pc, {}, 100u, vc);
  check(res_fh1.material.is_water == 1u && res_fh1.material.layer_b == 102u &&
            (res_fh1.material.mat_consts.shader_flags & world::kWmfWaterNormalB) != 0u &&
            (res_fh1.material.mat_consts.shader_flags_hi & world::kWmfHiFm3OceanAnim) == 0u,
        "FM3-R4E NC (FH1): LAKE_ANIM_NORM_OPAC_REFL_3 preserves layer_b normal & never sets kWmfHiFm3OceanAnim");
  check(res_fh2.material.is_water == 1u && res_fh2.material.splat == 102u &&
            (res_fh2.material.mat_consts.shader_flags_hi & (world::kWmfHiSeaAnim | world::kWmfHiSeaAnimFoam)) ==
                (world::kWmfHiSeaAnim | world::kWmfHiSeaAnimFoam) &&
            (res_fh2.material.mat_consts.shader_flags_hi & world::kWmfHiFm3OceanAnim) == 0u,
        "FM3-R4E NC (FH2): SEA_ANIM_NORM_GRAD_REFL_3 preserves splat noise & never sets kWmfHiFm3OceanAnim");

  // 4. Shader contract: world_water_family.glsl implements retail OCEAN_ANIM_NORM_REFL_5 with safe_spec_pow_hp.
  const std::string wf = r4e_read_file("apps/carview/shaders/world_families/world_water_family.glsl");
  check(wf.find("kWmfHiFm3OceanAnim") != std::string::npos &&
            wf.find("vec2 n_avg = (n1 + n2) - vec2(1.0);") != std::string::npos &&
            wf.find("mix(wc1, wc0.rgb, oc_fres)") != std::string::npos &&
            wf.find("w_col = oc_body * v2_lm + oc_refl + oc_spec;") != std::string::npos &&
            wf.find("if (is_fm3_ocean)") != std::string::npos && wf.find("wa = 1.0;") != std::string::npos,
        "FM3-R4E: world_water_family.glsl implements retail OCEAN_ANIM_NORM_REFL_5 PS equations");

  // 5. Mounted retail AmalfiGP verification: verify live OCEAN_ANIM_NORM_REFL_5 batches resolve cleanly.
  const std::filesystem::path fm3_disc("C:/Users/neri/code/cobalt-shift/.local/game/disc");
  if (std::filesystem::exists(fm3_disc / "Media/Tracks/AmalfiGP/bin.zip")) {
    shift::vfs::VirtualFileSystem vfs;
    std::string err;
    if (auto dm = shift::vfs::DirectoryMount::open(fm3_disc, &err)) {
      vfs.mount(std::move(dm), shift::vfs::MountLayer::kBaseDisc);
      world::OpenWorldBackend wb;
      const world::WorldManifest man = world::make_fm3_circuit_manifest("AmalfiGP", "Ribbon_01");
      if (wb.open_from_vfs(vfs, man, 0.0, 0.0, 4000.0, &err)) {
        const auto batches = wb.visual_batches();
        uint32_t ocean_n = 0u, ocean_cube = 0u, ocean_norm = 0u;
        for (const auto& b : batches) {
          if (b.effect_name.find("OCEAN_ANIM_NORM_REFL_5") == std::string::npos &&
              b.effect_name.find("ocean_anim_norm_refl_5") == std::string::npos) {
            continue;
          }
          if (ocean_n == 0u) {
            const auto& mc = b.mat_consts;
            std::printf(
                "[FM3-R4E AmalfiGP] c0=(%.3f,%.3f,%.3f,%.3f) c1=(%.3f,%.3f,%.3f,%.3f) "
                "c2=(%.3f,%.3f,%.3f,%.3f) c3=(%.3f,%.3f,%.3f,%.3f) c4=(%.3f,%.3f,%.3f,%.3f) "
                "cube=0x%08x norm=0x%08x flags=0x%x hi=0x%x\n",
                mc.c0[0], mc.c0[1], mc.c0[2], mc.c0[3], mc.c1[0], mc.c1[1], mc.c1[2], mc.c1[3], mc.c2[0], mc.c2[1],
                mc.c2[2], mc.c2[3], mc.c3[0], mc.c3[1], mc.c3[2], mc.c3[3], mc.c4[0], mc.c4[1], mc.c4[2], mc.c4[3],
                b.cubemap_tex_id, b.normal_map_tex_id, mc.shader_flags, mc.shader_flags_hi);
          }
          ++ocean_n;
          if ((b.material_flags & world::kMatWater) != 0u &&
              (b.mat_consts.shader_flags_hi & world::kWmfHiFm3OceanAnim) != 0u && b.cubemap_tex_id != 0u) {
            ++ocean_cube;
          }
          if (b.normal_map_tex_id != 0u || !b.normal_map_tex_hint.empty()) ++ocean_norm;
        }
        check(ocean_n > 0u && ocean_cube == ocean_n && ocean_norm == ocean_n,
              "FM3-R4E Mounted AmalfiGP: 100% of retail OCEAN_ANIM_NORM_REFL_5 batches bind kMatWater + cubemap + "
              "normal");
      }
    }
  }
}

template <typename CheckFn>
inline void verify_fm3_r4c_road_terr_contracts(CheckFn&& check) {
  {
    const std::array<uint32_t, 8> s2{
        20u, 21u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, 27u};
    const std::array<uint32_t, 8> s3{
        30u, 31u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, 37u};
    world::MeshMaterial m2{}, m3{};
    m2.albedo = 20u, m3.albedo = 30u;
    world::WorldVisualBatch b2{}, b3{};
    world::refine_fm3_material_and_batch("ROAD_DIFF_SPEC_OVLY_BLUR_DETAILSCALE_2", "road", s2,
                                         {{0.25f, 2.0f, 3.0f, 0.0f}}, {}, false, m2, b2);
    world::refine_fm3_material_and_batch("SHLDR_DIFF_SPEC_OVLY_VENDOR_2", "shldr", s3, {{1.5f, 2.5f, 0.2f, 0.0f}}, {},
                                         false, m3, b3);
    check(m2.anim_flag == 7u && m2.spec_map == 21u && (m2.is_road & world::kRoadModulate) != 0u &&
              r4e_near(m2.tiling[0], 0.25f / 1.25f) && r4e_near(m2.mat_consts.c1[0], 2.0f) &&
              r4e_near(m2.mat_consts.c1[1], 3.0f) && m3.anim_flag == 7u && m3.albedo == 31u && m3.spec_map == 30u &&
              r4e_near(m3.tiling[0], 0.2f / 1.25f) && r4e_near(m3.mat_consts.c1[0], 1.5f) &&
              r4e_near(m3.mat_consts.c1[1], 2.5f) && m3.mat_consts.c1[2] > 0.5f,
          "FM3-R4B RC3: ROAD_DIFF_SPEC_OVLY_BLUR_DETAILSCALE_2 & SHLDR_DIFF_SPEC_OVLY_VENDOR_2 world-XZ + overlay");
  }
  {
    const std::array<uint32_t, 8> slots{40u, 41u, 42u, 43u, 44u, world::kNoTexture, world::kNoTexture, 47u};
    world::MeshMaterial mm{}, tm{};
    mm.albedo = 40u, tm.albedo = 50u;
    tm.mat_consts.shader_flags = world::kWmfTreeTrunkBend | world::kWmfTreeLeafFlutter;
    world::WorldVisualBatch batch{};
    world::refine_fm3_material_and_batch("TERR_BLND_SPEC_NORM_5", "terr", slots,
                                         {{1.0f, 1.0f, 1.0f, 1.0f}, {8.0f, 12.0f, 6.0f, 1.0f}}, {}, false, mm, batch);
    world::refine_fm3_material_and_batch("TREE_DIFF_OPAC_VCLR_2_2SD", "palm", slots, {}, {}, false, tm, batch);
    const auto vl28 = fh1::rmb_vertex_layout("TREE_DIFF_OPAC_VCLR_2_2SD", 28u);
    const auto vl24 = fh1::rmb_vertex_layout("TREE_DIFF_OPAC_VCLR_2_2SD_NOFADE", 24u);
    check((mm.mat_consts.shader_flags_hi & world::kWmfHiSumoLayerBUv1) == 0u &&
              (mm.mat_consts.shader_flags & (world::kWmfFm3TerrBlend | world::kWmfSplatGreen)) ==
                  (world::kWmfFm3TerrBlend | world::kWmfSplatGreen) &&
              tm.anim_flag == 8u && tm.blend == world::Blend::kCoverage &&
              (tm.mat_consts.shader_flags & (world::kWmfTreeTrunkBend | world::kWmfTreeLeafFlutter)) == 0u &&
              vl28.colour == 12 && vl28.texcoord[0] == 16 && vl28.texcoord[2] == 20 && vl28.normal == 24 &&
              vl24.colour == 12 && vl24.texcoord[0] == 16 && vl24.texcoord[2] == 20 && vl24.normal == -1,
          "FM3-R4C: TERR_BLND_SPEC_NORM_5 & TREE_DIFF_OPAC_VCLR_2_2SD* layout, anim_flag=8, wind-clear");
  }
  const std::string tr_glsl = r4e_read_file("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
  const std::string wb_src = r4e_read_file("libs/world/src/world_backend.cpp");
  const std::string wrs_src = r4e_read_file("apps/carview/titles/shared/world_backend_render_source.cpp");
  check(tr_glsl.find("kWmfHiFm3RoadOvly2") != std::string::npos &&
            tr_glsl.find("kWmfHiFm3RdedgOvly3") != std::string::npos &&
            tr_glsl.find("is_road_pix ? min(fm3_lm_lit, fm3_sh_irrad) : fm3_lm_lit") != std::string::npos &&
            wb_src.find("(!fm4 && try_bundle(sl, pt.base_index, 0u))") != std::string::npos &&
            wrs_src.find("if (b.anim_flag == 6u || b.anim_flag == 8u)") != std::string::npos,
        "FM3-R4C: shader & bridge enforce STX atlas-first, anim_flag=8, and road-scoped shadow");
}

}  // namespace fm3_test
