#include "render/weather_state.h"
#include "render/world_lights.h"
#include "render/xb1_rain_vfx_pass.h"
#include "render/xb1_sky_pass.h"
#include "render/xb1_ssr_pass.h"
#include "showroom_internal.h"
#include "world/open_world_async_streamer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace carview {

namespace {

struct CloudScrollState {
  bool initialized = false;
  bool pending_sky_lut_reset = false;
  float last_real_time = 0.0f;
  bool shadow_init = false;
  float smooth_shadow_w = 0.0f;
  float last_tod_sec = 0.0f;
  double far_front_u = 0.0;
  double far_front_v = 0.0;
  double far_back_u = 0.0;
  double far_back_v = 0.0;
  double close_front_rev = 0.5;
  double close_back_rev = 0.0;
  double star_angle_rad = 0.0;
};

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;
constexpr double kStarRateRadPerSec = 0.03 * (kPi / 180.0);

std::mutex g_cloud_scroll_mutex;
std::unordered_map<const Showroom*, CloudScrollState> g_cloud_scroll;

double wrap_mod(double v, double period) {
  v = std::fmod(v, period);
  if (v < 0.0) v += period;
  return v;
}

double wrap_unit(double v) {
  return wrap_mod(v, 1.0);
}

float compute_target_shadow_w(const world::TodState& t) {
  if (t.is_moon) return 0.0f;
  const float elev_u = std::clamp((t.sun_dir[1] - 0.015f) / 0.125f, 0.0f, 1.0f);
  const float elev_smooth = elev_u * elev_u * (3.0f - 2.0f * elev_u);
  const float sun_luma = 0.2126f * std::max(t.sun_color[0], 0.0f) + 0.7152f * std::max(t.sun_color[1], 0.0f) +
                         0.0722f * std::max(t.sun_color[2], 0.0f);
  const float sun_u = std::clamp((sun_luma - 0.02f) / 0.22f, 0.0f, 1.0f);
  const float sun_smooth = sun_u * sun_u * (3.0f - 2.0f * sun_u);
  return std::clamp(t.shadow_intensity, 0.0f, 1.0f) * elev_smooth * sun_smooth;
}

float compute_open_world_night_factor(const world::TodState& t) {
  if (t.is_moon) return 1.0f;
  return std::max(std::clamp(t.day_night_post, 0.0f, 1.0f), std::clamp(t.switch_on_lights, 0.0f, 1.0f));
}

void compute_xb1_solar_dir(const world::TodState& t, float night_f, float out_sun[3]) {
  for (int i = 0; i < 3; ++i) {
    out_sun[i] = t.is_moon ? t.sun_dir[size_t(i)] : t.sun_object_dir[size_t(i)];
  }
  // Retail FH1 SunPos teleports to overhead Moon at night; depress physical solar vector cleanly below horizon.
  if (night_f > 0.01f) {
    out_sun[1] = out_sun[1] * (1.0f - night_f) + (-0.35f) * night_f;
  }
  const float sl = std::sqrt(out_sun[0] * out_sun[0] + out_sun[1] * out_sun[1] + out_sun[2] * out_sun[2]);
  if (sl > 1e-4f) out_sun[0] /= sl, out_sun[1] /= sl, out_sun[2] /= sl;
}

detail::Xb1SkyIntegralParams build_xb1_sky_params(const world::TodState& tod, float real_time_sec,
                                                  const NextGenWeatherRuntime& wrt, bool active, bool force_reset,
                                                  VkDevice dev, VmaAllocator alloc, VkPipelineCache cache,
                                                  VkSampler smp) {
  detail::Xb1SkyIntegralParams sp{};
  sp.device = dev, sp.allocator = alloc, sp.pipe_cache = cache, sp.sampler = smp;
  sp.active = active;
  sp.is_moon = tod.is_moon;
  sp.force_reset = force_reset;
  float eff_tod_hours = tod.tod_sec / 3600.0f;
  if ((tod.fog_linear_mode || tod.fm4_car_lighting) && tod.tod_sec <= 1.0f) {
    eff_tod_hours = (tod.sun_dir[1] <= -0.05f) ? 0.0f : (6.0f + 6.5f * std::clamp(tod.sun_dir[1] / 0.78f, 0.0f, 1.0f));
  }
  sp.tod_hours = eff_tod_hours;
  sp.real_time_sec = real_time_sec;
  const bool is_360_open_world = !tod.fog_linear_mode && !tod.fm4_car_lighting;
  const float night_f = is_360_open_world ? compute_open_world_night_factor(tod) : 0.0f;
  sp.day_night_post = night_f;
  sp.sun_color_luma = std::max({tod.sun_color[0], tod.sun_color[1], tod.sun_color[2], 0.0f});
  if (is_360_open_world) {
    compute_xb1_solar_dir(tod, night_f, sp.sun_dir);
    sp.has_retail_night_atmo = true;
    const float sg = std::max(tod.sky_gain, 0.0f);
    for (int i = 0; i < 3; ++i) {
      sp.night_atmo_bot[i] = std::max(tod.atmo_bottom[size_t(i)], 0.0f) * sg;
      sp.night_atmo_top[i] = std::max(tod.atmo_top[size_t(i)], 0.0f) * sg;
      sp.night_moon_color[i] = tod.is_moon ? std::max(tod.sun_color[size_t(i)], 0.0f) : 0.025f;
    }
  } else {
    for (int i = 0; i < 3; ++i) sp.sun_dir[i] = tod.sun_dir[size_t(i)];
  }
  for (int i = 0; i < 3; ++i) {
    sp.moon_dir[i] = tod.is_moon ? tod.sun_object_dir[size_t(i)] : -tod.sun_dir[size_t(i)];
    const float fc = std::max(tod.fog_color[size_t(i)], 0.0f);
    sp.fog_color[i] = tod.fog_linear_mode ? std::pow(fc, 2.2f) : fc;
  }
  if (!tod.is_moon) sp.moon_dir[1] = std::max(sp.moon_dir[1], 0.15f);
  sp.storm_weight = std::clamp(wrt.rain_intensity, 0.0f, 1.0f);
  const float cloud_ov = std::clamp((wrt.cloud_shadow_intensity - 0.22f) / 0.55f, 0.0f, 1.0f);
  sp.overcast_weight = std::clamp(std::max(cloud_ov, wrt.dampness), 0.0f, 1.0f);
  return sp;
}

template <typename Vec3>
void copy_vec3_w(float dst[4], const Vec3& src, float w) {
  dst[0] = src[0];
  dst[1] = src[1];
  dst[2] = src[2];
  dst[3] = w;
}

template <typename SkyUbo>
void fill_sky_cloud_and_fog_uniforms(const world::TodState& t, const CloudScrollState& scroll_st, bool sky_has_textures,
                                     SkyUbo& u) {
  copy_vec3_w(u.far_dense, t.far_dense, t.far_thin_intensity);
  copy_vec3_w(u.far_thin, t.far_thin, t.far_alpha_power);
  u.far_params[0] = t.far_centre_alpha;
  u.far_params[1] = t.far_edge_alpha;
  u.far_params[2] = t.far_coverage;
  u.far_params[3] = t.far_back_coverage;
  copy_vec3_w(u.far_back_dense, t.far_back_dense, t.far_back_centre_alpha);
  copy_vec3_w(u.far_back_thin, t.far_back_thin, t.far_back_edge_alpha);
  u.far_scroll[0] = float(scroll_st.far_front_u);
  u.far_scroll[1] = float(scroll_st.far_front_v);
  u.far_scroll[2] = float(scroll_st.far_back_u);
  u.far_scroll[3] = float(scroll_st.far_back_v);

  copy_vec3_w(u.close_top_col, t.close_top_color, t.close_top_power);
  copy_vec3_w(u.close_bot_col, t.close_bottom_color, t.close_bottom_power);
  copy_vec3_w(u.close_back_col, t.close_back_color, t.close_back_power);
  copy_vec3_w(u.close_dense_col, t.close_dense_color, t.close_dense_intensity);
  copy_vec3_w(u.close_thin_col, t.close_thin_color, t.close_thin_intensity);
  u.close_intens[0] = t.close_back_intensity;
  u.close_intens[1] = t.close_top_intensity;
  u.close_intens[2] = t.close_bottom_intensity;
  u.close_intens[3] = t.close_alpha_curve;
  u.close_masks[0] = t.close_top_mask_power;
  u.close_masks[1] = t.close_bottom_mask_power;
  u.close_masks[2] = t.close_top_alpha;
  u.close_masks[3] = t.close_bottom_alpha;
  u.close_layers[0] = t.close_front_alpha;
  u.close_layers[1] = t.close_back_alpha;
  u.close_layers[2] = float(scroll_st.close_front_rev);
  u.close_layers[3] = float(scroll_st.close_back_rev);
  copy_vec3_w(u.close_back_dense_col, t.close_back_dense_color, 1.0f);
  copy_vec3_w(u.close_back_thin_col, t.close_back_thin_color, t.close_back_bottom_intensity);
  copy_vec3_w(u.close_back_bot_col, t.close_back_bottom_color, t.close_back_bottom_power);

  constexpr float kHorizonRefDist = 10000.0f;
  const float sky_fog_start = std::clamp(t.fog_sky_height_fade_start / kHorizonRefDist, 0.0f, 0.20f);
  const float sky_fog_end = std::clamp(t.fog_sky_height_fade_end / kHorizonRefDist, sky_fog_start + 0.08f, 0.40f);
  const float fog_dens_rate = std::max(t.fog_density, 0.0f) * 0.01f;
  const float sky_fog_dens =
      std::clamp(1.0f - std::exp2(-std::max(kHorizonRefDist - t.fog_start, 0.0f) * fog_dens_rate), 0.0f, 1.0f);
  copy_vec3_w(u.fog_color, t.fog_color, sky_fog_start);
  copy_vec3_w(u.fog_scatter, t.fog_sun_scatter_color, t.fog_sun_scatter_power);
  u.fog_sky[0] = sky_fog_end;
  u.fog_sky[1] = sky_fog_dens;
  u.fog_sky[2] = sky_has_textures ? 1.0f : 0.0f;
  u.fog_sky[3] = t.star_fade;
  u.close_back_curves[0] = t.close_back_back_power;
  u.close_back_curves[1] = t.close_back_back_intensity;
  u.close_back_curves[2] = t.close_back_top_power;
  u.close_back_curves[3] = t.close_back_top_intensity;
  u.fog_scatter_range[0] = t.fog_sun_scatter_start;
  u.fog_scatter_range[1] = std::max(t.fog_sun_scatter_rampup, 1.0f);
  u.fog_scatter_range[2] = 0.0f;
  u.fog_scatter_range[3] = 0.0f;
}

}  // namespace

void Showroom::set_tod(const world::TodState& tod, int moon_phase, float real_time_sec, float eye_game_y) {
  tod_active_ = true;
  tod_state_ = tod;
  tod_moon_phase_ = std::clamp(moon_phase, 0, 4);
  tod_real_time_ = (tod.auth_lighting_active && tod.time_gain_sec >= 0.0f) ? tod.time_gain_sec : real_time_sec;
  tod_eye_game_y_ = eye_game_y;

  std::lock_guard<std::mutex> lock(g_cloud_scroll_mutex);
  if (g_cloud_scroll.size() > 64u && g_cloud_scroll.find(this) == g_cloud_scroll.end()) {
    g_cloud_scroll.clear();
  }
  CloudScrollState& st = g_cloud_scroll[this];
  if (!st.initialized) {
    st.far_front_u = st.far_front_v = st.far_back_u = st.far_back_v = 0.0;
    st.close_front_rev = 0.5;
    st.close_back_rev = 0.0;
    st.star_angle_rad = wrap_mod(double(real_time_sec) * kStarRateRadPerSec, kTwoPi);
    st.last_real_time = real_time_sec;
    st.smooth_shadow_w = compute_target_shadow_w(tod);
    st.last_tod_sec = tod.tod_sec;
    st.shadow_init = true;
    st.pending_sky_lut_reset = true;
    st.initialized = true;
  } else {
    const double raw_dt = double(real_time_sec) - double(st.last_real_time);
    const double sim_dt = (raw_dt >= 0.0 && raw_dt <= 0.25) ? raw_dt : 0.0;
    const double dt_hours = sim_dt / 3600.0;
    st.far_front_u = wrap_mod(st.far_front_u + 9.0 * dt_hours, 5.0);
    st.far_front_v = wrap_mod(st.far_front_v + 9.0 * dt_hours, 5.0);
    st.far_back_u = wrap_mod(st.far_back_u + double(tod.far_back_speed_x) * dt_hours, 5.0);
    st.far_back_v = wrap_mod(st.far_back_v + double(tod.far_back_speed_z) * dt_hours, 5.0);
    st.close_front_rev = wrap_unit(st.close_front_rev + double(tod.close_front_revs) * dt_hours);
    st.close_back_rev = wrap_unit(st.close_back_rev + double(tod.close_back_revs) * dt_hours);
    st.star_angle_rad = wrap_mod(st.star_angle_rad + sim_dt * kStarRateRadPerSec, kTwoPi);
    st.last_real_time = real_time_sec;
    const float target_sw = compute_target_shadow_w(tod);
    const float tod_diff_raw = std::fabs(tod.tod_sec - st.last_tod_sec);
    const float tod_diff = std::min(tod_diff_raw, 86400.0f - tod_diff_raw);
    if (!st.shadow_init || tod_diff > 900.0f || sim_dt <= 0.0) {
      st.smooth_shadow_w = target_sw;
      st.shadow_init = true;
      if (tod_diff > 900.0f) st.pending_sky_lut_reset = true;
    } else {
      const float a = 1.0f - std::exp(-float(sim_dt) / 2.0f);
      st.smooth_shadow_w += (target_sw - st.smooth_shadow_w) * a;
      if (std::fabs(target_sw - st.smooth_shadow_w) < 1e-4f) st.smooth_shadow_w = target_sw;
    }
    st.last_tod_sec = tod.tod_sec;
  }
}

void Showroom::apply_tod_to_frame() {
  if (!tod_active_) {
    frame_.sun_color[3] = -1.0f;
    frame_.car_sun_color[3] = -1.0f;
    return;
  }
  const auto& t = tod_state_;
  float shadow_w = compute_target_shadow_w(t);
  {
    std::lock_guard<std::mutex> lock(g_cloud_scroll_mutex);
    if (auto it = g_cloud_scroll.find(this); it != g_cloud_scroll.end() && it->second.shadow_init) {
      shadow_w = it->second.smooth_shadow_w;
    }
  }
  copy_vec3_w(frame_.sun_color, t.sun_color, shadow_w);
  copy_vec3_w(frame_.car_sun_color, t.car_sun_color, t.ibl_direct_car);
  copy_vec3_w(frame_.sky_color, t.hl_top, t.switch_on_lights);
  copy_vec3_w(frame_.ground_color, t.hl_bottom, t.day_night_post);
  copy_vec3_w(frame_.fog_color, t.fog_color, t.fog_start);
  copy_vec3_w(frame_.fog_scatter, t.fog_sun_scatter_color, t.fog_sun_scatter_power);
  if (t.fog_linear_mode) {
    // Retail FM3 linear-clamped c241 fog sentinel (w = -1.0f; FH1/FH2 height_fade_amount is [0..1]).
    frame_.fog_params[0] = std::max(t.fog_linear_slope, 0.0f);
    frame_.fog_params[1] = std::clamp(t.fog_linear_min, 0.0f, 1.0f);
    frame_.fog_params[2] = std::clamp(t.fog_linear_max, 0.0f, 1.0f);
    frame_.fog_params[3] = -1.0f;
  } else {
    frame_.fog_params[0] = std::max(t.fog_density, 0.0f) * 0.01f;
    frame_.fog_params[1] = t.fog_height_fade_start;
    frame_.fog_params[2] = t.fog_height_fade_end;
    frame_.fog_params[3] = t.fog_height_fade_amount;
  }
  copy_vec3_w(frame_.car_light_top, t.car_hl_top, t.ibl_ambient_scale);
  copy_vec3_w(frame_.car_light_bot, t.car_hl_bottom, tod_eye_game_y_);
  copy_vec3_w(frame_.ambient_color, t.ambient_color, t.ibl_ambient_scale);
  frame_.fog_scatter_range[0] = t.fog_sun_scatter_start;
  frame_.fog_scatter_range[1] = std::max(t.fog_sun_scatter_rampup, 1.0f);
  frame_.fog_scatter_range[2] = t.auth_lighting_active ? t.lightmap_gain : t.switch_on_lights;
  frame_.fog_scatter_range[3] = t.auth_lighting_active ? t.emissive_gain : 1.0f;
  frame_.emissive_switch[0] = t.auth_lighting_active ? t.emissive_switch_thresh : t.switch_on_lights;
  frame_.emissive_switch[1] = t.auth_lighting_active ? 1.0f : 0.0f;
  frame_.emissive_switch[2] = t.auth_lighting_active ? t.road_spec_gain : 8.0f;
  frame_.emissive_switch[3] = t.auth_lighting_active ? t.road_spec_power : 20.0f;
  if (t.fog_linear_mode || t.v2_lightmap_col1[3] > 0.5f) {
    if (t.v2_lightmap_col1[3] > 0.5f) {
      copy_vec3_w(frame_.track_dark_color, t.v2_lightmap_col1, 1.0f);
    }
  }
  if (t.fog_linear_mode || t.v2_lightmap_col2[3] > 0.5f) {
    if (t.v2_lightmap_col2[3] > 0.5f) {
      copy_vec3_w(frame_.track_light_color, t.v2_lightmap_col2, 1.0f);
    }
  }
  if (t.fog_linear_mode || t.fm3_road_spec2[0] > 0.5f || t.fm3_road_spec2[1] > 0.5f) {
    std::memcpy(frame_.fm3_road_spec1, t.fm3_road_spec1.data(), sizeof(frame_.fm3_road_spec1));
    std::memcpy(frame_.fm3_road_spec2, t.fm3_road_spec2.data(), sizeof(frame_.fm3_road_spec2));
  } else {
    std::memset(frame_.fm3_road_spec1, 0, sizeof(frame_.fm3_road_spec1));
    std::memset(frame_.fm3_road_spec2, 0, sizeof(frame_.fm3_road_spec2));
  }
  if (t.fog_linear_mode || t.fm3_sky_scale[3] > 0.5f || t.fm4_car_lighting) {
    if (t.fm3_sky_scale[3] > 0.5f || t.fog_linear_mode) {
      std::memcpy(frame_.fm3_sky_params, t.fm3_sky_scale.data(), sizeof(frame_.fm3_sky_params));
    } else {
      frame_.fm3_sky_params[0] = 1.0f;
      frame_.fm3_sky_params[1] = t.time_gain_y;
      frame_.fm3_sky_params[2] = t.road_spec_gain;
      frame_.fm3_sky_params[3] = 1.0f;
    }
    if (t.fm4_car_lighting) {
      const uint32_t sky_idx = (t.fm4_skybox_index >= 1u) ? std::min(t.fm4_skybox_index, 32u) : 1u;
      frame_.fm3_sky_params[3] = 2.0f + float(sky_idx);
    }
  } else {
    std::memset(frame_.fm3_sky_params, 0, sizeof(frame_.fm3_sky_params));
  }
  if (!t.fog_linear_mode && t.switch_on_lights > 0.01f) {
    const float tx = world_transform_[12], ty = world_transform_[13], tz = world_transform_[14];
    const double car_gx =
        world_origin_[0] - double(world_transform_[0] * tx + world_transform_[1] * ty + world_transform_[2] * tz);
    const double car_gz =
        world_origin_[1] - double(world_transform_[8] * tx + world_transform_[9] * ty + world_transform_[10] * tz);
    const auto lm = world::sample_streamed_world_lightmap_rgb(car_gx, car_gz);
    const float gain = 0.45f * std::clamp(t.switch_on_lights, 0.0f, 1.0f);
    frame_.car_lightmap_color[0] = lm[0] * gain;
    frame_.car_lightmap_color[1] = lm[1] * gain;
    frame_.car_lightmap_color[2] = lm[2] * gain;
    frame_.car_lightmap_color[3] = (lm[0] > 1e-4f || lm[1] > 1e-4f || lm[2] > 1e-4f) ? 1.0f : 0.0f;
  } else {
    std::memset(frame_.car_lightmap_color, 0, sizeof(frame_.car_lightmap_color));
  }
}

void append_pgeo_shaft_sprites(std::span<const world::WorldGlow> world_glows, const float world_xform[16],
                               const float eye_render[3], float night_factor, float max_dist,
                               WorldGlowSpritePod* out_sprites, uint32_t& count, uint32_t max_sprites) {
  if (!out_sprites || night_factor <= 0.14f || count >= max_sprites) return;
  const float fade_base = std::clamp((night_factor - 0.14f) / 0.34f, 0.0f, 1.0f);
  const float max_d = std::max(max_dist, 120.0f);
  const float max_d2 = max_d * max_d;
  for (const auto& g : world_glows) {
    // Retail wide Festival stage beams (B[0] r=19 m, len=37.59 m) only; narrow < 2 m streetlamp
    // Group B records are soft bulb coronas, not downward conical beams.
    if (!g.is_shaft || g.radius < 8.0f || g.shaft_length < 4.0f || count >= max_sprites) continue;
    const float gx = g.position[0], gy = g.position[1], gz = g.position[2];
    const float px = world_xform[0] * gx + world_xform[4] * gy + world_xform[8] * gz + world_xform[12];
    const float py = world_xform[1] * gx + world_xform[5] * gy + world_xform[9] * gz + world_xform[13];
    const float pz = world_xform[2] * gx + world_xform[6] * gy + world_xform[10] * gz + world_xform[14];
    const float dx = px - eye_render[0], dy = py - eye_render[1], dz = pz - eye_render[2];
    if (dx * dx + dy * dy + dz * dz > max_d2) continue;
    const float ax =
        world_xform[0] * g.direction[0] + world_xform[4] * g.direction[1] + world_xform[8] * g.direction[2];
    const float ay =
        world_xform[1] * g.direction[0] + world_xform[5] * g.direction[1] + world_xform[9] * g.direction[2];
    const float az =
        world_xform[2] * g.direction[0] + world_xform[6] * g.direction[1] + world_xform[10] * g.direction[2];
    const float alen = std::sqrt(ax * ax + ay * ay + az * az);
    if (alen < 1e-4f) continue;
    const float inv_a = 1.0f / alen;
    WorldGlowSpritePod& s = out_sprites[count++];
    s = {};
    s.pos_radius[0] = px, s.pos_radius[1] = py, s.pos_radius[2] = pz;
    // Retail Group B wide stage beams (r=19 m): softer wider half-width matching Xenos glow cones.
    s.pos_radius[3] = std::clamp(g.radius * 0.65f, 3.0f, 12.5f);
    s.dir_inner[0] = ax * inv_a, s.dir_inner[1] = ay * inv_a, s.dir_inner[2] = az * inv_a, s.dir_inner[3] = 2.0f;
    // Soft atmospheric intensity matched to retail PS 6165e98068 additive s1 ramp under night auto-exposure.
    const float gain = 0.16f;
    s.color_outer[0] = g.color[0] * gain, s.color_outer[1] = g.color[1] * gain, s.color_outer[2] = g.color[2] * gain;
    s.color_outer[3] = std::clamp(g.shaft_length, 4.0f, 60.0f);
    s.extra[0] = -1.0f, s.extra[1] = 0.0f, s.extra[2] = max_d, s.extra[3] = fade_base;
  }
}

void Showroom::fill_sky_uniforms(const ShowroomFrame& view_frame, SkyUniforms& u) const {
  float clip[16];
  multiply(view_frame.view_projection, world_transform_, clip);
  const double a00 = clip[0], a01 = clip[4], a02 = clip[8];
  const double a10 = clip[1], a11 = clip[5], a12 = clip[9];
  const double a20 = clip[3], a21 = clip[7], a22 = clip[11];
  const double c00 = a11 * a22 - a12 * a21;
  const double c01 = -(a10 * a22 - a12 * a20);
  const double c02 = a10 * a21 - a11 * a20;
  const double det = a00 * c00 + a01 * c01 + a02 * c02;
  double inv[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  if (std::fabs(det) > 1e-12) {
    const double id = 1.0 / det;
    inv[0][0] = c00 * id;
    inv[1][0] = c01 * id;
    inv[2][0] = c02 * id;
    inv[0][1] = -(a01 * a22 - a02 * a21) * id;
    inv[1][1] = (a00 * a22 - a02 * a20) * id;
    inv[2][1] = -(a00 * a21 - a01 * a20) * id;
    inv[0][2] = (a01 * a12 - a02 * a11) * id;
    inv[1][2] = -(a00 * a12 - a02 * a10) * id;
    inv[2][2] = (a00 * a11 - a01 * a10) * id;
  }

  const auto& t = tod_state_;
  u = {};
  u.cam_fwd[0] = float(inv[0][2]);
  u.cam_fwd[1] = float(inv[1][2]);
  u.cam_fwd[2] = float(inv[2][2]);
  u.cam_right[0] = float(inv[0][0]);
  u.cam_right[1] = float(inv[1][0]);
  u.cam_right[2] = float(inv[2][0]);
  u.cam_right[3] = t.tod_sec / 86400.0f;
  u.cam_up[0] = float(-inv[0][1]);
  u.cam_up[1] = float(-inv[1][1]);
  u.cam_up[2] = float(-inv[2][1]);
  u.cam_up[3] = tod_real_time_;

  const auto& ng = r_.graphics_settings().nextgen;
  const uint32_t atmo_tier = uint32_t(uint8_t(ng.atmosphere));
  const bool is_360_open_world = !t.fog_linear_mode && !t.fm4_car_lighting;
  if (atmo_tier >= 1u && is_360_open_world) {
    float eff_sun[3]{};
    compute_xb1_solar_dir(t, compute_open_world_night_factor(t), eff_sun);
    copy_vec3_w(u.sun_dir, eff_sun, t.sky_gain);
  } else {
    copy_vec3_w(u.sun_dir, t.sun_dir, t.sky_gain);
  }
  // Retail #3951 VS: quad placed at distance c5.x=300.0 with half-extent c5.y=SunObjectSize.
  copy_vec3_w(u.sun_obj_dir, t.sun_object_dir, std::max(t.sun_object_size / 300.0f, 0.005f));
  copy_vec3_w(u.haze_dir, t.haze_dir, t.is_moon ? 1.0f : 0.0f);
  copy_vec3_w(u.atmo_top, t.atmo_top, t.atmo_color_power);
  copy_vec3_w(u.atmo_bottom, t.atmo_bottom, t.atmo_clamp_lo);
  copy_vec3_w(u.atmo_haze, t.atmo_haze_color, t.atmo_clamp_hi);
  u.atmo_haze_p[0] = t.atmo_haze_power;
  u.atmo_haze_p[1] = t.atmo_haze_intensity;
  u.atmo_haze_p[2] = t.atmo_haze_elliptical;
  u.atmo_haze_p[3] = t.atmo_haze_alpha;
  copy_vec3_w(u.sun_obj_col, t.sun_object_color, t.sun_object_alpha);

  CloudScrollState scroll_st{};
  {
    std::lock_guard<std::mutex> lock(g_cloud_scroll_mutex);
    if (auto it = g_cloud_scroll.find(this); it != g_cloud_scroll.end() && it->second.initialized) {
      scroll_st = it->second;
    }
  }
  fill_sky_cloud_and_fog_uniforms(t, scroll_st, sky_has_textures_, u);
  const uint32_t fm3_bit = (atmo_tier >= 1u && t.fog_linear_mode) ? 8u : 0u;
  if (fm3_bit != 0u) {
    // FM3 fog_color/fog_scatter arrive in FM3 gamma space; linearize for physical sky horizon & aerial blends.
    for (int i = 0; i < 3; ++i) {
      u.fog_color[i] = std::pow(std::max(u.fog_color[i], 0.0f), 2.2f);
      u.fog_scatter[i] = std::pow(std::max(u.fog_scatter[i], 0.0f), 2.2f);
    }
  }
  u.fog_scatter_range[2] = float(atmo_tier | fm3_bit);
  u.fog_scatter_range[3] = (ng.atmosphere >= modern::AtmosphereQuality::kFull)
                               ? modern::query_nextgen_weather_for(this).rainbow_intensity
                               : 0.0f;
}

void Showroom::record_sky_before(VkCommandBuffer cmd) {
  if (!sky_ubo_.ready()) return;
  SkyUniforms u{};
  fill_sky_uniforms(frame_, u);
  const uint32_t base_slot = r_.frame_slot() * 2u;
  const bool need_stars = (star_count_ > 0 && tod_state_.star_fade > 0.005f);
  const uint32_t pass_count = need_stars ? 2u : 1u;
  for (uint32_t m = 0; m < pass_count; ++m) {
    u.cam_fwd[3] = need_stars ? float(m) : 2.0f;
    std::memcpy(sky_ubo_.ptr(base_slot + m), &u, sizeof(SkyUniforms));
  }
  const auto& ng = r_.graphics_settings().nextgen;
  const NextGenWeatherRuntime wrt = modern::query_nextgen_weather_for(this);
  const VkSampler sky_samp = r_.sampler_ ? r_.sampler_ : sampler_;
  bool sky_lut_reset = false;
  {
    std::lock_guard<std::mutex> lock(g_cloud_scroll_mutex);
    if (auto it = g_cloud_scroll.find(this); it != g_cloud_scroll.end() && it->second.pending_sky_lut_reset) {
      sky_lut_reset = true;
      it->second.pending_sky_lut_reset = false;
    }
  }
  const detail::Xb1SkyIntegralParams sp =
      build_xb1_sky_params(tod_state_, tod_real_time_, wrt, ng.atmosphere != modern::AtmosphereQuality::kRetail,
                           sky_lut_reset, r_.device_, r_.allocator_, r_.pipeline_cache(), sky_samp);
  (void)detail::record_xb1_sky_integral(this, cmd, sp);

  detail::Xb1RainbowFrameState rbs{};
  rbs.active = (ng.atmosphere >= modern::AtmosphereQuality::kFull) && (wrt.rainbow_intensity > 0.005f);
  rbs.intensity = rbs.active ? wrt.rainbow_intensity : 0.0f;
  for (int i = 0; i < 3; ++i) {
    rbs.cam_fwd[i] = u.cam_fwd[i];
    rbs.cam_right[i] = u.cam_right[i];
    rbs.cam_up[i] = u.cam_up[i];
    rbs.sun_dir[i] = u.sun_dir[i];
  }
  detail::set_xb1_rainbow_state(&r_, rbs);

  // Slice 3: Pre-Forward 3-Stage SSR (blob_205) + GPU Rain state handoff.
  const float rx_l =
      std::sqrt(u.cam_right[0] * u.cam_right[0] + u.cam_right[1] * u.cam_right[1] + u.cam_right[2] * u.cam_right[2]);
  const float ry_l = std::sqrt(u.cam_up[0] * u.cam_up[0] + u.cam_up[1] * u.cam_up[1] + u.cam_up[2] * u.cam_up[2]);
  detail::Xb1SsrFrameConfig scfg{};
  const bool water_ssr_on = (ng.water >= modern::WaterQuality::kEnhanced) && !hub_room_active_ && r_.post();
  scfg.active =
      (((ng.weather >= modern::WeatherQuality::kDynamicPuddles) && (wrt.rt_reflection > 0.005f)) || water_ssr_on) &&
      !hub_room_active_ && r_.post();
  scfg.proj_inv_x = (rx_l > 0.05f) ? rx_l : 1.0f;
  scfg.proj_inv_y = (ry_l > 0.05f) ? ry_l : 0.5625f;
  scfg.near_plane = std::max(r_.cam_near_, 0.10f);
  scfg.reverse_z = r_.reverse_z();
  scfg.rt_refl_mag = scfg.active ? std::max(wrt.rt_reflection, water_ssr_on ? 0.85f : 0.0f) : 0.0f;
  detail::set_xb1_ssr_config(&r_, scfg);
  const VkSampler lin_smp = r_.post_sampler_ ? r_.post_sampler_ : sky_samp;
  const VkSampler dep_smp = r_.post_depth_sampler_ ? r_.post_depth_sampler_ : sky_samp;
  const uint32_t slot = r_.frame_slot();
  const detail::Xb1SsrPrepassParams ssrp{r_.device_,
                                         r_.allocator_,
                                         r_.pipeline_cache(),
                                         lin_smp,
                                         dep_smp,
                                         r_.active_render_width(),
                                         r_.active_render_height(),
                                         slot,
                                         scfg};
  if (detail::record_xb1_ssr_prepass(&r_, cmd, ssrp)) {
    const VkImageView live_ssr = detail::query_xb1_ssr_view(&r_);
    const VkImageView live_dep = detail::query_xb1_scene_depth_view(&r_);
    const VkImageView fallback_dep = gpu_textures_.size() > 1 ? gpu_textures_[1].view : VK_NULL_HANDLE;
    const VkImageView dep_v = live_dep ? live_dep : fallback_dep;
    if (live_ssr && slot < Renderer::kFramesInFlight) {
      VkDescriptorImageInfo si{sampler_, live_ssr, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      VkDescriptorImageInfo di{dep_smp, dep_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      VkWriteDescriptorSet sw[4]{};
      uint32_t swn = 0u;
      for (VkDescriptorSet ds : {frame_sets_dip_[slot], frame_sets_fullbeam_[slot]}) {
        if (!ds) continue;
        sw[swn++] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, ds,      15u,    0u, 1u,
                     VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &si,     nullptr, nullptr};
        if (dep_v) {
          sw[swn++] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, ds,      17u,    0u, 1u,
                       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &di,     nullptr, nullptr};
        }
      }
      if (swn > 0u) vkUpdateDescriptorSets(r_.device_, swn, sw, 0u, nullptr);
    }
  }

  detail::Xb1RainFrameState rain_st{};
  const float eff_rain = wrt.rain_intensity * std::clamp(1.0f - tunnel_blend_ * 1.4f, 0.0f, 1.0f);
  rain_st.active = (ng.weather >= modern::WeatherQuality::kFull) && !hub_room_active_ && (eff_rain > 0.01f);
  rain_st.cockpit_camera = cockpit_camera_active_;
  std::memcpy(rain_st.view_proj, frame_.view_projection, sizeof(rain_st.view_proj));
  for (int i = 0; i < 3; ++i) {
    rain_st.eye_pos[i] = frame_.eye[i];
    rain_st.sun_dir[i] = u.sun_dir[i];
    rain_st.light_rgb[i] =
        tod_state_.sun_color[size_t(i)] * 0.45f + tod_state_.ambient_color[size_t(i)] * 0.75f + 0.12f;
  }
  rain_st.wind_xz[0] = 1.6f * wrt.wind_intensity;
  rain_st.wind_xz[1] = 0.9f * wrt.wind_intensity;
  rain_st.eff_rain = eff_rain;
  rain_st.emission_rate = wrt.rain_emission_rate;
  rain_st.time_sec = tod_real_time_;
  detail::set_xb1_rain_state(&r_, rain_st);
}

void Showroom::record_sky_draw(VkCommandBuffer cmd) {
  if (!sky_ready_ || !sky_ubo_.ready()) return;
  if (!sky_has_textures_ && r_.graphics_settings().nextgen.atmosphere == modern::AtmosphereQuality::kRetail) return;
  const int disc = tod_state_.is_moon ? (1 + tod_moon_phase_) : 0;
  const bool need_stars = (star_count_ > 0 && tod_state_.star_fade > 0.005f);
  const uint32_t base_slot = r_.frame_slot() * 2u;

  auto set_sky_vrs = [&]() {
    if (!r_.vrs_supported() || !vkCmdSetFragmentShadingRateKHR) return;
#if defined(__ANDROID__)
    const bool coarse_sky = true;
#else
    const bool coarse_sky = r_.graphics_settings().vrs;
#endif
    const VkExtent2D sz = coarse_sky ? VkExtent2D{2, 2} : VkExtent2D{1, 1};
    const VkFragmentShadingRateCombinerOpKHR ops[2] = {VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR,
                                                       VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR};
    vkCmdSetFragmentShadingRateKHR(cmd, &sz, ops);
  };

  const uint32_t dyn_off0 = uint32_t(sky_ubo_.offset(base_slot + 0u));
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sky_pipe_base_);
  set_sky_vrs();
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sky_pipe_layout_, 0, 1, &sky_sets_[disc], 1, &dyn_off0);
  vkCmdDraw(cmd, 3, 1, 0, 0);

  if (!need_stars) {
    r_.apply_vrs(cmd);
    return;
  }

  double star_angle_rad = wrap_mod(double(tod_real_time_) * kStarRateRadPerSec, kTwoPi);
  {
    std::lock_guard<std::mutex> lock(g_cloud_scroll_mutex);
    if (auto it = g_cloud_scroll.find(this); it != g_cloud_scroll.end() && it->second.initialized) {
      star_angle_rad = it->second.star_angle_rad;
    }
  }
  struct {
    float view_proj_rot[16];
    float params[4];
    float viewport_inv[4];
  } spc{};
  static_assert(sizeof(spc) == 96);
  multiply(frame_.view_projection, world_transform_, spc.view_proj_rot);
  spc.params[0] = 0.25f;
  spc.params[1] = 0.97f;
  spc.params[2] = 7.0f;
  spc.params[3] = tod_state_.star_fade;
  spc.viewport_inv[0] = 1.0f / float(std::max(1u, r_.render_width()));
  spc.viewport_inv[1] = 1.0f / float(std::max(1u, r_.render_height()));
  spc.viewport_inv[2] = float(star_angle_rad);
  spc.viewport_inv[3] = 1.0f;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, stars_pipe_);
  vkCmdPushConstants(cmd, stars_pipe_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(spc), &spc);
  VkDeviceSize zero = 0;
  vkCmdBindVertexBuffers(cmd, 0, 1, &star_vertices_.buffer, &zero);
  vkCmdDraw(cmd, 6, star_count_, 0, 0);

  const uint32_t dyn_off1 = uint32_t(sky_ubo_.offset(base_slot + 1u));
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sky_pipe_layers_);
  set_sky_vrs();
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sky_pipe_layout_, 0, 1, &sky_sets_[disc], 1, &dyn_off1);
  vkCmdDraw(cmd, 3, 1, 0, 0);
  r_.apply_vrs(cmd);
}

}  // namespace carview
