// FM4 world-life policy helpers (surface physics table & circuit title rules).
#pragma once

#include <string_view>

#include "drive/surface_types.h"

namespace shift::forzatech_render {

bool is_circuit_world_life_title(std::string_view game_id);
drive::SurfacePhysicsTable select_world_life_surface_table(std::string_view game_id);

}  // namespace shift::forzatech_render
