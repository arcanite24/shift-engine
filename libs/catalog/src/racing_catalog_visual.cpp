#include "shift/catalog/racing_catalog.h"

#include <sqlite3.h>
#include <cmath>
#include <limits>

#include "shift/core/string_utils.h"

namespace shift::catalog {
namespace {

using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

// All identifiers passed here are fixed schema names, never database content.
struct VisualRow {
  sqlite3* db;
  std::string table;
  std::map<std::string, int> columns;
  Statement statement{nullptr, sqlite3_finalize};

  VisualRow(sqlite3* database, const char* name) : db(database), table(name) {
    sqlite3_stmt* raw = nullptr;
    const std::string sql = "PRAGMA table_info(\"" + table + "\")";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &raw, nullptr) != SQLITE_OK) return;
    Statement pragma(raw, sqlite3_finalize);
    while (sqlite3_step(pragma.get()) == SQLITE_ROW) {
      const auto* text = sqlite3_column_text(pragma.get(), 1);
      if (text)
        columns.emplace(shift::core::lower_ascii(reinterpret_cast<const char*>(text)),
                        sqlite3_column_int(pragma.get(), 0));
    }
  }

  bool has(const char* name) const { return columns.contains(shift::core::lower_ascii(name)); }

  bool load(const char* key, int64_t id, const std::string& suffix = {}) {
    statement.reset();
    if (!has(key)) return false;
    const std::string sql = "SELECT * FROM \"" + table + "\" WHERE \"" + key + "\"=?" + suffix + " LIMIT 1";
    sqlite3_stmt* raw = nullptr;
    const int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &raw, nullptr);
    statement.reset(raw);
    if (rc != SQLITE_OK) return false;
    sqlite3_bind_int64(statement.get(), 1, id);
    return sqlite3_step(statement.get()) == SQLITE_ROW;
  }

  int index(const char* name) const {
    const auto it = columns.find(shift::core::lower_ascii(name));
    if (!statement || it == columns.end()) return -1;
    return sqlite3_column_type(statement.get(), it->second) == SQLITE_NULL ? -1 : it->second;
  }

  std::optional<float> number(const char* name) const {
    const int i = index(name);
    if (i < 0) return {};
    const double n = sqlite3_column_double(statement.get(), i);
    if (!std::isfinite(n) || std::fabs(n) > std::numeric_limits<float>::max()) return {};
    return static_cast<float>(n);
  }

  int64_t id(const char* name) const {
    const int i = index(name);
    return i < 0 ? 0 : sqlite3_column_int64(statement.get(), i);
  }

  std::string text(const char* name) const {
    const int i = index(name);
    if (i < 0) return {};
    const auto* value = sqlite3_column_text(statement.get(), i);
    return value ? reinterpret_cast<const char*>(value) : "";
  }
};

int64_t stock_body(sqlite3* db, int64_t car_id) {
  VisualRow row(db, "List_UpgradeCarBody");
  std::string order;
  if (row.has("IsStock")) order = " ORDER BY CASE WHEN IsStock=1 THEN 0 ELSE 1 END";
  for (const char* key : {"Level", "Ordinal"}) {
    if (row.has(key)) order += (order.empty() ? " ORDER BY " : ", ") + std::string(key);
  }
  const char* key = row.has("Ordinal") ? "Ordinal" : "CarID";
  if (!row.load(key, car_id, order)) return 0;
  return row.has("CarBodyID") ? row.id("CarBodyID") : row.id("BodyID");
}

void read_body(sqlite3* db, int64_t car_id, int64_t body_id, CatalogCarVisualGeometry& out) {
  VisualRow body(db, "Data_CarBody");
  bool found = body_id > 0 && body.load(body.has("Id") ? "Id" : "BodyID", body_id);
  if (!found) found = body.load("Ordinal", car_id);
  if (!found && car_id > 0 && car_id <= std::numeric_limits<int64_t>::max() / 1000)
    found = body.load("Id", car_id * 1000);
  if (!found) return;
  out.track_outer = {body.number("ModelFrontTrackOuter"), body.number("ModelRearTrackOuter")};
  out.wheelbase = body.number("ModelWheelbase");
  out.bottom_center_wheelbase_pos_y = body.number("BottomCenterWheelbasePosY");
  const char* heights[] = {"ModelFrontStockRideHeight", "ModelRearStockRideHeight"};
  for (size_t axle = 0; axle < 2; ++axle) {
    if (!out.ride_height[axle] || *out.ride_height[axle] <= 0) out.ride_height[axle] = body.number(heights[axle]);
  }
}

void read_positions(sqlite3* db, int64_t car_id, CatalogCarVisualGeometry& out) {
  VisualRow row(db, "CarPartPositions");
  if (!row.has("PartId")) return;
  for (size_t part = 5; part <= 9; ++part) {
    if (!row.load("Ordinal", car_id, " AND PartId=" + std::to_string(part))) continue;
    const auto x = row.number("PartPosX"), y = row.number("PartPosY"), z = row.number("PartPosZ");
    if (!x || !y || !z) continue;
    out.part_positions[part] = {*x, *y, *z};
    out.has_part_position[part] = true;
  }
}

}  // namespace

bool ForzaSqliteCatalog::query_car_visual_geometry(int64_t car_id, CatalogCarVisualGeometry& out) const {
  out = {};
  sqlite3* db = visual_database();
  if (!db) return false;
  VisualRow car(db, "Data_Car");
  if (!car.load("Id", car_id)) return false;
  out.tyre_width_mm = {car.number("FrontTireWidthMM"), car.number("RearTireWidthMM")};
  out.tyre_aspect = {car.number("FrontTireAspect"), car.number("RearTireAspect")};
  out.rim_inches = {car.number("FrontWheelDiameterIN"), car.number("RearWheelDiameterIN")};
  out.ride_height = {car.number("FrontStockRideHeight"), car.number("RearStockRideHeight")};
  out.caliper_angle = {car.number("CaliperAngleFront"), car.number("CaliperAngleRear")};
  const char* colours[] = {"CaliperRGBFront", "CaliperRGBRear"};
  for (size_t axle = 0; axle < 2; ++axle) {
    if (car.index(colours[axle]) >= 0) out.caliper_rgb[axle] = static_cast<uint32_t>(car.id(colours[axle]));
  }
  VisualRow wheel(db, "List_Wheels");
  if (car.id("StockWheelID") > 0 && wheel.load("Id", car.id("StockWheelID"))) {
    out.wheel_media = shift::core::lower_ascii(wheel.text("MediaName"));
    out.brake_draw_offset = wheel.number("BrakeDrawOffset");
  }
  const int64_t body_id = car.id("BodyID") > 0 ? car.id("BodyID") : stock_body(db, car_id);
  read_body(db, car_id, body_id, out);
  VisualRow offsets(db, "CarTrackOffsets");
  if (offsets.load("Id", car_id)) out.track_offset = {offsets.number("FrontOffset"), offsets.number("RearOffset")};
  read_positions(db, car_id, out);
  return true;
}

void ForzaSqliteCatalog::enrich_car_metadata() {
  sqlite3* db = visual_database();
  if (!db || cars_.empty()) return;
  VisualRow car_meta(db, "Data_Car");
  if (car_meta.has("EnginePlacementID") && car_meta.has("Id")) {
    sqlite3_stmt* raw = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT Id, EnginePlacementID FROM Data_Car WHERE EnginePlacementID IS NOT NULL", -1,
                           &raw, nullptr) == SQLITE_OK) {
      Statement st(raw, sqlite3_finalize);
      while (sqlite3_step(st.get()) == SQLITE_ROW) {
        const auto it = car_by_id_.find(sqlite3_column_int64(st.get(), 0));
        if (it != car_by_id_.end()) {
          const int32_t ep = sqlite3_column_int(st.get(), 1);
          if (ep >= 1 && ep <= 3) cars_[it->second].engine_placement_id = ep;
        }
      }
    }
  }
  VisualRow barn_meta(db, "BarnfindCars");
  const char* barn_col = barn_meta.has("Ordinal") ? "Ordinal" : (barn_meta.has("CarId") ? "CarId" : nullptr);
  if (barn_col) {
    sqlite3_stmt* raw = nullptr;
    const std::string sql = std::string("SELECT \"") + barn_col + "\" FROM BarnfindCars";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &raw, nullptr) == SQLITE_OK) {
      Statement st(raw, sqlite3_finalize);
      while (sqlite3_step(st.get()) == SQLITE_ROW) {
        const auto it = car_by_id_.find(sqlite3_column_int64(st.get(), 0));
        if (it != car_by_id_.end()) cars_[it->second].barn_find = true;
      }
    }
  }
}

std::vector<double> CatalogCarPhysicsRows::forward_gear_ratios() const {
  std::vector<double> out;
  const int count = (num_gears < 1) ? 0 : (num_gears > 8 ? 8 : num_gears);
  out.reserve(static_cast<size_t>(count));
  for (int i = 1; i <= count; ++i) {
    if (gear_ratios[static_cast<size_t>(i)] > 0.0) out.push_back(gear_ratios[static_cast<size_t>(i)]);
  }
  return out;
}

CatalogCarPhysics CatalogCarPhysicsRows::to_summary() const {
  CatalogCarPhysics p;
  p.car_id = car_id;
  p.mass_kg = curb_mass_kg;
  p.weight_dist_front = weight_dist_front;
  p.drive_type = drivetrain_layout;
  p.peak_power_kw = peak_power_kw;
  p.peak_torque_nm = peak_torque_nm;
  p.idle_rpm = idle_rpm;
  p.redline_rpm = redline_rpm;
  p.rev_limit_rpm = rev_limit_rpm;
  p.num_gears = num_gears;
  p.final_drive = final_drive;
  p.gear_ratios = forward_gear_ratios();
  p.drag_coeff = drag_cd;
  p.frontal_area_m2 = frontal_area_m2;
  p.front_downforce_n = front_downforce_n;
  p.rear_downforce_n = rear_downforce_n;
  p.offroad_power_scale = offroad_power_scale;
  p.offroad_front_grip_scale = offroad_grip_scale;
  p.offroad_rear_grip_scale = offroad_grip_scale;
  p.tyre_grip_scale = tire_grip_scale;
  p.loaded_from_db = loaded_from_db;
  return p;
}

}  // namespace shift::catalog
