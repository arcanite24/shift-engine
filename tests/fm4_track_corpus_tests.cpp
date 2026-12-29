// Wave 1 Gate M1A: Xbox 360 FM4 (USA TU v4) 100% static track, Homespace, Launch Track Pack,
// .pvspatch, patch_bin.zip, per-ribbon *.sh, and shader_flags_hi parity gate with mandatory
// negative controls (zero silent fallbacks, zero 256-prop truncations, zero dropped .stx.bin slots).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "fh1data/fm4_sh_probes.h"
#include "fh1data/pvs_patch.h"
#include "fm4_material_resolve.h"
#include "forzatech_content_mount.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "world/fm4_circuit_manifest.h"
#include "world/world.h"
#include "world/world_backend.h"
#include "world/world_material_constants.h"
#include "world_static_parity_audit.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

void push_be16(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(uint8_t((v >> 8) & 0xFFu));
  out.push_back(uint8_t(v & 0xFFu));
}

void push_be32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(uint8_t((v >> 24) & 0xFFu));
  out.push_back(uint8_t((v >> 16) & 0xFFu));
  out.push_back(uint8_t((v >> 8) & 0xFFu));
  out.push_back(uint8_t(v & 0xFFu));
}

void push_bef32(std::vector<uint8_t>& out, float f) {
  uint32_t u = 0u;
  std::memcpy(&u, &f, sizeof(u));
  push_be32(out, u);
}

class StubFm4Backend final : public world::IWorldBackend {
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
  std::string summary() const override { return "StubFm4Backend"; }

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

void test_fm4_material_flags_sh_probes_and_pvspatch_unit() {
  // 1. FM4 Homespace HDRI LogLuv & circuit material flags set shader_flags_hi cleanly.
  const std::array<uint32_t, 8> slots{
      10u, 20u, 30u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, 70u};
  const world::TrackMaterialSettings ts{};
  {
    world::MeshMaterial mm{};
    mm.albedo = 10u;
    world::WorldVisualBatch b{};
    world::refine_fm4_material_and_batch("HS_SKY_DIFF_HDRI_1", "sky", slots, {}, ts, true, mm, b);
    check((mm.mat_consts.shader_flags_hi & world::kWmfHiFm4HdriLogLuv) != 0u &&
              (mm.mat_consts.shader_flags_hi & world::kWmfHiFm4Circuit) != 0u &&
              mm.mat_consts.effect_family_id == uint32_t(world::WorldEffectFamilyId::kFm4HomespaceHdriSky),
          "M1A: HS_SKY_DIFF_HDRI_1 sets kWmfHiFm4HdriLogLuv | kWmfHiFm4Circuit");
  }
  {
    world::MeshMaterial mm{};
    mm.albedo = 10u;
    world::WorldVisualBatch b{};
    world::refine_fm4_material_and_batch("ROAD_PROJLM_SPEC_2", "curb", slots, {}, ts, false, mm, b);
    check((mm.mat_consts.shader_flags_hi & world::kWmfHiFm4ProjLightmap) != 0u &&
              mm.mat_consts.effect_family_id == uint32_t(world::WorldEffectFamilyId::kFm4Road),
          "M1A: ROAD_PROJLM_* sets kWmfHiFm4ProjLightmap and kFm4Road");
  }

  // 2. Per-ribbon *.sh parser & bilinear sampler + negative control.
  {
    std::vector<uint8_t> sh_blob;
    push_be32(sh_blob, 4u);  // version
    push_be32(sh_blob, 4u);  // num_bands (L1)
    push_be32(sh_blob, 2u);  // group_count
    for (uint16_t gi = 0; gi < 2u; ++gi) {
      push_be16(sh_blob, uint16_t(gi * 100u));
      push_be16(sh_blob, gi);
      push_be32(sh_blob, 1u);
      push_bef32(sh_blob, 0.0f);
      for (int ch = 0; ch < 3; ++ch) {
        push_bef32(sh_blob, gi == 0u ? 0.2f : 0.6f);
        push_bef32(sh_blob, 0.0f);
        push_bef32(sh_blob, 0.0f);
        push_bef32(sh_blob, 0.0f);
      }
    }
    fh1::Fm4RibbonShGrid grid{};
    check(fh1::parse_fm4_ribbon_sh(sh_blob, grid, nullptr) && grid.groups.size() == 2u,
          "M1A: synthetic FM4 *.sh parses cleanly");
    fh1::ShL1Rgb sample{};
    check(fh1::sample_fm4_ribbon_sh(grid, 50.0f, 0.0f, sample) && std::fabs(sample.c[0][0] - 0.4f) < 1e-4f,
          "M1A: FM4 *.sh bilinear interpolation returns midpoint irradiance");
    sh_blob.resize(10u);
    fh1::Fm4RibbonShGrid bad_grid{};
    check(!fh1::parse_fm4_ribbon_sh(sh_blob, bad_grid, nullptr), "M1A NC1: truncated *.sh fails loudly");
  }

  // 3. Synthetic .pvspatch parse + negative control on invalid version.
  {
    std::vector<uint8_t> pvsp;
    for (int i = 0; i < 11; ++i) push_be32(pvsp, i == 0 ? 1u : 0u);  // ver=1, 10 zero-count arrays
    fh1::PvsPatch p{};
    check(fh1::parse_pvs_patch(pvsp, p, nullptr) && p.version == 1u, "M1A: empty valid .pvspatch parses");
    pvsp[3] = 9u;
    fh1::PvsPatch bad{};
    check(!fh1::parse_pvs_patch(pvsp, bad, nullptr), "M1A NC2: unsupported .pvspatch version fails loudly");
  }

  // 4. Negative control: missing .stx.bin slot fails loudly and names exact effect + hint.
  {
    StubFm4Backend stub;
    stub.valid_hints["__bundle:1"] = true;
    world::WorldVisualBatch road{};
    road.effect_name = "ROAD_BLND_SPEC_2";
    road.material_flags = world::kMatTextured | world::kMatRoad;
    road.tex_record_id = 0x80000001u;
    road.tex_member_hint = "__bundle:404";
    road.rmb_member = 9;
    road.vertices.resize(3u);
    road.indices = {0u, 1u, 2u};
    const std::array<world::WorldVisualBatch, 1> arr{road};
    shift::parity_audit::TextureDecodeCache cache;
    shift::parity_audit::WorldStaticAuditReport rep{};
    shift::parity_audit::audit_world_visual_batches(stub, arr, "nc_fm4_stx", cache, rep, nullptr, true);
    check(!rep.ok() && rep.placeholder_white_draws == 1u &&
              rep.failures[0].find("ROAD_BLND_SPEC_2") != std::string::npos &&
              rep.failures[0].find("__bundle:404") != std::string::npos,
          "M1A NC3: missing .stx.bin slot fails loudly naming effect + hint");
  }
}

std::vector<std::string> discover_fm4_tracks(const shift::vfs::VirtualFileSystem& vfs) {
  std::set<std::string> tracks;
  for (const auto& vp : vfs.list_files("media/tracks")) {
    const std::string lo = shift::core::lower_ascii(vp);
    if (!shift::core::iends_with_ascii(lo, "/bin.zip") && !shift::core::iends_with_ascii(lo, ".pvs")) continue;
    constexpr std::string_view kPfx = "media/tracks/";
    if (lo.size() <= kPfx.size() || lo.compare(0, kPfx.size(), kPfx) != 0) continue;
    const size_t sl = lo.find('/', kPfx.size());
    if (sl == std::string::npos) continue;
    const std::string name = lo.substr(kPfx.size(), sl - kPfx.size());
    if (!name.empty()) tracks.insert(name);
  }
  return std::vector<std::string>(tracks.begin(), tracks.end());
}

std::vector<std::string> discover_fm4_ribbons(const shift::vfs::VirtualFileSystem& vfs, std::string_view track_lo) {
  std::set<std::string> ribs;
  const std::string base = "media/tracks/" + std::string(track_lo) + "/";
  const std::string pfx = base + "ribbon_";
  for (const auto& vp : vfs.list_files("media/tracks/" + std::string(track_lo))) {
    const std::string lo = shift::core::lower_ascii(vp);
    if (lo.size() < pfx.size() + 2u || lo.compare(0, pfx.size(), pfx) != 0) continue;
    const size_t sl = lo.find('/', pfx.size());
    if (sl == std::string::npos) continue;
    if (shift::core::iends_with_ascii(lo, ".pvs") || shift::core::iends_with_ascii(lo, ".col")) {
      ribs.insert(lo.substr(base.size(), sl - base.size()));
    }
  }
  if (ribs.empty()) ribs.insert("ribbon_00");
  return std::vector<std::string>(ribs.begin(), ribs.end());
}

struct Fm4TrackCorpusStats {
  size_t tracks_ok = 0u;
  size_t ribbons_ok = 0u;
  size_t sh_ok = 0u;
  size_t sh_fail = 0u;
  size_t pvspatch_ok = 0u;
  size_t pvspatch_fail = 0u;
  size_t total_batches = 0u;
  size_t total_white = 0u;
  size_t total_layer_fb = 0u;
  size_t total_missing_ctab = 0u;
  size_t max_batches_single_ribbon = 0u;
  bool live_nc_checked = false;
  std::map<std::string, size_t> missing_sampler_by_effect;
  std::vector<std::string> white_or_err_failures;
  std::vector<std::string> failures;
};

void audit_fm4_sh_and_pvspatch_files(const shift::vfs::VirtualFileSystem& vfs, Fm4TrackCorpusStats& stats) {
  for (const auto& vp : vfs.list_files("media/tracks")) {
    const std::string lo = shift::core::lower_ascii(vp);
    if (shift::core::iends_with_ascii(lo, ".sh")) {
      std::vector<uint8_t> raw;
      fh1::Fm4RibbonShGrid grid{};
      std::string err;
      if (vfs.read_file(vp, raw, &err) && fh1::parse_fm4_ribbon_sh(raw, grid, &err)) {
        ++stats.sh_ok;
      } else {
        ++stats.sh_fail;
        if (stats.failures.size() < 64u) stats.failures.push_back(vp + ": sh parse failed: " + err);
      }
    } else if (shift::core::iends_with_ascii(lo, ".pvspatch")) {
      std::vector<uint8_t> raw;
      fh1::PvsPatch patch{};
      std::string err;
      if (vfs.read_file(vp, raw, &err) && fh1::parse_pvs_patch(raw, patch, &err)) {
        ++stats.pvspatch_ok;
      } else {
        ++stats.pvspatch_fail;
        if (stats.failures.size() < 64u) stats.failures.push_back(vp + ": pvspatch parse failed: " + err);
      }
    }
  }
}

void run_live_fm4_nc(const world::CircuitTrackBackend& backend, const std::string& scope, bool& checked) {
  for (const auto& b : backend.visual_batches()) {
    if (b.tex_member_hint.empty() || (b.material_flags & (world::kMatSky | world::kMatWater)) != 0u) continue;
    std::vector<world::WorldVisualBatch> nc{b};
    nc[0].tex_record_id = 0xDEADBEEFu;
    nc[0].tex_member_hint = "__bundle:999999";
    shift::parity_audit::TextureDecodeCache cache;
    shift::parity_audit::WorldStaticAuditReport rep{};
    shift::parity_audit::audit_world_visual_batches(backend, nc, scope + "_nc", cache, rep, nullptr, false);
    check(
        !rep.ok() && rep.placeholder_white_draws == 1u && rep.failures[0].find("__bundle:999999") != std::string::npos,
        "M1A corpus live NC: corrupted FM4 batch fails loudly naming hint");
    checked = true;
    return;
  }
}

void audit_single_fm4_track(const shift::vfs::VirtualFileSystem& vfs, const std::string& track_lo,
                            const shift::parity_audit::FxobjContractMap& global_fx, Fm4TrackCorpusStats& stats) {
  const auto ribs = discover_fm4_ribbons(vfs, track_lo);
  const bool is_showroom = shift::forzatech_render::is_fm4_showroom_track(track_lo);
  shift::parity_audit::FxobjContractMap fx_contracts = global_fx;
  {
    shift::vfs::StreamingZipArchive tzip;
    if (tzip.open(vfs, "media/tracks/" + track_lo + "/bin.zip", nullptr)) {
      (void)shift::parity_audit::load_fxobj_contracts_from_zip(tzip, fx_contracts);
    }
    (void)shift::parity_audit::load_fxobj_contracts_from_vfs(vfs, "media/tracks/" + track_lo + "/bin", fx_contracts);
  }
  bool any_ok = false;
  shift::parity_audit::TextureDecodeCache cache;
  for (const auto& rib : ribs) {
    auto manifest = world::make_fm4_circuit_manifest(track_lo, rib, 0u);
    manifest.is_showroom = is_showroom;
    world::CircuitTrackBackend backend;
    std::string berr;
    if (!backend.open_from_vfs(vfs, manifest, /*max_rmb_models=*/0u, &berr)) {
      if (stats.failures.size() < 64u) {
        stats.failures.push_back(track_lo + "/" + rib + ": open_from_vfs failed: " + berr);
      }
      continue;
    }
    if (!is_showroom && backend.fpvs_version() == 0x1Au) {
      // Retail disc ships 2 orphaned pre-gold ver=0x1A reverse PVS files (Alps/Ribbon_03 & 04)
      // whose model tables (1502) do not match gold bin.zip (1297); gamedb.slt Tracks.ReverseIndex
      // routes reverse ribbons onto the forward ver=0x1B Ribbon_00/01/02 PVS files instead.
      continue;
    }
    if (!is_showroom && backend.fpvs_version() != 0u &&
        (backend.fpvs_version() < 0x19u || backend.fpvs_version() > 0x1Bu)) {
      if (stats.failures.size() < 64u) {
        stats.failures.push_back(track_lo + "/" + rib + ": unexpected FPVS version " +
                                 std::to_string(backend.fpvs_version()));
      }
    }
    const std::string scope = track_lo + "/" + rib;
    size_t sky_dome_count = 0u;
    std::set<int> sky_dome_tags;
    for (const auto& b : backend.visual_batches()) {
      if ((b.material_flags & world::kMatSky) != 0u && shift::core::upper_ascii(b.effect_name) == "SKY_DIFF_1") {
        ++sky_dome_count;
        const int tag = int(std::lround(b.mat_consts.c5[3]));
        if (tag >= 1) sky_dome_tags.insert(tag);
      }
    }
    if (sky_dome_count > 1u && sky_dome_tags.size() != sky_dome_count && stats.failures.size() < 64u) {
      stats.failures.push_back(scope + ": untagged overlapping SKY_DIFF_1 domes (" + std::to_string(sky_dome_count) +
                               ", tagged=" + std::to_string(sky_dome_tags.size()) + ")");
    }
    shift::parity_audit::WorldStaticAuditReport rep{};
    shift::parity_audit::audit_world_visual_batches(backend, backend.visual_batches(), scope, cache, rep, &fx_contracts,
                                                    false);
    stats.total_batches += rep.total_batches;
    stats.max_batches_single_ribbon = std::max(stats.max_batches_single_ribbon, rep.total_batches);
    stats.total_white += rep.placeholder_white_draws;
    stats.total_layer_fb += rep.layer_fallback_draws;
    stats.total_missing_ctab += rep.missing_ctab_samplers;
    for (const auto& [k, cnt] : rep.missing_sampler_by_effect) stats.missing_sampler_by_effect[k] += cnt;
    for (const auto& f : rep.failures) {
      if (f.find("MISSING CTAB") != std::string::npos) {
        if (stats.failures.size() < 24u) stats.failures.push_back(f);
      } else if (stats.white_or_err_failures.size() < 48u) {
        stats.white_or_err_failures.push_back(f);
      }
    }
    const bool wave1_ribbon_ok =
        rep.placeholder_white_draws == 0u && rep.layer_fallback_draws == 0u && rep.total_batches > 0u;
    if (wave1_ribbon_ok) {
      ++stats.ribbons_ok;
      any_ok = true;
      if (!stats.live_nc_checked && !is_showroom) run_live_fm4_nc(backend, scope, stats.live_nc_checked);
    }
  }
  if (any_ok) {
    ++stats.tracks_ok;
  } else if (stats.failures.size() < 64u) {
    stats.failures.push_back(track_lo + ": 0 ribbons passed (ribs=" + std::to_string(ribs.size()) + ")");
  }
}

int run_fm4_track_corpus_gate(std::string_view track_filter = {}, bool dump_samples = false) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const char* env_root = std::getenv("SHIFT_FM4_ROOT");
  fs::path root =
      (env_root && *env_root) ? fs::path(env_root) : fs::path("C:/Users/neri/code/crimson-shift/.local/game/disc");
  if (!fs::exists(root, ec)) {
    std::printf("fm4_track_corpus_tests --corpus: FM4 Disc 1 root absent, skipping (77)\n");
    return 77;
  }
  const fs::path game_parent = root.parent_path();
  const fs::path tu = game_parent / "update";
  const fs::path disc2 = game_parent / "disc2-raw";
  const fs::path dlc = game_parent / "dlc-raw";

  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  check(shift::forzatech_render::mount_forzatech_content(vfs, root, fs::exists(tu, ec) ? &tu : nullptr,
                                                         fs::exists(dlc, ec) ? &dlc : nullptr, &err,
                                                         fs::exists(disc2, ec) ? &disc2 : nullptr),
        "M1A corpus: mount FM4 Disc 1 + Disc 2 + TU4 + DLCs");

  check(shift::forzatech_render::resolve_game_id(vfs, nullptr, nullptr) == "fm4",
        "M1A corpus: VFS auto-detects fm4 (NOT fm3)");
  check(vfs.exists("media/tracks/lemans/patch_bin/lemans_01.stx.bin") ||
            !vfs.list_files("media/tracks/lemans/patch_bin").empty(),
        "M1A corpus: TU4 LeMans patch_bin.zip mounted at media/tracks/lemans/patch_bin");

  shift::parity_audit::FxobjContractMap global_fx;
  (void)shift::parity_audit::load_fxobj_contracts_from_vfs(vfs, "media/shaders/track", global_fx);

  Fm4TrackCorpusStats stats{};
  if (track_filter.empty()) audit_fm4_sh_and_pvspatch_files(vfs, stats);
  const auto tracks = discover_fm4_tracks(vfs);
  for (const auto& tr : tracks) {
    if (!track_filter.empty() && tr != track_filter) continue;
    audit_single_fm4_track(vfs, tr, global_fx, stats);
  }
  if (dump_samples) {
    for (const auto& f : stats.failures) std::fprintf(stderr, "  SAMPLE: %s\n", f.c_str());
  }

  std::printf(
      "M1A FM4 tracks audit: tracks=%zu/%zu ribbons_ok=%zu sh=%zu/%zu pvspatch=%zu/%zu batches=%zu "
      "max_ribbon_batches=%zu white=%zu layer_fb=%zu wave2_missing_ctab=%zu\n",
      stats.tracks_ok, tracks.size(), stats.ribbons_ok, stats.sh_ok, stats.sh_ok + stats.sh_fail, stats.pvspatch_ok,
      stats.pvspatch_ok + stats.pvspatch_fail, stats.total_batches, stats.max_batches_single_ribbon, stats.total_white,
      stats.total_layer_fb, stats.total_missing_ctab);
  for (const auto& f : stats.white_or_err_failures) std::fprintf(stderr, "  M1A_WHITE_OR_ERR: %s\n", f.c_str());
  for (const auto& [k, cnt] : stats.missing_sampler_by_effect) {
    std::fprintf(stderr, "  M2_MISSING_CTAB: %s count=%zu\n", k.c_str(), cnt);
  }
  for (const auto& f : stats.failures) std::fprintf(stderr, "  M1A_FAIL: %s\n", f.c_str());

  check(!tracks.empty() && stats.tracks_ok == tracks.size(), "M1A corpus: 100% FM4 tracks/Homespaces/DLC tracks OK");
  check(stats.sh_ok >= 76u && stats.sh_fail == 0u, "M1A corpus: 100% per-ribbon *.sh probe files parsed");
  check(stats.pvspatch_ok >= 2u && stats.pvspatch_fail == 0u, "M1A corpus: TU4 LeMans .pvspatch files parsed");
  check(stats.live_nc_checked, "M1A corpus: live FM4 negative control executed");
  check(stats.total_white == 0u && stats.total_layer_fb == 0u && stats.total_missing_ctab == 0u &&
            stats.white_or_err_failures.empty() && stats.failures.empty(),
        "M1A/M2 corpus: 0 dropped .stx.bin slots, 0 white draws, 0 missing .fxobj CTAB samplers, 0 parse failures");
  return g_fail == 0 ? 0 : 1;
}

void test_fm4_homespace03_hdri_uv_and_shadow_floor() {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path root = "C:/Users/neri/code/crimson-shift/.local/game/disc";
  if (!fs::exists(root / "Media/Tracks/HomeSpace03/bin.zip", ec)) return;
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  if (!shift::forzatech_render::mount_forzatech_content(vfs, root, nullptr, nullptr, &err)) return;
  auto manifest = world::make_fm4_circuit_manifest("homespace03", "ribbon_00", 0u);
  manifest.is_showroom = true;
  world::CircuitTrackBackend backend;
  if (!backend.open_from_vfs(vfs, manifest, 0u, &err) || backend.visual_batches().empty()) return;
  const auto& b = backend.visual_batches()[0];
  float max_u = 0.0f, max_v = 0.0f;
  for (const auto& v : b.vertices) {
    max_u = std::max(max_u, std::fabs(v.uv0[0]));
    max_v = std::max(max_v, std::fabs(v.uv0[1]));
  }
  std::printf("M1A HS03 UV0: max_u=%.3f max_v=%.3f c240=%.2f\n", max_u, max_v, b.mat_consts.c0[3]);
  check(max_u > 0.5f && max_v > 0.5f && std::fabs(b.mat_consts.c0[3] - 0.41f) < 1e-4f,
        "M1A HS03: HS_SKY_DIFF_HDRI_SHAD_1 decodes non-zero panoramic HDRI UV0s and c240=0.41 shadow floor");
}

void test_fm4_topgear_lightmap_and_skybox_parity() {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path root = "C:/Users/neri/code/crimson-shift/.local/game/disc";
  if (!fs::exists(root / "Media/Tracks/TopGear/bin.zip", ec)) return;
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  if (!shift::forzatech_render::mount_forzatech_content(vfs, root, nullptr, nullptr, &err)) return;
  auto manifest = world::make_fm4_circuit_manifest("topgear", "ribbon_03", 1u);
  world::CircuitTrackBackend backend;
  if (!backend.open_from_vfs(vfs, manifest, 0u, &err)) return;
  check(backend.lighting().skybox_index == 2u, "TopGear/ribbon_03 tod=1 parses <SkyboxIndex value=\"2\"/>");
  size_t sky_tagged = 0u;
  bool found_454_standalone = false;
  bool found_456_atlas = false;
  for (const auto& b : backend.visual_batches()) {
    const std::string eff = shift::core::upper_ascii(b.effect_name);
    if ((b.material_flags & world::kMatSky) != 0u && eff == "SKY_DIFF_1" && b.mat_consts.c5[3] >= 1.0f) {
      ++sky_tagged;
    }
    if (eff == "ROAD_BLND_DIFF_SPEC_TRILIN_3") {
      if (b.spec_map_tex_hint == "_0x00000353.bix") {
        // Live Xenos Draw #454: standalone 128x128 _0x00000357.bix with identity c116=(0,0,1,1) -> c4=(1,1,0,0).
        ft360::WorldTexture lm{};
        const bool ok_lm = backend.read_world_texture(b.light_map_tex_id, b.light_map_tex_hint, lm, nullptr);
        found_454_standalone = ok_lm && b.light_map_tex_hint == "_0x00000357.bix" && lm.width == 128u &&
                               lm.height == 128u && std::fabs(b.mat_consts.c4[0] - 1.0f) < 1e-3f;
      }
      if (b.spec_map_tex_hint == "_0x0000033d.bix") {
        // Live Xenos Draw #456: 512x512 stx.bin atlas __bundle:560 with c116=(0.96484,0.46484,0.00781,0.00781).
        ft360::WorldTexture lm{};
        const bool ok_lm = backend.read_world_texture(b.light_map_tex_id, b.light_map_tex_hint, lm, nullptr);
        found_456_atlas = ok_lm && b.light_map_tex_hint == "__bundle:560" && lm.width == 512u && lm.height == 512u &&
                          std::fabs(b.mat_consts.c4[0] - 128.0f) < 1e-2f;
      }
    }
  }
  check(sky_tagged == 2u, "TopGear/ribbon_03 keeps both SKY_DIFF_1 domes tagged 1..2 for runtime ToD switching");
  check(found_454_standalone,
        "TopGear Draw #454 left runway binds standalone 128x128 _0x00000357.bix (not unrelated 64x64 _0x00000018.bin)");
  check(
      found_456_atlas,
      "TopGear Draw #456 right runway binds 512x512 stx.bin atlas __bundle:560 (not unrelated 64x64 _0x00000016.bin)");
}

void test_fm4_p32_lemans_oid_and_camino_skybox() {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path root = "C:/Users/neri/code/crimson-shift/.local/game/disc";
  const fs::path tu = "C:/Users/neri/code/crimson-shift/.local/game/update";
  if (!fs::exists(root / "Media/Tracks/LeMans/bin.zip", ec) || !fs::exists(tu, ec)) return;
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  if (!shift::forzatech_render::mount_forzatech_content(vfs, root, &tu, nullptr, &err)) return;
  {
    auto lm_man = world::make_fm4_circuit_manifest("lemans", "ribbon_02", 0u);
    world::CircuitTrackBackend lm;
    if (lm.open_from_vfs(vfs, lm_man, 0u, &err)) {
      size_t tombstones = 0u;
      for (const auto& inst : lm.pvs_table().fm3_instances) {
        if (inst.member == 0xFFFFu) ++tombstones;
      }
      uint32_t max_oid = 0u;
      for (const auto& b : lm.visual_batches()) {
        if (b.world_oid != 0xFFFFFFFFu) max_oid = std::max(max_oid, b.world_oid);
      }
      check(lm.pvs_table().fm3_instances.size() == 10692u && tombstones == 509u && max_oid == 10691u,
            "LeMans/ribbon_02 .pvspatch preserves uncompacted 10497+195=10692 OID slots with 509 tombstones");
    }
  }
  {
    auto cj_man = world::make_fm4_circuit_manifest("crownjewel", "ribbon_00", 0u);
    world::CircuitTrackBackend cj;
    if (cj.open_from_vfs(vfs, cj_man, 0u, &err)) {
      check(std::fabs(cj.lighting().skybox_height_offset - (-900.0f)) < 1e-2f && cj.lighting().has_filmic_tone &&
                cj.lighting().has_adaptive_exp && cj.lighting().has_cockpit_exp,
            "CrownJewel (Camino Viejo) parses SkyboxHeightOffset=-900 and retail <filmicTone> + exposure curves");
      float sky_min_y = 1e9f;
      for (const auto& b : cj.visual_batches()) {
        if ((b.material_flags & world::kMatSky) != 0u && shift::core::upper_ascii(b.effect_name) == "SKY_DIFF_1") {
          for (const auto& v : b.vertices) sky_min_y = std::min(sky_min_y, v.pos[1]);
        }
      }
      check(sky_min_y < -200.0f, "CrownJewel SKY_DIFF_1 applies SkyboxHeightOffset=-900m (fixes floating valley/gaps)");
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") {
      std::string_view filter = (i + 1 < argc) ? std::string_view(argv[i + 1]) : std::string_view{};
      return run_fm4_track_corpus_gate(filter, !filter.empty());
    }
  }
  test_fm4_material_flags_sh_probes_and_pvspatch_unit();
  test_fm4_homespace03_hdri_uv_and_shadow_floor();
  test_fm4_topgear_lightmap_and_skybox_parity();
  test_fm4_p32_lemans_oid_and_camino_skybox();
  if (g_fail == 0) {
    std::printf("fm4_track_corpus_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm4_track_corpus_tests: %d FAILED\n", g_fail);
  return 1;
}
