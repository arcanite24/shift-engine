#include "screens/map/driving_minimap.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

#include "race/owt.h"
#include "screens/map/map_profile.h"
#include "shift/core/string_utils.h"
#include "traffic/roads.h"

namespace carview {

DrivingMinimapProjection::DrivingMinimapProjection(double x, double z, double heading_rad, double range_m)
    : x_(x), z_(z), forward_x_(std::sin(heading_rad)), forward_z_(std::cos(heading_rad)), range_m_(range_m) {}

MinimapPoint DrivingMinimapProjection::project(double x, double z) const {
  const double dx = x - x_, dz = z - z_;
  const double forward = dx * forward_x_ + dz * forward_z_;
  const double right = dx * forward_z_ - dz * forward_x_;
  // Exact retail FH1 3D perspective minimap camera (verified live #4081/#3360 ViewProj & TU4 CMapView):
  // fov_y = 55 deg, pitch = 20 deg below horizontal, car placed at y_ndc = -0.313045 (y_radar = +0.313045).
  const double w0 = std::max(range_m_, 10.0) * kMinimapCotHalfFov;
  const double w_clip = std::max(w0 * 0.25, kMinimapCosPitch * forward + w0);
  const double x_ndc = (kMinimapCotHalfFov * right) / w_clip;
  const double y_ndc = (kMinimapCotSinPitch * forward - kMinimapCarNdcY * w0) / w_clip;
  return {float(x_ndc), float(-y_ndc), float(w0 / w_clip)};
}

bool DrivingMinimapProjection::unproject_radar(float rx, float ry, double& out_x, double& out_z) const {
  const double py = double(ry);
  const double denom = kMinimapCotSinPitch + py * kMinimapCosPitch;
  if (denom <= 0.06) return false;
  const double w0 = std::max(range_m_, 10.0) * kMinimapCotHalfFov;
  const double forward = ((kMinimapCarNdcY - py) * w0) / denom;
  if (forward < -range_m_ * 1.5 || forward > range_m_ * 8.0) return false;
  const double w_clip = std::max(w0 * 0.25, kMinimapCosPitch * forward + w0);
  const double right = (double(rx) * w_clip) / kMinimapCotHalfFov;
  out_x = x_ + forward * forward_x_ + right * forward_z_;
  out_z = z_ + forward * forward_z_ - right * forward_x_;
  return true;
}

std::array<float, 2> DrivingMinimapProjection::to_radar(MinimapPoint point, float cx, float cy, float radius) const {
  return {cx + point.x * radius, cy + point.y * radius};
}

float DrivingMinimapProjection::pixels_per_meter(float radius) const {
  return radius / float(std::max(range_m_, 10.0));
}

namespace {

struct ClipVert {
  float cx = 0.0f;
  float cy = 0.0f;
  float cw = 0.0f;
  float u = 0.0f;
  float v = 0.0f;
};

struct StripPair {
  double lx = 0.0, lz = 0.0;
  double rx = 0.0, rz = 0.0;
  float u = 0.0f;
};

struct RoadRun {
  uint32_t road_idx = 0u;
  uint32_t first_pt = 0u;
  uint32_t last_pt = 0u;  // Inclusive end point index (last_pt >= first_pt + 1).
};

uint8_t srgb_u8_to_linear_u8(uint8_t v) {
  const double x = double(v) / 255.0;
  const double lin = (x <= 0.04045) ? (x / 12.92) : std::pow((x + 0.055) / 1.055, 2.4);
  return uint8_t(std::lround(std::clamp(lin, 0.0, 1.0) * 255.0));
}

MapProfileColor resolve_symbol_color(MapProfileColor c, bool linearize) {
  if (!linearize) return c;
  return {srgb_u8_to_linear_u8(c.r), srgb_u8_to_linear_u8(c.g), srgb_u8_to_linear_u8(c.b), c.a};
}

bool same_color(MapProfileColor a, MapProfileColor b) {
  return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

// Build retail 3D ground-plane mitered road strip with u=-1..0 capsule endcaps and v=-1..+1 spanning +/- 2*Size.
void build_polyline_strip(std::span<const std::array<double, 2>> raw_pts, double half_w, bool cap_start, bool cap_end,
                          std::vector<StripPair>& out) {
  out.clear();
  if (raw_pts.size() < 2u || half_w <= 1e-3) return;
  static thread_local std::vector<std::array<double, 2>> pts;
  pts.clear();
  pts.push_back(raw_pts[0]);
  for (size_t i = 1u; i < raw_pts.size(); ++i) {
    const double dx = raw_pts[i][0] - pts.back()[0];
    const double dz = raw_pts[i][1] - pts.back()[1];
    if (dx * dx + dz * dz > 0.04) pts.push_back(raw_pts[i]);
  }
  const size_t m = pts.size();
  if (m < 2u) return;

  static thread_local std::vector<std::array<double, 2>> tans;
  tans.resize(m - 1u);
  for (size_t i = 0u; i + 1u < m; ++i) {
    const double dx = pts[i + 1u][0] - pts[i][0];
    const double dz = pts[i + 1u][1] - pts[i][1];
    const double inv_l = 1.0 / std::hypot(dx, dz);
    tans[i] = {dx * inv_l, dz * inv_l};
  }

  static thread_local std::vector<std::array<double, 2>> norms;
  norms.resize(m);
  norms[0] = {-tans[0][1] * half_w, tans[0][0] * half_w};
  norms[m - 1u] = {-tans[m - 2u][1] * half_w, tans[m - 2u][0] * half_w};
  for (size_t i = 1u; i + 1u < m; ++i) {
    const double n0x = -tans[i - 1u][1], n0z = tans[i - 1u][0];
    const double n1x = -tans[i][1], n1z = tans[i][0];
    const double mx = n0x + n1x, mz = n0z + n1z;
    const double ml = std::hypot(mx, mz);
    if (ml < 1e-4) {
      norms[i] = {n0x * half_w, n0z * half_w};
    } else {
      const double ux = mx / ml, uz = mz / ml;
      const double denom = std::max(ux * n0x + uz * n0z, 0.45);
      const double sc = std::min(half_w / denom, half_w * 2.2);
      norms[i] = {ux * sc, uz * sc};
    }
  }

  out.reserve(m + 2u);
  if (cap_start) {
    const double sx = pts[0][0] - tans[0][0] * half_w;
    const double sz = pts[0][1] - tans[0][1] * half_w;
    out.push_back({sx - norms[0][0], sz - norms[0][1], sx + norms[0][0], sz + norms[0][1], -1.0f});
  }
  for (size_t i = 0u; i < m; ++i) {
    const double x = pts[i][0], z = pts[i][1];
    const double nx = norms[i][0], nz = norms[i][1];
    out.push_back({x - nx, z - nz, x + nx, z + nz, 0.0f});
  }
  if (cap_end) {
    const double ex = pts[m - 1u][0] + tans[m - 2u][0] * half_w;
    const double ez = pts[m - 1u][1] + tans[m - 2u][1] * half_w;
    out.push_back({ex - norms[m - 1u][0], ez - norms[m - 1u][1], ex + norms[m - 1u][0], ez + norms[m - 1u][1], -1.0f});
  }
}

int clip_tri_near(const ClipVert& v0, const ClipVert& v1, const ClipVert& v2, float w_near,
                  std::array<ClipVert, 6>& out_tris) {
  const ClipVert vs[3] = {v0, v1, v2};
  const bool in[3] = {v0.cw >= w_near, v1.cw >= w_near, v2.cw >= w_near};
  const int n_in = int(in[0]) + int(in[1]) + int(in[2]);
  if (n_in == 0) return 0;
  if (n_in == 3) {
    out_tris[0] = v0;
    out_tris[1] = v1;
    out_tris[2] = v2;
    return 1;
  }
  auto lerp_v = [w_near](const ClipVert& a, const ClipVert& b) -> ClipVert {
    const float t = (w_near - a.cw) / (b.cw - a.cw);
    return {a.cx + t * (b.cx - a.cx), a.cy + t * (b.cy - a.cy), w_near, a.u + t * (b.u - a.u), a.v + t * (b.v - a.v)};
  };
  ClipVert poly[4]{};
  int pn = 0;
  for (int i = 0; i < 3; ++i) {
    const int j = (i + 1) % 3;
    if (in[i]) poly[pn++] = vs[i];
    if (in[i] != in[j]) poly[pn++] = lerp_v(vs[i], vs[j]);
  }
  if (pn == 3) {
    out_tris[0] = poly[0], out_tris[1] = poly[1], out_tris[2] = poly[2];
    return 1;
  }
  if (pn == 4) {
    out_tris[0] = poly[0], out_tris[1] = poly[1], out_tris[2] = poly[2];
    out_tris[3] = poly[0], out_tris[4] = poly[2], out_tris[5] = poly[3];
    return 2;
  }
  return 0;
}

class MinimapStripRasterizer {
 public:
  MinimapStripRasterizer(std::vector<float>& mask, uint32_t size, const DrivingMinimapProjection& proj)
      : mask_(mask),
        size_(size),
        radius_(0.5f * float(size)),
        w0_(std::max(proj.range_m(), 10.0) * kMinimapCotHalfFov),
        w_near_(float(w0_ * 0.15)),
        px_(proj.x()),
        pz_(proj.z()),
        fx_(proj.forward_x()),
        fz_(proj.forward_z()) {}

  void polyline(std::span<const std::array<double, 2>> pts, float size_m, bool pass1_fade, bool cap_start = true,
                bool cap_end = true) {
    // Retail CUIMapRenderer strip half-width is 2 * <Size> (v=-1..+1):
    // Pass 1 soft casing spans |v|=0.5..1.0 and Pass 2 solid fill clips at |v|<=0.5 (+/- <Size>).
    const double half_w = double(size_m) * 2.0;
    build_polyline_strip(pts, half_w, cap_start, cap_end, strip_scratch_);
    const size_t n = strip_scratch_.size();
    if (n < 2u) return;

    clip_l_.resize(n);
    clip_r_.resize(n);
    for (size_t i = 0u; i < n; ++i) {
      const auto& p = strip_scratch_[i];
      clip_l_[i] = project_clip(p.lx, p.lz, p.u, -1.0f);
      clip_r_[i] = project_clip(p.rx, p.rz, p.u, 1.0f);
    }
    for (size_t i = 0u; i + 1u < n; ++i) {
      const ClipVert& a0 = clip_l_[i];
      const ClipVert& a1 = clip_r_[i];
      const ClipVert& b0 = clip_l_[i + 1u];
      const ClipVert& b1 = clip_r_[i + 1u];
      if (quad_culled(a0, a1, b0, b1)) continue;
      raster_clipped_tri(a0, a1, b0, pass1_fade);
      raster_clipped_tri(a1, b1, b0, pass1_fade);
    }
  }

  // Exact retail Xenos 0x01610706 / 0x01600706 blend:
  // RGB = src * src_a + dst * (1 - src_a), A = max(src_a, dst.a).
  void composite_xenos(std::vector<uint8_t>& rgba, MapProfileColor color) {
    if (dirty_x0_ > dirty_x1_ || dirty_y0_ > dirty_y1_) return;
    if (color.a == 0u) {
      for (int y = dirty_y0_; y <= dirty_y1_; ++y) {
        float* row = &mask_[size_t(y) * size_];
        std::fill(row + dirty_x0_, row + dirty_x1_ + 1, 0.0f);
      }
      reset_dirty();
      return;
    }
    const float ca = float(color.a) * (1.0f / 255.0f);
    const float cr = float(color.r), cg = float(color.g), cb = float(color.b);
    for (int y = dirty_y0_; y <= dirty_y1_; ++y) {
      const size_t row_off = size_t(y) * size_;
      for (int x = dirty_x0_; x <= dirty_x1_; ++x) {
        const size_t i = row_off + size_t(x);
        const float m = mask_[i];
        if (m <= 0.0f) continue;
        mask_[i] = 0.0f;
        const float src_a = std::clamp(m * ca, 0.0f, 1.0f);
        const float inv_a = 1.0f - src_a;
        auto* pixel = &rgba[i * 4u];
        pixel[0] = uint8_t(cr * src_a + float(pixel[0]) * inv_a + 0.5f);
        pixel[1] = uint8_t(cg * src_a + float(pixel[1]) * inv_a + 0.5f);
        pixel[2] = uint8_t(cb * src_a + float(pixel[2]) * inv_a + 0.5f);
        const uint8_t sa_u8 = uint8_t(src_a * 255.0f + 0.5f);
        if (sa_u8 > pixel[3]) pixel[3] = sa_u8;
      }
    }
    reset_dirty();
  }

 private:
  ClipVert project_clip(double wx, double wz, float u, float v) const {
    const double dx = wx - px_, dz = wz - pz_;
    const double fwd = dx * fx_ + dz * fz_;
    const double rgt = dx * fz_ - dz * fx_;
    return {float(kMinimapCotHalfFov * rgt), float(kMinimapCotSinPitch * fwd - kMinimapCarNdcY * w0_),
            float(kMinimapCosPitch * fwd + w0_), u, v};
  }

  bool quad_culled(const ClipVert& a0, const ClipVert& a1, const ClipVert& b0, const ClipVert& b1) const {
    if (a0.cw < w_near_ && a1.cw < w_near_ && b0.cw < w_near_ && b1.cw < w_near_) return true;
    const float kMargin = 1.08f;
    if (a0.cx < -kMargin * a0.cw && a1.cx < -kMargin * a1.cw && b0.cx < -kMargin * b0.cw && b1.cx < -kMargin * b1.cw)
      return true;
    if (a0.cx > kMargin * a0.cw && a1.cx > kMargin * a1.cw && b0.cx > kMargin * b0.cw && b1.cx > kMargin * b1.cw)
      return true;
    if (a0.cy < -kMargin * a0.cw && a1.cy < -kMargin * a1.cw && b0.cy < -kMargin * b0.cw && b1.cy < -kMargin * b1.cw)
      return true;
    if (a0.cy > kMargin * a0.cw && a1.cy > kMargin * a1.cw && b0.cy > kMargin * b0.cw && b1.cy > kMargin * b1.cw)
      return true;
    return false;
  }

  void raster_clipped_tri(const ClipVert& v0, const ClipVert& v1, const ClipVert& v2, bool pass1_fade) {
    std::array<ClipVert, 6> clipped{};
    const int ntri = clip_tri_near(v0, v1, v2, w_near_, clipped);
    for (int t = 0; t < ntri; ++t) {
      raster_tri(clipped[size_t(t * 3)], clipped[size_t(t * 3 + 1)], clipped[size_t(t * 3 + 2)], pass1_fade);
    }
  }

  void raster_tri(const ClipVert& v0, const ClipVert& v1, const ClipVert& v2, bool pass1_fade) {
    const float iw0 = 1.0f / v0.cw, iw1 = 1.0f / v1.cw, iw2 = 1.0f / v2.cw;
    const float x0 = radius_ + (v0.cx * iw0) * radius_, y0 = radius_ - (v0.cy * iw0) * radius_;
    const float x1 = radius_ + (v1.cx * iw1) * radius_, y1 = radius_ - (v1.cy * iw1) * radius_;
    const float x2 = radius_ + (v2.cx * iw2) * radius_, y2 = radius_ - (v2.cy * iw2) * radius_;
    const int min_x = std::max(0, int(std::floor(std::min({x0, x1, x2}))));
    const int max_x = std::min(int(size_) - 1, int(std::ceil(std::max({x0, x1, x2}))));
    const int min_y = std::max(0, int(std::floor(std::min({y0, y1, y2}))));
    const int max_y = std::min(int(size_) - 1, int(std::ceil(std::max({y0, y1, y2}))));
    if (min_x > max_x || min_y > max_y) return;

    const float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    const double min_area = 1e-6 * (double(size_) / 256.0);
    if (std::fabs(double(area)) < min_area) return;
    const float inv_a = 1.0f / area;

    const float uw0 = v0.u * iw0, uw1 = v1.u * iw1, uw2 = v2.u * iw2;
    const float vw0 = v0.v * iw0, vw1 = v1.v * iw1, vw2 = v2.v * iw2;
    const float a0 = (y1 - y2) * inv_a, b0 = (x2 - x1) * inv_a;
    const float a1 = (y2 - y0) * inv_a, b1 = (x0 - x2) * inv_a;
    const float a2 = (y0 - y1) * inv_a, b2 = (x1 - x0) * inv_a;
    const float diw_dx = a0 * iw0 + a1 * iw1 + a2 * iw2, diw_dy = b0 * iw0 + b1 * iw1 + b2 * iw2;
    const float duw_dx = a0 * uw0 + a1 * uw1 + a2 * uw2, duw_dy = b0 * uw0 + b1 * uw1 + b2 * uw2;
    const float dvw_dx = a0 * vw0 + a1 * vw1 + a2 * vw2, dvw_dy = b0 * vw0 + b1 * vw1 + b2 * vw2;
    const bool has_u = (v0.u != 0.0f || v1.u != 0.0f || v2.u != 0.0f);

    dirty_x0_ = std::min(dirty_x0_, min_x);
    dirty_x1_ = std::max(dirty_x1_, max_x);
    dirty_y0_ = std::min(dirty_y0_, min_y);
    dirty_y1_ = std::max(dirty_y1_, max_y);

    const float px_start = float(min_x) + 0.5f;
    const int span_x = max_x - min_x;
    const float inv_a0 = (std::fabs(a0) > 1e-12f) ? (1.0f / a0) : 0.0f;
    const float inv_a1 = (std::fabs(a1) > 1e-12f) ? (1.0f / a1) : 0.0f;
    const float inv_a2 = (std::fabs(a2) > 1e-12f) ? (1.0f / a2) : 0.0f;
    auto clip_edge = [](float row_w, float slope, float inv_slope, int& t0, int& t1) {
      constexpr float kEps = -1e-4f;
      if (slope > 1e-12f) {
        const float cut = (kEps - row_w) * inv_slope;
        if (cut > 0.0f) t0 = std::max(t0, int(std::floor(cut)));
      } else if (slope < -1e-12f) {
        const float cut = (kEps - row_w) * inv_slope;
        t1 = std::min(t1, int(std::ceil(cut)));
      } else if (row_w < kEps) {
        t1 = -1;
      }
    };

    for (int y = min_y; y <= max_y; ++y) {
      const float py = float(y) + 0.5f;
      const float w0_row = ((x1 - px_start) * (y2 - py) - (y1 - py) * (x2 - px_start)) * inv_a;
      const float w1_row = ((x2 - px_start) * (y0 - py) - (y2 - py) * (x0 - px_start)) * inv_a;
      const float w2_row = 1.0f - w0_row - w1_row;
      int t0 = 0, t1 = span_x;
      clip_edge(w0_row, a0, inv_a0, t0, t1);
      clip_edge(w1_row, a1, inv_a1, t0, t1);
      clip_edge(w2_row, a2, inv_a2, t0, t1);
      if (t0 > t1) continue;
      const float ft0 = float(t0);
      float w0 = w0_row + a0 * ft0;
      float w1 = w1_row + a1 * ft0;
      const float w2_init = 1.0f - w0 - w1;
      float iw = w0 * iw0 + w1 * iw1 + w2_init * iw2;
      float vw = w0 * vw0 + w1 * vw1 + w2_init * vw2;
      float uw = has_u ? (w0 * uw0 + w1 * uw1 + w2_init * uw2) : 0.0f;
      const size_t row = size_t(y) * size_;
      const int xs0 = min_x + t0;
      const int xs1 = min_x + t1;
      for (int x = xs0; x <= xs1; ++x, w0 += a0, w1 += a1, iw += diw_dx, vw += dvw_dx, uw += duw_dx) {
        const float w2 = 1.0f - w0 - w1;
        if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f || iw <= 1e-7f) continue;
        const float w = 1.0f / iw;
        const float v = vw * w;
        const float dv_dx = (dvw_dx - v * diw_dx) * w;
        const float dv_dy = (dvw_dy - v * diw_dy) * w;
        float grad2 = dv_dx * dv_dx + dv_dy * dv_dy;
        float d = std::fabs(v);
        if (has_u) {
          const float u = uw * w;
          const float du_dx = (duw_dx - u * diw_dx) * w;
          const float du_dy = (duw_dy - u * diw_dy) * w;
          grad2 += du_dx * du_dx + du_dy * du_dy;
          const float neg_u = std::clamp(-u, 0.0f, 1.0f);
          if (neg_u > 0.0f) d = std::sqrt(neg_u * neg_u + v * v);
        }
        // Fast-path Pass 2 (!pass1_fade): skip per-pixel sqrt when strictly outside (cov==0) or deep inside (cov==1).
        float cov = 0.0f;
        if (!pass1_fade) {
          const float edge = 1.0f - 2.0f * d;
          if (edge <= 0.0f && edge * edge >= grad2) continue;
          if (edge > 0.0f && grad2 <= 0.25f && edge * edge >= grad2) {
            mask_[row + size_t(x)] = 1.0f;
            continue;
          }
          const float half_inv_g = (grad2 > 1e-12f) ? (0.5f / std::sqrt(grad2)) : 1e6f;
          cov = std::clamp(half_inv_g, 0.0f, 1.0f) * std::clamp(half_inv_g * edge + 0.5f, 0.0f, 1.0f);
        } else {
          const float edge = 1.0f - 2.0f * d;
          if (d >= 1.0f && edge * edge >= grad2) continue;
          const float half_inv_g = (grad2 > 1e-12f) ? (0.5f / std::sqrt(grad2)) : 1e6f;
          const float clamp_aa = std::clamp(half_inv_g, 0.0f, 1.0f);
          const float crisp = std::clamp(half_inv_g * edge + 0.5f, 0.0f, 1.0f);
          const float outer = 0.75f * std::clamp(2.0f - 2.0f * d, 0.0f, 1.0f);
          cov = clamp_aa * ((1.0f - outer) * crisp + outer);
        }
        if (cov > mask_[row + size_t(x)]) mask_[row + size_t(x)] = cov;
      }
    }
  }

  void reset_dirty() {
    dirty_x0_ = int(size_);
    dirty_y0_ = int(size_);
    dirty_x1_ = -1;
    dirty_y1_ = -1;
  }

  std::vector<float>& mask_;
  uint32_t size_;
  float radius_;
  double w0_;
  float w_near_;
  double px_, pz_, fx_, fz_;
  int dirty_x0_ = int(size_);
  int dirty_y0_ = int(size_);
  int dirty_x1_ = -1;
  int dirty_y1_ = -1;
  std::vector<StripPair> strip_scratch_;
  std::vector<ClipVert> clip_l_;
  std::vector<ClipVert> clip_r_;
};

void gather_contiguous_road_runs(const std::vector<std::pair<int, int>>& segments, std::vector<RoadRun>& runs) {
  runs.clear();
  for (const auto& [ri, seg_i] : segments) {
    if (ri < 0 || seg_i < 0) continue;
    const uint32_t r = uint32_t(ri);
    const uint32_t s = uint32_t(seg_i);
    if (!runs.empty() && runs.back().road_idx == r && runs.back().last_pt == s) {
      runs.back().last_pt = s + 1u;
    } else {
      runs.push_back({r, s, s + 1u});
    }
  }
}

void raster_road_pass(MinimapStripRasterizer& raster, std::vector<uint8_t>& rgba, const traffic::Roads& roads,
                      const DrivingMinimapProjection& proj, const std::vector<RoadRun>& runs,
                      const std::vector<uint32_t>& road_style_masks, std::span<const MapLineSymbolizer> symbols,
                      bool pass1_fade, bool linearize_colors) {
  static thread_local std::vector<std::array<double, 2>> pts_scratch;
  const size_t n = std::min<size_t>(symbols.size(), 32u);
  const double px = proj.x(), pz = proj.z(), fx = proj.forward_x(), fz = proj.forward_z();
  const double w0 = std::max(proj.range_m(), 10.0) * kMinimapCotHalfFov;
  const double min_vis_fwd = -0.55 * w0;
  const double rgt_inv_cot = 1.10 / kMinimapCotHalfFov;
  bool has_pending = false;
  MapProfileColor pending_col{};
  int pending_sort = 0;

  auto flush = [&]() {
    if (!has_pending) return;
    raster.composite_xenos(rgba, resolve_symbol_color(pending_col, linearize_colors));
    has_pending = false;
  };

  for (size_t si = 0u; si < n; ++si) {
    const auto& sym = symbols[si];
    if (sym.fade != pass1_fade || sym.width <= 0.0f) continue;
    if (has_pending && (!same_color(sym.color, pending_col) || (!pass1_fade && sym.sort_order != pending_sort))) {
      flush();
    }
    const uint32_t bit = 1u << si;
    const double pad = double(sym.width) * 4.5 + 4.0;
    bool drew = false;
    for (const auto& run : runs) {
      if ((road_style_masks[run.road_idx] & bit) == 0u) continue;
      const auto& road = roads.roads()[run.road_idx];
      if (run.last_pt >= road.points.size()) continue;
      double fwd_max = -1e30, rgt_min = 1e30, rgt_max = -1e30;
      for (uint32_t k = run.first_pt; k <= run.last_pt; ++k) {
        const double dx = road.points[k].x - px, dz = road.points[k].z - pz;
        const double fwd = dx * fx + dz * fz;
        const double rgt = dx * fz - dz * fx;
        if (fwd > fwd_max) fwd_max = fwd;
        if (rgt < rgt_min) rgt_min = rgt;
        if (rgt > rgt_max) rgt_max = rgt;
      }
      if (fwd_max + pad < min_vis_fwd) continue;
      const double max_rgt = (kMinimapCosPitch * std::max(fwd_max + pad, 0.0) + w0) * rgt_inv_cot + pad;
      if (rgt_min > max_rgt || rgt_max < -max_rgt) continue;
      pts_scratch.clear();
      pts_scratch.reserve(size_t(run.last_pt - run.first_pt + 1u));
      for (uint32_t k = run.first_pt; k <= run.last_pt; ++k) {
        pts_scratch.push_back({road.points[k].x, road.points[k].z});
      }
      const bool cap_start = (run.first_pt == 0u);
      const bool cap_end = (run.last_pt + 1u == road.points.size());
      raster.polyline(pts_scratch, sym.width, pass1_fade, cap_start, cap_end);
      drew = true;
    }
    if (drew) {
      pending_col = sym.color;
      pending_sort = sym.sort_order;
      has_pending = true;
    }
  }
  flush();
}

void feather_minimap(std::vector<uint8_t>& rgba, uint32_t size) {
  const float half = 0.5f * float(size);
  const float outer = half - 1.5f;
  const float fade_width = outer * 0.22f;
  const float inner = outer - fade_width;
  const float inner2 = inner * inner;
  const float outer2 = outer * outer;
  for (uint32_t y = 0; y < size; ++y) {
    const float dy = float(y) + 0.5f - half;
    const float dy2 = dy * dy;
    const size_t row = size_t(y) * size;
    for (uint32_t x = 0; x < size; ++x) {
      auto& alpha = rgba[(row + x) * 4u + 3u];
      if (alpha == 0) continue;
      const float dx = float(x) + 0.5f - half;
      const float d2 = dx * dx + dy2;
      if (d2 <= inner2) continue;
      if (d2 >= outer2) {
        alpha = 0u;
        continue;
      }
      const float fade = std::clamp((outer - std::sqrt(d2)) / fade_width, 0.0f, 1.0f);
      alpha = uint8_t(std::lround(float(alpha) * fade));
    }
  }
}

void raster_barn_find_ellipses(std::vector<uint8_t>& rgba, uint32_t size, const DrivingMinimapProjection& proj,
                               std::span<const MinimapEllipse> ellipses, const MapProfileStyle& style) {
  if (ellipses.empty() || size < 5u) return;
  const double range_m = std::max(proj.range_m(), 10.0);
  // Pre-cull ellipses completely outside the minimap's visible horizon before running the 256x256 loop.
  std::array<MinimapEllipse, 9> visible{};
  size_t vis_n = 0u;
  const double max_reach = range_m * 8.0;
  for (const auto& e : ellipses) {
    if (e.rx <= 1.0f || e.rz <= 1.0f || vis_n >= visible.size()) continue;
    const double lim = max_reach + double(std::max(e.rx, e.rz)) * 1.05;
    const double dx = e.x - proj.x(), dz = e.z - proj.z();
    if (dx * dx + dz * dz <= lim * lim) visible[vis_n++] = e;
  }
  if (vis_n == 0u) return;
  const MapProfileColor fill =
      style.barn_find_ellipse.valid ? style.barn_find_ellipse.fill : MapProfileColor{255, 255, 255, 255};
  // Retail MapProfileMinimap.xml barn_find_region draws ellipse (255,255,255,255) with A=ZERO MAX ONE
  // followed by ellipse_alpha (0,0,0,51) with A=ONE MAX ONE (verified in FH1FRM01 draws #3389/#3390).
  const uint8_t retail_a = (style.barn_find_ellipse.valid && style.barn_find_ellipse.alpha_mask.a > 0u)
                               ? style.barn_find_ellipse.alpha_mask.a
                               : 51u;
  const float fill_a = std::clamp(float(retail_a) / 255.0f, 0.0f, 1.0f);
  const double inv_r = 1.0 / (0.5 * double(size));
  const double w0 = range_m * kMinimapCotHalfFov;
  const double p_x = proj.x(), p_z = proj.z(), fx = proj.forward_x(), fz = proj.forward_z();
  double inv_rx[9]{}, inv_rz[9]{};
  for (size_t ei = 0u; ei < vis_n; ++ei) {
    inv_rx[ei] = 1.0 / double(visible[ei].rx);
    inv_rz[ei] = 1.0 / double(visible[ei].rz);
  }
  for (uint32_t y = 0; y < size; ++y) {
    const double py = (double(y) + 0.5) * inv_r - 1.0;
    const double py2 = py * py;
    if (py2 > 1.02) continue;
    // Fade smoothly well before unproject_radar()'s horizon/far cutoffs so large ellipses never clip flat on top.
    const double denom = kMinimapCotSinPitch + py * kMinimapCosPitch;
    if (denom <= 0.08) continue;
    const double forward = ((kMinimapCarNdcY - py) * w0) / denom;
    if (forward > range_m * 7.5 || forward < -range_m * 1.5) continue;
    const float t_dist = std::clamp(float((range_m * 7.5 - forward) / (range_m * 5.0)), 0.0f, 1.0f);
    const float t_denom = std::clamp(float((denom - 0.08) / 0.28), 0.0f, 1.0f);
    const float hf_raw = t_dist * t_denom;
    const float horizon_fade = hf_raw * hf_raw * (3.0f - 2.0f * hf_raw);
    if (horizon_fade <= 0.001f) continue;
    const double w_clip = std::max(w0 * 0.25, kMinimapCosPitch * forward + w0);
    const double rgt_scale = w_clip / kMinimapCotHalfFov;
    const double base_wx = p_x + forward * fx;
    const double base_wz = p_z + forward * fz;
    const double max_px = std::sqrt(1.02 - py2);
    const int x0 = std::max(0, int(std::floor((1.0 - max_px) / inv_r)));
    const int x1 = std::min(int(size) - 1, int(std::ceil((1.0 + max_px) / inv_r)));
    const size_t row = size_t(y) * size;
    const float alpha_scale = fill_a * horizon_fade * 255.0f;
    for (int x = x0; x <= x1; ++x) {
      const double px = (double(x) + 0.5) * inv_r - 1.0;
      if (px * px + py2 > 1.02) continue;
      const double right = px * rgt_scale;
      const double wx = base_wx + right * fz;
      const double wz = base_wz - right * fx;
      float best_cov = 0.0f;
      for (size_t ei = 0u; ei < vis_n; ++ei) {
        const auto& e = visible[ei];
        const double ex = (wx - e.x) * inv_rx[ei];
        const double ez = (wz - e.z) * inv_rz[ei];
        const double d2 = ex * ex + ez * ez;
        if (d2 >= 1.0609) continue;
        const float cov = std::clamp(float((1.015 - std::sqrt(d2)) / 0.03), 0.0f, 1.0f);
        if (cov > best_cov) best_cov = cov;
      }
      if (best_cov <= 0.0f) continue;
      auto* pix = &rgba[(row + size_t(x)) * 4u];
      pix[0] = fill.r;
      pix[1] = fill.g;
      pix[2] = fill.b;
      pix[3] = uint8_t(std::clamp(best_cov * alpha_scale, 0.0f, 255.0f) + 0.5f);
    }
  }
}

}  // namespace

void raster_driving_minimap(std::vector<uint8_t>& rgba, uint32_t size, const DrivingMinimapProjection& projection,
                            const traffic::Roads* roads, std::span<const race::AiLinePoint> track,
                            std::span<const std::array<double, 2>> route, const MapProfileStyle& style,
                            std::span<const MinimapEllipse> ellipses, bool apply_radial_feather,
                            bool linearize_for_ui4_gamma2) {
  if (size < 5) return;
  rgba.assign(size_t(size) * size * 4, 0);
  // Retail FH1 driving minimap floats transparently over the 3D scene with smooth radial edge fade
  // (no opaque dark disc behind the roads). Barn Find rumour ellipses draw beneath roads (sort_order=21).
  if (!ellipses.empty()) raster_barn_find_ellipses(rgba, size, projection, ellipses, style);
  static thread_local std::vector<float> mask;
  mask.assign(size_t(size) * size, 0.0f);
  MinimapStripRasterizer raster(mask, size, projection);

  static thread_local std::vector<RoadRun> road_runs;
  static thread_local std::vector<uint32_t> road_style_masks;
  static thread_local const traffic::Roads* cached_mask_roads = nullptr;
  static thread_local size_t cached_mask_road_count = 0u;
  static thread_local const MapLineSymbolizer* cached_mask_style_ptr = nullptr;
  static thread_local size_t cached_mask_style_count = 0u;
  const bool have_roads = (roads && !style.roads.empty());
  if (have_roads) {
    const double gather_r = (projection.range_m() < 600.0) ? std::max(projection.range_m() * 6.0, 900.0)
                                                           : std::max(projection.range_m() * 10.0, 1800.0);
    const auto segments = roads->segments_within(projection.x(), projection.z(), gather_r);
    gather_contiguous_road_runs(segments, road_runs);
    const size_t style_n = std::min<size_t>(style.roads.size(), 32u);
    if (cached_mask_roads != roads || cached_mask_road_count != roads->roads().size() ||
        cached_mask_style_ptr != style.roads.data() || cached_mask_style_count != style_n) {
      road_style_masks.assign(roads->roads().size(), 0u);
      for (size_t ri = 0u; ri < roads->roads().size(); ++ri) {
        const auto& rtype = roads->roads()[ri].type;
        uint32_t m = 0u;
        for (size_t si = 0u; si < style_n; ++si) {
          if (shift::core::iequals_ascii(rtype, style.roads[si].filter_value)) m |= (1u << si);
        }
        road_style_masks[ri] = m;
      }
      cached_mask_roads = roads;
      cached_mask_road_count = roads->roads().size();
      cached_mask_style_ptr = style.roads.data();
      cached_mask_style_count = style_n;
    }
  }

  static thread_local std::vector<std::array<double, 2>> track_pts;
  const bool have_track = (track.size() >= 2u && !style.track.empty());
  if (have_track) {
    track_pts.resize(track.size());
    for (size_t i = 0u; i < track.size(); ++i) track_pts[i] = {track[i].x, track[i].z};
  }

  // Exact retail 2-pass rendering (#779 / freeroam.fh1frame #3765..#3812):
  // Pass 1: ALL outer dark casings (line_fade_lr, PS=7006f51743) across ALL roads + track BEFORE any solid fill.
  if (have_roads) {
    raster_road_pass(raster, rgba, *roads, projection, road_runs, road_style_masks, style.roads, /*pass1_fade=*/true,
                     linearize_for_ui4_gamma2);
  }
  if (have_track) {
    for (const auto& symbol : style.track) {
      if (!symbol.fade) continue;
      raster.polyline(track_pts, symbol.width, /*pass1_fade=*/true);
      raster.composite_xenos(rgba, resolve_symbol_color(symbol.color, linearize_for_ui4_gamma2));
    }
  }
  // Pass 2: ALL crisp solid fills (line_coloured_noalpha / line_coloured, PS=2c79ce39a3, clipped to |v|<=0.5).
  if (have_roads) {
    raster_road_pass(raster, rgba, *roads, projection, road_runs, road_style_masks, style.roads, /*pass1_fade=*/false,
                     linearize_for_ui4_gamma2);
  }
  if (have_track) {
    for (const auto& symbol : style.track) {
      if (symbol.fade) continue;
      raster.polyline(track_pts, symbol.width, /*pass1_fade=*/false);
      raster.composite_xenos(rgba, resolve_symbol_color(symbol.color, linearize_for_ui4_gamma2));
    }
  }
  if (route.size() >= 2u && !style.route.empty()) {
    // Retail MapProfileMinimap.xml draws bright green route (74,238,97) directly over dark green track (no casing).
    for (const auto& symbol : style.route) {
      raster.polyline(route, symbol.width, symbol.fade);
      raster.composite_xenos(rgba, resolve_symbol_color(symbol.color, linearize_for_ui4_gamma2));
    }
  }
  if (apply_radial_feather) feather_minimap(rgba, size);
}

}  // namespace carview
