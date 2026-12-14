#include "ui/ui4_map_hud_widgets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "shift/core/string_utils.h"

namespace carview::ui4hud {

void draw_radial_tach_dial(ui::List& l, float hx, float hy, float s, float a_start, float fill_end, float a_red0,
                           float a_end) {
  // Subtle dark radial dial backdrop so white ticks, digits, and RPM sweep stay crisp over bright sunlit roads.
  l.circle(hx, hy, 108.0f * s, ui::rgba(8, 12, 18, 92));
  l.circle(hx, hy, 96.0f * s, ui::rgba(8, 12, 18, 86));

  const float radius = 81.5f * s;
  const float thickness = 13.8f * s;
  // Unlit translucent track from 0 to redline.
  if (a_red0 > a_start + 0.02f) {
    l.arc(hx, hy, radius, thickness, a_start, a_red0, ui::rgba(220, 226, 236, 56), true);
  }
  // Solid opaque bright-white active RPM sweep.
  if (fill_end > a_start + 0.015f) {
    l.arc(hx, hy, radius, thickness, a_start, std::min(fill_end, a_end), ui::rgba(255, 255, 255, 248), true);
  }
  // Solid opaque bright red-orange redline zone.
  if (a_end > a_red0 + 0.02f) {
    l.arc(hx, hy, radius, thickness, a_red0, a_end, ui::rgba(235, 76, 36, 252), true);
  }
}

void draw_minimap_gps_distance_pin(ui::List& l, float cx, float cy, float rad, float s, double route_dist_m,
                                   bool metric_units) {
  if (!(route_dist_m >= 50.0) || !std::isfinite(route_dist_m)) return;
  char dist_buf[32];
  if (metric_units) {
    const double km = route_dist_m / 1000.0;
    if (km >= 0.95)
      std::snprintf(dist_buf, sizeof(dist_buf), "%.1f KM", km);
    else
      std::snprintf(dist_buf, sizeof(dist_buf), "%.0f M", std::max(50.0, std::round(route_dist_m / 10.0) * 10.0));
  } else {
    const double mi = route_dist_m / 1609.344;
    if (mi >= 0.15)
      std::snprintf(dist_buf, sizeof(dist_buf), "%.1f MI", mi);
    else
      std::snprintf(dist_buf, sizeof(dist_buf), "%.0f YD",
                    std::max(50.0, std::round(route_dist_m * 1.09361 / 10.0) * 10.0));
  }
  const float pin_x = cx - 40.0f * s;
  const float pin_y = cy - rad - 34.0f * s;
  const float pr = 6.2f * s;
  // Crisp green GPS teardrop pin with dark drop shadow and center cutout.
  l.circle(pin_x + 1.0f * s, pin_y + 1.2f * s, pr + 1.3f * s, ui::rgba(10, 14, 20, 165));
  l.line(pin_x, pin_y + pr * 0.5f, pin_x, pin_y + pr * 1.85f, 3.6f * s, ui::rgba(10, 14, 20, 175));
  l.line(pin_x, pin_y + pr * 0.4f, pin_x, pin_y + pr * 1.72f, 2.2f * s, ui::rgba(82, 238, 102, 255));
  l.circle(pin_x, pin_y, pr, ui::rgba(82, 238, 102, 255));
  l.circle(pin_x, pin_y, pr * 0.38f, ui::rgba(16, 26, 20, 220));

  ui::TextStyle sh{};
  sh.font = ui::Font::kE;
  sh.size = 16.5f * s;
  sh.keep_case = true;
  sh.color = ui::rgba(8, 12, 18, 190);
  l.text(pin_x + 13.5f * s, pin_y - 7.5f * s, dist_buf, sh);
  sh.color = ui::rgba(255, 255, 255, 248);
  l.text(pin_x + 12.2f * s, pin_y - 8.8f * s, dist_buf, sh);
}

void draw_world_map_cursor_and_card(ui::List& l, float sx, float sy, float r, float fw, float fh, float s, bool snapped,
                                    std::string_view title, std::string_view subtitle, std::string_view detail) {
  if (!snapped) {
    // Sleek minimal crosshair reticle when roaming freely over the map (no chunky square box).
    const float inner = 6.0f * s;
    const float outer = 16.0f * s;
    const uint32_t dark = ui::rgba(10, 14, 20, 200);
    const uint32_t bright = ui::rgba(255, 255, 255, 242);
    const auto tick = [&](float x0, float y0, float x1, float y1) {
      l.line(x0, y0, x1, y1, 3.6f * s, dark);
      l.line(x0, y0, x1, y1, 1.8f * s, bright);
    };
    tick(sx - outer, sy, sx - inner, sy);
    tick(sx + inner, sy, sx + outer, sy);
    tick(sx, sy - outer, sx, sy - inner);
    tick(sx, sy + inner, sx, sy + outer);
    l.circle(sx, sy, 2.2f * s, dark);
    l.circle(sx, sy, 1.4f * s, bright);
    return;
  }

  // Subtle focus ring under the enlarged snapped pin (matching retail's clean pin pop, no white box).
  const float ring_r = std::clamp(r * 0.72f, 16.0f * s, 28.0f * s);
  l.circle(sx, sy, ring_r + 2.0f * s, ui::rgba(10, 14, 20, 95));
  l.circle(sx, sy, ring_r, ui::rgba(255, 255, 255, 42));

  if (title.empty()) return;
  const std::string header = shift::core::upper_ascii(title);
  ui::TextStyle hst{};
  hst.font = ui::Font::kE;
  hst.size = 15.5f * s;
  hst.color = ui::rgba(255, 255, 255, 255);
  hst.keep_case = true;
  ui::TextStyle sst = hst;
  sst.size = 13.5f * s;
  sst.color = ui::rgba(232, 236, 242, 245);
  ui::TextStyle dst = hst;
  dst.size = 13.0f * s;
  dst.color = ui::rgba(198, 206, 218, 240);

  const float pad_x = 12.0f * s;
  const float head_h = 28.0f * s;
  const bool has_sub = !subtitle.empty();
  const bool has_det = !detail.empty();
  const float body_h = (has_sub && has_det) ? (48.0f * s) : ((has_sub || has_det) ? (28.0f * s) : 0.0f);
  float w = std::max(176.0f * s, ui::List::measure(header, hst) + 2.0f * pad_x);
  if (has_sub) w = std::max(w, ui::List::measure(subtitle, sst) + 2.0f * pad_x);
  if (has_det) w = std::max(w, ui::List::measure(detail, dst) + 2.0f * pad_x);
  w = std::min(w, fw - 32.0f * s);

  const float total_h = head_h + body_h;
  const float x0 = std::clamp(sx - 0.5f * w, 16.0f * s, fw - 16.0f * s - w);
  float y0 = sy - ring_r - total_h - 14.0f * s;
  if (y0 < 58.0f * s) y0 = std::min(fh - 72.0f * s - total_h, sy + ring_r + 14.0f * s);

  // Retail 2-band dark tooltip card: deep charcoal header + translucent slate body.
  l.rect(x0, y0, x0 + w, y0 + head_h, ui::rgba(16, 20, 26, 236));
  l.text(x0 + pad_x, y0 + 6.0f * s, header, hst);
  if (body_h > 0.0f) {
    l.rect(x0, y0 + head_h, x0 + w, y0 + total_h, ui::rgba(36, 42, 50, 218));
    l.rect(x0, y0 + head_h, x0 + w, y0 + head_h + 1.0f * s, ui::rgba(255, 255, 255, 28));
    float ty = y0 + head_h + 6.5f * s;
    if (has_sub) {
      l.text(x0 + pad_x, ty, subtitle, sst);
      ty += 20.0f * s;
    }
    if (has_det) {
      l.text(x0 + pad_x, ty, detail, dst);
    }
  }
}

void draw_minimap_player_chevron(ui::List& l, float cx, float cy, float r) {
  const uint32_t dark = ui::rgba(10, 16, 26, 210);
  const uint32_t white = ui::rgba(255, 255, 255, 255);
  for (int i = 0; i < 6; ++i) {
    const float t = float(i) / 5.0f;
    const float y_tip = cy - r * (0.80f - 0.14f * t);
    const float y_base = cy + r * (0.56f - 0.18f * t);
    const float w = r * (1.02f * (1.0f - 0.68f * t));
    l.line(cx, y_tip, cx - w, y_base, std::max(2.0f, r * (i == 0 ? 0.30f : 0.22f)), (i == 0) ? dark : white);
    l.line(cx, y_tip, cx + w, y_base, std::max(2.0f, r * (i == 0 ? 0.30f : 0.22f)), (i == 0) ? dark : white);
  }
}

std::string substitute_activity_car_token(std::string_view text, std::string_view car_name) {
  std::string out(text);
  if (car_name.empty()) return out;
  for (const std::string_view tok : {"{1}", "{0}"}) {
    for (size_t p = out.find(tok); p != std::string::npos; p = out.find(tok, p + car_name.size())) {
      out.replace(p, tok.size(), car_name);
    }
  }
  return out;
}

std::string_view map_poi_card_subtitle(uint8_t kind, uint8_t career_style) {
  switch (kind) {
    case 0u:
      return "Destination Progress";
    case 1u:
      return "Speed Trap";
    case 2u:
      return "Barn Find";
    case 3u:
    case 4u:
      return "Bonus Board";
    case 5u:
      return "Bucket List Challenge";
    case 6u:
      return "Horizon Festival";
    case 7u:
      return "Speed Zone";
    case 8u:
      return (career_style == 5u) ? "Showcase Event" : "Championship Event";
    default:
      return {};
  }
}

void draw_skill_tree_panel_backers(ui::List& l, float ox, float oy, float s, const std::array<float, 4>& grid_rect,
                                   float desc_title_cy, float prog_title_cy, float right_x1) {
  auto sx = [&](float x) { return ox + x * s; };
  auto sy = [&](float y) { return oy + y * s; };
  const float pad = 13.0f;
  const float gx0 = grid_rect[0] - pad;
  const float gy0 = grid_rect[1] - pad;
  const float gx1 = grid_rect[2] + pad;
  const float gy1 = grid_rect[3] + pad;
  // Retail light-grey translucent backing strictly behind the 5x5 perk grid.
  l.rect(sx(gx0), sy(gy0), sx(gx1), sy(gy1), ui::rgba(146, 150, 156, 198));

  const float rx0 = gx1 + 6.0f;
  const float rx1 = std::max(rx0 + 420.0f, right_x1);
  const float hdr_h = 56.0f;
  const float dh0 = std::min(gy0, desc_title_cy - 0.5f * hdr_h);
  const float dh1 = dh0 + hdr_h;
  const float ph0 = prog_title_cy - 0.5f * hdr_h;
  const float ph1 = ph0 + hdr_h;

  // Description header band + dark translucent body.
  l.rect(sx(rx0), sy(dh0), sx(rx1), sy(dh1), ui::rgba(22, 26, 34, 232));
  l.rect(sx(rx0), sy(dh1), sx(rx1), sy(ph0 - 4.0f), ui::rgba(10, 14, 20, 186));
  l.rect(sx(rx0), sy(dh1), sx(rx1), sy(dh1 + 1.0f), ui::rgba(255, 255, 255, 24));

  // Progress header band + dark translucent body + subtle vertical split between Skill Points & Perks.
  l.rect(sx(rx0), sy(ph0), sx(rx1), sy(ph1), ui::rgba(22, 26, 34, 232));
  l.rect(sx(rx0), sy(ph1), sx(rx1), sy(gy1), ui::rgba(10, 14, 20, 186));
  l.rect(sx(rx0), sy(ph1), sx(rx1), sy(ph1 + 1.0f), ui::rgba(255, 255, 255, 24));
  const float split_x = rx0 + 0.50f * (rx1 - rx0);
  l.rect(sx(split_x), sy(ph1 + 12.0f), sx(split_x + 1.0f), sy(gy1 - 12.0f), ui::rgba(255, 255, 255, 28));
}

std::string_view compact_race_driver_name(std::string_view full_name) {
  while (!full_name.empty() && full_name.back() == ' ') full_name.remove_suffix(1u);
  const size_t sp = full_name.rfind(' ');
  if (sp != std::string_view::npos && sp + 1u < full_name.size()) return full_name.substr(sp + 1u);
  return full_name;
}

}  // namespace carview::ui4hud
