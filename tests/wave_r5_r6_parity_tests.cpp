// Round 5 + Round 6 FM3 & FH2 structural parity tests + mandatory negative controls:
//   - FM3 SHLDR_4CLR_BLND_MASK_2 sRGB space + Blend_Value (s2) + c0/c4 + UV atlas remap
//   - FM3 UI_ROAD_BLND_DIFF_SPEC_3 / ROAD_BLND_DIFF_SPEC_3 sRGB space + BumpBlend (s2) + Android aerial cutoff fix
//   - FM3 DIFF_*_REFL* s2 albedo + BARR_*_OVRLY* s0*s1 + per-ribbon staticcarcubemap.xpr lookup
//   - FM3 shaders_v11::body/p0 metallic clearcoat & window/p0 rear glass (strictly gated behind fog_params.w < -0.5)
//   - FH2 TREE_*_NOANIM 2-vector vertex constants & shadow receive (preserving animated 7-vector trees)
//   - FH2 retail <carbon_fiber> Fresnel, <cockpit_reflector> submat 31, reverse point-light retirement,
//     cockpit wristband visibility, and retired guest-authoritative brown smashable box fallback.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "cars/bake.h"
#include "cars/shader_settings.h"
#include "cars/visual_setup.h"
#include "fm3_material_resolve.h"
#include "render/car_driver_attribs.h"
#include "render/world_lights.h"
#include "shift/core/io_utils.h"
#include "shift/forzatech_render_api.h"
#include "shift/vfs/vfs.h"
#include "showroom.h"
#include "showroom_car_material.h"
#include "world/smashables.h"
#include "world/smashables_external.h"
#include "world/tod_posteffects.h"
#include "world/world.h"
#include "world/world_anim.h"
#include "world/world_backend.h"
#include "world/world_material_constants.h"

namespace {

int g_failures = 0;

std::string read_repo_text(const char* rel) {
  std::ifstream f(std::filesystem::path(SHIFT_SOURCE_DIR) / rel);
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

void expect(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

void test_fm3_roads_shoulders_refl_and_barriers() {
  const world::TrackMaterialSettings ts{};
  const std::array<uint32_t, 8> slots{10u, 20u, 30u, 40u, world::kNoTexture, world::kNoTexture, world::kNoTexture, 70u};

  // 1. SHLDR_4CLR_BLND_MASK_2: binds s1 -> spec_map, s2 -> splat + kRoadNoise, copies c0..c5, remaps UV2->s2.
  {
    world::MeshMaterial mm{};
    mm.albedo = 10u;
    world::WorldVisualBatch batch{};
    const std::vector<std::array<float, 4>> pc{
        {0.55f, 0.55f, 0.55f, 1.0f},  // c0 dark
        {1.25f, 0.0f, 1.0f, 1.0f},    // c1 scale + mask channel
        {0.90f, 0.45f, 0.05f, 1.0f},  // c2 golden-orange paint
        {2.0f, 2.0f, 0.0f, 0.0f},     // c3 paint mask uv scale
        {-0.08f, -0.08f, -0.08f, 0.0f}, {4.0f, 4.0f, 0.0f, 0.0f},
    };
    world::refine_fm3_material_and_batch("SHLDR_4CLR_BLND_MASK_2", "runoff", slots, pc, ts, false, mm, batch);
    expect((mm.mat_consts.shader_flags & world::kWmfFm3Shldr4ClrMask) != 0u,
           "FM3 SHLDR_4CLR_BLND_MASK_2 sets kWmfFm3Shldr4ClrMask");
    expect(mm.spec_map == 20u && mm.splat == 30u && (mm.is_road & world::kRoadNoise) != 0u,
           "FM3 SHLDR_4CLR_BLND_MASK_2 binds s1 Paint_Mask and s2 Blend_Value into splat + kRoadNoise");
    expect(std::fabs(mm.mat_consts.c4[0] - (-0.08f)) < 1e-4f && std::fabs(mm.mat_consts.c5[2] - 4.0f) < 1e-4f,
           "FM3 SHLDR_4CLR_BLND_MASK_2 copies c4 & c5 constants");

    // Verify exact Blend_Value UV remap from 1/16 Light_Map atlas tile back to full s2 UV * c5.xy.
    batch.mat_consts = mm.mat_consts;
    std::array<std::array<float, 4>, 8> atlas{};
    for (auto& r : atlas) r = {1.0f, 1.0f, 0.0f, 0.0f};
    atlas[7] = {0.0625f, 0.0625f, 0.25f, 0.50f};  // 1/16 atlas tile at (0.25, 0.50)
    world::apply_fm3_shldr_blend_uv_remap(slots, atlas, mm, 7u, batch);
    const float raw_u = 0.35f, raw_v = 0.70f;
    const float uv2_u = raw_u * atlas[7][0] + atlas[7][2];
    const float uv2_v = raw_v * atlas[7][1] + atlas[7][3];
    const float bv_u = uv2_u * batch.mat_consts.c5[2] + batch.mat_consts.c3[2];
    const float bv_v = uv2_v * batch.mat_consts.c5[3] + batch.mat_consts.c3[3];
    expect(std::fabs(bv_u - raw_u * 4.0f) < 1e-3f && std::fabs(bv_v - raw_v * 4.0f) < 1e-3f,
           "FM3 SHLDR_4CLR_BLND_MASK_2 UV remap recovers exact Blend_Value UV from atlased Light_Map UV");
  }

  // NC-R56-1: missing s2 Blend_Value leaves mm.splat == kNoTexture and does NOT set kRoadNoise.
  {
    auto no_s2 = slots;
    no_s2[2] = world::kNoTexture;
    world::MeshMaterial mm{};
    mm.albedo = 10u;
    world::WorldVisualBatch batch{};
    world::refine_fm3_material_and_batch("SHLDR_4CLR_BLND_MASK_2", "runoff", no_s2, {}, ts, false, mm, batch);
    expect(mm.splat == world::kNoTexture && (mm.is_road & world::kRoadNoise) == 0u,
           "NC-R56-1: missing s2 Blend_Value leaves splat unbound and kRoadNoise clear");
  }

  // 2. UI_ROAD_BLND_DIFF_SPEC_3 vs ROAD_BLND_DIFF_SPEC_3: s2 BumpBlend + UI mode flag in c4[0].
  {
    world::MeshMaterial ui_mm{}, trk_mm{};
    ui_mm.albedo = trk_mm.albedo = 10u;
    world::WorldVisualBatch ui_b{}, trk_b{};
    const std::vector<std::array<float, 4>> pc{{1.25f, 1.0f, 0.5f, 0.5f}, {0.294f, 0.290f, 0.290f, 1.0f}};
    world::refine_fm3_material_and_batch("UI_ROAD_BLND_DIFF_SPEC_3", "asphalt", slots, pc, ts, false, ui_mm, ui_b);
    world::refine_fm3_material_and_batch("ROAD_BLND_DIFF_SPEC_3", "asphalt", slots, pc, ts, false, trk_mm, trk_b);
    expect(ui_mm.splat == 30u && (ui_mm.is_road & world::kRoadNoise) != 0u && ui_mm.mat_consts.c4[0] > 0.5f,
           "FM3 UI_ROAD_BLND_DIFF_SPEC_3 binds BumpBlend s2 and tags c4[0] == 1.0");
    expect(trk_mm.splat == 30u && trk_mm.mat_consts.c4[0] < 0.5f,
           "NC-R56-2: track ROAD_BLND_DIFF_SPEC_3 keeps c4[0] == 0.0 (distinct from UI_ROAD)");
  }

  // 3. FM3 DIFF_*_REFL* & BARR_*_OVRLY* slot binding + NC-R56-3 FH1 guard.
  {
    world::MeshMaterial mm_rn{}, mm_nv{}, mm_bo{}, mm_fh1{};
    mm_rn.albedo = mm_nv.albedo = mm_bo.albedo = mm_fh1.albedo = 10u;
    world::WorldVisualBatch b{};
    const std::vector<std::array<float, 4>> pc{{1.0f, 1.0f, 1.0f, 1.0f}, {2.0f, 3.0f, 0.0f, 0.0f}};
    world::refine_fm3_material_and_batch("DIFF_SPEC_REFL_NORM_4", "wall", slots, pc, ts, false, mm_rn, b);
    world::refine_fm3_material_and_batch("DIFF_SPEC_REFL_NOLM_VCLR_2", "tube", slots, pc, ts, false, mm_nv, b);
    world::refine_fm3_material_and_batch("BARR_SHAD_DIFF_SPEC_OVRLY_NOLM_1", "barr", slots, pc, ts, false, mm_bo, b);
    world::refine_fm3_material_and_batch("H_DIFF_SPEC_REFL_1", "fh1_wall", slots, pc, ts, false, mm_fh1, b);
    expect(mm_rn.albedo == 30u && mm_rn.spec_map == 10u && mm_rn.normal_map == 40u && mm_rn.tiling[0] == 2.0f,
           "FM3 DIFF_SPEC_REFL_NORM_4 binds s2 Diffuse, s0 SPEC, s3 Normal, c1.xy tiling");
    expect(mm_nv.albedo == 30u && mm_nv.spec_map == 10u && mm_nv.anim_flag == 8u,
           "FM3 DIFF_SPEC_REFL_NOLM_VCLR_2 remaps s2 Diffuse BEFORE _NOLM_VCLR early-return");
    expect(
        mm_bo.albedo == 20u && mm_bo.spec_map == 10u && (mm_bo.mat_consts.shader_flags & world::kWmfFm3BarrOvrly) != 0u,
        "FM3 BARR_SHAD_DIFF_SPEC_OVRLY_NOLM_1 binds s1 Diffuse + s0 Skid_Texture with kWmfFm3BarrOvrly");
    expect(mm_fh1.albedo == 10u && mm_fh1.spec_map == world::kNoTexture,
           "NC-R56-3: FH1 H_DIFF_SPEC_REFL_1 is untouched by FM3 material refinement");
  }
}

void test_fm3_per_ribbon_cubemap_and_shaders() {
  // 1. Per-ribbon staticcarcubemap.xpr lookup priority + NC-R56-4 fallback.
  auto mem = std::make_shared<shift::vfs::MemoryMount>("test");
  mem->add_text("media/tracks/staticcarcubemap.xpr", "g");
  mem->add_text("media/tracks/crownjewel/staticcarcubemap.xpr", "t");
  mem->add_text("media/tracks/crownjewel/ribbon_04/staticcarcubemap.xpr", "r");

  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
  auto m04 = world::make_fm3_circuit_manifest("CrownJewel", "ribbon_04");
  world::resolve_fm3_cubemap_vpath(vfs, m04);
  expect(m04.cubemap_vpath == "media/tracks/crownjewel/ribbon_04/staticcarcubemap.xpr",
         "FM3 resolve_fm3_cubemap_vpath picks per-ribbon staticcarcubemap.xpr first");

  auto m00 = world::make_fm3_circuit_manifest("CrownJewel", "ribbon_00");
  world::resolve_fm3_cubemap_vpath(vfs, m00);
  expect(m00.cubemap_vpath == "media/tracks/crownjewel/staticcarcubemap.xpr",
         "NC-R56-4: missing per-ribbon cubemap falls back to track-root staticcarcubemap.xpr");

  auto m_other = world::make_fm3_circuit_manifest("MapleValley", "ribbon_00");
  world::resolve_fm3_cubemap_vpath(vfs, m_other);
  expect(m_other.cubemap_vpath == "media/tracks/staticcarcubemap.xpr",
         "NC-R56-4b: missing track-root cubemap falls back to shared media/tracks/staticcarcubemap.xpr");

  // 2. Behavioral material classification for FM3 body/window/carbon_fiber vs cockpit interior.
  expect(cars::classify("body", false, cars::bake::Role::kExterior) == cars::bake::MaterialClass::kPaint,
         "FM3 body classifies to kPaint");
  expect(cars::classify("window", true, cars::bake::Role::kExterior) == cars::bake::MaterialClass::kGlass,
         "FM3 window classifies to kGlass");
  expect(cars::classify("carbon_fiber", false, cars::bake::Role::kExterior) == cars::bake::MaterialClass::kCarbon,
         "Exterior carbon_fiber classifies to kCarbon");
  expect(cars::classify("digital_gauge", false, cars::bake::Role::kCockpit) == cars::bake::MaterialClass::kGauge,
         "FM3 cockpit digital_gauge classifies to kGauge");
}

void test_fh2_trees_cockpit_lights_and_smashables() {
  const std::array<uint32_t, 8> slots{10u,
                                      world::kNoTexture,
                                      world::kNoTexture,
                                      world::kNoTexture,
                                      world::kNoTexture,
                                      world::kNoTexture,
                                      world::kNoTexture,
                                      world::kNoTexture};
  const world::TrackMaterialSettings ts{};

  // 1. Slice FH2-R5B: FH2 TREE_*_NOANIM (2-vc) & DIFF_TREEBEND_1_NOANIM (2-pc/2-vc) retail .fxobj contract:
  //    s13 ShadowMaskSamp is log2-decoded deferred headlight radiance, NEVER a CSM sun shadow map.
  //    Negative controls verify FH1 7-vc / 4-pc layouts and shader audit catch bogus CSM self-shadowing.
  {
    const std::vector<std::array<float, 4>> vc2{{0.45f, 0.85f, 3.20f, 0.75f}, {1.60f, 6.50f, 0.0f, 0.0f}};
    const auto r_na =
        world::resolve_effect_material("TREE_DIFF_OPAC_DIRLIGHT_2_2SD_NOANIM", slots, slots, {}, ts, 0u, vc2);
    const auto& mc = r_na.material.mat_consts;
    expect((mc.shader_flags & world::kWmfTreeNoAnimShadow) == 0u &&
               (mc.shader_flags & world::kWmfTreeLeafFlutter) == 0u && (mc.shader_flags & world::kWmfFoliage) != 0u,
           "FH2-R5B: TREE_*_NOANIM keeps kWmfTreeNoAnimShadow clear (s13 is deferred headlights, not CSM)");
    expect(std::fabs(mc.c1[0] - 0.45f) < 1e-4f && std::fabs(mc.c1[1] - 0.85f) < 1e-4f &&
               std::fabs(mc.c1[2] - 3.20f) < 1e-4f && std::fabs(mc.c1[3] - 1.60f) < 1e-4f &&
               std::fabs(mc.c5[2] - 6.50f) < 1e-4f && std::fabs(mc.c5[3] - 0.75f) < 1e-4f,
           "FH2-R5B: TREE_*_NOANIM unpacks 2-vector canopy amb_w/sun_w/cy/ao_str/ao_y_scale/ao_radius accurately");

    const std::vector<std::array<float, 4>> fh2_trunk_pc{{1.0f, 1.0f, 1.0f, 0.0f}, {0.55f, 0.90f, 1.0f, 1.25f}};
    const std::vector<std::array<float, 4>> fh2_trunk_vc{{8.50f, 2.40f, 0.65f, 1.35f}, {5.20f, 0.0f, 0.0f, 0.0f}};
    const auto r_fh2_tk =
        world::resolve_effect_material("DIFF_TREEBEND_1_NOANIM", slots, slots, fh2_trunk_pc, ts, 0u, fh2_trunk_vc);
    const auto& tmc = r_fh2_tk.material.mat_consts;
    expect((tmc.shader_flags_hi & world::kWmfHiFh2TreeTrunkNoShadow) != 0u &&
               (tmc.shader_flags & world::kWmfTreeTrunkBend) == 0u && std::fabs(tmc.c1[0] - 0.55f) < 1e-4f &&
               std::fabs(tmc.c1[1] - 0.90f) < 1e-4f && std::fabs(tmc.c1[2] - 2.40f) < 1e-4f &&
               std::fabs(tmc.c1[3] - 1.35f) < 1e-4f && std::fabs(tmc.c3[1] - 1.25f) < 1e-4f &&
               std::fabs(tmc.c4[2] - 8.50f) < 1e-4f && std::fabs(tmc.c5[2] - 5.20f) < 1e-4f &&
               std::fabs(tmc.c5[3] - 0.65f) < 1e-4f,
           "FH2-R5B: DIFF_TREEBEND_1_NOANIM unpacks compact 2-pc/2-vc layout and sets kWmfHiFh2TreeTrunkNoShadow");

    const std::vector<std::array<float, 4>> fh1_trunk_pc{
        {1.0f, 1.0f, 1.0f, 0.0f}, {0.90f, 0.0f, 0.0f, 0.0f}, {0.80f, 0.0f, 0.0f, 0.0f}, {10.0f, 0.80f, 0.0f, 0.0f}};
    const std::vector<std::array<float, 4>> fh1_trunk_vc{{0.0f, 0.0f, 9.73f, 10.0f}, {0.50f, 1.0f, 5.0f, 0.0f}};
    const auto r_fh1_tk =
        world::resolve_effect_material("DIFF_TREEBEND_1_NOANIM", slots, slots, fh1_trunk_pc, ts, 0u, fh1_trunk_vc);
    expect((r_fh1_tk.material.mat_consts.shader_flags_hi & world::kWmfHiFh2TreeTrunkNoShadow) == 0u &&
               std::fabs(r_fh1_tk.material.mat_consts.c1[1] - 0.80f) < 1e-4f &&
               std::fabs(r_fh1_tk.material.mat_consts.c4[2] - 9.73f) < 1e-4f,
           "NC-FH2-R5B-1: FH1 4-pc DIFF_TREEBEND_1_NOANIM remains bit-identical without kWmfHiFh2TreeTrunkNoShadow");

    const std::vector<std::array<float, 4>> vc7{
        {0.50f, 0.0f, 0.0f, 0.0f}, {0.90f, 0.0f, 0.0f, 0.0f}, {4.00f, 0.0f, 0.0f, 0.0f},  {0.0f, 0.0f, 0.0f, 0.0f},
        {1.00f, 0.0f, 0.0f, 0.0f}, {0.1f, 0.2f, 0.0f, 0.65f}, {1.40f, 7.00f, 0.0f, 0.0f},
    };
    const auto r_an = world::resolve_effect_material("TREE_DIFF_OPAC_DIRLIGHT_2_2SD", slots, slots, {}, ts, 0u, vc7);
    expect((r_an.material.mat_consts.shader_flags & world::kWmfTreeLeafFlutter) != 0u &&
               (r_an.material.mat_consts.shader_flags & world::kWmfTreeNoAnimShadow) == 0u &&
               std::fabs(r_an.material.mat_consts.c1[1] - 0.90f) < 1e-4f &&
               std::fabs(r_an.material.mat_consts.c5[3] - 0.65f) < 1e-4f,
           "NC-R56-5: animated 7-vector TREE_* preserves FH1/FH2 animated layout without kWmfTreeNoAnimShadow");

    auto audit_fh2_tree_no_csm = [](const std::string& glsl) -> bool {
      return glsl.find("tree_receives_shadow") == std::string::npos &&
             glsl.find("skip_fh2_trunk_shadow") != std::string::npos &&
             glsl.find("!skip_fh2_trunk_shadow") != std::string::npos;
    };
    const std::string tr_glsl = read_repo_text("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
    expect(audit_fh2_tree_no_csm(tr_glsl),
           "FH2-R5B: world_terrain_road_family.glsl eliminates bogus CSM self-shadowing on FH2 3D trees & trunks");
    expect(!audit_fh2_tree_no_csm(tr_glsl + " else if (tree_receives_shadow) raw_shade = sun_shadow();"),
           "NC-FH2-R5B-2: negative control catches re-injected tree_receives_shadow CSM self-shadow defect");
  }

  // 2. FH2 <cockpit_reflector> submat 31 + leather 21 + NC-R56-6 headliner stays matte submat 23.
  {
    cars::CarShaderOverrides ov{};
    carview::ShowroomPush push{};
    float sub_refl = 0.0f, sub_head = 0.0f, sub_leather = 0.0f;
    carview::configure_interior_draw("reflector", ov, sub_refl, push, nullptr);
    carview::configure_interior_draw("headliner", ov, sub_head, push, nullptr);
    carview::configure_interior_draw("bump_leather", ov, sub_leather, push, nullptr);
    expect(std::fabs(sub_refl - 31.0f) < 1e-4f,
           "FH2 cockpit reflector maps to dedicated submat 31 (Fresnel 3.50/0.20)");
    expect(std::fabs(sub_head - 23.0f) < 1e-4f, "NC-R56-6: cockpit headliner remains matte submat 23");
    expect(std::fabs(sub_leather - 21.0f) < 1e-4f, "Cockpit bump_leather maps to submat 21");
    uint32_t flags = 0u;
    float sub_ws = 0.0f, sub_rk = 0.0f;
    carview::configure_opaque_draw("weatherstrip", "body", ov, flags, sub_ws, push, nullptr);
    carview::configure_opaque_draw("race_kit_red", "cagerace", ov, flags, sub_rk, push, nullptr);
    expect(std::fabs(sub_ws - 18.0f) < 1e-4f && std::fabs(sub_rk - 29.0f) < 1e-4f,
           "Opaque weatherstrip (18) and race_kit_red (29) map to dedicated submat IDs");
  }

  // 3. Guest-authoritative smashables never draw synthetic brown box fallback + count unresolved explicitly.
  {
    world::SmashableWorld sw;
    std::vector<world::SmashEvent> evs;
    world::ExternalSmashBody ext{};
    ext.slot_id = 1u;
    ext.render_model_member = -1;
    ext.pos = {10.0f, 1.0f, 20.0f};
    ext.origin_pos = {10.0f, 0.0f, 20.0f};
    ext.newly_broken = true;
    const std::array<world::ExternalSmashBody, 1> arr{ext};
    sw.sync_external_bodies(arr, evs);
    std::vector<world::DebrisVertex> tris;
    sw.build_debris_mesh(tris);
    expect(
        tris.empty() && sw.unresolved_external_debris_count() == 1u,
        "NC-R56-7: unresolved guest smashable emits 0 synthetic brown box triangles and increments unresolved counter");
  }
}

void test_r7_dusk_beam_roll_cage_and_abs_tcs() {
  // 1. FH2 dusk projected headlight beam attenuation under live guest AUTH_LIGHTING.
  const float g_1900 =
      carview::eval_projected_headlight_beam_gate(true, 0.3176f, 0.3176f, 0.0f, true, 0.01f, 68400.0f, true, false);
  const float g_dusk =
      carview::eval_projected_headlight_beam_gate(true, 0.625f, 0.625f, 0.0f, true, -0.02f, 70200.0f, true, false);
  const float g_night =
      carview::eval_projected_headlight_beam_gate(true, 1.0f, 1.0f, 0.0f, true, -0.25f, 75600.0f, true, false);
  const float g_tunnel =
      carview::eval_projected_headlight_beam_gate(true, 0.0f, 0.0f, 0.85f, true, 0.55f, 43200.0f, false, false);
  expect(std::fabs(g_1900) < 1e-5f, "R7: FH2 19:00 golden hour (SwitchOnLights=0.3176) attenuates beam_gate to 0.0");
  expect(std::fabs(g_dusk - 0.25f) < 1e-4f, "R7: mid-dusk (SwitchOnLights=0.625) ramps beam_gate smoothly to 0.25");
  expect(std::fabs(g_night - 1.0f) < 1e-5f, "R7: night (SwitchOnLights=1.0) reaches full beam_gate 1.0");
  expect(std::fabs(g_tunnel - 0.85f) < 1e-5f, "R7: daytime tunnel keeps projected headlight beam active");
  // NC-R7-1: standalone (non-AUTH_LIGHTING) path retains legacy dusk gate.
  const float g_standalone =
      carview::eval_projected_headlight_beam_gate(false, 0.3176f, 0.3176f, 0.0f, true, 0.01f, 68400.0f, true, false);
  expect(g_standalone > 0.80f, "NC-R7-1: standalone non-AUTH_LIGHTING path remains distinct from AUTH_LIGHTING curve");

  // 2. Guest-authoritative roll cage (SHIFT_CAR_UPGRADE_ROLL_CAGE on ABI v26 ShiftCarState).
  static_assert(SHIFT_FORZATECH_RENDER_ABI_VERSION >= 26u, "Render ABI must be >= v26");
  static_assert(SHIFT_CAR_UPGRADE_ROLL_CAGE == 1u, "SHIFT_CAR_UPGRADE_ROLL_CAGE must be bit 0");
  static_assert(offsetof(ShiftCarState, car_upgrade_flags) == offsetof(ShiftCarState, has_stripe_override) + 1u,
                "car_upgrade_flags occupies byte 0 of former reserved_v12[2]");
  static_assert(offsetof(ShiftCarState, reserved_v12) == offsetof(ShiftCarState, car_upgrade_flags) + 1u,
                "reserved_v12 occupies byte 1 of former reserved_v12[2]");
  static_assert(offsetof(ShiftCarState, stripe_rgb) == offsetof(ShiftCarState, has_stripe_override) + 3u,
                "ShiftCarState::stripe_rgb offset unchanged (zero ABI bump)");
  cars::VisualSetup vis{};
  expect(!vis.show_roll_cage && !vis.active, "NC-R7-2: VisualSetup defaults show_roll_cage=false (stock cars hidden)");
  vis.show_roll_cage = true;
  expect(vis.show_roll_cage, "R7: VisualSetup toggles show_roll_cage explicitly");

  // 3. FM3 TERR_BLND_SPEC_NORM_5 (AmalfiGP cliffs): binds s3=Blend_C, s4=NormalMap, c1.xyz tiling, TEXCOORD1 splat UV.
  {
    const std::array<uint32_t, 8> tslots{10u, 20u, 30u, 40u, 50u, world::kNoTexture, world::kNoTexture, 70u};
    const std::vector<std::array<float, 4>> pc{
        {0.9f, 0.9f, 0.9f, 1.0f}, {6.0f, 8.0f, 10.0f, 1.0f}, {1.0f, 4.0f, 2.0f, 0.0f}};
    world::MeshMaterial mm_n5{}, mm_t2{};
    mm_n5.albedo = mm_t2.albedo = 10u;
    world::WorldVisualBatch b{};
    const world::TrackMaterialSettings ts{};
    world::refine_fm3_material_and_batch("TERR_BLND_SPEC_NORM_5", "cliff", tslots, pc, ts, false, mm_n5, b);
    world::refine_fm3_material_and_batch("TERR_2_BLND_SPEC_3", "hill", tslots, pc, ts, false, mm_t2, b);
    expect(mm_n5.layer_b == 20u && mm_n5.splat == 30u && mm_n5.layer_c == 40u && mm_n5.normal_map == 50u &&
               (mm_n5.mat_consts.shader_flags & (world::kWmfFm3TerrBlend | world::kWmfSplatGreen)) ==
                   (world::kWmfFm3TerrBlend | world::kWmfSplatGreen) &&
               mm_n5.tiling[0] == 6.0f && mm_n5.tiling[2] == 8.0f && mm_n5.tiling_c[0] == 10.0f,
           "R7: TERR_BLND_SPEC_NORM_5 binds s1..s4 with c1.xyz scalar tiling and kWmfFm3TerrBlend|kWmfSplatGreen");
    expect(world::resolve_fm3_uv1_slot("TERR_BLND_SPEC_NORM_5", mm_n5.mat_consts.shader_flags, 2, 16, 20, 2) == 1 &&
               world::resolve_fm3_uv1_slot("TERR_BLNDUV2_SPEC_3", mm_t2.mat_consts.shader_flags, 2, 16, 20, 2) == 1 &&
               world::resolve_fm3_uv1_slot("TERR_2_BLND_SPEC_3", mm_t2.mat_consts.shader_flags, 2, 16, 20, 2) == 2,
           "NC-R7-6: TERR_BLND_SPEC_NORM_5 & TERR_BLNDUV2 use TEXCOORD1 for splat while TERR_2_BLND keeps lightmap UV");
  }
}

void test_fm3_r3c_fujimi_and_uitrack_contracts() {
  // 1. FM3 RDLINE_DIFF_OPAC_2 c0.xy UV tiling (Fujimi zebra crosswalk 2x1) + NC on RDLINE_BLND.
  {
    const std::array<uint32_t, 8> tslots{10u,
                                         20u,
                                         world::kNoTexture,
                                         world::kNoTexture,
                                         world::kNoTexture,
                                         world::kNoTexture,
                                         world::kNoTexture,
                                         world::kNoTexture};
    const std::vector<std::array<float, 4>> pc{{2.0f, 1.0f, 1.0f, 0.2f}};
    world::MeshMaterial mm_cwalk{}, mm_blnd{};
    mm_cwalk.albedo = mm_blnd.albedo = 10u;
    world::WorldVisualBatch b{};
    const world::TrackMaterialSettings ts{};
    world::refine_fm3_material_and_batch("RDLINE_DIFF_OPAC_2", "cwalk", tslots, pc, ts, false, mm_cwalk, b);
    world::refine_fm3_material_and_batch("RDLINE_BLND_DIFF_OPAC_2", "line", tslots, pc, ts, false, mm_blnd, b);
    expect(std::fabs(mm_cwalk.tiling[0] - 2.0f) < 1e-4f && std::fabs(mm_cwalk.tiling[1] - 1.0f) < 1e-4f,
           "FM3-R3c: RDLINE_DIFF_OPAC_2 applies c0.xy (2x1) UV tiling for Fujimi crosswalk");
    expect(std::fabs(mm_blnd.tiling[0] - 1.0f) < 1e-4f && std::fabs(mm_blnd.tiling[1] - 1.0f) < 1e-4f,
           "NC-FM3-R3c-1: RDLINE_BLND_DIFF_OPAC_2 preserves 1x1 tiling (c0 is blend RGB, not UV tiling)");
  }

  // 2. FM3 TrackSettings.xml <ToneMappingLevels LightCurveWhitePoint> + <Performance DynamicCubemap="0"/>.
  {
    world::CircuitTrackLighting ui_tl{}, fuji_tl{}, def_tl{};
    const char* kUiXml =
        "<TrackSettings>"
        "<SHLighting SHDirRed=\"0.80\" SHDirGreen=\"0.80\" SHDirBlue=\"0.80\"/>"
        "<ToneMappingLevels LightCurveWhitePoint=\"275.000000\"/>"
        "<Performance DynamicCubemap=\"0\"/>"
        "</TrackSettings>";
    const char* kFujiXml =
        "<TrackSettings><ToneMappingLevels LightCurveWhitePoint=\"296.600000\"/>"
        "<Performance DynamicCubemap=\"1\"/></TrackSettings>";
    expect(world::parse_track_settings_xml(kUiXml, ui_tl) && std::fabs(ui_tl.tone_map_white_point - 275.0f) < 1e-3f &&
               !ui_tl.dynamic_cubemap,
           "FM3-R3c: parses UITrack LightCurveWhitePoint=275 and DynamicCubemap=0");
    expect(world::parse_track_settings_xml(kFujiXml, fuji_tl) &&
               std::fabs(fuji_tl.tone_map_white_point - 296.6f) < 1e-2f && fuji_tl.dynamic_cubemap,
           "FM3-R3c: parses Fujimi LightCurveWhitePoint=296.6 and DynamicCubemap=1");
    expect(std::fabs(def_tl.tone_map_white_point - 255.0f) < 1e-3f && def_tl.dynamic_cubemap,
           "NC-FM3-R3c-2: CircuitTrackLighting defaults to white_point=255 (1.0x) and dynamic_cubemap=true");
  }

  // 3. Source & shader structural contracts (Fujimi is_world_origin, shaders_v11 PS[47], ToneMap, sky dome, dyn_env).
  auto read_file_str = [](const char* rel) -> std::string {
    std::ifstream f(std::filesystem::path(SHIFT_SOURCE_DIR) / rel);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
  };
  const std::string wb = read_file_str("libs/world/src/world_backend.cpp");
  const std::string paint = read_file_str("apps/carview/shaders/car_families/car_paint_family.glsl");
  const std::string post = read_file_str("apps/carview/shaders/post.frag");
  const std::string wv = read_file_str("apps/carview/shaders/world_vert.glsl");
  const std::string wc = read_file_str("apps/carview/shaders/world_cull.comp");
  const std::string su = read_file_str("apps/carview/showroom_upload.cpp");
  expect(wb.find("if (inst.is_world_origin)") != std::string::npos &&
             wb.find("material_flags &= ~kMatProp") != std::string::npos &&
             wb.find("has_placement_origin = false") != std::string::npos,
         "FM3-R3c: world_backend clears kMatProp and has_placement_origin for is_world_origin chunks");
  expect(paint.find("1.50 * 0.3680607") != std::string::npos,
         "FM3-R3c: shaders_v11 PS[47] applies 0.2125*sqrt(3)=0.3680607 env scale");
  const std::string pvert = read_file_str("apps/carview/shaders/post_composite.vert");
  expect(post.find("c_lin * inv_r") != std::string::npos && pvert.find("max(p.abc.w, 0.25)") != std::string::npos,
         "FM3-R3c/R3e: post_composite.vert + post.frag divide FM3 gamma-space by adapted DarkCurve..LightCurve wp");
  expect(wv.find("frame.eye.xyz + sky_dir") != std::string::npos && wc.find("is_tex_sky") != std::string::npos,
         "FM3-R3c: textured circuit sky dome centers on camera eye and bypasses frustum/HiZ cull");
  expect(su.find("world_lit_ && dyn_env_ready_ && allow_dyn_env_") != std::string::npos,
         "FM3-R3c: showroom_upload honors Performance DynamicCubemap=0 via allow_dyn_env_");
}

void test_fh2_r5c_motion_blur_re_parity() {
  // 1. Retail FH2 Anthem/Ribbon_00/TimeOfDay.xml <motionBlur motionBlurAmount="0.500000"/>
  //    must populate TrackPostConfig::motion_blur_amount when TrackSettings.xml zeroes it,
  //    while preserving any explicit non-zero TrackSettings.xml motionBlurAmount.
  const std::string fh2_ts =
      "<TrackSettings><DetailBlurMPHForMaxBlur value=\"60.000000\"/>"
      "<motionBlurAmount value=\"0.000000\"/></TrackSettings>";
  const std::string fh2_tod = "<posteffects><motionBlur motionBlurAmount=\"0.500000\"/></posteffects>";
  world::TrackPostConfig cfg{};
  cfg.motion_blur_amount = 0.0f;
  cfg.detail_blur_mph_max = 60.0f;
  expect(world::apply_tod_posteffects_xml(fh2_tod, cfg, fh2_ts),
         "FH2-R5C: Ribbon_00/TimeOfDay.xml parses <motionBlur motionBlurAmount>");
  expect(std::fabs(cfg.motion_blur_amount - 0.50f) < 1e-5f, "FH2-R5C: motion_blur_amount matches retail 0.50");
  // At 60 mph (26.8224 m/s) and 100 mph (44.704 m/s), retail strength caps cleanly at 0.50 (never 0.62 fallback).
  expect(std::fabs(cfg.motion_blur_strength(26.8224) - 0.50f) < 1e-3f &&
             std::fabs(cfg.motion_blur_strength(44.704) - 0.50f) < 1e-3f,
         "FH2-R5C: motion_blur_strength caps at retail 0.50 above 60 mph");
  // Non-regression: explicit non-zero TrackSettings.xml motionBlurAmount is preserved.
  world::TrackPostConfig explicit_cfg{};
  explicit_cfg.motion_blur_amount = 0.75f;
  (void)world::apply_tod_posteffects_xml(fh2_tod, explicit_cfg, fh2_ts);
  expect(std::fabs(explicit_cfg.motion_blur_amount - 0.75f) < 1e-5f,
         "FH2-R5C: explicit non-zero TrackSettings motionBlurAmount is preserved");
  // Negative control: omitting <motionBlur> must leave motion_blur_amount at 0.0 (fails retail 0.50 check).
  world::TrackPostConfig neg_cfg{};
  neg_cfg.motion_blur_amount = 0.0f;
  (void)world::apply_tod_posteffects_xml("<posteffects/>", neg_cfg, fh2_ts);
  expect(neg_cfg.motion_blur_amount == 0.0f && neg_cfg.motion_blur_strength(44.704) == 0.0f,
         "FH2-R5C neg_ctrl: missing <motionBlur> tag yields 0.0 strength instead of silent 0.50");

  // 2. Retail FH1/FH2 180-deg shutter parity (verified from #3928/#4033 & TimeOfDay.xml motionBlurAmount=0.50):
  //    sampling t in [-1,+1] uses half_shutter = 0.5 * clamp(mblur.z, 0, 2) = 0.25 -> full diameter 0.50 * vel_uv
  //    (exact 180-deg shutter; zero 2x-4x multi-frame smear).
  auto audit_post_mblur = [](const std::string& src) -> bool {
    return src.find("highp float half_shutter = 0.5 * clamp(opt.mblur.z, 0.0, 2.0);") != std::string::npos &&
           src.find("vn *= half_shutter;") != std::string::npos &&
           src.find("highp float max_px = 12.0 * res_scale;") != std::string::npos &&
           src.find("highp float wsum = (float(n_taps) / 8.0) / max(vc_px, 0.5);") != std::string::npos &&
           src.find("clamp(opt.mblur.z, 0.0, 4.0)") == std::string::npos &&
           src.find("vn *= shutter;") == std::string::npos;
  };
  const std::string post_src = read_repo_text("apps/carview/shaders/post.frag");
  expect(audit_post_mblur(post_src),
         "FH2-R5C: post.frag enforces 180-deg shutter (half_shutter=0.5*mblur.z) & tap-normalized McGuire gather");
  expect(!audit_post_mblur("highp float half_shutter = clamp(opt.mblur.z, 0.0, 4.0); vn *= half_shutter;"),
         "FH2-R5C neg_ctrl: unhalved 2x-4x clamp(mblur.z,0,4) over-smear regression must fail audit");
  expect(!audit_post_mblur("highp float shutter = clamp(opt.mblur.z, 0.0, 2.0); vn *= shutter;"),
         "FH2-R5C neg_ctrl: un-clamped vn *= shutter over-smear regression must fail audit");

  // 3. ForzaTechMotionSync physical per-frame shutter_scale == 1.0 (immune to 144Hz 4x over-smear and slow frames).
  auto audit_motion_sync = [](const std::string& src) -> bool {
    return src.find("static float compute_shutter_scale(float dt_sec) {") != std::string::npos &&
           src.find("if (!std::isfinite(dt_sec) || dt_sec <= 0.0f) return 1.0f;") != std::string::npos &&
           src.find("return 1.0f;") != std::string::npos && src.find("1.0f, 4.0f") == std::string::npos &&
           src.find("0.50f, 1.0f") == std::string::npos;
  };
  const std::string ms_src = read_repo_text("libs/forzatech_render/src/forzatech_motion_sync.h");
  expect(audit_motion_sync(ms_src),
         "FH2-R5C: ForzaTechMotionSync keeps physical shutter_scale=1.0 across 30-144Hz without multi-frame smear");
  expect(!audit_motion_sync("return std::clamp((1.0f / 30.0f) / std::max(dt_sec, 1.0f / 240.0f), 1.0f, 4.0f);"),
         "FH2-R5C neg_ctrl: 4x high-FPS shutter amplification must fail audit");
}

void test_misc_plastic2_and_fiesta_contracts() {
  // 1. FH2 AUD_R8Plus_13 <misc> Normal.xml + per-car ShaderSettings.xml parsing & submat=27 packing (+ NC).
  cars::ShaderSettingsSet normal_set{};
  const char* kNormalXml =
      "<ShaderSettings><misc><PaintScale value=\"0.25\"/><SpecularAmount value=\"0.20\"/>"
      "<SpecularPower value=\"20.0\"/><FresnelIndex value=\"1.65\"/><FresnelScalar value=\"0.10\"/></misc>"
      "</ShaderSettings>";
  expect(cars::parse_normal_cockpit_settings_xml(kNormalXml, normal_set) && normal_set.has_misc &&
             std::fabs(normal_set.misc.paint_scale - 0.25f) < 1e-4f &&
             std::fabs(normal_set.misc.fresnel_index - 1.65f) < 1e-4f,
         "MISC-1: parses retail Normal.xml <misc> defaults");

  cars::CarShaderOverrides r8_ov{}, empty_ov{};
  const char* kR8Xml =
      "<ShaderSettings><misc><PaintScale value=\"0.65\"/><SpecularAmount value=\"0.50\"/>"
      "<SpecularPower value=\"5.0\"/><FresnelIndex value=\"1.20\"/><FresnelScalar value=\"0.20\"/></misc>"
      "</ShaderSettings>";
  expect(cars::parse_car_shader_settings_xml(kR8Xml, r8_ov) && r8_ov.has_misc &&
             std::fabs(r8_ov.misc.paint_scale - 0.65f) < 1e-4f && std::fabs(r8_ov.misc.fresnel_scalar - 0.20f) < 1e-4f,
         "MISC-2: parses AUD_R8Plus_13 per-car <misc> overrides");

  uint32_t flags = 0u;
  float submat = 0.0f;
  carview::ShowroomPush p_r8{}, p_def{}, p_noenv{};
  carview::configure_opaque_draw("misc", "bumperf", r8_ov, flags, submat, p_r8, &normal_set);
  expect(submat == 27.0f && std::fabs(p_r8.tint[0] - 0.65f) < 1e-4f && std::fabs(p_r8.tint[1] - 0.50f) < 1e-4f &&
             std::fabs(p_r8.tint[2] - 5.0f) < 1e-4f && std::fabs(p_r8.tint[3] - 0.20f) < 1e-4f &&
             std::fabs(p_r8.params[3] - 1.20f) < 1e-4f,
         "MISC-3: configure_opaque_draw packs R8 <misc> dielectric params into submat 27");
  carview::configure_opaque_draw("misc", "bumperf", empty_ov, flags, submat, p_def, &normal_set);
  expect(submat == 27.0f && std::fabs(p_def.tint[0] - 0.25f) < 1e-4f && std::fabs(p_def.params[3] - 1.65f) < 1e-4f,
         "NC-MISC-1: absent per-car <misc> preserves Normal.xml 0.25 / 1.65 defaults");
  carview::configure_opaque_draw("misc_no_env", "bumperf", r8_ov, flags, submat, p_noenv, &normal_set);
  expect(submat == 27.0f && p_noenv.tint[3] == 0.0f, "NC-MISC-2: misc_no_env zeroes fresnel_scalar");

  // 2. FM3 FOR_Fiesta_09 weatherstrip/rubber_trim split out of submat 18 (+ black/undercarriage & FH2 NCs).
  cars::ShaderSettingsSet v11_set{};
  v11_set.is_v11_shader_profile = true;
  carview::ShowroomPush p_ws{}, p_rt{}, p_blk{}, p_uc{}, p_fh2_ws{};
  float sm_ws = 0.0f, sm_rt = 0.0f, sm_blk = 0.0f, sm_uc = 0.0f, sm_fh2_ws = 0.0f;
  carview::configure_opaque_draw("weatherstrip", "bumperr", empty_ov, flags, sm_ws, p_ws, &v11_set);
  carview::configure_opaque_draw("rubber_trim", "bumperr", empty_ov, flags, sm_rt, p_rt, &v11_set);
  carview::configure_opaque_draw("black", "bumperr", empty_ov, flags, sm_blk, p_blk, &v11_set);
  carview::configure_opaque_draw("undercarriage", "underbody", empty_ov, flags, sm_uc, p_uc, &v11_set);
  carview::configure_opaque_draw("weatherstrip", "bumperr", empty_ov, flags, sm_fh2_ws, p_fh2_ws, &normal_set);
  expect(sm_ws == 33.0f && std::fabs(p_ws.tint[0] - 0.20f) < 1e-4f && std::fabs(p_ws.params[3] - 7.51f) < 1e-3f,
         "FIESTA-1: FM3 weatherstrip routes to submat 33 with Normal.xml 0.20 albedo / 7.51 spec power");
  expect(sm_rt == 34.0f && std::fabs(p_rt.tint[0] - 0.1125f) < 1e-4f && std::fabs(p_rt.params[3] - 10.0f) < 1e-3f,
         "FIESTA-2: FM3 rubber_trim routes to submat 34 with Normal.xml 0.1125 albedo / 10.0 spec power");
  expect(sm_blk == 18.0f && sm_uc == 18.0f, "NC-FIESTA-1: FM3 black & undercarriage remain on dark submat 18");
  expect(sm_fh2_ws == 18.0f, "NC-FIESTA-2: FH1/FH2 weatherstrip remains on v16 submat 18");

  // 3. FM3 FOR_Fiesta_09 LeftHandOffsetLOD0/RightHandOffsetLOD0 & round-wheel l_lift=0 (+ FH1/FH2 & exterior NCs).
  const char* kFiestaAttribs =
      "<CarAttributes><Use10_2Animations value=\"0\"/>"
      "<Driver BodyScale=\"1.05\" LeftHandOffset.x=\"0\" LeftHandOffset.y=\"0\" LeftHandOffset.z=\"0\" "
      "RightHandOffset.x=\"0\" RightHandOffset.y=\"0\" RightHandOffset.z=\"0\" "
      "LeftHandOffsetLOD0.x=\"0.000000\" LeftHandOffsetLOD0.y=\"0.010000\" LeftHandOffsetLOD0.z=\"-0.010000\" "
      "RightHandOffsetLOD0.x=\"-0.000000\" RightHandOffsetLOD0.y=\"0.010000\" RightHandOffsetLOD0.z=\"-0.010000\"/>"
      "</CarAttributes>";
  carview::CarDriverAttribs da{};
  expect(carview::parse_car_driver_attribs_xml(kFiestaAttribs, da) && da.has_hand_offset_lod0 &&
             std::fabs(da.left_hand_offset_lod0[1] - 0.010f) < 1e-5f &&
             std::fabs(da.left_hand_offset_lod0[2] + 0.010f) < 1e-5f &&
             std::fabs(da.right_hand_offset_lod0[1] - 0.010f) < 1e-5f,
         "FIESTA-3: parses FOR_Fiesta_09 LeftHandOffsetLOD0/RightHandOffsetLOD0 from <Driver>");
  expect(carview::resolve_driver_wheel_hand_lift(true, false, true) == 0.0f &&
             carview::resolve_driver_wheel_hand_lift(true, false, false) == 0.0f &&
             carview::resolve_driver_wheel_hand_lift(true, true, false) == 0.0f,
         "FIESTA-4/PASSA: cockpit hands anchor directly on wheel rim without 3.2cm rearward pull-back");
  std::array<float, 3> lh{0.0f, 0.0f, 0.0f}, rh{0.0f, 0.0f, 0.0f};
  carview::apply_driver_hand_offsets(true, da, lh, rh);
  expect(std::fabs(lh[1] - 0.010f) < 1e-5f && std::fabs(lh[2] - 0.010f) < 1e-5f && std::fabs(rh[1] - 0.010f) < 1e-5f &&
             std::fabs(rh[2] - 0.010f) < 1e-5f,
         "FIESTA-5: cockpit LOD0 applies car-space (+Y,+0.01; -Z,+0.01) -> model-space (+0.01,+0.01)");
  std::array<float, 3> lh_ext{0.0f, 0.0f, 0.0f}, rh_ext{0.0f, 0.0f, 0.0f};
  carview::apply_driver_hand_offsets(false, da, lh_ext, rh_ext);
  expect(lh_ext[1] == 0.0f && lh_ext[2] == 0.0f, "NC-FIESTA-3: exterior view does not apply LOD0 hand offsets");

  // 4. Shader source contracts: dielectric misc + unclamped geom_spec_var_raw on plastic2 + FM3 v11 trim.
  const std::string rim_src = read_repo_text("apps/carview/shaders/car_families/car_rim_tyre_family.glsl");
  const std::string frag_src = read_repo_text("apps/carview/shaders/showroom_frag.glsl");
  const std::string cp_src = read_repo_text("apps/carview/shaders/car_families/car_cockpit_family.glsl");
  const std::string paint_src = read_repo_text("apps/carview/shaders/car_families/car_paint_family.glsl");
  const std::string bake_src = read_repo_text("apps/carview/render/showroom_bake_assembly.cpp");
  expect(rim_src.find("eval_car_misc_shading") != std::string::npos &&
             rim_src.find("t0.rgb : vec3(0.40)) * 0.30") == std::string::npos &&
             rim_src.find("eval_car_v11_trim_shading") != std::string::npos &&
             rim_src.find("mix(p2_paint, t0.rgb, t0.a)") != std::string::npos &&
             frag_src.find("eval_car_plastic2_shading(s, key, geom_spec_var_raw,") != std::string::npos,
         "SHADER-MISC-P2: dielectric misc, FM3 plastic2 mix(PaintColor*PaintScale,t0,a), and unclamped spec-AA");
  expect(frag_src.find("mix(0.70, 1.0, lit * sun_hemi)") != std::string::npos &&
             frag_src.find("max(lit, 0.10) * misc_occ") != std::string::npos &&
             frag_src.find("eval_car_cockpit_specular(klass, submat, in_cockpit_interior, n_geom, s.r, view, key, "
                           "direct_col,") != std::string::npos &&
             cp_src.find("highp float geom_spec_var_raw)") != std::string::npos &&
             paint_src.find("0.65 * clamp(v_prt_sh.x, 0.02, 1.0)") != std::string::npos,
         "PASSA-3: shaded <misc> 0.70 env/0.10 shadow, cockpit spec-AA, and carbon_fiber PRT occlusion");
  expect(cp_src.find("(!is_v11_cp && (submat == 15u || submat == 17u))") != std::string::npos &&
             cp_src.find("s.base *= gn_scale;") != std::string::npos &&
             bake_src.find("cockpit_real.count(\"a_pillar\") != 0u") != std::string::npos &&
             bake_src.find("d.lod_group = kLodGroupExteriorOnly;") != std::string::npos,
         "PASSA-5: FM3 gauge_needle bypasses v16 dark-gauge crush w/ GaugeEmissiveScale & hides dup body black_glass");
}

std::vector<uint8_t> build_synthetic_skinbin(bool inward_cw, bool include_nan_tri) {
  std::vector<uint8_t> b;
  auto push_be32 = [&](uint32_t v) {
    b.push_back(uint8_t(v >> 24)), b.push_back(uint8_t(v >> 16)), b.push_back(uint8_t(v >> 8)), b.push_back(uint8_t(v));
  };
  auto push_be16 = [&](uint16_t v) { b.push_back(uint8_t(v >> 8)), b.push_back(uint8_t(v)); };
  auto push_f32 = [&](float f) {
    uint32_t u = 0;
    std::memcpy(&u, &f, 4);
    push_be32(u);
  };
  const uint32_t vc = include_nan_tri ? 6u : 3u;
  const uint32_t ic = include_nan_tri ? 6u : 3u;
  push_be32(0u), push_be32(1u);  // magic, num_lods = 1
  for (int k = 0; k < 3; ++k) push_be32(0u);
  push_be32(ic), push_be32(0u);
  push_be32(0x04u), push_be32(vc), push_be32(4u);  // verts at 0x28
  auto emit_v = [&](float x, float y, float z, float ny) {
    push_f32(x), push_f32(y), push_f32(z), push_f32(0.0f), push_f32(ny), push_f32(0.0f);
    push_be16(0u), push_be16(0u);
    b.insert(b.end(), {5u, 0u, 255u, 0u, 0u, 0u, 0u, 0u});
  };
  emit_v(0.0f, 0.7f, 0.0f, 1.0f), emit_v(0.0f, 0.7f, 1.0f, 1.0f), emit_v(1.0f, 0.7f, 0.0f, 1.0f);
  if (include_nan_tri) {
    const float qnan = std::numeric_limits<float>::quiet_NaN();
    emit_v(qnan, qnan, qnan, 1.0f), emit_v(qnan, qnan, qnan, 1.0f), emit_v(qnan, qnan, qnan, 1.0f);
  }
  push_be32(ic);
  if (inward_cw) {
    push_be16(0u), push_be16(2u), push_be16(1u);
  } else {
    push_be16(0u), push_be16(1u), push_be16(2u);
  }
  if (include_nan_tri) push_be16(3u), push_be16(4u), push_be16(5u);
  return b;
}

void test_pass_a_skinbin_nan_and_fiesta_needle_units() {
  // 1. Item 1: parse_skinbin with NaN verts (repro of FH2 Driver01.skinbin under /fp:fast) preserves CCW winding.
  world::SpectatorMeshLod ccw_mesh{};
  const auto ccw_buf = build_synthetic_skinbin(/*inward_cw=*/false, /*include_nan_tri=*/true);
  expect(world::parse_skinbin(ccw_buf, ccw_mesh, 0) && ccw_mesh.indices.size() == 3u && ccw_mesh.indices[0] == 0u &&
             ccw_mesh.indices[1] == 1u && ccw_mesh.indices[2] == 2u,
         "PASSA-1: parse_skinbin skips NaN triangles and preserves outward CCW winding (no /fp:fast inversion)");
  // NC-PASSA-1: inward-CW mesh with NaN triangle MUST still flip to outward CCW {0, 1, 2}.
  world::SpectatorMeshLod cw_mesh{};
  const auto cw_buf = build_synthetic_skinbin(/*inward_cw=*/true, /*include_nan_tri=*/true);
  expect(world::parse_skinbin(cw_buf, cw_mesh, 0) && cw_mesh.indices.size() == 3u && cw_mesh.indices[0] == 0u &&
             cw_mesh.indices[1] == 1u && cw_mesh.indices[2] == 2u,
         "NC-PASSA-1: parse_skinbin still flips inward-CW triangles to outward CCW even when NaN verts exist");

  // 2. Item 5: FOR_Fiesta_09 <cockpit_gauge_needle><GaugeEmissiveScale value="5.000000"/> parser + NC.
  const char* kFiestaNeedleXml =
      "<ShaderSettings><cockpit_gauge_needle><GaugeEmissiveScale value=\"5.000000\"/></cockpit_gauge_needle>"
      "</ShaderSettings>";
  cars::CarShaderOverrides ov{};
  expect(cars::parse_car_shader_settings_xml(kFiestaNeedleXml, ov) && ov.has_gauge_needle_emissive_scale &&
             std::fabs(ov.gauge_needle_emissive_scale - 5.0f) < 1e-4f,
         "PASSA-5-XML: parses FOR_Fiesta_09 <cockpit_gauge_needle><GaugeEmissiveScale value=5.0/>");
  cars::CarShaderOverrides ov_nc{};
  expect(!cars::parse_car_shader_settings_xml("<ShaderSettings></ShaderSettings>", ov_nc) &&
             !ov_nc.has_gauge_needle_emissive_scale && std::fabs(ov_nc.gauge_needle_emissive_scale - 1.0f) < 1e-4f,
         "NC-PASSA-5-XML: empty ShaderSettings leaves gauge_needle_emissive_scale unset at default 1.0");
}

void test_bug1_cockpit_plastic_and_bug2_detail_glass_clear() {
  using cars::classify;
  using cars::bake::MaterialClass;
  using cars::bake::Role;
  // Bug 1B (#74): Cockpit "plastic" must route to kInterior (not exterior kOpaque) while exterior "plastic" stays kOpaque.
  expect(classify("plastic", false, Role::kCockpit) == MaterialClass::kInterior,
         "BUG1B: Role::kCockpit bare plastic routes to MaterialClass::kInterior");
  expect(classify("plastic", false, Role::kExterior) == MaterialClass::kOpaque &&
             classify("plastic", false, Role::kLod0) == MaterialClass::kOpaque,
         "BUG1B-NC: Role::kExterior/kLod0 bare plastic remains MaterialClass::kOpaque (preserves FM4 FER_F142_10 fix)");
  // Bug 2A (#75/#83): Retail detail_glass_clear.fxobj Pass 0 samples LightsSampler directly -> push.params[3] > 0.01.
  cars::CarShaderOverrides ov{};
  uint32_t flags = 0u;
  bool is_cover = false;
  carview::ShowroomPush push{};
  carview::configure_lamp_cover_draw("detail_glass_clear", "headlight_l", ov, flags, is_cover, push);
  expect(is_cover && push.params[3] >= 0.80f,
         "BUG2A: detail_glass_clear enables retail LightsSampler multiplicative path (push.params[3] >= 0.80)");

  // Bug 2A (#83): VIP_Viper_13 retail ShaderSettings.xml <plastic2><PaintScale=0.40> + <textured_reflector> + drlwhite.
  const char* kViperXml =
      "<ShaderSettings><plastic2><PaintScale value=\"0.400000\"/></plastic2>"
      "<textured_reflector><PaintScale value=\"0.280000\"/></textured_reflector></ShaderSettings>";
  cars::CarShaderOverrides vov{};
  expect(cars::parse_car_shader_settings_xml(kViperXml, vov) && vov.has_plastic2_paint_scale &&
             std::fabs(vov.plastic2_paint_scale - 0.40f) < 1e-4f && vov.has_textured_reflector_scale &&
             std::fabs(vov.textured_reflector_scale - 0.28f) < 1e-4f,
         "BUG2A-XML: parses per-car plastic2 and textured_reflector PaintScale overrides");
  cars::ShaderSettingsSet sh_set{};
  sh_set.has_plastic2_paint_scale = true;
  sh_set.plastic2_paint_scale = 0.75f;
  float submat = 0.0f;
  carview::ShowroomPush p2_push{};
  carview::configure_opaque_draw("plastic2", "hooda", vov, flags, submat, p2_push, &sh_set);
  expect(std::fabs(p2_push.tint[0] - 0.40f) < 1e-4f,
         "BUG2A-P2: per-car plastic2 PaintScale=0.40 overrides Shared Normal.xml 0.75");
  carview::ShowroomPush p2_def{};
  carview::configure_opaque_draw("plastic2", "hooda", ov, flags, submat, p2_def, &sh_set);
  expect(std::fabs(p2_def.tint[0] - 0.75f) < 1e-4f,
         "BUG2A-P2-NC: cars without plastic2 override fall back to Shared Normal.xml 0.75");
  float tr_sm = 0.0f, drl_sm = 0.0f;
  carview::ShowroomPush tr_push{}, drl_push{};
  carview::configure_lamp_draw("textured_reflector", ov, tr_sm, tr_push);
  carview::configure_lamp_draw("drlwhite", ov, drl_sm, drl_push);
  expect(
      tr_sm == 34.0f && std::fabs(tr_push.params[3] - 0.30f) < 1e-4f && drl_sm == 35.0f,
      "BUG2A-HL: textured_reflector->submat 34 (PaintScale=0.30) and drlwhite->submat 35 (LightsSampler.a LED mask)");
  std::string gl_lamp, sr_frag;
  const std::filesystem::path root = std::filesystem::path(__FILE__).parent_path().parent_path();
  expect(
      shift::core::read_text_file(root / "apps/carview/shaders/car_families/car_glass_lamp_family.glsl", gl_lamp) &&
          gl_lamp.find("is_v16_refl_or_drl && submat == 35u") != std::string::npos &&
          gl_lamp.find("draw_tint.rgb * em_mask") != std::string::npos &&
          gl_lamp.find("return s.base * (tr_ps * diffuse_light + 0.90 * tr_env) + s.emissive;") != std::string::npos &&
          shift::core::read_text_file(root / "apps/carview/shaders/showroom_frag.glsl", sr_frag) &&
          sr_frag.find("eval_car_v16_refl_drl_shading(") != std::string::npos,
      "BUG2A-GLSL: shaders_v16 [369]/[392] LightsSampler.rgb-tinted env and LightsSampler.a DRL LED mask wired");
  std::string ctx_src;
  const bool read_ctx =
      shift::core::read_text_file(root / "libs/forzatech_render/src/forzatech_render_context.cpp", ctx_src);
  const size_t pos_ui4 = read_ctx ? ctx_src.find("if (ctx->has_pending_ui4_stream)") : std::string::npos;
  const size_t pos_mode2 = read_ctx ? ctx_src.find("else if (frame->hud_only_diff_mode == 2u)") : std::string::npos;
  const size_t pos_tag =
      read_ctx ? ctx_src.find("build_and_push_nametags_only(*frame, target->width") : std::string::npos;
  expect(pos_ui4 != std::string::npos && pos_mode2 != std::string::npos && pos_tag != std::string::npos &&
             pos_ui4 < pos_tag && pos_tag < pos_mode2,
         "BUG2A-TAG: has_pending_ui4_stream nametags run BEFORE hud_only_diff_mode == 2u clear (Stage 4 FLYNT fix)");
  std::string vfs_bake_src;
  expect(shift::core::read_text_file(root / "apps/carview/titles/shared/vfs_carbin_bake.cpp", vfs_bake_src) &&
             vfs_bake_src.find("(s.lod == 0) ? own_ref(\"lights_s_lod0.xds\"") != std::string::npos,
         "BUG2A-LOD1-LIGHTS: vfs_carbin_bake selects lights.xds for LOD1+ lamp subsections instead of lights_lod0.xds");
}

}  // namespace

int main() {
  test_fm3_roads_shoulders_refl_and_barriers();
  test_fm3_per_ribbon_cubemap_and_shaders();
  test_fh2_trees_cockpit_lights_and_smashables();
  test_r7_dusk_beam_roll_cage_and_abs_tcs();
  test_fm3_r3c_fujimi_and_uitrack_contracts();
  test_fh2_r5c_motion_blur_re_parity();
  test_misc_plastic2_and_fiesta_contracts();
  test_pass_a_skinbin_nan_and_fiesta_needle_units();
  test_bug1_cockpit_plastic_and_bug2_detail_glass_clear();
  if (g_failures > 0) {
    std::fprintf(stderr, "wave_r5_r6_parity_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("wave_r5_r6_parity_tests: PASS\n");
  return 0;
}
