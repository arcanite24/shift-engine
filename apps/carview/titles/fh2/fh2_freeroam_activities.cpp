#include "titles/fh2/fh2_freeroam_activities.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include "freeroam/board_smash.h"
#include "garage/garage.h"
#include "photo_mode.h"
#include "runtime/game_session.h"
#include "runtime/open_world_traffic_host.h"
#include "shift/catalog/pi_bands.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_director.h"
#include "titles/fh2/fh2_parity_hooks.h"
#include "wave_d_physics_bridge.h"
namespace carview {
namespace {
using shift::core::lower_ascii;
std::string extract_trailing_digits(std::string_view id) {
  // Speed camera IDs can end in a non-numeric suffix.
  const size_t end = id.find_last_of("0123456789");
  if (end == std::string_view::npos) return {};
  const size_t start = id.find_last_not_of("0123456789", end) + 1;
  return std::string(id.substr(start, end - start + 1));
}
std::string strip_leading_zeros(std::string_view num) {
  size_t i = 0;
  while (i + 1u < num.size() && num[i] == '0') ++i;
  return std::string(num.substr(i));
}
const garage::Car* find_active_garage_car_const(const shift::games::fh2::Fh2OpenWorldSession& sess,
                                                const shift::catalog::IRacingCatalog* cat,
                                                std::string_view active_media) {
  const auto& g = sess.garage();
  if (const garage::Car* sel = g.find(g.selected)) return sel;
  if (cat && !active_media.empty()) {
    if (const auto* cc = cat->find_car_by_media(active_media)) {
      for (const auto& gc : g.cars)
        if (gc.car_id == int64_t(cc->id)) return &gc;
    }
  }
  return g.cars.empty() ? nullptr : &g.cars.front();
}
garage::Car* find_active_garage_car(shift::games::fh2::Fh2OpenWorldSession& sess,
                                    const shift::catalog::IRacingCatalog* cat, std::string_view active_media) {
  if (const garage::Car* c = find_active_garage_car_const(sess, cat, active_media)) {
    sess.garage().selected = c->id;
    return sess.garage().find(c->id);
  }
  return nullptr;
}
bool apply_db_fitted_physics(const shift::vfs::VirtualFileSystem& vfs, const garage::Car& gcar,
                             drive::CarParams& out_params);
}  // namespace
void Fh2SessionDirector::on_photo_captured(GameSession& s, const std::string&) {
  if (!fh2_session_ || !s.catalog || s.sys.vehicles.empty() || s.showroom_mode) return;
  const auto camera = s.sys.photo_mode.evaluate_pose();
  float vp[16];
  build_vulkan_camera_vp_with_up(camera.eye, camera.target, camera.up, camera.fovy_deg,
                                 float(s.fb_w) / float(std::max(1u, s.fb_h)), camera.near_z, camera.far_z, vp);
  std::vector<PromoCarCandidate> candidates;
  const auto add = [&](std::string_view media, const drive::Vec3& p) {
    if (const auto* car = s.catalog->find_car_by_media(media))
      candidates.push_back({int(car->id), {}, {p.x, p.y, p.z}, 2.2, false});
  };
  const auto player_pos = s.sys.vehicles.front()->position();
  add(s.car_stats.media_name, player_pos);
  for (size_t i = 1; i < std::min(s.sys.vehicles.size(), s.car_media_names.size()); ++i)
    add(s.car_media_names[i], s.sys.vehicles[i]->position());
  std::vector<GpuCarPose> guests;
  if (traffic_host_) {
    const double tod = s.has_tod ? s.tod_clock.tod_sec : s.cfg->hour * 3600.0;
    traffic_host_->append_gpu_poses(player_pos, tod, s.render_pose_alpha, guests);
  }
  if (h2h_.active() && h2h_.rival_vehicle())
    guests.push_back({.position = h2h_.rival_vehicle()->position(), .asset_index = h2h_rival_asset_idx_});
  for (const auto& guest : guests) {
    for (const auto& [assets, media] : {std::pair{&traffic_asset_indices_, &traffic_asset_media_},
                                        std::pair{&drivatar_asset_indices_, &drivatar_asset_media_}}) {
      const size_t slot = size_t(std::ranges::find(*assets, guest.asset_index) - assets->begin());
      if (slot < media->size()) add((*media)[slot], guest.position);
    }
  }
  const auto visible =
      HorizonPromoTracker{}.evaluate(vp, {camera.eye[0], camera.eye[1], camera.eye[2]}, candidates, false);
  const size_t added = fh2_session_->record_photo(visible.visible_car_ids);
  if (added == 0) return;
  board_toast_title_ = "HORIZON PROMO: +" + std::to_string(added) + (added == 1 ? " NEW CAR" : " NEW CARS");
  board_toast_detail_.clear();
  board_toast_timer_ = 4.5f;
  queue_async_save(s);
}
std::string localize_fh2_speed_camera_name(const GameSession& s, std::string_view raw_id, int scoreboard_id,
                                           bool is_zone, std::string_view fallback) {
  auto try_key = [&](const std::string& key) -> std::string {
    if (auto r = key.empty() ? std::nullopt : s.loc.resolve(key);
        r && !r->empty() && !shift::catalog::StringTableResolver::is_unresolved_key(*r))
      return *r;
    return {};
  };
  if (std::string hit = try_key(std::string(raw_id)); !hit.empty()) return hit;
  const std::string digits = extract_trailing_digits(raw_id);
  const std::string trimmed = digits.empty() ? std::string() : strip_leading_zeros(digits);
  if (scoreboard_id > 0) {
    const std::string sid = std::to_string(scoreboard_id);
    for (const char* pfx : {is_zone ? "IDS_AverageSpeed_" : "IDS_SpeedCamera_",
                            is_zone ? "IDS_SpeedZone_" : "IDS_SpeedTrap_", "IDS_SpeedCamera_"})
      if (std::string hit = try_key(std::string(pfx) + sid); !hit.empty()) return hit;
  }
  if (!digits.empty()) {
    for (const std::string& n : {digits, trimmed})
      for (const char* pfx : {is_zone ? "IDS_SpeedCameraZone_" : "IDS_SpeedCamera_",
                              is_zone ? "IDS_SpeedZone_" : "IDS_SpeedTrap_", "IDS_AverageSpeed_"})
        if (std::string hit = try_key(std::string(pfx) + n); !hit.empty()) return hit;
    return (is_zone ? "SPEED ZONE " : "SPEED TRAP ") + trimmed;
  }
  if (!fallback.empty()) {
    std::string fb = s.resolve_localized_text(fallback, fallback);
    if (lower_ascii(fb).rfind("speedcamera ", 0) == 0) return "SPEED TRAP " + strip_leading_zeros(fb.substr(12));
    return fb;
  }
  return is_zone ? "SPEED ZONE" : "SPEED TRAP";
}
void hide_fh2_smashed_bonus_boards(GameSession& s, const shift::games::fh2::Fh2OpenWorldSession& sess) {
  if (s.showroom_mode || !s.backend) return;
  const auto& boards = sess.catalog().bonus_boards;
  const auto& smashed = sess.collectibles().board_smashed_flags();
  Showroom* sr = s.sys.gpu_host.showroom();
  for (size_t bi = 0; bi < boards.size() && bi < smashed.size(); ++bi) {
    if (smashed[bi] == 0u) continue;
    const double bx = boards[bi].position[0];
    const double bz = boards[bi].position[2];
    const double gy = sample_fh2_safe_road_ground_y(s.backend->collision(), bx, bz, boards[bi].position[1]);
    const std::array<float, 3> bpos{float(bx), float(gy), float(bz)};
    if (sr) (void)sr->hide_world_props_near(bpos, 3.5f, /*persistent=*/true, /*broad=*/true);
    if (s.smash_world_loaded) s.smash_world.record_hidden_prop(bpos, 3.5f);
  }
}
bool handle_fh2_bonus_board_smash(GameSession& s, const shift::games::fh2::Fh2OpenWorldSession& sess, size_t board_idx,
                                  std::vector<BoardDebrisParticle>& board_debris, uint64_t& debris_rng_state,
                                  freeroam::SkillTracker& skill_chain, FmodSessionAdapter& audio_bridge,
                                  float& toast_timer, std::string& toast_title, std::string& toast_detail) {
  const auto& boards = sess.collectibles().boards();
  if (board_idx >= boards.size() || s.sys.vehicles.empty() || !s.backend) return false;
  const auto& bd = boards[board_idx];
  const double gy =
      sample_fh2_safe_road_ground_y(s.backend->collision(), bd.position[0], bd.position[2], bd.position[1]);
  const std::array<float, 3> ground_pos{float(bd.position[0]), float(gy), float(bd.position[2])};
  const std::array<float, 3> burst_pos{ground_pos[0], ground_pos[1] + 0.9f, ground_pos[2]};
  if (Showroom* sr = s.sys.gpu_host.showroom()) (void)sr->hide_world_props_near(ground_pos, 3.5f, true, true);
  if (s.smash_world_loaded) s.smash_world.record_hidden_prop(ground_pos, 3.5f);
  drive::Vehicle& veh = *s.sys.vehicles[0];
  const drive::Vec3 pvel = veh.velocity();
  const auto imp = freeroam::compute_board_break_impulse({pvel.x, pvel.y, pvel.z}, veh.params().mass);
  if (std::hypot(imp[0], imp[2]) > 1e-3) veh.apply_impulse(veh.centre_of_mass(), {imp[0], imp[1], imp[2]}, 0.0);
  const std::array<float, 3> pvel_f{float(pvel.x), float(pvel.y), float(pvel.z)};
  if (s.smash_world_loaded) {
    const float cy = std::cos(float(bd.yaw_rad)), sy = std::sin(float(bd.yaw_rad));
    (void)s.smash_world.spawn_flyer_shatter(ground_pos, {cy, 0.0f, -sy}, {0.0f, 1.0f, 0.0f}, {sy, 0.0f, cy}, pvel_f);
  }
  spawn_board_splinter_burst(board_debris, debris_rng_state, burst_pos, pvel_f, float(gy));
  s.particle_sys.spawn_burst("sparkscollision", burst_pos, {0.0f, 1.0f, 0.0f}, pvel_f, 18, 1.25f, float(gy));
  s.particle_sys.spawn_burst("dust1", burst_pos, {0.0f, 1.0f, 0.0f}, pvel_f, 14, 1.10f, float(gy));
  audio_bridge.trigger_freeroam_stinger(audio::FreeroamStinger::kBoardSmash);
  toast_timer = 4.0f;
  const int smashed_now = sess.collectibles().boards_smashed(), total_now = sess.collectibles().total_boards();
  char bdet[128];
  if (bd.kind == shift::games::fh2::Fh2BonusBoardKind::kFastTravel) {
    toast_title = "FAST TRAVEL DISCOUNT  -  BONUS BOARD SMASHED";
    std::snprintf(bdet, sizeof(bdet), "FAST TRAVEL COST: %s CR  //  BOARDS %d / %d",
                  format_comma_int(int(sess.fast_travel_cost_cr())).c_str(), smashed_now, total_now);
  } else {
    toast_title = "+" + format_comma_int(bd.xp_value > 0 ? bd.xp_value : 5000) + " XP  -  BONUS BOARD SMASHED";
    std::snprintf(bdet, sizeof(bdet), "BOARDS SMASHED: %d / %d", smashed_now, total_now);
  }
  toast_detail = bdet;
  (void)skill_chain.award_custom("BonusBoard", "BONUS BOARD", 1000, 4, s.sim_elapsed_sec);
  return true;
}
void trigger_fh2_speed_activity_audio_and_flash(GameSession& s, const freeroam::SpeedActivityEvent& sev,
                                                std::vector<Fh2SpeedTrapInstance>& speed_traps,
                                                FmodSessionAdapter& audio_bridge) {
  using St = audio::FreeroamStinger;
  if (sev.kind == freeroam::SpeedActivityEvent::kTrapTriggered) {
    const double kmh = sev.speed_mph * 1.609344;
    for (auto& trap : speed_traps) {
      if (trap.id != sev.id) continue;
      trap.triggered = true;
      trap.best_kmh = std::max(trap.best_kmh, kmh);
      s.particle_sys.trigger_speed_camera_flash(
          {float(trap.road_center[0]), float(trap.road_center[1] + 2.2), float(trap.road_center[2])});
      break;
    }
    audio_bridge.trigger_freeroam_stinger(sev.is_new_pb ? St::kSpeedTrapPb : St::kSpeedTrapFlash);
  } else if (sev.kind == freeroam::SpeedActivityEvent::kZoneEntered) {
    if (s.sys.vehicles.empty()) return;
    const auto p0 = s.sys.vehicles[0]->position();
    s.particle_sys.trigger_speed_camera_flash({float(p0.x), float(p0.y + 2.2), float(p0.z)});
    audio_bridge.trigger_freeroam_stinger(St::kSpeedZoneEnter);
  } else if (sev.kind == freeroam::SpeedActivityEvent::kZoneCompleted) {
    audio_bridge.trigger_freeroam_stinger(sev.is_new_pb ? St::kSpeedTrapPb : St::kSpeedTrapFlash);
  }
}
bool cancel_fh2_speed_zone_on_rewind(shift::games::fh2::Fh2OpenWorldSession* sess) {
  return sess ? sess->cancel_active_speed_zone() : false;
}
void drain_fh2_async_world_for_teleport(GameSession& s) {
  s.sys.gpu_host.shutdown_async_world_stream();
  s.sys.renderer.wait_idle();
}
double sample_fh2_safe_road_ground_y(const world::ICollisionWorld& col, double x, double z, double ref_y) {
  double hit_y = ref_y;
  if (!col.sample_height(x, z, hit_y) || !std::isfinite(hit_y)) return ref_y;
  if (std::fabs(ref_y) > 0.01 && std::fabs(hit_y - ref_y) > 4.0) return ref_y;
  return hit_y;
}
void finalize_fh2_teleport_camera_and_state(GameSession& s, shift::games::fh2::Fh2OpenWorldSession* sess,
                                            FmodSessionAdapter& audio_bridge, std::string_view hub_name,
                                            bool play_audio_cue) {
  if (!s.sys.vehicles.empty()) s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]), s.sys.drive_cam.reset();
  s.sys.has_vehicle_poses_before = false;
  if (!hub_name.empty()) {
    s.current_hub_name = std::string(hub_name);
    s.track_label = s.default_world + " (" + s.current_hub_name + ")";
    if (sess) sess->set_active_hub(lower_ascii(hub_name));
  }
  if (sess) {
    if (s.has_tod) sess->set_tod_hour(float(s.tod_clock.hour()));
    hide_fh2_smashed_bonus_boards(s, *sess);
  }
  if (play_audio_cue) audio_bridge.trigger_freeroam_stinger(audio::FreeroamStinger::kFastTravel);
}
audio::AmbienceBiome resolve_fh2_audio_biome(bool in_workshop, audio::AudioSnapshotMode snap, std::string_view hub_name,
                                             const drive::Vec3& pos) {
  if (in_workshop) return audio::AmbienceBiome::kWorkshopFestival;
  const auto& cat = shift::games::fh2::Fh2Catalog::active_or_canonical();
  for (const auto& h : cat.festival_hub_triggers) {
    if (std::hypot(pos.x - h.position[0], pos.z - h.position[2]) <= (h.radius_m > 0.0 ? h.radius_m : 350.0))
      return audio::AmbienceBiome::kFestival;
  }
  if (snap == audio::AudioSnapshotMode::kRace || snap == audio::AudioSnapshotMode::kUiExterior)
    return audio::AmbienceBiome::kFestival;
  const std::string hl = lower_ascii(hub_name);
  return (hl == "nice" || hl == "castelletto") ? audio::AmbienceBiome::kSeashore : audio::AmbienceBiome::kTown;
}
bool fh2_is_car_owned_in_garage(const shift::games::fh2::Fh2OpenWorldSession* sess,
                                const shift::catalog::IRacingCatalog* cat, int64_t car_id) {
  if (!sess) return false;
  for (const auto& gc : sess->garage().cars)
    if (gc.car_id == car_id) return true;
  if (const auto* cc = cat ? cat->find_car(car_id) : nullptr) {
    return !cc->media_name.empty() && lower_ascii(cc->media_name) == lower_ascii(sess->active_car_media());
  }
  return false;
}
void sync_fh2_shell_persistence(GameSession& s, shift::games::fh2::Fh2OpenWorldSession& sess,
                                const ShellStepResult& sres) {
  if ((sres.apply_custom_livery || sres.apply_livery) && !s.sys.car_paints.empty())
    sess.set_active_paint_rgb(s.sys.car_paints[0]);
  if (sres.apply_tuning || sres.dirty_physics_rebuild || sres.save_requested) {
    if (garage::Car* gcar = find_active_garage_car(sess, s.catalog.get(), s.car_stats.media_name)) {
      store_garage_shell_upgrades(s.sys.game_shell.fitted_upgrades(), s.sys.game_shell.active_car_pi(), s.game_id,
                                  *gcar);
      if (sres.apply_tuning) sess.car_tunes()[gcar->id] = s.sys.tuning;
    }
  }
  sync_fh2_exit_state(s, sess);
}
void sync_fh2_exit_state(const GameSession& s, shift::games::fh2::Fh2OpenWorldSession& sess) {
  if (!s.car_stats.media_name.empty()) sess.set_active_car_media(s.car_stats.media_name);
  if (!s.current_hub_name.empty()) sess.set_active_hub(lower_ascii(s.current_hub_name));
  if (s.has_tod) sess.set_tod_hour(float(s.tod_clock.hour()));
}
void apply_fh2_saved_car_upgrades_and_tune(GameSession& s, const shift::games::fh2::Fh2SaveState& save,
                                           shift::games::fh2::Fh2RetailProfileMirror& retail_mirror) {
  const garage::Car* gcar = save.garage.find(save.garage.selected);
  if (!gcar || !s.catalog) return;
  CarFittedUpgrades fitted{};
  const bool has_shell_upg = extract_garage_shell_upgrades(*gcar, fitted);
  const auto tune_it = save.car_tunes.find(gcar->id);
  const bool has_tune = (tune_it != save.car_tunes.end());
  if (has_tune) s.sys.tuning = tune_it->second;
  if (has_shell_upg || has_tune) {
    WaveDVehicleBuildDetails pdet{};
    s.sys.base_params = build_vehicle_params_from_catalog_detailed(
        s.catalog.get(), s.vfs, s.car_stats.media_name, has_shell_upg ? &fitted : nullptr,
        has_tune ? &s.sys.tuning : nullptr, s.sys.handling_policy.substep_hz, s.badge, &pdet);
    s.player_offroad_front_grip = pdet.offroad_front_grip, s.player_offroad_rear_grip = pdet.offroad_rear_grip;
    s.player_offroad_power = pdet.offroad_power;
    if (!s.sys.car_half_extents.empty()) s.sys.car_half_extents[0] = pdet.half_extents;
    if (!s.sys.car_offroad_front_grip.empty()) s.sys.car_offroad_front_grip[0] = pdet.offroad_front_grip;
    if (!s.sys.car_offroad_rear_grip.empty()) s.sys.car_offroad_rear_grip[0] = pdet.offroad_rear_grip;
    if (!s.sys.car_offroad_power.empty()) s.sys.car_offroad_power[0] = pdet.offroad_power;
    if (has_shell_upg) {
      (void)apply_db_fitted_physics(s.vfs, *gcar, s.sys.base_params);
      return;
    }
  }
  const auto* stock_cc = s.catalog->find_car(gcar->car_id);
  if (!stock_cc && !s.car_stats.media_name.empty()) stock_cc = s.catalog->find_car_by_media(s.car_stats.media_name);
  if (!stock_cc || gcar->class_id <= stock_cc->class_id) return;
  const int steps = std::clamp(gcar->class_id - stock_cc->class_id, 1, 3);
  shift::games::fh2::Fh2ActiveCarUpgrades u{};
  u.valid = true;
  u.curb_weight_kg = std::max(900.0, s.sys.base_params.mass * (1.0 - 0.11 * double(steps)));
  u.sim_peak_torque_nm = s.sys.base_params.torque_scale * (1.0 + 0.48 * double(steps));
  u.sim_redline_rpm = std::min(10000.0, s.sys.base_params.redline_rpm + 500.0 * double(steps));
  u.intake_level = u.exhaust_level = u.camshaft_level = std::min(3, 1 + steps);
  u.clutch_level = u.transmission_level = 3;
  u.tire_compound_level = 1;
  if (const auto it = gcar->slots.find("Transmission"); it != gcar->slots.end() && it->second > 0)
    u.transmission_part_id = it->second;
  else if (shift::catalog::CatalogCarUpgrades cu{}; s.catalog->query_car_upgrades(stock_cc->id, cu))
    for (const auto& opt : cu.options)
      if (opt.category == shift::catalog::UpgradeCategory::kTransmission && opt.level == u.transmission_level) {
        u.transmission_part_id = opt.part_id;
        break;
      }
  apply_fh2_profile_upgrades(u, s.sys.base_params);
  retail_mirror.active_car_upgrades = u;
}
void hydrate_fh2_garage_to_shell(GameSession& s, shift::games::fh2::Fh2OpenWorldSession& sess) {
  if (!s.catalog) return;
  const auto& bands = shift::catalog::fh2_default_pi_class_bands();
  for (const auto& gc : sess.garage().cars) {
    const auto* cc = s.catalog->find_car(gc.car_id);
    if (!cc || cc->media_name.empty()) continue;
    CarFittedUpgrades fitted{};
    (void)extract_garage_shell_upgrades(gc, fitted);
    s.sys.game_shell.apply_car_saved_state(cc->media_name, fitted,
                                           shift::catalog::raw_pi_to_shown_pi(gc.performance_index, bands), true);
  }
  if (!s.car_stats.media_name.empty()) (void)s.sys.game_shell.set_active_car_by_media(s.car_stats.media_name);
}
void derive_fh2_audio_upgrades(const GameSession& s, const shift::games::fh2::Fh2OpenWorldSession* sess,
                               std::string_view media_name, shift::games::fh2::Fh2ActiveCarUpgrades& out) {
  out = {};
  const auto& lv = s.sys.game_shell.fitted_upgrades().levels;
  auto cl = [&](UpgradeCategory c) { return std::clamp(lv[static_cast<size_t>(c)], 0, 3); };
  out.camshaft_level = cl(UpgradeCategory::kEngine), out.exhaust_level = cl(UpgradeCategory::kExhaust);
  out.intake_level = cl(UpgradeCategory::kIntake), out.clutch_level = cl(UpgradeCategory::kClutch);
  out.transmission_level = cl(UpgradeCategory::kTransmission), out.tire_compound_level = cl(UpgradeCategory::kTyres);
  if ((out.camshaft_level | out.exhaust_level | out.intake_level | cl(UpgradeCategory::kTurboSupercharger) |
       out.clutch_level | out.transmission_level | out.tire_compound_level) > 0) {
    out.valid = true;
    if (!s.sys.vehicles.empty()) {
      const auto& p = s.sys.vehicles[0]->params();
      out.curb_weight_kg = p.mass, out.sim_peak_torque_nm = p.torque_scale, out.sim_redline_rpm = p.redline_rpm;
    }
    return;
  }
  const auto* cc = (sess && s.catalog) ? s.catalog->find_car_by_media(media_name) : nullptr;
  if (!cc) return;
  for (const auto& gc : sess->garage().cars) {
    if (gc.car_id != cc->id) continue;
    if (gc.class_id > cc->class_id) {
      out.valid = true;
      out.intake_level = out.exhaust_level = out.camshaft_level =
          std::min(3, 1 + std::clamp(gc.class_id - cc->class_id, 1, 3));
      out.clutch_level = out.transmission_level = 3;
      out.tire_compound_level = 1;
    }
    break;
  }
}
void restore_fh2_car_paint_and_selection(GameSession& s, shift::games::fh2::Fh2OpenWorldSession& sess,
                                         std::string_view media_name) {
  const auto* cc = (s.catalog && !media_name.empty()) ? s.catalog->find_car_by_media(media_name) : nullptr;
  if (!cc) return;
  garage::Car* gcar = nullptr;
  for (auto& gc : sess.garage().cars)
    if (gc.car_id == cc->id) {
      gcar = &gc;
      break;
    }
  if (!gcar) return;
  sess.garage().selected = gcar->id;
  const auto it_r = gcar->slots.find("ShellPaintR"), it_g = gcar->slots.find("ShellPaintG"),
             it_b = gcar->slots.find("ShellPaintB");
  if (it_r != gcar->slots.end() && it_g != gcar->slots.end() && it_b != gcar->slots.end()) {
    const std::array<float, 3> rgb{std::clamp(float(it_r->second) * 0.001f, 0.0f, 1.0f),
                                   std::clamp(float(it_g->second) * 0.001f, 0.0f, 1.0f),
                                   std::clamp(float(it_b->second) * 0.001f, 0.0f, 1.0f)};
    const auto it_f = gcar->slots.find("ShellPaintFinish");
    const int tab = (it_f != gcar->slots.end()) ? int(it_f->second) : 1;
    if (!s.sys.car_paints.empty()) s.sys.car_paints[0] = rgb;
    s.livery_base_paint = rgb,
    s.sys.gpu_host.set_player_body_paint(s.player_asset_idx, rgb, paint_finish_for_slot_tab(tab));
    sess.set_active_paint_rgb(rgb);
  }
  if (const auto tune_it = sess.car_tunes().find(gcar->id); tune_it != sess.car_tunes().end())
    s.sys.tuning = tune_it->second, s.sys.game_shell.set_tuning(s.sys.tuning);
}
namespace {
struct Fh2PartsDbContext {
  struct CachedAutoPlan {
    std::string car_media;
    int64_t garage_id = 0;
    int target_class = -1;
    bool from_db = false;
    Fh2AutoUpgradePreview prev{};
    CarFittedUpgrades fitted{};
    garage::AutoUpgradePlan plan{};
  };
  const shift::vfs::VirtualFileSystem* vfs_key = nullptr;
  size_t mounts = 0;
  bool tried = false;
  std::unique_ptr<cars::PartsDb> db;
  cars::PhysicsSettings phys{};
  garage::PiConfig pi_cfg = garage::synthetic_pi_config();
  std::vector<garage::ClassBand> bands;
  CachedAutoPlan cached{};
  bool ensure(const shift::vfs::VirtualFileSystem& vfs) {
    if (tried && vfs_key == &vfs && mounts == vfs.mount_count()) return db && db->is_open();
    vfs_key = &vfs, mounts = vfs.mount_count(), tried = true, cached.target_class = -1;
    db.reset(), phys = {}, pi_cfg = garage::synthetic_pi_config(), bands.clear();
    std::vector<uint8_t> bytes;
    for (const char* p : {"media/db/gamedb.slt", "db/gamedb.slt", "media/gamedb.slt", "gamedb.slt"}) {
      if (vfs.read_file(p, bytes) && !bytes.empty()) break;
      bytes.clear();
    }
    auto cand = std::make_unique<cars::PartsDb>();
    if (bytes.empty() || !cand->open_sqlite_bytes(bytes)) return false;
    if (vfs.read_nested_member("media/physics.zip", "PhysicsSettings.ini", bytes) ||
        vfs.read_file("media/physics/PhysicsSettings.ini", bytes))
      (void)cars::parse_physics_settings({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, phys, nullptr);
    if ((vfs.read_nested_member("media/physics.zip", "PI.xml", bytes) ||
         vfs.read_file("media/physics/PI.xml", bytes)) &&
        !garage::parse_pi_xml({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, pi_cfg, nullptr))
      pi_cfg = garage::synthetic_pi_config();
    (void)garage::load_class_bands(*cand, bands, nullptr);
    if (bands.empty())
      for (const auto& b : shift::catalog::fh2_default_pi_class_bands())
        bands.push_back({b.raw_max, double(b.display_max), b.letter});
    db = std::move(cand);
    return true;
  }
};
Fh2PartsDbContext& fh2_parts_db_ctx() {
  static Fh2PartsDbContext ctx;
  return ctx;
}
bool apply_db_fitted_physics(const shift::vfs::VirtualFileSystem& vfs, const garage::Car& gcar,
                             drive::CarParams& out_params) {
  auto& ctx = fh2_parts_db_ctx();
  const auto parts = garage::fitted(gcar);
  if (parts.empty() || !ctx.ensure(vfs) || !ctx.db || !ctx.db->is_open()) return false;
  cars::CarPhysics upg_phys;
  if (!ctx.db->physics(gcar.car_id, parts, upg_phys, nullptr)) return false;
  drive::geometry_from_physics(upg_phys, out_params);
  drive::apply_physics(upg_phys, ctx.phys, out_params);
  return true;
}
int shell_cat_for_part_enum(int pe) {
  static constexpr int8_t kCat[42] = {
      13, 14, -1, -1, 3, 4, 9, 9, 5, 7,  -1, -1, 0,  0, 0, 0, 0, 0, 1, 8, 0,
      0,  0,  0,  2,  2, 2, 2, 2, 2, 12, 10, 10, 11, 7, 7, 7, 7, 5, 5, 6, 6,
  };
  return (pe >= 0 && pe < 42) ? int(kCat[pe]) : -1;
}
bool plan_with_parts_db(const GameSession& s, const shift::games::fh2::Fh2OpenWorldSession* sess,
                        Fh2PartsDbContext& ctx, int target_class_id, Fh2AutoUpgradePreview& out_prev,
                        CarFittedUpgrades& out_fitted, garage::AutoUpgradePlan* out_plan) {
  const garage::Car* gcar =
      sess ? find_active_garage_car_const(*sess, s.catalog.get(), s.car_stats.media_name) : nullptr;
  garage::Garage tmp_g;
  const garage::Garage* g_ptr = sess ? &sess->garage() : nullptr;
  int64_t gid = gcar ? gcar->id : 0, cid = gcar ? gcar->car_id : 0;
  if (cid <= 0 && s.catalog && !s.car_stats.media_name.empty()) {
    if (const auto* cc = s.catalog->find_car_by_media(s.car_stats.media_name)) cid = cc->id;
  }
  if (!gcar && cid > 0) {
    tmp_g.cars.push_back(garage::Car{1, cid});
    tmp_g.selected = 1;
    g_ptr = &tmp_g;
    gcar = &tmp_g.cars.front();
    gid = 1;
  }
  garage::PiResult before{};
  if (!gcar || !g_ptr ||
      !garage::compute_pi_for_car(*ctx.db, gcar->car_id, garage::fitted(*gcar), ctx.phys, ctx.pi_cfg, ctx.bands,
                                  before))
    return false;
  garage::AutoUpgradePlan plan =
      garage::plan_auto_upgrade(*g_ptr, *ctx.db, gid, target_class_id, 0, ctx.phys, ctx.pi_cfg, ctx.bands);
  if (!plan.ok) return false;
  auto lbl = [&](int cls) {
    return (cls >= 0 && size_t(cls) < ctx.bands.size()) ? ctx.bands[size_t(cls)].name : std::string("?");
  };
  out_prev.prev_pi = before.shown_pi, out_prev.new_pi = plan.result.shown_pi;
  out_prev.prev_class = lbl(before.class_id), out_prev.new_class = lbl(plan.result.class_id);
  out_prev.prev_weight_kg = std::max(400, int(std::lround(before.stats.curb_weight_kg)));
  out_prev.new_weight_kg = std::max(400, int(std::lround(plan.result.stats.curb_weight_kg)));
  out_prev.prev_power_kw = std::max(30, int(std::lround(before.stats.peak_power_kw)));
  out_prev.new_power_kw = std::max(30, int(std::lround(plan.result.stats.peak_power_kw)));
  out_prev.prev_lat_g = float(std::clamp(before.stats.lat_g_60, 0.40, 2.50));
  out_prev.new_lat_g = float(std::clamp(plan.result.stats.lat_g_60, 0.40, 2.50));
  out_prev.cost_cr = plan.total_cost, out_prev.valid = true;
  for (const auto& st : plan.steps) {
    const int cat = st.removal ? -1 : shell_cat_for_part_enum(st.part.part_enum);
    if (cat < 0 || size_t(cat) >= out_fitted.levels.size()) continue;
    out_fitted.levels[size_t(cat)] = std::max(out_fitted.levels[size_t(cat)], std::clamp(st.part.level, 1, 3));
    out_fitted.part_ids[size_t(cat)] = int32_t(st.part.id);
  }
  if (out_plan) *out_plan = std::move(plan);
  return true;
}
bool plan_session_auto_upgrade(const GameSession& s, const shift::games::fh2::Fh2OpenWorldSession* sess,
                               int target_class_id, Fh2AutoUpgradePreview& out_prev, CarFittedUpgrades& out_fitted,
                               garage::AutoUpgradePlan* out_plan = nullptr, bool* out_from_db = nullptr) {
  out_prev = {}, out_fitted = {};
  if (out_from_db) *out_from_db = false;
  auto& ctx = fh2_parts_db_ctx();
  const std::string key_media = lower_ascii(s.car_stats.media_name);
  const garage::Car* gcar =
      sess ? find_active_garage_car_const(*sess, s.catalog.get(), s.car_stats.media_name) : nullptr;
  const int64_t key_gid = gcar ? gcar->id : 0;
  if (ctx.cached.target_class == target_class_id && ctx.cached.garage_id == key_gid &&
      ctx.cached.car_media == key_media && ctx.cached.prev.valid) {
    out_prev = ctx.cached.prev, out_fitted = ctx.cached.fitted;
    if (out_plan) *out_plan = ctx.cached.plan;
    if (out_from_db) *out_from_db = ctx.cached.from_db;
    return true;
  }
  garage::AutoUpgradePlan plan_tmp{};
  bool from_db = false, ok = false;
  if (ctx.ensure(s.vfs) && target_class_id >= 0 && size_t(target_class_id) < ctx.bands.size()) {
    ok = plan_with_parts_db(s, sess, ctx, target_class_id, out_prev, out_fitted, &plan_tmp);
    from_db = ok;
  } else {
    const auto& bands = shift::catalog::fh2_default_pi_class_bands();
    if (target_class_id < 0 || size_t(target_class_id) >= bands.size()) return false;
    const int cur = std::clamp(s.sys.game_shell.active_car_pi(), 100, 999);
    const int ceil_pi = bands[size_t(target_class_id)].display_max;
    const int tgt = (ceil_pi < 999) ? (ceil_pi - 1) : 999;
    if (cur >= tgt) return false;
    const int dp = tgt - cur;
    const double wt = s.sys.vehicles.empty() ? 1400.0 : s.sys.vehicles[0]->params().mass;
    out_prev.prev_pi = cur, out_prev.new_pi = tgt, out_prev.valid = ok = true;
    out_prev.prev_class = shift::catalog::class_letter_for_shown_pi(cur, bands);
    out_prev.new_class = shift::catalog::class_letter_for_shown_pi(tgt, bands);
    out_prev.prev_weight_kg = int(std::lround(wt)), out_prev.new_weight_kg = std::max(500, int(std::lround(wt * 0.92)));
    out_prev.prev_power_kw = 216, out_prev.new_power_kw = 216 + dp / 2;
    out_prev.prev_lat_g = 0.78f, out_prev.new_lat_g = 0.85f;
    out_prev.cost_cr = std::max<int64_t>(2500, int64_t(dp) * 400);
    for (size_t i = 0; i < 8u; ++i) out_fitted.levels[i] = std::clamp(1 + dp / 110, 1, 3);
  }
  if (!ok) return false;
  ctx.cached = {key_media, key_gid, target_class_id, from_db, out_prev, out_fitted, plan_tmp};
  if (out_plan) *out_plan = std::move(plan_tmp);
  if (out_from_db) *out_from_db = from_db;
  return true;
}
void swap_workshop_backend(GameSession& s, std::unique_ptr<world::OpenWorldBackend> ow, bool is_interior) {
  drain_fh2_async_world_for_teleport(s);
  world::AnimatedWorldSystem::clear_last_ground(nullptr);
  s.backend = std::move(ow);
  s.uploaded_world_gen = s.backend->visual_generation();
  s.sys.ground = s.backend->collision().ground() ? s.backend->collision().ground() : &s.sys.fallback_ground;
  if (s.smash_world_loaded) s.smash_world.clear_debris();
  s.skid_sys.clear();
  s.sys.gpu_host.set_showroom_interior(is_interior);
}
void upload_workshop_sky_and_world(GameSession& s, const world::WorldManifest& manifest, float hour,
                                   std::string& rerr) {
  s.sky_sample = s.sky_model->evaluate(hour);
  (void)s.sys.gpu_host.upload_sky_dome(s.sky_sample, rerr);
  (void)s.sys.gpu_host.upload_environment_cubemap(s.vfs, manifest.cubemap_vpath, s.sky_sample, rerr);
  size_t ntris = 0, ntex = 0;
  (void)s.sys.gpu_host.upload_world(*s.backend, s.mat_profile, nullptr, s.vfs, ntris, ntex, rerr);
}
}  // namespace
bool Fh2SessionDirector::enter_garage_workshop_bay(GameSession& s, bool is_paint_shop) {
  if (garage_flow_.is_in_workshop_bay() && garage_flow_.entered_workshop_paint == is_paint_shop) return true;
  if (!garage_flow_.in_workshop_bay) {
    if (!s.sys.vehicles.empty()) {
      const drive::Vec3 p = s.sys.vehicles[0]->position();
      const drive::Vec3 fwd = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
      pre_workshop_pos_ = {p.x, p.y, p.z};
      pre_workshop_heading_ = std::atan2(fwd.x, fwd.z);
    }
    pre_workshop_had_tod_ = s.has_tod;
    pre_workshop_tod_hour_ = s.has_tod ? s.tod_clock.hour() : 12.0;
  }
  auto ow = std::make_unique<world::OpenWorldBackend>();
  const world::WorldManifest manifest = fh2_mod_.showroom_manifest(is_paint_shop ? "uipaintshop" : "uiworkshop");
  std::string rerr;
  if (!ow->open_from_vfs(s.vfs, manifest, 0.0, 0.0, 200.0, &rerr)) {
    std::fprintf(stderr, "[FH2] workshop bay open failed: %s\n", rerr.c_str());
    return false;
  }
  swap_workshop_backend(s, std::move(ow), true);
  s.sys.gpu_host.set_ocean_plane(false, -100.0f);
  s.sys.gpu_host.set_external_post_lut_active(false);
  s.has_tod = false;
  s.sky_model = world::create_sky_lighting_model(manifest, &s.backend->lighting(), world::IblTodPreset::kNoon, nullptr);
  upload_workshop_sky_and_world(s, manifest, 12.0f, rerr);
  if (!s.sys.vehicles.empty()) {
    s.sys.vehicles[0]->reset(drive::Vec3{0.0, double(s.backend->floor_y()) + 0.06, 0.0}, 0.0);
    s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
    s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]);
    s.sys.drive_cam.reset();
  }
  s.sys.has_vehicle_poses_before = false;
  (void)fh2_parts_db_ctx().ensure(s.vfs);
  garage_flow_.in_workshop_bay = true;
  garage_flow_.entered_workshop_paint = is_paint_shop;
  return true;
}
void Fh2SessionDirector::exit_garage_workshop_bay(GameSession& s) {
  if (!garage_flow_.in_workshop_bay) return;
  auto ow = std::make_unique<world::OpenWorldBackend>();
  auto manifest = fh2_mod_.default_world_manifest();
  manifest.default_spawn = {float(pre_workshop_pos_[0]), float(pre_workshop_pos_[1]), float(pre_workshop_pos_[2])};
  manifest.default_heading_rad = float(pre_workshop_heading_);
  std::string rerr;
  if (!ow->open_from_vfs(s.vfs, manifest, pre_workshop_pos_[0], pre_workshop_pos_[2], 500.0, &rerr)) {
    std::fprintf(stderr, "[FH2] workshop bay exit reload failed: %s\n", rerr.c_str());
    return;
  }
  swap_workshop_backend(s, std::move(ow), false);
  if (s.anim_world_loaded) {
    s.anim_world.invalidate_spectator_ground_cache();
    s.anim_world.invalidate_grass_ground_cache();
  }
  s.has_tod = pre_workshop_had_tod_;
  s.tod_clock.set_hour(pre_workshop_tod_hour_);
  s.sky_model = world::create_sky_lighting_model(manifest, &s.backend->lighting(), s.tod_preset,
                                                 s.has_tod ? &s.tod_system : nullptr);
  if (s.has_tod) {
    s.tod_state = s.tod_system.evaluate(s.tod_clock);
    calibrate_tod_state(s.tod_state);
  }
  if (s.sys.renderer.post() && s.has_tod && s.has_tod_lut) s.sys.gpu_host.set_external_post_lut_active(true);
  s.zone_blender.initialized = false;
  s.have_uploaded_tod_lut = false;
  upload_workshop_sky_and_world(s, manifest, float(pre_workshop_tod_hour_), rerr);
  if (!s.sys.vehicles.empty()) {
    const double gy = sample_fh2_safe_road_ground_y(s.backend->collision(), pre_workshop_pos_[0], pre_workshop_pos_[2],
                                                    pre_workshop_pos_[1]);
    s.sys.vehicles[0]->reset(drive::Vec3{pre_workshop_pos_[0], gy + 0.18, pre_workshop_pos_[2]}, pre_workshop_heading_);
    s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
  }
  finalize_fh2_teleport_camera_and_state(s, fh2_session_.get(), audio_bridge_, {}, false);
  s.reset_rewind_all();
  repopulate_world_traffic_and_traps(s);
  sync_ocean_and_post_zone(s, false);
  garage_flow_.in_workshop_bay = garage_flow_.entered_workshop_paint = false;
}
bool Fh2SessionDirector::preview_auto_upgrade_class(const GameSession& s, int target_class_id,
                                                    Fh2AutoUpgradePreview& out) const {
  CarFittedUpgrades unused{};
  return plan_session_auto_upgrade(s, fh2_session_.get(), target_class_id, out, unused);
}
bool Fh2SessionDirector::apply_auto_upgrade_class(GameSession& s, int target_class_id) {
  Fh2AutoUpgradePreview prev{};
  CarFittedUpgrades fitted{};
  garage::AutoUpgradePlan db_plan{};
  bool from_db = false;
  if (!plan_session_auto_upgrade(s, fh2_session_.get(), target_class_id, prev, fitted, &db_plan, &from_db))
    return false;
  auto& ctx = fh2_parts_db_ctx();
  ctx.cached.target_class = -1;
  garage::Car* gcar =
      fh2_session_ ? find_active_garage_car(*fh2_session_, s.catalog.get(), s.car_stats.media_name) : nullptr;
  bool applied_via_garage = false;
  if (from_db && fh2_session_ && gcar && ctx.db && ctx.db->is_open()) {
    int64_t cr = fh2_session_->progression().credits();
    if (!garage::apply_auto_upgrade(fh2_session_->garage(), *ctx.db, gcar->id, db_plan, 0, cr, ctx.phys, ctx.pi_cfg,
                                    ctx.bands, nullptr))
      return false;
    const int64_t spent = fh2_session_->progression().credits() - cr;
    if (spent > 0) (void)fh2_session_->progression().spend_credits(spent);
    applied_via_garage = true;
  } else if (fh2_session_) {
    if (!fh2_session_->progression().spend_credits(prev.cost_cr)) return false;
  } else if (s.sys.game_shell.credits() < uint64_t(prev.cost_cr)) {
    return false;
  }
  s.sys.game_shell.apply_car_saved_state(s.car_stats.media_name, fitted, prev.new_pi, /*owned=*/true);
  if (fh2_session_) {
    if (gcar) store_garage_shell_upgrades(fitted, applied_via_garage ? 0 : prev.new_pi, s.game_id, *gcar);
    sync_shell_and_map_state(s);
    last_shell_credits_ = s.sys.game_shell.credits();
  }
  WaveDVehicleBuildDetails pdet{};
  s.sys.base_params =
      build_vehicle_params_from_catalog_detailed(s.catalog.get(), s.vfs, s.car_stats.media_name, &fitted, &s.sys.tuning,
                                                 s.sys.handling_policy.substep_hz, s.badge, &pdet);
  if (applied_via_garage && gcar) {
    (void)apply_db_fitted_physics(s.vfs, *gcar, s.sys.base_params);
  } else {
    s.sys.base_params.mass = double(prev.new_weight_kg);
    if (prev.prev_power_kw > 0)
      s.sys.base_params.torque_scale *= double(prev.new_power_kw) / double(prev.prev_power_kw);
  }
  s.player_offroad_front_grip = pdet.offroad_front_grip, s.player_offroad_rear_grip = pdet.offroad_rear_grip;
  s.player_offroad_power = pdet.offroad_power;
  s.rebuild_player_vehicle_preserving_pose();
  derive_fh2_audio_upgrades(s, fh2_session_.get(), s.car_stats.media_name, retail_mirror_.active_car_upgrades);
  if (!s.sys.vehicles.empty())
    (void)s.load_engine_audio_for_car(s.car_stats.media_name, s.sys.vehicles[0]->params().redline_rpm);
  audio_bridge_.trigger_freeroam_stinger(audio::FreeroamStinger::kPerkUnlock);
  if (fh2_session_) {
    sync_fh2_exit_state(s, *fh2_session_);
    if (!s.cfg->no_save) queue_async_save(s);
  }
  return true;
}
void Fh2SessionDirector::apply_garage_paint_color(GameSession& s, const std::array<float, 3>& rgb, int finish_tab,
                                                  bool save) {
  s.sys.gpu_host.clear_car_livery(s.player_asset_idx), s.has_livery_base_paint = false;
  if (!s.sys.car_paints.empty()) s.sys.car_paints[0] = rgb;
  s.livery_base_paint = rgb,
  s.sys.gpu_host.set_player_body_paint(s.player_asset_idx, rgb, paint_finish_for_slot_tab(finish_tab));
  if (!save) return;
  if (fh2_session_) {
    fh2_session_->set_active_paint_rgb(rgb);
    if (garage::Car* gcar = find_active_garage_car(*fh2_session_, s.catalog.get(), s.car_stats.media_name)) {
      auto enc = [](float v) { return int64_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 1000.0f)); };
      gcar->slots["ShellPaintR"] = enc(rgb[0]), gcar->slots["ShellPaintG"] = enc(rgb[1]);
      gcar->slots["ShellPaintB"] = enc(rgb[2]), gcar->slots["ShellPaintFinish"] = int64_t(std::clamp(finish_tab, 0, 4));
    }
    sync_fh2_exit_state(s, *fh2_session_);
    if (!s.cfg->no_save) queue_async_save(s);
  }
  audio_bridge_.trigger_freeroam_stinger(audio::FreeroamStinger::kPerkUnlock);
}
cars::PaintFinish paint_finish_for_tab(int tab) {
  constexpr std::array finishes{cars::PaintFinish::kNormal, cars::PaintFinish::kMetallic, cars::PaintFinish::kMatte,
                                cars::PaintFinish::kTwoTone, cars::PaintFinish::kMetallic};
  return finishes[size_t(std::clamp(tab, 0, 4))];
}
bool apply_db_fitted_physics(const shift::vfs::VirtualFileSystem& vfs, const garage::Car& gcar,
                             drive::CarParams& out_params);
}  // namespace carview
