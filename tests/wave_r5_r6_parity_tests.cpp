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
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "cars/visual_setup.h"
#include "fm3_material_resolve.h"
#include "render/world_lights.h"
#include "shift/forzatech_render_api.h"
#include "shift/vfs/vfs.h"
#include "showroom.h"
#include "showroom_car_material.h"
#include "world/smashables.h"
#include "world/smashables_external.h"
#include "world/world.h"
#include "world/world_material_constants.h"

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

std::string read_repo_file(const char* rel_path) {
  const std::filesystem::path p = std::filesystem::path(SHIFT_SOURCE_DIR) / rel_path;
  std::ifstream in(p, std::ios::binary);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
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

  // 2. Shader source contracts for FM3 v11 paint/glass, sRGB road math, and Android aerial pit-lane.
  const std::string tr = read_repo_file("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
  const std::string cp = read_repo_file("apps/carview/shaders/car_families/car_paint_family.glsl");
  const std::string cg = read_repo_file("apps/carview/shaders/car_families/car_glass_lamp_family.glsl");
  expect(tr.find("(is_fm3 || !kMobileFast || eye_dist < 85.0)") != std::string::npos &&
             tr.find("fm3_lin_to_srgb") != std::string::npos && tr.find("kWmfFm3BarrOvrly") != std::string::npos,
         "world_terrain_road_family removes 85m mobile cutoff for FM3, uses sRGB constant space & BARR_OVRLY");
  expect(cp.find("frame.fog_params.w < -0.5 && klass == kPaint") != std::string::npos &&
             cp.find("p_fidx = 1.95;") != std::string::npos && cp.find("p_fidx = 2.95;") == std::string::npos,
         "car_paint_family implements gated FM3 v11 body/p0 clearcoat and retail Normal.xml carbon_fiber Fresnel 1.95");
  expect(cg.find("frame.fog_params.w < -0.5 && !cockpit_interior_glass") != std::string::npos &&
             cg.find("clamp(max(0.40, pow(omv_g, 1.5)), 0.40, 1.0)") != std::string::npos,
         "car_glass_lamp_family implements gated FM3 v11 window/p0 FresnelMin=0.40 & CubeScale=1.50");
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

  // 1. FH2 TREE_*_NOANIM 2-vector vertex constants + shadow receive flag; NC-R56-5 animated 7-vector tree.
  {
    const std::vector<std::array<float, 4>> vc2{{0.45f, 0.85f, 3.20f, 0.75f}, {1.60f, 6.50f, 0.0f, 0.0f}};
    const auto r_na =
        world::resolve_effect_material("TREE_DIFF_OPAC_DIRLIGHT_2_2SD_NOANIM", slots, slots, {}, ts, 0u, vc2);
    const auto& mc = r_na.material.mat_consts;
    expect(
        (mc.shader_flags & world::kWmfTreeNoAnimShadow) != 0u && (mc.shader_flags & world::kWmfTreeLeafFlutter) == 0u,
        "FH2 TREE_*_NOANIM sets kWmfTreeNoAnimShadow and leaves kWmfTreeLeafFlutter clear");
    expect(std::fabs(mc.c1[0] - 0.45f) < 1e-4f && std::fabs(mc.c1[1] - 0.85f) < 1e-4f &&
               std::fabs(mc.c1[2] - 3.20f) < 1e-4f && std::fabs(mc.c1[3] - 1.60f) < 1e-4f &&
               std::fabs(mc.c5[2] - 6.50f) < 1e-4f && std::fabs(mc.c5[3] - 0.75f) < 1e-4f,
           "FH2 TREE_*_NOANIM unpacks 2-vector canopy amb_w/sun_w/cy/ao_str/ao_y_scale/ao_radius accurately");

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
  }

  // 2. FH2 <cockpit_reflector> submat 31 + NC-R56-6 headliner stays submat 23.
  {
    cars::CarShaderOverrides ov{};
    carview::ShowroomPush push{};
    float sub_refl = 0.0f, sub_head = 0.0f;
    carview::configure_interior_draw("reflector", ov, sub_refl, push, nullptr);
    carview::configure_interior_draw("headliner", ov, sub_head, push, nullptr);
    expect(std::fabs(sub_refl - 31.0f) < 1e-4f,
           "FH2 cockpit reflector maps to dedicated submat 31 (Fresnel 3.50/0.20)");
    expect(std::fabs(sub_head - 23.0f) < 1e-4f, "NC-R56-6: cockpit headliner remains matte submat 23");
  }

  // 3. Reverse-lamp point light retired & cockpit wristband visible.
  const std::string lights_src = read_repo_file("apps/carview/showroom_lights.cpp");
  const std::string actors_src = read_repo_file("apps/carview/showroom_actors.cpp");
  expect(lights_src.find("lamp_vectors_.dynamic_lights_amount[1]") == std::string::npos,
         "showroom_lights retires synthetic 5.5m reverse-lamp point light");
  expect(actors_src.find("if (band_verts > 0 && !cockpit_camera_active_)") == std::string::npos &&
             actors_src.find("if (band_verts > 0)") != std::string::npos,
         "showroom_actors keeps DriverWristBand visible in cockpit view");

  // 4. Guest-authoritative smashables never draw synthetic brown box fallback + count unresolved explicitly.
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

  // 2. Zero-ABI-bump guest-authoritative roll cage (SHIFT_CAR_UPGRADE_ROLL_CAGE on ABI v25 ShiftCarState).
  static_assert(SHIFT_FORZATECH_RENDER_ABI_VERSION == 25u, "Round 7 must preserve Render ABI v25");
  static_assert(SHIFT_CAR_UPGRADE_ROLL_CAGE == 1u, "SHIFT_CAR_UPGRADE_ROLL_CAGE must be bit 0");
  static_assert(offsetof(ShiftCarState, car_upgrade_flags) == offsetof(ShiftCarState, has_stripe_override) + 1u,
                "car_upgrade_flags occupies byte 0 of former reserved_v12[2]");
  static_assert(offsetof(ShiftCarState, reserved_v12) == offsetof(ShiftCarState, car_upgrade_flags) + 1u,
                "reserved_v12 occupies byte 1 of former reserved_v12[2]");
  static_assert(offsetof(ShiftCarState, stripe_rgb) == offsetof(ShiftCarState, has_stripe_override) + 3u,
                "ShiftCarState::stripe_rgb offset unchanged (zero ABI bump)");
  cars::VisualSetup vis{};
  expect(!vis.show_roll_cage && !vis.active, "NC-R7-2: VisualSetup defaults show_roll_cage=false (stock cars hidden)");
  const std::string asm_src = read_repo_file("apps/carview/render/showroom_bake_assembly.cpp");
  const std::string brg_src = read_repo_file("libs/forzatech_render/src/forzatech_car_bridge.cpp");
  expect(asm_src.find("vis.show_roll_cage") != std::string::npos && asm_src.find("cagerace") != std::string::npos &&
             asm_src.find("options.visual.show_roll_cage") != std::string::npos,
         "R7: showroom_bake_assembly shows cagerace/rollcagerace in body, cockpit, and stand-ins when flagged");
  expect(brg_src.find("SHIFT_CAR_UPGRADE_ROLL_CAGE") != std::string::npos &&
             brg_src.find("\":cage\"") != std::string::npos &&
             brg_src.find("fit->second.upgrade_flags == upg") != std::string::npos,
         "R7: forzatech_car_bridge keys car asset & fast cache by SHIFT_CAR_UPGRADE_ROLL_CAGE");

  // 3. FH2 idle ABS/TCS neutral grey badges (never tinting yellow ABSOn.xds/TCS ON.xds).
  const std::string ret_src = read_repo_file("libs/forzatech_render/src/forzatech_hud_retail.cpp");
  expect(ret_src.find("sc.hide(on_n);") != std::string::npos &&
             ret_src.find("rgba(112, 112, 112, 225)") != std::string::npos &&
             ret_src.find("enabled && on_n >= 0") == std::string::npos,
         "NC-R7-3: FH2 idle ABS/TCS hides yellow Rectangle_ON and renders neutral-grey ABSOff/TCS_OFF");

  // 4. Exterior carbon_fiber (mirrorL, submat 0) must NOT enter cockpit 2.5x/4.0x SH boost & must scale full Schlick.
  const std::string sf_src = read_repo_file("apps/carview/shaders/showroom_frag.glsl");
  const std::string cp_src = read_repo_file("apps/carview/shaders/car_families/car_paint_family.glsl");
  expect(
      sf_src.find("(klass == kCarbon && submat == 25u)") != std::string::npos &&
          sf_src.find("klass == kGauge || klass == kCarbon ||") == std::string::npos &&
          cp_src.find("(F0_coat + (1.0 - F0_coat) * coat_fres_v) * p_fscl") != std::string::npos,
      "NC-R7-4: exterior carbon_fiber (mirrorL) stays out of cockpit SH boost and multiplies full Schlick by p_fscl");

  // 5. FM3 shaders_v11::body/p0 env dampener (0.552 * SHEnvMap 0.15..1.0 * shadow damp 0.45..1.0, never raw 1.50).
  expect(
      cp_src.find("float v11_env_damp = 0.552 * mix(0.15, 1.0, up_coat) * mix(0.45, 1.0, lit);") != std::string::npos &&
          cp_src.find("occ_refl * 1.50") == std::string::npos,
      "NC-R7-5: FM3 shaders_v11::body/p0 applies retail c255.y*sqrt(3)*SHEnvMap*StaticEnvLightmapDampner");

  // 6. FM3 TERR_BLND_SPEC_NORM_5 (AmalfiGP cliffs): binds s3=Blend_C, s4=NormalMap, c1.xyz tiling, TEXCOORD1 splat UV.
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

}  // namespace

int main() {
  test_fm3_roads_shoulders_refl_and_barriers();
  test_fm3_per_ribbon_cubemap_and_shaders();
  test_fh2_trees_cockpit_lights_and_smashables();
  test_r7_dusk_beam_roll_cage_and_abs_tcs();
  if (g_failures > 0) {
    std::fprintf(stderr, "wave_r5_r6_parity_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("wave_r5_r6_parity_tests: PASS\n");
  return 0;
}
