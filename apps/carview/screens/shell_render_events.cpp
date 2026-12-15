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

void draw_event_kv(ui::List& out_ui, float cx0, float cw, float y, const char* k, const std::string& v, uint32_t vcol) {
  ui::TextStyle kst{};
  kst.size = 9.5f;
  kst.color = ui::rgba(156, 174, 196, 230);
  kst.font = ui::Font::kB;
  draw_fitted_text(out_ui, cx0 + 18.0f, y, k, kst, cw * 0.42f, 7.5f);
  ui::TextStyle vst{};
  vst.size = 10.5f;
  vst.color = vcol;
  vst.align = ui::Align::kRight;
  vst.font = ui::Font::kD;
  draw_fitted_text(out_ui, cx0 + cw - 18.0f, y - 0.5f, v, vst, cw * 0.52f, 7.8f);
}

const Fh2BarnFindRow* find_restoring_barn(const std::vector<Fh2BarnFindRow>& barns) {
  for (const auto& b : barns) {
    if (b.discovered && !b.claimed) return &b;
  }
  return nullptr;
}

}  // namespace

void MultiGameShell::render_event_list_fh2(ui::List& out_ui, float rx0, float list_y0, float rw, float ry1) const {
  const size_t max_vis = 7;
  const float row_step = 74.0f;
  const float row_h = 66.0f;
  const size_t win_start = (event_cursor_ >= max_vis) ? (event_cursor_ - max_vis + 1) : 0;

  for (size_t i = 0; i < max_vis && (win_start + i) < fh2_career_events_.size(); ++i) {
    const size_t idx = win_start + i;
    const auto& row = fh2_career_events_[idx];
    const float y0 = list_y0 + static_cast<float>(i) * row_step;
    const float y1 = y0 + row_h;
    if (y1 > ry1 - 12.0f) break;
    const bool sel = (idx == event_cursor_);
    const uint32_t cat_col = fh2_career_category_color(row.mode, row.category);
    const std::string cat_lbl = fh2_career_category_label(row);

    out_ui.rect(rx0 + 14.0f, y0, rx0 + rw - 14.0f, y1, sel ? ui::fade(cat_col, 0.26) : ui::rgba(255, 255, 255, 10),
                5.0f);
    if (sel) {
      out_ui.rect(rx0 + 14.0f, y0, rx0 + 19.0f, y1, cat_col, 2.0f);
      out_ui.frame(rx0 + 14.0f, y0, rx0 + rw - 14.0f, y1, ui::fade(cat_col, 0.80), 1.0f, 5.0f);
    }

    const float pill_x0 = rx0 + 24.0f;
    const float pill_w = 96.0f;
    out_ui.rect(pill_x0, y0 + 7.0f, pill_x0 + pill_w, y0 + 23.0f, cat_col, 3.0f);
    ui::TextStyle pst{};
    pst.size = 7.6f;
    pst.color = ui::rgba(255, 255, 255, 255);
    pst.align = ui::Align::kCenter;
    pst.font = ui::Font::kD;
    draw_fitted_text(out_ui, pill_x0 + 0.5f * pill_w, y0 + 11.0f, cat_lbl, pst, pill_w - 8.0f, 6.5f);

    float reward_rx = rx0 + rw - 22.0f;
    if (row.completed) {
      out_ui.rect(rx0 + rw - 74.0f, y0 + 7.0f, rx0 + rw - 22.0f, y0 + 23.0f, ui::rgba(44, 172, 98, 235), 3.0f);
      ui::TextStyle dst{};
      dst.size = 7.8f;
      dst.color = ui::rgba(255, 255, 255, 255);
      dst.align = ui::Align::kCenter;
      dst.font = ui::Font::kD;
      draw_fitted_text(out_ui, rx0 + rw - 48.0f, y0 + 11.0f, "DONE", dst, 44.0f, 6.5f);
      reward_rx = rx0 + rw - 82.0f;
    }
    if (!row.reward_text.empty()) {
      const float r_max_w = std::max(36.0f, reward_rx - (pill_x0 + pill_w + 8.0f));
      ui::TextStyle rst{};
      rst.size = 8.2f;
      rst.color = ui::rgba(252, 212, 86, 245);
      rst.align = ui::Align::kRight;
      rst.font = ui::Font::kD;
      draw_fitted_text(out_ui, reward_rx, y0 + 10.5f, upper_ascii(row.reward_text), rst, r_max_w, 6.8f);
    }

    ui::TextStyle tst{};
    tst.size = 11.5f;
    tst.color = sel ? ui::rgba(255, 255, 255, 255) : ui::rgba(222, 230, 242, 242);
    tst.font = ui::Font::kE;
    draw_fitted_text(out_ui, rx0 + 24.0f, y0 + 27.0f, row.title, tst, rw - 46.0f, 8.0f);

    ui::TextStyle sst{};
    sst.size = 8.5f;
    sst.color = ui::rgba(164, 184, 206, 232);
    sst.font = ui::Font::kB;
    draw_fitted_text(out_ui, rx0 + 24.0f, y0 + 46.5f, row.subtitle, sst, rw - 46.0f, 7.0f);
  }
}

void MultiGameShell::render_event_list_generic(ui::List& out_ui, float rx0, float list_y0, float rw, float ry1) const {
  const uint32_t accent = accent_color();
  const size_t max_vis = 7;
  const float row_step = 74.0f;
  const float row_h = 66.0f;
  const size_t win_start = (event_cursor_ >= max_vis) ? (event_cursor_ - max_vis + 1) : 0;

  for (size_t i = 0; i < max_vis && (win_start + i) < events_.size(); ++i) {
    const size_t idx = win_start + i;
    const auto& ev = events_[idx];
    const float y0 = list_y0 + static_cast<float>(i) * row_step;
    const float y1 = y0 + row_h;
    if (y1 > ry1 - 12.0f) break;
    const bool sel = (idx == event_cursor_);

    out_ui.rect(rx0 + 14.0f, y0, rx0 + rw - 14.0f, y1, sel ? ui::fade(accent, 0.28) : ui::rgba(255, 255, 255, 10),
                5.0f);
    if (sel) {
      out_ui.rect(rx0 + 14.0f, y0, rx0 + 19.0f, y1, accent, 2.0f);
      out_ui.frame(rx0 + 14.0f, y0, rx0 + rw - 14.0f, y1, ui::fade(accent, 0.72), 1.0f, 5.0f);
    }

    ui::TextStyle tst{};
    tst.size = 12.0f;
    tst.color = sel ? ui::rgba(255, 255, 255, 255) : ui::rgba(220, 228, 240, 240);
    tst.font = ui::Font::kE;
    draw_fitted_text(out_ui, rx0 + 26.0f, y0 + 9.0f, ev.title, tst, rw - (ev.completed ? 116.0f : 52.0f), 8.5f);

    if (ev.completed) {
      out_ui.rect(rx0 + rw - 78.0f, y0 + 8.0f, rx0 + rw - 24.0f, y0 + 25.0f, ui::rgba(44, 172, 98, 235), 3.0f);
      ui::TextStyle dst{};
      dst.size = 8.5f;
      dst.color = ui::rgba(255, 255, 255, 255);
      dst.align = ui::Align::kCenter;
      dst.font = ui::Font::kD;
      draw_fitted_text(out_ui, rx0 + rw - 51.0f, y0 + 12.5f, "DONE", dst, 48.0f, 7.0f);
    }

    ui::TextStyle sst{};
    sst.size = 9.0f;
    sst.color = ui::rgba(164, 184, 206, 230);
    sst.font = ui::Font::kB;
    draw_fitted_text(out_ui, rx0 + 26.0f, y0 + 29.0f, ev.subtitle, sst, rw - 48.0f, 7.2f);

    char rbuf[64];
    std::snprintf(rbuf, sizeof(rbuf), "REWARD: %s   +%u XP", format_credits(ev.reward_cr).c_str(), ev.reward_xp);
    ui::TextStyle rst{};
    rst.size = 8.8f;
    rst.color = ui::rgba(250, 212, 90, 240);
    rst.font = ui::Font::kD;
    draw_fitted_text(out_ui, rx0 + 26.0f, y0 + 46.0f, rbuf, rst, rw - 48.0f, 7.2f);
  }
}

void MultiGameShell::render_event_detail_card(ui::List& out_ui, float cx0, float cy0, float cw, float ch) const {
  const uint32_t accent = accent_color();
  out_ui.shadow(cx0, cy0, cx0 + cw, cy0 + ch, ui::rgba(0, 0, 0, 120), 8.0f, 8.0f);
  out_ui.rect(cx0, cy0, cx0 + cw, cy0 + ch, card_bg_top(), 8.0f, card_bg_bottom());
  out_ui.frame(cx0, cy0, cx0 + cw, cy0 + ch, card_border_color(), 1.0f, 8.0f);

  if (has_fh2_career_events()) {
    const auto& row = fh2_career_events_[std::min(event_cursor_, fh2_career_events_.size() - 1)];
    const uint32_t cat_col = fh2_career_category_color(row.mode, row.category);
    const std::string cat_lbl = fh2_career_category_label(row);
    out_ui.rect(cx0 + cw - 4.0f, cy0, cx0 + cw, cy0 + ch, cat_col, 2.0f);

    const float pill_w = 128.0f;
    out_ui.rect(cx0 + 18.0f, cy0 + 14.0f, cx0 + 18.0f + pill_w, cy0 + 32.0f, cat_col, 3.0f);
    ui::TextStyle pst{};
    pst.size = 8.2f;
    pst.color = ui::rgba(255, 255, 255, 255);
    pst.align = ui::Align::kCenter;
    pst.font = ui::Font::kD;
    draw_fitted_text(out_ui, cx0 + 18.0f + 0.5f * pill_w, cy0 + 19.0f, cat_lbl, pst, pill_w - 10.0f, 6.8f);

    char id_buf[32];
    std::snprintf(id_buf, sizeof(id_buf), "ID #%lld", static_cast<long long>(row.id));
    ui::TextStyle id_st{};
    id_st.size = 8.6f;
    id_st.color = ui::rgba(164, 184, 208, 232);
    id_st.align = ui::Align::kRight;
    id_st.font = ui::Font::kD;
    draw_fitted_text(out_ui, cx0 + cw - 18.0f, cy0 + 18.5f, id_buf, id_st, cw - pill_w - 46.0f, 7.0f);

    ui::TextStyle tit_st{};
    tit_st.size = 13.5f;
    tit_st.color = ui::rgba(250, 252, 255, 255);
    tit_st.font = ui::Font::kE;
    draw_wrapped_text(out_ui, cx0 + 18.0f, cy0 + 40.0f, row.title, tit_st, cw - 36.0f, 18.0f, 2, 9.0f);

    ui::TextStyle sub_st{};
    sub_st.size = 9.0f;
    sub_st.color = ui::rgba(168, 186, 208, 235);
    sub_st.font = ui::Font::kB;
    draw_wrapped_text(out_ui, cx0 + 18.0f, cy0 + 80.0f, row.subtitle, sub_st, cw - 36.0f, 14.0f, 2, 7.2f);
    out_ui.rect(cx0 + 18.0f, cy0 + 114.0f, cx0 + cw - 18.0f, cy0 + 115.0f, ui::rgba(255, 255, 255, 28));

    draw_event_kv(out_ui, cx0, cw, cy0 + 128.0f, "CATEGORY", cat_lbl, cat_col);
    draw_event_kv(out_ui, cx0, cw, cy0 + 156.0f, "MODE",
                  upper_ascii(row.mode.empty() ? std::string("EVENT") : row.mode), ui::rgba(236, 242, 250, 250));
    draw_event_kv(out_ui, cx0, cw, cy0 + 184.0f, "REWARD",
                  row.reward_text.empty() ? std::string("FESTIVAL XP") : upper_ascii(row.reward_text),
                  ui::rgba(252, 212, 86, 255));
    draw_event_kv(out_ui, cx0, cw, cy0 + 212.0f, "ASSIST BONUS", "+" + std::to_string(assist_cr_bonus_pct()) + "% CR",
                  ui::rgba(116, 232, 154, 255));
    draw_event_kv(out_ui, cx0, cw, cy0 + 240.0f, "STATUS", row.completed ? "COMPLETED" : "OPEN",
                  row.completed ? ui::rgba(116, 232, 154, 255) : ui::rgba(236, 240, 248, 245));

    out_ui.rect(cx0 + 18.0f, cy0 + ch - 58.0f, cx0 + cw - 18.0f, cy0 + ch - 18.0f, cat_col, 5.0f);
    out_ui.frame(cx0 + 18.0f, cy0 + ch - 58.0f, cx0 + cw - 18.0f, cy0 + ch - 18.0f, ui::rgba(255, 255, 255, 110), 1.0f,
                 5.0f);
    ui::TextStyle btn_st{};
    btn_st.size = 11.5f;
    btn_st.color = ui::rgba(255, 255, 255, 255);
    btn_st.align = ui::Align::kCenter;
    btn_st.font = ui::Font::kE;
    draw_fitted_text(out_ui, cx0 + 0.5f * cw, cy0 + ch - 43.5f, "[ENTER] LAUNCH EVENT", btn_st, cw - 46.0f, 8.2f);
    return;
  }

  const auto& ev = events_[event_cursor_];
  out_ui.rect(cx0 + cw - 4.0f, cy0, cx0 + cw, cy0 + ch, accent, 2.0f);
  ui::TextStyle tag_st{};
  tag_st.size = 9.0f;
  tag_st.color = accent;
  tag_st.font = ui::Font::kE;
  draw_fitted_text(out_ui, cx0 + 18.0f, cy0 + 16.0f, "EVENT BRIEFING", tag_st, cw - 38.0f, 7.5f);

  ui::TextStyle tit_st{};
  tit_st.size = 13.5f;
  tit_st.color = ui::rgba(250, 252, 255, 255);
  tit_st.font = ui::Font::kE;
  draw_fitted_text(out_ui, cx0 + 18.0f, cy0 + 34.0f, ev.title, tit_st, cw - 38.0f, 9.0f);

  ui::TextStyle sub_st{};
  sub_st.size = 9.5f;
  sub_st.color = ui::rgba(168, 186, 208, 235);
  sub_st.font = ui::Font::kB;
  draw_fitted_text(out_ui, cx0 + 18.0f, cy0 + 56.0f, ev.subtitle, sub_st, cw - 38.0f, 7.5f);
  out_ui.rect(cx0 + 18.0f, cy0 + 78.0f, cx0 + cw - 18.0f, cy0 + 79.0f, ui::rgba(255, 255, 255, 28));

  draw_event_kv(out_ui, cx0, cw, cy0 + 94.0f, "VENUE / HUB",
                ev.world_or_hub.empty() ? "CIRCUIT" : upper_ascii(ev.world_or_hub), ui::rgba(238, 244, 252, 250));
  draw_event_kv(out_ui, cx0, cw, cy0 + 122.0f, "LAPS", std::to_string(ev.laps), ui::rgba(238, 244, 252, 250));
  draw_event_kv(out_ui, cx0, cw, cy0 + 150.0f, "BASE PAYOUT", format_credits(ev.reward_cr),
                ui::rgba(252, 212, 86, 255));
  draw_event_kv(out_ui, cx0, cw, cy0 + 178.0f, "DRIVER XP", "+" + format_number_commas(ev.reward_xp) + " XP",
                ui::rgba(124, 216, 252, 255));
  draw_event_kv(out_ui, cx0, cw, cy0 + 206.0f, "ASSIST BONUS", "+" + std::to_string(assist_cr_bonus_pct()) + "% CR",
                ui::rgba(116, 232, 154, 255));
  draw_event_kv(out_ui, cx0, cw, cy0 + 234.0f, "STATUS", ev.completed ? "COMPLETED" : "OPEN",
                ev.completed ? ui::rgba(116, 232, 154, 255) : ui::rgba(236, 240, 248, 245));

  out_ui.rect(cx0 + 18.0f, cy0 + ch - 58.0f, cx0 + cw - 18.0f, cy0 + ch - 18.0f, accent, 5.0f);
  ui::TextStyle btn_st{};
  btn_st.size = 12.0f;
  btn_st.color = ui::rgba(255, 255, 255, 255);
  btn_st.align = ui::Align::kCenter;
  btn_st.font = ui::Font::kE;
  draw_fitted_text(out_ui, cx0 + 0.5f * cw, cy0 + ch - 44.0f, "ENTER - PRE-RACE", btn_st, cw - 46.0f, 8.5f);
}

void MultiGameShell::render_event_secondary_card(ui::List& out_ui, float cx0, float sy0, float cw, float vh) const {
  if (profile_.has_barn_finds && !fh2_barn_finds_.empty()) {
    const float sh = std::min(128.0f, std::max(96.0f, (vh - 48.0f) - sy0));
    if (sy0 + sh > vh - 44.0f) return;
    const BarnFindCounts bf = compute_barn_find_counts(fh2_barn_finds_);
    const int claim_slot = first_claimable_barn_find_slot();
    const uint32_t gold = ui::rgba(250, 204, 58, 255);
    out_ui.shadow(cx0, sy0, cx0 + cw, sy0 + sh, ui::rgba(0, 0, 0, 120), 8.0f, 8.0f);
    out_ui.rect(cx0, sy0, cx0 + cw, sy0 + sh, card_bg_top(), 8.0f, card_bg_bottom());
    out_ui.frame(cx0, sy0, cx0 + cw, sy0 + sh, claim_slot >= 0 ? ui::fade(gold, 0.75) : card_border_color(), 1.0f,
                 8.0f);
    out_ui.rect(cx0 + cw - 4.0f, sy0, cx0 + cw, sy0 + sh, gold, 2.0f);

    char bfhdr[48];
    std::snprintf(bfhdr, sizeof(bfhdr), "BARN FINDS: %zu/%zu", bf.found, bf.total);
    ui::TextStyle bht{};
    bht.size = 9.2f;
    bht.color = gold;
    bht.font = ui::Font::kE;
    draw_fitted_text(out_ui, cx0 + 18.0f, sy0 + 14.0f, bfhdr, bht, cw - 36.0f, 7.2f);

    if (claim_slot >= 0) {
      const auto& barn = fh2_barn_finds_[static_cast<size_t>(claim_slot)];
      ui::TextStyle bnm{};
      bnm.size = 11.0f;
      bnm.color = ui::rgba(250, 252, 255, 255);
      bnm.font = ui::Font::kE;
      draw_fitted_text(out_ui, cx0 + 18.0f, sy0 + 34.0f, barn.name, bnm, cw - 36.0f, 8.0f);

      ui::TextStyle bsub{};
      bsub.size = 8.4f;
      bsub.color = ui::rgba(130, 236, 168, 245);
      bsub.font = ui::Font::kB;
      draw_fitted_text(out_ui, cx0 + 18.0f, sy0 + 54.0f,
                       "RESTORED IN " + upper_ascii(barn.hub_name.empty() ? std::string("GARAGE") : barn.hub_name),
                       bsub, cw - 36.0f, 7.0f);

      out_ui.rect(cx0 + 18.0f, sy0 + sh - 42.0f, cx0 + cw - 18.0f, sy0 + sh - 12.0f, ui::rgba(44, 174, 102, 240), 4.0f);
      ui::TextStyle cbt{};
      cbt.size = 9.5f;
      cbt.color = ui::rgba(255, 255, 255, 255);
      cbt.align = ui::Align::kCenter;
      cbt.font = ui::Font::kE;
      draw_fitted_text(out_ui, cx0 + 0.5f * cw, sy0 + sh - 32.0f, "[TAB] CLAIM BARN FIND", cbt, cw - 46.0f, 7.5f);
      return;
    }

    if (const Fh2BarnFindRow* restoring = find_restoring_barn(fh2_barn_finds_)) {
      const float pct01 = std::clamp(
          (restoring->restore_pct > 1.0f) ? (restoring->restore_pct * 0.01f) : restoring->restore_pct, 0.0f, 1.0f);
      ui::TextStyle bnm{};
      bnm.size = 10.5f;
      bnm.color = ui::rgba(242, 246, 252, 248);
      bnm.font = ui::Font::kE;
      draw_fitted_text(out_ui, cx0 + 18.0f, sy0 + 36.0f, restoring->name, bnm, cw - 36.0f, 8.0f);

      char pbuf[48];
      std::snprintf(pbuf, sizeof(pbuf), "RESTORING: %d%%", static_cast<int>(std::lround(pct01 * 100.0f)));
      ui::TextStyle pst{};
      pst.size = 8.4f;
      pst.color = ui::rgba(176, 196, 218, 235);
      pst.font = ui::Font::kD;
      draw_fitted_text(out_ui, cx0 + 18.0f, sy0 + 56.0f, pbuf, pst, cw - 36.0f, 7.0f);

      const float bx0 = cx0 + 18.0f;
      const float bx1 = cx0 + cw - 18.0f;
      const float by0 = sy0 + 78.0f;
      out_ui.rect(bx0, by0, bx1, by0 + 8.0f, ui::rgba(36, 46, 62, 230), 3.0f);
      if (pct01 > 0.005f) out_ui.rect(bx0, by0, bx0 + (bx1 - bx0) * pct01, by0 + 8.0f, gold, 3.0f);
      return;
    }

    ui::TextStyle binfo{};
    binfo.size = 8.8f;
    binfo.color = ui::rgba(176, 194, 214, 232);
    binfo.font = ui::Font::kB;
    draw_wrapped_text(out_ui, cx0 + 18.0f, sy0 + 38.0f, "EXPLORE SOUTHERN EUROPE TO DISCOVER CLASSIC BARN FINDS", binfo,
                      cw - 36.0f, 15.0f, 3, 7.2f);
    return;
  }

  if (!profile_.has_rivals_panel) return;
  const float sh = std::min(132.0f, std::max(96.0f, (vh - 48.0f) - sy0));
  if (sy0 + sh > vh - 44.0f) return;

  const uint32_t secondary = secondary_color();
  out_ui.shadow(cx0, sy0, cx0 + cw, sy0 + sh, ui::rgba(0, 0, 0, 120), 8.0f, 8.0f);
  out_ui.rect(cx0, sy0, cx0 + cw, sy0 + sh, card_bg_top(), 8.0f, card_bg_bottom());
  out_ui.frame(cx0, sy0, cx0 + cw, sy0 + sh, card_border_color(), 1.0f, 8.0f);
  out_ui.rect(cx0 + cw - 4.0f, sy0, cx0 + cw, sy0 + sh, accent_color(), 2.0f);

  ui::TextStyle stag{};
  stag.size = 8.8f;
  stag.color = secondary;
  stag.font = ui::Font::kE;
  draw_fitted_text(out_ui, cx0 + 18.0f, sy0 + 14.0f, "WORLD TOUR STATUS", stag, cw - 36.0f, 7.2f);

  ui::TextStyle s1{};
  s1.size = 9.5f;
  s1.color = ui::rgba(244, 248, 255, 250);
  s1.font = ui::Font::kB;
  draw_fitted_text(out_ui, cx0 + 18.0f, sy0 + 36.0f, format_fm4_status_line(), s1, cw - 36.0f, 7.5f);

  const std::string rline = context_.fm4_rivals_summary.empty() ? std::string("RIVALS LADDER ACTIVE")
                                                                : upper_ascii(context_.fm4_rivals_summary);
  ui::TextStyle s2{};
  s2.size = 8.8f;
  s2.color = secondary;
  s2.font = ui::Font::kB;
  draw_fitted_text(out_ui, cx0 + 18.0f, sy0 + 60.0f, rline, s2, cw - 36.0f, 7.2f);
}

void MultiGameShell::render_event_picker(ui::List& out_ui, float vw, float vh) const {
  const uint32_t accent = accent_color();
  const bool fh2_career = has_fh2_career_events();
  const size_t total_rows = fh2_career ? fh2_career_events_.size() : events_.size();

  const float rx0 = 20.0f;
  const float ry0 = 68.0f;
  const float rw = std::min(400.0f, vw * 0.33f);
  const float ry1 = vh - 48.0f;
  out_ui.shadow(rx0, ry0, rx0 + rw, ry1, ui::rgba(0, 0, 0, 128), 8.0f, 8.0f);
  out_ui.rect(rx0, ry0, rx0 + rw, ry1, card_bg_top(), 8.0f, card_bg_bottom());
  out_ui.frame(rx0, ry0, rx0 + rw, ry1, card_border_color(), 1.0f, 8.0f);
  out_ui.rect(rx0, ry0, rx0 + 4.0f, ry1, accent, 2.0f);

  ui::TextStyle hdr_st{};
  hdr_st.size = 14.0f;
  hdr_st.color = ui::rgba(248, 250, 255, 255);
  hdr_st.font = ui::Font::kE;
  const char* ep_title = fh2_career ? profile_.career_events_header_title : profile_.event_picker_header_title;
  draw_fitted_text(out_ui, rx0 + 18.0f, ry0 + 14.0f, ep_title, hdr_st, rw - 88.0f, 10.0f);

  char cbuf[32];
  std::snprintf(cbuf, sizeof(cbuf), "%zu/%zu", total_rows == 0u ? 0u : (event_cursor_ + 1u), total_rows);
  ui::TextStyle cnt_st{};
  cnt_st.size = 10.5f;
  cnt_st.color = ui::rgba(168, 188, 210, 235);
  cnt_st.align = ui::Align::kRight;
  cnt_st.font = ui::Font::kD;
  draw_fitted_text(out_ui, rx0 + rw - 16.0f, ry0 + 17.0f, cbuf, cnt_st, 60.0f, 8.0f);
  out_ui.rect(rx0 + 16.0f, ry0 + 44.0f, rx0 + rw - 16.0f, ry0 + 45.0f, ui::rgba(255, 255, 255, 32));

  if (fh2_career) {
    render_event_list_fh2(out_ui, rx0, ry0 + 56.0f, rw, ry1);
  } else {
    render_event_list_generic(out_ui, rx0, ry0 + 56.0f, rw, ry1);
  }

  const float cw = std::min(290.0f, vw * 0.24f);
  const float cx0 = vw - 20.0f - cw;
  const float cy0 = 68.0f;
  const float ch = 338.0f;
  if (total_rows > 0 && cx0 > rx0 + rw + 80.0f) {
    render_event_detail_card(out_ui, cx0, cy0, cw, ch);
    render_event_secondary_card(out_ui, cx0, cy0 + ch + 14.0f, cw, vh);
  }
}

}  // namespace carview
