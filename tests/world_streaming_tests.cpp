// Unit tests for M1.5 open-world streaming policy, predictive demand planning,
// independent Priority-0 collision residency, and immutable decoded batch cache.
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

#include "drive/mesh_ground.h"
#include "world/collision_residency.h"
#include "world/streaming_policy.h"
#include "world/world_decoded_batch_cache.h"
#include "world/world_demand.h"

namespace {

int failures = 0;

#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                          \
    }                                                                      \
  } while (0)

void test_streaming_policy_tiers() {
  const auto low = world::streaming_policy_for_tier(world::StreamingTier::kConstrained, 8192u);
  const auto std_p = world::streaming_policy_for_tier(world::StreamingTier::kStandard, 16384u);
  const auto high = world::streaming_policy_for_tier(world::StreamingTier::kHigh, 32768u);
  const auto ultra = world::streaming_policy_for_tier(world::StreamingTier::kUltra, 65536u);

  CHECK(low.rmb_cache_bytes < std_p.rmb_cache_bytes);
  CHECK(std_p.rmb_cache_bytes < high.rmb_cache_bytes);
  CHECK(high.rmb_cache_bytes <= ultra.rmb_cache_bytes);
  CHECK(std_p.rmb_cache_bytes >= (1024ull << 20));
  CHECK(std_p.rmb_cache_entries >= 8192u);
  CHECK(std_p.pvsz_cache_entries >= 2816u);
  CHECK(std_p.pgeo_cache_entries >= 11520u);
  CHECK(std_p.fiz_cache_entries >= 8000u);
  CHECK(std_p.visual_recenter_m >= 64.0 && std_p.visual_recenter_m < std_p.pvs_coverage_safety_m);
  CHECK(high.visual_recenter_m < high.pvs_coverage_safety_m);
  CHECK(!low.allow_extent_warming && !std_p.allow_extent_warming && !high.allow_extent_warming);
  CHECK(ultra.allow_extent_warming);
  CHECK(std::string(world::streaming_tier_name(world::StreamingTier::kUltra)) == "ultra");
}

void test_demand_planner_lead_teleport_and_rewind() {
  const auto policy = world::streaming_policy_for_tier(world::StreamingTier::kHigh, 32768u);
  world::WorldDemandPlanner planner(policy);

  // Stationary / low-speed does not push lead.
  const auto s0 = planner.evaluate(100.0, 200.0, 1.0, 0.0);
  CHECK(!s0.is_teleport);
  CHECK(std::fabs(s0.lead_x - 100.0) < 1e-6);
  CHECK(std::fabs(s0.lead_z - 200.0) < 1e-6);

  // Highway speed (60 m/s = 216 km/h) leads ahead in velocity direction within cap.
  const auto s1 = planner.evaluate(120.0, 200.0, 60.0, 0.0);
  CHECK(!s1.is_teleport);
  CHECK(s1.lead_x > 120.0 && s1.lead_x <= 120.0 + policy.prefetch_max_lead_m + 1e-6);
  CHECK(std::fabs(s1.lead_z - 200.0) < 1e-6);

  // Rewind corridor retains recent driven points.
  const auto s2 = planner.evaluate(160.0, 200.0, 60.0, 0.0);
  CHECK(!s2.is_teleport);
  CHECK(planner.trajectory_count() >= 2u);
  CHECK(planner.within_rewind_corridor(100.0, 200.0, 50.0));
  CHECK(!planner.within_rewind_corridor(2000.0, 2000.0, 50.0));

  // Teleport jump >= 350 m triggers cancellation flag and clears stale rewind corridor.
  const auto s3 = planner.evaluate(1500.0, 200.0, 0.0, 0.0);
  CHECK(s3.is_teleport);
  CHECK(!planner.within_rewind_corridor(100.0, 200.0, 50.0));
  CHECK(planner.within_rewind_corridor(1500.0, 200.0, 50.0));

  // Deadline shrinks with speed and turns negative when imminent.
  const double d_far = world::WorldDemandPlanner::compute_deadline_s(300.0, 50.0, 0.08, 0.03);
  const double d_near = world::WorldDemandPlanner::compute_deadline_s(2.0, 50.0, 0.08, 0.03);
  CHECK(d_far > 5.0);
  CHECK(d_near < 0.0);
}

void test_collision_residency_decoupling() {
  int dummy_backend = 0;
  const void* key = &dummy_backend;
  world::collision_residency::erase(key);

  // Uninitialized backend needs recenter and is not fresh.
  CHECK(world::collision_residency::needs_recenter(key, 10.0, 20.0, 0, 55.0));
  CHECK(!world::collision_residency::is_fresh_near(key, 10.0, 20.0, 0, 96.0));

  // Build a simple flat MeshGround at y = 42.5 m around (10, 20).
  std::vector<std::array<float, 3>> positions = {
      {-100.0f, 42.5f, -100.0f}, {100.0f, 42.5f, -100.0f}, {100.0f, 42.5f, 100.0f},
      {-100.0f, 42.5f, -100.0f}, {100.0f, 42.5f, 100.0f},  {-100.0f, 42.5f, 100.0f},
  };
  auto ground = std::make_shared<drive::MeshGround>(std::move(positions));

  world::collision_residency::record_committed(key, 10.0, 20.0, 420.0, 4251, ground);
  CHECK(!world::collision_residency::needs_recenter(key, 30.0, 20.0, 4251, 55.0));
  CHECK(world::collision_residency::needs_recenter(key, 80.0, 20.0, 4251, 55.0));
  CHECK(world::collision_residency::is_fresh_near(key, 50.0, 20.0, 4251, 96.0));
  CHECK(!world::collision_residency::is_fresh_near(key, 50.0, 20.0, 9999, 96.0));

  double sampled_y = 0.0;
  CHECK(world::collision_residency::sample_height(key, 15.0, 25.0, sampled_y));
  CHECK(std::fabs(sampled_y - 42.5) < 1e-3);

  // Route change invalidates cached collision freshness.
  world::collision_residency::invalidate_route(key, 0);
  CHECK(world::collision_residency::needs_recenter(key, 10.0, 20.0, 0, 55.0));
  world::collision_residency::erase(key);
}

void test_decoded_batch_cache_lru() {
  world::WorldDecodedBatchCache cache(1024u);
  auto make_group = [](uint64_t k, size_t bytes) {
    auto g = std::make_shared<world::CachedBatchGroup>();
    g->unit_key = k;
    g->approx_bytes = bytes;
    return g;
  };

  cache.insert(make_group(1u, 400u));
  cache.insert(make_group(2u, 400u));
  CHECK(cache.find(1u) != nullptr);  // refreshes key 1 to MRU
  cache.insert(make_group(3u, 400u));
  // Key 2 was LRU and must be evicted; 1 and 3 remain.
  CHECK(cache.find(2u) == nullptr);
  CHECK(cache.find(1u) != nullptr);
  CHECK(cache.find(3u) != nullptr);
  CHECK(cache.bytes() <= 1024u);

  // World chunk and placed prop unit keys stay stable and distinct.
  const uint64_t k_prim = world::make_world_chunk_unit_key("a/b.rmb.bin", false, 0x1234ull);
  const uint64_t k_sec = world::make_world_chunk_unit_key("a/b.rmb.bin", true, 0x1234ull);
  CHECK(k_prim != 0u && k_sec != 0u && k_prim != k_sec);
}

}  // namespace

int main() {
  test_streaming_policy_tiers();
  test_demand_planner_lead_teleport_and_rewind();
  test_collision_residency_decoupling();
  test_decoded_batch_cache_lru();
  if (failures == 0) std::printf("world_streaming_tests: ok\n");
  return failures == 0 ? 0 : 1;
}
