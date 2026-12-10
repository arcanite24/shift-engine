#include "race/race_director.h"

#include <algorithm>
#include <cmath>
#include <numeric>

#include "race/session.h"

namespace race {
namespace {

constexpr double kPi = 3.14159265358979323846;

double dist_xz(const AiLinePoint& a, const AiLinePoint& b) {
  return std::hypot(double(b.x - a.x), double(b.z - a.z));
}

void fit_gate_to_road(CheckpointGate& gate, const AiLinePoint& a, const AiLinePoint& b, double alpha) {
  const double lx = std::lerp(double(a.lx), double(b.lx), alpha);
  const double lz = std::lerp(double(a.lz), double(b.lz), alpha);
  const double width = std::hypot(lx, lz);
  const double alignment = lx * gate.dir_z - lz * gate.dir_x;
  // Follow the OWT cross section through bends, when consistent with route travel.
  if (width > 1e-6 && std::abs(alignment) >= width * 0.5) {
    const double scale = std::copysign(1.0, alignment) / width;
    gate.dir_x = -lz * scale;
    gate.dir_z = lx * scale;
  }
  gate.half_width_m = std::max(gate.half_width_m, width + 1.0);  // Allow a metre at the road edge.
}

template <typename Pt>
std::vector<CheckpointGate> build_gates_impl(const std::vector<Pt>& spline, double spacing_m, double half_width_m,
                                             bool closed) {
  std::vector<CheckpointGate> gates;
  const size_t n = spline.size();
  if (n < 2) return gates;

  const double step_m = std::max(10.0, spacing_m);
  const double hw = std::max(2.0, half_width_m);

  std::vector<double> cum(n, 0.0);
  for (size_t i = 1; i < n; ++i) {
    cum[i] = cum[i - 1] +
             std::hypot(double(spline[i].x) - double(spline[i - 1].x), double(spline[i].z) - double(spline[i - 1].z));
  }
  const double closing_seg =
      closed ? std::hypot(double(spline[0].x) - double(spline[n - 1].x), double(spline[0].z) - double(spline[n - 1].z))
             : 0.0;
  const double total_len = cum.back() + closing_seg;
  if (total_len < 1e-3) return gates;

  auto sample_at = [&](double s, bool is_finish) -> CheckpointGate {
    double clamped_s = closed ? std::fmod(s, total_len) : std::clamp(s, 0.0, total_len);
    if (clamped_s < 0.0) clamped_s += total_len;

    size_t i0 = 0;
    size_t i1 = 1;
    double alpha = 0.0;
    if (closed && clamped_s >= cum.back() && closing_seg > 1e-6) {
      i0 = n - 1;
      i1 = 0;
      alpha = std::clamp((clamped_s - cum.back()) / closing_seg, 0.0, 1.0);
    } else {
      auto it = std::upper_bound(cum.begin(), cum.end(), clamped_s);
      if (it == cum.begin()) {
        i0 = 0;
        i1 = 1;
        alpha = 0.0;
      } else if (it == cum.end()) {
        i0 = n - 2;
        i1 = n - 1;
        alpha = 1.0;
      } else {
        i1 = size_t(std::distance(cum.begin(), it));
        i0 = i1 - 1;
        const double seg = std::max(1e-9, cum[i1] - cum[i0]);
        alpha = std::clamp((clamped_s - cum[i0]) / seg, 0.0, 1.0);
      }
    }

    const double x0 = double(spline[i0].x);
    const double y0 = double(spline[i0].y);
    const double z0 = double(spline[i0].z);
    const double x1 = double(spline[i1].x);
    const double y1 = double(spline[i1].y);
    const double z1 = double(spline[i1].z);

    const double tx = x1 - x0;
    const double tz = z1 - z0;
    const double tlen = std::hypot(tx, tz);
    CheckpointGate g{};
    g.index = uint32_t(gates.size());
    g.x = std::lerp(x0, x1, alpha);
    g.y = std::lerp(y0, y1, alpha);
    g.z = std::lerp(z0, z1, alpha);
    g.dir_x = tlen > 1e-6 ? tx / tlen : 0.0;
    g.dir_z = tlen > 1e-6 ? tz / tlen : 1.0;
    g.half_width_m = hw;
    if constexpr (requires(const Pt& p) { p.lx; }) fit_gate_to_road(g, spline[i0], spline[i1], alpha);
    g.is_finish = is_finish;
    return g;
  };

  for (double s = step_m; s <= total_len - step_m * 0.35; s += step_m) {
    gates.push_back(sample_at(s, false));
  }
  gates.push_back(sample_at(closed ? 0.0 : total_len, true));
  return gates;
}

struct GateEval {
  double s1 = 0.0;
  double lat1 = 0.0;
  double cross_lat = 1e9;
  bool crossed_forward = false;
  bool crossed_backward = false;
  bool passed_cleanly = false;
};

GateEval evaluate_gate(const CheckpointGate& g, double x0, double z0, double x1, double z1) {
  GateEval e{};
  const double fx = g.dir_x;
  const double fz = g.dir_z;
  const double rx = fz;
  const double rz = -fx;

  const double s0 = (x0 - g.x) * fx + (z0 - g.z) * fz;
  e.s1 = (x1 - g.x) * fx + (z1 - g.z) * fz;
  e.lat1 = std::fabs((x1 - g.x) * rx + (z1 - g.z) * rz);

  e.crossed_forward = s0 <= 0.0 && e.s1 >= 0.0 && e.s1 - s0 > 1e-6;
  e.crossed_backward = s0 >= 0.0 && e.s1 <= 0.0 && s0 - e.s1 > 1e-6;
  if (e.crossed_forward || e.crossed_backward) {
    const double t = -s0 / (e.s1 - s0);
    const double cx = x0 + (x1 - x0) * t;
    const double cz = z0 + (z1 - z0) * t;
    e.cross_lat = std::fabs((cx - g.x) * rx + (cz - g.z) * rz);
    e.passed_cleanly = e.crossed_forward && e.cross_lat <= g.half_width_m;
  }
  return e;
}

double eval_normalized_torque(const drive::CarParams& p, double rpm) {
  const double r = std::max(0.0, rpm);
  if (p.torque_curve.empty()) {
    if (r < 2000.0) return 0.6 + 0.4 * (r / 2000.0);
    if (r > 5500.0) {
      const double denom = std::max(1.0, p.redline_rpm - 5500.0);
      const double t = std::clamp((r - 5500.0) / denom, 0.0, 1.0);
      return 1.0 - 0.3 * t;
    }
    return 1.0;
  }
  const double slots =
      p.torque_curve_slots > 0.0 ? p.torque_curve_slots : double(std::max<size_t>(1, p.torque_curve.size() - 1));
  const double step_rpm = std::max(1.0, p.torque_curve_max_rpm / std::max(1.0, slots));
  const double x = r / step_rpm;
  const size_t last = p.torque_curve.size() - 1;
  if (x >= double(last)) return p.torque_curve[last];
  const size_t idx = size_t(x);
  const double frac = x - double(idx);
  return p.torque_curve[idx] + (p.torque_curve[idx + 1] - p.torque_curve[idx]) * frac;
}

}  // namespace

AiDifficultyTuning ai_difficulty_tuning(AiDifficultyTier tier) {
  switch (tier) {
    case AiDifficultyTier::kNewRacer:
      return {0.78, 0.74, 0.68, 0.55};
    case AiDifficultyTier::kInexperienced:
      return {0.83, 0.79, 0.74, 0.64};
    case AiDifficultyTier::kAverage:
      return {0.88, 0.85, 0.80, 0.73};
    case AiDifficultyTier::kAboveAverage:
      return {0.93, 0.90, 0.86, 0.82};
    case AiDifficultyTier::kHighlySkilled:
      return {0.98, 0.95, 0.91, 0.89};
    case AiDifficultyTier::kExpert:
      return {1.02, 0.99, 0.95, 0.94};
    case AiDifficultyTier::kPro:
      return {1.05, 1.02, 0.98, 0.98};
    case AiDifficultyTier::kUnbeatable:
      return {1.08, 1.05, 1.00, 1.00};
  }
  return {0.93, 0.90, 0.86, 0.82};
}

std::vector<CheckpointGate> build_checkpoint_gates_from_spline(const std::vector<SplinePoint>& spline, double spacing_m,
                                                               double half_width_m, bool closed) {
  return build_gates_impl(spline, spacing_m, half_width_m, closed);
}

std::vector<CheckpointGate> build_checkpoint_gates_from_spline(const std::vector<AiLinePoint>& spline, double spacing_m,
                                                               double half_width_m, bool closed) {
  return build_gates_impl(spline, spacing_m, half_width_m, closed);
}

std::vector<CheckpointGate> RaceDirector::build_checkpoint_gates_from_spline(const std::vector<SplinePoint>& spline,
                                                                             double spacing_m, double half_width_m,
                                                                             bool closed) {
  return build_gates_impl(spline, spacing_m, half_width_m, closed);
}

std::vector<CheckpointGate> RaceDirector::build_checkpoint_gates_from_spline(const std::vector<AiLinePoint>& spline,
                                                                             double spacing_m, double half_width_m,
                                                                             bool closed) {
  return build_gates_impl(spline, spacing_m, half_width_m, closed);
}

void RaceDirector::configure(const IRacingLineProvider& line_provider, const RaceRulesConfig& rules, size_t car_count) {
  rules_ = rules;
  points_ = line_provider.ai_line().points;
  closed_ = line_provider.is_closed_circuit();
  lap_length_m_ = std::max(10.0, line_provider.lap_length_m());
  phase_ = RacePhase::kRacing;
  countdown_timer_s_ = 0.0;
  race_clock_s_ = 0.0;
  checkpoint_gates_.clear();
  checkpoint_gate_s_.clear();
  finish_order_.clear();

  cum_s_.assign(points_.size(), 0.0);
  for (size_t i = 1; i < points_.size(); ++i) {
    cum_s_[i] = cum_s_[i - 1] + dist_xz(points_[i - 1], points_[i]);
  }

  drive::Vec3 default_cp_pos{};
  double default_cp_yaw = 0.0;
  const bool has_start_spline = points_.size() >= 2;
  if (has_start_spline) {
    default_cp_pos = {double(points_[0].x), double(points_[0].y), double(points_[0].z)};
    default_cp_yaw = std::atan2(double(points_[1].x - points_[0].x), double(points_[1].z - points_[0].z));
  }

  racers_.clear();
  racers_.resize(car_count);
  checkpoint_tracking_.assign(car_count, RacerCheckpointTracking{});
  for (size_t i = 0; i < car_count; ++i) {
    racers_[i].car_index = i;
    racers_[i].is_player = (i == 0);
    racers_[i].label = (i == 0) ? "PLAYER" : ("AI_" + std::to_string(i));
    racers_[i].lap = 1;
    racers_[i].position = uint32_t(i + 1);
    racers_[i].last_valid_checkpoint_pos = default_cp_pos;
    racers_[i].last_valid_checkpoint_yaw = default_cp_yaw;
    checkpoint_tracking_[i].has_last_valid_checkpoint = has_start_spline;
  }
}

std::vector<GridSlotPose> RaceDirector::build_starting_grid(size_t car_count, double row_spacing_m,
                                                            double lateral_offset_m) const {
  std::vector<GridSlotPose> slots;
  slots.reserve(car_count);
  if (points_.size() < 4) {
    for (size_t i = 0; i < car_count; ++i) {
      const double row = double(i / 2);
      const double side = (i % 2 == 0) ? -lateral_offset_m : lateral_offset_m;
      slots.push_back(GridSlotPose{side, 0.0, -row * row_spacing_m, 0.0, 0});
    }
    return slots;
  }

  const size_t n = points_.size();
  for (size_t i = 0; i < car_count; ++i) {
    // Place pole car ~20 m forward of index 0, subsequent cars staggered backward along spline.
    const double back_m = double(i) * (row_spacing_m * 0.65);
    size_t idx = 0;
    if (closed_) {
      double target_s = lap_length_m_ - std::fmod(back_m, lap_length_m_);
      if (target_s >= lap_length_m_ - 1e-3) target_s = 0.0;
      auto it = std::lower_bound(cum_s_.begin(), cum_s_.end(), target_s);
      idx = (it == cum_s_.end()) ? 0 : size_t(std::distance(cum_s_.begin(), it));
    } else {
      const double target_s = std::max(0.0, double(car_count - 1 - i) * (row_spacing_m * 0.65));
      auto it = std::lower_bound(cum_s_.begin(), cum_s_.end(), target_s);
      idx = (it == cum_s_.end()) ? (n - 1) : size_t(std::distance(cum_s_.begin(), it));
    }
    const size_t next_idx = (idx + 1 < n) ? (idx + 1) : (closed_ ? 0 : idx);
    const auto& p0 = points_[idx];
    const auto& p1 = points_[next_idx];
    const double tx = double(p1.x - p0.x);
    const double tz = double(p1.z - p0.z);
    const double tlen = std::max(1e-6, std::hypot(tx, tz));
    const double heading = std::atan2(tx, tz);
    // Left unit vector perpendicular to tangent in XZ.
    const double lx = tz / tlen;
    const double lz = -tx / tlen;
    const double side = (i % 2 == 0) ? -lateral_offset_m : lateral_offset_m;

    GridSlotPose g{};
    g.x = double(p0.x) + lx * side;
    g.y = double(p0.y);
    g.z = double(p0.z) + lz * side;
    g.heading_rad = heading;
    g.spline_index = idx;
    slots.push_back(g);
  }
  return slots;
}

void RaceDirector::set_checkpoint_gates(std::vector<CheckpointGate> gates) {
  checkpoint_gates_ = std::move(gates);
  checkpoint_gate_s_.clear();
  checkpoint_gate_s_.reserve(checkpoint_gates_.size());

  for (size_t i = 0; i < checkpoint_gates_.size(); ++i) {
    auto& g = checkpoint_gates_[i];
    const double flen = std::hypot(g.dir_x, g.dir_z);
    if (flen > 1e-6) {
      g.dir_x /= flen;
      g.dir_z /= flen;
    } else {
      g.dir_x = 0.0;
      g.dir_z = 1.0;
    }
    g.half_width_m = std::max(1.0, g.half_width_m);

    if (!points_.empty()) {
      // A lookup seeded at the start can stop on a nearby leg of a switchback.
      const auto nearest = std::ranges::min_element(
          points_, {}, [&g](const AiLinePoint& p) { return std::hypot(p.x - g.x, p.z - g.z); });
      checkpoint_gate_s_.push_back(cum_s_[size_t(nearest - points_.begin())]);
    }
  }

  if (checkpoint_tracking_.size() != racers_.size()) {
    checkpoint_tracking_.assign(racers_.size(), RacerCheckpointTracking{});
  }
  for (size_t i = 0; i < racers_.size(); ++i) {
    racers_[i].next_checkpoint_index = 0;
    racers_[i].missed_checkpoint = false;
    racers_[i].missed_checkpoint_timer_s = 0.0;
    checkpoint_tracking_[i].has_prev_pos = false;
    checkpoint_tracking_[i].crossed_gate_plane_wide = false;
    if (!checkpoint_tracking_[i].has_last_valid_checkpoint && !checkpoint_gates_.empty()) {
      const auto& g0 = checkpoint_gates_.front();
      racers_[i].last_valid_checkpoint_pos = {g0.x - g0.dir_x * 15.0, g0.y, g0.z - g0.dir_z * 15.0};
      racers_[i].last_valid_checkpoint_yaw = std::atan2(g0.dir_x, g0.dir_z);
      checkpoint_tracking_[i].has_last_valid_checkpoint = true;
    }
  }
}

bool RaceDirector::needs_checkpoint_reset(size_t car_index) const {
  const RacerProgress* r = racer(car_index);
  if (!r) return false;
  return r->missed_checkpoint && r->missed_checkpoint_timer_s >= kMissedCheckpointResetDelayS;
}

GridSlotPose RaceDirector::reset_pose_for_missed_checkpoint(size_t car_index) const {
  GridSlotPose pose{};
  const RacerProgress* r = racer(car_index);
  if (!r) return pose;
  pose.x = r->last_valid_checkpoint_pos.x;
  pose.y = r->last_valid_checkpoint_pos.y;
  pose.z = r->last_valid_checkpoint_pos.z;
  pose.heading_rad = r->last_valid_checkpoint_yaw;
  if (!points_.empty()) {
    pose.spline_index = find_nearest_spline_index(pose.x, pose.z, r->spline_index);
  }
  return pose;
}

void RaceDirector::clear_missed_checkpoint(size_t car_index) {
  for (size_t i = 0; i < racers_.size(); ++i) {
    if (racers_[i].car_index == car_index) {
      racers_[i].missed_checkpoint = false;
      racers_[i].missed_checkpoint_timer_s = 0.0;
      if (i < checkpoint_tracking_.size()) {
        checkpoint_tracking_[i].has_prev_pos = false;
        checkpoint_tracking_[i].crossed_gate_plane_wide = false;
      }
      break;
    }
  }
}

void RaceDirector::start_countdown(double seconds) {
  if (seconds > 0.0) {
    phase_ = RacePhase::kCountdown;
    countdown_timer_s_ = seconds;
  } else {
    phase_ = RacePhase::kRacing;
    countdown_timer_s_ = 0.0;
  }
}

double RaceDirector::distance_gap_to_player_m(size_t car_index) const {
  const RacerProgress* target = racer(car_index);
  if (!target || target->is_player) return 0.0;
  const RacerProgress* player = nullptr;
  for (const auto& r : racers_) {
    if (r.is_player) {
      player = &r;
      break;
    }
  }
  if (!player) return 0.0;
  return target->total_distance_m - player->total_distance_m;
}

double RaceDirector::rubberband_multiplier_for(size_t car_index) const {
  const RacerProgress* target = racer(car_index);
  if (!target || target->is_player) return 1.0;
  return UnifiedSplineAiBrain::compute_rubberband_multiplier(distance_gap_to_player_m(car_index), rubberband_enabled_);
}

void RaceDirector::sync_ai_brain(size_t car_index, UnifiedSplineAiBrain& brain) const {
  brain.set_ai_difficulty(ai_difficulty_);
  brain.set_rubberbanding(rubberband_enabled_);
  brain.set_distance_gap_to_player(distance_gap_to_player_m(car_index));
}

void RaceDirector::mark_dirty_lap(size_t car_index) {
  for (auto& r : racers_) {
    if (r.car_index == car_index) {
      r.dirty_lap = true;
      break;
    }
  }
}

size_t RaceDirector::find_nearest_spline_index(double x, double z, size_t hint) const {
  const size_t npts = points_.size();
  if (npts == 0) return 0;
  size_t best_i = hint % npts;
  double best_d2 = 1e30;
  const size_t window = std::min<size_t>(npts, 48);
  for (size_t k = 0; k < window; ++k) {
    const size_t idx = (hint + npts - window / 4 + k) % npts;
    const double dx = double(points_[idx].x) - x;
    const double dz = double(points_[idx].z) - z;
    const double d2 = dx * dx + dz * dz;
    if (d2 < best_d2) {
      best_d2 = d2;
      best_i = idx;
    }
  }
  if (best_d2 > 40.0 * 40.0) {
    for (size_t idx = 0; idx < npts; ++idx) {
      const double dx = double(points_[idx].x) - x;
      const double dz = double(points_[idx].z) - z;
      const double d2 = dx * dx + dz * dz;
      if (d2 < best_d2) {
        best_d2 = d2;
        best_i = idx;
      }
    }
  }
  return best_i;
}

void RaceDirector::record_finish(RacerProgress& r) {
  if (r.finished) return;
  r.finished = true;
  finish_order_.push_back(r.car_index);
  r.finish_order = uint32_t(finish_order_.size());
}

void RaceDirector::complete_lap_or_finish(RacerProgress& r) {
  if (closed_) {
    r.lap_times_s.push_back(r.current_lap_s);
    if (!r.dirty_lap && (r.best_lap_s <= 0.0 || r.current_lap_s < r.best_lap_s)) {
      r.best_lap_s = r.current_lap_s;
    }
    r.current_lap_s = 0.0;
    r.dirty_lap = false;
    ++r.lap;
    if (rules_.mode == RaceModeKind::kCircuitRace && r.lap > rules_.total_laps) {
      record_finish(r);
    }
  } else {
    r.lap_times_s.push_back(r.current_lap_s);
    if (!r.dirty_lap && (r.best_lap_s <= 0.0 || r.current_lap_s < r.best_lap_s)) {
      r.best_lap_s = r.current_lap_s;
    }
    record_finish(r);
  }
}

void RaceDirector::update_racer_checkpoints(RacerProgress& r, RacerCheckpointTracking& trk, const drive::Vec3& pos,
                                            double new_s, double dt) {
  const size_t gate_count = checkpoint_gates_.size();
  if (gate_count == 0 || r.finished) return;

  if (!trk.has_prev_pos) {
    trk.prev_x = pos.x;
    trk.prev_z = pos.z;
    trk.has_prev_pos = true;
    if (!trk.has_last_valid_checkpoint) {
      r.last_valid_checkpoint_pos = pos;
      r.last_valid_checkpoint_yaw = std::atan2(checkpoint_gates_[0].dir_x, checkpoint_gates_[0].dir_z);
      trk.has_last_valid_checkpoint = true;
    }
    return;
  }

  const double x0 = trk.prev_x;
  const double z0 = trk.prev_z;
  const double x1 = pos.x;
  const double z1 = pos.z;

  // Attempt to advance through consecutive required gates crossed cleanly in order.
  while (r.next_checkpoint_index < gate_count && !r.finished) {
    const auto& gate = checkpoint_gates_[r.next_checkpoint_index];
    const GateEval ev = evaluate_gate(gate, x0, z0, x1, z1);
    if (ev.passed_cleanly) {
      r.last_valid_checkpoint_pos = {gate.x, gate.y, gate.z};
      r.last_valid_checkpoint_yaw = std::atan2(gate.dir_x, gate.dir_z);
      trk.has_last_valid_checkpoint = true;
      r.missed_checkpoint = false;
      r.missed_checkpoint_timer_s = 0.0;
      trk.crossed_gate_plane_wide = false;
      ++r.next_checkpoint_index;

      if (r.next_checkpoint_index >= gate_count) {
        complete_lap_or_finish(r);
        if (!r.finished && closed_) {
          r.next_checkpoint_index = 0;
        }
        break;
      }
    } else {
      if (ev.crossed_forward) trk.crossed_gate_plane_wide = true;
      break;
    }
  }

  // Missed-checkpoint anti-cut detection if the racer has not finished.
  if (!r.finished && r.next_checkpoint_index < gate_count) {
    const size_t idx = r.next_checkpoint_index;
    const auto& req_gate = checkpoint_gates_[idx];
    const GateEval req_ev = evaluate_gate(req_gate, x0, z0, x1, z1);

    if (!r.missed_checkpoint) {
      const bool has_progress = idx < checkpoint_gate_s_.size();
      double ds = has_progress ? new_s - checkpoint_gate_s_[idx] : req_ev.s1;
      if (has_progress && closed_ && req_gate.is_finish) ds = std::remainder(ds, lap_length_m_);
      constexpr double kGateGraceM = 5.0;
      const bool beyond_gate = req_ev.s1 > kGateGraceM && ds >= -req_gate.half_width_m;
      // A spline snap or a nearby gate plane alone cannot establish a skip.
      r.missed_checkpoint =
          (req_ev.crossed_backward && req_ev.cross_lat <= req_gate.half_width_m) ||
          (beyond_gate && trk.crossed_gate_plane_wide && req_ev.lat1 > req_gate.half_width_m + 25.0) ||
          (req_ev.s1 > kMissedCheckpointDistanceM && ds > kMissedCheckpointDistanceM &&
           (!has_progress || ds < lap_length_m_ * 0.65));
      if (!r.missed_checkpoint && ds > kGateGraceM && (beyond_gate || trk.crossed_gate_plane_wide)) {
        for (size_t k = idx + 1; k < gate_count; ++k) {
          if (evaluate_gate(checkpoint_gates_[k], x0, z0, x1, z1).passed_cleanly) {
            r.missed_checkpoint = true;
            break;
          }
        }
      }
    }

    if (r.missed_checkpoint) {
      r.missed_checkpoint_timer_s += dt;
    }
  }

  trk.prev_x = x1;
  trk.prev_z = z1;
}

void RaceDirector::step(std::span<const drive::Vehicle* const> vehicles, double dt) {
  if (dt <= 0.0 || racers_.empty()) return;

  if (phase_ == RacePhase::kPreRace || phase_ == RacePhase::kFinished) return;
  if (phase_ == RacePhase::kCountdown) {
    countdown_timer_s_ -= dt;
    if (countdown_timer_s_ <= 0.0) {
      countdown_timer_s_ = 0.0;
      phase_ = RacePhase::kRacing;
    }
    return;
  }

  if (checkpoint_tracking_.size() != racers_.size()) {
    checkpoint_tracking_.assign(racers_.size(), RacerCheckpointTracking{});
  }

  race_clock_s_ += dt;

  const size_t npts = points_.size();
  const bool has_gates = !checkpoint_gates_.empty();

  for (size_t ri = 0; ri < racers_.size(); ++ri) {
    auto& r = racers_[ri];
    auto& trk = checkpoint_tracking_[ri];
    if (r.car_index >= vehicles.size() || !vehicles[r.car_index] || r.finished || r.eliminated) continue;
    const drive::Vehicle& v = *vehicles[r.car_index];
    r.current_lap_s += dt;
    r.total_race_s += dt;

    // Wall impact marks lap dirty (FM3/FM4 clean-lap rule).
    if (v.strongest_body_contact().force > rules_.wall_hit_dirty_force_n) {
      r.dirty_lap = true;
    }

    // Drift scoring: speed * slip angle while sliding cleanly on track.
    if (rules_.mode == RaceModeKind::kDrift) {
      const double spd = std::fabs(v.speed());
      const drive::Vec3 fwd = drive::rotate(v.orientation(), {0.0, 0.0, 1.0});
      const drive::Vec3 vel = v.velocity();
      const double vlen = std::hypot(vel.x, vel.z);
      if (spd > 6.0 && vlen > 6.0) {
        const double cos_a = std::clamp((fwd.x * vel.x + fwd.z * vel.z) / vlen, -1.0, 1.0);
        const double slip_deg = std::acos(cos_a) * (180.0 / kPi);
        if (slip_deg > 10.0 && slip_deg < 78.0) {
          r.drift_points += spd * slip_deg * 0.45 * dt;
        }
      }
    }

    // Drag mode distance timing.
    if (rules_.mode == RaceModeKind::kDrag) {
      const double spd = std::fabs(v.speed());
      if (r.drag_reaction_s == 0.0 && spd > 0.3) r.drag_reaction_s = race_clock_s_;
      r.total_distance_m += spd * dt;
      if (r.total_distance_m >= rules_.drag_distance_m) record_finish(r);
      continue;
    }

    const drive::Vec3 pos = v.position();
    if (npts < 2) {
      r.total_distance_m += std::fabs(v.speed()) * dt;
      if (has_gates) {
        update_racer_checkpoints(r, trk, pos, r.total_distance_m, dt);
      }
      continue;
    }

    // Find closest spline point locally around previous cursor (falling back to global scan if needed).
    const size_t best_i = find_nearest_spline_index(pos.x, pos.z, r.spline_index);
    const double dx_pt = double(points_[best_i].x) - pos.x;
    const double dz_pt = double(points_[best_i].z) - pos.z;
    const double best_d2 = dx_pt * dx_pt + dz_pt * dz_pt;

    // Check off-track dirty-lap excursion beyond road half-width + margin.
    const double hw = std::max(3.0, double(points_[best_i].half_width()));
    if (std::sqrt(best_d2) > hw + rules_.off_track_margin_m) {
      r.dirty_lap = true;
    }

    const double prev_s = r.lap_distance_m;
    const double new_s = cum_s_[best_i];
    const bool pre_start = closed_ && has_gates && r.lap == 1 && r.next_checkpoint_index == 0;
    const double eff_s = (pre_start && new_s > lap_length_m_ * 0.5) ? (new_s - lap_length_m_) : new_s;
    if (has_gates) {
      update_racer_checkpoints(r, trk, pos, eff_s, dt);
    } else if (closed_ && prev_s > lap_length_m_ * 0.72 && new_s < lap_length_m_ * 0.28) {
      complete_lap_or_finish(r);
    } else if (!closed_ && new_s >= lap_length_m_ - 15.0) {
      complete_lap_or_finish(r);
    }

    r.spline_index = best_i;
    r.lap_distance_m = new_s;
    r.total_distance_m = double(r.lap - 1) * lap_length_m_ + eff_s;
  }

  // Sort standings descending by race progress (or drift points in Drift mode).
  std::vector<size_t> order(racers_.size());
  std::iota(order.begin(), order.end(), 0);
  std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    if (rules_.mode == RaceModeKind::kDrift) return racers_[a].drift_points > racers_[b].drift_points;
    if (racers_[a].finished != racers_[b].finished) return racers_[a].finished;
    if (racers_[a].finished && racers_[b].finished) return racers_[a].total_race_s < racers_[b].total_race_s;
    return racers_[a].total_distance_m > racers_[b].total_distance_m;
  });
  for (size_t pos = 0; pos < order.size(); ++pos) {
    racers_[order[pos]].position = uint32_t(pos + 1);
  }

  if (all_finished()) {
    phase_ = RacePhase::kFinished;
  }
}

RaceDirectorSnapshot RaceDirector::capture_snapshot() const {
  RaceDirectorSnapshot snap{};
  snap.phase = phase_;
  snap.countdown_timer_s = countdown_timer_s_;
  snap.elapsed_race_time_s = race_clock_s_;
  snap.racers = racers_;
  snap.checkpoint_tracking = checkpoint_tracking_;
  snap.finish_order = finish_order_;
  snap.ai_difficulty = ai_difficulty_;
  snap.rubberband_enabled = rubberband_enabled_;
  return snap;
}

void RaceDirector::restore_snapshot(const RaceDirectorSnapshot& snap) {
  phase_ = snap.phase;
  countdown_timer_s_ = snap.countdown_timer_s;
  race_clock_s_ = snap.elapsed_race_time_s;
  racers_ = snap.racers;
  checkpoint_tracking_ = snap.checkpoint_tracking;
  if (checkpoint_tracking_.size() != racers_.size()) {
    checkpoint_tracking_.assign(racers_.size(), RacerCheckpointTracking{});
  }
  finish_order_ = snap.finish_order;
  ai_difficulty_ = snap.ai_difficulty;
  rubberband_enabled_ = snap.rubberband_enabled;
}

const RacerProgress* RaceDirector::racer(size_t car_index) const {
  for (const auto& r : racers_) {
    if (r.car_index == car_index) return &r;
  }
  return nullptr;
}

bool RaceDirector::all_finished() const {
  if (racers_.empty()) return false;
  for (const auto& r : racers_) {
    if (!r.finished && !r.eliminated) return false;
  }
  return true;
}

UnifiedSplineAiBrain::UnifiedSplineAiBrain(const IRacingLineProvider& line_provider, AiDriverProfile profile)
    : points_(line_provider.ai_line().points),
      closed_(line_provider.is_closed_circuit()),
      pit_lane_(line_provider.pit_lane()),
      profile_(profile),
      rubberband_enabled_(profile.rubberband_enabled) {
  rebuild_target_speeds();
}

void UnifiedSplineAiBrain::configure_for_vehicle(const drive::CarParams& params) {
  vehicle_capacity_ = drive::ai_capacity(params);
  has_vehicle_params_ = true;

  // 1. Driven wheel outer radius (fallback 0.33 m for synthetic CarParams with zero radii).
  double radius_sum = 0.0;
  int radius_cnt = 0;
  auto accum_wheel = [&](int idx) {
    if (params.tyre_radius[size_t(idx)] > 0.05) {
      radius_sum += params.tyre_radius[size_t(idx)];
      ++radius_cnt;
    }
  };
  if (params.layout == drive::CarParams::Layout::kFront) {
    accum_wheel(0);
    accum_wheel(1);
  } else if (params.layout == drive::CarParams::Layout::kRear) {
    accum_wheel(2);
    accum_wheel(3);
  } else {
    for (int w = 0; w < 4; ++w) accum_wheel(w);
  }
  if (radius_cnt == 0) {
    for (int w = 0; w < 4; ++w) accum_wheel(w);
  }
  const double r_wheel = (radius_cnt > 0) ? (radius_sum / double(radius_cnt)) : 0.33;

  // 2. Gearing-limited top speed at redline in top gear.
  double top_gear = 0.82;
  if (!params.gears.empty()) {
    double min_pos = 1e9;
    for (double g : params.gears) {
      if (g > 0.05 && g < min_pos) min_pos = g;
    }
    if (min_pos < 1e8) top_gear = min_pos;
  }
  const double final_drive = (params.final_drive > 0.05) ? params.final_drive : 3.70;
  const double redline_rpm = std::max(3000.0, params.redline_rpm);
  const double v_gear = (redline_rpm * (2.0 * kPi / 60.0)) / (top_gear * final_drive) * r_wheel;

  // 3. Power-vs-drag equilibrium top speed.
  double boost_wot = 1.0;
  if (params.has_turbo) {
    boost_wot += std::max(0.0, params.boost_scale_max - 1.0);
  }
  if (params.has_supercharger) {
    boost_wot += std::max(0.0, std::max(params.sc_scale_zero, params.sc_scale_redline) - 1.0);
  }
  const double torque_mult =
      std::max(10.0, params.torque_scale) * boost_wot * std::clamp(params.game_torque_scale, 0.5, 1.5);
  const double rpm_lo = std::clamp(params.idle_rpm, 500.0, redline_rpm * 0.5);
  double peak_power_w = 0.0;
  constexpr int kSamples = 64;
  for (int i = 0; i <= kSamples; ++i) {
    const double rpm = rpm_lo + (redline_rpm - rpm_lo) * (double(i) / double(kSamples));
    const double tq = eval_normalized_torque(params, rpm) * torque_mult;
    const double omega = rpm * (2.0 * kPi / 60.0);
    peak_power_w = std::max(peak_power_w, tq * omega);
  }
  const double wheel_power_w = std::max(15000.0, peak_power_w * 0.92);
  const double mass = std::max(250.0, params.mass);
  const double grav = (params.gravity > 1.0) ? params.gravity : 9.81;

  auto drag_power = [&](double v) -> double {
    double f_drag = 0.0;
    if (params.aero_drag_long > 0.0) {
      const double hs_t =
          (params.high_speed_drag_v1 > params.high_speed_drag_v0)
              ? std::clamp((v - params.high_speed_drag_v0) / (params.high_speed_drag_v1 - params.high_speed_drag_v0),
                           0.0, 1.0)
              : 0.0;
      const double hs = params.high_speed_drag_s0 + (params.high_speed_drag_s1 - params.high_speed_drag_s0) * hs_t;
      const double c = params.aero_drag_long * hs + params.aero_part_drag_front + params.aero_part_drag_rear;
      f_drag = std::max(0.05, c) * v * v + 0.012 * mass * grav;
    } else {
      const double c = (params.drag_quadratic > 1e-4) ? params.drag_quadratic : 0.25;
      f_drag = c * v * v + std::max(0.0, params.drag_constant);
    }
    return f_drag * v;
  };

  double lo = 15.0;
  double hi = 145.0;
  for (int iter = 0; iter < 32; ++iter) {
    const double mid = 0.5 * (lo + hi);
    if (drag_power(mid) < wheel_power_w) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  const double v_power = 0.5 * (lo + hi);

  // Allow small 3% headroom so AI stays flat-out up to true vehicle top speed (capped at 125 m/s / 450 km/h).
  vehicle_top_speed_mps_ = std::clamp(std::min(v_gear, v_power) * 1.03, 25.0, kDefaultMaxSpeedMps);

  // 4. Cornering lateral-G limit from tyre grip + downforce.
  const double ref_lat = double(vehicle_capacity_.lateral[size_t(drive::AiCapacity::index(30.0))]);
  vehicle_lat_accel_mps2_ = std::clamp(ref_lat, 5.5, 35.0);

  const double df_total =
      std::max(0.0, params.aero_df_front + params.aero_part_df_front + params.aero_df_rear + params.aero_part_df_rear);
  const double static_wheel_load = 0.25 * mass * grav;
  const double mu_lat = 0.5 * (drive::tyre_peak_mu(params, 0, drive::TyrePeak::kLateral, static_wheel_load, 60.0) +
                               drive::tyre_peak_mu(params, 1, drive::TyrePeak::kLateral, static_wheel_load, 60.0));
  vehicle_downforce_lat_coeff_ = std::max(0.0, mu_lat * df_total / mass);

  // 5. Braking deceleration limit from tyre grip and brake torque.
  const double grip_brake = double(vehicle_capacity_.braking[size_t(drive::AiCapacity::index(40.0))]);
  double brake_decel = grip_brake;
  if (!params.use_per_car_brakes && params.front_brake_torque > 0.0 && params.rear_brake_torque > 0.0) {
    const double r_f = (params.tyre_radius[0] > 0.05) ? params.tyre_radius[0] : r_wheel;
    const double r_r = (params.tyre_radius[2] > 0.05) ? params.tyre_radius[2] : r_wheel;
    const double torque_decel = (2.0 * params.front_brake_torque / r_f + 2.0 * params.rear_brake_torque / r_r) / mass;
    brake_decel = std::min(brake_decel, torque_decel);
  }
  vehicle_brake_decel_mps2_ = std::clamp(brake_decel, 5.0, 35.0);

  rebuild_target_speeds();
}

void UnifiedSplineAiBrain::set_ai_difficulty(AiDifficultyTier tier) {
  difficulty_tier_ = tier;
  difficulty_configured_ = true;
  rebuild_target_speeds();
}

void UnifiedSplineAiBrain::set_rubberbanding(bool enabled) {
  rubberband_enabled_ = enabled;
  if (!rubberband_enabled_) {
    rubberband_multiplier_ = 1.0;
  } else {
    rubberband_multiplier_ = compute_rubberband_multiplier(distance_gap_to_player_m_, true);
  }
}

double UnifiedSplineAiBrain::compute_rubberband_multiplier(double gap_ahead_of_player_m, bool enabled) {
  if (!enabled) return 1.0;
  constexpr double kDeadzoneM = 20.0;
  constexpr double kScaleM = 120.0;
  constexpr double kHalfSpan = 0.12;  // [1.0 - 0.12, 1.0 + 0.12] = [0.88, 1.12]
  if (std::fabs(gap_ahead_of_player_m) <= kDeadzoneM) return 1.0;
  const double excess =
      (gap_ahead_of_player_m > 0.0) ? (gap_ahead_of_player_m - kDeadzoneM) : (gap_ahead_of_player_m + kDeadzoneM);
  const double delta = -kHalfSpan * std::tanh(excess / kScaleM);
  return std::clamp(1.0 + delta, kMinRubberbandMultiplier, kMaxRubberbandMultiplier);
}

void UnifiedSplineAiBrain::set_distance_gap_to_player(double gap_ahead_of_player_m) {
  distance_gap_to_player_m_ = gap_ahead_of_player_m;
  rubberband_multiplier_ = compute_rubberband_multiplier(distance_gap_to_player_m_, rubberband_enabled_);
}

double UnifiedSplineAiBrain::target_speed_at(size_t index) const {
  if (target_speeds_.empty()) return 0.0;
  return target_speeds_[index % target_speeds_.size()];
}

void UnifiedSplineAiBrain::rebuild_target_speeds() {
  const double pace_scale = std::clamp(profile_.class_pace_scale, 0.35, 1.50);
  const AiDifficultyTuning tuning = ai_difficulty_tuning(difficulty_tier_);
  const double base_skill = difficulty_configured_ ? tuning.pace_multiplier : profile_.skill;
  const double eff_skill = std::clamp(base_skill * pace_scale, 0.30, 1.65);
  const double brake_scale = difficulty_configured_ ? tuning.braking_conservatism : 1.0;

  const size_t n = points_.size();
  const double straight_cap = std::min(vehicle_top_speed_mps_ * eff_skill, kDefaultMaxSpeedMps * 1.12);
  target_speeds_.assign(n, std::min(48.0 * eff_skill, straight_cap));
  if (n < 5) return;

  const double min_v = 11.0 * std::min(1.0, pace_scale);
  const double brake_decel = std::clamp(vehicle_brake_decel_mps2_ * brake_scale, 4.0, 38.0);

  const auto lane_pose = [this](size_t i) {
    const auto& p = points_[i];
    const double lane = profile_.hold_grid_lane ? profile_.preferred_lane : p.offset;
    return drive::Vec3{p.x + lane * p.lx, 0.0, p.z + lane * p.lz};
  };
  for (size_t i = 0; i < n; ++i) {
    const bool wrap = closed_ || !profile_.hold_grid_lane;
    const size_t i0 = wrap ? (i + n - 3) % n : (i > 3 ? i - 3 : 0);
    const size_t i2 = wrap ? (i + 3) % n : std::min(i + 3, n - 1);
    const auto a = lane_pose(i) - lane_pose(i0);
    const auto b = lane_pose(i2) - lane_pose(i);
    const double la = std::max(0.5, std::hypot(a.x, a.z));
    const double lb = std::max(0.5, std::hypot(b.x, b.z));
    const double cross = std::fabs(a.x * b.z - a.z * b.x);
    const double sin_th = std::clamp(cross / (la * lb), 0.0, 1.0);
    const double kappa = sin_th / std::max(1.0, 0.5 * (la + lb));

    double v_corner = vehicle_top_speed_mps_;
    if (kappa > 1e-4) {
      v_corner = std::min(vehicle_top_speed_mps_, std::sqrt(vehicle_lat_accel_mps2_ / kappa));
      if (has_vehicle_params_) {
        for (int iter = 0; iter < 4; ++iter) {
          double a_lat = double(vehicle_capacity_.lateral[size_t(drive::AiCapacity::index(v_corner))]);
          if (v_corner > 97.5 && vehicle_downforce_lat_coeff_ > 0.0) {
            a_lat += vehicle_downforce_lat_coeff_ * (v_corner * v_corner - 97.5 * 97.5);
          }
          a_lat = std::clamp(a_lat, 5.0, 40.0);
          v_corner = std::min(vehicle_top_speed_mps_, std::sqrt(a_lat / kappa));
        }
      }
    }
    target_speeds_[i] = std::clamp(v_corner * eff_skill, min_v, straight_cap);
  }

  for (int pass = 0; pass < 3; ++pass) {
    for (size_t k = n; k > 0; --k) {
      const size_t i = k - 1;
      const size_t nxt = (i + 1) % n;
      if (!closed_ && nxt == 0) continue;
      const double ds = dist_xz(points_[i], points_[nxt]);
      const double v_allow = std::sqrt(target_speeds_[nxt] * target_speeds_[nxt] + 2.0 * brake_decel * ds);
      target_speeds_[i] = std::min(target_speeds_[i], v_allow);
    }
  }
}

void UnifiedSplineAiBrain::set_field_class_tiers(std::vector<int> tiers) {
  field_class_tiers_ = std::move(tiers);
}

AiBrainSnapshot UnifiedSplineAiBrain::capture_snapshot() const {
  AiBrainSnapshot snap{};
  snap.last_idx = last_idx_;
  snap.avoid_offset_m = avoid_offset_m_;
  snap.smoothed_throttle = smoothed_throttle_;
  snap.rubberband_multiplier = rubberband_multiplier_;
  snap.distance_gap_to_player_m = distance_gap_to_player_m_;
  snap.recovery_timer_s = recovery_timer_s_;
  snap.last_blue_flag = last_blue_flag_;
  snap.difficulty_tier = difficulty_tier_;
  snap.difficulty_configured = difficulty_configured_;
  snap.rubberband_enabled = rubberband_enabled_;
  return snap;
}

void UnifiedSplineAiBrain::restore_snapshot(const AiBrainSnapshot& snap) {
  const bool need_rebuild =
      (difficulty_tier_ != snap.difficulty_tier) || (difficulty_configured_ != snap.difficulty_configured);
  last_idx_ = snap.last_idx;
  avoid_offset_m_ = snap.avoid_offset_m;
  smoothed_throttle_ = snap.smoothed_throttle;
  rubberband_multiplier_ = std::clamp(snap.rubberband_multiplier, kMinRubberbandMultiplier, kMaxRubberbandMultiplier);
  distance_gap_to_player_m_ = snap.distance_gap_to_player_m;
  recovery_timer_s_ = snap.recovery_timer_s;
  last_blue_flag_ = snap.last_blue_flag;
  difficulty_tier_ = snap.difficulty_tier;
  difficulty_configured_ = snap.difficulty_configured;
  rubberband_enabled_ = snap.rubberband_enabled;
  if (need_rebuild) {
    rebuild_target_speeds();
  }
}

size_t UnifiedSplineAiBrain::find_nearest_index(const drive::Vec3& pos) const {
  const size_t n = points_.size();
  if (n == 0) return 0;
  size_t best = last_idx_ % n;
  double best_d2 = 1e30;
  const size_t win = std::min<size_t>(n, 48);
  for (size_t k = 0; k < win; ++k) {
    const size_t idx = (last_idx_ + n - win / 4 + k) % n;
    const double dx = double(points_[idx].x) - pos.x;
    const double dz = double(points_[idx].z) - pos.z;
    const double d2 = dx * dx + dz * dz;
    if (d2 < best_d2) {
      best_d2 = d2;
      best = idx;
    }
  }
  if (best_d2 > 35.0 * 35.0) {
    for (size_t idx = 0; idx < n; ++idx) {
      const double dx = double(points_[idx].x) - pos.x;
      const double dz = double(points_[idx].z) - pos.z;
      const double d2 = dx * dx + dz * dz;
      if (d2 < best_d2) {
        best_d2 = d2;
        best = idx;
      }
    }
  }
  return best;
}

drive::Input UnifiedSplineAiBrain::compute_input(size_t self_index, const drive::Vehicle& self,
                                                 std::span<const drive::Vehicle* const> field,
                                                 const drive::ConsumablesState* consumables,
                                                 drive::PitStopController* pit_ctrl, double dt) {
  drive::Input in{};
  if (points_.size() < 4) {
    in.throttle = 0.7;
    return in;
  }

  if (pit_ctrl && consumables && pit_lane_ && pit_lane_->valid() && pit_ctrl->state == drive::PitState::kOnTrack &&
      (consumables->max_tyre_wear() >= profile_.pit_wear_threshold ||
       consumables->fuel_fraction() <= profile_.pit_fuel_threshold)) {
    pit_ctrl->request_pit_entry();
  }

  const drive::Vec3 pos = self.position();
  const drive::Vec3 fwd = drive::rotate(self.orientation(), {0.0, 0.0, 1.0});
  const drive::Vec3 right = drive::rotate(self.orientation(), {1.0, 0.0, 0.0});
  const double spd = std::fabs(self.speed());

  recovery_timer_s_ = spd < 1.5 ? recovery_timer_s_ + std::max(0.0, dt) : 0.0;

  last_idx_ = find_nearest_index(pos);
  last_blue_flag_ = {};

  const auto lane_m = [](const AiLinePoint& pt, const drive::Vec3& p) {
    const double half_width = std::max(1e-6, std::hypot(double(pt.lx), double(pt.lz)));
    return ((p.x - pt.x) * pt.lx + (p.z - pt.z) * pt.lz) / half_width;
  };
  const double my_lane = profile_.hold_grid_lane ? lane_m(points_[last_idx_], pos) : 0.0;
  const int my_class_tier = (self_index < field_class_tiers_.size() && field_class_tiers_[self_index] > 0)
                                ? field_class_tiers_[self_index]
                                : profile_.race_class_tier;
  const bool multi_class_active = (my_class_tier > 0 && !field_class_tiers_.empty());

  double target_avoid = 0.0;
  double ahead_speed_cap = 1e9;
  bool blue_flag_yielding = false;
  double blue_flag_yield_m = 0.0;
  bool overtaking_slower = false;
  double overtake_lane_m = 0.0;
  double closest_slower_lon = 1e9;
  double closest_faster_dist = 1e9;

  auto is_lane_clear = [&](double cand_lat_m, size_t skip_idx) -> bool {
    for (size_t j = 0; j < field.size(); ++j) {
      if (j == self_index || j == skip_idx || !field[j]) continue;
      const drive::Vec3 dj = field[j]->position() - pos;
      const double lon_j = dj.x * fwd.x + dj.z * fwd.z;
      const double lat_j = dj.x * right.x + dj.z * right.z;
      if (lon_j > -6.0 && lon_j < 45.0 && std::fabs(lat_j - cand_lat_m) < 2.2) {
        return false;
      }
    }
    return true;
  };

  for (size_t i = 0; i < field.size(); ++i) {
    if (i == self_index || !field[i]) continue;
    const drive::Vec3 d = field[i]->position() - pos;
    const double lon = d.x * fwd.x + d.z * fwd.z;
    const double lat = d.x * right.x + d.z * right.z;

    const int peer_tier = (i < field_class_tiers_.size()) ? field_class_tiers_[i] : 0;
    bool handled_by_multiclass = false;

    if (multi_class_active && peer_tier > 0 && peer_tier != my_class_tier) {
      const double lat_window = 5.0 + 0.12 * std::fabs(lon);
      if (peer_tier < my_class_tier && lon > -4.0 && lon < 45.0 && std::fabs(lat) < lat_window) {
        overtaking_slower = true;
        handled_by_multiclass = true;
        if (lon < closest_slower_lon) {
          closest_slower_lon = lon;
          const double preferred = (lat < -0.35) ? 2.4 : -2.4;
          const double alternate = -preferred;
          if (is_lane_clear(preferred, i) || !is_lane_clear(alternate, i)) {
            overtake_lane_m = preferred;
          } else {
            overtake_lane_m = alternate;
          }
        }
        if (lon > 0.5 && lon < 7.5 && std::fabs(lat) < 2.2) {
          ahead_speed_cap = std::min(ahead_speed_cap, std::fabs(field[i]->speed()) + 1.5);
        }
      } else if (profile_.yield_under_blue_flag && peer_tier > my_class_tier && lon > -55.0 && lon < 4.0 &&
                 std::fabs(lat) < lat_window) {
        const double peer_spd = std::fabs(field[i]->speed());
        const bool closing = (lon > -35.0) || (peer_spd > spd - 1.5);
        if (closing) {
          blue_flag_yielding = true;
          const double behind_dist = std::fabs(lon);
          if (behind_dist < closest_faster_dist) {
            closest_faster_dist = behind_dist;
            blue_flag_yield_m = (lat > 0.35) ? -2.2 : 2.2;
          }
        }
      }
    }

    if (profile_.hold_grid_lane && lon > 0.0 && lon < std::max(14.0, spd * 0.8) && std::fabs(d.y) < 3.0) {
      const auto& peer = *field[i];
      const double width = 0.5 * (self.params().size.x + peer.params().size.x);
      const double peer_lane = lane_m(points_[find_nearest_index(peer.position())], peer.position());
      if (std::fabs(peer_lane - my_lane) < width + 0.25 || (lon < 6.0 && std::fabs(lat) < width)) {
        const double gap = lon - 0.5 * (self.params().size.z + peer.params().size.z);
        ahead_speed_cap = std::min(ahead_speed_cap, pack_follow_speed_cap(gap, std::fabs(peer.speed())));
      }
    } else if (!profile_.hold_grid_lane && !handled_by_multiclass && lon > 0.5 && lon < 16.0 && std::fabs(lat) < 3.4) {
      target_avoid += (lat >= 0.0 ? -2.6 : 2.6) * (1.0 - lon / 16.0);
      if (lon < 7.5 && std::fabs(lat) < 2.2) {
        ahead_speed_cap = std::min(ahead_speed_cap, std::fabs(field[i]->speed()) + 1.5);
      }
    }
  }

  if (blue_flag_yielding) {
    target_avoid = blue_flag_yield_m;
    last_blue_flag_.blue_flag_active = true;
    last_blue_flag_.lateral_yield_offset_m = blue_flag_yield_m;
  } else if (overtaking_slower) {
    target_avoid = overtake_lane_m;
    last_blue_flag_.overtaking_slower_class = true;
  }

  const double blend_rate = (blue_flag_yielding || overtaking_slower) ? 5.0 : 4.5;
  const double blend = std::clamp(dt * blend_rate, 0.0, 1.0);
  avoid_offset_m_ += (std::clamp(target_avoid, -3.5, 3.5) - avoid_offset_m_) * blend;

  size_t look_steps = std::clamp<size_t>(size_t(5.0 + spd * 0.35), 5, 32);
  if (blue_flag_yielding || overtaking_slower) {
    look_steps = std::min<size_t>(look_steps, 12);
  }
  size_t aim_idx =
      closed_ ? (last_idx_ + look_steps) % points_.size() : std::min(points_.size() - 1, last_idx_ + look_steps);
  if (profile_.hold_grid_lane) aim_idx = pack_steering_target(points_, last_idx_, closed_, spd);
  const auto& ap = points_[aim_idx];

  const AiDifficultyTuning tuning = ai_difficulty_tuning(difficulty_tier_);
  const double line_acc = difficulty_configured_ ? tuning.line_accuracy : 1.0;
  const double effective_offset = double(ap.offset) * line_acc;
  const double lane_bias = profile_.hold_grid_lane
                               ? profile_.preferred_lane
                               : std::clamp(effective_offset + profile_.preferred_lane, -0.85, 0.85);
  const double tx = double(ap.x) + double(ap.lx) * lane_bias + right.x * avoid_offset_m_;
  const double tz = double(ap.z) + double(ap.lz) * lane_bias + right.z * avoid_offset_m_;

  const double dx = tx - pos.x;
  const double dz = tz - pos.z;
  const double lat_err = dx * right.x + dz * right.z;
  const double lon_err = std::max(1.0, dx * fwd.x + dz * fwd.z);
  in.steer = std::clamp(std::atan2(lat_err, lon_err) * 1.55, -0.95, 0.95);

  const double rb_mult = rubberband_enabled_
                             ? std::clamp(rubberband_multiplier_, kMinRubberbandMultiplier, kMaxRubberbandMultiplier)
                             : 1.0;
  const size_t pace_idx = profile_.hold_grid_lane ? last_idx_ : aim_idx;
  const double v_target = std::min(target_speeds_[pace_idx] * rb_mult, ahead_speed_cap);

  double raw_throttle = 0.0;
  if (spd < v_target - 1.2) {
    raw_throttle = std::clamp((v_target - spd) * 0.18 + 0.35, 0.35, 1.0);
    in.brake = 0.0;
  } else if (spd > v_target + 1.5) {
    raw_throttle = 0.0;
    in.brake = std::clamp((spd - v_target) * 0.14, 0.15, 0.95);
  } else {
    raw_throttle = 0.30;
    in.brake = 0.0;
  }

  if (difficulty_configured_ && dt > 0.0) {
    const double throttle_rate = 4.0 + 18.0 * tuning.throttle_smoothness;
    const double t_blend = std::clamp(dt * throttle_rate, 0.0, 1.0);
    smoothed_throttle_ += (raw_throttle - smoothed_throttle_) * t_blend;
    in.throttle = (in.brake > 0.0) ? 0.0 : std::clamp(smoothed_throttle_, 0.0, 1.0);
  } else {
    smoothed_throttle_ = raw_throttle;
    in.throttle = raw_throttle;
  }

  if (blue_flag_yielding && in.throttle > 0.0) {
    in.throttle *= 0.94;
  }
  return in;
}

}  // namespace race
