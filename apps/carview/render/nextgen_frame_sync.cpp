// Packs FH2 XB1 Next-Gen feature flags and runtime weather/IBL state into ShowroomFrame UBO.
#include "render/nextgen_frame_sync.h"
#include "drive/lamps.h"
#include "render/weather_state.h"
#include "render/xb1_tod_curves.h"

#include <algorithm>
#include <cmath>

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
    w.rain_emission_rate = 0.0f;
    w.wet_kickup_intensity = 0.0f;
    w.mist_opacity = 0.0f;
    w.windscreen_intensity = 0.0f;
    w.windscreen_refl = 0.989f;
    w.track_diffuse_scale = 1.0f;
    w.track_gloss_scale = 1.0f;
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
  w.rain_emission_rate *= std::clamp(1.0f - t * 1.4f, 0.0f, 1.0f);
  w.wet_kickup_intensity *= (0.20f + 0.80f * open_sky);
  w.mist_opacity *= open_sky;
  w.windscreen_intensity *= std::clamp(1.0f - t * 1.4f, 0.0f, 1.0f);
}

void pack_nextgen_frame_uniforms(ShowroomFrame& f, const modern::NextGenGraphicsSettings& ng,
                                 const NextGenWeatherRuntime* weather, const double* world_origin_xz,
                                 const float* world_transform) {
  const uint32_t mask = ng.feature_mask();
  if (mask == 0u) {
    for (int k = 0; k < 4; ++k) {
      f.nextgen_flags[k] = 0.0f;
      f.nextgen_weather[k] = 0.0f;
      f.nextgen_ibl_params[k] = 0.0f;
      f.nextgen_world_xz[k] = 0.0f;
      f.nextgen_radiosity[k] = 0.0f;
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
    w.raindrop_thresh = 1.0f - 0.75f * w.rain_intensity;
    w.car_beading = (ng.weather >= modern::WeatherQuality::kFull) ? wet : 0.0f;
    w.rt_reflection = (wet > 0.001f) ? std::clamp(wet * 2.0f, 0.0f, 1.0f) : 0.0f;
    w.dry_wet_blend = std::clamp((wet - 0.5f) * 2.0f, 0.0f, 1.0f);
    w.wind_intensity = 0.4f + 0.6f * wet;
    w.rain_emission_rate = w.rain_intensity;
    w.wet_kickup_intensity = std::clamp((wet - 0.5f) * 2.0f, 0.0f, 1.0f);
    w.mist_opacity = wet;
    w.windscreen_intensity = 0.30f * wet;
    w.windscreen_refl = std::clamp(0.989f * (1.0f - wet), 0.0f, 1.0f);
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

  // Verified FH2 XB1 defaults: MaxCubemapInShadow = 0.22 (monotonic upper clamp in shadow),
  // Misc.VegetationTranslucency = 0.20 (Clear) / 0.25 (Storm) from TimeOfDay.fxb,
  // RealTimeReflection from WeatherManager.fxb, and dedicated GradientSpecAmount (spec_aa_k_grad).
  const detail::Xb1TodAtmoSample tod_s = detail::eval_xb1_tod_atmosphere(12.0f, w.rain_intensity, 0.0f);
  f.nextgen_ibl_params[0] = (ng.pbr_ibl >= modern::PbrIblQuality::kShadowClampFresnel) ? 0.22f : 0.0f;
  f.nextgen_ibl_params[1] = (ng.foliage >= modern::FoliageQuality::kBacklitSss) ? tod_s.veg_translucency : 0.0f;
  f.nextgen_ibl_params[2] = std::clamp(w.rt_reflection, 0.0f, 1.0f);
  f.nextgen_ibl_params[3] = (ng.pbr_ibl >= modern::PbrIblQuality::kShadowClampFresnel) ? 0.50f : 0.0f;

  // True world-space XZ origin (wrapped modulo TimeOfDay.fxb Clouds.Shadows.Size = 5866.3169 m)
  // so cloud shadows & road puddles remain 100% world-anchored when driving/rotating.
  constexpr double kCloudShadowPeriod = 5866.3169;
  double car_gx = world_origin_xz ? world_origin_xz[0] : 0.0;
  double car_gz = world_origin_xz ? world_origin_xz[1] : 0.0;
  if (world_transform) {
    const double tx = world_transform[12], ty = world_transform[13], tz = world_transform[14];
    car_gx -= double(world_transform[0]) * tx + double(world_transform[1]) * ty + double(world_transform[2]) * tz;
    car_gz -= double(world_transform[8]) * tx + double(world_transform[9]) * ty + double(world_transform[10]) * tz;
  }
  auto wrap_period = [](double v, double p) -> float {
    v = std::fmod(v, p);
    if (v < 0.0) v += p;
    return float(v);
  };
  f.nextgen_world_xz[0] = wrap_period(car_gx, kCloudShadowPeriod);
  f.nextgen_world_xz[1] = wrap_period(car_gz, kCloudShadowPeriod);
  f.nextgen_world_xz[2] = (ng.cloud_shadows >= modern::CloudShadowsQuality::kDualLayer)
                              ? std::clamp(0.35f + 0.50f * std::max(w.wetness, w.rain_intensity), 0.0f, 1.0f)
                              : 0.0f;
  // Verified TimeOfDay.fxb Clouds.Shadows.AtCameraIntensity (0.65) scaled by active cloud shadow intensity.
  f.nextgen_world_xz[3] =
      (ng.cloud_shadows != modern::CloudShadowsQuality::kOff) ? (f.nextgen_weather2[2] * (0.65f / 0.85f)) : 0.0f;
}

void sync_nextgen_frame_uniforms(const void* owner_key, ShowroomFrame& f, const modern::NextGenGraphicsSettings& ng,
                                 bool indoor_showroom, float tunnel_blend, const double* world_origin_xz,
                                 const float* world_transform, const drive::LampShaderVectors* lamps,
                                 float solar_elev_override) {
  if (!ng.any_active()) {
    pack_nextgen_frame_uniforms(f, ng, nullptr, nullptr, nullptr);
    return;
  }
  const float eff_solar_elev = (solar_elev_override > -1.5f) ? solar_elev_override : f.key_light[1];
  const NextGenWeatherRuntime w =
      modern::step_nextgen_weather_for(owner_key, f.env_basis_x[3], ng, eff_solar_elev, indoor_showroom, tunnel_blend);
  pack_nextgen_frame_uniforms(f, ng, &w, world_origin_xz, world_transform);
  if (indoor_showroom) {
    // Indoor venues keep sky_hidden_ active; clear atmosphere bits so static indoor sky/backdrop domes stay intact.
    const uint32_t m = uint32_t(f.nextgen_flags[0] + 0.5f) &
                       ~uint32_t(modern::kNextGenBitAtmosphere | modern::kNextGenBitAtmoNightRainbow);
    f.nextgen_flags[0] = float(m);
  }
  if (lamps && ng.pbr_ibl >= modern::PbrIblQuality::kFull) {
    f.nextgen_radiosity[0] = std::clamp(std::max(lamps->dynamic_lights_2[0], lamps->dynamic_lights_2[1]), 0.0f, 1.0f);
    f.nextgen_radiosity[1] =
        std::clamp(std::max(lamps->dynamic_lights_amount[0], lamps->dynamic_lights_3[2] * 0.45f), 0.0f, 1.0f);
    f.nextgen_radiosity[2] = std::clamp(lamps->dynamic_lights_amount[2], 0.0f, 1.0f);
    f.nextgen_radiosity[3] = std::clamp(lamps->dynamic_lights_amount[3], 0.0f, 1.0f);
  } else {
    for (int k = 0; k < 4; ++k) f.nextgen_radiosity[k] = 0.0f;
  }
}

}  // namespace carview
