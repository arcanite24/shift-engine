#include "drive/rumble.h"
#include "runtime/game_session.h"
#include "runtime/oracle_pad_source.h"
#include "runtime/peripheral_host.h"
#include "runtime/replay_persistence.h"
#include "runtime/session_damage.h"
#include "runtime/session_settings_applier.h"
#include "screens/engine_pause_menu.h"
#include "screens/engine_settings_menu.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace carview {

namespace {

static constexpr std::array<std::array<float, 3>, 8> kSwapFallbackPaints{{
    {0.80f, 0.10f, 0.12f},
    {0.10f, 0.36f, 0.86f},
    {0.94f, 0.72f, 0.08f},
    {0.92f, 0.92f, 0.94f},
    {0.14f, 0.64f, 0.28f},
    {0.95f, 0.42f, 0.08f},
    {0.22f, 0.24f, 0.28f},
    {0.58f, 0.14f, 0.76f},
}};

void handle_interactive_camera_and_swaps(GameSession& s, const MultiGameControlActions& actions, bool overlay_open) {
  if (!s.sys.game_shell.is_open() && !overlay_open && actions.hot_swap_track_delta != 0 && !s.showroom_mode &&
      !s.hot_swap_tracks.empty()) {
    const size_t n = s.hot_swap_tracks.size();
    s.hot_swap_track_idx = (s.hot_swap_track_idx + n + size_t(actions.hot_swap_track_delta > 0 ? 1 : n - 1)) % n;
    (void)s.reload_world_or_hub(s.hot_swap_tracks[s.hot_swap_track_idx], 3u);
  }
  const bool ui_blocking_cam =
      s.sys.game_shell.is_open() || (s.sys.ui4_host.active_screen() != MultiGameUiScreen::kHud);
  if (s.sys.photo_mode.active()) {
    if (actions.photo_cycle_preset) s.sys.photo_mode.cycle_preset(1);
    if (actions.drive_input.shift != 0) s.sys.photo_mode.adjust_aperture(actions.drive_input.shift > 0 ? 0.5f : -0.5f);
    if (actions.hot_swap_car_delta != 0) s.sys.photo_mode.adjust_focus(actions.hot_swap_car_delta > 0 ? 1.5f : -1.5f);
    if (actions.cycle_braking_line) s.sys.photo_mode.autofocus_to_anchor();
    if (actions.cycle_camera) s.sys.photo_mode.toggle_tracking();
    if (actions.cycle_telemetry) s.sys.photo_mode.toggle_hide_car();
    if (std::fabs(actions.orbit_yaw_delta) > 1e-4f || std::fabs(actions.orbit_pitch_delta) > 1e-4f) {
      s.sys.photo_mode.orbit(actions.orbit_yaw_delta, actions.orbit_pitch_delta);
    }
    if (std::fabs(actions.zoom_delta) > 1e-4f) s.sys.photo_mode.dolly(actions.zoom_delta);
    if (actions.drive_input.throttle > 0.1 || actions.drive_input.brake > 0.1 ||
        std::fabs(actions.drive_input.steer) > 0.1) {
      s.sys.photo_mode.pan_local(float(actions.drive_input.steer) * 0.08f,
                                 float(actions.drive_input.throttle - actions.drive_input.brake) * 0.08f, 0.0f);
    }
    return;
  } else if (!ui_blocking_cam && s.sys.replay_dir.is_active()) {
    if (actions.cycle_camera) s.sys.replay_dir.cycle_camera(1);
    if (std::fabs(actions.orbit_yaw_delta) > 1e-4f || std::fabs(actions.orbit_pitch_delta) > 1e-4f ||
        std::fabs(actions.zoom_delta) > 1e-4f) {
      s.sys.replay_dir.add_orbit(actions.orbit_yaw_delta, actions.orbit_pitch_delta, actions.zoom_delta);
    }
  } else if (!ui_blocking_cam && s.showroom_mode) {
    if (actions.cycle_camera) s.sys.showroom_cam.cycle_preset(1);
    if (std::fabs(actions.orbit_yaw_delta) > 1e-4f || std::fabs(actions.orbit_pitch_delta) > 1e-4f) {
      s.sys.showroom_cam.drag_orbit(actions.orbit_yaw_delta, actions.orbit_pitch_delta);
    }
    if (std::fabs(actions.zoom_delta) > 1e-4f) s.sys.showroom_cam.zoom(actions.zoom_delta);
  } else if (!ui_blocking_cam) {
    if (actions.cycle_camera) {
      s.sys.cam_rig.cycle_mode(1);
      s.sys.drive_cam.set_mode(s.sys.cam_rig.mode());
    }
    if (actions.direct_camera >= 0 && actions.direct_camera < 6) {
      const auto mode = static_cast<DriveCameraMode>(actions.direct_camera);
      s.sys.cam_rig.set_mode(mode);
      s.sys.drive_cam.set_mode(mode);
    }
    s.sys.cam_rig.set_look_back(actions.look_back);
    s.sys.drive_cam.set_look(actions.look_x, actions.look_y, actions.look_back);
    if (std::fabs(actions.orbit_yaw_delta) > 1e-4f || std::fabs(actions.orbit_pitch_delta) > 1e-4f ||
        std::fabs(actions.zoom_delta) > 1e-4f) {
      s.sys.cam_rig.add_orbit(actions.orbit_yaw_delta, actions.orbit_pitch_delta, actions.zoom_delta);
      s.sys.drive_cam.add_orbit(actions.orbit_yaw_delta, actions.orbit_pitch_delta, actions.zoom_delta);
    }
  }

  if (actions.hot_swap_car_delta != 0 && !s.swappable_cars.empty()) {
    const size_t n = s.swappable_cars.size();
    s.current_car_swap_idx = (s.current_car_swap_idx + n + size_t(actions.hot_swap_car_delta > 0 ? 1 : n - 1)) % n;
    const std::array<float, 3> fb_paint = s.caps.uses_third_party_procedural
                                              ? kSwapFallbackPaints[s.current_car_swap_idx % kSwapFallbackPaints.size()]
                                              : s.mat_profile.default_hero_paint;
    if (s.hot_swap_player_car(s.swappable_cars[s.current_car_swap_idx], /*apply_shell_upgrades=*/false)) {
      if (!s.sys.car_paints.empty()) {
        s.sys.car_paints[0] = resolve_oem_paint_for_car(s.catalog.get(), s.car_stats.media_name, fb_paint);
      }
      std::printf("[%s] hot-swap car -> %s (real_xma_engine=%d bank=%s)\n", s.badge.c_str(),
                  s.car_stats.media_name.c_str(), s.sys.audio_host.using_real_xma_engine() ? 1 : 0,
                  s.sys.audio_host.active_engine_bank_name().empty()
                      ? "-"
                      : s.sys.audio_host.active_engine_bank_name().c_str());
    }
  }
}

}  // namespace

void GameSession::dispatch_overlay_nav(ShellNavInput nav) {
  const MultiGameUiScreen scr = sys.ui4_host.active_screen();
  bool handled = false;
  title->on_overlay_nav(*this, static_cast<int>(scr), static_cast<int>(nav), handled);
  if (handled) return;

  if (scr == MultiGameUiScreen::kPause) {
    if (nav == ShellNavInput::kBack) sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
  } else if (scr == MultiGameUiScreen::kControls) {
    if (nav == ShellNavInput::kBack) {
      sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
      if (controls_return_to_pause) {
        controls_return_to_pause = false;
        open_engine_pause_menu();
      } else if (controls_return_to_shell) {
        controls_return_to_shell = false;
        sys.game_shell.open(ShellScreen::kMainMenu);
      }
    }
  } else if (scr == MultiGameUiScreen::kPreRace) {
    if (nav == ShellNavInput::kConfirm) {
      sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
      ShellStepResult r{};
      r.start_race = true;
      handle_shell_result(r);
    } else if (nav == ShellNavInput::kBack) {
      sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
    }
  } else if (scr == MultiGameUiScreen::kPostRace) {
    if (nav == ShellNavInput::kConfirm) {
      sys.game_shell.open(ShellScreen::kPostRace);
      const ShellStepResult r = sys.game_shell.handle_input(ShellNavInput::kConfirm);
      sys.game_shell.close();
      sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
      handle_shell_result(r);
      bool post_handled = false;
      title->on_overlay_nav(*this, static_cast<int>(scr), static_cast<int>(nav), post_handled);
    } else if (nav == ShellNavInput::kSecondary) {
      ShellStepResult r{};
      r.restart_race = true;
      handle_shell_result(r);
    } else if (nav == ShellNavInput::kBack) {
      sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
    }
  }
}

SessionSettingsTargets GameSession::make_settings_targets() {
  SessionSettingsTargets t{};
  t.renderer = &sys.renderer;
  t.showroom = sys.gpu_host.showroom();
  t.win = win;
  t.assists = &sys.assists_cfg;
  t.input_host = &sys.input_host;
  t.cam_rig = &sys.cam_rig;
  t.rewind_buf = &sys.rewind_buf;
  t.shell = &sys.game_shell;
  t.audio_host = &sys.audio_host;
  t.live_metric_units = &live_metric_units;
  t.live_audio_cfg = &live_audio_cfg;
  t.display_hz = double(perf_overlay.display_hz);
  t.on_assists_changed = [this]() { sync_assists_to_runtime(); };
  t.on_audio_changed = [this](const AudioConfig& cfg) { title->on_audio_settings_changed(*this, cfg); };
  return t;
}

void GameSession::open_engine_pause_menu() {
  if (!pause_menu) return;
  EnginePauseMenuConfig pcfg{};
  pcfg.title_label = "PAUSED";
  pcfg.subtitle = active_car_label.empty() ? badge : (badge + "  //  " + active_car_label);
  pcfg.in_race = (sys.race_flow.state() != RaceFlowState::kIdle);
  pcfg.showroom_mode = showroom_mode;
  pcfg.has_world_map = caps.allow_open_world_hubs;
  pcfg.has_festival_hub = !showroom_mode;
  pcfg.has_vehicle = !sys.vehicles.empty();
  pcfg.perf_overlay_open = perf_overlay.open;
  pause_menu->open(pcfg);
}

void GameSession::open_engine_settings_menu(bool return_to_pause) {
  if (!settings_menu) return;
  settings_return_to_pause = return_to_pause;
  if (pause_menu && pause_menu->is_open()) pause_menu->close();
  settings_menu->open(perf_overlay.open);
}

void GameSession::apply_engine_settings_result(const EngineSettingsStepResult& r) {
  if (r.toggle_perf_overlay) {
    perf_overlay.toggle(sys.renderer);
    if (settings_menu) settings_menu->set_perf_overlay_open(perf_overlay.open);
  }
  if ((r.apply_live || r.persist) && settings_menu) {
    std::string notice;
    (void)apply_session_settings_live(settings_menu->page(), make_settings_targets(), r.persist, &notice);
    sys.drive_cam.set_mode(sys.cam_rig.mode());
    if (!notice.empty()) settings_menu->set_notice(notice);
  }
  if (r.closed) {
    if (settings_menu && settings_menu->is_open()) settings_menu->close();
    if (settings_return_to_pause) {
      settings_return_to_pause = false;
      open_engine_pause_menu();
    }
  }
}

void GameSession::execute_engine_pause_action(EnginePauseAction act, bool& running) {
  switch (act) {
    case EnginePauseAction::kNone:
      break;
    case EnginePauseAction::kResume:
      if (pause_menu) pause_menu->close();
      break;
    case EnginePauseAction::kRestartOrReset:
      if (pause_menu) pause_menu->close();
      if (sys.race_flow.state() != RaceFlowState::kIdle) {
        ShellStepResult r{};
        r.restart_race = true;
        handle_shell_result(r);
      } else if (!sys.vehicles.empty()) {
        const drive::Vec3 p = sys.vehicles[0]->position();
        const drive::Vec3 fwd = drive::rotate(sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
        const double hdg = std::atan2(fwd.x, fwd.z);
        (void)place_vehicle_on_safe_road(backend ? &backend->collision() : nullptr, title->active_roads_for_surface(),
                                         *sys.vehicles[0], {p.x, p.y + 0.65, p.z}, hdg);
        if (sys.damage_host) sys.damage_host->repair_car(0u);
        sys.cam_rig.reset_smoothing(*sys.vehicles[0]);
        sys.drive_cam.reset();
        sys.drive_cam_stepped = false;
        sys.has_vehicle_poses_before = false;
      }
      break;
    case EnginePauseAction::kEngineSettings:
      open_engine_settings_menu(/*return_to_pause=*/true);
      break;
    case EnginePauseAction::kWorldMap:
      if (pause_menu) pause_menu->close();
      sys.game_shell.close();
      sys.ui4_host.set_screen(MultiGameUiScreen::kMapOrSeason);
      title->on_toggle_map_opened(*this);
      break;
    case EnginePauseAction::kFestivalHub:
      if (pause_menu) pause_menu->close();
      sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
      sys.game_shell.open(ShellScreen::kMainMenu);
      break;
    case EnginePauseAction::kPhotoMode:
      if (pause_menu) pause_menu->close();
      if (!sys.photo_mode.active() && !sys.vehicles.empty()) {
        const drive::Vec3 p = sys.vehicles[0]->position();
        const drive::Vec3 fwd = drive::rotate(sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
        sys.photo_mode.set_ground_floor_y(float(p.y));
        sys.photo_mode.enter({float(p.x), float(p.y), float(p.z)}, float(std::atan2(fwd.x, fwd.z)));
      }
      break;
    case EnginePauseAction::kControls:
      if (pause_menu) pause_menu->close();
      controls_return_to_pause = true;
      controls_return_to_shell = false;
      sys.ui4_host.set_screen(MultiGameUiScreen::kControls);
      break;
    case EnginePauseAction::kExitToDesktop:
      if (pause_menu) pause_menu->close();
      running = false;
      break;
  }
}

void dispatch_interactive_sdl_event(GameSession& s, const SDL_Event& ev, MultiGameControlActions& actions,
                                    bool& running, bool& post_race_restart_key, int cur_px_w, int cur_px_h) {
  if (ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED) s.sys.renderer.set_window_focused(true);
  if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) s.sys.renderer.set_window_focused(false);
  if (s.sys.peripherals) s.sys.peripherals->on_sdl_event(ev, s.sys.input_host.active_gamepads());
  const bool settings_open = s.settings_menu && s.settings_menu->is_open();
  const bool pause_open = s.pause_menu && s.pause_menu->is_open();
  if (settings_open && ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
    const bool was_cap = s.settings_menu->capturing_key();
    const EngineSettingsStepResult sr = s.settings_menu->handle_raw_key(int(ev.key.scancode), int(ev.key.key));
    if (was_cap || sr.apply_live || sr.persist || sr.closed || sr.toggle_perf_overlay) {
      s.apply_engine_settings_result(sr);
      return;
    }
  }
  if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat && ev.key.scancode == SDL_SCANCODE_F3) {
    s.sys.input_host.handle_event(ev, actions, true);
    return;
  }
  const bool overlay_open_ev = !s.sys.game_shell.is_open() && !pause_open && !settings_open &&
                               s.sys.ui4_host.active_screen() != MultiGameUiScreen::kHud;
  if (!pause_open && !settings_open) {
    bool consumed = false;
    s.title->on_sdl_event(s, ev, overlay_open_ev, cur_px_w, cur_px_h, running, consumed);
    if (consumed) return;
  }
  if (!s.sys.game_shell.is_open() && !pause_open && !settings_open &&
      s.sys.ui4_host.active_screen() == MultiGameUiScreen::kTitle) {
    const bool dk = (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat &&
                     (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER || ev.key.key == SDLK_SPACE));
    const bool dp = (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
                     (ev.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH || ev.gbutton.button == SDL_GAMEPAD_BUTTON_START));
    const bool dm = (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.which != SDL_TOUCH_MOUSEID &&
                     ev.button.button == SDL_BUTTON_LEFT);
    if (dk || dp || dm) {
      s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
      return;
    }
  }
  if (!s.sys.game_shell.is_open() && !pause_open && !settings_open &&
      s.sys.ui4_host.active_screen() == MultiGameUiScreen::kPostRace && ev.type == SDL_EVENT_KEY_DOWN &&
      !ev.key.repeat && ev.key.scancode == SDL_SCANCODE_R) {
    post_race_restart_key = true;
    return;
  }
  s.sys.input_host.handle_event(ev, actions,
                                s.sys.game_shell.is_open() || overlay_open_ev || pause_open || settings_open);
}

void poll_interactive_sdl_events(GameSession& s, MultiGameControlActions& actions, bool& running,
                                 bool& post_race_restart_key, int cur_px_w, int cur_px_h, OraclePadSource* oracle_pad) {
  SDL_Event ev;
  while (SDL_PollEvent(&ev)) {
    dispatch_interactive_sdl_event(s, ev, actions, running, post_race_restart_key, cur_px_w, cur_px_h);
  }
  if (oracle_pad && oracle_pad->enabled()) {
    std::vector<SDL_Event> synth;
    oracle_pad->poll_events(synth);
    for (const SDL_Event& sev : synth) {
      dispatch_interactive_sdl_event(s, sev, actions, running, post_race_restart_key, cur_px_w, cur_px_h);
    }
  }
}

void route_menu_and_pause_input(GameSession& s, MultiGameControlActions& actions, int cur_px_w, int cur_px_h,
                                bool post_race_restart_key, float dt_sec, bool& running, bool& out_overlay_open) {
  const bool settings_open = s.settings_menu && s.settings_menu->is_open();
  const bool pause_open = s.pause_menu && s.pause_menu->is_open();
  const bool overlay_open = !s.sys.game_shell.is_open() && !pause_open && !settings_open &&
                            s.sys.ui4_host.active_screen() != MultiGameUiScreen::kHud;
  out_overlay_open = overlay_open;
  if (!pause_open && !settings_open) s.title->on_interactive_actions(s, actions, overlay_open, dt_sec);

  if (settings_open) {
    if (actions.shell_nav != 0) {
      s.apply_engine_settings_result(s.settings_menu->handle_nav(static_cast<ShellNavInput>(actions.shell_nav)));
    }
  } else if (pause_open) {
    if (actions.shell_nav != 0) {
      s.execute_engine_pause_action(s.pause_menu->handle_nav(static_cast<ShellNavInput>(actions.shell_nav)), running);
    }
  } else if (s.sys.game_shell.is_open()) {
    if (actions.shell_nav != 0)
      s.handle_shell_result(s.sys.game_shell.handle_input(static_cast<ShellNavInput>(actions.shell_nav)));
  } else if (overlay_open) {
    if (post_race_restart_key)
      s.dispatch_overlay_nav(ShellNavInput::kSecondary);
    else if (actions.shell_nav != 0)
      s.dispatch_overlay_nav(static_cast<ShellNavInput>(actions.shell_nav));
  }

  if ((s.sys.game_shell.is_open() || overlay_open || pause_open || settings_open) &&
      (actions.mouse_moved || actions.mouse_clicked) && s.win) {
    int cur_win_w = int(s.fb_w), cur_win_h = int(s.fb_h);
    SDL_GetWindowSize(s.win, &cur_win_w, &cur_win_h);
    const float mx_px = actions.mouse_x * (cur_win_w > 0 ? float(cur_px_w) / float(cur_win_w) : 1.0f);
    const float my_px = actions.mouse_y * (cur_win_h > 0 ? float(cur_px_h) / float(cur_win_h) : 1.0f);
    const uint32_t uw = uint32_t(std::max(1, cur_px_w)), uh = uint32_t(std::max(1, cur_px_h));
    if (settings_open) {
      s.apply_engine_settings_result(
          s.settings_menu->handle_pointer(mx_px, my_px, uw, uh, actions.mouse_clicked, s.last_ui_hits));
    } else if (pause_open) {
      s.execute_engine_pause_action(
          s.pause_menu->handle_pointer(mx_px, my_px, uw, uh, actions.mouse_clicked, s.last_ui_hits), running);
    } else {
      bool ptr_handled = false;
      s.title->handle_title_pointer(s, mx_px, my_px, cur_px_w, cur_px_h, actions.mouse_clicked, overlay_open,
                                    s.last_ui_hits, ptr_handled);
      if (!ptr_handled && s.sys.game_shell.is_open()) {
        s.handle_shell_result(s.sys.game_shell.handle_pointer(mx_px, my_px, uw, uh, actions.mouse_clicked));
      }
    }
  }

  if (s.title->is_driving_input_blocked(s)) {
    actions.toggle_pause = false;
    actions.toggle_map_season = false;
  }
  if (actions.toggle_pause && s.sys.rewind_buf.is_rewinding_or_preview()) {
    actions.rewind_cancel = true;
    actions.toggle_pause = false;
  }
  if (actions.toggle_pause) {
    if (s.settings_menu && s.settings_menu->is_open()) {
      if (!s.settings_menu->capturing_key()) s.apply_engine_settings_result({true, true, true, false});
    } else if (s.pause_menu && s.pause_menu->is_open()) {
      s.pause_menu->close();
    } else if (s.sys.game_shell.is_open()) {
      s.handle_shell_result(s.sys.game_shell.handle_input(ShellNavInput::kBack));
    } else if (s.sys.ui4_host.active_screen() == MultiGameUiScreen::kControls) {
      s.dispatch_overlay_nav(ShellNavInput::kBack);
    } else if (s.sys.ui4_host.active_screen() != MultiGameUiScreen::kHud) {
      s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
    } else if (!s.title->on_toggle_pause_from_hud(s)) {
      s.open_engine_pause_menu();
    }
  }
}

void GameSession::process_interactive_input(MultiGameControlActions& actions, bool& running, float dt_sec,
                                            uint32_t& /*photo_seq*/, bool& post_race_restart_key,
                                            OraclePadSource* oracle_pad) {
  title->begin_interactive_frame(*this);
  int cur_px_w = int(fb_w), cur_px_h = int(fb_h);
  if (win) SDL_GetWindowSizeInPixels(win, &cur_px_w, &cur_px_h);
  poll_interactive_sdl_events(*this, actions, running, post_race_restart_key, cur_px_w, cur_px_h, oracle_pad);
  if (actions.toggle_perf_overlay) {
    perf_overlay.toggle(sys.renderer, sys.peripherals && sys.peripherals->frame_inspector_open());
    if (settings_menu) settings_menu->set_perf_overlay_open(perf_overlay.open);
  }
  if (actions.toggle_frame_inspector && sys.peripherals) {
    sys.peripherals->toggle_frame_inspector();
    sys.renderer.set_gpu_timing(perf_overlay.open || sys.peripherals->frame_inspector_open());
  }
  if (actions.cycle_inspector_view && sys.peripherals && sys.peripherals->frame_inspector_open()) {
    sys.peripherals->cycle_inspector_view(1);
  }
  if (actions.save_replay && sys.replay_dir.frame_count() >= 2u) {
    std::filesystem::path rep_out;
    std::string rep_err;
    if (export_session_replay_auto(sys.replay_dir, base_state_root / "replays", track_label, car_stats.media_name,
                                   rep_out, &rep_err)) {
      std::printf("[%s] replay saved -> %s (%zu frames)\n", badge.c_str(), rep_out.string().c_str(),
                  sys.replay_dir.frame_count());
    }
  }
  if (actions.safe_reset && !showroom_mode && !sys.vehicles.empty() && !title->is_driving_input_blocked(*this)) {
    const drive::Vec3 p = sys.vehicles[0]->position();
    const drive::Vec3 fwd = drive::rotate(sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
    (void)place_vehicle_on_safe_road(backend ? &backend->collision() : nullptr, title->active_roads_for_surface(),
                                     *sys.vehicles[0], {p.x, p.y + 0.65, p.z}, std::atan2(fwd.x, fwd.z));
    if (sys.damage_host) sys.damage_host->repair_car(0u);
    sys.cam_rig.reset_smoothing(*sys.vehicles[0]);
    sys.drive_cam.reset();
    sys.drive_cam_stepped = false;
    sys.has_vehicle_poses_before = false;
  }

  sys.input_host.set_steering_mode(int(sys.assists_cfg.steering_mode));
  const double player_speed = sys.vehicles.empty() ? 0.0 : std::fabs(sys.vehicles[0]->speed());
  sys.input_host.sample_continuous(player_speed, actions);
  if (oracle_pad && oracle_pad->enabled()) {
    oracle_pad->apply_continuous(player_speed, int(sys.assists_cfg.steering_mode), actions, sys.input_host.deadzones());
  }
  if (actions.quit) running = false;
  if (actions.cycle_telemetry && !sys.photo_mode.active()) {
    int next_p = int(tel_page) + 1;
    if (next_p > 4) next_p = -1;
    tel_page = static_cast<TelemetryPage>(next_p);
  }
  const bool radio_input_blocked = (settings_menu && settings_menu->is_open()) ||
                                   (pause_menu && pause_menu->is_open()) || sys.game_shell.is_open() ||
                                   (sys.ui4_host.active_screen() != MultiGameUiScreen::kHud) ||
                                   title->is_driving_input_blocked(*this);
  if (radio_input_blocked) {
    actions.next_radio = false;
    actions.prev_radio = false;
  }
  if (actions.next_radio) sys.audio_host.next_station();
  if (actions.prev_radio) sys.audio_host.prev_station();
  last_radio_label = sys.audio_host.now_playing_label();
  const bool radio_hud_eligible = !radio_input_blocked && !showroom_mode && !sys.photo_mode.active() &&
                                  !sys.replay_dir.is_active() && !sys.rewind_buf.is_rewinding_or_preview();
  title->update_radio_hud(*this, last_radio_label, radio_hud_eligible, dt_sec);
  if (actions.toggle_mute) sys.audio_host.toggle_mute();
  if (actions.cycle_braking_line && !showroom_mode && !sys.photo_mode.active()) {
    sys.assists_cfg.suggested_line =
        static_cast<SuggestedLineMode>((static_cast<uint8_t>(sys.assists_cfg.suggested_line) + 1u) % 3u);
  }
  if (actions.request_pit && !showroom_mode && !sys.pit_ctrls.empty() && !sys.pit_in_spline.empty()) {
    sys.pit_ctrls[0].request_pit_entry();
  }
  if (actions.toggle_photo_mode && !sys.vehicles.empty()) {
    if (sys.photo_mode.active()) {
      sys.photo_mode.exit();
    } else {
      const drive::Vec3 p = sys.vehicles[0]->position();
      const drive::Vec3 fwd = drive::rotate(sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
      sys.photo_mode.set_ground_floor_y(float(p.y));
      sys.photo_mode.enter({float(p.x), float(p.y), float(p.z)}, float(std::atan2(fwd.x, fwd.z)));
    }
  }
  if (actions.toggle_replay && !showroom_mode && !sys.photo_mode.active()) {
    if (sys.replay_dir.is_active())
      sys.replay_dir.exit_replay();
    else
      (void)sys.replay_dir.enter_replay();
  }
  if (actions.toggle_shell) {
    if (sys.game_shell.is_open()) {
      sys.game_shell.close();
    } else {
      sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
      sys.game_shell.open(ShellScreen::kMainMenu);
    }
  }

  bool overlay_open = false;
  route_menu_and_pause_input(*this, actions, cur_px_w, cur_px_h, post_race_restart_key, dt_sec, running, overlay_open);
  if (actions.toggle_map_season) {
    if (sys.game_shell.is_open()) sys.game_shell.close();
    const bool opening_map = (sys.ui4_host.active_screen() != MultiGameUiScreen::kMapOrSeason);
    sys.ui4_host.set_screen(opening_map ? MultiGameUiScreen::kMapOrSeason : MultiGameUiScreen::kHud);
    if (opening_map) title->on_toggle_map_opened(*this);
  }
  if (actions.cycle_ui_screen) sys.ui4_host.cycle_screen();
  handle_interactive_camera_and_swaps(*this, actions, overlay_open);
}

namespace {

void apply_sdl_gamepad_rumble(GameSessionSystems& sys, uint16_t lo, uint16_t hi, uint16_t lt, uint16_t rt, bool force) {
  if (!SDL_WasInit(SDL_INIT_GAMEPAD)) return;
  const uint64_t now_ns = uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
  const bool main_changed = force || (lo != sys.last_rumble_lo || hi != sys.last_rumble_hi);
  const bool trig_changed = force || (lt != sys.last_rumble_lt || rt != sys.last_rumble_rt);
  const bool any_active = (lo != 0u || hi != 0u || lt != 0u || rt != 0u);
  const bool refresh = any_active && (now_ns - sys.last_rumble_ns >= 70'000'000ULL);
  if (!main_changed && !trig_changed && !refresh) return;

  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  if (ids) {
    const uint32_t dur_ms = any_active ? 120u : 0u;
    for (int i = 0; i < count; ++i) {
      SDL_Gamepad* pad = SDL_GetGamepadFromID(ids[i]);
      if (!pad) continue;
      if (main_changed || (refresh && (lo != 0u || hi != 0u))) SDL_RumbleGamepad(pad, lo, hi, dur_ms);
#ifndef __EMSCRIPTEN__
      if (trig_changed || (refresh && (lt != 0u || rt != 0u))) SDL_RumbleGamepadTriggers(pad, lt, rt, dur_ms);
#endif
    }
    SDL_free(ids);
  }
  sys.last_rumble_lo = lo;
  sys.last_rumble_hi = hi;
  sys.last_rumble_lt = lt;
  sys.last_rumble_rt = rt;
  sys.last_rumble_ns = now_ns;
}

}  // namespace

void GameSession::step_gamepad_rumble(double dt_sec, bool rumble_paused, const drive::Input& in) {
  if (!sys.input_host.has_gamepad() || !sys.rumble || !sys.rumble->config().loaded || sys.vehicles.empty()) {
    apply_sdl_gamepad_rumble(sys, 0u, 0u, 0u, 0u, /*force=*/false);
    return;
  }
  const auto& v = *sys.vehicles[0];
  const auto& vp = v.params();
  const auto& ws = v.wheels();
  drive::RumbleInput ri{};
  const double rev_cut = std::max(vp.idle_rpm + 1.0, v.rev_cut_rpm());
  ri.engine_norm_rpm = std::clamp((v.rpm() - vp.idle_rpm) / std::max(1.0, rev_cut - vp.idle_rpm), 0.0, 1.0);
  ri.engine_rpm = v.rpm();
  ri.rev_cut_rpm = rev_cut;
  ri.rev_limiter_active = v.rev_limiter_active();
  ri.transmission_rpm = std::clamp(std::fabs(v.clutch_output_rpm()) / std::max(1.0, rev_cut), 0.0, 1.5);
  double fl_load = 0.0, fl_slip = 0.0, rl_load = 0.0, rl_slip = 0.0;
  for (size_t wi = 0; wi < 4u; ++wi) {
    const double load = std::max(0.0, ws[wi].load);
    const double slip = std::hypot(ws[wi].slip_ratio, ws[wi].slip_angle);
    if (wi < 2u) {
      fl_load += load;
      fl_slip += load * slip;
    } else {
      rl_load += load;
      rl_slip += load * slip;
    }
  }
  ri.tire_traction_front = fl_load > 1e-3 ? fl_slip / fl_load : 0.0;
  ri.tire_traction_rear = rl_load > 1e-3 ? rl_slip / rl_load : 0.0;
  ri.tire_traction = (fl_load + rl_load) > 1e-3 ? (fl_slip + rl_slip) / (fl_load + rl_load) : 0.0;
  const double abs_speed = std::fabs(v.speed());
  ri.air_friction = std::clamp((abs_speed * abs_speed) / (80.0 * 80.0), 0.0, 1.0);
  ri.speed_mps = abs_speed;
  ri.smooth = true;
  ri.surface_bumpiness = v.surface_bump_rumble() * (abs_speed / 22.352);
  ri.car_to_world_force_n = v.body_contact_force();
  ri.car_mass_kg = std::max(1.0, vp.mass);
  ri.gear = v.gear();
  ri.surface_steer_torque_scale = v.surface_steer_torque_scale();
  ri.on_shift = !rumble_paused && drive::should_trigger_shift_rumble(sys.prev_rumble_gear, v.gear());
  sys.prev_rumble_gear = v.gear();
  ri.on_engine_sputter = !rumble_paused && (v.sputter_count() != sys.prev_rumble_sputter);
  sys.prev_rumble_sputter = v.sputter_count();
  ri.paused = rumble_paused;
  ri.enabled = !rumble_paused;
  ri.scale = rumble_paused ? 0.0 : 1.0;

  const auto ro = sys.rumble->update(dt_sec, ri);
  uint16_t lt_trig = 0u, rt_trig = 0u;
  if (!rumble_paused && abs_speed > 0.5) {
    const bool swapped = v.pedal_swap_active();
    const double brake_cmd = swapped ? in.throttle : in.brake;
    const double throttle_cmd = swapped ? in.brake : in.throttle;
    const double front_lock = std::max({0.0, -ws[0].slip_ratio - 0.7, -ws[1].slip_ratio - 0.7});
    const double brake_f =
        std::clamp((brake_cmd > 0.05 ? front_lock * 0.75 : 0.0) + (v.abs_active() ? 0.55 : 0.0), 0.0, 1.0);
    double driven_slip = ri.tire_traction_rear;
    if (vp.layout == drive::CarParams::Layout::kFront) {
      driven_slip = ri.tire_traction_front;
    } else if (vp.layout == drive::CarParams::Layout::kAll) {
      const double rs = std::clamp(vp.rear_split, 0.0, 1.0);
      driven_slip = (1.0 - rs) * ri.tire_traction_front + rs * ri.tire_traction_rear;
    }
    const double accel_f = (throttle_cmd > 0.05) ? std::clamp((driven_slip - 0.85) * 0.55, 0.0, 1.0) : 0.0;
    const uint16_t brake_u16 = uint16_t(brake_f * 65535.0);
    const uint16_t accel_u16 = uint16_t(accel_f * 65535.0);
    lt_trig = swapped ? accel_u16 : brake_u16;
    rt_trig = swapped ? brake_u16 : accel_u16;
  }
  apply_sdl_gamepad_rumble(sys, ro.left_u16(), ro.right_u16(), lt_trig, rt_trig, /*force=*/false);
}

void GameSession::stop_gamepad_rumble() {
  apply_sdl_gamepad_rumble(sys, 0u, 0u, 0u, 0u, /*force=*/true);
  if (sys.rumble) sys.rumble->reset();
}

}  // namespace carview
