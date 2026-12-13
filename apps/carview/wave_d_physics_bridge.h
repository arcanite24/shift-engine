// Wave D Physics, Upgrade/Swap Catalog, Off-Road Surface, Checkpoint Gate,
// and Full-World Rewind Sidecar Bridge for Multi-Game Carview (FH2/FM3/FM4).
// Clean-room C++20; zero Vulkan/SDL dependencies.
#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "cars/shader_settings.h"
#include "drive/from_physics.h"
#include "drive/surface_types.h"
#include "runtime/open_world_traffic_host.h"
#include "screens/shell_host.h"
#include "shift/catalog/racing_catalog.h"
#include "titles/fh2/fh2_road_director.h"

namespace carview {

struct WaveDVehicleBuildDetails {
  std::array<float, 3> half_extents{0.92f, 0.65f, 2.20f};
  double offroad_front_grip = 1.0;
  double offroad_rear_grip = 1.0;
  double offroad_power = 1.0;
  double peak_hp = 0.0;
  int32_t performance_index = 0;
  size_t maxdata_spheres = 0;
  std::string drive_label = "RWD";
  bool loaded_from_db = false;
};

// Converts schema-adaptive catalog physics rows into libs/drive's VFS-friendly PhysicsRowInput.
drive::PhysicsRowInput catalog_rows_to_physics_input(const shift::catalog::CatalogCarPhysicsRows& rows);

// Converts MultiGameShell fitted upgrades & conversion swaps into catalog fitted-part selection.
shift::catalog::CatalogFittedParts shell_fitted_to_catalog_parts(const CarFittedUpgrades& fitted);

// Converts catalog upgrade/swap rows into MultiGameShell upgrade shop options.
std::vector<ShellUpgradeOption> catalog_upgrades_to_shell_options(const shift::catalog::CatalogCarUpgrades& upg);

// Builds true per-car drive::CarParams from gamedb.slt + <media>_maxdata.xml + fitted upgrades + tuning.
drive::CarParams build_vehicle_params_from_catalog(const shift::catalog::IRacingCatalog* catalog,
                                                   const shift::vfs::VirtualFileSystem& vfs,
                                                   std::string_view media_name, const CarFittedUpgrades* fitted,
                                                   const drive::MotorsportTuning* tuning,
                                                   std::array<float, 3>* out_half_extents = nullptr,
                                                   std::string* out_note = nullptr);

// Detailed variant returning off-road scales, PI, maxdata sphere count, and optional diagnostic log.
drive::CarParams build_vehicle_params_from_catalog_detailed(
    const shift::catalog::IRacingCatalog* catalog, const shift::vfs::VirtualFileSystem& vfs,
    std::string_view media_name, const CarFittedUpgrades* fitted, const drive::MotorsportTuning* tuning,
    double physics_hz, std::string_view log_badge, WaveDVehicleBuildDetails* out_details = nullptr,
    std::string* out_note = nullptr);

// Queries gamedb.slt upgrades & swaps for `media_name` and publishes them to MultiGameShell.
void populate_shell_upgrades_for_car(const shift::catalog::IRacingCatalog* catalog, std::string_view media_name,
                                     MultiGameShell& shell);

// Generates ordered anti-cut CheckpointGates from `line` (16 m street/circuit, 24 m cross-country).
void configure_race_director_checkpoints(race::RaceDirector& director, const race::IRacingLineProvider& line,
                                         bool is_cross_country);

// Syncs AI difficulty tier, bounded rubberbanding, and live per-racer pace multipliers onto all AI brains.
void sync_race_director_and_brains(race::RaceDirector& director,
                                   std::span<const std::unique_ptr<race::UnifiedSplineAiBrain>> brains,
                                   uint8_t ai_difficulty, bool rubberbanding);

// Loads retail surface IDs for telemetry; defaults are used only when XML is absent.
bool load_surface_table_from_vfs(const shift::vfs::VirtualFileSystem& vfs, drive::SurfacePhysicsTable& out);

// Applies persistent damage/wear and reports surface telemetry; native wheel contacts own surface physics.
void apply_offroad_surface_mods_to_vehicle(drive::Vehicle& vehicle, const drive::SurfacePhysicsTable& surface_table,
                                           const drive::ConsumablesState& consumables,
                                           const drive::HandlingPolicyConfig& policy,
                                           const drive::Vehicle::DamageMods& persistent_sim_damage,
                                           bool sim_damage_enabled, bool is_fh2, const traffic::Roads* fh2_roads,
                                           double offroad_front_grip, double offroad_rear_grip, double offroad_power,
                                           float* out_offroad_01 = nullptr, uint8_t* out_audio_surface = nullptr);

// Sidecar snapshot paired by timestamp with MultiCarRewindBuffer frames so Forza step-back Rewind
// restores RaceDirector, AI brains, Road AI, Physical H2H, Skill Chain, and Showcase elapsed time.
struct WaveDRewindSidecarEntry {
  double sim_time_s = 0.0;
  bool has_race_snapshot = false;
  race::RaceDirectorSnapshot race_snapshot{};
  std::vector<race::AiBrainSnapshot> brain_snapshots;
  OpenWorldTrafficHost::RewindSnapshot traffic_host{};
  H2hSnapshot h2h{};
  freeroam::SkillTracker::RewindSnapshot skill_chain{};
  double showcase_elapsed_s = 0.0;
  double ui_race_clock_s = 0.0;
  double ui_lap_clock_s = 0.0;
  bool ui_crossed_start_line = false;
  void capture_race_ui(double race_s, double lap_s, bool crossed) {
    ui_race_clock_s = race_s, ui_lap_clock_s = lap_s, ui_crossed_start_line = crossed;
  }
  void restore_race_ui(double& race_s, double& lap_s, bool& crossed) const {
    race_s = ui_race_clock_s, lap_s = ui_lap_clock_s, crossed = ui_crossed_start_line;
  }
};

inline cars::PaintFinish paint_finish_for_slot_tab(int tab) {
  constexpr std::array finishes{cars::PaintFinish::kNormal, cars::PaintFinish::kMetallic, cars::PaintFinish::kMatte,
                                cars::PaintFinish::kTwoTone, cars::PaintFinish::kMetallic};
  return finishes[size_t(std::clamp(tab, 0, 4))];
}

class WaveDRewindSidecarRing {
 public:
  void clear();
  void record(double sim_time_s, WaveDRewindSidecarEntry entry);
  void capture_pre_rewind(WaveDRewindSidecarEntry entry);
  void truncate_after(double sim_time_s);

  const WaveDRewindSidecarEntry* find_nearest(double sim_time_s) const;
  const WaveDRewindSidecarEntry* pre_rewind() const { return has_pre_rewind_ ? &pre_rewind_ : nullptr; }

 private:
  std::deque<WaveDRewindSidecarEntry> entries_;
  bool has_pre_rewind_ = false;
  WaveDRewindSidecarEntry pre_rewind_{};
};

}  // namespace carview
