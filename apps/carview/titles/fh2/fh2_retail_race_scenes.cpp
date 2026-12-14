#include "titles/fh2/fh2_retail_ui_internal.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "game_hud.h"
#include "hud_scene.h"
#include "scene_screen.h"
#include "screens/result_table.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "ui/ui4_director_host.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
namespace fh2ui {
static void bind_race_row_car(SceneScreen& sc, const SceneDraw& sd, const Fh2RetailMenuContext& ctx, int pill,
                              size_t index, float max_width) {
  const int ci = child(sd, pill, "CarInfoGroup");
  const int car_node = child(sd, ci, "TEXT_CAR");
  const auto& car = index < ctx.grid_rows.size() ? ctx.grid_rows[index].car : ctx.car_name;
  sc.text(car_node, clamp_text_width(sd, car_node, car, max_width));
  if (const int csm = child(sd, ci, "CLASS_SM"); csm >= 0) {
    const int pi = index < ctx.grid_rows.size() ? ctx.grid_rows[index].pi : 0;
    if (pi <= 0) {
      sc.hide(csm);
      return;
    }
    sc.show(csm, 1.0f);
    sc.text(child_path(sd, csm, "Group/TEXT_PI"), std::to_string(pi));
    if (const int badge = child_path(sd, csm, "Group/CLASS_A"); badge >= 0) {
      sc.at(badge).texture =
          class_sm_texture(index < ctx.grid_rows.size() ? ctx.grid_rows[index].car_class : ctx.car_class);
    }
  }
}

bool draw_fh2_starting_grid_scene(const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui) {
  SceneScreen sc("Anth_STARTING_GRID");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;
  ui4_director_host().prepare_scene_overlay(out_ui, fw, fh, "fh2:Anth_STARTING_GRID", "Anth_STARTING_GRID",
                                            shift::ui::BackdropOverlayKind::kOptions, -1, 0.72f);
  sc.show(sc.node("BG_Fade"), 0.55f);
  sc.hide(sc.node("Timer"));
  const int rh = sc.node("RotationHelper");
  if (rh >= 0) {
    sc.show(rh, 1.0f);
    if (const int tt = child(sd, rh, "TitleTape"); tt >= 0) {
      sc.show(tt, 1.0f);
      const int g = child(sd, tt, "Group");
      sc.hide(child(sd, g, "TitleTapeText_Previous"));
      sc.text(child(sd, g, "TitleTapeText"), loc_upper(ctx.loc, "PreRace", "IDS_StartingGrid", "STARTING GRID"));
    }
    if (const int dl = child(sd, rh, "DRIVER_LIST"); dl >= 0) {
      sc.show(dl, 1.0f);
      sc.hide(child(sd, dl, "PLAYER"));
      sc.hide(child(sd, dl, "NAV_POSITION_INDICATOR"));
      if (const int hd = child(sd, dl, "Heading"); hd >= 0) {
        sc.show(hd, 1.0f);
        const int ht = child(sd, hd, "Text");
        sc.text(child(sd, ht, "TEXT_POSITION"), loc_upper(ctx.loc, "Scoreboard", "IDS_Pos", "POS"));
        sc.text(child(sd, ht, "TEXT_PLAYER"), loc_upper(ctx.loc, "PreRace", "IDS_Driver", "DRIVER"));
        sc.text(child(sd, ht, "TEXT_CAR"), loc_upper(ctx.loc, "PreRace", "IDS_Car", "CAR"));
        sc.text(child(sd, ht, "TEXT_CLASS"), loc_upper(ctx.loc, "Scoreboard", "IDS_Class", "CLASS"));
        if (const int hr = child(sd, hd, "Rectangle"); hr >= 0) sc.at(hr).tint = ui::rgba(14, 18, 26, 232);
      }
      const int grp = child(sd, dl, "Group");
      const size_t n = std::min<size_t>(8u, ctx.grid_rows.size());
      for (size_t i = 0; i < 8u; ++i) {
        const int item = child(sd, grp, "I_LIST_ITEM" + std::to_string(i + 1));
        if (item < 0) continue;
        if (i >= n) {
          sc.hide(item);
          continue;
        }
        sc.show(item, 1.0f);
        const int pill = child(sd, item, "Pill");
        sc.show(pill, 1.0f);
        const RaceHudRow& row = ctx.grid_rows[i];
        sc.text(child(sd, pill, "TEXT_POSITION"), std::to_string(row.place));
        sc.text(child(sd, pill, "TEXT_PLAYER"), row.name);
        sc.hide(child(sd, pill, "TEXT_CLUB"));
        sc.hide(child(sd, pill, "TeamColor"));
        sc.hide(child(sd, pill, "Wristband"));
        bind_race_row_car(sc, sd, ctx, pill, i, 248.0f);
        if (const int rect = child(sd, pill, "Rectangle"); rect >= 0) {
          sc.show(rect, row.player ? 0.92f : 0.72f);
          sc.at(rect).tint = row.player ? ui::rgba(246, 134, 18, 255) : ui::rgba(18, 22, 30, 255);
        }
      }
    }
  }
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  const int drawn = sc.draw(out_ui, f);
  draw_fh2_help_bar(out_ui, fw, fh,
                    {{"A", loc_upper(ctx.loc, "HelpButtons", "IDS_StartRace", "START RACE")},
                     {"B", loc_upper(ctx.loc, "HelpButtons", "IDS_Back", "BACK")}});
  return drawn > 0;
}

bool draw_fh2_prerace_assists_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                                    ui::List& out_ui) {
  SceneScreen sc("300_C_OPT_ASSISTS_DIFFICULTY");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  auto rows = shell.difficulty_assist_rows();
  if (rows.empty()) return false;
  const size_t cur = std::min(shell.assist_list_cursor(), rows.size() - 1);
  ui4_director_host().prepare_scene_overlay(out_ui, fw, fh, "fh2:300_C_OPT_ASSISTS_DIFFICULTY",
                                            "300_C_OPT_ASSISTS_DIFFICULTY", shift::ui::BackdropOverlayKind::kOptions,
                                            int(cur), 0.72f);
  SceneTimeline& timeline = ui4_timeline_cache().acquire("fh2:300_C_OPT_ASSISTS_DIFFICULTY", sd.scene(), false);
  if (timeline.slide(0) != "INTRO" && !timeline.go_to(0, "INTRO")) return false;
  timeline.advance(1.0f / 60.0f);
  for (auto& row : rows) {
    if (row.key == "abs") row.label = loc_upper(ctx.loc, "InGame", "IDS_ABS", "ABS");
    if (row.key == "tcs") row.label = loc_upper(ctx.loc, "InGame", "IDS_TCS", "TCS");
    if (row.key == "stm") row.label = loc_upper(ctx.loc, "InGame", "IDS_STM", "STM");
    if (row.key == "suggested_line") row.label = loc_upper(ctx.loc, "Options", "IDS_BrakingLine", "BRAKING LINE");
    if (row.key == "ai_difficulty") {
      row.label = loc_upper(ctx.loc, "Assists", "IDS_AIDifficulty", row.label);
      const auto id = "IDS_AIDifficulty_" + (row.value_label == "Insane" ? "Pro" : row.value_label);
      row.value_label = loc_upper(ctx.loc, "GameOptions2", id, row.value_label);
    }
    row.value_label = upper_utf8(row.value_label);
    if (row.value_label == "ON") row.value_label = loc_upper(ctx.loc, "Options", "IDS_On", "ON");
    if (row.value_label == "OFF") row.value_label = loc_upper(ctx.loc, "Options", "IDS_Off", "OFF");
  }
  for (auto node : {"NAV_POSITION_INDICATOR", "Group_FOOTER", "Text_MENU_TITLE_1", "Text_MENU_TITLE_2"})
    sc.hide(sc.node(node));
  sc.text(sc.node("TEXT_SCREEN_TITLE"), loc_upper(ctx.loc, "Options", "IDS_DifficultyAssists", "DIFFICULTY & ASSISTS"));
  sc.show(sc.node("TEXT_SUBMENU"), 1.0f);
  sc.text(sc.node("TEXT_SUBMENU"), loc_upper(ctx.loc, "PreRace", "IDS_AssistBonus", "BONUS") + ": +" +
                                       std::to_string(shell.difficulty_credit_bonus_pct()) + "% CR");
  sc.text(sc.node("TEXT_TITLE"), rows[cur].label);
  sc.text(sc.node("TEXT_DESCRIPTION"), rows[cur].value_label + "  +" + std::to_string(rows[cur].bonus_pct) + "%");
  const auto items = sd.children_of(sc.node("Group_Items"));
  if (items.size() < rows.size()) return false;
  for (size_t i = rows.size(); i < items.size(); ++i) sc.hide(items[i]);
  for (size_t i = 0; i < rows.size(); ++i) {
    const int item = items[i];
    const int component = timeline.item_of_node(item);
    const std::string_view want_slide = (i == cur) ? "Focused" : "Blurred";
    if (component < 0) return false;
    if (timeline.slide(uint32_t(component)) != want_slide && !timeline.go_to(uint32_t(component), want_slide))
      return false;
    sc.text(sd.find("Text_Label", item), rows[i].label);
    sc.text(sd.find("Text_Current", item), rows[i].value_label);
    const int percent = sd.find("Text_Percent", item);
    sc.show(percent, 1.0f);
    sc.text(percent, "+" + std::to_string(rows[i].bonus_pct) + "%");
    sc.hide(sd.find("Text_Prev", item));
    sc.hide(sd.find("Text_Next", item));
  }
  timeline.apply(sc.bindings());
  const float dx = sc.bindings().anim[sc.node("Group_BLADE")].dx;
  const int drawn = sc.draw(out_ui, f);
  for (size_t i = 0; i < rows.size(); ++i)
    ui4kit::emit_scene_hit(out_ui, sd, f, sd.find("MENU_BG_35L", items[i]), ui::kHitRow, int(i), dx);
  draw_fh2_help_bar(out_ui, fw, fh,
                    {{"A", loc_upper(ctx.loc, "HelpButtons", "IDS_Accept", "ACCEPT")},
                     {"B", loc_upper(ctx.loc, "HelpButtons", "IDS_Back", "BACK")}});
  return drawn > 0;
}

void bind_post_race_standings_rows(SceneScreen& sc, const SceneDraw& sd, int grp, const Fh2RetailMenuContext& ctx,
                                   const ResultTable& table) {
  for (size_t i = 0; i < 8u; ++i) {
    const std::string nm = (i == 0) ? "I_LIST_ITEM" : ("I_LIST_ITEM" + std::to_string(i + 1));
    const int item = child(sd, grp, nm);
    if (item < 0) continue;
    if (i >= table.size()) {
      sc.hide(item);
      continue;
    }
    sc.show(item, 1.0f);
    const int pill = child(sd, item, "Pill");
    const int bar = child(sd, item, "BAR");
    sc.show(pill, 1.0f);
    sc.show(bar, 1.0f);
    sc.hide(child(sd, pill, "TEXT_CLUB"));
    sc.hide(child(sd, pill, "TeamColor"));
    sc.hide(child(sd, pill, "Online"));
    sc.hide(child(sd, pill, "Wristband_LB"));
    const auto row = table.row(i);
    sc.text(child(sd, pill, "TEXT_POSITION"), std::to_string(row.place));
    const int drv_n = child(sd, pill, "TEXT_PLAYER");
    sc.text(drv_n, clamp_text_width(sd, drv_n, row.driver, 210.0f));
    bind_race_row_car(sc, sd, ctx, pill, i, 200.0f);
    sc.text(child(sd, pill, "TEXT_RESULT1"), row.detail);
    sc.text(child(sd, pill, "TEXT_RESULT2"), row.total);
    sc.hide(child(sd, pill, "TEXT_RESULT3"));
    if (const int rect = child(sd, bar, "Rectangle"); rect >= 0) {
      sc.show(rect, row.player ? 0.92f : 0.74f);
      sc.at(rect).tint = row.player ? ui::rgba(246, 134, 18, 255) : ui::rgba(18, 22, 30, 255);
    }
  }
}

bool draw_fh2_post_race_scene(const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui) {
  SceneScreen sc("H_POST_RACE_RESULTS");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = true;

  const PostRaceSummary* pr = ctx.post_race;
  ui4_director_host().prepare_scene_overlay(out_ui, fw, fh, "fh2:H_POST_RACE_RESULTS", "H_POST_RACE_RESULTS",
                                            shift::ui::BackdropOverlayKind::kOptions, pr ? int(pr->page) : 0, 0.74f);
  const std::string event_lbl =
      (pr && !pr->event_title.empty()) ? upper_utf8(pr->event_title) : upper_utf8(ctx.hub_name);
  const auto credits = pr ? pr->base_cr + pr->assist_bonus_cr + pr->clean_bonus_cr : 0;
  const auto award = pr ? "+" + format_credits(credits) + " CR  +" + format_credits(pr->xp_earned) + " XP" : "";
  const auto next = loc_upper(ctx.loc, "HelpButtons", "IDS_Continue", "CONTINUE");
  if (pr && pr->page == ResultPage::kRestartPrompt) {
    ui4kit::ModalSpec spec{};
    spec.title = loc_upper(ctx.loc, "PauseMenu", "IDS_Restart", "RESTART");
    spec.message = loc_table(ctx.loc, "PauseMenu", "IDS_RestartDesc", "Discard this result?", std::string::npos);
    spec.prompts = {{"A", loc_table(ctx.loc, "HelpButtons", "IDS_OK", "OK")},
                    {"B", loc_table(ctx.loc, "HelpButtons", "IDS_Cancel", "Cancel")}};
    return ui4kit::draw_retail_message_modal(out_ui, spec, fw, fh);
  } else if (pr && pr->page == ResultPage::kRewards) {
    ui4kit::PostRaceCreditsSpec cs{};
    cs.title = event_lbl;
    const int pos = std::max(1, int(pr->finish_position));
    const char* suf = (pos == 1) ? "ST" : (pos == 2 ? "ND" : (pos == 3 ? "RD" : "TH"));
    cs.rows.push_back({"FINISHED " + std::to_string(pos) + suf, "", "+" + format_credits(pr->base_cr), true});
    if (pr->assist_bonus_cr > 0 || pr->clean_bonus_cr > 0) {
      cs.rows.push_back(
          {"RACE & ASSIST BONUS", "", "+" + format_credits(pr->assist_bonus_cr + pr->clean_bonus_cr), true});
    }
    if (pr->xp_earned > 0) {
      cs.rows.push_back({"DRIVER XP EARNED", "", "+" + format_credits(pr->xp_earned) + " XP", false});
    }
    cs.total_label = loc_upper(ctx.loc, "PostRace", "IDS_Total", "TOTAL");
    cs.total_value = "+" + format_credits(credits);
    cs.balance_label = loc_upper(ctx.loc, "PostRace", "IDS_Balance", "BALANCE");
    cs.balance_value = format_credits(ctx.credits);
    cs.prompts = {{"A", next}};
    if (ui4kit::draw_post_race_credits_breakdown(out_ui, cs, fw, fh)) return true;
    ui4kit::ModalSpec spec{};
    spec.title = event_lbl;
    spec.message = award;
    spec.prompts = {{"A", next}};
    return ui4kit::draw_retail_message_modal(out_ui, spec, fw, fh);
  }
  const ResultTable table(ctx.grid_rows, pr, ctx.player_name, award, ctx.result_by_completion);

  sc.hide(sc.node("Timer"));
  const int rh = sc.node("RotationHelper");
  if (rh >= 0) {
    sc.show(rh, 1.0f);
    if (const int dl = child(sd, rh, "DRIVER_LIST"); dl >= 0) {
      sc.show(dl, 1.0f);
      sc.hide(child(sd, dl, "PLAYER"));
      sc.hide(child(sd, dl, "NAV_POSITION_INDICATOR"));
      if (const int st = child(sd, dl, "Screen_Titles"); st >= 0) {
        sc.show(st, 1.0f);
        if (const int tt = child(sd, st, "TitleTape"); tt >= 0) {
          sc.show(tt, 1.0f);
          const int g = child(sd, tt, "Group");
          sc.hide(child(sd, g, "TitleTapeText_Previous"));
          sc.text(child(sd, g, "TitleTapeText"),
                  loc_upper(ctx.loc, "ScreenTitles", "IDS_PostRace_RaceResults", "RACE RESULTS"));
        }
        if (const int et = child(sd, st, "EventTape"); et >= 0) {
          sc.show(et, 1.0f);
          sc.text(sc.node("Text_Event", et), event_lbl);
          for (const char* node : {"Text_Event_Number", "Text_Slash", "Text_Event_Max_Number"})
            sc.hide(sc.node(node, et));
        }
      }
      if (const int hd = child(sd, dl, "Heading"); hd >= 0) {
        sc.show(hd, 1.0f);
        const int ht = child(sd, hd, "Text");
        sc.text(child(sd, ht, "TEXT_POSITION"), loc_upper(ctx.loc, "Scoreboard", "IDS_Pos", "POS"));
        sc.text(child(sd, ht, "TEXT_PLAYER"), loc_upper(ctx.loc, "Scoreboard", "IDS_Driver", "DRIVER"));
        sc.text(child(sd, ht, "TEXT_CAR"), loc_upper(ctx.loc, "Scoreboard", "IDS_Car", "CAR"));
        sc.text(child(sd, ht, "TEXT_CLASS"), loc_upper(ctx.loc, "Scoreboard", "IDS_Class", "CLASS"));
        if (table.measured()) {
          const auto detail = ctx.result_by_completion
                                  ? loc_upper(ctx.loc, "InGame", "IDS_Header_PercentComplete", "% COMPLETE")
                                  : loc_upper(ctx.loc, "InGame", "IDS_Header_Best_Lap", "BEST LAP");
          sc.text(child(sd, ht, "TEXT_HEADER1"), detail);
          sc.text(child(sd, ht, "TEXT_HEADER2"), loc_upper(ctx.loc, "InGame", "IDS_Header_Total", "TOTAL"));
        } else {
          sc.text(child(sd, ht, "TEXT_HEADER1"), loc_upper(ctx.loc, "InGame", "IDS_Time", "TIME"));
          sc.text(child(sd, ht, "TEXT_HEADER2"), loc_upper(ctx.loc, "PostRace", "IDS_Reward", "REWARD"));
        }
        sc.hide(child(sd, ht, "TEXT_HEADER3"));
        if (const int hr = child(sd, hd, "Rectangle"); hr >= 0) sc.at(hr).tint = ui::rgba(14, 18, 26, 232);
      }
      bind_post_race_standings_rows(sc, sd, child(sd, dl, "Group"), ctx, table);
    }
  }
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  const int drawn = sc.draw(out_ui, f);
  draw_fh2_help_bar(out_ui, fw, fh, {{"A", next}, {"X", loc_upper(ctx.loc, "HelpButtons", "IDS_Restart", "RESTART")}});
  return drawn > 0;
}

bool draw_fh2_championship_event_modal(const Fh2RetailMenuContext& ctx, int cursor, std::string_view hub_title,
                                       std::string_view event_title, std::string_view event_subtitle,
                                       std::string_view division_name, std::string_view car_label, int divs_done,
                                       int divs_total, float fw, float fh, ui::List& out_ui) {
  SceneScreen sc("Anth_EventHub");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  ui4_director_host().prepare_scene_overlay(out_ui, fw, fh, "fh2:Anth_EventHub_Modal", "Anth_EventHub",
                                            shift::ui::BackdropOverlayKind::kOptions, std::clamp(cursor, 0, 2), 0.56f);
  ui4kit::GridMenuConfig cfg{};
  cfg.title_main = "CHAMPIONSHIP EVENT";
  cfg.selected_tile = std::clamp(cursor, 0, 2);
  cfg.bg_fade_alpha = 0.36f;
  cfg.tiles = {
      {"ENTER RACE", "", "", ui::rgba(255, 255, 255, 255), ui::rgba(255, 255, 255, 255), 0u, 360.0f, true, 0},
      {"CHANGE DIVISION", std::string(division_name), "", ui::rgba(250, 251, 253, 255), ui::rgba(26, 28, 34, 255),
       ui::rgba(40, 44, 52, 245), 160.0f, false, 1},
      {"SPONSORED CARS", std::string(car_label.empty() ? std::string_view(ctx.car_name) : car_label), "",
       ui::rgba(250, 251, 253, 255), ui::rgba(26, 28, 34, 255), ui::rgba(40, 44, 52, 245), 160.0f, false, 2},
  };
  std::vector<int> tile_nodes;
  (void)ui4kit::bind_retail_grid_menu(sc, cfg, &tile_nodes);
  if (!tile_nodes.empty()) {
    const int b0 = tile_nodes[0];
    sc.hide(sd.find("RaceTypeIcon_PointToPoint", b0));
    sc.hide(sd.find("EventProgress_Bar", b0));
    sc.hide(sd.find("STATUS_LABEL_RIGHT", b0));
    if (const int ti = sd.find("TicketImage", b0); ti >= 0) {
      sc.at(ti).texture = "T:UI4/Anthem/EventTickets/FestivalRaces/670x357/018_670";
    }
    if (const int rd = sd.find("RaceDetails", b0); rd >= 0) {
      ui4kit::show_subtree_raised(sc, rd, 1.0f);
      sc.text(sd.find("Race_Title_01_Text", rd), std::string(hub_title));
      sc.text(sd.find("Race_Title_02_Text", rd), std::string(event_title));
      sc.text(sd.find("Race_Details_Text", rd), std::string(event_subtitle));
    }
    if (const int rc = sd.find("Races_Completed", b0); rc >= 0) {
      ui4kit::show_subtree_raised(sc, rc, 1.0f);
      sc.text(sd.find("Races_Title_Text", rc), "DIVISIONS COMPLETE");
      sc.text(sd.find("Races_Completed_Number_Text", rc), std::to_string(std::max(0, divs_done)));
      sc.text(sd.find("Race_Slash_Text", rc), "/");
      sc.text(sd.find("Races_Max_Number_Text", rc), std::to_string(std::max(1, divs_total)));
    }
  }
  if (tile_nodes.size() >= 2u) {
    const int b1 = tile_nodes[1];
    sc.hide(sd.find("CLASS_LG", b1));
    sc.hide(sd.find("Division_Text", b1));
    if (const int cb = sd.find("CarBucket_Image", b1); cb >= 0) {
      sc.show(cb, 1.0f);
      sc.at(cb).texture = "T:UI4/Anthem/CarDivisions_Image_183x183";
    }
  }
  if (tile_nodes.size() >= 3u) {
    const int b2 = tile_nodes[2];
    sc.hide(sd.find("STATUS_LABEL", b2));
    sc.hide(sd.find("Bonus", b2));
    sc.hide(sd.find("L_MAN_AlfaRomeo_Logo", b2));
    sc.hide(sd.find("ButtonStates", b2));
    if (const int cs = sd.find("CarSponsor_Image_183x183", b2); cs >= 0) {
      sc.show(cs, 1.0f);
      sc.at(cs).texture = "T:UI4/Anthem/CarSponsor_Image_183x183";
    }
  }
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  const int drawn = sc.draw(out_ui, f);
  ui4kit::emit_grid_menu_hits(out_ui, sd, f, tile_nodes, cfg.tiles);
  draw_fh2_help_bar(out_ui, fw, fh, {{"A", "Select"}, {"B", "Back"}, {"X", "Rivals"}});
  return drawn > 0;
}

bool draw_fh2_saving_loading_screen(const Fh2RetailMenuContext& ctx, const MultiGameUi4Host* ui4_host, double elapsed_s,
                                    float fw, float fh, ui::List& out_ui) {
  if (elapsed_s >= 3.2) {
    if (draw_fh2_loading_scene(ctx, ui4_host, fw, fh, out_ui)) return true;
  }
  return ui4kit::draw_retail_saving_spinner(out_ui, "Saving content. Please don't turn off your console.", elapsed_s,
                                            1.0f, fw, fh, /*fullscreen_dark=*/true);
}

bool draw_fh2_grid_intro_banner(std::string_view hub_title, std::string_view event_title, double elapsed_s, float fw,
                                float fh, ui::List& out_ui) {
  if (elapsed_s < 0.5 || elapsed_s > 4.2) return true;
  const float fin = std::clamp(float((elapsed_s - 0.5) / 0.35), 0.0f, 1.0f);
  const float fout = std::clamp(float((4.2 - elapsed_s) / 0.45), 0.0f, 1.0f);
  const float a = std::min(fin, fout);
  if (a <= 0.01f) return true;
  SceneScreen sc("PRE_CAREER_EVENT_TITLE");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  const int tn = sc.node("TEXT_EVENT_NAME");
  if (tn < 0) return false;
  sc.bindings().fit_text = false;
  sc.bindings().opacity = a;
  sc.hide(sc.node("Rectangle"));
  ui4kit::show_subtree_raised(sc, sc.node("Group"), 1.0f);
  const auto p0 = sd.at(tn);
  const ui::Align al = sd.style(tn, f, 0u).align;
  auto draw_line = [&](const std::string& s, float x_left, float y_top, float scale, uint32_t col) {
    if (s.empty()) return 0;
    sc.show(tn, 1.0f);
    sc.at(tn).tint = col;
    sc.at(tn).scale = scale;
    const float w = sd.measure(tn, s) * scale;
    const float want_x = (al == ui::Align::kCenter)  ? (x_left + 0.5f * w)
                         : (al == ui::Align::kRight) ? (x_left + w)
                                                     : x_left;
    sc.at(tn).dx = want_x - p0[0];
    sc.at(tn).dy = y_top - p0[1];
    sc.text(tn, s);
    return sc.draw(out_ui, f, tn);
  };
  int drawn = draw_line(std::string(hub_title), 92.0f, 134.0f, 1.15f, ui::rgba(246, 237, 38, 255));
  drawn += draw_line(std::string(event_title), 92.0f, 186.0f, 1.75f, ui::rgba(255, 255, 255, 255));
  return drawn > 0;
}

bool draw_fh2_prerace_grid_menu(const Fh2RetailMenuContext& ctx, int cursor, std::string_view hub_title,
                                std::string_view event_title, float fw, float fh, ui::List& out_ui) {
  SceneScreen sc("Anth_RaceMenu");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  ui4_director_host().prepare_scene_overlay(out_ui, fw, fh, "fh2:Anth_RaceMenu", "Anth_RaceMenu",
                                            shift::ui::BackdropOverlayKind::kOptions, std::clamp(cursor, 0, 4), 0.52f);
  ui4kit::GridMenuConfig cfg{};
  cfg.title_prefix = std::string(hub_title) + " /";
  cfg.title_main = std::string(event_title);
  cfg.selected_tile = std::clamp(cursor, 0, 4);
  cfg.bg_fade_alpha = 0.28f;
  cfg.tiles = {
      {"START RACE", "", "", ui::rgba(255, 255, 255, 255), ui::rgba(255, 255, 255, 255), 0u, 320.0f, true, 0},
      {"STARTING\nGRID", "", "", ui::rgba(218, 212, 202, 255), ui::rgba(26, 28, 34, 255), 0u, 154.0f, true, 1},
      {"DIFFICULTY", "", "", ui::rgba(250, 251, 253, 255), ui::rgba(26, 28, 34, 255), 0u, 154.0f, true, 2},
      {"OPTIONS", "", "", ui::rgba(250, 251, 253, 255), ui::rgba(26, 28, 34, 255), 0u, 154.0f, true, 3},
      {"QUIT RACE", "", "", ui::rgba(250, 251, 253, 255), ui::rgba(26, 28, 34, 255), 0u, 154.0f, true, 4},
  };
  std::vector<int> tile_nodes;
  (void)ui4kit::bind_retail_grid_menu(sc, cfg, &tile_nodes);
  const int gm1 = child_path(sd, sc.node("Grid_Menu"), "Group/Grid_Menu_01");
  float grid_dx = 0.0f;
  if (!tile_nodes.empty()) {
    const int b0 = tile_nodes[0];
    int b0_bg = sd.find("TicketImage", b0);
    if (b0_bg < 0) b0_bg = sd.find("White_BG", b0);
    const auto b0_r = (b0_bg >= 0) ? sd.rect(b0_bg) : std::array<float, 4>{265.0f, 172.0f, 641.0f, 544.0f};
    const float ref_y0 = b0_r[1], ref_y1 = b0_r[3], ref_h = std::max(100.0f, ref_y1 - ref_y0);
    if (gm1 >= 0 && b0_r[0] > 180.0f) {
      grid_dx = 166.0f - b0_r[0];
      sc.at(gm1).dx = grid_dx;
      if (const int tt_prev = child_path(sd, gm1, "TitleTape/Group/TitleTapeText_Previous"); tt_prev >= 0) {
        sc.at(tt_prev).tint = ui::rgba(118, 116, 52, 255);
      }
    }
    if (const int bt0 = sd.find("Button_Text", b0); bt0 >= 0) {
      const ui::Align al = sd.style(bt0, f, 0u).align;
      const float tw = sd.measure(bt0, "START RACE");
      const float want_x = (al == ui::Align::kCenter) ? (b0_r[0] + 18.0f + 0.5f * tw) : (b0_r[0] + 18.0f);
      sc.at(bt0).dx = want_x - sd.at(bt0)[0];
      sc.at(bt0).dy = (ref_y0 + 24.0f) - sd.at(bt0)[1];
    }
    // Keep Orange_HL visible right below TicketImage on Button_0 when selected.
    if (cfg.selected_tile == 0) {
      if (const int hl0 = sd.find("Orange_HL", b0); hl0 >= 0) {
        const auto hr = sd.rect(hl0);
        if (hr[2] > hr[0] + 1.0f) {
          sc.show(hl0, 1.0f);
          sc.at(hl0).stretch_x = (b0_r[2] - b0_r[0]) / (hr[2] - hr[0]);
          sc.at(hl0).dx = 0.5f * (b0_r[0] + b0_r[2]) - 0.5f * (hr[0] + hr[2]);
          sc.at(hl0).dy = (ref_y1 - 2.0f) - hr[1];
        }
      }
    }
    // Align tall middle columns (STARTING GRID & DIFFICULTY) to Button_0's exact top & bottom edges.
    for (size_t idx : {size_t(1), size_t(2)}) {
      if (idx >= tile_nodes.size()) continue;
      const int btn = tile_nodes[idx];
      if (const int wb = sd.find("White_BG", btn); wb >= 0) {
        const auto br = sd.rect(wb);
        const float bh = br[3] - br[1];
        if (br[1] < ref_y0 - 10.0f && bh > ref_h + 10.0f) {
          sc.at(wb).stretch_y = ref_h / bh;
          sc.at(wb).dy = 0.5f * (ref_y0 + ref_y1) - 0.5f * (br[1] + br[3]);
        }
      }
      const char* ic_nm = (idx == 1u) ? "MenuIcon_StartingGrid" : "MenuIcon_Difficulty";
      if (const int ic = sd.find(ic_nm, btn); ic >= 0) {
        const auto ir = sd.rect(ic);
        if (ir[1] < ref_y0 - 10.0f) sc.at(ic).dy = ref_y0 - ir[1];
      }
      if (const int bt = sd.find("Button_Text", btn); bt >= 0) {
        sc.at(bt).dy = (ref_y0 + 24.0f) - sd.at(bt)[1];
      }
    }
  }
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  const int drawn = sc.draw(out_ui, f);
  for (size_t i = 0; i < std::min(tile_nodes.size(), cfg.tiles.size()); ++i) {
    const int idx = (cfg.tiles[i].hit_index >= 0) ? cfg.tiles[i].hit_index : int(i);
    (void)ui4kit::emit_scene_hit(out_ui, sd, f, tile_nodes[i], ui::kHitRow, idx, grid_dx, 0.0f, 1.0f);
  }
  draw_fh2_help_bar(out_ui, fw, fh, {{"A", "Select"}});
  return drawn > 0;
}

bool draw_fh2_countdown_words(double elapsed_s, bool is_go, double go_remaining_s, float fw, float fh,
                              ui::List& out_ui) {
  const float sc_val = std::min(fw / 1280.0f, fh / 720.0f);
  if (is_go) {
    if (go_remaining_s <= 0.01) return false;
    carview::RaceHud rh{};
    rh.phase = carview::RaceHud::kRacing;
    rh.clock = std::max(0.0, 0.78 - go_remaining_s);
    return carview::draw_hud_countdown(out_ui, rh, fw, fh, sc_val);
  }
  const bool in_get = (elapsed_s >= 0.55 && elapsed_s < 2.25);
  const bool in_ready = (elapsed_s >= 2.25 && elapsed_s < 3.85);
  if (!in_get && !in_ready) return true;
  SceneScreen sc(kHudScene);
  if (!sc.ok()) return false;
  const int cd = sc.node("I_321_Go");
  if (cd < 0) return false;
  sc.bindings().fit_text = false;
  ui4kit::show_subtree_raised(sc, cd, 1.0f);
  if (const int tn = ui4kit::find_first_text(sc.scene(), cd); tn >= 0) {
    sc.text(tn, in_get ? "GET" : "READY");
  }
  return sc.draw(out_ui, SceneScreen::frame(fw, fh), cd) > 0;
}

}  // namespace fh2ui
}  // namespace carview
