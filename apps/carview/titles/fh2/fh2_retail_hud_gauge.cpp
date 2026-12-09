#include "titles/fh2/fh2_retail_ui_internal.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "game_hud.h"
#include "hud_scene.h"
#include "scene_screen.h"
#include "scene_timeline.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "traffic/roads.h"
#include "ui4_chrome.h"

namespace carview {
using shift::core::iends_with_ascii;
using shift::core::lower_ascii;
using namespace fh2ui;
namespace fh2ui {
// --- 947_HUD GAUGE_ANALOG (FH2 Anthem) ------------------------------------

constexpr float kFh2DialZero = 2.20f;
constexpr float kFh2BandInner = 73.6f;
constexpr float kFh2BandOuter = 86.4f;
constexpr int kFh2BandSteps = 8;
constexpr uint32_t kFh2Orange = ui::rgba(255, 138, 0, 255);
constexpr uint32_t kFh2RedZone = ui::rgba(235, 83, 37, 255);
constexpr uint32_t kFh2LeadingZero = ui::rgba(215, 215, 220, 82);
constexpr uint32_t kFh2White = ui::rgba(255, 255, 255, 255);

DialScale fh2_dial_scale(double redline_rpm) {
  const double clamped = std::clamp(redline_rpm, 1000.0, 20000.0);
  // Cars with redline up to ~9,250 RPM (e.g. R8 V10 at 8,700-9,000 RPM) use a 0..10 scale.
  const int top = (clamped <= 9250.0) ? std::min(10, int(std::ceil(clamped / 1000.0 - 1e-6)) + 1)
                                      : (int(std::floor(clamped / 1000.0 + 1e-6)) + 2);
  if (top <= 10) return {top, 1, top};
  const int even = ((top + 1) / 2) * 2;
  return {even, 2, even};
}

float fh2_dial_angle(double v_krpm, const DialScale& ds) {
  const double t = std::clamp(v_krpm / double(ds.top), 0.0, 1.0);
  return kFh2DialZero - 2.0f * kFh2DialZero * float(t);
}

void fh2_place_slots(SceneScreen& sc, int group, const std::vector<float>& angles) {
  const SceneDraw& sd = sc.scene();
  const std::vector<int> slots = sd.children_of(group);
  for (size_t i = 0; i < slots.size(); ++i) {
    const int rot = child(sd, slots[i], "rotation");
    if (i >= angles.size() || rot < 0) {
      sc.hide(slots[i]);
      continue;
    }
    sc.at(rot).turn = angles[i] - sd.angle(rot);
  }
}

void bind_fh2_gauge_assists_and_gear(SceneScreen& sc, const SceneDraw& sd, int gauge, const Fh2RetailHudInput& in) {
  const int gear = child(sd, gauge, "TEXT_GEAR_ANALOG");
  sc.hide(gear);
  const int clamped_gear = std::clamp(in.gear, -1, 8);
  const std::string gear_str = (clamped_gear < 0) ? "R" : (clamped_gear == 0) ? "N" : std::to_string(clamped_gear);
  const std::string gear_tex = "HUD/DIALS/HUD_DIAL_DIGITAL_GEAR_" + gear_str;
  bool bound_gear_sprite = false;
  std::function<void(int)> bind_gear_sprites = [&](int n) {
    const std::string tk = lower_ascii(sd.texture_key_of(n));
    if (tk.find("hud_dial_digital_gear_") != std::string::npos) {
      if (!bound_gear_sprite) {
        sc.show(n, 1.0f);
        sc.at(n).texture = gear_tex;
        bound_gear_sprite = true;
      } else {
        sc.hide(n);
      }
    }
    for (int c : sd.children_of(n)) bind_gear_sprites(c);
  };
  bind_gear_sprites(gauge);
  if (!bound_gear_sprite && gear >= 0) {
    sc.show(gear, 1.0f);
    sc.text(gear, gear_str);
    sc.at(gear).tint = kFh2White;
  }

  const int assists = child(sd, gauge, "ASSIST_ICONS");
  auto bind_assist = [&](std::string_view name, std::string_view off_name, bool enabled, bool active) {
    const int a = child(sd, assists, name);
    if (a < 0) return;
    if (!enabled) {
      sc.hide(a);
      return;
    }
    sc.show(a, 1.0f);
    const int off_n = child(sd, a, off_name);
    const int on_n = child(sd, a, "Rectangle_ON");
    if (active) {
      sc.hide(off_n);
      sc.hide(child(sd, a, "Rectangle_OFF"));
      if (on_n >= 0) sc.show(on_n, 1.0f);
    } else {
      sc.hide(on_n);
      sc.show((off_n >= 0) ? off_n : child(sd, a, "Rectangle_OFF"), 0.85f);
    }
    if (const int glow = child(sd, a, "Glow"); glow >= 0) {
      if (active)
        sc.show(glow, 0.85f);
      else
        sc.hide(glow);
    }
  };
  bind_assist("HUD_ABS", "ABSOff", in.abs_enabled, in.abs_active);
  bind_assist("HUD_TCS", "TCS_OFF", in.tcs_enabled, in.tcs_active);
  bind_assist("HUD_STM", "Rectangle_OFF", in.stm_enabled, in.stm_active);
  sc.hide(child(sd, assists, "HUD_SHIFT_LIGHT"));
  sc.hide(child(sd, gauge, "FUEL_ANALOG"));
}

bool draw_fh2_gauge_analog(ui::List& l, const Fh2RetailHudInput& in, const SceneFrame& f) {
  SceneScreen sc(kHudScene);
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const int gauge = sc.node("GAUGE_ANALOG");
  const int rpm_root = child(sd, gauge, "RPM_ANALOG");
  const int elements = child(sd, rpm_root, "Elements");
  if (gauge < 0 || elements < 0) return false;

  const DialScale ds = fh2_dial_scale(in.redline_rpm);
  const int marks = ds.top / ds.step;
  const int numerals = ds.last / ds.step;

  std::vector<float> large, mid, small;
  for (int i = 0; i <= marks; ++i) large.push_back(fh2_dial_angle(i * ds.step, ds));
  for (int i = 0; i < marks; ++i) {
    mid.push_back(fh2_dial_angle((i + 0.5) * ds.step, ds));
    small.push_back(fh2_dial_angle((i + 0.25) * ds.step, ds));
    small.push_back(fh2_dial_angle((i + 0.75) * ds.step, ds));
  }
  fh2_place_slots(sc, child(sd, elements, "Large_Hatches"), large);
  sc.hide(child(sd, elements, "Mid_Hatches"));
  sc.hide(child(sd, elements, "Small_Hatches"));

  const int numbers = child(sd, elements, "Numbers");
  const std::vector<int> num_slots = sd.children_of(numbers);
  for (size_t i = 0; i < num_slots.size(); ++i) {
    const int rot = child(sd, num_slots[i], "rotation");
    const int txt = child(sd, rot, "Text");
    if (int(i) > numerals || rot < 0 || txt < 0) {
      sc.hide(num_slots[i]);
      continue;
    }
    const float turn = large[i] - sd.angle(rot);
    sc.at(rot).turn = turn;
    sc.text(txt, std::to_string(int(i) * ds.step));
    sc.at(txt).extra_angle = -(sd.angle(txt) + turn);
  }

  // Hide unclipped half-ring sprites under _P_Tach_Needle so exact clipped arcs render below.
  const int needle = child(sd, elements, "_P_Tach_Needle");
  if (needle >= 0) {
    sc.hide(child(sd, needle, "rotation"));
    sc.hide(child(sd, needle, "rotation2"));
    sc.hide(child(sd, needle, "Redline"));
    sc.at(needle).turn = (fh2_dial_angle(in.rpm / 1000.0, ds) - 1.82f) - sd.angle(needle);
    if (const int bar = child_path(sd, needle, "Group/Rectangle"); bar >= 0) {
      sc.at(bar).dy = -14.0f;
    }
  }
  clean_fh2_gauge_redline_nodes(sc, gauge, needle, in.rpm, in.redline_rpm, in.rpm_rate);

  // Speed: 3 digits, dimmed leading zeros.
  const double shown = in.metric_units ? std::fabs(in.speed_kmh) : std::fabs(in.speed_kmh) * 0.62137119;
  const int v = std::min(999, int(std::lround(shown)));
  char digits[8];
  std::snprintf(digits, sizeof(digits), "%03d", v);
  const int lead = (v >= 100) ? 0 : (v >= 10) ? 1 : 2;
  const int speedo = child_path(sd, child(sd, gauge, "Speedo"), "Group");
  for (int i = 0; i < 3; ++i) {
    const int d = child(sd, speedo, "digit" + std::to_string(i));
    sc.text(d, std::string(1, digits[i]));
    if (d >= 0 && i < lead) sc.at(d).tint = kFh2LeadingZero;
  }
  const std::string unit_lbl = in.metric_units ? loc_upper(in.loc, "Activities", "IDS_KmPerHour", "KM/H")
                                               : loc_upper(in.loc, "Activities", "IDS_Mph", "MPH");
  sc.text(child(sd, gauge, "TEXT_SPEED_UNIT_ANALOG"), unit_lbl);

  bind_fh2_gauge_assists_and_gear(sc, sd, gauge, in);

  const std::vector<int> over = {child(sd, elements, "Large_Hatches"), child(sd, elements, "Mid_Hatches"),
                                 child(sd, elements, "Small_Hatches"), numbers, needle};
  for (int n : over) {
    if (n >= 0) sc.at(n).visible = false;
  }
  const int drawn = sc.draw(l, f, gauge);

  // Clipped RPM sweep and redline arcs inside MainBackRing's radius [59..84 px].
  const auto hub = sd.at(rpm_root);
  const float hx = f.x(hub[0]);
  const float hy = f.y(hub[1]);
  const float a_start = -kFh2DialZero;
  const float a_rpm = -fh2_dial_angle(in.rpm / 1000.0, ds);
  const float a_red0 = -fh2_dial_angle(in.redline_rpm / 1000.0, ds);
  const float a_end = kFh2DialZero;

  const float fill_end = std::clamp(a_rpm, a_start, a_end);
  if (fill_end > a_start + 0.02f) {
    for (int i = 0; i < kFh2BandSteps; ++i) {
      const float k = float(i) / float(kFh2BandSteps - 1);
      const float r = kFh2BandInner + (kFh2BandOuter - kFh2BandInner) * (float(i) + 0.5f) / float(kFh2BandSteps);
      l.arc(hx, hy, r * f.s, ((kFh2BandOuter - kFh2BandInner) / float(kFh2BandSteps)) * f.s + 0.5f, a_start, fill_end,
            ui::fade(kFh2White, 0.55f + 0.42f * k), true);
    }
    l.arc(hx, hy, (kFh2BandOuter + 1.25f) * f.s, 2.5f * f.s, a_start, fill_end, ui::fade(kFh2White, 0.96f), true);
  }
  if (a_end > a_red0 + 0.02f) {
    l.arc(hx, hy, 80.0f * f.s, 12.8f * f.s, a_red0, a_end, ui::fade(kFh2RedZone, 0.96f), true);
  }

  for (int n : over) {
    if (n < 0) continue;
    sc.at(n).visible.reset();
    sc.draw(l, f, n);
  }
  return drawn > 0;
}

// --- 947_HUD Race Blocks (EndConditionBlock, PlaceBlock, HUDTimes, PositionIndicators) ---

void draw_fh2_position_indicators(SceneScreen& sc, const SceneDraw& sd, ui::List& l, const Fh2RetailHudInput& in,
                                  const SceneFrame& tr) {
  if (in.standings.empty()) return;
  const int pi_root = sc.node("PositionIndicators");
  const int bars = child(sd, pi_root, "LeaderboardBars");
  if (pi_root < 0 || bars < 0) return;
  sc.show(pi_root, 1.0f);
  sc.at(pi_root).dy = 22.0f;
  const std::vector<int> slots = sd.children_of(bars);
  std::vector<size_t> pick;
  const size_t n = in.standings.size();
  size_t me = 0;
  for (size_t i = 0; i < n; ++i) {
    if (in.standings[i].player) me = i;
  }
  if (n <= 4 || me < 3) {
    for (size_t i = 0; i < std::min<size_t>(n, 4); ++i) pick.push_back(i);
  } else {
    const size_t last = std::min(n - 1, me + 1);
    pick = {0, last - 2, last - 1, last};
  }
  for (size_t k = 0; k < slots.size(); ++k) {
    if (k >= pick.size()) {
      sc.hide(slots[k]);
      continue;
    }
    sc.show(slots[k], 1.0f);
    sc.hide(child(sd, slots[k], "M_LOB_Mic"));
    sc.hide(child(sd, slots[k], "HUDPositionTime"));
    const RaceHudRow& row = in.standings[pick[k]];
    const int bar_grp = child_path(sd, slots[k], "HUDPositionBar/Bar");
    sc.show(bar_grp, 1.0f);
    sc.hide(child(sd, bar_grp, "icon"));
    std::string gname = row.name;
    if (gname.size() > 16) gname = gname.substr(0, 15) + ".";
    sc.text(child(sd, bar_grp, "TEXT_GAMERTAG"), gname);
    sc.text(child(sd, bar_grp, "TEXT_POSITION"), std::to_string(row.place));
    if (const int bg1 = child_path(sd, bar_grp, "Bar/Bar"); bg1 >= 0) {
      sc.show(bg1, row.player ? 0.90f : 0.62f);
      sc.at(bg1).tint = row.player ? ui::rgba(244, 132, 16, 255) : ui::rgba(14, 18, 26, 255);
      sc.at(bg1).visible_width = 216.0f;
      sc.at(bg1).dx = (1204.0f - 216.0f) - sd.rect(bg1)[0];
    }
    if (const int bg2 = child_path(sd, bar_grp, "Bar/Bar2"); bg2 >= 0) {
      sc.show(bg2, row.player ? 0.95f : 0.45f);
      sc.at(bg2).tint = row.player ? ui::rgba(255, 164, 32, 255) : ui::rgba(255, 255, 255, 255);
    }
  }
  sc.draw(l, tr, pi_root);
}

void draw_fh2_hud_times_block(SceneScreen& sc, const SceneDraw& sd, ui::List& l, const Fh2RetailHudInput& in,
                              const SceneFrame& tl) {
  const int lines = child_path(sd, sc.node("HUDTimes"), "HUDTimes");
  if (lines < 0) return;
  struct Row {
    std::string title, value;
  };
  std::vector<Row> rows;
  rows.push_back({loc_upper(in.loc, "InGame", "IDS_Race", "RACE"), hud_clock(in.race_clock_s)});
  if (in.circuit) {
    rows.push_back({loc_upper(in.loc, "InGame", "IDS_CurrentLapTimeLabel", "LAP"), hud_clock(in.current_lap_s)});
    if (in.last_lap_s > 0.01)
      rows.push_back({loc_upper(in.loc, "InGame", "IDS_Last", "LAST"), hud_clock(in.last_lap_s)});
    if (in.best_lap_s > 0.01)
      rows.push_back({loc_upper(in.loc, "InGame", "IDS_Best", "BEST"), hud_clock(in.best_lap_s)});
  }
  for (int i = 0; i < 5; ++i) {
    const std::string n = std::to_string(i + 1);
    const int line = child(sd, lines, "LINE" + n);
    if (line < 0) continue;
    if (i >= int(rows.size())) {
      sc.hide(line);
      continue;
    }
    sc.show(line, 1.0f);
    const int title = child(sd, line, "TEXT_TITLE_" + n);
    const int vg = child(sd, line, "value");
    const int val = child(sd, vg, "TEXT_VALUE_" + n);
    sc.show(title, 1.0f);
    sc.show(vg, 1.0f);
    sc.show(val, 1.0f);
    sc.text(title, rows[size_t(i)].title);
    sc.text(val, rows[size_t(i)].value);
    for (int c : sd.children_of(vg)) {
      if (c != val) sc.hide(c);
    }
    if (const int bar = child(sd, line, "Bar"); bar >= 0) {
      sc.show(bar, 0.55f);
      sc.at(bar).tint = ui::rgba(14, 18, 26, 255);
      sc.at(bar).visible_width = 172.0f;
    }
  }
  sc.draw(l, tl, lines);
}

bool draw_fh2_race_blocks(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val) {
  SceneScreen sc(kHudScene);
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  sc.bindings().fit_text = false;

  const SceneFrame tl = hud_frame(HudAnchor::kTopLeft, fw, fh, sc_val);
  const SceneFrame tr = hud_frame(HudAnchor::kTopRight, fw, fh, sc_val);

  // 1. EndConditionBlock (top-left)
  if (const int ec = sc.node("EndConditionBlock"); ec >= 0) {
    sc.show(ec, 1.0f);
    const int units = child(sd, ec, "TEXT_ENDCON_UNITS");
    const int cur = child(sd, ec, "TEXT_ENDCON_CURRENT");
    const int slash = child(sd, ec, "TEXT_ENDCON_SLASH");
    const int fin = child(sd, ec, "TEXT_ENDCON_FINAL");
    if (in.circuit) {
      const std::string u_str = loc_upper(in.loc, "InGame", "IDS_Laps", "LAPS");
      const std::string c_str = std::to_string(std::clamp(in.lap, 1, std::max(1, in.total_laps)));
      const std::string s_str = "/";
      const std::string f_str = std::to_string(std::max(1, in.total_laps));
      sc.text(units, u_str);
      sc.text(cur, c_str);
      sc.text(slash, s_str);
      sc.text(fin, f_str);
      if (units >= 0 && cur >= 0 && slash >= 0 && fin >= 0) {
        const float ux = sd.at(units)[0];
        const float uw = sd.measure(units, u_str);
        const float cw = sd.measure(cur, c_str);
        const float sw = sd.measure(slash, s_str);
        const float fw_txt = sd.measure(fin, f_str);
        const float cur_right = ux + uw + 14.0f + cw;
        const float slash_right = cur_right + 4.0f + sw;
        const float fin_right = slash_right + 4.0f + fw_txt;
        sc.at(cur).dx = cur_right - sd.at(cur)[0];
        sc.at(slash).dx = slash_right - sd.at(slash)[0];
        sc.at(fin).dx = fin_right - sd.at(fin)[0];
      }
    } else {
      const std::string pct = std::to_string(int(std::lround(std::clamp(in.progress_01, 0.0, 1.0) * 100.0))) + "%";
      const std::string lbl = loc_upper(in.loc, "InGame", "IDS_Progress", "PROGRESS");
      sc.text(units, pct);
      sc.text(cur, lbl);
      sc.hide(slash);
      sc.hide(fin);
      if (units >= 0 && cur >= 0) {
        const float ux = sd.at(units)[0];
        const float uw = sd.measure(units, pct);
        const float lw = sd.measure(cur, lbl);
        sc.at(cur).dx = (ux + uw + 14.0f + lw) - sd.at(cur)[0];
      }
    }
    sc.draw(l, tl, ec);
  }

  draw_fh2_hud_times_block(sc, sd, l, in, tl);

  // 3. PlaceBlock (top-right)
  if (const int pb = sc.node("PlaceBlock"); pb >= 0) {
    sc.show(pb, 1.0f);
    const int lbl = child(sd, pb, "TEXT_PLACE_LABEL");
    const int pos = child(sd, pb, "TEXT_PLACE");
    const int slash = child(sd, pb, "TEXT_PLACE_SLASH");
    const int maxn = child(sd, pb, "TEXT_PLACE_MAX");
    const std::string p_str = std::to_string(std::max(1, in.place));
    const std::string m_str = std::to_string(std::max(1, in.total_cars));
    sc.show(lbl, 1.0f);
    sc.show(pos, 1.0f);
    sc.show(slash, 1.0f);
    sc.show(maxn, 1.0f);
    sc.text(lbl, loc_upper(in.loc, "InGame", "IDS_Place", "POS"));
    sc.text(pos, p_str);
    sc.text(slash, "/");
    sc.text(maxn, m_str);
    if (lbl >= 0 && pos >= 0) {
      const float pw = sd.measure(pos, p_str);
      const float target_lbl_right = sd.at(pos)[0] - pw - 10.0f;
      sc.at(lbl).dx = target_lbl_right - sd.at(lbl)[0];
    }
    sc.draw(l, tr, pb);
  }

  draw_fh2_position_indicators(sc, sd, l, in, tr);
  return true;
}

// --- 947_HUD DrivingSkill (Skill Chain + Timer Bar + 2X Skill Song Gold State) ---

void draw_fh2_skill_chain(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val) {
  if (!in.show_skill_chain || in.skill_points <= 0) return;
  SceneScreen sc(kHudScene);
  if (!sc.ok()) return;
  const SceneDraw& sd = sc.scene();
  const int root = sc.node("DrivingSkill");
  if (root < 0) return;
  const SceneFrame top = hud_frame(HudAnchor::kTop, fw, fh, sc_val);
  sc.bindings().fit_text = false;
  sc.show(root, 1.0f);

  const uint32_t score_col = in.skill_song_active ? ui::rgba(255, 224, 68, 255) : ui::rgba(255, 212, 36, 255);
  const int comp = child(sd, root, "CompleteComponent");
  const int sg = child(sd, comp, "ScoreGroup");
  const int sg_anim = child(sd, sg, "anim_helper");
  if (sg_anim >= 0) {
    sc.show(sg_anim, 1.0f);
    const int tot = child_path(sd, sg_anim, "Total/anim_helper");
    sc.show(tot, 1.0f);
    const int t_tot = child(sd, tot, "TEXT_TOTAL");
    const std::string pts_str = format_credits(in.skill_points);
    sc.show(t_tot, 1.0f);
    sc.text(t_tot, pts_str);
    sc.at(t_tot).tint = score_col;

    const int mult = child_path(sd, sg_anim, "Multiplier/anim_helper");
    sc.show(mult, 1.0f);
    sc.hide(child_path(sd, sg_anim, "Multiplier/Flash"));
    sc.hide(child_path(sd, sg_anim, "Total/Flash"));
    const int tx = child(sd, mult, "TEXT_X");
    const int tm = child_path(sd, mult, "anim_helper/TEXT_MULTIPLIER");
    char mbuf[16];
    std::snprintf(mbuf, sizeof(mbuf), "%.1f", std::max(1.0f, in.skill_mult));
    sc.show(tx, 1.0f);
    sc.text(tx, "x");
    sc.show(tm, 1.0f);
    sc.text(tm, mbuf);
    if (in.skill_song_active) {
      if (tx >= 0) sc.at(tx).tint = ui::rgba(255, 232, 92, 255);
      if (tm >= 0) sc.at(tm).tint = ui::rgba(255, 232, 92, 255);
    }
    if (const int bg = child(sd, mult, "Skill_Mutliply_BG"); bg >= 0) {
      sc.show(bg, in.skill_song_active ? 0.92f : 0.72f);
      if (in.skill_song_active) sc.at(bg).tint = ui::rgba(212, 146, 16, 255);
    }
    if (t_tot >= 0 && tx >= 0) {
      const float pw = sd.measure(t_tot, pts_str);
      sc.at(t_tot).dx = (sd.at(tx)[0] - 18.0f - pw) - sd.at(t_tot)[0];
    }
  }

  const int sk1 = child_path(sd, comp, "SkillGroup/Skill1");
  const int sk2 = child_path(sd, comp, "SkillGroup/Skill2");
  sc.hide(sk2);
  if (sk1 >= 0) {
    sc.hide(child(sd, sk1, "Flash"));
    const int a1 = child(sd, sk1, "anim_helper");
    sc.show(a1, 1.0f);
    const int sk = child(sd, a1, "Skill");
    sc.show(sk, 1.0f);
    sc.hide(child(sd, sk, "ComboIcon"));
    const std::string lbl =
        in.skill_label.empty() ? loc_upper(in.loc, "Skills", "IDS_Skill_Drift", "DRIFT") : upper_utf8(in.skill_label);
    sc.text(child(sd, sk, "TEXT_POP_SKILLNAME"), lbl);
    sc.text(child(sd, sk, "SkillValue"), "");
    if (const int bg = child(sd, sk, "Skill_Combo_BG"); bg >= 0) {
      sc.show(bg, 0.68f);
      if (in.skill_song_active) sc.at(bg).tint = ui::rgba(48, 34, 8, 255);
      sc.at(bg).visible_width = 216.0f;
      sc.at(bg).dx = (640.0f - 108.0f) - sd.rect(bg)[0];
    }
  }
  sc.draw(l, top, root);

  // Skill chain bank timer progress bar + optional 2X SKILL SONG gold pill cleanly beneath DrivingSkill.
  const float bar_w = 210.0f * sc_val;
  const float bar_h = 4.5f * sc_val;
  const float bar_x0 = top.x(640.0f) - 0.5f * bar_w;
  const float bar_y0 = top.y(200.0f);
  const float t01 = std::clamp(in.skill_timer_01, 0.0f, 1.0f);
  if (t01 > 0.005f) {
    l.rect(bar_x0 - 1.0f * sc_val, bar_y0 - 1.0f * sc_val, bar_x0 + bar_w + 1.0f * sc_val,
           bar_y0 + bar_h + 1.0f * sc_val, ui::rgba(10, 14, 20, 185), 2.5f * sc_val);
    const uint32_t fill_col = in.skill_song_active
                                  ? ui::rgba(255, 214, 48, 252)
                                  : (t01 < 0.28f ? ui::rgba(255, 86, 48, 250) : ui::rgba(255, 168, 24, 248));
    l.rect(bar_x0, bar_y0, bar_x0 + bar_w * t01, bar_y0 + bar_h, fill_col, 2.0f * sc_val);
  }
  if (in.skill_song_active) {
    const std::string song_lbl = loc_upper(in.loc, "Skills", "IDS_SkillSong", "2X SKILL SONG");
    ui::TextStyle sst{};
    sst.font = ui::Font::kE;
    sst.size = 11.0f * sc_val;
    sst.align = ui::Align::kCenter;
    sst.color = ui::rgba(20, 14, 4, 255);
    const float pw = std::max(122.0f * sc_val, ui::List::measure(song_lbl, sst) + 22.0f * sc_val);
    const float ph = 18.0f * sc_val;
    const float px0 = top.x(640.0f) - 0.5f * pw;
    const float py0 = bar_y0 + bar_h + 5.0f * sc_val;
    l.rect(px0, py0, px0 + pw, py0 + ph, ui::rgba(255, 208, 42, 248), 3.0f * sc_val, ui::rgba(232, 148, 16, 248));
    l.frame(px0, py0, px0 + pw, py0 + ph, ui::rgba(255, 246, 186, 245), 1.0f * sc_val, 3.0f * sc_val);
    l.text(top.x(640.0f), py0 + 3.5f * sc_val, song_lbl, sst);
  }
}

}  // namespace fh2ui
}  // namespace carview
