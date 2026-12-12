// Title-agnostic linear world-space (wx, wz) <-> normalized map UV [0..1] projection.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace carview {

struct WorldMapBounds {
  double west_x = 0.0;
  double width_x = 1.0;
  double north_z = 0.0;
  double height_z = 1.0;
};

inline bool world_to_map_uv(const WorldMapBounds& b, double wx, double wz, float& out_u, float& out_v) {
  if (!std::isfinite(wx) || !std::isfinite(wz) || !(b.width_x > 0.0) || !(b.height_z > 0.0)) return false;
  out_u = float((wx - b.west_x) / b.width_x);
  out_v = float((b.north_z - wz) / b.height_z);
  return true;
}

inline bool map_uv_to_world(const WorldMapBounds& b, float u, float v, double& out_wx, double& out_wz) {
  if (!std::isfinite(u) || !std::isfinite(v) || !(b.width_x > 0.0) || !(b.height_z > 0.0)) return false;
  out_wx = b.west_x + double(u) * b.width_x;
  out_wz = b.north_z - double(v) * b.height_z;
  return true;
}

inline std::array<float, 2> map_uv_to_screen(const std::array<float, 4>& viewport, float u, float v, float width,
                                             float height) {
  return {(u - viewport[0]) / std::max(1e-4f, viewport[2] - viewport[0]) * width,
          (v - viewport[1]) / std::max(1e-4f, viewport[3] - viewport[1]) * height};
}

}  // namespace carview
