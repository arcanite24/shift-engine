// Full SDL3 Gamepad + Steering Wheel + Keyboard input host for all titles.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <vector>

#include "drive/controls.h"
#include "drive/vehicle.h"

namespace carview {

struct MultiGameControlActions {
  drive::Input drive_input{};
  bool quit = false;
  bool cycle_camera = false;
  int direct_camera = -1;
  bool look_back = false;
  float look_x = 0.0f;
  float look_y = 0.0f;
  double input_dt_seconds = 1.0 / 60.0;
  float orbit_yaw_delta = 0.0f;
  float orbit_pitch_delta = 0.0f;
  float zoom_delta = 0.0f;
  bool cycle_telemetry = false;
  bool next_radio = false;
  bool prev_radio = false;
  bool toggle_mute = false;
  int hot_swap_car_delta = 0;
  int hot_swap_track_delta = 0;
  bool toggle_pause = false;
  bool toggle_map_season = false;
  bool cycle_ui_screen = false;
  bool rewind_hold = false;
  bool rewind_trigger = false;
  bool rewind_confirm = false;
  bool rewind_cancel = false;
  bool clutch_hold = false;
  bool request_pit = false;
  bool toggle_photo_mode = false;
  bool toggle_replay = false;
  bool cycle_braking_line = false;
  bool photo_capture = false;
  bool photo_cycle_preset = false;
  bool toggle_shell = false;
  bool toggle_perf_overlay = false;
  bool toggle_frame_inspector = false;
  bool cycle_inspector_view = false;
  bool save_replay = false;
  bool safe_reset = false;
  bool activate_or_h2h = false;
  uint8_t shell_nav = 0;
  float mouse_x = -1.0f;
  float mouse_y = -1.0f;
  bool mouse_moved = false;
  bool mouse_clicked = false;
};

float shape_analog_steer(float raw_axis, double speed_mps, float deadzone = 0.08f);
float shape_analog_steer_for_mode(float raw_axis, double speed_mps, int steering_mode, float deadzone = 0.08f);

class MultiGameInputHost {
 public:
  MultiGameInputHost() = default;
  ~MultiGameInputHost();
  MultiGameInputHost(const MultiGameInputHost&) = delete;
  MultiGameInputHost& operator=(const MultiGameInputHost&) = delete;

  void init();
  void shutdown();
  void handle_event(const SDL_Event& ev, MultiGameControlActions& actions, bool menu_or_overlay_open = false);
  void sample_continuous(double vehicle_speed_mps, MultiGameControlActions& actions, double dt = -1.0);

  void set_deadzones(drive::ControlDeadzones deadzones);
  const drive::ControlDeadzones& deadzones() const { return deadzones_; }

  void set_steering_mode(int mode);
  int steering_mode() const { return steering_mode_; }

  bool has_gamepad() const;
  std::string gamepad_name() const;
  std::vector<SDL_Gamepad*> active_gamepads() const;

 private:
  struct PadEntry {
    SDL_JoystickID id = 0;
    SDL_Gamepad* pad = nullptr;
    bool is_wheel = false;
    std::string name;
  };

  struct WheelEntry {
    SDL_JoystickID id = 0;
    SDL_Joystick* joy = nullptr;
    std::string name;
  };

  void open_gamepad_by_id(SDL_JoystickID id);
  void close_gamepad_by_id(SDL_JoystickID id);
  void open_wheel_by_id(SDL_JoystickID id);
  void close_wheel_by_id(SDL_JoystickID id);
  void handle_gamepad_button_down(uint8_t button, MultiGameControlActions& actions, bool menu_or_overlay_open);
  void handle_gamepad_axis_motion(const SDL_GamepadAxisEvent& gaxis, MultiGameControlActions& actions,
                                  bool menu_or_overlay_open);
  void handle_key_down(const SDL_KeyboardEvent& key, MultiGameControlActions& actions, bool menu_or_overlay_open);
  void handle_mouse_event(const SDL_Event& ev, MultiGameControlActions& actions, bool menu_or_overlay_open);
  const PadEntry* primary_pad() const;
  const WheelEntry* primary_wheel() const;

  std::vector<PadEntry> pads_;
  std::vector<WheelEntry> wheels_;
  bool mouse_dragging_ = false;
  int8_t stick_nav_x_ = 0;
  int8_t stick_nav_y_ = 0;
  uint8_t last_hat_value_ = 0;
  int steering_mode_ = 1;
  drive::ControlDeadzones deadzones_{};
  uint64_t last_sample_ns_ = 0;
};

}  // namespace carview
