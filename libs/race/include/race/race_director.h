// Title-Agnostic RaceDirector & Generalized Racing AI Brain (ARCH-34, ARCH-35).
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "drive/ai_driver.h"
#include "drive/motorsport_sim.h"
#include "drive/vehicle.h"
#include "race/racing_line_provider.h"
#include "race/reset_rules.h"

namespace race {

enum class RaceModeKind : uint8_t {
  kCircuitRace = 0,
  kPointToPoint = 1,
  kTimeTrial = 2,
  kDrag = 3,
  kDrift = 4,
  kShowcase = 5,
  kElimination = 6,
  kHeadToHead = 7,
};

enum class RacePhase : uint8_t {
  kPreRace = 0,
  kCountdown = 1,
  kRacing = 2,
  kFinished = 3,
};

// Retail Forza Drivatar / AI difficulty tiers from New Racer through Unbeatable.
enum class AiDifficultyTier : uint8_t {
  kNewRacer = 0,
  kInexperienced = 1,
  kAverage = 2,
  kAboveAverage = 3,
  kHighlySkilled = 4,
  kExpert = 5,
  kPro = 6,
  kUnbeatable = 7,
};

struct AiDifficultyTuning {
  double pace_multiplier = 0.93;       // 0.78 .. 1.08 target speed scale
  double braking_conservatism = 0.90;  // 0.74 .. 1.05 braking decel utilization
  double throttle_smoothness = 0.86;   // 0.68 .. 1.00 throttle ramp responsiveness
  double line_accuracy = 0.82;         // 0.55 .. 1.00 racing-line adherence
};

AiDifficultyTuning ai_difficulty_tuning(AiDifficultyTier tier);

struct WrongWayRules {
  double min_speed_mps;
  double activation_s;
  double deactivation_s = 2.0;  // Compiled default when the registry omits the clear interval.
};

struct RaceRulesConfig {
  RaceModeKind mode = RaceModeKind::kCircuitRace;
  uint32_t total_laps = 3;
  double drag_distance_m = 402.336;  // 1/4 mile default
  double off_track_margin_m = 1.6;   // beyond half-width -> dirty lap
  double wall_hit_dirty_force_n = 15000.0;
  std::optional<AiResetRules> ai_reset;
  std::optional<WrongWayRules> wrong_way;
  std::optional<HandOfGodReset> player_reset;
};

struct GridSlotPose {
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
  double heading_rad = 0.0;
  size_t spline_index = 0;
};

struct SplinePoint {
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
};

// Ordered race checkpoint gate for anti-cut validation and missed-checkpoint detection.
struct CheckpointGate {
  uint32_t index = 0;
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
  double dir_x = 0.0;          // unit forward tangent X
  double dir_z = 1.0;          // unit forward tangent Z
  double half_width_m = 14.0;  // Allowed lateral distance on either side of the gate centre.
  bool is_finish = false;
};

std::vector<CheckpointGate> build_checkpoint_gates_from_spline(const std::vector<SplinePoint>& spline,
                                                               double spacing_m = 250.0, double half_width_m = 14.0,
                                                               bool closed = false);

std::vector<CheckpointGate> build_checkpoint_gates_from_spline(const std::vector<AiLinePoint>& spline,
                                                               double spacing_m = 250.0, double half_width_m = 14.0,
                                                               bool closed = false);

enum class RecoveryCause { kNone, kFacing, kProgress, kMissedGate, kOffRoute };

struct PlayerRecovery {
  RecoveryCause cause = RecoveryCause::kNone;
  double facing_s = 0;
  double progress_s = 0;
  double off_route_s = 0;
  double fade_out_s = 0;
  double fade_in_s = 0;
  double non_contact_s = 0;
};

struct RacerProgress {
  PlayerRecovery recovery;
  size_t car_index = 0;
  std::string label;
  bool is_player = false;
  uint32_t lap = 1;
  uint32_t position = 1;  // 1-based standing
  size_t spline_index = 0;
  double lap_distance_m = 0.0;
  double total_distance_m = 0.0;
  double current_lap_s = 0.0;
  double best_lap_s = 0.0;
  double total_race_s = 0.0;
  double drift_points = 0.0;
  double drag_reaction_s = 0.0;
  bool dirty_lap = false;
  bool finished = false;
  bool eliminated = false;
  std::vector<double> lap_times_s;
  uint32_t finish_order = 0;  // 1-based finish rank, 0 while unfinished
  uint32_t next_checkpoint_index = 0;
  bool wrong_way = false;
  double wrong_s = 0.0;
  double correct_s = 0.0;
  bool missed_checkpoint = false;
  double missed_checkpoint_timer_s = 0.0;
  drive::Vec3 last_valid_checkpoint_pos{};
  double last_valid_checkpoint_yaw = 0.0;

  // Race standings can include dirty laps even when a clean record cannot.
  double fastest_completed_lap_s() const {
    return lap_times_s.empty() ? 0.0 : *std::min_element(lap_times_s.begin(), lap_times_s.end());
  }
};

struct RacerCheckpointTracking {
  double prev_x = 0.0;
  double prev_z = 0.0;
  bool has_prev_pos = false;
  bool has_last_valid_checkpoint = false;
  bool crossed_gate_plane_wide = false;
  AiResetTimers ai;
  size_t last_grounded = 0;
  bool recovery_pending = false;
  size_t recovery_index = 0;
};

// Complete serializable snapshot of RaceDirector state for step-back Rewind.
struct RaceDirectorSnapshot {
  RacePhase phase = RacePhase::kRacing;
  double countdown_timer_s = 0.0;
  double elapsed_race_time_s = 0.0;
  std::vector<RacerProgress> racers;
  std::vector<RacerCheckpointTracking> checkpoint_tracking;
  std::vector<size_t> finish_order;
  AiDifficultyTier ai_difficulty = AiDifficultyTier::kAboveAverage;
  bool rubberband_enabled = true;
};

class UnifiedSplineAiBrain;

// Title-agnostic multi-mode race rules & timing director (ARCH-34).
class RaceDirector {
 public:
  static constexpr double kMissedCheckpointDistanceM = 80.0;
  static constexpr double kMissedCheckpointResetDelayS = 3.5;
  double player_checkpoint_delay_s() const {
    return rules_.player_reset && rules_.player_reset->missed_checkpoint_time > 0
               ? rules_.player_reset->missed_checkpoint_time
               : kMissedCheckpointResetDelayS;
  }

  const char* player_recovery(const drive::Vehicle& car, double throttle, double dt, GridSlotPose& pose);
  double player_fade() const;
  void configure(const IRacingLineProvider& line_provider, const RaceRulesConfig& rules, size_t car_count);

  // Computes a clean 2-wide staggered starting grid behind start/finish along the spline.
  std::vector<GridSlotPose> build_starting_grid(size_t car_count, double row_spacing_m = 7.5,
                                                double lateral_offset_m = 2.0) const;

  // Ordered checkpoint gates for anti-cut validation and missed-checkpoint detection.
  void set_checkpoint_gates(std::vector<CheckpointGate> gates);
  const std::vector<CheckpointGate>& checkpoint_gates() const { return checkpoint_gates_; }

  static std::vector<CheckpointGate> build_checkpoint_gates_from_spline(const std::vector<SplinePoint>& spline,
                                                                        double spacing_m = 250.0,
                                                                        double half_width_m = 14.0,
                                                                        bool closed = false);

  static std::vector<CheckpointGate> build_checkpoint_gates_from_spline(const std::vector<AiLinePoint>& spline,
                                                                        double spacing_m = 250.0,
                                                                        double half_width_m = 14.0,
                                                                        bool closed = false);

  bool needs_checkpoint_reset(size_t car_index = 0) const;
  GridSlotPose reset_pose_for_missed_checkpoint(size_t car_index = 0) const;
  void clear_missed_checkpoint(size_t car_index = 0);

  // Race phase and countdown controls.
  void start_countdown(double seconds);
  void set_phase(RacePhase phase) { phase_ = phase; }
  RacePhase phase() const { return phase_; }
  void set_countdown_timer_s(double seconds) { countdown_timer_s_ = seconds; }
  double countdown_timer_s() const { return countdown_timer_s_; }

  // AI difficulty & bounded rubberbanding configuration.
  void set_ai_difficulty(AiDifficultyTier tier) { ai_difficulty_ = tier; }
  AiDifficultyTier ai_difficulty() const { return ai_difficulty_; }
  void set_rubberbanding(bool enabled) { rubberband_enabled_ = enabled; }
  bool rubberbanding() const { return rubberband_enabled_; }
  double distance_gap_to_player_m(size_t car_index) const;
  double rubberband_multiplier_for(size_t car_index) const;
  void sync_ai_brain(size_t car_index, UnifiedSplineAiBrain& brain) const;

  void step(std::span<const drive::Vehicle* const> vehicles, double dt_seconds);

  const char* opponent_recovery(size_t slot, const drive::Vehicle& car, double dt, GridSlotPose& pose);
  void mark_dirty_lap(size_t car_index);

  // Step-back Rewind state capture and restore.
  RaceDirectorSnapshot capture_snapshot() const;
  void restore_snapshot(const RaceDirectorSnapshot& snap);

  const RaceRulesConfig& rules() const { return rules_; }
  const std::vector<RacerProgress>& standings() const { return racers_; }
  const std::vector<size_t>& finish_order() const { return finish_order_; }
  const RacerProgress* racer(size_t car_index) const;
  double race_clock_s() const { return race_clock_s_; }
  double lap_length_m() const { return lap_length_m_; }
  bool all_finished() const;

 private:
  size_t find_nearest_spline_index(double x, double z, size_t hint) const;
  void update_direction(RacerProgress& racer, const drive::Vehicle& vehicle, double dt) const;
  void complete_lap_or_finish(RacerProgress& r);
  void record_finish(RacerProgress& r);
  void update_racer_checkpoints(RacerProgress& r, RacerCheckpointTracking& trk, const drive::Vec3& pos, double new_s,
                                double dt);

  RaceRulesConfig rules_{};
  std::vector<AiLinePoint> points_;
  std::vector<double> cum_s_;
  bool closed_ = true;
  double lap_length_m_ = 1000.0;
  RacePhase phase_ = RacePhase::kRacing;
  double countdown_timer_s_ = 0.0;
  double race_clock_s_ = 0.0;
  std::vector<RacerProgress> racers_;
  std::vector<RacerCheckpointTracking> checkpoint_tracking_;
  std::vector<CheckpointGate> checkpoint_gates_;
  std::vector<double> checkpoint_gate_s_;
  std::vector<size_t> finish_order_;
  AiDifficultyTier ai_difficulty_ = AiDifficultyTier::kAboveAverage;
  bool rubberband_enabled_ = true;
};

// Generalized AI steering/speed/overtaking brain interface (ARCH-35).
struct AiDriverProfile {
  double skill = 0.85;            // 0.40 .. 1.08 corner/straight speed multiplier (when tier not explicitly set)
  double aggression = 0.50;       // 0.0 .. 1.0 overtake willingness
  double preferred_lane = 0.0;    // [-0.6 .. +0.6] half-width offset bias
  double pit_wear_threshold = 0.78;
  double pit_fuel_threshold = 0.14;
  int race_class_tier = 0;        // 0 = single-class, 1 = GT2, 2 = LMP2, 3 = LMP1
  double class_pace_scale = 1.0;  // scales target speed smoothly by class tier (e.g. LMP1 1.05x vs GT2 0.78x)
  bool yield_under_blue_flag = true;
  bool rubberband_enabled = true;
  bool hold_grid_lane = false;  // preferred_lane is measured from the road centre
};

struct BlueFlagTelemetry {
  bool blue_flag_active = false;
  bool overtaking_slower_class = false;
  double lateral_yield_offset_m = 0.0;
};

struct AiBrainSnapshot {
  size_t last_idx = 0;
  double avoid_offset_m = 0.0;
  double smoothed_throttle = 0.0;
  float traction_cap = 1.0f;
  double rubberband_multiplier = 1.0;
  double distance_gap_to_player_m = 0.0;
  double recovery_timer_s = 0.0;
  BlueFlagTelemetry last_blue_flag{};
  AiDifficultyTier difficulty_tier = AiDifficultyTier::kAboveAverage;
  bool difficulty_configured = false;
  uint32_t runout_rank = 0;
  bool parked = false;
  bool rubberband_enabled = true;
};

class IRacingAiBrain {
 public:
  virtual ~IRacingAiBrain() = default;
  virtual drive::Input compute_input(size_t self_index, const drive::Vehicle& self,
                                     std::span<const drive::Vehicle* const> field,
                                     const drive::ConsumablesState* consumables,
                                     drive::PitStopController* pit_ctrl, double dt_seconds) = 0;
};

// Unified AI brain consuming ANY IRacingLineProvider (OWTM .owt or FM3/FM4 MLPDataStart).
class UnifiedSplineAiBrain final : public IRacingAiBrain {
 public:
  static constexpr double kDefaultMaxSpeedMps = 125.0;  // ~450 km/h uncapped hypercar ceiling
  static constexpr double kMinRubberbandMultiplier = 0.88;
  static constexpr double kMaxRubberbandMultiplier = 1.12;

  UnifiedSplineAiBrain(const IRacingLineProvider& line_provider, AiDriverProfile profile = {});
  void configure_for_vehicle(const drive::CarParams& params);
  void set_ai_difficulty(AiDifficultyTier tier);
  AiDifficultyTier ai_difficulty() const { return difficulty_tier_; }

  void set_rubberbanding(bool enabled);
  bool rubberbanding() const { return rubberband_enabled_; }

  static double compute_rubberband_multiplier(double gap_ahead_of_player_m, bool enabled);
  void set_distance_gap_to_player(double gap_ahead_of_player_m);
  double current_rubberband_multiplier() const { return rubberband_enabled_ ? rubberband_multiplier_ : 1.0; }

  double configured_top_speed_mps() const { return vehicle_top_speed_mps_; }
  double configured_lat_accel_mps2() const { return vehicle_lat_accel_mps2_; }
  double configured_brake_decel_mps2() const { return vehicle_brake_decel_mps2_; }
  double target_speed_at(size_t index) const;

  void set_field_class_tiers(std::vector<int> tiers);
  BlueFlagTelemetry last_blue_flag() const { return last_blue_flag_; }

  AiBrainSnapshot capture_snapshot() const;
  void restore_snapshot(const AiBrainSnapshot& snap);

  drive::Input compute_input(size_t self_index, const drive::Vehicle& self,
                             std::span<const drive::Vehicle* const> field,
                             const drive::ConsumablesState* consumables,
                             drive::PitStopController* pit_ctrl, double dt_seconds) override;

 private:
  friend class RaceDirector;
  drive::Input finish_controls(drive::Input in, const drive::Vehicle& car) const;
  void apply_pace(drive::Input& in, double spd, double target, double dt, const AiDifficultyTuning& tuning);
  void apply_pack_stability(const drive::Vehicle& car, double dt, double v_target, double lat_err, drive::Input& in);
  double corner_curvature_at(size_t i) const;
  double pack_peer_speed_cap(const drive::Vehicle& self, const drive::Vehicle& peer, double lon, double lat,
                             double my_lane) const;
  double stalled_pack_avoid_m(size_t self_index, const drive::Vehicle& self,
                              std::span<const drive::Vehicle* const> field, const drive::Vec3& fwd,
                              const drive::Vec3& right, double my_lane) const;
  void rebuild_target_speeds();
  size_t find_nearest_index(const drive::Vec3& pos) const;
  std::vector<AiLinePoint> points_;
  size_t course_size_ = 0;
  std::vector<double> remaining_m_;
  uint32_t runout_rank_ = 0;
  bool parked_ = false;
  std::vector<double> target_speeds_;
  bool closed_ = true;
  const PitLaneData* pit_lane_ = nullptr;
  AiDriverProfile profile_{};
  AiDifficultyTier difficulty_tier_ = AiDifficultyTier::kAboveAverage;
  bool difficulty_configured_ = false;
  bool rubberband_enabled_ = true;
  double rubberband_multiplier_ = 1.0;
  double distance_gap_to_player_m_ = 0.0;
  bool has_vehicle_params_ = false;
  drive::AiCapacity vehicle_capacity_{};
  double vehicle_top_speed_mps_ = kDefaultMaxSpeedMps;
  double vehicle_lat_accel_mps2_ = 1.08 * 9.81;
  double vehicle_brake_decel_mps2_ = 1.15 * 9.81;
  double vehicle_downforce_lat_coeff_ = 0.0;
  size_t last_idx_ = 0;
  double avoid_offset_m_ = 0.0;
  double smoothed_throttle_ = 0.0;
  float traction_cap_ = 1.0f;
  double recovery_timer_s_ = 0.0;
  std::vector<int> field_class_tiers_;
  BlueFlagTelemetry last_blue_flag_{};
};

}  // namespace race
