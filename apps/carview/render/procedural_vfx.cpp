#include "render/procedural_vfx.h"

#include <utility>

namespace carview {
namespace {

void add_if_missing(world::ParticleLibrary& lib, world::ParticleEffectDef&& d) {
  if (!lib.find_effect(d.name)) {
    lib.add_effect(std::move(d));
  }
}

world::ParticleEffectDef make_smoke_def() {
  world::ParticleEffectDef d{};
  d.name = "smoke";
  d.budget = 160;
  d.off_axis_var_deg = 22.0f;
  d.off_plane_var_deg = 22.0f;
  d.quantity = 28.0f;
  d.velocity = 1.6f;
  d.velocity_var = 0.45f;
  d.life = 1.35f;
  d.life_var = 0.30f;
  d.shader_kind = world::ParticleShaderKind::kSoft;
  d.size_x = 0.34f;
  d.size_y = 0.34f;
  d.size_var_x = 0.25f;
  d.size_var_y = 0.25f;
  d.grow_for_x = 0.85f;
  d.grow_for_y = 0.85f;
  d.max_size_x = 1.65f;
  d.max_size_y = 1.65f;
  d.spin_time = 2.6f;
  d.spin_time_var = 0.40f;
  d.spin_phase_var = 3.14159f;
  d.spin_alternate = true;
  d.motion_influence = 30.0f;
  d.motion_multiplier = 0.25f;
  d.gravity_strength = -1.8f;
  d.friction_strength = 0.85f;
  d.additive = false;
  d.rgb_start = {0.88f, 0.88f, 0.90f, 0.48f};
  d.rgb_mid = {0.82f, 0.83f, 0.86f, 0.34f};
  d.rgb_end = {0.72f, 0.74f, 0.78f, 0.0f};
  d.fade_in_to = 0.12f;
  d.fade_out_from = 0.48f;
  d.near_fade = 2.0f;
  return d;
}

world::ParticleEffectDef make_dust_def() {
  world::ParticleEffectDef d{};
  d.name = "dust1";
  d.budget = 140;
  d.off_axis_var_deg = 35.0f;
  d.off_plane_var_deg = 35.0f;
  d.quantity = 24.0f;
  d.velocity = 2.4f;
  d.velocity_var = 0.50f;
  d.life = 1.15f;
  d.life_var = 0.30f;
  d.shader_kind = world::ParticleShaderKind::kSoft;
  d.size_x = 0.38f;
  d.size_y = 0.38f;
  d.size_var_x = 0.30f;
  d.size_var_y = 0.30f;
  d.grow_for_x = 0.80f;
  d.grow_for_y = 0.80f;
  d.max_size_x = 1.75f;
  d.max_size_y = 1.75f;
  d.spin_time = 2.2f;
  d.spin_time_var = 0.40f;
  d.spin_phase_var = 3.14159f;
  d.spin_alternate = true;
  d.motion_influence = 35.0f;
  d.motion_multiplier = 0.30f;
  d.gravity_strength = 18.0f;
  d.friction_strength = 0.90f;
  d.additive = false;
  d.rgb_start = {0.84f, 0.74f, 0.56f, 0.58f};
  d.rgb_mid = {0.76f, 0.66f, 0.50f, 0.40f};
  d.rgb_end = {0.62f, 0.54f, 0.42f, 0.0f};
  d.fade_in_to = 0.10f;
  d.fade_out_from = 0.50f;
  d.near_fade = 2.0f;
  return d;
}

world::ParticleEffectDef make_sparks_def(const char* name, int budget, float var_deg, float qty, float vel, float life,
                                         float sx, float sy, float grav, std::array<float, 4> c0,
                                         std::array<float, 4> c1, std::array<float, 4> c2) {
  world::ParticleEffectDef d{};
  d.name = name;
  d.budget = budget;
  d.off_axis_var_deg = var_deg;
  d.off_plane_var_deg = var_deg;
  d.quantity = qty;
  d.velocity = vel;
  d.velocity_var = 0.45f;
  d.life = life;
  d.life_var = 0.35f;
  d.shader_kind = world::ParticleShaderKind::kDefault;
  d.size_x = sx;
  d.size_y = sy;
  d.size_var_x = 0.30f;
  d.size_var_y = 0.35f;
  d.max_size_x = sx + 0.01f;
  d.max_size_y = sy + 0.04f;
  d.motion_influence = 48.0f;
  d.motion_multiplier = 0.42f;
  d.gravity_strength = grav;
  d.friction_strength = 0.19f;
  d.velocity_quad = true;
  d.additive = true;
  d.rgb_start = c0;
  d.rgb_mid = c1;
  d.rgb_end = c2;
  d.fade_in_to = 0.04f;
  d.fade_out_from = 0.44f;
  return d;
}

world::ParticleEffectDef make_collision_smoke_def() {
  world::ParticleEffectDef d{};
  d.name = "smokecollision";
  d.budget = 100;
  d.off_axis_var_deg = 38.0f;
  d.off_plane_var_deg = 38.0f;
  d.quantity = 18.0f;
  d.velocity = 2.6f;
  d.velocity_var = 0.45f;
  d.life = 1.05f;
  d.life_var = 0.28f;
  d.shader_kind = world::ParticleShaderKind::kSoft;
  d.size_x = 0.42f;
  d.size_y = 0.42f;
  d.size_var_x = 0.30f;
  d.size_var_y = 0.30f;
  d.grow_for_x = 0.75f;
  d.grow_for_y = 0.75f;
  d.max_size_x = 1.80f;
  d.max_size_y = 1.80f;
  d.spin_time = 2.4f;
  d.spin_time_var = 0.40f;
  d.spin_phase_var = 3.14159f;
  d.spin_alternate = true;
  d.motion_influence = 35.0f;
  d.motion_multiplier = 0.30f;
  d.gravity_strength = -1.2f;
  d.friction_strength = 0.95f;
  d.additive = false;
  d.rgb_start = {0.42f, 0.42f, 0.44f, 0.56f};
  d.rgb_mid = {0.36f, 0.36f, 0.38f, 0.36f};
  d.rgb_end = {0.28f, 0.28f, 0.30f, 0.0f};
  d.fade_in_to = 0.08f;
  d.fade_out_from = 0.45f;
  d.near_fade = 2.0f;
  return d;
}

world::ParticleEffectDef make_backfire_def() {
  world::ParticleEffectDef d{};
  d.name = "backfire";
  d.budget = 64;
  d.off_axis_var_deg = 12.0f;
  d.off_plane_var_deg = 12.0f;
  d.quantity = 16.0f;
  d.velocity = 5.0f;
  d.velocity_var = 0.30f;
  d.life = 0.14f;
  d.life_var = 0.25f;
  d.shader_kind = world::ParticleShaderKind::kSoft;
  d.size_x = 0.14f;
  d.size_y = 0.32f;
  d.size_var_x = 0.20f;
  d.size_var_y = 0.25f;
  d.grow_for_x = 0.35f;
  d.grow_for_y = 0.35f;
  d.max_size_x = 0.22f;
  d.max_size_y = 0.44f;
  d.motion_influence = 85.0f;
  d.motion_multiplier = 0.85f;
  d.gravity_strength = 0.0f;
  d.friction_strength = 0.40f;
  d.velocity_quad = true;
  d.additive = true;
  d.rgb_start = {0.65f, 0.84f, 1.0f, 0.95f};
  d.rgb_mid = {1.0f, 0.56f, 0.12f, 0.85f};
  d.rgb_end = {0.85f, 0.18f, 0.02f, 0.0f};
  d.fade_in_to = 0.10f;
  d.fade_out_from = 0.40f;
  return d;
}

world::ParticleEffectDef make_offroad_dust_def() {
  world::ParticleEffectDef d{};
  d.name = "offroad_dust";
  d.budget = 220;
  d.off_axis_var_deg = 26.0f;
  d.off_plane_var_deg = 28.0f;
  d.quantity = 34.0f;
  d.velocity = 3.2f;
  d.velocity_var = 0.45f;
  d.life = 1.45f;
  d.life_var = 0.32f;
  d.shader_kind = world::ParticleShaderKind::kSoft;
  d.size_x = 0.44f;
  d.size_y = 0.44f;
  d.size_var_x = 0.30f;
  d.size_var_y = 0.30f;
  d.grow_for_x = 0.90f;
  d.grow_for_y = 0.90f;
  d.max_size_x = 2.35f;
  d.max_size_y = 2.35f;
  d.spin_time = 2.4f;
  d.spin_time_var = 0.45f;
  d.spin_phase_var = 3.14159f;
  d.spin_alternate = true;
  d.motion_influence = 38.0f;
  d.motion_multiplier = 0.32f;
  d.gravity_strength = 6.5f;
  d.friction_strength = 0.92f;
  d.additive = false;
  d.rgb_start = {0.88f, 0.72f, 0.48f, 0.64f};
  d.rgb_mid = {0.80f, 0.63f, 0.42f, 0.44f};
  d.rgb_end = {0.68f, 0.54f, 0.36f, 0.0f};
  d.fade_in_to = 0.10f;
  d.fade_out_from = 0.46f;
  d.near_fade = 1.8f;
  return d;
}

}  // namespace

void populate_procedural_vfx_library(world::ParticleLibrary& lib) {
  add_if_missing(lib, make_smoke_def());
  add_if_missing(lib, make_dust_def());
  add_if_missing(
      lib, make_sparks_def("sparks1", 140, 42.0f, 30.0f, 7.2f, 0.42f, 0.045f, 0.24f, 260.0f, {1.0f, 0.94f, 0.68f, 1.0f},
                           {1.0f, 0.62f, 0.16f, 0.85f}, {0.90f, 0.22f, 0.04f, 0.0f}));
  add_if_missing(lib,
                 make_sparks_def("sparkscollision", 160, 55.0f, 36.0f, 8.8f, 0.50f, 0.055f, 0.30f, 285.0f,
                                 {1.0f, 0.98f, 0.82f, 1.0f}, {1.0f, 0.68f, 0.22f, 0.90f}, {0.92f, 0.25f, 0.05f, 0.0f}));
  add_if_missing(lib, make_collision_smoke_def());
  add_if_missing(lib, make_backfire_def());
  add_if_missing(lib, make_offroad_dust_def());
}

}  // namespace carview
