#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string_view>
#include <vector>

#include "scene_screen.h"
#include "ui.h"

namespace carview::ui4motion {

struct StatBarDrawSpec {
  std::array<float, 4> track_rect{0.0f, 0.0f, 0.0f, 0.0f};  // canvas-space StatBarEmpty rect
  float fill_ratio_01 = 0.0f;
};

struct CarouselMotionResult {
  float glide_dx = 0.0f;      // smooth decaying horizontal carousel slide offset (canvas px)
  float focus_pop_01 = 1.0f;  // smooth [0..1] ease-out elevation progress for the focused item
};

// Evaluates smooth cubic ease-out in [0, 1].
float ease_out_cubic(float t01);

// Advances the ease-out INTRO progress [0..1] for `slot_key`.
float step_intro_ease(std::string_view slot_key, float dt_sec, float duration_sec = 0.34f);

// Applies Anark BGF RotationHelper INTRO zoom (e.g. 0.8 -> 1.0 over 0.34 s) to `sc`,
// returning the effective scale multiplier applied around canvas center (640, 360).
// Returns 1.0f when no sub-unit RotationHelper scale is present.
inline float apply_rotation_helper_intro(SceneScreen& sc, std::string_view slot_key, float dt_sec) {
  if (!sc.ok()) return 1.0f;
  const int rh = sc.node("RotationHelper");
  if (rh < 0 || !sc.scene().scene()) return 1.0f;
  const auto& nodes = sc.scene().scene()->nodes;
  if (size_t(rh) >= nodes.size()) return 1.0f;
  const float base_sx = std::fabs(nodes[size_t(rh)].sx);
  if (base_sx <= 0.05f || base_sx >= 0.96f) return 1.0f;
  const float ease = step_intro_ease(slot_key, dt_sec, 0.34f);
  const float override_scale = (base_sx + (1.0f - base_sx) * ease) / base_sx;
  sc.show(rh, std::clamp(0.25f + 0.75f * ease, 0.0f, 1.0f));
  sc.at(rh).scale = override_scale;
  return override_scale;
}

// Maps a raw BSG canvas-space rectangle through RotationHelper's center (640, 360) scale.
std::array<float, 4> map_scaled_rect(const std::array<float, 4>& rect, float rh_scale, float dx = 0.0f,
                                     float dy = 0.0f);

// Advances smooth horizontal carousel glide and focus pop-up elevation when `cursor` changes.
CarouselMotionResult step_carousel_motion(std::string_view slot_key, int cursor, float item_pitch_px, float dt_sec);

// Advances smooth focus pop-up progress [0..1] for grid/tile menus (Pause, Perks, Hub, Garage).
float step_focus_pop(std::string_view slot_key, int focus_key, float dt_sec);

// Resets cached motion timers for `slot_key` (or all slots when empty).
void reset_motion(std::string_view slot_key = {});

// Renders crisp retail white StatBarFill quads aligned pixel-for-pixel over StatBarEmpty tracks,
// compensating for BSG rest scale.x == 0 on Anark PROGRESS_BAR fill nodes.
void draw_stat_bar_fills(ui::List& out_ui, const SceneFrame& f, std::span<const StatBarDrawSpec> bars, float rh_scale);

}  // namespace carview::ui4motion
