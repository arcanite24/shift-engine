#include "profile/forza_profile_helpers.h"

#include <sqlite3.h>

#include <algorithm>
#include <fstream>
#include <vector>

#include "shift/catalog/sqlite_columns.h"
#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"

namespace profile {
namespace fs = std::filesystem;

SqliteDbGuard::~SqliteDbGuard() {
  if (db) sqlite3_close(db);
}

SqliteStmtGuard::~SqliteStmtGuard() {
  if (st) sqlite3_finalize(st);
}

int64_t body_int_or(const Body& body, std::string_view path, int64_t fallback) {
  const Field* f = find(body.fields, path);
  return f ? f->value.as_int() : fallback;
}

int64_t body_int_any(const Body& body, std::initializer_list<std::string_view> paths, int64_t fallback) {
  for (std::string_view path : paths) {
    if (const Field* f = find(body.fields, path)) return f->value.as_int();
  }
  return fallback;
}

double body_double_or(const Body& body, std::string_view path, double fallback) {
  const Field* f = find(body.fields, path);
  return f ? f->value.as_double() : fallback;
}

bool load_body_file(const fs::path& body_path, Body& out, std::string* error) {
  std::vector<uint8_t> bytes;
  if (!shift::core::read_binary_file(body_path, bytes)) {
    if (error) *error = "failed to read " + body_path.string();
    return false;
  }
  if (bytes.empty()) {
    if (error) *error = "empty ForzaProfile.body: " + body_path.string();
    return false;
  }
  return parse_body(bytes, out, error);
}

bool write_bytes_atomic(const fs::path& dst, std::span<const uint8_t> bytes, std::string* error) {
  std::error_code ec;
  fs::create_directories(dst.parent_path(), ec);
  const fs::path tmp = dst.string() + ".tmp";
  {
    std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
    if (!ofs) {
      if (error) *error = "failed to open temp file for write: " + tmp.string();
      return false;
    }
    if (!bytes.empty()) {
      ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    if (!ofs.good()) {
      if (error) *error = "failed to write temp file: " + tmp.string();
      return false;
    }
  }
  fs::rename(tmp, dst, ec);
  if (ec) {
    fs::remove(dst, ec);
    fs::rename(tmp, dst, ec);
    if (ec) {
      if (error) *error = "failed to rename temp file: " + ec.message();
      return false;
    }
  }
  return true;
}

bool sqlite_table_exists(sqlite3* db, std::string_view name) {
  if (!db) return false;
  SqliteStmtGuard st;
  if (sqlite3_prepare_v2(db, "SELECT 1 FROM sqlite_master WHERE type='table' AND lower(name)=lower(?) LIMIT 1", -1,
                         &st.st, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(st.st, 1, name.data(), static_cast<int>(name.size()), SQLITE_TRANSIENT);
  return sqlite3_step(st.st) == SQLITE_ROW;
}

std::unordered_map<std::string, std::string> list_sqlite_tables_ci(sqlite3* db) {
  std::unordered_map<std::string, std::string> tables;
  if (!db) return tables;
  SqliteStmtGuard st;
  if (sqlite3_prepare_v2(db, "SELECT name FROM sqlite_master WHERE type='table'", -1, &st.st, nullptr) != SQLITE_OK) {
    return tables;
  }
  while (sqlite3_step(st.st) == SQLITE_ROW) {
    if (const unsigned char* t = sqlite3_column_text(st.st, 0)) {
      std::string name(reinterpret_cast<const char*>(t));
      tables[shift::core::lower_ascii(name)] = name;
    }
  }
  return tables;
}

std::string find_sqlite_table_ci(const std::unordered_map<std::string, std::string>& tables,
                                 std::initializer_list<std::string_view> names) {
  for (std::string_view n : names) {
    if (const auto it = tables.find(shift::core::lower_ascii(n)); it != tables.end()) return it->second;
  }
  return {};
}

size_t import_garage_table_adaptive(sqlite3* db, const std::string& table, garage::Garage& out) {
  if (!db || table.empty()) return 0u;
  shift::catalog::ColSelector columns(shift::catalog::list_table_columns(db, "main", table));
  const int c_id = columns.pick({"Id", "GarageId"}), c_car = columns.pick({"CarId", "Ordinal", "DataCarId"});
  const int c_pi = columns.pick({"PerformanceIndex", "PI"}), c_cls = columns.pick({"ClassId", "CarClassId"});
  const int c_col = columns.pick({"ColorIndex", "ColourIndex", "Color"});
  const int c_prize = columns.pick({"IsPrize", "PrizeCar", "IsGift"});
  SqliteStmtGuard st;
  const std::string sql = columns.build_select(table);
  if (sql.empty() || sqlite3_prepare_v2(db, sql.c_str(), -1, &st.st, nullptr) != SQLITE_OK) return 0u;
  int64_t next_id = out.last_id + 1;
  size_t imported = 0u;
  while (sqlite3_step(st.st) == SQLITE_ROW) {
    garage::Car car;
    car.id = shift::catalog::col_i64(st.st, c_id, next_id);
    car.car_id = shift::catalog::col_i64(st.st, c_car, 0);
    car.performance_index = shift::catalog::col_f64(st.st, c_pi, 0.5);
    car.class_id = static_cast<int>(shift::catalog::col_i64(st.st, c_cls, 3));
    car.colour = static_cast<int>(shift::catalog::col_i64(st.st, c_col, 0));
    car.is_prize = (shift::catalog::col_i64(st.st, c_prize, 0) != 0);
    if (car.car_id > 0) {
      out.last_id = std::max(out.last_id, car.id);
      if (out.selected == 0) out.selected = car.id;
      out.cars.push_back(std::move(car));
      next_id = std::max(next_id, out.last_id + 1);
      ++imported;
    }
  }
  return imported;
}

}  // namespace profile
