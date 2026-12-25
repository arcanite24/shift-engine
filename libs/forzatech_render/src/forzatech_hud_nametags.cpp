// Retail FH1 947_HUD car nametags: distressed dark brushed tape, downward caret, and leader star.
#include "forzatech_hud_nametags.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "forzatech_hud_retail.h"
#include "shift/core/string_utils.h"
#include "ui4_chrome.h"

namespace shift::forzatech_render {
namespace {

constexpr float kPi = 3.14159265f;

bool project_world_pt(const double vp[16], double wx, double wy, double wz, float w, float h, float& sx, float& sy) {
  const double cx = vp[0] * wx + vp[4] * wy + vp[8] * wz + vp[12];
  const double cy = vp[1] * wx + vp[5] * wy + vp[9] * wz + vp[13];
  const double cz = vp[2] * wx + vp[6] * wy + vp[10] * wz + vp[14];
  const double cw = vp[3] * wx + vp[7] * wy + vp[11] * wz + vp[15];
  if (cw <= 0.1) return false;
  const double nx = cx / cw;
  const double ny = cy / cw;
  const double nz = cz / cw;
  if (!std::isfinite(nx) || !std::isfinite(ny) || nz < 0.0 || nz > 1.0) return false;
  if (nx < -1.0 || nx > 1.0 || ny < -1.0 || ny > 1.0) return false;
  sx = float((nx * 0.5 + 0.5) * double(w));
  sy = float((ny * 0.5 + 0.5) * double(h));
  return true;
}

bool get_notch_uv(std::array<float, 4>& uv) {
  if (carview::ui::atlas_find("ui.nametag_notch", uv)) return true;
  constexpr uint32_t kW = 32u, kH = 16u;
  std::vector<uint8_t> px(size_t(kW) * kH * 4u, 255u);
  for (uint32_t y = 0u; y < kH; ++y) {
    const float fy = (float(y) + 0.5f) / float(kH);
    const float half = 0.5f * float(kW) * (1.0f - fy);
    const float cx = 0.5f * float(kW);
    for (uint32_t x = 0u; x < kW; ++x) {
      const float dx = std::fabs((float(x) + 0.5f) - cx);
      const float cov = std::clamp(half - dx + 0.5f, 0.0f, 1.0f);
      px[(size_t(y) * kW + x) * 4u + 3u] = uint8_t(std::lround(cov * 255.0f));
    }
  }
  return carview::ui::atlas_image("ui.nametag_notch", kW, kH, px, uv);
}

bool get_leader_star_uv(std::array<float, 4>& uv) {
  if (carview::ui::atlas_find("ui.nametag_leader_star", uv)) return true;
  constexpr uint32_t kS = 64u;
  std::vector<uint8_t> px(size_t(kS) * kS * 4u, 0u);
  auto star_sdf = [](float x, float y, float outer_r, float inner_r) -> float {
    constexpr int kVerts = 10;
    float vx[kVerts], vy[kVerts];
    for (int i = 0; i < kVerts; ++i) {
      const float a = -0.5f * kPi + float(i) * (kPi / 5.0f);
      const float r = (i % 2 == 0) ? outer_r : inner_r;
      vx[i] = r * std::cos(a);
      vy[i] = r * std::sin(a);
    }
    bool inside = false;
    float min_d2 = 1e9f;
    for (int i = 0, j = kVerts - 1; i < kVerts; j = i++) {
      const bool cross = ((vy[i] > y) != (vy[j] > y)) && (x < (vx[j] - vx[i]) * (y - vy[i]) / (vy[j] - vy[i]) + vx[i]);
      if (cross) inside = !inside;
      const float ex = vx[j] - vx[i], ey = vy[j] - vy[i];
      const float t = std::clamp(((x - vx[i]) * ex + (y - vy[i]) * ey) / (ex * ex + ey * ey), 0.0f, 1.0f);
      const float dx = x - (vx[i] + ex * t), dy = y - (vy[i] + ey * t);
      min_d2 = std::min(min_d2, dx * dx + dy * dy);
    }
    return inside ? -std::sqrt(min_d2) : std::sqrt(min_d2);
  };
  for (uint32_t y = 0u; y < kS; ++y) {
    const float py = (float(y) + 0.5f) - 0.5f * float(kS);
    for (uint32_t x = 0u; x < kS; ++x) {
      const float px_c = (float(x) + 0.5f) - 0.5f * float(kS);
      const float d_outer = star_sdf(px_c, py, 27.0f, 11.5f);
      const float d_mid = star_sdf(px_c, py, 22.0f, 9.5f);
      const float d_core = star_sdf(px_c, py, 14.0f, 6.0f);
      const float cov_outer = std::clamp(0.5f - d_outer, 0.0f, 1.0f);
      const float cov_white = std::clamp(0.5f - d_mid, 0.0f, 1.0f);
      const float cov_core = std::clamp(0.5f - d_core, 0.0f, 1.0f);
      // Dark outer rim -> crisp white 5-point star outline -> dark inner star fill (f27215/xenos.png).
      float r = 20.0f, g = 20.0f, b = 22.0f;
      r = r * (1.0f - cov_white) + 250.0f * cov_white;
      g = g * (1.0f - cov_white) + 250.0f * cov_white;
      b = b * (1.0f - cov_white) + 252.0f * cov_white;
      r = r * (1.0f - cov_core) + 22.0f * cov_core;
      g = g * (1.0f - cov_core) + 22.0f * cov_core;
      b = b * (1.0f - cov_core) + 24.0f * cov_core;
      const size_t idx = (size_t(y) * kS + x) * 4u;
      px[idx + 0u] = uint8_t(std::lround(r));
      px[idx + 1u] = uint8_t(std::lround(g));
      px[idx + 2u] = uint8_t(std::lround(b));
      px[idx + 3u] = uint8_t(std::lround(cov_outer * 255.0f));
    }
  }
  return carview::ui::atlas_image("ui.nametag_leader_star", kS, kS, px, uv);
}

struct PlacedTag {
  float sx = 0.0f;
  float sy = 0.0f;
  float x0 = 0.0f;
  float y0 = 0.0f;
  float x1 = 0.0f;
  float y1 = 0.0f;
  float scale = 1.0f;
  float alpha = 1.0f;
  double dist_m = 0.0;
  bool is_leader = false;
  std::string text;
};

bool overlaps_any(const std::vector<PlacedTag>& placed, float x0, float y0, float x1, float y1, float pad) {
  for (const auto& p : placed) {
    if (x0 - pad < p.x1 && x1 + pad > p.x0 && y0 - pad < p.y1 && y1 + pad > p.y0) return true;
  }
  return false;
}

}  // namespace

void render_car_nametags(carview::ui::List& list, const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame,
                         float fw, float fh, float sc_val) {
  if (!hud.blips || hud.blip_count == 0u) return;
  const uint32_t n = std::min(hud.blip_count, 32u);
  std::vector<PlacedTag> cands;
  cands.reserve(n);
  for (uint32_t i = 0u; i < n; ++i) {
    const auto& b = hud.blips[i];
    // Skip empty labels, civilian traffic (kind == 0), and map POIs (kind == 3).
    if (b.label[0] == '\0' || b.kind == 0u || b.kind == 3u) continue;
    const double dist = std::hypot(b.world_x - hud.player_x, b.world_z - hud.player_z);
    const bool is_leader = (b.kind == 2u);
    const CarNametagLod lod = compute_car_nametag_lod(dist, is_leader);
    if (!lod.visible) continue;
    float sx = 0.0f, sy = 0.0f;
    if (!project_world_pt(frame.view_proj_d, b.world_x, double(b.world_y) + kNametagRoofOffsetM, b.world_z, fw, fh, sx,
                          sy)) {
      continue;
    }
    const std::string tag_txt = format_nametag_surname_upper(b.label);
    if (tag_txt.empty()) continue;
    const float sc = lod.scale;
    carview::ui::TextStyle ts{};
    ts.font = carview::ui::Font::kB;
    ts.size = kNametagTextSize * sc_val * sc;
    ts.align = carview::ui::Align::kLeft;
    const float tw = carview::ui::List::measure(tag_txt, ts);
    const float pill_h = kNametagPillH * sc_val * sc;
    const float star_extra = is_leader ? (kNametagStarOuterR * 0.9f * sc_val * sc) : 0.0f;
    const float pill_w = tw + (kNametagPadL + kNametagPadR) * sc_val * sc + star_extra;
    PlacedTag pt;
    pt.sx = sx;
    pt.sy = sy;
    pt.x0 = sx - 0.5f * pill_w;
    pt.x1 = sx + 0.5f * pill_w;
    pt.y1 = sy - (kNametagNotchH + 2.0f) * sc_val * sc;
    pt.y0 = pt.y1 - pill_h;
    pt.scale = sc;
    pt.alpha = lod.alpha;
    pt.dist_m = dist;
    pt.is_leader = is_leader;
    pt.text = tag_txt;
    cands.push_back(std::move(pt));
  }
  if (cands.empty()) return;

  std::sort(cands.begin(), cands.end(), [](const PlacedTag& a, const PlacedTag& b) {
    if (a.is_leader != b.is_leader) return a.is_leader;
    return a.dist_m < b.dist_m;
  });
  std::vector<PlacedTag> placed;
  placed.reserve(cands.size());
  for (auto& c : cands) {
    if (overlaps_any(placed, c.x0, c.y0, c.x1, c.y1, 4.0f * sc_val)) continue;
    placed.push_back(std::move(c));
  }

  std::array<float, 4> notch_uv{};
  const bool has_notch = get_notch_uv(notch_uv);
  std::array<float, 4> star_uv{};
  const bool has_star = get_leader_star_uv(star_uv);
  for (auto it = placed.rbegin(); it != placed.rend(); ++it) {
    const auto& p = *it;
    const float sc = p.scale;
    const float a = std::clamp(p.alpha, 0.0f, 1.0f);
    // Retail 947_HUD Material1504 distressed charcoal brushed tape (33,33,33; no opaque solid box).
    const uint32_t tape_col = carview::ui::rgba(33, 33, 33, uint8_t(std::lround(a * 224.0f)));
    carview::ui4::pill(list, p.x0, p.y0, p.x1, p.y1, tape_col, carview::ui4::PillKind::kHud01);
    const float nw = 0.5f * kNametagNotchW * sc_val * sc;
    const float nh = kNametagNotchH * sc_val * sc;
    if (has_notch) list.image(p.sx - nw, p.y1, p.sx + nw, p.y1 + nh, notch_uv, tape_col);
    const float star_extra = p.is_leader ? (kNametagStarOuterR * 0.9f * sc_val * sc) : 0.0f;
    if (p.is_leader && has_star) {
      const float sr = (kNametagStarOuterR + 1.5f) * sc_val * sc;
      const float scy = 0.5f * (p.y0 + p.y1);
      const float scx = p.x0 + 2.0f * sc_val * sc;
      list.image(scx - sr, scy - sr, scx + sr, scy + sr, star_uv,
                 carview::ui::fade(carview::ui::rgba(255, 255, 255), a));
    }
    carview::ui::TextStyle ts{};
    ts.font = carview::ui::Font::kB;
    ts.size = kNametagTextSize * sc_val * sc;
    ts.align = carview::ui::Align::kLeft;
    ts.color = carview::ui::fade(carview::ui::rgba(250, 250, 252), a);
    carview::ui::TextStyle sh = ts;
    sh.color = carview::ui::fade(carview::ui::rgba(0, 0, 0, 195), a);
    const float tx = p.x0 + kNametagPadL * sc_val * sc + star_extra;
    const float ty = p.y0 + 0.5f * ((p.y1 - p.y0) - ts.size);
    list.text(tx + 1.0f * sc_val, ty + 1.0f * sc_val, p.text, sh);
    list.text(tx, ty, p.text, ts);
  }
}

void RetailHudAssetHost::draw_world_nametags(carview::ui::List& l, const ShiftDrivingHudState& hud,
                                             const ShiftFrameDesc& frame, float fw, float fh, float sc_val) const {
  render_car_nametags(l, hud, frame, fw, fh, sc_val);
}

}  // namespace shift::forzatech_render
