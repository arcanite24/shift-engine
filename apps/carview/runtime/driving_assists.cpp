#include "runtime/driving_assists.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "drive/driving_line.h"
#include "runtime/replay_internal.h"
#include "shift/core/string_utils.h"

namespace carview {
using namespace replay_detail;
using shift::core::lower_ascii;

namespace {

struct DrivingAssistsRuntime {
  const race::IRacingLineProvider* line = nullptr;
  const race::AiLinePoint* points = nullptr;
  size_t point_count = 0;
  bool closed = false;
  SampledPolyline poly;

  const SampledPolyline& sampled_line(const race::IRacingLineProvider& provider) {
    const auto& ai = provider.ai_line();
    const bool next_closed = provider.is_closed_circuit() || ai.closed;
    if (line != &provider || points != ai.points.data() || point_count != ai.points.size() || closed != next_closed) {
      poly = SampledPolyline::build(provider);
      line = &provider;
      points = ai.points.data();
      point_count = ai.points.size();
      closed = next_closed;
    }
    return poly;
  }
};

void apply_line_lookahead_assists(const DrivingAssistsConfig& cfg, const drive::Vehicle& vehicle,
                                  const race::IRacingLineProvider& line, double speed, double abs_speed,
                                  drive::Input& io_input, AssistTelemetry& tel) {
  thread_local DrivingAssistsRuntime runtime;
  const SampledPolyline& poly = runtime.sampled_line(line);
  if (poly.empty()) return;

  const drive::Vec3 pos = vehicle.position();
  const double s0 = poly.project_xz(pos.x, pos.z);
  const double horizon_m = std::clamp(abs_speed * abs_speed / 16.0 + 35.0, 50.0, 240.0);
  constexpr double kStepM = 5.0;
  constexpr double kBrakeDecel = 10.5;
  double min_allowed = 95.0;

  for (double d = 5.0; d <= horizon_m; d += kStepM) {
    const double s = s0 + d;
    if (!poly.closed && s > poly.total_length) break;
    const double kappa = std::fabs(poly.curvature_at(s, 9.0));
    const double v_corner = (kappa > 1e-4) ? std::clamp(std::sqrt(10.0 / kappa), 14.0, 95.0) : 95.0;
    const double v_entry = std::sqrt(v_corner * v_corner + 2.0 * kBrakeDecel * std::max(0.0, d - 6.0));
    min_allowed = std::min(min_allowed, v_entry);
  }

  tel.target_corner_speed_mps = std::clamp(min_allowed, 14.0, 95.0);
  if (cfg.autobrake && speed > tel.target_corner_speed_mps + 1.0) {
    const double overspeed = speed - tel.target_corner_speed_mps;
    const double demand = std::clamp(overspeed / 7.5, 0.15, 1.0);
    io_input.brake = std::max(io_input.brake, demand);
    io_input.throttle = std::min(io_input.throttle, std::clamp(1.0 - demand * 1.4, 0.0, 1.0));
    io_input.has_auto_brake_target = true;
    io_input.auto_brake_target_speed = tel.target_corner_speed_mps;
    tel.autobrake_active = true;
  }

  if (cfg.steering_mode == SteeringAssistMode::kAssisted) {
    const auto ev = poly.evaluate(s0);
    const drive::Vec3 fwd = drive::rotate(vehicle.orientation(), {0.0, 0.0, 1.0});
    double heading_err = std::atan2(ev.tx, ev.tz) - std::atan2(fwd.x, fwd.z);
    while (heading_err > kPi) heading_err -= kTwoPi;
    while (heading_err < -kPi) heading_err += kTwoPi;
    const double lat_off = (pos.x - ev.x) * ev.tz + (pos.z - ev.z) * (-ev.tx);
    io_input.has_assist_lane = true;
    io_input.assist_heading_error_rad = heading_err;
    io_input.assist_lateral_offset_m = lat_off;
  }
}

void apply_legacy_wheel_assists(const DrivingAssistsConfig& cfg, const drive::Vehicle& vehicle, double speed,
                                double abs_speed, drive::Input& io_input, AssistTelemetry& tel) {
  const auto& wheels = vehicle.wheels();
  const auto& params = vehicle.params();

  if (cfg.abs && io_input.brake > 0.05 && abs_speed > 2.5) {
    double max_lock_excess = 0.0;
    for (int i = 0; i < drive::kWheels; ++i) {
      const auto& w = wheels[size_t(i)];
      if (w.slip_ratio < -0.85) max_lock_excess = std::max(max_lock_excess, (-w.slip_ratio) - 0.85);
      const double radius = std::max(0.20, params.tyre_radius[size_t(i)]);
      if (w.contact && speed > 4.0) {
        const double lock_ratio = 1.0 - ((w.omega * radius) / std::max(1.0, speed));
        if (lock_ratio > 0.25) max_lock_excess = std::max(max_lock_excess, (lock_ratio - 0.25) * 1.5);
      }
    }
    if (vehicle.abs_active()) max_lock_excess = std::max(max_lock_excess, 0.35);
    if (max_lock_excess > 0.0) {
      io_input.brake *= std::clamp(1.0 - 0.55 * max_lock_excess, 0.35, 0.92);
      tel.abs_active = true;
    }
  }

  if (cfg.tcs && io_input.throttle > 0.05) {
    double max_spin_excess = 0.0;
    for (int i = 0; i < drive::kWheels; ++i) {
      const bool is_driven = (params.layout == drive::CarParams::Layout::kAll) ||
                             (params.layout == drive::CarParams::Layout::kFront && i < 2) ||
                             (params.layout == drive::CarParams::Layout::kRear && i >= 2);
      if (!is_driven) continue;
      const auto& w = wheels[size_t(i)];
      if (w.slip_ratio > 0.85) max_spin_excess = std::max(max_spin_excess, w.slip_ratio - 0.85);
      const double radius = std::max(0.20, params.tyre_radius[size_t(i)]);
      if (w.contact) {
        const double wheel_v = w.omega * radius;
        const double ref_v = std::max(2.5, abs_speed);
        if (wheel_v > ref_v * 1.20) max_spin_excess = std::max(max_spin_excess, (wheel_v / ref_v) - 1.20);
      }
    }
    if (vehicle.tcs_active()) max_spin_excess = std::max(max_spin_excess, 0.35);
    if (max_spin_excess > 0.0) {
      io_input.throttle *= std::clamp(1.0 - 0.65 * max_spin_excess, 0.15, 0.90);
      tel.tcs_active = true;
    }
  }

  if (cfg.stm && speed > 5.0) {
    const drive::Vec3 v_local = drive::rotate_inverse(vehicle.orientation(), vehicle.velocity());
    const drive::Vec3 ang_local = drive::rotate_inverse(vehicle.orientation(), vehicle.angular_velocity());
    const double yaw_rate = ang_local.y;
    const double beta = std::atan2(v_local.x, std::max(1.5, std::fabs(v_local.z)));
    const double wheelbase = std::clamp(std::fabs(params.wheel_centres[0].z - params.wheel_centres[2].z), 1.8, 4.0);
    const double expected_yaw = (v_local.z / wheelbase) * std::tan(std::clamp(vehicle.steer_angle(), -0.7, 0.7));
    const double yaw_excess = std::fabs(yaw_rate - expected_yaw);
    const double abs_beta = std::fabs(beta);
    if (abs_beta > 0.14 || yaw_excess > 0.55 || vehicle.stm_active()) {
      const double severity = std::clamp(std::max((abs_beta - 0.14) / 0.35, (yaw_excess - 0.55) / 1.20), 0.15, 1.0);
      io_input.steer = std::clamp(io_input.steer + std::clamp(-yaw_rate * 0.25 + beta * 0.65, -0.45, 0.45), -1.0, 1.0);
      io_input.throttle *= std::clamp(1.0 - 0.55 * severity, 0.25, 1.0);
      if (abs_beta > 0.22 || yaw_excess > 1.10) io_input.brake = std::max(io_input.brake, 0.25 * severity);
      tel.stm_active = true;
    }
  }
}

struct RibbonSampleNode {
  double rel_s = 0.0;
  double abs_s = 0.0;
  SampledPolyline::Eval eval{};
  double target_v = 95.0;
  bool visible = false;
};

std::array<float, 4> evaluate_ribbon_rgba(double speed, const RibbonSampleNode& n, double behind_m, double lookahead,
                                          SuggestedLineMode mode) {
  const drive::DrivingLineMode dl_mode =
      (mode == SuggestedLineMode::kBrakingOnly) ? drive::DrivingLineMode::kBrakingOnly : drive::DrivingLineMode::kFull;
  const drive::DrivingLineColor col = drive::driving_line_color(n.target_v, speed, dl_mode);
  const float fade_in = smoothstep_f(static_cast<float>((n.rel_s + behind_m) / 12.0));
  const float fade_out = smoothstep_f(static_cast<float>((lookahead - n.rel_s) / 35.0));
  const float alpha = (float(col.a) / 255.0f) * fade_in * fade_out;
  return {float(col.r) / 255.0f, float(col.g) / 255.0f, float(col.b) / 255.0f, alpha};
}

}  // namespace

DrivingAssistsConfig DrivingAssistsConfig::assists_preset(std::string_view name) {
  const std::string key = lower_ascii(name);
  DrivingAssistsConfig cfg{};
  if (key == "sim" || key == "simulation" || key == "hard" || key == "expert") {
    cfg.abs = false;
    cfg.tcs = false;
    cfg.stm = false;
    cfg.autobrake = false;
    cfg.set_shifting_mode(ShiftingMode::kManualWithClutch);
    cfg.suggested_line = SuggestedLineMode::kOff;
    cfg.steering_mode = SteeringAssistMode::kSimulation;
    cfg.damage_mode = DamageMode::kSimulation;
    cfg.rewind_enabled = false;
    cfg.ai_difficulty = 6;
    return cfg;
  }
  if (key == "easy" || key == "beginner" || key == "novice") {
    cfg.abs = true;
    cfg.tcs = true;
    cfg.stm = true;
    cfg.autobrake = true;
    cfg.set_shifting_mode(ShiftingMode::kAutomatic);
    cfg.suggested_line = SuggestedLineMode::kFull;
    cfg.steering_mode = SteeringAssistMode::kAssisted;
    cfg.damage_mode = DamageMode::kNone;
    cfg.rewind_enabled = true;
    cfg.ai_difficulty = 0;
    return cfg;
  }
  cfg.abs = true;
  cfg.tcs = true;
  cfg.stm = false;
  cfg.autobrake = false;
  cfg.set_shifting_mode(ShiftingMode::kAutomatic);
  cfg.suggested_line = SuggestedLineMode::kFull;
  cfg.steering_mode = SteeringAssistMode::kNormal;
  cfg.damage_mode = DamageMode::kCosmetic;
  cfg.rewind_enabled = true;
  cfg.ai_difficulty = 3;
  return cfg;
}

DrivingAssistsConfig assists_preset(std::string_view name) {
  return DrivingAssistsConfig::assists_preset(name);
}

int difficulty_cr_bonus_pct(const DrivingAssistsConfig& cfg) {
  int bonus = 0;
  if (!cfg.abs) bonus += 10;
  if (!cfg.tcs) bonus += 10;
  if (!cfg.stm) bonus += 10;
  if (!cfg.autobrake) bonus += 15;
  if (cfg.suggested_line == SuggestedLineMode::kBrakingOnly)
    bonus += 5;
  else if (cfg.suggested_line == SuggestedLineMode::kOff)
    bonus += 10;
  return bonus;
}

AssistTelemetry apply_driving_assists(const DrivingAssistsConfig& cfg, const drive::Vehicle& vehicle,
                                      const race::IRacingLineProvider* line, drive::Input& io_input) {
  AssistTelemetry tel{};
  const double speed = vehicle.speed();
  const double abs_speed = std::fabs(speed);

  io_input.clutch = std::clamp(io_input.clutch, 0.0, 1.0);
  if (cfg.effective_shifting_mode() != ShiftingMode::kManualWithClutch) {
    io_input.clutch = 0.0;
  }

  if (line != nullptr) {
    apply_line_lookahead_assists(cfg, vehicle, *line, speed, abs_speed, io_input, tel);
  }

  const drive::VehicleAssists expected_va = cfg.to_vehicle_assists();
  const drive::VehicleAssists& actual_va = vehicle.assists();
  const bool native_wired =
      (actual_va.braking == expected_va.braking && actual_va.traction_control == expected_va.traction_control &&
       actual_va.stability_control == expected_va.stability_control && actual_va.steering == expected_va.steering &&
       actual_va.shifting == expected_va.shifting);
  if (native_wired) {
    tel.abs_active = (cfg.abs || cfg.autobrake) && vehicle.abs_active();
    tel.tcs_active = cfg.tcs && vehicle.tcs_active();
    tel.stm_active = cfg.stm && vehicle.stm_active();
  } else {
    if (!io_input.linear_steer && std::fabs(io_input.steer) > 1e-6) {
      if (cfg.steering_mode == SteeringAssistMode::kNormal) {
        const double t = std::clamp((abs_speed - 18.0) / 67.0, 0.0, 1.0);
        io_input.steer *= (1.0 - 0.25 * t * t * (3.0 - 2.0 * t));
      } else if (cfg.steering_mode == SteeringAssistMode::kAssisted) {
        const double t = std::clamp((abs_speed - 12.0) / 63.0, 0.0, 1.0);
        io_input.steer *= (1.0 - 0.42 * t * t * (3.0 - 2.0 * t));
      }
    }
    apply_legacy_wheel_assists(cfg, vehicle, speed, abs_speed, io_input, tel);
  }

  io_input.throttle = std::clamp(io_input.throttle, 0.0, 1.0);
  io_input.brake = std::clamp(io_input.brake, 0.0, 1.0);
  io_input.steer = std::clamp(io_input.steer, -1.0, 1.0);
  return tel;
}

RacingLineMesh build_3d_racing_line_ribbon(const race::IRacingLineProvider& line, const std::array<float, 3>& car_pos,
                                           double car_speed_mps, SuggestedLineMode mode,
                                           const std::function<bool(double, double, double&)>& sample_ground_y,
                                           double lookahead_m, double step_m) {
  RacingLineMesh mesh{};
  if (mode == SuggestedLineMode::kOff) return mesh;
  const SampledPolyline poly = SampledPolyline::build(line);
  if (poly.empty()) return mesh;

  const double ds = std::max(0.5, std::isfinite(step_m) ? step_m : 3.0);
  const double lookahead = std::max(10.0, std::isfinite(lookahead_m) ? lookahead_m : 260.0);
  constexpr double kBehindM = 10.0;
  constexpr double kExtraBrakeLookaheadM = 160.0;
  constexpr double kBrakeDecel = 11.5;
  constexpr float kHalfWidthM = 0.55f;
  constexpr float kLiftY = 0.07f;

  const double s_car = poly.project_xz(double(car_pos[0]), double(car_pos[2]));
  std::vector<RibbonSampleNode> nodes;
  nodes.reserve(static_cast<size_t>((kBehindM + lookahead + kExtraBrakeLookaheadM) / ds) + 4);

  for (double rel_s = -kBehindM; rel_s <= lookahead + kExtraBrakeLookaheadM + 1e-6; rel_s += ds) {
    const double raw_s = s_car + rel_s;
    if (!poly.closed) {
      if (raw_s < 0.0) continue;
      if (raw_s > poly.total_length) break;
    }
    const double wrapped_s = poly.normalize_s(raw_s);
    const double kappa = std::fabs(poly.curvature_at(wrapped_s, 10.0));
    const double v_corner = (kappa > 1e-4) ? std::sqrt(10.5 / kappa) : 95.0;
    nodes.push_back(RibbonSampleNode{rel_s, raw_s, poly.evaluate(wrapped_s), std::clamp(v_corner, 14.0, 95.0),
                                     rel_s <= lookahead + 1e-6});
  }
  if (nodes.size() < 2) return mesh;

  for (size_t i = nodes.size() - 1; i-- > 0;) {
    const double seg_ds = std::max(0.1, nodes[i + 1].rel_s - nodes[i].rel_s);
    const double next_v = nodes[i + 1].target_v;
    const double brake_v = std::sqrt(next_v * next_v + 2.0 * kBrakeDecel * seg_ds);
    nodes[i].target_v = std::clamp(std::min(nodes[i].target_v, brake_v), 14.0, 95.0);
  }

  size_t visible_count = 0;
  while (visible_count < nodes.size() && nodes[visible_count].visible) ++visible_count;
  if (visible_count < 2) return mesh;

  mesh.vertices.reserve(visible_count * 2);
  mesh.indices.reserve((visible_count - 1) * 6);
  const double speed = std::max(0.0, std::isfinite(car_speed_mps) ? car_speed_mps : 0.0);
  std::vector<float> node_alpha(visible_count, 0.0f);

  for (size_t i = 0; i < visible_count; ++i) {
    const auto& n = nodes[i];
    double gy = n.eval.y;
    if (sample_ground_y) {
      double sampled = gy;
      if (sample_ground_y(n.eval.x, n.eval.z, sampled) && std::isfinite(sampled)) gy = sampled;
    }
    const float y = static_cast<float>(gy) + kLiftY;
    const auto rgba = evaluate_ribbon_rgba(speed, n, kBehindM, lookahead, mode);
    node_alpha[i] = rgba[3];

    const float rx = static_cast<float>(n.eval.tz) * kHalfWidthM;
    const float rz = static_cast<float>(-n.eval.tx) * kHalfWidthM;
    const float cx = static_cast<float>(n.eval.x);
    const float cz = static_cast<float>(n.eval.z);
    mesh.vertices.push_back(RacingLineVertex{{cx - rx, y, cz - rz}, rgba});
    mesh.vertices.push_back(RacingLineVertex{{cx + rx, y, cz + rz}, rgba});
  }

  for (size_t i = 0; i + 1 < visible_count; ++i) {
    if (mode == SuggestedLineMode::kBrakingOnly && node_alpha[i] <= 1e-4f && node_alpha[i + 1] <= 1e-4f) continue;
    const uint32_t base = static_cast<uint32_t>(i * 2);
    mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 3, base, base + 3, base + 2});
  }
  return mesh;
}

void build_fallback_pit_splines(const race::IRacingLineProvider& line, std::vector<std::array<float, 3>>& out_pit_in,
                                std::vector<std::array<float, 3>>& out_pit_out) {
  out_pit_in.clear();
  out_pit_out.clear();
  if (const race::PitLaneData* pit = line.pit_lane(); pit && pit->valid()) {
    const auto& src_in = !pit->pit_in.empty() ? pit->pit_in : pit->entrance_spline;
    const auto& src_out = !pit->pit_out.empty() ? pit->pit_out : pit->exit_spline;
    if (!src_in.empty() && !src_out.empty()) {
      out_pit_in = src_in;
      out_pit_out = src_out;
      return;
    }
  }

  const SampledPolyline poly = SampledPolyline::build(line);
  if (poly.empty()) return;

  constexpr float kPitLateralOffsetM = 7.5f;
  const double half_span = std::min(120.0, std::max(30.0, poly.total_length * 0.22));
  const double box_s = poly.closed ? 0.0 : std::min(half_span, poly.total_length * 0.5);
  const int steps = 20;
  out_pit_in.reserve(static_cast<size_t>(steps + 1));
  out_pit_out.reserve(static_cast<size_t>(steps + 1));

  for (int i = 0; i <= steps; ++i) {
    const float u = static_cast<float>(i) / static_cast<float>(steps);
    const auto ev = poly.evaluate(poly.normalize_s(box_s - half_span * (1.0 - double(u))));
    const float lat = kPitLateralOffsetM * smoothstep_f(std::min(1.0f, u * 1.45f));
    out_pit_in.push_back({static_cast<float>(ev.cx) + static_cast<float>(ev.tz) * lat, static_cast<float>(ev.cy),
                          static_cast<float>(ev.cz) + static_cast<float>(-ev.tx) * lat});
  }
  for (int i = 0; i <= steps; ++i) {
    const float u = static_cast<float>(i) / static_cast<float>(steps);
    const auto ev = poly.evaluate(poly.normalize_s(box_s + half_span * double(u)));
    const float lat = kPitLateralOffsetM * (1.0f - smoothstep_f(std::max(0.0f, (u - 0.35f) / 0.65f)));
    out_pit_out.push_back({static_cast<float>(ev.cx) + static_cast<float>(ev.tz) * lat, static_cast<float>(ev.cy),
                           static_cast<float>(ev.cz) + static_cast<float>(-ev.tx) * lat});
  }
}

PitBannerInfo format_pit_banner(const drive::PitStopController& pit, const drive::ConsumablesState& cons) {
  PitBannerInfo info{};
  if (pit.state == drive::PitState::kOnTrack) return info;

  info.visible = true;
  const int limit_kmh = static_cast<int>(std::lround(pit.pit_speed_limit_ms * 3.6));
  const int fuel_pct = static_cast<int>(std::lround(cons.fuel_fraction() * 100.0));
  const int tyre_life_pct = static_cast<int>(std::lround((1.0 - std::clamp(cons.max_tyre_wear(), 0.0, 1.0)) * 100.0));
  char buf[192];

  switch (pit.state) {
    case drive::PitState::kPitEntry:
      info.title = "PIT LANE ENTRY";
      std::snprintf(buf, sizeof(buf), "LIMITER %d KM/H  |  FUEL %d%%  |  TYRES %d%%", limit_kmh, fuel_pct,
                    tyre_life_pct);
      info.detail = buf;
      break;
    case drive::PitState::kPitServicing: {
      const double dur = std::max(0.1, pit.service_duration_s);
      const double rem = std::clamp(pit.service_timer_s, 0.0, dur);
      info.title = "PIT SERVICE IN PROGRESS";
      std::snprintf(buf, sizeof(buf), "TYRES + FUEL + REPAIRS  |  %.1fs REMAINING", rem);
      info.detail = buf;
      info.progress_01 = static_cast<float>(std::clamp(1.0 - rem / dur, 0.0, 1.0));
      break;
    }
    case drive::PitState::kPitExit:
      info.title = "PIT LANE EXIT";
      std::snprintf(buf, sizeof(buf), "LIMITER %d KM/H  |  FUEL %d%%  |  STOPS %u", limit_kmh, fuel_pct,
                    pit.stops_completed);
      info.detail = buf;
      info.progress_01 = 1.0f;
      break;
    case drive::PitState::kOnTrack:
      info.visible = false;
      break;
  }
  return info;
}

}  // namespace carview
