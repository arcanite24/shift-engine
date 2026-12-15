#include "runtime/control_mapper.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>

#include "gamepad_db.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace {

bool name_looks_like_wheel(std::string_view name) {
  if (name.empty()) return false;
  const std::string lower = shift::core::lower_ascii(name);
  static constexpr std::string_view kKeywords[] = {
      "wheel",   "g25",    "g27",    "g29",  "g920",     "g923",    "t150",
      "t248",    "t300",   "t500",   "t818", "ts-pc",    "ts-xw",   "thrustmaster",
      "fanatec", "csl dd", "dd pro", "moza", "simucube", "simagic", "driving force",
  };
  for (std::string_view kw : kKeywords) {
    if (lower.find(kw) != std::string::npos) return true;
  }
  return false;
}

float normalize_signed_axis(Sint16 raw) {
  if (raw <= -32767) return -1.0f;
  return std::clamp(static_cast<float>(raw) / 32767.0f, -1.0f, 1.0f);
}

float apply_symmetric_deadzone(float raw, float deadzone) {
  if (!std::isfinite(raw)) return 0.0f;
  const float dz = std::clamp(deadzone, 0.0f, 0.95f);
  const float mag = std::fabs(raw);
  if (mag <= dz) return 0.0f;
  const float scaled = std::clamp((mag - dz) / (1.0f - dz), 0.0f, 1.0f);
  return raw < 0.0f ? -scaled : scaled;
}

}  // namespace

float shape_analog_steer(float raw_axis, double speed_mps, float deadzone) {
  return shape_analog_steer_for_mode(raw_axis, speed_mps, 1, deadzone);
}

float shape_analog_steer_for_mode(float raw_axis, double speed_mps, int steering_mode, float deadzone) {
  if (!std::isfinite(raw_axis)) return 0.0f;
  const float dz = std::clamp(deadzone, 0.0f, 0.95f);
  const float clamped = std::clamp(raw_axis, -1.0f, 1.0f);
  const float abs_raw = std::fabs(clamped);
  if (abs_raw <= dz) return 0.0f;

  const float mag = std::clamp((abs_raw - dz) / (1.0f - dz), 0.0f, 1.0f);
  const float sign = clamped < 0.0f ? -1.0f : 1.0f;
  if (steering_mode >= 2) return std::clamp(sign * mag, -1.0f, 1.0f);

  const float spd = std::isfinite(speed_mps) ? static_cast<float>(std::fabs(speed_mps)) : 0.0f;
  if (steering_mode <= 0) {
    const float curved = 0.25f * mag + 0.75f * mag * mag * mag;
    const float speed_t = std::clamp((spd - 10.0f) / 65.0f, 0.0f, 1.0f);
    const float smooth_t = speed_t * speed_t * (3.0f - 2.0f * speed_t);
    return std::clamp(sign * curved * (1.0f - 0.65f * smooth_t), -1.0f, 1.0f);
  }

  const float curved = 0.35f * mag + 0.65f * mag * mag * mag;
  const float speed_t = std::clamp((spd - 12.0f) / 73.0f, 0.0f, 1.0f);
  const float smooth_t = speed_t * speed_t * (3.0f - 2.0f * speed_t);
  return std::clamp(sign * curved * (1.0f - 0.55f * smooth_t), -1.0f, 1.0f);
}

void MultiGameInputHost::set_steering_mode(int mode) {
  steering_mode_ = std::clamp(mode, 0, 2);
}
void MultiGameInputHost::set_deadzones(drive::ControlDeadzones deadzones) {
  deadzones.clamp_valid();
  deadzones_ = deadzones;
}
MultiGameInputHost::~MultiGameInputHost() {
  shutdown();
}

void MultiGameInputHost::init() {
  shutdown();
  apply_sdl_gamepad_hints();
  (void)load_gamepad_mappings();
  if (!SDL_WasInit(SDL_INIT_GAMEPAD) && !SDL_WasInit(SDL_INIT_JOYSTICK)) return;

  if (SDL_WasInit(SDL_INIT_GAMEPAD)) {
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
      for (int i = 0; i < count; ++i) open_gamepad_by_id(ids[i]);
      SDL_free(ids);
    }
  }
  if (SDL_WasInit(SDL_INIT_JOYSTICK)) {
    int jcount = 0;
    if (SDL_JoystickID* jids = SDL_GetJoysticks(&jcount)) {
      for (int i = 0; i < jcount; ++i) {
        if (!SDL_IsGamepad(jids[i])) open_wheel_by_id(jids[i]);
      }
      SDL_free(jids);
    }
  }
}

void MultiGameInputHost::shutdown() {
  for (auto& entry : pads_) {
    if (entry.pad) SDL_CloseGamepad(entry.pad);
  }
  pads_.clear();
  for (auto& entry : wheels_) {
    if (entry.joy) SDL_CloseJoystick(entry.joy);
  }
  wheels_.clear();
  mouse_dragging_ = false;
  stick_nav_x_ = 0;
  stick_nav_y_ = 0;
  last_hat_value_ = SDL_HAT_CENTERED;
  last_sample_ns_ = 0;
}

void MultiGameInputHost::open_gamepad_by_id(SDL_JoystickID id) {
  if (id == 0) return;
  for (const auto& existing : pads_) {
    if (existing.id == id) return;
  }
  SDL_Gamepad* pad = SDL_OpenGamepad(id);
  if (!pad) return;
  PadEntry entry{};
  entry.id = id;
  entry.pad = pad;
  const char* raw_name = SDL_GetGamepadName(pad);
  entry.name = raw_name ? raw_name : "SDL Gamepad";
  entry.is_wheel = (SDL_GetJoystickTypeForID(id) == SDL_JOYSTICK_TYPE_WHEEL) || name_looks_like_wheel(entry.name);
  pads_.push_back(std::move(entry));
}

void MultiGameInputHost::close_gamepad_by_id(SDL_JoystickID id) {
  for (auto it = pads_.begin(); it != pads_.end(); ++it) {
    if (it->id == id) {
      if (it->pad) SDL_CloseGamepad(it->pad);
      pads_.erase(it);
      return;
    }
  }
}

void MultiGameInputHost::open_wheel_by_id(SDL_JoystickID id) {
  if (id == 0) return;
  for (const auto& existing : wheels_) {
    if (existing.id == id) return;
  }
  const SDL_JoystickType jtype = SDL_GetJoystickTypeForID(id);
  const char* raw_name = SDL_GetJoystickNameForID(id);
  const std::string name = raw_name ? raw_name : "";
  if (jtype != SDL_JOYSTICK_TYPE_WHEEL && !name_looks_like_wheel(name)) return;

  SDL_Joystick* joy = SDL_OpenJoystick(id);
  if (!joy) return;
  WheelEntry entry{};
  entry.id = id;
  entry.joy = joy;
  entry.name = !name.empty() ? name : "Steering Wheel";
  wheels_.push_back(std::move(entry));
}

void MultiGameInputHost::close_wheel_by_id(SDL_JoystickID id) {
  for (auto it = wheels_.begin(); it != wheels_.end(); ++it) {
    if (it->id == id) {
      if (it->joy) SDL_CloseJoystick(it->joy);
      wheels_.erase(it);
      return;
    }
  }
}

const MultiGameInputHost::PadEntry* MultiGameInputHost::primary_pad() const {
  return pads_.empty() ? nullptr : &pads_.front();
}

const MultiGameInputHost::WheelEntry* MultiGameInputHost::primary_wheel() const {
  return wheels_.empty() ? nullptr : &wheels_.front();
}

bool MultiGameInputHost::has_gamepad() const {
  return !pads_.empty() || !wheels_.empty();
}

std::string MultiGameInputHost::gamepad_name() const {
  if (const auto* pad = primary_pad()) return pad->name;
  if (const auto* wheel = primary_wheel()) return wheel->name;
  return {};
}

std::vector<SDL_Gamepad*> MultiGameInputHost::active_gamepads() const {
  std::vector<SDL_Gamepad*> out;
  out.reserve(pads_.size());
  for (const auto& entry : pads_) {
    if (entry.pad) out.push_back(entry.pad);
  }
  return out;
}

void MultiGameInputHost::handle_gamepad_button_down(uint8_t button, MultiGameControlActions& actions,
                                                    bool menu_or_overlay_open) {
  if (menu_or_overlay_open) {
    switch (button) {
      case SDL_GAMEPAD_BUTTON_DPAD_UP:
        actions.shell_nav = 1;
        break;
      case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
        actions.shell_nav = 2;
        break;
      case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
        actions.shell_nav = 3;
        break;
      case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
        actions.shell_nav = 4;
        break;
      case SDL_GAMEPAD_BUTTON_SOUTH:
        actions.shell_nav = 5;
        break;
      case SDL_GAMEPAD_BUTTON_START:
        actions.toggle_pause = true;
        break;
      case SDL_GAMEPAD_BUTTON_EAST:
        actions.shell_nav = 6;
        break;
      case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
        actions.shell_nav = 7;
        break;
      case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
        actions.shell_nav = 8;
        break;
      case SDL_GAMEPAD_BUTTON_WEST:
        actions.shell_nav = 9;
        break;
      case SDL_GAMEPAD_BUTTON_NORTH:
        actions.shell_nav = 10;
        break;
      default:
        break;
    }
    return;
  }
  // Forza standard driving layout (Layout 0): A=Handbrake/Confirm, B=ShiftUp/Cancel,
  // X=ShiftDown/Activate, Y=Rewind, LB=Clutch-only, RB=CycleCamera (alongside D-Pad Up).
  switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP:
      actions.cycle_camera = true;
      break;
    case SDL_GAMEPAD_BUTTON_WEST:
      actions.activate_or_h2h = true;
      actions.drive_input.shift = -1;
      break;
    case SDL_GAMEPAD_BUTTON_NORTH:
      actions.rewind_trigger = true;
      break;
    case SDL_GAMEPAD_BUTTON_SOUTH:
      actions.rewind_confirm = true;
      break;
    case SDL_GAMEPAD_BUTTON_EAST:
      actions.rewind_cancel = true;
      actions.drive_input.shift = +1;
      break;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
      actions.next_radio = true;
      break;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
      actions.prev_radio = true;
      break;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
      actions.cycle_telemetry = true;
      break;
    case SDL_GAMEPAD_BUTTON_START:
      actions.toggle_pause = true;
      break;
    case SDL_GAMEPAD_BUTTON_BACK: {
      const auto* pp = primary_pad();
      if (!pp || !pp->pad || !SDL_GetGamepadButton(pp->pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER))
        actions.toggle_map_season = true;
      break;
    }
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: {
      const auto* pp = primary_pad();
      if (!pp || !pp->pad || !SDL_GetGamepadButton(pp->pad, SDL_GAMEPAD_BUTTON_BACK)) actions.cycle_camera = true;
      break;
    }
    default:
      break;
  }
}

void MultiGameInputHost::handle_gamepad_axis_motion(const SDL_GamepadAxisEvent& gaxis, MultiGameControlActions& actions,
                                                    bool menu_or_overlay_open) {
  if (!menu_or_overlay_open) return;
  constexpr float kEngage = 0.55f;
  constexpr float kRelease = 0.30f;
  const float v = normalize_signed_axis(gaxis.value);
  if (gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) {
    if (v <= -kEngage && stick_nav_x_ != -1) {
      stick_nav_x_ = -1;
      actions.shell_nav = 3;
    } else if (v >= kEngage && stick_nav_x_ != 1) {
      stick_nav_x_ = 1;
      actions.shell_nav = 4;
    } else if (std::fabs(v) <= kRelease) {
      stick_nav_x_ = 0;
    }
  } else if (gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
    if (v <= -kEngage && stick_nav_y_ != -1) {
      stick_nav_y_ = -1;
      actions.shell_nav = 1;
    } else if (v >= kEngage && stick_nav_y_ != 1) {
      stick_nav_y_ = 1;
      actions.shell_nav = 2;
    } else if (std::fabs(v) <= kRelease) {
      stick_nav_y_ = 0;
    }
  }
}

namespace {

void handle_driving_key_down(SDL_Scancode scancode, MultiGameControlActions& actions) {
  if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_6) {
    actions.direct_camera = static_cast<int>(scancode - SDL_SCANCODE_1);
    return;
  }
  switch (scancode) {
    case SDL_SCANCODE_F5:
      actions.request_pit = true;
      break;
    case SDL_SCANCODE_F6:
      actions.toggle_photo_mode = true;
      break;
    case SDL_SCANCODE_F7:
      actions.toggle_replay = true;
      break;
    case SDL_SCANCODE_L:
      actions.cycle_braking_line = true;
      break;
    case SDL_SCANCODE_F:
      actions.photo_cycle_preset = true;
      break;
    case SDL_SCANCODE_C:
      actions.cycle_camera = true;
      break;
    case SDL_SCANCODE_T:
      actions.cycle_telemetry = true;
      break;
    case SDL_SCANCODE_R:
      actions.next_radio = true;
      actions.rewind_trigger = true;
      break;
    case SDL_SCANCODE_COMMA:
      actions.prev_radio = true;
      break;
    case SDL_SCANCODE_PERIOD:
      actions.next_radio = true;
      break;
    case SDL_SCANCODE_LEFTBRACKET:
      actions.hot_swap_car_delta -= 1;
      break;
    case SDL_SCANCODE_RIGHTBRACKET:
      actions.hot_swap_car_delta += 1;
      break;
    case SDL_SCANCODE_P:
      actions.hot_swap_track_delta -= 1;
      break;
    case SDL_SCANCODE_N:
      actions.hot_swap_track_delta += 1;
      break;
    case SDL_SCANCODE_Q:
      actions.drive_input.shift = -1;
      break;
    case SDL_SCANCODE_E:
      actions.drive_input.shift = +1;
      break;
    default:
      break;
  }
}

}  // namespace

void MultiGameInputHost::handle_key_down(const SDL_KeyboardEvent& key, MultiGameControlActions& actions,
                                         bool menu_or_overlay_open) {
  if (key.repeat) return;
  switch (key.scancode) {
    case SDL_SCANCODE_ESCAPE:
      actions.toggle_pause = true;
      if (!menu_or_overlay_open) actions.rewind_cancel = true;
      return;
    case SDL_SCANCODE_PAUSE:
      actions.toggle_pause = true;
      return;
    case SDL_SCANCODE_F2:
      actions.cycle_ui_screen = true;
      return;
    case SDL_SCANCODE_F3:
      actions.toggle_perf_overlay = true;
      return;
    case SDL_SCANCODE_F4:
      actions.save_replay = true;
      return;
    case SDL_SCANCODE_F8:
      if ((key.mod & SDL_KMOD_CTRL) != 0)
        actions.toggle_frame_inspector = true;
      else
        actions.cycle_inspector_view = true;
      return;
    case SDL_SCANCODE_F1:
      actions.toggle_shell = true;
      return;
    case SDL_SCANCODE_F9:
      actions.toggle_mute = true;
      return;
    case SDL_SCANCODE_UP:
      actions.shell_nav = 1;
      return;
    case SDL_SCANCODE_DOWN:
      actions.shell_nav = 2;
      return;
    case SDL_SCANCODE_LEFT:
      actions.shell_nav = 3;
      return;
    case SDL_SCANCODE_RIGHT:
      actions.shell_nav = 4;
      return;
    case SDL_SCANCODE_BACKSPACE:
      actions.shell_nav = 6;
      if (!menu_or_overlay_open) actions.rewind_trigger = true;
      return;
    case SDL_SCANCODE_TAB:
      actions.shell_nav = ((key.mod & SDL_KMOD_SHIFT) != 0) ? 8 : 7;
      return;
    case SDL_SCANCODE_X:
      if (menu_or_overlay_open) {
        actions.shell_nav = 9;
      } else {
        actions.activate_or_h2h = true;
      }
      return;
    case SDL_SCANCODE_Y:
      if (menu_or_overlay_open) {
        actions.shell_nav = 10;
      } else {
        actions.rewind_trigger = true;
      }
      return;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
      if (!menu_or_overlay_open) {
        actions.photo_capture = true;
        actions.rewind_confirm = true;
      }
      actions.shell_nav = 5;
      return;
    case SDL_SCANCODE_R:
      if ((key.mod & SDL_KMOD_CTRL) != 0 && !menu_or_overlay_open) {
        actions.safe_reset = true;
        return;
      }
      break;
    case SDL_SCANCODE_M:
      if ((key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_SHIFT)) != 0) {
        actions.toggle_mute = true;
      } else {
        actions.toggle_map_season = true;
      }
      return;
    default:
      break;
  }
  if (!menu_or_overlay_open) handle_driving_key_down(key.scancode, actions);
}

void MultiGameInputHost::handle_mouse_event(const SDL_Event& ev, MultiGameControlActions& actions,
                                            bool menu_or_overlay_open) {
  if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.which != SDL_TOUCH_MOUSEID) {
    if (menu_or_overlay_open) {
      mouse_dragging_ = false;
      if (ev.button.button == SDL_BUTTON_LEFT) {
        actions.mouse_x = ev.button.x;
        actions.mouse_y = ev.button.y;
        actions.mouse_clicked = true;
      }
    } else if (ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT) {
      mouse_dragging_ = true;
    }
  } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.which != SDL_TOUCH_MOUSEID &&
             (ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT)) {
    mouse_dragging_ = false;
  } else if (ev.type == SDL_EVENT_MOUSE_MOTION && ev.motion.which != SDL_TOUCH_MOUSEID) {
    if (menu_or_overlay_open) {
      mouse_dragging_ = false;
      actions.mouse_x = ev.motion.x;
      actions.mouse_y = ev.motion.y;
      actions.mouse_moved = true;
    } else if (mouse_dragging_ || (ev.motion.state & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)) != 0) {
      actions.orbit_yaw_delta += -ev.motion.xrel * 0.008f;
      actions.orbit_pitch_delta += ev.motion.yrel * 0.006f;
    }
  } else if (ev.type == SDL_EVENT_MOUSE_WHEEL && ev.wheel.which != SDL_TOUCH_MOUSEID) {
    actions.zoom_delta += -ev.wheel.y * 0.45f;
  }
}

void MultiGameInputHost::handle_event(const SDL_Event& ev, MultiGameControlActions& actions,
                                      bool menu_or_overlay_open) {
  if (!menu_or_overlay_open) {
    stick_nav_x_ = 0;
    stick_nav_y_ = 0;
    last_hat_value_ = SDL_HAT_CENTERED;
  }
  switch (ev.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_TERMINATING:
      actions.quit = true;
      break;
    case SDL_EVENT_GAMEPAD_ADDED:
      open_gamepad_by_id(ev.gdevice.which);
      break;
    case SDL_EVENT_GAMEPAD_REMOVED:
      close_gamepad_by_id(ev.gdevice.which);
      break;
    case SDL_EVENT_JOYSTICK_ADDED:
      if (!SDL_IsGamepad(ev.jdevice.which)) open_wheel_by_id(ev.jdevice.which);
      break;
    case SDL_EVENT_JOYSTICK_REMOVED:
      close_wheel_by_id(ev.jdevice.which);
      break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      handle_gamepad_button_down(ev.gbutton.button, actions, menu_or_overlay_open);
      break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
      handle_gamepad_axis_motion(ev.gaxis, actions, menu_or_overlay_open);
      break;
    case SDL_EVENT_JOYSTICK_HAT_MOTION:
      if (menu_or_overlay_open && !SDL_IsGamepad(ev.jhat.which)) {
        const uint8_t cur_hat = ev.jhat.value;
        const uint8_t newly_pressed = static_cast<uint8_t>(cur_hat & static_cast<uint8_t>(~last_hat_value_));
        last_hat_value_ = cur_hat;
        if ((newly_pressed & SDL_HAT_UP) != 0)
          actions.shell_nav = 1;
        else if ((newly_pressed & SDL_HAT_DOWN) != 0)
          actions.shell_nav = 2;
        else if ((newly_pressed & SDL_HAT_LEFT) != 0)
          actions.shell_nav = 3;
        else if ((newly_pressed & SDL_HAT_RIGHT) != 0)
          actions.shell_nav = 4;
      }
      break;
    case SDL_EVENT_KEY_DOWN:
      handle_key_down(ev.key, actions, menu_or_overlay_open);
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_WHEEL:
      handle_mouse_event(ev, actions, menu_or_overlay_open);
      break;
    default:
      break;
  }
}

void MultiGameInputHost::sample_continuous(double vehicle_speed_mps, MultiGameControlActions& actions, double dt) {
  const uint64_t now_ns = SDL_GetTicksNS();
  if (dt < 0.0) dt = last_sample_ns_ == 0 ? 0.0 : double(now_ns - last_sample_ns_) * 1e-9;
  last_sample_ns_ = now_ns;
  actions.input_dt_seconds = std::isfinite(dt) ? std::clamp(dt, 0.0, 0.1) : 0.0;
  double kb_throttle = 0.0, kb_brake = 0.0, kb_steer = 0.0, kb_clutch = 0.0;
  bool kb_handbrake = false;

  int num_keys = 0;
  const bool* keys = SDL_GetKeyboardState(&num_keys);
  auto key_down = [keys, num_keys](SDL_Scancode sc) -> bool {
    return keys != nullptr && static_cast<int>(sc) < num_keys && keys[sc];
  };

  if (key_down(SDL_SCANCODE_W) || key_down(SDL_SCANCODE_UP)) kb_throttle = 1.0;
  if (key_down(SDL_SCANCODE_S) || key_down(SDL_SCANCODE_DOWN)) kb_brake = 1.0;
  if (key_down(SDL_SCANCODE_A) || key_down(SDL_SCANCODE_LEFT)) kb_steer -= 1.0;
  if (key_down(SDL_SCANCODE_D) || key_down(SDL_SCANCODE_RIGHT)) kb_steer += 1.0;
  if (key_down(SDL_SCANCODE_SPACE)) kb_handbrake = true;
  const bool kb_clutch_hold = key_down(SDL_SCANCODE_LSHIFT) || key_down(SDL_SCANCODE_RSHIFT);
  if (kb_clutch_hold) kb_clutch = 1.0;
  if (key_down(SDL_SCANCODE_V)) actions.look_back = true;
  if (key_down(SDL_SCANCODE_BACKSPACE) || key_down(SDL_SCANCODE_Y)) actions.rewind_hold = true;

  double pad_throttle = 0.0, pad_brake = 0.0, pad_steer = 0.0, pad_clutch = 0.0;
  bool pad_handbrake = false, pad_clutch_hold = false, pad_linear_steer = false;

  if (const PadEntry* entry = primary_pad(); entry && entry->pad) {
    SDL_Gamepad* pad = entry->pad;
    const auto dz = entry->is_wheel ? drive::ControlDeadzones::wheel_defaults() : deadzones_;
    pad_throttle = drive::apply_deadzone_unsigned(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) / 32767.0,
                                                  dz.throttle_inside, dz.throttle_outside);
    pad_brake = drive::apply_deadzone_unsigned(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) / 32767.0,
                                               dz.brake_inside, dz.brake_outside);
    const float raw_lx = normalize_signed_axis(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX));
    // Vehicle::shape_input owns speed-sensitive thumbstick lock; only wheels use linear steering.
    pad_steer = drive::apply_deadzone_signed(raw_lx, dz.steering_inside, dz.steering_outside);
    pad_linear_steer = entry->is_wheel;
    const float rx =
        apply_symmetric_deadzone(normalize_signed_axis(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX)), 0.14f);
    const float ry =
        apply_symmetric_deadzone(normalize_signed_axis(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY)), 0.14f);
    actions.look_x = rx;
    actions.look_y = ry;
    actions.orbit_yaw_delta += -rx * 2.7f * static_cast<float>(actions.input_dt_seconds);
    actions.orbit_pitch_delta += ry * 2.1f * static_cast<float>(actions.input_dt_seconds);
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH)) {
      pad_handbrake = true;
    }
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) {
      pad_clutch = 1.0;
      pad_clutch_hold = true;
    }
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_NORTH)) actions.rewind_hold = true;
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK)) actions.look_back = true;
  } else if (const WheelEntry* whe = primary_wheel(); whe && whe->joy) {
    SDL_Joystick* joy = whe->joy;
    const int axes = SDL_GetNumJoystickAxes(joy);
    if (axes >= 1) {
      pad_steer =
          static_cast<double>(apply_symmetric_deadzone(normalize_signed_axis(SDL_GetJoystickAxis(joy, 0)), 0.01f));
      pad_linear_steer = true;
    }
    if (axes >= 2) {
      const float pedal1 = normalize_signed_axis(SDL_GetJoystickAxis(joy, 1));
      if (axes >= 3) {
        const float pedal2 = normalize_signed_axis(SDL_GetJoystickAxis(joy, 2));
        pad_throttle = std::clamp(static_cast<double>(-pedal1), 0.0, 1.0);
        pad_brake = std::clamp(static_cast<double>(-pedal2), 0.0, 1.0);
        if (axes >= 4)
          pad_clutch = std::clamp(static_cast<double>(-normalize_signed_axis(SDL_GetJoystickAxis(joy, 3))), 0.0, 1.0);
      } else {
        if (pedal1 < -0.04f) pad_throttle = std::clamp(static_cast<double>(-pedal1), 0.0, 1.0);
        if (pedal1 > 0.04f) pad_brake = std::clamp(static_cast<double>(pedal1), 0.0, 1.0);
      }
    }
  }

  actions.drive_input.throttle = std::clamp(std::max(kb_throttle, pad_throttle), 0.0, 1.0);
  actions.drive_input.brake = std::clamp(std::max(kb_brake, pad_brake), 0.0, 1.0);
  actions.drive_input.handbrake = kb_handbrake || pad_handbrake;
  actions.drive_input.clutch = std::clamp(std::max(kb_clutch, pad_clutch), 0.0, 1.0);
  actions.clutch_hold = kb_clutch_hold || pad_clutch_hold || (actions.drive_input.clutch >= 0.5);

  if (std::fabs(pad_steer) > 1e-4) {
    actions.drive_input.steer = std::clamp(pad_steer, -1.0, 1.0);
    actions.drive_input.linear_steer = pad_linear_steer;
    actions.drive_input.wheel_900 = pad_linear_steer;
    actions.drive_input.input_is_keyboard = false;
  } else if (std::fabs(kb_steer) > 1e-4) {
    actions.drive_input.steer = std::clamp(kb_steer, -1.0, 1.0);
    actions.drive_input.linear_steer = false;
    actions.drive_input.input_is_keyboard = true;
  } else {
    actions.drive_input.steer = 0.0;
    actions.drive_input.linear_steer = pad_linear_steer;
    actions.drive_input.wheel_900 = pad_linear_steer;
    actions.drive_input.input_is_keyboard = !has_gamepad();
  }
}

}  // namespace carview
