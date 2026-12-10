#include "titles/fh2/fh2_director.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "race/route_grid_builder.h"
#include "runtime/game_session.h"
#include "runtime/open_world_traffic_host.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_async_save.h"
#include "titles/fh2/fh2_freeroam_activities.h"
#include "titles/fh2/fh2_gps_checkpoints.h"

namespace carview {

namespace {
const Fh2SessionDirector* g_arrival_vo_dir = nullptr;
bool g_arrival_vo_triggered = false;
}  // namespace

using shift::core::upper_ascii;

RewindAuxSnapshot Fh2SessionDirector::build_rewind_aux(const GameSession& s) const {
  return build_fh2_rewind_aux(s.sys.racing_line, s.sys.director, skill_chain_, s.sim_elapsed_sec, h2h_, showcase_dir_);
}

void Fh2SessionDirector::record_rewind_sidecar(GameSession& s, double vfx_time) {
  rewind_sidecar_.record(
      vfx_time, capture_fh2_rewind_sidecar(vfx_time, s.sys.racing_line, s.sys.director, s.sys.brains,
                                           traffic_host_.get(), h2h_, skill_chain_, showcase_dir_.elapsed_sec()));
}

void Fh2SessionDirector::capture_pre_rewind_sidecar(GameSession& s, double vfx_time) {
  skill_sampling_.reset();
  rewind_sidecar_.capture_pre_rewind(capture_fh2_rewind_sidecar(vfx_time, s.sys.racing_line, s.sys.director,
                                                                s.sys.brains, traffic_host_.get(), h2h_, skill_chain_,
                                                                showcase_dir_.elapsed_sec()));
}

void Fh2SessionDirector::restore_rewind_sidecar_at(GameSession& s, double time_s, bool truncate_after) {
  restore_fh2_rewind_sidecar(rewind_sidecar_.find_nearest(time_s), s.sys.racing_line, s.sys.director, s.sys.brains,
                             traffic_host_.get(), h2h_, skill_chain_);
  if (cancel_fh2_speed_zone_on_rewind(fh2_session_.get())) {
    board_toast_timer_ = 3.0f;
    board_toast_title_ = "SPEED ZONE CANCELLED";
    board_toast_detail_ = "REWIND USED IN SPEED ZONE";
  }
  if (truncate_after) rewind_sidecar_.truncate_after(time_s);
}

void Fh2SessionDirector::restore_pre_rewind_sidecar(GameSession& s) {
  restore_fh2_rewind_sidecar(rewind_sidecar_.pre_rewind(), s.sys.racing_line, s.sys.director, s.sys.brains,
                             traffic_host_.get(), h2h_, skill_chain_);
  (void)cancel_fh2_speed_zone_on_rewind(fh2_session_.get());
}

void Fh2SessionDirector::reset_rewind_sidecar(GameSession& /*s*/) {
  rewind_sidecar_.clear();
  skill_sampling_.reset();
  h2h_.cancel();
  if (traffic_host_) traffic_host_->set_hidden_drivatar(-1);
  if (fh2_session_ && fh2_session_->navigation().gps_navigator().guidance().dest_label == "H2H Finish")
    fh2_session_->navigation().clear_gps();
  if (board_toast_title_.starts_with("HEAD-TO-HEAD VS ")) board_toast_timer_ = 0.0f;
}

void Fh2SessionDirector::sync_assists(GameSession& s) {
  if (s.sys.assists_cfg.damage_mode != DamageMode::kSimulation)
    h2h_rival_sim_damage_ = s.sys.assists_cfg.to_damage_mods_baseline();
  if (traffic_host_)
    traffic_host_->set_difficulty_scale(std::clamp(0.75 + 0.005 * double(s.sys.assists_cfg.ai_difficulty), 0.7, 1.5));
}

const traffic::Roads* Fh2SessionDirector::active_roads_for_surface() const {
  return (fh2_session_ && fh2_session_->navigation().ready()) ? &fh2_session_->navigation().roads() : nullptr;
}

void Fh2SessionDirector::get_extra_contact_rival(drive::Vehicle*& out_veh, std::array<float, 3>& out_extents,
                                                 void*& out_dmg_mods) {
  out_veh = h2h_.active() ? h2h_.rival_vehicle() : nullptr;
  out_extents = h2h_rival_extents_;
  out_dmg_mods = &h2h_rival_sim_damage_;
}

void Fh2SessionDirector::on_tod_hour_changed(double hour) {
  if (fh2_session_) {
    fh2_session_->navigation().set_hour(hour);
    fh2_session_->set_tod_hour(float(hour));
  }
}

bool Fh2SessionDirector::is_driving_input_blocked(const GameSession& /*s*/) const {
  if (garage_flow_.is_active()) return true;
  if (race_ui_flow_.phase != Fh2RaceFlowPhase::kNone && race_ui_flow_.phase != Fh2RaceFlowPhase::kRacing) return true;
  return boot_flow_.enabled() && boot_flow_.is_blocking_driving();
}

bool Fh2SessionDirector::override_player_drive_input(GameSession& s, const drive::Input& raw_in, drive::Input& out_in) {
  if (!arrival_handoff_active_ || !boot_flow_.enabled() ||
      boot_flow_.controller().stage() != shift::games::fh2::Fh2FlowStage::kHuracanArrivalDrive ||
      s.sys.vehicles.empty()) {
    return false;
  }
  constexpr double kArrivalHandoffMaxS = 9.0;
  if (raw_in.throttle > 0.08 || raw_in.brake > 0.08 || raw_in.handbrake || std::fabs(raw_in.steer) > 0.15 ||
      arrival_handoff_elapsed_s_ >= kArrivalHandoffMaxS) {
    arrival_handoff_active_ = false;
    return false;
  }
  arrival_handoff_elapsed_s_ += drive::Vehicle::kStep;
  const drive::Vehicle& v = *s.sys.vehicles[0];
  const drive::Vec3 p = v.position();
  const drive::Vec3 fwd3 = drive::rotate(v.orientation(), {0.0, 0.0, 1.0});
  const double flen = std::hypot(fwd3.x, fwd3.z);
  const double fx = (flen > 1e-4) ? (fwd3.x / flen) : 0.0;
  const double fz = (flen > 1e-4) ? (fwd3.z / flen) : 1.0;

  double steer = 0.0, curv = 0.0;
  const traffic::Roads* roads_ptr = active_roads_for_surface();
  if (roads_ptr && !roads_ptr->roads().empty()) {
    const auto& fest = shift::games::fh2::Fh2FlowController::kFestivalDestinationHub;
    std::vector<Fh2GpsPathSample> path;
    double unused_phase = 0.0;
    bool used_roads = false;
    sample_fh2_nav_forward_chain(roads_ptr, p, fx, fz, true, fest[0], fest[2], 90.0, 4.0, path, unused_phase,
                                 used_roads);
    Fh2GpsPathSample tgt_near{}, tgt_far{};
    if (used_roads && eval_fh2_path_at_s(path, 12.0, tgt_near)) {
      const auto rgt = traffic::right_of(fx, fz);
      auto signed_angle_to = [&](const Fh2GpsPathSample& t) {
        const double dx = t.x - p.x;
        const double dz = t.z - p.z;
        return std::atan2(dx * rgt[0] + dz * rgt[1], std::max(1.0, dx * fx + dz * fz));
      };
      const double a_near = signed_angle_to(tgt_near);
      const double a_far = eval_fh2_path_at_s(path, 38.0, tgt_far) ? signed_angle_to(tgt_far) : a_near;
      steer = std::clamp(a_near * 3.8 + (a_far - a_near) * 1.4, -1.0, 1.0);
      curv = std::max(std::fabs(a_near), std::fabs(a_far));
    }
  }
  // Match retail FH2's Castelletto arrival pace (~158 km/h in Gear 3) with smooth pre-handoff coast.
  constexpr double kArrivalCruiseMps = 44.0;
  const double bend = std::max(0.0, curv - 0.16);
  const double target_mps = std::clamp(kArrivalCruiseMps / (1.0 + 1.10 * bend), 32.0, kArrivalCruiseMps);
  const double spd = v.velocity().x * fx + v.velocity().z * fz;
  const bool pre_handoff_coast = (arrival_handoff_elapsed_s_ >= kArrivalHandoffMaxS - 0.5) || (bend > 0.04);
  out_in = drive::Input{};
  out_in.steer = steer;
  if (!pre_handoff_coast && spd < target_mps) {
    out_in.throttle = std::clamp(0.45 + (target_mps - spd) * 0.16, 0.0, 0.70);
  } else if (bend > 0.12 && spd > target_mps + 2.5) {
    out_in.brake = std::clamp((spd - target_mps - 2.5) * 0.12, 0.0, 0.65);
  }
  return true;
}

void Fh2SessionDirector::pre_step_field(GameSession& s, float /*dt_sec*/) {
  if (const auto* event = showcase_dir_.active_event(); showcase_dir_.active() && event && fh2_session_ &&
                                                        s.mode_lo != "showcase" && s.cfg->showcase_name.empty() &&
                                                        !fh2_session_->showcase_unlocked(event->event_id)) {
    showcase_dir_.reset();
    s.sys.gpu_host.clear_showcase_pgeo_model();
    board_toast_timer_ = 4.0f;
    board_toast_title_ = "SHOWCASE LOCKED";
    board_toast_detail_ = "PROGRESS THROUGH THE HORIZON ROAD TRIP TO UNLOCK";
  }
  if (h2h_.rival_vehicle() && (garage_flow_.is_active() || showcase_dir_.active())) s.reset_rewind_all();
  if (s.sys.assists_cfg.damage_mode != DamageMode::kSimulation)
    h2h_rival_sim_damage_ = s.sys.assists_cfg.to_damage_mods_baseline();
  if (s.sys.racing_line && race_ui_flow_.phase == Fh2RaceFlowPhase::kCountdown &&
      s.sys.director.phase() == race::RacePhase::kPreRace)
    s.sys.director.start_countdown(10.0);
  const bool in_arrival = boot_flow_.enabled() &&
                          boot_flow_.controller().stage() == shift::games::fh2::Fh2FlowStage::kHuracanArrivalDrive &&
                          !boot_flow_.is_blocking_driving();
  if (g_arrival_vo_dir != this) g_arrival_vo_dir = this, g_arrival_vo_triggered = false;
  if (!in_arrival) {
    g_arrival_vo_triggered = false;
  } else if (!g_arrival_vo_triggered && audio_bridge_.fh2_active()) {
    g_arrival_vo_triggered = true;
    if (!audio_bridge_.play_radio_vo_subsound(83u, 0.34f)) (void)audio_bridge_.play_radio_vo_subsound(82u, 0.34f);
  }
}

void Fh2SessionDirector::step_extra_vehicles(GameSession& s, float dt_sec) {
  if (!s.showroom_mode && h2h_.active() && !s.sys.vehicles.empty())
    h2h_.step(double(dt_sec), *s.sys.ground, *s.sys.vehicles[0]);
}

bool Fh2SessionDirector::is_traffic_suppressed(const GameSession& s) const {
  return s.showroom_mode || garage_flow_.is_in_workshop_bay() || race_ui_flow_.phase != Fh2RaceFlowPhase::kNone ||
         (boot_flow_.enabled() && boot_flow_.is_blocking_driving()) || car_meet_active_ || showcase_dir_.active() ||
         showdown_.active || (fh2_session_ && fh2_session_->championship().is_active()) || s.total_cars > 1u;
}

void Fh2SessionDirector::start_race_green_flag(GameSession& s) {
  champ_stage_awarded_ = champ_next_stage_ready_ = race_ui_flow_.crossed_start_line = false;
  race_ui_flow_.race_clock_s = race_ui_flow_.lap_clock_s = 0.0;
  s.prev_player_lap = 1u, s.prev_player_lap_s = s.player_last_lap_s = 0.0;
  if (s.sys.racing_line) s.sys.director.start_countdown(0.0);
  std::string title = race_ui_flow_.event_title.empty() ? "CITADEL CIRCUIT" : race_ui_flow_.event_title;
  uint32_t laps = (s.sys.racing_line && s.sys.racing_line->is_closed_circuit()) ? 3u : 1u;
  uint64_t base_cr = 15000u;
  uint32_t base_xp = 2500u;
  if (fh2_session_ && fh2_session_->championship().is_active()) {
    if (const auto* stg = fh2_session_->championship().current_stage()) {
      if (!stg->name.empty()) title = stg->name;
      if (stg->laps > 0 && s.sys.racing_line && s.sys.racing_line->is_closed_circuit())
        laps = uint32_t(std::clamp(stg->laps, 1, 10));
      if (stg->base_credits > 0) base_cr = uint64_t(stg->base_credits);
      if (stg->base_xp > 0) base_xp = uint32_t(stg->base_xp);
    }
  }
  s.sys.race_flow.start_race(title, laps, base_cr, base_xp, /*countdown=*/false);
  if (!s.sys.vehicles.empty()) s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]), s.sys.drive_cam.reset();
  s.sys.has_vehicle_poses_before = false;
  s.reset_rewind_all();
}

void Fh2SessionDirector::abort_race_to_freeroam(GameSession& s) {
  if (fh2_session_) fh2_session_->championship().cancel();
  champ_stage_awarded_ = champ_next_stage_ready_ = has_race_start_line_ = false;
  race_ui_flow_ = {};
  s.sys.race_flow.reset();
  s.sys.director = {};
  s.sys.racing_line = nullptr;
  s.sys.grid.clear();
  s.sys.brains.clear();
  s.sys.owt_provider.reset();
  s.total_cars = 1u;
  if (s.sys.vehicles.size() > 1u) {
    s.sys.vehicles.resize(1u);
    auto trim1 = [](auto&... vs) { ((vs.size() > 1u ? vs.resize(1u) : void()), ...); };
    trim1(s.car_asset_indices, s.car_media_names, s.sys.car_paints, s.sys.car_half_extents,
          s.sys.car_offroad_front_grip, s.sys.car_offroad_rear_grip, s.sys.car_offroad_power, s.sys.car_sim_damage,
          s.sys.consumables, s.sys.pit_ctrls, s.sys.field_fx, s.sys.grid_class_tiers);
  }
  if (s.smash_world_loaded) s.smash_world.set_active_route(0);
  if (s.backend && s.backend->active_route() != 0) {
    drain_fh2_async_world_for_teleport(s);
    s.backend->set_active_route(0);
    if (s.backend->update_streaming(pre_race_freeroam_pos_[0], pre_race_freeroam_pos_[2], 500.0)) {
      if (const drive::Ground* cg = s.backend->collision().ground()) s.sys.ground = cg;
    }
    size_t ntris = 0, ntex = 0;
    std::string werr;
    (void)s.sys.gpu_host.upload_world(*s.backend, s.mat_profile, nullptr, s.vfs, ntris, ntex, werr);
    s.uploaded_world_gen = s.backend->visual_generation();
  }
  if (has_pre_race_freeroam_tod_) {
    apply_tod_hour(s, pre_race_freeroam_tod_hour_, /*reset_exposure=*/true);
    if (!s.sys.vehicles.empty()) {
      double gy = pre_race_freeroam_pos_[1];
      if (s.backend)
        (void)s.backend->collision().sample_height(pre_race_freeroam_pos_[0], pre_race_freeroam_pos_[2], gy);
      s.sys.vehicles[0]->reset(drive::Vec3{pre_race_freeroam_pos_[0], gy + 0.18, pre_race_freeroam_pos_[2]},
                               pre_race_freeroam_heading_);
      s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
      s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]);
      s.sys.drive_cam.reset();
      s.sys.drive_cam_stepped = s.sys.has_vehicle_poses_before = false;
    }
    has_pre_race_freeroam_tod_ = false;
  }
  repopulate_world_traffic_and_traps(s);
  s.skid_sys.clear();
  s.reset_rewind_all();
}

void Fh2SessionDirector::queue_async_save(const GameSession& s) {
  if (s.cfg->no_save || !fh2_session_ || fh2_session_->state_root().empty()) return;
  if (!async_save_) async_save_ = std::make_unique<Fh2AsyncSaveQueue>();
  async_save_->enqueue(fh2_session_->state_root(), fh2_session_->export_save_state());
}

void Fh2SessionDirector::step_speed_and_roads(GameSession& s) {
  if (!fh2_session_->last_speed_events().empty()) {
    skill_chain_.set_max_multiplier_bonus(float(fh2_session_->progression().perks().skill_chain_multiplier_bonus()));
    bool speed_changed = false;
    for (const auto& sev : fh2_session_->last_speed_events()) {
      if (sev.kind == freeroam::SpeedActivityEvent::kTrapTriggered) {
        speed_trap_flash_timer_ = 0.45f;
        speed_trap_banner_timer_ = 4.2f;
        speed_trap_banner_kmh_ = sev.speed_mph * 1.609344;
        speed_trap_banner_best_kmh_ = std::max(sev.prev_best_mph, sev.speed_mph) * 1.609344;
        speed_trap_banner_pb_ = sev.is_new_pb;
        speed_trap_banner_is_zone_ = false;
        speed_trap_banner_name_ = localize_fh2_speed_camera_name(s, sev.id, 0, false, sev.label);
        trigger_fh2_speed_activity_audio_and_flash(s, sev, speed_traps_, audio_bridge_);
        fh2_session_->progression().add_credits(100, false);
        freeroam_ui_.saving_toast_timer_s = std::max(freeroam_ui_.saving_toast_timer_s, 3.2);
        skill_chain_.award_custom("SpeedTrap", "SPEED TRAP", 1500, 3, s.sim_elapsed_sec);
        speed_changed = true;
      } else if (sev.kind == freeroam::SpeedActivityEvent::kZoneEntered) {
        speed_trap_flash_timer_ = 0.28f;
        trigger_fh2_speed_activity_audio_and_flash(s, sev, speed_traps_, audio_bridge_);
      } else if (sev.kind == freeroam::SpeedActivityEvent::kZoneCompleted) {
        speed_trap_flash_timer_ = 0.45f;
        speed_trap_banner_timer_ = 4.5f;
        speed_trap_banner_kmh_ = sev.speed_mph * 1.609344;
        speed_trap_banner_best_kmh_ = std::max(sev.prev_best_mph, sev.speed_mph) * 1.609344;
        speed_trap_banner_pb_ = sev.is_new_pb;
        speed_trap_banner_is_zone_ = true;
        speed_trap_banner_name_ = localize_fh2_speed_camera_name(s, sev.id, 0, true, sev.label);
        trigger_fh2_speed_activity_audio_and_flash(s, sev, speed_traps_, audio_bridge_);
        fh2_session_->progression().add_credits(100, false);
        freeroam_ui_.saving_toast_timer_s = std::max(freeroam_ui_.saving_toast_timer_s, 3.2);
        skill_chain_.award_custom("SpeedZone", "SPEED ZONE", 2000, 4, s.sim_elapsed_sec);
        speed_changed = true;
      } else if (sev.kind == freeroam::SpeedActivityEvent::kZoneCancelled) {
        board_toast_timer_ = 3.0f;
        board_toast_title_ = "SPEED ZONE FAILED";
        board_toast_detail_ = sev.failed_off_road ? "OFF-ROAD FOR TOO LONG" : "LEFT SPEED ZONE CORRIDOR";
      }
    }
    if (speed_changed) {
      sync_shell_and_map_state(s);
      queue_async_save(s);
    }
  }
  if (!seeded_spawn_roads_ && fh2_session_->collectibles().road_discovery().ready()) {
    seeded_spawn_roads_ = true;
    // Pre-seed starting-area roads for older progressed saves to suppress repeat discovery toasts.
    if (has_preloaded_save_ && preloaded_save_.opening_completed && preloaded_save_.road_discovery_words.empty()) {
      auto& rd = fh2_session_->collectibles().road_discovery();
      (void)rd.update(preloaded_save_.position[0], preloaded_save_.position[2], 180.0, preloaded_save_.position[1]);
      for (const auto& hub : fh2_session_->catalog().hubs) {
        (void)rd.update(hub.position[0], hub.position[2], 140.0, hub.position[1]);
      }
      return;
    }
  }
  if (!fh2_session_->last_road_events().empty()) {
    const auto hs = fh2_session_->hud_summary();
    const auto& last_rev = fh2_session_->last_road_events().back();
    fh2_session_->progression().add_credits(250, false);
    freeroam_ui_.saving_toast_timer_s = std::max(freeroam_ui_.saving_toast_timer_s, 2.5);
    board_toast_timer_ = 3.6f;
    board_toast_title_ =
        "ROAD DISCOVERED  (" + std::to_string(hs.roads_discovered) + " / " + std::to_string(hs.roads_total) + ")";
    const std::string rloc = upper_ascii(s.resolve_localized_text(last_rev.road_name, ""));
    board_toast_detail_ = (rloc.empty() || rloc.rfind("ROAD_", 0) == 0 || rloc.rfind("WAY_", 0) == 0)
                              ? std::string("SOUTHERN EUROPE ROAD NETWORK")
                              : rloc;
    sync_shell_and_map_state(s);
    queue_async_save(s);
  }
  const size_t now_cc_done = fh2_session_->car_challenges().total_completed();
  if (now_cc_done > prev_car_challenges_completed_) {
    const size_t gained = now_cc_done - prev_car_challenges_completed_;
    prev_car_challenges_completed_ = now_cc_done;
    board_toast_timer_ = 4.2f;
    board_toast_title_ = "CAR CHALLENGE COMPLETE!  +" + format_comma_int(int(gained * 1500u)) + " XP";
    board_toast_detail_ = upper_ascii(s.active_car_label) + "  //  " + std::to_string(now_cc_done) + " COMPLETED";
    sync_shell_and_map_state(s);
    queue_async_save(s);
  }
}

void Fh2SessionDirector::step_boards_and_barns(GameSession& s, const drive::Vec3& p_now) {
  const auto& now_smashed = fh2_session_->collectibles().board_smashed_flags();
  const auto& boards = fh2_session_->collectibles().boards();
  if (prev_board_smashed_.size() != now_smashed.size()) {
    prev_board_smashed_ = now_smashed;
  } else {
    bool any_smashed = false;
    for (size_t bi = 0; bi < now_smashed.size() && bi < boards.size(); ++bi) {
      if (now_smashed[bi] == 0 || prev_board_smashed_[bi] != 0) continue;
      prev_board_smashed_[bi] = now_smashed[bi];
      if (handle_fh2_bonus_board_smash(s, *fh2_session_, bi, board_debris_, debris_rng_state_, skill_chain_,
                                       audio_bridge_, board_toast_timer_, board_toast_title_, board_toast_detail_)) {
        any_smashed = true;
      }
    }
    if (any_smashed) {
      sync_shell_and_map_state(s);
      queue_async_save(s);
    }
  }

  const auto& bdefs = fh2_session_->collectibles().barn_defs();
  const auto& bstates = fh2_session_->collectibles().barn_states();
  if (prev_barn_states_.size() != bstates.size()) {
    prev_barn_states_.clear();
    for (const auto& bs : bstates) prev_barn_states_.push_back(bs.state);
  }
  using BSt = shift::games::fh2::Fh2BarnState;
  bool barns_changed = false;
  for (size_t bi = 0; bi < bdefs.size() && bi < bstates.size(); ++bi) {
    const auto& bdef = bdefs[bi];
    auto cur_st = bstates[bi].state;
    const double bdist = std::hypot(p_now.x - bdef.position[0], p_now.z - bdef.position[2]);
    // Only discover barns whose rumour is already unlocked; do not spam rumours from road proximity.
    if (cur_st == BSt::kRumour && bdist < 30.0) {
      if (fh2_session_->collectibles().discover_barn(bdef.id)) {
        (void)fh2_session_->collectibles().begin_barn_restoration(bdef.id);
      }
      cur_st = fh2_session_->collectibles().barn_state(bdef.id);
    }
    if (bi >= prev_barn_states_.size() || cur_st == prev_barn_states_[bi]) continue;
    const auto old_st = prev_barn_states_[bi];
    prev_barn_states_[bi] = cur_st;
    std::string car_lbl = s.resolve_car_label(bdef.car_media);
    if (car_lbl.empty()) car_lbl = bdef.car_name;
    auto push_barn_toast = [&](const char* ttl, std::string dtl) {
      board_toast_timer_ = 4.5f;
      board_toast_title_ = ttl;
      board_toast_detail_ = std::move(dtl);
      barns_changed = true;
    };
    if (static_cast<int>(old_st) < static_cast<int>(BSt::kRumour) && cur_st == BSt::kRumour) {
      if (flow_stage_driven_m_ >= 500.0)
        push_barn_toast("BARN FIND RUMOUR IN AREA", "SEARCH NEARBY BARNS TO DISCOVER A HIDDEN CLASSIC");
    } else if (static_cast<int>(old_st) < static_cast<int>(BSt::kFound) &&
               static_cast<int>(cur_st) >= static_cast<int>(BSt::kFound)) {
      push_barn_toast("BARN FIND DISCOVERED!", car_lbl + "  -  SENT TO HORIZON GARAGE FOR RESTORATION");
    } else if (old_st != BSt::kReady && cur_st == BSt::kReady) {
      push_barn_toast("BARN FIND RESTORED!", car_lbl + "  -  READY TO CLAIM IN GARAGE");
    }
  }
  if (barns_changed) {
    populate_shell_barn_finds(s);
    sync_shell_and_map_state(s);
    queue_async_save(s);
  }
}

void Fh2SessionDirector::step_championship_stage(GameSession& s, const drive::Vec3& p_now) {
  if (intro_active_ && !fh2_session_->opening().is_completed()) {
    if (intro_has_last_pos_) intro_driven_m_ += std::hypot(p_now.x - intro_last_pos_.x, p_now.z - intro_last_pos_.z);
    intro_last_pos_ = p_now;
    intro_has_last_pos_ = true;
    bool arrived = (intro_driven_m_ >= 280.0);
    const auto& fest = shift::games::fh2::Fh2FlowController::kFestivalDestinationHub;
    if (std::hypot(p_now.x - fest[0], p_now.z - fest[2]) <= 350.0) arrived = true;
    if (arrived && !intro_picker_opened_ && !s.cfg->headless && !s.sys.game_shell.is_open()) {
      intro_picker_opened_ = true;
      populate_shell_starter_options(s);
      s.sys.game_shell.open_starter_car_picker();
    }
  }
  if (race_ui_flow_.phase == Fh2RaceFlowPhase::kRacing) {
    race_ui_flow_.race_clock_s += drive::Vehicle::kStep;
    if (!race_ui_flow_.crossed_start_line && has_race_start_line_ && s.sys.has_vehicle_poses_before &&
        !s.sys.vehicle_poses_before.empty()) {
      const auto& prev = s.sys.vehicle_poses_before[0].pos;
      if (race::crossed_start_line_forward(race_start_line_pos_, race_start_line_dir_, {prev.x, prev.z},
                                           {p_now.x, p_now.z}, 26.0)) {
        race_ui_flow_.crossed_start_line = true;
        race_ui_flow_.lap_clock_s = 0.0;
      }
    } else if (race_ui_flow_.crossed_start_line) {
      race_ui_flow_.lap_clock_s += drive::Vehicle::kStep;
    }
  }
  if (!fh2_session_->championship().is_active() || champ_stage_awarded_ || champ_next_stage_ready_ ||
      !s.sys.racing_line) {
    return;
  }
  const auto* rp0 = s.sys.director.racer(0);
  bool stage_fin = (rp0 != nullptr && rp0->finished);
  if (!stage_fin && !s.sys.racing_line->is_closed_circuit() && !s.sys.racing_line->ai_line().points.empty()) {
    const auto& fin_pt = s.sys.racing_line->ai_line().points.back();
    if (std::hypot(p_now.x - double(fin_pt.x), p_now.z - double(fin_pt.z)) <= 35.0) stage_fin = true;
  }
  if (!stage_fin) return;
  const int place = std::clamp(int(rp0 ? rp0->position : 1u), 1, 8);
  std::vector<int> ai_places;
  for (size_t ri = 1; ri < s.total_cars; ++ri) {
    if (const auto* rpi = s.sys.director.racer(ri)) ai_places.push_back(std::clamp(int(rpi->position), 1, 8));
  }
  const std::string stage_title = fh2_session_->championship().current_stage()
                                      ? fh2_session_->championship().current_stage()->name
                                      : fh2_session_->championship().definition().name;
  const int total_stages = std::max(1, int(fh2_session_->championship().total_stages()));
  const auto payout = fh2_session_->complete_championship_stage(place, ai_places);
  champ_stage_awarded_ = true;
  champ_next_stage_ready_ = fh2_session_->advance_championship_stage();
  int64_t bonus_cr = 0;
  int bonus_xp = 0;
  char ctitle[160], cdet[160];
  if (champ_next_stage_ready_) {
    champ_last_completed_stage_ = payout.stage_index + 1;
    std::snprintf(ctitle, sizeof(ctitle), "STAGE %d/%d COMPLETE  //  NEXT STAGE READY", champ_last_completed_stage_,
                  total_stages);
    std::snprintf(cdet, sizeof(cdet), "P%d (+%d PTS, +%s CR, +%s XP) - PRESS [X] OR [ENTER] FOR NEXT STAGE",
                  payout.place, payout.points_awarded, format_comma_int(int(payout.credits)).c_str(),
                  format_comma_int(payout.xp).c_str());
    board_toast_timer_ = 5.5f;
    board_toast_title_ = ctitle;
    board_toast_detail_ = cdet;
  } else {
    const auto outcome = fh2_session_->finalize_championship();
    if (outcome.finished) {
      bonus_cr = outcome.bonus_credits;
      bonus_xp = outcome.bonus_xp;
      std::snprintf(ctitle, sizeof(ctitle),
                    (outcome.trophy_awarded || outcome.won) ? "CHAMPIONSHIP TROPHY WON!  //  P%d (%d PTS)"
                                                            : "CHAMPIONSHIP FINISHED P%d  (%d PTS)",
                    outcome.final_position, outcome.player_points);
      std::snprintf(cdet, sizeof(cdet), "CHAMPIONSHIP BONUS +%s CR  //  +%s XP",
                    format_comma_int(int(outcome.bonus_credits)).c_str(), format_comma_int(outcome.bonus_xp).c_str());
      board_toast_timer_ = 5.5f;
      board_toast_title_ = ctitle;
      board_toast_detail_ = cdet;
    }
  }
  PostRaceSummary sum{};
  sum.event_title = stage_title;
  sum.finish_position = uint32_t(payout.place);
  sum.total_racers = uint32_t(std::max<size_t>(1u, s.total_cars));
  sum.best_lap_s = (rp0 && rp0->best_lap_s > 0.5) ? rp0->best_lap_s : race_ui_flow_.race_clock_s;
  sum.clean_lap = rp0 ? !rp0->dirty_lap : true;
  sum.base_cr = uint64_t(std::max<int64_t>(0, payout.credits + bonus_cr));
  sum.xp_earned = uint32_t(std::max(0, payout.xp + bonus_xp));
  sum.driver_level = uint32_t(std::max(1, fh2_session_->progression().driver_level()));
  for (const auto& st : fh2_session_->championship().standings()) {
    sum.standings_rows.push_back(st.driver_name + " (" + std::to_string(st.total_points) + " PTS)");
  }
  race_ui_flow_.phase = Fh2RaceFlowPhase::kNone;
  s.sys.race_flow.reset();
  s.sys.game_shell.set_post_race(sum);
  if (!s.cfg->headless)
    s.sys.game_shell.open(ShellScreen::kPostRace);
  else if (!champ_next_stage_ready_)
    abort_race_to_freeroam(s);
  populate_shell_career_events(s);
  sync_shell_and_map_state(s);
  queue_async_save(s);
}

void Fh2SessionDirector::step_side_modes(GameSession& s, const drive::Vec3& p_now) {
  const double bl_speed_kmh = std::fabs(s.sys.vehicles[0]->speed()) * 3.6;
  if (fh2_session_->bucket_list().is_active()) {
    bl_was_active_ = true;
    bl_active_id_ = fh2_session_->bucket_list().active_id();
    bl_peak_kmh_ = std::max(bl_peak_kmh_, bl_speed_kmh);
  } else if (bl_was_active_) {
    bl_was_active_ = false;
    const auto bl_st = fh2_session_->bucket_list().status();
    const auto* bdef = fh2_session_->catalog().find_bucket_list(bl_active_id_);
    if (bl_st == shift::games::fh2::Fh2BucketListStatus::kPassed) {
      board_toast_timer_ = 4.5f;
      board_toast_title_ = "BUCKET LIST COMPLETE!";
      board_toast_detail_ = bdef ? (bdef->name + "  -  +" + format_comma_int(int(bdef->reward_credits)) + " CR  //  +" +
                                    format_comma_int(bdef->reward_xp) + " XP")
                                 : std::string("CHALLENGE PASSED  -  CR & XP AWARDED");
      populate_shell_career_events(s);
      sync_shell_and_map_state(s);
      queue_async_save(s);
    } else if (bl_st == shift::games::fh2::Fh2BucketListStatus::kFailed) {
      board_toast_timer_ = 4.0f;
      board_toast_title_ = "BUCKET LIST FAILED";
      board_toast_detail_ = "TIME EXPIRED  -  SELECT FROM HORIZON EVENTS TO RETRY";
    }
  }

  if (h2h_.finished()) {
    const bool won = h2h_.player_won();
    const std::string rival_nm = h2h_.rival_name();
    const int64_t stake = h2h_.stake_cr();
    s.reset_rewind_all();
    if (won) {
      audio_bridge_.trigger_freeroam_stinger(shift::games::fh2::Fh2FreeroamStinger::kH2hVictory);
      fh2_session_->progression().add_credits(stake, true);
      (void)fh2_session_->progression().add_xp(1500, true);
      (void)fh2_session_->progression().record_sponsor_action("h2h", 1);
      sync_shell_and_map_state(s);
      queue_async_save(s);
      board_toast_timer_ = 4.5f;
      board_toast_title_ = "HEAD-TO-HEAD VICTORY!  +" + format_comma_int(int(stake)) + " CR  //  +1,500 XP";
      board_toast_detail_ = "DEFEATED " + rival_nm + " TO THE FINISH LINE";
    } else {
      audio_bridge_.trigger_freeroam_stinger(shift::games::fh2::Fh2FreeroamStinger::kH2hDefeat);
      board_toast_timer_ = 4.0f;
      board_toast_title_ = "HEAD-TO-HEAD DEFEAT";
      board_toast_detail_ = rival_nm + " REACHED THE FINISH FIRST";
    }
  }

  if (showdown_.active) {
    showdown_.elapsed_s += drive::Vehicle::kStep;
    if (std::hypot(p_now.x - showdown_.finish_pos[0], p_now.z - showdown_.finish_pos[2]) <= 30.0) {
      showdown_.active = false;
      map_waypoint_active_ = false;
      fh2_session_->navigation().clear_gps();
      const auto sd_res = fh2_session_->car_meets().complete_showdown(
          showdown_.elapsed_s, fh2_session_->progression().perks().credits_multiplier(),
          fh2_session_->progression().perks().xp_multiplier(),
          fh2_session_->progression().perks().car_meet_perk_active());
      if (sd_res.reward_credits > 0) fh2_session_->progression().add_credits(sd_res.reward_credits, false);
      if (sd_res.reward_xp > 0) (void)fh2_session_->progression().add_xp(sd_res.reward_xp, false);
      board_toast_timer_ = 4.5f;
      board_toast_title_ = sd_res.player_won ? "CAR MEET SHOWDOWN VICTORY!" : "CAR MEET SHOWDOWN FINISHED";
      char sdbuf[160];
      std::snprintf(sdbuf, sizeof(sdbuf), "TIME %.2FS VS %.2FS  //  +%s CR  //  +%s XP", sd_res.player_time_s,
                    sd_res.opponent_time_s, format_comma_int(int(sd_res.reward_credits)).c_str(),
                    format_comma_int(sd_res.reward_xp).c_str());
      board_toast_detail_ = sdbuf;
      sync_shell_and_map_state(s);
      queue_async_save(s);
    }
  }

  if (fnf_active_ && !fh2_session_->fnf_events().empty()) {
    const auto* rp0 = s.sys.racing_line ? s.sys.director.racer(0) : nullptr;
    bool fnf_done = (rp0 != nullptr && rp0->finished);
    if (!fnf_done && fnf_has_finish_ &&
        std::hypot(p_now.x - fnf_finish_pos_[0], p_now.z - fnf_finish_pos_[2]) <= 35.0) {
      fnf_done = true;
    }
    if (fnf_done) {
      fnf_active_ = false;
      fnf_has_finish_ = false;
      map_waypoint_active_ = false;
      fh2_session_->navigation().clear_gps();
      if (fh2_session_->complete_fnf_event(fnf_event_idx_)) {
        const size_t fi = size_t(std::clamp(fnf_event_idx_, 0, int(fh2_session_->fnf_events().size()) - 1));
        const auto& fev = fh2_session_->fnf_events()[fi];
        board_toast_timer_ = 5.0f;
        board_toast_title_ = "FAST & FURIOUS EVENT COMPLETE!  +" + format_comma_int(int(fev.reward_cr)) + " CR";
        board_toast_detail_ = upper_ascii(fev.title) + "  -  HERO CAR AWARDED TO GARAGE";
        sync_garage_ownership_to_shell(s);
        populate_shell_career_events(s);
        sync_shell_and_map_state(s);
        queue_async_save(s);
      }
    }
  }
}

void Fh2SessionDirector::step_skill_bank_and_timers(GameSession& s, const Fh2SkillStepSummary& skill_step,
                                                    float step_dt_f) {
  if (skill_banked_timer_ > 0.0f) skill_banked_timer_ = std::max(0.0f, skill_banked_timer_ - step_dt_f);
  if (skill_step.banked && skill_step.base_score > 0) {
    int xp_awarded = 0, sp_earned = 0;
    int64_t banked_pts = skill_step.total_banked_score;
    if (fh2_session_) {
      const auto bank_res = fh2_session_->progression().bank_skill_chain(
          skill_step.base_score, skill_step.base_multiplier, skill_step.skill_song_active);
      (void)fh2_session_->progression().record_sponsor_action("skills", 1);
      xp_awarded = bank_res.xp_awarded, banked_pts = bank_res.banked_points, sp_earned = bank_res.skill_points_earned;
      sync_shell_and_map_state(s);
      queue_async_save(s);
    } else {
      xp_awarded = std::max(50, int(banked_pts / 10));
    }
    skill_banked_timer_ = 2.5f;
    skill_banked_title_ = "SKILL CHAIN BANKED!  +" + format_comma_int(xp_awarded) + " XP";
    skill_banked_detail_ = format_comma_int(int(banked_pts)) + " SKILL PTS" +
                           (sp_earned > 0 ? ("  -  +" + std::to_string(sp_earned) + " SKILL POINT") : "");
  } else if (skill_step.extra_life_saved) {
    skill_banked_timer_ = 2.4f, skill_banked_title_ = "EXTRA LIFE",
    skill_banked_detail_ = "SKILL CHAIN PROTECTED FROM CRASH";
  } else if (skill_step.chain_lost) {
    skill_banked_timer_ = 2.6f, skill_banked_title_ = "SKILL CHAIN BROKEN",
    skill_banked_detail_ = "HARD COLLISION LOST ACTIVE CHAIN";
  }
  if (speed_trap_flash_timer_ > 0.0f) speed_trap_flash_timer_ = std::max(0.0f, speed_trap_flash_timer_ - step_dt_f);
  if (speed_trap_banner_timer_ > 0.0f) speed_trap_banner_timer_ = std::max(0.0f, speed_trap_banner_timer_ - step_dt_f);
  if (board_toast_timer_ > 0.0f) board_toast_timer_ = std::max(0.0f, board_toast_timer_ - step_dt_f);
  if (fast_travel_banner_timer_ > 0.0f)
    fast_travel_banner_timer_ = std::max(0.0f, fast_travel_banner_timer_ - step_dt_f);
  advance_board_debris(board_debris_, step_dt_f);
}

void Fh2SessionDirector::post_step_field(GameSession& s, bool interactive_player, const drive::Input& /*player_in*/,
                                         float dt_sec, const std::vector<drive::CarContactEvent>& car_contacts) {
  if (s.showroom_mode || s.sys.vehicles.empty()) return;
  if (fh2_session_) shift::games::fh2::Fh2Catalog::set_active_catalog(&fh2_session_->catalog());
  const bool skill_song_active = fh2_session_ && fh2_session_->hud_summary().skill_song_active;
  const auto* racer = s.sys.racing_line ? s.sys.director.racer(0u) : nullptr;
  const bool player_control = interactive_player && !arrival_handoff_active_ && !is_driving_input_blocked(s) &&
                              !s.sys.race_flow.controls_locked();
  const bool eligible =
      driving_skills_eligible(player_control, true, s.sys.racing_line != nullptr,
                              s.sys.director.phase() == race::RacePhase::kRacing, racer && racer->finished);
  if (!eligible) skill_sampling_.reset();
  const Fh2SkillStepSummary skill_step = step_fh2_road_and_skills(
      s.sys.vehicles, s.total_cars, traffic_host_.get(), h2h_, skill_chain_, *s.sys.ground, s.sim_elapsed_sec,
      s.has_tod ? s.tod_clock.tod_sec : s.cfg->hour * 3600.0, is_traffic_suppressed(s), /*reset_ghost_active=*/false,
      s.smash_world_loaded, s.smash_events, car_contacts, fh2_session_.get(), skill_song_active, s.particle_sys,
      eligible ? &skill_sampling_ : nullptr, skills_data_.near_miss.param_b);
  if (fh2_session_ && traffic_host_)
    fh2_session_->set_external_traffic_counts(traffic_host_->traffic_count(), traffic_host_->drivatar_count());
  if (fh2_session_) {
    fh2_session_->step(double(dt_sec), *s.sys.vehicles[0], skill_step.step_skill_delta, skill_step.step_drift_delta,
                       skill_step.step_near_miss_delta, s.player_offroad_intensity > 0.25f, skill_song_active,
                       boot_flow_.is_blocking_driving());
    const drive::Vec3 p_now = s.sys.vehicles[0]->position();
    if (showcase_dir_.active()) showcase_dir_.step(double(dt_sec), {float(p_now.x), float(p_now.y), float(p_now.z)});
    int64_t claimed_cr = 0;
    int claimed_xp = 0;
    if (showcase_dir_.claim_completion(claimed_cr, claimed_xp)) {
      const auto& event = *showcase_dir_.active_event();
      const bool won = showcase_dir_.player_won();
      completed_showcases_.insert(event.id);
      const auto [sc_cr, sc_xp] =
          fh2_session_->complete_showcase(event.event_id, won, event.reward_cr, event.reward_xp);
      if (won) sync_garage_ownership_to_shell(s);
      board_toast_timer_ = 5.2f;
      board_toast_title_ = (won ? "SHOWCASE VICTORY!  //  " : "SHOWCASE COMPLETE  //  ") + upper_ascii(event.title);
      board_toast_detail_ = "+" + format_comma_int(int(sc_cr)) + " CR  //  +" + format_comma_int(sc_xp) + " XP";
      PostRaceSummary sc_sum{};
      sc_sum.event_title = event.title;
      sc_sum.finish_position = won ? 1u : 2u;
      sc_sum.total_racers = 2u;
      sc_sum.best_lap_s = showcase_dir_.elapsed_sec();
      sc_sum.clean_lap = true;
      sc_sum.base_cr = uint64_t(std::max<int64_t>(0, sc_cr));
      sc_sum.xp_earned = uint32_t(std::max(0, sc_xp));
      sc_sum.driver_level = uint32_t(std::max(1, fh2_session_->progression().driver_level()));
      const std::string player = "PLAYER (" + s.active_car_label + ")";
      sc_sum.standings_rows = {
          "1. " + (won ? player : event.rival_vehicle),
          "2. " + (won ? event.rival_vehicle : player),
      };
      s.sys.game_shell.set_post_race(sc_sum);
      populate_shell_career_events(s);
      sync_shell_and_map_state(s);
      queue_async_save(s);
    }
    step_speed_and_roads(s);
    step_boards_and_barns(s, p_now);
    step_championship_stage(s, p_now);
    step_side_modes(s, p_now);
  }
  step_skill_bank_and_timers(s, skill_step, dt_sec);
}

void Fh2SessionDirector::on_post_race_award(GameSession& s, uint32_t /*finish_pos*/, uint32_t /*total_racers*/,
                                            uint64_t /*base_cr*/, uint64_t total_award_cr, uint32_t xp_earned,
                                            bool /*clean_lap*/) {
  if (!fh2_session_) return;
  if (fnf_active_ && !fh2_session_->fnf_events().empty()) {
    fnf_active_ = false;
    fnf_has_finish_ = false;
    (void)fh2_session_->complete_fnf_event(fnf_event_idx_);
    sync_garage_ownership_to_shell(s);
    populate_shell_career_events(s);
  } else if (!champ_stage_awarded_ && !fh2_session_->championship().is_active() && !champ_next_stage_ready_) {
    fh2_session_->progression().add_credits(int64_t(total_award_cr), false);
    (void)fh2_session_->progression().add_xp(int(xp_earned), false);
  }
  sync_shell_and_map_state(s);
  queue_async_save(s);
}

}  // namespace carview
