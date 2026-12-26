// FM4 guest-authoritative lighting, exponential-2 fog, discrete Multi-TOD selection,
// per-ribbon L1 SH irradiance, and Homespace HDRI LogLuv sky decoding.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "shift/forzatech_render_hud_types.h"
#include "shift/vfs/vfs.h"
#include "world/sky_lighting.h"
#include "world/tod.h"
#include "world/world_backend.h"

namespace shift::forzatech_render {

// Discrete FM4 Multi-TOD resolved TrackSettings XML + staticCarCubemap XPR paths and parsed lighting.
struct Fm4DiscreteTodSelection {
  uint32_t tod_index = 0u;
  std::string track_settings_vpath;
  std::string cubemap_vpath;
  world::CircuitTrackLighting lighting{};
};

// Validates and applies a live FM4 guest AUTH_LIGHTING constant bank onto TodState.
// Enforces verified FM4 exponential-2 fog (`1 - exp2(-c241.w * max(dist - c241.x, 0))`),
// never silently falling back to FM3 linear fog, and copies c212/c214/c221..224/c240/c242/c247..251 + L1 SH.
bool apply_fm4_guest_auth_lighting(const ShiftAuthLightingState& src, const world::SkyLightingSample& sky,
                                   const world::CircuitTrackLighting* track_lighting, world::TodState& tod);

// Evaluates verified FM4 track exponential-2 fog and sqrt(abs(finalLinear)) HDR RT encoding.
struct Fm4TrackFogOutput {
  float fog_factor = 0.0f;
  std::array<float, 3> final_linear{0.0f, 0.0f, 0.0f};
  std::array<float, 3> hdr_sqrt{0.0f, 0.0f, 0.0f};
};
Fm4TrackFogOutput eval_fm4_track_exp2_fog(const world::TodState& tod, float dist_m,
                                          const std::array<float, 3>& lit_linear);

// Decodes retail FM4 Homespace HDRI LogLuv sky (`HS_SKY_DIFF_HDRI_1` PS[1]/[2]) into linear RGB.
std::array<float, 3> decode_fm4_homespace_logluv_sky(const std::array<float, 4>& logluv_rgba, float sky_scale_x);

// Encodes linear RGB into LogLuv HDR when PS boolean b0 (`bDoDynamicCubeLogLuv`) is active,
// or passes through clamped linear RGB when b0 is false.
std::array<float, 4> encode_fm4_dynamic_cube_b0(const std::array<float, 3>& linear_rgb, bool b0_dynamic_cube_logluv);

// Resolves FM4 discrete Multi-TOD `TrackSettings%d.xml` and `staticCarCubemap%d.xpr` from VFS
// without runtime interpolation across TOD presets.
bool resolve_fm4_discrete_tod_assets(const shift::vfs::VirtualFileSystem& vfs, std::string_view world_name,
                                     std::string_view ribbon_name, uint32_t tod_index, Fm4DiscreteTodSelection& out);

}  // namespace shift::forzatech_render
