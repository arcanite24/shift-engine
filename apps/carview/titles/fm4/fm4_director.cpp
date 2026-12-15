#include "titles/fm4/fm4_director.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <tuple>

#include "audio/multi_title_audio.h"
#include "games/fm4/fm4_career_data.h"
#include "games/fm4/fm4_lighting.h"
#include "runtime/game_session.h"
#include "shift/core/string_utils.h"
#include "shift/ui/ui_runtime.h"
#include "ui.h"

namespace carview {

namespace fs = std::filesystem;
namespace fm4 = shift::games::fm4;
using shift::core::iequals_ascii;
using shift::core::lower_ascii;
using shift::core::upper_ascii;

namespace {

std::string resolve_fm4_requested_world(const GameSession& s) {
  if (s.cfg->world_dir.empty()) return {};
  const auto [trk, rib] = fm4::parse_fm4_track_ribbon_spec(s.cfg->world_dir.generic_string());
  if (!rib.empty()) {
    const std::string leaf = fs::path(trk).filename().string();
    if (!leaf.empty()) return leaf + "/" + rib;
  }
  const std::string leaf = s.cfg->world_dir.filename().string();
  return leaf.empty() ? s.cfg->world_dir.string() : leaf;
}

bool handle_autovista_key(SDL_Keycode key, Fm4AutovistaController& av) {
  if (key >= SDLK_1 && key <= SDLK_5) {
    av.select_hotspot(int(key - SDLK_1));
    return true;
  }
  switch (key) {
    case SDLK_TAB:
      av.next_hotspot();
      return true;
    case SDLK_O:
      av.toggle_all_panels();
      return true;
    case SDLK_SPACE:
    case SDLK_R:
      av.trigger_engine_rev();
      return true;
    case SDLK_LEFT:
    case SDLK_RIGHT:
      av.add_orbit_delta(key == SDLK_LEFT ? -0.18f : 0.18f, 0.0f, 0.0f);
      return true;
    case SDLK_UP:
    case SDLK_DOWN:
      av.add_orbit_delta(0.0f, key == SDLK_UP ? 0.08f : -0.08f, 0.0f);
      return true;
    default:
      return false;
  }
}

}  // namespace

TitleSessionCaps Fm4SessionDirector::caps() const {
  TitleSessionCaps c{};
  c.badge = "FM4";
  c.hud_accent_rgba = ui::rgba(198, 28, 42, 255);
  c.default_showroom_room = "Homespace";
  c.supports_tuning = true;
  c.load_disc_surface_xml = true;
  c.always_shape_simulation_steering = true;
  c.use_ibl_preset_for_dusk_lights = true;
  c.max_distinct_rivals = 11u;
  return c;
}

bool Fm4SessionDirector::mount_and_open_catalog(GameSession& s, int& out_exit_code) {
  autovista_active_ = s.cfg->autovista;
  fs::path dlc_root = s.cfg->dlc_dir;
  if (dlc_root.empty()) {
    if (const char* env_dlc = std::getenv("SHIFT_FM4_DLC_DIR"); env_dlc && *env_dlc) dlc_root = env_dlc;
  }
  if (s.game_root.empty()) {
    const char* env_primary = std::getenv("SHIFT_FM4_ROOT");
    const char* env_alt = std::getenv("SHIFT_FM4_ISO");
    if (env_primary && *env_primary)
      s.game_root = env_primary;
    else if (env_alt && *env_alt)
      s.game_root = env_alt;
  }
  if (s.game_root.empty() && dlc_root.empty() && s.cfg->tu_path.empty()) {
    std::fprintf(stderr, "carview: --game %s requires --game-dir <disc-dir-or-iso> (or --dlc-dir <stfs-dir>)\n",
                 s.game_id.c_str());
    out_exit_code = 2;
    return false;
  }
  fs::path disc2_root = s.cfg->disc2_path;
  if (disc2_root.empty()) {
    if (const char* env_d2 = std::getenv("SHIFT_FM4_DISC2"); env_d2 && *env_d2) disc2_root = env_d2;
  }
  fs::path tu_root = s.cfg->tu_path;
  if (tu_root.empty()) {
    if (const char* env_tu = std::getenv("SHIFT_FM4_TU"); env_tu && *env_tu) tu_root = env_tu;
  }
  fm4::Fm4MountStats mstats{};
  std::string err;
  if (!fm4_mod_.mount_content(s.vfs, s.game_root, disc2_root.empty() ? nullptr : &disc2_root,
                              tu_root.empty() ? nullptr : &tu_root, dlc_root.empty() ? nullptr : &dlc_root,
                              &s.cfg->resolved_state_paths.root, &mstats, &err)) {
    std::fprintf(stderr, "carview(fm4): mount failed: %s\n", err.c_str());
    out_exit_code = 1;
    return false;
  }
  std::printf("[FM4] mount: disc1=%d disc2=%d tu=%d dlc_pkgs=%zu dlc_files=%zu cars=%zu tracks=%zu\n",
              mstats.disc1_mounted ? 1 : 0, mstats.disc2_mounted ? 1 : 0, mstats.tu_mounted ? 1 : 0,
              mstats.dlc_packages_mounted, mstats.dlc_files_mounted, mstats.cars_discovered, mstats.tracks_discovered);
  auto fm4_cat = fm4_mod_.open_catalog(s.vfs, &err);
  if (!fm4_cat) {
    std::fprintf(stderr, "carview(fm4): catalog load failed: %s\n", err.c_str());
    out_exit_code = 1;
    return false;
  }
  catalog_ = fm4_cat.get();
  s.catalog = std::move(fm4_cat);
  return true;
}

bool Fm4SessionDirector::open_world_backend(GameSession& s, int& out_exit_code) {
  const std::string req_spec = resolve_fm4_requested_world(s);
  const std::string target = s.showroom_mode ? s.showroom_room : (req_spec.empty() ? s.default_world : req_spec);
  std::tie(active_track_name_, active_ribbon_name_) = fm4::resolve_fm4_track_and_ribbon(
      s.vfs, fm4_mod_.discover_tracks(s.vfs), s.catalog.get(), target, s.showroom_mode);

  const auto manifest = s.showroom_mode ? fm4_mod_.showroom_manifest(active_track_name_)
                                        : fm4_mod_.circuit_manifest(active_track_name_, active_ribbon_name_);
  std::string err;
  if (!s.open_circuit_track(manifest, active_track_name_, /*allow_collision_fallback=*/true, err)) {
    std::fprintf(stderr, "carview(fm4): track '%s/%s' load failed: %s\n", active_track_name_.c_str(),
                 active_ribbon_name_.c_str(), err.c_str());
    out_exit_code = 1;
    return false;
  }
  return true;
}

bool Fm4SessionDirector::discover_swappable_cars(const GameSession& s, std::vector<std::string>& out) const {
  out = fm4_mod_.discover_cars(s.vfs);
  return true;
}

std::vector<std::string> Fm4SessionDirector::discover_hot_swap_tracks(const GameSession& s) const {
  return fm4::discover_fm4_track_ribbon_targets(s.vfs, fm4_mod_.discover_tracks(s.vfs), s.catalog.get());
}

void Fm4SessionDirector::apply_track_settings_ibl(GameSession& s, bool reupload_cubemap) {
  if (!s.backend) return;
  world::CircuitTrackLighting ts{};
  bool preset_specific = false;
  std::string src_vpath;
  if (!fm4::load_fm4_track_settings_from_vfs(s.vfs, active_track_name_, active_ribbon_name_, s.tod_preset, ts,
                                             &preset_specific, &src_vpath)) {
    if (s.backend->lighting().parsed) {
      ts = s.backend->lighting();
      src_vpath = s.backend->manifest().track_settings_vpath;
    }
  }
  const std::string probe_vp = fm4::resolve_fm4_ibl_cubemap_vpath(s.vfs, active_track_name_, active_ribbon_name_,
                                                                  s.tod_preset, s.backend->manifest().cubemap_vpath);
  s.sky_model = std::make_unique<fm4::Fm4TrackSettingsIblModel>(s.tod_preset, probe_vp, ts, preset_specific);
  s.sky_sample = s.sky_model->evaluate(float(s.tod_clock.hour()));
  std::string err;
  (void)s.sys.gpu_host.upload_sky_dome(s.sky_sample, err);
  if (reupload_cubemap) {
    (void)s.sys.gpu_host.upload_environment_cubemap(s.vfs, s.sky_sample.cubemap_vpath, s.sky_sample, err);
  }
  std::printf("[FM4] ibl-lighting: %s (track_settings=%d src=%s cubemap=%s)\n",
              std::string(s.sky_model->name()).c_str(), ts.parsed ? 1 : 0,
              src_vpath.empty() ? "none" : src_vpath.c_str(), s.sky_sample.cubemap_vpath.c_str());
}

void Fm4SessionDirector::on_gpu_ready(GameSession& s) {
  apply_track_settings_ibl(s, /*reupload_cubemap=*/false);
}

void Fm4SessionDirector::reset_rivals_lap_recording(uint32_t current_lap) {
  last_rivals_lap_ = current_lap;
  rivals_lap_clock_s_ = 0.0;
  rivals_last_sample_s_ = -1.0;
  recording_ghost_samples_.clear();
  has_ghost_pose_ = false;
}

void Fm4SessionDirector::select_rivals_for_track(std::string_view track_media) {
  active_rivals_event_id_.clear();
  if (!fm4_career_ || track_media.empty()) return;
  for (const auto& rv : fm4_career_->rivals_events()) {
    if (iequals_ascii(rv.track_media, track_media)) {
      active_rivals_event_id_ = rv.event_id;
      break;
    }
  }
  reset_rivals_lap_recording(1u);
}

void Fm4SessionDirector::on_world_and_grid_ready(GameSession& s) {
  const fs::path& base_state_root = s.base_state_root;
  fm4_career_ = std::make_unique<fm4::Fm4CareerSession>();
  (void)fm4_career_->load_from_mounted_catalog(s.vfs, s.catalog.get(), nullptr);
  fm4_save_path_ = fm4::Fm4CareerSession::default_save_path(base_state_root);
  if (!s.cfg->no_save && fs::exists(fm4_save_path_)) (void)fm4_career_->load(fm4_save_path_, nullptr);
  if (!fm4_save_path_.empty())
    (void)fm4::load_fm4_rivals_ghosts_dir(fm4_save_path_.parent_path() / "ghosts", *fm4_career_);

  if (!fm4_career_->loyalty_imported()) {
    const fs::path fm3_saves_dir = base_state_root / "games" / "fm3" / "saves";
    if (fs::exists(fm3_saves_dir)) {
      fm4::Fm4LoyaltyImportResult lres{};
      if (fm4_career_->import_fm3_loyalty(fm3_saves_dir, lres, nullptr) && !lres.already_imported) {
        std::printf("[FM4] loyalty-import: FM3 Lv %d -> +%lld CR, %zu gift cars\n", lres.fm3_driver_level,
                    static_cast<long long>(lres.bonus_cr_awarded), lres.gift_cars_awarded.size());
      }
    }
  }

  const std::string active_mk = resolve_active_make(s);
  if (!s.car_stats.media_name.empty() && !fm4_career_->owns_car(s.car_stats.media_name)) {
    fm4::Fm4GarageCar gcar{};
    gcar.media_name = s.car_stats.media_name;
    gcar.display_name = s.active_car_label.empty() ? s.car_stats.media_name : s.active_car_label;
    gcar.make_name = active_mk;
    gcar.source = "starter";
    if (s.catalog) {
      if (const auto* cc = s.catalog->find_car_by_media(s.car_stats.media_name)) {
        if (cc->year > 1900) gcar.year = cc->year;
        if (cc->class_id >= 0) gcar.car_class = cc->class_id;
        if (cc->performance_index > 0) gcar.pi = cc->performance_index;
      }
    }
    (void)fm4_career_->add_garage_car(std::move(gcar));
  }
  fm4_career_->set_active_car_media(s.car_stats.media_name);
  select_rivals_for_track(active_track_name_);

  const auto* aff = fm4_career_->manufacturer_affinity(active_mk);
  std::printf(
      "[FM4] career: World Tour S%d/%d (%s) - CR %lld - LVL %d - Affinity(%s)=Lv%d (%d%% off) - mounted=%d - %s\n",
      fm4_career_->world_tour_season(), fm4::Fm4CareerSession::kMaxSeason,
      fm4::Fm4CareerSession::season_name(fm4_career_->world_tour_season()),
      static_cast<long long>(fm4_career_->credits()), fm4_career_->driver_level(), active_mk.c_str(),
      aff ? aff->level : 0, fm4_career_->upgrade_discount_percent(active_mk),
      fm4_career_->has_mounted_catalog() ? 1 : 0, fm4_career_->rivals_summary_text().c_str());

  if (autovista_active_) autovista_.reset(s.cfg->autovista_hotspot);
}

void Fm4SessionDirector::get_initial_shell_progression(const GameSession& /*s*/, uint64_t& start_cr, uint32_t& start_lv,
                                                       uint64_t& start_xp) const {
  if (!fm4_career_) return;
  start_cr = std::max<uint64_t>(start_cr, uint64_t(std::max<int64_t>(0, fm4_career_->credits())));
  start_lv = std::max<uint32_t>(1u, uint32_t(std::max(1, fm4_career_->driver_level())));
  start_xp = uint64_t(std::max<int64_t>(0, fm4_career_->driver_xp()));
}

bool Fm4SessionDirector::is_car_owned_in_garage(int64_t car_id) const {
  if (!fm4_career_ || !catalog_ || car_id <= 0) return false;
  const auto* cc = catalog_->find_car(car_id);
  return cc && !cc->media_name.empty() && fm4_career_->owns_car(cc->media_name);
}

std::vector<ShellEventEntry> Fm4SessionDirector::build_initial_shell_events(const GameSession& s) const {
  std::vector<ShellEventEntry> shell_events;
  if (!fm4_career_) return shell_events;
  const std::string mk = resolve_active_make(s);
  int32_t cls = 5;
  if (s.catalog) {
    if (const auto* cc = s.catalog->find_car_by_media(s.car_stats.media_name); cc && cc->class_id > 0)
      cls = cc->class_id;
  }
  for (const auto& card : fm4_career_->build_adaptive_event_cards(cls, mk)) {
    ShellEventEntry se{};
    se.id = card.event_id;
    se.title = card.title;
    char sub[128];
    std::snprintf(sub, sizeof(sub), "%s - %s - %u Laps - +%lld Affinity XP", card.category.c_str(),
                  card.track_display.c_str(), card.laps, static_cast<long long>(card.affinity_xp_reward));
    se.subtitle = sub;
    se.world_or_hub = card.track_media;
    se.laps = card.laps;
    se.reward_cr = uint64_t(std::max<int64_t>(1000, card.base_cr_payout));
    se.reward_xp = uint32_t(std::max<int64_t>(250, card.driver_xp_reward));
    se.completed = (fm4_career_->event_medal(card.event_id) != fm4::Fm4EventMedal::kNone);
    shell_events.push_back(std::move(se));
  }
  for (const auto& rv : fm4_career_->rivals_events()) {
    if (shell_events.size() >= 6u) break;
    const auto* ar = fm4_career_->active_rival(rv.event_id);
    ShellEventEntry se{};
    se.id = rv.event_id;
    se.title = "RIVALS: " + rv.title;
    char sub[128];
    if (ar) {
      std::snprintf(sub, sizeof(sub), "Beat %s (%.2fs %s) - Bounty %lld CR", ar->driver_tag.c_str(), ar->lap_time_s,
                    ar->clean_lap ? "Clean" : "Dirty", static_cast<long long>(ar->bounty_cr));
    } else {
      std::snprintf(sub, sizeof(sub), "Rivals Ladder Cleared (%d beaten)", rv.rivals_beaten);
    }
    se.subtitle = sub;
    se.world_or_hub = rv.track_media;
    se.laps = 2u;
    se.reward_cr = ar ? uint64_t(std::max<int64_t>(1000, ar->bounty_cr)) : 12000u;
    se.reward_xp = 1500u;
    se.completed = (rv.rivals_beaten > 0);
    shell_events.push_back(std::move(se));
  }
  return shell_events;
}

void Fm4SessionDirector::on_shell_ready(GameSession& s) {
  if (fm4_career_) {
    for (const auto& gcar : fm4_career_->garage()) {
      (void)s.sys.game_shell.set_car_owned_by_media(gcar.media_name, true);
    }
  }
  sync_shell_context(s);
}

void Fm4SessionDirector::sync_shell_garage_to_career(GameSession& s) {
  if (!fm4_career_) return;
  const size_t n = s.sys.game_shell.catalog_car_count();
  for (size_t i = 0; i < n; ++i) {
    const ShellCarEntry* ce = s.sys.game_shell.catalog_car(i);
    if (!ce || !ce->owned || ce->media_name.empty() || fm4_career_->owns_car(ce->media_name)) continue;
    fm4::Fm4GarageCar gcar{};
    gcar.media_name = ce->media_name;
    gcar.display_name = ce->display_name;
    gcar.make_name = ce->make_name;
    gcar.year = ce->year;
    gcar.pi = ce->current_pi;
    gcar.source = "purchased";
    if (s.catalog) {
      if (const auto* cc = s.catalog->find_car_by_media(ce->media_name); cc && cc->class_id >= 0) {
        gcar.car_class = cc->class_id;
      }
    }
    (void)fm4_career_->add_garage_car(std::move(gcar));
  }
}

void Fm4SessionDirector::on_after_car_swap(GameSession& s, std::string_view media_name) {
  if (!fm4_career_) return;
  sync_shell_garage_to_career(s);
  fm4_career_->set_active_car_media(std::string(media_name));
  sync_shell_context(s);
  s.sys.game_shell.set_events(build_initial_shell_events(s));
}

bool Fm4SessionDirector::reload_world_or_hub(GameSession& s, std::string_view target_name, uint32_t target_laps,
                                             bool& out_success) {
  auto [track_name, chosen_ribbon] =
      fm4::resolve_fm4_track_and_ribbon(s.vfs, fm4_mod_.discover_tracks(s.vfs), s.catalog.get(), target_name, false);
  const auto manifest = fm4_mod_.circuit_manifest(track_name, chosen_ribbon);
  const std::string display_target =
      iequals_ascii(chosen_ribbon, "ribbon_00") ? track_name : (track_name + "/" + chosen_ribbon);
  out_success = s.reload_circuit_track(manifest, display_target, target_laps, /*allow_collision_fallback=*/true);
  if (out_success) {
    active_track_name_ = track_name;
    active_ribbon_name_ = chosen_ribbon;
    apply_track_settings_ibl(s, /*reupload_cubemap=*/true);
    if (active_rivals_event_id_.empty()) select_rivals_for_track(active_track_name_);
    reset_rivals_lap_recording(1u);
  }
  return true;
}

void Fm4SessionDirector::step_autovista(GameSession& /*s*/, float dt_sec, int headless_step, int headless_total) {
  if (!autovista_active_) return;
  if (headless_step >= 0 && headless_step == std::max(1, headless_total / 2)) autovista_.trigger_engine_rev();
  autovista_.step(dt_sec);
}

fm4::RivalsLapResult Fm4SessionDirector::submit_rivals_lap_and_save(GameSession& s, std::string_view event_id,
                                                                    double lap_time_s, bool clean_lap) {
  fm4::RivalsGhostRecord rec{
      std::string(event_id),   active_track_name_, s.car_stats.media_name, lap_time_s, clean_lap, "PLAYER",
      recording_ghost_samples_};
  const auto rres = fm4_career_->submit_rivals_lap(event_id, lap_time_s, clean_lap, s.car_stats.media_name,
                                                   resolve_active_make(s), rec.valid() ? &rec : nullptr);
  if (rres.new_personal_best && rec.valid() && !s.cfg->no_save && !fm4_save_path_.empty()) {
    (void)fm4::save_fm4_rivals_ghost_in_dir(fm4_save_path_.parent_path() / "ghosts", rec);
  }
  return rres;
}

void Fm4SessionDirector::post_step_field(GameSession& s, bool /*interactive_player*/, const drive::Input& player_in,
                                         float dt_sec, const std::vector<drive::CarContactEvent>& /*car_contacts*/) {
  if (status_toast_timer_s_ > 0.0f) status_toast_timer_s_ = std::max(0.0f, status_toast_timer_s_ - dt_sec);
  if (autovista_active_ || s.showroom_mode || !fm4_career_ || s.sys.vehicles.empty() ||
      active_rivals_event_id_.empty()) {
    has_ghost_pose_ = false;
    return;
  }
  const auto& v0 = *s.sys.vehicles[0];
  rivals_lap_clock_s_ += double(std::max(0.0f, dt_sec));
  if (rivals_lap_clock_s_ - rivals_last_sample_s_ >= 0.10 && recording_ghost_samples_.size() < 12000u) {
    const drive::Vec3 p = v0.position();
    const drive::Vec3 fwd = drive::rotate(v0.orientation(), {0.0, 0.0, 1.0});
    recording_ghost_samples_.push_back(fm4::RivalsGhostSample{
        rivals_lap_clock_s_, p.x, p.y, p.z, std::atan2(fwd.x, fwd.z), std::fabs(v0.speed()), player_in.steer});
    rivals_last_sample_s_ = rivals_lap_clock_s_;
  }
  const auto* best_g = fm4_career_->best_rivals_ghost(active_rivals_event_id_);
  has_ghost_pose_ = best_g && fm4::sample_fm4_ghost(*best_g, rivals_lap_clock_s_, ghost_pose_);

  const auto* prog = s.sys.racing_line ? s.sys.director.racer(0) : nullptr;
  if (prog && prog->lap > last_rivals_lap_ && s.player_last_lap_s > 1.0) {
    const auto rres = submit_rivals_lap_and_save(s, active_rivals_event_id_, s.player_last_lap_s, !prog->dirty_lap);
    if (rres.beat_rival) {
      status_toast_title_ = "RIVAL DEFEATED: " + rres.beaten_rival_tag;
      status_toast_detail_ = "+" + std::to_string(rres.bounty_cr_earned) + " CR | +" +
                             std::to_string(rres.affinity_xp_earned) + " AFFINITY XP";
      status_toast_timer_s_ = 6.0f;
      s.sys.game_shell.sync_progression(uint64_t(std::max<int64_t>(0, fm4_career_->credits())),
                                        uint32_t(std::max(1, fm4_career_->driver_level())),
                                        uint64_t(std::max<int64_t>(0, fm4_career_->driver_xp())));
      sync_shell_context(s);
      s.sys.game_shell.set_events(build_initial_shell_events(s));
      if (!s.cfg->no_save && !fm4_save_path_.empty()) (void)fm4_career_->save(fm4_save_path_, nullptr);
    }
    reset_rivals_lap_recording(prog->lap);
  }
}

bool Fm4SessionDirector::claim_next_level_reward(GameSession& s, size_t choice_index) {
  if (!fm4_career_) return false;
  const auto pending = fm4_career_->pending_level_offers();
  if (pending.empty()) return false;
  const auto* offer = pending.front();
  const size_t idx = std::min(choice_index, offer->choices.empty() ? 0u : offer->choices.size() - 1u);
  const std::string chosen_disp = offer->choices.empty() ? std::string{} : offer->choices[idx].display_name;
  const std::string chosen_media = offer->choices.empty() ? std::string{} : offer->choices[idx].media_name;
  if (!fm4_career_->claim_level_reward_car(idx, offer->driver_level, nullptr)) return false;
  if (!chosen_media.empty()) (void)s.sys.game_shell.set_car_owned_by_media(chosen_media, true);
  status_toast_title_ = "DRIVER LEVEL " + std::to_string(offer->driver_level) + " GIFT CAR CLAIMED";
  status_toast_detail_ = chosen_disp + " ADDED TO GARAGE";
  status_toast_timer_s_ = 6.0f;
  if (!s.cfg->no_save && !fm4_save_path_.empty()) (void)fm4_career_->save(fm4_save_path_, nullptr);
  std::printf("[FM4] level-reward: Lv%d claimed %s (%s)\n", offer->driver_level, chosen_disp.c_str(),
              chosen_media.c_str());
  return true;
}

void Fm4SessionDirector::on_sdl_event(GameSession& s, const SDL_Event& ev, bool overlay_open, int px_w, int px_h,
                                      bool& /*running*/, bool& out_consumed) {
  (void)overlay_open;
  out_consumed = false;
  if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
    if (ev.key.key == SDLK_F8) {
      autovista_active_ = !autovista_active_;
      if (autovista_active_) {
        s.sys.game_shell.close();
        autovista_.reset(s.cfg->autovista_hotspot);
      }
      std::printf("[%s] autovista: %s\n", s.badge.c_str(), autovista_active_ ? "ON" : "OFF");
      out_consumed = true;
      return;
    }
    if (!autovista_active_ && !s.sys.game_shell.is_open() && ev.key.key == SDLK_F9 && fm4_career_ &&
        !fm4_career_->pending_level_offers().empty()) {
      out_consumed = claim_next_level_reward(s, 0u);
      return;
    }
    if (autovista_active_ && !s.sys.game_shell.is_open() && handle_autovista_key(ev.key.key, autovista_)) {
      out_consumed = true;
      return;
    }
  }
  if (autovista_active_ && !s.sys.game_shell.is_open() && ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
      ev.button.button == SDL_BUTTON_LEFT && s.win) {
    int cur_log_w = int(s.fb_w), cur_log_h = int(s.fb_h);
    SDL_GetWindowSize(s.win, &cur_log_w, &cur_log_h);
    const float sx = cur_log_w > 0 ? float(px_w) / float(cur_log_w) : 1.0f;
    const float sy = cur_log_h > 0 ? float(px_h) / float(cur_log_h) : 1.0f;
    (void)autovista_.handle_pointer_click(ev.button.x * sx, ev.button.y * sy, uint32_t(std::max(1, px_w)),
                                          uint32_t(std::max(1, px_h)));
  }
}

void Fm4SessionDirector::handle_shell_result(GameSession& s, const ShellStepResult& sres) {
  if (fm4_career_) {
    if (const auto* ev = s.sys.game_shell.selected_event()) {
      active_event_id_ = ev->id;
      if (fm4_career_->find_rivals_event(ev->id)) {
        active_rivals_event_id_ = ev->id;
      } else if (sres.start_race) {
        select_rivals_for_track(active_track_name_);
      }
    }
    if (sres.start_race || sres.restart_race) reset_rivals_lap_recording(1u);
  }
  if (!sres.launch_autovista) return;
  s.sys.game_shell.close();
  autovista_active_ = true;
  autovista_.reset(s.cfg->autovista_hotspot);
  LoadedCarStats slod_stats{};
  size_t slod_idx = s.player_asset_idx;
  std::string slod_err;
  if (s.sys.gpu_host.load_and_upload_car(s.vfs, *s.catalog, s.car_stats.media_name, s.default_car, s.mat_profile,
                                         slod_stats, slod_idx, slod_err, /*prefer_slod=*/true)) {
    s.car_stats = slod_stats;
    s.active_car_label = s.resolve_car_label(s.car_stats.media_name);
    s.player_asset_idx = slod_idx;
    if (!s.car_asset_indices.empty()) s.car_asset_indices[0] = s.player_asset_idx;
  }
  std::printf("[%s] autovista: launched from shell (slod=%d)\n", s.badge.c_str(), s.car_stats.is_slod ? 1 : 0);
}

void Fm4SessionDirector::augment_audio_telemetry(const GameSession& /*s*/, audio::LiveAudioTelemetry& tel) const {
  if (!autovista_active_) return;
  const float rev = autovista_.engine_rev_rpm_norm();
  tel.rpm = 950.0 + double(rev) * std::max(1000.0, tel.redline_rpm - 1150.0);
  tel.throttle = double(rev);
}

std::string Fm4SessionDirector::build_career_status(const GameSession& s) const {
  if (!fm4_career_) return {};
  const std::string mk = resolve_active_make(s);
  const auto* aff = fm4_career_->manufacturer_affinity(mk);
  const size_t pending_gifts = fm4_career_->pending_level_offers().size();
  char buf[256];
  std::snprintf(buf, sizeof(buf), "FM4 WORLD TOUR S%d/%d (%s) - CR %lld - LVL %d - AFFINITY %s LV%d (%d%% OFF)%s",
                fm4_career_->world_tour_season(), fm4::Fm4CareerSession::kMaxSeason,
                fm4::Fm4CareerSession::season_name(fm4_career_->world_tour_season()),
                static_cast<long long>(fm4_career_->credits()), fm4_career_->driver_level(), mk.c_str(),
                aff ? aff->level : 0, fm4_career_->upgrade_discount_percent(mk),
                pending_gifts > 0u ? " - [F9 GIFT READY]" : "");
  return buf;
}

void Fm4SessionDirector::get_ui_progression(const GameSession& /*s*/, int64_t& credits, int64_t& xp, int& level) const {
  if (!fm4_career_) return;
  credits = fm4_career_->credits();
  xp = fm4_career_->driver_xp();
  level = fm4_career_->driver_level();
}

void Fm4SessionDirector::augment_ui_view_model(const GameSession& s, shift::ui::UiViewModel& vm,
                                               double /*sim_time_s*/) const {
  if (!fm4_career_) return;
  const std::string mk = resolve_active_make(s);
  const auto* aff = fm4_career_->manufacturer_affinity(mk);
  vm.set_number("fm4_world_tour_season", float(fm4_career_->world_tour_season()));
  vm.set_number("fm4_world_tour_stop", float(fm4_career_->world_tour_stop()));
  vm.set_number("fm4_affinity_level", float(aff ? aff->level : 0));
  vm.set_number("fm4_affinity_discount_pct", float(fm4_career_->upgrade_discount_percent(mk)));
  vm.set_number("fm4_pending_level_rewards", float(fm4_career_->pending_level_offers().size()));
  vm.set_number("fm4_rivals_beaten", float(fm4_career_->total_rivals_beaten()));
  vm.set_string("fm4_ribbon", active_ribbon_name_);
}

void Fm4SessionDirector::append_extra_poses(GameSession& s, bool dusk_or_night, bool /*night_lights*/,
                                            std::vector<GpuCarPose>& poses) {
  if (autovista_active_ && !poses.empty()) {
    autovista_.apply_to_car_pose(poses[0]);
    return;
  }
  if (!has_ghost_pose_ || s.showroom_mode) return;
  GpuCarPose gp{};
  gp.position = {ghost_pose_.x, ghost_pose_.y, ghost_pose_.z};
  const double half_yaw = ghost_pose_.yaw_rad * 0.5;
  gp.orientation = drive::Quat{0.0, std::sin(half_yaw), 0.0, std::cos(half_yaw)};
  gp.paint = {0.42f, 0.78f, 1.0f};
  gp.asset_index = s.player_asset_idx;
  gp.headlights_on = dusk_or_night;
  poses.push_back(gp);
}

void Fm4SessionDirector::populate_mode_overlay(const GameSession& s, bool capture_clean_photo,
                                               HudModeOverlay& ov) const {
  if (capture_clean_photo || ov.show_banner || s.showroom_mode || autovista_active_ || !fm4_career_) return;
  if (status_toast_timer_s_ > 0.0f && !status_toast_title_.empty()) {
    ov.show_banner = true;
    ov.banner_title = status_toast_title_;
    ov.banner_detail = status_toast_detail_;
    ov.banner_accent = ui::rgba(76, 214, 132, 255);
    return;
  }
  const auto pending = fm4_career_->pending_level_offers();
  if (!pending.empty()) {
    const auto* off = pending.front();
    const std::string car_lbl = off->choices.empty() ? std::string("Prize Car") : off->choices.front().display_name;
    ov.show_banner = true;
    ov.banner_top_right = true;
    ov.banner_title = "DRIVER LEVEL " + std::to_string(off->driver_level) + " REWARD AVAILABLE";
    ov.banner_detail =
        "PRESS F9 TO CLAIM " + upper_ascii(car_lbl) + " (" + std::to_string(pending.size()) + " PENDING)";
    ov.banner_accent = ui::rgba(246, 188, 44, 255);
    return;
  }
  if (!active_rivals_event_id_.empty()) {
    if (const auto* ar = fm4_career_->active_rival(active_rivals_event_id_)) {
      char det[160];
      std::snprintf(det, sizeof(det), "TARGET %s: %.2fs (%s) | BOUNTY %lld CR | GHOST %s", ar->driver_tag.c_str(),
                    ar->lap_time_s, ar->clean_lap ? "CLEAN" : "ANY", static_cast<long long>(ar->bounty_cr),
                    has_ghost_pose_ ? "ON TRACK" : "RECORDING");
      ov.show_banner = true;
      ov.banner_top_right = true;
      ov.banner_title = "FM4 RIVALS CHALLENGE";
      ov.banner_detail = det;
      ov.banner_accent = ui::rgba(198, 28, 42, 255);
    }
  }
}

bool Fm4SessionDirector::eval_title_camera(const GameSession& s, uint32_t fb_w, uint32_t fb_h, float out_vp[16],
                                           std::array<float, 3>& out_eye, float& out_near_z, float& out_far_z,
                                           std::string& out_cam_name) const {
  if (!autovista_active_ || s.sys.vehicles.empty()) return false;
  autovista_.build_camera(s.sys.vehicles[0]->position(), s.sys.vehicles[0]->orientation(), fb_w, fb_h, out_vp, out_eye);
  out_cam_name = std::string("AUTOVISTA: ") + autovista_.active_hotspot_title();
  out_near_z = (autovista_.active_hotspot() == Fm4AutovistaController::kCockpit) ? 0.08f : 0.14f;
  out_far_z = 2500.0f;
  return true;
}

bool Fm4SessionDirector::render_title_hud_override(GameSession& s, double /*anim_time_s*/, uint32_t fb_w, uint32_t fb_h,
                                                   const float vp[16], ui::List& out_ui) {
  if (!autovista_active_ || s.sys.vehicles.empty() || !vp) return false;
  const auto av_specs = build_autovista_specs(s);
  autovista_.build_hud(out_ui, fb_w, fb_h, vp, s.sys.vehicles[0]->position(), s.sys.vehicles[0]->orientation(),
                       av_specs);
  return true;
}

void Fm4SessionDirector::on_post_race_award(GameSession& s, uint32_t finish_pos, uint32_t total_racers,
                                            uint64_t base_cr, uint64_t /*total_award_cr*/, uint32_t xp_earned,
                                            bool clean_lap) {
  if (!fm4_career_) return;
  std::string ev_id = active_event_id_;
  if (ev_id.empty()) {
    if (const auto* se = s.sys.game_shell.selected_event()) ev_id = se->id;
  }
  if (!ev_id.empty() && fm4_career_->find_rivals_event(ev_id)) {
    const double lap_s = (s.player_last_lap_s > 1.0) ? s.player_last_lap_s : std::max(30.0, rivals_lap_clock_s_);
    (void)submit_rivals_lap_and_save(s, ev_id, lap_s, clean_lap);
  } else {
    fm4::Fm4RaceResultInput fm4_in{};
    fm4_in.event_id = ev_id.empty() ? s.track_label : ev_id;
    fm4_in.finish_position = int(finish_pos);
    fm4_in.total_racers = int(total_racers);
    fm4_in.car_make = resolve_active_make(s);
    fm4_in.base_cr_payout = int64_t(base_cr);
    fm4_in.base_driver_xp = int64_t(xp_earned);
    fm4_in.base_affinity_xp = 1600;
    fm4_in.difficulty_bonus_pct = difficulty_cr_bonus_pct(s.sys.assists_cfg);
    fm4_in.clean_lap = clean_lap;
    (void)fm4_career_->record_world_tour_race_result(fm4_in);
  }
  s.sys.game_shell.sync_progression(uint64_t(std::max<int64_t>(0, fm4_career_->credits())),
                                    uint32_t(std::max(1, fm4_career_->driver_level())),
                                    uint64_t(std::max<int64_t>(0, fm4_career_->driver_xp())));
  sync_shell_context(s);
  s.sys.game_shell.set_events(build_initial_shell_events(s));
  if (!s.cfg->no_save && !fm4_save_path_.empty()) (void)fm4_career_->save(fm4_save_path_, nullptr);
}

void Fm4SessionDirector::on_shell_credits_mutated(GameSession& s, const ShellStepResult& /*sres*/) {
  if (!fm4_career_ || fm4_save_path_.empty()) return;
  fm4_career_->set_credits(int64_t(s.sys.game_shell.credits()));
  sync_shell_garage_to_career(s);
  if (!s.cfg->no_save) (void)fm4_career_->save(fm4_save_path_, nullptr);
  sync_shell_context(s);
}

void Fm4SessionDirector::save_session(GameSession& s) {
  if (!s.cfg->no_save && fm4_career_ && !fm4_save_path_.empty()) {
    sync_shell_garage_to_career(s);
    (void)fm4_career_->save(fm4_save_path_, nullptr);
  }
}

std::string Fm4SessionDirector::resolve_active_make(const GameSession& s) const {
  if (s.catalog) {
    std::string lookup = s.car_stats.media_name;
    if (lower_ascii(lookup).ends_with("_slod") && lookup.size() > 5u) lookup.resize(lookup.size() - 5u);
    if (const auto* cc = s.catalog->find_car_by_media(lookup)) {
      const std::string mk = s.resolve_make_label(cc->make_id, cc->media_name);
      if (!mk.empty()) return mk;
    }
  }
  return fm4::Fm4CareerSession::infer_make_from_car_media(s.car_stats.media_name);
}

AutovistaVehicleSpecs Fm4SessionDirector::build_autovista_specs(const GameSession& s) const {
  AutovistaVehicleSpecs sp{};
  sp.display_name = s.active_car_label;
  sp.make_name = resolve_active_make(s);
  sp.year = 2012;
  sp.performance_index = 685;
  if (s.catalog) {
    std::string lookup = s.car_stats.media_name;
    if (lower_ascii(lookup).ends_with("_slod") && lookup.size() > 5u) lookup.resize(lookup.size() - 5u);
    if (const auto* cc = s.catalog->find_car_by_media(lookup)) {
      if (cc->year > 1900) sp.year = int32_t(cc->year);
      if (cc->performance_index > 0) sp.performance_index = int32_t(cc->performance_index);
      if (cc->curb_weight > 400.0 && cc->curb_weight < 5000.0) {
        char wbuf[32];
        std::snprintf(wbuf, sizeof(wbuf), "%.0f KG", cc->curb_weight);
        sp.weight_label = wbuf;
      }
    }
  }
  sp.car_class = MultiGameShell::class_letter_for_pi(s.game_id, uint32_t(std::max(100, sp.performance_index)));
  if (sp.weight_label.empty()) sp.weight_label = "1495 KG";
  if (sp.power_label.empty()) {
    sp.power_label = std::to_string(std::clamp(220 + (sp.performance_index - 300), 180, 920)) + " HP";
  }
  sp.is_slod = s.car_stats.is_slod;
  sp.has_hood_panel = s.car_stats.has_hood_mesh;
  sp.has_door_panels = s.car_stats.has_door_left_mesh || s.car_stats.has_door_right_mesh;
  sp.has_trunk_panel = s.car_stats.has_trunk_mesh;
  return sp;
}

void Fm4SessionDirector::sync_shell_context(GameSession& s) const {
  if (!fm4_career_) return;
  ShellContext ctx = s.sys.game_shell.context();
  ctx.fm4_world_tour_season = fm4_career_->world_tour_season();
  ctx.fm4_world_tour_max_seasons = fm4::Fm4CareerSession::kMaxSeason;
  const std::string mk = resolve_active_make(s);
  ctx.fm4_affinity_make = mk;
  const auto* aff = fm4_career_->manufacturer_affinity(mk);
  ctx.fm4_affinity_level = aff ? aff->level : 0;
  ctx.fm4_affinity_discount_pct = fm4_career_->upgrade_discount_percent(mk);
  ctx.fm4_loyalty_imported = fm4_career_->loyalty_imported();
  ctx.fm4_rivals_summary = fm4_career_->rivals_summary_text();
  s.sys.game_shell.set_context(ctx);
}

}  // namespace carview
