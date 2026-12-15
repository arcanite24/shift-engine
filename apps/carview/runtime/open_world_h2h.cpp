#include "runtime/open_world_h2h.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace carview {
namespace {

drive::CarParams sanitize_rival_params(const drive::CarParams& in) {
  drive::CarParams p = in;
  const bool missing_tyres =
      (p.tyre_radius[0] <= 0.05 || p.tyre_radius[1] <= 0.05 || p.tyre_radius[2] <= 0.05 || p.tyre_radius[3] <= 0.05);
  if (missing_tyres) {
    const double r = 0.32;
    p.wheel_centres = {drive::Vec3{-0.78, r, 1.30}, drive::Vec3{0.78, r, 1.30}, drive::Vec3{-0.79, r, -1.25},
                       drive::Vec3{0.79, r, -1.25}};
    p.tyre_radius = {r, r, r, r};
    p.centre_of_mass = {0.0, 0.50, 0.05};
  }
  return p;
}

double difficulty_to_ai_skill(uint8_t ai_difficulty) {
  if (ai_difficulty <= 10u) {
    return std::clamp(0.70 + 0.035 * double(ai_difficulty), 0.65, 1.05);
  }
  return std::clamp(0.65 + 0.40 * (double(std::min<uint8_t>(ai_difficulty, 100u)) / 100.0), 0.65, 1.05);
}

}  // namespace

drive::Quat quat_mul_norm(const drive::Quat& a, const drive::Quat& b) {
  drive::Quat q{
      a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
      a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
      a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
      a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
  };
  const double len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  if (len > 1e-9) {
    q.x /= len;
    q.y /= len;
    q.z /= len;
    q.w /= len;
  } else {
    q = {0.0, 0.0, 0.0, 1.0};
  }
  return q;
}

void ground_road_vehicle_4wheels(const world::ICollisionWorld& col, double x, double z, double fallback_y,
                                 double heading, double& out_y, drive::Quat& out_ori) {
  const double fx = std::sin(heading);
  const double fz = std::cos(heading);
  const double rx = fz;
  const double rz = -fx;
  constexpr double kHalfWb = 1.30;
  constexpr double kHalfTr = 0.80;

  double center_y = fallback_y;
  const bool have_center = col.sample_height(x, z, center_y);
  auto sample_wheel = [&](double lx, double lz) -> double {
    const double wx = x + rx * lx + fx * lz;
    const double wz = z + rz * lx + fz * lz;
    double wy = center_y;
    if (col.sample_height(wx, wz, wy) && std::fabs(wy - center_y) < 1.8) {
      return wy;
    }
    return center_y;
  };
  const double y_fl = sample_wheel(-kHalfTr, kHalfWb);
  const double y_fr = sample_wheel(kHalfTr, kHalfWb);
  const double y_rl = sample_wheel(-kHalfTr, -kHalfWb);
  const double y_rr = sample_wheel(kHalfTr, -kHalfWb);
  out_y = have_center ? (0.25 * (y_fl + y_fr + y_rl + y_rr)) : fallback_y;

  const double y_front = 0.5 * (y_fl + y_fr);
  const double y_rear = 0.5 * (y_rl + y_rr);
  const double y_right = 0.5 * (y_fr + y_rr);
  const double y_left = 0.5 * (y_fl + y_rl);
  const double slope_pitch = std::clamp(std::atan2(y_front - y_rear, 2.0 * kHalfWb), -0.26, 0.26);
  const double slope_roll = std::clamp(std::atan2(y_right - y_left, 2.0 * kHalfTr), -0.22, 0.22);

  const drive::Quat q_yaw{0.0, std::sin(heading * 0.5), 0.0, std::cos(heading * 0.5)};
  const drive::Quat q_pitch{std::sin(-slope_pitch * 0.5), 0.0, 0.0, std::cos(-slope_pitch * 0.5)};
  const drive::Quat q_roll{0.0, 0.0, std::sin(slope_roll * 0.5), std::cos(slope_roll * 0.5)};
  out_ori = quat_mul_norm(q_yaw, quat_mul_norm(q_pitch, q_roll));
}

bool walk_roads_along(const traffic::Roads& roads, int& road_idx, double& s, int& dir, double dist_m,
                      uint32_t branch_salt) {
  if (road_idx < 0 || size_t(road_idx) >= roads.roads().size() || dist_m < 0.0) return false;
  double rem = dist_m;
  for (int hops = 0; hops < 12; ++hops) {
    const auto& rd = roads.roads()[size_t(road_idx)];
    if (rd.length <= 0.1 || rd.nodes.size() < 2u) return false;
    const double next_s = s + double(dir) * rem;
    if (next_s >= 0.0 && next_s <= rd.length) {
      s = next_s;
      return true;
    }
    const double consumed = (dir > 0) ? std::max(0.0, rd.length - s) : std::max(0.0, s);
    rem = std::max(0.0, rem - consumed);
    const uint32_t end_node = (dir > 0) ? rd.nodes.back() : rd.nodes.front();
    std::array<double, 2> end_tan{0.0, 1.0};
    (void)roads.point_at(road_idx, (dir > 0) ? rd.length : 0.0, nullptr, &end_tan);
    const double in_x = end_tan[0] * double(dir);
    const double in_z = end_tan[1] * double(dir);

    int best_road = -1;
    int best_dir = 1;
    double best_s = 0.0;
    double best_score = -1e9;
    if (end_node < roads.node_count()) {
      const auto& adj = roads.at_node(end_node);
      for (size_t ai = 0; ai < adj.size(); ++ai) {
        const int nr_idx = adj[ai].first;
        const int npos = adj[ai].second;
        if (nr_idx == road_idx || nr_idx < 0 || size_t(nr_idx) >= roads.roads().size()) continue;
        const auto& nr = roads.roads()[size_t(nr_idx)];
        if (nr.disabled || nr.nodes.size() < 2u || npos < 0 || size_t(npos) >= nr.s.size()) continue;
        auto consider = [&](int cand_dir) {
          const double cs = nr.s[size_t(npos)];
          std::array<double, 2> ctan{0.0, 1.0};
          (void)roads.point_at(nr_idx, cs, nullptr, &ctan);
          const double dot_v = in_x * (ctan[0] * double(cand_dir)) + in_z * (ctan[1] * double(cand_dir));
          if (dot_v < -0.35) return;
          const double score = dot_v + double((branch_salt * 31u + uint32_t(nr_idx) * 17u) & 15u) * 0.012;
          if (score > best_score) {
            best_score = score;
            best_road = nr_idx;
            best_dir = cand_dir;
            best_s = cs;
          }
        };
        if (size_t(npos + 1) < nr.nodes.size()) consider(1);
        if (npos > 0 && !nr.oneway) consider(-1);
      }
    }
    if (best_road < 0) {
      if (!rd.oneway) {
        dir = -dir;
        s = std::clamp(s, 0.0, rd.length);
        return true;
      }
      return false;
    }
    road_idx = best_road;
    dir = best_dir;
    s = best_s;
  }
  return true;
}

void OpenWorldHeadToHeadDuel::reset() {
  active_ = false;
  finished_ = false;
  winner_ = H2hWinner::kNone;
  rival_settled_ = false;
  rival_name_.clear();
  stake_cr_ = 5000;
  ai_difficulty_ = 50;
  start_pos_ = {};
  start_heading_ = 0.0;
  finish_pos_ = {};
  finish_heading_rad_ = 0.0;
  route_pts_.clear();
  total_distance_m_ = 0.0;
  player_dist_to_finish_m_ = 0.0;
  rival_dist_to_finish_m_ = 0.0;
  player_lead_m_ = 0.0;
  elapsed_s_ = 0.0;
  step_accum_s_ = 0.0;
  rival_vehicle_.reset();
  ai_brain_.reset();
  line_provider_.reset();
}

void OpenWorldHeadToHeadDuel::cancel() {
  reset();
}

void OpenWorldHeadToHeadDuel::build_spline_and_brain() {
  std::vector<drive::Vec3> control;
  if (route_pts_.size() >= 2u) {
    control.reserve(route_pts_.size() + 2u);
    const double d0 =
        std::hypot(double(route_pts_.front()[0]) - start_pos_.x, double(route_pts_.front()[2]) - start_pos_.z);
    if (d0 > 8.0) control.push_back(start_pos_);
    for (const auto& p : route_pts_) {
      const drive::Vec3 v{double(p[0]), double(p[1]), double(p[2])};
      if (control.empty() || std::hypot(v.x - control.back().x, v.z - control.back().z) > 1.0) {
        control.push_back(v);
      }
    }
    const double df = std::hypot(finish_pos_.x - control.back().x, finish_pos_.z - control.back().z);
    if (df > 4.0) control.push_back(finish_pos_);
  } else {
    control.push_back(start_pos_);
    control.push_back(finish_pos_);
  }

  double route_len = 0.0;
  for (size_t i = 1; i < control.size(); ++i) {
    route_len += std::hypot(control[i].x - control[i - 1].x, control[i].z - control[i - 1].z);
  }
  total_distance_m_ = std::max(1.0, route_len);

  double fin_tx = std::sin(start_heading_);
  double fin_tz = std::cos(start_heading_);
  if (control.size() >= 2u) {
    const drive::Vec3& a = control[control.size() - 2u];
    const drive::Vec3& b = control.back();
    const double seg_len = std::hypot(b.x - a.x, b.z - a.z);
    if (seg_len > 1e-4) {
      fin_tx = (b.x - a.x) / seg_len;
      fin_tz = (b.z - a.z) / seg_len;
    }
  }
  finish_heading_rad_ = std::atan2(fin_tx, fin_tz);
  control.push_back({finish_pos_.x + fin_tx * 60.0, finish_pos_.y, finish_pos_.z + fin_tz * 60.0});

  constexpr double kStepM = 6.0;
  std::vector<drive::Vec3> dense;
  dense.reserve(size_t((route_len + 60.0) / kStepM) + 8u);
  dense.push_back(control.front());
  for (size_t i = 1; i < control.size(); ++i) {
    const drive::Vec3& a = control[i - 1];
    const drive::Vec3& b = control[i];
    const double seg_len = std::hypot(b.x - a.x, b.z - a.z);
    if (seg_len < 1e-4) continue;
    const int nsub = std::max(1, static_cast<int>(std::ceil(seg_len / kStepM)));
    for (int k = 1; k <= nsub; ++k) {
      const double t = double(k) / double(nsub);
      dense.push_back({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t});
    }
  }

  race::AiLineFile line_file{};
  line_file.version = 1;
  line_file.closed = false;
  line_file.points.reserve(dense.size());
  constexpr double kHalfWidthM = 6.0;
  for (size_t i = 0; i < dense.size(); ++i) {
    const size_t i0 = (i > 0) ? (i - 1) : 0;
    const size_t i1 = (i + 1 < dense.size()) ? (i + 1) : (dense.size() - 1);
    double tx = dense[i1].x - dense[i0].x;
    double tz = dense[i1].z - dense[i0].z;
    const double tl = std::hypot(tx, tz);
    if (tl > 1e-6) {
      tx /= tl;
      tz /= tl;
    } else {
      tx = fin_tx;
      tz = fin_tz;
    }
    race::AiLinePoint pt{};
    pt.x = static_cast<float>(dense[i].x);
    pt.y = static_cast<float>(dense[i].y);
    pt.z = static_cast<float>(dense[i].z);
    pt.lx = static_cast<float>(-tz * kHalfWidthM);
    pt.ly = 0.0f;
    pt.lz = static_cast<float>(tx * kHalfWidthM);
    pt.offset = 0.0f;
    line_file.points.push_back(pt);
  }

  race::AiDriverProfile prof{};
  prof.skill = difficulty_to_ai_skill(ai_difficulty_);
  prof.aggression = 0.65;
  prof.preferred_lane = 0.0;
  prof.yield_under_blue_flag = false;

  line_provider_ = std::make_unique<race::OwtRacingLineProvider>(std::move(line_file));
  ai_brain_ = std::make_unique<race::UnifiedSplineAiBrain>(*line_provider_, prof);
}

void OpenWorldHeadToHeadDuel::start(const drive::CarParams& rival_params, const drive::Vec3& start_pos,
                                    double start_heading, const drive::Vec3& finish_pos,
                                    const std::vector<std::array<float, 3>>& route_pts, std::string rival_name,
                                    int64_t stake_cr, uint8_t ai_difficulty) {
  reset();
  rival_name_ = std::move(rival_name);
  stake_cr_ = stake_cr;
  ai_difficulty_ = ai_difficulty;
  start_pos_ = start_pos;
  start_heading_ = start_heading;
  finish_pos_ = finish_pos;
  route_pts_ = route_pts;

  const drive::CarParams clean_params = sanitize_rival_params(rival_params);
  rival_vehicle_ = std::make_unique<drive::Vehicle>(clean_params);
  rival_vehicle_->set_ai_controls(true);
  rival_vehicle_->reset(start_pos_, start_heading_);
  build_spline_and_brain();

  const double d_start = std::hypot(start_pos_.x - finish_pos_.x, start_pos_.z - finish_pos_.z);
  player_dist_to_finish_m_ = d_start;
  rival_dist_to_finish_m_ = d_start;
  active_ = true;
}

void OpenWorldHeadToHeadDuel::update_distances_and_finish(const drive::Vehicle& player) {
  const double prev_player = player_dist_to_finish_m_;
  const double prev_rival = rival_dist_to_finish_m_;
  const drive::Vec3 pp = player.position();
  const drive::Vec3 rp = rival_vehicle_->position();
  player_dist_to_finish_m_ = std::hypot(pp.x - finish_pos_.x, pp.z - finish_pos_.z);
  rival_dist_to_finish_m_ = std::hypot(rp.x - finish_pos_.x, rp.z - finish_pos_.z);
  player_lead_m_ = rival_dist_to_finish_m_ - player_dist_to_finish_m_;

  const auto crossing = [](double previous, double current) {
    if (!(current <= kFinishArchRadiusM)) return 2.0;
    if (previous <= kFinishArchRadiusM) return 0.0;
    return (previous - kFinishArchRadiusM) / (previous - current);
  };
  const double player_crossing = crossing(prev_player, player_dist_to_finish_m_);
  const double rival_crossing = crossing(prev_rival, rival_dist_to_finish_m_);
  if (std::min(player_crossing, rival_crossing) > 1.0) return;
  winner_ = player_crossing <= rival_crossing ? H2hWinner::kPlayer : H2hWinner::kRival;
  finished_ = true;
  active_ = false;
}

void OpenWorldHeadToHeadDuel::step(double dt_s, const drive::Ground& ground, const drive::Vehicle& player) {
  if (!active_ || !rival_vehicle_ || !ai_brain_ || !std::isfinite(dt_s) || dt_s <= 0.0) return;

  if (!rival_settled_) {
    rival_vehicle_->settle_on_ground(ground);
    rival_settled_ = true;
  }

  constexpr double kStep = drive::Vehicle::kStep;
  step_accum_s_ += dt_s;
  int steps = 0;
  while (step_accum_s_ + 1e-9 >= kStep && steps < 64) {
    step_accum_s_ = std::max(0.0, step_accum_s_ - kStep);
    elapsed_s_ += kStep;
    const std::array<const drive::Vehicle*, 2> field{&player, rival_vehicle_.get()};
    const drive::Input ai_in = ai_brain_->compute_input(1u, *rival_vehicle_, field, nullptr, nullptr, kStep);
    rival_vehicle_->step(ai_in, ground);
    ++steps;
    update_distances_and_finish(player);
    if (finished_) break;
  }
}

H2hSnapshot OpenWorldHeadToHeadDuel::capture_snapshot() const {
  H2hSnapshot snap{};
  snap.active = active_;
  snap.finished = finished_;
  snap.winner = winner_;
  snap.rival_settled = rival_settled_;
  snap.rival_name = rival_name_;
  snap.stake_cr = stake_cr_;
  snap.ai_difficulty = ai_difficulty_;
  snap.start_pos = start_pos_;
  snap.start_heading = start_heading_;
  snap.finish_pos = finish_pos_;
  snap.finish_heading_rad = finish_heading_rad_;
  snap.route_pts = route_pts_;
  snap.total_distance_m = total_distance_m_;
  snap.player_dist_to_finish_m = player_dist_to_finish_m_;
  snap.rival_dist_to_finish_m = rival_dist_to_finish_m_;
  snap.player_lead_m = player_lead_m_;
  snap.elapsed_s = elapsed_s_;
  snap.step_accum_s = step_accum_s_;
  if (rival_vehicle_) snap.rival_vehicle.emplace(*rival_vehicle_);
  return snap;
}

void OpenWorldHeadToHeadDuel::restore_snapshot(const H2hSnapshot& snap) {
  reset();
  active_ = snap.active && snap.rival_vehicle.has_value();
  finished_ = snap.finished;
  winner_ = snap.winner;
  rival_settled_ = snap.rival_settled;
  rival_name_ = snap.rival_name;
  stake_cr_ = snap.stake_cr;
  ai_difficulty_ = snap.ai_difficulty;
  start_pos_ = snap.start_pos;
  start_heading_ = snap.start_heading;
  finish_pos_ = snap.finish_pos;
  finish_heading_rad_ = snap.finish_heading_rad;
  route_pts_ = snap.route_pts;
  total_distance_m_ = snap.total_distance_m;
  player_dist_to_finish_m_ = snap.player_dist_to_finish_m;
  rival_dist_to_finish_m_ = snap.rival_dist_to_finish_m;
  player_lead_m_ = snap.player_lead_m;
  elapsed_s_ = snap.elapsed_s;
  step_accum_s_ = snap.step_accum_s;
  if (snap.rival_vehicle.has_value()) {
    rival_vehicle_ = std::make_unique<drive::Vehicle>(*snap.rival_vehicle);
    build_spline_and_brain();
  }
}

}  // namespace carview
