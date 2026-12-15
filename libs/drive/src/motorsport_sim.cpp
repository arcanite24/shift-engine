#include "drive/motorsport_sim.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace drive {
namespace {

constexpr double kPi = 3.14159265358979323846;

std::string lower_ascii(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

double thermal_grip_curve(double temp_c, double optimal_c) {
  const double delta = temp_c - optimal_c;
  if (delta < 0.0) {
    // Cold tyre loses up to 16% grip smoothly.
    const double cold = std::clamp(-delta / 70.0, 0.0, 1.0);
    return 1.0 - 0.16 * cold * cold;
  }
  // Overheated tyre loses up to 24% grip above optimal window.
  const double hot = std::clamp(delta / 75.0, 0.0, 1.0);
  return 1.0 - 0.24 * hot * hot;
}

double psi_grip_curve(double psi) {
  // Peak contact patch around 32-34 PSI hot; too soft or over-inflated reduces grip slightly.
  const double diff = std::fabs(psi - 33.0);
  return std::clamp(1.0 - 0.0025 * std::max(0.0, diff - 2.0), 0.88, 1.02);
}

double pirelli_thermal_grip_curve(double temp_c, double optimal_c, double flex_gain) {
  const double delta = temp_c - optimal_c;
  if (delta < 0.0) {
    const double cold = std::clamp(-delta / 68.0, 0.0, 1.0);
    return 1.0 - 0.17 * cold * cold;
  }
  const double hot = std::clamp(delta / 70.0, 0.0, 1.0);
  double mult = 1.0 - 0.22 * hot * hot;
  // Sharper Pirelli thermal dropoff beyond the 115 C overheating threshold.
  if (temp_c > 115.0) {
    const double over = std::clamp((temp_c - 115.0) / 45.0, 0.0, 1.0);
    const double cliff_scale = 0.24 + 0.35 * std::max(0.0, flex_gain);
    mult -= cliff_scale * over * over;
  }
  return std::clamp(mult, 0.50, 1.0);
}

double pirelli_camber_grip_bonus(double camber_deg, double sensitivity, double lat_load) {
  if (sensitivity <= 0.0) return 0.0;
  const double sens_norm = std::clamp(sensitivity / 0.14, 0.0, 1.5);
  if (camber_deg >= 0.0) {
    // Positive camber reduces cornering contact patch.
    return -std::clamp(camber_deg * 0.012 * sens_norm, 0.0, 0.05);
  }
  // Smooth contact-patch gain peaking at -2.0 deg (strong across -1.5..-2.5 deg), 0 at 0 deg.
  const double neg = -camber_deg;
  const double peak_shape = (neg / 2.0) * std::exp(1.0 - neg / 2.0);
  const double load_engagement = std::clamp(0.45 + 0.55 * lat_load, 0.45, 1.0);
  return 0.05 * sens_norm * peak_shape * load_engagement;
}

}  // namespace

HandlingPolicyConfig handling_policy_for_game(std::string_view game_id) {
  const std::string id = lower_ascii(game_id);
  HandlingPolicyConfig cfg{};
  if (id == "fm3") {
    cfg.kind = HandlingPolicyKind::kMotorsport360Hz;
    cfg.substep_hz = 360.0;
    cfg.enable_thermal_wear = true;
    cfg.enable_fuel_mass = true;
    cfg.enable_brake_fade = true;
    cfg.enable_drafting = true;
    cfg.thermal_heat_rate = 1.0;
    cfg.wear_rate_scale = 1.0;
    cfg.fuel_burn_scale = 1.0;
    cfg.optimal_tyre_temp_c = 92.0;
    cfg.grip_drop_at_full_wear = 0.30;
    return cfg;
  }
  if (id == "fm4") {
    cfg.kind = HandlingPolicyKind::kMotorsportPirelli;
    cfg.substep_hz = 360.0;
    cfg.enable_thermal_wear = true;
    cfg.enable_fuel_mass = true;
    cfg.enable_brake_fade = true;
    cfg.enable_drafting = true;
    cfg.thermal_heat_rate = 1.12;
    cfg.wear_rate_scale = 1.08;
    cfg.fuel_burn_scale = 1.0;
    cfg.optimal_tyre_temp_c = 96.0;
    cfg.grip_drop_at_full_wear = 0.32;
    cfg.simulation_steering = false;
    cfg.pirelli_camber_sensitivity = 0.14;
    cfg.pirelli_carcass_flex_gain = 0.18;
    return cfg;
  }
  if (id == "demo_arcade" || id == "arcade") {
    cfg.kind = HandlingPolicyKind::kArcadeSimcade;
    cfg.substep_hz = 240.0;
    cfg.enable_thermal_wear = false;
    cfg.enable_fuel_mass = false;
    cfg.enable_brake_fade = false;
    cfg.enable_drafting = true;
    cfg.boost_torque_mult = 1.55;
    return cfg;
  }
  // FH1 / FH2 default: bit-identical Horizon baseline.
  cfg.kind = HandlingPolicyKind::kForzaHorizon;
  cfg.substep_hz = 359.0;
  cfg.enable_thermal_wear = false;
  cfg.enable_fuel_mass = false;
  cfg.enable_brake_fade = false;
  cfg.enable_drafting = true;
  return cfg;
}

double shape_simulation_steering(double raw_steer, double speed_mps, double yaw_rate_rad_s, bool simulation_mode) {
  const double s = std::clamp(raw_steer, -1.0, 1.0);
  if (simulation_mode) {
    // FM4 Simulation Steering: direct 1:1 unassisted steering linearity with no speed attenuation
    // or artificial counter-steer damping buffer.
    return s;
  }
  // Normal Steering: subtle speed-dependent smoothing/attenuation + gentle counter-steer damping.
  const double speed = std::max(0.0, std::fabs(speed_mps));
  const double speed_t = std::clamp((speed - 12.0) / 58.0, 0.0, 1.0);
  const double speed_atten = 1.0 - 0.28 * speed_t;
  const double smoothed = s * (0.80 + 0.20 * s * s);
  double out = smoothed * speed_atten;
  const double yaw_mag = std::min(2.5, std::fabs(yaw_rate_rad_s));
  if (s * yaw_rate_rad_s < 0.0 && yaw_mag > 0.05) {
    const double counter_damp = std::clamp(1.0 - 0.14 * std::min(1.0, yaw_mag), 0.80, 1.0);
    out *= counter_damp;
  }
  return std::clamp(out, -1.0, 1.0);
}

CarTune motorsport_tuning_to_car_tune(const MotorsportTuning& t, const CarParams& base_params) {
  const MotorsportTuning def{};
  auto changed = [](double v, double d) { return std::isfinite(v) && std::fabs(v - d) > 1e-9; };

  CarTune ct{};

  // 1. Tyre pressures (preserve stock sentinel -1.0 when unmodified).
  if (changed(t.tyre_psi_front, def.tyre_psi_front)) {
    ct.front_tire_pressure_psi = std::clamp(t.tyre_psi_front, 15.0, 55.0);
  }
  if (changed(t.tyre_psi_rear, def.tyre_psi_rear)) {
    ct.rear_tire_pressure_psi = std::clamp(t.tyre_psi_rear, 15.0, 55.0);
  }

  // 2. Final drive & 1..8-speed gear ratios: preserve all 7/8 stock gears from base_params!
  if (changed(t.final_drive, def.final_drive)) {
    ct.final_drive = std::clamp(t.final_drive, 2.0, 6.5);
  } else if (base_params.final_drive > 0.1) {
    ct.final_drive = std::clamp(base_params.final_drive, 1.5, 6.5);
  }

  const size_t stock_gear_count = std::min<size_t>(base_params.gears.size(), ct.gears.size());
  for (size_t i = 0; i < ct.gears.size(); ++i) {
    const bool user_set =
        (i < t.gears.size()) && std::isfinite(t.gears[i]) && (t.gears[i] > 0.1) && changed(t.gears[i], def.gears[i]);
    if (user_set) {
      ct.gears[i] = std::clamp(t.gears[i], 0.40, 6.0);
    } else if (i < stock_gear_count && base_params.gears[i] > 0.1) {
      ct.gears[i] = std::clamp(base_params.gears[i], 0.40, 6.0);
    } else {
      ct.gears[i] = -1.0;
    }
  }

  // 3. Alignment (preserve stock sentinel -100.0 when unmodified).
  if (changed(t.camber_front_deg, def.camber_front_deg)) {
    ct.front_camber_deg = std::clamp(t.camber_front_deg, -5.0, 5.0);
  }
  if (changed(t.camber_rear_deg, def.camber_rear_deg)) {
    ct.rear_camber_deg = std::clamp(t.camber_rear_deg, -5.0, 5.0);
  }
  if (changed(t.toe_front_deg, def.toe_front_deg)) {
    ct.front_toe_deg = std::clamp(t.toe_front_deg, -5.0, 5.0);
  }
  if (changed(t.toe_rear_deg, def.toe_rear_deg)) {
    ct.rear_toe_deg = std::clamp(t.toe_rear_deg, -5.0, 5.0);
  }
  if (changed(t.caster_deg, def.caster_deg)) {
    ct.front_caster_deg = std::clamp(t.caster_deg, 1.0, 7.0);
  }

  // 4. Anti-roll bars, springs, ride height & damping (normalized [0..1] when modified).
  if (changed(t.arb_front, def.arb_front)) {
    ct.front_arb = std::clamp((t.arb_front - 1.0) / 64.0, 0.0, 1.0);
  }
  if (changed(t.arb_rear, def.arb_rear)) {
    ct.rear_arb = std::clamp((t.arb_rear - 1.0) / 64.0, 0.0, 1.0);
  }
  auto spring_to_norm = [](double n_per_mm, double base_n_per_m) {
    const double target = std::clamp(n_per_mm, 25.0, 350.0) * 1000.0;
    if (base_n_per_m > 1000.0) {
      return std::clamp((target / base_n_per_m - 0.5) / 1.5, 0.0, 1.0);
    }
    return std::clamp((n_per_mm - 25.0) / 325.0, 0.0, 1.0);
  };
  if (changed(t.spring_front_n_per_mm, def.spring_front_n_per_mm)) {
    ct.front_spring = spring_to_norm(t.spring_front_n_per_mm, base_params.spring_rate[0]);
  }
  if (changed(t.spring_rear_n_per_mm, def.spring_rear_n_per_mm)) {
    ct.rear_spring = spring_to_norm(t.spring_rear_n_per_mm, base_params.spring_rate[1]);
  }
  if (changed(t.ride_height_front_m, def.ride_height_front_m)) {
    ct.front_ride_height = std::clamp((t.ride_height_front_m + 0.06) / 0.12, 0.0, 1.0);
  }
  if (changed(t.ride_height_rear_m, def.ride_height_rear_m)) {
    ct.rear_ride_height = std::clamp((t.ride_height_rear_m + 0.06) / 0.12, 0.0, 1.0);
  }
  if (changed(t.rebound_front, def.rebound_front)) {
    ct.front_rebound = std::clamp((t.rebound_front - 1.0) / 19.0, 0.0, 1.0);
  }
  if (changed(t.rebound_rear, def.rebound_rear)) {
    ct.rear_rebound = std::clamp((t.rebound_rear - 1.0) / 19.0, 0.0, 1.0);
  }
  if (changed(t.bump_front, def.bump_front)) {
    ct.front_bump = std::clamp((t.bump_front - 1.0) / 19.0, 0.0, 1.0);
  }
  if (changed(t.bump_rear, def.bump_rear)) {
    ct.rear_bump = std::clamp((t.bump_rear - 1.0) / 19.0, 0.0, 1.0);
  }

  // 5. Aerodynamics downforce sliders [0..1].
  if (changed(t.downforce_front_n, def.downforce_front_n)) {
    ct.front_downforce = std::clamp(t.downforce_front_n / 2000.0, 0.0, 1.0);
  }
  if (changed(t.downforce_rear_n, def.downforce_rear_n)) {
    ct.rear_downforce = std::clamp(t.downforce_rear_n / 3000.0, 0.0, 1.0);
  }

  // 6. Brakes.
  if (changed(t.brake_balance_front, def.brake_balance_front)) {
    ct.brake_balance = std::clamp(t.brake_balance_front, 0.0, 1.0);
  }
  if (changed(t.brake_pressure_scale, def.brake_pressure_scale)) {
    ct.brake_pressure = std::clamp(t.brake_pressure_scale, 0.0, 2.0);
  }

  // 7. Front/rear/center differentials (preserve stock on untouched axles & non-AWD center split).
  if (std::isfinite(t.diff_accel_front) && t.diff_accel_front >= 0.0) {
    ct.front_diff_accel = std::clamp(t.diff_accel_front, 0.0, 1.0);
  }
  if (std::isfinite(t.diff_decel_front) && t.diff_decel_front >= 0.0) {
    ct.front_diff_decel = std::clamp(t.diff_decel_front, 0.0, 1.0);
  }
  if (changed(t.diff_accel_rear, def.diff_accel_rear)) {
    ct.rear_diff_accel = std::clamp(t.diff_accel_rear, 0.0, 1.0);
  }
  if (changed(t.diff_decel_rear, def.diff_decel_rear)) {
    ct.rear_diff_decel = std::clamp(t.diff_decel_rear, 0.0, 1.0);
  }
  if (base_params.layout == CarParams::Layout::kAll && changed(t.diff_center_split, def.diff_center_split)) {
    ct.center_diff_split = std::clamp(t.diff_center_split, 0.0, 1.0);
  }

  return ct;
}

void apply_motorsport_tuning_to_params(const MotorsportTuning& t, CarParams& p) {
  const MotorsportTuning def{};
  auto changed = [](double v, double d) { return std::isfinite(v) && std::fabs(v - d) > 1e-9; };

  // 1. Final drive & 1..8-speed gear ratios: NEVER truncate 7/8-speed gearboxes or clobber stock gears.
  if (changed(t.final_drive, def.final_drive)) {
    p.final_drive = std::clamp(t.final_drive, 2.0, 6.5);
  }
  if (p.gears.empty()) {
    for (double g : t.gears) {
      if (std::isfinite(g) && g > 0.1) p.gears.push_back(std::clamp(g, 0.45, 5.5));
    }
  } else {
    const size_t n = std::min(p.gears.size(), t.gears.size());
    for (size_t i = 0; i < n; ++i) {
      if (std::isfinite(t.gears[i]) && t.gears[i] > 0.1 && changed(t.gears[i], def.gears[i])) {
        p.gears[i] = std::clamp(t.gears[i], 0.45, 5.5);
      }
    }
  }

  // 2. Alignment.
  if (changed(t.camber_front_deg, def.camber_front_deg)) {
    p.static_camber_deg[0] = std::clamp(t.camber_front_deg, -5.0, 5.0);
  }
  if (changed(t.camber_rear_deg, def.camber_rear_deg)) {
    p.static_camber_deg[1] = std::clamp(t.camber_rear_deg, -5.0, 5.0);
  }
  if (changed(t.toe_front_deg, def.toe_front_deg)) {
    p.static_toe_rad[0] = std::clamp(t.toe_front_deg, -5.0, 5.0) * (kPi / 180.0);
  }
  if (changed(t.toe_rear_deg, def.toe_rear_deg)) {
    p.static_toe_rad[1] = std::clamp(t.toe_rear_deg, -5.0, 5.0) * (kPi / 180.0);
  }
  if (changed(t.caster_deg, def.caster_deg)) {
    p.front_caster_deg = std::clamp(t.caster_deg, 1.0, 7.0);
  }

  // 3. Anti-roll bars, springs, ride height & damping (only override when explicitly tuned).
  if (changed(t.arb_front, def.arb_front)) {
    p.antiroll_rate[0] = std::clamp(t.arb_front, 1.0, 65.0) * 600.0;
  }
  if (changed(t.arb_rear, def.arb_rear)) {
    p.antiroll_rate[1] = std::clamp(t.arb_rear, 1.0, 65.0) * 600.0;
  }
  if (changed(t.spring_front_n_per_mm, def.spring_front_n_per_mm)) {
    p.spring_rate[0] = std::clamp(t.spring_front_n_per_mm, 25.0, 350.0) * 1000.0;
  }
  if (changed(t.spring_rear_n_per_mm, def.spring_rear_n_per_mm)) {
    p.spring_rate[1] = std::clamp(t.spring_rear_n_per_mm, 25.0, 350.0) * 1000.0;
  }
  const double old_rh_mean = 0.5 * (p.ride_height_delta[0] + p.ride_height_delta[1]);
  bool rh_changed = false;
  if (changed(t.ride_height_front_m, def.ride_height_front_m)) {
    p.ride_height_delta[0] = std::clamp(t.ride_height_front_m, -0.06, 0.06);
    rh_changed = true;
  }
  if (changed(t.ride_height_rear_m, def.ride_height_rear_m)) {
    p.ride_height_delta[1] = std::clamp(t.ride_height_rear_m, -0.06, 0.06);
    rh_changed = true;
  }
  if (rh_changed) {
    const double new_rh_mean = 0.5 * (p.ride_height_delta[0] + p.ride_height_delta[1]);
    const double dh = new_rh_mean - old_rh_mean;
    p.centre_of_mass.y = std::max(0.20, p.centre_of_mass.y + dh);
  }
  if (changed(t.rebound_front, def.rebound_front)) {
    p.rebound_rate[0] = std::clamp(t.rebound_front, 1.0, 20.0) * 750.0;
  }
  if (changed(t.rebound_rear, def.rebound_rear)) {
    p.rebound_rate[1] = std::clamp(t.rebound_rear, 1.0, 20.0) * 750.0;
  }
  if (changed(t.bump_front, def.bump_front)) {
    p.bump_rate[0] = std::clamp(t.bump_front, 1.0, 20.0) * 650.0;
  }
  if (changed(t.bump_rear, def.bump_rear)) {
    p.bump_rate[1] = std::clamp(t.bump_rear, 1.0, 20.0) * 650.0;
  }

  // 4. Aerodynamics downforce (N at 200 km/h = 55.5556 m/s -> N/(m/s)^2).
  constexpr double kRefV2 = 55.5556 * 55.5556;
  if (changed(t.downforce_front_n, def.downforce_front_n)) {
    p.aero_part_df_front = std::clamp(t.downforce_front_n, 0.0, 4500.0) / kRefV2;
  }
  if (changed(t.downforce_rear_n, def.downforce_rear_n)) {
    p.aero_part_df_rear = std::clamp(t.downforce_rear_n, 0.0, 6000.0) / kRefV2;
  }

  // 5. Brake balance & pressure scale (preserve DB baseline when untouched).
  const bool bias_changed = changed(t.brake_balance_front, def.brake_balance_front);
  const bool press_changed = changed(t.brake_pressure_scale, def.brake_pressure_scale);
  if (bias_changed || press_changed) {
    const double bias = bias_changed ? std::clamp(t.brake_balance_front, 0.30, 0.75) : p.brake_bias_slider;
    const double scale = press_changed ? std::clamp(t.brake_pressure_scale, 0.50, 2.00) : 1.0;
    if (bias_changed) p.brake_bias_slider = bias;
    if (press_changed) p.brake_torque_slider = std::clamp(scale * 0.5, 0.0, 1.0);
    const double base_total = std::max(2000.0, p.front_brake_torque + p.rear_brake_torque);
    const double total_torque = press_changed ? (base_total * scale) : base_total;
    p.front_brake_torque = total_torque * bias;
    p.rear_brake_torque = total_torque * (1.0 - bias);
  }

  // 6. Front/rear/center differentials (preserve FWD/RWD layout splits!).
  if (std::isfinite(t.diff_accel_front) && t.diff_accel_front >= 0.0) {
    p.front_lsd.accel = std::clamp(t.diff_accel_front, 0.0, 1.0) * 420.0;
  }
  if (std::isfinite(t.diff_decel_front) && t.diff_decel_front >= 0.0) {
    p.front_lsd.decel = std::clamp(t.diff_decel_front, 0.0, 1.0) * 280.0;
  }
  if (changed(t.diff_accel_rear, def.diff_accel_rear)) {
    p.rear_lsd.accel = std::clamp(t.diff_accel_rear, 0.0, 1.0) * 420.0;
  }
  if (changed(t.diff_decel_rear, def.diff_decel_rear)) {
    p.rear_lsd.decel = std::clamp(t.diff_decel_rear, 0.0, 1.0) * 280.0;
  }
  if (p.layout == CarParams::Layout::kAll && changed(t.diff_center_split, def.diff_center_split)) {
    p.rear_split = std::clamp(t.diff_center_split, 0.05, 0.95);
  }

  // 7. Tyre cold-PSI modulation relative to stock baseline (matching from_physics::apply_tune).
  const double psi_vals[2] = {t.tyre_psi_front, t.tyre_psi_rear};
  const double psi_defs[2] = {def.tyre_psi_front, def.tyre_psi_rear};
  for (int a = 0; a < 2; ++a) {
    if (!changed(psi_vals[a], psi_defs[a])) continue;
    const double psi = std::clamp(psi_vals[a], 15.0, 55.0);
    const double delta = (psi - 30.0) / 25.0;
    const double grip_factor = 1.0 - 0.045 * delta * delta;
    const double lat_bias = 1.0 + 0.015 * std::clamp(delta, -0.5, 0.5);
    const double long_bias = 1.0 - 0.02 * std::clamp(delta, -0.5, 0.5);
    p.lat_scale[size_t(a)] *= grip_factor * lat_bias;
    p.long_scale[size_t(a)] *= grip_factor * long_bias;
    p.sidewall_stretch[size_t(a)] = std::clamp(p.sidewall_stretch[size_t(a)] * (1.0 - 0.12 * delta), 0.75, 1.75);
  }
}

void apply_tuning_to_car_params(const MotorsportTuning& t, CarParams& p) {
  apply_motorsport_tuning_to_params(t, p);
}

std::string serialize_tuning(const MotorsportTuning& t) {
  char buf[1536];
  int n = std::snprintf(
      buf, sizeof(buf),
      "tyre_psi_front=%.2f\ntyre_psi_rear=%.2f\nfinal_drive=%.3f\n"
      "gear1=%.3f\ngear2=%.3f\ngear3=%.3f\ngear4=%.3f\ngear5=%.3f\ngear6=%.3f\n"
      "camber_front_deg=%.2f\ncamber_rear_deg=%.2f\ntoe_front_deg=%.2f\ntoe_rear_deg=%.2f\ncaster_deg=%.2f\n"
      "arb_front=%.2f\narb_rear=%.2f\nspring_front=%.2f\nspring_rear=%.2f\n"
      "ride_height_front=%.4f\nride_height_rear=%.4f\n"
      "rebound_front=%.2f\nrebound_rear=%.2f\nbump_front=%.2f\nbump_rear=%.2f\n"
      "downforce_front=%.1f\ndownforce_rear=%.1f\n"
      "brake_balance_front=%.3f\nbrake_pressure_scale=%.3f\n"
      "diff_accel_rear=%.3f\ndiff_decel_rear=%.3f\ndiff_center_split=%.3f\n",
      t.tyre_psi_front, t.tyre_psi_rear, t.final_drive, t.gears[0], t.gears[1], t.gears[2], t.gears[3], t.gears[4],
      t.gears[5], t.camber_front_deg, t.camber_rear_deg, t.toe_front_deg, t.toe_rear_deg, t.caster_deg, t.arb_front,
      t.arb_rear, t.spring_front_n_per_mm, t.spring_rear_n_per_mm, t.ride_height_front_m, t.ride_height_rear_m,
      t.rebound_front, t.rebound_rear, t.bump_front, t.bump_rear, t.downforce_front_n, t.downforce_rear_n,
      t.brake_balance_front, t.brake_pressure_scale, t.diff_accel_rear, t.diff_decel_rear, t.diff_center_split);
  std::string out(buf, n > 0 ? static_cast<size_t>(std::min<int>(n, int(sizeof(buf) - 1))) : 0u);
  auto append_kv = [&](const char* fmt, double v) {
    char line[64];
    const int k = std::snprintf(line, sizeof(line), fmt, v);
    if (k > 0) out.append(line, static_cast<size_t>(std::min<int>(k, int(sizeof(line) - 1))));
  };
  if (t.gears[6] > 0.1) append_kv("gear7=%.3f\n", t.gears[6]);
  if (t.gears[7] > 0.1) append_kv("gear8=%.3f\n", t.gears[7]);
  if (t.diff_accel_front >= 0.0) append_kv("diff_accel_front=%.3f\n", t.diff_accel_front);
  if (t.diff_decel_front >= 0.0) append_kv("diff_decel_front=%.3f\n", t.diff_decel_front);
  return out;
}

bool parse_tuning(std::string_view text, MotorsportTuning& out) {
  out = MotorsportTuning{};
  std::istringstream iss{std::string(text)};
  std::string line;
  int parsed = 0;
  while (std::getline(iss, line)) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = lower_ascii(line.substr(0, eq));
    double val = 0.0;
    try {
      val = std::stod(line.substr(eq + 1));
    } catch (...) {
      continue;
    }
    if (k == "tyre_psi_front") out.tyre_psi_front = val;
    else if (k == "tyre_psi_rear") out.tyre_psi_rear = val;
    else if (k == "final_drive") out.final_drive = val;
    else if (k == "gear1") out.gears[0] = val;
    else if (k == "gear2") out.gears[1] = val;
    else if (k == "gear3") out.gears[2] = val;
    else if (k == "gear4") out.gears[3] = val;
    else if (k == "gear5") out.gears[4] = val;
    else if (k == "gear6") out.gears[5] = val;
    else if (k == "gear7")
      out.gears[6] = val;
    else if (k == "gear8")
      out.gears[7] = val;
    else if (k == "camber_front_deg") out.camber_front_deg = val;
    else if (k == "camber_rear_deg") out.camber_rear_deg = val;
    else if (k == "toe_front_deg") out.toe_front_deg = val;
    else if (k == "toe_rear_deg") out.toe_rear_deg = val;
    else if (k == "caster_deg") out.caster_deg = val;
    else if (k == "arb_front") out.arb_front = val;
    else if (k == "arb_rear") out.arb_rear = val;
    else if (k == "spring_front") out.spring_front_n_per_mm = val;
    else if (k == "spring_rear") out.spring_rear_n_per_mm = val;
    else if (k == "ride_height_front") out.ride_height_front_m = val;
    else if (k == "ride_height_rear") out.ride_height_rear_m = val;
    else if (k == "rebound_front") out.rebound_front = val;
    else if (k == "rebound_rear") out.rebound_rear = val;
    else if (k == "bump_front") out.bump_front = val;
    else if (k == "bump_rear") out.bump_rear = val;
    else if (k == "downforce_front") out.downforce_front_n = val;
    else if (k == "downforce_rear") out.downforce_rear_n = val;
    else if (k == "brake_balance_front") out.brake_balance_front = val;
    else if (k == "brake_pressure_scale") out.brake_pressure_scale = val;
    else if (k == "diff_accel_front")
      out.diff_accel_front = val;
    else if (k == "diff_decel_front")
      out.diff_decel_front = val;
    else if (k == "diff_accel_rear") out.diff_accel_rear = val;
    else if (k == "diff_decel_rear") out.diff_decel_rear = val;
    else if (k == "diff_center_split") out.diff_center_split = val;
    else continue;
    ++parsed;
  }
  return parsed > 0;
}

double ConsumablesState::max_tyre_wear() const {
  double m = 0.0;
  for (const auto& t : tyres) m = std::max(m, t.wear);
  return m;
}

Vehicle::DamageMods ConsumablesState::to_damage_mods() const {
  Vehicle::DamageMods dm{};
  dm.engine_torque = std::clamp(1.0 - 0.45 * damage.engine, 0.35, 1.0);
  dm.engine_damage = damage.engine;
  dm.shift_time_scale = 1.0 + 1.5 * damage.transmission;
  dm.clutch_capacity = std::clamp(1.0 - 0.50 * damage.clutch, 0.35, 1.0);
  dm.aero_drag = 1.0 + 0.35 * damage.aero;
  dm.aero_downforce = std::clamp(1.0 - 0.55 * damage.aero, 0.30, 1.0);
  dm.steer_pull_rad = damage.steering * 0.08;

  // Fold per-wheel tyre grip multiplier & brake fade directly into Vehicle::DamageMods!
  double front_fade = 1.0, rear_fade = 1.0;
  for (size_t i = 0; i < kWheels; ++i) {
    dm.tyre_grip[i] = std::clamp(tyres[i].grip_multiplier, 0.50, 1.08);
    dm.suspension_scale[i] = std::clamp(1.0 - 0.40 * damage.suspension, 0.50, 1.0);
    const double over = std::max(0.0, tyres[i].brake_temp_c - 720.0);
    const double fade = std::clamp(1.0 - over / 900.0, 0.55, 1.0);
    if (i < 2) front_fade = std::min(front_fade, fade);
    else rear_fade = std::min(rear_fade, fade);
  }
  dm.brake_power_axle = {front_fade, rear_fade};
  return dm;
}

void init_consumables(ConsumablesState& state, const CarParams& params, const MotorsportTuning& tuning,
                      double fuel_capacity_liters) {
  state = ConsumablesState{};
  state.fuel_capacity_liters = std::max(10.0, fuel_capacity_liters);
  state.fuel_liters = state.fuel_capacity_liters;
  state.base_mass_kg = params.mass;
  state.current_mass_kg = params.mass + state.fuel_liters * state.fuel_density_kg_per_l;
  for (size_t i = 0; i < kWheels; ++i) {
    const double cold_psi = (i < 2) ? tuning.tyre_psi_front : tuning.tyre_psi_rear;
    state.tyres[i].temp_inner_c = 66.0;
    state.tyres[i].temp_mid_c = 65.0;
    state.tyres[i].temp_outer_c = 64.0;
    state.tyres[i].pressure_psi = cold_psi * (273.15 + 65.0) / (273.15 + 22.0);
    state.tyres[i].wear = 0.0;
    state.tyres[i].brake_temp_c = 110.0;
    state.tyres[i].brake_glow = 0.0;
    state.tyres[i].grip_multiplier = 1.0;
  }
}

void step_consumables(ConsumablesState& state, const Vehicle& vehicle, const MotorsportTuning& tuning,
                      const HandlingPolicyConfig& policy, double dt, double ambient_c) {
  if (dt <= 0.0) return;
  const double speed = std::fabs(vehicle.speed());
  state.total_distance_m += speed * dt;

  // 1. Fuel consumption (liters/s scaled by RPM & throttle demand).
  if (policy.enable_fuel_mass && state.fuel_liters > 0.0) {
    const double rpm_frac = std::clamp(vehicle.rpm() / std::max(1000.0, vehicle.params().redline_rpm), 0.1, 1.2);
    const double load_frac = 0.12 + 0.88 * std::clamp(vehicle.applied_throttle(), 0.0, 1.0);
    const double burn_lps = 0.032 * rpm_frac * load_frac * policy.fuel_burn_scale;
    const double burned = std::min(state.fuel_liters, burn_lps * dt);
    state.fuel_liters -= burned;
    state.fuel_consumed_liters += burned;
  }
  state.current_mass_kg = state.base_mass_kg + state.fuel_liters * state.fuel_density_kg_per_l;

  // 2. Per-wheel 3-zone tyre thermal, dynamic PSI expansion, progressive wear, and brake rotor thermal fade.
  const auto& wheels = vehicle.wheels();
  const double lat_g = vehicle.lateral_g();
  for (size_t i = 0; i < kWheels; ++i) {
    auto& ts = state.tyres[i];
    const auto& w = wheels[i];
    const bool is_front = (i < 2);
    const bool is_right = (i == 1 || i == 3);
    const double cold_psi = is_front ? tuning.tyre_psi_front : tuning.tyre_psi_rear;
    const double camber_deg = is_front ? tuning.camber_front_deg : tuning.camber_rear_deg;

    // Slip energy + rolling carcass flexing heats tyres; airflow cools them toward ambient.
    const double slip_mag = std::min(2.5, std::hypot(w.slip_ratio, w.slip_angle));
    const double load_norm = std::clamp(w.load / 4000.0, 0.0, 2.5);
    const double cool_rate = 0.035 + 0.0022 * speed;
    const bool is_pirelli = (policy.kind == HandlingPolicyKind::kMotorsportPirelli);

    double heat_in = 0.0;
    double w_in = 1.0;
    double w_mid = 1.0;
    double w_out = 1.0;
    double pirelli_lat_load = 0.0;

    if (is_pirelli) {
      // FM4 Pirelli 360 Hz carcass model: camber angle + lateral slip load drive inner/mid/outer thermal gradient.
      const double lat_slip = std::min(1.5, std::fabs(w.slip_angle));
      pirelli_lat_load = std::clamp(std::fabs(lat_g) + lat_slip * 1.8, 0.0, 3.0);
      const double flex_heat = 1.0 + policy.pirelli_carcass_flex_gain * lat_slip * (0.6 + 0.4 * load_norm);
      heat_in = w.contact ? (0.45 * speed * 0.04 + 14.5 * slip_mag * load_norm) * policy.thermal_heat_rate * flex_heat
                          : 0.0;
      const double pirelli_camber_scale =
          0.12 + policy.pirelli_camber_sensitivity * (0.65 + 0.55 * pirelli_lat_load);
      const double camber_bias = std::clamp(-camber_deg * pirelli_camber_scale, -0.52, 0.52);
      const double corner_outer_bias =
          std::clamp((is_right ? -lat_g : lat_g) * (0.25 + 0.20 * policy.pirelli_carcass_flex_gain), -0.38, 0.38);
      const double psi_crown_bias = std::clamp((ts.pressure_psi - 32.0) * 0.03, -0.20, 0.25);

      w_in = std::clamp(1.0 + camber_bias - corner_outer_bias * 0.85, 0.40, 1.95);
      w_mid = std::clamp(1.0 + psi_crown_bias + 0.08 * policy.pirelli_carcass_flex_gain * pirelli_lat_load, 0.65, 1.65);
      w_out = std::clamp(1.0 - camber_bias + corner_outer_bias, 0.40, 1.95);
    } else {
      heat_in =
          w.contact ? (0.45 * speed * 0.04 + 14.5 * slip_mag * load_norm) * policy.thermal_heat_rate : 0.0;
      // Camber & lateral cornering load shift heat between inner, middle, and outer tread zones.
      const double camber_bias = std::clamp(-camber_deg * 0.12, -0.35, 0.35);  // negative camber warms inner shoulder
      const double corner_outer_bias = std::clamp((is_right ? -lat_g : lat_g) * 0.25, -0.30, 0.30);
      const double psi_crown_bias = std::clamp((ts.pressure_psi - 32.0) * 0.03, -0.20, 0.25);

      w_in = std::clamp(1.0 + camber_bias - corner_outer_bias, 0.45, 1.75);
      w_mid = std::clamp(1.0 + psi_crown_bias, 0.65, 1.55);
      w_out = std::clamp(1.0 - camber_bias + corner_outer_bias, 0.45, 1.75);
    }

    ts.temp_inner_c += (heat_in * w_in - (ts.temp_inner_c - ambient_c) * cool_rate) * dt;
    ts.temp_mid_c += (heat_in * w_mid - (ts.temp_mid_c - ambient_c) * cool_rate) * dt;
    ts.temp_outer_c += (heat_in * w_out - (ts.temp_outer_c - ambient_c) * cool_rate) * dt;
    // Lateral conduction between adjacent tread zones keeps temperatures realistic.
    const double cond = std::clamp(0.45 * dt, 0.0, 0.25);
    const double ti = ts.temp_inner_c, tm = ts.temp_mid_c, to = ts.temp_outer_c;
    ts.temp_inner_c = std::clamp(ti + (tm - ti) * cond, ambient_c, 220.0);
    ts.temp_mid_c = std::clamp(tm + ((ti + to) * 0.5 - tm) * cond, ambient_c, 220.0);
    ts.temp_outer_c = std::clamp(to + (tm - to) * cond, ambient_c, 220.0);

    // Ideal-gas dynamic tyre pressure expansion from mean carcass temperature.
    const double mean_t = ts.mean_temp_c();
    ts.pressure_psi = cold_psi * (273.15 + mean_t) / (273.15 + ambient_c);

    // Progressive tyre wear from distance + high slip + overheating.
    if (policy.enable_thermal_wear && w.contact) {
      const double overheat = 1.0 + std::max(0.0, (mean_t - 115.0) * 0.03);
      const double wear_delta = (0.000018 * speed + 0.0018 * slip_mag * load_norm) * overheat * policy.wear_rate_scale * dt;
      ts.wear = std::clamp(ts.wear + wear_delta, 0.0, 1.0);
      const double wear_mult = 1.0 - policy.grip_drop_at_full_wear * ts.wear;
      if (is_pirelli) {
        const double slip_a = std::fabs(w.slip_angle);
        const double flex_peak =
            (slip_a > 0.01) ? std::exp(-std::pow((slip_a - 0.11) / 0.11, 2.0)) : 0.0;
        const double flex_bonus =
            0.015 * std::clamp(policy.pirelli_carcass_flex_gain / 0.18, 0.0, 1.5) * flex_peak;
        const double camber_mult =
            1.0 + pirelli_camber_grip_bonus(camber_deg, policy.pirelli_camber_sensitivity, pirelli_lat_load) + flex_bonus;
        ts.grip_multiplier =
            pirelli_thermal_grip_curve(mean_t, policy.optimal_tyre_temp_c, policy.pirelli_carcass_flex_gain) *
            psi_grip_curve(ts.pressure_psi) * wear_mult * camber_mult;
      } else {
        ts.grip_multiplier =
            thermal_grip_curve(mean_t, policy.optimal_tyre_temp_c) * psi_grip_curve(ts.pressure_psi) * wear_mult;
      }
    } else {
      ts.grip_multiplier = 1.0;
    }

    // Brake rotor temperature + glow (using shaped brake input + axle balance bias).
    const double brake_cmd = std::max(std::clamp(w.brake, 0.0, 1.0), std::clamp(vehicle.shaped_input().brake, 0.0, 1.0));
    const double axle_bias = is_front ? tuning.brake_balance_front : (1.0 - tuning.brake_balance_front);
    const double brake_heat = brake_cmd * speed * (12.0 * axle_bias + 3.0) * tuning.brake_pressure_scale;
    const double brake_cool = (0.045 + 0.004 * speed) * (ts.brake_temp_c - ambient_c);
    ts.brake_temp_c = std::clamp(ts.brake_temp_c + (brake_heat - brake_cool) * dt, ambient_c, 1150.0);
    ts.brake_glow = std::clamp((ts.brake_temp_c - 420.0) / 500.0, 0.0, 1.0);
  }
}

void service_pit_stop(ConsumablesState& state, const MotorsportTuning& tuning, bool replace_tyres, bool refuel,
                      bool repair_damage) {
  if (replace_tyres) {
    for (size_t i = 0; i < kWheels; ++i) {
      const double cold_psi = (i < 2) ? tuning.tyre_psi_front : tuning.tyre_psi_rear;
      state.tyres[i].wear = 0.0;
      state.tyres[i].temp_inner_c = 78.0;
      state.tyres[i].temp_mid_c = 78.0;
      state.tyres[i].temp_outer_c = 78.0;
      state.tyres[i].pressure_psi = cold_psi * (273.15 + 78.0) / (273.15 + 22.0);
      state.tyres[i].grip_multiplier = 1.0;
    }
  }
  if (refuel) {
    state.fuel_liters = state.fuel_capacity_liters;
    state.current_mass_kg = state.base_mass_kg + state.fuel_liters * state.fuel_density_kg_per_l;
  }
  if (repair_damage) {
    state.damage = MechanicalDamageState{};
  }
}

namespace {

struct Obb3D {
  Vec3 c{};
  Vec3 u[3]{};
  double e[3]{};
  double radius = 0.0;
  double half_h = 0.0;
};

bool is_finite_vec(const Vec3& v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

Obb3D make_vehicle_obb(const Vehicle& v, const std::array<float, 3>* override_half_extents) {
  const auto& p = v.params();
  Obb3D box{};
  if (override_half_extents && (*override_half_extents)[0] > 0.1f && (*override_half_extents)[1] > 0.1f &&
      (*override_half_extents)[2] > 0.1f && std::isfinite((*override_half_extents)[0]) &&
      std::isfinite((*override_half_extents)[1]) && std::isfinite((*override_half_extents)[2])) {
    box.e[0] = double((*override_half_extents)[0]);
    box.e[1] = double((*override_half_extents)[1]);
    box.e[2] = double((*override_half_extents)[2]);
  } else {
    box.e[0] = std::max(0.35, 0.5 * p.size.x);
    box.e[1] = std::max(0.25, 0.5 * p.size.y);
    box.e[2] = std::max(0.80, 0.5 * p.size.z);
  }
  const Quat q = v.orientation();
  box.u[0] = rotate(q, {1.0, 0.0, 0.0});
  box.u[1] = rotate(q, {0.0, 1.0, 0.0});
  box.u[2] = rotate(q, {0.0, 0.0, 1.0});
  const Vec3 local_center{0.0, p.sill_height + box.e[1], p.body_box_z};
  box.c = v.position() + rotate(q, local_center);
  box.radius = std::sqrt(box.e[0] * box.e[0] + box.e[1] * box.e[1] + box.e[2] * box.e[2]);
  box.half_h = std::fabs(box.u[0].y) * box.e[0] + std::fabs(box.u[1].y) * box.e[1] + std::fabs(box.u[2].y) * box.e[2];
  return box;
}

double obb_proj_radius(const Obb3D& b, const Vec3& axis) {
  return b.e[0] * std::fabs(dot(b.u[0], axis)) + b.e[1] * std::fabs(dot(b.u[1], axis)) +
         b.e[2] * std::fabs(dot(b.u[2], axis));
}

bool point_in_obb(const Obb3D& b, const Vec3& pt, double tol = 1e-3) {
  const Vec3 d = pt - b.c;
  return std::fabs(dot(d, b.u[0])) <= b.e[0] + tol && std::fabs(dot(d, b.u[1])) <= b.e[1] + tol &&
         std::fabs(dot(d, b.u[2])) <= b.e[2] + tol;
}

Vec3 closest_point_on_obb(const Obb3D& b, const Vec3& pt) {
  const Vec3 d = pt - b.c;
  Vec3 q = b.c;
  for (int k = 0; k < 3; ++k) {
    const double proj = std::clamp(dot(d, b.u[k]), -b.e[k], b.e[k]);
    q = q + b.u[k] * proj;
  }
  return q;
}

bool sat_obb_3d(const Obb3D& a, const Obb3D& b, Vec3& out_normal_ab, double& out_penetration) {
  const Vec3 d = b.c - a.c;
  if (std::fabs(d.y) >= a.half_h + b.half_h) return false;
  const double max_r = a.radius + b.radius;
  if (dot(d, d) >= max_r * max_r) return false;

  double best_pen = 1e30;
  double best_score = 1e30;
  Vec3 best_axis{1.0, 0.0, 0.0};

  auto test_axis = [&](const Vec3& raw_axis, bool is_edge) -> bool {
    const double len2 = dot(raw_axis, raw_axis);
    if (len2 < 1e-10) return true;  // degenerate parallel cross-product; not a separating axis
    const Vec3 ax = raw_axis * (1.0 / std::sqrt(len2));
    const double reach = obb_proj_radius(a, ax) + obb_proj_radius(b, ax);
    const double proj = dot(d, ax);
    const double pen = reach - std::fabs(proj);
    if (pen <= 0.0) return false;  // separated!
    // Small tie-break preference for face axes over edge-edge axes for clean normals.
    const double score = pen + (is_edge ? 1e-3 : 0.0);
    if (score < best_score) {
      best_score = score;
      best_pen = pen;
      best_axis = (proj < 0.0) ? (ax * -1.0) : ax;  // oriented A -> B
    }
    return true;
  };

  for (int i = 0; i < 3; ++i) {
    if (!test_axis(a.u[i], false)) return false;
  }
  for (int j = 0; j < 3; ++j) {
    if (!test_axis(b.u[j], false)) return false;
  }
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      if (!test_axis(cross(a.u[i], b.u[j]), true)) return false;
    }
  }

  if (!(best_pen > 0.0) || !std::isfinite(best_pen)) return false;
  out_normal_ab = best_axis;
  out_penetration = best_pen;
  return true;
}

Vec3 compute_obb_contact_point(const Obb3D& a, const Obb3D& b) {
  Vec3 sum{};
  int count = 0;
  auto collect_corners = [&](const Obb3D& src, const Obb3D& dst) {
    for (double sx : {-1.0, 1.0}) {
      for (double sy : {-1.0, 1.0}) {
        for (double sz : {-1.0, 1.0}) {
          const Vec3 corner =
              src.c + src.u[0] * (src.e[0] * sx) + src.u[1] * (src.e[1] * sy) + src.u[2] * (src.e[2] * sz);
          if (point_in_obb(dst, corner, 1e-3)) {
            sum = sum + corner;
            ++count;
          }
        }
      }
    }
  };
  collect_corners(b, a);
  collect_corners(a, b);
  if (count > 0) {
    return sum * (1.0 / double(count));
  }
  return (closest_point_on_obb(a, b.c) + closest_point_on_obb(b, a.c)) * 0.5;
}

ImpactZone classify_impact_zone(const Obb3D& box, const Vec3& world_point, double& out_local_x) {
  const Vec3 d = world_point - box.c;
  const double lx = dot(d, box.u[0]);
  const double lz = dot(d, box.u[2]);
  out_local_x = lx;
  const double nx = lx / std::max(0.2, box.e[0]);
  const double nz = lz / std::max(0.2, box.e[2]);
  if (std::fabs(nz) >= std::fabs(nx)) {
    return (nz >= 0.0) ? ImpactZone::kFront : ImpactZone::kRear;
  }
  return (nx >= 0.0) ? ImpactZone::kRight : ImpactZone::kLeft;
}

void apply_vehicle_sim_damage(Vehicle& v, ImpactZone zone, double local_x, double closing_speed_ms, double impulse_ns,
                              double other_mass_kg) {
  if (closing_speed_ms < 2.5 && impulse_ns < 1800.0) return;
  const double self_mass = std::max(400.0, v.params().mass);
  const double mass_ratio = std::clamp(other_mass_kg / self_mass, 0.60, 1.60);
  const double speed_term = std::max(0.0, closing_speed_ms - 2.5) * 0.032;
  const double impulse_term = std::max(0.0, impulse_ns - 1800.0) / (self_mass * 38.0);
  const double sev = std::clamp(std::max(speed_term, impulse_term) * mass_ratio, 0.0, 0.45);
  if (sev <= 1e-5) return;

  Vehicle::DamageMods dm = v.damage_mods();
  dm.mechanical_damage = true;
  dm.sputter_full_rate = true;
  dm.aero_drag = std::min(2.0, dm.aero_drag + sev * 0.50);

  const double side_sign = (local_x >= 0.0) ? 1.0 : -1.0;
  switch (zone) {
    case ImpactZone::kFront:
      dm.engine_damage = std::min(1.0, dm.engine_damage + sev * 0.85);
      dm.engine_torque = std::clamp(1.0 - 0.55 * dm.engine_damage, 0.35, 1.0);
      dm.aero_downforce_front = std::clamp(dm.aero_downforce_front - sev * 0.85, 0.25, 1.0);
      dm.brake_power_axle[0] = std::clamp(dm.brake_power_axle[0] - sev * 0.55, 0.30, 1.0);
      dm.steer_pull_rad = std::clamp(dm.steer_pull_rad + side_sign * sev * 0.06, -0.07, 0.07);
      dm.suspension_scale[0] = std::clamp(dm.suspension_scale[0] - sev * 0.55, 0.35, 1.0);
      dm.suspension_scale[1] = std::clamp(dm.suspension_scale[1] - sev * 0.55, 0.35, 1.0);
      break;
    case ImpactZone::kRear:
      dm.aero_downforce_rear = std::clamp(dm.aero_downforce_rear - sev * 0.85, 0.25, 1.0);
      dm.shift_time_scale = std::min(3.5, dm.shift_time_scale + sev * 0.90);
      dm.brake_power_axle[1] = std::clamp(dm.brake_power_axle[1] - sev * 0.50, 0.30, 1.0);
      dm.suspension_scale[2] = std::clamp(dm.suspension_scale[2] - sev * 0.55, 0.35, 1.0);
      dm.suspension_scale[3] = std::clamp(dm.suspension_scale[3] - sev * 0.55, 0.35, 1.0);
      dm.engine_damage = std::min(1.0, dm.engine_damage + sev * 0.20);
      dm.engine_torque = std::clamp(1.0 - 0.55 * dm.engine_damage, 0.35, 1.0);
      break;
    case ImpactZone::kLeft:
      dm.steer_pull_rad = std::clamp(dm.steer_pull_rad - sev * 0.08, -0.07, 0.07);
      dm.suspension_scale[0] = std::clamp(dm.suspension_scale[0] - sev * 0.75, 0.35, 1.0);
      dm.suspension_scale[2] = std::clamp(dm.suspension_scale[2] - sev * 0.75, 0.35, 1.0);
      dm.brake_power_axle[0] = std::clamp(dm.brake_power_axle[0] - sev * 0.30, 0.30, 1.0);
      dm.brake_power_axle[1] = std::clamp(dm.brake_power_axle[1] - sev * 0.30, 0.30, 1.0);
      break;
    case ImpactZone::kRight:
      dm.steer_pull_rad = std::clamp(dm.steer_pull_rad + sev * 0.08, -0.07, 0.07);
      dm.suspension_scale[1] = std::clamp(dm.suspension_scale[1] - sev * 0.75, 0.35, 1.0);
      dm.suspension_scale[3] = std::clamp(dm.suspension_scale[3] - sev * 0.75, 0.35, 1.0);
      dm.brake_power_axle[0] = std::clamp(dm.brake_power_axle[0] - sev * 0.30, 0.30, 1.0);
      dm.brake_power_axle[1] = std::clamp(dm.brake_power_axle[1] - sev * 0.30, 0.30, 1.0);
      break;
  }

  dm.aero_downforce = 0.5 * (dm.aero_downforce_front + dm.aero_downforce_rear);
  dm.brake_power = 0.5 * (dm.brake_power_axle[0] + dm.brake_power_axle[1]);
  v.set_damage_mods(dm);
}

}  // namespace

size_t resolve_multi_car_contacts(std::span<Vehicle*> vehicles, std::span<const std::array<float, 3>> half_extents,
                                  bool apply_sim_damage, std::vector<CarContactEvent>* out_events,
                                  const MultiCarContactConfig* contact_cfg) {
  if (out_events) out_events->clear();
  const size_t n = vehicles.size();
  if (n < 2) return 0;

  const MultiCarContactConfig cfg = contact_cfg ? *contact_cfg : MultiCarContactConfig{};
  const double restitution = std::clamp(cfg.restitution, 0.0, 1.0), friction = std::clamp(cfg.friction, 0.0, 1.0);
  const double player_ang_scale = std::clamp(cfg.player_angular_scale, 0.0, 1.0);
  const double ai_ang_scale = std::clamp(cfg.ai_angular_scale, 0.0, 1.0);

  size_t resolved_pairs = 0;
  for (size_t i = 0; i < n; ++i) {
    Vehicle* a = vehicles[i];
    if (!a || !is_finite_vec(a->position()) || !is_finite_vec(a->velocity())) continue;
    const std::array<float, 3>* he_a = (i < half_extents.size()) ? &half_extents[i] : nullptr;
    const double ang_scale_a = (i == 0) ? player_ang_scale : ai_ang_scale;

    for (size_t j = i + 1; j < n; ++j) {
      Vehicle* b = vehicles[j];
      if (!b || !is_finite_vec(b->position()) || !is_finite_vec(b->velocity())) continue;
      const std::array<float, 3>* he_b = (j < half_extents.size()) ? &half_extents[j] : nullptr;
      const double ang_scale_b = (j == 0) ? player_ang_scale : ai_ang_scale;

      const Obb3D obb_a = make_vehicle_obb(*a, he_a), obb_b = make_vehicle_obb(*b, he_b);
      Vec3 normal{};
      double pen = 0.0;
      if (!sat_obb_3d(obb_a, obb_b, normal, pen)) continue;

      const Vec3 contact_pt = compute_obb_contact_point(obb_a, obb_b);
      double local_xa = 0.0, local_xb = 0.0;
      const ImpactZone zone_a = classify_impact_zone(obb_a, contact_pt, local_xa);
      const ImpactZone zone_b = classify_impact_zone(obb_b, contact_pt, local_xb);

      // Inverse-mass positional separation (never shove a grounded car downward on vertical contacts).
      const double inv_ma = 1.0 / std::max(300.0, a->params().mass), inv_mb = 1.0 / std::max(300.0, b->params().mass);
      const double push = std::clamp(pen, 0.0, 2.5);
      if (std::fabs(normal.y) > 0.75) {
        (normal.y > 0.0 ? b : a)->translate({0.0, push, 0.0});
      } else {
        a->translate(normal * (-push * inv_ma / (inv_ma + inv_mb)));
        b->translate(normal * (push * inv_mb / (inv_ma + inv_mb)));
      }

      // Momentum-conserving normal + tangential Coulomb friction impulse (linear + yaw angular).
      const Vec3 rel_v = b->point_velocity(contact_pt) - a->point_velocity(contact_pt);
      const double vn = dot(rel_v, normal);
      double j_imp = 0.0;
      double closing = 0.0;
      if (std::isfinite(vn) && vn < 0.0) {
        closing = -vn;
        const double ia = a->inverse_mass_along(contact_pt, normal, ang_scale_a);
        const double ib = b->inverse_mass_along(contact_pt, normal, ang_scale_b);
        if (std::isfinite(ia) && std::isfinite(ib) && ia + ib > 1e-12) {
          j_imp = (1.0 + restitution) * closing / (ia + ib);
          if (std::isfinite(j_imp) && j_imp > 0.0) {
            a->apply_impulse(contact_pt, normal * (-j_imp), ang_scale_a);
            b->apply_impulse(contact_pt, normal * j_imp, ang_scale_b);

            // Coulomb friction impulse along tangent plane.
            Vec3 tang = rel_v - normal * vn;
            if (std::fabs(normal.y) <= 0.75) tang.y = 0.0;
            const double tl = std::sqrt(dot(tang, tang));
            if (tl > 1e-6 && std::isfinite(tl)) {
              tang = tang * (1.0 / tl);
              const double it = a->inverse_mass_along(contact_pt, tang, ang_scale_a) +
                                b->inverse_mass_along(contact_pt, tang, ang_scale_b);
              if (std::isfinite(it) && it > 1e-12) {
                const double jt = std::min(friction * j_imp, tl / it);
                if (std::isfinite(jt) && jt > 0.0) {
                  a->apply_impulse(contact_pt, tang * jt, ang_scale_a);
                  b->apply_impulse(contact_pt, tang * (-jt), ang_scale_b);
                }
              }
            }
          }
        }
      }

      if (apply_sim_damage) {
        apply_vehicle_sim_damage(*a, zone_a, local_xa, closing, j_imp, b->params().mass);
        apply_vehicle_sim_damage(*b, zone_b, local_xb, closing, j_imp, a->params().mass);
      }

      if (out_events) {
        CarContactEvent ev{};
        ev.vehicle_a = i;
        ev.vehicle_b = j;
        ev.world_point = contact_pt;
        ev.world_normal = normal;
        ev.penetration_m = pen;
        ev.impulse_ns = j_imp;
        ev.relative_speed_ms = closing;
        ev.zone_a = zone_a;
        ev.zone_b = zone_b;
        out_events->push_back(ev);
      }
      ++resolved_pairs;
    }
  }
  return resolved_pairs;
}

MultiCarContactStats resolve_multi_car_contacts(std::span<Vehicle*> vehicles, std::span<ConsumablesState> consumables) {
  MultiCarContactStats stats{};
  std::vector<CarContactEvent> events;
  const std::span<const std::array<float, 3>> no_extents{};
  const size_t pairs = resolve_multi_car_contacts(vehicles, no_extents, /*apply_sim_damage=*/false, &events);
  stats.contact_pairs = static_cast<uint32_t>(pairs);
  for (const auto& ev : events) {
    stats.max_closing_speed_ms = std::max(stats.max_closing_speed_ms, ev.relative_speed_ms);
    // Transfer mechanical damage to optional consumables state on hard impacts (> 4 m/s closing speed).
    if (ev.relative_speed_ms > 4.0) {
      const double dmg = std::clamp((ev.relative_speed_ms - 4.0) * 0.015, 0.0, 0.25);
      if (ev.vehicle_a < consumables.size()) {
        consumables[ev.vehicle_a].damage.aero = std::clamp(consumables[ev.vehicle_a].damage.aero + dmg, 0.0, 1.0);
        consumables[ev.vehicle_a].damage.suspension =
            std::clamp(consumables[ev.vehicle_a].damage.suspension + dmg * 0.5, 0.0, 1.0);
      }
      if (ev.vehicle_b < consumables.size()) {
        consumables[ev.vehicle_b].damage.aero = std::clamp(consumables[ev.vehicle_b].damage.aero + dmg, 0.0, 1.0);
        consumables[ev.vehicle_b].damage.suspension =
            std::clamp(consumables[ev.vehicle_b].damage.suspension + dmg * 0.5, 0.0, 1.0);
      }
    }
  }
  return stats;
}

DraftState compute_field_draft(size_t self_index, std::span<const Vehicle* const> field) {
  if (self_index >= field.size() || !field[self_index]) return DraftState{};
  auto to_dc = [](const Vehicle& v) {
    DraftCar dc{};
    dc.position = v.position();
    dc.forward = rotate(v.orientation(), {0.0, 0.0, 1.0});
    dc.speed = std::fabs(v.speed());
    dc.width = v.params().size.x;
    dc.front_df_coeff = v.params().aero_part_df_front;
    dc.rear_df_coeff = v.params().aero_part_df_rear;
    return dc;
  };
  const DraftCar self_dc = to_dc(*field[self_index]);
  std::vector<DraftCar> leaders;
  leaders.reserve(field.size());
  for (size_t i = 0; i < field.size(); ++i) {
    if (i == self_index || !field[i]) continue;
    leaders.push_back(to_dc(*field[i]));
  }
  if (leaders.empty()) return DraftState{};
  return compute_follower_draft(self_dc, leaders.data(), leaders.size());
}

void PitStopController::request_pit_entry() {
  if (state == PitState::kOnTrack) {
    state = PitState::kPitEntry;
    spline_cursor = 0;
  }
}

bool PitStopController::step(Vehicle& vehicle, ConsumablesState& consumables, const MotorsportTuning& tuning,
                             std::span<const std::array<float, 3>> pit_in_spline,
                             std::span<const std::array<float, 3>> pit_out_spline, double dt, Input& out_input) {
  if (state == PitState::kOnTrack) return false;
  out_input = Input{};

  auto follow_spline = [&](std::span<const std::array<float, 3>> sp, double target_speed) -> bool {
    if (sp.empty()) return true;
    const Vec3 pos = vehicle.position();
    // Advance cursor toward nearest forward point.
    while (spline_cursor + 1 < sp.size()) {
      const double d_cur = std::hypot(double(sp[spline_cursor][0]) - pos.x, double(sp[spline_cursor][2]) - pos.z);
      const double d_nxt =
          std::hypot(double(sp[spline_cursor + 1][0]) - pos.x, double(sp[spline_cursor + 1][2]) - pos.z);
      if (d_nxt <= d_cur || d_cur < 3.5) ++spline_cursor;
      else break;
    }
    const size_t aim_idx = std::min(sp.size() - 1, spline_cursor + 3);
    const Vec3 fwd = rotate(vehicle.orientation(), {0.0, 0.0, 1.0});
    const Vec3 right = rotate(vehicle.orientation(), {1.0, 0.0, 0.0});
    const double dx = double(sp[aim_idx][0]) - pos.x;
    const double dz = double(sp[aim_idx][2]) - pos.z;
    const double lat = dx * right.x + dz * right.z;
    const double lon = std::max(0.5, dx * fwd.x + dz * fwd.z);
    out_input.steer = std::clamp(std::atan2(lat, lon) * 1.6, -1.0, 1.0);
    const double spd = std::fabs(vehicle.speed());
    if (spd < target_speed - 0.6) out_input.throttle = 0.55;
    else if (spd > target_speed + 0.6) out_input.brake = 0.65;
    else out_input.throttle = 0.15;

    const double dist_end = std::hypot(double(sp.back()[0]) - pos.x, double(sp.back()[2]) - pos.z);
    return dist_end < 4.5 || spline_cursor + 1 >= sp.size();
  };

  if (state == PitState::kPitEntry) {
    if (follow_spline(pit_in_spline, pit_speed_limit_ms)) {
      state = PitState::kPitServicing;
      service_timer_s = service_duration_s;
    }
    return true;
  }

  if (state == PitState::kPitServicing) {
    out_input.throttle = 0.0;
    out_input.brake = 1.0;
    service_timer_s -= dt;
    if (service_timer_s <= 0.0) {
      service_pit_stop(consumables, tuning, /*replace_tyres=*/true, /*refuel=*/true, /*repair_damage=*/true);
      ++stops_completed;
      state = PitState::kPitExit;
      spline_cursor = 0;
    }
    return true;
  }

  if (state == PitState::kPitExit) {
    if (follow_spline(pit_out_spline, pit_speed_limit_ms)) {
      state = PitState::kOnTrack;
      spline_cursor = 0;
    }
    return true;
  }

  return false;
}

}  // namespace drive
