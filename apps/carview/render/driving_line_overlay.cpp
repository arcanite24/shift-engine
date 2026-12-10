#include "render/driving_line_overlay.h"

#include <algorithm>
#include <cmath>

#include "race/racing_line_provider.h"
#include "traffic/gps.h"
#include "world/vfx.h"

namespace carview {
namespace {

race::RaceLine build_overlay_race_line(const race::IRacingLineProvider& provider) {
  const auto& points = provider.ai_line().points;
  if (points.size() >= 9) return provider.build_unrolled_race_line(nullptr, 3);
  race::RaceLine path;
  path.closed = provider.is_closed_circuit();
  auto& line = path.line;
  const int copies = path.closed ? 4 : 1;
  for (int lap = 0; lap < copies; ++lap) {
    for (const auto& p : points) {
      const float step = line.x.empty() ? 0.0f : std::hypot(p.race_x() - line.x.back(), p.race_z() - line.z.back());
      if (lap == 1 && &p == &points.front()) path.lap_length = line.length() + step;
      if (!line.x.empty() && step < 1e-3f) continue;
      line.dist.push_back(float(line.length()) + step);
      line.x.push_back(p.race_x());
      line.y.push_back(p.race_y());
      line.z.push_back(p.race_z());
    }
  }
  line.plan_geometry();
  return path;
}

drive::RacingLine build_gps_line(const traffic::GpsRoute& route, double progress, double ahead) {
  drive::RacingLine line;
  if (route.s.size() != route.points.size() || route.s.size() < 2) return line;
  const auto begin = std::lower_bound(route.s.begin(), route.s.end(), progress - 110.0);
  const auto end = std::upper_bound(begin, route.s.end(), progress + ahead + 24.0);
  const size_t first = begin == route.s.begin() ? 0 : size_t(begin - route.s.begin()) - 1;
  const size_t last = std::min(route.s.size(), size_t(end - route.s.begin()) + 1);
  for (size_t i = first; i < last; ++i) {
    if (!line.dist.empty() && route.s[i] - line.dist.back() < 0.01) continue;
    const auto& p = route.points[i];
    line.x.push_back(float(p.x));
    line.y.push_back(float(p.y));
    line.z.push_back(float(p.z));
    line.dist.push_back(float(route.s[i]));
    line.room_left.push_back(i < route.half_width.size() ? route.half_width[i] : 3.0f);
    line.room_right.push_back(line.room_left.back());
    line.surface_grip.push_back(i < route.surface_grip.size() ? route.surface_grip[i] : 1.0f);
  }
  line.plan_geometry();
  return line;
}

world::SkidVertex skid_vertex(const drive::DrivingLineVertex& v) {
  world::SkidVertex result{};
  result.pos = {v.x, v.y, v.z};
  result.normal = {0.0f, 1.0f, 0.0f};
  result.uv = {v.u, v.s};
  result.rgba = {v.r, v.g, v.b, v.a};
  return result;
}

void append_chevron(const drive::DrivingLineVertex* quad, std::vector<world::SkidVertex>& out) {
  // The shared mesh emits left-back, right-back, right-front, then left-back, right-front, left-front.
  const auto left_back = skid_vertex(quad[0]);
  const auto right_back = skid_vertex(quad[1]);
  const auto right_front = skid_vertex(quad[2]);
  const auto left_front = skid_vertex(quad[5]);
  auto point = [&](float u, float v) {
    auto result = v < 0.5f ? left_back : left_front;
    for (size_t axis = 0; axis < 3; ++axis) {
      result.pos[axis] = std::lerp(std::lerp(left_back.pos[axis], right_back.pos[axis], u),
                                   std::lerp(left_front.pos[axis], right_front.pos[axis], u), v);
    }
    result.rgba[3] = uint8_t(std::lerp(float(left_back.rgba[3]), float(left_front.rgba[3]), v));
    return result;
  };
  const auto tip = point(0.5f, 1.0f);
  const auto notch = point(0.5f, 0.67f);
  const auto left_wing = point(0.0f, 0.32f);
  const auto right_wing = point(1.0f, 0.32f);
  out.insert(out.end(), {left_back, notch, left_wing, left_wing, notch, tip, notch, right_back, right_wing, notch,
                         right_wing, tip});
}

}  // namespace

void DrivingLineOverlay::build(const race::IRacingLineProvider* race_line, double race_progress_m,
                               const traffic::GpsNavigator* gps, const drive::Vehicle& player,
                               const drive::Ground* ground, double time_s, drive::DrivingLineMode mode, bool chevrons,
                               std::vector<world::SkidVertex>& out) {
  out.clear();
  if (race_provider_ != race_line || time_s < time_s_) {
    race_provider_ = race_line;
    race_line_ = {};
    race_lap_length_ = 0.0;
    if (race_line && race_line->ai_line().points.size() >= 2) {
      auto path = build_overlay_race_line(*race_line);
      race_line_ = std::move(path.line);
      race_lap_length_ = path.closed ? path.lap_length : 0.0;
    }
  }
  if (player_ != &player || time_s < time_s_) {
    player_ = &player;
    braking_ = drive::BrakingTable::build(player.params());
    speed_.reset();
  }
  const double display_speed = speed_.update(std::abs(player.speed()), time_s - time_s_);
  time_s_ = time_s;
  if (mode == drive::DrivingLineMode::kOff) return;

  const auto source = driving_line_source(
      race_line_.size() >= 2, gps && gps->active() && gps->route().valid && gps->guidance().off_route_m <= 28.0);
  if (source == DrivingLineSource::kNone) return;
  drive::DrivingLineOptions options;
  options.half_width_m = chevrons ? 0.95 : options.half_width_m;
  // The scene overlay lifts vertex-color geometry by 0.065 m and ribbon geometry by 0.045 m.
  options.lift_m = chevrons ? 0.015 : 0.020;
  options.sample_step_m = chevrons ? 2.0 : options.sample_step_m;
  drive::RacingLine gps_line;
  const drive::RacingLine* line = &race_line_;
  double hint = race_progress_m;
  double search_radius = 38.0;
  if (source == DrivingLineSource::kGps) {
    hint = gps->guidance().route_progress_m;
    gps_line = build_gps_line(gps->route(), hint, options.ahead_m + options.brake_lookahead_m);
    line = &gps_line;
    search_radius = 90.0;
  } else if (race_lap_length_ > 0.0 && race_line->lap_length_m() > 0.0) {
    hint = race_lap_length_ * (1.0 + race_progress_m / race_line->lap_length_m());
  }
  if (line->size() < 2) return;
  const auto pos = player.position();
  const double progress = local_driving_line_progress(*line, pos, hint, search_radius);
  if (source == DrivingLineSource::kGps) {
    double x, y, z, heading;
    line->pose(progress, 0.0, x, y, z, heading);
    const auto forward = drive::rotate(player.orientation(), {0.0, 0.0, 1.0});
    if (display_speed > 3.0 && forward.x * std::sin(heading) + forward.z * std::cos(heading) < -0.55) return;
    if (line->length() - progress < options.ahead_m) options.far_fade_m = 6.0;
  }
  if (chevrons) {
    constexpr double period = 4.0;
    options.behind_m = period + std::fmod(progress, period);
  }
  std::vector<drive::DrivingLineSample> samples;
  drive::build_driving_line(*line, braking_, progress, display_speed, mode, samples, options);
  for (auto& sample : samples) {
    if (chevrons && sample.dist < progress + 3.2) sample.color.a = 0;
    if (ground)
      ground_driving_line_edges(*ground, sample, options.half_width_m, source == DrivingLineSource::kGps ? 6.0 : 2.5);
  }
  std::vector<drive::DrivingLineVertex> triangles;
  drive::build_driving_line_mesh(samples, options.half_width_m, options.lift_m, triangles);
  out.reserve(triangles.size());
  if (chevrons) {
    for (size_t i = 0; i < triangles.size(); i += 6) {
      if (std::lround(triangles[i].s / options.sample_step_m) % 2 == 0) append_chevron(&triangles[i], out);
    }
  } else {
    for (const auto& vertex : triangles) out.push_back(skid_vertex(vertex));
  }
}

}  // namespace carview
