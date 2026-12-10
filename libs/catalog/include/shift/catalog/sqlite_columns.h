#pragma once

#include <sqlite3.h>

#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "shift/core/string_utils.h"

namespace shift::catalog {

inline std::string quote_id(std::string_view id) {
  std::string out = "\"";
  for (char c : id) out += (c == '"') ? "\"\"" : std::string(1, c);
  return out + '"';
}

inline std::string col_text(sqlite3_stmt* st, int idx) {
  if (idx < 0 || sqlite3_column_type(st, idx) == SQLITE_NULL) return {};
  const unsigned char* t = sqlite3_column_text(st, idx);
  return t ? reinterpret_cast<const char*>(t) : std::string{};
}

inline int64_t col_i64(sqlite3_stmt* st, int idx, int64_t fallback = 0) {
  if (idx < 0 || sqlite3_column_type(st, idx) == SQLITE_NULL) return fallback;
  return sqlite3_column_int64(st, idx);
}

inline double col_f64(sqlite3_stmt* st, int idx, double fallback = 0.0) {
  if (idx < 0 || sqlite3_column_type(st, idx) == SQLITE_NULL) return fallback;
  return sqlite3_column_double(st, idx);
}

inline std::vector<std::string> list_table_columns(sqlite3* db, std::string_view schema, std::string_view table) {
  std::vector<std::string> out;
  sqlite3_stmt* st = nullptr;
  const std::string sql = "PRAGMA " + quote_id(schema) + ".table_info(" + quote_id(table) + ")";
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) return out;
  while (sqlite3_step(st) == SQLITE_ROW) {
    const unsigned char* t = sqlite3_column_text(st, 1);
    if (t) out.emplace_back(reinterpret_cast<const char*>(t));
  }
  sqlite3_finalize(st);
  return out;
}

inline bool deserialize_into(sqlite3* db, const char* schema, std::span<const uint8_t> bytes, std::string* error) {
  if (bytes.empty()) {
    if (error) *error = "empty SQLite buffer";
    return false;
  }
  auto* copy = static_cast<unsigned char*>(sqlite3_malloc64(bytes.size()));
  if (!copy) {
    if (error) *error = "sqlite3_malloc64 failed";
    return false;
  }
  std::memcpy(copy, bytes.data(), bytes.size());
  const int rc = sqlite3_deserialize(db, schema, copy, static_cast<sqlite3_int64>(bytes.size()),
                                     static_cast<sqlite3_int64>(bytes.size()),
                                     SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_RESIZEABLE);
  if (rc != SQLITE_OK) {
    if (error) *error = std::string("sqlite3_deserialize: ") + sqlite3_errmsg(db);
    return false;
  }
  return true;
}

// Helper to build a SELECT statement using only columns that actually exist in `table`.
struct ColSelector {
  std::unordered_map<std::string, std::string> avail;  // lower -> exact spelling
  std::vector<std::string> selected;
  std::unordered_map<std::string, int> index_by_lower;

  explicit ColSelector(const std::vector<std::string>& cols) {
    for (const auto& c : cols) avail[shift::core::lower_ascii(c)] = c;
  }

  int pick(std::initializer_list<std::string_view> candidates) {
    for (std::string_view cand : candidates) {
      const std::string low = shift::core::lower_ascii(cand);
      auto it = avail.find(low);
      if (it == avail.end()) continue;
      auto ex = index_by_lower.find(low);
      if (ex != index_by_lower.end()) return ex->second;
      const int idx = static_cast<int>(selected.size());
      selected.push_back(it->second);
      index_by_lower[low] = idx;
      return idx;
    }
    return -1;
  }

  std::string select_list() const {
    std::string out;
    for (size_t i = 0; i < selected.size(); ++i) {
      if (i) out += ", ";
      out += quote_id(selected[i]);
    }
    return out;
  }

  std::string build_select(std::string_view table) const {
    return selected.empty() ? std::string{} : "SELECT " + select_list() + " FROM " + quote_id(table);
  }
};

}  // namespace shift::catalog
