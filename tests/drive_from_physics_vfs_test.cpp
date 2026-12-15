// Synthetic unit tests for VFS-friendly CarParams building from catalog rows,
// in-memory <car>_maxdata.xml collision sphere/OBB parsing, MotorsportTuning ->
// CarTune 7/8-speed bridging, and 3D OBB multi-car contact resolution with
// optional Simulation mechanical damage.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

#include "drive/from_physics.h"
#include "drive/motorsport_sim.h"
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

bool finite_vec3(const drive::Vec3& v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

drive::PhysicsRowInput make_hot_hatch_rows() {
  drive::PhysicsRowInput r{};
  r.car_id = 1001;
  r.car_media_name = "synth_hothatch_fwd";
  r.mass_kg = 1050.0;
  r.weight_dist_front = 0.62;
  r.cog_height_m = 0.50;
  r.wheelbase_m = 2.48;
  r.front_track_m = 1.49;
  r.rear_track_m = 1.47;
  r.front_tyre_width_mm = 205.0;
  r.front_tyre_aspect = 45.0;
  r.front_rim_diameter_in = 17.0;
  r.rear_tyre_width_mm = 205.0;
  r.rear_tyre_aspect = 45.0;
  r.rear_rim_diameter_in = 17.0;
  r.tyre_grip_scale = 0.96;
  r.peak_power_kw = 147.0;
  r.peak_torque_nm = 250.0;
  r.idle_rpm = 800.0;
  r.redline_rpm = 6800.0;
  r.aspiration = drive::PhysicsRowInput::Aspiration::kTurbo;
  r.boost_max_scale = 1.32;
  r.cylinders = 4;
  r.drivetrain = drive::PhysicsRowInput::Drivetrain::kFwd;
  r.num_gears = 6;
  r.gear_ratios = {3.45, 2.09, 1.47, 1.10, 0.87, 0.72, 0.0, 0.0};
  r.final_drive = 4.06;
  r.drag_cd = 0.33;
  r.frontal_area_m2 = 2.08;
  r.front_downforce_n = 40.0;
  r.rear_downforce_n = 75.0;
  r.brake_bias_front = 0.64;
  r.max_steer_deg = 38.0;
  return r;
}

drive::PhysicsRowInput make_huracan_rows() {
  drive::PhysicsRowInput r{};
  r.car_id = 2001;
  r.car_media_name = "synth_huracan_awd";
  r.mass_kg = 1422.0;
  r.weight_dist_front = 0.42;
  r.cog_height_m = 0.41;
  r.wheelbase_m = 2.62;
  r.front_track_m = 1.67;
  r.rear_track_m = 1.62;
  r.front_tyre_width_mm = 245.0;
  r.front_tyre_aspect = 30.0;
  r.front_rim_diameter_in = 20.0;
  r.rear_tyre_width_mm = 305.0;
  r.rear_tyre_aspect = 30.0;
  r.rear_rim_diameter_in = 20.0;
  r.tyre_grip_scale = 1.14;
  r.peak_power_kw = 449.0;
  r.peak_torque_nm = 560.0;
  r.idle_rpm = 950.0;
  r.redline_rpm = 8500.0;
  r.rev_limit_rpm = 8700.0;
  r.aspiration = drive::PhysicsRowInput::Aspiration::kNatural;
  r.cylinders = 10;
  r.drivetrain = drive::PhysicsRowInput::Drivetrain::kAwd;
  r.awd_rear_split = 0.70;
  r.num_gears = 7;
  r.gear_ratios = {3.91, 2.44, 1.86, 1.49, 1.24, 1.04, 0.86, 0.0};
  r.final_drive = 3.56;
  r.drag_cd = 0.31;
  r.frontal_area_m2 = 1.94;
  r.front_downforce_n = 420.0;
  r.rear_downforce_n = 760.0;
  r.brake_torque_nm = 5400.0;
  r.brake_bias_front = 0.56;
  r.max_steer_deg = 33.0;
  return r;
}

drive::PhysicsRowInput make_muscle_rows() {
  drive::PhysicsRowInput r{};
  r.car_id = 3001;
  r.car_media_name = "synth_muscle_rwd";
  r.mass_kg = 1800.0;
  r.weight_dist_front = 0.55;
  r.cog_height_m = 0.53;
  r.wheelbase_m = 2.95;
  r.front_track_m = 1.61;
  r.rear_track_m = 1.62;
  r.front_tyre_width_mm = 245.0;
  r.front_tyre_aspect = 45.0;
  r.front_rim_diameter_in = 18.0;
  r.rear_tyre_width_mm = 275.0;
  r.rear_tyre_aspect = 40.0;
  r.rear_rim_diameter_in = 18.0;
  r.tyre_grip_scale = 0.98;
  r.peak_power_kw = 365.0;
  r.peak_torque_nm = 640.0;
  r.idle_rpm = 700.0;
  r.redline_rpm = 6200.0;
  r.aspiration = drive::PhysicsRowInput::Aspiration::kSupercharged;
  r.boost_max_scale = 1.30;
  r.cylinders = 8;
  r.drivetrain = drive::PhysicsRowInput::Drivetrain::kRwd;
  r.num_gears = 6;
  r.gear_ratios = {2.97, 2.10, 1.46, 1.00, 0.74, 0.50, 0.0, 0.0};
  r.final_drive = 3.73;
  r.drag_cd = 0.37;
  r.frontal_area_m2 = 2.34;
  r.front_downforce_n = 90.0;
  r.rear_downforce_n = 140.0;
  r.brake_bias_front = 0.58;
  r.max_steer_deg = 36.0;
  return r;
}

void test_build_car_params_from_rows() {
  std::string note_hatch, note_huracan, note_muscle;
  const drive::CarParams hatch = drive::build_car_params_from_rows(make_hot_hatch_rows(), &note_hatch);
  const drive::CarParams huracan = drive::build_car_params_from_rows(make_huracan_rows(), &note_huracan);
  const drive::CarParams muscle = drive::build_car_params_from_rows(make_muscle_rows(), &note_muscle);

  CHECK(!note_hatch.empty() && note_hatch.find("FWD") != std::string::npos);
  CHECK(!note_huracan.empty() && note_huracan.find("AWD") != std::string::npos);
  CHECK(!note_muscle.empty() && note_muscle.find("RWD") != std::string::npos);

  // Distinct per-car mass, weight distribution, CoG height, inertia box, drivetrain & gearboxes.
  CHECK(std::fabs(hatch.mass - 1050.0) < 1e-6);
  CHECK(std::fabs(huracan.mass - 1422.0) < 1e-6);
  CHECK(std::fabs(muscle.mass - 1800.0) < 1e-6);

  CHECK(hatch.layout == drive::CarParams::Layout::kFront);
  CHECK(huracan.layout == drive::CarParams::Layout::kAll);
  CHECK(muscle.layout == drive::CarParams::Layout::kRear);
  CHECK(std::fabs(huracan.rear_split - 0.70) < 1e-6);

  CHECK(hatch.gears.size() == 6u);
  CHECK(huracan.gears.size() == 7u);
  CHECK(muscle.gears.size() == 6u);
  CHECK(std::fabs(huracan.gears[6] - 0.86) < 1e-6);

  // Front-heavy FWD hatch has positive CoG Z; mid-engine Huracan has negative CoG Z.
  CHECK(hatch.centre_of_mass.z > 0.15);
  CHECK(huracan.centre_of_mass.z < -0.10);
  CHECK(huracan.centre_of_mass.y < hatch.centre_of_mass.y);
  CHECK(muscle.inertia_box.z > hatch.inertia_box.z);

  // Forced induction flags match aspiration rows without doubling peak rated torque.
  CHECK(hatch.has_turbo && !hatch.has_supercharger);
  CHECK(!huracan.has_turbo && !huracan.has_supercharger);
  CHECK(muscle.has_supercharger && !muscle.has_turbo);
  CHECK(std::fabs(hatch.torque_scale * hatch.boost_scale_max - 250.0) < 1.0);
  CHECK(std::fabs(huracan.torque_scale - 560.0) < 1.0);
  CHECK(std::fabs(muscle.torque_scale * muscle.sc_scale_redline - 640.0) < 1.0);

  // Tyre load sensitivity, width scaling, sidewall stretch, suspension & aero are genuinely distinct.
  CHECK(huracan.width_scale[1] > hatch.width_scale[1]);
  CHECK(huracan.sidewall_stretch[1] < hatch.sidewall_stretch[1]);
  CHECK(huracan.lat_curve_scale[0] > huracan.lat_curve_scale[1]);
  CHECK(huracan.aero_df_rear > muscle.aero_df_rear);
  CHECK(muscle.aero_drag_long > huracan.aero_drag_long);
  CHECK(huracan.spring_rate[1] > hatch.spring_rate[1]);
  CHECK(huracan.use_per_car_brakes && hatch.use_per_car_brakes && muscle.use_per_car_brakes);

  // Step all 3 cars cleanly in drive::Vehicle without NaNs and verify dynamic separation.
  drive::FlatGround ground(0.0);
  auto run_drive_cycle = [&](const drive::CarParams& cp) -> double {
    drive::Vehicle v(cp);
    v.reset({0.0, 0.0, 0.0}, 0.0);
    v.settle_on_ground(ground);
    for (int step = 0; step < 360; ++step) {
      drive::Input in{};
      if (step < 240) {
        in.throttle = 1.0;
        in.steer = (step >= 160 && step < 210) ? 0.15 : 0.0;
      } else {
        in.brake = 0.85;
      }
      v.step(in, ground);
      CHECK(finite_vec3(v.position()));
      CHECK(finite_vec3(v.velocity()));
      CHECK(finite_vec3(v.angular_velocity()));
      CHECK(std::isfinite(v.speed()) && std::isfinite(v.rpm()));
      for (const auto& w : v.wheels()) {
        CHECK(std::isfinite(w.load) && std::isfinite(w.omega) && std::isfinite(w.compression));
      }
    }
    // Re-run a clean 4.0 s launch to compare straight-line acceleration (allows unassisted RWD launch to hook up).
    v.reset({0.0, 0.0, 0.0}, 0.0);
    v.settle_on_ground(ground);
    drive::Input wot{};
    wot.throttle = 1.0;
    for (int step = 0; step < 480; ++step) {
      v.step(wot, ground);
    }
    CHECK(std::isfinite(v.speed()) && v.speed() > 12.0);
    return v.speed();
  };

  const double v_hatch = run_drive_cycle(hatch);
  const double v_huracan = run_drive_cycle(huracan);
  const double v_muscle = run_drive_cycle(muscle);
  std::printf("  3.5s launch speeds: hatch=%.2f m/s, huracan=%.2f m/s, muscle=%.2f m/s\n", v_hatch, v_huracan,
              v_muscle);
  CHECK(v_huracan > v_hatch + 8.0);
  CHECK(v_muscle > v_hatch + 2.0);
}

void test_parse_maxdata_collision_spheres() {
  const std::string xml =
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
      "<MAXData>\n"
      "  <Collision>\n"
      "    <BoundingBox MinX=\"-0.96\" MinY=\"-0.18\" MinZ=\"-2.22\" MaxX=\"0.96\" MaxY=\"1.14\" MaxZ=\"2.22\" />\n"
      "    <CollSpheres NumCollSpheres=\"3\">\n"
      "      <Sphere0 PosX=\"0.00\" PosY=\"0.32\" PosZ=\"1.75\" Radius=\"0.35\" Flags=\"2\" />\n"
      "      <Sphere1 PosX=\"-0.80\" PosY=\"0.02\" PosZ=\"2.05\" Radius=\"0.12\" Flags=\"1\" />\n"
      "      <Sphere2 PosX=\"0.80\" PosY=\"0.02\" PosZ=\"-2.05\" Radius=\"0.12\" Flags=\"1\" />\n"
      "    </CollSpheres>\n"
      "  </Collision>\n"
      "  <Misc>\n"
      "    <BottomCenterWheelbasePos x=\"0.0\" y=\"0.0\" z=\"-0.05\" />\n"
      "  </Misc>\n"
      "</MAXData>\n";

  const std::span<const uint8_t> bytes(reinterpret_cast<const uint8_t*>(xml.data()), xml.size());
  std::vector<drive::CarCollisionSphere> spheres;
  std::array<float, 3> half_extents{};
  CHECK(drive::parse_maxdata_collision_spheres(bytes, spheres, &half_extents));
  CHECK(spheres.size() == 3u);
  CHECK(std::fabs(spheres[0].centre.x - 0.0) < 1e-5);
  CHECK(std::fabs(spheres[0].centre.y - 0.50) < 1e-5);  // 0.32 - (-0.18)
  CHECK(std::fabs(spheres[0].centre.z - 1.80) < 1e-5);  // 1.75 - (-0.05)
  CHECK(std::fabs(spheres[0].radius - 0.35) < 1e-5);
  CHECK(spheres[0].flags == 2);
  CHECK(spheres[1].flags == 1);
  CHECK(std::fabs(half_extents[0] - 0.96f) < 1e-4f);
  CHECK(std::fabs(half_extents[1] - 0.66f) < 1e-4f);
  CHECK(std::fabs(half_extents[2] - 2.22f) < 1e-4f);

  // Also check UTF-8 BOM + repeated <Sphere> tags without <BoundingBox> (falls back to sphere envelope).
  const std::string xml_bom =
      "\xEF\xBB\xBF<MAXData><Collision><CollSpheres>"
      "<Sphere x=\"-0.6\" y=\"0.4\" z=\"1.5\" r=\"0.3\" />"
      "<Sphere x=\"0.6\" y=\"0.4\" z=\"-1.5\" r=\"0.3\" />"
      "</CollSpheres></Collision></MAXData>";
  std::vector<drive::CarCollisionSphere> spheres2;
  std::array<float, 3> half_extents2{};
  CHECK(drive::parse_maxdata_collision_spheres(
      std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(xml_bom.data()), xml_bom.size()), spheres2,
      &half_extents2));
  CHECK(spheres2.size() == 2u);
  CHECK(std::fabs(half_extents2[0] - 0.9f) < 1e-4f);
  CHECK(std::fabs(half_extents2[2] - 1.8f) < 1e-4f);

  // Empty or non-MAXData XML fails cleanly.
  std::vector<drive::CarCollisionSphere> empty_spheres;
  CHECK(!drive::parse_maxdata_collision_spheres({}, empty_spheres, nullptr));
  const std::string garbage = "<Other><Nothing /></Other>";
  CHECK(!drive::parse_maxdata_collision_spheres(
      std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(garbage.data()), garbage.size()), empty_spheres,
      nullptr));
}

void test_motorsport_tuning_bridge_and_gear_preservation() {
  // 1. 7-speed Huracan: default MotorsportTuning preserves all 7 gears and stock DB baselines.
  const drive::CarParams huracan_stock = drive::build_car_params_from_rows(make_huracan_rows());
  const drive::MotorsportTuning def_tune{};
  const drive::CarTune ct_default = drive::motorsport_tuning_to_car_tune(def_tune, huracan_stock);
  CHECK(std::fabs(ct_default.final_drive - huracan_stock.final_drive) < 1e-6);
  for (size_t i = 0; i < 7u; ++i) {
    CHECK(std::fabs(ct_default.gears[i] - huracan_stock.gears[i]) < 1e-6);
  }
  CHECK(ct_default.gears[7] < 0.0);
  CHECK(ct_default.front_arb < 0.0 && ct_default.rear_downforce < 0.0 && ct_default.brake_balance < 0.0);

  drive::CarParams huracan_untouched = huracan_stock;
  drive::apply_motorsport_tuning_to_params(def_tune, huracan_untouched);
  CHECK(huracan_untouched.gears.size() == 7u);
  CHECK(std::fabs(huracan_untouched.gears[6] - 0.86) < 1e-6);
  CHECK(std::fabs(huracan_untouched.spring_rate[0] - huracan_stock.spring_rate[0]) < 1e-6);
  CHECK(std::fabs(huracan_untouched.antiroll_rate[0] - huracan_stock.antiroll_rate[0]) < 1e-6);
  CHECK(std::fabs(huracan_untouched.rear_split - huracan_stock.rear_split) < 1e-6);

  // 2. 8-speed car + explicit final-drive, 8th gear, aero, ARB, brake-bias, diff adjustments.
  drive::PhysicsRowInput eight_speed_rows = make_huracan_rows();
  eight_speed_rows.car_media_name = "synth_8speed_gt";
  eight_speed_rows.num_gears = 8;
  eight_speed_rows.gear_ratios = {4.71, 3.14, 2.11, 1.67, 1.29, 1.00, 0.84, 0.67};
  const drive::CarParams eight_stock = drive::build_car_params_from_rows(eight_speed_rows);
  CHECK(eight_stock.gears.size() == 8u);

  drive::MotorsportTuning custom{};
  custom.final_drive = 4.25;
  custom.gears[7] = 0.62;  // explicitly tune 8th gear while leaving gears 1..7 at stock
  custom.downforce_front_n = 1100.0;
  custom.downforce_rear_n = 1800.0;
  custom.arb_front = 45.0;
  custom.arb_rear = 32.0;
  custom.brake_balance_front = 0.63;
  custom.brake_pressure_scale = 1.25;
  custom.diff_accel_front = 0.35;
  custom.diff_center_split = 0.80;

  const drive::CarTune ct_custom = drive::motorsport_tuning_to_car_tune(custom, eight_stock);
  CHECK(std::fabs(ct_custom.final_drive - 4.25) < 1e-6);
  for (size_t i = 0; i < 7u; ++i) {
    CHECK(std::fabs(ct_custom.gears[i] - eight_stock.gears[i]) < 1e-6);
  }
  CHECK(std::fabs(ct_custom.gears[7] - 0.62) < 1e-6);
  CHECK(ct_custom.front_downforce > 0.50 && ct_custom.rear_downforce > 0.55);
  CHECK(ct_custom.front_arb > ct_custom.rear_arb && ct_custom.rear_arb > 0.40);
  CHECK(std::fabs(ct_custom.brake_balance - 0.63) < 1e-6);
  CHECK(std::fabs(ct_custom.brake_pressure - 1.25) < 1e-6);
  CHECK(std::fabs(ct_custom.front_diff_accel - 0.35) < 1e-6);
  CHECK(std::fabs(ct_custom.center_diff_split - 0.80) < 1e-6);

  drive::CarParams eight_tuned = eight_stock;
  drive::apply_motorsport_tuning_to_params(custom, eight_tuned);
  CHECK(eight_tuned.gears.size() == 8u);
  CHECK(std::fabs(eight_tuned.final_drive - 4.25) < 1e-6);
  CHECK(std::fabs(eight_tuned.gears[6] - 0.84) < 1e-6);
  CHECK(std::fabs(eight_tuned.gears[7] - 0.62) < 1e-6);
  CHECK(eight_tuned.aero_part_df_rear > eight_stock.aero_part_df_rear);
  CHECK(eight_tuned.antiroll_rate[0] > eight_tuned.antiroll_rate[1]);
  CHECK(std::fabs(eight_tuned.brake_bias_slider - 0.63) < 1e-6);
  CHECK(std::fabs(eight_tuned.rear_split - 0.80) < 1e-6);

  // Verify FWD car's rear_split is never clobbered by AWD center diff slider.
  drive::CarParams fwd_car = drive::build_car_params_from_rows(make_hot_hatch_rows());
  drive::apply_motorsport_tuning_to_params(custom, fwd_car);
  CHECK(std::fabs(fwd_car.rear_split - 0.0) < 1e-6);

  // Serialize / parse round-trip preserves gear7/gear8 and front diff.
  custom.gears[6] = 0.81;
  const std::string saved = drive::serialize_tuning(custom);
  drive::MotorsportTuning reloaded{};
  CHECK(drive::parse_tuning(saved, reloaded));
  CHECK(std::fabs(reloaded.gears[6] - 0.81) < 1e-3);
  CHECK(std::fabs(reloaded.gears[7] - 0.62) < 1e-3);
  CHECK(std::fabs(reloaded.diff_accel_front - 0.35) < 1e-3);
}

void test_resolve_multi_car_contacts_obb_and_damage() {
  const drive::CarParams p_a = drive::build_car_params_from_rows(make_hot_hatch_rows());
  const drive::CarParams p_b = drive::build_car_params_from_rows(make_muscle_rows());
  const std::array<std::array<float, 3>, 2> extents{{
      {0.92f, 0.65f, 2.15f},
      {0.96f, 0.68f, 2.35f},
  }};

  // 1. Head-on collision with apply_sim_damage == false: separation + momentum conservation + NO damage.
  {
    drive::Vehicle va(p_a), vb(p_b);
    va.reset({0.0, 0.0, 0.0}, 0.0);
    vb.reset({0.0, 0.0, 4.10}, 3.14159265358979323846);  // overlapping 0.40 m nose-to-nose
    va.set_velocity({0.0, 0.0, 14.0}, {0.0, 0.0, 0.0});
    vb.set_velocity({0.0, 0.0, -10.0}, {0.0, 0.0, 0.0});

    const double pz_before = p_a.mass * va.velocity().z + p_b.mass * vb.velocity().z;
    std::array<drive::Vehicle*, 2> cars{&va, &vb};
    std::vector<drive::CarContactEvent> events;
    const size_t pairs = drive::resolve_multi_car_contacts(cars, extents, /*apply_sim_damage=*/false, &events);
    CHECK(pairs == 1u);
    CHECK(events.size() == 1u);
    CHECK(events[0].impulse_ns > 5000.0);
    CHECK(events[0].relative_speed_ms > 20.0);
    CHECK(events[0].zone_a == drive::ImpactZone::kFront);
    CHECK(events[0].zone_b == drive::ImpactZone::kFront);

    // Cars are separated and total linear momentum is conserved.
    CHECK(vb.position().z - va.position().z >= 4.49);
    const double pz_after = p_a.mass * va.velocity().z + p_b.mass * vb.velocity().z;
    CHECK(std::fabs(pz_after - pz_before) < 1e-3);
    CHECK(va.velocity().z < 14.0 && vb.velocity().z > -10.0);

    // Zero damage when apply_sim_damage == false!
    CHECK(std::fabs(va.damage_mods().engine_torque - 1.0) < 1e-9);
    CHECK(std::fabs(va.damage_mods().engine_damage - 0.0) < 1e-9);
    CHECK(std::fabs(va.damage_mods().aero_drag - 1.0) < 1e-9);
    CHECK(std::fabs(va.damage_mods().brake_power - 1.0) < 1e-9);
    CHECK(std::fabs(vb.damage_mods().engine_torque - 1.0) < 1e-9);
  }

  // 2. Head-on collision with apply_sim_damage == true: degrades engine, aero & brakes!
  {
    drive::Vehicle va(p_a), vb(p_b);
    va.reset({0.0, 0.0, 0.0}, 0.0);
    vb.reset({0.0, 0.0, 4.10}, 3.14159265358979323846);
    va.set_velocity({0.0, 0.0, 14.0}, {0.0, 0.0, 0.0});
    vb.set_velocity({0.0, 0.0, -10.0}, {0.0, 0.0, 0.0});

    std::array<drive::Vehicle*, 2> cars{&va, &vb};
    std::vector<drive::CarContactEvent> events;
    const size_t pairs = drive::resolve_multi_car_contacts(cars, extents, /*apply_sim_damage=*/true, &events);
    CHECK(pairs == 1u);
    CHECK(va.damage_mods().engine_torque < 0.95);
    CHECK(va.damage_mods().engine_damage > 0.05);
    CHECK(va.damage_mods().aero_drag > 1.05);
    CHECK(va.damage_mods().aero_downforce_front < 0.95);
    CHECK(va.damage_mods().brake_power_axle[0] < 0.95);
    CHECK(vb.damage_mods().engine_torque < 0.98);
    // Lighter car (1050 kg) suffers greater mechanical degradation than heavier car (1800 kg).
    CHECK(va.damage_mods().engine_damage > vb.damage_mods().engine_damage);
  }

  // 3. Side-swipe / PIT maneuver: rear-right quarter strike induces realistic yaw spin + side damage!
  {
    drive::Vehicle va(p_a), vb(p_b);
    va.reset({0.0, 0.0, 0.0}, 0.0);
    vb.reset({1.62, 0.0, -2.0}, 0.0);  // B's front-left overlaps A's rear-right quarter
    va.set_velocity({0.0, 0.0, 22.0}, {0.0, 0.0, 0.0});
    vb.set_velocity({-6.0, 0.0, 22.0}, {0.0, 0.0, 0.0});

    const double px_before = p_a.mass * va.velocity().x + p_b.mass * vb.velocity().x;
    std::array<drive::Vehicle*, 2> cars{&va, &vb};
    std::vector<drive::CarContactEvent> events;
    const size_t pairs = drive::resolve_multi_car_contacts(cars, extents, /*apply_sim_damage=*/true, &events);
    CHECK(pairs == 1u);
    CHECK(events.size() == 1u);
    CHECK(events[0].zone_a == drive::ImpactZone::kRight);
    CHECK(events[0].zone_b == drive::ImpactZone::kLeft);

    // Yaw angular velocity induced on A (PIT spin) and linear momentum conserved.
    CHECK(std::fabs(va.angular_velocity().y) > 0.15);
    const double px_after = p_a.mass * va.velocity().x + p_b.mass * vb.velocity().x;
    CHECK(std::fabs(px_after - px_before) < 1e-3);
    CHECK(std::fabs(va.damage_mods().steer_pull_rad) > 1e-4);
    CHECK(va.damage_mods().suspension_scale[1] < 1.0);
  }

  // 4. Vertical separation: a jumping car 3 m overhead produces zero phantom contacts.
  {
    drive::Vehicle va(p_a), vb(p_b);
    va.reset({0.0, 0.0, 0.0}, 0.0);
    vb.reset({0.0, 3.0, 0.0}, 0.0);
    std::array<drive::Vehicle*, 2> cars{&va, &vb};
    std::vector<drive::CarContactEvent> events;
    CHECK(drive::resolve_multi_car_contacts(cars, extents, /*apply_sim_damage=*/true, &events) == 0u);
    CHECK(events.empty());
  }
}

void test_resolve_multi_car_contacts_horizon_config() {
  const drive::CarParams p_a = drive::build_car_params_from_rows(make_hot_hatch_rows());
  const drive::CarParams p_b = drive::build_car_params_from_rows(make_muscle_rows());
  const std::array<std::array<float, 3>, 2> extents{{{0.92f, 0.65f, 2.15f}, {0.96f, 0.68f, 2.35f}}};
  drive::Vehicle va(p_a), vb(p_b);
  va.reset({0.0, 0.0, 0.0}, 0.0);
  vb.reset({1.62, 0.0, -2.0}, 0.0);
  va.set_velocity({0.0, 0.0, 22.0}, {0.0, 0.0, 0.0});
  vb.set_velocity({-6.0, 0.0, 22.0}, {0.0, 0.0, 0.0});

  drive::MultiCarContactConfig hz_cfg{};
  hz_cfg.restitution = 0.0;
  hz_cfg.friction = 0.05;
  hz_cfg.player_angular_scale = 0.0;
  hz_cfg.ai_angular_scale = 0.20;
  std::array<drive::Vehicle*, 2> cars{&va, &vb};
  std::vector<drive::CarContactEvent> events;
  CHECK(drive::resolve_multi_car_contacts(cars, extents, /*apply_sim_damage=*/false, &events, &hz_cfg) == 1u);
  CHECK(std::fabs(va.angular_velocity().y) < 1e-6);
  CHECK(std::fabs(vb.angular_velocity().y) > 0.01);
  CHECK(std::fabs(vb.angular_velocity().y) < 0.8);
}

}  // namespace

int main() {
  test_build_car_params_from_rows();
  test_parse_maxdata_collision_spheres();
  test_motorsport_tuning_bridge_and_gear_preservation();
  test_resolve_multi_car_contacts_obb_and_damage();
  test_resolve_multi_car_contacts_horizon_config();
  if (g_failures == 0) {
    std::printf("drive_from_physics_vfs_test: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "drive_from_physics_vfs_test: %d FAILED\n", g_failures);
  return 1;
}
