// Hardware-scaled independent open-world streaming policy parameters (Phase 3).
// Decouples system RAM, storage latency, scheduling cadence, and PVS safety margin.
#pragma once

#include <cstddef>
#include <cstdint>

namespace world {

enum class StreamingTier : uint8_t {
  kConstrained = 0,  // <= 8 GB RAM / Android / Web
  kStandard = 1,     // 16 GB RAM
  kHigh = 2,         // 32+ GB RAM
  kUltra = 3,        // Explicit opt-in / 32-64 GB RAM preload
};

struct StreamingPolicy {
  StreamingTier tier = StreamingTier::kStandard;
  uint64_t host_ram_mb = 16384;

  // Decoded / raw RAM cache budgets (real heap-byte accounted).
  size_t rmb_cache_entries = 8192u;
  size_t rmb_cache_bytes = 1024ull << 20;
  size_t pvsz_cache_entries = 2816u;
  size_t pgeo_cache_entries = 11520u;
  size_t fiz_cache_entries = 8000u;
  size_t batch_cache_bytes = 768ull << 20;
  size_t render_cache_bytes = 768ull << 20;

  // Decoupled scheduling cadence vs. visibility safety margin vs. collision residency.
  double visual_recenter_m = 72.0;
  double pvs_coverage_safety_m = 120.0;  // Must stay >= 120 m to preserve road coverage.
  double collision_recenter_m = 48.0;
  double collision_radius_m = 420.0;
  double prefetch_lead_s = 2.2;
  double prefetch_max_lead_m = 140.0;
  double teleport_jump_m = 350.0;
  size_t rewind_history_samples = 16u;

  // Storage policy (Phase 4): optional resolved-extent warming (never forced on low RAM).
  bool allow_extent_warming = false;
  size_t extent_cache_budget_bytes = 0u;
};

// Detects host physical RAM (and honors SHIFT_STREAMING_TIER=low|standard|high|ultra).
StreamingPolicy detect_streaming_policy();
StreamingPolicy streaming_policy_for_tier(StreamingTier tier, uint64_t host_ram_mb);
const char* streaming_tier_name(StreamingTier tier);

}  // namespace world
