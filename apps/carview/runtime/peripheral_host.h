// Title-agnostic peripheral, HDR display, touch overlay, and Ctrl+F8 Frame Inspector
// host bridging Slice12Runtime (Wheel FFB, DualSense, OpenTrack 6DoF, UDP Telemetry,
// gamepad_db glyph auto-detection), TouchControls, and display_hdr_win into GameSession.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

#include "frame_inspector.h"

namespace drive {
class DriveCamera;
class Vehicle;
struct Input;
}  // namespace drive

namespace ui {
class List;
}

namespace carview {

struct Slice12Runtime;
class TouchControls;
class Renderer;
class SceneHost;

class PeripheralHost {
 public:
  PeripheralHost();
  ~PeripheralHost();
  PeripheralHost(const PeripheralHost&) = delete;
  PeripheralHost& operator=(const PeripheralHost&) = delete;

  void init(SDL_Window* window, const std::filesystem::path& state_root, bool enable_hdr);
  void set_window(SDL_Window* window);
  void set_hdr_enabled(bool enabled);

  void on_sdl_event(const SDL_Event& ev, const std::vector<SDL_Gamepad*>& pads);
  void notify_keyboard_or_mouse();
  void notify_gamepad(SDL_JoystickID which, const std::vector<SDL_Gamepad*>& pads);

  void step_post_physics(const drive::Vehicle& vehicle, drive::DriveCamera& drive_cam,
                         const std::vector<SDL_Gamepad*>& pads, bool driving_active, double dt_s, uint64_t now_ns,
                         uint32_t timestamp_ms, double rumble_lo, double rumble_high);

  // Ctrl+F8 live Frame Inspector controls & overlay rendering.
  void toggle_frame_inspector();
  void cycle_inspector_view(int delta = 1);
  bool frame_inspector_open() const { return inspector_.open; }
  InspectorView inspector_view() const { return inspector_.view; }
  void draw_frame_inspector(ui::List& out_ui, const Renderer& renderer, const SceneHost& gpu_host, uint32_t fb_w,
                            uint32_t fb_h, double cpu_ms, float right_inset_px = 0.0f);

  void release_all(const std::vector<SDL_Gamepad*>& pads);
  void shutdown(const std::vector<SDL_Gamepad*>& pads);

  Slice12Runtime* runtime() { return periph_rt_.get(); }
  const Slice12Runtime* runtime() const { return periph_rt_.get(); }

 private:
  std::unique_ptr<Slice12Runtime> periph_rt_;
  std::unique_ptr<TouchControls> touch_;
  FrameInspectorSnapshot inspector_{};
  bool hdr_active_ = false;
};

}  // namespace carview
