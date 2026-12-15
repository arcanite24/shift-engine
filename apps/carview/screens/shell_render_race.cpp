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

struct AssistRowView {
  const char* name;
  std::string value;
  std::string bonus_hint;
  bool active_off_bonus;
};

void draw_assist_rows(ui::List& out_ui, const AssistRowView* rows, size_t count, size_t cursor, float rx0, float a_y0,
                      float col_w, float a_step, float a_h, uint32_t accent, bool compact) {
  for (size_t i = 0; i < count; ++i) {
    const float y0 = a_y0 + static_cast<float>(i) * a_step;
    const bool sel = (cursor == i);
    out_ui.rect(rx0, y0, rx0 + col_w, y0 + a_h, sel ? ui::fade(accent, 0.28) : ui::rgba(255, 255, 255, 10), 5.0f);
    if (sel) {
      out_ui.rect(rx0, y0, rx0 + 4.0f, y0 + a_h, accent, 2.0f);
      out_ui.frame(rx0, y0, rx0 + col_w, y0 + a_h, ui::fade(accent, 0.72), 1.0f, 5.0f);
    }

    ui::TextStyle nst{};
    nst.size = compact ? 10.0f : 10.5f;
    nst.color = sel ? ui::rgba(255, 255, 255, 255) : ui::rgba(214, 224, 238, 240);
    nst.font = ui::Font::kE;
    draw_fitted_text(out_ui, rx0 + 14.0f, y0 + (compact ? 7.0f : 10.0f), rows[i].name, nst,
                     col_w - (compact ? 148.0f : 122.0f), compact ? 7.8f : 8.0f);

    ui::TextStyle hst{};
    hst.size = compact ? 8.2f : 8.5f;
    hst.color = rows[i].active_off_bonus ? ui::rgba(116, 236, 158, 245) : ui::rgba(146, 166, 188, 220);
    hst.font = ui::Font::kD;
    draw_fitted_text(out_ui, rx0 + 14.0f, y0 + (compact ? 24.0f : 29.0f), rows[i].bonus_hint, hst,
                     col_w - (compact ? 148.0f : 122.0f), compact ? 7.0f : 7.2f);

    ui::TextStyle vst{};
    vst.size = compact ? 10.0f : 11.0f;
    vst.color = sel ? ui::rgba(252, 212, 86, 255) : ui::rgba(236, 242, 250, 250);
    vst.align = ui::Align::kRight;
    vst.font = ui::Font::kD;
    const std::string val_disp = sel ? ("< " + rows[i].value + " >") : rows[i].value;
    draw_fitted_text(out_ui, rx0 + col_w - 14.0f, y0 + (compact ? 15.0f : 17.5f), val_disp, vst,
                     compact ? 134.0f : 102.0f, compact ? 7.2f : 8.0f);
  }
}

}  // namespace

void MultiGameShell::render_pre_race_grid(ui::List& out_ui, float lx0, float body_y0, float col_w,
                                          float body_y1) const {
  const uint32_t accent = accent_color();
  const ShellEventEntry* ev = selected_event();
  const ShellCarEntry* car = active_car();

  ui::TextStyle sec_st{};
  sec_st.size = 10.5f;
  sec_st.color = accent;
  sec_st.font = ui::Font::kE;
  draw_fitted_text(out_ui, lx0, body_y0, "STARTING GRID (8 CARS)", sec_st, col_w, 8.0f);

  static constexpr std::array<const char*, 8> kRivalNames = {
      "M. ROSSI", "A. TAKAHASHI", "L. LAURENT", "D. VANCE", "K. WEBER", "S. MORETTI", "PLAYER", "R. SATO",
  };
  const int player_pi = active_car_pi();
  const float grid_y0 = body_y0 + 24.0f;
  const float grid_step = 46.0f;
  const float grid_h = 40.0f;
  for (size_t i = 0; i < 8; ++i) {
    const float y0 = grid_y0 + static_cast<float>(i) * grid_step;
    if (y0 + grid_h > body_y1 - 48.0f) break;
    const bool is_player = (i == 6);
    out_ui.rect(lx0, y0, lx0 + col_w, y0 + grid_h, is_player ? ui::fade(accent, 0.28) : ui::rgba(255, 255, 255, 10),
                4.0f);
    if (is_player) out_ui.rect(lx0, y0, lx0 + 4.0f, y0 + grid_h, accent, 2.0f);

    char pstr[16];
    std::snprintf(pstr, sizeof(pstr), "P%zu", i + 1);
    ui::TextStyle pst{};
    pst.size = 11.0f;
    pst.color = is_player ? ui::rgba(255, 255, 255, 255) : ui::rgba(164, 182, 204, 235);
    pst.font = ui::Font::kD;
    draw_fitted_text(out_ui, lx0 + 12.0f, y0 + 13.0f, pstr, pst, 28.0f, 8.0f);

    float drv_x = lx0 + 44.0f;
    float drv_max_w = col_w - 134.0f;
    if (is_player && car != nullptr && car->has_make_logo) {
      draw_make_logo_icon(out_ui, lx0 + 42.0f, y0 + 10.0f, 24.0f, 20.0f, car->make_logo_uv);
      drv_x = lx0 + 72.0f;
      drv_max_w = col_w - 164.0f;
    }

    const std::string drv = is_player ? (std::string("PLAYER - ") + (car ? car->display_name : std::string("ACTIVE")))
                                      : std::string(kRivalNames[i]);
    ui::TextStyle dst{};
    dst.size = 10.0f;
    dst.color = is_player ? ui::rgba(255, 255, 255, 255) : ui::rgba(216, 226, 240, 235);
    dst.font = ui::Font::kB;
    draw_fitted_text(out_ui, drv_x, y0 + 13.5f, drv, dst, drv_max_w, 7.5f);

    const int rival_pi = std::clamp(player_pi + (6 - static_cast<int>(i)) * 4, 100, 999);
    draw_class_pi_badge(out_ui, lx0 + col_w - 88.0f, y0 + 10.0f, 20.0f, class_letter_for_pi(game_id_, rival_pi),
                        rival_pi);
  }

  const uint64_t base_cr = ev ? ev->reward_cr : 15000u;
  const uint64_t est_cr = base_cr + (base_cr * static_cast<uint64_t>(assist_cr_bonus_pct())) / 100u;
  out_ui.rect(lx0, body_y1 - 40.0f, lx0 + col_w, body_y1, ui::rgba(22, 30, 44, 230), 4.0f);
  ui::TextStyle pay_k{};
  pay_k.size = 9.5f;
  pay_k.color = ui::rgba(170, 188, 210, 235);
  pay_k.font = ui::Font::kB;
  draw_fitted_text(out_ui, lx0 + 12.0f, body_y1 - 25.0f, "EST. 1ST PLACE PAYOUT", pay_k, col_w * 0.52f, 7.5f);
  ui::TextStyle pay_v{};
  pay_v.size = 11.5f;
  pay_v.color = ui::rgba(252, 212, 86, 255);
  pay_v.align = ui::Align::kRight;
  pay_v.font = ui::Font::kD;
  draw_fitted_text(out_ui, lx0 + col_w - 12.0f, body_y1 - 26.0f, format_credits(est_cr), pay_v, col_w * 0.44f, 8.0f);
}

void MultiGameShell::render_pre_race_assists(ui::List& out_ui, float rx0, float body_y0, float col_w,
                                             float body_y1) const {
  const uint32_t accent = accent_color();
  const int bonus_pct = assist_cr_bonus_pct();

  const float ptab_w = 0.5f * (col_w - 6.0f);
  for (int pt = 0; pt < 2; ++pt) {
    const float tx0 = rx0 + static_cast<float>(pt) * (ptab_w + 6.0f);
    const bool active = (prerace_tab_ == pt);
    out_ui.rect(tx0, body_y0 - 2.0f, tx0 + ptab_w, body_y0 + 20.0f, active ? accent : ui::rgba(28, 36, 50, 220), 4.0f);
    ui::TextStyle ptst{};
    ptst.size = 9.5f;
    ptst.color = active ? ui::rgba(255, 255, 255, 255) : ui::rgba(176, 192, 212, 230);
    ptst.align = ui::Align::kCenter;
    ptst.font = ui::Font::kE;
    draw_fitted_text(out_ui, tx0 + 0.5f * ptab_w, body_y0 + 4.0f, pt == 0 ? "ASSISTS (TAB)" : "DIFFICULTY (TAB)", ptst,
                     ptab_w - 10.0f, 7.2f);
  }

  const float a_y0 = body_y0 + 26.0f;
  const float btn_y0 = body_y1 - 68.0f;
  float sum_y0 = a_y0 + 4.0f * 56.0f + 8.0f;

  if (prerace_tab_ == 0) {
    const std::array<AssistRowView, 4> rows = {{
        {"ABS BRAKING", assists_.abs ? "ON" : "OFF", assists_.abs ? "+0% CR" : "+10% CR", !assists_.abs},
        {"TRACTION CONTROL (TCS)", assists_.tcs ? "ON" : "OFF", assists_.tcs ? "+0% CR" : "+10% CR", !assists_.tcs},
        {"STABILITY (STM)", assists_.stm ? "ON" : "OFF", assists_.stm ? "+0% CR" : "+10% CR", !assists_.stm},
        {"BRAKING LINE", suggested_line_label(assists_.suggested_line),
         assists_.suggested_line == SuggestedLineMode::kOff
             ? "+10% CR"
             : (assists_.suggested_line == SuggestedLineMode::kBrakingOnly ? "+5% CR" : "+0% CR"),
         assists_.suggested_line != SuggestedLineMode::kFull},
    }};
    draw_assist_rows(out_ui, rows.data(), rows.size(), prerace_cursor_, rx0, a_y0, col_w, 56.0f, 48.0f, accent, false);
  } else {
    const ShiftingMode sm = assists_.effective_shifting_mode();
    const int ai_tier = std::clamp(static_cast<int>(assists_.ai_difficulty), 0, 7);
    const std::array<AssistRowView, 5> rows = {{
        {"STEERING MODE", steering_assist_mode_name(assists_.steering_mode),
         assists_.steering_mode == SteeringAssistMode::kSimulation
             ? "+10% CR"
             : (assists_.steering_mode == SteeringAssistMode::kNormal ? "+5% CR" : "+0% CR"),
         assists_.steering_mode != SteeringAssistMode::kAssisted},
        {"SHIFTING MODE", shifting_mode_name(sm),
         sm == ShiftingMode::kManualWithClutch ? "+10% CR" : (sm == ShiftingMode::kManual ? "+5% CR" : "+0% CR"),
         sm != ShiftingMode::kAutomatic},
        {"DAMAGE & WEAR", damage_mode_name(assists_.damage_mode),
         assists_.damage_mode == DamageMode::kSimulation
             ? "+10% CR"
             : (assists_.damage_mode == DamageMode::kCosmetic ? "+5% CR" : "+0% CR"),
         assists_.damage_mode != DamageMode::kNone},
        {"REWIND", assists_.rewind_enabled ? "ON" : "OFF", assists_.rewind_enabled ? "+0% CR" : "+15% CR",
         !assists_.rewind_enabled},
        {"DRIVATAR AI", ai_difficulty_name(static_cast<uint8_t>(ai_tier)), "+" + std::to_string(ai_tier * 5) + "% CR",
         ai_tier > 0},
    }};
    sum_y0 = a_y0 + 5.0f * 48.0f + 6.0f;
    draw_assist_rows(out_ui, rows.data(), rows.size(), prerace_cursor_, rx0, a_y0, col_w, 48.0f, 42.0f, accent, true);
  }

  if (btn_y0 - sum_y0 >= 44.0f) {
    out_ui.rect(rx0, sum_y0, rx0 + col_w, btn_y0 - 12.0f, ui::rgba(22, 30, 44, 225), 5.0f);
    char sbuf[64];
    std::snprintf(sbuf, sizeof(sbuf), "DIFFICULTY BONUS: +%d%% CR", bonus_pct);
    ui::TextStyle sst{};
    sst.size = 11.5f;
    sst.color = ui::rgba(116, 236, 158, 255);
    sst.font = ui::Font::kD;
    draw_fitted_text(out_ui, rx0 + 14.0f, sum_y0 + 12.0f, sbuf, sst, col_w - 28.0f, 8.5f);

    ui::TextStyle s2{};
    s2.size = 8.8f;
    s2.color = ui::rgba(168, 186, 208, 235);
    s2.font = ui::Font::kB;
    const std::string detail_line = std::string(steering_assist_mode_name(assists_.steering_mode)) + " - " +
                                    shifting_mode_name(assists_.effective_shifting_mode()) +
                                    " - AI: " + ai_difficulty_name(assists_.ai_difficulty);
    draw_fitted_text(out_ui, rx0 + 14.0f, sum_y0 + 31.0f, detail_line, s2, col_w - 28.0f, 7.2f);
  }

  const size_t start_row = (prerace_tab_ == 0) ? 4u : 5u;
  const bool start_sel = (prerace_cursor_ == start_row);
  out_ui.rect(rx0, btn_y0, rx0 + col_w, body_y1, start_sel ? accent : ui::rgba(36, 46, 62, 235), 6.0f);
  if (start_sel) out_ui.frame(rx0, btn_y0, rx0 + col_w, body_y1, ui::rgba(255, 255, 255, 190), 2.0f, 6.0f);
  ui::TextStyle st_title{};
  st_title.size = 16.0f;
  st_title.color = ui::rgba(255, 255, 255, 255);
  st_title.align = ui::Align::kCenter;
  st_title.font = ui::Font::kE;
  draw_fitted_text(out_ui, rx0 + 0.5f * col_w, btn_y0 + 16.0f, "START RACE", st_title, col_w - 24.0f, 11.0f);

  ui::TextStyle st_sub{};
  st_sub.size = 9.5f;
  st_sub.color = ui::rgba(250, 242, 234, 235);
  st_sub.align = ui::Align::kCenter;
  st_sub.font = ui::Font::kB;
  draw_fitted_text(out_ui, rx0 + 0.5f * col_w, btn_y0 + 42.0f, "PRESS ENTER TO LAUNCH ON GRID", st_sub, col_w - 24.0f,
                   7.5f);
}

void MultiGameShell::render_pre_race(ui::List& out_ui, float vw, float vh, std::string_view track_label) const {
  const uint32_t accent = accent_color();
  const ShellEventEntry* ev = selected_event();

  const float mw = std::min(808.0f, vw - 48.0f);
  const float mh = std::min(556.0f, vh - 120.0f);
  const float mx0 = 0.5f * (vw - mw);
  const float my0 = 0.5f * (vh - mh) + 10.0f;
  const float mx1 = mx0 + mw;
  const float my1 = my0 + mh;

  out_ui.shadow(mx0, my0, mx1, my1, ui::rgba(0, 0, 0, 155), 10.0f, 8.0f);
  out_ui.rect(mx0, my0, mx1, my1, ui::rgba(12, 17, 27, 240), 10.0f, ui::rgba(9, 13, 21, 246));
  out_ui.frame(mx0, my0, mx1, my1, ui::rgba(255, 255, 255, 38), 1.0f, 10.0f);

  const float hdr_h = 64.0f;
  out_ui.rect(mx0, my0, mx1, my0 + hdr_h, accent, 8.0f, ui::fade(accent, 0.80));
  out_ui.rect(mx0, my0 + hdr_h - 8.0f, mx1, my0 + hdr_h, ui::fade(accent, 0.85));

  const std::string ev_title = ev ? ev->title : std::string(profile_.default_event_fallback_title);
  const std::string ev_sub =
      ev ? ev->subtitle : (std::string(track_label.empty() ? "CIRCUIT" : track_label) + " - 3 LAPS");
  ui::TextStyle h1{};
  h1.size = 15.5f;
  h1.color = ui::rgba(255, 255, 255, 255);
  h1.font = ui::Font::kE;
  draw_fitted_text(out_ui, mx0 + 22.0f, my0 + 12.0f, ev_title, h1, mw - 240.0f, 10.5f);

  ui::TextStyle h2{};
  h2.size = 10.0f;
  h2.color = ui::rgba(255, 244, 236, 235);
  h2.font = ui::Font::kB;
  draw_fitted_text(out_ui, mx0 + 22.0f, my0 + 36.0f, ev_sub, h2, mw - 240.0f, 7.8f);

  char bbuf[40];
  std::snprintf(bbuf, sizeof(bbuf), "ASSISTS +%d%% CR", assist_cr_bonus_pct());
  out_ui.rect(mx1 - 184.0f, my0 + 16.0f, mx1 - 20.0f, my0 + 48.0f, ui::rgba(12, 16, 24, 210), 5.0f);
  ui::TextStyle bst{};
  bst.size = 11.0f;
  bst.color = ui::rgba(252, 216, 92, 255);
  bst.align = ui::Align::kCenter;
  bst.font = ui::Font::kD;
  draw_fitted_text(out_ui, mx1 - 102.0f, my0 + 26.0f, bbuf, bst, 152.0f, 8.0f);

  const float body_y0 = my0 + hdr_h + 18.0f;
  const float body_y1 = my1 - 18.0f;
  const float col_gap = 28.0f;
  const float col_w = 0.5f * (mw - 44.0f - col_gap);
  const float lx0 = mx0 + 22.0f;
  const float rx0 = lx0 + col_w + col_gap;
  const float div_x = lx0 + col_w + 0.5f * col_gap;
  out_ui.rect(div_x, body_y0, div_x + 1.0f, body_y1, ui::rgba(255, 255, 255, 28));

  render_pre_race_grid(out_ui, lx0, body_y0, col_w, body_y1);
  render_pre_race_assists(out_ui, rx0, body_y0, col_w, body_y1);
}

void MultiGameShell::render_post_race_standings(ui::List& out_ui, float lx0, float body_y0, float left_w,
                                                float body_y1) const {
  const uint32_t accent = accent_color();
  ui::TextStyle sec_st{};
  sec_st.size = 10.5f;
  sec_st.color = accent;
  sec_st.font = ui::Font::kE;
  draw_fitted_text(out_ui, lx0, body_y0, "PODIUM STANDINGS", sec_st, left_w, 8.0f);

  std::vector<std::string> rows = post_race_.standings_rows;
  if (rows.empty()) {
    const uint32_t n = std::clamp(post_race_.total_racers, 1u, 8u);
    for (uint32_t i = 1; i <= n; ++i) {
      char rbuf[96];
      const double lap_t = post_race_.best_lap_s + static_cast<double>(i - 1) * 1.15;
      std::snprintf(rbuf, sizeof(rbuf), "%u. %s - %s", i, (i == post_race_.finish_position) ? "PLAYER" : "RIVAL DRIVER",
                    format_lap_time(lap_t).c_str());
      rows.emplace_back(rbuf);
    }
  }

  const float st_y0 = body_y0 + 24.0f;
  const float st_step = 45.0f;
  const float st_h = 39.0f;
  for (size_t i = 0; i < rows.size() && i < 8; ++i) {
    const float y0 = st_y0 + static_cast<float>(i) * st_step;
    if (y0 + st_h > body_y1 - 54.0f) break;
    const std::string up = upper_ascii(rows[i]);
    const bool is_player = (up.find("PLAYER") != std::string::npos) || ((i + 1) == post_race_.finish_position);
    out_ui.rect(lx0, y0, lx0 + left_w, y0 + st_h, is_player ? ui::fade(accent, 0.28) : ui::rgba(255, 255, 255, 10),
                4.0f);
    if (is_player) out_ui.rect(lx0, y0, lx0 + 4.0f, y0 + st_h, accent, 2.0f);
    ui::TextStyle rst{};
    rst.size = 10.0f;
    rst.color = is_player ? ui::rgba(255, 255, 255, 255) : ui::rgba(216, 226, 240, 238);
    rst.font = ui::Font::kB;
    draw_fitted_text(out_ui, lx0 + 12.0f, y0 + 13.5f, rows[i], rst, left_w - 24.0f, 7.8f);
  }

  out_ui.rect(lx0, body_y1 - 44.0f, lx0 + left_w, body_y1, ui::rgba(22, 30, 44, 232), 5.0f);
  ui::TextStyle lap_st{};
  lap_st.size = 10.5f;
  lap_st.color = ui::rgba(242, 246, 252, 250);
  lap_st.font = ui::Font::kD;
  draw_fitted_text(out_ui, lx0 + 12.0f, body_y1 - 28.0f, "BEST LAP: " + format_lap_time(post_race_.best_lap_s), lap_st,
                   left_w * 0.62f, 8.0f);

  ui::TextStyle cln_st{};
  cln_st.size = 10.0f;
  cln_st.color = post_race_.clean_lap ? ui::rgba(110, 236, 152, 255) : ui::rgba(246, 184, 62, 250);
  cln_st.align = ui::Align::kRight;
  cln_st.font = ui::Font::kD;
  draw_fitted_text(out_ui, lx0 + left_w - 12.0f, body_y1 - 28.0f, post_race_.clean_lap ? "CLEAN LAP" : "DIRTY LAP",
                   cln_st, left_w * 0.32f, 7.8f);
}

void MultiGameShell::render_post_race_rewards(ui::List& out_ui, float rx0, float body_y0, float right_w,
                                              float body_y1) const {
  const uint32_t accent = accent_color();
  ui::TextStyle sec_st{};
  sec_st.size = 10.5f;
  sec_st.color = accent;
  sec_st.font = ui::Font::kE;

  const float cr_card_h = 166.0f;
  out_ui.rect(rx0, body_y0, rx0 + right_w, body_y0 + cr_card_h, ui::rgba(20, 27, 40, 232), 6.0f);
  draw_fitted_text(out_ui, rx0 + 14.0f, body_y0 + 12.0f, "CREDITS EARNED", sec_st, right_w - 28.0f, 8.0f);

  auto draw_cr_line = [&](float y, const char* lbl, uint64_t val, uint32_t col, float sz) {
    ui::TextStyle kst{};
    kst.size = sz;
    kst.color = ui::rgba(182, 198, 218, 240);
    kst.font = ui::Font::kB;
    draw_fitted_text(out_ui, rx0 + 14.0f, y, lbl, kst, right_w * 0.48f, 7.5f);
    ui::TextStyle vst{};
    vst.size = sz;
    vst.color = col;
    vst.align = ui::Align::kRight;
    vst.font = ui::Font::kD;
    draw_fitted_text(out_ui, rx0 + right_w - 14.0f, y, "+" + format_credits(val), vst, right_w * 0.44f, 8.0f);
  };
  const uint64_t total_cr = post_race_.base_cr + post_race_.assist_bonus_cr + post_race_.clean_bonus_cr;
  draw_cr_line(body_y0 + 38.0f, "BASE PAYOUT", post_race_.base_cr, ui::rgba(240, 244, 252, 245), 10.0f);
  draw_cr_line(body_y0 + 64.0f, "DIFFICULTY BONUS", post_race_.assist_bonus_cr, ui::rgba(116, 236, 158, 250), 10.0f);
  draw_cr_line(body_y0 + 90.0f, "CLEAN LAP BONUS", post_race_.clean_bonus_cr, ui::rgba(124, 216, 252, 250), 10.0f);
  out_ui.rect(rx0 + 14.0f, body_y0 + 114.0f, rx0 + right_w - 14.0f, body_y0 + 115.0f, ui::rgba(255, 255, 255, 36));
  draw_cr_line(body_y0 + 128.0f, "TOTAL CREDITS", total_cr, ui::rgba(252, 212, 86, 255), 12.5f);

  const float xp_y0 = body_y0 + cr_card_h + 14.0f;
  const float xp_h = 98.0f;
  out_ui.rect(rx0, xp_y0, rx0 + right_w, xp_y0 + xp_h, ui::rgba(20, 27, 40, 232), 6.0f);
  draw_fitted_text(out_ui, rx0 + 14.0f, xp_y0 + 12.0f, "DRIVER PROGRESSION", sec_st, right_w - 28.0f, 8.0f);

  char lv_txt[48], xp_txt[48];
  std::snprintf(lv_txt, sizeof(lv_txt), "DRIVER LEVEL %u", post_race_.driver_level);
  std::snprintf(xp_txt, sizeof(xp_txt), "+%s XP", format_number_commas(post_race_.xp_earned).c_str());
  ui::TextStyle lvs{};
  lvs.size = 11.5f;
  lvs.color = ui::rgba(248, 250, 255, 255);
  lvs.font = ui::Font::kD;
  draw_fitted_text(out_ui, rx0 + 14.0f, xp_y0 + 36.0f, lv_txt, lvs, right_w * 0.56f, 8.5f);
  ui::TextStyle xps{};
  xps.size = 11.0f;
  xps.color = ui::rgba(124, 216, 252, 255);
  xps.align = ui::Align::kRight;
  xps.font = ui::Font::kD;
  draw_fitted_text(out_ui, rx0 + right_w - 14.0f, xp_y0 + 36.0f, xp_txt, xps, right_w * 0.36f, 8.0f);

  const float bx0 = rx0 + 14.0f;
  const float bx1 = rx0 + right_w - 14.0f;
  const float by = xp_y0 + 66.0f;
  const float prog = std::clamp(post_race_.level_progress_01, 0.0f, 1.0f);
  out_ui.rect(bx0, by, bx1, by + 12.0f, ui::rgba(38, 48, 66, 235), 4.0f);
  if (prog > 0.005f) out_ui.rect(bx0, by, bx0 + (bx1 - bx0) * prog, by + 12.0f, accent, 4.0f);

  const float af_y0 = xp_y0 + xp_h + 14.0f;
  const float btn_y0 = body_y1 - 64.0f;
  const float af_h = std::max(54.0f, btn_y0 - af_y0 - 14.0f);
  out_ui.rect(rx0, af_y0, rx0 + right_w, af_y0 + af_h, ui::rgba(20, 27, 40, 232), 6.0f);
  draw_fitted_text(out_ui, rx0 + 14.0f, af_y0 + 12.0f, profile_.post_race_affinity_header, sec_st, right_w - 28.0f,
                   8.0f);
  const std::string af_line =
      shell_titles::format_post_race_affinity_line(profile_, post_race_.car_level, post_race_.affinity_discount_pct);
  ui::TextStyle af_st{};
  af_st.size = 10.0f;
  af_st.color = ui::rgba(232, 240, 250, 245);
  af_st.font = ui::Font::kB;
  draw_fitted_text(out_ui, rx0 + 14.0f, af_y0 + 36.0f, af_line, af_st, right_w - 28.0f, 7.5f);

  out_ui.rect(rx0, btn_y0, rx0 + right_w, body_y1, accent, 6.0f);
  out_ui.frame(rx0, btn_y0, rx0 + right_w, body_y1, ui::rgba(255, 255, 255, 190), 2.0f, 6.0f);
  ui::TextStyle btit{};
  btit.size = 14.5f;
  btit.color = ui::rgba(255, 255, 255, 255);
  btit.align = ui::Align::kCenter;
  btit.font = ui::Font::kE;
  draw_fitted_text(out_ui, rx0 + 0.5f * right_w, btn_y0 + 16.0f, "SAVE & CONTINUE", btit, right_w - 24.0f, 10.0f);

  ui::TextStyle bsub{};
  bsub.size = 9.0f;
  bsub.color = ui::rgba(252, 244, 236, 235);
  bsub.align = ui::Align::kCenter;
  bsub.font = ui::Font::kB;
  draw_fitted_text(out_ui, rx0 + 0.5f * right_w, btn_y0 + 40.0f, "PRESS ENTER TO CLAIM REWARDS & SAVE", bsub,
                   right_w - 24.0f, 7.2f);
}

void MultiGameShell::render_post_race(ui::List& out_ui, float vw, float vh) const {
  const uint32_t accent = accent_color();
  const float mw = std::min(840.0f, vw - 48.0f);
  const float mh = std::min(568.0f, vh - 116.0f);
  const float mx0 = 0.5f * (vw - mw);
  const float my0 = 0.5f * (vh - mh) + 10.0f;
  const float mx1 = mx0 + mw;
  const float my1 = my0 + mh;

  out_ui.shadow(mx0, my0, mx1, my1, ui::rgba(0, 0, 0, 155), 10.0f, 8.0f);
  out_ui.rect(mx0, my0, mx1, my1, ui::rgba(12, 17, 27, 242), 10.0f, ui::rgba(9, 13, 21, 248));
  out_ui.frame(mx0, my0, mx1, my1, ui::rgba(255, 255, 255, 38), 1.0f, 10.0f);

  const float hdr_h = 66.0f;
  out_ui.rect(mx0, my0, mx1, my0 + hdr_h, accent, 8.0f, ui::fade(accent, 0.80));
  out_ui.rect(mx0, my0 + hdr_h - 8.0f, mx1, my0 + hdr_h, ui::fade(accent, 0.85));

  ui::TextStyle h1{};
  h1.size = 16.0f;
  h1.color = ui::rgba(255, 255, 255, 255);
  h1.font = ui::Font::kE;
  draw_fitted_text(out_ui, mx0 + 22.0f, my0 + 12.0f, "RACE RESULTS", h1, mw - 210.0f, 11.0f);

  ui::TextStyle h2{};
  h2.size = 10.5f;
  h2.color = ui::rgba(255, 244, 236, 238);
  h2.font = ui::Font::kB;
  draw_fitted_text(out_ui, mx0 + 22.0f, my0 + 37.0f,
                   post_race_.event_title.empty() ? "EVENT COMPLETE" : post_race_.event_title, h2, mw - 210.0f, 8.0f);

  uint32_t pod_col = ui::rgba(46, 56, 74, 235);
  if (post_race_.finish_position == 1)
    pod_col = ui::rgba(226, 182, 44, 255);
  else if (post_race_.finish_position == 2)
    pod_col = ui::rgba(176, 188, 204, 255);
  else if (post_race_.finish_position == 3)
    pod_col = ui::rgba(192, 124, 66, 255);
  out_ui.rect(mx1 - 154.0f, my0 + 14.0f, mx1 - 20.0f, my0 + 52.0f, pod_col, 6.0f);
  char pos_buf[32];
  std::snprintf(pos_buf, sizeof(pos_buf), "P%u / %u", post_race_.finish_position,
                std::max<uint32_t>(1u, post_race_.total_racers));
  ui::TextStyle pos_st{};
  pos_st.size = 15.0f;
  pos_st.color = (post_race_.finish_position <= 3) ? ui::rgba(16, 20, 28, 255) : ui::rgba(255, 255, 255, 255);
  pos_st.align = ui::Align::kCenter;
  pos_st.font = ui::Font::kD;
  draw_fitted_text(out_ui, mx1 - 87.0f, my0 + 24.5f, pos_buf, pos_st, 124.0f, 10.0f);

  const float body_y0 = my0 + hdr_h + 18.0f;
  const float body_y1 = my1 - 18.0f;
  const float col_gap = 26.0f;
  const float left_w = (mw - 44.0f - col_gap) * 0.52f;
  const float right_w = (mw - 44.0f - col_gap) - left_w;
  const float lx0 = mx0 + 22.0f;
  const float rx0 = lx0 + left_w + col_gap;
  const float div_x = lx0 + left_w + 0.5f * col_gap;
  out_ui.rect(div_x, body_y0, div_x + 1.0f, body_y1, ui::rgba(255, 255, 255, 28));

  render_post_race_standings(out_ui, lx0, body_y0, left_w, body_y1);
  render_post_race_rewards(out_ui, rx0, body_y0, right_w, body_y1);
}

}  // namespace carview
