// Shared ForzaProfile.body, atomic binary write, and SQLite inspection helpers for multi-title saves.
#pragma once

#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

#include "garage/garage.h"
#include "profile/profile.h"

struct sqlite3;
struct sqlite3_stmt;

namespace profile {

struct SqliteDbGuard {
  sqlite3* db = nullptr;
  ~SqliteDbGuard();
};

struct SqliteStmtGuard {
  sqlite3_stmt* st = nullptr;
  ~SqliteStmtGuard();
};

int64_t body_int_or(const Body& body, std::string_view path, int64_t fallback = 0);
int64_t body_int_any(const Body& body, std::initializer_list<std::string_view> paths, int64_t fallback = 0);
double body_double_or(const Body& body, std::string_view path, double fallback = 0.0);

bool load_body_file(const std::filesystem::path& body_path, Body& out, std::string* error = nullptr);
bool write_bytes_atomic(const std::filesystem::path& dst, std::span<const uint8_t> bytes, std::string* error = nullptr);

bool sqlite_table_exists(sqlite3* db, std::string_view name);
std::unordered_map<std::string, std::string> list_sqlite_tables_ci(sqlite3* db);
std::string find_sqlite_table_ci(const std::unordered_map<std::string, std::string>& tables,
                                 std::initializer_list<std::string_view> names);
size_t import_garage_table_adaptive(sqlite3* db, const std::string& table, garage::Garage& out);

}  // namespace profile
