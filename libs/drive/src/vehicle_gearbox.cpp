#include "drive/vehicle.h"

#include <algorithm>
#include <cmath>

namespace drive {
namespace {
constexpr double kRpm = 60 / (2 * 3.14159265358979323846);
double lerp(double a, double b, double t) {
  return a + (b - a) * t;
}
}  // namespace

void Vehicle::begin_gear_shift(int target) {
  gear_before_ = gear_;
  target_gear_ = target;
  if (target > 0 && target < gear_) downshift_cooldown_ = 0.65;
  state_ = GearState::kClutchIn;
  state_time_ = 0;
}

void Vehicle::automatic_shift(double drive_pedal, double brake_pedal, double rpm_rate) {
  const double rpm_now = rpm(), idle = p_.idle_rpm, red = p_.redline_rpm;
  const int top = int(p_.gears.size());
  double radius = 0, weights = 0;
  for (int i = 0; i < kWheels; ++i) {
    radius += weight_[i] * p_.tyre_radius[i];
    weights += weight_[i];
  }
  const double w_ref =
      std::max(std::max(0.0, input_omega()),
               std::max(0.0, speed()) / std::max(1e-3, weights > 0 ? radius / weights : p_.tyre_radius[2]));
  const double road = w_ref * ratio(gear_) * kRpm;
  const bool paddle_held = !ai_ && manual_hold_timer_ > 0.0;
  bool driven_grounded = false;
  double driven_slip_sum = 0, driven_slip_n = 0;
  for (int i = 0; i < kWheels; ++i) {
    if (weight_[i] > 0) {
      if (w_[i].contact) driven_grounded = true;
      driven_slip_sum += std::fabs(w_[i].slip_ratio);
      driven_slip_n += 1.0;
    }
  }
  const double avg_driven_slip = driven_slip_n > 0 ? (driven_slip_sum / driven_slip_n) : 0.0;
  const bool braking_down_gate = (brake_pedal > 0.04);
  const double wot_down_cap = std::clamp(p_.upshift_fraction * p_.full_throttle_downshift_safety, 0.72, 0.84) * red;

  bool shifted_down = false;
  if (gear_ > 1 && state_ == GearState::kEngaged) {
    const double lower = road * ratio(gear_ - 1) / ratio(gear_);
    const bool brake_down = braking_down_gate && (lower < p_.downshift_brake_fraction * red);
    const double kick_u = std::clamp((drive_pedal - 0.25) / 0.60, 0.0, 1.0);
    const double kick_cap = lerp(0.45 * red, wot_down_cap * 0.94, kick_u);
    const bool no_hb = !raw_.handbrake && handbrake_shaped_ < 0.1;
    const bool heavy_kick = !braking_down_gate && no_hb && drive_pedal > 0.80 && lower < kick_cap && road < 0.55 * red;
    const bool mod_kick = !braking_down_gate && no_hb && drive_pedal > 0.10 && upshift_cooldown_ <= 0.0 &&
                          lower < kick_cap && road < lerp(0.34, 0.50, kick_u) * red;
    const bool lug_down = no_hb && road < std::max(1.8 * idle, 0.30 * red) && lower < wot_down_cap;
    const bool coast_down =
        !braking_down_gate && no_hb && drive_pedal <= 0.10 && upshift_cooldown_ <= 0.0 &&
        ((road < std::max(1.8 * idle, 0.30 * red) && lower < 0.72 * red) || (road < 0.38 * red && lower < 0.50 * red));

    if (paddle_held) {
      // Yield paddle hold immediately on braking, full-throttle kickdown, or lugging.
      if ((brake_pedal > 0.10 && lower < p_.downshift_brake_fraction * red) ||
          (drive_pedal > 0.85 && lower < 0.72 * red) ||
          (road < std::max(1.8 * idle, 0.28 * red) && lower < wot_down_cap)) {
        manual_hold_timer_ = 0;
        upshift_cooldown_ = 0;
        begin_gear_shift(gear_ - 1);
        shifted_down = true;
      }
    } else if (brake_down || heavy_kick || lug_down || mod_kick || coast_down) {
      upshift_cooldown_ = 0;
      begin_gear_shift(gear_ - 1);
      shifted_down = true;
    }
  }

  const double eff_radius = std::max(1e-3, weights > 0 ? radius / weights : p_.tyre_radius[2]);
  const double body_rpm = std::max(0.0, speed()) / eff_radius * ratio(gear_) * kRpm;
  const bool redline_timeout_up =
      !ai_ && (redline_pin_timer_ > 1.35 || (gear_ >= 2 && drive_pedal > 0.95 && rpm_now >= 0.98 * red &&
                                             body_rpm >= 0.35 * red && redline_pin_timer_ > 0.35));

  if (!shifted_down && gear_ >= 1 && gear_ < top && (locked_ || redline_timeout_up) && brake_pedal < 0.04 &&
      raw_.brake < 0.04 && (ai_ || (driven_grounded && avg_driven_slip <= 1.0) || redline_timeout_up)) {
    const double dp = std::clamp(std::max(drive_pedal, raw_.throttle), 0.0, 1.0);
    // Gentle cruising (<0.25 throttle) upshifts early; sporty driving (>=0.55) holds gears near redline.
    const double u = std::clamp(dp / 0.55, 0.0, 1.0);
    const double up_at = lerp(0.58, p_.upshift_fraction, std::pow(u, 0.50)) * red;
    const double next_rpm = road * ratio(gear_ + 1) / ratio(gear_);
    // Never upshift while lifting off the throttle or decelerating into a corner.
    const bool throttle_held = drive_pedal > 0.08 && raw_.throttle >= drive_pedal - 0.05 && rpm_rate >= -150.0;
    const bool part =
        !ai_ && !paddle_held && throttle_held && rpm_now >= up_at && next_rpm >= std::max(1.8 * idle, 0.42 * red);
    const double auto_up_rpm = paddle_held ? (0.99 * red) : (p_.upshift_fraction * red);
    const bool full_up = rpm_now >= auto_up_rpm && (ai_ || raw_.throttle > 0.05 || rpm_now >= 0.99 * red);
    if ((full_up || part || redline_timeout_up) &&
        (downshift_cooldown_ <= 0.0 || rpm_now >= p_.upshift_fraction * red)) {
      manual_hold_timer_ = 0;
      upshift_cooldown_ = 0.45;
      redline_pin_timer_ = 0.0;
      begin_gear_shift(gear_ + 1);
    }
  }
}

}  // namespace drive
