#include "runtime/replay_rewind.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>

#include "runtime/replay_internal.h"
#include "shift/core/string_utils.h"

namespace carview {
using namespace replay_detail;
using shift::core::lower_ascii;
namespace {

bool parse_float_str(std::string_view s, float& out) {
  size_t i = 0;
  while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
  if (i >= s.size()) return false;
  std::string tmp(s.substr(i));
  char* endp = nullptr;
  const float v = std::strtof(tmp.c_str(), &endp);
  if (endp == tmp.c_str() || !std::isfinite(v)) return false;
  out = v;
  return true;
}

bool parse_vec3_str(std::string_view s, std::array<float, 3>& out) {
  std::string cleaned(s);
  for (char& c : cleaned) {
    if (c == ',' || c == ';' || c == '(' || c == ')') c = ' ';
  }
  std::istringstream iss(cleaned);
  float x = 0.0f, y = 0.0f, z = 0.0f;
  if (!(iss >> x >> y >> z)) return false;
  if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
  out = {x, y, z};
  return true;
}

// Extracts attribute value (case-insensitive name) from an XML open tag string.
bool extract_xml_attr(std::string_view tag_text, std::string_view attr_lower, std::string& out_val) {
  const std::string low = lower_ascii(tag_text);
  size_t pos = 0;
  while (pos < low.size()) {
    const size_t found = low.find(attr_lower, pos);
    if (found == std::string::npos) return false;
    const bool left_ok =
        (found == 0) || std::isspace(static_cast<unsigned char>(low[found - 1])) || low[found - 1] == '<';
    size_t after = found + attr_lower.size();
    while (after < low.size() && std::isspace(static_cast<unsigned char>(low[after]))) ++after;
    if (left_ok && after < low.size() && low[after] == '=') {
      ++after;
      while (after < low.size() && std::isspace(static_cast<unsigned char>(low[after]))) ++after;
      if (after < tag_text.size() && (tag_text[after] == '"' || tag_text[after] == '\'')) {
        const char quote = tag_text[after++];
        const size_t endq = tag_text.find(quote, after);
        if (endq != std::string_view::npos) {
          out_val = std::string(tag_text.substr(after, endq - after));
          return true;
        }
      }
    }
    pos = found + attr_lower.size();
  }
  return false;
}

// Extracts text body of a child element `<Name>body</Name>` (case-insensitive).
bool extract_xml_child_text(std::string_view block, std::string_view child_lower, std::string& out_body,
                            std::string& out_open_tag) {
  const std::string low = lower_ascii(block);
  const std::string open_prefix = "<" + std::string(child_lower);
  size_t pos = 0;
  while (pos < low.size()) {
    const size_t start = low.find(open_prefix, pos);
    if (start == std::string::npos) return false;
    const size_t after = start + open_prefix.size();
    if (after >= low.size()) return false;
    const char next_ch = low[after];
    if (next_ch != '>' && next_ch != '/' && !std::isspace(static_cast<unsigned char>(next_ch))) {
      pos = after;
      continue;
    }
    const size_t gt = low.find('>', after);
    if (gt == std::string::npos) return false;
    out_open_tag = std::string(block.substr(start, gt - start + 1));
    if (gt > start && low[gt - 1] == '/') {
      out_body.clear();
      return true;
    }
    const std::string close_tag = "</" + std::string(child_lower) + ">";
    const size_t close_pos = low.find(close_tag, gt + 1);
    if (close_pos == std::string::npos) {
      out_body.clear();
      return true;
    }
    out_body = std::string(block.substr(gt + 1, close_pos - (gt + 1)));
    return true;
  }
  return false;
}

bool parse_single_cam_pod(std::string_view open_tag, std::string_view body, TracksideCameraPod& pod) {
  bool has_x = false, has_y = false, has_z = false;
  std::string val;

  if (extract_xml_attr(open_tag, "pos", val) || extract_xml_attr(open_tag, "position", val)) {
    if (parse_vec3_str(val, pod.pos)) has_x = has_y = has_z = true;
  }
  if (!has_x && (extract_xml_attr(open_tag, "x", val) || extract_xml_attr(open_tag, "posx", val))) {
    has_x = parse_float_str(val, pod.pos[0]);
  }
  if (!has_y && (extract_xml_attr(open_tag, "y", val) || extract_xml_attr(open_tag, "posy", val))) {
    has_y = parse_float_str(val, pod.pos[1]);
  }
  if (!has_z && (extract_xml_attr(open_tag, "z", val) || extract_xml_attr(open_tag, "posz", val))) {
    has_z = parse_float_str(val, pod.pos[2]);
  }

  for (const std::string_view k :
       {"trigger_s_m", "trigger_s", "triggerdist", "startdist", "segmentstart", "start_s", "s"}) {
    if (extract_xml_attr(open_tag, k, val) && parse_float_str(val, pod.trigger_s_m)) break;
  }
  for (const std::string_view k : {"min_fov_deg", "min_fov", "minfov", "fovmin", "fov_min"}) {
    if (extract_xml_attr(open_tag, k, val) && parse_float_str(val, pod.min_fov_deg)) break;
  }
  for (const std::string_view k : {"max_fov_deg", "max_fov", "maxfov", "fovmax", "fov_max"}) {
    if (extract_xml_attr(open_tag, k, val) && parse_float_str(val, pod.max_fov_deg)) break;
  }

  if (!body.empty()) {
    std::string child_body, child_open;
    if (!(has_x && has_y && has_z)) {
      if (extract_xml_child_text(body, "position", child_body, child_open) ||
          extract_xml_child_text(body, "pos", child_body, child_open)) {
        if (!child_body.empty() && parse_vec3_str(child_body, pod.pos)) {
          has_x = has_y = has_z = true;
        } else {
          if (extract_xml_attr(child_open, "x", val)) has_x = parse_float_str(val, pod.pos[0]);
          if (extract_xml_attr(child_open, "y", val)) has_y = parse_float_str(val, pod.pos[1]);
          if (extract_xml_attr(child_open, "z", val)) has_z = parse_float_str(val, pod.pos[2]);
        }
      }
      if (!has_x && extract_xml_child_text(body, "x", child_body, child_open))
        has_x = parse_float_str(child_body, pod.pos[0]);
      if (!has_y && extract_xml_child_text(body, "y", child_body, child_open))
        has_y = parse_float_str(child_body, pod.pos[1]);
      if (!has_z && extract_xml_child_text(body, "z", child_body, child_open))
        has_z = parse_float_str(child_body, pod.pos[2]);
    }
    for (const std::string_view k : {"trigger_s_m", "trigger_s", "triggerdist", "startdist", "segmentstart"}) {
      if (extract_xml_child_text(body, k, child_body, child_open) && parse_float_str(child_body, pod.trigger_s_m))
        break;
    }
    for (const std::string_view k : {"min_fov_deg", "min_fov", "minfov", "fovmin"}) {
      if (extract_xml_child_text(body, k, child_body, child_open) && parse_float_str(child_body, pod.min_fov_deg))
        break;
    }
    for (const std::string_view k : {"max_fov_deg", "max_fov", "maxfov", "fovmax"}) {
      if (extract_xml_child_text(body, k, child_body, child_open) && parse_float_str(child_body, pod.max_fov_deg))
        break;
    }
  }
  return has_x && has_y && has_z;
}

}  // namespace

// ===========================================================================
// 2. Replay Director & Trackside TV Broadcast Cameras
// ===========================================================================

const char* replay_camera_mode_name(ReplayCameraMode mode) {
  switch (mode) {
    case ReplayCameraMode::kTvBroadcast:
      return "TV Broadcast";
    case ReplayCameraMode::kChase:
      return "Chase";
    case ReplayCameraMode::kOrbit:
      return "Orbit";
    case ReplayCameraMode::kCockpit:
      return "Cockpit";
    case ReplayCameraMode::kBumper:
      return "Bumper";
  }
  return "TV Broadcast";
}

ReplayCarPose capture_replay_car_pose(const drive::Vehicle& vehicle) {
  ReplayCarPose p{};
  const drive::Vec3 pos = vehicle.position();
  const drive::Quat rot = vehicle.orientation();
  p.pos = {static_cast<float>(pos.x), static_cast<float>(pos.y), static_cast<float>(pos.z)};
  p.ori_wxyz = {static_cast<float>(rot.w), static_cast<float>(rot.x), static_cast<float>(rot.y),
                static_cast<float>(rot.z)};
  p.speed_mps = static_cast<float>(vehicle.speed());
  p.steer_rad = static_cast<float>(vehicle.steer_angle());
  p.wheel_spin_rad = static_cast<float>(vehicle.wheels()[0].spin);
  p.throttle = static_cast<float>(vehicle.applied_throttle());
  p.brake = static_cast<float>(vehicle.shaped_input().brake);
  p.gear = vehicle.gear();
  p.rpm = static_cast<float>(vehicle.rpm());
  return p;
}

std::vector<TracksideCameraPod> MultiGameReplayDirector::build_trackside_tv_cameras(
    const race::IRacingLineProvider& line, float interval_m) {
  std::vector<TracksideCameraPod> pods;
  const SampledPolyline poly = SampledPolyline::build(line);
  if (poly.empty()) return pods;

  const float clamped_interval = std::max(25.0f, interval_m);
  const float total_len = static_cast<float>(poly.total_length);
  const int count = std::max(1, static_cast<int>(std::floor(total_len / clamped_interval + 0.5f)));
  const float step = total_len / static_cast<float>(count);

  pods.reserve(static_cast<size_t>(count));
  int last_side = -1;

  for (int i = 0; i < count; ++i) {
    const float trigger_s = static_cast<float>(i) * step;
    const double pod_s = poly.normalize_s(double(trigger_s) + 0.35 * double(step));
    const auto ev = poly.evaluate(pod_s);
    const double kappa = poly.curvature_at(pod_s, 10.0);

    // Place on the outside of pronounced corners; otherwise alternate left/right along straights.
    int side_right = -last_side;
    if (std::fabs(kappa) > 0.0025) {
      side_right = (kappa > 0.0) ? -1 : 1;
    }
    last_side = side_right;

    // Horizontal right vector for tangent (tx, 0, tz) in (+X right, +Y up, +Z forward) frame.
    const float rx = static_cast<float>(ev.tz);
    const float rz = static_cast<float>(-ev.tx);
    const float lateral_offset = std::clamp(static_cast<float>(ev.half_width) + 6.5f, 12.0f, 18.0f);
    // Vary pod elevation naturally between +5.5 m and +9.0 m for broadcast variety.
    const float elev = 5.5f + 1.75f * static_cast<float>(i % 3);  // 5.5, 7.25, 9.0 m

    TracksideCameraPod pod{};
    pod.pos = {
        static_cast<float>(ev.x) + rx * (static_cast<float>(side_right) * lateral_offset),
        static_cast<float>(ev.y) + elev,
        static_cast<float>(ev.z) + rz * (static_cast<float>(side_right) * lateral_offset),
    };
    pod.trigger_s_m = trigger_s;
    pod.min_fov_deg = 22.0f;
    pod.max_fov_deg = 50.0f;
    pods.push_back(pod);
  }

  return pods;
}

std::vector<TracksideCameraPod> MultiGameReplayDirector::parse_track_seg_cams_xml(std::string_view xml) {
  std::vector<TracksideCameraPod> pods;
  if (xml.empty()) return pods;

  const std::string low = lower_ascii(xml);
  constexpr std::array<std::string_view, 5> kCamTags = {
      "tracksegcam", "trackcamera", "segcam", "camera", "cam",
  };

  size_t pos = 0;
  while (pos < low.size()) {
    const size_t lt = low.find('<', pos);
    if (lt == std::string::npos) break;
    if (lt + 1 >= low.size()) break;
    if (low[lt + 1] == '/' || low[lt + 1] == '!' || low[lt + 1] == '?') {
      pos = lt + 2;
      continue;
    }

    size_t name_end = lt + 1;
    while (name_end < low.size() &&
           (std::isalnum(static_cast<unsigned char>(low[name_end])) || low[name_end] == '_' || low[name_end] == '-')) {
      ++name_end;
    }
    const std::string_view tag_name(low.data() + lt + 1, name_end - (lt + 1));

    bool is_cam_tag = false;
    for (const auto& candidate : kCamTags) {
      if (tag_name == candidate) {
        is_cam_tag = true;
        break;
      }
    }
    if (!is_cam_tag) {
      pos = name_end;
      continue;
    }

    const size_t gt = low.find('>', name_end);
    if (gt == std::string::npos) break;

    const bool self_closing = (gt > lt && low[gt - 1] == '/');
    const std::string_view open_tag = xml.substr(lt, gt - lt + 1);
    std::string_view body{};
    size_t next_pos = gt + 1;

    if (!self_closing) {
      const std::string close_seq = "</" + std::string(tag_name) + ">";
      const size_t close_idx = low.find(close_seq, gt + 1);
      if (close_idx != std::string::npos) {
        body = xml.substr(gt + 1, close_idx - (gt + 1));
        next_pos = close_idx + close_seq.size();
      }
    }

    TracksideCameraPod pod{};
    if (parse_single_cam_pod(open_tag, body, pod)) {
      pod.min_fov_deg = std::clamp(pod.min_fov_deg, 10.0f, 85.0f);
      pod.max_fov_deg = std::clamp(pod.max_fov_deg, pod.min_fov_deg, 95.0f);
      if (!std::isfinite(pod.trigger_s_m)) pod.trigger_s_m = 0.0f;
      pods.push_back(pod);
    }

    pos = next_pos;
  }

  std::stable_sort(pods.begin(), pods.end(), [](const TracksideCameraPod& a, const TracksideCameraPod& b) {
    return a.trigger_s_m < b.trigger_s_m;
  });
  return pods;
}

void MultiGameReplayDirector::reset() {
  frames_.clear();
  active_ = false;
  paused_ = false;
  speed_ = 1.0f;
  playback_time_s_ = 0.0;
  camera_mode_ = ReplayCameraMode::kTvBroadcast;
  focus_car_ = 0;
}

void MultiGameReplayDirector::set_track_cameras(std::vector<TracksideCameraPod> pods) {
  tv_pods_ = std::move(pods);
  std::stable_sort(tv_pods_.begin(), tv_pods_.end(), [](const TracksideCameraPod& a, const TracksideCameraPod& b) {
    return a.trigger_s_m < b.trigger_s_m;
  });
}

void MultiGameReplayDirector::set_lap_length(float lap_length_m) {
  lap_length_m_ = (std::isfinite(lap_length_m) && lap_length_m > 0.0f) ? lap_length_m : 0.0f;
}

void MultiGameReplayDirector::record_frame(double time_s, const std::vector<ReplayCarPose>& cars) {
  if (active_ || !std::isfinite(time_s)) return;
  if (!frames_.empty() && (time_s - frames_.back().time_s) < (kSampleIntervalS - 1e-6)) {
    return;
  }

  ReplayFrame f{};
  f.time_s = time_s;
  f.cars = cars;

  if (frames_.size() >= kMaxFrames) {
    frames_.pop_front();
  }
  frames_.push_back(std::move(f));
}

void MultiGameReplayDirector::record_frame(double time_s, const std::vector<drive::Vehicle>& vehicles) {
  if (active_ || !std::isfinite(time_s)) return;
  if (!frames_.empty() && (time_s - frames_.back().time_s) < (kSampleIntervalS - 1e-6)) {
    return;
  }

  std::vector<ReplayCarPose> poses;
  poses.reserve(vehicles.size());
  for (const auto& v : vehicles) {
    poses.push_back(capture_replay_car_pose(v));
  }
  record_frame(time_s, poses);
}

void MultiGameReplayDirector::truncate_after(double time_s) {
  if (!std::isfinite(time_s)) return;
  while (!frames_.empty() && frames_.back().time_s > time_s) {
    frames_.pop_back();
  }
  if (frames_.empty()) exit_replay();
  playback_time_s_ = std::clamp(playback_time_s_, start_time_s(), end_time_s());
}

bool MultiGameReplayDirector::enter_replay() {
  if (frames_.empty() || (rewind_ && rewind_->is_rewinding_or_preview())) return false;
  active_ = true;
  paused_ = false;
  speed_ = 1.0f;
  playback_time_s_ = frames_.front().time_s;
  return true;
}

void MultiGameReplayDirector::exit_replay() {
  active_ = false;
  paused_ = false;
  speed_ = 1.0f;
}

void MultiGameReplayDirector::set_speed(float speed) {
  if (!std::isfinite(speed)) return;
  speed_ = std::clamp(speed, -2.0f, 2.0f);
}

void MultiGameReplayDirector::scrub_to_normalized(float t01) {
  if (frames_.empty()) return;
  const float u = std::isfinite(t01) ? std::clamp(t01, 0.0f, 1.0f) : 0.0f;
  const double start = frames_.front().time_s;
  const double end = frames_.back().time_s;
  playback_time_s_ = std::lerp(start, end, double(u));
}

float MultiGameReplayDirector::normalized_time_01() const {
  if (frames_.size() < 2) return 0.0f;
  const double span = frames_.back().time_s - frames_.front().time_s;
  if (span <= 1e-9) return 0.0f;
  return static_cast<float>(std::clamp((playback_time_s_ - frames_.front().time_s) / span, 0.0, 1.0));
}

void MultiGameReplayDirector::set_camera_mode(ReplayCameraMode mode) {
  const int raw = static_cast<int>(mode);
  if (raw >= 0 && raw <= 4) {
    camera_mode_ = mode;
  }
}

void MultiGameReplayDirector::cycle_camera(int delta) {
  constexpr int kCount = 5;
  int idx = (static_cast<int>(camera_mode_) + delta) % kCount;
  if (idx < 0) idx += kCount;
  camera_mode_ = static_cast<ReplayCameraMode>(idx);
}

void MultiGameReplayDirector::add_orbit(float dyaw, float dpitch, float dzoom) {
  if (std::isfinite(dyaw)) orbit_yaw_ = wrap_pi_f(orbit_yaw_ + dyaw);
  if (std::isfinite(dpitch)) orbit_pitch_ = std::clamp(orbit_pitch_ + dpitch, 0.05f, 1.25f);
  if (std::isfinite(dzoom)) orbit_distance_ = std::clamp(orbit_distance_ + dzoom, 2.8f, 18.0f);
}

void MultiGameReplayDirector::step(double dt_s) {
  if (!active_ || paused_ || frames_.size() < 2) return;
  if (!std::isfinite(dt_s) || dt_s <= 0.0) return;

  playback_time_s_ += dt_s * double(speed_);
  playback_time_s_ = std::clamp(playback_time_s_, frames_.front().time_s, frames_.back().time_s);
}

std::vector<ReplayCarPose> MultiGameReplayDirector::evaluate_cars() const {
  if (frames_.empty()) return {};
  if (frames_.size() == 1) return frames_.front().cars;

  const double t = std::clamp(playback_time_s_, frames_.front().time_s, frames_.back().time_s);
  auto it = std::lower_bound(frames_.begin(), frames_.end(), t,
                             [](const ReplayFrame& f, double val) { return f.time_s < val; });

  size_t idx_b = static_cast<size_t>(it - frames_.begin());
  if (idx_b >= frames_.size()) idx_b = frames_.size() - 1;
  const size_t idx_a = (idx_b > 0) ? (idx_b - 1) : 0;

  const ReplayFrame& fa = frames_[idx_a];
  const ReplayFrame& fb = frames_[idx_b];
  const double seg_dt = fb.time_s - fa.time_s;
  const float alpha = (seg_dt > 1e-9) ? static_cast<float>(std::clamp((t - fa.time_s) / seg_dt, 0.0, 1.0)) : 0.0f;

  if (alpha <= 0.0f) return fa.cars;
  if (alpha >= 1.0f) return fb.cars;
  const size_t n = std::min(fa.cars.size(), fb.cars.size());
  std::vector<ReplayCarPose> out = alpha < 0.5f ? fa.cars : fb.cars;

  for (size_t i = 0; i < n; ++i) {
    const ReplayCarPose& ca = fa.cars[i];
    const ReplayCarPose& cb = fb.cars[i];

    const float dx = cb.pos[0] - ca.pos[0];
    const float dy = cb.pos[1] - ca.pos[1];
    const float dz = cb.pos[2] - ca.pos[2];
    const float dist2 = dx * dx + dy * dy + dz * dz;
    if (dist2 > 62500.0f) {
      continue;
    }

    ReplayCarPose p{};
    p.pos = {
        lerp_f(ca.pos[0], cb.pos[0], alpha),
        lerp_f(ca.pos[1], cb.pos[1], alpha),
        lerp_f(ca.pos[2], cb.pos[2], alpha),
    };
    p.ori_wxyz = slerp_wxyz(ca.ori_wxyz, cb.ori_wxyz, alpha);
    p.speed_mps = lerp_f(ca.speed_mps, cb.speed_mps, alpha);
    p.steer_rad = lerp_f(ca.steer_rad, cb.steer_rad, alpha);
    p.wheel_spin_rad = ca.wheel_spin_rad + std::remainder(cb.wheel_spin_rad - ca.wheel_spin_rad, kTwoPiF) * alpha;
    p.throttle = lerp_f(ca.throttle, cb.throttle, alpha);
    p.brake = lerp_f(ca.brake, cb.brake, alpha);
    p.gear = (alpha < 0.5f) ? ca.gear : cb.gear;
    p.rpm = lerp_f(ca.rpm, cb.rpm, alpha);
    out[i] = p;
  }
  return out;
}

DriveCameraView MultiGameReplayDirector::evaluate_tv_camera(const ReplayCarPose& focus_car, float track_s_m) const {
  DriveCameraView view{};
  view.near_z = 0.25f;
  view.far_z = 4500.0f;
  view.is_cockpit = false;
  view.target = {focus_car.pos[0], focus_car.pos[1] + 0.85f, focus_car.pos[2]};

  TracksideCameraPod active_pod{};
  bool have_pod = false;
  if (!tv_pods_.empty()) {
    float s = std::isfinite(track_s_m) ? track_s_m : 0.0f;
    if (lap_length_m_ > 1e-3f) {
      s = std::fmod(s, lap_length_m_);
      if (s < 0.0f) s += lap_length_m_;
    }

    // Select last pod with trigger_s_m <= s (wrapping to last pod if before first trigger).
    size_t chosen = tv_pods_.size() - 1;
    for (size_t i = 0; i < tv_pods_.size(); ++i) {
      if (tv_pods_[i].trigger_s_m <= s + 1e-3f) {
        chosen = i;
      } else {
        break;
      }
    }
    auto horiz_d2 = [&](const TracksideCameraPod& pod) {
      const float dxp = pod.pos[0] - focus_car.pos[0];
      const float dzp = pod.pos[2] - focus_car.pos[2];
      return dxp * dxp + dzp * dzp;
    };
    constexpr float kMaxPodDist2 = 160.0f * 160.0f;
    if (horiz_d2(tv_pods_[chosen]) <= kMaxPodDist2) {
      active_pod = tv_pods_[chosen];
      have_pod = true;
    } else {
      // Stale race pods in free-roam or mismatched track_s: pick nearest pod within 160 m.
      float best_d2 = kMaxPodDist2;
      for (const auto& pod : tv_pods_) {
        const float d2 = horiz_d2(pod);
        if (d2 < best_d2) {
          best_d2 = d2;
          active_pod = pod;
          have_pod = true;
        }
      }
    }
  }
  if (!have_pod) {
    // Fallback elevated trackside vantage right near focus_car when no nearby pod exists.
    const drive::Quat rot = to_drive_quat(focus_car.ori_wxyz);
    const drive::Vec3 right = drive::rotate(rot, {1.0, 0.0, 0.0});
    const drive::Vec3 fwd = drive::rotate(rot, {0.0, 0.0, 1.0});
    active_pod.pos = {
        focus_car.pos[0] + static_cast<float>(right.x * 11.0 + fwd.x * 15.0),
        focus_car.pos[1] + 5.5f,
        focus_car.pos[2] + static_cast<float>(right.z * 11.0 + fwd.z * 15.0),
    };
    active_pod.min_fov_deg = 22.0f;
    active_pod.max_fov_deg = 50.0f;
  }

  view.eye = active_pod.pos;

  const float dx = view.target[0] - view.eye[0];
  const float dy = view.target[1] - view.eye[1];
  const float dz = view.target[2] - view.eye[2];
  const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);

  // Smooth broadcast auto-zoom: wide FOV as car blasts past the pod, telephoto zoom at distance.
  const float zoom_t = smoothstep_f((dist - 15.0f) / 125.0f);
  const float min_fov = std::clamp(active_pod.min_fov_deg, 10.0f, 85.0f);
  const float max_fov = std::clamp(active_pod.max_fov_deg, min_fov, 95.0f);
  view.fovy_deg = max_fov - (max_fov - min_fov) * zoom_t;
  return view;
}

DriveCameraView MultiGameReplayDirector::evaluate_camera(const ReplayCarPose& focus_car, float track_s_m) const {
  if (camera_mode_ == ReplayCameraMode::kTvBroadcast) {
    return evaluate_tv_camera(focus_car, track_s_m);
  }

  const drive::Quat rot = to_drive_quat(focus_car.ori_wxyz);
  const drive::Vec3 fwd = drive::rotate(rot, {0.0, 0.0, 1.0});
  const drive::Vec3 right = drive::rotate(rot, {1.0, 0.0, 0.0});
  const drive::Vec3 up = drive::rotate(rot, {0.0, 1.0, 0.0});
  const float yaw = std::atan2(static_cast<float>(fwd.x), static_cast<float>(fwd.z));

  DriveCameraView view{};
  view.near_z = 0.20f;
  view.far_z = 4500.0f;
  view.is_cockpit = false;

  switch (camera_mode_) {
    case ReplayCameraMode::kChase: {
      const float sx = std::sin(yaw);
      const float cz = std::cos(yaw);
      view.eye = {focus_car.pos[0] - sx * 5.2f, focus_car.pos[1] + 1.85f, focus_car.pos[2] - cz * 5.2f};
      view.target = {focus_car.pos[0] + sx * 2.0f, focus_car.pos[1] + 0.85f, focus_car.pos[2] + cz * 2.0f};
      view.fovy_deg = 52.0f + std::clamp(std::fabs(focus_car.speed_mps) / 70.0f, 0.0f, 1.0f) * 6.0f;
      break;
    }
    case ReplayCameraMode::kOrbit: {
      const float az = wrap_pi_f(yaw + kPiF + orbit_yaw_);
      const float horiz = orbit_distance_ * std::cos(orbit_pitch_);
      const float vert = orbit_distance_ * std::sin(orbit_pitch_);
      view.target = {focus_car.pos[0], focus_car.pos[1] + 0.75f, focus_car.pos[2]};
      view.eye = {
          view.target[0] + std::sin(az) * horiz,
          std::max(focus_car.pos[1] + 0.30f, view.target[1] + vert),
          view.target[2] + std::cos(az) * horiz,
      };
      view.fovy_deg = 48.0f;
      break;
    }
    case ReplayCameraMode::kCockpit: {
      view.eye = {
          focus_car.pos[0] + static_cast<float>(-0.38 * right.x + 0.94 * up.x - 0.20 * fwd.x),
          focus_car.pos[1] + static_cast<float>(-0.38 * right.y + 0.94 * up.y - 0.20 * fwd.y),
          focus_car.pos[2] + static_cast<float>(-0.38 * right.z + 0.94 * up.z - 0.20 * fwd.z),
      };
      view.target = {
          view.eye[0] + static_cast<float>(fwd.x * 20.0),
          view.eye[1] + static_cast<float>(fwd.y * 20.0),
          view.eye[2] + static_cast<float>(fwd.z * 20.0),
      };
      view.fovy_deg = 55.0f;
      view.near_z = 0.08f;
      view.is_cockpit = true;
      break;
    }
    case ReplayCameraMode::kBumper: {
      view.eye = {
          focus_car.pos[0] + static_cast<float>(0.48 * up.x + 2.20 * fwd.x),
          focus_car.pos[1] + static_cast<float>(0.48 * up.y + 2.20 * fwd.y),
          focus_car.pos[2] + static_cast<float>(0.48 * up.z + 2.20 * fwd.z),
      };
      view.target = {
          view.eye[0] + static_cast<float>(fwd.x * 25.0),
          view.eye[1] + static_cast<float>(fwd.y * 25.0),
          view.eye[2] + static_cast<float>(fwd.z * 25.0),
      };
      view.fovy_deg = 62.0f;
      view.near_z = 0.10f;
      break;
    }
    case ReplayCameraMode::kTvBroadcast:
      return evaluate_tv_camera(focus_car, track_s_m);
  }
  return view;
}

void MultiGameReplayDirector::clamp_camera_above_ground(DriveCameraView& view, const ReplayCarPose& focus_car,
                                                        float ground_y, bool has_ground) {
  if (view.is_cockpit) return;
  float min_y = focus_car.pos[1] + 0.65f;
  if (has_ground && std::isfinite(ground_y)) {
    min_y = std::max(min_y, ground_y + 2.2f);
  }
  if (view.eye[1] < min_y) view.eye[1] = min_y;
}

}  // namespace carview
