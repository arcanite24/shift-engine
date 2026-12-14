#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace shift::ui::v4 {

// Anark 4.0.7 31-bit SDBM hash: hashes up to 100 bytes INCLUDING trailing NUL.
constexpr uint32_t hash31(std::string_view s) {
  uint32_t h = 0;
  const size_t n = std::min<size_t>(s.size(), 99u);
  for (size_t i = 0; i < n; ++i) {
    const int8_t c = static_cast<int8_t>(s[i]);
    h = h * 65599u + static_cast<uint32_t>(static_cast<int32_t>(c));
  }
  h = h * 65599u;
  return h & 0x7FFFFFFFu;
}

constexpr uint32_t hash32(std::string_view s) {
  uint32_t h = 0;
  const size_t n = std::min<size_t>(s.size(), 99u);
  for (size_t i = 0; i < n; ++i) {
    const int8_t c = static_cast<int8_t>(s[i]);
    h = h * 65599u + static_cast<uint32_t>(static_cast<int32_t>(c));
  }
  return h * 65599u;
}

constexpr uint32_t attr_hash27(std::string_view s) {
  return hash31(s) & 0x07FFFFFFu;
}

namespace cmd_hash {
inline constexpr uint32_t kSetProperty = hash31("COMMAND_SETPROPERTY");
inline constexpr uint32_t kGotoSlideName = hash31("COMMAND_GOTOSLIDENAME");
inline constexpr uint32_t kGotoTime = hash31("COMMAND_GOTOTIME");
inline constexpr uint32_t kPlay = hash31("COMMAND_PLAY");
inline constexpr uint32_t kPause = hash31("COMMAND_PAUSE");
inline constexpr uint32_t kGotoNextSlide = hash31("COMMAND_GOTONEXTSLIDE");
inline constexpr uint32_t kFireEvent = hash31("COMMAND_FIREEVENT");
inline constexpr uint32_t kGotoSlide = hash31("COMMAND_GOTOSLIDE");
inline constexpr uint32_t kGotoPreviousSlide = hash31("COMMAND_GOTOPREVIOUSSLIDE");
inline constexpr uint32_t kBackSlide = hash31("COMMAND_BACKSLIDE");
inline constexpr uint32_t kCustomAction = hash31("COMMAND_CUSTOMACTION");
}  // namespace cmd_hash

namespace event_hash {
inline constexpr uint32_t kOnSlideEnter = hash31("onSlideEnter");
inline constexpr uint32_t kOnSlideExit = hash31("onSlideExit");
inline constexpr uint32_t kOnSelect = hash31("onSelect");
inline constexpr uint32_t kOnBack = hash31("onBack");
inline constexpr uint32_t kOnFocus = hash31("onFocus");
inline constexpr uint32_t kOnBlur = hash31("onBlur");
inline constexpr uint32_t kOnUp = hash31("onUp");
inline constexpr uint32_t kOnDown = hash31("onDown");
inline constexpr uint32_t kOnLeft = hash31("onLeft");
inline constexpr uint32_t kOnRight = hash31("onRight");
}  // namespace event_hash

namespace prop_hash {
inline constexpr uint32_t kName = attr_hash27("name");
inline constexpr uint32_t kOpacity = attr_hash27("opacity");
inline constexpr uint32_t kStartTime = attr_hash27("starttime");
inline constexpr uint32_t kEndTime = attr_hash27("endtime");
inline constexpr uint32_t kTimeOffset = attr_hash27("timeoffset");
inline constexpr uint32_t kEyeball = attr_hash27("eyeball");
inline constexpr uint32_t kPosX = attr_hash27("position.x");
inline constexpr uint32_t kPosY = attr_hash27("position.y");
inline constexpr uint32_t kPosZ = attr_hash27("position.z");
inline constexpr uint32_t kRotX = attr_hash27("rotation.x");
inline constexpr uint32_t kRotY = attr_hash27("rotation.y");
inline constexpr uint32_t kRotZ = attr_hash27("rotation.z");
inline constexpr uint32_t kScaleX = attr_hash27("scale.x");
inline constexpr uint32_t kScaleY = attr_hash27("scale.y");
inline constexpr uint32_t kScaleZ = attr_hash27("scale.z");
inline constexpr uint32_t kPivotX = attr_hash27("pivot.x");
inline constexpr uint32_t kPivotY = attr_hash27("pivot.y");
inline constexpr uint32_t kPivotZ = attr_hash27("pivot.z");
inline constexpr uint32_t kDiffuseR = attr_hash27("diffuse.r");
inline constexpr uint32_t kDiffuseG = attr_hash27("diffuse.g");
inline constexpr uint32_t kDiffuseB = attr_hash27("diffuse.b");
inline constexpr uint32_t kDiffuseA = attr_hash27("diffuse.a");
inline constexpr uint32_t kTextColorR = attr_hash27("textcolor.r");
inline constexpr uint32_t kTextColorG = attr_hash27("textcolor.g");
inline constexpr uint32_t kTextColorB = attr_hash27("textcolor.b");
inline constexpr uint32_t kTextColorA = attr_hash27("textcolor.a");
inline constexpr uint32_t kTextString = attr_hash27("textstring");
inline constexpr uint32_t kUvPosU = attr_hash27("positionu");
inline constexpr uint32_t kUvPosV = attr_hash27("positionv");
inline constexpr uint32_t kUvScaleU = attr_hash27("scaleu");
inline constexpr uint32_t kUvScaleV = attr_hash27("scalev");
inline constexpr uint32_t kUvRot = attr_hash27("rotationuv");
inline constexpr uint32_t kFov = attr_hash27("fov");
inline constexpr uint32_t kClipNear = attr_hash27("clipnear");
inline constexpr uint32_t kClipFar = attr_hash27("clipfar");
inline constexpr uint32_t kOrthographic = attr_hash27("orthographic");
}  // namespace prop_hash

enum class ValueType : uint8_t {
  kUnknown = 0,
  kInt = 1,
  kFloat = 3,
  kBool = 4,
  kString = 5,
};

struct PropertyValue {
  uint32_t attr_hash = 0;
  ValueType type = ValueType::kUnknown;
  bool is_custom = false;
  uint32_t raw_u32 = 0;
  std::string str_value;

  float as_float() const {
    float f = 0.0f;
    std::memcpy(&f, &raw_u32, sizeof(f));
    return f;
  }
  int32_t as_int() const { return static_cast<int32_t>(raw_u32); }
  bool as_bool() const { return raw_u32 != 0u; }
  float as_number() const { return (type == ValueType::kInt) ? static_cast<float>(as_int()) : as_float(); }
};

}  // namespace shift::ui::v4
