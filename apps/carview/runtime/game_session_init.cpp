#include "audio/fmod_session_adapter.h"
#include "runtime/game_session.h"
#include "titles/shared/forzatech_side_thumbs.h"
#include "ui/ui4_director_host.h"

#include <algorithm>
#include <cstdio>

#include "cutscene_runtime.h"
#include "drive/rumble.h"
#include "engine_overlay_ui.h"
#include "render/render_depth.h"
#include "render/showroom_vfs_assets.h"
#include "rhi/rhi.h"
#include "runtime/asset_audit.h"
#include "runtime/peripheral_host.h"
#include "runtime/session_damage.h"
#include "runtime/session_settings_applier.h"
#include "runtime/vfs_hub_room_host.h"
#include "runtime/vfs_livery_assets.h"
#include "runtime/vfs_workshop_context.h"
#include "screens/engine_pause_menu.h"
#include "screens/engine_settings_menu.h"
#include "shift/core/string_utils.h"
#include "ui.h"
#include "ui4_chrome.h"

namespace carview {

namespace {

namespace fs = std::filesystem;
using shift::core::lower_ascii;

drive::RumbleConfig make_default_rumble_config() {
  drive::RumbleConfig cfg{};
  cfg.tire_traction_front.left = {{0.65, 1.15, 2.0}, {0.0, 0.20, 0.55}};
  cfg.tire_traction_front.right = {{0.65, 1.15, 2.0}, {0.0, 0.30, 0.70}};
  cfg.tire_traction_rear.left = {{0.65, 1.15, 2.0}, {0.0, 0.30, 0.65}};
  cfg.tire_traction_rear.right = {{0.65, 1.15, 2.0}, {0.0, 0.25, 0.60}};
  cfg.surface_bumpiness.left = {{0.08, 0.45, 1.2}, {0.0, 0.22, 0.55}};
  cfg.surface_bumpiness.right = {{0.08, 0.45, 1.2}, {0.0, 0.28, 0.65}};
  cfg.car_to_world_collision.left = {{20.0, 70.0, 350.0}, {0.15, 0.55, 1.0}};
  cfg.car_to_world_collision.right = {{20.0, 70.0, 350.0}, {0.10, 0.45, 0.90}};
  cfg.car_to_world_collision_time.left = {{20.0, 70.0, 350.0}, {0.08, 0.16, 0.30}};
  cfg.car_to_world_collision_time.right = {{20.0, 70.0, 350.0}, {0.06, 0.14, 0.25}};
  cfg.car_to_car_collision = cfg.car_to_world_collision;
  cfg.car_to_car_collision_time = cfg.car_to_world_collision_time;
  cfg.on_shift = {0.22, 0.14};
  cfg.on_backfire = {0.18, 0.12};
  cfg.loaded = true;
  return cfg;
}

bool load_rumble_config_from_vfs(const shift::vfs::VirtualFileSystem& vfs, drive::RumbleConfig& out) {
  std::vector<uint8_t> bytes;
  static constexpr const char* kLoosePaths[] = {
      "media/controllerrumble.xml",
      "media/ControllerRumble.xml",
      "media/physics/controllerrumble.xml",
      "media/physics/ControllerRumble.xml",
  };
  for (const char* path : kLoosePaths) {
    if (vfs.read_file(path, bytes, nullptr) && !bytes.empty()) {
      const std::string_view xml(reinterpret_cast<const char*>(bytes.data()), bytes.size());
      if (drive::parse_controller_rumble(xml, out, nullptr)) return true;
    }
  }
  static constexpr const char* kArchives[] = {"media/physics.zip", "media/config.zip", "media/media.zip"};
  static constexpr const char* kMembers[] = {"controllerrumble.xml", "ControllerRumble.xml"};
  for (const char* arch : kArchives) {
    for (const char* member : kMembers) {
      if (vfs.read_nested_member(arch, member, bytes, nullptr) && !bytes.empty()) {
        const std::string_view xml(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        if (drive::parse_controller_rumble(xml, out, nullptr)) return true;
      }
    }
  }
  return false;
}

void init_drive_camera_and_rumble(GameSession& s) {
  if (!s.caps.uses_third_party_procedural) {
    std::string cam_note;
    if (drive::load_drive_camera_from_vfs(s.vfs, s.sys.drive_cam.rig(), &cam_note)) {
      std::printf("[%s] drive-cam: %s\n", s.badge.c_str(), cam_note.c_str());
    }
  }
  s.sys.rumble = std::make_unique<drive::GamepadRumble>();
  drive::RumbleConfig rcfg{};
  if (!s.caps.uses_third_party_procedural && load_rumble_config_from_vfs(s.vfs, rcfg)) {
    s.sys.rumble->set_config(rcfg);
    std::printf("[%s] rumble: loaded ControllerRumble.xml from VFS\n", s.badge.c_str());
  } else {
    s.sys.rumble->set_config(make_default_rumble_config());
  }
}

void apply_initial_shadow_and_graphics(const DriveConfig& cfg, Renderer::Options& ropts) {
  ropts.graphics = cfg.cli_graphics;
#ifndef __ANDROID__
  if (!cfg.cli_scale_explicit && ropts.graphics.render_height == 0u) ropts.graphics.scale = 0;
  if (!cfg.cli_ssao_explicit && cfg.graphics_preset != "retail_360") ropts.graphics.ssao = modern::SsaoQuality::kHigh;
  if (!cfg.cli_sscs_explicit && cfg.graphics_preset != "retail_360") {
    ropts.graphics.contact_shadows = modern::ContactShadows::kHigh;
  }
  if (!cfg.cli_aa_explicit) ropts.graphics.aa = modern::AaMode::kFxaaWorld;
#endif
  const std::string sh_lo = lower_ascii(cfg.shadows_flag);
  if (sh_lo == "low") {
    ropts.shadow.size = 1024;
    ropts.shadow.cascades = 2;
    ropts.shadow.taps = 1;
#ifdef __ANDROID__
    ropts.shadow.radius = 28.0f;
#else
    ropts.shadow.radius = 40.0f;
#endif
  } else if (sh_lo == "medium") {
    ropts.shadow.size = 1536;
    ropts.shadow.cascades = 2;
    ropts.shadow.taps = 2;
    ropts.shadow.radius = 45.0f;
  } else if (sh_lo != "off") {
    ropts.shadow.size = 2048;
    ropts.shadow.cascades = 3;
    ropts.shadow.taps = 4;
    ropts.shadow.radius = 40.0f;
  }
}

}  // namespace

GameSessionSystems::GameSessionSystems() = default;
GameSessionSystems::~GameSessionSystems() = default;

void ITitleSessionDirector::init_title_audio(GameSession& s, bool start_muted) {
  if (!s.sys.fmod_audio) s.sys.fmod_audio = std::make_unique<FmodSessionAdapter>();
  const drive::Vehicle* pv0 = s.sys.vehicles.empty() ? nullptr : s.sys.vehicles[0].get();
  configure_session_audio_adapter(*s.sys.fmod_audio, s.sys.audio_host, &s.vfs, s.cfg->game_root_given, s.cfg->sound_dir,
                                  s.cfg->audio_tap_path, s.game_id, s.badge, s.car_stats.media_name, {}, pv0,
                                  s.cfg->headless, start_muted);
}

bool ITitleSessionDirector::load_engine_audio_for_car(GameSession& s, std::string_view media_name, double redline_rpm,
                                                      bool& out_handled) {
  if (!s.sys.fmod_audio || !s.sys.fmod_audio->active()) {
    out_handled = false;
    return false;
  }
  out_handled = true;
  const double idle_r = s.sys.vehicles.empty() ? 850.0 : s.sys.vehicles[0]->params().idle_rpm;
  return load_session_car_engine_audio(*s.sys.fmod_audio, s.sys.audio_host, s.catalog.get(), media_name, idle_r,
                                       redline_rpm, {});
}

void ITitleSessionDirector::push_vehicle_audio(GameSession& s, const drive::Vehicle& v) {
  if (!s.sys.fmod_audio || !s.sys.fmod_audio->active()) return;
  SessionAudioFrameMixParams p{};
  const auto screen = s.sys.ui4_host.active_screen();
  const bool paused = s.sys.game_shell.is_open() || (s.pause_menu && s.pause_menu->is_open()) ||
                      (s.settings_menu && s.settings_menu->is_open()) || s.sys.photo_mode.active() ||
                      screen == MultiGameUiScreen::kPause || screen == MultiGameUiScreen::kPostRace;
  if (paused) {
    p.snapshot_mode = audio::AudioSnapshotMode::kPaused;
  } else if (s.sys.rewind_buf.is_rewinding_or_preview()) {
    p.snapshot_mode = audio::AudioSnapshotMode::kRewind;
    p.rewind_mode = (s.sys.rewind_buf.rewind_flow_state() == RewindFlowState::kPausedPreview) ? 2 : 1;
    p.rewind_step_seq = s.sys.rewind_buf.rewind_step_seq();
  } else if (s.sys.race_flow.state() != RaceFlowState::kIdle) {
    p.snapshot_mode = audio::AudioSnapshotMode::kRace;
  }
  p.time_of_day_hour = s.has_tod ? s.tod_clock.hour() : s.cfg->hour;
  p.radio_off = s.sys.audio_host.radio_off();
  p.host_muted = s.sys.audio_host.muted();
  apply_session_frame_audio_mix(*s.sys.fmod_audio, s.live_audio_cfg, v, p);
}

void ITitleSessionDirector::shutdown_title_audio(GameSession& s) {
  if (s.sys.fmod_audio) {
    shutdown_session_audio_adapter(*s.sys.fmod_audio, s.sys.audio_host, s.badge, s.cfg->audit_out_path);
    s.sys.fmod_audio.reset();
  }
}

GameSession::~GameSession() {
  shutdown_runtime();
}

void GameSession::shutdown_runtime() {
  ui4_side_thumb_cache().shutdown();
  if (loc_resolver_installed) {
    carview::ui4::set_make_name_resolver({});
    loc_resolver_installed = false;
  }
  world::AnimatedWorldSystem::clear_last_ground(nullptr);
  if (win) {
    SDL_DestroyWindow(win);
    win = nullptr;
  }
  if (sdl_initialized) {
    SDL_Quit();
    sdl_initialized = false;
  }
}

void GameSession::init_localization() {
  const std::string req_lang = cfg->language.empty() ? std::string("EN") : cfg->language;
  canonical_lang = shift::catalog::StringTableResolver::canonical_locale_code(req_lang);
  if (caps.uses_third_party_procedural) return;
  (void)loc.load_from_vfs(vfs, req_lang);
  if (catalog) {
    for (const auto& m : catalog->makes()) loc.register_make(m.manufacturer_code, m.display_name, m.icon_path);
  }
  carview::ui4::set_make_name_resolver(
      [this](std::string_view code) { return loc.lookup_make_name(code).value_or(std::string{}); });
  loc_resolver_installed = true;
  std::printf("[%s] locale: requested=%s canonical=%s tables=%zu entries=%zu\n", badge.c_str(), req_lang.c_str(),
              canonical_lang.c_str(), loc.table_count(), loc.entry_count());
  ui::set_text_lookup([this](const std::string& ref) -> std::string {
    if (auto resolved = loc.resolve(ref)) return *resolved;
    return ref;
  });
}

std::string GameSession::resolve_localized_text(std::string_view raw, std::string_view fallback) const {
  if (auto resolved = loc.resolve(raw)) return *resolved;
  if (!raw.empty() && !shift::catalog::StringTableResolver::is_unresolved_key(raw)) return std::string(raw);
  return std::string(fallback);
}

std::string GameSession::resolve_car_label(std::string_view media_name) const {
  std::string lookup(media_name);
  if (lower_ascii(lookup).ends_with("_slod") && lookup.size() > 5u) lookup.resize(lookup.size() - 5u);
  if (catalog) {
    if (const auto* c = catalog->find_car_by_media(lookup)) {
      const auto* mk = catalog->find_make(c->make_id);
      return loc.resolve_car_name(c->display_name, c->media_name, mk ? mk->display_name : std::string_view{});
    }
  }
  return loc.resolve_car_name({}, lookup, {});
}

std::string GameSession::resolve_make_label(int64_t make_id, std::string_view media_name) const {
  std::string raw_make;
  if (catalog) {
    if (const auto* mk = catalog->find_make(make_id)) raw_make = mk->display_name;
  }
  return loc.resolve_make_name(raw_make, media_name);
}

std::string GameSession::resolve_track_label(std::string_view media_stem, std::string_view fallback) const {
  if (catalog && loc.table_count() > 0) {
    const std::string slo = lower_ascii(media_stem);
    for (const auto& t : catalog->tracks()) {
      if (lower_ascii(t.media_name) == slo || lower_ascii(t.short_name) == slo) {
        return loc.resolve_track_or_event_name(t.display_name, fallback);
      }
    }
  }
  if (auto resolved = loc.resolve(media_stem)) return *resolved;
  return std::string(fallback);
}

bool GameSession::init_gpu_and_ui(int& out_exit_code) {
  reset_multi_game_asset_audit(game_id);
  fb_w = std::clamp(cfg->width, 320u, 3840u);
  fb_h = std::clamp(cfg->height, 180u, 2160u);

  if (!cfg->headless) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK | SDL_INIT_AUDIO)) {
      std::fprintf(stderr, "carview(%s): SDL_Init failed: %s\n", game_id.c_str(), SDL_GetError());
      out_exit_code = 1;
      return false;
    }
    sdl_initialized = true;
    Renderer::preload_sdl_vulkan_library();
    const std::string title = "Shift Engine [" + badge + "] — " + track_label;
    win =
        SDL_CreateWindow(title.c_str(), int(fb_w), int(fb_h),
                         SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
    if (!win) {
      std::fprintf(stderr, "carview(%s): SDL_CreateWindow failed: %s\n", game_id.c_str(), SDL_GetError());
      out_exit_code = 1;
      return false;
    }
    SDL_PumpEvents();
  }

  Renderer::Options ropts{};
  ropts.window = win;
  ropts.validation = cfg->validation;
  ropts.msaa = std::clamp(cfg->msaa, 1u, 4u);
  ropts.anisotropy = cfg->cli_aniso_explicit ? cfg->cli_graphics.anisotropy : 4.0f;
  configure_multi_game_depth_options(ropts.reverse_z, ropts.backface_cull);
  ropts.post.enabled = cfg->post_on;
  ropts.post.bloom = (cfg->bloom_flag != 0);
  ropts.post.exposure = (cfg->exposure_given > 0.0) ? float(cfg->exposure_given) : 0.36f;
  apply_initial_shadow_and_graphics(*cfg, ropts);
  shift::rhi::BackendKind parsed_backend = shift::rhi::BackendKind::Auto;
  if (shift::rhi::try_parse_backend_kind(cfg->graphics_backend, parsed_backend)) {
    ropts.requested_backend = parsed_backend;
  }
  std::string err;
  if (!sys.renderer.init(ropts, err)) {
    std::fprintf(stderr, "carview(%s): GPU Renderer init failed: %s\n", game_id.c_str(), err.c_str());
    out_exit_code = 1;
    return false;
  }
  if (cfg->display_brightness_explicit) {
    sys.renderer.set_display_brightness_offset(Renderer::brightness_offset_for(cfg->display_brightness));
  }
  overlay_ui::set_active_game(game_id);
  perf_overlay.init(cfg->cli_perf_overlay, sys.renderer, win);
  pause_menu = std::make_unique<EnginePauseMenu>();
  settings_menu = std::make_unique<EngineSettingsMenu>();
  live_metric_units = cfg->metric_units;
  live_audio_cfg = cfg->audio_cfg;

  ui::set_gpu_atlas_mode(true);
  ui::atlas_reset();
  ui4_director_host().set_active_renderer(&sys.renderer);
  ui4_director_host().init_from_vfs(vfs, game_id);
  const size_t loaded_vfonts = load_disc_vfonts_from_vfs(vfs, game_id);
  std::fprintf(stderr, "[%s] vfonts: loaded=%zu vector_fonts=%d\n", badge.c_str(), loaded_vfonts,
               ui::vector_fonts_loaded() ? 1 : 0);

  init_color_luts();
  const auto& active_gfx = sys.renderer.graphics_settings();
  std::printf("[%s] gpu: %s (%ux MSAA, backend=%s, csm=%ux%u, post=%d ssao=%s bloom=%d lut=%d, sscs=%s, aa=%s)\n",
              badge.c_str(), sys.renderer.device_name().c_str(), sys.renderer.samples(),
              sys.renderer.active_backend_label().c_str(), ropts.shadow.size, ropts.shadow.cascades,
              sys.renderer.post() ? 1 : 0, ssao_quality_label(active_gfx.ssao), ropts.post.bloom ? 1 : 0,
              (has_tod_lut || has_track_lut) ? 1 : 0, modern::contact_shadows_name(active_gfx.contact_shadows),
              aa_mode_label(active_gfx.aa));
  gpu_label = sys.renderer.device_name();

  if (!sys.gpu_host.init(err) || !sys.gpu_host.upload_sky_dome(sky_sample, err)) {
    std::fprintf(stderr, "carview(%s): SceneHost init failed: %s\n", game_id.c_str(), err.c_str());
    out_exit_code = 1;
    return false;
  }
  if (auto* sr = sys.gpu_host.showroom()) {
    sr->set_low_memory_mode(cfg->low_preset);
    sr->set_texture_cap(cfg->cli_graphics.texture_cap);
  }
  if (!caps.uses_third_party_procedural && sys.gpu_host.showroom()) {
    std::string cl_err;
    if (!upload_carlights_from_vfs(*sys.gpu_host.showroom(), vfs, cl_err) && !cl_err.empty()) {
      std::fprintf(stderr, "[%s] carlights warning: %s\n", badge.c_str(), cl_err.c_str());
    }
  }
  init_drive_camera_and_rumble(*this);
  if (showroom_mode) {
    const std::string room_lo = lower_ascii(showroom_room);
    if (room_lo == "uiautoshow" || room_lo == "uiworkshop" || room_lo == "uipaintshop" || room_lo == "uiwhite" ||
        room_lo == "uilivery" || room_lo == "uiupgrades") {
      sys.gpu_host.set_showroom_interior(true);
    }
  }
  if (sys.renderer.post() && ((has_tod && has_tod_lut) || (!has_tod && has_track_lut))) {
    sys.gpu_host.set_external_post_lut_active(true);
  }
  if (has_tod) sys.gpu_host.set_moon_phase(tod_clock.moon_phase());
  title->on_gpu_ready(*this);
  (void)sys.gpu_host.upload_environment_cubemap(vfs, backend->manifest().cubemap_vpath, sky_sample, err);
  const world::RealTimeSkyAssets* active_sky =
      tod_system.sky_assets.loaded() ? &tod_system.sky_assets : (sky_assets.loaded() ? &sky_assets : nullptr);
  if (active_sky) (void)sys.gpu_host.upload_sky_assets(active_sky, err);
  return true;
}

void GameSession::init_shell_and_audio() {
  populate_shell_catalog_and_events();
  const bool start_muted = !cfg->sound;
  if (sys.audio_host.init(vfs, game_id, start_muted, cfg->headless, nullptr)) {
    title->init_title_audio(*this, start_muted);
    if (!engine_audio_loaded && !sys.vehicles.empty()) {
      (void)load_engine_audio_for_car(car_stats.media_name, sys.vehicles[0]->params().redline_rpm);
    }
    std::printf("[%s] audio-live: dev=%d tracks=%zu muted=%d xma=%d now=%s\n", badge.c_str(),
                sys.audio_host.device_active() ? 1 : 0, sys.audio_host.discovered_track_count(),
                sys.audio_host.muted() ? 1 : 0, sys.audio_host.using_real_xma_engine() ? 1 : 0,
                sys.audio_host.now_playing_label().c_str());
  }
  const DriveCameraMode init_cam_mode = parse_camera_mode_arg(cfg->view);
  sys.cam_rig.set_mode(init_cam_mode);
  sys.drive_cam.set_mode(init_cam_mode);
  if (!sys.vehicles.empty()) {
    sys.cam_rig.reset_smoothing(*sys.vehicles[0]);
    sys.drive_cam.reset();
    sys.drive_cam_stepped = false;
  }
  sys.damage_host = std::make_unique<SessionDamageHost>();
  sys.damage_host->resize(sys.vehicles.size(), sys.assists_cfg.damage_mode);
  sys.peripherals = std::make_unique<PeripheralHost>();
  if (!cfg->headless) {
    const bool want_hdr = (sys.renderer.hdr_active() != modern::HdrMode::kOff) || cfg->cli_graphics.hdr;
    sys.peripherals->init(win, base_state_root, want_hdr);
  }
  sys.cutscene_rt = std::make_unique<CutsceneRuntime>();
  if (!caps.uses_third_party_procedural && !default_world.empty()) {
    (void)sys.cutscene_rt->ensure_loaded_from_vfs(vfs, default_world);
  }
  sys.workshop_ctx = std::make_unique<VfsWorkshopContext>();
  sys.hub_room_host = std::make_unique<VfsHubRoomHost>();
  sys.livery_assets = std::make_unique<VfsLiveryAssets>();
}

bool GameSession::init_all(const DriveConfig& config, const shift::IGameModule& mod, int& out_exit_code) {
  cfg = &config;
  game_module = &mod;
  const shift::GameDescriptor& desc = mod.descriptor();
  game_id = desc.id;
  format_family = desc.format_family;
  badge = desc.short_name.empty() ? game_id : desc.short_name;
  default_car = mod.default_car_media_name();
  default_world = mod.default_world_name();
  mode_lo = lower_ascii(cfg->game_mode);
  current_hub_name = cfg->hub_name;
  game_root = cfg->game_root_given;
  base_state_root = cfg->resolved_state_paths.root.has_parent_path()
                        ? cfg->resolved_state_paths.root.parent_path().parent_path()
                        : cfg->resolved_state_paths.root;
  mat_profile = world::material_profile_for_game(game_id);
  sys.handling_policy = drive::handling_policy_for_game(game_id);
  if (cfg->sim_steering) sys.handling_policy.simulation_steering = true;

  caps = title->caps();
  if (!title->mount_and_open_catalog(*this, out_exit_code)) return false;
  std::printf("[%s] catalog: profile=%s tables=%zu cars=%zu tracks=%zu events=%zu\n", badge.c_str(),
              catalog->schema_info().detected_profile.c_str(), catalog->schema_info().table_count,
              catalog->cars().size(), catalog->tracks().size(), catalog->events().size());

  init_localization();

  std::string requested_world;
  if (!cfg->world_dir.empty()) {
    requested_world = cfg->world_dir.filename().string();
    if (requested_world.empty()) requested_world = cfg->world_dir.string();
  }
  showroom_mode =
      cfg->showroom || cfg->autovista || (!requested_world.empty() && is_showroom_world_name(requested_world));
  showroom_room = cfg->showroom_room;
  if (showroom_room.empty() && !requested_world.empty() && is_showroom_world_name(requested_world)) {
    showroom_room = requested_world;
  }
  if (showroom_room.empty()) {
    showroom_room = caps.default_showroom_room.empty() ? default_world : caps.default_showroom_room;
  }

  if (!title->open_world_backend(*this, out_exit_code)) return false;
  std::printf("[%s] world: %s\n", badge.c_str(), backend->summary().c_str());

  resolve_extracted_media_dirs();
  init_sky_and_tod();
  if (!init_gpu_and_ui(out_exit_code)) return false;
  if (!upload_initial_world(out_exit_code)) return false;
  if (!upload_initial_car_and_livery(out_exit_code)) return false;

  discover_cars_and_build_grid();
  init_surface_table_and_vehicles();
  init_world_vfx_and_anim();
  title->on_world_and_grid_ready(*this);
  update_field_fx(0.0f);
  init_pillar4_subsystems();
  init_shell_and_audio();
  if (settings_menu) {
    const bool has_explicit_units = std::any_of(cfg->args.begin(), cfg->args.end(), [](const std::string& a) {
      return a == "--units" || a.rfind("--units=", 0) == 0;
    });
    const bool title_metric_units = live_metric_units;
    std::vector<std::string> hydrate_tokens = cfg->args;
#ifdef __ANDROID__
    if (!cfg->cli_preset_explicit && !cfg->preset_name.empty()) {
      hydrate_tokens.insert(hydrate_tokens.begin(), {"--preset", cfg->preset_name});
    }
#endif
    hydrate_session_settings(settings_menu->page(), hydrate_tokens, make_settings_targets());
    if (!has_explicit_units) {
      live_metric_units = title_metric_units;
    }
  }
  return true;
}

}  // namespace carview
