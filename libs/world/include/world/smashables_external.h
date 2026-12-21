// Guest-authoritative Havok smashable rigid-body sync types for SmashableWorld.
#pragma once

#include <array>
#include <cstdint>

#include "drive/vehicle.h"

namespace world {

struct ExternalSmashBody {
  uint32_t slot_id = 0u;
  int32_t global_index = -1;
  int32_t child_index = -1;
  int32_t render_model_member = -1;
  std::array<float, 3> pos{};
  drive::Quat rot{0.0, 0.0, 0.0, 1.0};
  std::array<float, 3> origin_pos{};
  float hide_radius = 1.6f;
  int16_t surface_type_index = -1;
  bool newly_broken = false;
  bool is_persistent = false;
};

}  // namespace world
