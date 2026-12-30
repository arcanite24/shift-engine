// Wave P1-C Slice FM3-R3 + P0 car_streamer eviction-forget regression & negative-control tests.
// Verifies retail FM3 gamma-space tonemap (#390 §0), emblem/paint/glass/showroom-road (#390 §1a-1d),
// Fujimi crosswalk/road/yellow-centerline (#390 §2e-2g), minimap AI blip draw order (#366),
// and AsyncCarStreamer::forget / forget_all (#399).
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

#include "cars/bake.h"
#include "fh1data/placements.h"
#include "fh1data/rmb.h"
#include "fm3_cockpit_flag_checks.h"
#include "fm3_material_resolve.h"
#include "fm3_r4e_ocean_water_checks.h"
#include "forzatech_car_streamer.h"
#include "forzatech_post_sync.h"
#include "render/showroom_studio_lighting.h"
#include "render/world_markers_overlay.h"
#include "renderer.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/vfs/vfs.h"
#include "showroom_car_material.h"
#include "showroom_internal.h"
#include "titles/shared/vfs_carbin_bake.h"
#include "world/world.h"
#include "world/world_backend.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

std::string read_repo_file(const char* rel_path) {
  const std::string full = std::string(SHIFT_SOURCE_DIR) + "/" + rel_path;
  std::ifstream in(full, std::ios::binary);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

bool near(float a, float b, float eps = 1e-4f) {
  return std::fabs(a - b) <= eps;
}
void test_fm3_gamma_space_post_contract() {
  world::CircuitTrackLighting tl{};
  tl.parsed = true;
  tl.bloom_cutoff = 1.25f;
  tl.bloom_scale = 0.80f;

  carview::PostSettings fm3_ps{}, fm4_ps{};
  shift::forzatech_render::apply_circuit_filmic_post(tl, 1.0f, fm3_ps, true);
  shift::forzatech_render::apply_circuit_filmic_post(tl, 1.0f, fm4_ps, false);
  check(fm3_ps.output_no_gamma_sqrt && near(fm3_ps.bloom_lower_grad, 0.0f) && near(fm3_ps.bloom_upper_grad, 1.0f) &&
            near(fm3_ps.exposure, 1.0f) && near(fm3_ps.contrast, 1.0f) && near(fm3_ps.desaturate, 1.0f),
        "FM3 post sets output_no_gamma_sqrt, bloom_lower_grad=0/upper=1, exposure=1, neutral contrast/desat");
  const carview::PostSettings default_ps{};
  check(near(default_ps.bloom_lower_grad, 1.0f) && !fm4_ps.output_no_gamma_sqrt && near(fm4_ps.exposure, 0.94f) &&
            near(fm4_ps.bloom_lower_grad, 0.0f),
        "FM3-R3d NC: default bloom_lower_grad=1 & non-FM3 circuit keeps Hable + sqrt transfer");

  const std::string post_frag = read_repo_file("apps/carview/shaders/post.frag");
  const std::string rpost = read_repo_file("apps/carview/renderer_post.cpp");
  const std::string bdown = read_repo_file("apps/carview/shaders/bloom_down.frag");
  check(post_frag.find("bool no_gamma_sqrt = (flags & 16u) != 0u;") != std::string::npos &&
            post_frag.find("t = clamp(c_lin * inv_r, vec3(0.0), vec3(1.0));") != std::string::npos &&
            post_frag.find("lum_in <= 0.85") == std::string::npos &&
            post_frag.find("vec3 disp = no_gamma_sqrt ? clamp(t, vec3(0.0), vec3(1.0)) : sqrt(max(t, vec3(0.0)));") !=
                std::string::npos &&
            rpost.find("s.output_no_gamma_sqrt ? 16u : 0u") != std::string::npos,
        "FM3 post.frag & renderer_post.cpp preserve retail gamma-space ToneMap contract");
  // FM3-R4D: bloom_down.frag must use FM3 adapted inv_r (shader_1C3A492133B71AF9) when (flags & 16u) != 0,
  // never FH1's exp2(ev_curve + p.def.w) which turned AmalfiGP chase bloom into 4.0x whiteout.
  auto eval_fm3_bloom_scale = [](const carview::PostSettings& s, float raw_l) {
    const float t =
        std::clamp((raw_l * 255.0f - s.exp_keys[0]) / std::max(s.exp_keys[1] - s.exp_keys[0], 1e-3f), 0.0f, 1.0f);
    const float wp = std::clamp((s.exp_keys[2] + t * (s.exp_keys[3] - s.exp_keys[2])) / 255.0f, 0.25f, 4.0f);
    const float bp = std::clamp(s.exp_ev[0] + t * (s.exp_ev[1] - s.exp_ev[0]), -0.5f, wp - 0.05f);
    return s.exposure / std::max(wp - bp, 0.05f);
  };
  world::CircuitTrackLighting amalfi{}, ui{};
  amalfi.parsed = ui.parsed = true;
  amalfi.tone_map_white_point = 300.0f, amalfi.tone_map_dark_white_point = 130.0f;
  amalfi.track_lum_min = 60.0f, amalfi.track_lum_max = 145.0f;
  amalfi.track_cockpit_lum_min = 30.0f, amalfi.track_cockpit_lum_max = 124.0f, amalfi.bloom_cutoff = 1.80f;
  ui.tone_map_white_point = 275.0f, ui.tone_map_dark_white_point = 165.0f;
  ui.track_lum_min = 69.0f, ui.track_lum_max = 125.0f, ui.bloom_cutoff = 2.442f;
  carview::PostSettings am_ch{}, am_cp{}, ui_ps{};
  shift::forzatech_render::apply_circuit_filmic_post(amalfi, 1.0f, am_ch, true, false);
  shift::forzatech_render::apply_circuit_filmic_post(amalfi, 1.0f, am_cp, true, true);
  shift::forzatech_render::apply_circuit_filmic_post(ui, 1.0f, ui_ps, true, false);
  const float ch_sc = eval_fm3_bloom_scale(am_ch, 0.60f), cp_sc = eval_fm3_bloom_scale(am_cp, 0.38f);
  const float ui_sc = eval_fm3_bloom_scale(ui_ps, 0.35f);
  check(near(ch_sc, 0.85f, 1e-3f) && (0.85f * ch_sc < am_ch.bloom_cutoff) && cp_sc > ch_sc && cp_sc < 1.10f &&
            (1.10f * ui_sc < ui_ps.bloom_cutoff),
        "FM3-R4D: AmalfiGP chase (0.85x), cockpit (~1.02x), and UITrack stay below false-bloom cutoff");
  check(bdown.find("if ((flags & 16u) != 0u)") != std::string::npos &&
            bdown.find("return p.def.w / max(wp - bp, 0.05);") != std::string::npos &&
            bdown.find("return exp2(ev_total);") != std::string::npos && bdown.find("pow(") == std::string::npos,
        "FM3-R4D NC: bloom_down.frag guards (flags & 16u), keeps FH1 exp2 path, and has zero pow()");
}
void test_fm3_emblem_paint_glass_contracts() {
  using cars::bake::MaterialClass;
  using cars::bake::Role;
  // Retail FM3 Ford oval emblem uses BLEND0=SRC_ALPHA/INV_SRC_ALPHA (transparent=true) yet must
  // classify as kOpaque (submat=26u) so baseSampler binds nodamage_lod0.xds, never kGlass.
  check(cars::classify("emblem", /*transparent=*/true, Role::kExterior) == MaterialClass::kOpaque,
        "emblem (transparent=true) classifies as kOpaque (binds nodamage_lod0.xds)");
  check(cars::classify("emblem_lod0", /*transparent=*/true, Role::kExterior) == MaterialClass::kOpaque,
        "emblem_lod0 (transparent=true) classifies as kOpaque");
  // Negative control: real transparent window must remain kGlass.
  check(cars::classify("window", /*transparent=*/true, Role::kExterior) == MaterialClass::kGlass,
        "NC: transparent window still classifies as kGlass");

  uint32_t flags = 0u;
  float submat_id = 0.0f;
  carview::ShowroomPush push{};
  cars::CarShaderOverrides ov{};
  carview::configure_opaque_draw("emblem", "body_lod0", ov, flags, submat_id, push, nullptr);
  check(near(submat_id, 26.0f) && (flags & carview::kFlagCutout) != 0u,
        "emblem draw configures submat_id=26 and kFlagCutout for alphaTest>=0.0627");

  const std::string rim_glsl = read_repo_file("apps/carview/shaders/car_families/car_rim_tyre_family.glsl");
  check(rim_glsl.find("(t0.rgb * 256.0) / (1.0 + t0.a * 255.0)") != std::string::npos &&
            rim_glsl.find("t0.a < 0.0627") != std::string::npos,
        "car_rim_tyre_family.glsl un-premultiplies emblem baseSampler and applies alphaTest>=0.0627");

  const std::string paint_glsl = read_repo_file("apps/carview/shaders/car_families/car_paint_family.glsl");
  check(paint_glsl.find("encode_srgb(paint_col)") != std::string::npos &&
            paint_glsl.find("mix(v11_paint_col * v11_ps, texel, t0.a)") != std::string::npos,
        "car_paint_family.glsl evaluates FM3 gamma PaintColor * PaintScale(0.60) before atlas blend");

  const std::string glass_glsl = read_repo_file("apps/carview/shaders/car_families/car_glass_lamp_family.glsl");
  check(glass_glsl.find("s.base = vec3(0.10);") != std::string::npos &&
            glass_glsl.find("clamp(pow(omv_g, 1.5), 0.15, 1.0)") != std::string::npos &&
            glass_glsl.find("3.5 * float(safe_spec_pow(") != std::string::npos,
        "car_glass_lamp_family.glsl implements FM3 window GlassColor=0.10, FresnelMin=0.15, SpecAmt=3.5/50");
  check(glass_glsl.find("clamp(max(0.40, pow(omv_g, 1.5)), 0.40, 1.0)") == std::string::npos,
        "NC: stale milky FresnelMin=0.40 removed from FM3 window glass");
}

void test_fm3_roads_crosswalk_centerline_contracts() {
  world::TrackMaterialSettings ts{};
  ts.road_specular_scale = 0.6f;
  ts.road_glossiness = 24.0f;

  // 1. Fujimi crosswalk RDDET_DIFF_OPAC_2 (#605): alpha=t.a (kWmfHiFm3RoadOpac) + UV *= c0.xy (2, 1).
  {
    world::MeshMaterial mm{};
    mm.albedo = 10u;
    mm.layers = world::Layers::kSplat;  // stale pre-state must be cleared
    mm.layer_b = 11u;
    world::WorldVisualBatch batch{};
    const std::array<uint32_t, 8> slots{10u,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        70u};
    const std::vector<std::array<float, 4>> pc{{2.0f, 1.0f, 1.0f, 0.2f}, {10.0f, 0.0f, 0.0f, 0.0f}};
    world::refine_fm3_material_and_batch("RDDET_DIFF_OPAC_2", "crosswalk", slots, pc, ts, false, mm, batch);
    check(mm.blend == world::Blend::kAlpha && (mm.mat_consts.shader_flags_hi & world::kWmfHiFm3RoadOpac) != 0u,
          "RDDET_DIFF_OPAC_2 sets Blend::kAlpha + kWmfHiFm3RoadOpac");
    check(near(mm.tiling[0], 2.0f) && near(mm.tiling[1], 1.0f), "RDDET_DIFF_OPAC_2 applies c0.xy=(2,1) UV scale");
    check(mm.layers == world::Layers::kOne && mm.layer_b == world::kNoTexture,
          "RDDET_DIFF_OPAC_2 clears stale multi-layer splat state");
  }

  // 2. Fujimi yellow centerline RDLINE_BLND_DIFF_OPAC_2 (#607): binds s1 BC4 wear mask + c0/c1 + kWmfHiFm3RdlineBlnd.
  {
    world::MeshMaterial mm{};
    mm.albedo = 20u;
    world::WorldVisualBatch batch{};
    const std::array<uint32_t, 8> slots{
        20u, 21u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, 70u};
    const std::vector<std::array<float, 4>> pc{{0.15686f, 0.15686f, 0.15686f, 1.0f}, {1.0f, 1.0f, 0.80f, 0.80f}};
    world::refine_fm3_material_and_batch("RDLINE_BLND_DIFF_OPAC_2", "centerline", slots, pc, ts, false, mm, batch);
    check(mm.blend == world::Blend::kAlpha && mm.spec_map == 21u && (mm.is_road & world::kRoadModulate) != 0u,
          "RDLINE_BLND_DIFF_OPAC_2 binds s1 Road_AlphaSampler into spec_map");
    check((mm.mat_consts.shader_flags_hi & (world::kWmfHiFm3RoadOpac | world::kWmfHiFm3RdlineBlnd)) ==
              (world::kWmfHiFm3RoadOpac | world::kWmfHiFm3RdlineBlnd),
          "RDLINE_BLND_DIFF_OPAC_2 sets kWmfHiFm3RoadOpac | kWmfHiFm3RdlineBlnd");
    check(near(mm.mat_consts.c0[0], 0.15686f) && near(mm.mat_consts.c1[2], 0.80f),
          "RDLINE_BLND_DIFF_OPAC_2 preserves c0=(0.157) and c1.z=(0.80)");
    check(world::resolve_fm3_uv1_slot("RDLINE_BLND_DIFF_OPAC_2", mm.mat_consts.shader_flags, 2, 1, 2, 2,
                                      mm.mat_consts.shader_flags_hi) == 1,
          "RDLINE_BLND_DIFF_OPAC_2 routes s1 Road_AlphaSampler to TEXCOORD1 on 3-TC meshes");
  }

  // 3. Fujimi racing ROAD_BLND_DIFF_SPEC_3 (#359) vs Showroom UI_ROAD_BLND_DIFF_SPEC_3 (#211).
  {
    world::MeshMaterial mm_race{};
    mm_race.albedo = 30u;
    mm_race.layers = world::Layers::kSplat;
    mm_race.layer_b = 31u;
    world::WorldVisualBatch b_race{};
    const std::array<uint32_t, 8> slots{
        30u, 31u, 32u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, 70u};
    const std::vector<std::array<float, 4>> pc{
        {0.5f, 7.0f, 0.3f, 0.0f}, {0.31765f, 0.31765f, 0.31765f, 1.0f}, {0.18824f, 0.18824f, 0.18824f, 1.0f}};
    world::refine_fm3_material_and_batch("ROAD_BLND_DIFF_SPEC_3", "road", slots, pc, ts, false, mm_race, b_race);
    check(mm_race.layers == world::Layers::kOne && mm_race.layer_b == world::kNoTexture,
          "ROAD_BLND_DIFF_SPEC_3 clears stale layer_b so s1.rgb never bleeds green");
    check(mm_race.spec_map == 31u && mm_race.splat == 32u && near(mm_race.mat_consts.c4[0], 0.0f),
          "ROAD_BLND_DIFF_SPEC_3 binds s1/s2 and keeps c4.x=0 (racing)");

    world::MeshMaterial mm_ui{};
    mm_ui.albedo = 30u;
    world::WorldVisualBatch b_ui{};
    world::refine_fm3_material_and_batch("UI_ROAD_BLND_DIFF_SPEC_3", "ui_road", slots, pc, ts, false, mm_ui, b_ui);
    check(near(mm_ui.mat_consts.c4[0], 1.0f), "UI_ROAD_BLND_DIFF_SPEC_3 tags c4.x=1 (showroom N.L multiply)");
  }

  const std::string road_glsl = read_repo_file("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
  check(road_glsl.find("texture(splat_map, world_xz * bb_sc_y).a") != std::string::npos &&
            road_glsl.find("(1.0 - (1.0 - bb_a) * skid_a) * (1.0 - (1.0 - bb_g) * skid_a)") != std::string::npos,
        "world_terrain_road_family.glsl evaluates racing ROAD_BLND_DIFF_SPEC_3 dual-UV .a/.g mask equation");
  check(road_glsl.find("colour *= clamp(dot(n, sun), 0.0, 1.0);") != std::string::npos,
        "world_terrain_road_family.glsl applies UI_ROAD_BLND_DIFF_SPEC_3 final dot(perturbedN, sunDir)");
  const size_t opac_alpha_pos = road_glsl.find("} else if ((wmf_hi & kWmfHiFm3RoadOpac) != 0u || is_fm3) {");
  const size_t rd_alpha_pos = road_glsl.rfind("} else if ((flags & kFlagRoad) != 0u) {");
  check(opac_alpha_pos != std::string::npos && rd_alpha_pos != std::string::npos && opac_alpha_pos < rd_alpha_pos,
        "world_terrain_road_family.glsl checks kWmfHiFm3RoadOpac||is_fm3 alpha=t.a BEFORE FH1 kFlagRoad fade");
  check(road_glsl.find("(blend == kAlpha && !is_fm3 && (wmf_hi & kWmfHiFm3RoadOpac) == 0u)") != std::string::npos,
        "world_terrain_road_family.glsl guards road_edge_fade with !is_fm3 so FM3 crosswalks never fade by v_colour.b");

  // FM3-R3b: MaterialKey deduplication includes shader_flags_hi and effect_family_id so RDDET_DIFF_OPAC_2
  // cannot collide with road/surface batches lacking kWmfHiFm3RoadOpac.
  const std::string wbrs = read_repo_file("apps/carview/titles/shared/world_backend_render_source.cpp");
  check(wbrs.find("mc.shader_flags_hi") != std::string::npos && wbrs.find("mc.effect_family_id") != std::string::npos,
        "FM3-R3b: MaterialKey includes shader_flags_hi and effect_family_id to prevent RDDET dedup collision");

  // FM3-R3b: FM3 UITrack showroom routes through gamma-space apply_circuit_filmic_post (output_no_gamma_sqrt=true)
  // BEFORE apply_studio_interior_post (preventing double gamma lift on sky/mountains/glass).
  const std::string rctx = read_repo_file("libs/forzatech_render/src/forzatech_render_context.cpp");
  const size_t fm3_branch = rctx.find("if (game_id == \"fm3\")");
  const size_t studio_branch = rctx.find("apply_studio_interior_post(*st");
  check(fm3_branch != std::string::npos && studio_branch != std::string::npos && fm3_branch < studio_branch,
        "FM3-R3b: forzatech_render_context routes FM3 showroom through gamma-space circuit post before studio post");
  // Negative control: non-FM3 studio post still leaves output_no_gamma_sqrt false.
  carview::StudioInteriorLighting studio{};
  carview::PostSettings ps_studio{};
  ps_studio.output_no_gamma_sqrt = false;
  carview::apply_studio_interior_post(studio, 0.0, ps_studio);
  check(!ps_studio.output_no_gamma_sqrt, "FM3-R3b NC: non-FM3 studio interior post preserves linear output path");
}

void test_fh2_r2_sumo_marker_sdf_pins() {
  // Exact retail Sumo_Marker SDF smoothstep(0.375, 0.625, sdf) & distance bounds (19m < dist < 2048m).
  check(near(carview::sumo_marker_sdf_smoothstep(0.375f), 0.0f) &&
            near(carview::sumo_marker_sdf_smoothstep(0.500f), 0.5f) &&
            near(carview::sumo_marker_sdf_smoothstep(0.625f), 1.0f),
        "FH2-R2: sumo_marker_sdf_smoothstep matches cubic Hermite smoothstep(0.375, 0.625, sdf)");
  check(carview::sumo_marker_distance_scale(18.5f) < 0.0f && carview::sumo_marker_distance_scale(2048.5f) < 0.0f,
        "FH2-R2 NC: sumo_marker_distance_scale culls markers <= 19m and >= 2048m");
  check(near(carview::sumo_marker_distance_scale(500.0f), 0.1f, 1e-4f),
        "FH2-R2: sumo_marker_distance_scale computes saturate(dist * 0.0002)");

  std::vector<carview::WorldMarkerGpuPose> markers;
  carview::WorldMarkerGpuPose hub{};
  hub.pos = {150.0, 10.0, 0.0};
  hub.stem_height_m = 42.0f;
  hub.kind = 1u;  // Festival Hub pink (H)
  hub.is_active = 1u;
  markers.push_back(hub);

  std::vector<carview::WorldVertex> verts;
  carview::append_world_marker_pins(markers, {0.5f, 0.5f, 0.5f}, 0.0, 0.0, {0.0f, 10.0f, 0.0f}, verts);
  check(verts.size() >= 100u && (verts.size() % 3u) == 0u,
        "FH2-R2: append_world_marker_pins emits triangulated billboard pin + stem + H glyph at 150m");

  // Negative controls: too close (< 19m), too far (> 2048m), and inactive marker emit 0 vertices.
  std::vector<carview::WorldVertex> culled;
  markers[0].pos = {10.0, 10.0, 0.0};
  carview::append_world_marker_pins(markers, {0.5f, 0.5f, 0.5f}, 0.0, 0.0, {0.0f, 10.0f, 0.0f}, culled);
  markers[0].pos = {2500.0, 10.0, 0.0};
  carview::append_world_marker_pins(markers, {0.5f, 0.5f, 0.5f}, 0.0, 0.0, {0.0f, 10.0f, 0.0f}, culled);
  markers[0].pos = {150.0, 10.0, 0.0};
  markers[0].is_active = 0u;
  carview::append_world_marker_pins(markers, {0.5f, 0.5f, 0.5f}, 0.0, 0.0, {0.0f, 10.0f, 0.0f}, culled);
  check(culled.empty(), "FH2-R2 NC: markers outside (19m, 2048m) or inactive emit 0 vertices");
}

void test_fm3_minimap_ai_blip_order() {
  const std::string hud_fm3 = read_repo_file("libs/forzatech_render/src/forzatech_hud_fm3.cpp");
  const size_t arrow_pos = hud_fm3.find("rgba(30, 236, 30, 255)");
  const size_t dot_pos = hud_fm3.find("draw_ai_dot(dx, dy, is_leader, col)");
  check(arrow_pos != std::string::npos && dot_pos != std::string::npos && arrow_pos < dot_pos,
        "forzatech_hud_fm3.cpp draws compact green player arrow BEFORE outlined AI opponent blips");
}

void test_fm3_r3d_fujimi_shoulder_contracts() {
  world::TrackMaterialSettings ts{};
  ts.road_specular_scale = 0.2f;
  ts.road_glossiness = 60.0f;

  // 1. Fujimi RDEDG_BLND_DIFF_SPEC_LOW_3: s0=Blend_A (world.xz*c1.x), s1=Blend_B (TC0*c1.yz), s2=Blend_Value (TC2).
  {
    world::MeshMaterial mm{};
    mm.albedo = 100u;
    world::WorldVisualBatch batch{};
    const std::array<uint32_t, 8> slots{
        100u, 101u, 102u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, 107u};
    const std::vector<std::array<float, 4>> pc{
        {0.1922f, 0.1922f, 0.1922f, 1.0f}, {1.0f, 3.0f, 3.0f, 0.2f}, {0.8314f, 0.8314f, 0.8314f, 1.0f}};
    world::refine_fm3_material_and_batch("RDEDG_BLND_DIFF_SPEC_LOW_3", "shldr_fuji", slots, pc, ts, false, mm, batch);
    check(mm.anim_flag == 7u && near(mm.tiling[0], 0.8f) && near(mm.tiling[1], 0.8f),
          "FM3-R3d: RDEDG_BLND_DIFF_SPEC_LOW_3 sets anim_flag=7 and world.xz scale c1.x/1.25");
    check(mm.spec_map == 101u && mm.splat == 102u && (mm.mat_consts.shader_flags_hi & world::kWmfHiFm3RdedgLow3) != 0u,
          "FM3-R3d: RDEDG_BLND_DIFF_SPEC_LOW_3 binds s1 Blend_B, s2 Blend_Value, and kWmfHiFm3RdedgLow3");
    check(world::resolve_fm3_world_road_uv1_slot(mm.mat_consts, 1) == 0,
          "FM3-R3d: RDEDG_BLND_DIFF_SPEC_LOW_3 routes v_uv1 to TEXCOORD0 for Blend_B");
    batch.mat_consts = mm.mat_consts;
    std::array<std::array<float, 4>, 8> atlas{};
    for (auto& a : atlas) a = {1.0f, 1.0f, 0.0f, 0.0f};
    atlas[7] = {0.5f, 0.5f, 0.25f, 0.25f};
    atlas[2] = {0.25f, 0.25f, 0.50f, 0.10f};
    world::apply_fm3_shldr_blend_uv_remap(slots, atlas, mm, 7u, batch);
    check(near(batch.mat_consts.c4[0], 0.5f) && near(batch.mat_consts.c4[2], 0.375f) &&
              near(batch.mat_consts.c4[3], -0.025f),
          "FM3-R3d: RDEDG_BLND_DIFF_SPEC_LOW_3 remaps s2 Blend_Value atlas rect from v_uv2 into c4");
    // Negative control: plain ROAD_BLND_2 must NOT route v_uv1 to TEXCOORD0 or set kWmfHiFm3RdedgLow3.
    world::MeshMaterial mm_nc{};
    mm_nc.albedo = 100u;
    world::WorldVisualBatch b_nc{};
    world::refine_fm3_material_and_batch("ROAD_BLND_2", "road", slots, pc, ts, false, mm_nc, b_nc);
    check((mm_nc.mat_consts.shader_flags_hi & world::kWmfHiFm3RdedgLow3) == 0u &&
              world::resolve_fm3_world_road_uv1_slot(mm_nc.mat_consts, 1) == 1,
          "FM3-R3d NC: ROAD_BLND_2 keeps v_uv1 on last_texcoord and does not set kWmfHiFm3RdedgLow3");
  }

  // 2. Fujimi SHLDR_DIFF_SPEC_1: c0.xy UV tiling + c0.z gain.
  {
    world::MeshMaterial mm{};
    mm.albedo = 110u;
    world::WorldVisualBatch batch{};
    const std::array<uint32_t, 8> slots{110u,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        117u};
    const std::vector<std::array<float, 4>> pc{{5.0f, 5.0f, 0.85f, 0.2f}};
    world::refine_fm3_material_and_batch("SHLDR_DIFF_SPEC_1", "brick", slots, pc, ts, false, mm, batch);
    check(near(mm.tiling[0], 5.0f) && near(mm.tiling[1], 5.0f) && near(mm.mat_consts.c0[2], 0.85f) &&
              (mm.mat_consts.shader_flags_hi & world::kWmfHiFm3ShldrDiffSpec1) != 0u,
          "FM3-R3d: SHLDR_DIFF_SPEC_1 applies c0.xy=(5,5) tiling and kWmfHiFm3ShldrDiffSpec1");
  }
}

void test_fm3_r3d_uitrack_wall_and_road_contracts() {
  world::TrackMaterialSettings ts{};
  ts.road_specular_scale = 0.2f;
  ts.road_glossiness = 60.0f;

  // 3. UITrack UI_RDEDG_BLND_DIFF_SPEC_BUMP_4: s0=Road, s1=Skids, s2=Shoulder, s3=BumpBlend.
  {
    world::MeshMaterial mm{};
    mm.albedo = 120u;
    world::WorldVisualBatch batch{};
    const std::array<uint32_t, 8> slots{120u, 121u, 122u, 123u, world::kNoTexture, world::kNoTexture, world::kNoTexture,
                                        127u};
    const std::vector<std::array<float, 4>> pc{{0.8f, 5.0f, 5.0f, 1.5f},
                                               {0.2941f, 0.2902f, 0.2902f, 1.0f},
                                               {0.2039f, 0.2039f, 0.2039f, 1.0f},
                                               {10.0f, 12.0f, 0.3f, 3.5f}};
    world::refine_fm3_material_and_batch("UI_RDEDG_BLND_DIFF_SPEC_BUMP_4", "dirtblend", slots, pc, ts, false, mm,
                                         batch);
    check(mm.layers == world::Layers::kSplat && mm.anim_flag == 0u && mm.spec_map == 121u && mm.layer_b == 122u &&
              mm.splat == 123u && (mm.mat_consts.shader_flags_hi & world::kWmfHiFm3RdedgBump4) != 0u,
          "FM3-R3d: UI_RDEDG_BLND_DIFF_SPEC_BUMP_4 binds s1/s2/s3 and sets kWmfHiFm3RdedgBump4");
    check(near(mm.tiling[2], 5.0f) && near(mm.tiling[3], 5.0f) &&
              world::resolve_fm3_uv1_slot("UI_RDEDG_BLND_DIFF_SPEC_BUMP_4", mm.mat_consts.shader_flags, 2, 1, 2, 2,
                                          mm.mat_consts.shader_flags_hi) == 1,
          "FM3-R3d: UI_RDEDG_BLND_DIFF_SPEC_BUMP_4 tiles Shoulder by c0.yz and routes BumpBlend.ra to TEXCOORD1");
  }

  // 4. UITrack RDLINE_BLND_SPEC_OPAC_3 (c1.xy = 3.9 x 150.0) & SHLDR_BLND_SPEC_VCLR_MIX_3 + UI_BARR_*.
  {
    world::MeshMaterial mm_rl{};
    mm_rl.albedo = 130u;
    world::WorldVisualBatch b_rl{};
    const std::array<uint32_t, 8> slots_rl{
        130u, 131u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture,
        137u};
    const std::vector<std::array<float, 4>> pc_rl{
        {0.1569f, 0.1569f, 0.1569f, 1.0f}, {3.9f, 150.0f, 0.8f, 0.4f}, {1.0f, 1.0f, 60.0f, 0.0f}};
    world::refine_fm3_material_and_batch("RDLINE_BLND_SPEC_OPAC_3", "rdline", slots_rl, pc_rl, ts, false, mm_rl, b_rl);
    check(near(mm_rl.tiling[0], 3.9f) && near(mm_rl.tiling[1], 150.0f),
          "FM3-R3d: RDLINE_BLND_SPEC_OPAC_3 applies c1.xy=(3.9, 150.0) without 64.0 cap truncation");

    const auto sh_lay = fh1::rmb_vertex_layout("SHLDR_BLND_SPEC_VCLR_MIX_3", 28);
    check(sh_lay.colour == 16 && sh_lay.texcoord[0] == 20 && sh_lay.texcoord[2] == 24,
          "FM3-R3d: SHLDR_BLND_SPEC_VCLR_MIX_3 28B layout maps COLOR0@16, TC0@20, TC2@24");
    const auto ov_lay = fh1::rmb_vertex_layout("UI_BARR_SHAD_DIFF_SPEC_NORM_OVRLY_NOLM_2", 36);
    check(ov_lay.texcoord[0] == 20 && ov_lay.texcoord[1] == 16 && ov_lay.colour == 24 && ov_lay.tangent == 28,
          "FM3-R3d: UI_BARR_SHAD_DIFF_SPEC_NORM_OVRLY_NOLM_2 36B layout swaps TC0@20 / TC1@16");

    world::MeshMaterial mm_b_nolm{}, mm_b_lm{};
    mm_b_nolm.albedo = mm_b_lm.albedo = 140u;
    world::WorldVisualBatch b1{}, b2{};
    const std::array<uint32_t, 8> slots_b{
        140u, 141u, 142u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, 147u};
    const std::vector<std::array<float, 4>> pc_b{{2.0f, 3.0f, 0.35f, 5.0f}, {1.0f, 1.0f, 0.0f, 0.0f}};
    world::refine_fm3_material_and_batch("UI_BARR_SHAD_DIFF_SPEC_NORM_NOLM_2", "wall", slots_b, pc_b, ts, false,
                                         mm_b_nolm, b1);
    world::refine_fm3_material_and_batch("UI_BARR_SHAD_DIFF_SPEC_NORM_2", "wall", slots_b, pc_b, ts, false, mm_b_lm,
                                         b2);
    check(near(mm_b_nolm.tiling[0], 2.0f) && near(mm_b_nolm.tiling[1], 3.0f) &&
              (mm_b_nolm.mat_consts.shader_flags_hi & world::kWmfHiFm3BarrWrapSun) != 0u,
          "FM3-R3d: UI_BARR_SHAD_DIFF_SPEC_NORM_NOLM_2 applies c0.xy tiling and sets kWmfHiFm3BarrWrapSun");
    check((mm_b_lm.mat_consts.shader_flags_hi & world::kWmfHiFm3BarrWrapSun) == 0u,
          "FM3-R3d NC: lightmapped UI_BARR_SHAD_DIFF_SPEC_NORM_2 does not set kWmfHiFm3BarrWrapSun");
  }

  // 5. Shader & shadow-pass contracts.
  const std::string road_glsl = read_repo_file("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
  check(road_glsl.find("texture(splat_map, world_xz * bb_sc_w).g") != std::string::npos,
        "FM3-R3d: UI_ROAD_BLND_DIFF_SPEC_3 samples BumpBlend.g at world_xz * c0.w (not c0.z)");
  check(road_glsl.find("kWmfHiFm3RdedgLow3") != std::string::npos &&
            road_glsl.find("kWmfHiFm3RdedgBump4") != std::string::npos &&
            road_glsl.find("kWmfHiFm3ShldrVclrMix3") != std::string::npos &&
            road_glsl.find("kWmfHiFm3BarrWrapSun") != std::string::npos,
        "FM3-R3d: world_terrain_road_family.glsl implements all 4 new FM3-R3d shader families");
  const std::string vert_glsl = read_repo_file("apps/carview/shaders/world_vert.glsl");
  check(vert_glsl.find("v_tree_rel = ((flags & kFlagRoad) != 0u && (flags & kFlagBillboard) == 0u) ? in_pos") !=
            std::string::npos,
        "FM3-R3d: world_vert.glsl forwards world-space in_pos via v_tree_rel for road shaders");
  const std::string sh_cpp = read_repo_file("apps/carview/showroom_shadows.cpp");
  check(sh_cpp.find("const bool fm3_cars_only = (frame_.fog_params[3] < -0.5f);") != std::string::npos &&
            sh_cpp.find("if (!fm3_cars_only && !hub_room_active_)") != std::string::npos,
        "FM3-R3d: showroom_shadows.cpp skips FM3 static world/tree CSM casters (retail car-only shadows)");
}

void test_fm3_r3e_foliage_and_tonemap_contracts() {
  // 1. FM3 foliage/grass cutout vertex layouts (20B no-normal & 24B _FADE normal@20).
  const auto tc_lay = fh1::rmb_vertex_layout("TREECARD_DIFF_OPAC_2_2SD", 20);
  check(tc_lay.normal == -1 && tc_lay.texcoord[0] == 12 && tc_lay.texcoord[2] == 16,
        "FM3-R3e: TREECARD_DIFF_OPAC_2_2SD 20B layout maps TC0@12, TC2@16 with no normal");
  const auto bush_lod = fh1::rmb_vertex_layout("BUSH_DIFF_OPAC_2_2SD_LOD", 20);
  check(bush_lod.normal == -1 && bush_lod.texcoord[0] == 12 && bush_lod.texcoord[2] == 16,
        "FM3-R3e: BUSH_DIFF_OPAC_2_2SD_LOD 20B layout maps TC0@12, TC2@16");
  const auto grass_lay = fh1::rmb_vertex_layout("GRASS_DIFF_OPAC_2_2SD", 20);
  check(grass_lay.normal == -1 && grass_lay.texcoord[0] == 12 && grass_lay.texcoord[2] == 16,
        "FM3-R3e: GRASS_DIFF_OPAC_2_2SD 20B layout maps TC0@12, TC2@16");
  const auto tree_fade = fh1::rmb_vertex_layout("TREE_DIFF_OPAC_2_2SD_FADE", 24);
  check(tree_fade.texcoord[0] == 12 && tree_fade.texcoord[2] == 16 && tree_fade.normal == 20,
        "FM3-R3e: TREE_DIFF_OPAC_2_2SD_FADE 24B layout maps TC0@12, TC2@16, NORMAL0@20");
  const auto bush_fade = fh1::rmb_vertex_layout("BUSH_DIFF_OPAC_2_2SD_FADE", 24);
  check(bush_fade.texcoord[0] == 12 && bush_fade.texcoord[2] == 16 && bush_fade.normal == 20,
        "FM3-R3e: BUSH_DIFF_OPAC_2_2SD_FADE 24B layout maps TC0@12, TC2@16, NORMAL0@20");
  // Negative control: opaque 20B DIFF_1 must still keep NORMAL0@12, TC0@16.
  const auto diff_nc = fh1::rmb_vertex_layout("DIFF_1", 20);
  check(diff_nc.normal == 12 && diff_nc.texcoord[0] == 16 && diff_nc.texcoord[2] == -1,
        "FM3-R3e NC: 20B DIFF_1 retains NORMAL0@12, TC0@16");

  // 2. FM3 foliage material resolve clears FH1 kAnimTreeSway / kWmfTreeLeafFlutter and applies c0.xy tiling.
  world::TrackMaterialSettings ts{};
  world::MeshMaterial mm_tf{};
  mm_tf.albedo = 200u;
  mm_tf.anim_flag = 4u;
  mm_tf.mat_consts.shader_flags = world::kWmfTreeLeafFlutter;
  world::WorldVisualBatch b_tf{};
  const std::array<uint32_t, 8> slots_tf{200u,
                                         world::kNoTexture,
                                         world::kNoTexture,
                                         world::kNoTexture,
                                         world::kNoTexture,
                                         world::kNoTexture,
                                         world::kNoTexture,
                                         207u};
  const std::vector<std::array<float, 4>> pc_tf{{2.0f, 3.0f, 1.0f, 0.0f}};
  world::refine_fm3_material_and_batch("TREE_DIFF_OPAC_2_2SD_FADE", "pine", slots_tf, pc_tf, ts, false, mm_tf, b_tf);
  check(mm_tf.blend == world::Blend::kCoverage && mm_tf.anim_flag == 0u &&
            (mm_tf.mat_consts.shader_flags & world::kWmfTreeLeafFlutter) == 0u && near(mm_tf.tiling[0], 2.0f) &&
            near(mm_tf.tiling[1], 3.0f),
        "FM3-R3e: TREE_DIFF_OPAC_2_2SD_FADE clears FH1 wind-sway and applies c0.xy=(2,3)");

  // 3. Retail FM3 TrackSettings.xml DarkCurve/LightCurve + TrackLumLimits parsing & auto-exposure packing.
  const char* kFujimiXml =
      "<TrackSettings><ToneMappingLevels LightCurveBlackPoint=\"0.0\" LightCurveGamma=\"1.0\" "
      "LightCurveWhitePoint=\"296.6\" DarkCurveBlackPoint=\"0.0\" DarkCurveGamma=\"1.0\" "
      "DarkCurveWhitePoint=\"154.0\"/><TrackLumLimits min=\"60.0\" max=\"120.0\"/>"
      "<ToneMapeDelay val=\"0.015\"/></TrackSettings>";
  world::CircuitTrackLighting tl{};
  check(world::parse_track_settings_xml(kFujimiXml, tl) && near(tl.tone_map_white_point, 296.6f, 1e-2f) &&
            near(tl.tone_map_dark_white_point, 154.0f, 1e-2f) && near(tl.track_lum_min, 60.0f, 1e-2f) &&
            near(tl.track_lum_max, 120.0f, 1e-2f),
        "FM3-R3e: parse_track_settings_xml parses DarkCurveWhitePoint and TrackLumLimits");

  carview::PostSettings ps_fm3{};
  shift::forzatech_render::apply_circuit_filmic_post(tl, 1.0f, ps_fm3, /*is_fm3_gamma_space=*/true);
  check(ps_fm3.auto_exposure && near(ps_fm3.exp_keys[0], 60.0f) && near(ps_fm3.exp_keys[1], 120.0f) &&
            near(ps_fm3.exp_keys[2], 154.0f) && near(ps_fm3.exp_keys[3], 296.6f, 1e-2f),
        "FM3-R3e: apply_circuit_filmic_post enables auto_exposure and packs DarkCurve..LightCurve");

  // Negative control: when TrackLumLimits is absent, auto_exposure stays false (safe LightCurve fallback).
  world::CircuitTrackLighting tl_nolim{};
  tl_nolim.parsed = true;
  tl_nolim.tone_map_white_point = 275.0f;
  carview::PostSettings ps_nolim{};
  shift::forzatech_render::apply_circuit_filmic_post(tl_nolim, 1.0f, ps_nolim, /*is_fm3_gamma_space=*/true);
  check(!ps_nolim.auto_exposure && near(ps_nolim.white, 275.0f / 255.0f, 1e-3f),
        "FM3-R3e NC: missing TrackLumLimits keeps auto_exposure=false with LightCurveWhitePoint fallback");

  const std::string pvert = read_repo_file("apps/carview/shaders/post_composite.vert");
  check(pvert.find("mix(p.exp_keys.z, p.exp_keys.w, t_lum) / 255.0") != std::string::npos,
        "FM3-R3e: post_composite.vert interpolates DarkCurveWhitePoint..LightCurveWhitePoint by lum_adapt");
  const std::string rpost = read_repo_file("apps/carview/renderer_post.cpp");
  check(rpost.find("(!s.output_no_gamma_sqrt && detail::is_cockpit_camera_active(this))") != std::string::npos,
        "FM3-R3e: renderer_post.cpp guards FH1 cockpit_w band against FM3 output_no_gamma_sqrt");
}

void test_car_streamer_eviction_forget_regression() {
  shift::vfs::VirtualFileSystem vfs;
  shift::catalog::ForzaSqliteCatalog cat;

  shift::forzatech_render::AsyncCarStreamer streamer;
  streamer.start(&vfs, &cat, nullptr, "for_fiesta_09");
  streamer.enqueue("for_fiesta_09:hi", "FOR_Fiesta_09", false, true);
  streamer.enqueue("ai_civic_09:hi", "HON_Civic_09", false, false);
  check(streamer.is_tracked("for_fiesta_09:hi") && streamer.is_tracked("ai_civic_09:hi"),
        "AsyncCarStreamer tracks enqueued car keys");

  // Negative control: before forget(), key stays tracked (would drop re-enqueue after eviction).
  check(streamer.is_tracked("for_fiesta_09:hi"), "NC: key stays tracked until forget() is called");

  // Single-key LRU eviction forget(): allows immediate re-enqueue of victim key while preserving peers.
  streamer.forget("for_fiesta_09:hi");
  check(!streamer.is_tracked("for_fiesta_09:hi") && streamer.is_tracked("ai_civic_09:hi"),
        "AsyncCarStreamer::forget() clears evicted key without clearing other cached keys");

  // Full track-transition eviction forget_all(): clears all keys so player car re-bakes on next track.
  streamer.enqueue("for_fiesta_09:hi", "FOR_Fiesta_09", false, true);
  streamer.forget_all();
  check(!streamer.is_tracked("for_fiesta_09:hi") && !streamer.is_tracked("ai_civic_09:hi"),
        "AsyncCarStreamer::forget_all() clears all keys on track transition");
  streamer.stop();
}

void test_fm3_race_livery_resolution_and_negative_controls() {
  // 1. Always-run unit & structural contract checks for FM3 baked race liveries.
  const std::string bake_hdr = read_repo_file("libs/cars/include/cars/bake_format.h");
  check(bake_hdr.find("bool has_race_livery = false;") != std::string::npos,
        "FM3-R1B: CarInfo carries has_race_livery for VFS-baked race cars");
  const std::string vfs_bake = read_repo_file("apps/carview/titles/shared/vfs_carbin_bake.cpp");
  check(vfs_bake.find("info.has_race_livery = entry->race_livery;") != std::string::npos,
        "FM3-R1B: populate_car_info_defaults forwards catalog race_livery into CarInfo");
  const std::string sr_state = read_repo_file("apps/carview/showroom_car_state.cpp");
  check(sr_state.find("car_.car.has_race_livery") != std::string::npos,
        "FM3-R1B: Showroom sets kFlagRaceLivery and liveryBadge visibility from CarInfo::has_race_livery");
  const std::string paint_glsl = read_repo_file("apps/carview/shaders/car_families/car_paint_family.glsl");
  const size_t pos_inst = paint_glsl.find("car_instances[v_instance].lamp_rgb[0].rgb");
  const size_t pos_race = paint_glsl.find("if ((flags & kFlagRaceLivery) != 0u)");
  check(pos_inst != std::string::npos && pos_race != std::string::npos && pos_race > pos_inst,
        "FM3-R1B: kFlagRaceLivery overrides s.base after instanced AI paint_col fetch");

  // 2. Sentinel-color tolerance check: FM3 stock race cars carry 0xA6A3A2; minor float rounding from
  // guest CCarMaterial must still match swatch 0 (preserving kFlagRaceLivery), while a genuine repaint must not.
  cars::bake::CarInfo race_info{};
  race_info.has_race_livery = true;
  cars::bake::Colour stock_col{};
  stock_col.sequence = 1;
  stock_col.metallic = false;
  stock_col.rgb = 0xA6A3A2u;
  race_info.colours.push_back(stock_col);
  check(carview::vfs_oem_colour_index(race_info, {166.0f / 255.0f, 163.0f / 255.0f, 162.0f / 255.0f}) == 0u,
        "FM3-R1B: exact 0xA6A3A2 matches stock race-livery swatch 0");
  check(carview::vfs_oem_colour_index(race_info, {165.0f / 255.0f, 163.0f / 255.0f, 163.0f / 255.0f}) == 0u,
        "FM3-R1B: +/-1-channel rounded 0xA6A3A2 still matches stock swatch 0");
  check(carview::vfs_oem_colour_index(race_info, {0.95f, 0.05f, 0.05f}) == SIZE_MAX,
        "FM3-R1B NC: genuine player repaint (bright red) does NOT match 0xA6A3A2 sentinel");

  // 3. Mounted FM3 retail disc verification (Data_Car + Combo_Colors + VFS car bake).
  const std::filesystem::path fm3_disc("C:/Users/neri/code/cobalt-shift/.local/game/disc");
  const std::filesystem::path fm3_db = fm3_disc / "Media/db/gamedb.slt";
  if (std::filesystem::exists(fm3_db)) {
    shift::vfs::VirtualFileSystem vfs;
    std::string err;
    auto dm = shift::vfs::DirectoryMount::open(fm3_disc, &err);
    check(dm != nullptr, "FM3-R1B: open FM3 retail disc DirectoryMount");
    if (dm) vfs.mount(std::move(dm), shift::vfs::MountLayer::kBaseDisc);
    shift::catalog::ForzaSqliteCatalog cat;
    check(cat.open_file(fm3_db, "fm3", &err), "FM3-R1B: open FM3 gamedb.slt");

    const char* const kExpectedRace[] = {"ACU_66_ARX01b_08", "FER_12_333SP_98", "FER_30_333SP_98",
                                         "AST_007_DBR9_06",  "MIT_HKS_06",      "CHE_MonteCarloSSStockCar_07"};
    for (const char* media : kExpectedRace) {
      const auto* c = cat.find_car_by_media(media);
      check(c != nullptr && c->has_livery && c->race_livery,
            (std::string("FM3-R1B: baked race-livery car resolves race_livery=true: ") + media).c_str());
    }
    const char* const kNegativeControls[] = {"FOR_Fiesta_09", "POR_CarreraRS_73", "HON_NSXRGT_05",
                                             "HON_IntegraMugen_02", "KOE_CCGT_08"};
    for (const char* media : kNegativeControls) {
      const auto* c = cat.find_car_by_media(media);
      check(c != nullptr && !c->race_livery,
            (std::string("FM3-R1B NC: paintable street/OEM car stays race_livery=false: ") + media).c_str());
    }

    carview::VfsCarBakeBundle acu_bake{};
    check(carview::build_car_bake_from_vfs(vfs, cat, "ACU_66_ARX01b_08", "FOR_Fiesta_09", false, acu_bake, err),
          "FM3-R1B: VFS bake ACU_66_ARX01b_08 succeeds");
    check(acu_bake.car.car.has_livery && acu_bake.car.car.has_race_livery,
          "FM3-R1B: VFS bake sets has_livery & has_race_livery=true on ACU_66_ARX01b_08");

    carview::VfsCarBakeBundle fiesta_bake{};
    check(carview::build_car_bake_from_vfs(vfs, cat, "FOR_Fiesta_09", "FOR_Fiesta_09", false, fiesta_bake, err),
          "FM3-R1B NC: VFS bake FOR_Fiesta_09 succeeds");
    check(!fiesta_bake.car.car.has_livery && !fiesta_bake.car.car.has_race_livery,
          "FM3-R1B NC: VFS bake keeps has_livery & has_race_livery=false on FOR_Fiesta_09");
  }
}

void test_fm3_r4b_pvs_lightmap_and_cockpit_tonemap() {
  // 1. RC1: FM3 FPVS 0x18 placed instance lightmap_tex_idx at u32@6 (plus out-of-range negative control).
  auto build_synth_fm3_pvs = [](uint32_t lm_a, uint32_t lm_b) {
    std::vector<uint8_t> buf;
    auto push_be32 = [&](uint32_t v) {
      buf.push_back(uint8_t(v >> 24));
      buf.push_back(uint8_t(v >> 16));
      buf.push_back(uint8_t(v >> 8));
      buf.push_back(uint8_t(v));
    };
    auto push_be16 = [&](uint16_t v) {
      buf.push_back(uint8_t(v >> 8));
      buf.push_back(uint8_t(v));
    };
    buf.insert(buf.end(), {'F', 'P', 'V', 'S'});
    push_be32(24u);  // FM3 FPVS 0x18
    for (int i = 0; i < 6; ++i) push_be32(0u);
    push_be32(4u);  // n_tex = 4
    for (uint32_t k = 0; k < 4u; ++k) {
      push_be32(0x100u + k);
      push_be32(k);
      for (int f = 0; f < 4; ++f) push_be32(f < 2 ? 0x3F800000u : 0u);
      buf.push_back(0u);
      buf.push_back(0u);
      buf.push_back(0u);
      buf.push_back(0u);
    }
    push_be32(1u);  // n_shaders = 1
    const std::string sh = "shaders\\track\\diff_spec_1.fxobj";
    push_be32(uint32_t(sh.size()));
    buf.insert(buf.end(), sh.begin(), sh.end());
    push_be32(2u);  // n_inst = 2 (56B stride)
    auto push_inst = [&](uint16_t member, uint32_t lm_idx) {
      const size_t start = buf.size();
      push_be16(member);
      push_be16(0u);
      push_be16(0u);
      push_be32(lm_idx);  // u32@6 = per-instance lightmap_tex_idx
      buf.resize(start + 56u, 0u);
    };
    push_inst(10u, lm_a);
    push_inst(11u, lm_b);
    return buf;
  };
  {
    const auto pvs_bytes = build_synth_fm3_pvs(3u, 99u);
    fh1::PvsObjectTable ot{};
    std::string err;
    check(fh1::parse_object_table(pvs_bytes, ot, &err), "FM3-R4B RC1: parse synthetic FM3 FPVS 0x18");
    check(ot.fm3_instances.size() == 2u && ot.fm3_instances[0].lightmap_tex_idx == 3u,
          "FM3-R4B RC1: FM3 FPVS 0x18 preserves non-zero per-instance lightmap_tex_idx at u32@6");
    check(ot.fm3_instances.size() == 2u && ot.fm3_instances[1].lightmap_tex_idx == 0u,
          "FM3-R4B RC1 NC: out-of-range lightmap_tex_idx (>= n_tex) clamps cleanly to 0");
  }
  // 2. RC2: <TrackCockpitLumLimits> parsing & cockpit/exterior auto-exposure switching (AmalfiGP + NC).
  {
    const char* amalfi_xml =
        "<TrackSettings><ToneMappingLevels LightCurveWhitePoint=\"300.0\" DarkCurveWhitePoint=\"200.0\" "
        "LightCurveBlackPoint=\"5.0\" DarkCurveBlackPoint=\"0.0\" LightCurveGamma=\"1.0\" DarkCurveGamma=\"1.0\"/>"
        "<TrackLumLimits min=\"60.0\" max=\"145.0\"/><TrackCockpitLumLimits min=\"30.0\" max=\"124.0\"/>"
        "<ToneMapeDelay val=\"0.02\"/></TrackSettings>";
    world::CircuitTrackLighting tl{};
    tl.parsed = true;
    check(world::parse_fm3_tonemap_xml(amalfi_xml, tl) && near(tl.track_lum_min, 60.0f) &&
              near(tl.track_lum_max, 145.0f) && near(tl.track_cockpit_lum_min, 30.0f) &&
              near(tl.track_cockpit_lum_max, 124.0f),
          "FM3-R4B RC2: parse_fm3_tonemap_xml parses TrackLumLimits [60,145] & TrackCockpitLumLimits [30,124]");
    carview::PostSettings ps_ext{}, ps_cp{}, ps_fm4{};
    shift::forzatech_render::apply_circuit_filmic_post(tl, 1.0f, ps_ext, true, false);
    shift::forzatech_render::apply_circuit_filmic_post(tl, 1.0f, ps_cp, true, true);
    shift::forzatech_render::apply_circuit_filmic_post(tl, 1.0f, ps_fm4, false, true);
    check(near(ps_ext.exp_keys[0], 60.0f) && near(ps_ext.exp_keys[1], 145.0f),
          "FM3-R4B RC2: exterior chase selects TrackLumLimits [60,145]");
    check(near(ps_cp.exp_keys[0], 30.0f) && near(ps_cp.exp_keys[1], 124.0f),
          "FM3-R4B RC2: cockpit view selects TrackCockpitLumLimits [30,124]");
    check(!ps_fm4.auto_exposure, "FM3-R4B RC2 NC: non-FM3 (FM4/FH) post unaffected by FM3 cockpit limits");
  }
}

void test_fm3_r4b_amalfi_material_contracts() {
  // 3. RC3a: DIFF_SPEC_VERT_NOLM_1 stride-24 vertex layout + anim_flag=8 (vertex-lit V2Lightmap).
  const fh1::RmbVertexLayout vert_nolm_24 = fh1::rmb_vertex_layout("DIFF_SPEC_VERT_NOLM_1", 24u);
  check(vert_nolm_24.known && vert_nolm_24.normal == 12 && vert_nolm_24.texcoord[0] == 16 && vert_nolm_24.colour == 20,
        "FM3-R4B RC3: DIFF_SPEC_VERT_NOLM_1 (stride 24) maps normal@12, tc0@16, colour@20");
  {
    const std::array<uint32_t, 8> slots{10u,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture,
                                        world::kNoTexture};
    world::MeshMaterial mm{};
    mm.albedo = 10u;
    world::WorldVisualBatch batch{};
    world::refine_fm3_material_and_batch("DIFF_SPEC_VERT_NOLM_1", "mat", slots, {}, world::TrackMaterialSettings{},
                                         false, mm, batch);
    check(mm.anim_flag == 8u, "FM3-R4B RC3: DIFF_SPEC_VERT_NOLM_1 sets anim_flag=8 (kFlagVertexLit)");
  }

  // 3. RC3b: RDEDG_OVLY_BLND_DIFF_SPEC_3 uses 3-slot overlay splat (NOT road_blnd_2 multiplying c0.rgb!).
  {
    const std::array<uint32_t, 8> slots{
        10u, 11u, 12u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, 17u};
    const std::vector<std::array<float, 4>> pc{
        {1.5f, 1.5f, 0.0f, 0.0f},
        {2.0f, 2.0f, 0.0f, 0.0f},
        {1.0f, 1.0f, 0.0f, 0.0f},
    };
    world::MeshMaterial mm{};
    mm.albedo = 10u;
    world::WorldVisualBatch batch{};
    world::refine_fm3_material_and_batch("RDEDG_OVLY_BLND_DIFF_SPEC_3", "road_edge", slots, pc,
                                         world::TrackMaterialSettings{}, false, mm, batch);
    check(mm.layers == world::Layers::kSplat && mm.layer_b == 11u && mm.splat == 12u && mm.light_map == 17u,
          "FM3-R4B RC3: RDEDG_OVLY_BLND_DIFF_SPEC_3 binds Blend_A/B/Blend_Value as kSplat + Light_Map");
    check((mm.mat_consts.shader_flags & world::kWmfFm3RoadModulate) == 0u,
          "FM3-R4B RC3 NC: RDEDG_OVLY_BLND_DIFF_SPEC_3 must NOT fall into road_blnd_2 (zeros blue channel)");
  }

  fm3_test::verify_fm3_r4c_road_terr_contracts(check);
  {
    world::CircuitTrackLighting tl{};
    tl.parsed = tl.has_filmic_tone = tl.has_adaptive_exp = tl.has_cockpit_exp = true;
    tl.filmic_hable = {0.70f, 0.04f, 0.634f, 0.25f, 0.003f, 0.141f};
    tl.filmic_white = 1.0f, tl.filmic_exposure = 0.31f, tl.desaturate_amount = 0.85f;
    tl.exp_ext_ev = {1.25f, 0.0f, 0.012f, -0.30f}, tl.exp_cp_ev = {1.50f, 0.0f, 0.0f, -0.58f};
    carview::PostSettings pe{}, pc{};
    shift::forzatech_render::apply_circuit_filmic_post(tl, 1.0f, pe, false, false);
    shift::forzatech_render::apply_circuit_filmic_post(tl, 1.0f, pc, false, true);
    check(pe.auto_exposure && pc.auto_exposure && std::fabs(pe.hable[0] - 0.70f) < 1e-3f &&
              std::fabs(pe.white - 1.0f) < 1e-3f && std::fabs(pe.exp_ev[0] - 1.25f) < 1e-3f &&
              std::fabs(pc.exp_ev[0] - 1.50f) < 1e-3f && std::fabs(pc.exposure - 0.31f) < 1e-3f,
          "FM4-P3.2: apply_circuit_filmic_post applies retail <filmicTone> + adaptive/cockpit EV curves");
    cars::ShaderSettingsSet ss{};
    ss.cockpit_headliner_color = {0.24f, 0.24f, 0.24f};
    carview::ShowroomPush push{}, push_cloth{};
    float sm = 0.0f, sm_cloth = 0.0f;
    carview::configure_interior_draw("cockpit_headliner", cars::CarShaderOverrides{}, sm, push, &ss);
    carview::configure_interior_draw("cockpit_cloth", cars::CarShaderOverrides{}, sm_cloth, push_cloth, &ss);
    check(std::fabs(sm - 23.0f) < 0.01f && std::fabs(push.params[3] - 0.046665f) < 0.002f && push.params[3] < 0.08f &&
              std::fabs(push_cloth.params[3]) < 1e-6f,
          "FM4-P3.2 + NC: FM4 cockpit_headliner keeps submat 23 with params[3]=0.0467 linear (cloth stays 0.0)");
  }
}

}  // namespace
int main() {
  test_fm3_gamma_space_post_contract();
  test_fm3_emblem_paint_glass_contracts();
  test_fm3_roads_crosswalk_centerline_contracts();
  test_fm3_r3d_fujimi_shoulder_contracts();
  test_fm3_r3d_uitrack_wall_and_road_contracts();
  test_fm3_r3e_foliage_and_tonemap_contracts();
  test_fh2_r2_sumo_marker_sdf_pins();
  test_fm3_minimap_ai_blip_order();
  test_car_streamer_eviction_forget_regression();
  test_fm3_race_livery_resolution_and_negative_controls();
  test_fm3_r4b_pvs_lightmap_and_cockpit_tonemap();
  test_fm3_r4b_amalfi_material_contracts();
  fm3_test::verify_fm3_r4e_ocean_water_contracts(check);
  fm3_cockpit_flag_checks::run_all(check);
  if (g_fail == 0) {
    std::printf("fm3_r3_color_road_hud_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm3_r3_color_road_hud_tests: %d FAILED\n", g_fail);
  return 1;
}
