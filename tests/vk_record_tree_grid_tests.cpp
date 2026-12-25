// Slice E2 behavioral, exactness, and structural contract tests + negative controls
// for eliminating VkRecord spikes (50k-tree shadow scan + live-driving deferred upload bursts).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "render/world_tree_grid.h"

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

struct MockTree {
  float base[3]{};
};

struct AuditResult {
  bool ok = true;
  std::string offending;
};

AuditResult verify_grid_covers_bruteforce(const std::vector<MockTree>& trees, float ex, float ez, float r,
                                          const std::vector<uint32_t>& cands) {
  std::unordered_set<uint32_t> seen;
  seen.reserve(cands.size() * 2u + 8u);
  for (uint32_t idx : cands) {
    if (!seen.insert(idx).second) return {false, "duplicate_tree_idx_" + std::to_string(idx)};
  }
  const float r2 = r * r;
  for (uint32_t i = 0u; i < uint32_t(trees.size()); ++i) {
    const float dx = trees[i].base[0] - ex;
    const float dz = trees[i].base[2] - ez;
    if (dx * dx + dz * dz <= r2 && seen.count(i) == 0u) {
      return {false, "missed_tree_idx_" + std::to_string(i)};
    }
  }
  return {true, ""};
}

AuditResult audit_shadow_tree_grid_wiring(const std::string& shadows_src) {
  const size_t fn = shadows_src.find("void Showroom::record_shadow(");
  if (fn == std::string::npos) return {false, "record_shadow_missing"};
  const size_t end = shadows_src.find("auto draw_cascade =", fn);
  const std::string body =
      (end != std::string::npos) ? shadows_src.substr(fn, end - fn) : shadows_src.substr(fn, 9000u);
  if (body.find("query_tree_radius(") == std::string::npos) {
    return {false, "shadow_tree_cache_scans_all_50k_trees_linearly"};
  }
  if (body.find("thread_local std::vector<Cand> cands") == std::string::npos) {
    return {false, "shadow_tree_cache_heap_allocs_cands_every_recenter"};
  }
  return {true, ""};
}

AuditResult audit_live_upload_budget(const std::string& upload_src) {
  const size_t fn = upload_src.find("void Showroom::pump_deferred_uploads(");
  if (fn == std::string::npos) return {false, "pump_deferred_uploads_missing"};
  const size_t end = upload_src.find("bool Showroom::rebuild_sampler(", fn);
  const std::string body = (end != std::string::npos) ? upload_src.substr(fn, end - fn) : upload_src.substr(fn, 6000u);
  if (body.find("world_draws_.empty()") == std::string::npos) {
    return {false, "pump_deferred_uploads_boosts_budget_during_live_driving"};
  }
  return {true, ""};
}

void test_flat_tree_grid_exactness_and_negative_controls() {
  std::vector<MockTree> trees(50000u);
  uint32_t rng = 0xCAFEBABEu;
  auto next_f = [&]() {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return float(rng & 0xFFFFu) / 65535.0f;
  };
  for (uint32_t i = 0u; i < trees.size(); ++i) {
    trees[i].base[0] = (next_f() * 2.0f - 1.0f) * 1400.0f;
    trees[i].base[1] = 100.0f;
    trees[i].base[2] = (next_f() * 2.0f - 1.0f) * 1400.0f;
  }

  carview::world_tree_grid::FlatTreeGrid2D grid;
  const auto tb0 = std::chrono::steady_clock::now();
  grid.build(std::span<const MockTree>(trees));
  const double build_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tb0).count();

  std::vector<uint32_t> cands;
  const auto tq0 = std::chrono::steady_clock::now();
  grid.query_radius(120.0f, -80.0f, 200.0f, cands);
  const double q_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tq0).count();

  const auto eq_in = verify_grid_covers_bruteforce(trees, 120.0f, -80.0f, 200.0f, cands);
  check(eq_in.ok, ("inner grid query missed/duplicated tree: " + eq_in.offending).c_str());
  check(cands.size() < 6000u, "inner 200m query should visit << 50k trees");

  // Overflow region beyond +/-1024 m must still return every tree within radius.
  std::vector<uint32_t> over_cands;
  grid.query_radius(1250.0f, 1250.0f, 200.0f, over_cands);
  const auto eq_ov = verify_grid_covers_bruteforce(trees, 1250.0f, 1250.0f, 200.0f, over_cands);
  check(eq_ov.ok, ("overflow grid query missed/duplicated tree: " + eq_ov.offending).c_str());

  // Negative control: dropping a valid candidate inside the 200 m radius must fail and name it.
  {
    std::vector<uint32_t> defective = cands;
    bool removed_in_range = false;
    for (size_t k = 0u; k < defective.size(); ++k) {
      const auto& t = trees[defective[k]];
      const float dx = t.base[0] - 120.0f;
      const float dz = t.base[2] - (-80.0f);
      if (dx * dx + dz * dz <= 200.0f * 200.0f) {
        defective.erase(defective.begin() + ptrdiff_t(k));
        removed_in_range = true;
        break;
      }
    }
    check(removed_in_range, "expected at least one in-range tree for negative control");
    const auto neg = verify_grid_covers_bruteforce(trees, 120.0f, -80.0f, 200.0f, defective);
    check(!neg.ok && neg.offending.find("missed_tree_idx_") != std::string::npos,
          "negative control: dropped in-range tree must be caught and named");
  }

  std::fprintf(stderr, "info: FlatTreeGrid2D(50000 trees) build=%.2f ms query(200m)=%.3f ms cands=%zu overflow=%zu\n",
               build_ms, q_ms, cands.size(), grid.overflow_count());
}

void test_structural_contracts_with_negative_controls() {
  const std::string shadows_src = read_repo_text("apps/carview/showroom_shadows.cpp");
  const std::string upload_src = read_repo_text("apps/carview/showroom_upload.cpp");

  const auto a_sh = audit_shadow_tree_grid_wiring(shadows_src);
  check(a_sh.ok, ("shadow tree grid contract failed: " + a_sh.offending).c_str());
  {
    std::string broken = shadows_src;
    if (size_t p = broken.find("query_tree_radius("); p != std::string::npos)
      broken.replace(p, 18u, "linear_scan_trees(");
    const auto neg = audit_shadow_tree_grid_wiring(broken);
    check(!neg.ok && neg.offending == "shadow_tree_cache_scans_all_50k_trees_linearly",
          "negative control: linear 50k tree scan must fail audit");
  }

  const auto a_up = audit_live_upload_budget(upload_src);
  check(a_up.ok, ("live upload budget contract failed: " + a_up.offending).c_str());
  {
    std::string broken = upload_src;
    for (size_t p = broken.find("world_draws_.empty()"); p != std::string::npos;
         p = broken.find("world_draws_.empty()", p)) {
      broken.replace(p, 20u, "true                ");
    }
    const auto neg = audit_live_upload_budget(broken);
    check(!neg.ok && neg.offending == "pump_deferred_uploads_boosts_budget_during_live_driving",
          "negative control: unbounded live deferred upload boost must fail audit");
  }
}

}  // namespace

int main() {
  test_flat_tree_grid_exactness_and_negative_controls();
  test_structural_contracts_with_negative_controls();
  if (g_fail != 0) {
    std::fprintf(stderr, "vk_record_tree_grid_tests: %d failure(s)\n", g_fail);
    return 1;
  }
  std::fprintf(stderr, "vk_record_tree_grid_tests: PASS\n");
  return 0;
}
