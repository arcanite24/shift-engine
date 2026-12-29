// Unit tests and negative controls for start/finish CPU optimizations (#322).
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "forzatech_world_life_cache.h"
#include "render/shadow_perf_helper.h"

namespace {

int g_fails = 0;

#define CHECK(expr)                                                        \
  do {                                                                     \
    if (!(expr)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
      ++g_fails;                                                           \
    }                                                                      \
  } while (0)

std::string read_text(const std::filesystem::path& path) {
  std::ifstream f(path);
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

void test_far_cascade_stagger() {
  namespace sp = carview::shadow_perf;
  sp::FarCascadeState st{};
  // Initial load (!atlas_valid) MUST update Far immediately.
  CHECK(sp::should_update_far_for_host(st, false, true, false, 1u, false, 0u));
  // Missing inverse or sun move MUST update Far immediately even during a swap.
  CHECK(sp::should_update_far_for_host(st, true, false, false, 2u, false, 2u));
  CHECK(sp::should_update_far_for_host(st, true, true, true, 3u, false, 4u));
  // Normal even frame without swap updates Far.
  CHECK(sp::should_update_far_for_host(st, true, true, false, 3u, false, 6u));
  // Normal odd frame without swap also updates Far on desktop (no half-rate Far dynamic stutter).
  CHECK(sp::should_update_far_for_host(st, true, true, false, 3u, false, 7u));
  // Stream swap on even frame MUST defer Far by exactly 1 frame (never stack onto build_gpu_table).
  CHECK(!sp::should_update_far_for_host(st, true, true, false, 4u, false, 8u));
  CHECK(st.deferred_from_swap);
  // Frame +1 (even odd parity!) MUST immediately flush the deferred Far update.
  CHECK(sp::should_update_far_for_host(st, true, true, false, 4u, false, 9u));
  CHECK(!st.deferred_from_swap);
  // Negative control: frozen scene must NOT update Far.
  CHECK(!sp::should_update_far_for_host(st, true, true, false, 4u, true, 10u));
}

void test_shadow_tex_set_cache() {
  carview::shadow_perf::ShadowTexSetCache<uint64_t> cache;
  int owner_a = 1, owner_b = 2;
  int lookups = 0;
  auto hit_fn = [&](uint32_t rec) -> uint64_t {
    ++lookups;
    return rec == 42u ? 0xAAA1u : 0u;
  };
  cache.sync(&owner_a, 10u, 1u);
  CHECK(cache.resolve(42u, 0u, hit_fn) == 0xAAA1u);
  CHECK(cache.resolve(42u, 0u, hit_fn) == 0xAAA1u);
  CHECK(lookups == 1);  // Second lookup served from cache.
  // Negative control: miss is cached until upload_gen changes.
  CHECK(cache.resolve(99u, 0u, hit_fn) == 0u);
  CHECK(cache.resolve(99u, 0u, hit_fn) == 0u);
  CHECK(lookups == 2);
  cache.sync(&owner_a, 10u, 2u);
  CHECK(cache.resolve(99u, 0u, [&](uint32_t) -> uint64_t {
    ++lookups;
    return 0xBBB2u;
  }) == 0xBBB2u);
  CHECK(lookups == 3);
  // Negative control: owner change or sets_gen change MUST invalidate stale handles!
  cache.sync(&owner_b, 10u, 2u);
  CHECK(cache.resolve(42u, 0u, [&](uint32_t) -> uint64_t {
    ++lookups;
    return 0xCCC3u;
  }) == 0xCCC3u);
  CHECK(lookups == 4);
  cache.sync(&owner_b, 11u, 2u);
  CHECK(cache.resolve(42u, 0u, [&](uint32_t) -> uint64_t {
    ++lookups;
    return 0xDDD4u;
  }) == 0xDDD4u);
  CHECK(lookups == 5);
}

void test_car_groups_and_cutout_sort() {
  struct FakeInst {
    int* car;
    float fade_alpha;
  };
  int c1 = 1, c2 = 2;
  std::vector<FakeInst> insts = {{&c1, 1.0f}, {&c2, 0.5f}, {&c1, 0.4f}, {&c1, 1.0f}, {nullptr, 1.0f}, {&c2, 1.0f}};
  std::vector<carview::shadow_perf::ShadowCarGroup<int*>> groups;
  std::vector<uint32_t> members;
  carview::shadow_perf::build_shadow_car_groups(insts, 16u, groups, members);
  CHECK(groups.size() == 2u);
  CHECK(groups[0].car == &c1 && groups[0].offset == 0u && groups[0].solid_count == 2u && groups[0].fade_count == 1u);
  CHECK(groups[1].car == &c2 && groups[1].offset == 3u && groups[1].solid_count == 1u && groups[1].fade_count == 1u);
  // Cap test.
  carview::shadow_perf::build_shadow_car_groups(insts, 3u, groups, members);
  CHECK(groups[0].solid_count == 2u && groups[0].fade_count == 1u && groups[1].solid_count == 0u);

  struct FakeDraw {
    uint32_t texture;
  };
  std::vector<FakeDraw> draws = {{5u}, {1u}, {5u}, {2u}, {1u}};
  std::vector<uint32_t> idx = {0u, 1u, 2u, 3u, 4u};
  auto count_switches = [&]() {
    int s = 0;
    for (size_t i = 1; i < idx.size(); ++i)
      if (draws[idx[i]].texture != draws[idx[i - 1]].texture) ++s;
    return s;
  };
  CHECK(count_switches() == 4);  // Negative control: unsorted has 4 transitions.
  carview::shadow_perf::sort_cutout_draws_by_texture(idx, draws);
  CHECK(count_switches() == 2);  // Sorted groups {1,1}, {2}, {5,5} -> 2 transitions.
}

void test_runtime_pgeo_hash_and_pulse() {
  namespace ft = shift::forzatech_render;
  ShiftAnimatedObjectState ao{};
  ao.instance_id = 123u;
  ao.flags = SHIFT_ANIM_OBJ_FLAG_EXACT_XFORM | SHIFT_ANIM_OBJ_FLAG_AFFINE_3X4;
  ao.pos[0] = 10.0;
  ao.pos[1] = 2.0;
  ao.pos[2] = 30.0;
  ao.quat[3] = 1.0f;
  ao.scale = 1.0f;
  ao.basis_3x3[0] = ao.basis_3x3[4] = ao.basis_3x3[8] = 1.0f;
  ao.anim_time_s = 1.0f;
  ShiftFrameDesc frame{};
  frame.animated_objects = &ao;
  frame.animated_object_count = 1u;
  const uint64_t h0 = ft::hash_runtime_pgeo_state(frame);

  // Unused anim_time_s MUST NOT trigger 144 Hz set_pgeo_instances() rebuilds.
  ao.anim_time_s = 2.5f;
  CHECK(ft::hash_runtime_pgeo_state(frame) == h0);
  CHECK(!ft::should_refresh_pgeo_pulse(frame, 1.0f, false));

  // Negative controls: every real transform/pose field MUST change the hash.
  ao.pos[1] = 2.25;
  CHECK(ft::hash_runtime_pgeo_state(frame) != h0);
  ao.pos[1] = 2.0;
  ao.quat[0] = 0.25f;
  CHECK(ft::hash_runtime_pgeo_state(frame) != h0);
  ao.quat[0] = 0.0f;
  ao.scale = 1.5f;
  CHECK(ft::hash_runtime_pgeo_state(frame) != h0);
  ao.scale = 1.0f;
  ao.basis_3x3[0] = 0.9f;
  CHECK(ft::hash_runtime_pgeo_state(frame) != h0);
  ao.basis_3x3[0] = 1.0f;
  ao.mesh_group = 2u;
  CHECK(ft::hash_runtime_pgeo_state(frame) != h0);
  ao.mesh_group = 0u;
  CHECK(ft::hash_runtime_pgeo_state(frame) == h0);

  // Non-exact-xform pulsing prop (balloon/stage light) MUST still refresh at 30 Hz.
  ao.flags = 0u;
  CHECK(!ft::should_refresh_pgeo_pulse(frame, 0.01f, false));
  CHECK(ft::should_refresh_pgeo_pulse(frame, 0.04f, false));
  CHECK(ft::should_refresh_pgeo_pulse(frame, 0.0f, true));
}

void test_source_contracts() {
  const std::filesystem::path root = std::filesystem::path(__FILE__).parent_path().parent_path();
  const auto grid = read_text(root / "apps/carview/render/world_draw_grid.cpp");
  CHECK(grid.find("ensure_shadow_grid") != std::string::npos);
  CHECK(grid.find("ensure_env_grid") != std::string::npos);
  const auto sh = read_text(root / "apps/carview/showroom_shadows.cpp");
  CHECK(sh.find("should_update_far_for_host(") != std::string::npos);
  CHECK(sh.find("ShadowTexSetCache<VkDescriptorSet>") != std::string::npos);
  CHECK(sh.find("build_shadow_car_groups(") != std::string::npos);
  CHECK(sh.find("sort_cutout_draws_by_texture(") != std::string::npos);
  const auto pgeo = read_text(root / "libs/forzatech_render/src/forzatech_pgeo_reconcile.cpp");
  CHECK(pgeo.find("thread_local std::unordered_set<const world::AnimatedPgeoObject*> live_objs;") != std::string::npos);
  const auto wl = read_text(root / "libs/forzatech_render/src/forzatech_world_life.cpp");
  CHECK(wl.find("hash_runtime_pgeo_state(") != std::string::npos);
  CHECK(wl.find("should_refresh_pgeo_pulse(") != std::string::npos);
}

}  // namespace

int main() {
  test_far_cascade_stagger();
  test_shadow_tex_set_cache();
  test_car_groups_and_cutout_sort();
  test_runtime_pgeo_hash_and_pulse();
  test_source_contracts();
  if (g_fails != 0) {
    std::fprintf(stderr, "start_finish_perf_tests: %d FAILED\n", g_fails);
    return 1;
  }
  std::printf("start_finish_perf_tests: ALL PASSED\n");
  return 0;
}
