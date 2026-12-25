// Wave 1 Gate C1A: Xbox 360 FM3 100% static track & UI studio parity gate
// (all 23 circuits: 17 Disc 1 + 6 Disc 2 x every Ribbon_NN + 6 UI studios;
// .rmb kind-4/ver-3, FPVS 0x18, .stx.bin CAFF bundles, co_brakemarker*.bin,
// 0 placeholder_white_draws, 0 layer_fallback_draws, mandatory negative controls).
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "forzatech_content_mount.h"
#include "shift/core/string_utils.h"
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

class StubFm3Backend final : public world::IWorldBackend {
 public:
  std::unordered_map<std::string, bool> valid_hints;
  world::WorldManifest manifest_{};
  world::MeshCollisionWorld col_{};
  world::WorldBounds bounds_{};
  world::CircuitTrackLighting lighting_{};

  world::WorldKind kind() const override { return world::WorldKind::kCircuit; }
  const world::WorldManifest& manifest() const override { return manifest_; }
  bool loaded() const override { return true; }
  const world::ICollisionWorld& collision() const override { return col_; }
  const world::WorldBounds& bounds() const override { return bounds_; }
  const world::CircuitTrackLighting& lighting() const override { return lighting_; }
  std::span<const world::WorldTriangle> scenery_triangles() const override { return {}; }
  std::string summary() const override { return "StubFm3Backend"; }

  bool read_world_texture(uint32_t /*id*/, std::string_view hint, ft360::WorldTexture& out,
                          std::string* /*error*/) const override {
    auto it = valid_hints.find(std::string(hint));
    if (it == valid_hints.end() || !it->second) return false;
    out = {};
    out.width = 4u;
    out.height = 4u;
    out.levels = 1u;
    out.blocks.levels.push_back({4u, 4u, std::vector<uint8_t>(64u, 0xFFu)});
    return true;
  }
};

void test_fm3_track_material_contracts_and_negative_controls() {
  // 1. Verify FM3 circuit manifest construction for Disc 1, Disc 2, alternate ribbons, and UI studios.
  const auto m_ls = world::make_fm3_circuit_manifest("LagunaSeca", "ribbon_00");
  check(m_ls.kind == world::WorldKind::kCircuit && m_ls.bin_zip_vpath == "media/tracks/lagunaseca/bin.zip",
        "C1A: LagunaSeca manifest");
  const auto m_agp = world::make_fm3_circuit_manifest("AmalfiGP", "ribbon_01");
  check(m_agp.pvs_vpath.find("ribbon_01") != std::string::npos, "C1A: AmalfiGP Ribbon_01 manifest");
  const auto m_fk = world::make_fm3_circuit_manifest("FujimiKaido", "ribbon_00");
  check(m_fk.world_name == "fujimikaido" || m_fk.world_name == "FujimiKaido", "C1A: FujimiKaido Disc 2 manifest");

  // 2. Positive control + Mandatory Negative Controls for missing .stx.bin / broken FM3 road layer slot.
  StubFm3Backend stub;
  stub.valid_hints["__bundle:1"] = true;
  stub.valid_hints["__bundle:2"] = true;

  world::WorldVisualBatch road{};
  road.effect_name = "ROAD_BLND_SPEC_2";
  road.material_flags = world::kMatTextured | world::kMatRoad;
  road.tex_record_id = 0x80000001u;
  road.tex_member_hint = "__bundle:1";
  road.spec_map_tex_id = 0x80000002u;
  road.spec_map_tex_hint = "__bundle:2";
  road.rmb_member = 7;
  road.vertices.resize(3u);
  road.indices = {0u, 1u, 2u};

  std::vector<world::WorldVisualBatch> ok_batches{road};
  shift::parity_audit::TextureDecodeCache cache;
  shift::parity_audit::WorldStaticAuditReport rep{};
  shift::parity_audit::audit_world_visual_batches(stub, ok_batches, "synth_fm3", cache, rep);
  check(rep.ok() && rep.road_batches == 1u, "C1A positive control passes with 0 fallbacks");

  // NC1: broken .stx.bin albedo slot MUST fail loudly and name effect + hint.
  {
    auto bad = ok_batches;
    bad[0].tex_member_hint = "__bundle:404";
    shift::parity_audit::TextureDecodeCache nc_cache;
    shift::parity_audit::WorldStaticAuditReport nc_rep{};
    shift::parity_audit::audit_world_visual_batches(stub, bad, "nc1_fm3", nc_cache, nc_rep);
    check(!nc_rep.ok() && nc_rep.placeholder_white_draws == 1u &&
              nc_rep.failures[0].find("ROAD_BLND_SPEC_2") != std::string::npos &&
              nc_rep.failures[0].find("__bundle:404") != std::string::npos,
          "C1A NC1: missing .stx.bin albedo fails loudly and names exact effect + hint");
  }

  // NC2: broken macro road wear spec_map slot MUST fail loudly and name slot=spec_map.
  {
    auto bad = ok_batches;
    bad[0].spec_map_tex_hint = "__bundle:505";
    shift::parity_audit::TextureDecodeCache nc_cache;
    shift::parity_audit::WorldStaticAuditReport nc_rep{};
    shift::parity_audit::audit_world_visual_batches(stub, bad, "nc2_fm3", nc_cache, nc_rep);
    check(!nc_rep.ok() && nc_rep.layer_fallback_draws == 1u &&
              nc_rep.failures[0].find("slot=spec_map") != std::string::npos,
          "C1A NC2: missing FM3 road wear spec_map fails loudly and names slot=spec_map");
  }
}

std::vector<std::string> discover_track_ribbons_in_vfs(const shift::vfs::VirtualFileSystem& vfs,
                                                       std::string_view track_name) {
  std::set<std::string> ribs;
  const std::string prefix = "media/tracks/" + shift::core::lower_ascii(track_name) + "/ribbon_";
  for (const auto& vp : vfs.list_files("media/tracks/" + shift::core::lower_ascii(track_name))) {
    if (vp.size() < prefix.size() + 2u || vp.compare(0, prefix.size(), prefix) != 0) continue;
    const size_t slash = vp.find('/', prefix.size());
    if (slash == std::string::npos) continue;
    const std::string rib = vp.substr(prefix.size() - 7u, slash - (prefix.size() - 7u));
    if (shift::core::iends_with_ascii(vp, ".pvs") || shift::core::iends_with_ascii(vp, ".col")) {
      ribs.insert(rib);
    }
  }
  return std::vector<std::string>(ribs.begin(), ribs.end());
}

struct Fm3TrackCorpusStats {
  size_t circuits_ok = 0u;
  size_t ribbons_ok = 0u;
  size_t studios_ok = 0u;
  size_t brakemarker_files = 0u;
  size_t total_batches = 0u;
  size_t total_white = 0u;
  size_t total_layer_fb = 0u;
  bool live_nc_checked = false;
  std::vector<std::string> all_failures;
};

void run_live_fm3_negative_control(const world::CircuitTrackBackend& backend, const std::string& scope,
                                   bool& live_nc_checked) {
  for (const auto& b : backend.visual_batches()) {
    if (b.tex_member_hint.empty() || (b.material_flags & (world::kMatSky | world::kMatWater)) != 0u) continue;
    std::vector<world::WorldVisualBatch> nc_one{b};
    nc_one[0].tex_record_id = 0xDEADBEEFu;
    nc_one[0].tex_member_hint = "__bundle:999999";
    shift::parity_audit::TextureDecodeCache nc_cache;
    shift::parity_audit::WorldStaticAuditReport nc_rep{};
    shift::parity_audit::audit_world_visual_batches(backend, nc_one, scope + "_nc", nc_cache, nc_rep);
    check(!nc_rep.ok() && nc_rep.placeholder_white_draws == 1u && !nc_rep.failures.empty() &&
              nc_rep.failures[0].find("__bundle:999999") != std::string::npos,
          "C1A corpus live NC: corrupted real FM3 track batch fails loudly and names hint");
    live_nc_checked = true;
    return;
  }
}

void audit_fm3_track(const shift::vfs::VirtualFileSystem& vfs, const char* track_name, bool is_studio,
                     Fm3TrackCorpusStats& stats) {
  auto ribs = discover_track_ribbons_in_vfs(vfs, track_name);
  if (ribs.empty()) ribs.push_back("ribbon_00");
  bool any_rib_ok = false;
  for (const auto& rib : ribs) {
    auto manifest = world::make_fm3_circuit_manifest(track_name, rib);
    manifest.is_showroom = is_studio;
    world::CircuitTrackBackend backend;
    std::string berr;
    if (!backend.open_from_vfs(vfs, manifest, /*max_rmb_models=*/0u, &berr)) {
      stats.all_failures.push_back(std::string(track_name) + "/" + rib + ": open_from_vfs failed: " + berr);
      continue;
    }
    if (!is_studio && backend.fpvs_version() != 0x18u) {
      stats.all_failures.push_back(std::string(track_name) + "/" + rib + ": unexpected FPVS version " +
                                   std::to_string(backend.fpvs_version()));
    }
    if (!is_studio && backend.fpvs_version() == 0x18u) {
      size_t oid_tagged = 0u;
      for (const auto& b : backend.visual_batches()) {
        if (b.world_oid != 0xFFFFFFFFu) ++oid_tagged;
      }
      if (oid_tagged == 0u) {
        stats.all_failures.push_back(std::string(track_name) + "/" + rib +
                                     ": FPVS 0x18 circuit emitted 0 world_oid-tagged batches");
      }
    }
    shift::parity_audit::TextureDecodeCache cache;
    shift::parity_audit::WorldStaticAuditReport rep{};
    const std::string scope = std::string(track_name) + "/" + rib;
    shift::parity_audit::audit_world_visual_batches(backend, backend.visual_batches(), scope, cache, rep);
    stats.total_batches += rep.total_batches;
    stats.total_white += rep.placeholder_white_draws;
    stats.total_layer_fb += rep.layer_fallback_draws;
    for (const auto& f : rep.failures) {
      if (stats.all_failures.size() < 40u) stats.all_failures.push_back(f);
    }
    if (rep.ok() && rep.total_batches > 0u) {
      ++stats.ribbons_ok;
      any_rib_ok = true;
      if (!stats.live_nc_checked && !is_studio) run_live_fm3_negative_control(backend, scope, stats.live_nc_checked);
    }
  }
  for (const auto& vp : vfs.list_files("media/tracks/" + shift::core::lower_ascii(track_name))) {
    if (vp.find("co_brakemarker") != std::string::npos && shift::core::iends_with_ascii(vp, ".bin")) {
      ++stats.brakemarker_files;
    }
  }
  if (any_rib_ok) {
    if (is_studio)
      ++stats.studios_ok;
    else
      ++stats.circuits_ok;
  }
}

int run_fm3_track_corpus_gate() {
  const char* fm3_env = std::getenv("SHIFT_FM3_ROOT");
  if (!fm3_env || !*fm3_env) fm3_env = std::getenv("SHIFT_FM3_ISO");
  if (!fm3_env || !*fm3_env) {
    std::printf("fm3_track_static_parity_tests --corpus: SHIFT_FM3_ROOT unset, skipping (77)\n");
    return 77;
  }
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path root(fm3_env);
  if (!fs::exists(root, ec)) return 77;

  fs::path disc2;
  if (const char* d2 = std::getenv("SHIFT_FM3_DISC2"); d2 && *d2 && fs::exists(d2, ec)) {
    disc2 = fs::path(d2);
  }

  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  check(shift::forzatech_render::mount_forzatech_content(vfs, root, nullptr, nullptr, &err,
                                                         disc2.empty() ? nullptr : &disc2),
        "C1A corpus: mount FM3 Disc 1 (+ Disc 2)");

  static constexpr const char* kDisc1Circuits[] = {
      "AmalfiGP",    "Autopark",    "Catalunya",     "CrownJewel", "LagunaSeca",  "LeMans",
      "MapleValley", "Motegi",      "Mugello",       "NewYork",    "RoadAmerica", "RoadAtlanta",
      "Sebring",     "Silverstone", "SunsetInfield", "Suzuka",     "Tsukuba",
  };
  static constexpr const char* kDisc2Circuits[] = {
      "Amalfi", "FujimiKaido", "Nurburgring", "NurburgringF1", "PhysicsTrack", "TestTrackinfield",
  };
  static constexpr const char* kUiStudios[] = {
      "UITrack", "UIWhite", "UILivery", "UIupgrades", "UIThumBig", "UIThumbnail",
  };

  Fm3TrackCorpusStats stats{};
  for (const char* t : kDisc1Circuits) audit_fm3_track(vfs, t, false, stats);
  if (!disc2.empty()) {
    for (const char* t : kDisc2Circuits) audit_fm3_track(vfs, t, false, stats);
  }
  for (const char* s : kUiStudios) audit_fm3_track(vfs, s, true, stats);

  const size_t expected_circuits = disc2.empty() ? 17u : 23u;
  std::printf(
      "C1A FM3 tracks audit: circuits=%zu/%zu ribbons_ok=%zu studios=%zu/6 batches=%zu white=%zu layer_fb=%zu "
      "brakemarkers=%zu\n",
      stats.circuits_ok, expected_circuits, stats.ribbons_ok, stats.studios_ok, stats.total_batches, stats.total_white,
      stats.total_layer_fb, stats.brakemarker_files);
  for (const auto& f : stats.all_failures) std::fprintf(stderr, "  C1A_FAIL: %s\n", f.c_str());

  check(stats.live_nc_checked, "C1A corpus: live FM3 negative control executed");
  check(stats.circuits_ok == expected_circuits, "C1A corpus: 100% FM3 circuits open & decode cleanly");
  check(stats.studios_ok == 6u, "C1A corpus: all 6 FM3 UI studios open & decode cleanly");
  check(stats.total_white == 0u && stats.total_layer_fb == 0u && stats.all_failures.empty(),
        "C1A corpus: 0 placeholder_white_draws & 0 layer_fallback_draws across all FM3 tracks/ribbons/studios");
  return g_fail == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") corpus = true;
  }
  if (corpus) return run_fm3_track_corpus_gate();
  test_fm3_track_material_contracts_and_negative_controls();
  if (g_fail == 0) {
    std::printf("fm3_track_static_parity_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm3_track_static_parity_tests: %d FAILED\n", g_fail);
  return 1;
}
