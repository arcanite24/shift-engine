// Unit tests for Wave D RaceDirector & UnifiedSplineAiBrain upgrades:
// 1. Uncapped hypercar speed & CarParams vehicle configuration (top speed, cornering, braking)
// 2. Retail Forza AI difficulty tiers (New Racer -> Unbeatable) & bounded [0.88, 1.12] rubberbanding
// 3. Ordered CheckpointGate anti-cut validation, missed-checkpoint detection & reset pose
// 4. Full RaceDirectorSnapshot & AiBrainSnapshot bit-for-bit capture/restore for Rewind
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "drive/vehicle.h"
#include "race/race_director.h"
#include "race/racing_line_provider.h"

namespace {

int g_failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                               \
    }                                                             \
  } while (0)

bool bit_equal(double a, double b) {
  return std::memcmp(&a, &b, sizeof(a)) == 0;
}

drive::CarParams make_hypercar_params() {
  drive::CarParams p{};
  const double r = 0.35;
  p.wheel_centres = {drive::Vec3{-0.86, r, 1.38}, drive::Vec3{0.86, r, 1.38}, drive::Vec3{-0.88, r, -1.34},
                     drive::Vec3{0.88, r, -1.34}};
  p.tyre_radius = {r, r, r, r};
  p.mass = 1280.0;
  p.centre_of_mass = {0.0, 0.40, -0.05};
  p.layout = drive::CarParams::Layout::kAll;
  p.rear_split = 0.65;
  p.torque_scale = 1150.0;
  p.redline_rpm = 9000.0;
  p.idle_rpm = 1000.0;
  p.gears = {3.10, 2.24, 1.68, 1.28, 1.00, 0.78, 0.62};
  p.final_drive = 3.10;
  p.drag_quadratic = 0.23;
  p.drag_constant = 160.0;
  p.aero_df_front = 0.35;
  p.aero_df_rear = 0.55;
  p.lat_scale = {1.35, 1.35};
  p.long_scale = {1.30, 1.30};
  p.front_brake_torque = 5500.0;
  p.rear_brake_torque = 4800.0;
  return p;
}

drive::CarParams make_economy_car_params() {
  drive::CarParams p{};
  const double r = 0.30;
  p.wheel_centres = {drive::Vec3{-0.72, r, 1.25}, drive::Vec3{0.72, r, 1.25}, drive::Vec3{-0.72, r, -1.20},
                     drive::Vec3{0.72, r, -1.20}};
  p.tyre_radius = {r, r, r, r};
  p.mass = 1350.0;
  p.centre_of_mass = {0.0, 0.55, 0.15};
  p.layout = drive::CarParams::Layout::kFront;
  p.torque_scale = 165.0;
  p.redline_rpm = 6200.0;
  p.idle_rpm = 800.0;
  p.gears = {3.50, 2.15, 1.48, 1.12, 0.88};
  p.final_drive = 4.05;
  p.drag_quadratic = 0.38;
  p.drag_constant = 260.0;
  p.lat_scale = {0.88, 0.88};
  p.long_scale = {0.88, 0.88};
  p.front_brake_torque = 1400.0;
  p.rear_brake_torque = 1100.0;
  return p;
}

race::OwtRacingLineProvider make_straight_line(size_t count, double spacing_m) {
  race::AiLineFile line{};
  line.version = 1;
  line.closed = false;
  line.points.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    line.points.push_back({0, 0, float(double(i) * spacing_m), 8, 0, 0, 0});
  }
  return race::OwtRacingLineProvider(std::move(line));
}

race::OwtRacingLineProvider make_oval_line(double radius_x, double radius_z, size_t count) {
  race::AiLineFile line{};
  line.version = 1;
  line.closed = true;
  line.points.reserve(count);
  constexpr double kTwoPi = 2.0 * 3.14159265358979323846;
  for (size_t i = 0; i < count; ++i) {
    const double a = (double(i) / double(count)) * kTwoPi;
    const double x = std::cos(a) * radius_x, z = std::sin(a) * radius_z;
    const double tx = -std::sin(a) * radius_x, tz = std::cos(a) * radius_z;
    const double tlen = std::max(1e-6, std::hypot(tx, tz));
    // Left vector in XZ relative to forward tangent.
    const double lx = -tz / tlen, lz = tx / tlen;
    line.points.push_back({float(x), 0, float(z), float(lx * 9.0), 0, float(lz * 9.0), 0.25f});
  }
  return race::OwtRacingLineProvider(std::move(line));
}

void test_grid_lane_cornering() {
  race::AiDriverProfile profile{};
  profile.hold_grid_lane = true;
  profile.skill = 0.85;
  // Check steering under varying sample spacing and speed-dependent lock.
  constexpr double radius = 35.0;
  drive::Vehicle car(make_economy_car_params());
  const std::array<const drive::Vehicle*, 1> field{&car};
  for (const size_t count : {110u, 220u}) {
    const auto circle = make_oval_line(radius, radius, count);
    race::UnifiedSplineAiBrain brain(circle, profile);
    for (const double speed : {6.0, 17.0}) {
      car.launch({radius, 0.0, 0.0}, 0.0, speed);
      const auto input = brain.compute_input(0, car, field, nullptr, nullptr, drive::Vehicle::kStep);
      CHECK(input.steer < 0.0 && input.steer >= -1.0);
      CHECK(-input.steer * car.steer_lock() >= std::min(car.steer_lock(), std::atan(2.45 / radius)) - 1e-5);
    }
  }
  const auto tight = make_oval_line(12.0, 12.0, 38);
  race::UnifiedSplineAiBrain brain(tight, profile);
  const double expected = std::sqrt(12.0 * brain.configured_lat_accel_mps2()) * profile.skill;
  CHECK(std::fabs(brain.target_speed_at(5) - expected) < 0.01);
}

void test_uncapped_hypercar_and_vehicle_config() {
  const auto straight = make_straight_line(1200, 5.0);  // 6 km straight
  const drive::CarParams hyper = make_hypercar_params();
  const drive::CarParams econ = make_economy_car_params();

  race::UnifiedSplineAiBrain hyper_brain(straight);
  hyper_brain.configure_for_vehicle(hyper);
  hyper_brain.set_ai_difficulty(race::AiDifficultyTier::kPro);

  race::UnifiedSplineAiBrain econ_brain(straight);
  econ_brain.configure_for_vehicle(econ);
  econ_brain.set_ai_difficulty(race::AiDifficultyTier::kPro);

  // Vehicle config must scale top speed, cornering lateral-G, and braking from CarParams.
  CHECK(hyper_brain.configured_top_speed_mps() > 100.0);
  CHECK(hyper_brain.configured_top_speed_mps() <= 125.0 + 1e-6);
  CHECK(econ_brain.configured_top_speed_mps() < 75.0);
  CHECK(hyper_brain.configured_top_speed_mps() > econ_brain.configured_top_speed_mps() + 30.0);
  CHECK(hyper_brain.configured_lat_accel_mps2() > econ_brain.configured_lat_accel_mps2());
  CHECK(hyper_brain.configured_brake_decel_mps2() > econ_brain.configured_brake_decel_mps2());
  CHECK(hyper_brain.target_speed_at(100) > 95.0);

  // Simulate hypercar accelerating along the straight driven strictly by UnifiedSplineAiBrain.
  drive::Vehicle car(hyper);
  car.set_ai_controls(true);
  drive::FlatGround ground(0.0);
  car.reset({0.0, 0.2, 10.0}, 0.0);
  car.settle_on_ground(ground);

  std::array<const drive::Vehicle*, 1> field{&car};
  double peak_speed = 0.0;
  for (int step = 0; step < 120 * 24; ++step) {  // 24 seconds at 120 Hz
    const drive::Input in = hyper_brain.compute_input(0, car, field, nullptr, nullptr, drive::Vehicle::kStep);
    CHECK(std::isfinite(in.steer) && std::isfinite(in.throttle) && std::isfinite(in.brake));
    car.step(in, ground);
    peak_speed = std::max(peak_speed, car.speed());
  }

  // Must decisively exceed the old 68 m/s (245 km/h) cap and hit > 90 m/s (324+ km/h).
  CHECK(peak_speed > 90.0);
  CHECK(std::fabs(car.position().x) < 5.0);
}

void test_difficulty_tiers_and_rubberbanding() {
  const auto oval = make_oval_line(180.0, 90.0, 120);
  const drive::CarParams hyper = make_hypercar_params();

  const std::array<race::AiDifficultyTier, 8> all_tiers{
      race::AiDifficultyTier::kNewRacer,     race::AiDifficultyTier::kInexperienced, race::AiDifficultyTier::kAverage,
      race::AiDifficultyTier::kAboveAverage, race::AiDifficultyTier::kHighlySkilled, race::AiDifficultyTier::kExpert,
      race::AiDifficultyTier::kPro,          race::AiDifficultyTier::kUnbeatable,
  };

  double prev_pace = 0.0;
  double prev_brake = 0.0;
  double prev_throttle = 0.0;
  double prev_line = 0.0;
  double prev_corner_v = 0.0;

  for (race::AiDifficultyTier tier : all_tiers) {
    const race::AiDifficultyTuning t = race::ai_difficulty_tuning(tier);
    CHECK(t.pace_multiplier > prev_pace);
    CHECK(t.braking_conservatism > prev_brake);
    CHECK(t.throttle_smoothness > prev_throttle);
    CHECK(t.line_accuracy >= prev_line);

    race::UnifiedSplineAiBrain brain(oval);
    brain.configure_for_vehicle(hyper);
    brain.set_ai_difficulty(tier);
    CHECK(brain.ai_difficulty() == tier);

    const double v_corner = brain.target_speed_at(30);
    CHECK(v_corner > prev_corner_v);

    prev_pace = t.pace_multiplier;
    prev_brake = t.braking_conservatism;
    prev_throttle = t.throttle_smoothness;
    prev_line = t.line_accuracy;
    prev_corner_v = v_corner;
  }

  // Explicitly verify prompt tier ordering: kNewRacer < kAverage < kHighlySkilled < kUnbeatable.
  auto target_for = [&](race::AiDifficultyTier tier) {
    race::UnifiedSplineAiBrain b(oval);
    b.configure_for_vehicle(hyper);
    b.set_ai_difficulty(tier);
    return b.target_speed_at(0);
  };
  const double v_new = target_for(race::AiDifficultyTier::kNewRacer);
  const double v_avg = target_for(race::AiDifficultyTier::kAverage);
  const double v_high = target_for(race::AiDifficultyTier::kHighlySkilled);
  const double v_unbeat = target_for(race::AiDifficultyTier::kUnbeatable);
  CHECK(v_new < v_avg && v_avg < v_high && v_high < v_unbeat);

  // Bounded rubberbanding must stay strictly within [0.88, 1.12] across all extreme gaps.
  const std::array<double, 11> gaps{-1e6, -5000.0, -300.0, -120.0, -25.0, 0.0, 25.0, 120.0, 300.0, 5000.0, 1e6};
  double prev_rb = 2.0;
  for (double g : gaps) {
    const double rb_on = race::UnifiedSplineAiBrain::compute_rubberband_multiplier(g, true);
    const double rb_off = race::UnifiedSplineAiBrain::compute_rubberband_multiplier(g, false);
    CHECK(rb_on >= 0.88 - 1e-12 && rb_on <= 1.12 + 1e-12);
    CHECK(rb_on <= prev_rb + 1e-12);  // monotonically non-increasing as AI pulls ahead
    CHECK(std::fabs(rb_off - 1.0) < 1e-12);
    prev_rb = rb_on;
  }

  CHECK(race::UnifiedSplineAiBrain::compute_rubberband_multiplier(0.0, true) == 1.0);
  CHECK(race::UnifiedSplineAiBrain::compute_rubberband_multiplier(-1000.0, true) > 1.11);
  CHECK(race::UnifiedSplineAiBrain::compute_rubberband_multiplier(1000.0, true) < 0.89);

  // Verify setter/getter integration on UnifiedSplineAiBrain and RaceDirector.
  race::UnifiedSplineAiBrain brain(oval);
  CHECK(brain.rubberbanding());
  brain.set_distance_gap_to_player(-500.0);
  CHECK(brain.current_rubberband_multiplier() > 1.08 && brain.current_rubberband_multiplier() <= 1.12);
  brain.set_distance_gap_to_player(500.0);
  CHECK(brain.current_rubberband_multiplier() < 0.92 && brain.current_rubberband_multiplier() >= 0.88);
  brain.set_rubberbanding(false);
  CHECK(!brain.rubberbanding());
  CHECK(brain.current_rubberband_multiplier() == 1.0);

  race::RaceDirector dir;
  race::RaceRulesConfig rcfg{};
  dir.configure(oval, rcfg, 2);
  dir.set_ai_difficulty(race::AiDifficultyTier::kExpert);
  CHECK(dir.ai_difficulty() == race::AiDifficultyTier::kExpert);
  dir.set_rubberbanding(true);
  CHECK(dir.rubberbanding());
  dir.sync_ai_brain(1, brain);
  CHECK(brain.ai_difficulty() == race::AiDifficultyTier::kExpert);
  CHECK(brain.rubberbanding());
  CHECK(brain.current_rubberband_multiplier() >= 0.88 && brain.current_rubberband_multiplier() <= 1.12);
}

void test_checkpoint_gate_anti_cut_and_missed_detection() {
  // 1. Test build_checkpoint_gates_from_spline(std::vector<SplinePoint>, spacing, half_width).
  std::vector<race::SplinePoint> route_spline;
  for (int i = 0; i <= 20; ++i) {
    route_spline.push_back({0.0, 0.0, double(i) * 20.0});  // 0..400 m along +Z
  }
  for (int i = 1; i <= 20; ++i) {
    route_spline.push_back({double(i) * 20.0, 0.0, 400.0});  // 400..800 m along +X (90-deg right turn)
  }

  const auto auto_gates = race::RaceDirector::build_checkpoint_gates_from_spline(route_spline, 200.0, 14.0);
  CHECK(auto_gates.size() >= 3);
  CHECK(auto_gates.back().is_finish);
  for (size_t i = 0; i < auto_gates.size(); ++i) {
    CHECK(auto_gates[i].index == uint32_t(i));
    const double tlen = std::hypot(auto_gates[i].dir_x, auto_gates[i].dir_z);
    CHECK(std::fabs(tlen - 1.0) < 1e-6);
    CHECK(std::fabs(auto_gates[i].half_width_m - 14.0) < 1e-6);
    if (i + 1 < auto_gates.size()) CHECK(!auto_gates[i].is_finish);
  }

  // Build matching OwtRacingLineProvider for the L-shaped 90-degree corner route.
  race::AiLineFile l_line{};
  l_line.version = 1;
  l_line.closed = false;
  for (const auto& sp : route_spline) {
    race::AiLinePoint pt{};
    pt.x = float(sp.x);
    pt.y = float(sp.y);
    pt.z = float(sp.z);
    pt.lx = 10.0f;
    pt.ly = 0.0f;
    pt.lz = 0.0f;
    l_line.points.push_back(pt);
  }
  const race::OwtRacingLineProvider l_provider(l_line);

  // Explicit 4-gate course around the 90-degree corner:
  // Gate 0: (0, 150) facing +Z
  // Gate 1: (0, 350) facing +Z (corner entry — the gate the cheater will cut!)
  // Gate 2: (200, 400) facing +X
  // Gate 3: (380, 400) facing +X (finish)
  const std::vector<race::CheckpointGate> gates{
      {0, 0.0, 0.0, 150.0, 0.0, 1.0, 14.0, false},
      {1, 0.0, 0.0, 350.0, 0.0, 1.0, 14.0, false},
      {2, 200.0, 0.0, 400.0, 1.0, 0.0, 14.0, false},
      {3, 380.0, 0.0, 400.0, 1.0, 0.0, 14.0, true},
  };

  const drive::CarParams cp = make_hypercar_params();

  // 2a. Corner-cutting test: skip Gate 1, cut straight to Gate 2 and Gate 3 (finish).
  {
    race::RaceDirector dir;
    race::RaceRulesConfig rcfg{};
    rcfg.mode = race::RaceModeKind::kPointToPoint;
    dir.configure(l_provider, rcfg, 1);
    dir.set_checkpoint_gates(gates);

    drive::Vehicle car(cp);
    std::array<const drive::Vehicle*, 1> ptrs{&car};

    // Start before Gate 0, then pass Gate 0 cleanly.
    car.place({0.0, 0.0, 50.0}, 0.0);
    dir.step(ptrs, 0.1);
    car.place({0.0, 0.0, 160.0}, 0.0);
    dir.step(ptrs, 0.1);

    const auto* r = dir.racer(0);
    CHECK(r != nullptr);
    CHECK(r->next_checkpoint_index == 1u);
    CHECK(!r->missed_checkpoint);
    CHECK(std::fabs(r->last_valid_checkpoint_pos.x - 0.0) < 1e-6);
    CHECK(std::fabs(r->last_valid_checkpoint_pos.z - 150.0) < 1e-6);

    // Cut diagonally across the corner to Gate 2, completely bypassing Gate 1!
    car.place({120.0, 0.0, 360.0}, 0.7);
    dir.step(ptrs, 0.1);
    car.place({215.0, 0.0, 400.0}, 1.57);
    dir.step(ptrs, 0.1);

    r = dir.racer(0);
    CHECK(r->next_checkpoint_index == 1u);  // still stuck waiting for Gate 1
    CHECK(r->missed_checkpoint);
    CHECK(r->missed_checkpoint_timer_s > 0.0);
    CHECK(!r->finished);

    // Cross the finish gate (Gate 3) without having passed Gate 1: finish MUST be blocked!
    car.place({395.0, 0.0, 400.0}, 1.57);
    dir.step(ptrs, 0.1);
    r = dir.racer(0);
    CHECK(!r->finished);
    CHECK(r->missed_checkpoint);
    CHECK(!dir.needs_checkpoint_reset(0));  // < 3.5 s elapsed

    // Ignore warning for 3.6 s -> needs_checkpoint_reset() triggers and returns Gate 0's pose!
    for (int i = 0; i < 36; ++i) {
      dir.step(ptrs, 0.1);
    }
    CHECK(dir.needs_checkpoint_reset(0));
    const race::GridSlotPose reset_pose = dir.reset_pose_for_missed_checkpoint(0);
    CHECK(std::fabs(reset_pose.x - 0.0) < 1e-6);
    CHECK(std::fabs(reset_pose.z - 150.0) < 1e-6);
    CHECK(std::fabs(reset_pose.heading_rad - 0.0) < 1e-6);
  }

  // 2b. Travelling > 80 m past gate without passing between its flags triggers missed_checkpoint.
  {
    const auto straight = make_straight_line(100, 10.0);
    race::RaceDirector dir;
    race::RaceRulesConfig rcfg{};
    rcfg.mode = race::RaceModeKind::kPointToPoint;
    dir.configure(straight, rcfg, 1);
    dir.set_checkpoint_gates({
        {0, 0.0, 0.0, 200.0, 0.0, 1.0, 14.0, false},
        {1, 0.0, 0.0, 600.0, 0.0, 1.0, 14.0, true},
    });

    drive::Vehicle car(cp);
    std::array<const drive::Vehicle*, 1> ptrs{&car};
    car.place({30.0, 0.0, 150.0}, 0.0);  // 30 m wide (> 14 m half_width)
    dir.step(ptrs, 0.1);
    car.place({30.0, 0.0, 240.0}, 0.0);  // 40 m past gate plane (still < 80 m)
    dir.step(ptrs, 0.1);
    CHECK(!dir.racer(0)->missed_checkpoint);
    car.place({30.0, 0.0, 290.0}, 0.0);  // 90 m past gate plane (> 80 m)
    dir.step(ptrs, 0.1);
    CHECK(dir.racer(0)->missed_checkpoint);
    CHECK(!dir.racer(0)->finished);
  }

  // 2c. Clean ordered run through all gates completes the race cleanly.
  {
    race::RaceDirector dir;
    race::RaceRulesConfig rcfg{};
    rcfg.mode = race::RaceModeKind::kPointToPoint;
    dir.configure(l_provider, rcfg, 1);
    dir.set_checkpoint_gates(gates);

    drive::Vehicle car(cp);
    std::array<const drive::Vehicle*, 1> ptrs{&car};

    const std::array<drive::Vec3, 6> waypoints{
        drive::Vec3{0.0, 0.0, 50.0},    drive::Vec3{0.0, 0.0, 160.0},  // passes Gate 0
        drive::Vec3{0.0, 0.0, 360.0},                                  // passes Gate 1
        drive::Vec3{100.0, 0.0, 400.0},                                // approach Gate 2
        drive::Vec3{210.0, 0.0, 400.0},                                // passes Gate 2
        drive::Vec3{390.0, 0.0, 400.0},                                // passes Gate 3 (finish)
    };
    for (const auto& wp : waypoints) {
      car.place(wp, 0.0);
      dir.step(ptrs, 0.25);
    }

    const auto* r = dir.racer(0);
    CHECK(r != nullptr);
    CHECK(!r->missed_checkpoint);
    CHECK(r->next_checkpoint_index == 4u);
    CHECK(r->finished);
    CHECK(r->finish_order == 1u);
    CHECK(dir.all_finished());
    CHECK(dir.phase() == race::RacePhase::kFinished);
  }
}

void test_snapshot_capture_and_restore_roundtrip() {
  const auto oval = make_oval_line(140.0, 100.0, 120);
  const drive::CarParams cp = make_hypercar_params();

  race::RaceDirector dir;
  race::RaceRulesConfig rcfg{};
  rcfg.mode = race::RaceModeKind::kCircuitRace;
  rcfg.total_laps = 2;
  dir.configure(oval, rcfg, 3);
  dir.set_ai_difficulty(race::AiDifficultyTier::kHighlySkilled);
  dir.set_rubberbanding(true);

  const auto gates =
      race::RaceDirector::build_checkpoint_gates_from_spline(oval.ai_line().points, 180.0, 16.0, /*closed=*/true);
  CHECK(gates.size() >= 3);
  dir.set_checkpoint_gates(gates);

  // Verify countdown snapshot/restore first.
  dir.start_countdown(3.0);
  CHECK(dir.phase() == race::RacePhase::kCountdown);
  const auto grid = dir.build_starting_grid(3, 7.5, 2.0);
  std::vector<std::unique_ptr<drive::Vehicle>> fleet;
  std::vector<const drive::Vehicle*> ptrs;
  for (size_t i = 0; i < 3; ++i) {
    auto v = std::make_unique<drive::Vehicle>(cp);
    v->place({grid[i].x, 0.0, grid[i].z}, grid[i].heading_rad);
    ptrs.push_back(v.get());
    fleet.push_back(std::move(v));
  }

  dir.step(ptrs, 1.25);
  const race::RaceDirectorSnapshot cd_snap = dir.capture_snapshot();
  CHECK(cd_snap.phase == race::RacePhase::kCountdown);
  CHECK(std::fabs(cd_snap.countdown_timer_s - 1.75) < 1e-9);
  dir.step(ptrs, 2.0);  // transitions into kRacing
  CHECK(dir.phase() == race::RacePhase::kRacing);
  dir.restore_snapshot(cd_snap);
  CHECK(dir.phase() == race::RacePhase::kCountdown);
  CHECK(bit_equal(dir.countdown_timer_s(), cd_snap.countdown_timer_s));
  CHECK(bit_equal(dir.race_clock_s(), 0.0));

  // Finish countdown and enter racing.
  dir.step(ptrs, 1.80);
  CHECK(dir.phase() == race::RacePhase::kRacing);

  race::UnifiedSplineAiBrain brain(oval);
  brain.configure_for_vehicle(cp);
  brain.set_ai_difficulty(race::AiDifficultyTier::kHighlySkilled);
  drive::FlatGround ground(0.0);

  // Drive cars forward partway along the circuit so every state field is non-trivial.
  const auto& pts = oval.ai_line().points;
  for (int step = 0; step < 50; ++step) {
    for (size_t i = 0; i < 3; ++i) {
      const size_t idx = (size_t(step) * (i == 0 ? 2u : 1u) + i * 3u) % pts.size();
      fleet[i]->place({double(pts[idx].x), 0.0, double(pts[idx].z)}, 0.0);
    }
    dir.sync_ai_brain(1, brain);
    (void)brain.compute_input(1, *fleet[1], ptrs, nullptr, nullptr, drive::Vehicle::kStep);
    dir.step(ptrs, 0.05);
  }
  dir.mark_dirty_lap(2);

  // Capture mid-race snapshots!
  const race::RaceDirectorSnapshot snap = dir.capture_snapshot();
  const race::AiBrainSnapshot brain_snap = brain.capture_snapshot();

  CHECK(snap.elapsed_race_time_s > 2.0);
  CHECK(snap.racers.size() == 3);
  CHECK(snap.racers[0].next_checkpoint_index > 0 || snap.racers[0].lap > 1);
  CHECK(snap.racers[2].dirty_lap);

  // Advance much further (completing laps / changing standings / changing checkpoints / AI brain state).
  for (int step = 50; step < 260; ++step) {
    for (size_t i = 0; i < 3; ++i) {
      const size_t idx = (size_t(step) * (i == 0 ? 2u : 1u) + i * 3u) % pts.size();
      fleet[i]->place({double(pts[idx].x), 0.0, double(pts[idx].z)}, 0.0);
    }
    dir.sync_ai_brain(1, brain);
    (void)brain.compute_input(1, *fleet[1], ptrs, nullptr, nullptr, drive::Vehicle::kStep);
    dir.step(ptrs, 0.05);
  }
  CHECK(dir.race_clock_s() > snap.elapsed_race_time_s + 5.0);

  // Restore snapshot and verify EVERY timer, lap, checkpoint, and standing matches bit-for-bit!
  dir.restore_snapshot(snap);
  brain.restore_snapshot(brain_snap);

  CHECK(dir.phase() == snap.phase);
  CHECK(bit_equal(dir.countdown_timer_s(), snap.countdown_timer_s));
  CHECK(bit_equal(dir.race_clock_s(), snap.elapsed_race_time_s));
  CHECK(dir.ai_difficulty() == snap.ai_difficulty);
  CHECK(dir.rubberbanding() == snap.rubberband_enabled);
  CHECK(dir.finish_order() == snap.finish_order);
  CHECK(dir.standings().size() == snap.racers.size());

  for (size_t i = 0; i < snap.racers.size(); ++i) {
    const auto& got = dir.standings()[i];
    const auto& exp = snap.racers[i];
    CHECK(got.car_index == exp.car_index);
    CHECK(got.lap == exp.lap);
    CHECK(got.position == exp.position);
    CHECK(got.spline_index == exp.spline_index);
    CHECK(bit_equal(got.lap_distance_m, exp.lap_distance_m));
    CHECK(bit_equal(got.total_distance_m, exp.total_distance_m));
    CHECK(bit_equal(got.current_lap_s, exp.current_lap_s));
    CHECK(bit_equal(got.best_lap_s, exp.best_lap_s));
    CHECK(bit_equal(got.total_race_s, exp.total_race_s));
    CHECK(got.dirty_lap == exp.dirty_lap);
    CHECK(got.finished == exp.finished);
    CHECK(got.eliminated == exp.eliminated);
    CHECK(got.finish_order == exp.finish_order);
    CHECK(got.next_checkpoint_index == exp.next_checkpoint_index);
    CHECK(got.missed_checkpoint == exp.missed_checkpoint);
    CHECK(bit_equal(got.missed_checkpoint_timer_s, exp.missed_checkpoint_timer_s));
    CHECK(bit_equal(got.last_valid_checkpoint_pos.x, exp.last_valid_checkpoint_pos.x));
    CHECK(bit_equal(got.last_valid_checkpoint_pos.y, exp.last_valid_checkpoint_pos.y));
    CHECK(bit_equal(got.last_valid_checkpoint_pos.z, exp.last_valid_checkpoint_pos.z));
    CHECK(bit_equal(got.last_valid_checkpoint_yaw, exp.last_valid_checkpoint_yaw));
    CHECK(got.lap_times_s.size() == exp.lap_times_s.size());
    for (size_t k = 0; k < exp.lap_times_s.size(); ++k) {
      CHECK(bit_equal(got.lap_times_s[k], exp.lap_times_s[k]));
    }
  }

  const race::AiBrainSnapshot brain_after = brain.capture_snapshot();
  CHECK(brain_after.last_idx == brain_snap.last_idx);
  CHECK(bit_equal(brain_after.avoid_offset_m, brain_snap.avoid_offset_m));
  CHECK(bit_equal(brain_after.smoothed_throttle, brain_snap.smoothed_throttle));
  CHECK(bit_equal(brain_after.rubberband_multiplier, brain_snap.rubberband_multiplier));
  CHECK(bit_equal(brain_after.distance_gap_to_player_m, brain_snap.distance_gap_to_player_m));
  CHECK(bit_equal(brain_after.recovery_timer_s, brain_snap.recovery_timer_s));
  CHECK(brain_after.difficulty_tier == brain_snap.difficulty_tier);
  CHECK(brain_after.difficulty_configured == brain_snap.difficulty_configured);
  CHECK(brain_after.rubberband_enabled == brain_snap.rubberband_enabled);
}

void test_multiclass_overtake_backward_compat() {
  // Verifies existing multi-class LMP1 vs GT2 straight passing remains clean and contact-free.
  const auto straight = make_straight_line(200, 5.0);
  auto make_car = [](double torque_nm, double mass_kg) {
    drive::CarParams cp{};
    const double wr = 0.32;
    cp.wheel_centres = {drive::Vec3{-0.78, wr, 1.30}, drive::Vec3{0.78, wr, 1.30}, drive::Vec3{-0.79, wr, -1.25},
                        drive::Vec3{0.79, wr, -1.25}};
    cp.tyre_radius = {wr, wr, wr, wr};
    cp.centre_of_mass = {0.0, 0.48, 0.05};
    cp.mass = mass_kg;
    cp.torque_scale = torque_nm;
    cp.redline_rpm = 7500.0;
    cp.final_drive = 3.70;
    cp.gears = {3.30, 2.13, 1.55, 1.21, 1.00, 0.82};
    cp.aero_drag_long = 0.28;
    cp.aero_df_front = 0.14;
    cp.aero_df_rear = 0.22;
    return cp;
  };

  drive::Vehicle lmp1(make_car(680.0, 950.0));
  drive::Vehicle gt2(make_car(420.0, 1350.0));
  lmp1.set_ai_controls(true);
  gt2.set_ai_controls(true);
  lmp1.launch({0.0, 0.0, 20.0}, 0.0, 52.0);
  gt2.launch({0.0, 0.0, 58.0}, 0.0, 34.0);

  race::AiDriverProfile lmp1_prof{};
  lmp1_prof.skill = 0.95;
  lmp1_prof.aggression = 0.75;
  lmp1_prof.race_class_tier = 3;
  lmp1_prof.class_pace_scale = 1.05;
  lmp1_prof.yield_under_blue_flag = true;

  race::AiDriverProfile gt2_prof{};
  gt2_prof.skill = 0.85;
  gt2_prof.aggression = 0.45;
  gt2_prof.race_class_tier = 1;
  gt2_prof.class_pace_scale = 0.78;
  gt2_prof.yield_under_blue_flag = true;

  race::UnifiedSplineAiBrain lmp1_brain(straight, lmp1_prof);
  race::UnifiedSplineAiBrain gt2_brain(straight, gt2_prof);
  lmp1_brain.set_field_class_tiers({3, 1});
  gt2_brain.set_field_class_tiers({3, 1});

  std::array<const drive::Vehicle*, 2> field_const{&lmp1, &gt2};
  std::array<drive::Vehicle*, 2> field_mut{&lmp1, &gt2};
  drive::FlatGround flat(0.0);

  bool saw_lmp1_overtaking = false;
  bool saw_gt2_blue_flag = false;
  uint32_t total_contacts = 0;
  double min_pass_clearance_m = 1e9;
  for (int step = 0; step < 600; ++step) {
    const auto in_lmp1 = lmp1_brain.compute_input(0, lmp1, field_const, nullptr, nullptr, drive::Vehicle::kStep);
    const auto in_gt2 = gt2_brain.compute_input(1, gt2, field_const, nullptr, nullptr, drive::Vehicle::kStep);
    if (lmp1_brain.last_blue_flag().overtaking_slower_class) saw_lmp1_overtaking = true;
    if (gt2_brain.last_blue_flag().blue_flag_active) saw_gt2_blue_flag = true;
    lmp1.step(in_lmp1, flat);
    gt2.step(in_gt2, flat);
    total_contacts += drive::resolve_multi_car_contacts(field_mut).contact_pairs;
    if (std::fabs(lmp1.position().z - gt2.position().z) < 4.5) {
      min_pass_clearance_m = std::min(min_pass_clearance_m, std::fabs(lmp1.position().x - gt2.position().x));
    }
  }
  CHECK(saw_lmp1_overtaking);
  CHECK(saw_gt2_blue_flag);
  CHECK(total_contacts == 0u);
  CHECK(min_pass_clearance_m > 2.2 && min_pass_clearance_m < 1e8);
  CHECK(lmp1.position().z > gt2.position().z + 10.0);
}

void test_stuck_wall_reverse_recovery() {
  const auto straight = make_straight_line(150, 2.0);
  drive::Vehicle car(make_economy_car_params());
  car.reset({5.0, 0.25, 40.0}, 0.0);
  race::AiDriverProfile prof{};
  prof.hold_grid_lane = true;
  race::UnifiedSplineAiBrain brain(straight, prof);
  std::array<const drive::Vehicle*, 1> field{&car};
  bool saw_reverse = false;
  double rev_steer = 0.0;
  for (int i = 0; i < 240; ++i) {
    // Keep vehicle pinned at 0 speed as if wedged against a barrier for > 1.5 s.
    const auto in = brain.compute_input(0, car, field, nullptr, nullptr, drive::Vehicle::kStep);
    if (i >= 110 && in.brake >= 0.8 && in.throttle == 0.0) {
      saw_reverse = true;
      rev_steer = in.steer;
      break;
    }
  }
  CHECK(saw_reverse);
  // Track centerline is to the left (x=0 while car is at x=+5 => lat_err < 0), so backing up steers right (+0.95)
  // to swing the nose left back toward the road.
  CHECK(rev_steer > 0.5);
}

}  // namespace

int main() {
  test_grid_lane_cornering();
  test_uncapped_hypercar_and_vehicle_config();
  test_difficulty_tiers_and_rubberbanding();
  test_checkpoint_gate_anti_cut_and_missed_detection();
  test_snapshot_capture_and_restore_roundtrip();
  test_multiclass_overtake_backward_compat();
  test_stuck_wall_reverse_recovery();

  if (g_failures != 0) {
    std::printf("race_director_wave_d_test: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("race_director_wave_d_test: all checks passed\n");
  return 0;
}
