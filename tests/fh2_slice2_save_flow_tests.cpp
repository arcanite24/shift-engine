// Wave 4 Slice 2: festival arrival, starter previews, and opening-save continuity.
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <string>

#include "fh2_opening_fixture.h"
#include "fh2_test_fixtures.h"
#include "games/fh2/fh2_flow_controller.h"
#include "games/fh2/fh2_save.h"
#include "games/fh2/fh2_session.h"
#include "games/fh2/fh2_showcases.h"
#include "shift/vfs/vfs.h"

namespace {

namespace fh2 = shift::games::fh2;
namespace fs = std::filesystem;
int g_failures = 0;

void check(bool condition, const char* expression, int line) {
  if (condition) return;
  std::cerr << "FAIL line " << line << ": " << expression << '\n';
  ++g_failures;
}

#define CHECK(expression) check(static_cast<bool>(expression), #expression, __LINE__)

struct TempDir {
  fs::path path;
  explicit TempDir(const char* tag) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    path = fs::temp_directory_path() / ("shift_fh2_slice2_" + std::string(tag) + std::to_string(stamp));
    CHECK(fs::create_directory(path));
  }
  ~TempDir() {
    std::error_code error;
    fs::remove_all(path, error);
  }
};

fh2::Fh2FlowInput confirm_input() {
  fh2::Fh2FlowInput input;
  input.press_a = true;
  return input;
}

fh2::Fh2FlowActions finish_loading(fh2::Fh2FlowController& flow) {
  (void)flow.update(0.1, confirm_input(), false, true, 0.0);
  if (flow.stage() == fh2::Fh2FlowStage::kVideoCalibration) {
    (void)flow.update(0.1, confirm_input(), false, true, 0.0);
  }
  CHECK(flow.stage() == fh2::Fh2FlowStage::kLoading);
  return flow.update(10.0, {}, false, true, 0.0);
}

void drive_to_festival(fh2::Fh2FlowController& flow) {
  CHECK(fh2_test::load_arrival_settings(flow));
  (void)flow.start(false, false, "LAM_Huracan_15", true);
  (void)finish_loading(flow);
  CHECK(flow.stage() == fh2::Fh2FlowStage::kToneVideo);
  (void)flow.update(0.1, {}, true, true, 0.0);
  CHECK(flow.stage() == fh2::Fh2FlowStage::kHuracanArrivalDrive);
}

void test_spatial_festival_arrival() {
  fh2::Fh2FlowController flow;
  drive_to_festival(flow);
  auto position = fh2_test::kRevealPosition;
  position[1] += 21.0;
  auto action = flow.update(0.1, {}, false, true, 0.0, false, 1, &position);
  CHECK(flow.stage() == fh2::Fh2FlowStage::kHuracanArrivalDrive);
  CHECK(!action.request_arrived_save);
  position[1] -= 42.0;
  action = flow.update(0.1, {}, false, true, 0.0, false, 1, &position);
  CHECK(flow.stage() == fh2::Fh2FlowStage::kFestivalArrive);
  CHECK(action.stage_changed);
  CHECK(action.request_arrived_save);
  CHECK(action.request_fmv_vpath.find("FestivalArrive.wmv") != std::string::npos);
  action = flow.update(0.1, {}, false, true, 0.0, false, 1, &position);
  CHECK(!action.request_arrived_save);
}

void test_festival_requires_two_start_presses() {
  fh2::Fh2FlowController flow;
  drive_to_festival(flow);
  (void)flow.update(0.1, {}, false, true, 0.0, false, 1, &fh2_test::kRevealPosition);
  CHECK(flow.stage() == fh2::Fh2FlowStage::kFestivalArrive);
  auto action = flow.update(0.1, confirm_input(), false, true, 0.0);
  CHECK(!action.stage_changed);
  CHECK(!flow.tone_skip_prompt_visible());
  fh2::Fh2FlowInput start;
  start.press_start = true;
  action = flow.update(0.1, start, false, true, 0.0);
  CHECK(!action.stage_changed);
  CHECK(flow.tone_skip_prompt_visible());
  (void)flow.update(fh2::Fh2FlowController::kToneSkipArmWindowSeconds + 0.1, {}, false, true, 0.0);
  CHECK(!flow.tone_skip_prompt_visible());
  action = flow.update(0.1, start, false, true, 0.0);
  CHECK(!action.stage_changed);
  CHECK(flow.tone_skip_prompt_visible());
  (void)flow.update(0.1, {}, false, true, 0.0);
  action = flow.update(0.1, start, false, true, 0.0);
  CHECK(action.stage_changed);
  CHECK(flow.stage() == fh2::Fh2FlowStage::kStarterCarPicker);
  CHECK(!flow.tone_skip_prompt_visible());
  CHECK(action.request_car_swap ==
        flow.starter_options()[static_cast<size_t>(flow.selected_starter_index())].media_name);
}

void test_two_step_starter_picker() {
  fh2::Fh2FlowController flow;
  flow.set_two_step_starter_picker(true);
  drive_to_festival(flow);
  (void)flow.update(0.1, {}, false, true, 0.0, false, 1, &fh2_test::kRevealPosition);
  (void)flow.update(0.1, {}, true, true, 0.0);
  CHECK(flow.stage() == fh2::Fh2FlowStage::kStarterCarPicker);
  CHECK(flow.starter_picker_step() == 0);
  CHECK(flow.selected_paint_index() == 0);
  flow.set_selected_starter_index(0);
  fh2::Fh2FlowInput right;
  right.nav_right = true;
  auto action = flow.update(0.1, right, false, true, 0.0);
  CHECK(flow.selected_starter_index() == 1);
  CHECK(action.request_car_swap == "TOY_SupraRZ_98");
  CHECK(!action.request_starter_commit);
  action = flow.update(0.1, confirm_input(), false, true, 0.0);
  CHECK(flow.starter_picker_step() == 1);
  CHECK(!action.request_starter_commit);
  CHECK(!action.request_save_profile);
  action = flow.update(0.1, right, false, true, 0.0);
  CHECK(flow.selected_paint_index() == 1);
  CHECK(action.paint_preview_changed);
  CHECK(action.preview_paint_rgb == flow.selected_paint_rgb());
  CHECK(std::string(flow.selected_paint_name()) == "Rosso Corsa");
  const auto paint = action.preview_paint_rgb;
  fh2::Fh2FlowInput back;
  back.press_b = true;
  action = flow.update(0.1, back, false, true, 0.0);
  CHECK(flow.starter_picker_step() == 0);
  CHECK(!action.request_starter_commit);
  (void)flow.update(0.1, confirm_input(), false, true, 0.0);
  CHECK(flow.starter_picker_step() == 1);
  CHECK(flow.selected_paint_rgb() == paint);
  action = flow.update(0.1, confirm_input(), false, true, 0.0);
  CHECK(flow.stage() == fh2::Fh2FlowStage::kRoadTripConvoy);
  CHECK(action.request_car_swap == "TOY_SupraRZ_98");
  CHECK(action.request_starter_commit);
  CHECK(action.committed_starter_index == 1);
  CHECK(action.committed_paint_rgb == paint);
  CHECK(action.request_festival_spawn);
  CHECK(action.request_start_road_trip);
  CHECK(action.request_save_profile);
}

void test_arrived_save_resumes_festival_without_completing_opening() {
  TempDir directory("arrived");
  shift::vfs::VirtualFileSystem vfs;
  fh2::Fh2OpenWorldSession session;
  std::string error;
  CHECK(session.init(vfs, directory.path, &error));
  CHECK(!session.has_loaded_save());
  session.mark_arrived_at_festival();
  session.set_flow_stage(static_cast<uint8_t>(fh2::Fh2FlowStage::kFestivalArrive));
  CHECK(session.save(&error));
  fh2::Fh2SaveState saved;
  CHECK(fh2::load_fh2_state(directory.path, saved, &error));
  CHECK(saved.arrived_at_festival);
  CHECK(!saved.opening_completed);
  CHECK(saved.flow_stage == static_cast<uint8_t>(fh2::Fh2FlowStage::kFestivalArrive));
  fh2::Fh2OpenWorldSession loaded;
  CHECK(loaded.init(vfs, directory.path, &error));
  CHECK(loaded.has_loaded_save());
  CHECK(loaded.has_arrived_at_festival());
  CHECK(!loaded.opening().is_completed());
  fh2::Fh2FlowController flow;
  (void)flow.start(loaded.opening().is_completed(), false, loaded.active_car_media(), true,
                   loaded.has_arrived_at_festival());
  const auto action = finish_loading(flow);
  CHECK(flow.stage() == fh2::Fh2FlowStage::kFestivalArrive);
  CHECK(action.request_arrived_save);
  CHECK(!action.request_coastal_spawn);
}

void test_completed_zero_xp_save_preserves_starter_and_pose() {
  TempDir directory("starter");
  shift::vfs::VirtualFileSystem vfs;
  fh2::Fh2OpenWorldSession session;
  std::string error;
  CHECK(session.init(vfs, directory.path, &error));
  session.mark_arrived_at_festival();
  CHECK(session.select_starter_car(1, false));
  CHECK(session.garage().selected_car() != nullptr);
  if (session.garage().selected_car()) CHECK(session.garage().selected_car()->car_id == 461);
  const std::array<float, 3> paint{0.125f, 0.5f, 0.75f};
  session.set_active_paint_rgb(paint);
  session.set_active_hub("nice");
  session.set_flow_stage(static_cast<uint8_t>(fh2::Fh2FlowStage::kRoadTripConvoy));
  CHECK(!session.has_seen_first_map_discovery());
  session.mark_first_map_discovery_seen();
  fh2::Fh2VehicleInput pose;
  pose.position = {6176.0, 120.0, -6024.0};
  pose.heading_rad = 1.25;
  session.step(0.0, pose);
  CHECK(session.save(&error));
  fh2::Fh2SaveState saved;
  CHECK(fh2::load_fh2_state(directory.path, saved, &error));
  CHECK(saved.opening_completed);
  CHECK(saved.seen_first_map_discovery);
  CHECK(saved.driver_xp == 0);
  CHECK(saved.selected_starter_index == 1);
  CHECK(saved.active_car_media == "TOY_SupraRZ_98");
  CHECK(saved.active_hub == "nice");
  CHECK(saved.active_paint_rgb == paint);
  fh2::Fh2OpenWorldSession loaded;
  CHECK(loaded.init(vfs, directory.path, &error));
  CHECK(loaded.has_loaded_save());
  CHECK(loaded.opening().is_completed());
  CHECK(loaded.has_seen_first_map_discovery());
  CHECK(loaded.opening().selected_starter_index() == 1);
  CHECK(loaded.active_car_media() == "TOY_SupraRZ_98");
  CHECK(loaded.active_paint_rgb() == paint);
  CHECK(loaded.saved_position() == pose.position);
  CHECK(loaded.saved_heading_rad() == pose.heading_rad);
  CHECK(loaded.saved_flow_stage() == static_cast<uint8_t>(fh2::Fh2FlowStage::kRoadTripConvoy));
  CHECK(loaded.export_save_state().active_hub == "nice");
  CHECK(loaded.garage().selected_car() != nullptr);
  if (loaded.garage().selected_car()) CHECK(loaded.garage().selected_car()->car_id == 461);
  fh2::Fh2FlowController flow;
  (void)flow.start(loaded.opening().is_completed(), false, loaded.active_car_media(), true,
                   loaded.has_arrived_at_festival());
  const auto action = finish_loading(flow);
  CHECK(flow.stage() == fh2::Fh2FlowStage::kFreeroamCareer);
  CHECK(!action.request_save_profile);
  CHECK(!action.request_coastal_spawn);
  fh2::Fh2VehicleInput preview;
  preview.position = {0.0, 0.0, 0.0};
  preview.heading_rad = -2.0;
  loaded.step(0.1, preview, false, true);
  CHECK(loaded.saved_position() == pose.position);
  CHECK(loaded.saved_heading_rad() == pose.heading_rad);
  CHECK(loaded.save(&error));
  CHECK(fh2::load_fh2_state(directory.path, saved, &error));
  CHECK(saved.position == pose.position);
  CHECK(saved.heading_rad == pose.heading_rad);
  loaded.step(0.1, preview);
  CHECK(loaded.saved_position() == preview.position);
  CHECK(loaded.saved_heading_rad() == preview.heading_rad);
}

void test_career_save_round_trip() {
  TempDir directory("career");
  const auto vfs = fh2_test::make_canonical_vfs();
  fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, directory.path));
  CHECK(session.select_starter_car(2, false));
  session.set_active_hub("sisteron");
  const std::array<double, 3> position{-4151.878, 73.338, -1740.275};
  fh2::Fh2VehicleInput pose;
  pose.position = position;
  pose.heading_rad = -1.5056;
  session.step(0.0, pose);
  session.set_tod_hour(23.5f);
  session.progression().restore_state(424242, 55000, 35, 2, 7, 6250, 143616, 2, 9467, 3, {{11, 5}}, {11});
  session.bucket_list().set_completed_ids({5, 12});
  auto hubs = session.road_trip().hub_progress();
  CHECK(!hubs.empty());
  if (!hubs.empty()) hubs.front().championships_won = 2;
  fh2::Fh2RoadTripState trip;
  trip.active = true;
  trip.active_hub_index = 0;
  trip.road_trips_completed = 3;
  session.road_trip().restore_state(trip, hubs, {5, 7}, {7});
  auto* car = session.garage().find(session.garage().selected);
  CHECK(car != nullptr);
  if (!car) return;
  car->slots["Transmission"] = 2085003;
  car->livery_file = "designs/set a.txt";
  session.car_tunes()[car->id] = {};
  CHECK(session.save());

  fh2::Fh2OpenWorldSession fresh;
  CHECK(fresh.init(vfs, directory.path));
  const auto saved = fresh.export_save_state();
  CHECK(saved.active_car_media == "BMW_Z4_11");
  CHECK(saved.active_hub == "sisteron");
  CHECK(saved.position == position);
  CHECK(saved.heading_rad == -1.5056 && saved.tod_hour == 23.5f);
  CHECK(saved.credits == 424242 && saved.driver_xp == 55000 && saved.driver_level == 35);
  CHECK(saved.skill_points == 7 && saved.skill_point_progress == 6250 && saved.perks_mask == 143616);
  CHECK(saved.pending_wheelspins == 2 && saved.wheelspin_rng_state == 9467 && saved.wheelspins_spun == 3);
  CHECK(saved.road_trip.active && saved.road_trip.active_hub_index == 0 && saved.road_trip.road_trips_completed == 3);
  CHECK(saved.road_trip.distance_remaining_m == 0.0);  // Empty VFS has no navigation route.
  CHECK(saved.hubs.size() == hubs.size());
  if (!saved.hubs.empty()) CHECK(saved.hubs.front().championships_won == 2);
  CHECK(saved.completed_championships == (std::set<int64_t>{5, 7}));
  CHECK(saved.won_championships == (std::set<int64_t>{7}));
  CHECK(saved.completed_bucket_lists == (std::set<int>{5, 12}));
  CHECK(saved.sponsor_progress == (std::map<int64_t, int>{{11, 5}}));
  CHECK(saved.sponsor_claimed == (std::set<int64_t>{11}));
  CHECK(saved.garage.selected == car->id);
  CHECK(saved.car_tunes.contains(car->id));
  if (const auto* loaded = saved.garage.find(car->id)) {
    CHECK(loaded->slots.contains("Transmission") && loaded->slots.at("Transmission") == 2085003);
    CHECK(loaded->livery_file == "designs/set a.txt");
  } else {
    CHECK(false);
  }
}

void test_showcase_payout_round_trip() {
  TempDir directory("showcase");
  const auto vfs = fh2_test::make_canonical_vfs();
  fh2::Fh2OpenWorldSession session;
  std::string error;
  CHECK(session.init(vfs, directory.path, &error));
  const auto& event = fh2::canonical_fh2_showcases().front();
  session.progression().perks().set_unlocked_mask(0);
  const auto settle = [&event](fh2::Fh2OpenWorldSession& world, bool won) {
    return world.complete_showcase(event.event_id, won, event.reward_cr, event.reward_xp);
  };
  const auto starting_credits = session.progression().credits();
  const auto starting_xp = session.progression().driver_xp();
  const auto starting_cars = session.garage().cars.size();
  CHECK(settle(session, false) == std::make_pair(event.reward_cr / 4, event.reward_xp / 4));
  CHECK(session.garage().cars.size() == starting_cars);
  CHECK(session.save(&error));

  fh2::Fh2OpenWorldSession retry;
  CHECK(retry.init(vfs, directory.path, &error));
  CHECK(retry.has_loaded_save());
  CHECK(retry.showcase_completed(event.event_id));
  CHECK(retry.export_save_state().won_showcases.empty());
  CHECK(settle(retry, false) == std::make_pair(int64_t{0}, 0));
  CHECK(settle(retry, true) ==
        std::make_pair(event.reward_cr - event.reward_cr / 4, event.reward_xp - event.reward_xp / 4));
  CHECK(retry.progression().credits() == starting_credits + event.reward_cr);
  CHECK(retry.progression().driver_xp() == starting_xp + event.reward_xp);
  CHECK(retry.garage().cars.size() == starting_cars + 1);
  if (!retry.garage().cars.empty())
    CHECK(retry.garage().cars.back().car_id == event.reward_car_id && retry.garage().cars.back().is_prize);
  CHECK(retry.save(&error));

  fh2::Fh2OpenWorldSession replay;
  CHECK(replay.init(vfs, directory.path, &error));
  CHECK(replay.has_loaded_save());
  CHECK(error.empty());
  const auto saved = replay.export_save_state();
  CHECK(saved.completed_showcases == std::set<int>{event.event_id});
  CHECK(saved.won_showcases == std::set<int>{event.event_id});
  CHECK(settle(replay, true) == std::make_pair(int64_t{0}, 0));
  CHECK(settle(replay, false) == std::make_pair(int64_t{0}, 0));
  CHECK(replay.progression().credits() == saved.credits && saved.credits == starting_credits + event.reward_cr);
  CHECK(replay.progression().driver_xp() == saved.driver_xp && saved.driver_xp == starting_xp + event.reward_xp);
  CHECK(replay.garage().cars.size() == starting_cars + 1);
}

void test_showcase_unlock_progression() {
  const auto vfs = fh2_test::make_canonical_vfs();
  fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, {}));
  CHECK(!session.showcase_unlocked(561));
  session.opening().mark_completed();
  CHECK(session.showcase_unlocked(561));
  CHECK(!session.showcase_unlocked(544));
  CHECK(!session.showcase_unlocked(92));

  const auto hub = session.road_trip().hub_progress().front().hub_id;
  for (int event = 1; event <= 4; ++event) {
    fh2::Fh2ChampionshipOutcome result{};
    result.finished = result.won = true;
    result.championship_id = event;
    result.hub_id = hub;
    session.road_trip().record_championship_result(result);
  }
  CHECK(session.showcase_unlocked(544));
  CHECK(!session.showcase_unlocked(92));
  auto state = session.export_save_state();
  state.road_trip.road_trips_completed = 5;
  session.road_trip().restore_state(state.road_trip, state.hubs, state.completed_championships,
                                    state.won_championships);
  CHECK(session.showcase_unlocked(92));
  CHECK(!session.showcase_unlocked(210));
}

void test_legacy_saves_without_showcases() {
  TempDir directory("no_showcases");
  const auto paths = fh2::resolve_fh2_save_paths(directory.path);
  CHECK(fs::create_directories(paths.default_save_dir));
  shift::vfs::VirtualFileSystem vfs;
  for (const auto& text :
       {std::string("shift-fh2-save 1\ncredits 42000\n"), fh2::serialize_fh2_save(fh2::Fh2SaveState{})}) {
    CHECK(text.find("showcases_") == std::string::npos);
    std::ofstream(paths.default_save_dir / "fh2_save.txt", std::ios::binary) << text;
    std::string error;
    fh2::Fh2OpenWorldSession loaded;
    CHECK(loaded.init(vfs, directory.path, &error));
    CHECK(error.empty() && loaded.has_loaded_save());
    const auto saved = loaded.export_save_state();
    CHECK(saved.completed_showcases.empty());
    CHECK(saved.won_showcases.empty());
  }
}

void test_destination_results_round_trip() {
  TempDir directory("destination_results");
  shift::vfs::VirtualFileSystem vfs;
  fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, directory.path));
  auto& results = session.championship().destination_results();
  CHECK(results.record(7, 45, 8));
  CHECK(results.record(7, 46, 3));
  CHECK(results.record(8, 45, 1));
  session.championship().cancel();
  CHECK(session.save());
  fh2::Fh2OpenWorldSession resumed;
  CHECK(resumed.init(vfs, directory.path) && resumed.has_loaded_save());
  auto& progress = resumed.championship().destination_results();
  CHECK(progress.best(7, 45) == 8 && progress.podiums(7) == 1);
  CHECK(progress.best(8, 45) == 1 && progress.podiums(8) == 1);
  CHECK(!progress.record(7, 46, 8));
  CHECK(progress.record(7, 46, 2));
  CHECK(!progress.record(7, 46, 2));
  CHECK(resumed.save());
  fh2::Fh2SaveState saved;
  CHECK(fh2::load_fh2_state(directory.path, saved));
  CHECK(saved.destination_results.best(7, 46) == 2 && saved.destination_results.podiums(7) == 1);
  CHECK(saved.completed_championships.empty() && saved.won_championships.empty());
}

void test_malformed_save_leaves_output_intact() {
  fh2::Fh2SaveState state;
  state.credits = 12345;
  const auto original_position = state.position;
  for (const char* field : {"position 1 2", "position nan 1 2", "credits 12oops", "credits -1", "skill_points 3",
                            "wheelspins 2 4", "road_trip 1 0", "championships_done 1 bad", "destination_result 1 2",
                            "destination_result 1 2 0", "destination_result 0 2 1", "destination_result 1 -1 1",
                            "destination_result 1 2 1 extra", "destination_result 1 2 3\ndestination_result 1 2 1",
                            "bonus_boards 18446744073709551615 00", "road_discovery 32 zz000000"}) {
    std::string error;
    CHECK(!fh2::parse_fh2_save(std::string("shift-fh2-save 1\ncredits 20\n") + field + "\n", state, &error));
    CHECK(!error.empty());
    CHECK(state.credits == 12345 && state.position == original_position);
  }
  std::string text = fh2::serialize_fh2_save(state);
  text.pop_back();
  CHECK(!fh2::parse_fh2_save(text, state));
  CHECK(state.credits == 12345);
}

void test_legacy_garage_sidecar() {
  TempDir directory("legacy");
  const auto paths = fh2::resolve_fh2_save_paths(directory.path);
  CHECK(fs::create_directories(paths.default_save_dir));
  std::ofstream(paths.default_save_dir / "fh2_save.txt")
      << "shift-fh2-save 1\ncar AUD_R8Plus_13\nopening_completed 1\nactive_hub \"sisteron\"\n"
         "credits 510551\nchampionships_done 5 92\nbonus_boards 9 ff01\n";
  std::ofstream(paths.default_save_dir / "garage.txt")
      << "shift-garage 2\nlast 1\nselected 1\ncar 1 2010 0.9319 5 0 0 Transmission=2085003\nflags 1 prize=1\n";
  fh2::Fh2SaveState state;
  CHECK(fh2::load_fh2_state(directory.path, state));
  CHECK(state.active_car_media == "AUD_R8Plus_13" && state.garage.selected == 1);
  CHECK(state.garage.cars.size() == 1);
  CHECK(state.bonus_boards_smashed.size() == 9);
  std::ofstream(paths.default_save_dir / "garage.txt") << "invalid garage";
  state.credits = 99;
  CHECK(!fh2::load_fh2_state(directory.path, state));
  CHECK(state.credits == 99);
}

void test_legacy_opening_completion_inference() {
  fh2::Fh2SaveState state;
  CHECK(fh2::parse_fh2_save("shift-fh2-save 1\ncar LAM_Huracan_15\ndriver_xp 0\n", state));
  CHECK(!state.opening_completed);
  CHECK(!state.seen_first_map_discovery);
  CHECK(fh2::parse_fh2_save("shift-fh2-save 1\ncar LAM_Huracan_15\ndriver_xp 1\n", state));
  CHECK(state.opening_completed);
  state.opening_completed = false;
  state.active_car_media = "TOY_SupraRZ_98";
  std::string text = fh2::serialize_fh2_save(state);
  CHECK(fh2::parse_fh2_save(text, state));
  CHECK(!state.opening_completed);
  const size_t field = text.find("opening_completed ");
  CHECK(field != std::string::npos);
  if (field != std::string::npos) text.erase(field, text.find('\n', field) - field + 1);
  CHECK(fh2::parse_fh2_save(text, state));
  CHECK(state.opening_completed);
}

}  // namespace

int main() {
  test_spatial_festival_arrival();
  test_festival_requires_two_start_presses();
  test_two_step_starter_picker();
  test_arrived_save_resumes_festival_without_completing_opening();
  test_completed_zero_xp_save_preserves_starter_and_pose();
  test_legacy_opening_completion_inference();
  test_career_save_round_trip();
  test_destination_results_round_trip();
  test_showcase_payout_round_trip();
  test_showcase_unlock_progression();
  test_legacy_saves_without_showcases();
  test_malformed_save_leaves_output_intact();
  test_legacy_garage_sidecar();
  if (g_failures != 0) return 1;
  std::cout << "fh2_slice2_save_flow_tests: all assertions passed.\n";
  return 0;
}
