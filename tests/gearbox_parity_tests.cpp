// Standalone gearbox regressions; link against shift_drive and its dependencies.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "cars/physics.h"
#include "drive/from_physics.h"
#include "drive/vehicle.h"

namespace {
int failures = 0;
void check(bool ok, const char* expr, int line) {
  if (!ok) {
    std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
    ++failures;
  }
}
#define CHECK(expr) check((expr), #expr, __LINE__)

drive::CarParams huracan() {
  drive::PhysicsRowInput rows;
  rows.num_gears = 7;
  rows.gear_ratios = {3.91, 2.44, 1.81, 1.46, 1.18, 0.96, 0.82, 0};
  rows.final_drive = 3.45;
  rows.mass_kg = 1422;
  rows.peak_torque_nm = 610;
  rows.peak_power_kw = 449;
  rows.redline_rpm = 8500;
  rows.cylinders = 10;
  rows.gear_shift_time = 0.18;  // DCT profile must cap a slower database hint.
  return drive::build_car_params_from_rows(rows);
}

void test_defaults_and_overrides() {
  drive::CarParams p;
  CHECK(p.reverse_auto_enter_speed == 1.5);
  CHECK(p.shift_reverse_pause == 0.25);
  drive::apply_physics(cars::CarPhysics{}, cars::PhysicsSettings{}, p);
  CHECK(std::fabs(p.reverse_auto_enter_speed - 1.5) < 1e-9);
  CHECK(p.shift_reverse_pause == 0.25);
  cars::PhysicsSettings settings;
  CHECK(cars::parse_physics_settings("MaxForwardSpeedMphToAutoEnterReverse 2\nShiftReversePause 0.4\n", settings,
                                     nullptr));
  drive::apply_physics(cars::CarPhysics{}, settings, p);
  CHECK(std::fabs(p.reverse_auto_enter_speed - 0.89408) < 1e-9);
  CHECK(p.shift_reverse_pause == 0.4);
  cars::CarPhysics seven;
  seven.values["List_UpgradeDrivetrainTransmission.NumGears"] = 7;
  seven.values["List_UpgradeDrivetrainTransmission.GearRatio0"] = -3.1;
  for (int g = 1; g <= 7; ++g)
    seven.values["List_UpgradeDrivetrainTransmission.GearRatio" + std::to_string(g)] = 4.0 / g;
  drive::apply_physics(seven, cars::PhysicsSettings{}, p);
  CHECK(p.gears.size() == 7);
  seven.values["List_UpgradeDrivetrainTransmission.NumGears"] = 8;
  drive::apply_physics(seven, cars::PhysicsSettings{}, p);
  CHECK(p.gears.size() == 7);
  const auto modern = huracan();
  CHECK(modern.gears.size() == 7);
  CHECK(modern.gear_shift_time <= 0.06);
  CHECK(modern.clutch_in_time <= 0.04);
  CHECK(modern.clutch_out_time <= 0.08);
}

void test_braking_reverse_entry() {
  const drive::FlatGround flat;
  drive::Vehicle v(huracan());
  v.launch({0, 0, 0}, 0, 12);
  int steps = 0;
  while (v.speed() > 2 && steps++ < 1200) {
    v.step({0, 0, 1, false}, flat);
    CHECK(v.gear() > 0);
  }
  CHECK(v.speed() <= 2);
  drive::Vehicle stopped(huracan());
  for (int i = 0; i < 24; ++i) stopped.step({0, 0, 1, false}, flat);
  CHECK(stopped.gear() == 1);  // 0.2 s is shorter than the reverse pause.
  for (int i = 0; i < 24; ++i) stopped.step({0, 0, 1, false}, flat);
  CHECK(stopped.gear() == -1);
}

void test_fast_reverse_exit(double brake_noise) {
  const drive::FlatGround flat;
  drive::Vehicle v(huracan());
  for (int i = 0; i < 2400 && v.speed() > -12; ++i) v.step({0, 0, 1, false}, flat);
  CHECK(v.gear() == -1);
  CHECK(v.speed() <= -12);
  int exit_steps = 0;
  while (v.gear() == -1 && exit_steps++ < 120) v.step({0, 1, brake_noise, false}, flat);
  CHECK(v.gear() == 1);
  for (int i = 0; i < 960; ++i) v.step({0, 1, brake_noise, false}, flat);
  CHECK(v.speed() > 3);
  CHECK(v.rpm() > v.params().idle_rpm + 100);
  CHECK(v.gear() > 0);
}

void test_paddle_reverse_and_stale_downshift() {
  const drive::FlatGround flat;
  drive::Vehicle v(huracan());
  drive::Input down{};
  down.shift = -1;
  v.step(down, flat);
  CHECK(v.gear() == -1);
  for (int i = 0; i < 120; ++i) v.step({0, 0, 1, false}, flat);
  CHECK(v.speed() < -0.5);
  for (int i = 0; i < 180 && v.gear() == -1; ++i) v.step({0, 1, 0, false}, flat);
  CHECK(v.gear() == 1);
  down.throttle = 1;
  for (int i = 0; i < 24; ++i) {
    v.step(down, flat);
    CHECK(v.gear() > 0);
  }
  drive::Vehicle rolling(huracan());
  rolling.launch({0, 0, 0}, 0, 5);
  rolling.step(down, flat);
  CHECK(rolling.gear() > 0);
}

void test_upshift_throttle_recovery() {
  const auto p = huracan();
  const drive::FlatGround flat;
  drive::Vehicle v(p);
  v.launch({0, 0, 0}, 0, 36);
  CHECK(v.gear() >= 3);
  CHECK(v.rpm() > 4000);
  for (int i = 0; i < 60; ++i) v.step({0, 1, 0, false}, flat);
  const int before = v.gear();
  drive::Input up{0, 1, 0, false};
  up.shift = 1;
  v.step(up, flat);
  int recovering = 0;
  for (int i = 0; i < 120; ++i) {
    v.step({0, 1, 0, false}, flat);
    if (v.gear() == before + 1 && v.gear_state() == drive::Vehicle::GearState::kClutchOut && v.clutch() > 0) {
      CHECK(v.engine_throttle() > 0.9);
      ++recovering;
    }
  }
  CHECK(recovering > 0);
}

void test_second_gear_limiter_escape() {
  auto p = huracan();
  p.torque_scale = 2000;
  p.long_scale[1] *= 0.45;
  const drive::FlatGround flat;
  drive::Vehicle v(p);
  v.launch({0, 0, 0}, 0, 15);
  double pinned = 0, max_pin = 0, second_limiter_start = -1, second_limiter_exit = -1;
  bool spun_in_second = false, shifted = false;
  for (int i = 0; i < 1200; ++i) {
    v.step({0, 1, 0, false}, flat);
    if (v.gear() == 2) {
      if (v.rpm() >= 0.98 * p.redline_rpm && second_limiter_start < 0) second_limiter_start = v.time();
      spun_in_second |= std::fabs(v.wheels()[2].slip_ratio) > 1;
      pinned = v.rpm() >= 0.98 * p.redline_rpm ? pinned + drive::Vehicle::kStep : 0;
      max_pin = std::max(max_pin, pinned);
    } else {
      pinned = 0;
    }
    if (v.gear() >= 3 && second_limiter_start >= 0 && second_limiter_exit < 0) second_limiter_exit = v.time();
    shifted |= v.gear() >= 3;
  }
  CHECK(spun_in_second);
  CHECK(shifted);
  CHECK(max_pin < 1.5);
  CHECK(second_limiter_start >= 0);
  CHECK(second_limiter_exit > second_limiter_start);
  CHECK(second_limiter_exit - second_limiter_start < 1.5);
}

void test_kickdown_part_throttle_no_hunt() {
  const auto p = huracan();
  const drive::FlatGround flat;
  drive::Vehicle v(p);
  v.launch({0, 0, 0}, 0, 25);
  drive::Input up{0, 0.3, 0, false};
  up.shift = 1;
  v.step(up, flat);
  for (int i = 0; i < 120; ++i) v.step({0, 0.3, 0, false}, flat);
  const int high = v.gear();
  int steps = 0;
  while (v.gear() >= high && steps++ < 240) v.step({0, 1, 0, false}, flat);
  CHECK(v.gear() < high);
  const int low = v.gear();
  for (int i = 0; i < 48; ++i) {
    v.step({0, 0.1, 0, false}, flat);
    CHECK(v.gear() <= low || v.rpm() >= p.upshift_fraction * p.redline_rpm);
  }
}

void test_settle_on_ground_zero_reverse_pause_braking() {
  const drive::FlatGround flat;
  drive::PhysicsRowInput rows{};
  rows.num_gears = 7;
  rows.gear_ratios = {3.91, 2.44, 1.81, 1.46, 1.18, 0.96, 0.82, 0};
  rows.final_drive = 3.45;
  rows.mass_kg = 1670;
  rows.peak_torque_nm = 540;
  rows.peak_power_kw = 404;
  rows.redline_rpm = 8500;
  rows.cylinders = 10;
  cars::PhysicsSettings fh2_ini;
  CHECK(cars::parse_physics_settings("ShiftReversePause 0.0\nMaxForwardVelShiftReverseMPH 15.0\n", fh2_ini, nullptr));
  const auto bridged = drive::build_car_params_from_catalog_tables(rows, {}, {}, &fh2_ini, nullptr);
  CHECK(std::fabs(bridged.shift_reverse_pause) < 1e-9);
  CHECK(std::fabs(bridged.reverse_auto_enter_speed - 1.5) < 1e-9);

  // Even if shift_reverse_pause is explicitly 0.0, settle_on_ground must never leave pedal_swap_ armed
  // or allow auto-reverse while braking forward above reverse_auto_enter_speed (1.5 m/s).
  auto zero_pause = bridged;
  zero_pause.shift_reverse_pause = 0.0;
  drive::Vehicle v(zero_pause);
  v.settle_on_ground(flat);
  CHECK(v.gear() == 1);
  CHECK(!v.pedal_swap_active());

  for (int i = 0; i < 480 && v.speed() < 15.0; ++i) v.step({0, 0.85, 0, false}, flat);
  CHECK(v.speed() > 10.0);
  int steps = 0;
  while (v.speed() > 1.8 && steps++ < 600) {
    v.step({0, 0, 0.86, false}, flat);
    CHECK(v.gear() >= 1);
    CHECK(!v.pedal_swap_active());
  }
  CHECK(v.speed() <= 1.8);
}
}  // namespace

int main() {
  test_defaults_and_overrides();
  test_braking_reverse_entry();
  test_fast_reverse_exit(0);
  test_fast_reverse_exit(0.08);
  test_paddle_reverse_and_stale_downshift();
  test_upshift_throttle_recovery();
  test_second_gear_limiter_escape();
  test_kickdown_part_throttle_no_hunt();
  test_settle_on_ground_zero_reverse_pause_braking();
  std::printf("gearbox_parity_tests: %d failure(s)\n", failures);
  return failures ? 1 : 0;
}
