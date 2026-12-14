#include "shift/ui/anark_evaluator.h"

#include <algorithm>
#include <cmath>

#include "shift/core/string_utils.h"

namespace shift::ui::v4 {
namespace {

float eval_cubic(float p0, float c1, float c2, float p1, float u) {
  const float inv = 1.0f - u;
  return inv * inv * inv * p0 + 3.0f * inv * inv * u * c1 + 3.0f * inv * u * u * c2 + u * u * u * p1;
}

float eval_cubic_deriv(float p0, float c1, float c2, float p1, float u) {
  const float inv = 1.0f - u;
  return 3.0f * inv * inv * (c1 - p0) + 6.0f * inv * u * (c2 - c1) + 3.0f * u * u * (p1 - c2);
}

// Solves cubic Bezier time polynomial B_t(u) = t_target for u in [0, 1] using
// damped Newton-Raphson with bisection bracket fallback (monotone time curves).
float solve_bezier_u(float t0, float c1_t, float c2_t, float t1, float target) {
  float lo = 0.0f;
  float hi = 1.0f;
  float u = (t1 > t0) ? std::clamp((target - t0) / (t1 - t0), 0.0f, 1.0f) : 0.0f;
  for (int iter = 0; iter < 12; ++iter) {
    const float f = eval_cubic(t0, c1_t, c2_t, t1, u) - target;
    if (std::fabs(f) < 1e-4f) return u;
    if (f < 0.0f) {
      lo = u;
    } else {
      hi = u;
    }
    const float df = eval_cubic_deriv(t0, c1_t, c2_t, t1, u);
    const float next = (std::fabs(df) > 1e-5f) ? (u - f / df) : (0.5f * (lo + hi));
    u = (next > lo && next < hi) ? next : 0.5f * (lo + hi);
  }
  return u;
}

}  // namespace

float evaluate_curve_v4(const BgfCurve& curve, float time_ms) {
  if (curve.keys.empty()) return 0.0f;
  if (curve.keys.size() == 1u || time_ms <= static_cast<float>(curve.keys.front().time_ms)) {
    return curve.keys.front().value;
  }
  if (time_ms >= static_cast<float>(curve.keys.back().time_ms)) {
    return curve.keys.back().value;
  }
  for (size_t i = 0; i + 1u < curve.keys.size(); ++i) {
    const BgfKeyframe& k0 = curve.keys[i];
    const BgfKeyframe& k1 = curve.keys[i + 1u];
    const float t0 = static_cast<float>(k0.time_ms);
    const float t1 = static_cast<float>(k1.time_ms);
    if (time_ms < t0 || time_ms > t1) continue;
    if (t1 <= t0) return k1.value;

    const bool has_time_handles = (k0.c1_time_ms != 0u || k0.c2_time_ms != 0u);
    const float u = has_time_handles ? solve_bezier_u(t0, static_cast<float>(k0.c1_time_ms),
                                                      static_cast<float>(k0.c2_time_ms), t1, time_ms)
                                     : std::clamp((time_ms - t0) / (t1 - t0), 0.0f, 1.0f);
    const bool has_val_handles = (std::fabs(k0.c1_value) > 1e-6f || std::fabs(k0.c2_value) > 1e-6f || has_time_handles);
    if (!has_val_handles) {
      return k0.value + (k1.value - k0.value) * u;
    }
    return eval_cubic(k0.value, k0.c1_value, k0.c2_value, k1.value, u);
  }
  return curve.keys.back().value;
}

void restart_dynamic_curve_v4(BgfCurve& curve, float live_value) {
  if (curve.keys.size() < 2u) return;
  BgfKeyframe& k0 = curve.keys[0];
  const BgfKeyframe& k1 = curve.keys[1];
  const float old_span = k1.value - k0.value;
  const float new_span = k1.value - live_value;
  if (std::fabs(old_span) > 1e-5f) {
    const float f1 = (k0.c1_value - k0.value) / old_span;
    const float f2 = (k0.c2_value - k0.value) / old_span;
    k0.c1_value = live_value + f1 * new_span;
    k0.c2_value = live_value + f2 * new_span;
  } else {
    k0.c1_value = live_value;
    k0.c2_value = live_value;
  }
  k0.value = live_value;
}

bool SlideClock::advance(float dt_ms) {
  if (paused || dt_ms <= 0.0f) return false;
  if (duration_ms <= 0.0f) {
    time_ms = 0.0f;
    return true;
  }

  const uint8_t play_mode = flags & 0x03u;
  const bool ping_pong = ((flags & 0x10u) != 0u) || (play_mode == 2u);
  const bool loop = (play_mode == 1u);

  if (ping_pong) {
    time_ms += reversed ? -dt_ms : dt_ms;
    if (time_ms >= duration_ms) {
      time_ms = duration_ms - std::fmod(time_ms - duration_ms, duration_ms);
      reversed = true;
    } else if (time_ms <= 0.0f) {
      time_ms = std::fmod(-time_ms, duration_ms);
      reversed = false;
    }
    return false;
  }

  time_ms += dt_ms;
  if (loop) {
    if (time_ms >= duration_ms) time_ms = std::fmod(time_ms, duration_ms);
    return false;
  }

  if (time_ms >= duration_ms) {
    time_ms = duration_ms;
    return true;
  }
  return false;
}

// ---------------- Ui4ViewModel ----------------

void Ui4ViewModel::set_text(std::string_view key, std::string value) {
  texts_[shift::core::lower_ascii(key)] = std::move(value);
}

void Ui4ViewModel::set_number(std::string_view key, float value) {
  numbers_[shift::core::lower_ascii(key)] = value;
}

void Ui4ViewModel::set_bool(std::string_view key, bool value) {
  bools_[shift::core::lower_ascii(key)] = value;
}

void Ui4ViewModel::set_texture(std::string_view key, std::string path) {
  textures_[shift::core::lower_ascii(key)] = std::move(path);
}

void Ui4ViewModel::set_list(std::string_view key, std::vector<Ui4ListItem> items) {
  lists_[shift::core::lower_ascii(key)] = std::move(items);
}

const std::string* Ui4ViewModel::find_text(std::string_view key) const {
  const auto it = texts_.find(shift::core::lower_ascii(key));
  return it != texts_.end() ? &it->second : nullptr;
}

float Ui4ViewModel::find_number(std::string_view key, float fallback) const {
  const auto it = numbers_.find(shift::core::lower_ascii(key));
  return it != numbers_.end() ? it->second : fallback;
}

bool Ui4ViewModel::find_bool(std::string_view key, bool fallback) const {
  const auto it = bools_.find(shift::core::lower_ascii(key));
  return it != bools_.end() ? it->second : fallback;
}

const std::string* Ui4ViewModel::find_texture(std::string_view key) const {
  const auto it = textures_.find(shift::core::lower_ascii(key));
  return it != textures_.end() ? &it->second : nullptr;
}

const std::vector<Ui4ListItem>* Ui4ViewModel::find_list(std::string_view key) const {
  const auto it = lists_.find(shift::core::lower_ascii(key));
  return it != lists_.end() ? &it->second : nullptr;
}

std::string Ui4ViewModel::localize(std::string_view key) const {
  if (localizer_) {
    std::string res = localizer_(key);
    if (!res.empty()) return res;
  }
  return std::string(key);
}

}  // namespace shift::ui::v4
