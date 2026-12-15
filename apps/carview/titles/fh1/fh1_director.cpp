#include "titles/fh1/fh1_director.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "minimap_hud.h"
#include "runtime/game_session.h"
#include "runtime/open_world_traffic_host.h"
#include "screens/engine_pause_menu.h"
#include "screens/engine_settings_menu.h"
#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"
#include "ui.h"
#include "ui/ui4_hud_session_adapter.h"
#include "wave_d_physics_bridge.h"

namespace carview {

namespace fs = std::filesystem;
using shift::core::icontains_ascii;
using shift::core::iequals_ascii;
using shift::core::lower_ascii;

namespace {

constexpr std::array<const char*, 8> kFh1TrafficMedia = {
    "FOR_Fiesta_09", "VW_Fox_11",     "VW_BoraVR6_03",     "FOR_Transit_11",
    "AUD_S4_04",     "TOY_YarisS_08", "SUB_LegacyB4GT_05", "MER_C32AMG_04",
};

constexpr std::array<std::array<float, 3>, 6> kColoradoTrafficPaints{{
    {0.86f, 0.88f, 0.90f},
    {0.58f, 0.62f, 0.66f},
    {0.16f, 0.20f, 0.26f},
    {0.66f, 0.14f, 0.14f},
    {0.16f, 0.34f, 0.22f},
    {0.72f, 0.62f, 0.44f},
}};

bool wants_rally_world(const GameSession& s) {
  if (s.mode_lo == "rally" || s.mode_lo == "coloradodirt") return true;
  if (!s.cfg->world_dir.empty() && icontains_ascii(s.cfg->world_dir.string(), "coloradodirt")) return true;
  if (!s.cfg->hub_name.empty() && icontains_ascii(s.cfg->hub_name, "rally")) return true;
  return false;
}

bool match_fh1_named_spawn(const shift::games::fh1::Fh1GameModule& mod, std::string_view target,
                           shift::WorldSpawn& out) {
  if (target.empty()) return false;
  for (const auto& sp : mod.named_spawns()) {
    if (iequals_ascii(sp.id, target) || iequals_ascii(sp.label, target) || icontains_ascii(sp.id, target) ||
        icontains_ascii(sp.label, target)) {
      out = sp;
      return true;
    }
  }
  return false;
}

audio::AmbienceBiome resolve_fh1_audio_biome(audio::AudioSnapshotMode snap, const drive::Vec3& pos) {
  if (snap == audio::AudioSnapshotMode::kUiInterior) return audio::AmbienceBiome::kWorkshopFestival;
  const double df = std::hypot(pos.x - (-1360.0), pos.z - (-210.0));
  if (df < 550.0) return audio::AmbienceBiome::kFestival;
  return audio::AmbienceBiome::kTown;
}

}  // namespace

Fh1SessionDirector::Fh1SessionDirector() : traffic_host_(std::make_unique<OpenWorldTrafficHost>()) {}

Fh1SessionDirector::~Fh1SessionDirector() = default;

TitleSessionCaps Fh1SessionDirector::caps() const {
  TitleSessionCaps c{};
  c.badge = "FH1";
  c.hud_accent_rgba = ui::rgba(246, 152, 24, 255);
  c.default_showroom_room = "uiautoshow";
  c.tod_vfs_dir = "media/tracks/colorado";
  c.supports_tuning = true;
  c.suppress_showroom_dev_hud = true;
  c.use_horizon_surface_table = true;
  c.load_disc_surface_xml = true;
  c.load_world_smashables = true;
  c.load_world_tod = true;
  c.has_realtimesky = true;
  c.allow_open_world_hubs = true;
  c.max_distinct_rivals = 7u;
  return c;
}

bool Fh1SessionDirector::mount_and_open_catalog(GameSession& s, int& out_exit_code) {
  if (s.game_root.empty() && !s.cfg->play_dir.empty()) {
    std::string play_txt;
    if (shift::core::read_text_file(s.cfg->play_dir / "play.txt", play_txt)) {
      size_t pos = 0;
      while (pos < play_txt.size()) {
        size_t nl = play_txt.find('\n', pos);
        if (nl == std::string::npos) nl = play_txt.size();
        const std::string_view line = shift::core::trim_ascii(std::string_view(play_txt).substr(pos, nl - pos));
        pos = nl + 1;
        if (line.size() > 5u && shift::core::istarts_with_ascii(line, "game ")) {
          const fs::path cand(shift::core::trim_ascii(line.substr(5u)));
          s.game_root = cand.is_absolute() ? cand : (s.cfg->play_dir / cand);
          break;
        }
      }
    }
    if (s.game_root.empty()) {
      const fs::path fallback_game = s.cfg->play_dir / "game";
      std::error_code ec;
      if (fs::exists(fallback_game, ec)) s.game_root = fallback_game;
    }
  }
  if (s.game_root.empty()) {
    for (const char* env_name : {"SHIFT_FH1_ISO", "SHIFT_FH1_ROOT", "FH1_ROOT"}) {
      if (const char* v = std::getenv(env_name); v && *v) {
        s.game_root = v;
        break;
      }
    }
  }
  if (s.game_root.empty()) {
    std::fprintf(stderr, "carview: --game %s requires --game-dir <disc-dir-or-iso>\n", s.game_id.c_str());
    out_exit_code = 2;
    return false;
  }

  fs::path tu_root = s.cfg->tu_path;
  if (tu_root.empty()) {
    if (const char* env_tu = std::getenv("SHIFT_FH1_TU"); env_tu && *env_tu) tu_root = env_tu;
  }
  fs::path dlc_root = s.cfg->dlc_dir;
  if (dlc_root.empty()) {
    if (const char* env_dlc = std::getenv("SHIFT_FH1_DLC"); env_dlc && *env_dlc) dlc_root = env_dlc;
  }
  const fs::path* tu_ptr = tu_root.empty() ? nullptr : &tu_root;
  const fs::path* dlc_ptr = dlc_root.empty() ? nullptr : &dlc_root;
  const shift::GameStatePaths* sp_ptr =
      s.cfg->resolved_state_paths.root.empty() ? nullptr : &s.cfg->resolved_state_paths;

  std::string err;
  if (!fh1_mod_.mount_content(s.vfs, s.game_root, sp_ptr, &err, tu_ptr, dlc_ptr)) {
    std::fprintf(stderr, "carview(fh1): mount failed: %s\n", err.c_str());
    out_exit_code = 1;
    return false;
  }

  auto sql_cat = std::make_unique<shift::catalog::ForzaSqliteCatalog>();
  if (!sql_cat->load_from_vfs(s.vfs, fh1_mod_.layout(), &err)) {
    std::fprintf(stderr, "carview(fh1): catalog load failed: %s\n", err.c_str());
    out_exit_code = 1;
    return false;
  }
  s.catalog = std::move(sql_cat);
  return true;
}

bool Fh1SessionDirector::open_world_backend(GameSession& s, int& out_exit_code) {
  auto ow = std::make_unique<world::OpenWorldBackend>();
  rally_world_active_ = !s.showroom_mode && wants_rally_world(s);
  auto manifest = s.showroom_mode
                      ? fh1_mod_.showroom_manifest(s.showroom_room)
                      : (rally_world_active_ ? fh1_mod_.rally_world_manifest() : fh1_mod_.default_world_manifest());

  double fx = manifest.default_spawn[0];
  double fz = manifest.default_spawn[2];
  const double stream_radius = s.showroom_mode ? 200.0 : 500.0;
  if (!s.showroom_mode) {
    if (s.cfg->have_spawn) {
      fx = s.cfg->spawn[0];
      fz = s.cfg->spawn[2];
      manifest.default_spawn = {float(s.cfg->spawn[0]), float(s.cfg->spawn[1]), float(s.cfg->spawn[2])};
      manifest.default_heading_rad = float(s.cfg->spawn[3]);
    } else if (s.cfg->near_given) {
      fx = s.cfg->near_x;
      fz = s.cfg->near_z;
      manifest.default_spawn = {float(fx), 0.0f, float(fz)};
      manifest.default_heading_rad = float(s.cfg->near_heading * (3.14159265358979323846 / 180.0));
    } else if (!s.cfg->hub_name.empty()) {
      shift::WorldSpawn sp{};
      if (match_fh1_named_spawn(fh1_mod_, s.cfg->hub_name, sp)) {
        fx = sp.x;
        fz = sp.z;
        manifest.default_spawn = {float(sp.x), float(sp.y), float(sp.z)};
        manifest.default_heading_rad = float(sp.heading_deg * (3.14159265358979323846 / 180.0));
        s.current_hub_name = sp.label;
      }
    } else if (!rally_world_active_) {
      const auto sp = fh1_mod_.default_spawn();
      fx = sp.x;
      fz = sp.z;
      manifest.default_spawn = {float(sp.x), float(sp.y), float(sp.z)};
      manifest.default_heading_rad = float(sp.heading_deg * (3.14159265358979323846 / 180.0));
      s.current_hub_name = sp.label;
    }
  }

  std::string err;
  if (!ow->open_from_vfs(s.vfs, manifest, fx, fz, stream_radius, &err)) {
    std::fprintf(stderr, "carview(fh1): world '%s' load failed: %s\n", manifest.world_name.c_str(), err.c_str());
    out_exit_code = 1;
    return false;
  }
  s.track_label = s.showroom_mode
                      ? ("Showroom: " + s.showroom_room)
                      : (rally_world_active_ ? "Horizon Rally (ColoradoDirt)"
                                             : (s.current_hub_name.empty() ? "Colorado" : s.current_hub_name));
  s.backend = std::move(ow);
  return true;
}

std::string Fh1SessionDirector::preferred_world_dir_stem(const GameSession& /*s*/) const {
  return rally_world_active_ ? "coloradodirt" : "colorado";
}

std::string Fh1SessionDirector::default_showroom_cam_seq(const GameSession& /*s*/, std::string_view room) const {
  const std::string rlo = lower_ascii(room);
  if (rlo == "uiworkshop") return "WorkshopCams.xml";
  if (rlo == "uipaintshop") return "HomeSpaceCams";
  return {};
}

std::vector<std::string> Fh1SessionDirector::discover_hot_swap_tracks(const GameSession& /*s*/) const {
  std::vector<std::string> out;
  for (const auto& sp : fh1_mod_.named_spawns()) out.push_back(sp.id);
  return out;
}

bool Fh1SessionDirector::reload_world_or_hub(GameSession& s, std::string_view target_name, uint32_t /*target_laps*/,
                                             bool& out_success) {
  out_success = false;
  if (is_showroom_world_name(target_name)) {
    auto ow = std::make_unique<world::OpenWorldBackend>();
    auto manifest = fh1_mod_.showroom_manifest(target_name);
    std::string err;
    if (!ow->open_from_vfs(s.vfs, manifest, 0.0, 0.0, 200.0, &err)) return true;
    s.showroom_mode = true;
    s.showroom_room = std::string(target_name);
    s.track_label = "Showroom: " + s.showroom_room;
    s.backend = std::move(ow);
    out_success = true;
    return true;
  }

  shift::WorldSpawn sp{};
  if (!match_fh1_named_spawn(fh1_mod_, target_name, sp)) return false;
  const bool want_rally = icontains_ascii(sp.id, "rally");
  if (!s.showroom_mode && s.backend && want_rally == rally_world_active_ && !s.sys.vehicles.empty()) {
    double gy = sp.y;
    (void)s.backend->collision().sample_height(sp.x, sp.z, gy);
    const double hrad = sp.heading_deg * (3.14159265358979323846 / 180.0);
    s.sys.vehicles[0]->reset(drive::Vec3{sp.x, gy + 0.2, sp.z}, hrad);
    s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
    s.current_hub_name = sp.label;
    s.track_label = sp.label;
    out_success = true;
    return true;
  }

  auto ow = std::make_unique<world::OpenWorldBackend>();
  auto manifest = want_rally ? fh1_mod_.rally_world_manifest() : fh1_mod_.default_world_manifest();
  manifest.default_spawn = {float(sp.x), float(sp.y), float(sp.z)};
  manifest.default_heading_rad = float(sp.heading_deg * (3.14159265358979323846 / 180.0));
  std::string err;
  if (!ow->open_from_vfs(s.vfs, manifest, sp.x, sp.z, 500.0, &err)) return true;
  rally_world_active_ = want_rally;
  s.showroom_mode = false;
  s.current_hub_name = sp.label;
  s.track_label = sp.label;
  s.backend = std::move(ow);
  out_success = true;
  return true;
}

void Fh1SessionDirector::on_gpu_ready(GameSession& s) {
  if (s.showroom_mode) return;
  const std::string stem = rally_world_active_ ? "coloradodirt" : "colorado";
  std::vector<uint8_t> day_dds, night_dds, day_lut, night_lut;
  if (s.vfs.read_file("media/tracks/" + stem + "/colorgradinglookup.dds", day_dds, nullptr)) {
    if (!world::parse_dds_3d_lut_rgba16(day_dds, day_lut)) day_lut.clear();
  }
  if (s.vfs.read_file("media/tracks/" + stem + "/colorgradinglookup_night.dds", night_dds, nullptr)) {
    if (!world::parse_dds_3d_lut_rgba16(night_dds, night_lut)) night_lut.clear();
  }
  if (!day_lut.empty() || !night_lut.empty()) {
    s.sys.gpu_host.set_disc_color_luts(day_lut, night_lut);
    std::printf("[FH1] disc-lut(%s): day=%d night=%d\n", stem.c_str(), day_lut.empty() ? 0 : 1,
                night_lut.empty() ? 0 : 1);
  }
}

void Fh1SessionDirector::on_ui_init_before_host(GameSession& s) {
  RetailUiVfsOptions opts{};
  opts.title_id = "fh1";
  opts.loading_images_prefix = "ui4/colorado/loadingimages_1280x720/";
  retail_ui_ = install_retail_ui_vfs(s.vfs, s.loc, opts);
}

void Fh1SessionDirector::load_colorado_navigation_and_traffic(GameSession& s) {
  nav_ready_ = false;
  std::vector<uint8_t> nav_bytes;
  const std::string stem = rally_world_active_ ? "coloradodirt" : "colorado";
  if (s.vfs.read_file("media/tracks/" + stem + "/" + stem + ".nav", nav_bytes, nullptr)) {
    std::string nerr;
    if (traffic::parse_nav(nav_bytes, nav_, &nerr)) {
      roads_.build(nav_);
      nav_ready_ = !nav_.ways.empty();
    }
  }
  if (!nav_ready_ || s.swappable_cars.empty()) return;

  traffic_asset_indices_.clear();
  traffic_asset_media_.clear();
  const std::string player_lo = lower_ascii(s.car_stats.media_name);
  for (const char* cand : kFh1TrafficMedia) {
    if (traffic_asset_indices_.size() >= 4u) break;
    const std::string lo = lower_ascii(cand);
    if (lo == player_lo || !s.vfs.exists("media/cars/" + lo + ".zip")) continue;
    LoadedCarStats tstats{};
    size_t tidx = s.player_asset_idx;
    std::string terr;
    if (!s.sys.gpu_host.load_and_upload_car(s.vfs, *s.catalog, cand, s.default_car, s.mat_profile, tstats, tidx,
                                            terr)) {
      continue;
    }
    if (tidx != s.player_asset_idx) {
      traffic_asset_indices_.push_back(tidx);
      traffic_asset_media_.push_back(tstats.media_name.empty() ? std::string(cand) : tstats.media_name);
    }
  }
  if (traffic_asset_indices_.empty()) return;

  traffic_host_->clear_models();
  traffic::TrafficConfig tcfg{};
  tcfg.max_loaded_models = std::max(4, int(traffic_asset_indices_.size()));
  for (size_t i = 0; i < traffic_asset_indices_.size(); ++i) {
    TrafficModelSlot slot{};
    const auto* cc = s.catalog ? s.catalog->find_car_by_media(traffic_asset_media_[i]) : nullptr;
    slot.car_id = (cc && cc->id > 0) ? cc->id : (800001 + int64_t(i));
    slot.scene_asset_idx = traffic_asset_indices_[i];
    slot.media_name = traffic_asset_media_[i];
    slot.params = build_vehicle_params_from_catalog_detailed(s.catalog.get(), s.vfs, slot.media_name, nullptr, nullptr,
                                                             s.sys.handling_policy.substep_hz, s.badge);
    if (slot.params.size.z <= 0.1 || slot.params.size.x <= 0.1) {
      slot.params = OpenWorldTrafficHost::default_sedan_params();
    }
    slot.oem_paints.assign(kColoradoTrafficPaints.begin(), kColoradoTrafficPaints.end());
    if (s.sys.gpu_host.car_wheel_geometry(slot.scene_asset_idx, slot.wheel_centres_body, slot.wheel_radius)) {
      slot.has_wheel_centres = true;
    }
    tcfg.models.push_back({slot.car_id, 0, false, false});
    traffic_host_->register_model(std::move(slot));
  }
  traffic_host_->configure(&roads_, &nav_, tcfg, {}, 2012u);
  if (!s.sys.vehicles.empty() && s.sys.ground) {
    const drive::Vec3 p0 = s.sys.vehicles[0]->position();
    const drive::Vec3 fwd0 = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
    traffic_host_->repopulate(p0, fwd0, *s.sys.ground, s.has_tod ? s.tod_clock.tod_sec : s.cfg->hour * 3600.0);
  }
}

void Fh1SessionDirector::on_world_and_grid_ready(GameSession& s) {
  if (!s.showroom_mode) load_colorado_navigation_and_traffic(s);
}

void Fh1SessionDirector::init_title_audio(GameSession& s, bool start_muted) {
  const drive::Vehicle* pv0 = s.sys.vehicles.empty() ? nullptr : s.sys.vehicles[0].get();
  configure_session_audio_adapter(audio_bridge_, s.sys.audio_host, &s.vfs, s.cfg->game_root_given, s.cfg->sound_dir,
                                  s.cfg->audio_tap_path, s.game_id, s.badge, s.car_stats.media_name, {}, pv0,
                                  s.cfg->headless, start_muted);
  if (!audio_bridge_.active() && !s.sys.vehicles.empty()) {
    bool handled = false;
    (void)load_engine_audio_for_car(s, s.car_stats.media_name, s.sys.vehicles[0]->params().redline_rpm, handled);
  }
}

bool Fh1SessionDirector::load_engine_audio_for_car(GameSession& s, std::string_view media_name, double redline_rpm,
                                                   bool& out_handled) {
  out_handled = true;
  const double idle_r = s.sys.vehicles.empty() ? 850.0 : s.sys.vehicles[0]->params().idle_rpm;
  return load_session_car_engine_audio(audio_bridge_, s.sys.audio_host, s.catalog.get(), media_name, idle_r,
                                       redline_rpm, {});
}

void Fh1SessionDirector::push_vehicle_audio(GameSession& s, const drive::Vehicle& v) {
  using Snap = audio::AudioSnapshotMode;
  const auto screen = s.sys.ui4_host.active_screen();
  const bool paused = s.sys.game_shell.is_open() || (s.pause_menu && s.pause_menu->is_open()) ||
                      (s.settings_menu && s.settings_menu->is_open()) || s.sys.photo_mode.active() ||
                      screen == MultiGameUiScreen::kPause || screen == MultiGameUiScreen::kControls ||
                      screen == MultiGameUiScreen::kMapOrSeason || screen == MultiGameUiScreen::kPostRace;
  if (!audio_bridge_.active()) {
    s.sys.audio_host.mixer().set_gameplay_paused(paused);
    return;
  }
  SessionAudioFrameMixParams p{};
  if (s.showroom_mode)
    p.snapshot_mode = Snap::kUiInterior;
  else if (paused)
    p.snapshot_mode = Snap::kPaused;
  else if (s.sys.rewind_buf.is_rewinding_or_preview())
    p.snapshot_mode = Snap::kRewind;
  else if (s.sys.race_flow.state() != RaceFlowState::kIdle)
    p.snapshot_mode = Snap::kRace;
  p.biome = resolve_fh1_audio_biome(p.snapshot_mode, v.position());
  p.time_of_day_hour = s.has_tod ? s.tod_clock.hour() : s.cfg->hour;
  p.radio_off = s.sys.audio_host.radio_off();
  p.host_muted = s.sys.audio_host.muted();
  apply_session_frame_audio_mix(audio_bridge_, s.live_audio_cfg, v, p);
}

void Fh1SessionDirector::on_audio_settings_changed(GameSession& /*s*/, const AudioConfig& cfg) {
  audio_bridge_.apply_audio_config(cfg);
}

void Fh1SessionDirector::shutdown_title_audio(GameSession& s) {
  shutdown_session_audio_adapter(audio_bridge_, s.sys.audio_host, s.badge, s.cfg->audit_out_path);
}

std::vector<ShellEventEntry> Fh1SessionDirector::build_initial_shell_events(const GameSession& /*s*/) const {
  std::vector<ShellEventEntry> out;
  uint32_t idx = 0;
  for (const auto& sp : fh1_mod_.named_spawns()) {
    ShellEventEntry e{};
    e.id = sp.id;
    e.title = sp.label;
    e.subtitle = "COLORADO FREE ROAM";
    e.world_or_hub = sp.id;
    e.laps = 0u;
    e.reward_cr = 10000u + idx * 2500u;
    e.reward_xp = 1200u;
    e.completed = false;
    out.push_back(std::move(e));
    ++idx;
  }
  return out;
}

std::string Fh1SessionDirector::build_career_status(const GameSession& s) const {
  return (rally_world_active_ ? "HORIZON RALLY" : "COLORADO") + std::string("  |  ") + s.active_car_label;
}

const traffic::Roads* Fh1SessionDirector::active_roads_for_surface() const {
  return nav_ready_ ? &roads_ : nullptr;
}

void Fh1SessionDirector::step_extra_vehicles(GameSession& s, float dt_sec) {
  if (!traffic_host_ || !nav_ready_ || s.showroom_mode || s.sys.vehicles.empty() || !s.sys.ground) return;
  std::vector<drive::Vehicle*> race_ai;
  for (size_t i = 1; i < s.sys.vehicles.size(); ++i) race_ai.push_back(s.sys.vehicles[i].get());
  const double tod_sec = s.has_tod ? s.tod_clock.tod_sec : s.cfg->hour * 3600.0;
  (void)traffic_host_->step(double(dt_sec), s.sim_elapsed_sec, *s.sys.vehicles[0], *s.sys.ground, race_ai, false,
                            tod_sec);
}

void Fh1SessionDirector::append_extra_poses(GameSession& s, bool /*is_cockpit*/, bool include_traffic,
                                            std::vector<GpuCarPose>& out) {
  if (!include_traffic || !traffic_host_ || !nav_ready_ || s.showroom_mode || s.sys.vehicles.empty()) return;
  const double tod_sec = s.has_tod ? s.tod_clock.tod_sec : s.cfg->hour * 3600.0;
  traffic_host_->append_gpu_poses(s.sys.vehicles[0]->position(), tod_sec, s.render_pose_alpha, out);
}

void Fh1SessionDirector::append_minimap_markers(const GameSession& /*s*/, std::vector<MinimapCarMarker>& out) const {
  if (!traffic_host_ || !nav_ready_) return;
  std::vector<OpenWorldMapMarker> markers;
  traffic_host_->collect_minimap_markers(markers);
  for (const auto& m : markers) {
    out.push_back(MinimapCarMarker{m.world_x, m.world_z, m.heading_rad,
                                   m.is_drivatar ? ui::rgba(255, 168, 36, 255) : ui::rgba(196, 204, 214, 230), false});
  }
}

void Fh1SessionDirector::refresh_menu_context(const GameSession& s, double anim_time_s) {
  menu_ctx_.title_id = "fh1";
  menu_ctx_.hub_name = s.current_hub_name.empty() ? "Colorado" : s.current_hub_name;
  menu_ctx_.car_name = s.active_car_label;
  menu_ctx_.credits = static_cast<int64_t>(s.sys.game_shell.credits());
  menu_ctx_.driver_level = int(s.sys.game_shell.driver_level());
  menu_ctx_.anim_time = anim_time_s;
  menu_ctx_.map_world_name = rally_world_active_ ? "ColoradoDirt" : "Colorado";
  menu_ctx_.nav_roads = nav_ready_ ? &roads_ : nullptr;
  menu_ctx_.vfs = &s.vfs;
  menu_ctx_.loc = &s.loc;
  menu_ctx_.lang = s.canonical_lang;
  if (!s.sys.vehicles.empty()) {
    const auto p = s.sys.vehicles[0]->position();
    menu_ctx_.map_player_x = float(p.x);
    menu_ctx_.map_player_z = float(p.z);
  }
}

TitleHudHooks Fh1SessionDirector::make_title_hud_hooks(GameSession& s, double anim_time_s) {
  refresh_menu_context(s, anim_time_s);
  return make_retail_hud_hooks(&menu_ctx_);
}

}  // namespace carview
