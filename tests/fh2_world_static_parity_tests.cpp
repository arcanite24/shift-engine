// Wave 1 Gate L1A: Xbox 360 FH2 Anthem & UI Showroom 100% static world,
// material, .bundle/BIX/CAFF texture, and vegetation/billboard parity gate
// with mandatory negative controls.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "fh1data/rmb.h"
#include "fh1data/world_texture.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/title_update_mount.h"
#include "shift/vfs/vfs.h"
#include "world/world.h"
#include "world/world_backend.h"
#include "world_static_parity_audit.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

class StubWorldBackend final : public world::IWorldBackend {
 public:
  std::unordered_map<std::string, bool> valid_hints;
  world::WorldManifest manifest_{};
  world::MeshCollisionWorld col_{};
  world::WorldBounds bounds_{};
  world::CircuitTrackLighting lighting_{};

  world::WorldKind kind() const override { return world::WorldKind::kOpenWorld; }
  const world::WorldManifest& manifest() const override { return manifest_; }
  bool loaded() const override { return true; }
  const world::ICollisionWorld& collision() const override { return col_; }
  const world::WorldBounds& bounds() const override { return bounds_; }
  const world::CircuitTrackLighting& lighting() const override { return lighting_; }
  std::span<const world::WorldTriangle> scenery_triangles() const override { return {}; }
  std::string summary() const override { return "StubWorldBackend"; }

  bool read_world_texture(uint32_t /*tex_record_id*/, std::string_view member_hint, ft360::WorldTexture& out,
                          std::string* /*error*/) const override {
    auto it = valid_hints.find(std::string(member_hint));
    if (it == valid_hints.end() || !it->second) return false;
    out = {};
    out.width = 4u;
    out.height = 4u;
    out.levels = 1u;
    out.blocks.levels.push_back({4u, 4u, std::vector<uint8_t>(64u, 0xFFu)});
    return true;
  }
};

world::WorldVisualBatch make_minimal_batch(const char* eff, const char* albedo_hint, uint32_t flags) {
  world::WorldVisualBatch b{};
  b.effect_name = eff;
  b.tex_member_hint = albedo_hint;
  b.tex_record_id = 0x100u;
  b.material_flags = flags;
  b.rmb_member = 42;
  b.vertices.resize(3u);
  b.indices = {0u, 1u, 2u};
  return b;
}

void test_fh2_material_family_contracts_and_negative_controls() {
  // 1. Verify FH2 effect families resolve expected blend/sampler/flag contracts.
  const std::array<uint32_t, 8> slots = {10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u};
  const std::vector<std::array<float, 4>> pc = {
      {2.0f, 2.0f, 4.0f, 4.0f}, {3.0f, 3.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 0.0f, 0.0f},
      {1.0f, 0.0f, 1.0f, 0.5f}, {1.0f, 0.5f, 0.2f, 0.0f}, {0.5f, 0.4f, 0.3f, 0.0f},
  };
  world::TrackMaterialSettings ts{};

  const auto vblnd3 = world::resolve_effect_material("H_VBLND3_222_SPEC_NORM_LM", slots, slots, pc, ts);
  check(vblnd3.material.layers == world::Layers::kVertexBlend && vblnd3.material.layer_b == 11u &&
            vblnd3.material.light_map == 17u,
        "L1A: H_VBLND3_222 resolves vertex blend + layer_b + lightmap");

  const auto foliage = world::resolve_effect_material("H_FOLIAGE_DIFF_NORM", slots, slots, pc, ts);
  check((foliage.material.mat_consts.shader_flags & world::kWmfFoliage) != 0u, "L1A: H_FOLIAGE sets kWmfFoliage flag");

  const auto water = world::resolve_effect_material("LAKE_SPEC_NORM_2", slots, slots, pc, ts);
  check(water.material.is_water != 0u && water.material.normal_map == 11u && water.material.layer_b == 12u &&
            water.material.mat_consts.cubemap_tex_record == 10u,
        "L1A: LAKE_* coastal water binds cubemap + dual normals");

  // 2. Positive control: valid batches pass with 0 placeholder_white & 0 layer_fallback.
  StubWorldBackend stub;
  stub.valid_hints["__bundle:10"] = true;
  stub.valid_hints["__bundle:11"] = true;
  stub.valid_hints["_0x00001234.bix"] = true;

  std::vector<world::WorldVisualBatch> batches;
  auto b0 = make_minimal_batch("H_VBLND3_222_SPEC_NORM_LM", "__bundle:10", world::kMatTextured);
  b0.layer_b_tex_id = 11u;
  b0.layer_b_tex_hint = "__bundle:11";
  b0.normal_map_tex_id = 0x1234u;
  b0.normal_map_tex_hint = "_0x00001234.bix";
  batches.push_back(b0);

  shift::parity_audit::TextureDecodeCache ok_cache;
  shift::parity_audit::WorldStaticAuditReport ok_rep{};
  shift::parity_audit::audit_world_visual_batches(stub, batches, "synth_fh2", ok_cache, ok_rep);
  check(ok_rep.ok() && ok_rep.total_batches == 1u, "L1A positive control passes with 0 fallbacks");

  // 3. Mandatory Negative Control 1: missing .bundle albedo MUST fail loudly and name the exact mesh/effect.
  {
    auto bad = batches;
    bad[0].tex_member_hint = "__bundle:999999";
    shift::parity_audit::TextureDecodeCache nc_cache;
    shift::parity_audit::WorldStaticAuditReport nc_rep{};
    shift::parity_audit::audit_world_visual_batches(stub, bad, "nc1_fh2", nc_cache, nc_rep);
    check(!nc_rep.ok() && nc_rep.placeholder_white_draws == 1u && !nc_rep.failures.empty() &&
              nc_rep.failures[0].find("H_VBLND3_222_SPEC_NORM_LM") != std::string::npos &&
              nc_rep.failures[0].find("__bundle:999999") != std::string::npos,
          "L1A NC1: missing .bundle albedo fails loudly and names exact effect + hint");
  }

  // 4. Mandatory Negative Control 2: broken secondary layer_b slot MUST fail loudly and name slot=layer_b.
  {
    auto bad = batches;
    bad[0].layer_b_tex_hint = "__bundle:888888";
    shift::parity_audit::TextureDecodeCache nc_cache;
    shift::parity_audit::WorldStaticAuditReport nc_rep{};
    shift::parity_audit::audit_world_visual_batches(stub, bad, "nc2_fh2", nc_cache, nc_rep);
    check(!nc_rep.ok() && nc_rep.layer_fallback_draws == 1u && !nc_rep.failures.empty() &&
              nc_rep.failures[0].find("slot=layer_b") != std::string::npos &&
              nc_rep.failures[0].find("__bundle:888888") != std::string::npos,
          "L1A NC2: missing secondary layer_b fails loudly and names slot + hint");
  }
}

void audit_fh2_showroom(const shift::vfs::VirtualFileSystem& vfs, const char* sr_name) {
  world::WorldManifest m{};
  m.game_id = "fh2";
  m.world_name = sr_name;
  m.ribbon_name = "ribbon_00";
  m.kind = world::WorldKind::kOpenWorld;
  m.bin_zip_vpath = std::string("media/tracks/") + sr_name + "/bin.zip";
  m.col_vpath = std::string("media/tracks/") + sr_name + "/ribbon_00/" + sr_name + "_track_00.col";
  m.pvs_vpath = std::string("media/tracks/") + sr_name + "/ribbon_00/" + sr_name + "_00.pvs";
  m.hex_vpath = std::string("media/tracks/") + sr_name + "/ribbon_00/" + sr_name + "_00.hex";
  m.pvsz_lookup_vpath = std::string("media/tracks/") + sr_name + "/ribbon_00/pvszlookup_00.dat";
  m.filename_map_vpath = std::string("media/tracks/") + sr_name + "/ribbon_00/filenamemap_00.dat";
  m.track_settings_vpath = std::string("media/tracks/") + sr_name + "/tracksettings.xml";
  m.cubemap_vpath = std::string("media/tracks/") + sr_name + "/staticcarcubemap.xpr";
  m.is_showroom = true;
  world::OpenWorldBackend sr;
  std::string err;
  const bool opened = sr.open_from_vfs(vfs, m, 0.0, 0.0, 250.0, &err);
  check(opened, sr_name);
  if (!opened) return;
  shift::parity_audit::TextureDecodeCache sr_cache;
  shift::parity_audit::WorldStaticAuditReport sr_rep{};
  shift::parity_audit::audit_world_visual_batches(sr, sr.visual_batches(), sr_name, sr_cache, sr_rep);
  std::printf("L1A %s audit: batches=%zu unique_tex=%zu white=%zu layer_fb=%zu\n", sr_name, sr_rep.total_batches,
              sr_rep.unique_textures_tested, sr_rep.placeholder_white_draws, sr_rep.layer_fallback_draws);
  for (const auto& f : sr_rep.failures) std::fprintf(stderr, "  SR_FAIL: %s\n", f.c_str());
  check(sr_rep.total_batches > 0u && sr_rep.placeholder_white_draws == 0u && sr_rep.layer_fallback_draws == 0u,
        "L1A corpus: FH2 showroom 0 placeholder_white & 0 layer_fallback");
}

int run_fh2_corpus_gate() {
  const char* iso_env = std::getenv("SHIFT_FH2_ISO");
  if (!iso_env || !*iso_env) iso_env = std::getenv("SHIFT_FH2_ROOT");
  if (!iso_env || !*iso_env) {
    std::printf("fh2_world_static_parity_tests --corpus: SHIFT_FH2_ISO/SHIFT_FH2_ROOT unset, skipping (77)\n");
    return 77;
  }
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path root(iso_env);
  if (!fs::exists(root, ec)) {
    std::printf("fh2_world_static_parity_tests --corpus: path missing: %s, skipping (77)\n", iso_env);
    return 77;
  }

  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  if (fs::is_regular_file(root, ec) && shift::core::iends_with_ascii(root.filename().string(), ".iso")) {
    auto iso = shift::vfs::XisoMount::open(root, &err);
    check(iso != nullptr, "L1A corpus: open FH2 ISO");
    if (!iso) return 1;
    vfs.mount(std::move(iso), shift::vfs::MountLayer::kBaseDisc, 0);
  } else {
    auto dm = shift::vfs::DirectoryMount::open(root, &err);
    check(dm != nullptr, "L1A corpus: open FH2 directory");
    if (!dm) return 1;
    vfs.mount(std::move(dm), shift::vfs::MountLayer::kBaseDisc, 0);
  }
  if (const char* tu_env = std::getenv("SHIFT_FH2_TU"); tu_env && *tu_env && fs::exists(tu_env, ec)) {
    shift::vfs::TitleUpdateMountStats st{};
    check(shift::vfs::mount_title_update_path(vfs, fs::path(tu_env), st, 30, &err), "L1A corpus: mount TU2");
  }

  // 1. Verify 100% of Anthem bin.zip .rmb.bin and .bundle archives parse cleanly via VFS.
  shift::vfs::StreamingZipArchive anthem_zip;
  check(anthem_zip.open(vfs, "media/tracks/anthem/bin.zip", &err), "L1A corpus: open Anthem bin.zip via VFS");
  const auto bundle_members = anthem_zip.list_members_with_suffix(".bundle");
  size_t total_bundle_entries = 0u;
  size_t failed_bundles = 0u;
  for (const auto& bm : bundle_members) {
    std::vector<uint8_t> bytes;
    std::vector<fh1::BundleEntry> entries;
    if (!anthem_zip.read_member(bm, bytes, nullptr) || !fh1::parse_bundle(bytes, entries, nullptr)) {
      ++failed_bundles;
      continue;
    }
    total_bundle_entries += entries.size();
  }
  std::printf("L1A Anthem bundles: files=%zu entries=%zu failed=%zu\n", bundle_members.size(), total_bundle_entries,
              failed_bundles);
  check(!bundle_members.empty() && failed_bundles == 0u, "L1A corpus: 100% Anthem .bundle files parse cleanly");

  // 2. Open Anthem via OpenWorldBackend and audit diverse regions (hub, coast, cliffs, vineyards, town).
  world::OpenWorldBackend anthem;
  const world::WorldManifest anthem_manifest = world::make_fh2_anthem_manifest();
  const std::array<std::pair<const char*, std::array<double, 2>>, 6> probes = {{
      {"FestivalHub", {double(anthem_manifest.default_spawn[0]), double(anthem_manifest.default_spawn[2])}},
      {"WestNice", {-345.25, -5812.53}},
      {"Castelletto", {9544.5, -7944.3}},
      {"Sisteron", {-4150.0, -1727.4}},
      {"SanGiovanni", {5221.8, -3423.0}},
      {"Montellino", {8845.0, -2810.0}},
  }};
  check(anthem.open_from_vfs(vfs, anthem_manifest, probes[0].second[0], probes[0].second[1], 450.0, &err),
        "L1A corpus: OpenWorldBackend opens Anthem");
  check(anthem.fpvs_version() == 0x33u, "L1A corpus: Anthem FPVS version == 0x33");

  shift::parity_audit::TextureDecodeCache anthem_cache;
  shift::parity_audit::WorldStaticAuditReport anthem_rep{};
  for (const auto& [name, pos] : probes) {
    (void)anthem.update_visual_stream(pos[0], pos[1], 450.0);
    shift::parity_audit::audit_world_visual_batches(anthem, anthem.visual_batches(), name, anthem_cache, anthem_rep);
  }
  std::printf(
      "L1A Anthem audit: batches=%zu unique_tex=%zu ok=%zu white=%zu layer_fb=%zu veg=%zu bb=%zu water=%zu "
      "road=%zu\n",
      anthem_rep.total_batches, anthem_rep.unique_textures_tested, anthem_rep.decoded_textures_ok,
      anthem_rep.placeholder_white_draws, anthem_rep.layer_fallback_draws, anthem_rep.vegetation_batches,
      anthem_rep.billboard_batches, anthem_rep.water_batches, anthem_rep.road_batches);
  for (const auto& f : anthem_rep.failures) std::fprintf(stderr, "  ANTHEM_FAIL: %s\n", f.c_str());
  check(anthem_rep.total_batches > 0u && anthem_rep.placeholder_white_draws == 0u &&
            anthem_rep.layer_fallback_draws == 0u,
        "L1A corpus: Anthem 0 placeholder_white_draws & 0 layer_fallback_draws");
  check(anthem_rep.billboard_batches > 0u || anthem_rep.vegetation_batches > 0u,
        "L1A corpus: Anthem emits kind-2 vegetation / kind-7 tree billboards");

  // Live corpus negative control: corrupt a real Anthem batch's albedo hint -> MUST fail loudly and name the mesh.
  if (!anthem.visual_batches().empty()) {
    std::vector<world::WorldVisualBatch> corrupted(anthem.visual_batches().begin(),
                                                   anthem.visual_batches().begin() + 1);
    corrupted[0].material_flags |= world::kMatTextured;
    corrupted[0].material_flags &= ~world::kMatWater;
    corrupted[0].tex_member_hint = "__bundle:99999999";
    corrupted[0].tex_record_id = 0x8FFFFFFFu;
    shift::parity_audit::TextureDecodeCache nc_cache;
    shift::parity_audit::WorldStaticAuditReport nc_rep{};
    shift::parity_audit::audit_world_visual_batches(anthem, corrupted, "live_nc_anthem", nc_cache, nc_rep);
    check(!nc_rep.ok() && nc_rep.placeholder_white_draws == 1u && !nc_rep.failures.empty() &&
              nc_rep.failures[0].find("__bundle:99999999") != std::string::npos,
          "L1A corpus NC: corrupted real Anthem batch fails loudly and names exact hint");
  }

  // 3. Audit all 3 FH2 UI Showrooms (uiautoshow, uipaintshop, uiworkshop) via 100% VFS.
  for (const char* sr_name : {"uiautoshow", "uipaintshop", "uiworkshop"}) {
    audit_fh2_showroom(vfs, sr_name);
  }

  return g_fail == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") corpus = true;
  }
  if (corpus) return run_fh2_corpus_gate();
  test_fh2_material_family_contracts_and_negative_controls();
  if (g_fail == 0) {
    std::printf("fh2_world_static_parity_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fh2_world_static_parity_tests: %d FAILED\n", g_fail);
  return 1;
}
