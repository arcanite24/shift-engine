#include <algorithm>
#include <cstdio>

#include "game_hud.h"
#include "shift/core/string_utils.h"
#include "ui/ui4_hud_widgets.h"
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
  int bg = sd.find("White_BG", btn);
  if (bg < 0) bg = sd.find("TicketImage", btn);
  if (hl >= 0 && bg >= 0) {
    const auto br = sd.rect(bg), hr = sd.rect(hl);
    if (br[2] > br[0] + 8.0f && hr[2] > hr[0] + 1.0f) {
      const float hl_h = std::clamp(hr[3] - hr[1], 4.0f, 10.0f);
      sc.at(hl).stretch_x = (br[2] - br[0]) / (hr[2] - hr[0]);
      sc.at(hl).dx = 0.5f * (br[0] + br[2]) - 0.5f * (hr[0] + hr[2]);
      sc.at(hl).dy = (br[3] - hl_h) - hr[1];
      sc.at(hl).dz = -24.0f;
    }
  }
}
void bind_tall_tile_icon(SceneScreen& sc, const SceneDraw& sd, int btn, std::string_view icon_node,
                         std::string_view tex_key) {
  const int ic = sd.find(icon_node, btn);
  if (ic < 0) return;
  sc.show(ic, 1.0f);
  sc.at(ic).texture = std::string(tex_key);
  sc.at(ic).tint = ui::rgba(255, 255, 255, 255);
  if (const int bg = sd.find("White_BG", btn); bg >= 0) {
    const auto br = sd.rect(bg);
    const auto ir = sd.rect(ic);
    if (br[2] > br[0] + 16.0f && ir[2] > ir[0] + 8.0f && br[3] > br[1] + 40.0f && ir[3] > ir[1] + 8.0f) {
      sc.at(ic).dx = 0.5f * (br[0] + br[2]) - 0.5f * (ir[0] + ir[2]);
      sc.at(ic).dy = (br[3] - 20.0f) - ir[3];
    }
  }
}
void bind_hub_progress_stats(SceneScreen& sc, const SceneDraw& sd, int tile_node, int done, int total) {
  const int st = sd.find("STATS", tile_node);
  if (st < 0) return;
  sc.show(st, 1.0f);
  const std::string done_s = std::to_string(std::max(0, done));
  const std::string max_s = std::to_string(std::max(1, total));
  if (const int tn = sd.find("Stats_Title_Text", st); tn >= 0) {
    sc.show(tn, 1.0f);
    sc.text(tn, "EVENTS COMPLETE");
    const float mw = sd.measure(tn, "EVENTS COMPLETE");
    if (mw > 176.0f && mw > 1.0f) sc.at(tn).scale = std::clamp(176.0f / mw, 0.72f, 1.0f);
  }
  const int n_done = sd.find("Stats_Completed_Number_Text", st);
  const int n_slash = sd.find("Stats_Slash_Text", st);
  const int n_max = sd.find("Stats_Max_Number_Text", st);
  if (n_done >= 0) sc.show(n_done, 1.0f), sc.text(n_done, done_s);
  if (n_slash >= 0) sc.show(n_slash, 1.0f), sc.text(n_slash, "/" + max_s);
  sc.hide(n_max);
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
      if (t1 >= 0) {
        const auto r1 = sd.rect(t1);
        const auto r2 = sd.rect(t2);
        const float right1 = (r1[2] > r1[0] + 1.0f && sd.at(t1)[0] > 0.5f * (r1[0] + r1[2]))
                                 ? sd.at(t1)[0]
                                 : (sd.at(t1)[0] + sd.measure(t1, num));
        if (r2[0] > right1 + 12.0f) sc.at(t2).dx = (right1 + 6.0f) - r2[0];
      }
    }
  }
}

void bind_car_select_108_stats(SceneScreen& sc, const SceneDraw& sd, int cs, const std::array<float, 5>& stats_0_10,
                               std::vector<ui4motion::StatBarDrawSpec>* out_stat_bars) {
  static constexpr std::array<const char*, 5> kStatNames = {"SPEED", "HANDLING", "ACCELERATION", "LAUNCH", "BRAKING"};
  const int st = sd.find("STATS", cs);
  if (st < 0) return;
  show_subtree_raised(sc, st, 1.0f);
  for (int i = 0; i < 5; ++i) {
    const std::string bname =
        (i == 0) ? "CAR_STATS_PERFORMANCE_BARS" : ("CAR_STATS_PERFORMANCE_BARS" + std::to_string(i + 1));
    const int row = sd.find(bname, st);
    if (row < 0) continue;
    const float val = std::clamp(stats_0_10[size_t(i)], 0.0f, 10.0f);
    char vbuf[16];
    std::snprintf(vbuf, sizeof(vbuf), "%.1f", val);
    const int tn = sd.find("TEXT_NAME", row);
    sc.text(tn, kStatNames[size_t(i)]);
    sc.text(sd.find("TEXT_VALUE", row), vbuf);
    const int bar = sd.find("Bar", row);
    if (bar >= 0) show_subtree_raised(sc, bar, 1.0f);
    sc.hide(sd.find("Rectangle_Back", row));
    const int emp = sd.find("StatBarEmpty", row);
    for (int c : sd.children_of(row)) {
      if (sd.object_name(c) == "StatBarFill") sc.hide(c);
    }
    if (const int fill_a = sd.find("C_BUY_PROGRESS_BAR", row); fill_a >= 0) sc.hide(fill_a);
    if (const int fill_b = sd.find("C_BUY_PROGRESS_BAR_BKG", row); fill_b >= 0) sc.hide(fill_b);
    float bar_dx = 0.0f;
    if (bar >= 0 && tn >= 0 && emp >= 0) {
      const float dx = sd.at(tn)[0] - sd.rect(emp)[0];
      if (std::abs(dx) > 4.0f) {
        sc.at(bar).dx = dx;
        bar_dx = dx;
      }
    }
    if (emp >= 0) {
      const auto er = sd.rect(emp);
      sc.show(emp, 0.45f);
      sc.at(emp).tint = ui::rgba(140, 148, 162, 255);
      sc.at(emp).visible_width = (er[2] - er[0] > 20.0f) ? (er[2] - er[0]) : 170.0f;
      if (out_stat_bars && er[2] > er[0] + 4.0f) {
        out_stat_bars->push_back({{er[0] + bar_dx, er[1], er[2] + bar_dx, er[3]}, val * 0.1f});
      }
    }
  }
}

void bind_car_select_108_card(SceneScreen& sc, const SceneDraw& sd, const CarSelect108CardSpec& spec,
                              std::array<float, 4>* out_car_rect,
                              std::vector<ui4motion::StatBarDrawSpec>* out_stat_bars) {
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
    const int dt_txt = sd.find("TEXT_DRIVETRAIN", info);
    sc.text(dt_txt, is_awd ? "AWD" : (is_fwd ? "FWD" : "RWD"));
    if (const int dt = sd.find("DRIVETRAIN", info); dt >= 0) {
      const char* drive = is_awd ? "AWD" : (is_fwd ? "FWD" : "RWD");
      const char* where =
          is_fwd ? "Front"
                 : (spec.engine_placement_id == 2 ? "Mid" : (spec.engine_placement_id == 3 ? "Rear" : "Front"));
      sc.show(dt, 1.0f);
      sc.at(dt).texture = std::string("T:UI4/Common/Drivetrain_") + drive + "_" + where;
      sc.at(dt).tint = kWhite;
      sc.at(dt).dz = -4.0f;
      if (dt_txt >= 0) {
        const auto dtr = sd.rect(dt);
        const auto tr = sd.rect(dt_txt);
        const float dt_cx = 0.5f * (dtr[0] + dtr[2]);
        const float dt_cy = 0.5f * (dtr[1] + dtr[3]);
        const float tx_cx = sd.at(dt_txt)[0];
        const float tx_bot = (tr[3] > tr[1] + 1.0f) ? tr[3] : (sd.at(dt_txt)[1] + 18.0f);
        sc.at(dt).dx = tx_cx - dt_cx;
        sc.at(dt).dy = (tx_bot + 26.0f) - dt_cy;
      }
    }
    if (const int lg = sd.find("LOGO", info); lg >= 0) {
      std::string make_tok = spec.make_name;
      std::replace(make_tok.begin(), make_tok.end(), ' ', '_');
      std::replace(make_tok.begin(), make_tok.end(), '-', '_');
      const std::string ico_key = "T:UI4/Logos/Manufacturer_Logos_I/L_MAN_" + make_tok + "_Logo";
      const std::string fallback_key = "T:UI4/Logos/Manufacturer_Logos/L_MAN_" + make_tok + "_Logo";
      std::array<float, 4> probe_uv{};
      sc.at(lg).texture = ui_texture(ico_key, probe_uv) ? ico_key : fallback_key;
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
  bind_car_select_108_stats(sc, sd, cs, spec.stats_0_10, out_stat_bars);
  if (const int ct = sd.find("Car_Thumb_", cs); ct >= 0) {
    if (out_car_rect) *out_car_rect = sd.rect(ct);
    if (spec.hide_car_thumb) sc.hide(ct);
  }
}

void bind_single_title_tape(SceneScreen& sc, const SceneDraw& sd, std::string_view title) {
  const int tt = sc.node("TitleTape");
  if (tt < 0) return;
  show_subtree_raised(sc, tt, 1.0f);
  const int grp = find_child(sd, tt, "Group");
  const int prev = find_child(sd, grp, "TitleTapeText_Previous");
  const int main = find_child(sd, grp, "TitleTapeText");
  sc.hide(prev);
  sc.show(main, 1.0f);
  sc.text(main, std::string(title));
  if (prev >= 0 && main >= 0) sc.at(main).dx = sd.at(prev)[0] - sd.at(main)[0];
  ui4hud::fit_title_tape(sc, tt, title);
}

float bind_car_select_108_carousel(SceneScreen& sc, const SceneDraw& sd, std::span<const CarSelect108SlotInput> slots,
                                   float target_left_x, float rh_scale, float glide_dx, float focus_pop_01,
                                   std::vector<CarSelect108SlotDraw>& out_slots) {
  constexpr uint32_t kOrange = ui::rgba(242, 82, 29, 255);
  const int clist = sc.node("CAR_LIST");
  float list_dx = glide_dx;
  if (clist >= 0) {
    sc.show(clist, 1.0f);
    sc.show(sd.find("Group", clist), 1.0f);
    if (const int s0 = sd.find("CAR_LIST_ITEM_0", clist); s0 >= 0) {
      const int bg0 = sd.find("Rectangle", s0);
      const float x0 = (bg0 >= 0) ? sd.rect(bg0)[0] : sd.at(s0)[0];
      const float want_x0 = 640.0f + (target_left_x - 640.0f) / std::max(0.5f, rh_scale);
      list_dx += (want_x0 - x0);
    }
    sc.at(clist).dx = list_dx;
  }
  for (int i = 0; i < 15; ++i) {
    const int item = (clist >= 0) ? sd.find("CAR_LIST_ITEM_" + std::to_string(i), clist) : -1;
    if (item < 0) continue;
    if (size_t(i) >= slots.size()) {
      sc.hide(item);
      continue;
    }
    const auto& sl = slots[size_t(i)];
    show_subtree_raised(sc, item, 1.0f);
    sc.hide(sd.find("CLUB_IMAGE", item));
    if (sl.empty) {
      for (const char* h : {"Icons", "HL_Orange", "CAR_IMAGE_NEW"}) sc.hide(sd.find(h, item));
      if (const int bg = sd.find("Rectangle", item); bg >= 0) sc.at(bg).tint = ui::rgba(110, 114, 118, 200);
      continue;
    }
    const float pop_dy = sl.selected ? (-4.0f * focus_pop_01) : 0.0f;
    if (sl.selected) {
      sc.at(item).dy = pop_dy;
      sc.at(item).dz = -3.0f;
      if (const int bg = sd.find("Rectangle", item); bg >= 0) {
        sc.at(bg).stretch_y = 1.0f + 0.06f * focus_pop_01;
      }
    }
    if (const int icons = sd.find("Icons", item); icons >= 0) {
      if (const int eq = sl.equipped ? sd.find("Icon_1", icons) : -1; eq >= 0) {
        sc.show(icons, 1.0f);
        hide_siblings_except(sc, icons, std::array<int, 1>{eq});
        sc.show(eq, 1.0f);
      } else {
        sc.hide(icons);
      }
    }
    if (const int hl = sd.find("HL_Orange", item); hl >= 0) {
      if (sl.selected)
        sc.show(hl, 1.0f), sc.at(hl).tint = kOrange;
      else
        sc.hide(hl);
    }
    if (const int sh = sd.find("Shadow", item); sh >= 0) sc.show(sh, sl.selected ? 0.90f : 0.35f);
    const int img = sd.find("CAR_IMAGE_NEW", item);
    const std::array<float, 4> ir = (img >= 0) ? sd.rect(img) : std::array<float, 4>{};
    if (img >= 0 && sl.has_thumb) sc.hide(img);
    out_slots.push_back({sl.hit_index, ir, pop_dy, sl.has_thumb, sl.thumb_uv});
  }
  return list_dx;
}

void draw_car_select_108_overlays(ui::List& out_ui, const SceneFrame& f, float rh_scale, float list_dx,
                                  std::span<const ui4motion::StatBarDrawSpec> stat_bars,
                                  const std::array<float, 4>* hero_rect, bool has_hero_thumb,
                                  const std::array<float, 4>& hero_uv,
                                  std::span<const CarSelect108SlotDraw> slot_draws) {
  constexpr uint32_t kWhite = ui::rgba(255, 255, 255, 255);
  ui4motion::draw_stat_bar_fills(out_ui, f, stat_bars, rh_scale);
  if (has_hero_thumb && hero_rect && (*hero_rect)[2] > (*hero_rect)[0] && (*hero_rect)[3] > (*hero_rect)[1]) {
    const auto hr = ui4motion::map_scaled_rect(*hero_rect, rh_scale);
    out_ui.image(f.x(hr[0]), f.y(hr[1]), f.x(hr[2]), f.y(hr[3]), hero_uv, kWhite);
  }
  for (const auto& st : slot_draws) {
    const auto sr = ui4motion::map_scaled_rect(st.rect, rh_scale, list_dx, st.dy);
    if (sr[2] > sr[0] && sr[3] > sr[1]) {
      out_ui.add_hit(f.x(sr[0]), f.y(sr[1]), f.x(sr[2]), f.y(sr[3]), ui::kHitRow, st.hit_index);
      if (st.has_thumb) out_ui.image(f.x(sr[0]), f.y(sr[1]), f.x(sr[2]), f.y(sr[3]), st.thumb_uv, kWhite);
    }
  }
}

namespace {

float text_right_edge_x(const SceneDraw& sd, int node, std::string_view text) {
  const float x = sd.at(node)[0];
  const float w = sd.measure(node, text);
  const ui::Align al = sd.style(node, SceneFrame{}, 0u).align;
  if (al == ui::Align::kRight) return x;
  if (al == ui::Align::kCenter) return x + 0.5f * w;
  return x + w;
}

int find_credit_icon(const SceneDraw& sd, int parent, std::string_view preferred) {
  if (parent < 0) return -1;
  if (const int n = sd.find(preferred, parent); n >= 0) return n;
  return sd.find("CreditIcon", parent);
}

void bind_post_race_balance(SceneScreen& sc, const SceneDraw& sd, int bal, const PostRaceCreditsSpec& spec) {
  if (bal < 0) return;
  if (spec.balance_value.empty()) {
    sc.hide(bal);
    return;
  }
  const int bt = sd.find("TEXT_BALANCE_TITLE", bal);
  sc.text(bt, spec.balance_label);
  const int bv = sd.find("TEXT_BALANCE", bal);
  sc.text(bv, spec.balance_value);
  float bv_dx = 0.0f;
  if (bt >= 0 && bv >= 0) {
    const float title_end = text_right_edge_x(sd, bt, spec.balance_label) + 10.0f;
    const ui::Align bv_al = sd.style(bv, SceneFrame{}, 0u).align;
    const float bv_w = sd.measure(bv, spec.balance_value);
    const float bv_x0 = (bv_al == ui::Align::kRight)    ? (sd.at(bv)[0] - bv_w)
                        : (bv_al == ui::Align::kCenter) ? (sd.at(bv)[0] - 0.5f * bv_w)
                                                        : sd.at(bv)[0];
    if (title_end > bv_x0) {
      bv_dx = title_end - bv_x0;
      sc.at(bv).dx = bv_dx;
    }
  }
  float right_needed = 0.0f;
  if (const int bci = find_credit_icon(sd, bal, "Credit_Icon_white"); bci >= 0 && bv >= 0) {
    const float want_x = text_right_edge_x(sd, bv, spec.balance_value) + bv_dx + 8.0f;
    const auto ir = sd.rect(bci);
    const float dx = (want_x > ir[0]) ? (want_x - ir[0]) : 0.0f;
    if (dx > 0.0f) sc.at(bci).dx = dx;
    right_needed = ir[2] + dx + 14.0f;
  }
  if (right_needed <= 0.0f) return;
  int pill = sd.find("Crisp_Tape", bal);
  if (pill < 0) pill = sd.find("ValueTape", bal);
  if (pill < 0) pill = sd.find("Rectangle", bal);
  if (pill < 0) return;
  const auto pr = sd.rect(pill);
  const float cur_w = pr[2] - pr[0];
  if (cur_w > 20.0f && right_needed > pr[2]) {
    const float new_w = right_needed - pr[0];
    sc.at(pill).stretch_x = new_w / cur_w;
    sc.at(pill).dx = 0.5f * (new_w - cur_w);
  }
}

}  // namespace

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
      const int ci = find_credit_icon(sd, item, "CreditIcon");
      if (!row.show_credit_icon) {
        sc.hide(ci);
      } else if (ci >= 0 && tv >= 0) {
        const float want_x = text_right_edge_x(sd, tv, row.value) + 10.0f;
        const float icon_x0 = sd.rect(ci)[0];
        if (want_x > icon_x0) sc.at(ci).dx = want_x - icon_x0;
      }
    }
  }
  if (const int ta = sc.node("TotalAlign"); ta >= 0) {
    show_subtree_raised(sc, ta, 1.0f);
    if (const int ttl = find_child_path(sd, ta, "Total/Title/TEXT_WINNING"); ttl >= 0) sc.text(ttl, spec.total_label);
    const int tv_grp = find_child_path(sd, ta, "Total/Value");
    const int val = find_child_path(sd, ta, "Total/Value/Value/TEXT_WINNING");
    if (val >= 0) sc.text(val, spec.total_value);
    sc.hide(find_child_path(sd, ta, "Total/Value/Value/TEXT_WINNING_ECHO"));
    if (const int ci = find_credit_icon(sd, tv_grp, "CreditIcon_CreditBreakdown_Lrg"); ci >= 0 && val >= 0) {
      const float want_x = text_right_edge_x(sd, val, spec.total_value) + 14.0f;
      const float icon_x0 = sd.rect(ci)[0];
      if (want_x > icon_x0) sc.at(ci).dx = want_x - icon_x0;
    }
    bind_post_race_balance(sc, sd, find_child_path(sd, ta, "Total/Balance"), spec);
  }
  const int drawn = sc.draw(out_ui, f);
  if (!spec.prompts.empty()) {
    (void)draw_retail_button_bar_scene(out_ui, fw, fh, spec.prompts, ui4::kHitButton, /*show_grad=*/false);
  }
  return drawn > 0;
}

bool bind_paint_color_scene(SceneScreen& sc, const PaintColorSceneSpec& spec, std::vector<int>* out_chip_nodes) {
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  sc.bindings().fit_text = false;
  if (spec.hide_player_bar) sc.hide(sc.node("PlayerBar"));
  sc.hide(sc.node("ButtonBar"));
  sc.hide(sc.node("BUY_CAR_INFO"));
  sc.hide(sc.node("PlayerCredits"));
  sc.hide(sc.node("COLOR_OPTIONS"));
  sc.hide(sc.node("NAV_POSITION_INDICATOR"));
  bind_single_title_tape(sc, sd, spec.title);

  constexpr uint32_t kYellow = ui::rgba(246, 237, 38, 255);
  constexpr uint32_t kInk = ui::rgba(20, 22, 26, 255);
  constexpr uint32_t kWhite = ui::rgba(255, 255, 255, 255);
  if (const int tc = sc.node("TAB_CONTROL"); tc >= 0) {
    sc.show(tc, 1.0f);
    if (spec.show_bumpers) {
      sc.show(find_child(sd, tc, "GROUP_LB"), 1.0f);
      sc.show(find_child(sd, tc, "GROUP_RB"), 1.0f);
    } else {
      sc.hide(find_child(sd, tc, "GROUP_LB"));
      sc.hide(find_child(sd, tc, "GROUP_RB"));
    }
    const int items = find_child(sd, tc, "GROUP_ITEMS");
    for (int i = 0; i < 5; ++i) {
      const int tn = find_child(sd, items, "Tab_" + std::to_string(i + 1));
      if (tn < 0) continue;
      sc.hide(sd.find("Notification", tn));
      if (size_t(i) >= spec.tabs.size()) {
        sc.hide(tn);
        continue;
      }
      sc.show(tn, 1.0f);
      const bool sel = (i == spec.active_tab);
      if (const int bg = find_child(sd, tn, "TabBg"); bg >= 0)
        sc.at(bg).tint = sel ? kYellow : ui::rgba(24, 28, 34, 232);
      if (const int tx = find_child(sd, tn, "Text_Tab"); tx >= 0) {
        sc.text(tx, spec.tabs[size_t(i)]);
        sc.at(tx).tint = sel ? kInk : kWhite;
      }
    }
  }

  if (out_chip_nodes) out_chip_nodes->clear();
  const int clist = sc.node("COLOR_LIST");
  const int cgrid = sc.node("COLOR_GRID");
  if (spec.use_list_strip && clist >= 0) {
    sc.show(clist, 1.0f);
    sc.hide(cgrid);
    for (int i = 0; i < 20; ++i) {
      const int chip = sd.find("LIV_PAINT_LIST_CHIP" + std::to_string(i + 1), clist);
      if (chip < 0) continue;
      if (size_t(i) >= spec.swatches_rgba.size()) {
        sc.hide(chip);
        continue;
      }
      show_subtree_raised(sc, chip, 1.0f);
      const uint32_t col = spec.swatches_rgba[size_t(i)];
      if (const int qp = sd.find("Quad_Primary", chip); qp >= 0) {
        sc.show(qp, 1.0f);
        sc.at(qp).tint = col;
      }
      sc.hide(sd.find("Quad_Secondary", chip));
      sc.hide(sd.find("Quad_Stripe", chip));
      if (const int fc = sd.find("FOCUS", chip); fc >= 0) {
        if (i == spec.selected_index)
          sc.show(fc, 1.0f);
        else
          sc.hide(fc);
      }
      if (out_chip_nodes) out_chip_nodes->push_back(chip);
    }
    return true;
  }

  sc.hide(clist);
  if (cgrid >= 0) sc.show(cgrid, 1.0f);
  for (int idx = 0; idx < 240; ++idx) {
    const std::string cname = (idx == 0) ? "C_BUY_CAR_PAINT_CHIP" : ("C_BUY_CAR_PAINT_CHIP" + std::to_string(idx + 1));
    const int chip = sc.node(cname);
    if (chip < 0) continue;
    if (size_t(idx) >= spec.swatches_rgba.size()) {
      sc.hide(chip);
      continue;
    }
    sc.show(chip, 1.0f);
    if (const int pc = sd.find("PRIMARY_COLOR", chip); pc >= 0) {
      sc.show(pc, 1.0f);
      sc.at(pc).tint = spec.swatches_rgba[size_t(idx)];
    }
    if (const int fc = sd.find("FOCUS", chip); fc >= 0) {
      if (idx == spec.selected_index)
        sc.show(fc, 1.0f);
      else
        sc.hide(fc);
    }
    if (out_chip_nodes) out_chip_nodes->push_back(chip);
  }
  return true;
}

}  // namespace carview::ui4kit
