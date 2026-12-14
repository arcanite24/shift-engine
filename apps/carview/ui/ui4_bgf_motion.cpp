#include "ui/ui4_bgf_motion.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>

namespace carview::ui4motion {
namespace {

struct IntroState {
  float elapsed_s = 0.0f;
  float last_step_s = 0.0f;
};

struct CarouselState {
  int last_cursor = -1;
  float glide_from_dx = 0.0f;
  float glide_elapsed_s = 1.0f;
  float pop_elapsed_s = 1.0f;
};

struct FocusState {
  int last_key = -1;
  float elapsed_s = 1.0f;
};

std::unordered_map<std::string, IntroState>& intro_states() {
  static std::unordered_map<std::string, IntroState> s;
  return s;
}

std::unordered_map<std::string, CarouselState>& carousel_states() {
  static std::unordered_map<std::string, CarouselState> s;
  return s;
}

std::unordered_map<std::string, FocusState>& focus_states() {
  static std::unordered_map<std::string, FocusState> s;
  return s;
}

}  // namespace

float ease_out_cubic(float t01) {
  const float t = std::clamp(t01, 0.0f, 1.0f);
  const float inv = 1.0f - t;
  return 1.0f - inv * inv * inv;
}

float apply_rotation_helper_intro(SceneScreen& sc, std::string_view slot_key, float dt_sec) {
  if (!sc.ok()) return 1.0f;
  const int rh = sc.node("RotationHelper");
  if (rh < 0 || !sc.scene().scene()) return 1.0f;
  const auto& nodes = sc.scene().scene()->nodes;
  if (size_t(rh) >= nodes.size()) return 1.0f;

  const float base_sx = std::fabs(nodes[size_t(rh)].sx);
  if (base_sx <= 0.05f || base_sx >= 0.96f) return 1.0f;

  auto& st = intro_states()[std::string(slot_key)];
  st.elapsed_s = std::min(2.0f, st.elapsed_s + std::clamp(dt_sec, 0.0f, 0.1f));

  // Retail 108.bgf RotationHelper INTRO animates scale 0.8 -> 1.0 over 400 ms.
  constexpr float kIntroDurSec = 0.34f;
  const float ease = ease_out_cubic(st.elapsed_s / kIntroDurSec);
  const float target_world_scale = base_sx + (1.0f - base_sx) * ease;
  const float override_scale = target_world_scale / base_sx;
  sc.show(rh, std::clamp(0.25f + 0.75f * ease, 0.0f, 1.0f));
  sc.at(rh).scale = override_scale;
  return override_scale;
}

std::array<float, 4> map_scaled_rect(const std::array<float, 4>& rect, float rh_scale, float dx, float dy) {
  const float r0 = rect[0] + dx;
  const float r1 = rect[1] + dy;
  const float r2 = rect[2] + dx;
  const float r3 = rect[3] + dy;
  if (std::fabs(rh_scale - 1.0f) < 1e-4f) return {r0, r1, r2, r3};
  constexpr float kCx = 640.0f;
  constexpr float kCy = 360.0f;
  return {
      kCx + (r0 - kCx) * rh_scale,
      kCy + (r1 - kCy) * rh_scale,
      kCx + (r2 - kCx) * rh_scale,
      kCy + (r3 - kCy) * rh_scale,
  };
}

CarouselMotionResult step_carousel_motion(std::string_view slot_key, int cursor, float item_pitch_px, float dt_sec) {
  auto& st = carousel_states()[std::string(slot_key)];
  const float step = std::clamp(dt_sec, 0.0f, 0.1f);
  if (st.last_cursor < 0) {
    st.last_cursor = cursor;
    st.glide_from_dx = 0.0f;
    st.glide_elapsed_s = 1.0f;
    st.pop_elapsed_s = 0.0f;
  } else if (st.last_cursor != cursor) {
    const int delta = std::clamp(cursor - st.last_cursor, -3, 3);
    st.last_cursor = cursor;
    st.glide_from_dx = float(delta) * item_pitch_px * 0.65f;
    st.glide_elapsed_s = 0.0f;
    st.pop_elapsed_s = 0.0f;
  }
  st.glide_elapsed_s = std::min(1.0f, st.glide_elapsed_s + step);
  st.pop_elapsed_s = std::min(1.0f, st.pop_elapsed_s + step);

  constexpr float kGlideDurSec = 0.18f;
  constexpr float kPopDurSec = 0.16f;
  CarouselMotionResult out{};
  out.glide_dx = st.glide_from_dx * (1.0f - ease_out_cubic(st.glide_elapsed_s / kGlideDurSec));
  out.focus_pop_01 = ease_out_cubic(st.pop_elapsed_s / kPopDurSec);
  return out;
}

float step_focus_pop(std::string_view slot_key, int focus_key, float dt_sec) {
  auto& st = focus_states()[std::string(slot_key)];
  const float step = std::clamp(dt_sec, 0.0f, 0.1f);
  if (st.last_key != focus_key) {
    st.last_key = focus_key;
    st.elapsed_s = 0.0f;
  }
  st.elapsed_s = std::min(1.0f, st.elapsed_s + step);
  constexpr float kPopDurSec = 0.15f;
  return ease_out_cubic(st.elapsed_s / kPopDurSec);
}

void reset_motion(std::string_view slot_key) {
  if (slot_key.empty()) {
    intro_states().clear();
    carousel_states().clear();
    focus_states().clear();
    return;
  }
  const std::string k(slot_key);
  intro_states().erase(k);
  carousel_states().erase(k);
  focus_states().erase(k);
}

void draw_stat_bar_fills(ui::List& out_ui, const SceneFrame& f, std::span<const StatBarDrawSpec> bars, float rh_scale) {
  constexpr uint32_t kFillWhite = ui::rgba(248, 250, 252, 255);
  for (const auto& b : bars) {
    const auto r = map_scaled_rect(b.track_rect, rh_scale);
    const float w = r[2] - r[0];
    const float h = r[3] - r[1];
    if (w <= 2.0f || h <= 0.5f) continue;
    const float ratio = std::clamp(b.fill_ratio_01, 0.0f, 1.0f);
    if (ratio <= 1e-3f) continue;
    const float fw_fill = std::max(2.0f, w * ratio);
    out_ui.rect(f.x(r[0]), f.y(r[1]), f.x(r[0] + fw_fill), f.y(r[3]), kFillWhite);
  }
}

}  // namespace carview::ui4motion
