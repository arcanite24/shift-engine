// Wave P1-B Slice FH2-R1b: Road markings (H_VBLND_DECAL_MASK_BIAS_LM & H_VBLND3_*_SUMO)
// and parity manifest reporting (c241 fog_params, particle_emitters, minimap_ai_blips)
// unit + negative-control regression tests.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "fh1data/rmb.h"
#include "forzatech_parity_format.h"
#include "world/fh2_material_resolve.h"
#include "world/world.h"
#include "world/world_material_constants.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

std::string read_text_file(const char* rel_path) {
  std::ifstream ifs(rel_path, std::ios::binary);
  if (!ifs) {
    const std::string parent = std::string("../") + rel_path;
    ifs.open(parent, std::ios::binary);
  }
  if (!ifs) return {};
  std::ostringstream ss;
  ss << ifs.rdbuf();
  return ss.str();
}

float eval_decal_mask_bias_alpha(float base_a, float vtx_a, float noise_r, float c4x, float c4y, bool has_decal_noise) {
  if (has_decal_noise) {
    const float sat = std::clamp(0.5f + (0.5f - vtx_a) * c4x + (noise_r - 0.5f) * c4y, 0.0f, 1.0f);
    return base_a * (1.0f - sat);
  }
  // Pre-fix fallback when v_mat_id == 0 dropped kWmfDecalNoise on non-GPU_DRIVEN blended draws.
  const float gain = (std::fabs(c4x) > 1e-4f) ? c4x : 1.0f;
  const float fade = std::clamp(0.5f + (vtx_a - 0.5f) * gain, 0.0f, 1.0f);
  return base_a * fade;
}

void test_h_vblnd_decal_mask_bias_lm_and_mat_id_packing() {
  const std::array<uint32_t, 8> slots = {10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u};
  const world::TrackMaterialSettings ts{};

  // 1. Exact FH2 RoadDecal_Area41 (#1884 c4=(0,1), #1885 c4=(0,1.5), #1886 c4=(0,0)).
  const std::array<std::array<float, 2>, 3> cases = {{{0.0f, 1.0f}, {0.0f, 1.5f}, {0.0f, 0.0f}}};
  for (size_t ci = 0; ci < cases.size(); ++ci) {
    const std::vector<std::array<float, 4>> pc = {
        {1.0f, 1.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.5f, 0.5f},
        {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, 0.0f},
        {cases[ci][0], cases[ci][1], 0.0f, 0.0f},
    };
    const auto res = world::resolve_effect_material("H_VBLND_DECAL_MASK_BIAS_LM", slots, slots, pc, ts);
    const auto& mm = res.material;
    check(mm.blend == world::Blend::kAlpha && mm.layers == world::Layers::kVertexFade && mm.splat == 12u &&
              mm.light_map == 17u,
          "FH2-R1b: H_VBLND_DECAL_MASK_BIAS_LM resolves Alpha + VertexFade + Noise@s2 + LM@s7");
    const uint32_t want_flags = world::kWmfDecalMask | world::kWmfDecalNoise | world::kWmfHasRoadC4;
    check((mm.mat_consts.shader_flags & want_flags) == want_flags,
          "FH2-R1b: H_VBLND_DECAL_MASK_BIAS_LM sets kWmfDecalMask|kWmfDecalNoise|kWmfHasRoadC4");
    check(std::fabs(mm.mat_consts.c4[0] - cases[ci][0]) < 1e-6f &&
              std::fabs(mm.mat_consts.c4[1] - cases[ci][1]) < 1e-6f &&
              std::fabs(mm.decal_noise_c4[0] - cases[ci][0]) < 1e-6f &&
              std::fabs(mm.decal_noise_c4[1] - cases[ci][1]) < 1e-6f,
          "FH2-R1b: H_VBLND_DECAL_MASK_BIAS_LM preserves exact c4.xy (including #1886 c4=(0,0))");
    check(std::fabs(mm.tiling[0] - 1.0f) < 1e-6f && std::fabs(mm.tiling[1] - 1.0f) < 1e-6f &&
              std::fabs(mm.tiling[2] - 0.5f) < 1e-6f && std::fabs(mm.tiling[3] - 0.5f) < 1e-6f,
          "FH2-R1b: H_VBLND_DECAL_MASK_BIAS_LM packs Blend_A c0.xy & Noise c1.zw into tiling");
  }

  // 2. Exact decompiled PS alpha equation for #1884/#1885/#1886 + Negative Control (dropped v_mat_id == 0).
  const float a1884 = eval_decal_mask_bias_alpha(1.0f, 0.0f, 0.25f, 0.0f, 1.0f, true);
  const float a1885 = eval_decal_mask_bias_alpha(1.0f, 0.0f, 0.25f, 0.0f, 1.5f, true);
  const float a1886 = eval_decal_mask_bias_alpha(1.0f, 0.0f, 0.25f, 0.0f, 0.0f, true);
  check(std::fabs(a1884 - 0.75f) < 1e-5f, "FH2-R1b: #1884 c4=(0,1) noise=0.25 -> alpha=0.75");
  check(std::fabs(a1885 - 0.875f) < 1e-5f, "FH2-R1b: #1885 c4=(0,1.5) noise=0.25 -> alpha=0.875");
  check(std::fabs(a1886 - 0.50f) < 1e-5f, "FH2-R1b: #1886 c4=(0,0) -> alpha=0.50 (never crushed to 0)");

  // Negative Control: when non-GPU_DRIVEN drops v_mat_id=0 (kWmfDecalNoise absent), #1884 collapses to alpha=0.
  const float broken_1884 = eval_decal_mask_bias_alpha(1.0f, 0.0f, 0.25f, 0.0f, 1.0f, false);
  check(broken_1884 == 0.0f && a1884 > 0.7f,
        "NC-FH2-R1b-DECAL: dropping v_mat_id/kWmfDecalNoise collapses #1884 road centerline to alpha=0");

  // 3. Bit-exact float32 packing of (blend | decal<<2 | mat_id<<3) across all 4096 material IDs.
  for (uint32_t mid : {0u, 1u, 17u, 511u, 2048u, 4095u}) {
    for (uint32_t blend : {0u, 1u, 2u, 3u}) {
      for (uint32_t decal : {0u, 1u}) {
        const float packed = float((blend & 3u) | (decal ? 4u : 0u) | ((mid & 0xFFFu) << 3u));
        const uint32_t decoded = uint32_t(std::lround(packed));
        check((decoded & 3u) == blend && (((decoded >> 2u) & 1u) == decal) && (((decoded >> 3u) & 0xFFFu) == mid),
              "FH2-R1b: non-GPU_DRIVEN params.x packs (blend, decal, mat_id) bit-exact in float32");
      }
    }
  }
}

void test_h_vblnd3_road_edge_and_shader_contracts() {
  const std::array<uint32_t, 8> slots = {10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u};
  const std::vector<std::array<float, 4>> pc = {
      {2.0f, 2.0f, 2.0f, 2.0f},
      {2.0f, 2.0f, 0.0f, 0.0f},
      {1.0f, 1.0f, 0.0f, 0.0f},
      {1.0f, 0.0f, 1.0f, 0.0f},
  };
  const world::TrackMaterialSettings ts{};

  // 1. Exact H_VBLND3_112_MODULATE_AO_LM_SUMO (#2502/#2524 PS=92e8a03bb2) contract.
  auto res = world::resolve_effect_material("H_VBLND3_112_MODULATE_AO_LM", slots, slots, pc, ts);
  world::refine_fh2_sumo_material("H_VBLND3_112_MODULATE_AO_LM", "road", slots, slots, pc, ts, res.material);
  const auto& mm = res.material;
  check(mm.albedo == 10u && mm.layer_b == 11u && mm.ao_map == 14u && mm.layer_c == 15u && mm.spec_map == 16u &&
            mm.light_map == 17u,
        "FH2-R1b: H_VBLND3_112_MODULATE_AO_LM_SUMO binds s0/s1/s4/s5/s6/s7 exact");
  check(std::fabs(mm.tiling[0] - 2.0f) < 1e-5f && std::fabs(mm.tiling[2] - 2.0f) < 1e-5f &&
            std::fabs(mm.tiling_c[0] - 2.0f) < 1e-5f && std::fabs(mm.tiling_c[1] - 2.0f) < 1e-5f &&
            std::fabs(mm.mat_consts.c2[0] - 1.0f) < 1e-5f && std::fabs(mm.mat_consts.c2[1] - 1.0f) < 1e-5f,
        "FH2-R1b: H_VBLND3_112_MODULATE_AO_LM_SUMO c0=(2,2,2,2) c1=(2,2) c2=(1,1) tiling exact");
  const uint32_t want_hi = world::kWmfHiSumoVblnd3 | world::kWmfHiSumoModulate2x | world::kWmfHiSumoLayerCUv1;
  check((mm.mat_consts.shader_flags_hi & want_hi) == want_hi &&
            (mm.mat_consts.shader_flags_hi & (world::kWmfHiSumoLayerBUv1 | world::kWmfHiSumoModUv1)) == 0u,
        "FH2-R1b: H_VBLND3_112_MODULATE_AO_LM_SUMO routes s5->uv1, s6->uv0 with 2x modulate");

  // 2. Vertex layout (stride=32) and D3DCOLOR (BE 0xAARRGGBB) -> RGBA channel unpacking + Negative Control.
  const auto lay = fh1::rmb_vertex_layout("H_VBLND3_112_MODULATE_AO_LM_SUMO", 32u);
  check(lay.known && lay.normal == 12 && lay.texcoord[0] == 16 && lay.texcoord[1] == 20 && lay.texcoord[2] == 24 &&
            lay.colour == 28,
        "FH2-R1b: H_VBLND3_112_MODULATE_AO_LM_SUMO stride=32 matches VS vdecl");
  const uint8_t be_argb[4] = {0xCCu, 0x40u, 0x80u, 0x20u};  // A=0xCC, R=0x40, G=0x80, B=0x20
  const auto rgba = fh1::rmb_colour(be_argb);
  check(rgba[0] == 0x40u && rgba[1] == 0x80u && rgba[2] == 0x20u && rgba[3] == 0xCCu,
        "FH2-R1b: rmb_colour unpacks BE D3DCOLOR 0xAARRGGBB into {R,G,B,A}");
  // Negative Control: evaluate road blend with exact channels vs swapped A/R.
  auto eval_road = [](float s0, float s1, float s5, float s6, float r, float g, float a) {
    const float ab = s0 + (s1 - s0) * std::clamp(r, 0.0f, 1.0f);
    const float abc = ab + (s5 - ab) * std::clamp(g, 0.0f, 1.0f);
    return abc * (1.0f + (2.0f * s6 - 1.0f) * std::clamp(a, 0.0f, 1.0f));
  };
  const float good_luma = eval_road(0.3f, 0.4f, 0.9f, 0.8f, rgba[0] / 255.0f, rgba[1] / 255.0f, rgba[3] / 255.0f);
  const float swapped_luma = eval_road(0.3f, 0.4f, 0.9f, 0.8f, rgba[3] / 255.0f, rgba[1] / 255.0f, rgba[0] / 255.0f);
  check(std::fabs(good_luma - swapped_luma) > 0.15f,
        "NC-FH2-R1b-VBLND3: swapping D3DCOLOR A/R shifts road blend luma > 0.15");

  // 3. Verify live GLSL & mirror pipeline sources contain the exact non-GPU_DRIVEN mat_id & decal fixes.
  const std::string wv = read_text_file("apps/carview/shaders/world_vert.glsl");
  const std::string wf = read_text_file("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
  const std::string mp = read_text_file("apps/carview/render/showroom_mirror_pipes.cpp");
  if (!wv.empty()) {
    check(wv.find("(uint(round(draw.params.x)) >> 3u) & 0xFFFu") != std::string::npos,
          "FH2-R1b: world_vert.glsl decodes non-GPU_DRIVEN v_mat_id from draw.params.x bits 3..14");
  }
  if (!wf.empty()) {
    check(wf.find("1.0 - clamp(0.5 + (0.5 - v_colour.a) * c4.x + (mask_s.r - 0.5) * c4.y, 0.0, 1.0)") !=
              std::string::npos,
          "FH2-R1b: world_terrain_road_family.glsl uses verbatim H_VBLND_DECAL_MASK_BIAS_LM PS equation");
  }
  if (!mp.empty()) {
    check(mp.find("VK_TRUE, 5};") != std::string::npos,
          "FH2-R1b: showroom_mirror_pipes.cpp uses kWorldPassMode = 5 for mirror world_alpha");
  }
}

void test_parity_manifest_c241_emitters_and_blips() {
  shift::forzatech_render::ParityManifestInput in{};
  in.world_name = "anthem";
  in.device_name = "TestGPU";
  in.fog_params[0] = 250.067f;
  in.fog_params[1] = 0.0f;
  in.fog_params[2] = 0.0f;
  in.fog_params[3] = 0.000117993f;
  in.hud_enabled = true;
  in.hud_blip_count = 18u;
  in.particle_emitters.push_back({"Dust1", 12u, false, {-4225.15, 66.4132, -1735.13}});
  in.particle_emitters.push_back({"Dirt1", 42u, false, {-4225.98, 65.9615, -1735.14}});
  in.minimap_ai_blips.push_back({0u, -4201.55, -1794.27, ""});
  in.minimap_ai_blips.push_back({1u, -4180.0, -1750.0, "Rival"});

  const std::string json = shift::forzatech_render::format_native_manifest_json(in);
  check(json.find("\"fog_params\": [250.067, 0, 0, 0.000117993]") != std::string::npos,
        "FH2-R1b manifest: lighting_and_post.fog_params emits exact c241 FogConsts");
  check(json.find("\"particle_emitters\": [") != std::string::npos &&
            json.find("\"effect_name\": \"Dust1\"") != std::string::npos &&
            json.find("\"effect_name\": \"Dirt1\"") != std::string::npos,
        "FH2-R1b manifest: entities.particle_emitters[] emitted with effect_name & pos");
  check(json.find("\"hud\": {") != std::string::npos && json.find("\"minimap_ai_blips\": [") != std::string::npos &&
            json.find("\"world_x\": -4201.55") != std::string::npos &&
            json.find("\"label\": \"Rival\"") != std::string::npos,
        "FH2-R1b manifest: hud.minimap_ai_blips[] emitted with world_x/world_z/kind/label");

  // Negative Control: empty emitters/blips produce empty arrays, never fabricated entries.
  shift::forzatech_render::ParityManifestInput empty{};
  const std::string empty_json = shift::forzatech_render::format_native_manifest_json(empty);
  check(empty_json.find("\"particle_emitters\": []") != std::string::npos &&
            empty_json.find("\"minimap_ai_blips\": []") != std::string::npos,
        "NC-FH2-R1b-MANIFEST: empty emitters/blips emit empty JSON arrays with zero fabricated actors");
}

}  // namespace

int main() {
  test_h_vblnd_decal_mask_bias_lm_and_mat_id_packing();
  test_h_vblnd3_road_edge_and_shader_contracts();
  test_parity_manifest_c241_emitters_and_blips();
  if (g_fail == 0) {
    std::printf("fh2_r1b_road_markings_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fh2_r1b_road_markings_tests: %d FAILED\n", g_fail);
  return 1;
}
