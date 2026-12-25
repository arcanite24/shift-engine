// Guest-authoritative lighting, atmospheric fog, and emissive-threshold ingestion.
#include "forzatech_auth_lighting.h"

#include <algorithm>
#include <cmath>

namespace shift::forzatech_render {
namespace {

bool finite3(const float v[3]) {
  return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}
bool finite4(const float v[4]) {
  return finite3(v) && std::isfinite(v[3]);
}
bool rgb_in_range(const float v[3]) {
  return v[0] >= -0.01f && v[0] <= 100.0f && v[1] >= -0.01f && v[1] <= 100.0f && v[2] >= -0.01f && v[2] <= 100.0f;
}

}  // namespace

bool apply_guest_auth_lighting(const ShiftAuthLightingState& src, world::TodState& tod) {
  if (src.valid == 0u || !finite3(src.sun_dir) || !finite3(src.sun_color) || !finite3(src.amb_color) ||
      !finite3(src.sky_color) || !finite3(src.ground_color) || !std::isfinite(src.fog_consts[0]) ||
      !std::isfinite(src.fog_consts[3]) || !finite4(src.fog_color) || !finite4(src.fog_consts2) ||
      !finite4(src.fog_color2) || !finite3(src.emissive_switch)) {
    tod.auth_lighting_active = false;
    return false;
  }
  const float slen =
      std::sqrt(src.sun_dir[0] * src.sun_dir[0] + src.sun_dir[1] * src.sun_dir[1] + src.sun_dir[2] * src.sun_dir[2]);
  if (slen < 0.5f || slen > 1.5f || src.fog_consts[3] < 0.0f || src.fog_consts2[1] <= src.fog_consts2[0] ||
      src.fog_color2[3] < 1.0f || !rgb_in_range(src.sun_color) || !rgb_in_range(src.amb_color) ||
      !rgb_in_range(src.sky_color) || !rgb_in_range(src.ground_color) || !rgb_in_range(src.fog_color) ||
      !rgb_in_range(src.fog_color2)) {
    tod.auth_lighting_active = false;
    return false;
  }

  const float inv_s = 1.0f / slen;
  tod.sun_dir = {src.sun_dir[0] * inv_s, src.sun_dir[1] * inv_s, src.sun_dir[2] * inv_s};
  tod.shadow_light_dir = tod.sun_dir;
  tod.sun_color = {std::max(src.sun_color[0], 0.0f), std::max(src.sun_color[1], 0.0f),
                   std::max(src.sun_color[2], 0.0f)};
  const float car_scale = std::clamp(tod.ibl_direct_car, 0.0f, 4.0f);
  tod.car_sun_color = {tod.sun_color[0] * car_scale, tod.sun_color[1] * car_scale, tod.sun_color[2] * car_scale};
  tod.hl_top = {std::max(src.sky_color[0], 0.0f), std::max(src.sky_color[1], 0.0f), std::max(src.sky_color[2], 0.0f)};
  tod.hl_bottom = {std::max(src.ground_color[0], 0.0f), std::max(src.ground_color[1], 0.0f),
                   std::max(src.ground_color[2], 0.0f)};
  tod.ambient_color = {std::max(src.amb_color[0], 0.0f), std::max(src.amb_color[1], 0.0f),
                       std::max(src.amb_color[2], 0.0f)};

  // VS c241: x = FogStartDistance, w = FogDensity * zone_density * 0.01 (round-trips via * 0.01 in GPU UBO).
  tod.fog_start = src.fog_consts[0];
  tod.fog_density = std::max(src.fog_consts[3], 0.0f) * 100.0f;
  // VS/PS c242: rgb = FogColour, w = FogSunScatterStartDistance.
  tod.fog_color = {std::max(src.fog_color[0], 0.0f), std::max(src.fog_color[1], 0.0f),
                   std::max(src.fog_color[2], 0.0f)};
  tod.fog_sun_scatter_start = std::max(src.fog_color[3], 0.0f);
  // VS c214: (FogHeightFadeStart, FogHeightFadeEnd, FogHeightFadeAmount, FogSunScatterPower).
  tod.fog_height_fade_start = src.fog_consts2[0];
  tod.fog_height_fade_end = src.fog_consts2[1];
  tod.fog_height_fade_amount = std::clamp(src.fog_consts2[2], 0.0f, 1.0f);
  tod.fog_sun_scatter_power = std::max(src.fog_consts2[3], 0.5f);
  // VS c215: rgb = FogSunScatterColour, w = FogSunScatterRampupDistance.
  tod.fog_sun_scatter_color = {std::max(src.fog_color2[0], 0.0f), std::max(src.fog_color2[1], 0.0f),
                               std::max(src.fog_color2[2], 0.0f)};
  tod.fog_sun_scatter_rampup = std::max(src.fog_color2[3], 1.0f);

  // VS/PS c213: x = SwitchOnLights [-1..1] (-1 in full daylight, smooth 0..1 ramp across dusk/dawn),
  // y = clamp((x - 0.75) * 4, 0, 1) * lm_scale (late-dusk Light_Map gain), z = EmissiveMap scale.
  // Drive switch_on_lights from c213.x (not the 4x-compressed late-dusk c213.y cliff) so car ambient,
  // headlights, and sky/reflection transitions track the smooth retail SwitchOnLights curve.
  tod.emissive_switch_thresh = src.emissive_switch[0];
  tod.lightmap_gain = std::clamp(src.emissive_switch[1], 0.0f, 4.0f);
  tod.emissive_gain = std::max(src.emissive_switch[2], 0.0f);
  tod.switch_on_lights = std::clamp(src.emissive_switch[0], 0.0f, 1.0f);
  tod.time_gain_sec = (std::isfinite(src.time_gain[0]) && src.time_gain[0] >= 0.0f) ? src.time_gain[0] : -1.0f;
  tod.road_spec_gain = (std::isfinite(src.time_gain[3]) && src.time_gain[3] >= 0.0f) ? src.time_gain[3] : 8.0f;
  tod.road_spec_power = (std::isfinite(src.sun_color[3]) && src.sun_color[3] >= 1.0f) ? src.sun_color[3] : 20.0f;
  tod.auth_lighting_active = true;
  return true;
}

RetailWorldFogResult eval_retail_world_fog(const world::TodState& tod, float dist_m, float world_y_m,
                                           float view_dot_sun) {
  RetailWorldFogResult out{};
  const float fog_dens = std::max(tod.fog_density, 0.0f) * 0.01f;
  const float t_dist = std::exp2(-std::max(dist_m - tod.fog_start, 0.0f) * fog_dens);
  const float fog_dist = 1.0f - t_dist;
  const float h_span = std::max(tod.fog_height_fade_end - tod.fog_height_fade_start, 1.0f);
  const float h_u = std::clamp((world_y_m - tod.fog_height_fade_start) / h_span, 0.0f, 1.0f);
  const float h_smooth = h_u * h_u * (3.0f - 2.0f * h_u);
  const float fog_amt = std::clamp(fog_dist * (1.0f - h_smooth * tod.fog_height_fade_amount), 0.0f, 1.0f);

  const float sc_ramp = std::max(tod.fog_sun_scatter_rampup, 1.0f);
  const float sc_dist = std::clamp((dist_m - tod.fog_sun_scatter_start) / sc_ramp, 0.0f, 1.0f);
  const float sc_ang = std::pow(std::clamp(view_dot_sun, 0.0f, 1.0f), std::max(tod.fog_sun_scatter_power, 1.0f));
  const float sc_t = sc_dist * sc_ang;
  out.transmittance = 1.0f - fog_amt;
  out.scatter_dist_factor = sc_dist;
  for (int i = 0; i < 3; ++i) {
    out.fog_rgb[i] = tod.fog_color[i] + (tod.fog_sun_scatter_color[i] - tod.fog_color[i]) * sc_t;
  }
  return out;
}

LightingShaderAudit audit_world_lighting_shader_source(std::string_view world_frag_src,
                                                       std::string_view showroom_frag_src) {
  if (world_frag_src.find("kPostGrade") != std::string_view::npos) {
    return {false, "world_frag.glsl retains non-retail kPostGrade"};
  }
  if (world_frag_src.find("sky_grade") != std::string_view::npos) {
    return {false, "world_frag.glsl retains non-retail sky_grade"};
  }
  if (world_frag_src.find("d / 10000.0") != std::string_view::npos) {
    return {false, "world_frag.glsl uses hardcoded d / 10000.0 instead of fog_scatter_range"};
  }
  if (world_frag_src.find("fog_scatter_range") == std::string_view::npos) {
    return {false, "world_frag.glsl missing fog_scatter_range"};
  }
  if (world_frag_src.find("emissive_switch") == std::string_view::npos) {
    return {false, "world_frag.glsl missing emissive_switch"};
  }
  if (showroom_frag_src.find("d / 10000.0") != std::string_view::npos) {
    return {false, "showroom_frag.glsl uses hardcoded d / 10000.0 instead of fog_scatter_range"};
  }
  if (showroom_frag_src.find("min_aerial") != std::string_view::npos) {
    return {false, "showroom_frag.glsl retains non-retail min_aerial fog floor"};
  }
  if (showroom_frag_src.find("fog_scatter_range") == std::string_view::npos) {
    return {false, "showroom_frag.glsl missing fog_scatter_range"};
  }
  return {true, {}};
}

}  // namespace shift::forzatech_render
