#include "runtime/parity_headless.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>

#include "audio/fmod_session_adapter.h"
#include "ftue_script_runner.h"
#include "renderer.h"
#include "runtime/asset_audit.h"
#include "runtime/parity_script_io.h"
#include "shift/core/string_utils.h"
#include "stb_image_write.h"

namespace carview {
namespace {

namespace fs = std::filesystem;

std::string format_indexed_png(const std::string& out_path, int idx, bool multi) {
  if (!multi) return out_path;
  std::string base = out_path;
  if (base.size() >= 4 && base.compare(base.size() - 4, 4, ".png") == 0) base.resize(base.size() - 4);
  char buf[32];
  std::snprintf(buf, sizeof(buf), "-%03d.png", idx);
  return base + buf;
}

bool write_rgba_png(const fs::path& png_path, uint32_t w, uint32_t h, std::vector<uint8_t>& rgba, std::string& err) {
  std::error_code ec;
  if (!png_path.parent_path().empty()) fs::create_directories(png_path.parent_path(), ec);
  for (size_t i = 3; i < rgba.size(); i += 4) rgba[i] = 255u;
  if (!stbi_write_png(png_path.string().c_str(), int(w), int(h), 4, rgba.data(), int(w * 4u))) {
    err = "failed to write PNG " + png_path.string();
    return false;
  }
  return true;
}

std::vector<ui::Instance> filter_mask_ui_items(std::span<const ui::Instance> items, uint32_t w, uint32_t h,
                                               bool map_open) {
  std::vector<ui::Instance> out;
  out.reserve(items.size());
  const float min_full_w = float(w) * 0.94f;
  const float min_full_h = float(h) * 0.94f;
  for (const auto& it : items) {
    const float rw = std::fabs(it.rect[2] - it.rect[0]);
    const float rh = std::fabs(it.rect[3] - it.rect[1]);
    const uint8_t alpha = static_cast<uint8_t>((it.color >> 24) & 0xFFu);
    if (!map_open && it.kind == ui::kRoundRect && rw >= min_full_w && rh >= min_full_h && alpha < 220u) continue;
    out.push_back(it);
  }
  return out;
}

bool write_ui_artifacts_if_requested(Renderer& renderer, const fs::path& ui_dir, const std::string& stem,
                                     uint64_t frame, uint32_t w, uint32_t h, const ui::List& ui_list,
                                     const std::vector<Fh1UiTextNode>& nodes, bool map_open, fs::path& out_ui_json,
                                     fs::path& out_mask_png) {
  if (ui_dir.empty()) return true;
  std::error_code ec;
  fs::create_directories(ui_dir, ec);
  out_ui_json = ui_dir / (stem + ".ui.json");
  out_mask_png = ui_dir / (stem + ".mask.png");
  std::string err;
  if (!write_ui_tree_json(out_ui_json, stem, frame, w, h, ui_list.items(), err, nodes)) {
    std::fprintf(stderr, "carview: UI tree JSON write warning: %s\n", err.c_str());
  }
  const auto mask_items = filter_mask_ui_items(ui_list.items(), w, h, map_open);
  renderer.set_ui(mask_items);
  err.clear();
  if (!write_ui_alpha_mask_gpu(renderer, out_mask_png, w, h, mask_items, map_open, err)) {
    err.clear();
    if (!write_ui_alpha_mask_png(out_mask_png, w, h, mask_items, err)) {
      std::fprintf(stderr, "carview: UI mask PNG write warning: %s\n", err.c_str());
    }
  }
  renderer.set_ui(ui_list.items());
  return true;
}

void handle_script_ui_edges(const Fh1TestGamepad& pad, uint16_t prev_buttons,
                            const MultiGameHeadlessParityCallbacks& cb) {
  if (!cb.set_ui_screen || !cb.get_ui_screen) return;
  const uint16_t pressed = static_cast<uint16_t>(pad.buttons & ~prev_buttons);
  const MultiGameUiScreen cur = cb.get_ui_screen();
  if (pressed & kXInputStart) {
    cb.set_ui_screen(cur == MultiGameUiScreen::kPause ? MultiGameUiScreen::kHud : MultiGameUiScreen::kPause);
  } else if (pressed & kXInputBack) {
    cb.set_ui_screen(cur == MultiGameUiScreen::kMapOrSeason ? MultiGameUiScreen::kHud
                                                            : MultiGameUiScreen::kMapOrSeason);
  } else if ((pressed & kXInputB) && cur != MultiGameUiScreen::kHud) {
    cb.set_ui_screen(MultiGameUiScreen::kHud);
  }
}

bool capture_fh1test_frame(const DriveConfig& cfg, Renderer& renderer, const std::string& game_id,
                           const std::string& badge, uint32_t fb_w, uint32_t fb_h, uint64_t f, double dt,
                           const std::string& cap_name, const fs::path& out_dir, const fs::path& ui_dir,
                           const MultiGameHeadlessParityCallbacks& cb, const drive::CameraView* locked_view,
                           Fh1TestResultSummary& summary) {
  MultiGameParityFrame cam{};
  cam.hide_hud = cfg.photo_mode || (!cfg.hud && cfg.parity_retail && cfg.dump_ui_tree_dir.empty());
  cb.eval_camera(int(f), locked_view, cam);

  ui::List ui_list;
  std::vector<Fh1UiTextNode> text_nodes;
  if (!cam.hide_hud) cb.build_ui(int(f), cam, ui_list, text_nodes);

  std::vector<uint8_t> rgba;
  std::string err;
  if (!cb.render_frame(int(f), cam, ui_list, rgba, err)) {
    std::fprintf(stderr, "carview(%s): render_frame failed: %s\n", game_id.c_str(), err.c_str());
    return false;
  }
  const fs::path png_path = out_dir / (cap_name + ".png");
  if (!write_rgba_png(png_path, fb_w, fb_h, rgba, err)) {
    std::fprintf(stderr, "carview(%s): %s\n", game_id.c_str(), err.c_str());
    return false;
  }
  fs::path ui_json_p, mask_png_p;
  const bool map_open = cb.get_ui_screen && cb.get_ui_screen() == MultiGameUiScreen::kMapOrSeason;
  if (!cam.hide_hud) {
    write_ui_artifacts_if_requested(renderer, ui_dir, cap_name, f, fb_w, fb_h, ui_list, text_nodes, map_open, ui_json_p,
                                    mask_png_p);
  }

  Fh1TestCaptureRecord rec{};
  rec.frame = f;
  rec.name = cap_name;
  rec.t_s = double(f) * dt;
  rec.png_path = png_path.string();
  rec.ui_json_path = ui_json_p.string();
  rec.mask_png_path = mask_png_p.string();
  if (cb.player_vehicle) {
    if (const drive::Vehicle* v = cb.player_vehicle()) {
      const drive::Vec3 p = v->position();
      rec.pos = {p.x, p.y, p.z};
      rec.speed_mps = std::fabs(v->speed());
    }
  }
  summary.captures.push_back(std::move(rec));
  std::printf("[%s] fh1test-captured %s (f=%llu, %ux%u, ui_items=%zu)\n", badge.c_str(), png_path.string().c_str(),
              static_cast<unsigned long long>(f), fb_w, fb_h, ui_list.items().size());
  return true;
}

int run_fh1test_script_loop(const DriveConfig& cfg, Renderer& renderer, const std::string& game_id,
                            const std::string& badge, uint32_t fb_w, uint32_t fb_h,
                            const MultiGameHeadlessParityCallbacks& cb, const Fh1CameraLock* cam_lock) {
  Fh1TestScript script;
  std::string err;
  if (!load_fh1test_script(cfg.fh1test_script_path, script, err)) {
    std::fprintf(stderr, "carview(%s): failed to load --fh1test script: %s\n", game_id.c_str(), err.c_str());
    return 1;
  }
  const fs::path out_dir = !cfg.fh1test_output_dir.empty() ? cfg.fh1test_output_dir : fs::path("out/fh1test");
  std::error_code ec;
  fs::create_directories(out_dir, ec);
  const fs::path ui_dir = !cfg.dump_ui_tree_dir.empty() ? cfg.dump_ui_tree_dir : out_dir;
  const fs::path phys_path =
      !cfg.physics_jsonl_path.empty() ? cfg.physics_jsonl_path : (out_dir / "physics_trace.jsonl");
  std::ofstream phys_ofs(phys_path, std::ios::trunc);

  drive::ControlSettings ctrl{};
  const uint64_t total_frames = std::max<uint64_t>(1, script.stop_frame);
  const double dt = 1.0 / double(std::max<uint32_t>(1u, script.clock_hz));
  std::vector<audio::LiveAudioTelemetry> audio_frames;
  const bool want_audio = script.has_audio_capture || !cfg.audio_out.empty() || !cfg.audio_tap_path.empty();
  if (want_audio) audio_frames.reserve(size_t(total_frames));
  const fs::path tap_wav_p = !cfg.audio_tap_path.empty()
                                 ? cfg.audio_tap_path
                                 : (!cfg.audio_out.empty() ? cfg.audio_out : (out_dir / "audio_capture.wav"));
  const bool use_live_tap =
      want_audio && cb.begin_live_audio_tap &&
      cb.begin_live_audio_tap(tap_wav_p, std::max(10.0, double(total_frames) * dt + 2.0), /*include_preroll=*/true);

  Fh1TestResultSummary summary{};
  summary.script_path = cfg.fh1test_script_path.string();
  summary.game_id = game_id;
  summary.car = cfg.car;
  summary.parity_retail = cfg.parity_retail;
  summary.camera_locked = (cam_lock != nullptr);
  summary.clock_hz = script.clock_hz;
  summary.width = fb_w;
  summary.height = fb_h;
  summary.stop_frame = total_frames;

  const drive::CameraView locked_view = cam_lock ? cam_lock->to_camera_view() : drive::CameraView{};
  const int substeps = std::max(1, int(std::round(dt / drive::Vehicle::kStep)));
  uint16_t prev_buttons = 0;

  for (uint64_t f = 0; f <= total_frames; ++f) {
    const Fh1TestGamepad pad = script.sample_input(f);
    handle_script_ui_edges(pad, prev_buttons, cb);
    drive::Input inp{};
    double look_yaw = 0.0;
    bool sw_cam = false;
    xinput_to_drive_input(pad, prev_buttons, ctrl, inp, look_yaw, sw_cam);
    prev_buttons = pad.buttons;

    if (f > 0) {
      for (int ss = 0; ss < substeps; ++ss) {
        cb.step_sim(int((f - 1) * uint64_t(substeps) + uint64_t(ss) + 1), true, inp);
        if (use_live_tap && cb.step_live_audio_tap && cb.player_vehicle && cb.player_vehicle()) {
          cb.step_live_audio_tap(*cb.player_vehicle());
        } else if (want_audio && cb.sample_audio) {
          audio_frames.push_back(cb.sample_audio(inp.handbrake));
        }
      }
    }
    if (phys_ofs && cb.player_vehicle) {
      if (const drive::Vehicle* v = cb.player_vehicle()) {
        std::string line = format_physics_jsonl_line(*v, inp, f, double(f) * dt);
        if (cb.transform_physics_jsonl) cb.transform_physics_jsonl(*v, line);
        phys_ofs << line << "\n";
      }
    }
    for (const auto& cap : script.captures) {
      if (cap.frame != f) continue;
      if (!capture_fh1test_frame(cfg, renderer, game_id, badge, fb_w, fb_h, f, dt, cap.name, out_dir, ui_dir, cb,
                                 cam_lock ? &locked_view : nullptr, summary)) {
        return 1;
      }
    }
  }
  if (want_audio) {
    std::string asum;
    if (use_live_tap && cb.flush_live_audio_tap && cb.flush_live_audio_tap(&asum)) {
      std::printf("[%s] %s\n", badge.c_str(), asum.c_str());
    } else if (!audio_frames.empty() && cb.write_audio_wav && cb.write_audio_wav(tap_wav_p, audio_frames, asum)) {
      if (cb.postprocess_audio_wav) cb.postprocess_audio_wav(tap_wav_p, audio_frames);
      std::printf("[%s] %s\n", badge.c_str(), asum.c_str());
    }
  }
  if (!cfg.export_profile_out.empty() && cb.export_profile) cb.export_profile(cfg.export_profile_out);
  (void)write_fh1test_result_json(out_dir / "result.json", summary, err);
  return 0;
}

std::array<float, 4> project_vehicle_screen_bbox(const drive::Vehicle* v, const float vp[16], const double* vp_d,
                                                 uint32_t fb_w, uint32_t fb_h) {
  if (!v) return {0.25f * float(fb_w), 0.35f * float(fb_h), 0.75f * float(fb_w), 0.85f * float(fb_h)};
  const drive::Vec3 p = v->position();
  const auto& vp_params = v->params();
  const double hx = std::clamp(vp_params.size.x * 0.5, 0.70, 1.35);
  const double y_lo = std::clamp(vp_params.sill_height - 0.15, 0.0, 0.40);
  const double y_hi = std::clamp(vp_params.sill_height + vp_params.size.y, 0.95, 2.20);
  const double hz = std::clamp(vp_params.size.z * 0.5, 1.50, 2.80);
  float x0 = float(fb_w), y0 = float(fb_h), x1 = 0.0f, y1 = 0.0f;
  bool any = false;
  auto m = [&](int idx) { return vp_d ? vp_d[idx] : double(vp[idx]); };
  for (int ix = -1; ix <= 1; ix += 2) {
    for (int iy = 0; iy <= 1; ++iy) {
      for (int iz = -1; iz <= 1; iz += 2) {
        const drive::Vec3 wp = p + drive::rotate(v->orientation(), {double(ix) * hx, iy ? y_hi : y_lo,
                                                                    vp_params.body_box_z + double(iz) * hz});
        const double cx = m(0) * wp.x + m(4) * wp.y + m(8) * wp.z + m(12);
        const double cy = m(1) * wp.x + m(5) * wp.y + m(9) * wp.z + m(13);
        const double cw = m(3) * wp.x + m(7) * wp.y + m(11) * wp.z + m(15);
        if (cw <= 0.05) continue;
        const float sx = float((cx / cw * 0.5 + 0.5) * double(fb_w));
        const float sy = float((cy / cw * 0.5 + 0.5) * double(fb_h));
        x0 = std::min(x0, sx);
        y0 = std::min(y0, sy);
        x1 = std::max(x1, sx);
        y1 = std::max(y1, sy);
        any = true;
      }
    }
  }
  if (!any) return {0.25f * float(fb_w), 0.35f * float(fb_h), 0.75f * float(fb_w), 0.85f * float(fb_h)};
  x0 = std::clamp(x0, 0.0f, float(fb_w));
  y0 = std::clamp(y0, 0.0f, float(fb_h));
  return {x0, y0, std::clamp(x1, x0 + 4.0f, float(fb_w)), std::clamp(y1, y0 + 4.0f, float(fb_h))};
}

int run_temporal_burst_capture(const DriveConfig& cfg, const std::string& game_id, const std::string& badge,
                               uint32_t fb_w, uint32_t fb_h, const MultiGameHeadlessParityCallbacks& cb,
                               const drive::CameraView* locked_view) {
  const fs::path burst_dir = !cfg.burst_out_dir.empty() ? cfg.burst_out_dir : fs::path("out/burst");
  std::error_code ec;
  fs::create_directories(burst_dir, ec);
  std::ofstream meta(burst_dir / "burst_meta.json", std::ios::trunc);
  if (meta) {
    meta << "{\n  \"game_id\": \"" << shift::core::json_escape(game_id) << "\",\n"
         << "  \"car\": \"" << shift::core::json_escape(cfg.car) << "\",\n"
         << "  \"width\": " << fb_w << ", \"height\": " << fb_h << ",\n"
         << "  \"frame_count\": " << cfg.burst_frames << ",\n  \"frames\": [\n";
  }
  // Pre-settle vehicle suspension under full service brake + handbrake for 0.5 s before frame 0,
  // then freeze simulation (car pose + dynamic NPC traffic) during the stationary burst so curb
  // chatter and stray traffic headlights never contaminate Tier-1 rasterization flicker metrics.
  drive::Input settle_in{};
  settle_in.brake = 1.0;
  settle_in.handbrake = true;
  for (int settle = 0; settle < 30; ++settle) {
    cb.step_sim(0, true, settle_in);
  }
  const bool have_p0 = (cb.player_vehicle && cb.player_vehicle() != nullptr);
  const drive::Vec3 p0 = have_p0 ? cb.player_vehicle()->position() : drive::Vec3{};
  for (uint32_t f = 0; f < cfg.burst_frames; ++f) {
    MultiGameParityFrame cam{};
    cam.hide_hud = !cfg.hud;
    drive::CameraView orbit_view{};
    const drive::CameraView* use_view = locked_view;
    if (!use_view && have_p0) {
      // Smooth subpixel micro-sweep (~0.57 deg across 60 frames) around the locked settled pivot `p0`.
      const double ang = 0.62 + (double(f) / double(std::max<uint32_t>(1u, cfg.burst_frames))) * 0.010;
      orbit_view.eye = {p0.x + std::sin(ang) * 4.4, p0.y + 1.35, p0.z + std::cos(ang) * 4.4};
      const double dx = p0.x - orbit_view.eye[0];
      const double dy = (p0.y + 0.65) - orbit_view.eye[1];
      const double dz = p0.z - orbit_view.eye[2];
      const double dn = std::max(1e-6, std::sqrt(dx * dx + dy * dy + dz * dz));
      orbit_view.forward = {dx / dn, dy / dn, dz / dn};
      orbit_view.up = {0.0, 1.0, 0.0};
      orbit_view.fov_degrees = 48.0;
      use_view = &orbit_view;
    }
    cb.eval_camera(int(f + 1u), use_view, cam);
    ui::List ui_list;
    std::vector<Fh1UiTextNode> nodes;
    if (!cam.hide_hud) cb.build_ui(int(f + 1u), cam, ui_list, nodes);
    std::vector<uint8_t> rgba;
    std::string err;
    if (!cb.render_frame(int(f + 1u), cam, ui_list, rgba, err)) {
      std::fprintf(stderr, "carview(%s): burst render failed at f=%u: %s\n", game_id.c_str(), f, err.c_str());
      return 1;
    }
    char fname[32];
    std::snprintf(fname, sizeof(fname), "frame_%03u.png", f);
    if (!write_rgba_png(burst_dir / fname, fb_w, fb_h, rgba, err)) return 1;
    const auto bbox = project_vehicle_screen_bbox(cb.player_vehicle ? cb.player_vehicle() : nullptr, cam.vp,
                                                  cam.has_vp_d ? cam.vp_d : nullptr, fb_w, fb_h);
    if (meta) {
      meta << "    {\"frame\": " << f << ", \"file\": \"" << fname << "\", \"car_bbox_screen\": [" << bbox[0] << ", "
           << bbox[1] << ", " << bbox[2] << ", " << bbox[3] << "]}" << (f + 1u < cfg.burst_frames ? "," : "") << "\n";
    }
  }
  if (meta) meta << "  ]\n}\n";
  std::printf("[%s] burst-captured %u frames -> %s\n", badge.c_str(), cfg.burst_frames, burst_dir.string().c_str());
  return 0;
}

bool capture_headless_shot(const DriveConfig& cfg, Renderer& renderer, const std::string& game_id,
                           const std::string& badge, uint32_t fb_w, uint32_t fb_h, int step,
                           const std::string& effective_out, int shots_written, bool multi_shot,
                           const MultiGameHeadlessParityCallbacks& cb, const drive::CameraView* locked_view) {
  MultiGameParityFrame cam{};
  cam.hide_hud = cfg.photo_mode || (!cfg.hud && cfg.dump_ui_tree_dir.empty());
  cb.eval_camera(step, locked_view, cam);
  ui::List ui_list;
  std::vector<Fh1UiTextNode> text_nodes;
  if (!cam.hide_hud) cb.build_ui(step, cam, ui_list, text_nodes);
  std::vector<uint8_t> rgba;
  std::string err;
  if (!cb.render_frame(step, cam, ui_list, rgba, err)) {
    std::fprintf(stderr, "carview(%s): GPU render_offscreen failed: %s\n", game_id.c_str(), err.c_str());
    return false;
  }
  const fs::path png_path = format_indexed_png(effective_out, shots_written, multi_shot);
  if (!write_rgba_png(png_path, fb_w, fb_h, rgba, err)) {
    std::fprintf(stderr, "carview(%s): %s\n", game_id.c_str(), err.c_str());
    return false;
  }
  if (!cfg.dump_ui_tree_dir.empty() && !cam.hide_hud) {
    fs::path ui_json_p, mask_png_p;
    const bool map_open = cb.get_ui_screen && cb.get_ui_screen() == MultiGameUiScreen::kMapOrSeason;
    write_ui_artifacts_if_requested(renderer, cfg.dump_ui_tree_dir, png_path.stem().string(), uint64_t(step), fb_w,
                                    fb_h, ui_list, text_nodes, map_open, ui_json_p, mask_png_p);
  }
  std::printf("[%s] gpu-wrote %s (%ux%u, t=%.2fs, ui_items=%zu, photo=%d)\n", badge.c_str(), png_path.string().c_str(),
              fb_w, fb_h, double(step) * drive::Vehicle::kStep, ui_list.items().size(), cfg.photo_mode ? 1 : 0);
  return true;
}

void write_audit_if_requested(const DriveConfig& cfg, const std::string& badge) {
  if (cfg.audit_out_path.empty()) return;
  std::string aerr;
  if (write_asset_audit_json(cfg.audit_out_path, active_multi_game_asset_audit(), aerr)) {
    std::printf("[%s] asset-audit wrote %s (cars=%u, passed=%d)\n", badge.c_str(), cfg.audit_out_path.string().c_str(),
                active_multi_game_asset_audit().cars_audited, active_multi_game_asset_audit().tier1_passed() ? 1 : 0);
  } else {
    std::fprintf(stderr, "[%s] asset-audit error: %s\n", badge.c_str(), aerr.c_str());
  }
}

int dispatch_special_headless_mode(const DriveConfig& cfg, Renderer& renderer, const std::string& game_id,
                                   const std::string& badge, uint32_t fb_w, uint32_t fb_h,
                                   const MultiGameHeadlessParityCallbacks& cb, const Fh1CameraLock* cam_lock) {
  int rc = -1;
  if (!cfg.ftue_script_path.empty()) {
    rc = run_ftue_script_session(cfg, renderer, game_id, badge, fb_w, fb_h, cb);
  } else if (cfg.burst_frames > 0u) {
    const drive::CameraView lv = cam_lock ? cam_lock->to_camera_view() : drive::CameraView{};
    rc = run_temporal_burst_capture(cfg, game_id, badge, fb_w, fb_h, cb, cam_lock ? &lv : nullptr);
  } else if (!cfg.fh1test_script_path.empty()) {
    rc = run_fh1test_script_loop(cfg, renderer, game_id, badge, fb_w, fb_h, cb, cam_lock);
  }
  if (rc >= 0) write_audit_if_requested(cfg, badge);
  return rc;
}

}  // namespace

int run_multi_game_headless_parity(const DriveConfig& cfg, Renderer& renderer, const std::string& game_id,
                                   const std::string& badge, uint32_t fb_w, uint32_t fb_h,
                                   const MultiGameHeadlessParityCallbacks& cb) {
  std::unique_ptr<Fh1CameraLock> cam_lock;
  if (!cfg.camera_lock_json.empty()) {
    cam_lock = std::make_unique<Fh1CameraLock>();
    std::string err;
    if (!load_camera_lock_json(cfg.camera_lock_json, *cam_lock, err)) {
      std::fprintf(stderr, "carview(%s): failed to load --camera-lock: %s\n", game_id.c_str(), err.c_str());
      return 1;
    }
  }
  if (const int special_rc =
          dispatch_special_headless_mode(cfg, renderer, game_id, badge, fb_w, fb_h, cb, cam_lock.get());
      special_rc >= 0) {
    return special_rc;
  }

  const double total_sec = std::clamp(cfg.seconds > 0.0 ? cfg.seconds : 1.5, 0.05, 60.0);
  const int total_steps = std::max(1, int(std::round(total_sec / drive::Vehicle::kStep)));
  const std::string effective_out = !cfg.photo_out.empty() ? cfg.photo_out.string() : cfg.out;
  const double shot_every = (cfg.every > 0.0) ? cfg.every : total_sec;
  const bool multi_shot = !effective_out.empty() && !cfg.photo_mode && (total_sec / shot_every > 1.5);
  int next_shot_step = (cfg.rewind_demo || cfg.pit_demo || cfg.replay_demo || cfg.photo_mode)
                           ? total_steps
                           : std::max(1, int(std::round(shot_every / drive::Vehicle::kStep)));
  int shots_written = 0;

  std::ofstream phys_ofs;
  if (!cfg.physics_jsonl_path.empty()) {
    std::error_code ec;
    if (!cfg.physics_jsonl_path.parent_path().empty()) fs::create_directories(cfg.physics_jsonl_path.parent_path(), ec);
    phys_ofs.open(cfg.physics_jsonl_path, std::ios::trunc);
  }

  std::vector<audio::LiveAudioTelemetry> audio_frames;
  const fs::path headless_wav = !cfg.audio_tap_path.empty() ? cfg.audio_tap_path : cfg.audio_out;
  const bool use_live_tap =
      !headless_wav.empty() && cb.begin_live_audio_tap &&
      cb.begin_live_audio_tap(headless_wav, std::max(10.0, total_sec + 2.0), /*include_preroll=*/false);
  if (!use_live_tap && !headless_wav.empty()) audio_frames.reserve(size_t(total_steps));

  const drive::CameraView locked_view = cam_lock ? cam_lock->to_camera_view() : drive::CameraView{};
  double peak_kmh = 0.0;
  drive::Vec3 start_pos{};
  if (cb.player_vehicle && cb.player_vehicle()) start_pos = cb.player_vehicle()->position();

  for (int step = 1; step <= total_steps; ++step) {
    cb.step_sim(step, false, drive::Input{});
    if (cb.player_vehicle) {
      if (const drive::Vehicle* v = cb.player_vehicle()) {
        peak_kmh = std::max(peak_kmh, std::fabs(v->speed()) * 3.6);
        if (use_live_tap && cb.step_live_audio_tap) cb.step_live_audio_tap(*v);
        if (phys_ofs) {
          phys_ofs << format_physics_jsonl_line(*v, drive::Input{}, uint64_t(step),
                                                double(step) * drive::Vehicle::kStep)
                   << "\n";
        }
      }
    }
    if (!use_live_tap && !headless_wav.empty() && cb.sample_audio) audio_frames.push_back(cb.sample_audio(false));
    if (!effective_out.empty() && (step == next_shot_step || (step == total_steps && shots_written == 0))) {
      if (!capture_headless_shot(cfg, renderer, game_id, badge, fb_w, fb_h, step, effective_out, shots_written,
                                 multi_shot, cb, cam_lock ? &locked_view : nullptr)) {
        return 1;
      }
      ++shots_written;
      next_shot_step += std::max(1, int(std::round(shot_every / drive::Vehicle::kStep)));
    }
  }

  if (cb.player_vehicle) {
    if (const drive::Vehicle* v = cb.player_vehicle()) {
      const drive::Vec3 end_pos = v->position();
      std::printf("[%s] drive complete: t=%.2fs dist=%.2fm speed=%.1fkm/h (peak=%.1fkm/h) rpm=%.0f gear=%d\n",
                  badge.c_str(), double(total_steps) * drive::Vehicle::kStep,
                  std::hypot(end_pos.x - start_pos.x, end_pos.z - start_pos.z), std::fabs(v->speed()) * 3.6, peak_kmh,
                  v->rpm(), v->gear());
    }
  }

  if (!headless_wav.empty()) {
    std::string asum;
    if (use_live_tap && cb.flush_live_audio_tap && cb.flush_live_audio_tap(&asum)) {
      std::printf("[%s] %s\n", badge.c_str(), asum.c_str());
    } else if (!audio_frames.empty() && cb.write_audio_wav && cb.write_audio_wav(headless_wav, audio_frames, asum)) {
      std::printf("[%s] %s\n", badge.c_str(), asum.c_str());
    }
  }
  if (!cfg.export_profile_out.empty() && cb.export_profile) cb.export_profile(cfg.export_profile_out);
  write_audit_if_requested(cfg, badge);
  return 0;
}

int score_car_body_atlas(std::string_view base, std::string_view /*media_name*/, bool loaded_lod0) {
  const bool is_lod0_tex = (base.find("lod0") != std::string_view::npos);
  if (base == "nodamage_lod0.xds") return loaded_lod0 ? 110 : 80;
  if (base == "nodamage.xds") return loaded_lod0 ? 85 : 110;
  if (base.find("nodamage_lod0") != std::string_view::npos) return loaded_lod0 ? 100 : 75;
  if (base.find("nodamage") != std::string_view::npos) return loaded_lod0 ? 80 : 100;
  if (base.find("exterior") != std::string_view::npos) return (is_lod0_tex == loaded_lod0) ? 72 : 62;
  if (base.find("damage") == std::string_view::npos && base.find("interior") == std::string_view::npos &&
      base.find("light") == std::string_view::npos && base.find("wood") == std::string_view::npos &&
      base.find("cockpit") == std::string_view::npos && base.find("dirt") == std::string_view::npos &&
      base.find("livery") == std::string_view::npos) {
    return (is_lod0_tex == loaded_lod0) ? 55 : 40;
  }
  return 0;
}

void attach_shared_fmod_parity_hooks(MultiGameHeadlessParityCallbacks& cb) {
  const size_t frames_per_step = static_cast<size_t>(std::max(1l, std::lround(drive::Vehicle::kStep * 48000.0)));
  cb.begin_live_audio_tap = [](const std::filesystem::path& wav_path, double duration_s, bool include_preroll) -> bool {
    FmodSessionAdapter* live = active_fmod_audio_adapter();
    if (!live || !live->active()) return false;
    if (include_preroll) live->set_music_gain(0.0f);
    live->enable_pcm_tap(wav_path, duration_s, include_preroll);
    return true;
  };
  cb.step_live_audio_tap = [frames_per_step](const drive::Vehicle& v) {
    if (FmodSessionAdapter* live = active_fmod_audio_adapter(); live && live->active()) {
      live->push_vehicle(v, false);
      live->step_offline_frames(frames_per_step);
    }
  };
  cb.flush_live_audio_tap = [](std::string* out_summary) -> bool {
    FmodSessionAdapter* live = active_fmod_audio_adapter();
    return live && live->active() && live->flush_pcm_tap(out_summary);
  };
  cb.transform_physics_jsonl = [](const drive::Vehicle& v, std::string& line) {
    const double r_mean = 0.5 * (v.params().tyre_radius[0] + v.params().tyre_radius[2]);
    const double y_cg = v.position().y + (r_mean > 0.1 ? r_mean : 0.34);
    const auto yp = line.find("\"y\":");
    const auto zp = (yp != std::string::npos) ? line.find(",\"z\":", yp) : std::string::npos;
    if (yp != std::string::npos && zp != std::string::npos) {
      char ybuf[40];
      std::snprintf(ybuf, sizeof(ybuf), "\"y\":%.5f", y_cg);
      line.replace(yp, zp - yp, ybuf);
    }
  };
}

}  // namespace carview
