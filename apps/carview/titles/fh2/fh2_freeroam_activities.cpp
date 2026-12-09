#include "titles/fh2/fh2_freeroam_activities.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "freeroam/board_smash.h"
#include "runtime/game_session.h"
#include "shift/catalog/pi_bands.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_director.h"
#include "titles/fh2/fh2_parity_hooks.h"
#include "wave_d_physics_bridge.h"

namespace carview {
namespace {

using shift::core::lower_ascii;

std::string extract_trailing_digits(std::string_view id) {
  std::string num;
  for (size_t i = id.size(); i-- > 0;) {
    const unsigned char c = static_cast<unsigned char>(id[i]);
    if (std::isdigit(c)) {
      num.insert(num.begin(), static_cast<char>(c));
    } else if (!num.empty()) {
      break;
    }
  }
  return num;
}

std::string strip_leading_zeros(std::string_view num) {
  size_t i = 0;
  while (i + 1u < num.size() && num[i] == '0') ++i;
  return std::string(num.substr(i));
}

int class_id_for_fh2_pi(int pi) {
  if (pi <= 500) return 0;  // D
  if (pi <= 600) return 1;  // C
  if (pi <= 700) return 2;  // B
  if (pi <= 800) return 3;  // A
  if (pi <= 900) return 4;  // S1
  if (pi <= 998) return 5;  // S2
  return 6;                 // X
}

garage::Car* find_active_garage_car(shift::games::fh2::Fh2OpenWorldSession& sess,
                                    const shift::catalog::IRacingCatalog* cat, std::string_view active_media) {
  auto& g = sess.garage();
  if (garage::Car* sel = g.find(g.selected)) return sel;
  if (cat && !active_media.empty()) {
    if (const auto* cc = cat->find_car_by_media(active_media)) {
      for (auto& gc : g.cars) {
        if (gc.car_id == int64_t(cc->id)) {
          g.selected = gc.id;
          return &gc;
        }
      }
    }
  }
  return g.cars.empty() ? nullptr : &g.cars.front();
}

}  // namespace

std::string localize_fh2_speed_camera_name(const GameSession& s, std::string_view raw_id, int scoreboard_id,
                                           bool is_zone, std::string_view fallback) {
  auto try_key = [&](const std::string& key) -> std::string {
    if (key.empty()) return {};
    if (auto resolved = s.loc.resolve(key); resolved && !resolved->empty()) {
      if (!shift::catalog::StringTableResolver::is_unresolved_key(*resolved)) return *resolved;
    }
    return {};
  };

  if (std::string hit = try_key(std::string(raw_id)); !hit.empty()) return hit;
  const std::string digits = extract_trailing_digits(raw_id);
  const std::string trimmed = digits.empty() ? std::string() : strip_leading_zeros(digits);
  if (scoreboard_id > 0) {
    const std::string sid = std::to_string(scoreboard_id);
    for (const char* pfx : {is_zone ? "IDS_AverageSpeed_" : "IDS_SpeedCamera_",
                            is_zone ? "IDS_SpeedZone_" : "IDS_SpeedTrap_", "IDS_SpeedCamera_"}) {
      if (std::string hit = try_key(std::string(pfx) + sid); !hit.empty()) return hit;
    }
  }
  if (!digits.empty()) {
    for (const std::string& n : {digits, trimmed}) {
      for (const char* pfx : {is_zone ? "IDS_SpeedCameraZone_" : "IDS_SpeedCamera_",
                              is_zone ? "IDS_SpeedZone_" : "IDS_SpeedTrap_", "IDS_AverageSpeed_"}) {
        if (std::string hit = try_key(std::string(pfx) + n); !hit.empty()) return hit;
      }
    }
    return (is_zone ? "SPEED ZONE " : "SPEED TRAP ") + trimmed;
  }
  if (!fallback.empty()) {
    std::string fb = s.resolve_localized_text(fallback, fallback);
    const std::string low = lower_ascii(fb);
    if (low.rfind("speedcamera ", 0) == 0) {
      return "SPEED TRAP " + strip_leading_zeros(fb.substr(12));
    }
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
                                  Fh2SkillChainTracker& skill_chain, Fh2LiveAudioAdapter& audio_bridge,
                                  float& toast_timer, std::string& toast_title, std::string& toast_detail) {
  const auto& boards = sess.collectibles().boards();
  if (board_idx >= boards.size() || s.sys.vehicles.empty() || !s.backend) return false;
  const auto& bd = boards[board_idx];
  const double gy =
      sample_fh2_safe_road_ground_y(s.backend->collision(), bd.position[0], bd.position[2], bd.position[1]);
  const std::array<float, 3> ground_pos{float(bd.position[0]), float(gy), float(bd.position[2])};
  const std::array<float, 3> burst_pos{ground_pos[0], ground_pos[1] + 0.9f, ground_pos[2]};

  // 1. Hide intact static billboard prop on GPU and record persistent hidden sphere (FH1 pattern).
  if (Showroom* sr = s.sys.gpu_host.showroom()) {
    (void)sr->hide_world_props_near(ground_pos, 3.5f, /*persistent=*/true, /*broad=*/true);
  }
  if (s.smash_world_loaded) s.smash_world.record_hidden_prop(ground_pos, 3.5f);

  // 2. Apply shared FH1-derived 20 kg break deceleration impulse to player car.
  drive::Vehicle& veh = *s.sys.vehicles[0];
  const drive::Vec3 pvel = veh.velocity();
  const auto imp = freeroam::compute_board_break_impulse({pvel.x, pvel.y, pvel.z}, veh.params().mass);
  if (std::hypot(imp[0], imp[2]) > 1e-3) {
    veh.apply_impulse(veh.centre_of_mass(), {imp[0], imp[1], imp[2]}, 0.0);
  }

  // 3. Spawn physical shatter meshes + wooden/gold splinters + spark/dust burst.
  const std::array<float, 3> pvel_f{float(pvel.x), float(pvel.y), float(pvel.z)};
  if (s.smash_world_loaded) {
    const float cy = std::cos(float(bd.yaw_rad));
    const float sy = std::sin(float(bd.yaw_rad));
    (void)s.smash_world.spawn_flyer_shatter(ground_pos, {cy, 0.0f, -sy}, {0.0f, 1.0f, 0.0f}, {sy, 0.0f, cy}, pvel_f);
  }
  spawn_board_splinter_burst(board_debris, debris_rng_state, burst_pos, pvel_f, float(gy));
  s.particle_sys.spawn_burst("sparkscollision", burst_pos, {0.0f, 1.0f, 0.0f}, pvel_f, 18, 1.25f, float(gy));
  s.particle_sys.spawn_burst("dust1", burst_pos, {0.0f, 1.0f, 0.0f}, pvel_f, 14, 1.10f, float(gy));

  // 4. Trigger audio stinger + skill chain + HUD notification copy.
  audio_bridge.trigger_freeroam_stinger(shift::games::fh2::Fh2FreeroamStinger::kBoardSmash);
  toast_timer = 4.0f;
  const int smashed_now = sess.collectibles().boards_smashed();
  const int total_now = sess.collectibles().total_boards();
  if (bd.kind == shift::games::fh2::Fh2BonusBoardKind::kFastTravel) {
    const int64_t ft_cost = sess.fast_travel_cost_cr();
    toast_title = "FAST TRAVEL DISCOUNT  -  BONUS BOARD SMASHED";
    char bdet[128];
    std::snprintf(bdet, sizeof(bdet), "FAST TRAVEL COST: %s CR  //  BOARDS %d / %d",
                  format_comma_int(int(ft_cost)).c_str(), smashed_now, total_now);
    toast_detail = bdet;
  } else {
    const int xp_val = (bd.xp_value > 0) ? bd.xp_value : 5000;
    toast_title = "+" + format_comma_int(xp_val) + " XP  -  BONUS BOARD SMASHED";
    char bdet[96];
    std::snprintf(bdet, sizeof(bdet), "BOARDS SMASHED: %d / %d", smashed_now, total_now);
    toast_detail = bdet;
  }
  skill_chain.set_perk_max_mult_bonus(sess.progression().perks().skill_chain_multiplier_bonus());
  skill_chain.award_skill("BONUS BOARD", 1000, 0.50);
  return true;
}

void trigger_fh2_speed_activity_audio_and_flash(GameSession& s, const freeroam::SpeedActivityEvent& sev,
                                                std::vector<Fh2SpeedTrapInstance>& speed_traps,
                                                Fh2LiveAudioAdapter& audio_bridge) {
  if (sev.kind == freeroam::SpeedActivityEvent::kTrapTriggered) {
    const double kmh = sev.speed_mph * 1.609344;
    for (auto& trap : speed_traps) {
      if (trap.id != sev.id) continue;
      trap.triggered = true;
      trap.best_kmh = std::max(trap.best_kmh, kmh);
      const std::array<float, 3> flash_pos{float(trap.road_center[0]), float(trap.road_center[1] + 2.2),
                                           float(trap.road_center[2])};
      s.particle_sys.trigger_speed_camera_flash(flash_pos);
      break;
    }
    audio_bridge.trigger_freeroam_stinger(sev.is_new_pb ? shift::games::fh2::Fh2FreeroamStinger::kSpeedTrapPb
                                                        : shift::games::fh2::Fh2FreeroamStinger::kSpeedTrapFlash);
  } else if (sev.kind == freeroam::SpeedActivityEvent::kZoneEntered) {
    if (!s.sys.vehicles.empty()) {
      const drive::Vec3 p0 = s.sys.vehicles[0]->position();
      s.particle_sys.trigger_speed_camera_flash({float(p0.x), float(p0.y + 2.2), float(p0.z)});
    }
    audio_bridge.trigger_freeroam_stinger(shift::games::fh2::Fh2FreeroamStinger::kSpeedZoneEnter);
  } else if (sev.kind == freeroam::SpeedActivityEvent::kZoneCompleted) {
    audio_bridge.trigger_freeroam_stinger(sev.is_new_pb ? shift::games::fh2::Fh2FreeroamStinger::kSpeedTrapPb
                                                        : shift::games::fh2::Fh2FreeroamStinger::kSpeedTrapFlash);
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
                                            Fh2LiveAudioAdapter& audio_bridge, std::string_view hub_name,
                                            bool play_audio_cue) {
  if (!s.sys.vehicles.empty()) {
    s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]);
    s.sys.drive_cam.reset();
  }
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
  if (play_audio_cue) {
    audio_bridge.trigger_freeroam_stinger(shift::games::fh2::Fh2FreeroamStinger::kFastTravel);
  }
}

bool fh2_is_car_owned_in_garage(const shift::games::fh2::Fh2OpenWorldSession* sess,
                                const shift::catalog::IRacingCatalog* cat, int64_t car_id) {
  if (!sess) return false;
  for (const auto& gc : sess->garage().cars) {
    if (gc.car_id == car_id) return true;
  }
  if (cat) {
    if (const auto* cc = cat->find_car(car_id)) {
      if (!cc->media_name.empty() && lower_ascii(cc->media_name) == lower_ascii(sess->active_car_media())) {
        return true;
      }
    }
  }
  return false;
}

bool fh2_extract_saved_upgrades(const garage::Car& gcar, CarFittedUpgrades& out) {
  out = CarFittedUpgrades{};
  bool any = false;
  for (size_t i = 0; i < out.levels.size(); ++i) {
    const std::string key = "ShellUpg_" + std::to_string(i);
    if (const auto it = gcar.slots.find(key); it != gcar.slots.end() && it->second > 0) {
      out.levels[i] = static_cast<int>(it->second);
      any = true;
    }
    const std::string pid_key = "ShellPart_" + std::to_string(i);
    if (const auto it = gcar.slots.find(pid_key); it != gcar.slots.end() && it->second > 0) {
      out.part_ids[i] = static_cast<int32_t>(it->second);
    }
  }
  if (const auto it = gcar.slots.find("ShellEngSwap"); it != gcar.slots.end() && it->second >= 0) {
    out.fitted_engine_swap_id = static_cast<int32_t>(it->second);
    any = true;
  }
  if (const auto it = gcar.slots.find("ShellDriveSwap"); it != gcar.slots.end() && it->second >= 0) {
    out.fitted_drivetrain_swap = static_cast<int>(it->second);
    any = true;
  }
  if (const auto it = gcar.slots.find("ShellAspSwap"); it != gcar.slots.end() && it->second >= 0) {
    out.fitted_aspiration_swap = static_cast<int>(it->second);
    any = true;
  }
  return any;
}

void fh2_store_fitted_upgrades(const CarFittedUpgrades& fitted, int active_pi, std::string_view /*game_id*/,
                               garage::Car& gcar) {
  for (size_t i = 0; i < fitted.levels.size(); ++i) {
    const std::string key = "ShellUpg_" + std::to_string(i);
    const std::string pid_key = "ShellPart_" + std::to_string(i);
    if (fitted.levels[i] > 0) {
      gcar.slots[key] = int64_t(fitted.levels[i]);
    } else {
      gcar.slots.erase(key);
    }
    if (fitted.part_ids[i] > 0) {
      gcar.slots[pid_key] = int64_t(fitted.part_ids[i]);
    } else {
      gcar.slots.erase(pid_key);
    }
  }
  if (fitted.fitted_engine_swap_id >= 0)
    gcar.slots["ShellEngSwap"] = int64_t(fitted.fitted_engine_swap_id);
  else
    gcar.slots.erase("ShellEngSwap");
  if (fitted.fitted_drivetrain_swap >= 0)
    gcar.slots["ShellDriveSwap"] = int64_t(fitted.fitted_drivetrain_swap);
  else
    gcar.slots.erase("ShellDriveSwap");
  if (fitted.fitted_aspiration_swap >= 0)
    gcar.slots["ShellAspSwap"] = int64_t(fitted.fitted_aspiration_swap);
  else
    gcar.slots.erase("ShellAspSwap");
  if (active_pi >= 100) {
    const auto& bands = shift::catalog::fh2_default_pi_class_bands();
    gcar.performance_index = shift::catalog::shown_pi_to_raw_pi(active_pi, bands);
    gcar.class_id = class_id_for_fh2_pi(active_pi);
  }
}

void sync_fh2_shell_persistence(GameSession& s, shift::games::fh2::Fh2OpenWorldSession& sess,
                                const ShellStepResult& sres, Fh2LiveAudioAdapter& audio_bridge) {
  if (sres.unlock_fh2_perk_id >= 0) {
    audio_bridge.trigger_freeroam_stinger(shift::games::fh2::Fh2FreeroamStinger::kPerkUnlock);
  }
  if ((sres.apply_custom_livery || sres.apply_livery) && !s.sys.car_paints.empty()) {
    sess.set_active_paint_rgb(s.sys.car_paints[0]);
  }
  if (sres.apply_tuning || sres.dirty_physics_rebuild || sres.save_requested) {
    if (garage::Car* gcar = find_active_garage_car(sess, s.catalog.get(), s.car_stats.media_name)) {
      fh2_store_fitted_upgrades(s.sys.game_shell.fitted_upgrades(), s.sys.game_shell.active_car_pi(), s.game_id, *gcar);
      if (sres.apply_tuning) {
        sess.car_tunes()[gcar->id] = s.sys.tuning;
      }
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
  const bool has_shell_upg = fh2_extract_saved_upgrades(*gcar, fitted);
  const auto tune_it = save.car_tunes.find(gcar->id);
  const bool has_tune = (tune_it != save.car_tunes.end());
  if (has_tune) s.sys.tuning = tune_it->second;
  if (has_shell_upg || has_tune) {
    WaveDVehicleBuildDetails pdet{};
    s.sys.base_params = build_vehicle_params_from_catalog_detailed(
        s.catalog.get(), s.vfs, s.car_stats.media_name, has_shell_upg ? &fitted : nullptr,
        has_tune ? &s.sys.tuning : nullptr, s.sys.handling_policy.substep_hz, s.badge, &pdet);
    s.player_offroad_front_grip = pdet.offroad_front_grip;
    s.player_offroad_rear_grip = pdet.offroad_rear_grip;
    s.player_offroad_power = pdet.offroad_power;
    if (!s.sys.car_half_extents.empty()) s.sys.car_half_extents[0] = pdet.half_extents;
    if (!s.sys.car_offroad_front_grip.empty()) s.sys.car_offroad_front_grip[0] = pdet.offroad_front_grip;
    if (!s.sys.car_offroad_rear_grip.empty()) s.sys.car_offroad_rear_grip[0] = pdet.offroad_rear_grip;
    if (!s.sys.car_offroad_power.empty()) s.sys.car_offroad_power[0] = pdet.offroad_power;
    if (has_shell_upg) return;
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
  if (const auto it = gcar->slots.find("Transmission"); it != gcar->slots.end() && it->second > 0) {
    u.transmission_part_id = it->second;
  } else if (shift::catalog::CatalogCarUpgrades cu{}; s.catalog->query_car_upgrades(stock_cc->id, cu)) {
    for (const auto& opt : cu.options) {
      if (opt.category == shift::catalog::UpgradeCategory::kTransmission && opt.level == u.transmission_level) {
        u.transmission_part_id = opt.part_id;
        break;
      }
    }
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
    (void)fh2_extract_saved_upgrades(gc, fitted);
    const int saved_pi = shift::catalog::raw_pi_to_shown_pi(gc.performance_index, bands);
    s.sys.game_shell.apply_car_saved_state(cc->media_name, fitted, saved_pi, /*owned=*/true);
  }
  if (!s.car_stats.media_name.empty()) {
    (void)s.sys.game_shell.set_active_car_by_media(s.car_stats.media_name);
  }
}

void derive_fh2_audio_upgrades(const GameSession& s, const shift::games::fh2::Fh2OpenWorldSession* sess,
                               std::string_view media_name, shift::games::fh2::Fh2ActiveCarUpgrades& out) {
  out = shift::games::fh2::Fh2ActiveCarUpgrades{};
  const auto& levels = s.sys.game_shell.fitted_upgrades().levels;
  const int eng_lv = levels[static_cast<size_t>(UpgradeCategory::kEngine)];
  const int exh_lv = levels[static_cast<size_t>(UpgradeCategory::kExhaust)];
  const int int_lv = levels[static_cast<size_t>(UpgradeCategory::kIntake)];
  const int trb_lv = levels[static_cast<size_t>(UpgradeCategory::kTurboSupercharger)];
  const int clt_lv = levels[static_cast<size_t>(UpgradeCategory::kClutch)];
  const int trn_lv = levels[static_cast<size_t>(UpgradeCategory::kTransmission)];
  const int tir_lv = levels[static_cast<size_t>(UpgradeCategory::kTyres)];
  if ((eng_lv | exh_lv | int_lv | trb_lv | clt_lv | trn_lv | tir_lv) > 0) {
    out.valid = true;
    out.camshaft_level = std::clamp(eng_lv, 0, 3);
    out.exhaust_level = std::clamp(exh_lv, 0, 3);
    out.intake_level = std::clamp(int_lv, 0, 3);
    out.clutch_level = std::clamp(clt_lv, 0, 3);
    out.transmission_level = std::clamp(trn_lv, 0, 3);
    out.tire_compound_level = std::clamp(tir_lv, 0, 3);
    if (!s.sys.vehicles.empty()) {
      out.curb_weight_kg = s.sys.vehicles[0]->params().mass;
      out.sim_peak_torque_nm = s.sys.vehicles[0]->params().torque_scale;
      out.sim_redline_rpm = s.sys.vehicles[0]->params().redline_rpm;
    }
    return;
  }
  if (!sess || !s.catalog) return;
  const auto* cc = s.catalog->find_car_by_media(media_name);
  if (!cc) return;
  for (const auto& gc : sess->garage().cars) {
    if (gc.car_id != cc->id) continue;
    if (gc.class_id > cc->class_id) {
      const int steps = std::clamp(gc.class_id - cc->class_id, 1, 3);
      out.valid = true;
      out.intake_level = out.exhaust_level = out.camshaft_level = std::min(3, 1 + steps);
      out.clutch_level = out.transmission_level = 3;
      out.tire_compound_level = 1;
    }
    break;
  }
}

void restore_fh2_car_paint_and_selection(GameSession& s, shift::games::fh2::Fh2OpenWorldSession& sess,
                                         std::string_view media_name) {
  if (!s.catalog || media_name.empty()) return;
  const auto* cc = s.catalog->find_car_by_media(media_name);
  if (!cc) return;
  garage::Car* gcar = nullptr;
  for (auto& gc : sess.garage().cars) {
    if (gc.car_id == cc->id) {
      gcar = &gc;
      break;
    }
  }
  if (!gcar) return;
  sess.garage().selected = gcar->id;
  const auto it_r = gcar->slots.find("ShellPaintR");
  const auto it_g = gcar->slots.find("ShellPaintG");
  const auto it_b = gcar->slots.find("ShellPaintB");
  if (it_r != gcar->slots.end() && it_g != gcar->slots.end() && it_b != gcar->slots.end()) {
    const std::array<float, 3> rgb{std::clamp(float(it_r->second) * 0.001f, 0.0f, 1.0f),
                                   std::clamp(float(it_g->second) * 0.001f, 0.0f, 1.0f),
                                   std::clamp(float(it_b->second) * 0.001f, 0.0f, 1.0f)};
    if (!s.sys.car_paints.empty()) s.sys.car_paints[0] = rgb;
    s.livery_base_paint = rgb;
    s.sys.gpu_host.set_player_body_paint(s.player_asset_idx, rgb);
    sess.set_active_paint_rgb(rgb);
  }
  if (const auto tune_it = sess.car_tunes().find(gcar->id); tune_it != sess.car_tunes().end()) {
    s.sys.tuning = tune_it->second;
    s.sys.game_shell.set_tuning(s.sys.tuning);
  }
}

bool compute_fh2_auto_upgrade_plan(int cur_pi, int base_weight_kg, int base_power_kw, float base_lat_g,
                                   int target_class_id, Fh2AutoUpgradePreview& out_preview,
                                   CarFittedUpgrades& out_fitted) {
  out_preview = Fh2AutoUpgradePreview{};
  out_fitted = CarFittedUpgrades{};
  const auto& bands = shift::catalog::fh2_default_pi_class_bands();
  if (target_class_id < 0 || size_t(target_class_id) >= bands.size()) return false;
  const int cur = std::clamp(cur_pi, 100, 999);
  const int ceil_pi = bands[size_t(target_class_id)].display_max;
  const int target_pi = (ceil_pi < 999) ? (ceil_pi - 1) : 999;
  if (cur >= target_pi) return false;

  const int pi_delta = target_pi - cur;
  const double weight_drop = std::clamp(0.000678 * double(pi_delta), 0.01, 0.24);
  const double power_gain = std::clamp(0.001720 * double(pi_delta), 0.03, 1.45);
  const float lat_gain = std::clamp(0.000416f * float(pi_delta), 0.01f, 0.35f);
  const int64_t raw_cost = static_cast<int64_t>(std::llround(double(pi_delta) * 405.31));
  const int64_t cost_cr = std::max<int64_t>(2500, ((raw_cost + 50) / 100) * 100);

  const int wt_kg = std::max(550, base_weight_kg);
  const int kw = std::max(50, base_power_kw);
  const float lg = std::clamp(base_lat_g, 0.50f, 1.80f);
  out_preview.prev_pi = cur;
  out_preview.new_pi = target_pi;
  out_preview.prev_class = shift::catalog::class_letter_for_shown_pi(cur, bands);
  out_preview.new_class = shift::catalog::class_letter_for_shown_pi(target_pi, bands);
  out_preview.prev_weight_kg = wt_kg;
  out_preview.new_weight_kg = std::max(500, int(std::lround(double(wt_kg) * (1.0 - weight_drop))));
  out_preview.prev_power_kw = kw;
  out_preview.new_power_kw = std::max(kw + 5, int(std::lround(double(kw) * (1.0 + power_gain))));
  out_preview.prev_lat_g = lg;
  out_preview.new_lat_g = std::clamp(lg + lat_gain, lg + 0.01f, 2.20f);
  out_preview.cost_cr = cost_cr;
  out_preview.valid = true;

  const int base_tier = std::clamp(1 + (pi_delta / 110), 1, 3);
  const int power_tier = std::clamp(1 + (pi_delta / 95), 1, 3);
  for (const UpgradeCategory c : {UpgradeCategory::kEngine, UpgradeCategory::kExhaust, UpgradeCategory::kIntake}) {
    out_fitted.levels[static_cast<size_t>(c)] = power_tier;
  }
  for (const UpgradeCategory c :
       {UpgradeCategory::kWeightReduction, UpgradeCategory::kTyres, UpgradeCategory::kBrakes,
        UpgradeCategory::kSuspension, UpgradeCategory::kAntiRollBars, UpgradeCategory::kClutch,
        UpgradeCategory::kTransmission, UpgradeCategory::kDifferential}) {
    out_fitted.levels[static_cast<size_t>(c)] = base_tier;
  }
  return true;
}

namespace {

bool build_session_auto_upgrade_plan(const GameSession& s, int target_class_id, Fh2AutoUpgradePreview& out_prev,
                                     CarFittedUpgrades& out_fitted) {
  const int cur_pi = s.sys.game_shell.active_car_pi();
  int weight_kg = s.sys.vehicles.empty() ? 1400 : int(std::lround(s.sys.vehicles[0]->params().mass));
  int power_kw = 216;
  if (s.catalog && !s.car_stats.media_name.empty()) {
    if (const auto* cc = s.catalog->find_car_by_media(s.car_stats.media_name)) {
      const auto cphys = s.catalog->query_car_physics(cc->id);
      if (cphys.mass_kg > 300.0 && weight_kg <= 0) weight_kg = int(std::lround(cphys.mass_kg));
      if (cphys.peak_power_kw > 30.0) power_kw = int(std::lround(cphys.peak_power_kw));
    }
  }
  return compute_fh2_auto_upgrade_plan(cur_pi, weight_kg, power_kw, 0.58f + 0.000377f * float(cur_pi), target_class_id,
                                       out_prev, out_fitted);
}

}  // namespace

bool Fh2SessionDirector::enter_garage_workshop_bay(GameSession& s, bool is_paint_shop) {
  if (garage_flow_.in_workshop_bay) {
    garage_flow_.entered_workshop_paint = is_paint_shop;
    return true;
  }
  if (!s.sys.vehicles.empty()) {
    const drive::Vec3 p = s.sys.vehicles[0]->position();
    const drive::Vec3 fwd = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
    pre_workshop_pos_ = {p.x, p.y, p.z};
    pre_workshop_heading_ = std::atan2(fwd.x, fwd.z);
  }
  pre_workshop_had_tod_ = s.has_tod;
  pre_workshop_tod_hour_ = s.has_tod ? s.tod_clock.hour() : 12.0;

  auto ow = std::make_unique<world::OpenWorldBackend>();
  const world::WorldManifest manifest = fh2_mod_.showroom_manifest("uipaintshop");
  std::string rerr;
  if (!ow->open_from_vfs(s.vfs, manifest, 0.0, 0.0, 200.0, &rerr)) {
    std::fprintf(stderr, "[FH2] workshop bay open failed: %s\n", rerr.c_str());
    return false;
  }
  drain_fh2_async_world_for_teleport(s);
  world::AnimatedWorldSystem::clear_last_ground(nullptr);
  s.backend = std::move(ow);
  s.uploaded_world_gen = s.backend->visual_generation();
  s.sys.ground = s.backend->collision().ground() ? s.backend->collision().ground() : &s.sys.fallback_ground;
  if (s.smash_world_loaded) s.smash_world.clear_debris();
  s.skid_sys.clear();
  s.sys.gpu_host.set_ocean_plane(false, -100.0f);
  s.sys.gpu_host.set_showroom_interior(true);
  s.sys.gpu_host.set_external_post_lut_active(false);
  s.has_tod = false;
  s.sky_model = world::create_sky_lighting_model(manifest, &s.backend->lighting(), world::IblTodPreset::kNoon, nullptr);
  s.sky_sample = s.sky_model->evaluate(12.0f);
  (void)s.sys.gpu_host.upload_sky_dome(s.sky_sample, rerr);
  (void)s.sys.gpu_host.upload_environment_cubemap(s.vfs, manifest.cubemap_vpath, s.sky_sample, rerr);
  size_t ntris = 0, ntex = 0;
  (void)s.sys.gpu_host.upload_world(*s.backend, s.mat_profile, nullptr, s.vfs, ntris, ntex, rerr);

  if (!s.sys.vehicles.empty()) {
    const double fy = double(s.backend->floor_y());
    s.sys.vehicles[0]->reset(drive::Vec3{0.0, fy + 0.06, 0.0}, 0.0);
    s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
    s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]);
    s.sys.drive_cam.reset();
  }
  s.sys.has_vehicle_poses_before = false;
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
  s.skid_sys.clear();
  s.sys.gpu_host.set_showroom_interior(false);
  s.has_tod = pre_workshop_had_tod_;
  s.tod_clock.set_hour(pre_workshop_tod_hour_);
  s.sky_model = world::create_sky_lighting_model(manifest, &s.backend->lighting(), s.tod_preset,
                                                 s.has_tod ? &s.tod_system : nullptr);
  if (s.has_tod) {
    s.tod_state = s.tod_system.evaluate(s.tod_clock);
    calibrate_tod_state(s.tod_state);
  }
  s.sky_sample = s.sky_model->evaluate(float(pre_workshop_tod_hour_));
  (void)s.sys.gpu_host.upload_sky_dome(s.sky_sample, rerr);
  (void)s.sys.gpu_host.upload_environment_cubemap(s.vfs, manifest.cubemap_vpath, s.sky_sample, rerr);
  if (s.sys.renderer.post() && s.has_tod && s.has_tod_lut) s.sys.gpu_host.set_external_post_lut_active(true);
  s.zone_blender.initialized = false;
  s.have_uploaded_tod_lut = false;
  size_t ntris = 0, ntex = 0;
  (void)s.sys.gpu_host.upload_world(*s.backend, s.mat_profile, nullptr, s.vfs, ntris, ntex, rerr);
  if (!s.sys.vehicles.empty()) {
    const double gy = sample_fh2_safe_road_ground_y(s.backend->collision(), pre_workshop_pos_[0], pre_workshop_pos_[2],
                                                    pre_workshop_pos_[1]);
    s.sys.vehicles[0]->reset(drive::Vec3{pre_workshop_pos_[0], gy + 0.18, pre_workshop_pos_[2]}, pre_workshop_heading_);
    s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
  }
  finalize_fh2_teleport_camera_and_state(s, fh2_session_.get(), audio_bridge_, {}, false);
  repopulate_world_traffic_and_traps(s);
  sync_ocean_and_post_zone(s, false);
  garage_flow_.in_workshop_bay = garage_flow_.entered_workshop_paint = false;
}

bool Fh2SessionDirector::preview_auto_upgrade_class(const GameSession& s, int target_class_id,
                                                    Fh2AutoUpgradePreview& out) const {
  CarFittedUpgrades unused{};
  return build_session_auto_upgrade_plan(s, target_class_id, out, unused);
}

bool Fh2SessionDirector::apply_auto_upgrade_class(GameSession& s, int target_class_id) {
  Fh2AutoUpgradePreview prev{};
  CarFittedUpgrades fitted{};
  if (!build_session_auto_upgrade_plan(s, target_class_id, prev, fitted)) return false;
  if (fh2_session_) {
    if (!fh2_session_->progression().spend_credits(prev.cost_cr)) return false;
  } else if (s.sys.game_shell.credits() < uint64_t(prev.cost_cr)) {
    return false;
  }
  s.sys.game_shell.apply_car_saved_state(s.car_stats.media_name, fitted, prev.new_pi, /*owned=*/true);
  if (fh2_session_) {
    if (garage::Car* gcar = find_active_garage_car(*fh2_session_, s.catalog.get(), s.car_stats.media_name)) {
      fh2_store_fitted_upgrades(fitted, prev.new_pi, s.game_id, *gcar);
    }
    sync_shell_and_map_state(s);
    last_shell_credits_ = s.sys.game_shell.credits();
  }
  WaveDVehicleBuildDetails pdet{};
  s.sys.base_params =
      build_vehicle_params_from_catalog_detailed(s.catalog.get(), s.vfs, s.car_stats.media_name, &fitted, &s.sys.tuning,
                                                 s.sys.handling_policy.substep_hz, s.badge, &pdet);
  s.sys.base_params.mass = double(prev.new_weight_kg);
  if (prev.prev_power_kw > 0) {
    s.sys.base_params.torque_scale *= double(prev.new_power_kw) / double(prev.prev_power_kw);
  }
  s.player_offroad_front_grip = pdet.offroad_front_grip;
  s.player_offroad_rear_grip = pdet.offroad_rear_grip;
  s.player_offroad_power = pdet.offroad_power;
  s.rebuild_player_vehicle_preserving_pose();
  derive_fh2_audio_upgrades(s, fh2_session_.get(), s.car_stats.media_name, retail_mirror_.active_car_upgrades);
  if (!s.sys.vehicles.empty()) {
    (void)s.load_engine_audio_for_car(s.car_stats.media_name, s.sys.vehicles[0]->params().redline_rpm);
  }
  audio_bridge_.trigger_freeroam_stinger(shift::games::fh2::Fh2FreeroamStinger::kPerkUnlock);
  if (fh2_session_) {
    sync_fh2_exit_state(s, *fh2_session_);
    if (!s.cfg->no_save) queue_async_save(s);
  }
  return true;
}

void Fh2SessionDirector::apply_garage_paint_color(GameSession& s, const std::array<float, 3>& rgb, int finish_tab,
                                                  bool save) {
  s.sys.gpu_host.clear_car_livery(s.player_asset_idx);
  s.has_livery_base_paint = false;
  if (!s.sys.car_paints.empty()) s.sys.car_paints[0] = rgb;
  s.livery_base_paint = rgb;
  s.sys.gpu_host.set_player_body_paint(s.player_asset_idx, rgb);
  if (!save) return;
  if (fh2_session_) {
    fh2_session_->set_active_paint_rgb(rgb);
    if (garage::Car* gcar = find_active_garage_car(*fh2_session_, s.catalog.get(), s.car_stats.media_name)) {
      gcar->slots["ShellPaintR"] = int64_t(std::lround(std::clamp(rgb[0], 0.0f, 1.0f) * 1000.0f));
      gcar->slots["ShellPaintG"] = int64_t(std::lround(std::clamp(rgb[1], 0.0f, 1.0f) * 1000.0f));
      gcar->slots["ShellPaintB"] = int64_t(std::lround(std::clamp(rgb[2], 0.0f, 1.0f) * 1000.0f));
      gcar->slots["ShellPaintFinish"] = int64_t(std::clamp(finish_tab, 0, 4));
    }
    sync_fh2_exit_state(s, *fh2_session_);
    if (!s.cfg->no_save) queue_async_save(s);
  }
  audio_bridge_.trigger_freeroam_stinger(shift::games::fh2::Fh2FreeroamStinger::kPerkUnlock);
}

}  // namespace carview
