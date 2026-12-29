// Dedicated FM4 Stage 4 driving HUD renderer driven by retail Media/UI.zip 947_HUD assets.
#include "forzatech_hud_fm4.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "forzatech_hud_backend.h"
#include "forzatech_hud_retail_internal.h"

namespace shift::forzatech_render {
namespace {

using namespace hud_retail_detail;

void format_fm4_clock(double sec, char out[32]) {
  const long long ms = std::llround(std::max(0.0, sec) * 1000.0);
  std::snprintf(out, 32, "%02lld:%02lld.%03lld", ms / 60000, (ms / 1000) % 60, ms % 1000);
}

uint32_t fm4_damage_tint(float dmg01) {
  using carview::ui::rgba;
  const float d = std::clamp(dmg01, 0.0f, 1.0f);
  if (d < 0.05f) return rgba(220, 224, 232, 110);
  if (d < 0.35f) return rgba(245, 220, 48, 235);
  if (d < 0.70f) return rgba(248, 132, 32, 245);
  return rgba(236, 36, 32, 255);
}

uint32_t fm4_tyre_temp_tint(float temp_c) {
  using carview::ui::rgba;
  if (temp_c <= 55.0f) return rgba(64, 156, 248, 220);
  if (temp_c <= 95.0f) return rgba(68, 224, 96, 220);
  if (temp_c <= 115.0f) return rgba(248, 184, 36, 235);
  return rgba(242, 44, 36, 250);
}

carview::ui::TextStyle make_fm4_style(carview::ui::Font font, float px, uint32_t col,
                                      carview::ui::Align align = carview::ui::Align::kLeft) {
  carview::ui::TextStyle ts{};
  ts.font = font;
  ts.size = px;
  ts.color = col;
  ts.align = align;
  return ts;
}

void draw_fm4_minimap_overlay(carview::ui::List& list, const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame,
                              const std::vector<race::AiLinePoint>& route, float bx, float by, float bw, float bh,
                              float s) {
  using carview::ui::rgba;
  if (!hud.show_minimap || route.size() < 4u) return;

  double min_x = double(route[0].x), max_x = double(route[0].x);
  double min_z = double(route[0].z), max_z = double(route[0].z);
  for (const auto& pt : route) {
    min_x = std::min(min_x, double(pt.x));
    max_x = std::max(max_x, double(pt.x));
    min_z = std::min(min_z, double(pt.z));
    max_z = std::max(max_z, double(pt.z));
  }
  const double span_x = std::max(1.0, max_x - min_x);
  const double span_z = std::max(1.0, max_z - min_z);
  const double sc = std::min(double(bw) / span_x, double(bh) / span_z);
  const float off_x = bx + 0.5f * (bw - float(span_x * sc));
  const float off_y = by + 0.5f * (bh - float(span_z * sc));
  auto map_pt = [&](double wx, double wz, float& sx, float& sy) {
    sx = off_x + float((max_x - wx) * sc);
    sy = off_y + float((wz - min_z) * sc);
  };

  const size_t n = route.size();
  const size_t step = std::max<size_t>(1u, n / 96u);
  const uint32_t track_col = rgba(112, 116, 124, 228);
  float px0 = 0.0f, py0 = 0.0f;
  map_pt(double(route[0].x), double(route[0].z), px0, py0);
  const float fx0 = px0, fy0 = py0;
  for (size_t i = step; i < n; i += step) {
    float px1 = 0.0f, py1 = 0.0f;
    map_pt(double(route[i].x), double(route[i].z), px1, py1);
    list.line(px0, py0, px1, py1, 3.8f * s, track_col);
    px0 = px1;
    py0 = py1;
  }
  list.line(px0, py0, fx0, fy0, 3.8f * s, track_col);

  if (hud.blips && hud.blip_count > 0u) {
    const uint32_t bn = std::min(hud.blip_count, 32u);
    for (uint32_t i = 0; i < bn; ++i) {
      float dx = 0.0f, dy = 0.0f;
      map_pt(hud.blips[i].world_x, hud.blips[i].world_z, dx, dy);
      const bool is_leader = (hud.blips[i].kind == 2u);
      const uint32_t col = is_leader ? rgba(255, 214, 48, 255)
                                     : (hud.blips[i].color_rgba ? hud.blips[i].color_rgba : rgba(215, 218, 224, 235));
      list.circle(dx, dy, (is_leader ? 3.5f : 2.5f) * s, col);
    }
  } else if (frame.cars && frame.car_count > 1u) {
    const uint32_t cn = std::min(frame.car_count, 16u);
    for (uint32_t i = 1u; i < cn; ++i) {
      float dx = 0.0f, dy = 0.0f;
      map_pt(frame.cars[i].position[0], frame.cars[i].position[2], dx, dy);
      const bool is_leader = (i == 1u);
      const uint32_t col = is_leader ? rgba(255, 214, 48, 255) : rgba(196, 200, 208, 235);
      list.circle(dx, dy, (is_leader ? 3.2f : 2.4f) * s, col);
    }
  }

  float plx = 0.0f, ply = 0.0f;
  map_pt(hud.player_x, hud.player_z, plx, ply);
  const float hd = hud.player_heading_rad;
  const float fdx = -std::sin(hd), fdy = std::cos(hd);
  const float rx = -fdy, ry = fdx;
  const float len = 14.5f * s, wid = 8.0f * s;
  const uint32_t green = rgba(36, 238, 62, 255);
  for (int layer = 0; layer < 5; ++layer) {
    const float frac = 1.0f - float(layer) * 0.20f;
    const float tip_x = plx + fdx * (len * frac), tip_y = ply + fdy * (len * frac);
    list.line(plx - fdx * (len * 0.55f * frac) - rx * (wid * frac),
              ply - fdy * (len * 0.55f * frac) - ry * (wid * frac), tip_x, tip_y, 3.4f * s, green);
    list.line(plx - fdx * (len * 0.55f * frac) + rx * (wid * frac),
              ply - fdy * (len * 0.55f * frac) + ry * (wid * frac), tip_x, tip_y, 3.4f * s, green);
  }
}

void tighten_fm4_ratio_triplet(carview::SceneScreen& sc, const carview::SceneDraw& sd, int lhs_n,
                               std::string_view lhs_t, int slash_n, int rhs_n, std::string_view rhs_t,
                               bool anchor_right) {
  if (lhs_n < 0 || slash_n < 0 || rhs_n < 0) return;
  constexpr float kGap = 1.0f;
  const float w_lhs = sd.measure(lhs_n, lhs_t);
  const float w_sl = sd.measure(slash_n, "/");
  const float w_rhs = sd.measure(rhs_n, rhs_t);
  if (anchor_right) {
    const float rx = sd.at(rhs_n)[0];
    const auto align = sd.style(rhs_n, {}, 0).align;
    const float right_edge = (align == carview::ui::Align::kRight)    ? rx
                             : (align == carview::ui::Align::kCenter) ? (rx + 0.5f * w_rhs)
                                                                      : (rx + w_rhs);
    const float rhs_left = right_edge - w_rhs;
    const float sl_left = rhs_left - kGap - w_sl;
    const float lhs_left = sl_left - kGap - w_lhs;
    sc.at(rhs_n).dx = left_at(sd, rhs_n, rhs_t, rhs_left);
    sc.at(slash_n).dx = left_at(sd, slash_n, "/", sl_left);
    sc.at(lhs_n).dx = left_at(sd, lhs_n, lhs_t, lhs_left);
  } else {
    const float lx = sd.at(lhs_n)[0];
    const auto align = sd.style(lhs_n, {}, 0).align;
    const float left_edge = (align == carview::ui::Align::kRight)    ? (lx - w_lhs)
                            : (align == carview::ui::Align::kCenter) ? (lx - 0.5f * w_lhs)
                                                                     : lx;
    const float sl_left = left_edge + w_lhs + kGap;
    const float rhs_left = sl_left + w_sl + kGap;
    sc.at(lhs_n).dx = left_at(sd, lhs_n, lhs_t, left_edge);
    sc.at(slash_n).dx = left_at(sd, slash_n, "/", sl_left);
    sc.at(rhs_n).dx = left_at(sd, rhs_n, rhs_t, rhs_left);
  }
}

void place_fm4_label_left_of(carview::SceneScreen& sc, const carview::SceneDraw& sd, int label_n,
                             std::string_view label_t, int value_n, std::string_view value_t, float gap_px) {
  if (label_n < 0 || value_n < 0 || label_t.empty()) return;
  const float w_val = sd.measure(value_n, value_t);
  const float vx = sd.at(value_n)[0] + sc.at(value_n).dx;
  const auto align = sd.style(value_n, {}, 0).align;
  const float val_left = (align == carview::ui::Align::kRight)    ? (vx - w_val)
                         : (align == carview::ui::Align::kCenter) ? (vx - 0.5f * w_val)
                                                                  : vx;
  const float w_lbl = sd.measure(label_n, label_t);
  const float lx = sd.at(label_n)[0];
  const auto lalign = sd.style(label_n, {}, 0).align;
  const float lbl_right = (lalign == carview::ui::Align::kRight)    ? lx
                          : (lalign == carview::ui::Align::kCenter) ? (lx + 0.5f * w_lbl)
                                                                    : (lx + w_lbl);
  if (lbl_right > val_left - gap_px) {
    sc.at(label_n).dx = left_at(sd, label_n, label_t, val_left - gap_px - w_lbl);
  }
}

void draw_fm4_challenge_panel(carview::ui::List& list, const Fm4ChallengeSummary& ch, float w, float s) {
  if (!ch.active) return;
  using carview::ui::Align;
  using carview::ui::Font;
  using carview::ui::rgba;
  const float bw = 248.0f * s;
  const float bh = 66.0f * s;
  const float x0 = 0.5f * (w - bw);
  const float y0 = 24.0f * s;
  list.rect(x0, y0, x0 + bw, y0 + bh, rgba(14, 16, 22, 182), 4.0f * s);
  list.rect(x0, y0, x0 + 4.0f * s, y0 + bh, ch.accent_rgba, 0.0f);
  list.text(x0 + 14.0f * s, y0 + 7.0f * s, ch.header,
            make_fm4_style(Font::kB, 11.5f * s, ch.accent_rgba, Align::kLeft));
  list.text(x0 + 14.0f * s, y0 + 24.0f * s, ch.primary_value,
            make_fm4_style(Font::kE, 18.0f * s, rgba(246, 248, 252, 250), Align::kLeft));
  if (!ch.secondary_value.empty()) {
    list.text(x0 + 14.0f * s, y0 + 47.0f * s, ch.secondary_value,
              make_fm4_style(Font::kB, 11.0f * s, rgba(208, 214, 224, 228), Align::kLeft));
  }
}

void draw_fm4_retail_splits_and_board(carview::SceneScreen& sc, const carview::SceneDraw& sd, carview::ui::List& list,
                                      const ShiftDrivingHudState& hud, const ShiftCircuitHudExt* ext,
                                      const carview::SceneFrame& tl, float w, float h, float s) {
  const float delta_s = (ext && ext->challenge_mode == 1u && std::isfinite(ext->rival_gap_s))
                            ? ext->rival_gap_s
                            : (ext ? ext->lap_split_delta_s : 0.0f);
  if (ext && std::fabs(delta_s) > 1e-4f && std::isfinite(delta_s)) {
    if (const int sp = sc.node("Splits"); sp >= 0) {
      show_all(sc, sp, 1.0f);
      char db[24];
      std::snprintf(db, sizeof(db), "%+.3f", delta_s);
      const int ts = find_child(sd, sp, "TEXT_SPLITS");
      sc.text(ts, db);
      if (ts >= 0) {
        sc.at(ts).tint = (delta_s <= 0.0f) ? carview::ui::rgba(60, 236, 96, 250) : carview::ui::rgba(242, 68, 56, 250);
      }
      sc.draw(list, make_hud_frame(HudAnchor::kTop, w, h, s), sp);
    }
  }
  if (!hud.leaderboard || hud.leaderboard_count == 0u) return;
  bool has_live_names = false;
  const uint32_t n = std::min<uint32_t>(hud.leaderboard_count, 4u);
  for (uint32_t i = 0; i < n; ++i) {
    const std::string_view nm(hud.leaderboard[i].name);
    if (!nm.empty() && !(nm.size() >= 4u && nm.substr(0u, 4u) == "CAR ")) {
      has_live_names = true;
      break;
    }
  }
  if (!has_live_names) return;
  const int msb = sc.node("MiniScoreboardBlock");
  if (msb < 0) return;
  show_all(sc, msb, 1.0f);
  for (uint32_t i = 0; i < 4u; ++i) {
    const std::string idx = std::to_string(i + 1u);
    const int tp = find_child(sd, msb, "TEXT_PLACE_" + idx);
    const int tg = find_child(sd, msb, "TEXT_GAMERTAG_" + idx);
    const int ts = find_child(sd, msb, "TEXT_SCORE_" + idx);
    if (i >= n) {
      sc.hide(tp);
      sc.hide(tg);
      sc.hide(ts);
      continue;
    }
    sc.text(tp, std::to_string(std::max(1, int(hud.leaderboard[i].place))));
    sc.text(tg, hud.leaderboard[i].name);
    if (std::fabs(hud.leaderboard[i].gap_s) >= 0.005f) {
      char gb[24];
      std::snprintf(gb, sizeof(gb), "%+.2f", double(hud.leaderboard[i].gap_s));
      sc.text(ts, gb);
    } else {
      sc.text(ts, "");
    }
  }
  sc.draw(list, tl, msb);
}

void draw_fm4_retail_top_blocks(carview::SceneScreen& sc, carview::ui::List& list, const ShiftDrivingHudState& hud,
                                const ShiftCircuitHudExt* ext, float w, float h, float s) {
  if (!hud.in_race) return;
  const carview::SceneDraw& sd = sc.scene();
  sc.bindings().fit_text = false;
  const carview::SceneFrame tl = make_hud_frame(HudAnchor::kTopLeft, w, h, s);
  const carview::SceneFrame tr = make_hud_frame(HudAnchor::kTopRight, w, h, s);

  if (const int pb = sc.node("PlaceBlock"); hud.place > 0 && hud.total_cars > 0 && pb >= 0) {
    show_all(sc, pb, 1.0f);
    const std::string p_cur = std::to_string(int(hud.place));
    const std::string p_max = std::to_string(int(hud.total_cars));
    const int n_cur = find_child(sd, pb, "TEXT_PLACE");
    const int n_sl = find_child(sd, pb, "TEXT_PLACE_SLASH");
    const int n_max = find_child(sd, pb, "TEXT_PLACE_MAX");
    sc.text(find_child(sd, pb, "TEXT_PLACE_LABEL"), "PLACE");
    sc.text(n_cur, p_cur);
    sc.text(n_sl, "/");
    sc.text(n_max, p_max);
    tighten_fm4_ratio_triplet(sc, sd, n_cur, p_cur, n_sl, n_max, p_max, /*anchor_right=*/false);
    sc.draw(list, tl, pb);
  }

  if (const int ec = sc.node("EndConditionBlock"); ec >= 0) {
    show_all(sc, ec, 1.0f);
    const int n_units = find_child(sd, ec, "TEXT_ENDCON_UNITS");
    const int n_cur = find_child(sd, ec, "TEXT_ENDCON_CURRENT");
    const int n_sl = find_child(sd, ec, "TEXT_ENDCON_SLASH");
    const int n_fin = find_child(sd, ec, "TEXT_ENDCON_FINAL");
    if (hud.circuit && hud.total_laps > 0) {
      const std::string l_cur = std::to_string(std::max(1, int(hud.lap)));
      const std::string l_fin = std::to_string(int(hud.total_laps));
      sc.text(n_units, "LAPS");
      sc.text(n_cur, l_cur);
      sc.text(n_sl, "/");
      sc.text(n_fin, l_fin);
      tighten_fm4_ratio_triplet(sc, sd, n_cur, l_cur, n_sl, n_fin, l_fin, /*anchor_right=*/true);
      place_fm4_label_left_of(sc, sd, n_units, "LAPS", n_cur, l_cur, 10.0f);
    } else {
      const std::string val = format_fm4_end_condition_ratio(hud);
      sc.text(n_units, "PROGRESS");
      if (n_fin >= 0) {
        sc.text(n_fin, val);
        sc.hide(n_cur);
        sc.hide(n_sl);
        place_fm4_label_left_of(sc, sd, n_units, "PROGRESS", n_fin, val, 10.0f);
      } else {
        sc.text(n_cur, val);
        sc.hide(n_sl);
        place_fm4_label_left_of(sc, sd, n_units, "PROGRESS", n_cur, val, 10.0f);
      }
    }
    sc.draw(list, tr, ec);
  }

  if (const int sb = sc.node("I_HUD_SCORINGBLOCK"); sb >= 0) {
    struct Row {
      const char* label = nullptr;
      char val[32]{};
      bool dirty_icon = false;
    };
    std::array<Row, 4> rows{};
    size_t row_n = 0u;
    const double best_s = (ext && ext->best_lap_s > 0.0f) ? double(ext->best_lap_s) : hud.best_lap_s;
    const double last_s = (ext && ext->last_lap_s > 0.0f) ? double(ext->last_lap_s) : hud.last_lap_s;
    if (hud.circuit && hud.lap > 0 && hud.current_lap_s > 0.0) {
      rows[row_n].label = "current";
      format_fm4_clock(hud.current_lap_s, rows[row_n].val);
      rows[row_n].dirty_icon = (ext != nullptr && ext->clean_lap == 0u);
      ++row_n;
    }
    if (best_s > 0.0) {
      rows[row_n].label = "best";
      format_fm4_clock(best_s, rows[row_n++].val);
    }
    if (last_s > 0.0) {
      rows[row_n].label = "last";
      format_fm4_clock(last_s, rows[row_n++].val);
    }
    rows[row_n].label = "race";
    format_fm4_clock(hud.race_time_s, rows[row_n++].val);

    sc.show(sb, 1.0f);
    sc.hide(find_child(sd, sb, "DRIFT_SCORE"));
    sc.hide(find_child(sd, sb, "I_HUD_Drifting"));
    sc.hide(find_child(sd, sb, "LINE_END"));
    if (const int gl = find_child(sd, sb, "GROUP_LIST"); gl >= 0) {
      sc.show(gl, 1.0f);
      sc.hide(find_child(sd, gl, "I_HUD_ScoreTOP"));
      sc.hide(find_child(sd, gl, "I_HUD_ScoreBKG"));
      for (int i = 0; i < 5; ++i) {
        const std::string idx = std::to_string(i + 1);
        const int g = find_child(sd, gl, "GROUP_LINE_" + idx);
        if (g < 0) continue;
        if (size_t(i) >= row_n) {
          sc.hide(g);
          continue;
        }
        show_all(sc, g, 1.0f);
        sc.hide(find_child(sd, g, "Rectangle_LFT"));
        sc.hide(find_child(sd, g, "Rectangle_RHT"));
        const int val_n = find_child(sd, g, "TEXT_LINE_" + idx);
        const int lbl_n = find_child(sd, g, "TEXT_LINE_" + idx + "_LABEL");
        sc.text(val_n, rows[size_t(i)].val);
        sc.text(lbl_n, rows[size_t(i)].label);
        place_fm4_label_left_of(sc, sd, lbl_n, rows[size_t(i)].label, val_n, rows[size_t(i)].val, 8.0f);
        const int icon = find_child(sd, g, "LINE_" + idx + "_ICON");
        if (icon >= 0) {
          if (rows[size_t(i)].dirty_icon)
            sc.show(icon, 1.0f);
          else
            sc.hide(icon);
        }
      }
    }
    sc.draw(list, tr, sb);
  }
  draw_fm4_retail_splits_and_board(sc, sd, list, hud, ext, tl, w, h, s);
}

void draw_fm4_retail_status_banners(carview::SceneScreen& sc, carview::ui::List& list, const ShiftDrivingHudState& hud,
                                    const ShiftCircuitHudExt* ext, float w, float h, float s) {
  const carview::SceneDraw& sd = sc.scene();
  sc.bindings().fit_text = false;
  if (hud.countdown_digit > 0u) {
    if (const int root = sc.node("I_321_Go"); root >= 0) {
      show_all(sc, root, 1.0f);
      sc.hide(find_child(sd, root, "Paused"));
      const int white = find_child(sd, root, "White");
      const int go = find_child(sd, root, "GO");
      if (hud.countdown_digit <= 3u) {
        sc.hide(go);
        sc.show(white, 1.0f);
        sc.text(white, std::to_string(int(hud.countdown_digit)));
      } else {
        sc.hide(white);
        sc.show(go, 1.0f);
        sc.text(go, "GO!");
      }
      sc.draw(list, make_hud_frame(HudAnchor::kBottomRight, w, h, s), root);
    }
  }
  if (ext && ext->in_pit_lane != 0u) {
    if (const int pit = sc.node("Pitting"); pit >= 0) {
      show_all(sc, pit, 1.0f);
      sc.text(find_child(sd, pit, "TEXT_PITTING"), "PIT LANE");
      sc.draw(list, make_hud_frame(HudAnchor::kTop, w, h, s), pit);
    }
  }
  if (hud.wrong_way != 0u) {
    if (const int ww = sc.node("WrongWay"); ww >= 0) {
      show_all(sc, ww, 1.0f);
      sc.draw(list, make_hud_frame(HudAnchor::kTop, w, h, s), ww);
    }
  }
}

void draw_fm4_retail_damage_heat(carview::SceneScreen& sc, carview::ui::List& list, const ShiftCircuitHudExt& ext,
                                 float w, float h, float s) {
  bool any_alert = false;
  for (float d : ext.damage_zones) any_alert = any_alert || (d > 0.08f);
  for (float tw : ext.tyre_wear) any_alert = any_alert || (tw > 0.30f);
  if (!any_alert) return;

  const carview::SceneDraw& sd = sc.scene();
  const int root = sc.node("I_HUD_DAMAGE_HEAT");
  if (root < 0) return;
  show_all(sc, root, 1.0f);
  auto tint_tree = [&](const char* name, uint32_t col) {
    const int n = find_child(sd, root, name);
    if (n < 0) return;
    sc.at(n).tint = col;
    for (int c : sd.children_of(n)) sc.at(c).tint = col;
  };
  tint_tree("DMG_ENGINE", fm4_damage_tint(ext.damage_zones[0]));
  tint_tree("DMG_TRANSMISSION", fm4_damage_tint(ext.damage_zones[1]));
  tint_tree("DMG_SHIFTING", fm4_damage_tint(ext.damage_zones[2]));
  tint_tree("DMG_DRIVELINE", fm4_damage_tint(ext.damage_zones[2]));
  const uint32_t brk_col = fm4_damage_tint(ext.damage_zones[3]);
  const uint32_t sus_col = fm4_damage_tint(ext.damage_zones[4]);
  const uint32_t bod_col = fm4_damage_tint(ext.damage_zones[5]);
  for (const char* n : {"DMG_BRAKE_FL", "DMG_BRAKE_FR", "DMG_BRAKE_BL", "DMG_BRAKE_BR"}) tint_tree(n, brk_col);
  for (const char* n : {"DMG_SHOCK_FL", "DMG_SHOCK_FR", "DMG_SHOCK_BL", "DMG_SHOCK_BR", "DMG_STEERING"}) {
    tint_tree(n, sus_col);
  }
  for (const char* n :
       {"DMG_FRNT_BMPR", "DMG_BACK_BMPR", "DMG_DOOR_LFT", "DMG_DOOR_RHT", "DMG_FRNT_AERO", "DMG_BACK_AERO"}) {
    tint_tree(n, bod_col);
  }
  static constexpr const char* kTireDmg[4] = {"DMG_TIRE_FL", "DMG_TIRE_FR", "DMG_TIRE_BL", "DMG_TIRE_BR"};
  static constexpr const char* kTireHeat[4] = {"HEAT_FL", "HEAT_FR", "HEAT_BL", "HEAT_BR"};
  for (size_t i = 0; i < 4u; ++i) {
    tint_tree(kTireDmg[i], fm4_damage_tint(ext.tyre_wear[i]));
    tint_tree(kTireHeat[i], fm4_tyre_temp_tint(ext.tyre_temp_c[i]));
  }
  sc.draw(list, make_hud_frame(HudAnchor::kBottomLeft, w, h, s), root);
}

bool draw_fm4_retail_digital_gauge(carview::SceneScreen& sc, carview::ui::List& list, const ShiftDrivingHudState& hud,
                                   const ShiftCircuitHudExt& ext, float w, float h, float s) {
  const carview::SceneDraw& sd = sc.scene();
  const int root = sc.node("GAUGE_DIGITAL");
  if (root < 0) return false;
  sc.bindings().fit_text = false;
  show_all(sc, root, 1.0f);
  char gbuf[8];
  const char* gstr =
      (hud.gear < 0) ? "R" : (hud.gear == 0 ? "N" : (std::snprintf(gbuf, sizeof(gbuf), "%d", hud.gear), gbuf));
  sc.text(find_child(sd, root, "TEXT_GEAR_DIGITAL"), gstr);
  const float disp_spd = std::fabs(hud.speed_mps) * (hud.metric_units ? 3.6f : 2.2369363f);
  sc.text(find_child(sd, root, "TEXT_SPEED_DIGITAL"), std::to_string(std::min(999, int(std::lround(disp_spd)))));
  sc.text(find_child(sd, root, "TEXT_SPEED_UNIT_DIGITAL"), hud.metric_units ? "KPH" : "MPH");
  if (const int fbar = find_child(sd, root, "I_HUD_Fuel_Level_Digital"); fbar >= 0) {
    const auto r = sd.rect(fbar);
    sc.at(fbar).visible_width = std::max(0.0f, (r[2] - r[0]) * std::clamp(ext.fuel_fraction, 0.0f, 1.0f));
  }
  return sc.draw(list, make_hud_frame(HudAnchor::kBottomRight, w, h, s), root) > 0;
}

class Fm4HudBackend final : public IForzaTechHudBackend {
 public:
  std::string_view backend_id() const override { return "fm4"; }
  bool uses_async_minimap() const override { return false; }
  bool uses_horizon_skill_chain() const override { return false; }

  void draw(const ShiftFrameDesc& frame, ForzaTechHudDrawContext& ctx) override {
    if (!frame.hud) return;
    const auto policy = evaluate_fm4_hud_composite_policy(frame.hud_only_diff_mode, frame.hud->enabled != 0u);
    if (!policy.emit_ui) return;
    if (draw_fm4_retail_hud(ctx.retail, ctx.list, frame, ctx.circuit_route, ctx.rpm_rate, ctx.abs_flash, ctx.tcs_flash,
                            ctx.stm_flash, ctx.width, ctx.height, ctx.scale)) {
      return;
    }
    draw_fm4_driving_hud(ctx.list, *frame.hud, frame.circuit_hud_ext, ctx.circuit_route, ctx.width, ctx.height,
                         ctx.scale);
  }
};

}  // namespace

Fm4HudCompositePolicy evaluate_fm4_hud_composite_policy(uint8_t hud_only_diff_mode, bool hud_enabled) {
  Fm4HudCompositePolicy p{};
  if (hud_only_diff_mode == 2u) {
    p.skip_hud_in_scene_pass = true;
    p.render_hud_only_transmittance = false;
    p.emit_ui = false;
    return p;
  }
  p.skip_hud_in_scene_pass = false;
  p.render_hud_only_transmittance = (hud_only_diff_mode == 1u);
  p.emit_ui = hud_enabled;
  return p;
}

std::string format_fm4_end_condition_ratio(const ShiftDrivingHudState& hud) {
  if (hud.circuit && hud.total_laps > 0) {
    return std::to_string(std::max(1, int(hud.lap))) + "/" + std::to_string(int(hud.total_laps));
  }
  const int pct = int(std::lround(std::clamp(hud.progress_01, 0.0f, 1.0f) * 100.0f));
  return std::to_string(pct) + "%";
}

Fm4ChallengeSummary format_fm4_challenge_hud(const ShiftCircuitHudExt& ext) {
  using carview::ui::rgba;
  Fm4ChallengeSummary out{};
  out.mode = ext.challenge_mode;
  if (ext.challenge_mode == 1u) {
    out.active = true;
    const size_t nlen = strnlen(ext.rival_name, sizeof(ext.rival_name));
    out.header = (nlen > 0u) ? ("RIVAL: " + std::string(ext.rival_name, nlen)) : std::string("RIVALS");
    char gbuf[32];
    const float gap = std::isfinite(ext.rival_gap_s) ? ext.rival_gap_s : 0.0f;
    std::snprintf(gbuf, sizeof(gbuf), "%+.3fs", double(gap));
    out.primary_value = gbuf;
    if (ext.best_lap_s > 0.0f) {
      char cbuf[32];
      format_fm4_clock(double(ext.best_lap_s), cbuf);
      out.secondary_value = std::string(ext.clean_lap ? "BEST " : "DIRTY ") + cbuf;
    } else {
      out.secondary_value = ext.clean_lap ? "CLEAN LAP" : "DIRTY LAP";
    }
    out.accent_rgba = (gap <= 0.0f) ? rgba(64, 232, 104, 255) : rgba(242, 72, 58, 255);
    return out;
  }
  if (ext.challenge_mode == 2u) {
    out.active = true;
    out.header = "TOP GEAR BOWLING";
    char pbuf[40];
    if (ext.pins_total > 0u) {
      std::snprintf(pbuf, sizeof(pbuf), "%u / %u PINS", unsigned(ext.pins_knocked), unsigned(ext.pins_total));
    } else {
      std::snprintf(pbuf, sizeof(pbuf), "%u PINS", unsigned(ext.pins_knocked));
    }
    out.primary_value = pbuf;
    char sbuf[48];
    if (ext.challenge_target > 0u) {
      std::snprintf(sbuf, sizeof(sbuf), "%u / %u PTS", unsigned(ext.challenge_score), unsigned(ext.challenge_target));
    } else {
      std::snprintf(sbuf, sizeof(sbuf), "%u PTS", unsigned(ext.challenge_score));
    }
    out.secondary_value = sbuf;
    out.accent_rgba = rgba(248, 198, 44, 255);
    return out;
  }
  if (ext.challenge_mode == 3u) {
    out.active = true;
    out.header = "AUTOCROSS";
    char gbuf[48];
    if (ext.challenge_target > 0u) {
      std::snprintf(gbuf, sizeof(gbuf), "%u / %u GATES", unsigned(ext.challenge_score), unsigned(ext.challenge_target));
    } else {
      std::snprintf(gbuf, sizeof(gbuf), "%u PTS", unsigned(ext.challenge_score));
    }
    out.primary_value = gbuf;
    if (ext.lap_split_delta_s > 0.001f && std::isfinite(ext.lap_split_delta_s)) {
      char pen[40];
      std::snprintf(pen, sizeof(pen), "+%.1fs PENALTY", double(ext.lap_split_delta_s));
      out.secondary_value = pen;
      out.accent_rgba = rgba(244, 92, 56, 255);
    } else {
      out.secondary_value = "CLEAN GATES";
      out.accent_rgba = rgba(58, 206, 248, 255);
    }
    return out;
  }
  return out;
}

bool draw_fm4_retail_hud(RetailHudAssetHost& retail, carview::ui::List& list, const ShiftFrameDesc& frame,
                         const std::vector<race::AiLinePoint>& circuit_route, float rpm_rate, float abs_flash,
                         float tcs_flash, float stm_flash, float w, float h, float s) {
  if (!retail.ready() || !frame.hud) return false;
  const ShiftDrivingHudState& hud = *frame.hud;
  const ShiftCircuitHudExt* ext = frame.circuit_hud_ext;

  if (carview::SceneScreen* sc = retail.acquire_hud_screen()) {
    draw_fm4_retail_top_blocks(*sc, list, hud, ext, w, h, s);
  }
  if (carview::SceneScreen* sc = retail.acquire_hud_screen()) {
    draw_fm4_retail_status_banners(*sc, list, hud, ext, w, h, s);
  }
  if (ext) {
    if (carview::SceneScreen* sc = retail.acquire_hud_screen()) {
      draw_fm4_retail_damage_heat(*sc, list, *ext, w, h, s);
    }
    const auto challenge = format_fm4_challenge_hud(*ext);
    if (challenge.active) draw_fm4_challenge_panel(list, challenge, w, s);
  }

  const float map_x = 157.5f * s, map_y = 579.0f * s, map_w = 87.0f * s, map_h = 62.0f * s;
  draw_fm4_minimap_overlay(list, hud, frame, circuit_route, map_x, map_y, map_w, map_h, s);

  bool gauge_ok = false;
  if (ext && ext->digital_gauge_mode != 0u) {
    if (carview::SceneScreen* sc = retail.acquire_hud_screen()) {
      gauge_ok = draw_fm4_retail_digital_gauge(*sc, list, hud, *ext, w, h, s);
    }
  }
  if (!gauge_ok) {
    const float fuel = ext ? std::clamp(ext->fuel_fraction, 0.0f, 1.0f) : 1.0f;
    gauge_ok = retail.draw_gauge_analog(list, hud, rpm_rate, abs_flash, tcs_flash, stm_flash, w, h, s, fuel);
  }
  return gauge_ok;
}

void draw_fm4_driving_hud(carview::ui::List& list, const ShiftDrivingHudState& hud, const ShiftCircuitHudExt* ext,
                          const std::vector<race::AiLinePoint>& circuit_route, float w, float /*h*/, float s) {
  const ShiftFrameDesc empty_frame{};
  draw_fm4_minimap_overlay(list, hud, empty_frame, circuit_route, 157.5f * s, 579.0f * s, 87.0f * s, 62.0f * s, s);
  const float cx = 1120.2f * s, cy = 595.4f * s;
  list.arc(cx, cy, 77.2f * s, 5.2f * s, -3.14f, 0.835f, carview::ui::rgba(235, 238, 244, 220), true);
  if (ext) {
    const auto challenge = format_fm4_challenge_hud(*ext);
    if (challenge.active) draw_fm4_challenge_panel(list, challenge, w, s);
  }
}

std::unique_ptr<IForzaTechHudBackend> create_fm4_hud_backend() {
  return std::make_unique<Fm4HudBackend>();
}

namespace {

void fm4_map_blend_px(std::vector<uint8_t>& rgba, uint32_t w, uint32_t h, int x, int y, uint8_t r, uint8_t g, uint8_t b,
                      float a) {
  if (x < 0 || y < 0 || uint32_t(x) >= w || uint32_t(y) >= h || a <= 0.002f) return;
  uint8_t* p = &rgba[(size_t(y) * size_t(w) + size_t(x)) * 4u];
  const float sa = std::clamp(a, 0.0f, 1.0f), da = float(p[3]) * (1.0f / 255.0f);
  const float oa = sa + da * (1.0f - sa);
  if (oa <= 1e-4f) return;
  const float inv = 1.0f / oa, m = da * (1.0f - sa);
  p[0] = uint8_t(std::clamp((float(r) * sa + float(p[0]) * m) * inv, 0.0f, 255.0f));
  p[1] = uint8_t(std::clamp((float(g) * sa + float(p[1]) * m) * inv, 0.0f, 255.0f));
  p[2] = uint8_t(std::clamp((float(b) * sa + float(p[2]) * m) * inv, 0.0f, 255.0f));
  p[3] = uint8_t(std::clamp(oa * 255.0f + 0.5f, 0.0f, 255.0f));
}

float fm4_map_edge_fade(float px, float py, float fw, float fh) {
  // Exact live Xenos Draw #1765 PS c255 = (1.0, 0.7, 10/3, 0.0): linear fade across |ndc| in [0.7, 1.0].
  const float m = std::max(std::fabs((px / fw) * 2.0f - 1.0f), std::fabs((py / fh) * 2.0f - 1.0f));
  return (m <= 0.7f) ? 1.0f : std::clamp((1.0f - m) * (10.0f / 3.0f), 0.0f, 1.0f);
}

void fm4_map_draw_seg(std::vector<uint8_t>& rgba, uint32_t w, uint32_t h, float x0, float y0, float x1, float y1,
                      float hw, uint8_t r, uint8_t g, uint8_t b, float base_a) {
  const float fw = float(w), fh = float(h), pad = hw + 2.0f;
  const int min_x = std::max(0, int(std::floor(std::min(x0, x1) - pad)));
  const int max_x = std::min(int(w) - 1, int(std::ceil(std::max(x0, x1) + pad)));
  const int min_y = std::max(0, int(std::floor(std::min(y0, y1) - pad)));
  const int max_y = std::min(int(h) - 1, int(std::ceil(std::max(y0, y1) + pad)));
  const float vx = x1 - x0, vy = y1 - y0, l2 = vx * vx + vy * vy;
  for (int y = min_y; y <= max_y; ++y) {
    for (int x = min_x; x <= max_x; ++x) {
      const float px = float(x) + 0.5f, py = float(y) + 0.5f;
      const float t = (l2 > 1e-5f) ? std::clamp(((px - x0) * vx + (py - y0) * vy) / l2, 0.0f, 1.0f) : 0.0f;
      const float cov = std::clamp(hw + 0.75f - std::hypot(px - (x0 + vx * t), py - (y0 + vy * t)), 0.0f, 1.0f);
      if (cov > 0.0f) fm4_map_blend_px(rgba, w, h, x, y, r, g, b, cov * base_a * fm4_map_edge_fade(px, py, fw, fh));
    }
  }
}

}  // namespace

bool raster_fm4_inline_minimap_rgba(double focus_x, double focus_z, float heading_rad, uint32_t w, uint32_t h,
                                    std::span<const race::AiLinePoint> circuit_route,
                                    std::span<const CustomMapBlip> blips, std::vector<uint8_t>& out_rgba) {
  if (w < 16u || h < 16u || w > 1024u || h > 1024u || circuit_route.size() < 2u) return false;
  out_rgba.assign(size_t(w) * size_t(h) * 4u, 0u);
  const float fw = float(w), fh = float(h), cx = fw * 0.5f, cy = fh * 0.665f;
  // Exact retail TU4 CUIMinimapRenderer scale (0.20 px/m at 193x186 viewport; vc1.w = -0.33 -> cy = 0.665*h).
  const double sh = std::sin(double(heading_rad)), ch = std::cos(double(heading_rad)),
               ppm = 0.20 * (double(fh) / 186.0);
  auto proj = [&](double wx, double wz) -> std::array<float, 2> {
    const double dx = wx - focus_x, dz = wz - focus_z;
    return {cx + float((dx * ch - dz * sh) * ppm), cy - float((dx * sh + dz * ch) * ppm)};
  };
  const size_t n = circuit_route.size(), step = std::max<size_t>(1u, n / 360u);
  const bool closed = std::hypot(circuit_route.front().x - circuit_route.back().x,
                                 circuit_route.front().z - circuit_route.back().z) < 60.0f;
  std::vector<std::array<float, 2>> pts;
  pts.reserve((n / step) + 2u);
  for (size_t i = 0; i < n; i += step) pts.push_back(proj(double(circuit_route[i].x), double(circuit_route[i].z)));
  if (closed && pts.size() >= 2u) pts.push_back(pts.front());
  for (int pass = 0; pass < 2; ++pass) {
    const float hw = (pass == 0) ? 2.4f : 1.5f, ba = (pass == 0) ? 0.72f : 0.92f;
    const uint8_t cr = (pass == 0) ? 28u : 204u, cg = (pass == 0) ? 30u : 204u, cb = (pass == 0) ? 34u : 204u;
    for (size_t i = 1u; i < pts.size(); ++i)
      fm4_map_draw_seg(out_rgba, w, h, pts[i - 1u][0], pts[i - 1u][1], pts[i][0], pts[i][1], hw, cr, cg, cb, ba);
  }
  for (const auto& bl : blips) {
    const auto bp = proj(bl.x, bl.z);
    const float ef = fm4_map_edge_fade(bp[0], bp[1], fw, fh);
    if (ef <= 0.01f) continue;
    const bool ldr = (bl.kind == 2u);
    const uint8_t br = ldr ? 255u : 220u, bg = ldr ? 214u : 224u, bb = ldr ? 48u : 230u;
    for (int y = std::max(0, int(bp[1]) - 4); y <= std::min(int(h) - 1, int(bp[1]) + 4); ++y) {
      for (int x = std::max(0, int(bp[0]) - 4); x <= std::min(int(w) - 1, int(bp[0]) + 4); ++x) {
        const float d = std::hypot(float(x) + 0.5f - bp[0], float(y) + 0.5f - bp[1]);
        if (d < 3.8f) fm4_map_blend_px(out_rgba, w, h, x, y, 22u, 24u, 28u, std::clamp(3.8f - d, 0.0f, 1.0f) * ef);
        if (d < 2.8f) fm4_map_blend_px(out_rgba, w, h, x, y, br, bg, bb, std::clamp(2.8f - d, 0.0f, 1.0f) * ef);
      }
    }
  }
  // Gold player chevron centered at (cx, cy) facing UP (matching measured Xenos 18x17 px chevron).
  const float ax0 = cx, ay0 = cy - 8.5f, ax1 = cx - 7.5f, ay1 = cy + 6.5f, ax2 = cx + 7.5f, ay2 = cy + 6.5f;
  auto c2 = [](float px, float py, float qx, float qy, float rx, float ry) {
    return (qx - px) * (ry - py) - (qy - py) * (rx - px);
  };
  for (int y = std::max(0, int(ay0) - 2); y <= std::min(int(h) - 1, int(ay1) + 2); ++y) {
    for (int x = std::max(0, int(ax1) - 2); x <= std::min(int(w) - 1, int(ax2) + 2); ++x) {
      const float px = float(x) + 0.5f, py = float(y) + 0.5f;
      if (c2(ax0, ay0, ax1, ay1, px, py) <= 0.0f && c2(ax1, ay1, ax2, ay2, px, py) <= 0.0f &&
          c2(ax2, ay2, ax0, ay0, px, py) <= 0.0f && !(py > cy + 3.5f && std::fabs(px - cx) < 2.5f)) {
        fm4_map_blend_px(out_rgba, w, h, x, y, 240u, 196u, 42u, 1.0f);
      }
    }
  }
  return true;
}

}  // namespace shift::forzatech_render
