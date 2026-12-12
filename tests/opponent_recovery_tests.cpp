#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <string_view>

#include "race/race_director.h"
#include "race/route_grid_builder.h"

namespace {

int failures = 0;
void expect(bool condition, const char* what) {
  if (condition) return;
  std::fprintf(stderr, "Failed: %s\n", what);
  ++failures;
}

void test_route_displacement() {
  std::vector<uint8_t> bytes;
  auto word = [&](uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) bytes.push_back(uint8_t(value >> shift));
  };
  constexpr uint32_t magic = 0x4f57544d;
  for (auto v : {magic, 2u, 0u, 0u, 1u, 0u, 0u, 0u}) word(v);
  for (auto v : {0u, 0u, 0u, 0u, 48u, 0u, 1u, 0xcafefeedu}) word(v);
  for (int i = 0; i < 48; ++i) {
    const float lane = i % 2 ? -0.5f : 0.5f;
    for (float f : {0.f, 0.f, float(i * 2), 0.f, -5.f, 0.f, 0.f, 0.f, lane, -lane, 0.6f, 0.f})
      word(std::bit_cast<uint32_t>(f));
  }
  for (auto v : {magic, 2u, 0u, 0u}) word(v);
  race::AiLineFile line;
  expect(race::parse_owt(bytes, line, nullptr), "version 2 route with a segment table");
  if (line.points.size() != 48) return;
  expect(std::abs(line.points[10].race_x() + 3) < 1e-5 && std::abs(line.points[11].race_x() + 3) < 1e-5,
         "lane changes do not flip the racing line");
  race::AiDriverProfile profile{};
  profile.hold_grid_lane = true;
  profile.preferred_lane = -0.4;
  const race::OwtRacingLineProvider provider(line);
  race::UnifiedSplineAiBrain brain(provider, profile);
  drive::Vehicle car(drive::CarParams{});
  car.launch({-3, 0, 40}, 0, 15);
  const std::array<const drive::Vehicle*, 1> field{&car};
  const auto input = brain.compute_input(0, car, field, nullptr, nullptr, drive::Vehicle::kStep);
  expect(std::abs(input.steer) < 1e-4 && input.brake == 0, "follow the clear racing line beyond the grid");
}

race::RaceRulesConfig recovery_rules() {
  race::RaceRulesConfig config{};
  config.mode = race::RaceModeKind::kPointToPoint;
  auto& rules = config.ai_reset.emplace();
  rules.fell_low = -15;
  rules.falling_speed = 10;
  rules.slow_speed = 2;
  rules.slow_time = 3;
  rules.stuck_distance_m = 2;
  rules.stuck_distance_time = 8;
  rules.cancel_moved_m = 20;
  rules.upside_down_up_y = 0.3;
  rules.upside_down_speed = 2;
  rules.upside_down_time = 2;
  return config;
}

void test_direction() {
  race::AiLineFile line;
  for (int i = 0; i < 100; ++i) line.points.push_back({0, 0, float(i * 5)});
  race::OwtRacingLineProvider road(std::move(line));
  race::RaceDirector director;
  drive::Vehicle player(drive::CarParams{});
  const std::array<const drive::Vehicle*, 1> cars{&player};
  auto rules = recovery_rules();
  rules.wrong_way = race::WrongWayRules{4.4704, 2};
  director.configure(road, rules, 1);
  director.start_countdown(0);
  const auto warning = [&](double dt) {
    director.step(cars, dt);
    return director.racer(0)->wrong_way;
  };
  player.place({0, 0, 100}, 0);
  player.set_velocity({0, 0, -10}, {});
  expect(!warning(0.1), "reversing with forward heading");
  player.place({0, 0, 100}, 3.141592653589793);
  player.set_velocity({0, 0, 10}, {});
  expect(!warning(0.1), "backing along route");
  player.set_velocity({0, 0, -4.4704}, {});
  expect(!warning(0.1), "speed threshold is exclusive");
  player.set_velocity({0, 0, -5}, {});
  expect(warning(0.1), "heading and movement against route");
  auto snapshot = director.capture_snapshot();
  player.set_velocity({}, {});
  expect(warning(1.75) && !warning(0.25), "warning clears after sustained correction");
  director.restore_snapshot(snapshot);
  expect(warning(0.5), "rewind restores warning");
  director.clear_missed_checkpoint(0);
  expect(!warning(0.1), "reset clears warning");
  auto& reset = rules.player_reset.emplace();
  reset.missed_checkpoint_time = 2;
  reset.off_track_m0 = 40;
  reset.off_track_m1 = 100;
  reset.off_track_time0 = 6;
  reset.off_track_time1 = 1;
  director.configure(road, rules, 1);
  director.start_countdown(0);
  snapshot = director.capture_snapshot();
  snapshot.racers[0].missed_checkpoint = true;
  snapshot.racers[0].missed_checkpoint_timer_s = 1.99;
  director.restore_snapshot(snapshot);
  expect(!director.needs_checkpoint_reset(0), "player has time to recover");
  snapshot.racers[0].missed_checkpoint_timer_s = 2;
  director.restore_snapshot(snapshot);
  expect(!director.needs_checkpoint_reset(0), "strict missed checkpoint boundary");
  snapshot.racers[0].missed_checkpoint_timer_s += 0.01;
  director.restore_snapshot(snapshot);
  expect(director.needs_checkpoint_reset(0), "player reset after authored delay");
  race::GridSlotPose pose;
  director.configure(road, rules, 1);
  player.set_velocity({0, 0, -20}, {});
  director.step(cars, 0.1);
  const auto recover = [&](double dt) { return director.player_recovery(player, 0, dt, pose); };
  expect(!recover(4) && !recover(2) && director.player_fade() == 0, "fast turn does not trigger facing recovery");
  player.set_velocity({0, 0, -8}, {});
  expect(!recover(2.5), "briefly facing back");
  player.place({0, 0, 100}, 0);
  expect(!recover(5) && director.player_fade() == 0, "correct heading cancels timer and waiting is safe");
  player.place({1, 0, 100}, 3.141592653589793);
  expect(!recover(3) && !recover(1) && director.player_fade() == 0.5, "facing trigger starts fade");
  const auto fading = director.capture_snapshot();
  expect(recover(1) && pose.z == 100 && pose.x == 0 && pose.heading_rad == 0, "recover along current route");
  director.clear_missed_checkpoint(0);
  expect(director.player_fade() == 1 && director.racer(0)->recovery.non_contact_s == 2, "protected after reset");
  director.restore_snapshot(fading);
  expect(director.player_fade() == 0.5 && recover(1), "rewind preserves pending recovery");
  director.configure(road, rules, 1);
  player.place({0, 0, 100}, 0.5);
  director.step(cars, 0.1);
  expect(!recover(5) && !recover(2), "no throttle, no progress reset");
  expect(
      !director.player_recovery(player, 1, 3, pose) && director.racer(0)->recovery.cause == race::RecoveryCause::kNone,
      "strict progress threshold");
  expect(!director.player_recovery(player, 1, 0.01, pose) && recover(2), "throttle while stuck recovers");
}

void test_road_edge() {
  race::AiLineFile line;
  for (int i = 0; i < 100; ++i) line.points.push_back({0, 0, float(i * 5), 5, 0, 0});
  race::OwtRacingLineProvider road(std::move(line));
  race::RaceDirector director;
  drive::Vehicle car(drive::CarParams{});
  const std::array<const drive::Vehicle*, 1> cars{&car};
  auto rules = recovery_rules();
  auto& reset = rules.player_reset.emplace();
  reset.off_track_m0 = 40;
  reset.off_track_m1 = 100;
  reset.off_track_time0 = 6;
  reset.off_track_time1 = 1;
  director.configure(road, rules, 1);
  car.place({45, 0, 100}, 0);
  director.step(cars, 0.1);
  race::GridSlotPose pose;
  const auto recover = [&](double dt) { return director.player_recovery(car, 0, dt, pose); };
  expect(!recover(10) && !recover(2), "distance starts at road edge and excludes boundary");
  car.place({75, 0, 100}, 0);
  expect(!recover(3.5) && director.racer(0)->recovery.cause == race::RecoveryCause::kNone, "interpolated delay");
  expect(!recover(0.01) && recover(2) && pose.x == 0 && pose.z == 100, "road centre at current sample");
}

void test_recovery() {
  race::AiLineFile line;
  for (int i = 0; i < 100; ++i) line.points.push_back({0, 0, float(i * 5)});
  race::OwtRacingLineProvider road(std::move(line));
  race::RaceDirector director;
  drive::Vehicle player(drive::CarParams{}), rival(drive::CarParams{});
  const std::array<const drive::Vehicle*, 2> cars{&player, &rival};
  race::GridSlotPose pose;
  rival.place({0, -16, 0}, 0);
  director.configure(road, {}, 2);
  expect(!director.opponent_recovery(1, rival, 1, pose), "no recovery without authored settings");
  director.configure(road, recovery_rules(), 2);
  director.set_checkpoint_gates({{0, 0, 0, 50, 0, 1, 10, false}, {1, 0, 0, 300, 0, 1, 10, true}});
  director.start_countdown(1);
  expect(!director.opponent_recovery(1, rival, 1, pose), "no resets during countdown");
  director.start_countdown(0);
  rival.place({0, 0, 40}, 0);
  director.step(cars, 0.1);
  rival.place({0, 0, 60}, 0);
  director.step(cars, 0.1);
  expect(!director.opponent_recovery(1, rival, 0.1, pose), "on the road");
  auto airborne = rival.pose();
  for (auto& wheel : airborne.wheels) wheel.contact = false;
  airborne.pos.y -= 15;
  airborne.pos.z += 25;
  airborne.vel.y = -10;
  rival.set_pose(airborne);
  director.step(cars, 0.1);
  expect(!director.opponent_recovery(1, rival, 1, pose), "height threshold is strict");
  const auto saved = director.capture_snapshot();
  airborne.pos.y -= 1;
  rival.set_pose(airborne);
  rival.set_velocity({0, -9, 0}, {});
  expect(!director.opponent_recovery(1, rival, 0.1, pose), "low altitude alone is insufficient");
  rival.set_velocity({0, -10, 0}, {});
  expect(!director.opponent_recovery(0, rival, 1, pose), "player excluded");
  const char* reason = director.opponent_recovery(1, rival, 0.1, pose);
  expect(reason && std::string_view(reason) == "fell" && pose.z > 60 && pose.z < 60.02,
         "fall uses last grounded line sample");
  rival.place({0, 0, 85}, 0);
  expect(director.opponent_recovery(1, rival, 0.1, pose) && pose.z < 60.02, "veto preserves pending placement");
  director.clear_missed_checkpoint(1);
  expect(director.racer(1)->next_checkpoint_index == 1, "no skipped gate on reset");
  rival.place({0, 0, 85}, 0);
  expect(!director.opponent_recovery(1, rival, 2.5, pose), "reset clears stuck timer");
  director.restore_snapshot(saved);
  reason = director.opponent_recovery(1, rival, 2.5, pose);
  expect(reason && std::string_view(reason) == "too slow", "rewind restores individual timers");
  director.clear_missed_checkpoint(1);
  director.step(cars, 0.1);
  rival.place({30, 0, 410}, 0);
  director.step(cars, 0.1);
  for (int i = 0; i < 500; ++i) director.step(cars, 0.02);
  expect(director.needs_checkpoint_reset(1), "missed finish times out");
  reason = director.opponent_recovery(1, rival, 0.01, pose);
  expect(reason && pose.z >= 50 && pose.z < 51 && !director.racer(1)->finished, "missed finish must be crossed again");
}

void test_runout(bool circuit) {
  race::AiLineFile line;
  line.closed = circuit;
  for (int i = 0; i <= 60; ++i) line.points.push_back({0, 0, float(i * 5), 4, 0, 0});
  race::Route route{0,
                    {{"start_location_00", 0, 0, 0},
                     {"finish_line", 0, 0, 100},
                     {"route_waypoint_00", 0, 0, 100},
                     {"route_waypoint_01", 0, 0, 250}}};
  race::align_racing_line_to_route(route, line);
  expect(line.runout.empty() == circuit, "only open courses retain a separate continuation");
  if (!circuit) expect(!line.runout.empty() && line.runout.back().z == 250, "end at the last route waypoint");
  race::OwtRacingLineProvider road(std::move(line));
  if (!circuit) expect(road.lap_length_m() == 105, "extra steering path does not lengthen the race");
  race::RaceDirector director;
  auto rules = recovery_rules();
  if (circuit) rules.mode = race::RaceModeKind::kCircuitRace;
  director.configure(road, rules, 2);
  race::AiDriverProfile profile{};
  profile.hold_grid_lane = true;
  race::UnifiedSplineAiBrain brain(road, profile);
  drive::Vehicle rival(drive::CarParams{});
  std::array<const drive::Vehicle*, 2> cars{nullptr, &rival};
  const auto controls = [&](double z, double speed) {
    rival.place({0, 0, z}, 0);
    rival.set_velocity({0, 0, speed}, {});
    director.sync_ai_brain(1, brain);
    return brain.compute_input(1, rival, cars, nullptr, nullptr, 0.01);
  };
  expect(!controls(95, 0).handbrake, "slow opponents still racing must be able to recover");
  const auto racing = brain.capture_snapshot();
  const auto before = director.capture_snapshot();
  auto scored = before;
  scored.racers[1].finished = true;
  scored.racers[1].finish_order = 1;
  director.restore_snapshot(scored);
  if (circuit) {
    expect(!controls(105, 0).handbrake, "circuit finishers keep circulating");
    return;
  }
  expect(controls(130, 12).brake == 0 && brain.capture_snapshot().last_idx >= road.ai_line().points.size(),
         "finished opponent drives past the timing spline");
  expect(!controls(220, 1.0).handbrake, "parking threshold is exclusive");
  const auto rolling = brain.capture_snapshot();
  drive::Vehicle leader(drive::CarParams{});
  leader.place({8, 0, 245}, 0);
  cars[0] = &leader;
  expect(controls(220, 2).brake == 1 && brain.capture_snapshot().runout_rank == 2, "leave space for the car ahead");
  leader.place({8, 0, 205}, 0);
  expect(controls(220, 2).brake == 0 && brain.capture_snapshot().runout_rank == 1, "rank follows live progress");
  cars[0] = nullptr;
  expect(controls(235, 12).brake > 0, "brake when the last berth is within stopping distance");
  expect(controls(235, 0.99).handbrake && controls(235, 2).handbrake, "parked state latches even on contact");
  brain.restore_snapshot(rolling);
  expect(!controls(220, 2).handbrake, "rewind before parking releases the brake");
  director.restore_snapshot(before);
  brain.restore_snapshot(racing);
  expect(!controls(95, 0).handbrake && !brain.capture_snapshot().runout_rank, "rewind before finish restores racing");
}

void test_pack_stability_and_stalled_avoidance() {
  // 1. Downhill braking envelope must produce lower entry speed than flat road.
  auto make_approach = [](float drop_per_pt) {
    race::AiLineFile line{};
    for (int i = 0; i < 60; ++i) {
      const float x = i < 40 ? 0.0f : float((i - 40) * (i - 40)) * 0.25f;
      const float z = float(i * 4);
      const float y = -drop_per_pt * float(i);
      line.points.push_back({x, y, z, -5.0f, 0.0f, 0.0f, 0.0f});
    }
    return race::OwtRacingLineProvider(std::move(line));
  };
  race::AiDriverProfile profile{};
  profile.hold_grid_lane = true;
  const auto flat = make_approach(0.0f);
  const auto downhill = make_approach(0.56f);
  race::UnifiedSplineAiBrain flat_brain(flat, profile);
  race::UnifiedSplineAiBrain hill_brain(downhill, profile);
  expect(hill_brain.target_speed_at(28) < flat_brain.target_speed_at(28),
         "downhill braking envelope slows entry into corners");

  // 2. Stalled car directly ahead under hold_grid_lane triggers lateral bypass steering.
  race::AiLineFile straight{};
  for (int i = 0; i < 50; ++i) straight.points.push_back({0, 0, float(i * 4), -5.0f, 0, 0, 0});
  const race::OwtRacingLineProvider road(std::move(straight));
  race::UnifiedSplineAiBrain brain(road, profile);
  drive::Vehicle self(drive::CarParams{}), stalled(drive::CarParams{});
  self.launch({0.0, 0.0, 20.0}, 0.0, 20.0);
  stalled.launch({0.2, 0.0, 36.0}, 0.0, 0.0);
  const std::array<const drive::Vehicle*, 2> field{&self, &stalled};
  drive::Input out{};
  for (int step = 0; step < 30; ++step) out = brain.compute_input(0, self, field, nullptr, nullptr, 0.02);
  expect(std::fabs(out.steer) > 0.05 && std::fabs(brain.capture_snapshot().avoid_offset_m) > 1.0,
         "stalled car ahead triggers lateral bypass under hold_grid_lane");

  // 3. High yaw-rate / slip-angle slide triggers active counter-steer instead of slamming into the slide.
  drive::Vehicle sliding(drive::CarParams{});
  sliding.place({0.0, 0.0, 40.0}, 0.0);
  sliding.set_velocity({6.0, 0.0, 22.0}, {0.0, -1.2, 0.0});
  const std::array<const drive::Vehicle*, 1> solo{&sliding};
  const auto guarded = brain.compute_input(0, sliding, solo, nullptr, nullptr, drive::Vehicle::kStep);
  expect(guarded.steer > 0.0, "body slip + negative yaw rate counter-steers positive");
}

}  // namespace

int main() {
  test_route_displacement();
  test_pack_stability_and_stalled_avoidance();
  test_runout(false);
  test_runout(true);
  test_direction();
  test_road_edge();
  test_recovery();
  return failures == 0 ? 0 : 1;
}
