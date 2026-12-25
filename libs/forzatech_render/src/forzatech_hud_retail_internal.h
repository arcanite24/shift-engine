// Shared internal UI4 helpers and state for RetailHudAssetHost translation units.
#pragma once

#include <mutex>
#include <string_view>
#include <vector>

#include "forzatech_hud_popularity.h"
#include "forzatech_hud_retail.h"
#include "scene_screen.h"
#include "scene_timeline.h"
#include "shift/catalog/string_table_resolver.h"

namespace shift::forzatech_render {

struct GaugeNodeCache {
  struct SlotRot {
    int slot = -1;
    int rot = -1;
  };
  struct NumSlot {
    int slot = -1;
    int rot = -1;
    int txt = -1;
  };
  struct AssistNodes {
    int root = -1;
    int on = -1;
    int off = -1;
    int glow = -1;
  };
  bool built = false;
  bool split_gear = false;
  int gauge = -1;
  int rpm_root = -1;
  int elements = -1;
  int lh_group = -1;
  int mh_group = -1;
  int sh_group = -1;
  int numbers = -1;
  int rpm_mph = -1;
  int red_node = -1;
  int needle = -1;
  int needle_bar = -1;
  int swooshes = -1;
  int up_trail = -1;
  int down_trail = -1;
  int speed_unit = -1;
  int speed_text = -1;
  int gear_text = -1;
  int assists = -1;
  int fuel = -1;
  int fuel_bar = -1;
  int fuel_icon = -1;
  std::array<int, 3> digits{-1, -1, -1};
  std::array<AssistNodes, 4> assist_items{};
  std::vector<SlotRot> lh_slots;
  std::vector<SlotRot> mh_slots;
  std::vector<SlotRot> sh_slots;
  std::vector<NumSlot> num_slots;
};

struct RetailHudAssetHost::State {
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  shift::vfs::StreamingZipArchive ui_zip;
  shift::vfs::StreamingZipArchive tex_zip;
  shift::vfs::StreamingZipArchive horizon_zip;
  std::mutex mtx;
  std::unordered_map<std::string, std::unique_ptr<fh1::UiScene>> scene_cache;
  std::unordered_set<std::string> failed_textures;
  std::unique_ptr<carview::SceneScreen> hud_screen;
  GaugeNodeCache gauge_cache;
  carview::SceneTimeline notify_tl;
  SkillPopularityRuntimeState skill_pop;
  uint32_t notify_last_seq = 0;
  shift::catalog::StringTableResolver strings;
  bool has_minimap_icon_uv = false;
  std::array<float, 4> minimap_icon_uv{};
  bool has_minimap_large_icon_uv = false;
  std::array<float, 4> minimap_large_icon_uv{};
  bool had_active_radio = false;
};

namespace hud_retail_detail {

inline constexpr const char* kHudScene = "947_HUD";
inline constexpr uint32_t kWhite = carview::ui::rgba(255, 255, 255);
inline constexpr uint32_t kPlayerRow = carview::ui::rgba(0xFF, 0x03, 0x61);
inline constexpr uint32_t kSkillYellow = carview::ui::rgba(218, 255, 0);
inline constexpr uint32_t kDiscInk = carview::ui::rgba(20, 20, 22);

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

inline int direct_child(const carview::SceneDraw& sd, int parent, std::string_view name) {
  if (parent < 0) return -1;
  for (int c : sd.children_of(parent)) {
    if (sd.object_name(c) == name) return c;
  }
  return -1;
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

inline float left_at(const carview::SceneDraw& sd, int node, std::string_view t, float left) {
  if (node < 0) return 0.0f;
  const float w = sd.measure(node, t);
  const float x = sd.at(node)[0];
  switch (sd.style(node, {}, 0).align) {
    case carview::ui::Align::kCenter:
      return left + 0.5f * w - x;
    case carview::ui::Align::kRight:
      return left + w - x;
    default:
      return left - x;
  }
}

inline void show_all(carview::SceneScreen& sc, int n, float alpha = 1.0f) {
  if (n < 0) return;
  sc.show(n, alpha);
  for (int c : sc.scene().children_of(n)) show_all(sc, c, alpha);
}

bool draw_activation_prompt(const RetailHudAssetHost& retail, carview::SceneScreen& sc, carview::ui::List& l,
                            const ShiftDrivingHudState& hud, uint32_t frame_flags, float fw, float fh, float sc_val);

}  // namespace hud_retail_detail
}  // namespace shift::forzatech_render
