#include "runtime/game_session.h"

#include <algorithm>
#include <cmath>

#include "audio/multi_title_audio.h"
#include "drive/contact.h"
#include "minimap_hud.h"
#include "race/session.h"
#include "runtime/race_field.h"
#include "runtime/race_trace.h"
#include "runtime/session_damage.h"
#include "wave_d_physics_bridge.h"
#include "world/open_world_async_streamer.h"
#include "world/streaming_policy.h"

namespace carview {

namespace {

void emit_vehicle_skids_and_particles(GameSession& s, size_t i) {
  const auto& veh = *s.sys.vehicles[i];
  const drive::Vec3 cpos = veh.position();
  const drive::Quat crot = veh.orientation();
  const drive::Vec3 cvel = veh.velocity();
  const drive::Vec3 cfwd = drive::rotate(crot, drive::Vec3{0.0, 0.0, 1.0});
  const drive::Vec3 cright = drive::rotate(crot, drive::Vec3{1.0, 0.0, 0.0});
  const drive::Vec3 cup = drive::rotate(crot, drive::Vec3{0.0, 1.0, 0.0});

  world::VehicleVfxInput vfx_in{};
  vfx_in.vehicle_slot = uint32_t(i);
  vfx_in.car_pos = {float(cpos.x), float(cpos.y), float(cpos.z)};
  vfx_in.car_vel = {float(cvel.x), float(cvel.y), float(cvel.z)};
  vfx_in.car_forward = {float(cfwd.x), float(cfwd.y), float(cfwd.z)};
  vfx_in.car_right = {float(cright.x), float(cright.y), float(cright.z)};
  vfx_in.car_up = {float(cup.x), float(cup.y), float(cup.z)};

  const double cur_throttle = veh.applied_throttle();
  const int cur_gear = veh.gear();
  const double cur_rpm = veh.rpm();
  const double redline_rpm = std::max(1000.0, veh.params().redline_rpm);
  vfx_in.norm_rpm = float(cur_rpm / redline_rpm);
  vfx_in.throttle = float(cur_throttle);
  s.vfx_backfire_cd[i] = std::max(0.0f, s.vfx_backfire_cd[i] - float(drive::Vehicle::kStep));
  const bool high_up = (cur_gear > s.prev_vfx_gear[i] && s.prev_vfx_gear[i] >= 1 && cur_rpm > redline_rpm * 0.58);
  const bool high_dn = (cur_gear >= 1 && cur_gear < s.prev_vfx_gear[i] && cur_rpm > redline_rpm * 0.58);
  const bool sharp_lift = (s.prev_vfx_throttle[i] > 0.65 && cur_throttle < 0.15 && cur_rpm > redline_rpm * 0.58);
  vfx_in.upshift_event = high_up;
  vfx_in.backfire_level = (i == 0) ? 2 : 1;
  if ((high_up || high_dn || sharp_lift) && s.vfx_backfire_cd[i] <= 0.0f) {
    vfx_in.audio_backfire_pulses = 1u;
    vfx_in.backfire_level = 3;
    s.vfx_backfire_cd[i] = 0.22f;
  }
  s.prev_vfx_throttle[i] = cur_throttle;
  s.prev_vfx_gear[i] = cur_gear;

  if (i == 0 && !s.showroom_mode && veh.body_contact_force() > 1800.0) {
    const auto& bc = veh.strongest_body_contact();
    if (bc.force > 0.0 && std::isfinite(bc.point.x) && std::isfinite(bc.point.y) && std::isfinite(bc.point.z)) {
      vfx_in.scrape_pos = {float(bc.point.x), float(bc.point.y), float(bc.point.z)};
      vfx_in.scrape_normal = {float(bc.normal.x), float(bc.normal.y), float(bc.normal.z)};
    } else {
      vfx_in.scrape_pos = {float(cpos.x + cfwd.x * 1.9), float(cpos.y + 0.55), float(cpos.z + cfwd.z * 1.9)};
      vfx_in.scrape_normal = {float(-cfwd.x), 0.35f, float(-cfwd.z)};
    }
    vfx_in.scraping = true;
    vfx_in.scrape_should_spark = true;
  }

  const drive::Vec3 tip_l = cpos + drive::rotate(crot, drive::Vec3{-0.45, 0.32, -2.15});
  const drive::Vec3 tip_r = cpos + drive::rotate(crot, drive::Vec3{0.45, 0.32, -2.15});
  vfx_in.exhaust_tips[0] = {float(tip_l.x), float(tip_l.y), float(tip_l.z)};
  vfx_in.exhaust_tips[1] = {float(tip_r.x), float(tip_r.y), float(tip_r.z)};
  vfx_in.exhaust_tip_count = 2;

  const auto& wheels = veh.wheels();
  const auto& radii = veh.params().tyre_radius;
  const std::array<float, 3> surf_n = (cup.y >= 0.45) ? std::array<float, 3>{float(cup.x), float(cup.y), float(cup.z)}
                                                      : std::array<float, 3>{0.0f, 1.0f, 0.0f};
  const float veh_speed_mps = float(std::fabs(veh.speed()));
  for (size_t wi = 0; wi < 4; ++wi) {
    const auto& w = wheels[wi];
    const double wrad = radii[wi];
    const drive::Vec3 wcontact = cpos + drive::rotate(crot, drive::Vec3{w.centre.x, w.centre.y - wrad, w.centre.z});
    const double cs = std::cos(w.steer), sn = std::sin(w.steer);
    const drive::Vec3 wfwd = drive::rotate(crot, drive::Vec3{sn, 0.0, cs});
    const drive::Vec3 wright = drive::rotate(crot, drive::Vec3{cs, 0.0, -sn});

    world::WheelVfxInput wv{};
    wv.grounded = w.contact;
    wv.contact_pos = {float(wcontact.x), float(wcontact.y), float(wcontact.z)};
    wv.surface_normal = surf_n;
    wv.wheel_right = {float(wright.x), float(wright.y), float(wright.z)};
    wv.wheel_forward = {float(wfwd.x), float(wfwd.y), float(wfwd.z)};
    wv.tyre_width_m = (wi < 2) ? 0.24f : 0.28f;
    wv.slip_combined = float(std::hypot(w.slip_ratio, w.slip_angle));
    wv.wheel_speed_mps = float(std::fabs(w.omega * wrad));
    const uint8_t wsurf_id = (w.surface > 0) ? static_cast<uint8_t>(w.surface) : 0u;
    const drive::SurfacePhysicsEntry wsurf =
        s.sys.surface_table.classify_from_ground_material(wsurf_id, s.caps.use_horizon_surface_table);
    const float wheel_dust_w = (i == 0) ? std::max(wsurf.dust_weight, s.player_offroad_intensity) : wsurf.dust_weight;
    wv.surface_index = w.surface;
    wv.surface.skid_r = (wheel_dust_w > 0.35f) ? 86u : 22u;
    wv.surface.skid_g = (wheel_dust_w > 0.35f) ? 72u : 22u;
    wv.surface.skid_b = (wheel_dust_w > 0.35f) ? 54u : 24u;
    wv.surface.skid_a = uint8_t(0.85f * 255.0f);
    wv.surface.skid_texture_index = (wheel_dust_w > 0.35f) ? 1 : 0;
    wv.surface.skid_min_intensity = 0.30f;
    wv.surface.smoke_weight = (wheel_dust_w > 0.35f) ? 0.0f : wsurf.smoke_weight;
    wv.surface.dust_weight = wheel_dust_w;
    vfx_in.wheels[wi] = wv;
    s.skid_sys.update_vehicle_wheel(i, wi, wv, float(s.vfx_time));

    if (i == 0 && wi >= 2u && w.contact && s.player_offroad_intensity > 0.25f && veh_speed_mps > 4.0f) {
      const float side_sign = (wi == 2u) ? -1.0f : 1.0f;
      const std::array<float, 3> roost_pos{wv.contact_pos[0] - float(cfwd.x) * 0.24f, wv.contact_pos[1] + 0.14f,
                                           wv.contact_pos[2] - float(cfwd.z) * 0.24f};
      const std::array<float, 3> roost_dir{
          -float(cfwd.x) * 0.72f + float(cup.x) * 0.65f + float(cright.x) * (0.20f * side_sign),
          -float(cfwd.y) * 0.72f + float(cup.y) * 0.65f + float(cright.y) * (0.20f * side_sign),
          -float(cfwd.z) * 0.72f + float(cup.z) * 0.65f + float(cright.z) * (0.20f * side_sign)};
      const float spd_scale = std::clamp((veh_speed_mps - 4.0f) / 26.0f, 0.25f, 1.45f);
      const float slip_boost = 1.0f + std::clamp(wv.slip_combined * 0.45f, 0.0f, 0.85f);
      const float roost_int = std::clamp(s.player_offroad_intensity * spd_scale * slip_boost, 0.20f, 1.85f);
      s.particle_sys.emit_continuous("offroad_dust", roost_pos, roost_dir, vfx_in.car_vel, float(drive::Vehicle::kStep),
                                     roost_int, 0x4F4646524F414400ULL | uint64_t(wi), wv.contact_pos[1]);
    }
  }
  s.particle_sys.update_vehicle(vfx_in, float(drive::Vehicle::kStep));
}

void step_smashables_for_field(GameSession& s, float step_dt_f) {
  if (!s.smash_world_loaded || s.showroom_mode || s.sys.vehicles.empty()) return;
  s.smash_events.clear();
  s.smash_world.step(*s.sys.vehicles[0], *s.sys.ground, step_dt_f, s.smash_events);
  for (size_t i = 1; i < s.total_cars; ++i) {
    const auto& aiv = *s.sys.vehicles[i];
    const drive::Vec3 ap = aiv.position(), av = aiv.velocity();
    const drive::Quat aq = aiv.orientation();
    const drive::Vec3 af = drive::rotate(aq, drive::Vec3{0.0, 0.0, 1.0});
    const drive::Vec3 ar = drive::rotate(aq, drive::Vec3{1.0, 0.0, 0.0});
    const drive::Vec3 au = drive::rotate(aq, drive::Vec3{0.0, 1.0, 0.0});
    world::SmashVehicleProxy proxy{};
    proxy.pos = {float(ap.x), float(ap.y), float(ap.z)};
    proxy.vel = {float(av.x), float(av.y), float(av.z)};
    proxy.fwd = {float(af.x), float(af.y), float(af.z)};
    proxy.right = {float(ar.x), float(ar.y), float(ar.z)};
    proxy.up = {float(au.x), float(au.y), float(au.z)};
    proxy.half_w = float(aiv.params().size.x * 0.5);
    proxy.half_h = float(aiv.params().size.y * 0.5);
    proxy.half_l = float(aiv.params().size.z * 0.5);
    proxy.mass_kg = float(aiv.params().mass);
    proxy.is_player = false;
    s.smash_world.collide_ai_vehicle(proxy, step_dt_f, s.smash_events);
  }
  for (const auto& ev : s.smash_events) {
    const std::array<float, 3>& fx_pos =
        (ev.impact_pos[0] != 0.0f || ev.impact_pos[1] != 0.0f || ev.impact_pos[2] != 0.0f) ? ev.impact_pos : ev.pos;
    s.particle_sys.spawn_smashable_burst(ev.prop_stem, fx_pos, ev.impulse_vel, ev.surface_type_index,
                                         std::max(ev.closing_speed_mps, 6.0f));
  }
}

void snapshot_vehicle_poses_before(GameSession& s) {
  const size_t n = std::min(s.total_cars, s.sys.vehicles.size());
  s.sys.vehicle_poses_before.resize(n);
  for (size_t i = 0; i < n; ++i) {
    s.sys.vehicle_poses_before[i] = s.sys.vehicles[i]->pose();
  }
  s.sys.has_vehicle_poses_before = (n > 0u);
}

void emit_player_wall_sparks(GameSession& s, float step_dt_f) {
  s.player_wall_spark_cd = std::max(0.0f, s.player_wall_spark_cd - step_dt_f);
  if (s.showroom_mode || s.sys.vehicles.empty() || s.sys.vehicles[0]->body_contact_force() <= 1800.0 ||
      s.player_wall_spark_cd > 0.0f) {
    return;
  }
  const auto& bc = s.sys.vehicles[0]->strongest_body_contact();
  const drive::Vec3 cpos = s.sys.vehicles[0]->position(), cvel = s.sys.vehicles[0]->velocity();
  const drive::Vec3 cfwd = drive::rotate(s.sys.vehicles[0]->orientation(), drive::Vec3{0.0, 0.0, 1.0});
  const bool valid_bc =
      bc.force > 0.0 && std::isfinite(bc.point.x) && std::isfinite(bc.point.y) && std::isfinite(bc.point.z);
  const std::array<float, 3> hit_pos =
      valid_bc ? std::array<float, 3>{float(bc.point.x), float(bc.point.y), float(bc.point.z)}
               : std::array<float, 3>{float(cpos.x + cfwd.x * 1.9), float(cpos.y + 0.55), float(cpos.z + cfwd.z * 1.9)};
  const std::array<float, 3> hit_nrm =
      valid_bc ? std::array<float, 3>{float(bc.normal.x), float(bc.normal.y), float(bc.normal.z)}
               : std::array<float, 3>{float(-cfwd.x), 0.35f, float(-cfwd.z)};
  s.particle_sys.spawn_collision_impact(hit_pos, hit_nrm, {float(cvel.x), float(cvel.y), float(cvel.z)},
                                        std::max(6.0f, float(std::hypot(cvel.x, cvel.z))), /*should_spark=*/true);
  s.player_wall_spark_cd = 0.08f;
}

drive::Input compute_grid_hold_input(const drive::Vehicle& veh, bool countdown_rev) {
  // Hold stationary with service brake above 0.1 (keeps clutch open) and below 0.5 (never Reverse),
  // with zero handbrake so GO! engages in 1 tick while revving toward launch RPM during countdown
  // for authentic grid audio and instant launch bite.
  drive::Input in{};
  in.brake = 0.25;
  in.handbrake = 0.0;
  in.steer = 0.0;
  if (countdown_rev) {
    const auto& vp = veh.params();
    const double target_rpm = std::clamp(vp.launch_rpm * 0.98, 3800.0, vp.redline_rpm * 0.66);
    in.throttle = std::clamp((target_rpm - veh.rpm()) / 1200.0 + 0.22, 0.0, 0.85);
  }
  return in;
}

void apply_grid_hill_start_assist(const GameSession& s, drive::Input& in) {
  if (!s.sys.racing_line || s.sys.director.phase() != race::RacePhase::kRacing ||
      s.sys.director.race_clock_s() >= 1.5) {
    return;
  }
  const auto& veh = *s.sys.vehicles[0];
  if (in.throttle < 0.05 && in.brake < 0.05 && std::fabs(veh.speed()) < 1.2) {
    in.brake = 0.25;
  }
}

void restore_rewind_session(GameSession& s, const RewindWorldFrame& frame) {
  s.sim_elapsed_sec = frame.sim_time_s;
  s.sys.replay_dir.truncate_after(frame.sim_time_s);
  s.sys.car_sim_damage = frame.session.damage;
  if (!s.sys.racing_line || frame.session.race_state.racers.empty()) return;

  s.sys.director.restore_snapshot(frame.session.race_state);
  const size_t n = std::min(s.sys.brains.size(), frame.session.brains.size());
  for (size_t i = 0; i < n; ++i) {
    if (s.sys.brains[i]) s.sys.brains[i]->restore_snapshot(frame.session.brains[i]);
  }
  if (const auto* rp0 = s.sys.director.racer(0)) {
    s.prev_player_lap = rp0->lap;
    s.prev_player_lap_s = rp0->current_lap_s;
  }
}

void record_rewind_and_replay(GameSession& s) {
  auto& sys = s.sys;
  if (s.showroom_mode || sys.vehicles.empty()) return;
  if (sys.rewind_buf.frame_count() == 0) {
    sys.rewind_buf.set_resume_handler([&s](const RewindWorldFrame& frame) { restore_rewind_session(s, frame); });
    sys.replay_dir.set_rewind_buffer(sys.rewind_buf);
  }

  auto vehicles = s.snapshot_vehicles_vec();
  sys.replay_dir.record_frame(s.vfx_time, vehicles);
  RewindWorldFrame::SessionState session;
  if (sys.rewind_buf.will_record(s.vfx_time)) {
    session.damage = sys.car_sim_damage;
    if (sys.racing_line) {
      session.race_state = sys.director.capture_snapshot();
      session.brains.reserve(sys.brains.size());
      for (const auto& brain : sys.brains) {
        session.brains.push_back(brain ? brain->capture_snapshot() : race::AiBrainSnapshot{});
      }
    }
  }
  const RewindAuxSnapshot aux = s.title->build_rewind_aux(s);
  if (sys.rewind_buf.record(s.vfx_time, std::move(vehicles), sys.consumables, sys.pit_ctrls, aux, std::move(session))) {
    s.title->record_rewind_sidecar(s, s.vfx_time);
  }
}

}  // namespace

void GameSession::update_field_fx(float dt_sec) {
  if (sys.field_fx.size() < total_cars) sys.field_fx.resize(total_cars);
  const float cur_hr = float(has_tod ? tod_clock.hour() : cfg->hour);
  for (size_t i = 0; i < total_cars && i < sys.vehicles.size() && i < sys.consumables.size(); ++i) {
    const float fb = float(0.5 * (sys.consumables[i].tyres[0].brake_temp_c + sys.consumables[i].tyres[1].brake_temp_c));
    const float rb = float(0.5 * (sys.consumables[i].tyres[2].brake_temp_c + sys.consumables[i].tyres[3].brake_temp_c));
    sys.field_fx[i] =
        MultiGameCameraRig::update_vehicle_effects(sys.field_fx[i], *sys.vehicles[i], fb, rb, cur_hr, dt_sec);
  }
}

void GameSession::sync_post_rewind_state(bool final_transition, double& sim_accum, double cam_dt) {
  if (backend && backend->kind() == world::WorldKind::kOpenWorld && !sys.vehicles.empty()) {
    const drive::Vec3 p = sys.vehicles[0]->position();
    double gy = 0.0;
    if (!backend->collision().sample_height(p.x, p.z, gy)) {
      world::OpenWorldCollisionSnapshot snap;
      const double col_radius = world::detect_streaming_policy().collision_radius_m;
      if (backend->gather_collision_snapshot_async(p.x, p.z, col_radius, snap) && snap.valid &&
          backend->commit_collision_snapshot(std::move(snap))) {
        sys.ground = backend->collision().ground();
      }
    }
  }
  if (const auto* rp0 = sys.racing_line ? sys.director.racer(0) : nullptr) {
    prev_player_lap = rp0->lap;
    prev_player_lap_s = rp0->current_lap_s;
  }
  render_pose_alpha = 1.0f;
  if (final_transition) {
    skid_sys.break_all();
    have_prev_player_rpm = false;
    player_rpm_rate = 0.0;
    sim_accum = 0.0;
    sys.has_vehicle_poses_before = false;
    if (!sys.vehicles.empty()) {
      sys.drive_cam.snap_interpolation();
      sys.drive_cam.step_substep(*sys.vehicles[0], sys.ground, drive::Vehicle::kStep);
      sys.drive_cam_stepped = true;
    }
    return;
  }
  if (!sys.vehicles.empty()) {
    sys.drive_cam.step_substep(*sys.vehicles[0], sys.ground, cam_dt);
    sys.drive_cam_stepped = true;
  }
}

void GameSession::step_field(bool interactive_player, const drive::Input& player_in) {
  const float step_dt_f = float(drive::Vehicle::kStep);
  const bool sim_damage_enabled = (sys.assists_cfg.damage_mode == DamageMode::kSimulation);
  if (!sim_damage_enabled) {
    std::fill(sys.car_sim_damage.begin(), sys.car_sim_damage.end(), sys.assists_cfg.to_damage_mods_baseline());
  }
  title->pre_step_field(*this, step_dt_f);
  if (sys.racing_line) sync_race_director_and_brains(sys.director, sys.brains, sys.assists_cfg.ai_difficulty, true);
  const traffic::Roads* roads_ptr = title->active_roads_for_surface();
  std::vector<const drive::Vehicle*> const_ptrs(total_cars);
  for (size_t i = 0; i < total_cars; ++i) const_ptrs[i] = sys.vehicles[i].get();
  snapshot_vehicle_poses_before(*this);

  const bool grid_hold_locked = sys.race_flow.controls_locked() || title->is_driving_input_blocked(*this) ||
                                (sys.racing_line && (sys.director.phase() == race::RacePhase::kPreRace ||
                                                     sys.director.phase() == race::RacePhase::kCountdown));
  const bool countdown_rev =
      sys.racing_line && (sys.director.phase() == race::RacePhase::kCountdown || sys.race_flow.controls_locked());

  for (size_t i = 0; i < total_cars; ++i) {
    drive::Input in{};
    if (grid_hold_locked) {
      in = (i == 0 && interactive_player && sys.racing_line)
               ? race::countdown_grid_input(countdown_rev ? player_in : drive::Input{})
               : compute_grid_hold_input(*sys.vehicles[i], countdown_rev);
      if (i == 0 && title->apply_parking_brake()) in.handbrake = true;
    } else if (i == 0 && interactive_player) {
      if (!title->override_player_drive_input(*this, player_in, in)) in = player_in;
      apply_grid_hill_start_assist(*this, in);
      sys.last_assist_tel = apply_driving_assists(sys.assists_cfg, *sys.vehicles[0], sys.racing_line, in);
    } else if (i < sys.brains.size() && sys.brains[i]) {
      in = sys.brains[i]->compute_input(i, *sys.vehicles[i], const_ptrs, &sys.consumables[i], &sys.pit_ctrls[i],
                                        drive::Vehicle::kStep);
      if (i == 0) sys.last_assist_tel = apply_driving_assists(sys.assists_cfg, *sys.vehicles[0], sys.racing_line, in);
    } else {
      in.throttle = 0.85;
    }
    if (!sys.pit_in_spline.empty() && sys.pit_ctrls[i].state != drive::PitState::kOnTrack) {
      drive::Input pit_in{};
      if (sys.pit_ctrls[i].step(*sys.vehicles[i], sys.consumables[i], sys.tuning, sys.pit_in_spline, sys.pit_out_spline,
                                drive::Vehicle::kStep, pit_in)) {
        in = pit_in;
      }
    }
    if (sys.handling_policy.enable_drafting && total_cars > 1) {
      sys.vehicles[i]->set_draft(drive::compute_field_draft(i, const_ptrs));
    }
    if (i == 0) sys.vehicles[0]->set_assists(sys.assists_cfg.to_vehicle_assists());
    apply_offroad_surface_mods_to_vehicle(
        *sys.vehicles[i], sys.surface_table, sys.consumables[i], sys.handling_policy,
        (i < sys.car_sim_damage.size()) ? sys.car_sim_damage[i] : drive::Vehicle::DamageMods{}, sim_damage_enabled,
        caps.use_horizon_surface_table, roads_ptr,
        (i < sys.car_offroad_front_grip.size()) ? sys.car_offroad_front_grip[i] : 1.0,
        (i < sys.car_offroad_rear_grip.size()) ? sys.car_offroad_rear_grip[i] : 1.0,
        (i < sys.car_offroad_power.size()) ? sys.car_offroad_power[i] : 1.0,
        (i == 0) ? &player_offroad_intensity : nullptr, (i == 0) ? &player_audio_surface : nullptr);
    if (smash_world_loaded && !showroom_mode) {
      const drive::Vec3 v0 = sys.vehicles[i]->velocity();
      const world::SmashableGround sm_ground(*sys.ground, smash_world, std::sqrt(drive::dot(v0, v0)));
      sys.vehicles[i]->step(in, sm_ground);
    } else {
      sys.vehicles[i]->step(in, *sys.ground);
    }
    drive::step_consumables(sys.consumables[i], *sys.vehicles[i], sys.tuning, sys.handling_policy,
                            drive::Vehicle::kStep);
  }

  title->step_extra_vehicles(*this, step_dt_f);
  vfx_time += drive::Vehicle::kStep;
  sim_elapsed_sec = vfx_time;
  update_field_fx(step_dt_f);

  const size_t vfx_car_count = std::min(total_cars, size_t(8));
  for (size_t i = 0; i < vfx_car_count; ++i) emit_vehicle_skids_and_particles(*this, i);
  emit_player_wall_sparks(*this, step_dt_f);
  step_smashables_for_field(*this, step_dt_f);

  std::vector<drive::CarContactEvent> car_contacts;
  drive::Vehicle* extra_rival = nullptr;
  std::array<float, 3> extra_extents{};
  void* extra_dmg_ptr = nullptr;
  title->get_extra_contact_rival(extra_rival, extra_extents, extra_dmg_ptr);
  const auto* player = sys.racing_line ? sys.director.racer(0) : nullptr;
  resolve_obb_multi_car_contacts(sys.vehicles, total_cars, sys.car_half_extents, sys.car_sim_damage, extra_rival,
                                 extra_extents, static_cast<drive::Vehicle::DamageMods*>(extra_dmg_ptr),
                                 sim_damage_enabled, particle_sys, car_contacts,
                                 player && player->recovery.non_contact_s > 0);
  if (sys.damage_host && !sys.vehicles.empty()) {
    if (sys.damage_host->count() < total_cars) sys.damage_host->resize(total_cars, sys.assists_cfg.damage_mode);
    sys.damage_host->apply_car_contacts(car_contacts, sys.vehicles, sys.assists_cfg.damage_mode, sim_elapsed_sec,
                                        sys.car_sim_damage);
    if (!sys.car_sim_damage.empty()) {
      sys.damage_host->step_player(drive::Vehicle::kStep, *sys.vehicles[0], player_offroad_intensity > 0.2f,
                                   sys.assists_cfg.damage_mode, sys.car_sim_damage[0]);
    }
  }
  if (sys.racing_line) {
    sys.director.step(const_ptrs, drive::Vehicle::kStep);
    trace_race_step(sys.director, const_ptrs, car_contacts);
    if (!showroom_mode) recover_race_field(*this);
  }
  title->post_step_field(*this, interactive_player, player_in, step_dt_f, car_contacts);
  record_rewind_and_replay(*this);
  if (!showroom_mode && !sys.vehicles.empty() && !title->is_driving_input_blocked(*this)) {
    sys.drive_cam.step_substep(*sys.vehicles[0], sys.ground, drive::Vehicle::kStep);
    sys.drive_cam_stepped = true;
  }
  if (!showroom_mode && !sys.vehicles.empty()) {
    const drive::Vec3 p_emit = sys.vehicles[0]->position();
    particle_sys.update_world_emitters({float(p_emit.x), float(p_emit.y), float(p_emit.z)}, float(tod_clock.hour()),
                                       step_dt_f);
  }
  particle_sys.step(step_dt_f, {1.0f, 0.0f, 0.0f}, 1.5f);
}

audio::LiveAudioTelemetry GameSession::build_live_audio_telemetry(bool handbrake_override) const {
  audio::LiveAudioTelemetry atel{};
  if (sys.vehicles.empty()) return atel;
  atel.rpm = sys.vehicles[0]->rpm();
  atel.redline_rpm = sys.vehicles[0]->params().redline_rpm;
  atel.throttle = sys.vehicles[0]->applied_throttle();
  atel.brake = sys.vehicles[0]->shaped_input().brake;
  atel.speed_mps = std::fabs(sys.vehicles[0]->speed());
  atel.collision_impulse = sys.vehicles[0]->body_contact_force();
  atel.gear = sys.vehicles[0]->gear();
  atel.surface = player_audio_surface;
  atel.handbrake = handbrake_override || sys.vehicles[0]->shaped_input().handbrake;
  atel.active_aero = !sys.field_fx.empty() ? sys.field_fx[0].active_aero_deploy : 0.0f;
  double max_slip = 0.0;
  for (const auto& w : sys.vehicles[0]->wheels()) max_slip = std::max(max_slip, std::hypot(w.slip_ratio, w.slip_angle));
  atel.slip_mag = std::min(2.5, max_slip);
  atel.offroad_surface_01 = std::clamp(player_offroad_intensity, 0.0f, 1.0f);
  title->augment_audio_telemetry(*this, atel);
  return atel;
}

std::vector<MinimapCarMarker> GameSession::build_minimap_markers() const {
  std::vector<MinimapCarMarker> markers;
  markers.reserve(total_cars + 24u);
  for (size_t i = 0; i < total_cars && i < sys.vehicles.size(); ++i) {
    const drive::Vec3 p = sys.vehicles[i]->position();
    const drive::Vec3 fwd = drive::rotate(sys.vehicles[i]->orientation(), {0.0, 0.0, 1.0});
    const double hdg = std::atan2(fwd.x, fwd.z);
    const uint32_t col = (i == 0) ? ui::rgba(255, 224, 64, 255) : ui::rgba(220, 76, 56, 255);
    markers.push_back(MinimapCarMarker{p.x, p.z, hdg, col, i == 0});
  }
  title->append_minimap_markers(*this, markers);
  return markers;
}

}  // namespace carview
