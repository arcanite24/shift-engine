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

#include "fh1data/rmb.h"
#include "forzatech_content_mount.h"
#include "shift/core/io_utils.h"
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

  // NC-S1: drop Fujimi crosswalk mask secondary sampler -> MUST fail loudly naming mesh + effect + slot!
  {
    shift::parity_audit::FxobjContractMap contracts;
    shift::parity_audit::FxobjContract c{};
    c.effect_key = "RDLINE_DIFF_SPEC_MASK_2";
    c.parsed = true;
    c.ps_material_samplers = {{0, "DiffuseSampler"}, {1, "CrosswalkMaskSampler"}};
    contracts[c.effect_key] = c;

    world::WorldVisualBatch cw{};
    cw.effect_name = "RDLINE_DIFF_SPEC_MASK_2";
    cw.material_flags = world::kMatTextured | world::kMatRoad;
    cw.tex_record_id = 0x80000001u;
    cw.tex_member_hint = "__bundle:1";
    cw.rmb_member = 42;
    cw.vertices.resize(3u);
    cw.indices = {0u, 1u, 2u};
    // Secondary CrosswalkMaskSampler intentionally dropped (splat == 0 && hint empty).
    const std::array<world::WorldVisualBatch, 1> arr{cw};
    shift::parity_audit::TextureDecodeCache nc_cache;
    shift::parity_audit::WorldStaticAuditReport nc_rep{};
    shift::parity_audit::audit_world_visual_batches(stub, arr, "FujimiKaido/crosswalk", nc_cache, nc_rep, &contracts,
                                                    true);
    check(!nc_rep.ok() && nc_rep.missing_ctab_samplers == 1u && !nc_rep.failures.empty() &&
              nc_rep.failures[0].find("FujimiKaido/crosswalk") != std::string::npos &&
              nc_rep.failures[0].find("CrosswalkMaskSampler") != std::string::npos &&
              nc_rep.failures[0].find("s1") != std::string::npos,
          "C1A NC-S1: dropped Fujimi crosswalk mask sampler fails loudly naming mesh + slot");
  }

  // NC-S2: unmapped FM3 track .fxobj effect -> MUST fail loudly naming exact effect!
  {
    auto bad = ok_batches;
    bad[0].effect_name = "FM3_UNMAPPED_CUSTOM_99";
    shift::parity_audit::TextureDecodeCache nc_cache;
    shift::parity_audit::WorldStaticAuditReport nc_rep{};
    shift::parity_audit::audit_world_visual_batches(stub, bad, "nc_s2_fm3", nc_cache, nc_rep, nullptr, true);
    check(!nc_rep.ok() && nc_rep.unmapped_fxobj_effects == 1u && !nc_rep.failures.empty() &&
              nc_rep.failures[0].find("FM3_UNMAPPED_CUSTOM_99") != std::string::npos,
          "C1A NC-S2: unmapped FM3 track effect fails loudly naming exact effect");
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
  size_t total_ctab_checked = 0u;
  size_t total_white = 0u;
  size_t total_layer_fb = 0u;
  size_t total_missing_ctab = 0u;
  size_t total_unmapped_fx = 0u;
  size_t cubemap_case_mismatches = 0u;
  bool live_nc_checked = false;
  std::map<std::string, size_t> missing_sampler_by_effect;
  std::set<std::string> unmapped_effects;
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

void audit_amalfi_anim_flags(const world::CircuitTrackBackend& backend, const std::string& scope,
                             std::vector<std::string>& out_failures) {
  size_t flag_batches = 0u;
  for (const auto& b : backend.visual_batches()) {
    const std::string eu = shift::core::upper_ascii(b.effect_name);
    if (eu.rfind("ANIM_FLAG_", 0) != 0 || eu.rfind("ANIM_FLAGPOLE", 0) == 0 || eu.find("_BUMP") == std::string::npos) {
      continue;
    }
    ++flag_batches;
    if (b.normal_map_tex_hint.empty() || b.tex_member_hint == b.normal_map_tex_hint) {
      out_failures.push_back(scope + ": " + b.effect_name + " missing s0/s1 FlagBump/Diffuse swap");
    }
    if (eu.find("_NOLM") != std::string::npos && !b.light_map_tex_hint.empty()) {
      out_failures.push_back(scope + ": " + b.effect_name + " picked up stale light_map_tex_hint");
    }
  }
  if (flag_batches == 0u) out_failures.push_back(scope + ": 0 ANIM_FLAG_*_BUMP batches found");
}

void audit_fm3_track(const shift::vfs::VirtualFileSystem& vfs, const char* track_name, bool is_studio, bool strict_v2,
                     Fm3TrackCorpusStats& stats) {
  auto ribs = discover_track_ribbons_in_vfs(vfs, track_name);
  if (ribs.empty()) ribs.push_back("ribbon_00");

  // Load this track's exact retail .fxobj CTAB contracts directly from its bin.zip.
  shift::parity_audit::FxobjContractMap fx_contracts;
  const std::string bin_vp = "media/tracks/" + shift::core::lower_ascii(track_name) + "/bin.zip";
  shift::vfs::StreamingZipArchive tzip;
  if (tzip.open(vfs, bin_vp, nullptr)) {
    (void)shift::parity_audit::load_fxobj_contracts_from_zip(tzip, fx_contracts);
  }
  (void)shift::parity_audit::load_fxobj_contracts_from_vfs(vfs, "media/shaders/track", fx_contracts);

  // Case-insensitive VFS path check: staticCarCubemap.xpr vs staticcarcubemap.xpr.
  const std::string lo_track = shift::core::lower_ascii(track_name);
  const std::string mixed_cm = "media/tracks/" + std::string(track_name) + "/staticCarCubemap.xpr";
  const std::string lower_cm = "media/tracks/" + lo_track + "/staticcarcubemap.xpr";
  if (vfs.exists(mixed_cm) != vfs.exists(lower_cm)) {
    ++stats.cubemap_case_mismatches;
    if (stats.all_failures.size() < 64u) {
      stats.all_failures.push_back(std::string(track_name) + ": VFS case mismatch on staticCarCubemap.xpr");
    }
  }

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
      size_t stx_lm_atlas = 0u;
      size_t collided_64_lm = 0u;
      for (const auto& b : backend.visual_batches()) {
        if (b.world_oid != 0xFFFFFFFFu) ++oid_tagged;
        if (!b.light_map_tex_hint.empty()) {
          if (b.light_map_tex_hint.rfind("__bundle:", 0) == 0) ++stx_lm_atlas;
          if (b.light_map_tex_hint.rfind("_0x0000000", 0) == 0 && b.light_map_tex_hint.ends_with(".bin"))
            ++collided_64_lm;
        }
      }
      if (oid_tagged == 0u) {
        stats.all_failures.push_back(std::string(track_name) + "/" + rib +
                                     ": FPVS 0x18 circuit emitted 0 world_oid-tagged batches");
      }
      if (collided_64_lm > 0u) {
        stats.all_failures.push_back(std::string(track_name) + "/" + rib + ": " + std::to_string(collided_64_lm) +
                                     " batches collided with standalone 64x64 _0x0000000*.bin instead of STX atlas");
      }
      if (stx_lm_atlas == 0u && shift::core::lower_ascii(track_name) == "amalfigp") {
        stats.all_failures.push_back(std::string(track_name) + "/" + rib + ": 0 STX lightmap atlases resolved");
      }
      if (shift::core::lower_ascii(track_name) == "amalfigp") {
        audit_amalfi_anim_flags(backend, std::string(track_name) + "/" + rib, stats.all_failures);
      }
    }
    shift::parity_audit::TextureDecodeCache cache;
    shift::parity_audit::WorldStaticAuditReport rep{};
    const std::string scope = std::string(track_name) + "/" + rib;
    shift::parity_audit::audit_world_visual_batches(backend, backend.visual_batches(), scope, cache, rep, &fx_contracts,
                                                    strict_v2);
    stats.total_batches += rep.total_batches;
    stats.total_ctab_checked += rep.ctab_contracts_checked;
    stats.total_white += rep.placeholder_white_draws;
    stats.total_layer_fb += rep.layer_fallback_draws;
    stats.total_missing_ctab += rep.missing_ctab_samplers;
    stats.total_unmapped_fx += rep.unmapped_fxobj_effects;
    for (const auto& [k, cnt] : rep.missing_sampler_by_effect) stats.missing_sampler_by_effect[k] += cnt;
    for (const auto& u : rep.unmapped_effects_set) stats.unmapped_effects.insert(u);
    for (const auto& f : rep.failures) {
      if (stats.all_failures.size() < 64u) stats.all_failures.push_back(f);
    }
    if (rep.ok() && rep.total_batches > 0u) {
      ++stats.ribbons_ok;
      any_rib_ok = true;
      if (!stats.live_nc_checked && !is_studio) run_live_fm3_negative_control(backend, scope, stats.live_nc_checked);
    }
  }
  for (const auto& vp : vfs.list_files("media/tracks/" + lo_track)) {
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

int run_fm3_track_corpus_gate(bool strict_v2) {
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
  for (const char* t : kDisc1Circuits) audit_fm3_track(vfs, t, false, strict_v2, stats);
  if (!disc2.empty()) {
    for (const char* t : kDisc2Circuits) audit_fm3_track(vfs, t, false, strict_v2, stats);
  }
  for (const char* s : kUiStudios) audit_fm3_track(vfs, s, true, strict_v2, stats);

  const size_t expected_circuits = disc2.empty() ? 17u : 23u;
  std::printf(
      "C1A FM3 tracks audit: circuits=%zu/%zu ribbons_ok=%zu studios=%zu/6 batches=%zu ctab=%zu white=%zu "
      "layer_fb=%zu missing_ctab=%zu unmapped_fx=%zu cm_case=%zu brakemarkers=%zu\n",
      stats.circuits_ok, expected_circuits, stats.ribbons_ok, stats.studios_ok, stats.total_batches,
      stats.total_ctab_checked, stats.total_white, stats.total_layer_fb, stats.total_missing_ctab,
      stats.total_unmapped_fx, stats.cubemap_case_mismatches, stats.brakemarker_files);
  for (const auto& [k, cnt] : stats.missing_sampler_by_effect) {
    std::fprintf(stderr, "  FM3_MISSING_CTAB_SAMPLER: %s count=%zu\n", k.c_str(), cnt);
  }
  for (const auto& u : stats.unmapped_effects) {
    std::fprintf(stderr, "  FM3_UNMAPPED_EFFECT: %s\n", u.c_str());
  }
  for (const auto& f : stats.all_failures) std::fprintf(stderr, "  C1A_FAIL: %s\n", f.c_str());

  check(stats.live_nc_checked, "C1A corpus: live FM3 negative control executed");
  check(stats.circuits_ok == expected_circuits, "C1A corpus: 100% FM3 circuits open & decode cleanly");
  check(stats.studios_ok == 6u, "C1A corpus: all 6 FM3 UI studios open & decode cleanly");
  check(
      stats.total_white == 0u && stats.total_layer_fb == 0u && stats.total_missing_ctab == 0u &&
          stats.total_unmapped_fx == 0u && stats.cubemap_case_mismatches == 0u && stats.all_failures.empty(),
      "C1A corpus: 0 white/fallback/missing-CTAB/unmapped/cubemap-case defects across all FM3 tracks/ribbons/studios");
  return g_fail == 0 ? 0 : 1;
}

void test_pass_d4b_crownjewel_grandstand_contracts() {
  // Retail FM3 diff_spec_ovly_2.fxobj VS: POSITION0@0, NORMAL0@12, TEXCOORD1(Diff)@16, TEXCOORD0(Ovly)@20,
  // TEXCOORD2(LM)@24 (28B). Generic 28B layout previously routed offset 24 to colour and dropped LightMap UV.
  const auto ov_layout = fh1::rmb_vertex_layout("DIFF_SPEC_OVLY_2", 28u);
  check(ov_layout.known && ov_layout.normal == 12 && ov_layout.texcoord[0] == 16 && ov_layout.texcoord[1] == 20 &&
            ov_layout.texcoord[2] == 24 && ov_layout.colour == -1,
        "Pass D4b: DIFF_SPEC_OVLY_2 28B layout preserves TEXCOORD2(LightMap)@24 without aliasing colour");

  // Negative control: 28B generic layout without DIFF_SPEC_OVLY_2 entry would have colour == 24 and texcoord[2] == -1.
  const auto gen_layout = fh1::rmb_vertex_layout("DIFF_1", 28u);
  check(gen_layout.texcoord[2] == -1 && gen_layout.colour == 24,
        "Pass D4b NC: generic 28B layout differs from DIFF_SPEC_OVLY_2");

  // Shader contract: DIFF_NoLM_VCLR_1 / DIFF_SPEC_VERT_noLM_1 have zero shadow map sampler (no min(..., fm3_sh_irrad)).
  std::string tr_src;
  const std::filesystem::path repo_root = std::filesystem::path(__FILE__).parent_path().parent_path();
  check(shift::core::read_text_file(repo_root / "apps/carview/shaders/world_families/world_terrain_road_family.glsl",
                                    tr_src),
        "Pass D4b: read world_terrain_road_family.glsl");
  check(tr_src.find("light = mix(fm3_dark, fm3_light, clamp(v_colour.rgb, vec3(0.0), vec3(1.0)));") !=
                std::string::npos &&
            tr_src.find("min(mix(fm3_dark, fm3_light, clamp(v_colour.rgb, vec3(0.0), vec3(1.0))), fm3_sh_irrad)") ==
                std::string::npos,
        "Pass D4b: FM3 kFlagVertexLit omits non-retail shadow-map min(..., fm3_sh_irrad) clamp");
  check(tr_src.find("fm3_overlay(fm3_to_eval(ov_tex), fm3_to_eval(t.rgb))") != std::string::npos,
        "Pass D4b: DIFF_SPEC_OVLY_2 evaluates retail Photoshop Overlay blend in gamma space");
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  bool strict_v2 = true;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "--corpus" || arg == "--strict-v2") corpus = true;
  }
  if (corpus) return run_fm3_track_corpus_gate(strict_v2);
  test_fm3_track_material_contracts_and_negative_controls();
  test_pass_d4b_crownjewel_grandstand_contracts();
  if (g_fail == 0) {
    std::printf("fm3_track_static_parity_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm3_track_static_parity_tests: %d FAILED\n", g_fail);
  return 1;
}
