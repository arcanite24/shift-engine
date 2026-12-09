#include "ui/ui4_gpu_bridge.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <utility>

#include "games/fh2/fh2_catalog.h"
#include "shift/core/string_utils.h"
#include "ui4_chrome.h"

namespace carview {
namespace {

using shift::core::lower_ascii;

constexpr double kFh2MapWest = -7000.0;
constexpr double kFh2MapWidth = 20000.0;
constexpr double kFh2MapNorth = 1000.0;
constexpr double kFh2MapHeight = 12000.0;

constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kHalfPi = 1.57079632679489661923f;
constexpr float kQuarterPi = 0.78539816339744830962f;

struct Fh2MapHubMeta {
  const char* key;
  const char* name;
  const char* region;
  const char* status;
  bool is_festival;
};

constexpr std::array<Fh2MapHubMeta, 6> kFh2MapHubs = {{
    {"sisteron", "Sisteron", "PROVENCE ALPS", "CHAMPIONSHIP HUB - 4 STAGES", false},
    {"saint_martin", "Saint-Martin", "FRENCH RIVIERA", "ROAD TRIP HUB - 4 STAGES", false},
    {"nice", "Nice", "COTE D'AZUR", "CHAMPIONSHIP HUB - 4 STAGES", false},
    {"castelletto", "Castelletto", "ITALIAN RIVIERA", "HORIZON FESTIVAL - 6 EVENTS", true},
    {"san_giovanni", "San Giovanni", "SAN GIOVANNI HILLS", "CHAMPIONSHIP HUB - 4 STAGES", false},
    {"montellino", "Montellino", "TUSCAN HILLS", "CHAMPIONSHIP HUB - 4 STAGES", false},
}};

constexpr std::array<std::pair<size_t, size_t>, 8> kFh2MapRoutes = {{
    {0, 1},
    {0, 2},
    {2, 3},
    {1, 3},
    {1, 4},
    {3, 4},
    {3, 5},
    {4, 5},
}};

struct MapViewport {
  float mx0 = 0.0f;
  float my0 = 0.0f;
  float mx1 = 0.0f;
  float my1 = 0.0f;
  float mv_w = 1.0f;
  float mv_h = 1.0f;
  float vis_u0 = 0.0f;
  float vis_u1 = 1.0f;
  float vis_v0 = 0.0f;
  float vis_v1 = 1.0f;
  float sc = 1.0f;
  float zoom = 1.0f;
  float pulse = 0.0f;

  std::array<float, 2> map_pt(float u, float v) const {
    const float nu = (u - vis_u0) / std::max(1e-4f, vis_u1 - vis_u0);
    const float nv = (v - vis_v0) / std::max(1e-4f, vis_v1 - vis_v0);
    return {mx0 + nu * mv_w, my0 + nv * mv_h};
  }

  bool in_map(const std::array<float, 2>& p, float margin) const {
    return p[0] >= mx0 + margin && p[0] <= mx1 - margin && p[1] >= my0 + margin && p[1] <= my1 - margin;
  }
};

bool clip_segment_to_rect(float& x0, float& y0, float& x1, float& y1, float rx0, float ry0, float rx1, float ry1) {
  const float dx = x1 - x0;
  const float dy = y1 - y0;
  float t0 = 0.0f;
  float t1 = 1.0f;
  auto clip = [&](float p, float q) -> bool {
    if (std::fabs(p) < 1e-6f) return q >= 0.0f;
    const float r = q / p;
    if (p < 0.0f) {
      if (r > t1) return false;
      if (r > t0) t0 = r;
    } else {
      if (r < t0) return false;
      if (r < t1) t1 = r;
    }
    return true;
  };
  if (!clip(-dx, x0 - rx0) || !clip(dx, rx1 - x0) || !clip(-dy, y0 - ry0) || !clip(dy, ry1 - y0)) {
    return false;
  }
  const float nx0 = x0 + t0 * dx;
  const float ny0 = y0 + t0 * dy;
  const float nx1 = x0 + t1 * dx;
  const float ny1 = y0 + t1 * dy;
  x0 = nx0;
  y0 = ny0;
  x1 = nx1;
  y1 = ny1;
  return true;
}

std::string format_grouped_credits(int64_t value) {
  const int64_t clamped = std::max<int64_t>(0, value);
  const std::string digits = std::to_string(clamped);
  std::string out;
  out.reserve(digits.size() + digits.size() / 3u);
  for (size_t i = 0; i < digits.size(); ++i) {
    if (i > 0 && ((digits.size() - i) % 3u) == 0u) out.push_back(',');
    out.push_back(digits[i]);
  }
  return out;
}

std::array<bool, 8> compute_gps_route_edges(const std::array<std::array<float, 2>, 6>& hub_uv, size_t active_idx,
                                            size_t selected_idx) {
  std::array<bool, 8> edges{};
  if (active_idx == selected_idx) return edges;

  std::array<float, 6> dist{};
  dist.fill(1e9f);
  std::array<int, 6> prev_node{};
  prev_node.fill(-1);
  std::array<int, 6> prev_edge{};
  prev_edge.fill(-1);
  std::array<bool, 6> visited{};
  dist[active_idx] = 0.0f;

  for (size_t step = 0; step < 6u; ++step) {
    int u = -1;
    for (size_t i = 0; i < 6u; ++i) {
      if (!visited[i] && (u < 0 || dist[i] < dist[size_t(u)])) u = int(i);
    }
    if (u < 0 || dist[size_t(u)] >= 1e8f) break;
    visited[size_t(u)] = true;
    for (size_t ei = 0; ei < kFh2MapRoutes.size(); ++ei) {
      const auto [a, b] = kFh2MapRoutes[ei];
      if (a != size_t(u) && b != size_t(u)) continue;
      const size_t v = (a == size_t(u)) ? b : a;
      const float w = std::hypot(hub_uv[a][0] - hub_uv[b][0], hub_uv[a][1] - hub_uv[b][1]);
      if (dist[size_t(u)] + w < dist[v]) {
        dist[v] = dist[size_t(u)] + w;
        prev_node[v] = u;
        prev_edge[v] = int(ei);
      }
    }
  }
  for (int cur = int(selected_idx); cur >= 0 && cur != int(active_idx); cur = prev_node[size_t(cur)]) {
    const int ei = prev_edge[size_t(cur)];
    if (ei < 0) break;
    edges[size_t(ei)] = true;
  }
  return edges;
}

void draw_fh2_map_routes_and_barns(ui::List& out_ui, const MapViewport& vp,
                                   const std::array<std::array<float, 2>, 6>& hub_uv,
                                   const std::array<bool, 8>& gps_edges, int filter_mode) {
  const float sc = vp.sc;
  if (filter_mode == 0 || filter_mode == 2) {
    static constexpr std::array<std::array<float, 2>, 2> kBarnFinds = {{{0.14f, 0.54f}, {0.67f, 0.26f}}};
    const float base_r = 24.0f * sc * std::sqrt(vp.zoom);
    for (const auto& bf : kBarnFinds) {
      const auto p = vp.map_pt(bf[0], bf[1]);
      if (!vp.in_map(p, 10.0f * sc)) continue;
      const float max_r = std::min(
          {p[0] - vp.mx0 - 4.0f * sc, vp.mx1 - p[0] - 4.0f * sc, p[1] - vp.my0 - 4.0f * sc, vp.my1 - p[1] - 4.0f * sc});
      const float r = std::min(base_r, max_r);
      if (r < 8.0f * sc) continue;
      out_ui.circle(p[0], p[1], r, ui::rgba(248, 162, 34, 44));
      out_ui.arc(p[0], p[1], r, 2.0f * sc, 0.0f, kTwoPi, ui::rgba(255, 196, 72, uint8_t(135 + 60 * vp.pulse)), false);
      if (r > 13.0f * sc) {
        out_ui.arc(p[0], p[1], r * 0.62f, 1.2f * sc, 0.0f, kTwoPi, ui::rgba(255, 214, 118, 95), false);
      }
      out_ui.circle(p[0], p[1], 5.5f * sc, ui::rgba(24, 18, 10, 215));
      out_ui.circle(p[0], p[1], 3.8f * sc, ui::rgba(255, 188, 52, 240));
    }
  }

  for (int pass = 0; pass < 2; ++pass) {
    for (size_t ei = 0; ei < kFh2MapRoutes.size(); ++ei) {
      const bool is_gps = gps_edges[ei];
      if ((pass == 0 && is_gps) || (pass == 1 && !is_gps)) continue;
      const auto [a, b] = kFh2MapRoutes[ei];
      const auto pa = vp.map_pt(hub_uv[a][0], hub_uv[a][1]);
      const auto pb = vp.map_pt(hub_uv[b][0], hub_uv[b][1]);
      float x0 = pa[0], y0 = pa[1], x1 = pb[0], y1 = pb[1];
      if (!clip_segment_to_rect(x0, y0, x1, y1, vp.mx0 + 2.0f * sc, vp.my0 + 2.0f * sc, vp.mx1 - 2.0f * sc,
                                vp.my1 - 2.0f * sc)) {
        continue;
      }
      if (is_gps) {
        out_ui.line(x0, y0, x1, y1, (8.0f + 1.5f * vp.pulse) * sc, ui::rgba(255, 38, 102, 132));
        out_ui.line(x0, y0, x1, y1, 3.4f * sc, ui::rgba(255, 76, 132, 252));
        out_ui.line(x0, y0, x1, y1, 1.2f * sc, ui::rgba(255, 224, 236, 225));
      } else {
        out_ui.line(x0, y0, x1, y1, 4.2f * sc, ui::rgba(68, 184, 255, 64));
        out_ui.line(x0, y0, x1, y1, 1.6f * sc, ui::rgba(148, 220, 255, 178));
      }
    }
  }
}

void draw_fh2_map_activities(ui::List& out_ui, const MapViewport& vp) {
  const float sc = vp.sc;
  static constexpr std::array<std::array<float, 2>, 4> kSpeedTraps = {{
      {0.29f, 0.29f},
      {0.24f, 0.46f},
      {0.49f, 0.58f},
      {0.73f, 0.49f},
  }};
  for (const auto& st : kSpeedTraps) {
    const auto p = vp.map_pt(st[0], st[1]);
    if (!vp.in_map(p, 14.0f * sc)) continue;
    const float outer_s = 8.4f * sc;
    const float inner_s = 6.6f * sc;
    out_ui.turn(p[0], p[1], kQuarterPi);
    out_ui.rect(p[0] - outer_s, p[1] - outer_s, p[0] + outer_s, p[1] + outer_s, ui::rgba(10, 16, 26, 225));
    out_ui.rect(p[0] - inner_s, p[1] - inner_s, p[0] + inner_s, p[1] + inner_s, ui::rgba(0, 212, 246, 245));
    out_ui.unturn();

    const float r = 10.0f * sc;
    const uint32_t rim = ui::rgba(186, 248, 255, 240);
    out_ui.line(p[0], p[1] - r, p[0] + r, p[1], 1.4f * sc, rim);
    out_ui.line(p[0] + r, p[1], p[0], p[1] + r, 1.4f * sc, rim);
    out_ui.line(p[0], p[1] + r, p[0] - r, p[1], 1.4f * sc, rim);
    out_ui.line(p[0] - r, p[1], p[0], p[1] - r, 1.4f * sc, rim);
    out_ui.line(p[0] - 3.2f * sc, p[1] + 2.2f * sc, p[0] + 0.6f * sc, p[1] - 3.0f * sc, 1.8f * sc,
                ui::rgba(12, 22, 34, 245));
    out_ui.line(p[0] + 0.6f * sc, p[1] - 3.0f * sc, p[0] + 3.2f * sc, p[1] + 2.2f * sc, 1.8f * sc,
                ui::rgba(12, 22, 34, 245));
  }

  static constexpr std::array<std::array<float, 2>, 3> kBucketLists = {{
      {0.12f, 0.22f},
      {0.24f, 0.66f},
      {0.86f, 0.24f},
  }};
  for (const auto& bl : kBucketLists) {
    const auto p = vp.map_pt(bl[0], bl[1]);
    if (!vp.in_map(p, 16.0f * sc)) continue;
    const float ray = 14.0f * sc;
    out_ui.line(p[0] - ray, p[1], p[0] + ray, p[1], 1.8f * sc, ui::rgba(255, 222, 92, 165));
    out_ui.line(p[0], p[1] - ray, p[0], p[1] + ray, 1.8f * sc, ui::rgba(255, 222, 92, 165));
    out_ui.circle(p[0], p[1], 13.5f * sc, ui::rgba(255, 198, 42, 54));
    out_ui.circle(p[0], p[1], 11.2f * sc, ui::rgba(18, 14, 8, 228));
    out_ui.circle(p[0], p[1], 9.4f * sc, ui::rgba(246, 186, 36, 250));
    out_ui.arc(p[0], p[1], 9.8f * sc, 1.3f * sc, 0.0f, kTwoPi, ui::rgba(255, 244, 176, 245), false);
    ui::TextStyle bl_st{};
    bl_st.font = ui::Font::kD;
    bl_st.size = 9.5f * sc;
    bl_st.align = ui::Align::kCenter;
    bl_st.color = ui::rgba(20, 14, 6, 255);
    out_ui.text(p[0], p[1] - 4.8f * sc, "BL", bl_st);
  }
}

void draw_fh2_map_hubs(ui::List& out_ui, const MapViewport& vp, const std::array<std::array<float, 2>, 6>& hub_uv,
                       size_t active_idx, size_t selected_idx) {
  const float sc = vp.sc;
  for (size_t i = 0; i < kFh2MapHubs.size(); ++i) {
    const auto& hub = kFh2MapHubs[i];
    const auto p = vp.map_pt(hub_uv[i][0], hub_uv[i][1]);
    if (!vp.in_map(p, 12.0f * sc)) continue;

    const bool is_active = (i == active_idx);
    const bool is_selected = (i == selected_idx);
    const float icon_r = (hub.is_festival ? 15.0f : 10.5f) * sc;

    if (is_active) {
      const float pulse_r = (21.0f + 6.5f * vp.pulse) * sc;
      out_ui.arc(p[0], p[1], pulse_r, 2.8f * sc, 0.0f, kTwoPi,
                 ui::rgba(255, 64, 112, uint8_t(125 + 95 * (1.0f - vp.pulse))), false);
      out_ui.circle(p[0], p[1], 18.0f * sc, ui::rgba(255, 72, 118, 68));
    }

    if (is_selected) {
      const float ret_r = icon_r + (9.5f + 2.2f * vp.pulse) * sc;
      out_ui.circle(p[0], p[1], ret_r + 3.0f * sc, ui::rgba(255, 214, 78, 42));
      out_ui.arc(p[0], p[1], ret_r + 3.0f * sc, 2.0f * sc, 0.0f, kTwoPi,
                 ui::rgba(255, 212, 68, uint8_t(165 + 70 * vp.pulse)), false);
      for (int q = 0; q < 4; ++q) {
        out_ui.arc(p[0], p[1], ret_r, 2.4f * sc, float(q) * kHalfPi + 0.22f, float(q + 1) * kHalfPi - 0.22f,
                   ui::rgba(255, 255, 255, 252), true);
      }
      const float t0 = ret_r - 2.0f * sc;
      const float t1 = ret_r + 6.5f * sc;
      const uint32_t tick_col = ui::rgba(255, 224, 112, 250);
      out_ui.line(p[0], p[1] - t0, p[0], p[1] - t1, 2.0f * sc, tick_col);
      out_ui.line(p[0], p[1] + t0, p[0], p[1] + t1, 2.0f * sc, tick_col);
      out_ui.line(p[0] - t0, p[1], p[0] - t1, p[1], 2.0f * sc, tick_col);
      out_ui.line(p[0] + t0, p[1], p[0] + t1, p[1], 2.0f * sc, tick_col);
    }

    if (hub.is_festival) {
      out_ui.circle(p[0], p[1], icon_r + 3.0f * sc, ui::rgba(14, 18, 26, 220));
      out_ui.circle(p[0], p[1], icon_r, ui::rgba(244, 58, 98, 252));
      out_ui.arc(p[0], p[1], icon_r - 1.5f * sc, 2.0f * sc, 0.0f, kTwoPi, ui::rgba(255, 214, 72, 248), false);
      ui::TextStyle hicon{};
      hicon.font = ui::Font::kE;
      hicon.size = 16.0f * sc;
      hicon.align = ui::Align::kCenter;
      hicon.color = ui::rgba(255, 255, 255, 255);
      out_ui.text(p[0], p[1] - 8.5f * sc, "H", hicon);
    } else {
      out_ui.circle(p[0], p[1], icon_r + 2.5f * sc, ui::rgba(10, 14, 22, 220));
      const uint32_t core_col = is_active     ? ui::rgba(255, 62, 108, 255)
                                : is_selected ? ui::rgba(255, 206, 62, 255)
                                              : ui::rgba(66, 190, 255, 245);
      out_ui.circle(p[0], p[1], icon_r, core_col);
      out_ui.circle(p[0], p[1], icon_r * 0.44f, ui::rgba(255, 255, 255, 252));
    }

    ui::TextStyle hst{};
    hst.font = (is_active || is_selected) ? ui::Font::kE : ui::Font::kB;
    hst.size = (is_selected ? 15.0f : (is_active ? 14.5f : 13.0f)) * sc;
    hst.align = ui::Align::kCenter;
    hst.color = (is_active || is_selected) ? ui::rgba(255, 255, 255, 255) : ui::rgba(226, 234, 244, 240);
    const float pw = std::max(64.0f * sc, ui::List::measure(hub.name, hst) + 18.0f * sc);
    const float ph = 22.0f * sc;
    const float py0 = p[1] + icon_r + (is_selected ? 11.0f : 5.0f) * sc;
    if (py0 + ph <= vp.my1 - 6.0f * sc && py0 >= vp.my0 + 4.0f * sc) {
      const float pill_cx = std::clamp(p[0], vp.mx0 + pw * 0.5f + 6.0f * sc, vp.mx1 - pw * 0.5f - 6.0f * sc);
      const uint32_t pill_bg = is_selected ? ui::rgba(26, 22, 16, 236)
                               : is_active ? ui::rgba(28, 16, 26, 230)
                                           : ui::rgba(12, 16, 24, 212);
      const uint32_t pill_br = is_selected ? ui::rgba(255, 214, 76, 250)
                               : is_active ? ui::rgba(255, 76, 122, 245)
                                           : ui::rgba(130, 152, 178, 130);
      out_ui.rect(pill_cx - pw * 0.5f, py0, pill_cx + pw * 0.5f, py0 + ph, pill_bg, 4.0f * sc);
      out_ui.frame(pill_cx - pw * 0.5f, py0, pill_cx + pw * 0.5f, py0 + ph, pill_br, (is_selected ? 1.6f : 1.2f) * sc,
                   4.0f * sc);
      out_ui.text(pill_cx, py0 + 4.0f * sc, hub.name, hst);
    }
  }
}

void draw_fh2_map_dest_card(ui::List& out_ui, const MapViewport& vp, const Fh2WorldMapState& state, size_t active_idx,
                            size_t selected_idx) {
  const float sc = vp.sc;
  const auto& sel_hub = kFh2MapHubs[selected_idx];
  const float card_w = std::min(275.0f * sc, std::max(180.0f * sc, vp.mv_w - 28.0f * sc));
  const float card_h = 112.0f * sc;
  const float card_x1 = vp.mx1 - 14.0f * sc;
  const float card_y1 = vp.my1 - 14.0f * sc;
  const float card_x0 = card_x1 - card_w;
  const float card_y0 = card_y1 - card_h;
  const bool at_current = (selected_idx == active_idx);

  out_ui.shadow(card_x0, card_y0, card_x1, card_y1, ui::rgba(0, 0, 0, 170), 6.0f * sc, 12.0f * sc);
  out_ui.rect(card_x0, card_y0, card_x1, card_y1, ui::rgba(11, 15, 24, 224), 6.0f * sc, ui::rgba(18, 24, 36, 236));
  out_ui.rect(card_x0 + 2.0f * sc, card_y0, card_x1 - 2.0f * sc, card_y0 + 3.0f * sc,
              at_current ? ui::rgba(255, 206, 72, 235) : ui::rgba(244, 58, 102, 245));
  out_ui.frame(card_x0, card_y0, card_x1, card_y1, ui::rgba(255, 255, 255, 72), 1.2f * sc, 6.0f * sc);

  const float tx = card_x0 + 13.0f * sc;
  ui::TextStyle name_st{};
  name_st.font = ui::Font::kE;
  name_st.size = 18.0f * sc;
  name_st.color = ui::rgba(255, 255, 255, 255);
  out_ui.text(tx, card_y0 + 11.0f * sc, sel_hub.name, name_st);

  ui::TextStyle reg_st{};
  reg_st.font = ui::Font::kD;
  reg_st.size = 11.5f * sc;
  reg_st.color = ui::rgba(255, 208, 86, 248);
  out_ui.text(tx, card_y0 + 34.0f * sc, sel_hub.region, reg_st);

  ui::TextStyle stat_st{};
  stat_st.font = ui::Font::kB;
  stat_st.size = 11.5f * sc;
  stat_st.color = ui::rgba(196, 212, 232, 235);
  out_ui.text(tx, card_y0 + 52.0f * sc, sel_hub.status, stat_st);

  const float cta_x0 = card_x0 + 11.0f * sc;
  const float cta_x1 = card_x1 - 11.0f * sc;
  const float cta_y1 = card_y1 - 10.0f * sc;
  const float cta_y0 = cta_y1 - 26.0f * sc;
  std::string cta_label;
  uint32_t cta_top = 0, cta_bot = 0, cta_border = 0, cta_text = ui::rgba(255, 255, 255, 255);
  if (at_current) {
    cta_label = "CURRENT LOCATION";
    cta_top = ui::rgba(32, 38, 52, 232);
    cta_bot = ui::rgba(24, 28, 40, 232);
    cta_border = ui::rgba(255, 210, 88, 175);
    cta_text = ui::rgba(255, 224, 132, 255);
  } else if (state.fast_travel_free) {
    cta_label = "[ENTER] FAST TRAVEL - FREE";
    cta_top = ui::rgba(232, 168, 28, 248);
    cta_bot = ui::rgba(192, 128, 16, 248);
    cta_border = ui::rgba(255, 240, 162, 248);
    cta_text = ui::rgba(18, 14, 8, 255);
  } else {
    cta_label = "[ENTER] FAST TRAVEL - " + format_grouped_credits(state.fast_travel_cost_cr) + " CR";
    cta_top = ui::rgba(236, 44, 96, 248);
    cta_bot = ui::rgba(188, 26, 72, 248);
    cta_border = ui::rgba(255, 204, 86, 238);
  }
  out_ui.rect(cta_x0, cta_y0, cta_x1, cta_y1, cta_top, 4.0f * sc, cta_bot);
  out_ui.frame(cta_x0, cta_y0, cta_x1, cta_y1, cta_border, 1.2f * sc, 4.0f * sc);

  ui::TextStyle cta_st{};
  cta_st.font = ui::Font::kD;
  cta_st.size = 11.5f * sc;
  cta_st.align = ui::Align::kCenter;
  cta_st.color = cta_text;
  out_ui.text(0.5f * (cta_x0 + cta_x1), cta_y0 + 7.0f * sc, cta_label, cta_st);
}

void draw_fh2_map_chrome(ui::List& out_ui, const Ui4AtlasSlot& logo_slot, const shift::ui::UiViewModel& vm,
                         size_t active_idx, float fw, float fh, float sc, float header_h, float footer_h) {
  float title_x = 28.0f * sc;
  if (logo_slot.valid) {
    const float lh = 38.0f * sc;
    const float lw = lh * ((logo_slot.h > 0u) ? (float(logo_slot.w) / float(logo_slot.h)) : 2.5f);
    out_ui.image(title_x, (header_h - lh) * 0.5f, title_x + lw, (header_h + lh) * 0.5f, logo_slot.uv,
                 ui::rgba(255, 255, 255, 255));
    title_x += lw + 18.0f * sc;
  }
  ui::TextStyle htitle{};
  htitle.font = ui::Font::kE;
  htitle.size = 24.0f * sc;
  htitle.color = ui::rgba(255, 255, 255, 255);
  out_ui.text(title_x, 19.0f * sc, "WORLD MAP  //  SOUTHERN EUROPE", htitle);

  const std::string badge = std::string("ACTIVE HUB: ") + kFh2MapHubs[active_idx].name;
  ui::TextStyle bst{};
  bst.font = ui::Font::kD;
  bst.size = 15.0f * sc;
  bst.align = ui::Align::kRight;
  bst.color = ui::rgba(255, 224, 150, 255);
  out_ui.text(fw - 28.0f * sc, 23.0f * sc, badge, bst);

  const float fy0 = fh - footer_h;
  out_ui.rect(0.0f, fy0, fw, fh, ui::rgba(12, 16, 24, 236));
  out_ui.rect(0.0f, fy0, fw, fy0 + 1.5f * sc, ui::rgba(255, 255, 255, 58));

  auto vm_str = [&](std::initializer_list<const char*> keys, const char* def) -> std::string {
    for (const char* k : keys) {
      if (auto it = vm.strings.find(k); it != vm.strings.end() && !it->second.empty()) return it->second;
    }
    return def;
  };
  const std::string stats_line = vm_str({"location", "track_name"}, kFh2MapHubs[active_idx].name) + "  |  " +
                                 vm_str({"car_name", "car"}, "HORIZON GARAGE") + "  |  " +
                                 vm_str({"credits_text", "credits"}, "0 CR");
  ui::TextStyle fst{};
  fst.font = ui::Font::kB;
  fst.size = 13.0f * sc;
  fst.color = ui::rgba(232, 238, 248, 245);
  out_ui.text(28.0f * sc, fy0 + 22.0f * sc, stats_line, fst);

  ui::TextStyle hint_st{};
  hint_st.font = ui::Font::kB;
  hint_st.size = 12.0f * sc;
  hint_st.align = ui::Align::kRight;
  hint_st.color = ui::rgba(168, 184, 204, 225);
  out_ui.text(fw - 28.0f * sc, fy0 + 22.5f * sc, "[LEFT/RIGHT] HUB  [+/-] ZOOM  [ENTER] FAST TRAVEL  [M] CLOSE",
              hint_st);
}

void draw_fh2_map_player_and_zoom(ui::List& out_ui, const MapViewport& vp,
                                  const std::array<std::array<float, 2>, 6>& hub_uv, size_t active_idx, float player_x,
                                  float player_z, int filter_mode) {
  const float sc = vp.sc;
  float pu = hub_uv[active_idx][0];
  float pv = hub_uv[active_idx][1];
  if (std::fabs(player_x) > 1e-2f || std::fabs(player_z) > 1e-2f) {
    (void)fh2_map_world_to_uv(double(player_x), double(player_z), pu, pv);
  }
  const auto pp = vp.map_pt(std::clamp(pu, 0.02f, 0.98f), std::clamp(pv, 0.02f, 0.98f));
  if (vp.in_map(pp, 10.0f * sc)) {
    out_ui.circle(pp[0], pp[1], (11.0f + 3.0f * vp.pulse) * sc, ui::rgba(255, 198, 42, 85));
    out_ui.circle(pp[0], pp[1], 7.0f * sc, ui::rgba(255, 212, 64, 242));
    out_ui.line(pp[0], pp[1] - 6.0f * sc, pp[0] - 4.5f * sc, pp[1] + 4.0f * sc, 2.2f * sc, ui::rgba(16, 20, 28, 255));
    out_ui.line(pp[0], pp[1] - 6.0f * sc, pp[0] + 4.5f * sc, pp[1] + 4.0f * sc, 2.2f * sc, ui::rgba(16, 20, 28, 255));
  }

  out_ui.frame(vp.mx0, vp.my0, vp.mx1, vp.my1, ui::rgba(255, 255, 255, 76), 1.5f * sc, 4.0f * sc);

  const char* filt_label = (filter_mode == 1) ? "HUBS & EVENTS" : (filter_mode == 2) ? "COLLECTIBLES" : "ALL";
  char zbuf[48];
  std::snprintf(zbuf, sizeof(zbuf), "%.1fx  |  %s", double(vp.zoom), filt_label);
  ui::TextStyle zst{};
  zst.font = ui::Font::kB;
  zst.size = 11.5f * sc;
  zst.color = ui::rgba(218, 228, 242, 235);
  const float zw = ui::List::measure(zbuf, zst) + 18.0f * sc;
  const float zh = 22.0f * sc;
  out_ui.rect(vp.mx0 + 12.0f * sc, vp.my0 + 12.0f * sc, vp.mx0 + 12.0f * sc + zw, vp.my0 + 12.0f * sc + zh,
              ui::rgba(11, 15, 24, 206), 4.0f * sc);
  out_ui.frame(vp.mx0 + 12.0f * sc, vp.my0 + 12.0f * sc, vp.mx0 + 12.0f * sc + zw, vp.my0 + 12.0f * sc + zh,
               ui::rgba(255, 255, 255, 52), 1.0f * sc, 4.0f * sc);
  out_ui.text(vp.mx0 + 21.0f * sc, vp.my0 + 17.0f * sc, zbuf, zst);
}

}  // namespace

bool fh2_map_world_to_uv(double wx, double wz, float& out_u, float& out_v) {
  if (!std::isfinite(wx) || !std::isfinite(wz)) return false;
  out_u = float((wx - kFh2MapWest) / kFh2MapWidth);
  out_v = float((kFh2MapNorth - wz) / kFh2MapHeight);
  return true;
}

bool fh2_map_uv_to_world(float u, float v, double& out_wx, double& out_wz) {
  if (!std::isfinite(u) || !std::isfinite(v)) return false;
  out_wx = kFh2MapWest + double(u) * kFh2MapWidth;
  out_wz = kFh2MapNorth - double(v) * kFh2MapHeight;
  return true;
}

const char* MultiGameUi4Host::fh2_map_hub_name(int idx) {
  constexpr int kCount = int(kFh2MapHubs.size());
  int norm = idx % kCount;
  if (norm < 0) norm += kCount;
  return kFh2MapHubs[size_t(norm)].name;
}

void MultiGameUi4Host::fh2_map_select_delta(int delta) {
  constexpr int kCount = int(kFh2MapHubs.size());
  int next = (fh2_map_state_.selected_hub_idx + delta) % kCount;
  if (next < 0) next += kCount;
  fh2_map_state_.selected_hub_idx = next;
}

void MultiGameUi4Host::fh2_map_zoom_delta(float dz) {
  fh2_map_state_.zoom = std::clamp(fh2_map_state_.zoom + dz, 1.0f, 2.6f);
}

void MultiGameUi4Host::fh2_map_pan_delta(float du, float dv) {
  fh2_map_state_.pan_u = std::clamp(fh2_map_state_.pan_u + du, -0.35f, 0.35f);
  fh2_map_state_.pan_v = std::clamp(fh2_map_state_.pan_v + dv, -0.35f, 0.35f);
}

bool MultiGameUi4Host::render_fh2_world_map(Renderer* renderer, Ui4GpuBridge& bridge, std::string_view active_hub,
                                            float player_x, float player_z, const shift::ui::UiViewModel& vm,
                                            uint32_t fb_w, uint32_t fb_h, ui::List& out_ui) {
  if (!vfs_ || ui4::suppress_retail_fallback("H_MAP")) return false;
  ui4::record_retail_fallback_draw("H_MAP");
  const Ui4AtlasSlot map_slot = bridge.resolve_horizon_sprite(renderer, *vfs_, "Map/background/low-0-0.xds", 1024u);
  if (!map_slot.valid) return false;
  const Ui4AtlasSlot logo_slot = bridge.resolve_horizon_sprite(renderer, *vfs_, "E3/LogoMedium.xds", 256u);

  const float fw = float(std::max<uint32_t>(1u, fb_w));
  const float fh = float(std::max<uint32_t>(1u, fb_h));
  const float sc = std::min(fw / 1280.0f, fh / 720.0f);
  const float header_h = 66.0f * sc;
  const float footer_h = 62.0f * sc;

  out_ui.fullscreen_backdrop(0.0f, 0.0f, fw, fh, ui::rgba(9, 13, 21, 232));
  out_ui.rect(0.0f, 0.0f, fw, header_h, ui::rgba(14, 19, 30, 238), 0.0f, ui::rgba(10, 14, 22, 210));
  out_ui.rect(0.0f, header_h - 2.5f * sc, fw, header_h, ui::rgba(244, 62, 98, 235));

  const float avail_w = std::max(64.0f, fw - 68.0f * sc);
  const float avail_h = std::max(64.0f, fh - header_h - footer_h - 36.0f * sc);
  const float map_aspect = (map_slot.h > 0u) ? (float(map_slot.w) / float(map_slot.h)) : 1.0f;
  float mv_w = avail_w;
  float mv_h = mv_w / std::max(0.25f, map_aspect);
  if (mv_h > avail_h) {
    mv_h = avail_h;
    mv_w = mv_h * map_aspect;
  }

  size_t active_idx = 3u;
  const std::string hub_lo = lower_ascii(active_hub);
  if (!hub_lo.empty()) {
    for (size_t i = 0; i < kFh2MapHubs.size(); ++i) {
      const std::string hname = lower_ascii(kFh2MapHubs[i].name);
      if (hub_lo.find(hname) != std::string::npos || hname.find(hub_lo) != std::string::npos) {
        active_idx = i;
        break;
      }
    }
  }

  int raw_sel = fh2_map_state_.selected_hub_idx % int(kFh2MapHubs.size());
  if (raw_sel < 0) raw_sel += int(kFh2MapHubs.size());
  const size_t selected_idx = size_t(raw_sel);

  const auto& cat = shift::games::fh2::Fh2Catalog::active_or_canonical();
  std::array<std::array<float, 2>, 6> hub_uv{};
  for (size_t i = 0; i < kFh2MapHubs.size(); ++i) {
    float hu = 0.5f, hv = 0.5f;
    if (const auto* h = cat.find_hub_by_key(kFh2MapHubs[i].key)) {
      (void)fh2_map_world_to_uv(h->position[0], h->position[2], hu, hv);
    }
    hub_uv[i] = {std::clamp(hu, 0.02f, 0.98f), std::clamp(hv, 0.02f, 0.98f)};
  }

  MapViewport vp{};
  vp.sc = sc;
  vp.zoom = std::clamp(fh2_map_state_.zoom, 1.0f, 2.6f);
  vp.pulse = 0.5f + 0.5f * std::sin(map_anim_time_ * 4.2f);
  vp.mv_w = mv_w;
  vp.mv_h = mv_h;
  vp.mx0 = 0.5f * (fw - mv_w);
  vp.my0 = header_h + 18.0f * sc + 0.5f * (avail_h - mv_h);
  vp.mx1 = vp.mx0 + mv_w;
  vp.my1 = vp.my0 + mv_h;

  const float half_u = 0.5f / vp.zoom;
  const float center_u =
      std::clamp(hub_uv[selected_idx][0] + std::clamp(fh2_map_state_.pan_u, -0.35f, 0.35f), half_u, 1.0f - half_u);
  const float center_v =
      std::clamp(hub_uv[selected_idx][1] + std::clamp(fh2_map_state_.pan_v, -0.35f, 0.35f), half_u, 1.0f - half_u);
  vp.vis_u0 = center_u - half_u;
  vp.vis_u1 = center_u + half_u;
  vp.vis_v0 = center_v - half_u;
  vp.vis_v1 = center_v + half_u;

  const std::array<float, 4> cropped_uv = {
      map_slot.uv[0] + vp.vis_u0 * (map_slot.uv[2] - map_slot.uv[0]),
      map_slot.uv[1] + vp.vis_v0 * (map_slot.uv[3] - map_slot.uv[1]),
      map_slot.uv[0] + vp.vis_u1 * (map_slot.uv[2] - map_slot.uv[0]),
      map_slot.uv[1] + vp.vis_v1 * (map_slot.uv[3] - map_slot.uv[1]),
  };
  out_ui.shadow(vp.mx0, vp.my0, vp.mx1, vp.my1, ui::rgba(0, 0, 0, 175), 6.0f * sc, 18.0f * sc);
  out_ui.image(vp.mx0, vp.my0, vp.mx1, vp.my1, cropped_uv, ui::rgba(255, 255, 255, 255), 4.0f * sc);

  const auto gps_edges = compute_gps_route_edges(hub_uv, active_idx, selected_idx);
  draw_fh2_map_routes_and_barns(out_ui, vp, hub_uv, gps_edges, fh2_map_state_.filter_mode);
  if (fh2_map_state_.filter_mode == 0 || fh2_map_state_.filter_mode == 2) draw_fh2_map_activities(out_ui, vp);
  draw_fh2_map_hubs(out_ui, vp, hub_uv, active_idx, selected_idx);

  draw_fh2_map_player_and_zoom(out_ui, vp, hub_uv, active_idx, player_x, player_z, fh2_map_state_.filter_mode);
  draw_fh2_map_dest_card(out_ui, vp, fh2_map_state_, active_idx, selected_idx);
  draw_fh2_map_chrome(out_ui, logo_slot, vm, active_idx, fw, fh, sc, header_h, footer_h);
  return true;
}

}  // namespace carview
