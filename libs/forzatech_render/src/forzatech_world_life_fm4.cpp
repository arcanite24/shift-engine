// FM4 world-life policy helpers (surface physics table & circuit title rules).
#include "forzatech_world_life_fm4.h"

#include "shift/core/string_utils.h"

namespace shift::forzatech_render {

bool is_circuit_world_life_title(std::string_view game_id) {
  const std::string lo = shift::core::lower_ascii(game_id);
  return lo == "fm3" || lo == "fm4";
}

drive::SurfacePhysicsTable select_world_life_surface_table(std::string_view game_id) {
  if (is_circuit_world_life_title(game_id)) return drive::SurfacePhysicsTable::make_fm3_defaults();
  return drive::SurfacePhysicsTable::make_fh2_offroad_defaults();
}

}  // namespace shift::forzatech_render
