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
      p.rewind_history_samples = 8u;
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
      p.visual_recenter_m = 64.0;
      p.prefetch_lead_s = 3.5;
      p.prefetch_max_lead_m = 220.0;
      p.rewind_history_samples = 32u;
      p.allow_extent_warming = true;
      p.extent_cache_budget_bytes = 1024ull << 20;
      break;
  }
  return p;
}

StreamingPolicy detect_streaming_policy() {
  const uint64_t ram_mb = query_host_ram_mb();
  StreamingTier tier = StreamingTier::kStandard;
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
  tier = StreamingTier::kConstrained;
#else
  if (ram_mb <= 10240ull)
    tier = StreamingTier::kConstrained;
  else if (ram_mb >= 28672ull)
    tier = StreamingTier::kHigh;
  else
    tier = StreamingTier::kStandard;
#endif
  if (const char* env = std::getenv("SHIFT_STREAMING_TIER"); env && *env) {
    const std::string lo = shift::core::lower_ascii(env);
    if (lo == "low" || lo == "constrained")
      tier = StreamingTier::kConstrained;
    else if (lo == "medium" || lo == "standard")
      tier = StreamingTier::kStandard;
    else if (lo == "high")
      tier = StreamingTier::kHigh;
    else if (lo == "ultra" || lo == "preload")
      tier = StreamingTier::kUltra;
  }
  StreamingPolicy p = streaming_policy_for_tier(tier, ram_mb);
#ifdef __ANDROID__
  // Android's Scudo allocator caps primary size classes (e.g. 64 KiB) at 256 MiB mapped;
  // keep CPU streaming caches compact (~192 MiB total) so extended open-world drives never hit Scudo OOM.
  if (tier == StreamingTier::kConstrained) {
    p.rmb_cache_entries = 768u;
    p.rmb_cache_bytes = 64ull << 20;
    p.pvsz_cache_entries = 256u;
    p.pgeo_cache_entries = 512u;
    p.fiz_cache_entries = 384u;
    p.batch_cache_bytes = 64ull << 20;
    p.render_cache_bytes = 64ull << 20;
  }
#endif
  if (const char* e = std::getenv("SHIFT_EXTENT_WARM"); e && *e) {
    p.allow_extent_warming = (e[0] == '1');
  }
  return p;
}

}  // namespace world
