// Guest-authoritative particle batch reconciliation (Vulkan-free).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "shift/forzatech_render_api.h"
#include "world/vfx.h"

namespace shift::forzatech_render {

struct ParticleReconcileDiag {
  uint32_t input_emitter_count = 0u;
  uint32_t input_particle_count = 0u;
  uint32_t emitted_alpha_count = 0u;
  uint32_t emitted_add_count = 0u;
  uint32_t unresolved_effect_count = 0u;
  uint32_t rejected_particle_count = 0u;
  std::vector<std::string> unresolved_effects;
};

// Reconciles live guest particle emitters + particles into alpha and additive
// ParticleSprite lists under SHIFT_FRAME_FLAG_AUTH_PARTICLES, populating
// `out_used_textures` with 1-based texture slot names matching retail effects.zip.
void reconcile_guest_particles(const world::ParticleLibrary& lib, const ShiftFrameDesc& frame,
                               const std::array<float, 3>& eye_game, std::vector<world::ParticleSprite>& out_alpha,
                               std::vector<world::ParticleSprite>& out_additive,
                               std::vector<std::string>& out_used_textures, ParticleReconcileDiag* out_diag = nullptr);

}  // namespace shift::forzatech_render
