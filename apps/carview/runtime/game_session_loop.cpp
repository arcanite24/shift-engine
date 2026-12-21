#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

#include "audio/multi_title_audio.h"
#include "drive_helpers_runtime.h"
#include "fmv/vfs_fmv_runner.h"
#include "render/render_depth.h"
#include "runtime/game_session.h"
#include "runtime/live_telemetry_writer.h"
#include "runtime/oracle_pad_source.h"
#include "runtime/parity_headless.h"
#include "runtime/perf_overlay_host.h"
#include "runtime/peripheral_host.h"
#include "runtime/playtest_session_host.h"
#include "screens/engine_pause_menu.h"
#include "screens/engine_settings_menu.h"
#include "ui/ui4_director_host.h"
#include "ui4_tree_export.h"
#include "windows_perf_policy.h"

namespace carview {

namespace {

void apply_vsync_substep_pll(double dt, bool allow_pll, double& sim_accum) {
  double step_add = dt;
  if (allow_pll) {
    const double mult = step_add / drive::Vehicle::kStep;
    const int n_steps = int(std::lround(mult));
    if (n_steps >= 1 && n_steps <= 4 && std::fabs(mult - double(n_steps)) <= 0.03 * double(n_steps)) {
      step_add = double(n_steps) * drive::Vehicle::kStep;
      if (sim_accum > 0.0 && sim_accum < drive::Vehicle::kStep) {
        sim_accum -= std::min(sim_accum, 0.00015);
      }
    }
  }
  sim_accum += step_add;
}

void eval_live_drive_camera(GameSession& s, float aspect, float dt_sec, float out_vp[16], std::array<float, 3>& out_eye,
                            CameraProjParams& out_proj, bool& out_is_cockpit, std::string& out_cam_name,
                            double* out_vp_d = nullptr, std::array<double, 3>* out_eye_d = nullptr) {
  const drive::Vehicle::Pose render_pose = s.blended_vehicle_pose(0u);
  CameraFrame cframe{};
  if (s.sys.drive_cam_stepped) {
    cframe = s.sys.drive_cam.evaluate(*s.sys.vehicles[0], render_pose, double(s.render_pose_alpha));
  } else {
    cframe = s.sys.drive_cam.update(*s.sys.vehicles[0], s.sys.ground, double(dt_sec), &render_pose);
    s.sys.drive_cam_stepped = true;
  }
  const std::array<double, 3> eye_d{cframe.eye[0], cframe.eye[1], cframe.eye[2]};
  const std::array<double, 3> tgt_d{cframe.target[0], cframe.target[1], cframe.target[2]};
  const std::array<double, 3> up_d{cframe.up[0], cframe.up[1], cframe.up[2]};
  const float fov_f = std::clamp(float(cframe.fov_deg), 20.0f, 110.0f);
  const float near_f = std::max(float(cframe.near_clip), 0.05f);
  constexpr float kFarZ = 4500.0f;
  out_eye = {float(eye_d[0]), float(eye_d[1]), float(eye_d[2])};
  if (out_eye_d) *out_eye_d = eye_d;
  out_is_cockpit = cframe.interior;
  out_cam_name = drive_camera_mode_name(s.sys.drive_cam.mode());
  double tmp_vp_d[16]{};
  build_vulkan_camera_vp_with_up_d(eye_d, tgt_d, up_d, fov_f, aspect, near_f, kFarZ, out_vp_d ? out_vp_d : tmp_vp_d,
                                   out_vp);
  out_proj = compute_vulkan_proj_params(fov_f, aspect, near_f, kFarZ);
}

void step_interactive_sim(GameSession& s, const MultiGameControlActions& actions, double dt, bool sim_paused,
                          bool blocking_flow_active, double& sim_accum) {
  if (!sim_paused && !blocking_flow_active && s.has_tod && s.tod_clock.speed_scale > 0.0 && dt > 0.0) {
    s.tod_clock.advance(dt, s.tod_state.time_speed);
    s.tod_state = s.tod_system.evaluate(s.tod_clock);
    s.title->calibrate_tod_state(s.tod_state);
    s.sky_sample = s.sky_model->evaluate(float(s.tod_clock.hour()));
    s.title->on_tod_hour_changed(s.tod_clock.hour());
  }
  if (s.showroom_mode) {
    s.render_pose_alpha = 1.0f;
    if (!sim_paused) {
      s.sys.showroom_cam.advance(float(dt));
      s.update_field_fx(float(dt));
    }
  } else if (s.sys.replay_dir.is_active()) {
    s.render_pose_alpha = 1.0f;
    if (!sim_paused) s.sys.replay_dir.step(dt);
  } else if (!sim_paused) {
    if (!blocking_flow_active && s.sys.assists_cfg.rewind_enabled && actions.rewind_trigger &&
        s.sys.rewind_buf.can_rewind()) {
      if (!s.sys.rewind_buf.is_rewinding_or_preview()) s.title->capture_pre_rewind_sidecar(s, s.vfx_time);
      (void)s.sys.rewind_buf.begin_rewind_step(4.5, 1.80);
    }
    if (s.sys.rewind_buf.is_rewinding_or_preview()) {
      auto vcopy = s.snapshot_vehicles_vec();
      RewindAuxSnapshot aux{};
      if (actions.rewind_confirm) {
        double resumed_t = s.vfx_time;
        (void)s.sys.rewind_buf.confirm_resume(vcopy, s.sys.consumables, s.sys.pit_ctrls, resumed_t, &aux);
        s.restore_vehicles_vec(vcopy);
        s.vfx_time = s.sim_elapsed_sec = resumed_t;
        s.title->restore_rewind_sidecar_at(s, resumed_t, /*truncate_after=*/true);
        s.sync_post_rewind_state(/*final_transition=*/true, sim_accum, drive::Vehicle::kStep);
      } else if (actions.rewind_cancel) {
        double restored_t = s.vfx_time;
        s.sys.rewind_buf.cancel_rewind(vcopy, s.sys.consumables, s.sys.pit_ctrls, restored_t, &aux);
        s.restore_vehicles_vec(vcopy);
        s.vfx_time = s.sim_elapsed_sec = restored_t;
        s.title->restore_pre_rewind_sidecar(s);
        s.sync_post_rewind_state(/*final_transition=*/true, sim_accum, drive::Vehicle::kStep);
      } else {
        (void)s.sys.rewind_buf.step_rewind_flow(dt, &vcopy, &s.sys.consumables, &s.sys.pit_ctrls, &aux);
        s.restore_vehicles_vec(vcopy);
        s.sim_elapsed_sec = s.sys.rewind_buf.current_scrub_time_s();
        s.title->restore_rewind_sidecar_at(s, s.sim_elapsed_sec, /*truncate_after=*/false);
        s.update_field_fx(float(dt));
        s.sync_post_rewind_state(/*final_transition=*/false, sim_accum, dt);
      }
    } else {
      apply_vsync_substep_pll(dt, !s.cfg->headless && !s.cfg->bench, sim_accum);
      int steps_this_frame = 0;
      drive::Input effective_in = actions.drive_input;
      if (s.sys.rewind_buf.is_settling()) {
        s.sys.rewind_buf.tick_settle(dt);
        effective_in.handbrake = false;
      }
      if (actions.clutch_hold) effective_in.clutch = std::max(effective_in.clutch, 1.0);
      if (s.sys.race_flow.controls_locked() || blocking_flow_active) {
        effective_in.throttle = 0.0;
        // Keep off-throttle hold below the 0.5 auto-reverse threshold so blocked/grid cars never drop into Reverse.
        effective_in.brake = 0.4;
        effective_in.handbrake = 1.0;
        effective_in.steer = 0.0;
        effective_in.shift = 0;
      }
      while (sim_accum >= drive::Vehicle::kStep && steps_this_frame < 8) {
        s.step_field(true, effective_in);
        effective_in.shift = 0;
        sim_accum -= drive::Vehicle::kStep;
        ++steps_this_frame;
      }
      s.render_pose_alpha = std::clamp(float(sim_accum / drive::Vehicle::kStep), 0.0f, 1.0f);
      if (s.sys.race_flow.state() != RaceFlowState::kIdle) {
        const auto* rp0 = s.sys.racing_line ? s.sys.director.racer(0) : nullptr;
        const uint32_t cur_lap = rp0 ? rp0->lap : 1u;
        const bool fin = rp0 ? rp0->finished : false;
        const uint32_t cur_pos = rp0 ? rp0->position : 1u;
        const double best_s =
            (rp0 && rp0->best_lap_s > 1.0) ? rp0->best_lap_s : (rp0 ? std::max(1.0, rp0->current_lap_s) : 82.45);
        const bool clean = rp0 ? !rp0->dirty_lap : true;
        s.sys.race_flow.step(dt, cur_lap, fin, cur_pos, uint32_t(s.total_cars), best_s, clean);
        if (s.sys.race_flow.should_open_post_race()) {
          std::vector<std::string> rows{"1. PLAYER (" + s.active_car_label + ")"};
          for (size_t ri = 1; ri < std::min<size_t>(s.total_cars, 4u); ++ri) {
            char rbuf[96];
            std::snprintf(rbuf, sizeof(rbuf), "%zu. RIVAL #%zu (+%.2fs)", ri + 1u, ri, 0.75 * double(ri));
            rows.push_back(rbuf);
          }
          const PostRaceSummary sum = s.sys.race_flow.build_post_race_summary(
              s.sys.assists_cfg, s.sys.game_shell.driver_level(), s.sys.game_shell.driver_xp(), 2u, rows);
          const uint64_t total_award = sum.base_cr + sum.assist_bonus_cr + sum.clean_bonus_cr;
          s.title->on_post_race_award(s, cur_pos, uint32_t(s.total_cars), sum.base_cr, total_award, sum.xp_earned,
                                      clean);
          s.sys.game_shell.set_post_race(sum);
          s.sys.game_shell.open(ShellScreen::kPostRace);
        }
      }
    }
  }
  s.title->step_autovista(s, float(dt), -1, -1);
}

void evaluate_interactive_camera(GameSession& s, uint32_t rw, uint32_t rh, float dt_sec, float elapsed_sec,
                                 float out_vp[16], std::array<float, 3>& out_eye, CameraProjParams& out_proj,
                                 bool& out_is_cockpit, std::string& out_cam_name, double* out_vp_d,
                                 std::array<double, 3>* out_eye_d, bool& out_has_vp_d) {
  const float aspect = rh > 0 ? float(rw) / float(rh) : (16.0f / 9.0f);
  out_proj = compute_vulkan_proj_params(52.0f, aspect, 0.25f, 4500.0f);
  out_is_cockpit = false;
  out_has_vp_d = false;
  float title_near = 0.14f, title_far = 2500.0f;

  if (s.sys.photo_mode.active()) {
    const auto ppose = s.sys.photo_mode.evaluate_pose();
    out_eye = ppose.eye;
    out_cam_name = "PHOTO MODE";
    build_vulkan_camera_vp_with_up(ppose.eye, ppose.target, ppose.up, ppose.fovy_deg, aspect, ppose.near_z, ppose.far_z,
                                   out_vp);
    out_proj = compute_vulkan_proj_params(ppose.fovy_deg, aspect, ppose.near_z, ppose.far_z);
  } else if (s.eval_cutscene_camera(aspect, dt_sec, out_vp, out_eye, out_proj, out_cam_name)) {
    // Active in-engine VFS cutscene camera.
  } else if (s.title->eval_title_camera(s, rw, rh, out_vp, out_eye, title_near, title_far, out_cam_name)) {
    out_proj = extract_vulkan_proj_params(out_vp, title_near, title_far);
  } else if (s.sys.replay_dir.is_active()) {
    const auto rcars = s.sys.replay_dir.evaluate_cars();
    const ReplayCarPose focus = !rcars.empty() ? rcars[0] : capture_replay_car_pose(*s.sys.vehicles[0]);
    float track_s = 0.0f;
    if (s.sys.racing_line && !s.sys.racing_line->ai_line().points.empty()) {
      const auto& pts = s.sys.racing_line->ai_line().points;
      double best_d2 = 1e30, accum = 0.0;
      for (size_t k = 0; k < pts.size(); ++k) {
        if (k > 0)
          accum += std::hypot(double(pts[k].x) - double(pts[k - 1].x), double(pts[k].z) - double(pts[k - 1].z));
        const double d2 = (double(pts[k].x) - focus.pos[0]) * (double(pts[k].x) - focus.pos[0]) +
                          (double(pts[k].z) - focus.pos[2]) * (double(pts[k].z) - focus.pos[2]);
        if (d2 < best_d2) {
          best_d2 = d2;
          track_s = float(accum);
        }
      }
    }
    auto rview = s.sys.replay_dir.evaluate_camera(focus, track_s);
    drive::Hit ghit{};
    const double ray_top = std::max(rview.eye[1], focus.pos[1]) + 40.0;
    const bool hit_g =
        s.sys.ground && s.sys.ground->raycast({rview.eye[0], ray_top, rview.eye[2]}, {0.0, -1.0, 0.0}, 120.0, ghit);
    MultiGameReplayDirector::clamp_camera_above_ground(rview, focus, float(ray_top - ghit.distance), hit_g);
    out_eye = rview.eye;
    out_is_cockpit = rview.is_cockpit;
    out_cam_name = replay_camera_mode_name(s.sys.replay_dir.camera_mode());
    build_vulkan_camera_vp(rview.eye, rview.target, rview.fovy_deg, aspect, rview.near_z, rview.far_z, out_vp);
    out_proj = compute_vulkan_proj_params(rview.fovy_deg, aspect, rview.near_z, rview.far_z);
  } else if (s.showroom_mode) {
    const auto view = s.sys.showroom_cam.current_view();
    out_cam_name = s.sys.showroom_cam.status_label();
    const float gx = float(s.sys.vehicles[0]->position().x);
    const float gy = float(s.sys.vehicles[0]->position().y) + 0.55f;
    const float gz = float(s.sys.vehicles[0]->position().z);
    const float dist = std::hypot(view.eye[0] - gx, std::hypot(view.eye[1] - gy, view.eye[2] - gz));
    float sr_fov = 38.0f;
    if (s.sys.game_shell.is_open()) {
      out_eye = {gx + std::sin(0.62f) * 7.0f, gy + 1.35f, gz + std::cos(0.62f) * 7.0f};
    } else if (dist < 3.6f || dist > 18.0f) {
      const float ang = 0.65f + elapsed_sec * 0.25f;
      out_eye = {gx + std::sin(ang) * 5.6f, gy + 1.25f, gz + std::cos(ang) * 5.6f};
    } else {
      out_eye = view.eye;
      sr_fov = std::clamp(view.fovy_deg, 32.0f, 52.0f);
    }
    build_vulkan_camera_vp(out_eye, {gx, gy, gz}, sr_fov, aspect, 0.15f, 1200.0f, out_vp);
    out_proj = compute_vulkan_proj_params(sr_fov, aspect, 0.15f, 1200.0f);
  } else {
    eval_live_drive_camera(s, aspect, dt_sec, out_vp, out_eye, out_proj, out_is_cockpit, out_cam_name, out_vp_d,
                           out_eye_d);
    out_has_vp_d = true;
  }
}

bool pump_interactive_open_world_stream(GameSession& s) {
  if (s.showroom_mode || !s.backend || s.backend->kind() != world::WorldKind::kOpenWorld) return false;
  if (!s.sys.vehicles.empty() && !s.title->is_driving_input_blocked(s)) {
    const drive::Vec3 pos = s.sys.vehicles[0]->position(), vel = s.sys.vehicles[0]->velocity();
    (void)s.sys.gpu_host.request_async_world_stream(s.backend.get(), pos.x, pos.z, vel.x, vel.z,
                                                    kDefaultOpenWorldStreamRadiusM);
  }
  const drive::Ground* new_ground = nullptr;
  bool swapped = false;
  (void)s.sys.gpu_host.poll_async_world_stream(new_ground, &swapped);
  if (new_ground) {
    s.sys.ground = new_ground;
    s.uploaded_world_gen = s.backend->visual_generation();
  }
  return swapped;
}

void record_interactive_frame_perf(GameSession& s, double elapsed_sec, double sim_ms, double stream_ms, double hud_ms,
                                   double work_ms, double paced_frame_ms, double draw_ms) {
  const double gpu_wait_ms = std::max(0.0, s.sys.renderer.last_submit_wait_ms());
  const double present_ms = std::max(0.0, draw_ms - gpu_wait_ms);
  const double cpu_ms = std::max(0.0, work_ms - gpu_wait_ms);
  s.perf_overlay.record_frame(s.sys.renderer, cpu_ms, paced_frame_ms);
  if (work_ms >= 30.0) {
    const std::pair<double, const char*> stages[] = {
        {present_ms, "prs"}, {sim_ms, "sim"}, {stream_ms, "str"}, {hud_ms, "hud"}, {gpu_wait_ms, "gpuw"}};
    const auto best = std::max_element(std::begin(stages), std::end(stages),
                                       [](const auto& a, const auto& b) { return a.first < b.first; });
    s.perf_overlay.record_hitch(elapsed_sec, work_ms, best->second, sim_ms, stream_ms, hud_ms, gpu_wait_ms, present_ms);
  }
}

void pace_interactive_frame(GameSession& s, modern::FramePacer& frame_pacer) {
  const auto& gfx = s.sys.renderer.graphics_settings();
  const double desired_interval = modern::effective_frame_pacer_interval(gfx.fps_cap, s.perf_overlay.display_hz,
                                                                         gfx.vsync, s.sys.renderer.vsync_active());
  frame_pacer.set_interval(desired_interval);
#ifdef __EMSCRIPTEN__
  constexpr bool kIsWeb = true;
#else
  constexpr bool kIsWeb = false;
#endif
  const bool fifo_paces =
      modern::should_skip_cpu_pacer(s.sys.renderer.vsync_active(), gfx.fps_cap, s.perf_overlay.display_hz, kIsWeb);
  const double now_s = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
  const double wait_s = frame_pacer.wait_for(now_s);
  if (!fifo_paces && wait_s > 0.0002) SDL_DelayPrecise(Uint64(wait_s * 1e9));
}

void render_interactive_frame(GameSession& s, const MultiGameControlActions& actions, double dt, float elapsed_sec,
                              bool sim_paused, uint32_t& photo_seq, bool& running, double& out_hud_ms,
                              double& out_draw_ms, PlaytestSessionHost* playtest) {
  int ww = int(s.fb_w), wh = int(s.fb_h);
  SDL_GetWindowSizeInPixels(s.win, &ww, &wh);
  const uint32_t rw = uint32_t(std::max(1, ww)), rh = uint32_t(std::max(1, wh));
  s.fb_w = rw;
  s.fb_h = rh;

  float vp[16];
  double vp_d[16]{};
  std::array<float, 3> eye{};
  std::array<double, 3> eye_d{};
  bool has_vp_d = false;
  CameraProjParams cam_proj{};
  bool is_cockpit = false;
  std::string cam_name;
  evaluate_interactive_camera(s, rw, rh, float(dt), elapsed_sec, vp, eye, cam_proj, is_cockpit, cam_name, vp_d, &eye_d,
                              has_vp_d);

  const MultiGameUiScreen scr = s.sys.ui4_host.active_screen();
  const bool fullscreen_ov = !s.sys.game_shell.is_open() && is_fullscreen_overlay_screen(scr);
  const bool want_mirror = !s.title->is_autovista_active(s) && !fullscreen_ov &&
                           s.should_show_rearview_mirror(is_cockpit) && s.sys.gpu_host.has_rearview_mirror();
  const std::string display_track = s.resolve_track_label(s.track_label, s.track_label);

  const auto hud_t0 = std::chrono::steady_clock::now();
  ui4_director_host().set_active_renderer(&s.sys.renderer), ui4_director_host().clear_pending_gpu_ui4();
  const float flow_dt = (sim_paused && !s.title->is_driving_input_blocked(s)) ? 0.0f : float(dt);
  if (s.title->step_and_render_blocking_flow(s, flow_dt, rw, rh, s.ui_list)) {
    // Fullscreen blocking flow stage rendered directly.
  } else if (s.settings_menu && s.settings_menu->is_open()) {
    s.ui_list.clear();
    s.settings_menu->render(s.ui_list, rw, rh, s.badge);
  } else if (s.pause_menu && s.pause_menu->is_open()) {
    s.ui_list.clear();
    s.pause_menu->render(s.ui_list, rw, rh);
  } else if (s.sys.game_shell.is_open()) {
    s.ensure_shell_visible_artwork();
    s.ui_list.clear();
    if (!s.title->render_title_shell_screen(s, double(elapsed_sec), rw, rh, s.ui_list)) {
      s.sys.game_shell.render(s.ui_list, rw, rh, display_track, s.active_car_label);
    }
  } else if (s.title->render_title_hud_override(s, double(elapsed_sec), rw, rh, vp, s.ui_list)) {
    // Title custom HUD override rendered directly.
  } else {
    bool title_hud_drawn = false;
    s.build_session_frame_hud(double(elapsed_sec), float(dt), display_track, cam_name, /*hide_hud=*/false, is_cockpit,
                              want_mirror, vp, &eye, s.ui_list, &title_hud_drawn);
    s.title->render_post_hud_overlays(s, double(elapsed_sec), rw, rh, s.ui_list);
    const std::string cd_label = s.sys.race_flow.countdown_label();
    if (!cd_label.empty() && scr == MultiGameUiScreen::kHud && !title_hud_drawn) {
      s.sys.game_shell.render_countdown_overlay(s.ui_list, rw, rh, cd_label, s.sys.race_flow.countdown_progress_01(),
                                                s.caps.hud_accent_rgba);
    }
  }

  s.append_session_overlays(rw, rh, elapsed_sec);
  if (playtest) playtest->append_hud_badge(s.ui_list, rw, rh, double(elapsed_sec));
  s.last_ui_hits.assign(s.ui_list.hits().begin(), s.ui_list.hits().end());
  s.flush_ui_atlas_patches();
  s.sys.renderer.set_ui(s.ui_list.items());
  out_hud_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - hud_t0).count();
  s.update_cockpit_gauge_overlay(is_cockpit);
  s.update_rearview_mirror(rw, rh, want_mirror);

  const float frame_dt_f = sim_paused ? 0.0f : float(dt);
  s.sync_frame_tod_and_tunnel(frame_dt_f, /*snap_zones=*/false);
  const auto poses = s.build_poses_with_fx(is_cockpit, frame_dt_f);
  sync_multi_game_motion_objects(s.sys.renderer, poses, s.sys.car_half_extents);
  s.sys.gpu_host.set_frame_state(vp, eye, s.sky_sample, poses, s.has_tod ? &s.tod_state : nullptr, elapsed_sec,
                                 has_vp_d ? vp_d : nullptr, has_vp_d ? &eye_d : nullptr);
  s.push_frame_vfx(eye, elapsed_sec);
  s.sys.renderer.set_camera_projection(cam_proj.near_z, cam_proj.far_z, cam_proj.proj00, cam_proj.proj11);
  const float* mv_vp = s.sys.gpu_host.model_view_projection();
  s.sys.renderer.set_camera_vp(mv_vp ? mv_vp : vp);
  s.sync_post_and_lut(vp, cam_proj, is_cockpit, frame_dt_f, elapsed_sec);

  if (s.sys.photo_mode.active() && actions.photo_capture) {
    s.ui_list.clear();
    s.flush_ui_atlas_patches();
    s.sys.renderer.set_ui(s.ui_list.items());
    FrameConstants pfc{};
    std::vector<uint8_t> prgba;
    std::string perr;
    if (s.sys.renderer.render_offscreen(pfc, rw, rh, prgba, perr)) {
      for (size_t pi = 3; pi < prgba.size(); pi += 4) prgba[pi] = 255;
      MultiGamePhotoMode::apply_photo_grade_rgba(prgba.data(), rw, rh, s.sys.photo_mode.settings());
      char fname[128];
      std::snprintf(fname, sizeof(fname), "shift_photo_%03u.png", ++photo_seq);
      if (stbi_write_png(fname, int(rw), int(rh), 4, prgba.data(), int(rw * 4u))) {
        if (s.title) s.title->on_photo_captured(s, fname);
        std::printf("[%s] photo-wrote %s (%ux%u, preset=%s)\n", s.badge.c_str(), fname, rw, rh,
                    photo_filter_preset_name(s.sys.photo_mode.settings().preset));
      }
    }
  }

  FrameConstants dummy_fc{};
  std::string derr;
  const auto draw_t0 = std::chrono::steady_clock::now();
  if (!s.sys.renderer.draw_frame(dummy_fc, derr)) {
    std::fprintf(stderr, "carview(%s): draw_frame failed: %s\n", s.game_id.c_str(), derr.c_str());
    running = false;
  }
  out_draw_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - draw_t0).count();
}

void step_headless_parity_sim(GameSession& s, int step, int total_steps, int rewind_start, int replay_start,
                              bool interactive_player, const drive::Input& input, double& driven_m,
                              double& peak_spd_mps) {
  if (s.title->is_autovista_active(s)) {
    s.title->step_autovista(s, float(drive::Vehicle::kStep), step, total_steps);
    s.update_field_fx(float(drive::Vehicle::kStep));
  } else if (s.showroom_mode) {
    s.sys.showroom_cam.advance(float(drive::Vehicle::kStep));
    s.update_field_fx(float(drive::Vehicle::kStep));
  } else if (s.cfg->rewind_demo && step >= rewind_start && s.sys.rewind_buf.can_rewind()) {
    if (!s.sys.rewind_buf.is_rewinding()) (void)s.sys.rewind_buf.begin_rewind();
    auto vcopy = s.snapshot_vehicles_vec();
    (void)s.sys.rewind_buf.step_rewind(drive::Vehicle::kStep, vcopy, s.sys.consumables, s.sys.pit_ctrls);
    s.restore_vehicles_vec(vcopy);
    s.update_field_fx(float(drive::Vehicle::kStep));
    s.sys.drive_cam.step_substep(*s.sys.vehicles[0], s.sys.ground, drive::Vehicle::kStep);
    s.sys.drive_cam_stepped = true;
  } else if (s.cfg->replay_demo && step >= replay_start) {
    if (!s.sys.replay_dir.is_active()) (void)s.sys.replay_dir.enter_replay();
    s.sys.replay_dir.step(drive::Vehicle::kStep);
  } else {
    s.step_field(interactive_player, input);
    if (s.cfg->pit_demo && !s.sys.pit_ctrls.empty() && s.sys.pit_ctrls[0].state == drive::PitState::kPitEntry &&
        step >= std::max(1, total_steps / 2)) {
      s.sys.pit_ctrls[0].state = drive::PitState::kPitServicing;
      s.sys.pit_ctrls[0].service_timer_s = 1.8;
    }
  }
  if (!s.sys.vehicles.empty()) {
    const double cur_rpm = s.sys.vehicles[0]->rpm();
    if (s.have_prev_player_rpm) {
      s.player_rpm_rate = std::clamp((cur_rpm - s.prev_player_rpm) / drive::Vehicle::kStep, -30000.0, 30000.0);
    }
    s.prev_player_rpm = cur_rpm;
    s.have_prev_player_rpm = true;
    const double spd_abs = std::fabs(s.sys.vehicles[0]->speed());
    driven_m += spd_abs * drive::Vehicle::kStep;
    peak_spd_mps = std::max(peak_spd_mps, spd_abs);
  }
}

void eval_headless_parity_camera(GameSession& s, int step, const drive::CameraView* lock_view,
                                 MultiGameParityFrame& out) {
  const float aspect = s.fb_h > 0 ? float(s.fb_w) / float(s.fb_h) : (16.0f / 9.0f);
  CameraProjParams cp = compute_vulkan_proj_params(52.0f, aspect, 0.25f, 4500.0f);
  float t_near = 0.14f, t_far = 2500.0f;
  out.has_vp_d = false;
  if (lock_view) {
    out.eye_d = {lock_view->eye[0], lock_view->eye[1], lock_view->eye[2]};
    out.eye = {float(out.eye_d[0]), float(out.eye_d[1]), float(out.eye_d[2])};
    const std::array<double, 3> tgt_d{lock_view->eye[0] + lock_view->forward[0] * 10.0,
                                      lock_view->eye[1] + lock_view->forward[1] * 10.0,
                                      lock_view->eye[2] + lock_view->forward[2] * 10.0};
    const std::array<double, 3> up_d{lock_view->up[0], lock_view->up[1], lock_view->up[2]};
    build_vulkan_camera_vp_with_up_d(out.eye_d, tgt_d, up_d, float(lock_view->fov_degrees), aspect,
                                     float(lock_view->near_clip), 4500.0f, out.vp_d, out.vp);
    out.has_vp_d = true;
    cp = compute_vulkan_proj_params(float(lock_view->fov_degrees), aspect, float(lock_view->near_clip), 4500.0f);
    out.cam_name = "LOCKED";
  } else if (s.cfg->photo_mode) {
    const drive::Vec3 p = s.sys.vehicles[0]->position();
    const drive::Vec3 fwd = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
    s.sys.photo_mode.set_ground_floor_y(float(p.y));
    s.sys.photo_mode.enter({float(p.x), float(p.y), float(p.z)}, float(std::atan2(fwd.x, fwd.z)), 0.72f, 5.4f, 1.35f);
    s.sys.photo_mode.adjust_roll(-4.5f);
    const auto ppose = s.sys.photo_mode.evaluate_pose();
    out.eye = ppose.eye;
    out.cam_name = "PHOTO MODE";
    build_vulkan_camera_vp_with_up(ppose.eye, ppose.target, ppose.up, ppose.fovy_deg, aspect, ppose.near_z, ppose.far_z,
                                   out.vp);
    cp = compute_vulkan_proj_params(ppose.fovy_deg, aspect, ppose.near_z, ppose.far_z);
  } else if (s.title->eval_title_camera(s, s.fb_w, s.fb_h, out.vp, out.eye, t_near, t_far, out.cam_name)) {
    cp = extract_vulkan_proj_params(out.vp, t_near, t_far);
  } else if (s.showroom_mode) {
    const auto view = s.sys.showroom_cam.current_view();
    out.cam_name = s.sys.showroom_cam.status_label();
    const float gx = float(s.sys.vehicles[0]->position().x);
    const float gy = float(s.sys.vehicles[0]->position().y) + 0.55f;
    const float gz = float(s.sys.vehicles[0]->position().z);
    const float ang = 0.65f + float(double(step) * drive::Vehicle::kStep) * 0.25f;
    out.eye = s.sys.game_shell.is_open()
                  ? std::array<float, 3>{gx + std::sin(0.62f) * 7.0f, gy + 1.35f, gz + std::cos(0.62f) * 7.0f}
                  : std::array<float, 3>{gx + std::sin(ang) * 5.6f, gy + 1.25f, gz + std::cos(ang) * 5.6f};
    const float sr_fov = std::clamp(view.fovy_deg, 32.0f, 52.0f);
    build_vulkan_camera_vp(out.eye, {gx, gy, gz}, sr_fov, aspect, 0.15f, 1200.0f, out.vp);
    cp = compute_vulkan_proj_params(sr_fov, aspect, 0.15f, 1200.0f);
  } else {
    eval_live_drive_camera(s, aspect, 0.0f, out.vp, out.eye, cp, out.is_cockpit, out.cam_name, out.vp_d, &out.eye_d);
    out.has_vp_d = true;
  }
  out.near_z = cp.near_z;
  out.far_z = cp.far_z;
  out.proj00 = cp.proj00;
  out.proj11 = cp.proj11;
}

double ms_since(std::chrono::steady_clock::time_point t0) {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void update_interactive_rpm_lap_and_peripherals(GameSession& s, double dt, bool rumble_paused) {
  if (s.sys.peripherals && !s.sys.vehicles.empty()) {
    const uint64_t now_ns = SDL_GetTicksNS();
    s.sys.peripherals->step_post_physics(
        *s.sys.vehicles[0], s.sys.drive_cam.rig(), s.sys.input_host.active_gamepads(), !rumble_paused, dt, now_ns,
        uint32_t(now_ns / 1000000ULL), double(s.sys.last_rumble_lo) / 65535.0, double(s.sys.last_rumble_hi) / 65535.0);
  }
  if (!s.sys.vehicles.empty()) {
    const double cur_rpm = s.sys.vehicles[0]->rpm();
    s.player_rpm_rate =
        (s.have_prev_player_rpm && dt > 1e-4) ? std::clamp((cur_rpm - s.prev_player_rpm) / dt, -30000.0, 30000.0) : 0.0;
    s.prev_player_rpm = cur_rpm;
    s.have_prev_player_rpm = true;
  }
  if (const auto* rp0 = s.sys.racing_line ? s.sys.director.racer(0) : nullptr) {
    if (rp0->lap > s.prev_player_lap) {
      s.player_last_lap_s = (s.prev_player_lap_s > 0.5)
                                ? s.prev_player_lap_s
                                : (rp0->best_lap_s > 0.5 ? rp0->best_lap_s : s.player_last_lap_s);
      s.prev_player_lap = rp0->lap;
    }
    s.prev_player_lap_s = rp0->current_lap_s;
  }
}

}  // namespace

int GameSession::run_interactive_loop() {
  sys.input_host.init();
  sys.input_host.set_steering_mode(int(sys.assists_cfg.steering_mode));
  OraclePadSource oracle_pad;
  (void)oracle_pad.init_from_env("Local\\" + badge + "OraclePad");
  LiveTelemetryWriter live_tel;
  if (!cfg->physics_jsonl_path.empty()) (void)live_tel.open(cfg->physics_jsonl_path);
  PlaytestSessionHost playtest;
  playtest.start(*this);
  if (sys.input_host.has_gamepad()) {
    std::printf("[%s] input: gamepad connected (%s)\n", badge.c_str(), sys.input_host.gamepad_name().c_str());
  }
  if (win) {
    SDL_ShowWindow(win);
    SDL_PumpEvents();
  }
  bool running = true;
  uint32_t frames = 0, photo_seq = 0;
  int prev_gear = sys.vehicles.empty() ? 1 : sys.vehicles[0]->gear();
  using Clock = std::chrono::steady_clock;
  auto prev_clock = Clock::now();
  modern::FramePacer frame_pacer;
  double sim_accum = 0.0;
  float elapsed_sec = 0.0f;
  last_radio_label.clear();

  while (running) {
    const auto now_clock = Clock::now();
    const double dt = std::clamp(std::chrono::duration<double>(now_clock - prev_clock).count(), 0.0, 0.05);
    prev_clock = now_clock;
    elapsed_sec += float(dt);

    MultiGameControlActions actions{};
    bool post_race_restart_key = false;
    const auto input_t0 = Clock::now();
    process_interactive_input(actions, running, float(dt), photo_seq, post_race_restart_key, &oracle_pad);
    const double input_ms = ms_since(input_t0);

    const MultiGameUiScreen scr = sys.ui4_host.active_screen();
    const bool blocking_flow_active = title->is_driving_input_blocked(*this);
    const bool sim_paused = (scr == MultiGameUiScreen::kPause) || (scr == MultiGameUiScreen::kControls) ||
                            (scr == MultiGameUiScreen::kPreRace) || (scr == MultiGameUiScreen::kPostRace) ||
                            (scr == MultiGameUiScreen::kMapOrSeason && title->pause_sim_on_map_overlay()) ||
                            sys.photo_mode.active() || sys.game_shell.is_open() ||
                            (pause_menu && pause_menu->is_open()) || (settings_menu && settings_menu->is_open());
    const auto sim_t0 = Clock::now();
    step_interactive_sim(*this, actions, dt, sim_paused, blocking_flow_active, sim_accum);
    const bool rumble_paused = sim_paused || blocking_flow_active || showroom_mode || sys.replay_dir.is_active() ||
                               sys.rewind_buf.is_rewinding_or_preview();
    step_gamepad_rumble(dt, rumble_paused, actions.drive_input);
    const double sim_ms = ms_since(sim_t0);
    const auto stream_t0 = Clock::now();
    const bool world_swapped = pump_interactive_open_world_stream(*this);
    const double stream_ms = ms_since(stream_t0);
    update_interactive_rpm_lap_and_peripherals(*this, dt, rumble_paused);

    const auto audio_t0 = Clock::now();
    const audio::LiveAudioTelemetry atel = build_live_audio_telemetry(actions.drive_input.handbrake);
    if (atel.gear != prev_gear) sys.audio_host.mixer().trigger_gearshift_pop(), prev_gear = atel.gear;
    sys.audio_host.update(atel, float(dt));
    if (!sys.vehicles.empty()) title->push_vehicle_audio(*this, *sys.vehicles[0]);
    const double audio_ms = ms_since(audio_t0);

    double hud_ms = 0.0, draw_ms = 0.0;
    playtest.prepare_and_poll_bug_mark(*this, double(elapsed_sec), sim_paused);
    render_interactive_frame(*this, actions, dt, elapsed_sec, sim_paused, photo_seq, running, hud_ms, draw_ms,
                             &playtest);
    sys.gpu_host.note_frame_presented(frames);
    const double work_ms = ms_since(now_clock);
    pace_interactive_frame(*this, frame_pacer);
    const double paced_frame_ms = ms_since(now_clock);
    record_interactive_frame_perf(*this, double(elapsed_sec), sim_ms, stream_ms, hud_ms, work_ms, paced_frame_ms,
                                  draw_ms);
    playtest.record_frame_and_capture(*this, {double(elapsed_sec), work_ms, paced_frame_ms, input_ms, sim_ms, stream_ms,
                                              audio_ms, hud_ms, sim_paused, world_swapped});
    if (live_tel.is_open()) {
      LiveTelemetrySample tel{};
      tel.elapsed_s = double(elapsed_sec), tel.frame = frames;
      tel.screen = multi_game_ui_screen_name(sys.ui4_host.active_screen()), tel.shell_open = sys.game_shell.is_open();
      tel.car_media = car_stats.media_name, tel.xma_engine = sys.audio_host.using_real_xma_engine();
      tel.radio_label = last_radio_label, tel.frame_ms = paced_frame_ms, tel.work_ms = work_ms;
      tel.sim_ms = sim_ms, tel.stream_ms = stream_ms, tel.hud_ms = hud_ms, tel.draw_ms = draw_ms;
      tel.world_swapped = world_swapped;
      live_tel.write_interactive_sample(tel, sys.vehicles.empty() ? nullptr : sys.vehicles.front().get(), sys.renderer,
                                        sys.gpu_host);
    }
    if (++frames >= cfg->window_frames_limit && cfg->window_frames_limit > 0) running = false;
  }

  playtest.finish();
  live_tel.close();
  oracle_pad.shutdown();
  title->save_session(*this);
  title->shutdown_title_audio(*this);
  stop_gamepad_rumble();
  if (sys.peripherals) sys.peripherals->shutdown(sys.input_host.active_gamepads());
  sys.input_host.shutdown();
  sys.gpu_host.shutdown_async_world_stream();
  sys.renderer.wait_idle();
  sys.gpu_host.shutdown();
  return 0;
}

int GameSession::run_headless_loop() {
  render_pose_alpha = 1.0f;
  const double total_sec = std::clamp(cfg->seconds > 0.0 ? cfg->seconds : 1.5, 0.05, 60.0);
  const int total_steps = std::max(1, int(std::round(total_sec / drive::Vehicle::kStep)));
  const int rewind_start = cfg->rewind_demo ? std::max(12, int(total_steps * 0.65)) : total_steps + 1;
  const int replay_start = cfg->replay_demo ? std::max(12, int(total_steps * 0.65)) : total_steps + 1;
  double driven_m = 0.0, peak_spd_mps = 0.0;

  MultiGameHeadlessParityCallbacks parity_cb;
  parity_cb.step_sim = [&](int step, bool interactive_player, const drive::Input& input) {
    step_headless_parity_sim(*this, step, total_steps, rewind_start, replay_start, interactive_player, input, driven_m,
                             peak_spd_mps);
  };
  parity_cb.eval_camera = [&](int step, const drive::CameraView* lock_view, MultiGameParityFrame& out) {
    eval_headless_parity_camera(*this, step, lock_view, out);
  };
  parity_cb.build_ui = [&](int step, const MultiGameParityFrame& cam, ui::List& out_ui,
                           std::vector<Fh1UiTextNode>& out_nodes) {
    const std::string display_track = resolve_track_label(track_label, track_label);
    const double t_s = double(step) * drive::Vehicle::kStep;
    if (sys.game_shell.is_open() && !cfg->photo_mode) {
      ensure_shell_visible_artwork();
      if (!title->render_title_shell_screen(*this, t_s, fb_w, fb_h, out_ui)) {
        sys.game_shell.render(out_ui, fb_w, fb_h, display_track, active_car_label);
      }
      out_nodes.push_back({"shell/active", active_car_label, {0.0f, 0.0f, float(fb_w), float(fb_h)}, true, "shell"});
      return;
    }
    const bool want_mirror =
        !cam.hide_hud && should_show_rearview_mirror(cam.is_cockpit) && sys.gpu_host.has_rearview_mirror();
    build_session_frame_hud(t_s, float(drive::Vehicle::kStep), display_track, cam.cam_name, cam.hide_hud,
                            cam.is_cockpit, want_mirror, nullptr, nullptr, out_ui);
    export_real_ui4_nodes(out_ui.items(), sys.ui4_host.active_scene_name(), fb_w, fb_h, out_nodes);
  };
  parity_cb.render_frame = [&](int step, const MultiGameParityFrame& cam, const ui::List& ui_items,
                               std::vector<uint8_t>& out_rgba, std::string& rerr) -> bool {
    flush_ui_atlas_patches();
    sys.renderer.set_ui(ui_items.items());
    update_cockpit_gauge_overlay(cam.is_cockpit);
    update_rearview_mirror(fb_w, fb_h, !cam.hide_hud && should_show_rearview_mirror(cam.is_cockpit));
    sync_frame_tod_and_tunnel(0.0f, /*snap_zones=*/true);
    const auto poses = build_poses_with_fx(cam.is_cockpit, 0.0f);
    sync_multi_game_motion_objects(sys.renderer, poses, sys.car_half_extents);
    const float shot_t = float(double(step) * drive::Vehicle::kStep);
    sys.gpu_host.set_frame_state(cam.vp, cam.eye, sky_sample, poses, has_tod ? &tod_state : nullptr, shot_t,
                                 cam.has_vp_d ? cam.vp_d : nullptr, cam.has_vp_d ? &cam.eye_d : nullptr);
    push_frame_vfx(cam.eye, shot_t);
    sys.renderer.set_camera_projection(cam.near_z, cam.far_z, cam.proj00, cam.proj11);
    sys.renderer.set_camera_vp(cam.vp);
    sync_post_and_lut(cam.vp, {cam.near_z, cam.far_z, cam.proj00, cam.proj11}, cam.is_cockpit, 0.0f, shot_t);
    FrameConstants dummy_fc{};
    if (!sys.renderer.render_offscreen(dummy_fc, fb_w, fb_h, out_rgba, rerr)) return false;
    if (cfg->photo_mode)
      MultiGamePhotoMode::apply_photo_grade_rgba(out_rgba.data(), fb_w, fb_h, sys.photo_mode.settings());
    return true;
  };
  parity_cb.sample_audio = [&](bool hb) { return build_live_audio_telemetry(hb); };
  parity_cb.write_audio_wav = [&](const std::filesystem::path& wav_p,
                                  const std::vector<audio::LiveAudioTelemetry>& frames, std::string& summary) -> bool {
    audio::MultiTitleAudioStats astats{};
    std::string aerr;
    if (!sys.audio_host.render_wav_capture(wav_p, frames, drive::Vehicle::kStep, &astats, &aerr)) {
      std::fprintf(stderr, "[%s] audio-out failed: %s\n", badge.c_str(), aerr.c_str());
      return false;
    }
    summary = "audio-wrote " + wav_p.string() + " (" + std::to_string(astats.total_frames) + " frames @ " +
              std::to_string(astats.sample_rate) +
              "Hz, real_xma=" + (sys.audio_host.using_real_xma_engine() ? "1" : "0") + ")";
    return true;
  };
  parity_cb.set_ui_screen = [&](MultiGameUiScreen s) { sys.ui4_host.set_screen(s); };
  parity_cb.get_ui_screen = [&]() { return sys.ui4_host.active_screen(); };
  parity_cb.player_vehicle = [&]() -> const drive::Vehicle* {
    return sys.vehicles.empty() ? nullptr : sys.vehicles[0].get();
  };
  parity_cb.export_profile = [&](const std::filesystem::path& out_dir) {
    title->export_profile(*this, out_dir, driven_m, peak_spd_mps);
  };
  title->attach_parity_hooks(*this, parity_cb);
  const int rc = run_multi_game_headless_parity(*cfg, sys.renderer, game_id, badge, fb_w, fb_h, parity_cb);
  title->shutdown_title_audio(*this);
  sys.gpu_host.shutdown_async_world_stream();
  sys.gpu_host.shutdown();
  return rc;
}

int run_game_session(const DriveConfig& cfg, const shift::IGameModule& game_module) {
  if (!cfg.menu_png.empty()) {
    UiFontCache font_cache;
    return run_headless_menu_dumps(cfg, font_cache);
  }
  const shift::GameDescriptor& desc = game_module.descriptor();
  auto director = create_title_session_director(desc.id, desc.format_family);
  if (!director) {
    std::fprintf(stderr, "carview: unsupported game id '%s'\n", desc.id.c_str());
    return 2;
  }

  GameSession session;
  session.title = std::move(director);
  int exit_code = 0;
  if (!session.init_all(cfg, game_module, exit_code)) {
    return exit_code;
  }
  if (const int intro_rc = run_vfs_play_intro_cli(cfg, session.vfs, session.game_id, session.badge); intro_rc >= 0) {
    session.title->shutdown_title_audio(session);
    session.sys.gpu_host.shutdown();
    return intro_rc;
  }
  return cfg.headless ? session.run_headless_loop() : session.run_interactive_loop();
}

}  // namespace carview
