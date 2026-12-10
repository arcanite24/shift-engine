#include "drive/controls.h"

#include <algorithm>
#include <cmath>

#include "shift/core/string_utils.h"

namespace drive {
namespace {

using shift::core::iequals_ascii;

void clamp_pair(double& inside, double& outside) {
  inside = std::isfinite(inside) ? std::clamp(inside, 0.0, 0.90) : 0.0;
  outside = std::isfinite(outside) ? std::clamp(outside, inside + 0.05, 1.0) : 1.0;
}

constexpr const char* kActionNames[size_t(ControlAction::kCount)] = {
    "steer-left", "steer-right", "throttle",  "brake",      "handbrake",  "clutch",
    "shift-up",   "shift-down",  "camera",    "look-back",  "rewind",     "reset",
    "map",        "radio-prev",  "radio-next", "activate",  "look-left",  "look-right",
    "photo-mode", "telemetry",
};

}  // namespace

const char* control_action_name(ControlAction a) {
  const size_t i = size_t(a);
  return i < size_t(ControlAction::kCount) ? kActionNames[i] : "";
}

bool parse_control_action(std::string_view name, ControlAction& out) {
  for (size_t i = 0; i < size_t(ControlAction::kCount); ++i) {
    if (iequals_ascii(name, kActionNames[i])) {
      out = ControlAction(i);
      return true;
    }
  }
  return false;
}

void ControlDeadzones::clamp_valid() {
  clamp_pair(steering_inside, steering_outside);
  clamp_pair(throttle_inside, throttle_outside);
  clamp_pair(brake_inside, brake_outside);
  clamp_pair(clutch_inside, clutch_outside);
  clamp_pair(handbrake_inside, handbrake_outside);
}

ControlDeadzones ControlDeadzones::wheel_defaults() {
  ControlDeadzones d;
  d.steering_inside = 0.01, d.steering_outside = 0.95;
  d.throttle_inside = 0.15, d.throttle_outside = 1.00;
  d.brake_inside = 0.15, d.brake_outside = 0.95;
  d.clutch_inside = 0.15, d.clutch_outside = 0.90;
  d.handbrake_inside = 0.10, d.handbrake_outside = 1.00;
  return d;
}

double right_stick_look_target(double rx, double ry) {
  if (!std::isfinite(rx) || !std::isfinite(ry)) return 0.0;
  rx = std::clamp(rx, -1.0, 1.0);
  ry = std::clamp(ry, -1.0, 1.0);
  constexpr double kPi = 3.14159265358979323846;
  if (ry > 0.5 && ry > std::fabs(rx)) return kPi;
  if (std::fabs(rx) > 0.5 && std::fabs(rx) >= std::fabs(ry)) return rx > 0 ? 0.5 * kPi : -0.5 * kPi;
  return 0.0;
}

double apply_deadzone_signed(double raw, double inside, double outside) {
  const double mag = apply_deadzone_unsigned(std::fabs(raw), inside, outside);
  return raw < 0.0 ? -mag : mag;
}

double apply_deadzone_unsigned(double raw, double inside, double outside) {
  if (!std::isfinite(raw)) return 0.0;
  if (!(0.0 <= inside && inside < outside && outside <= 1.0)) clamp_pair(inside, outside);
  if (raw <= inside) return 0.0;
  if (raw >= outside) return 1.0;
  return (raw - inside) / (outside - inside);
}

PadControl ControllerLayout::control_for(std::string_view action) const {
  for (size_t i = 1; i < size_t(PadControl::kCount); ++i) {
    if (iequals_ascii(bindings[i], action)) return PadControl(i);
  }
  return PadControl::kNone;
}

std::string_view ControllerLayout::action_for(PadControl ctrl) const {
  const size_t i = size_t(ctrl);
  return i < size_t(PadControl::kCount) ? std::string_view(bindings[i]) : std::string_view{};
}

ControllerLayout default_controller_layout(int layout_id) {
  const int id = std::clamp(layout_id, 0, kControllerLayoutCount - 1);
  ControllerLayout l;
  l.id = id;
  l.name = "Layout " + std::to_string(id + 1);
  auto set = [&](PadControl c, const char* act) { l.bindings[size_t(c)] = act; };
  // Common across all 5 ControllerLayouts rows.
  set(PadControl::kRightStickClick, "LookStraightBack");
  set(PadControl::kDPadUp, "PhotoMode");
  set(PadControl::kDPadDown, "Telemetry");
  set(PadControl::kDPadLeft, "RadioLeft");
  set(PadControl::kDPadRight, "RadioRight");
  set(PadControl::kBack, "Map");
  switch (id) {
    case 0:
      set(PadControl::kButtonA, "Handbrake");
      set(PadControl::kButtonB, "ShiftUp");
      set(PadControl::kButtonX, "ShiftDown");
      set(PadControl::kButtonY, "Rewind");
      set(PadControl::kLeftShoulder, "Clutch");
      set(PadControl::kRightShoulder, "SwitchCamera");
      set(PadControl::kLeftTrigger, "Brake");
      set(PadControl::kRightTrigger, "Gas");
      break;
    case 1:
      set(PadControl::kButtonA, "ShiftDown");
      set(PadControl::kButtonB, "Handbrake");
      set(PadControl::kButtonX, "ShiftUp");
      set(PadControl::kButtonY, "Rewind");
      set(PadControl::kLeftShoulder, "Clutch");
      set(PadControl::kRightShoulder, "SwitchCamera");
      set(PadControl::kLeftTrigger, "Brake");
      set(PadControl::kRightTrigger, "Gas");
      break;
    case 2:
      set(PadControl::kButtonA, "Clutch");
      set(PadControl::kButtonB, "Handbrake");
      set(PadControl::kButtonX, "Rewind");
      set(PadControl::kButtonY, "SwitchCamera");
      set(PadControl::kLeftShoulder, "ShiftDown");
      set(PadControl::kRightShoulder, "ShiftUp");
      set(PadControl::kLeftTrigger, "Brake");
      set(PadControl::kRightTrigger, "Gas");
      break;
    case 3:
      set(PadControl::kButtonA, "Gas");
      set(PadControl::kButtonB, "Handbrake");
      set(PadControl::kButtonX, "Brake");
      set(PadControl::kButtonY, "Rewind");
      set(PadControl::kLeftShoulder, "Clutch");
      set(PadControl::kRightShoulder, "SwitchCamera");
      set(PadControl::kLeftTrigger, "ShiftDown");
      set(PadControl::kRightTrigger, "ShiftUp");
      break;
    case 4:
      set(PadControl::kButtonA, "Handbrake");
      set(PadControl::kButtonB, "ShiftUp");
      set(PadControl::kButtonX, "ShiftDown");
      set(PadControl::kButtonY, "Rewind");
      set(PadControl::kLeftShoulder, "SwitchCamera");
      set(PadControl::kRightShoulder, "Clutch");
      set(PadControl::kLeftTrigger, "Gas");
      set(PadControl::kRightTrigger, "Brake");
      break;
  }
  return l;
}

ControllerLayout apply_handbrake_clutch_swap(const ControllerLayout& layout, bool swap) {
  if (!swap) return layout;
  ControllerLayout out = layout;
  for (size_t i = 1; i < size_t(PadControl::kCount); ++i) {
    if (iequals_ascii(out.bindings[i], "Handbrake"))
      out.bindings[i] = "Clutch";
    else if (iequals_ascii(out.bindings[i], "Clutch"))
      out.bindings[i] = "Handbrake";
  }
  return out;
}

KeyBindings KeyBindings::defaults() {
  KeyBindings kb;
  auto set = [&](ControlAction a, const char* p, const char* s = "") { kb.map[size_t(a)] = {p, s}; };
  set(ControlAction::kSteerLeft, "A", "Left");
  set(ControlAction::kSteerRight, "D", "Right");
  set(ControlAction::kThrottle, "W", "Up");
  set(ControlAction::kBrake, "S", "Down");
  set(ControlAction::kHandbrake, "Space");
  set(ControlAction::kClutch, "LeftShift");
  set(ControlAction::kShiftUp, "X");
  set(ControlAction::kShiftDown, "Z");
  set(ControlAction::kSwitchCamera, "V");
  set(ControlAction::kLookBack, "C");
  set(ControlAction::kRewind, "Y");
  set(ControlAction::kReset, "R");
  set(ControlAction::kMap, "M");
  set(ControlAction::kRadioPrev, "Comma");
  set(ControlAction::kRadioNext, "Period");
  set(ControlAction::kActivate, "E");
  set(ControlAction::kLookLeft, "J", "Keypad 4");
  set(ControlAction::kLookRight, "K", "Keypad 6");
  set(ControlAction::kPhotoMode, "P");
  set(ControlAction::kTelemetry, "F3");
  return kb;
}

namespace {

std::string encode_key_token(std::string_view key) {
  std::string out;
  out.reserve(key.size());
  for (char c : key) {
    if (c == ' ') out += "%20";
    else out += c;
  }
  return out;
}

std::string decode_key_token(std::string_view token) {
  std::string out;
  out.reserve(token.size());
  for (size_t i = 0; i < token.size(); ++i) {
    if (token[i] == '%' && i + 2 < token.size() && token[i + 1] == '2' && token[i + 2] == '0') {
      out += ' ';
      i += 2;
    } else {
      out += token[i];
    }
  }
  return out;
}

}  // namespace

void KeyBindings::set_primary(ControlAction a, std::string key) {
  const size_t i = size_t(a);
  if (i < map.size() && !key.empty()) map[i].primary = std::move(key);
}

void KeyBindings::set_secondary(ControlAction a, std::string key) {
  const size_t i = size_t(a);
  if (i < map.size()) map[i].secondary = std::move(key);
}

bool KeyBindings::matches(ControlAction a, std::string_view key) const {
  const size_t i = size_t(a);
  if (i >= map.size() || key.empty()) return false;
  if (!map[i].primary.empty() && iequals_ascii(map[i].primary, key)) return true;
  if (!map[i].secondary.empty() && iequals_ascii(map[i].secondary, key)) return true;
  return false;
}

std::string KeyBindings::serialize() const {
  std::string out;
  for (size_t i = 0; i < map.size(); ++i) {
    if (map[i].primary.empty() && map[i].secondary.empty()) continue;
    if (!out.empty()) out += ',';
    out += control_action_name(ControlAction(i));
    out += '=';
    out += encode_key_token(map[i].primary);
    out += '|';
    out += encode_key_token(map[i].secondary);
  }
  return out;
}

void KeyBindings::deserialize(std::string_view text) {
  size_t pos = 0;
  while (pos < text.size()) {
    const size_t comma = text.find(',', pos);
    const std::string_view item = comma == std::string_view::npos ? text.substr(pos) : text.substr(pos, comma - pos);
    const size_t eq = item.find('=');
    if (eq != std::string_view::npos && eq + 1 <= item.size()) {
      ControlAction act;
      if (parse_control_action(item.substr(0, eq), act)) {
        const std::string_view rhs = item.substr(eq + 1);
        const size_t pipe = rhs.find('|');
        if (pipe == std::string_view::npos) {
          if (!rhs.empty()) set_primary(act, decode_key_token(rhs));
        } else {
          const std::string pri = decode_key_token(rhs.substr(0, pipe));
          const std::string sec = decode_key_token(rhs.substr(pipe + 1));
          if (!pri.empty()) set_primary(act, pri);
          set_secondary(act, sec);
        }
      }
    }
    if (comma == std::string_view::npos) break;
    pos = comma + 1;
  }
}

}  // namespace drive
