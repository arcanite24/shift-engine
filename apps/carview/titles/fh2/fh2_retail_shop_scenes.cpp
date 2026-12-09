#include "titles/fh2/fh2_retail_ui_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "scene_screen.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_garage_flow.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "ui/ui4_hud_widgets.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
using shift::core::iends_with_ascii;
using shift::core::lower_ascii;
using namespace fh2ui;
namespace fh2ui {

namespace {

void bind_527_stats(SceneScreen& sc, const SceneDraw& sd, const MultiGameShell& shell,
                    const Fh2RetailMenuContext& ctx) {
  const ShellCarEntry* car = shell.active_car();
  const std::string ccls = car ? car->class_letter : ctx.car_class;
  const int cpi = car ? car->current_pi : ctx.car_pi;
  const std::array<float, 5> stats = car ? car->stats_0_10 : std::array<float, 5>{7.2f, 6.8f, 7.6f, 7.1f, 6.9f};
  const int cs = sc.node("CAR_STATS");
  if (cs < 0) return;
  ui4kit::show_subtree_raised(sc, cs, 1.0f);
  if (const int clg = sd.find("CLASS_LG", cs); clg >= 0) {
    sc.text(sd.find("TEXT_PI", clg), std::to_string(cpi));
    if (const int cln = sd.find("CLASS", clg); cln >= 0) sc.at(cln).texture = class_lg_texture(ccls);
  }
  static constexpr std::array<const char*, 5> kNames = {"SPEED", "HANDLING", "ACCELERATION", "LAUNCH", "BRAKING"};
  for (int i = 0; i < 5; ++i) {
    const std::string bn =
        (i == 0) ? "UPG_STATS_PERFORMANCE_BARS" : ("UPG_STATS_PERFORMANCE_BARS" + std::to_string(i + 1));
    const int row = sd.find(bn, cs);
    if (row < 0) continue;
    const float v = std::clamp(stats[size_t(i)], 0.0f, 10.0f);
    char vb[16];
    std::snprintf(vb, sizeof(vb), "%.1f", v);
    sc.text(sd.find("TEXT_NAME", row), kNames[size_t(i)]);
    sc.text(sd.find("TEXT_VALUE", row), vb);
    if (const int fill = sd.find("StatBarFill", row); fill >= 0) {
      const auto fr = sd.rect(fill);
      sc.at(fill).visible_width = std::max(1.0f, std::max(40.0f, fr[2] - fr[0]) * (v * 0.1f));
    }
  }
}

void bind_527_title_and_desc(SceneScreen& sc, const SceneDraw& sd, const std::string& prev_t, const std::string& main_t,
                             const std::string& desc_title, const std::string& desc_body) {
  if (const int tt = sc.node("TitleTape"); tt >= 0) {
    ui4kit::show_subtree_raised(sc, tt, 1.0f);
    const int g = child(sd, tt, "Group");
    const int p = child(sd, g, "TitleTapeText_Previous");
    const int m = child(sd, g, "TitleTapeText");
    if (prev_t.empty()) {
      sc.hide(p);
      sc.text(m, main_t);
      if (p >= 0 && m >= 0) sc.at(m).dx = sd.at(p)[0] - sd.at(m)[0];
    } else {
      sc.show(p, 1.0f);
      sc.text(p, prev_t);
      sc.show(m, 1.0f);
      sc.text(m, main_t);
      if (p >= 0 && m >= 0) sc.at(m).dx = (sd.at(p)[0] + sd.measure(p, prev_t) + 8.0f) - sd.at(m)[0];
    }
  }
  if (const int gd = sc.node("Group_DESCRIPTION"); gd >= 0) {
    ui4kit::show_subtree_raised(sc, gd, 1.0f);
    sc.text(sd.find("Text_DESCRIPTION_TITLE", gd), desc_title);
    const int dn = sd.find("Text_DESCRIPTION", gd);
    sc.text(dn, dn >= 0 ? sc.wrap(dn, desc_body, 290.0f) : desc_body);
  }
}

std::string format_upgrade_row_desc(const MultiGameShell& shell, size_t cat, int tier, int64_t fb_base) {
  static constexpr std::array<const char*, 4> kTiers = {"STOCK", "STREET", "SPORT", "RACE"};
  int max_lv = 0;
  int64_t next_cost = fb_base * int64_t(tier + 1);
  std::string next_lbl;
  for (const auto& o : shell.available_upgrades_for_category(static_cast<UpgradeCategory>(cat))) {
    max_lv = std::max(max_lv, o.level);
    if (o.level == tier + 1) next_cost = int64_t(o.cost_cr), next_lbl = o.label;
  }
  const std::string pfx = std::string("Tier: ") + kTiers[size_t(std::clamp(tier, 0, 3))];
  if (tier >= (max_lv > 0 ? max_lv : 3)) return pfx + " (MAXED)";
  return pfx + "  |  " + (next_lbl.empty() ? "Next: " : (next_lbl + ": ")) + format_credits(next_cost) + " CR";
}

}  // namespace

bool draw_fh2_upgrade_tuning_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                                   ui::List& out_ui) {
  SceneScreen sc("527_C_UPG_UPGRADES");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;

  const int tab = std::clamp(shell.upgrade_tab(), 0, 1);
  struct ItemDesc {
    std::string title;
    std::string desc;
    bool installed = false;
  };
  std::vector<ItemDesc> items;
  size_t sel = 0u;
  if (tab == 0) {
    static constexpr std::array<const char*, 8> kIds = {"IDS_Upg_Engine", "IDS_Upg_Exhaust",    "IDS_Upg_Turbo",
                                                        "IDS_Upg_Brakes", "IDS_Upg_Suspension", "IDS_Upg_Tyres",
                                                        "IDS_Upg_Weight", "IDS_Upg_Aero"};
    static constexpr std::array<const char*, 8> kFbs = {"ENGINE",     "EXHAUST", "TURBO",  "BRAKES",
                                                        "SUSPENSION", "TYRES",   "WEIGHT", "AERO"};
    static constexpr std::array<int64_t, 8> kCosts = {4500, 2200, 6000, 2800, 3200, 4000, 3500, 3000};
    sel = std::min<size_t>(7u, shell.upgrade_cursor());
    for (size_t i = 0; i < 8u; ++i) {
      const int tier = std::clamp(shell.upgrade_tier(i), 0, 3);
      items.push_back({loc_upper(ctx.loc, "Upgrades", kIds[i], kFbs[i]),
                       format_upgrade_row_desc(shell, i, tier, kCosts[i]), tier > 0});
    }
  } else {
    const auto& t = shell.tuning();
    sel = std::min<size_t>(6u, shell.tuning_cursor());
    auto fmt = [](const char* fstr, double v) {
      char buf[32];
      std::snprintf(buf, sizeof(buf), fstr, v);
      return std::string(buf);
    };
    items = {
        {loc_upper(ctx.loc, "Tuning", "IDS_TyrePsiFront", "TYRE PSI FRONT"), fmt("%.1f PSI", t.tyre_psi_front)},
        {loc_upper(ctx.loc, "Tuning", "IDS_TyrePsiRear", "TYRE PSI REAR"), fmt("%.1f PSI", t.tyre_psi_rear)},
        {loc_upper(ctx.loc, "Tuning", "IDS_FinalDrive", "FINAL DRIVE"), fmt("%.2f", t.final_drive)},
        {loc_upper(ctx.loc, "Tuning", "IDS_AeroFront", "AERO FRONT"), fmt("%.0f N", t.downforce_front_n)},
        {loc_upper(ctx.loc, "Tuning", "IDS_AeroRear", "AERO REAR"), fmt("%.0f N", t.downforce_rear_n)},
        {loc_upper(ctx.loc, "Tuning", "IDS_BrakeBalance", "BRAKE BALANCE"),
         fmt("%.0f%%", t.brake_balance_front * 100.0)},
        {loc_upper(ctx.loc, "Tuning", "IDS_DiffAccel", "DIFF ACCEL"), fmt("%.0f%%", t.diff_accel_rear * 100.0)},
    };
  }

  sc.hide(sc.node("Group_DYNOGRAPH"));
  sc.hide(sc.node("Group_PART"));
  const std::string hdr = tab == 0 ? loc_upper(ctx.loc, "ScreenTitles", "IDS_Upgrades", "UPGRADES")
                                   : loc_upper(ctx.loc, "Upgrades", "IDS_Tuning", "TUNING");
  bind_527_title_and_desc(sc, sd, "GARAGE /", hdr, items[sel].title, items[sel].desc);
  bind_527_stats(sc, sd, shell, ctx);

  std::vector<std::pair<int, int>> item_hits;
  const size_t win = (items.size() <= 4u) ? 0u : std::min(sel > 1u ? sel - 1u : 0u, items.size() - 4u);
  for (size_t slot = 0; slot < 8u; ++slot) {
    const int n = sc.node("PARTS_LIST_ITEM" + std::to_string(slot + 1u));
    if (n < 0) continue;
    const size_t idx = win + slot;
    if (idx >= items.size()) {
      sc.hide(n);
      continue;
    }
    ui4kit::show_subtree_raised(sc, n, 1.0f);
    const bool focused = (idx == sel);
    sc.text(sd.find("Text_TITLE_MAIN", n), items[idx].title);
    if (const int hl = sd.find("HL_Orange", n); hl >= 0) {
      if (focused)
        sc.show(hl, 1.0f), sc.at(hl).tint = ui::rgba(242, 82, 29, 255);
      else
        sc.hide(hl);
    }
    sc.hide(sd.find("LOCK", n));
    if (const int inst = sd.find("INSTALLED", n); inst >= 0) items[idx].installed ? sc.show(inst, 1.0f) : sc.hide(inst);
    sc.hide(sd.find("OWNED", n));
    item_hits.push_back({n, int(idx)});
  }

  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  const int drawn = sc.draw(out_ui, f);
  for (const auto& [node, idx] : item_hits) (void)ui4kit::emit_scene_hit(out_ui, sd, f, node, ui::kHitRow, idx);

  draw_fh2_help_bar(out_ui, fw, fh,
                    {{"A", tab == 0 ? loc_upper(ctx.loc, "HelpButtons", "IDS_Install", "INSTALL")
                                    : loc_upper(ctx.loc, "Upgrades", "IDS_ApplySave", "SAVE TUNE")},
                     {"LB", loc_upper(ctx.loc, "Common", "IDS_PrevTab", "PREV TAB")},
                     {"RB", loc_upper(ctx.loc, "Common", "IDS_NextTab", "NEXT TAB")},
                     {"B", loc_upper(ctx.loc, "HelpButtons", "IDS_Back", "BACK")}});
  return drawn > 0;
}

bool draw_fh2_paint_livery_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                                 ui::List& out_ui) {
  SceneScreen sc("PaintHub");
  if (!sc.ok()) sc = SceneScreen("707_PAINT_CAR");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  const int tab = std::clamp(shell.livery_tab(), 0, 2);

  static constexpr std::array<const char*, 5> kFinishes = {"MANUFACTURER", "METALLIC", "MATTE", "PEARL", "TWO-TONE"};
  static constexpr std::array<const char*, 10> kSwatches = {
      "ROSSO CORSA",  "RACING BLUE",  "PAPAYA ORANGE", "PEARL WHITE",   "RACING YELLOW",
      "RACING GREEN", "CARBON MATTE", "GULF BLUE",     "LIQUID SILVER", "MIDNIGHT VIOLET",
  };
  static constexpr std::array<const char*, 4> kPresets = {"MOTORSPORT", "HORIZON", "GULF", "CLEAN STOCK"};
  static constexpr std::array<const char*, 8> kShapes = {
      "RACING STRIPE", "CHEVRON", "NUMBER PLATE", "STAR", "FLAME SWOOSH", "CIRCLE RING", "MOTORSPORT BAND", "CHECKER",
  };

  ui4kit::GridMenuConfig cfg{};
  cfg.title_prefix = "GARAGE /";
  cfg.title_main = loc_upper(ctx.loc, "Workshop", "IDS_Paint", "PAINT & LIVERY");
  cfg.bg_fade_alpha = 0.22f;
  constexpr uint32_t kBg = ui::rgba(250, 251, 253, 255);
  constexpr uint32_t kInk = ui::rgba(20, 22, 26, 255);
  constexpr uint32_t kSub = ui::rgba(60, 66, 76, 240);
  if (tab == 0) {
    cfg.selected_tile = int(std::min<size_t>(2u, shell.livery_paint_row()));
    cfg.tiles = {
        {loc_upper(ctx.loc, "Paint", "IDS_Finish", "PAINT FINISH"), kFinishes[shell.livery_finish_style() % 5u], "",
         kBg, kInk, kSub, 170.0f, false, 0},
        {loc_upper(ctx.loc, "Paint", "IDS_Swatch", "BODY COLOR"), kSwatches[shell.livery_paint_swatch() % 10u], "", kBg,
         kInk, kSub, 170.0f, false, 1},
        {loc_upper(ctx.loc, "Paint", "IDS_Preset", "LIVERY PRESET"), kPresets[shell.livery_preset_idx() % 4u], "", kBg,
         kInk, kSub, 170.0f, false, 2},
    };
  } else if (tab == 1) {
    cfg.selected_tile = int(std::min<size_t>(2u, shell.livery_vinyl_row()));
    cfg.tiles = {
        {loc_upper(ctx.loc, "Paint", "IDS_VinylShape", "VINYL SHAPE"), kShapes[shell.livery_shape_index() % 8u], "",
         kBg, kInk, kSub, 170.0f, false, 0},
        {loc_upper(ctx.loc, "Paint", "IDS_Scale", "SCALE & POSITION"), "LEFT / RIGHT", "", kBg, kInk, kSub, 170.0f,
         false, 1},
        {loc_upper(ctx.loc, "Paint", "IDS_StampLayer", "STAMP VINYL LAYER"),
         std::to_string(shell.livery_layer_count()) + " LAYERS", "", kBg, kInk, kSub, 170.0f, false, 6},
    };
  } else {
    const auto& layers = shell.livery_document().layers;
    cfg.selected_tile = layers.empty() ? 0 : int(std::min<size_t>(2u, shell.livery_layer_cursor()));
    for (size_t i = 0; i < std::min<size_t>(3u, layers.size()); ++i) {
      cfg.tiles.push_back({"LAYER #" + std::to_string(i + 1u), kShapes[size_t(layers[i].shape) % 8u], "", kBg, kInk,
                           kSub, 170.0f, false, int(i)});
    }
    if (cfg.tiles.empty()) {
      cfg.tiles.push_back({loc_upper(ctx.loc, "Paint", "IDS_NoLayers", "NO VINYL LAYERS YET"), "SWITCH TO VINYLS TAB",
                           "", kBg, kInk, kSub, 170.0f, false, 0});
    }
  }

  std::vector<int> tile_nodes;
  (void)ui4kit::bind_retail_grid_menu(sc, cfg, &tile_nodes);
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  const int drawn = sc.draw(out_ui, f);
  ui4kit::emit_grid_menu_hits(out_ui, sd, f, tile_nodes, cfg.tiles);
  draw_fh2_help_bar(out_ui, fw, fh,
                    {{"A", loc_upper(ctx.loc, "HelpButtons", "IDS_Apply", "APPLY")},
                     {"LB", loc_upper(ctx.loc, "Common", "IDS_PrevTab", "PREV TAB")},
                     {"RB", loc_upper(ctx.loc, "Common", "IDS_NextTab", "NEXT TAB")},
                     {"B", loc_upper(ctx.loc, "HelpButtons", "IDS_Back", "BACK")}});
  return drawn > 0;
}

bool draw_fh2_wheelspin_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                              ui::List& out_ui) {
  SceneScreen sc("H_CAR_TOMBOLA");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;

  const int pending = std::max(ctx.pending_wheelspins, shell.context().fh2_pending_wheelspins);
  const std::string last_prize =
      !ctx.last_wheelspin_label.empty() ? ctx.last_wheelspin_label : shell.context().fh2_last_wheelspin_label;
  static constexpr std::array<const char*, 7> kReel = {
      "25,000 CR", "50,000 CR", "100,000 CR", "250,000 CR", "SUPERCAR PRIZE", "75,000 CR", "150,000 CR",
  };
  const std::string prize_s =
      !last_prize.empty() ? upper_utf8(last_prize) : kReel[size_t(std::floor(std::max(0.0, ctx.anim_time) * 1.4)) % 7u];

  sc.hide(sc.node("Timer"));
  sc.hide(sc.node("NotificationVisibilityHelper"));
  if (const int tit = sc.node("Title"); tit >= 0) {
    ui4kit::show_subtree_raised(sc, tit, 1.0f);
    sc.text(sd.find("TEXT_TITLE", tit), loc_upper(ctx.loc, "Wheelspin", "IDS_HorizonWheelspin", "HORIZON WHEELSPIN"));
  }
  if (const int pg = sc.node("PrizeGroup"); pg >= 0) {
    ui4kit::show_subtree_raised(sc, pg, 1.0f);
    sc.text(sd.find("TEXT_CASH_PRIZE", pg), prize_s);
  }
  if (const int db = sc.node("DescriptionBox"); db >= 0) {
    ui4kit::show_subtree_raised(sc, db, 1.0f);
    sc.text(sd.find("TEXT_CAR_NAME", db), prize_s);
    sc.text(sd.find("TEXT_RETAIL_VALUE", db),
            loc_upper(ctx.loc, "Wheelspin", "IDS_PendingWheelspins", "SPINS REMAINING"));
    sc.text(sd.find("TEXT_CAR_VALUE", db), std::to_string(std::max(0, pending)));
    sc.text(sd.find("TEXT_CAR_DETAIL", db),
            pending > 0 ? "Press A to spin the Horizon Wheelspin!" : "Earn Driver Levels to unlock more Wheelspins.");
  }
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  const int drawn = sc.draw(out_ui, f);
  out_ui.add_hit(0.0f, 0.0f, fw, fh, ui::kHitConfirm, 0);
  draw_fh2_help_bar(out_ui, fw, fh,
                    {{"A", loc_upper(ctx.loc, "Wheelspin", "IDS_Spin", "SPIN")},
                     {"B", loc_upper(ctx.loc, "HelpButtons", "IDS_Back", "BACK")}});
  return drawn > 0;
}

void draw_fh2_auto_upgrade_classes_scene(const Fh2RetailMenuContext& ctx, const Fh2GarageFlowState& gf, float fw,
                                         float fh, ui::List& out_ui) {
  SceneScreen sc("568_C_UPG_WIZ_SEARCH");
  if (!sc.ok()) return;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;

  struct ClsDef {
    const char *cls, *title, *tex, *desc;
    int top_pi;
  };
  static constexpr std::array<ClsDef, 5> kCls = {{
      {"D", "D CLASS", "T:UI4/Anthem/Upgrade_Class_Images/Cars_ClassD_193x118",
       "Standard production class. Affordable passenger cars and classic cars.", 500},
      {"C", "C CLASS", "T:UI4/Anthem/Upgrade_Class_Images/Cars_ClassC_193x118",
       "Sport compacts and classic muscle upgraded for brisk acceleration and sharper grip.", 600},
      {"B", "B CLASS", "T:UI4/Anthem/Upgrade_Class_Images/Cars_ClassB_193x118",
       "Balanced performance sports cars with upgraded suspension, tires, and mid-range power.", 700},
      {"A", "A CLASS", "T:UI4/Anthem/Upgrade_Class_Images/Cars_ClassA_193x118",
       "High-performance coupes and track-bred machines built for Horizon championships.", 800},
      {"S1", "S1 CLASS", "T:UI4/Anthem/Upgrade_Class_Images/Cars_ClassS1_193x118",
       "Supercar class delivering extreme grip, aero downforce, and blistering acceleration.", 900},
  }};
  const int cur = std::clamp(gf.auto_class_cursor, 0, 4);
  sc.hide(sc.node("REQUIRED_BY_CODE"));
  bind_527_title_and_desc(sc, sd, "UPGRADES /", "AUTO UPGRADE", kCls[size_t(cur)].title, kCls[size_t(cur)].desc);

  const int clist = sc.node("CLASS_LIST");
  for (int i = 0; i < 14; ++i) {
    const std::string nm = (i == 0) ? "CLASS_UPGRADE_LIST_ITEM" : ("CLASS_UPGRADE_LIST_ITEM" + std::to_string(i + 1));
    const int item = (clist >= 0) ? child(sd, clist, nm) : sc.node(nm);
    if (item < 0) continue;
    if (i >= 5) {
      sc.hide(item);
      continue;
    }
    ui4kit::show_subtree_raised(sc, item, 1.0f);
    const bool sel = (i == cur);
    if (const int img = sd.find("Upgrade_Image_Cars1", item); img >= 0) sc.at(img).texture = kCls[size_t(i)].tex;
    if (const int csm = sd.find("CLASS_SM", item); csm >= 0) {
      sc.text(sd.find("TEXT_PI", csm), std::to_string(kCls[size_t(i)].top_pi));
      if (const int cln = sd.find("CLASS_A", csm); cln >= 0) sc.at(cln).texture = class_sm_texture(kCls[size_t(i)].cls);
    }
    if (const int hl = sd.find("HL_Orange", item); hl >= 0) {
      if (sel) {
        sc.show(hl, 1.0f);
        sc.at(hl).tint = ui::rgba(242, 82, 29, 255);
      } else {
        sc.hide(hl);
      }
    }
    if (const int sh = sd.find("Shadow", item); sh >= 0) sc.show(sh, sel ? 0.85f : 0.40f);
  }
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  (void)sc.draw(out_ui, f);
  draw_fh2_help_bar(out_ui, fw, fh, {{"A", "Search"}, {"B", "Back"}});
}

void draw_fh2_auto_upgrade_buy_modal_scene(const Fh2RetailMenuContext& ctx, const Fh2GarageFlowState& gf, float fw,
                                           float fh, ui::List& out_ui) {
  const auto& p = gf.auto_preview;
  draw_fh2_garage_top_bar(ctx, fw, fh, out_ui);
  char lg_prev[24], lg_new[24];
  std::snprintf(lg_prev, sizeof(lg_prev), "%.3f", double(p.prev_lat_g));
  std::snprintf(lg_new, sizeof(lg_new), "%.3f", double(p.new_lat_g));
  ui4hud::InstallUpgradesModalSpec spec{};
  spec.title = "BUY AND INSTALL";
  spec.price_text = format_credits(p.cost_cr) + " Cr";
  spec.message = "Are you sure you want to buy and install all parts found for " + spec.price_text + "?";
  spec.prev_weight = format_credits(p.prev_weight_kg) + " kg";
  spec.new_weight = format_credits(p.new_weight_kg) + " kg";
  spec.prev_power = std::to_string(p.prev_power_kw) + " KW";
  spec.new_power = std::to_string(p.new_power_kw) + " KW";
  spec.prev_lat_g = lg_prev;
  spec.new_lat_g = lg_new;
  spec.prev_pi = p.prev_pi;
  spec.new_pi = p.new_pi;
  spec.prev_class_tex = class_sm_texture(p.prev_class);
  spec.new_class_tex = class_sm_texture(p.new_class);
  spec.credits_text = format_credits(ctx.credits) + " Cr";
  spec.buy_button_text = "BUY  " + spec.price_text;
  spec.prompts = {{"A", "Yes"}, {"B", "No"}};
  spec.loc = ctx.loc;
  (void)ui4hud::draw_install_upgrades_modal(out_ui, spec, fw, fh, 1.0f / 60.0f);
}

void draw_fh2_custom_upgrade_cats_scene(const Fh2RetailMenuContext& ctx, const Fh2GarageFlowState& gf, float fw,
                                        float fh, ui::List& out_ui) {
  SceneScreen sc("527_C_UPG_UPGRADES");
  if (!sc.ok()) return;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;

  struct CatDef {
    const char *name, *tex, *desc;
  };
  static constexpr std::array<CatDef, 6> kCats = {{
      {"Aero and Appearance", "T:UI4/Upgrades/Aero_Appearance/aero_appearance_LG_Icon",
       "Weight and aerodynamic upgrades improve acceleration, speed, and cornering downforce."},
      {"Tires and Rims", "T:UI4/Upgrades/Tires_Rims/tires_rims_LG_Icon",
       "Upgrade tire compound, width, and rims for sharper lateral grip and braking."},
      {"Engine", "T:UI4/Upgrades/Engine_Power/engine_power_LG_Icon",
       "Increase peak horsepower and torque with intake, camshafts, and exhaust."},
      {"Platform and Handling", "T:UI4/Upgrades/Platform_Handling/platform_handling_LG_Icon",
       "Upgraded brakes, springs, ARBs, and weight reduction sharpen chassis response."},
      {"Drivetrain", "T:UI4/Upgrades/Drivetrain/drivetrain_LG_Icon",
       "Race clutch, transmission, and diff deliver power cleanly to the road."},
      {"Conversion", "T:UI4/Upgrades/Conversion/conversion_LG_Icon",
       "Engine swaps, drivetrain conversions, and aspiration transform your build."},
  }};
  const int cur = std::clamp(gf.custom_cat_cursor, 0, 5);
  sc.hide(sc.node("Group_DYNOGRAPH"));
  sc.hide(sc.node("Group_PART"));
  sc.hide(sc.node("Group_STATS"));
  bind_527_title_and_desc(sc, sd, "UPGRADES /", "CUSTOM UPGRADE", kCats[size_t(cur)].name, kCats[size_t(cur)].desc);

  for (int i = 0; i < 8; ++i) {
    const int n = sc.node("PARTS_LIST_ITEM" + std::to_string(i + 1));
    if (n < 0) continue;
    if (i >= 6) {
      sc.hide(n);
      continue;
    }
    ui4kit::show_subtree_raised(sc, n, 1.0f);
    const bool sel = (i == cur);
    sc.text(sd.find("Text_TITLE_MAIN", n), kCats[size_t(i)].name);
    if (const int img = sd.find("Image", n); img >= 0) sc.at(img).texture = kCats[size_t(i)].tex;
    if (const int hl = sd.find("HL_Orange", n); hl >= 0) {
      if (sel)
        sc.show(hl, 1.0f), sc.at(hl).tint = ui::rgba(242, 82, 29, 255);
      else
        sc.hide(hl);
    }
    for (const char* k : {"LOCK", "INSTALLED", "OWNED"}) sc.hide(sd.find(k, n));
  }
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  (void)sc.draw(out_ui, f);
  draw_fh2_help_bar(out_ui, fw, fh, {{"A", "Select"}, {"B", "Back"}, {"X", "Toggle View"}, {"START", "Setup Manager"}});
}

}  // namespace fh2ui
}  // namespace carview
