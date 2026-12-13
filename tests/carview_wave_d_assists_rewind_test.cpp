// Wave D unit tests: Retail Driving Assists (VehicleAssists mapping & native delegation),
// Forza Step-Back Rewind State Machine (RewindAuxSnapshot, kInactive/kRewindingStep/kPausedPreview),
// and MultiGameShell DB Upgrades/Conversion Swaps, dirty_physics_rebuild, and Difficulty CR Bonus %.
// Strictly synthetic data; zero disc/retail dependencies; 100% headless-testable.
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "drive/motorsport_sim.h"
#include "drive/vehicle.h"
#include "race/rewards.h"
#include "runtime/control_mapper.h"
#include "runtime/replay_rewind.h"
#include "screens/shell_host.h"
#include "ui.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

std::vector<carview::ShellCarEntry> make_test_cars() {
  carview::ShellCarEntry c{};
  c.ordinal = 101;
  c.media_name = "LAM_Huracan_14";
  c.display_name = "2014 Lamborghini Huracan LP 610-4";
  c.make_name = "Lamborghini";
  c.year = 2014;
  c.base_pi = 830;
  c.current_pi = 830;
  c.class_letter = "S1";
  c.price_cr = 240000;
  c.owned = true;
  c.stats_0_10 = {8.1f, 7.9f, 8.6f, 8.8f, 8.0f};
  return {c};
}

void test_assist_settings(carview::MultiGameShell& shell) {
  using namespace carview;
  shell.set_assists(DrivingAssistsConfig::assists_preset("normal"));
  int shown = 0;
  for (const auto& row : shell.difficulty_assist_rows()) shown += row.bonus_pct;
  check(shown == 25 && shell.assist_cr_bonus_pct() == shown, "fresh Medium bonus matches the assist rows");
  check(race::distance_race_credits(5556, 8, 8, shown) == 2079, "Medium position and assist shares");
  check(shell.step_assist_setting("ai_difficulty", 1) && shell.assist_cr_bonus_pct() == 35 &&
            race::distance_race_credits(5556, 8, 8, shell.assist_cr_bonus_pct()) == 2635,
        "earned Hard profile reproduces the observed payout");
  shell.set_assists(DrivingAssistsConfig::assists_preset("easy"));
  const int bonus_easy = shell.difficulty_credit_bonus_pct();
  check(bonus_easy == 0, "shell difficulty_credit_bonus_pct starts at 0% on easy");

  const auto rows = shell.difficulty_assist_rows();
  check(rows.size() == 10, "difficulty_assist_rows exposes all 10 retail assist/difficulty rows");

  shell.open(ShellScreen::kPreRace);
  (void)shell.handle_input(ShellNavInput::kTabNext);  // switch to DIFFICULTY tab
  check(shell.prerace_tab() == 1, "PreRace TabNext switches to DIFFICULTY tab");
  shell.navigate_assist_list(ShellNavInput::kUp);
  check(rows.at(shell.assist_list_cursor()).key == "ai_difficulty", "single assist list reaches AI difficulty");
  shell.navigate_assist_list(ShellNavInput::kRight);
  check(shell.assists().ai_difficulty == 3 && shell.prerace_tab() == 1, "difficulty adjustment preserves tab");
  shell.navigate_assist_list(ShellNavInput::kLeft);
  shell.navigate_assist_list(ShellNavInput::kDown);
  check(shell.assists().ai_difficulty == 1 && shell.assist_list_cursor() == 0, "return to first assist");

  // Step Steering (Assisted->Normal->Simulation), Shifting (Auto->Manual->Manual+Clutch),
  // Damage (None->Cosmetic->Simulation), Rewind (On->Off), AI Difficulty (Easy to Insane).
  check(shell.step_assist_setting("steering_mode", +1), "step steering -> Normal");
  check(shell.assists().steering_mode == SteeringAssistMode::kNormal, "steering is Normal");
  const int bonus_norm_steer = shell.difficulty_credit_bonus_pct();
  check(bonus_norm_steer == bonus_easy + 10, "Normal steering adds +10% CR");

  check(shell.step_assist_setting("steering_mode", +1), "step steering -> Simulation");
  check(shell.assists().steering_mode == SteeringAssistMode::kSimulation, "steering is Simulation");
  check(shell.difficulty_credit_bonus_pct() == bonus_easy + 20, "Simulation steering adds +20% CR");

  check(shell.step_assist_setting("shifting_mode", +1), "step shifting -> Manual");
  check(shell.step_assist_setting("shifting_mode", +1), "step shifting -> Manual+Clutch");
  check(shell.assists().shifting_mode == ShiftingMode::kManualWithClutch && !shell.assists().auto_shift,
        "shifting is Manual+Clutch with auto_shift=false");

  check(shell.step_assist_setting("damage_mode", +1), "step damage -> Cosmetic");
  check(shell.step_assist_setting("damage_mode", +1), "step damage -> Simulation");
  check(shell.assists().damage_mode == DamageMode::kSimulation, "damage is Simulation");

  check(shell.step_assist_setting("rewind_enabled", +1), "toggle rewind Off");
  check(!shell.assists().rewind_enabled, "rewind is Off (+20% CR)");

  for (int k = 0; k < 3; ++k) {
    check(shell.step_assist_setting("ai_difficulty", +1), "advance AI difficulty");
  }
  check(shell.assists().ai_difficulty == 6, "Insane uses the Pro simulation tier");
  check(shell.difficulty_credit_bonus_pct() == 85, "steering, shifting, rewind and opponent terms only");
  // Render PreRace Difficulty tab at 1280x720 and 2560x1440 to verify clean HiDPI parity.
  ui::List pre720, pre1440;
  shell.render(pre720, 1280, 720, "CASTELLETTO", "2014 Lamborghini Huracan");
  shell.render(pre1440, 2560, 1440, "CASTELLETTO", "2014 Lamborghini Huracan");
  check(pre720.items().size() >= 30 && pre720.items().size() == pre1440.items().size(),
        "PreRace DIFFICULTY tab renders cleanly with 720p/1440p parity");

  shell.sync_progression(185400, 9, 94200);
  check(shell.credits() == 185400 && shell.driver_level() == 9 && shell.driver_xp() == 94200,
        "sync_progression updates shell credits, level, and XP");
  check(shell.set_car_owned_by_media("LAM_Huracan_14", false) && !shell.catalog_car(0)->owned,
        "set_car_owned_by_media toggles ownership to false");
  check(shell.set_car_owned_by_media("LAM_Huracan_14", true) && shell.catalog_car(0)->owned &&
            shell.fitted_upgrades().fitted_engine_swap_id == 777,
        "set_car_owned_by_media preserves fitted upgrades when toggling ownership");
}

}  // namespace

int main() {
  using namespace carview;

  // -------------------------------------------------------------------------
  // 1. DrivingAssistsConfig::to_vehicle_assists() & native delegation
  // -------------------------------------------------------------------------
  {
    // Easy preset: Assisted braking, Assisted steering, TCS+STM on, Automatic, Damage None, Rewind On, AI 0.
    const auto easy = DrivingAssistsConfig::assists_preset("easy");
    const drive::VehicleAssists easy_va = easy.to_vehicle_assists();
    check(easy_va.braking == 0, "easy preset maps autobrake -> braking=0 (Assisted)");
    check(easy_va.steering == 0 && easy_va.engine_steer_assist, "easy preset maps Assisted steering -> steering=0");
    check(easy_va.traction_control && easy_va.stability_control, "easy preset maps TCS+STM on");
    check(easy_va.shifting == 0 && easy.auto_shift, "easy preset maps Automatic -> shifting=0");
    check(!easy.to_damage_mods_baseline().mechanical_damage, "easy damage kNone -> mechanical_damage=false");
    check(difficulty_credit_bonus_pct(easy) == 0, "easy preset full difficulty CR bonus is 0%");

    // Normal preset: ABS On, Normal steering, TCS on, STM off, Automatic, Cosmetic damage, Rewind On, AI 3.
    const auto normal = DrivingAssistsConfig::assists_preset("normal");
    const drive::VehicleAssists norm_va = normal.to_vehicle_assists();
    check(norm_va.braking == 1, "normal preset maps ABS On -> braking=1");
    check(norm_va.steering == 1 && !norm_va.engine_steer_assist, "normal preset maps Normal steering -> steering=1");
    check(norm_va.traction_control && !norm_va.stability_control, "normal preset maps TCS on, STM off");
    check(norm_va.shifting == 0, "normal preset maps Automatic -> shifting=0");
    check(normal.damage_mode == DamageMode::kCosmetic && !normal.to_damage_mods_baseline().mechanical_damage,
          "normal preset damage kCosmetic -> mechanical_damage=false");
    check(normal.ai_difficulty == 3 && normal.rewind_enabled,
          "normal preset defaults AI=3 (Above Average) & Rewind On");

    // Sim preset: ABS Off, Simulation steering, TCS/STM off, Manual+Clutch, Simulation damage, Rewind Off.
    const auto sim = DrivingAssistsConfig::assists_preset("sim");
    const drive::VehicleAssists sim_va = sim.to_vehicle_assists();
    check(sim_va.braking == 2, "sim preset maps ABS Off -> braking=2");
    check(sim_va.steering == 2 && !sim_va.engine_steer_assist, "sim preset maps Simulation steering -> steering=2");
    check(!sim_va.traction_control && !sim_va.stability_control, "sim preset maps TCS/STM off");
    check(sim_va.shifting == 2 && !sim.auto_shift,
          "sim preset maps Manual+Clutch -> shifting=2 and syncs auto_shift=false");
    check(sim.to_damage_mods_baseline().mechanical_damage && sim.to_damage_mods_baseline().sputter_full_rate,
          "sim preset damage kSimulation -> mechanical_damage=true");
    check(difficulty_credit_bonus_pct(sim) > difficulty_credit_bonus_pct(normal) + 50,
          "sim preset awards substantially higher credit bonus % than normal");

    // Manual (without clutch) sync check.
    DrivingAssistsConfig manual_cfg = normal;
    manual_cfg.set_shifting_mode(ShiftingMode::kManual);
    check(!manual_cfg.auto_shift && manual_cfg.to_vehicle_assists().shifting == 1,
          "set_shifting_mode(kManual) syncs auto_shift=false and maps shifting=1");
    manual_cfg.set_auto_shift(true);
    check(manual_cfg.shifting_mode == ShiftingMode::kAutomatic && manual_cfg.to_vehicle_assists().shifting == 0,
          "set_auto_shift(true) restores kAutomatic and maps shifting=0");

    // Verify apply_driving_assists() does NOT fake ABS/TCS/STM brake or throttle cuts
    // when drive::Vehicle has been configured via vehicle.set_assists(cfg.to_vehicle_assists())!
    drive::CarParams params{};
    drive::Vehicle veh(params);
    veh.set_assists(normal.to_vehicle_assists());
    veh.launch({0.0, 0.25, 0.0}, 0.0, 32.0);
    auto pose = veh.pose();
    pose.wheels[0].slip_ratio = -1.45;  // heavy brake lockup slip
    pose.wheels[0].contact = true;
    pose.wheels[2].slip_ratio = 1.50;  // heavy rear wheelspin slip
    pose.wheels[2].contact = true;
    veh.set_pose(pose);

    drive::Input in{};
    in.throttle = 1.0;
    in.brake = 1.0;
    in.steer = 0.0;
    const AssistTelemetry tel = apply_driving_assists(normal, veh, nullptr, in);
    check(std::fabs(in.throttle - 1.0) < 1e-9,
          "apply_driving_assists does NOT apply fake TCS throttle cuts when Vehicle::set_assists is wired");
    check(std::fabs(in.brake - 1.0) < 1e-9,
          "apply_driving_assists does NOT apply fake ABS brake cuts when Vehicle::set_assists is wired");
    check(!tel.abs_active && !tel.tcs_active,
          "telemetry reflects real Vehicle abs_active/tcs_active flags instead of fake slip hacks");

    // Steering conditioning: Simulation is strict 1:1 at high speed; Normal/Assisted taper smoothly.
    const float sim_hi = shape_analog_steer_for_mode(0.6f, 70.0, static_cast<int>(SteeringAssistMode::kSimulation));
    const float sim_lo = shape_analog_steer_for_mode(0.6f, 5.0, static_cast<int>(SteeringAssistMode::kSimulation));
    const float norm_hi = shape_analog_steer_for_mode(0.6f, 70.0, static_cast<int>(SteeringAssistMode::kNormal));
    const float asst_hi = shape_analog_steer_for_mode(0.6f, 70.0, static_cast<int>(SteeringAssistMode::kAssisted));
    check(std::fabs(sim_hi - sim_lo) < 1e-5f && sim_hi > norm_hi,
          "Simulation steering delivers raw 1:1 unattenuated steering independent of speed");
    check(asst_hi > 0.0f && asst_hi < norm_hi,
          "Assisted steering attenuates more strongly at high speed than Normal steering");

    drive::Vehicle fast_sim_veh(params);
    fast_sim_veh.set_assists(sim.to_vehicle_assists());
    fast_sim_veh.launch({0.0, 0.25, 0.0}, 0.0, 65.0);
    drive::Input sim_steer_in{};
    sim_steer_in.steer = 0.5;
    (void)apply_driving_assists(sim, fast_sim_veh, nullptr, sim_steer_in);
    check(std::fabs(sim_steer_in.steer - 0.5) < 1e-9,
          "apply_driving_assists leaves Simulation steering 1:1 untouched at 65 m/s");

    // Manual+Clutch passes shifts through natively without assist gating.
    drive::Input gate_in{};
    gate_in.shift = +1;
    gate_in.clutch = 0.0;
    const AssistTelemetry gate_tel = apply_driving_assists(sim, fast_sim_veh, nullptr, gate_in);
    check(!gate_tel.clutch_gated && gate_in.shift == +1, "Manual+Clutch passes shift natively");

    drive::Input allow_in{};
    allow_in.shift = +1;
    allow_in.clutch = 0.90;
    const AssistTelemetry allow_tel = apply_driving_assists(sim, fast_sim_veh, nullptr, allow_in);
    check(!allow_tel.clutch_gated && allow_in.shift == +1 && std::fabs(allow_in.clutch - 0.90) < 1e-6,
          "Manual+Clutch passes shift and clutch pedal cleanly when clutch is pressed");

    // Edge-triggered Rewind controls in MultiGameInputHost.
    MultiGameInputHost host;
    MultiGameControlActions act{};
    SDL_Event ev{};
    ev.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    ev.gbutton.button = SDL_GAMEPAD_BUTTON_NORTH;  // Y
    host.handle_event(ev, act, false);
    check(act.rewind_trigger, "gamepad Y triggers rewind_trigger");

    ev.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;  // A
    host.handle_event(ev, act, false);
    check(act.rewind_confirm, "gamepad A triggers rewind_confirm");

    ev.gbutton.button = SDL_GAMEPAD_BUTTON_EAST;  // B
    host.handle_event(ev, act, false);
    check(act.rewind_cancel, "gamepad B triggers rewind_cancel");

    MultiGameControlActions kb_act{};
    ev.type = SDL_EVENT_KEY_DOWN;
    ev.key.repeat = false;
    ev.key.scancode = SDL_SCANCODE_BACKSPACE;
    host.handle_event(ev, kb_act, false);
    check(kb_act.rewind_trigger, "keyboard Backspace triggers rewind_trigger");

    ev.key.scancode = SDL_SCANCODE_RETURN;
    host.handle_event(ev, kb_act, false);
    check(kb_act.rewind_confirm, "keyboard Enter triggers rewind_confirm");

    ev.key.scancode = SDL_SCANCODE_ESCAPE;
    host.handle_event(ev, kb_act, false);
    check(kb_act.rewind_cancel, "keyboard Esc triggers rewind_cancel");
  }

  // -------------------------------------------------------------------------
  // 2. Forza Step-Back Rewind State Machine & RewindAuxSnapshot
  // -------------------------------------------------------------------------
  {
    drive::CarParams params{};
    drive::FlatGround ground(0.0);
    drive::MotorsportTuning tune{};

    MultiGameRewindBuffer rewind(MultiGameRewindBuffer::kMaxHistoryFrames);  // 60 s capacity
    check(rewind.rewind_flow_state() == RewindFlowState::kInactive && !rewind.is_rewinding_or_preview(),
          "rewind flow starts kInactive");

    std::vector<drive::Vehicle> cars;
    cars.emplace_back(params);
    cars.emplace_back(params);
    std::vector<drive::ConsumablesState> cons(2);
    drive::init_consumables(cons[0], params, tune, 55.0);
    drive::init_consumables(cons[1], params, tune, 55.0);
    std::vector<drive::PitStopController> pits(2);

    // Record 12.0 s @ 20 Hz = 241 frames (t = 0.00 .. 12.00 s).
    constexpr int kTotalFrames = 241;
    RewindAuxSnapshot last_aux{};
    for (int f = 0; f < kTotalFrames; ++f) {
      const double t = f * 0.05;
      cars[0].launch({0.0, 0.25, t * 30.0}, 0.0, 30.0);
      cars[1].launch({4.0, 0.25, 10.0 + t * 26.0}, 0.02, 26.0);
      cons[0].fuel_liters = std::max(5.0, 55.0 - t * 0.4);

      RewindAuxSnapshot aux{};
      aux.race_timer_s = t;
      aux.current_lap = (t >= 6.0) ? 2u : 1u;
      aux.current_checkpoint = static_cast<uint32_t>(t * 2.0);
      aux.race_position = (t >= 8.0) ? 1u : 2u;
      aux.clean_lap = (t < 10.0);
      aux.race_state_bytes = {static_cast<uint8_t>(f & 0xFF), static_cast<uint8_t>((f >> 8) & 0xFF), 0xA5};
      aux.skill_chain_points = t * 1000.0;
      aux.skill_chain_multiplier = 1.0 + std::floor(t / 3.0);
      aux.skill_chain_timer_s = 5.0 - std::fmod(t, 4.0);
      aux.road_ai_version = 7u;
      aux.road_ai_blob = {static_cast<uint8_t>(0x10 + (f % 200)), 0x42, 0x99};
      aux.h2h_active = true;
      aux.h2h_elapsed_s = t;
      aux.h2h_distance_remaining_m = std::max(0.0, 1000.0 - t * 30.0);
      aux.h2h_rival_id = 42u;
      aux.showcase_active = true;
      aux.showcase_elapsed_s = t * 0.9;
      aux.active_event_id = 104;
      last_aux = aux;

      rewind.record(t, cars, cons, pits, aux);
    }
    check(rewind.frame_count() == kTotalFrames, "recorded 241 frames (12.0 s @ 20 Hz)");
    check(std::fabs(rewind.newest_time_s() - 12.0) < 1e-4, "newest_time_s is 12.0 s");
    const double live_z0 = cars[0].position().z;

    // First Y press: step back 4.0 s (12.0 -> 8.0 s) over ~0.65 s.
    check(rewind.begin_rewind_step(4.0), "first Y press enters kRewindingStep");
    check(rewind.rewind_flow_state() == RewindFlowState::kRewindingStep && rewind.is_rewinding_or_preview(),
          "state is kRewindingStep after first Y");

    // Step halfway (~0.30 s): still in kRewindingStep and moving smoothly backward.
    for (int i = 0; i < 18; ++i) {
      check(rewind.step_rewind_flow(1.0 / 60.0), "step_rewind_flow active mid-step");
    }
    check(rewind.rewind_flow_state() == RewindFlowState::kRewindingStep, "still kRewindingStep at 0.30 s");
    check(rewind.current_scrub_time_s() < 11.5 && rewind.current_scrub_time_s() > 8.5,
          "mid-animation scrub time lies smoothly between 8.0 s and 12.0 s");

    // Finish the remaining ~0.40 s -> pauses cleanly at kPausedPreview at 8.0 s!
    for (int i = 0; i < 25; ++i) {
      (void)rewind.step_rewind_flow(1.0 / 60.0);
    }
    check(rewind.rewind_flow_state() == RewindFlowState::kPausedPreview,
          "transitions to kPausedPreview after ~0.65 s reverse playback");
    check(std::fabs(rewind.current_scrub_time_s() - 8.0) < 0.06, "first Y chunk lands at ~8.0 s (12 - 4)");
    check(rewind.preview_vehicle_states().size() == 2 &&
              std::fabs(rewind.preview_vehicle_states()[0].position().z - 240.0) < 2.5,
          "preview_vehicle_states shows car at ~8.0 s pose (z=240 m)");
    check(std::fabs(rewind.preview_aux_snapshot().race_timer_s - 8.0) < 0.1 &&
              std::fabs(rewind.preview_aux_snapshot().skill_chain_points - 8000.0) < 100.0,
          "preview_aux_snapshot reflects ~8.0 s race timer & skill chain");
    check(rewind.rewind_progress_01() > 0.60f && rewind.rewind_progress_01() < 0.72f,
          "rewind_progress_01 ~0.67 after first 4 s chunk of 12 s");

    // Second Y press while in kPausedPreview: step back another 4.0 s (8.0 -> 4.0 s)!
    check(rewind.begin_rewind_step(4.0), "second Y press in kPausedPreview starts second 4 s chunk");
    check(rewind.rewind_flow_state() == RewindFlowState::kRewindingStep, "re-enters kRewindingStep");
    for (int i = 0; i < 45; ++i) {
      (void)rewind.step_rewind_flow(1.0 / 60.0);
    }
    check(rewind.rewind_flow_state() == RewindFlowState::kPausedPreview, "second chunk finishes at kPausedPreview");
    check(std::fabs(rewind.current_scrub_time_s() - 4.0) < 0.06, "second Y chunk lands at ~4.0 s (12 - 8)");
    check(std::fabs(rewind.preview_vehicle_states()[0].position().z - 120.0) < 2.5,
          "preview car pose at ~4.0 s (z=120 m)");
    check(rewind.preview_aux_snapshot().current_lap == 1u && rewind.preview_aux_snapshot().clean_lap,
          "preview_aux_snapshot restored lap 1 & clean_lap=true at 4.0 s");

    // Press B (cancel_rewind): restores pre-rewind live snapshot (~12.0 s) & preserves full 241 frames!
    std::vector<drive::Vehicle> out_cars;
    std::vector<drive::ConsumablesState> out_cons;
    std::vector<drive::PitStopController> out_pits;
    RewindAuxSnapshot out_aux{};
    double out_time = 0.0;
    rewind.cancel_rewind(out_cars, out_cons, out_pits, out_time, &out_aux);
    check(rewind.rewind_flow_state() == RewindFlowState::kInactive && !rewind.is_rewinding_or_preview(),
          "cancel_rewind returns kInactive");
    check(rewind.frame_count() == kTotalFrames, "cancel_rewind preserves all 241 frames");
    check(std::fabs(out_time - 12.0) < 1e-4 && std::fabs(out_cars[0].position().z - live_z0) < 0.25,
          "cancel_rewind restores exact pre-rewind live pose");
    check(out_aux.race_state_bytes == last_aux.race_state_bytes && out_aux.road_ai_blob == last_aux.road_ai_blob &&
              out_aux.current_lap == 2u && !out_aux.clean_lap,
          "cancel_rewind restores exact pre-rewind RewindAuxSnapshot bytes & blobs");

    // Now step back twice again (12 -> 8 -> 4 s) and press A (confirm_resume): commits & truncates future!
    check(rewind.begin_rewind_step(4.0), "re-enter rewind step 1");
    for (int i = 0; i < 45; ++i) (void)rewind.step_rewind_flow(1.0 / 60.0);
    check(rewind.begin_rewind_step(4.0), "re-enter rewind step 2");
    for (int i = 0; i < 45; ++i) (void)rewind.step_rewind_flow(1.0 / 60.0);

    RewindAuxSnapshot committed_aux{};
    double committed_time = 0.0;
    check(rewind.confirm_resume(out_cars, out_cons, out_pits, committed_time, &committed_aux),
          "confirm_resume commits rewound snapshot");
    check(rewind.rewind_flow_state() == RewindFlowState::kInactive && !rewind.is_rewinding_or_preview(),
          "confirm_resume returns kInactive");
    check(std::fabs(committed_time - 4.0) < 0.06, "confirm_resume committed ~4.0 s sim time");
    check(rewind.frame_count() < 100 && std::fabs(rewind.newest_time_s() - committed_time) < 1e-5,
          "confirm_resume truncates future frames after 4.0 s");
    check(committed_aux.current_lap == 1u && committed_aux.clean_lap && committed_aux.road_ai_version == 7u &&
              committed_aux.road_ai_blob.size() == 3u && committed_aux.h2h_active &&
              committed_aux.h2h_rival_id == 42u && committed_aux.showcase_active &&
              committed_aux.active_event_id == 104 &&
              std::fabs(committed_aux.showcase_elapsed_s - committed_time * 0.9) < 0.1,
          "confirm_resume restores complete RewindAuxSnapshot (race, skill, road AI, H2H, showcase)");

    // Step committed vehicle forward with physics to ensure zero NaN/instability.
    drive::Input fwd{};
    fwd.throttle = 0.6;
    out_cars[0].step(fwd, ground);
    check(std::isfinite(out_cars[0].position().z), "confirmed vehicle steps cleanly forward");
  }

  // -------------------------------------------------------------------------
  // 3. MultiGameShell Upgrades/Conversion Swaps, dirty_physics_rebuild & Assists
  // -------------------------------------------------------------------------
  {
    MultiGameShell shell;
    shell.init("fh2", "FH2", /*start_credits=*/250000, /*start_level=*/5, /*start_xp=*/12000);
    shell.set_catalog_cars(make_test_cars());
    shell.open(ShellScreen::kUpgrades);
    check(shell.active_screen() == ShellScreen::kUpgradeTuning && ShellScreen::kUpgrades == ShellScreen::kUpgradeTuning,
          "ShellScreen::kUpgrades aliases kUpgradeTuning cleanly");
    check(!shell.dirty_physics_rebuild(), "dirty_physics_rebuild starts false");

    // Populate real catalog upgrades + conversion swaps via set_available_upgrades(...).
    std::vector<ShellUpgradeOption> db_opts = {
        {UpgradeCategory::kIntake, 1, 5001, "STREET AIR FILTER", "High-flow panel intake", 1200, 6, 1.03, 0.0, 1.0, -1,
         -1, -1, false},
        {UpgradeCategory::kAntiRollBars, 1, 5002, "RACE ANTI-ROLL BARS", "Adjustable sway bars", 2100, 7, 1.0, -2.0,
         1.0, -1, -1, -1, false},
        {UpgradeCategory::kTransmission, 1, 5003, "RACE 7-SPEED GEARBOX", "Tunable close-ratio gears", 4800, 11, 1.0,
         -5.0, 1.0, -1, -1, -1, false},
        {UpgradeCategory::kDifferential, 1, 5004, "RACE 2-WAY DIFF", "Adjustable accel/decel lock", 3200, 8, 1.0, 0.0,
         1.0, -1, -1, -1, false},
        {UpgradeCategory::kClutch, 1, 5005, "RACE TWIN-PLATE CLUTCH", "Ultra-fast shift engagement", 2600, 6, 1.0, -3.0,
         1.0, -1, -1, -1, false},
        {UpgradeCategory::kEngineSwap, 1, 9001, "6.5L V12 SWAP", "Racing V12 conversion", 42000, 48, 1.28, 12.0, 1.0,
         -1, -1, 777, true},
        {UpgradeCategory::kDrivetrainSwap, 1, 9010, "RWD CONVERSION", "Rear-wheel drive conversion", 15000, 12, 1.0,
         -35.0, 1.0, 0, -1, -1, true},
        {UpgradeCategory::kDrivetrainSwap, 2, 9011, "AWD CONVERSION", "All-wheel drive conversion", 22000, 24, 1.0,
         45.0, 1.0, 2, -1, -1, true},
        {UpgradeCategory::kAspirationSwap, 1, 9020, "TWIN-TURBO CONVERSION", "Twin-scroll turbo kit", 28000, 36, 1.22,
         18.0, 1.0, -1, 1, -1, true},
    };
    shell.set_available_upgrades(db_opts);
    check(shell.available_upgrades().size() == db_opts.size(), "set_available_upgrades stores catalog options");

    const uint64_t cr0 = shell.credits();
    const int pi0 = shell.active_car_pi();
    check(shell.buy_or_install_upgrade(UpgradeCategory::kIntake), "installs catalog Intake upgrade");
    check(shell.dirty_physics_rebuild(), "upgrade purchase sets dirty_physics_rebuild");
    check(shell.consume_dirty_physics_rebuild() && !shell.dirty_physics_rebuild(),
          "consume_dirty_physics_rebuild returns true and clears flag");
    check(shell.credits() == cr0 - 1200, "catalog Intake deducts exact 1,200 CR");
    check(shell.active_car_pi() == pi0 + 6, "catalog Intake adds exact +6 PI");
    check(shell.fitted_upgrades().part_ids[static_cast<size_t>(UpgradeCategory::kIntake)] == 5001,
          "fitted_upgrades records DB part_id 5001");

    // Install Engine Swap (6.5L V12, id=777, 42,000 CR) & AWD Drivetrain Swap (level 2, 22,000 CR) & Twin-Turbo Swap.
    const uint64_t cr1 = shell.credits();
    check(shell.buy_or_install_upgrade(UpgradeCategory::kEngineSwap), "Engine Swap install succeeds");
    check(shell.consume_dirty_physics_rebuild(), "Engine Swap sets dirty_physics_rebuild");
    check(shell.credits() == cr1 - 42000, "Engine Swap deducts 42,000 CR");
    check(shell.fitted_upgrades().fitted_engine_swap_id == 777, "fitted_engine_swap_id recorded as 777");

    const uint64_t cr2 = shell.credits();
    check(shell.install_conversion_swap(UpgradeCategory::kDrivetrainSwap, 2), "AWD Drivetrain Swap install succeeds");
    check(shell.consume_dirty_physics_rebuild(), "Drivetrain Swap sets dirty_physics_rebuild");
    check(shell.credits() == cr2 - 22000, "AWD Drivetrain Swap deducts 22,000 CR");
    check(shell.fitted_upgrades().fitted_drivetrain_swap == 2, "fitted_drivetrain_swap recorded as AWD (2)");

    check(shell.buy_or_install_upgrade(UpgradeCategory::kAspirationSwap), "Aspiration Swap install succeeds");
    check(shell.consume_dirty_physics_rebuild(), "Aspiration Swap sets dirty_physics_rebuild");
    check(shell.fitted_upgrades().fitted_aspiration_swap == 1, "fitted_aspiration_swap recorded as Turbo (1)");

    // Navigate Upgrade tab through conversion swaps & Tuning tab through expanded sliders -> dirty_physics_rebuild!
    shell.set_upgrade_cursor(static_cast<size_t>(UpgradeCategory::kDrivetrainSwap));
    {
      ui::List upg_swap_ui;
      shell.render(upg_swap_ui, 1280, 720, "CASTELLETTO", "2014 Lamborghini Huracan");
      check(upg_swap_ui.items().size() >= 30, "scrolled Upgrade Shop with conversion swaps renders cleanly");
    }

    shell.set_upgrade_tab(1);
    shell.set_tuning_cursor(7);  // Camber Front (expanded slider)
    const double cam0 = shell.tuning().camber_front_deg;
    const ShellStepResult tune_res = shell.handle_input(ShellNavInput::kRight);
    check(tune_res.apply_tuning && tune_res.dirty_physics_rebuild && shell.dirty_physics_rebuild(),
          "expanded tuning slider adjustment sets dirty_physics_rebuild");
    check(shell.tuning().camber_front_deg > cam0, "expanded tuning slider updates camber_front_deg");
    shell.clear_dirty_physics_rebuild();

    test_assist_settings(shell);
  }

  if (g_fail == 0) {
    std::printf("PASS: carview_wave_d_assists_rewind_test (Assists, Step-Back Rewind & Upgrades/Swaps)\n");
    return 0;
  }
  std::fprintf(stderr, "FAILED: %d check(s) failed\n", g_fail);
  return 1;
}
