// Wave R2-1 structural parity & negative-control regression tests:
//   1. FH2 .pgeo long-header u16 route table tail parsing (n > 9) + kind-7 procedural tree survival
//      under CPVSManager hidden prototype OIDs (Sisteron oid=50948).
//   2. Render ABI v25 ShiftAuthLightingState -> TodState wiring (V2LightmapColor1/2, c222, c223/c224, L1 SH).
//   3. FM3 material resolution (Light_Map slot 7, CLR_0 tint, ROAD_BLND_*, TERR_*_VCLR, BARR_*_NOLM)
//      and vertex layout contracts (ROAD_BLND_DIFF_SPEC_3, TERR_BLND_SPEC_VCLR_MIX_3, BARR_*_NOLM).
//   4. FM3 UITrack/TrackSettings.xml <SHLighting>/<ToneMappingLevels> studio lighting + Fiesta cockpit_metal v11 audit.
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "fh1data/pgeo_header.h"
#include "fh1data/rmb.h"
#include "forzatech_auth_lighting.h"
#include "forzatech_content_mount.h"
#include "shift/forzatech_render_api.h"
#include "shift/vfs/vfs.h"
#include "world/world.h"
#include "world/world_backend.h"
#include "world/world_material_constants.h"

namespace world {
void refine_fm3_material_and_batch(std::string_view norm_eff, std::string_view sub_mat_lower,
                                   const std::array<uint32_t, 8>& file_slot_tokens,
                                   const std::vector<std::array<float, 4>>& pixel_constants,
                                   const TrackMaterialSettings& track_settings, bool is_sky_model, MeshMaterial& mm,
                                   WorldVisualBatch& batch);
}  // namespace world

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

std::string env_str(const char* name) {
  const char* v = std::getenv(name);
  return (v && *v) ? std::string(v) : std::string();
}

std::string read_repo_text(const char* rel) {
  const auto p = std::filesystem::path(SHIFT_SOURCE_DIR) / rel;
  std::ifstream ifs(p, std::ios::binary);
  if (!ifs) return {};
  std::ostringstream oss;
  oss << ifs.rdbuf();
  return oss.str();
}

void write_be16(std::vector<uint8_t>& buf, size_t off, uint16_t v) {
  buf[off] = uint8_t((v >> 8) & 0xFFu);
  buf[off + 1] = uint8_t(v & 0xFFu);
}

void write_be32(std::vector<uint8_t>& buf, size_t off, uint32_t v) {
  buf[off] = uint8_t((v >> 24) & 0xFFu);
  buf[off + 1] = uint8_t((v >> 16) & 0xFFu);
  buf[off + 2] = uint8_t((v >> 8) & 0xFFu);
  buf[off + 3] = uint8_t(v & 0xFFu);
}

void test_fh2_pgeo_long_header_n_gt_9() {
  // Synthetic FH2 0xAC .pgeo header with 14 u16 route IDs spanning past 0x98 (0x86 + 28 = 0xA2).
  const std::string tile_name = "Models_Test_MultiRoute_14";
  std::vector<uint8_t> d(0xACu + tile_name.size(), 0u);
  write_be32(d, 0x58u, 1u);
  d[0x84u] = 14u;
  for (uint16_t i = 0; i < 14u; ++i) write_be16(d, 0x86u + size_t(i) * 2u, uint16_t(100u + i));
  std::memcpy(d.data() + 0xACu, tile_name.data(), tile_name.size());

  size_t hdr_size = 0;
  bool has_routes = false;
  std::vector<uint8_t> routes_u8;
  std::vector<uint16_t> routes_u16;
  const bool ok =
      fh1::parse_pgeo_header_layout(d, uint32_t(tile_name.size()), hdr_size, has_routes, routes_u8, true, &routes_u16);
  check(ok && hdr_size == 0xACu && has_routes && routes_u16.size() == 14u,
        "FH2 0xAC header with n=14 u16 routes parses cleanly");
  check(routes_u16.size() == 14u && routes_u16[0] == 100u && routes_u16[13] == 113u,
        "FH2 0xAC header preserves all 14 u16 route IDs");

  // Negative control: corrupting a byte in the zero-padded tail [0x86 + 2*n .. 0xAC) rejects 0xAC layout.
  d[0xA8u] = 0xFFu;
  size_t bad_hdr = 0;
  bool bad_has_routes = false;
  std::vector<uint8_t> bad_u8;
  std::vector<uint16_t> bad_u16;
  const bool bad_ok =
      fh1::parse_pgeo_header_layout(d, uint32_t(tile_name.size()), bad_hdr, bad_has_routes, bad_u8, true, &bad_u16);
  check(!bad_ok || bad_hdr != 0xACu, "NC: non-zero byte in FH2 0xAC tail rejects long-header layout");
}

void test_abi_v25_auth_lighting_and_negative_control() {
  static_assert(SHIFT_FORZATECH_RENDER_ABI_VERSION >= 26u, "Render ABI must be >= v26");
  ShiftAuthLightingState src{};
  src.valid = 1u;
  src.sun_dir[0] = 0.5f;
  src.sun_dir[1] = 0.7f;
  src.sun_dir[2] = 0.5f;
  src.sun_color[0] = 1.6f;
  src.sun_color[1] = 1.4f;
  src.sun_color[2] = 1.1f;
  src.sun_color[3] = 20.0f;
  src.amb_color[0] = 0.35f;
  src.amb_color[1] = 0.40f;
  src.amb_color[2] = 0.45f;
  src.sky_color[0] = 0.5f;
  src.sky_color[1] = 0.6f;
  src.sky_color[2] = 0.8f;
  src.ground_color[0] = 0.2f;
  src.ground_color[1] = 0.2f;
  src.ground_color[2] = 0.2f;
  src.fog_consts[0] = 120.0f;
  src.fog_consts[1] = 0.0004f;
  src.fog_consts[2] = 0.0f;
  src.fog_consts[3] = 0.75f;
  src.fog_color[0] = 0.55f;
  src.fog_color[1] = 0.65f;
  src.fog_color[2] = 0.80f;
  src.v2_lightmap_col1[0] = 0.14f;
  src.v2_lightmap_col1[1] = 0.14f;
  src.v2_lightmap_col1[2] = 0.18f;
  src.v2_lightmap_col1[3] = 1.0f;
  src.v2_lightmap_col2[0] = 1.58f;
  src.v2_lightmap_col2[1] = 1.57f;
  src.v2_lightmap_col2[2] = 1.50f;
  src.v2_lightmap_col2[3] = 1.0f;
  src.sky_scale[0] = 1.35f;
  src.sky_scale[3] = 1.0f;
  src.road_spec_params1[0] = 0.12f;
  src.road_spec_params1[1] = 0.44f;
  src.road_spec_params1[2] = 0.05f;
  src.road_spec_params1[3] = 0.22f;
  src.road_spec_params2[0] = 18.0f;
  src.road_spec_params2[1] = 64.0f;
  src.road_spec_params2[2] = 0.20f;
  src.road_spec_params2[3] = 0.90f;
  src.time_gain[1] = 2.4f;
  src.time_gain[3] = 1.0f;
  src.sh_l1_r[0] = 0.85f;
  src.sh_l1_g[0] = 0.88f;
  src.sh_l1_b[0] = 0.95f;
  src.has_sh_l1 = 1u;

  world::SkyLightingSample sky{};
  world::TodState tod{};
  const bool ok = shift::forzatech_render::apply_circuit_guest_auth_lighting(src, sky, nullptr, tod);
  check(ok && tod.auth_lighting_active && tod.fog_linear_mode, "ABI v25 circuit auth lighting accepted");
  check(tod.v2_lightmap_col1[3] > 0.5f && std::fabs(tod.v2_lightmap_col1[0] - 0.14f) < 1e-4f,
        "v2_lightmap_col1 (c247) wired to TodState");
  check(tod.v2_lightmap_col2[3] > 0.5f && std::fabs(tod.v2_lightmap_col2[0] - 1.58f) < 1e-4f,
        "v2_lightmap_col2 (c248) wired to TodState");
  check(tod.fm3_sky_scale[3] > 0.5f && std::fabs(tod.fm3_sky_scale[0] - 1.35f) < 1e-4f &&
            std::fabs(tod.fm3_sky_scale[1] - 2.4f) < 1e-4f,
        "sky_scale (c222) and time_gain.y (c249.y) wired to TodState");
  check(std::fabs(tod.fm3_road_spec1[1] - 0.44f) < 1e-4f && std::fabs(tod.fm3_road_spec2[1] - 64.0f) < 1e-4f,
        "road_spec_params1/2 (c223/c224) wired to TodState");
  check(tod.has_auth_sh_l1 && std::fabs(tod.auth_sh_l1[2][0] - 0.95f) < 1e-4f, "L1 SH probe wired to TodState");

  // Negative control: invalid/zeroed has_sh_l1 and NaN sky_scale must not activate SH or sky override.
  ShiftAuthLightingState nc = src;
  nc.has_sh_l1 = 0u;
  nc.sky_scale[0] = std::nanf("");
  world::TodState nc_tod{};
  const bool nc_ok = shift::forzatech_render::apply_circuit_guest_auth_lighting(nc, sky, nullptr, nc_tod);
  check(nc_ok && !nc_tod.has_auth_sh_l1 && nc_tod.fm3_sky_scale[3] < 0.5f,
        "NC: unset has_sh_l1 and NaN sky_scale stay inactive");
}

void test_fm3_materials_and_rmb_layouts() {
  const std::array<uint32_t, 8> slots = {
      10u, 20u, 30u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, 77u,
  };
  world::TrackMaterialSettings ts{};

  // 1. DIFF_1 must bind slot 7 Light_Map; DIFF_SPEC_1_NOLM must NOT.
  world::MeshMaterial mm_diff{};
  world::WorldVisualBatch b_diff{};
  world::refine_fm3_material_and_batch("DIFF_1", "wall", slots, {}, ts, false, mm_diff, b_diff);
  check(mm_diff.light_map == 77u, "FM3 DIFF_1 binds slot 7 Light_Map");

  world::MeshMaterial mm_nolm{};
  world::WorldVisualBatch b_nolm{};
  world::refine_fm3_material_and_batch("DIFF_SPEC_1_NOLM", "prop", slots, {}, ts, false, mm_nolm, b_nolm);
  check(mm_nolm.light_map == world::kNoTexture, "NC: FM3 DIFF_SPEC_1_NOLM does not bind Light_Map");

  // 2. CLR_0 uses pixel_constants[0].rgb tint (never purple debug fallback).
  world::MeshMaterial mm_clr{};
  world::WorldVisualBatch b_clr{};
  world::refine_fm3_material_and_batch("CLR_0", "pta_blackwire", {}, {{0.08f, 0.08f, 0.09f, 1.0f}}, ts, false, mm_clr,
                                       b_clr);
  check(mm_clr.anim_flag == 6u && std::fabs(b_clr.tint_rgba[0] - 0.08f) < 1e-4f &&
            std::fabs(b_clr.tint_rgba[2] - 0.09f) < 1e-4f,
        "FM3 CLR_0 sets solid tint from pixel_constants[0]");

  // 3. ROAD_BLND_DIFF_SPEC_3 preserves exact c0/c1/c2, binds Light_Map, and uses world.xz * c0.x (anim_flag=7).
  world::MeshMaterial mm_rd3{};
  mm_rd3.albedo = 10u;
  world::WorldVisualBatch b_rd3{};
  const std::vector<std::array<float, 4>> rd3_pc = {
      {12.0f, 1.0f, 1.0f, 1.0f},
      {0.29f, 0.29f, 0.29f, 1.0f},
      {0.20f, 0.20f, 0.20f, 1.0f},
  };
  world::refine_fm3_material_and_batch("ROAD_BLND_DIFF_SPEC_3", "asphalt", slots, rd3_pc, ts, false, mm_rd3, b_rd3);
  check(mm_rd3.light_map == 77u && mm_rd3.anim_flag == 7u && std::fabs(mm_rd3.tiling[0] - 12.0f / 1.25f) < 1e-4f &&
            (mm_rd3.mat_consts.shader_flags & world::kWmfFm3RoadDiffSpec3) != 0u &&
            std::fabs(mm_rd3.mat_consts.c1[0] - 0.29f) < 1e-4f && std::fabs(mm_rd3.mat_consts.c2[0] - 0.20f) < 1e-4f,
        "FM3 ROAD_BLND_DIFF_SPEC_3 preserves retail c0/c1/c2, Light_Map, and world.xz * c0.x tiling");

  // 4. BARR_SHAD_DIFF_SPEC_NOLM_1 tags kFlagVertexLit (anim_flag=8) for V2Lightmap COLOR0 lerp.
  world::MeshMaterial mm_barr{};
  world::WorldVisualBatch b_barr{};
  world::refine_fm3_material_and_batch("BARR_SHAD_DIFF_SPEC_NOLM_1", "wall", slots, {}, ts, false, mm_barr, b_barr);
  check(mm_barr.anim_flag == 8u && mm_barr.light_map == world::kNoTexture,
        "FM3 BARR_SHAD_DIFF_SPEC_NOLM_1 sets anim_flag=8 (vertex-color V2Lightmap lerp)");

  // 5. Verified RMB vertex layouts from decompiled FM3 .fxobj VS vdecls.
  const auto l_rd3 = fh1::rmb_vertex_layout("ROAD_BLND_DIFF_SPEC_3", 32u);
  check(l_rd3.texcoord[0] == 16 && l_rd3.texcoord[1] == 20 && l_rd3.texcoord[2] == -1 && l_rd3.tangent == 24,
        "ROAD_BLND_DIFF_SPEC_3 stride-32 layout keeps tangent at 24 (not uv2)");
  const auto l_barr = fh1::rmb_vertex_layout("BARR_SHAD_DIFF_SPEC_NOLM_1", 24u);
  check(l_barr.texcoord[0] == 16 && l_barr.colour == 20, "BARR_SHAD_DIFF_SPEC_NOLM_1 stride-24 decodes COLOR0 at 20");
  const auto l_tmix = fh1::rmb_vertex_layout("TERR_BLND_SPEC_VCLR_MIX_3", 32u);
  check(l_tmix.colour == 16 && l_tmix.texcoord[0] == 20 && l_tmix.texcoord[1] == 28 && l_tmix.texcoord[2] == 24,
        "TERR_BLND_SPEC_VCLR_MIX_3 stride-32 matches retail VS vdecl");
}

void test_shader_and_studio_contracts() {
  const std::string world_frag = read_repo_text("apps/carview/shaders/world_frag.glsl");
  const std::string road_fam = read_repo_text("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
  const std::string cockpit_fam = read_repo_text("apps/carview/shaders/car_families/car_cockpit_family.glsl");
  const std::string show_frag = read_repo_text("apps/carview/shaders/showroom_frag.glsl");
  const std::string studio_src = read_repo_text("apps/carview/render/showroom_studio_lighting.cpp");
  const std::string streamer = read_repo_text("libs/world/src/open_world_async_streamer.cpp");

  check(world_frag.find("if (!is_fm3 && frame.track_light_color.w > 0.5)") != std::string::npos,
        "world_frag does not multiply FM3 sun_col by V2LightmapColor2");
  check(road_fam.find("kWmfFm3RoadDiffSpec3") != std::string::npos &&
            road_fam.find("frame.fm3_road_spec1") != std::string::npos &&
            road_fam.find("frame.fm3_sky_params") != std::string::npos,
        "world_terrain_road_family implements FM3 road/sky/V2Lightmap equations");
  check(cockpit_fam.find("is_v11_cp_mat ? 0.0 : 0.25") != std::string::npos &&
            cockpit_fam.find("spec_aa_power(is_v11_cp ? 40.0 : 95.0") != std::string::npos &&
            cockpit_fam.find("* 0.093") != std::string::npos &&
            (show_frag.find("submat == 5u && !is_v11_cp_env") != std::string::npos ||
             show_frag.find("submat == 5u && !(frame.fog_params.w < -0.5)") != std::string::npos),
        "FM3 v11 cockpit_metal disables CubeSampler reflection and uses retail Normal.xml specular");
  check(studio_src.find("<shlighting ") != std::string::npos &&
            studio_src.find("<tonemappinglevels ") != std::string::npos &&
            studio_src.find("<bloomcutoff ") != std::string::npos,
        "showroom_studio_lighting parses FM3 <SHLighting>, <ToneMappingLevels>, and <bloomCutoff>");
  check(streamer.find("if (!tile.has_routes && pvs_work.placed_items.size() > n0)") != std::string::npos,
        "open_world_async_streamer shields ungrouped kind-7 .pgeo trees from hidden prototype OIDs");
}

int test_mounted_corpora() {
  const std::string fh2_iso = env_str("SHIFT_FH2_ISO");
  const std::string fh2_tu = env_str("SHIFT_FH2_TU");
  std::string fm3_disc1 = env_str("SHIFT_FM3_DISC1");
  if (fm3_disc1.empty()) fm3_disc1 = env_str("SHIFT_FM3_ROOT");
  const std::string fm3_disc2 = env_str("SHIFT_FM3_DISC2");
  if ((fh2_iso.empty() || !std::filesystem::exists(fh2_iso)) &&
      (fm3_disc1.empty() || !std::filesystem::exists(fm3_disc1))) {
    return 77;
  }

  if (!fh2_iso.empty() && std::filesystem::exists(fh2_iso)) {
    shift::vfs::VirtualFileSystem vfs;
    std::string err;
    const std::filesystem::path iso_p(fh2_iso);
    const std::filesystem::path tu_p(fh2_tu);
    check(shift::forzatech_render::mount_forzatech_content(
              vfs, iso_p, (!fh2_tu.empty() && std::filesystem::exists(tu_p)) ? &tu_p : nullptr, nullptr, &err),
          "FH2 ISO+TU2 mount");
    world::OpenWorldBackend anthem;
    const auto manifest = world::make_fh2_anthem_manifest();
    check(anthem.open_from_vfs(vfs, manifest, -4248.97, -1737.87, 450.0, &err), "FH2 Anthem OpenWorldBackend opened");
    if (anthem.loaded()) {
      // Simulate live guest CPVSManager hidden_world_oids hiding the entire shared tree prototype block 50897..51035.
      auto hidden = std::make_shared<std::vector<uint32_t>>();
      for (uint32_t id = 50897u; id <= 51035u; ++id) hidden->push_back(id);
      anthem.set_guest_hidden_oids(hidden);
      (void)anthem.update_visual_stream(-4248.97, -1737.87, 450.0);
      size_t sisteron_3d_trees = 0;
      for (const auto& b : anthem.visual_batches()) {
        if (b.effect_name.find("TREE") != std::string::npos && !b.indices.empty()) ++sisteron_3d_trees;
      }
      std::printf("CORPUS FH2 Sisteron trees surviving hidden_oids[50897..51035]: %zu\n", sisteron_3d_trees);
      check(sisteron_3d_trees >= 10u,
            "FH2 Sisteron kind-7 3D roadside pine trees survive CPVSManager prototype hidden_world_oids");
    }
  }

  if (!fm3_disc1.empty() && std::filesystem::exists(fm3_disc1)) {
    shift::vfs::VirtualFileSystem vfs;
    std::string err;
    const std::filesystem::path d1_p(fm3_disc1);
    const std::filesystem::path d2_p(fm3_disc2);
    check(
        shift::forzatech_render::mount_forzatech_content(
            vfs, d1_p, nullptr, nullptr, &err, (!fm3_disc2.empty() && std::filesystem::exists(d2_p)) ? &d2_p : nullptr),
        "FM3 Disc 1 (+ Disc 2) mount");
    std::vector<uint8_t> ui_ts;
    check(vfs.read_file("media/tracks/uitrack/tracksettings.xml", ui_ts, nullptr) && !ui_ts.empty(),
          "FM3 UITrack/TrackSettings.xml readable from VFS");
    const std::string ui_xml(reinterpret_cast<const char*>(ui_ts.data()), ui_ts.size());
    check(ui_xml.find("SHLighting") != std::string::npos && ui_xml.find("ToneMappingLevels") != std::string::npos,
          "FM3 UITrack/TrackSettings.xml contains <SHLighting> and <ToneMappingLevels>");

    world::CircuitTrackBackend track;
    const auto manifest = world::make_fm3_circuit_manifest("CrownJewel", "ribbon_00");
    check(track.open_from_vfs(vfs, manifest, /*max_rmb_models=*/0u, &err), "FM3 CrownJewel CircuitTrackBackend opened");
    if (track.loaded()) {
      size_t lm_batches = 0, road_diff_spec3 = 0, purple_clr0 = 0;
      for (const auto& b : track.visual_batches()) {
        if (b.light_map_tex_id != 0u || !b.light_map_tex_hint.empty()) ++lm_batches;
        if ((b.mat_consts.shader_flags & world::kWmfFm3RoadDiffSpec3) != 0u) ++road_diff_spec3;
        if (b.effect_name == "CLR_0" && b.tint_rgba[0] > 0.35f && b.tint_rgba[2] > 0.35f && b.tint_rgba[1] < 0.25f) {
          ++purple_clr0;
        }
      }
      std::printf("CORPUS FM3 CrownJewel: batches=%zu with_lm=%zu road_diff_spec3=%zu purple_clr0=%zu\n",
                  track.visual_batches().size(), lm_batches, road_diff_spec3, purple_clr0);
      check(lm_batches >= 500u, "FM3 CrownJewel binds baked Light_Map across track batches");
      check(road_diff_spec3 >= 1u, "FM3 CrownJewel resolves ROAD_BLND_DIFF_SPEC_3 batches");
      check(purple_clr0 == 0u, "FM3 CrownJewel CLR_0 batches have zero purple debug-color fallbacks");
    }
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus_only = false;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--corpus") == 0) corpus_only = true;
  }
  if (corpus_only) {
    const int rc = test_mounted_corpora();
    if (rc == 77) return 77;
  } else {
    test_fh2_pgeo_long_header_n_gt_9();
    test_abi_v25_auth_lighting_and_negative_control();
    test_fm3_materials_and_rmb_layouts();
    test_shader_and_studio_contracts();
  }
  if (g_fail != 0) {
    std::fprintf(stderr, "wave_r2_1_parity_tests: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("wave_r2_1_parity_tests: ALL PASS\n");
  return 0;
}
