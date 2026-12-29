// SQLite loaders for FH1 single-player upgrade part catalogs and vehicle
// physics lookup tables (`List_Upgrade*`, `List_*Physics`, `List_Tire*`, etc.).
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

struct sqlite3;

namespace fh1 {

enum class UpgradePartCategory : uint8_t {
  kEngineFlywheel = 0,
  kDrivetrainDriveline,
  kDrivetrainClutch,
  kEngineIntake,
  kEngineCamshaft,
  kDrivetrainDifferential,
  kEngineValves,
  kEngineOilCooling,
  kEngineIgnition,
  kBrakes,
  kEngineExhaust,
  kEngineFuelSystem,
  kAntiSwayRear,
  kAntiSwayFront,
  kEngineIntercooler,
  kEnginePistonsCompression,
  kEngineManifold,
  kEngineTurboSingle,
  kEngineTurboTwin,
  kEngineRestrictorPlate,
};

struct UpgradePartRow {
  UpgradePartCategory category = UpgradePartCategory::kEngineFlywheel;
  int32_t id = 0;
  int32_t owner_id = 0;  // EngineID, DrivetrainID, or Ordinal
  int32_t level = 0;
  bool is_stock = false;
  int32_t manufacturer_id = 0;
  float mass_diff = 0.0f;
  int32_t price = 0;
  float primary_param = 0.0f;  // TorqueScale, MomentInertia, ClutchMaxTorque, MaxScale, or AntiSwayPhysicsID
};

struct SpringDamperPhysicsRow {
  int32_t id = 0;
  int32_t ordinal = 0;
  int32_t suspension_physics_type_id = 0;
  float def_ride_height = 0.0f;
  float min_ride_height = 0.0f;
  float max_ride_height = 0.0f;
  float def_spring_rate = 0.0f;
};

struct AntiSwayPhysicsRow {
  int32_t id = 0;
  int32_t ordinal = 0;
  float def_stiffness = 0.0f;
  float min_stiffness = 0.0f;
  float max_stiffness = 0.0f;
  float damping = 0.0f;
};

struct CurveSummaryRow {
  int32_t id = 0;
  int32_t num_values = 0;
  float scale = 1.0f;
  float first_val = 0.0f;
};

struct AeroPhysicsRow {
  int32_t id = 0;
  float default_slider = 0.0f;
  float drag0 = 0.0f;
  float downforce0 = 0.0f;
  float drag1 = 0.0f;
  float downforce1 = 0.0f;
};

struct PartAttributeRow {
  int32_t id = 0;
  int32_t manufacturer_id = 0;
  int32_t price = 0;
  float mass = 0.0f;
  float drag_scale = 1.0f;
  float wind_instability_scale = 1.0f;
};

struct TireCompoundPhysicsRow {
  int32_t id = 0;
  std::string display_name;
  float lat_friction_scale = 1.0f;
  float long_brake_scale = 1.0f;
  float wet_friction_scale = 1.0f;
};

struct TireMultiCurveRow {
  int32_t id = 0;
  float max_slip = 0.0f;
  float min_load = 0.0f;
  float max_load = 0.0f;
  int32_t curve0_id = 0;
  int32_t curve1_id = 0;
};

struct TireModFrictionRow {
  int32_t ordinal = 0;
  float front_scale = 1.0f;
  float rear_scale = 1.0f;
};

struct ComboTireBrandCompoundRow {
  int32_t id = 0;
  int32_t brand_id = 0;
  int32_t compound_id = 0;
  float price_scale = 1.0f;
  float friction_scale = 1.0f;
};

struct ComboEngineRow {
  int32_t id = 0;
  int32_t ordinal = 0;
  int32_t engine_id = 0;
  bool stock = false;
};

struct BackfireLevelRow {
  int32_t exhaust_level = 0;
  int32_t cam_level = 0;
  int32_t backfire_level = 0;
};

struct PowertrainRow {
  int32_t id = 0;
  int32_t drivetrain_id = 0;
  int32_t engine_placement_id = 0;
  std::string icon_path;
};

struct AutoSteerOverrideRow {
  int32_t id = 0;
  float stm_slip_min = 0.0f;
  float stm_slip_max = 0.0f;
  float auto_stm_slip_min = 0.0f;
  float auto_stm_slip_max = 0.0f;
};

struct DamageDiffSettingRow {
  int32_t damage_diff = 0;
  bool allow_rollover_human = false;
  bool allow_rollover_ai = false;
  bool allow_detach_wheel_human = false;
  bool allow_detach_wheel_ai = false;
};

struct LookupNameRow {
  int32_t id = 0;
  std::string name;
  std::string extra;
};

struct DbUpgradeCatalog {
  std::vector<UpgradePartRow> upgrade_parts;
  std::vector<SpringDamperPhysicsRow> spring_damper_physics;
  std::vector<AntiSwayPhysicsRow> anti_sway_physics;
  std::vector<CurveSummaryRow> torque_curves;
  std::vector<AeroPhysicsRow> aero_physics;
  std::vector<PartAttributeRow> part_attributes;
  std::vector<TireCompoundPhysicsRow> tire_compounds;
  std::vector<CurveSummaryRow> tire_affect_curves;
  std::vector<CurveSummaryRow> tire_friction_curves;
  std::vector<TireMultiCurveRow> tire_friction_multi_curves;
  std::vector<TireModFrictionRow> tire_mod_friction_scales;
  std::vector<ComboTireBrandCompoundRow> combo_tire_brand_compounds;
  std::vector<ComboEngineRow> combo_engines;
  std::vector<BackfireLevelRow> backfire_levels;
  std::vector<PowertrainRow> powertrains;
  std::vector<AutoSteerOverrideRow> auto_steer_overrides;
  std::vector<DamageDiffSettingRow> damage_diff_settings;
  std::vector<int32_t> car_pi_overrides;
  std::vector<LookupNameRow> aspirations;
  std::vector<LookupNameRow> shift_systems;
  std::vector<LookupNameRow> suspension_types;
  std::vector<LookupNameRow> brake_types;
  std::vector<LookupNameRow> variable_timings;
  std::vector<LookupNameRow> material_types;
  std::vector<LookupNameRow> suspension_physics_types;
  std::vector<LookupNameRow> car_types;
  std::vector<LookupNameRow> family_specials;
  std::vector<LookupNameRow> upgrade_areas;
  std::vector<LookupNameRow> unlock_states;
  std::vector<std::pair<int32_t, int32_t>> car_upgrade_exceptions;
  std::vector<std::pair<int32_t, int32_t>> car_list_filters;

  void merge_from(const DbUpgradeCatalog& overlay);
};

struct StockEngineAudioLevels {
  int32_t intake_level = 0;
  int32_t exhaust_level = 0;
  int32_t cam_level = 0;
};

bool load_db_upgrade_catalog(sqlite3* db, DbUpgradeCatalog& out, std::string* error = nullptr);
size_t count_upgrade_parts_in_category(const DbUpgradeCatalog& cat, UpgradePartCategory category);
bool load_stock_engine_audio_levels_from_sqlite_bytes(std::span<const uint8_t> db_bytes,
                                                      std::unordered_map<std::string, StockEngineAudioLevels>& out,
                                                      std::string* error = nullptr);

}  // namespace fh1
