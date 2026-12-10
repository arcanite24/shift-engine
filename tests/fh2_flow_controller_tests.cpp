// Unit tests for FH2 Retail Boot & First-30-Minute Career Flow Controller (Wave D).
#include <cmath>
#include <iostream>
#include <string>

#include "games/fh2/fh2_flow_controller.h"
#include "games/fh2/fh2_road_trip.h"

namespace {

int g_failures = 0;

#define EXPECT(cond)                                                            \
  do {                                                                          \
    if (!(cond)) {                                                              \
      std::cerr << "FAIL [" << __FILE__ << ":" << __LINE__ << "]: " #cond "\n"; \
      ++g_failures;                                                             \
    }                                                                           \
  } while (0)

using shift::games::fh2::Fh2FlowController;
using shift::games::fh2::Fh2FlowInput;
using shift::games::fh2::Fh2FlowStage;
using shift::games::fh2::Fh2FlowUiScreen;

void test_fresh_profile_full_ftue_flow() {
  Fh2FlowController flow;
  // M0: Cold boot -> BootSplash (Forza_Intro.wmv)
  auto act = flow.start(/*has_existing_completed_save=*/false, /*bypass_boot_flow=*/false);
  EXPECT(act.stage_changed);
  EXPECT(flow.stage() == Fh2FlowStage::kBootSplash);
  EXPECT(flow.is_blocking_driving());
  EXPECT(flow.is_fmv_stage());
  EXPECT(act.request_fmv_vpath.find("Forza_Intro.wmv") != std::string::npos);

  // Skip BootSplash -> TitleScreen (kTitle)
  Fh2FlowInput skip_in{};
  skip_in.press_a = true;
  act = flow.update(0.1, skip_in, /*fmv_finished=*/false, /*world_ready=*/true, 0.0);
  EXPECT(act.stage_changed);
  EXPECT(flow.stage() == Fh2FlowStage::kTitleScreen);
  EXPECT(flow.desired_ui_screen() == Fh2FlowUiScreen::kTitle);

  // Press Start on TitleScreen -> VideoCalibration -> confirm A -> Controller Loading
  Fh2FlowInput start_in{};
  start_in.press_start = true;
  act = flow.update(0.2, start_in, false, true, 0.0);
  EXPECT(flow.stage() == Fh2FlowStage::kVideoCalibration);
  EXPECT(flow.desired_ui_screen() == Fh2FlowUiScreen::kTitle);

  act = flow.update(0.2, skip_in, false, true, 0.0);
  EXPECT(flow.stage() == Fh2FlowStage::kLoading);
  EXPECT(flow.is_fresh_boot_loading());
  EXPECT(flow.desired_ui_screen() == Fh2FlowUiScreen::kLoading);

  // Loading stays active until kMinLoadingSeconds elapses
  act = flow.update(0.5, Fh2FlowInput{}, false, true, 0.0);
  EXPECT(!act.stage_changed);
  EXPECT(flow.stage() == Fh2FlowStage::kLoading);

  // Loading finishes -> ToneVideo (fresh profile)
  act = flow.update(1.0, Fh2FlowInput{}, false, true, 0.0);
  EXPECT(act.stage_changed);
  EXPECT(flow.stage() == Fh2FlowStage::kToneVideo);
  EXPECT(act.request_fmv_vpath.find("ToneVideo.wmv") != std::string::npos);

  // Bare A does not skip ToneVideo; 1st START arms "(>) Skip", 2nd START skips.
  act = flow.update(0.2, skip_in, /*fmv_finished=*/false, true, 0.0);
  EXPECT(!act.stage_changed);
  EXPECT(flow.stage() == Fh2FlowStage::kToneVideo);
  EXPECT(!flow.tone_skip_prompt_visible());

  act = flow.update(0.2, start_in, /*fmv_finished=*/false, true, 0.0);
  EXPECT(!act.stage_changed);
  EXPECT(flow.stage() == Fh2FlowStage::kToneVideo);
  EXPECT(flow.tone_skip_prompt_visible());

  // M1: 2nd START skips ToneVideo -> HuracanArrivalDrive (LAM_Huracan_15, coastal spawn)
  act = flow.update(0.5, start_in, /*fmv_finished=*/false, true, 0.0);
  EXPECT(act.stage_changed);
  EXPECT(flow.stage() == Fh2FlowStage::kHuracanArrivalDrive);
  EXPECT(!flow.tone_skip_prompt_visible());
  EXPECT(act.request_car_swap == "LAM_Huracan_15");
  EXPECT(act.request_coastal_spawn);
  EXPECT(!flow.is_blocking_driving());

  // Drive arrival distance -> FestivalArrive FMV
  act = flow.update(1.0, Fh2FlowInput{}, false, true, 300.0);
  EXPECT(flow.stage() == Fh2FlowStage::kFestivalArrive);
  EXPECT(act.request_fmv_vpath.find("FestivalArrive.wmv") != std::string::npos);

  // M2: Finish FestivalArrive -> StarterCarPicker (3 retail starters)
  act = flow.update(0.1, Fh2FlowInput{}, true, true, 0.0);
  EXPECT(flow.stage() == Fh2FlowStage::kStarterCarPicker);
  EXPECT(flow.is_starter_picker_open());
  EXPECT(flow.starter_options().size() == 3u);
  EXPECT(flow.selected_starter_index() == 1);  // default TOY_SupraRZ_98

  // Cycle Left -> CHE_CamaroSS_69 (idx 0), Right -> TOY_SupraRZ_98 (idx 1), confirm A
  Fh2FlowInput left_in{};
  left_in.nav_left = true;
  (void)flow.update(0.05, left_in, false, true, 0.0);
  EXPECT(flow.selected_starter_index() == 0);
  Fh2FlowInput right_in{};
  right_in.nav_right = true;
  (void)flow.update(0.05, right_in, false, true, 0.0);
  EXPECT(flow.selected_starter_index() == 1);

  act = flow.update(0.05, skip_in, false, true, 0.0);
  EXPECT(act.stage_changed);
  EXPECT(flow.stage() == Fh2FlowStage::kRoadTripConvoy);
  EXPECT(act.request_car_swap == "TOY_SupraRZ_98");
  EXPECT(act.request_start_road_trip);
  EXPECT(act.request_save_profile);

  // M3: Complete Road Trip -> ChampionshipRace1
  act = flow.update(1.0, Fh2FlowInput{}, false, true, 400.0);
  EXPECT(flow.stage() == Fh2FlowStage::kChampionshipRace1);
  EXPECT(act.request_start_championship);

  // Finish Race 1 in P1 -> FreeroamCareer with credits + XP + save
  act = flow.update(1.0, Fh2FlowInput{}, false, true, 500.0, /*race_finished=*/true, /*race_position=*/1);
  EXPECT(flow.stage() == Fh2FlowStage::kFreeroamCareer);
  EXPECT(act.request_save_profile);

  // M4/M5: Collectibles, speed trap, perk, save continuity
  flow.record_bonus_board_smash(1000);
  flow.record_speed_trap_clear(192.5);
  flow.record_perk_unlock();
  flow.record_save_persisted();
  const auto snap = flow.snapshot();
  EXPECT(snap.active_car_media == "TOY_SupraRZ_98");
  EXPECT(snap.credits == 40000);
  EXPECT(snap.xp == 5000);
  EXPECT(snap.races_completed == 1);
  EXPECT(snap.boards_smashed == 1);
  EXPECT(snap.speed_traps_cleared == 1);
  EXPECT(snap.perks_unlocked == 1);
  EXPECT(snap.save_count >= 2);
}

void test_existing_save_skips_tone_video_and_arrival() {
  Fh2FlowController flow;
  (void)flow.start(/*has_existing_completed_save=*/true, /*bypass_boot_flow=*/false, "AUD_R8Plus_13");
  EXPECT(flow.stage() == Fh2FlowStage::kBootSplash);

  Fh2FlowInput a_in{};
  a_in.press_a = true;
  (void)flow.update(0.1, a_in, false, true, 0.0);
  EXPECT(flow.stage() == Fh2FlowStage::kTitleScreen);

  // Existing save goes TitleScreen -> Loading -> FreeroamCareer directly
  (void)flow.update(0.1, a_in, false, true, 0.0);
  EXPECT(flow.stage() == Fh2FlowStage::kLoading);
  (void)flow.update(1.5, Fh2FlowInput{}, false, true, 0.0);
  EXPECT(flow.stage() == Fh2FlowStage::kFreeroamCareer);
  EXPECT(flow.snapshot().active_car_media == "AUD_R8Plus_13");
}

void test_stage_name_parsing() {
  Fh2FlowStage st{};
  EXPECT(shift::games::fh2::parse_fh2_flow_stage("BootSplash", st) && st == Fh2FlowStage::kBootSplash);
  EXPECT(shift::games::fh2::parse_fh2_flow_stage("title_screen", st) && st == Fh2FlowStage::kTitleScreen);
  EXPECT(shift::games::fh2::parse_fh2_flow_stage("HuracanArrivalDrive", st) &&
         st == Fh2FlowStage::kHuracanArrivalDrive);
  EXPECT(shift::games::fh2::parse_fh2_flow_stage("StarterCarPicker", st) && st == Fh2FlowStage::kStarterCarPicker);
  EXPECT(shift::games::fh2::parse_fh2_flow_stage("FreeroamCareer", st) && st == Fh2FlowStage::kFreeroamCareer);
  EXPECT(!shift::games::fh2::parse_fh2_flow_stage("not_a_stage", st));
}

void test_arrival_intro_duration_and_coastal_spawn() {
  const auto sp = Fh2FlowController::coastal_arrival_spawn();
  EXPECT(std::fabs(sp.x - 9466.671) < 1e-3 && std::fabs(sp.y - 4.406) < 1e-3 && std::fabs(sp.z - (-7882.727)) < 1e-3 &&
         std::fabs(sp.heading_rad - (-1.306)) < 1e-3);

  Fh2FlowController flow;
  flow.set_arrival_intro_enabled(true);
  (void)flow.jump_to_stage(Fh2FlowStage::kArrivalIntro);
  // Must stay in kArrivalIntro past the legacy 1.7s threshold until 18.0s or two-press START.
  (void)flow.update(5.0, Fh2FlowInput{}, false, true, 0.0);
  EXPECT(flow.stage() == Fh2FlowStage::kArrivalIntro);
  Fh2FlowInput start_in{};
  start_in.press_start = true;
  (void)flow.update(0.2, start_in, false, true, 0.0);
  EXPECT(flow.stage() == Fh2FlowStage::kArrivalIntro);
  EXPECT(flow.tone_skip_prompt_visible());
  (void)flow.update(0.2, start_in, false, true, 0.0);
  EXPECT(flow.stage() == Fh2FlowStage::kHuracanArrivalDrive);

  (void)flow.jump_to_stage(Fh2FlowStage::kArrivalIntro);
  (void)flow.update(17.5, Fh2FlowInput{}, false, true, 0.0);
  EXPECT(flow.stage() == Fh2FlowStage::kArrivalIntro);
  (void)flow.update(0.6, Fh2FlowInput{}, false, true, 0.0);
  EXPECT(flow.stage() == Fh2FlowStage::kHuracanArrivalDrive);
}

void test_championship_advances_once_and_preserves_final_results() {
  using namespace shift::games::fh2;
  Fh2ChampionshipDef def{};
  def.stages.resize(2);
  def.stages[0].name = "First race";
  def.stages[1].name = "Final race";
  def.stages[1].stage_index = 1;

  Fh2ChampionshipSession championship;
  EXPECT(championship.start(def, nullptr, {}));
  EXPECT(championship.complete_current_stage(2).place == 2);
  EXPECT(championship.advance_to_next_stage());
  EXPECT(championship.current_stage() && championship.current_stage()->name == "Final race");
  EXPECT(!championship.advance_to_next_stage());

  EXPECT(championship.complete_current_stage(1).place == 1);
  EXPECT(!championship.advance_to_next_stage());
  const auto outcome = championship.finalize();
  championship.cancel();
  EXPECT(outcome.finished);
  EXPECT(outcome.standings.size() == 8u);
  EXPECT(!championship.is_active());
  EXPECT(championship.current_stage() == nullptr);
}

}  // namespace

int main() {
  test_fresh_profile_full_ftue_flow();
  test_existing_save_skips_tone_video_and_arrival();
  test_stage_name_parsing();
  test_arrival_intro_duration_and_coastal_spawn();
  test_championship_advances_once_and_preserves_final_results();
  if (g_failures > 0) {
    std::cerr << g_failures << " test assertion(s) failed.\n";
    return 1;
  }
  std::cout << "fh2_flow_controller_tests: all assertions passed.\n";
  return 0;
}
