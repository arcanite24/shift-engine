// Native FM3 Stage 4 driving HUD renderer calibrated to retail FM3 layout.
#include "forzatech_hud_fm3.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace shift::forzatech_render {
namespace {

carview::ui::TextStyle make_fm3_font(carview::ui::Font f, float px, uint32_t col,
                                     carview::ui::Align a = carview::ui::Align::kLeft, float stretch = 1.0f) {
  carview::ui::TextStyle ts{};
  ts.font = f;
  ts.size = px;
  ts.color = col;
  ts.align = a;
  ts.stretch = stretch;
  ts.keep_case = true;
  return ts;
}

void draw_fm3_tachometer(carview::ui::List& list, const ShiftDrivingHudState& hud, float s) {
  using carview::ui::Align;
  using carview::ui::fade;
  using carview::ui::Font;
  using carview::ui::rgba;

  // Retail FM3 analog tachometer center & radius least-squares fitted to 1280x720 Xenos dial:
  // cx=1120.2, cy=595.4, r=77.2; 0 RPM at -3.14 rad (6:00), max RPM (7000) at +0.835 rad (~1:40).
  const float cx = 1120.2f * s;
  const float cy = 595.4f * s;
  const float r_ring = 77.2f * s;
  const float r_num = 64.5f * s;

  // FM3 CCarDynamics+452 is hard rev-limiter (e.g. ~7000 RPM on Fiesta); dial numerals run 0..(top/1000 - 1)
  // with redline covering the last ~820 RPM up to top (+0.369..+0.835 rad).
  const float limit = std::max(6000.0f, hud.redline_rpm > 100.0f ? hud.redline_rpm : 7000.0f);
  const float top = std::max(7000.0f, std::round(limit / 1000.0f) * 1000.0f);
  const float red = std::max(1000.0f, top - 820.0f);
  const float rpm = std::clamp(hud.rpm, 0.0f, top);

  constexpr float kA0 = -3.14f;
  constexpr float kA1 = 0.835f;
  constexpr float kATail = 2.40f;
  auto angle_of = [&](float r) { return kA0 + (kA1 - kA0) * std::clamp(r / top, 0.0f, 1.0f); };

  const float a_red = angle_of(red);

  // Thin grey continuation rim on right side (redline end -> fuel icon).
  list.arc(cx, cy, r_ring + 0.5f * s, 2.4f * s, kA1 + 0.04f, kATail, rgba(132, 136, 144, 185), true);

  // Segmented chunky arc dashes around the tachometer perimeter (matches FM3 retail dial).
  const int max_k = int(std::lround(top / 1000.0f));
  const int total_seg = max_k * 4;
  const float da_seg = (kA1 - kA0) / float(total_seg);
  for (int i = 0; i < total_seg; ++i) {
    const float r_mid = (float(i) + 0.5f) * 250.0f;
    if (r_mid >= red - 40.0f) continue;
    const float a0 = kA0 + float(i) * da_seg + 0.016f;
    const float a1 = kA0 + float(i + 1) * da_seg - 0.016f;
    if (a1 <= a0) continue;
    const bool dim_idle = (i < 4);
    const uint32_t col = dim_idle ? rgba(112, 116, 124, 170) : rgba(240, 242, 246, 245);
    list.arc(cx, cy, r_ring, 5.2f * s, a0, a1, col, true);
  }

  // Solid redline arc band from redline start to top.
  if (kA1 > a_red + 0.02f) {
    list.arc(cx, cy, r_ring, 5.6f * s, a_red, kA1, rgba(212, 32, 32, 245), true);
  }

  // Tick numerals (0 .. max_k - 1).
  const auto num_ts = make_fm3_font(Font::kB, 10.6f * s, rgba(235, 238, 244, 240), Align::kCenter);
  for (int k = 0; k < max_k; ++k) {
    if (max_k > 9 && (k % 2 != 0)) continue;
    const float ta = angle_of(float(k) * 1000.0f);
    char nb[8];
    std::snprintf(nb, sizeof(nb), "%d", k);
    list.text(cx + r_num * std::sin(ta), cy - r_num * std::cos(ta) - 0.50f * num_ts.size, nb, num_ts);
  }

  // Red glowing needle.
  const float na = angle_of(rpm);
  const float sna = std::sin(na);
  const float cna = std::cos(na);
  list.line(cx + 42.0f * s * sna, cy - 42.0f * s * cna, cx + 79.5f * s * sna, cy - 79.5f * s * cna, 8.8f * s,
            fade(rgba(235, 24, 24), 0.38f));
  list.line(cx + 44.0f * s * sna, cy - 44.0f * s * cna, cx + 79.0f * s * sna, cy - 79.0f * s * cna, 4.2f * s,
            rgba(242, 34, 28, 250));
  list.line(cx + 48.0f * s * sna, cy - 48.0f * s * cna, cx + 77.5f * s * sna, cy - 77.5f * s * cna, 1.6f * s,
            rgba(255, 210, 195, 245));

  // Center bold gear numeral calibrated to Xenos ctr=(1122.4, 597.3).
  char gbuf[8];
  const char* gstr =
      (hud.gear < 0) ? "R" : (hud.gear == 0 ? "N" : (std::snprintf(gbuf, sizeof(gbuf), "%d", hud.gear), gbuf));
  const auto gear_ts = make_fm3_font(Font::kB, 34.0f * s, rgba(252, 253, 255, 255), Align::kCenter, 0.96f);
  list.text(cx + 2.2f * s, cy - 17.5f * s, gstr, gear_ts);

  // Bottom-left digital speed readout (MPH / KPH) calibrated to Xenos bbox (1012,625)..(1064,679).
  const float spd_x = 1033.5f * s;
  list.text(spd_x, 639.0f * s, hud.metric_units ? "KPH" : "MPH",
            make_fm3_font(Font::kB, 9.2f * s, rgba(212, 216, 224, 225), Align::kCenter, 0.92f));
  const float disp_spd = std::fabs(hud.speed_mps) * (hud.metric_units ? 3.6f : 2.2369363f);
  const int spd_i = std::min(999, int(std::lround(disp_spd)));
  char sbuf[12];
  std::snprintf(sbuf, sizeof(sbuf), "%d", spd_i);
  list.text(spd_x, 654.0f * s, sbuf,
            make_fm3_font(Font::kB, 21.5f * s, rgba(252, 253, 255, 255), Align::kCenter, 0.90f));

  // Small fuel gauge glyph at bottom-right of dial (~5 o'clock).
  const float fx = 1173.0f * s;
  const float fy = 655.0f * s;
  list.rect(fx - 4.0f * s, fy - 5.5f * s, fx + 3.5f * s, fy + 5.5f * s, rgba(155, 160, 168, 195), 1.0f * s);
  list.rect(fx - 2.5f * s, fy - 4.0f * s, fx + 2.0f * s, fy - 0.5f * s, rgba(24, 26, 30, 220), 0.0f);

  // Launch "GO!" banner above tachometer during start launch (calibrated to Xenos bbox (1075,432)..(1168,470)).
  if (hud.in_race && hud.race_time_s > 0.02 && hud.race_time_s < 1.35) {
    list.text(1121.0f * s, 432.0f * s, "GO!",
              make_fm3_font(Font::kB, 38.0f * s, rgba(254, 254, 255, 255), Align::kCenter, 1.02f));
  }
}

void draw_fm3_minimap(carview::ui::List& list, const ShiftDrivingHudState& hud,
                      const std::vector<race::AiLinePoint>& route, float s) {
  using carview::ui::rgba;
  if (!hud.show_minimap || route.size() < 4u) return;

  // Retail FM3 bottom-left static circuit minimap calibrated to Xenos LOOP bbox (151,581)..(243,646).
  const float box_x0 = 157.5f * s;
  const float box_y0 = 581.0f * s;
  const float box_w = 87.0f * s;
  const float box_h = 62.0f * s;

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
  const double sc = std::min(double(box_w) / span_x, double(box_h) / span_z);
  const float off_x = box_x0 + 0.5f * (box_w - float(span_x * sc));
  const float off_y = box_y0 + 0.5f * (box_h - float(span_z * sc));

  // FM3 map orientation: -X right, +Z down (matches Xenos Ladera straight on left, heading up).
  auto map_pt = [&](double wx, double wz, float& sx, float& sy) {
    sx = off_x + float((max_x - wx) * sc);
    sy = off_y + float((wz - min_z) * sc);
  };

  const size_t n = route.size();
  const size_t step = std::max<size_t>(1u, n / 96u);
  const uint32_t track_col = rgba(124, 128, 136, 215);
  float px0 = 0.0f, py0 = 0.0f;
  map_pt(double(route[0].x), double(route[0].z), px0, py0);
  float fx0 = px0, fy0 = py0;
  for (size_t i = step; i < n; i += step) {
    float px1 = 0.0f, py1 = 0.0f;
    map_pt(double(route[i].x), double(route[i].z), px1, py1);
    list.line(px0, py0, px1, py1, 4.6f * s, track_col);
    px0 = px1;
    py0 = py1;
  }
  list.line(px0, py0, fx0, fy0, 4.6f * s, track_col);

  // Opponent dots.
  if (hud.blips && hud.blip_count > 0u) {
    const uint32_t bn = std::min(hud.blip_count, 32u);
    for (uint32_t i = 0; i < bn; ++i) {
      float bx = 0.0f, by = 0.0f;
      map_pt(hud.blips[i].world_x, hud.blips[i].world_z, bx, by);
      list.circle(bx, by, 3.2f * s, rgba(215, 218, 224, 235));
    }
  }

  // Player solid bright green directional chevron calibrated to Xenos ARRW bbox (151,612)..(169,640).
  float plx = 0.0f, ply = 0.0f;
  map_pt(hud.player_x, hud.player_z, plx, ply);
  const float hd = hud.player_heading_rad;
  const float dx = -std::sin(hd);
  const float dy = std::cos(hd);
  const float rx = -dy;
  const float ry = dx;
  const float len = 14.5f * s;
  const float wid = 8.0f * s;
  const uint32_t green = rgba(30, 236, 30, 255);
  for (int layer = 0; layer < 5; ++layer) {
    const float frac = 1.0f - float(layer) * 0.20f;
    const float tip_x = plx + dx * (len * frac);
    const float tip_y = ply + dy * (len * frac);
    const float bl_x = plx - dx * (len * 0.55f * frac) - rx * (wid * frac);
    const float bl_y = ply - dy * (len * 0.55f * frac) - ry * (wid * frac);
    const float br_x = plx - dx * (len * 0.55f * frac) + rx * (wid * frac);
    const float br_y = ply - dy * (len * 0.55f * frac) + ry * (wid * frac);
    list.line(bl_x, bl_y, tip_x, tip_y, 3.4f * s, green);
    list.line(br_x, br_y, tip_x, tip_y, 3.4f * s, green);
  }
}

void draw_fm3_top_bar(carview::ui::List& list, const ShiftDrivingHudState& hud, float s) {
  using carview::ui::Align;
  using carview::ui::Font;
  using carview::ui::rgba;
  if (!hud.in_race) return;

  // Top-left: PLACE calibrated to Xenos bbox (81,42)..(126,68) & (289,49)..(341,61).
  if (hud.place > 0 && hud.total_cars > 0) {
    char p1[12], p2[12];
    std::snprintf(p1, sizeof(p1), "%d", hud.place);
    std::snprintf(p2, sizeof(p2), "/%d", hud.total_cars);
    list.text(81.0f * s, 42.0f * s, p1,
              make_fm3_font(Font::kB, 22.5f * s, rgba(252, 253, 255, 255), Align::kLeft, 0.92f));
    list.text(105.0f * s, 42.0f * s, p2,
              make_fm3_font(Font::kB, 13.5f * s, rgba(235, 238, 244, 240), Align::kLeft, 0.90f));
    list.text(289.0f * s, 49.0f * s, "PLACE",
              make_fm3_font(Font::kB, 11.2f * s, rgba(242, 245, 250, 240), Align::kLeft, 0.92f));
  }

  // Top-right: LAPS + race clock calibrated to Xenos bbox (963,49)..(1201,95).
  if (hud.circuit && hud.total_laps > 0) {
    char l1[12], l2[12];
    std::snprintf(l1, sizeof(l1), "%d", std::max(0, hud.lap));
    std::snprintf(l2, sizeof(l2), "/%d", hud.total_laps);
    list.text(963.0f * s, 49.0f * s, "LAPS",
              make_fm3_font(Font::kB, 11.2f * s, rgba(242, 245, 250, 240), Align::kLeft, 0.92f));
    list.text(1155.0f * s, 42.0f * s, l1,
              make_fm3_font(Font::kB, 22.5f * s, rgba(252, 253, 255, 255), Align::kLeft, 0.92f));
    list.text(1177.0f * s, 42.0f * s, l2,
              make_fm3_font(Font::kB, 13.5f * s, rgba(235, 238, 244, 240), Align::kLeft, 0.90f));
  }
  const double rt = std::max(0.0, hud.race_time_s);
  const long long ms = std::llround(rt * 1000.0);
  char tbuf[32];
  std::snprintf(tbuf, sizeof(tbuf), "%02lld:%02lld.%03lld", ms / 60000, (ms / 1000) % 60, ms % 1000);
  list.text(963.0f * s, 82.0f * s, tbuf,
            make_fm3_font(Font::kB, 12.2f * s, rgba(246, 248, 252, 245), Align::kLeft, 0.72f));
  list.text(1169.0f * s, 85.0f * s, "race",
            make_fm3_font(Font::kB, 10.2f * s, rgba(235, 238, 244, 235), Align::kLeft, 0.85f));
}

}  // namespace

void draw_fm3_driving_hud(carview::ui::List& list, const ShiftDrivingHudState& hud,
                          const std::vector<race::AiLinePoint>& circuit_route, float /*w*/, float /*h*/, float s) {
  draw_fm3_top_bar(list, hud, s);
  draw_fm3_minimap(list, hud, circuit_route, s);
  draw_fm3_tachometer(list, hud, s);
}

}  // namespace shift::forzatech_render
