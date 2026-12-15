#include "runtime/replay_persistence.h"

#include <algorithm>
#include <cmath>

#include "drive/replay.h"

namespace carview {
namespace {

drive::ReplayRecording to_drive_recording(const MultiGameReplayDirector& dir, std::string_view event_name,
                                          std::string_view car_media) {
  drive::ReplayRecording rec{};
  rec.meta.event_name = std::string(event_name);
  rec.meta.sample_hz = 20.0;
  const auto& src_frames = dir.frames();
  if (src_frames.empty()) return rec;
  const double t0 = src_frames.front().time_s;
  const size_t n_cars = src_frames.front().cars.size();
  rec.meta.field_size = int(n_cars);
  rec.meta.roster.reserve(n_cars);
  for (size_t ci = 0; ci < n_cars; ++ci) {
    drive::ReplayCarInfo info{};
    info.slot = uint32_t(ci);
    info.is_player = (ci == 0u);
    if (ci == 0u) info.car_media = std::string(car_media);
    rec.meta.roster.push_back(std::move(info));
  }
  rec.frames.reserve(src_frames.size());
  for (const auto& sf : src_frames) {
    drive::ReplayFrame df{};
    df.time_s = std::max(0.0, sf.time_s - t0);
    df.cars.reserve(sf.cars.size());
    for (size_t ci = 0; ci < sf.cars.size(); ++ci) {
      const auto& sc = sf.cars[ci];
      drive::ReplayCarSample dc{};
      dc.slot = uint32_t(ci);
      dc.pos[0] = sc.pos[0], dc.pos[1] = sc.pos[1], dc.pos[2] = sc.pos[2];
      dc.quat[0] = sc.ori_wxyz[0], dc.quat[1] = sc.ori_wxyz[1];
      dc.quat[2] = sc.ori_wxyz[2], dc.quat[3] = sc.ori_wxyz[3];
      dc.speed_mps = sc.speed_mps;
      dc.rpm = sc.rpm;
      dc.gear = int8_t(std::clamp(sc.gear, -1, 10));
      dc.throttle_u8 = uint8_t(std::clamp(sc.throttle, 0.0f, 1.0f) * 255.0f);
      dc.brake_u8 = uint8_t(std::clamp(sc.brake, 0.0f, 1.0f) * 255.0f);
      for (size_t w = 0; w < 4u; ++w) {
        dc.wheel_steer[w] = (w < 2u) ? sc.steer_rad : 0.0f;
        dc.wheel_spin[w] = sc.wheel_spin_rad;
      }
      df.cars.push_back(dc);
    }
    rec.frames.push_back(std::move(df));
  }
  return rec;
}

}  // namespace

bool export_session_replay_rep(const MultiGameReplayDirector& dir, const std::filesystem::path& out_path,
                               std::string_view event_name, std::string_view car_media, std::string* error) {
  if (dir.frame_count() < 2u) {
    if (error) *error = "replay has fewer than 2 frames";
    return false;
  }
  const auto rec = to_drive_recording(dir, event_name, car_media);
  return drive::save_replay_file(out_path, rec, error);
}

bool export_session_replay_auto(const MultiGameReplayDirector& dir, const std::filesystem::path& replays_dir,
                                std::string_view event_name, std::string_view car_media,
                                std::filesystem::path& out_path, std::string* error) {
  if (dir.frame_count() < 2u) {
    if (error) *error = "replay has fewer than 2 frames";
    return false;
  }
  const auto rec = to_drive_recording(dir, event_name, car_media);
  return drive::save_replay_auto(replays_dir, rec, out_path, error);
}

bool import_session_replay_rep(const std::filesystem::path& in_path, MultiGameReplayDirector& out_dir,
                               std::string* out_event_name, std::string* error) {
  drive::ReplayRecording rec{};
  if (!drive::load_replay_file(in_path, rec, error)) return false;
  if (out_event_name) *out_event_name = rec.meta.event_name;
  out_dir.reset();
  for (const auto& df : rec.frames) {
    std::vector<ReplayCarPose> poses;
    poses.reserve(df.cars.size());
    for (const auto& dc : df.cars) {
      ReplayCarPose p{};
      p.pos = {dc.pos[0], dc.pos[1], dc.pos[2]};
      p.ori_wxyz = {dc.quat[0], dc.quat[1], dc.quat[2], dc.quat[3]};
      p.speed_mps = dc.speed_mps;
      p.steer_rad = dc.wheel_steer[0];
      p.wheel_spin_rad = dc.wheel_spin[0];
      p.throttle = float(dc.throttle_u8) / 255.0f;
      p.brake = float(dc.brake_u8) / 255.0f;
      p.rpm = dc.rpm;
      p.gear = dc.gear;
      poses.push_back(p);
    }
    out_dir.record_frame(df.time_s, poses);
  }
  return out_dir.frame_count() >= 2u;
}

}  // namespace carview
