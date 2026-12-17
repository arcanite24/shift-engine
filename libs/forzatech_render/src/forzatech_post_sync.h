#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "render/scene_host.h"
#include "renderer.h"
#include "shift/vfs/vfs.h"
#include "world/tod.h"

namespace shift::forzatech_render {

inline void load_disc_color_luts(const shift::vfs::VirtualFileSystem& vfs, const std::string& tod_dir,
                                 carview::SceneHost& scene, bool& out_has_disc_lut) {
  out_has_disc_lut = false;
  std::vector<uint8_t> day_dds, night_dds, day_lut, night_lut;
  if (vfs.read_file(tod_dir + "/colorgradinglookup.dds", day_dds, nullptr) ||
      vfs.read_file("media/tracks/colorado/colorgradinglookup.dds", day_dds, nullptr)) {
    if (!world::parse_dds_3d_lut_rgba16(day_dds, day_lut)) day_lut.clear();
  }
  if (vfs.read_file(tod_dir + "/colorgradinglookup_night.dds", night_dds, nullptr) ||
      vfs.read_file("media/tracks/colorado/colorgradinglookup_night.dds", night_dds, nullptr)) {
    if (!world::parse_dds_3d_lut_rgba16(night_dds, night_lut)) night_lut.clear();
  }
  if (!day_lut.empty() || !night_lut.empty()) {
    scene.set_disc_color_luts(day_lut, night_lut);
    out_has_disc_lut = true;
  }
}

inline void project_sun_to_post(carview::PostSettings& ps, const std::array<float, 3>& sun_dir, const float vp[16],
                                float proj00, float proj11, bool is_moon) {
  const float slen = std::sqrt(sun_dir[0] * sun_dir[0] + sun_dir[1] * sun_dir[1] + sun_dir[2] * sun_dir[2]);
  const float sx = slen > 1e-4f ? (sun_dir[0] / slen) : 0.0f;
  const float sy = slen > 1e-4f ? (sun_dir[1] / slen) : 0.7f;
  const float sz = slen > 1e-4f ? (sun_dir[2] / slen) : 0.7f;
  float view[16]{};
  carview::motion_math::extract_view_from_vp(vp, proj00, proj11, view);
  const float vx = view[0] * sx + view[4] * sy + view[8] * sz;
  const float vy = view[1] * sx + view[5] * sy + view[9] * sz;
  const float vz = view[2] * sx + view[6] * sy + view[10] * sz;
  const float vlen = std::sqrt(vx * vx + vy * vy + vz * vz);
  if (vlen > 1e-4f) {
    ps.sun_view_dir[0] = vx / vlen;
    ps.sun_view_dir[1] = vy / vlen;
    ps.sun_view_dir[2] = vz / vlen;
  }
  const float elev = std::clamp((sy - 0.02f) / 0.16f, 0.0f, 1.0f);
  ps.sun_elev_vis = is_moon ? (elev * 0.50f) : elev;
  if (vz < -0.05f && sy > 0.01f) {
    const float inv_w = 1.0f / (-vz);
    const float ndc_x = proj00 * vx * inv_w;
    const float ndc_y = proj11 * vy * inv_w;
    ps.sun_screen_uv[0] = 0.5f + 0.5f * ndc_x;
    ps.sun_screen_uv[1] = 0.5f + 0.5f * ndc_y;
    const float edge = std::max(std::fabs(ndc_x), std::fabs(ndc_y));
    const float cone = std::clamp(1.0f - (edge - 0.85f) / 0.75f, 0.0f, 1.0f);
    ps.sun_visibility = ps.sun_elev_vis * cone;
  } else {
    ps.sun_visibility = 0.0f;
  }
}

inline void apply_post_fx_flags_and_motion_blur(const world::TrackPostConfig& pcfg, bool is_cockpit, bool is_paused,
                                                uint8_t post_fx_flags, float player_speed_mps, float dt_sec,
                                                carview::PostSettings& ps) {
  if ((post_fx_flags & 2u) != 0u) {
    ps.bloom = false;
    ps.bloom_scale = 0.0f;
  }
  const bool mb_blocked = is_paused || ((post_fx_flags & (1u | 8u | 16u)) != 0u);
  float mb = 0.0f;
  if (!mb_blocked) {
    mb = pcfg.motion_blur_strength(double(player_speed_mps));
    if (mb <= 0.005f && player_speed_mps > 18.0f) {
      mb = std::clamp((player_speed_mps - 18.0f) / 62.0f, 0.0f, 1.0f) * 0.28f;
    }
    const float fps_scale = std::clamp((1.0f / 60.0f) / std::max(dt_sec, 0.002f), 0.5f, 1.5f);
    mb = std::clamp(mb * fps_scale, 0.0f, 0.65f);
  }
  ps.motion_blur = !mb_blocked && (mb > 0.005f);
  ps.motion_blur_strength = ps.motion_blur ? mb : 0.0f;
  ps.motion_blur_directional = true;
  ps.motion_blur_center[0] = 0.5f;
  ps.motion_blur_center[1] = 0.44f;
  ps.motion_blur_car_protect = is_cockpit ? 2.2f : 5.8f;
}

inline void sync_fh1_tod_post_settings(const world::TodSystem& tod_system, const world::TodState& tod_state,
                                       const world::PostZoneBlender& zone_blender, bool has_lut, bool is_cockpit,
                                       bool is_paused, uint8_t post_fx_flags, float player_speed_mps, float dt_sec,
                                       float real_time_sec, float near_plane, const float vp[16], float proj00,
                                       float proj11, carview::PostSettings& ps) {
  const auto& pcfg = tod_system.post_config;
  const float dn = std::clamp(tod_state.day_night_post, 0.0f, 1.0f);
  ps.enabled = true;
  ps.bloom = true;
  ps.lut_enabled = has_lut;
  ps.near_plane = near_plane;
  ps.time_sec = real_time_sec;
  ps.backdrop_blur = is_paused;
  ps.dof_max_blur = is_paused ? 0.65f : 0.0f;

  for (int k = 0; k < 6; ++k) {
    ps.hable[k] = pcfg.hable_day[k] + dn * (pcfg.hable_night[k] - pcfg.hable_day[k]);
  }
  const float wd = std::max(pcfg.white_day, 0.1f);
  const float wn = std::max(pcfg.white_night, 0.1f);
  ps.white = wd + dn * (wn - wd);

  const auto& bt = zone_blender.bloom;
  const auto& cs = zone_blender.color;
  const auto& vt = zone_blender.vig_top;
  const auto& vb = zone_blender.vig_bottom;

  const float raw_sat = cs.desat_amount * tod_state.desat_amount_mult;
  const float safe_sat = (!std::isfinite(raw_sat) || raw_sat < 0.25f) ? 1.0f : raw_sat;
  ps.desaturate = std::clamp(safe_sat, 0.50f, 1.40f);
  const float lum_sum = cs.desat_luminosity[0] * tod_state.desat_luminosity_mult[0] +
                        cs.desat_luminosity[1] * tod_state.desat_luminosity_mult[1] +
                        cs.desat_luminosity[2] * tod_state.desat_luminosity_mult[2];
  constexpr float kRec709[3] = {0.2126f, 0.7152f, 0.0722f};
  for (int k = 0; k < 3; ++k) {
    const float lk = cs.desat_luminosity[k] * tod_state.desat_luminosity_mult[k];
    ps.luminance[k] = (std::isfinite(lum_sum) && lum_sum > 0.05f) ? lk : kRec709[k];
    const float bk = cs.desat_post_mod[k] * tod_state.desat_post_mod_mult[k];
    ps.balance[k] = (std::isfinite(bk) && bk > 0.05f) ? std::clamp(bk, 0.50f, 1.60f) : 1.0f;
  }
  ps.contrast = std::clamp((1.0f + cs.contrast) * tod_state.contrast_mult, 0.5f, 1.8f);
  ps.brightness = std::clamp(cs.brightness, -0.35f, 0.35f);

  ps.bloom_cutoff = std::max(0.05f, bt.cutoff * tod_state.bloom_cutoff_mult);
  ps.bloom_scale = std::max(0.0f, bt.scale * tod_state.bloom_scale_mult);
  ps.bloom_persist = std::clamp(bt.persist * tod_state.bloom_persist_mult, 0.0f, 0.70f);
  ps.bloom_lower_grad = std::max(0.0f, bt.lower_grad * tod_state.bloom_lower_grad_mult);
  ps.bloom_upper_grad = std::max(0.05f, bt.upper_grad * tod_state.bloom_upper_grad_mult);
  for (int k = 0; k < 5; ++k) ps.bloom_weights[k] = bt.weights[k];

  ps.vignette_amount = std::clamp(tod_state.vignette_amount, 0.0f, 1.0f);
  ps.paired_vignette = !tod_system.zones.vignette_templates.empty();
  constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
  const float vt_fb = std::min(vt.min_intensity, vt.max_intensity) >= 0.95f ? vt.min_intensity : 0.0f;
  const float vb_fb = std::min(vb.min_intensity, vb.max_intensity) >= 0.95f ? vb.min_intensity : 0.0f;
  ps.vig_top_opacity = std::clamp(vt.color[3] > 0.001f ? vt.color[3] : vt_fb, 0.0f, 1.0f);
  ps.vig_top_center[0] = 0.5f + vt.pos_x * 0.5f;
  ps.vig_top_center[1] = 0.5f - vt.pos_y * 0.5f;
  ps.vig_top_radius[0] = std::max(vt.scale_x, 0.005f);
  ps.vig_top_radius[1] = std::max(vt.scale_y, 0.005f);
  ps.vig_top_rot = vt.angle_deg * kDegToRad;
  ps.vig_top_feather = std::clamp(vt.power, 0.25f, 8.0f);
  ps.vig_bot_opacity = std::clamp(vb.color[3] > 0.001f ? vb.color[3] : vb_fb, 0.0f, 1.0f);
  ps.vig_bot_center[0] = 0.5f + vb.pos_x * 0.5f;
  ps.vig_bot_center[1] = 0.5f - vb.pos_y * 0.5f;
  ps.vig_bot_radius[0] = std::max(vb.scale_x, 0.005f);
  ps.vig_bot_radius[1] = std::max(vb.scale_y, 0.005f);
  ps.vig_bot_rot = vb.angle_deg * kDegToRad;
  ps.vig_bot_feather = std::clamp(vb.power, 0.25f, 8.0f);

  const float lr_int = std::clamp(tod_state.light_rays_intensity, 0.0f, 1.5f);
  const float lr_w = std::clamp(lr_int, 0.0f, 1.0f);
  const float sc_dist = std::clamp(
      (3500.0f - tod_state.fog_sun_scatter_start) / std::max(tod_state.fog_sun_scatter_rampup, 1.0f), 0.15f, 1.0f);
  for (int k = 0; k < 3; ++k) {
    ps.vig_top_color[k] = vt.color[k];
    ps.vig_bot_color[k] = vb.color[k];
    const float fog_sc =
        tod_state.fog_color[k] + (tod_state.fog_sun_scatter_color[k] - tod_state.fog_color[k]) * sc_dist;
    const float base_sc = fog_sc * 1.45f + tod_state.sun_color[k] * 0.45f;
    ps.sun_scatter_color[k] = std::clamp(base_sc * (1.0f - lr_w) + tod_state.light_rays_color[k] * lr_w, 0.05f, 2.0f);
  }
  project_sun_to_post(ps, tod_state.sun_dir, vp, proj00, proj11, tod_state.is_moon);
  ps.god_rays = (lr_int > 0.01f);
  ps.god_ray_strength = 0.68f * lr_int;
  // Retail FH1 Colorado has no synthetic screen-space lens flare pass.
  ps.lens_flare = false;
  ps.lens_flare_strength = 0.0f;

  ps.auto_exposure = true;
  const float* keys = is_cockpit ? pcfg.cockpit_keys : pcfg.exterior_keys;
  const float* evs = is_cockpit ? pcfg.cockpit_ev : pcfg.exterior_ev;
  const float ev_min = std::min(pcfg.exposure_min, pcfg.exposure_max);
  const float ev_max = std::max(pcfg.exposure_min, pcfg.exposure_max);
  const float filmic_ev = pcfg.filmic_exposure + dn * (pcfg.filmic_exposure_night - pcfg.filmic_exposure);
  ps.exposure = std::clamp(filmic_ev + cs.exposure_bias, ev_min, ev_max);
  for (int k = 0; k < 4; ++k) {
    ps.exp_keys[k] = keys[k];
    ps.exp_ev[k] = std::clamp(evs[k] + ps.exposure, ev_min, ev_max) - ps.exposure;
  }
  ps.adapt_alpha = pcfg.adaptation_alpha(dt_sec);
  apply_post_fx_flags_and_motion_blur(pcfg, is_cockpit, is_paused, post_fx_flags, player_speed_mps, dt_sec, ps);
}

}  // namespace shift::forzatech_render
