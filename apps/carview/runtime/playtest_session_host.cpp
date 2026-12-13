#include "runtime/playtest_session_host.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

#include "runtime/game_session.h"
#include "screens/engine_pause_menu.h"
#include "screens/engine_settings_menu.h"

namespace carview {

namespace {

const char* current_platform_name() {
#if defined(_WIN32)
  return "windows";
#elif defined(__APPLE__)
  return "macos";
#elif defined(__ANDROID__)
  return "android";
#elif defined(__EMSCRIPTEN__)
  return "web";
#else
  return "linux";
#endif
}

const char* vsync_mode_label(modern::VSync mode) {
  if (mode == modern::VSync::kImmediate) return "immediate";
  if (mode == modern::VSync::kMailbox) return "mailbox";
  return "fifo";
}

std::string active_screen_label(const GameSession& s) {
  if (s.settings_menu && s.settings_menu->is_open()) return "settings";
  if (s.pause_menu && s.pause_menu->is_open()) return "pause";
  if (s.sys.photo_mode.active()) return "photo_mode";
  if (s.sys.game_shell.is_open()) return "shell";
  if (s.sys.race_flow.state() != RaceFlowState::kIdle) return "race";
  return multi_game_ui_screen_name(s.sys.ui4_host.active_screen());
}

}  // namespace

void PlaytestSessionHost::start(GameSession& s) {
  if (!s.cfg || s.cfg->record_session_dir.empty() || recorder_.active()) return;
  std::string rec_err;
  if (!recorder_.start(s.cfg->record_session_dir, &rec_err)) {
    std::fprintf(stderr, "carview(%s): --record-session failed: %s\n", s.game_id.c_str(), rec_err.c_str());
    return;
  }
  s.sys.renderer.set_gpu_timing(true);

  PlaytestSessionMeta meta{};
  meta.build = std::string("shift-engine ") + SHIFT_ENGINE_VERSION + " (" + s.game_id + ")";
  meta.platform = current_platform_name();
  meta.backend = s.sys.renderer.active_backend_label();
  meta.gpu_device = s.sys.renderer.device_name();
  meta.preset = s.cfg->preset_name;
  const auto& gfx = s.sys.renderer.graphics_settings();
  meta.vsync = vsync_mode_label(gfx.vsync);
  const uint32_t out_w = s.sys.renderer.target_width();
  const uint32_t out_h = s.sys.renderer.target_height();
  const uint32_t ren_w = s.sys.renderer.render_width();
  const uint32_t ren_h = s.sys.renderer.render_height();
  if (out_w > 0u && out_h > 0u) meta.resolution = std::to_string(out_w) + "x" + std::to_string(out_h);
  if (ren_w > 0u && ren_h > 0u) meta.render_resolution = std::to_string(ren_w) + "x" + std::to_string(ren_h);
  meta.fps_cap = gfx.fps_cap;
  meta.msaa = s.sys.renderer.samples();
  meta.pixel_density = s.sys.renderer.pixel_density();
  recorder_.set_metadata(meta);
  const bool high_refresh = (gfx.fps_cap == 0 || gfx.fps_cap >= 90 || s.perf_overlay.display_hz >= 90);
  recorder_.set_hitch_threshold_ms(high_refresh ? 12.5 : PlaytestRecorder::kHitchThresholdMs);
  recorder_.record_event("session", "loaded game=" + s.game_id + " car=" + s.car_stats.media_name);

#if defined(__APPLE__)
  banner_text_ = "DIAGNOSTIC LOGGING ON  (CMD+SHIFT+B / F11 / BACK+RB = MARK BUG)";
#else
  banner_text_ = "DIAGNOSTIC LOGGING ON  (F11 / BACK+RB = MARK BUG)";
#endif
  banner_until_s_ = 5.0;
  std::printf("[%s] playtest: recording session to %s (F11 or Back+RB for bug screenshot + JSON repro)\n",
              s.badge.c_str(), recorder_.session_dir().string().c_str());
}

bool PlaytestSessionHost::poll_bug_bookmark_chord() {
  if (const bool* kb = SDL_GetKeyboardState(nullptr)) {
    if (kb[SDL_SCANCODE_F11]) return true;
#if defined(__APPLE__)
    const SDL_Keymod mod = SDL_GetModState();
    if (kb[SDL_SCANCODE_B] && (mod & SDL_KMOD_GUI) && (mod & SDL_KMOD_SHIFT)) return true;
#endif
  }
  int pad_count = 0;
  if (SDL_JoystickID* ids = SDL_GetGamepads(&pad_count)) {
    bool chord = false;
    for (int i = 0; i < pad_count; ++i) {
      if (SDL_Gamepad* pad = SDL_GetGamepadFromID(ids[i])) {
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK) &&
            SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) {
          chord = true;
          break;
        }
      }
    }
    SDL_free(ids);
    return chord;
  }
  return false;
}

PlaytestFrameSample PlaytestSessionHost::build_sample(const GameSession& s, double elapsed_s, bool sim_paused) const {
  PlaytestFrameSample sample{};
  sample.t = elapsed_s;
  sample.car = s.car_stats.media_name;
  sample.tod_hour = s.has_tod ? s.tod_clock.hour() : 12.0;
  sample.chunks_loaded = uint32_t(s.sys.gpu_host.world_chunk_count());
  sample.paused = sim_paused;
  sample.in_race = (s.sys.race_flow.state() != RaceFlowState::kIdle);
  sample.camera_mode = drive_camera_mode_name(s.sys.drive_cam.mode());
  sample.screen = active_screen_label(s);
  sample.streaming = s.sys.gpu_host.is_async_world_streaming();
  sample.validation_msgs = s.sys.renderer.validation_messages();

  const auto vram = s.sys.renderer.vram_stats();
  const uint64_t vram_bytes = vram.device_local_usage ? vram.device_local_usage : vram.allocation_bytes;
  sample.vram_mb = vram_bytes / (1024u * 1024u);
  if (const auto* sr = s.sys.gpu_host.showroom()) {
    const auto ws = sr->world_draw_stats();
    sample.draws = uint32_t(ws.drawn);
    sample.culled = uint32_t(ws.culled);
    sample.triangles = uint32_t(ws.indices / 3u);
    sample.shadow_draws = sr->shadow_draw_count();
    sample.upload_queue = uint32_t(sr->deferred_upload_queue_size());
  }

  sample.has_road_y = false;
  if (!s.sys.vehicles.empty()) {
    const auto& veh = *s.sys.vehicles[0];
    const drive::Vec3 vp = veh.position();
    const drive::Vec3 fwd = drive::rotate(veh.orientation(), {0.0, 0.0, 1.0});
    sample.x = vp.x;
    sample.y = vp.y;
    sample.z = vp.z;
    sample.heading = std::atan2(fwd.x, fwd.z);
    sample.speed_kmh = std::fabs(veh.speed()) * 3.6;
    sample.gear = veh.gear();
    sample.rpm = veh.rpm();
    if (s.sys.ground && std::isfinite(vp.x) && std::isfinite(vp.y) && std::isfinite(vp.z)) {
      drive::Hit ghit{};
      const auto probe_down = [&](double px, double pz) {
        if (s.sys.ground->raycast({px, vp.y + 2.2, pz}, {0.0, -1.0, 0.0}, 100.0, ghit)) {
          sample.road_y = (vp.y + 2.2) - ghit.distance;
          sample.has_road_y = true;
          return true;
        }
        if (s.sys.ground->raycast({px, vp.y + 80.0, pz}, {0.0, -1.0, 0.0}, 160.0, ghit)) {
          sample.road_y = (vp.y + 80.0) - ghit.distance;
          sample.has_road_y = true;
          return true;
        }
        return false;
      };
      if (!probe_down(vp.x, vp.z)) {
        static constexpr std::array<std::array<double, 2>, 4> kFootprint = {
            {{0.55, 0.55}, {-0.55, 0.55}, {0.55, -0.55}, {-0.55, -0.55}}};
        for (const auto& off : kFootprint) {
          if (probe_down(vp.x + off[0], vp.z + off[1])) break;
        }
      }
    }
  }
  return sample;
}

void PlaytestSessionHost::prepare_and_poll_bug_mark(GameSession& s, double elapsed_s, bool sim_paused) {
  if (!recorder_.active()) {
    have_pending_sample_ = false;
    return;
  }
  pending_sample_ = build_sample(s, elapsed_s, sim_paused);
  have_pending_sample_ = true;

  const bool chord_now = poll_bug_bookmark_chord();
  if (chord_now && !bug_chord_prev_ && !bug_capture_waiting_ && recorder_.can_trigger_bug_mark(elapsed_s)) {
    bug_sample_ = pending_sample_;
    bug_capture_waiting_ = true;
    bug_capture_retries_ = 0;
  }
  bug_chord_prev_ = chord_now;

  if (bug_capture_waiting_ && !s.sys.renderer.capture_pending()) {
    s.sys.renderer.request_capture(/*include_ui=*/true);
  }
}

void PlaytestSessionHost::append_hud_badge(ui::List& out_ui, uint32_t vw, uint32_t vh, double elapsed_s) const {
  if (!recorder_.active() || vw == 0u || vh == 0u) return;
  const float scale = std::clamp(float(vh) / 720.0f, 0.75f, 2.0f);
  const float x0 = 14.0f * scale;
  const float y0 = 12.0f * scale;
  std::string badge = "REC  F11 / Back+RB: Mark Bug";
  if (recorder_.bug_count() > 0u) badge += "  [" + std::to_string(recorder_.bug_count()) + "]";
  const ui::TextStyle st{.size = 13.0f * scale, .color = ui::rgba(255, 240, 210, 240), .keep_case = true};
  const float tw = ui::List::measure(badge, st);
  const float pad = 6.0f * scale;
  out_ui.rect(x0, y0, x0 + tw + 2.0f * pad + 14.0f * scale, y0 + 22.0f * scale, ui::rgba(14, 18, 26, 185),
              4.0f * scale);
  out_ui.circle(x0 + 8.0f * scale, y0 + 11.0f * scale, 4.0f * scale, ui::rgba(235, 58, 52, 245));
  out_ui.text(x0 + 16.0f * scale, y0 + 4.0f * scale, badge, st);

  if (!banner_text_.empty() && elapsed_s <= banner_until_s_) {
    const ui::TextStyle bst{.size = 16.0f * scale, .color = ui::rgba(255, 242, 120, 255), .keep_case = true};
    const float bw = ui::List::measure(banner_text_, bst) + 24.0f * scale;
    const float bx = 0.5f * (float(vw) - bw);
    const float by = 46.0f * scale;
    out_ui.rect(bx, by, bx + bw, by + 28.0f * scale, ui::rgba(12, 16, 22, 220), 5.0f * scale);
    out_ui.text(bx + 12.0f * scale, by + 6.0f * scale, banner_text_, bst);
  }
}

void PlaytestSessionHost::record_frame_and_capture(GameSession& s, const PlaytestFrameTimings& t) {
  if (!recorder_.active() || !have_pending_sample_) return;
  const auto rec_t0 = std::chrono::steady_clock::now();
  const auto rt = s.sys.renderer.last_frame_timings();
  pending_sample_.frame_ms = t.paced_frame_ms;
  pending_sample_.cpu_ms = std::max(0.0, t.work_ms - std::max(0.0, s.sys.renderer.last_submit_wait_ms()));
  pending_sample_.gpu_ms = s.sys.renderer.gpu_frame_ms();
  pending_sample_.input_ms = t.input_ms;
  pending_sample_.sim_ms = t.sim_ms;
  pending_sample_.world_sync_ms = t.stream_ms;
  pending_sample_.audio_ms = t.audio_ms;
  pending_sample_.hud_ms = t.hud_ms;
  pending_sample_.draw_record_ms = rt.draw_record_ms;
  pending_sample_.fence_wait_ms = rt.fence_wait_ms;
  pending_sample_.acquire_ms = rt.acquire_ms;
  pending_sample_.queue_lock_ms = rt.queue_lock_ms;
  pending_sample_.submit_ms = rt.submit_ms;
  pending_sample_.present_ms = rt.present_ms;
  pending_sample_.pacer_ms = std::max(0.0, t.paced_frame_ms - t.work_ms);
  pending_sample_.recorder_ms = prev_recorder_ms_;
  pending_sample_.world_swapped = t.world_swapped;
  pending_sample_.acquire_timeout = rt.acquire_timed_out;
  recorder_.record_frame(pending_sample_);
  prev_recorder_ms_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - rec_t0).count();

  if (bug_capture_waiting_) {
    std::vector<uint8_t> cap_rgba;
    uint32_t cap_w = 0u, cap_h = 0u;
    if (s.sys.renderer.take_captured_frame(cap_rgba, cap_w, cap_h)) {
      bug_sample_.frame_ms = pending_sample_.frame_ms;
      bug_sample_.cpu_ms = pending_sample_.cpu_ms;
      bug_sample_.gpu_ms = pending_sample_.gpu_ms;
      const std::string banner = recorder_.save_bug_bookmark(bug_sample_, std::move(cap_rgba), cap_w, cap_h);
      if (!banner.empty()) {
        banner_text_ = banner;
        banner_until_s_ = t.elapsed_s + 2.5;
        std::printf("[%s] playtest: %s\n", s.badge.c_str(), banner.c_str());
      }
      bug_capture_waiting_ = false;
    } else if (++bug_capture_retries_ >= 5) {
      const std::string banner = recorder_.save_bug_bookmark(bug_sample_, {}, 0u, 0u);
      if (!banner.empty()) {
        banner_text_ = banner;
        banner_until_s_ = t.elapsed_s + 2.5;
        std::printf("[%s] playtest: %s\n", s.badge.c_str(), banner.c_str());
      }
      bug_capture_waiting_ = false;
    }
  }
}

void PlaytestSessionHost::finish() {
  if (!recorder_.active()) return;
  recorder_.finish();
  const auto& sum = recorder_.last_summary();
  std::printf(
      "playtest: finished (%llu frames, p50=%.2f ms, p95=%.2f ms, p99=%.2f ms, max=%.2f ms, "
      "hitches=%llu, ground_anomalies=%llu, bugs=%zu) -> %s\n",
      static_cast<unsigned long long>(sum.total_frames), sum.p50_ms, sum.p95_ms, sum.p99_ms, sum.max_ms,
      static_cast<unsigned long long>(sum.hitch_count), static_cast<unsigned long long>(sum.ground_anomaly_count),
      sum.bugs.size(), (recorder_.session_dir() / "summary.json").string().c_str());
}

}  // namespace carview
