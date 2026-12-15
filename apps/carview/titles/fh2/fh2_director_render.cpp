#include "titles/fh2/fh2_director.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "audio/multi_title_audio.h"
#include "minimap_hud.h"
#include "runtime/game_session.h"
#include "runtime/gps_checkpoints.h"
#include "runtime/open_world_traffic_host.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_parity_hooks.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "ui.h"
#include "ui/ui4_hud_session_adapter.h"
#include "ui/ui4_hud_widgets.h"
#include "ui/ui4_retail_internal.h"

namespace carview {

namespace {

using shift::core::upper_ascii;

void append_road_car_pose(const drive::CarParams& base_params, const drive::Vec3& ppos, const drive::Vec3& pos,
                          const drive::Quat& ori, double steer_angle, double wheel_spin, bool braking, size_t asset_idx,
                          const std::array<float, 3>& paint, bool night_lights, std::vector<GpuCarPose>& poses) {
  const double dx = pos.x - ppos.x;
  const double dz = pos.z - ppos.z;
  if (dx * dx + dz * dz > 360.0 * 360.0) return;

  GpuCarPose p{};
  p.position = pos;
  p.orientation = ori;
  p.asset_index = asset_idx;
  p.paint = paint;
  const float spin_f = float(wheel_spin);
  const float steer_f = float(steer_angle);
  for (size_t wi = 0; wi < 4; ++wi) {
    p.wheels[wi].local_centre = {float(base_params.wheel_centres[wi].x), float(base_params.wheel_centres[wi].y),
                                 float(base_params.wheel_centres[wi].z)};
    p.wheels[wi].steer_rad = (wi < 2) ? steer_f : 0.0f;
    p.wheels[wi].spin_rad = spin_f;
    p.wheels[wi].radius = float(base_params.tyre_radius[wi]);
    p.wheels[wi].right_side = (wi == 1 || wi == 3);
  }
  p.steer_wheel_rad = steer_f * 2.2f;
  p.headlights_on = night_lights;
  p.brake_lights_on = braking;
  p.reverse_lights_on = false;
  p.is_cockpit_view = false;
  poses.push_back(p);
}

void publish_fh2_world_props(GameSession& s, const shift::games::fh2::Fh2OpenWorldSession& sess,
                             const shift::games::fh2::Fh2ShowcaseDirector& showcase_dir, bool has_festival_anchor,
                             const std::array<float, 3>& festival_anchor, float festival_anchor_heading,
                             const drive::Vec3& ppos) {
  std::vector<BonusBoardPose> visible_boards;
  const auto& boards = sess.catalog().bonus_boards;
  const auto& smashed = sess.collectibles().board_smashed_flags();
  for (size_t bi = 0; bi < boards.size(); ++bi) {
    if (bi < smashed.size() && smashed[bi] != 0) continue;
    const double bx = boards[bi].position[0], bz = boards[bi].position[2];
    if ((bx - ppos.x) * (bx - ppos.x) + (bz - ppos.z) * (bz - ppos.z) > 300.0 * 300.0) continue;
    double gy = boards[bi].position[1], hit_y = 0.0;
    if (s.backend->collision().sample_height(bx, bz, hit_y)) gy = hit_y;
    const float yaw = (std::fabs(boards[bi].yaw_rad) > 1e-4) ? float(boards[bi].yaw_rad)
                                                             : std::fmod(float(boards[bi].id) * 1.13f, 6.2831853f);
    visible_boards.push_back(BonusBoardPose{
        {float(bx), float(gy), float(bz)}, yaw, boards[bi].kind == shift::games::fh2::Fh2BonusBoardKind::kFastTravel});
  }
  s.sys.gpu_host.set_bonus_boards(visible_boards);

  // Real disc .pvsz Festival scenery streams directly; keep procedural placeholder banners cleared.
  if (has_festival_anchor) {
    s.sys.gpu_host.set_festival_banners({});
  }

  if (!showcase_dir.active()) {
    if (s.sys.gpu_host.has_showcase_pgeo_model()) s.sys.gpu_host.clear_showcase_pgeo_model();
    s.sys.gpu_host.set_showcase_rival(ShowcaseRivalGpuPose{});
    return;
  }
  const auto rpose = showcase_dir.rival_pose();
  const auto* sev = showcase_dir.active_event();
  const drive::Vec3 pfwd = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  const float player_yaw = std::atan2(float(pfwd.x), float(pfwd.z));
  ShowcaseRivalGpuPose sr{};
  sr.active = true;
  const bool rpose_valid = std::isfinite(rpose.pos[0]) && std::isfinite(rpose.pos[1]) && std::isfinite(rpose.pos[2]) &&
                           (std::fabs(rpose.pos[0]) > 1e-3f || std::fabs(rpose.pos[2]) > 1e-3f);
  const double rdist_xz = rpose_valid ? std::hypot(double(rpose.pos[0]) - ppos.x, double(rpose.pos[2]) - ppos.z) : 1e9;
  if (rpose_valid && rdist_xz <= 450.0) {
    const float fwd_proj =
        (rpose.pos[0] - float(ppos.x)) * float(pfwd.x) + (rpose.pos[2] - float(ppos.z)) * float(pfwd.z);
    const float lead_boost = (fwd_proj < 48.0f) ? (48.0f - fwd_proj) : 0.0f;
    sr.position = {rpose.pos[0] + float(pfwd.x) * lead_boost, rpose.pos[1], rpose.pos[2] + float(pfwd.z) * lead_boost};
    if (sev && sev->slug == "train") {
      sr.position[0] += float(pfwd.z) * 16.0f;
      sr.position[2] -= float(pfwd.x) * 16.0f;
      double gy = double(sr.position[1]);
      if (s.backend->collision().sample_height(double(sr.position[0]), double(sr.position[2]), gy))
        sr.position[1] = float(gy);
    } else {
      sr.position[1] = std::min(sr.position[1], float(ppos.y) + 16.0f);
    }
    sr.yaw_rad = std::isfinite(rpose.yaw_rad) ? rpose.yaw_rad : player_yaw;
    sr.pitch_rad = std::isfinite(rpose.pitch_rad) ? rpose.pitch_rad : 0.0f;
    sr.roll_rad = std::isfinite(rpose.roll_rad) ? rpose.roll_rad : 0.0f;
  } else {
    const float alt_off = (sev && sev->slug == "train") ? 0.0f : 10.8f;
    sr.position = {float(ppos.x) + float(pfwd.x) * 76.0f,
                   float(ppos.y) + alt_off + ((alt_off > 0.0f) ? (std::sin(float(s.vfx_time) * 0.9f) * 1.1f) : 0.0f),
                   float(ppos.z) + float(pfwd.z) * 76.0f};
    sr.yaw_rad = player_yaw + 0.12f;
    sr.pitch_rad = -0.05f + rpose.pitch_rad * 0.20f;
    sr.roll_rad = (alt_off > 0.0f) ? (0.18f * std::sin(float(s.vfx_time) * 0.8f)) : 0.0f;
  }
  sr.scale = (sev && sev->rival_scale > 0.1f) ? std::clamp(sev->rival_scale * 0.45f, 1.0f, 3.0f) : 1.15f;
  s.sys.gpu_host.set_showcase_rival(sr);
}

}  // namespace

void Fh2SessionDirector::on_after_car_swap(GameSession& s, std::string_view media_name) {
  if (traffic_host_) {
    const int pi = s.sys.game_shell.active_car_pi();
    if (pi >= 100) traffic_host_->set_player_pi(pi);
  }
  if (!fh2_session_) return;
  (void)fh2_session_->car_challenges().select_car_by_media(std::string(media_name));
  fh2_session_->set_active_car_media(s.car_stats.media_name);
  if (!boot_flow_.enabled() || !boot_flow_.is_blocking_driving()) queue_async_save(s);
}

void Fh2SessionDirector::augment_audio_telemetry(const GameSession& s, audio::LiveAudioTelemetry& tel) const {
  if (s.showroom_mode || s.sys.vehicles.empty()) return;
  if (boot_flow_.enabled() && boot_flow_.is_blocking_driving()) {
    tel.rpm = tel.throttle = tel.speed_mps = tel.slip_mag = tel.collision_impulse = 0.0;
    return;
  }
  if (traffic_host_) {
    const auto ds = traffic_host_->compute_doppler_passby(s.sys.vehicles[0]->position(), s.sys.vehicles[0]->velocity());
    tel.traffic_passby_01 = ds.passby_01;
    tel.traffic_doppler_shift = ds.doppler_shift;
  }
}

PostCalibrationFn Fh2SessionDirector::post_calibration_fn(const GameSession& /*s*/) const {
  return {};
}

void Fh2SessionDirector::calibrate_tod_state(world::TodState& /*tod_state*/) const {}

void Fh2SessionDirector::augment_ui_view_model(const GameSession& s, shift::ui::UiViewModel& vm,
                                               double /*sim_time_s*/) const {
  const std::string hub_now = active_hub_name(s);
  vm.set_string("hub_name", s.resolve_localized_text(hub_now, hub_now));
  if (logo_slot_.valid) vm.set_string("logo_tex_id", "E3/LogoMedium.xds");
  if (fh2_session_) {
    shift::games::fh2::Fh2Catalog::set_active_catalog(&fh2_session_->catalog());
    const auto hs = fh2_session_->hud_summary();
    const std::string eff_hub = !s.current_hub_name.empty() ? s.current_hub_name : hs.active_hub_name;
    vm.set_string("active_hub", eff_hub);
    vm.set_string("hub", eff_hub);
    vm.set_number("hubs_visited", float(hs.hubs_visited));
    vm.set_number("total_hubs", float(hs.total_hubs));
    vm.set_number("boards_smashed", float(hs.bonus_boards_smashed));
    vm.set_number("boards_total", float(hs.bonus_boards_total));
    vm.set_number("barns_collected", float(hs.barns_collected));
    vm.set_number("barns_total", float(hs.barns_total));
  } else {
    vm.set_string("active_hub", hub_now);
    vm.set_string("hub", hub_now);
  }
}

void Fh2SessionDirector::append_minimap_markers(const GameSession& s, std::vector<MinimapCarMarker>& out) const {
  if (s.showroom_mode) return;
  if (traffic_host_) {
    std::vector<OpenWorldMapMarker> markers;
    traffic_host_->collect_minimap_markers(markers);
    for (const auto& m : markers) {
      const uint32_t col = m.is_h2h_rival
                               ? ui::rgba(255, 72, 132, 255)
                               : (m.is_drivatar ? ui::rgba(255, 168, 36, 240) : ui::rgba(190, 200, 212, 210));
      out.push_back(MinimapCarMarker{m.world_x, m.world_z, m.heading_rad, col, false});
    }
  }
  if (h2h_.active() && h2h_.rival_vehicle()) {
    const drive::Vec3 hp = h2h_.rival_vehicle()->position();
    out.push_back(MinimapCarMarker{hp.x, hp.z, 0.0, ui::rgba(255, 72, 132, 255), false});
  }
}

void Fh2SessionDirector::append_extra_poses(GameSession& s, bool /*dusk_or_night*/, bool night_lights,
                                            std::vector<GpuCarPose>& poses) {
  if (s.showroom_mode || s.sys.vehicles.empty()) {
    s.sys.gpu_host.set_speed_traps({});
    s.sys.gpu_host.set_regional_grading(RegionalGradingParams{});
    s.sys.gpu_host.set_ocean_plane(false, -100.0f);
    return;
  }
  const drive::Vec3 ppos = s.sys.vehicles[0]->position();
  if (traffic_host_) {
    const double tod_sec = s.has_tod ? s.tod_clock.tod_sec : (s.cfg->hour * 3600.0);
    traffic_host_->append_gpu_poses(ppos, tod_sec, s.render_pose_alpha, poses);
  }
  if (h2h_.active() && h2h_.rival_vehicle()) {
    auto hp = make_gpu_car_pose(*h2h_.rival_vehicle(), h2h_rival_paint_, h2h_rival_asset_idx_);
    hp.headlights_on = night_lights;
    hp.brake_lights_on = (h2h_.rival_vehicle()->shaped_input().brake > 0.15);
    hp.steer_wheel_rad = float(h2h_.rival_vehicle()->shaped_input().steer) * 2.2f;
    hp.is_cockpit_view = false;
    poses.push_back(hp);
  }
  if (car_meet_active_ && !car_meet_cars_.empty()) {
    for (const auto& sc : car_meet_cars_) {
      append_road_car_pose(s.sys.base_params, ppos, sc.position, sc.orientation, 0.0, 0.0, false, sc.asset_index,
                           sc.paint, night_lights, poses);
    }
  }

  std::vector<SpeedTrapGpuPose> visible_traps;
  visible_traps.reserve(speed_traps_.size());
  for (const auto& trap : speed_traps_) {
    const double dx = double(trap.gantry_pos[0]) - ppos.x, dz = double(trap.gantry_pos[2]) - ppos.z;
    if (dx * dx + dz * dz <= 500.0 * 500.0) {
      visible_traps.push_back(SpeedTrapGpuPose{trap.gantry_pos, trap.yaw_rad, trap.triggered});
    }
  }
  s.sys.gpu_host.set_speed_traps(visible_traps);
  sync_ocean_and_post_zone(s, /*log_startup=*/false);
  if (fh2_session_) {
    publish_fh2_world_props(s, *fh2_session_, showcase_dir_, has_festival_anchor_, festival_anchor_,
                            festival_anchor_heading_, ppos);
  }
}

const traffic::GpsNavigator* Fh2SessionDirector::driving_line_gps() const {
  return fh2_session_ ? &fh2_session_->navigation().gps_navigator() : nullptr;
}

void Fh2SessionDirector::push_title_vfx(GameSession& s, const std::array<float, 3>& /*cam_eye*/, float /*sim_time_s*/,
                                        std::vector<world::ParticleSprite>& alpha_sprites,
                                        std::vector<world::ParticleSprite>& add_sprites,
                                        std::vector<CheckpointArchGpuPose>& frame_checkpoints) {
  if (!board_debris_.empty()) {
    alpha_sprites.reserve(alpha_sprites.size() + board_debris_.size());
    add_sprites.reserve(add_sprites.size() + board_debris_.size() / 2u + 1u);
    for (const auto& bp : board_debris_) {
      const float t = std::clamp(bp.age / std::max(bp.life, 0.01f), 0.0f, 1.0f);
      const float fade = (t < 0.65f) ? 1.0f : std::clamp((1.0f - t) / 0.35f, 0.0f, 1.0f);
      world::ParticleSprite sp{};
      sp.pos = bp.pos, sp.vel = bp.vel, sp.size_x = bp.size_x, sp.size_y = bp.size_y, sp.spin_rad = bp.spin;
      sp.rgba = bp.is_gold ? std::array<float, 4>{1.0f, 0.80f, 0.16f, 0.96f * fade}
                           : std::array<float, 4>{0.76f, 0.54f, 0.28f, 0.94f * fade};
      alpha_sprites.push_back(sp);
      if (bp.is_gold && t < 0.72f) {
        sp.size_x = bp.size_x * 0.70f, sp.size_y = bp.size_y * 0.85f, sp.additive = true;
        sp.rgba = {1.0f, 0.92f, 0.48f, 0.72f * fade};
        add_sprites.push_back(sp);
      }
    }
  }
  if (s.showroom_mode || s.sys.vehicles.empty()) return;
  if (map_waypoint_active_ && !h2h_.active()) {
    const drive::Vec3 vp = s.sys.vehicles[0]->position();
    if (std::hypot(vp.x - map_waypoint_pos_[0], vp.z - map_waypoint_pos_[2]) < 35.0) map_waypoint_active_ = false;
  }
  const bool active_event_mode =
      (s.total_cars > 1u) || (s.mode_lo == "race") || (s.mode_lo == "championship") || (s.mode_lo == "showcase") ||
      (s.mode_lo == "bucketlist") || showcase_dir_.active() || intro_active_ ||
      (fh2_session_ && (fh2_session_->championship().is_active() || fh2_session_->bucket_list().is_active()));
  CheckpointArchGpuPose h2h_fin_arch{};
  if (h2h_.active()) {
    const drive::Vec3 hfin = h2h_.finish_pos();
    double fin_y = hfin.y;
    (void)s.backend->collision().sample_height(hfin.x, hfin.z, fin_y);
    h2h_fin_arch.center = {float(hfin.x), float(fin_y), float(hfin.z)};
    h2h_fin_arch.heading_rad = float(h2h_.finish_heading_rad());
    h2h_fin_arch.width_m = 16.0f;
    h2h_fin_arch.accent_rgb = {0.96f, 0.16f, 0.78f};
    h2h_fin_arch.is_finish = true;
  }
  OpenWorldCheckpointNav cp_nav{};
  if (fh2_session_) {
    const auto& nav = fh2_session_->navigation();
    cp_nav.roads = (nav.ready() && !nav.roads().roads().empty()) ? &nav.roads() : nullptr;
    cp_nav.gps = &nav.gps_navigator();
    cp_nav.championship_active = fh2_session_->championship().is_active();
    if (!nav.ready() && fh2_session_->road_trip().active_hub()) {
      cp_nav.has_fallback_dest = true, cp_nav.fallback_dest = fh2_session_->road_trip().active_hub()->position;
    }
  }
  build_open_world_checkpoints(*s.sys.vehicles[0], s.backend->collision(), s.sys.racing_line, s.sys.director, cp_nav,
                               active_event_mode, s.mode_lo, map_waypoint_active_, map_waypoint_pos_, float(s.vfx_time),
                               frame_checkpoints, alpha_sprites, add_sprites, h2h_.active() ? &h2h_fin_arch : nullptr);
  if (boot_flow_.enabled() && boot_flow_.controller().stage() == shift::games::fh2::Fh2FlowStage::kHuracanArrivalDrive)
    frame_checkpoints.clear();
}

void Fh2SessionDirector::populate_mode_toasts(const GameSession& s, HudModeOverlay& ov) const {
  if (s.showroom_mode) return;
  const bool suppress_arrival_toasts =
      boot_flow_.enabled() && boot_flow_.controller().stage() == shift::games::fh2::Fh2FlowStage::kHuracanArrivalDrive;
  // Speed Trap, Speed Zone, Bonus Board Smash, and H2H notifications render natively via
  // ui4hud::render_hud_activity_widgets() (947_HUD SpeedCamera / CombinedNotification / RaceEncounter).
  const auto sk_hud = skill_chain_.hud();
  if (sk_hud.active && sk_hud.chain_points > 0 && !suppress_arrival_toasts) {
    const bool song_active = fh2_session_ ? fh2_session_->hud_summary().skill_song_active : false;
    ov.show_skill_chain = true;
    ov.skill_chain_label = sk_hud.last_skill;
    ov.skill_chain_points = sk_hud.chain_points;
    ov.skill_chain_mult = skill_chain_.effective_multiplier();
    ov.skill_chain_timer_01 = float(std::clamp(
        skill_chain_.chain_remaining_s(s.sim_elapsed_sec) / std::max(0.1, skills_data_.bank_timeout), 0.0, 1.0));
    ov.skill_chain_song_active = song_active;
  }
  if (!suppress_arrival_toasts && skill_banked_timer_ > 0.0f && !skill_banked_title_.empty()) {
    ov.show_skill_banked_toast = true;
    ov.skill_banked_alpha = std::clamp(std::min(skill_banked_timer_ / 0.40f, 1.0f), 0.0f, 1.0f);
    ov.skill_banked_title = skill_banked_title_;
    ov.skill_banked_detail = skill_banked_detail_;
  }
  if (fast_travel_banner_timer_ > 0.0f && !fast_travel_banner_title_.empty()) {
    ov.show_fast_travel_banner = true;
    ov.fast_travel_alpha = std::clamp(std::min(fast_travel_banner_timer_ / 0.45f, 1.0f), 0.0f, 1.0f);
    ov.fast_travel_title = fast_travel_banner_title_;
    ov.fast_travel_detail = fast_travel_banner_detail_;
  }
  if ((ov.radio_toast_alpha = radio_hud_.alpha()) > 0.0f) {
    ov.radio = radio_hud_.track;
    if (!radio_hud_.show_track()) {
      ov.radio.track.clear();
      ov.radio.artist.clear();
    }
  }
}

void Fh2SessionDirector::populate_mode_event_banner(const GameSession& s, HudModeOverlay& ov) const {
  if (showcase_dir_.active()) {
    ov.show_banner = true;
    ov.banner_top_right = true;
    if (const auto* sev = showcase_dir_.active_event()) {
      char stitle[128];
      const int pct = std::clamp(int(std::round(showcase_dir_.progress_01() * 100.0f)), 0, 100);
      std::snprintf(stitle, sizeof(stitle), "SHOWCASE: %s [%s] %d%%", sev->rival_vehicle.c_str(), sev->hub.c_str(),
                    pct);
      ov.banner_title = stitle;
    } else {
      ov.banner_title = showcase_dir_.hud_banner();
    }
    ov.banner_detail = showcase_dir_.using_real_recording() ? "HORIZON SHOWCASE - FLYBY ACTIVE - BEAT THE RIVAL"
                                                            : "HORIZON SHOWCASE - FESTIVAL EVENT - BEAT THE RIVAL";
    ov.banner_progress = showcase_dir_.progress_01();
    ov.banner_accent = ui::rgba(246, 152, 24, 255);
  } else if (fh2_session_ && fh2_session_->championship().is_active() && champ_next_stage_ready_) {
    const int stg_tot = std::max(1, int(fh2_session_->championship().total_stages()));
    const int done_stg = std::clamp(champ_last_completed_stage_, 1, stg_tot);
    char ctitle[128];
    std::snprintf(ctitle, sizeof(ctitle), "STAGE %d/%d COMPLETE  //  NEXT STAGE READY", done_stg, stg_tot);
    ov.show_banner = true;
    ov.banner_title = ctitle;
    ov.banner_detail = "PRESS [X] OR [ENTER] TO LAUNCH NEXT CHAMPIONSHIP STAGE";
    ov.banner_progress = float(done_stg) / float(stg_tot);
    ov.banner_accent = ui::rgba(250, 184, 28, 255);
  } else if (fh2_session_ && fh2_session_->championship().is_active() &&
             race_ui_flow_.phase != Fh2RaceFlowPhase::kRacing) {
    const auto& ch = fh2_session_->championship();
    const auto* rp0 = s.sys.racing_line ? s.sys.director.racer(0) : nullptr;
    const uint32_t pos = rp0 ? rp0->position : 1u;
    int player_pts = 0;
    for (const auto& st : ch.standings()) {
      if (st.is_player) {
        player_pts = st.total_points;
        break;
      }
    }
    if (player_pts == 0) player_pts = shift::games::fh2::championship_points_for_place(int(pos));
    const int stg_num = std::min(int(ch.current_stage_index()) + 1, std::max(1, int(ch.total_stages())));
    const int stg_tot = std::max(1, int(ch.total_stages()));
    char ctitle[128];
    std::snprintf(ctitle, sizeof(ctitle), "CHAMPIONSHIP STAGE %d/%d  //  POS %u/%zu  //  PTS %d", stg_num, stg_tot, pos,
                  s.total_cars, player_pts);
    std::string cdet = ch.definition().name + (ch.current_stage() ? ("  -  " + ch.current_stage()->name) : "");
    ov.show_banner = true;
    ov.banner_top_right = true;
    ov.banner_title = ctitle;
    ov.banner_detail = upper_ascii(cdet);
    ov.banner_progress = (rp0 && s.sys.racing_line && s.sys.racing_line->lap_length_m() > 10.0)
                             ? std::clamp(float(rp0->lap_distance_m / s.sys.racing_line->lap_length_m()), 0.0f, 1.0f)
                             : (float(stg_num) / float(stg_tot));
    ov.banner_accent = ui::rgba(246, 152, 24, 255);
  } else if (fh2_session_ && fh2_session_->bucket_list().is_active()) {
    const auto& bl = fh2_session_->bucket_list();
    const auto* bdef = bl.active_def();
    const double rem = std::max(0.0, bl.time_remaining_s());
    char tbuf[24], btitle[192];
    std::snprintf(tbuf, sizeof(tbuf), "%02d:%04.1f", int(rem) / 60, rem - double((int(rem) / 60) * 60));
    float prog = float(bl.progress_ratio());
    if (bdef) {
      if (bdef->objective == shift::games::fh2::Fh2BucketListObjective::kSpeed) {
        const double tgt_kmh = bdef->target_value * 1.60934;
        const double pk_kmh = std::max(bl_peak_kmh_, bl.current_value() * 1.60934);
        std::snprintf(btitle, sizeof(btitle), "BUCKET LIST #%d  //  SPEED TARGET %.0f KM/H  //  %s  //  PEAK %.0f KM/H",
                      bdef->id, tgt_kmh, tbuf, pk_kmh);
        prog = std::clamp(float(pk_kmh / std::max(1.0, tgt_kmh)), 0.0f, 1.0f);
      } else if (bdef->objective == shift::games::fh2::Fh2BucketListObjective::kSkillScore) {
        std::snprintf(btitle, sizeof(btitle), "BUCKET LIST #%d  //  BANK %s SKILL PTS  //  %s  //  %s PTS", bdef->id,
                      format_comma_int(int(bdef->target_value)).c_str(), tbuf,
                      format_comma_int(int(bl.current_value())).c_str());
      } else if (bdef->objective == shift::games::fh2::Fh2BucketListObjective::kDrift) {
        std::snprintf(btitle, sizeof(btitle), "BUCKET LIST #%d  //  DRIFT %s PTS  //  %s  //  %s PTS", bdef->id,
                      format_comma_int(int(bdef->target_value)).c_str(), tbuf,
                      format_comma_int(int(bl.current_value())).c_str());
      } else if (bdef->objective == shift::games::fh2::Fh2BucketListObjective::kNearMiss) {
        std::snprintf(btitle, sizeof(btitle), "BUCKET LIST #%d  //  NEAR MISS %.0f/%.0f  //  %s", bdef->id,
                      bl.current_value(), bdef->target_value, tbuf);
      } else {
        std::snprintf(btitle, sizeof(btitle), "BUCKET LIST #%d  //  REACH DESTINATION  //  %s  //  %.0f%%", bdef->id,
                      tbuf, prog * 100.0f);
      }
      ov.banner_detail = upper_ascii(bdef->name) + "  -  REWARD +" + format_comma_int(int(bdef->reward_credits)) +
                         " CR // +" + format_comma_int(bdef->reward_xp) + " XP";
    } else {
      std::snprintf(btitle, sizeof(btitle), "BUCKET LIST ACTIVE  //  %s", tbuf);
      ov.banner_detail = "COMPLETE THE HORIZON BUCKET LIST OBJECTIVE BEFORE TIME EXPIRES";
    }
    ov.show_banner = true;
    ov.banner_title = btitle;
    ov.banner_progress = std::clamp(prog, 0.0f, 1.0f);
    ov.banner_accent = ui::rgba(250, 184, 28, 255);
  }
}

void Fh2SessionDirector::populate_mode_freeroam_banner(const GameSession& s, HudModeOverlay& ov) const {
  if (race_ui_flow_.phase != Fh2RaceFlowPhase::kNone) return;
  if (boot_flow_.enabled() &&
      boot_flow_.controller().stage() == shift::games::fh2::Fh2FlowStage::kHuracanArrivalDrive) {
    return;
  }
  if (intro_active_) {
    ov.show_banner = true;
    ov.banner_title = "HORIZON FESTIVAL ARRIVAL  //  LAMBORGHINI HURACAN LP 610-4  //  FOLLOW GPS TO NICE FESTIVAL";
    ov.banner_detail = "DRIVE TO NICE FESTIVAL OR PRESS [ENTER] TO PICK YOUR HORIZON STARTER CAR";
    ov.banner_progress = std::clamp(float(intro_driven_m_ / 280.0), 0.0f, 1.0f);
    ov.banner_accent = ui::rgba(252, 168, 26, 255);
  } else if (showdown_.active) {
    const double rem_m = s.sys.vehicles.empty() ? 0.0
                                                : std::hypot(s.sys.vehicles[0]->position().x - showdown_.finish_pos[0],
                                                             s.sys.vehicles[0]->position().z - showdown_.finish_pos[2]);
    char sdt[160];
    std::snprintf(sdt, sizeof(sdt), "CAR MEET SHOWDOWN VS %s  //  %.0fM  //  %.1FS",
                  upper_ascii(showdown_.opponent_name).c_str(), std::max(0.0, rem_m), showdown_.elapsed_s);
    ov.show_banner = true;
    ov.banner_title = sdt;
    ov.banner_detail = "HALF-MILE DRAG SHOWDOWN  -  FOLLOW CYAN GPS TO THE FINISH";
    ov.banner_progress = std::clamp(1.0f - float(rem_m / std::max(1.0, showdown_.distance_m)), 0.0f, 1.0f);
    ov.banner_accent = ui::rgba(40, 198, 246, 255);
  } else if (car_meet_active_) {
    ov.show_banner = true;
    ov.banner_title = "HORIZON CAR MEET  //  " + upper_ascii(active_hub_name(s)) + "  //  6 SHOWCASE CARS";
    ov.banner_detail = "PRESS [X] FOR SHOWDOWN  -  [C] ORBIT CAMERA  -  [ESC] HORIZON FESTIVAL MENU";
    ov.banner_accent = ui::rgba(40, 198, 246, 255);
  } else if (fnf_active_ && fh2_session_ && !fh2_session_->fnf_events().empty()) {
    const size_t fi = size_t(std::clamp(fnf_event_idx_, 0, int(fh2_session_->fnf_events().size()) - 1));
    const auto& fev = fh2_session_->fnf_events()[fi];
    ov.show_banner = true;
    ov.banner_title = upper_ascii("FAST & FURIOUS  //  " + fev.title);
    ov.banner_detail = upper_ascii(fev.objective + "  -  REWARD +" + format_comma_int(int(fev.reward_cr)) + " CR");
    ov.banner_accent = ui::rgba(244, 108, 28, 255);
  } else if (fh2_session_ && fh2_session_->road_trip().state().active) {
    if (board_toast_timer_ > 0.0f && !board_toast_title_.empty()) return;
    const auto* ahub = fh2_session_->road_trip().active_hub();
    const auto meters = std::lround(std::max(0.0, fh2_session_->road_trip().state().distance_remaining_m));
    ov.show_banner = true;
    ov.banner_title = "HORIZON ROAD TRIP  //  " + upper_ascii(ahub ? ahub->display_name : active_hub_name(s)) +
                      (meters > 0 ? "  //  " + std::to_string(meters) + "M" : "");
    ov.banner_detail = "FOLLOW THE GPS ROUTE TO THE FESTIVAL HUB";
    ov.banner_accent = ui::rgba(36, 198, 246, 255);
  } else if (!s.showroom_mode && fh2_session_ && !s.sys.vehicles.empty()) {
    const drive::Vec3 ppos = s.sys.vehicles[0]->position();
    if (const auto* event = find_nearby_event_trigger(s)) {
      ov.show_banner = true;
      ov.banner_title = upper_ascii(s.resolve_localized_text(event->event_name, event->event_name));
      ov.banner_detail = "PRESS X TO ENTER EVENT";
      if (!event->map_activity_type.empty())
        ov.activation_icon = event->map_activity_type == "streetrace" ? "StreetRace"
                             : event->laps > 1                        ? "CircuitRace"
                                                                      : "P2P";
    } else if (const auto* bl = find_nearby_bucket_list(ppos.x, ppos.z)) {
      ov.show_banner = true;
      ov.banner_title = "PRESS X TO START BUCKET LIST: " + upper_ascii(s.resolve_localized_text(bl->name, bl->name));
      std::string hero = s.resolve_car_label(bl->hero_car_media);
      if (hero.empty()) hero = bl->hero_car_media;
      ov.banner_detail =
          "HERO CAR: " + upper_ascii(hero) + "  -  REWARD +" + format_comma_int(int(bl->reward_credits)) + " CR";
      ov.banner_accent = ui::rgba(250, 184, 28, 255);
    }
  }
}

void Fh2SessionDirector::populate_mode_overlay(const GameSession& s, bool capture_clean_photo,
                                               HudModeOverlay& ov) const {
  if (capture_clean_photo || s.sys.replay_dir.is_active()) return;
  populate_mode_toasts(s, ov);
  if (!ov.show_banner) populate_mode_event_banner(s, ov);
  if (!ov.show_banner) populate_mode_freeroam_banner(s, ov);
}

void Fh2SessionDirector::augment_mode_overlay_hud(const GameSession& s, const float vp[16],
                                                  const std::array<float, 3>& eye, bool fullscreen_overlay,
                                                  HudModeOverlay& ov) const {
  if (s.showroom_mode || ov.hide_all_hud || fullscreen_overlay || !vp ||
      s.sys.ui4_host.active_screen() != MultiGameUiScreen::kHud) {
    return;
  }
  ov.has_view_proj = true;
  std::copy(vp, vp + 16, ov.view_proj.begin());
  ov.camera_eye = eye;
  if (s.total_cars > 1u && s.sys.vehicles.size() > 1u) {
    for (size_t i = 1u; i < s.total_cars && i < s.sys.vehicles.size(); ++i) {
      if (!s.sys.vehicles[i]) continue;
      const drive::Vec3 rp = s.sys.vehicles[i]->position();
      const double dx = rp.x - double(eye[0]), dy = (rp.y + 1.8) - double(eye[1]), dz = rp.z - double(eye[2]);
      const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
      if (dist > 118.0 || dist < 4.0) continue;
      if (s.sys.ground) {
        drive::Hit hit{};
        if (s.sys.ground->raycast({eye[0], eye[1], eye[2]}, {dx / dist, dy / dist, dz / dist}, dist - 3.0, hit) &&
            hit.distance < dist - 3.5) {
          continue;
        }
      }
      const auto* prog = s.sys.racing_line ? s.sys.director.racer(i) : nullptr;
      const int rank = prog ? int(prog->position) : int(i);
      const auto name = fh2_session_ ? fh2_session_->championship().rival_name(i) : "Drivatar";
      ov.drivatar_tags.push_back(
          DrivatarHudTag{{float(rp.x), float(rp.y), float(rp.z)}, std::string(name), "RACE", rank});
    }
  } else if (traffic_host_) {
    std::vector<OpenWorldDrivatarTag> tags;
    traffic_host_->collect_drivatar_tags(tags);
    ov.drivatar_tags.reserve(tags.size() + 1u);
    for (const auto& tag : tags) {
      ov.drivatar_tags.push_back(DrivatarHudTag{tag.position, tag.name, tag.car_class, tag.pi});
    }
  }
  if (h2h_.active() && h2h_.rival_vehicle()) {
    const drive::Vec3 hp = h2h_.rival_vehicle()->position();
    ov.drivatar_tags.push_back(
        DrivatarHudTag{{float(hp.x), float(hp.y), float(hp.z)}, h2h_.rival_name() + " [H2H]", "H2H", 800});
  }
}

TitleHudHooks Fh2SessionDirector::make_title_hud_hooks(GameSession& s, double anim_time_s) {
  if (fh2_session_) shift::games::fh2::Fh2Catalog::set_active_catalog(&fh2_session_->catalog());
  const bool in_race = (s.total_cars > 1u);
  const double px = s.sys.vehicles.empty() ? 0.0 : s.sys.vehicles[0]->position().x;
  const double pz = s.sys.vehicles.empty() ? 0.0 : s.sys.vehicles[0]->position().z;
  const auto* loc_ptr = &s.loc;
  retail_ui_cb_.draw_minimap_proximity_prompt = [in_race, px, pz, loc_ptr](ui::List& out_ui, float, float, float,
                                                                           float fw, float fh, float sc_val) {
    if (!in_race) draw_fh2_hub_proximity_prompt(out_ui, px, pz, loc_ptr, fw, fh, sc_val);
  };
  cached_hud_menu_ctx_ = std::make_unique<RetailMenuContext>(build_retail_menu_ctx(s, anim_time_s));
  if (fh2_session_ && !cached_hud_menu_ctx_->gps_route.empty()) {
    const auto& gps = fh2_session_->navigation().gps_navigator();
    if (gps.route().total_length - gps.guidance().route_progress_m > 4000.0)
      gps.remaining_polyline(cached_hud_menu_ctx_->gps_route);
  }
  return make_retail_hud_hooks(cached_hud_menu_ctx_.get());
}

void Fh2SessionDirector::render_post_hud_overlays(GameSession& s, double anim_time_s, uint32_t fb_w, uint32_t fb_h,
                                                  ui::List& out_ui) {
  if (s.sys.rewind_buf.is_rewinding_or_preview()) return;
  if (!s.sys.game_shell.is_open() && s.sys.ui4_host.active_screen() == MultiGameUiScreen::kMapOrSeason) {
    draw_world_map_cursor_and_modals(s, float(std::max<uint32_t>(1u, fb_w)), float(std::max<uint32_t>(1u, fb_h)),
                                     out_ui);
    return;
  }
  static double s_last_post_hud_t = -1.0;
  const float post_dt = (s_last_post_hud_t >= 0.0 && anim_time_s >= s_last_post_hud_t)
                            ? float(std::clamp(anim_time_s - s_last_post_hud_t, 0.0, 0.1))
                            : (1.0f / 60.0f);
  s_last_post_hud_t = anim_time_s;

  const bool saving_active = (freeroam_ui_.saving_toast_timer_s > 0.0 && !s.sys.game_shell.is_open());
  const float saving_alpha =
      saving_active ? float(std::clamp(freeroam_ui_.saving_toast_timer_s / 0.35, 0.0, 1.0)) : 0.0f;
  if (s.sys.ui4_host.active_screen() != MultiGameUiScreen::kHud) {
    if (saving_active) {
      (void)ui4hud::render_hud_autosave_icon(s.vfx_time, saving_alpha, post_dt, fb_w, fb_h, out_ui, &s.loc);
    }
    return;
  }

  const bool in_arrival =
      boot_flow_.enabled() && boot_flow_.controller().stage() == shift::games::fh2::Fh2FlowStage::kHuracanArrivalDrive;
  const double arrival_el = in_arrival ? boot_flow_.controller().snapshot().stage_elapsed_s : 99.0;
  if (in_arrival && arrival_el < 1.10) {
    const float fade_t = std::clamp(float(arrival_el / 1.10), 0.0f, 1.0f);
    const float alpha01 = 0.85f * (1.0f - fade_t * fade_t);
    const uint8_t a = static_cast<uint8_t>(std::clamp(std::lround(alpha01 * 255.0f), 0l, 255l));
    if (a > 0u) {
      out_ui.rect(0.0f, 0.0f, float(std::max<uint32_t>(1u, fb_w)), float(std::max<uint32_t>(1u, fb_h)),
                  ui::rgba(0, 0, 0, a));
    }
    return;
  }

  ui4hud::HudActivityWidgetsState act_st{};
  act_st.metric_units = s.live_metric_units;
  act_st.dt_sec = post_dt;
  act_st.loc = &s.loc;
  act_st.saving_active = saving_active;
  act_st.saving_alpha = saving_alpha;
  act_st.saving_anim_time_s = s.vfx_time;
  if (!in_arrival && !s.showroom_mode) {
    if (speed_trap_banner_timer_ > 0.0f) {
      const float total_dur = speed_trap_banner_is_zone_ ? 4.5f : 4.0f;
      act_st.speed_camera_active = true;
      act_st.speed_camera_is_zone = speed_trap_banner_is_zone_;
      act_st.speed_camera_new_pb = speed_trap_banner_pb_;
      act_st.speed_camera_kmh = speed_trap_banner_kmh_;
      act_st.speed_camera_best_kmh = speed_trap_banner_best_kmh_;
      act_st.speed_camera_elapsed_s = std::max(0.0f, total_dur - speed_trap_banner_timer_);
      act_st.speed_camera_alpha = std::clamp(std::min(speed_trap_banner_timer_ / 0.45f, 1.0f), 0.0f, 1.0f);
      act_st.speed_camera_reward_cr = speed_trap_banner_is_zone_ ? 250 : 100;
      act_st.speed_camera_name = speed_trap_banner_name_;
    } else if (fh2_session_) {
      const auto hs = fh2_session_->hud_summary();
      if (hs.speed_zone_active) {
        act_st.speed_camera_active = true;
        act_st.speed_camera_is_zone = true;
        act_st.speed_camera_live_zone = true;
        act_st.speed_camera_kmh = hs.active_speed_zone_avg_kmh;
        act_st.speed_camera_name = hs.active_speed_zone_name;
      }
    }
    if (!s.sys.replay_dir.is_active() && race_ui_flow_.phase == Fh2RaceFlowPhase::kNone && board_toast_timer_ > 0.0f &&
        !board_toast_title_.empty()) {
      act_st.notify_active = true;
      act_st.notify_is_barn = shift::core::icontains_ascii(board_toast_title_, "barn");
      act_st.notify_alpha = std::clamp(std::min(board_toast_timer_ / 0.45f, 1.0f), 0.0f, 1.0f);
      act_st.notify_title = board_toast_title_;
      act_st.notify_detail = board_toast_detail_;
    }
    if (h2h_.active()) {
      act_st.encounter_active = true;
      act_st.encounter_leading = (h2h_.player_dist_to_finish_m() <= h2h_.rival_dist_to_finish_m());
      act_st.encounter_dist_remaining_m = h2h_.player_dist_to_finish_m();
      act_st.encounter_total_distance_m = h2h_.total_distance_m();
      act_st.encounter_elapsed_s = h2h_.elapsed_s();
      act_st.encounter_stake_cr = h2h_.stake_cr();
      act_st.encounter_rival_name = h2h_.rival_name();
    }
  }
  (void)ui4hud::render_hud_activity_widgets(act_st, fb_w, fb_h, out_ui);

  if (race_ui_flow_.phase == Fh2RaceFlowPhase::kRacing && race_ui_flow_.go_banner_remaining_s > 0.0) {
    (void)ui4retail::draw_countdown_words(0.0, true, race_ui_flow_.go_banner_remaining_s,
                                          float(std::max<uint32_t>(1u, fb_w)), float(std::max<uint32_t>(1u, fb_h)),
                                          out_ui);
  }
  const bool show_flow_banner = !boot_flow_.enabled() ||
                                boot_flow_.controller().stage() != shift::games::fh2::Fh2FlowStage::kRoadTripConvoy ||
                                !(fh2_session_ && fh2_session_->road_trip().state().active);
  if (show_flow_banner) boot_flow_.render_hud_objective_banner(fb_w, fb_h, out_ui);
  const float w = float(std::max<uint32_t>(1u, fb_w)), h = float(std::max<uint32_t>(1u, fb_h));
  const float sc = std::min(w / 1280.0f, h / 720.0f);
  auto draw_shadow_text = [&](float y_frac, float sz, float off, uint8_t a, uint8_t sa, const char* txt, bool kc) {
    ui::TextStyle ts{
        .size = sz * sc, .color = ui::rgba(0, 0, 0, sa), .align = ui::Align::kCenter, .font = ui::Font::kB};
    ts.keep_case = kc;
    out_ui.text(w * 0.5f + off * sc, h * y_frac + off * sc, txt, ts);
    ts.color = ui::rgba(255, 255, 255, a);
    out_ui.text(w * 0.5f, h * y_frac, txt, ts);
  };
  if (in_arrival && arrival_el >= 2.0 && arrival_el <= 5.2) {
    const float k = std::min(std::clamp(float((arrival_el - 2.0) / 0.40), 0.0f, 1.0f),
                             std::clamp(float((5.2 - arrival_el) / 0.55), 0.0f, 1.0f));
    const uint8_t a = static_cast<uint8_t>(std::lround(k * 250.0f)), sa = static_cast<uint8_t>(std::lround(k * 185.0f));
    draw_shadow_text(0.265f, 20.0f, 1.5f, a, sa, "RACE TO", false);
    draw_shadow_text(0.298f, 42.0f, 2.0f, a, sa, "THE FESTIVAL", false);
  }
  if (arrival_handoff_active_ && in_arrival) {
    draw_shadow_text(0.922f, 18.0f, 1.5f, 248, 195, "Press  RT  to accelerate", true);
  }
}

bool Fh2SessionDirector::eval_title_camera(const GameSession& s, uint32_t fb_w, uint32_t fb_h, float out_vp[16],
                                           std::array<float, 3>& out_eye, float& out_near_z, float& out_far_z,
                                           std::string& out_cam_name) const {
  if (eval_garage_camera(s, fb_w, fb_h, out_vp, out_eye, out_near_z, out_far_z, out_cam_name)) return true;
  if (s.sys.vehicles.empty()) return false;
  const drive::Vec3 pos = s.sys.vehicles[0]->position();
  const drive::Vec3 fwd = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  const float hdg = std::atan2(float(fwd.x), float(fwd.z));
  const float aspect = fb_h > 0u ? float(fb_w) / float(fb_h) : (16.0f / 9.0f);
  out_near_z = 0.15f;
  out_far_z = 2500.0f;
  const auto ph = race_ui_flow_.phase;
  const bool in_race_cam = (ph != Fh2RaceFlowPhase::kNone && ph != Fh2RaceFlowPhase::kRacing);
  const bool in_ft_rollout = (freeroam_ui_.ft_rollout_timer_s > 0.0);
  if (!in_race_cam && !in_ft_rollout && (!boot_flow_.enabled() || !boot_flow_.controller().is_starter_picker_open()))
    return false;
  struct GridCam {
    float ang, rad, eye_h, tgt_h, fov, lead_f, side_o;
  };
  const float t = float(race_ui_flow_.phase_elapsed_s);
  GridCam gc{hdg - 2.28f + t * 0.04f, 3.05f, 0.88f, 0.72f, 44.0f, -0.35f, 0.15f};
  if (in_ft_rollout) {
    const float rt = float(2.4 - freeroam_ui_.ft_rollout_timer_s);
    gc = {hdg + 0.54f - rt * 0.04f, 3.20f, 0.68f, 0.72f, 44.0f, 0.25f, 0.15f};
  } else if (!in_race_cam) {
    const float st = float(boot_flow_.controller().snapshot().stage_elapsed_s);
    gc = {hdg + 0.62f + st * 0.24f, 5.1f, 1.38f, 0.52f, 42.0f, 0.0f, 0.0f};
  } else if (ph == Fh2RaceFlowPhase::kGridIntro) {
    const float u = std::clamp((t - 4.2f) / 5.2f, 0.0f, 1.0f);
    const float ang = hdg - 1.48f + t * 0.03f + u * 1.15f;
    gc = {ang, 2.35f + u * 2.4f, 0.34f + u * 0.85f, 0.30f + u * 0.35f, 40.0f, 1.80f - u * 1.50f, -0.20f};
  } else if (ph == Fh2RaceFlowPhase::kPreRaceMenu || ph == Fh2RaceFlowPhase::kStartingGridView ||
             ph == Fh2RaceFlowPhase::kDifficultyView) {
    gc = {hdg + 0.52f + std::sin(t * 0.25f) * 0.08f, 5.2f, 1.22f, 0.65f, 44.0f, 0.0f, 0.0f};
  } else if (ph == Fh2RaceFlowPhase::kCountdown) {
    gc = (t < 2.25f) ? GridCam{hdg + 0.46f - t * 0.04f, 3.15f, 0.58f, 0.68f, 46.0f, 0.20f, 0.18f}
                     : GridCam{hdg + 2.68f + (t - 2.25f) * 0.18f, 5.4f, 1.35f, 0.85f, 48.0f, 0.0f, 0.0f};
  }
  const std::array<float, 3> target{float(pos.x) + float(fwd.x) * gc.lead_f + float(fwd.z) * gc.side_o,
                                    float(pos.y) + gc.tgt_h,
                                    float(pos.z) + float(fwd.z) * gc.lead_f - float(fwd.x) * gc.side_o};
  out_eye = {target[0] + std::sin(gc.ang) * gc.rad, float(pos.y) + gc.eye_h, target[2] + std::cos(gc.ang) * gc.rad};
  build_vulkan_camera_vp(out_eye, target, gc.fov, aspect, out_near_z, out_far_z, out_vp);
  out_cam_name = in_race_cam ? "HORIZON GRID" : "HORIZON SHOWROOM";
  return true;
}

}  // namespace carview
