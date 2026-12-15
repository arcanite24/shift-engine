// Shared title-agnostic vehicle damage (drive::CarDamageState) and road-centerline
// SafeReset over world::ICollisionWorld + traffic::Roads for GameSession.
#pragma once

#include <cstddef>
#include <vector>

#include "drive/damage.h"
#include "drive/vehicle.h"
#include "runtime/driving_assists.h"

namespace traffic {
class Roads;
}
namespace world {
class ICollisionWorld;
}

namespace carview {

class SessionDamageHost {
 public:
  void resize(size_t car_count, DamageMode mode = DamageMode::kCosmetic);
  void set_mode(DamageMode mode);
  void repair_all();
  void repair_car(size_t index);

  // Processes vehicle-vs-vehicle contacts and updates visual CarDamageState + simulation DamageMods.
  void apply_car_contacts(const std::vector<drive::CarContactEvent>& contacts,
                          const std::vector<std::unique_ptr<drive::Vehicle>>& vehicles, DamageMode mode,
                          double sim_time_s, std::vector<drive::Vehicle::DamageMods>& out_sim_mods);

  // Advances environmental dirt/wear/sputter for one fixed physics step.
  void step_player(double dt_s, const drive::Vehicle& vehicle, bool offroad, DamageMode mode,
                   drive::Vehicle::DamageMods& out_sim_mods);

  // Aggregate visual scratch/dent intensity [0..1] for shaders/HUD.
  float visual_damage_factor(size_t index) const;
  const drive::CarDamageState* state(size_t index) const;
  drive::CarDamageState* state_mut(size_t index);
  size_t count() const { return states_.size(); }

 private:
  std::vector<drive::CarDamageState> states_;
};

// Places `vehicle` onto the nearest clear road centerline using progressive
// 60 -> 250 -> 600 m search with slope & 8-ray clearance verification, falling
// back cleanly to `(fallback_pos, fallback_heading)` on void drops or circuit tracks.
bool place_vehicle_on_safe_road(const world::ICollisionWorld* collision, const traffic::Roads* roads,
                                drive::Vehicle& vehicle, const drive::Vec3& fallback_pos, double fallback_heading,
                                double* out_distance = nullptr);

}  // namespace carview
