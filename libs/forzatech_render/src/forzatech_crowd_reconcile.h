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

}  // namespace shift::forzatech_render
