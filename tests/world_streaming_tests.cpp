// Unit tests for M1.5 open-world streaming policy, predictive demand planning,
// independent Priority-0 collision residency, and immutable decoded batch cache.
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

#include "drive/mesh_ground.h"
#include "fh1data/rmb.h"
#include "world/collision_residency.h"
#include "world/streaming_policy.h"
#include "world/world.h"
#include "world/world_decoded_batch_cache.h"
#include "world/world_demand.h"
#include "world/world_pvs.h"
#include "world_backend_lod.h"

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

  // Highway speed (60 m/s = 216 km/h) leads ahead in velocity direction within cap,
  // while snapshot gather centers stay strictly below recenter triggers to prevent thrash.
  const auto s1 = planner.evaluate(120.0, 200.0, 60.0, 0.0);
  CHECK(!s1.is_teleport);
  CHECK(s1.lead_x > 120.0 && s1.lead_x <= 120.0 + policy.prefetch_max_lead_m + 1e-6);
  CHECK(std::fabs(s1.lead_z - 200.0) < 1e-6);
  CHECK(s1.gather_x > 120.0 && (s1.gather_x - 120.0) < policy.visual_recenter_m);
  CHECK(std::fabs(s1.gather_z - 200.0) < 1e-6);
  CHECK(s1.col_gather_x > 120.0 && (s1.col_gather_x - 120.0) < policy.collision_recenter_m);
  CHECK(std::fabs(s1.col_gather_z - 200.0) < 1e-6);

  // Supercar speed (110 m/s = 396 km/h) still keeps gather centers strictly below recenter triggers.
  const auto s_fast = planner.evaluate(130.0, 200.0, 110.0, 0.0);
  CHECK((s_fast.gather_x - 130.0) < policy.visual_recenter_m);
  CHECK((s_fast.col_gather_x - 130.0) < policy.collision_recenter_m);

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

void test_lod_filter_and_hidden_helpers() {
  // Hidden retail E3 reset markers and editor helper meshes must be filtered.
  CHECK(world::is_skipped_world_visual_object("Temp_Arrow_Pointer", false));
  CHECK(world::is_skipped_world_visual_object("Glow_01", false));
  CHECK(world::is_skipped_world_visual_object("Festival_Light_Pollution_01", false));
  CHECK(world::is_skipped_world_visual_object("FH1_LightPollution_Plane", false));
  CHECK(!world::is_skipped_world_visual_object("TERR_Area_26_11_LOD01", false));
  CHECK(!world::is_skipped_world_visual_object("NICE_SeaPlane_LOD02", false));

  fh1data::PvszPlacement pl{};
  pl.has_extra = true;
  pl.gameplay_id = "e3_reset_08_left";
  CHECK(world::is_hidden_gameplay_placement(pl));
  pl.gameplay_id = "e3_reset_20_resetPos";
  CHECK(world::is_hidden_gameplay_placement(pl));
  pl.gameplay_id = "festival_arch_01";
  CHECK(!world::is_hidden_gameplay_placement(pl));

  // A small LOD00 road/wall sitting inside a large LOD01 terrain tile or LOD02 sea plane
  // must NOT suppress the terrain tile or sea plane; same-family LOD00 must suppress LOD01.
  fh1::RenderModel small_wall{};
  small_wall.box_min = {4733.0f, 173.0f, -8040.0f};
  small_wall.box_max = {4883.0f, 192.0f, -7857.0f};
  fh1::RmbObject wall_obj{};
  wall_obj.name = "ta_amalfi_rt_wall_stone_b_08_LOD00";
  wall_obj.vertex_count = 100;
  wall_obj.stride = 32;
  wall_obj.centre = {4808.0f, 182.5f, -7948.5f};
  wall_obj.half_extent = {75.0f, 9.5f, 91.5f};
  small_wall.objects.push_back(wall_obj);

  world::WorldBackendLodFilter flt;
  flt.register_model(small_wall, true, false, &world::is_skipped_world_visual_object);
  CHECK(!flt.is_object_suppressed("terr_area_26_11_lod**", 1, {4608.0f, 118.0f, -8192.0f}, {5120.0f, 385.0f, -7592.0f},
                                  false));
  CHECK(!flt.is_object_suppressed("terr_area_26_11_lod**", 1, {4608.0f, 118.0f, -8192.0f}, {5120.0f, 385.0f, -7592.0f},
                                  true));
  CHECK(!flt.is_object_suppressed("nice_seaplane_lod**", 2, {-194571.0f, 0.0f, -289354.0f}, {198656.0f, 0.0f, 5737.0f},
                                  false));
  CHECK(flt.is_object_suppressed("ta_amalfi_rt_wall_stone_b_08_lod**", 1, {4733.0f, 173.0f, -8040.0f},
                                 {4883.0f, 192.0f, -7857.0f}, false));

  // FH1 MIDDIST cliff slopes seam onto road-corridor LOD0 patches and must not be suppressed
  // by overlapping lower-altitude LOD0 road/patch boxes; UberLOD proxies covered in 3D still are.
  fh1::RenderModel road_patch{};
  road_patch.box_min = {2930.0f, 125.0f, -700.0f};
  road_patch.box_max = {3410.0f, 145.0f, -500.0f};
  fh1::RmbObject patch_obj{};
  patch_obj.name = "terr_clrd_zone02_area6_patch_07_LOD00";
  patch_obj.vertex_count = 100;
  patch_obj.stride = 32;
  patch_obj.centre = {3170.0f, 135.0f, -600.0f};
  patch_obj.half_extent = {240.0f, 10.0f, 100.0f};
  road_patch.objects.push_back(patch_obj);
  flt.register_model(road_patch, true, false, &world::is_skipped_world_visual_object);
  CHECK(!flt.is_object_suppressed("terr_clrd_zone02_area6_middist_07_lod**", 0, {2942.0f, 134.0f, -693.0f},
                                  {3397.0f, 235.0f, -506.0f}, false, world::WorldBackendLodFilter::kDefaultColocateGap,
                                  1u));
  CHECK(!world::is_uberlod_terrain_proxy("terr_clrd_zone02_area6_middist_07_LOD00", "H_BLND1_SPEC"));
  // A tall UberLOD cliff (101m tall) is not covered by a flat 20m road patch, but IS covered by a full-height MIDDIST.
  CHECK(!flt.is_object_suppressed("uberlod_07_lod**", 0, {2942.0f, 134.0f, -693.0f}, {3397.0f, 235.0f, -506.0f}, false,
                                  world::WorldBackendLodFilter::kDefaultColocateGap, 2u));
  fh1::RenderModel middist_cliff{};
  middist_cliff.box_min = {2942.0f, 134.0f, -693.0f};
  middist_cliff.box_max = {3397.0f, 235.0f, -506.0f};
  fh1::RmbObject mid_obj{};
  mid_obj.name = "terr_clrd_zone02_area6_middist_07_LOD00";
  mid_obj.vertex_count = 100;
  mid_obj.stride = 32;
  mid_obj.centre = {3169.5f, 184.5f, -599.5f};
  mid_obj.half_extent = {227.5f, 50.5f, 93.5f};
  middist_cliff.objects.push_back(mid_obj);
  flt.register_model(middist_cliff, true, false, &world::is_skipped_world_visual_object);
  CHECK(flt.is_object_suppressed("uberlod_07_lod**", 0, {2942.0f, 134.0f, -693.0f}, {3397.0f, 235.0f, -506.0f}, false,
                                 world::WorldBackendLodFilter::kDefaultColocateGap, 2u));

  // H_VBLND3_222_* routes TEXCOORD1 (offset 20) to uv0 while preserving AO/LM at offset 24.
  const auto l222 = fh1::rmb_vertex_layout("H_VBLND3_222_NORM1FADE_AO_LM_SUMO", 36);
  CHECK(l222.known && l222.texcoord[0] == 20 && l222.texcoord[1] == 16 && l222.texcoord[2] == 24);
  CHECK(l222.tangent == 28 && l222.colour == 32 && l222.last_texcoord() == 2);

  // H_VBLND3_*_SUMO with zero c4.x must NOT set weight_gain = 0 (which collapses red blend to 128).
  const std::array<uint32_t, 8> slots{10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u};
  const std::vector<std::array<float, 4>> pc = {
      {2.0f, 2.0f, 2.0f, 2.0f},  {2.0f, 2.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
      {0.1f, 10.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.0f},
  };
  const auto r_sumo = world::resolve_effect_material("H_VBLND3_112_MODULATE_AO_LM", slots, slots, pc);
  CHECK(r_sumo.weight_gain < 0.0f);
  // Classic 2-layer FH1 H_VBLND with positive c4.x still preserves weight_gain.
  const std::vector<std::array<float, 4>> pc_fh1 = {
      {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
      {0.0f, 0.0f, 0.0f, 0.0f}, {2.5f, 0.0f, 0.0f, 0.0f},
  };
  const auto r_fh1 = world::resolve_effect_material("H_VBLND_SPEC_AO", slots, slots, pc_fh1);
  CHECK(std::fabs(r_fh1.weight_gain - 2.5f) < 1e-4f);
}

}  // namespace

int main() {
  test_streaming_policy_tiers();
  test_demand_planner_lead_teleport_and_rewind();
  test_collision_residency_decoupling();
  test_decoded_batch_cache_lru();
  test_lod_filter_and_hidden_helpers();
  if (failures == 0) std::printf("world_streaming_tests: ok\n");
  return failures == 0 ? 0 : 1;
}
