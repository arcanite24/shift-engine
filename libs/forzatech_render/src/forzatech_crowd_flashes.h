// Retail crowd camera-flash billboard spawner (GR_CameraFlash_DIFF.xds).
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "world/vfx.h"
#include "world/world_anim.h"
#include "world/world_crowd_builder.h"

namespace shift::forzatech_render {

class ForzaTechCrowdFlashes {
 public:
  void reset();
  void update_and_emit(const std::vector<world::CrowdCluster>& crowds, const std::array<double, 3>& eye_d,
                       float tod_hour, float dt, world::ParticleSystem& particle_sys,
                       std::vector<world::ParticleSprite>& out_add_sprites);
  void update_and_emit_guest(std::span<const world::GuestCrowdSpectator> guests, const std::array<double, 3>& eye_d,
                             const world::SpectatorFrustum* frustum, float tod_hour, float dt,
                             world::ParticleSystem& particle_sys, std::vector<world::ParticleSprite>& out_add_sprites);
  size_t active_count() const { return active_.size(); }

 private:
  struct ActiveFlash {
    std::array<float, 3> pos{};
    float age_sec = 0.0f;
    float spin_rad = 0.0f;
  };

  uint32_t next_rng();
  void advance_and_spawn(float dt);
  void emit_active_sprites(float tod_hour, std::vector<world::ParticleSprite>& out_add_sprites) const;

  std::vector<std::array<float, 3>> candidates_;
  std::vector<ActiveFlash> active_;
  float spawn_timer_ = 1.0f;
  uint32_t rng_state_ = 0x51F15E2Du;
  uint16_t tex_slot_ = 0u;
  bool tex_resolved_ = false;
};

}  // namespace shift::forzatech_render
