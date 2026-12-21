#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace carview {

// Packs a unit 3D tangent vector into two signed 8-bit octahedral coordinates inside int16_t
// (stored in WorldVertex::centre[3], keeping sizeof(WorldVertex) == 48 bytes).
inline int16_t pack_octahedral_tangent_s16(float tx, float ty, float tz) {
  const float l1 = std::fabs(tx) + std::fabs(ty) + std::fabs(tz);
  if (!(l1 > 1e-5f) || !std::isfinite(l1)) return 0;
  float ox = tx / l1;
  float oy = ty / l1;
  const float oz = tz / l1;
  if (oz < 0.0f) {
    const float nx = (1.0f - std::fabs(oy)) * (ox >= 0.0f ? 1.0f : -1.0f);
    const float ny = (1.0f - std::fabs(ox)) * (oy >= 0.0f ? 1.0f : -1.0f);
    ox = nx;
    oy = ny;
  }
  const int ix = std::clamp(int(std::lround(ox * 127.0f)), -127, 127);
  const int iy = std::clamp(int(std::lround(oy * 127.0f)), -127, 127);
  const uint16_t packed = uint16_t(uint8_t(int8_t(ix))) | (uint16_t(uint8_t(int8_t(iy))) << 8u);
  return static_cast<int16_t>(packed);
}

inline std::array<float, 3> unpack_octahedral_tangent_s16(int16_t packed) {
  const uint16_t u = static_cast<uint16_t>(packed);
  const float ox = float(static_cast<int8_t>(u & 0xFFu)) / 127.0f;
  const float oy = float(static_cast<int8_t>((u >> 8u) & 0xFFu)) / 127.0f;
  float oz = 1.0f - std::fabs(ox) - std::fabs(oy);
  float x = ox;
  float y = oy;
  if (oz < 0.0f) {
    const float t = -oz;
    x += (x >= 0.0f) ? -t : t;
    y += (y >= 0.0f) ? -t : t;
  }
  const float len = std::sqrt(x * x + y * y + oz * oz);
  if (len <= 1e-6f) return {1.0f, 0.0f, 0.0f};
  return {x / len, y / len, oz / len};
}

// Packs tangent presence & handedness into WorldVertex::normal[3] (0 = absent, +127 / -127 = valid).
inline int8_t pack_tangent_sign_s8(const std::array<float, 3>& t, float sign = 1.0f) {
  const float len2 = t[0] * t[0] + t[1] * t[1] + t[2] * t[2];
  if (!(len2 > 1e-4f) || !std::isfinite(len2)) return 0;
  return (sign < 0.0f) ? int8_t(-127) : int8_t(127);
}

}  // namespace carview
