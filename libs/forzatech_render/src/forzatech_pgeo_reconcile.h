// Guest-authoritative animated `.pgeo` instance reconciliation (Vulkan-free).
#pragma once

#include <cstdint>
#include <vector>

#include "drive/vehicle.h"
#include "shift/forzatech_render_api.h"
#include "world/world_anim.h"

namespace shift::forzatech_render {

const world::AnimatedPgeoObject* resolve_animated_object_pgeo(const world::SpectatorCatalog& cat,
                                                              const ShiftAnimatedObjectState& ao);

// Reconciles guest runtime checkpoints and animated `.pgeo` objects into `out`.
// Under SHIFT_FRAME_FLAG_AUTH_ANIM_PGEO, guest animated objects are the sole
// authority for animated `.pgeo` instances (no standalone `world_anim` fallback).
void reconcile_runtime_pgeos(const world::SpectatorCatalog& cat, const ShiftFrameDesc& frame,
                             const drive::Ground* ground, std::vector<world::AnimatedPgeoInstance>& out);

// Pure 60 Hz cadence gate for continuous animated `.pgeo` bone/pose updates on high-FPS
// displays (144 Hz): structural/count/stream changes and cutscenes always refresh
// immediately, while steady-count non-cutscene bone animation refreshes at 60 Hz.
inline bool should_refresh_runtime_pgeos(bool pgeo_updated, bool auth_needs_clear, bool active_toggled,
                                         uint32_t prev_count, uint32_t curr_count, bool sig_changed, bool pulse_due,
                                         float& anim_accum_s, float dt_s, float interval_s = 1.0f / 60.0f,
                                         bool is_cutscene = false) {
  if (dt_s > 0.0f) anim_accum_s += dt_s;
  if (pgeo_updated || auth_needs_clear || active_toggled || curr_count != prev_count) {
    anim_accum_s = 0.0f;
    return true;
  }
  if (!sig_changed && !pulse_due) return false;
  if (is_cutscene) {
    anim_accum_s = 0.0f;
    return true;
  }
  if (anim_accum_s < interval_s) return false;
  anim_accum_s = (interval_s > 0.0f && anim_accum_s - interval_s < interval_s) ? (anim_accum_s - interval_s) : 0.0f;
  return true;
}

}  // namespace shift::forzatech_render
