// FH2 Xbox One (Durango ForzaTech) 49-knot (0.5h grid) TimeOfDay.fxb Atmosphere, SkyFog
// and VegetationTranslucency curve evaluator.
#pragma once

namespace carview::detail {

struct Xb1TodAtmoSample {
  float sun_intensity = 30.0f;
  float rayleigh_scatter = 0.18f;
  float rayleigh_rgb[3] = {1.25f, 2.61f, 5.00f};
  float rayleigh_extinction = 1.30f;
  float mie_scatter = 0.01f;
  float mie_phase = 0.99f;
  float mie_extinction = 0.0f;
  float cubemap_global_scale = 1.1f;
  float sky_fog_density = 9.83f;
  float sky_fog_near_dist = 9.23f;
  float veg_translucency = 0.20f;
  float cloud_storm_darken = 1.0f;
};

// Evaluates verified Spire 1.0.0.6 TimeOfDay.fxb Atmosphere, SkyFog & VegetationTranslucency
// curves across [0..24h] and weather state (storm_weight in [0..1], overcast_weight in [0..1]).
Xb1TodAtmoSample eval_xb1_tod_atmosphere(float tod_hours, float storm_weight, float overcast_weight);

}  // namespace carview::detail
