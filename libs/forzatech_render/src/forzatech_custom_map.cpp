// Retail FH1 CUIMapRenderer 8x8 icon atlas loader and perspective sprite/chevron rasterizer.
#include "forzatech_custom_map.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "fh1data/xds.h"
#include "shift/vfs/vfs.h"

namespace shift::forzatech_render {
namespace {

constexpr float kRetailWorldSizeBase = 1.50f;
constexpr float kRetailWorldSizeDepthSlope = 0.0025f;
constexpr float kPlayerArrowDynSize = 45.0f;
constexpr uint8_t kPlayerArrowBaseAlpha = 220u;
constexpr uint8_t kPlayerArrowTopAlpha = 255u;

struct AtlasSpriteCmd {
  int sort_order = 0;
  float cx = 0.0f;
  float cy = 0.0f;
  float size_px = 0.0f;
  int col = 0;
  int row = 0;
  int w_cells = 1;
  int h_cells = 1;
  bool use_large_atlas = false;
  uint8_t r = 255u;
  uint8_t g = 255u;
  uint8_t b = 255u;
  uint8_t a = 255u;
};

struct PoiAtlasSpec {
  int col = 0;
  int row = 0;
  int done_col = 0;
  int done_row = 0;
  int w_cells = 1;
  int h_cells = 1;
  float dyn_size = 45.0f;
  float offset_z = 0.0f;
  int sort_order = 350;
  float new_offset_z = 0.0f;
  uint8_t done_alpha = 255u;
  bool has_ring = false;
  bool has_wreath = false;
  int wreath_col = 5;
  int wreath_row = 1;
  bool use_large_atlas = false;
};

// Exact retail FH1 MapProfileMinimap.xml 8x8 MapIconSheetSmall.xds cells.
constexpr std::array<PoiAtlasSpec, 14> kFh1PoiSpecs{{
    {4, 2, 4, 2, 1, 1, 35.0f, 0.0f, 350, 32.0f, 255u, false, false, 5, 1, false},  // 0: racecentral / festival hub
    {1, 2, 1, 2, 1, 1, 45.0f, 0.0f, 330, 0.0f, 255u, false, false, 5, 1, false},   // 1: gas_station / horizon outpost
    {3, 2, 3, 2, 1, 1, 35.0f, 0.0f, 350, 32.0f, 255u, false, false, 5, 1, false},  // 2: workshop / garage
    {6, 2, 6, 2, 1, 1, 35.0f, 0.0f, 350, 0.0f, 255u, false, false, 5, 1, false},   // 3: autoshow
    {2, 2, 2, 2, 1, 1, 35.0f, 0.0f, 350, 0.0f, 255u, false, false, 5, 1, false},   // 4: paintshop
    {5, 2, 5, 2, 1, 1, 35.0f, 0.0f, 350, 0.0f, 255u, false, false, 5, 1, false},   // 5: carclub
    {7, 2, 7, 2, 1, 1, 35.0f, 0.0f, 350, 0.0f, 255u, false, false, 5, 1, false},   // 6: dlccenter / marketplace
    {1, 0, 1, 0, 1, 1, 45.0f, 0.0f, 370, 37.0f, 255u, true, true, 5, 1, false},    // 7: career race (+ ring + wreath)
    {2, 1, 2, 1, 1, 1, 45.0f, 0.0f, 375, 37.0f, 255u, false, true, 5, 1, false},   // 8: streetrace
    {0, 1, 0, 1, 1, 1, 45.0f, 0.0f, 380, 37.0f, 255u, false, true, 5, 1, false},   // 9: exhibition / showcase
    {1, 3, 0, 3, 1, 1, 45.0f, 0.0f, 310, 0.0f, 255u, false, false, 5, 1, false},   // 10: speed_camera
    {7, 4, 6, 4, 1, 1, 45.0f, 0.0f, 300, 0.0f, 255u, false, false, 5, 1, false},   // 11: average_speed_camera
    {6, 3, 7, 3, 1, 1, 20.0f, 0.0f, 250, 0.0f, 192u, false, false, 5, 1, false},   // 12: discount sign / flyer
    {0, 4, 1, 4, 1, 1, 45.0f, 0.0f, 290, 0.0f, 255u, false, false, 5, 1, false},   // 13: barnfind
}};

// Exact retail FH2 MapIconSheetSmall.xds & MapIconSheet.xds 8x8 cells (verified directly from decoded
// FH2 disc Horizon.zip assets + live Xenos compare=5):
// - (0,0) blue road-arch, (1,0) orange road-arch, (2,0) orange checkered flag, (3,0) blue checkered flag,
//   (4,0) blue street race, (2,1) orange street race, (1,1) green bucket_list_slot.
// - destinationarea (0): 1x2 tall pink (H) pin at (5,0) in MapIconSheet.xds with offset_z=62.
// - workshop (2) / autoshow (3): 1x2 tall pins at (6,0)/(7,0) with offset_z=30.
// - career race (7): blue checkered flag (3,0) (NO FH1 wristband ring; orange (1,0) is active-championship only).
// - streetrace (8): blue two-cars (4,0); bucket_list_slot (9): (1,1); flyers (12): dyn_size=35.
constexpr std::array<PoiAtlasSpec, 14> kFh2PoiSpecs{{
    {5, 0, 5, 0, 1, 2, 45.0f, 62.0f, 430, 0.0f, 255u, false, false, 0, 0, true},    // 0: Horizon Hub pink (H) pin
    {1, 2, 1, 2, 1, 1, 45.0f, 0.0f, 330, 0.0f, 255u, false, false, 0, 0, false},    // 1: gas_station
    {6, 0, 6, 0, 1, 2, 35.0f, 30.0f, 350, 32.0f, 255u, false, false, 0, 0, false},  // 2: workshop (1x2)
    {7, 0, 7, 0, 1, 2, 35.0f, 30.0f, 350, 0.0f, 255u, false, false, 0, 0, false},   // 3: autoshow (1x2)
    {2, 2, 2, 2, 1, 1, 35.0f, 0.0f, 350, 0.0f, 255u, false, false, 0, 0, false},    // 4: paintshop
    {5, 2, 5, 2, 1, 1, 35.0f, 0.0f, 350, 0.0f, 255u, false, false, 0, 0, false},    // 5: carclub
    {7, 2, 7, 2, 1, 1, 35.0f, 0.0f, 350, 0.0f, 255u, false, false, 0, 0, false},    // 6: dlccenter
    {3, 0, 3, 0, 1, 1, 45.0f, 0.0f, 370, 37.0f, 255u, false, false, 0, 0, false},   // 7: career race (blue 3,0)
    {4, 0, 4, 0, 1, 1, 45.0f, 0.0f, 375, 37.0f, 255u, false, false, 0, 0, false},   // 8: streetrace (blue 4,0)
    {1, 1, 1, 1, 1, 1, 45.0f, 0.0f, 350, 0.0f, 255u, false, false, 0, 0, false},    // 9: bucket_list_slot (1,1)
    {1, 3, 0, 3, 1, 1, 45.0f, 0.0f, 310, 0.0f, 255u, false, false, 0, 0, false},    // 10: speed_camera
    {7, 4, 6, 4, 1, 1, 45.0f, 0.0f, 300, 0.0f, 255u, false, false, 0, 0, false},    // 11: average_speed_camera
    {6, 3, 7, 3, 1, 1, 35.0f, 0.0f, 250, 0.0f, 192u, false, false, 0, 0, false},    // 12: flyers (dyn_size=35)
    {0, 4, 1, 4, 1, 1, 45.0f, 0.0f, 290, 0.0f, 255u, false, false, 0, 0, false},    // 13: barnfind
}};

// Exact Xbox 360 Xenos 4-segment PWL sRGB-to-linear decode (TextureSign::kGamma; knots 0.25/0.375/0.75).
// MapIconSheet*.xds carry f[0]=0x840000FE (R/G/B sign=3=kGamma); Xenos linearizes on fetch into the
// linear CUSTOM_MAP RTT so ui4_ff.frag's final sqrt() reproduces retail colors instead of double-gamma.
uint8_t xenos_pwl_srgb_u8_to_linear_u8(uint8_t v) {
  const float x = float(v) * (1.0f / 255.0f);
  float lin = 0.0f;
  if (x <= 0.25f) {
    lin = 0.25f * x;
  } else if (x <= 0.375f) {
    lin = 0.5f * (x - 0.25f) + 0.0625f;
  } else if (x <= 0.75f) {
    lin = (x - 0.375f) + 0.125f;
  } else {
    lin = 2.0f * (x - 0.75f) + 0.5f;
  }
  return uint8_t(std::lround(std::clamp(lin, 0.0f, 1.0f) * 255.0f));
}

void blend_straight_rgba(std::vector<uint8_t>& rgba, uint32_t dim, int x, int y, float sr, float sg, float sb,
                         float sa) {
  if (x < 0 || y < 0 || x >= int(dim) || y >= int(dim) || sa <= 1e-4f) return;
  auto* p = &rgba[(size_t(y) * size_t(dim) + size_t(x)) * 4u];
  const float a = std::clamp(sa, 0.0f, 1.0f);
  const float da = float(p[3]) * (1.0f / 255.0f);
  const float out_a = a + da * (1.0f - a);
  if (out_a <= 1e-5f) return;
  const float inv = 1.0f / out_a;
  const float dst_w = da * (1.0f - a);
  p[0] = uint8_t(std::lround(std::clamp((sr * a + float(p[0]) * dst_w) * inv, 0.0f, 255.0f)));
  p[1] = uint8_t(std::lround(std::clamp((sg * a + float(p[1]) * dst_w) * inv, 0.0f, 255.0f)));
  p[2] = uint8_t(std::lround(std::clamp((sb * a + float(p[2]) * dst_w) * inv, 0.0f, 255.0f)));
  p[3] = uint8_t(std::lround(std::clamp(out_a * 255.0f, 0.0f, 255.0f)));
}

void sample_atlas_cell_bilinear(const CustomMapIconAtlas& atlas, int col, int row, int w_cells, int h_cells, float u,
                                float v, float out[4]) {
  const float cell_w = float(atlas.width) * 0.125f;
  const float cell_h = float(atlas.height) * 0.125f;
  const float span_w = float(std::max(w_cells, 1)) * cell_w;
  const float span_h = float(std::max(h_cells, 1)) * cell_h;
  const float min_x = float(col) * cell_w + 0.5f;
  const float max_x = float(col) * cell_w + span_w - 0.5f;
  const float min_y = float(row) * cell_h + 0.5f;
  const float max_y = float(row) * cell_h + span_h - 0.5f;
  const float fx = std::clamp(float(col) * cell_w + u * span_w, min_x, max_x) - 0.5f;
  const float fy = std::clamp(float(row) * cell_h + v * span_h, min_y, max_y) - 0.5f;
  const int x0 = std::clamp(int(std::floor(fx)), 0, int(atlas.width) - 1);
  const int y0 = std::clamp(int(std::floor(fy)), 0, int(atlas.height) - 1);
  const int x1 = std::min(x0 + 1, int(atlas.width) - 1);
  const int y1 = std::min(y0 + 1, int(atlas.height) - 1);
  const float tx = std::clamp(fx - float(x0), 0.0f, 1.0f);
  const float ty = std::clamp(fy - float(y0), 0.0f, 1.0f);
  const auto* p00 = &atlas.rgba[(size_t(y0) * atlas.width + size_t(x0)) * 4u];
  const auto* p10 = &atlas.rgba[(size_t(y0) * atlas.width + size_t(x1)) * 4u];
  const auto* p01 = &atlas.rgba[(size_t(y1) * atlas.width + size_t(x0)) * 4u];
  const auto* p11 = &atlas.rgba[(size_t(y1) * atlas.width + size_t(x1)) * 4u];
  const float w00 = (1.0f - tx) * (1.0f - ty);
  const float w10 = tx * (1.0f - ty);
  const float w01 = (1.0f - tx) * ty;
  const float w11 = tx * ty;
  for (int c = 0; c < 4; ++c) {
    out[c] = float(p00[c]) * w00 + float(p10[c]) * w10 + float(p01[c]) * w01 + float(p11[c]) * w11;
  }
}

void blit_billboard_sprite(std::vector<uint8_t>& out_rgba, uint32_t dim, const CustomMapIconAtlas& atlas,
                           const AtlasSpriteCmd& cmd) {
  if (cmd.size_px <= 1.0f || cmd.a == 0u) return;
  const float w_px = cmd.size_px * float(std::max(cmd.w_cells, 1));
  const float h_px = cmd.size_px * float(std::max(cmd.h_cells, 1));
  const float left = cmd.cx - w_px * 0.5f;
  const float top = cmd.cy - h_px * 0.5f;
  const int x0 = std::max(0, int(std::floor(left)));
  const int x1 = std::min(int(dim) - 1, int(std::ceil(left + w_px)) - 1);
  const int y0 = std::max(0, int(std::floor(top)));
  const int y1 = std::min(int(dim) - 1, int(std::ceil(top + h_px)) - 1);
  if (x0 > x1 || y0 > y1) return;
  const float inv_w = 1.0f / w_px;
  const float inv_h = 1.0f / h_px;
  const float tr = float(cmd.r) * (1.0f / 255.0f);
  const float tg = float(cmd.g) * (1.0f / 255.0f);
  const float tb = float(cmd.b) * (1.0f / 255.0f);
  const float ta = float(cmd.a) * (1.0f / 255.0f);
  const float cell_w = float(atlas.width) * 0.125f;
  const float cell_h = float(atlas.height) * 0.125f;
  const float span_w = float(std::max(cmd.w_cells, 1)) * cell_w;
  const float span_h = float(std::max(cmd.h_cells, 1)) * cell_h;
  const float min_ax = float(cmd.col) * cell_w + 0.5f;
  const float max_ax = float(cmd.col) * cell_w + span_w - 0.5f;
  const float min_ay = float(cmd.row) * cell_h + 0.5f;
  const float max_ay = float(cmd.row) * cell_h + span_h - 0.5f;
  const int aw = int(atlas.width);
  const int ah = int(atlas.height);
  for (int y = y0; y <= y1; ++y) {
    const float v = (float(y) + 0.5f - top) * inv_h;
    if (v < 0.0f || v > 1.0f) continue;
    const float fy = std::clamp(float(cmd.row) * cell_h + v * span_h, min_ay, max_ay) - 0.5f;
    const int ay0 = std::clamp(int(std::floor(fy)), 0, ah - 1);
    const int ay1 = std::min(ay0 + 1, ah - 1);
    const float ty = std::clamp(fy - float(ay0), 0.0f, 1.0f);
    const float ity = 1.0f - ty;
    const auto* row0 = &atlas.rgba[size_t(ay0) * size_t(aw) * 4u];
    const auto* row1 = &atlas.rgba[size_t(ay1) * size_t(aw) * 4u];
    for (int x = x0; x <= x1; ++x) {
      const float u = (float(x) + 0.5f - left) * inv_w;
      if (u < 0.0f || u > 1.0f) continue;
      const float fx = std::clamp(float(cmd.col) * cell_w + u * span_w, min_ax, max_ax) - 0.5f;
      const int ax0 = std::clamp(int(std::floor(fx)), 0, aw - 1);
      const int ax1 = std::min(ax0 + 1, aw - 1);
      const float tx = std::clamp(fx - float(ax0), 0.0f, 1.0f);
      const float itx = 1.0f - tx;
      const auto* p00 = row0 + size_t(ax0) * 4u;
      const auto* p10 = row0 + size_t(ax1) * 4u;
      const auto* p01 = row1 + size_t(ax0) * 4u;
      const auto* p11 = row1 + size_t(ax1) * 4u;
      const float w00 = itx * ity, w10 = tx * ity, w01 = itx * ty, w11 = tx * ty;
      const float a_raw = float(p00[3]) * w00 + float(p10[3]) * w10 + float(p01[3]) * w01 + float(p11[3]) * w11;
      const float sa = (a_raw * (1.0f / 255.0f)) * ta;
      if (sa <= 0.002f) continue;
      const float r = float(p00[0]) * w00 + float(p10[0]) * w10 + float(p01[0]) * w01 + float(p11[0]) * w11;
      const float g = float(p00[1]) * w00 + float(p10[1]) * w10 + float(p01[1]) * w01 + float(p11[1]) * w11;
      const float b = float(p00[2]) * w00 + float(p10[2]) * w10 + float(p01[2]) * w01 + float(p11[2]) * w11;
      blend_straight_rgba(out_rgba, dim, x, y, r * tr, g * tg, b * tb, sa);
    }
  }
}

void blit_ground_player_arrow(std::vector<uint8_t>& out_rgba, uint32_t dim,
                              const carview::DrivingMinimapProjection& proj, const CustomMapIconAtlas& atlas) {
  const double w0 = std::max(proj.range_m(), 10.0) * carview::kMinimapCotHalfFov;
  const double half_m =
      0.5 * double(kPlayerArrowDynSize) * (double(kRetailWorldSizeBase) + double(kRetailWorldSizeDepthSlope) * w0);
  const double fx = proj.forward_x();
  const double fz = proj.forward_z();
  const double rx_dir = fz;
  const double rz_dir = -fx;
  const float rad = 0.5f * float(dim);

  // Compute tight screen bounding box from the 4 perspective-projected ground-plane corners.
  float min_x = float(dim), max_x = -1.0f, min_y = float(dim), max_y = -1.0f;
  for (int sf = -1; sf <= 1; sf += 2) {
    for (int sr = -1; sr <= 1; sr += 2) {
      const double wx = proj.x() + double(sf) * half_m * fx + double(sr) * half_m * rx_dir;
      const double wz = proj.z() + double(sf) * half_m * fz + double(sr) * half_m * rz_dir;
      const auto p = proj.to_radar(proj.project(wx, wz), rad, rad, rad);
      min_x = std::min(min_x, p[0]);
      max_x = std::max(max_x, p[0]);
      min_y = std::min(min_y, p[1]);
      max_y = std::max(max_y, p[1]);
    }
  }
  const int x0 = std::max(0, int(std::floor(min_x)));
  const int x1 = std::min(int(dim) - 1, int(std::ceil(max_x)));
  const int y0 = std::max(0, int(std::floor(min_y)));
  const int y1 = std::min(int(dim) - 1, int(std::ceil(max_y)));
  if (x0 > x1 || y0 > y1) return;

  const float inv_r = 1.0f / rad;
  const double inv_span = 0.5 / std::max(half_m, 1e-3);
  const double range_m = std::max(proj.range_m(), 10.0);
  constexpr float kBaseAlpha = float(kPlayerArrowBaseAlpha) * (1.0f / 255.0f);
  constexpr float kTopAlpha = float(kPlayerArrowTopAlpha) * (1.0f / 255.0f);
  for (int y = y0; y <= y1; ++y) {
    const double py = double((float(y) + 0.5f) * inv_r - 1.0f);
    const double denom = carview::kMinimapCotSinPitch + py * carview::kMinimapCosPitch;
    if (denom <= 0.06) continue;
    const double fwd = ((carview::kMinimapCarNdcY - py) * w0) / denom;
    if (fwd < -range_m * 1.5 || fwd > range_m * 8.0) continue;
    const float v = float(0.5 - fwd * inv_span);
    if (v < 0.0f || v > 1.0f) continue;
    const double w_clip = std::max(w0 * 0.25, carview::kMinimapCosPitch * fwd + w0);
    const double rgt_scale = w_clip / carview::kMinimapCotHalfFov;
    for (int x = x0; x <= x1; ++x) {
      const double rx = double((float(x) + 0.5f) * inv_r - 1.0f);
      const float u = float(0.5 + (rx * rgt_scale) * inv_span);
      if (u < 0.0f || u > 1.0f) continue;
      float base_tex[4];
      sample_atlas_cell_bilinear(atlas, 2, 3, 1, 1, u, v, base_tex);
      if (const float sa = (base_tex[3] * (1.0f / 255.0f)) * kBaseAlpha; sa > 0.002f) {
        blend_straight_rgba(out_rgba, dim, x, y, base_tex[0], base_tex[1], base_tex[2], sa);
      }
      float top_tex[4];
      sample_atlas_cell_bilinear(atlas, 3, 3, 1, 1, u, v, top_tex);
      if (const float sa = (top_tex[3] * (1.0f / 255.0f)) * kTopAlpha; sa > 0.002f) {
        blend_straight_rgba(out_rgba, dim, x, y, top_tex[0], top_tex[1], top_tex[2], sa);
      }
    }
  }
}

void unpack_abgr(uint32_t abgr, uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a) {
  r = uint8_t(abgr & 0xFFu);
  g = uint8_t((abgr >> 8u) & 0xFFu);
  b = uint8_t((abgr >> 16u) & 0xFFu);
  a = uint8_t((abgr >> 24u) & 0xFFu);
}

void collect_blip_sprites(const CustomMapBlip& blip, uint32_t dim, const carview::DrivingMinimapProjection& proj,
                          double w0, CustomMapTitle title, std::vector<AtlasSpriteCmd>& cmds) {
  const auto mp = proj.project(blip.x, blip.z);
  if (mp.scale <= 1e-4f) return;
  const float rad = 0.5f * float(dim);
  const auto pos = proj.to_radar(mp, rad, rad, rad);
  const double w_clip = w0 / double(mp.scale);

  if (blip.kind <= 2u) {
    const float sz = custom_map_billboard_size_px(dim, w_clip, 45.0f);
    if (pos[0] + sz < 0.0f || pos[0] - sz > float(dim) || pos[1] + sz < 0.0f || pos[1] - sz > float(dim)) return;
    uint8_t r = 96u, g = 98u, b = 102u, a = 220u;
    if (blip.color_rgba != 0u) {
      unpack_abgr(blip.color_rgba, r, g, b, a);
    } else if (blip.kind >= 1u) {
      // Retail Horizon Hot Pink ABGR 0xFF6400F9u (R=249, G=0, B=100; matches #F90064 on neutral cell (5,3)).
      r = 249u, g = 0u, b = 100u, a = 255u;
    }
    r = xenos_pwl_srgb_u8_to_linear_u8(r);
    g = xenos_pwl_srgb_u8_to_linear_u8(g);
    b = xenos_pwl_srgb_u8_to_linear_u8(b);
    cmds.push_back({180, pos[0], pos[1], sz, 5, 3, 1, 1, false, r, g, b, a});
    return;
  }

  const auto& table = (title == CustomMapTitle::kFh2) ? kFh2PoiSpecs : kFh1PoiSpecs;
  // FH2 Bucket List challenges arrive with poi_icon_id == 7 and color_rgba == 0xFF40D8FFu (or poi_icon_id == 9).
  const uint8_t eff_icon_id =
      (title == CustomMapTitle::kFh2 && blip.poi_icon_id == 7u && blip.color_rgba == 0xFF40D8FFu) ? 9u
                                                                                                  : blip.poi_icon_id;
  const auto& spec = table[size_t(eff_icon_id) % table.size()];
  const float sz = custom_map_billboard_size_px(dim, w_clip, spec.dyn_size);
  const float max_ext = sz * float(std::max(spec.w_cells, spec.h_cells));
  const float icon_cy =
      (spec.offset_z > 0.0f) ? (pos[1] + custom_map_new_badge_offset_y_px(sz, spec.dyn_size, spec.offset_z)) : pos[1];
  if (pos[0] + max_ext < 0.0f || pos[0] - max_ext > float(dim) || icon_cy + max_ext < 0.0f ||
      icon_cy - max_ext > float(dim)) {
    return;
  }

  const bool done = (blip.is_completed != 0u);
  const int col = done ? spec.done_col : spec.col;
  const int row = done ? spec.done_row : spec.row;
  const uint8_t alpha = done ? spec.done_alpha : 255u;
  if (blip.is_new != 0u && !done && spec.new_offset_z > 0.0f) {
    const float nsz = custom_map_billboard_size_px(dim, w_clip, 45.0f);
    const float ny = pos[1] + custom_map_new_badge_offset_y_px(nsz, 45.0f, spec.new_offset_z);
    cmds.push_back({spec.sort_order - 10, pos[0], ny, nsz, 3, 4, 1, 1, false, 255u, 255u, 255u, 255u});
  }
  cmds.push_back({spec.sort_order, pos[0], icon_cy, sz, col, row, spec.w_cells, spec.h_cells, spec.use_large_atlas,
                  255u, 255u, 255u, alpha});
  if (spec.has_ring) {
    uint8_t rr = 102u, rg = 222u, rb = 40u, ra = 252u;
    if (blip.color_rgba != 0u && blip.color_rgba != 0xFFFFFFFFu) {
      unpack_abgr(blip.color_rgba, rr, rg, rb, ra);
    }
    rr = xenos_pwl_srgb_u8_to_linear_u8(rr);
    rg = xenos_pwl_srgb_u8_to_linear_u8(rg);
    rb = xenos_pwl_srgb_u8_to_linear_u8(rb);
    cmds.push_back({spec.sort_order + 5, pos[0], icon_cy, sz, 0, 0, 1, 1, false, rr, rg, rb, ra});
  }
  if (done && spec.has_wreath) {
    cmds.push_back({spec.sort_order + 8, pos[0], icon_cy, sz, spec.wreath_col, spec.wreath_row, 1, 1, false, 255u, 255u,
                    255u, 255u});
  }
}

bool load_named_map_icon_atlas_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const char* file_name,
                                        CustomMapIconAtlas& out) {
  out = {};
  std::vector<uint8_t> raw;
  const std::string p0 = std::string("media/ui/textures/horizon/map/icons/mapicons/en/") + file_name;
  const std::string p1 = std::string("media/ui/textures/map/icons/mapicons/en/") + file_name;
  const bool loose = vfs.read_file(p0, raw) || vfs.read_file(p1, raw);
  if (!loose) {
    const std::string m0 = std::string("map/icons/mapicons/en/") + file_name;
    const std::string m1 = std::string("ui4/map/") + file_name;
    auto try_zip = [&](const char* zip_vpath, const std::string& member) {
      shift::vfs::StreamingZipArchive sz;
      if (!sz.open(vfs, zip_vpath, nullptr)) return false;
      if (sz.read_member(member, raw) && !raw.empty()) return true;
      std::string resolved;
      return sz.find_by_basename(file_name, resolved) && sz.read_member(resolved, raw) && !raw.empty();
    };
    if (!try_zip("media/ui/textures/horizon.zip", m0) && !try_zip("media/ui/textures/textures.zip", m1)) return false;
  }
  fh1::XdsResult decoded = fh1::decode_xds(raw, false);
  if (decoded.levels.empty() || decoded.levels[0].width < 8u || decoded.levels[0].height < 8u) return false;
  out.width = decoded.levels[0].width;
  out.height = decoded.levels[0].height;
  out.rgba = std::move(decoded.levels[0].rgba);
  if (decoded.header.gamma) {
    for (size_t i = 0; i + 3u < out.rgba.size(); i += 4u) {
      out.rgba[i + 0u] = xenos_pwl_srgb_u8_to_linear_u8(out.rgba[i + 0u]);
      out.rgba[i + 1u] = xenos_pwl_srgb_u8_to_linear_u8(out.rgba[i + 1u]);
      out.rgba[i + 2u] = xenos_pwl_srgb_u8_to_linear_u8(out.rgba[i + 2u]);
    }
  }
  return out.valid();
}

}  // namespace

bool load_custom_map_icon_atlas_from_vfs(const shift::vfs::VirtualFileSystem& vfs, CustomMapIconAtlas& out) {
  return load_named_map_icon_atlas_from_vfs(vfs, "mapiconsheetsmall.xds", out);
}

bool load_custom_map_large_icon_atlas_from_vfs(const shift::vfs::VirtualFileSystem& vfs, CustomMapIconAtlas& out) {
  return load_named_map_icon_atlas_from_vfs(vfs, "mapiconsheet.xds", out);
}

float custom_map_billboard_size_px(uint32_t dim, double w_clip, float dynamic_size) {
  const double safe_w = std::max(w_clip, 1.0);
  const double world_edge =
      double(dynamic_size) * (double(kRetailWorldSizeBase) + double(kRetailWorldSizeDepthSlope) * safe_w);
  return float(double(dim) * 0.5 * carview::kMinimapCotHalfFov * world_edge / safe_w);
}

float custom_map_new_badge_offset_y_px(float icon_size_px, float dynamic_size, float offset_z) {
  if (dynamic_size <= 1e-4f) return 0.0f;
  return -icon_size_px * (offset_z / (2.0f * dynamic_size));
}

CustomMapSpriteStats render_custom_map_sprites_rgba(std::vector<uint8_t>& out_rgba, uint32_t dim,
                                                    const carview::DrivingMinimapProjection& proj,
                                                    const CustomMapIconAtlas& atlas,
                                                    std::span<const CustomMapBlip> blips, bool draw_player_arrow,
                                                    CustomMapTitle title, const CustomMapIconAtlas* large_atlas) {
  CustomMapSpriteStats stats{};
  if (dim < 5u || out_rgba.size() != size_t(dim) * size_t(dim) * 4u) return stats;
  if (!atlas.valid()) {
    stats.unresolved_atlas_sprites = uint32_t(blips.size()) + (draw_player_arrow ? 1u : 0u);
    return stats;
  }
  const double w0 = std::max(proj.range_m(), 10.0) * carview::kMinimapCotHalfFov;
  std::vector<AtlasSpriteCmd> cmds;
  cmds.reserve(blips.size() * 3u);
  for (const auto& blip : blips) {
    collect_blip_sprites(blip, dim, proj, w0, title, cmds);
  }
  std::stable_sort(cmds.begin(), cmds.end(),
                   [](const AtlasSpriteCmd& a, const AtlasSpriteCmd& b) { return a.sort_order < b.sort_order; });
  for (const auto& cmd : cmds) {
    if (cmd.use_large_atlas) {
      if (!large_atlas || !large_atlas->valid()) {
        ++stats.unresolved_atlas_sprites;
        continue;
      }
      blit_billboard_sprite(out_rgba, dim, *large_atlas, cmd);
      ++stats.blitted_sprites;
      continue;
    }
    blit_billboard_sprite(out_rgba, dim, atlas, cmd);
    ++stats.blitted_sprites;
  }
  if (draw_player_arrow) {
    blit_ground_player_arrow(out_rgba, dim, proj, atlas);
    stats.player_arrow_blitted = true;
  }
  return stats;
}

}  // namespace shift::forzatech_render
