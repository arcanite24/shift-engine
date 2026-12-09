#include "titles/fh2/fh2_retail_ui_internal.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "game_hud.h"
#include "hud_scene.h"
#include "scene_screen.h"
#include "scene_timeline.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_freeroam_menus.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "traffic/roads.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
using shift::core::iends_with_ascii;
using shift::core::lower_ascii;
using namespace fh2ui;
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
                                const ShellFh2PerkEntry& cur_perk, bool unlocked, bool adj, int sp_avail) {
  if (const int desc = sc.node("Description"); desc >= 0) {
    sc.show(desc, 1.0f);
    const int dg = child(sd, desc, "Group");
    sc.text(child(sd, dg, "TEXT_TITLE"), upper_utf8(cur_perk.title));
    sc.hide(child(sd, dg, "TEXT_HEADER_DESCRIPTION"));
    const std::string clean_desc = format_fh2_perk_desc(cur_perk.title, cur_perk.desc);
    const int dnode = child(sd, dg, "TEXT_DESCRIPTION");
    sc.text(dnode, dnode >= 0 ? sc.wrap(dnode, clean_desc, 255.0f) : clean_desc);
    if (unlocked) {
      const int tp = child(sd, dg, "TEXT_PURCHASED");
      sc.text(tp, loc_upper(ctx.loc, "Perks", "IDS_Unlocked", "UNLOCKED"));
      if (tp >= 0) sc.at(tp).dx = 36.0f;
      sc.hide(child(sd, dg, "TEXT_LOCKED"));
      sc.hide(child(sd, dg, "Locked_Icon"));
    } else {
      const int tl = child(sd, dg, "TEXT_LOCKED");
      const int cost = std::max(1, cur_perk.cost_sp);
      const std::string cost_s = std::to_string(cost) + " " +
                                 (cost == 1 ? loc_upper(ctx.loc, "Perks", "IDS_SkillPoint", "SKILL POINT")
                                            : loc_upper(ctx.loc, "Perks", "IDS_SkillPoints", "SKILL POINTS")) +
                                 (adj ? "" : (" (" + loc_upper(ctx.loc, "Perks", "IDS_Locked", "LOCKED") + ")"));
      sc.text(tl, cost_s);
      if (tl >= 0) sc.at(tl).dx = 36.0f;
      sc.hide(child(sd, dg, "TEXT_PURCHASED"));
      sc.hide(child(sd, dg, "Locked_Icon"));
    }
    if (const int tb = child(sd, dg, "TitleBacker"); tb >= 0) {
      sc.show(tb, 0.94f);
      sc.at(tb).tint = ui::rgba(246, 134, 18, 255);
      sc.at(tb).dy = -245.0f;
    }
    if (const int db = child(sd, dg, "DescBacker"); db >= 0) {
      sc.show(db, 0.85f);
      sc.at(db).tint = ui::rgba(16, 20, 28, 255);
      sc.at(db).dy = -100.0f;
    }
  }
  if (const int prog = sc.node("Progress"); prog >= 0) {
    sc.show(prog, 1.0f);
    const int pg = child(sd, prog, "Group2");
    sc.text(child(sd, pg, "TEXT_TITLE"),
            loc_upper(ctx.loc, "Perks", "IDS_SkillPointsAvailable", "SKILL POINTS AVAILABLE") + ": " +
                std::to_string(sp_avail));
    if (const int tb = child(sd, pg, "TitleBacker"); tb >= 0) {
      sc.show(tb, 0.90f);
      sc.at(tb).tint = ui::rgba(24, 30, 42, 255);
      sc.at(tb).dy = 72.0f;
    }
    if (const int db = child(sd, pg, "DescBacker"); db >= 0) {
      sc.show(db, 0.82f);
      sc.at(db).tint = ui::rgba(14, 18, 26, 255);
      sc.at(db).dy = 128.0f;
    }
    sc.hide(child(sd, pg, "LineSeperator"));
  }
}

namespace {

static constexpr std::array<const char*, 25> kPerkIconKeys = {
    "T:UI4/Anthem/SkillTree/Icons_Large/Skill_Legend",
    "T:UI4/Anthem/SkillTree/Icons_Large/Challenger",
    "T:UI4/Anthem/SkillTree/Icons_Large/Et_Tu_Brute",
    "T:UI4/Anthem/SkillTree/Icons_Large/Discount_Parts",
    "T:UI4/Anthem/SkillTree/Icons_Large/Fast_Travel_Anywhere",
    "T:UI4/Anthem/SkillTree/Icons_Large/XP_Everywhere",
    "T:UI4/Anthem/SkillTree/Icons_Large/Bribe_Ride",
    "T:UI4/Anthem/SkillTree/Icons_Large/Bounty_Hunter",
    "T:UI4/Anthem/SkillTree/Icons_Large/Eagle_Eyes",
    "T:UI4/Anthem/SkillTree/Icons_Large/Bargain_Hunter",
    "T:UI4/Anthem/SkillTree/Icons_Large/Hard_Core",
    "T:UI4/Anthem/SkillTree/Icons_Large/Ghost_King",
    "T:UI4/Anthem/SkillTree/Icons_Large/Chameleon",
    "T:UI4/Anthem/SkillTree/Icons_Large/Profit_Share",
    "T:UI4/Anthem/SkillTree/Icons_Large/Drift_Star",
    "T:UI4/Anthem/SkillTree/Icons_Large/Hot_Lapper",
    "T:UI4/Anthem/SkillTree/Icons_Large/Skill_Shortcut",
    "T:UI4/Anthem/SkillTree/Icons_Large/Immune_System",
    "T:UI4/Anthem/SkillTree/Icons_Large/Show_Off",
    "T:UI4/Anthem/SkillTree/Icons_Large/Most_Wanted",
    "T:UI4/Anthem/SkillTree/Icons_Large/Clubbed_Up",
    "T:UI4/Anthem/SkillTree/Icons_Large/Its_a_Lottery",
    "T:UI4/Anthem/SkillTree/Icons_Large/Life_In_The_Fast_Lane",
    "T:UI4/Anthem/SkillTree/Icons_Large/Its_Not_Easy_Being_Clean",
    "T:UI4/Anthem/SkillTree/Icons_Large/Risk_Taker",
};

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

  sc.show(sc.node("BG_Fade"), 0.54f);
  if (const int tt = sc.node("TitleTape"); tt >= 0) {
    ui4kit::show_subtree_raised(sc, tt, 1.0f);
    const int grp = child(sd, tt, "Group");
    sc.hide(child(sd, grp, "TitleTapeText_Previous"));
    sc.text(child(sd, grp, "TitleTapeText"), loc_upper(ctx.loc, "Perks", "IDS_Perks", "PERKS"));
  }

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
    show_if("Background_Shadow", focused, 0.85f);
    const bool flashing = focused && flow && flow->perk_flash_timer_s > 0.0;
    show_if("Background_Flash", flashing,
            flashing ? float(std::clamp(flow->perk_flash_timer_s / 0.45, 0.0, 1.0)) : 0.0f);
    if (const int ic = sd.find("Icon", item); ic >= 0) {
      sc.show(ic, 1.0f);
      sc.at(ic).texture = kPerkIconKeys[i];
      sc.at(ic).tint = (un || adj) ? ui::rgba(26, 28, 32, 255) : ui::rgba(128, 130, 136, 170);
    }
  }

  ShellFh2PerkEntry cur{};
  if (sel < perks.size()) {
    cur = perks[sel];
  } else {
    cur.id = int(sel);
    cur.cost_sp = 1;
    cur.title = (sel == 12u) ? "CHAMELEON" : ((sel == 7u) ? "BOUNTY HUNTER" : ("PERK #" + std::to_string(sel + 1u)));
    cur.desc = (sel == 7u) ? "Festival Cars with Head to Head bounties can be seen on the mini-map"
                           : "Win 25% more Credits when you earn a new Wristband";
  }
  const bool cur_un = is_un(sel), cur_adj = is_adj(sel);
  bind_fh2_skill_tree_panels(sc, sd, ctx, cur, cur_un, cur_adj, sp_avail);
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));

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

void bind_fh2_event_hub_slot(SceneScreen& sc, const SceneDraw& sd, int btn, size_t slot, size_t ridx,
                             const Fh2CareerEventRow* row, bool is_sel, const Fh2RetailMenuContext& ctx) {
  sc.show(btn, 1.0f);
  sc.hide(child(sd, btn, "Guides"));
  sc.hide(child(sd, btn, "MessageCount"));
  sc.hide(child(sd, btn, "STATUS_LABEL_RIGHT"));
  if (const int hl = child(sd, btn, "Orange_HL"); hl >= 0) {
    if (is_sel) {
      sc.show(hl, 1.0f);
      sc.at(hl).tint = ui::rgba(255, 136, 14, 255);
    } else {
      sc.hide(hl);
    }
  }
  const std::string cat_s = row ? upper_utf8(row->category.empty() ? row->mode : row->category)
                                : loc_upper(ctx.loc, "Events", "IDS_Championship", "CHAMPIONSHIP");
  const std::string title_s =
      row ? upper_utf8(row->title)
          : (upper_utf8(ctx.hub_name) + " " + loc_upper(ctx.loc, "Events", "IDS_Championship", "CHAMPIONSHIP"));
  const std::string sub_s =
      row ? upper_utf8(row->subtitle) : loc_upper(ctx.loc, "Events", "IDS_SeriesDesc", "4-EVENT HORIZON SERIES");
  const std::string rew_s = (row && !row->reward_text.empty())
                                ? upper_utf8(row->reward_text)
                                : loc_upper(ctx.loc, "Events", "IDS_SouthernEurope", "SOUTHERN EUROPE");
  if (const int timg = child(sd, btn, "TicketImage"); timg >= 0) {
    char bg_buf[96];
    std::snprintf(bg_buf, sizeof(bg_buf), "T:UI4/Anthem/LoadingImages_1280x720/Loading_%02d_1280x720",
                  int((ridx % 20u) + 1u));
    sc.at(timg).texture = bg_buf;
  }
  const int bt_node = child(sd, btn, "Button_Text");
  sc.text(bt_node, cat_s);
  if (bt_node >= 0 && slot > 0u) {
    const float bw = sd.measure(bt_node, cat_s);
    if (bw > 144.0f) sc.at(bt_node).scale *= std::clamp(144.0f / bw, 0.68f, 0.92f);
  }
  if (const int rd = child(sd, btn, "RaceDetails"); rd >= 0) {
    sc.text(child(sd, rd, "Race_Title_01_Text"), title_s);
    sc.text(child(sd, rd, "Race_Title_02_Text"), sub_s);
    sc.text(child(sd, rd, "Race_Details_Text"), rew_s);
  }
  if (const int rc = child(sd, btn, "Races_Completed"); rc >= 0) {
    sc.text(child(sd, rc, "Races_Title_Text"), loc_upper(ctx.loc, "Events", "IDS_Completed", "COMPLETED"));
    sc.text(child(sd, rc, "Races_Completed_Number_Text"), std::to_string(ctx.championships_won));
    sc.text(child(sd, rc, "Race_Slash_Text"), "/");
    sc.text(child(sd, rc, "Races_Max_Number_Text"), std::to_string(std::max(1, ctx.championships_total)));
  }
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
      const bool has_row = (ridx < n);
      if (n > 0u && !has_row) {
        sc.hide(btn);
        continue;
      }
      btn_nodes[slot] = btn;
      btn_row_idx[slot] = has_row ? int(ridx) : int(slot);
      const bool is_sel = has_row ? (ridx == sel) : (slot == 0u);
      bind_fh2_event_hub_slot(sc, sd, btn, slot, ridx, has_row ? &rows[ridx] : nullptr, is_sel, ctx);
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
