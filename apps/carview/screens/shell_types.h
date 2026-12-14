// Shared Multi-Game Shell data types, enums, and RaceFlowController.
// Zero Vulkan/SDL dependencies; zero guest symbols; 100% headless-testable.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/replay_rewind.h"

namespace carview {

enum class ShellScreen : uint8_t {
  kHidden = 0,
  kMainMenu = 1,
  kEventPicker = 2,
  kGarage = 3,
  kUpgradeTuning = 4,
  kUpgrades = 4,
  kPreRace = 5,
  kPostRace = 6,
  kLiveryEditor = 7,
  kPerks = 8,
  kStarterCar = 9,
  kWheelspin = 10,
};

enum class UpgradeCategory : uint8_t {
  kEngine = 0,
  kExhaust = 1,
  kTurboSupercharger = 2,
  kBrakes = 3,
  kSuspension = 4,
  kTyres = 5,
  kWeightReduction = 6,
  kAero = 7,
  kIntake = 8,
  kAntiRollBars = 9,
  kTransmission = 10,
  kDifferential = 11,
  kClutch = 12,
  kEngineSwap = 13,
  kDrivetrainSwap = 14,
  kAspirationSwap = 15,
  kCount = 16,
};

struct ShellUpgradeOption {
  UpgradeCategory category = UpgradeCategory::kEngine;
  int level = 1;
  int32_t part_id = 0;
  std::string label;
  std::string description;
  uint64_t cost_cr = 4500;
  int pi_delta = 10;
  double power_scale = 1.0;
  double mass_delta_kg = 0.0;
  double grip_scale = 1.0;
  int swap_drivetrain = -1;
  int swap_aspiration = -1;
  int32_t swap_engine_id = -1;
  bool is_conversion_swap = false;
};

struct CarFittedUpgrades {
  std::array<int, 16> levels{};
  std::array<int32_t, 16> part_ids{};
  int32_t fitted_engine_swap_id = -1;
  int fitted_drivetrain_swap = -1;
  int fitted_aspiration_swap = -1;
};

struct AssistSettingRow {
  std::string key;
  std::string label;
  std::string value_label;
  int bonus_pct = 0;
};

struct ShellCarEntry {
  int32_t ordinal = 0;
  std::string media_name;
  std::string display_name;
  std::string make_name;
  int year = 2008;
  int drive_type_id = 2;        // 1=FWD, 2=RWD, 3=AWD from Data_Car.DriveTypeID
  int engine_placement_id = 1;  // 1=Front, 2=Mid, 3=Rear
  int base_pi = 500;
  int current_pi = 500;
  std::string class_letter = "A";
  uint64_t price_cr = 45000;
  bool owned = false;
  bool purchasable = true;
  std::array<float, 5> stats_0_10{6.5f, 6.2f, 6.8f, 6.4f, 6.0f};
  std::array<float, 4> thumb_uv{0.0f, 0.0f, 0.0f, 0.0f};
  bool has_thumb = false;
  std::array<float, 4> side_thumb_uv{0.0f, 0.0f, 0.0f, 0.0f};
  bool has_side_thumb = false;
  std::array<float, 4> make_logo_uv{0.0f, 0.0f, 0.0f, 0.0f};
  bool has_make_logo = false;
};

struct ShellEventEntry {
  std::string id;
  std::string title;
  std::string subtitle;
  std::string world_or_hub;
  uint32_t laps = 3;
  uint64_t reward_cr = 15000;
  uint32_t reward_xp = 1200;
  bool completed = false;
};

struct Fh2CareerEventRow {
  std::string mode;
  int64_t id = 0;
  std::string category;
  std::string title;
  std::string subtitle;
  std::string reward_text;
  bool completed = false;
  std::string ticket_image_key{};
  size_t stage_count = 0;
  size_t stages_completed = 0;
};

struct Fh2StarterOption {
  std::string media_name;
  std::string display_name;
  std::string make_name;
  int year = 2000;
  int pi = 550;
  std::string class_letter = "B";
  std::string desc;
};

struct Fh2BarnFindRow {
  int index = 0;
  std::string name;
  std::string car_media;
  std::string hub_name;
  bool discovered = false;
  bool restored = false;
  bool claimed = false;
  float restore_pct = 0.0f;
};

struct ShellFh2PerkEntry {
  int id = 0;
  int row = 0;
  int col = 0;
  int cost_sp = 1;
  std::string title;
  std::string desc;
  std::string icon_key;
};

enum class ShellNavInput : uint8_t {
  kNone = 0,
  kUp,
  kDown,
  kLeft,
  kRight,
  kConfirm,
  kBack,
  kTabNext,
  kTabPrev,
  kSecondary,
  kFilter,
};

struct ShellContext {
  int fm4_world_tour_season = 1;
  int fm4_world_tour_max_seasons = 10;
  int fm4_affinity_level = 0;
  int fm4_affinity_discount_pct = 0;
  std::string fm4_affinity_make;
  bool fm4_loyalty_imported = false;
  std::string fm4_rivals_summary;

  std::string fh2_wristband_name = "Yellow Wristband";
  int fh2_skill_points = 3;
  int fh2_pending_wheelspins = 0;
  uint32_t fh2_perks_mask = (1u << 12);
  int fh2_bucket_lists_done = 0;
  int fh2_bucket_lists_total = 30;
  int fh2_championships_done = 0;
  std::string fh2_last_wheelspin_label;
};

struct ShellStepResult {
  bool start_race = false;
  bool swap_car = false;
  std::string selected_car_media;
  bool apply_tuning = false;
  bool dirty_physics_rebuild = false;
  bool assists_changed = false;
  bool apply_livery = false;
  std::string selected_livery;
  bool apply_custom_livery = false;
  bool save_livery_file = false;
  bool load_livery_file = false;
  bool save_requested = false;
  bool switch_hub_or_track = false;
  std::string selected_world_or_hub;
  bool launch_autovista = false;
  int unlock_fh2_perk_id = -1;
  bool spin_fh2_wheelspin = false;
  bool open_fh2_world_map = false;
  bool open_fh2_showroom = false;
  std::string launch_fh2_mode;
  int64_t launch_fh2_id = -1;
  std::string starter_car_media;
  int claim_barn_find_idx = -1;
  bool restart_race = false;
  bool accept_race_result = false;
  bool open_photo_mode = false;
  bool open_controls = false;
  bool open_engine_settings = false;
};

enum class ResultPage : uint8_t { kStandard, kStandings, kRestartPrompt, kRewards };

struct PostRaceSummary {
  std::string event_title;
  uint32_t finish_position = 1;
  uint32_t total_racers = 8;
  double best_lap_s = 82.45;
  bool clean_lap = true;
  uint64_t base_cr = 12000;
  uint64_t assist_bonus_cr = 3000;
  uint64_t clean_bonus_cr = 1500;
  uint32_t xp_earned = 1450;
  uint32_t driver_level = 2;
  float level_progress_01 = 0.62f;
  uint32_t car_level = 2;
  int affinity_discount_pct = 10;
  std::vector<std::string> standings_rows;
  ResultPage page = ResultPage::kStandard;
};

enum class RaceFlowState : uint8_t {
  kIdle = 0,
  kCountdown = 1,
  kRacing = 2,
  kFinished = 3,
};

class RaceFlowController {
 public:
  static constexpr double kCountdownDurationSec = 3.0;
  static constexpr double kGoBannerDurationSec = 0.8;

  void start_race(std::string event_title, uint32_t total_laps, uint64_t base_cr, uint32_t base_xp,
                  bool countdown = true);
  void reset();
  void step(double dt_sec, uint32_t current_lap, bool race_finished, uint32_t position, uint32_t total_racers,
            double best_lap_s, bool clean_lap);

  RaceFlowState state() const { return state_; }
  bool controls_locked() const { return state_ == RaceFlowState::kCountdown; }
  bool should_open_post_race();
  std::string countdown_label() const;
  float countdown_progress_01() const;

  const std::string& event_title() const { return event_title_; }
  uint32_t total_laps() const { return total_laps_; }
  uint32_t current_lap() const { return current_lap_; }

  PostRaceSummary build_post_race_summary(const DrivingAssistsConfig& assists, uint32_t driver_level,
                                          uint64_t driver_xp, uint32_t car_level,
                                          const std::vector<std::string>& standings) const;

 private:
  RaceFlowState state_ = RaceFlowState::kIdle;
  std::string event_title_;
  uint32_t total_laps_ = 3;
  uint32_t current_lap_ = 1;
  uint64_t base_cr_ = 15000;
  uint32_t base_xp_ = 1200;
  double elapsed_countdown_s_ = 0.0;
  double go_banner_remaining_s_ = 0.0;
  bool post_race_pending_ = false;
  uint32_t finish_position_ = 1;
  uint32_t total_racers_ = 8;
  double best_lap_s_ = 0.0;
  bool clean_lap_ = true;
};

}  // namespace carview
