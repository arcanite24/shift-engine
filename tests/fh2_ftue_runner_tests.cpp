// FH2 FTUE flow, script parser, assertions, and AutopilotPad tests.
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#include "autopilot_pad.h"
#include "fh2_opening_fixture.h"
#include "ftue_script_runner.h"
#include "games/fh2/fh2_flow_controller.h"
#include "shift/vfs/vfs.h"

namespace {

int g_failures = 0;

#define EXPECT(cond)                                                            \
  do {                                                                          \
    if (!(cond)) {                                                              \
      std::cerr << "FAIL [" << __FILE__ << ":" << __LINE__ << "]: " #cond "\n"; \
      ++g_failures;                                                             \
    }                                                                           \
  } while (0)

namespace fh2 = shift::games::fh2;
using Stage = fh2::Fh2FlowStage;
using Flow = fh2::Fh2FlowController;

constexpr fh2::Fh2FlowInput kConfirm{.press_a = true};
constexpr fh2::Fh2FlowInput kStart{.press_start = true};
constexpr fh2::Fh2FlowInput kSkip{.skip_cutscene = true};

void expect_transition(const fh2::Fh2FlowActions& action, Stage next) {
  EXPECT(action.stage_changed);
  EXPECT(action.new_stage == next);
}

void test_authored_destination_arrival() {
  fh2::Fh2DestinationHub hub;
  hub.position = {1500.0, 25.0, 600.0};
  hub.radius_m = 50.0;
  hub.area_trigger_max_mph = 100.0;
  fh2::Fh2RoadTripDirector trip;
  trip.init({hub});
  EXPECT(trip.start_road_trip(0, {0.0, 25.0, 0.0}));
  EXPECT(!trip.update_convoy({350.0, 25.0, 0.0}));
  EXPECT(!trip.update_convoy({1500.0, 100.0, 600.0}));
  EXPECT(!trip.update_convoy({1500.0, 25.0, 600.0}, nullptr, 101.0));
  EXPECT(trip.update_convoy({1500.0, 25.0, 600.0}, nullptr, 100.0));
  EXPECT(trip.state().convoy_arrived);
  EXPECT(!trip.update_convoy({1500.0, 25.0, 600.0}));
}

void test_new_career(int index, const char* media) {
  Flow flow;
  flow.set_min_loading_seconds(Flow::kFreshBootLoadingSeconds);
  flow.set_arrival_intro_enabled(true);
  EXPECT(fh2_test::load_arrival_settings(flow));
  flow.set_two_step_starter_picker(true);

  expect_transition(flow.start(false), Stage::kBootSplash);
  const auto title = flow.update(0.0, kConfirm, false, true, 0.0);
  expect_transition(title, Stage::kTitleScreen);
  EXPECT(title.request_fmv_loop);
  EXPECT(!flow.update(0.0, {}, false, true, 0.0).stage_changed);
  expect_transition(flow.update(0.0, {.press_a = true, .press_start = true}, false, true, 0.0),
                    Stage::kVideoCalibration);
  EXPECT(!flow.update(0.0, {}, false, true, 0.0).stage_changed);
  expect_transition(flow.update(0.0, kConfirm, false, true, 0.0), Stage::kLoading);
  EXPECT(flow.is_fresh_boot_loading());
  EXPECT(!flow.update(Flow::kFreshBootLoadingSeconds - 0.25, {}, false, true, 0.0).stage_changed);
  EXPECT(flow.snapshot().loading_progress_01 < 1.0f);
  EXPECT(!flow.update(0.25, {}, false, false, 0.0).stage_changed);
  const auto tone = flow.update(0.25, {}, false, true, 0.0);
  expect_transition(tone, Stage::kToneVideo);
  EXPECT(tone.request_fmv_vpath.ends_with("/ToneVideo.wmv"));

  EXPECT(!flow.update(0.0, kConfirm, false, true, 0.0).stage_changed);
  EXPECT(!flow.tone_skip_prompt_visible());
  const auto ferry = flow.update(0.0, {}, true, true, 0.0);
  expect_transition(ferry, Stage::kArrivalIntro);
  EXPECT(ferry.request_fmv_vpath.ends_with("/Ferry.wmv"));
  EXPECT(ferry.request_coastal_spawn);
  EXPECT(flow.is_blocking_driving());
  EXPECT(flow.is_fmv_stage());
  EXPECT(!flow.update(20.0, {}, false, true, 0.0).stage_changed);
  const auto launch = flow.update(0.0, {}, true, true, 0.0);
  expect_transition(launch, Stage::kHuracanArrivalDrive);
  EXPECT(launch.request_coastal_spawn);
  EXPECT(launch.request_car_swap == "LAM_Huracan_15");
  EXPECT(!flow.is_blocking_driving());

  auto position = fh2_test::kRevealPosition;
  position[0] += 21.0;
  EXPECT(!flow.update(0.0, {}, false, true, 280.0, false, 1, &position).stage_changed);
  position[0] -= 1.0;
  const auto festival = flow.update(0.0, {}, false, true, 280.0, false, 1, &position);
  expect_transition(festival, Stage::kFestivalArrive);
  EXPECT(festival.request_arrived_save);
  EXPECT(!flow.opening_completed());
  EXPECT(!flow.update(0.0, {}, false, true, 0.0).request_arrived_save);
  expect_transition(flow.update(0.0, {}, true, true, 0.0), Stage::kStarterCarPicker);

  flow.set_selected_starter_index(index);
  EXPECT(flow.snapshot().selected_starter_media == media);
  const auto preview = flow.update(0.0, kConfirm, false, true, 0.0);
  EXPECT(flow.starter_picker_step() == 1);
  EXPECT(preview.paint_preview_changed);
  EXPECT(!preview.request_starter_commit && !preview.request_save_profile);
  EXPECT(!flow.opening_completed());
  const auto idle = flow.update(0.0, {}, false, true, 0.0);
  EXPECT(!idle.stage_changed && !idle.request_save_profile);

  const auto commit = flow.update(0.0, kConfirm, false, true, 0.0);
  expect_transition(commit, Stage::kRoadTripConvoy);
  EXPECT(commit.committed_starter_index == index);
  EXPECT(commit.request_car_swap == media);
  EXPECT(commit.request_starter_commit && commit.request_save_profile);
  EXPECT(commit.request_festival_spawn && commit.request_start_road_trip);
  EXPECT(flow.opening_completed());
  EXPECT(!flow.is_blocking_driving() && !flow.is_starter_picker_open());
  EXPECT(flow.snapshot().active_car_media == media);
  EXPECT(!flow.update(0.0, kConfirm, false, true, 0.0).request_starter_commit);
  EXPECT(!flow.update(0.0, {}, false, true, 350.0).stage_changed);
  const auto career = flow.update(0.0, {}, false, true, 0.0, false, 1, nullptr, true);
  expect_transition(career, Stage::kFreeroamCareer);
  EXPECT(career.request_save_profile);
  EXPECT(flow.snapshot().races_completed == 0);
  EXPECT(flow.snapshot().active_car_media == media);
}

void test_video_skips_and_invalid_deltas() {
  Flow flow;
  EXPECT(fh2_test::load_arrival_settings(flow));
  flow.set_arrival_intro_enabled(true);
  expect_transition(flow.start(false, false, "LAM_Huracan_15", true), Stage::kTitleScreen);
  expect_transition(flow.update(0.0, kStart, false, true, 0.0), Stage::kVideoCalibration);
  expect_transition(flow.update(0.0, kConfirm, false, true, 0.0), Stage::kLoading);
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  for (const double dt : {0.0, -1.0, nan, inf, -inf}) {
    EXPECT(!flow.update(dt, {}, false, true, dt).stage_changed);
    EXPECT(flow.snapshot().stage_elapsed_s == 0.0);
    EXPECT(flow.snapshot().loading_progress_01 == 0.0f);
  }
  expect_transition(flow.update(Flow::kMinLoadingSeconds, {}, false, true, 0.0), Stage::kToneVideo);
  EXPECT(!flow.update(0.0, kStart, false, true, 0.0).stage_changed);
  EXPECT(flow.tone_skip_prompt_visible());
  EXPECT(!flow.update(0.0, {}, false, true, 0.0).stage_changed);
  EXPECT(!flow.update(nan, {}, false, true, 0.0).stage_changed);
  EXPECT(flow.tone_skip_prompt_visible());
  expect_transition(flow.update(0.0, kStart, false, true, 0.0), Stage::kArrivalIntro);
  EXPECT(!flow.tone_skip_prompt_visible());
  EXPECT(!flow.update(0.0, kStart, false, true, 0.0).stage_changed);
  EXPECT(flow.tone_skip_prompt_visible());
  EXPECT(!flow.update(0.0, {}, false, true, 0.0).stage_changed);
  expect_transition(flow.update(0.0, kStart, false, true, 0.0), Stage::kHuracanArrivalDrive);
  EXPECT(!flow.update(0.0, {}, false, true, inf).stage_changed);
  expect_transition(flow.update(0.0, {}, false, true, 0.0, false, 1, &fh2_test::kRevealPosition),
                    Stage::kFestivalArrive);
  expect_transition(flow.update(0.0, kSkip, false, true, 0.0), Stage::kStarterCarPicker);

  flow.set_selected_starter_index(std::numeric_limits<int>::min());
  EXPECT(flow.selected_starter_index() == 0);
  flow.set_selected_starter_index(std::numeric_limits<int>::max());
  EXPECT(flow.selected_starter_index() == 2);
  const auto commit = flow.update(0.0, kConfirm, false, true, 0.0);
  EXPECT(commit.request_starter_commit && commit.committed_starter_index == 2);
  EXPECT(commit.request_car_swap == "BMW_Z4_11");
}

void test_completed_save_boot(int index, const char* media) {
  shift::vfs::VirtualFileSystem vfs;
  fh2::Fh2OpenWorldSession session;
  EXPECT(session.init(vfs, {}));
  session.mark_arrived_at_festival();
  EXPECT(session.select_starter_car(static_cast<size_t>(index), false));
  session.set_active_hub("nice");
  fh2::Fh2VehicleInput pose{};
  pose.position = {6150.0, 119.0, -5900.0};
  pose.heading_rad = 1.0;
  session.step(0.0, pose);
  const auto save = session.export_save_state();
  EXPECT(save.opening_completed && save.arrived_at_festival);
  EXPECT(save.selected_starter_index == index);
  EXPECT(save.active_car_media == media);
  EXPECT(save.active_hub == "nice");
  EXPECT(save.position == pose.position && save.heading_rad == pose.heading_rad);

  Flow flow;
  expect_transition(flow.start(save.opening_completed, false, save.active_car_media, true, save.arrived_at_festival),
                    Stage::kTitleScreen);
  expect_transition(flow.update(0.0, kStart, false, true, 0.0), Stage::kLoading);
  EXPECT(!flow.is_fresh_boot_loading());
  EXPECT(!flow.update(Flow::kMinLoadingSeconds, {}, false, false, 0.0).stage_changed);
  const auto career = flow.update(0.0, {}, false, true, 0.0, false, 1, &save.position);
  expect_transition(career, Stage::kFreeroamCareer);
  EXPECT(career.request_fmv_vpath.empty() && career.request_car_swap.empty());
  EXPECT(!career.request_coastal_spawn && !career.request_festival_spawn);
  EXPECT(!career.request_starter_commit && !career.request_arrived_save && !career.request_save_profile);
  EXPECT(flow.opening_completed());
  EXPECT(flow.snapshot().active_car_media == media);
  const auto direct = flow.start(true, true, save.active_car_media, false, true);
  expect_transition(direct, Stage::kFreeroamCareer);
  EXPECT(!direct.request_save_profile && direct.request_car_swap.empty());
}

void test_incomplete_save_resumes_festival() {
  Flow flow;
  expect_transition(flow.start(false, false, "LAM_Huracan_15", true, true), Stage::kTitleScreen);
  expect_transition(flow.update(0.0, kConfirm, false, true, 0.0), Stage::kLoading);
  const auto festival = flow.update(Flow::kMinLoadingSeconds, {}, false, true, 0.0);
  expect_transition(festival, Stage::kFestivalArrive);
  EXPECT(!festival.request_coastal_spawn);
  EXPECT(!flow.opening_completed());
  expect_transition(flow.update(0.0, kSkip, false, true, 0.0), Stage::kStarterCarPicker);
}

void test_ftue_script_parser_and_assertions() {
  const std::string text = R"(
# First-30-min FTUE v2 sample script
clock 60
wait_stage BootSplash timeout=10
press A hold=0.1
wait_screen title timeout=5
drive_route 350 speed_kmh=105 timeout=45
raw_input_probe 4.5
burst arrival 30
audio_tap arrival_live.wav 3.0
capture arrival_frame
assert_state stage == HuracanArrivalDrive
assert_state distance_m >= 280
assert_state credits >= 25000
stop
)";
  carview::FtueScript script{};
  std::string err;
  EXPECT(carview::parse_ftue_script(text, script, err));
  EXPECT(script.clock_hz == 60u);
  EXPECT(script.steps.size() == 12u);
  EXPECT(script.steps[0].kind == carview::FtueStepKind::kWaitStage);
  EXPECT(script.steps[3].kind == carview::FtueStepKind::kDriveRoute);
  EXPECT(std::fabs(script.steps[3].distance_m - 350.0) < 1e-3);
  EXPECT(std::fabs(script.steps[3].speed_kmh - 105.0) < 1e-3);
  EXPECT(script.steps[5].kind == carview::FtueStepKind::kBurst && script.steps[5].frames == 30u);

  // Invalid directive and removed self-faking shortcuts must fail cleanly.
  carview::FtueScript bad{};
  EXPECT(!carview::parse_ftue_script("bogus_cmd 123\n", bad, err));
  EXPECT(!err.empty());
  err.clear();
  EXPECT(!carview::parse_ftue_script("jump_stage HuracanArrivalDrive\n", bad, err));
  EXPECT(!err.empty());
  err.clear();
  EXPECT(!carview::parse_ftue_script("trigger_event bonus_board\n", bad, err));
  EXPECT(!err.empty());

  // Assertion evaluator (numeric + string + negative cases).
  carview::FtueRuntimeState st{};
  st.stage = "HuracanArrivalDrive";
  st.screen = "hud";
  st.active_car = "TOY_SupraRZ_98";
  st.distance_m = 312.5;
  st.credits = 40000;
  st.races_completed = 1;

  std::string det;
  EXPECT(carview::evaluate_ftue_assertion(st, "stage", "==", "huracanarrivaldrive", det));
  EXPECT(carview::evaluate_ftue_assertion(st, "active_car", "==", "TOY_SupraRZ_98", det));
  EXPECT(carview::evaluate_ftue_assertion(st, "distance_m", ">=", "280", det));
  EXPECT(carview::evaluate_ftue_assertion(st, "credits", ">", "25000", det));
  EXPECT(!carview::evaluate_ftue_assertion(st, "races_completed", ">=", "2", det));
  EXPECT(!carview::evaluate_ftue_assertion(st, "unknown_key", "==", "1", det));
}

void test_autopilot_pad_10km_curved_corridor() {
  // Build a gentle 10 km S-curve waypoint corridor and simulate a bicycle kinematic model at 60 Hz.
  std::vector<carview::AutopilotWaypoint> route;
  constexpr double kStepM = 25.0;
  constexpr int kPoints = 401;  // 10,000 m
  for (int i = 0; i < kPoints; ++i) {
    const double s = double(i) * kStepM;
    const double x = 85.0 * std::sin(s / 800.0);
    route.push_back(carview::AutopilotWaypoint{x, s, 100.0});
  }

  carview::AutopilotPad ap;
  ap.set_route(route);
  carview::AutopilotVehiclePose pose{0.0, 0.0, 0.0, 0.0};

  constexpr double dt = 1.0 / 60.0;
  double max_cte = 0.0;
  double peak_kmh = 0.0;
  constexpr double kWheelbase = 2.65;

  for (int tick = 0; tick < 60 * 480; ++tick) {
    carview::AutopilotTelemetry tel{};
    const auto pad = ap.compute_pad(pose, dt, &tel);
    max_cte = std::max(max_cte, tel.cross_track_error_m);

    const double thr = double(pad.right_trigger) / 255.0;
    const double brk = double(pad.left_trigger) / 255.0;
    const double steer_rad = (double(pad.thumb_lx) / 32767.0) * 0.42;
    const double accel = 6.5 * thr - 9.5 * brk - 0.0018 * pose.speed_mps * pose.speed_mps;
    pose.speed_mps = std::clamp(pose.speed_mps + accel * dt, 0.0, 45.0);
    pose.heading_rad += (pose.speed_mps / kWheelbase) * std::tan(steer_rad) * dt;
    pose.x += std::sin(pose.heading_rad) * pose.speed_mps * dt;
    pose.z += std::cos(pose.heading_rad) * pose.speed_mps * dt;
    peak_kmh = std::max(peak_kmh, pose.speed_mps * 3.6);
    if (ap.route_completed(pose, 25.0)) break;
  }

  EXPECT(ap.route_completed(pose, 25.0));
  EXPECT(max_cte < 3.5);
  EXPECT(peak_kmh > 85.0);

  // Raw open-loop input probe exercises launch -> coast -> steer -> brake.
  const auto p0 = carview::sample_raw_input_probe_pad(0.5);
  const auto p1 = carview::sample_raw_input_probe_pad(2.5);
  const auto p2 = carview::sample_raw_input_probe_pad(3.5);
  const auto p3 = carview::sample_raw_input_probe_pad(4.5);
  EXPECT(p0.right_trigger == 255u && p0.thumb_lx == 0);
  EXPECT(p1.right_trigger == 0u && p1.left_trigger == 0u);
  EXPECT(p2.thumb_lx > 8000 && p2.right_trigger > 100u);
  EXPECT(p3.left_trigger == 255u);
}

}  // namespace

int main() {
  test_authored_destination_arrival();
  constexpr std::array<const char*, 3> starters{"CHE_CamaroSS_69", "TOY_SupraRZ_98", "BMW_Z4_11"};
  for (size_t index = 0; index < starters.size(); ++index) {
    test_new_career(static_cast<int>(index), starters[index]);
    test_completed_save_boot(static_cast<int>(index), starters[index]);
  }
  test_video_skips_and_invalid_deltas();
  test_incomplete_save_resumes_festival();
  test_ftue_script_parser_and_assertions();
  test_autopilot_pad_10km_curved_corridor();
  if (g_failures > 0) {
    std::cerr << g_failures << " test assertion(s) failed.\n";
    return 1;
  }
  std::cout << "fh2_ftue_runner_tests: all assertions passed.\n";
  return 0;
}
