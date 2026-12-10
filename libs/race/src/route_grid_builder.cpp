#include "race/route_grid_builder.h"

#include <algorithm>
#include <cmath>

namespace race {

bool validate_and_ground_owt(const GroundHeightSampler& sampler, double ref_x, double ref_z, AiLineFile& line,
                             double max_start_dist_m) {
  if (line.points.size() < 16u || centre_length(line) < 260.0) return false;
  if (max_start_dist_m > 0.0) {
    const auto& pt0 = line.points.front();
    if (std::hypot(double(pt0.x) - ref_x, double(pt0.z) - ref_z) > max_start_dist_m) return false;
  }
  if (!sampler) return true;
  double hy0 = double(line.points.front().y);
  if (!sampler(double(line.points.front().x), double(line.points.front().z), hy0)) return false;
  int grounded = 0;
  const size_t check_count = std::min<size_t>(line.points.size(), 16u);
  for (size_t i = 0; i < check_count; ++i) {
    double hy = double(line.points[i].y);
    if (sampler(double(line.points[i].x), double(line.points[i].z), hy)) ++grounded;
  }
  if (grounded < int(check_count * 3u / 4u)) return false;
  for (auto& pt : line.points) {
    double hy = double(pt.y);
    if (sampler(double(pt.x), double(pt.z), hy) && std::isfinite(hy)) pt.y = float(hy);
  }
  return true;
}

std::vector<GridSlotPose> build_grid_from_route_slots(const Route& route, size_t total_cars, size_t player_slot_index) {
  std::vector<GridSlotPose> grid;
  const auto slots = route.slots();
  if (slots.size() < 2u || total_cars == 0u) return grid;

  auto to_pose = [](const RouteTransform& t) {
    GridSlotPose g{};
    g.x = t.x;
    g.y = t.y;
    g.z = t.z;
    const double fl = std::hypot(t.fx, t.fz);
    g.heading_rad = (fl > 1e-6) ? std::atan2(t.fx, t.fz) : 0.0;
    return g;
  };

  std::vector<GridSlotPose> ordered;
  ordered.reserve(total_cars);
  for (size_t k = 0; k < total_cars; ++k) {
    if (k < slots.size()) {
      ordered.push_back(to_pose(*slots[k]));
    } else {
      // Extrapolate behind the final authored slot if total_cars exceeds authored count.
      const GridSlotPose& tail = ordered.back();
      const double step_back = 9.0;
      const double lat = (k % 2u == 0u) ? -2.2 : 2.2;
      const double fx = std::sin(tail.heading_rad);
      const double fz = std::cos(tail.heading_rad);
      const double rx = fz;
      const double rz = -fx;
      GridSlotPose extra = tail;
      extra.x -= fx * step_back - rx * lat * 0.25;
      extra.z -= fz * step_back - rz * lat * 0.25;
      ordered.push_back(extra);
    }
  }

  const size_t clamped_player = std::min(player_slot_index, total_cars - 1u);
  grid.reserve(total_cars);
  grid.push_back(ordered[clamped_player]);
  for (size_t k = 0; k < total_cars; ++k) {
    if (k == clamped_player) continue;
    grid.push_back(ordered[k]);
  }
  return grid;
}

double grid_lane_bias(const GridSlotPose& slot, const AiLineFile& line) {
  const auto distance = [&slot](const AiLinePoint& point) { return std::hypot(point.x - slot.x, point.z - slot.z); };
  const auto nearest = std::ranges::min_element(line.points, {}, distance);
  if (nearest == line.points.end()) return 0.0;
  const double width_sq = double(nearest->lx) * nearest->lx + double(nearest->lz) * nearest->lz;
  if (width_sq < 1e-6) return 0.0;
  const double lane = ((slot.x - nearest->x) * nearest->lx + (slot.z - nearest->z) * nearest->lz) / width_sq;
  return std::clamp(lane - nearest->offset, -0.22, 0.22);
}

bool extract_route_start_line(const Route& route, std::array<double, 2>& out_pos_xz,
                              std::array<double, 2>& out_dir_xz) {
  const RouteTransform* tr = route.find("finish_line");
  if (!tr) tr = route.find("route_waypoint_00");
  if (!tr) tr = route.start_gantry_cannon();
  if (!tr) return false;

  double dx = tr->fx;
  double dz = tr->fz;
  const auto slots = route.slots();
  if (!slots.empty()) {
    const double sl = std::hypot(slots[0]->fx, slots[0]->fz);
    if (sl > 1e-6 && (dx * slots[0]->fx + dz * slots[0]->fz) < 0.0) {
      dx = -dx;
      dz = -dz;
    }
  }
  const double len = std::hypot(dx, dz);
  if (len <= 1e-6) return false;
  out_pos_xz = {tr->x, tr->z};
  out_dir_xz = {dx / len, dz / len};
  return true;
}

bool crossed_start_line_forward(const std::array<double, 2>& line_pos_xz, const std::array<double, 2>& line_dir_xz,
                                const std::array<double, 2>& prev_xz, const std::array<double, 2>& cur_xz,
                                double half_width_m) {
  const double fl = std::hypot(line_dir_xz[0], line_dir_xz[1]);
  if (fl <= 1e-6) return false;
  const double fx = line_dir_xz[0] / fl;
  const double fz = line_dir_xz[1] / fl;
  const double rx = fz;
  const double rz = -fx;

  const double s0 = (prev_xz[0] - line_pos_xz[0]) * fx + (prev_xz[1] - line_pos_xz[1]) * fz;
  const double s1 = (cur_xz[0] - line_pos_xz[0]) * fx + (cur_xz[1] - line_pos_xz[1]) * fz;
  if (!(s0 <= 0.0 && s1 >= 0.0 && (s1 - s0 > 1e-6 || s0 < 0.0))) return false;

  const double t = std::clamp(-s0 / std::max(1e-9, s1 - s0), 0.0, 1.0);
  const double cx = prev_xz[0] + (cur_xz[0] - prev_xz[0]) * t;
  const double cz = prev_xz[1] + (cur_xz[1] - prev_xz[1]) * t;
  const double lat = std::fabs((cx - line_pos_xz[0]) * rx + (cz - line_pos_xz[1]) * rz);
  return lat <= std::max(2.0, half_width_m);
}

void ground_grid_poses(std::vector<GridSlotPose>& grid, const GroundHeightSampler& sampler) {
  if (!sampler) return;
  for (auto& g : grid) {
    double hit_y = g.y;
    if (sampler(g.x, g.z, hit_y) && std::isfinite(hit_y)) {
      g.y = hit_y;
    }
  }
}

}  // namespace race
