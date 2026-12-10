#pragma once

#include <cstdint>
#include <string_view>

#include "scene_screen.h"

namespace carview {

struct RadioHudWidgetSpec {
  std::string_view title;
  std::string_view artist;
  std::string_view logo;
  bool off = false;
  float alpha = 1.0f;
  uint32_t artist_tint = ui4::kPink;
  bool reuse_first_logo = false;
};

bool render_radio_hud(ui::List& out, const RadioHudWidgetSpec& spec, float width, float height);
void bind_objective_line(SceneScreen& scene, int line, std::string_view text, bool show_icon);
bool draw_safe_objective(SceneScreen& scene, ui::List& out, SceneFrame frame, int root, float width, float height);

}  // namespace carview
