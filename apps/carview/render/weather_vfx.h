// FH2 Xbox One clean-room wet-road multi-car rear-tyre spray particle generator.
// Falling rain streaks are now simulated & rendered on the GPU in xb1_rain_vfx_pass.{h,cpp}.
// Pure C++ producing properly textured world::ParticleSprite spray puffs for player AND AI/traffic cars.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "render/nextgen_frame_sync.h"
#include "render/nextgen_settings.h"
#include "world/vfx.h"

namespace carview::modern {

struct WeatherSprayCarPose {
  std::array<float, 3> pos{0.0f, 0.0f, 0.0f};
  std::array<float, 3> fwd{0.0f, 0.0f, 1.0f};
  std::array<float, 3> right{1.0f, 0.0f, 0.0f};
  float speed_mps = 0.0f;
  bool is_player = false;
};

struct WeatherVfxContext {
  static constexpr uint32_t kMaxSprayCars = 16u;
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
  uint32_t car_count = 0u;
  std::array<WeatherSprayCarPose, kMaxSprayCars> cars{};
};

// Appends wet-road rear-tyre spray puffs for player AND all AI/traffic cars when WeatherQuality == kFull.
// Resolves a valid mist/smoke texture index in used_textures (or marks untextured=true; never invalid slot 0).
void append_nextgen_weather_particles(const NextGenGraphicsSettings& ng, const carview::NextGenWeatherRuntime& w,
                                      const WeatherVfxContext& ctx, std::vector<world::ParticleSprite>& out_alpha,
                                      std::vector<std::string>* used_textures = nullptr);

WeatherSprayCarPose make_spray_car_pose(const std::array<float, 3>& pos, const std::array<float, 4>& quat_xyzw,
                                        float speed_mps, bool is_player);
void record_weather_vfx_pose(const void* owner_key, const std::array<float, 3>& eye_pos, bool has_car,
                             const std::array<float, 3>& car_pos, const std::array<float, 4>& car_quat_xyzw,
                             float car_speed_mps, float time_sec, bool indoor_showroom = false,
                             float tunnel_blend = 0.0f, std::span<const WeatherSprayCarPose> extra_cars = {});
void append_weather_vfx_for_owner(const void* owner_key, const NextGenGraphicsSettings& ng, bool cockpit_camera,
                                  std::vector<world::ParticleSprite>& out_alpha,
                                  std::vector<std::string>* used_textures = nullptr);
void reset_weather_vfx_for(const void* owner_key);

}  // namespace carview::modern
