#include "screens/map/driving_minimap.h"

#include <algorithm>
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

class MinimapStrokeMask {
 public:
  MinimapStrokeMask(std::vector<float>& mask, uint32_t size, const DrivingMinimapProjection& projection)
      : mask_(mask), size_(size), radius_(0.5f * float(size)), projection_(projection) {}

  void segment(double ax, double az, double bx, double bz, const MapLineSymbolizer& symbol, float boost) {
    const double cull_r = std::max(projection_.range_m() * 4.5, 650.0);
    const double px = projection_.x(), pz = projection_.z();
    if ((ax < px - cull_r && bx < px - cull_r) || (ax > px + cull_r && bx > px + cull_r) ||
        (az < pz - cull_r && bz < pz - cull_r) || (az > pz + cull_r && bz > pz + cull_r)) {
      return;
    }
    // Subdivide only long segments (> 48 m, max 4 steps) so perspective foreshortening curves smoothly without CPU stalls.
    const double dx = bx - ax, dz = bz - az;
    const double len2 = dx * dx + dz * dz;
    const int steps = (len2 > 48.0 * 48.0) ? std::clamp(int(std::ceil(std::sqrt(len2) / 48.0)), 2, 4) : 1;
    for (int s = 0; s < steps; ++s) {
      const double t0 = double(s) / double(steps);
      const double t1 = double(s + 1) / double(steps);
      const double x0 = ax + (bx - ax) * t0, z0 = az + (bz - az) * t0;
      const double x1 = ax + (bx - ax) * t1, z1 = az + (bz - az) * t1;
      const auto pa = projection_.project(x0, z0);
      const auto pb = projection_.project(x1, z1);
      if (std::min(pa.x, pb.x) > 1.35f || std::max(pa.x, pb.x) < -1.35f || std::min(pa.y, pb.y) > 1.35f ||
          std::max(pa.y, pb.y) < -1.35f) {
        continue;
      }
      const auto a = projection_.to_radar(pa, radius_, radius_, radius_);
      const auto b = projection_.to_radar(pb, radius_, radius_, radius_);
      const float width =
          symbol.width * 2.0f * boost * projection_.pixels_per_meter(radius_) * (pa.scale + pb.scale) * 0.5f;
      const double feather = (symbol.fade ? 3.2 : 1.2) * (double(size_) / 256.0);
      const float pad = width * 0.5f + std::max(0.5f, float(feather * 0.5));
      const int sx0 = std::max(0, int(std::floor(std::min(a[0], b[0]) - pad)));
      const int sx1 = std::min(int(size_) - 1, int(std::ceil(std::max(a[0], b[0]) + pad)));
      const int sy0 = std::max(0, int(std::floor(std::min(a[1], b[1]) - pad)));
      const int sy1 = std::min(int(size_) - 1, int(std::ceil(std::max(a[1], b[1]) + pad)));
      if (sx0 > sx1 || sy0 > sy1) continue;
      dirty_x0_ = std::min(dirty_x0_, sx0);
      dirty_x1_ = std::max(dirty_x1_, sx1);
      dirty_y0_ = std::min(dirty_y0_, sy0);
      dirty_y1_ = std::max(dirty_y1_, sy1);
      raster_map_line_mask(mask_, int(size_), int(size_), a[0], a[1], b[0], b[1], width, feather);
    }
  }

  void polyline(std::span<const std::array<double, 2>> pts, const MapLineSymbolizer& symbol, float boost) {
    if (pts.size() < 2u) return;
    double last_x = pts[0][0], last_z = pts[0][1];
    auto last_p = projection_.project(last_x, last_z);
    auto last_r = projection_.to_radar(last_p, radius_, radius_, radius_);
    const size_t n = pts.size();
    for (size_t i = 1u; i < n; ++i) {
      const double cx = pts[i][0], cz = pts[i][1];
      const auto cp = projection_.project(cx, cz);
      const auto cr = projection_.to_radar(cp, radius_, radius_, radius_);
      const float dpx = cr[0] - last_r[0], dpy = cr[1] - last_r[1];
      if (i + 1u < n && (dpx * dpx + dpy * dpy) < 2.25f) continue;
      segment(last_x, last_z, cx, cz, symbol, boost);
      last_x = cx;
      last_z = cz;
      last_r = cr;
    }
  }

  void composite(std::vector<uint8_t>& rgba, MapProfileColor color) {
    if (dirty_x0_ > dirty_x1_ || dirty_y0_ > dirty_y1_) return;
    if (color.a == 0) {
      for (int y = dirty_y0_; y <= dirty_y1_; ++y) {
        float* row = &mask_[size_t(y) * size_];
        std::fill(row + dirty_x0_, row + dirty_x1_ + 1, 0.0f);
      }
      reset_dirty();
      return;
    }
    const float inv255 = 1.0f / 255.0f;
    const float ca = float(color.a) * inv255;
    const float cr = float(color.r), cg = float(color.g), cb = float(color.b);
    for (int y = dirty_y0_; y <= dirty_y1_; ++y) {
      const size_t row_off = size_t(y) * size_;
      for (int x = dirty_x0_; x <= dirty_x1_; ++x) {
        const size_t i = row_off + size_t(x);
        const float m = mask_[i];
        if (m <= 0.0f) continue;
        mask_[i] = 0.0f;
        const float src_alpha = m * ca;
        auto* pixel = &rgba[i * 4];
        const float remain = (1.0f - src_alpha) * (float(pixel[3]) * inv255);
        const float alpha = src_alpha + remain;
        const float inv_alpha = 1.0f / alpha;
        pixel[0] = uint8_t(std::lround((cr * src_alpha + float(pixel[0]) * remain) * inv_alpha));
        pixel[1] = uint8_t(std::lround((cg * src_alpha + float(pixel[1]) * remain) * inv_alpha));
        pixel[2] = uint8_t(std::lround((cb * src_alpha + float(pixel[2]) * remain) * inv_alpha));
        pixel[3] = uint8_t(std::lround(alpha * 255.0f));
      }
    }
    reset_dirty();
  }

 private:
  void reset_dirty() {
    dirty_x0_ = int(size_);
    dirty_y0_ = int(size_);
    dirty_x1_ = -1;
    dirty_y1_ = -1;
  }

  std::vector<float>& mask_;
  uint32_t size_;
  float radius_;
  const DrivingMinimapProjection& projection_;
  int dirty_x0_ = int(size_);
  int dirty_y0_ = int(size_);
  int dirty_x1_ = -1;
  int dirty_y1_ = -1;
};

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
  const MapProfileColor fill =
      style.barn_find_ellipse.valid ? style.barn_find_ellipse.fill : MapProfileColor{255, 255, 255, 255};
  // Retail barn_find_boundary draws white ellipse (255,255,255,255) softened by radial minimap fade (~0.88 peak).
  const float fill_a = std::clamp(float(fill.a) / 255.0f, 0.0f, 1.0f) * 0.90f;
  const float inv_r = 1.0f / (0.5f * float(size));
  const double range_m = std::max(proj.range_m(), 10.0);
  const double w0 = range_m * kMinimapCotHalfFov;
  for (uint32_t y = 0; y < size; ++y) {
    const float py = float((double(y) + 0.5) * double(inv_r) - 1.0);
    // Fade smoothly well before unproject_radar()'s horizon/far cutoffs so large ellipses never clip flat on top.
    const double denom = kMinimapCotSinPitch + double(py) * kMinimapCosPitch;
    if (denom <= 0.08) continue;
    const double forward = ((kMinimapCarNdcY - double(py)) * w0) / denom;
    if (forward > range_m * 7.5 || forward < -range_m * 1.5) continue;
    const float t_dist = std::clamp(float((range_m * 7.5 - forward) / (range_m * 5.0)), 0.0f, 1.0f);
    const float t_denom = std::clamp(float((denom - 0.08) / 0.28), 0.0f, 1.0f);
    const float hf_raw = t_dist * t_denom;
    const float horizon_fade = hf_raw * hf_raw * (3.0f - 2.0f * hf_raw);
    if (horizon_fade <= 0.001f) continue;
    const size_t row = size_t(y) * size;
    for (uint32_t x = 0; x < size; ++x) {
      const float px = float((double(x) + 0.5) * double(inv_r) - 1.0);
      if (px * px + py * py > 1.02f) continue;
      double wx = 0.0, wz = 0.0;
      if (!proj.unproject_radar(px, py, wx, wz)) continue;
      float best_cov = 0.0f;
      for (const auto& e : ellipses) {
        if (e.rx <= 1.0f || e.rz <= 1.0f) continue;
        const double ex = (wx - e.x) / double(e.rx);
        const double ez = (wz - e.z) / double(e.rz);
        const double d = std::sqrt(ex * ex + ez * ez);
        if (d < 1.03) {
          const float cov = std::clamp(float((1.015 - d) / 0.03), 0.0f, 1.0f);
          best_cov = std::max(best_cov, cov);
        }
      }
      if (best_cov <= 0.0f) continue;
      auto* pix = &rgba[(row + x) * 4u];
      const float sa = best_cov * fill_a * horizon_fade;
      pix[0] = uint8_t(std::lround(float(fill.r)));
      pix[1] = uint8_t(std::lround(float(fill.g)));
      pix[2] = uint8_t(std::lround(float(fill.b)));
      pix[3] = uint8_t(std::lround(std::clamp(sa, 0.0f, 1.0f) * 255.0f));
    }
  }
}

}  // namespace

void raster_driving_minimap(std::vector<uint8_t>& rgba, uint32_t size, const DrivingMinimapProjection& projection,
                            const traffic::Roads* roads, std::span<const race::AiLinePoint> track,
                            std::span<const std::array<double, 2>> route, const MapProfileStyle& style,
                            std::span<const MinimapEllipse> ellipses) {
  if (size < 5) return;
  rgba.assign(size_t(size) * size * 4, 0);
  // Retail FH1 driving minimap floats transparently over the 3D scene with smooth radial edge fade
  // (no opaque dark disc behind the roads). Barn Find rumour ellipses draw beneath roads (sort_order=21).
  if (!ellipses.empty()) raster_barn_find_ellipses(rgba, size, projection, ellipses, style);
  static thread_local std::vector<float> mask;
  mask.assign(size_t(size) * size, 0.0f);
  MinimapStrokeMask stroke(mask, size, projection);
  if (roads && !style.roads.empty()) {
    const double gather_r = std::max(projection.range_m() * 4.5, 650.0);
    const auto segments = roads->segments_within(projection.x(), projection.z(), gather_r);
    const size_t style_n = std::min<size_t>(style.roads.size(), 32u);
    static thread_local const traffic::Roads* cached_roads = nullptr;
    static thread_local size_t cached_road_count = 0u;
    static thread_local size_t cached_style_n = 0u;
    static thread_local std::vector<uint32_t> road_style_masks;
    if (cached_roads != roads || cached_road_count != roads->roads().size() || cached_style_n != style_n) {
      cached_roads = roads;
      cached_road_count = roads->roads().size();
      cached_style_n = style_n;
      road_style_masks.assign(cached_road_count, 0u);
      for (size_t ri = 0u; ri < cached_road_count; ++ri) {
        const auto& rtype = roads->roads()[ri].type;
        uint32_t m = 0u;
        for (size_t si = 0u; si < style_n; ++si) {
          if (shift::core::iequals_ascii(rtype, style.roads[si].filter_value)) m |= (1u << si);
        }
        road_style_masks[ri] = m;
      }
    }
    for (size_t si = 0; si < style_n; ++si) {
      const uint32_t bit = 1u << si;
      const auto& symbol = style.roads[si];
      bool drew = false;
      for (size_t idx = 0; idx < segments.size(); ++idx) {
        const size_t ri = size_t(segments[idx].first);
        if ((road_style_masks[ri] & bit) == 0u) continue;
        const auto& road = roads->roads()[ri];
        const size_t pt_i = size_t(segments[idx].second);
        const auto& a = road.points[pt_i];
        const auto& b = road.points[pt_i + 1];
        stroke.segment(a.x, a.z, b.x, b.z, symbol, symbol.fade ? 1.05f : 1.0f);
        drew = true;
      }
      if (drew) stroke.composite(rgba, symbol.color);
    }
  }
  if (track.size() >= 2u && !style.track.empty()) {
    static thread_local std::vector<std::array<double, 2>> track_pts;
    track_pts.resize(track.size());
    for (size_t i = 0u; i < track.size(); ++i) track_pts[i] = {track[i].x, track[i].z};
    for (const auto& symbol : style.track) {
      stroke.polyline(track_pts, symbol, symbol.fade ? 1.15f : 1.00f);
      stroke.composite(rgba, symbol.color);
    }
  }
  if (route.size() >= 2u && !style.route.empty()) {
    // Retail MapProfileMinimap.xml draws bright green route (74,238,97) directly over dark green track (no casing).
    for (const auto& symbol : style.route) {
      stroke.polyline(route, symbol, 1.0f);
      stroke.composite(rgba, symbol.color);
    }
  }
  feather_minimap(rgba, size);
}

}  // namespace carview
