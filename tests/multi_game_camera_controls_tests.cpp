// Synthetic unit tests for Pillar 2B & Pillar 4 Track 4A:
// MultiGameInputHost, analog steering curve, 6-camera MultiGameCameraRig, 3D CockpitGaugeQuadPose,
// active aero / brake glow, MultiCarRewindBuffer, MultiGameReplayDirector + TV cameras,
// DrivingAssistsConfig / apply_driving_assists, 3D racing line ribbon, and pit-stop helpers.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "drive/motorsport_sim.h"
#include "drive/vehicle.h"
#include "race/racing_line_provider.h"
#include "runtime/camera_rig.h"
#include "runtime/control_mapper.h"
#include "runtime/replay_rewind.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

// Synthetic stadium/hairpin closed circuit:
// 400 m main straight along +Z -> tight 180-deg right hairpin (R = 25 m) ->
// 400 m back straight along -Z -> tight 180-deg right hairpin (R = 25 m) back to start.
race::AiLineFile make_synthetic_hairpin_circuit() {
  race::AiLineFile f{};
  f.version = 1;
  f.closed = true;
  constexpr double kStraightLen = 400.0;
  constexpr double kRadius = 25.0;
  constexpr int kStraightSteps = 80;
  constexpr int kTurnSteps = 32;
  constexpr double kPi = 3.14159265358979323846;

  auto push_pt = [&](double x, double z, double tx, double tz) {
    race::AiLinePoint pt{};
    pt.x = static_cast<float>(x);
    pt.y = 0.0f;
    pt.z = static_cast<float>(z);
    // Left vector of tangent (tx, tz) with half-width 6 m: (-tz, 0, tx) * 6.
    pt.lx = static_cast<float>(-tz * 6.0);
    pt.ly = 0.0f;
    pt.lz = static_cast<float>(tx * 6.0);
    pt.offset = 0.0f;
    f.points.push_back(pt);
  };

  // Straight 1: x = 0, z from 0 to 400.
  for (int i = 0; i < kStraightSteps; ++i) {
    const double z = kStraightLen * (double(i) / double(kStraightSteps));
    push_pt(0.0, z, 0.0, 1.0);
  }
  // Hairpin 1: centered at (R, 400), angle from pi to 0 (sweeps through +Z then +X).
  for (int i = 0; i < kTurnSteps; ++i) {
    const double a = kPi * (1.0 - double(i) / double(kTurnSteps));
    const double x = kRadius + kRadius * std::cos(a);
    const double z = kStraightLen + kRadius * std::sin(a);
    const double tx = std::sin(a);
    const double tz = -std::cos(a);
    push_pt(x, z, tx, tz);
  }
  // Straight 2: x = 2R, z from 400 down to 0.
  for (int i = 0; i < kStraightSteps; ++i) {
    const double z = kStraightLen * (1.0 - double(i) / double(kStraightSteps));
    push_pt(2.0 * kRadius, z, 0.0, -1.0);
  }
  // Hairpin 2: centered at (R, 0), angle from 0 to -pi.
  for (int i = 0; i < kTurnSteps; ++i) {
    const double a = -kPi * (double(i) / double(kTurnSteps));
    const double x = kRadius + kRadius * std::cos(a);
    const double z = kRadius * std::sin(a);
    const double tx = std::sin(a);
    const double tz = -std::cos(a);
    push_pt(x, z, tx, tz);
  }
  return f;
}

void test_replay_remote_tv_and_ground_clamp(carview::MultiGameReplayDirector& director,
                                            const carview::ReplayCarPose& focus_car) {
  carview::ReplayCarPose remote_car{};
  remote_car.pos = {9500.0f, 140.0f, -6500.0f};
  auto tv_remote = director.evaluate_tv_camera(remote_car, 0.0f);
  const float dist_remote = std::hypot(tv_remote.eye[0] - remote_car.pos[0], tv_remote.eye[2] - remote_car.pos[2]);
  check(dist_remote < 40.0f, "TV broadcast falls back near focus car when pods are >160 m away");
  tv_remote.eye[1] = 120.0f;
  carview::MultiGameReplayDirector::clamp_camera_above_ground(tv_remote, remote_car, 145.0f, true);
  check(tv_remote.eye[1] >= 147.1f, "clamp_camera_above_ground lifts exterior replay eye above ground");
  for (int m = 0; m < 5; ++m) {
    const auto cv = director.evaluate_camera(focus_car, 50.0f);
    check(std::isfinite(cv.eye[0]) && std::isfinite(cv.eye[1]) && std::isfinite(cv.eye[2]),
          "replay camera finite across all 5 modes");
    director.cycle_camera();
  }
}

}  // namespace

int main() {
  using namespace carview;

  // 1. Analog steering deadzone, monotonicity, symmetry, and high-speed attenuation.
  check(shape_analog_steer(0.0f, 0.0) == 0.0f, "zero input -> zero steer");
  check(shape_analog_steer(0.05f, 10.0) == 0.0f, "inside deadzone -> zero steer");
  check(shape_analog_steer(-0.07f, 10.0) == 0.0f, "negative inside deadzone -> zero steer");
  const float low_s = shape_analog_steer(0.6f, 5.0);
  const float high_s = shape_analog_steer(0.6f, 70.0);
  check(low_s > 0.1f && low_s < 1.0f, "mid-stick low speed positive steer");
  check(high_s > 0.0f && high_s < low_s, "high speed attenuates steering sensitivity");
  check(std::fabs(shape_analog_steer(-0.6f, 25.0) + shape_analog_steer(0.6f, 25.0)) < 1e-5f,
        "steering curve is odd-symmetric");

  // 2. Event mapping (keyboard, gamepad buttons, mouse orbit/zoom).
  MultiGameInputHost input;
  MultiGameControlActions act{};
  SDL_Event ev{};
  ev.type = SDL_EVENT_KEY_DOWN;
  ev.key.scancode = SDL_SCANCODE_C;
  input.handle_event(ev, act);
  check(act.cycle_camera, "C cycles camera");

  ev.key.scancode = SDL_SCANCODE_5;
  input.handle_event(ev, act);
  check(act.direct_camera == 4, "key 5 selects cockpit camera (index 4)");

  ev.key.scancode = SDL_SCANCODE_R;
  input.handle_event(ev, act);
  check(act.next_radio, "R triggers next radio");

  ev.key.scancode = SDL_SCANCODE_COMMA;
  ev.key.mod = 0;
  input.handle_event(ev, act);
  check(act.prev_radio, "comma triggers prev radio");

  ev.key.scancode = SDL_SCANCODE_PERIOD;
  act.next_radio = false;
  input.handle_event(ev, act);
  check(act.next_radio, "period triggers next radio");

  ev.key.scancode = SDL_SCANCODE_M;
  ev.key.mod = 0;
  act.toggle_mute = false;
  act.toggle_map_season = false;
  input.handle_event(ev, act);
  check(act.toggle_map_season && !act.toggle_mute, "plain M toggles map without muting audio");

  ev.key.scancode = SDL_SCANCODE_M;
  ev.key.mod = SDL_KMOD_LCTRL;
  act.toggle_mute = false;
  input.handle_event(ev, act);
  check(act.toggle_mute, "Ctrl+M toggles mute");
  ev.key.mod = 0;

  ev.key.scancode = SDL_SCANCODE_RIGHTBRACKET;
  input.handle_event(ev, act);
  check(act.hot_swap_car_delta == 1, "] increments car hot-swap");

  ev.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  ev.gbutton.button = SDL_GAMEPAD_BUTTON_DPAD_UP;
  act.cycle_camera = false;
  input.handle_event(ev, act);
  check(act.cycle_camera, "gamepad DPAD_UP cycles camera");

  ev.gbutton.button = SDL_GAMEPAD_BUTTON_WEST;
  act.activate_or_h2h = false;
  input.handle_event(ev, act);
  check(act.activate_or_h2h, "gamepad X/West triggers activate/H2H");

  // Menu/overlay mode: X -> kSecondary(9), Y -> kFilter(10), driving shortcuts blocked.
  MultiGameControlActions menu_act{};
  ev.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  ev.gbutton.button = SDL_GAMEPAD_BUTTON_WEST;
  input.handle_event(ev, menu_act, true);
  check(menu_act.shell_nav == 9, "menu gamepad X emits kSecondary(9)");
  ev.gbutton.button = SDL_GAMEPAD_BUTTON_NORTH;
  input.handle_event(ev, menu_act, true);
  check(menu_act.shell_nav == 10, "menu gamepad Y emits kFilter(10)");
  ev.type = SDL_EVENT_KEY_DOWN;
  ev.key.scancode = SDL_SCANCODE_C;
  ev.key.mod = 0;
  input.handle_event(ev, menu_act, true);
  check(!menu_act.cycle_camera, "menu mode suppresses driving camera hotkey");

  // 3. 6-camera rig across all modes + look-back + cockpit 3D DigitalGauge quad.
  drive::CarParams params{};
  drive::Vehicle veh(params);
  drive::FlatGround ground(0.0);
  veh.reset({10.0, 0.25, 20.0}, 0.4);
  veh.settle_on_ground(ground);

  MultiGameCameraRig rig;
  rig.reset_smoothing(veh);
  for (int m = 0; m < 6; ++m) {
    rig.set_mode(static_cast<DriveCameraMode>(m));
    const auto view = rig.update_and_evaluate(veh, 1.0f / 60.0f);
    check(std::isfinite(view.eye[0]) && std::isfinite(view.eye[1]) && std::isfinite(view.eye[2]),
          "camera eye finite across all 6 modes");
    check(view.fovy_deg >= 35.0f && view.fovy_deg <= 80.0f, "camera fovy in valid range");
    check(view.is_cockpit == (m == int(DriveCameraMode::kCockpit)), "is_cockpit set only in cockpit mode");
  }

  rig.set_mode(DriveCameraMode::kChase);
  const auto fwd_view = rig.update_and_evaluate(veh, 1.0f / 60.0f);
  rig.set_look_back(true);
  const auto back_view = rig.update_and_evaluate(veh, 1.0f / 60.0f);
  const float d_fb = std::hypot(fwd_view.eye[0] - back_view.eye[0], fwd_view.eye[2] - back_view.eye[2]);
  check(d_fb > 4.0f, "look-back flips chase camera to front looking back");

  const auto quad = MultiGameCameraRig::compute_cockpit_gauge_quad(veh, 0.1f);
  const float qw = std::hypot(quad.br[0] - quad.bl[0], quad.br[2] - quad.bl[2]);
  const float qh = std::fabs(quad.tl[1] - quad.bl[1]);
  check(qw > 0.15f && qw < 0.65f, "cockpit gauge quad width realistic");
  check(qh > 0.06f && qh < 0.35f, "cockpit gauge quad height realistic");

  // 4. Active aero, brake rotor thermal glow, and night headlights.
  VehicleVisualEffectsState fx{};
  fx = MultiGameCameraRig::update_vehicle_effects(fx, veh, 580.0f, 490.0f, 21.5f, 0.5f);
  check(fx.brake_glow_front > 0.3f, "hot front brake rotor produces glow");
  check(fx.headlights_on, "headlights turn on at 21:30");

  // -------------------------------------------------------------------------
  // 5. Pillar 4A: MultiCarRewindBuffer (20 Hz ring cap, smooth scrub, resume, cancel)
  // -------------------------------------------------------------------------
  {
    MultiCarRewindBuffer rewind;
    check(!rewind.can_rewind(), "empty rewind buffer cannot rewind");
    check(!rewind.begin_rewind(), "begin_rewind fails with < 2 frames");

    std::vector<drive::Vehicle> cars;
    cars.emplace_back(params);
    cars.emplace_back(params);
    cars[0].launch({0.0, 0.25, 0.0}, 0.0, 25.0);
    cars[1].launch({4.0, 0.25, 10.0}, 0.0, 22.0);
    cars[0].settle_on_ground(ground);
    cars[1].settle_on_ground(ground);
    cars[0].launch({0.0, 0.25, 0.0}, 0.0, 25.0);
    cars[1].launch({4.0, 0.25, 10.0}, 0.0, 22.0);

    drive::MotorsportTuning tune{};
    std::vector<drive::ConsumablesState> cons(2);
    drive::init_consumables(cons[0], params, tune, 50.0);
    drive::init_consumables(cons[1], params, tune, 50.0);
    std::vector<drive::PitStopController> pits(2);

    // Record 340 frames at 20 Hz (17.0 s) to verify ring cap at kMaxFrames == 300.
    const double dt_step = 0.05;
    for (int f = 0; f < 340; ++f) {
      const double t = f * dt_step;
      cars[0].launch({0.0, 0.25, t * 25.0}, 0.0, 25.0);
      cars[1].launch({4.0, 0.25, 10.0 + t * 20.0}, 0.05, 20.0);
      cons[0].fuel_liters = std::max(1.0, 50.0 - t * 0.5);
      // Duplicate sub-interval call must be ignored.
      rewind.record(t, cars, cons, pits);
      rewind.record(t + 0.01, cars, cons, pits);
    }
    check(rewind.frame_count() == MultiCarRewindBuffer::kMaxFrames,
          "rewind buffer caps cleanly at 300 frames");
    check(rewind.can_rewind(), "rewind buffer can rewind once >= 2 frames");
    check(std::fabs(rewind.newest_time_s() - 339 * 0.05) < 1e-4, "newest_time_s matches last frame");
    check(std::fabs(rewind.oldest_time_s() - 40 * 0.05) < 1e-4, "oldest_time_s dropped first 40 frames");

    const double latest_z0 = cars[0].position().z;
    check(rewind.begin_rewind(), "begin_rewind succeeds");
    check(rewind.is_rewinding(), "is_rewinding true after begin_rewind");

    // Step backward by 1.0 s real time -> 2.0 s sim time (2x reverse scrub).
    std::vector<drive::Vehicle> scrub_cars = cars;
    std::vector<drive::ConsumablesState> scrub_cons = cons;
    std::vector<drive::PitStopController> scrub_pits = pits;
    const double t_before = rewind.current_scrub_time_s();
    check(rewind.step_rewind(1.0, scrub_cars, scrub_cons, scrub_pits), "step_rewind returns true");
    check(std::fabs((t_before - rewind.current_scrub_time_s()) - 2.0) < 1e-5,
          "step_rewind scrubs backward at 2.0 * dt_s");
    check(scrub_cars[0].position().z < latest_z0 - 40.0, "car 0 moved cleanly backward during scrub");
    check(scrub_cons[0].fuel_liters > cons[0].fuel_liters + 0.5, "consumables fuel restored during scrub");
    check(rewind.scrub_progress_01() > 0.0f && rewind.scrub_progress_01() < 1.0f,
          "scrub_progress_01 in (0, 1) mid-window");

    // Cancel rewind restores latest snapshot without truncating history.
    double cancel_time = 0.0;
    rewind.cancel_rewind(scrub_cars, scrub_cons, scrub_pits, cancel_time);
    check(!rewind.is_rewinding(), "cancel_rewind exits rewind");
    check(rewind.frame_count() == MultiCarRewindBuffer::kMaxFrames,
          "cancel_rewind preserves full frame history");
    check(std::fabs(cancel_time - rewind.live_time_s()) < 1e-5, "cancel_rewind restores live sim time");
    check(std::fabs(scrub_cars[0].position().z - latest_z0) < 0.25, "cancel_rewind restores latest car pose");

    // Now rewind and resume: must truncate future frames and resume physics cleanly.
    check(rewind.begin_rewind(), "second begin_rewind succeeds");
    rewind.step_rewind(1.5, scrub_cars, scrub_cons, scrub_pits);  // -3.0 s sim time
    double resume_time = 0.0;
    rewind.resume_from_rewind(scrub_cars, scrub_cons, scrub_pits, resume_time);
    check(!rewind.is_rewinding(), "resume_from_rewind exits rewind");
    check(rewind.frame_count() < MultiCarRewindBuffer::kMaxFrames,
          "resume_from_rewind truncates future frames");
    check(std::fabs(resume_time - rewind.newest_time_s()) < 1e-5,
          "resume_from_rewind newest_time matches out_sim_time_s");
    // Step restored car forward with real physics to verify zero NaN/teleport glitches.
    drive::Input throttle_in{};
    throttle_in.throttle = 0.5;
    scrub_cars[0].step(throttle_in, ground);
    const auto p_after = scrub_cars[0].position();
    check(std::isfinite(p_after.x) && std::isfinite(p_after.y) && std::isfinite(p_after.z),
          "resumed vehicle steps cleanly with finite coordinates");
  }

  // -------------------------------------------------------------------------
  // 6. Pillar 4A: MultiGameReplayDirector & Trackside TV Broadcast Cameras
  // -------------------------------------------------------------------------
  const race::AiLineFile circuit_ai = make_synthetic_hairpin_circuit();
  const race::OwtRacingLineProvider circuit_provider(circuit_ai);
  {
    const auto pods = MultiGameReplayDirector::build_trackside_tv_cameras(circuit_provider, 220.0f);
    check(pods.size() >= 3, "trackside TV camera builder creates multiple pods around circuit");
    for (size_t i = 0; i < pods.size(); ++i) {
      check(pods[i].pos[1] >= 5.4f && pods[i].pos[1] <= 9.1f,
            "TV pod elevation lies in [+5.5, +9.0] m above flat track");
      check(pods[i].min_fov_deg >= 15.0f && pods[i].max_fov_deg <= 60.0f &&
                pods[i].min_fov_deg < pods[i].max_fov_deg,
            "TV pod FOV range valid");
      if (i > 0) {
        check(pods[i].trigger_s_m > pods[i - 1].trigger_s_m, "TV pod trigger_s_m strictly ascending");
      }
    }

    // Parse synthetic TrackSegCams.xml covering both attribute and child-element layouts.
    const std::string xml = R"(
      <TrackSegCams>
        <TrackSegCam x="15.0" y="7.5" z="250.0" trigger_s="200.0" min_fov="20.0" max_fov="48.0" />
        <Camera>
          <Position>-14.0 6.0 40.0</Position>
          <TriggerDist>0.0</TriggerDist>
          <MinFOV>24.0</MinFOV>
          <MaxFOV>52.0</MaxFOV>
        </Camera>
      </TrackSegCams>
    )";
    const auto parsed_pods = MultiGameReplayDirector::parse_track_seg_cams_xml(xml);
    check(parsed_pods.size() == 2, "XML parser extracts 2 camera pods");
    check(parsed_pods[0].trigger_s_m == 0.0f && std::fabs(parsed_pods[0].pos[0] + 14.0f) < 1e-4f,
          "XML pods sorted ascending by trigger_s_m");
    check(std::fabs(parsed_pods[1].trigger_s_m - 200.0f) < 1e-4f &&
              std::fabs(parsed_pods[1].min_fov_deg - 20.0f) < 1e-4f,
          "XML attribute pod fields parsed accurately");

    MultiGameReplayDirector director;
    director.set_track_cameras(pods);
    director.set_lap_length(static_cast<float>(circuit_provider.lap_length_m()));

    for (int f = 0; f < 40; ++f) {
      const double t = f * 0.05;
      ReplayCarPose pose{};
      pose.pos = {0.0f, 0.25f, static_cast<float>(t * 30.0)};
      pose.ori_wxyz = {1.0f, 0.0f, 0.0f, 0.0f};
      pose.speed_mps = 30.0f;
      pose.wheel_spin_rad = static_cast<float>(t * 40.0);
      pose.gear = 3;
      pose.rpm = 5200.0f;
      director.record_frame(t, std::vector<ReplayCarPose>{pose});
    }
    check(director.frame_count() == 40, "replay director recorded 40 frames at 20 Hz");
    check(director.enter_replay(), "enter_replay succeeds");
    check(director.is_active(), "replay director active");

    director.set_speed(0.5f);
    director.step(1.0);  // advances 0.5 s
    check(std::fabs(director.playback_time_s() - 0.5) < 1e-5, "0.5x replay speed steps accurately");
    director.set_paused(true);
    director.step(1.0);
    check(std::fabs(director.playback_time_s() - 0.5) < 1e-5, "paused replay holds playback time");
    director.set_paused(false);
    director.set_speed(-1.0f);
    director.step(0.25);
    check(std::fabs(director.playback_time_s() - 0.25) < 1e-5, "-1.0x reverse replay steps backward");

    director.scrub_to_normalized(0.5f);
    const auto interp_cars = director.evaluate_cars();
    check(interp_cars.size() == 1, "evaluate_cars returns interpolated car list");
    check(std::fabs(interp_cars[0].pos[2] - static_cast<float>(director.playback_time_s() * 30.0)) < 0.25f,
          "interpolated replay car position matches playback time");

    // TV broadcast auto-zoom: close car gets wide FOV, distant car gets tight telephoto FOV.
    ReplayCarPose near_car{};
    near_car.pos = {pods[0].pos[0] - 8.0f, 0.25f, pods[0].pos[2]};
    ReplayCarPose far_car{};
    far_car.pos = {pods[0].pos[0] - 8.0f, 0.25f, pods[0].pos[2] + 150.0f};
    const auto tv_near = director.evaluate_tv_camera(near_car, pods[0].trigger_s_m + 1.0f);
    const auto tv_far = director.evaluate_tv_camera(far_car, pods[0].trigger_s_m + 1.0f);
    check(tv_near.fovy_deg > tv_far.fovy_deg + 10.0f,
          "TV broadcast camera widens FOV as car blasts past pod and zooms in at distance");

    test_replay_remote_tv_and_ground_clamp(director, interp_cars[0]);
    check(director.camera_mode() == ReplayCameraMode::kTvBroadcast,
          "5 cycle_camera calls wrap back to kTvBroadcast");
    director.exit_replay();
    check(!director.is_active(), "exit_replay clears active state");
  }

  // -------------------------------------------------------------------------
  // 7. Pillar 4A: Driving Assists, Presets, Difficulty CR Bonus & Intervention
  // -------------------------------------------------------------------------
  {
    const auto easy = DrivingAssistsConfig::assists_preset("easy");
    const auto normal = assists_preset("normal");
    const auto sim = assists_preset("sim");
    check(easy.abs && easy.tcs && easy.stm && easy.autobrake && easy.suggested_line == SuggestedLineMode::kFull,
          "easy preset enables all assists + full line");
    check(normal.abs && normal.tcs && !normal.stm && !normal.autobrake &&
              normal.suggested_line == SuggestedLineMode::kFull,
          "normal preset enables ABS + TCS + full line");
    check(!sim.abs && !sim.tcs && !sim.stm && !sim.autobrake && sim.suggested_line == SuggestedLineMode::kOff,
          "sim preset disables all assists");
    check(difficulty_cr_bonus_pct(easy) == 0, "easy preset CR bonus is 0%");
    check(difficulty_cr_bonus_pct(normal) == 25, "normal preset CR bonus is +25%");
    check(difficulty_cr_bonus_pct(sim) == 55, "sim preset CR bonus is +55%");

    DrivingAssistsConfig braking_line_cfg = sim;
    braking_line_cfg.suggested_line = SuggestedLineMode::kBrakingOnly;
    check(difficulty_cr_bonus_pct(braking_line_cfg) == 50, "braking-only line awards +5% instead of +10%");

    // Autobrake approaching hairpin at 55 m/s.
    drive::Vehicle fast_car(params);
    fast_car.launch({0.0, 0.25, 340.0}, 0.0, 55.0);
    drive::Input in{};
    in.throttle = 1.0;
    in.brake = 0.0;
    const auto ab_tel = apply_driving_assists(easy, fast_car, &circuit_provider, in);
    check(ab_tel.autobrake_active, "autobrake engages ahead of hairpin at high speed");
    check(in.brake > 0.2 && in.throttle < 0.8, "autobrake applies brake and cuts throttle");
    check(ab_tel.target_corner_speed_mps > 10.0 && ab_tel.target_corner_speed_mps < 50.0,
          "target corner speed computed realistically");

    // ABS under simulated wheel lockup.
    drive::Vehicle lock_car(params);
    lock_car.launch({0.0, 0.25, 50.0}, 0.0, 30.0);
    auto lock_pose = lock_car.pose();
    lock_pose.wheels[0].slip_ratio = -1.35;
    lock_pose.wheels[0].contact = true;
    lock_car.set_pose(lock_pose);
    drive::Input abs_in{};
    abs_in.brake = 1.0;
    const auto abs_tel = apply_driving_assists(normal, lock_car, nullptr, abs_in);
    check(abs_tel.abs_active && abs_in.brake < 0.95, "ABS modulates brake under lockup");

    // TCS under rear wheelspin.
    drive::Vehicle spin_car(params);
    spin_car.launch({0.0, 0.25, 50.0}, 0.0, 15.0);
    auto spin_pose = spin_car.pose();
    spin_pose.wheels[2].slip_ratio = 1.45;
    spin_pose.wheels[2].contact = true;
    spin_car.set_pose(spin_pose);
    drive::Input tcs_in{};
    tcs_in.throttle = 1.0;
    const auto tcs_tel = apply_driving_assists(normal, spin_car, nullptr, tcs_in);
    check(tcs_tel.tcs_active && tcs_in.throttle < 0.95, "TCS cuts throttle under rear wheelspin");

    // STM under high oversteer yaw rate & slip angle.
    drive::Vehicle slide_car(params);
    slide_car.launch({0.0, 0.25, 50.0}, 0.0, 28.0);
    slide_car.set_velocity({-8.5, 0.0, 26.0}, {0.0, 1.4, 0.0});
    drive::Input stm_in{};
    stm_in.steer = 0.5;
    stm_in.throttle = 0.9;
    const auto stm_tel = apply_driving_assists(easy, slide_car, nullptr, stm_in);
    check(stm_tel.stm_active && stm_in.steer < 0.5 && stm_in.throttle < 0.9,
          "STM counter-steers and trims throttle during oversteer");
  }

  // -------------------------------------------------------------------------
  // 8. Pillar 4A: 3D Speed-Colored Braking/Racing Line Ribbon Mesh Builder
  // -------------------------------------------------------------------------
  {
    const auto ground_sampler = [](double /*x*/, double /*z*/, double& out_y) {
      out_y = 2.0;
      return true;
    };

    const auto off_mesh = build_3d_racing_line_ribbon(
        circuit_provider, {0.0f, 2.0f, 150.0f}, 55.0, SuggestedLineMode::kOff, ground_sampler);
    check(off_mesh.vertices.empty() && off_mesh.indices.empty(), "kOff produces empty racing line mesh");

    const auto full_mesh = build_3d_racing_line_ribbon(
        circuit_provider, {0.0f, 2.0f, 220.0f}, 60.0, SuggestedLineMode::kFull, ground_sampler, 220.0, 3.0);
    check(full_mesh.vertices.size() >= 40 && !full_mesh.indices.empty() && full_mesh.indices.size() % 3 == 0,
          "kFull produces valid indexed triangle ribbon");
    bool saw_green = false;
    bool saw_red = false;
    bool all_lifted = true;
    for (const auto& v : full_mesh.vertices) {
      if (std::fabs(v.pos[1] - 2.07f) > 1e-3f) all_lifted = false;
      if (v.rgba[1] > 0.50f && v.rgba[0] < 0.35f) saw_green = true;
      if (v.rgba[0] > 0.70f && v.rgba[1] < 0.30f) saw_red = true;
    }
    check(all_lifted, "ribbon vertices lifted +0.07 m above sampled ground height");
    check(saw_green && saw_red, "high-speed approach to hairpin contains both green straight and red braking zone");
    for (uint32_t idx : full_mesh.indices) {
      check(idx < full_mesh.vertices.size(), "ribbon index within vertex bounds");
    }

    // In kBrakingOnly mode at low speed on a straight, green sections have alpha == 0 and no triangles emitted.
    const auto slow_braking = build_3d_racing_line_ribbon(
        circuit_provider, {0.0f, 2.0f, 20.0f}, 10.0, SuggestedLineMode::kBrakingOnly, ground_sampler, 150.0, 3.0);
    bool all_zero_alpha = true;
    for (const auto& v : slow_braking.vertices) {
      if (v.rgba[3] > 1e-4f) all_zero_alpha = false;
    }
    check(all_zero_alpha && slow_braking.indices.empty(),
          "kBrakingOnly hides green sections with alpha=0 and emits zero triangles when no braking needed");

    // In kBrakingOnly mode approaching hairpin fast, braking triangles ARE emitted while green sections stay alpha=0.
    const auto fast_braking = build_3d_racing_line_ribbon(
        circuit_provider, {0.0f, 2.0f, 220.0f}, 60.0, SuggestedLineMode::kBrakingOnly, ground_sampler, 220.0, 3.0);
    check(!fast_braking.indices.empty() && fast_braking.indices.size() < full_mesh.indices.size(),
          "kBrakingOnly emits subset of braking-only segments before hairpin");
  }

  // -------------------------------------------------------------------------
  // 9. Pillar 4A: Pit-Stop Fallback Splines & HUD Banner Helper
  // -------------------------------------------------------------------------
  {
    std::vector<std::array<float, 3>> pit_in, pit_out;
    build_fallback_pit_splines(circuit_provider, pit_in, pit_out);
    check(pit_in.size() >= 10 && pit_out.size() >= 10,
          "fallback pit splines synthesized when track has no .pit data");
    // Pit box (end of pit_in) is offset ~7.5 m laterally from start/finish centreline (0, 0, 0).
    const float box_offset = std::hypot(pit_in.back()[0] - 0.0f, pit_in.back()[2] - 0.0f);
    check(box_offset > 6.5f && box_offset < 8.5f, "fallback pit box laterally offset ~7.5 m from track");

    // When track provides explicit PitLaneData, build_fallback_pit_splines returns it verbatim.
    race::MlpCircuitData mlp_data{};
    mlp_data.closed = true;
    mlp_data.line = circuit_ai;
    mlp_data.pit_lane.pit_in = {{10.0f, 0.0f, -20.0f}, {10.0f, 0.0f, 0.0f}};
    mlp_data.pit_lane.pit_out = {{10.0f, 0.0f, 0.0f}, {10.0f, 0.0f, 20.0f}};
    const race::MlpRacingLineProvider mlp_provider(mlp_data);
    std::vector<std::array<float, 3>> real_in, real_out;
    build_fallback_pit_splines(mlp_provider, real_in, real_out);
    check(real_in.size() == 2 && real_out.size() == 2 && real_in[0][0] == 10.0f,
          "existing track PitLaneData used directly when present");

    // Pit banner formatting across all 4 PitState transitions.
    drive::PitStopController pit{};
    drive::ConsumablesState pit_cons{};
    drive::MotorsportTuning pit_tune{};
    drive::init_consumables(pit_cons, params, pit_tune, 55.0);
    pit_cons.fuel_liters = 22.0;

    const auto b_track = format_pit_banner(pit, pit_cons);
    check(!b_track.visible, "pit banner hidden while on track");

    pit.request_pit_entry();
    const auto b_entry = format_pit_banner(pit, pit_cons);
    check(b_entry.visible && !b_entry.title.empty() && !b_entry.detail.empty(),
          "pit banner visible during pit entry");

    pit.state = drive::PitState::kPitServicing;
    pit.service_duration_s = 4.0;
    pit.service_timer_s = 1.0;
    const auto b_service = format_pit_banner(pit, pit_cons);
    check(b_service.visible && std::fabs(b_service.progress_01 - 0.75f) < 1e-3f,
          "pit banner reports accurate servicing progress");

    pit.state = drive::PitState::kPitExit;
    pit.stops_completed = 1;
    const auto b_exit = format_pit_banner(pit, pit_cons);
    check(b_exit.visible && b_exit.progress_01 >= 0.99f && !b_exit.detail.empty(),
          "pit banner visible during pit exit");
  }

  if (g_fail == 0) {
    std::printf("multi_game_camera_controls_tests: ALL PASSED\n");
  }
  return g_fail == 0 ? 0 : 1;
}
