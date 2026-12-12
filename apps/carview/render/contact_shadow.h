#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "drive/vehicle.h"

namespace carview {

struct ContactShadowPush {
  float model[16]{};
  float params[4]{};
  float wheels_uv[4]{};
  float edge_height[8]{};
};
static_assert(sizeof(ContactShadowPush) == 128);

// Sample the receiver at the centre and at the perimeter of the player's
// footprint. Keep the wheel plane over missing terrain or a different deck.
inline void fit_contact_shadow(ContactShadowPush& push, const drive::Ground& ground, const float* world,
                               const double* origin, bool player, float& strength, float& clearance) {
  constexpr float lift = 0.032f;
  constexpr float probe_height = 0.65f;
  auto* m = push.model;
  const auto sample = [&](int u, int v, float& height) {
    const float x = m[12] - world[12] + u * m[0] + v * m[8];
    const float y = m[13] - world[13] + u * m[1] + v * m[9];
    const float z = m[14] - world[14] + u * m[2] + v * m[10];
    const auto axis = [&](int i) { return world[i] * x + world[i + 1] * y + world[i + 2] * z; };
    const drive::Vec3 from{origin[0] + axis(0), axis(4) + probe_height, origin[1] + axis(8)};
    drive::Hit hit;
    if (!ground.raycast(from, {0, -1, 0}, 12.0, hit)) return false;
    height = probe_height - float(hit.distance) + lift;
    return true;
  };
  float center = 0.0f;
  if (!sample(0, 0, center)) return;
  const float airborne = std::clamp((-center - 0.05f) / 0.80f, 0.0f, 1.0f);
  strength *= 1.0f - airborne * airborne * (3.0f - 2.0f * airborne);
  clearance = std::clamp(clearance + airborne * 0.75f, 0.0f, 1.0f);
  if (!player || strength <= 0.005f) return;

  constexpr int ring[8][2] = {{-1, -1}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}};
  for (int i = 0; i < 8; ++i) {
    float edge = 0.0f;
    if (sample(ring[i][0], ring[i][1], edge) && std::fabs(edge - center) <= probe_height)
      push.edge_height[i] = edge - center;
  }
  for (int i = 0; i < 3; ++i) {
    m[12 + i] += center * world[4 + i];
    m[4 + i] = world[4 + i];
  }
}

}  // namespace carview
