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

ShellStepResult MultiGameShell::handle_pointer(float px, float py, uint32_t fb_w, uint32_t fb_h, bool clicked) {
  ShellStepResult res{};
  if (screen_ == ShellScreen::kHidden || fb_w == 0 || fb_h == 0) return res;
  if (!std::isfinite(px) || !std::isfinite(py)) return res;

  const float ui_scale = std::clamp(static_cast<float>(fb_h) / 720.0f, 1.0f, 3.0f);
  const float vw = static_cast<float>(fb_w) / ui_scale;
  const float vh = static_cast<float>(fb_h) / ui_scale;
  const float lx = px / ui_scale;
  const float ly = py / ui_scale;

  switch (screen_) {
    case ShellScreen::kMainMenu:
      return handle_pointer_main_menu(lx, ly, vw, vh, clicked);
    case ShellScreen::kEventPicker:
      return handle_pointer_event_picker(lx, ly, vw, vh, clicked);
    case ShellScreen::kGarage:
      return handle_pointer_garage(lx, ly, vw, vh, clicked);
    case ShellScreen::kUpgradeTuning:
      return handle_pointer_upgrade_tuning(lx, ly, vw, vh, clicked);
    case ShellScreen::kPreRace:
      return handle_pointer_pre_race(lx, ly, vw, vh, clicked);
    case ShellScreen::kPostRace:
      return handle_pointer_post_race(lx, ly, vw, vh, clicked);
    case ShellScreen::kLiveryEditor:
      return handle_pointer_livery(lx, ly, vw, vh, clicked);
    case ShellScreen::kPerks:
      return handle_pointer_perks(lx, ly, vw, vh, clicked);
    case ShellScreen::kStarterCar:
      return handle_pointer_starter_car(lx, ly, vw, vh, clicked);
    case ShellScreen::kWheelspin:
      if (clicked &&
          point_in_rect(lx, ly, vw * 0.5f - 220.0f, vh * 0.5f + 90.0f, vw * 0.5f - 10.0f, vh * 0.5f + 160.0f)) {
        res.spin_fh2_wheelspin = true;
      } else if (clicked &&
                 point_in_rect(lx, ly, vw * 0.5f + 10.0f, vh * 0.5f + 90.0f, vw * 0.5f + 180.0f, vh * 0.5f + 160.0f)) {
        open(ShellScreen::kMainMenu);
      }
      return res;
    case ShellScreen::kHidden:
      break;
  }
  return res;
}

ShellStepResult MultiGameShell::handle_pointer_main_menu(float lx, float ly, float vw, float vh, bool clicked) {
  ShellStepResult res{};
  const size_t items_cnt = shell_titles::main_menu_items(profile_, fh2_pause_tab_).second;
  const float rx0 = 20.0f;
  const float ry0 = 68.0f;
  const float rw = std::min(372.0f, vw * 0.31f);
  const float ry1 = vh - 48.0f;
  const float list_y0 = ry0 + 66.0f;
  const float avail_h = (ry1 - 44.0f) - list_y0;
  const float row_step = std::min(58.0f, avail_h / static_cast<float>(items_cnt));
  const float row_h = std::max(36.0f, row_step - 6.0f);

  for (size_t i = 0; i < items_cnt; ++i) {
    const float y0 = list_y0 + static_cast<float>(i) * row_step;
    const float y1 = y0 + row_h;
    if (point_in_rect(lx, ly, rx0 + 14.0f, y0, rx0 + rw - 14.0f, y1)) {
      main_cursor_ = i;
      if (clicked) return handle_input(ShellNavInput::kConfirm);
      return res;
    }
  }
  return res;
}

ShellStepResult MultiGameShell::handle_pointer_event_picker(float lx, float ly, float vw, float vh, bool clicked) {
  ShellStepResult res{};
  const float rx0 = 20.0f;
  const float ry0 = 68.0f;
  const float rw = std::min(400.0f, vw * 0.33f);
  const float ry1 = vh - 48.0f;
  const size_t max_vis = 7;
  const float list_y0 = ry0 + 56.0f;
  const float row_step = 74.0f;
  const float row_h = 66.0f;
  const size_t total_rows = has_fh2_career_events() ? fh2_career_events_.size() : events_.size();
  const size_t win_start = (event_cursor_ >= max_vis) ? (event_cursor_ - max_vis + 1) : 0;

  for (size_t i = 0; i < max_vis && (win_start + i) < total_rows; ++i) {
    const float y0 = list_y0 + static_cast<float>(i) * row_step;
    const float y1 = y0 + row_h;
    if (y1 > ry1 - 12.0f) break;
    if (point_in_rect(lx, ly, rx0 + 14.0f, y0, rx0 + rw - 14.0f, y1)) {
      event_cursor_ = win_start + i;
      if (clicked) return handle_input(ShellNavInput::kConfirm);
      return res;
    }
  }

  // Right-hand Event Detail Card CTA button ("ENTER - PRE-RACE" / "[ENTER] LAUNCH EVENT").
  const float cw = std::min(290.0f, vw * 0.24f);
  const float cx0 = vw - 20.0f - cw;
  const float cy0 = 68.0f;
  const float ch = 338.0f;
  if (total_rows > 0 && cx0 > rx0 + rw + 80.0f &&
      point_in_rect(lx, ly, cx0 + 18.0f, cy0 + ch - 58.0f, cx0 + cw - 18.0f, cy0 + ch - 18.0f)) {
    if (clicked) return handle_input(ShellNavInput::kConfirm);
    return res;
  }

  // Optional FH2 Barn Find Claim CTA button beneath Event Detail Card.
  if (profile_.has_barn_finds && !fh2_barn_finds_.empty() && cx0 > rx0 + rw + 80.0f) {
    const int claim_slot = first_claimable_barn_find_slot();
    if (claim_slot >= 0) {
      const float sy0 = cy0 + ch + 14.0f;
      const float sh = std::min(128.0f, std::max(96.0f, (vh - 48.0f) - sy0));
      if (sy0 + sh <= vh - 44.0f &&
          point_in_rect(lx, ly, cx0 + 18.0f, sy0 + sh - 42.0f, cx0 + cw - 18.0f, sy0 + sh - 12.0f)) {
        if (clicked) return handle_input(ShellNavInput::kTabNext);
        return res;
      }
    }
  }
  return res;
}

ShellStepResult MultiGameShell::handle_pointer_garage(float lx, float ly, float vw, float vh, bool clicked) {
  ShellStepResult res{};
  const float rx0 = 20.0f;
  const float ry0 = 68.0f;
  const float rw = std::min(388.0f, vw * 0.32f);
  const float ry1 = vh - 48.0f;
  const float tab_y0 = ry0 + 14.0f;
  const float tab_h = 30.0f;
  const float tab_w = 0.5f * (rw - 36.0f);

  for (int t = 0; t < 2; ++t) {
    const float tx0 = rx0 + 14.0f + static_cast<float>(t) * (tab_w + 8.0f);
    if (point_in_rect(lx, ly, tx0, tab_y0, tx0 + tab_w, tab_y0 + tab_h)) {
      if (clicked && garage_tab_ != t) {
        garage_tab_ = t;
        garage_cursor_ = 0;
        clamp_cursors();
      }
      return res;
    }
  }

  // Manufacturer filter pill bar ("MAKE: ALL (< / >)") directly beneath tabs.
  const float filter_y0 = tab_y0 + tab_h + 6.0f;
  const float filter_h = 26.0f;
  if (point_in_rect(lx, ly, rx0 + 14.0f, filter_y0, rx0 + rw - 14.0f, filter_y0 + filter_h)) {
    if (clicked) {
      const float split_x = rx0 + 14.0f + 0.35f * (rw - 28.0f);
      cycle_garage_make_filter(lx < split_x ? -1 : +1);
    }
    return res;
  }

  const auto vis = visible_garage_indices();
  const float list_y0 = tab_y0 + tab_h + 40.0f;
  const size_t max_vis = 8;
  const float row_step = 60.0f;
  const float row_h = 54.0f;
  const size_t win_start = (garage_cursor_ >= max_vis) ? (garage_cursor_ - max_vis + 1) : 0;

  for (size_t i = 0; i < max_vis && (win_start + i) < vis.size(); ++i) {
    const float y0 = list_y0 + static_cast<float>(i) * row_step;
    const float y1 = y0 + row_h;
    if (y1 > ry1 - 10.0f) break;
    if (point_in_rect(lx, ly, rx0 + 14.0f, y0, rx0 + rw - 14.0f, y1)) {
      garage_cursor_ = win_start + i;
      if (clicked) return handle_input(ShellNavInput::kConfirm);
      return res;
    }
  }

  // Right-hand Car Spec Card Buy / Select CTA button.
  const float cw = std::min(292.0f, vw * 0.25f);
  const float cx0 = vw - 20.0f - cw;
  const float cy0 = 68.0f;
  const bool sel_has_thumb = !vis.empty() && cars_[vis[garage_cursor_]].has_thumb;
  const float ch = garage_detail_card_height(sel_has_thumb, profile_.garage_detail_card_extra_h);
  const float by0 = cy0 + ch - 62.0f;
  const float by1 = cy0 + ch - 18.0f;
  if (!vis.empty() && cx0 > rx0 + rw + 100.0f && point_in_rect(lx, ly, cx0 + 18.0f, by0, cx0 + cw - 18.0f, by1)) {
    if (clicked) return handle_input(ShellNavInput::kConfirm);
    return res;
  }
  if (profile_.has_garage_showroom_turntable && !vis.empty() && cx0 > rx0 + rw + 100.0f) {
    const float sh_y0 = cy0 + ch + 10.0f;
    const float sh_h = 34.0f;
    if (sh_y0 + sh_h <= vh - 46.0f && point_in_rect(lx, ly, cx0, sh_y0, cx0 + cw, sh_y0 + sh_h)) {
      if (clicked) {
        res.open_fh2_showroom = true;
        status_banner_ = "LAUNCHING HORIZON AUTOSHOW TURNTABLE";
        close();
      }
      return res;
    }
    const int claim_slot = first_claimable_barn_find_slot();
    if (claim_slot >= 0) {
      const float bf_y0 = sh_y0 + sh_h + 10.0f;
      const float bf_h = 54.0f;
      if (bf_y0 + bf_h <= vh - 46.0f && point_in_rect(lx, ly, cx0, bf_y0, cx0 + cw, bf_y0 + bf_h)) {
        if (clicked) {
          auto& barn = fh2_barn_finds_[static_cast<size_t>(claim_slot)];
          barn.claimed = true;
          res.claim_barn_find_idx = barn.index;
          res.save_requested = true;
          status_banner_ = "CLAIMED BARN FIND: " + upper_ascii(barn.name);
        }
        return res;
      }
    }
  }
  return res;
}

ShellStepResult MultiGameShell::handle_pointer_pre_race(float lx, float ly, float vw, float vh, bool clicked) {
  ShellStepResult res{};
  const float mw = std::min(808.0f, vw - 48.0f);
  const float mh = std::min(556.0f, vh - 120.0f);
  const float mx0 = 0.5f * (vw - mw);
  const float my0 = 0.5f * (vh - mh) + 10.0f;
  const float my1 = my0 + mh;
  const float hdr_h = 64.0f;
  const float body_y0 = my0 + hdr_h + 18.0f;
  const float body_y1 = my1 - 18.0f;
  const float col_gap = 28.0f;
  const float col_w = 0.5f * (mw - 44.0f - col_gap);
  const float lx0 = mx0 + 22.0f;
  const float rx0 = lx0 + col_w + col_gap;

  // Pre-Race right-column tabs: ASSISTS (0) | DIFFICULTY (1) at header line [body_y0 - 2 .. body_y0 + 20].
  const float ptab_w = 0.5f * (col_w - 6.0f);
  for (int pt = 0; pt < 2; ++pt) {
    const float tx0 = rx0 + static_cast<float>(pt) * (ptab_w + 6.0f);
    if (point_in_rect(lx, ly, tx0, body_y0 - 2.0f, tx0 + ptab_w, body_y0 + 20.0f)) {
      if (clicked) set_prerace_tab(pt);
      return res;
    }
  }

  const float a_y0 = body_y0 + 26.0f;
  if (prerace_tab_ == 0) {
    const float a_step = 56.0f;
    const float a_h = 48.0f;
    for (size_t i = 0; i < 4; ++i) {
      const float y0 = a_y0 + static_cast<float>(i) * a_step;
      if (point_in_rect(lx, ly, rx0, y0, rx0 + col_w, y0 + a_h)) {
        prerace_cursor_ = i;
        if (clicked) return handle_input(ShellNavInput::kConfirm);
        return res;
      }
    }
  } else {
    const float a_step = 48.0f;
    const float a_h = 42.0f;
    for (size_t i = 0; i < 5; ++i) {
      const float y0 = a_y0 + static_cast<float>(i) * a_step;
      if (point_in_rect(lx, ly, rx0, y0, rx0 + col_w, y0 + a_h)) {
        prerace_cursor_ = i;
        if (clicked) return handle_input(ShellNavInput::kConfirm);
        return res;
      }
    }
  }

  const float btn_h = 68.0f;
  const float btn_y0 = body_y1 - btn_h;
  if (point_in_rect(lx, ly, rx0, btn_y0, rx0 + col_w, body_y1)) {
    prerace_cursor_ = (prerace_tab_ == 0) ? 4u : 5u;
    if (clicked) return handle_input(ShellNavInput::kConfirm);
    return res;
  }
  return res;
}

ShellStepResult MultiGameShell::handle_pointer_post_race(float lx, float ly, float vw, float vh, bool clicked) {
  ShellStepResult res{};
  const float mw = std::min(840.0f, vw - 48.0f);
  const float mh = std::min(568.0f, vh - 116.0f);
  const float mx0 = 0.5f * (vw - mw);
  const float my0 = 0.5f * (vh - mh) + 10.0f;
  const float my1 = my0 + mh;
  const float body_y1 = my1 - 18.0f;
  const float col_gap = 26.0f;
  const float left_w = (mw - 44.0f - col_gap) * 0.52f;
  const float right_w = (mw - 44.0f - col_gap) - left_w;
  const float lx0 = mx0 + 22.0f;
  const float rx0 = lx0 + left_w + col_gap;
  const float btn_h = 64.0f;
  const float btn_y0 = body_y1 - btn_h;

  if (point_in_rect(lx, ly, rx0, btn_y0, rx0 + right_w, body_y1)) {
    if (clicked) return handle_input(ShellNavInput::kConfirm);
    return res;
  }
  return res;
}

ShellStepResult MultiGameShell::handle_pointer_perks(float lx, float ly, float vw, float vh, bool clicked) {
  ShellStepResult res{};
  const PerksLayout L = compute_perks_layout(vw, vh);

  // Hit-test all 25 tiles in the 5x5 FH2 Perks grid.
  for (size_t idx = 0; idx < kFh2PerkCount; ++idx) {
    const size_t r = idx / 5u;
    const size_t c = idx % 5u;
    const float tx0 = L.grid_x0 + static_cast<float>(c) * (L.tile_w + L.tile_gap);
    const float ty0 = L.grid_y0 + static_cast<float>(r) * (L.tile_h + L.tile_gap);
    if (point_in_rect(lx, ly, tx0, ty0, tx0 + L.tile_w, ty0 + L.tile_h)) {
      perk_cursor_ = idx;
      if (clicked) return handle_input(ShellNavInput::kConfirm);
      return res;
    }
  }

  // Right-hand UNLOCK PERK CTA button.
  if (point_in_rect(lx, ly, L.cx0 + 18.0f, L.unlock_btn_y0, L.cx0 + L.cw - 18.0f, L.unlock_btn_y0 + L.unlock_btn_h)) {
    if (clicked) return handle_input(ShellNavInput::kConfirm);
    return res;
  }

  // Right-hand SPIN WHEELSPIN CTA button.
  if (point_in_rect(lx, ly, L.cx0 + 18.0f, L.spin_btn_y0, L.cx0 + L.cw - 18.0f, L.spin_btn_y0 + L.spin_btn_h)) {
    if (clicked) return handle_input(ShellNavInput::kTabNext);
    return res;
  }
  return res;
}

ShellStepResult MultiGameShell::handle_pointer_starter_car(float lx, float ly, float vw, float vh, bool clicked) {
  ShellStepResult res{};
  const auto& opts = effective_starter_options();
  if (opts.empty()) return res;
  const StarterCarLayout L = compute_starter_car_layout(vw, vh, opts.size());
  const size_t win_start = (opts.size() > L.visible_cards && starter_cursor_ >= L.visible_cards)
                               ? (starter_cursor_ - L.visible_cards + 1u)
                               : 0u;
  for (size_t i = 0; i < L.visible_cards && (win_start + i) < opts.size(); ++i) {
    const float cx0 = L.cards_x0 + static_cast<float>(i) * (L.card_w + L.card_gap);
    if (point_in_rect(lx, ly, cx0, L.cards_y0, cx0 + L.card_w, L.cards_y0 + L.card_h)) {
      starter_cursor_ = win_start + i;
      if (clicked) return handle_input(ShellNavInput::kConfirm);
      return res;
    }
  }
  return res;
}

}  // namespace carview
