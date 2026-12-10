#include "runtime/driving_skill_input.h"

#include <algorithm>
#include <cmath>

namespace carview {

DrivingSkillActorSample sample_driving_skill_actor(const drive::Vehicle& player, const drive::Vec3& position,
                                                   double forward_x, double forward_z, double speed_mps,
                                                   double half_width_m, double half_length_m) {
  const drive::Vec3 offset = position - player.position();
  if (std::fabs(offset.y) > 2.8) return {};
  const drive::Vec3 forward = drive::rotate(player.orientation(), {0.0, 0.0, 1.0});
  const drive::Vec3 right = drive::rotate(player.orientation(), {1.0, 0.0, 0.0});
  const double lateral = std::fabs(offset.x * right.x + offset.z * right.z);
  const double ahead = offset.x * forward.x + offset.z * forward.z;
  const double side_gap = lateral - (0.5 * player.params().size.x + half_width_m);
  const double end_gap = std::fabs(ahead) - (0.5 * player.params().size.z + half_length_m);
  DrivingSkillActorSample sample{std::hypot(std::max(0.0, side_gap), std::max(0.0, end_gap))};
  if (speed_mps >= 15.0 && forward.x * forward_x + forward.z * forward_z >= 0.65 && ahead >= 2.5 && ahead <= 18.0 &&
      lateral <= 2.6) {
    sample.draft_factor = std::clamp(1.0 - (ahead - 2.5) / 18.0, 0.2, 1.0);
  }
  return sample;
}

freeroam::SkillInput sample_driving_skill_motion(const drive::Vehicle& player, DrivingSkillSampling& sampling,
                                                 double time_s) {
  freeroam::SkillInput input{};
  input.dt = drive::Vehicle::kStep;
  input.time = time_s;
  const drive::Vec3 velocity = player.velocity();
  const drive::Vec3 forward = drive::rotate(player.orientation(), {0.0, 0.0, 1.0});
  const drive::Vec3 right = drive::rotate(player.orientation(), {1.0, 0.0, 0.0});
  input.forward_speed_ms = velocity.x * forward.x + velocity.z * forward.z;
  input.lateral_speed_ms = velocity.x * right.x + velocity.z * right.z;
  input.speed_ms = std::max(std::fabs(player.speed()), std::hypot(velocity.x, velocity.z));
  input.yaw_rate = player.angular_velocity().y;
  input.handbrake = player.shaped_input().handbrake;
  input.wheels_on_ground = 0;
  for (int i = 0; i < drive::kWheels; ++i) {
    const auto& wheel = player.wheels()[size_t(i)];
    if (!wheel.contact) continue;
    ++input.wheels_on_ground;
    const double radius = std::max(0.25, player.params().tyre_radius[size_t(i)]);
    input.wheel_spin = std::max(input.wheel_spin, std::fabs(wheel.omega) * radius - std::fabs(input.forward_speed_ms));
  }
  const auto& impact = player.last_body_impact();
  input.world_impact_ms = sampling.body_impact_speed(impact.count, impact.speed);
  return input;
}

}  // namespace carview
