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

void render_wheelspin_modal(ui::List& out_ui, float vw, float vh, uint32_t accent, uint32_t bg_top, uint32_t bg_bot,
                            uint32_t border_col, const ShellContext& ctx) {
  const uint32_t magenta = ui::rgba(232, 48, 128, 255);
  const uint32_t gold = ui::rgba(248, 186, 42, 255);
  const float mw = std::min(680.0f, vw - 64.0f), mh = std::min(420.0f, vh - 128.0f);
  const float mx0 = 0.5f * (vw - mw), my0 = 0.5f * (vh - mh) + 8.0f, cx = mx0 + 0.5f * mw;

  out_ui.shadow(mx0, my0, mx0 + mw, my0 + mh, ui::rgba(0, 0, 0, 165), 10.0f, 10.0f);
  out_ui.rect(mx0, my0, mx0 + mw, my0 + mh, bg_top, 10.0f, bg_bot);
  out_ui.frame(mx0, my0, mx0 + mw, my0 + mh, border_col, 1.2f, 10.0f);
  out_ui.rect(mx0 + 10.0f, my0, mx0 + mw - 10.0f, my0 + 4.0f, magenta, 2.0f, gold);

  draw_fitted_text(out_ui, cx, my0 + 24.0f, "HORIZON WHEELSPIN",
                   ui::TextStyle{.size = 20.0f, .color = gold, .align = ui::Align::kCenter, .font = ui::Font::kE},
                   mw - 48.0f, 12.0f);

  const int pending_ws = std::max(0, ctx.fh2_pending_wheelspins);
  char pbuf[64];
  std::snprintf(pbuf, sizeof(pbuf), "PENDING SPINS: %d", pending_ws);
  draw_fitted_text(
      out_ui, cx, my0 + 58.0f, pbuf,
      ui::TextStyle{
          .size = 11.0f, .color = ui::rgba(206, 222, 240, 240), .align = ui::Align::kCenter, .font = ui::Font::kD},
      mw - 48.0f, 8.5f);

  const float slot_y0 = my0 + 100.0f, slot_h = 104.0f, slot_gap = 14.0f;
  const float slot_w = (mw - 80.0f - 2.0f * slot_gap) / 3.0f;
  static constexpr std::array<const char*, 3> kWsTitles = {"50,000 CR", "HORIZON SUPERCAR", "100,000 CR"};
  static constexpr std::array<const char*, 3> kWsTags = {"CREDITS", "FEATURED PRIZE", "JACKPOT"};
  const std::array<uint32_t, 3> slot_cols = {ui::rgba(36, 180, 224, 220), magenta, accent};
  for (size_t s = 0; s < 3u; ++s) {
    const float sx0 = mx0 + 40.0f + static_cast<float>(s) * (slot_w + slot_gap);
    out_ui.rect(sx0, slot_y0, sx0 + slot_w, slot_y0 + slot_h, ui::rgba(20, 28, 42, 238), 6.0f);
    out_ui.rect(sx0, slot_y0, sx0 + slot_w, slot_y0 + 4.0f, slot_cols[s], 2.0f);
    out_ui.frame(sx0, slot_y0, sx0 + slot_w, slot_y0 + slot_h, ui::fade(slot_cols[s], 0.80), 1.2f, 6.0f);
    draw_fitted_text(
        out_ui, sx0 + 0.5f * slot_w, slot_y0 + 34.0f, kWsTitles[s],
        ui::TextStyle{
            .size = 12.0f, .color = ui::rgba(252, 254, 255, 255), .align = ui::Align::kCenter, .font = ui::Font::kE},
        slot_w - 16.0f, 8.5f);
    draw_fitted_text(
        out_ui, sx0 + 0.5f * slot_w, slot_y0 + 62.0f, kWsTags[s],
        ui::TextStyle{
            .size = 8.5f, .color = ui::rgba(176, 196, 218, 235), .align = ui::Align::kCenter, .font = ui::Font::kB},
        slot_w - 16.0f, 7.0f);
  }

  const float prize_y0 = slot_y0 + slot_h + 24.0f, prize_h = 68.0f;
  out_ui.rect(mx0 + 40.0f, prize_y0, mx0 + mw - 40.0f, prize_y0 + prize_h, ui::rgba(18, 24, 36, 238), 6.0f);
  out_ui.frame(mx0 + 40.0f, prize_y0, mx0 + mw - 40.0f, prize_y0 + prize_h, ui::fade(gold, 0.55), 1.0f, 6.0f);
  draw_fitted_text(
      out_ui, cx, prize_y0 + 12.0f, "LAST WHEELSPIN REWARD",
      ui::TextStyle{
          .size = 8.8f, .color = ui::rgba(162, 182, 206, 235), .align = ui::Align::kCenter, .font = ui::Font::kB},
      mw - 104.0f, 7.2f);
  const std::string last_prize = ctx.fh2_last_wheelspin_label.empty()
                                     ? std::string("PRESS ENTER TO SPIN FOR CREDITS & CARS")
                                     : upper_ascii(ctx.fh2_last_wheelspin_label);
  draw_fitted_text(out_ui, cx, prize_y0 + 34.0f, last_prize,
                   ui::TextStyle{.size = 14.0f,
                                 .color = ctx.fh2_last_wheelspin_label.empty() ? ui::rgba(220, 232, 246, 245) : gold,
                                 .align = ui::Align::kCenter,
                                 .font = ui::Font::kE},
                   mw - 104.0f, 9.0f);

  const float btn_h = 56.0f, btn_y0 = my0 + mh - 20.0f - btn_h;
  out_ui.rect(mx0 + 40.0f, btn_y0, mx0 + mw - 40.0f, btn_y0 + btn_h, pending_ws > 0 ? magenta : accent, 6.0f,
              pending_ws > 0 ? gold : 0u);
  out_ui.frame(mx0 + 40.0f, btn_y0, mx0 + mw - 40.0f, btn_y0 + btn_h,
               pending_ws > 0 ? ui::rgba(255, 246, 214, 235) : ui::rgba(255, 255, 255, 165),
               pending_ws > 0 ? 1.6f : 1.2f, 6.0f);
  draw_fitted_text(
      out_ui, cx, btn_y0 + 20.0f, pending_ws > 0 ? "[ENTER] SPIN HORIZON WHEELSPIN" : "[ENTER] RETURN TO PERKS",
      ui::TextStyle{
          .size = 13.5f, .color = ui::rgba(255, 255, 255, 255), .align = ui::Align::kCenter, .font = ui::Font::kE},
      mw - 104.0f, 9.5f);
}

void render_shell_footer_bar(ui::List& out_ui, float vw, float vh, ShellScreen screen, bool has_fh2_events,
                             bool has_claimable_barn, const std::string& status_banner) {
  const float bot_y = vh - 34.0f;
  out_ui.rect(0.0f, bot_y, vw, vh, ui::rgba(10, 14, 22, 234));
  out_ui.rect(0.0f, bot_y, vw, bot_y + 1.0f, ui::rgba(255, 255, 255, 36));

  const char* legend = "[UP/DOWN] NAVIGATE   [ENTER] SELECT   [ESC] RESUME";
  switch (screen) {
    case ShellScreen::kMainMenu:
      legend = "[UP/DOWN] NAVIGATE   [ENTER] SELECT   [ESC] RESUME DRIVE";
      break;
    case ShellScreen::kEventPicker:
      legend =
          has_fh2_events
              ? (has_claimable_barn ? "[UP/DOWN] EVENT   [ENTER] LAUNCH EVENT   [TAB] CLAIM BARN FIND   [ESC] MAIN MENU"
                                    : "[UP/DOWN] EVENT   [ENTER] LAUNCH EVENT   [ESC] MAIN MENU")
              : "[UP/DOWN] EVENT   [ENTER] PRE-RACE BRIEFING   [ESC] MAIN MENU";
      break;
    case ShellScreen::kGarage:
      legend = "[UP/DOWN] BROWSE   [LEFT/RIGHT] MAKE FILTER   [TAB] SHOWROOM/GARAGE   [ENTER] BUY / EQUIP   [ESC] BACK";
      break;
    case ShellScreen::kUpgradeTuning:
      legend = "[TAB] UPGRADES/TUNING   [UP/DOWN] ROW   [LEFT/RIGHT] ADJUST   [ENTER] INSTALL/SAVE   [ESC] BACK";
      break;
    case ShellScreen::kPreRace:
      legend = "[UP/DOWN] SELECT   [LEFT/RIGHT/ENTER] TOGGLE ASSIST / START RACE   [ESC] EVENTS";
      break;
    case ShellScreen::kPostRace:
      legend = "[ENTER] SAVE & CONTINUE   [ESC] MAIN MENU";
      break;
    case ShellScreen::kLiveryEditor:
      legend = "[TAB] PAINT/VINYLS/LAYERS   [UP/DOWN] ROW   [LEFT/RIGHT] ADJUST   [ENTER] APPLY/STAMP   [ESC] BACK";
      break;
    case ShellScreen::kPerks:
      legend = "[ARROWS] MOVE 5X5 GRID   [ENTER] UNLOCK PERK   [TAB] SPIN WHEELSPIN   [ESC] MAIN MENU";
      break;
    case ShellScreen::kStarterCar:
      legend = "[LEFT/RIGHT] CHOOSE   [ENTER] SELECT CAR";
      break;
    case ShellScreen::kWheelspin:
      legend = "[ENTER] SPIN / CONTINUE   [ESC] BACK TO PERKS";
      break;
    case ShellScreen::kHidden:
      break;
  }

  ui::TextStyle leg_st{.size = 9.5f, .color = ui::rgba(196, 210, 226, 238), .font = ui::Font::kB};
  const float toast_budget = status_banner.empty() ? 0.0f : std::min(360.0f, vw * 0.30f);
  const float leg_max_w = std::max(240.0f, vw - 44.0f - (toast_budget > 0.0f ? (toast_budget + 18.0f) : 0.0f));
  draw_fitted_text(out_ui, 22.0f, bot_y + 12.0f, legend, leg_st, leg_max_w, 7.5f);
  if (!status_banner.empty()) {
    draw_fitted_text(
        out_ui, vw - 22.0f, bot_y + 12.0f, status_banner,
        ui::TextStyle{
            .size = 9.5f, .color = ui::rgba(130, 232, 170, 250), .align = ui::Align::kRight, .font = ui::Font::kB},
        toast_budget, 7.5f);
  }
}

}  // namespace

void MultiGameShell::render(ui::List& out_ui, uint32_t fb_w, uint32_t fb_h, std::string_view track_label,
                            std::string_view active_car_label) const {
  if (screen_ == ShellScreen::kHidden || fb_w == 0 || fb_h == 0) return;

  const float ui_scale = std::clamp(static_cast<float>(fb_h) / 720.0f, 1.0f, 3.0f);
  const float vw = static_cast<float>(fb_w) / ui_scale;
  const float vh = static_cast<float>(fb_h) / ui_scale;
  const size_t start_idx = out_ui.items().size();

  render_header_and_footer(out_ui, vw, vh, track_label, active_car_label);

  switch (screen_) {
    case ShellScreen::kMainMenu:
      render_main_menu(out_ui, vw, vh, active_car_label);
      break;
    case ShellScreen::kEventPicker:
      render_event_picker(out_ui, vw, vh);
      break;
    case ShellScreen::kGarage:
      render_garage(out_ui, vw, vh);
      break;
    case ShellScreen::kUpgradeTuning:
      render_upgrade_tuning(out_ui, vw, vh);
      break;
    case ShellScreen::kPreRace:
      render_pre_race(out_ui, vw, vh, track_label);
      break;
    case ShellScreen::kPostRace:
      render_post_race(out_ui, vw, vh);
      break;
    case ShellScreen::kLiveryEditor:
      render_livery_editor(out_ui, vw, vh);
      break;
    case ShellScreen::kPerks:
      render_perks(out_ui, vw, vh);
      break;
    case ShellScreen::kStarterCar:
      render_starter_car(out_ui, vw, vh);
      break;
    case ShellScreen::kWheelspin:
      render_wheelspin_modal(out_ui, vw, vh, accent_color(), card_bg_top(), card_bg_bottom(), card_border_color(),
                             context_);
      break;
    case ShellScreen::kHidden:
      break;
  }

  out_ui.scale_from(start_idx, ui_scale);
}

void MultiGameShell::render_countdown_overlay(ui::List& out_ui, uint32_t fb_w, uint32_t fb_h, std::string_view label,
                                              float progress_01, uint32_t accent) const {
  if (label.empty() || fb_w == 0 || fb_h == 0) return;

  const float ui_scale = std::clamp(static_cast<float>(fb_h) / 720.0f, 1.0f, 3.0f);
  const float vw = static_cast<float>(fb_w) / ui_scale;
  const size_t start_idx = out_ui.items().size();

  const std::string clean_lbl = upper_ascii(sanitize_ui_text(label));
  if (clean_lbl.empty()) return;

  const bool is_go = (clean_lbl == "GO!" || clean_lbl == "GO");
  const uint32_t use_accent = (accent != 0u) ? accent : accent_color();
  const uint32_t green_col = ui::rgba(56, 228, 120, 255);
  const uint32_t red_col = ui::rgba(232, 44, 40, 255);
  const uint32_t bar_col = is_go ? green_col : use_accent;

  const float cx = 0.5f * vw;
  const float gw = 320.0f;
  const float gh = 148.0f;
  const float gx0 = cx - 0.5f * gw;
  const float gy0 = 116.0f;
  const float gx1 = gx0 + gw;
  const float gy1 = gy0 + gh;

  out_ui.shadow(gx0, gy0, gx1, gy1, ui::rgba(0, 0, 0, 150), 10.0f, 8.0f);
  out_ui.rect(gx0, gy0, gx1, gy1, ui::rgba(10, 14, 22, 232), 10.0f, ui::rgba(7, 10, 16, 242));
  out_ui.frame(gx0, gy0, gx1, gy1, ui::rgba(255, 255, 255, 42), 1.0f, 10.0f);
  out_ui.rect(gx0 + 10.0f, gy0, gx1 - 10.0f, gy0 + 4.0f, bar_col, 2.0f);

  // 5 Motorsport start gantry lights: "3" -> 2 red, "2" -> 4 red, "1" -> 5 red, "GO!" -> 5 green.
  int lit_count = 0;
  if (is_go) {
    lit_count = 5;
  } else if (clean_lbl == "1") {
    lit_count = 5;
  } else if (clean_lbl == "2") {
    lit_count = 4;
  } else if (clean_lbl == "3") {
    lit_count = 2;
  } else {
    lit_count = std::clamp(static_cast<int>(std::lround(std::clamp(progress_01, 0.0f, 1.0f) * 5.0f)), 1, 5);
  }

  const float ly = gy0 + 38.0f;
  const uint32_t light_col = is_go ? green_col : red_col;
  for (int i = 0; i < 5; ++i) {
    const float lx = cx + (static_cast<float>(i) - 2.0f) * 48.0f;
    out_ui.circle(lx, ly, 14.0f, ui::rgba(30, 38, 52, 240));
    if (i < lit_count) {
      out_ui.circle(lx, ly, 17.5f, ui::fade(light_col, 0.28));
      out_ui.circle(lx, ly, 12.5f, light_col);
      out_ui.circle(lx - 3.5f, ly - 3.5f, 3.5f, ui::rgba(255, 255, 255, 175));
    }
  }

  ui::TextStyle cst{};
  cst.size = 42.0f;
  cst.color = is_go ? ui::rgba(92, 244, 140, 255) : ui::rgba(252, 254, 255, 255);
  cst.align = ui::Align::kCenter;
  cst.font = ui::Font::kE;
  draw_fitted_text(out_ui, cx, gy0 + 70.0f, clean_lbl, cst, gw - 36.0f, 24.0f);

  const float px0 = gx0 + 24.0f;
  const float px1 = gx1 - 24.0f;
  const float py0 = gy1 - 18.0f;
  const float py1 = gy1 - 12.0f;
  const float p = std::isfinite(progress_01) ? std::clamp(progress_01, 0.0f, 1.0f) : 0.0f;
  out_ui.rect(px0, py0, px1, py1, ui::rgba(36, 46, 62, 230), 3.0f);
  if (p > 0.005f) {
    out_ui.rect(px0, py0, px0 + (px1 - px0) * p, py1, bar_col, 3.0f);
  }

  out_ui.scale_from(start_idx, ui_scale);
}

namespace {

void render_header_fh2_chips(ui::List& out_ui, float& left_cluster_x, float title_x, const ShellContext& ctx) {
  char sp_buf[32];
  std::snprintf(sp_buf, sizeof(sp_buf), "SP %d", std::max(0, ctx.fh2_skill_points));
  ui::TextStyle sp_st{};
  sp_st.size = 10.5f;
  sp_st.color = ui::rgba(118, 238, 255, 255);
  sp_st.align = ui::Align::kCenter;
  sp_st.font = ui::Font::kD;
  const float sp_w = std::clamp(ui::List::measure(sp_buf, sp_st) + 18.0f, 52.0f, 84.0f);
  const float sp_x = left_cluster_x - 10.0f - sp_w;
  if (sp_x > title_x + 180.0f) {
    out_ui.rect(sp_x, 15.0f, sp_x + sp_w, 37.0f, ui::rgba(16, 38, 52, 238), 4.0f);
    out_ui.frame(sp_x, 15.0f, sp_x + sp_w, 37.0f, ui::rgba(36, 214, 244, 175), 1.0f, 4.0f);
    draw_fitted_text(out_ui, sp_x + 0.5f * sp_w, 20.5f, sp_buf, sp_st, sp_w - 10.0f, 7.8f);
    left_cluster_x = sp_x;
  }

  const std::string wb_raw =
      ctx.fh2_wristband_name.empty() ? std::string("YELLOW WRISTBAND") : upper_ascii(ctx.fh2_wristband_name);
  const uint32_t wb_col = fh2_wristband_color(wb_raw);
  ui::TextStyle wb_st{};
  wb_st.size = 9.5f;
  wb_st.color = ui::rgba(250, 252, 255, 255);
  wb_st.align = ui::Align::kCenter;
  wb_st.font = ui::Font::kE;
  const float wb_w = std::clamp(ui::List::measure(wb_raw, wb_st) + 26.0f, 100.0f, 172.0f);
  const float wb_x = left_cluster_x - 10.0f - wb_w;
  if (wb_x > title_x + 180.0f) {
    out_ui.rect(wb_x, 15.0f, wb_x + wb_w, 37.0f, ui::rgba(24, 28, 40, 238), 4.0f);
    out_ui.rect(wb_x, 15.0f, wb_x + 5.0f, 37.0f, wb_col, 2.0f);
    out_ui.frame(wb_x, 15.0f, wb_x + wb_w, 37.0f, ui::fade(wb_col, 0.78), 1.0f, 4.0f);
    draw_fitted_text(out_ui, wb_x + 3.0f + 0.5f * (wb_w - 5.0f), 21.0f, wb_raw, wb_st, wb_w - 16.0f, 7.2f);
    left_cluster_x = wb_x;
  }
}

}  // namespace

void MultiGameShell::render_header_and_footer(ui::List& out_ui, float vw, float vh, std::string_view track_label,
                                              std::string_view active_car_label) const {
  const uint32_t accent = accent_color();
  const float top_h = 54.0f;

  out_ui.rect(0.0f, 0.0f, vw, top_h, profile_.chrome_top_tint_rgba, 0.0f, profile_.chrome_top_bottom_rgba);
  if (profile_.chrome_subline_rgba != 0u) {
    out_ui.rect(0.0f, top_h - 3.0f, vw, top_h - 2.0f, profile_.chrome_subline_rgba);
  }
  out_ui.rect(0.0f, top_h - 2.0f, vw, top_h, accent);

  float title_x = 98.0f;
  if (has_title_logo_) {
    const float logo_h = 34.0f;
    const float logo_w = std::clamp(logo_h * title_logo_aspect_, 44.0f, 168.0f);
    const float logo_x0 = 18.0f;
    const float logo_y0 = 0.5f * ((top_h - 2.0f) - logo_h);
    out_ui.image(logo_x0, logo_y0, logo_x0 + logo_w, logo_y0 + logo_h, title_logo_uv_, ui::rgba(255, 255, 255, 255));
    out_ui.rect(logo_x0 + logo_w + 10.0f, 12.0f, logo_x0 + logo_w + 11.0f, 40.0f, ui::rgba(255, 255, 255, 42));
    title_x = logo_x0 + logo_w + 20.0f;
  } else {
    out_ui.rect(20.0f, 11.0f, 84.0f, 41.0f, accent, 4.0f);
    ui::TextStyle badge_st{};
    badge_st.size = 14.5f;
    badge_st.color = ui::rgba(255, 255, 255, 255);
    badge_st.align = ui::Align::kCenter;
    badge_st.font = ui::Font::kE;
    draw_fitted_text(out_ui, 52.0f, 18.5f, badge_, badge_st, 56.0f, 9.5f);
  }

  const std::string cr_text = format_credits(credits_);
  ui::TextStyle cr_st{};
  cr_st.size = 14.0f;
  cr_st.color = ui::rgba(252, 212, 86, 255);
  cr_st.align = ui::Align::kRight;
  cr_st.font = ui::Font::kD;
  const float cr_max_w = 190.0f;
  const float cr_x = vw - 22.0f;
  const float cr_w = std::min(cr_max_w, ui::List::measure(cr_text, cr_st));
  draw_fitted_text(out_ui, cr_x, 19.0f, cr_text, cr_st, cr_max_w, 10.0f);

  const std::string cls = class_letter_for_pi(game_id_, active_car_pi());
  const float pi_badge_w = (cls.size() >= 2 ? 30.0f : 24.0f) + 49.0f;
  const float pi_x = cr_x - cr_w - 18.0f - pi_badge_w;
  if (pi_x > title_x + 180.0f) {
    draw_class_pi_badge(out_ui, pi_x, 15.0f, 22.0f, cls, active_car_pi());
  }

  char lv_buf[32];
  std::snprintf(lv_buf, sizeof(lv_buf), "LV %u", driver_level_);
  ui::TextStyle lv_st{};
  lv_st.size = 11.0f;
  lv_st.color = ui::rgba(220, 232, 246, 245);
  lv_st.align = ui::Align::kCenter;
  lv_st.font = ui::Font::kD;
  const float lv_w = std::clamp(ui::List::measure(lv_buf, lv_st) + 18.0f, 54.0f, 104.0f);
  const float lv_x = pi_x - 12.0f - lv_w;
  float left_cluster_x = pi_x;
  if (lv_x > title_x + 180.0f) {
    out_ui.rect(lv_x, 15.0f, lv_x + lv_w, 37.0f, ui::rgba(32, 42, 58, 235), 4.0f);
    out_ui.frame(lv_x, 15.0f, lv_x + lv_w, 37.0f, ui::rgba(255, 255, 255, 42), 1.0f, 4.0f);
    draw_fitted_text(out_ui, lv_x + 0.5f * lv_w, 20.5f, lv_buf, lv_st, lv_w - 10.0f, 8.0f);
    left_cluster_x = lv_x;
  }

  if (profile_.has_wristband_progression) {
    render_header_fh2_chips(out_ui, left_cluster_x, title_x, context_);
  }

  const float title_max_w = std::max(140.0f, left_cluster_x - title_x - 18.0f);
  ui::TextStyle title_st{};
  title_st.size = 14.5f;
  title_st.color = ui::rgba(248, 250, 254, 255);
  title_st.font = ui::Font::kE;
  draw_fitted_text(out_ui, title_x, 10.0f, screen_name(screen_), title_st, title_max_w, 10.0f);

  std::string ctx;
  if (!track_label.empty()) ctx = std::string(track_label);
  const std::string car_disp = active_car() ? active_car()->display_name : std::string(active_car_label);
  if (!car_disp.empty()) {
    if (!ctx.empty()) ctx += " - ";
    ctx += car_disp;
  }
  ui::TextStyle sub_st{};
  sub_st.size = 9.5f;
  sub_st.color = ui::rgba(164, 182, 204, 235);
  sub_st.font = ui::Font::kB;
  draw_fitted_text(out_ui, title_x, 31.0f, ctx, sub_st, title_max_w, 7.5f);

  render_shell_footer_bar(out_ui, vw, vh, screen_, has_fh2_career_events(), first_claimable_barn_find_slot() >= 0,
                          status_banner_);
}

void MultiGameShell::render_stat_bars(ui::List& out_ui, float x, float y, float width,
                                      const std::array<float, 5>& stats,
                                      const std::array<float, 5>* preview_stats) const {
  const uint32_t accent = accent_color();
  const float row_step = 26.0f;
  const float label_w = 72.0f;
  const float val_w = 34.0f;
  const float bar_x = x + label_w;
  const float bar_w = std::max(40.0f, width - label_w - val_w - 8.0f);
  const float bar_h = 8.0f;

  ui::TextStyle lbl_st{};
  lbl_st.size = 9.0f;
  lbl_st.color = ui::rgba(176, 192, 212, 240);
  lbl_st.font = ui::Font::kB;

  ui::TextStyle val_st{};
  val_st.size = 9.5f;
  val_st.color = ui::rgba(242, 246, 252, 250);
  val_st.align = ui::Align::kRight;
  val_st.font = ui::Font::kD;

  for (size_t i = 0; i < 5; ++i) {
    const float ry = y + static_cast<float>(i) * row_step;
    draw_fitted_text(out_ui, x, ry + 1.0f, stat_names()[i], lbl_st, label_w - 4.0f, 7.2f);

    const float cur_v = std::clamp(stats[i], 0.0f, 10.0f);
    const float cur_t = cur_v * 0.1f;
    out_ui.rect(bar_x, ry + 2.0f, bar_x + bar_w, ry + 2.0f + bar_h, ui::rgba(36, 46, 62, 230), 3.0f);

    if (preview_stats != nullptr) {
      const float next_v = std::clamp((*preview_stats)[i], 0.0f, 10.0f);
      const float next_t = next_v * 0.1f;
      if (next_t > cur_t + 0.002f) {
        out_ui.rect(bar_x, ry + 2.0f, bar_x + bar_w * next_t, ry + 2.0f + bar_h, ui::rgba(74, 218, 128, 245), 3.0f);
      } else if (next_t < cur_t - 0.002f) {
        out_ui.rect(bar_x, ry + 2.0f, bar_x + bar_w * cur_t, ry + 2.0f + bar_h, ui::rgba(235, 92, 86, 235), 3.0f);
      }
      const float base_fill = std::min(cur_t, next_t);
      if (base_fill > 0.002f) {
        out_ui.rect(bar_x, ry + 2.0f, bar_x + bar_w * base_fill, ry + 2.0f + bar_h, accent, 3.0f);
      }
      char vbuf[16];
      std::snprintf(vbuf, sizeof(vbuf), "%.1f", next_v);
      ui::TextStyle vst = val_st;
      if (next_v > cur_v + 0.04f) vst.color = ui::rgba(116, 238, 158, 255);
      draw_fitted_text(out_ui, x + width, ry + 1.0f, vbuf, vst, val_w, 7.5f);
    } else {
      if (cur_t > 0.002f) {
        out_ui.rect(bar_x, ry + 2.0f, bar_x + bar_w * cur_t, ry + 2.0f + bar_h, accent, 3.0f);
      }
      char vbuf[16];
      std::snprintf(vbuf, sizeof(vbuf), "%.1f", cur_v);
      draw_fitted_text(out_ui, x + width, ry + 1.0f, vbuf, val_st, val_w, 7.5f);
    }
  }
}

}  // namespace carview
