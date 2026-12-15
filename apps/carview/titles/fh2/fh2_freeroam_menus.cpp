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
#include "screens/map/ui4_map_tiles.h"
#include "screens/shell_host.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_director.h"
#include "titles/fh2/fh2_garage_flow.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "ui/ui4_director_host.h"
#include "ui/ui4_retail_internal.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"
namespace carview {
namespace fh2ui {
using namespace ui4retail;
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
std::vector<PauseSlotDef> build_pause_slots(int tab, const RetailMenuContext& ctx) {
  const auto* loc = ctx.loc;
  switch (std::clamp(tab, 0, 3)) {
    case 0: {
      std::vector<PauseSlotDef> home = {
          {"WORLD MAP", "T:UI4/Anthem/Pause_Home_Map", kWhite, true, 328.0f, 0, 0},
          {loc_upper(loc, "AN_PauseMenu", "IDS_MultiplayerOption", "ONLINE ROAD TRIP"),
           "T:UI4/Anthem/Pause_Home_Online", kWhite, false, 328.0f, 3, 0},
          {loc_upper(loc, "PauseMenu", "IDS_OverallCompletion", "OVERALL COMPLETION"), nullptr, kYellow, false, 154.0f,
           1, 1},
          {loc_upper(loc, "Map", "IDS_BarnFinds", "BARN FINDS FOUND"), nullptr, kYellow, false, 154.0f, 4, 2},
          {loc_upper(loc, "AN_PauseMenu", "IDS_BuyCars", "BUY CARS"), "T:UI4/Anthem/Pause_BuyCars1_372x183", kWhite,
           true, 328.0f, 2, 0},
          {loc_upper(loc, "AN_PauseMenu", "IDS_PhotoMode", "PHOTO MODE"),
           "T:UI4/Anthem/PauseMenu/Backgrounds/Photomode", kWhite, false, 154.0f, 5, 0},
          {loc_upper(loc, "AN_PauseMenu", "IDS_MyProfile", "SETTINGS"), nullptr, kCardWhite, false, 154.0f, 6, 0},
      };
      if (ctx.pause_racing) {
        home[2] = {loc_upper(loc, "AN_PauseMenu", "IDS_Restart", "RESTART"),
                   "T:UI4/Anthem/MenuIcon_Restart",
                   kCardWhite,
                   false,
                   154.0f,
                   1};
        home[3] = {loc_upper(loc, "AN_PauseMenu", "IDS_QuitEvent", "QUIT RACE"),
                   "T:UI4/Anthem/MenuIcon_QuitRace",
                   kCardWhite,
                   false,
                   154.0f,
                   4};
        home[4].info_kind = -1;
      }
      return home;
    }
    case 1:
      return {
          {"FRIENDS", "T:UI4/Anthem/Pause_Social_Multiplayer", kWhite, true, 328.0f, 0, 0},
          {"RIVALS", "T:UI4/Anthem/Pause_Social_Rivals", kWhite, true, 328.0f, 1, 0},
          {"MESSAGE CENTER", nullptr, kCardWhite, false, 328.0f, 2, 3},
          {"JOIN A CLUB", nullptr, kCardWhite, false, 154.0f, 3, 0},
          {"SPEED TRAPS DISCOVERED", nullptr, kYellow, false, 152.0f, 4, 4},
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
void bind_pause_tabs(SceneScreen& sc, const SceneDraw& sd, const RetailMenuContext& ctx, int active_tab,
                     bool show_notif, std::vector<ui4kit::DeferredHit>& hits) {
  const std::array<std::string, 4> labels = {
      loc_upper(ctx.loc, "PauseMenu", "IDS_Tab_Home", "HOME"),
      loc_upper(ctx.loc, "PauseMenu", "IDS_Tab_Social", "SOCIAL"),
      loc_upper(ctx.loc, "AN_PauseMenu", "IDS_Autoshow", "CARS"),
      loc_upper(ctx.loc, "AN_PauseMenu", "IDS_Progress", "PROGRESS"),
  };
  ui4kit::bind_tab_strip(sc, sd, sc.node("ANTH_TabControl_New"), labels, active_tab, show_notif,
                         ctx.pause_racing ? 2 : 4, hits);
}
void bind_pause_tile_infographic(SceneScreen& sc, const SceneDraw& sd, int btn, int info_kind,
                                 const RetailMenuContext& ctx, const MultiGameShell* shell) {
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
    ui4kit::bind_tile_ratio(sc, sd, set2, "BarnFinds", std::to_string(std::max(0, ctx.barns_found)),
                            "/ " + std::to_string(std::max(1, ctx.barns_total)));
  } else if (info_kind == 4) {
    ui4kit::bind_tile_ratio(sc, sd, set2, "SpeedTraps", std::to_string(std::max(0, ctx.speed_traps_cleared)),
                            "/ " + std::to_string(std::max(1, ctx.speed_traps_total)));
  } else if (info_kind == 5) {
    const uint32_t mask = shell ? shell->context().fh2_perks_mask : g_live_perks_mask;
    ui4kit::bind_tile_ratio(sc, sd, set1, "Perks", std::to_string(std::popcount(mask & ((1u << 25) - 1u))), "/ 25");
  } else if (info_kind == 6) {
    const auto zones = std::ranges::count(ctx.map_pois, 7u, &RetailMapPoi::kind);
    const auto cleared =
        std::ranges::count_if(ctx.map_pois, [](const auto& poi) { return poi.kind == 7u && poi.completed; });
    ui4kit::bind_tile_ratio(sc, sd, set2, "SpeedZones", std::to_string(cleared), "/ " + std::to_string(zones));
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
    ui4kit::bind_fitted_text(sc, n, sp.title, sp.max_title_w, sp.white_title ? kWhite : kInk, 0.46f);
  }
  for (int c : sd.children_of(n)) walk_pause_tile_nodes(sc, sd, c, sp, sel);
}
}  // namespace
bool draw_fh2_retail_pause_4tab(const RetailMenuContext& ctx, const MultiGameShell* shell, float fw, float fh,
                                ui::List& out_ui, bool interactive) {
  SceneScreen sc("Anth_925_PAUSE_MENU_FIRSTPASS");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;
  const int tab = std::clamp(ctx.pause_tab, 0, 3);
  const int sel = std::max(0, ctx.pause_tile);
  ui4_director_host().prepare_scene_overlay(out_ui, fw, fh, "fh2:Anth_925_PAUSE_MENU_FIRSTPASS",
                                            "Anth_925_PAUSE_MENU_FIRSTPASS", shift::ui::BackdropOverlayKind::kPause,
                                            tab * 16 + sel, 0.78f);
  const float tile_pop = ui4motion::step_focus_pop("fh2:Anth_925_PAUSE_MENU_FIRSTPASS", tab * 16 + sel, 1.0f / 60.0f);
  const bool show_notif = (ctx.skill_points_avail > 0 || (shell && shell->context().fh2_skill_points > 0));
  sc.show(sc.node("BG_Fade"), 0.38f);
  for (const char* h : {"Multiplayer_Timer", "PopupTimeGroup", "EndOfRaceCountdown", "ScreenTitle"})
    sc.hide(sc.node(h));
  std::vector<ui4kit::DeferredHit> hits;
  bind_pause_tabs(sc, sd, ctx, tab, show_notif, hits);
  const int active_grid = ui4kit::select_grid(sc, sd, tab, 4);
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
      if (sel_btn) {
        sc.at(btn).scale = 1.0f + 0.03f * tile_pop;
        sc.at(btn).dz = -4.0f;
      }
      walk_pause_tile_nodes(sc, sd, btn, slots[size_t(i)], sel_btn);
      if (slots[size_t(i)].info_kind == -1) {
        if (const int bg = sd.find("White_BG", btn); bg >= 0) sc.at(bg).tint = ui::rgba(120, 120, 120, 255);
        if (const int lock = sd.find("Lock_USE_Small", btn); lock >= 0) ui4kit::show_subtree_raised(sc, lock, 1.0f);
      }
      if (sel_btn) ui4kit::fit_tile_highlight(sc, sd, btn);
      bind_pause_tile_infographic(sc, sd, btn, slots[size_t(i)].info_kind, ctx, shell);
      hits.push_back({btn, ui::kHitRow, slots[size_t(i)].nav_cursor, 0.0f, 1.0f});
    }
  }
  bind_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  const int drawn = sc.draw(out_ui, f);
  if (!interactive) return drawn > 0;
  for (const auto& h : hits) {
    (void)ui4kit::emit_scene_hit(out_ui, sd, f, h.node, h.group, h.index, h.dx, 0.0f, h.stretch_x);
  }
  draw_retail_help_bar(out_ui, fw, fh, {{"A", "Select"}, {"B", "Resume"}});
  return drawn > 0;
}
void draw_fh2_garage_top_bar(const RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui) {
  SceneScreen sc("Anth_925_PAUSE_MENU_FIRSTPASS");
  if (const int pb = sc.ok() ? sc.node("PlayerBar") : -1; pb >= 0) {
    sc.bindings().fit_text = false;
    bind_player_bar(sc, pb, ctx);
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
  if (dim_prefix.empty()) {
    ui4kit::bind_single_title_tape(sc, sd, bold_title);
  } else {
    ui4kit::show_subtree_raised(sc, tt, 1.0f);
    const int grp = child(sd, tt, "Group"), prev = child(sd, grp, "TitleTapeText_Previous"),
              main = child(sd, grp, "TitleTapeText");
    sc.show(prev, 1.0f), sc.text(prev, dim_prefix), sc.show(main, 1.0f), sc.text(main, bold_title);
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
void draw_pause_dialog(PausePage page, const RetailMenuContext& ctx, float fw, float fh, ui::List& out) {
  using namespace ui4retail;
  ui4kit::ModalSpec spec{};
  auto* loc = ctx.loc;
  if (page == PausePage::kOffline) {
    spec.title = loc_upper(loc, "LiveStrings", "IDS_Error_Security_Feature_Unavailable_Title", "FEATURE UNAVAILABLE");
    spec.message = loc_table(loc, "LiveStrings", "IDS_Error_Security_Not_Live_Enabled",
                             "An Xbox Live enabled profile is required.");
  } else if (page == PausePage::kLocked) {
    spec.title = loc_upper(loc, "Main", "IDS_FeatureUnavailable", "FEATURE UNAVAILABLE");
    spec.message = loc_table(loc, "Main", "IDS_FeatureUnavailable_Event_Desc", "Unavailable during an event.");
  } else if (page == PausePage::kRestart) {
    spec.title = loc_upper(loc, "AN_PauseMenu", "IDS_Restart", "RESTART");
    spec.message = loc_table(loc, "AN_PauseMenu", "IDS_Restart_Desc", "Restart the current event?");
  } else {
    spec.title = loc_upper(loc, "PauseMenu", "IDS_Quit", "QUIT");
    spec.message =
        loc_table(loc, "PauseMenu", "IDS_QuitRace_Desc_SinglePlayer", "Quit the race and return to free roam?");
  }
  spec.prompts = {{"A", loc_table(loc, "HelpButtons", "IDS_OK", "OK")}};
  if (page == PausePage::kRestart || page == PausePage::kQuit)
    spec.prompts.push_back({"B", loc_table(loc, "HelpButtons", "IDS_Cancel", "Cancel")});
  fh2ui::draw_fh2_retail_pause_4tab(ctx, nullptr, fw, fh, out, false);
  ui4kit::draw_retail_message_modal(out, spec, fw, fh);
}
void draw_pause_page(const Fh2FreeroamUiFlowState& flow, const shift::games::fh2::Fh2OpenWorldSession& session,
                     float fw, float fh, ui::List& out) {
  const bool stats = flow.pause_page == PausePage::kStats;
  const float left = 0.15f * fw, right = 0.85f * fw;
  out.clear();
  Ui4DirectorHost::draw_aspect_backdrop(out, fw, fh, "fh2", shift::ui::BackdropOverlayKind::kPause, 1.0f, true, 0.90f);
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
    ui4retail::draw_retail_help_bar(out, fw, fh, {{"B", "Back"}});
  else
    ui4retail::draw_retail_help_bar(out, fw, fh, {{"A", "Set GPS"}, {"B", "Back"}});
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
  freeroam_ui_.map_reveal = {};
  float pu = 0.4210f, pv = 0.3812f;
  const auto* objective =
      freeroam_ui_.map_first_discovery_open && fh2_session_ ? fh2_session_->road_trip().active_hub() : nullptr;
  if (objective) {
    (void)retail_map_world_to_uv(objective->position[0], objective->position[2], pu, pv);
  } else if (!s.sys.vehicles.empty()) {
    const drive::Vec3 p0 = s.sys.vehicles[0]->position();
    (void)retail_map_world_to_uv(p0.x, p0.z, pu, pv);
  }
  ui4retail::reset_world_map_on_open(freeroam_ui_, pu, pv);
  auto& ms = s.sys.ui4_host.fh2_map_state();
  ms.pan_u = ms.pan_v = 0.0f;
  ms.filter_mask = freeroam_ui_.map_filter.to_bitmask();
  update_world_map_cursor(s, 0.0f);
}
void Fh2SessionDirector::open_first_destination_map(GameSession& s) {
  freeroam_ui_.map_first_discovery_open = !fh2_session_->has_seen_first_map_discovery();
  s.sys.ui4_host.fh2_map_state().filter_mode = 0;
  s.sys.ui4_host.set_screen(MultiGameUiScreen::kMapOrSeason);
  on_toggle_map_opened(s);
}
void Fh2SessionDirector::handle_pause_page(GameSession& s, ShellNavInput nav) {
  auto& flow = freeroam_ui_;
  const auto page = flow.pause_page;
  if (page != PausePage::kStats && page != PausePage::kRivals) {
    if (nav != ShellNavInput::kBack && nav != ShellNavInput::kConfirm) return;
    flow.pause_page = PausePage::kNone;
    if (nav == ShellNavInput::kBack || race_ui_flow_.phase != Fh2RaceFlowPhase::kRacing) return;
    if (page != PausePage::kQuit && page != PausePage::kRestart) return;
    s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
    if (page == PausePage::kQuit)
      abort_race_to_freeroam(s);
    else if (setup_championship_route(s)) {
      s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]);
      s.sys.drive_cam.reset();
      s.sys.drive_cam_stepped = s.sys.has_vehicle_poses_before = false;
      s.reset_rewind_all();
    }
    return;
  }
  if (nav == ShellNavInput::kBack) flow.pause_page = PausePage::kNone;
  if (flow.pause_page != PausePage::kRivals || flow.rival_events.empty()) return;
  if (nav == ShellNavInput::kUp && flow.rival_cursor > 0) --flow.rival_cursor;
  if (nav == ShellNavInput::kDown && flow.rival_cursor + 1 < flow.rival_events.size()) ++flow.rival_cursor;
  if (nav == ShellNavInput::kConfirm && fh2_session_ && !s.sys.vehicles.empty()) {
    const auto& event = flow.rival_events[flow.rival_cursor];
    const auto pos = s.sys.vehicles.front()->position();
    const auto prompt = fh2_session_->navigation().set_gps_destination(
        event.x, event.z, traffic::GpsDestKind::kFestivalRace, event.name, pos.x, pos.z);
    audio_bridge_.trigger_gps_prompt(prompt);
    flow.pause_page = PausePage::kNone;
    s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
    board_toast_title_ = prompt.kind == traffic::GpsPromptEvent::Kind::kDestinationCannotBeSet
                             ? "RIVALS GPS UNAVAILABLE"
                             : "RIVALS GPS SET";
    board_toast_detail_ = event.name;
    board_toast_timer_ = 4.0f;
  }
}
void Fh2SessionDirector::on_overlay_nav(GameSession& s, int screen_id, int nav_input, bool& out_handled) {
  out_handled = false;
  const auto scr = static_cast<MultiGameUiScreen>(screen_id);
  const auto nav = static_cast<ShellNavInput>(nav_input);
  auto& flow = freeroam_ui_;
  if (scr == MultiGameUiScreen::kPause && flow.pause_page != PausePage::kNone) {
    out_handled = true;
    handle_pause_page(s, nav);
    return;
  }
  if (scr == MultiGameUiScreen::kMapOrSeason) {
    out_handled = true;
    auto& fu = flow;
    if (fu.ft_confirm_open) return;
    auto& ms = s.sys.ui4_host.fh2_map_state();
    bool filter_changed = false;
    std::string_view cue;
    if (ui4retail::handle_world_map_filter_nav(nav_input, fu.map_filter, fu.map_input, filter_changed, cue)) {
      if (!cue.empty()) audio_bridge_.play_ui_event(cue, "H_MAP");
      if (filter_changed) {
        ms.filter_mask = fu.map_filter.to_bitmask();
        update_world_map_cursor(s, 0.0f);
      }
      return;
    }
    if (nav == ShellNavInput::kBack) {
      s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
      if (fu.map_first_discovery_open && fh2_session_) {
        fh2_session_->mark_first_map_discovery_seen();
        queue_async_save(s);
      }
      fu.map_first_discovery_open = false;
      fu.map_destination_arrival_open = false;
      return;
    }
    if (nav == ShellNavInput::kConfirm) {
      toggle_map_waypoint_from_selection(s);
      return;
    }
    if (fu.map_first_discovery_open) return;
    if (nav == ShellNavInput::kFilter) {
      if (fu.map_destination_arrival_open) return;
      fu.map_filter.open = true;
      fu.map_input.reset();
      audio_bridge_.play_ui_event("Menu_Select", "H_MAP");
      return;
    }
    if (nav != ShellNavInput::kSecondary) return;
    if (!fh2_session_ || s.sys.vehicles.empty() ||
        (!s.fast_travel_anywhere_cheat && !fh2_session_->can_fast_travel(fu.map_snapped_is_hub)))
      return;
    const int64_t cost = s.fast_travel_anywhere_cheat ? 0 : fh2_session_->fast_travel_cost_cr();
    if (cost > fh2_session_->progression().credits() ||
        !shift::games::fh2::Fh2GpsNavigator::valid_position(fu.map_snapped_wx, fu.map_snapped_wz))
      return;
    fu.ft_confirm_open = true;
    fu.ft_confirm_is_hub = fu.map_snapped_is_hub;
    fu.ft_confirm_hub_idx = fu.map_snapped_hub_idx;
    fu.ft_confirm_wx = fu.map_snapped_wx;
    fu.ft_confirm_wz = fu.map_snapped_wz;
    fu.ft_confirm_label = fu.map_snapped_title.empty() ? "SOUTHERN EUROPE" : fu.map_snapped_title;
    fu.ft_confirm_cost_cr = cost;
  } else if (scr == MultiGameUiScreen::kPause && nav != ShellNavInput::kBack) {
    auto& shell = s.sys.game_shell;
    const int tab = shell.fh2_pause_tab();
    const size_t cursor = shell.main_cursor();
    const bool racing = race_ui_flow_.phase == Fh2RaceFlowPhase::kRacing;
    if (racing && tab == 1 && nav == ShellNavInput::kTabNext) {
      out_handled = true;
      return;
    }
    if (nav == ShellNavInput::kConfirm && tab == 0) {
      if (cursor == 3) flow.pause_page = PausePage::kOffline;
      if (racing && cursor == 1) flow.pause_page = PausePage::kRestart;
      if (racing && cursor == 4) flow.pause_page = PausePage::kQuit;
      if (racing && cursor == 2) flow.pause_page = PausePage::kLocked;
      if (flow.pause_page != PausePage::kNone) {
        out_handled = true;
        return;
      }
    }
    if (nav == ShellNavInput::kConfirm && fh2_session_ && ((tab == 1 && cursor == 1) || (tab == 3 && cursor == 4))) {
      flow.pause_page = tab == 1 ? PausePage::kRivals : PausePage::kStats;
      if (flow.pause_page == PausePage::kRivals) load_rival_events(s, fh2_session_->catalog(), flow);
      out_handled = true;
      return;
    }
    if (nav == ShellNavInput::kConfirm && tab == 3 && cursor <= 1u) {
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
    ui4retail::handle_pause_4tab_nav(s, nav_input, tab, [&](int t) { shell.set_fh2_pause_tab(t); });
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
    if (fu.pause_page == PausePage::kStats || fu.pause_page == PausePage::kRivals)
      draw_pause_page(fu, *fh2_session_, fw, fh, out_ui);
    else
      draw_pause_dialog(fu.pause_page, build_retail_menu_ctx(s, s.vfx_time), fw, fh, out_ui);
    return true;
  }
  if (fu.shell_launch_tx.active) {
    if (fu.shell_launch_tx.ready_for_work()) {
      ShellStepResult deferred{};
      deferred.launch_fh2_mode = fu.pending_shell_mode, deferred.launch_fh2_id = fu.pending_shell_id;
      handle_shell_launch_mode(s, deferred);
      fu.shell_launch_tx.mark_work_done();
    }
    out_ui.clear();
    RetailMenuContext lctx = build_retail_menu_ctx(s, s.vfx_time);
    lctx.loading_event = "LOADING EVENT", lctx.loading_group = "freeroam";
    (void)ui4retail::draw_loading_scene(lctx, &s.sys.ui4_host, fw, fh, out_ui);
    (void)fu.shell_launch_tx.step(dt);
    return true;
  }
  if (fu.ft_transition.active) {
    if (fu.ft_transition.ready_for_work()) {
      if (!fast_travel_to_world_pos(s, fu.ft_confirm_wx, fu.ft_confirm_wz, fu.ft_confirm_label, fu.ft_confirm_is_hub)) {
        fu.ft_transition = {};
        fu.ft_loading_timer_s = 0.0;
        s.sys.ui4_host.set_screen(MultiGameUiScreen::kMapOrSeason);
        return false;
      }
      fu.ft_transition.mark_work_done();
    }
    out_ui.clear();
    RetailMenuContext lctx = build_retail_menu_ctx(s, s.vfx_time);
    lctx.loading_event = "FAST TRAVEL";
    lctx.loading_group = "freeroam";
    (void)ui4retail::draw_loading_scene(lctx, &s.sys.ui4_host, fw, fh, out_ui);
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
void Fh2SessionDirector::update_world_map_cursor(GameSession& s, float dt_sec) {
  const RetailMenuContext mctx = build_retail_menu_ctx(s, s.vfx_time);
  auto& ms = s.sys.ui4_host.fh2_map_state();
  WorldMapViewParams view{ms.frame_uv, kFh2MapCenter, ms.zoom, ms.pan_u, ms.pan_v, ms.filter_mode, ms.filter_mask};
  std::optional<std::array<double, 4>> nav_bounds;
  if (fh2_session_ && fh2_session_->navigation().ready()) {
    nav_bounds = fh2_session_->navigation().nav().cursor_area_bounds();
  }
  std::optional<std::array<double, 2>> player_xz;
  if (!s.sys.vehicles.empty()) {
    const auto p0 = s.sys.vehicles[0]->position();
    player_xz = std::array<double, 2>{p0.x, p0.z};
  }
  ui4retail::step_world_map_cursor(s.vfs, mctx, freeroam_ui_, view, nav_bounds, player_xz, map_stick_x_, map_stick_y_,
                                   dt_sec, s.fb_w, s.fb_h);
  if (!freeroam_ui_.pending_audio_cue.empty()) {
    audio_bridge_.play_ui_event(freeroam_ui_.pending_audio_cue, "H_MAP");
    freeroam_ui_.pending_audio_cue = {};
  }
  ms.frame_uv = view.frame_uv;
  ms.zoom = view.zoom;
  ms.pan_u = view.pan_u;
  ms.pan_v = view.pan_v;
  ms.filter_mask = view.filter_mask;
}
void Fh2SessionDirector::draw_world_map_cursor_and_modals(const GameSession& s, float fw, float fh,
                                                          ui::List& out_ui) const {
  const RetailMenuContext mctx = build_retail_menu_ctx(s, s.vfx_time);
  const auto& ms = s.sys.ui4_host.fh2_map_state();
  const WorldMapViewParams view{ms.frame_uv, kFh2MapCenter,  ms.zoom,       ms.pan_u,
                                ms.pan_v,    ms.filter_mode, ms.filter_mask};
  const float aspect = fh > 0.0f ? fw / fh : 16.0f / 9.0f;
  const bool route_active = fh2_session_ && fh2_session_->navigation().gps_navigator().active();
  const bool can_travel =
      !freeroam_ui_.map_first_discovery_open && fh2_session_ && !s.sys.vehicles.empty() &&
      (s.fast_travel_anywhere_cheat || fh2_session_->can_fast_travel(freeroam_ui_.map_snapped_is_hub));
  ui4retail::draw_world_map_cursor_and_ft_modal(mctx, freeroam_ui_, retail_map_viewport(view, aspect), route_active,
                                                can_travel, fw, fh, out_ui);
}
}  // namespace carview
