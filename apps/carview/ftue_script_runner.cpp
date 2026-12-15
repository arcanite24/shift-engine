#include "ftue_script_runner.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "audio/fmod_session_adapter.h"
#include "autopilot_pad.h"
#include "fh1test_runner.h"
#include "fh1test_ui_dump.h"
#include "games/fh2/fh2_flow_controller.h"
#include "runtime/asset_audit.h"
#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"
#include "stb_image_write.h"
#include "titles/fh2/fh2_ftue_screens.h"

namespace carview {
namespace {

namespace fs = std::filesystem;

void apply_button_to_flow_input(std::string_view btn, shift::games::fh2::Fh2FlowInput& fin,
                                const MultiGameHeadlessParityCallbacks& cb) {
  const std::string up = shift::core::upper_ascii(btn);
  if (up == "A" || up == "ENTER" || up == "CONFIRM") fin.press_a = true;
  if (up == "B" || up == "BACK" || up == "ESC") fin.press_b = true;
  if (up == "START") fin.press_start = true;
  if (up == "LEFT" || up == "DPAD_LEFT") fin.nav_left = true;
  if (up == "RIGHT" || up == "DPAD_RIGHT") fin.nav_right = true;
  if (up == "SKIP") fin.skip_cutscene = true;

  if (!cb.set_ui_screen || !cb.get_ui_screen) return;
  const MultiGameUiScreen cur = cb.get_ui_screen();
  if (up == "PAUSE") {
    cb.set_ui_screen(cur == MultiGameUiScreen::kPause ? MultiGameUiScreen::kHud : MultiGameUiScreen::kPause);
  } else if (up == "MAP" || up == "VIEW") {
    cb.set_ui_screen(cur == MultiGameUiScreen::kMapOrSeason ? MultiGameUiScreen::kHud
                                                            : MultiGameUiScreen::kMapOrSeason);
  } else if (up == "CONTROLS") {
    cb.set_ui_screen(cur == MultiGameUiScreen::kControls ? MultiGameUiScreen::kHud : MultiGameUiScreen::kControls);
  } else if (up == "HUD") {
    cb.set_ui_screen(MultiGameUiScreen::kHud);
  }
}

FtueRuntimeState snapshot_runtime_state(const DriveConfig& cfg, const MultiGameHeadlessParityCallbacks& cb,
                                        double total_dist_m) {
  FtueRuntimeState st{};
  st.distance_m = total_dist_m;
  st.active_car = cfg.car;
  if (cb.get_ui_screen) st.screen = multi_game_ui_screen_name(cb.get_ui_screen());
  if (cb.player_vehicle && cb.player_vehicle()) {
    st.speed_kmh = std::fabs(cb.player_vehicle()->speed()) * 3.6;
  }
  if (auto* flow_host = active_fh2_boot_flow_host()) {
    const auto snap = flow_host->controller().snapshot();
    st.stage = snap.stage_name;
    st.active_car = snap.active_car_media.empty() ? cfg.car : snap.active_car_media;
    st.credits = snap.credits;
    st.xp = snap.xp;
    st.races_completed = snap.races_completed;
    st.boards_smashed = snap.boards_smashed;
    st.speed_traps_cleared = snap.speed_traps_cleared;
    st.perks_unlocked = snap.perks_unlocked;
    st.save_count = snap.save_count;
  }
  return st;
}

void write_json_str_array(std::ofstream& ofs, const char* key, const std::vector<std::string>& arr) {
  ofs << "  \"" << key << "\": [";
  for (size_t i = 0; i < arr.size(); ++i) {
    if (i > 0u) ofs << ", ";
    ofs << "\"" << shift::core::json_escape(arr[i]) << "\"";
  }
  ofs << "],\n";
}

void write_ftue_result_json(const fs::path& path, const std::string& script_path, const std::string& game_id,
                            bool passed, double sim_time_s, uint64_t sim_frames, double wall_time_s, int steps_executed,
                            int asserts_passed, int asserts_failed, const std::vector<std::string>& captures,
                            const std::vector<std::string>& bursts, const std::vector<std::string>& audio_taps,
                            const std::vector<std::string>& errors, const FtueRuntimeState& final_st) {
  std::ofstream ofs(path, std::ios::trunc);
  if (!ofs) return;
  ofs << "{\n"
      << "  \"passed\": " << (passed ? "true" : "false") << ",\n"
      << "  \"script\": \"" << shift::core::json_escape(script_path) << "\",\n"
      << "  \"game\": \"" << shift::core::json_escape(game_id) << "\",\n"
      << "  \"sim_time_s\": " << sim_time_s << ",\n"
      << "  \"sim_frames\": " << sim_frames << ",\n"
      << "  \"wall_time_s\": " << wall_time_s << ",\n"
      << "  \"steps_executed\": " << steps_executed << ",\n"
      << "  \"assertions_passed\": " << asserts_passed << ",\n"
      << "  \"assertions_failed\": " << asserts_failed << ",\n";
  write_json_str_array(ofs, "captures", captures);
  write_json_str_array(ofs, "bursts", bursts);
  write_json_str_array(ofs, "audio_taps", audio_taps);
  write_json_str_array(ofs, "errors", errors);
  ofs << "  \"final_state\": {\n"
      << "    \"stage\": \"" << shift::core::json_escape(final_st.stage) << "\",\n"
      << "    \"screen\": \"" << shift::core::json_escape(final_st.screen) << "\",\n"
      << "    \"active_car\": \"" << shift::core::json_escape(final_st.active_car) << "\",\n"
      << "    \"speed_kmh\": " << final_st.speed_kmh << ",\n"
      << "    \"distance_m\": " << final_st.distance_m << ",\n"
      << "    \"credits\": " << final_st.credits << ",\n"
      << "    \"xp\": " << final_st.xp << ",\n"
      << "    \"races_completed\": " << final_st.races_completed << ",\n"
      << "    \"boards_smashed\": " << final_st.boards_smashed << ",\n"
      << "    \"speed_traps_cleared\": " << final_st.speed_traps_cleared << ",\n"
      << "    \"perks_unlocked\": " << final_st.perks_unlocked << ",\n"
      << "    \"save_count\": " << final_st.save_count << "\n"
      << "  }\n}\n";
}

struct FtueSessionExec {
  const DriveConfig& cfg;
  const std::string& badge;
  uint32_t fb_w = 1280;
  uint32_t fb_h = 720;
  const MultiGameHeadlessParityCallbacks& cb;
  fs::path out_dir;
  double dt = 1.0 / 60.0;
  int substeps = 2;
  size_t audio_frames_per_substep = 400;
  uint64_t sim_frames = 0;
  double total_dist_m = 0.0;
  double stage_dist_m = 0.0;
  drive::Vec3 prev_pos{};
  drive::ControlSettings ctrl{};
  uint16_t prev_buttons = 0;
  int steps_executed = 0;
  int asserts_passed = 0;
  int asserts_failed = 0;
  bool all_ok = true;
  std::vector<std::string> captures;
  std::vector<std::string> bursts;
  std::vector<std::string> audio_taps;
  std::vector<std::string> errors;

  void step_tick(const Fh1TestGamepad& pad, const shift::games::fh2::Fh2FlowInput& fin, bool race_done,
                 bool tap_audio) {
    drive::Input inp{};
    double look_yaw = 0.0;
    bool sw_cam = false;
    xinput_to_drive_input(pad, prev_buttons, ctrl, inp, look_yaw, sw_cam);
    prev_buttons = pad.buttons;
    for (int ss = 0; ss < substeps; ++ss) {
      cb.step_sim(int(sim_frames * uint64_t(substeps) + uint64_t(ss) + 1), /*interactive_player=*/true, inp);
      if (!tap_audio) continue;
      auto* bridge = active_fmod_audio_adapter();
      if (bridge && bridge->active() && cb.player_vehicle && cb.player_vehicle()) {
        bridge->push_vehicle(*cb.player_vehicle(), false);
        bridge->step_offline_frames(audio_frames_per_substep);
      }
    }
    ++sim_frames;
    if (cb.player_vehicle && cb.player_vehicle()) {
      const drive::Vec3 p = cb.player_vehicle()->position();
      const double d = std::hypot(p.x - prev_pos.x, p.z - prev_pos.z);
      total_dist_m += d;
      stage_dist_m += d;
      prev_pos = p;
    }
    auto* flow_host = active_fh2_boot_flow_host();
    if (!flow_host) return;
    const auto act = flow_host->controller().update(dt, fin, false, true, stage_dist_m, race_done, 1);
    if (act.stage_changed) {
      stage_dist_m = 0.0;
      if (cb.set_ui_screen) cb.set_ui_screen(static_cast<MultiGameUiScreen>(static_cast<uint8_t>(act.target_screen)));
    }
  }

  void exec_drive_route(const FtueScriptStep& step) {
    AutopilotPad ap;
    auto reset_corridor_from_car = [&](double remaining_m) {
      if (!cb.player_vehicle || !cb.player_vehicle()) return;
      const auto* v = cb.player_vehicle();
      const drive::Vec3 f = drive::rotate(v->orientation(), {0.0, 0.0, 1.0});
      ap.set_straight_corridor(v->position().x, v->position().z, std::atan2(f.x, f.z), remaining_m + 60.0,
                               step.speed_kmh);
    };
    reset_corridor_from_car(step.distance_m);
    const double start_dist = total_dist_m;
    const int max_ticks = std::max(1, int(std::ceil(step.timeout_s / dt)));
    double stuck_s = 0.0;
    int recover_ticks = 0;
    int recover_dir = 1;
    for (int t = 0; t < max_ticks && (total_dist_m - start_dist) < step.distance_m; ++t) {
      AutopilotVehiclePose pose{};
      if (cb.player_vehicle && cb.player_vehicle()) {
        const auto* v = cb.player_vehicle();
        const drive::Vec3 f = drive::rotate(v->orientation(), {0.0, 0.0, 1.0});
        pose = {v->position().x, v->position().z, std::atan2(f.x, f.z), std::fabs(v->speed())};
      }
      Fh1TestGamepad pad{};
      if (recover_ticks > 0) {
        pad.left_trigger = 230u;
        pad.thumb_lx = static_cast<int16_t>(recover_dir * 26000);
        --recover_ticks;
        if (recover_ticks == 0) {
          reset_corridor_from_car(std::max(40.0, step.distance_m - (total_dist_m - start_dist)));
        }
      } else {
        pad = ap.compute_pad(pose, dt);
        stuck_s = (pose.speed_mps < 1.2 && t > 90) ? (stuck_s + dt) : 0.0;
        if (stuck_s >= 1.2) {
          stuck_s = 0.0;
          recover_ticks = std::max(1, int(std::round(1.1 / dt)));
          recover_dir = -recover_dir;
        }
      }
      step_tick(pad, {}, false, false);
    }
  }

  void exec_burst(const FtueScriptStep& step) {
    std::error_code ec;
    const fs::path bdir = out_dir / ("burst_" + step.arg1);
    fs::create_directories(bdir, ec);
    // Settle high-speed cruise to a clean idle stop (without engaging Reverse!)
    // so detect-flicker measures true GPU/mesh Z-fighting rather than passing-grass aliasing.
    const int settle_max = std::max(1, int(std::round(4.0 / dt)));
    for (int s = 0; s < settle_max; ++s) {
      const double signed_spd = (cb.player_vehicle && cb.player_vehicle()) ? cb.player_vehicle()->speed() : 0.0;
      if (std::fabs(signed_spd) < 0.8) break;
      Fh1TestGamepad brk{};
      if (signed_spd > 0.8) {
        brk.left_trigger = 220u;
      } else {
        brk.right_trigger = 160u;
      }
      brk.buttons = kXInputA;  // handbrake stabilizes stop without shifting into Reverse
      step_tick(brk, {}, false, false);
    }
    for (uint32_t bf = 0; bf < step.frames; ++bf) {
      step_tick(Fh1TestGamepad{}, {}, false, false);
      MultiGameParityFrame cam{};
      cb.eval_camera(int(sim_frames), nullptr, cam);
      ui::List ui_list;
      std::vector<Fh1UiTextNode> nodes;
      cb.build_ui(int(sim_frames), cam, ui_list, nodes);
      std::vector<uint8_t> rgba;
      std::string rerr;
      if (!cb.render_frame(int(sim_frames), cam, ui_list, rgba, rerr)) continue;
      for (size_t i = 3u; i < rgba.size(); i += 4u) rgba[i] = 255u;
      char fn[64];
      std::snprintf(fn, sizeof(fn), "frame_%03u.png", bf);
      (void)stbi_write_png((bdir / fn).string().c_str(), int(fb_w), int(fb_h), 4, rgba.data(), int(fb_w * 4u));
    }
    bursts.push_back(bdir.string());
  }

  void exec_audio_tap(const FtueScriptStep& step) {
    const fs::path wav_p = out_dir / step.arg1;
    auto* bridge = active_fmod_audio_adapter();
    if (!bridge || !bridge->active()) return;
    bridge->enable_pcm_tap(wav_p, step.duration_s + 2.0, false);
    const int ticks = std::max(1, int(std::ceil(step.duration_s / dt)));
    for (int t = 0; t < ticks; ++t) {
      Fh1TestGamepad pad{};
      pad.right_trigger = 180u;
      step_tick(pad, {}, false, true);
    }
    std::string asum;
    if (bridge->flush_pcm_tap(&asum)) {
      std::printf("[%s] %s\n", badge.c_str(), asum.c_str());
      audio_taps.push_back(wav_p.string());
    }
  }

  void exec_capture(const std::string& name) {
    MultiGameParityFrame cam{};
    cb.eval_camera(int(sim_frames), nullptr, cam);
    ui::List ui_list;
    std::vector<Fh1UiTextNode> text_nodes;
    cb.build_ui(int(sim_frames), cam, ui_list, text_nodes);
    std::vector<uint8_t> rgba;
    std::string rerr;
    if (!cb.render_frame(int(sim_frames), cam, ui_list, rgba, rerr)) {
      all_ok = false;
      errors.push_back("capture failed: " + name);
      return;
    }
    for (size_t i = 3u; i < rgba.size(); i += 4u) rgba[i] = 255u;
    const fs::path png_p = out_dir / (name + ".png");
    if (!stbi_write_png(png_p.string().c_str(), int(fb_w), int(fb_h), 4, rgba.data(), int(fb_w * 4u))) {
      all_ok = false;
      errors.push_back("png write failed: " + name);
      return;
    }
    std::string uerr;
    (void)write_ui_tree_json(out_dir / (name + ".ui.json"), name, sim_frames, fb_w, fb_h, ui_list.items(), uerr,
                             text_nodes);
    captures.push_back(png_p.string());
  }

  void exec_wait_condition(const FtueScriptStep& step, bool wait_stage) {
    const int max_ticks = std::max(1, int(std::ceil(step.timeout_s / dt)));
    const std::string want =
        wait_stage ? step.arg1 : std::string(multi_game_ui_screen_name(parse_multi_game_ui_screen(step.arg1)));
    for (int t = 0; t < max_ticks; ++t) {
      const auto st = snapshot_runtime_state(cfg, cb, total_dist_m);
      const std::string& cur = wait_stage ? st.stage : st.screen;
      if (shift::core::iequals_ascii(cur, want)) return;
      step_tick({}, {}, false, false);
    }
    all_ok = false;
    errors.push_back(std::string(wait_stage ? "wait_stage" : "wait_screen") + " timed out waiting for " + step.arg1);
  }

  void exec_step(const FtueScriptStep& step) {
    ++steps_executed;
    switch (step.kind) {
      case FtueStepKind::kWaitStage:
        exec_wait_condition(step, true);
        return;
      case FtueStepKind::kWaitScreen:
        exec_wait_condition(step, false);
        return;
      case FtueStepKind::kWaitSeconds: {
        const int ticks = std::max(1, int(std::ceil(step.duration_s / dt)));
        for (int t = 0; t < ticks; ++t) step_tick({}, {}, false, false);
        return;
      }
      case FtueStepKind::kPress: {
        shift::games::fh2::Fh2FlowInput fin{};
        apply_button_to_flow_input(step.arg1, fin, cb);
        step_tick({}, fin, false, false);
        const int hold_ticks = std::max(0, int(std::round(step.duration_s / dt)) - 1);
        for (int t = 0; t < hold_ticks; ++t) step_tick({}, {}, false, false);
        return;
      }
      case FtueStepKind::kDriveRoute:
        exec_drive_route(step);
        return;
      case FtueStepKind::kRawInputProbe: {
        const int ticks = std::max(1, int(std::ceil(step.duration_s / dt)));
        for (int t = 0; t < ticks; ++t) step_tick(sample_raw_input_probe_pad(double(t) * dt), {}, false, false);
        return;
      }
      case FtueStepKind::kBurst:
        exec_burst(step);
        return;
      case FtueStepKind::kAudioTap:
        exec_audio_tap(step);
        return;
      case FtueStepKind::kCapture:
        exec_capture(step.arg1);
        return;
      case FtueStepKind::kAssertState: {
        std::string adet;
        const auto cur = snapshot_runtime_state(cfg, cb, total_dist_m);
        if (evaluate_ftue_assertion(cur, step.arg1, step.arg2, step.arg3, adet)) {
          ++asserts_passed;
        } else {
          ++asserts_failed;
          all_ok = false;
          errors.push_back("ASSERT FAILED line " + std::to_string(step.line_number) + ": " + adet);
        }
        return;
      }
      case FtueStepKind::kStop:
        return;
    }
  }
};

}  // namespace

int run_ftue_script_session(const DriveConfig& cfg, Renderer& /*renderer*/, const std::string& game_id,
                            const std::string& badge, uint32_t fb_w, uint32_t fb_h,
                            const MultiGameHeadlessParityCallbacks& cb) {
  FtueScript script;
  std::string err;
  if (!load_ftue_script(cfg.ftue_script_path, script, err)) {
    std::fprintf(stderr, "[%s] ftue-script load failed: %s\n", badge.c_str(), err.c_str());
    return 1;
  }
  const fs::path out_dir = !cfg.ftue_out_dir.empty() ? cfg.ftue_out_dir : fs::path("out/ftue");
  std::error_code ec;
  fs::create_directories(out_dir, ec);

  const auto wall_start = std::chrono::steady_clock::now();
  const double dt = 1.0 / double(std::max<uint32_t>(10u, script.clock_hz));
  FtueSessionExec exec{
      cfg,
      badge,
      fb_w,
      fb_h,
      cb,
      out_dir,
      dt,
      std::max(1, int(std::round(dt / drive::Vehicle::kStep))),
      static_cast<size_t>(std::max(1l, std::lround(drive::Vehicle::kStep * 48000.0))),
  };
  if (cb.player_vehicle && cb.player_vehicle()) exec.prev_pos = cb.player_vehicle()->position();

  for (const auto& step : script.steps) {
    if (step.kind == FtueStepKind::kStop) break;
    exec.exec_step(step);
  }

  const double wall_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - wall_start).count();
  const auto final_st = snapshot_runtime_state(cfg, cb, exec.total_dist_m);
  std::string aerr;
  (void)write_asset_audit_json(out_dir / "asset_audit.json", active_multi_game_asset_audit(), aerr);
  write_ftue_result_json(out_dir / "ftue_result.json", cfg.ftue_script_path.string(), game_id, exec.all_ok,
                         double(exec.sim_frames) * dt, exec.sim_frames, wall_s, exec.steps_executed,
                         exec.asserts_passed, exec.asserts_failed, exec.captures, exec.bursts, exec.audio_taps,
                         exec.errors, final_st);
  std::printf("[%s] ftue-complete: passed=%d steps=%d asserts=%d/%d sim=%.2fs wall=%.2fs stage=%s dist=%.1fm\n",
              badge.c_str(), exec.all_ok ? 1 : 0, exec.steps_executed, exec.asserts_passed,
              exec.asserts_passed + exec.asserts_failed, double(exec.sim_frames) * dt, wall_s, final_st.stage.c_str(),
              final_st.distance_m);
  return exec.all_ok ? 0 : 1;
}

}  // namespace carview
