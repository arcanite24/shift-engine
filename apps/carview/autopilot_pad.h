// Closed-loop Pure-Pursuit + speed-PI gamepad autopilot and zero-autopilot
// open-loop physics probe generator for 30-minute FTUE parity scripts (FTUE-201).
//
// Emits authentic 60 Hz XInput Fh1TestGamepad frames (`thumb_lx`, `right_trigger`,
// `left_trigger`, `buttons`) so simulated driving runs through the exact same
// steering, physics, and audio stack as a live player holding a controller.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "runtime/parity_script_io.h"

namespace carview {

struct AutopilotWaypoint {
  double x = 0.0;
  double z = 0.0;
  double target_kmh = 95.0;
};

struct AutopilotVehiclePose {
  double x = 0.0;
  double z = 0.0;
  double heading_rad = 0.0;  // +Z = 0, +X = +pi/2 (matches drive::Vehicle)
  double speed_mps = 0.0;
};

struct AutopilotTelemetry {
  size_t active_waypoint = 0;
  double cross_track_error_m = 0.0;
  double heading_error_rad = 0.0;
  double target_kmh = 95.0;
};

class AutopilotPad {
 public:
  AutopilotPad() = default;

  void set_route(std::vector<AutopilotWaypoint> waypoints);
  void set_straight_corridor(double start_x, double start_z, double heading_rad, double length_m, double target_kmh);
  void reset();

  bool has_route() const { return !waypoints_.empty(); }
  bool route_completed(const AutopilotVehiclePose& pose, double arrival_radius_m = 18.0) const;

  // Computes the next 60 Hz XInput gamepad frame to track the route cleanly.
  Fh1TestGamepad compute_pad(const AutopilotVehiclePose& pose, double dt_s, AutopilotTelemetry* out_tel = nullptr);

 private:
  double advance_lookahead_target(const AutopilotVehiclePose& pose, double lookahead_m, double& out_tx, double& out_tz,
                                  double& out_target_kmh);

  std::vector<AutopilotWaypoint> waypoints_;
  size_t cursor_ = 0;
  double speed_integral_ = 0.0;
  double smoothed_steer_ = 0.0;
};

// Zero-autopilot open-loop physics probe (WOT launch -> coast -> steady steer -> brake)
// embedded inside FTUE runs so closed-loop steering never hides vehicle physics drift.
Fh1TestGamepad sample_raw_input_probe_pad(double elapsed_s);

}  // namespace carview
