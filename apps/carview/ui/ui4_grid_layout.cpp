#include <algorithm>
#include "ui/ui4_scene_toolkit.h"
namespace carview::ui4kit {
void bind_tab_strip(SceneScreen& sc, const SceneDraw& sd, int tc, std::span<const std::string> labels, int active_tab,
                    bool show_notif, int enabled, std::vector<DeferredHit>& hits) {
  constexpr auto kYellow = ui::rgba(246, 237, 38, 255);
  constexpr auto kInk = ui::rgba(20, 22, 26, 255);
  if (tc < 0) return;
  sc.show(tc, 1.0f);
  const int lb = find_child(sd, tc, "GROUP_LB");
  if (lb >= 0) {
    sc.show(lb, 1.0f);
    sc.hide(sd.find("Tab_More_Arrows", lb));
  }
  const int items = find_child(sd, tc, "GROUP_ITEMS");
  const int lb_bg = (lb >= 0) ? sd.find("Rectangle", lb) : -1;
  float cur_x = (lb_bg >= 0 && sd.rect(lb_bg)[2] > 220.0f) ? (sd.rect(lb_bg)[2] + 2.0f) : 248.0f;
  for (int i = 0; i < 6; ++i) {
    const int tab = find_child(sd, items, "Tab_" + std::to_string(i + 1));
    if (tab < 0) continue;
    if (i >= int(labels.size())) {
      sc.hide(tab);
      continue;
    }
    sc.show(tab, i < enabled ? 1.0f : 0.4f);
    const int notif = find_child(sd, tab, "Notification");
    if (i + 1 == int(labels.size()) && show_notif && notif >= 0) {
      ui4kit::show_subtree_raised(sc, notif, 1.0f);
      sc.text(sd.find("Notification_Text", notif), "!");
    } else {
      sc.hide(notif);
    }
    const int txt = find_child(sd, tab, "Text_Tab");
    const int bg = find_child(sd, tab, "TabBg");
    const int div = find_child(sd, tab, "TabDivider");
    const bool sel = (i == active_tab);
    sc.text(txt, labels[size_t(i)]);
    const float tw = (txt >= 0) ? sd.measure(txt, labels[size_t(i)]) : 64.0f;
    const float tab_w = std::max(82.0f, tw + 28.0f);
    const auto bg_r = (bg >= 0) ? sd.rect(bg) : std::array<float, 4>{250.0f, 0.0f, 330.0f, 40.0f};
    const float tab_dx = (cur_x + 0.5f * tab_w) - 0.5f * (bg_r[0] + bg_r[2]);
    const float bg_sx = tab_w / std::max(24.0f, bg_r[2] - bg_r[0]);
    sc.at(tab).dx = tab_dx;
    if (bg >= 0) {
      sc.at(bg).tint = sel ? kYellow : ui::rgba(14, 18, 24, 218);
      sc.at(bg).alpha = sel ? 1.0f : 0.86f;
      sc.at(bg).stretch_x = bg_sx;
      if (i < enabled) hits.push_back({bg, ui::kHitTab, i, tab_dx, bg_sx});
    } else {
      if (i < enabled) hits.push_back({tab, ui::kHitTab, i, tab_dx, 1.0f});
    }
    if (txt >= 0) {
      sc.at(txt).tint = sel ? kInk : ui::rgba(246, 248, 252, 248);
      sc.at(txt).dx = (cur_x + 0.5f * (tab_w - tw)) - (sd.at(txt)[0] + tab_dx);
    }
    if (div >= 0 && i + 1 < int(labels.size()))
      sc.show(div, 0.55f);
    else
      sc.hide(div);
    cur_x += tab_w + 2.0f;
  }
  if (const int rb = find_child(sd, tc, "Component_RB"); rb >= 0) {
    ui4kit::show_subtree_raised(sc, rb, 1.0f);
    sc.hide(sd.find("Tab_More_Arrows", rb));
    const int rb_bg = sd.find("Rectangle", rb);
    const float rb_x0 = (rb_bg >= 0) ? sd.rect(rb_bg)[0] : sd.at(rb)[0];
    sc.at(rb).dx = (cur_x + 2.0f) - rb_x0;
  }
}
int select_grid(SceneScreen& sc, const SceneDraw& sd, int tab, int count) {
  int active_grid = -1;
  if (const int gm = sc.node("Grid_Menu"); gm >= 0) {
    sc.show(gm, 1.0f);
    for (int k = 1; k <= count; ++k) {
      const int g = sd.find("Grid_Menu_0" + std::to_string(k), gm);
      if (g < 0) continue;
      if (k == tab + 1) {
        sc.show(g, 1.0f);
        active_grid = g;
      } else {
        sc.hide(g);
      }
    }
  }
  return active_grid;
}
void fit_tile_highlight(SceneScreen& sc, const SceneDraw& sd, int btn) {
  const int hl = sd.find("Orange_HL", btn);
  const int bg = sd.find("White_BG", btn);
  if (hl >= 0 && bg >= 0) {
    const auto br = sd.rect(bg), hr = sd.rect(hl);
    if (br[2] > br[0] + 8.0f && hr[2] > hr[0] + 1.0f) {
      const float hl_h = std::clamp(hr[3] - hr[1], 4.0f, 10.0f);
      sc.at(hl).stretch_x = (br[2] - br[0]) / (hr[2] - hr[0]);
      sc.at(hl).dx = 0.5f * (br[0] + br[2]) - 0.5f * (hr[0] + hr[2]);
      sc.at(hl).dy = (br[3] - hl_h) - hr[1];
    }
  }
}
void bind_tile_ratio(SceneScreen& sc, const SceneDraw& sd, int parent_set, std::string_view child_name,
                     const std::string& num, const std::string& denom) {
  if (parent_set < 0) return;
  sc.show(parent_set, 1.0f);
  const int sub = sd.find(child_name, parent_set);
  ui4kit::hide_siblings_except(sc, parent_set, std::array<int, 1>{sub});
  if (sub >= 0) {
    ui4kit::show_subtree_raised(sc, sub, 1.0f);
    const int n1 = sd.find("Text_Number", sub);
    const int n2 = sd.find("Text_Max_Number", sub);
    const int t1 = (n1 >= 0) ? n1 : sd.find("Text_Number", parent_set);
    const int t2 = (n2 >= 0) ? n2 : sd.find("Text_Max_Number", parent_set);
    if (t1 >= 0) {
      sc.show(t1, 1.0f);
      sc.at(t1).tint = ui::rgba(20, 22, 26, 255);
      sc.text(t1, num);
    }
    if (t2 >= 0) {
      sc.show(t2, 1.0f);
      sc.at(t2).tint = ui::rgba(176, 128, 12, 255);
      sc.text(t2, denom);
    }
  }
}
}  // namespace carview::ui4kit
