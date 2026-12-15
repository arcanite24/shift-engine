#include "race/route_grid_builder.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "traffic/roads.h"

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

  if (total_cars == 1u) {
    const auto& pole = *slots.front();
    const double yaw = std::hypot(pole.fx, pole.fz) > 1e-6 ? std::atan2(pole.fx, pole.fz) : 0.0;
    return {GridSlotPose{pole.x, pole.y, pole.z, yaw}};
  }

  const size_t authored_rows = slots.size() / 2u;
  const auto row_heading = [&slots, authored_rows](size_t row) {
    const size_t front = 2u * (row == 0u ? row : row - 1u);
    const size_t back = 2u * std::min(row + 1u, authored_rows - 1u);
    const double dx = (slots[front]->x - slots[back]->x) + (slots[front + 1u]->x - slots[back + 1u]->x);
    const double dz = (slots[front]->z - slots[back]->z) + (slots[front + 1u]->z - slots[back + 1u]->z);
    return std::hypot(dx, dz) > 1e-6 ? std::atan2(dx, dz) : std::atan2(slots[2u * row]->fx, slots[2u * row]->fz);
  };
  const auto extend_column = [](GridSlotPose pose) {
    pose.x -= std::sin(pose.heading_rad) * 18.0;
    pose.z -= std::cos(pose.heading_rad) * 18.0;
    return pose;
  };
  std::vector<GridSlotPose> ordered;
  ordered.reserve(total_cars);
  double side = 1.0;
  for (size_t k = 0; k < total_cars; k += 2u) {
    if (k >= slots.size()) {
      ordered.push_back(extend_column(ordered[k - 2u]));
      if (k + 1u < total_cars) ordered.push_back(extend_column(ordered[k - 1u]));
      continue;
    }

    GridSlotPose first{slots[k]->x, slots[k]->y, slots[k]->z};
    const auto* companion = k + 1u < slots.size() ? slots[k + 1u] : nullptr;
    auto second = companion ? GridSlotPose{companion->x, companion->y, companion->z} : extend_column(ordered[k - 1u]);
    // Adjacent row centres describe the launch corridor even when slot facings point into a bend.
    first.heading_rad = second.heading_rad = row_heading(std::min(k / 2u, authored_rows - 1u));
    const double right_x = std::cos(first.heading_rad);
    const double right_z = -std::sin(first.heading_rad);
    const double gap = (second.x - first.x) * right_x + (second.z - first.z) * right_z;
    if (k == 0u && gap < 0.0) side = -1.0;
    // Keep the authored midpoint and longitudinal stagger when adjusting the column gap.
    const double shift = (side * std::clamp(side * gap, 3.0, 4.0) - gap) * 0.5;
    first.x -= shift * right_x;
    first.z -= shift * right_z;
    second.x += shift * right_x;
    second.z += shift * right_z;
    ordered.push_back(first);
    if (k + 1u < total_cars) ordered.push_back(second);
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
  return std::clamp(lane, -0.65, 0.65);
}

static RouteTransform terminal_node(const RouteTransform& waypoint, const traffic::Roads* roads) {
  if (!roads) return waypoint;
  RouteTransform terminal = waypoint;
  double best = std::numeric_limits<double>::infinity();
  for (const auto& road : roads->roads()) {
    if (!road.drivable) continue;
    for (const auto& p : road.points) {
      const double distance = std::hypot(p.x - waypoint.x, p.y - waypoint.y, p.z - waypoint.z);
      if (distance >= best) continue;
      best = distance;
      terminal.x = p.x;
      terminal.y = p.y;
      terminal.z = p.z;
    }
  }
  return terminal;
}

void align_racing_line_to_route(const Route& route, AiLineFile& line, const traffic::Roads* roads) {
  const auto* finish = route.find("finish_line");
  auto& points = line.points;
  if (!finish || points.size() < 2) return;
  const auto nearest = [&](auto from, const RouteTransform& transform) {
    return std::ranges::min_element(from, points.end(), {}, [&transform](const AiLinePoint& point) {
      return std::hypot(point.x - transform.x, point.y - transform.y, point.z - transform.z);
    });
  };
  const auto slots = route.slots();
  // Some multi-segment OWTM v2 circuits store closed=0 in the header even though the spline
  // closes back on itself and finish_line sits at the start grid rather than the far end.
  if (!line.closed && points.size() >= 16u && !slots.empty()) {
    const double end_gap = std::hypot(double(points.front().x) - double(points.back().x),
                                      double(points.front().z) - double(points.back().z));
    const double grid_to_finish = std::hypot(slots.front()->x - finish->x, slots.front()->z - finish->z);
    if (end_gap < 25.0 && grid_to_finish < 150.0 && centre_length(line) > 400.0) {
      line.closed = true;
    }
  }
  if (line.closed) {
    std::rotate(points.begin(), nearest(points.begin(), *finish), points.end());
    return;
  }
  if (slots.empty()) return;
  const auto first = nearest(points.begin(), *slots.back());
  const auto last = nearest(first, *finish);
  if (first == last) return;
  if (last + 1 != points.end() && last + 2 != points.end()) {
    // Use the unflagged route continuation for steering. The OWT can extend
    // kilometres beyond the final navigation waypoint.
    const auto waypoints = route.waypoints();
    if (!waypoints.empty() && !waypoints.back()->is_checkpoint) {
      const auto terminal = nearest(last, terminal_node(*waypoints.back(), roads));
      if (terminal > last + 1) line.runout.assign(last + 2, terminal + 1);
    }
    points.erase(last + 2, points.end());
  }
  if (first != points.begin()) points.erase(points.begin(), first - 1);
}

void fit_checkpoint_gates_to_spline(const std::vector<AiLinePoint>& points, const std::vector<double>& cum_s,
                                    bool closed, std::vector<CheckpointGate>& gates, std::vector<double>& out_gate_s) {
  out_gate_s.clear();
  if (points.empty() || cum_s.size() != points.size() || gates.empty()) return;
  const size_t npts = points.size();
  out_gate_s.reserve(gates.size());

  auto spline_tangent_xz = [&](size_t idx, double& tx, double& tz) -> bool {
    const size_t next = (idx + 1u < npts) ? (idx + 1u) : (closed ? 0u : idx);
    const size_t prev = (idx > 0u) ? (idx - 1u) : (closed ? (npts - 1u) : 0u);
    tx = double(points[next].x) - double(points[prev].x);
    tz = double(points[next].z) - double(points[prev].z);
    const double len = std::hypot(tx, tz);
    if (len <= 1e-6) return false;
    tx /= len;
    tz /= len;
    return true;
  };

  size_t prev_idx = 0u;
  for (size_t gi = 0u; gi < gates.size(); ++gi) {
    auto& g = gates[gi];
    size_t best_idx = 0u;
    double best_score = std::numeric_limits<double>::infinity();
    for (size_t i = 0u; i < npts; ++i) {
      const double dist = std::hypot(double(points[i].x) - g.x, double(points[i].z) - g.z);
      double penalty = 0.0;
      double tx = 0.0, tz = 0.0;
      if (spline_tangent_xz(i, tx, tz)) {
        const double dot = tx * g.dir_x + tz * g.dir_z;
        if (dot < 0.0) penalty += 60.0;
      }
      if (gi > 0u && !g.is_finish && i < prev_idx) penalty += 15.0;
      const double score = dist + penalty;
      if (score < best_score) {
        best_score = score;
        best_idx = i;
      }
    }
    prev_idx = best_idx;
    out_gate_s.push_back(cum_s[best_idx]);

    const auto& pb = points[best_idx];
    const double nearest_dist = std::hypot(double(pb.x) - g.x, double(pb.z) - g.z);
    const double owt_hw = std::hypot(double(pb.lx), double(pb.lz));
    if (nearest_dist >= 35.0 || owt_hw <= 1e-3) continue;

    const double fx = g.dir_x, fz = g.dir_z;
    const double rx = fz, rz = -fx;
    double req_hw = g.half_width_m;
    const double center_lat = std::fabs((double(pb.x) - g.x) * rx + (double(pb.z) - g.z) * rz);
    req_hw = std::max(req_hw, center_lat + owt_hw + 1.5);

    constexpr double kLaneScales[3] = {-1.0, 0.0, 1.0};
    for (double lane_s : kLaneScales) {
      for (int off = -8; off < 8; ++off) {
        int i0 = int(best_idx) + off;
        int i1 = i0 + 1;
        if (closed) {
          i0 = (i0 % int(npts) + int(npts)) % int(npts);
          i1 = (i1 % int(npts) + int(npts)) % int(npts);
        } else if (i0 < 0 || i1 >= int(npts)) {
          continue;
        }
        const auto& a = points[size_t(i0)];
        const auto& b = points[size_t(i1)];
        const double x0 = double(a.x) + double(a.lx) * lane_s;
        const double z0 = double(a.z) + double(a.lz) * lane_s;
        const double x1 = double(b.x) + double(b.lx) * lane_s;
        const double z1 = double(b.z) + double(b.lz) * lane_s;
        const double s0 = (x0 - g.x) * fx + (z0 - g.z) * fz;
        const double s1 = (x1 - g.x) * fx + (z1 - g.z) * fz;
        if (!(s0 <= 0.0 && s1 >= 0.0 && s1 - s0 > 1e-6)) continue;
        const double t = -s0 / (s1 - s0);
        const double cx = x0 + (x1 - x0) * t;
        const double cz = z0 + (z1 - z0) * t;
        const double clat = std::fabs((cx - g.x) * rx + (cz - g.z) * rz);
        if (clat < 45.0) req_hw = std::max(req_hw, clat + 1.5);
      }
    }
    g.half_width_m = req_hw;
  }
}

std::vector<CheckpointGate> route_checkpoint_gates(const Route& route, double width_scale) {
  const auto* finish = route.find("finish_line");
  if (!finish) return {};
  std::vector<CheckpointGate> gates;
  for (const auto* point : route.waypoints()) {
    if (!point->is_checkpoint) continue;
    const double len = std::hypot(point->fx, point->fz);
    if (!(len > 0.0)) return {};
    if (!point->width) return {};
    const double half_width_m = *point->width * width_scale;
    if (!std::isfinite(half_width_m) || half_width_m <= 0.0) return {};
    gates.push_back({static_cast<uint32_t>(gates.size()), point->x, point->y, point->z, point->fx / len,
                     point->fz / len, half_width_m, false});
  }
  if (gates.empty()) return {};
  auto& last = gates.back();
  if (last.x != finish->x || last.y != finish->y || last.z != finish->z) return {};
  last.is_finish = true;
  return gates;
}

void align_finish_checkpoint(const Route& route, CheckpointGate& gate) {
  const auto* finish = route.find("finish_line");
  if (!finish) return;
  gate.x = finish->x;
  gate.y = finish->y;
  gate.z = finish->z;
  if (std::hypot(finish->fx, finish->fz) <= 1e-6) return;
  const double sign = finish->fx * gate.dir_x + finish->fz * gate.dir_z < 0.0 ? -1.0 : 1.0;
  gate.dir_x = sign * finish->fx;
  gate.dir_z = sign * finish->fz;
}

std::vector<std::array<double, 2>> load_route_polyline_xz(const shift::vfs::VirtualFileSystem& vfs, int route_id,
                                                          std::string_view world, std::string_view ribbon) {
  AiLineFile line;
  if (route_id <= 0 || !load_owt_route(vfs, route_id, world, ribbon, {}, line, nullptr) || line.points.size() < 2)
    return {};
  Route timing;
  if (load_route(vfs, route_id, timing, world, ribbon)) align_racing_line_to_route(timing, line);
  std::vector<std::array<double, 2>> points;
  points.reserve(line.points.size() + size_t(line.closed));
  for (const auto& point : line.points) points.push_back({point.x, point.z});
  if (line.closed) points.push_back(points.front());
  return points;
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
