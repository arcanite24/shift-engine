#include <algorithm>
#include <cstdio>

#include "shift/core/string_utils.h"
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

void bind_car_select_108_card(SceneScreen& sc, const SceneDraw& sd, const CarSelect108CardSpec& spec,
                              std::array<float, 4>* out_car_rect) {
  constexpr uint32_t kWhite = ui::rgba(255, 255, 255, 255);
  const int cs = sc.node("CAR_STATS");
  if (cs < 0) return;
  sc.show(cs, 1.0f);
  for (const char* h : {"CAR_RENTAL", "BUY_CAR", "BARNFIND_TEXT", "Infobar", "Pill02", "CatagoryBar1", "CatagoryBar2"})
    sc.hide(sd.find(h, cs));
  if (const int cn = sd.find("TEXT_CAR_NAME", cs); cn >= 0) {
    sc.show(sd.find("TitleBar", cs), 1.0f);
    sc.show(cn, 1.0f);
    sc.text(cn, spec.model_name);
    sc.at(cn).tint = kWhite;
  }
  if (const int info = sd.find("INFO", cs); info >= 0) {
    show_subtree_raised(sc, info, 1.0f);
    for (const char* th :
         {"FLAG", "CAR_LEVEL", "Tokens_Stacker", "Token_Icon_white", "TEXT_PRICE_TOKENS", "TEXT_PRICE_DISCOUNT"}) {
      sc.hide(sd.find(th, info));
    }
    sc.text(sd.find("TEXT_MANUFACTURER", info), spec.make_name);
    sc.text(sd.find("TEXT_YEAR", info), std::to_string(spec.year > 1900 ? spec.year : 1968));
    if (const int csm = sd.find("CLASS_SM", info); csm >= 0) {
      sc.hide(sd.find("CLASS_Gradient", csm));
      sc.text(sd.find("TEXT_PI", csm), std::to_string(spec.pi));
      int cln = sd.find("CLASS_A", csm);
      if (cln < 0) cln = sd.find("CLASS", csm);
      if (cln >= 0 && !spec.class_badge_tex.empty()) sc.at(cln).texture = spec.class_badge_tex;
    }
    const bool is_awd = shift::core::iequals_ascii(spec.drivetrain, "AWD");
    const bool is_fwd = shift::core::iequals_ascii(spec.drivetrain, "FWD");
    sc.text(sd.find("TEXT_DRIVETRAIN", info), is_awd ? "AWD" : (is_fwd ? "FWD" : "RWD"));
    if (const int dt = sd.find("DRIVETRAIN", info); dt >= 0) {
      sc.show(dt, 1.0f);
      sc.at(dt).texture = is_awd ? "T:UI4/Common/Drivetrain_AWD_Front"
                                 : (is_fwd ? "T:UI4/Common/Drivetrain_FWD_Front" : "T:UI4/Common/Drivetrain_RWD_Front");
      sc.at(dt).tint = kWhite;
    }
    if (const int lg = sd.find("LOGO", info); lg >= 0) {
      std::string make_tok = spec.make_name;
      std::replace(make_tok.begin(), make_tok.end(), ' ', '_');
      std::replace(make_tok.begin(), make_tok.end(), '-', '_');
      sc.at(lg).texture = "T:UI4/Logos/Manufacturer_Logos_LG/L_MAN_" + make_tok + "_Logo";
    }
    if (!spec.bucket_title.empty()) {
      sc.text(sd.find("TEXT_BUCKET_TITLE", info), spec.bucket_title);
      sc.text(sd.find("TEXT_BUCKET", info), spec.bucket_value);
    } else {
      sc.hide(sd.find("BUCKET", info));
    }
    if (const int pr = sd.find("PRICE", info); pr >= 0) {
      if (spec.show_price) {
        show_subtree_raised(sc, pr, 1.0f);
        sc.text(sd.find("TEXT_PRICE_TITLE", pr), "PRICE");
        sc.text(sd.find("TEXT_PRICE_CREDITS", pr), spec.price_text);
        for (const char* th : {"Tokens_Stacker", "Token_Icon_white", "TEXT_PRICE_TOKENS", "TEXT_PRICE_DISCOUNT"})
          sc.hide(sd.find(th, pr));
      } else {
        sc.hide(pr);
      }
    }
  }
  static constexpr std::array<const char*, 5> kStatNames = {"SPEED", "HANDLING", "ACCELERATION", "LAUNCH", "BRAKING"};
  if (const int st = sd.find("STATS", cs); st >= 0) {
    show_subtree_raised(sc, st, 1.0f);
    for (int i = 0; i < 5; ++i) {
      const std::string bname =
          (i == 0) ? "CAR_STATS_PERFORMANCE_BARS" : ("CAR_STATS_PERFORMANCE_BARS" + std::to_string(i + 1));
      const int row = sd.find(bname, st);
      if (row < 0) continue;
      const float val = std::clamp(spec.stats_0_10[size_t(i)], 0.0f, 10.0f);
      char vbuf[16];
      std::snprintf(vbuf, sizeof(vbuf), "%.1f", val);
      const int tn = sd.find("TEXT_NAME", row);
      sc.text(tn, kStatNames[size_t(i)]);
      sc.text(sd.find("TEXT_VALUE", row), vbuf);
      const int bar = sd.find("Bar", row);
      if (bar >= 0) show_subtree_raised(sc, bar, 1.0f);
      sc.hide(sd.find("Rectangle_Back", row));
      const int emp = sd.find("StatBarEmpty", row);
      const int fill = sd.find("StatBarFill", row);
      if (bar >= 0 && tn >= 0 && emp >= 0) {
        const float dx = sd.at(tn)[0] - sd.rect(emp)[0];
        if (std::abs(dx) > 4.0f) sc.at(bar).dx = dx;
      }
      if (emp >= 0) {
        const auto er = sd.rect(emp);
        sc.show(emp, 0.45f);
        sc.at(emp).tint = ui::rgba(140, 148, 162, 255);
        sc.at(emp).visible_width = (er[2] - er[0] > 20.0f) ? (er[2] - er[0]) : 170.0f;
      }
      if (fill >= 0) {
        const auto fr = sd.rect(fill);
        const float full_w = (fr[2] - fr[0] > 20.0f) ? (fr[2] - fr[0]) : 170.0f;
        sc.show(fill, 1.0f);
        sc.at(fill).tint = kWhite;
        sc.at(fill).dz = -1.0f;
        sc.at(fill).visible_width = std::max(2.0f, full_w * (val * 0.1f));
      }
    }
  }
  if (const int ct = sd.find("Car_Thumb_", cs); ct >= 0) {
    if (out_car_rect) *out_car_rect = sd.rect(ct);
    if (spec.hide_car_thumb) sc.hide(ct);
  }
}

bool draw_post_race_credits_breakdown(ui::List& out_ui, const PostRaceCreditsSpec& spec, float fw, float fh) {
  SceneScreen sc("H_POST_RACE_CREDITS_BREAKDOWN");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;

  // Full-viewport dim scrim so awards stay legible over any road/sky finish pose on any aspect ratio.
  out_ui.rect(0.0f, 0.0f, fw, fh, ui::rgba(10, 14, 20, 152));
  sc.hide(sc.node("ButtonBar"));

  const int rh = sc.node("RotationHelper");
  if (rh >= 0) sc.show(rh, 1.0f);
  if (const int st = sc.node("ScreenTitle"); st >= 0) {
    show_subtree_raised(sc, st, 1.0f);
    const int tt = find_child(sd, st, "TEXT_TITLE");
    bind_fitted_text(sc, tt, spec.title, 760.0f, ui::rgba(255, 255, 255, 255), 0.52f);
    if (const int rect = find_child(sd, st, "Rectangle"); rect >= 0) {
      sc.show(rect, 0.90f);
      sc.at(rect).tint = ui::rgba(14, 18, 26, 255);
    }
  }
  if (const int bd = sc.node("Breakdown"); bd >= 0) {
    sc.show(bd, 1.0f);
    for (int i = 0; i < 5; ++i) {
      const int item = find_child(sd, bd, "Item" + std::to_string(i + 1));
      if (item < 0) continue;
      if (size_t(i) >= spec.rows.size() || i >= 3) {
        sc.hide(item);
        continue;
      }
      show_subtree_raised(sc, item, 1.0f);
      const auto& row = spec.rows[size_t(i)];
      sc.text(find_child(sd, item, "TEXT_LABEL"), row.label);
      if (row.bonus.empty()) {
        sc.hide(find_child(sd, item, "TEXT_BONUS"));
      } else {
        sc.text(find_child(sd, item, "TEXT_BONUS"), row.bonus);
      }
      const int tv = find_child(sd, item, "TEXT_VALUE");
      sc.text(tv, row.value);
      const int ci = find_child(sd, item, "CreditIcon");
      if (!row.show_credit_icon) {
        sc.hide(ci);
      } else if (ci >= 0 && tv >= 0) {
        const float want_x = sd.at(tv)[0] + sd.measure(tv, row.value) + 8.0f;
        if (want_x > sd.rect(ci)[0]) sc.at(ci).dx = want_x - sd.rect(ci)[0];
      }
    }
  }
  if (const int ta = sc.node("TotalAlign"); ta >= 0) {
    show_subtree_raised(sc, ta, 1.0f);
    if (const int ttl = find_child_path(sd, ta, "Total/Title/TEXT_WINNING"); ttl >= 0) sc.text(ttl, spec.total_label);
    const int val = find_child_path(sd, ta, "Total/Value/Value/TEXT_WINNING");
    if (val >= 0) sc.text(val, spec.total_value);
    sc.hide(find_child_path(sd, ta, "Total/Value/Value/TEXT_WINNING_ECHO"));
    if (const int ci = sd.find("CreditIcon", find_child_path(sd, ta, "Total/Value")); ci >= 0 && val >= 0) {
      const float want_x = sd.at(val)[0] + sd.measure(val, spec.total_value) + 12.0f;
      if (want_x > sd.rect(ci)[0]) sc.at(ci).dx = want_x - sd.rect(ci)[0];
    }
    if (const int bal = find_child_path(sd, ta, "Total/Balance"); bal >= 0) {
      if (spec.balance_value.empty()) {
        sc.hide(bal);
      } else {
        sc.text(find_child(sd, bal, "TEXT_BALANCE_TITLE"), spec.balance_label);
        const int bv = find_child(sd, bal, "TEXT_BALANCE");
        sc.text(bv, spec.balance_value);
        if (const int bci = sd.find("CreditIcon", bal); bci >= 0 && bv >= 0) {
          const float want_x = sd.at(bv)[0] + sd.measure(bv, spec.balance_value) + 6.0f;
          if (want_x > sd.rect(bci)[0]) sc.at(bci).dx = want_x - sd.rect(bci)[0];
        }
      }
    }
  }
  const int drawn = sc.draw(out_ui, f);
  if (!spec.prompts.empty()) {
    (void)draw_retail_button_bar_scene(out_ui, fw, fh, spec.prompts, ui4::kHitButton, /*show_grad=*/false);
  }
  return drawn > 0;
}

}  // namespace carview::ui4kit
