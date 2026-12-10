#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "drive/driving_line.h"

namespace race {
class IRacingLineProvider;
}
namespace traffic {
class GpsNavigator;
}
namespace world {
struct SkidVertex;
}

namespace carview {

enum class DrivingLineSource { kNone, kRace, kGps };

inline DrivingLineSource driving_line_source(bool race_ready, bool gps_ready) {
  if (race_ready) return DrivingLineSource::kRace;
  return gps_ready ? DrivingLineSource::kGps : DrivingLineSource::kNone;
}

inline double local_driving_line_progress(const drive::RacingLine& line, const drive::Vec3& pos, double hint,
                                          double radius) {
  hint = std::clamp(hint, double(line.dist.front()), line.length());
  return line.nearest(pos.x, pos.z, std::max(double(line.dist.front()), hint - radius),
                      std::min(line.length(), hint + radius));
}

inline bool probe_driving_line_height(const drive::Ground& ground, double x, double z, double hint_y, double max_drop,
                                      double& height, drive::Hit& hit) {
  const double top = hint_y + 2.0;
  if (!ground.raycast({x, top, z}, {0.0, -1.0, 0.0}, max_drop + 2.0, hit) || hit.normal.y < 0.55) return false;
  height = top - hit.distance;
  return true;
}

inline void ground_driving_line_edges(const drive::Ground& ground, drive::DrivingLineSample& sample, double half_width,
                                      double max_drop) {
  const double dx = sample.right_x * half_width;
  const double dz = sample.right_z * half_width;
  double left = sample.y, right = sample.y;
  drive::Hit hit{};
  if (probe_driving_line_height(ground, sample.x - dx, sample.z - dz, sample.y, max_drop, left, hit) &&
      probe_driving_line_height(ground, sample.x + dx, sample.z + dz, sample.y, max_drop, right, hit) &&
      std::abs(right - left) <= 0.70 * half_width) {
    sample.y = float((left + right) * 0.5);
    sample.tilt_dy = float((right - left) / (2.0 * half_width));
  }
}

class DrivingLineOverlay {
 public:
  void build(const race::IRacingLineProvider* race_line, double race_progress_m, const traffic::GpsNavigator* gps,
             const drive::Vehicle& player, const drive::Ground* ground, double time_s, drive::DrivingLineMode mode,
             bool chevrons, std::vector<world::SkidVertex>& out);

 private:
  const race::IRacingLineProvider* race_provider_ = nullptr;
  drive::RacingLine race_line_;
  double race_lap_length_ = 0.0;
  drive::BrakingTable braking_;
  const drive::Vehicle* player_ = nullptr;
  double time_s_ = 0.0;
  drive::DrivingLineSmoother speed_;
};

}  // namespace carview
