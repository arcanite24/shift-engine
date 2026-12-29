#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace race {
struct AiLinePoint;
}
namespace traffic {
class Roads;
}

namespace carview {
struct MapProfileStyle;

// Exact TU4 HUD minimap perspective camera constants (fov_y = 55 deg, pitch = 20 deg down, car NDC y = -0.313045).
inline constexpr double kMinimapCotHalfFov = 1.92098213;
inline constexpr double kMinimapCosPitch = 0.93969262;
inline constexpr double kMinimapCotSinPitch = 0.65701458;
inline constexpr double kMinimapCarNdcY = 0.313045;
inline constexpr double kMinimapBaseRangeM = 179.778;

struct MinimapPoint {
  float x;  // Right of the player in units of the radar radius.
  float y;  // Below the player in units of the radar radius.
  float scale;
};

class DrivingMinimapProjection {
 public:
  DrivingMinimapProjection(double x, double z, double heading_rad, double range_m);

  MinimapPoint project(double x, double z) const;
  bool unproject_radar(float rx, float ry, double& out_x, double& out_z) const;
  std::array<float, 2> to_radar(MinimapPoint point, float cx, float cy, float radius) const;
  float pixels_per_meter(float radius) const;
  double x() const { return x_; }
  double z() const { return z_; }
  double forward_x() const { return forward_x_; }
  double forward_z() const { return forward_z_; }
  double range_m() const { return range_m_; }

 private:
  double x_, z_, forward_x_, forward_z_, range_m_;
};

struct MinimapEllipse {
  double x = 0.0;
  double z = 0.0;
  float rx = 0.0f;
  float rz = 0.0f;
};

// Max coverage keeps adjoining or overlapping segments from double-blending.
inline void raster_map_line_mask(std::span<float> mask, int w, int h, double ax, double ay, double bx, double by,
                                 double width, double feather) {
  const float r = float(width * 0.5), hf = std::max(0.5f, float(feather * 0.5));
  const float r_out = r + hf, r_in = std::max(0.0f, r - hf);
  const float r_out2 = r_out * r_out, r_in2 = r_in * r_in;
  const int x0 = std::max(0, int(std::floor(std::min(ax, bx) - r_out)));
  const int x1 = std::min(w - 1, int(std::ceil(std::max(ax, bx) + r_out)));
  const int y0 = std::max(0, int(std::floor(std::min(ay, by) - r_out)));
  const int y1 = std::min(h - 1, int(std::ceil(std::max(ay, by) + r_out)));
  if (x0 > x1 || y0 > y1) return;
  const float fax = float(ax), fay = float(ay);
  const float dx = float(bx - ax), dy = float(by - ay);
  const float len2 = dx * dx + dy * dy;
  const float inv_len2 = len2 > 1e-6f ? (1.0f / len2) : 0.0f;
  const bool use_strip = std::fabs(dy) > 0.5f;
  const float slope = use_strip ? (dx / dy) : 0.0f;
  const float hx = use_strip ? (r_out * std::sqrt(1.0f + slope * slope)) : 0.0f;
  for (int y = y0; y <= y1; ++y) {
    const float py_w = float(y) + 0.5f;
    int rx0 = x0, rx1 = x1;
    if (use_strip) {
      const float x_mid = fax + (py_w - fay) * slope;
      rx0 = std::max(x0, int(std::floor(x_mid - hx)));
      rx1 = std::min(x1, int(std::ceil(x_mid + hx)));
    }
    const float py = py_w - fay;
    const size_t row = size_t(y) * size_t(w);
    for (int x = rx0; x <= rx1; ++x) {
      const float px = float(x) + 0.5f - fax;
      const float t = len2 > 1e-6f ? std::clamp((px * dx + py * dy) * inv_len2, 0.0f, 1.0f) : 0.0f;
      const float ex = px - t * dx, ey = py - t * dy;
      const float d2 = ex * ex + ey * ey;
      if (d2 >= r_out2) continue;
      const float cover = (d2 <= r_in2) ? 1.0f : std::clamp((r_out - std::sqrt(d2)) / (2.0f * hf), 0.0f, 1.0f);
      if (cover > mask[row + size_t(x)]) mask[row + size_t(x)] = cover;
    }
  }
}

void raster_driving_minimap(std::vector<uint8_t>& rgba, uint32_t size, const DrivingMinimapProjection& projection,
                            const traffic::Roads* roads, std::span<const race::AiLinePoint> track,
                            std::span<const std::array<double, 2>> route, const MapProfileStyle& style,
                            std::span<const MinimapEllipse> ellipses = {}, bool apply_radial_feather = true,
                            bool linearize_for_ui4_gamma2 = false);

}  // namespace carview
