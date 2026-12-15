// Pillar 4 Track 4A: Multi-Car Rewind Ring Buffer, Replay Director with Trackside
// TV Broadcast Cameras, Driving Assists, 3D Speed-Colored Braking/Racing Line Mesh
// Builder, and Pit-Stop Fallback Splines / HUD Banner Helper.
// Clean-room C++20; zero Vulkan/SDL dependencies; 100% headless-testable.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "drive/motorsport_sim.h"
#include "drive/vehicle.h"
#include "race/race_director.h"
#include "runtime/camera_rig.h"
#include "runtime/driving_assists.h"

namespace carview {

// ---------------------------------------------------------------------------
// 1. Multi-Car Rewind Ring Buffer & Forza Step-Back Rewind State Machine
// ---------------------------------------------------------------------------

// Companion gameplay state captured alongside every rewind snapshot so
// rewinding restores BOTH vehicles AND race/skill/AI/duel/showcase state cleanly.
struct RewindAuxSnapshot {
  // Race progression state
  double race_timer_s = 0.0;
  uint32_t current_lap = 0;
  uint32_t current_checkpoint = 0;
  uint32_t race_position = 1;
  bool clean_lap = true;
  std::vector<uint8_t> race_state_bytes;

  // Freeroam skill chain state
  double skill_chain_points = 0.0;
  double skill_chain_multiplier = 1.0;
  double skill_chain_timer_s = 0.0;

  // Road AI / traffic / drivatar snapshot blob & schema version
  uint32_t road_ai_version = 0;
  std::vector<uint8_t> road_ai_blob;

  // Head-to-Head duel state
  bool h2h_active = false;
  double h2h_elapsed_s = 0.0;
  double h2h_distance_remaining_m = 0.0;
  uint32_t h2h_rival_id = 0;

  // Active Showcase / Bucket List elapsed time
  bool showcase_active = false;
  double showcase_elapsed_s = 0.0;
  int64_t active_event_id = -1;
};

enum class RewindFlowState : uint8_t {
  kInactive = 0,
  kRewindingStep = 1,
  kPausedPreview = 2,
};

struct RewindWorldFrame {
  double sim_time_s = 0.0;
  std::vector<drive::Vehicle> vehicles;
  std::vector<drive::ConsumablesState> consumables;
  std::vector<drive::PitStopController> pit_controllers;
  RewindAuxSnapshot aux{};
  struct SessionState {
    race::RaceDirectorSnapshot race_state;
    std::vector<race::AiBrainSnapshot> brains;
    std::vector<drive::Vehicle::DamageMods> damage;
  } session;
};

class MultiCarRewindBuffer {
 public:
  static constexpr size_t kMaxFrames = 300;           // Default 15.0 s @ 20 Hz
  static constexpr size_t kMaxHistoryFrames = 1200;   // Extended 60.0 s @ 20 Hz
  static constexpr double kSampleIntervalS = 0.05;    // 20 Hz
  static constexpr double kDefaultStepBackS = 4.0;    // Forza ~4.0 s step-back chunk
  static constexpr double kStepAnimDurationS = 0.65;  // ~0.65 s smooth reverse playback

  explicit MultiCarRewindBuffer(size_t max_frames = kMaxFrames);

  void set_max_frames(size_t max_frames);
  size_t max_frames() const { return max_frames_; }

  void reset();

  bool will_record(double sim_time_s) const;
  // Every live call updates the Cancel state. The return value reports a new history sample.
  bool record(double sim_time_s, std::vector<drive::Vehicle> vehicles,
              const std::vector<drive::ConsumablesState>& consumables,
              const std::vector<drive::PitStopController>& pits, const RewindAuxSnapshot& aux = {},
              RewindWorldFrame::SessionState session = {});

  void set_resume_handler(std::function<void(const RewindWorldFrame&)> handler) {
    resume_handler_ = std::move(handler);
  }

  bool can_rewind() const { return frames_.size() >= 2; }
  bool is_rewinding() const { return rewinding_; }
  bool is_rewinding_or_preview() const { return rewinding_ || flow_state_ != RewindFlowState::kInactive; }
  RewindFlowState rewind_flow_state() const { return flow_state_; }
  uint32_t rewind_step_seq() const { return step_seq_; }
  bool is_settling() const { return settle_timer_s_ > 0.0; }
  void tick_settle(double dt_s);

  // Legacy continuous hold-to-scrub API (kept intact for existing callers/tests).
  bool begin_rewind();

  bool step_rewind(double dt_s, std::vector<drive::Vehicle>& vehicles,
                   std::vector<drive::ConsumablesState>& consumables, std::vector<drive::PitStopController>& pits);

  void resume_from_rewind(std::vector<drive::Vehicle>& vehicles, std::vector<drive::ConsumablesState>& consumables,
                          std::vector<drive::PitStopController>& pits, double& out_sim_time_s,
                          RewindAuxSnapshot* out_aux = nullptr);

  void cancel_rewind(std::vector<drive::Vehicle>& vehicles, std::vector<drive::ConsumablesState>& consumables,
                     std::vector<drive::PitStopController>& pits, double& out_sim_time_s,
                     RewindAuxSnapshot* out_aux = nullptr);

  // Forza step-back Rewind state machine:
  //   Y -> begin_rewind_step(4.0) -> kRewindingStep (~0.65 s smooth reverse) -> kPausedPreview
  //   Further (in kPausedPreview) -> steps back another chunk up to full buffer history
  //   A -> confirm_resume(...) -> commits snapshot, truncates future frames -> kInactive
  //   B -> cancel_rewind(...) -> restores pre-rewind live snapshot -> kInactive
  bool begin_rewind_step(double step_s = kDefaultStepBackS, double anim_duration_s = kStepAnimDurationS);

  bool step_rewind_flow(double dt_s, std::vector<drive::Vehicle>* out_vehicles = nullptr,
                        std::vector<drive::ConsumablesState>* out_consumables = nullptr,
                        std::vector<drive::PitStopController>* out_pits = nullptr,
                        RewindAuxSnapshot* out_aux = nullptr);

  bool confirm_resume(std::vector<drive::Vehicle>& vehicles, std::vector<drive::ConsumablesState>& consumables,
                      std::vector<drive::PitStopController>& pits, double& out_sim_time_s,
                      RewindAuxSnapshot* out_aux = nullptr);
  bool confirm_resume();
  bool cancel_rewind();

  const std::vector<drive::Vehicle>& preview_vehicle_states() const { return preview_vehicles_; }
  const std::vector<drive::ConsumablesState>& preview_consumables() const { return preview_consumables_; }
  const std::vector<drive::PitStopController>& preview_pit_controllers() const { return preview_pits_; }
  const RewindAuxSnapshot& preview_aux_snapshot() const { return preview_aux_; }

  size_t frame_count() const { return frames_.size(); }
  double oldest_time_s() const { return frames_.empty() ? 0.0 : frames_.front().sim_time_s; }
  double newest_time_s() const { return frames_.empty() ? 0.0 : frames_.back().sim_time_s; }
  double live_time_s() const { return frames_.empty() ? 0.0 : live_frame_.sim_time_s; }
  double current_scrub_time_s() const { return scrub_time_s_; }
  float scrub_progress_01() const;
  float rewind_progress_01() const { return scrub_progress_01(); }
  float step_anim_progress_01() const;

 private:
  void evaluate_preview_at(double t_s);

  std::deque<RewindWorldFrame> frames_;
  size_t max_frames_ = kMaxFrames;
  bool rewinding_ = false;
  RewindFlowState flow_state_ = RewindFlowState::kInactive;
  double scrub_time_s_ = 0.0;
  double step_start_time_s_ = 0.0;
  double step_target_time_s_ = 0.0;
  double step_anim_elapsed_s_ = 0.0;
  double step_anim_duration_s_ = kStepAnimDurationS;
  uint32_t step_seq_ = 0u;
  double settle_timer_s_ = 0.0;

  RewindWorldFrame live_frame_{};
  std::function<void(const RewindWorldFrame&)> resume_handler_;
  std::vector<drive::Vehicle> preview_vehicles_;
  std::vector<drive::ConsumablesState> preview_consumables_;
  std::vector<drive::PitStopController> preview_pits_;
  RewindAuxSnapshot preview_aux_{};
};

using MultiGameRewindBuffer = MultiCarRewindBuffer;

// ---------------------------------------------------------------------------
// 2. Replay Director & Trackside TV Broadcast Cameras
// ---------------------------------------------------------------------------

enum class ReplayCameraMode : uint8_t {
  kTvBroadcast = 0,
  kChase = 1,
  kOrbit = 2,
  kCockpit = 3,
  kBumper = 4,
};

const char* replay_camera_mode_name(ReplayCameraMode mode);

struct TracksideCameraPod {
  std::array<float, 3> pos{};
  float trigger_s_m = 0.0f;
  float min_fov_deg = 22.0f;
  float max_fov_deg = 50.0f;
};

struct ReplayCarPose {
  std::array<float, 3> pos{};
  std::array<float, 4> ori_wxyz{1.0f, 0.0f, 0.0f, 0.0f};
  float speed_mps = 0.0f;
  float steer_rad = 0.0f;
  float wheel_spin_rad = 0.0f;
  float throttle = 0.0f;
  float brake = 0.0f;
  int gear = 1;
  float rpm = 1000.0f;
};

ReplayCarPose capture_replay_car_pose(const drive::Vehicle& vehicle);

struct ReplayFrame {
  double time_s = 0.0;
  std::vector<ReplayCarPose> cars;
};

class MultiGameReplayDirector {
 public:
  static constexpr size_t kMaxFrames = 12000;       // 10 min @ 20 Hz
  static constexpr double kSampleIntervalS = 0.05;  // 20 Hz

  static std::vector<TracksideCameraPod> build_trackside_tv_cameras(const race::IRacingLineProvider& line,
                                                                    float interval_m = 220.0f);

  static std::vector<TracksideCameraPod> parse_track_seg_cams_xml(std::string_view xml);

  void reset();

  void set_track_cameras(std::vector<TracksideCameraPod> pods);
  const std::vector<TracksideCameraPod>& track_cameras() const { return tv_pods_; }
  void set_lap_length(float lap_length_m);

  void record_frame(double time_s, const std::vector<ReplayCarPose>& cars);
  void record_frame(double time_s, const std::vector<drive::Vehicle>& vehicles);
  void truncate_after(double time_s);
  void set_rewind_buffer(const MultiCarRewindBuffer& rewind) { rewind_ = &rewind; }

  bool enter_replay();
  void exit_replay();
  bool is_active() const { return active_; }

  void set_paused(bool paused) { paused_ = paused; }
  bool is_paused() const { return paused_; }

  void set_speed(float speed);
  float speed() const { return speed_; }

  void scrub_to_normalized(float t01);
  float normalized_time_01() const;

  void set_camera_mode(ReplayCameraMode mode);
  ReplayCameraMode camera_mode() const { return camera_mode_; }
  void cycle_camera(int delta = 1);

  void set_focus_car(size_t index) { focus_car_ = index; }
  size_t focus_car() const { return focus_car_; }

  void add_orbit(float dyaw, float dpitch, float dzoom = 0.0f);

  void step(double dt_s);

  std::vector<ReplayCarPose> evaluate_cars() const;

  DriveCameraView evaluate_tv_camera(const ReplayCarPose& focus_car, float track_s_m) const;
  DriveCameraView evaluate_camera(const ReplayCarPose& focus_car, float track_s_m) const;
  // Keeps exterior replay cameras cleanly above the sampled ground surface.
  static void clamp_camera_above_ground(DriveCameraView& view, const ReplayCarPose& focus_car, float ground_y,
                                        bool has_ground);

  size_t frame_count() const { return frames_.size(); }
  const std::deque<ReplayFrame>& frames() const { return frames_; }
  double playback_time_s() const { return playback_time_s_; }
  double start_time_s() const { return frames_.empty() ? 0.0 : frames_.front().time_s; }
  double end_time_s() const { return frames_.empty() ? 0.0 : frames_.back().time_s; }
  double duration_s() const { return frames_.size() >= 2 ? (frames_.back().time_s - frames_.front().time_s) : 0.0; }

 private:
  std::deque<ReplayFrame> frames_;
  std::vector<TracksideCameraPod> tv_pods_;
  const MultiCarRewindBuffer* rewind_ = nullptr;
  float lap_length_m_ = 0.0f;

  bool active_ = false;
  bool paused_ = false;
  float speed_ = 1.0f;
  double playback_time_s_ = 0.0;
  ReplayCameraMode camera_mode_ = ReplayCameraMode::kTvBroadcast;
  size_t focus_car_ = 0;

  float orbit_yaw_ = 0.65f;
  float orbit_pitch_ = 0.24f;
  float orbit_distance_ = 5.6f;
};

}  // namespace carview
