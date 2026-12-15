// Shared title-agnostic 3D-to-2D overhead driver nameplates and world activity markers.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "game_hud_internal.h"

namespace carview {
namespace {

inline float smoothstep01(float t) {
  const float x = std::clamp(t, 0.0f, 1.0f);
  return x * x * (3.0f - 2.0f * x);
}

inline bool boxes_overlap(float ax0, float ay0, float ax1, float ay1, float bx0, float by0, float bx1, float by1,
                          float pad_x, float pad_y) {
  return (ax0 - pad_x < bx1) && (ax1 + pad_x > bx0) && (ay0 - pad_y < by1) && (ay1 + pad_y > by0);
}

void draw_hexagon_outline(ui::List& l, float cx, float cy, float r, float thickness, uint32_t col) {
  constexpr float kPi = 3.14159265f;
  float vx[6], vy[6];
  for (int i = 0; i < 6; ++i) {
    const float a = -0.5f * kPi + float(i) * (kPi / 3.0f);
    vx[i] = cx + r * std::cos(a);
    vy[i] = cy + r * std::sin(a);
  }
  for (int i = 0; i < 6; ++i) {
    const int j = (i + 1) % 6;
    l.line(vx[i], vy[i], vx[j], vy[j], thickness, col);
  }
}

void compute_world_marker_layout(const WorldMarkerHud* wm, const hud_detail::Layout& g, WorldMarkerLayout& out) {
  out = {};
  if (!wm || !wm->visible) return;
  const float s = g.s;
  float scale = 1.0f;
  float alpha = 1.0f;
  if (!wm->in_range) {
    const double d = std::max(0.0, wm->distance_m);
    if (d > 380.0) return;
    scale = 1.0f - 0.20f * smoothstep01(float((d - 35.0) / 245.0));
    if (d > 160.0) alpha = 1.0f - smoothstep01(float((d - 160.0) / 220.0));
    if (alpha <= 0.03f) return;
  }

  const float mx = wm->in_range ? std::clamp(wm->screen_x, g.L(120), g.w - g.L(300)) : wm->screen_x;
  const float my = wm->in_range ? std::clamp(wm->screen_y, g.T(105), g.h - g.T(175)) : wm->screen_y;
  if (mx < -90.0f * s || mx > g.w + 90.0f * s || my < -70.0f * s || my > g.h + 70.0f * s) return;

  const float hex_r = (wm->in_range ? 18.0f : 14.0f) * s * scale;
  const float tx = mx + hex_r + 9.0f * s * scale;
  ui::TextStyle ts = hud_detail::font(ui::Font::kE, (wm->in_range ? 25.0f : 18.5f) * s * scale, ui4::kWhite);
  hud_detail::fit(wm->title, ts, g.L(360) * scale, 12.0f * s * scale);
  const float tw = ui::List::measure(wm->title, ts);

  float bottom_y = my + std::max(hex_r + 6.0f * s * scale, 0.5f * ts.size + 4.0f * s * scale);
  float right_x = tx + tw + 6.0f * s * scale;
  if (wm->in_range) {
    const std::string ptxt =
        wm->prompt.empty() ? hud_detail::str("Activities", "IDS_EnterNow", "ENTER NOW") : wm->prompt;
    const ui::TextStyle ps = hud_detail::font(ui::Font::kE, 15.0f * s, ui4::kWhite);
    const float pw = ui::List::measure(ptxt, ps);
    const float strip_w = pw + 44.0f * s;
    const float sx0 = std::max(tx + 6.0f * s, tx + tw - strip_w + 4.0f * s);
    right_x = std::max(right_x, sx0 + strip_w);
    bottom_y = std::max(bottom_y, my + 0.48f * ts.size + 29.0f * s);
  } else if (wm->distance_m > 0.0) {
    bottom_y = std::max(bottom_y, my + 0.48f * ts.size + 20.0f * s * scale);
  }

  out.visible = true;
  out.anchor_x = mx;
  out.anchor_y = my;
  out.scale = scale;
  out.alpha = alpha;
  out.x0 = mx - hex_r - 3.0f * s * scale;
  out.y0 = my - std::max(hex_r, 0.58f * ts.size) - 3.0f * s * scale;
  out.x1 = right_x;
  out.y1 = bottom_y;
}

void parse_tag_badge_prefix(const NameTagHud& t, ResolvedNameTag& out) {
  if (t.name.size() >= 6 && t.name.front() == '[') {
    const size_t close = t.name.find(']');
    if (close != std::string::npos && close > 2) {
      const std::string inside = t.name.substr(1, close - 1);
      const size_t sp = inside.find(' ');
      if (sp != std::string::npos && sp > 0 && sp + 1 < inside.size()) {
        size_t rest_pos = close + 1;
        while (rest_pos < t.name.size() && t.name[rest_pos] == ' ') ++rest_pos;
        const std::string drv = t.name.substr(rest_pos);
        if (!drv.empty()) {
          out.has_badge = true;
          out.car_class = inside.substr(0, sp);
          out.pi_text = inside.substr(sp + 1);
          out.driver = drv;
        }
      }
    }
  }
  if (!out.has_badge && !t.car_class.empty() && t.pi > 0) {
    out.has_badge = true;
    out.car_class = t.car_class;
    out.pi_text = std::to_string(t.pi);
  }
}

bool get_nametag_notch_uv(std::array<float, 4>& uv) {
  if (ui::atlas_find("ui.nametag_notch", uv)) return true;
  constexpr uint32_t kW = 32, kH = 16;
  std::vector<uint8_t> px(size_t(kW) * kH * 4, 255);
  for (uint32_t y = 0; y < kH; ++y) {
    const float fy = (float(y) + 0.5f) / float(kH);
    const float half = 0.5f * float(kW) * (1.0f - fy);
    const float cx = 0.5f * float(kW);
    for (uint32_t x = 0; x < kW; ++x) {
      const float dx = std::fabs((float(x) + 0.5f) - cx);
      const float cov = std::clamp(half - dx + 0.5f, 0.0f, 1.0f);
      px[(size_t(y) * kW + x) * 4 + 3] = uint8_t(std::lround(cov * 255.0f));
    }
  }
  return ui::atlas_image("ui.nametag_notch", kW, kH, px, uv);
}

void draw_world_marker_overlay(ui::List& l, const WorldMarkerHud& wm, const WorldMarkerLayout& wm_layout,
                               const hud_detail::Layout& g, bool metric_units) {
  const float s = g.s;
  const float sc = wm_layout.scale;
  const float a = std::clamp(wm_layout.alpha, 0.0f, 1.0f);
  const float mx = wm_layout.anchor_x;
  const float my = wm_layout.anchor_y;
  const float hex_r = (wm.in_range ? 18.0f : 14.0f) * s * sc;
  const uint32_t rim_col =
      wm.in_range ? (wm.eligible ? ui4::kPink : ui::rgba(148, 152, 162)) : (wm.is_festival ? ui4::kAmber : ui4::kPink);

  l.circle(mx + 1.2f * s, my + 1.8f * s, hex_r + 1.5f * s * sc, ui::fade(ui::rgba(0, 0, 0, 145), a));
  l.circle(mx, my, hex_r - 1.5f * s * sc, ui::fade(ui::rgba(16, 18, 24, 220), a));
  draw_hexagon_outline(l, mx, my, hex_r, 2.4f * s * sc, ui::fade(ui4::kWhite, a));
  draw_hexagon_outline(l, mx, my, hex_r - 2.6f * s * sc, 1.3f * s * sc, ui::fade(rim_col, a));
  const float chev_y = my + hex_r + 2.0f * s * sc;
  l.line(mx - 4.5f * s * sc, chev_y, mx, chev_y + 4.2f * s * sc, 1.8f * s * sc, ui::fade(rim_col, a));
  l.line(mx + 4.5f * s * sc, chev_y, mx, chev_y + 4.2f * s * sc, 1.8f * s * sc, ui::fade(rim_col, a));
  l.text(mx, my - (wm.in_range ? 8.5f : 6.8f) * s * sc, wm.is_festival ? "H" : "!",
         hud_detail::font(ui::Font::kE, (wm.in_range ? 16.5f : 13.0f) * s * sc, ui::fade(ui4::kWhite, a),
                          ui::Align::kCenter));

  const float tx = mx + hex_r + 9.0f * s * sc;
  hud_detail::Turn t(l, tx + 96.0f * s * sc, my, ui4::kTiltRad * 0.40f);
  ui::TextStyle ts = hud_detail::font(ui::Font::kE, (wm.in_range ? 25.0f : 18.5f) * s * sc, ui::fade(ui4::kWhite, a));
  hud_detail::fit(wm.title, ts, g.L(360) * sc, 12.0f * s * sc);
  const float tw = ui::List::measure(wm.title, ts);
  ui::TextStyle sh = ts;
  sh.color = ui::fade(ui::rgba(0, 0, 0, 195), a);
  l.text(tx + 1.8f * s, my - 0.55f * ts.size + 1.8f * s, wm.title, sh);
  l.text(tx, my - 0.55f * ts.size, wm.title, ts);

  if (wm.in_range) {
    const std::string ptxt = wm.prompt.empty() ? hud_detail::str("Activities", "IDS_EnterNow", "ENTER NOW") : wm.prompt;
    ui::TextStyle ps = hud_detail::font(ui::Font::kE, 15.0f * s, ui4::kWhite);
    const float pw = ui::List::measure(ptxt, ps);
    const float strip_w = pw + 44.0f * s;
    const float sx0 = std::max(tx + 6.0f * s, tx + tw - strip_w + 4.0f * s);
    const float sy0 = my + 0.44f * ts.size + 3.0f * s;
    const float sy1 = sy0 + 25.0f * s;
    ui4::brush(l, sx0 - 4.0f * s, sy0, sx0 + strip_w, sy1, wm.eligible ? ui4::kPink : ui::rgba(110, 110, 118, 230));
    l.text(sx0 + 8.0f * s, 0.5f * (sy0 + sy1 - ps.size), ptxt, ps);
    ui4::button_glyph(l, sx0 + pw + 25.0f * s, 0.5f * (sy0 + sy1), 9.5f * s, "ACTIVATE");
  } else if (wm.distance_m > 0.0) {
    const std::string db = format_distance_unit(wm.distance_m, metric_units);
    ui::TextStyle dts = hud_detail::font(ui::Font::kB, 11.2f * s * sc, ui::fade(ui4::kOffWhite, a));
    const float dw = ui::List::measure(db, dts);
    const float dy0 = my + 0.46f * ts.size + 2.5f * s * sc;
    const float dy1 = dy0 + 16.0f * s * sc;
    l.rect(tx - 2.0f * s * sc, dy0, tx + dw + 12.0f * s * sc, dy1, ui::fade(ui::rgba(14, 16, 22, 165), a));
    l.rect(tx - 2.0f * s * sc, dy0, tx + 1.0f * s * sc, dy1, ui::fade(rim_col, a));
    l.text(tx + 5.0f * s * sc, dy0 + 0.5f * (dy1 - dy0 - dts.size), db, dts);
  }
}

struct TagCandidate {
  ResolvedNameTag tag;
  double distance_m = -1.0;
  float pill_w = 0.0f;
  float pill_h = 0.0f;
};

struct LabelObstacle {
  float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
  bool is_marker = false;
};

bool hits_any_obstacle(const std::vector<LabelObstacle>& obstacles, float x0, float y0, float x1, float y1, float pad_x,
                       float pad_y, bool& hit_marker_only, float& min_obs_y0) {
  bool hit = false;
  bool hit_car = false;
  min_obs_y0 = y0;
  for (const auto& ob : obstacles) {
    if (boxes_overlap(x0, y0, x1, y1, ob.x0, ob.y0, ob.x1, ob.y1, pad_x, pad_y)) {
      hit = true;
      if (!ob.is_marker) hit_car = true;
      min_obs_y0 = std::min(min_obs_y0, ob.y0);
    }
  }
  hit_marker_only = hit && !hit_car;
  return hit;
}

void place_non_overlapping_tags(std::vector<TagCandidate>& cands, std::vector<LabelObstacle>& obstacles, float w,
                                float s, float margin_x, float top_limit, float bottom_limit,
                                std::vector<ResolvedNameTag>& out_tags) {
  const float pad_x = 5.0f * s;
  const float pad_y = 4.0f * s;
  out_tags.reserve(cands.size());
  for (auto& c : cands) {
    auto& tag = c.tag;
    bool marker_only = false;
    float min_obs_y0 = tag.y0;
    if (!hits_any_obstacle(obstacles, tag.x0, tag.y0, tag.x1, tag.y1, pad_x, pad_y, marker_only, min_obs_y0)) {
      if (tag.y0 >= top_limit) {
        obstacles.push_back({tag.x0, tag.y0, tag.x1, tag.y1, false});
        out_tags.push_back(std::move(tag));
      }
      continue;
    }

    const float max_up = (marker_only ? 2.4f : 1.35f) * c.pill_h;
    const float base_x0 = tag.x0, base_y0 = tag.y0, base_x1 = tag.x1, base_y1 = tag.y1;
    const float base_cx = 0.5f * (base_x0 + base_x1);
    float push_dir = 1.0f;
    for (const auto& ob : obstacles) {
      if (boxes_overlap(base_x0, base_y0, base_x1, base_y1, ob.x0, ob.y0, ob.x1, ob.y1, pad_x, pad_y)) {
        push_dir = (base_cx < 0.5f * (ob.x0 + ob.x1)) ? -1.0f : 1.0f;
        break;
      }
    }
    const float clear_up = std::max(0.0f, base_y1 - (min_obs_y0 - pad_y));
    const float max_lat = 14.0f * s;
    const std::array<std::pair<float, float>, 6> tries = {{
        {0.0f, -clear_up},
        {0.0f, -std::min(max_up, clear_up + c.pill_h * 0.55f)},
        {0.0f, -std::min(max_up, clear_up + c.pill_h * 1.15f)},
        {push_dir * max_lat, -std::min(max_up, clear_up)},
        {-push_dir * max_lat, -std::min(max_up, clear_up)},
        {push_dir * max_lat, 0.0f},
    }};
    for (const auto& [dx, dy] : tries) {
      if (-dy > max_up + 0.5f) continue;
      const float nx0 = base_x0 + dx, nx1 = base_x1 + dx;
      const float ny0 = base_y0 + dy, ny1 = base_y1 + dy;
      if (nx0 < margin_x || nx1 > w - margin_x || ny0 < top_limit || ny1 > bottom_limit) continue;
      bool tmp_mo = false;
      float tmp_y = 0.0f;
      if (!hits_any_obstacle(obstacles, nx0, ny0, nx1, ny1, pad_x, pad_y, tmp_mo, tmp_y)) {
        tag.x0 = nx0;
        tag.x1 = nx1;
        tag.y0 = ny0;
        tag.y1 = ny1;
        tag.alpha *= 0.88f;
        obstacles.push_back({tag.x0, tag.y0, tag.x1, tag.y1, false});
        out_tags.push_back(std::move(tag));
        break;
      }
    }
  }
}

}  // namespace

NameTagLod compute_name_tag_lod(double distance_m) {
  if (distance_m < 0.0) return {1.0f, 1.0f, true};
  const float scale = std::clamp(float(0.46 + 7.5 / (std::max(distance_m, 0.0) + 8.0)), kNameTagMinScale, 1.0f);
  if (distance_m <= kNameTagFullAlphaM) return {scale, 1.0f, true};
  if (distance_m >= kNameTagMaxM) return {scale, 0.0f, false};
  const float alpha =
      1.0f - smoothstep01(float((distance_m - kNameTagFullAlphaM) / (kNameTagMaxM - kNameTagFullAlphaM)));
  return {scale, alpha, alpha > 0.03f};
}

void layout_world_labels(const std::vector<NameTagHud>& tags, const WorldMarkerHud* world_marker, bool in_race, float w,
                         float h, std::vector<ResolvedNameTag>& out_tags, WorldMarkerLayout* out_marker) {
  out_tags.clear();
  const float s = h / 720.0f;
  const hud_detail::Layout g{w, h, s};

  WorldMarkerLayout wm_layout{};
  if (world_marker && !in_race) compute_world_marker_layout(world_marker, g, wm_layout);
  if (out_marker) *out_marker = wm_layout;
  if (tags.empty()) return;

  const float margin_x = 22.0f * s;
  const float top_limit = 22.0f * s;
  const float bottom_limit = h - 104.0f * s;

  std::vector<TagCandidate> cands;
  cands.reserve(tags.size());
  for (size_t i = 0; i < tags.size(); ++i) {
    const auto& t = tags[i];
    if (t.name.empty()) continue;
    if (t.screen_x < 28.0f * s || t.screen_x > w - 28.0f * s || t.screen_y < 26.0f * s || t.screen_y > bottom_limit)
      continue;
    const NameTagLod lod = compute_name_tag_lod(t.distance_m);
    if (!lod.visible && !t.leader) continue;
    if (!in_race && !t.leader && t.distance_m > 65.0) continue;

    TagCandidate c;
    c.distance_m = t.distance_m;
    c.tag.source_index = i;
    c.tag.orig_x = t.screen_x;
    c.tag.orig_y = t.screen_y;
    c.tag.scale = lod.scale;
    c.tag.alpha = lod.alpha;
    c.tag.leader = t.leader;
    c.tag.race_rank = t.race_rank;
    c.tag.driver = t.name;
    parse_tag_badge_prefix(t, c.tag);

    const float sc = lod.scale;
    const float pill_h = (t.race_rank > 0 ? 22.0f : kNameTagPillH) * s * sc;
    const float rank_w = (t.race_rank > 0) ? (20.0f * s * sc) : 0.0f;
    const std::string display_name =
        (c.tag.leader && t.race_rank <= 0) ? ("\xE2\x98\x85 " + c.tag.driver) : c.tag.driver;
    ui::TextStyle nts = hud_detail::font(ui::Font::kB, (t.race_rank > 0 ? 13.5f : kNameTagSize) * s * sc, ui4::kWhite);
    hud_detail::fit(display_name, nts, 180.0f * s * sc, 9.0f * s * sc);
    const float name_w = ui::List::measure(display_name, nts);
    const float pill_w = rank_w + name_w + (t.race_rank > 0 ? 14.0f : (kNameTagPadL + kNameTagPadR)) * s * sc;

    const float half_w = 0.5f * pill_w;
    const float cx = std::clamp(t.screen_x, margin_x + half_w, std::max(margin_x + half_w, w - margin_x - half_w));
    c.pill_w = pill_w;
    c.pill_h = pill_h;
    c.tag.badge_w = rank_w;
    c.tag.x0 = cx - half_w;
    c.tag.x1 = cx + half_w;
    c.tag.y1 = t.screen_y - (kNameTagNotchH + 1.0f) * s * sc;
    c.tag.y0 = c.tag.y1 - pill_h;
    cands.push_back(std::move(c));
  }

  std::sort(cands.begin(), cands.end(), [](const TagCandidate& a, const TagCandidate& b) {
    const bool ha = a.distance_m >= 0.0;
    const bool hb = b.distance_m >= 0.0;
    if (ha && hb) {
      if (std::fabs(a.distance_m - b.distance_m) > 1.5) return a.distance_m < b.distance_m;
    } else if (ha != hb) {
      return ha;
    } else if (std::fabs(a.tag.orig_y - b.tag.orig_y) > 1.0f) {
      return a.tag.orig_y > b.tag.orig_y;
    }
    if (a.tag.leader != b.tag.leader) return a.tag.leader;
    return a.tag.source_index < b.tag.source_index;
  });

  const bool has_rank_tags =
      in_race && std::any_of(cands.begin(), cands.end(), [](const TagCandidate& c) { return c.tag.race_rank > 0; });
  const size_t max_tags = has_rank_tags ? 7u : 3u;
  if (cands.size() > max_tags) cands.resize(max_tags);

  std::vector<LabelObstacle> obstacles;
  obstacles.reserve(cands.size() + 1u);
  if (wm_layout.visible) obstacles.push_back({wm_layout.x0, wm_layout.y0, wm_layout.x1, wm_layout.y1, true});
  place_non_overlapping_tags(cands, obstacles, w, s, margin_x, top_limit, bottom_limit, out_tags);
}

void render_world_labels_and_nameplates(ui::List& l, const std::vector<NameTagHud>& tags,
                                        const WorldMarkerHud* world_marker, bool in_race, float w, float h,
                                        bool metric_units) {
  const float s = h / 720.0f;
  const hud_detail::Layout g{w, h, s};
  std::vector<ResolvedNameTag> resolved;
  WorldMarkerLayout wm_layout{};
  layout_world_labels(tags, world_marker, in_race, w, h, resolved, &wm_layout);

  std::array<float, 4> notch_uv{};
  const bool have_notch = get_nametag_notch_uv(notch_uv);
  for (auto it = resolved.rbegin(); it != resolved.rend(); ++it) {
    const auto& b = *it;
    const float sc = b.scale;
    const float a = std::clamp(b.alpha, 0.0f, 1.0f);
    if (a <= 0.03f) continue;
    const float pill_h = b.y1 - b.y0;
    const float tip_x = std::clamp(b.orig_x, b.x0 + 8.0f * s * sc, b.x1 - 8.0f * s * sc);
    if (b.race_rank > 0 && b.badge_w > 1.0f) {
      const uint8_t a_hi = uint8_t(std::clamp(a * 246.0f, 0.0f, 255.0f));
      const uint8_t a_bg = uint8_t(std::clamp(a * 212.0f, 0.0f, 255.0f));
      l.shadow(b.x0, b.y0, b.x1, b.y1, ui::rgba(0, 0, 0, uint8_t(a * 95.0f)), 1.5f * s * sc, 5.0f * s * sc);
      l.rect(b.x0, b.y0, b.x0 + b.badge_w, b.y1, ui::rgba(246, 248, 252, a_hi), 1.5f * s * sc);
      l.rect(b.x0 + b.badge_w, b.y0, b.x1, b.y1, ui::rgba(26, 32, 42, a_bg), 1.5f * s * sc);
      ui::TextStyle rank_st =
          hud_detail::font(ui::Font::kE, 13.0f * s * sc, ui::rgba(18, 22, 28, a_hi), ui::Align::kCenter);
      l.text(b.x0 + 0.5f * b.badge_w, b.y0 + 0.5f * (pill_h - rank_st.size), std::to_string(b.race_rank), rank_st);
      ui::TextStyle name_st = hud_detail::font(ui::Font::kB, 13.5f * s * sc, ui::rgba(248, 250, 254, a_hi));
      hud_detail::fit(b.driver, name_st, 180.0f * s * sc, 9.0f * s * sc);
      l.text(b.x0 + b.badge_w + 7.0f * s * sc, b.y0 + 0.5f * (pill_h - name_st.size), b.driver, name_st);
      l.line(tip_x - 3.5f * s * sc, b.y1, tip_x, b.y1 + 4.5f * s * sc, 1.5f * s * sc, ui::rgba(230, 236, 244, a_hi));
      l.line(tip_x + 3.5f * s * sc, b.y1, tip_x, b.y1 + 4.5f * s * sc, 1.5f * s * sc, ui::rgba(230, 236, 244, a_hi));
      continue;
    }

    const uint32_t pill = ui::fade(kNameTagPill, a);
    ui4::pill(l, b.x0, b.y0, b.x1, b.y1, pill, ui4::PillKind::kHud01);
    const float nw = kNameTagNotchW * 0.5f * s * sc, nh = kNameTagNotchH * s * sc;
    if (have_notch) {
      l.image(tip_x - nw, b.y1, tip_x + nw, b.y1 + nh, notch_uv, pill);
    } else {
      l.line(tip_x - nw, b.y1, tip_x, b.y1 + nh, 1.5f * s * sc, pill);
      l.line(tip_x + nw, b.y1, tip_x, b.y1 + nh, 1.5f * s * sc, pill);
    }
    const std::string display_name = b.leader ? ("\xE2\x98\x85 " + b.driver) : b.driver;
    ui::TextStyle name_ts =
        hud_detail::font(ui::Font::kB, kNameTagSize * s * sc, ui::fade(b.leader ? ui4::kYellow : ui4::kWhite, a));
    hud_detail::fit(display_name, name_ts, 180.0f * s * sc, 10.0f * s * sc);
    const float tx = b.x0 + kNameTagPadL * s * sc;
    const float ty = b.y0 + 0.5f * (pill_h - name_ts.size);
    ui::TextStyle shadow_ts = name_ts;
    shadow_ts.color = ui::fade(ui::rgba(0, 0, 0, 190), a);
    l.text(tx + 1.0f * s, ty + 1.0f * s, display_name, shadow_ts);
    l.text(tx, ty, display_name, name_ts);
  }

  if (world_marker && wm_layout.visible && !in_race) {
    draw_world_marker_overlay(l, *world_marker, wm_layout, g, metric_units);
  }
}

}  // namespace carview
