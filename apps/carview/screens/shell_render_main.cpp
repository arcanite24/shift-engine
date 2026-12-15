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

namespace {

void draw_main_menu_row_chip(ui::List& out_ui, float rx0, float rw, float y0, const char* text, float chip_w,
                             uint32_t bg_top, uint32_t bg_bot, float& title_max_w) {
  const float chip_x0 = rx0 + rw - 22.0f - chip_w;
  out_ui.rect(chip_x0, y0 + 5.5f, chip_x0 + chip_w, y0 + 21.5f, bg_top, 3.0f, bg_bot);
  ui::TextStyle cst{};
  cst.size = 7.8f;
  cst.color = ui::rgba(255, 255, 255, 255);
  cst.align = ui::Align::kCenter;
  cst.font = ui::Font::kD;
  draw_fitted_text(out_ui, chip_x0 + 0.5f * chip_w, y0 + 9.5f, text, cst, chip_w - 8.0f, 6.8f);
  title_max_w = std::max(96.0f, chip_x0 - (rx0 + 26.0f) - 6.0f);
}

void draw_card_kv_row(ui::List& out_ui, float cx0, float cw, float y, std::string_view key, const std::string& val,
                      uint32_t kcol, uint32_t vcol, float ksz, float vsz) {
  ui::TextStyle kst{};
  kst.size = ksz;
  kst.color = kcol;
  kst.font = ui::Font::kB;
  draw_fitted_text(out_ui, cx0 + 16.0f, y, key, kst, cw * 0.44f, 6.8f);
  ui::TextStyle vst{};
  vst.size = vsz;
  vst.color = vcol;
  vst.align = ui::Align::kRight;
  vst.font = ui::Font::kD;
  draw_fitted_text(out_ui, cx0 + cw - 16.0f, y - 0.5f, val, vst, cw * 0.50f, 7.0f);
}

}  // namespace

void MultiGameShell::render_main_menu_rail(ui::List& out_ui, float rx0, float ry0, float rw, float ry1) const {
  const uint32_t accent = accent_color();
  const auto [items_ptr, items_cnt] = shell_titles::main_menu_items(profile_, fh2_pause_tab_);

  out_ui.shadow(rx0, ry0, rx0 + rw, ry1, ui::rgba(0, 0, 0, 128), 8.0f, 8.0f);
  out_ui.rect(rx0, ry0, rx0 + rw, ry1, card_bg_top(), 8.0f, card_bg_bottom());
  out_ui.frame(rx0, ry0, rx0 + rw, ry1, card_border_color(), 1.0f, 8.0f);
  out_ui.rect(rx0, ry0, rx0 + 4.0f, ry1, accent, 2.0f);

  ui::TextStyle hdr_st{};
  hdr_st.size = 15.0f;
  hdr_st.color = ui::rgba(248, 250, 255, 255);
  hdr_st.font = ui::Font::kE;
  draw_fitted_text(out_ui, rx0 + 18.0f, ry0 + 14.0f, profile_.main_menu_title, hdr_st, rw - 32.0f, 10.5f);

  ui::TextStyle sub_st{};
  sub_st.size = 9.5f;
  sub_st.color = profile_.main_menu_subtitle_color;
  sub_st.font = ui::Font::kB;
  std::string sub_line;
  if (profile_.has_pause_tabs) {
    sub_line = (fh2_pause_tab_ == 0)
                   ? std::string(profile_.main_menu_subtitle_default)
                   : (std::string(profile_.main_menu_subtitle_prefix) + shell_titles::pause_tab_name(fh2_pause_tab_));
  } else if (profile_.has_rivals_panel) {
    sub_line = format_fm4_status_line();
  } else {
    sub_line = profile_.main_menu_subtitle_default;
  }
  draw_fitted_text(out_ui, rx0 + 18.0f, ry0 + 35.0f, sub_line, sub_st, rw - 32.0f, 7.5f);
  out_ui.rect(rx0 + 16.0f, ry0 + 54.0f, rx0 + rw - 16.0f, ry0 + 55.0f, profile_.main_menu_divider_color);

  const float list_y0 = ry0 + 66.0f;
  const float avail_h = (ry1 - 44.0f) - list_y0;
  const float row_step = std::min(58.0f, avail_h / static_cast<float>(items_cnt));
  const float row_h = std::max(36.0f, row_step - 6.0f);
  const bool compact = (items_cnt > 8u);

  for (size_t i = 0; i < items_cnt; ++i) {
    const float y0 = list_y0 + static_cast<float>(i) * row_step;
    const float y1 = y0 + row_h;
    const bool sel = (i == main_cursor_);

    out_ui.rect(rx0 + 14.0f, y0, rx0 + rw - 14.0f, y1, sel ? ui::fade(accent, 0.28) : ui::rgba(255, 255, 255, 10),
                5.0f);
    if (sel) {
      out_ui.rect(rx0 + 14.0f, y0, rx0 + 19.0f, y1, accent, 2.0f);
      out_ui.frame(rx0 + 14.0f, y0, rx0 + rw - 14.0f, y1, ui::fade(accent, 0.72), 1.0f, 5.0f);
    }

    float title_max_w = rw - 52.0f;
    if (profile_.has_festival_career_events && i == 0u && has_fh2_career_events()) {
      char ebuf[32];
      std::snprintf(ebuf, sizeof(ebuf), "%zu EVENTS", fh2_career_events_.size());
      draw_main_menu_row_chip(out_ui, rx0, rw, y0, ebuf, 78.0f, ui::rgba(246, 152, 24, 215),
                              ui::rgba(246, 152, 24, 215), title_max_w);
    } else if (profile_.has_horizon_perks && i == 3u &&
               (context_.fh2_skill_points > 0 || context_.fh2_pending_wheelspins > 0)) {
      char pchip[40];
      if (context_.fh2_pending_wheelspins > 0) {
        std::snprintf(pchip, sizeof(pchip), "%d SP - %d SPIN", context_.fh2_skill_points,
                      context_.fh2_pending_wheelspins);
      } else {
        std::snprintf(pchip, sizeof(pchip), "%d SP", context_.fh2_skill_points);
      }
      draw_main_menu_row_chip(out_ui, rx0, rw, y0, pchip, 88.0f, ui::rgba(232, 48, 128, 215),
                              ui::rgba(246, 152, 24, 215), title_max_w);
    }

    ui::TextStyle mst{};
    mst.size = compact ? 11.8f : 13.0f;
    mst.color = sel ? ui::rgba(255, 255, 255, 255) : ui::rgba(214, 224, 238, 235);
    mst.font = ui::Font::kE;
    draw_fitted_text(out_ui, rx0 + 26.0f, y0 + (compact ? 6.5f : 8.0f),
                     (sel ? "> " : "  ") + std::string(items_ptr[i].title), mst, title_max_w, 8.8f);

    ui::TextStyle dst{};
    dst.size = compact ? 7.8f : 8.5f;
    dst.color = sel ? ui::rgba(222, 234, 246, 240) : ui::rgba(142, 160, 182, 210);
    dst.font = ui::Font::kB;
    draw_fitted_text(out_ui, rx0 + 28.0f, y0 + (compact ? 24.5f : 27.0f), items_ptr[i].desc, dst, rw - 54.0f, 6.8f);
  }
}

void MultiGameShell::render_main_menu_vehicle_card(ui::List& out_ui, float cx0, float cy0, float cw, float ch,
                                                   std::string_view active_car_label) const {
  const uint32_t accent = accent_color();
  const ShellCarEntry* car = active_car();
  const bool has_thumb = (car != nullptr && car->has_thumb);
  const float thumb_w = std::min(240.0f, cw - 32.0f);
  const float thumb_h = std::round(thumb_w * 9.0f / 16.0f);
  const float y_off = has_thumb ? (thumb_h + 10.0f) : 0.0f;

  out_ui.shadow(cx0, cy0, cx0 + cw, cy0 + ch, ui::rgba(0, 0, 0, 120), 8.0f, 8.0f);
  out_ui.rect(cx0, cy0, cx0 + cw, cy0 + ch, card_bg_top(), 8.0f, card_bg_bottom());
  out_ui.frame(cx0, cy0, cx0 + cw, cy0 + ch, card_border_color(), 1.0f, 8.0f);
  out_ui.rect(cx0 + cw - 4.0f, cy0, cx0 + cw, cy0 + ch, accent, 2.0f);

  ui::TextStyle tag_st{};
  tag_st.size = 9.0f;
  tag_st.color = accent;
  tag_st.font = ui::Font::kE;
  draw_fitted_text(out_ui, cx0 + 16.0f, cy0 + 14.0f, "ACTIVE VEHICLE", tag_st, cw - 34.0f, 7.5f);

  if (has_thumb) {
    draw_car_thumbnail_banner(out_ui, cx0 + 0.5f * (cw - thumb_w), cy0 + 30.0f, thumb_w, thumb_h, car->thumb_uv,
                              nullptr);
  }

  const std::string cname =
      car ? car->display_name
          : (active_car_label.empty() ? std::string("SHOWROOM CAR") : std::string(active_car_label));
  const std::string mk = car ? (std::to_string(car->year) + " " + car->make_name) : badge_;

  float text_x = cx0 + 16.0f;
  float nm_max_w = cw - 34.0f;
  if (car != nullptr && car->has_make_logo) {
    draw_make_logo_icon(out_ui, cx0 + 16.0f, cy0 + y_off + 33.0f, 28.0f, 22.0f, car->make_logo_uv);
    text_x = cx0 + 50.0f;
    nm_max_w = cw - 68.0f;
  }

  ui::TextStyle nm_st{};
  nm_st.size = 12.5f;
  nm_st.color = ui::rgba(250, 252, 255, 255);
  nm_st.font = ui::Font::kE;
  draw_fitted_text(out_ui, text_x, cy0 + y_off + 31.0f, cname, nm_st, nm_max_w, 8.0f);

  ui::TextStyle mk_st{};
  mk_st.size = 9.5f;
  mk_st.color = profile_.vehicle_card_subtitle_color;
  mk_st.font = ui::Font::kB;
  draw_fitted_text(out_ui, text_x, cy0 + y_off + 50.0f, mk, mk_st, nm_max_w, 7.5f);

  const int pi = car ? car->current_pi : 500;
  draw_class_pi_badge(out_ui, cx0 + 16.0f, cy0 + y_off + 70.0f, 22.0f, class_letter_for_pi(game_id_, pi), pi);

  out_ui.rect(cx0 + 16.0f, cy0 + y_off + 104.0f, cx0 + cw - 16.0f, cy0 + y_off + 105.0f,
              profile_.vehicle_card_divider_color);
  const std::array<float, 5> stats = car ? car->stats_0_10 : std::array<float, 5>{6.5f, 6.2f, 6.8f, 6.4f, 6.0f};
  render_stat_bars(out_ui, cx0 + 16.0f, cy0 + y_off + 118.0f, cw - 34.0f, stats);
}

void MultiGameShell::render_main_menu_fm4_card(ui::List& out_ui, float cx0, float sy0, float cw, float vh) const {
  const float sh = std::min(176.0f, std::max(120.0f, (vh - 48.0f) - sy0));
  if (sy0 + sh > vh - 44.0f) return;

  const uint32_t accent = accent_color();
  const uint32_t secondary = secondary_color();
  out_ui.shadow(cx0, sy0, cx0 + cw, sy0 + sh, ui::rgba(0, 0, 0, 120), 8.0f, 8.0f);
  out_ui.rect(cx0, sy0, cx0 + cw, sy0 + sh, card_bg_top(), 8.0f, card_bg_bottom());
  out_ui.frame(cx0, sy0, cx0 + cw, sy0 + sh, card_border_color(), 1.0f, 8.0f);
  out_ui.rect(cx0 + cw - 4.0f, sy0, cx0 + cw, sy0 + sh, accent, 2.0f);

  ui::TextStyle stag{};
  stag.size = 9.0f;
  stag.color = secondary;
  stag.font = ui::Font::kE;
  draw_fitted_text(out_ui, cx0 + 16.0f, sy0 + 14.0f, "FM4 WORLD TOUR & AFFINITY", stag, cw - 34.0f, 7.2f);
  out_ui.rect(cx0 + 16.0f, sy0 + 32.0f, cx0 + cw - 16.0f, sy0 + 33.0f, ui::fade(secondary, 0.30));

  const int max_s = std::max(1, context_.fm4_world_tour_max_seasons);
  const int cur_s = std::clamp(context_.fm4_world_tour_season, 1, max_s);
  draw_card_kv_row(out_ui, cx0, cw, sy0 + 44.0f, "WORLD TOUR",
                   "SEASON " + std::to_string(cur_s) + "/" + std::to_string(max_s), secondary,
                   ui::rgba(248, 250, 255, 255), 8.8f, 9.5f);

  std::string aff_val = "LV " + std::to_string(context_.fm4_affinity_level);
  if (context_.fm4_affinity_discount_pct >= 100) {
    aff_val += " (100% FREE)";
  } else if (context_.fm4_affinity_discount_pct > 0) {
    aff_val += " (-" + std::to_string(context_.fm4_affinity_discount_pct) + "%)";
  }
  const std::string aff_lbl =
      context_.fm4_affinity_make.empty() ? std::string("AFFINITY") : upper_ascii(context_.fm4_affinity_make);
  draw_card_kv_row(
      out_ui, cx0, cw, sy0 + 70.0f, aff_lbl, aff_val, secondary,
      context_.fm4_affinity_discount_pct >= 100 ? ui::rgba(116, 236, 158, 255) : ui::rgba(252, 212, 86, 255), 8.8f,
      9.5f);

  const std::string rivals_txt =
      context_.fm4_rivals_summary.empty() ? std::string("RIVALS READY") : upper_ascii(context_.fm4_rivals_summary);
  draw_card_kv_row(out_ui, cx0, cw, sy0 + 96.0f, "RIVALS", rivals_txt, secondary, ui::rgba(224, 234, 246, 245), 8.8f,
                   9.5f);

  const float loy_y0 = sy0 + sh - 40.0f;
  const float loy_y1 = sy0 + sh - 14.0f;
  out_ui.rect(cx0 + 16.0f, loy_y0, cx0 + cw - 16.0f, loy_y1,
              context_.fm4_loyalty_imported ? ui::fade(accent, 0.34) : ui::rgba(28, 36, 50, 220), 4.0f);
  out_ui.frame(cx0 + 16.0f, loy_y0, cx0 + cw - 16.0f, loy_y1,
               context_.fm4_loyalty_imported ? accent : ui::fade(secondary, 0.30), 1.0f, 4.0f);
  ui::TextStyle lst{};
  lst.size = 8.8f;
  lst.color = context_.fm4_loyalty_imported ? ui::rgba(255, 255, 255, 255) : secondary;
  lst.align = ui::Align::kCenter;
  lst.font = ui::Font::kB;
  draw_fitted_text(out_ui, cx0 + 0.5f * cw, loy_y0 + 8.5f,
                   context_.fm4_loyalty_imported ? "FM3 LOYALTY REWARDS ACTIVE" : "FM3 LOYALTY AVAILABLE", lst,
                   cw - 44.0f, 7.2f);
}

void MultiGameShell::render_main_menu_fh2_card(ui::List& out_ui, float cx0, float sy0, float cw, float vh) const {
  const float sh = std::min(162.0f, std::max(118.0f, (vh - 48.0f) - sy0));
  if (sy0 + sh > vh - 44.0f) return;

  const uint32_t accent = accent_color();
  const std::string wb_name =
      context_.fh2_wristband_name.empty() ? std::string("YELLOW WRISTBAND") : upper_ascii(context_.fh2_wristband_name);
  const uint32_t wb_col = fh2_wristband_color(wb_name);
  const BarnFindCounts bf = compute_barn_find_counts(fh2_barn_finds_);
  const uint32_t kcol = ui::rgba(164, 184, 206, 235);

  out_ui.shadow(cx0, sy0, cx0 + cw, sy0 + sh, ui::rgba(0, 0, 0, 120), 8.0f, 8.0f);
  out_ui.rect(cx0, sy0, cx0 + cw, sy0 + sh, card_bg_top(), 8.0f, card_bg_bottom());
  out_ui.frame(cx0, sy0, cx0 + cw, sy0 + sh, card_border_color(), 1.0f, 8.0f);
  out_ui.rect(cx0 + cw - 4.0f, sy0, cx0 + cw, sy0 + sh, accent, 2.0f);

  ui::TextStyle stag{};
  stag.size = 9.0f;
  stag.color = accent;
  stag.font = ui::Font::kE;
  draw_fitted_text(out_ui, cx0 + 16.0f, sy0 + 11.0f, "HORIZON FESTIVAL STATUS", stag, cw - 34.0f, 7.2f);
  out_ui.rect(cx0 + 16.0f, sy0 + 26.0f, cx0 + cw - 16.0f, sy0 + 27.0f, ui::rgba(255, 255, 255, 28));

  draw_card_kv_row(out_ui, cx0, cw, sy0 + 34.0f, "WRISTBAND", wb_name, kcol, wb_col, 8.4f, 9.0f);

  char pk_buf[48];
  std::snprintf(pk_buf, sizeof(pk_buf), "%d SP  (%zu/25)", context_.fh2_skill_points,
                fh2_perk_unlocked_count(context_.fh2_perks_mask));
  draw_card_kv_row(out_ui, cx0, cw, sy0 + 54.0f, "SKILL PERKS", pk_buf, kcol, ui::rgba(118, 238, 255, 255), 8.4f, 9.0f);

  char bl_buf[48];
  std::snprintf(bl_buf, sizeof(bl_buf), "%d/%d  -  %d CHAMPS", context_.fh2_bucket_lists_done,
                context_.fh2_bucket_lists_total, context_.fh2_championships_done);
  draw_card_kv_row(out_ui, cx0, cw, sy0 + 74.0f, "BUCKET LISTS", bl_buf, kcol, ui::rgba(242, 246, 252, 248), 8.4f,
                   9.0f);

  char bf_buf[48];
  if (bf.ready > 0) {
    std::snprintf(bf_buf, sizeof(bf_buf), "%zu/%zu (%zu READY)", bf.found, bf.total, bf.ready);
  } else {
    std::snprintf(bf_buf, sizeof(bf_buf), "%zu/%zu", bf.found, bf.total);
  }
  draw_card_kv_row(out_ui, cx0, cw, sy0 + 94.0f, "BARN FINDS", bf_buf, kcol,
                   bf.ready > 0 ? ui::rgba(116, 238, 158, 255) : ui::rgba(252, 212, 86, 250), 8.4f, 9.0f);

  const float ws_y0 = sy0 + sh - 34.0f;
  const float ws_y1 = sy0 + sh - 10.0f;
  const bool has_ws = (context_.fh2_pending_wheelspins > 0);
  out_ui.rect(cx0 + 16.0f, ws_y0, cx0 + cw - 16.0f, ws_y1,
              has_ws ? ui::rgba(232, 48, 128, 205) : ui::rgba(28, 36, 50, 220), 4.0f,
              has_ws ? ui::rgba(246, 152, 24, 205) : ui::rgba(28, 36, 50, 220));
  ui::TextStyle wst{};
  wst.size = 8.6f;
  wst.color = has_ws ? ui::rgba(255, 255, 255, 255) : ui::rgba(164, 184, 206, 230);
  wst.align = ui::Align::kCenter;
  wst.font = ui::Font::kD;
  char ws_buf[64];
  if (has_ws) {
    std::snprintf(ws_buf, sizeof(ws_buf), "HORIZON WHEELSPINS READY: %d", context_.fh2_pending_wheelspins);
  } else {
    std::snprintf(ws_buf, sizeof(ws_buf), "NO PENDING WHEELSPINS");
  }
  draw_fitted_text(out_ui, cx0 + 0.5f * cw, ws_y0 + 7.5f, ws_buf, wst, cw - 44.0f, 7.0f);
}

void MultiGameShell::render_main_menu(ui::List& out_ui, float vw, float vh, std::string_view active_car_label) const {
  const float rx0 = 20.0f;
  const float ry0 = 68.0f;
  const float rw = std::min(372.0f, vw * 0.31f);
  const float ry1 = vh - 48.0f;
  render_main_menu_rail(out_ui, rx0, ry0, rw, ry1);

  char fbuf[96];
  if (profile_.has_barn_finds) {
    const BarnFindCounts bf = compute_barn_find_counts(fh2_barn_finds_);
    size_t done_cnt = 0;
    size_t total_cnt = 0;
    if (has_fh2_career_events()) {
      total_cnt = fh2_career_events_.size();
      for (const auto& ev : fh2_career_events_) {
        if (ev.completed) ++done_cnt;
      }
    } else {
      total_cnt = events_.size();
      for (const auto& ev : events_) {
        if (ev.completed) ++done_cnt;
      }
    }
    std::snprintf(fbuf, sizeof(fbuf), "BARN FINDS: %zu/%zu   CAREER: %zu/%zu", bf.found, bf.total, done_cnt, total_cnt);
  } else {
    size_t done_cnt = 0;
    for (const auto& ev : events_) {
      if (ev.completed) ++done_cnt;
    }
    std::snprintf(fbuf, sizeof(fbuf), "LIVERY: %s   EVENTS: %zu/%zu", upper_ascii(active_livery()).c_str(), done_cnt,
                  events_.size());
  }
  ui::TextStyle fst{};
  fst.size = 9.0f;
  fst.color = profile_.main_menu_footer_color;
  fst.font = ui::Font::kB;
  out_ui.rect(rx0 + 14.0f, ry1 - 34.0f, rx0 + rw - 14.0f, ry1 - 10.0f, ui::rgba(24, 32, 46, 220), 4.0f);
  draw_fitted_text(out_ui, rx0 + 24.0f, ry1 - 26.0f, fbuf, fst, rw - 48.0f, 7.5f);

  const ShellCarEntry* car = active_car();
  const float cw = std::min(284.0f, vw * 0.24f);
  const float cx0 = vw - 20.0f - cw;
  const float cy0 = 68.0f;
  const bool has_thumb = (car != nullptr && car->has_thumb);
  const float thumb_w = std::min(240.0f, cw - 32.0f);
  const float ch = 282.0f + (has_thumb ? (std::round(thumb_w * 9.0f / 16.0f) + 10.0f) : 0.0f);
  if (cx0 <= rx0 + rw + 120.0f) return;

  render_main_menu_vehicle_card(out_ui, cx0, cy0, cw, ch, active_car_label);
  if (profile_.has_rivals_panel) {
    render_main_menu_fm4_card(out_ui, cx0, cy0 + ch + 14.0f, cw, vh);
  }
  if (profile_.has_wristband_progression) {
    render_main_menu_fh2_card(out_ui, cx0, cy0 + ch + 14.0f, cw, vh);
  }
}

}  // namespace carview
