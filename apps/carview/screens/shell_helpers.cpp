#include "screens/shell_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "shift/core/string_utils.h"

namespace carview::shell_detail {
using shift::core::lower_ascii;
using shift::core::upper_ascii;

ResolvedFh2Perk resolve_fh2_perk_at(const std::vector<ShellFh2PerkEntry>& perks, size_t idx) {
  const size_t clamped = std::min<size_t>(idx, MultiGameShell::kFh2PerkCount - 1u);
  const int target_r = static_cast<int>(clamped / 5u);
  const int target_c = static_cast<int>(clamped % 5u);
  if (!perks.empty()) {
    for (const auto& p : perks) {
      if (p.row == target_r && p.col == target_c) {
        return ResolvedFh2Perk{p.id, p.row, p.col, std::max(1, p.cost_sp), p.title, p.desc};
      }
    }
    if (clamped < perks.size()) {
      const auto& p = perks[clamped];
      return ResolvedFh2Perk{p.id, target_r, target_c, std::max(1, p.cost_sp), p.title, p.desc};
    }
  }
  const auto& fb = fh2_perk_specs()[clamped];
  return ResolvedFh2Perk{static_cast<int>(clamped), target_r, target_c, fb.cost_sp, fb.title, fb.effect_desc};
}

int fh2_perk_id_at(const std::vector<ShellFh2PerkEntry>& perks, size_t idx) {
  const size_t clamped = std::min<size_t>(idx, MultiGameShell::kFh2PerkCount - 1u);
  const int target_r = static_cast<int>(clamped / 5u);
  const int target_c = static_cast<int>(clamped % 5u);
  if (!perks.empty()) {
    for (const auto& p : perks) {
      if (p.row == target_r && p.col == target_c) return p.id;
    }
    if (clamped < perks.size()) return perks[clamped].id;
  }
  return static_cast<int>(clamped);
}

bool fh2_perk_unlocked_id(uint32_t mask, int perk_id) {
  return perk_id >= 0 && perk_id < static_cast<int>(MultiGameShell::kFh2PerkCount) &&
         ((mask & (1u << static_cast<uint32_t>(perk_id))) != 0u);
}

bool fh2_perk_unlocked(uint32_t mask, size_t idx) {
  return idx < MultiGameShell::kFh2PerkCount && ((mask & (1u << idx)) != 0u);
}

bool fh2_perk_adjacent_to_unlocked_grid(const std::vector<ShellFh2PerkEntry>& perks, uint32_t mask, size_t idx) {
  if (idx >= MultiGameShell::kFh2PerkCount) return false;
  const int self_id = fh2_perk_id_at(perks, idx);
  if (fh2_perk_unlocked_id(mask, self_id)) return false;
  const size_t r = idx / 5u;
  const size_t c = idx % 5u;
  if (r > 0 && fh2_perk_unlocked_id(mask, fh2_perk_id_at(perks, (r - 1u) * 5u + c))) return true;
  if (r + 1u < 5u && fh2_perk_unlocked_id(mask, fh2_perk_id_at(perks, (r + 1u) * 5u + c))) return true;
  if (c > 0 && fh2_perk_unlocked_id(mask, fh2_perk_id_at(perks, r * 5u + (c - 1u)))) return true;
  if (c + 1u < 5u && fh2_perk_unlocked_id(mask, fh2_perk_id_at(perks, r * 5u + (c + 1u)))) return true;
  return false;
}

size_t fh2_perk_unlocked_count(uint32_t mask) {
  size_t count = 0;
  for (size_t i = 0; i < MultiGameShell::kFh2PerkCount; ++i) {
    if (fh2_perk_unlocked(mask, i)) ++count;
  }
  return count;
}

PerksLayout compute_perks_layout(float vw, float vh) {
  PerksLayout L{};
  L.cy0 = 68.0f;
  L.cy1 = vh - 48.0f;
  L.cw = std::min(368.0f, vw * 0.30f);
  L.cx0 = vw - 20.0f - L.cw;

  L.gx0 = 20.0f;
  L.gy0 = 68.0f;
  L.gy1 = vh - 48.0f;
  L.gw = std::max(320.0f, L.cx0 - L.gx0 - 16.0f);

  L.grid_x0 = L.gx0 + 18.0f;
  L.grid_y0 = L.gy0 + 66.0f;
  L.tile_gap = 10.0f;
  const float grid_w = L.gw - 36.0f;
  const float grid_h = (L.gy1 - 18.0f) - L.grid_y0;
  L.tile_w = std::max(44.0f, (grid_w - 4.0f * L.tile_gap) / 5.0f);
  L.tile_h = std::max(44.0f, (grid_h - 4.0f * L.tile_gap) / 5.0f);

  L.unlock_btn_h = 48.0f;
  L.unlock_btn_y0 = L.cy0 + 276.0f;
  L.spin_btn_h = 52.0f;
  L.spin_btn_y0 = L.cy1 - 16.0f - L.spin_btn_h;
  return L;
}

StarterCarLayout compute_starter_car_layout(float vw, float vh, size_t total_opts) {
  StarterCarLayout L{};
  L.visible_cards = std::clamp<size_t>(total_opts, 1u, 3u);
  L.mw = std::min(1120.0f, std::max(360.0f, vw - 64.0f));
  L.mh = std::min(568.0f, std::max(380.0f, vh - 116.0f));
  L.mx0 = 0.5f * (vw - L.mw);
  const float avail_top = 54.0f;
  const float avail_bot = vh - 34.0f;
  L.my0 = avail_top + 0.5f * std::max(0.0f, (avail_bot - avail_top) - L.mh);

  const float pad_x = 28.0f;
  L.card_gap = 22.0f;
  const float inner_w = std::max(180.0f, L.mw - 2.0f * pad_x);
  L.card_w = (inner_w - static_cast<float>(L.visible_cards - 1u) * L.card_gap) / static_cast<float>(L.visible_cards);
  if (L.visible_cards == 1u) {
    L.card_w = std::min(L.card_w, 420.0f);
  } else if (L.visible_cards == 2u) {
    L.card_w = std::min(L.card_w, 400.0f);
  }
  const float total_cards_w =
      static_cast<float>(L.visible_cards) * L.card_w + static_cast<float>(L.visible_cards - 1u) * L.card_gap;
  L.cards_x0 = L.mx0 + 0.5f * (L.mw - total_cards_w);
  L.cards_y0 = L.my0 + 112.0f;
  L.prompt_h = 40.0f;
  L.prompt_y0 = L.my0 + L.mh - 16.0f - L.prompt_h;
  L.card_h = std::max(220.0f, (L.prompt_y0 - 16.0f) - L.cards_y0);
  return L;
}

BarnFindCounts compute_barn_find_counts(const std::vector<Fh2BarnFindRow>& barns) {
  BarnFindCounts c{};
  c.total = barns.empty() ? 10u : barns.size();
  for (const auto& b : barns) {
    if (b.discovered || b.restored || b.claimed) ++c.found;
    if (b.restored && !b.claimed) ++c.ready;
  }
  return c;
}

const char* vinyl_shape_label(cars::livery::VinylShapeKind kind) {
  switch (kind) {
    case cars::livery::VinylShapeKind::kRect:
      return "MOTORSPORT BAND";
    case cars::livery::VinylShapeKind::kStripe:
      return "RACING STRIPE";
    case cars::livery::VinylShapeKind::kCircle:
      return "CIRCLE";
    case cars::livery::VinylShapeKind::kRing:
      return "CIRCLE RING";
    case cars::livery::VinylShapeKind::kTriangle:
      return "TRIANGLE";
    case cars::livery::VinylShapeKind::kChevron:
      return "CHEVRON";
    case cars::livery::VinylShapeKind::kStar:
      return "STAR";
    case cars::livery::VinylShapeKind::kChecker:
      return "CHECKERED FLAG";
    case cars::livery::VinylShapeKind::kFlame:
      return "FLAME SWOOSH";
    case cars::livery::VinylShapeKind::kSunburst:
      return "SUNBURST";
    case cars::livery::VinylShapeKind::kGradient:
      return "GRADIENT";
    case cars::livery::VinylShapeKind::kNumberPlate:
      return "NUMBER PLATE";
    case cars::livery::VinylShapeKind::kCustomStamp:
      return "CUSTOM STAMP";
  }
  return "VINYL SHAPE";
}

const char* vinyl_side_label(cars::livery::VinylSide side) {
  switch (side) {
    case cars::livery::VinylSide::kTop:
      return "TOP";
    case cars::livery::VinylSide::kLeft:
      return "LEFT";
    case cars::livery::VinylSide::kRight:
      return "RIGHT";
    case cars::livery::VinylSide::kFront:
      return "FRONT";
    case cars::livery::VinylSide::kRear:
      return "REAR";
    case cars::livery::VinylSide::kWing:
      return "WING";
  }
  return "TOP";
}

uint32_t rgb_to_u32(const std::array<float, 3>& rgb, uint8_t alpha) {
  const auto to_u8 = [](float v) -> uint8_t { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
  return ui::rgba(to_u8(rgb[0]), to_u8(rgb[1]), to_u8(rgb[2]), alpha);
}

uint32_t rgba_to_u32(const std::array<float, 4>& c) {
  const auto to_u8 = [](float v) -> uint8_t { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
  return ui::rgba(to_u8(c[0]), to_u8(c[1]), to_u8(c[2]), to_u8(c[3]));
}

float wrap_deg_0_355(float deg) {
  float r = std::fmod(deg, 360.0f);
  if (r < 0.0f) r += 360.0f;
  const float snapped = std::round(r / 5.0f) * 5.0f;
  if (snapped >= 360.0f || snapped < 0.0f) return 0.0f;
  return snapped;
}

LiveryEditorLayout compute_livery_layout(float vw, float vh) {
  LiveryEditorLayout L{};
  L.rx0 = 20.0f;
  L.ry0 = 68.0f;
  L.rw = std::min(360.0f, vw * 0.30f);
  L.ry1 = vh - 48.0f;
  L.inner_x0 = L.rx0 + 14.0f;
  L.inner_w = L.rw - 28.0f;
  L.tab_y0 = L.ry0 + 12.0f;
  L.tab_h = 28.0f;
  L.tab_gap = 6.0f;
  L.tab_w = (L.inner_w - 2.0f * L.tab_gap) / 3.0f;
  L.slider_track_x0 = L.inner_x0 + 10.0f;
  L.slider_track_x1 = L.inner_x0 + L.inner_w - 10.0f;

  L.cw = std::min(300.0f, vw * 0.25f);
  L.cx0 = vw - 20.0f - L.cw;
  L.cy0 = 68.0f;
  L.ch = 476.0f;
  L.show_right_card = (L.cx0 > L.rx0 + L.rw + 80.0f);
  L.rcta_apply_y0 = L.cy0 + L.ch - 106.0f;
  L.rcta_apply_h = 40.0f;
  L.rcta_sub_y0 = L.cy0 + L.ch - 58.0f;
  L.rcta_sub_h = 38.0f;
  return L;
}

std::string sanitize_ui_text(std::string_view s) {
  std::string out;
  out.reserve(s.size() + 4);
  for (char ch : s) {
    const unsigned char uc = static_cast<unsigned char>(ch);
    if (ch == '|') {
      out.push_back('-');
    } else if (ch == '\t' || ch == '\r' || ch == '\n') {
      out.push_back(' ');
    } else if (uc >= 32u && uc <= 126u) {
      if (ch == '~' || ch == '^' || ch == '`') {
        out.push_back('-');
      } else if (ch == '{' || ch == '}') {
        out.push_back(' ');  // avoid accidental ui::List style-tag parsing
      } else {
        out.push_back(ch);
      }
    }
  }
  return out;
}

std::string fit_text(std::string_view raw, const ui::TextStyle& style, float max_w) {
  std::string s = sanitize_ui_text(raw);
  if (max_w <= 4.0f || s.empty()) return {};
  if (ui::List::measure(s, style) <= max_w) return s;

  constexpr std::string_view kEllipsis = "...";
  const float ell_w = ui::List::measure(kEllipsis, style);
  if (ell_w >= max_w) return {};

  size_t lo = 0;
  size_t hi = s.size();
  while (lo < hi) {
    const size_t mid = lo + (hi - lo + 1) / 2;
    const std::string cand = s.substr(0, mid) + "...";
    if (ui::List::measure(cand, style) <= max_w) {
      lo = mid;
    } else {
      hi = mid - 1;
    }
  }
  while (lo > 0 && s[lo - 1] == ' ') --lo;
  return s.substr(0, lo) + "...";
}

// Draws sanitized text constrained to `max_w`, smoothly shrinking font size down
// to `min_size` for wider proportional .dt VFonts before eliding with "...".
// Preserves vertical centering relative to the original style.size.
float draw_fitted_text(ui::List& out_ui, float x, float y, std::string_view raw, const ui::TextStyle& base_style,
                       float max_w, float min_size) {
  std::string clean = sanitize_ui_text(raw);
  if (max_w <= 4.0f || clean.empty()) return 0.0f;

  ui::TextStyle st = base_style;
  const float floor_sz = (min_size > 0.0f) ? std::min(min_size, st.size) : std::max(7.0f, st.size * 0.72f);
  if (ui::List::measure(clean, st) > max_w) {
    while (st.size > floor_sz + 0.05f && ui::List::measure(clean, st) > max_w) {
      st.size = std::max(floor_sz, st.size - 0.5f);
    }
  }
  const float dy = 0.5f * (base_style.size - st.size);
  const std::string fitted = fit_text(clean, st, max_w);
  if (fitted.empty()) return 0.0f;
  return out_ui.text(x, y + dy, fitted, st);
}

void draw_wrapped_text(ui::List& out_ui, float x, float y, std::string_view raw, const ui::TextStyle& style,
                       float max_w, float line_step, int max_lines, float min_size) {
  const std::string clean = sanitize_ui_text(raw);
  if (clean.empty() || max_w <= 8.0f || max_lines <= 0) return;

  std::vector<std::string> words;
  size_t pos = 0;
  while (pos < clean.size()) {
    while (pos < clean.size() && clean[pos] == ' ') ++pos;
    if (pos >= clean.size()) break;
    size_t end = pos;
    while (end < clean.size() && clean[end] != ' ') ++end;
    words.push_back(clean.substr(pos, end - pos));
    pos = end;
  }

  std::vector<std::string> lines;
  std::string cur;
  for (size_t i = 0; i < words.size(); ++i) {
    const std::string cand = cur.empty() ? words[i] : (cur + " " + words[i]);
    if (static_cast<int>(lines.size()) + 1 == max_lines) {
      cur = cand;
    } else if (cur.empty() || ui::List::measure(cand, style) <= max_w) {
      cur = cand;
    } else {
      lines.push_back(cur);
      cur = words[i];
    }
  }
  if (!cur.empty()) lines.push_back(cur);

  for (size_t i = 0; i < lines.size(); ++i) {
    draw_fitted_text(out_ui, x, y + static_cast<float>(i) * line_step, lines[i], style, max_w, min_size);
  }
}

uint32_t fh2_wristband_color(std::string_view name) {
  const std::string low = lower_ascii(name);
  if (low.find("green") != std::string::npos) return ui::rgba(72, 214, 114, 255);
  if (low.find("blue") != std::string::npos) return ui::rgba(38, 196, 244, 255);
  if (low.find("pink") != std::string::npos || low.find("magenta") != std::string::npos)
    return ui::rgba(236, 56, 138, 255);
  if (low.find("purple") != std::string::npos) return ui::rgba(164, 86, 240, 255);
  if (low.find("orange") != std::string::npos) return ui::rgba(246, 146, 30, 255);
  if (low.find("gold") != std::string::npos) return ui::rgba(250, 204, 58, 255);
  return ui::rgba(248, 208, 48, 255);  // Yellow Wristband default
}

uint32_t fh2_career_category_color(std::string_view mode, std::string_view category) {
  const std::string m = lower_ascii(mode);
  const std::string c = lower_ascii(category);
  if (m == "championship" || c.find("champ") != std::string::npos) return ui::rgba(246, 152, 24, 245);
  if (m == "roadtrip" || c.find("road") != std::string::npos) return ui::rgba(28, 188, 236, 245);
  if (m == "bucketlist" || c.find("bucket") != std::string::npos) return ui::rgba(232, 48, 128, 245);
  if (m == "showcase" || c.find("showcase") != std::string::npos) return ui::rgba(236, 76, 52, 245);
  if (m == "carmeet" || c.find("meet") != std::string::npos) return ui::rgba(44, 196, 122, 245);
  return ui::rgba(246, 152, 24, 245);
}

std::string fh2_career_category_label(const Fh2CareerEventRow& row) {
  if (!row.category.empty()) return upper_ascii(row.category);
  const std::string m = lower_ascii(row.mode);
  if (m == "championship") return "CHAMPIONSHIP";
  if (m == "roadtrip") return "ROAD TRIP";
  if (m == "bucketlist") return "BUCKET LIST";
  if (m == "showcase") return "SHOWCASE";
  if (m == "carmeet") return "CAR MEET";
  return "HORIZON EVENT";
}

bool uv_rect_valid(const std::array<float, 4>& uv) {
  for (float v : uv) {
    if (!std::isfinite(v)) return false;
  }
  return (uv[2] > uv[0]) && (uv[3] > uv[1]);
}

void draw_make_logo_icon(ui::List& out_ui, float x0, float y0, float w, float h, std::array<float, 4> uv, uint32_t bg) {
  out_ui.rect(x0, y0, x0 + w, y0 + h, bg, 3.0f);
  out_ui.frame(x0, y0, x0 + w, y0 + h, ui::rgba(255, 255, 255, 42), 1.0f, 3.0f);
  out_ui.image(x0 + 2.0f, y0 + 1.0f, x0 + w - 2.0f, y0 + h - 1.0f, uv, ui::rgba(255, 255, 255, 255), 2.0f);
}

void draw_car_thumbnail_banner(ui::List& out_ui, float x0, float y0, float w, float h, std::array<float, 4> thumb_uv,
                               const std::array<float, 4>* make_logo_uv) {
  out_ui.shadow(x0, y0, x0 + w, y0 + h, ui::rgba(0, 0, 0, 120), 5.0f, 5.0f);
  out_ui.rect(x0, y0, x0 + w, y0 + h, ui::rgba(10, 14, 22, 235), 5.0f);
  out_ui.image(x0 + 1.0f, y0 + 1.0f, x0 + w - 1.0f, y0 + h - 1.0f, thumb_uv, ui::rgba(255, 255, 255, 255), 4.0f);
  out_ui.frame(x0, y0, x0 + w, y0 + h, ui::rgba(255, 255, 255, 58), 1.0f, 5.0f);
  if (make_logo_uv != nullptr) {
    draw_make_logo_icon(out_ui, x0 + 6.0f, y0 + 6.0f, 32.0f, 24.0f, *make_logo_uv, ui::rgba(10, 14, 22, 210));
  }
}

float garage_detail_card_height(bool has_thumb, float extra_h) {
  if (!has_thumb) return 414.0f;
  return 494.0f + extra_h;
}

std::string format_number_commas(uint64_t v) {
  std::string digits = std::to_string(v);
  std::string out;
  out.reserve(digits.size() + digits.size() / 3);
  const size_t n = digits.size();
  for (size_t i = 0; i < n; ++i) {
    if (i > 0 && ((n - i) % 3) == 0) out.push_back(',');
    out.push_back(digits[i]);
  }
  return out;
}

std::string format_credits(uint64_t cr) {
  return format_number_commas(cr) + " CR";
}

std::string format_lap_time(double sec) {
  if (!std::isfinite(sec) || sec <= 0.0) return "--:--.--";
  const int total_cs = static_cast<int>(std::llround(sec * 100.0));
  const int mins = total_cs / 6000;
  const int secs = (total_cs / 100) % 60;
  const int cs = total_cs % 100;
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%d:%02d.%02d", mins, secs, cs);
  return buf;
}

int compute_assists_bonus_pct(const DrivingAssistsConfig& cfg) {
  int bonus = 0;
  if (!cfg.abs) bonus += 10;
  if (!cfg.tcs) bonus += 10;
  if (!cfg.stm) bonus += 10;
  if (!cfg.autobrake) bonus += 15;
  if (cfg.suggested_line == SuggestedLineMode::kBrakingOnly) {
    bonus += 5;
  } else if (cfg.suggested_line == SuggestedLineMode::kOff) {
    bonus += 10;
  }
  return bonus;
}

const char* suggested_line_label(SuggestedLineMode m) {
  switch (m) {
    case SuggestedLineMode::kOff:
      return "OFF";
    case SuggestedLineMode::kBrakingOnly:
      return "BRAKING";
    case SuggestedLineMode::kFull:
      return "FULL";
  }
  return "FULL";
}

uint32_t class_badge_color(std::string_view cls) {
  if (cls == "F") return ui::rgba(116, 130, 148, 255);
  if (cls == "E") return ui::rgba(126, 184, 56, 255);
  if (cls == "D") return ui::rgba(56, 178, 224, 255);
  if (cls == "C") return ui::rgba(232, 186, 36, 255);
  if (cls == "B") return ui::rgba(242, 114, 32, 255);
  if (cls == "A") return ui::rgba(218, 42, 44, 255);
  if (cls == "S" || cls == "S1") return ui::rgba(154, 66, 212, 255);
  if (cls == "R3" || cls == "S2") return ui::rgba(42, 108, 232, 255);
  if (cls == "R2") return ui::rgba(216, 56, 146, 255);
  if (cls == "R1") return ui::rgba(232, 194, 48, 255);
  if (cls == "X") return ui::rgba(44, 218, 168, 255);
  return ui::rgba(128, 140, 160, 255);
}

void draw_class_pi_badge(ui::List& out_ui, float x, float y, float h, std::string_view cls, int pi) {
  const float cls_w = (cls.size() >= 2) ? 30.0f : 24.0f;
  const float pi_w = 48.0f;
  const uint32_t ccol = class_badge_color(cls);

  out_ui.rect(x, y, x + cls_w, y + h, ccol, 3.0f);
  out_ui.rect(x + cls_w + 1.0f, y, x + cls_w + 1.0f + pi_w, y + h, ui::rgba(244, 247, 252, 255), 3.0f);

  ui::TextStyle cst{};
  cst.size = std::clamp(h * 0.54f, 8.5f, 12.5f);
  cst.weight = 0.082f;
  cst.color = ui::rgba(255, 255, 255, 255);
  cst.align = ui::Align::kCenter;
  cst.font = ui::Font::kD;
  const float ty = y + 0.5f * (h - cst.size);
  draw_fitted_text(out_ui, x + 0.5f * cls_w, ty, cls, cst, cls_w - 3.0f, 7.2f);

  ui::TextStyle pst{};
  pst.size = std::clamp(h * 0.48f, 8.2f, 11.0f);
  pst.weight = 0.062f;
  pst.tracking = 0.06f;
  pst.color = ui::rgba(16, 20, 28, 255);
  pst.align = ui::Align::kCenter;
  pst.font = ui::Font::kD;
  const float pty = y + 0.5f * (h - pst.size);
  char pbuf[16];
  std::snprintf(pbuf, sizeof(pbuf), "%d", std::clamp(pi, 100, 999));
  draw_fitted_text(out_ui, x + cls_w + 1.0f + 0.5f * pi_w, pty, pbuf, pst, pi_w - 4.0f, 7.2f);
}

bool point_in_rect(float x, float y, float x0, float y0, float x1, float y1) {
  return x >= x0 && x <= x1 && y >= y0 && y <= y1;
}

double quantize_slider(double min_v, double max_v, double step, double t01) {
  const double clamped_t = std::clamp(t01, 0.0, 1.0);
  const double raw = min_v + (max_v - min_v) * clamped_t;
  if (step <= 0.0) return std::clamp(raw, min_v, max_v);
  const double snapped = min_v + std::round((raw - min_v) / step) * step;
  return std::clamp(snapped, min_v, max_v);
}

}  // namespace carview::shell_detail
