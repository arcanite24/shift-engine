#include "games/fh2/fh2_flow_controller.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "shift/core/string_utils.h"

namespace shift::games::fh2 {
namespace {

const char* ui_screen_name_for(Fh2FlowUiScreen s) {
  switch (s) {
    case Fh2FlowUiScreen::kHud:
      return "hud";
    case Fh2FlowUiScreen::kPause:
      return "pause";
    case Fh2FlowUiScreen::kMap:
      return "map";
    case Fh2FlowUiScreen::kPreRace:
      return "prerace";
    case Fh2FlowUiScreen::kPostRace:
      return "postrace";
    case Fh2FlowUiScreen::kTitle:
      return "title";
    case Fh2FlowUiScreen::kLoading:
      return "loading";
    case Fh2FlowUiScreen::kControls:
      return "controls";
  }
  return "hud";
}

bool advance_two_press_skip(double dt_s, bool press_start, bool& armed, double& timer_s, double window_s) {
  if (armed) {
    timer_s -= std::max(0.0, dt_s);
    if (timer_s <= 0.0) {
      armed = false;
      timer_s = 0.0;
    }
  }
  if (!press_start) return false;
  if (armed) return true;
  armed = true;
  timer_s = window_s;
  return false;
}

}  // namespace

const char* to_string(Fh2FlowStage stage) {
  switch (stage) {
    case Fh2FlowStage::kBootSplash:
      return "BootSplash";
    case Fh2FlowStage::kTitleScreen:
      return "TitleScreen";
    case Fh2FlowStage::kVideoCalibration:
      return "VideoCalibration";
    case Fh2FlowStage::kToneVideo:
      return "ToneVideo";
    case Fh2FlowStage::kArrivalIntro:
      return "ArrivalIntro";
    case Fh2FlowStage::kLoading:
      return "Loading";
    case Fh2FlowStage::kHuracanArrivalDrive:
      return "HuracanArrivalDrive";
    case Fh2FlowStage::kFestivalArrive:
      return "FestivalArrive";
    case Fh2FlowStage::kStarterCarPicker:
      return "StarterCarPicker";
    case Fh2FlowStage::kRoadTripConvoy:
      return "RoadTripConvoy";
    case Fh2FlowStage::kChampionshipRace1:
      return "ChampionshipRace1";
    case Fh2FlowStage::kFreeroamCareer:
      return "FreeroamCareer";
  }
  return "FreeroamCareer";
}

bool parse_fh2_flow_stage(std::string_view name, Fh2FlowStage& out) {
  const std::string lo = shift::core::lower_ascii(shift::core::trim_ascii(name));
  if (lo == "bootsplash" || lo == "boot_splash" || lo == "splash") {
    out = Fh2FlowStage::kBootSplash;
    return true;
  }
  if (lo == "titlescreen" || lo == "title_screen" || lo == "title" || lo == "pressstart") {
    out = Fh2FlowStage::kTitleScreen;
    return true;
  }
  if (lo == "videocalibration" || lo == "video_calibration" || lo == "gamma" || lo == "video") {
    out = Fh2FlowStage::kVideoCalibration;
    return true;
  }
  if (lo == "tonevideo" || lo == "tone_video") {
    out = Fh2FlowStage::kToneVideo;
    return true;
  }
  if (lo == "arrivalintro" || lo == "arrival_intro") {
    out = Fh2FlowStage::kArrivalIntro;
    return true;
  }
  if (lo == "loading") {
    out = Fh2FlowStage::kLoading;
    return true;
  }
  if (lo == "huracanarrivaldrive" || lo == "huracan_arrival_drive" || lo == "arrival") {
    out = Fh2FlowStage::kHuracanArrivalDrive;
    return true;
  }
  if (lo == "festivalarrive" || lo == "festival_arrive") {
    out = Fh2FlowStage::kFestivalArrive;
    return true;
  }
  if (lo == "startercarpicker" || lo == "starter_car_picker" || lo == "starter") {
    out = Fh2FlowStage::kStarterCarPicker;
    return true;
  }
  if (lo == "roadtripconvoy" || lo == "road_trip_convoy" || lo == "roadtrip") {
    out = Fh2FlowStage::kRoadTripConvoy;
    return true;
  }
  if (lo == "championshiprace1" || lo == "championship_race_1" || lo == "race1") {
    out = Fh2FlowStage::kChampionshipRace1;
    return true;
  }
  if (lo == "freeroamcareer" || lo == "freeroam_career" || lo == "freeroam") {
    out = Fh2FlowStage::kFreeroamCareer;
    return true;
  }
  return false;
}

Fh2FlowController::Fh2FlowController() = default;

Fh2CoastalSpawn Fh2FlowController::coastal_arrival_spawn() {
  return Fh2CoastalSpawn{};
}

Fh2FlowUiScreen Fh2FlowController::desired_ui_screen() const {
  if (stage_ == Fh2FlowStage::kTitleScreen || stage_ == Fh2FlowStage::kVideoCalibration) {
    return Fh2FlowUiScreen::kTitle;
  }
  if (stage_ == Fh2FlowStage::kLoading) return Fh2FlowUiScreen::kLoading;
  return Fh2FlowUiScreen::kHud;
}

bool Fh2FlowController::is_fmv_stage() const {
  return stage_ == Fh2FlowStage::kBootSplash || stage_ == Fh2FlowStage::kToneVideo ||
         stage_ == Fh2FlowStage::kFestivalArrive;
}

bool Fh2FlowController::is_blocking_driving() const {
  return stage_ == Fh2FlowStage::kBootSplash || stage_ == Fh2FlowStage::kTitleScreen ||
         stage_ == Fh2FlowStage::kVideoCalibration || stage_ == Fh2FlowStage::kToneVideo ||
         stage_ == Fh2FlowStage::kArrivalIntro || stage_ == Fh2FlowStage::kLoading ||
         stage_ == Fh2FlowStage::kFestivalArrive || stage_ == Fh2FlowStage::kStarterCarPicker;
}

Fh2FlowActions Fh2FlowController::enter_stage(Fh2FlowStage next) {
  stage_ = next;
  stage_elapsed_s_ = 0.0;
  stage_driven_m_ = 0.0;
  tone_skip_armed_ = false;
  tone_skip_arm_timer_s_ = 0.0;

  Fh2FlowActions act{};
  act.stage_changed = true;
  act.new_stage = stage_;
  act.target_screen = desired_ui_screen();

  switch (stage_) {
    case Fh2FlowStage::kBootSplash:
      act.request_fmv_vpath = Fh2OpeningSequence::video_vpath_for_stage(Fh2OpeningStage::kSplashIntros);
      break;
    case Fh2FlowStage::kTitleScreen:
      act.request_fmv_vpath = Fh2OpeningSequence::video_vpath_for_stage(Fh2OpeningStage::kPressStart);
      act.request_fmv_loop = true;
      break;
    case Fh2FlowStage::kVideoCalibration:
      // Keep PressStart.wmv + title music running seamlessly behind VIDEO calibration.
      break;
    case Fh2FlowStage::kToneVideo:
      act.request_fmv_vpath = Fh2OpeningSequence::video_vpath_for_stage(Fh2OpeningStage::kToneVideo);
      break;
    case Fh2FlowStage::kArrivalIntro:
      // Preload cover car and Castelletto waterfront behind the brief arrival intro fade.
      active_car_media_ = opening_.cover_car_media();
      act.request_car_swap = active_car_media_;
      act.request_coastal_spawn = true;
      break;
    case Fh2FlowStage::kLoading:
      break;
    case Fh2FlowStage::kHuracanArrivalDrive:
      active_car_media_ = opening_.cover_car_media();
      act.request_car_swap = active_car_media_;
      act.request_coastal_spawn = true;
      act.toast_title = "WELCOME TO SOUTHERN EUROPE";
      act.toast_detail = "DRIVE THE HURACAN TO THE HORIZON FESTIVAL";
      break;
    case Fh2FlowStage::kFestivalArrive:
      act.request_arrived_save = true;
      arrived_at_festival_ = true;
      act.request_fmv_vpath = Fh2OpeningSequence::video_vpath_for_stage(Fh2OpeningStage::kRoadTripBriefing);
      break;
    case Fh2FlowStage::kStarterCarPicker:
      starter_picker_step_ = 0;
      selected_paint_index_ = 0;
      act.request_car_swap = opening_.starter_options()[static_cast<size_t>(selected_starter_index_)].media_name;
      act.toast_title = "CHOOSE YOUR FIRST HORIZON CAR";
      act.toast_detail = "USE LEFT/RIGHT AND PRESS A TO SELECT";
      break;
    case Fh2FlowStage::kRoadTripConvoy:
      act.request_start_road_trip = true;
      act.toast_title = "HORIZON ROAD TRIP";
      act.toast_detail = "FOLLOW THE CONVOY TO CASTELLETTO";
      break;
    case Fh2FlowStage::kChampionshipRace1:
      act.request_start_championship = true;
      act.toast_title = "CASTELLETTO CHAMPIONSHIP";
      act.toast_detail = "RACE 1 OF 4 - FINISH ON THE PODIUM";
      break;
    case Fh2FlowStage::kFreeroamCareer:
      opening_.mark_completed();
      act.request_save_profile = !booted_from_completed_save_;
      booted_from_completed_save_ = false;
      act.toast_title = "SOUTHERN EUROPE OPEN";
      act.toast_detail = "EXPLORE, SMASH BONUS BOARDS, AND ENTER CHAMPIONSHIPS";
      break;
  }
  return act;
}

Fh2FlowActions Fh2FlowController::start(bool has_existing_completed_save, bool bypass_boot_flow,
                                        std::string_view initial_car_media, bool skip_intro_movies,
                                        bool arrived_at_festival) {
  fresh_profile_ = !has_existing_completed_save;
  arrived_at_festival_ = arrived_at_festival;
  booted_from_completed_save_ = has_existing_completed_save;
  tone_video_played_ = has_existing_completed_save;
  if (!initial_car_media.empty()) active_car_media_ = std::string(initial_car_media);
  opening_.reset();
  if (has_existing_completed_save) opening_.mark_completed();

  if (bypass_boot_flow) {
    return enter_stage(Fh2FlowStage::kFreeroamCareer);
  }
  return enter_stage(skip_intro_movies ? Fh2FlowStage::kTitleScreen : Fh2FlowStage::kBootSplash);
}

Fh2FlowActions Fh2FlowController::jump_to_stage(Fh2FlowStage stage) {
  return enter_stage(stage);
}

Fh2FlowActions Fh2FlowController::update(double dt_s, const Fh2FlowInput& input, bool fmv_finished, bool world_ready,
                                         double stage_driven_m, bool race_finished, int race_position,
                                         const std::array<double, 3>* player_pos) {
  stage_elapsed_s_ += std::max(0.0, dt_s);
  stage_driven_m_ = std::max(0.0, stage_driven_m);
  const bool confirm = input.press_a || input.press_start;
  const bool skip = input.skip_cutscene || confirm;

  switch (stage_) {
    case Fh2FlowStage::kBootSplash:
      if (fmv_finished || skip) return enter_stage(Fh2FlowStage::kTitleScreen);
      break;

    case Fh2FlowStage::kTitleScreen:
      if (confirm) {
        const bool need_calibration = fresh_profile_ && !arrived_at_festival_;
        return enter_stage(need_calibration ? Fh2FlowStage::kVideoCalibration : Fh2FlowStage::kLoading);
      }
      break;

    case Fh2FlowStage::kVideoCalibration:
      if (confirm) {
        return enter_stage(Fh2FlowStage::kLoading);
      }
      break;

    case Fh2FlowStage::kLoading:
      if (world_ready && stage_elapsed_s_ >= min_loading_s_) {
        if (fresh_profile_ && arrived_at_festival_) return enter_stage(Fh2FlowStage::kFestivalArrive);
        if (fresh_profile_ && !tone_video_played_) {
          tone_video_played_ = true;
          return enter_stage(Fh2FlowStage::kToneVideo);
        }
        return enter_stage(fresh_profile_ ? Fh2FlowStage::kHuracanArrivalDrive : Fh2FlowStage::kFreeroamCareer);
      }
      break;

    case Fh2FlowStage::kToneVideo: {
      const bool skip_done = fmv_finished || input.skip_cutscene ||
                             advance_two_press_skip(dt_s, input.press_start, tone_skip_armed_, tone_skip_arm_timer_s_,
                                                    kToneSkipArmWindowSeconds);
      if (skip_done) {
        const Fh2FlowStage next =
            fresh_profile_ ? (enable_arrival_intro_ ? Fh2FlowStage::kArrivalIntro : Fh2FlowStage::kHuracanArrivalDrive)
                           : Fh2FlowStage::kFreeroamCareer;
        return enter_stage(next);
      }
      break;
    }

    case Fh2FlowStage::kArrivalIntro: {
      const bool skip_done = input.skip_cutscene || stage_elapsed_s_ >= 18.0 ||
                             advance_two_press_skip(dt_s, input.press_start, tone_skip_armed_, tone_skip_arm_timer_s_,
                                                    kToneSkipArmWindowSeconds);
      if (skip_done) return enter_stage(Fh2FlowStage::kHuracanArrivalDrive);
      break;
    }

    case Fh2FlowStage::kHuracanArrivalDrive:
      if (stage_driven_m_ >= arrival_distance_m_ ||
          (player_pos && std::hypot((*player_pos)[0] - kFestivalDestinationHub[0],
                                    (*player_pos)[2] - kFestivalDestinationHub[2]) <= kFestivalTriggerRadiusMeters)) {
        return enter_stage(Fh2FlowStage::kFestivalArrive);
      }
      break;

    case Fh2FlowStage::kFestivalArrive:
      if (fmv_finished || input.skip_cutscene ||
          advance_two_press_skip(dt_s, input.press_start, tone_skip_armed_, tone_skip_arm_timer_s_,
                                 kToneSkipArmWindowSeconds)) {
        return enter_stage(Fh2FlowStage::kStarterCarPicker);
      }
      break;

    case Fh2FlowStage::kStarterCarPicker:
      return update_starter_picker(input);

    case Fh2FlowStage::kRoadTripConvoy:
      if (stage_driven_m_ >= kRoadTripDistanceMeters) {
        return enter_stage(Fh2FlowStage::kChampionshipRace1);
      }
      break;

    case Fh2FlowStage::kChampionshipRace1:
      if (race_finished) {
        const int64_t payout = (race_position <= 1) ? 15000 : ((race_position <= 3) ? 10000 : 6000);
        const int xp_gain = (race_position <= 1) ? 3500 : 2000;
        record_race_result(race_position, payout, xp_gain);
        Fh2FlowActions act = enter_stage(Fh2FlowStage::kFreeroamCareer);
        ++save_count_;
        return act;
      }
      break;

    case Fh2FlowStage::kFreeroamCareer:
      break;
  }

  Fh2FlowActions noop{};
  noop.new_stage = stage_;
  noop.target_screen = desired_ui_screen();
  return noop;
}

const std::vector<Fh2StarterPaintOption>& Fh2FlowController::starter_paint_options() {
  static const std::vector<Fh2StarterPaintOption> options = {
      {"Classic White", {0.95f, 0.95f, 0.92f}},    {"Rosso Corsa", {0.85f, 0.02f, 0.03f}},
      {"Riviera Blue", {0.02f, 0.42f, 0.80f}},     {"Giallo Midas", {1.00f, 0.72f, 0.02f}},
      {"Emerald Metallic", {0.02f, 0.35f, 0.18f}}, {"Gunmetal Silver", {0.34f, 0.37f, 0.40f}},
      {"Midnight Black", {0.02f, 0.02f, 0.03f}},   {"Sunset Orange", {1.00f, 0.22f, 0.03f}},
  };
  return options;
}

std::array<float, 3> Fh2FlowController::selected_paint_rgb() const {
  return starter_paint_options()[static_cast<size_t>(selected_paint_index_)].rgb;
}

const char* Fh2FlowController::selected_paint_name() const {
  return starter_paint_options()[static_cast<size_t>(selected_paint_index_)].name;
}

void Fh2FlowController::set_selected_starter_index(int index) {
  selected_starter_index_ = std::clamp(index, 0, static_cast<int>(opening_.starter_options().size()) - 1);
}

void Fh2FlowController::set_selected_paint_index(int index) {
  selected_paint_index_ = std::clamp(index, 0, static_cast<int>(starter_paint_options().size()) - 1);
}

Fh2FlowActions Fh2FlowController::update_starter_picker(const Fh2FlowInput& input) {
  Fh2FlowActions act{};
  act.new_stage = stage_;
  act.target_screen = desired_ui_screen();
  const bool confirm = input.press_a || input.press_start;
  const int direction = static_cast<int>(input.nav_right) - static_cast<int>(input.nav_left);
  if (starter_picker_step_ == 1 && input.press_b) {
    starter_picker_step_ = 0;
    return act;
  }
  if (starter_picker_step_ == 0) {
    const int n = static_cast<int>(opening_.starter_options().size());
    if (n == 0) return act;
    if (direction != 0) {
      selected_starter_index_ = (selected_starter_index_ + n + direction) % n;
      act.request_car_swap = opening_.starter_options()[static_cast<size_t>(selected_starter_index_)].media_name;
    }
    if (confirm && two_step_starter_picker_) {
      starter_picker_step_ = 1;
      act.paint_preview_changed = true;
      act.preview_paint_rgb = selected_paint_rgb();
      return act;
    }
  } else if (direction != 0) {
    const int n = static_cast<int>(starter_paint_options().size());
    selected_paint_index_ = (selected_paint_index_ + n + direction) % n;
    act.paint_preview_changed = true;
    act.preview_paint_rgb = selected_paint_rgb();
  }
  if (!confirm) return act;
  (void)opening_.select_starter_car(static_cast<size_t>(selected_starter_index_), false);
  active_car_media_ = opening_.starter_options()[static_cast<size_t>(selected_starter_index_)].media_name;
  act = enter_stage(Fh2FlowStage::kRoadTripConvoy);
  act.request_car_swap = active_car_media_;
  act.request_festival_spawn = true;
  act.request_starter_commit = true;
  act.committed_starter_index = selected_starter_index_;
  act.committed_paint_rgb = selected_paint_rgb();
  act.request_save_profile = true;
  ++save_count_;
  return act;
}

void Fh2FlowController::record_bonus_board_smash(int xp_bonus) {
  ++boards_smashed_;
  xp_ += std::max(0, xp_bonus);
}

void Fh2FlowController::record_speed_trap_clear(double /*speed_kmh*/) {
  ++speed_traps_cleared_;
  xp_ += 500;
}

void Fh2FlowController::record_perk_unlock() {
  ++perks_unlocked_;
}

void Fh2FlowController::record_race_result(int /*position*/, int64_t reward_cr, int reward_xp) {
  ++races_completed_;
  credits_ += std::max<int64_t>(0, reward_cr);
  xp_ += std::max(0, reward_xp);
}

void Fh2FlowController::record_save_persisted() {
  ++save_count_;
}

std::string Fh2FlowController::objective_title() const {
  switch (stage_) {
    case Fh2FlowStage::kHuracanArrivalDrive:
      return "HORIZON ARRIVAL";
    case Fh2FlowStage::kRoadTripConvoy:
      return "HORIZON ROAD TRIP";
    case Fh2FlowStage::kChampionshipRace1:
      return "CASTELLETTO CHAMPIONSHIP";
    case Fh2FlowStage::kStarterCarPicker:
      return "SELECT YOUR FIRST CAR";
    default:
      return {};
  }
}

std::string Fh2FlowController::objective_detail() const {
  char buf[160];
  switch (stage_) {
    case Fh2FlowStage::kHuracanArrivalDrive: {
      const double rem = std::max(0.0, arrival_distance_m_ - stage_driven_m_);
      std::snprintf(buf, sizeof(buf), "Drive the Huracan to the Horizon Festival (%.0fm remaining)", rem);
      return buf;
    }
    case Fh2FlowStage::kRoadTripConvoy: {
      const double rem = std::max(0.0, kRoadTripDistanceMeters - stage_driven_m_);
      std::snprintf(buf, sizeof(buf), "Follow the Horizon Road Trip to Castelletto (%.0fm remaining)", rem);
      return buf;
    }
    case Fh2FlowStage::kChampionshipRace1:
      return "Complete Race 1 to earn credits, XP, and unlock Free Roam";
    default:
      return {};
  }
}

Fh2FlowSnapshot Fh2FlowController::snapshot() const {
  Fh2FlowSnapshot s{};
  s.stage = stage_;
  s.stage_name = to_string(stage_);
  s.ui_screen = desired_ui_screen();
  s.ui_screen_name = ui_screen_name_for(s.ui_screen);
  s.fresh_profile = fresh_profile_;
  s.controls_locked = is_blocking_driving();
  s.stage_elapsed_s = stage_elapsed_s_;
  s.loading_progress_01 =
      (stage_ == Fh2FlowStage::kLoading) ? std::clamp(float(stage_elapsed_s_ / kMinLoadingSeconds), 0.0f, 1.0f) : 1.0f;
  s.arrival_progress_01 = std::clamp(float(stage_driven_m_ / std::max(1.0, arrival_distance_m_)), 0.0f, 1.0f);
  s.road_trip_progress_01 = std::clamp(float(stage_driven_m_ / kRoadTripDistanceMeters), 0.0f, 1.0f);
  s.selected_starter_index = selected_starter_index_;
  if (!opening_.starter_options().empty() && selected_starter_index_ >= 0 &&
      static_cast<size_t>(selected_starter_index_) < opening_.starter_options().size()) {
    s.selected_starter_media = opening_.starter_options()[static_cast<size_t>(selected_starter_index_)].media_name;
  }
  s.active_car_media = active_car_media_;
  s.credits = credits_;
  s.xp = xp_;
  s.races_completed = races_completed_;
  s.boards_smashed = boards_smashed_;
  s.speed_traps_cleared = speed_traps_cleared_;
  s.perks_unlocked = perks_unlocked_;
  s.save_count = save_count_;
  return s;
}

}  // namespace shift::games::fh2
