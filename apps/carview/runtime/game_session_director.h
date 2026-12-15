// Polymorphic per-title session director interface for the unified GameSession runtime.
// Keeps apps/carview/runtime/ 100% title-agnostic (Q015-clean) while each title
// under apps/carview/titles/<title>/ supplies its own modes, career, HUD hooks, and world setup.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "render/driving_line_overlay.h"
#include "runtime/session_hud.h"
#include "runtime/session_post.h"
#include "shift/game_module.h"

union SDL_Event;

namespace audio {
struct LiveAudioTelemetry;
}
namespace drive {
struct CarContactEvent;
struct Input;
class Vehicle;
}  // namespace drive
namespace traffic {
class GpsNavigator;
class Roads;
}
namespace shift::ui {
struct UiViewModel;
}
namespace ui {
struct HitZone;
class List;
}  // namespace ui
namespace world {
struct ParticleSprite;
}  // namespace world

namespace carview {

struct AudioConfig;
struct CheckpointArchGpuPose;
struct DriveApp;
struct GameSession;
struct GpuCarPose;
struct MinimapCarMarker;
struct MultiGameControlActions;
struct MultiGameHeadlessParityCallbacks;
struct RewindAuxSnapshot;
struct ShellEventEntry;
struct ShellStepResult;

struct TitleSessionCaps {
  std::string badge;
  uint32_t hud_accent_rgba = 0;
  std::string default_showroom_room;
  std::string tod_vfs_dir;
  bool uses_third_party_procedural = false;
  bool supports_tuning = false;
  bool suppress_showroom_dev_hud = false;
  bool use_horizon_surface_table = false;
  bool load_disc_surface_xml = false;
  bool load_world_smashables = false;
  bool load_world_tod = false;
  bool has_realtimesky = false;
  bool allow_open_world_hubs = false;
  bool always_shape_simulation_steering = false;
  bool use_ibl_preset_for_dusk_lights = false;
  size_t max_distinct_rivals = 7u;
};

class ITitleSessionDirector {
 public:
  virtual ~ITitleSessionDirector() = default;

  virtual TitleSessionCaps caps() const = 0;

  // Optional standalone runner for titles that still own a legacy DriveApp loop (e.g. FH1).
  virtual bool try_run_standalone(DriveApp&, const shift::IGameModule&, int&) { return false; }

  // Stage 1-2: Mount content, open IRacingCatalog, open IWorldBackend.
  virtual bool mount_and_open_catalog(GameSession& s, int& out_exit_code) = 0;
  virtual bool open_world_backend(GameSession& s, int& out_exit_code) = 0;

  virtual std::string preferred_world_dir_stem(const GameSession&) const { return {}; }
  virtual std::string default_showroom_cam_seq(const GameSession&, std::string_view) const { return {}; }
  virtual bool wants_hour_to_ibl_preset_fallback() const { return false; }
  virtual std::string override_initial_car_media(const GameSession&, std::string_view) const { return {}; }
  virtual bool discover_swappable_cars(const GameSession&, std::vector<std::string>&) const { return false; }
  virtual std::vector<std::string> discover_hot_swap_tracks(const GameSession&) const { return {}; }
  virtual int adjust_effective_ai_count(const GameSession&, int cur, bool, std::string_view) const { return cur; }

  // Stage 3-5: GPU, UI, Base Vehicle, World/Grid, Audio, and Shell hooks.
  virtual void on_gpu_ready(GameSession&) {}
  virtual void on_ui_init_before_host(GameSession&) {}
  virtual void on_base_vehicle_params_ready(GameSession&) {}
  virtual void on_world_and_grid_ready(GameSession&) {}
  virtual void init_title_audio(GameSession& s, bool start_muted);
  virtual bool load_engine_audio_for_car(GameSession& s, std::string_view media_name, double redline_rpm,
                                         bool& out_handled);
  virtual void push_vehicle_audio(GameSession& s, const drive::Vehicle& v);
  virtual void on_audio_settings_changed(GameSession&, const AudioConfig&) {}
  virtual void shutdown_title_audio(GameSession& s);
  virtual void get_initial_shell_progression(const GameSession&, uint64_t&, uint32_t&, uint64_t&) const {}
  virtual bool is_car_owned_in_garage(int64_t) const { return false; }
  virtual std::vector<ShellEventEntry> build_initial_shell_events(const GameSession& s) const;
  virtual std::string initial_race_flow_title(const GameSession&) const { return {}; }
  virtual void on_shell_ready(GameSession&) {}
  virtual void ensure_title_shell_artwork(GameSession&) {}

  // World/hub reload and car swap hooks.
  virtual bool reload_world_or_hub(GameSession&, std::string_view, uint32_t, bool& out_success) {
    out_success = false;
    return false;
  }
  virtual void on_after_car_swap(GameSession&, std::string_view) {}

  // Rewind sidecar & assists hooks.
  virtual RewindAuxSnapshot build_rewind_aux(const GameSession&) const;
  virtual void record_rewind_sidecar(GameSession&, double) {}
  virtual void capture_pre_rewind_sidecar(GameSession&, double) {}
  virtual void restore_rewind_sidecar_at(GameSession&, double, bool) {}
  virtual void restore_pre_rewind_sidecar(GameSession&) {}
  virtual void reset_rewind_sidecar(GameSession&) {}
  virtual void sync_assists(GameSession&) {}
  virtual const traffic::Roads* active_roads_for_surface() const { return nullptr; }
  virtual void get_extra_contact_rival(drive::Vehicle*& out_veh, std::array<float, 3>& out_extents,
                                       void*& out_dmg_mods) {
    out_veh = nullptr;
    out_extents = {};
    out_dmg_mods = nullptr;
  }
  virtual void on_tod_hour_changed(double) {}
  virtual bool pause_sim_on_map_overlay() const { return false; }

  // Simulation, Autovista, and interactive flow hooks.
  virtual bool apply_parking_brake() const { return false; }
  virtual bool is_driving_input_blocked(const GameSession&) const { return false; }
  virtual bool override_player_drive_input(GameSession&, const drive::Input&, drive::Input&) { return false; }
  virtual bool is_autovista_active(const GameSession&) const { return false; }
  virtual void step_autovista(GameSession&, float, int, int) {}
  virtual void pre_step_field(GameSession&, float) {}
  virtual void step_extra_vehicles(GameSession&, float) {}
  virtual void post_step_field(GameSession&, bool, const drive::Input&, float,
                               const std::vector<drive::CarContactEvent>&) {}
  virtual void on_post_race_award(GameSession&, uint32_t, uint32_t, uint64_t, uint64_t, uint32_t, bool) {}
  virtual void on_shell_credits_mutated(GameSession&, const ShellStepResult&) {}

  // Interactive events, actions, overlay nav, pointer hits, and boot flow.
  virtual void begin_interactive_frame(GameSession&) {}
  virtual void on_sdl_event(GameSession&, const SDL_Event&, bool, int, int, bool&, bool& out_consumed) {
    out_consumed = false;
  }
  virtual void on_interactive_actions(GameSession&, const MultiGameControlActions&, bool, float) {}
  virtual bool on_toggle_pause_from_hud(GameSession&) { return false; }
  virtual void on_toggle_map_opened(GameSession&) {}
  virtual void on_photo_captured(GameSession& /*s*/, const std::string& /*png_path*/) {}
  virtual void on_overlay_nav(GameSession&, int, int, bool& out_handled) { out_handled = false; }
  virtual void handle_title_pointer(GameSession&, float, float, int, int, bool, bool, const std::vector<ui::HitZone>&,
                                    bool& out_handled) {
    out_handled = false;
  }
  virtual void try_handle_restart_race(GameSession&, bool& out_handled) { out_handled = false; }
  virtual void update_radio_hud(GameSession&, std::string_view, bool, float) {}
  virtual bool step_and_render_blocking_flow(GameSession&, float, uint32_t, uint32_t, ui::List&) { return false; }

  // Shell, Audio telemetry, Post calibration, Camera, Poses, VFX, and HUD hooks.
  virtual void handle_shell_result(GameSession&, const ShellStepResult&) {}
  virtual void augment_audio_telemetry(const GameSession&, audio::LiveAudioTelemetry&) const {}
  virtual PostCalibrationFn post_calibration_fn(const GameSession&) const { return {}; }
  virtual void calibrate_tod_state(world::TodState&) const {}
  virtual std::string build_career_status(const GameSession&) const { return {}; }
  virtual std::string active_hub_name(const GameSession&) const { return {}; }
  virtual void get_ui_progression(const GameSession&, int64_t&, int64_t&, int&) const {}
  virtual void augment_ui_view_model(const GameSession&, shift::ui::UiViewModel&, double) const {}
  virtual bool render_title_shell_screen(GameSession&, double, uint32_t, uint32_t, ui::List&) { return false; }
  virtual void append_minimap_markers(const GameSession&, std::vector<MinimapCarMarker>&) const {}
  virtual void append_extra_poses(GameSession&, bool, bool, std::vector<GpuCarPose>&) {}
  DrivingLineOverlay& driving_line_overlay() { return driving_line_overlay_; }
  virtual const traffic::GpsNavigator* driving_line_gps() const { return nullptr; }
  virtual bool use_vertex_color_driving_line() const { return false; }
  virtual void push_title_vfx(GameSession&, const std::array<float, 3>&, float, std::vector<world::ParticleSprite>&,
                              std::vector<world::ParticleSprite>&, std::vector<CheckpointArchGpuPose>&) {}
  virtual void populate_mode_overlay(const GameSession&, bool, HudModeOverlay&) const {}
  virtual void augment_mode_overlay_hud(const GameSession&, const float[16], const std::array<float, 3>&, bool,
                                        HudModeOverlay&) const {}
  virtual TitleHudHooks make_title_hud_hooks(GameSession&, double) { return {}; }
  virtual bool render_title_hud_override(GameSession&, double, uint32_t, uint32_t, const float[16], ui::List&) {
    return false;
  }
  virtual void render_post_hud_overlays(GameSession&, double, uint32_t, uint32_t, ui::List&) {}
  virtual bool eval_title_camera(const GameSession&, uint32_t, uint32_t, float[16], std::array<float, 3>&, float&,
                                 float&, std::string&) const {
    return false;
  }

  // Persistence & Headless Parity hooks.
  virtual void save_session(GameSession&) {}
  virtual void export_profile(const GameSession&, const std::filesystem::path&, double, double) {}
  virtual void attach_parity_hooks(GameSession&, MultiGameHeadlessParityCallbacks&) {}

 private:
  DrivingLineOverlay driving_line_overlay_;
};

// Implemented in apps/carview/titles/shared/title_director_registry.cpp (the sole game_id dispatch).
std::unique_ptr<ITitleSessionDirector> create_title_session_director(std::string_view game_id,
                                                                     shift::FormatFamilyKind format_family);

}  // namespace carview
