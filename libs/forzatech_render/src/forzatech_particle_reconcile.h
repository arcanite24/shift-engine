// Guest-authoritative particle batch reconciliation (Vulkan-free).
#pragma once

#include <array>
#include <cstdint>
#include <span>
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
  uint32_t expired_particle_count = 0u;
  std::vector<std::string> unresolved_effects;
};

// Reconciles live guest particle emitters + particles into alpha and additive
// ParticleSprite lists under SHIFT_FRAME_FLAG_AUTH_PARTICLES, populating
// `out_used_textures` with 1-based texture slot names matching retail effects.zip.
void reconcile_guest_particles(const world::ParticleLibrary& lib, const ShiftFrameDesc& frame,
                               const std::array<float, 3>& eye_game, std::vector<world::ParticleSprite>& out_alpha,
                               std::vector<world::ParticleSprite>& out_additive,
                               std::vector<std::string>& out_used_textures, ParticleReconcileDiag* out_diag = nullptr);

// Emits guest-authoritative backfire bursts (cs.backfire_pulse != 0) into `sys`
// even when SHIFT_FRAME_FLAG_AUTH_PARTICLES is active.
void emit_guest_backfire_pulses(const ShiftFrameDesc& frame, std::span<const std::array<float, 3>> player_exhaust_tips,
                                world::ParticleSystem& sys);

// Appends sprites from `src` (whose texture slots index `src_textures`) into `dst`,
// interning texture names into `dst_textures` so slot indices stay consistent.
void append_aux_particle_sprites(const std::vector<world::ParticleSprite>& src,
                                 const std::vector<std::string>& src_textures, std::vector<world::ParticleSprite>& dst,
                                 std::vector<std::string>& dst_textures);

// Reconciles guest particles and merges any active auxiliary backfire sprites from `sys`.
void reconcile_guest_and_aux_particles(const world::ParticleLibrary& lib, const ShiftFrameDesc& frame,
                                       const std::array<float, 3>& eye_game, world::ParticleSystem& sys,
                                       std::vector<world::ParticleSprite>& out_alpha,
                                       std::vector<world::ParticleSprite>& out_additive,
                                       std::vector<std::string>& out_used_textures,
                                       ParticleReconcileDiag* out_diag = nullptr);

}  // namespace shift::forzatech_render
