// FH2 Xbox One clean-room GPU rain streaks & wet-road rear-tyre spray particle generator.
// Pure C++ producing world::ParticleSprite instances fed into the existing GPU particle pool.
#pragma once

#include <array>
#include <vector>

#include "render/nextgen_frame_sync.h"
#include "render/nextgen_settings.h"
#include "world/vfx.h"

namespace carview::modern {

struct WeatherVfxContext {
  std::array<float, 3> eye_pos{0.0f, 1.5f, 0.0f};
  std::array<float, 3> car_pos{0.0f, 0.0f, 0.0f};
  std::array<float, 3> car_fwd{0.0f, 0.0f, 1.0f};
  std::array<float, 3> car_right{1.0f, 0.0f, 0.0f};
  float car_speed_mps = 0.0f;
  float time_sec = 0.0f;
  float tunnel_blend = 0.0f;
  bool has_car = false;
  bool cockpit_camera = false;
  bool indoor_showroom = false;
};

// Appends velocity-aligned falling rain streaks around the camera and wet-road rear-wheel
// spray mist behind the player car when WeatherQuality == kFull and rain/wetness is active.
void append_nextgen_weather_particles(const NextGenGraphicsSettings& ng, const carview::NextGenWeatherRuntime& w,
                                      const WeatherVfxContext& ctx, std::vector<world::ParticleSprite>& out_alpha);

void record_weather_vfx_pose(const void* owner_key, const std::array<float, 3>& eye_pos, bool has_car,
                             const std::array<float, 3>& car_pos, const std::array<float, 4>& car_quat_xyzw,
                             float car_speed_mps, float time_sec, bool indoor_showroom = false,
                             float tunnel_blend = 0.0f);
void append_weather_vfx_for_owner(const void* owner_key, const NextGenGraphicsSettings& ng, bool cockpit_camera,
                                  std::vector<world::ParticleSprite>& out_alpha);

}  // namespace carview::modern
