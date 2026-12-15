// Shared std140 UBO packing for world::MaterialProfile and world::CircuitTrackLighting
// into ShowroomFrame (set = 0, binding = 0 uniform Frame).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

#include "world/material_profile.h"
#include "world/world_backend.h"

namespace carview {

// Exact 160-byte std140 tail layout appended to ShowroomFrame (offset 1264..1423)
// and declared identically in world_frag.glsl and showroom_frag.glsl.
struct MaterialLightingUboParams {
  float mat_foliage_water[4] = {1.0f, 1.0f, 1.0f, 1.0f};           // rgb foliage SSS scale, w water foam scale
  float mat_water_deep[4] = {0.00121f, 0.00121f, 0.00182f, 0.0f};  // rgb linear deep water, w active (>0.5)
  float mat_water_shallow[4] = {0.04971f, 0.05448f, 0.06480f,
                                1.0f};                          // rgb linear shallow water, w night emissive scale
  float mat_car_scales[4] = {1.0f, 1.0f, 1.0f, 1.0f};           // x clearcoat, y flake, z glass tint, w glass spec
  float track_road_rotor[4] = {0.60f, 24.0f, 1.0f, 1.0f};       // x road spec fb, y gloss fb, z spec mult, w rotor
  float track_shadow_color[4] = {0.35f, 0.35f, 0.35f, 0.0f};    // rgb TrackSettings ShadowColor, w active (>0.5)
  float track_light_color[4] = {1.0f, 1.0f, 1.0f, 0.0f};        // rgb TrackSettings LightColor, w active (>0.5)
  float track_dark_color[4] = {0.18f, 0.20f, 0.24f, 0.0f};      // rgb TrackSettings DarkColor, w blend [0..1]
  float track_crowd_dark[4] = {0.501f, 0.521f, 0.541f, 60.0f};  // rgb Crowds dark tint, w sprite_dist (m)
  float track_crowd_light[4] = {1.5f, 1.5f, 1.5f, 0.0f};        // rgb Crowds light tint, w active (>0.5)
};
static_assert(sizeof(MaterialLightingUboParams) == 160);

inline float clamp_finite_ubo(float v, float lo, float hi, float fallback) {
  return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}

inline MaterialLightingUboParams pack_material_lighting_ubo(const world::MaterialProfile& mat,
                                                            const world::CircuitTrackLighting* lighting,
                                                            bool dynamic_tod_active) {
  MaterialLightingUboParams out{};

  // Reference defaults matching world::MaterialProfile{} so default inputs produce exact
  // legacy-identical shader constants (zero visual regression on existing FH1 scenes).
  constexpr float kRefFoliageSss[3] = {0.36f, 0.48f, 0.16f};
  constexpr float kRefWaterDeep[3] = {0.03f, 0.13f, 0.22f};
  constexpr float kRefWaterShallow[3] = {0.11f, 0.32f, 0.38f};
  constexpr float kBaseWaterDeepLin[3] = {0.00121f, 0.00121f, 0.00182f};
  constexpr float kBaseWaterShallowLin[3] = {0.04971f, 0.05448f, 0.06480f};
  constexpr float kRefWaterFoam = 0.65f;
  constexpr float kRefNightEmissive = 1.35f;
  constexpr float kRefClearcoat = 0.65f;
  constexpr float kRefFlake = 0.25f;
  constexpr float kRefGlassTint = 0.35f;
  constexpr float kRefGlassSpec = 0.90f;

  for (int k = 0; k < 3; ++k) {
    out.mat_foliage_water[k] = clamp_finite_ubo(mat.foliage_sss_tint[size_t(k)] / kRefFoliageSss[k], 0.25f, 2.5f, 1.0f);
    out.mat_water_deep[k] = clamp_finite_ubo(kBaseWaterDeepLin[k] * (mat.water_deep_rgb[size_t(k)] / kRefWaterDeep[k]),
                                             0.0f, 0.25f, kBaseWaterDeepLin[k]);
    out.mat_water_shallow[k] =
        clamp_finite_ubo(kBaseWaterShallowLin[k] * (mat.water_shallow_rgb[size_t(k)] / kRefWaterShallow[k]), 0.0f,
                         0.50f, kBaseWaterShallowLin[k]);
  }
  out.mat_foliage_water[3] = clamp_finite_ubo(mat.water_foam_strength / kRefWaterFoam, 0.0f, 2.5f, 1.0f);
  out.mat_water_deep[3] = 1.0f;
  out.mat_water_shallow[3] = clamp_finite_ubo(mat.night_emissive_boost / kRefNightEmissive, 0.25f, 2.5f, 1.0f);

  out.mat_car_scales[0] = clamp_finite_ubo(mat.paint_clearcoat_strength / kRefClearcoat, 0.40f, 1.80f, 1.0f);
  out.mat_car_scales[1] = clamp_finite_ubo(mat.paint_metallic_flake / kRefFlake, 0.0f, 2.50f, 1.0f);
  out.mat_car_scales[2] = clamp_finite_ubo(mat.glass_tint_scale / kRefGlassTint, 0.50f, 1.60f, 1.0f);
  out.mat_car_scales[3] = clamp_finite_ubo(mat.glass_specular_boost / kRefGlassSpec, 0.50f, 1.60f, 1.0f);

  const bool has_track = (lighting != nullptr && lighting->parsed);
  out.track_road_rotor[0] = has_track ? clamp_finite_ubo(lighting->road_specular, 0.05f, 4.0f, 0.60f) : 0.60f;
  out.track_road_rotor[1] = has_track ? clamp_finite_ubo(lighting->road_glossiness, 4.0f, 256.0f, 24.0f)
                                      : clamp_finite_ubo(mat.road_glossiness, 4.0f, 256.0f, 24.0f);
  out.track_road_rotor[2] = clamp_finite_ubo(mat.road_spec_scale, 0.10f, 3.0f, 1.0f);
  out.track_road_rotor[3] = clamp_finite_ubo(mat.brake_rotor_glow_scale, 0.0f, 2.50f, 1.0f);

  if (has_track && !dynamic_tod_active) {
    for (int k = 0; k < 3; ++k) {
      out.track_shadow_color[k] = clamp_finite_ubo(lighting->shadow_color_rgb[size_t(k)], 0.0f, 1.0f, 0.35f);
      out.track_light_color[k] = clamp_finite_ubo(lighting->light_color_rgb[size_t(k)], 0.25f, 2.0f, 1.0f);
      out.track_dark_color[k] = clamp_finite_ubo(lighting->dark_color_rgb[size_t(k)], 0.0f, 1.0f, 0.20f);
      out.track_crowd_dark[k] = clamp_finite_ubo(lighting->crowd_dark_rgb[size_t(k)], 0.10f, 2.0f, 0.52f);
      out.track_crowd_light[k] = clamp_finite_ubo(lighting->crowd_light_rgb[size_t(k)], 0.25f, 3.0f, 1.50f);
    }
    out.track_shadow_color[3] = 1.0f;
    out.track_light_color[3] = 1.0f;
    out.track_dark_color[3] = 0.50f;
    out.track_crowd_dark[3] = clamp_finite_ubo(lighting->crowd_sprite_dist, 15.0f, 250.0f, 60.0f);
    out.track_crowd_light[3] = 1.0f;
  }
  return out;
}

template <typename FrameT>
inline void apply_material_lighting_to_frame(FrameT& frame, const MaterialLightingUboParams& p) {
  std::memcpy(frame.mat_foliage_water, p.mat_foliage_water, sizeof(p.mat_foliage_water));
  std::memcpy(frame.mat_water_deep, p.mat_water_deep, sizeof(p.mat_water_deep));
  std::memcpy(frame.mat_water_shallow, p.mat_water_shallow, sizeof(p.mat_water_shallow));
  std::memcpy(frame.mat_car_scales, p.mat_car_scales, sizeof(p.mat_car_scales));
  std::memcpy(frame.track_road_rotor, p.track_road_rotor, sizeof(p.track_road_rotor));
  std::memcpy(frame.track_shadow_color, p.track_shadow_color, sizeof(p.track_shadow_color));
  std::memcpy(frame.track_light_color, p.track_light_color, sizeof(p.track_light_color));
  std::memcpy(frame.track_dark_color, p.track_dark_color, sizeof(p.track_dark_color));
  std::memcpy(frame.track_crowd_dark, p.track_crowd_dark, sizeof(p.track_crowd_dark));
  std::memcpy(frame.track_crowd_light, p.track_crowd_light, sizeof(p.track_crowd_light));
}

}  // namespace carview
