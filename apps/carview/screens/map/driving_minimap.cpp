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
  const double depth = std::max(range_m_ * 0.45, range_m_ * 1.95 + forward * 0.695);
  const float scale = float(range_m_ * 1.95 / depth);
  const float unit = pixels_per_meter(1.0f) * scale;
  return {float(right) * unit, -float(forward * 0.64) * unit, scale};
}

std::array<float, 2> DrivingMinimapProjection::to_radar(MinimapPoint point, float cx, float cy, float radius) const {
  return {cx + point.x * radius, cy + point.y * radius};
}

float DrivingMinimapProjection::pixels_per_meter(float radius) const {
  return radius * (106.0f / 112.0f) / float(range_m_);
}

namespace {

class MinimapStrokeMask {
 public:
  MinimapStrokeMask(std::vector<float>& mask, uint32_t size, const DrivingMinimapProjection& projection)
      : mask_(mask), size_(size), radius_(0.5f * float(size)), projection_(projection) {}

  void segment(double ax, double az, double bx, double bz, const MapLineSymbolizer& symbol, float boost) {
    const auto pa = projection_.project(ax, az);
    const auto pb = projection_.project(bx, bz);
    const auto a = projection_.to_radar(pa, radius_, radius_, radius_);
    const auto b = projection_.to_radar(pb, radius_, radius_, radius_);
    const float width = symbol.width * boost * projection_.pixels_per_meter(radius_) * (pa.scale + pb.scale) * 0.5f;
    raster_map_line_mask(mask_, int(size_), int(size_), a[0], a[1], b[0], b[1], width, symbol.fade ? 3.2 : 1.2);
  }

  void composite(std::vector<uint8_t>& rgba, MapProfileColor color) {
    if (color.a == 0) {
      std::fill(mask_.begin(), mask_.end(), 0.0f);
      return;
    }
    const uint8_t channels[] = {color.r, color.g, color.b};
    for (size_t i = 0; i < mask_.size(); ++i) {
      const float src_alpha = mask_[i] * (float(color.a) / 255.0f);
      if (src_alpha <= 0.0f) continue;
      mask_[i] = 0.0f;
      auto* pixel = &rgba[i * 4];
      const float remain = (1.0f - src_alpha) * (float(pixel[3]) / 255.0f);
      const float alpha = src_alpha + remain;
      for (size_t c = 0; c < 3; ++c)
        pixel[c] = uint8_t(std::lround((channels[c] * src_alpha + pixel[c] * remain) / alpha));
      pixel[3] = uint8_t(std::lround(alpha * 255.0f));
    }
  }

 private:
  std::vector<float>& mask_;
  uint32_t size_;
  float radius_;
  const DrivingMinimapProjection& projection_;
};

void fill_minimap_backdrop(std::vector<uint8_t>& rgba, uint32_t size) {
  const float half = 0.5f * float(size);
  const float outer = half - 2.0f;
  for (uint32_t y = 0; y < size; ++y) {
    const float dy = float(y) + 0.5f - half;
    for (uint32_t x = 0; x < size; ++x) {
      const float dx = float(x) + 0.5f - half;
      const float r = std::sqrt(dx * dx + dy * dy) / outer;
      if (r >= 1.0f) continue;
      const float a = (r < 0.64f) ? 1.0f : std::clamp((1.0f - r) / 0.36f, 0.0f, 1.0f);
      uint8_t* p = &rgba[(size_t(y) * size + x) * 4u];
      p[0] = 10u;
      p[1] = 14u;
      p[2] = 20u;
      p[3] = uint8_t(std::lround(158.0f * a * a));
    }
  }
}

void feather_minimap(std::vector<uint8_t>& rgba, uint32_t size) {
  const float half = 0.5f * float(size);
  const float outer = half - 2.0f;
  const float fade_width = outer * 0.42f;
  for (uint32_t y = 0; y < size; ++y) {
    const float dy = float(y) + 0.5f - half;
    for (uint32_t x = 0; x < size; ++x) {
      auto& alpha = rgba[(size_t(y) * size + x) * 4 + 3];
      if (alpha == 0) continue;
      const float dx = float(x) + 0.5f - half;
      const float fade = std::clamp((outer - std::sqrt(dx * dx + dy * dy)) / fade_width, 0.0f, 1.0f);
      alpha = uint8_t(std::lround(float(alpha) * fade));
    }
  }
}

}  // namespace

void raster_driving_minimap(std::vector<uint8_t>& rgba, uint32_t size, const DrivingMinimapProjection& projection,
                            const traffic::Roads* roads, std::span<const race::AiLinePoint> track,
                            std::span<const std::array<double, 2>> route, const MapProfileStyle& style) {
  if (size < 5) return;
  rgba.assign(size_t(size) * size * 4, 0);
  fill_minimap_backdrop(rgba, size);
  static thread_local std::vector<float> mask;
  mask.assign(size_t(size) * size, 0.0f);
  MinimapStrokeMask stroke(mask, size, projection);
  if (roads && !style.roads.empty()) {
    const auto segments = roads->segments_within(projection.x(), projection.z(), projection.range_m() * 2.5);
    for (const auto& symbol : style.roads) {
      for (const auto& [ri, si] : segments) {
        const auto& road = roads->roads()[size_t(ri)];
        if (!shift::core::iequals_ascii(road.type, symbol.filter_value)) continue;
        const auto& a = road.points[size_t(si)];
        const auto& b = road.points[size_t(si) + 1];
        stroke.segment(a.x, a.z, b.x, b.z, symbol, symbol.fade ? 1.95f : 1.65f);
      }
      stroke.composite(rgba, symbol.color);
    }
  }
  for (const auto& symbol : style.track) {
    for (size_t i = 1; i < track.size(); ++i)
      stroke.segment(track[i - 1].x, track[i - 1].z, track[i].x, track[i].z, symbol, symbol.fade ? 1.35f : 1.05f);
    stroke.composite(rgba, symbol.color);
  }
  for (const auto& symbol : style.route) {
    for (size_t i = 1; i < route.size(); ++i)
      stroke.segment(route[i - 1][0], route[i - 1][1], route[i][0], route[i][1], symbol, 0.96f);
    stroke.composite(rgba, symbol.color);
  }
  feather_minimap(rgba, size);
}

}  // namespace carview
