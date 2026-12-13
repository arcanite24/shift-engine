#include "world/world_demand.h"

#include <algorithm>
#include <cmath>

namespace world {

WorldDemandPlanner::WorldDemandPlanner(const StreamingPolicy& policy) : policy_(policy) {}

void WorldDemandPlanner::reset() {
  have_last_ = false;
  last_x_ = 0.0;
  last_z_ = 0.0;
  history_.clear();
}

void WorldDemandPlanner::set_policy(const StreamingPolicy& policy) {
  policy_ = policy;
  while (history_.size() > policy_.rewind_history_samples) history_.pop_front();
}

double WorldDemandPlanner::compute_deadline_s(double dist_m, double speed_mps, double p99_prep_s, double margin_s) {
  const double eff_speed = std::max(speed_mps, 1.0);
  const double arrival_s = std::max(0.0, dist_m) / eff_speed;
  return arrival_s - std::max(0.0, p99_prep_s) - std::max(0.0, margin_s);
}

StreamDemandTarget WorldDemandPlanner::evaluate(double x, double z, double vel_x, double vel_z, double p99_prep_s,
                                                double publication_margin_s) {
  StreamDemandTarget out{};
  out.focus_x = x;
  out.focus_z = z;
  out.lead_x = x;
  out.lead_z = z;
  out.gather_x = x;
  out.gather_z = z;
  out.col_gather_x = x;
  out.col_gather_z = z;
  const double speed = std::hypot(vel_x, vel_z);
  out.speed_mps = std::isfinite(speed) ? speed : 0.0;

  if (have_last_) {
    const double step_m = std::hypot(x - last_x_, z - last_z_);
    if (step_m >= policy_.teleport_jump_m) {
      out.is_teleport = true;
      history_.clear();
    }
  }
  last_x_ = x;
  last_z_ = z;
  have_last_ = true;

  if (history_.empty() || std::hypot(x - history_.back().x, z - history_.back().z) >= 60.0) {
    history_.push_back({x, z, out.speed_mps});
    while (history_.size() > policy_.rewind_history_samples) history_.pop_front();
  }

  if (out.speed_mps > 5.0) {
    const double dir_x = vel_x / out.speed_mps;
    const double dir_z = vel_z / out.speed_mps;
    // Full predictive horizon for prefetch/deadline scoring.
    const double lead_m = std::clamp(out.speed_mps * policy_.prefetch_lead_s, 0.0, policy_.prefetch_max_lead_m);
    out.lead_x += dir_x * lead_m;
    out.lead_z += dir_z * lead_m;
    // Snapshot gather centers stay strictly below recenter triggers so committing stream_focus_
    // never re-triggers an immediate recenter on the next frame and keeps PVS LOD00 centered near the car.
    const double max_vis_lead = std::max(0.0, policy_.visual_recenter_m * 0.70);
    const double vis_lead = std::min(lead_m, max_vis_lead);
    out.gather_x += dir_x * vis_lead;
    out.gather_z += dir_z * vis_lead;
    const double max_col_lead = std::max(0.0, policy_.collision_recenter_m * 0.60);
    const double col_lead = std::clamp(out.speed_mps * 0.6, 0.0, max_col_lead);
    out.col_gather_x += dir_x * col_lead;
    out.col_gather_z += dir_z * col_lead;
    out.deadline_s = compute_deadline_s(policy_.visual_recenter_m, out.speed_mps, p99_prep_s, publication_margin_s);
  }
  return out;
}

bool WorldDemandPlanner::within_rewind_corridor(double x, double z, double corridor_radius_m) const {
  const double r2 = corridor_radius_m * corridor_radius_m;
  for (const auto& pt : history_) {
    const double dx = x - pt.x;
    const double dz = z - pt.z;
    if (dx * dx + dz * dz <= r2) return true;
  }
  return false;
}

}  // namespace world
