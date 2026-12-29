#include "render/weather_vfx.h"
#include "render/weather_state.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace carview::modern {
namespace {

float hash_u32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return float(x & 0x00ffffffu) * (1.0f / 16777216.0f);
}

}  // namespace

void append_nextgen_weather_particles(const NextGenGraphicsSettings& ng, const carview::NextGenWeatherRuntime& w,
                                      const WeatherVfxContext& ctx, std::vector<world::ParticleSprite>& out_alpha) {
  if (ng.weather < WeatherQuality::kFull || ctx.indoor_showroom) return;

  // 1. Velocity-aligned falling rain streaks inside a camera-centered wrap box.
  // Suppressed completely under tunnel roofs (ctx.tunnel_blend >= 0.72) and indoors.
  const float eff_rain =
      w.rain_intensity * std::clamp(1.0f - std::clamp(ctx.tunnel_blend, 0.0f, 1.0f) * 1.4f, 0.0f, 1.0f);
  if (eff_rain > 0.05f) {
    const uint32_t streak_count = uint32_t(std::clamp(eff_rain * 180.0f, 16.0f, 180.0f));
    constexpr float kBoxHalfXz = 18.0f;
    constexpr float kBoxHeight = 14.0f;
    const float fall_speed = 11.5f + 5.5f * eff_rain;
    const float wind_x = 1.6f * w.wind_intensity;
    const float wind_z = 0.9f * w.wind_intensity;
    for (uint32_t i = 0; i < streak_count; ++i) {
      const float hx = hash_u32(i * 3u + 1u);
      const float hy = hash_u32(i * 3u + 2u);
      const float hz = hash_u32(i * 3u + 3u);
      const float px = ctx.eye_pos[0] + (hx * 2.0f - 1.0f) * kBoxHalfXz;
      const float pz = ctx.eye_pos[2] + (hz * 2.0f - 1.0f) * kBoxHalfXz;
      const float y_frac = std::fmod(hy + ctx.time_sec * (fall_speed / kBoxHeight), 1.0f);
      const float py = ctx.eye_pos[1] + (1.0f - y_frac) * kBoxHeight - 3.5f;
      if (ctx.cockpit_camera) {
        const float dx = px - ctx.eye_pos[0];
        const float dz = pz - ctx.eye_pos[2];
        if (dx * dx + dz * dz < 4.5f) continue;  // Never spawn rain drops inside the cockpit cabin.
      }
      world::ParticleSprite sp{};
      sp.pos = {px, py, pz};
      sp.vel = {wind_x, -fall_speed, wind_z};
      sp.size_x = 0.010f;
      sp.size_y = 0.45f + 0.30f * eff_rain;
      sp.rgba = {0.76f, 0.82f, 0.90f, 0.14f * eff_rain};
      sp.light_influence = {0.65f, 0.35f, 0.0f, 1.0f};
      sp.velocity_aligned = true;
      sp.dynamic_lighting = true;
      sp.render_in_mirror = false;
      sp.soft_depth_m = 0.35f;
      sp.max_screen_size = 0.12f;
      sp.ext.untextured = true;
      sp.ext.apply_fog = true;
      out_alpha.push_back(sp);
    }
  }

  // 2. Wet-road rear-tyre spray kickup mist proportional to wetness * vehicle speed.
  if (ctx.has_car && w.wetness > 0.20f && ctx.car_speed_mps > 6.0f) {
    const float speed_fac = std::clamp((ctx.car_speed_mps - 6.0f) / 38.0f, 0.0f, 1.0f);
    const float spray_int = std::clamp(w.wetness * speed_fac, 0.0f, 1.0f);
    const uint32_t puffs_per_wheel = uint32_t(std::clamp(spray_int * 10.0f, 2.0f, 10.0f));
    for (int side = -1; side <= 1; side += 2) {
      const float lat = float(side) * 0.82f;
      for (uint32_t k = 0; k < puffs_per_wheel; ++k) {
        const float phase =
            std::fmod(ctx.time_sec * 4.5f + float(k) / float(puffs_per_wheel) + (side > 0 ? 0.37f : 0.0f), 1.0f);
        const float back = 1.45f + phase * (2.6f + 3.2f * speed_fac);
        const float rise = 0.22f + phase * (0.85f + 0.55f * speed_fac);
        const float spread = lat + float(side) * phase * 0.35f;
        world::ParticleSprite sp{};
        sp.pos = {
            ctx.car_pos[0] - ctx.car_fwd[0] * back + ctx.car_right[0] * spread,
            ctx.car_pos[1] + rise,
            ctx.car_pos[2] - ctx.car_fwd[2] * back + ctx.car_right[2] * spread,
        };
        sp.vel = {-ctx.car_fwd[0] * 3.5f, 1.1f, -ctx.car_fwd[2] * 3.5f};
        const float sz = 0.32f + phase * 0.68f;
        sp.size_x = sz;
        sp.size_y = sz;
        sp.age_u = phase;
        const float fade = std::sin(phase * 3.14159265f);
        sp.rgba = {0.72f, 0.76f, 0.80f, 0.13f * spray_int * fade};
        sp.light_influence = {0.75f, 0.25f, 0.0f, 1.0f};
        sp.dynamic_lighting = true;
        sp.render_in_mirror = true;
        sp.soft_depth_m = 0.85f;
        sp.max_screen_size = 0.28f;
        sp.ext.untextured = false;
        sp.ext.apply_fog = true;
        out_alpha.push_back(sp);
      }
    }
  }
}

namespace {
std::mutex g_vfx_pose_mutex;
std::unordered_map<const void*, WeatherVfxContext> g_vfx_pose_map;
}  // namespace

void record_weather_vfx_pose(const void* owner_key, const std::array<float, 3>& eye_pos, bool has_car,
                             const std::array<float, 3>& car_pos, const std::array<float, 4>& q, float car_speed_mps,
                             float time_sec, bool indoor_showroom, float tunnel_blend) {
  std::lock_guard<std::mutex> lk(g_vfx_pose_mutex);
  WeatherVfxContext& c = g_vfx_pose_map[owner_key];
  c.eye_pos = eye_pos;
  c.time_sec = time_sec;
  c.tunnel_blend = std::clamp(tunnel_blend, 0.0f, 1.0f);
  c.car_speed_mps = std::max(car_speed_mps, 0.0f);
  c.has_car = has_car;
  c.indoor_showroom = indoor_showroom;
  if (has_car) {
    c.car_pos = car_pos;
    const float qx = q[0], qy = q[1], qz = q[2], qw = q[3];
    c.car_right = {1.0f - 2.0f * (qy * qy + qz * qz), 2.0f * (qx * qy + qz * qw), 2.0f * (qx * qz - qy * qw)};
    c.car_fwd = {2.0f * (qx * qz + qy * qw), 2.0f * (qy * qz - qx * qw), 1.0f - 2.0f * (qx * qx + qy * qy)};
  }
}

void append_weather_vfx_for_owner(const void* owner_key, const NextGenGraphicsSettings& ng, bool cockpit_camera,
                                  std::vector<world::ParticleSprite>& out_alpha) {
  if (ng.weather < WeatherQuality::kFull) return;
  WeatherVfxContext ctx{};
  {
    std::lock_guard<std::mutex> lk(g_vfx_pose_mutex);
    auto it = g_vfx_pose_map.find(owner_key);
    if (it != g_vfx_pose_map.end()) ctx = it->second;
  }
  ctx.cockpit_camera = cockpit_camera;
  const carview::NextGenWeatherRuntime w = query_nextgen_weather_for(owner_key);
  append_nextgen_weather_particles(ng, w, ctx, out_alpha);
}

}  // namespace carview::modern
