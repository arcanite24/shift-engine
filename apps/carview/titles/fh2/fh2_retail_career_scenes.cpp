#include "titles/fh2/fh2_retail_ui_internal.h"

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <string>
#include <utility>
#include <vector>

#include "car_list_screen.h"
#include "runtime/game_session.h"
#include "scene_screen.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_director.h"
#include "titles/fh2/fh2_freeroam_menus.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "ui/ui4_director_host.h"
#include "ui/ui4_hud_widgets.h"
#include "ui/ui4_map_hud_widgets.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
using shift::core::iends_with_ascii;
using shift::core::lower_ascii;
using namespace fh2ui;
void Fh2SessionDirector::populate_shell_perks(GameSession& s) {
  if (!fh2_session_) return;
  const auto& src = fh2_session_->progression().perks().perks();
  std::vector<ShellFh2PerkEntry> out;
  out.reserve(src.size());
  for (const auto& p : src) {
    std::string desc = s.resolve_localized_text(p.description, {});
    if (desc.find("{0}") != std::string::npos) {
      std::string value = std::format("{:.{}f}", p.description_modifier, p.modifier_digits);
      if (p.modifier_unit == "Percentage") {
        value = format1(s.loc.resolve_in_table("UnitStrings", "IDS_Units_Percentage").value_or("{0}%"), value);
      } else if (p.modifier_unit == "Seconds_Time_Long") {
        value = format1(s.loc.resolve_in_table("UnitStrings", "IDS_Units_Seconds_Long").value_or("{0} Seconds"), value);
      }
      desc = format1(desc, value);
    }
    out.push_back({p.id, p.row, p.col, p.skill_point_cost, s.resolve_localized_text(p.display_name_id, p.name),
                   std::move(desc), ui_texture_key(p.large_icon)});
  }
  s.sys.game_shell.set_fh2_perks(std::move(out));
}

namespace fh2ui {
bool draw_fh2_garage_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                           ui::List& out_ui) {
  if (shell.active_screen() != ShellScreen::kStarterCar) {
    if (draw_fh2_retail_buy_car_scene(shell, ctx, fw, fh, out_ui)) return true;
  }
  SceneScreen sc("Anth_Garage");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  const auto& opts = shell.fh2_starter_options();
  const size_t total = opts.size();
  const size_t cursor = (total == 0u) ? 0u : std::min(shell.starter_cursor(), total - 1u);
  ui4_director_host().prepare_scene_overlay(out_ui, fw, fh, "fh2:Anth_Garage", "Anth_Garage",
                                            shift::ui::BackdropOverlayKind::kOptions, int(cursor), 0.70f);
  ui4kit::GridMenuConfig cfg{};
  cfg.title_main = loc_upper(ctx.loc, "Garage", "IDS_ChooseFirstCar", "CHOOSE YOUR FIRST CAR");
  cfg.selected_tile = int(cursor);
  cfg.bg_fade_alpha = 0.50f;
  for (size_t i = 0; i < std::min<size_t>(5u, total); ++i) {
    const std::string desc = opts[i].class_letter + " " + std::to_string(opts[i].pi) + "  -  " +
                             loc_upper(ctx.loc, "Main", "IDS_Free", "FREE");
    cfg.tiles.push_back({opts[i].display_name, desc, "", 0u, ui::rgba(20, 22, 28, 255), ui::rgba(74, 80, 94, 255),
                         154.0f, false, int(i)});
  }
  std::vector<int> tile_nodes;
  if (!ui4kit::bind_retail_grid_menu(sc, cfg, &tile_nodes)) return false;
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  const int drawn = sc.draw(out_ui, f);
  ui4kit::emit_grid_menu_hits(out_ui, sd, f, tile_nodes, cfg.tiles);
  draw_fh2_help_bar(out_ui, fw, fh, {{"A", loc_upper(ctx.loc, "Garage", "IDS_ChooseCar", "CHOOSE CAR")}});
  return drawn > 0;
}

void bind_fh2_skill_tree_panels(SceneScreen& sc, const SceneDraw& sd, const Fh2RetailMenuContext& ctx,
                                const ShellFh2PerkEntry& cur_perk, bool unlocked, bool adj, int sp_avail,
                                int perks_unlocked, size_t perks_total) {
  if (const int desc = sc.node("Description"); desc >= 0) {
    sc.show(desc, 1.0f);
    const int dg = child(sd, desc, "Group");
    const int title_n = child(sd, dg, "TEXT_TITLE");
    sc.text(title_n, upper_utf8(cur_perk.title));
    sc.hide(child(sd, dg, "TitleBacker")), sc.hide(child(sd, dg, "DescBacker"));
    const int header = child(sd, dg, "TEXT_HEADER_DESCRIPTION");
    sc.show(header);
    sc.text(header, loc_upper(ctx.loc, "Main", "IDS_Description", "DESCRIPTION"));
    if (const int icon = child(sd, dg, "Large_Icon"); icon >= 0 && !cur_perk.icon_key.empty()) {
      sc.show(icon);
      sc.at(icon).texture = cur_perk.icon_key;
    }
    const int dnode = child(sd, dg, "TEXT_DESCRIPTION");
    sc.text(dnode, dnode >= 0 ? sc.wrap(dnode, cur_perk.desc, 235.0f) : cur_perk.desc);
    if (unlocked) {
      const int tp = child(sd, dg, "TEXT_PURCHASED");
      sc.text(tp, loc_upper(ctx.loc, "Perks", "IDS_Unlocked", "UNLOCKED"));
      sc.hide(child(sd, dg, "TEXT_LOCKED")), sc.hide(child(sd, dg, "Locked_Icon")), sc.hide(sd.find("Skill_Icon", dg));
    } else {
      const int tl = child(sd, dg, "TEXT_LOCKED");
      const int cost = std::max(1, cur_perk.cost_sp);
      const std::string cost_s = std::to_string(cost) + " " +
                                 (cost == 1 ? loc_upper(ctx.loc, "Perks", "IDS_SkillPoint", "SKILL POINT")
                                            : loc_upper(ctx.loc, "Perks", "IDS_SkillPoints", "SKILL POINTS")) +
                                 (adj ? "" : (" (" + loc_upper(ctx.loc, "Perks", "IDS_Locked", "LOCKED") + ")"));
      sc.text(tl, cost_s);
      if (tl >= 0) sc.at(tl).dx = 36.0f;
      sc.hide(child(sd, dg, "TEXT_PURCHASED")), sc.hide(child(sd, dg, "Locked_Icon"));
    }
  }
  if (const int prog = sc.node("Progress"); prog >= 0) {
    sc.show(prog, 1.0f);
    const int pg = child(sd, prog, "Group2");
    const int points = child(sd, pg, "Group"), perks = child(sd, pg, "Group2");
    sc.show(pg), sc.show(points), sc.show(perks);
    sc.hide(sd.find("TitleBacker", prog)), sc.hide(sd.find("DescBacker", prog));
    const auto bind = [&](int group, std::string_view name, std::string text, uint32_t tint = 0u) {
      const int node = child(sd, group, name);
      sc.show(node), sc.text(node, std::move(text));
      if (node >= 0 && tint != 0u) sc.at(node).tint = tint;
    };
    bind(pg, "TEXT_TITLE", loc_upper(ctx.loc, "Main", "IDS_Progress", "PROGRESS"));
    bind(points, "TEXT_HEADER_SKILL_POINTS",
         loc_upper(ctx.loc, "Perks", "IDS_SkillPointsAvailable", "AVAILABLE SKILL POINTS"));
    bind(points, "TEXT_SKILL_POINTS", std::to_string(sp_avail), ui::rgba(246, 237, 38, 255));
    bind(perks, "TEXT_HEADER_PERKS", loc_upper(ctx.loc, "Perks", "IDS_Perks", "PERKS"));
    bind(perks, "TEXT_PERKS", std::to_string(perks_unlocked), ui::rgba(246, 237, 38, 255));
    bind(perks, "TEXT_PERKS_MAX", "/ " + std::to_string(perks_total), ui::rgba(148, 152, 160, 255));
  }
}

namespace {

void draw_perk_unlock_confirm_modal(ui::List& l, const Fh2FreeroamUiFlowState& flow, float fw, float fh) {
  const int cost = std::max(1, flow.perk_confirm_cost);
  ui4kit::ModalSpec ms{};
  ms.title = "UNLOCK PERK?";
  ms.message = "This perk will cost you " + std::to_string(cost) +
               (cost == 1 ? " Skill Point. Are you sure you want to unlock this perk?"
                          : " Skill Points. Are you sure you want to unlock this perk?");
  ms.options = {"YES, UNLOCK PERK", "NO"};
  ms.selected_option = (flow.perk_confirm_cursor == 0) ? 0 : 1;
  ms.prompts = {{"A", "Ok"}};
  (void)ui4kit::draw_retail_message_modal(l, ms, fw, fh, 1.0f / 60.0f);
}

}  // namespace

bool draw_fh2_retail_perks_grid(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx,
                                const Fh2FreeroamUiFlowState* flow, float fw, float fh, ui::List& out_ui) {
  SceneScreen sc("Anth_Skill_Tree");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;

  const auto& perks = shell.fh2_perks();
  const size_t sel = std::min<size_t>(24u, shell.perk_cursor());
  const uint32_t mask = shell.context().fh2_perks_mask;
  const int sp_avail = std::max(0, shell.context().fh2_skill_points);
  auto is_un = [&](size_t i) { return i < 25u && ((mask & (1u << uint32_t(i))) != 0u); };
  auto is_adj = [&](size_t i) {
    if (i >= 25u || is_un(i)) return false;
    const size_t r = i / 5u, c = i % 5u;
    return (r > 0u && is_un((r - 1u) * 5u + c)) || (r + 1u < 5u && is_un((r + 1u) * 5u + c)) ||
           (c > 0u && is_un(r * 5u + c - 1u)) || (c + 1u < 5u && is_un(r * 5u + c + 1u));
  };

  ui4_director_host().prepare_scene_overlay(out_ui, fw, fh, "fh2:Anth_Skill_Tree", "Anth_Skill_Tree",
                                            shift::ui::BackdropOverlayKind::kOptions, int(sel), 0.72f);
  const float focus_pop = ui4motion::step_focus_pop("fh2:Anth_Skill_Tree", int(sel), 1.0f / 60.0f);
  sc.hide(sc.node("BG_Fade")), sc.hide(sc.node("LineSeperator"));
  if (const int st = sc.node("SkillTree"); st >= 0) {
    sc.show(st, 1.0f);
    sc.hide(child(sd, st, "DescBacker"));
  }
  ui4kit::bind_single_title_tape(sc, sd, loc_upper(ctx.loc, "Perks", "IDS_Perks", "PERKS"));

  std::array<int, 25> item_nodes{};
  item_nodes.fill(-1);
  for (size_t i = 0; i < 25u; ++i) {
    const int item = sc.node("SkillTree_Item_" + std::to_string(i + 1u));
    if (item < 0) continue;
    item_nodes[i] = item;
    sc.show(item, 1.0f);
    const bool focused = (i == sel);
    const bool un = is_un(i);
    const bool adj = is_adj(i);
    const auto show_if = [&](const char* nm, bool on, float a = 1.0f) {
      const int n = sd.find(nm, item);
      if (n < 0) return;
      if (on)
        sc.show(n, a);
      else
        sc.hide(n);
    };
    show_if("Background_Yellow", un);
    show_if("Background_White", !un && adj);
    show_if("Background_Locked", !un && !adj);
    show_if("Outline", focused);
    sc.hide(sd.find("Background_Shadow", item));
    if (focused) {
      sc.at(item).scale = 1.0f + 0.06f * focus_pop;
      sc.at(item).dz = -4.0f;
    }
    const bool flashing = focused && flow && flow->perk_flash_timer_s > 0.0;
    show_if("Background_Flash", flashing,
            flashing ? float(std::clamp(flow->perk_flash_timer_s / 0.45, 0.0, 1.0)) : 0.0f);
    if (const int ic = sd.find("Icon", item); ic >= 0) {
      sc.show(ic, 1.0f);
      if (i < perks.size() && !perks[i].icon_key.empty()) sc.at(ic).texture = perks[i].icon_key;
      sc.at(ic).tint = (un || adj) ? ui::rgba(26, 28, 32, 255) : ui::rgba(128, 130, 136, 170);
    }
  }

  const ShellFh2PerkEntry cur = sel < perks.size() ? perks[sel] : ShellFh2PerkEntry{};
  const bool cur_un = is_un(sel), cur_adj = is_adj(sel);
  bind_fh2_skill_tree_panels(sc, sd, ctx, cur, cur_un, cur_adj, sp_avail, std::popcount(mask), perks.size());
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));

  std::array<float, 4> grid_r{165.0f, 172.0f, 620.0f, 625.0f};
  if (item_nodes[0] >= 0 && item_nodes[24] >= 0) {
    const int b0 = sd.find("Background_Locked", item_nodes[0]);
    const int b24 = sd.find("Background_Locked", item_nodes[24]);
    const auto r0 = sd.rect(b0 >= 0 ? b0 : item_nodes[0]), r24 = sd.rect(b24 >= 0 ? b24 : item_nodes[24]);
    if (r24[2] > r0[0] && r24[3] > r0[1]) grid_r = {r0[0], r0[1], r24[2], r24[3]};
  }
  const int dt_n = sd.find("TEXT_TITLE", sc.node("Description"));
  const int pt_n = sd.find("TEXT_TITLE", sc.node("Progress"));
  const float d_cy = (dt_n >= 0) ? (0.5f * (sd.rect(dt_n)[1] + sd.rect(dt_n)[3])) : 184.0f;
  const float p_cy = (pt_n >= 0) ? (0.5f * (sd.rect(pt_n)[1] + sd.rect(pt_n)[3])) : 488.0f;
  ui4hud::draw_skill_tree_panel_backers(out_ui, f.ox, f.oy, f.s, grid_r, d_cy, p_cy);

  const int drawn = sc.draw(out_ui, f);
  for (size_t i = 0; i < 25u; ++i) {
    if (item_nodes[i] >= 0) (void)ui4kit::emit_scene_hit(out_ui, sd, f, item_nodes[i], ui::kHitRow, int(i));
  }

  if (flow && flow->perk_confirm_open) {
    draw_perk_unlock_confirm_modal(out_ui, *flow, fw, fh);
  } else {
    std::vector<std::pair<std::string, std::string>> prompts;
    if (!cur_un && cur_adj && sp_avail >= std::max(1, cur.cost_sp)) prompts.push_back({"A", "Unlock Perk"});
    prompts.push_back({"B", "Back"});
    draw_fh2_help_bar(out_ui, fw, fh, prompts);
  }
  if (flow && flow->saving_toast_timer_s > 0.0) {
    draw_fh2_saving_spinner_toast(ctx.anim_time, float(std::min(1.0, flow->saving_toast_timer_s / 0.35)), fw, fh,
                                  out_ui);
  }
  return drawn > 0;
}

bool draw_fh2_skill_tree_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                               ui::List& out_ui) {
  return draw_fh2_retail_perks_grid(shell, ctx, nullptr, fw, fh, out_ui);
}

void bind_fh2_event_hub_slot(SceneScreen& sc, const SceneDraw& sd, int btn, size_t slot, const Fh2CareerEventRow& row,
                             bool is_sel, const Fh2RetailMenuContext& ctx) {
  sc.show(btn, 1.0f);
  sc.hide(child(sd, btn, "Guides"));
  sc.hide(child(sd, btn, "MessageCount"));
  sc.hide(child(sd, btn, "STATUS_LABEL_RIGHT"));
  if (const int hl = child(sd, btn, "Orange_HL"); hl >= 0) {
    if (is_sel) {
      sc.show(hl, 1.0f);
      sc.at(hl).tint = ui::rgba(255, 136, 14, 255);
      ui4kit::fit_tile_highlight(sc, sd, btn);
    } else {
      sc.hide(hl);
    }
  }
  const std::string cat_s = upper_utf8(row.category.empty() ? row.mode : row.category);
  const std::string title_s = upper_utf8(row.title);
  const std::string sub_s = upper_utf8(row.subtitle);
  if (const int timg = child(sd, btn, "TicketImage"); timg >= 0) {
    sc.at(timg).texture = row.ticket_image_key.empty()
                              ? "T:UI4/Anthem/Pause_Progress_ShowcaseEvents"
                              : ("T:UI4/Anthem/EventTickets/FestivalRaces/466x236/" + row.ticket_image_key + "_466");
  }
  const int bt_node = child(sd, btn, "Button_Text");
  sc.text(bt_node, cat_s);
  if (bt_node >= 0 && slot > 0u) {
    const float bw = sd.measure(bt_node, cat_s);
    if (bw > 144.0f) sc.at(bt_node).scale *= std::clamp(144.0f / bw, 0.68f, 0.92f);
  }
  const int rc = child(sd, btn, "Races_Completed");
  const bool stage_progress = rc >= 0 && row.stage_count > 0;
  const std::string completed = std::to_string(row.completed ? row.stage_count : row.stages_completed);
  const int number = child(sd, rc, "Races_Completed_Number_Text");
  if (const int rd = child(sd, btn, "RaceDetails"); rd >= 0) {
    sc.text(child(sd, rd, "Race_Title_01_Text"), title_s);
    const int subtitle = child(sd, rd, "Race_Title_02_Text");
    const float available = sd.at(number)[0] - sd.at(subtitle)[0] - sd.measure(number, completed);
    sc.text(subtitle, stage_progress && number >= 0 && available > 0.0f
                          ? clamp_text_width(sd, subtitle, sub_s, available)
                          : sub_s);
    sc.text(child(sd, rd, "Race_Details_Text"), upper_utf8(row.reward_text));
  }
  if (stage_progress) {
    sc.text(child(sd, rc, "Races_Title_Text"), loc_upper(ctx.loc, "Events", "IDS_Completed", "COMPLETED"));
    sc.text(number, completed);
    sc.text(child(sd, rc, "Race_Slash_Text"), "/");
    sc.text(child(sd, rc, "Races_Max_Number_Text"), std::to_string(row.stage_count));
  } else
    sc.hide(rc);
  if (const int d1 = child(sd, btn, "Desc_Text"); d1 >= 0) sc.text(d1, clamp_text_width(sd, d1, title_s, 152.0f));
  if (const int clg = child(sd, btn, "CLASS_LG"); clg >= 0) {
    sc.show(clg, 1.0f);
    const int pi_node = child_path(sd, clg, "Group/TEXT_PI");
    sc.text(pi_node, std::to_string(ctx.car_pi));
    if (pi_node >= 0) {
      sc.at(pi_node).dy += 34.0f;
      sc.at(pi_node).tint = ui::rgba(24, 26, 32, 255);
    }
    if (const int cls_m = child_path(sd, clg, "Group/CLASS"); cls_m >= 0) {
      sc.at(cls_m).texture = class_lg_texture(ctx.car_class);
    }
  }
  sc.hide(child(sd, btn, "Division_Text"));
  if (const int bstates = child(sd, btn, "ButtonStates"); bstates >= 0) {
    sc.hide(child(sd, bstates, "STATUS_LABEL"));
    const int bd = child(sd, bstates, "Desc_Text");
    sc.text(bd, clamp_text_width(sd, bd, title_s, 152.0f));
  }
}

bool draw_fh2_event_hub_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                              ui::List& out_ui) {
  const auto& rows = shell.fh2_career_events();
  const size_t n = rows.size();
  const size_t sel = (n == 0u) ? 0u : std::min(shell.event_cursor(), n - 1u);

  // Select mode-specific retail scene variant when available, falling back cleanly to Anth_EventHub.
  std::string scene_name = "Anth_EventHub";
  if (n > 0u) {
    const std::string m = lower_ascii(rows[sel].mode);
    if (m == "bucketlist" && carview::ui_scene("Anth_EventHub_BucketList") != nullptr) {
      scene_name = "Anth_EventHub_BucketList";
    } else if (m == "showcase" && carview::ui_scene("Anth_EventHub_Showcase") != nullptr) {
      scene_name = "Anth_EventHub_Showcase";
    } else if (m == "roadtrip" && carview::ui_scene("Anth_DestinationHub") != nullptr) {
      scene_name = "Anth_DestinationHub";
    } else if ((m == "final" || m == "finale") && carview::ui_scene("Anth_EventHub_HorizonFinal") != nullptr) {
      scene_name = "Anth_EventHub_HorizonFinal";
    }
  }
  SceneScreen sc(scene_name);
  if (!sc.ok() && scene_name != "Anth_EventHub") {
    sc = SceneScreen("Anth_EventHub");
  }
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;
  ui4_director_host().prepare_scene_overlay(out_ui, fw, fh, "fh2:" + scene_name, scene_name,
                                            shift::ui::BackdropOverlayKind::kOptions, int(sel), 0.70f);
  sc.show(sc.node("BG_Fade"), 0.50f);
  sc.hide(sc.node("Multiplayer_Timer"));
  sc.hide(sc.node("PopupTimeGroup"));
  sc.hide(sc.node("EndOfRaceCountdown"));
  sc.hide(sc.node("ScreenTitle"));

  std::array<int, 3> btn_nodes{-1, -1, -1};
  std::array<int, 3> btn_row_idx{-1, -1, -1};
  const int gm1 = child_path(sd, sc.node("Grid_Menu"), "Group/Grid_Menu_01");
  if (gm1 >= 0) {
    if (const int tt = child_path(sd, gm1, "TitleTape/Group"); tt >= 0) {
      sc.text(child(sd, tt, "TitleTapeText_Previous"), upper_utf8(ctx.hub_name));
      const int tt_cur = child(sd, tt, "TitleTapeText");
      const std::string ev_lbl = loc_upper(ctx.loc, "Events", "IDS_HorizonEvents", "HORIZON EVENTS");
      sc.text(tt_cur, ev_lbl);
      if (tt_cur >= 0) {
        const float w = sd.measure(tt_cur, ev_lbl);
        if (w > 186.0f) sc.at(tt_cur).scale *= std::clamp(186.0f / w, 0.72f, 0.94f);
      }
    }

    // Scrolling 3-tile window around shell.event_cursor() across shell.fh2_career_events().
    const size_t window_start = (n <= 3u) ? 0u : std::min(sel > 0u ? sel - 1u : 0u, n - 3u);
    const int grp = child(sd, gm1, "Group");

    for (size_t slot = 0; slot < 3u; ++slot) {
      const int btn = child(sd, grp, "Button_" + std::to_string(slot));
      if (btn < 0) continue;
      const size_t ridx = window_start + slot;
      if (ridx >= n) {
        sc.hide(btn);
        continue;
      }
      btn_nodes[slot] = btn;
      btn_row_idx[slot] = int(ridx);
      bind_fh2_event_hub_slot(sc, sd, btn, slot, rows[ridx], ridx == sel, ctx);
    }
  }

  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  const int drawn = sc.draw(out_ui, f);

  for (size_t slot = 0; slot < 3u; ++slot) {
    if (btn_nodes[slot] >= 0 && btn_row_idx[slot] >= 0) {
      (void)emit_node_hit(out_ui, sd, f, btn_nodes[slot], ui::kHitRow, btn_row_idx[slot]);
    }
  }

  draw_fh2_help_bar(out_ui, fw, fh,
                    {{"A", loc_upper(ctx.loc, "Events", "IDS_StartEvent", "START EVENT")},
                     {"B", loc_upper(ctx.loc, "HelpButtons", "IDS_Back", "BACK")}});
  return drawn > 0;
}

}  // namespace fh2ui
}  // namespace carview
