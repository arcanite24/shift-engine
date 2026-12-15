// Unified title-agnostic racing session host shared across all Shift Engine titles.
// Concrete per-title behavior is delegated polymorphically via ITitleSessionDirector.
#pragma once

#include "drive_cli.h"
#include "runtime/game_session_director.h"
#include "runtime/game_session_systems.h"
#include "runtime/perf_overlay_host.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/catalog/string_table_resolver.h"
#include "shift/vfs/vfs.h"
#include "telemetry_hud.h"
#include "world/material_profile.h"
#include "world/sky_lighting.h"
#include "world/smashables.h"
#include "world/tod.h"
#include "world/vfx.h"
#include "world/world_anim.h"
#include "world/world_backend.h"

namespace garage {
struct Car;
}  // namespace garage

namespace carview {

bool extract_garage_shell_upgrades(const garage::Car& gcar, CarFittedUpgrades& out);
void store_garage_shell_upgrades(const CarFittedUpgrades& fitted, int active_pi, std::string_view game_id,
                                 garage::Car& gcar);

enum class EnginePauseAction : uint8_t;
class EnginePauseMenu;
class EngineSettingsMenu;
struct EngineSettingsStepResult;
struct Fh1UiTextNode;
struct MultiGameParityFrame;
class OraclePadSource;
struct SessionSettingsTargets;

struct GameSession {
  const DriveConfig* cfg = nullptr;
  const shift::IGameModule* game_module = nullptr;
  std::string game_id;
  std::string badge;
  std::string default_car;
  std::string default_world;
  std::string mode_lo;
  shift::FormatFamilyKind format_family = shift::FormatFamilyKind::kForzaTech360;
  TitleSessionCaps caps{};
  std::unique_ptr<ITitleSessionDirector> title;

  std::filesystem::path game_root;
  std::filesystem::path base_state_root;
  std::filesystem::path media_dir;
  std::filesystem::path world_dir;
  std::string canonical_lang = "EN";
  shift::vfs::VirtualFileSystem vfs;
  std::unique_ptr<shift::catalog::IRacingCatalog> catalog;
  shift::catalog::StringTableResolver loc;
  std::unique_ptr<world::IWorldBackend> backend;
  world::MaterialProfile mat_profile{};

  // Sky / ToD / LUT / World VFX & Animation.
  world::TodSystem tod_system;
  world::RealTimeSkyAssets sky_assets;
  world::TodState tod_state{};
  world::TodClock tod_clock{};
  world::IblTodPreset tod_preset = world::IblTodPreset::kNoon;
  bool has_tod = false;
  std::unique_ptr<world::ISkyLightingModel> sky_model;
  world::SkyLightingSample sky_sample{};
  world::PostZoneBlender zone_blender{};
  world::ColorLutBlender lut_blender{};
  world::ColorLut16 track_lut = world::ColorLut16::identity();
  world::ColorLut16 target_post_lut = world::ColorLut16::identity();
  bool has_track_lut = false;
  bool has_tod_lut = false;
  bool have_uploaded_tod_lut = false;
  bool post_lut_blending = false;
  int last_lut_zone = -2;
  float last_lut_day = -1.0f;
  float last_lut_night = -1.0f;

  world::ParticleLibrary vfx_lib;
  world::ParticleSystem particle_sys;
  world::SkidMarkSystem skid_sys;
  world::SmashableWorld smash_world;
  bool smash_world_loaded = false;
  world::AnimatedWorldSystem anim_world;
  bool anim_world_loaded = false;
  bool spectator_atlas_ready = false;

  // Window / Frame / Render / Simulation state.
  SDL_Window* win = nullptr;
  bool sdl_initialized = false;
  bool loc_resolver_installed = false;
  uint32_t fb_w = 1280u;
  uint32_t fb_h = 720u;
  std::string gpu_label;
  std::string track_label;
  std::string current_hub_name;
  std::string showroom_room;
  bool showroom_mode = false;
  bool is_multiclass_mode = false;
  bool controls_return_to_shell = false;
  bool controls_return_to_pause = false;
  bool settings_return_to_pause = false;
  bool live_metric_units = true;
  AudioConfig live_audio_cfg{};
  bool engine_audio_loaded = false;

  LoadedCarStats car_stats{};
  size_t player_asset_idx = 0u;
  size_t total_cars = 1u;
  std::vector<size_t> car_asset_indices;
  std::vector<std::string> car_media_names;
  std::vector<std::string> swappable_cars;
  size_t current_car_swap_idx = 0u;
  std::vector<std::string> hot_swap_tracks;
  size_t hot_swap_track_idx = 0u;
  std::vector<bool> shell_art_loaded;
  size_t last_shell_atlas_count = 0u;
  std::vector<ui::HitZone> last_ui_hits;
  std::string active_car_label;
  bool has_livery_base_paint = false;
  std::array<float, 3> livery_base_paint{0.8f, 0.1f, 0.12f};
  double player_offroad_power = 1.0;
  double player_offroad_front_grip = 1.0;
  double player_offroad_rear_grip = 1.0;
  float player_offroad_intensity = 0.0f;
  uint8_t player_audio_surface = 0u;
  bool fast_travel_anywhere_cheat = true;
  uint64_t uploaded_world_gen = 0u;

  // VFX & telemetry runtime counters.
  TelemetryPage tel_page = TelemetryPage::kOff;
  ui::List ui_list;
  std::vector<world::SkidVertex> asphalt_skids;
  std::vector<world::SkidVertex> rut_skids;
  std::vector<world::SkidVertex> racing_line_verts;
  std::vector<CheckpointArchGpuPose> frame_checkpoints;
  std::vector<world::SkidVertex> gps_ribbon_tris;
  std::vector<world::ParticleSprite> alpha_sprites;
  std::vector<world::ParticleSprite> add_sprites;
  std::vector<world::DebrisVertex> debris_tris;
  std::vector<world::DebrisVertex> anim_debris;
  std::vector<world::SpectatorVertex> spec_verts;
  std::vector<std::array<float, 4>> spec_shadows;
  double vfx_time = 0.0;
  std::array<double, 8> prev_vfx_throttle{};
  std::array<int, 8> prev_vfx_gear{1, 1, 1, 1, 1, 1, 1, 1};
  std::array<float, 8> vfx_backfire_cd{};
  float player_wall_spark_cd = 0.0f;
  std::vector<world::SmashEvent> smash_events;
  std::string last_radio_label;
  double prev_player_rpm = 0.0;
  bool have_prev_player_rpm = false;
  double player_rpm_rate = 0.0;
  uint32_t prev_player_lap = 1u;
  double prev_player_lap_s = 0.0;
  double player_last_lap_s = 0.0;
  bool was_finished = false;
  bool finish_awarded = false;
  bool start_countdown_active = false;
  double start_countdown_timer = 0.0;
  double sim_elapsed_sec = 0.0;
  float render_pose_alpha = 1.0f;
  float last_tunnel_blend = 0.0f;

  GameSessionSystems sys;
  PerfOverlayState perf_overlay;
  std::unique_ptr<EnginePauseMenu> pause_menu;
  std::unique_ptr<EngineSettingsMenu> settings_menu;

  ~GameSession();

  SessionSettingsTargets make_settings_targets();
  void open_engine_pause_menu();
  void open_engine_settings_menu(bool return_to_pause);
  void apply_engine_settings_result(const EngineSettingsStepResult& r);
  void execute_engine_pause_action(EnginePauseAction act, bool& running);

  // Initialization (game_session_init.cpp)
  bool init_all(const DriveConfig& config, const shift::IGameModule& mod, int& out_exit_code);
  void init_localization();
  bool init_gpu_and_ui(int& out_exit_code);
  void init_shell_and_audio();
  void shutdown_runtime();

  // Localization helpers (game_session_init.cpp)
  std::string resolve_localized_text(std::string_view raw, std::string_view fallback) const;
  std::string resolve_car_label(std::string_view media_name) const;
  std::string resolve_make_label(int64_t make_id, std::string_view media_name) const;
  std::string resolve_track_label(std::string_view media_stem, std::string_view fallback) const;

  // World & Sky (game_session_world.cpp)
  void resolve_extracted_media_dirs();
  void init_sky_and_tod();
  void init_color_luts();
  bool upload_initial_world(int& out_exit_code);
  void init_world_vfx_and_anim();
  bool open_circuit_track(const world::WorldManifest& manifest, std::string_view track_name,
                          bool allow_collision_fallback, std::string& out_err);
  bool reload_circuit_track(const world::WorldManifest& manifest, std::string_view target_name, uint32_t target_laps,
                            bool allow_collision_fallback);
  bool reload_world_or_hub(std::string_view target_name, uint32_t target_laps);
  static bool build_fallback_circuit_mlp_from_collision(const world::IWorldBackend& wb, std::string_view stem,
                                                        race::MlpCircuitData& out_mlp);

  // Vehicles & Grid (game_session_vehicles.cpp)
  bool upload_initial_car_and_livery(int& out_exit_code);
  void discover_cars_and_build_grid();
  void init_surface_table_and_vehicles();
  void init_pillar4_subsystems();
  void rebuild_player_vehicle_preserving_pose();
  void apply_swapped_car_physics(bool apply_shell_upgrades);
  bool hot_swap_player_car(std::string_view media_name, bool apply_shell_upgrades, bool reload_engine_audio = true);
  bool load_engine_audio_for_car(std::string_view media_name, double redline_rpm);
  void sync_assists_to_runtime();
  std::vector<drive::Vehicle> snapshot_vehicles_vec() const;
  void restore_vehicles_vec(const std::vector<drive::Vehicle>& src);
  void reset_rewind_all();

  // Simulation & Audio Telemetry (game_session_sim.cpp)
  void update_field_fx(float dt_sec);
  void sync_post_rewind_state(bool final_transition, double& sim_accum, double cam_dt);
  void step_field(bool interactive_player, const drive::Input& player_in);
  audio::LiveAudioTelemetry build_live_audio_telemetry(bool handbrake_override) const;
  std::vector<MinimapCarMarker> build_minimap_markers() const;

  // Shell & UI ViewModel (game_session_shell.cpp)
  void populate_shell_catalog_and_events();
  bool ensure_shell_car_artwork(size_t idx);
  void ensure_shell_visible_artwork();
  shift::ui::UiViewModel build_ui_view_model(const std::string& career_line, const std::string& radio_line,
                                             double sim_time_s) const;
  void handle_shell_result(const ShellStepResult& sres);

  // Rendering, Post, VFX, Mirror, HUD (game_session_render.cpp)
  void flush_ui_atlas_patches();
  drive::Vehicle::Pose blended_vehicle_pose(size_t idx) const;
  void sync_frame_tod_and_tunnel(float dt_sec, bool snap_zones);
  std::vector<GpuCarPose> build_poses_with_fx(bool is_cockpit, float dt_sec = 1.0f / 60.0f);
  void sync_post_and_lut(const float vp[16], const CameraProjParams& cam_proj, bool is_cockpit, float dt_sec,
                         float sim_time_s);
  void push_frame_vfx(const std::array<float, 3>& cam_eye, float sim_time_s);
  HudModeOverlay build_mode_overlay(bool capture_clean_photo) const;
  void update_cockpit_gauge_overlay(bool is_cockpit);
  bool should_show_rearview_mirror(bool is_cockpit_cam) const;
  void update_rearview_mirror(uint32_t w, uint32_t h, bool want_mirror);
  void build_session_frame_hud(double anim_time_s, float dt_sec, const std::string& display_track_label,
                               const std::string& cam_name, bool hide_hud, bool is_cockpit, bool want_mirror,
                               const float* vp_opt, const std::array<float, 3>* eye_opt, ui::List& out_ui,
                               bool* out_title_hud_drawn = nullptr);
  void append_session_overlays(uint32_t rw, uint32_t rh, float elapsed_sec, double cpu_ms = -1.0);
  bool eval_cutscene_camera(float aspect, float dt_sec, float out_vp[16], std::array<float, 3>& out_eye,
                            CameraProjParams& out_proj, std::string& out_cam_name);

  // Interactive Input & Main Loops (game_session_input.cpp + game_session_loop.cpp)
  void dispatch_overlay_nav(ShellNavInput nav);
  void process_interactive_input(MultiGameControlActions& actions, bool& running, float dt_sec, uint32_t& photo_seq,
                                 bool& post_race_restart_key, OraclePadSource* oracle_pad = nullptr);
  void step_gamepad_rumble(double dt_sec, bool rumble_paused, const drive::Input& in);
  void stop_gamepad_rumble();
  int run_interactive_loop();
  int run_headless_loop();
};

// Unified entry point called from showroom_main.cpp for EVERY title (FH1, FH2, FM3, FM4, Demo Arcade).
int run_game_session(const DriveConfig& cfg, const shift::IGameModule& game_module);

}  // namespace carview
