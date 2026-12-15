// Pluggable Handling Policies, 360 Hz Consumables (3-Zone Tyre Thermal/PSI/Wear,
// Fuel, Brake Thermal Fade, Mechanical Damage), Full Motorsport Tuning Setup,
// Multi-Car Contact/Drafting & Pit-Stop Controller (ARCH-13, ARCH-14, ARCH-15, ARCH-36).
// Zero per-substep virtual dispatch; FH1 physics remains bit-identical under kForzaHorizon.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "drive/from_physics.h"
#include "drive/vehicle.h"

namespace drive {

// Zero-overhead per-vehicle handling policy selector (ARCH-13).
enum class HandlingPolicyKind : uint8_t {
  kForzaHorizon = 0,       // FH1/FH2 (bit-identical baseline)
  kMotorsport360Hz = 1,    // FM3 circuit 360 Hz thermal/wear/fuel/brake fade
  kMotorsportPirelli = 2,  // FM4 Pirelli carcass slip/thermal curve
  kArcadeSimcade = 3,      // Future non-Forza arcade racers (boost/drift)
};

struct HandlingPolicyConfig {
  HandlingPolicyKind kind = HandlingPolicyKind::kForzaHorizon;
  double substep_hz = 360.0;
  bool enable_thermal_wear = false;
  bool enable_fuel_mass = false;
  bool enable_brake_fade = false;
  bool enable_drafting = true;
  double thermal_heat_rate = 1.0;
  double wear_rate_scale = 1.0;
  double fuel_burn_scale = 1.0;
  double optimal_tyre_temp_c = 92.0;
  double grip_drop_at_full_wear = 0.30;  // 30% grip loss at wear == 1.0
  double boost_torque_mult = 1.0;        // >1.0 for arcade nitrous/boost
  bool simulation_steering = false;      // FM4 Simulation Steering (direct 1:1 unassisted steering)
  double pirelli_camber_sensitivity = 0.0;  // >0 for kMotorsportPirelli: negative camber thermal/grip coupling
  double pirelli_carcass_flex_gain = 0.0;   // >0 for kMotorsportPirelli: progressive slip peak & hot cliff
};

HandlingPolicyConfig handling_policy_for_game(std::string_view game_id);

// FM4 Normal vs Simulation Steering shaper: Normal applies subtle speed-dependent smoothing
// and counter-steer damping; Simulation Steering delivers direct 1:1 unassisted linearity.
double shape_simulation_steering(double raw_steer, double speed_mps, double yaw_rate_rad_s, bool simulation_mode);

// Full Motorsport Tuning Setup (ARCH-36) — persisted per car & applied directly to CarParams.
struct MotorsportTuning {
  double tyre_psi_front = 30.0;        // 15..55 PSI (cold)
  double tyre_psi_rear = 30.0;         // 15..55 PSI (cold)
  double final_drive = 3.70;           // 2.20..6.10
  std::array<double, 8> gears{3.30, 2.13, 1.55, 1.21, 1.00, 0.82, -1.0, -1.0};  // ratios 1..8 (<0 = stock)
  double camber_front_deg = -1.2;      // -5.0..+5.0 deg
  double camber_rear_deg = -0.8;       // -5.0..+5.0 deg
  double toe_front_deg = 0.0;          // -5.0..+5.0 deg
  double toe_rear_deg = -0.1;          // -5.0..+5.0 deg
  double caster_deg = 5.5;             // 1.0..7.0 deg
  double arb_front = 24.0;             // 1..65
  double arb_rear = 18.0;              // 1..65
  double spring_front_n_per_mm = 95.0; // N/mm -> *1000 N/m
  double spring_rear_n_per_mm = 82.0;  // N/mm -> *1000 N/m
  double ride_height_front_m = 0.0;    // delta meters (-0.06..+0.06)
  double ride_height_rear_m = 0.0;     // delta meters (-0.06..+0.06)
  double rebound_front = 8.5;          // 1..20 -> N s/m scale
  double rebound_rear = 7.5;           // 1..20
  double bump_front = 5.5;             // 1..20
  double bump_rear = 5.0;              // 1..20
  double downforce_front_n = 450.0;    // N at 200 km/h reference
  double downforce_rear_n = 680.0;     // N at 200 km/h reference
  double brake_balance_front = 0.54;   // 0.30..0.75 (front share)
  double brake_pressure_scale = 1.0;   // 0.50..2.00
  double diff_accel_front = -1.0;      // <0 = stock, else 0..1 (FWD/AWD)
  double diff_decel_front = -1.0;      // <0 = stock, else 0..1 (FWD/AWD)
  double diff_accel_rear = 0.45;       // 0..1
  double diff_decel_rear = 0.25;       // 0..1
  double diff_center_split = 0.65;     // 0..1 rear torque share (AWD)
};

// Converts MotorsportTuning into a drive::CarTune anchored to `base_params`,
// preserving 7-speed and 8-speed gearboxes and stock DB baselines for unmodified sliders.
CarTune motorsport_tuning_to_car_tune(const MotorsportTuning& tuning, const CarParams& base_params);

// Applies modified MotorsportTuning sliders onto `params`, preserving 7/8-speed
// gearboxes and stock DB baselines for unmodified sliders.
void apply_motorsport_tuning_to_params(const MotorsportTuning& tuning, CarParams& params);

// Applies tuning sliders onto `CarParams`, clamped to physically valid bounds
// (delegates to apply_motorsport_tuning_to_params).
void apply_tuning_to_car_params(const MotorsportTuning& tuning, CarParams& params);

// Clean key=value persistence for per-title tuning setups (`games/<id>/tunes/`).
std::string serialize_tuning(const MotorsportTuning& tuning);
bool parse_tuning(std::string_view text, MotorsportTuning& out);

// Per-wheel 3-zone tyre thermal, pressure, wear, and brake state (ARCH-14).
struct TyreThermalState {
  double temp_inner_c = 68.0;
  double temp_mid_c = 66.0;
  double temp_outer_c = 64.0;
  double pressure_psi = 30.0;
  double wear = 0.0;            // 0 = brand new, 1 = completely worn
  double brake_temp_c = 120.0;  // deg C (>750 C fades braking)
  double brake_glow = 0.0;      // [0..1] normalized rotor glow
  double grip_multiplier = 1.0; // combined thermal + PSI + wear multiplier

  double mean_temp_c() const { return (temp_inner_c + temp_mid_c + temp_outer_c) / 3.0; }
};

// Mechanical damage channels (ARCH-14).
struct MechanicalDamageState {
  double engine = 0.0;        // [0..1]
  double transmission = 0.0;  // [0..1]
  double aero = 0.0;          // [0..1]
  double suspension = 0.0;    // [0..1]
  double clutch = 0.0;        // [0..1]
  double steering = 0.0;      // [0..1]
};

// Full runtime consumables state for one vehicle (ARCH-14).
struct ConsumablesState {
  std::array<TyreThermalState, kWheels> tyres{};
  MechanicalDamageState damage{};
  double fuel_liters = 55.0;
  double fuel_capacity_liters = 55.0;
  double fuel_density_kg_per_l = 0.75;
  double fuel_consumed_liters = 0.0;
  double base_mass_kg = 1400.0;
  double current_mass_kg = 1441.25;
  double total_distance_m = 0.0;

  double fuel_fraction() const {
    return fuel_capacity_liters > 1e-6 ? std::clamp(fuel_liters / fuel_capacity_liters, 0.0, 1.0) : 0.0;
  }
  double max_tyre_wear() const;
  Vehicle::DamageMods to_damage_mods() const;
};

void init_consumables(ConsumablesState& state, const CarParams& params, const MotorsportTuning& tuning,
                      double fuel_capacity_liters = 55.0);

void step_consumables(ConsumablesState& state, const Vehicle& vehicle, const MotorsportTuning& tuning,
                      const HandlingPolicyConfig& policy, double dt_seconds, double ambient_c = 22.0);

void service_pit_stop(ConsumablesState& state, const MotorsportTuning& tuning, bool replace_tyres = true,
                      bool refuel = true, bool repair_damage = true);

// Multi-car 3D OBB rigid-body contact resolution + drafting wake (ARCH-15).
enum class ImpactZone : uint8_t {
  kFront = 0,
  kRear = 1,
  kLeft = 2,
  kRight = 3,
};

struct CarContactEvent {
  size_t vehicle_a = 0;
  size_t vehicle_b = 0;
  Vec3 world_point{};
  Vec3 world_normal{};  // unit normal pointing from A -> B
  double penetration_m = 0.0;
  double impulse_ns = 0.0;         // normal impulse magnitude (N*s)
  double relative_speed_ms = 0.0;  // closing speed along normal (m/s, >= 0)
  ImpactZone zone_a = ImpactZone::kFront;
  ImpactZone zone_b = ImpactZone::kFront;
};

struct MultiCarContactStats {
  uint32_t contact_pairs = 0;
  double max_closing_speed_ms = 0.0;
};

struct MultiCarContactConfig {
  double restitution = 0.22;
  double friction = 0.30;
  double player_angular_scale = 0.65;  // PhysicsSettings Collision\PlayerTorqueScale (0.0 in Horizon)
  double ai_angular_scale = 0.65;      // PhysicsSettings Collision\RaceCarTorqueScaleInRace (0.2 in Horizon)
};

// 3D OBB multi-car collision resolution with momentum-conserving linear + yaw
// angular impulse and optional Simulation mechanical damage applied onto
// Vehicle::damage_mods(). Returns the number of resolved contact pairs.
size_t resolve_multi_car_contacts(std::span<Vehicle*> vehicles, std::span<const std::array<float, 3>> half_extents,
                                  bool apply_sim_damage, std::vector<CarContactEvent>* out_events = nullptr,
                                  const MultiCarContactConfig* contact_cfg = nullptr);

MultiCarContactStats resolve_multi_car_contacts(std::span<Vehicle*> vehicles,
                                                std::span<ConsumablesState> consumables = {});

DraftState compute_field_draft(size_t self_index, std::span<const Vehicle* const> field);

// Pit-lane speed limiter, spline autopilot handoff, and timed pit-box service (ARCH-15).
enum class PitState : uint8_t {
  kOnTrack = 0,
  kPitEntry = 1,
  kPitServicing = 2,
  kPitExit = 3,
};

struct PitStopController {
  PitState state = PitState::kOnTrack;
  double pit_speed_limit_ms = 60.0 / 3.6;  // 60 km/h pit lane limiter
  double service_timer_s = 0.0;
  double service_duration_s = 4.5;         // tyres + fuel + repairs
  uint32_t stops_completed = 0;
  size_t spline_cursor = 0;

  void request_pit_entry();
  // Returns true when pit controller overrides raw driver Input (entry/service/exit).
  bool step(Vehicle& vehicle, ConsumablesState& consumables, const MotorsportTuning& tuning,
            std::span<const std::array<float, 3>> pit_in_spline,
            std::span<const std::array<float, 3>> pit_out_spline, double dt_seconds, Input& out_input);
};

}  // namespace drive
