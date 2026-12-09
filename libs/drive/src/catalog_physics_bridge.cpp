#include "drive/from_physics.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace drive {
namespace {

constexpr double kDegrees = 180.0 / 3.14159265358979323846;
constexpr double kAero = 9.80665 / (67.056 * 67.056);

bool usable(double value) {
  return std::isfinite(value) && std::abs(value) < 1e8;
}

double positive(double value, double fallback) {
  return usable(value) && value > 0 ? value : fallback;
}

void seed_geometry(const PhysicsRowInput& rows, const CarParams& p, cars::CarPhysics& car) {
  auto& v = car.values;
  v["Data_CarBody.ModelWheelbase"] = p.wheel_centres[0].z - p.wheel_centres[2].z;
  for (int a = 0; a < 2; ++a) {
    const bool front = a == 0;
    const std::string axle = front ? "Front" : "Rear";
    const double width = std::clamp(positive(front ? rows.front_tyre_width_mm : rows.rear_tyre_width_mm, 225), 125.0,
                                    front ? 425.0 : 455.0);
    v["Data_Car." + axle + "TireWidthMM"] = width;
    v["Data_Car." + axle + "TireAspect"] =
        std::clamp(positive(front ? rows.front_tyre_aspect : rows.rear_tyre_aspect, 45), 20.0, 85.0);
    v["Data_Car." + axle + "WheelDiameterIN"] =
        std::clamp(positive(front ? rows.front_rim_diameter_in : rows.rear_rim_diameter_in, 17), 12.0, 26.0);
    v["Data_CarBody.Model" + axle + "TrackOuter"] =
        p.wheel_centres[size_t(a * 2 + 1)].x - p.wheel_centres[size_t(a * 2)].x + width / 1000.0;
  }
  v["List_UpgradeCarBodyWeight.Mass"] = p.mass;
  v["List_UpgradeCarBodyWeight.CMBackFront"] =
      (p.centre_of_mass.z - p.wheel_centres[2].z) / v["Data_CarBody.ModelWheelbase"];
  v["List_UpgradeCarBodyWeight.CMHeight"] = p.centre_of_mass.y;
  v["List_UpgradeCarBodyWeight.CMLeftRight"] = usable(rows.cog_left_right) ? rows.cog_left_right : 0.5;
  v["List_UpgradeCarBodyWeight.BlockDimX"] = p.inertia_box.x;
  v["List_UpgradeCarBodyWeight.BlockDimY"] = p.inertia_box.y;
  v["List_UpgradeCarBodyWeight.BlockDimZ"] = p.inertia_box.z;
}

void seed_powertrain(const CarParams& p, cars::CarPhysics& car) {
  auto& v = car.values;
  v["List_TorqueCurve.TorqueScale"] = p.torque_scale;
  v["List_TorqueCurve.ZeroThrottleTorqueScale"] = p.engine_braking;
  v["List_UpgradeEngineCamshaft.StallRPM"] = p.idle_rpm;
  v["List_UpgradeEngineCamshaft.RedlineRPM"] = p.redline_rpm;
  v["List_UpgradeEngineCamshaft.StartRPM"] = p.launch_rpm;
  v["List_UpgradeEngineCamshaft.TorqueCurveMaxRPM"] = p.torque_curve_max_rpm;
  v["Data_Engine.MomentInertia"] = p.engine_inertia * 0.55;
  v["List_UpgradeEngineFlywheel.MomentInertia"] = p.engine_inertia * 0.45;
  v["Data_Drivetrain.DrivetypeID"] = p.layout == CarParams::Layout::kFront ? 1
                                     : p.layout == CarParams::Layout::kAll ? 3
                                                                           : 2;
  v["List_UpgradeDrivetrainDifferential.RearToqueSplit"] = p.rear_split;
  const std::string tr = "List_UpgradeDrivetrainTransmission.";
  v[tr + "NumGears"] = double(p.gears.size());
  v[tr + "GearRatio0"] = -p.reverse_gear;
  for (size_t i = 0; i < p.gears.size(); ++i) v[tr + "GearRatio" + std::to_string(i + 1)] = p.gears[i];
  v[tr + "FinalDriveRatio"] = p.final_drive;
  v[tr + "MomentInertia"] = p.gearbox_inertia;
  v[tr + "GearShiftTime"] = p.gear_shift_time;
  v["List_UpgradeDrivetrainDriveline.MomentInertia"] = p.driveline_inertia;
  v["List_UpgradeDrivetrainClutch.ClutchMaxTorque"] = p.clutch_max_torque;
  v["List_UpgradeDrivetrainClutch.ClutchInTime"] = p.clutch_in_time;
  v["List_UpgradeDrivetrainClutch.ClutchOutTime"] = p.clutch_out_time;
  for (int i = 0; i < 3; ++i) {
    const std::string prefix = i == 0 ? "Front" : i == 1 ? "Rear" : "Center";
    const auto& lsd = i == 0 ? p.front_lsd : i == 1 ? p.rear_lsd : p.center_lsd;
    const std::string base = "List_UpgradeDrivetrainDifferential." + prefix + "LimitedSlip";
    v[base + "TorqueAccel"] = lsd.accel;
    v[base + "TorqueDecel"] = lsd.decel;
    v[base + "RelVelClamp"] = lsd.rel_vel_clamp;
    v[base + "AccelDefInputTorque"] = lsd.accel_def_in;
  }
  car.curves["torque"] = p.torque_curve;
  if (p.torque_curve_slots >= double(p.torque_curve.size())) car.curves["torque"].push_back(-1);
}

void seed_chassis(const CarParams& p, const std::map<std::string, double>& values,
                  const std::map<std::string, std::vector<double>>& curves, cars::CarPhysics& car) {
  auto& v = car.values;
  for (int a = 0; a < 2; ++a) {
    const std::string axle = a == 0 ? "Front" : "Rear";
    const std::string sd = axle + "SpringDamper.";
    v[sd + "DefSpringRate"] = p.spring_rate[a] / p.mass;
    v[sd + "DefDampenBumpRate"] = p.bump_rate[a] / p.mass;
    v[sd + "DefDampenReboundRate"] = p.rebound_rate[a] / p.mass;
    v[sd + "DampenBumpClamp"] = p.damper_clamp[a] / p.mass;
    v[sd + "DampenReboundClamp"] = p.rebound_damper_clamp[a] / p.mass;
    v[sd + "MaxStretchDeltaFromRideHeight"] = p.max_droop[a];
    v[sd + "DefRideHeight"] = p.bump_travel[a] + 0.12;
    v[sd + "MaxCompressHeight"] = 0.12;
    v[sd + "BumpstopStiffness"] = p.bumpstop_rate[a] / p.mass;
    v[sd + "BumpstopDamping"] = p.bumpstop_damping[a] / p.mass;
    v[axle + "AntiSway.DefSwaybarStiffness"] = p.antiroll_rate[a] / p.mass;
    v[axle + "AntiSway.SwaybarDamping"] = p.antiroll_damping[a] / p.mass;
    v["List_UpgradeCarBodyChassisStiffness." + axle + "LongFrictionScale"] = p.long_scale[a];
    v["List_UpgradeCarBodyChassisStiffness." + axle + "LatFrictionScale"] = p.lat_scale[a];
  }
  const bool has_compound =
      std::any_of(values.begin(), values.end(),
                  [](const auto& entry) {
                    return usable(entry.second) && (entry.first == "List_TireCompound.TorqueFreeLatFrictionScale" ||
                                                    entry.first.starts_with("LatMultiCurve."));
                  }) ||
      std::any_of(curves.begin(), curves.end(), [](const auto& entry) {
        return entry.first.starts_with("lat") && !entry.second.empty() &&
               std::all_of(entry.second.begin(), entry.second.end(), usable);
      });
  v["List_TireCompound.TireMod_FrictionScale"] = has_compound ? 1.0 : p.tire_mod_friction_scale;
  v["Data_Car.SteerMaxAngle"] = p.max_steer * kDegrees;
  v["Data_Car.BodyAeroLongitudinalDrag"] = p.aero_drag_long / kAero;
  v["Data_Car.BodyAeroLateralDragFront"] = p.aero_drag_lat_front / kAero;
  v["Data_Car.BodyAeroLateralDragRear"] = p.aero_drag_lat_rear / kAero;
  v["Data_Car.BodyAeroVerticalDrag"] = p.aero_drag_vert / kAero;
  v["Data_Car.BodyAeroForwardDownforceFront"] = p.aero_df_front / kAero;
  v["Data_Car.BodyAeroForwardDownforceRear"] = p.aero_df_rear / kAero;
  v["List_UpgradeBrakes.BrakeTorqueSlider"] = p.brake_torque_slider;
  v["List_UpgradeBrakes.BrakeBiasSlider"] = p.brake_bias_slider;
  for (int c = 0; c < 2; ++c) {
    const auto& lat = c == 0 ? p.lateral.light : p.lateral.heavy;
    const auto& lon = c == 0 ? p.longitudinal.light : p.longitudinal.heavy;
    car.curves["lat" + std::to_string(c)] = lat.values;
    car.curves["long" + std::to_string(c)] = lon.values;
  }
  v["LatMultiCurve.MaxSlip"] = p.lateral.light.max_slip;
  v["LongMultiCurve.MaxSlip"] = p.longitudinal.light.max_slip;
}

void seed_induction(const CarParams& p, const std::map<std::string, double>& values, cars::CarPhysics& car) {
  for (const auto& [key, value] : values) {
    if (usable(value) && (key.starts_with("List_UpgradeEngineTurbo") || key.starts_with("List_UpgradeEngineDSC.") ||
                          key.starts_with("List_UpgradeEngineCSC.")))
      return;
  }
  auto& v = car.values;
  if (p.has_turbo) {
    const std::string t = "List_UpgradeEngineTurboSingle.";
    v[t + "MinScale"] = p.boost_scale_min;
    v[t + "MaxScale"] = p.boost_scale_max;
    v[t + "MomentInertia"] = p.turbo_tau * 100;
    v[t + "PowerMinScale"] = p.turbo_power_min / 745.7;
    v[t + "PowerMaxScale"] = p.turbo_power_max / 745.7;
  }
  if (p.has_supercharger) {
    v["List_UpgradeEngineDSC.ZeroRPMScale"] = p.sc_scale_zero;
    v["List_UpgradeEngineDSC.RedlineRPMScale"] = p.sc_scale_redline;
  }
}

bool positive_key(std::string_view key) {
  if (key.starts_with("List_UpgradeDrivetrainTransmission.GearRatio") && !key.ends_with("GearRatio0")) return true;
  for (const auto suffix : {".Mass",
                            ".CMHeight",
                            ".BlockDimX",
                            ".BlockDimY",
                            ".BlockDimZ",
                            ".ModelWheelbase",
                            "TrackOuter",
                            "TireWidthMM",
                            "TireAspect",
                            "WheelDiameterIN",
                            ".MomentInertia",
                            ".FinalDriveRatio",
                            ".TorqueCurveMaxRPM",
                            ".RedlineRPM",
                            ".StallRPM",
                            ".MaxSlip",
                            ".DefSpringRate",
                            ".DefDampenBumpRate",
                            ".DefDampenReboundRate",
                            ".NumGears",
                            ".SteerMaxAngle",
                            ".SteerMaxAngleFiltered"}) {
    if (key.ends_with(suffix)) return true;
  }
  return false;
}

void overlay_tables(const std::map<std::string, double>& values,
                    const std::map<std::string, std::vector<double>>& curves, cars::CarPhysics& car) {
  for (const auto& [key, value] : values) {
    if (usable(value) && (!positive_key(key) || value > 0)) car.values[key] = value;
  }
  for (const auto& [name, samples] : curves) {
    if (!samples.empty() && std::all_of(samples.begin(), samples.end(), usable)) car.curves[name] = samples;
  }
}

void complete_tracks(const CarParams& fallback, const std::map<std::string, double>& values, cars::CarPhysics& car) {
  for (size_t a = 0; a < 2; ++a) {
    const std::string axle = a == 0 ? "Front" : "Rear";
    const std::string track_key = "Data_CarBody.Model" + axle + "TrackOuter";
    const auto it = values.find(track_key);
    if (it != values.end() && usable(it->second) && it->second > 0) continue;
    const double centre_track = fallback.wheel_centres[a * 2 + 1].x - fallback.wheel_centres[a * 2].x;
    car.values[track_key] = centre_track + car.get("Data_Car." + axle + "TireWidthMM") / 1000;
  }
}

void apply_column_aliases(const std::map<std::string, double>& values, cars::CarPhysics& car) {
  for (const auto& [source, target] :
       {std::pair{"List_TireCompound.TireFricWidthScale0", "List_TireCompound.TireFricScale0"},
        {"List_TireCompound.TireFricWidthScale1", "List_TireCompound.TireFricScale1"},
        {"Data_Car.DriveTypeID", "Data_Drivetrain.DrivetypeID"},
        {"Data_Drivetrain.DriveTypeID", "Data_Drivetrain.DrivetypeID"}}) {
    const auto canonical = values.find(target);
    if (canonical != values.end() && usable(canonical->second)) continue;
    const auto alias = values.find(source);
    if (alias != values.end() && usable(alias->second)) car.values[target] = alias->second;
  }
}

cars::PhysicsSettings catalog_settings(const cars::PhysicsSettings* supplied) {
  cars::PhysicsSettings result;
  result.values = {{"SteerFrictionClamp", 3.25},
                   {"NormRearSlipAngleToCountersteer", 50},
                   {"MaxForwardSpeedMphToAutoEnterReverse", 1.5 / 0.44704},
                   {"ShiftReversePause", 0.45}};
  if (supplied) {
    for (const auto& [key, value] : supplied->values) {
      if (!usable(value)) continue;
      // Honor explicit ShiftReversePause = 0.0 from title INIs; ignore negative values.
      if (key == "ShiftReversePause" && value < 0.0) continue;
      result.values[key] = value;
    }
  }
  return result;
}

void preserve_collision(const PhysicsRowInput& rows, CarParams& p) {
  if (!rows.collision_spheres.empty()) {
    p.body_collision.spheres.clear();
    for (const auto& sphere : rows.collision_spheres) {
      if (usable(sphere.centre.x) && usable(sphere.centre.y) && usable(sphere.centre.z) && usable(sphere.radius) &&
          sphere.radius > 0)
        p.body_collision.spheres.push_back(sphere);
    }
  }
  const auto& h = rows.body_half_extents;
  if (usable(h[0]) && usable(h[1]) && usable(h[2]) && h[0] > 0 && h[1] > 0 && h[2] > 0) {
    p.size = {2.0 * h[0], std::max(0.5, 2.0 * h[1] - p.sill_height), 2.0 * h[2]};
  }
}

void sanitize_result(const CarParams& fallback, CarParams& p) {
  for (auto [value, def] : {std::pair{&p.mass, fallback.mass},
                            {&p.gravity, fallback.gravity},
                            {&p.engine_inertia, fallback.engine_inertia},
                            {&p.wheel_inertia, fallback.wheel_inertia},
                            {&p.torque_scale, fallback.torque_scale},
                            {&p.idle_rpm, fallback.idle_rpm},
                            {&p.redline_rpm, fallback.redline_rpm},
                            {&p.torque_curve_max_rpm, fallback.torque_curve_max_rpm},
                            {&p.max_steer, fallback.max_steer},
                            {&p.max_steer_filtered, fallback.max_steer_filtered},
                            {&p.reverse_gear, fallback.reverse_gear},
                            {&p.final_drive, fallback.final_drive},
                            {&p.physics_hz, fallback.physics_hz},
                            {&p.clutch_max_torque, fallback.clutch_max_torque}}) {
    *value = positive(*value, def);
  }
  p.redline_rpm = std::max(p.redline_rpm, p.idle_rpm + 100);
  p.torque_curve_max_rpm = std::max(p.torque_curve_max_rpm, p.redline_rpm);
  for (size_t i = 0; i < p.gears.size(); ++i) p.gears[i] = positive(p.gears[i], 0.8);
  for (size_t i = 0; i < p.tyre_radius.size(); ++i) {
    p.tyre_radius[i] = positive(p.tyre_radius[i], fallback.tyre_radius[i]);
  }
  for (size_t a = 0; a < 2; ++a) {
    const size_t left = a * 2;
    const double track = p.wheel_centres[left + 1].x - p.wheel_centres[left].x;
    if (!(track > 0.2 && track < 5) || !(p.tyre_radius[left] > 0.05 && p.tyre_radius[left] < 2)) {
      for (size_t i = left; i < left + 2; ++i) {
        p.wheel_centres[i] = fallback.wheel_centres[i];
        p.tyre_radius[i] = fallback.tyre_radius[i];
      }
    }
    p.spring_rate[a] = positive(p.spring_rate[a], fallback.spring_rate[a]);
    p.bump_rate[a] = positive(p.bump_rate[a], fallback.bump_rate[a]);
    p.rebound_rate[a] = positive(p.rebound_rate[a], fallback.rebound_rate[a]);
  }
  p.inertia_box = {positive(p.inertia_box.x, fallback.inertia_box.x), positive(p.inertia_box.y, fallback.inertia_box.y),
                   positive(p.inertia_box.z, fallback.inertia_box.z)};
  p.size = {positive(p.size.x, fallback.size.x), positive(p.size.y, fallback.size.y),
            positive(p.size.z, fallback.size.z)};
  p.centre_of_mass.y = positive(p.centre_of_mass.y, fallback.centre_of_mass.y);
}

}  // namespace

CarParams build_car_params_from_catalog_tables(const PhysicsRowInput& rows, const std::map<std::string, double>& values,
                                               const std::map<std::string, std::vector<double>>& curves,
                                               const cars::PhysicsSettings* settings, std::string* note_out) {
  PhysicsRowInput safe_rows = rows;
  if (!std::all_of(safe_rows.torque_curve.begin(), safe_rows.torque_curve.end(), usable))
    safe_rows.torque_curve.clear();
  CarParams p = build_car_params_from_rows(safe_rows);
  const CarParams fallback = p;
  cars::CarPhysics car;
  car.car_id = rows.car_id;
  car.media_name = rows.car_media_name;
  seed_geometry(rows, p, car);
  seed_powertrain(p, car);
  seed_chassis(p, values, curves, car);
  seed_induction(p, values, car);
  overlay_tables(values, curves, car);
  apply_column_aliases(values, car);
  complete_tracks(fallback, values, car);
  geometry_from_physics(car, p);
  std::vector<std::string> notes;
  apply_physics(car, catalog_settings(settings), p, note_out ? &notes : nullptr);
  const auto shift = values.find("List_UpgradeDrivetrainTransmission.GearShiftTime");
  const bool db_shift = shift != values.end() && usable(shift->second) && shift->second >= 0;
  if (p.gears.size() >= 7 && !db_shift && !(rows.gear_shift_time > 0)) {
    p.gear_shift_time = 0.06;
    p.clutch_in_time = 0.04;
    p.clutch_out_time = 0.08;
  }
  if (!car.curve("MAXData.CollSpheres")) preserve_collision(rows, p);
  sanitize_result(fallback, p);
  if (note_out) *note_out = car.media_name + " catalog tables; fallbacks=" + std::to_string(notes.size());
  return p;
}

}  // namespace drive
