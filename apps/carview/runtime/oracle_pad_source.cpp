#include "runtime/oracle_pad_source.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "shift/core/string_utils.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace carview {

namespace {

struct XInputToSdlButton {
  uint16_t mask;
  SDL_GamepadButton sdl_btn;
};

// Standard Xbox 360 XInput wButtons bitmask -> SDL3 gamepad buttons.
constexpr XInputToSdlButton kXInputButtonMap[] = {
    {0x0001u, SDL_GAMEPAD_BUTTON_DPAD_UP},       {0x0002u, SDL_GAMEPAD_BUTTON_DPAD_DOWN},
    {0x0004u, SDL_GAMEPAD_BUTTON_DPAD_LEFT},     {0x0008u, SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
    {0x0010u, SDL_GAMEPAD_BUTTON_START},         {0x0020u, SDL_GAMEPAD_BUTTON_BACK},
    {0x0040u, SDL_GAMEPAD_BUTTON_LEFT_STICK},    {0x0080u, SDL_GAMEPAD_BUTTON_RIGHT_STICK},
    {0x0100u, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER}, {0x0200u, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
    {0x1000u, SDL_GAMEPAD_BUTTON_SOUTH},         {0x2000u, SDL_GAMEPAD_BUTTON_EAST},
    {0x4000u, SDL_GAMEPAD_BUTTON_WEST},          {0x8000u, SDL_GAMEPAD_BUTTON_NORTH},
};

constexpr SDL_JoystickID kOraclePadJoystickId = 0x53484654u;

float norm_stick_i16(int16_t v) {
  return std::clamp(float(v) / 32767.0f, -1.0f, 1.0f);
}

void push_axis_if_changed(SDL_GamepadAxis axis, int16_t prev_v, int16_t cur_v, std::vector<SDL_Event>& out,
                          int threshold = 512) {
  if (std::abs(int(cur_v) - int(prev_v)) < threshold) return;
  SDL_Event ev{};
  ev.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
  ev.gaxis.which = kOraclePadJoystickId;
  ev.gaxis.axis = static_cast<uint8_t>(axis);
  ev.gaxis.value = cur_v;
  out.push_back(ev);
}

}  // namespace

OraclePadSource::~OraclePadSource() {
  shutdown();
}

bool OraclePadSource::init_from_env(std::string_view default_shm_name) {
  const char* raw = std::getenv("SHIFT_ORACLE_PAD");
  if (!raw || raw[0] == '\0') return false;
  const std::string val(shift::core::trim_ascii(raw));
  const std::string lo = shift::core::lower_ascii(val);
  if (lo == "0" || lo == "false" || lo == "off" || lo == "no") return false;
  if (lo == "1" || lo == "true" || lo == "on" || lo == "yes") {
    return init(default_shm_name.empty() ? std::string_view("Local\\ShiftOraclePad") : default_shm_name);
  }
  return init(val);
}

bool OraclePadSource::init(std::string_view shm_name) {
  shutdown();
  if (shm_name.empty()) return false;
  shm_name_ = std::string(shm_name);
  enabled_ = true;
  (void)try_attach();
  std::printf("[oracle-pad] enabled shm=%s attached=%d\n", shm_name_.c_str(), attached() ? 1 : 0);
  return true;
}

void OraclePadSource::shutdown() {
#ifdef _WIN32
  if (shm_view_) {
    UnmapViewOfFile(shm_view_);
    shm_view_ = nullptr;
  }
#else
  shm_view_ = nullptr;
#endif
  enabled_ = false;
  shm_name_.clear();
  cur_ = OraclePadShmState{};
  prev_buttons_ = 0;
  prev_lx_ = 0;
  prev_ly_ = 0;
}

bool OraclePadSource::try_attach() {
  if (shm_view_) return true;
#ifdef _WIN32
  if (shm_name_.empty()) return false;
  HANDLE h = OpenFileMappingA(FILE_MAP_READ, FALSE, shm_name_.c_str());
  if (!h) return false;
  void* view = MapViewOfFile(h, FILE_MAP_READ, 0, 0, sizeof(OraclePadShmState));
  CloseHandle(h);
  if (!view) return false;
  shm_view_ = view;
  return true;
#else
  return false;
#endif
}

void OraclePadSource::poll_events(std::vector<SDL_Event>& out_events) {
  if (!enabled_) return;
  if (!shm_view_ && !try_attach()) return;
  OraclePadShmState snap{};
  std::memcpy(&snap, shm_view_, sizeof(OraclePadShmState));
  feed_state(snap, out_events);
}

void OraclePadSource::feed_state(const OraclePadShmState& next, std::vector<SDL_Event>& out_events) {
  auto trigger_axis = [](uint8_t raw) { return int16_t((int(raw) * 32767 + 127) / 255); };
  push_axis_if_changed(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, trigger_axis(cur_.lt), trigger_axis(next.lt), out_events, 1);
  push_axis_if_changed(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, trigger_axis(cur_.rt), trigger_axis(next.rt), out_events, 1);
  cur_ = next;
  const uint16_t changed = static_cast<uint16_t>(next.buttons ^ prev_buttons_);
  if (changed != 0u) {
    for (const auto& entry : kXInputButtonMap) {
      if ((changed & entry.mask) == 0u) continue;
      const bool down = (next.buttons & entry.mask) != 0u;
      SDL_Event ev{};
      ev.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
      ev.gbutton.which = kOraclePadJoystickId;
      ev.gbutton.button = static_cast<uint8_t>(entry.sdl_btn);
      ev.gbutton.down = down;
      out_events.push_back(ev);
    }
    prev_buttons_ = next.buttons;
  }
  push_axis_if_changed(SDL_GAMEPAD_AXIS_LEFTX, prev_lx_, next.lx, out_events);
  // XInput Y is +up, SDL gamepad Y is +down.
  const int16_t sdl_ly = (next.ly == -32768) ? 32767 : static_cast<int16_t>(-next.ly);
  push_axis_if_changed(SDL_GAMEPAD_AXIS_LEFTY, prev_ly_, sdl_ly, out_events);
  prev_lx_ = next.lx;
  prev_ly_ = sdl_ly;
}

void OraclePadSource::apply_continuous(double /*vehicle_speed_mps*/, int /*steering_mode*/,
                                       MultiGameControlActions& actions, const drive::ControlDeadzones& dz) const {
  if (!enabled_) return;
  actions.drive_input.input_is_keyboard = false;
  const float raw_lx = norm_stick_i16(cur_.lx);
  const double shaped_steer = drive::apply_deadzone_signed(raw_lx, dz.steering_inside, dz.steering_outside);
  if (std::fabs(shaped_steer) > std::fabs(actions.drive_input.steer)) {
    actions.drive_input.steer = shaped_steer;
  }
  const double raw_rt = std::clamp(double(cur_.rt) / 255.0, 0.0, 1.0);
  const double raw_lt = std::clamp(double(cur_.lt) / 255.0, 0.0, 1.0);
  const double shaped_rt = drive::apply_deadzone_unsigned(raw_rt, dz.throttle_inside, dz.throttle_outside);
  const double shaped_lt = drive::apply_deadzone_unsigned(raw_lt, dz.brake_inside, dz.brake_outside);
  if (shaped_rt > actions.drive_input.throttle) actions.drive_input.throttle = shaped_rt;
  if (shaped_lt > actions.drive_input.brake) actions.drive_input.brake = shaped_lt;

  if ((cur_.buttons & 0x1000u) != 0u) actions.drive_input.handbrake = true;
  if ((cur_.buttons & 0x0100u) != 0u) actions.clutch_hold = true;
  if ((cur_.buttons & 0x8000u) != 0u) actions.rewind_hold = true;
  if ((cur_.buttons & 0x0080u) != 0u) actions.look_back = true;

  const float rx = norm_stick_i16(cur_.rx);
  const float ry = norm_stick_i16(cur_.ry);
  actions.look_x = static_cast<float>(drive::apply_deadzone_signed(rx, 0.14, 1.0));
  actions.look_y = static_cast<float>(drive::apply_deadzone_signed(-ry, 0.14, 1.0));
  const float dt = std::isfinite(actions.input_dt_seconds)
                       ? static_cast<float>(std::clamp(actions.input_dt_seconds, 0.0, 0.1))
                       : 0.0f;
  actions.orbit_yaw_delta -= actions.look_x * 2.7f * dt;
  actions.orbit_pitch_delta += actions.look_y * 2.1f * dt;
}

}  // namespace carview
