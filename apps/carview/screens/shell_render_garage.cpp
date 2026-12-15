#include "screens/shell_host.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <utility>

#include "screens/shell_internal.h"
#include "shift/core/string_utils.h"

namespace carview {
using namespace shell_detail;
using shift::core::lower_ascii;
using shift::core::upper_ascii;

void MultiGameShell::render_garage_list(ui::List& out_ui, const std::vector<size_t>& vis, float rx0, float list_y0,
                                        float rw, float ry1) const {
  const uint32_t accent = accent_color();
  const size_t max_vis = 8;
  const float row_step = 60.0f;
  const float row_h = 54.0f;
  const size_t win_start = (garage_cursor_ >= max_vis) ? (garage_cursor_ - max_vis + 1) : 0;

  if (vis.empty()) {
    out_ui.rect(rx0 + 14.0f, list_y0, rx0 + rw - 14.0f, list_y0 + 76.0f, ui::rgba(24, 32, 46, 215), 5.0f);
    out_ui.frame(rx0 + 14.0f, list_y0, rx0 + rw - 14.0f, list_y0 + 76.0f, ui::rgba(255, 255, 255, 28), 1.0f, 5.0f);
    ui::TextStyle em{};
    em.size = 10.5f;
    em.color = ui::rgba(210, 224, 240, 240);
    em.align = ui::Align::kCenter;
    em.font = ui::Font::kE;
    draw_fitted_text(out_ui, rx0 + 0.5f * rw, list_y0 + 22.0f, "NO MATCHING CARS FOR " + garage_make_filter(), em,
                     rw - 44.0f, 8.0f);
    em.size = 8.5f;
    em.color = ui::rgba(148, 168, 190, 225);
    em.font = ui::Font::kB;
    draw_fitted_text(out_ui, rx0 + 0.5f * rw, list_y0 + 46.0f, "PRESS LEFT / RIGHT TO CHANGE MAKE FILTER", em,
                     rw - 44.0f, 7.2f);
    return;
  }

  for (size_t i = 0; i < max_vis && (win_start + i) < vis.size(); ++i) {
    const size_t idx = vis[win_start + i];
    const auto& car = cars_[idx];
    const float y0 = list_y0 + static_cast<float>(i) * row_step;
    const float y1 = y0 + row_h;
    if (y1 > ry1 - 10.0f) break;
    const bool sel = ((win_start + i) == garage_cursor_);
    const bool eq = (idx == active_car_idx_ && car.owned);

    out_ui.rect(rx0 + 14.0f, y0, rx0 + rw - 14.0f, y1, sel ? ui::fade(accent, 0.28) : ui::rgba(255, 255, 255, 10),
                5.0f);
    if (sel) {
      out_ui.rect(rx0 + 14.0f, y0, rx0 + 19.0f, y1, accent, 2.0f);
      out_ui.frame(rx0 + 14.0f, y0, rx0 + rw - 14.0f, y1, ui::fade(accent, 0.72), 1.0f, 5.0f);
    }

    float badge_x = rx0 + 24.0f;
    if (car.has_make_logo) {
      draw_make_logo_icon(out_ui, rx0 + 24.0f, y0 + 16.0f, 28.0f, 22.0f, car.make_logo_uv);
      badge_x = rx0 + 58.0f;
    }
    draw_class_pi_badge(out_ui, badge_x, y0 + 17.0f, 20.0f, car.class_letter, car.current_pi);

    const float badge_w = (car.class_letter.size() >= 2 ? 30.0f : 24.0f) + 49.0f;
    const float text_x = badge_x + badge_w + 8.0f;
    const float price_w = car.has_make_logo ? 76.0f : 86.0f;
    const float name_max_w = std::max(72.0f, (rx0 + rw - 22.0f) - text_x - price_w - 4.0f);

    ui::TextStyle nm_st{};
    nm_st.size = 11.0f;
    nm_st.color = sel ? ui::rgba(255, 255, 255, 255) : ui::rgba(222, 230, 242, 240);
    nm_st.font = ui::Font::kB;
    draw_fitted_text(out_ui, text_x, y0 + 9.0f, car.display_name, nm_st, name_max_w, 8.2f);

    ui::TextStyle mk_st{};
    mk_st.size = 8.5f;
    mk_st.color = ui::rgba(154, 174, 196, 225);
    mk_st.font = ui::Font::kB;
    draw_fitted_text(out_ui, text_x, y0 + 29.0f, std::to_string(car.year) + " " + car.make_name, mk_st, name_max_w,
                     7.2f);

    ui::TextStyle pr_st{};
    pr_st.size = 9.5f;
    pr_st.align = ui::Align::kRight;
    pr_st.font = ui::Font::kD;
    std::string tag;
    if (eq) {
      tag = "ACTIVE";
      pr_st.color = ui::rgba(110, 236, 152, 255);
    } else if (car.owned) {
      tag = "OWNED";
      pr_st.color = ui::rgba(140, 206, 252, 245);
    } else {
      tag = format_credits(car.price_cr);
      pr_st.color = (credits_ >= car.price_cr) ? ui::rgba(252, 212, 86, 255) : ui::rgba(236, 108, 102, 240);
    }
    draw_fitted_text(out_ui, rx0 + rw - 22.0f, y0 + 20.0f, tag, pr_st, price_w, 7.5f);
  }
}

void MultiGameShell::render_garage_fh2_actions(ui::List& out_ui, float cx0, float sh_y0, float cw, float vh) const {
  const float sh_h = 34.0f;
  if (sh_y0 + sh_h <= vh - 46.0f) {
    out_ui.shadow(cx0, sh_y0, cx0 + cw, sh_y0 + sh_h, ui::rgba(0, 0, 0, 100), 5.0f, 5.0f);
    out_ui.rect(cx0, sh_y0, cx0 + cw, sh_y0 + sh_h, ui::rgba(18, 28, 44, 236), 5.0f, ui::rgba(12, 18, 30, 242));
    out_ui.frame(cx0, sh_y0, cx0 + cw, sh_y0 + sh_h, ui::rgba(36, 214, 244, 180), 1.2f, 5.0f);
    ui::TextStyle sh_st{};
    sh_st.size = 9.8f;
    sh_st.color = ui::rgba(232, 248, 255, 255);
    sh_st.align = ui::Align::kCenter;
    sh_st.font = ui::Font::kE;
    draw_fitted_text(out_ui, cx0 + 0.5f * cw, sh_y0 + 11.5f, "3D AUTOSHOW TURNTABLE", sh_st, cw - 24.0f, 7.5f);
  }

  const int claim_slot = first_claimable_barn_find_slot();
  if (claim_slot < 0) return;

  const float bf_y0 = sh_y0 + sh_h + 10.0f;
  const float bf_h = 54.0f;
  if (bf_y0 + bf_h > vh - 46.0f) return;

  const auto& barn = fh2_barn_finds_[static_cast<size_t>(claim_slot)];
  const uint32_t gold = ui::rgba(250, 204, 58, 255);
  out_ui.shadow(cx0, bf_y0, cx0 + cw, bf_y0 + bf_h, ui::rgba(0, 0, 0, 100), 5.0f, 5.0f);
  out_ui.rect(cx0, bf_y0, cx0 + cw, bf_y0 + bf_h, ui::rgba(36, 98, 62, 238), 5.0f, ui::rgba(22, 68, 44, 242));
  out_ui.frame(cx0, bf_y0, cx0 + cw, bf_y0 + bf_h, gold, 1.4f, 5.0f);

  ui::TextStyle btag{};
  btag.size = 8.0f;
  btag.color = gold;
  btag.align = ui::Align::kCenter;
  btag.font = ui::Font::kD;
  draw_fitted_text(out_ui, cx0 + 0.5f * cw, bf_y0 + 9.0f, "BARN FIND RESTORED - CLICK TO CLAIM", btag, cw - 24.0f,
                   6.8f);

  ui::TextStyle bnm{};
  bnm.size = 10.5f;
  bnm.color = ui::rgba(255, 255, 255, 255);
  bnm.align = ui::Align::kCenter;
  bnm.font = ui::Font::kE;
  draw_fitted_text(out_ui, cx0 + 0.5f * cw, bf_y0 + 27.0f, barn.name, bnm, cw - 24.0f, 7.8f);
}

void MultiGameShell::render_garage_detail_card(ui::List& out_ui, size_t car_idx, float cx0, float cy0, float cw,
                                               float vh) const {
  const uint32_t accent = accent_color();
  const auto& car = cars_[car_idx];
  const float ch = garage_detail_card_height(car.has_thumb, profile_.garage_detail_card_extra_h);

  out_ui.shadow(cx0, cy0, cx0 + cw, cy0 + ch, ui::rgba(0, 0, 0, 120), 8.0f, 8.0f);
  out_ui.rect(cx0, cy0, cx0 + cw, cy0 + ch, card_bg_top(), 8.0f, card_bg_bottom());
  out_ui.frame(cx0, cy0, cx0 + cw, cy0 + ch, card_border_color(), 1.0f, 8.0f);
  out_ui.rect(cx0 + cw - 4.0f, cy0, cx0 + cw, cy0 + ch, accent, 2.0f);

  float y_off = 0.0f;
  float title_x = cx0 + 18.0f;
  float title_max_w = cw - 38.0f;
  if (car.has_thumb) {
    const float thumb_w = std::min(240.0f, cw - 36.0f);
    const float thumb_h = std::round(thumb_w * 9.0f / 16.0f);
    draw_car_thumbnail_banner(out_ui, cx0 + 0.5f * (cw - thumb_w), cy0 + 14.0f, thumb_w, thumb_h, car.thumb_uv,
                              car.has_make_logo ? &car.make_logo_uv : nullptr);
    y_off = thumb_h + 10.0f;
  } else if (car.has_make_logo) {
    draw_make_logo_icon(out_ui, cx0 + 18.0f, cy0 + 22.0f, 28.0f, 22.0f, car.make_logo_uv);
    title_x = cx0 + 52.0f;
    title_max_w = cw - 72.0f;
  }

  ui::TextStyle mk_st{};
  mk_st.size = 9.5f;
  mk_st.color = accent;
  mk_st.font = ui::Font::kB;
  draw_fitted_text(out_ui, title_x, cy0 + y_off + 16.0f, std::to_string(car.year) + " " + upper_ascii(car.make_name),
                   mk_st, title_max_w, 7.5f);

  ui::TextStyle nm_st{};
  nm_st.size = 14.0f;
  nm_st.color = ui::rgba(252, 253, 255, 255);
  nm_st.font = ui::Font::kE;
  draw_fitted_text(out_ui, title_x, cy0 + y_off + 34.0f, car.display_name, nm_st, title_max_w, 9.0f);
  draw_class_pi_badge(out_ui, cx0 + 18.0f, cy0 + y_off + 62.0f, 24.0f, car.class_letter, car.current_pi);

  ui::TextStyle own_st{};
  own_st.size = 10.5f;
  own_st.align = ui::Align::kRight;
  own_st.font = ui::Font::kD;
  own_st.color = car.owned ? ui::rgba(116, 232, 154, 255) : ui::rgba(252, 212, 86, 255);
  draw_fitted_text(out_ui, cx0 + cw - 18.0f, cy0 + y_off + 68.0f,
                   car.owned ? ((car_idx == active_car_idx_) ? "EQUIPPED" : "OWNED") : format_credits(car.price_cr),
                   own_st, cw - 120.0f, 8.0f);

  out_ui.rect(cx0 + 18.0f, cy0 + y_off + 100.0f, cx0 + cw - 18.0f, cy0 + y_off + 101.0f, ui::rgba(255, 255, 255, 28));
  render_stat_bars(out_ui, cx0 + 18.0f, cy0 + y_off + 114.0f, cw - 36.0f, car.stats_0_10);

  char mline[96];
  std::snprintf(mline, sizeof(mline), "STOCK PI %d  -  %s", car.base_pi, car.media_name.c_str());
  ui::TextStyle mst{};
  mst.size = 8.5f;
  mst.color = ui::rgba(148, 166, 188, 220);
  mst.font = ui::Font::kB;
  draw_fitted_text(out_ui, cx0 + 18.0f, cy0 + y_off + 252.0f, mline, mst, cw - 36.0f, 7.2f);

  if (profile_.has_affinity_discount) {
    const uint32_t secondary = secondary_color();
    const float aff_y0 = cy0 + y_off + 276.0f;
    out_ui.rect(cx0 + 18.0f, aff_y0, cx0 + cw - 18.0f, aff_y0 + 54.0f, ui::rgba(22, 29, 42, 228), 5.0f);
    out_ui.frame(cx0 + 18.0f, aff_y0, cx0 + cw - 18.0f, aff_y0 + 54.0f, ui::fade(secondary, 0.34), 1.0f, 5.0f);

    ui::TextStyle ast{};
    ast.size = 8.5f;
    ast.color = secondary;
    ast.font = ui::Font::kB;
    draw_fitted_text(out_ui, cx0 + 26.0f, aff_y0 + 9.0f, format_fm4_status_line(), ast, cw - 52.0f, 7.2f);

    ui::TextStyle d2{};
    d2.size = 8.8f;
    d2.color = context_.fm4_affinity_discount_pct >= 100 ? ui::rgba(116, 236, 158, 255) : ui::rgba(252, 212, 86, 245);
    d2.font = ui::Font::kD;
    const std::string disc_line =
        context_.fm4_affinity_discount_pct >= 100
            ? std::string("UPGRADE PARTS: 100% FREE (AFFINITY LV 4+)")
            : ("UPGRADE PARTS DISCOUNT: -" + std::to_string(context_.fm4_affinity_discount_pct) + "%");
    draw_fitted_text(out_ui, cx0 + 26.0f, aff_y0 + 30.0f, disc_line, d2, cw - 52.0f, 7.2f);
  }

  const float by0 = cy0 + ch - 62.0f;
  const float by1 = cy0 + ch - 18.0f;
  uint32_t btn_col = accent;
  std::string btn_txt;
  if (car.owned && car_idx == active_car_idx_) {
    btn_col = ui::rgba(46, 154, 92, 235);
    btn_txt = "ACTIVE SHOWROOM CAR";
  } else if (car.owned) {
    btn_txt = "ENTER - SELECT & DRIVE";
  } else if (credits_ >= car.price_cr) {
    btn_txt = "ENTER - BUY " + format_credits(car.price_cr);
  } else {
    btn_col = ui::rgba(124, 42, 46, 225);
    btn_txt = "INSUFFICIENT CREDITS";
  }
  out_ui.rect(cx0 + 18.0f, by0, cx0 + cw - 18.0f, by1, btn_col, 5.0f);
  ui::TextStyle bst{};
  bst.size = 10.5f;
  bst.color = ui::rgba(255, 255, 255, 255);
  bst.align = ui::Align::kCenter;
  bst.font = ui::Font::kE;
  draw_fitted_text(out_ui, cx0 + 0.5f * cw, by0 + 16.0f, btn_txt, bst, cw - 46.0f, 8.0f);

  if (profile_.has_garage_showroom_turntable) {
    render_garage_fh2_actions(out_ui, cx0, cy0 + ch + 10.0f, cw, vh);
  }
}

void MultiGameShell::render_garage(ui::List& out_ui, float vw, float vh) const {
  const uint32_t accent = accent_color();
  const auto vis = visible_garage_indices();

  const float rx0 = 20.0f;
  const float ry0 = 68.0f;
  const float rw = std::min(388.0f, vw * 0.32f);
  const float ry1 = vh - 48.0f;
  out_ui.shadow(rx0, ry0, rx0 + rw, ry1, ui::rgba(0, 0, 0, 128), 8.0f, 8.0f);
  out_ui.rect(rx0, ry0, rx0 + rw, ry1, card_bg_top(), 8.0f, card_bg_bottom());
  out_ui.frame(rx0, ry0, rx0 + rw, ry1, card_border_color(), 1.0f, 8.0f);
  out_ui.rect(rx0, ry0, rx0 + 4.0f, ry1, accent, 2.0f);

  const float tab_y0 = ry0 + 14.0f;
  const float tab_h = 30.0f;
  const float tab_w = 0.5f * (rw - 36.0f);
  for (int t = 0; t < 2; ++t) {
    const float tx0 = rx0 + 14.0f + static_cast<float>(t) * (tab_w + 8.0f);
    const bool active = (garage_tab_ == t);
    out_ui.rect(tx0, tab_y0, tx0 + tab_w, tab_y0 + tab_h, active ? accent : ui::rgba(28, 36, 50, 225), 4.0f);
    ui::TextStyle tst{};
    tst.size = 10.5f;
    tst.color = active ? ui::rgba(255, 255, 255, 255) : ui::rgba(176, 192, 212, 230);
    tst.align = ui::Align::kCenter;
    tst.font = ui::Font::kE;
    const char* label = (t == 0) ? profile_.autoshow_tab_label : profile_.garage_tab_label;
    draw_fitted_text(out_ui, tx0 + 0.5f * tab_w, tab_y0 + 10.0f, label, tst, tab_w - 12.0f, 8.0f);
  }

  const float filter_y0 = tab_y0 + tab_h + 6.0f;
  const float filter_h = 26.0f;
  const std::string cur_make = garage_make_filter();
  const bool make_filtered = (!cur_make.empty() && cur_make != "ALL");
  out_ui.rect(rx0 + 14.0f, filter_y0, rx0 + rw - 14.0f, filter_y0 + filter_h,
              make_filtered ? ui::fade(accent, 0.24) : ui::rgba(22, 30, 44, 232), 4.0f);
  out_ui.frame(rx0 + 14.0f, filter_y0, rx0 + rw - 14.0f, filter_y0 + filter_h,
               make_filtered ? ui::fade(accent, 0.78) : ui::rgba(255, 255, 255, 36), 1.0f, 4.0f);

  ui::TextStyle fl_st{};
  fl_st.size = 8.8f;
  fl_st.color = make_filtered ? ui::rgba(255, 255, 255, 255) : ui::rgba(196, 212, 230, 240);
  fl_st.font = ui::Font::kD;
  draw_fitted_text(out_ui, rx0 + 24.0f, filter_y0 + 8.5f, "MAKE: " + cur_make, fl_st, rw - 134.0f, 7.2f);

  char fcnt[32];
  std::snprintf(fcnt, sizeof(fcnt), "< %zu CARS >", vis.size());
  ui::TextStyle fr_st{};
  fr_st.size = 8.5f;
  fr_st.color = make_filtered ? ui::rgba(252, 212, 86, 255) : ui::rgba(148, 170, 196, 230);
  fr_st.align = ui::Align::kRight;
  fr_st.font = ui::Font::kD;
  draw_fitted_text(out_ui, rx0 + rw - 24.0f, filter_y0 + 8.5f, fcnt, fr_st, 96.0f, 7.0f);
  out_ui.rect(rx0 + 14.0f, filter_y0 + filter_h + 4.0f, rx0 + rw - 14.0f, filter_y0 + filter_h + 5.0f,
              ui::rgba(255, 255, 255, 28));

  render_garage_list(out_ui, vis, rx0, tab_y0 + tab_h + 40.0f, rw, ry1);

  const float cw = std::min(292.0f, vw * 0.25f);
  const float cx0 = vw - 20.0f - cw;
  if (!vis.empty() && cx0 > rx0 + rw + 100.0f) {
    render_garage_detail_card(out_ui, vis[garage_cursor_], cx0, 68.0f, cw, vh);
  }
}

}  // namespace carview
