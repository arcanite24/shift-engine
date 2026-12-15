#include "runtime/game_session.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "render/procedural_vfx.h"
#include "render/world_lights.h"
#include "shift/core/string_utils.h"
#include "wave_d_physics_bridge.h"

namespace carview {

namespace fs = std::filesystem;
using shift::core::lower_ascii;

bool GameSession::build_fallback_circuit_mlp_from_collision(const world::IWorldBackend& wb, std::string_view stem,
                                                            race::MlpCircuitData& out_mlp) {
  const auto b = wb.bounds();
  if (!b.valid) return false;
  const double min_x = b.min_pt[0], max_x = b.max_pt[0];
  const double min_z = b.min_pt[2], max_z = b.max_pt[2];
  const double span_x = max_x - min_x, span_z = max_z - min_z;
  if (span_x < 40.0 || span_z < 40.0) return false;

  double best_cx = 0.5 * (min_x + max_x), best_cz = 0.5 * (min_z + max_z);
  double best_rx = std::clamp(span_x * 0.24, 45.0, 220.0);
  double best_rz = std::clamp(span_z * 0.24, 35.0, 140.0);
  int best_score = -1;

  for (int gy = 0; gy <= 4; ++gy) {
    for (int gx = 0; gx <= 4; ++gx) {
      const double cx = min_x + span_x * (0.25 + 0.125 * double(gx));
      const double cz = min_z + span_z * (0.25 + 0.125 * double(gy));
      for (double scale : {0.28, 0.20, 0.14}) {
        const double rx = std::clamp(span_x * scale, 40.0, 220.0);
        const double rz = std::clamp(span_z * scale, 30.0, 140.0);
        int hits = 0;
        double y_min = 1e9, y_max = -1e9;
        for (int k = 0; k < 24; ++k) {
          const double ang = double(k) * (2.0 * 3.14159265358979323846 / 24.0);
          double hy = 0.0;
          if (wb.collision().sample_height(cx + std::cos(ang) * rx, cz + std::sin(ang) * rz, hy)) {
            ++hits;
            y_min = std::min(y_min, hy);
            y_max = std::max(y_max, hy);
          }
        }
        if (hits >= 20) {
          const int score = hits * 100 - int(std::min(y_max - y_min, 20.0) * 10.0) + int(rx * 0.15);
          if (score > best_score) {
            best_score = score;
            best_cx = cx;
            best_cz = cz;
            best_rx = rx;
            best_rz = rz;
          }
        }
      }
    }
  }
  if (best_score < 0) return false;

  out_mlp = race::MlpCircuitData{};
  out_mlp.track_stem = std::string(stem);
  out_mlp.line.version = 1;
  out_mlp.line.closed = true;
  constexpr int kPts = 96;
  out_mlp.line.points.reserve(kPts);
  for (int i = 0; i < kPts; ++i) {
    const double ang = double(i) * (2.0 * 3.14159265358979323846 / double(kPts));
    const double px = best_cx + std::cos(ang) * best_rx;
    const double pz = best_cz + std::sin(ang) * best_rz;
    double hy = double(wb.floor_y());
    (void)wb.collision().sample_height(px, pz, hy);
    const double tx = -std::sin(ang) * best_rx;
    const double tz = std::cos(ang) * best_rz;
    const double tlen = std::max(1e-6, std::hypot(tx, tz));
    out_mlp.line.points.push_back(race::AiLinePoint{float(px), float(hy), float(pz), float((-tz / tlen) * 9.0), 0.0f,
                                                    float((tx / tlen) * 9.0), 0.0f});
  }
  return !out_mlp.line.points.empty();
}

bool GameSession::open_circuit_track(const world::WorldManifest& manifest, std::string_view track_name,
                                     bool allow_collision_fallback, std::string& out_err) {
  auto ct = std::make_unique<world::CircuitTrackBackend>();
  if (!ct->open_from_vfs(vfs, manifest, /*max_rmb_models=*/0, &out_err)) return false;
  track_label = showroom_mode ? ("Showroom: " + std::string(track_name)) : std::string(track_name);
  if (!showroom_mode) {
    std::vector<uint8_t> geo_bytes;
    const std::string geo_vp = "media/ai/tracks/" + lower_ascii(manifest.mlp_stem) + ".geo";
    if (vfs.read_file(geo_vp, geo_bytes, nullptr) && race::parse_mlp_geo(geo_bytes, sys.mlp, nullptr)) {
      sys.mlp.track_stem = manifest.mlp_stem;
      sys.has_mlp = !sys.mlp.line.points.empty();
      std::vector<uint8_t> seg_bytes, pit_bytes;
      if (vfs.read_file("media/ai/tracks/" + lower_ascii(manifest.mlp_stem) + ".seg", seg_bytes, nullptr)) {
        (void)race::parse_mlp_seg(seg_bytes, sys.mlp.sectors, nullptr);
      }
      if (vfs.read_file("media/ai/tracks/" + lower_ascii(manifest.mlp_stem) + ".pit", pit_bytes, nullptr)) {
        (void)race::parse_mlp_pit(pit_bytes, sys.mlp.pit_lane, nullptr);
      }
    } else if (allow_collision_fallback && build_fallback_circuit_mlp_from_collision(*ct, manifest.mlp_stem, sys.mlp)) {
      sys.has_mlp = !sys.mlp.line.points.empty();
    }
    if (sys.has_mlp) {
      sys.mlp_provider = std::make_unique<race::MlpRacingLineProvider>(sys.mlp);
      sys.racing_line = sys.mlp_provider.get();
      std::printf("[%s] mlp: stem=%s pts=%zu sectors=%zu pit_in=%zu len=%.1fm\n", badge.c_str(),
                  sys.mlp.track_stem.c_str(), sys.mlp.line.points.size(), sys.mlp.sectors.size(),
                  sys.mlp.pit_lane.pit_in.size(), race::centre_length(sys.mlp.line));
    }
  }
  backend = std::move(ct);
  return true;
}

void GameSession::resolve_extracted_media_dirs() {
  if (caps.uses_third_party_procedural || game_root.empty()) return;
  std::error_code ec;
  if (fs::is_directory(game_root, ec)) {
    media_dir = resolve_ci_dir(game_root, "media");
    if (media_dir.empty() && lower_ascii(game_root.filename().string()) == "media") media_dir = game_root;
    if (!media_dir.empty()) {
      const fs::path tracks_dir = resolve_ci_dir(media_dir, "tracks");
      if (!tracks_dir.empty()) {
        const std::string stem = title->preferred_world_dir_stem(*this);
        if (!stem.empty())
          world_dir = resolve_ci_dir(tracks_dir, stem);
        else if (!backend->manifest().world_name.empty()) {
          world_dir = resolve_ci_dir(tracks_dir, backend->manifest().world_name);
        }
      }
    }
  }
  if (world_dir.empty() && !cfg->world_dir.empty() && fs::is_directory(cfg->world_dir, ec)) {
    world_dir = cfg->world_dir;
  }
}

void GameSession::init_sky_and_tod() {
  tod_clock.set_hour(cfg->hour);
  tod_clock.speed_scale = cfg->day_length_scale;
  has_tod = false;
  if (caps.load_world_tod && !showroom_mode && !caps.tod_vfs_dir.empty()) {
    if (tod_system.load_from_vfs(vfs, caps.tod_vfs_dir, nullptr)) {
      tod_state = tod_system.evaluate(tod_clock);
      title->calibrate_tod_state(tod_state);
      has_tod = true;
    }
    if (caps.has_realtimesky && !tod_system.sky_assets.loaded()) {
      (void)sky_assets.load_from_vfs(vfs, "media/realtimesky.zip", nullptr);
    }
  }
  tod_preset = world::parse_ibl_tod_preset(cfg->tod_preset);
  if (!cfg->tod_preset.empty() && !cfg->hour_explicit) {
    switch (tod_preset) {
      case world::IblTodPreset::kMorning:
        tod_clock.set_hour(8.0);
        break;
      case world::IblTodPreset::kNoon:
        tod_clock.set_hour(13.0);
        break;
      case world::IblTodPreset::kAfternoon:
        tod_clock.set_hour(15.5);
        break;
      case world::IblTodPreset::kDusk:
        tod_clock.set_hour(18.7);
        break;
      case world::IblTodPreset::kNight:
        tod_clock.set_hour(22.5);
        break;
    }
    if (has_tod) {
      tod_state = tod_system.evaluate(tod_clock);
      title->calibrate_tod_state(tod_state);
    }
  }
  if (title->wants_hour_to_ibl_preset_fallback() && cfg->tod_preset.empty() && cfg->hour_explicit) {
    double h = std::fmod(cfg->hour, 24.0);
    if (h < 0.0) h += 24.0;
    if (h < 5.5 || h >= 20.5)
      tod_preset = world::IblTodPreset::kNight;
    else if (h < 9.5)
      tod_preset = world::IblTodPreset::kMorning;
    else if (h < 15.0)
      tod_preset = world::IblTodPreset::kNoon;
    else if (h < 17.5)
      tod_preset = world::IblTodPreset::kAfternoon;
    else
      tod_preset = world::IblTodPreset::kDusk;
  }
  sky_model = world::create_sky_lighting_model(backend->manifest(), &backend->lighting(), tod_preset,
                                               has_tod ? &tod_system : nullptr);
  sky_sample = sky_model->evaluate(float(tod_clock.hour()));
  const bool rtsky_loaded = tod_system.sky_assets.loaded() || sky_assets.loaded();
  std::printf("[%s] sky: %s (preset=%s, hour=%.1f, tod=%d, rtsky=%d)\n", badge.c_str(),
              std::string(sky_model->name()).c_str(), std::string(world::ibl_tod_preset_name(tod_preset)).c_str(),
              tod_clock.hour(), has_tod ? 1 : 0, rtsky_loaded ? 1 : 0);

  if (showroom_mode) {
    const auto& sp = backend->manifest().default_spawn;
    sys.showroom_cam.set_anchor(sp[0], backend->floor_y(), sp[2]);
    std::string room_cam_seq = cfg->cam_seq;
    if (room_cam_seq.empty()) room_cam_seq = title->default_showroom_cam_seq(*this, showroom_room);
    (void)sys.showroom_cam.load_from_vfs(vfs, game_id, room_cam_seq, cfg->cam_preset);
    std::printf("[%s] showroom-cam: %s (seqs=%zu presets=%zu anchor=%.1f,%.2f,%.1f)\n", badge.c_str(),
                sys.showroom_cam.status_label().c_str(), sys.showroom_cam.sequence_count(),
                sys.showroom_cam.preset_count(), sp[0], backend->floor_y(), sp[2]);
  }
}

void GameSession::init_color_luts() {
  if (has_tod) {
    has_tod_lut = !tod_system.zones.luts.empty() || has_non_identity_lut(tod_system.zones.fallback_day) ||
                  has_non_identity_lut(tod_system.zones.fallback_night);
    if (has_tod_lut && sys.renderer.post()) {
      const auto& sp0 = backend->manifest().default_spawn;
      const int z0 = tod_system.zones.find_zone(sp0[0], sp0[2]);
      target_post_lut = world::ColorLut16::blend(tod_system.zones.day_lut_for(z0), tod_system.zones.night_lut_for(z0),
                                                 tod_state.day_color_grade, tod_state.night_color_grade);
      lut_blender.snap(target_post_lut);
      sys.renderer.set_post_lut(lut_blender.current.rgba);
      have_uploaded_tod_lut = true;
      last_lut_zone = z0;
      last_lut_day = tod_state.day_color_grade;
      last_lut_night = tod_state.night_color_grade;
    }
  } else if (!caps.uses_third_party_procedural) {
    has_track_lut = try_load_track_lut_from_vfs(vfs, backend->manifest(), track_lut);
    if (has_track_lut && sys.renderer.post()) sys.renderer.set_post_lut(track_lut.rgba);
  }
}

bool GameSession::upload_initial_world(int& out_exit_code) {
  size_t world_tris = 0, world_xds_used = 0;
  std::string err;
  if (!sys.gpu_host.upload_world(*backend, mat_profile, sys.has_mlp ? &sys.mlp : nullptr, vfs, world_tris,
                                 world_xds_used, err)) {
    std::fprintf(stderr, "carview(%s): world GPU upload failed: %s\n", game_id.c_str(), err.c_str());
    out_exit_code = 1;
    return false;
  }
  sys.gpu_host.set_material_and_lighting(mat_profile, backend ? &backend->lighting() : nullptr);
  std::printf("[%s] world-gpu: chunks=%zu tris=%zu textures=%zu crowd=%zu xpr_cube=%d csm=%d\n", badge.c_str(),
              sys.gpu_host.world_chunk_count(), world_tris, world_xds_used, sys.gpu_host.crowd_spectator_count(),
              sys.gpu_host.has_xpr_cubemap() ? 1 : 0, sys.gpu_host.has_csm_shadows() ? 1 : 0);
  return true;
}

void GameSession::init_world_vfx_and_anim() {
  if (!media_dir.empty()) {
    std::string vfx_err;
    if (!vfx_lib.load(media_dir, world_dir, &vfx_err) && !vfx_err.empty()) {
      std::fprintf(stderr, "[%s] vfx-lib load warning: %s\n", badge.c_str(), vfx_err.c_str());
    }
  }
  populate_procedural_vfx_library(vfx_lib);
  particle_sys.set_library(&vfx_lib);
  if (vfx_lib.xds_count() > 0) {
    std::string atlas_err;
    if (sys.gpu_host.init_particle_atlas(&vfx_lib, atlas_err)) {
      std::printf("[%s] vfx-atlas: effects=%zu xds=%zu emitters=%zu smash_fx=%zu\n", badge.c_str(),
                  vfx_lib.effects().size(), vfx_lib.xds_count(), vfx_lib.world_emitters().size(),
                  vfx_lib.smashable_effects().size());
    }
  }
  if (caps.load_world_smashables && !showroom_mode && !media_dir.empty() && !world_dir.empty()) {
    std::string smash_err;
    smash_world.set_active_route(0);
    ingest_world_coll_obj_lights(&sys.gpu_host, world_dir);
    if (smash_world.load(media_dir, world_dir, &smash_err)) {
      smash_world_loaded = true;
      std::printf("[%s] smashables: defs=%zu placed=%zu unique=%zu barriers=%zu debris_models=%zu\n", badge.c_str(),
                  smash_world.definitions().definitions.size(), smash_world.placed_prop_count(),
                  smash_world.unique_prop_count(), smash_world.solid_barrier_count(),
                  smash_world.loaded_debris_model_count());
    }
  }
  if (!showroom_mode && !media_dir.empty()) {
    std::string anim_err;
    world::TrackPostConfig anim_post_cfg = has_tod ? tod_system.post_config : world::TrackPostConfig{};
    if (!has_tod && backend && backend->lighting().parsed) {
      for (int k = 0; k < 3; ++k) {
        anim_post_cfg.crowd_dark[k] = backend->lighting().crowd_dark_rgb[size_t(k)];
        anim_post_cfg.crowd_light[k] = backend->lighting().crowd_light_rgb[size_t(k)];
      }
      anim_post_cfg.crowd_sprite_distance = backend->lighting().crowd_sprite_dist;
    }
    if (anim_world.init(media_dir, anim_post_cfg, &anim_err, world_dir)) {
      anim_world_loaded = true;
      if (anim_world.catalog().has_3d_spectators() && !anim_world.catalog().atlas_rgba.empty()) {
        std::string spec_err;
        spectator_atlas_ready = sys.gpu_host.init_spectator_atlas(anim_world.catalog(), spec_err);
      }
      std::printf("[%s] world-anim: spec_assets=%zu sit_assets=%zu anim_clips=%zu pgeos=%zu crowds=%zu atlas=%d\n",
                  badge.c_str(), anim_world.catalog().assets.size(), anim_world.catalog().sit_assets.size(),
                  anim_world.catalog().anim_clips.size(), anim_world.catalog().pgeo_objects.size(),
                  anim_world.crowds().size(), spectator_atlas_ready ? 1 : 0);
    }
  }
}

bool GameSession::reload_circuit_track(const world::WorldManifest& manifest, std::string_view target_name,
                                       uint32_t target_laps, bool allow_collision_fallback) {
  auto ct = std::make_unique<world::CircuitTrackBackend>();
  std::string rerr;
  if (!ct->open_from_vfs(vfs, manifest, /*max_rmb_models=*/0, &rerr)) {
    std::fprintf(stderr, "[%s] hot-reload track '%.*s' failed: %s\n", badge.c_str(), int(target_name.size()),
                 target_name.data(), rerr.c_str());
    return false;
  }
  sys.renderer.wait_idle();
  world::AnimatedWorldSystem::clear_last_ground(nullptr);
  backend = std::move(ct);
  uploaded_world_gen = backend->visual_generation();
  sys.ground = backend->collision().ground() ? backend->collision().ground() : &sys.fallback_ground;
  if (anim_world_loaded) {
    anim_world.invalidate_spectator_ground_cache();
    anim_world.invalidate_grass_ground_cache();
  }
  sys.mlp = race::MlpCircuitData{};
  sys.has_mlp = false;
  sys.mlp_provider.reset();
  sys.racing_line = nullptr;

  std::vector<uint8_t> geo_bytes;
  const std::string geo_vp = "media/ai/tracks/" + lower_ascii(manifest.mlp_stem) + ".geo";
  if (vfs.read_file(geo_vp, geo_bytes, nullptr) && race::parse_mlp_geo(geo_bytes, sys.mlp, nullptr)) {
    sys.mlp.track_stem = manifest.mlp_stem;
    sys.has_mlp = !sys.mlp.line.points.empty();
    std::vector<uint8_t> seg_bytes, pit_bytes;
    if (vfs.read_file("media/ai/tracks/" + lower_ascii(manifest.mlp_stem) + ".seg", seg_bytes, nullptr)) {
      (void)race::parse_mlp_seg(seg_bytes, sys.mlp.sectors, nullptr);
    }
    if (vfs.read_file("media/ai/tracks/" + lower_ascii(manifest.mlp_stem) + ".pit", pit_bytes, nullptr)) {
      (void)race::parse_mlp_pit(pit_bytes, sys.mlp.pit_lane, nullptr);
    }
  } else if (allow_collision_fallback &&
             build_fallback_circuit_mlp_from_collision(*backend, manifest.mlp_stem, sys.mlp)) {
    sys.has_mlp = !sys.mlp.line.points.empty();
  }
  if (sys.has_mlp) {
    sys.mlp_provider = std::make_unique<race::MlpRacingLineProvider>(sys.mlp);
    sys.racing_line = sys.mlp_provider.get();
  }
  (void)sys.gpu_host.upload_environment_cubemap(vfs, manifest.cubemap_vpath, sky_sample, rerr);
  size_t ntris = 0, ntex = 0;
  (void)sys.gpu_host.upload_world(*backend, mat_profile, sys.has_mlp ? &sys.mlp : nullptr, vfs, ntris, ntex, rerr);
  sys.gpu_host.set_material_and_lighting(mat_profile, backend ? &backend->lighting() : nullptr);
  if (!has_tod && !caps.uses_third_party_procedural) {
    has_track_lut = try_load_track_lut_from_vfs(vfs, manifest, track_lut);
    if (has_track_lut && sys.renderer.post()) {
      sys.renderer.set_post_lut(track_lut.rgba);
      sys.gpu_host.set_external_post_lut_active(true);
    } else {
      sys.gpu_host.set_external_post_lut_active(false);
    }
  }

  track_label = std::string(target_name);
  if (sys.racing_line) {
    race::RaceRulesConfig rcfg{};
    rcfg.mode = race::RaceModeKind::kCircuitRace;
    rcfg.total_laps = std::max<uint32_t>(1u, target_laps);
    sys.director.configure(*sys.racing_line, rcfg, total_cars);
    configure_race_director_checkpoints(sys.director, *sys.racing_line, /*is_cross_country=*/false);
    sys.grid = sys.director.build_starting_grid(total_cars, 7.5, 2.1);
    if (total_cars > 2) {
      std::reverse(sys.grid.begin(), sys.grid.end());
      std::swap(sys.grid[0], sys.grid[total_cars / 2]);
    } else if (total_cars == 2) {
      std::reverse(sys.grid.begin(), sys.grid.end());
    }
    sys.brains.clear();
    for (size_t i = 0; i < total_cars && i < sys.grid.size(); ++i) {
      double gy = sys.grid[i].y, hit_y = 0.0;
      if (backend->collision().sample_height(sys.grid[i].x, sys.grid[i].z, hit_y)) gy = hit_y;
      sys.vehicles[i]->reset(drive::Vec3{sys.grid[i].x, gy + 0.18, sys.grid[i].z}, sys.grid[i].heading_rad);
      sys.vehicles[i]->settle_on_ground(*sys.ground);
      drive::init_consumables(sys.consumables[i], sys.vehicles[i]->params(), sys.tuning, 55.0);
      sys.pit_ctrls[i] = drive::PitStopController{};
      race::AiDriverProfile prof{};
      prof.skill = (i == 0) ? 0.96 : std::clamp(0.84 + double(i % 4) * 0.04, 0.78, 0.98);
      prof.preferred_lane = (i % 2 == 0) ? -0.22 : 0.22;
      auto brain = std::make_unique<race::UnifiedSplineAiBrain>(*sys.racing_line, prof);
      brain->configure_for_vehicle(sys.vehicles[i]->params());
      sys.brains.push_back(std::move(brain));
    }
    build_fallback_pit_splines(*sys.racing_line, sys.pit_in_spline, sys.pit_out_spline);
    sys.replay_dir.set_track_cameras(MultiGameReplayDirector::build_trackside_tv_cameras(*sys.racing_line, 210.0f));
    sys.replay_dir.set_lap_length(float(sys.racing_line->lap_length_m()));
  }
  skid_sys.clear();
  reset_rewind_all();
  sys.drive_cam.reset();
  sys.drive_cam_stepped = false;
  sys.has_vehicle_poses_before = false;
  last_tunnel_blend = 0.0f;
  if (win) {
    const std::string wt = "Shift Engine [" + badge + "] — " + track_label;
    SDL_SetWindowTitle(win, wt.c_str());
  }
  std::printf("[%s] hot-reload track -> %s (chunks=%zu tris=%zu laps=%u)\n", badge.c_str(), track_label.c_str(),
              sys.gpu_host.world_chunk_count(), ntris, target_laps);
  return true;
}

bool GameSession::reload_world_or_hub(std::string_view target_name, uint32_t target_laps) {
  if (target_name.empty() || caps.uses_third_party_procedural) return false;
  bool out_success = false;
  if (title->reload_world_or_hub(*this, target_name, target_laps, out_success)) return out_success;
  return false;
}

}  // namespace carview
