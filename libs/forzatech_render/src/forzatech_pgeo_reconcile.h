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

}  // namespace shift::forzatech_render
