// FH2 Xbox One wet-road multi-car rear-tyre spray emitter (player + all AI/traffic cars).
// Falling rain streaks are simulated & rendered strictly on the GPU in xb1_rain_vfx_pass.{h,cpp}.
#include "render/weather_vfx.h"

#include "render/weather_state.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace carview::modern {
namespace {

bool is_mist_or_smoke_name(const std::string& name) {
  std::string lo;
  lo.reserve(name.size());
  for (unsigned char c : name) lo.push_back(char(std::tolower(c)));
  return lo.find("spray") != std::string::npos || lo.find("mist") != std::string::npos ||
         lo.find("smoke") != std::string::npos || lo.find("dust") != std::string::npos ||
         lo.find("puff") != std::string::npos || lo.find("water") != std::string::npos;
}

bool resolve_spray_texture_slot(std::vector<std::string>* used_textures, uint16_t& out_slot) {
  out_slot = 0u;
  if (!used_textures) return false;
  for (size_t i = 0; i < used_textures->size() && i < 65535u; ++i) {
    if (!(*used_textures)[i].empty() && is_mist_or_smoke_name((*used_textures)[i])) {
      out_slot = uint16_t(i);
      return true;
    }
  }
  return false;
}

std::mutex g_vfx_pose_mutex;
std::unordered_map<const void*, WeatherVfxContext> g_vfx_pose_map;

}  // namespace

void append_nextgen_weather_particles(const NextGenGraphicsSettings& ng, const carview::NextGenWeatherRuntime& w,
                                      const WeatherVfxContext& ctx, std::vector<world::ParticleSprite>& out_alpha,
                                      std::vector<std::string>* used_textures) {
  if (ng.weather < WeatherQuality::kFull || ctx.indoor_showroom) return;
  const float wet_drive = std::max(w.wetness, w.wet_kickup_intensity);
  if (wet_drive <= 0.18f) return;

  // Build active car list: multi-car poses (player + AI/traffic) or fallback to legacy single player pose.
  std::array<WeatherSprayCarPose, WeatherVfxContext::kMaxSprayCars> active_cars{};
  uint32_t count = std::min(ctx.car_count, WeatherVfxContext::kMaxSprayCars);
  if (count > 0u) {
    for (uint32_t i = 0u; i < count; ++i) active_cars[i] = ctx.cars[i];
  } else if (ctx.has_car) {
    active_cars[0] = {ctx.car_pos, ctx.car_fwd, ctx.car_right, ctx.car_speed_mps, true};
    count = 1u;
  }
  if (count == 0u) return;

  uint16_t mist_slot = 0u;
  const bool has_mist_tex = resolve_spray_texture_slot(used_textures, mist_slot);
  const float mist_alpha_scale = 0.08f + 0.10f * std::clamp(std::max(w.mist_opacity, wet_drive), 0.0f, 1.0f);

  for (uint32_t ci = 0u; ci < count; ++ci) {
    const auto& car = active_cars[ci];
    if (car.speed_mps <= 6.0f) continue;
    // Distance-cull far AI spray (> 130 m from camera) to keep overdraw tight.
    const float dx = car.pos[0] - ctx.eye_pos[0], dz = car.pos[2] - ctx.eye_pos[2];
    const float d2 = dx * dx + dz * dz;
    if (!car.is_player && d2 > 130.0f * 130.0f) continue;

    const float speed_fac = std::clamp((car.speed_mps - 6.0f) / 38.0f, 0.0f, 1.0f);
    const float spray_int = std::clamp(wet_drive * speed_fac, 0.0f, 1.0f);
    const uint32_t max_puffs = car.is_player ? 10u : 6u;
    const uint32_t puffs_per_wheel = uint32_t(std::clamp(spray_int * float(max_puffs), 2.0f, float(max_puffs)));
    const float car_seed = float(ci) * 0.217f;

    for (int side = -1; side <= 1; side += 2) {
      const float lat = float(side) * 0.82f;
      for (uint32_t k = 0u; k < puffs_per_wheel; ++k) {
        const float phase = std::fmod(
            ctx.time_sec * 4.5f + float(k) / float(puffs_per_wheel) + (side > 0 ? 0.37f : 0.0f) + car_seed, 1.0f);
        const float back = 1.45f + phase * (2.6f + 3.2f * speed_fac);
        const float rise = 0.22f + phase * (0.85f + 0.55f * speed_fac);
        const float spread = lat + float(side) * phase * 0.35f;
        world::ParticleSprite sp{};
        sp.pos = {
            car.pos[0] - car.fwd[0] * back + car.right[0] * spread,
            car.pos[1] + rise,
            car.pos[2] - car.fwd[2] * back + car.right[2] * spread,
        };
        sp.vel = {-car.fwd[0] * 3.5f, 1.1f, -car.fwd[2] * 3.5f};
        const float sz = 0.34f + phase * 0.72f;
        sp.size_x = sz, sp.size_y = sz, sp.age_u = phase;
        const float fade = std::sin(phase * 3.14159265f);
        sp.rgba = {0.72f, 0.76f, 0.80f, mist_alpha_scale * spray_int * fade};
        sp.light_influence = {0.75f, 0.25f, 0.0f, 1.0f};
        sp.dynamic_lighting = true;
        sp.render_in_mirror = true;
        sp.soft_depth_m = 0.85f;
        sp.max_screen_size = 0.28f;
        // Valid registered mist texture slot or clean untextured soft radial puff — ZERO uninitialized slot 0!
        if (has_mist_tex) {
          sp.texture_slot = mist_slot;
          sp.ext.untextured = false;
        } else {
          sp.texture_slot = 0u;
          sp.ext.untextured = true;
        }
        sp.ext.apply_fog = true;
        out_alpha.push_back(sp);
      }
    }
  }
}

WeatherSprayCarPose make_spray_car_pose(const std::array<float, 3>& pos, const std::array<float, 4>& q, float speed_mps,
                                        bool is_player) {
  const float qx = q[0], qy = q[1], qz = q[2], qw = q[3];
  return {pos,
          {2.0f * (qx * qz + qy * qw), 2.0f * (qy * qz - qx * qw), 1.0f - 2.0f * (qx * qx + qy * qy)},
          {1.0f - 2.0f * (qy * qy + qz * qz), 2.0f * (qx * qy + qz * qw), 2.0f * (qx * qz - qy * qw)},
          std::max(speed_mps, 0.0f),
          is_player};
}

void record_weather_vfx_pose(const void* owner_key, const std::array<float, 3>& eye_pos, bool has_car,
                             const std::array<float, 3>& car_pos, const std::array<float, 4>& q, float car_speed_mps,
                             float time_sec, bool indoor_showroom, float tunnel_blend,
                             std::span<const WeatherSprayCarPose> extra_cars) {
  std::lock_guard<std::mutex> lk(g_vfx_pose_mutex);
  WeatherVfxContext& c = g_vfx_pose_map[owner_key];
  c.eye_pos = eye_pos;
  c.time_sec = time_sec;
  c.tunnel_blend = std::clamp(tunnel_blend, 0.0f, 1.0f);
  c.car_speed_mps = std::max(car_speed_mps, 0.0f);
  c.has_car = has_car;
  c.indoor_showroom = indoor_showroom;
  c.car_count = 0u;
  if (has_car) {
    c.car_pos = car_pos;
    const float qx = q[0], qy = q[1], qz = q[2], qw = q[3];
    c.car_right = {1.0f - 2.0f * (qy * qy + qz * qz), 2.0f * (qx * qy + qz * qw), 2.0f * (qx * qz - qy * qw)};
    c.car_fwd = {2.0f * (qx * qz + qy * qw), 2.0f * (qy * qz - qx * qw), 1.0f - 2.0f * (qx * qx + qy * qy)};
    c.cars[c.car_count++] = {c.car_pos, c.car_fwd, c.car_right, c.car_speed_mps, true};
  }
  for (const auto& ec : extra_cars) {
    if (c.car_count >= WeatherVfxContext::kMaxSprayCars) break;
    c.cars[c.car_count++] = ec;
  }
}

void append_weather_vfx_for_owner(const void* owner_key, const NextGenGraphicsSettings& ng, bool cockpit_camera,
                                  std::vector<world::ParticleSprite>& out_alpha,
                                  std::vector<std::string>* used_textures) {
  if (ng.weather < WeatherQuality::kFull) return;
  WeatherVfxContext ctx{};
  {
    std::lock_guard<std::mutex> lk(g_vfx_pose_mutex);
    auto it = g_vfx_pose_map.find(owner_key);
    if (it != g_vfx_pose_map.end()) ctx = it->second;
  }
  ctx.cockpit_camera = cockpit_camera;
  const carview::NextGenWeatherRuntime w = query_nextgen_weather_for(owner_key);
  append_nextgen_weather_particles(ng, w, ctx, out_alpha, used_textures);
}

void reset_weather_vfx_for(const void* owner_key) {
  std::lock_guard<std::mutex> lk(g_vfx_pose_mutex);
  g_vfx_pose_map.erase(owner_key);
}

}  // namespace carview::modern
