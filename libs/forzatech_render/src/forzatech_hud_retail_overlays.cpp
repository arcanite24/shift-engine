// Retail FH1 Anark UI4 (947_HUD) race blocks, skill chain, radio station, and notification overlays.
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

float left_at(const carview::SceneDraw& sd, int node, std::string_view t, float left) {
  if (node < 0) return 0.0f;
  const float w = sd.measure(node, t);
  const float x = sd.at(node)[0];
  switch (sd.style(node, {}, 0).align) {
    case carview::ui::Align::kCenter:
      return left + 0.5f * w - x;
    case carview::ui::Align::kRight:
      return left + w - x;
    default:
      return left - x;
  }
}

std::string format_clock_mmss(double sec) {
  const long long ms = std::llround(std::max(0.0, sec) * 1000.0);
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%02lld:%02lld.%03lld", ms / 60000, (ms / 1000) % 60, ms % 1000);
  return buf;
}

void bind_standings_rows(carview::SceneScreen& sc, const carview::SceneDraw& sd, const ShiftDrivingHudState& hud) {
  const int bars = find_child(sd, sc.node("PositionIndicators"), "LeaderboardBars");
  if (bars < 0 || !hud.leaderboard || hud.leaderboard_count == 0u) return;
  const auto slots = sd.children_of(bars);
  const size_t n = std::min<size_t>(hud.leaderboard_count, 32u);
  size_t me = 0;
  for (size_t i = 0; i < n; ++i) {
    if (hud.leaderboard[i].is_player != 0u) me = i;
  }
  std::vector<size_t> pick;
  if (n <= 4 || me < 3) {
    for (size_t i = 0; i < std::min<size_t>(n, 4); ++i) pick.push_back(i);
  } else {
    const size_t last = std::min(n - 1, me + 1);
    pick = {0, last - 2, last - 1, last};
  }
  float left = kStandingsRight;
  for (size_t k = 0; k < pick.size() && k < slots.size(); ++k) {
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
    if (k >= pick.size()) {
      sc.hide(slots[k]);
      continue;
    }
    const auto& row = hud.leaderboard[pick[k]];
    const int bar = find_child_path(sd, slots[k], "HUDPositionBar/Bar");
    sc.show(slots[k], 1.0f);
    sc.text(find_child(sd, bar, "TEXT_GAMERTAG"), row.name);
    sc.text(find_child(sd, bar, "TEXT_POSITION"), std::to_string(std::max(1, int(row.place))));
    for (int icon : sd.children_of(find_child(sd, bar, "icon"))) sc.hide(icon);
    if (const int tape = find_child_path(sd, bar, "Bar/Bar"); tape >= 0) {
      sc.at(tape).dx = left - sd.rect(tape)[0];
      sc.at(tape).visible_width = kStandingsRight - left;
      if (row.is_player != 0u) {
        sc.at(tape).tint = kPlayerRow;
        sc.at(tape).alpha = 1.0f;
      }
    }
    sc.hide(find_child(sd, slots[k], "HUDPositionTime"));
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
  const int bar = find_child(sd, parent, "Bar");
  if (txt >= 0) {
    sc.show(txt, 1.0f);
    sc.text(txt, std::string(text));
  }
  if (txt >= 0 && bar >= 0) {
    const float tw = sd.measure(txt, text);
    const auto bounds = sd.rect(bar);
    sc.show(bar, 1.0f);
    auto& ov = sc.at(bar);
    ov.dx = sd.at(txt)[0] - tw - 18.0f - bounds[0];
    ov.visible_width = std::clamp(tw + 32.0f, 80.0f, std::max(80.0f, bounds[2] - bounds[0]));
    ov.tint = tint;
  }
}

void bind_radio_logo(carview::SceneScreen& sc, int logos, int off_node, uint8_t station_id, bool is_off) {
  const auto& sd = sc.scene();
  const char* want_stem = (station_id == 0u) ? "rs_bassarena" : (station_id == 1u ? "rs_pulse" : "rs_2eleven");
  int match = -1;
  for (int child : sd.children_of(logos)) {
    sc.hide(child);
    if (child == off_node || is_off || match >= 0) continue;
    std::vector<int> stack{child};
    for (size_t i = 0; i < stack.size(); ++i) {
      const int n = stack[i];
      const std::string tk = shift::core::lower_ascii(sd.texture_key_of(n));
      if (!tk.empty() && tk.find(want_stem) != std::string::npos) {
        match = n;
        break;
      }
      for (int c : sd.children_of(n)) stack.push_back(c);
    }
  }
  for (int n = match; n >= 0 && n != logos; n = sd.scene()->nodes[size_t(n)].parent) {
    sc.show(n, 1.0f);
  }
}

void draw_race_timers(carview::SceneScreen& sc, const carview::SceneDraw& sd, carview::ui::List& l,
                      const ShiftDrivingHudState& hud, const carview::SceneFrame& tl) {
  const int lines = find_child_path(sd, sc.node("HUDTimes"), "HUDTimes");
  if (lines < 0) return;
  struct Row {
    const char* title;
    std::string val;
  };
  std::vector<Row> rows;
  rows.push_back({"RACE", format_clock_mmss(hud.race_time_s)});
  if (hud.circuit) {
    rows.push_back({"LAP", format_clock_mmss(hud.current_lap_s)});
    if (hud.last_lap_s > 0.0) rows.push_back({"LAST", format_clock_mmss(hud.last_lap_s)});
    if (hud.best_lap_s > 0.0) rows.push_back({"BEST", format_clock_mmss(hud.best_lap_s)});
  }
  for (int i = 0; i < 5; ++i) {
    const std::string n = std::to_string(i + 1);
    const int line = find_child(sd, lines, "LINE" + n);
    if (line < 0) continue;
    if (i >= int(rows.size())) {
      sc.hide(line);
      continue;
    }
    sc.show(line, 1.0f);
    const int title = find_child(sd, line, "TEXT_TITLE_" + n);
    const int vg = find_child(sd, line, "value");
    const int val = find_child(sd, vg, "TEXT_VALUE_" + n);
    sc.show(title, 1.0f);
    sc.show(vg, 1.0f);
    sc.show(val, 1.0f);
    sc.text(title, rows[size_t(i)].title);
    sc.text(val, rows[size_t(i)].val);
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
  carview::SceneScreen sc(kHudScene);
  if (!sc.ok()) return false;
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
  carview::SceneScreen sc(kHudScene);
  if (!sc.ok()) return;
  const carview::SceneDraw& sd = sc.scene();
  const int root = sc.node("DrivingSkill");
  if (root < 0) return;
  sc.bindings().fit_text = false;
  sc.show(root, 1.0f);
  const int sg = find_child_path(sd, root, "CompleteComponent/ScoreGroup/anim_helper");
  if (sg >= 0) {
    show_all(sc, sg, 1.0f);
    sc.hide(find_child_path(sd, sg, "Total/Flash"));
    sc.hide(find_child_path(sd, sg, "Multiplier/Flash"));
    const int tot = find_child_path(sd, sg, "Total/anim_helper/TEXT_TOTAL");
    const int mult_h = find_child_path(sd, sg, "Multiplier/anim_helper");
    const int xn = find_child(sd, mult_h, "TEXT_X");
    const int mn = find_child_path(sd, mult_h, "anim_helper/TEXT_MULTIPLIER");
    char mb[16];
    std::snprintf(mb, sizeof(mb), "%.1f", std::max(1.0f, hud.skill_mult));
    sc.text(tot, std::to_string(hud.skill_points));
    if (tot >= 0) sc.at(tot).tint = kSkillYellow;
    sc.text(xn, "X");
    sc.text(mn, mb);
  }
  const int sk1 = find_child_path(sd, root, "CompleteComponent/SkillGroup/Skill1/anim_helper/Skill");
  if (sk1 >= 0 && hud.skill_label[0] != '\0') {
    show_all(sc, sk1, 1.0f);
    sc.hide(find_child(sd, sk1, "Background"));
    sc.hide(find_child(sd, sk1, "Smudge_Tape"));
    sc.hide(find_child(sd, sk1, "ComboIcon"));
    sc.text(find_child(sd, sk1, "TEXT_POP_SKILLNAME"), hud.skill_label);
    const int sv = find_child(sd, sk1, "SkillValue");
    if (sv >= 0) {
      sc.text(sv, hud.skill_label_2[0] ? std::string(hud.skill_label_2) : std::string{});
      sc.at(sv).tint = kSkillYellow;
    }
  }
  sc.draw(l, make_hud_frame(HudAnchor::kTop, fw, fh, sc_val), root);
}

void RetailHudAssetHost::draw_radio_station(carview::ui::List& l, const ShiftDrivingHudState& hud, float fw, float fh,
                                            float sc_val) const {
  const float alpha = (hud.radio_popup_alpha > 0.005f) ? std::clamp(hud.radio_popup_alpha, 0.0f, 1.0f)
                                                       : (hud.radio_popup_visible ? 1.0f : 0.0f);
  if (!ready_ || alpha <= 0.005f) return;
  carview::SceneScreen sc(kHudScene);
  if (!sc.ok()) return;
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
  bind_radio_pill(sc, find_child(sd, content, "Track"), is_off ? std::string_view{} : std::string_view(hud.radio_track),
                  carview::ui4::kPillGrey);
  bind_radio_pill(sc, find_child(sd, content, "Artist"),
                  is_off ? std::string_view{} : std::string_view(hud.radio_artist), kPlayerRow);
  sc.draw(l, make_hud_frame(HudAnchor::kBottomRight, fw, fh, sc_val), root);
}

void RetailHudAssetHost::draw_notifications_and_prompts(carview::ui::List& l, const ShiftDrivingHudState& hud, float fw,
                                                        float fh, float sc_val) const {
  if (!ready_) return;
  const bool has_sponsor = hud.sponsor_active != 0u && hud.sponsor_name[0] != '\0';
  const bool has_prompt = hud.prompt_title[0] != '\0';
  if (!has_sponsor && !has_prompt) return;
  carview::SceneScreen sc(kHudScene);
  if (!sc.ok()) return;
  const carview::SceneDraw& sd = sc.scene();
  const int root = sc.node("CombinedNotification");
  const int dt = find_child_path(sd, root, "State/DoubleTape");
  if (root < 0 || dt < 0) return;
  sc.bindings().fit_text = false;
  sc.bindings().opacity = 1.0f;
  sc.show(root, 1.0f);
  sc.show(dt, 1.0f);
  sc.hide(find_child(sd, dt, "RankIcon"));
  sc.hide(find_child(sd, dt, "Credits"));
  sc.hide(find_child(sd, dt, "TEXT3"));
  if (has_prompt) {
    sc.text(find_child(sd, dt, "TEXT2"), hud.prompt_title);
    sc.text(find_child(sd, dt, "TEXT1"), hud.prompt_action);
  } else {
    char prog[64];
    std::snprintf(prog, sizeof(prog), "%d / %d  %s", hud.sponsor_progress, hud.sponsor_target, hud.sponsor_desc);
    sc.text(find_child(sd, dt, "TEXT2"), hud.sponsor_name);
    sc.text(find_child(sd, dt, "TEXT1"), prog);
  }
  sc.draw(l, make_hud_frame(has_prompt ? HudAnchor::kTop : HudAnchor::kBottom, fw, fh, sc_val), root);
}

}  // namespace shift::forzatech_render
