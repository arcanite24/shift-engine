// Packs FH2 XB1 Next-Gen feature flags and runtime weather/IBL state into ShowroomFrame UBO.
// Guarantees strictly zeroed Next-Gen UBO fields when NextGenGraphicsSettings::any_active() is false.
#pragma once

#include "render/nextgen_settings.h"
#include "render/showroom_frame_ubo.h"

namespace drive {
struct LampShaderVectors;
}  // namespace drive

namespace carview {

struct NextGenWeatherRuntime {
  float dampness = 0.0f;
  float wetness = 0.0f;
  float puddles = 0.0f;
  float rain_intensity = 0.0f;
  float raindrop_thresh = 1.0f;
  float car_beading = 0.0f;
  float cloud_shadow_intensity = 0.0f;
  float wind_intensity = 0.4f;
  float rt_reflection = 0.0f;
  float dry_wet_blend = 0.0f;
  float rainbow_intensity = 0.0f;
  float rain_emission_rate = 0.0f;
  float wet_kickup_intensity = 0.0f;
  float mist_opacity = 0.0f;
  float windscreen_intensity = 0.0f;
  float windscreen_refl = 0.989f;
  float track_diffuse_scale = 1.0f;
  float track_gloss_scale = 1.0f;
};

void apply_weather_shelter(NextGenWeatherRuntime& w, bool indoor_showroom, float tunnel_blend);
void pack_nextgen_frame_uniforms(ShowroomFrame& f, const modern::NextGenGraphicsSettings& ng,
                                 const NextGenWeatherRuntime* weather = nullptr,
                                 const double* world_origin_xz = nullptr, const float* world_transform = nullptr);
void sync_nextgen_frame_uniforms(const void* owner_key, ShowroomFrame& f, const modern::NextGenGraphicsSettings& ng,
                                 bool indoor_showroom = false, float tunnel_blend = 0.0f,
                                 const double* world_origin_xz = nullptr, const float* world_transform = nullptr,
                                 const drive::LampShaderVectors* lamps = nullptr, float solar_elev_override = -2.0f);

}  // namespace carview
