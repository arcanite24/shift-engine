// Shared internal UI4 helpers for RetailHudAssetHost translation units.
#pragma once

#include <string_view>

#include "scene_screen.h"
#include "ui.h"

namespace shift::forzatech_render::hud_retail_detail {

inline constexpr const char* kHudScene = "947_HUD";
inline constexpr uint32_t kWhite = carview::ui::rgba(255, 255, 255);
inline constexpr uint32_t kPlayerRow = carview::ui::rgba(0xFF, 0x03, 0x61);
inline constexpr uint32_t kSkillYellow = carview::ui::rgba(218, 255, 0);

enum class HudAnchor { kTopLeft, kTop, kTopRight, kBottomLeft, kBottom, kBottomRight, kCentre };

inline carview::SceneFrame make_hud_frame(HudAnchor anchor, float fw, float fh, float sc) {
  const float cw = 1280.0f * sc;
  const float ch = 720.0f * sc;
  float ox = 0.5f * (fw - cw);
  float oy = 0.5f * (fh - ch);
  if (anchor == HudAnchor::kTopLeft || anchor == HudAnchor::kBottomLeft) ox = 0.0f;
  if (anchor == HudAnchor::kTopRight || anchor == HudAnchor::kBottomRight) ox = fw - cw;
  if (anchor == HudAnchor::kTopLeft || anchor == HudAnchor::kTop || anchor == HudAnchor::kTopRight) oy = 0.0f;
  if (anchor == HudAnchor::kBottomLeft || anchor == HudAnchor::kBottom || anchor == HudAnchor::kBottomRight)
    oy = fh - ch;
  return {ox, oy, sc, fw, fh};
}

inline int find_child(const carview::SceneDraw& sd, int parent, std::string_view name) {
  if (parent < 0) return -1;
  for (int c : sd.children_of(parent)) {
    if (sd.object_name(c) == name) return c;
  }
  return sd.find(name, parent);
}

inline int find_child_path(const carview::SceneDraw& sd, int parent, std::string_view path) {
  int cur = parent;
  while (cur >= 0 && !path.empty()) {
    const size_t slash = path.find('/');
    const std::string_view seg = (slash == std::string_view::npos) ? path : path.substr(0, slash);
    cur = find_child(sd, cur, seg);
    path = (slash == std::string_view::npos) ? std::string_view{} : path.substr(slash + 1);
  }
  return cur;
}

inline void show_all(carview::SceneScreen& sc, int n, float alpha = 1.0f) {
  if (n < 0) return;
  sc.show(n, alpha);
  for (int c : sc.scene().children_of(n)) show_all(sc, c, alpha);
}

}  // namespace shift::forzatech_render::hud_retail_detail
