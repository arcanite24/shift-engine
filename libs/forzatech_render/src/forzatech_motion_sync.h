#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "borrowed_renderer.h"
#include "shift/forzatech_render_api.h"

namespace shift::forzatech_render {

// Tracks camera-step cadence (e.g. 30 Hz guest simulation presented at 60-144+ Hz)
// so motion vectors never strobe between 0 and over-amplified jumps, and normalizes
// motion-blur shutter strength to a consistent 30 Hz reference shutter window.
struct ForzaTechMotionSync {
  float last_vp[16]{};
  double last_eye_d[3]{};
  float saved_prev_vp[16]{};
  float saved_post_prev_vp[16]{};
  carview::Renderer::MotionSceneState saved_prev_scene{};
  bool has_last_vp = false;
  bool saved_valid = false;
  bool saved_post_valid = false;
  float accum_dt_sec = 1.0f / 30.0f;
  float step_dt_sec = 1.0f / 30.0f;
  uint8_t last_camera_mode = 255u;
  uint8_t last_rewinding = 0u;
  uint8_t last_showroom = 0u;

  void reset(carview::Renderer& r) {
    has_last_vp = false;
    saved_valid = false;
    saved_post_valid = false;
    last_eye_d[0] = last_eye_d[1] = last_eye_d[2] = 0.0;
    accum_dt_sec = 1.0f / 30.0f;
    step_dt_sec = 1.0f / 30.0f;
    carview::BorrowedVulkanBridge::reset_motion_history(r);
  }

  // Updates step cadence and returns shutter_scale = clamp((1/30) / step_dt, 0.25, 2.0).
  float update_and_sync(carview::Renderer& r, const ShiftFrameDesc& frame, const float vp_model[16],
                        bool showroom_mode) {
    const bool mode_cut =
        has_last_vp && (frame.camera_mode != last_camera_mode || frame.is_rewinding != last_rewinding ||
                        uint8_t(showroom_mode || frame.is_showroom != 0u) != last_showroom);
    last_camera_mode = frame.camera_mode;
    last_rewinding = frame.is_rewinding;
    last_showroom = uint8_t(showroom_mode || frame.is_showroom != 0u);

    const bool cut = ((frame.post_fx_flags & SHIFT_POST_FX_CAMERA_CUT) != 0u) || mode_cut || frame.is_paused != 0u ||
                     frame.is_rewinding != 0u || last_showroom != 0u;
    if (cut) {
      reset(r);
      std::memcpy(last_vp, vp_model, sizeof(last_vp));
      std::memcpy(last_eye_d, frame.eye_d, sizeof(last_eye_d));
      has_last_vp = true;
      return 0.0f;
    }

    const float dt = std::clamp(frame.dt_sec, 0.001f, 1.0f);
    accum_dt_sec = std::min(accum_dt_sec + dt, 1.0f);
    bool stepped = !has_last_vp;
    if (has_last_vp) {
      float max_diff = 0.0f;
      for (int i = 0; i < 16; ++i) max_diff = std::max(max_diff, std::fabs(vp_model[i] - last_vp[i]));
      double eye_diff = 0.0;
      for (int i = 0; i < 3; ++i) eye_diff = std::max(eye_diff, std::fabs(frame.eye_d[i] - last_eye_d[i]));
      stepped = (max_diff > 1e-6f) || (eye_diff > 1e-5);
    }
    if (stepped) {
      if (has_last_vp) step_dt_sec = std::clamp(accum_dt_sec, 1.0f / 240.0f, 1.0f);
      accum_dt_sec = 0.0f;
      std::memcpy(last_vp, vp_model, sizeof(last_vp));
      std::memcpy(last_eye_d, frame.eye_d, sizeof(last_eye_d));
      has_last_vp = true;
    }
    carview::BorrowedVulkanBridge::sync_stepped_motion_history(r, stepped, saved_prev_vp, saved_prev_scene, saved_valid,
                                                               saved_post_prev_vp, saved_post_valid);
    // Normalize per-step screen velocity (proportional to step_dt_sec) to a retail 30 Hz shutter window.
    return std::clamp((1.0f / 30.0f) / std::max(step_dt_sec, 1.0f / 240.0f), 0.10f, 1.25f);
  }

  bool finalize_frame_motion(carview::Renderer& r, const ShiftFrameDesc& frame, const float vp_model[16],
                             bool showroom_mode, bool has_tod) {
    const float shutter_scale = update_and_sync(r, frame, vp_model, showroom_mode);
    r.set_camera_vp(vp_model, frame.jitter_uv_x, frame.jitter_uv_y);
    auto ps = r.post_settings();
    if (!has_tod || shutter_scale <= 0.0f) {
      ps.motion_blur = false;
      ps.motion_blur_strength = 0.0f;
      r.set_post_settings(ps);
      return shutter_scale <= 0.0f;
    } else if (ps.motion_blur) {
      ps.motion_blur_strength = std::clamp(ps.motion_blur_strength * shutter_scale, 0.0f, 1.15f);
      r.set_post_settings(ps);
    }
    return false;
  }
};

}  // namespace shift::forzatech_render
