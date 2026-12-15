#include "titles/fh2/fh2_director.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

#include "freeroam/fast_travel.h"
#include "runtime/game_session.h"
#include "runtime/gps_checkpoints.h"
#include "runtime/open_world_traffic_host.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_freeroam_activities.h"

namespace carview {

using shift::core::lower_ascii;
using shift::core::upper_ascii;

void Fh2SessionDirector::sync_assists(GameSession& s) {
  if (s.sys.assists_cfg.damage_mode != DamageMode::kSimulation)
    h2h_rival_sim_damage_ = s.sys.assists_cfg.to_damage_mods_baseline();
  if (traffic_host_)
    traffic_host_->set_difficulty_scale(std::clamp(0.75 + 0.005 * double(s.sys.assists_cfg.ai_difficulty), 0.7, 1.5));
}

const traffic::Roads* Fh2SessionDirector::active_roads_for_surface() const {
  return (fh2_session_ && fh2_session_->navigation().ready()) ? &fh2_session_->navigation().roads() : nullptr;
}

static void reset_relocated_activities(shift::games::fh2::Fh2OpenWorldSession* session, const drive::Vec3& pos) {
  if (!session) return;
  (void)session->cancel_active_speed_zone();
  if (auto* speed = session->collectibles().speed_tracker()) speed->rebase_after_teleport(pos.x, pos.z);
  session->collectibles().road_discovery().rebase_after_teleport(pos.x, pos.z);
}

void Fh2SessionDirector::populate_speed_traps(GameSession& s) {
  speed_traps_.clear();
  if (s.showroom_mode || !fh2_session_) return;
  shift::games::fh2::Fh2Catalog::set_active_catalog(&fh2_session_->catalog());
  const traffic::Roads* roads_ptr = fh2_session_->navigation().ready() ? &fh2_session_->navigation().roads() : nullptr;
  const auto* st = fh2_session_->collectibles().speed_tracker();

  for (const auto& t : fh2_session_->catalog().speed_activities.traps) {
    OpenWorldSpeedTrapInstance inst{};
    inst.id = t.id;
    inst.name = localize_fh2_speed_camera_name(s, t.id, t.scoreboard_id, false, t.display_name);
    inst.road_center = t.gate.center;
    const double gdx = t.gate.right[0] - t.gate.left[0];
    const double gdz = t.gate.right[2] - t.gate.left[2];
    const double glen = std::hypot(gdx, gdz);
    double fx = 0.0, fz = 1.0, rx = 1.0, rz = 0.0;
    if (glen > 0.5) {
      rx = gdx / glen;
      rz = gdz / glen;
      fx = -rz;
      fz = rx;
    } else if (roads_ptr && !roads_ptr->roads().empty()) {
      const auto hit = roads_ptr->nearest(t.gate.center[0], t.gate.center[2], false, 80.0);
      if (hit.road >= 0) {
        std::array<double, 2> tan{0.0, 1.0};
        (void)roads_ptr->point_at(hit.road, hit.s, nullptr, &tan);
        fx = tan[0];
        fz = tan[1];
        const auto rgt = traffic::right_of(fx, fz);
        rx = rgt[0];
        rz = rgt[1];
      }
    }
    const double gx = inst.road_center[0] + rx * 5.5;
    const double gz = inst.road_center[2] + rz * 5.5;
    double gy = inst.road_center[1];
    (void)s.backend->collision().sample_height(gx, gz, gy);
    inst.gantry_pos = {float(gx), float(gy), float(gz)};
    inst.yaw_rad = float(std::atan2(fx, fz));
    if (st) {
      const double best_mph = st->best_trap_mph(t.id);
      if (best_mph > 0.0) {
        inst.triggered = true;
        inst.best_kmh = best_mph * 1.609344;
      }
    }
    speed_traps_.push_back(std::move(inst));
  }
}

void Fh2SessionDirector::sync_ocean_and_post_zone(GameSession& s, bool log_startup) {
  if (map_waypoint_active_ && fh2_session_) {
    const auto& gps = fh2_session_->navigation().gps_navigator();
    if (gps.guidance().arrived ||
        (map_waypoint_hub_idx_ >= 0 &&
         (!gps.active() || gps.route().dest_x != map_waypoint_pos_[0] || gps.route().dest_z != map_waypoint_pos_[2]))) {
      map_waypoint_active_ = false;
      map_waypoint_hub_idx_ = -1;
    }
  }
  if (s.showroom_mode || s.sys.vehicles.empty()) {
    s.sys.gpu_host.set_regional_grading(RegionalGradingParams{});
    s.sys.gpu_host.set_ocean_plane(false, -100.0f);
    return;
  }
  const drive::Vec3 ppos = s.sys.vehicles[0]->position();
  RegionalGradingParams rg{};
  world::WorldPostGradingSample pz{};
  if (!s.has_tod || !s.has_tod_lut) {
    pz = s.backend->sample_post_zone(ppos.x, ppos.z);
    rg = {pz.matched, pz.tint_rgb, pz.fog_rgb, pz.fog_density, pz.warmth, pz.saturation};
  }
  s.sys.gpu_host.set_regional_grading(rg);

  double player_gy = ppos.y;
  (void)s.backend->collision().sample_height(ppos.x, ppos.z, player_gy);
  double min_road_y = player_gy;
  if (traffic_host_) {
    if (const auto* pop = traffic_host_->population()) {
      for (const auto& c : pop->cars()) min_road_y = std::min(min_road_y, c.position.y);
    }
    if (const auto* fest = traffic_host_->festival()) {
      for (const auto& fc : fest->cars()) min_road_y = std::min(min_road_y, fc.position.y);
    }
  }
  const float sea_level_y = std::min(-0.6f, float(min_road_y) - 2.4f);
  s.sys.gpu_host.set_ocean_plane(true, sea_level_y, {0.04f, 0.24f, 0.42f});

  if (log_startup) {
    std::printf("[FH2] post-zones: loaded=%zu active=%s\n", s.backend->post_zone_count(),
                (pz.matched && !pz.zone_name.empty()) ? pz.zone_name.c_str() : "default");
    std::printf("[FH2] ocean-plane: enabled sea_level_y=%.2fm (player_ground_y=%.2fm)\n", sea_level_y,
                float(player_gy));
  }
}

void Fh2SessionDirector::sync_showcase_pgeo_model(GameSession& s, std::string_view hint) {
  if (s.showroom_mode) return;
  if (!showcase_dir_.active()) {
    s.sys.gpu_host.clear_showcase_pgeo_model();
    return;
  }
  const auto* ev = showcase_dir_.active_event();
  const std::string slug = ev ? lower_ascii(ev->slug) : lower_ascii(hint);
  const std::string title = ev ? lower_ascii(ev->title) : std::string();
  const std::string rival = ev ? lower_ascii(ev->rival_vehicle) : std::string();
  const std::string h = lower_ascii(hint);
  auto has_kw = [&](std::string_view needle) {
    return slug.find(needle) != std::string::npos || title.find(needle) != std::string::npos ||
           rival.find(needle) != std::string::npos || h.find(needle) != std::string::npos;
  };
  std::vector<std::string> candidates;
  auto push_unique = [&](std::string_view stem) {
    if (stem.empty()) return;
    const std::string lo = lower_ascii(stem);
    for (const auto& existing : candidates) {
      if (lower_ascii(existing) == lo) return;
    }
    candidates.emplace_back(stem);
  };
  if (ev && !ev->pgeo_stem.empty()) push_unique(ev->pgeo_stem);
  if (has_kw("train") || has_kw("scotsman"))
    for (const char* st : {"Anim_WBTrain", "CutScene_VintageTrain", "Red_Arrows"}) push_unique(st);
  else if (has_kw("heli") || has_kw("chopper"))
    for (const char* st : {"ANIM_Attack_Helicopter_Showcase", "ANIM_Showcase_Event_Helicopter_Race", "Red_Arrows"})
      push_unique(st);
  else if (has_kw("cargo") || has_kw("c-130") || has_kw("c130") || has_kw("plane"))
    for (const char* st : {"Anim_Cargo_Plane_Showcase", "ANIM_Exhib_PlaneFlyover_001",
                           "ANIM_Showcase_Event_P51_Mustang_2", "Red_Arrows"})
      push_unique(st);
  else if (has_kw("crop") || has_kw("duster") || has_kw("biplane"))
    for (const char* st : {"ANIM_Crop_Duster_Showcase", "ANIM_Showcase_Event_Biplane_Race", "Red_Arrows"})
      push_unique(st);
  else if (has_kw("balloon") || has_kw("airship") || has_kw("blimp") || has_kw("dirigible"))
    for (const char* st : {"ANIM_Showcase_Event_Balloon_Race", "VEH_SC_AIRCRAFT_HotAirBalloon_A", "Red_Arrows"})
      push_unique(st);
  else if (has_kw("boat") || has_kw("coastal"))
    for (const char* st : {"ANIM_Attack_Helicopter_Showcase", "Red_Arrows"}) push_unique(st);
  else
    for (const char* st : {"Red_Arrows", "ANIM_Showcase_Event_P51_Mustang_2"}) push_unique(st);
  std::string last_err;
  for (const auto& stem : candidates) {
    std::string sc_err;
    if (s.sys.gpu_host.load_showcase_pgeo_model(s.vfs, stem, sc_err)) {
      std::printf("[FH2] showcase-pgeo: loaded '%s' for showcase '%s'\n", stem.c_str(),
                  ev ? ev->slug.c_str() : std::string(hint).c_str());
      return;
    }
    if (!sc_err.empty()) last_err = stem + ": " + sc_err;
  }
  if (!last_err.empty()) {
    std::fprintf(stderr, "[FH2] showcase-pgeo: all candidates failed (%s)\n", last_err.c_str());
  }
  s.sys.gpu_host.clear_showcase_pgeo_model();
}

void Fh2SessionDirector::setup_fnf_finish_waypoint(GameSession& s) {
  if (!fh2_session_ || s.sys.vehicles.empty()) return;
  const drive::Vec3 p0 = s.sys.vehicles[0]->position();
  const drive::Vec3 f0 = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  const double h0 = std::atan2(f0.x, f0.z);
  const traffic::Roads* roads_ptr =
      (fh2_session_->navigation().ready() && !fh2_session_->navigation().roads().roads().empty())
          ? &fh2_session_->navigation().roads()
          : nullptr;
  std::vector<GpsPathSample> fnf_path;
  double unused_phase = 0.0;
  bool unused_used = false;
  sample_nav_forward_chain(roads_ptr, p0, std::sin(h0), std::cos(h0), false, 0.0, 0.0, 700.0, 10.0, fnf_path,
                           unused_phase, unused_used);
  fnf_finish_pos_ = {p0.x + std::sin(h0) * 700.0, p0.y, p0.z + std::cos(h0) * 700.0};
  if (!fnf_path.empty()) {
    const auto& last = fnf_path.back();
    double hy = last.y;
    (void)s.backend->collision().sample_height(last.x, last.z, hy);
    fnf_finish_pos_ = {last.x, hy, last.z};
  }
  fnf_has_finish_ = true;
  map_waypoint_active_ = true;
  map_waypoint_hub_idx_ = -1;
  map_waypoint_pos_ = fnf_finish_pos_;
  if (fh2_session_->navigation().ready()) {
    (void)fh2_session_->navigation().set_gps_destination(
        fnf_finish_pos_[0], fnf_finish_pos_[2], traffic::GpsDestKind::kFestivalRace, "F&F Objective", p0.x, p0.z);
  }
}

bool Fh2SessionDirector::reload_world_or_hub(GameSession& s, std::string_view target_name, uint32_t /*target_laps*/,
                                             bool& out_success) {
  out_success = false;
  std::array<float, 3> hpos{};
  float hhead = 0.0f;
  const auto* hub = fh2_session_ ? fh2_session_->catalog().find_hub_by_key(target_name) : nullptr;
  const bool have_world = world::try_hub_spawn_for_name(target_name, hpos, &hhead);
  if (!hub && !have_world) return true;
  if (hub) hpos = {float(hub->position[0]), float(hub->position[1]), float(hub->position[2])};

  auto ow = std::make_unique<world::OpenWorldBackend>();
  auto manifest = fh2_mod_.default_world_manifest();
  manifest.default_spawn = hpos;
  manifest.default_heading_rad = hhead;
  std::string rerr;
  if (!ow->open_from_vfs(s.vfs, manifest, hpos[0], hpos[2], 500.0, &rerr)) {
    std::fprintf(stderr, "[%s] hot-reload hub '%.*s' failed: %s\n", s.badge.c_str(), int(target_name.size()),
                 target_name.data(), rerr.c_str());
    return true;
  }

  drain_fh2_async_world_for_teleport(s);
  world::AnimatedWorldSystem::clear_last_ground(nullptr);
  s.backend = std::move(ow);
  s.uploaded_world_gen = s.backend->visual_generation();
  s.sys.ground = s.backend->collision().ground() ? s.backend->collision().ground() : &s.sys.fallback_ground;
  if (s.anim_world_loaded) {
    s.anim_world.invalidate_spectator_ground_cache();
    s.anim_world.invalidate_grass_ground_cache();
  }
  if (s.smash_world_loaded) s.smash_world.clear_debris();
  if (showcase_dir_.active()) {
    showcase_dir_.reset();
    s.sys.gpu_host.clear_showcase_pgeo_model();
  }
  size_t ntris = 0, ntex = 0;
  (void)s.sys.gpu_host.upload_world(*s.backend, s.mat_profile, nullptr, s.vfs, ntris, ntex, rerr);
  const auto sp = s.backend->manifest().default_spawn;
  const double gy = sample_fh2_safe_road_ground_y(s.backend->collision(), double(sp[0]), double(sp[2]), double(sp[1]));
  s.sys.vehicles[0]->reset(drive::Vec3{double(sp[0]), gy + 0.18, double(sp[2])}, double(hhead));
  s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
  reset_relocated_activities(fh2_session_.get(), s.sys.vehicles[0]->position());
  finalize_fh2_teleport_camera_and_state(s, fh2_session_.get(), audio_bridge_, target_name, /*play_audio_cue=*/false);
  repopulate_world_traffic_and_traps(s);
  skill_chain_.clear_active_chain();
  car_meet_active_ = false;
  car_meet_cars_.clear();
  h2h_.cancel();
  map_waypoint_active_ = false;
  map_waypoint_hub_idx_ = -1;
  if (fh2_session_) {
    fh2_session_->navigation().clear_gps();
    fh2_session_->leave_car_meet();
    populate_shell_career_events(s);
  }
  sync_shell_and_map_state(s);
  s.skid_sys.clear();
  s.reset_rewind_all();
  s.zone_blender.initialized = false;
  s.have_uploaded_tod_lut = false;
  if (s.win) {
    const std::string wt = "Shift Engine [" + s.badge + "] \xE2\x80\x94 " + s.track_label;
    SDL_SetWindowTitle(s.win, wt.c_str());
  }
  std::printf("[%s] hot-reload hub -> %s (chunks=%zu tris=%zu)\n", s.badge.c_str(), s.track_label.c_str(),
              s.sys.gpu_host.world_chunk_count(), ntris);
  out_success = true;
  return true;
}

bool Fh2SessionDirector::fast_travel_to_world_pos(GameSession& s, double wx, double wz, std::string_view label,
                                                  bool is_hub) {
  if (!fh2_session_ || s.sys.vehicles.empty() || !shift::games::fh2::Fh2GpsNavigator::valid_position(wx, wz))
    return false;
  const bool ft_cheat = s.fast_travel_anywhere_cheat;
  if (!ft_cheat && !fh2_session_->can_fast_travel(is_hub)) {
    fast_travel_banner_timer_ = 3.2f, fast_travel_banner_title_ = "FAST TRAVEL ANYWHERE LOCKED";
    fast_travel_banner_detail_ = "UNLOCK THE 'FAST TRAVEL ANYWHERE' PERK TO TRAVEL OFF-HUB";
    return false;
  }
  double tx = wx, ty = 0.0, tz = wz, thead = 0.0;
  const auto& catalog = fh2_session_->catalog();
  const auto& nav = fh2_session_->navigation();
  const auto* hub = is_hub ? catalog.find_hub_by_key(label) : nullptr;
  if (is_hub && !hub) {
    const auto pin = std::ranges::find_if(
        catalog.hubs, [wx, wz](const auto& h) { return h.position[0] == wx && h.position[2] == wz; });
    if (pin != catalog.hubs.end()) hub = &*pin;
  }
  auto snap_to_road = [&](double max_d) -> bool {
    if (!nav.ready() || nav.roads().roads().empty()) return false;
    const auto hit = nav.roads().nearest(wx, wz, /*traffic_only=*/true, max_d);
    if (hit.road < 0) return false;
    std::array<double, 2> tan{0.0, 1.0};
    const traffic::P3 pt = nav.roads().point_at(hit.road, hit.s, nullptr, &tan);
    tx = pt.x, ty = pt.y, tz = pt.z, thead = std::atan2(tan[0], tan[1]);
    return true;
  };
  if (hub) {
    tx = hub->position[0], ty = hub->position[1], tz = hub->position[2];
    std::array<float, 3> hp{};
    float hh = 0.0f;
    if (world::try_hub_spawn_for_name(hub->key, hp, &hh)) tx = hp[0], ty = hp[1], tz = hp[2], thead = hh;
    const auto* exit = catalog.find_destination_exit(hub->key);
    if (nav.ready() && exit && !exit->forward.empty() && !exit->points.empty() &&
        std::hypot(exit->points.front()[0] - hub->position[0], exit->points.front()[2] - hub->position[2]) <=
            hub->hub_trigger_radius_m) {
      if (const auto sp = freeroam::project_hub_spawn_to_road(nav.roads(), hub->position, hub->hub_trigger_radius_m,
                                                              exit->forward.front()))
        tx = sp->position[0], ty = sp->position[1], tz = sp->position[2], thead = sp->yaw_rad;
    }
  } else {
    (void)snap_to_road(ft_cheat ? 85.0 : 2500.0);
  }
  const int64_t cost_cr = ft_cheat ? 0 : fh2_session_->fast_travel_cost_cr();
  const int64_t credits = fh2_session_->progression().credits();
  if (cost_cr > credits) {
    fast_travel_banner_timer_ = 3.0f, fast_travel_banner_title_ = "FAST TRAVEL UNAVAILABLE";
    fast_travel_banner_detail_ =
        "NEED " + format_comma_int(int(cost_cr)) + " CR (HAVE " + format_comma_int(int(credits)) + " CR)";
    return false;
  }

  auto ow = std::make_unique<world::OpenWorldBackend>();
  auto manifest = fh2_mod_.default_world_manifest();
  manifest.default_spawn = {float(tx), float(ty), float(tz)}, manifest.default_heading_rad = float(thead);
  std::string rerr;
  if (!ow->open_from_vfs(s.vfs, manifest, tx, tz, 500.0, &rerr)) return false;
  double dry_y = 0.0;
  if (ft_cheat && !hub && (!ow->collision().sample_height(tx, tz, dry_y) || !std::isfinite(dry_y) || dry_y <= 0.25)) {
    if (!snap_to_road(3500.0)) return false;
    manifest.default_spawn = {float(tx), float(ty), float(tz)}, manifest.default_heading_rad = float(thead);
    if (!ow->open_from_vfs(s.vfs, manifest, tx, tz, 500.0, &rerr)) return false;
  }
  if (!fh2_session_->fast_travel_to({tx, ty, tz}, is_hub, nullptr, ft_cheat)) return false;
  map_waypoint_active_ = false, map_waypoint_hub_idx_ = -1, fh2_session_->navigation().clear_gps();
  drain_fh2_async_world_for_teleport(s);
  world::AnimatedWorldSystem::clear_last_ground(nullptr);
  s.backend = std::move(ow);
  s.uploaded_world_gen = s.backend->visual_generation();
  s.sys.ground = s.backend->collision().ground() ? s.backend->collision().ground() : &s.sys.fallback_ground;
  if (s.anim_world_loaded) {
    s.anim_world.invalidate_spectator_ground_cache();
    s.anim_world.invalidate_grass_ground_cache();
  }
  if (s.smash_world_loaded) s.smash_world.clear_debris();
  if (showcase_dir_.active()) showcase_dir_.reset(), s.sys.gpu_host.clear_showcase_pgeo_model();
  size_t ntris = 0, ntex = 0;
  (void)s.sys.gpu_host.upload_world(*s.backend, s.mat_profile, nullptr, s.vfs, ntris, ntex, rerr);

  const double gy = sample_fh2_safe_road_ground_y(s.backend->collision(), tx, tz, ty);
  s.sys.vehicles[0]->reset(drive::Vec3{tx, gy + 0.18, tz}, thead);
  s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
  reset_relocated_activities(fh2_session_.get(), s.sys.vehicles[0]->position());
  finalize_fh2_teleport_camera_and_state(s, fh2_session_.get(), audio_bridge_, hub ? hub->key : std::string_view{},
                                         /*play_audio_cue=*/true);
  repopulate_world_traffic_and_traps(s);
  skill_chain_.clear_active_chain(), car_meet_active_ = false, car_meet_cars_.clear(), h2h_.cancel();
  showdown_.active = false, fh2_session_->leave_car_meet(), s.skid_sys.clear(), s.reset_rewind_all();
  s.zone_blender.initialized = false, s.have_uploaded_tod_lut = false;

  s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
  fast_travel_banner_timer_ = 3.8f;
  fast_travel_banner_title_ = "FAST TRAVELED TO " + upper_ascii(label);
  fast_travel_banner_detail_ = cost_cr <= 0 ? "FREE FAST TRAVEL" : ("-" + format_comma_int(int(cost_cr)) + " CR");
  sync_shell_and_map_state(s);
  if (!s.cfg->no_save) queue_async_save(s);
  std::printf("[FH2] fast-travel-anywhere -> (%.1f, %.1f) '%.*s' (%s)\n", tx, tz, int(label.size()), label.data(),
              fast_travel_banner_detail_.c_str());
  return true;
}

void Fh2SessionDirector::toggle_map_waypoint_from_selection(GameSession& s, int hub_index) {
  if (!fh2_session_ || s.sys.vehicles.empty()) return;
  const auto& cursor = freeroam_ui_;
  const auto& hubs = fh2_session_->catalog().hubs;
  const auto* hub = hub_index >= 0 && size_t(hub_index) < hubs.size() ? &hubs[size_t(hub_index)] : nullptr;
  if (!hub && !cursor.map_cursor.initialized()) return;
  const double wx = hub ? hub->position[0] : cursor.map_snapped_wx;
  const double wz = hub ? hub->position[2] : cursor.map_snapped_wz;
  const bool is_hub = hub || cursor.map_snapped_is_hub;
  const std::string label = hub ? hub->display_name : cursor.map_snapped_title;
  if (!shift::games::fh2::Fh2GpsNavigator::valid_position(wx, wz)) return;
  auto& nav = fh2_session_->navigation();
  const auto& gps = nav.gps_navigator();
  if (gps.active() && std::hypot(gps.route().dest_x - wx, gps.route().dest_z - wz) < 35.0) {
    nav.clear_gps();
    audio_bridge_.play_ui_event("Map_RouteRemove", "H_MAP");
    board_toast_title_ = "GPS WAYPOINT CLEARED";
  } else {
    const auto vp = s.sys.vehicles.front()->position();
    const auto kind = is_hub ? traffic::GpsDestKind::kFestival : traffic::GpsDestKind::kGeneric;
    const auto prompt = nav.set_gps_destination(wx, wz, kind, label, vp.x, vp.z);
    audio_bridge_.trigger_gps_prompt(prompt);
    audio_bridge_.play_ui_event(gps.active() ? "Map_RouteAdd" : "Map_RouteChangeDisallowed", "H_MAP");
    if (gps.active()) freeroam_ui_.trigger_route_reveal(gps.route().total_length);
    if (const char* vo = route_vo_trigger_for_dest_kind(kind); vo && gps.active()) audio_bridge_.trigger_vo(vo);
    board_toast_title_ = gps.active() ? "GPS ROUTE SET" : "GPS ROUTE UNAVAILABLE";
  }
  map_waypoint_active_ = gps.active();
  map_waypoint_hub_idx_ = map_waypoint_active_ && is_hub ? (hub ? hub_index : cursor.map_snapped_hub_idx) : -1;
  map_waypoint_pos_ = {wx, 0.0, wz};
  board_toast_timer_ = 3.2f;
  board_toast_detail_ = upper_ascii(label);
}

void Fh2SessionDirector::teleport_to_coastal_spawn(GameSession& s) {
  if (s.showroom_mode || s.sys.vehicles.empty()) return;
  const auto sp = shift::games::fh2::Fh2FlowController::coastal_arrival_spawn();
  constexpr int kCastellettoArrivalRoute = 3333;
  if (s.smash_world_loaded) s.smash_world.set_active_route(kCastellettoArrivalRoute);
  if (s.current_hub_name != "Castelletto") {
    auto ow = std::make_unique<world::OpenWorldBackend>();
    ow->set_active_route(kCastellettoArrivalRoute);
    auto manifest = fh2_mod_.default_world_manifest();
    manifest.default_spawn = {float(sp.x), float(sp.y), float(sp.z)};
    manifest.default_heading_rad = float(sp.heading_rad);
    std::string rerr;
    if (ow->open_from_vfs(s.vfs, manifest, sp.x, sp.z, 600.0, &rerr)) {
      s.sys.renderer.wait_idle();
      world::AnimatedWorldSystem::clear_last_ground(nullptr);
      s.backend = std::move(ow);
      s.uploaded_world_gen = s.backend->visual_generation();
      s.sys.ground = s.backend->collision().ground() ? s.backend->collision().ground() : &s.sys.fallback_ground;
      if (s.anim_world_loaded) {
        s.anim_world.invalidate_spectator_ground_cache();
        s.anim_world.invalidate_grass_ground_cache();
      }
      if (s.smash_world_loaded) s.smash_world.clear_debris();
      size_t ntris = 0, ntex = 0;
      (void)s.sys.gpu_host.upload_world(*s.backend, s.mat_profile, nullptr, s.vfs, ntris, ntex, rerr);
      s.current_hub_name = "Castelletto";
      s.track_label = s.default_world + " (Castelletto)";
      std::printf("[FH2] boot-flow: coastal spawn loaded Castelletto waterfront (chunks=%zu tris=%zu)\n",
                  s.sys.gpu_host.world_chunk_count(), ntris);
    } else {
      std::fprintf(stderr, "[FH2] boot-flow: Castelletto coastal reload warning: %s\n", rerr.c_str());
    }
  }

  double gy = sp.y;
  if (double hit_y = sp.y; s.backend->collision().sample_height(sp.x, sp.z, hit_y)) {
    // Guard against multi-deck coastal walls returning an under-road elevation below the road deck.
    gy = (hit_y >= sp.y - 0.45) ? hit_y : sp.y;
  }
  s.sys.vehicles[0]->reset(drive::Vec3{sp.x, gy + 0.22, sp.z}, sp.heading_rad);
  s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
  if (s.sys.vehicles[0]->position().y < sp.y - 0.40) {
    s.sys.vehicles[0]->reset(drive::Vec3{sp.x, sp.y + 0.12, sp.z}, sp.heading_rad);
  }
  const bool live_arrival_drive =
      !boot_flow_.enabled() || boot_flow_.controller().stage() == shift::games::fh2::Fh2FlowStage::kHuracanArrivalDrive;
  if (s.backend) s.backend->set_active_route(kCastellettoArrivalRoute);
  arrival_handoff_active_ = live_arrival_drive;
  arrival_handoff_elapsed_s_ = 0.0;
  if (live_arrival_drive) {
    constexpr double kArrivalRollSpeedMps = 31.29;
    const drive::Vec3 settled_pos = s.sys.vehicles[0]->position();
    s.sys.vehicles[0]->launch(settled_pos, sp.heading_rad, kArrivalRollSpeedMps);
  }
  s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]);
  s.sys.drive_cam.reset();
  s.sys.drive_cam_stepped = false;

  // Retail Combo_Colors 0xDCB402 Giallo Midas metallic paint for the FH2 Huracan arrival drive.
  if (!s.has_livery_base_paint && !s.sys.car_paints.empty()) {
    constexpr std::array<float, 3> kGialloMidas{0.863f, 0.706f, 0.008f};
    s.sys.car_paints[0] = kGialloMidas;
    s.livery_base_paint = kGialloMidas;
    s.sys.gpu_host.set_player_body_paint(s.player_asset_idx, kGialloMidas, cars::PaintFinish::kMetallic);
  }

  if (!s.cfg->hour_explicit) apply_tod_hour(s, live_arrival_drive ? 13.0 : 9.25, /*reset_exposure=*/true);

  const drive::Vec3 p0 = s.sys.vehicles[0]->position();
  if (fh2_session_) {
    const auto& fest = boot_flow_.controller().festival_waypoint();
    map_waypoint_active_ = true;
    map_waypoint_hub_idx_ = -1;
    map_waypoint_pos_ = fest;
    if (fh2_session_->navigation().ready()) {
      (void)fh2_session_->navigation().set_gps_destination(fest[0], fest[2], traffic::GpsDestKind::kFestival,
                                                           "Horizon Festival", p0.x, p0.z,
                                                           traffic::GpsRouting::kInitialExperience);
    }
  }
  reset_relocated_activities(fh2_session_.get(), p0);
  if (traffic_host_) traffic_host_->clear_agents();
  speed_traps_.clear();
  board_debris_.clear();
  sync_ocean_and_post_zone(s, /*log_startup=*/false);
  skill_chain_.clear_active_chain();
  s.skid_sys.clear();
  s.reset_rewind_all();
  s.zone_blender.initialized = false;
  s.have_uploaded_tod_lut = false;
  flow_last_pos_ = p0;
}

void Fh2SessionDirector::repopulate_world_traffic_and_traps(GameSession& s) {
  if (s.showroom_mode || s.sys.vehicles.empty()) return;
  const drive::Vec3 p0 = s.sys.vehicles[0]->position();
  reset_relocated_activities(fh2_session_.get(), p0);
  const drive::Vec3 f0 = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  if (traffic_host_)
    traffic_host_->repopulate(p0, f0, *s.sys.ground, s.has_tod ? s.tod_clock.tod_sec : s.cfg->hour * 3600.0);
  populate_speed_traps(s);
  board_debris_.clear();
  sync_ocean_and_post_zone(s, /*log_startup=*/false);
}

void Fh2SessionDirector::teleport_to_festival_point(GameSession& s, const std::array<double, 3>& target_pos,
                                                    double heading_rad, bool is_autoshow_stage) {
  if (s.showroom_mode || s.sys.vehicles.empty()) return;
  const drive::Vec3 cur = s.sys.vehicles[0]->position();
  const double dist_m = std::hypot(cur.x - target_pos[0], cur.z - target_pos[2]);
  if (dist_m > 220.0) {
    auto ow = std::make_unique<world::OpenWorldBackend>();
    auto manifest = fh2_mod_.default_world_manifest();
    manifest.default_spawn = {float(target_pos[0]), float(target_pos[1]), float(target_pos[2])};
    manifest.default_heading_rad = float(heading_rad);
    std::string rerr;
    if (ow->open_from_vfs(s.vfs, manifest, target_pos[0], target_pos[2], 500.0, &rerr)) {
      drain_fh2_async_world_for_teleport(s);
      world::AnimatedWorldSystem::clear_last_ground(nullptr);
      s.backend = std::move(ow);
      s.uploaded_world_gen = s.backend->visual_generation();
      s.sys.ground = s.backend->collision().ground() ? s.backend->collision().ground() : &s.sys.fallback_ground;
      if (s.anim_world_loaded) {
        s.anim_world.invalidate_spectator_ground_cache();
        s.anim_world.invalidate_grass_ground_cache();
      }
      if (s.smash_world_loaded) s.smash_world.clear_debris();
      size_t ntris = 0, ntex = 0;
      (void)s.sys.gpu_host.upload_world(*s.backend, s.mat_profile, nullptr, s.vfs, ntris, ntex, rerr);
      s.current_hub_name = "Nice";
      s.track_label = s.default_world + " (Nice)";
    }
  }
  double gy = target_pos[1];
  (void)s.backend->collision().sample_height(target_pos[0], target_pos[2], gy);
  s.sys.vehicles[0]->reset(drive::Vec3{target_pos[0], gy + 0.18, target_pos[2]}, heading_rad);
  s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
  arrival_handoff_active_ = false;
  arrival_handoff_elapsed_s_ = 0.0;
  s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]);
  if (is_autoshow_stage) {
    reset_relocated_activities(fh2_session_.get(), s.sys.vehicles[0]->position());
    if (traffic_host_) traffic_host_->clear_agents();
    speed_traps_.clear();
    board_debris_.clear();
    sync_ocean_and_post_zone(s, /*log_startup=*/false);
  } else {
    repopulate_world_traffic_and_traps(s);
  }
  skill_chain_.clear_active_chain();
  s.skid_sys.clear();
  s.reset_rewind_all();
  s.zone_blender.initialized = false;
  s.have_uploaded_tod_lut = false;
  flow_last_pos_ = s.sys.vehicles[0]->position();
}

const shift::games::fh2::Fh2BucketListDef* Fh2SessionDirector::find_nearby_bucket_list(double px, double pz) const {
  if (!fh2_session_) return nullptr;
  const int direct_id = fh2_session_->bucket_list().find_nearby_trigger({px, 0.0, pz});
  if (direct_id > 0) return fh2_session_->catalog().find_bucket_list(direct_id);
  const shift::games::fh2::Fh2BucketListDef* best = nullptr;
  double best_d = 35.0;
  for (const auto& bl : fh2_session_->bucket_list().definitions()) {
    const double d = std::hypot(px - bl.start_pos[0], pz - bl.start_pos[2]);
    if (d <= best_d) {
      best_d = d;
      best = &bl;
    }
  }
  return best;
}

bool Fh2SessionDirector::find_nearby_festival_or_hub(const GameSession& s, double px, double pz,
                                                     std::string& out_label) const {
  if (!fh2_session_) return false;
  const double speed_mph = s.sys.vehicles.empty() ? 0.0 : std::fabs(s.sys.vehicles[0]->speed()) * 2.23693629;
  const auto* hub = fh2_session_->catalog().find_nearby_hub_trigger(px, pz, speed_mph);
  if (!hub) return false;
  out_label = upper_ascii(s.resolve_localized_text(hub->display_name, hub->display_name));
  return true;
}

const shift::games::fh2::Fh2EventTriggerDef* Fh2SessionDirector::find_nearby_event_trigger(const GameSession& s) const {
  if (!fh2_session_ || s.sys.vehicles.empty() || garage_flow_.is_active() || car_meet_active_ ||
      showcase_dir_.active() || showdown_.active || h2h_.active() || fh2_session_->bucket_list().is_active()) {
    return nullptr;
  }
  const auto* car = s.catalog ? s.catalog->find_car_by_media(s.car_stats.media_name) : nullptr;
  const auto* series = fh2_session_->destination_championship(car ? car->id : 0);
  const auto pos = s.sys.vehicles[0]->position();
  const double speed_mph = std::fabs(s.sys.vehicles[0]->speed()) * 2.23693629;
  const shift::games::fh2::Fh2EventTriggerDef* best = nullptr;
  double best_dist = std::numeric_limits<double>::infinity();
  for (const auto& event : fh2_session_->catalog().event_triggers) {
    const double dist = std::hypot(pos.x - event.position[0], pos.y - event.position[1], pos.z - event.position[2]);
    if (dist <= event.radius_m && dist < best_dist && speed_mph <= event.max_mph &&
        fh2_session_->destination_event_available(event, series))
      best = &event, best_dist = dist;
  }
  return best;
}

void Fh2SessionDirector::apply_tod_hour(GameSession& s, double hour, bool reset_exposure) {
  if (!std::isfinite(hour)) return;
  s.tod_clock.set_hour(hour);
  if (s.has_tod) {
    s.tod_state = s.tod_system.evaluate(s.tod_clock);
    calibrate_tod_state(s.tod_state);
    if (s.sky_model) {
      s.sky_sample = s.sky_model->evaluate(float(s.tod_clock.hour()));
      std::string sky_err;
      (void)s.sys.gpu_host.upload_sky_dome(s.sky_sample, sky_err);
    }
    on_tod_hour_changed(s.tod_clock.hour());
  }
  s.zone_blender.initialized = false;
  s.have_uploaded_tod_lut = false;
  if (reset_exposure) s.sys.renderer.reset_auto_exposure();
}

void Fh2SessionDirector::store_freeroam_return(const GameSession& s) {
  const drive::Vec3 cur_p = s.sys.vehicles[0]->position();
  const drive::Vec3 cur_f = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  freeroam_return_pos_ = {cur_p.x, cur_p.y, cur_p.z};
  freeroam_return_heading_ = std::atan2(cur_f.x, cur_f.z);
  freeroam_return_tod_hour_ = s.has_tod ? s.tod_clock.hour() : s.cfg->hour;
  return_clock_paused_ = s.tod_clock.paused;
  has_freeroam_return_ = true;
}

bool Fh2SessionDirector::prepare_destination_championship_grid(GameSession& s) {
  if (s.showroom_mode || !fh2_session_ || s.sys.vehicles.empty()) return false;
  const auto& cat = fh2_session_->catalog();
  const auto* active_cc = s.catalog ? s.catalog->find_car_by_media(s.car_stats.media_name) : nullptr;
  const auto* series = fh2_session_->destination_championship(active_cc ? active_cc->id : 0);
  if (!series || !fh2_session_->championship().start(*series, cat.find_bucket(series->car_bucket_id),
                                                     build_eligibility_for_car(active_cc), &s.vfs, nullptr,
                                                     race_ui_flow_.pending_event_id)) {
    return false;
  }
  clear_active_side_modes(s);
  if (traffic_host_) traffic_host_->clear_agents();
  ensure_race_ai_grid(s, 8u);
  if (!setup_championship_route(s)) return false;
  s.sys.director.set_phase(race::RacePhase::kPreRace);
  s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]);
  s.sys.drive_cam.reset();
  s.sys.has_vehicle_poses_before = false;
  s.skid_sys.clear();
  s.reset_rewind_all();
  race_ui_flow_.grid_prepared = true;
  queue_async_save(s);
  return true;
}

}  // namespace carview
