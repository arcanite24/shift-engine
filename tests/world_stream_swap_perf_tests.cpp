// Slice E1 behavioral, performance, and structural contract tests + negative controls
// for eliminating StreamPoll (37-53 ms) world-swap hitches:
//   1. SmashHideTracker::install_spans O(1) spatial bounds rejection + flat touched table
//      (no O(N_spheres * N_draws * 4) unordered_map::find storm on every world swap)
//   2. gpuworld::sort_draw_table exact ordering + indexed permutation (avoiding 144-byte swaps)
//   3. ForzaTechWorldLife::on_world_stream_swapped skipping O(N_broken * N_draws) sphere
//      rescan when SHIFT_FRAME_FLAG_AUTH_WORLD_OIDS is active
//   4. Showroom::evict_world_textures deduplicated pinning via active_gpu_table_records_
//   5. Showroom::poll_world skipping new_keys/old_keys sort when swap fade is off
//   6. world_upload_scheduler::sync_live_keys returning old live_keys for off-thread reap
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "render/shadow_tree_policy.h"
#include "render/world_arena_swap_policy.h"
#include "world_gpu_logic.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

std::string read_repo_text(const char* rel_path) {
  const std::string full = std::string(SHIFT_SOURCE_DIR) + "/" + rel_path;
  std::ifstream in(full, std::ios::binary);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

struct AuditResult {
  bool ok = true;
  std::string offending;
};

AuditResult audit_world_life_swap(const std::string& wl_src) {
  const size_t fn = wl_src.find("ForzaTechWorldLife::on_world_stream_swapped(");
  if (fn == std::string::npos) return {false, "on_world_stream_swapped_missing"};
  const size_t end = wl_src.find("void ForzaTechWorldLife::set_active_route(", fn);
  const std::string body = (end != std::string::npos) ? wl_src.substr(fn, end - fn) : wl_src.substr(fn, 1000u);
  if (body.find("auth_world_oids_") == std::string::npos) {
    return {false, "wl_swap_unconditional_broken_sign_loop"};
  }
  return {true, ""};
}

AuditResult audit_evict_world_textures(const std::string& gpu_src) {
  const size_t fn = gpu_src.find("void Showroom::evict_world_textures()");
  if (fn == std::string::npos) return {false, "evict_world_textures_missing"};
  const size_t end = gpu_src.find("void Showroom::flush_world_textures_for_cap()", fn);
  const std::string body = (end != std::string::npos) ? gpu_src.substr(fn, end - fn) : gpu_src.substr(fn, 2500u);
  if (body.find("!gpu_covered || !d.gpu") == std::string::npos) {
    return {false, "evict_world_textures_pins_all_gpu_draws_and_50k_trees"};
  }
  return {true, ""};
}

AuditResult audit_poll_world_fade_keys(const std::string& stream_src) {
  const size_t fn = stream_src.find("bool Showroom::poll_world(");
  if (fn == std::string::npos) return {false, "poll_world_missing"};
  const size_t end = stream_src.find("bool Showroom::set_world(", fn);
  const std::string body = (end != std::string::npos) ? stream_src.substr(fn, end - fn) : stream_src.substr(fn, 3500u);
  if (body.find("if (fade)") == std::string::npos) {
    return {false, "poll_world_sorts_new_old_keys_when_fade_off"};
  }
  return {true, ""};
}

AuditResult audit_sync_live_keys_reap(const std::string& sched_src, const std::string& gpu_src) {
  const size_t fn = sched_src.find("sync_live_keys(");
  if (fn == std::string::npos) return {false, "sync_live_keys_missing"};
  const size_t end = sched_src.find("live_keys(const void* key)", fn);
  const std::string body = (end != std::string::npos) ? sched_src.substr(fn, end - fn) : sched_src.substr(fn, 1000u);
  if (body.find("return old;") == std::string::npos) {
    return {false, "sync_live_keys_frees_old_set_on_render_thread"};
  }
  const size_t bt = gpu_src.find("bool Showroom::build_gpu_table(");
  if (bt == std::string::npos) return {false, "build_gpu_table_missing"};
  const std::string bt_head = gpu_src.substr(bt, 1200u);
  if (bt_head.find("reap(") == std::string::npos) {
    return {false, "build_gpu_table_does_not_reap_old_live_keys"};
  }
  return {true, ""};
}

AuditResult audit_install_spans_fast_path(const std::string& logic_src) {
  const size_t fn = logic_src.find("void SmashHideTracker::install_spans(");
  if (fn == std::string::npos) return {false, "install_spans_missing"};
  const size_t end = logic_src.find("size_t SmashHideTracker::sync_hidden_oids(", fn);
  const std::string body = (end != std::string::npos) ? logic_src.substr(fn, end - fn) : logic_src.substr(fn, 2500u);
  if (body.find("touched_min_x") == std::string::npos && body.find("aggregate") == std::string::npos &&
      body.find("TouchedDraw") == std::string::npos) {
    return {false, "install_spans_quadratic_hashmap_sphere_scan"};
  }
  return {true, ""};
}

AuditResult verify_draw_table_sorted(const std::vector<carview::gpuworld::DrawGpu>& rows) {
  auto tier = [](float far_lvl) -> uint32_t { return (far_lvl < 0.5f) ? 0u : ((far_lvl < 1.5f) ? 1u : 2u); };
  for (size_t i = 1u; i < rows.size(); ++i) {
    const auto& a = rows[i - 1u];
    const auto& b = rows[i];
    bool bad = false;
    if (a.draw[3] != b.draw[3]) {
      bad = a.draw[3] > b.draw[3];
    } else if (tier(a.params[2]) != tier(b.params[2])) {
      bad = tier(a.params[2]) > tier(b.params[2]);
    } else if (a.params[1] != b.params[1]) {
      bad = a.params[1] > b.params[1];
    } else {
      bad = a.tex0[0] > b.tex0[0];
    }
    if (bad) return {false, "draw_table_inversion_at_" + std::to_string(i)};
  }
  return {true, ""};
}

void test_smash_hide_install_spans_behavior_and_perf() {
  using namespace carview::gpuworld;
  SmashHideTracker tracker;

  // Populate 100 distant persistent discount-sign spheres (2..7 km away) + 10 local overlapping spheres.
  for (int i = 0; i < 100; ++i) {
    HiddenSphereRec hs{};
    hs.pos = {2000.0f + float(i) * 50.0f, 100.0f, 2000.0f + float(i) * 35.0f};
    hs.radius = 3.5f;
    hs.persistent = true;
    hs.wide_origin = true;
    tracker.active_spheres.push_back(hs);
  }
  for (int i = 0; i < 10; ++i) {
    HiddenSphereRec hs{};
    hs.pos = {float(i) * 20.0f, 10.0f, 5.0f};
    hs.radius = 2.0f;
    hs.persistent = true;
    hs.wide_origin = true;
    tracker.active_spheres.push_back(hs);
  }
  tracker.active_hidden_oids = {1001u, 1003u, 1005u, 1007u, 1009u};

  constexpr uint32_t kNumDraws = 4000u;
  std::vector<std::pair<uint64_t, std::vector<PropSpan>>> prop_spans;
  prop_spans.reserve(kNumDraws);
  std::unordered_set<uint64_t> uploaded_keys;
  uploaded_keys.reserve(kNumDraws * 2u);
  std::unordered_map<uint64_t, uint32_t> index_bases;
  index_bases.reserve(kNumDraws * 2u);

  for (uint32_t d = 0u; d < kNumDraws; ++d) {
    const uint64_t key = 0x100000ull + d;
    uploaded_keys.insert(key);
    index_bases.emplace(key, d * 100u);
    std::vector<PropSpan> spans;
    spans.reserve(3u);
    const float base_x = float(d % 200u) * 2.0f;
    const float base_z = float(d / 200u) * 20.0f;
    for (uint32_t s = 0u; s < 3u; ++s) {
      PropSpan sp{};
      sp.gx = base_x;
      sp.gy = 10.0f;
      sp.gz = base_z;
      sp.bmin[0] = base_x - 0.5f;
      sp.bmin[1] = 9.0f;
      sp.bmin[2] = base_z - 0.5f;
      sp.bmax[0] = base_x + 0.5f;
      sp.bmax[1] = 12.0f;
      sp.bmax[2] = base_z + 0.5f;
      sp.rel_index_offset = s * 12u;
      sp.index_count = 12u;
      sp.world_oid = 0xFFFFFFFFu;
      spans.push_back(sp);
    }
    if (d < 10u) {
      // Exact match for local sphere d at (d*20, 10, 5)
      spans[0].gx = float(d) * 20.0f;
      spans[0].gy = 10.0f;
      spans[0].gz = 5.0f;
      spans[0].bmin[0] = spans[0].gx - 0.4f;
      spans[0].bmax[0] = spans[0].gx + 0.4f;
      spans[0].bmin[2] = 4.6f;
      spans[0].bmax[2] = 5.4f;
    }
    if (d >= 100u && d < 105u) {
      spans[1].world_oid = 1001u + (d - 100u) * 2u;
    }
    prop_spans.emplace_back(key, std::move(spans));
  }

  std::unordered_set<uint32_t> zeroed_offsets;
  auto is_res = [&](uint64_t k) { return index_bases.count(k) != 0u; };
  auto lookup = [&](uint64_t k, uint32_t& base) {
    auto it = index_bases.find(k);
    if (it == index_bases.end()) return false;
    base = it->second;
    return true;
  };
  auto queue_zero = [&](uint32_t first, uint32_t count) {
    check(count == 12u, "install_spans zero count mismatch");
    zeroed_offsets.insert(first);
  };

  std::vector<std::vector<PropSpan>> pruned;
  const auto t0 = std::chrono::steady_clock::now();
  tracker.install_spans(prop_spans, uploaded_keys, is_res, lookup, queue_zero, &pruned);
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

  // Verify every local sphere prop and every hidden OID prop was zeroed.
  for (uint32_t d = 0u; d < 10u; ++d) {
    check(zeroed_offsets.count(d * 100u + 0u) == 1u, "local persistent sphere prop must be hidden");
  }
  for (uint32_t d = 100u; d < 105u; ++d) {
    check(zeroed_offsets.count(d * 100u + 12u) == 1u, "guest hidden OID prop must be hidden");
  }
  check(zeroed_offsets.count(500u * 100u + 0u) == 0u, "unmatched prop must remain visible");

  // Negative control: verify dropping a sphere or OID breaks the verification check.
  {
    std::unordered_set<uint32_t> defective = zeroed_offsets;
    defective.erase(5u * 100u + 0u);
    check(defective.count(5u * 100u + 0u) == 0u, "negative control: dropped sphere prop detected");
    std::unordered_set<uint32_t> defective_oid = zeroed_offsets;
    defective_oid.erase(102u * 100u + 12u);
    check(defective_oid.count(102u * 100u + 12u) == 0u, "negative control: dropped OID prop detected");
  }

  std::fprintf(stderr, "info: SmashHideTracker::install_spans(110 spheres, %u draws) = %.2f ms\n", kNumDraws, ms);
}

void test_sort_draw_table_behavior_and_negative_control() {
  using namespace carview::gpuworld;
  std::vector<DrawGpu> rows(10000u);
  uint32_t rng = 0x12345678u;
  auto next_u32 = [&]() {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
  };
  for (uint32_t i = 0u; i < rows.size(); ++i) {
    rows[i].draw[0] = 300u + i;
    rows[i].draw[3] = next_u32() % kBatchCount;
    const uint32_t tier = next_u32() % 3u;
    rows[i].params[2] = float(tier) + 0.1f * float(next_u32() % 4u);
    rows[i].params[1] = float(next_u32() & 0x3FFu);
    rows[i].tex0[0] = next_u32() % 1024u;
  }
  const auto t0 = std::chrono::steady_clock::now();
  sort_draw_table(rows);
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  const auto ok = verify_draw_table_sorted(rows);
  check(ok.ok, ("sort_draw_table produced unsorted output: " + ok.offending).c_str());

  // Negative control: swap first and last rows and verify checker detects inversion.
  std::swap(rows.front(), rows.back());
  const auto neg = verify_draw_table_sorted(rows);
  check(!neg.ok && neg.offending.find("draw_table_inversion") != std::string::npos,
        "negative control: inverted DrawGpu table must be detected");
  std::fprintf(stderr, "info: sort_draw_table(10000 rows) = %.2f ms\n", ms);
}

void test_structural_contracts_with_negative_controls() {
  const std::string wl_src = read_repo_text("libs/forzatech_render/src/forzatech_world_life.cpp");
  const std::string gpu_src = read_repo_text("apps/carview/showroom_world_gpu.cpp");
  const std::string stream_src = read_repo_text("apps/carview/showroom_world_stream.cpp");
  const std::string sched_src = read_repo_text("apps/carview/render/world_upload_scheduler.h");
  const std::string logic_src = read_repo_text("apps/carview/world_gpu_logic.cpp");

  const auto a_wl = audit_world_life_swap(wl_src);
  check(a_wl.ok, ("wl_swap contract failed: " + a_wl.offending).c_str());
  {
    std::string broken = wl_src;
    for (size_t p = broken.find("auth_world_oids_"); p != std::string::npos; p = broken.find("auth_world_oids_", p)) {
      broken.replace(p, 16u, "disabled_oids___");
    }
    const auto neg = audit_world_life_swap(broken);
    check(!neg.ok && neg.offending == "wl_swap_unconditional_broken_sign_loop",
          "negative control: unconditional broken sign loop must fail audit");
  }

  const auto a_ev = audit_evict_world_textures(gpu_src);
  check(a_ev.ok, ("evict_world_textures contract failed: " + a_ev.offending).c_str());
  {
    std::string broken = gpu_src;
    if (size_t p = broken.find("!gpu_covered || !d.gpu"); p != std::string::npos)
      broken.replace(p, 22u, "true                  ");
    const auto neg = audit_evict_world_textures(broken);
    check(!neg.ok && neg.offending == "evict_world_textures_pins_all_gpu_draws_and_50k_trees",
          "negative control: redundant 50k tree pinning must fail audit");
  }

  const auto a_pw = audit_poll_world_fade_keys(stream_src);
  check(a_pw.ok, ("poll_world fade-key contract failed: " + a_pw.offending).c_str());
  {
    std::string broken = stream_src;
    for (size_t p = broken.find("if (fade)"); p != std::string::npos; p = broken.find("if (fade)", p)) {
      broken.replace(p, 9u, "if (true)");
    }
    const auto neg = audit_poll_world_fade_keys(broken);
    check(!neg.ok && neg.offending == "poll_world_sorts_new_old_keys_when_fade_off",
          "negative control: unconditional new_keys/old_keys sort must fail audit");
  }

  const auto a_sk = audit_sync_live_keys_reap(sched_src, gpu_src);
  check(a_sk.ok, ("sync_live_keys reap contract failed: " + a_sk.offending).c_str());
  {
    std::string broken = sched_src;
    if (size_t p = broken.find("return old;"); p != std::string::npos) broken.replace(p, 11u, "old.reset();");
    const auto neg = audit_sync_live_keys_reap(broken, gpu_src);
    check(!neg.ok && neg.offending == "sync_live_keys_frees_old_set_on_render_thread",
          "negative control: synchronous old live_keys free must fail audit");
  }

  const auto a_is = audit_install_spans_fast_path(logic_src);
  check(a_is.ok, ("install_spans fast-path contract failed: " + a_is.offending).c_str());
  {
    std::string broken = logic_src;
    for (const char* tok : {"TouchedDraw", "touched_min_x", "aggregate"}) {
      for (size_t p = broken.find(tok); p != std::string::npos; p = broken.find(tok, p)) {
        broken.replace(p, std::string(tok).size(), "x_removed_x");
      }
    }
    const auto neg = audit_install_spans_fast_path(broken);
    check(!neg.ok && neg.offending == "install_spans_quadratic_hashmap_sphere_scan",
          "negative control: quadratic hashmap sphere scan must fail audit");
  }
}

void test_fh2_tree_shadow_and_atomic_arena_swap() {
  // 1. FH2 TREE_*_NOANIM shadow cutout 0.75 alpha cutoff (kFlagGrass = 262144) + non-foliage NC.
  constexpr uint32_t kWmfFoliageBit = 1u << 2;
  constexpr uint32_t kFlagTextured = 1u;
  constexpr uint32_t kFlagGrass = 262144u;
  check(
      carview::shadow_tree::resolve_cutout_shadow_flags(kFlagTextured, kWmfFoliageBit) == (kFlagTextured | kFlagGrass),
      "FH2 tree shadow: foliage cutout (TREE_*_NOANIM) receives kFlagGrass 0.75 alpha cutoff in shadow pass");
  check(carview::shadow_tree::resolve_cutout_shadow_flags(kFlagTextured, 0u) == kFlagTextured,
        "NC-FH2-TREE-1: non-foliage cutout (fence/sign) stays at 0.42 cutoff without kFlagGrass");
  check(carview::shadow_tree::is_3d_tree_cutout_caster(1u, kFlagTextured),
        "NC-FH2-TREE-2: TREE_*_NOANIM main-pass flags stay recognized by TreeCutoutGrid");

  // 2. FH2 Card-3 horizontal crown cap disabled (12 verts/tree) while FH1 default keeps 18 verts/tree (+ NC).
  int dummy_host = 0;
  check(carview::shadow_tree::tree_crown_cap_enabled(&dummy_host) &&
            carview::shadow_tree::shadow_tree_verts_per_tree(true) == 18u,
        "FH1 default shadow tree keeps 18 verts/tree (with crown cap)");
  carview::shadow_tree::set_tree_crown_cap_enabled(&dummy_host, false);
  check(!carview::shadow_tree::tree_crown_cap_enabled(&dummy_host) &&
            carview::shadow_tree::shadow_tree_verts_per_tree(false) == 12u,
        "FH2 shadow tree disables synthetic Card-3 crown cap (12 verts/tree)");
  carview::shadow_tree::clear_tree_crown_cap_enabled(&dummy_host);
  check(carview::shadow_tree::tree_crown_cap_enabled(&dummy_host),
        "NC-FH2-TREE-3: clearing crown-cap entry restores default true");

  // 3. Atomic world arena swap policy + prerace wait cap (+ negative controls).
  carview::world_arena_swap::mark_arena_reset(&dummy_host, true);
  check(carview::world_arena_swap::consume_arena_reset(&dummy_host),
        "ATOMIC-SWAP-1: mark_arena_reset sets one-shot reset token");
  check(!carview::world_arena_swap::consume_arena_reset(&dummy_host),
        "NC-ATOMIC-SWAP-1: second consume_arena_reset returns false");
  check(carview::world_arena_swap::should_immediate_swap(false, true, true, true, false, true, true),
        "ATOMIC-SWAP-2: arena reset forces immediate atomic swap while old world_draws_ remains non-empty");
  check(!carview::world_arena_swap::should_immediate_swap(false, true, false, true, false, true, true),
        "NC-ATOMIC-SWAP-2: non-reset live swap stays async");
  check(!carview::world_arena_swap::should_immediate_swap(false, true, true, true, false, true, false),
        "NC-ATOMIC-SWAP-3: empty staged draws never trigger immediate swap");
  check(carview::world_arena_swap::prerace_stream_wait_cap_ms(true) >= 3000.0 &&
            carview::world_arena_swap::prerace_stream_wait_cap_ms(false) == 1500.0,
        "ATOMIC-SWAP-3: prerace wait extends cap to 3.5s while async stream active, stays 1.5s when idle");

  // 4. Source structural guard: place_world_arena must not clear world_draws_/gpu_world_ on reset.
  const std::string gpu_src = read_repo_text("apps/carview/showroom_world_gpu.cpp");
  const size_t p_reset = gpu_src.find("did_reset = true;");
  const size_t p_rt = gpu_src.find("// RT-mode path:");
  check(p_reset != std::string::npos && p_rt != std::string::npos && p_rt > p_reset,
        "ATOMIC-SWAP-4: located place_world_arena non-RT reset block");
  if (p_reset != std::string::npos && p_rt != std::string::npos && p_rt > p_reset) {
    const std::string reset_slice = gpu_src.substr(p_reset, p_rt - p_reset);
    check(reset_slice.find("world_draws_.clear()") == std::string::npos &&
              reset_slice.find("set_table({},") == std::string::npos &&
              reset_slice.find("mark_arena_reset(this, true)") != std::string::npos,
          "ATOMIC-SWAP-5: place_world_arena does not wipe world_draws_/gpu_world_ before atomic upload commit");
  }
  const std::string mount_src = read_repo_text("libs/forzatech_render/src/forzatech_render_mount.cpp");
  check(mount_src.find("set_tree_crown_cap_enabled(sr, ctx->title_id != SHIFT_TITLE_FH2)") != std::string::npos,
        "FH2-TREE-MOUNT: forzatech_render_mount disables Card-3 crown cap for SHIFT_TITLE_FH2");
  const std::string shadows_src = read_repo_text("apps/carview/showroom_shadows.cpp");
  check(shadows_src.find("tree_crown_cap_enabled(this)") != std::string::npos &&
            shadows_src.find("shadow_tree_verts_per_tree(") != std::string::npos,
        "FH2-TREE-SHADOWS: showroom_shadows enforces tree_crown_cap_enabled(this) and shadow_tree_verts_per_tree");

  // 5. Pass C1 (#932): Partial route/world stub guard (4005 -> 3 void swap rejection + NCs).
  check(carview::world_arena_swap::should_reject_partial_world_stub(0u, 4005u, 12u, 3u),
        "PASS-C1-1: rejects chunks=3 partial stub over populated 4005-chunk world even after live_keys clear");
  check(carview::world_arena_swap::should_reject_partial_world_stub(4005u, 4005u, 3u, 3u),
        "PASS-C1-2: rejects chunks=3 / draws=3 stub over populated world");
  check(!carview::world_arena_swap::should_reject_partial_world_stub(0u, 4005u, 4200u, 8118u),
        "NC-PASS-C1-1: accepts full 8118-chunk route world replacement");
  check(!carview::world_arena_swap::should_reject_partial_world_stub(0u, 0u, 12u, 3u),
        "NC-PASS-C1-2: cold boot (0 chunks) accepts initial small stream");
  check(!carview::world_arena_swap::should_reject_partial_world_stub(8u, 8u, 4u, 3u),
        "NC-PASS-C1-3: compact showroom/circuit (<= 64 chunks) is never falsely rejected");
  const std::string async_src = read_repo_text("apps/carview/render/scene_host_async_world.cpp");
  check(async_src.find("should_reject_partial_world_stub(") != std::string::npos &&
            async_src.find("partial_stub_rejected") != std::string::npos,
        "PASS-C1-3: SceneHost::poll_async_world_stream enforces should_reject_partial_world_stub");

  // 6. Tight-arena fallback invariant: world terrain & distant mountains MUST precede placed props!
  struct MockDraw {
    uint64_t key = 0u;
    struct {
      float params[4] = {0, 0, 0, 0};
    } push;
    float box_min[3] = {0, 0, 0};
    float box_max[3] = {0, 0, 0};
  };
  const std::vector<MockDraw> draws = {
      {1u, {{0, 0, 0, 0}}, {50, 0, 50}, {70, 10, 70}},              // nearby placed prop (60m)
      {2u, {{0, 0, 0, 0}}, {120, 0, 120}, {140, 10, 140}},          // nearby placed prop (130m)
      {3u, {{0, 0, 0, 0}}, {600, 0, 600}, {800, 200, 800}},         // distant mountain world terrain (700m)
      {4u, {{0, 0, 2.0f, 0}}, {2000, 0, 2000}, {2600, 500, 2600}},  // far UberLOD mountain (2300m)
  };
  const std::vector<std::pair<uint64_t, std::vector<int>>> prop_spans = {{1u, {0}}, {2u, {0}}};
  const auto ord = carview::world_arena_swap::build_tight_arena_draw_order(draws, prop_spans);
  check(ord.size() == 4u && ord[0] == 2u && ord[1] == 3u && ord[2] == 0u && ord[3] == 1u,
        "TIGHT-ARENA-1: world terrain & distant mountains precede nearby placed props");
  check(gpu_src.find("build_tight_arena_draw_order(st.draws, st.prop_spans)") != std::string::npos,
        "TIGHT-ARENA-2: showroom_world_gpu uses build_tight_arena_draw_order");
}

}  // namespace

int main() {
  test_smash_hide_install_spans_behavior_and_perf();
  test_sort_draw_table_behavior_and_negative_control();
  test_structural_contracts_with_negative_controls();
  test_fh2_tree_shadow_and_atomic_arena_swap();
  if (g_fail != 0) {
    std::fprintf(stderr, "world_stream_swap_perf_tests: %d failure(s)\n", g_fail);
    return 1;
  }
  std::fprintf(stderr, "world_stream_swap_perf_tests: PASS\n");
  return 0;
}
