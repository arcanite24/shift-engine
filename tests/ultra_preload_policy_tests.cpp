// Unit tests and negative controls for StreamingTier::kUltra auto-promotion,
// extent-warming archive budgets, stream radius/limit scaling, and GPU WorldMemoryBudget.
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "fh1data/archive.h"
#include "forzatech_hud_cache.h"
#include "forzatech_world_life_cache.h"
#include "render/showroom_rival_drivers.h"
#include "render/spectator_prepack.h"
#include "render/world_texture_batch.h"
#include "render_modern.h"
#include "world/streaming_policy.h"
#include "world/world_anim.h"

namespace {

int failures = 0;

#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                          \
    }                                                                      \
  } while (0)

constexpr uint64_t kMiB = 1ULL << 20;
constexpr uint64_t kGiB = 1ULL << 30;
// Safe desktop ceilings matching showroom_upload.cpp (SHIFT_WORLD_ARENA_MB <= 2048)
// and WorldGpu::kMaxTextures (8192) - 128 reserved slots.
constexpr uint64_t kMaxSafeVertexArenaBytes = 2048ULL * kMiB;
constexpr size_t kMaxSafeWorldTexCount = 8192u - 128u;
// Retail Colorado bin.zip compressed size is ~2,942,369,996 bytes (~2.74 GiB).
constexpr uint64_t kColoradoBinZipBytes = 2942369996ULL;

bool validate_policy_invariants(const world::StreamingPolicy& p, std::string* reason = nullptr) {
  auto fail = [&](const char* msg) {
    if (reason) *reason = msg;
    return false;
  };
  if (p.pvs_coverage_safety_m < 120.0 || p.visual_recenter_m >= p.pvs_coverage_safety_m) {
    return fail("pvs_coverage_safety_m_violation");
  }
  if (p.tier == world::StreamingTier::kUltra && !p.allow_extent_warming) {
    return fail("ultra_missing_extent_warming");
  }
  if (p.tier == world::StreamingTier::kUltra && p.host_ram_mb >= 28672ull &&
      p.extent_cache_budget_bytes < kColoradoBinZipBytes) {
    return fail("ultra_extent_cache_below_colorado_archive");
  }
  // Keep active-scene envelope bounded so WorldGpu and deferred uploads never overflow.
  if (p.recommended_stream_radius_m > 950.0) return fail("stream_radius_exceeds_safe_cap");
  if (p.max_visual_tris > 8000000u) return fail("visual_tris_exceeds_safe_cap");
  return true;
}

bool validate_gpu_budget_invariants(const carview::modern::WorldMemoryBudget& b, uint64_t device_local_bytes,
                                    std::string* reason = nullptr) {
  auto fail = [&](const char* msg) {
    if (reason) *reason = msg;
    return false;
  };
  if (b.vertex_arena_bytes > kMaxSafeVertexArenaBytes) return fail("vertex_arena_exceeds_safe_cap");
  if (b.texture_lru_count > kMaxSafeWorldTexCount) return fail("texture_count_exceeds_bindless_reserve");
  if (b.texture_lru_bytes > device_local_bytes / 2u) return fail("texture_lru_exceeds_half_vram");
  return true;
}

void test_ram_tier_auto_selection() {
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
  const auto p8 = world::build_streaming_policy(8192ull, nullptr, nullptr);
  CHECK(p8.tier == world::StreamingTier::kConstrained);
  CHECK(!p8.allow_extent_warming);
  CHECK(p8.extent_cache_budget_bytes == 0u);
  CHECK(validate_policy_invariants(p8));

  const auto p10 = world::build_streaming_policy(10240ull, nullptr, nullptr);
  CHECK(p10.tier == world::StreamingTier::kConstrained);
  CHECK(!p10.allow_extent_warming);

  const auto p16 = world::build_streaming_policy(16384ull, nullptr, nullptr);
  CHECK(p16.tier == world::StreamingTier::kStandard);
  CHECK(!p16.allow_extent_warming);
  CHECK(validate_policy_invariants(p16));

  const auto p24 = world::build_streaming_policy(24576ull, nullptr, nullptr);
  CHECK(p24.tier == world::StreamingTier::kStandard);
  CHECK(!p24.allow_extent_warming);

  // 28 GiB threshold catches 32 GB Windows systems reporting ~31.8-31.9 GiB usable RAM.
  const auto p32 = world::build_streaming_policy(32000ull, nullptr, nullptr);
  CHECK(p32.tier == world::StreamingTier::kUltra);
  CHECK(p32.allow_extent_warming);
  CHECK(p32.extent_cache_budget_bytes >= (3072ull * kMiB));
  CHECK(p32.recommended_stream_radius_m == 900.0);
  CHECK(p32.max_prop_stream_radius_m == 1100.0);
  CHECK(p32.max_world_chunks == 2560u);
  CHECK(p32.max_placed_props == 9000u);
  CHECK(p32.max_visual_tris == 8000000u);
  CHECK(p32.visual_recenter_m == 96.0);
  CHECK(p32.pvs_coverage_safety_m == 220.0);
  CHECK(validate_policy_invariants(p32));

  // 64-128 GB class (e.g. 104 GiB usable heap reported by Vulkan/OS): larger RAM caches, same safe scene caps.
  const auto p104 = world::build_streaming_policy(106496ull, nullptr, nullptr);
  CHECK(p104.tier == world::StreamingTier::kUltra);
  CHECK(p104.allow_extent_warming);
  CHECK(p104.extent_cache_budget_bytes >= (3584ull * kMiB));
  CHECK(p104.rmb_cache_bytes >= (4096ull * kMiB));
  CHECK(p104.batch_cache_bytes >= (3072ull * kMiB));
  CHECK(p104.render_cache_bytes >= (3072ull * kMiB));
  CHECK(p104.recommended_stream_radius_m == 900.0);
  CHECK(p104.max_prop_stream_radius_m == 1100.0);
  CHECK(p104.max_world_chunks == 2560u);
  CHECK(p104.max_placed_props == 9000u);
  CHECK(p104.max_visual_tris == 8000000u);
  CHECK(p104.visual_recenter_m == 96.0);
  CHECK(p104.pvs_coverage_safety_m == 220.0);
  CHECK(validate_policy_invariants(p104));
#endif
}

void test_env_overrides() {
  const auto low_ov = world::build_streaming_policy(65536ull, "low", nullptr);
  CHECK(low_ov.tier == world::StreamingTier::kConstrained);
  CHECK(!low_ov.allow_extent_warming);

  const auto std_ov = world::build_streaming_policy(65536ull, "standard", nullptr);
  CHECK(std_ov.tier == world::StreamingTier::kStandard);
  CHECK(!std_ov.allow_extent_warming);

  const auto high_ov = world::build_streaming_policy(65536ull, "high", nullptr);
  CHECK(high_ov.tier == world::StreamingTier::kHigh);
  CHECK(!high_ov.allow_extent_warming);

  const auto ultra_ov = world::build_streaming_policy(16384ull, "ULTRA", nullptr);
  CHECK(ultra_ov.tier == world::StreamingTier::kUltra);
  CHECK(ultra_ov.allow_extent_warming);
  // Explicit opt-in on 16 GB keeps extent cache compact (1 GiB) to avoid OOM.
  CHECK(ultra_ov.extent_cache_budget_bytes == (1024ull * kMiB));
  CHECK(validate_policy_invariants(ultra_ov));

  const auto preload_ov = world::build_streaming_policy(16384ull, "preload", nullptr);
  CHECK(preload_ov.tier == world::StreamingTier::kUltra);

  // SHIFT_EXTENT_WARM overrides extent warming independently of tier.
  const auto warm_off = world::build_streaming_policy(65536ull, "ultra", "0");
  CHECK(warm_off.tier == world::StreamingTier::kUltra && !warm_off.allow_extent_warming);

  const auto warm_on = world::build_streaming_policy(16384ull, "standard", "1");
  CHECK(warm_on.tier == world::StreamingTier::kStandard && warm_on.allow_extent_warming);

  // Unknown env override preserves RAM auto-detection.
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
  const auto unknown_ov = world::build_streaming_policy(65536ull, "bogus", nullptr);
  CHECK(unknown_ov.tier == world::StreamingTier::kUltra);
#endif
}

void test_stream_visual_limits_scaling() {
  const auto ultra_128 = world::streaming_policy_for_tier(world::StreamingTier::kUltra, 106496ull);

  const auto lim_ultra = world::compute_stream_visual_limits(ultra_128, false, 900.0);
  const auto lim_over = world::compute_stream_visual_limits(ultra_128, false, 1400.0);
  const auto lim_tp = world::compute_stream_visual_limits(ultra_128, true, 300.0);

#ifndef __ANDROID__
  CHECK(lim_ultra.max_world_chunks == 2560u);
  CHECK(lim_ultra.max_placed_props == 9000u);
  CHECK(lim_ultra.max_visual_tris == 8000000u);
  CHECK(lim_ultra.prop_radius_m == 920.0);
  CHECK(lim_over.prop_radius_m == 1100.0);
  CHECK(lim_tp.max_world_chunks == 768u);
  CHECK(lim_tp.max_placed_props == 2000u);
  CHECK(lim_tp.prop_radius_m == 300.0);
#endif
  CHECK(lim_ultra.chunk_limit_m >= 16000.0);
}

void test_gpu_memory_budget_scaling() {
  using carview::modern::choose_world_memory_budget;
  const uint64_t vram_15_3g = uint64_t(15.3 * double(kGiB));
  const auto b_low = choose_world_memory_budget(16ULL * kGiB, true, 0.25f);
  const auto b_8g = choose_world_memory_budget(8ULL * kGiB, false, 1.0f);
  const auto b_12g = choose_world_memory_budget(12ULL * kGiB, false, 1.0f);
  const auto b_15_3g = choose_world_memory_budget(vram_15_3g, false, 1.0f);
  const auto b_16g = choose_world_memory_budget(16ULL * kGiB, false, 1.0f);
  const auto b_24g = choose_world_memory_budget(24ULL * kGiB, false, 1.0f);

  CHECK(validate_gpu_budget_invariants(b_low, 16ULL * kGiB));
  CHECK(validate_gpu_budget_invariants(b_8g, 8ULL * kGiB));
  CHECK(validate_gpu_budget_invariants(b_12g, 12ULL * kGiB));
  CHECK(validate_gpu_budget_invariants(b_15_3g, vram_15_3g));
  CHECK(validate_gpu_budget_invariants(b_16g, 16ULL * kGiB));
  CHECK(validate_gpu_budget_invariants(b_24g, 24ULL * kGiB));

  // Low preset stays compact even on high-VRAM GPUs.
  CHECK(b_low.vertex_arena_bytes <= 384ULL * kMiB);
  CHECK(b_low.texture_lru_bytes <= 256ULL * kMiB);
  CHECK(b_low.texture_lru_count <= 1536u);

  // 8 GiB tier unchanged.
  CHECK(b_8g.vertex_arena_bytes == 512ULL * kMiB);
  CHECK(b_8g.texture_lru_bytes == 512ULL * kMiB);
  CHECK(b_8g.texture_lru_count == 6144u);

  // 12 GiB tier scales above 8 GiB.
  CHECK(b_12g.vertex_arena_bytes == 1024ULL * kMiB);
  CHECK(b_12g.texture_lru_bytes == 2048ULL * kMiB);
  CHECK(b_12g.texture_lru_count == 7168u);

  // Real 16 GB GPU reporting 15.3 GiB MUST hit the 16 GB tier (not downgrade to 12 GB).
  CHECK(b_15_3g.vertex_arena_bytes == 1536ULL * kMiB);
  CHECK(b_15_3g.texture_lru_bytes > 3500ULL * kMiB && b_15_3g.texture_lru_bytes <= 4096ULL * kMiB);
  CHECK(b_15_3g.texture_lru_count == kMaxSafeWorldTexCount);

  // Exact 16 GiB and 24 GiB tiers stay within safe WorldGpu caps.
  CHECK(b_16g.vertex_arena_bytes == 1536ULL * kMiB);
  CHECK(b_16g.texture_lru_bytes == 4096ULL * kMiB);
  CHECK(b_16g.texture_lru_count == kMaxSafeWorldTexCount);

  CHECK(b_24g.vertex_arena_bytes == 2048ULL * kMiB);
  CHECK(b_24g.texture_lru_bytes == 6144ULL * kMiB);
  CHECK(b_24g.texture_lru_count == kMaxSafeWorldTexCount);
}

void test_negative_controls() {
  std::string reason;
  auto bad_warm = world::streaming_policy_for_tier(world::StreamingTier::kUltra, 65536ull);
  bad_warm.allow_extent_warming = false;
  CHECK(!validate_policy_invariants(bad_warm, &reason) && reason == "ultra_missing_extent_warming");

  auto bad_extent = world::streaming_policy_for_tier(world::StreamingTier::kUltra, 32768ull);
  bad_extent.extent_cache_budget_bytes = 512ull * kMiB;
  CHECK(!validate_policy_invariants(bad_extent, &reason) && reason == "ultra_extent_cache_below_colorado_archive");

  auto bad_pvs = world::streaming_policy_for_tier(world::StreamingTier::kUltra, 65536ull);
  bad_pvs.visual_recenter_m = bad_pvs.pvs_coverage_safety_m;
  CHECK(!validate_policy_invariants(bad_pvs, &reason) && reason == "pvs_coverage_safety_m_violation");

  auto bad_radius = world::streaming_policy_for_tier(world::StreamingTier::kUltra, 65536ull);
  bad_radius.recommended_stream_radius_m = 1400.0;
  CHECK(!validate_policy_invariants(bad_radius, &reason) && reason == "stream_radius_exceeds_safe_cap");

  auto bad_tris = world::streaming_policy_for_tier(world::StreamingTier::kUltra, 65536ull);
  bad_tris.max_visual_tris = 14000000u;
  CHECK(!validate_policy_invariants(bad_tris, &reason) && reason == "visual_tris_exceeds_safe_cap");

  auto bad_tex_count = carview::modern::choose_world_memory_budget(24ULL * kGiB, false, 1.0f);
  bad_tex_count.texture_lru_count = 8192u;  // No 128-slot reserve!
  CHECK(!validate_gpu_budget_invariants(bad_tex_count, 24ULL * kGiB, &reason) &&
        reason == "texture_count_exceeds_bindless_reserve");

  auto bad_vert = carview::modern::choose_world_memory_budget(24ULL * kGiB, false, 1.0f);
  bad_vert.vertex_arena_bytes = 3072ULL * kMiB;
  CHECK(!validate_gpu_budget_invariants(bad_vert, 24ULL * kGiB, &reason) && reason == "vertex_arena_exceeds_safe_cap");
}

std::string read_repo_file(const char* rel_path) {
  const auto path = std::filesystem::path(__FILE__).parent_path().parent_path() / rel_path;
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

bool audit_residency_swap_gate(const std::string& residency_src, const std::string& async_src,
                               const std::string& prime_src, std::string* reason = nullptr) {
  auto fail = [&](const char* msg) {
    if (reason) *reason = msg;
    return false;
  };
  const size_t fn = residency_src.find("count_missing_or_pending_required(");
  if (fn == std::string::npos) return fail("missing_count_missing_or_pending_required");
  const size_t body_end = residency_src.find("inline MaterialResidencyCounters counters(", fn);
  const std::string res_body =
      (body_end != std::string::npos) ? residency_src.substr(fn, body_end - fn) : residency_src.substr(fn, 2048u);
  if (res_body.find("sit == states.end() || !is_terminal_texture_state") == std::string::npos) {
    return fail("unrequested_not_counted_as_pending");
  }
  if (async_src.find("kMaxRequiredTexWaitFrames") != std::string::npos) {
    return fail("frame_count_wait_cap_present");
  }
  if (async_src.find("kMaxRequiredTexWaitMs = 4000.0") == std::string::npos ||
      async_src.find("count_missing_or_pending_required(") == std::string::npos ||
      async_src.find("should_defer_world_swap(") == std::string::npos) {
    return fail("async_swap_missing_wall_clock_residency_gate");
  }
  if (prime_src.find("invalidate_async_world_live_keys()") != std::string::npos) {
    return fail("prime_invalidates_live_keys");
  }
  if (prime_src.find("seed_async_world_live_keys(") == std::string::npos) {
    return fail("prime_missing_seed_live_keys");
  }
  return true;
}

bool sim_defer_world_swap(size_t queued, size_t max_queued, size_t pending_req, double waited_ms, double max_wait_ms) {
  return (queued > max_queued || pending_req > 0u) && waited_ms < max_wait_ms;
}

void test_world_swap_residency_contracts() {
  const std::string residency_src = read_repo_file("apps/carview/render/world_material_residency.h");
  const std::string async_src = read_repo_file("apps/carview/render/scene_host_async_world.cpp");
  const std::string prime_src = read_repo_file("libs/forzatech_render/src/forzatech_prime_async.h");
  std::string reason;
  CHECK(audit_residency_swap_gate(residency_src, async_src, prime_src, &reason));

  // At 144 Hz, frame 60 is only ~417 ms — must keep waiting while required textures are pending.
  CHECK(sim_defer_world_swap(120u, 32u, 15u, 417.0, 4000.0));
  CHECK(sim_defer_world_swap(10u, 32u, 1u, 1500.0, 4000.0));
  CHECK(!sim_defer_world_swap(16u, 32u, 0u, 417.0, 4000.0));
  CHECK(!sim_defer_world_swap(120u, 32u, 15u, 4000.0, 4000.0));

  // Negative controls: old bugs MUST be rejected by the contract audit.
  CHECK(!audit_residency_swap_gate("inline size_t count_missing_or_pending_required() { if (sit == states.end()) "
                                   "continue; }\ninline MaterialResidencyCounters counters(",
                                   async_src, prime_src, &reason) &&
        reason == "unrequested_not_counted_as_pending");
  CHECK(!audit_residency_swap_gate(residency_src, async_src + "\nconstexpr size_t kMaxRequiredTexWaitFrames = 60u;",
                                   prime_src, &reason) &&
        reason == "frame_count_wait_cap_present");
  const std::string bad_prime = "ctx.scene->invalidate_async_world_live_keys();";
  CHECK(!audit_residency_swap_gate(residency_src, async_src, bad_prime, &reason) &&
        reason == "prime_invalidates_live_keys");
}

bool audit_bindless_fade_and_prime_keys(const std::string& stream_src, const std::string& cache_src,
                                        const std::string& prime_src, std::string* reason = nullptr) {
  auto fail = [&](const char* msg) {
    if (reason) *reason = msg;
    return false;
  };
  if (stream_src.find("!gpu_world_ && swap_fade_seconds_ > 0") == std::string::npos) {
    return fail("bindless_fading_draws_missing_sets");
  }
  if (cache_src.find("m.blend >= 2u") == std::string::npos) {
    return fail("alpha_blend_missing_from_required_base_textures");
  }
  if (prime_src.find("world_chunk_cache::build_units_for_snapshot(") == std::string::npos ||
      prime_src.find("world_chunk_cache::assemble_delta_geometry(") == std::string::npos ||
      prime_src.find("/*merge_static_draws=*/false") == std::string::npos) {
    return fail("prime_spawn_divergent_draw_keys");
  }
  if (prime_src.find("primary->build_world(") != std::string::npos) {
    return fail("prime_spawn_uses_merged_build_world");
  }
  if (prime_src.find("build_world_triangles_from_batches(") != std::string::npos) {
    return fail("prime_spawn_double_decodes_world_triangles");
  }
  if (prime_src.find("&res.required_tex_data") == std::string::npos) {
    return fail("prime_spawn_drops_decoded_textures_to_deferred");
  }
  if (prime_src.find("commit_primed_world(") == std::string::npos) {
    return fail("prime_spawn_skips_scene_host_origin_commit");
  }
  return true;
}

bool audit_scene_host_prime_commit(const std::string& host_src, const std::string& cache_src,
                                   std::string* reason = nullptr) {
  auto fail = [&](const char* msg) {
    if (reason) *reason = msg;
    return false;
  };
  const size_t fn = host_src.find("SceneHost::commit_primed_world(");
  if (fn == std::string::npos) return fail("missing_commit_primed_world");
  const std::string body = host_src.substr(fn, 240u);
  if (body.find("world_origin_x_ = ox") == std::string::npos ||
      body.find("world_origin_z_ = oz") == std::string::npos ||
      body.find("world_chunk_count_ = chunk_count") == std::string::npos) {
    return fail("commit_primed_world_missing_origin_or_chunks");
  }
  if (cache_src.find("if (out_textures) {\n      out_textures->push_back(std::move(tex));") == std::string::npos) {
    return fail("world_chunk_cache_missing_out_textures_sink");
  }
  return true;
}

void test_bindless_fade_and_prime_keys_contracts() {
  const std::string stream_src = read_repo_file("apps/carview/showroom_world_stream.cpp");
  const std::string cache_src = read_repo_file("apps/carview/render/world_chunk_cache.cpp");
  const std::string prime_src = read_repo_file("libs/forzatech_render/src/forzatech_prime_async.h");
  const std::string host_src = read_repo_file("apps/carview/render/scene_host.cpp");
  std::string reason;
  CHECK(audit_bindless_fade_and_prime_keys(stream_src, cache_src, prime_src, &reason));
  CHECK(audit_scene_host_prime_commit(host_src, cache_src, &reason));

  // Negative controls: re-introducing any of the bugs MUST fail naming the defect.
  const std::string bad_stream = "const bool fade = swap_fade_seconds_ > 0 && world_textured_;";
  CHECK(!audit_bindless_fade_and_prime_keys(bad_stream, cache_src, prime_src, &reason) &&
        reason == "bindless_fading_draws_missing_sets");
  const std::string bad_cache = "if (m.blend == 0u || m.blend == 1u) {}";
  CHECK(!audit_bindless_fade_and_prime_keys(stream_src, bad_cache, prime_src, &reason) &&
        reason == "alpha_blend_missing_from_required_base_textures");
  const std::string bad_prime = "carview::WorldGeometry geom = primary->build_world(wt);";
  CHECK(!audit_bindless_fade_and_prime_keys(stream_src, cache_src, bad_prime, &reason) &&
        reason == "prime_spawn_divergent_draw_keys");
  const std::string prime_canon =
      "world_chunk_cache::build_units_for_snapshot(c) world_chunk_cache::assemble_delta_geometry( "
      "/*merge_static_draws=*/false";
  CHECK(!audit_bindless_fade_and_prime_keys(stream_src, cache_src, prime_canon + " build_world_triangles_from_batches(",
                                            &reason) &&
        reason == "prime_spawn_double_decodes_world_triangles");
  CHECK(!audit_bindless_fade_and_prime_keys(stream_src, cache_src, prime_canon, &reason) &&
        reason == "prime_spawn_drops_decoded_textures_to_deferred");
  CHECK(!audit_bindless_fade_and_prime_keys(stream_src, cache_src, prime_canon + " &res.required_tex_data", &reason) &&
        reason == "prime_spawn_skips_scene_host_origin_commit");
  CHECK(!audit_scene_host_prime_commit("void SceneHost::commit_primed_world() {}", cache_src, &reason) &&
        reason == "commit_primed_world_missing_origin_or_chunks");
  CHECK(!audit_scene_host_prime_commit(host_src, "", &reason) &&
        reason == "world_chunk_cache_missing_out_textures_sink");
}

bool audit_slice4_prerace_rivals_sources(const std::string& actors_src, const std::string& host_src,
                                         const std::string& anim_src, const std::string& ctx_src,
                                         std::string* reason = nullptr) {
  auto fail = [&](const char* msg) {
    if (reason) *reason = msg;
    return false;
  };
  if (actors_src.find("classify_driver_zip_member(") == std::string::npos ||
      actors_src.find("kSlotRivalBase") == std::string::npos) {
    return fail("actors_missing_rival_traffic_assets");
  }
  if (actors_src.find("guest_car_has_baked_driver(") == std::string::npos) {
    return fail("actors_missing_guest_driver_fix");
  }
  if (actors_src.find("pc.params[2] = 1.0f;") != std::string::npos ||
      actors_src.find("is_open_cockpit_name(") == std::string::npos) {
    return fail("actors_hardcodes_guest_closed_cab");
  }
  const size_t set_drv = host_src.find("primary_->set_driver_visible(!showroom_interior_);");
  const size_t apply_p0 = host_src.find("apply_car_wheels(*primary_, p0);");
  if (set_drv == std::string::npos || (apply_p0 != std::string::npos && set_drv > apply_p0) ||
      host_src.find("if (have_player) { primary_->set_driver_visible(!showroom_interior_);") != std::string::npos) {
    return fail("set_driver_visible_gated_on_have_player");
  }
  if (anim_src.find("kMaxDecodedGeomPgeos = 1024;") == std::string::npos) {
    return fail("animated_pgeo_cap_below_archive_count");
  }
  if (ctx_src.find("burst_drain") == std::string::npos) {
    return fail("missing_prerace_rival_burst_drain");
  }
  return true;
}

void test_slice4_prerace_rivals_and_driver_zip() {
  namespace rd = carview::rival_drivers;
  CHECK(rd::match_rival_traffic_member("driver_rivaltraffic01.skinbin", ".skinbin") == 0);
  CHECK(rd::match_rival_traffic_member("driver_rivaltraffic08.skinbin", ".skinbin") == 7);
  CHECK(rd::match_rival_traffic_member("driver_rivaltraffic07_d.xds", "_d.xds") == 6);
  CHECK(rd::match_rival_traffic_member("driver_rivaltraffic00.skinbin", ".skinbin") == -1);
  CHECK(rd::match_rival_traffic_member("driver_rivaltraffic09.skinbin", ".skinbin") == -1);
  CHECK(rd::match_rival_traffic_member("drivertraffic01.skinbin", ".skinbin") == -1);
  CHECK(rd::is_open_cockpit_name("maz_miata_94"));
  CHECK(rd::is_open_cockpit_name("fer_california_09"));
  CHECK(!rd::is_open_cockpit_name("tvr_sagaris_05"));
  CHECK(!rd::guest_car_has_baked_driver(false, false, false));
  CHECK(rd::guest_car_has_baked_driver(false, false, true));
  CHECK(rd::guest_car_has_baked_driver(false, true, false));
  CHECK(!rd::guest_car_has_baked_driver(true, true, true));

  std::array<bool, rd::kTotalGuestSlots> built{};
  built[rd::kSlotFreeRoam] = built[rd::kSlotRace] = true;
  built[rd::kSlotTraffic0] = built[rd::kSlotTraffic1] = true;
  for (uint32_t i = 0; i < rd::kRivalTrafficCount; ++i) built[rd::kSlotRivalBase + i] = true;
  const uint32_t trf = rd::select_guest_driver_slot(true, true, 0u, built);
  CHECK(trf == rd::kSlotTraffic0 || trf == rd::kSlotTraffic1);
  const uint32_t riv = rd::select_guest_driver_slot(false, true, 0x3ull << 32, built);
  CHECK(riv >= rd::kSlotRivalBase && riv < rd::kTotalGuestSlots);
  std::array<bool, rd::kTotalGuestSlots> no_rivals{};
  no_rivals[rd::kSlotFreeRoam] = no_rivals[rd::kSlotRace] = true;
  CHECK(rd::select_guest_driver_slot(false, true, 0u, no_rivals) == rd::kSlotRace);
  CHECK(rd::select_guest_driver_slot(false, false, 0u, no_rivals) == rd::kSlotFreeRoam);

  const std::string actors_src = read_repo_file("apps/carview/showroom_actors.cpp");
  const std::string host_src = read_repo_file("apps/carview/render/scene_host.cpp");
  const std::string anim_src = read_repo_file("libs/world/src/world_anim.cpp");
  const std::string ctx_src = read_repo_file("libs/forzatech_render/src/forzatech_render_context.cpp") + "\n" +
                              read_repo_file("libs/forzatech_render/src/forzatech_car_bridge.cpp") + "\n" +
                              read_repo_file("libs/forzatech_render/src/forzatech_render_mount.cpp");
  std::string reason;
  CHECK(audit_slice4_prerace_rivals_sources(actors_src, host_src, anim_src, ctx_src, &reason));

  // Negative controls.
  CHECK(!audit_slice4_prerace_rivals_sources("pc.params[2] = 1.0f;", host_src, anim_src, ctx_src, &reason) &&
        reason == "actors_missing_rival_traffic_assets");
  CHECK(!audit_slice4_prerace_rivals_sources(
            "classify_driver_zip_member( kSlotRivalBase guest_car_has_baked_driver( pc.params[2] = 1.0f;", host_src,
            anim_src, ctx_src, &reason) &&
        reason == "actors_hardcodes_guest_closed_cab");
  CHECK(!audit_slice4_prerace_rivals_sources(actors_src,
                                             "if (have_player) { primary_->set_driver_visible(!showroom_interior_); }",
                                             anim_src, ctx_src, &reason) &&
        reason == "set_driver_visible_gated_on_have_player");
  CHECK(!audit_slice4_prerace_rivals_sources(actors_src, host_src, "constexpr size_t kMaxDecodedGeomPgeos = 512;",
                                             ctx_src, &reason) &&
        reason == "animated_pgeo_cap_below_archive_count");

  // Optional retail Driver.zip verification when local game data is mounted.
  const std::filesystem::path drv_zip = "C:/Users/neri/code/horizon1-recomp/.local/game/base/media/cars/Driver.zip";
  std::error_code ec;
  if (std::filesystem::exists(drv_zip, ec)) {
    std::string aerr;
    auto arc = fh1::Archive::open(drv_zip, &aerr);
    CHECK(arc != nullptr);
    if (arc) {
      int parsed_rivals = 0;
      bool parsed_driver02 = false;
      for (const auto& m : arc->members()) {
        std::string b = m.name;
        for (char& c : b) {
          if (c >= 'A' && c <= 'Z') c = char(c + ('a' - 'A'));
        }
        const int ri = rd::match_rival_traffic_member(b, ".skinbin");
        if (ri >= 0 || b == "driver02.skinbin") {
          const auto dat = arc->read(m.name);
          world::SpectatorMeshLod lod{};
          const bool ok = dat.ok() && world::parse_skinbin(dat.data, lod, 0) && !lod.vertices.empty();
          CHECK(ok);
          if (ri >= 0 && ok) ++parsed_rivals;
          if (b == "driver02.skinbin" && ok) parsed_driver02 = true;
        }
      }
      CHECK(parsed_rivals == 8);
      CHECK(parsed_driver02);
    }
  }
}

bool audit_unchanged_frame_fast_paths(const std::string& wl_src, const std::string& hud_src, std::string* reason) {
  auto fail = [&](const char* r) {
    if (reason) *reason = r;
    return false;
  };
  if (wl_src.find("should_reconcile_guest_crowds(") == std::string::npos) {
    return fail("world_life_missing_crowd_cache_guard");
  }
  if (wl_src.find("should_reconcile_guest_skids(") == std::string::npos) {
    return fail("world_life_missing_skid_cache_guard");
  }
  if (wl_src.find("should_reconcile_guest_particles(") == std::string::npos) {
    return fail("world_life_missing_particle_cache_guard");
  }
  if (wl_src.find("particle_cache_.dirty = true") == std::string::npos) {
    return fail("world_life_missing_particle_origin_swap_dirty");
  }
  if (wl_src.find("crowd_pool_.acquire()") == std::string::npos ||
      wl_src.find("should_upload_spectator_mesh(") == std::string::npos ||
      wl_src.find("WorldLifeTiming") == std::string::npos) {
    return fail("world_life_missing_round2d_pool_or_timing");
  }
  if (hud_src.find("compute_hud_state_hash(") == std::string::npos ||
      hud_src.find("should_rebuild_hud(") == std::string::npos) {
    return fail("hud_missing_unchanged_frame_cache_guard");
  }
  return true;
}

void test_round2d_pool_and_stream_hygiene() {
  namespace ft = shift::forzatech_render;
  ft::CrowdSnapshotPool<int> pool;
  auto a = pool.acquire();
  a->push_back(1);
  // While `a` is held externally, pool must hand out slot 1 without mutating `a`.
  auto b = pool.acquire();
  CHECK(b.get() != a.get());
  b->push_back(2);
  // Holding both slots forces a fresh overflow allocation without aliasing `a` or `b`.
  auto c = pool.acquire();
  CHECK(c.get() != a.get() && c.get() != b.get());
  a.reset();
  // Releasing `a` makes slot 0 recyclable on the next acquire().
  auto d = pool.acquire();
  CHECK(d->size() == 1u && (*d)[0] == 1);
  CHECK(!ft::should_upload_spectator_mesh(false, 0u));
  CHECK(ft::should_upload_spectator_mesh(true, 0u));
  CHECK(ft::should_upload_spectator_mesh(false, 3u));
  CHECK(ft::should_upload_spectator_mesh(true, 3u));

  const std::string async_src = read_repo_file("apps/carview/render/scene_host_async_world.cpp");
  const size_t first_pt = async_src.find("struct PollTiming");
  CHECK(first_pt != std::string::npos);
  CHECK(async_src.find("struct PollTiming", first_pt + 1u) == std::string::npos);

  // Round 3C contract: worker-thread glow prebuild + queue-saturation fast path + mutex guard.
  const std::string lights_src = read_repo_file("apps/carview/render/world_lights.cpp");
  CHECK(async_src.find("build_world_light_glows_async(") != std::string::npos);
  CHECK(async_src.find("if (queued >= kMaxDeferredTexQueueBeforeSwap) return true;") != std::string::npos);
  CHECK(lights_src.find("fixture_store_mutex()") != std::string::npos);
  CHECK(lights_src.find("build_world_light_glows_async(") != std::string::npos);
  CHECK(lights_src.find("thread_local std::vector<Cand> fest_cands;") != std::string::npos);
}

bool audit_round4c_prepack_sources(const std::string& worker_src, const std::string& wl_src,
                                   const std::string& hooks_src, std::string* reason) {
  auto fail = [&](const char* r) {
    if (reason) *reason = r;
    return false;
  };
  if (worker_src.find("pack_spectator_world_verts(") == std::string::npos) return fail("worker_missing_prepack");
  if (wl_src.find("ScopedPrepackedSpectator") == std::string::npos) return fail("wl_missing_scoped_prepack");
  if (hooks_src.find("current_prepacked_spectator()") == std::string::npos) return fail("hooks_missing_prepack_read");
  if (hooks_src.find("spectator_prepack_origin_matches(") == std::string::npos)
    return fail("hooks_missing_origin_guard");
  return true;
}

void test_round4c_spectator_prepack() {
  CHECK(carview::spectator_prepack_origin_matches(100.0, -250.0, 100.0, -250.0));
  CHECK(!carview::spectator_prepack_origin_matches(100.0, -250.0, 164.0, -250.0));
  CHECK(!carview::spectator_prepack_origin_matches(100.0, -250.0, 100.0, -186.0));
  CHECK(carview::current_prepacked_spectator() == nullptr);
  const int dummy = 42;
  const carview::PrepackedSpectatorPayload p1{&dummy, 3u, 3u, 10.0, 20.0};
  const carview::PrepackedSpectatorPayload p2{&dummy, 6u, 3u, 30.0, 40.0};
  {
    const carview::ScopedPrepackedSpectator g1(&p1);
    CHECK(carview::current_prepacked_spectator() == &p1);
    {
      const carview::ScopedPrepackedSpectator g2(&p2);
      CHECK(carview::current_prepacked_spectator() == &p2);
    }
    CHECK(carview::current_prepacked_spectator() == &p1);
  }
  CHECK(carview::current_prepacked_spectator() == nullptr);

  const std::string worker_src = read_repo_file("libs/forzatech_render/src/forzatech_world_anim_worker.cpp");
  const std::string wl_src = read_repo_file("libs/forzatech_render/src/forzatech_world_life.cpp");
  const std::string hooks_src = read_repo_file("apps/carview/render/showroom_multi_title_hooks.cpp");
  std::string reason;
  CHECK(audit_round4c_prepack_sources(worker_src, wl_src, hooks_src, &reason));
  CHECK(!audit_round4c_prepack_sources(worker_src, wl_src, "current_prepacked_spectator()", &reason) &&
        reason == "hooks_missing_origin_guard");
}

void test_unchanged_frame_fast_paths() {
  namespace ft = shift::forzatech_render;

  // Crowds: initial reconciles, unchanged skips, hash or count change triggers.
  ft::GuestCrowdCacheKey cc{};
  CHECK(ft::should_reconcile_guest_crowds(cc, 0x1111u, 120u));
  cc = {true, 0x1111u, 120u};
  CHECK(!ft::should_reconcile_guest_crowds(cc, 0x1111u, 120u));
  CHECK(ft::should_reconcile_guest_crowds(cc, 0x2222u, 120u));
  CHECK(ft::should_reconcile_guest_crowds(cc, 0x1111u, 121u));

  // Skidmarks: dirty triggers, unchanged skips, hash or count change triggers.
  ft::GuestSkidCacheKey sc{};
  CHECK(ft::should_reconcile_guest_skids(sc, 0u, 0u));
  sc = {false, 0xABCDu, 16u};
  CHECK(!ft::should_reconcile_guest_skids(sc, 0xABCDu, 16u));
  CHECK(ft::should_reconcile_guest_skids(sc, 0xABCEu, 16u));
  CHECK(ft::should_reconcile_guest_skids(sc, 0xABCDu, 17u));
  sc.dirty = true;
  CHECK(ft::should_reconcile_guest_skids(sc, 0xABCDu, 16u));

  // Particles: empty clears once then skips; unchanged skips; any key delta triggers.
  const std::array<float, 3> eye0{10.0f, 2.0f, 30.0f};
  const std::array<float, 3> eye_tiny{10.02f, 2.0f, 30.01f};
  const std::array<float, 3> eye_moved{10.10f, 2.0f, 30.0f};
  ft::GuestParticleCacheKey pc{};
  CHECK(ft::should_reconcile_guest_particles(pc, 0u, 0u, 0u, 0.25f, false, eye0));
  pc = {false, false, false, 0u, 0u, 0u, 0.25f, eye0};
  CHECK(!ft::should_reconcile_guest_particles(pc, 0u, 0u, 0u, 0.25f, false, eye_moved));
  pc.had_particles = true;
  CHECK(ft::should_reconcile_guest_particles(pc, 0u, 0u, 0u, 0.25f, false, eye0));
  pc = {false, true, false, 0x9999u, 24u, 2u, 0.25f, eye0};
  CHECK(!ft::should_reconcile_guest_particles(pc, 0x9999u, 24u, 2u, 0.25f, false, eye_tiny));
  CHECK(ft::should_reconcile_guest_particles(pc, 0x999Au, 24u, 2u, 0.25f, false, eye0));
  CHECK(ft::should_reconcile_guest_particles(pc, 0x9999u, 25u, 2u, 0.25f, false, eye0));
  CHECK(ft::should_reconcile_guest_particles(pc, 0x9999u, 24u, 3u, 0.25f, false, eye0));
  CHECK(ft::should_reconcile_guest_particles(pc, 0x9999u, 24u, 2u, 0.50f, false, eye0));
  CHECK(ft::should_reconcile_guest_particles(pc, 0x9999u, 24u, 2u, 0.25f, true, eye0));
  CHECK(ft::should_reconcile_guest_particles(pc, 0x9999u, 24u, 2u, 0.25f, false, eye_moved));
  CHECK(ft::should_reconcile_guest_particles(pc, 0u, 24u, 2u, 0.25f, false, eye0));

  // HUD cache hash: identical skips, telemetry/blip/checkpoint/route/minimap changes trigger.
  ShiftDrivingHudState hud{};
  hud.enabled = 1u;
  hud.show_minimap = 1u;
  hud.speed_mps = 42.0f;
  hud.rpm = 5100.0f;
  hud.gear = 4;
  ShiftMinimapBlip blip{};
  blip.world_x = 120.0;
  blip.world_z = -50.0;
  hud.blips = &blip;
  hud.blip_count = 1u;
  ShiftFrameDesc frame{};
  frame.hud = &hud;
  frame.view_proj_d[0] = 1.0;

  const uint64_t h0 = ft::compute_hud_state_hash(frame, 3840u, 2160u, 1u, 1u, 0.0f, 0.0f, 0.0f, 0.0f);
  ft::HudBuildCacheKey hk{true, h0};
  // Camera matrix change without blip labels must NOT bust the HUD cache.
  frame.view_proj_d[0] = 2.0;
  CHECK(!ft::should_rebuild_hud(hk, ft::compute_hud_state_hash(frame, 3840u, 2160u, 1u, 1u, 0.0f, 0.0f, 0.0f, 0.0f),
                                false));
  // Telemetry & array deltas MUST bust the HUD cache.
  hud.rpm = 5150.0f;
  CHECK(ft::should_rebuild_hud(hk, ft::compute_hud_state_hash(frame, 3840u, 2160u, 1u, 1u, 0.0f, 0.0f, 0.0f, 0.0f),
                               false));
  hud.rpm = 5100.0f;
  CHECK(ft::should_rebuild_hud(hk, ft::compute_hud_state_hash(frame, 3840u, 2160u, 2u, 1u, 0.0f, 0.0f, 0.0f, 0.0f),
                               false));
  CHECK(ft::should_rebuild_hud(hk, ft::compute_hud_state_hash(frame, 3840u, 2160u, 1u, 2u, 0.0f, 0.0f, 0.0f, 0.0f),
                               false));
  std::snprintf(blip.label, sizeof(blip.label), "Horizon");
  const uint64_t h_lbl = ft::compute_hud_state_hash(frame, 3840u, 2160u, 1u, 1u, 0.0f, 0.0f, 0.0f, 0.0f);
  CHECK(h_lbl != h0);
  frame.view_proj_d[0] = 3.0;
  CHECK(ft::compute_hud_state_hash(frame, 3840u, 2160u, 1u, 1u, 0.0f, 0.0f, 0.0f, 0.0f) != h_lbl);

  // Source contracts + negative controls.
  const std::string wl_src = read_repo_file("libs/forzatech_render/src/forzatech_world_life.cpp");
  const std::string hud_src = read_repo_file("libs/forzatech_render/src/forzatech_hud.cpp");
  std::string reason;
  CHECK(audit_unchanged_frame_fast_paths(wl_src, hud_src, &reason));
  CHECK(!audit_unchanged_frame_fast_paths("should_reconcile_guest_crowds( should_reconcile_guest_skids(", hud_src,
                                          &reason) &&
        reason == "world_life_missing_particle_cache_guard");
  CHECK(!audit_unchanged_frame_fast_paths(wl_src, "build_and_push()", &reason) &&
        reason == "hud_missing_unchanged_frame_cache_guard");
}

void test_issue4_prime_batch_and_dma_caps() {
  namespace wt = carview::world_texture_batch;
  std::vector<uint64_t> sizes(439u, 256ull << 10);  // 439 x 256 KiB = 109.75 MiB
  const auto chunks = wt::plan_chunks(sizes);
  CHECK(chunks.size() == 2u && chunks[0].begin == 0u && chunks[1].end == 439u);
  CHECK(chunks[0].bytes <= wt::kMaxChunkBytes && chunks[1].bytes <= wt::kMaxChunkBytes);
  CHECK(wt::plan_chunks({}).empty());
  const std::vector<uint64_t> huge{96ull << 20, 1ull << 20};
  const auto hc = wt::plan_chunks(huge);
  CHECK(hc.size() == 2u && hc[0].end == 1u && hc[1].begin == 1u && hc[1].end == 2u);
  CHECK(wt::should_log_slow_batch(12.0, 1u, 0u) && !wt::should_log_slow_batch(5.0, 10u, 1u));
  const std::string prime = read_repo_file("libs/forzatech_render/src/forzatech_prime_async.h");
  const std::string wgpu = read_repo_file("apps/carview/showroom_world_gpu.cpp");
  const std::string sched = read_repo_file("apps/carview/render/world_upload_scheduler.h");
  CHECK(prime.find("sr.upload_world_textures(") != std::string::npos);
  CHECK(prime.find("sr.ensure_world_texture(") == std::string::npos);
  CHECK(prime.find("shared_render_cache()") != std::string::npos);
  CHECK(prime.find("WorldRenderChunkCache prime_cache;") == std::string::npos);
  CHECK(prime.find("geom.textures.push_back(") != std::string::npos);
  CHECK(wgpu.find("world_texture_batch::upload_all(") != std::string::npos);
  CHECK(wgpu.find("upload_texture(&t->texture") == std::string::npos);
  CHECK(sched.find("2ull << 20") != std::string::npos && sched.find("return 96u;") != std::string::npos);
  CHECK(prime.find("upload_missing_prime_textures(") != std::string::npos);
  // Part B (#309): teleport / far-jump / initial-expansion atomic texture staging & cache-hit residency.
  CHECK(wt::should_atomic_stage_textures(true, 0.0, 0.0));
  CHECK(wt::should_atomic_stage_textures(false, 200.0, 200.0));
  CHECK(wt::should_atomic_stage_textures(false, 0.0, 0.0, true));
  CHECK(!wt::should_atomic_stage_textures(false, 100.0, 100.0, false));
  const std::string async = read_repo_file("apps/carview/render/scene_host_async_world.cpp");
  const std::string wcc = read_repo_file("apps/carview/render/world_chunk_cache.cpp");
  const std::string sws = read_repo_file("apps/carview/showroom_world_stream.cpp");
  CHECK(async.find("should_atomic_stage_textures(") != std::string::npos);
  CHECK(async.find("is_initial_expansion") != std::string::npos);
  CHECK(async.find("pack_atomic_textures(") != std::string::npos);
  CHECK(async.find("upload_atomic_cubemaps(") != std::string::npos);
  CHECK(async.find("&decoded_tex") != std::string::npos);
  CHECK(wcc.find("all_unit_textures_resident(*hit, primary)") != std::string::npos);
  CHECK(prime.find("live_near") != std::string::npos);
  CHECK(sws.find("> 250.0;") != std::string::npos);
}

}  // namespace

int main() {
  test_ram_tier_auto_selection();
  test_env_overrides();
  test_stream_visual_limits_scaling();
  test_gpu_memory_budget_scaling();
  test_negative_controls();
  test_world_swap_residency_contracts();
  test_bindless_fade_and_prime_keys_contracts();
  test_slice4_prerace_rivals_and_driver_zip();
  test_unchanged_frame_fast_paths();
  test_round2d_pool_and_stream_hygiene();
  test_round4c_spectator_prepack();
  test_issue4_prime_batch_and_dma_caps();
  if (failures == 0) std::printf("ultra_preload_policy_tests: ok\n");
  return failures == 0 ? 0 : 1;
}
