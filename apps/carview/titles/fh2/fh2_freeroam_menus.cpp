#include "titles/fh2/fh2_freeroam_menus.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>
#include "race/rivals.h"
#include "runtime/game_session.h"
#include "scene_screen.h"
#include "screens/shell_host.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_director.h"
#include "titles/fh2/fh2_garage_flow.h"
#include "titles/fh2/fh2_retail_ui_internal.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"
namespace carview {
namespace fh2ui {
namespace {
constexpr uint32_t kYellow = ui::rgba(246, 237, 38, 255);
constexpr uint32_t kOrange = ui::rgba(242, 82, 29, 255);
constexpr uint32_t kInk = ui::rgba(20, 22, 26, 255);
constexpr uint32_t kWhite = ui::rgba(255, 255, 255, 255);
constexpr uint32_t kCardWhite = ui::rgba(250, 251, 253, 255);
uint32_t g_live_perks_mask = 0u;
struct PauseSlotDef {
  std::string title;
  const char* bg_tex = nullptr;
  uint32_t bg_tint = kCardWhite;
  bool white_title = false;
  float max_title_w = 240.0f;
  int nav_cursor = 0;
  int info_kind = 0;
};
struct PauseDeferredHit {
  int node = -1;
  uint32_t group = 0;
  int index = -1;
  float dx = 0.0f;
  float stretch_x = 1.0f;
};
std::vector<PauseSlotDef> build_pause_slots(int tab, const Fh2RetailMenuContext& ctx) {
  const auto* loc = ctx.loc;
  switch (std::clamp(tab, 0, 3)) {
    case 0:
      return {
          {"WORLD MAP", "T:UI4/Anthem/Pause_Home_Map", kWhite, true, 328.0f, 0, 0},
          {loc_upper(loc, "AN_Roadtrip", "IDS_RoadTrips", "ROAD TRIPS"), "T:UI4/Anthem/OnlineRoadtrip_Image_372x183",
           kWhite, false, 328.0f, 3, 0},
          {loc_upper(loc, "PauseMenu", "IDS_OverallCompletion", "OVERALL COMPLETION"), nullptr, kYellow, false, 154.0f,
           1, 1},
          {loc_upper(loc, "Map", "IDS_BarnFinds", "BARN FINDS FOUND"), nullptr, kYellow, false, 154.0f, 4, 2},
          {loc_upper(loc, "AN_PauseMenu", "IDS_BuyCars", "BUY CARS"), "T:UI4/Anthem/Pause_BuyCars1_372x183", kWhite,
           true, 328.0f, 2, 0},
          {loc_upper(loc, "AN_PauseMenu", "IDS_PhotoMode", "PHOTO MODE"), nullptr, kCardWhite, false, 154.0f, 5, 0},
          {loc_upper(loc, "PauseMenu", "IDS_Tab_Options", "SETTINGS"), nullptr, kCardWhite, false, 154.0f, 6, 0},
      };
    case 1:
      return {
          {"FRIENDS", "T:UI4/Anthem/Pause_Social_Multiplayer", kWhite, true, 328.0f, 0, 0},
          {"RIVALS", "T:UI4/Anthem/Pause_Social_Rivals", kWhite, true, 328.0f, 1, 0},
          {"MESSAGE CENTER", nullptr, kCardWhite, false, 328.0f, 2, 3},
          {"JOIN A CLUB", nullptr, kCardWhite, false, 154.0f, 3, 0},
          {"SPEED TRAPS DISCOVERED", nullptr, kYellow, false, 154.0f, 4, 4},
      };
    case 2:
      return {
          {loc_upper(loc, "AN_PauseMenu", "IDS_BuyCars", "BUY CARS"), "T:UI4/Anthem/Pause_BuyCars1_372x372", kWhite,
           false, 328.0f, 0, 0},
          {loc_upper(loc, "AN_PauseMenu", "IDS_MyCars", "MY CARS"), "T:UI4/Anthem/Pause_Autoshow_MyCars", kCardWhite,
           false, 328.0f, 1, 0},
          {"PHOTO ALBUM", "T:UI4/Anthem/Pause_Progress_PhotoCollection", kWhite, true, 328.0f, 2, 0},
          {"PERKS UNLOCKED", nullptr, kYellow, false, 154.0f, 3, 5},
          {"SPEED ZONES DISCOVERED", nullptr, kYellow, false, 154.0f, 4, 6},
      };
    case 3:
    default:
      return {
          {"ROAD TRIP PROGRESS", "T:UI4/Anthem/Pause_Progress_RoadtripProgress", kWhite, false, 328.0f, 0, 0},
          {"SHOWCASE EVENTS", "T:UI4/Anthem/Pause_Progress_ShowcaseEvents", kWhite, true, 328.0f, 1, 0},
          {"PERKS", "T:UI4/Anthem/Pause_Progress_Perks", kCardWhite, false, 154.0f, 2, 7},
          {"ACHIEVEMENTS", "T:UI4/Anthem/Pause_Progress_Achievements", kCardWhite, false, 328.0f, 3, 0},
          {"STATS", "T:UI4/Anthem/Pause_Progress_Stats", kCardWhite, false, 328.0f, 4, 0},
      };
  }
}
void bind_pause_tabs(SceneScreen& sc, const SceneDraw& sd, const Fh2RetailMenuContext& ctx, int active_tab,
                     bool show_notif, std::vector<PauseDeferredHit>& hits) {
  const std::array<std::string, 4> labels = {
      loc_upper(ctx.loc, "PauseMenu", "IDS_Tab_Home", "HOME"),
      loc_upper(ctx.loc, "PauseMenu", "IDS_Tab_Social", "SOCIAL"),
      loc_upper(ctx.loc, "AN_PauseMenu", "IDS_Autoshow", "CARS"),
      loc_upper(ctx.loc, "AN_PauseMenu", "IDS_Progress", "PROGRESS"),
  };
  const int tc = sc.node("ANTH_TabControl_New");
  if (tc < 0) return;
  sc.show(tc, 1.0f);
  const int lb = child(sd, tc, "GROUP_LB");
  if (lb >= 0) {
    sc.show(lb, 1.0f);
    sc.hide(sd.find("Tab_More_Arrows", lb));
  }
  const int items = child(sd, tc, "GROUP_ITEMS");
  const int lb_bg = (lb >= 0) ? sd.find("Rectangle", lb) : -1;
  float cur_x = (lb_bg >= 0 && sd.rect(lb_bg)[2] > 220.0f) ? (sd.rect(lb_bg)[2] + 2.0f) : 248.0f;
  for (int i = 0; i < 6; ++i) {
    const int tab = child(sd, items, "Tab_" + std::to_string(i + 1));
    if (tab < 0) continue;
    if (i >= 4) {
      sc.hide(tab);
      continue;
    }
    sc.show(tab, 1.0f);
    const int notif = child(sd, tab, "Notification");
    if (i == 3 && show_notif && notif >= 0) {
      ui4kit::show_subtree_raised(sc, notif, 1.0f);
      sc.text(sd.find("Notification_Text", notif), "!");
    } else {
      sc.hide(notif);
    }
    const int txt = child(sd, tab, "Text_Tab");
    const int bg = child(sd, tab, "TabBg");
    const int div = child(sd, tab, "TabDivider");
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
      hits.push_back({bg, ui::kHitTab, i, tab_dx, bg_sx});
    } else {
      hits.push_back({tab, ui::kHitTab, i, tab_dx, 1.0f});
    }
    if (txt >= 0) {
      sc.at(txt).tint = sel ? kInk : ui::rgba(246, 248, 252, 248);
      sc.at(txt).dx = (cur_x + 0.5f * (tab_w - tw)) - (sd.at(txt)[0] + tab_dx);
    }
    if (div >= 0 && i < 3)
      sc.show(div, 0.55f);
    else
      sc.hide(div);
    cur_x += tab_w + 2.0f;
  }
  if (const int rb = child(sd, tc, "Component_RB"); rb >= 0) {
    ui4kit::show_subtree_raised(sc, rb, 1.0f);
    sc.hide(sd.find("Tab_More_Arrows", rb));
    const int rb_bg = sd.find("Rectangle", rb);
    const float rb_x0 = (rb_bg >= 0) ? sd.rect(rb_bg)[0] : sd.at(rb)[0];
    sc.at(rb).dx = (cur_x + 2.0f) - rb_x0;
  }
}
void bind_pause_tile_infographic(SceneScreen& sc, const SceneDraw& sd, int btn, int info_kind,
                                 const Fh2RetailMenuContext& ctx, const MultiGameShell* shell) {
  const int set1 = sd.find("Infographics_Set1", btn);
  const int set2 = sd.find("Infographics_Set2", btn);
  if (set1 >= 0) sc.hide(set1);
  if (set2 >= 0) sc.hide(set2);
  if (const int pm = sd.find("Pause_Messages", btn); pm >= 0) {
    if (info_kind == 3) {
      ui4kit::show_subtree_raised(sc, pm, 1.0f);
      for (int k = 1; k <= 4; ++k) sc.hide(sd.find("Pause_Message_Item" + std::to_string(k), pm));
      sc.text(sd.find("NO_MESSAGES_TEXT", pm),
              loc_table(ctx.loc, "AN_PauseMenu", "IDS_NoMessages", "You Have No Messages."));
    } else {
      sc.hide(pm);
    }
  }
  if (const int badge = sd.find("STATUS_LABEL_BIG_ORANGE", btn); badge >= 0) {
    if (info_kind == 7 && ctx.skill_points_avail > 0) {
      ui4kit::show_subtree_raised(sc, badge, 1.0f);
      sc.text(sd.find("TEXT_LABEL", badge), "NEW");
    } else {
      sc.hide(badge);
    }
  }
  auto show_ratio = [&](int parent_set, std::string_view child_name, const std::string& num, const std::string& denom) {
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
        sc.at(t1).tint = kInk;
        sc.text(t1, num);
      }
      if (t2 >= 0) {
        sc.show(t2, 1.0f);
        sc.at(t2).tint = ui::rgba(176, 128, 12, 255);
        sc.text(t2, denom);
      }
    }
  };
  if (info_kind == 1 && set1 >= 0) {
    sc.show(set1, 1.0f);
    const int rp = sd.find("RoadtripProgress", set1);
    ui4kit::hide_siblings_except(sc, set1, std::array<int, 1>{rp});
    if (rp >= 0) {
      ui4kit::show_subtree_raised(sc, rp, 1.0f);
      for (const char* hc : {"Half_Circle2", "Half_Circle3", "Half_Circle4"}) sc.hide(sd.find(hc, rp));
      const int pct = std::clamp(ctx.completion_pct, 0, 100);
      sc.text(sd.find("Text_Percent_Number", rp), std::to_string(pct) + "%");
      sc.hide(sd.find("Text_Percent", rp));
    }
  } else if (info_kind == 2) {
    show_ratio(set2, "BarnFinds", std::to_string(std::max(0, ctx.barns_found)),
               "/ " + std::to_string(std::max(1, ctx.barns_total)));
  } else if (info_kind == 4) {
    show_ratio(set2, "SpeedTraps", std::to_string(std::max(0, ctx.speed_traps_cleared)),
               "/ " + std::to_string(std::max(1, ctx.speed_traps_total)));
  } else if (info_kind == 5) {
    const uint32_t mask = shell ? shell->context().fh2_perks_mask : g_live_perks_mask;
    show_ratio(set1, "Perks", std::to_string(std::popcount(mask & ((1u << 25) - 1u))), "/ 25");
  } else if (info_kind == 6) {
    const auto zones = std::ranges::count(ctx.map_pois, 7u, &Fh2RetailMapPoi::kind);
    const auto cleared =
        std::ranges::count_if(ctx.map_pois, [](const auto& poi) { return poi.kind == 7u && poi.completed; });
    show_ratio(set2, "SpeedZones", std::to_string(cleared), "/ " + std::to_string(zones));
  }
}
void walk_pause_tile_nodes(SceneScreen& sc, const SceneDraw& sd, int n, const PauseSlotDef& sp, bool sel) {
  const std::string_view nm = sd.object_name(n);
  if (nm == "Guides" || nm == "MessageCount" || nm == "JoinFriend" || nm == "Lock_USE_Small" || nm == "PageIndicator" ||
      nm == "JoinableElements" || nm.rfind("Locked_Tile", 0) == 0) {
    sc.hide(n);
    return;
  }
  if (nm.rfind("Infographics_", 0) == 0 || nm == "Pause_Messages" || nm == "STATUS_LABEL_BIG_ORANGE") return;
  if (nm == "Orange_HL") {
    if (sel) {
      sc.show(n, 1.0f);
      sc.at(n).tint = kOrange;
    } else
      sc.hide(n);
  } else if (nm == "Shadow") {
    sc.show(n, sel ? 0.85f : 0.40f);
  } else if (nm == "White_BG") {
    sc.show(n, 1.0f);
    if (sp.bg_tex != nullptr) sc.at(n).texture = sp.bg_tex;
    sc.at(n).tint = sp.bg_tint;
  } else if (nm == "White_BG2" || nm == "PageIndicator" || nm == "Desc_Text" || nm == "Button_Text2") {
    sc.hide(n);
  } else if (nm == "Photomode") {
    sc.show(n, 1.0f);
    sc.at(n).texture = "T:UI4/Anthem/PauseMenu/Backgrounds/Photomode";
    sc.at(n).tint = kWhite;
  } else if (nm == "Button_Text") {
    ui4kit::bind_fitted_text(sc, n, sp.title, sp.max_title_w, sp.white_title ? kWhite : kInk, 0.55f);
  }
  for (int c : sd.children_of(n)) walk_pause_tile_nodes(sc, sd, c, sp, sel);
}
}  // namespace
bool draw_fh2_retail_pause_4tab(const Fh2RetailMenuContext& ctx, const MultiGameShell* shell, float fw, float fh,
                                ui::List& out_ui) {
  SceneScreen sc("Anth_925_PAUSE_MENU_FIRSTPASS");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;
  const int tab = std::clamp(ctx.pause_tab, 0, 3);
  const int sel = std::max(0, ctx.pause_tile);
  const bool show_notif =
      (ctx.skill_points_avail > 0 || ctx.pending_wheelspins > 0 ||
       (shell && (shell->context().fh2_skill_points > 0 || shell->context().fh2_pending_wheelspins > 0)));
  sc.show(sc.node("BG_Fade"), 0.52f);
  for (const char* h : {"Multiplayer_Timer", "PopupTimeGroup", "EndOfRaceCountdown", "ScreenTitle"})
    sc.hide(sc.node(h));
  std::vector<PauseDeferredHit> hits;
  bind_pause_tabs(sc, sd, ctx, tab, show_notif, hits);
  int active_grid = -1;
  if (const int gm = sc.node("Grid_Menu"); gm >= 0) {
    sc.show(gm, 1.0f);
    for (int k = 1; k <= 4; ++k) {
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
  const auto slots = build_pause_slots(tab, ctx);
  if (active_grid >= 0) {
    for (int i = 0; i < 8; ++i) {
      const int btn = sd.find("Button_" + std::to_string(i), active_grid);
      if (btn < 0) continue;
      if (size_t(i) >= slots.size()) {
        sc.hide(btn);
        continue;
      }
      sc.show(btn, 1.0f);
      const bool sel_btn = (slots[size_t(i)].nav_cursor == sel);
      walk_pause_tile_nodes(sc, sd, btn, slots[size_t(i)], sel_btn);
      if (sel_btn) {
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
      bind_pause_tile_infographic(sc, sd, btn, slots[size_t(i)].info_kind, ctx, shell);
      hits.push_back({btn, ui::kHitRow, slots[size_t(i)].nav_cursor, 0.0f, 1.0f});
    }
  }
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  const int drawn = sc.draw(out_ui, f);
  for (const auto& h : hits) {
    (void)ui4kit::emit_scene_hit(out_ui, sd, f, h.node, h.group, h.index, h.dx, 0.0f, h.stretch_x);
  }
  draw_fh2_help_bar(out_ui, fw, fh, {{"A", "Select"}, {"B", "Resume"}});
  return drawn > 0;
}
void draw_fh2_garage_top_bar(const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui) {
  SceneScreen sc("Anth_925_PAUSE_MENU_FIRSTPASS");
  if (const int pb = sc.ok() ? sc.node("PlayerBar") : -1; pb >= 0) {
    sc.bindings().fit_text = false;
    bind_anthem_player_bar(sc, pb, ctx);
    sc.draw(out_ui, SceneScreen::frame(fw, fh), pb);
  }
}
void draw_fh2_yellow_breadcrumb(ui::List& l, float fw, float fh, float /*x0_c*/, float /*y0_c*/, float /*min_w_c*/,
                                const std::string& dim_prefix, const std::string& bold_title) {
  SceneScreen sc("Anth_Garage");
  const int tt = sc.ok() ? sc.node("TitleTape") : -1;
  if (tt < 0) return;
  const SceneDraw& sd = sc.scene();
  sc.bindings().fit_text = false;
  ui4kit::show_subtree_raised(sc, tt, 1.0f);
  const int grp = child(sd, tt, "Group"), prev = child(sd, grp, "TitleTapeText_Previous"),
            main = child(sd, grp, "TitleTapeText");
  sc.text(main, bold_title);
  if (dim_prefix.empty()) {
    sc.hide(prev);
    if (prev >= 0 && main >= 0) sc.at(main).dx = sd.at(prev)[0] - sd.at(main)[0];
  } else {
    sc.show(prev, 1.0f);
    sc.text(prev, dim_prefix);
    sc.show(main, 1.0f);
    if (prev >= 0 && main >= 0)
      sc.at(main).dx = (sd.at(prev)[0] + sd.measure(prev, dim_prefix) + 8.0f) - sd.at(main)[0];
  }
  (void)sc.draw(l, SceneScreen::frame(fw, fh), tt);
}
void draw_fh2_saving_spinner_toast(double anim_time_s, float alpha, float fw, float fh, ui::List& out_ui) {
  (void)ui4kit::draw_retail_saving_spinner(out_ui, "SAVING", anim_time_s, alpha, fw, fh, false);
}
void set_fh2_live_perks_mask(uint32_t mask) {
  g_live_perks_mask = mask;
}
}  // namespace fh2ui
namespace {
using PausePage = Fh2FreeroamUiFlowState::PausePage;
void load_rival_events(GameSession& s, const shift::games::fh2::Fh2Catalog& catalog, Fh2FreeroamUiFlowState& flow) {
  flow.rival_events.clear();
  flow.rival_cursor = 0;
  std::set<int> routes;
  for (const auto& championship : catalog.championships) {
    for (const auto& stage : championship.stages) {
      if (stage.route_id <= 0 || !routes.insert(stage.route_id).second) continue;
      std::vector<uint8_t> bytes;
      race::AiLineFile line;
      if (!race::read_owt_route(s.vfs, stage.route_id, "anthem", "ribbon_00", bytes) ||
          !race::parse_owt(bytes, line, nullptr) || line.points.size() < 2)
        continue;
      const double length = race::racing_length(line) * (line.closed ? std::max(1, stage.laps) : 1);
      const auto targets =
          race::generate_rivals_targets(std::to_string(stage.route_id), length / 25.0, stage.base_credits);
      const auto& start = line.points.front();
      flow.rival_events.push_back({s.resolve_localized_text(stage.name, stage.name),
                                   race::format_rivals_time(targets[0].target_time_s), start.x, start.z});
    }
  }
}
void draw_pause_page(const Fh2FreeroamUiFlowState& flow, const shift::games::fh2::Fh2OpenWorldSession& session,
                     float fw, float fh, ui::List& out) {
  const bool stats = flow.pause_page == PausePage::kStats;
  const float left = 0.15f * fw, right = 0.85f * fw;
  out.clear();
  out.rect(0, 0, fw, fh, ui::rgba(10, 12, 17, 200));
  out.rect(left, 0.13f * fh, right, 0.86f * fh, ui::rgba(24, 27, 34, 248));
  out.text(left + 0.025f * fw, 0.17f * fh, stats ? "CAREER STATS" : "RIVALS  /  OFFLINE BRONZE TARGETS",
           {.size = 0.031f * fh, .color = ui::rgba(246, 237, 38)});
  const auto row = [&](size_t i, std::string_view label, std::string value, bool selected = false) {
    const float y = (0.245f + 0.056f * float(i)) * fh;
    if (selected) out.rect(left, y - 0.01f * fh, right, y + 0.04f * fh, ui::rgba(78, 52, 42));
    out.text(left + 0.025f * fw, y, label, {.size = 0.021f * fh});
    out.text(right - 0.025f * fw, y, value, {.size = 0.021f * fh, .align = ui::Align::kRight});
  };
  if (stats) {
    const auto hud = session.hud_summary();
    const auto count = [](auto value) { return std::to_string(value); };
    const auto ratio = [&](auto value, auto total) { return count(value) + " / " + count(total); };
    row(0, "Driver Level / XP", count(hud.driver_level) + " / " + count(hud.driver_xp) + " XP");
    row(1, "Credits", count(hud.credits) + " CR");
    row(2, "Championships Won", count(hud.championship_trophies));
    row(3, "Road Trip Progress",
        count(session.road_trip().state().road_trips_completed) + " TRIPS, " + ratio(hud.hubs_visited, hud.total_hubs) +
            " HUBS");
    row(4, "Roads Discovered", ratio(hud.roads_discovered, hud.roads_total));
    row(5, "Bonus Boards", ratio(hud.bonus_boards_smashed, hud.bonus_boards_total));
    row(6, "Barn Finds", ratio(hud.barns_found, hud.barns_total));
    row(7, "Speed Traps / Zones", ratio(hud.speed_traps_completed, hud.speed_zones_completed));
    row(8, "Perks Unlocked", ratio(session.progression().perks().unlocked_count(), 25));
    row(9, "Total Distance", count(std::llround(session.collectibles().total_distance_m() / 1000.0)) + " KM");
  } else {
    const size_t first = flow.rival_cursor / 10 * 10;
    if (flow.rival_events.empty()) row(0, "No Rivals routes available", {});
    for (size_t i = first; i < std::min(first + 10, flow.rival_events.size()); ++i)
      row(i - first, flow.rival_events[i].name, flow.rival_events[i].target, i == flow.rival_cursor);
  }
  if (stats || flow.rival_events.empty())
    fh2ui::draw_fh2_help_bar(out, fw, fh, {{"B", "Back"}});
  else
    fh2ui::draw_fh2_help_bar(out, fw, fh, {{"A", "Set GPS"}, {"B", "Back"}});
}
}  // namespace
bool Fh2SessionDirector::on_toggle_pause_from_hud(GameSession& s) {
  if (race_ui_flow_.phase != Fh2RaceFlowPhase::kNone && race_ui_flow_.phase != Fh2RaceFlowPhase::kRacing) {
    return true;
  }
  if (boot_flow_.enabled() &&
      (boot_flow_.is_blocking_driving() ||
       (boot_flow_.controller().stage() == shift::games::fh2::Fh2FlowStage::kHuracanArrivalDrive &&
        boot_flow_.controller().snapshot().stage_elapsed_s < 2.6))) {
    return true;
  }
  s.sys.game_shell.set_fh2_pause_tab(0);
  s.sys.game_shell.set_main_cursor(0);
  freeroam_ui_.pause_page = PausePage::kNone;
  s.sys.ui4_host.set_screen(MultiGameUiScreen::kPause);
  return true;
}
void Fh2SessionDirector::on_toggle_map_opened(GameSession& s) {
  sync_shell_and_map_state(s);
  sync_map_selection_to_hub(s, active_hub_name(s));
  float pu = 0.4210f, pv = 0.3812f;
  if (!s.sys.vehicles.empty()) {
    const drive::Vec3 p0 = s.sys.vehicles[0]->position();
    (void)fh2_map_world_to_uv(p0.x, p0.z, pu, pv);
  }
  freeroam_ui_.map_cursor.reset(pu, pv);
  freeroam_ui_.ft_confirm_open = false;
  s.sys.ui4_host.fh2_map_state().pan_u = 0.0f;
  s.sys.ui4_host.fh2_map_state().pan_v = 0.0f;
  update_world_map_cursor(s, 0.0f);
}
void Fh2SessionDirector::on_overlay_nav(GameSession& s, int screen_id, int nav_input, bool& out_handled) {
  out_handled = false;
  const auto scr = static_cast<MultiGameUiScreen>(screen_id);
  const auto nav = static_cast<ShellNavInput>(nav_input);
  auto& flow = freeroam_ui_;
  if (scr == MultiGameUiScreen::kPause && flow.pause_page != PausePage::kNone) {
    out_handled = true;
    if (nav == ShellNavInput::kBack) flow.pause_page = PausePage::kNone;
    if (flow.pause_page != PausePage::kRivals || flow.rival_events.empty()) return;
    if (nav == ShellNavInput::kUp && flow.rival_cursor > 0) --flow.rival_cursor;
    if (nav == ShellNavInput::kDown && flow.rival_cursor + 1 < flow.rival_events.size()) ++flow.rival_cursor;
    if (nav == ShellNavInput::kConfirm && fh2_session_ && !s.sys.vehicles.empty()) {
      const auto& event = flow.rival_events[flow.rival_cursor];
      const auto pos = s.sys.vehicles.front()->position();
      const auto prompt = fh2_session_->navigation().set_gps_destination(
          event.x, event.z, traffic::GpsDestKind::kFestivalRace, event.name, pos.x, pos.z);
      flow.pause_page = PausePage::kNone;
      s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
      board_toast_title_ = prompt.kind == traffic::GpsPromptEvent::Kind::kDestinationCannotBeSet
                               ? "RIVALS GPS UNAVAILABLE"
                               : "RIVALS GPS SET";
      board_toast_detail_ = event.name;
      board_toast_timer_ = 4.0f;
    }
    return;
  }
  if (scr == MultiGameUiScreen::kMapOrSeason && (nav == ShellNavInput::kFilter || nav == ShellNavInput::kSecondary)) {
    out_handled = true;
    auto& fu = freeroam_ui_;
    if (fu.ft_confirm_open) return;
    auto& ms = s.sys.ui4_host.fh2_map_state();
    if (nav == ShellNavInput::kFilter) {
      ms.filter_mode = next_fh2_map_filter(ms.filter_mode);
      update_world_map_cursor(s, 0.0f);
      return;
    }
    if (!fh2_session_ || s.sys.vehicles.empty() || !fh2_session_->can_fast_travel(fu.map_snapped_is_hub)) return;
    const int64_t cost = fh2_session_->fast_travel_cost_cr();
    if (cost > fh2_session_->progression().credits() ||
        !shift::games::fh2::Fh2GpsNavigator::valid_position(fu.map_snapped_wx, fu.map_snapped_wz))
      return;
    fu.ft_confirm_open = true;
    fu.ft_confirm_hub_idx = fu.map_snapped_hub_idx;
    fu.ft_confirm_wx = fu.map_snapped_wx;
    fu.ft_confirm_wz = fu.map_snapped_wz;
    fu.ft_confirm_label = fu.map_snapped_title.empty() ? "SOUTHERN EUROPE" : fu.map_snapped_title;
    fu.ft_confirm_cost_cr = cost;
  } else if (scr == MultiGameUiScreen::kPause && nav != ShellNavInput::kBack) {
    auto& shell = s.sys.game_shell;
    const int tab = shell.fh2_pause_tab();
    const size_t cursor = shell.main_cursor();
    if (nav == ShellNavInput::kConfirm && fh2_session_ && ((tab == 1 && cursor == 1) || (tab == 3 && cursor == 4))) {
      flow.pause_page = tab == 1 ? PausePage::kRivals : PausePage::kStats;
      if (flow.pause_page == PausePage::kRivals) load_rival_events(s, fh2_session_->catalog(), flow);
      out_handled = true;
      return;
    }
    if (nav == ShellNavInput::kConfirm && ((tab == 3 && cursor <= 1u) || (tab == 0 && cursor == 3u))) {
      populate_shell_career_events(s);
      const auto& rows = shell.fh2_career_events();
      const auto row =
          std::ranges::find(rows, tab == 3 && cursor == 1u ? "showcase" : "roadtrip", &Fh2CareerEventRow::mode);
      out_handled = true;
      if (row == rows.end()) return;
      shell.open(ShellScreen::kEventPicker);
      shell.set_event_cursor(size_t(row - rows.begin()));
      s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
      return;
    }
    fh2ui::handle_fh2_pause_4tab_nav(s, nav_input);
    if (h2h_.active() && shell.active_screen() == ShellScreen::kGarage) s.reset_rewind_all();
    out_handled = true;
  } else if (scr == MultiGameUiScreen::kPostRace && nav == ShellNavInput::kConfirm) {
    if (fh2_session_ && champ_next_stage_ready_ && launch_next_championship_stage(s)) {
      s.reset_rewind_all();
    } else if (race_ui_flow_.phase == Fh2RaceFlowPhase::kRacing) {
      race_ui_flow_.phase = Fh2RaceFlowPhase::kNone;
    }
  }
}
bool Fh2SessionDirector::handle_freeroam_ui_sdl_event(GameSession& s, const SDL_Event& ev) {
  auto& fu = freeroam_ui_;
  if (fu.ft_transition.active || fu.ft_rollout_timer_s > 0.0) return true;
  const bool kd = (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat);
  const bool pd = (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
  auto& shell = s.sys.game_shell;
  if (shell.active_screen() != ShellScreen::kPerks) fu.perk_confirm_open = false;
  if (s.sys.ui4_host.active_screen() != MultiGameUiScreen::kMapOrSeason) fu.ft_confirm_open = false;
  if (!kd && !pd) return ev.type == SDL_EVENT_KEY_DOWN && (fu.ft_confirm_open || fu.perk_confirm_open);
  const auto k = kd ? ev.key.key : SDLK_UNKNOWN;
  const int b = pd ? ev.gbutton.button : -1;
  const bool is_a = (pd && b == SDL_GAMEPAD_BUTTON_SOUTH) || (kd && (k == SDLK_RETURN || k == SDLK_KP_ENTER));
  const bool is_b = (pd && b == SDL_GAMEPAD_BUTTON_EAST) || (kd && (k == SDLK_ESCAPE || k == SDLK_BACKSPACE));
  const bool is_l = (pd && b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) || (kd && (k == SDLK_LEFT || k == SDLK_A));
  const bool is_r = (pd && b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || (kd && (k == SDLK_RIGHT || k == SDLK_D));
  const bool is_u = (pd && b == SDL_GAMEPAD_BUTTON_DPAD_UP) || (kd && (k == SDLK_UP || k == SDLK_W));
  const bool is_d = (pd && b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) || (kd && (k == SDLK_DOWN || k == SDLK_S));
  if (fu.pause_page != PausePage::kNone && s.sys.ui4_host.active_screen() == MultiGameUiScreen::kPause) {
    if (is_b)
      s.dispatch_overlay_nav(ShellNavInput::kBack);
    else if (is_a)
      s.dispatch_overlay_nav(ShellNavInput::kConfirm);
    else if (is_u)
      s.dispatch_overlay_nav(ShellNavInput::kUp);
    else if (is_d)
      s.dispatch_overlay_nav(ShellNavInput::kDown);
    return true;
  }
  if (fu.ft_confirm_open) {
    if (is_b) {
      fu.ft_confirm_open = false;
    } else if (is_a) {
      fu.ft_confirm_open = false;
      s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
      fu.ft_transition.begin(Ui4WorkTransition::kDefaultMinDisplaySec);
      fu.ft_loading_timer_s = fu.ft_transition.min_display_s;
    }
    return true;
  }
  const auto scr = shell.active_screen();
  if (!shell.is_open() || (scr != ShellScreen::kGarage && scr != ShellScreen::kPerks)) return false;
  if (fu.perk_confirm_open) {
    if (is_u || is_d) fu.perk_confirm_cursor = 1 - fu.perk_confirm_cursor;
    if (is_b || is_a) fu.perk_confirm_open = false;
    if (!is_a || fu.perk_confirm_cursor != 0 || !fh2_session_) return true;
    const auto& prog = fh2_session_->progression();
    if (!prog.perks().can_unlock(fu.perk_confirm_id, prog.skill_points())) return true;
    ShellStepResult result{};
    result.unlock_fh2_perk_id = fu.perk_confirm_id;
    result.save_requested = true;
    s.handle_shell_result(result);
    fu.perk_flash_timer_s = 0.45;
    fu.saving_toast_timer_s = 1.85;
    return true;
  }
  if (is_b) {
    shell.close();
    s.sys.ui4_host.set_screen(MultiGameUiScreen::kPause);
    return true;
  }
  if (scr != ShellScreen::kPerks) return false;
  const int slot = int(std::min<size_t>(24u, shell.perk_cursor()));
  if (is_u || is_d || is_l || is_r) {
    const int row = std::clamp(slot / 5 + (is_d ? 1 : (is_u ? -1 : 0)), 0, 4);
    const int col = std::clamp(slot % 5 + (is_r ? 1 : (is_l ? -1 : 0)), 0, 4);
    shell.set_perk_cursor(size_t(row * 5 + col));
    return true;
  }
  if (is_a && fh2_session_) {
    const auto& prog = fh2_session_->progression();
    const auto& perks = shell.fh2_perks();
    const auto perk =
        std::ranges::find_if(perks, [slot](const auto& p) { return p.row == slot / 5 && p.col == slot % 5; });
    if (perk != perks.end() && prog.perks().can_unlock(perk->id, prog.skill_points())) {
      fu.perk_confirm_open = true;
      fu.perk_confirm_cursor = 0;
      fu.perk_confirm_id = perk->id;
      fu.perk_confirm_cost = perk->cost_sp;
    }
    return true;
  }
  return false;
}
bool Fh2SessionDirector::step_and_render_freeroam_ui(GameSession& s, float dt_sec, uint32_t fb_w, uint32_t fb_h,
                                                     ui::List& out_ui) {
  auto& fu = freeroam_ui_;
  const double dt = std::max(0.0, double(dt_sec));
  const float fw = float(std::max<uint32_t>(1u, fb_w));
  const float fh = float(std::max<uint32_t>(1u, fb_h));
  if (fu.pause_page != PausePage::kNone && fh2_session_ &&
      s.sys.ui4_host.active_screen() == MultiGameUiScreen::kPause) {
    draw_pause_page(fu, *fh2_session_, fw, fh, out_ui);
    return true;
  }
  if (fu.ft_transition.active) {
    if (!fu.ft_transition.work_executed) {
      if (!fast_travel_to_world_pos(s, fu.ft_confirm_wx, fu.ft_confirm_wz, fu.ft_confirm_label,
                                    fu.ft_confirm_hub_idx >= 0)) {
        fu.ft_transition = {};
        fu.ft_loading_timer_s = 0.0;
        s.sys.ui4_host.set_screen(MultiGameUiScreen::kMapOrSeason);
        return false;
      }
      fu.ft_transition.mark_work_done();
    }
    out_ui.clear();
    Fh2RetailMenuContext lctx = build_retail_menu_ctx(s, s.vfx_time);
    lctx.loading_event = "FAST TRAVEL";
    lctx.loading_group = "freeroam";
    (void)fh2ui::draw_fh2_loading_scene(lctx, &s.sys.ui4_host, fw, fh, out_ui);
    if (fu.ft_transition.step(dt)) {
      fu.ft_loading_timer_s = 0.0;
      fu.ft_rollout_timer_s = 2.4;
    } else {
      fu.ft_loading_timer_s = std::max(0.01, fu.ft_transition.min_display_s - fu.ft_transition.elapsed_s);
    }
    return true;
  }
  fu.ft_loading_timer_s = 0.0;
  if (fu.ft_rollout_timer_s > 0.0) {
    fu.ft_rollout_timer_s = std::max(0.0, fu.ft_rollout_timer_s - dt);
    out_ui.clear();
    return true;
  }
  return false;
}
}  // namespace carview
