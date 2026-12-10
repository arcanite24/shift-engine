#pragma once

#include <array>

#include "drive/vehicle.h"

namespace drive::detail {

struct BodyContactState {
  Vec3& pos;
  Vec3& vel;
  Vec3& ang;
  const Quat& rot;
  const Vec3& inertia;
  const Vec3& com_local;
  const std::array<WheelState, kWheels>& wheels;
  double (&prev_compression)[kWheels];
  double& body_force;
  Vehicle::BodyContact& strongest;
  Vehicle::BodyImpact& impact;
  double& body_free_time;
};

// Solves car-to-world collision-sphere push-out and rigid-body impulses for
// one physics substep. Wall brushes blend friction by normal closing speed
// and skip restitution when the sphere centre has crossed the surface.
void solve_body_contacts(const CarParams& params, double dt, double step_dt, const Ground& ground,
                         BodyContactState& state);

}  // namespace drive::detail
