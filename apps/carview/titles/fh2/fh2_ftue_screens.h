// FH2 Boot & FTUE UI screen renderer + host bridge (FLOW-201 & FLOW-202).
// Wraps Fh2FlowController and MultiGameFmvRunner cleanly for multi_game_boot.cpp,
// rendering the Starter Car Picker cards (with disc thumbnails/logos) and live
// FTUE stage banners into carview::ui::List.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "drive_cli.h"
#include "fmv/vfs_fmv_runner.h"
#include "games/fh2/fh2_flow_controller.h"
#include "renderer.h"
#include "shift/vfs/vfs.h"
#include "title_menu.h"
#include "ui.h"
#include "ui/ui4_gpu_bridge.h"

union SDL_Event;

namespace shift::catalog {
class IRacingCatalog;
}

namespace carview {

class VfsAudioHost;

class Fh2BootFlowHost {
 public:
  ~Fh2BootFlowHost();

  void init(const DriveConfig& cfg, const shift::vfs::VirtualFileSystem& vfs, bool is_fh2, bool has_existing_save,
            std::string_view initial_car_media, MultiGameUi4Host& ui4_host, VfsAudioHost* audio_host = nullptr,
            bool arrived_at_festival = false);

  bool enabled() const { return enabled_; }
  shift::games::fh2::Fh2FlowController& controller() { return flow_; }
  const shift::games::fh2::Fh2FlowController& controller() const { return flow_; }
  VfsFmvRunner& fmv() { return fmv_; }
  const TitleMenu& video_settings() const { return video_settings_; }

  bool is_blocking_driving() const { return enabled_ && flow_.is_blocking_driving(); }
  bool is_fmv_presenting() const { return enabled_ && flow_.is_fmv_stage() && fmv_.active(); }
  bool is_title_screen_active() const {
    return enabled_ && flow_.stage() == shift::games::fh2::Fh2FlowStage::kTitleScreen;
  }
  bool is_video_calibration_active() const {
    return enabled_ && flow_.stage() == shift::games::fh2::Fh2FlowStage::kVideoCalibration;
  }
  bool is_press_start_backdrop_active() const {
    return is_title_screen_active() || is_video_calibration_active() ||
           (enabled_ && flow_.stage() == shift::games::fh2::Fh2FlowStage::kLoading && fmv_.active());
  }
  bool is_fresh_boot_loading() const { return enabled_ && flow_.is_fresh_boot_loading(); }
  bool is_starter_picker_open() const { return enabled_ && flow_.is_starter_picker_open(); }

  // Advances and draws looping PressStart.wmv backdrop behind the retail title overlay.
  bool render_title_backdrop(Renderer* renderer, Ui4GpuBridge& bridge, double dt_s, uint32_t fb_w, uint32_t fb_h,
                             ui::List& out_ui);

  shift::games::fh2::Fh2FlowActions step(const shift::vfs::VirtualFileSystem& vfs, MultiGameUi4Host& ui4_host,
                                         double dt_s, shift::games::fh2::Fh2FlowInput& pending_input, bool world_ready,
                                         double stage_driven_m, bool race_finished, int race_position,
                                         const std::array<double, 3>* player_pos, bool road_trip_arrived,
                                         Renderer* renderer);

  // Renders active FMV, Starter Car Picker overlay, or Title/Loading hook.
  // Returns true when this host rendered the fullscreen stage (FMV or Starter Picker).
  bool render_fullscreen_stage(Renderer* renderer, Ui4GpuBridge& bridge, const shift::vfs::VirtualFileSystem& vfs,
                               double dt_s, uint32_t fb_w, uint32_t fb_h, ui::List& out_ui,
                               const shift::catalog::IRacingCatalog* catalog = nullptr);

  // Handles mouse hover / click against HitZones emitted by the 3D showroom starter picker.
  bool handle_boot_pointer(float mx_px, float my_px, bool clicked, const std::vector<ui::HitZone>& hits,
                           shift::games::fh2::Fh2FlowInput& in_out);

  // Renders compact FTUE objective ribbon on HUD during Arrival / Road Trip / Race 1.
  void render_hud_objective_banner(uint32_t fb_w, uint32_t fb_h, ui::List& out_ui) const;

  // Translates SDL key/gamepad events while the boot flow blocks driving.
  // Keeps events within the boot flow while it owns input.
  bool consume_sdl_event(const SDL_Event& ev, shift::games::fh2::Fh2FlowInput& in_out, bool& running,
                         MultiGameUiScreen active_screen);

 private:
  void apply_stage_actions(const shift::vfs::VirtualFileSystem& vfs, MultiGameUi4Host& ui4_host,
                           const shift::games::fh2::Fh2FlowActions& act);

  bool enabled_ = false;
  bool persist_video_settings_ = false;
  int stick_nav_dir_ = 0;
  VfsAudioHost* audio_host_ = nullptr;
  shift::games::fh2::Fh2FlowController flow_;
  VfsFmvRunner fmv_;
  TitleMenu video_settings_;
};

// Global active flow host pointer so headless FTUE runner (Wave E) can inspect
// and drive the exact same boot/FTUE state machine without bloating monoliths.
Fh2BootFlowHost* active_fh2_boot_flow_host();
void set_active_fh2_boot_flow_host(Fh2BootFlowHost* host);

}  // namespace carview
