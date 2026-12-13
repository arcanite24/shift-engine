// Predictive demand planner, explicit residency set separation, deadline scoring,
// teleport detection, and budgeted rewind trajectory retention (Phase 3).
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>

#include "world/streaming_policy.h"

namespace world {

enum class ResidencyPriority : uint8_t {
  kRequiredCollision = 0,  // P0: imminent collision & player/opponent box
  kRequiredVisual = 1,     // P0: imminent visible surface coverage
  kPredictiveAhead = 2,    // P1: velocity cone / OWT spline / GPS route
  kOptionalSecondary = 3,  // P2: distant props / optional secondary maps
  kIdleWarm = 4,           // P3: background extent warming (preempted by P0-P2)
};

struct StreamDemandTarget {
  double focus_x = 0.0;
  double focus_z = 0.0;
  double lead_x = 0.0;
  double lead_z = 0.0;
  // Safe snapshot gather centers: biased along velocity but bounded strictly below
  // visual_recenter_m / collision_recenter_m so committing never re-triggers recenter thrash.
  double gather_x = 0.0;
  double gather_z = 0.0;
  double col_gather_x = 0.0;
  double col_gather_z = 0.0;
  double speed_mps = 0.0;
  bool is_teleport = false;
  double deadline_s = 0.0;
};

struct TrajectoryPoint {
  double x = 0.0;
  double z = 0.0;
  double speed_mps = 0.0;
};

class WorldDemandPlanner {
 public:
  explicit WorldDemandPlanner(const StreamingPolicy& policy = detect_streaming_policy());

  void reset();
  void set_policy(const StreamingPolicy& policy);
  const StreamingPolicy& policy() const { return policy_; }

  // Evaluates predictive lead target, detects teleport jumps, and records budgeted
  // recent trajectory samples for high-speed rewind retention.
  StreamDemandTarget evaluate(double x, double z, double vel_x, double vel_z, double p99_prep_s = 0.08,
                              double publication_margin_s = 0.03);

  // Computes priority deadline = predicted_arrival - p99_prep - margin (negative = urgent).
  static double compute_deadline_s(double dist_m, double speed_mps, double p99_prep_s, double margin_s);

  // Returns true if (x, z) lies near the retained recent trajectory corridor (rewind window).
  bool within_rewind_corridor(double x, double z, double corridor_radius_m = 250.0) const;
  size_t trajectory_count() const { return history_.size(); }

 private:
  StreamingPolicy policy_;
  bool have_last_ = false;
  double last_x_ = 0.0;
  double last_z_ = 0.0;
  std::deque<TrajectoryPoint> history_;
};

}  // namespace world
