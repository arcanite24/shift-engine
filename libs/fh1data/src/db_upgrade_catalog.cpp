#include "fh1data/db_upgrade_catalog.h"

#include <sqlite3.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <string_view>

namespace fh1 {
namespace {

struct StmtDeleter {
  void operator()(sqlite3_stmt* s) const {
    if (s) sqlite3_finalize(s);
  }
};
using UniqueStmt = std::unique_ptr<sqlite3_stmt, StmtDeleter>;

bool fail(std::string* error, std::string_view msg) {
  if (error) *error = std::string(msg);
  return false;
}

bool table_exists(sqlite3* db, const char* name, std::string* error) {
  static constexpr const char* kSql = "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = ?1 LIMIT 1";
  sqlite3_stmt* raw = nullptr;
  if (sqlite3_prepare_v2(db, kSql, -1, &raw, nullptr) != SQLITE_OK) return fail(error, sqlite3_errmsg(db));
  UniqueStmt stmt(raw);
  sqlite3_bind_text(stmt.get(), 1, name, -1, SQLITE_STATIC);
  return sqlite3_step(stmt.get()) == SQLITE_ROW;
}

bool prepare(sqlite3* db, const char* sql, UniqueStmt& out, std::string* error) {
  sqlite3_stmt* raw = nullptr;
  if (sqlite3_prepare_v2(db, sql, -1, &raw, nullptr) != SQLITE_OK) return fail(error, sqlite3_errmsg(db));
  out.reset(raw);
  return true;
}

std::string text_col(sqlite3_stmt* stmt, int idx) {
  const unsigned char* raw = sqlite3_column_text(stmt, idx);
  return raw ? reinterpret_cast<const char*>(raw) : std::string{};
}

bool load_part_table(sqlite3* db, const char* table, const char* sql, UpgradePartCategory cat,
                     std::vector<UpgradePartRow>& out, std::string* error) {
  if (!table_exists(db, table, error)) return true;
  UniqueStmt s;
  if (!prepare(db, sql, s, error)) return false;
  int rc = SQLITE_OK;
  while ((rc = sqlite3_step(s.get())) == SQLITE_ROW) {
    sqlite3_stmt* st = s.get();
    out.push_back({cat, sqlite3_column_int(st, 0), sqlite3_column_int(st, 1), sqlite3_column_int(st, 2),
                   sqlite3_column_int(st, 3) != 0, sqlite3_column_int(st, 4),
                   static_cast<float>(sqlite3_column_double(st, 5)), sqlite3_column_int(st, 6),
                   static_cast<float>(sqlite3_column_double(st, 7))});
  }
  return rc == SQLITE_DONE ? true : fail(error, sqlite3_errmsg(db));
}

bool load_upgrade_part_tables(sqlite3* db, std::vector<UpgradePartRow>& out, std::string* error) {
  struct Spec {
    const char* table;
    const char* sql;
    UpgradePartCategory cat;
  };
  static constexpr Spec kSpecs[] = {
      {"List_UpgradeEngineFlywheel",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerId, MassDiff, Price, MomentInertia "
       "FROM List_UpgradeEngineFlywheel ORDER BY Id",
       UpgradePartCategory::kEngineFlywheel},
      {"List_UpgradeDrivetrainDriveline",
       "SELECT Id, DrivetrainId, Level, IsStock, ManufacturerID, MassDiff, Price, MomentInertia "
       "FROM List_UpgradeDrivetrainDriveline ORDER BY Id",
       UpgradePartCategory::kDrivetrainDriveline},
      {"List_UpgradeDrivetrainClutch",
       "SELECT Id, DrivetrainID, Level, IsStock, ManufacturerID, MassDiff, Price, ClutchMaxTorque "
       "FROM List_UpgradeDrivetrainClutch ORDER BY Id",
       UpgradePartCategory::kDrivetrainClutch},
      {"List_UpgradeEngineIntake",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, TorqueScale "
       "FROM List_UpgradeEngineIntake ORDER BY Id",
       UpgradePartCategory::kEngineIntake},
      {"List_UpgradeEngineCamshaft",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, RedlineRPM "
       "FROM List_UpgradeEngineCamshaft ORDER BY Id",
       UpgradePartCategory::kEngineCamshaft},
      {"List_UpgradeDrivetrainDifferential",
       "SELECT Id, DrivetrainID, Level, IsStock, ManufacturerID, MassDiff, Price, FrontLimitedSlipTorqueAccel "
       "FROM List_UpgradeDrivetrainDifferential ORDER BY Id",
       UpgradePartCategory::kDrivetrainDifferential},
      {"List_UpgradeEngineValves",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, TorqueScale "
       "FROM List_UpgradeEngineValves ORDER BY Id",
       UpgradePartCategory::kEngineValves},
      {"List_UpgradeEngineOilCooling",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, TorqueScale "
       "FROM List_UpgradeEngineOilCooling ORDER BY Id",
       UpgradePartCategory::kEngineOilCooling},
      {"List_UpgradeEngineIgnition",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, TorqueScale "
       "FROM List_UpgradeEngineIgnition ORDER BY Id",
       UpgradePartCategory::kEngineIgnition},
      {"List_UpgradeBrakes",
       "SELECT Id, Ordinal, Level, IsStock, ManufacturerID, MassDiff, Price, FrontBrakeSize "
       "FROM List_UpgradeBrakes ORDER BY Id",
       UpgradePartCategory::kBrakes},
      {"List_UpgradeEngineExhaust",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, TorqueScale "
       "FROM List_UpgradeEngineExhaust ORDER BY Id",
       UpgradePartCategory::kEngineExhaust},
      {"List_UpgradeEngineFuelSystem",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, TorqueScale "
       "FROM List_UpgradeEngineFuelSystem ORDER BY Id",
       UpgradePartCategory::kEngineFuelSystem},
      {"List_UpgradeAntiSwayRear",
       "SELECT Id, Ordinal, Level, IsStock, ManufacturerID, MassDiff, Price, AntiSwayPhysicsID "
       "FROM List_UpgradeAntiSwayRear ORDER BY Id",
       UpgradePartCategory::kAntiSwayRear},
      {"List_UpgradeAntiSwayFront",
       "SELECT Id, Ordinal, Level, IsStock, ManufacturerID, MassDiff, Price, AntiSwayPhysicsID "
       "FROM List_UpgradeAntiSwayFront ORDER BY Id",
       UpgradePartCategory::kAntiSwayFront},
      {"List_UpgradeEngineIntercooler",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, MaxScaleScale "
       "FROM List_UpgradeEngineIntercooler ORDER BY Id",
       UpgradePartCategory::kEngineIntercooler},
      {"List_UpgradeEnginePistonsCompression",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, TorqueScale "
       "FROM List_UpgradeEnginePistonsCompression ORDER BY Id",
       UpgradePartCategory::kEnginePistonsCompression},
      {"List_UpgradeEngineManifold",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, TorqueScale "
       "FROM List_UpgradeEngineManifold ORDER BY Id",
       UpgradePartCategory::kEngineManifold},
      {"List_UpgradeEngineTurboSingle",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, MaxScale "
       "FROM List_UpgradeEngineTurboSingle ORDER BY Id",
       UpgradePartCategory::kEngineTurboSingle},
      {"List_UpgradeEngineTurboTwin",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, MaxScale "
       "FROM List_UpgradeEngineTurboTwin ORDER BY Id",
       UpgradePartCategory::kEngineTurboTwin},
      {"List_UpgradeEngineRestrictorPlate",
       "SELECT Id, EngineID, Level, IsStock, ManufacturerID, MassDiff, Price, TorqueScale "
       "FROM List_UpgradeEngineRestrictorPlate ORDER BY Id",
       UpgradePartCategory::kEngineRestrictorPlate},
  };
  for (const auto& sp : kSpecs) {
    if (!load_part_table(db, sp.table, sp.sql, sp.cat, out, error)) return false;
  }
  return true;
}

bool load_physics_curves(sqlite3* db, DbUpgradeCatalog& out, std::string* error) {
  if (table_exists(db, "List_SpringDamperPhysics", error)) {
    static constexpr const char* kSql =
        "SELECT SpringDamperPhysicsID, Ordinal, SuspensionPhysicsTypeID, DefRideHeight, "
        "MinRideHeight, MaxRideHeight, DefSpringRate FROM List_SpringDamperPhysics ORDER BY SpringDamperPhysicsID";
    UniqueStmt s;
    if (!prepare(db, kSql, s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.spring_damper_physics.push_back(
          {sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1), sqlite3_column_int(s.get(), 2),
           static_cast<float>(sqlite3_column_double(s.get(), 3)), static_cast<float>(sqlite3_column_double(s.get(), 4)),
           static_cast<float>(sqlite3_column_double(s.get(), 5)),
           static_cast<float>(sqlite3_column_double(s.get(), 6))});
    }
  }
  if (table_exists(db, "List_AntiSwayPhysics", error)) {
    static constexpr const char* kSql =
        "SELECT AntiSwayPhysicsID, Ordinal, DefSwaybarStiffness, MinSwaybarStiffness, "
        "MaxSwaybarStiffness, SwaybarDamping FROM List_AntiSwayPhysics ORDER BY AntiSwayPhysicsID";
    UniqueStmt s;
    if (!prepare(db, kSql, s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.anti_sway_physics.push_back({sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1),
                                       static_cast<float>(sqlite3_column_double(s.get(), 2)),
                                       static_cast<float>(sqlite3_column_double(s.get(), 3)),
                                       static_cast<float>(sqlite3_column_double(s.get(), 4)),
                                       static_cast<float>(sqlite3_column_double(s.get(), 5))});
    }
  }
  if (table_exists(db, "List_TorqueCurve", error)) {
    UniqueStmt s;
    if (!prepare(db,
                 "SELECT TorqueCurveID, NumTorqueValues, TorqueScale, v0 FROM List_TorqueCurve ORDER BY TorqueCurveID",
                 s, error)) {
      return false;
    }
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.torque_curves.push_back({sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1),
                                   static_cast<float>(sqlite3_column_double(s.get(), 2)),
                                   static_cast<float>(sqlite3_column_double(s.get(), 3))});
    }
  }
  if (table_exists(db, "List_AeroPhysics", error)) {
    static constexpr const char* kSql =
        "SELECT AeroPhysicsID, DefaultTuneSlider, Drag0, Downforce0, Drag1, Downforce1 "
        "FROM List_AeroPhysics ORDER BY AeroPhysicsID";
    UniqueStmt s;
    if (!prepare(db, kSql, s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.aero_physics.push_back({sqlite3_column_int(s.get(), 0), static_cast<float>(sqlite3_column_double(s.get(), 1)),
                                  static_cast<float>(sqlite3_column_double(s.get(), 2)),
                                  static_cast<float>(sqlite3_column_double(s.get(), 3)),
                                  static_cast<float>(sqlite3_column_double(s.get(), 4)),
                                  static_cast<float>(sqlite3_column_double(s.get(), 5))});
    }
  }
  if (table_exists(db, "List_PartAttribute", error)) {
    static constexpr const char* kSql =
        "SELECT PartAttributeID, ManufacturerID, Price, Mass, DragScale, WindInstabilityScale "
        "FROM List_PartAttribute ORDER BY PartAttributeID";
    UniqueStmt s;
    if (!prepare(db, kSql, s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.part_attributes.push_back(
          {sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1), sqlite3_column_int(s.get(), 2),
           static_cast<float>(sqlite3_column_double(s.get(), 3)), static_cast<float>(sqlite3_column_double(s.get(), 4)),
           static_cast<float>(sqlite3_column_double(s.get(), 5))});
    }
  }
  return true;
}

bool load_tire_and_drivetrain_tables(sqlite3* db, DbUpgradeCatalog& out, std::string* error) {
  if (table_exists(db, "List_TireCompound", error)) {
    static constexpr const char* kSql =
        "SELECT TireCompoundID, DisplayName, TorqueFreeLatFrictionScale, TorqueFreeLongFrictionScaleBrake, "
        "WetFrictionModFrictionScale FROM List_TireCompound ORDER BY TireCompoundID";
    UniqueStmt s;
    if (!prepare(db, kSql, s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.tire_compounds.push_back({sqlite3_column_int(s.get(), 0), text_col(s.get(), 1),
                                    static_cast<float>(sqlite3_column_double(s.get(), 2)),
                                    static_cast<float>(sqlite3_column_double(s.get(), 3)),
                                    static_cast<float>(sqlite3_column_double(s.get(), 4))});
    }
  }
  if (table_exists(db, "List_TireAffectCurve", error)) {
    UniqueStmt s;
    if (!prepare(db,
                 "SELECT AffectCurveID, NumValues, OutputScale, v0 FROM List_TireAffectCurve ORDER BY AffectCurveID", s,
                 error)) {
      return false;
    }
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.tire_affect_curves.push_back({sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1),
                                        static_cast<float>(sqlite3_column_double(s.get(), 2)),
                                        static_cast<float>(sqlite3_column_double(s.get(), 3))});
    }
  }
  if (table_exists(db, "List_TireFrictionCurve", error)) {
    UniqueStmt s;
    if (!prepare(db,
                 "SELECT FrictionCurveID, NumCurveValues, FrictionScale, v0 FROM List_TireFrictionCurve "
                 "ORDER BY FrictionCurveID",
                 s, error)) {
      return false;
    }
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.tire_friction_curves.push_back({sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1),
                                          static_cast<float>(sqlite3_column_double(s.get(), 2)),
                                          static_cast<float>(sqlite3_column_double(s.get(), 3))});
    }
  }
  if (table_exists(db, "List_TireFrictionMultiCurve", error)) {
    static constexpr const char* kSql =
        "SELECT FrictionMultiCurveID, MaxSlip, MinLoadCurve, MaxLoadCurve, TireFrictionCurveID0, "
        "TireFrictionCurveID1 FROM List_TireFrictionMultiCurve ORDER BY FrictionMultiCurveID";
    UniqueStmt s;
    if (!prepare(db, kSql, s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.tire_friction_multi_curves.push_back(
          {sqlite3_column_int(s.get(), 0), static_cast<float>(sqlite3_column_double(s.get(), 1)),
           static_cast<float>(sqlite3_column_double(s.get(), 2)), static_cast<float>(sqlite3_column_double(s.get(), 3)),
           sqlite3_column_int(s.get(), 4), sqlite3_column_int(s.get(), 5)});
    }
  }
  if (table_exists(db, "TireMod_FrictionScale", error)) {
    UniqueStmt s;
    if (!prepare(db,
                 "SELECT Ordinal, FrontFrictionScale, RearFrictionScale FROM TireMod_FrictionScale ORDER BY Ordinal", s,
                 error)) {
      return false;
    }
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.tire_mod_friction_scales.push_back({sqlite3_column_int(s.get(), 0),
                                              static_cast<float>(sqlite3_column_double(s.get(), 1)),
                                              static_cast<float>(sqlite3_column_double(s.get(), 2))});
    }
  }
  if (table_exists(db, "Combo_TireBrandCompound", error)) {
    static constexpr const char* kSql =
        "SELECT Id, TireBrandId, TireCompoundId, PriceScale, FrictionScale FROM Combo_TireBrandCompound ORDER BY Id";
    UniqueStmt s;
    if (!prepare(db, kSql, s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.combo_tire_brand_compounds.push_back({sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1),
                                                sqlite3_column_int(s.get(), 2),
                                                static_cast<float>(sqlite3_column_double(s.get(), 3)),
                                                static_cast<float>(sqlite3_column_double(s.get(), 4))});
    }
  }
  if (table_exists(db, "Combo_Engines", error)) {
    UniqueStmt s;
    if (!prepare(db, "SELECT EngineComboID, Ordinal, EngineID, Stock FROM Combo_Engines ORDER BY EngineComboID", s,
                 error)) {
      return false;
    }
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.combo_engines.push_back({sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1),
                                   sqlite3_column_int(s.get(), 2), sqlite3_column_int(s.get(), 3) != 0});
    }
  }
  return true;
}

bool load_lookup_name_table(sqlite3* db, const char* table, const char* sql, bool has_extra,
                            std::vector<LookupNameRow>& out, std::string* error) {
  if (!table_exists(db, table, error)) return true;
  UniqueStmt s;
  if (!prepare(db, sql, s, error)) return false;
  while (sqlite3_step(s.get()) == SQLITE_ROW) {
    out.push_back({sqlite3_column_int(s.get(), 0), text_col(s.get(), 1), has_extra ? text_col(s.get(), 2) : ""});
  }
  return true;
}

bool load_misc_physics_lookups(sqlite3* db, DbUpgradeCatalog& out, std::string* error) {
  if (table_exists(db, "BackfireLevels", error)) {
    UniqueStmt s;
    if (!prepare(db, "SELECT ExhaustLevel, CamLevel, BackfireLevel FROM BackfireLevels", s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.backfire_levels.push_back(
          {sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1), sqlite3_column_int(s.get(), 2)});
    }
  }
  if (table_exists(db, "Powertrains", error)) {
    UniqueStmt s;
    if (!prepare(db, "SELECT Id, DrivetrainId, EnginePlacementId, IconPath FROM Powertrains ORDER BY Id", s, error))
      return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.powertrains.push_back({sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1),
                                 sqlite3_column_int(s.get(), 2), text_col(s.get(), 3)});
    }
  }
  if (table_exists(db, "AutoSteerOverrides", error)) {
    static constexpr const char* kSql =
        "SELECT Id, STMSlipMin, STMSlipMax, AutoSteerSTMSlipMin, AutoSteerSTMSlipMax "
        "FROM AutoSteerOverrides ORDER BY Id";
    UniqueStmt s;
    if (!prepare(db, kSql, s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.auto_steer_overrides.push_back(
          {sqlite3_column_int(s.get(), 0), static_cast<float>(sqlite3_column_double(s.get(), 1)),
           static_cast<float>(sqlite3_column_double(s.get(), 2)), static_cast<float>(sqlite3_column_double(s.get(), 3)),
           static_cast<float>(sqlite3_column_double(s.get(), 4))});
    }
  }
  if (table_exists(db, "DamageDiffSettings", error)) {
    static constexpr const char* kSql =
        "SELECT DamageDiff, AllowRolloverHuman, AllowRolloverAI, AllowDetachWheelHuman, AllowDetachWheelAI "
        "FROM DamageDiffSettings ORDER BY DamageDiff";
    UniqueStmt s;
    if (!prepare(db, kSql, s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.damage_diff_settings.push_back({sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1) != 0,
                                          sqlite3_column_int(s.get(), 2) != 0, sqlite3_column_int(s.get(), 3) != 0,
                                          sqlite3_column_int(s.get(), 4) != 0});
    }
  }
  if (table_exists(db, "CarPIOverrides", error)) {
    UniqueStmt s;
    if (!prepare(db, "SELECT CarID FROM CarPIOverrides ORDER BY CarID", s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) out.car_pi_overrides.push_back(sqlite3_column_int(s.get(), 0));
  }
  if (table_exists(db, "CarUpgradeExceptions", error)) {
    UniqueStmt s;
    if (!prepare(db, "SELECT CarID, NoRimStyles FROM CarUpgradeExceptions ORDER BY CarID", s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.car_upgrade_exceptions.emplace_back(sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1));
    }
  }
  if (table_exists(db, "CarListFilters", error)) {
    UniqueStmt s;
    if (!prepare(db, "SELECT CarID, IsNullCar FROM CarListFilters ORDER BY CarID", s, error)) return false;
    while (sqlite3_step(s.get()) == SQLITE_ROW) {
      out.car_list_filters.emplace_back(sqlite3_column_int(s.get(), 0), sqlite3_column_int(s.get(), 1));
    }
  }
  return load_lookup_name_table(db, "List_Aspiration",
                                "SELECT AspirationID, Aspiration, DisplayName FROM List_Aspiration", true,
                                out.aspirations, error) &&
         load_lookup_name_table(db, "List_ShiftSystem", "SELECT ShiftSystemID, ShiftSystem FROM List_ShiftSystem",
                                false, out.shift_systems, error) &&
         load_lookup_name_table(db, "List_SuspensionType",
                                "SELECT SuspensionTypeID, SuspensionType FROM List_SuspensionType", false,
                                out.suspension_types, error) &&
         load_lookup_name_table(db, "List_BrakeType", "SELECT BrakeTypeID, BrakeType, PartName FROM List_BrakeType",
                                true, out.brake_types, error) &&
         load_lookup_name_table(db, "List_VariableTiming",
                                "SELECT VariableTimingID, VariableTimingType FROM List_VariableTiming", false,
                                out.variable_timings, error) &&
         load_lookup_name_table(db, "List_MaterialType", "SELECT MaterialTypeID, Material FROM List_MaterialType",
                                false, out.material_types, error) &&
         load_lookup_name_table(db, "List_SuspensionPhysicsType",
                                "SELECT SuspensionPhysicsTypeID, Name FROM List_SuspensionPhysicsType", false,
                                out.suspension_physics_types, error) &&
         load_lookup_name_table(db, "List_CarType", "SELECT Id, DisplayName FROM List_CarType", false, out.car_types,
                                error) &&
         load_lookup_name_table(db, "List_FamilySpecial", "SELECT FamilySpecialID, DisplayName FROM List_FamilySpecial",
                                false, out.family_specials, error) &&
         load_lookup_name_table(db, "UpgradeAreas", "SELECT id, Name, Description FROM UpgradeAreas", true,
                                out.upgrade_areas, error) &&
         load_lookup_name_table(db, "List_Unlocks", "SELECT Id, UnlockState FROM List_Unlocks", false,
                                out.unlock_states, error);
}

template <typename T>
void append_if_present(std::vector<T>& dst, const std::vector<T>& src) {
  if (!src.empty()) dst.insert(dst.end(), src.begin(), src.end());
}

}  // namespace

void DbUpgradeCatalog::merge_from(const DbUpgradeCatalog& o) {
  append_if_present(upgrade_parts, o.upgrade_parts);
  append_if_present(spring_damper_physics, o.spring_damper_physics);
  append_if_present(anti_sway_physics, o.anti_sway_physics);
  append_if_present(torque_curves, o.torque_curves);
  append_if_present(aero_physics, o.aero_physics);
  append_if_present(part_attributes, o.part_attributes);
  append_if_present(tire_compounds, o.tire_compounds);
  append_if_present(tire_affect_curves, o.tire_affect_curves);
  append_if_present(tire_friction_curves, o.tire_friction_curves);
  append_if_present(tire_friction_multi_curves, o.tire_friction_multi_curves);
  append_if_present(tire_mod_friction_scales, o.tire_mod_friction_scales);
  append_if_present(combo_tire_brand_compounds, o.combo_tire_brand_compounds);
  append_if_present(combo_engines, o.combo_engines);
  append_if_present(backfire_levels, o.backfire_levels);
  append_if_present(powertrains, o.powertrains);
  append_if_present(auto_steer_overrides, o.auto_steer_overrides);
  append_if_present(damage_diff_settings, o.damage_diff_settings);
  append_if_present(car_pi_overrides, o.car_pi_overrides);
  append_if_present(aspirations, o.aspirations);
  append_if_present(shift_systems, o.shift_systems);
  append_if_present(suspension_types, o.suspension_types);
  append_if_present(brake_types, o.brake_types);
  append_if_present(variable_timings, o.variable_timings);
  append_if_present(material_types, o.material_types);
  append_if_present(suspension_physics_types, o.suspension_physics_types);
  append_if_present(car_types, o.car_types);
  append_if_present(family_specials, o.family_specials);
  append_if_present(upgrade_areas, o.upgrade_areas);
  append_if_present(unlock_states, o.unlock_states);
  append_if_present(car_upgrade_exceptions, o.car_upgrade_exceptions);
  append_if_present(car_list_filters, o.car_list_filters);
}

bool load_db_upgrade_catalog(sqlite3* db, DbUpgradeCatalog& out, std::string* error) {
  out = DbUpgradeCatalog{};
  if (!db) return fail(error, "null sqlite3 handle");
  if (!load_upgrade_part_tables(db, out.upgrade_parts, error)) return false;
  if (!load_physics_curves(db, out, error)) return false;
  if (!load_tire_and_drivetrain_tables(db, out, error)) return false;
  if (!load_misc_physics_lookups(db, out, error)) return false;
  return true;
}

size_t count_upgrade_parts_in_category(const DbUpgradeCatalog& cat, UpgradePartCategory category) {
  size_t count = 0;
  for (const auto& p : cat.upgrade_parts) {
    if (p.category == category) ++count;
  }
  return count;
}

bool load_stock_engine_audio_levels_from_sqlite_bytes(std::span<const uint8_t> db_bytes,
                                                      std::unordered_map<std::string, StockEngineAudioLevels>& out,
                                                      std::string* error) {
  out.clear();
  if (db_bytes.empty()) return fail(error, "empty gamedb.slt buffer");
  struct DbDeleter {
    void operator()(sqlite3* d) const {
      if (d) sqlite3_close(d);
    }
  };
  sqlite3* raw_db = nullptr;
  if (sqlite3_open(":memory:", &raw_db) != SQLITE_OK) {
    std::unique_ptr<sqlite3, DbDeleter> guard(raw_db);
    return fail(error, raw_db ? sqlite3_errmsg(raw_db) : "sqlite3_open failed");
  }
  std::unique_ptr<sqlite3, DbDeleter> db(raw_db);
  auto* copy = static_cast<unsigned char*>(sqlite3_malloc64(db_bytes.size()));
  if (!copy) return fail(error, "sqlite3_malloc64 failed");
  std::memcpy(copy, db_bytes.data(), db_bytes.size());
  const sqlite3_int64 sz = static_cast<sqlite3_int64>(db_bytes.size());
  if (sqlite3_deserialize(db.get(), "main", copy, sz, sz,
                          SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_READONLY) != SQLITE_OK) {
    return fail(error, sqlite3_errmsg(db.get()));
  }
  if (!table_exists(db.get(), "Data_Car", error) || !table_exists(db.get(), "List_UpgradeEngine", error)) {
    return fail(error, "missing Data_Car or List_UpgradeEngine table");
  }
  const bool has_int = table_exists(db.get(), "List_UpgradeEngineIntake", error);
  const bool has_exh = table_exists(db.get(), "List_UpgradeEngineExhaust", error);
  const bool has_cam = table_exists(db.get(), "List_UpgradeEngineCamshaft", error);
  std::string sql = "SELECT LOWER(c.MediaName), ";
  sql += has_int
             ? "COALESCE((SELECT i.Level FROM List_UpgradeEngineIntake i WHERE i.EngineID=e.EngineID AND i.IsStock=1 "
               "LIMIT 1), 0), "
             : "0, ";
  sql += has_exh
             ? "COALESCE((SELECT x.Level FROM List_UpgradeEngineExhaust x WHERE x.EngineID=e.EngineID AND x.IsStock=1 "
               "LIMIT 1), 0), "
             : "0, ";
  sql += has_cam
             ? "COALESCE((SELECT k.Level FROM List_UpgradeEngineCamshaft k WHERE k.EngineID=e.EngineID AND k.IsStock=1 "
               "LIMIT 1), 0) "
             : "0 ";
  sql += "FROM Data_Car c JOIN List_UpgradeEngine e ON e.Ordinal = c.Id AND e.IsStock = 1";
  UniqueStmt s;
  if (!prepare(db.get(), sql.c_str(), s, error)) return false;
  int rc = SQLITE_OK;
  while ((rc = sqlite3_step(s.get())) == SQLITE_ROW) {
    std::string media = text_col(s.get(), 0);
    if (media.empty()) continue;
    StockEngineAudioLevels lv{};
    lv.intake_level = std::clamp(sqlite3_column_int(s.get(), 1), 0, 3);
    lv.exhaust_level = std::clamp(sqlite3_column_int(s.get(), 2), 0, 3);
    lv.cam_level = std::clamp(sqlite3_column_int(s.get(), 3), 0, 3);
    out[std::move(media)] = lv;
  }
  return rc == SQLITE_DONE ? true : fail(error, sqlite3_errmsg(db.get()));
}

}  // namespace fh1
