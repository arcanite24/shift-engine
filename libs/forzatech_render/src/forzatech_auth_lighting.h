// Guest-authoritative lighting, atmospheric fog, and emissive-threshold ingestion.
#pragma once

#include <string>
#include <string_view>

#include "shift/forzatech_render_hud_types.h"
#include "world/sky_lighting.h"
#include "world/tod.h"
#include "world/world_backend.h"

namespace shift::forzatech_render {

// Validates and applies a live guest lighting/fog constant block onto TodState.
// Returns true and sets tod.auth_lighting_active = true when all fields are valid and finite.
bool apply_guest_auth_lighting(const ShiftAuthLightingState& src, world::TodState& tod);

// Seeds a circuit-track TodState from static sky + TrackSettings lighting, then applies
// live guest AUTH_LIGHTING constants (used on !has_tod titles such as FM3 circuits/studios).
bool apply_circuit_guest_auth_lighting(const ShiftAuthLightingState& src, const world::SkyLightingSample& sky,
                                       const world::CircuitTrackLighting* track_lighting, world::TodState& tod);

// FM4 Multi-TOD circuit AUTH_LIGHTING: preserves verified FM4 exponential-2 fog
// (`1 - exp2(-c241.w * max(dist - c241.x, 0))`) plus V2Lightmap, RoadSpecular1/2, SkyScale, and L1 SH.
bool apply_fm4_guest_auth_lighting(const ShiftAuthLightingState& src, const world::SkyLightingSample& sky,
                                   const world::CircuitTrackLighting* track_lighting, world::TodState& tod);

// Evaluates retail world atmospheric fog (transmittance + fog color) matching WORLD_FOG_VS.
struct RetailWorldFogResult {
  float transmittance = 1.0f;
  float fog_rgb[3] = {0.0f, 0.0f, 0.0f};
  float scatter_dist_factor = 0.0f;
};
RetailWorldFogResult eval_retail_world_fog(const world::TodState& tod, float dist_m, float world_y_m,
                                           float view_dot_sun);

// Structural shader contract auditor for world_frag.glsl and showroom_frag.glsl.
struct LightingShaderAudit {
  bool ok = true;
  std::string defect;
};
LightingShaderAudit audit_world_lighting_shader_source(std::string_view world_frag_src,
                                                       std::string_view showroom_frag_src);

}  // namespace shift::forzatech_render
