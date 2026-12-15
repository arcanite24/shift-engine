// Unit tests for FH2 Slice 6 (Live Freeroam Activities & Rewind):
// - MultiCarRewindBuffer step_seq / post-resume settle anti-handbrake window
// - FH2 Rewind audio filter (mode 0 no-op, mode 1 scrub duck, mode 2 paused freeze) & stingers
// - Speed Zone road-path corridor refinement (refine_speed_zone_paths) & one-shot rewind cancel
// - Bonus Board swept-OBB physical smash, 20 kg break impulse, and save/reload continuity
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>

#include "audio/fmod_session_engine.h"
#include "drive/vehicle.h"
#include "fh2_test_fixtures.h"
#include "freeroam/board_smash.h"
#include "freeroam/road_discovery.h"
#include "freeroam/speed_zones.h"
#include "games/fh2/fh2_save.h"
#include "games/fh2/fh2_session.h"
#include "runtime/replay_rewind.h"
#include "shift/vfs/vfs.h"
#include "traffic/gps.h"
#include "traffic/nav.h"

namespace {

int g_failures = 0;

#define CHECK(expr)                                                        \
  do {                                                                     \
    if (!(expr)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

namespace fs = std::filesystem;

double compute_rms(const std::vector<float>& stereo) {
  if (stereo.empty()) return 0.0;
  double sum = 0.0;
  for (float s : stereo) {
    if (!std::isfinite(s)) return -1.0;
    sum += double(s) * double(s);
  }
  return std::sqrt(sum / double(stereo.size()));
}

void test_rewind_buffer_step_seq_and_settle() {
  carview::MultiCarRewindBuffer buf(300);
  const drive::FlatGround flat;
  drive::Vehicle v(drive::CarParams{});
  v.reset({0.0, 0.2, 0.0}, 0.0);

  std::vector<drive::ConsumablesState> cons(1);
  std::vector<drive::PitStopController> pits(1);
  for (int i = 0; i <= 140; ++i) {
    const double t = double(i) * 0.05;  // 0..7.0 s @ 20 Hz
    v.step({0.0, 0.6, 0.0, false}, flat);
    std::vector<drive::Vehicle> vs{v};
    buf.record(t, vs, cons, pits);
  }
  CHECK(buf.can_rewind());
  CHECK(buf.rewind_step_seq() == 0u);
  CHECK(!buf.is_settling());

  CHECK(buf.begin_rewind_step(3.0, 0.5));
  CHECK(buf.rewind_step_seq() == 1u);
  CHECK(buf.rewind_flow_state() == carview::RewindFlowState::kRewindingStep);
  for (int i = 0; i < 40; ++i) (void)buf.step_rewind_flow(0.02);
  CHECK(buf.rewind_flow_state() == carview::RewindFlowState::kPausedPreview);

  // Second Y tap steps back further and bumps rewind_step_seq so TapeStart cue replays.
  CHECK(buf.begin_rewind_step(3.0, 0.5));
  CHECK(buf.rewind_step_seq() == 2u);
  for (int i = 0; i < 40; ++i) (void)buf.step_rewind_flow(0.02);
  CHECK(buf.rewind_flow_state() == carview::RewindFlowState::kPausedPreview);

  std::vector<drive::Vehicle> resumed;
  double out_t = 0.0;
  CHECK(buf.confirm_resume(resumed, cons, pits, out_t));
  CHECK(!buf.is_rewinding_or_preview());
  CHECK(buf.is_settling());
  buf.tick_settle(0.20);
  CHECK(buf.is_settling());
  buf.tick_settle(0.20);
  CHECK(!buf.is_settling());

  // Cancel path also activates post-rewind settle cleanly.
  CHECK(buf.begin_rewind_step(2.0, 0.2));
  CHECK(buf.cancel_rewind());
  CHECK(buf.is_settling());
}

void check_vehicle_state(const drive::Vehicle& actual, const drive::Vehicle& expected) {
  const auto a = actual.pose();
  const auto e = expected.pose();
  CHECK(a.pos.x == e.pos.x && a.pos.y == e.pos.y && a.pos.z == e.pos.z);
  CHECK(a.vel.x == e.vel.x && a.vel.y == e.vel.y && a.vel.z == e.vel.z);
  CHECK(a.ang.x == e.ang.x && a.ang.y == e.ang.y && a.ang.z == e.ang.z);
  CHECK(a.rot.x == e.rot.x && a.rot.y == e.rot.y && a.rot.z == e.rot.z && a.rot.w == e.rot.w);
  CHECK(actual.time() == expected.time());
  CHECK(actual.gear() == expected.gear());
  CHECK(actual.rpm() == expected.rpm());
  CHECK(actual.applied_throttle() == expected.applied_throttle());
  CHECK(actual.shaped_input().steer == expected.shaped_input().steer);
  CHECK(actual.shaped_input().throttle == expected.shaped_input().throttle);
  CHECK(actual.shaped_input().brake == expected.shaped_input().brake);
  for (size_t i = 0; i < a.wheels.size(); ++i) {
    CHECK(a.wheels[i].steer == e.wheels[i].steer);
    CHECK(a.wheels[i].omega == e.wheels[i].omega);
  }
}

void test_rewind_empty_single_frame_and_reset() {
  carview::MultiCarRewindBuffer buf;
  std::vector<drive::Vehicle> cars{drive::Vehicle(drive::CarParams{})};
  cars.front().launch({12.0, 1.0, 7.0}, 0.7, 30.0);
  const auto live = cars.front();
  std::vector<drive::ConsumablesState> cons(1);
  std::vector<drive::PitStopController> pits(1);
  double out_time = 8.0;

  for (int frames = 0; frames <= 1; ++frames) {
    CHECK(buf.frame_count() == static_cast<size_t>(frames));
    CHECK(!buf.can_rewind());
    CHECK(!buf.begin_rewind());
    CHECK(!buf.begin_rewind_step());
    CHECK(!buf.step_rewind_flow(1.0, &cars, &cons, &pits));
    CHECK(!buf.confirm_resume(cars, cons, pits, out_time));
    buf.resume_from_rewind(cars, cons, pits, out_time);
    buf.cancel_rewind(cars, cons, pits, out_time);
    CHECK(!buf.is_rewinding_or_preview() && !buf.is_settling());
    CHECK(out_time == 8.0 && cars.size() == 1);
    check_vehicle_state(cars.front(), live);
    if (frames == 0) CHECK(buf.record(0.0, cars, cons, pits));
  }

  CHECK(buf.record(0.25, cars, cons, pits));
  CHECK(buf.begin_rewind_step());
  buf.reset();
  CHECK(!buf.is_rewinding_or_preview());
  CHECK(!buf.cancel_rewind());
  CHECK(!buf.begin_rewind_step());
}

drive::CarParams make_rewind_test_car() {
  drive::CarParams params{};
  params.wheel_centres = {{{-0.8, 0.35, 1.35}, {0.8, 0.35, 1.35}, {-0.8, 0.35, -1.35}, {0.8, 0.35, -1.35}}};
  params.tyre_radius = {0.35, 0.35, 0.35, 0.35};
  return params;
}

void test_rewind_cancel_and_resume_vehicle_fidelity() {
  carview::MultiCarRewindBuffer buf(4);
  const drive::FlatGround flat;
  std::vector<drive::Vehicle> cars(2, drive::Vehicle(make_rewind_test_car()));
  std::vector<drive::ConsumablesState> cons(2);
  std::vector<drive::PitStopController> pits(2);
  const drive::Input input{0.3, 0.7, 0.1, false};
  for (size_t i = 0; i < cars.size(); ++i) {
    cars[i].launch({4.0 * double(i), 0.4, 2.0}, 0.2, 20.0 + 8.0 * double(i));
    cars[i].set_velocity({2.0, -0.1, 20.0 + 8.0 * double(i)}, {0.1, 0.3, -0.2});
    cars[i].step(input, flat);
  }
  CHECK(buf.record(0.0, cars, cons, pits));
  for (auto& car : cars) car.step(input, flat);
  CHECK(buf.record(0.25, cars, cons, pits));
  auto anchor = cars;
  for (auto& car : cars) car.step({}, flat);
  CHECK(buf.record(0.5, cars, cons, pits));
  for (auto& car : cars) car.step({-0.4, 0.2, 0.4, false}, flat);
  cars.front().set_velocity({3.0, -0.5, 26.0}, {-0.2, 0.7, 0.4});
  cons.front().fuel_liters = 17.0;
  CHECK(!buf.record(0.515625, cars, cons, pits));
  const auto live = cars;

  CHECK(buf.begin_rewind_step(0.265625, 0.5));
  CHECK(buf.current_scrub_time_s() == 0.515625);
  CHECK(buf.step_rewind_flow(0.5, &cars, &cons, &pits));
  CHECK(cars.front().position().z != live.front().position().z);
  double time = -1.0;
  buf.cancel_rewind(cars, cons, pits, time);
  CHECK(time == 0.515625 && cons.front().fuel_liters == 17.0);
  CHECK(buf.frame_count() == 3);
  for (size_t i = 0; i < cars.size(); ++i) check_vehicle_state(cars[i], live[i]);

  CHECK(buf.begin_rewind_step(0.265625, 0.5));
  CHECK(buf.step_rewind_flow(0.5));
  CHECK(buf.confirm_resume(cars, cons, pits, time));
  CHECK(time == 0.25 && buf.newest_time_s() == time && buf.frame_count() == 2);
  for (size_t i = 0; i < cars.size(); ++i) {
    check_vehicle_state(cars[i], anchor[i]);
    cars[i].step(input, flat);
    anchor[i].step(input, flat);
    check_vehicle_state(cars[i], anchor[i]);
  }

  CHECK(buf.record(0.375, cars, cons, pits));
  CHECK(buf.begin_rewind_step(0.125, 0.5));
  CHECK(buf.current_scrub_time_s() == 0.375);
  CHECK(buf.step_rewind_flow(0.5));
  CHECK(buf.current_scrub_time_s() == 0.25);
  CHECK(buf.begin_rewind_step(0.25, 0.5));
  CHECK(buf.step_rewind_flow(0.5));
  CHECK(buf.current_scrub_time_s() == 0.0);
  CHECK(!buf.begin_rewind_step(0.125, 0.5));
}

void test_rewind_restores_checkpoint_tracking() {
  carview::MultiCarRewindBuffer buf;
  race::AiLineFile line;
  for (int i = 0; i < 100; ++i) {
    line.points.push_back({0.0f, 0.0f, float(i) * 10.0f, 14.0f, 0.0f, 0.0f, 0.0f});
  }
  const race::OwtRacingLineProvider provider(line);
  race::RaceRulesConfig rules{};
  rules.mode = race::RaceModeKind::kPointToPoint;
  race::RaceDirector director;
  director.configure(provider, rules, 1);
  director.set_checkpoint_gates({
      {0, 0.0, 0.0, 200.0, 0.0, 1.0, 14.0, false},
      {1, 0.0, 0.0, 600.0, 0.0, 1.0, 14.0, true},
  });
  std::vector<drive::Vehicle> cars{drive::Vehicle(drive::CarParams{})};
  std::vector<drive::ConsumablesState> cons(1);
  std::vector<drive::PitStopController> pits(1);
  auto move = [&](double time, double x, double z, double dt) {
    cars.front().place({x, 0.0, z}, 0.0);
    const drive::Vehicle* field[] = {&cars.front()};
    director.step(field, dt);
    carview::RewindWorldFrame::SessionState session;
    session.race_state = director.capture_snapshot();
    CHECK(buf.record(time, cars, cons, pits, {}, std::move(session)));
  };
  buf.set_resume_handler(
      [&director](const carview::RewindWorldFrame& frame) { director.restore_snapshot(frame.session.race_state); });
  move(0.0, 30.0, 150.0, 0.1);
  move(0.25, 30.0, 240.0, 0.1);
  move(0.5, 30.0, 290.0, race::RaceDirector::kMissedCheckpointResetDelayS + 1.0);
  CHECK(director.needs_checkpoint_reset(0));
  CHECK(buf.begin_rewind_step(0.5, 0.5));
  const double infinity = std::numeric_limits<double>::infinity();
  for (double dt : {std::numeric_limits<double>::quiet_NaN(), infinity, -infinity, -1.0}) {
    CHECK(buf.step_rewind_flow(dt));
    CHECK(buf.current_scrub_time_s() == 0.5 && buf.step_anim_progress_01() == 0.0f);
  }
  CHECK(buf.step_rewind_flow(std::numeric_limits<double>::max()));
  CHECK(buf.rewind_flow_state() == carview::RewindFlowState::kPausedPreview);
  CHECK(buf.step_anim_progress_01() == 1.0f && buf.current_scrub_time_s() == 0.0);

  double time = -1.0;
  buf.cancel_rewind(cars, cons, pits, time);
  CHECK(time == 0.5 && director.needs_checkpoint_reset(0));
  CHECK(buf.begin_rewind_step(0.5, 0.5));
  CHECK(buf.step_rewind_flow(0.5));
  CHECK(buf.confirm_resume(cars, cons, pits, time));
  CHECK(time == 0.0 && !director.racer(0)->missed_checkpoint && !director.needs_checkpoint_reset(0));
  CHECK(director.racer(0)->missed_checkpoint_timer_s == 0.0);
  CHECK(director.racer(0)->next_checkpoint_index == 0);
  CHECK(director.race_clock_s() == 0.1);
  move(0.25, 0.0, 210.0, 0.1);
  CHECK(director.racer(0)->next_checkpoint_index == 1 && !director.racer(0)->missed_checkpoint);
  move(0.5, 0.0, 620.0, 0.1);
  CHECK(director.racer(0)->finished && director.racer(0)->lap_times_s.size() == 1);
  CHECK(buf.begin_rewind_step(0.25, 0.5));
  CHECK(buf.step_rewind_flow(0.5));
  CHECK(buf.confirm_resume(cars, cons, pits, time));
  CHECK(time == 0.25 && !director.racer(0)->finished && director.finish_order().empty());
  CHECK(director.racer(0)->lap_times_s.empty() && director.phase() == race::RacePhase::kRacing);
}

void test_fh2_rewind_and_activity_audio_stingers() {
  using namespace audio;
  FmodSessionEngine eng;

  // 1. All activity cues route to real SfxEngine UiCues (zero synthetic oscillators).
  audio::UiCue cue = audio::UiCue::kAccept;
  CHECK(freeroam_stinger_to_ui_cue(FreeroamStinger::kRewindTapeStart, cue) && cue == audio::UiCue::kRewindTapeStart);
  CHECK(freeroam_stinger_to_ui_cue(FreeroamStinger::kSpeedZoneEnter, cue) && cue == audio::UiCue::kSpeedCamera);
  CHECK(freeroam_stinger_to_ui_cue(FreeroamStinger::kH2hStart, cue) && cue == audio::UiCue::kH2hGo);
  CHECK(freeroam_stinger_to_ui_cue(FreeroamStinger::kH2hVictory, cue) && cue == audio::UiCue::kRaceFinish);
  CHECK(freeroam_stinger_to_ui_cue(FreeroamStinger::kH2hDefeat, cue) && cue == audio::UiCue::kH2hLoss);

  // 2. Real SnapshotMatrix + GlobalDSPConfig Rewind mode transitions cleanly without synthetic hiss.
  eng.set_snapshot_mode(AudioSnapshotMode::kRewind);
  eng.set_rewinding(true);
  CHECK(eng.snapshot_mode() == AudioSnapshotMode::kRewind);
  CHECK(audio_snapshot_ambient_static_gain(AudioSnapshotMode::kRewind) == 0.0f);
  CHECK(std::fabs(audio_snapshot_game_music_gain(AudioSnapshotMode::kRewind) - 0.20f) < 1e-4f);
  eng.trigger_freeroam_stinger(FreeroamStinger::kRewindTapeStart);
  CHECK(eng.ui_trigger_count() == 1u && eng.last_ui_cue() == audio::UiCue::kRewindTapeStart);

  // 3. Inactive engine renders exact silence (zero synthetic noise floor).
  std::vector<float> buf(4800u * 2u, 1.0f);
  eng.render_stereo_block(buf.data(), 4800u);
  CHECK(compute_rms(buf) == 0.0);

  // 4. Returning to FreeRoam restores ambience & music snapshot multipliers.
  eng.set_rewinding(false);
  eng.set_snapshot_mode(AudioSnapshotMode::kFreeRoam);
  CHECK(eng.snapshot_mode() == AudioSnapshotMode::kFreeRoam);
  CHECK(audio_snapshot_ambient_static_gain(AudioSnapshotMode::kFreeRoam) == 1.0f);
  CHECK(audio_snapshot_game_music_gain(AudioSnapshotMode::kFreeRoam) == 1.0f);
}

void test_speed_zone_path_and_average() {
  // Build an L-shaped road network: (0,0) -> (200,0) -> (200,200) (400 m road vs 282.8 m chord).
  traffic::NavMap nav{};
  for (int i = 0; i <= 4; ++i) {
    traffic::NavNode n{};
    n.id = static_cast<uint32_t>(nav.nodes.size() + 1u);
    n.x = float(i) * 50.0f;
    n.y = 0.0f;
    n.z = 0.0f;
    nav.nodes.push_back(n);
  }
  for (int i = 1; i <= 4; ++i) {
    traffic::NavNode n{};
    n.id = static_cast<uint32_t>(nav.nodes.size() + 1u);
    n.x = 200.0f;
    n.y = 0.0f;
    n.z = float(i) * 50.0f;
    nav.nodes.push_back(n);
  }
  nav.keys.push_back("road_type");
  nav.values.push_back("a");
  nav.tags.push_back(traffic::NavTag{0u, 0u});
  traffic::NavWay way{};
  way.node_first = 0u;
  way.node_count = static_cast<uint32_t>(nav.nodes.size());
  way.tag_first = 0u;
  way.tag_count = 1u;
  for (uint32_t i = 0; i < way.node_count; ++i) nav.way_nodes.push_back(i);
  nav.ways.push_back(way);
  traffic::GpsSolver solver;
  solver.build(nav);
  CHECK(solver.ready());

  freeroam::SpeedActivitiesData sdata{};
  freeroam::SpeedZoneDef z{};
  z.id = "speedcamerazone_004";
  z.display_name = "Sisteron Speed Zone";
  z.gate1.center = {0.0, 0.0, 0.0};
  z.gate1.left = {0.0, 0.0, -8.0};
  z.gate1.right = {0.0, 0.0, 8.0};
  z.gate1.width = 16.0;
  z.gate2.center = {200.0, 0.0, 200.0};
  z.gate2.left = {192.0, 0.0, 200.0};
  z.gate2.right = {208.0, 0.0, 200.0};
  z.gate2.width = 16.0;
  z.midpoint = {100.0, 0.0, 100.0};
  z.corridor_distance_m = std::hypot(200.0, 200.0);
  sdata.zones.push_back(z);

  freeroam::refine_speed_zone_paths(sdata, solver);
  CHECK(sdata.zones[0].corridor_distance_m > 380.0);
  CHECK(sdata.zones[0].has_inward_dirs);

  freeroam::SpeedActivityTracker tracker(sdata);
  const auto entry = tracker.step(1.0, 1.0, -5, 0, 15, 0, 20.0, 0.0);
  CHECK(entry.size() == 1 && entry.front().kind == freeroam::SpeedActivityEvent::kZoneEntered);
  CHECK(std::fabs(tracker.hud(1.0).zone_elapsed_s - 0.75) < 1e-6);
  CHECK(tracker.step(9.25, 10.25, 15, 0, 200, 0, 20.0, 0.0).empty());
  CHECK(tracker.step(9.5, 19.75, 200, 0, 200, 190, 20.0, 0.0).empty());
  const auto finish = tracker.step(2.0, 21.75, 200, 190, 200, 230, 20.0, 0.0);
  CHECK(finish.size() == 1 && finish.front().kind == freeroam::SpeedActivityEvent::kZoneCompleted);
  const double expected_mph = sdata.zones[0].corridor_distance_m / 20.0 * 2.23693629;
  CHECK(finish.size() == 1 && finish.front().is_new_pb && std::fabs(finish.front().speed_mph - expected_mph) < 0.001);
  const double pb = tracker.best_zone_mph(z.id);

  CHECK(tracker.step(1.0, 31.0, -5, 0, 15, 0, 20.0, 0.0).size() == 1);
  tracker.cancel_active();
  CHECK(tracker.step(2.0, 33.0, 200, 190, 200, 230, 20.0, 0.0).empty());
  CHECK(tracker.best_zone_mph(z.id) == pb);

  freeroam::RoadDiscovery discovery;
  CHECK(discovery.build(nav));
  discovery.rebase_after_teleport(0, 0);
  CHECK(discovery.update(0.1, 0, 28.0, 0.0).empty() && discovery.visited_node_count() == 0u);
  (void)discovery.update(2.0, 0, 28.0, 0.0);
  CHECK(discovery.is_node_discovered(0));
}

void test_fh2_rewind_cancel_and_board_save() {
  // Verify Fh2OpenWorldSession::cancel_active_speed_zone() is one-shot and clears HUD immediately.
  const fs::path tmp = fs::temp_directory_path() / "shift_fh2_slice6_test";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp, ec);

  const auto vfs = fh2_test::make_canonical_vfs();
  shift::games::fh2::Fh2OpenWorldSession sess;
  CHECK(sess.init(vfs, tmp, nullptr));
  CHECK(!sess.cancel_active_speed_zone());

  // Cross fallback zone 1's gate1 moving +Z at 25 m/s to enter speed zone.
  const auto& zones = sess.catalog().speed_activities.zones;
  CHECK(!zones.empty());
  const auto& g1 = zones.front().gate1.center;
  shift::games::fh2::Fh2VehicleInput vin{};
  vin.position = {g1[0], g1[1], g1[2] - 4.0};
  vin.heading_rad = 0.0;
  vin.speed_mps = 25.0;
  sess.step(0.05, vin);
  vin.position = {g1[0], g1[1], g1[2] + 4.0};
  sess.step(0.32, vin);
  CHECK(sess.hud_summary().speed_zone_active);
  CHECK(sess.cancel_active_speed_zone());
  CHECK(!sess.hud_summary().speed_zone_active);
  CHECK(!sess.cancel_active_speed_zone());

  // Smash board 0 via swept-OBB hit and verify save/reload persistence.
  const auto& b0 = sess.collectibles().boards().front();
  const int before_smashed = sess.collectibles().boards_smashed();
  vin.position = {b0.position[0], b0.position[1], b0.position[2] - 1.5};
  vin.speed_mps = 18.0;
  sess.step(0.05, vin);
  vin.position = {b0.position[0], b0.position[1], b0.position[2] + 1.5};
  sess.step(0.16, vin);
  CHECK(sess.collectibles().boards_smashed() == before_smashed + 1);
  const auto imp = freeroam::compute_board_break_impulse({0.0, 0.0, 18.0}, 1500.0);
  CHECK(imp[2] < -10.0);

  using namespace shift::games::fh2;
  const auto& boards = sess.collectibles().boards();
  const auto discount_board = std::find_if(boards.begin(), boards.end(), [&](const auto& board) {
    return board.kind == Fh2BonusBoardKind::kFastTravel && !sess.collectibles().is_board_smashed(board.id);
  });
  CHECK(discount_board != boards.end());
  const auto cost_before = sess.fast_travel_cost_cr();
  if (discount_board != boards.end()) {
    CHECK(sess.collectibles().smash_board(discount_board->id));
    CHECK(sess.fast_travel_cost_cr() < cost_before);
  }

  Fh2BucketListDef challenge;
  challenge.id = 1;
  challenge.target_value = 40.0;
  sess.bucket_list().init({challenge});
  CHECK(sess.start_bucket_list(challenge.id));
  vin.speed_mps = 25.0;
  sess.step(0.1, vin);
  CHECK(sess.bucket_list().is_completed(challenge.id));
  const int smashed_count = sess.collectibles().boards_smashed();
  CHECK(sess.save(nullptr));

  shift::games::fh2::Fh2OpenWorldSession reloaded;
  CHECK(reloaded.init(vfs, tmp, nullptr));
  CHECK(reloaded.collectibles().boards_smashed() == smashed_count);
  CHECK(reloaded.fast_travel_cost_cr() == sess.fast_travel_cost_cr());
  CHECK(reloaded.bucket_list().is_completed(challenge.id));
  CHECK(!reloaded.collectibles().smash_board(b0.id));
  fs::remove_all(tmp, ec);
}

}  // namespace

int main() {
  test_rewind_buffer_step_seq_and_settle();
  test_rewind_empty_single_frame_and_reset();
  test_rewind_cancel_and_resume_vehicle_fidelity();
  test_rewind_restores_checkpoint_tracking();
  test_fh2_rewind_and_activity_audio_stingers();
  test_speed_zone_path_and_average();
  test_fh2_rewind_cancel_and_board_save();
  std::printf("fh2_slice6_activities_rewind_tests: %d failure(s)\n", g_failures);
  return g_failures ? 1 : 0;
}
