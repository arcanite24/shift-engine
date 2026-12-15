#include "runtime/game_session.h"

#include <algorithm>
#include <cstdio>
#include <fstream>

#include "cars/livery_compositor.h"
#include "render/showroom_vfs_assets.h"
#include "shift/core/string_utils.h"
#include "wave_d_physics_bridge.h"

namespace carview {

namespace {

namespace fs = std::filesystem;
using shift::core::iends_with_ascii;
using shift::core::lower_ascii;

static constexpr std::array<std::array<float, 3>, 8> kGridPaints{{
    {0.80f, 0.10f, 0.12f},
    {0.10f, 0.36f, 0.86f},
    {0.94f, 0.72f, 0.08f},
    {0.92f, 0.92f, 0.94f},
    {0.14f, 0.64f, 0.28f},
    {0.95f, 0.42f, 0.08f},
    {0.22f, 0.24f, 0.28f},
    {0.58f, 0.14f, 0.76f},
}};

}  // namespace

bool GameSession::upload_initial_car_and_livery(int& out_exit_code) {
  std::string requested_car = cfg->car;
  if (requested_car.empty()) requested_car = title->override_initial_car_media(*this, mode_lo);

  std::string err;
  if (caps.uses_third_party_procedural) {
    std::string chosen_car = requested_car.empty() ? default_car : requested_car;
    if (const auto* found = catalog->find_car_by_media(chosen_car)) chosen_car = found->media_name;
    const std::array<float, 3> init_paint =
        resolve_oem_paint_for_car(catalog.get(), chosen_car, mat_profile.default_hero_paint);
    if (!sys.gpu_host.upload_procedural_car(chosen_car, init_paint, car_stats, player_asset_idx, err)) {
      std::fprintf(stderr, "carview(%s): procedural car GPU upload failed: %s\n", game_id.c_str(), err.c_str());
      out_exit_code = 1;
      return false;
    }
  } else {
    if (!sys.gpu_host.load_and_upload_car(vfs, *catalog, requested_car, default_car, mat_profile, car_stats,
                                          player_asset_idx, err, /*prefer_slod=*/cfg->autovista)) {
      std::fprintf(stderr, "carview(%s): car GPU upload failed: %s\n", game_id.c_str(), err.c_str());
      out_exit_code = 1;
      return false;
    }
  }
  std::printf(
      "[%s] car-gpu: media=%s member=%s fmt=v%u tex=%s(%ux%u,xds=%d) body_tris=%zu wheel_tris=%zu(real=%d) "
      "brake_tris=%zu(real=%d) slod=%d panels=H:%d/DL:%d/DR:%d/T:%d\n",
      badge.c_str(), car_stats.media_name.c_str(), car_stats.carbin_member.c_str(), car_stats.format_version,
      car_stats.texture_member.empty() ? "fallback" : car_stats.texture_member.c_str(), car_stats.tex_width,
      car_stats.tex_height, car_stats.has_real_xds_texture ? 1 : 0, car_stats.body_triangles, car_stats.wheel_triangles,
      car_stats.has_real_wheel_mesh ? 1 : 0, car_stats.brake_triangles, car_stats.has_real_brake_mesh ? 1 : 0,
      car_stats.is_slod ? 1 : 0, car_stats.has_hood_mesh ? 1 : 0, car_stats.has_door_left_mesh ? 1 : 0,
      car_stats.has_door_right_mesh ? 1 : 0, car_stats.has_trunk_mesh ? 1 : 0);

  livery_base_paint = resolve_oem_paint_for_car(catalog.get(), car_stats.media_name, mat_profile.default_hero_paint);
  if (!cfg->livery_preset.empty()) {
    cars::livery::LiveryDocument ldoc;
    bool loaded_doc = false;
    if (fs::exists(cfg->livery_preset)) {
      std::ifstream lf(cfg->livery_preset);
      if (lf) {
        std::string txt((std::istreambuf_iterator<char>(lf)), std::istreambuf_iterator<char>());
        loaded_doc = cars::LiveryCompositor::parse_livery(txt, ldoc, nullptr);
      }
    }
    if (!loaded_doc) {
      ldoc = cars::LiveryCompositor::make_preset_livery(cfg->livery_preset);
      loaded_doc = true;
    }
    if (loaded_doc) {
      cars::LiveryCompositor comp;
      cars::LiveryCanvas canvas;
      if (comp.composite(ldoc, 1024u, canvas, /*apply_seam_bleed=*/true, /*full_uv_mode=*/true)) {
        std::string lerr;
        if (sys.gpu_host.set_car_livery_rgba(player_asset_idx, canvas.rgba, canvas.width, canvas.height, lerr)) {
          has_livery_base_paint = true;
          livery_base_paint = ldoc.base_paint_rgb;
          std::printf("[%s] livery: %s layers=%u %ux%u (%.2fms)\n", badge.c_str(), ldoc.name.c_str(),
                      canvas.layers_composited, canvas.width, canvas.height, canvas.compose_ms);
        }
      }
    }
  }
  if (!caps.uses_third_party_procedural && sys.gpu_host.showroom()) {
    load_car_lamps_from_vfs(*sys.gpu_host.showroom(), vfs, car_stats.media_name);
  }
  active_car_label = resolve_car_label(car_stats.media_name);
  return true;
}

void GameSession::discover_cars_and_build_grid() {
  if (!title->discover_swappable_cars(*this, swappable_cars)) {
    for (const auto& f : vfs.list_files("media/cars")) {
      const std::string fl = lower_ascii(f);
      if (iends_with_ascii(fl, ".zip") && fl.find("null") == std::string::npos) {
        const auto slash = f.find_last_of('/');
        const auto dot = f.find_last_of('.');
        if (slash != std::string::npos && dot != std::string::npos && dot > slash + 1) {
          const std::string stem = f.substr(slash + 1, dot - slash - 1);
          if (!stem.empty() && lower_ascii(stem) != "null") swappable_cars.push_back(stem);
        }
      }
    }
  }
  for (size_t i = 0; i < swappable_cars.size(); ++i) {
    if (lower_ascii(swappable_cars[i]) == lower_ascii(car_stats.media_name)) {
      current_car_swap_idx = i;
      break;
    }
  }

  if (sys.gauge_host.load_from_vfs(vfs, {}, nullptr)) {
    std::printf("[%s] ui4-gauge: loaded %s (%s)\n", badge.c_str(), sys.gauge_host.archive_vpath().c_str(),
                sys.gauge_host.scene_stem().c_str());
  }
  sys.ui4_host.set_screen(parse_multi_game_ui_screen(cfg->ui_screen));
  title->on_ui_init_before_host(*this);
  if (!caps.uses_third_party_procedural) {
    std::string ui4_err;
    (void)sys.ui4_host.init(vfs, game_id, &ui4_err);
    std::printf("[%s] ui4-scenes: loaded=%zu active=%s(%s)\n", badge.c_str(), sys.ui4_host.loaded_scene_count(),
                multi_game_ui_screen_name(sys.ui4_host.active_screen()),
                sys.ui4_host.active_scene_name().empty() ? "none" : sys.ui4_host.active_scene_name().c_str());
  }

  bool ai_count_explicit = false;
  for (const auto& a : cfg->args) {
    if (a == "--ai-count") {
      ai_count_explicit = true;
      break;
    }
  }
  const int effective_ai =
      title->adjust_effective_ai_count(*this, std::clamp(cfg->ai_count, 0, 15), ai_count_explicit, mode_lo);
  total_cars = showroom_mode ? 1u : (1u + size_t(effective_ai));
  car_asset_indices.assign(total_cars, player_asset_idx);
  car_media_names.assign(total_cars, car_stats.media_name);
  if (showroom_mode || total_cars <= 1u || swappable_cars.empty()) return;

  const size_t max_rivals = std::min(total_cars - 1u, caps.max_distinct_rivals);
  const std::string player_media_lo = lower_ascii(car_stats.media_name);
  const auto* player_cat = catalog->find_car_by_media(car_stats.media_name);
  const int32_t player_class = player_cat ? player_cat->class_id : 0;

  std::vector<std::string> same_class, near_class, any_pool;
  for (const auto& cname : swappable_cars) {
    const std::string clo = lower_ascii(cname);
    if (clo.empty() || clo == "null" || clo == player_media_lo) continue;
    if (player_class > 0) {
      if (const auto* cc = catalog->find_car_by_media(cname); cc && cc->class_id > 0) {
        if (cc->class_id == player_class) {
          same_class.push_back(cname);
          continue;
        }
        if (std::abs(cc->class_id - player_class) <= 1) {
          near_class.push_back(cname);
          continue;
        }
      }
    }
    any_pool.push_back(cname);
  }
  std::vector<std::string> rival_candidates;
  const size_t cand_limit = max_rivals * 3u;
  auto append_spaced = [&](const std::vector<std::string>& pool) {
    if (pool.empty() || rival_candidates.size() >= cand_limit) return;
    const size_t want = std::min(pool.size(), cand_limit - rival_candidates.size());
    const size_t stride = std::max<size_t>(1, pool.size() / std::max<size_t>(1, want));
    for (size_t k = 0; k < pool.size() && rival_candidates.size() < cand_limit; k += stride) {
      rival_candidates.push_back(pool[k]);
    }
  };
  append_spaced(same_class);
  append_spaced(near_class);
  append_spaced(any_pool);

  std::vector<size_t> rival_assets;
  std::vector<std::string> rival_media;
  for (const auto& cname : rival_candidates) {
    if (rival_assets.size() >= max_rivals) break;
    LoadedCarStats rstats{};
    size_t ridx = player_asset_idx;
    std::string rerr;
    const std::array<float, 3> rpaint =
        resolve_oem_paint_for_car(catalog.get(), cname, kGridPaints[(rival_assets.size() + 1u) % kGridPaints.size()]);
    const bool ok =
        caps.uses_third_party_procedural
            ? sys.gpu_host.upload_procedural_car(cname, rpaint, rstats, ridx, rerr)
            : sys.gpu_host.load_and_upload_car(vfs, *catalog, cname, default_car, mat_profile, rstats, ridx, rerr);
    if (!ok || ridx == player_asset_idx) continue;
    if (std::find(rival_assets.begin(), rival_assets.end(), ridx) != rival_assets.end()) continue;
    rival_assets.push_back(ridx);
    rival_media.push_back(rstats.media_name.empty() ? cname : rstats.media_name);
  }
  for (size_t i = 1; i < total_cars && !rival_assets.empty(); ++i) {
    const size_t slot = (i - 1u) % rival_assets.size();
    car_asset_indices[i] = rival_assets[slot];
    car_media_names[i] = rival_media[slot];
  }
}

void build_initial_grid_and_surfaces(GameSession& s, const WaveDVehicleBuildDetails& pdet) {
  if (s.showroom_mode) {
    const auto& m = s.backend->manifest();
    s.sys.grid.assign(1, race::GridSlotPose{double(m.default_spawn[0]), double(s.backend->floor_y()),
                                            double(m.default_spawn[2]), double(m.default_heading_rad)});
  } else if (s.sys.racing_line) {
    race::RaceRulesConfig rcfg{race::RaceModeKind::kCircuitRace, 3u};
    s.sys.director.configure(*s.sys.racing_line, rcfg, s.total_cars);
    configure_race_director_checkpoints(s.sys.director, *s.sys.racing_line, /*is_cross_country=*/false);
    s.sys.grid = s.sys.director.build_starting_grid(s.total_cars, 7.5, 2.1);
    if (s.total_cars > 2) {
      std::reverse(s.sys.grid.begin(), s.sys.grid.end());
      std::swap(s.sys.grid[0], s.sys.grid[s.total_cars / 2]);
    } else if (s.total_cars == 2) {
      std::reverse(s.sys.grid.begin(), s.sys.grid.end());
    }
  } else {
    const auto& m = s.backend->manifest();
    race::GridSlotPose g{};
    g.x = s.cfg->have_spawn ? s.cfg->spawn[0] : double(m.default_spawn[0]);
    g.z = s.cfg->have_spawn ? s.cfg->spawn[2] : double(m.default_spawn[2]);
    g.heading_rad = s.cfg->have_spawn ? s.cfg->spawn[3] : double(m.default_heading_rad);
    s.sys.grid.assign(s.total_cars, g);
    for (size_t i = 0; i < s.total_cars && s.total_cars > 1; ++i) {
      s.sys.grid[i].x += (i % 2 == 0 ? -2.0 : 2.0);
      s.sys.grid[i].z += double(i) * 6.5;
    }
  }
  s.sys.ground = s.backend->collision().ground() ? s.backend->collision().ground() : &s.sys.fallback_ground;
  s.sys.car_half_extents.assign(s.total_cars, pdet.half_extents);
  s.sys.car_offroad_front_grip.assign(s.total_cars, 1.0);
  s.sys.car_offroad_rear_grip.assign(s.total_cars, 1.0);
  s.sys.car_offroad_power.assign(s.total_cars, 1.0);
  s.sys.car_sim_damage.assign(s.total_cars, drive::Vehicle::DamageMods{});
  s.sys.consumables.assign(s.total_cars, drive::ConsumablesState{});
  s.sys.pit_ctrls.assign(s.total_cars, drive::PitStopController{});
  s.sys.car_paints.resize(s.total_cars);
  s.sys.field_fx.assign(s.total_cars, VehicleVisualEffectsState{});
  s.sys.surface_table = s.caps.use_horizon_surface_table ? drive::SurfacePhysicsTable::make_fh2_offroad_defaults()
                                                         : drive::SurfacePhysicsTable::make_fm3_defaults();
  if (s.caps.load_disc_surface_xml) {
    drive::SurfacePhysicsTable parsed_surf;
    if (load_surface_table_from_vfs(s.vfs, parsed_surf) && parsed_surf.size() > 0) {
      s.sys.surface_table = std::move(parsed_surf);
      std::printf("[%s] surfaces: loaded retail SurfaceTypes.xml (%zu entries)\n", s.badge.c_str(),
                  s.sys.surface_table.size());
    }
  }
}

void GameSession::init_surface_table_and_vehicles() {
  sys.car_contact_cfg = load_multi_car_contact_config(vfs);
  std::printf("[%s] car-contact: restitution=%.2f friction=%.2f player_torque=%.2f ai_torque=%.2f\n", badge.c_str(),
              sys.car_contact_cfg.restitution, sys.car_contact_cfg.friction, sys.car_contact_cfg.player_angular_scale,
              sys.car_contact_cfg.ai_angular_scale);
  WaveDVehicleBuildDetails pdet{};
  sys.base_params = build_vehicle_params_from_catalog_detailed(catalog.get(), vfs, car_stats.media_name, nullptr,
                                                               nullptr, sys.handling_policy.substep_hz, badge, &pdet);
  player_offroad_power = pdet.offroad_power;
  player_offroad_front_grip = pdet.offroad_front_grip;
  player_offroad_rear_grip = pdet.offroad_rear_grip;
  title->on_base_vehicle_params_ready(*this);
  sys.player_stock_params = sys.base_params;
  sync_tuning_defaults_from_car_params(sys.player_stock_params, sys.tuning);
  if (caps.supports_tuning) drive::apply_motorsport_tuning_to_params(sys.tuning, sys.base_params);

  build_initial_grid_and_surfaces(*this, pdet);

  is_multiclass_mode = (mode_lo == "multiclass");
  sys.grid_class_tiers.assign(total_cars, 0);
  if (is_multiclass_mode && total_cars > 1) {
    for (size_t i = 0; i < total_cars; ++i) sys.grid_class_tiers[i] = (i % 2 == 0) ? 3 : 1;
  }

  uploaded_world_gen = backend->visual_generation();
  for (size_t i = 0; i < total_cars; ++i) {
    drive::CarParams vparams = sys.base_params;
    if (i == 0) {
      sys.car_paints[i] = has_livery_base_paint ? livery_base_paint
                                                : resolve_oem_paint_for_car(catalog.get(), car_stats.media_name,
                                                                            mat_profile.default_hero_paint);
      sys.car_half_extents[i] = pdet.half_extents;
      sys.car_offroad_front_grip[i] = player_offroad_front_grip;
      sys.car_offroad_rear_grip[i] = player_offroad_rear_grip;
      sys.car_offroad_power[i] = player_offroad_power;
    } else {
      sys.car_paints[i] =
          resolve_oem_paint_for_car(catalog.get(), car_media_names[i], kGridPaints[i % kGridPaints.size()]);
      WaveDVehicleBuildDetails rdet{};
      vparams = build_vehicle_params_from_catalog_detailed(catalog.get(), vfs, car_media_names[i], nullptr, nullptr,
                                                           sys.handling_policy.substep_hz, badge, &rdet);
      sys.car_half_extents[i] = rdet.half_extents;
      sys.car_offroad_front_grip[i] = rdet.offroad_front_grip;
      sys.car_offroad_rear_grip[i] = rdet.offroad_rear_grip;
      sys.car_offroad_power[i] = rdet.offroad_power;
    }
    double gy = sys.grid[i].y, hit_y = 0.0;
    if (backend->collision().sample_height(sys.grid[i].x, sys.grid[i].z, hit_y)) gy = hit_y;
    auto veh = std::make_unique<drive::Vehicle>(vparams);
    veh->reset(drive::Vec3{sys.grid[i].x, gy + 0.18, sys.grid[i].z}, sys.grid[i].heading_rad);
    veh->settle_on_ground(*sys.ground);
    if (showroom_mode && i == 0) {
      const drive::Vec3 sp_s = veh->position();
      sys.showroom_cam.set_anchor(float(sp_s.x), float(gy), float(sp_s.z));
    }
    drive::init_consumables(sys.consumables[i], vparams, sys.tuning, 55.0);
    sys.vehicles.push_back(std::move(veh));

    if (sys.racing_line) {
      race::AiDriverProfile prof{};
      prof.skill = (i == 0) ? 0.96 : std::clamp(0.84 + double(i % 4) * 0.04, 0.78, 0.98);
      prof.preferred_lane = (i % 2 == 0) ? -0.22 : 0.22;
      if (is_multiclass_mode && total_cars > 1) {
        prof.race_class_tier = sys.grid_class_tiers[i];
        prof.class_pace_scale = (prof.race_class_tier >= 3) ? 1.06 : 0.78;
        prof.yield_under_blue_flag = true;
      }
      auto brain = std::make_unique<race::UnifiedSplineAiBrain>(*sys.racing_line, prof);
      brain->configure_for_vehicle(sys.vehicles[i]->params());
      if (is_multiclass_mode && total_cars > 1) brain->set_field_class_tiers(sys.grid_class_tiers);
      sys.brains.push_back(std::move(brain));
    }
  }
  sys.drive_cam.reset();
  sys.drive_cam_stepped = false;
  sys.has_vehicle_poses_before = false;
  tel_page = static_cast<TelemetryPage>(cfg->telemetry_page);
}

void GameSession::init_pillar4_subsystems() {
  sys.assists_cfg = assists_preset(cfg->assists_preset);
  if (cfg && cfg->sim_steering) {
    sys.assists_cfg.steering_mode = SteeringAssistMode::kSimulation;
  }
  if (!cfg->braking_line_mode.empty()) {
    sys.assists_cfg.suggested_line = parse_braking_line_arg(cfg->braking_line_mode);
  } else {
    sys.assists_cfg.suggested_line = SuggestedLineMode::kOff;
  }
  sync_assists_to_runtime();

  if (sys.racing_line && !showroom_mode) {
    build_fallback_pit_splines(*sys.racing_line, sys.pit_in_spline, sys.pit_out_spline);
    sys.replay_dir.set_track_cameras(MultiGameReplayDirector::build_trackside_tv_cameras(*sys.racing_line, 210.0f));
    sys.replay_dir.set_lap_length(float(sys.racing_line->lap_length_m()));
    if (cfg->pit_demo && !sys.pit_ctrls.empty()) {
      sys.consumables[0].fuel_liters = std::max(8.0, sys.consumables[0].fuel_capacity_liters * 0.35);
      for (auto& t : sys.consumables[0].tyres) t.wear = 0.62;
      sys.pit_ctrls[0].request_pit_entry();
    }
  }
  sys.photo_mode.apply_preset(parse_photo_preset_arg(cfg->photo_preset));
  hot_swap_tracks = title->discover_hot_swap_tracks(*this);
  for (size_t i = 0; i < hot_swap_tracks.size(); ++i) {
    if (lower_ascii(track_label).find(lower_ascii(hot_swap_tracks[i])) != std::string::npos) {
      hot_swap_track_idx = i;
      break;
    }
  }
}

void GameSession::rebuild_player_vehicle_preserving_pose() {
  if (sys.vehicles.empty()) return;
  const drive::Vec3 cur_pos = sys.vehicles[0]->position();
  const drive::Quat cur_rot = sys.vehicles[0]->orientation();
  const drive::Vec3 cur_fwd = drive::rotate(cur_rot, {0.0, 0.0, 1.0});
  const double cur_head = std::atan2(cur_fwd.x, cur_fwd.z);
  auto rebuilt = std::make_unique<drive::Vehicle>(sys.base_params);
  rebuilt->reset(cur_pos, cur_head);
  rebuilt->settle_on_ground(*sys.ground);
  rebuilt->set_assists(sys.assists_cfg.to_vehicle_assists());
  sys.vehicles[0] = std::move(rebuilt);
  if (!sys.consumables.empty()) drive::init_consumables(sys.consumables[0], sys.base_params, sys.tuning, 55.0);
  if (!sys.brains.empty() && sys.brains[0]) sys.brains[0]->configure_for_vehicle(sys.vehicles[0]->params());
  sys.cam_rig.reset_smoothing(*sys.vehicles[0]);
  sys.drive_cam.reset();
  sys.drive_cam_stepped = false;
  sys.has_vehicle_poses_before = false;
}

void GameSession::apply_swapped_car_physics(bool apply_shell_upgrades) {
  WaveDVehicleBuildDetails pdet{};
  sys.player_stock_params = build_vehicle_params_from_catalog_detailed(
      catalog.get(), vfs, car_stats.media_name, nullptr, nullptr, sys.handling_policy.substep_hz, badge, &pdet);
  populate_shell_upgrades_for_car(catalog.get(), car_stats.media_name, sys.game_shell);
  sync_tuning_defaults_from_car_params(sys.player_stock_params, sys.tuning);
  sys.game_shell.set_tuning(sys.tuning);
  if (apply_shell_upgrades || caps.supports_tuning) {
    const CarFittedUpgrades fitted = sys.game_shell.fitted_upgrades();
    sys.base_params = build_vehicle_params_from_catalog_detailed(
        catalog.get(), vfs, car_stats.media_name, apply_shell_upgrades ? &fitted : nullptr,
        caps.supports_tuning ? &sys.tuning : nullptr, sys.handling_policy.substep_hz, badge, &pdet);
  } else {
    sys.base_params = sys.player_stock_params;
  }
  player_offroad_front_grip = pdet.offroad_front_grip;
  player_offroad_rear_grip = pdet.offroad_rear_grip;
  player_offroad_power = pdet.offroad_power;
  if (!sys.car_half_extents.empty()) sys.car_half_extents[0] = pdet.half_extents;
  if (!sys.car_offroad_front_grip.empty()) sys.car_offroad_front_grip[0] = pdet.offroad_front_grip;
  if (!sys.car_offroad_rear_grip.empty()) sys.car_offroad_rear_grip[0] = pdet.offroad_rear_grip;
  if (!sys.car_offroad_power.empty()) sys.car_offroad_power[0] = pdet.offroad_power;
  rebuild_player_vehicle_preserving_pose();
}

bool GameSession::load_engine_audio_for_car(std::string_view media_name, double redline_rpm) {
  bool handled = false;
  const bool ok = title->load_engine_audio_for_car(*this, media_name, redline_rpm, handled);
  if (handled) {
    engine_audio_loaded = ok;
    return ok;
  }
  engine_audio_loaded = sys.audio_host.load_car_engine_bank(media_name, redline_rpm);
  return engine_audio_loaded;
}

bool GameSession::hot_swap_player_car(std::string_view media_name, bool apply_shell_upgrades,
                                      bool reload_engine_audio) {
  if (media_name.empty()) return false;
  const std::string target_media(media_name);
  const std::array<float, 3> swap_paint =
      resolve_oem_paint_for_car(catalog.get(), target_media, mat_profile.default_hero_paint);
  LoadedCarStats new_stats{};
  size_t new_idx = player_asset_idx;
  std::string swap_err;
  const bool swapped = caps.uses_third_party_procedural
                           ? sys.gpu_host.upload_procedural_car(target_media, swap_paint, new_stats, new_idx, swap_err)
                           : sys.gpu_host.load_and_upload_car(vfs, *catalog, target_media, default_car, mat_profile,
                                                              new_stats, new_idx, swap_err, /*prefer_slod=*/false,
                                                              /*for_player=*/true);
  if (!swapped) return false;
  car_stats = new_stats;
  active_car_label = resolve_car_label(car_stats.media_name);
  player_asset_idx = new_idx;
  if (!car_asset_indices.empty()) car_asset_indices[0] = player_asset_idx;
  if (!car_media_names.empty()) car_media_names[0] = car_stats.media_name;
  if (!sys.car_paints.empty()) {
    sys.car_paints[0] = resolve_oem_paint_for_car(catalog.get(), car_stats.media_name, mat_profile.default_hero_paint);
  }
  sys.gpu_host.clear_car_livery(player_asset_idx);
  has_livery_base_paint = false;
  (void)sys.game_shell.set_active_car_by_media(car_stats.media_name);
  if (!caps.uses_third_party_procedural && sys.gpu_host.showroom()) {
    load_car_lamps_from_vfs(*sys.gpu_host.showroom(), vfs, car_stats.media_name);
  }
  apply_swapped_car_physics(apply_shell_upgrades);
  title->on_after_car_swap(*this, car_stats.media_name);
  if (reload_engine_audio && !sys.vehicles.empty())
    (void)load_engine_audio_for_car(car_stats.media_name, sys.vehicles[0]->params().redline_rpm);
  return true;
}

void GameSession::sync_assists_to_runtime() {
  if (!sys.vehicles.empty()) sys.vehicles[0]->set_assists(sys.assists_cfg.to_vehicle_assists());
  if (sys.assists_cfg.damage_mode != DamageMode::kSimulation) {
    const auto clean_dm = sys.assists_cfg.to_damage_mods_baseline();
    for (auto& dm : sys.car_sim_damage) dm = clean_dm;
  }
  title->sync_assists(*this);
  if (sys.racing_line) {
    sync_race_director_and_brains(sys.director, sys.brains, sys.assists_cfg.ai_difficulty, /*rubberbanding=*/true);
  }
}

std::vector<drive::Vehicle> GameSession::snapshot_vehicles_vec() const {
  std::vector<drive::Vehicle> out;
  out.reserve(total_cars);
  for (size_t i = 0; i < total_cars && i < sys.vehicles.size(); ++i) out.push_back(*sys.vehicles[i]);
  return out;
}

void GameSession::restore_vehicles_vec(const std::vector<drive::Vehicle>& src) {
  const size_t n = std::min(total_cars, std::min(sys.vehicles.size(), src.size()));
  for (size_t i = 0; i < n; ++i) *sys.vehicles[i] = src[i];
  sys.has_vehicle_poses_before = false;
}

void GameSession::reset_rewind_all() {
  sys.rewind_buf.reset();
  title->reset_rewind_sidecar(*this);
}

}  // namespace carview
