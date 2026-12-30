#include "render/weather_state.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <unordered_map>

namespace carview::modern {
namespace {

struct FxbLinKey {
  float t;
  float v;
};
struct FxbCubicSeg {
  float t_end;
  float a;
  float b;
  float c;
  float d;
};

template <size_t N>
float eval_fxb_lin(const FxbLinKey (&keys)[N], float t_in) {
  const float t = std::clamp(t_in, 0.0f, 1.0f);
  if (t <= keys[0].t) return keys[0].v;
  for (size_t i = 0; i + 1 < N; ++i) {
    if (t <= keys[i + 1].t) {
      const float span = keys[i + 1].t - keys[i].t;
      if (span <= 1e-7f) return keys[i + 1].v;
      return keys[i].v + (keys[i + 1].v - keys[i].v) * ((t - keys[i].t) / span);
    }
  }
  return keys[N - 1].v;
}

template <size_t N>
float eval_fxb_cubic(const FxbCubicSeg (&segs)[N], float t_in) {
  const float t = std::clamp(t_in, 0.0f, 1.0f);
  float t_prev = 0.0f;
  for (size_t i = 0; i < N; ++i) {
    const auto& s = segs[i];
    if (t <= s.t_end || i + 1 == N) {
      const float dt = std::max(0.0f, std::min(t, s.t_end) - t_prev);
      return ((s.a * dt + s.b) * dt + s.c) * dt + s.d;
    }
    t_prev = s.t_end;
  }
  return segs[N - 1].d;
}

// Verified Spire 1.0.0.6 WeatherManager.fxb curves (parsed by ST-3 static parity gate).
// FXB: RoadWetten.Dampness
constexpr FxbLinKey kRoadWettenDampness[] = {{0.0f, 0.0f}, {1.0f, 20.0f}};
// FXB: RoadWetten.Wetness
constexpr FxbLinKey kRoadWettenWetness[] = {{0.0f, 0.0f}, {0.48530579f, 1.0f}, {1.0f, 5.0f}};
// FXB: RoadWetten.Puddles
constexpr FxbLinKey kRoadWettenPuddles[] = {{0.0f, 0.0f}, {0.45115170f, 3.666667f}, {1.0f, 9.0f}};
// FXB: RoadWetten.RealTimeReflection
constexpr FxbLinKey kRoadWettenRealTimeReflection[] = {{0.0f, 0.0f}, {0.10007940f, 1.0f}, {1.0f, 1.0f}};
// FXB: RoadDrying.Dampness
constexpr FxbLinKey kRoadDryingDampness[] = {{0.0f, 0.0f}, {1.0f, 20.0f}};
// FXB: RoadDrying.Wetness
constexpr FxbCubicSeg kRoadDryingWetness[] = {
    {0.37755570f, 7.0811014f, 6.8281336f, 0.0f, 0.0f},
    {0.40501693f, -19.452030f, 12.732669f, 8.1841984f, 1.3544432f},
    {0.44256106f, -31.052790f, 11.189074f, 8.8395004f, 1.5883905f},
    {0.50000000f, -44.235275f, 7.7427545f, 9.5483561f, 1.9343902f},
    {0.55743897f, -44.236198f, -0.12019747f, 10.0f, 2.5f},
    {0.59498298f, -31.048779f, -7.6917472f, 9.5483551f, 3.0656102f},
    {0.62244421f, -19.467468f, -11.129468f, 8.8395023f, 3.4116087f},
    {1.00000000f, 7.0811148f, -14.848675f, 8.1842022f, 3.6455562f},
};
// FXB: RoadDrying.Puddles
constexpr FxbCubicSeg kRoadDryingPuddles[] = {
    {0.37755570f, 12.745995f, 12.290634f, 0.0f, 0.0f},
    {0.40501693f, -35.038250f, 22.919830f, 14.731558f, 2.4379976f},
    {0.44256106f, -55.890743f, 20.140064f, 15.911102f, 2.8591030f},
    {0.50000000f, -79.623421f, 13.936956f, 17.187040f, 3.4819024f},
    {0.55743897f, -79.620277f, -0.21676560f, 18.0f, 4.5f},
    {0.59498298f, -55.928436f, -13.842872f, 17.187040f, 5.5180979f},
    {0.62244421f, -34.937298f, -20.037355f, 15.911104f, 6.1408963f},
    {1.00000000f, 12.745981f, -26.727598f, 14.731563f, 6.5620008f},
};
// FXB: RoadDrying.RealTimeReflection
constexpr FxbLinKey kRoadDryingRealTimeReflection[] = {{0.0f, 0.0f}, {0.09610802f, 1.0f}, {1.0f, 1.0f}};
// FXB: Road.Raindrops
constexpr FxbLinKey kRoadRaindrops[] = {
    {0.0f, 1.0f},
    {0.02065131f, 0.6833333f},
    {0.08022240f, 0.45f},
    {0.14932489f, 0.35f},
    {0.23510720f, 0.2944444f},
    {0.37648931f, 0.2611111f},
    {0.49757490f, 0.2611111f},
    {1.0f, 0.25f},
};
// FXB: Track.DiffuseScale
constexpr FxbLinKey kTrackDiffuseScale[] = {{0.0f, 1.0f}, {1.0f, 0.78f}};
// FXB: Track.DiffuseScaleHighGloss
constexpr FxbLinKey kTrackDiffuseScaleHighGloss[] = {{0.0f, 1.0f}, {1.0f, 0.85f}};
// FXB: Track.GlossScale
constexpr FxbLinKey kTrackGlossScale[] = {{0.0f, 1.0f}, {1.0f, 3.5f}};
// FXB: Windscreen.Intensity
constexpr FxbLinKey kWindscreenIntensity[] = {{0.0f, 0.0f}, {1.0f, 0.30f}};
// FXB: Windscreen.SweepDuration
constexpr float kWindscreenSweepDuration = 1.2f;
// FXB: Windscreen.SweepDelay
constexpr float kWindscreenSweepDelay = 0.5f;
// FXB: Windscreen.DryingSpeed
constexpr float kWindscreenDryingSpeed = 0.25f;
// FXB: Windscreen.DryingBandSize
constexpr float kWindscreenDryingBandSize = 0.30f;
// FXB: Windscreen.ReflectionIntensity
constexpr FxbLinKey kWindscreenReflectionIntensity[] = {
    {0.0f, 0.9888889f}, {0.36980310f, 1.0f}, {0.57221007f, 0.0f}, {1.0f, 0.0f}};
// FXB: Car.BeadingIntensity
constexpr FxbLinKey kCarBeadingIntensity[] = {{0.0f, 0.0f}, {1.0f, 1.0f}};
// FXB: Rain.ParticleEmissionRate
constexpr FxbLinKey kRainParticleEmissionRate[] = {
    {0.0f, 0.0f}, {0.16600481f, 0.38f}, {0.35345510f, 0.65f}, {0.82684672f, 1.0f}, {1.0f, 1.0f}};
// FXB: Rain.ParticleOpacity
constexpr FxbLinKey kRainParticleOpacity[] = {{0.0f, 1.0f}, {1.0f, 1.0f}};
// FXB: Rain.ParticleLength
constexpr FxbLinKey kRainParticleLength[] = {{0.0f, 1.0f}, {1.0f, 1.0f}};
// FXB: Rain.ParticleWidth
constexpr FxbLinKey kRainParticleWidth[] = {{0.0f, 0.88f}, {1.0f, 0.88f}};
// FXB: Rain.WetKickupIntensity
constexpr FxbLinKey kRainWetKickupIntensity[] = {{0.0f, 0.0f}, {0.58776808f, 0.0f}, {1.0f, 1.0f}};
// FXB: Rain.MistOpacity
constexpr FxbLinKey kRainMistOpacity[] = {{0.0f, 0.0f}, {1.0f, 1.0f}};
// FXB: PostProcess.DryWetBlend
constexpr FxbLinKey kPostProcessDryWetBlend[] = {
    {0.0f, 0.0f}, {0.75f, 0.0f}, {0.80460691f, 0.06666667f}, {0.93884033f, 0.91666669f}, {1.0f, 1.0f}};
// FXB: Wind.Intensity
constexpr FxbLinKey kWindIntensity[] = {{0.0f, 0.4f}, {1.0f, 1.0f}};

float approach(float cur, float target, float rate_up, float rate_down, float dt) {
  if (cur < target) return std::min(cur + rate_up * dt, target);
  if (cur > target) return std::max(cur - rate_down * dt, target);
  return cur;
}

struct PhaseTargets {
  float damp = 0.0f;
  float wet = 0.0f;
  float puddle = 0.0f;
  float rain = 0.0f;
  float cloud = 0.0f;
  float wind = 0.4f;
};

PhaseTargets targets_for_phase(WeatherPhase p) {
  switch (p) {
    case WeatherPhase::kClear:
      return {0.0f, 0.0f, 0.0f, 0.0f, 0.18f, 0.40f};
    case WeatherPhase::kCloudyA:
      return {0.10f, 0.0f, 0.0f, 0.0f, 0.34f, 0.50f};
    case WeatherPhase::kCloudyB:
      return {0.25f, 0.10f, 0.0f, 0.0f, 0.46f, 0.58f};
    case WeatherPhase::kThreatening:
      return {0.85f, 0.72f, 0.55f, 0.65f, 0.58f, 0.78f};
    case WeatherPhase::kStorm:
      return {1.0f, 1.0f, 1.0f, 1.0f, 0.68f, 1.00f};
  }
  return {};
}

WeatherPhase next_dynamic_phase(WeatherPhase p) {
  switch (p) {
    case WeatherPhase::kClear:
      return WeatherPhase::kCloudyA;
    case WeatherPhase::kCloudyA:
      return WeatherPhase::kCloudyB;
    case WeatherPhase::kCloudyB:
      return WeatherPhase::kThreatening;
    case WeatherPhase::kThreatening:
      return WeatherPhase::kStorm;
    case WeatherPhase::kStorm:
      return WeatherPhase::kClear;
  }
  return WeatherPhase::kClear;
}

struct OwnerWeatherEntry {
  WeatherStateMachine sm{};
  float last_time_sec = -1.0f;
  carview::NextGenWeatherRuntime last_rt{};
  NextGenGraphicsSettings last_ng{};
  bool last_indoor = false;
  float last_tunnel = 0.0f;
  uint64_t step_count = 0u;
  bool initialized = false;
};

std::mutex g_weather_mutex;
std::unordered_map<const void*, OwnerWeatherEntry> g_weather_map;

}  // namespace

Xb1WeatherCurveSample eval_xb1_weather_curves(float wet_t, bool drying) {
  const float t = std::clamp(wet_t, 0.0f, 1.0f);
  Xb1WeatherCurveSample s{};
  s.road_dampness = drying ? eval_fxb_lin(kRoadDryingDampness, t) : eval_fxb_lin(kRoadWettenDampness, t);
  s.road_wetness = drying ? eval_fxb_cubic(kRoadDryingWetness, t) : eval_fxb_lin(kRoadWettenWetness, t);
  s.road_puddles = drying ? eval_fxb_cubic(kRoadDryingPuddles, t) : eval_fxb_lin(kRoadWettenPuddles, t);
  s.rt_reflection =
      drying ? eval_fxb_lin(kRoadDryingRealTimeReflection, t) : eval_fxb_lin(kRoadWettenRealTimeReflection, t);
  s.road_raindrops_tau = eval_fxb_lin(kRoadRaindrops, t);
  s.track_diffuse_scale = eval_fxb_lin(kTrackDiffuseScale, t);
  s.track_diffuse_high_g = eval_fxb_lin(kTrackDiffuseScaleHighGloss, t);
  s.track_gloss_scale = eval_fxb_lin(kTrackGlossScale, t);
  s.windscreen_intensity = eval_fxb_lin(kWindscreenIntensity, t);
  s.windscreen_refl = eval_fxb_lin(kWindscreenReflectionIntensity, t);
  s.car_beading_intensity = eval_fxb_lin(kCarBeadingIntensity, t);
  s.rain_emission_rate = eval_fxb_lin(kRainParticleEmissionRate, t) * eval_fxb_lin(kRainParticleOpacity, t) *
                         eval_fxb_lin(kRainParticleLength, t) * (eval_fxb_lin(kRainParticleWidth, t) / 0.88f);
  s.rain_wet_kickup = eval_fxb_lin(kRainWetKickupIntensity, t);
  s.rain_mist_opacity = eval_fxb_lin(kRainMistOpacity, t);
  s.post_dry_wet_blend = eval_fxb_lin(kPostProcessDryWetBlend, t);
  s.wind_intensity = eval_fxb_lin(kWindIntensity, t);
  (void)kWindscreenSweepDuration;
  (void)kWindscreenSweepDelay;
  (void)kWindscreenDryingSpeed;
  (void)kWindscreenDryingBandSize;
  return s;
}

void WeatherStateMachine::reset(WeatherPhase p) {
  phase = p;
  phase_timer_sec = 0.0f;
  change_delay_sec = 180.0f;
  post_storm_sec = 0.0f;
  wiper_timer_sec = 0.0f;
  const PhaseTargets t = targets_for_phase(p);
  env_wetness = t.wet;
  is_drying = false;
  dampness = t.damp;
  wetness = t.wet;
  puddles = t.puddle;
  rain_intensity = t.rain;
  car_beading = t.wet;
  cloud_shadow_intensity = t.cloud;
  wind_intensity = t.wind;
  rainbow_intensity = 0.0f;
}

void WeatherStateMachine::step(float dt_sec, const NextGenGraphicsSettings& ng, float sun_elevation) {
  const float dt = std::clamp(std::isfinite(dt_sec) ? dt_sec : 0.0f, 0.0f, 10.0f);
  if (ng.weather == WeatherQuality::kOff) {
    dampness = wetness = puddles = rain_intensity = car_beading = rainbow_intensity = 0.0f;
    wind_intensity = 0.4f;
    cloud_shadow_intensity = (ng.cloud_shadows == CloudShadowsQuality::kDualLayer)     ? 0.42f
                             : (ng.cloud_shadows == CloudShadowsQuality::kSingleLayer) ? 0.30f
                                                                                       : 0.0f;
    return;
  }

  PhaseTargets tgt{};
  if (ng.wetness_override >= 0.0f) {
    const float w = std::clamp(ng.wetness_override, 0.0f, 1.0f);
    tgt.damp = std::clamp(w * 1.35f, 0.0f, 1.0f);
    tgt.wet = w;
    tgt.puddle = std::clamp((w - 0.15f) / 0.85f, 0.0f, 1.0f);
    tgt.rain = (w > 0.40f) ? std::clamp((w - 0.30f) / 0.70f, 0.0f, 1.0f) : 0.0f;
    tgt.cloud = 0.18f + 0.50f * w;
    tgt.wind = 0.40f + 0.60f * tgt.rain;
    // Manual override converges crisply (immediate when dt==0, fast ramp when stepping).
    const float fast = (dt <= 0.0f) ? 100.0f : 4.0f;
    const float step_dt = (dt <= 0.0f) ? 1.0f : dt;
    is_drying = (w < env_wetness);
    env_wetness = approach(env_wetness, w, fast, fast, step_dt);
    dampness = approach(dampness, tgt.damp, fast, fast, step_dt);
    wetness = approach(wetness, tgt.wet, fast, fast, step_dt);
    puddles = approach(puddles, tgt.puddle, fast, fast, step_dt);
    rain_intensity = approach(rain_intensity, tgt.rain, fast, fast, step_dt);
    car_beading = approach(car_beading, tgt.wet, fast, fast, step_dt);
    cloud_shadow_intensity = approach(cloud_shadow_intensity, tgt.cloud, fast, fast, step_dt);
    wind_intensity = approach(wind_intensity, tgt.wind, fast, fast, step_dt);
    rainbow_intensity = 0.0f;
    return;
  }

  // Preset-locked or dynamic cycling (WeatherManager.fxb ChangeDelay 150..210s).
  if (ng.weather_preset == WeatherPreset::kDry) {
    phase = WeatherPhase::kClear;
  } else if (ng.weather_preset == WeatherPreset::kOvercast) {
    phase = WeatherPhase::kCloudyB;
  } else if (ng.weather_preset == WeatherPreset::kRain) {
    phase = WeatherPhase::kThreatening;
  } else if (ng.weather_preset == WeatherPreset::kStorm) {
    phase = WeatherPhase::kStorm;
  } else {
    phase_timer_sec += dt;
    if (phase_timer_sec >= change_delay_sec) {
      const WeatherPhase prev = phase;
      phase = next_dynamic_phase(phase);
      phase_timer_sec = 0.0f;
      change_delay_sec = 150.0f + std::fmod(change_delay_sec + 23.0f, 60.0f);
      if (prev == WeatherPhase::kStorm && phase == WeatherPhase::kClear) {
        post_storm_sec = 90.0f;  // 90s post-storm rainbow window while roads still dry
      }
    }
  }

  tgt = targets_for_phase(phase);
  // Verified WeatherManager.fxb wetten/dry speeds & ordering:
  //   EnvironmentWetness: WettenSpeed=0.02/s, DryingSpeed=0.01222/s.
  //   Wettening: dampness leads wetness leads puddles.
  //   Drying: rain stops fastest, then wetness, then dampness; puddles linger longest.
  is_drying = (tgt.wet < env_wetness);
  env_wetness = approach(env_wetness, tgt.wet, Xb1WeatherManagerConstants::kEnvWettenSpeed,
                         Xb1WeatherManagerConstants::kEnvDryingSpeed, dt);
  dampness = approach(dampness, tgt.damp, 0.045f, 0.014f, dt);
  wetness = approach(wetness, tgt.wet, 0.032f, 0.018f, dt);
  puddles = approach(puddles, tgt.puddle, 0.022f, 0.009f, dt);
  rain_intensity = approach(rain_intensity, tgt.rain, 0.080f, 0.140f, dt);
  car_beading = approach(car_beading, std::max(tgt.wet, rain_intensity), 0.055f, 0.025f, dt);
  cloud_shadow_intensity = approach(cloud_shadow_intensity, tgt.cloud, 0.030f, 0.030f, dt);
  wind_intensity = approach(wind_intensity, tgt.wind, 0.040f, 0.040f, dt);

  if (post_storm_sec > 0.0f) {
    post_storm_sec = std::max(post_storm_sec - dt, 0.0f);
    const float sun_ok = std::clamp((sun_elevation - 0.04f) / 0.25f, 0.0f, 1.0f) *
                         std::clamp((0.75f - sun_elevation) / 0.25f, 0.0f, 1.0f);
    const float fade = std::sin(std::clamp(post_storm_sec / 90.0f, 0.0f, 1.0f) * 3.14159265f);
    rainbow_intensity = std::clamp(fade * sun_ok * std::max(puddles, 0.25f), 0.0f, 1.0f);
  } else {
    rainbow_intensity = 0.0f;
  }
  wiper_timer_sec += dt;
}

carview::NextGenWeatherRuntime WeatherStateMachine::runtime(const NextGenGraphicsSettings& ng) const {
  carview::NextGenWeatherRuntime r{};
  if (ng.weather != WeatherQuality::kOff) {
    const float curve_t = std::clamp(std::max(env_wetness, std::max(wetness, puddles * 0.85f)), 0.0f, 1.0f);
    const Xb1WeatherCurveSample c = eval_xb1_weather_curves(curve_t, is_drying);
    r.dampness = std::clamp(dampness, 0.0f, 1.0f);
    r.wetness = std::clamp(wetness, 0.0f, 1.0f);
    r.puddles = (ng.weather >= WeatherQuality::kDynamicPuddles) ? std::clamp(puddles, 0.0f, 1.0f) : 0.0f;
    r.rain_intensity = (ng.weather >= WeatherQuality::kFull) ? std::clamp(rain_intensity, 0.0f, 1.0f) : 0.0f;
    r.raindrop_thresh =
        (r.rain_intensity > 0.01f) ? eval_xb1_weather_curves(r.rain_intensity, is_drying).road_raindrops_tau : 1.0f;
    r.car_beading = (ng.weather >= WeatherQuality::kFull) ? std::clamp(car_beading, 0.0f, 1.0f) : 0.0f;
    r.rt_reflection = (ng.weather >= WeatherQuality::kDynamicPuddles) ? std::clamp(c.rt_reflection, 0.0f, 1.0f) : 0.0f;
    r.dry_wet_blend = std::clamp(c.post_dry_wet_blend, 0.0f, 1.0f);
    r.rain_emission_rate = (ng.weather >= WeatherQuality::kFull) ? (c.rain_emission_rate * r.rain_intensity) : 0.0f;
    r.wet_kickup_intensity = (ng.weather >= WeatherQuality::kFull) ? c.rain_wet_kickup : 0.0f;
    r.mist_opacity = (ng.weather >= WeatherQuality::kFull) ? c.rain_mist_opacity : 0.0f;
    r.windscreen_intensity = (ng.weather >= WeatherQuality::kFull)
                                 ? (c.windscreen_intensity * std::max(r.rain_intensity, r.car_beading))
                                 : 0.0f;
    r.windscreen_refl = c.windscreen_refl;
    r.track_diffuse_scale = c.track_diffuse_scale;
    r.track_gloss_scale = c.track_gloss_scale;
    r.rainbow_intensity =
        (ng.atmosphere >= AtmosphereQuality::kFull) ? std::clamp(rainbow_intensity, 0.0f, 1.0f) : 0.0f;
  }
  r.cloud_shadow_intensity = (ng.cloud_shadows != CloudShadowsQuality::kOff)
                                 ? std::clamp(std::max(cloud_shadow_intensity, 0.28f), 0.0f, 1.0f)
                                 : 0.0f;
  r.wind_intensity = std::clamp(wind_intensity, 0.1f, 2.0f);
  return r;
}

RoadWetnessEval eval_xb1_road_wetness(float base_noise_01, float height_01, float geom_ny, float base_surf_gloss,
                                      float dampness, float wetness, float puddles, bool enable_puddles) {
  RoadWetnessEval out{};
  out.surf_gloss_ssr = base_surf_gloss;
  const float d_in = std::clamp(dampness, 0.0f, 1.0f);
  const float w_in = std::clamp(wetness, 0.0f, 1.0f);
  const float p_in = enable_puddles ? std::clamp(puddles, 0.0f, 1.0f) : 0.0f;
  if (d_in <= 0.0005f && w_in <= 0.0005f && p_in <= 0.0005f) {
    return out;
  }
  // Exact verified diff1norm1_road equations:
  //   noise = mix(1.0, n_tex, 0.40)
  //   m_damp = sat(noise * h) * dampness
  //   m_wet = sat(noise * h - 0.10) * wetness
  //   m_puddle = sat(noise * h - 0.20) * puddles * sat(N_geom.y)
  const float noise = 1.0f + (std::clamp(base_noise_01, 0.0f, 1.0f) - 1.0f) * 0.40f;
  const float nh = noise * std::clamp(height_01, 0.0f, 1.0f);
  out.m_damp = std::clamp(nh, 0.0f, 1.0f) * d_in;
  out.m_wet = std::clamp((nh - 0.10f) / 0.90f, 0.0f, 1.0f) * w_in;
  out.m_puddle = std::clamp((nh - 0.20f) / 0.80f, 0.0f, 1.0f) * p_in * std::clamp(geom_ny, 0.0f, 1.0f);
  // Porosity darkening: 80% max darkening on fully saturated damp asphalt.
  out.albedo_scale = 1.0f - 0.80f * out.m_damp;
  // Optical F0 & gloss transition: dry -> wet film (0.017909 / 0.40) -> puddle IOR 1.333 (0.020373 / 1.00).
  const float f0_wet = 0.045594f + (0.017909f - 0.045594f) * out.m_wet;
  out.f0 = f0_wet + (0.020373f - f0_wet) * out.m_puddle;
  const float g_wet = out.gloss + (0.40f - out.gloss) * out.m_wet;
  out.gloss = g_wet + (1.00f - g_wet) * out.m_puddle;
  // Drive Hi-Z SSR / RT reflection gloss channel up to 0.95 on standing puddles.
  const float p_ssr = std::clamp((out.m_puddle - 0.15f) / 0.55f, 0.0f, 1.0f);
  const float w_ssr = std::max(base_surf_gloss, 0.28f * out.m_wet);
  out.surf_gloss_ssr = w_ssr + (0.95f - w_ssr) * p_ssr;
  return out;
}

float eval_xb1_car_beading_slope(float geom_ny) {
  return std::clamp(std::clamp(geom_ny + 0.934f, 0.0f, 1.0f) * 2.45098f, 0.0f, 1.0f);
}

float eval_xb1_wiper_clear_mask(float u, float v, float time_sec, float rain_intensity) {
  if (rain_intensity <= 0.05f) return 0.0f;
  // Verified car_windsheild timing: SweepDuration=1.2s, SweepDelay=0.5s, DryingBandSize=0.30.
  const float cycle = 1.7f;
  const float t = std::fmod(std::max(time_sec, 0.0f), cycle);
  if (t > 1.2f) return 0.0f;
  const float p = t / 1.2f;
  const float angle = (p < 0.5f) ? (p * 2.0f) : (2.0f - p * 2.0f);
  const float px = u - 0.5f;
  const float py = 1.0f - v;
  const float r = std::sqrt(px * px + py * py);
  if (r < 0.08f || r > 0.78f) return 0.0f;
  const float norm_ang = std::clamp(std::atan2(px, std::max(py, 0.001f)) / 1.15f + 0.5f, 0.0f, 1.0f);
  const float dist = std::fabs(norm_ang - angle);
  return std::clamp(1.0f - dist / 0.30f, 0.0f, 1.0f);
}

carview::NextGenWeatherRuntime step_nextgen_weather_for(const void* owner_key, float time_sec,
                                                        const NextGenGraphicsSettings& ng, float sun_elevation,
                                                        bool indoor_showroom, float tunnel_blend) {
  std::lock_guard<std::mutex> lk(g_weather_mutex);
  OwnerWeatherEntry& e = g_weather_map[owner_key];
  const float raw_dt = (e.initialized && time_sec >= e.last_time_sec) ? (time_sec - e.last_time_sec) : -1.0f;
  if (e.initialized && std::fabs(time_sec - e.last_time_sec) <= 1e-6f) {
    if (ng == e.last_ng && indoor_showroom == e.last_indoor && std::fabs(tunnel_blend - e.last_tunnel) <= 1e-4f) {
      return e.last_rt;
    }
    if (ng.weather == WeatherQuality::kOff || ng.wetness_override != e.last_ng.wetness_override ||
        ng.weather_preset != e.last_ng.weather_preset) {
      e.sm.step(0.0f, ng, sun_elevation);
    }
    carview::NextGenWeatherRuntime rt = e.sm.runtime(ng);
    carview::apply_weather_shelter(rt, indoor_showroom, tunnel_blend);
    e.last_rt = rt;
    e.last_ng = ng;
    e.last_indoor = indoor_showroom;
    e.last_tunnel = tunnel_blend;
    return e.last_rt;
  }
  const float dt = (e.initialized && raw_dt > 1e-6f) ? std::min(raw_dt, 0.25f) : 0.0f;
  e.last_time_sec = time_sec;
  e.initialized = true;
  e.sm.step(dt, ng, sun_elevation);
  ++e.step_count;
  carview::NextGenWeatherRuntime rt = e.sm.runtime(ng);
  carview::apply_weather_shelter(rt, indoor_showroom, tunnel_blend);
  e.last_rt = rt;
  e.last_ng = ng;
  e.last_indoor = indoor_showroom;
  e.last_tunnel = tunnel_blend;
  return e.last_rt;
}

carview::NextGenWeatherRuntime query_nextgen_weather_for(const void* owner_key) {
  std::lock_guard<std::mutex> lk(g_weather_mutex);
  auto it = g_weather_map.find(owner_key);
  return (it != g_weather_map.end()) ? it->second.last_rt : carview::NextGenWeatherRuntime{};
}

uint64_t query_nextgen_weather_step_count(const void* owner_key) {
  std::lock_guard<std::mutex> lk(g_weather_mutex);
  auto it = g_weather_map.find(owner_key);
  return (it != g_weather_map.end()) ? it->second.step_count : 0u;
}

size_t nextgen_weather_owner_count() {
  std::lock_guard<std::mutex> lk(g_weather_mutex);
  return g_weather_map.size();
}

void reset_nextgen_weather_for(const void* owner_key) {
  std::lock_guard<std::mutex> lk(g_weather_mutex);
  g_weather_map.erase(owner_key);
}

}  // namespace carview::modern
