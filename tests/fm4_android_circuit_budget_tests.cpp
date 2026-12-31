// Wave 5 engine tests: Android monolithic-circuit memory budgeting (PhysicsTrack 1,782
// .bix textures, Bernese Alps, Le Mans), SLOD LRU ceiling, 16 KiB PT_LOAD linker flag,
// and negative controls proving the old 1,536-texture / 96 MiB open-world cap thrashes.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "render/mobile_circuit_budget.h"
#include "world_texture_lru.h"

namespace {

int g_failures = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

std::string read_repo_file(const char* rel) {
  const std::filesystem::path p = std::filesystem::path(SHIFT_SOURCE_ROOT) / rel;
  std::ifstream f(p, std::ios::binary);
  if (!f) return {};
  std::ostringstream oss;
  oss << f.rdbuf();
  return oss.str();
}

void test_dense_fm4_circuits_fit_mobile_budget_without_thrash() {
  constexpr uint64_t kMiB = 1ULL << 20;
  constexpr uint64_t kGiB = 1ULL << 30;

  // Real FM4 circuit demands (PhysicsTrack = 1,782 .bix textures; Bernese Alps = 43,407 batches; Le Mans).
  const carview::modern::CircuitMemoryDemand physics_track{1782u, 118ULL * kMiB, 112ULL * kMiB, 21500u, 2u};
  const carview::modern::CircuitMemoryDemand bernese_alps{1640u, 142ULL * kMiB, 138ULL * kMiB, 43407u, 2u};
  const carview::modern::CircuitMemoryDemand le_mans{1710u, 136ULL * kMiB, 128ULL * kMiB, 34000u, 2u};

  const auto plan_8g = carview::modern::plan_mobile_circuit_budget(8ULL * kGiB, false, true);
  check(plan_8g.texture_lru_count >= 1782u && plan_8g.texture_lru_count <= carview::modern::kAndroidBindlessSafeCeiling,
        "8 GiB Android monolithic circuit LRU count fits PhysicsTrack within 4096 bindless ceiling");
  check(plan_8g.texture_cap == carview::modern::TextureCap::k1024, "8 GiB Android circuit applies k1024 mip-cap");
  check(plan_8g.max_cached_slod_car_keys == 2u, "SLOD LRU ceiling stays at 2 cars");

  const auto fit_pt = carview::modern::evaluate_mobile_circuit_fit(plan_8g, physics_track);
  const auto fit_alps = carview::modern::evaluate_mobile_circuit_fit(plan_8g, bernese_alps);
  const auto fit_lm = carview::modern::evaluate_mobile_circuit_fit(plan_8g, le_mans);
  check(fit_pt.fits && fit_pt.estimated_skipped_draws == 0u && !fit_pt.lru_thrash_risk,
        "PhysicsTrack (1,782 textures) fits 8 GiB mobile circuit budget with 0 skipped draws and 0 thrash");
  check(fit_alps.fits && fit_alps.estimated_skipped_draws == 0u && !fit_alps.lru_thrash_risk,
        "Bernese Alps (43,407 batches) fits 8 GiB mobile circuit budget with 0 skipped draws");
  check(fit_lm.fits && fit_lm.estimated_skipped_draws == 0u && !fit_lm.lru_thrash_risk,
        "Le Mans fits 8 GiB mobile circuit budget with 0 skipped draws");

  // 4 GiB mobile tier uses k512 mip-cap so PhysicsTrack texture footprint stays under budget.
  const auto plan_4g = carview::modern::plan_mobile_circuit_budget(4ULL * kGiB, false, true);
  check(plan_4g.texture_cap == carview::modern::TextureCap::k512 && plan_4g.texture_lru_count >= 1782u,
        "4 GiB Android circuit switches to k512 mip-cap and keeps texture_lru_count >= 1,782");

  // Exercise actual WorldTextureLru with 1,782 PhysicsTrack textures across 3 steady-state frames: 0 evictions/reuploads!
  carview::WorldTextureLru lru;
  lru.set_budget(plan_8g.texture_lru_bytes, plan_8g.texture_lru_count);
  std::vector<uint32_t> evicted;
  for (uint64_t frame = 1u; frame <= 3u; ++frame) {
    const uint64_t ep = lru.begin_pin_epoch();
    for (uint32_t rec = 1u; rec <= 1782u; ++rec) {
      if (frame == 1u) {
        lru.insert(rec, 64u * 1024u, frame);
      } else {
        lru.touch(rec, frame);
      }
      lru.pin(rec, ep);
    }
    evicted.clear();
    lru.evict_unpinned(ep, evicted);
  }
  check(lru.count() == 1782u && lru.evictions() == 0u && lru.reuploads() == 0u,
        "WorldTextureLru holds all 1,782 PhysicsTrack textures with 0 evictions and 0 reuploads");
}

void test_negative_controls_and_android_cmake_flags() {
  constexpr uint64_t kMiB = 1ULL << 20;
  constexpr uint64_t kGiB = 1ULL << 30;
  const carview::modern::CircuitMemoryDemand physics_track{1782u, 118ULL * kMiB, 112ULL * kMiB, 21500u, 2u};

  // Open-world Colorado z=1308 Red Rock / Finley Dam @ r=500m (118.1 MiB verts, 669 unique textures)
  // must fit the 8 GiB Android open-world arena budget (224 MiB) with 0 skipped draws.
  const carview::modern::CircuitMemoryDemand colorado_z1308{669u, 96ULL * kMiB, 119ULL * kMiB, 2488u, 2u};
  const auto ow_8g = carview::modern::plan_mobile_circuit_budget(8ULL * kGiB, false, false);
  const auto fit_co = carview::modern::evaluate_mobile_circuit_fit(ow_8g, colorado_z1308);
  check(ow_8g.vertex_arena_bytes >= 224ULL * kMiB && fit_co.fits && fit_co.estimated_skipped_draws == 0u,
        "8 GiB Android open-world arena (224 MiB) fits Colorado z=1308 (119 MiB) with 0 skipped draws");

  // Negative control 1a: open-world Android texture LRU (1,536) still fails monolithic PhysicsTrack (1,782).
  const auto ow_fit_pt = carview::modern::evaluate_mobile_circuit_fit(ow_8g, physics_track);
  check(!ow_fit_pt.fits && ow_fit_pt.lru_thrash_risk,
        "NC1a: open-world 1,536-texture cap fails monolithic PhysicsTrack (1,782 textures)");

  // Negative control 1b: legacy 96 MiB / 1,536 cap overflows BOTH PhysicsTrack AND Colorado z=1308 (missing hills!).
  auto legacy_96m = ow_8g;
  legacy_96m.vertex_arena_bytes = 96ULL * kMiB;
  const auto old_pt = carview::modern::evaluate_mobile_circuit_fit(legacy_96m, physics_track);
  const auto old_co = carview::modern::evaluate_mobile_circuit_fit(legacy_96m, colorado_z1308);
  check(!old_pt.fits && old_pt.lru_thrash_risk && old_pt.vertex_arena_overflow && old_pt.estimated_skipped_draws > 0u,
        "NC1b: legacy 96 MiB / 1,536 cap fails PhysicsTrack with thrash & skipped draws");
  check(!old_co.fits && old_co.vertex_arena_overflow && old_co.estimated_skipped_draws > 0u,
        "NC1c: legacy 96 MiB cap overflows Colorado z=1308 and skips distant mountainside draws");

  // Negative control 2: bindless ceiling overflow (> 3,968 textures on Android kMaxTextures = 4,096) fails loudly.
  carview::modern::MobileCircuitBudgetPlan bad_bindless =
      carview::modern::plan_mobile_circuit_budget(8ULL * kGiB, false, true);
  bad_bindless.texture_lru_count = 4096u;
  const auto bf = carview::modern::evaluate_mobile_circuit_fit(bad_bindless, physics_track);
  check(!bf.fits && bf.bindless_overflow, "NC2: exceeding Android bindless safe ceiling (3,968) fails fit check");

  // Negative control 3: > 2 resident SLOD cars violates kAndroidMaxCachedSlodCarKeys = 2u.
  carview::modern::CircuitMemoryDemand bad_slod = physics_track;
  bad_slod.resident_slod_cars = 3u;
  const auto plan_8g = carview::modern::plan_mobile_circuit_budget(8ULL * kGiB, false, true);
  const auto sf = carview::modern::evaluate_mobile_circuit_fit(plan_8g, bad_slod);
  check(!sf.fits && sf.slod_overflow, "NC3: 3 resident SLOD cars trips slod_overflow (> kMaxCachedSlodCarKeys=2)");

  // Negative control 4: verify Android 16 KiB PT_LOAD linker flag and kMaxCachedSlodCarKeys=2u in repo sources.
  const std::string cmake_src = read_repo_file("CMakeLists.txt");
  const std::string car_bridge_src = read_repo_file("libs/forzatech_render/src/forzatech_car_bridge.cpp");
  check(cmake_src.find("-Wl,-z,max-page-size=16384") != std::string::npos,
        "CMakeLists.txt links Android arm64-v8a libraries with -Wl,-z,max-page-size=16384");
  check(car_bridge_src.find("kMaxCachedSlodCarKeys") != std::string::npos &&
            car_bridge_src.find("count_slods() > kMaxCachedSlodCarKeys") != std::string::npos,
        "forzatech_car_bridge.cpp enforces kMaxCachedSlodCarKeys SLOD LRU cap");
}

}  // namespace

int main() {
  test_dense_fm4_circuits_fit_mobile_budget_without_thrash();
  test_negative_controls_and_android_cmake_flags();
  if (g_failures == 0) {
    std::printf("fm4_android_circuit_budget_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm4_android_circuit_budget_tests: %d FAILED\n", g_failures);
  return 1;
}
