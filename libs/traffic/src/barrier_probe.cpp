#include "traffic/population.h"

#include <algorithm>
#include <cmath>

#include "drive/vehicle.h"

namespace traffic {

bool lane_blocked_by_barrier(const P3& origin, double dir_x, double dir_z, double distance_m, double* out_dist) {
  const drive::Ground* wg = active_wall_ground();
  if (!wg || !(distance_m > 0.2)) return false;
  const double len = std::hypot(dir_x, dir_z);
  if (!(len > 1e-5)) return false;
  const double ux = dir_x / len;
  const double uz = dir_z / len;
  drive::Hit hit{};
  if (!wg->raycast({origin.x, origin.y + 0.85, origin.z}, {ux, 0.0, uz}, distance_m, hit)) return false;
  if (std::fabs(hit.normal.y) >= 0.55) return false;
  const double nlen = std::hypot(hit.normal.x, hit.normal.z);
  if (nlen <= 1e-4) return false;
  // Require the barrier normal to face opposing the lane tangent so parallel
  // guardrails grazing the roadside never trigger false positives.
  const double dot_xz = (hit.normal.x * ux + hit.normal.z * uz) / nlen;
  if (dot_xz > -0.35) return false;
  if (out_dist) *out_dist = hit.distance;
  return true;
}

bool road_branch_blocked_by_barrier(const Road& road, int start_idx, int dir, double probe_m) {
  if (!active_wall_ground() || road.points.size() < 2u || (dir != 1 && dir != -1)) return false;
  const int n = int(road.points.size());
  if (start_idx < 0 || start_idx >= n) return false;
  double walked = 0.0;
  int idx = start_idx;
  for (int steps = 0; steps < 6 && walked < probe_m; ++steps) {
    const int nxt = idx + dir;
    if (nxt < 0 || nxt >= n) break;
    const P3& a = road.points[size_t(idx)];
    const P3& b = road.points[size_t(nxt)];
    const double seg = std::hypot(b.x - a.x, b.z - a.z);
    if (seg > 0.4) {
      const double rem = std::min(seg, probe_m - walked);
      if (lane_blocked_by_barrier(a, (b.x - a.x) / seg, (b.z - a.z) / seg, rem)) return true;
      walked += rem;
    }
    idx = nxt;
  }
  return false;
}

void apply_traffic_barrier_avoidance(Car& car, const Road& road, double fx, double fz, double& target,
                                     bool& emergency_brake) {
  if (car.off_line || !active_wall_ground()) return;
  double bdist = 0.0;
  if (!lane_blocked_by_barrier(car.position, fx, fz, 18.0, &bdist)) return;
  if (bdist <= 9.5 || car.speed < 2.0) {
    if (!road.oneway) {
      car.dir = -car.dir;
      car.heading = std::atan2(-fx, -fz);
      car.speed = std::min(car.speed, 2.0);
    } else {
      car.road = -1;
    }
    target = 0.0;
    emergency_brake = true;
    return;
  }
  const double room = std::max(0.0, bdist - 5.0);
  target = std::min(target, std::sqrt(2.0 * 4.5 * room));
  emergency_brake = true;
}

}  // namespace traffic
