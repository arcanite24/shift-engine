// FH2 Xbox One (Durango ForzaTech) clean-room dynamic weather state machine and wetness math.
// Pure C++ (zero Vulkan/SDL) implementing the verified 4-channel wetten/dry curves
// (Clear -> CloudyA -> CloudyB -> Threatening -> Storm) and 3-stage road/car wetness reference equations.
#pragma once

#include <cstdint>

#include "render/nextgen_frame_sync.h"
#include "render/nextgen_settings.h"

namespace carview::modern {

enum class WeatherPhase : uint8_t {
  kClear = 0,
  kCloudyA = 1,
  kCloudyB = 2,
  kThreatening = 3,
  kStorm = 4,
};

struct WeatherStateMachine {
  WeatherPhase phase = WeatherPhase::kClear;
  float phase_timer_sec = 0.0f;
  float change_delay_sec = 180.0f;  // Verified WeatherManager.fxb range: 150..210 s
  float post_storm_sec = 0.0f;
  float wiper_timer_sec = 0.0f;

  // 4-channel surface accumulation state [0..1].
  float dampness = 0.0f;
  float wetness = 0.0f;
  float puddles = 0.0f;
  float rain_intensity = 0.0f;
  float car_beading = 0.0f;
  float cloud_shadow_intensity = 0.0f;
  float wind_intensity = 0.4f;  // Verified range: 0.4..1.0
  float rainbow_intensity = 0.0f;

  void reset(WeatherPhase p = WeatherPhase::kClear);
  void step(float dt_sec, const NextGenGraphicsSettings& ng, float sun_elevation = 0.35f);
  carview::NextGenWeatherRuntime runtime(const NextGenGraphicsSettings& ng) const;
};

struct RoadWetnessEval {
  float m_damp = 0.0f;
  float m_wet = 0.0f;
  float m_puddle = 0.0f;
  float albedo_scale = 1.0f;
  float f0 = 0.04559f;
  float gloss = 0.10f;
  float surf_gloss_ssr = 0.0f;
};

// Pure C++ reference mirroring world_wetness_xb1.glsl (exact verified FH2 XB1 diff1norm1_road equations).
RoadWetnessEval eval_xb1_road_wetness(float base_noise_01, float height_01, float geom_ny, float base_surf_gloss,
                                      float dampness, float wetness, float puddles, bool enable_puddles);

// Exact FH2 XB1 basewaterbeading slope mask: clamp(sat(ny + 0.934) * 2.45098, 0, 1).
float eval_xb1_car_beading_slope(float geom_ny);

// Windscreen wiper sweep mask (SweepDuration=1.2s, SweepDelay=0.5s, DryingBandSize=0.30).
float eval_xb1_wiper_clear_mask(float u, float v, float time_sec, float rain_intensity);

// Per-owner runtime stepper (keyed by Showroom/Renderer pointer) so Showroom::write_frame_ubo
// advances dynamic weather with zero extra fields in showroom.h.
carview::NextGenWeatherRuntime step_nextgen_weather_for(const void* owner_key, float time_sec,
                                                        const NextGenGraphicsSettings& ng, float sun_elevation = 0.35f,
                                                        bool indoor_showroom = false, float tunnel_blend = 0.0f);
carview::NextGenWeatherRuntime query_nextgen_weather_for(const void* owner_key);
uint64_t query_nextgen_weather_step_count(const void* owner_key);
size_t nextgen_weather_owner_count();
float query_latest_dry_wet_blend();
void apply_nextgen_dry_wet_grading(const NextGenGraphicsSettings& ng, float eff_balance[3], float& eff_desat);
void reset_nextgen_weather_for(const void* owner_key);

}  // namespace carview::modern
