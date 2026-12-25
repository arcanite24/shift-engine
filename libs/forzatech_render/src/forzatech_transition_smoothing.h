// Pure-math temporal smoothing helpers for ambient SH probes, biome zone transitions,
// dawn/dusk shadow weight, scenario EV shifts, and cockpit/exterior auto-exposure curves.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace shift::forzatech_render {

// Tracks first-frame init and genuine >150m teleports without confusing sentinel zone -1
// (outside all PostProcessingZones polygons) with an uninitialized teleport.
inline bool compute_zone_teleported(bool& initialized, double eye_x, double eye_z, double& last_x, double& last_z) {
  const double dx = eye_x - last_x;
  const double dz = eye_z - last_z;
  const bool teleported = !initialized || (dx * dx + dz * dz > 150.0 * 150.0);
  initialized = true;
  last_x = eye_x;
  last_z = eye_z;
  return teleported;
}

// Smoothly blends exterior (0.0) <-> cockpit (1.0) exposure curve & windshield metering band.
inline float advance_cockpit_exposure_blend(float& blend, bool& initialized, bool is_cockpit, float dt_sec, bool snap) {
  const float target = is_cockpit ? 1.0f : 0.0f;
  if (!initialized || snap || !(dt_sec > 0.0f) || !std::isfinite(dt_sec)) {
    blend = target;
    initialized = true;
    return blend;
  }
  const float a = 1.0f - std::exp(-std::clamp(dt_sec, 0.0f, 0.25f) / 0.25f);
  blend += (target - blend) * a;
  if (std::fabs(target - blend) < 1e-4f) blend = target;
  return std::clamp(blend, 0.0f, 1.0f);
}

// Smoothly filters 4-band L1 RGB SH probe coefficients and blend weight (tau = 0.35 s)
// so async SH index arrival and tile-seam crossings never pop car ambient in 1 frame.
inline void smooth_sh_l1_step(std::array<std::array<float, 4>, 3>& cur_c, bool& cur_valid, float& cur_blend,
                              const std::array<std::array<float, 4>, 3>& target_c, bool target_valid,
                              float target_blend, float dt_sec, bool snap) {
  const float tb = target_valid ? std::clamp(target_blend, 0.0f, 1.0f) : 0.0f;
  if (!target_valid) {
    if (snap || !(dt_sec > 0.0f) || !std::isfinite(dt_sec)) {
      cur_c = {};
      cur_valid = false;
      cur_blend = 0.0f;
      return;
    }
    const float a = 1.0f - std::exp(-std::clamp(dt_sec, 0.0f, 0.25f) / 0.35f);
    cur_blend += (0.0f - cur_blend) * a;
    if (cur_blend < 1e-3f) {
      cur_c = {};
      cur_valid = false;
      cur_blend = 0.0f;
    }
    return;
  }
  if (snap || !cur_valid || !(dt_sec > 0.0f) || !std::isfinite(dt_sec)) {
    const bool first_fade_in = (!snap && !cur_valid && cur_blend <= 1e-4f && dt_sec > 0.0f && std::isfinite(dt_sec));
    cur_c = target_c;
    cur_valid = true;
    if (first_fade_in) {
      const float a = 1.0f - std::exp(-std::clamp(dt_sec, 0.0f, 0.25f) / 0.35f);
      cur_blend = std::clamp(tb * a, 0.0f, tb);
    } else {
      cur_blend = tb;
    }
    return;
  }
  const float a = 1.0f - std::exp(-std::clamp(dt_sec, 0.0f, 0.25f) / 0.35f);
  for (int ch = 0; ch < 3; ++ch)
    for (int b = 0; b < 4; ++b)
      cur_c[size_t(ch)][size_t(b)] += (target_c[size_t(ch)][size_t(b)] - cur_c[size_t(ch)][size_t(b)]) * a;
  cur_valid = true;
  cur_blend += (tb - cur_blend) * a;
  if (std::fabs(tb - cur_blend) < 1e-4f) cur_blend = tb;
}

// Smoothly filters renderscenarios.zip ExposureShiftScale EV deltas (tau = 0.50 s)
// so AI traffic count crossings never cause 1-frame exposure snaps.
inline float smooth_scenario_ev_delta(float& cur_ev, bool& initialized, float target_ev, float dt_sec, bool snap) {
  if (!initialized || snap || !(dt_sec > 0.0f) || !std::isfinite(dt_sec)) {
    cur_ev = target_ev;
    initialized = true;
    return cur_ev;
  }
  const float a = 1.0f - std::exp(-std::clamp(dt_sec, 0.0f, 0.25f) / 0.50f);
  cur_ev += (target_ev - cur_ev) * a;
  if (std::fabs(target_ev - cur_ev) < 1e-4f) cur_ev = target_ev;
  return cur_ev;
}

}  // namespace shift::forzatech_render
