#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "forzatech_transition_smoothing.h"
#include "render/scene_host.h"
#include "renderer.h"
#include "shift/vfs/vfs.h"
#include "world/tod.h"

namespace shift::forzatech_render {

inline void load_disc_color_luts(const shift::vfs::VirtualFileSystem& vfs, const std::string& tod_dir,
                                 const std::string& default_world, carview::SceneHost& scene, bool& out_has_disc_lut) {
  out_has_disc_lut = false;
  const std::string fb_dir = "media/tracks/" + (default_world.empty() ? std::string("colorado") : default_world);
  std::vector<uint8_t> day_dds, night_dds, day_lut, night_lut;
  if (vfs.read_file(tod_dir + "/colorgradinglookup.dds", day_dds, nullptr) ||
      vfs.read_file(fb_dir + "/colorgradinglookup.dds", day_dds, nullptr)) {
    if (!world::parse_dds_3d_lut_rgba16(day_dds, day_lut)) day_lut.clear();
  }
  if (vfs.read_file(tod_dir + "/colorgradinglookup_night.dds", night_dds, nullptr) ||
      vfs.read_file(fb_dir + "/colorgradinglookup_night.dds", night_dds, nullptr)) {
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
  // Retail LightRays: purely forward-dot angle weight (NO screen-edge cone cutoff),
  // allowing off-screen sunset sun discs to still cast crepuscular rays and keeping depth_resolved_ active.
  if (vz < -0.02f) {
    const float inv_w = 1.0f / (-vz);
    const float ndc_x = proj00 * vx * inv_w;
    const float ndc_y = proj11 * vy * inv_w;
    ps.sun_screen_uv[0] = 0.5f + 0.5f * ndc_x;
    ps.sun_screen_uv[1] = 0.5f + 0.5f * ndc_y;
    const float fwd_dot = std::clamp(-vz / std::max(vlen, 1e-4f), 0.0f, 1.0f);
    ps.sun_visibility = fwd_dot;
  } else {
    ps.sun_visibility = 0.0f;
  }
}

inline void apply_post_fx_flags_and_motion_blur(const world::TrackPostConfig& pcfg, bool is_cockpit, bool is_paused,
                                                bool is_rewinding, bool is_showroom, bool is_photo_mode,
                                                uint8_t post_fx_flags, float player_speed_mps, float shutter_scale,
                                                carview::PostSettings& ps) {
  if ((post_fx_flags & 2u) != 0u) {
    ps.bloom = false;
    ps.bloom_scale = 0.0f;
  }
  const bool dof_disabled = (post_fx_flags & 4u) != 0u;
  if (is_paused) {
    ps.backdrop_blur = true;
    ps.dof = false;
    ps.dof_max_blur = 0.65f;
  } else if (!dof_disabled && pcfg.dof_focal_max_blur > 0.01f && (is_photo_mode || is_showroom)) {
    ps.backdrop_blur = false;
    ps.dof = true;
    ps.dof_focal_distance = std::clamp(pcfg.dof_focal_distance, 1.0f, 120.0f);
    ps.dof_focal_range = std::clamp(pcfg.dof_focal_length > 0.1f ? pcfg.dof_focal_length * 0.25f : 12.0f, 2.0f, 80.0f);
    ps.dof_max_blur = std::clamp(pcfg.dof_focal_max_blur * 0.20f, 0.05f, 0.75f);
  } else {
    ps.backdrop_blur = false;
    ps.dof = false;
    ps.dof_max_blur = 0.0f;
  }
  const bool mb_blocked =
      is_paused || is_rewinding || is_showroom || ((post_fx_flags & (1u | 8u | 16u)) != 0u) || shutter_scale <= 0.0f;
  float mb = 0.0f;
  if (!mb_blocked) {
    mb = (pcfg.motion_blur_amount > 0.005f) ? pcfg.motion_blur_amount : 0.50f;
    mb = std::clamp(mb * shutter_scale, 0.0f, 4.0f);
  }
  ps.motion_blur = !mb_blocked && (mb > 0.005f);
  ps.motion_blur_strength = ps.motion_blur ? mb : 0.0f;
  ps.motion_blur_directional = !is_photo_mode;
  ps.motion_blur_center[0] = 0.5f;
  ps.motion_blur_center[1] = 0.44f;
  ps.motion_blur_car_protect = is_cockpit ? 2.2f : 8.4f;
}

inline void sync_fh1_tod_post_settings(const world::TodSystem& tod_system, const world::TodState& tod_state,
                                       const world::PostZoneBlender& zone_blender, bool has_lut, bool is_cockpit,
                                       float cockpit_exp_blend, bool is_paused, bool is_rewinding, bool is_showroom,
                                       bool is_photo_mode, uint8_t post_fx_flags, float player_speed_mps, float dt_sec,
                                       float shutter_scale, float real_time_sec, float near_plane, const float vp[16],
                                       float proj00, float proj11, carview::PostSettings& ps,
                                       uint32_t camera_mode = 0u) {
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
  // Retail post setup multiplies BloomPersist by 59.999996f (~60.0f) before BloomPersistMultiplier.
  ps.bloom_persist = std::clamp(bt.persist * 60.0f * tod_state.bloom_persist_mult, 0.0f, 0.95f);
  ps.bloom_lower_grad = std::max(0.0f, bt.lower_grad * tod_state.bloom_lower_grad_mult);
  ps.bloom_upper_grad = std::max(0.05f, bt.upper_grad * tod_state.bloom_upper_grad_mult);
  for (int k = 0; k < 5; ++k) ps.bloom_weights[k] = bt.weights[k];

  ps.vignette_amount = std::clamp(tod_state.vignette_amount, 0.0f, 1.0f);
  ps.paired_vignette = !tod_system.zones.vignette_templates.empty();
  constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
  // Retail FH1 overwrites vignette alpha each frame with blended MinIntensity * VignetteAmount *
  // (camera_mode == cockpit ? 0 : 1), ignoring XML ColorA/MaxIntensity so zone blends stay C1-smooth.
  const float cam_vig_scale = is_cockpit ? 0.0f : 1.0f;
  ps.vig_top_opacity = std::clamp(vt.min_intensity * cam_vig_scale, 0.0f, 1.0f);
  ps.vig_top_center[0] = vt.pos_x;
  ps.vig_top_center[1] = vt.pos_y;
  ps.vig_top_radius[0] = std::max(vt.scale_x, 0.005f);
  ps.vig_top_radius[1] = std::max(vt.scale_y, 0.005f);
  ps.vig_top_rot = vt.angle_deg * kDegToRad;
  ps.vig_top_feather = std::clamp(vt.power, 0.25f, 8.0f);
  ps.vig_bot_opacity = std::clamp(vb.min_intensity * cam_vig_scale, 0.0f, 1.0f);
  ps.vig_bot_center[0] = vb.pos_x;
  ps.vig_bot_center[1] = vb.pos_y;
  ps.vig_bot_radius[0] = std::max(vb.scale_x, 0.005f);
  ps.vig_bot_radius[1] = std::max(vb.scale_y, 0.005f);
  ps.vig_bot_rot = vb.angle_deg * kDegToRad;
  ps.vig_bot_feather = std::clamp(vb.power, 0.25f, 8.0f);

  const float lr_int = std::clamp(tod_state.light_rays_intensity, 0.0f, 1.5f);
  for (int k = 0; k < 3; ++k) {
    ps.vig_top_color[k] = vt.color[k];
    ps.vig_bot_color[k] = vb.color[k];
    // Retail #3926 LightRays c32.xyz = pure LightRaysColour (no synthetic fog/sun mix).
    ps.sun_scatter_color[k] = std::max(tod_state.light_rays_color[k], 0.0f);
  }
  // Project SunObjectPos (16.5 deg at 17:40), not directional SunPos (24.3 deg).
  project_sun_to_post(ps, tod_state.sun_object_dir, vp, proj00, proj11, tod_state.is_moon);
  ps.god_rays = (lr_int > 0.005f);
  // Retail R4 #5645 LightRays c33.y = 0.63736 == LightRaysIntensity(0.75) * fwd_dot(0.851) (no extra 0.5x halving).
  ps.god_ray_strength = lr_int;
  // Retail FH1 Colorado has no synthetic screen-space lens flare pass.
  ps.lens_flare = false;
  ps.lens_flare_strength = 0.0f;

  ps.auto_exposure = true;
  const float cb = std::clamp(cockpit_exp_blend, 0.0f, 1.0f);
  const float ev_min = std::min(pcfg.exposure_min, pcfg.exposure_max);
  const float ev_max = std::max(pcfg.exposure_min, pcfg.exposure_max);
  const float filmic_ev = pcfg.filmic_exposure + dn * (pcfg.filmic_exposure_night - pcfg.filmic_exposure);
  ps.exposure = std::clamp(filmic_ev + cs.exposure_bias, ev_min, ev_max);
  const float* ext_keys = pcfg.exterior_keys;
  const float* ext_ev = pcfg.exterior_ev;
  if (camera_mode == 4u && pcfg.has_bumper_exposure) {
    ext_keys = pcfg.bumper_keys;
    ext_ev = pcfg.bumper_ev;
  } else if (camera_mode == 3u && pcfg.has_hood_exposure) {
    ext_keys = pcfg.hood_keys;
    ext_ev = pcfg.hood_ev;
  }
  for (int k = 0; k < 4; ++k) {
    const float key_k = ext_keys[k] + cb * (pcfg.cockpit_keys[k] - ext_keys[k]);
    const float ev_k = ext_ev[k] + cb * (pcfg.cockpit_ev[k] - ext_ev[k]);
    ps.exp_keys[k] = key_k;
    ps.exp_ev[k] = std::clamp(ev_k + ps.exposure, ev_min, ev_max) - ps.exposure;
  }
  ps.adapt_alpha = is_paused ? 0.0f : pcfg.adaptation_alpha(dt_sec);
  apply_post_fx_flags_and_motion_blur(pcfg, is_cockpit, is_paused, is_rewinding, is_showroom, is_photo_mode,
                                      post_fx_flags, player_speed_mps, shutter_scale, ps);
}

inline void apply_circuit_filmic_post(const world::CircuitTrackLighting& tl, float sky_exposure,
                                      carview::PostSettings& ps, bool is_fm3_gamma_space = false,
                                      bool is_cockpit = false) {
  static constexpr std::array<float, 6> kCircuitHable{0.151f, 0.038f, 0.566f, 0.210f, 0.003f, 0.141f};
  for (size_t k = 0; k < 6u; ++k) ps.hable[k] = kCircuitHable[k];
  ps.white = 1.50f;
  ps.auto_exposure = false;
  ps.output_no_gamma_sqrt = is_fm3_gamma_space;
  // Retail FM3/FM4 bloom threshold: zero below bloomCutoff, linear above (default bloom_lower_grad=1.0
  // would bypass bloomCutoff completely and add a uniform +20% full-screen washout on UITrack).
  ps.bloom_lower_grad = 0.0f;
  ps.bloom_upper_grad = 1.0f;
  if (is_fm3_gamma_space) {
    // Retail FM3 ToneMap VS (shader_39261B9EDF0BA567) + PS (shader_8F98F16E32A856BA):
    // adapts white/black/gamma between DarkCurve and LightCurve across TrackLumLimits / TrackCockpitLumLimits.
    const float wp_light = (tl.parsed && std::isfinite(tl.tone_map_white_point) && tl.tone_map_white_point > 1.0f)
                               ? std::clamp(tl.tone_map_white_point, 128.0f, 1020.0f)
                               : 255.0f;
    const float wp_dark =
        (tl.parsed && std::isfinite(tl.tone_map_dark_white_point) && tl.tone_map_dark_white_point > 1.0f)
            ? std::clamp(tl.tone_map_dark_white_point, 64.0f, 1020.0f)
            : wp_light;
    const bool use_cockpit_limits = is_cockpit && tl.parsed && std::isfinite(tl.track_cockpit_lum_min) &&
                                    std::isfinite(tl.track_cockpit_lum_max) &&
                                    (tl.track_cockpit_lum_max > tl.track_cockpit_lum_min + 1.0f);
    const float lum_min = use_cockpit_limits ? tl.track_cockpit_lum_min : tl.track_lum_min;
    const float lum_max = use_cockpit_limits ? tl.track_cockpit_lum_max : tl.track_lum_max;
    const bool has_lum_limits =
        tl.parsed && std::isfinite(lum_min) && std::isfinite(lum_max) && (lum_max > lum_min + 1.0f);
    ps.white = std::clamp(wp_light / 255.0f, 0.50f, 4.0f);
    ps.auto_exposure = has_lum_limits;
    ps.exp_keys[0] = has_lum_limits ? std::clamp(lum_min, 0.0f, 255.0f) : 0.0f;
    ps.exp_keys[1] = has_lum_limits ? std::clamp(lum_max, ps.exp_keys[0] + 1.0f, 510.0f) : 255.0f;
    ps.exp_keys[2] = wp_dark;
    ps.exp_keys[3] = wp_light;
    ps.exp_ev[0] = tl.parsed ? std::clamp(tl.tone_map_dark_black_point / 255.0f, -0.5f, 0.5f) : 0.0f;
    ps.exp_ev[1] = tl.parsed ? std::clamp(tl.tone_map_black_point / 255.0f, -0.5f, 0.5f) : 0.0f;
    ps.exp_ev[2] = (tl.parsed && std::isfinite(tl.tone_map_dark_gamma) && tl.tone_map_dark_gamma > 0.1f)
                       ? std::clamp(tl.tone_map_dark_gamma, 0.2f, 4.0f)
                       : 1.0f;
    ps.exp_ev[3] = (tl.parsed && std::isfinite(tl.tone_map_gamma) && tl.tone_map_gamma > 0.1f)
                       ? std::clamp(tl.tone_map_gamma, 0.2f, 4.0f)
                       : 1.0f;
    ps.adapt_alpha = (tl.parsed && std::isfinite(tl.tone_map_delay) && tl.tone_map_delay > 1e-4f)
                         ? std::clamp(tl.tone_map_delay * 4.0f, 0.02f, 1.0f)
                         : 0.08f;
    ps.exposure = 1.0f;
    ps.brightness = 0.0f;
    ps.bloom_cutoff = tl.parsed ? std::clamp(tl.bloom_cutoff, 0.40f, 4.0f) : 1.0f;
    ps.bloom_scale = tl.parsed ? std::clamp(tl.bloom_scale * 0.35f, 0.0f, 1.0f) : 0.35f;
    ps.desaturate = 1.0f;
    ps.contrast = 1.0f;
    ps.lut_enabled = false;
    return;
  }
  if (tl.parsed && tl.has_filmic_tone) {
    // Retail FM4 TrackSettings*.xml <filmicTone> + <ToneMapAdaptiveExposure>/<ToneMapCockpitExposure>
    // (verified live Xenos Hockenheim Draw #1766 & Camino Viejo Draw #2167 ToneMap VS/PS).
    for (size_t k = 0; k < 6u; ++k) ps.hable[k] = tl.filmic_hable[k];
    ps.white = std::clamp(tl.filmic_white, 0.25f, 8.0f);
    const bool use_cp_exp = is_cockpit && tl.has_cockpit_exp;
    const bool has_ae = use_cp_exp || tl.has_adaptive_exp;
    ps.auto_exposure = has_ae;
    if (has_ae) {
      const auto& keys = use_cp_exp ? tl.exp_cp_keys : tl.exp_ext_keys;
      const auto& evs = use_cp_exp ? tl.exp_cp_ev : tl.exp_ext_ev;
      for (size_t k = 0; k < 4u; ++k) ps.exp_keys[k] = keys[k], ps.exp_ev[k] = evs[k];
      ps.exposure = std::clamp(tl.filmic_exposure, -2.0f, 4.0f);
      ps.adapt_alpha = (std::isfinite(tl.tone_map_delay) && tl.tone_map_delay > 1e-4f)
                           ? std::clamp(tl.tone_map_delay, 0.02f, 1.0f)
                           : 0.10f;
    } else {
      ps.exposure = std::exp2(std::clamp(tl.filmic_exposure, -2.0f, 4.0f));
    }
    ps.brightness = 0.0f;
    ps.bloom_cutoff = std::clamp(tl.bloom_cutoff, 0.20f, 4.0f);
    ps.bloom_scale = std::clamp(tl.bloom_scale * 0.55f, 0.0f, 1.5f);
    ps.bloom_persist = std::clamp(tl.bloom_persist * 60.0f, 0.0f, 0.90f);
    ps.desaturate = std::clamp(tl.desaturate_amount, 0.50f, 1.40f);
    ps.contrast = 1.0f;
    ps.lut_enabled = false;
    return;
  }
  ps.exposure = 0.94f * std::clamp(sky_exposure, 0.75f, 1.35f);
  ps.brightness = 0.0f;
  ps.bloom_cutoff = tl.parsed ? std::clamp(tl.bloom_cutoff, 0.20f, 4.0f) : 1.15f;
  ps.bloom_scale = tl.parsed ? std::clamp(tl.bloom_scale * 0.55f, 0.0f, 1.5f) : 0.55f;
  ps.desaturate = 0.94f;
  ps.contrast = 1.04f;
  ps.lut_enabled = false;
}

inline void sync_tod_zone_lut(const world::TodSystem& tod_system, const world::TodState& tod_state, double eye_x,
                              double eye_z, float dt_sec, bool zone_teleported, world::ColorLutBlender& lut_blender,
                              world::ColorLut16& last_lut_target, int& last_lut_zone, float& last_lut_day,
                              float& last_lut_night, bool& lut_settled, carview::Renderer& renderer) {
  const int zone = tod_system.zones.find_zone(eye_x, eye_z);
  if (zone != last_lut_zone || zone_teleported || std::fabs(tod_state.day_color_grade - last_lut_day) > 0.002f ||
      std::fabs(tod_state.night_color_grade - last_lut_night) > 0.002f) {
    last_lut_target = world::ColorLut16::blend(tod_system.zones.day_lut_for(zone), tod_system.zones.night_lut_for(zone),
                                               tod_state.day_color_grade, tod_state.night_color_grade);
    if (zone_teleported) {
      lut_blender.snap(last_lut_target);
      renderer.set_post_lut(lut_blender.current.rgba);
      lut_settled = true;
    } else {
      lut_settled = false;
    }
    last_lut_zone = zone;
    last_lut_day = tod_state.day_color_grade;
    last_lut_night = tod_state.night_color_grade;
  }
  if (!lut_settled) {
    if (lut_blender.settled(last_lut_target)) {
      lut_settled = true;
    } else if (lut_blender.update(last_lut_target, std::clamp(dt_sec, 0.001f, 0.25f))) {
      renderer.set_post_lut(lut_blender.current.rgba);
    }
  }
}

}  // namespace shift::forzatech_render
