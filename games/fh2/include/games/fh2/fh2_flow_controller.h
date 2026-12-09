// Unified Forza Horizon 2 retail boot, title, loading, and First-30-Minute
// FTUE career flow state machine (FLOW-201 & FLOW-202).
//
// Drives the exact retail progression from cold boot:
//   BootSplash (Forza_Intro.wmv)
//     -> TitleScreen (e3_startscreen / Press Start)
//     -> ToneVideo (ToneVideo.wmv; fresh profile only)
//     -> Loading (2_c_ini_loading)
//     -> HuracanArrivalDrive (LAM_Huracan_15 coastal highway -> Nice Festival)
//     -> FestivalArrive (FestivalArrive.wmv)
//     -> StarterCarPicker (CHE_CamaroSS_69 / TOY_SupraRZ_98 / BMW_Z4_11)
//     -> RoadTripConvoy (Nice -> Castelletto convoy)
//     -> ChampionshipRace1 (first Horizon Championship event)
//     -> FreeroamCareer (Pause / Map / Perks / Garage / Bonus Board / Speed Trap)
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "games/fh2/fh2_session.h"

namespace shift::games::fh2 {

enum class Fh2FlowStage : uint8_t {
  kBootSplash = 0,
  kTitleScreen,
  kVideoCalibration,
  kToneVideo,
  kArrivalIntro,
  kLoading,
  kHuracanArrivalDrive,
  kFestivalArrive,
  kStarterCarPicker,
  kRoadTripConvoy,
  kChampionshipRace1,
  kFreeroamCareer,
};

const char* to_string(Fh2FlowStage stage);
bool parse_fh2_flow_stage(std::string_view name, Fh2FlowStage& out);

// Retail Cote d'Azur / Castelletto waterfront coastal arrival spawn heading toward the Horizon Festival.
struct Fh2CoastalSpawn {
  double x = 9466.671;
  double y = 4.406;
  double z = -7882.727;
  double heading_rad = -1.306;
};

struct Fh2FlowInput {
  bool press_a = false;
  bool press_b = false;
  bool press_start = false;
  bool nav_left = false;
  bool nav_right = false;
  bool skip_cutscene = false;
};

// Screen indices matching carview::MultiGameUiScreen without depending on carview.
enum class Fh2FlowUiScreen : uint8_t {
  kHud = 0,
  kPause = 1,
  kMap = 2,
  kPreRace = 3,
  kPostRace = 4,
  kTitle = 5,
  kLoading = 6,
  kControls = 7,
};

struct Fh2StarterPaintOption {
  const char* name;
  std::array<float, 3> rgb;
};

struct Fh2FlowActions {
  bool stage_changed = false;
  Fh2FlowStage new_stage = Fh2FlowStage::kFreeroamCareer;
  Fh2FlowUiScreen target_screen = Fh2FlowUiScreen::kHud;
  std::string request_fmv_vpath;
  bool request_fmv_loop = false;
  std::string request_car_swap;
  bool request_coastal_spawn = false;
  bool request_start_road_trip = false;
  bool request_start_championship = false;
  bool request_save_profile = false;
  bool request_festival_spawn = false;
  bool request_arrived_save = false;
  bool request_starter_commit = false;
  int committed_starter_index = -1;
  std::array<float, 3> committed_paint_rgb = {-1.0f, -1.0f, -1.0f};
  bool paint_preview_changed = false;
  std::array<float, 3> preview_paint_rgb = {-1.0f, -1.0f, -1.0f};
  std::string toast_title;
  std::string toast_detail;
};

struct Fh2FlowSnapshot {
  Fh2FlowStage stage = Fh2FlowStage::kFreeroamCareer;
  std::string stage_name;
  Fh2FlowUiScreen ui_screen = Fh2FlowUiScreen::kHud;
  std::string ui_screen_name;
  bool fresh_profile = true;
  bool controls_locked = false;
  double stage_elapsed_s = 0.0;
  float loading_progress_01 = 0.0f;
  float arrival_progress_01 = 0.0f;
  float road_trip_progress_01 = 0.0f;
  int selected_starter_index = 1;  // default highlight: TOY_SupraRZ_98
  std::string selected_starter_media;
  std::string active_car_media;
  int64_t credits = 25000;
  int xp = 0;
  int races_completed = 0;
  int boards_smashed = 0;
  int speed_traps_cleared = 0;
  int perks_unlocked = 0;
  int save_count = 0;
};

class Fh2FlowController {
 public:
  static constexpr std::array<double, 3> kFestivalDestinationHub = {6169.0, 118.0, -5935.0};
  static constexpr double kFestivalTriggerRadiusMeters = 350.0;
  static constexpr std::array<double, 3> kFestivalAutoshowStage = {6176.0, 120.0, -6024.0};
  static constexpr double kMinLoadingSeconds = 1.2;
  static constexpr double kFreshBootLoadingSeconds = 5.3;
  static constexpr double kArrivalDistanceMeters = 280.0;
  static constexpr double kLiveArrivalDistanceMeters = 9000.0;
  static constexpr double kRoadTripDistanceMeters = 350.0;
  static constexpr double kToneSkipArmWindowSeconds = 4.5;

  Fh2FlowController();

  // Starts the boot flow. When `bypass_boot_flow` is true (explicit --spawn /
  // --ui-screen / --fh1test / --showroom override), lands straight in kFreeroamCareer.
  // When `skip_intro_movies` is true, starts directly at kTitleScreen (matching retail
  // --skip_intro_movies behavior).
  Fh2FlowActions start(bool has_existing_completed_save, bool bypass_boot_flow = false,
                       std::string_view initial_car_media = "LAM_Huracan_15", bool skip_intro_movies = false,
                       bool arrived_at_festival = false);

  void set_min_loading_seconds(double seconds) { min_loading_s_ = seconds > 0.0 ? seconds : kMinLoadingSeconds; }
  void set_arrival_distance_meters(double meters) {
    arrival_distance_m_ = meters > 0.0 ? meters : kArrivalDistanceMeters;
  }
  void set_arrival_intro_enabled(bool enabled) { enable_arrival_intro_ = enabled; }
  bool is_fresh_boot_loading() const {
    return stage_ == Fh2FlowStage::kLoading && fresh_profile_ && !tone_video_played_;
  }
  bool tone_skip_prompt_visible() const {
    return (stage_ == Fh2FlowStage::kToneVideo || stage_ == Fh2FlowStage::kArrivalIntro ||
            stage_ == Fh2FlowStage::kFestivalArrive) &&
           tone_skip_armed_;
  }
  bool is_arrival_intro() const { return stage_ == Fh2FlowStage::kArrivalIntro; }

  // Jumps directly to a specific milestone stage (for sharded FTUE scripts).
  Fh2FlowActions jump_to_stage(Fh2FlowStage stage);

  // Advances the state machine by `dt_s` with player input and world signals.
  Fh2FlowActions update(double dt_s, const Fh2FlowInput& input, bool fmv_finished, bool world_ready,
                        double stage_driven_m, bool race_finished = false, int race_position = 1,
                        const std::array<double, 3>* player_pos = nullptr);

  // Career progression hooks (M4 / M5 milestones).
  void record_bonus_board_smash(int xp_bonus = 1000);
  void record_speed_trap_clear(double speed_kmh);
  void record_perk_unlock();
  void record_race_result(int position, int64_t reward_cr, int reward_xp);
  void record_save_persisted();

  Fh2FlowStage stage() const { return stage_; }
  Fh2FlowUiScreen desired_ui_screen() const;
  bool is_blocking_driving() const;
  bool is_starter_picker_open() const { return stage_ == Fh2FlowStage::kStarterCarPicker; }
  bool is_fmv_stage() const;

  const std::vector<Fh2StarterCarOption>& starter_options() const { return opening_.starter_options(); }
  int selected_starter_index() const { return selected_starter_index_; }
  static const std::vector<Fh2StarterPaintOption>& starter_paint_options();
  void set_two_step_starter_picker(bool enable) { two_step_starter_picker_ = enable; }
  int starter_picker_step() const { return starter_picker_step_; }
  int selected_paint_index() const { return selected_paint_index_; }
  std::array<float, 3> selected_paint_rgb() const;
  const char* selected_paint_name() const;
  void set_selected_starter_index(int index);
  void set_selected_paint_index(int index);
  std::string objective_title() const;
  std::string objective_detail() const;
  static Fh2CoastalSpawn coastal_arrival_spawn();

  Fh2FlowSnapshot snapshot() const;

 private:
  Fh2FlowActions enter_stage(Fh2FlowStage next);
  Fh2FlowActions update_starter_picker(const Fh2FlowInput& input);

  Fh2OpeningSequence opening_;
  Fh2FlowStage stage_ = Fh2FlowStage::kFreeroamCareer;
  bool fresh_profile_ = true;
  bool arrived_at_festival_ = false;
  bool booted_from_completed_save_ = false;
  bool two_step_starter_picker_ = false;
  int starter_picker_step_ = 0;
  int selected_paint_index_ = 0;
  bool tone_video_played_ = false;
  double min_loading_s_ = kMinLoadingSeconds;
  double arrival_distance_m_ = kArrivalDistanceMeters;
  bool enable_arrival_intro_ = false;
  bool tone_skip_armed_ = false;
  double tone_skip_arm_timer_s_ = 0.0;
  double stage_elapsed_s_ = 0.0;
  double stage_driven_m_ = 0.0;
  int selected_starter_index_ = 1;  // 0=Camaro, 1=Supra, 2=Z4
  std::string active_car_media_ = "LAM_Huracan_15";
  int64_t credits_ = 25000;
  int xp_ = 0;
  int races_completed_ = 0;
  int boards_smashed_ = 0;
  int speed_traps_cleared_ = 0;
  int perks_unlocked_ = 0;
  int save_count_ = 0;
};

}  // namespace shift::games::fh2
