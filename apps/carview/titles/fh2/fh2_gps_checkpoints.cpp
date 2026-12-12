#include "titles/fh2/fh2_gps_checkpoints.h"

#include <algorithm>
#include <cmath>

#include "titles/fh2/fh2_freeroam_activities.h"
#include "titles/fh2/fh2_road_director.h"

namespace carview {
namespace {

bool walk_road_toward_dest(const traffic::Roads* roads, bool has_dest, double dest_x, double dest_z, int& r, double& s,
                           int& d, double dist) {
  if (!roads || r < 0 || size_t(r) >= roads->roads().size()) return false;
  if (!has_dest) return walk_roads_along(*roads, r, s, d, dist, 0u);

  double rem = dist;
  for (int hops = 0; hops < 8; ++hops) {
    const auto& rd = roads->roads()[size_t(r)];
    if (rd.length <= 0.1 || rd.nodes.size() < 2u) return false;
    const double next_s = s + double(d) * rem;
    if (next_s >= 0.0 && next_s <= rd.length) {
      s = next_s;
      return true;
    }
    rem = std::max(0.0, rem - ((d > 0) ? std::max(0.0, rd.length - s) : std::max(0.0, s)));
    const uint32_t end_node = (d > 0) ? rd.nodes.back() : rd.nodes.front();
    std::array<double, 2> end_tan{0.0, 1.0};
    const traffic::P3 end_pt = roads->point_at(r, (d > 0) ? rd.length : 0.0, nullptr, &end_tan);
    const double in_x = end_tan[0] * double(d);
    const double in_z = end_tan[1] * double(d);
    double gx = dest_x - end_pt.x;
    double gz = dest_z - end_pt.z;
    const double gl = std::hypot(gx, gz);
    if (gl > 1e-4) {
      gx /= gl;
      gz /= gl;
    } else {
      gx = in_x;
      gz = in_z;
    }

    int best_r = -1;
    int best_d = 1;
    double best_s = 0.0;
    double best_score = -1e9;
    if (end_node < roads->node_count()) {
      for (const auto& nb : roads->at_node(end_node)) {
        const int nr_idx = nb.first;
        const int npos = nb.second;
        if (nr_idx == r || nr_idx < 0 || size_t(nr_idx) >= roads->roads().size()) continue;
        const auto& nr = roads->roads()[size_t(nr_idx)];
        if (nr.disabled || nr.nodes.size() < 2u || npos < 0 || size_t(npos) >= nr.s.size()) continue;
        auto consider = [&](int cand_dir) {
          const double cs = nr.s[size_t(npos)];
          std::array<double, 2> ctan{0.0, 1.0};
          (void)roads->point_at(nr_idx, cs, nullptr, &ctan);
          const double ox = ctan[0] * double(cand_dir);
          const double oz = ctan[1] * double(cand_dir);
          const double fwd_dot = in_x * ox + in_z * oz;
          if (fwd_dot < -0.45) return;
          const double score = fwd_dot * 0.45 + (gx * ox + gz * oz) * 0.55;
          if (score > best_score) {
            best_score = score;
            best_r = nr_idx;
            best_d = cand_dir;
            best_s = cs;
          }
        };
        if (size_t(npos + 1) < nr.nodes.size()) consider(1);
        if (npos > 0 && !nr.oneway) consider(-1);
      }
    }
    if (best_r < 0) return false;
    r = best_r;
    d = best_d;
    s = best_s;
  }
  return false;
}

float sample_ground_y(const world::ICollisionWorld& col, double x, double z, double fallback_y) {
  return float(sample_fh2_safe_road_ground_y(col, x, z, fallback_y));
}

void compute_road_aligned_heading(const traffic::Roads* roads_ptr, double x, double z, double search_r, double& fx,
                                  double& fz) {
  if (!roads_ptr) return;
  const auto dhit = roads_ptr->nearest(x, z, false, search_r);
  if (dhit.road < 0) return;
  std::array<double, 2> dtan{fx, fz};
  (void)roads_ptr->point_at(dhit.road, dhit.s, nullptr, &dtan);
  const double sign = (dtan[0] * fx + dtan[1] * fz >= 0.0) ? 1.0 : -1.0;
  fx = dtan[0] * sign;
  fz = dtan[1] * sign;
}

void append_extra_finish_arch(const CheckpointArchGpuPose* extra_finish_arch, const drive::Vec3& ppos,
                              const world::ICollisionWorld& col, float time_sec,
                              std::vector<CheckpointArchGpuPose>& out_checkpoints,
                              std::vector<world::ParticleSprite>& alpha_sprites,
                              std::vector<world::ParticleSprite>& add_sprites) {
  if (!extra_finish_arch) return;
  const double fdist =
      std::hypot(double(extra_finish_arch->center[0]) - ppos.x, double(extra_finish_arch->center[2]) - ppos.z);
  if (fdist > 750.0) return;
  std::vector<CheckpointArchGpuPose> single_fin{*extra_finish_arch};
  out_checkpoints.push_back(*extra_finish_arch);
  append_fh2_checkpoint_smoke_flares(single_fin, col, {float(ppos.x), float(ppos.y), float(ppos.z)}, time_sec,
                                     alpha_sprites, add_sprites);
}

bool eval_racing_line_at_s(const std::vector<race::AiLinePoint>& pts, const std::vector<double>& cum_s, bool closed,
                           double total_len, double s_raw, double fallback_fx, double fallback_fz, double& ox,
                           double& oy, double& oz, double& tx, double& tz, float& hw) {
  const size_t n = pts.size();
  double s_q = s_raw;
  if (closed) {
    s_q = std::fmod(s_q, total_len);
    if (s_q < 0.0) s_q += total_len;
  } else if (s_q < 0.0 || s_q > total_len) {
    return false;
  }
  auto it = std::lower_bound(cum_s.begin(), cum_s.end(), s_q);
  size_t i1 = size_t(std::distance(cum_s.begin(), it));
  if (i1 == 0) i1 = 1;
  if (i1 >= cum_s.size()) i1 = cum_s.size() - 1u;
  const size_t i0 = i1 - 1u;
  const auto& a = pts[i0 % n];
  const auto& b = pts[i1 % n];
  const double seg_len = std::max(1e-5, cum_s[i1] - cum_s[i0]);
  const double u = std::clamp((s_q - cum_s[i0]) / seg_len, 0.0, 1.0);
  ox = double(a.x) + (double(b.x) - double(a.x)) * u;
  oy = double(a.y) + (double(b.y) - double(a.y)) * u;
  oz = double(a.z) + (double(b.z) - double(a.z)) * u;
  const double dx = double(b.x) - double(a.x);
  const double dz = double(b.z) - double(a.z);
  const double dl = std::hypot(dx, dz);
  tx = (dl > 1e-5) ? (dx / dl) : fallback_fx;
  tz = (dl > 1e-5) ? (dz / dl) : fallback_fz;
  const float hwa = std::hypot(a.lx, a.lz);
  const float hwb = std::hypot(b.lx, b.lz);
  hw = float(double(hwa) + (double(hwb) - double(hwa)) * u);
  return true;
}

bool build_event_line_checkpoints(const drive::Vec3& ppos, double pfx, double pfz, const world::ICollisionWorld& col,
                                  const race::IRacingLineProvider& racing_line, std::string_view mode_lo,
                                  const std::array<float, 3>& event_accent, float time_sec,
                                  std::vector<CheckpointArchGpuPose>& out_checkpoints,
                                  std::vector<world::ParticleSprite>& alpha_sprites,
                                  std::vector<world::ParticleSprite>& add_sprites) {
  const auto& pts = racing_line.ai_line().points;
  const bool closed = racing_line.is_closed_circuit();
  const size_t n = pts.size();
  if (n < 2u) return false;

  std::vector<double> cum_s(closed ? (n + 1u) : n, 0.0);
  for (size_t i = 1; i < n; ++i) {
    cum_s[i] =
        cum_s[i - 1u] + std::hypot(double(pts[i].x) - double(pts[i - 1u].x), double(pts[i].z) - double(pts[i - 1u].z));
  }
  if (closed) {
    cum_s[n] =
        cum_s[n - 1u] + std::hypot(double(pts[0].x) - double(pts[n - 1u].x), double(pts[0].z) - double(pts[n - 1u].z));
  }
  const double total_len = cum_s.back();
  if (total_len <= 20.0) return false;

  double s_player = 0.0;
  double best_d2 = 1e30;
  for (size_t i = 0; i + 1 < cum_s.size(); ++i) {
    const auto& a = pts[i];
    const auto& b = pts[(i + 1) % n];
    const double dx = double(b.x) - a.x, dz = double(b.z) - a.z;
    const double len2 = dx * dx + dz * dz;
    if (len2 == 0.0) continue;
    const double t = std::clamp(((ppos.x - a.x) * dx + (ppos.z - a.z) * dz) / len2, 0.0, 1.0);
    const double ex = a.x + t * dx - ppos.x, ey = std::lerp(double(a.y), double(b.y), t) - ppos.y;
    const double ez = a.z + t * dz - ppos.z;
    const double d2 = ex * ex + ey * ey + ez * ez;
    if (d2 < best_d2) {
      best_d2 = d2;
      s_player = std::lerp(cum_s[i], cum_s[i + 1], t);
    }
  }
  constexpr double kCpStepM = 180.0;
  constexpr double kFirstAnchorM = 65.0;
  const double min_ahead_s = s_player + 30.0;
  const double first_s = (min_ahead_s > kFirstAnchorM)
                             ? (kFirstAnchorM + std::ceil((min_ahead_s - kFirstAnchorM) / kCpStepM) * kCpStepM)
                             : kFirstAnchorM;
  const double rem_to_finish = closed ? (total_len - s_player) : std::max(0.0, total_len - s_player);
  const bool show_finish = rem_to_finish >= 20.0 && rem_to_finish <= 680.0;

  // Closed asphalt circuits (e.g. Sisteron Citadel Circuit) use real disc Horizon barriers,
  // start/finish gantries, and the 3D green/yellow/red driving line rather than procedural
  // smoke-flare arches or an overlapping cyan GPS ribbon.
  if (closed && mode_lo != "showcase" && mode_lo != "bucketlist") {
    return true;
  }

  for (int k = 0; k < 3; ++k) {
    const double sc = first_s + double(k) * kCpStepM;
    if (!closed && sc > total_len - 40.0) break;
    if (show_finish && std::fabs(sc - total_len) < 45.0) continue;
    double cx = 0.0, cy = 0.0, cz = 0.0, tx = 0.0, tz = 1.0;
    float hw = 6.0f;
    if (!eval_racing_line_at_s(pts, cum_s, closed, total_len, sc, pfx, pfz, cx, cy, cz, tx, tz, hw)) continue;
    CheckpointArchGpuPose cp{};
    cp.center = {float(cx), sample_ground_y(col, cx, cz, cy), float(cz)};
    cp.heading_rad = float(std::atan2(tx, tz));
    cp.width_m = std::clamp(hw > 1.0f ? (hw * 2.0f + 2.5f) : 14.0f, 12.0f, 18.0f);
    cp.accent_rgb = event_accent;
    out_checkpoints.push_back(cp);
  }

  if (show_finish) {
    double cx = 0.0, cy = 0.0, cz = 0.0, tx = 0.0, tz = 1.0;
    float hw = 7.0f;
    if (eval_racing_line_at_s(pts, cum_s, closed, total_len, closed ? 0.0 : total_len, pfx, pfz, cx, cy, cz, tx, tz,
                              hw)) {
      CheckpointArchGpuPose fin{};
      fin.center = {float(cx), sample_ground_y(col, cx, cz, cy), float(cz)};
      fin.heading_rad = float(std::atan2(tx, tz));
      fin.width_m = std::clamp(hw > 1.0f ? (hw * 2.0f + 3.5f) : 16.0f, 14.0f, 20.0f);
      fin.accent_rgb = {1.00f, 0.82f, 0.14f};
      fin.is_finish = true;
      out_checkpoints.push_back(fin);
    }
  }

  append_fh2_checkpoint_smoke_flares(out_checkpoints, col, {float(ppos.x), float(ppos.y), float(ppos.z)}, time_sec,
                                     alpha_sprites, add_sprites);
  return true;
}

struct NavDestinationInfo {
  bool has_dest = false;
  double dest_x = 0.0;
  double dest_y = 0.0;
  double dest_z = 0.0;
  const traffic::GpsRoute* route = nullptr;
  double gps_route_progress_m = 0.0;
};

NavDestinationInfo resolve_fh2_destination(const shift::games::fh2::Fh2OpenWorldSession* fh2_session,
                                           const drive::Vec3& ppos, bool has_map_waypoint,
                                           const std::array<double, 3>& map_waypoint_pos) {
  NavDestinationInfo d{};
  d.dest_y = ppos.y;
  if (fh2_session && fh2_session->navigation().gps_navigator().active()) {
    const auto& gnav = fh2_session->navigation().gps_navigator();
    d.route = &gnav.route();
    d.dest_x = d.route->dest_x;
    d.dest_z = d.route->dest_z;
    if (std::hypot(d.dest_x - d.route->snapped_dest_x, d.dest_z - d.route->snapped_dest_z) <= 24.0)
      d.dest_y = d.route->points.back().y;
    d.has_dest = true;
    d.gps_route_progress_m = gnav.guidance().route_progress_m;
  } else if (fh2_session && !fh2_session->navigation().ready() && fh2_session->road_trip().active_hub()) {
    const auto* hub = fh2_session->road_trip().active_hub();
    d.dest_x = hub->position[0];
    d.dest_y = hub->position[1];
    d.dest_z = hub->position[2];
    d.has_dest = true;
  } else if (has_map_waypoint) {
    d.dest_x = map_waypoint_pos[0];
    d.dest_y = map_waypoint_pos[1];
    d.dest_z = map_waypoint_pos[2];
    d.has_dest = true;
  }
  return d;
}

void build_event_nav_checkpoints(const drive::Vec3& ppos, double pfx, double pfz, const traffic::Roads* roads_ptr,
                                 const world::ICollisionWorld& col, const NavDestinationInfo& dst,
                                 const std::array<float, 3>& event_accent, float time_sec,
                                 std::vector<CheckpointArchGpuPose>& out_checkpoints,
                                 std::vector<world::ParticleSprite>& alpha_sprites,
                                 std::vector<world::ParticleSprite>& add_sprites) {
  std::vector<Fh2GpsPathSample> path_samples;
  double anchor_phase_m = 0.0;
  bool world_locked_phase = false;
  double path_len = 0.0;
  if (dst.route) {
    anchor_phase_m = dst.gps_route_progress_m;
    world_locked_phase = true;
    path_len = std::min(320.0, dst.route->total_length - anchor_phase_m);
  } else {
    sample_fh2_nav_forward_chain(roads_ptr, ppos, pfx, pfz, dst.has_dest, dst.dest_x, dst.dest_z, 300.0, 4.0,
                                 path_samples, anchor_phase_m, world_locked_phase);
    if (path_samples.size() >= 2u) path_len = path_samples.back().s_m;
  }

  constexpr double kChainStepM = 135.0;
  double d1 = 62.0;
  if (world_locked_phase) {
    d1 = kChainStepM - std::fmod(std::max(0.0, anchor_phase_m), kChainStepM);
    if (d1 < 38.0) d1 += kChainStepM;
    if (d1 > path_len - 25.0) d1 = std::min(62.0, path_len * 0.45);
  }
  const double d2 = d1 + kChainStepM;

  auto push_arch_at = [&](double dist_s) {
    if (dist_s < 30.0 || dist_s > path_len) return;
    Fh2GpsPathSample smp{};
    if (const auto* route = dst.route) {
      const double s = std::min(anchor_phase_m + dist_s, route->total_length);
      const auto end = std::lower_bound(route->s.begin(), route->s.end(), s);
      const size_t i = size_t(end - route->s.begin());
      const auto& a = route->points[i - 1];
      const auto& b = route->points[i];
      const double t = std::clamp((s - route->s[i - 1]) / (route->s[i] - route->s[i - 1]), 0.0, 1.0);
      smp = {std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t), std::lerp(a.z, b.z, t), b.x - a.x, b.z - a.z, s};
    } else if (!eval_fh2_path_at_s(path_samples, dist_s, smp)) {
      return;
    }
    CheckpointArchGpuPose cp{};
    cp.center = {float(smp.x), sample_ground_y(col, smp.x, smp.z, smp.y), float(smp.z)};
    cp.heading_rad = float(std::atan2(smp.tx, smp.tz));
    cp.width_m = 14.0f;
    cp.accent_rgb = event_accent;
    out_checkpoints.push_back(cp);
  };

  push_arch_at(d1);
  if (d2 <= path_len) {
    push_arch_at(d2);
  } else if (path_len > d1 + 45.0) {
    push_arch_at(path_len - 8.0);
  }

  if (dst.has_dest) {
    const double dest_dist = std::hypot(dst.dest_x - ppos.x, dst.dest_z - ppos.z);
    if (dest_dist <= 280.0 && dest_dist >= 16.0) {
      double fx = (dst.dest_x - ppos.x) / dest_dist;
      double fz = (dst.dest_z - ppos.z) / dest_dist;
      compute_road_aligned_heading(roads_ptr, dst.dest_x, dst.dest_z, 65.0, fx, fz);
      CheckpointArchGpuPose fin{};
      fin.center = {float(dst.dest_x), sample_ground_y(col, dst.dest_x, dst.dest_z, dst.dest_y), float(dst.dest_z)};
      fin.heading_rad = float(std::atan2(fx, fz));
      fin.width_m = 16.0f;
      fin.accent_rgb = {1.00f, 0.66f, 0.10f};
      fin.is_finish = true;
      out_checkpoints.push_back(fin);
    }
  }

  append_fh2_checkpoint_smoke_flares(out_checkpoints, col, {float(ppos.x), float(ppos.y), float(ppos.z)}, time_sec,
                                     alpha_sprites, add_sprites);
}

}  // namespace

bool eval_fh2_path_at_s(const std::vector<Fh2GpsPathSample>& path, double target_s, Fh2GpsPathSample& out) {
  if (path.size() < 2u || !std::isfinite(target_s) || target_s < path.front().s_m || target_s > path.back().s_m)
    return false;
  auto it = std::lower_bound(path.begin(), path.end(), target_s,
                             [](const Fh2GpsPathSample& p, double s) { return p.s_m < s; });
  if (it == path.begin()) {
    out = path.front();
    return true;
  }
  if (it == path.end()) {
    out = path.back();
    return true;
  }
  const auto& b = *it;
  const auto& a = *(it - 1);
  const double span = std::max(1e-5, b.s_m - a.s_m);
  const double u = std::clamp((target_s - a.s_m) / span, 0.0, 1.0);
  out.x = a.x + (b.x - a.x) * u;
  out.y = a.y + (b.y - a.y) * u;
  out.z = a.z + (b.z - a.z) * u;
  const double tx = a.tx + (b.tx - a.tx) * u;
  const double tz = a.tz + (b.tz - a.tz) * u;
  const double tl = std::hypot(tx, tz);
  out.tx = (tl > 1e-5) ? (tx / tl) : a.tx;
  out.tz = (tl > 1e-5) ? (tz / tl) : a.tz;
  out.s_m = target_s;
  return true;
}

void sample_fh2_nav_forward_chain(const traffic::Roads* roads, const drive::Vec3& ppos, double pfx, double pfz,
                                  bool has_dest, double dest_x, double dest_z, double max_dist_m, double step_m,
                                  std::vector<Fh2GpsPathSample>& out, double& out_anchor_phase_m,
                                  bool& out_used_roads) {
  out.clear();
  out_anchor_phase_m = 0.0;
  out_used_roads = false;
  const double ds = std::max(1.0, step_m);

  if (roads && !roads->roads().empty()) {
    const auto hit = roads->nearest(ppos.x, ppos.z, false, 140.0);
    if (hit.road >= 0 && size_t(hit.road) < roads->roads().size()) {
      int r = hit.road;
      double s = hit.s;
      std::array<double, 2> rtan{pfx, pfz};
      const traffic::P3 pt0 = roads->point_at(r, s, nullptr, &rtan);
      int d = (rtan[0] * pfx + rtan[1] * pfz >= 0.0) ? 1 : -1;
      out_anchor_phase_m = (d > 0) ? s : std::max(0.0, roads->roads()[size_t(r)].length - s);
      out_used_roads = true;
      out.push_back(Fh2GpsPathSample{pt0.x, pt0.y, pt0.z, rtan[0] * double(d), rtan[1] * double(d), 0.0});

      for (double dist = ds; dist <= max_dist_m + 1e-4; dist += ds) {
        if (!walk_road_toward_dest(roads, has_dest, dest_x, dest_z, r, s, d, ds)) break;
        std::array<double, 2> tan{pfx, pfz};
        const traffic::P3 pt = roads->point_at(r, s, nullptr, &tan);
        out.push_back(Fh2GpsPathSample{pt.x, pt.y, pt.z, tan[0] * double(d), tan[1] * double(d), dist});
      }
    }
  }

  if (out.size() >= 4u) return;
  out.clear();
  out_used_roads = false;
  out_anchor_phase_m = 0.0;
  double dir_x = pfx;
  double dir_z = pfz;
  if (has_dest) {
    const double dx = dest_x - ppos.x;
    const double dz = dest_z - ppos.z;
    const double dl = std::hypot(dx, dz);
    if (dl > 15.0) {
      dir_x = dx / dl;
      dir_z = dz / dl;
    }
  }
  for (double dist = 0.0; dist <= max_dist_m + 1e-4; dist += ds) {
    out.push_back(Fh2GpsPathSample{ppos.x + dir_x * dist, ppos.y, ppos.z + dir_z * dist, dir_x, dir_z, dist});
  }
}

void build_fh2_checkpoints(const drive::Vehicle& player, const world::ICollisionWorld& col,
                           const race::IRacingLineProvider* racing_line, const race::RaceDirector& director,
                           const shift::games::fh2::Fh2OpenWorldSession* fh2_session, bool active_event_mode,
                           std::string_view mode_lo, bool has_map_waypoint,
                           const std::array<double, 3>& map_waypoint_pos, float time_sec,
                           std::vector<CheckpointArchGpuPose>& out_checkpoints,
                           std::vector<world::ParticleSprite>& alpha_sprites,
                           std::vector<world::ParticleSprite>& add_sprites,
                           const CheckpointArchGpuPose* extra_finish_arch) {
  out_checkpoints.clear();

  const drive::Vec3 ppos = player.position();
  const drive::Vec3 pfwd = drive::rotate(player.orientation(), {0.0, 0.0, 1.0});
  double pfx = pfwd.x;
  double pfz = pfwd.z;
  const double pfl = std::hypot(pfx, pfz);
  if (pfl > 1e-5) {
    pfx /= pfl;
    pfz /= pfl;
  } else {
    pfx = 0.0;
    pfz = 1.0;
  }

  const traffic::Roads* roads_ptr =
      (fh2_session && fh2_session->navigation().ready() && !fh2_session->navigation().roads().roads().empty())
          ? &fh2_session->navigation().roads()
          : nullptr;
  const std::array<float, 3> event_accent =
      (mode_lo == "showcase") ? std::array<float, 3>{0.10f, 0.80f, 1.00f}
                              : ((mode_lo == "bucketlist") ? std::array<float, 3>{1.00f, 0.72f, 0.12f}
                                                           : std::array<float, 3>{1.00f, 0.38f, 0.06f});

  if (active_event_mode && fh2_session && fh2_session->championship().is_active() && racing_line) {
    const auto* racer = director.racer(0);
    if (!racer || racer->finished) return;
    const auto& gates = director.checkpoint_gates();
    for (size_t i = racer->next_checkpoint_index; i < gates.size() && out_checkpoints.size() < 3; ++i) {
      const auto& gate = gates[i];
      CheckpointArchGpuPose arch{};
      arch.center = {float(gate.x), sample_ground_y(col, gate.x, gate.z, gate.y), float(gate.z)};
      arch.heading_rad = float(std::atan2(gate.dir_x, gate.dir_z));
      arch.width_m = float(2.0 * gate.half_width_m);
      arch.is_finish = gate.is_finish;
      arch.accent_rgb = gate.is_finish ? std::array<float, 3>{1.00f, 0.82f, 0.14f} : event_accent;
      out_checkpoints.push_back(arch);
    }
    append_fh2_checkpoint_smoke_flares(out_checkpoints, col, {float(ppos.x), float(ppos.y), float(ppos.z)}, time_sec,
                                       alpha_sprites, add_sprites);
    return;
  }

  if (active_event_mode && racing_line &&
      build_event_line_checkpoints(ppos, pfx, pfz, col, *racing_line, mode_lo, event_accent, time_sec, out_checkpoints,
                                   alpha_sprites, add_sprites)) {
    return;
  }

  if (active_event_mode && (!fh2_session || !fh2_session->navigation().gps_navigator().guidance().arrived)) {
    const NavDestinationInfo dst = resolve_fh2_destination(fh2_session, ppos, has_map_waypoint, map_waypoint_pos);
    build_event_nav_checkpoints(ppos, pfx, pfz, roads_ptr, col, dst, event_accent, time_sec, out_checkpoints,
                                alpha_sprites, add_sprites);
  }
  append_extra_finish_arch(extra_finish_arch, ppos, col, time_sec, out_checkpoints, alpha_sprites, add_sprites);
}

}  // namespace carview
