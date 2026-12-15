#include "runtime/session_post.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "cars/physics.h"
#include "drive/contact.h"
#include "drive/motorsport_sim.h"
#include "drive_cli.h"
#include "render/showroom_studio_lighting.h"
#include "renderer.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "ui.h"
#include "world/sky_lighting.h"
#include "world/tod.h"
#include "world/vfx.h"
#include "world/world_backend.h"

namespace carview {
namespace {

namespace fs = std::filesystem;

void apply_tod_post_settings(const DriveConfig& cfg, const world::TodSystem& tod_system,
                             const world::TodState& tod_state, const world::PostZoneBlender& zone_blender,
                             bool is_cockpit, const float vp[16], const CameraProjParams& cam_proj, float dt_sec,
                             PostSettings& ps) {
  const auto& pcfg = tod_system.post_config;
  const float dn = std::clamp(tod_state.day_night_post, 0.0f, 1.0f);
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

  // In post.frag, desat.w = 0.0 is 100% monochrome and 1.0 is full color. Guard against
  // templates that store saturation-reduction (~0) instead of saturation-keep so daylight stays vibrant.
  const float raw_sat = cs.desat_amount * tod_state.desat_amount_mult;
  const float safe_sat = (!std::isfinite(raw_sat) || raw_sat < 0.25f) ? 1.0f : raw_sat;
  ps.desaturate = std::clamp(safe_sat, 0.82f, 1.15f);
  const float lum_sum = cs.desat_luminosity[0] * tod_state.desat_luminosity_mult[0] +
                        cs.desat_luminosity[1] * tod_state.desat_luminosity_mult[1] +
                        cs.desat_luminosity[2] * tod_state.desat_luminosity_mult[2];
  constexpr float kRec709[3] = {0.2126f, 0.7152f, 0.0722f};
  for (int k = 0; k < 3; ++k) {
    const float lk = cs.desat_luminosity[k] * tod_state.desat_luminosity_mult[k];
    ps.luminance[k] = (std::isfinite(lum_sum) && lum_sum > 0.05f) ? lk : kRec709[k];
    const float bk = cs.desat_post_mod[k] * tod_state.desat_post_mod_mult[k];
    ps.balance[k] = (std::isfinite(bk) && bk > 0.05f) ? std::clamp(bk, 0.70f, 1.30f) : 1.0f;
  }
  ps.contrast = std::clamp((1.0f + cs.contrast) * tod_state.contrast_mult, 0.5f, 1.8f);
  ps.brightness = std::clamp(cs.brightness, -0.35f, 0.35f);

  ps.bloom_cutoff = std::max(0.05f, bt.cutoff * tod_state.bloom_cutoff_mult);
  ps.bloom_scale = std::max(0.0f, bt.scale * tod_state.bloom_scale_mult);
  ps.bloom_persist = std::clamp(bt.persist * tod_state.bloom_persist_mult, 0.0f, 0.35f);
  ps.bloom_lower_grad = std::max(0.0f, bt.lower_grad * tod_state.bloom_lower_grad_mult);
  ps.bloom_upper_grad = std::max(0.05f, bt.upper_grad * tod_state.bloom_upper_grad_mult);
  for (int k = 0; k < 5; ++k) ps.bloom_weights[k] = bt.weights[k];

  ps.vignette_amount = std::clamp(tod_state.vignette_amount, 0.0f, 1.0f);
  ps.paired_vignette = !tod_system.zones.vignette_templates.empty() && !cfg.low_preset;
  constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
  // Match FH1 drive_world_sync.cpp: use template alpha directly with min/max fallback when min==max==1.0.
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
  const float sc_dist_rays = std::clamp(
      (3500.0f - tod_state.fog_sun_scatter_start) / std::max(tod_state.fog_sun_scatter_rampup, 1.0f), 0.15f, 1.0f);
  for (int k = 0; k < 3; ++k) {
    ps.vig_top_color[k] = vt.color[k];
    ps.vig_bot_color[k] = vb.color[k];
    const float fog_sc =
        tod_state.fog_color[k] + (tod_state.fog_sun_scatter_color[k] - tod_state.fog_color[k]) * sc_dist_rays;
    const float base_scatter = fog_sc * 1.45f + tod_state.sun_color[k] * 0.45f;
    ps.sun_scatter_color[k] =
        std::clamp(base_scatter * (1.0f - lr_w) + tod_state.light_rays_color[k] * lr_w, 0.05f, 2.0f);
  }

  populate_sun_post_projection(ps, tod_state.sun_dir, vp, cam_proj, tod_state.is_moon);
  ps.god_rays = !cfg.low_preset && (lr_int > 0.01f);
  ps.god_ray_strength = 0.48f * lr_int;

  if (cfg.exposure_given > 0.0) {
    ps.auto_exposure = false;
    ps.exposure = float(cfg.exposure_given);
    return;
  }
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
  ps.adapt_alpha = cfg.headless ? 1.0f : pcfg.adaptation_alpha(dt_sec);
}

void apply_circuit_post_settings(const DriveConfig& cfg, const world::CircuitTrackLighting& track_lighting,
                                 const world::SkyLightingSample& sky_sample, bool is_night_preset, bool showroom_mode,
                                 const float vp[16], const CameraProjParams& cam_proj, PostSettings& ps) {
  ps.hable[0] = 0.700001f;
  ps.hable[1] = 0.038f;
  ps.hable[2] = 0.634f;
  ps.hable[3] = 0.220001f;
  ps.hable[4] = 0.003f;
  ps.hable[5] = 0.107f;
  ps.white = 1.0f;
  ps.auto_exposure = false;
  ps.exposure =
      (cfg.exposure_given > 0.0) ? float(cfg.exposure_given) : (0.42f * std::clamp(sky_sample.exposure, 0.75f, 1.35f));
  ps.bloom_cutoff = track_lighting.parsed ? std::clamp(track_lighting.bloom_cutoff, 0.20f, 4.0f) : 1.15f;
  ps.bloom_scale = track_lighting.parsed ? std::clamp(track_lighting.bloom_scale * 0.55f, 0.0f, 1.5f) : 0.55f;
  ps.bloom_persist = 0.001f;
  ps.bloom_lower_grad = 1.0f;
  ps.bloom_upper_grad = 1.0f;
  ps.bloom_weights[0] = 0.30f;
  ps.bloom_weights[1] = 0.40f;
  ps.bloom_weights[2] = 0.48f;
  ps.bloom_weights[3] = 0.60f;
  ps.bloom_weights[4] = 0.66f;
  ps.desaturate = 0.94f;
  ps.contrast = 1.04f;
  ps.brightness = 0.0f;
  ps.balance[0] = ps.balance[1] = ps.balance[2] = 1.0f;
  ps.vignette_amount = 0.08f;
  ps.paired_vignette = !cfg.low_preset;
  ps.vig_top_color[0] = ps.vig_top_color[1] = ps.vig_top_color[2] = 0.0f;
  ps.vig_top_opacity = 1.0f;
  ps.vig_top_center[0] = ps.vig_top_center[1] = 0.5f;
  ps.vig_top_radius[0] = ps.vig_top_radius[1] = 1.35f;
  ps.vig_top_rot = 0.0f;
  ps.vig_top_feather = 2.0f;
  ps.vig_bot_color[0] = ps.vig_bot_color[1] = ps.vig_bot_color[2] = 0.0f;
  ps.vig_bot_opacity = 1.0f;
  ps.vig_bot_center[0] = ps.vig_bot_center[1] = 0.5f;
  ps.vig_bot_radius[0] = ps.vig_bot_radius[1] = 1.35f;
  ps.vig_bot_rot = 0.0f;
  ps.vig_bot_feather = 2.0f;

  populate_sun_post_projection(ps, sky_sample.sun_direction, vp, cam_proj, is_night_preset);
  const bool low_sun = !showroom_mode && !cfg.low_preset && !is_night_preset && sky_sample.sun_direction[1] > 0.02f &&
                       sky_sample.sun_direction[1] < 0.38f;
  ps.god_rays = low_sun;
  ps.god_ray_strength = low_sun ? 0.26f : 0.0f;
  for (int k = 0; k < 3; ++k) {
    ps.sun_scatter_color[k] = std::clamp(sky_sample.sun_rgb[size_t(k)], 0.1f, 2.0f);
  }
}

}  // namespace

fs::path resolve_ci_dir(const fs::path& base, std::string_view child) {
  if (base.empty() || child.empty()) return {};
  std::error_code ec;
  if (!fs::is_directory(base, ec)) return {};
  const fs::path direct = base / child;
  if (fs::is_directory(direct, ec)) return direct;
  const std::string want = shift::core::lower_ascii(child);
  for (const auto& entry : fs::directory_iterator(base, ec)) {
    if (ec) break;
    std::error_code iec;
    if (entry.is_directory(iec) && shift::core::lower_ascii(entry.path().filename().string()) == want) {
      return entry.path();
    }
  }
  return {};
}

std::string format_out_png(const std::string& out_prefix, int shot_index, bool multi_shot) {
  if (!multi_shot) {
    return shift::core::iends_with_ascii(out_prefix, ".png") ? out_prefix : (out_prefix + ".png");
  }
  std::string base = out_prefix;
  if (shift::core::iends_with_ascii(base, ".png")) base.resize(base.size() - 4);
  char buf[32];
  std::snprintf(buf, sizeof(buf), "_%03d.png", shot_index);
  return base + buf;
}

std::string format_comma_int(int value) {
  const bool neg = value < 0;
  std::string digits = std::to_string(neg ? -value : value);
  std::string out;
  out.reserve(digits.size() + digits.size() / 3u + 1u);
  if (neg) out.push_back('-');
  for (size_t i = 0; i < digits.size(); ++i) {
    if (i > 0 && (digits.size() - i) % 3u == 0) out.push_back(',');
    out.push_back(digits[i]);
  }
  return out;
}

std::string fit_hud_text(std::string_view text, const ui::TextStyle& st, float max_w) {
  std::string s(text);
  if (s.empty() || max_w <= 12.0f || ui::List::measure(s, st) <= max_w) return s;
  while (s.size() > 3 && ui::List::measure(s + "...", st) > max_w) {
    s.pop_back();
  }
  return s + "...";
}

std::array<float, 3> resolve_oem_paint_for_car(const shift::catalog::IRacingCatalog* catalog,
                                               std::string_view media_name, std::array<float, 3> fallback) {
  if (!catalog || media_name.empty()) return fallback;
  std::string lookup(media_name);
  if (shift::core::iends_with_ascii(lookup, "_slod") && lookup.size() > 5u) {
    lookup.resize(lookup.size() - 5u);
  }
  if (const auto* cc = catalog->find_car_by_media(lookup)) {
    if (cc->has_oem_paint) return cc->oem_paint_rgb;
  }
  return fallback;
}

void sync_tuning_defaults_from_car_params(const drive::CarParams& stock, drive::MotorsportTuning& t) {
  t.final_drive = std::clamp(stock.final_drive, 2.20, 6.10);
  const size_t n = std::min<size_t>(t.gears.size(), stock.gears.size());
  for (size_t i = 0; i < n; ++i) {
    t.gears[i] = std::clamp(stock.gears[i], 0.45, 5.5);
  }
  if (stock.layout == drive::CarParams::Layout::kAll) {
    t.diff_center_split = std::clamp(stock.rear_split, 0.1, 0.9);
  }
}

GpuCarPose make_gpu_car_pose(const drive::Vehicle& vehicle, const std::array<float, 3>& paint, size_t asset_index) {
  GpuCarPose pose{};
  pose.position = vehicle.position();
  pose.orientation = vehicle.orientation();
  pose.paint = paint;
  pose.asset_index = asset_index;
  const auto& wheels = vehicle.wheels();
  const auto& radii = vehicle.params().tyre_radius;
  for (size_t i = 0; i < 4; ++i) {
    pose.wheels[i].local_centre = {float(wheels[i].centre.x), float(wheels[i].centre.y), float(wheels[i].centre.z)};
    pose.wheels[i].steer_rad = float(wheels[i].steer);
    pose.wheels[i].spin_rad = float(wheels[i].spin);
    pose.wheels[i].radius = float(radii[i]);
    pose.wheels[i].right_side = (i == 1 || i == 3);
  }
  return pose;
}

void build_chase_camera(const drive::Vehicle& vehicle, uint32_t fb_w, uint32_t fb_h, float out_vp[16],
                        std::array<float, 3>& out_eye) {
  const drive::Vec3 pos = vehicle.position();
  const drive::Vec3 fwd = drive::rotate(vehicle.orientation(), {0.0, 0.0, 1.0});
  const drive::Vec3 right = drive::rotate(vehicle.orientation(), {1.0, 0.0, 0.0});
  out_eye = {
      float(pos.x - fwd.x * 6.2 + right.x * 1.45),
      float(pos.y + 2.35),
      float(pos.z - fwd.z * 6.2 + right.z * 1.45),
  };
  const std::array<float, 3> target{
      float(pos.x + fwd.x * 4.2),
      float(pos.y + 0.90),
      float(pos.z + fwd.z * 4.2),
  };
  const float aspect = fb_h > 0 ? float(fb_w) / float(fb_h) : (16.0f / 9.0f);
  build_vulkan_camera_vp(out_eye, target, 52.0f, aspect, 0.25f, 4500.0f, out_vp);
}

CameraProjParams compute_vulkan_proj_params(float fovy_deg, float aspect, float near_z, float far_z) {
  constexpr float kPi = 3.14159265358979323846f;
  const float safe_fov = std::clamp(fovy_deg, 10.0f, 150.0f);
  const float f = 1.0f / std::tan(safe_fov * (kPi / 180.0f) * 0.5f);
  CameraProjParams p{};
  p.near_z = std::max(near_z, 0.01f);
  p.far_z = std::max(far_z, p.near_z + 1.0f);
  p.proj00 = f / std::max(aspect, 0.25f);
  p.proj11 = -f;
  return p;
}

CameraProjParams extract_vulkan_proj_params(const float vp[16], float near_z, float far_z) {
  CameraProjParams p{};
  p.near_z = std::max(near_z, 0.01f);
  p.far_z = std::max(far_z, p.near_z + 1.0f);
  const float sx = std::sqrt(vp[0] * vp[0] + vp[4] * vp[4] + vp[8] * vp[8]);
  const float sy = std::sqrt(vp[1] * vp[1] + vp[5] * vp[5] + vp[9] * vp[9]);
  p.proj00 = (std::isfinite(sx) && sx > 1e-4f) ? sx : 1.0f;
  p.proj11 = (std::isfinite(sy) && sy > 1e-4f) ? -sy : -1.0f;
  return p;
}

const char* ssao_quality_label(modern::SsaoQuality q) {
  switch (q) {
    case modern::SsaoQuality::kLow:
      return "low";
    case modern::SsaoQuality::kMedium:
      return "medium";
    case modern::SsaoQuality::kHigh:
      return "high";
    case modern::SsaoQuality::kUltra:
      return "ultra";
    default:
      return "off";
  }
}

const char* aa_mode_label(modern::AaMode m) {
  switch (m) {
    case modern::AaMode::kFxaaWorld:
      return "fxaa-world";
    case modern::AaMode::kFxaaAll:
      return "fxaa-all";
    case modern::AaMode::kSmaa:
      return "smaa";
    case modern::AaMode::kTaa:
      return "taa";
    default:
      return "off";
  }
}

bool has_non_identity_lut(const world::ColorLut16& lut) {
  static const world::ColorLut16 kIdentity = world::ColorLut16::identity();
  return lut.rgba != kIdentity.rgba;
}

bool try_load_track_lut_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const world::WorldManifest& manifest,
                                 world::ColorLut16& out_lut) {
  const std::string world_lo = shift::core::lower_ascii(manifest.world_name);
  const std::string ribbon_lo = shift::core::lower_ascii(manifest.ribbon_name);
  std::vector<std::string> candidates;
  if (!world_lo.empty()) {
    candidates.push_back("media/tracks/" + world_lo + "/colorgradinglookup.dds");
    if (!ribbon_lo.empty()) {
      candidates.push_back("media/tracks/" + world_lo + "/" + ribbon_lo + "/colorgradinglookup.dds");
    }
    if (ribbon_lo != "ribbon_00") {
      candidates.push_back("media/tracks/" + world_lo + "/ribbon_00/colorgradinglookup.dds");
    }
  }
  candidates.push_back("media/tracks/colorgradinglookup.dds");

  std::vector<uint8_t> dds_bytes;
  for (const std::string& vp : candidates) {
    if (vfs.read_file(vp, dds_bytes, nullptr)) {
      world::ColorLut16 parsed{};
      if (parsed.load_dds(dds_bytes, nullptr) && has_non_identity_lut(parsed)) {
        out_lut = parsed;
        return true;
      }
    }
  }
  return false;
}

void populate_sun_post_projection(PostSettings& ps, const std::array<float, 3>& sun_dir_raw, const float vp[16],
                                  const CameraProjParams& cam_proj, bool suppress_sun_body) {
  const float sx = sun_dir_raw[0], sy = sun_dir_raw[1], sz = sun_dir_raw[2];
  const float slen = std::sqrt(sx * sx + sy * sy + sz * sz);
  if (!(slen > 1e-4f)) {
    ps.sun_elev_vis = 0.0f;
    ps.sun_visibility = 0.0f;
    return;
  }
  const float dx = sx / slen, dy = sy / slen, dz = sz / slen;
  const float elev_fade = suppress_sun_body ? 0.0f : std::clamp((dy + 0.02f) / 0.10f, 0.0f, 1.0f);

  const float cdx = vp[0] * dx + vp[4] * dy + vp[8] * dz;
  const float cdy = vp[1] * dx + vp[5] * dy + vp[9] * dz;
  const float cdw = vp[3] * dx + vp[7] * dy + vp[11] * dz;
  const float p00 = std::fabs(cam_proj.proj00) > 1e-4f ? cam_proj.proj00 : 1.0f;
  const float p11 = std::fabs(cam_proj.proj11) > 1e-4f ? cam_proj.proj11 : -1.0f;
  const float svx = cdx / p00;
  const float svy = cdy / p11;
  const float svz = -cdw;
  const float svlen = std::sqrt(svx * svx + svy * svy + svz * svz);
  if (svlen > 1e-5f) {
    ps.sun_view_dir[0] = svx / svlen;
    ps.sun_view_dir[1] = svy / svlen;
    ps.sun_view_dir[2] = svz / svlen;
  }
  ps.sun_elev_vis = elev_fade;

  if (cdw > 1e-4f && elev_fade > 0.001f) {
    const float nx = cdx / cdw;
    const float ny = cdy / cdw;
    ps.sun_screen_uv[0] = nx * 0.5f + 0.5f;
    ps.sun_screen_uv[1] = ny * 0.5f + 0.5f;
    const float off = std::max(std::fabs(nx) - 0.85f, std::fabs(ny) - 0.85f);
    const float edge_fade = std::clamp(1.0f - std::max(off, 0.0f) / 0.70f, 0.0f, 1.0f);
    ps.sun_visibility = elev_fade * edge_fade;
  } else {
    ps.sun_visibility = 0.0f;
  }
}

PostSettings build_session_post_settings(const DriveConfig& cfg, bool has_tod, const world::TodSystem& tod_system,
                                         const world::TodState& tod_state, const world::PostZoneBlender& zone_blender,
                                         const world::CircuitTrackLighting& track_lighting,
                                         const world::SkyLightingSample& sky_sample, bool is_night_preset,
                                         bool showroom_mode, bool has_lut, bool is_cockpit, const float vp[16],
                                         const CameraProjParams& cam_proj, float dt_sec, float elapsed_sec,
                                         const PostCalibrationFn& tod_calibration) {
  PostSettings ps{};
  ps.enabled = cfg.post_on;
  ps.bloom = (cfg.bloom_flag != 0);
  ps.near_plane = cam_proj.near_z;
  ps.time_sec = elapsed_sec;
  ps.lut_enabled = has_lut;
  ps.lens_flare = false;
  ps.lens_flare_strength = 0.0f;

  if (showroom_mode) {
    if (const StudioInteriorLighting* studio = active_studio_interior_lighting()) {
      apply_studio_interior_post(*studio, cfg.exposure_given, ps);
      return ps;
    }
  }

  if (has_tod) {
    apply_tod_post_settings(cfg, tod_system, tod_state, zone_blender, is_cockpit, vp, cam_proj, dt_sec, ps);
    if (tod_calibration) tod_calibration(cfg, tod_state, ps);
    return ps;
  }

  if (const StudioInteriorLighting* studio = active_studio_interior_lighting()) {
    apply_studio_interior_post(*studio, cfg.exposure_given, ps);
    return ps;
  }

  apply_circuit_post_settings(cfg, track_lighting, sky_sample, is_night_preset, showroom_mode, vp, cam_proj, ps);
  return ps;
}

DriveCameraMode parse_camera_mode_arg(std::string_view s) {
  const std::string lo = shift::core::lower_ascii(s);
  if (lo == "far" || lo == "farchase" || lo == "far_chase") return DriveCameraMode::kFarChase;
  if (lo == "hood" || lo == "bonnet") return DriveCameraMode::kHood;
  if (lo == "bumper") return DriveCameraMode::kBumper;
  if (lo == "cockpit" || lo == "interior" || lo == "dash") return DriveCameraMode::kCockpit;
  if (lo == "orbit" || lo == "free") return DriveCameraMode::kOrbit;
  return DriveCameraMode::kChase;
}

PhotoFilterPreset parse_photo_preset_arg(std::string_view s) {
  const std::string lo = shift::core::lower_ascii(s);
  if (lo == "natural") return PhotoFilterPreset::kNatural;
  if (lo == "warm" || lo == "golden" || lo == "goldenwarm") return PhotoFilterPreset::kGoldenWarm;
  if (lo == "noir" || lo == "sepia" || lo == "noirsepia") return PhotoFilterPreset::kNoirSepia;
  if (lo == "contrast" || lo == "highcontrast") return PhotoFilterPreset::kHighContrast;
  return PhotoFilterPreset::kMotorsportEditorial;
}

SuggestedLineMode parse_braking_line_arg(std::string_view s) {
  const std::string lo = shift::core::lower_ascii(s);
  if (lo == "full" || lo == "on" || lo == "all") return SuggestedLineMode::kFull;
  if (lo == "braking" || lo == "brake" || lo == "brakingonly") return SuggestedLineMode::kBrakingOnly;
  return SuggestedLineMode::kOff;
}

void compute_mirror_layout(uint32_t fb_w, uint32_t fb_h, float& out_x0, float& out_y0, float& out_x1, float& out_y1,
                           std::array<float, 4>& out_ndc) {
  const float ui_scale = std::clamp(float(fb_h) / 720.0f, 1.0f, 3.0f);
  const float vw = float(std::max<uint32_t>(fb_w, 1u)) / ui_scale;
  const float vh = float(std::max<uint32_t>(fb_h, 1u)) / ui_scale;
  const float mw = std::clamp(vw * 0.265f, 280.0f, 352.0f);
  const float mh = mw * 0.25f;
  out_x0 = 0.5f * (vw - mw);
  out_y0 = 14.0f;
  out_x1 = out_x0 + mw;
  out_y1 = out_y0 + mh;
  out_ndc = {
      (out_x0 / vw) * 2.0f - 1.0f,
      (out_y0 / vh) * 2.0f - 1.0f,
      (out_x1 / vw) * 2.0f - 1.0f,
      (out_y1 / vh) * 2.0f - 1.0f,
  };
}

drive::MultiCarContactConfig load_multi_car_contact_config(const shift::vfs::VirtualFileSystem& vfs) {
  drive::MultiCarContactConfig cfg{};
  cfg.restitution = 0.0;
  cfg.friction = 0.05;
  cfg.player_angular_scale = 0.0;
  cfg.ai_angular_scale = 0.20;
  std::vector<uint8_t> bytes;
  if (!vfs.read_file("media/physics/physicssettings.ini", bytes, nullptr)) {
    (void)vfs.read_nested_member("media/physics.zip", "physicssettings.ini", bytes, nullptr);
  }
  if (!bytes.empty()) {
    cars::PhysicsSettings ps{};
    if (cars::parse_physics_settings(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), ps,
                                     nullptr)) {
      const double def_rest = ps.get("Collision\\DefaultRestitution", 0.0);
      cfg.restitution = std::clamp(ps.get("Collision\\CarCarRestitution", def_rest), 0.0, 1.0);
      const double obj_yaw = ps.get("CarObjObjCollTorqueScaleYaw", 0.05);
      cfg.player_angular_scale = std::clamp(ps.get("Collision\\PlayerTorqueScale", obj_yaw), 0.0, 1.0);
      const double race_scale = ps.get("Collision\\RaceCarTorqueScale", 0.20);
      cfg.ai_angular_scale = std::clamp(ps.get("Collision\\RaceCarTorqueScaleInRace", race_scale), 0.0, 1.0);
    }
  }
  return cfg;
}

void resolve_obb_multi_car_contacts(std::vector<std::unique_ptr<drive::Vehicle>>& vehicles, size_t total_cars,
                                    const std::vector<std::array<float, 3>>& car_half_extents,
                                    std::vector<drive::Vehicle::DamageMods>& car_sim_damage,
                                    drive::Vehicle* extra_rival_veh, const std::array<float, 3>& extra_rival_extents,
                                    drive::Vehicle::DamageMods* extra_rival_sim_damage, bool sim_damage_enabled,
                                    world::ParticleSystem& particle_sys,
                                    std::vector<drive::CarContactEvent>& out_contacts, bool player_ghost,
                                    const drive::MultiCarContactConfig* contact_cfg) {
  std::vector<drive::Vehicle*> obb_ptrs;
  std::vector<std::array<float, 3>> obb_extents;
  obb_ptrs.reserve(total_cars + 1u);
  obb_extents.reserve(total_cars + 1u);
  for (size_t i = 0; i < total_cars; ++i) {
    if (sim_damage_enabled && i < car_sim_damage.size()) vehicles[i]->set_damage_mods(car_sim_damage[i]);
    obb_ptrs.push_back(i == 0 && player_ghost ? nullptr : vehicles[i].get());
    obb_extents.push_back((i < car_half_extents.size()) ? car_half_extents[i]
                                                        : std::array<float, 3>{0.92f, 0.65f, 2.20f});
  }
  if (extra_rival_veh) {
    if (sim_damage_enabled && extra_rival_sim_damage) extra_rival_veh->set_damage_mods(*extra_rival_sim_damage);
    obb_ptrs.push_back(extra_rival_veh);
    obb_extents.push_back(extra_rival_extents);
  }
  if (obb_ptrs.size() <= 1u) return;
  const size_t contact_pairs =
      drive::resolve_multi_car_contacts(obb_ptrs, obb_extents, sim_damage_enabled, &out_contacts, contact_cfg);
  if (sim_damage_enabled) {
    for (size_t i = 0; i < total_cars && i < car_sim_damage.size(); ++i) {
      car_sim_damage[i] = vehicles[i]->damage_mods();
    }
    if (extra_rival_veh && extra_rival_sim_damage) *extra_rival_sim_damage = extra_rival_veh->damage_mods();
  }
  if (contact_pairs == 0u) return;
  for (const auto& ce : out_contacts) {
    const std::array<float, 3> pt{float(ce.world_point.x), float(ce.world_point.y), float(ce.world_point.z)};
    const std::array<float, 3> nrm{float(ce.world_normal.x), std::max(0.25f, float(ce.world_normal.y)),
                                   float(ce.world_normal.z)};
    const drive::Vec3 va = obb_ptrs[ce.vehicle_a]->velocity();
    const drive::Vec3 vb = obb_ptrs[ce.vehicle_b]->velocity();
    const std::array<float, 3> avg_vel{float(0.5 * (va.x + vb.x)), float(0.5 * (va.y + vb.y)),
                                       float(0.5 * (va.z + vb.z))};
    particle_sys.spawn_collision_impact(pt, nrm, avg_vel, std::max(4.0f, float(ce.relative_speed_ms)), true);
  }
}

}  // namespace carview
