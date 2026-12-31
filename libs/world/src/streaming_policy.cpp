#include "world/streaming_policy.h"

#include <algorithm>
#include <cstdlib>
#include <string>

#include "shift/core/string_utils.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__linux__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace world {
namespace {

uint64_t query_host_ram_mb() {
#if defined(_WIN32)
  MEMORYSTATUSEX st{};
  st.dwLength = sizeof(st);
  if (GlobalMemoryStatusEx(&st)) return uint64_t(st.ullTotalPhys / (1024ull * 1024ull));
#elif defined(__linux__) || defined(__APPLE__)
  const long pages = sysconf(_SC_PHYS_PAGES);
  const long page_sz = sysconf(_SC_PAGESIZE);
  if (pages > 0 && page_sz > 0) return (uint64_t(pages) * uint64_t(page_sz)) / (1024ull * 1024ull);
#endif
  return 16384ull;
}

}  // namespace

const char* streaming_tier_name(StreamingTier tier) {
  switch (tier) {
    case StreamingTier::kConstrained:
      return "constrained";
    case StreamingTier::kStandard:
      return "standard";
    case StreamingTier::kHigh:
      return "high";
    case StreamingTier::kUltra:
      return "ultra";
  }
  return "standard";
}

StreamingPolicy streaming_policy_for_tier(StreamingTier tier, uint64_t host_ram_mb) {
  StreamingPolicy p{};
  p.tier = tier;
  p.host_ram_mb = host_ram_mb;
  p.pvs_coverage_safety_m = 180.0;
  p.collision_recenter_m = 48.0;
  p.collision_radius_m = 420.0;
  p.teleport_jump_m = 350.0;
  switch (tier) {
    case StreamingTier::kConstrained:
      p.pvs_coverage_safety_m = 150.0;
#ifdef __ANDROID__
      // Keep stacked CPU decode/batch/render caches compact on 8 GB unified-RAM Android devices.
      p.rmb_cache_entries = 768u;
      p.rmb_cache_bytes = 96ull << 20;
      p.pvsz_cache_entries = 384u;
      p.pgeo_cache_entries = 512u;
      p.fiz_cache_entries = 512u;
      p.batch_cache_bytes = 96ull << 20;
      p.render_cache_bytes = 128ull << 20;
      p.visual_recenter_m = 64.0;
      p.prefetch_lead_s = 2.0;
      p.prefetch_max_lead_m = 120.0;
#else
      p.rmb_cache_entries = 2048u;
      p.rmb_cache_bytes = 256ull << 20;
      p.pvsz_cache_entries = 512u;
      p.pgeo_cache_entries = 1024u;
      p.fiz_cache_entries = 768u;
      p.batch_cache_bytes = 256ull << 20;
      p.render_cache_bytes = 256ull << 20;
      p.visual_recenter_m = 96.0;
      p.prefetch_lead_s = 1.5;
      p.prefetch_max_lead_m = 90.0;
#endif
      p.rewind_history_samples = 8u;
      p.recommended_stream_radius_m = 650.0;
      p.allow_extent_warming = false;
      p.extent_cache_budget_bytes = 0u;
      break;
    case StreamingTier::kStandard:
      p.rmb_cache_entries = 8192u;
      p.rmb_cache_bytes = 1024ull << 20;
      p.pvsz_cache_entries = 2816u;
      p.pgeo_cache_entries = 11520u;
      p.fiz_cache_entries = 8000u;
      p.batch_cache_bytes = 768ull << 20;
      p.render_cache_bytes = 768ull << 20;
      p.visual_recenter_m = 72.0;
      p.prefetch_lead_s = 2.2;
      p.prefetch_max_lead_m = 140.0;
      p.rewind_history_samples = 16u;
      p.recommended_stream_radius_m = 900.0;
      p.allow_extent_warming = false;
      p.extent_cache_budget_bytes = 256ull << 20;
      break;
    case StreamingTier::kHigh:
      p.rmb_cache_entries = 14000u;
      p.rmb_cache_bytes = 2048ull << 20;
      p.pvsz_cache_entries = 4096u;
      p.pgeo_cache_entries = 16384u;
      p.fiz_cache_entries = 10240u;
      p.batch_cache_bytes = 1536ull << 20;
      p.render_cache_bytes = 1536ull << 20;
      p.visual_recenter_m = 64.0;
      p.prefetch_lead_s = 3.0;
      p.prefetch_max_lead_m = 180.0;
      p.rewind_history_samples = 24u;
      p.recommended_stream_radius_m = 900.0;
      p.allow_extent_warming = false;
      p.extent_cache_budget_bytes = 900ull << 20;
      break;
    case StreamingTier::kUltra:
      p.rmb_cache_entries = 16384u;
      p.rmb_cache_bytes = 3072ull << 20;
      p.pvsz_cache_entries = 4096u;
      p.pgeo_cache_entries = 16384u;
      p.fiz_cache_entries = 10240u;
      p.batch_cache_bytes = 2048ull << 20;
      p.render_cache_bytes = 2048ull << 20;
      // Keep active-scene envelope safe so WorldGpu and deferred uploads never overflow;
      // high-RAM/VRAM preload eliminates disk streaming & eviction via the huge caches below.
      p.visual_recenter_m = 96.0;
      p.pvs_coverage_safety_m = 220.0;
      p.prefetch_lead_s = 3.5;
      p.prefetch_max_lead_m = 220.0;
      p.rewind_history_samples = 32u;
      p.max_prop_stream_radius_m = 1100.0;
      p.recommended_stream_radius_m = 900.0;
      p.max_world_chunks = 2560u;
      p.max_placed_props = 9000u;
      p.max_visual_tris = 8000000u;
      p.allow_extent_warming = true;
      p.extent_cache_budget_bytes = 1024ull << 20;
      // Scale async extent cache & RAM caches when host has >= 28 GiB (32 GB+) or >= 48 GiB (64-128 GB+).
      // Colorado's retail bin.zip is ~2.81 GiB compressed, so >= 3 GiB warms the full archive asynchronously.
      if (host_ram_mb >= 49152ull) {
        p.rmb_cache_entries = 32768u;
        p.rmb_cache_bytes = 4096ull << 20;
        p.pvsz_cache_entries = 8192u;
        p.pgeo_cache_entries = 32768u;
        p.fiz_cache_entries = 24576u;
        p.batch_cache_bytes = 3072ull << 20;
        p.render_cache_bytes = 3072ull << 20;
        p.extent_cache_budget_bytes = 3584ull << 20;
      } else if (host_ram_mb >= 28672ull) {
        p.rmb_cache_entries = 24576u;
        p.pvsz_cache_entries = 8192u;
        p.pgeo_cache_entries = 24576u;
        p.fiz_cache_entries = 16384u;
        p.extent_cache_budget_bytes = 3072ull << 20;
      }
      break;
  }
  return p;
}

StreamVisualLimits compute_stream_visual_limits(const StreamingPolicy& policy, bool tight_pack, double radius_m) {
  StreamVisualLimits lim{};
#ifdef __ANDROID__
  (void)policy;
  (void)tight_pack;
  lim.max_world_chunks = 1792u;
  lim.max_placed_props = 5200u;
  lim.max_visual_tris = 4000000u;
  lim.prop_radius_m = std::min(std::max(radius_m + 140.0, 480.0), 760.0);
  // Preserve full horizon mountain/hill vista chunks (uberlod/middist) so distant hills never
  // vanish behind tree billboards while placed props stay bounded by prop_radius_m.
  lim.chunk_limit_m = std::max(std::max(radius_m, 650.0) * 3.8, 16000.0);
#else
  lim.max_world_chunks = tight_pack ? 768u : policy.max_world_chunks;
  lim.max_placed_props = tight_pack ? 2000u : policy.max_placed_props;
  lim.max_visual_tris = policy.max_visual_tris;
  lim.prop_radius_m = tight_pack ? radius_m : std::min(std::max(radius_m, 920.0), policy.max_prop_stream_radius_m);
  lim.chunk_limit_m =
      tight_pack ? std::max(radius_m * 4.0, 1200.0) : std::max(std::max(radius_m, 650.0) * 3.8, 16000.0);
#endif
  return lim;
}

StreamingTier resolve_streaming_tier(uint64_t host_ram_mb, const char* env_override) {
  StreamingTier tier = StreamingTier::kStandard;
#if defined(__EMSCRIPTEN__)
  (void)host_ram_mb;
  tier = StreamingTier::kConstrained;
#elif defined(__ANDROID__)
  // Scale Android streaming tier by actual device RAM (flagship 12-16 GB devices vs 6-8 GB).
  tier = (host_ram_mb >= 11264ull) ? StreamingTier::kStandard : StreamingTier::kConstrained;
#else
  if (host_ram_mb <= 10240ull) {
    tier = StreamingTier::kConstrained;
  } else if (host_ram_mb >= 28672ull) {
    tier = StreamingTier::kUltra;
  } else {
    tier = StreamingTier::kStandard;
  }
#endif
  if (env_override && *env_override) {
    const std::string lo = shift::core::lower_ascii(env_override);
    if (lo == "low" || lo == "constrained") {
      tier = StreamingTier::kConstrained;
    } else if (lo == "medium" || lo == "standard") {
      tier = StreamingTier::kStandard;
    } else if (lo == "high") {
      tier = StreamingTier::kHigh;
    } else if (lo == "ultra" || lo == "preload") {
      tier = StreamingTier::kUltra;
    }
  }
  return tier;
}

StreamingPolicy build_streaming_policy(uint64_t host_ram_mb, const char* tier_env, const char* extent_warm_env) {
  const StreamingTier tier = resolve_streaming_tier(host_ram_mb, tier_env);
  StreamingPolicy p = streaming_policy_for_tier(tier, host_ram_mb);
#ifdef __ANDROID__
  // Android's Scudo allocator caps primary size classes (e.g. 64 KiB) at 256 MiB mapped;
  // keep per-cache CPU budgets Scudo-safe while enabling 128-256 MiB extent warming so slow
  // microSD / FUSE storage avoids repeated random reads during extended open-world drives.
  if (tier == StreamingTier::kConstrained) {
    p.rmb_cache_entries = 768u;
    p.rmb_cache_bytes = 64ull << 20;
    p.pvsz_cache_entries = 256u;
    p.pgeo_cache_entries = 512u;
    p.fiz_cache_entries = 384u;
    p.batch_cache_bytes = 64ull << 20;
    p.render_cache_bytes = 64ull << 20;
    p.allow_extent_warming = true;
    p.extent_cache_budget_bytes = (host_ram_mb >= 7168ull) ? (128ull << 20) : (64ull << 20);
  } else {
    p.rmb_cache_entries = 1536u;
    p.rmb_cache_bytes = 128ull << 20;
    p.pvsz_cache_entries = 768u;
    p.pgeo_cache_entries = 1024u;
    p.fiz_cache_entries = 768u;
    p.batch_cache_bytes = 128ull << 20;
    p.render_cache_bytes = 128ull << 20;
    p.allow_extent_warming = true;
    p.extent_cache_budget_bytes = (host_ram_mb >= 14336ull) ? (256ull << 20) : (192ull << 20);
  }
#endif
  if (extent_warm_env && *extent_warm_env) {
    p.allow_extent_warming = (extent_warm_env[0] == '1');
  }
  return p;
}

StreamingPolicy detect_streaming_policy() {
  return build_streaming_policy(query_host_ram_mb(), std::getenv("SHIFT_STREAMING_TIER"),
                                std::getenv("SHIFT_EXTENT_WARM"));
}

}  // namespace world
