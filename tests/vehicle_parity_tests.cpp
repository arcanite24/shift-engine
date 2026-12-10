// Regression tests for vehicle physics and upgrade parity fixes:
// - EnableRWDLaunchAssist default-off and forward speed ramp (5..11 m/s)
// - Pad steering narrow-lock arming from straight driving at speed
// - Sequential braking downshifts (no kGearChange skip / kClutchOut chaining)
// - Driven wheelspin upshift guard and immediate ABS pressure recovery
// - Tire width upgrade preserving outer radius and sidewall stretch on FH1 disc
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

#include "cars/physics.h"
#include "cars/sources.h"
#include "drive/controls.h"
#include "drive/from_physics.h"
#include "drive/mesh_ground.h"
#include "drive/surface_types.h"
#include "drive/vehicle.h"

namespace {

int g_failures = 0;

void check_impl(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL [line %d]: %s\n", line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check_impl((expr), #expr, __LINE__)

drive::CarParams make_rwd_roadster() {
  drive::CarParams p{};
  const double r = 0.2888;
  p.wheel_centres = {drive::Vec3{-0.71, r, 1.13}, drive::Vec3{0.71, r, 1.13}, drive::Vec3{-0.71, r, -1.13},
                     drive::Vec3{0.71, r, -1.13}};
  p.tyre_radius = {r, r, r, r};
  p.centre_of_mass = {0, 0.422, 0.02};
  p.mass = 900.0;
  p.layout = drive::CarParams::Layout::kRear;
  p.redline_rpm = 7300.0;
  p.torque_curve_max_rpm = 8500.0;
  p.torque_scale = 340.0;
  p.gears = {3.136, 1.888, 1.330, 1.000, 0.814};
  p.final_drive = 4.10;
  p.max_steer = 42.0 * 3.14159265358979323846 / 180.0;
  p.use_per_car_brakes = false;
  p.front_brake_torque = 3200.0;
  p.rear_brake_torque = 1800.0;
  return p;
}

void test_rwd_launch_assist_default_and_ramp() {
  const drive::CarParams defaults{};
  CHECK(!defaults.enable_rwd_launch_assist);

  // Verify PhysicsSettings without EnableRWDLaunchAssist keeps it disabled,
  // and setting it explicitly turns it on.
  cars::PhysicsSettings s_off{};
  cars::PhysicsSettings s_on{};
  std::string err;
  CHECK(cars::parse_physics_settings("EnableRWDLaunchAssist 1\n", s_on, &err));
  CHECK(s_off.get("EnableRWDLaunchAssist", 0.0) < 0.5);
  CHECK(s_on.get("EnableRWDLaunchAssist", 0.0) >= 0.5);

  // Below 5 m/s, the forward ramp is 0 so enabling RWD launch assist must not
  // artificially clamp low-speed launch wheelspin relative to disabled.
  drive::CarParams p_off = make_rwd_roadster();
  p_off.enable_rwd_launch_assist = false;
  drive::CarParams p_on = p_off;
  p_on.enable_rwd_launch_assist = true;

  const drive::FlatGround flat;
  drive::Vehicle v_off(p_off), v_on(p_on);
  v_off.reset({0, 0, 0}, 0);
  v_on.reset({0, 0, 0}, 0);
  for (int i = 0; i < 60; ++i) {
    v_off.step({0, 1.0, 0, false}, flat);
    v_on.step({0, 1.0, 0, false}, flat);
  }
  CHECK(v_off.speed() < 5.0);
  CHECK(std::fabs(v_off.speed() - v_on.speed()) < 0.05);
}

void test_pad_turn_in_keeps_narrow_lock_armed() {
  const drive::CarParams p = make_rwd_roadster();
  const drive::FlatGround flat;
  drive::Vehicle v(p);
  v.launch({0, 0, 0}, 0, 14.0);

  // Drive straight at speed for 0.5 s so centered_straight is active.
  for (int i = 0; i < 60; ++i) v.step({0.0, 0.3, 0.0, false}, flat);
  CHECK(v.speed() > 12.0);
  CHECK(std::fabs(v.wheels()[0].steer) < 0.02);

  // Snap full left pad stick: initial turn-in must target the speed-sensitive
  // narrowed lock rather than sweeping toward 42 deg full lock.
  double max_abs_steer_deg = 0.0;
  for (int i = 0; i < 18; ++i) {
    v.step({-1.0, 0.3, 0.0, false}, flat);
    const double deg = std::fabs(v.wheels()[0].steer) * 180.0 / 3.14159265358979323846;
    if (deg > max_abs_steer_deg) max_abs_steer_deg = deg;
  }
  CHECK(max_abs_steer_deg > 4.0);
  CHECK(max_abs_steer_deg < 22.0);
}

void test_braking_downshifts_complete_sequentially() {
  const drive::CarParams p = make_rwd_roadster();
  const drive::FlatGround flat;
  drive::Vehicle v(p);
  v.launch({0, 0, 0}, 0, 34.0);
  for (int i = 0; i < 12; ++i) v.step({0, 0.5, 0, false}, flat);
  CHECK(v.gear() >= 3);

  bool saw_gear2_engaged = false;
  bool skipped_3_to_1 = false;
  int gear2_steps = 0;
  int prev_gear = v.gear();
  for (int i = 0; i < 420; ++i) {
    v.step({0, 0.0, 1.0, false}, flat);
    const int g = v.gear();
    if (prev_gear >= 3 && g == 1) skipped_3_to_1 = true;
    if (g == 2) {
      ++gear2_steps;
      if (v.gear_state() == drive::Vehicle::GearState::kEngaged) saw_gear2_engaged = true;
    }
    prev_gear = g;
    if (v.speed() < 1.0) break;
  }
  CHECK(!skipped_3_to_1);
  CHECK(saw_gear2_engaged);
  CHECK(gear2_steps >= 40);
}

void test_wheelspin_upshift_guard_and_abs_decel() {
  drive::CarParams p = make_rwd_roadster();
  p.torque_scale = 520.0;  // induce sustained RWD 1st-gear wheelspin
  const drive::FlatGround flat;
  drive::Vehicle v(p);
  v.reset({0, 0, 0}, 0);
  // Launch under WOT for 1.2 s: high wheelspin must hold 1st gear past the old
  // 0.35 s redline timeout rather than shifting prematurely into 2nd.
  bool held_first_under_spin = false;
  for (int i = 0; i < 144; ++i) {
    v.step({0, 1.0, 0, false}, flat);
    const double rear_sr = 0.5 * (std::fabs(v.wheels()[2].slip_ratio) + std::fabs(v.wheels()[3].slip_ratio));
    if (v.gear() == 1 && v.rpm() > 6900.0 && rear_sr > 1.0) held_first_under_spin = true;
  }
  CHECK(held_first_under_spin);

  // Straight-line ABS stop from 25 m/s should maintain strong deceleration.
  drive::Vehicle vb(make_rwd_roadster());
  vb.launch({0, 0, 0}, 0, 25.0);
  for (int i = 0; i < 12; ++i) vb.step({0, 0.2, 0, false}, flat);
  const double v0 = vb.speed();
  const double t0 = vb.time();
  double t_half = -1.0;
  for (int i = 0; i < 240; ++i) {
    vb.step({0, 0.0, 1.0, false}, flat);
    if (vb.speed() <= 10.0) {
      t_half = vb.time() - t0;
      break;
    }
  }
  CHECK(t_half > 0.0);
  const double abs_decel = (v0 - 10.0) / t_half;
  CHECK(abs_decel > 11.0);
}

void test_miata_upgrade_tire_radius_and_aspect() {
  const char* root = std::getenv("SHIFT_GAME_ROOT");
  if (!root || !*root) return;

  cars::Install inst;
  std::string err;
  if (!cars::discover_install(root, {}, {}, inst, &err)) return;

  cars::PhysicsSettings settings;
  CHECK(cars::load_physics_settings(inst.media / "physics.zip", settings, &err));

  // Compare stock MAZ_Miata_94 (CarId 1110) against upgraded tire width (235 mm)
  // and sport camshaft (558001).
  cars::FittedParts upgraded;
  upgraded["List_UpgradeCarBodyTireWidthFront"] = 1110005;
  upgraded["List_UpgradeCarBodyTireWidthRear"] = 1110005;
  upgraded["List_UpgradeEngineCamshaft"] = 558001;

  std::vector<cars::CarPhysics> stock_rows, upg_rows;
  const std::vector<cars::FittedParts> fitted{upgraded};
  CHECK(cars::load_car_physics(inst, {1110}, stock_rows, &err));
  CHECK(cars::load_car_physics(inst, {1110}, upg_rows, &err, &fitted));
  if (stock_rows.size() != 1 || upg_rows.size() != 1) return;

  drive::CarParams stock{}, upg{};
  drive::geometry_from_physics(stock_rows[0], stock);
  drive::apply_physics(stock_rows[0], settings, stock);
  drive::geometry_from_physics(upg_rows[0], upg);
  drive::apply_physics(upg_rows[0], settings, upg);

  // Outer tire radius must be preserved (~0.2888 m), sidewall stretch stays
  // ~1.454 (not clamped to 1.500), width scale reflects 235 mm, redline is
  // 7300 rpm, and EnableRWDLaunchAssist stays off by default.
  CHECK(std::fabs(stock.tyre_radius[0] - 0.2888) < 0.002);
  CHECK(std::fabs(upg.tyre_radius[0] - stock.tyre_radius[0]) < 0.001);
  CHECK(std::fabs(upg.tyre_radius[2] - stock.tyre_radius[2]) < 0.001);
  CHECK(upg_rows[0].get("Data_Car.FrontTireWidthMM") > 230.0);
  CHECK(upg_rows[0].get("Data_Car.FrontTireAspect") < 48.0);
  CHECK(std::fabs(upg.sidewall_stretch[0] - stock.sidewall_stretch[0]) < 0.01);
  CHECK(upg.width_scale[0] > stock.width_scale[0]);
  CHECK(std::fabs(upg.redline_rpm - 7300.0) < 1.0);
  CHECK(std::fabs(upg.torque_curve_max_rpm - 8500.0) < 1.0);
  CHECK(!upg.enable_rwd_launch_assist);
}

drive::SurfaceTyre make_guardrail_surface() {
  drive::SurfaceTyre s{};
  s.coll_elasticity = -0.9;
  s.coll_low_speed_friction = 0.1;
  s.coll_friction = 0.5;
  return s;
}

drive::MeshGround make_wall_ground(float z_wall, float height) {
  const float h = 200.0f;
  drive::MeshGround g(
      {
          {-h, 0, -h},
          {h, 0, h},
          {h, 0, -h},
          {-h, 0, -h},
          {-h, 0, h},
          {h, 0, h},
          {-100, 0, z_wall},
          {100, height, z_wall},
          {100, 0, z_wall},
          {-100, 0, z_wall},
          {-100, height, z_wall},
          {100, height, z_wall},
      },
      {}, {0, 0, 1, 1});
  g.set_surface_tyres({drive::SurfaceTyre{}, make_guardrail_surface()});
  return g;
}

double heading_rad(const drive::Vehicle& v) {
  const drive::Vec3 fwd = drive::rotate(v.orientation(), {0, 0, 1});
  return std::atan2(fwd.x, fwd.z);
}

void test_guardrail_high_speed_glance_parity() {
  // Verify Collision\CarWorldTorqueScale is loaded by apply_physics.
  cars::PhysicsSettings ps{};
  std::string err;
  CHECK(cars::parse_physics_settings("Collision\\CarWorldTorqueScale 0.08\n", ps, &err));
  drive::CarParams loaded = make_rwd_roadster();
  drive::apply_physics(cars::CarPhysics{}, ps, loaded);
  CHECK(std::fabs(loaded.body_collision.car_world_torque_scale - 0.08) < 1e-12);

  // High-speed glancing guardrail impact with negative surface elasticity (-0.9)
  // must cancel closing velocity cleanly without spinning out or launching.
  const drive::MeshGround wall = make_wall_ground(25.0f, 2.0f);
  drive::Vehicle v(make_rwd_roadster());
  const double start_heading = 1.30;  // ~15.5 deg glancing angle into z = 25 wall
  v.launch({0, 0, 20.0}, start_heading, 28.5);
  const uint64_t impacts0 = v.last_body_impact().count;
  double max_vy = 0.0, max_z = -1e9, max_yaw_delta_deg = 0.0;
  for (int i = 0; i < 60; ++i) {
    v.step({0, 0.2, 0, false}, wall);
    max_vy = std::max(max_vy, v.velocity().y);
    max_z = std::max(max_z, v.position().z);
    const double dy = std::fabs(heading_rad(v) - start_heading) * 180.0 / 3.14159265358979323846;
    max_yaw_delta_deg = std::max(max_yaw_delta_deg, dy);
  }
  CHECK(v.last_body_impact().count > impacts0);
  CHECK(v.speed() > 18.0);
  CHECK(max_yaw_delta_deg < 15.0);
  CHECK(max_vy < 1.5);
  CHECK(max_z < 25.0);
}

void test_shallow_barrier_and_invalid_contact() {
  class Barrier : public drive::Ground {
   public:
    drive::Vec3 normal{0, 0, -1};
    bool raycast(const drive::Vec3&, const drive::Vec3&, double, drive::Hit&) const override { return false; }
    void sphere_contacts(const drive::Vec3&, const drive::SphereQuery* spheres, int n,
                         drive::SphereHit* hits) const override {
      if (n == 0) return;
      hits[0].depth = spheres[0].radius + spheres[0].centre.z;
      hits[0].normal = normal;
      hits[0].tyre = make_guardrail_surface();
      hits[0].tyre.coll_elasticity = 0.8;
    }
  } barrier;
  drive::CarParams p = make_rwd_roadster();
  p.body_collision.spheres = {{p.centre_of_mass, 0.15, 0}};
  drive::Vehicle v(p);
  v.launch({0, 2, 0.05}, 1.45, 30.0);
  v.step({}, barrier);
  CHECK(v.last_body_impact().count > 0);
  CHECK(v.velocity().x > 29.0 && std::fabs(v.velocity().z) < 0.1);
  CHECK(std::fabs(v.velocity().y) < 0.5 && std::fabs(v.angular_velocity().y) < 0.05);

  barrier.normal.y = std::numeric_limits<double>::quiet_NaN();
  drive::Vehicle invalid(p);
  invalid.launch({0, 2, 0.05}, 1.45, 30.0);
  invalid.step({}, barrier);
  CHECK(invalid.last_body_impact().count == 0);
  CHECK(std::isfinite(invalid.position().y) && invalid.velocity().z > 3.0);
}

void test_surface_lookup_and_control_input_bounds() {
  constexpr auto xml = R"(<Root>
    <SurfaceTypesList><SurfaceType value="Asphalt"/><SurfaceType value="BeachSand"/>
      <SurfaceType value="WetAsphalt"/><SurfaceType value="Undefined"/></SurfaceTypesList>
    <SurfaceTypes><BeachSand grip_mult="0.45" rolling_resistance="0.14"/>
      <WetAsphalt grip_mult="0.8"/><asphalt grip_mult="1.05"/></SurfaceTypes></Root>)";
  drive::SurfacePhysicsTable table;
  CHECK(drive::parse_surface_types_xml(xml, table));
  const auto& sand = table.lookup_by_name(" bEACH sAND ");
  CHECK(sand.id == 1 && sand.grip_mult < table.lookup(0).grip_mult && sand.rolling_resistance > 0.1);
  CHECK(drive::surface_to_vehicle_mods(sand).aero_drag > 1.0);
  CHECK(table.lookup_by_name("wet tarmac").id == 2);
  CHECK(table.classify_from_ground_material(2, true).grip_mult == 0.8);
  CHECK(table.lookup(0).grip_mult == 1.05 && table.lookup(3).grip_mult == 1.05);
  CHECK(drive::parse_surface_types_xml(
      R"(<SurfaceTypes><Dirt id="4294967297" grip_mult="-1" rolling_resistance="nan"
        aero_drag_mult="2junk" rumble_amp="-3"/></SurfaceTypes>)",
      table));
  const auto& dirt = table.lookup_by_name("dirt");
  CHECK(dirt.id == 0 && dirt.grip_mult == 0.15 && dirt.rolling_resistance == 0.015);
  CHECK(dirt.aero_drag_mult == 1.0 && dirt.rumble_amp == 0.0);

  const double nan = std::numeric_limits<double>::quiet_NaN();
  CHECK(drive::apply_deadzone_signed(nan, 0.2, 0.9) == 0.0);
  CHECK(drive::apply_deadzone_unsigned(0.0, -1.0, 1.0) == 0.0);
  CHECK(drive::apply_deadzone_unsigned(2.0, 1.0, 1.0) == 1.0);
  CHECK(drive::apply_deadzone_signed(-2.0, nan, nan) == -1.0);
  CHECK(drive::apply_deadzone_signed(-0.5, nan, nan) == -drive::apply_deadzone_signed(0.5, nan, nan));
}

void test_steep_bank_no_catapult_negative_elasticity() {
  const float h = 200.0f;
  drive::MeshGround bank(
      {
          {-h, 0, -h},
          {h, 0, h},
          {h, 0, -h},
          {-h, 0, -h},
          {-h, 0, h},
          {h, 0, h},
          {-30, 0, 20},
          {30, 3.0f, 21.5f},
          {30, 0, 20},
          {-30, 0, 20},
          {-30, 3.0f, 21.5f},
          {30, 3.0f, 21.5f},
      },
      {}, {0, 0, 0, 0});
  bank.set_surface_tyres({make_guardrail_surface()});
  drive::Vehicle v(make_rwd_roadster());
  v.launch({0, 0, 8.0}, 0.12, 38.0);
  double max_y = 0.0, max_vy = 0.0;
  for (int i = 0; i < 150; ++i) {
    v.step({0, 0.2, 0, false}, bank);
    max_y = std::max(max_y, v.position().y);
    max_vy = std::max(max_vy, v.velocity().y);
  }
  CHECK(max_y < 1.0);
  CHECK(max_vy < 3.2);
}

void test_standing_launch_tcs_no_low_speed_slip_spike() {
  const drive::FlatGround flat;
  auto run_launch = [&](double takeoff_slip, double& max_rear_sr, double& min_rpm_after_peak) {
    drive::CarParams p = make_rwd_roadster();
    p.tcs_slip_takeoff = takeoff_slip;
    p.tcs_slip_moving = 0.5;
    drive::Vehicle v(p);
    drive::VehicleAssists assists{};
    assists.traction_control = true;
    v.set_assists(assists);
    v.reset({0, 0, 0}, 0);
    max_rear_sr = 0.0;
    min_rpm_after_peak = 1e9;
    bool reached_launch_rpm = false;
    int tcs_steps = 0;
    for (int i = 0; i < 180; ++i) {
      v.step({0, 1.0, 0, false}, flat);
      if (v.speed() < 6.0) {
        const double rear_sr = 0.5 * (v.wheels()[2].slip_ratio + v.wheels()[3].slip_ratio);
        max_rear_sr = std::max(max_rear_sr, rear_sr);
        if (v.tcs_active()) ++tcs_steps;
      }
      if (v.rpm() > 4500.0) reached_launch_rpm = true;
      if (reached_launch_rpm && v.gear() == 1 && v.speed() < 6.0) {
        min_rpm_after_peak = std::min(min_rpm_after_peak, v.rpm());
      }
    }
    return tcs_steps;
  };
  double max_sr_high = 0.0, min_rpm_high = 0.0;
  const int tcs_high = run_launch(33.0, max_sr_high, min_rpm_high);
  double max_sr_low = 0.0, min_rpm_low = 0.0;
  const int tcs_low = run_launch(1.0, max_sr_low, min_rpm_low);
  CHECK(max_sr_high < 30.0);
  CHECK(tcs_high == 0);
  CHECK(min_rpm_high > 4200.0);
  CHECK(tcs_low > 0);
}

void test_awd_partial_throttle_standing_launch() {
  auto params = make_rwd_roadster();
  params.layout = drive::CarParams::Layout::kAll;
  params.rear_split = 0.65;
  drive::Vehicle vehicle(params);
  const drive::FlatGround flat;
  vehicle.reset({0, 0, 0}, 0);
  for (int tick = 0; tick < 60; ++tick) vehicle.step({}, flat);
  CHECK(vehicle.rest_hold() && std::fabs(vehicle.speed()) < 0.05);
  bool slipping_launch = false;
  for (int tick = 0; tick < 180; ++tick) {
    vehicle.step({0, 0.55, 0, false}, flat);
    if (vehicle.gear_state() == drive::Vehicle::GearState::kLaunch && vehicle.clutch() > 0.0) {
      slipping_launch = slipping_launch || vehicle.rpm() > vehicle.clutch_output_rpm();
    }
  }
  CHECK(slipping_launch);
  CHECK(vehicle.clutch_locked());
  CHECK(vehicle.speed() > 8.0);
  CHECK(std::fabs(vehicle.position().x) < 0.3);
}

void test_locked_first_gear_full_throttle_force_balance() {
  auto params = make_rwd_roadster();
  params.mass = 1300.0;
  params.layout = drive::CarParams::Layout::kAll;
  params.rear_split = 0.5;
  params.gears = {2.9};
  params.final_drive = 3.3;
  params.torque_curve = {1.0, 1.0, 1.0};
  params.torque_scale = 400.0;
  params.game_torque_scale = 0.876;
  params.drag_constant = params.drag_quadratic = 0.0;
  drive::Vehicle vehicle(params);
  const drive::FlatGround flat;
  vehicle.launch({0, 0, 0}, 0, 12.0);
  for (int tick = 0; tick < 48; ++tick) vehicle.step({0, 1.0, 0, false}, flat);

  const double start_speed = vehicle.velocity().z;
  const double start_rpm = vehicle.rpm();
  bool locked_at_full_throttle = true;
  constexpr int kTicks = 36;
  for (int tick = 0; tick < kTicks; ++tick) {
    vehicle.step({0, 1.0, 0, false}, flat);
    locked_at_full_throttle &= vehicle.gear() == 1 && vehicle.clutch_locked() && vehicle.applied_throttle() == 1.0;
  }
  CHECK(locked_at_full_throttle);

  constexpr double kRpmToRadPerSec = 2.0 * 3.14159265358979323846 / 60.0;
  constexpr double kElapsed = kTicks * drive::Vehicle::kStep;
  const double ratio = params.gears.front() * params.final_drive;
  const double wheel_accel = (vehicle.rpm() - start_rpm) * kRpmToRadPerSec / (ratio * kElapsed);
  const double wheel_side_inertia = 4.0 * params.wheel_inertia +
                                    (params.engine_inertia + params.gearbox_inertia) * ratio * ratio +
                                    params.driveline_inertia * params.final_drive * params.final_drive;
  const double drive_torque = params.torque_scale * params.game_torque_scale * ratio;
  const double expected_force = (drive_torque - wheel_side_inertia * wheel_accel) / params.tyre_radius.front();
  const double net_force = params.mass * (vehicle.velocity().z - start_speed) / kElapsed;
  CHECK(expected_force > 0.0);
  CHECK(std::fabs(net_force - expected_force) < 0.06 * expected_force);
}

void test_r8_first_gear_acceleration_by_throttle() {
  // Audi R8 V10 Plus with the race transmission and the fitted build's mass and peak torque.
  cars::CarPhysics car;
  car.values["Data_CarBody.ModelWheelbase"] = 2.648355;
  car.values["Data_CarBody.ModelFrontTrackOuter"] = 1.864589;
  car.values["Data_CarBody.ModelRearTrackOuter"] = 1.860927;
  car.values["Data_Car.FrontTireWidthMM"] = 235.0;
  car.values["Data_Car.FrontTireAspect"] = 35.0;
  car.values["Data_Car.FrontWheelDiameterIN"] = 19.0;
  car.values["Data_Car.RearTireWidthMM"] = 295.0;
  car.values["Data_Car.RearTireAspect"] = 30.0;
  car.values["Data_Car.RearWheelDiameterIN"] = 19.0;
  drive::CarParams params;
  drive::geometry_from_physics(car, params);
  params.mass = 1306.6;
  params.layout = drive::CarParams::Layout::kAll;
  params.rear_split = 0.7;
  params.gears = {2.89, 1.99, 1.51, 1.2, 1.0, 0.85, 0.526};
  params.final_drive = 3.3;
  params.torque_scale = 661.4;
  params.engine_braking = 350.0;
  params.engine_inertia = 0.3278239325;
  params.gearbox_inertia = 0.0074;
  params.driveline_inertia = 0.0078;
  params.game_torque_scale = 0.876;
  params.redline_rpm = 8600.0;
  params.torque_curve_max_rpm = 10000.0;
  // Approximate the normalized retail curve at 1,000 rpm intervals.
  params.torque_curve = {0.803, 0.814, 0.846, 0.890, 0.936, 0.975, 0.997, 0.986, 0.893, 0.769};
  params.torque_curve_slots = 10.0;

  const drive::FlatGround flat;
  const auto acceleration = [&params, &flat](double throttle) {
    drive::Vehicle vehicle(params);
    vehicle.launch({0, 0, 0}, 0, 12.0);
    const drive::Input input{0, throttle, 0, false};
    for (int tick = 0; tick < 36; ++tick) vehicle.step(input, flat);
    const double start_speed = vehicle.velocity().z;
    constexpr int kTicks = 36;
    for (int tick = 0; tick < kTicks; ++tick) {
      vehicle.step(input, flat);
      CHECK(vehicle.gear() == 1 && vehicle.clutch_locked());
      CHECK(std::fabs(vehicle.applied_throttle() - throttle) < 1e-9);
    }
    return (vehicle.velocity().z - start_speed) / (kTicks * drive::Vehicle::kStep);
  };
  const double lower = acceleration(0.557);
  const double middle = acceleration(0.635);
  const double higher = acceleration(0.820);
  const double full = acceleration(1.0);
  CHECK(lower >= 4.6 && lower <= 5.4 && lower > 0.50 * full);
  CHECK(middle >= 5.4 && middle <= 6.2 && middle > 0.59 * full);
  CHECK(higher >= 7.2 && higher <= 8.1 && higher > 0.78 * full);
  CHECK(lower < middle && middle < higher && higher < full);

  const drive::Vehicle torque_car(params);
  constexpr double kRpm = 4680.0;
  const double closed = -(kRpm - 800.0) / (8000.0 - 800.0) * params.engine_braking;
  const double wot = torque_car.engine_torque(kRpm, 1.0);
  CHECK(torque_car.engine_torque(kRpm, 0.0) == closed);
  CHECK(torque_car.engine_torque(6000.0, 1.0) == params.torque_curve[6] * params.torque_scale);
  CHECK(std::fabs(torque_car.engine_torque(kRpm, 0.2) - (0.2 * wot + 0.512 * closed)) < 1e-9);
  double prev_torque = closed;
  for (double throttle : {0.05, 0.10, 0.15, 0.20, 0.50, 0.80, 1.0}) {
    const double torque = torque_car.engine_torque(kRpm, throttle);
    const double vacuum = 1.0 - throttle;
    CHECK(torque > prev_torque);
    CHECK(std::fabs(torque - (throttle * wot + vacuum * vacuum * vacuum * closed)) < 1e-9);
    prev_torque = torque;
  }
  const double idle_assist = 0.05 * params.engine_braking;
  CHECK(torque_car.engine_torque(400.0, 0.0) == idle_assist);
  CHECK(std::fabs(torque_car.engine_torque(400.0, 0.5) - 0.5 * (torque_car.engine_torque(400.0, 1.0) + idle_assist)) <
        1e-9);

  constexpr double kHoldSpeed = 12.0;
  constexpr double kRpmToRadPerSec = 2.0 * 3.14159265358979323846 / 60.0;
  params.idle_rpm = 700.0;
  params.drag_quadratic = 0.0;
  drive::Vehicle rolling_car(params);
  rolling_car.launch({0, 0, 0}, 0, kHoldSpeed);
  const double hold_rpm = rolling_car.rpm();
  for (double throttle : {0.15, 0.50}) {
    const double power =
        rolling_car.engine_torque(hold_rpm, throttle) * hold_rpm * kRpmToRadPerSec * params.game_torque_scale;
    params.drag_constant = power / kHoldSpeed;
    drive::Vehicle hold_car(params);
    CHECK(hold_car.hold_throttle() == 0.0);
    hold_car.launch({0, 0, 0}, 0, kHoldSpeed);
    CHECK(std::fabs(hold_car.hold_throttle() - throttle) < 2e-5);
  }
  params.drag_constant *= 4.0;
  drive::Vehicle overloaded_car(params);
  overloaded_car.launch({0, 0, 0}, 0, kHoldSpeed);
  CHECK(overloaded_car.hold_throttle() == 1.0);
}

void test_rev_cut_forward_spin_uses_accel_scale() {
  // During a 1st-gear burnout on the rev limiter, fuel cuts drop engine torque
  // negative while rear wheels still spin forward (omega * R > vx). Rear Fx
  // must stay bounded by the accel scale rather than spiking to brake_friction_scale.
  drive::CarParams p = make_rwd_roadster();
  p.brake_friction_scale = 2.0;
  p.accel_scale0 = 1.2;
  p.accel_scale1 = 1.2;
  p.redline_rpm = 6500.0;
  p.torque_curve_max_rpm = 7000.0;
  drive::Vehicle v(p);
  const drive::FlatGround flat;
  v.reset({0, 0, 0}, 0);
  double peak_ratio = 0.0;
  for (int i = 0; i < 150; ++i) {
    v.step({0, 1.0, 0, false}, flat);
    const auto& rl = v.wheels()[2];
    if (rl.load > 1000.0 && rl.slip_ratio > 2.0) {
      peak_ratio = std::max(peak_ratio, rl.fx / rl.load);
    }
  }
  // With accel_scale = 1.2 (mu_tail ~ 0.95), Fx/N stays ~1.15; a braking-scale
  // spike (brake_friction_scale = 2.0) would exceed 1.75.
  CHECK(peak_ratio > 0.5 && peak_ratio < 1.55);
}

void test_surface_baseline_drag_subtracted() {
  // Retail surfaceTypes.xml sets rigid-body air damping (0.03 / 0.10) on every
  // drivable surface including Asphalt; those baseline values must not add extra
  // surface drag to a rolling car, while deep mud (2.0 / 3.0) still slows it.
  class DragGround : public drive::Ground {
   public:
    DragGround(double lin, double ang) : lin_(lin), ang_(ang) {}
    bool raycast(const drive::Vec3& o, const drive::Vec3& d, double max_d, drive::Hit& hit) const override {
      if (d.y >= -1e-9) return false;
      const double t = -o.y / d.y;
      if (t < 0 || t > max_d) return false;
      hit.distance = t;
      hit.normal = {0, 1, 0};
      hit.grip = 1.0;
      hit.tyre.linear_drag = lin_;
      hit.tyre.angular_drag = ang_;
      return true;
    }

   private:
    double lin_, ang_;
  };
  auto coast_speed = [](double lin, double ang) {
    drive::Vehicle v(make_rwd_roadster());
    const DragGround g(lin, ang);
    v.launch({0, 0, 0}, 0, 25.0);
    for (int i = 0; i < 120; ++i) v.step({0, 0, 0, false}, g);
    return v.speed();
  };
  const double v_zero = coast_speed(0.0, 0.0);
  const double v_asphalt = coast_speed(0.03, 0.10);
  const double v_mud = coast_speed(2.0, 3.0);
  CHECK(std::fabs(v_asphalt - v_zero) < 1e-6);
  CHECK(v_mud < v_zero * 0.5);
}

void test_mesh_ground_smooth_road_normals() {
  // Two gently banked road triangles sharing a seam (x = 0) smooth their shared
  // vertex normal continuously, while an adjoining vertical wall keeps a sharp crease.
  drive::MeshGround g(
      {
          // Left road quad (flat, y = 0)
          {-10.0f, 0.0f, -10.0f},
          {0.0f, 0.0f, 10.0f},
          {0.0f, 0.0f, -10.0f},
          {-10.0f, 0.0f, -10.0f},
          {-10.0f, 0.0f, 10.0f},
          {0.0f, 0.0f, 10.0f},
          // Right road quad (6% bank down in +x: y = -0.06 * x)
          {0.0f, 0.0f, -10.0f},
          {10.0f, -0.6f, 10.0f},
          {10.0f, -0.6f, -10.0f},
          {0.0f, 0.0f, -10.0f},
          {0.0f, 0.0f, 10.0f},
          {10.0f, -0.6f, 10.0f},
          // Vertical wall along x = -10 (must not pollute flat road normals)
          {-10.0f, 0.0f, -10.0f},
          {-10.0f, 5.0f, 10.0f},
          {-10.0f, 5.0f, -10.0f},
      },
      {}, {0, 0, 0, 0, 1});
  drive::Hit h_left{}, h_right{}, h_wall_edge{};
  CHECK(g.raycast({-0.05, 2.0, 0.0}, {0, -1, 0}, 5.0, h_left));
  CHECK(g.raycast({+0.05, 2.0, 0.0}, {0, -1, 0}, 5.0, h_right));
  CHECK(g.raycast({-9.95, 2.0, 0.0}, {0, -1, 0}, 5.0, h_wall_edge));
  // Seam is smoothly averaged (~3% slope instead of jumping 0% -> 6%).
  CHECK(h_left.normal.x > 0.015 && h_left.normal.x < 0.045);
  CHECK(std::fabs(h_left.normal.x - h_right.normal.x) < 0.005);
  // Road next to vertical wall keeps its flat normal (crease preserved; wall pollution would give |x| > 0.2).
  CHECK(std::fabs(h_wall_edge.normal.x) < 5e-4 && h_wall_edge.normal.y > 0.9999);
}

void test_torque_free_planar_yaw_scaling() {
  // On a real-physics car (aero_drag_long > 0), TorqueFreeLatFrictionScale scales
  // linear cornering force without scaling the planar (yaw) torque lever.
  auto turn_yaw_rate = [](double lat_compound_scale, double lat_scale_comp) {
    drive::CarParams p = make_rwd_roadster();
    p.aero_drag_long = 0.35;
    p.lat_compound_scale = lat_compound_scale;
    p.lat_scale = {lat_scale_comp, lat_scale_comp};
    drive::Vehicle v(p);
    const drive::FlatGround flat;
    v.launch({0, 0, 0}, 0, 12.0);
    for (int i = 0; i < 15; ++i) v.step({-1.0, 0, 0, false}, flat);
    return std::fabs(v.angular_velocity().y);
  };
  // Same total lateral grip (1.73 * 1.0 == 1.0 * 1.73), but TorqueFreeLat = 1.73
  // produces ~1/1.73 of the planar yaw acceleration.
  const double wy_tf = turn_yaw_rate(1.73, 1.0);
  const double wy_raw = turn_yaw_rate(1.0, 1.73);
  CHECK(wy_tf > 0.05 && wy_raw > 0.05);
  CHECK(wy_tf < wy_raw * 0.72);
}

void test_braking_downshift_rev_match_uses_ref_speed() {
  // Under heavy ABS-off braking where driven rear wheels lock/slip heavily below
  // vehicle speed, kRevMatch must blip toward the body-speed-referenced lower gear
  // RPM rather than collapsing toward the braked driven wheel speed.
  drive::CarParams p = make_rwd_roadster();
  p.use_per_car_brakes = false;
  p.front_brake_torque = 2200.0;
  p.rear_brake_torque = 3200.0;  // heavy rear lockup under ABS-off braking
  drive::Vehicle v(p);
  drive::VehicleAssists va{};
  va.braking = 2;  // ABS off
  v.set_assists(va);
  const drive::FlatGround flat;
  v.launch({0, 0, 0}, 0, 32.0);
  for (int i = 0; i < 12; ++i) v.step({0, 0.5, 0, false}, flat);
  const int start_gear = v.gear();
  CHECK(start_gear >= 3);

  double peak_rev_match_rpm = 0.0;
  bool saw_rev_match = false;
  for (int i = 0; i < 360; ++i) {
    v.step({0, 0.0, 1.0, false}, flat);
    if (v.gear() == start_gear - 1 && (v.gear_state() == drive::Vehicle::GearState::kRevMatch ||
                                       v.gear_state() == drive::Vehicle::GearState::kClutchOut)) {
      saw_rev_match = true;
      peak_rev_match_rpm = std::max(peak_rev_match_rpm, v.rpm());
    }
    if (v.speed() < 5.0) break;
  }
  CHECK(saw_rev_match);
  CHECK(peak_rev_match_rpm > 3000.0);
}

void test_sustained_burnout_sliding_fade() {
  // Sustained forward wheelspin (sr > 4.0) builds sliding_state_ and trims forward
  // longitudinal drive slightly (~3-5%) compared to low-slip drive (sr <= 1.8),
  // while leaving normal non-burnout traction completely unaffected.
  drive::CarParams p = make_rwd_roadster();
  p.torque_scale = 520.0;
  p.accel_scale0 = 1.225;
  p.accel_scale1 = 1.225;
  const drive::FlatGround flat;
  drive::Vehicle v(p);
  v.reset({0, 0, 0}, 0);
  double early_ratio = 0.0, late_ratio = 0.0;
  for (int i = 0; i < 120; ++i) {
    v.step({0, 1.0, 0, false}, flat);
    const auto& rl = v.wheels()[2];
    if (rl.load > 1000.0 && rl.slip_ratio > 4.0) {
      if (i >= 25 && i <= 45 && early_ratio == 0.0) early_ratio = rl.fx / rl.load;
      if (i >= 85 && i <= 115 && late_ratio == 0.0) late_ratio = rl.fx / rl.load;
    }
  }
  CHECK(early_ratio > 0.8 && late_ratio > 0.8);
  CHECK(late_ratio < early_ratio * 0.985);
  CHECK(late_ratio > early_ratio * 0.90);
}

}  // namespace

int main() {
  test_rwd_launch_assist_default_and_ramp();
  test_pad_turn_in_keeps_narrow_lock_armed();
  test_braking_downshifts_complete_sequentially();
  test_wheelspin_upshift_guard_and_abs_decel();
  test_miata_upgrade_tire_radius_and_aspect();
  test_guardrail_high_speed_glance_parity();
  test_shallow_barrier_and_invalid_contact();
  test_surface_lookup_and_control_input_bounds();
  test_steep_bank_no_catapult_negative_elasticity();
  test_standing_launch_tcs_no_low_speed_slip_spike();
  test_awd_partial_throttle_standing_launch();
  test_locked_first_gear_full_throttle_force_balance();
  test_r8_first_gear_acceleration_by_throttle();
  test_rev_cut_forward_spin_uses_accel_scale();
  test_surface_baseline_drag_subtracted();
  test_mesh_ground_smooth_road_normals();
  test_torque_free_planar_yaw_scaling();
  test_braking_downshift_rev_match_uses_ref_speed();
  test_sustained_burnout_sliding_fade();
  if (g_failures > 0) {
    std::fprintf(stderr, "vehicle_parity_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("vehicle_parity_tests: all checks passed\n");
  return 0;
}
