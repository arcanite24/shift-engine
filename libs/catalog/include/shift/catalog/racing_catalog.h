// Schema-adaptive racing catalog and in-memory SQLite overlay merger.
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "data/event_restrictions.h"
#include "forzatech360/layout.h"
#include "shift/vfs/vfs.h"
struct sqlite3;
namespace shift::catalog {
// Disengaged values are absent or non-finite; zero offsets, colours and angles are valid.
struct CatalogCarVisualGeometry {
  std::string wheel_media;
  std::array<std::optional<float>, 2> tyre_width_mm{}, tyre_aspect{}, rim_inches{}, ride_height{};
  std::array<std::optional<uint32_t>, 2> caliper_rgb{};
  std::array<std::optional<float>, 2> caliper_angle{}, track_outer{}, track_offset{};
  std::optional<float> wheelbase, bottom_center_wheelbase_pos_y, brake_draw_offset;
  std::array<std::array<float, 3>, 10> part_positions{};  // LF=5, RF=6, RR=7, LR=8, seat=9; +Z forward.
  std::array<bool, 10> has_part_position{};
};
struct CatalogMake {
  int64_t id = 0;
  std::string display_name;
  std::string manufacturer_code;
  int64_t country_id = 0;
  std::string icon_path;
};
struct CatalogCar {
  int64_t id = 0;
  int64_t make_id = 0;
  int32_t year = 0;
  std::string display_name;
  std::string model_short;
  std::string media_name;
  int32_t class_id = 0;
  int32_t base_cost = 0;
  int32_t performance_index = 0;
  int32_t drive_type_id = 0;
  int32_t engine_placement_id = 1;  // 1=Front, 2=Mid, 3=Rear (Data_Car.EnginePlacementID)
  int32_t region_id = 0;
  int32_t country_id = 0;
  int64_t stock_wheel_id = 0;
  int64_t gauge_id = 0;
  double curb_weight = 0.0;
  bool selectable = true;
  bool drivable = true;
  bool unicorn = false;
  bool barn_find = false;
  bool has_livery = false;
  bool race_livery = false;
  std::array<float, 5> ratings_0_10{0.0f, 0.0f, 0.0f, 0.0f, 0.0f};  // Speed, Handling, Accel, Launch, Braking
  bool has_ratings = false;
  int32_t cylinder_count = 0;  // 4, 5, 6, 8, 10, 12, 16, 2/3 (rotary), 0=unknown
  bool is_rotary = false;
  char aspiration_code = 'N';  // 'N'=Natural, 'T'=Turbo, 'S'=Supercharged
  std::array<float, 3> oem_paint_rgb{0.82f, 0.14f, 0.12f};
  bool has_oem_paint = false;
  bool oem_paint_metallic = true;
};
struct CatalogPaintSwatch {
  std::array<float, 3> rgb{0.82f, 0.14f, 0.12f};
  bool metallic = true;
  int32_t sequence = 0;
  std::string base_texture;
  bool has_stripe = false;
  std::array<float, 3> stripe_rgb{};
};
struct CatalogCarPhysics {
  int64_t car_id = 0;
  double mass_kg = 0.0;
  double weight_dist_front = 0.52;
  int32_t drive_type = 1;  // 0=FWD, 1=RWD, 2=AWD
  double peak_power_kw = 0.0;
  double peak_torque_nm = 0.0;
  double idle_rpm = 900.0;
  double redline_rpm = 7200.0;
  double rev_limit_rpm = 7550.0;
  int32_t num_gears = 6;
  double final_drive = 3.70;
  std::vector<double> gear_ratios;
  double drag_coeff = 0.32;
  double frontal_area_m2 = 2.05;
  double front_downforce_n = 0.0;
  double rear_downforce_n = 0.0;
  double offroad_power_scale = 1.0;
  double offroad_front_grip_scale = 1.0;
  double offroad_rear_grip_scale = 1.0;
  double tyre_grip_scale = 1.0;
  bool loaded_from_db = false;
};
enum class UpgradeCategory : int32_t {
  kEngine = 0,
  kExhaust,
  kIntake,
  kAspiration,
  kTurbo,
  kBrakes,
  kSuspension,
  kAntiRollBars,
  kWeightReduction,
  kTires,
  kTransmission,
  kDifferential,
  kClutch,
  kAero,
  kEngineSwap,
  kDrivetrainSwap,
  kAspirationSwap,
};
const char* upgrade_category_name(UpgradeCategory category) noexcept;
enum class DrivetrainSwapKind : int32_t { kStock = 0, kFWD = 1, kRWD = 2, kAWD = 3 };
enum class AspirationSwapKind : int32_t {
  kStock = 0,
  kNaturallyAspirated = 1,
  kSingleTurbo = 2,
  kTwinTurbo = 3,
  kQuadTurbo = 4,
  kSuperchargerDSC = 5,
  kSuperchargerCSC = 6,
};
struct CatalogFittedParts {
  std::map<UpgradeCategory, int32_t> levels;
  std::map<UpgradeCategory, int64_t> part_ids;
  std::map<std::string, int64_t> table_part_ids;
  int64_t engine_swap_id = 0;
  int64_t drivetrain_swap_id = 0;
  int64_t aspiration_swap_id = 0;
  int32_t level_of(UpgradeCategory cat) const {
    auto it = levels.find(cat);
    return it == levels.end() ? 0 : it->second;
  }
  void set_level(UpgradeCategory cat, int32_t level) { levels[cat] = level; }
  void set_part(UpgradeCategory cat, int64_t part_id) { part_ids[cat] = part_id; }
  bool is_stock() const {
    if (engine_swap_id != 0 || drivetrain_swap_id != 0 || aspiration_swap_id != 0) return false;
    for (const auto& [_, lvl] : levels) {
      if (lvl != 0) return false;
    }
    for (const auto& [_, pid] : part_ids) {
      if (pid != 0) return false;
    }
    return table_part_ids.empty();
  }
};
struct CatalogCarPhysicsRows {
  int64_t car_id = 0;
  std::string media_name;
  std::string display_name;
  int64_t active_engine_id = 0;
  int64_t active_drivetrain_id = 0;
  int64_t active_body_id = 0;
  bool loaded_from_db = false;
  bool has_rally_upgrades = false;
  std::string tire_brand_name;
  std::vector<std::string> tables_loaded;
  double curb_mass_kg = 1400.0;
  double stock_mass_kg = 1400.0;
  double weight_dist_front = 0.52;
  double cog_height_m = 0.48;
  double wheelbase_m = 2.65;
  double front_track_width_m = 1.56;
  double rear_track_width_m = 1.56;
  double chassis_stiffness_scale = 1.0;
  double front_tire_width_mm = 225.0;
  double front_tire_aspect = 45.0;
  double front_rim_diameter_in = 17.0;
  double rear_tire_width_mm = 245.0;
  double rear_tire_aspect = 40.0;
  double rear_rim_diameter_in = 17.0;
  double tire_grip_scale = 1.0;
  double offroad_grip_scale = 1.0;
  double offroad_power_scale = 1.0;
  double peak_power_kw = 180.0;
  double peak_torque_nm = 280.0;
  double idle_rpm = 900.0;
  double peak_torque_rpm = 4500.0;
  double peak_power_rpm = 6500.0;
  double redline_rpm = 7200.0;
  double rev_limit_rpm = 7550.0;
  double torque_scale = 1.0;
  double boost_max_psi = 0.0;
  double boost_scale_max = 1.0;
  char aspiration_code = 'N';      // 'N'=NA, 'T'=Turbo, 'S'=Supercharged
  int32_t aspiration_type_id = 1;  // 1=NA, 2=SingleTurbo, 3=TwinTurbo, 4=QuadTurbo, 5=DSC, 6=CSC
  int32_t cylinder_count = 0;
  double displacement_cc = 0.0;
  double engine_inertia = 0.20;
  int32_t drivetrain_layout = 1;  // 0=FWD, 1=RWD, 2=AWD
  double awd_rear_torque_split = 0.50;
  int32_t num_gears = 6;
  double final_drive = 3.70;
  std::array<double, 9> gear_ratios{-3.20, 3.42, 2.18, 1.54, 1.18, 0.94, 0.76, 0.0, 0.0};
  double gear_shift_time_s = 0.16;
  double clutch_max_torque_nm = 550.0;
  double diff_front_accel_lock = 0.0;
  double diff_front_decel_lock = 0.0;
  double diff_rear_accel_lock = 0.0;
  double diff_rear_decel_lock = 0.0;
  double diff_center_lock = 0.0;
  double drag_cd = 0.32;
  double frontal_area_m2 = 2.05;
  double front_downforce_n = 0.0;
  double rear_downforce_n = 0.0;
  double front_aero_adjustable_max_n = 0.0;
  double rear_aero_adjustable_max_n = 0.0;
  double brake_bias_front = 0.55;
  double brake_torque_nm = 3200.0;
  double brake_torque_slider = 0.50;
  double brake_friction_scale = 1.0;
  double front_spring_rate_n_per_m = 45000.0;
  double rear_spring_rate_n_per_m = 48000.0;
  double front_damper_bump = 3500.0;
  double rear_damper_bump = 3600.0;
  double front_damper_rebound = 5200.0;
  double rear_damper_rebound = 5400.0;
  double front_arb_stiffness = 18000.0;
  double rear_arb_stiffness = 16000.0;
  double front_ride_height_m = 0.16;
  double rear_ride_height_m = 0.17;
  int32_t stock_pi = 0;
  int32_t performance_index = 0;
  int32_t class_id = 0;
  std::map<std::string, double> values;
  std::map<std::string, std::vector<double>> curves;
  bool has_value(const std::string& key) const { return values.count(key) != 0; }
  double get_value(const std::string& key, double fallback = 0.0) const {
    auto it = values.find(key);
    return it == values.end() ? fallback : it->second;
  }
  const std::vector<double>* curve(const std::string& name) const {
    auto it = curves.find(name);
    return it == curves.end() ? nullptr : &it->second;
  }
  std::vector<double> forward_gear_ratios() const;
  CatalogCarPhysics to_summary() const;
};
struct CatalogUpgradeOption {
  UpgradeCategory category = UpgradeCategory::kEngine;
  int32_t level = 0;  // 0=Stock, 1=Street, 2=Sport, 3=Race, 4=Rally, or swap ID
  int64_t part_id = 0;
  std::string table_name;
  std::string label;
  int32_t price_cr = 0;
  double mass_delta_kg = 0.0;
  double power_scale = 1.0;
  double torque_scale = 1.0;
  double grip_scale = 1.0;
  double brake_scale = 1.0;
  double downforce_delta_n = 0.0;
  std::optional<int32_t> drivetrain_override;  // 0=FWD, 1=RWD, 2=AWD
  std::optional<int64_t> swap_engine_id;
  std::optional<int32_t> aspiration_override;  // AspirationSwapKind value (1..6)
  int32_t pi_delta = 0;
  bool is_stock = false;
  bool from_db = false;
};
struct CatalogCarUpgrades {
  int64_t car_id = 0;
  std::string media_name;
  int32_t stock_pi = 0;
  std::vector<CatalogUpgradeOption> options;
  std::vector<CatalogUpgradeOption> options_for(UpgradeCategory category) const {
    std::vector<CatalogUpgradeOption> out;
    for (const auto& opt : options) {
      if (opt.category == category) out.push_back(opt);
    }
    return out;
  }
};
struct CatalogTrack {
  int64_t id = 0;
  int32_t route_id = 0;
  std::string display_name;
  std::string short_name;
  std::string media_name;
  int32_t ribbon_index = 0;
  int32_t reverse_index = -1;
  double length_meters = 0.0;
  bool active = true;
  bool is_homespace = false;
  bool is_reverse = false;
};
struct CatalogEvent {
  int64_t id = 0;
  std::string name;
  int32_t level = 0;
  int32_t career_type_id = 0;
  int32_t number_of_races = 1;
  int32_t number_of_drivers = 8;
  int32_t cash_prize = 0;
  int32_t target_class = 0;
  bool is_dlc = false;
  shift::data::EventRestrictions restrictions;
};
struct CatalogSchemaInfo {
  std::string detected_profile = "unknown";  // "fh1", "fh2", "fm3", "fm4", "generic"
  size_t table_count = 0;
  bool has_road_trips = false;
  bool has_perks = false;
  bool has_digital_gauges = false;
  bool has_champ_series = false;
  bool has_event_buckets = false;
  size_t restriction_rows_total = 0;
  size_t restriction_rows_decoded = 0;
  std::vector<std::string> patches_applied;
};
class IRacingCatalog {
 public:
  virtual ~IRacingCatalog() = default;
  virtual const CatalogSchemaInfo& schema_info() const = 0;
  virtual const std::vector<CatalogMake>& makes() const = 0;
  virtual const std::vector<CatalogCar>& cars() const = 0;
  virtual const std::vector<CatalogTrack>& tracks() const = 0;
  virtual const std::vector<CatalogEvent>& events() const = 0;
  virtual const CatalogCar* find_car(int64_t id) const = 0;
  virtual const CatalogCar* find_car_by_media(std::string_view media_name) const = 0;
  virtual const CatalogMake* find_make(int64_t id) const = 0;
  virtual const CatalogTrack* find_track(int64_t id) const = 0;
  virtual CatalogCarPhysics query_car_physics(int64_t /*car_id*/) const { return {}; }
  virtual bool query_car_visual_geometry(int64_t /*car_id*/, CatalogCarVisualGeometry& /*out*/) const { return false; }
  virtual std::vector<CatalogPaintSwatch> query_car_oem_paints(int64_t /*car_id*/) const { return {}; }
  virtual bool query_car_physics_rows(int64_t /*car_id*/, const CatalogFittedParts& /*fitted*/,
                                      CatalogCarPhysicsRows& /*out*/, std::string* /*error*/ = nullptr) const {
    return false;
  }
  virtual bool query_car_physics_rows(std::string_view /*media_name*/, const CatalogFittedParts& /*fitted*/,
                                      CatalogCarPhysicsRows& /*out*/, std::string* /*error*/ = nullptr) const {
    return false;
  }
  virtual bool query_car_upgrades(int64_t, CatalogCarUpgrades&, std::string* = nullptr) const { return false; }
  virtual bool query_car_upgrades(std::string_view, CatalogCarUpgrades&, std::string* = nullptr) const { return false; }
  virtual sqlite3* visual_database() const { return nullptr; }
};
class ForzaSqliteCatalog final : public IRacingCatalog {
 public:
  ForzaSqliteCatalog();
  ~ForzaSqliteCatalog() override;
  ForzaSqliteCatalog(const ForzaSqliteCatalog&) = delete;
  ForzaSqliteCatalog& operator=(const ForzaSqliteCatalog&) = delete;
  bool open_bytes(std::span<const uint8_t> db_bytes, std::string_view profile_hint = {}, std::string* error = nullptr);
  bool open_file(const std::filesystem::path& db_path, std::string_view profile_hint = {},
                 std::string* error = nullptr);
  bool load_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const ft360::Forza360Layout& layout,
                     std::string* error = nullptr);
  bool apply_merge_sqlite(std::span<const uint8_t> merge_bytes, std::string_view origin_label,
                          std::string* error = nullptr, bool auto_refresh = true);
  bool apply_sql_patch(std::string_view sql_text, std::string_view origin_label, std::string* error = nullptr,
                       bool auto_refresh = true);
  bool refresh(std::string* error = nullptr);
  bool has_table(std::string_view table_name) const;
  bool has_column(std::string_view table_name, std::string_view column_name) const;
  std::vector<std::string> table_names() const;
  const CatalogSchemaInfo& schema_info() const override { return schema_; }
  const std::vector<CatalogMake>& makes() const override { return makes_; }
  const std::vector<CatalogCar>& cars() const override { return cars_; }
  const std::vector<CatalogTrack>& tracks() const override { return tracks_; }
  const std::vector<CatalogEvent>& events() const override { return events_; }
  const CatalogCar* find_car(int64_t id) const override;
  const CatalogCar* find_car_by_media(std::string_view media_name) const override;
  const CatalogMake* find_make(int64_t id) const override;
  const CatalogTrack* find_track(int64_t id) const override;
  CatalogCarPhysics query_car_physics(int64_t car_id) const override;
  bool query_car_visual_geometry(int64_t car_id, CatalogCarVisualGeometry& out) const override;
  std::vector<CatalogPaintSwatch> query_car_oem_paints(int64_t car_id) const override;
  bool query_car_physics_rows(int64_t car_id, const CatalogFittedParts& fitted, CatalogCarPhysicsRows& out,
                              std::string* error = nullptr) const override;
  bool query_car_physics_rows(std::string_view media_name, const CatalogFittedParts& fitted, CatalogCarPhysicsRows& out,
                              std::string* error = nullptr) const override;
  bool query_car_upgrades(int64_t car_id, CatalogCarUpgrades& out, std::string* error = nullptr) const override;
  bool query_car_upgrades(std::string_view media_name, CatalogCarUpgrades& out,
                          std::string* error = nullptr) const override;
  sqlite3* visual_database() const override;

 private:
  void enrich_car_metadata();
  struct SqliteState;
  std::unique_ptr<SqliteState> state_;
  std::string profile_hint_;
  CatalogSchemaInfo schema_;
  std::vector<CatalogMake> makes_;
  std::vector<CatalogCar> cars_;
  std::vector<CatalogTrack> tracks_;
  std::vector<CatalogEvent> events_;
  std::unordered_map<int64_t, size_t> car_by_id_;
  std::unordered_map<std::string, size_t> car_by_media_;
  std::unordered_map<int64_t, size_t> make_by_id_;
  std::unordered_map<int64_t, size_t> track_by_id_;
};
}  // namespace shift::catalog
