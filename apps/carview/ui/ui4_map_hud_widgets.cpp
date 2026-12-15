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
                                    std::string_view title, std::string_view subtitle, std::string_view detail,
                                    float card_alpha) {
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

  const float a = std::clamp(card_alpha, 0.0f, 1.0f);
  if (title.empty() || a <= 0.01f) return;
  const std::string header = shift::core::upper_ascii(title);
  ui::TextStyle hst{};
  hst.font = ui::Font::kE;
  hst.size = 15.5f * s;
  hst.color = ui::fade(ui::rgba(255, 255, 255, 255), a);
  hst.keep_case = true;
  ui::TextStyle sst = hst;
  sst.size = 13.5f * s;
  sst.color = ui::fade(ui::rgba(232, 236, 242, 245), a);
  ui::TextStyle dst = hst;
  dst.size = 13.0f * s;
  dst.color = ui::fade(ui::rgba(198, 206, 218, 240), a);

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
  l.rect(x0, y0, x0 + w, y0 + head_h, ui::fade(ui::rgba(16, 20, 26, 236), a));
  l.text(x0 + pad_x, y0 + 6.0f * s, header, hst);
  if (body_h > 0.0f) {
    l.rect(x0, y0 + head_h, x0 + w, y0 + total_h, ui::fade(ui::rgba(36, 42, 50, 218), a));
    l.rect(x0, y0 + head_h, x0 + w, y0 + head_h + 1.0f * s, ui::fade(ui::rgba(255, 255, 255, 28), a));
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

namespace {

float sdf_segment(float px, float py, float ax, float ay, float bx, float by) {
  const float vx = bx - ax, vy = by - ay;
  const float wx = px - ax, wy = py - ay;
  const float len2 = vx * vx + vy * vy;
  const float t = (len2 > 1e-6f) ? std::clamp((wx * vx + wy * vy) / len2, 0.0f, 1.0f) : 0.0f;
  return std::hypot(px - (ax + t * vx), py - (ay + t * vy));
}

bool point_in_tri(float px, float py, float ax, float ay, float bx, float by, float cx, float cy) {
  const float c1 = (bx - ax) * (py - ay) - (by - ay) * (px - ax);
  const float c2 = (cx - bx) * (py - by) - (cy - by) * (px - bx);
  const float c3 = (ax - cx) * (py - cy) - (ay - cy) * (px - cx);
  return (c1 >= 0.0f && c2 >= 0.0f && c3 >= 0.0f) || (c1 <= 0.0f && c2 <= 0.0f && c3 <= 0.0f);
}

bool get_minimap_chevron_uv(std::array<float, 4>& uv) {
  if (ui::atlas_find("ui.minimap_player_chevron", uv)) return true;
  constexpr uint32_t kS = 64u;
  std::vector<uint8_t> px(size_t(kS) * size_t(kS) * 4u, 0u);
  // Crisp upward-pointing solid navigation chevron with notched base in normalized [-1, 1] coords.
  constexpr float tip_x = 0.0f, tip_y = -0.76f;
  constexpr float left_x = -0.68f, left_y = 0.68f;
  constexpr float right_x = 0.68f, right_y = 0.68f;
  constexpr float notch_x = 0.0f, notch_y = 0.28f;
  constexpr float kOutline = 0.14f;
  constexpr float kAa = 0.045f;
  for (uint32_t y = 0; y < kS; ++y) {
    const float ny = ((float(y) + 0.5f) / float(kS)) * 2.0f - 1.0f;
    for (uint32_t x = 0; x < kS; ++x) {
      const float nx = ((float(x) + 0.5f) / float(kS)) * 2.0f - 1.0f;
      const bool inside = point_in_tri(nx, ny, tip_x, tip_y, left_x, left_y, notch_x, notch_y) ||
                          point_in_tri(nx, ny, tip_x, tip_y, notch_x, notch_y, right_x, right_y);
      const float d_edge = std::min({
          sdf_segment(nx, ny, tip_x, tip_y, left_x, left_y),
          sdf_segment(nx, ny, left_x, left_y, notch_x, notch_y),
          sdf_segment(nx, ny, notch_x, notch_y, right_x, right_y),
          sdf_segment(nx, ny, right_x, right_y, tip_x, tip_y),
      });
      const float sd = inside ? -d_edge : d_edge;
      const float outer_a = std::clamp((kOutline - sd) / kAa + 0.5f, 0.0f, 1.0f);
      const float fill_t = std::clamp((-sd) / kAa + 0.5f, 0.0f, 1.0f);
      const uint8_t rgb = uint8_t(std::lround(14.0f + fill_t * 241.0f));
      const uint8_t a = uint8_t(std::lround(outer_a * (220.0f + fill_t * 35.0f)));
      const size_t off = (size_t(y) * size_t(kS) + size_t(x)) * 4u;
      px[off + 0u] = rgb;
      px[off + 1u] = rgb;
      px[off + 2u] = rgb;
      px[off + 3u] = a;
    }
  }
  return ui::atlas_image("ui.minimap_player_chevron", kS, kS, px, uv, /*transient=*/false);
}

void replace_all_tokens(std::string& s, std::string_view token, std::string_view value) {
  if (token.empty() || value.empty()) return;
  for (size_t p = s.find(token); p != std::string::npos; p = s.find(token, p + value.size())) {
    s.replace(p, token.size(), value);
  }
}

}  // namespace

void draw_minimap_player_chevron(ui::List& l, float cx, float cy, float r) {
  std::array<float, 4> uv{};
  if (get_minimap_chevron_uv(uv)) {
    const float hr = r * 0.92f;
    l.image(cx - hr, cy - hr, cx + hr, cy + hr, uv, ui::rgba(255, 255, 255, 255));
    return;
  }
  const uint32_t dark = ui::rgba(10, 16, 26, 225);
  const uint32_t white = ui::rgba(255, 255, 255, 255);
  l.line(cx, cy - r * 0.72f, cx - r * 0.65f, cy + r * 0.58f, std::max(2.5f, r * 0.26f), dark);
  l.line(cx, cy - r * 0.72f, cx + r * 0.65f, cy + r * 0.58f, std::max(2.5f, r * 0.26f), dark);
  l.line(cx, cy - r * 0.72f, cx - r * 0.65f, cy + r * 0.58f, std::max(1.8f, r * 0.18f), white);
  l.line(cx, cy - r * 0.72f, cx + r * 0.65f, cy + r * 0.58f, std::max(1.8f, r * 0.18f), white);
}

std::string format_bucket_list_target(uint8_t objective_kind, double target_value, double time_limit_s,
                                      bool metric_units) {
  char buf[48]{};
  switch (objective_kind) {
    case 0u: {  // kSpeed (target_value in MPH)
      const double val = metric_units ? (target_value * 1.609344) : target_value;
      std::snprintf(buf, sizeof(buf), "%.0f %s", std::max(1.0, std::round(val)), metric_units ? "KM/H" : "MPH");
      return buf;
    }
    case 2u: {  // kTimeToDestination
      const int sec = std::max(1, int(std::lround(time_limit_s > 0.0 ? time_limit_s : target_value)));
      std::snprintf(buf, sizeof(buf), "%d:%02d", sec / 60, sec % 60);
      return buf;
    }
    default: {  // kSkillScore / kDrift / kNearMiss
      const int64_t n = std::max<int64_t>(1, int64_t(std::llround(target_value)));
      std::string raw = std::to_string(n);
      std::string grouped;
      for (size_t i = 0; i < raw.size(); ++i) {
        if (i > 0u && ((raw.size() - i) % 3u) == 0u) grouped.push_back(',');
        grouped.push_back(raw[i]);
      }
      return grouped;
    }
  }
}

std::string substitute_activity_car_token(std::string_view text, std::string_view car_name,
                                          std::string_view target_text) {
  std::string out(text);
  const bool has_1 = (out.find("{1}") != std::string::npos);
  if (has_1) {
    replace_all_tokens(out, "{1}", car_name);
    if (!target_text.empty()) replace_all_tokens(out, "{0}", target_text);
  } else {
    replace_all_tokens(out, "{0}", car_name);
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
