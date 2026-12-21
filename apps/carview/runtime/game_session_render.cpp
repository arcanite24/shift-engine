#include "runtime/game_session.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "cutscene_runtime.h"
#include "minimap_hud.h"
#include "render/tod_post_sync.h"
#include "rhi/meshlet.h"
#include "runtime/peripheral_host.h"
#include "shift/core/string_utils.h"
#include "ui.h"
#include "ui/ui4_rewind_overlay.h"

namespace carview {
namespace {

bool is_player_under_tunnel_roof(const drive::Ground* ground, const drive::Vec3& pos, const drive::Vec3& right) {
  if (!ground || !std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) return false;
  drive::Hit hit{};
  if (!ground->raycast({pos.x, pos.y + 1.1, pos.z}, {0.0, 1.0, 0.0}, 35.0, hit)) return false;
  if (hit.distance < 0.4 || std::fabs(hit.normal.y) < 0.40) return false;
  const drive::Vec3 wall_origin{pos.x, pos.y + 1.2, pos.z};
  drive::Hit wh{};
  const bool wall_r = ground->raycast(wall_origin, right, 22.0, wh) && std::fabs(wh.normal.y) < 0.55;
  const drive::Vec3 left{-right.x, -right.y, -right.z};
  const bool wall_l = ground->raycast(wall_origin, left, 22.0, wh) && std::fabs(wh.normal.y) < 0.55;
  return wall_l || wall_r;
}

GpuCarPose build_blended_gpu_pose(drive::Vehicle& veh, const drive::Vehicle::Pose& blended,
                                  const std::array<float, 3>& paint, size_t asset_index) {
  const drive::Vehicle::Pose saved = veh.pose();
  veh.set_pose(blended);
  GpuCarPose p = make_gpu_car_pose(veh, paint, asset_index);
  veh.set_pose(saved);
  for (size_t wi = 0; wi < 4u; ++wi) {
    p.wheels[wi].omega_rad_s = float(blended.wheels[wi].omega);
  }
  return p;
}

}  // namespace

void GameSession::flush_ui_atlas_patches() {
  for (auto& patch : ui::atlas_take_dirty_patches()) {
    if (patch.w > 0 && patch.h > 0 && !patch.rgba.empty()) {
      sys.renderer.ui_atlas_put(patch.x, patch.y, patch.w, patch.h, std::move(patch.rgba));
    }
  }
}

drive::Vehicle::Pose GameSession::blended_vehicle_pose(size_t idx) const {
  if (idx >= sys.vehicles.size() || !sys.vehicles[idx]) return {};
  const drive::Vehicle::Pose cur = sys.vehicles[idx]->pose();
  if (!sys.has_vehicle_poses_before || idx >= sys.vehicle_poses_before.size()) return cur;
  const double alpha = std::clamp(double(render_pose_alpha), 0.0, 1.0);
  return drive::Vehicle::blend(sys.vehicle_poses_before[idx], cur, alpha);
}

void GameSession::sync_frame_tod_and_tunnel(float dt_sec, bool snap_zones) {
  drive::Vec3 ppos{};
  drive::Vec3 pright{1.0, 0.0, 0.0};
  if (!sys.vehicles.empty() && sys.vehicles[0]) {
    const drive::Vehicle::Pose bpose = blended_vehicle_pose(0u);
    ppos = bpose.pos - drive::rotate(bpose.rot, sys.vehicles[0]->params().centre_of_mass);
    pright = drive::rotate(bpose.rot, {1.0, 0.0, 0.0});
  }
  if (showroom_mode) {
    last_tunnel_blend = 0.0f;
  } else {
    const bool under_roof = is_player_under_tunnel_roof(sys.ground, ppos, pright);
    if (snap_zones || cfg->headless) {
      last_tunnel_blend = under_roof ? 1.0f : 0.0f;
    } else if (dt_sec > 0.0f) {
      const float alpha = std::clamp(1.0f - std::exp(-dt_sec / 0.35f), 0.0f, 1.0f);
      last_tunnel_blend =
          std::clamp(last_tunnel_blend + ((under_roof ? 1.0f : 0.0f) - last_tunnel_blend) * alpha, 0.0f, 1.0f);
    }
  }
  if (has_tod) {
    update_post_zone_blender(zone_blender, tod_system, float(ppos.x), float(ppos.z), dt_sec,
                             snap_zones || cfg->headless);
    tod_state = tod_system.evaluate(tod_clock);
    apply_zone_fog_to_tod(tod_state, zone_blender);
    apply_tunnel_and_sun_bounds_to_tod(tod_state, tod_system.post_config, last_tunnel_blend);
    title->calibrate_tod_state(tod_state);
    float wx = 1.0f, wz = 0.0f;
    normalize_wind_direction_xz(tod_system.post_config, wx, wz);
    sys.gpu_host.set_wind_direction(wx, wz);
  }
  sys.gpu_host.set_tunnel_blend(last_tunnel_blend);
  sys.gpu_host.set_material_and_lighting(mat_profile, backend ? &backend->lighting() : nullptr);
}

std::vector<GpuCarPose> GameSession::build_poses_with_fx(bool is_cockpit, float dt_sec) {
  if (sys.field_fx.size() < total_cars) sys.field_fx.resize(total_cars);
  std::vector<GpuCarPose> poses;
  poses.reserve(total_cars + 24u);
  const std::vector<ReplayCarPose> replay_cars =
      sys.replay_dir.is_active() ? sys.replay_dir.evaluate_cars() : std::vector<ReplayCarPose>{};
  const double cur_hour = has_tod ? tod_clock.hour() : cfg->hour;
  double wrapped_hour = std::fmod(cur_hour, 24.0);
  if (wrapped_hour < 0.0) wrapped_hour += 24.0;
  const bool has_switch_curve = has_tod && (tod_system.active_preset(tod_clock).curves.count("SwitchOnLights") > 0);
  const bool dusk_or_night =
      has_switch_curve
          ? (tod_state.switch_on_lights > 0.15f)
          : (has_tod ? (tod_state.switch_on_lights > 0.15f || tod_state.is_moon ||
                        tod_state.night_color_grade > 0.25f || wrapped_hour < 6.5 || wrapped_hour > 18.0)
                     : (wrapped_hour < 6.5 || wrapped_hour > 18.0 ||
                        (caps.use_ibl_preset_for_dusk_lights &&
                         (tod_preset == world::IblTodPreset::kDusk || tod_preset == world::IblTodPreset::kNight))));
  const bool night_lights =
      dusk_or_night || (has_tod && tod_state.night_color_grade > 0.25f) || (sky_sample.sun_direction[1] < 0.08f);

  const bool under_roof = (last_tunnel_blend > 0.35f);
  if (!sys.vehicles.empty() && sys.vehicles[0]) {
    drive::LampInputs lin{};
    const float brk = !replay_cars.empty() ? replay_cars[0].brake
                                           : float(std::clamp(sys.vehicles[0]->shaped_input().brake, 0.0, 1.0));
    lin.brake_cmd = brk;
    lin.brake_pedal = brk;
    const int raw_gear = sys.vehicles[0]->gear();
    lin.gear = (raw_gear == -1) ? 0 : std::max(1, raw_gear);
    lin.tod_sec = has_tod ? tod_clock.tod_sec : (wrapped_hour * 3600.0);
    lin.dt = cfg->headless ? (1.0f / 60.0f) : std::clamp(dt_sec, 0.0f, 0.25f);
    lin.indicator_mode = sys.vehicles[0]->is_rolled_over() ? 3 : 0;
    const bool ibl_night_override = !has_tod && dusk_or_night;
    lin.light_override = (under_roof || ibl_night_override) ? 1 : 0;
    lin.popup_open = (!cfg->headless && sys.gpu_host.showroom()) ? sys.gpu_host.showroom()->popup_open() : 1.0f;
    lin.snap_headlamps = cfg->headless;
    sys.player_lamps.update(lin);
  }

  const bool hide_player_car =
      (sys.photo_mode.active() && sys.photo_mode.settings().hide_car) ||
      (sys.cutscene_rt && sys.cutscene_rt->active() && sys.cutscene_rt->current_cam_hides_car());
  for (size_t i = 0; i < total_cars && i < sys.vehicles.size(); ++i) {
    if (i == 0 && hide_player_car) continue;
    GpuCarPose p = (i < replay_cars.size())
                       ? make_gpu_car_pose(*sys.vehicles[i], sys.car_paints[i], car_asset_indices[i])
                       : build_blended_gpu_pose(*sys.vehicles[i], blended_vehicle_pose(i), sys.car_paints[i],
                                                car_asset_indices[i]);
    if (i < replay_cars.size()) {
      const auto& rc = replay_cars[i];
      p.position = {rc.pos[0], rc.pos[1], rc.pos[2]};
      p.orientation = drive::Quat{rc.ori_wxyz[1], rc.ori_wxyz[2], rc.ori_wxyz[3], rc.ori_wxyz[0]};
      for (size_t wi = 0; wi < 4; ++wi) {
        p.wheels[wi].steer_rad = (wi < 2) ? rc.steer_rad : 0.0f;
        p.wheels[wi].spin_rad = rc.wheel_spin_rad;
      }
      p.brake_lights_on = (rc.brake > 0.1f);
    } else {
      p.brake_lights_on = sys.field_fx[i].brake_lights_on;
    }
    p.brake_glow_front = sys.field_fx[i].brake_glow_front;
    p.brake_glow_rear = sys.field_fx[i].brake_glow_rear;
    p.active_aero_deploy = sys.field_fx[i].active_aero_deploy;
    if (i == 0) {
      p.headlights_on = sys.player_lamps.headlamps_on;
      p.brake_lights_on = sys.player_lamps.brake_on;
      p.reverse_lights_on = sys.player_lamps.reverse_on;
      p.turn_left_on = sys.player_lamps.left_ind_active;
      p.turn_right_on = sys.player_lamps.right_ind_active;
      p.hazard_on = sys.player_lamps.left_ind_active && sys.player_lamps.right_ind_active;
      p.has_lamp_vectors = true;
      p.lamp_vectors = sys.player_lamps.vectors();
    } else {
      p.headlights_on = dusk_or_night;
      p.reverse_lights_on = sys.field_fx[i].reverse_lights_on;
    }
    p.steer_wheel_rad = float(sys.vehicles[i]->shaped_input().steer) * 2.2f;
    p.is_cockpit_view = (i == 0 && is_cockpit);
    poses.push_back(p);
  }
  title->append_extra_poses(*this, dusk_or_night, night_lights, poses);
  return poses;
}

void GameSession::sync_post_and_lut(const float vp[16], const CameraProjParams& cam_proj, bool is_cockpit, float dt_sec,
                                    float sim_time_s) {
  if (!sys.renderer.post()) return;
  int zone_idx = -1;
  if (has_tod && !sys.vehicles.empty()) {
    if (!zone_blender.initialized) {
      const drive::Vec3 vpos = sys.vehicles[0]->position();
      update_post_zone_blender(zone_blender, tod_system, float(vpos.x), float(vpos.z), dt_sec, true);
    }
    zone_idx = zone_blender.active_zone;
  }

  const bool active_lut = has_tod ? has_tod_lut : has_track_lut;
  const bool is_night_preset = caps.use_ibl_preset_for_dusk_lights && (tod_preset == world::IblTodPreset::kNight);
  PostSettings ps = build_session_post_settings(*cfg, has_tod, tod_system, tod_state, zone_blender, backend->lighting(),
                                                sky_sample, is_night_preset, showroom_mode, active_lut, is_cockpit, vp,
                                                cam_proj, dt_sec, sim_time_s, title->post_calibration_fn(*this));
  if (sys.photo_mode.active()) {
    const PhotoGpuOpticalPost opt = sys.photo_mode.evaluate_gpu_post();
    ps.dof = opt.dof;
    ps.dof_focal_distance = opt.dof_focal_distance;
    ps.dof_focal_range = opt.dof_focal_range;
    ps.dof_max_blur = opt.dof_max_blur;
    ps.motion_blur = opt.motion_blur;
    ps.motion_blur_strength = opt.motion_blur_strength;
    ps.motion_blur_directional = opt.motion_blur_directional;
    ps.exposure *= opt.exposure_mult;
    ps.contrast = opt.contrast;
    ps.desaturate = std::clamp(ps.desaturate * opt.saturation, 0.0f, 1.8f);
    ps.sepia = opt.sepia;
    ps.vignette_amount = opt.vignette_amount;
  } else if (!showroom_mode && !sys.vehicles.empty() && !cfg->low_preset && dt_sec > 0.0f) {
    const double spd_mps = std::fabs(sys.vehicles[0]->speed());
    const float shutter_scale = std::clamp((1.0f / 30.0f) / std::max(dt_sec, 1.0f / 240.0f), 0.25f, 2.0f);
    const float mb =
        has_tod ? std::clamp(tod_system.post_config.motion_blur_strength(spd_mps) * shutter_scale, 0.0f, 1.5f) : 0.0f;
    if (mb > 0.005f) {
      ps.motion_blur = true;
      ps.motion_blur_strength = mb;
      ps.motion_blur_directional = true;
      ps.motion_blur_center[0] = 0.5f;
      ps.motion_blur_center[1] = 0.44f;
      ps.motion_blur_car_protect = is_cockpit ? 2.2f : 6.8f;
    }
  }
  sys.renderer.set_post_settings(ps);

  if (has_tod) sys.gpu_host.set_moon_phase(tod_clock.moon_phase());
  if (has_tod && has_tod_lut) {
    sys.gpu_host.set_external_post_lut_active(true);
    const bool reset_lut = !have_uploaded_tod_lut || cfg->headless;
    if (!have_uploaded_tod_lut || zone_idx != last_lut_zone ||
        std::fabs(tod_state.day_color_grade - last_lut_day) > 0.005f ||
        std::fabs(tod_state.night_color_grade - last_lut_night) > 0.005f) {
      last_lut_zone = zone_idx;
      last_lut_day = tod_state.day_color_grade;
      last_lut_night = tod_state.night_color_grade;
      target_post_lut =
          world::ColorLut16::blend(tod_system.zones.day_lut_for(zone_idx), tod_system.zones.night_lut_for(zone_idx),
                                   tod_state.day_color_grade, tod_state.night_color_grade);
      if (reset_lut) {
        lut_blender.snap(target_post_lut);
        have_uploaded_tod_lut = true;
        post_lut_blending = false;
        sys.renderer.set_post_lut(lut_blender.current.rgba);
      } else {
        post_lut_blending = true;
      }
    }
    if (post_lut_blending && have_uploaded_tod_lut && dt_sec > 0.0f) {
      const float zone_lerp_s = (zone_idx >= 0 && size_t(zone_idx) < tod_system.zones.zones.size())
                                    ? std::max(tod_system.zones.zones[size_t(zone_idx)].lerp_time, 1.0f)
                                    : 15.0f;
      const float lut_tau = std::clamp(zone_lerp_s * 0.20f, 2.0f, 4.0f);
      if (lut_blender.update(target_post_lut, std::clamp(dt_sec, 0.0f, 0.25f), lut_tau, false)) {
        sys.renderer.set_post_lut(lut_blender.current.rgba);
      }
      if (lut_blender.settled(target_post_lut, 0.25f)) {
        lut_blender.snap(target_post_lut);
        sys.renderer.set_post_lut(target_post_lut.rgba);
        post_lut_blending = false;
      }
    }
  }
}

void GameSession::push_frame_vfx(const std::array<float, 3>& cam_eye, float sim_time_s) {
  skid_sys.build_geometry(asphalt_skids, rut_skids);
  particle_sys.build_sprites(cam_eye, alpha_sprites, add_sprites);
  frame_checkpoints.clear();
  title->push_title_vfx(*this, cam_eye, sim_time_s, alpha_sprites, add_sprites, frame_checkpoints);

  sys.gpu_host.set_vfx(asphalt_skids, rut_skids, alpha_sprites, add_sprites, particle_sys.used_textures());
  sys.gpu_host.set_checkpoints(frame_checkpoints);

  debris_tris.clear();
  if (smash_world_loaded && !showroom_mode) smash_world.build_debris_mesh(debris_tris);
  if (anim_world_loaded && !showroom_mode) {
    world::SpectatorFrustum frustum{};
    if (const auto* scene = sys.gpu_host.showroom()) {
      // The frame view-projection expects car space and the world transform maps rebased scenery into it.
      float clip[16], planes[6][4];
      motion_math::mat4_mul(scene->frame().view_projection, scene->world_transform(), clip);
      shift::rhi::extract_frustum_planes(clip, planes);
      for (size_t i = 0; i < 4u; ++i) {
        std::copy_n(planes[i], 4u, frustum.planes[i].begin());
      }
      std::copy_n(planes[sys.renderer.reverse_z() ? 5 : 4], 4u, frustum.planes[4].begin());
      frustum.origin_x = scene->world_origin_x();
      frustum.origin_z = scene->world_origin_z();
      frustum.active = true;
    }
    spec_verts.clear();
    spec_shadows.clear();
    anim_world.build_spectator_mesh(cam_eye[0], cam_eye[1], cam_eye[2], sim_time_s, sys.ground, spec_verts,
                                    &spec_shadows, &frustum, nullptr);
    sys.gpu_host.set_spectator_mesh(spec_verts, spec_shadows);
    static thread_local std::vector<world::AnimatedPgeoInstance> pgeo_insts;
    pgeo_insts.clear();
    anim_debris.clear();
    anim_world.build_pgeo_instances(cam_eye[0], cam_eye[1], cam_eye[2], sim_time_s, sys.ground, pgeo_insts,
                                    anim_debris);
    sys.gpu_host.set_pgeo_instances(pgeo_insts);
    anim_world.build_mesh(cam_eye[0], cam_eye[1], cam_eye[2], sim_time_s, sys.ground, anim_debris, false, true);
    if (!anim_debris.empty()) debris_tris.insert(debris_tris.end(), anim_debris.begin(), anim_debris.end());
  }
  sys.gpu_host.set_debris_mesh(debris_tris);

  racing_line_verts.clear();
  gps_ribbon_tris.clear();
  const bool chevrons = title->use_vertex_color_driving_line();
  const auto phase = sys.director.phase();
  if (!showroom_mode && !sys.photo_mode.active() && !sys.vehicles.empty() && phase != race::RacePhase::kCountdown &&
      (!chevrons || !sys.racing_line || phase == race::RacePhase::kRacing)) {
    const auto* racer = sys.racing_line ? sys.director.racer(0) : nullptr;
    title->driving_line_overlay().build(sys.racing_line, racer ? racer->lap_distance_m : 0.0, title->driving_line_gps(),
                                        *sys.vehicles[0], sys.ground, vfx_time,
                                        static_cast<drive::DrivingLineMode>(sys.assists_cfg.suggested_line), chevrons,
                                        chevrons ? gps_ribbon_tris : racing_line_verts);
  }
  sys.gpu_host.set_racing_line(racing_line_verts);
  sys.gpu_host.set_gps_ribbon(gps_ribbon_tris);
}

HudModeOverlay GameSession::build_mode_overlay(bool capture_clean_photo) const {
  HudModeOverlay ov{};
  ov.is_showroom = showroom_mode;
  if (capture_clean_photo || sys.rewind_buf.is_rewinding_or_preview()) {
    ov.hide_all_hud = true;
    return ov;
  }
  if (!showroom_mode) {
    ov.abs_enabled = sys.assists_cfg.abs;
    ov.tcs_enabled = sys.assists_cfg.tcs;
    ov.stm_enabled = sys.assists_cfg.stm;
    ov.abs_active = sys.assists_cfg.abs && sys.last_assist_tel.abs_active;
    ov.tcs_active = sys.assists_cfg.tcs && sys.last_assist_tel.tcs_active;
    ov.stm_active = sys.assists_cfg.stm && sys.last_assist_tel.stm_active;
    ov.rpm_rate = player_rpm_rate;
    ov.last_lap_s = player_last_lap_s;
    const std::string cd_lbl = sys.race_flow.countdown_label();
    if (!cd_lbl.empty()) {
      ov.in_countdown = true;
      ov.countdown_digit = (cd_lbl == "3") ? 3 : ((cd_lbl == "2") ? 2 : ((cd_lbl == "1") ? 1 : 0));
      ov.countdown_remaining_s = std::max(
          0.0, (1.0 - double(sys.race_flow.countdown_progress_01())) * RaceFlowController::kCountdownDurationSec);
    }
    char abuf[96];
    const char* lstr = (sys.assists_cfg.suggested_line == SuggestedLineMode::kFull)          ? "FULL"
                       : (sys.assists_cfg.suggested_line == SuggestedLineMode::kBrakingOnly) ? "BRAKE"
                                                                                             : "OFF";
    std::snprintf(abuf, sizeof(abuf), "ABS:%s TCS:%s STM:%s LINE:%s +%d%%CR",
                  sys.assists_cfg.abs ? (sys.last_assist_tel.abs_active ? "ACT" : "ON") : "OFF",
                  sys.assists_cfg.tcs ? (sys.last_assist_tel.tcs_active ? "ACT" : "ON") : "OFF",
                  sys.assists_cfg.stm ? (sys.last_assist_tel.stm_active ? "ACT" : "ON") : "OFF", lstr,
                  difficulty_cr_bonus_pct(sys.assists_cfg));
    ov.assist_badge = abuf;
  }

  if (sys.photo_mode.active()) {
    ov.show_banner = true;
    ov.banner_title = sys.photo_mode.status_summary();
    ov.banner_detail = "WASD/MOUSE: ORBIT  Q/E: APERTURE  [/]: FOCUS  L: AF  T: HIDE CAR  F: PRESET  ENTER: SAVE";
    ov.banner_accent = ui::rgba(72, 188, 252, 255);
  } else if (sys.racing_line && sys.director.racer(0) && sys.director.racer(0)->missed_checkpoint &&
             sys.director.player_fade() == 0) {
    const double delay = sys.director.player_checkpoint_delay_s();
    const double rem_s = std::max(0.0, delay - sys.director.racer(0)->missed_checkpoint_timer_s);
    char mcbuf[128];
    std::snprintf(mcbuf, sizeof(mcbuf), "AUTO-RESET TO LAST CHECKPOINT IN %.1FS", rem_s);
    ov.show_banner = true;
    ov.banner_title = "MISSED CHECKPOINT - PRESS Y TO REWIND";
    ov.banner_detail = mcbuf;
    ov.banner_progress = std::clamp(float(rem_s / delay), 0.0f, 1.0f);
    ov.banner_accent = ui::rgba(236, 56, 48, 255);
  } else if (sys.replay_dir.is_active()) {
    ov.show_banner = true;
    char rtitle[96], rdet[128];
    std::snprintf(rtitle, sizeof(rtitle), "REPLAY DIRECTOR - %s (%.2fX)",
                  replay_camera_mode_name(sys.replay_dir.camera_mode()), sys.replay_dir.speed());
    std::snprintf(rdet, sizeof(rdet), "T=%.2FS / %.2FS  -  TV PODS: %zu  -  C: CAMERA  -  F7: EXIT",
                  sys.replay_dir.playback_time_s(), sys.replay_dir.end_time_s(), sys.replay_dir.track_cameras().size());
    ov.banner_title = rtitle;
    ov.banner_detail = rdet;
    ov.banner_progress = sys.replay_dir.normalized_time_01();
    ov.banner_accent = ui::rgba(56, 206, 134, 255);
  }
  title->populate_mode_overlay(*this, capture_clean_photo, ov);
  if (!ov.show_banner && !sys.pit_ctrls.empty()) {
    const PitBannerInfo pb = format_pit_banner(sys.pit_ctrls[0], sys.consumables[0]);
    if (pb.visible) {
      ov.show_banner = true;
      ov.banner_title = pb.title;
      ov.banner_detail = pb.detail;
      ov.banner_progress = pb.progress_01;
      ov.banner_accent = ui::rgba(232, 64, 48, 255);
    }
  }
  return ov;
}

void GameSession::update_cockpit_gauge_overlay(bool is_cockpit) {
  if (is_cockpit && sys.gauge_host.loaded() && !sys.gauge_host.rtt_rgba().empty() && !sys.vehicles.empty()) {
    const auto q =
        MultiGameCameraRig::compute_cockpit_gauge_quad(*sys.vehicles[0], sys.gpu_host.body_lift_y(player_asset_idx));
    (void)sys.gpu_host.update_cockpit_gauge_3d(q, sys.gauge_host.rtt_rgba(), DigitalGaugeRttHost::kRttWidth,
                                               DigitalGaugeRttHost::kRttHeight);
  } else {
    sys.gpu_host.clear_cockpit_gauge_3d();
  }
}

bool GameSession::should_show_rearview_mirror(bool is_cockpit_cam) const {
  if (showroom_mode || sys.photo_mode.active() || sys.replay_dir.is_active() || sys.game_shell.is_open() ||
      sys.rewind_buf.is_rewinding_or_preview()) {
    return false;
  }
  if (sys.ui4_host.active_screen() != MultiGameUiScreen::kHud) return false;
  if (is_cockpit_cam) return true;
  const DriveCameraMode m = sys.cam_rig.mode();
  return (m == DriveCameraMode::kCockpit || m == DriveCameraMode::kHood || m == DriveCameraMode::kBumper);
}

void GameSession::update_rearview_mirror(uint32_t w, uint32_t h, bool want_mirror) {
  if (!want_mirror || !sys.gpu_host.has_rearview_mirror() || sys.vehicles.empty()) {
    sys.gpu_host.set_rearview_mirror(false, nullptr, {0.0f, 0.0f, 0.0f});
    return;
  }
  float mx0 = 0.0f;
  float my0 = 0.0f;
  float mx1 = 0.0f;
  float my1 = 0.0f;
  std::array<float, 4> ndc{};
  compute_mirror_layout(w, h, mx0, my0, mx1, my1, ndc);
  float mirror_vp[16];
  std::array<float, 3> mirror_eye{};
  build_rearview_mirror_camera(*sys.vehicles[0], 4.0f, mirror_vp, mirror_eye);
  sys.gpu_host.set_rearview_mirror(true, mirror_vp, mirror_eye, ndc);
}

void GameSession::build_session_frame_hud(double anim_time_s, float dt_sec, const std::string& display_track_label,
                                          const std::string& cam_name, bool hide_hud, bool is_cockpit, bool want_mirror,
                                          const float* vp_opt, const std::array<float, 3>* eye_opt, ui::List& out_ui,
                                          bool* out_title_hud_drawn) {
  const auto mm_cars = build_minimap_markers();
  const std::string career_line = title->build_career_status(*this);
  const std::string radio_line = sys.audio_host.now_playing_label();
  const auto ui_vm = build_ui_view_model(career_line, radio_line, anim_time_s);
  HudModeOverlay mode_ov = build_mode_overlay(hide_hud);
  mode_ov.show_mirror = want_mirror;
  if (vp_opt && eye_opt) {
    const bool fullscreen_ov = !sys.game_shell.is_open() && is_fullscreen_overlay_screen(sys.ui4_host.active_screen());
    title->augment_mode_overlay_hud(*this, vp_opt, *eye_opt, fullscreen_ov, mode_ov);
  }
  SessionHudParams sp{};
  sp.renderer = &sys.renderer;
  sp.ui_bridge = &sys.ui_bridge;
  sp.gauge_host = &sys.gauge_host;
  sp.ui4_host = hide_hud ? nullptr : &sys.ui4_host;
  sp.ui_vm = &ui_vm;
  sp.dt_seconds = dt_sec;
  sp.vehicle = sys.vehicles[0].get();
  sp.consumables = &sys.consumables[0];
  sp.player_prog = sys.racing_line ? sys.director.racer(0) : nullptr;
  sp.minimap_line = sys.racing_line;
  sp.minimap_cars = mm_cars;
  sp.total_cars = total_cars;
  sp.total_laps = sys.racing_line ? sys.director.rules().total_laps : 1u;
  sp.tel_page = tel_page;
  sp.accent_rgba = caps.hud_accent_rgba;
  sp.suppress_showroom_dev_hud = caps.suppress_showroom_dev_hud;
  sp.active_hub = title->active_hub_name(*this);
  sp.badge = badge;
  sp.car_media = active_car_label;
  sp.track_label = display_track_label;
  sp.gpu_label = gpu_label;
  sp.cam_label = cam_name;
  sp.radio_label = radio_line;
  sp.vo_subtitle = sys.audio_host.active_vo_subtitle();
  sp.career_status = career_line;
  sp.mode_overlay = &mode_ov;
  sp.fb_w = fb_w;
  sp.fb_h = fb_h;
  sp.metric_units = live_metric_units;
  (void)is_cockpit;
  const TitleHudHooks hooks = title->make_title_hud_hooks(*this, anim_time_s);
  build_session_hud(sp, hooks, out_ui, out_title_hud_drawn);
  // Rewind overlay labels match FH2 retail Title Case (e.g. "Resume From Here", "Rewind Further", "Cancel").
  const bool rewind_active = sys.rewind_buf.is_rewinding_or_preview();
  const bool rewind_settling = !rewind_active && sys.rewind_buf.is_settling();
  if (sys.racing_line && !rewind_active && !sys.game_shell.is_open() &&
      sys.ui4_host.active_screen() == MultiGameUiScreen::kHud) {
    const auto alpha = static_cast<uint8_t>(255 * sys.director.player_fade());
    if (alpha) out_ui.rect(0, 0, float(fb_w), float(fb_h), ui::rgba(0, 0, 0, alpha));
  }
  if (!hide_hud && (rewind_active || rewind_settling)) {
    auto loc_label = [this](std::string_view table, std::string_view id, std::string_view fallback) -> std::string {
      if (auto res = loc.resolve_in_table(table, id); res && !res->empty()) return *res;
      return std::string(fallback);
    };
    const auto rstate = sys.rewind_buf.rewind_flow_state();
    Ui4RewindOverlayInput rw_in{};
    rw_in.paused_at_keyframe = (rstate == RewindFlowState::kPausedPreview);
    rw_in.rewinding = (rstate == RewindFlowState::kRewindingStep) ||
                      (rstate == RewindFlowState::kInactive && sys.rewind_buf.is_rewinding());
    rw_in.at_oldest_slot = (sys.rewind_buf.current_scrub_time_s() <= sys.rewind_buf.oldest_time_s() + 0.08);
    rw_in.loop_rewind = rw_in.rewinding && (sys.rewind_buf.rewind_step_seq() > 1u);
    rw_in.settling = rewind_settling;
    rw_in.allow_view_replay = true;
    rw_in.dt_sec = std::clamp(dt_sec, 0.0f, 0.1f);
    rw_in.label_rewinding = loc_label("HelpButtons", "IDS_REWINDING", "Rewinding");
    rw_in.label_resume = loc_label("HelpButtons", "IDS_Resume_From_Here", "Resume From Here");
    rw_in.label_rewind_further = loc_label("HelpButtons", "IDS_Rewind_Further", "Rewind Further");
    rw_in.label_view_replay = loc_label("InGame", "IDS_ViewReplay", "View Replay");
    rw_in.label_cancel = loc_label("HelpButtons", "IDS_Cancel", "Cancel");
    if (draw_ui4_rewind_overlay(out_ui, rw_in, fb_w, fb_h) && out_title_hud_drawn) {
      *out_title_hud_drawn = true;
    }
  }
  if (sys.cutscene_rt) {
    const auto ov = sys.cutscene_rt->overlay();
    if (ov.alpha > 0.001f) {
      const uint8_t r = static_cast<uint8_t>(std::clamp(ov.rgb[0], 0.0f, 1.0f) * 255.0f);
      const uint8_t g = static_cast<uint8_t>(std::clamp(ov.rgb[1], 0.0f, 1.0f) * 255.0f);
      const uint8_t b = static_cast<uint8_t>(std::clamp(ov.rgb[2], 0.0f, 1.0f) * 255.0f);
      const uint8_t a = static_cast<uint8_t>(std::clamp(ov.alpha, 0.0f, 1.0f) * 255.0f);
      out_ui.rect(0, 0, float(fb_w), float(fb_h), ui::rgba(r, g, b, a));
    }
  }
}

void GameSession::append_session_overlays(uint32_t rw, uint32_t rh, float elapsed_sec, double cpu_ms) {
  float right_inset = 0.0f;
  if (perf_overlay.open) {
    PerfOverlayInputs pin{};
    pin.renderer = &sys.renderer;
    pin.showroom = sys.gpu_host.showroom();
    pin.graphics = &sys.renderer.graphics_settings();
    pin.vehicle = sys.vehicles.empty() ? nullptr : sys.vehicles[0].get();
    pin.viewport_w = rw;
    pin.viewport_h = rh;
    pin.scale = 1.0f;
    pin.resident_cells = uint32_t(sys.gpu_host.world_chunk_count());
    pin.streaming_active = sys.gpu_host.is_async_world_streaming();
    pin.metric_units = live_metric_units;
    pin.headless = false;
    pin.now_s = double(elapsed_sec);
    right_inset = append_shared_perf_overlay(perf_overlay, pin, ui_list);
  }
  if (sys.peripherals && sys.peripherals->frame_inspector_open()) {
    const double eff_cpu = (cpu_ms >= 0.0) ? cpu_ms : perf_overlay.last_cpu_ms;
    sys.peripherals->draw_frame_inspector(ui_list, sys.renderer, sys.gpu_host, rw, rh, eff_cpu, right_inset);
  }
}

bool GameSession::eval_cutscene_camera(float aspect, float dt_sec, float out_vp[16], std::array<float, 3>& out_eye,
                                       CameraProjParams& out_proj, std::string& out_cam_name) {
  if (!sys.cutscene_rt || !sys.cutscene_rt->active() || sys.vehicles.empty()) return false;
  (void)sys.cutscene_rt->update(double(dt_sec), false);
  if (!sys.cutscene_rt->active()) return false;
  const drive::Vec3 p = sys.vehicles[0]->position();
  const drive::Vec3 fwd = drive::rotate(sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  drive::CameraView cv{};
  if (!sys.cutscene_rt->camera({p.x, p.y, p.z}, std::atan2(fwd.x, fwd.z), cv)) return false;
  out_eye = {float(cv.eye[0]), float(cv.eye[1]), float(cv.eye[2])};
  const std::array<float, 3> tgt{float(cv.eye[0] + cv.forward[0] * 10.0), float(cv.eye[1] + cv.forward[1] * 10.0),
                                 float(cv.eye[2] + cv.forward[2] * 10.0)};
  const std::array<float, 3> up{float(cv.up[0]), float(cv.up[1]), float(cv.up[2])};
  const float fov_f = std::clamp(float(cv.fov_degrees), 20.0f, 110.0f);
  const float near_f = std::max(float(cv.near_clip), 0.05f);
  build_vulkan_camera_vp_with_up(out_eye, tgt, up, fov_f, aspect, near_f, 4500.0f, out_vp);
  out_proj = compute_vulkan_proj_params(fov_f, aspect, near_f, 4500.0f);
  out_cam_name = "CUTSCENE";
  return true;
}

}  // namespace carview
