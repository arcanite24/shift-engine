// Retail FH1 Anark UI4 (947_HUD) race blocks, skill chain, radio station, and activation prompt overlays.
#include "forzatech_hud_retail.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "forzatech_hud_retail_internal.h"
#include "shift/core/string_utils.h"
#include "ui4_chrome.h"

namespace shift::forzatech_render {
namespace {

using namespace hud_retail_detail;

constexpr float kTimerTapeAlpha = 0.45f;
constexpr float kEndConLeft = 68.0f;
constexpr float kEndConGap = 15.0f;
constexpr float kStandingsRight = 1213.0f;
constexpr float kStandingsPad = 38.0f;
constexpr float kStandingsMinLeft = kStandingsRight - 220.0f;

void format_clock_mmss(double sec, char out[32]) {
  const long long ms = std::llround(std::max(0.0, sec) * 1000.0);
  std::snprintf(out, 32, "%02lld:%02lld.%03lld", ms / 60000, (ms / 1000) % 60, ms % 1000);
}

void bind_standings_rows(carview::SceneScreen& sc, const carview::SceneDraw& sd, const ShiftDrivingHudState& hud) {
  const int bars = find_child(sd, sc.node("PositionIndicators"), "LeaderboardBars");
  if (bars < 0 || !hud.leaderboard || hud.leaderboard_count == 0u) return;
  const auto& slots = sd.children_of(bars);
  const size_t n = std::min<size_t>(hud.leaderboard_count, 32u);
  size_t me = 0;
  for (size_t i = 0; i < n; ++i) {
    if (hud.leaderboard[i].is_player != 0u) me = i;
  }
  std::array<size_t, 4> pick{};
  size_t pick_n = 0;
  if (n <= 4 || me < 3) {
    pick_n = std::min<size_t>(n, 4);
    for (size_t i = 0; i < pick_n; ++i) pick[i] = i;
  } else {
    const size_t last = std::min(n - 1, me + 1);
    pick = {0, last - 2, last - 1, last};
    pick_n = 4;
  }
  float left = kStandingsRight;
  for (size_t k = 0; k < pick_n && k < slots.size(); ++k) {
    const int tag = find_child_path(sd, slots[k], "HUDPositionBar/Bar/TEXT_GAMERTAG");
    if (tag < 0) continue;
    const std::string_view nm(hud.leaderboard[pick[k]].name);
    const float mw = std::min(165.0f, sd.measure(tag, nm));
    const float ax = sd.at(tag)[0];
    const auto align = sd.style(tag, {}, 0).align;
    const float nl = (align == carview::ui::Align::kLeft)     ? ax
                     : (align == carview::ui::Align::kCenter) ? (ax - 0.5f * mw)
                                                              : (ax - mw);
    left = std::min(left, nl - kStandingsPad);
  }
  left = std::clamp(left, kStandingsMinLeft, kStandingsRight - 84.0f);
  for (size_t k = 0; k < slots.size(); ++k) {
    if (k >= pick_n) {
      sc.hide(slots[k]);
      continue;
    }
    const auto& row = hud.leaderboard[pick[k]];
    const int bar = find_child_path(sd, slots[k], "HUDPositionBar/Bar");
    sc.show(slots[k], 1.0f);
    sc.text(find_child(sd, bar, "TEXT_GAMERTAG"), row.name);
    char pbuf[12];
    std::snprintf(pbuf, sizeof(pbuf), "%d", std::max(1, int(row.place)));
    sc.text(find_child(sd, bar, "TEXT_POSITION"), pbuf);
    for (int icon : sd.children_of(find_child(sd, bar, "icon"))) sc.hide(icon);
    if (const int tape = find_child_path(sd, bar, "Bar/Bar"); tape >= 0) {
      sc.at(tape).dx = left - sd.rect(tape)[0];
      sc.at(tape).visible_width = kStandingsRight - left;
      if (row.is_player != 0u) {
        sc.at(tape).tint = kPlayerRow;
        sc.at(tape).alpha = 1.0f;
      }
    }
    const int time_node = find_child(sd, slots[k], "HUDPositionTime");
    if (time_node >= 0) {
      if (std::fabs(row.gap_s) >= 0.005f && std::fabs(row.gap_s) < 999.0f) {
        char gbuf[24]{};
        std::snprintf(gbuf, sizeof(gbuf), "%+.2f", double(row.gap_s));
        show_all(sc, time_node, 1.0f);
        sc.text(find_child_path(sd, time_node, "Group/TEXT_TIME"), gbuf);
      } else {
        sc.hide(time_node);
      }
    }
  }
}

void bind_radio_pill(carview::SceneScreen& sc, int parent, std::string_view text, uint32_t tint) {
  if (parent < 0) return;
  if (text.empty()) {
    sc.hide(parent);
    return;
  }
  sc.show(parent, 1.0f);
  const auto& sd = sc.scene();
  const int txt = find_child(sd, parent, "Text");
  int bar = find_child(sd, parent, "Bar");
  if (const int bar_leaf = find_child(sd, bar, "Bar"); bar_leaf >= 0) {
    sc.show(bar, 1.0f);
    bar = bar_leaf;
  }
  if (txt >= 0) {
    sc.show(txt, 1.0f);
    sc.text(txt, std::string(text));
  }
  if (txt >= 0 && bar >= 0) {
    const float tw = sd.measure(txt, text);
    const auto bounds = sd.rect(bar);
    const float full_w = std::max(80.0f, bounds[2] - bounds[0]);
    const float vis_w = std::clamp(tw + 28.0f, 70.0f, full_w);
    sc.show(bar, 1.0f);
    auto& ov = sc.at(bar);
    ov.visible_width = vis_w;
    if (sd.children_of(parent).size() > 0 && parent != bar) {
      // FH2 right-aligned Text sits at the pill's right edge; position cropped Bar [x1 = x0 + vis_w] right-aligned to txt.
      const float right_target = sd.at(txt)[0] + 12.0f;
      ov.dx = (right_target - vis_w) - bounds[0];
    } else {
      ov.dx = sd.at(txt)[0] - tw - 18.0f - bounds[0];
    }
    ov.tint = tint;
  }
}

void bind_radio_logo(carview::SceneScreen& sc, int logos, int off_node, uint8_t station_id, bool is_off) {
  const auto& sd = sc.scene();
  thread_local const fh1::UiScene* cached_scene = nullptr;
  thread_local int cached_logos = -1;
  thread_local std::array<int, 3> cached_match{-1, -1, -1};
  if (cached_scene != sd.scene() || cached_logos != logos) {
    cached_scene = sd.scene();
    cached_logos = logos;
    cached_match = {-1, -1, -1};
    static constexpr const char* kStems[3] = {"rs_bassarena", "rs_pulse", "rs_2eleven"};
    for (int st = 0; st < 3; ++st) {
      for (int child : sd.children_of(logos)) {
        if (child == off_node) continue;
        std::vector<int> stack{child};
        for (size_t i = 0; i < stack.size(); ++i) {
          const int n = stack[i];
          const std::string tk = shift::core::lower_ascii(sd.texture_key_of(n));
          if (!tk.empty() && tk.find(kStems[st]) != std::string::npos) {
            cached_match[size_t(st)] = n;
            break;
          }
          for (int c : sd.children_of(n)) stack.push_back(c);
        }
        if (cached_match[size_t(st)] >= 0) break;
      }
    }
  }
  for (int child : sd.children_of(logos)) sc.hide(child);
  if (is_off) return;
  const int match = cached_match[size_t(station_id < 3u ? station_id : 2u)];
  for (int n = match; n >= 0 && n != logos; n = sd.scene()->nodes[size_t(n)].parent) {
    sc.show(n, 1.0f);
  }
}

void draw_race_timers(carview::SceneScreen& sc, const carview::SceneDraw& sd, carview::ui::List& l,
                      const ShiftDrivingHudState& hud, const carview::SceneFrame& tl) {
  const int lines = find_child_path(sd, sc.node("HUDTimes"), "HUDTimes");
  if (lines < 0) return;
  struct Row {
    const char* title = nullptr;
    char val[32]{};
  };
  std::array<Row, 4> rows{};
  size_t row_n = 0;
  rows[row_n].title = "RACE";
  format_clock_mmss(hud.race_time_s, rows[row_n++].val);
  if (hud.circuit) {
    rows[row_n].title = "LAP";
    format_clock_mmss(hud.current_lap_s, rows[row_n++].val);
    if (hud.last_lap_s > 0.0) {
      rows[row_n].title = "LAST";
      format_clock_mmss(hud.last_lap_s, rows[row_n++].val);
    }
    if (hud.best_lap_s > 0.0) {
      rows[row_n].title = "BEST";
      format_clock_mmss(hud.best_lap_s, rows[row_n++].val);
    }
  }
  static constexpr const char* kLineNames[5] = {"LINE1", "LINE2", "LINE3", "LINE4", "LINE5"};
  static constexpr const char* kTitleNames[5] = {"TEXT_TITLE_1", "TEXT_TITLE_2", "TEXT_TITLE_3", "TEXT_TITLE_4",
                                                 "TEXT_TITLE_5"};
  static constexpr const char* kValNames[5] = {"TEXT_VALUE_1", "TEXT_VALUE_2", "TEXT_VALUE_3", "TEXT_VALUE_4",
                                               "TEXT_VALUE_5"};
  for (size_t i = 0; i < 5; ++i) {
    const int line = find_child(sd, lines, kLineNames[i]);
    if (line < 0) continue;
    if (i >= row_n) {
      sc.hide(line);
      continue;
    }
    sc.show(line, 1.0f);
    const int title = find_child(sd, line, kTitleNames[i]);
    const int vg = find_child(sd, line, "value");
    const int val = find_child(sd, vg, kValNames[i]);
    sc.show(title, 1.0f);
    sc.show(vg, 1.0f);
    sc.show(val, 1.0f);
    sc.text(title, rows[i].title);
    sc.text(val, rows[i].val);
    sc.show(find_child(sd, line, "Bar"), kTimerTapeAlpha);
    for (int c : sd.children_of(vg)) {
      if (c != val) sc.hide(c);
    }
  }
  sc.draw(l, tl, lines);
}

}  // namespace

bool RetailHudAssetHost::draw_race_blocks(carview::ui::List& l, const ShiftDrivingHudState& hud, float fw, float fh,
                                          float sc_val) const {
  if (!ready_ || !hud.in_race) return false;
  carview::SceneScreen* scp = acquire_hud_screen();
  if (!scp) return false;
  carview::SceneScreen& sc = *scp;
  const carview::SceneDraw& sd = sc.scene();
  sc.bindings().fit_text = false;
  const carview::SceneFrame tl = make_hud_frame(HudAnchor::kTopLeft, fw, fh, sc_val);
  const carview::SceneFrame tr = make_hud_frame(HudAnchor::kTopRight, fw, fh, sc_val);

  if (const int ec = sc.node("EndConditionBlock"); ec >= 0) {
    sc.show(ec, 1.0f);
    const int units = find_child(sd, ec, "TEXT_ENDCON_UNITS");
    const int cur = find_child(sd, ec, "TEXT_ENDCON_CURRENT");
    const int slash = find_child(sd, ec, "TEXT_ENDCON_SLASH");
    const int fin = find_child(sd, ec, "TEXT_ENDCON_FINAL");
    if (hud.circuit && hud.total_laps > 0) {
      sc.text(units, "LAPS");
      sc.text(cur, std::to_string(std::clamp(int(hud.lap), 1, int(hud.total_laps))));
      sc.text(slash, "/");
      sc.text(fin, std::to_string(int(hud.total_laps)));
    } else {
      const std::string pct = std::to_string(int(std::lround(std::clamp(hud.progress_01, 0.0f, 1.0f) * 100.0f))) + "%";
      const std::string lbl = "PROGRESS";
      sc.text(cur, pct);
      sc.text(units, lbl);
      sc.hide(slash);
      sc.hide(fin);
      if (cur >= 0) sc.at(cur).dx = left_at(sd, cur, pct, kEndConLeft);
      if (units >= 0) sc.at(units).dx = left_at(sd, units, lbl, kEndConLeft + sd.measure(cur, pct) + kEndConGap);
    }
    sc.draw(l, tl, ec);
  }
  draw_race_timers(sc, sd, l, hud, tl);
  if (const int pb = sc.node("PlaceBlock"); hud.total_cars > 1 && hud.place > 0 && pb >= 0) {
    sc.show(pb, 1.0f);
    sc.text(find_child(sd, pb, "TEXT_PLACE_LABEL"), "PLACE");
    sc.text(find_child(sd, pb, "TEXT_PLACE"), std::to_string(int(hud.place)));
    sc.text(find_child(sd, pb, "TEXT_PLACE_SLASH"), "/");
    sc.text(find_child(sd, pb, "TEXT_PLACE_MAX"), std::to_string(int(hud.total_cars)));
    sc.draw(l, tr, pb);
  }
  if (const int pi = sc.node("PositionIndicators"); hud.leaderboard && hud.leaderboard_count > 0u && pi >= 0) {
    bind_standings_rows(sc, sd, hud);
    sc.draw(l, tr, pi);
  }
  if (hud.countdown_digit > 0u) {
    if (const int root = sc.node("I_321_Go"), grp = find_child(sd, root, "Group"); root >= 0 && grp >= 0) {
      sc.hide(find_child(sd, grp, "Paused"));
      if (hud.countdown_digit <= 3u) {
        sc.hide(find_child(sd, grp, "GO"));
        const int tc = find_child(sd, grp, "TEXT_COUNT");
        sc.show(tc, 1.0f);
        sc.text(tc, std::to_string(int(hud.countdown_digit)));
      } else {
        sc.hide(find_child(sd, grp, "TEXT_COUNT"));
        const int go = find_child(sd, grp, "GO");
        sc.show(go, 1.0f);
        sc.text(go, "GO!");
      }
      sc.draw(l, make_hud_frame(HudAnchor::kCentre, fw, fh, sc_val), root);
    }
  }
  if (hud.wrong_way) {
    if (const int ww = sc.node("WrongWay"); ww >= 0) {
      show_all(sc, ww, 1.0f);
      sc.draw(l, make_hud_frame(HudAnchor::kTop, fw, fh, sc_val), ww);
    }
  }
  return true;
}

void RetailHudAssetHost::draw_skill_chain(carview::ui::List& l, const ShiftDrivingHudState& hud, float fw, float fh,
                                          float sc_val) const {
  if (!ready_ || !hud.skill_active || hud.skill_points <= 0) return;
  carview::SceneScreen* scp = acquire_hud_screen();
  if (!scp) return;
  carview::SceneScreen& sc = *scp;
  const carview::SceneDraw& sd = sc.scene();
  const int root = sc.node("DrivingSkill");
  if (root < 0) return;
  sc.bindings().fit_text = false;
  sc.show(root, 1.0f);
  const int sg = find_child_path(sd, root, "CompleteComponent/ScoreGroup/anim_helper");
  if (sg >= 0) {
    show_all(sc, sg, 1.0f);
    sc.hide(find_child_path(sd, root, "CompleteComponent/ScoreGroup/Background"));
    sc.hide(find_child(sd, sg, "Background"));
    sc.hide(find_child(sd, sg, "Smudge_Tape"));
    sc.hide(find_child_path(sd, sg, "Total/Flash"));
    sc.hide(find_child_path(sd, sg, "Total/Background"));
    sc.hide(find_child_path(sd, sg, "Multiplier/Flash"));
    sc.hide(find_child_path(sd, sg, "Multiplier/Background"));
    const int tot = find_child_path(sd, sg, "Total/anim_helper/TEXT_TOTAL");
    const int mult_h = find_child_path(sd, sg, "Multiplier/anim_helper");
    const int xn = find_child(sd, mult_h, "TEXT_X");
    const int mn = find_child_path(sd, mult_h, "anim_helper/TEXT_MULTIPLIER");
    const std::string pts_s = std::to_string(hud.skill_points);
    char mb[16];
    std::snprintf(mb, sizeof(mb), "%.1f", std::max(1.0f, hud.skill_mult));
    sc.text(tot, pts_s);
    sc.text(xn, "X");
    sc.text(mn, mb);
    const float tot_w = (tot >= 0) ? sd.measure(tot, pts_s) : 0.0f;
    const float x_w = (xn >= 0) ? sd.measure(xn, "X") : 0.0f;
    const float m_w = (mn >= 0) ? sd.measure(mn, mb) : 0.0f;
    constexpr float kScoreGap = 5.0f;
    const float score_left = 637.5f - 0.5f * (tot_w + kScoreGap + x_w + 1.0f + m_w);
    if (tot >= 0) {
      sc.at(tot).tint = kSkillYellow;
      sc.at(tot).dx = left_at(sd, tot, pts_s, score_left);
    }
    if (xn >= 0) sc.at(xn).dx = left_at(sd, xn, "X", score_left + tot_w + kScoreGap);
    if (mn >= 0) sc.at(mn).dx = left_at(sd, mn, mb, score_left + tot_w + kScoreGap + x_w + 1.0f);
  }
  const int sk1 = find_child_path(sd, root, "CompleteComponent/SkillGroup/Skill1/anim_helper/Skill");
  if (sk1 >= 0 && hud.skill_label[0] != '\0') {
    show_all(sc, sk1, 1.0f);
    sc.hide(find_child(sd, sk1, "Background"));
    sc.hide(find_child(sd, sk1, "Smudge_Tape"));
    sc.hide(find_child(sd, sk1, "ComboIcon"));
    const int pop_n = find_child(sd, sk1, "TEXT_POP_SKILLNAME");
    const int sv = find_child(sd, sk1, "SkillValue");
    const std::string_view sl1(hud.skill_label);
    const std::string_view sl2(hud.skill_label_2);
    sc.text(pop_n, std::string(sl1));
    sc.text(sv, sl2.empty() ? std::string{} : std::string(sl2));
    const float w1 = (pop_n >= 0) ? sd.measure(pop_n, sl1) : 0.0f;
    const float w2 = (sv >= 0 && !sl2.empty()) ? sd.measure(sv, sl2) : 0.0f;
    const float gap = (w2 > 0.0f) ? 6.0f : 0.0f;
    const float sleft = 637.5f - 0.5f * (w1 + gap + w2);
    if (pop_n >= 0) {
      sc.at(pop_n).tint = carview::ui::rgba(162, 165, 170, 224);
      sc.at(pop_n).dx = left_at(sd, pop_n, sl1, sleft);
    }
    if (sv >= 0) {
      sc.at(sv).tint = carview::ui::rgba(186, 212, 30, 224);
      if (!sl2.empty()) sc.at(sv).dx = left_at(sd, sv, sl2, sleft + w1 + gap);
    }
  }
  sc.draw(l, make_hud_frame(HudAnchor::kTop, fw, fh, sc_val), root);
}

void RetailHudAssetHost::draw_radio_station(carview::ui::List& l, const ShiftDrivingHudState& hud, float fw, float fh,
                                            float sc_val) const {
  const float alpha = (hud.radio_popup_alpha > 0.005f) ? std::clamp(hud.radio_popup_alpha, 0.0f, 1.0f)
                                                       : (hud.radio_popup_visible ? 1.0f : 0.0f);
  if (!ready_ || alpha <= 0.005f) return;
  carview::SceneScreen* scp = acquire_hud_screen();
  if (!scp) return;
  carview::SceneScreen& sc = *scp;
  const carview::SceneDraw& sd = sc.scene();
  const int root = sc.node("RadioStation");
  const int complete = find_child(sd, root, "CompleteElement");
  const int content = find_child(sd, complete, "Content");
  if (root < 0 || complete < 0 || content < 0) return;

  sc.bindings().fit_text = false;
  sc.bindings().opacity = alpha;
  sc.show(root, 1.0f);
  sc.show(complete, 1.0f);
  sc.show(content, 1.0f);
  const bool is_off = (hud.radio_off != 0u) || (hud.radio_station_id >= 3u);
  if (const int logos = find_child(sd, content, "RSLogos"); logos >= 0) {
    sc.show(logos, 1.0f);
    const int off = find_child(sd, logos, "RadioOffIcon");
    bind_radio_logo(sc, logos, off, hud.radio_station_id, is_off);
    if (is_off && off >= 0) {
      show_all(sc, off, 1.0f);
      bind_radio_pill(sc, off, "RADIO OFF", carview::ui4::kPillGrey);
    }
  }
  const int track_n = find_child(sd, content, "Track");
  const int artist_n = find_child(sd, content, "Artist");
  bind_radio_pill(sc, track_n, is_off ? std::string_view{} : std::string_view(hud.radio_track),
                  carview::ui4::kPillGrey);
  bind_radio_pill(sc, artist_n, is_off ? std::string_view{} : std::string_view(hud.radio_artist),
                  split_gear_hud_ ? carview::ui4::kPillGrey : kPlayerRow);
  if (split_gear_hud_) {
    if (const int tt = find_child(sd, track_n, "Text"); tt >= 0) sc.at(tt).tint = kSkillYellow;
    if (const int at = find_child(sd, artist_n, "Text"); at >= 0)
      sc.at(at).tint = carview::ui::rgba(245, 245, 248, 255);
    sc.at(root).dx = 20.0f;
    sc.at(root).dy = -20.0f;
  }
  sc.draw(l, make_hud_frame(HudAnchor::kBottomRight, fw, fh, sc_val), root);
}

struct PromptIconSpec {
  int col = 1;
  int row = 0;
  bool green_ring = false;
};

static PromptIconSpec select_prompt_icon(std::string_view ev_name, bool has_subtitle) {
  if (ev_name.find("GARAGE") != std::string_view::npos || ev_name.find("WORKSHOP") != std::string_view::npos)
    return {3, 2, false};
  if (ev_name.find("AUTOSHOW") != std::string_view::npos) return {6, 2, false};
  if (ev_name.find("PAINTSHOP") != std::string_view::npos) return {2, 2, false};
  if (ev_name.find("MARKETPLACE") != std::string_view::npos) return {7, 2, false};
  if (ev_name.find("OUTPOST") != std::string_view::npos) return {1, 2, false};
  if (ev_name.find("HUB") != std::string_view::npos) return {4, 2, false};
  if (ev_name.find("FESTIVAL") != std::string_view::npos && !has_subtitle) return {4, 2, false};
  return {1, 0, has_subtitle};
}

static void draw_prompt_icon_overlay(carview::ui::List& l, const carview::SceneDraw& sd,
                                     const carview::SceneFrame& frame, int nt, const std::array<float, 4>& sheet_uv,
                                     const PromptIconSpec& spec, float name_dx, float name_dy) {
  if (nt < 0) return;
  const auto ntp = sd.at(nt);
  const float icx = frame.x(ntp[0] + name_dx - 24.0f);
  const float icy = frame.y(ntp[1] + name_dy + 0.5f);
  const float hs = 33.5f * frame.s;
  const float du = (sheet_uv[2] - sheet_uv[0]) * 0.125f;
  const float dv = (sheet_uv[3] - sheet_uv[1]) * 0.125f;
  auto cell = [&](int c, int r) -> std::array<float, 4> {
    return {sheet_uv[0] + float(c) * du, sheet_uv[1] + float(r) * dv, sheet_uv[0] + float(c + 1) * du,
            sheet_uv[1] + float(r + 1) * dv};
  };
  constexpr float kPromptTiltRad = -0.04538f;
  l.image_rotated(icx, icy, hs, hs, kPromptTiltRad, cell(spec.col, spec.row), carview::ui::rgba(255, 255, 255, 255));
  if (spec.green_ring) {
    l.image_rotated(icx, icy, hs, hs, kPromptTiltRad, cell(0, 0), carview::ui::rgba(104, 224, 38, 255));
  }
}

static void draw_split_prompt_icon_overlay(const RetailHudAssetHost& retail, carview::ui::List& l,
                                           const carview::SceneDraw& sd, const carview::SceneFrame& frame, int nt,
                                           const std::array<float, 4>& sheet_uv, bool has_sheet,
                                           std::string_view ev_name, bool has_subtitle, float name_dx, float name_dy) {
  if (nt < 0) return;
  const auto ntp = sd.at(nt);
  const float icx = frame.x(ntp[0] + name_dx + 38.5f);
  const float icy = frame.y(ntp[1] + name_dy - 85.25f);
  std::array<float, 4> large_uv{};
  const bool has_large = retail.minimap_large_icon_sheet_uv(large_uv);
  const bool is_hub = (ev_name.find("HUB") != std::string_view::npos) ||
                      (ev_name.find("FESTIVAL") != std::string_view::npos && !has_subtitle);
  if (is_hub && has_large) {
    const float ldu = (large_uv[2] - large_uv[0]) * 0.125f;
    const float ldv = (large_uv[3] - large_uv[1]) * 0.125f;
    const std::array<float, 4> hub_uv{large_uv[0] + 5.0f * ldu, large_uv[1], large_uv[0] + 6.0f * ldu,
                                      large_uv[1] + 2.0f * ldv};
    const float hw = 32.0f * frame.s;
    const float hh = 64.0f * frame.s;
    l.image(icx - hw, icy - hh, icx + hw, icy + hh, hub_uv, carview::ui::rgba(255, 255, 255, 255));
    return;
  }
  const std::array<float, 4>& use_uv = has_large ? large_uv : sheet_uv;
  if (!has_large && !has_sheet) return;
  const float hs = 51.0f * frame.s;
  const float du = (use_uv[2] - use_uv[0]) * 0.125f;
  const float dv = (use_uv[3] - use_uv[1]) * 0.125f;
  const std::array<float, 4> circuit_uv{use_uv[0] + 3.0f * du, use_uv[1], use_uv[0] + 4.0f * du, use_uv[1] + dv};
  l.image(icx - hs, icy - hs, icx + hs, icy + hs, circuit_uv, carview::ui::rgba(255, 255, 255, 255));
}

static void configure_prompt_tape(carview::SceneScreen& sc, const carview::SceneDraw& sd, int name_grp, int nt,
                                  std::string_view ev_name, bool split_hud, float& name_right) {
  constexpr float kPromptTapePad = 10.0f;
  name_right = nt >= 0 ? (sd.at(nt)[0] + sd.measure(nt, ev_name) + kPromptTapePad) : 0.0f;
  const int tape = direct_child(sd, name_grp, "Tape");
  if (tape < 0 || nt < 0) return;
  if (split_hud) {
    sc.hide(tape);
    return;
  }
  show_all(sc, tape);
  for (int c : sd.children_of(tape)) {
    const auto r = sd.rect(c);
    const float want = std::max(0.0f, name_right - r[0]);
    if (sd.object_name(c) != "Dirt_Tile") {
      sc.at(c).visible_width = want;
      continue;
    }
    const float orig = std::max(1.0f, r[2] - r[0]);
    if (want <= 1.0f)
      sc.hide(c);
    else if (want < orig) {
      sc.at(c).stretch_x = want / orig;
      sc.at(c).dx = 0.5f * (r[0] + name_right) - 0.5f * (r[0] + r[2]);
    }
  }
}

static void configure_prompt_cta(carview::SceneScreen& sc, const carview::SceneDraw& sd, int cta, int name_grp, int nt,
                                 const ShiftDrivingHudState& hud, bool split_hud, float name_dx, float name_right,
                                 float line_scale) {
  constexpr float kPromptCtaDx = 73.0f, kPromptCtaDy = 55.0f;
  constexpr float kPromptPillLead = 5.5f, kPromptPillTail = 36.0f;
  sc.show(cta, 1.0f);
  sc.hide(direct_child(sd, cta, "Locked"));
  const int def = direct_child(sd, cta, "Default");
  if (def < 0) return;
  show_all(sc, def);
  const std::string act =
      split_hud ? (hud.prompt_action[0] ? std::string(hud.prompt_action) : std::string("Enter Now"))
                : (hud.prompt_action[0] ? shift::core::upper_ascii(hud.prompt_action) : std::string("ENTER NOW"));
  const int ct = direct_child(sd, def, "Text");
  if (ct >= 0) {
    sc.text(ct, act);
    sc.at(ct).tint = carview::ui::rgba(238, 238, 238);
  }
  float cta_dx = kPromptCtaDx;
  if (split_hud && nt >= 0 && ct >= 0) {
    cta_dx = (sd.at(nt)[0] + name_dx + 29.0f) - sd.at(ct)[0];
  } else if (nt >= 0 && ct >= 0) {
    const float name_ax = sd.at(name_grp)[0];
    cta_dx = (name_ax + name_dx + (name_right - name_ax) * line_scale) - (sd.at(ct)[0] + kPromptPillTail) - 23.0f;
  }
  sc.at(cta).dx = cta_dx;
  sc.at(cta).dy = split_hud ? (kPromptCtaDy + 28.0f) : kPromptCtaDy;
  if (const int bar = direct_child(sd, def, "Bar"); bar >= 0 && ct >= 0) {
    if (split_hud) {
      sc.hide(bar);
    } else {
      const float left = sd.at(ct)[0] - sd.measure(ct, act) - kPromptPillLead;
      sc.at(bar).dx = left - sd.rect(bar)[0];
      sc.at(bar).visible_width = sd.at(ct)[0] + kPromptPillTail - left;
    }
  }
  const int ic = direct_child(sd, def, "Icon");
  sc.hide(direct_child(sd, ic, "Rectangle"));
  if (const int gl = find_child_path(sd, ic, "States/Icon"); gl >= 0) sc.at(gl).texture = "CONTROLLER/X_BUTTON";
}

namespace hud_retail_detail {

bool draw_activation_prompt(const RetailHudAssetHost& retail, carview::SceneScreen& sc, carview::ui::List& l,
                            const ShiftDrivingHudState& hud, float fw, float fh, float sc_val) {
  const carview::SceneDraw& sd = sc.scene();
  constexpr float kPromptLineScale = 1.00f;
  constexpr float kPromptIconDx = 4.35f, kPromptIconDy = 0.35f, kPromptIconScale = 1.15f;
  const bool split_hud = retail.has_split_gear_hud();
  const int prompt = sc.node("ActivationPrompt");
  const int all = direct_child(sd, prompt, "All");
  const int name_grp = direct_child(sd, all, "Event_Name");
  const int cta = direct_child(sd, all, "Call_to_Action");
  if (prompt < 0 || all < 0 || name_grp < 0 || cta < 0) return false;

  std::string raw_title = shift::core::upper_ascii(hud.prompt_title);
  std::string top_title;
  std::string ev_name = raw_title;
  if (const size_t sep = raw_title.find('|'); sep != std::string::npos) {
    top_title = raw_title.substr(0u, sep);
    ev_name = raw_title.substr(sep + 1u);
  }
  const int nt = direct_child(sd, name_grp, "Text");
  // Retail CSuperStackerCtrl centers [Icon + Event_Name + Tape] horizontally around x = 648.
  float name_dx = 0.0f;
  if (!split_hud && nt >= 0) {
    const float text_w = sd.measure(nt, ev_name);
    name_dx = 648.0f - sd.at(nt)[0] - 0.5f * (text_w - 34.0f);
  }
  const float name_dy = split_hud ? 48.0f : 1.75f;

  sc.bindings().fit_text = false;
  sc.bindings().opacity = 1.0f;
  sc.show(prompt, 1.0f);
  sc.show(all, 1.0f);
  if (const int title_grp = direct_child(sd, all, "Title"); title_grp >= 0) {
    if (!top_title.empty()) {
      sc.show(title_grp, 1.0f);
      sc.at(title_grp).dx = name_dx + (split_hud ? 2.0f : 0.0f);
      sc.at(title_grp).dy = name_dy - (split_hud ? 6.0f : 0.0f);
      if (const int tt = direct_child(sd, title_grp, "Text"); tt >= 0) {
        sc.show(tt, 1.0f);
        sc.text(tt, top_title);
        sc.at(tt).tint =
            (split_hud || ev_name == "HUB") ? carview::ui::rgba(246, 232, 64) : carview::ui::rgba(244, 246, 250);
      }
      if (const int ttape = direct_child(sd, title_grp, "Tape"); ttape >= 0) sc.hide(ttape);
    } else {
      sc.hide(title_grp);
    }
  }
  sc.show(name_grp, 1.0f);
  if (nt >= 0) {
    sc.show(nt, 1.0f);
    sc.text(nt, ev_name);
    sc.at(nt).tint = carview::ui::rgba(238, 238, 238);
    if (split_hud) sc.at(nt).stretch_x = 0.895f;
  }
  sc.at(name_grp).dx = name_dx;
  sc.at(name_grp).dy = name_dy;
  sc.at(name_grp).scale = kPromptLineScale;
  const int ig = direct_child(sd, name_grp, "Icon");
  std::array<float, 4> sheet_uv{};
  const bool replace_icon = retail.minimap_large_icon_sheet_uv(sheet_uv) || retail.minimap_icon_sheet_uv(sheet_uv);
  const PromptIconSpec icon_spec = select_prompt_icon(ev_name, !top_title.empty());
  if (ig >= 0) {
    if (replace_icon || split_hud) {
      sc.hide(ig);
    } else {
      show_all(sc, ig);
      sc.at(ig).dx = kPromptIconDx;
      sc.at(ig).dy = kPromptIconDy;
      sc.at(ig).scale = kPromptIconScale;
    }
  }
  float name_right = 0.0f;
  configure_prompt_tape(sc, sd, name_grp, nt, ev_name, split_hud, name_right);
  configure_prompt_cta(sc, sd, cta, name_grp, nt, hud, split_hud, name_dx, name_right, kPromptLineScale);
  const carview::SceneFrame frame = make_hud_frame(HudAnchor::kTop, fw, fh, sc_val);
  sc.draw(l, frame, prompt);
  if (split_hud && nt >= 0) {
    draw_split_prompt_icon_overlay(retail, l, sd, frame, nt, sheet_uv, replace_icon, ev_name, !top_title.empty(),
                                   name_dx, name_dy);
  } else if (replace_icon && nt >= 0) {
    draw_prompt_icon_overlay(l, sd, frame, nt, sheet_uv, icon_spec, name_dx, name_dy);
  }
  return true;
}

}  // namespace hud_retail_detail
}  // namespace shift::forzatech_render
