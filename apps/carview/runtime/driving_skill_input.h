#pragma once

#include <cstdint>
#include <limits>

#include "drive/vehicle.h"
#include "freeroam/skills.h"

namespace carview {

constexpr bool driving_skills_eligible(bool player_control, bool skills_unlocked, bool race_active, bool race_started,
                                       bool player_finished) {
  return player_control && skills_unlocked && (!race_active || (race_started && !player_finished));
}

class DrivingSkillSampling {
 public:
  void reset() {
    waiting_for_clear_ = true;
    impact_initialized_ = false;
  }

  double traffic_near_miss_gap(double gap, double trigger_distance) {
    // A car already close when control resumes must separate before it can count as a near miss.
    if (gap > trigger_distance) waiting_for_clear_ = false;
    return waiting_for_clear_ ? std::numeric_limits<double>::infinity() : gap;
  }

  double body_impact_speed(uint64_t count, double speed) {
    const bool new_impact = impact_initialized_ && count != impact_count_;
    impact_count_ = count;
    impact_initialized_ = true;
    return new_impact ? speed : 0.0;
  }

 private:
  bool waiting_for_clear_ = true;
  bool impact_initialized_ = false;
  uint64_t impact_count_ = 0;
};

struct DrivingSkillActorSample {
  double gap_m = std::numeric_limits<double>::infinity();
  double draft_factor = 0.0;
};

DrivingSkillActorSample sample_driving_skill_actor(const drive::Vehicle& player, const drive::Vec3& position,
                                                   double forward_x, double forward_z, double speed_mps,
                                                   double half_width_m, double half_length_m);

freeroam::SkillInput sample_driving_skill_motion(const drive::Vehicle& player, DrivingSkillSampling& sampling,
                                                 double time_s);

}  // namespace carview
