// Packs FH2 XB1 Next-Gen feature flags and runtime weather/IBL state into ShowroomFrame UBO.
#include "render/nextgen_frame_sync.h"
#include "render/weather_state.h"

#include <algorithm>

namespace carview {

void apply_weather_shelter(NextGenWeatherRuntime& w, bool indoor_showroom, float tunnel_blend) {
  if (indoor_showroom) {
    // Indoor venues (Dak's Garage, Autoshow, Paintshop, Workshop): strictly 100% dry & rain-free.
    w.dampness = 0.0f;
    w.wetness = 0.0f;
    w.puddles = 0.0f;
    w.rain_intensity = 0.0f;
    w.raindrop_thresh = 1.0f;
    w.car_beading = 0.0f;
    w.cloud_shadow_intensity = 0.0f;
    w.wind_intensity = 0.4f;
    w.rt_reflection = 0.0f;
    w.dry_wet_blend = 0.0f;
    w.rainbow_intensity = 0.0f;
    return;
  }
  const float t = std::clamp(tunnel_blend, 0.0f, 1.0f);
  if (t <= 0.001f) return;
  const float open_sky = 1.0f - t;
  // Overhead tunnel roof cuts falling rain, windscreen rain accumulation, puddle ripples, and cloud shadows
  // while preserving smooth damp tire track-in near tunnel portals.
  w.rain_intensity *= std::clamp(1.0f - t * 1.4f, 0.0f, 1.0f);
  w.raindrop_thresh = 1.0f - w.rain_intensity;
  w.cloud_shadow_intensity *= open_sky;
  w.rainbow_intensity *= open_sky;
  w.puddles *= open_sky * open_sky;
  w.wetness *= (0.20f + 0.80f * open_sky);
  w.dampness *= (0.35f + 0.65f * open_sky);
  w.car_beading *= (0.35f + 0.65f * open_sky);
  w.rt_reflection *= (0.25f + 0.75f * open_sky);
  w.dry_wet_blend *= (0.25f + 0.75f * open_sky);
}

void pack_nextgen_frame_uniforms(ShowroomFrame& f, const modern::NextGenGraphicsSettings& ng,
                                 const NextGenWeatherRuntime* weather) {
  const uint32_t mask = ng.feature_mask();
  if (mask == 0u) {
    for (int k = 0; k < 4; ++k) {
      f.nextgen_flags[k] = 0.0f;
      f.nextgen_weather[k] = 0.0f;
      f.nextgen_ibl_params[k] = 0.0f;
    }
    f.nextgen_weather2[0] = 1.0f;
    f.nextgen_weather2[1] = 0.0f;
    f.nextgen_weather2[2] = 0.0f;
    f.nextgen_weather2[3] = 0.4f;
    return;
  }

  f.nextgen_flags[0] = float(mask);
  f.nextgen_flags[1] = float(uint8_t(ng.pbr_ibl));
  f.nextgen_flags[2] = float(uint8_t(ng.foliage));
  f.nextgen_flags[3] = float(uint8_t(ng.water));

  NextGenWeatherRuntime w{};
  if (weather) {
    w = *weather;
  } else if (ng.weather != modern::WeatherQuality::kOff) {
    // Baseline static evaluation when WeatherState hasn't stepped yet (e.g. manual wetness_override).
    float wet = (ng.wetness_override >= 0.0f)                             ? std::clamp(ng.wetness_override, 0.0f, 1.0f)
                : (ng.weather_preset == modern::WeatherPreset::kStorm)    ? 1.0f
                : (ng.weather_preset == modern::WeatherPreset::kRain)     ? 0.75f
                : (ng.weather_preset == modern::WeatherPreset::kOvercast) ? 0.20f
                                                                          : 0.0f;
    w.dampness = std::clamp(wet * 1.35f, 0.0f, 1.0f);
    w.wetness = wet;
    w.puddles =
        (ng.weather >= modern::WeatherQuality::kDynamicPuddles) ? std::clamp((wet - 0.15f) / 0.85f, 0.0f, 1.0f) : 0.0f;
    w.rain_intensity = (ng.weather >= modern::WeatherQuality::kFull && wet > 0.4f)
                           ? std::clamp((wet - 0.3f) / 0.7f, 0.0f, 1.0f)
                           : 0.0f;
    w.raindrop_thresh = 1.0f - w.rain_intensity;
    w.car_beading = (ng.weather >= modern::WeatherQuality::kFull) ? wet : 0.0f;
    w.rt_reflection = std::clamp(wet * 1.1f, 0.0f, 1.0f);
    w.dry_wet_blend = wet;
    w.wind_intensity = 0.4f + 0.6f * w.rain_intensity;
  }
  if (ng.cloud_shadows != modern::CloudShadowsQuality::kOff && w.cloud_shadow_intensity <= 0.0f) {
    w.cloud_shadow_intensity = (ng.cloud_shadows == modern::CloudShadowsQuality::kDualLayer) ? 0.42f : 0.30f;
  }

  f.nextgen_weather[0] = std::clamp(w.dampness, 0.0f, 1.0f);
  f.nextgen_weather[1] = std::clamp(w.wetness, 0.0f, 1.0f);
  f.nextgen_weather[2] = std::clamp(w.puddles, 0.0f, 1.0f);
  f.nextgen_weather[3] = std::clamp(w.rain_intensity, 0.0f, 1.0f);

  f.nextgen_weather2[0] = std::clamp(w.raindrop_thresh, 0.0f, 1.0f);
  f.nextgen_weather2[1] = std::clamp(w.car_beading, 0.0f, 1.0f);
  f.nextgen_weather2[2] =
      (ng.cloud_shadows != modern::CloudShadowsQuality::kOff) ? std::clamp(w.cloud_shadow_intensity, 0.0f, 1.0f) : 0.0f;
  f.nextgen_weather2[3] = std::clamp(w.wind_intensity, 0.1f, 2.0f);

  // Verified FH2 XB1 defaults: MaxCubemapInShadow = 0.22 (luma clamp in shadow),
  // Misc.VegetationTranslucency = 0.20 (TimeOfDay.fxb).
  f.nextgen_ibl_params[0] = (ng.pbr_ibl >= modern::PbrIblQuality::kShadowClampFresnel) ? 0.22f : 0.0f;
  f.nextgen_ibl_params[1] = (ng.foliage >= modern::FoliageQuality::kBacklitSss) ? 0.20f : 0.0f;
  f.nextgen_ibl_params[2] = std::clamp(w.rt_reflection, 0.0f, 1.0f);
  f.nextgen_ibl_params[3] = std::clamp(w.dry_wet_blend, 0.0f, 1.0f);
}

void sync_nextgen_frame_uniforms(const void* owner_key, ShowroomFrame& f, const modern::NextGenGraphicsSettings& ng,
                                 bool indoor_showroom, float tunnel_blend) {
  if (!ng.any_active()) {
    pack_nextgen_frame_uniforms(f, ng, nullptr);
    return;
  }
  const NextGenWeatherRuntime w =
      modern::step_nextgen_weather_for(owner_key, f.env_basis_x[3], ng, f.key_light[1], indoor_showroom, tunnel_blend);
  pack_nextgen_frame_uniforms(f, ng, &w);
}

}  // namespace carview
