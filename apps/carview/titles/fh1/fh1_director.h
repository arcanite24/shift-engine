// FH1 session director: runs Forza Horizon 1 (Colorado, TU4, Horizon Rally, and Showrooms)
// through the unified GameSession runtime with zero standalone DriveWorldHost loop.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "audio/fmod_session_adapter.h"
#include "games/fh1/fh1_module.h"
#include "runtime/game_session_director.h"
#include "traffic/nav.h"
#include "traffic/roads.h"
#include "ui/ui4_retail_types.h"

namespace carview {

class OpenWorldTrafficHost;

class Fh1SessionDirector final : public ITitleSessionDirector {
 public:
  Fh1SessionDirector();
  ~Fh1SessionDirector() override;

  TitleSessionCaps caps() const override;
  bool mount_and_open_catalog(GameSession& s, int& out_exit_code) override;
  bool open_world_backend(GameSession& s, int& out_exit_code) override;

  std::string preferred_world_dir_stem(const GameSession& s) const override;
  std::string default_showroom_cam_seq(const GameSession& s, std::string_view room) const override;
  std::vector<std::string> discover_hot_swap_tracks(const GameSession& s) const override;
  bool reload_world_or_hub(GameSession& s, std::string_view target_name, uint32_t target_laps,
                           bool& out_success) override;

  void on_gpu_ready(GameSession& s) override;
  void on_ui_init_before_host(GameSession& s) override;
  void on_world_and_grid_ready(GameSession& s) override;
  void init_title_audio(GameSession& s, bool start_muted) override;
  bool load_engine_audio_for_car(GameSession& s, std::string_view media_name, double redline_rpm,
                                 bool& out_handled) override;
  void push_vehicle_audio(GameSession& s, const drive::Vehicle& v) override;
  void on_audio_settings_changed(GameSession& s, const AudioConfig& cfg) override;
  void shutdown_title_audio(GameSession& s) override;

  std::vector<ShellEventEntry> build_initial_shell_events(const GameSession& s) const override;
  std::string build_career_status(const GameSession& s) const override;
  const traffic::Roads* active_roads_for_surface() const override;
  void step_extra_vehicles(GameSession& s, float dt_sec) override;
  void append_extra_poses(GameSession& s, bool is_cockpit, bool include_traffic, std::vector<GpuCarPose>& out) override;
  void append_minimap_markers(const GameSession& s, std::vector<MinimapCarMarker>& out) const override;
  TitleHudHooks make_title_hud_hooks(GameSession& s, double anim_time_s) override;

 private:
  void load_colorado_navigation_and_traffic(GameSession& s);
  void refresh_menu_context(const GameSession& s, double anim_time_s);

  shift::games::fh1::Fh1GameModule fh1_mod_;
  bool rally_world_active_ = false;
  std::shared_ptr<RetailUiBridge> retail_ui_;
  RetailMenuContext menu_ctx_{};
  FmodSessionAdapter audio_bridge_;
  traffic::NavMap nav_;
  traffic::Roads roads_;
  bool nav_ready_ = false;
  std::unique_ptr<OpenWorldTrafficHost> traffic_host_;
  std::vector<size_t> traffic_asset_indices_;
  std::vector<std::string> traffic_asset_media_;
};

}  // namespace carview
