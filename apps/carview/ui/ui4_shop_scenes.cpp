#include "ui/ui4_retail_internal.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

#include "scene_screen.h"
#include "shift/core/string_utils.h"
#include "ui/ui4_director_host.h"
#include "ui/ui4_hud_widgets.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
namespace ui4retail {
namespace {

std::string shop_slot_key(const RetailMenuContext& ctx, std::string_view suffix) {
  return (ctx.title_id.empty() ? std::string("shared") : ctx.title_id) + ":" + std::string(suffix);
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
    ui4hud::fit_title_tape(sc, tt, main_t);
  }
  if (const int gd = sc.node("Group_DESCRIPTION"); gd >= 0) {
    ui4kit::show_subtree_raised(sc, gd, 1.0f);
    for (const char* h : {"top_pill", "PillClipOn01", "SubTitleBg", "SubTitleBg2", "ScreenTitleBg"})
      sc.hide(sd.find(h, gd));
    const int tm = sd.find("Text_TITLE_MAIN", gd);
    const int dt = sd.find("Text_DESCRIPTION_TITLE", gd);
    if (tm >= 0) {
      sc.text(tm, desc_title);
      sc.at(tm).tint = ui::rgba(255, 255, 255, 255);
      sc.hide(dt);
    } else {
      sc.text(dt, desc_title);
    }
    const int dn = sd.find("Text_DESCRIPTION", gd);
    sc.text(dn, dn >= 0 ? sc.wrap(dn, desc_body, 290.0f) : desc_body);
  }
}

}  // namespace

void draw_auto_upgrade_classes_scene(const RetailMenuContext& ctx, int auto_class_cursor, float fw, float fh,
                                     ui::List& out_ui) {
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
  const int cur = std::clamp(auto_class_cursor, 0, 4);
  const std::string skey = shop_slot_key(ctx, "568_C_UPG_WIZ_SEARCH");
  ui4_director_host().prepare_scene_overlay(out_ui, fw, fh, skey, "568_C_UPG_WIZ_SEARCH",
                                            shift::ui::BackdropOverlayKind::kOptions, cur, 0.72f);
  const float cls_pop = ui4motion::step_focus_pop(skey, cur, 1.0f / 60.0f);
  for (const char* h : {"REQUIRED_BY_CODE", "Group_BG", "HUDPanel01", "PAUSEMENU_WHTBOX"}) sc.hide(sc.node(h));
  bind_527_title_and_desc(sc, sd, "UPGRADES /", "AUTO UPGRADE", kCls[size_t(cur)].title, kCls[size_t(cur)].desc);

  const int clist = sc.node("CLASS_LIST");
  float list_dx = 0.0f;
  if (clist >= 0) {
    sc.show(clist, 1.0f);
    sc.hide(child(sd, clist, "Rectangle"));
    sc.hide(child(sd, clist, "HUDPanel01"));
    sc.show(sd.find("Group", clist), 1.0f);
    if (const int first = sd.find("CLASS_UPGRADE_LIST_ITEM", clist); first >= 0) {
      const int img0 = sd.find("Upgrade_Image_Cars1", first);
      const float x0 = (img0 >= 0) ? sd.rect(img0)[0] : sd.at(first)[0];
      if (x0 < 60.0f) sc.at(clist).dx = (list_dx = 80.0f - x0);
    }
  }
  std::array<int, 5> item_nodes{-1, -1, -1, -1, -1};
  for (int i = 0; i < 14; ++i) {
    const std::string nm = (i == 0) ? "CLASS_UPGRADE_LIST_ITEM" : ("CLASS_UPGRADE_LIST_ITEM" + std::to_string(i + 1));
    const int item = (clist >= 0) ? sd.find(nm, clist) : sc.node(nm);
    if (item < 0) continue;
    if (i >= 5) {
      sc.hide(item);
      continue;
    }
    item_nodes[size_t(i)] = item;
    ui4kit::show_subtree_raised(sc, item, 1.0f);
    const bool sel = (i == cur);
    if (sel) {
      sc.at(item).dy = -8.0f * cls_pop;
      sc.at(item).dz = -3.0f;
    }
    if (const int img = sd.find("Upgrade_Image_Cars1", item); img >= 0) {
      sc.show(img, 1.0f);
      sc.at(img).texture = kCls[size_t(i)].tex;
      sc.at(img).tint = ui::rgba(255, 255, 255, 255);
      sc.at(img).dz = -2.0f;
    }
    if (const int bg = sd.find("Rectangle", item); bg >= 0) sc.hide(bg);
    if (const int hl = sd.find("HL_Orange", item); hl >= 0) {
      if (sel) {
        sc.show(hl, 1.0f);
        sc.at(hl).tint = ui::rgba(242, 82, 29, 255);
        sc.at(hl).dz = -4.0f;
      } else {
        sc.hide(hl);
      }
    }
    if (const int sh = sd.find("Shadow", item); sh >= 0) sc.hide(sh);
  }
  bind_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  (void)sc.draw(out_ui, f);
  SceneFrame f_list = f;
  f_list.ox += list_dx * f.s;
  for (int i = 0; i < 5; ++i) {
    if (item_nodes[size_t(i)] >= 0)
      (void)ui4kit::emit_scene_hit(out_ui, sd, f_list, item_nodes[size_t(i)], ui::kHitRow, i);
  }
  draw_retail_help_bar(out_ui, fw, fh, {{"A", "Search"}, {"B", "Back"}});
}

void draw_auto_upgrade_buy_modal_scene(const RetailMenuContext& ctx, const RetailAutoUpgradePreview& preview, float fw,
                                       float fh, ui::List& out_ui) {
  if (ctx.callbacks && ctx.callbacks->draw_garage_top_bar) {
    ctx.callbacks->draw_garage_top_bar(ctx, fw, fh, out_ui);
  }
  char lg_prev[24], lg_new[24];
  std::snprintf(lg_prev, sizeof(lg_prev), "%.3f", double(preview.prev_lat_g));
  std::snprintf(lg_new, sizeof(lg_new), "%.3f", double(preview.new_lat_g));
  ui4hud::InstallUpgradesModalSpec spec{};
  spec.title = "BUY AND INSTALL";
  spec.price_text = format_credits(preview.cost_cr) + " Cr";
  spec.message = "Are you sure you want to buy and install all parts found for " + spec.price_text + "?";
  spec.prev_weight = format_credits(preview.prev_weight_kg) + " kg";
  spec.new_weight = format_credits(preview.new_weight_kg) + " kg";
  spec.prev_power = std::to_string(preview.prev_power_kw) + " KW";
  spec.new_power = std::to_string(preview.new_power_kw) + " KW";
  spec.prev_lat_g = lg_prev;
  spec.new_lat_g = lg_new;
  spec.prev_pi = preview.prev_pi;
  spec.new_pi = preview.new_pi;
  spec.prev_class_tex = class_sm_texture(preview.prev_class);
  spec.new_class_tex = class_sm_texture(preview.new_class);
  spec.credits_text = format_credits(ctx.credits) + " Cr";
  spec.buy_button_text = "BUY  " + spec.price_text;
  spec.prompts = {{"A", "Yes"}, {"B", "No"}};
  spec.loc = ctx.loc;
  (void)ui4hud::draw_install_upgrades_modal(out_ui, spec, fw, fh, 1.0f / 60.0f);
}

void draw_custom_upgrade_cats_scene(const RetailMenuContext& ctx, int custom_cat_cursor, float fw, float fh,
                                    ui::List& out_ui) {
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
  const int cur = std::clamp(custom_cat_cursor, 0, 5);
  const float cat_pop = ui4motion::step_focus_pop(shop_slot_key(ctx, "527_cat"), cur, 1.0f / 60.0f);
  ui4_director_host().prepare_scene_overlay(out_ui, fw, fh, shop_slot_key(ctx, "527_C_UPG_UPGRADES"),
                                            "527_C_UPG_UPGRADES", shift::ui::BackdropOverlayKind::kOptions, cur, 0.72f);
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
    if (sel) sc.at(n).dy = -8.0f * cat_pop, sc.at(n).dz = -3.0f;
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
  bind_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  (void)sc.draw(out_ui, f);
  draw_retail_help_bar(out_ui, fw, fh,
                       {{"A", "Select"}, {"B", "Back"}, {"X", "Toggle View"}, {"START", "Setup Manager"}});
}

}  // namespace ui4retail
}  // namespace carview
