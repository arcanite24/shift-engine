// FM4 guest-authoritative lighting, exponential-2 fog, discrete Multi-TOD selection,
// per-ribbon L1 SH irradiance, and Homespace HDRI LogLuv sky decoding.
#include "forzatech_auth_lighting_fm4.h"

#include <algorithm>
#include <cmath>

#include "world/fm4_circuit_manifest.h"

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

void seed_tod_from_fm4_track(const world::SkyLightingSample& sky, const world::CircuitTrackLighting* track_lighting,
                             world::TodState& tod) {
  tod = world::TodState{};
  tod.sun_dir = sky.sun_direction;
  tod.sun_object_dir = sky.sun_direction;
  tod.haze_dir = sky.sun_direction;
  tod.sun_color = sky.sun_rgb;
  tod.car_sun_color = sky.sun_rgb;
  tod.ambient_color = sky.ambient_rgb;
  tod.hl_top = sky.sh_top_rgb;
  tod.hl_bottom = sky.sh_bottom_rgb;
  tod.car_hl_top = sky.sh_top_rgb;
  tod.car_hl_bottom = sky.sh_bottom_rgb;
  tod.atmo_top = sky.sky_top_rgb;
  tod.atmo_bottom = sky.sky_horizon_rgb;
  tod.fog_color = sky.fog_rgb;
  tod.fog_start = 150.0f;
  tod.fog_density = sky.fog_density * 100.0f;
  tod.ibl_direct_car = 1.0f;
  tod.fm4_car_lighting = true;
  if (track_lighting && track_lighting->parsed) {
    tod.fm4_skybox_index = track_lighting->skybox_index;
    if (track_lighting->has_ibl_settings && std::isfinite(track_lighting->ibl_ambient_scale) &&
        track_lighting->ibl_ambient_scale > 0.05f) {
      tod.ibl_ambient_scale = std::clamp(track_lighting->ibl_ambient_scale, 0.25f, 3.0f);
    }
    for (int k = 0; k < 3; ++k) {
      const float sc = track_lighting->shadow_color_rgb[size_t(k)];
      tod.shadow_color[size_t(k)] = std::isfinite(sc) ? std::clamp(sc, 0.0f, 1.0f) : 0.35f;
    }
    tod.cube_far_distance = std::isfinite(track_lighting->cubemap_far_distance)
                                ? std::clamp(track_lighting->cubemap_far_distance, 120.0f, 750.0f)
                                : 750.0f;
    tod.cube_sky_saturation = 1.0f;
  }
}

}  // namespace

bool apply_fm4_guest_auth_lighting(const ShiftAuthLightingState& src, const world::SkyLightingSample& sky,
                                   const world::CircuitTrackLighting* track_lighting, world::TodState& tod) {
  seed_tod_from_fm4_track(sky, track_lighting, tod);

  if (src.valid == 0u || !finite3(src.sun_dir) || !finite3(src.sun_color) || !finite3(src.amb_color) ||
      !finite3(src.sky_color) || !finite3(src.ground_color) || !std::isfinite(src.fog_consts[0]) ||
      !std::isfinite(src.fog_consts[3]) || !finite3(src.fog_color) || !finite3(src.emissive_switch)) {
    tod.auth_lighting_active = false;
    return false;
  }
  const float slen =
      std::sqrt(src.sun_dir[0] * src.sun_dir[0] + src.sun_dir[1] * src.sun_dir[1] + src.sun_dir[2] * src.sun_dir[2]);
  if (slen < 0.5f || slen > 1.5f || src.fog_consts[3] < 0.0f || !rgb_in_range(src.sun_color) ||
      !rgb_in_range(src.amb_color) || !rgb_in_range(src.sky_color) || !rgb_in_range(src.ground_color) ||
      !rgb_in_range(src.fog_color)) {
    tod.auth_lighting_active = false;
    return false;
  }

  const float inv_s = 1.0f / slen;
  tod.sun_dir = {src.sun_dir[0] * inv_s, src.sun_dir[1] * inv_s, src.sun_dir[2] * inv_s};
  tod.shadow_light_dir = tod.sun_dir;
  tod.sun_object_dir = tod.sun_dir;
  tod.haze_dir = tod.sun_dir;
  tod.sun_color = {std::max(src.sun_color[0], 0.0f), std::max(src.sun_color[1], 0.0f),
                   std::max(src.sun_color[2], 0.0f)};
  const float car_scale = std::clamp(tod.ibl_direct_car, 0.0f, 4.0f);
  tod.car_sun_color = {tod.sun_color[0] * car_scale, tod.sun_color[1] * car_scale, tod.sun_color[2] * car_scale};
  // FM4 shaders do not populate FH1 hemispheric c196/c197; preserve TrackSettings.xml
  // <SHLighting SHTop*, SHBottom*> (seeded above) when guest c196/c197 are zero.
  const bool has_sky_c196 = (src.sky_color[0] > 1e-4f || src.sky_color[1] > 1e-4f || src.sky_color[2] > 1e-4f);
  const bool has_gnd_c197 = (src.ground_color[0] > 1e-4f || src.ground_color[1] > 1e-4f || src.ground_color[2] > 1e-4f);
  if (has_sky_c196) {
    tod.hl_top = {std::max(src.sky_color[0], 0.0f), std::max(src.sky_color[1], 0.0f), std::max(src.sky_color[2], 0.0f)};
    tod.car_hl_top = tod.hl_top;
  }
  if (has_gnd_c197) {
    tod.hl_bottom = {std::max(src.ground_color[0], 0.0f), std::max(src.ground_color[1], 0.0f),
                     std::max(src.ground_color[2], 0.0f)};
    tod.car_hl_bottom = tod.hl_bottom;
  }
  tod.ambient_color = {std::max(src.amb_color[0], 0.0f), std::max(src.amb_color[1], 0.0f),
                       std::max(src.amb_color[2], 0.0f)};

  // Verified FM4 track `.fxobj` exponential-2 fog (`FogConsts` VS c241, `FogColor` PS c242):
  //   fog = saturate(1 - exp2(-c241.w * max(dist - c241.x, 0))) -> lerp(lit, c242.rgb, fog).
  // Strictly disables FM3 linear fog mode, height fade, and FH1 sun-scatter ramp.
  tod.fog_linear_mode = false;
  tod.fog_linear_slope = 0.0f;
  tod.fog_linear_min = 0.0f;
  tod.fog_linear_max = 0.0f;
  tod.fog_start = src.fog_consts[0];
  tod.fog_density = std::max(src.fog_consts[3], 0.0f) * 100.0f;
  tod.fog_color = {std::max(src.fog_color[0], 0.0f), std::max(src.fog_color[1], 0.0f),
                   std::max(src.fog_color[2], 0.0f)};
  tod.fog_height_fade_start = 0.0f;
  tod.fog_height_fade_end = 1.0f;
  tod.fog_height_fade_amount = 0.0f;
  tod.fog_sun_scatter_start = 1.0e9f;
  tod.fog_sun_scatter_rampup = 1.0e6f;
  tod.fog_sun_scatter_power = 1.0f;
  tod.fog_sun_scatter_color = tod.fog_color;

  tod.emissive_switch_thresh = src.emissive_switch[0];
  tod.lightmap_gain = std::clamp(src.emissive_switch[1], 0.0f, 4.0f);
  tod.emissive_gain = std::max(src.emissive_switch[2], 0.0f);
  tod.switch_on_lights = std::clamp(src.emissive_switch[0], 0.0f, 1.0f);

  // PS c249 TimeGain (x = live time s, y = skyGain, w = GlobalSpecularLevel).
  tod.time_gain_sec = (std::isfinite(src.time_gain[0]) && src.time_gain[0] >= 0.0f) ? src.time_gain[0] : -1.0f;
  tod.time_gain_y = (std::isfinite(src.time_gain[1]) && src.time_gain[1] >= 0.0f) ? src.time_gain[1] : 0.0f;
  tod.road_spec_gain = (std::isfinite(src.time_gain[3]) && src.time_gain[3] >= 0.0f) ? src.time_gain[3] : 8.0f;
  tod.road_spec_power = (std::isfinite(src.sun_color[3]) && src.sun_color[3] >= 1.0f) ? src.sun_color[3] : 20.0f;

  // PS c247/c248 V2LightmapColor1 (DarkColor) / V2LightmapColor2 (LightColor).
  if (finite3(src.v2_lightmap_col1) && rgb_in_range(src.v2_lightmap_col1) &&
      (src.v2_lightmap_col1[0] > 1e-4f || src.v2_lightmap_col1[1] > 1e-4f || src.v2_lightmap_col1[2] > 1e-4f ||
       src.v2_lightmap_col1[3] > 0.5f)) {
    tod.v2_lightmap_col1 = {std::max(src.v2_lightmap_col1[0], 0.0f), std::max(src.v2_lightmap_col1[1], 0.0f),
                            std::max(src.v2_lightmap_col1[2], 0.0f), 1.0f};
  }
  if (finite3(src.v2_lightmap_col2) && rgb_in_range(src.v2_lightmap_col2) &&
      (src.v2_lightmap_col2[0] > 1e-4f || src.v2_lightmap_col2[1] > 1e-4f || src.v2_lightmap_col2[2] > 1e-4f)) {
    tod.v2_lightmap_col2 = {std::max(src.v2_lightmap_col2[0], 0.0f), std::max(src.v2_lightmap_col2[1], 0.0f),
                            std::max(src.v2_lightmap_col2[2], 0.0f), 1.0f};
  }

  // PS c223/c224 RoadSpecularParams1 & RoadSpecularParams2.
  if (finite4(src.road_spec_params1) &&
      (std::fabs(src.road_spec_params1[0]) > 1e-4f || std::fabs(src.road_spec_params1[1]) > 1e-4f ||
       std::fabs(src.road_spec_params1[2]) > 1e-4f || std::fabs(src.road_spec_params1[3]) > 1e-4f)) {
    tod.fm3_road_spec1 = {src.road_spec_params1[0], src.road_spec_params1[1], src.road_spec_params1[2],
                          src.road_spec_params1[3]};
  }
  if (finite4(src.road_spec_params2) && (src.road_spec_params2[0] > 0.5f || src.road_spec_params2[1] > 0.5f)) {
    tod.fm3_road_spec2 = {src.road_spec_params2[0], src.road_spec_params2[1], src.road_spec_params2[2],
                          src.road_spec_params2[3]};
  }

  // PS c222 SkyScale (x = skyScale, y = cubeSkySaturation, z = cubeSkyScale).
  if (finite4(src.sky_scale) && (src.sky_scale[0] > 1e-4f || src.sky_scale[3] > 0.5f)) {
    tod.fm3_sky_scale = {std::max(src.sky_scale[0], 0.0f), tod.time_gain_y, tod.road_spec_gain, 1.0f};
    if (src.sky_scale[1] > 1e-4f) tod.cube_sky_saturation = std::clamp(src.sky_scale[1], 0.0f, 4.0f);
  }

  // Per-ribbon L1 `*.sh` irradiance probe (4 bands x RGB).
  if (src.has_sh_l1 != 0u && finite4(src.sh_l1_r) && finite4(src.sh_l1_g) && finite4(src.sh_l1_b)) {
    for (int k = 0; k < 4; ++k) {
      tod.auth_sh_l1[0][size_t(k)] = src.sh_l1_r[k];
      tod.auth_sh_l1[1][size_t(k)] = src.sh_l1_g[k];
      tod.auth_sh_l1[2][size_t(k)] = src.sh_l1_b[k];
    }
    tod.has_auth_sh_l1 = true;
  }

  tod.auth_lighting_active = true;
  return true;
}

Fm4TrackFogOutput eval_fm4_track_exp2_fog(const world::TodState& tod, float dist_m,
                                          const std::array<float, 3>& lit_linear) {
  Fm4TrackFogOutput out{};
  const float dens = std::max(tod.fog_density, 0.0f) * 0.01f;
  const float d_eff = std::max(dist_m - tod.fog_start, 0.0f);
  out.fog_factor = std::clamp(1.0f - std::exp2(-dens * d_eff), 0.0f, 1.0f);
  for (size_t i = 0; i < 3u; ++i) {
    const float lin = lit_linear[i] + (tod.fog_color[i] - lit_linear[i]) * out.fog_factor;
    out.final_linear[i] = lin;
    out.hdr_sqrt[i] = std::sqrt(std::fabs(lin));
  }
  return out;
}

std::array<float, 3> decode_fm4_homespace_logluv_sky(const std::array<float, 4>& logluv_rgba, float sky_scale_x) {
  // Verified retail HS_SKY_DIFF_HDRI_1 / HS_SKY_DIFF_HDRI_SHAD_1 PS[1] Christer Ericson LogLuv32 decode:
  //   Yp = exp2((tex.z * 255 + tex.w - 127) * 0.5), Zp = Yp / tex.y, Xp = Zp * tex.x,
  //   RGB = M^-1 * (Zp, Xp, Yp) * SkyScale.x.
  const float le = logluv_rgba[2] * 255.0f + logluv_rgba[3];
  const float yp = std::exp2(std::clamp((le - 127.0f) * 0.5f, -16.0f, 16.0f));
  const float zp = yp / std::max(logluv_rgba[1], 1e-4f);
  const float xp = zp * logluv_rgba[0];
  const float scale = std::max(sky_scale_x, 0.0f);
  const float r = std::max(0.3007f * zp + 6.0013f * xp - 1.3320f * yp, 0.0f) * scale;
  const float g = std::max(-1.0880f * zp - 2.7000f * xp + 3.1029f * yp, 0.0f) * scale;
  const float b = std::max(5.6268f * zp - 1.7995f * xp - 5.7720f * yp, 0.0f) * scale;
  return {r, g, b};
}

std::array<float, 4> encode_fm4_dynamic_cube_b0(const std::array<float, 3>& linear_rgb, bool b0_dynamic_cube_logluv) {
  const float r = std::max(linear_rgb[0], 0.0f);
  const float g = std::max(linear_rgb[1], 0.0f);
  const float b = std::max(linear_rgb[2], 0.0f);
  if (!b0_dynamic_cube_logluv) {
    return {r, g, b, 1.0f};
  }
  // Exact inverse M of retail Christer Ericson M^-1 from HS_SKY_DIFF_HDRI_1 PS[1].
  const float zp = std::max(0.41824f * r + 0.73177f * g + 0.29686f * b, 1e-6f);
  const float xp = std::max(0.22088f * r + 0.11379f * g + 0.01020f * b, 0.0f);
  const float yp = std::max(0.33885f * r + 0.67788f * g + 0.11297f * b, 1e-6f);
  const float u_enc = std::clamp(xp / zp, 0.0f, 1.0f);
  const float v_enc = std::clamp(yp / zp, 0.0f, 1.0f);
  const float le = std::clamp(2.0f * std::log2(yp) + 127.0f, 0.0f, 255.996f);
  const float z_hi = std::floor(le) / 255.0f;
  const float w_lo = le - std::floor(le);
  return {u_enc, v_enc, std::clamp(z_hi, 0.0f, 1.0f), std::clamp(w_lo, 0.0f, 1.0f)};
}

bool resolve_fm4_discrete_tod_assets(const shift::vfs::VirtualFileSystem& vfs, std::string_view world_name,
                                     std::string_view ribbon_name, uint32_t tod_index, Fm4DiscreteTodSelection& out) {
  out = Fm4DiscreteTodSelection{};
  out.tod_index = tod_index;
  world::WorldManifest m = world::make_fm4_circuit_manifest(world_name, ribbon_name, tod_index);
  world::resolve_circuit_track_settings_and_cubemap(vfs, m, out.lighting);
  out.track_settings_vpath = std::move(m.track_settings_vpath);
  out.cubemap_vpath = std::move(m.cubemap_vpath);
  return out.lighting.parsed || vfs.exists(out.cubemap_vpath);
}

}  // namespace shift::forzatech_render
