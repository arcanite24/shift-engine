// Guest-authoritative crowd spectator reconciliation & frustum helpers (Vulkan-free).
#pragma once

#include <cstdint>
#include <vector>

#include "shift/forzatech_render_api.h"
#include "world/world_crowd_builder.h"

namespace shift::forzatech_render {

struct CrowdReconcileDiag {
  uint32_t input_count = 0u;
  uint32_t accepted_count = 0u;
  uint32_t walker_count = 0u;
  uint32_t extra_skipped_count = 0u;
  uint32_t unresolved_class_count = 0u;
};

// Reconciles guest runtime crowd spectators into `out` under
// SHIFT_FRAME_FLAG_AUTH_CROWDS with zero silent class-index fallbacks.
void reconcile_guest_crowds(const world::SpectatorCatalog& cat, const ShiftFrameDesc& frame, bool allow_extra,
                            std::vector<world::GuestCrowdSpectator>& out, CrowdReconcileDiag* out_diag = nullptr);

// Builds a spectator frustum directly from the current frame's view_proj_d
// with velocity-padded margin so fast race turns never pop spectators.
world::SpectatorFrustum build_crowd_frustum_from_frame(const ShiftFrameDesc& frame, bool reverse_z,
                                                       float extra_margin_m);

// Pure 60 Hz cadence gate for steady-count crowd hash changes (e.g. moving walkers) so
// 144 Hz submission does not copy 4,000 spectators faster than WorldAnimWorker consumes
// them (60 Hz), while structural count changes and initial loads reconcile immediately.
inline bool should_reconcile_crowd_snapshot(bool cache_valid, uint64_t cached_hash, uint32_t cached_count,
                                            uint64_t next_hash, uint32_t next_count, float& accum_s, float dt_s,
                                            float interval_s = 1.0f / 60.0f) {
  if (dt_s > 0.0f) accum_s += dt_s;
  if (!cache_valid || next_count != cached_count) {
    accum_s = 0.0f;
    return true;
  }
  if (next_hash == cached_hash) return false;
  if (accum_s < interval_s) return false;
  accum_s = (interval_s > 0.0f && accum_s - interval_s < interval_s) ? (accum_s - interval_s) : 0.0f;
  return true;
}

}  // namespace shift::forzatech_render
