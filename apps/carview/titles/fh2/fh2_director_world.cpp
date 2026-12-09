#include "titles/fh2/fh2_director.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "runtime/game_session.h"
#include "runtime/open_world_traffic_host.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_freeroam_activities.h"
#include "titles/fh2/fh2_gps_checkpoints.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"

namespace carview {

using shift::core::lower_ascii;
using shift::core::upper_ascii;

void Fh2SessionDirector::populate_speed_traps(GameSession& s) {
  speed_traps_.clear();
  if (s.showroom_mode || !fh2_session_) return;
  shift::games::fh2::Fh2Catalog::set_active_catalog(&fh2_session_->catalog());
  const traffic::Roads* roads_ptr = fh2_session_->navigation().ready() ? &fh2_session_->navigation().roads() : nullptr;
  const auto* st = fh2_session_->collectibles().speed_tracker();

  for (const auto& t : fh2_session_->catalog().speed_activities.traps) {
    Fh2SpeedTrapInstance inst{};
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
  if (s.showroom_mode || s.sys.vehicles.empty()) {
    s.sys.gpu_host.set_regional_grading(RegionalGradingParams{});
    s.sys.gpu_host.set_ocean_plane(false, -100.0f);
    return;
  }
  const drive::Vec3 ppos = s.sys.vehicles[0]->position();
  const world::WorldPostGradingSample pz = s.backend->sample_post_zone(ppos.x, ppos.z);
  RegionalGradingParams rg{};
  rg.active = pz.matched;
  rg.tint_rgb = pz.tint_rgb;
  rg.fog_rgb = pz.fog_rgb;
  rg.fog_density = pz.fog_density;
  rg.warmth = pz.warmth;
  rg.saturation = pz.saturation;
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
  s.sys.gpu_host.set_ocean_plane(player_gy <= 15.0, sea_level_y, {0.04f, 0.24f, 0.42f});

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
  std::vector<Fh2GpsPathSample> fnf_path;
  double unused_phase = 0.0;
  bool unused_used = false;
  sample_fh2_nav_forward_chain(roads_ptr, p0, std::sin(h0), std::cos(h0), false, 0.0, 0.0, 700.0, 10.0, fnf_path,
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
  s.current_hub_name = std::string(target_name);
  s.track_label = s.default_world + " (" + s.current_hub_name + ")";

  const auto sp = s.backend->manifest().default_spawn;
  const double gy = sample_fh2_safe_road_ground_y(s.backend->collision(), double(sp[0]), double(sp[2]), double(sp[1]));
  s.sys.vehicles[0]->reset(drive::Vec3{double(sp[0]), gy + 0.18, double(sp[2])}, double(hhead));
  s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
  finalize_fh2_teleport_camera_and_state(s, fh2_session_.get(), audio_bridge_, target_name, /*play_audio_cue=*/false);
  if (!s.showroom_mode && !s.sys.vehicles.empty()) {
    repopulate_world_traffic_and_traps(s);
    sync_ocean_and_post_zone(s, /*log_startup=*/true);
  }
  skill_chain_.clear_active_chain();
  car_meet_active_ = false;
  car_meet_cars_.clear();
  h2h_.cancel();
  if (traffic_host_) traffic_host_->set_hidden_drivatar(-1);
  if (fh2_session_) {
    fh2_session_->leave_car_meet();
    populate_shell_career_events(s);
  }
  sync_map_selection_to_hub(s, s.current_hub_name);
  sync_shell_and_map_state(s);
  s.skid_sys.clear();
  s.reset_rewind_all();
  s.zone_blender.initialized = false;
  s.have_uploaded_tod_lut = false;
  if (s.win) {
    const std::string wt = "Shift Engine [" + s.badge + "] — " + s.track_label;
    SDL_SetWindowTitle(s.win, wt.c_str());
  }
  std::printf("[%s] hot-reload hub -> %s (chunks=%zu tris=%zu)\n", s.badge.c_str(), s.track_label.c_str(),
              s.sys.gpu_host.world_chunk_count(), ntris);
  out_success = true;
  return true;
}

bool Fh2SessionDirector::fast_travel_to_world_pos(GameSession& s, double wx, double wz, std::string_view label,
                                                  bool is_hub) {
  if (!fh2_session_ || s.sys.vehicles.empty()) return false;
  if (!fh2_session_->can_fast_travel(is_hub)) {
    fast_travel_banner_timer_ = 3.2f;
    fast_travel_banner_title_ = "FAST TRAVEL ANYWHERE LOCKED";
    fast_travel_banner_detail_ = "UNLOCK THE 'FAST TRAVEL ANYWHERE' PERK TO TRAVEL OFF-HUB";
    return false;
  }

  double tx = wx, ty = 0.0, tz = wz, thead = 0.0;
  if (const auto* hub = is_hub ? fh2_session_->catalog().find_hub_by_key(label) : nullptr) {
    tx = hub->position[0], ty = hub->position[1], tz = hub->position[2];
    std::array<float, 3> hp{};
    float hh = 0.0f;
    if (world::try_hub_spawn_for_name(label, hp, &hh)) {
      tx = double(hp[0]), ty = double(hp[1]), tz = double(hp[2]), thead = double(hh);
    }
  } else if (fh2_session_->navigation().ready() && !fh2_session_->navigation().roads().roads().empty()) {
    const auto& roads = fh2_session_->navigation().roads();
    const auto hit = roads.nearest(wx, wz, /*drivable_only=*/false, /*max_dist=*/2500.0);
    if (hit.road >= 0) {
      std::array<double, 2> tan{0.0, 1.0};
      const traffic::P3 pt = roads.point_at(hit.road, hit.s, nullptr, &tan);
      tx = pt.x;
      ty = pt.y;
      tz = pt.z;
      thead = std::atan2(tan[0], tan[1]);
    }
  }

  const auto hs_before = fh2_session_->hud_summary();
  const int64_t cost_cr = fh2_session_->fast_travel_cost_cr();
  const bool is_free = (cost_cr <= 0) || (hs_before.fast_travel_boards_smashed >= 50);
  std::string ft_err;
  if (!fh2_session_->fast_travel_to({tx, ty, tz}, is_hub, &ft_err)) {
    fast_travel_banner_timer_ = 3.0f;
    fast_travel_banner_title_ = "FAST TRAVEL UNAVAILABLE";
    fast_travel_banner_detail_ = "NEED " + format_comma_int(int(cost_cr)) + " CR (HAVE " +
                                 format_comma_int(int(fh2_session_->progression().credits())) + " CR)";
    return false;
  }

  auto ow = std::make_unique<world::OpenWorldBackend>();
  auto manifest = fh2_mod_.default_world_manifest();
  manifest.default_spawn = {float(tx), float(ty), float(tz)};
  manifest.default_heading_rad = float(thead);
  std::string rerr;
  if (!ow->open_from_vfs(s.vfs, manifest, tx, tz, 500.0, &rerr)) {
    if (!is_free && cost_cr > 0) fh2_session_->progression().add_credits(cost_cr, false);
    return false;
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

  const double gy = sample_fh2_safe_road_ground_y(s.backend->collision(), tx, tz, ty);
  s.sys.vehicles[0]->reset(drive::Vec3{tx, gy + 0.18, tz}, thead);
  s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
  finalize_fh2_teleport_camera_and_state(s, fh2_session_.get(), audio_bridge_, is_hub ? label : std::string_view{},
                                         /*play_audio_cue=*/true);
  repopulate_world_traffic_and_traps(s);
  skill_chain_.clear_active_chain();
  car_meet_active_ = false;
  car_meet_cars_.clear();
  h2h_.cancel();
  if (traffic_host_) traffic_host_->set_hidden_drivatar(-1);
  showdown_.active = false;
  fh2_session_->leave_car_meet();
  map_waypoint_active_ = false;
  map_waypoint_hub_idx_ = -1;
  fh2_session_->navigation().clear_gps();
  s.skid_sys.clear();
  s.reset_rewind_all();
  s.zone_blender.initialized = false;
  s.have_uploaded_tod_lut = false;

  s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
  fast_travel_banner_timer_ = 3.8f;
  fast_travel_banner_title_ = "FAST TRAVELED TO " + upper_ascii(label);
  fast_travel_banner_detail_ = is_free ? "FREE FAST TRAVEL" : ("-" + format_comma_int(int(cost_cr)) + " CR");
  sync_shell_and_map_state(s);
  if (!s.cfg->no_save) (void)fh2_session_->save(nullptr);
  std::printf("[FH2] fast-travel-anywhere -> (%.1f, %.1f) '%.*s' (%s)\n", tx, tz, int(label.size()), label.data(),
              fast_travel_banner_detail_.c_str());
  return true;
}

void Fh2SessionDirector::try_map_fast_travel(GameSession& s) {
  const auto& ms = s.sys.ui4_host.fh2_map_state();
  if (fh2_session_ && fh2_session_->can_fast_travel(/*is_hub=*/false) && std::hypot(ms.pan_u, ms.pan_v) > 0.02f) {
    const float zoom = std::clamp(ms.zoom, 1.0f, 2.6f);
    const float half_u = 0.5f / zoom;
    const float half_v = 0.5f / zoom;
    float hu = 0.5f, hv = 0.5f;
    const char* sel_hub = MultiGameUi4Host::fh2_map_hub_name(ms.selected_hub_idx);
    std::array<float, 3> hpos{};
    if (sel_hub && world::try_hub_spawn_for_name(sel_hub, hpos)) {
      (void)fh2_map_world_to_uv(double(hpos[0]), double(hpos[2]), hu, hv);
    }
    const float cu = std::clamp(0.5f + ms.pan_u + (zoom > 1.05f ? (hu - 0.5f) * 0.65f : 0.0f), half_u, 1.0f - half_u);
    const float cv = std::clamp(0.5f + ms.pan_v + (zoom > 1.05f ? (hv - 0.5f) * 0.65f : 0.0f), half_v, 1.0f - half_v);
    double wx = 0.0, wz = 0.0;
    if (fh2_map_uv_to_world(cu, cv, wx, wz)) {
      (void)fast_travel_to_world_pos(s, wx, wz, "SOUTHERN EUROPE ROAD", /*is_hub=*/false);
      return;
    }
  }

  const char* hub_cstr = MultiGameUi4Host::fh2_map_hub_name(ms.selected_hub_idx);
  if (!hub_cstr || hub_cstr[0] == '\0') return;
  const std::string target_hub(hub_cstr);

  bool is_free = ms.fast_travel_free;
  int64_t cost_cr = ms.fast_travel_cost_cr;
  if (fh2_session_) {
    const auto hs = fh2_session_->hud_summary();
    cost_cr = fh2_session_->fast_travel_cost_cr();
    is_free = (cost_cr <= 0) || (hs.fast_travel_boards_smashed >= 50);
    if (is_free) cost_cr = 0;
    if (!is_free && !fh2_session_->progression().spend_credits(cost_cr)) {
      fast_travel_banner_timer_ = 3.0f;
      fast_travel_banner_title_ = "FAST TRAVEL UNAVAILABLE";
      fast_travel_banner_detail_ = "NEED " + format_comma_int(int(cost_cr)) + " CR (HAVE " +
                                   format_comma_int(int(fh2_session_->progression().credits())) + " CR)";
      std::printf("[FH2] fast-travel to '%s' blocked: need %lld CR (have %lld CR)\n", target_hub.c_str(),
                  static_cast<long long>(cost_cr), static_cast<long long>(fh2_session_->progression().credits()));
      return;
    }
  }

  if (s.reload_world_or_hub(target_hub, 1u)) {
    s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
    map_waypoint_active_ = false;
    map_waypoint_hub_idx_ = -1;
    if (fh2_session_) fh2_session_->navigation().clear_gps();
    fast_travel_banner_timer_ = 3.8f;
    fast_travel_banner_title_ = "FAST TRAVELED TO " + upper_ascii(target_hub);
    fast_travel_banner_detail_ = is_free ? "FREE FAST TRAVEL" : ("-" + format_comma_int(int(cost_cr)) + " CR");
    if (fh2_session_) {
      sync_shell_and_map_state(s);
      if (!s.cfg->no_save) (void)fh2_session_->save(nullptr);
    }
    std::printf("[FH2] fast-travel -> %s (%s)\n", target_hub.c_str(), fast_travel_banner_detail_.c_str());
  } else if (fh2_session_ && !is_free && cost_cr > 0) {
    fh2_session_->progression().add_credits(cost_cr, false);
  }
}

void Fh2SessionDirector::sync_map_waypoint_from_selection(GameSession& s) {
  if (s.sys.vehicles.empty()) return;
  const int sel_idx = s.sys.ui4_host.fh2_map_state().selected_hub_idx;
  const char* hub_cstr = MultiGameUi4Host::fh2_map_hub_name(sel_idx);
  if (!hub_cstr || hub_cstr[0] == '\0') return;
  std::array<float, 3> hub_pos{};
  if (!world::try_hub_spawn_for_name(hub_cstr, hub_pos)) return;
  map_waypoint_active_ = true;
  map_waypoint_hub_idx_ = sel_idx;
  map_waypoint_pos_ = {double(hub_pos[0]), double(hub_pos[1]), double(hub_pos[2])};
  if (fh2_session_ && fh2_session_->navigation().ready()) {
    const drive::Vec3 vp = s.sys.vehicles[0]->position();
    (void)fh2_session_->navigation().set_gps_destination(double(hub_pos[0]), double(hub_pos[2]),
                                                         traffic::GpsDestKind::kFestival, hub_cstr, vp.x, vp.z);
  }
}

void Fh2SessionDirector::toggle_map_waypoint_from_selection(GameSession& s) {
  if (s.sys.vehicles.empty()) return;
  const int sel_idx = s.sys.ui4_host.fh2_map_state().selected_hub_idx;
  const char* hub_cstr = MultiGameUi4Host::fh2_map_hub_name(sel_idx);
  if (!hub_cstr || hub_cstr[0] == '\0') return;
  if (map_waypoint_active_ && map_waypoint_hub_idx_ == sel_idx) {
    map_waypoint_active_ = false;
    map_waypoint_hub_idx_ = -1;
    if (fh2_session_) fh2_session_->navigation().clear_gps();
    board_toast_timer_ = 2.8f;
    board_toast_title_ = "GPS WAYPOINT CLEARED";
    board_toast_detail_ = upper_ascii(hub_cstr);
  } else {
    sync_map_waypoint_from_selection(s);
    board_toast_timer_ = 3.2f;
    board_toast_title_ = "GPS ROUTE SET";
    board_toast_detail_ = "DESTINATION: " + upper_ascii(hub_cstr);
  }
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
  // Retail FH2 Castelletto arrival: stationary at 09:15 during intro, rolling 112.65 km/h (Gear 3) at 13:00 on drive.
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

  if (fh2_session_) {
    const auto& fest = shift::games::fh2::Fh2FlowController::kFestivalDestinationHub;
    map_waypoint_active_ = true;
    map_waypoint_pos_ = fest;
    if (fh2_session_->navigation().ready()) {
      (void)fh2_session_->navigation().set_gps_destination(fest[0], fest[2], traffic::GpsDestKind::kFestival,
                                                           "Horizon Festival", sp.x, sp.z);
    }
  }
  const drive::Vec3 p0 = s.sys.vehicles[0]->position();
  // Retail FH2 keeps the Castelletto waterfront clear of oncoming traffic and speed-trap arches during arrival.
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
  const drive::Vec3 f0 = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  if (traffic_host_) {
    const double tod_sec = s.has_tod ? s.tod_clock.tod_sec : (s.cfg->hour * 3600.0);
    traffic_host_->repopulate(p0, f0, *s.sys.ground, tod_sec);
  }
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

const shift::games::fh2::Fh2EventTriggerDef* Fh2SessionDirector::find_nearby_event_trigger(double px, double pz) const {
  if (!fh2_session_ || car_meet_active_ || showcase_dir_.active() || showdown_.active || h2h_.active() ||
      fh2_session_->championship().is_active() || fh2_session_->bucket_list().is_active()) {
    return nullptr;
  }
  return fh2_session_->catalog().find_nearby_event_trigger(px, pz);
}

void Fh2SessionDirector::apply_tod_hour(GameSession& s, double hour, bool reset_exposure) {
  s.tod_clock.set_hour(hour);
  if (s.has_tod) {
    s.tod_state = s.tod_system.evaluate(s.tod_clock);
    calibrate_tod_state(s.tod_state);
    if (s.sky_model) {
      s.sky_sample = s.sky_model->evaluate(float(hour));
      std::string sky_err;
      (void)s.sys.gpu_host.upload_sky_dome(s.sky_sample, sky_err);
    }
    on_tod_hour_changed(hour);
  }
  s.zone_blender.initialized = false;
  s.have_uploaded_tod_lut = false;
  if (reset_exposure) s.sys.renderer.reset_auto_exposure();
}

bool Fh2SessionDirector::prepare_citadel_championship_grid(GameSession& s) {
  if (s.showroom_mode || !fh2_session_ || s.sys.vehicles.empty()) return false;
  const drive::Vec3 cur_p = s.sys.vehicles[0]->position();
  const drive::Vec3 cur_f = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  pre_race_freeroam_pos_ = {cur_p.x, cur_p.y, cur_p.z};
  pre_race_freeroam_heading_ = std::atan2(cur_f.x, cur_f.z);
  pre_race_freeroam_tod_hour_ = s.has_tod ? s.tod_clock.hour() : s.cfg->hour;
  has_pre_race_freeroam_tod_ = true;

  const double ev_hour =
      (race_ui_flow_.pending_tod_s > 60.0) ? std::fmod(race_ui_flow_.pending_tod_s / 3600.0, 24.0) : 13.33;
  apply_tod_hour(s, ev_hour, /*reset_exposure=*/true);

  shift::games::fh2::Fh2ChampionshipDef def{};
  const auto& cat = fh2_session_->catalog();
  if (const auto* found = cat.find_championship(race_ui_flow_.pending_champ_id);
      found && race_ui_flow_.pending_event_id != 443 && !found->stages.empty()) {
    def = *found;
    if (race_ui_flow_.pending_route_id > 0) {
      def.stages[0].route_id = race_ui_flow_.pending_route_id;
      def.stages[0].laps = std::max(1, race_ui_flow_.pending_laps);
      if (!race_ui_flow_.event_title.empty()) def.stages[0].name = race_ui_flow_.event_title;
    }
  } else {
    def = shift::games::fh2::make_sisteron_citadel_championship_def(cat);
  }
  const auto* active_cc = s.catalog ? s.catalog->find_car_by_media(s.car_stats.media_name) : nullptr;
  if (!fh2_session_->championship().start(def, nullptr, build_eligibility_for_car(active_cc), &s.vfs, nullptr)) {
    return false;
  }
  clear_active_side_modes(s);
  champ_stage_awarded_ = false;
  champ_next_stage_ready_ = false;
  champ_last_completed_stage_ = 0;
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
  race_ui_flow_.crossed_start_line = false;
  race_ui_flow_.race_clock_s = 0.0;
  race_ui_flow_.lap_clock_s = 0.0;
  queue_async_save(s);
  return true;
}

void Fh2SessionDirector::trigger_radio_toast(std::string_view label) {
  if (label.empty()) return;
  radio_toast_station_ = std::string(label);
  radio_toast_track_.clear();
  for (std::string_view sep : {" - ", " | ", ": "}) {
    if (const size_t pos = label.find(sep); pos != std::string_view::npos) {
      radio_toast_station_ = std::string(label.substr(0, pos));
      radio_toast_track_ = std::string(label.substr(pos + sep.size()));
      break;
    }
  }
  radio_toast_timer_ = 3.5f;
}

}  // namespace carview
