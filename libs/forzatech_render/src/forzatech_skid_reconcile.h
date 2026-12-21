// Guest-authoritative skidmark quad reconciliation (Vulkan-free).
#pragma once

#include <cstdint>
#include <vector>

#include "shift/forzatech_render_api.h"
#include "world/vfx.h"

namespace shift::forzatech_render {

struct SkidReconcileDiag {
  uint32_t input_quad_count = 0u;
  uint32_t asphalt_quad_count = 0u;
  uint32_t rut_quad_count = 0u;
  uint32_t rejected_quad_count = 0u;
};

// Reconciles guest runtime skidmark quads into asphalt & rut triangle lists
// under SHIFT_FRAME_FLAG_AUTH_SKIDMARKS with zero extra Y-lift and exact
// 4-column treadmark.xds UV mapping.
void reconcile_guest_skidmarks(const ShiftFrameDesc& frame, std::vector<world::SkidVertex>& out_asphalt_tris,
                               std::vector<world::SkidVertex>& out_rut_tris, SkidReconcileDiag* out_diag = nullptr);

}  // namespace shift::forzatech_render
