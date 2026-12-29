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

  // Physical per-frame 180-deg shutter: never scale > 1.0x across multiple frames at 60-144 Hz
  // (avoids 4x multi-frame ghost overlap and 5-tap quintuple-vision strobing while staying bit-identical at 30 Hz).
  static float compute_shutter_scale(float dt_sec) {
    if (!std::isfinite(dt_sec) || dt_sec <= 0.0f) return 1.0f;
    return 1.0f;
  }

  // Decides whether the current present advances motion history (pose stepped or >= 50 ms parked
  // timeout -> exact 0 velocity when stationary) vs. a repeated-pose high-Hz present (< 50 ms)
  // that must replay saved_prev_vp to prevent sharp<->blurred strobing at 60-144 Hz.
  // Note: frame_seq increments on every VdSwap present (100-144 Hz), NOT only on guest pose steps.
  bool decide_frame_stepped(uint64_t /*frame_seq*/, bool pose_changed, bool had_prev_vp, float dt_sec,
                            bool* out_parked_timeout = nullptr) {
    const float dt = std::clamp(dt_sec, 0.001f, 1.0f);
    accum_dt_sec = std::min(accum_dt_sec + dt, 1.0f);
    const bool parked_timeout = had_prev_vp && !pose_changed && (accum_dt_sec >= 0.05f);
    if (out_parked_timeout) *out_parked_timeout = parked_timeout;
    const bool stepped = !had_prev_vp || pose_changed || parked_timeout;
    if (stepped) {
      if (had_prev_vp && accum_dt_sec <= 0.075f) {
        const float sample = std::clamp(accum_dt_sec, 1.0f / 120.0f, 0.075f);
        step_dt_sec = step_dt_sec * 0.85f + sample * 0.15f;
      }
      accum_dt_sec = 0.0f;
    }
    return stepped;
  }

  float update_step_cadence(float dt_sec, bool stepped, bool had_prev_vp) {
    const float dt = std::clamp(dt_sec, 0.001f, 1.0f);
    accum_dt_sec = std::min(accum_dt_sec + dt, 1.0f);
    if (stepped) {
      if (had_prev_vp && accum_dt_sec <= 0.075f) {
        const float sample = std::clamp(accum_dt_sec, 1.0f / 120.0f, 0.075f);
        step_dt_sec = step_dt_sec * 0.85f + sample * 0.15f;
      }
      accum_dt_sec = 0.0f;
    }
    return compute_shutter_scale(step_dt_sec);
  }

  // Updates step cadence and returns guest-authoritative shutter_scale (1.0 driving, 0.0 on cut).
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

    const bool had_prev_vp = has_last_vp;
    bool pose_changed = !had_prev_vp;
    if (had_prev_vp) {
      float max_diff = 0.0f;
      for (int i = 0; i < 16; ++i) max_diff = std::max(max_diff, std::fabs(vp_model[i] - last_vp[i]));
      double eye_diff = 0.0;
      for (int i = 0; i < 3; ++i) eye_diff = std::max(eye_diff, std::fabs(frame.eye_d[i] - last_eye_d[i]));
      pose_changed = (max_diff > 1e-6f) || (eye_diff > 1e-5);
    }
    bool parked_timeout = false;
    const bool stepped =
        decide_frame_stepped(frame.frame_seq, pose_changed, had_prev_vp, frame.dt_sec, &parked_timeout);
    const float shutter_scale = compute_shutter_scale(step_dt_sec);
    if (stepped) {
      std::memcpy(last_vp, vp_model, sizeof(last_vp));
      std::memcpy(last_eye_d, frame.eye_d, sizeof(last_eye_d));
      has_last_vp = true;
    }
    // Only replay previous-step VP on repeated frames for pure velocity motion blur.
    // Temporal upscalers (FSR 2/3, DLSS, TAA) and motion-based Frame Gen require exact
    // zero velocity on non-stepped frames so history is not warped into empty space.
    if (frame.want_motion_vectors == 0u) {
      carview::BorrowedVulkanBridge::sync_stepped_motion_history(r, stepped, saved_prev_vp, saved_prev_scene,
                                                                 saved_valid, saved_post_prev_vp, saved_post_valid);
      if (parked_timeout) {
        saved_valid = false;
        saved_post_valid = false;
      }
    }
    return shutter_scale;
  }

  static void apply_clip_jitter(const double src_d[16], float jx_uv, float jy_uv, double dst_d[16], float dst_f[16]) {
    const double jx2 = 2.0 * double(jx_uv);
    const double jy2 = 2.0 * double(jy_uv);
    for (int c = 0; c < 4; ++c) {
      const double w = src_d[c * 4 + 3];
      dst_d[c * 4 + 0] = src_d[c * 4 + 0] + jx2 * w;
      dst_d[c * 4 + 1] = src_d[c * 4 + 1] + jy2 * w;
      dst_d[c * 4 + 2] = src_d[c * 4 + 2];
      dst_d[c * 4 + 3] = w;
    }
    for (int i = 0; i < 16; ++i) dst_f[i] = float(dst_d[i]);
  }

  static void remove_clip_jitter(const float src[16], float jx_uv, float jy_uv, float dst[16]) {
    const float jx2 = 2.0f * jx_uv;
    const float jy2 = 2.0f * jy_uv;
    for (int c = 0; c < 4; ++c) {
      const float w = src[c * 4 + 3];
      dst[c * 4 + 0] = src[c * 4 + 0] - jx2 * w;
      dst[c * 4 + 1] = src[c * 4 + 1] - jy2 * w;
      dst[c * 4 + 2] = src[c * 4 + 2];
      dst[c * 4 + 3] = w;
    }
  }

  bool finalize_jittered_motion(carview::Renderer& r, const ShiftFrameDesc& frame, const float* mv_vp_jit,
                                const float vp_jit_f[16], bool showroom_mode, bool has_tod) {
    float mv_vp_unjit[16]{};
    remove_clip_jitter(mv_vp_jit ? mv_vp_jit : vp_jit_f, frame.jitter_uv_x, frame.jitter_uv_y, mv_vp_unjit);
    return finalize_frame_motion(r, frame, mv_vp_unjit, showroom_mode, has_tod);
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
      ps.motion_blur_strength = std::clamp(ps.motion_blur_strength * shutter_scale, 0.0f, 4.0f);
      r.set_post_settings(ps);
    }
    return false;
  }
};

}  // namespace shift::forzatech_render
