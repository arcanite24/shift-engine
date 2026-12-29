#include "shift/catalog/racing_catalog.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <set>
#include <unordered_set>

#include <sqlite3.h>

#include "shift/catalog/pi_bands.h"
#include "shift/catalog/sqlite_columns.h"
#include "shift/core/string_utils.h"

namespace shift::catalog {
namespace fs = std::filesystem;

namespace {
using shift::core::lower_ascii;
bool col_has_value(sqlite3_stmt* st, int idx) {
  return idx >= 0 && sqlite3_column_type(st, idx) != SQLITE_NULL;
}
constexpr double kPi = 3.14159265358979323846;
int32_t db_raw_pi_to_shown(sqlite3* db, double raw) {
  std::vector<PiClassBand> pb;
  (void)load_pi_class_bands(db, pb);
  return raw_pi_to_shown_pi(raw, pb);
}

double normalize_curb_weight_kg(double raw) {
  if (!std::isfinite(raw) || raw <= 0.0) return 0.0;
  return (raw > 1.0 && raw < 100.0) ? (raw * 100.0) : raw;
}

struct CylinderInfo {
  int32_t count = 0;
  bool is_rotary = false;
};

CylinderInfo fallback_cylinder_info(int64_t id) {
  switch (id) {
    case 1:
      return {4, false};
    case 2:
      return {5, false};
    case 3:
      return {6, false};
    case 4:
      return {8, false};
    case 5:
      return {10, false};
    case 6:
      return {12, false};
    case 7:
      return {16, false};
    case 8:
      return {2, true};
    case 9:
      return {3, true};
    case 10:
      return {0, false};
    case 11:
      return {3, false};
    case 12:
      return {4, true};
    default:
      return {0, false};
  }
}

char fallback_aspiration_code(int64_t id) {
  switch (id) {
    case 2:
    case 3:
    case 4:
    case 7:
      return 'T';
    case 5:
    case 6:
      return 'S';
    case 1:
    case 8:
    default:
      return 'N';
  }
}

char decode_aspiration_name(std::string_view name, int64_t id) {
  const std::string low = shift::core::lower_ascii(name);
  if (low.find("turbo") != std::string::npos) return 'T';
  if (low.find("supercharg") != std::string::npos || low.find("dsc") != std::string::npos ||
      low.find("csc") != std::string::npos || low.find("blower") != std::string::npos || low == "sc" ||
      low.find(" sc") != std::string::npos || low.find("/sc") != std::string::npos) {
    return 'S';
  }
  if (low.find("natural") != std::string::npos || low == "na" || low.find("none") != std::string::npos ||
      low.find("electric") != std::string::npos) {
    return 'N';
  }
  return fallback_aspiration_code(id);
}

bool decode_packed_rgb(sqlite3_stmt* st, int idx, std::array<float, 3>& out_rgb) {
  if (!col_has_value(st, idx)) return false;
  uint32_t packed = 0;
  const int col_type = sqlite3_column_type(st, idx);
  if (col_type == SQLITE_INTEGER || col_type == SQLITE_FLOAT) {
    const int64_t raw = sqlite3_column_int64(st, idx);
    if (raw < 0) return false;
    packed = static_cast<uint32_t>(raw) & 0x00FFFFFFu;
  } else if (col_type == SQLITE_TEXT) {
    const std::string text = col_text(st, idx);
    if (text.empty()) return false;
    std::string_view sv = text;
    if (sv.starts_with("#")) {
      sv.remove_prefix(1);
    } else if (sv.starts_with("0x") || sv.starts_with("0X")) {
      sv.remove_prefix(2);
    }
    if (sv.empty()) return false;
    char* end = nullptr;
    const unsigned long val = std::strtoul(std::string(sv).c_str(), &end, 16);
    if (!end || *end != '\0') return false;
    packed = static_cast<uint32_t>(val) & 0x00FFFFFFu;
  } else {
    return false;
  }
  const uint32_t r = (packed >> 16) & 0xFFu;
  const uint32_t g = (packed >> 8) & 0xFFu;
  const uint32_t b = packed & 0xFFu;
  out_rgb = {
      static_cast<float>(r) / 255.0f,
      static_cast<float>(g) / 255.0f,
      static_cast<float>(b) / 255.0f,
  };
  return true;
}

std::vector<double> synthesize_gear_ratios(int32_t num_gears) {
  switch (std::clamp(num_gears, 4, 8)) {
    case 4:
      return {3.25, 1.98, 1.34, 0.96};
    case 5:
      return {3.35, 2.05, 1.42, 1.05, 0.82};
    case 7:
      return {3.68, 2.42, 1.76, 1.36, 1.08, 0.88, 0.72};
    case 8:
      return {4.20, 2.78, 2.00, 1.52, 1.21, 0.98, 0.81, 0.67};
    case 6:
    default:
      return {3.42, 2.18, 1.54, 1.18, 0.94, 0.76};
  }
}

std::vector<std::string> list_schema_tables(sqlite3* db, std::string_view schema) {
  std::vector<std::string> out;
  sqlite3_stmt* st = nullptr;
  const std::string sql = "SELECT name FROM " + quote_id(schema) + ".sqlite_master WHERE type='table' ORDER BY name";
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) return out;
  while (sqlite3_step(st) == SQLITE_ROW) {
    const unsigned char* t = sqlite3_column_text(st, 0);
    if (t) out.emplace_back(reinterpret_cast<const char*>(t));
  }
  sqlite3_finalize(st);
  return out;
}

}  // namespace

struct ForzaSqliteCatalog::SqliteState {
  sqlite3* db = nullptr;
  std::unordered_map<std::string, std::string> table_exact;  // lower -> exact name
  std::unordered_map<std::string, std::vector<std::string>> cols_by_table_lower;
  std::vector<PiClassBand> pi_bands;
  ~SqliteState() { close(); }
  void close() {
    if (db) {
      sqlite3_close(db);
      db = nullptr;
    }
    table_exact.clear();
    cols_by_table_lower.clear();
    pi_bands.clear();
  }
  void index_schema() {
    table_exact.clear();
    cols_by_table_lower.clear();
    pi_bands.clear();
    if (!db) return;
    for (const auto& t : list_schema_tables(db, "main")) {
      const std::string low = shift::core::lower_ascii(t);
      table_exact[low] = t;
      cols_by_table_lower[low] = list_table_columns(db, "main", t);
    }
    (void)load_pi_class_bands(db, pi_bands);
  }
};

ForzaSqliteCatalog::ForzaSqliteCatalog() : state_(std::make_unique<SqliteState>()) {}
ForzaSqliteCatalog::~ForzaSqliteCatalog() = default;
sqlite3* ForzaSqliteCatalog::visual_database() const {
  return state_->db;
}
bool ForzaSqliteCatalog::open_bytes(std::span<const uint8_t> db_bytes, std::string_view profile_hint,
                                    std::string* error) {
  state_->close();
  schema_ = CatalogSchemaInfo{};
  profile_hint_ = shift::core::lower_ascii(profile_hint);

  if (sqlite3_open(":memory:", &state_->db) != SQLITE_OK) {
    if (error) *error = state_->db ? sqlite3_errmsg(state_->db) : "sqlite3_open failed";
    state_->close();
    return false;
  }
  if (!deserialize_into(state_->db, "main", db_bytes, error)) {
    state_->close();
    return false;
  }
  return refresh(error);
}

bool ForzaSqliteCatalog::open_file(const fs::path& db_path, std::string_view profile_hint, std::string* error) {
  std::ifstream f(db_path, std::ios::binary | std::ios::ate);
  if (!f) {
    if (error) *error = "cannot open database file: " + db_path.string();
    return false;
  }
  const std::streamoff sz = f.tellg();
  if (sz <= 0) {
    if (error) *error = "empty database file: " + db_path.string();
    return false;
  }
  std::vector<uint8_t> bytes(static_cast<size_t>(sz));
  f.seekg(0, std::ios::beg);
  if (!f.read(reinterpret_cast<char*>(bytes.data()), sz)) {
    if (error) *error = "read failed: " + db_path.string();
    return false;
  }
  return open_bytes(bytes, profile_hint, error);
}

bool ForzaSqliteCatalog::load_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const ft360::Forza360Layout& layout,
                                       std::string* error) {
  std::vector<uint8_t> db_bytes;
  if (!vfs.read_file(layout.db_rel_path, db_bytes, error)) return false;
  return open_bytes(db_bytes, layout.game_id, error);
}

bool ForzaSqliteCatalog::apply_merge_sqlite(std::span<const uint8_t> merge_bytes, std::string_view origin_label,
                                            std::string* error, bool auto_refresh) {
  if (!state_->db) {
    if (error) *error = "catalog database not open";
    return false;
  }
  char* errmsg = nullptr;
  if (sqlite3_exec(state_->db, "ATTACH DATABASE ':memory:' AS patch_overlay", nullptr, nullptr, &errmsg) != SQLITE_OK) {
    if (error) *error = errmsg ? errmsg : "ATTACH failed";
    sqlite3_free(errmsg);
    return false;
  }
  auto detach = [&]() { sqlite3_exec(state_->db, "DETACH DATABASE patch_overlay", nullptr, nullptr, nullptr); };

  if (!deserialize_into(state_->db, "patch_overlay", merge_bytes, error)) {
    detach();
    return false;
  }

  state_->index_schema();
  const auto patch_tables = list_schema_tables(state_->db, "patch_overlay");
  if (sqlite3_exec(state_->db, "BEGIN", nullptr, nullptr, &errmsg) != SQLITE_OK) {
    if (error) *error = errmsg ? errmsg : "BEGIN failed";
    sqlite3_free(errmsg);
    detach();
    return false;
  }

  for (const auto& pt : patch_tables) {
    const std::string low = shift::core::lower_ascii(pt);
    auto mit = state_->table_exact.find(low);
    if (mit == state_->table_exact.end()) continue;

    const auto& main_cols = state_->cols_by_table_lower[low];
    const auto patch_cols = list_table_columns(state_->db, "patch_overlay", pt);
    std::unordered_set<std::string> main_set;
    for (const auto& c : main_cols) main_set.insert(shift::core::lower_ascii(c));

    std::vector<std::string> common;
    for (const auto& c : patch_cols) {
      if (main_set.count(shift::core::lower_ascii(c))) common.push_back(c);
    }
    if (common.empty()) continue;

    std::string col_list;
    for (size_t i = 0; i < common.size(); ++i) {
      if (i) col_list += ", ";
      col_list += quote_id(common[i]);
    }
    const std::string sql = "INSERT OR REPLACE INTO main." + quote_id(mit->second) + " (" + col_list + ") SELECT " +
                            col_list + " FROM patch_overlay." + quote_id(pt);
    if (sqlite3_exec(state_->db, sql.c_str(), nullptr, nullptr, &errmsg) != SQLITE_OK) {
      if (error) *error = "merge table " + pt + ": " + (errmsg ? errmsg : "error");
      sqlite3_free(errmsg);
      sqlite3_exec(state_->db, "ROLLBACK", nullptr, nullptr, nullptr);
      detach();
      return false;
    }
  }

  if (sqlite3_exec(state_->db, "COMMIT", nullptr, nullptr, &errmsg) != SQLITE_OK) {
    if (error) *error = errmsg ? errmsg : "COMMIT failed";
    sqlite3_free(errmsg);
    sqlite3_exec(state_->db, "ROLLBACK", nullptr, nullptr, nullptr);
    detach();
    return false;
  }
  detach();
  schema_.patches_applied.emplace_back(origin_label);
  return auto_refresh ? refresh(error) : true;
}

bool ForzaSqliteCatalog::apply_sql_patch(std::string_view sql_text, std::string_view origin_label, std::string* error,
                                         bool auto_refresh) {
  if (!state_->db) {
    if (error) *error = "catalog database not open";
    return false;
  }
  char* errmsg = nullptr;
  if (sqlite3_exec(state_->db, "BEGIN", nullptr, nullptr, &errmsg) != SQLITE_OK) {
    if (error) *error = errmsg ? errmsg : "BEGIN failed";
    sqlite3_free(errmsg);
    return false;
  }
  const std::string sql_copy(sql_text);
  if (sqlite3_exec(state_->db, sql_copy.c_str(), nullptr, nullptr, &errmsg) != SQLITE_OK) {
    if (error) *error = "sql patch (" + std::string(origin_label) + "): " + (errmsg ? errmsg : "error");
    sqlite3_free(errmsg);
    sqlite3_exec(state_->db, "ROLLBACK", nullptr, nullptr, nullptr);
    return false;
  }
  if (sqlite3_exec(state_->db, "COMMIT", nullptr, nullptr, &errmsg) != SQLITE_OK) {
    if (error) *error = errmsg ? errmsg : "COMMIT failed";
    sqlite3_free(errmsg);
    sqlite3_exec(state_->db, "ROLLBACK", nullptr, nullptr, nullptr);
    return false;
  }
  schema_.patches_applied.emplace_back(origin_label);
  return auto_refresh ? refresh(error) : true;
}

bool ForzaSqliteCatalog::has_table(std::string_view table_name) const {
  return state_->table_exact.count(shift::core::lower_ascii(table_name)) > 0;
}

bool ForzaSqliteCatalog::has_column(std::string_view table_name, std::string_view column_name) const {
  auto it = state_->cols_by_table_lower.find(shift::core::lower_ascii(table_name));
  if (it == state_->cols_by_table_lower.end()) return false;
  const std::string col_low = shift::core::lower_ascii(column_name);
  for (const auto& c : it->second) {
    if (shift::core::lower_ascii(c) == col_low) return true;
  }
  return false;
}

std::vector<std::string> ForzaSqliteCatalog::table_names() const {
  std::vector<std::string> out;
  out.reserve(state_->table_exact.size());
  for (const auto& [_, exact] : state_->table_exact) out.push_back(exact);
  std::sort(out.begin(), out.end());
  return out;
}

bool ForzaSqliteCatalog::refresh(std::string* error) {
  if (!state_->db) {
    if (error) *error = "catalog database not open";
    return false;
  }

  state_->index_schema();
  const auto kept_patches = schema_.patches_applied;
  schema_ = CatalogSchemaInfo{};
  schema_.patches_applied = kept_patches;
  schema_.table_count = state_->table_exact.size();
  schema_.has_road_trips = has_table("RoadTrips");
  schema_.has_perks = has_table("Perks");
  schema_.has_digital_gauges = has_table("List_DigitalGauges");
  schema_.has_champ_series = has_table("ChampSeries");
  schema_.has_event_buckets = has_column("EventRestrictions", "BucketId");

  if (!profile_hint_.empty()) {
    schema_.detected_profile = profile_hint_;
  } else if (schema_.has_road_trips && schema_.has_perks) {
    schema_.detected_profile = "fh2";
  } else if (has_table("CareerWristbandLevels") || has_table("FirstTimeCareerDrivers")) {
    schema_.detected_profile = "fh1";
  } else if (schema_.has_digital_gauges || schema_.has_champ_series) {
    schema_.detected_profile = has_table("Autovista") ? "fm4" : "fm3";
  } else {
    schema_.detected_profile = "generic";
  }

  makes_.clear();
  cars_.clear();
  tracks_.clear();
  events_.clear();
  car_by_id_.clear();
  car_by_media_.clear();
  make_by_id_.clear();
  track_by_id_.clear();

  // 1. List_CarMake
  if (auto it = state_->table_exact.find("list_carmake"); it != state_->table_exact.end()) {
    ColSelector sel(state_->cols_by_table_lower["list_carmake"]);
    const int c_id = sel.pick({"ID", "Id"});
    const int c_name = sel.pick({"DisplayName", "Name"});
    const int c_code = sel.pick({"ManufacturerCode"});
    const int c_country = sel.pick({"CountryID"});
    const int c_icon = sel.pick({"IconPath"});
    if (!sel.selected.empty()) {
      const std::string sql = "SELECT " + sel.select_list() + " FROM " + quote_id(it->second);
      sqlite3_stmt* st = nullptr;
      if (sqlite3_prepare_v2(state_->db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
          CatalogMake m;
          m.id = col_i64(st, c_id);
          m.display_name = col_text(st, c_name);
          m.manufacturer_code = col_text(st, c_code);
          m.country_id = col_i64(st, c_country);
          m.icon_path = col_text(st, c_icon);
          make_by_id_[m.id] = makes_.size();
          makes_.push_back(std::move(m));
        }
        sqlite3_finalize(st);
      }
    }
  }

  // 1b. Optional List_Cylinders, List_Aspiration, and Combo_Colors lookup maps for Data_Car.
  std::unordered_map<int64_t, CylinderInfo> cylinders_by_id;
  if (has_table("List_Cylinders")) {
    auto it = state_->table_exact.find("list_cylinders");
    auto cit = state_->cols_by_table_lower.find("list_cylinders");
    if (it != state_->table_exact.end() && cit != state_->cols_by_table_lower.end()) {
      ColSelector sel(cit->second);
      const int c_id = sel.pick({"Id", "ID"});
      const int c_num = sel.pick({"NumCylinders", "Cylinders"});
      const int c_rot = sel.pick({"IsRotary", "Rotary"});
      const int c_disp = sel.pick({"DisplayName", "Name"});
      if (c_id >= 0 && c_num >= 0) {
        const std::string sql = "SELECT " + sel.select_list() + " FROM " + quote_id(it->second);
        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2(state_->db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
          while (sqlite3_step(st) == SQLITE_ROW) {
            if (!col_has_value(st, c_id)) continue;
            const int64_t id = col_i64(st, c_id);
            CylinderInfo info;
            info.count = static_cast<int32_t>(col_i64(st, c_num, 0));
            if (c_rot >= 0 && col_has_value(st, c_rot)) {
              info.is_rotary = col_i64(st, c_rot, 0) != 0;
            } else if (c_disp >= 0) {
              const std::string low = shift::core::lower_ascii(col_text(st, c_disp));
              info.is_rotary = (low.find("rotary") != std::string::npos || low.find("wankel") != std::string::npos);
            }
            cylinders_by_id[id] = info;
          }
          sqlite3_finalize(st);
        }
      }
    }
  }

  std::unordered_map<int64_t, char> aspiration_by_id;
  if (has_table("List_Aspiration")) {
    auto it = state_->table_exact.find("list_aspiration");
    auto cit = state_->cols_by_table_lower.find("list_aspiration");
    if (it != state_->table_exact.end() && cit != state_->cols_by_table_lower.end()) {
      ColSelector sel(cit->second);
      const int c_id = sel.pick({"Id", "ID"});
      const int c_name = sel.pick({"Name"});
      const int c_disp = sel.pick({"DisplayName"});
      if (c_id >= 0) {
        const std::string sql = "SELECT " + sel.select_list() + " FROM " + quote_id(it->second);
        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2(state_->db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
          while (sqlite3_step(st) == SQLITE_ROW) {
            if (!col_has_value(st, c_id)) continue;
            const int64_t id = col_i64(st, c_id);
            std::string label = col_text(st, c_name);
            if (label.empty()) label = col_text(st, c_disp);
            aspiration_by_id[id] = decode_aspiration_name(label, id);
          }
          sqlite3_finalize(st);
        }
      }
    }
  }

  struct HeroPaintInfo {
    std::array<float, 3> rgb{0.82f, 0.14f, 0.12f};
    uint32_t raw_rgb = 0u, swatch_count = 0u;
    bool metallic = true;
    int64_t sequence = std::numeric_limits<int64_t>::max();
  };
  std::unordered_map<int64_t, HeroPaintInfo> hero_paint_by_car;
  if (has_table("Combo_Colors")) {
    auto it = state_->table_exact.find("combo_colors");
    auto cit = state_->cols_by_table_lower.find("combo_colors");
    if (it != state_->table_exact.end() && cit != state_->cols_by_table_lower.end()) {
      ColSelector sel(cit->second);
      const int c_ord = sel.pick({"Ordinal", "CarID", "CarId"}), c_seq = sel.pick({"Sequence"});
      const int c_met = sel.pick({"Metallic"}), c_rgb = sel.pick({"RGB"});
      if (c_ord >= 0 && c_rgb >= 0) {
        std::string sql = "SELECT " + sel.select_list() + " FROM " + quote_id(it->second) + " WHERE " +
                          quote_id(sel.selected[static_cast<size_t>(c_rgb)]) + " IS NOT NULL";
        if (c_seq >= 0) {
          sql += " ORDER BY COALESCE(" + quote_id(sel.selected[static_cast<size_t>(c_seq)]) + ", 2147483647) ASC";
        }
        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2(state_->db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
          while (sqlite3_step(st) == SQLITE_ROW) {
            if (!col_has_value(st, c_ord)) continue;
            std::array<float, 3> rgb{};
            if (!decode_packed_rgb(st, c_rgb, rgb)) continue;
            const int64_t ordinal = col_i64(st, c_ord);
            const int64_t seq =
                (c_seq >= 0 && col_has_value(st, c_seq)) ? col_i64(st, c_seq) : std::numeric_limits<int64_t>::max();
            auto& info = hero_paint_by_car[ordinal];
            ++info.swatch_count;
            if (info.swatch_count == 1u || seq < info.sequence) {
              info.rgb = rgb;
              info.raw_rgb = (uint32_t(std::lround(rgb[0] * 255.0f)) << 16u) |
                             (uint32_t(std::lround(rgb[1] * 255.0f)) << 8u) | uint32_t(std::lround(rgb[2] * 255.0f));
              info.metallic = (c_met >= 0) ? (col_has_value(st, c_met) && col_f64(st, c_met, 0.0) != 0.0) : true;
              info.sequence = seq;
            }
          }
          sqlite3_finalize(st);
        }
      }
    }
  }

  // 2. Data_Car
  if (auto it = state_->table_exact.find("data_car"); it != state_->table_exact.end()) {
    ColSelector sel(state_->cols_by_table_lower["data_car"]);
    const int c_id = sel.pick({"Id", "ID"}), c_make = sel.pick({"MakeID"}), c_year = sel.pick({"Year"});
    const int c_disp = sel.pick({"DisplayName"}), c_short = sel.pick({"ModelShort"}), c_media = sel.pick({"MediaName"});
    const int c_cls = sel.pick({"ClassID"}), c_cost = sel.pick({"BaseCost"}), c_pi = sel.pick({"PerformanceIndex"});
    const int c_drive = sel.pick({"DriveTypeID"}), c_region = sel.pick({"RegionID"}),
              c_country = sel.pick({"CountryID"});
    const int c_wheel = sel.pick({"StockWheelID"}), c_gauge = sel.pick({"GaugeID"}),
              c_weight = sel.pick({"CurbWeight"});
    const int c_sel = sel.pick({"IsSelectable"}), c_drv = sel.pick({"IsDrivable"}), c_uni = sel.pick({"IsUnicorn"});
    const int c_liv = sel.pick({"HasLivery"}), c_rliv = sel.pick({"HasRaceLivery"});
    const int c_r_spd = sel.pick({"SpeedRating"}), c_r_hnd = sel.pick({"HandlingRating"});
    const int c_r_acc = sel.pick({"AccelerationRating"}), c_r_lnc = sel.pick({"LaunchRating"});
    const int c_r_brk = sel.pick({"BrakingRating"});
    const int c_cyl = has_column(it->second, "CylinderID") ? sel.pick({"CylinderID"}) : -1;
    const int c_asp = has_column(it->second, "AspirationTypeId")
                          ? sel.pick({"AspirationTypeId"})
                          : (has_column(it->second, "AspirationID") ? sel.pick({"AspirationID"}) : -1);
    if (!sel.selected.empty()) {
      const std::string sql = "SELECT " + sel.select_list() + " FROM " + quote_id(it->second);
      sqlite3_stmt* st = nullptr;
      if (sqlite3_prepare_v2(state_->db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
          CatalogCar c;
          c.id = col_i64(st, c_id);
          c.make_id = col_i64(st, c_make);
          c.year = static_cast<int32_t>(col_i64(st, c_year));
          c.display_name = col_text(st, c_disp);
          c.model_short = col_text(st, c_short);
          c.media_name = col_text(st, c_media);
          c.class_id = static_cast<int32_t>(col_i64(st, c_cls));
          c.base_cost = static_cast<int32_t>(col_i64(st, c_cost));
          c.performance_index = col_has_value(st, c_pi) ? raw_pi_to_shown_pi(col_f64(st, c_pi), state_->pi_bands) : 0;
          c.drive_type_id = static_cast<int32_t>(col_i64(st, c_drive));
          c.region_id = static_cast<int32_t>(col_i64(st, c_region));
          c.country_id = static_cast<int32_t>(col_i64(st, c_country));
          c.stock_wheel_id = col_i64(st, c_wheel);
          c.gauge_id = col_i64(st, c_gauge);
          c.curb_weight = normalize_curb_weight_kg(col_f64(st, c_weight));
          c.selectable = col_i64(st, c_sel, 1) != 0;
          c.drivable = col_i64(st, c_drv, 1) != 0;
          c.unicorn = col_i64(st, c_uni, 0) != 0;
          c.has_livery = col_i64(st, c_liv, 0) != 0;
          c.race_livery = col_i64(st, c_rliv, 0) != 0;
          auto read_rating = [&](int idx, bool& any_valid) -> float {
            if (!col_has_value(st, idx)) return 0.0f;
            const double v = col_f64(st, idx);
            if (!std::isfinite(v)) return 0.0f;
            any_valid = true;
            return static_cast<float>(std::clamp(v, 0.0, 10.0));
          };
          bool any_rating = false;
          c.ratings_0_10[0] = read_rating(c_r_spd, any_rating);
          c.ratings_0_10[1] = read_rating(c_r_hnd, any_rating);
          c.ratings_0_10[2] = read_rating(c_r_acc, any_rating);
          c.ratings_0_10[3] = read_rating(c_r_lnc, any_rating);
          c.ratings_0_10[4] = read_rating(c_r_brk, any_rating);
          c.has_ratings = any_rating;
          if (col_has_value(st, c_cyl)) {
            const int64_t cyl_id = col_i64(st, c_cyl);
            if (auto cyl_it = cylinders_by_id.find(cyl_id); cyl_it != cylinders_by_id.end()) {
              c.cylinder_count = cyl_it->second.count;
              c.is_rotary = cyl_it->second.is_rotary;
            } else {
              const CylinderInfo fb = fallback_cylinder_info(cyl_id);
              c.cylinder_count = fb.count;
              c.is_rotary = fb.is_rotary;
            }
          }
          if (col_has_value(st, c_asp)) {
            const int64_t asp_id = col_i64(st, c_asp);
            if (auto asp_it = aspiration_by_id.find(asp_id); asp_it != aspiration_by_id.end()) {
              c.aspiration_code = asp_it->second;
            } else {
              c.aspiration_code = fallback_aspiration_code(asp_id);
            }
          }
          if (auto pit = hero_paint_by_car.find(c.id); pit != hero_paint_by_car.end()) {
            c.oem_paint_rgb = pit->second.rgb;
            c.has_oem_paint = true;
            c.oem_paint_metallic = pit->second.metallic;
            // FM3 Data_Car omits HasRaceLivery; baked race/tuner/stock-car liveries live in nodamage*.xds RGB
            // (a == 0) and are tagged by HasLivery=1 with a single 0xA6A3A2 sentinel row in Combo_Colors.
            if (c_rliv < 0 && c.has_livery && pit->second.swatch_count == 1u && pit->second.raw_rgb == 0xA6A3A2u) {
              c.race_livery = true;
            }
          }
          car_by_id_[c.id] = cars_.size();
          if (!c.media_name.empty()) car_by_media_[shift::core::lower_ascii(c.media_name)] = cars_.size();
          cars_.push_back(std::move(c));
        }
        sqlite3_finalize(st);
      }
    }
  }

  // 3. Tracks
  if (auto it = state_->table_exact.find("tracks"); it != state_->table_exact.end()) {
    ColSelector sel(state_->cols_by_table_lower["tracks"]);
    const int c_id = sel.pick({"id", "Id", "ID"}), c_route = sel.pick({"RouteId"});
    const int c_disp = sel.pick({"DisplayName"}), c_short = sel.pick({"ShortDisplayName"});
    const int c_media = sel.pick({"MediaName"}), c_rib = sel.pick({"RibbonIndex"});
    const int c_rev_idx = sel.pick({"ReverseIndex"}), c_len = sel.pick({"Length"});
    const int c_act = sel.pick({"Active"}), c_home = sel.pick({"IsHomespace"}), c_isrev = sel.pick({"IsReverse"});
    if (!sel.selected.empty()) {
      const std::string sql = "SELECT " + sel.select_list() + " FROM " + quote_id(it->second);
      sqlite3_stmt* st = nullptr;
      if (sqlite3_prepare_v2(state_->db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
          CatalogTrack t;
          t.id = col_i64(st, c_id);
          t.route_id = static_cast<int32_t>(col_i64(st, c_route, t.id));
          t.display_name = col_text(st, c_disp);
          t.short_name = col_text(st, c_short);
          t.media_name = col_text(st, c_media);
          t.ribbon_index = static_cast<int32_t>(col_i64(st, c_rib));
          t.reverse_index = static_cast<int32_t>(col_i64(st, c_rev_idx, -1));
          t.length_meters = col_f64(st, c_len);
          t.active = col_i64(st, c_act, 1) != 0;
          t.is_homespace = col_i64(st, c_home, 0) != 0;
          t.is_reverse = col_i64(st, c_isrev, 0) != 0;
          track_by_id_[t.id] = tracks_.size();
          tracks_.push_back(std::move(t));
        }
        sqlite3_finalize(st);
      }
    }
  }

  // 4. Events + EventRestrictions
  std::unordered_map<int64_t, size_t> event_by_id;
  if (auto it = state_->table_exact.find("events"); it != state_->table_exact.end()) {
    ColSelector sel(state_->cols_by_table_lower["events"]);
    const int c_id = sel.pick({"Id", "ID"});
    const int c_name = sel.pick({"Name", "ShortName"});
    const int c_lvl = sel.pick({"Level"});
    const int c_ct = sel.pick({"CareerTypeId"});
    const int c_nr = sel.pick({"NumberOfRaces"});
    const int c_nd = sel.pick({"NumberOfDrivers"});
    const int c_cash = sel.pick({"CashPrize"});
    const int c_tcls = sel.pick({"TargetClass"});
    const int c_dlc = sel.pick({"IsDLC"});
    if (!sel.selected.empty()) {
      const std::string sql = "SELECT " + sel.select_list() + " FROM " + quote_id(it->second);
      sqlite3_stmt* st = nullptr;
      if (sqlite3_prepare_v2(state_->db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
          CatalogEvent e;
          e.id = col_i64(st, c_id);
          e.name = col_text(st, c_name);
          e.level = static_cast<int32_t>(col_i64(st, c_lvl));
          e.career_type_id = static_cast<int32_t>(col_i64(st, c_ct));
          e.number_of_races = static_cast<int32_t>(col_i64(st, c_nr, 1));
          e.number_of_drivers = static_cast<int32_t>(col_i64(st, c_nd, 8));
          e.cash_prize = static_cast<int32_t>(col_i64(st, c_cash));
          e.target_class = static_cast<int32_t>(col_i64(st, c_tcls));
          e.is_dlc = col_i64(st, c_dlc, 0) != 0;
          event_by_id[e.id] = events_.size();
          events_.push_back(std::move(e));
        }
        sqlite3_finalize(st);
      }
    }
  }

  if (auto it = state_->table_exact.find("eventrestrictions"); it != state_->table_exact.end()) {
    ColSelector sel(state_->cols_by_table_lower["eventrestrictions"]);
    const int c_eid = sel.pick({"EventID", "EventId"});
    const int c_bkt = sel.pick({"BucketId", "BucketID"});
    const int c_val = sel.pick({"Value"});
    const auto rules = shift::data::restriction_rules_for_id(schema_.detected_profile);
    if (c_eid >= 0 && c_val >= 0) {
      const std::string sql = "SELECT " + sel.select_list() + " FROM " + quote_id(it->second);
      sqlite3_stmt* st = nullptr;
      if (sqlite3_prepare_v2(state_->db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
          const int64_t eid = col_i64(st, c_eid);
          const int64_t bkt = (c_bkt >= 0) ? col_i64(st, c_bkt, 0) : 0;
          const std::string val = col_text(st, c_val);
          ++schema_.restriction_rows_total;
          const auto dec = shift::data::decode_restriction_value(val, rules);
          if (dec.ok()) {
            ++schema_.restriction_rows_decoded;
            auto eit = event_by_id.find(eid);
            if (eit != event_by_id.end() && bkt >= 0 && bkt < shift::data::kRestrictionBuckets) {
              events_[eit->second].restrictions.buckets[size_t(bkt)] = dec.set;
            }
          }
        }
        sqlite3_finalize(st);
      }
    }
  }
  enrich_car_metadata();
  return true;
}

const CatalogCar* ForzaSqliteCatalog::find_car(int64_t id) const {
  auto it = car_by_id_.find(id);
  return it == car_by_id_.end() ? nullptr : &cars_[it->second];
}

const CatalogCar* ForzaSqliteCatalog::find_car_by_media(std::string_view media_name) const {
  auto it = car_by_media_.find(shift::core::lower_ascii(media_name));
  return it == car_by_media_.end() ? nullptr : &cars_[it->second];
}

const CatalogMake* ForzaSqliteCatalog::find_make(int64_t id) const {
  auto it = make_by_id_.find(id);
  return it == make_by_id_.end() ? nullptr : &makes_[it->second];
}

const CatalogTrack* ForzaSqliteCatalog::find_track(int64_t id) const {
  auto it = track_by_id_.find(id);
  return it == track_by_id_.end() ? nullptr : &tracks_[it->second];
}

CatalogCarPhysics ForzaSqliteCatalog::query_car_physics(int64_t car_id) const {
  CatalogCarPhysics out;
  if (!state_->db) return out;

  auto table_it = state_->table_exact.find("data_car");
  auto cols_it = state_->cols_by_table_lower.find("data_car");
  if (table_it == state_->table_exact.end() || cols_it == state_->cols_by_table_lower.end()) {
    return out;
  }

  ColSelector sel(cols_it->second);
  const int c_id = sel.pick({"Id", "ID"});
  if (c_id < 0) return out;
  const std::string id_col = sel.selected[static_cast<size_t>(c_id)];

  const int c_weight = sel.pick({"CurbWeight"});
  const int c_wdist = sel.pick({"WeightDistribution"});
  const int c_gears = sel.pick({"NumGears"});
  const int c_drive = sel.pick({"DriveTypeID"});
  const int c_power = sel.pick({"SimPeakPower"});
  const int c_torque = sel.pick({"SimPeakTorque"});
  const int c_redline = sel.pick({"SimRedlineAngVel"});
  const int c_peak_ang = sel.pick({"SimPeakAngVel"});
  const int c_drag = sel.pick({"BodyAeroLongitudinalDrag"});
  const int c_df_front = sel.pick({"BodyAeroForwardDownforceFront"});
  const int c_df_rear = sel.pick({"BodyAeroForwardDownforceRear"});
  const int c_off_pow = sel.pick({"OffRoadEnginePowerScale"});
  const int c_off_fgrip = sel.pick({"OffRoadFrontWheelGripScale"});
  const int c_off_rgrip = sel.pick({"OffRoadRearWheelGripScale"});
  const int c_lat_g = sel.pick({"SimLatGees120MPH"});
  const int c_top_spd = sel.pick({"SimTopSpeed"});
  const int c_pi = sel.pick({"PerformanceIndex"});

  const std::string sql = "SELECT " + sel.select_list() + " FROM " + quote_id(table_it->second) + " WHERE " +
                          quote_id(id_col) + " = ? LIMIT 1";
  sqlite3_stmt* st = nullptr;
  if (sqlite3_prepare_v2(state_->db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) return out;
  sqlite3_bind_int64(st, 1, car_id);
  if (sqlite3_step(st) != SQLITE_ROW) {
    sqlite3_finalize(st);
    return out;
  }

  out.car_id = car_id;
  bool got_core_physics = false;

  if (col_has_value(st, c_weight)) {
    const double w = col_f64(st, c_weight);
    if (std::isfinite(w)) {
      if (w > 1.0 && w < 100.0) {
        out.mass_kg = w * 100.0;
        got_core_physics = true;
      } else if (w >= 300.0) {
        out.mass_kg = w;
        got_core_physics = true;
      }
    }
  }

  if (col_has_value(st, c_wdist)) {
    const double wd = col_f64(st, c_wdist);
    if (std::isfinite(wd)) {
      if (wd > 0.20 && wd < 0.85) {
        out.weight_dist_front = wd;
      } else if (wd > 20.0 && wd < 85.0) {
        out.weight_dist_front = wd * 0.01;
      }
    }
  }

  if (col_has_value(st, c_gears)) {
    const int64_t g = col_i64(st, c_gears);
    if (g >= 4 && g <= 8) out.num_gears = static_cast<int32_t>(g);
  }

  if (col_has_value(st, c_drive)) {
    const int64_t dt = col_i64(st, c_drive);
    out.drive_type = (dt == 1) ? 0 : ((dt == 3) ? 2 : 1);
  }

  if (col_has_value(st, c_power)) {
    const double raw_p = col_f64(st, c_power);
    if (std::isfinite(raw_p) && raw_p > 0.0) {
      double kw = raw_p;
      if (raw_p > 25000.0) {
        kw = raw_p * 0.001;
      } else if (raw_p > 20.0) {
        kw = raw_p * 0.1;
      }
      out.peak_power_kw = std::clamp(kw, 45.0, 1200.0);
      got_core_physics = true;
    }
  }

  if (col_has_value(st, c_torque)) {
    const double raw_t = col_f64(st, c_torque);
    if (std::isfinite(raw_t) && raw_t > 0.0) {
      const double nm = (raw_t < 30.0) ? (raw_t * 100.0) : raw_t;
      out.peak_torque_nm = std::clamp(nm, 80.0, 1800.0);
    }
  }

  if (col_has_value(st, c_redline)) {
    const double raw_r = col_f64(st, c_redline);
    if (std::isfinite(raw_r) && raw_r > 100.0) {
      const double rpm = (raw_r < 2000.0) ? (raw_r * 60.0 / (2.0 * kPi)) : raw_r;
      out.redline_rpm = std::clamp(rpm, 4500.0, 11500.0);
      out.rev_limit_rpm = out.redline_rpm + 350.0;
      got_core_physics = true;
    }
  } else if (col_has_value(st, c_peak_ang)) {
    const double raw_p = col_f64(st, c_peak_ang);
    if (std::isfinite(raw_p) && raw_p > 100.0) {
      const double peak_rpm = (raw_p < 2000.0) ? (raw_p * 60.0 / (2.0 * kPi)) : raw_p;
      out.redline_rpm = std::clamp(peak_rpm * 1.12, 4500.0, 11500.0);
      out.rev_limit_rpm = out.redline_rpm + 350.0;
      got_core_physics = true;
    }
  }

  if (col_has_value(st, c_drag)) {
    const double raw_drag = col_f64(st, c_drag);
    if (std::isfinite(raw_drag) && raw_drag > 0.0) {
      if (raw_drag > 5.0) {
        // ForzaTech BodyAeroLongitudinalDrag is in kgf at 150 mph (67.056 m/s).
        constexpr double kAero = 9.80665 / (67.056 * 67.056);
        const double drag_quad = raw_drag * kAero;
        const double cd = drag_quad / (0.5 * 1.225 * out.frontal_area_m2);
        out.drag_coeff = std::clamp(cd, 0.20, 0.75);
      } else if (raw_drag > 0.10 && raw_drag <= 1.5) {
        out.drag_coeff = std::clamp(raw_drag, 0.20, 0.75);
      }
    }
  }

  if (col_has_value(st, c_df_front)) {
    const double raw_df = col_f64(st, c_df_front);
    if (std::isfinite(raw_df)) {
      out.front_downforce_n = std::clamp(raw_df * 9.80665, 0.0, 10000.0);
    }
  }

  if (col_has_value(st, c_df_rear)) {
    const double raw_df = col_f64(st, c_df_rear);
    if (std::isfinite(raw_df)) {
      out.rear_downforce_n = std::clamp(raw_df * 9.80665, 0.0, 10000.0);
    }
  }

  if (col_has_value(st, c_off_pow)) {
    const double v = col_f64(st, c_off_pow);
    if (std::isfinite(v) && v > 0.05) out.offroad_power_scale = std::clamp(v, 0.35, 1.50);
  }
  if (col_has_value(st, c_off_fgrip)) {
    const double v = col_f64(st, c_off_fgrip);
    if (std::isfinite(v) && v > 0.05) out.offroad_front_grip_scale = std::clamp(v, 0.35, 1.50);
  }
  if (col_has_value(st, c_off_rgrip)) {
    const double v = col_f64(st, c_off_rgrip);
    if (std::isfinite(v) && v > 0.05) out.offroad_rear_grip_scale = std::clamp(v, 0.35, 1.50);
  }

  const double lat_g = col_has_value(st, c_lat_g) ? col_f64(st, c_lat_g) : 0.0;
  const int32_t pi = col_has_value(st, c_pi) ? raw_pi_to_shown_pi(col_f64(st, c_pi), state_->pi_bands) : 0;
  if (std::isfinite(lat_g) && lat_g > 0.40 && lat_g < 3.0) {
    out.tyre_grip_scale = std::clamp(0.94 + (lat_g - 0.75) * 0.40, 0.94, 1.28);
  } else if (pi > 0) {
    const double t = std::clamp((static_cast<double>(pi) - 200.0) / 799.0, 0.0, 1.0);
    out.tyre_grip_scale = std::clamp(0.94 + t * 0.34, 0.94, 1.28);
  }

  const double raw_top_spd = col_has_value(st, c_top_spd) ? col_f64(st, c_top_spd) : 0.0;
  sqlite3_finalize(st);

  // Query stock gear ratios and final drive from List_UpgradeDrivetrainTransmission when present.
  bool loaded_final_drive = false;
  auto tr_tbl = state_->table_exact.find("list_upgradedrivetraintransmission");
  auto tr_cols = state_->cols_by_table_lower.find("list_upgradedrivetraintransmission");
  if (tr_tbl != state_->table_exact.end() && tr_cols != state_->cols_by_table_lower.end()) {
    int64_t lookup_key = car_id;
    std::string key_col;

    // Resolve DrivetrainID via List_UpgradeDrivetrain if present.
    auto dt_tbl = state_->table_exact.find("list_upgradedrivetrain");
    auto dt_cols = state_->cols_by_table_lower.find("list_upgradedrivetrain");
    if (dt_tbl != state_->table_exact.end() && dt_cols != state_->cols_by_table_lower.end() &&
        has_column(tr_tbl->second, "DrivetrainID")) {
      ColSelector dt_sel(dt_cols->second);
      const int dt_ord = dt_sel.pick({"Ordinal", "CarID"});
      const int dt_id = dt_sel.pick({"DrivetrainID"});
      const int dt_stock = dt_sel.pick({"IsStock"});
      if (dt_ord >= 0 && dt_id >= 0) {
        std::string dt_sql = "SELECT " + quote_id(dt_sel.selected[static_cast<size_t>(dt_id)]) + " FROM " +
                             quote_id(dt_tbl->second) + " WHERE " +
                             quote_id(dt_sel.selected[static_cast<size_t>(dt_ord)]) + " = ?";
        if (dt_stock >= 0) {
          dt_sql += " AND " + quote_id(dt_sel.selected[static_cast<size_t>(dt_stock)]) + " = 1";
        }
        dt_sql += " LIMIT 1";
        sqlite3_stmt* dt_st = nullptr;
        if (sqlite3_prepare_v2(state_->db, dt_sql.c_str(), -1, &dt_st, nullptr) == SQLITE_OK) {
          sqlite3_bind_int64(dt_st, 1, car_id);
          if (sqlite3_step(dt_st) == SQLITE_ROW && sqlite3_column_type(dt_st, 0) != SQLITE_NULL) {
            lookup_key = sqlite3_column_int64(dt_st, 0);
            key_col = "DrivetrainID";
          }
          sqlite3_finalize(dt_st);
        }
      }
    }
    if (key_col.empty()) {
      if (has_column(tr_tbl->second, "Ordinal")) {
        key_col = "Ordinal";
      } else if (has_column(tr_tbl->second, "CarID")) {
        key_col = "CarID";
      }
    }

    if (!key_col.empty()) {
      ColSelector tr_sel(tr_cols->second);
      const int t_key = tr_sel.pick({key_col});
      const int t_stock = tr_sel.pick({"IsStock"});
      const int t_fd = tr_sel.pick({"FinalDriveRatio"});
      const int t_ng = tr_sel.pick({"NumGears"});
      const int t_g0 = tr_sel.pick({"GearRatio0"});
      int t_g[8];
      for (int i = 0; i < 8; ++i) {
        const std::string gname = "GearRatio" + std::to_string(i + 1);
        t_g[i] = tr_sel.pick({gname});
      }
      if (t_key >= 0 && !tr_sel.selected.empty()) {
        std::string tr_sql = "SELECT " + tr_sel.select_list() + " FROM " + quote_id(tr_tbl->second) + " WHERE " +
                             quote_id(tr_sel.selected[static_cast<size_t>(t_key)]) + " = ?";
        if (t_stock >= 0) {
          tr_sql += " AND " + quote_id(tr_sel.selected[static_cast<size_t>(t_stock)]) + " = 1";
        }
        tr_sql += " LIMIT 1";
        sqlite3_stmt* tr_st = nullptr;
        if (sqlite3_prepare_v2(state_->db, tr_sql.c_str(), -1, &tr_st, nullptr) == SQLITE_OK) {
          sqlite3_bind_int64(tr_st, 1, lookup_key);
          if (sqlite3_step(tr_st) == SQLITE_ROW) {
            if (col_has_value(tr_st, t_fd)) {
              const double fd = col_f64(tr_st, t_fd);
              if (std::isfinite(fd) && fd > 1.5 && fd < 7.0) {
                out.final_drive = fd;
                loaded_final_drive = true;
              }
            }
            const bool ng_includes_rev = col_has_value(tr_st, t_g0) && col_f64(tr_st, t_g0) < 0.0;
            const int max_gears =
                col_has_value(tr_st, t_ng)
                    ? std::clamp(static_cast<int>(col_i64(tr_st, t_ng)) - (ng_includes_rev ? 1 : 0), 4, 8)
                    : 8;
            std::vector<double> ratios;
            for (int i = 0; i < max_gears && i < 8; ++i) {
              if (!col_has_value(tr_st, t_g[i])) continue;
              const double r = col_f64(tr_st, t_g[i]);
              if (std::isfinite(r) && r > 0.3 && r < 7.0) ratios.push_back(r);
            }
            if (ratios.size() >= 4) {
              out.gear_ratios = std::move(ratios);
              out.num_gears = static_cast<int32_t>(out.gear_ratios.size());
            }
          }
          sqlite3_finalize(tr_st);
        }
      }
    }
  }

  if (out.gear_ratios.empty()) {
    out.num_gears = std::clamp(out.num_gears, 4, 8);
    out.gear_ratios = synthesize_gear_ratios(out.num_gears);
  }

  if (!loaded_final_drive && std::isfinite(raw_top_spd) && raw_top_spd > 25.0 && !out.gear_ratios.empty()) {
    const double v_top_mps = (raw_top_spd > 140.0) ? (raw_top_spd * 0.44704) : raw_top_spd;
    const double omega_eng = out.redline_rpm * (2.0 * kPi / 60.0);
    const double omega_wheel = v_top_mps / 0.33;
    if (omega_wheel > 1.0 && out.gear_ratios.back() > 0.2) {
      out.final_drive = std::clamp((omega_eng / omega_wheel) / out.gear_ratios.back(), 2.50, 4.80);
    }
  }

  out.loaded_from_db = got_core_physics;
  return out;
}

std::vector<CatalogPaintSwatch> ForzaSqliteCatalog::query_car_oem_paints(int64_t car_id) const {
  std::vector<CatalogPaintSwatch> out;
  if (!state_->db || !has_table("Combo_Colors")) return out;
  auto table_it = state_->table_exact.find("combo_colors");
  auto cols_it = state_->cols_by_table_lower.find("combo_colors");
  if (table_it == state_->table_exact.end() || cols_it == state_->cols_by_table_lower.end()) return out;
  ColSelector sel(cols_it->second);
  const int c_ord = sel.pick({"Ordinal", "CarID", "CarId"}), c_seq = sel.pick({"Sequence"});
  const int c_met = sel.pick({"Metallic"}), c_rgb = sel.pick({"RGB"}), c_btex = sel.pick({"BaseTexture"});
  if (c_ord < 0 || c_rgb < 0) return out;
  const bool join_exc = c_seq >= 0 && has_table("Combo_Colors_Exceptions");
  std::string sel_cols;
  for (size_t i = 0; i < sel.selected.size(); ++i) sel_cols += (i ? ", c." : "c.") + quote_id(sel.selected[i]);
  if (join_exc) sel_cols += ", e.\"HasStripe\", e.\"ColorStripe\"";
  std::string sql = "SELECT " + sel_cols + " FROM " + quote_id(table_it->second) + " c";
  if (join_exc)
    sql += " LEFT JOIN \"Combo_Colors_Exceptions\" e ON e.\"Ordinal\" = c." + quote_id(sel.selected[size_t(c_ord)]) +
           " AND e.\"Sequence\" = c." + quote_id(sel.selected[size_t(c_seq)]);
  sql += " WHERE c." + quote_id(sel.selected[size_t(c_ord)]) + " = ? AND c." + quote_id(sel.selected[size_t(c_rgb)]) +
         " IS NOT NULL";
  if (c_seq >= 0) sql += " ORDER BY COALESCE(c." + quote_id(sel.selected[size_t(c_seq)]) + ", 2147483647) ASC";
  sqlite3_stmt* st = nullptr;
  if (sqlite3_prepare_v2(state_->db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) return out;
  sqlite3_bind_int64(st, 1, car_id);
  const int c_hs = int(sel.selected.size()), c_cs = c_hs + 1;
  while (sqlite3_step(st) == SQLITE_ROW) {
    CatalogPaintSwatch swatch;
    if (!decode_packed_rgb(st, c_rgb, swatch.rgb)) continue;
    swatch.metallic = (c_met >= 0) ? (col_has_value(st, c_met) && col_f64(st, c_met, 0.0) != 0.0) : true;
    swatch.sequence = (c_seq >= 0) ? static_cast<int32_t>(col_i64(st, c_seq, 0)) : 0;
    if (c_btex >= 0 && col_has_value(st, c_btex)) swatch.base_texture = col_text(st, c_btex);
    if (join_exc && col_has_value(st, c_hs) && col_i64(st, c_hs, 0) != 0) {
      swatch.has_stripe = true;
      (void)decode_packed_rgb(st, c_cs, swatch.stripe_rgb);
    }
    out.push_back(std::move(swatch));
  }
  sqlite3_finalize(st);
  return out;
}

const char* upgrade_category_name(UpgradeCategory category) noexcept {
  switch (category) {
    case UpgradeCategory::kEngine:
      return "Engine";
    case UpgradeCategory::kExhaust:
      return "Exhaust";
    case UpgradeCategory::kIntake:
      return "Intake";
    case UpgradeCategory::kAspiration:
      return "Aspiration";
    case UpgradeCategory::kTurbo:
      return "Turbo";
    case UpgradeCategory::kBrakes:
      return "Brakes";
    case UpgradeCategory::kSuspension:
      return "Suspension";
    case UpgradeCategory::kAntiRollBars:
      return "Anti-Roll Bars";
    case UpgradeCategory::kWeightReduction:
      return "Weight Reduction";
    case UpgradeCategory::kTires:
      return "Tires";
    case UpgradeCategory::kTransmission:
      return "Transmission";
    case UpgradeCategory::kDifferential:
      return "Differential";
    case UpgradeCategory::kClutch:
      return "Clutch";
    case UpgradeCategory::kAero:
      return "Aero";
    case UpgradeCategory::kEngineSwap:
      return "Engine Swap";
    case UpgradeCategory::kDrivetrainSwap:
      return "Drivetrain Swap";
    case UpgradeCategory::kAspirationSwap:
      return "Aspiration Swap";
  }
  return "Unknown";
}

namespace {

constexpr double kGravity = 9.80665;
constexpr double kAero150MphMps = 67.056;
constexpr double kAeroKgfToQuad = kGravity / (kAero150MphMps * kAero150MphMps);

constexpr int64_t make_synthetic_part_id(UpgradeCategory cat, int32_t level) {
  return -(static_cast<int64_t>(cat) * 1000LL + static_cast<int64_t>(level) + 1LL);
}

bool decode_synthetic_part_id(int64_t id, UpgradeCategory& out_cat, int32_t& out_level) {
  if (id >= 0) return false;
  const int64_t v = (-id) - 1LL;
  const int64_t c = v / 1000LL;
  const int64_t l = v % 1000LL;
  if (c < 0 || c > static_cast<int64_t>(UpgradeCategory::kAspirationSwap)) return false;
  out_cat = static_cast<UpgradeCategory>(c);
  out_level = static_cast<int32_t>(l);
  return true;
}

const char* tier_name(int32_t level) {
  switch (level) {
    case 0:
      return "Stock";
    case 1:
      return "Street";
    case 2:
      return "Sport";
    case 3:
      return "Race";
    case 4:
      return "Rally";
    default:
      return "Custom";
  }
}

int32_t drivetype_db_to_layout(int64_t db_drivetype_id) {
  if (db_drivetype_id == 1) return 0;  // FWD
  if (db_drivetype_id == 3) return 2;  // AWD
  return 1;                            // RWD
}

int32_t layout_to_drivetype_db(int32_t layout) {
  if (layout == 0) return 1;  // FWD
  if (layout == 2) return 3;  // AWD
  return 2;                   // RWD
}

int32_t class_id_from_pi(int32_t pi) {
  if (pi <= 200) return 0;
  if (pi <= 300) return 1;
  if (pi <= 400) return 2;
  if (pi <= 500) return 3;
  if (pi <= 600) return 4;
  if (pi <= 700) return 5;
  if (pi <= 800) return 6;
  if (pi <= 900) return 7;
  if (pi < 999) return 8;
  return 9;
}

double compute_perf_score(const CatalogCarPhysicsRows& r) {
  const double mass = std::max(450.0, r.curb_mass_kg);
  const double pwr = std::max(0.02, r.peak_power_kw / mass);
  const double twr = std::max(0.04, r.peak_torque_nm / mass);
  const double grip = std::max(0.50, r.tire_grip_scale);
  const double df_g = std::max(0.0, (r.front_downforce_n + r.rear_downforce_n) / (mass * kGravity));
  const double brake_cap = std::max(0.50, (r.brake_torque_nm / (mass * 2.2)) * r.brake_friction_scale);
  const double cog_bonus = std::clamp((0.55 - r.cog_height_m) * 45.0, -15.0, 22.0);
  const double drive_bonus =
      (r.drivetrain_layout == 2) ? (19.0 + 26.0 * std::min(pwr, 0.55)) : (r.drivetrain_layout == 1 ? 6.0 : 0.0);
  const double shift_bonus = std::clamp((0.20 - r.gear_shift_time_s) * 90.0, 0.0, 16.0);
  const double diff_bonus =
      std::clamp((r.diff_rear_accel_lock + r.diff_front_accel_lock + r.diff_center_lock) / 3500.0 * 6.0, 0.0, 8.0);
  const double susp_ratio = (r.front_spring_rate_n_per_m + r.rear_spring_rate_n_per_m) / (2.0 * mass * 34.0);
  const double susp_bonus = std::clamp((susp_ratio - 1.0) * 10.0, -4.0, 12.0);
  const double arb_ratio = (r.front_arb_stiffness + r.rear_arb_stiffness) / (2.0 * mass * 12.0);
  const double arb_bonus = std::clamp((arb_ratio - 1.0) * 5.0, -3.0, 6.0);
  const double drag_pen = std::max(0.0, r.drag_cd - 0.30) * 16.0;

  return 265.0 * std::log(pwr * 10.0 + 0.35) + 55.0 * std::log(twr * 8.0 + 0.35) + 215.0 * (grip - 1.0) + 78.0 * df_g +
         28.0 * (brake_cap - 1.0) + 18.0 * (r.chassis_stiffness_scale - 1.0) + cog_bonus + drive_bonus + shift_bonus +
         diff_bonus + susp_bonus + arb_bonus - drag_pen;
}

struct SchemaView {
  sqlite3* db = nullptr;
  const std::unordered_map<std::string, std::string>& table_exact;
  const std::unordered_map<std::string, std::vector<std::string>>& cols_by_table_lower;

  std::string find_table(std::initializer_list<std::string_view> candidates) const {
    for (std::string_view cand : candidates) {
      auto it = table_exact.find(shift::core::lower_ascii(cand));
      if (it != table_exact.end()) return it->second;
    }
    return {};
  }

  std::string find_col(std::string_view table_name, std::initializer_list<std::string_view> candidates) const {
    auto it = cols_by_table_lower.find(shift::core::lower_ascii(table_name));
    if (it == cols_by_table_lower.end()) return {};
    for (std::string_view cand : candidates) {
      const std::string low = shift::core::lower_ascii(cand);
      for (const auto& c : it->second) {
        if (shift::core::lower_ascii(c) == low) return c;
      }
    }
    return {};
  }

  static void record_table(std::vector<std::string>& tables_loaded, const std::string& exact) {
    if (exact.empty()) return;
    if (std::find(tables_loaded.begin(), tables_loaded.end(), exact) == tables_loaded.end()) {
      tables_loaded.push_back(exact);
    }
  }

  bool load_row_by_sql(const std::string& sql, const std::vector<int64_t>& params, const std::string& table_exact_name,
                       const std::string& group, std::map<std::string, double>& values,
                       std::vector<std::string>* tables_loaded = nullptr,
                       std::map<std::string, std::string>* text_cols = nullptr) const {
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) return false;
    for (size_t i = 0; i < params.size(); ++i) {
      sqlite3_bind_int64(st, static_cast<int>(i + 1), params[i]);
    }
    bool found = false;
    if (sqlite3_step(st) == SQLITE_ROW) {
      found = true;
      const int n = sqlite3_column_count(st);
      const bool mirror_phys = (!table_exact_name.empty() && lower_ascii(table_exact_name) != lower_ascii(group));
      for (int c = 0; c < n; ++c) {
        const char* cname = sqlite3_column_name(st, c);
        if (!cname) continue;
        const int t = sqlite3_column_type(st, c);
        if (t == SQLITE_INTEGER || t == SQLITE_FLOAT) {
          const double v = sqlite3_column_double(st, c);
          values[group + "." + cname] = v;
          if (mirror_phys) values[table_exact_name + "." + cname] = v;
        } else if (t == SQLITE_TEXT && text_cols) {
          const unsigned char* txt = sqlite3_column_text(st, c);
          if (txt) (*text_cols)[cname] = reinterpret_cast<const char*>(txt);
        }
      }
      if (tables_loaded) record_table(*tables_loaded, table_exact_name);
    }
    sqlite3_finalize(st);
    return found;
  }

  bool load_row_key(const std::string& table_exact_name, std::initializer_list<std::string_view> key_cols,
                    int64_t key_val, const std::string& group, std::map<std::string, double>& values,
                    std::vector<std::string>* tables_loaded = nullptr,
                    std::map<std::string, std::string>* text_cols = nullptr) const {
    if (table_exact_name.empty()) return false;
    const std::string kcol = find_col(table_exact_name, key_cols);
    if (kcol.empty()) return false;
    const std::string sql = "SELECT * FROM " + quote_id(table_exact_name) + " WHERE " + quote_id(kcol) + " = ? LIMIT 1";
    return load_row_by_sql(sql, {key_val}, table_exact_name, group, values, tables_loaded, text_cols);
  }

  bool load_curve_row(const std::string& table_exact_name, std::initializer_list<std::string_view> key_cols,
                      int64_t key_val, std::initializer_list<std::string_view> count_cols, const std::string& group,
                      std::map<std::string, double>* values, std::vector<double>& out_samples,
                      std::vector<std::string>* tables_loaded = nullptr, double* out_friction_scale = nullptr) const {
    out_samples.clear();
    if (table_exact_name.empty()) return false;
    const std::string kcol = find_col(table_exact_name, key_cols);
    if (kcol.empty()) return false;
    const std::string ccol = find_col(table_exact_name, count_cols);
    const std::string sql = "SELECT * FROM " + quote_id(table_exact_name) + " WHERE " + quote_id(kcol) + " = ? LIMIT 1";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(st, 1, key_val);
    bool found = false;
    if (sqlite3_step(st) == SQLITE_ROW) {
      found = true;
      const int n = sqlite3_column_count(st);
      int sample_count = 0;
      if (!ccol.empty()) {
        const std::string clow = shift::core::lower_ascii(ccol);
        for (int c = 0; c < n; ++c) {
          const char* nm = sqlite3_column_name(st, c);
          if (nm && shift::core::lower_ascii(nm) == clow) {
            sample_count = static_cast<int>(sqlite3_column_int64(st, c));
            break;
          }
        }
      }
      int max_idx = -1;
      std::vector<std::pair<int, double>> pairs;
      for (int c = 0; c < n; ++c) {
        const char* nm = sqlite3_column_name(st, c);
        if (!nm) continue;
        const std::string name = nm;
        const int t = sqlite3_column_type(st, c);
        if (name.size() > 1 && (name[0] == 'v' || name[0] == 'V') &&
            std::isdigit(static_cast<unsigned char>(name[1]))) {
          if (t == SQLITE_INTEGER || t == SQLITE_FLOAT) {
            const int idx = std::atoi(name.c_str() + 1);
            if (idx >= 0 && (sample_count <= 0 || idx < sample_count)) {
              pairs.emplace_back(idx, sqlite3_column_double(st, c));
              if (idx > max_idx) max_idx = idx;
            }
          }
        } else if (t == SQLITE_INTEGER || t == SQLITE_FLOAT) {
          const double v = sqlite3_column_double(st, c);
          if (values && !group.empty()) (*values)[group + "." + name] = v;
          if (out_friction_scale && shift::core::lower_ascii(name) == "frictionscale") *out_friction_scale = v;
        }
      }
      const int final_n = (sample_count > 0) ? sample_count : (max_idx + 1);
      if (final_n > 0) {
        out_samples.assign(static_cast<size_t>(final_n), 0.0);
        for (const auto& [idx, val] : pairs) {
          if (idx >= 0 && idx < final_n) out_samples[static_cast<size_t>(idx)] = val;
        }
      }
      if (tables_loaded) record_table(*tables_loaded, table_exact_name);
    }
    sqlite3_finalize(st);
    return found;
  }
};

struct PartLoadResult {
  bool found = false;
  bool satisfied_upgrade = false;
  int32_t loaded_level = 0;
  int64_t loaded_id = 0;
};

double get_val_ci(const std::map<std::string, double>& values, const std::string& group,
                  std::initializer_list<std::string_view> col_names, double fallback, bool* found_out = nullptr) {
  for (std::string_view col : col_names) {
    const std::string direct = group + "." + std::string(col);
    if (auto it = values.find(direct); it != values.end()) {
      if (found_out) *found_out = true;
      return it->second;
    }
  }
  const std::string prefix = shift::core::lower_ascii(group) + ".";
  for (std::string_view col : col_names) {
    const std::string target = prefix + shift::core::lower_ascii(col);
    for (const auto& [k, v] : values) {
      if (shift::core::lower_ascii(k) == target) {
        if (found_out) *found_out = true;
        return v;
      }
    }
  }
  if (found_out) *found_out = false;
  return fallback;
}

void erase_group_values(std::map<std::string, double>& values, const std::string& group) {
  const std::string prefix = shift::core::lower_ascii(group) + ".";
  for (auto it = values.begin(); it != values.end();) {
    const std::string low = shift::core::lower_ascii(it->first);
    if (low.size() >= prefix.size() && low.compare(0, prefix.size(), prefix) == 0) {
      it = values.erase(it);
    } else {
      ++it;
    }
  }
}

int32_t effective_category_level(const CatalogFittedParts& fitted, UpgradeCategory cat) {
  int32_t lvl = fitted.level_of(cat);
  if (auto pit = fitted.part_ids.find(cat); pit != fitted.part_ids.end()) {
    UpgradeCategory sc{};
    int32_t sl = 0;
    if (decode_synthetic_part_id(pit->second, sc, sl) && sc == cat) {
      return sl;
    }
  }
  return lvl;
}

int64_t effective_db_part_id(const CatalogFittedParts& fitted, UpgradeCategory cat, const std::string& canonical_group,
                             const std::string& phys_table) {
  if (auto tit = fitted.table_part_ids.find(canonical_group); tit != fitted.table_part_ids.end()) {
    return tit->second;
  }
  if (!phys_table.empty() && phys_table != canonical_group) {
    if (auto tit = fitted.table_part_ids.find(phys_table); tit != fitted.table_part_ids.end()) {
      return tit->second;
    }
  }
  if (auto pit = fitted.part_ids.find(cat); pit != fitted.part_ids.end() && pit->second > 0) {
    return pit->second;
  }
  return 0;
}

PartLoadResult load_upgrade_slot(const SchemaView& sv, const std::string& canonical_group,
                                 std::initializer_list<std::string_view> table_aliases,
                                 std::initializer_list<std::string_view> key_cols, int64_t key_val, UpgradeCategory cat,
                                 const CatalogFittedParts& fitted, std::map<std::string, double>& values,
                                 std::vector<std::string>& tables_loaded, bool allow_stock_fallback = true,
                                 bool allow_nonstock_fallback = false) {
  PartLoadResult res;
  const std::string tbl = sv.find_table(table_aliases);
  if (tbl.empty()) return res;

  // Explicit table_part_ids == -1 means explicitly absent (e.g. removed forced induction).
  if (auto tit = fitted.table_part_ids.find(canonical_group); tit != fitted.table_part_ids.end() && tit->second < 0) {
    return res;
  }
  if (auto tit = fitted.table_part_ids.find(tbl); tit != fitted.table_part_ids.end() && tit->second < 0) {
    return res;
  }

  const std::string id_col = sv.find_col(tbl, {"Id", "ID"});
  const std::string lvl_col = sv.find_col(tbl, {"Level", "UpgradeLevel"});
  const std::string stock_col = sv.find_col(tbl, {"IsStock"});
  const std::string key_col = sv.find_col(tbl, key_cols);

  const int64_t req_part_id = effective_db_part_id(fitted, cat, canonical_group, tbl);
  const int32_t req_level = effective_category_level(fitted, cat);

  auto finalize_res = [&](bool matched_upg) {
    res.found = true;
    res.satisfied_upgrade = matched_upg;
    res.loaded_level =
        static_cast<int32_t>(std::llround(get_val_ci(values, canonical_group, {"Level", "UpgradeLevel"}, 0.0)));
    res.loaded_id = static_cast<int64_t>(std::llround(get_val_ci(values, canonical_group, {"Id", "ID"}, 0.0)));
    return res;
  };

  if (req_part_id > 0 && !id_col.empty()) {
    const std::string sql = "SELECT * FROM " + quote_id(tbl) + " WHERE " + quote_id(id_col) + " = ? LIMIT 1";
    if (sv.load_row_by_sql(sql, {req_part_id}, tbl, canonical_group, values, &tables_loaded)) {
      return finalize_res(true);
    }
  }

  if (key_col.empty()) return res;

  if (req_level > 0 && !lvl_col.empty()) {
    std::string sql =
        "SELECT * FROM " + quote_id(tbl) + " WHERE " + quote_id(key_col) + " = ? AND " + quote_id(lvl_col) + " = ?";
    if (!id_col.empty()) sql += " ORDER BY " + quote_id(id_col) + " ASC";
    sql += " LIMIT 1";
    if (sv.load_row_by_sql(sql, {key_val, req_level}, tbl, canonical_group, values, &tables_loaded)) {
      return finalize_res(true);
    }
  }

  if (!allow_stock_fallback) return res;

  if (!stock_col.empty()) {
    std::string sql =
        "SELECT * FROM " + quote_id(tbl) + " WHERE " + quote_id(key_col) + " = ? AND " + quote_id(stock_col) + " = 1";
    if (!id_col.empty()) sql += " ORDER BY " + quote_id(id_col) + " ASC";
    sql += " LIMIT 1";
    if (sv.load_row_by_sql(sql, {key_val}, tbl, canonical_group, values, &tables_loaded)) {
      return finalize_res(req_level == 0 && req_part_id == 0);
    }
    if (!allow_nonstock_fallback) return res;
  }

  if (!lvl_col.empty()) {
    std::string sql =
        "SELECT * FROM " + quote_id(tbl) + " WHERE " + quote_id(key_col) + " = ? AND " + quote_id(lvl_col) + " = 0";
    if (!id_col.empty()) sql += " ORDER BY " + quote_id(id_col) + " ASC";
    sql += " LIMIT 1";
    if (sv.load_row_by_sql(sql, {key_val}, tbl, canonical_group, values, &tables_loaded)) {
      return finalize_res(req_level == 0 && req_part_id == 0);
    }
    if (!allow_nonstock_fallback) return res;
  }

  // Fallback: first row matching key_val (when table has neither IsStock/Level or non-stock conversion was requested).
  std::string sql = "SELECT * FROM " + quote_id(tbl) + " WHERE " + quote_id(key_col) + " = ?";
  if (!lvl_col.empty())
    sql += " ORDER BY " + quote_id(lvl_col) + " ASC";
  else if (!id_col.empty())
    sql += " ORDER BY " + quote_id(id_col) + " ASC";
  sql += " LIMIT 1";
  if (sv.load_row_by_sql(sql, {key_val}, tbl, canonical_group, values, &tables_loaded)) {
    return finalize_res(req_level == 0 && req_part_id == 0);
  }
  return res;
}

struct SyntheticTierSpec {
  int32_t price_cr = 0;
  double mass_delta_kg = 0.0;
  double power_scale = 1.0;
  double torque_scale = 1.0;
  double grip_scale = 1.0;
  double brake_scale = 1.0;
  double downforce_delta_n = 0.0;
};

SyntheticTierSpec synthetic_tier_spec(UpgradeCategory cat, int32_t level, double stock_mass_kg) {
  SyntheticTierSpec s;
  if (level <= 0) return s;
  const int32_t lvl = std::clamp(level, 1, 4);
  switch (cat) {
    case UpgradeCategory::kEngine: {
      static constexpr int32_t kPrice[4] = {2200, 5800, 12500, 14000};
      static constexpr double kMass[4] = {-2.0, -5.0, -9.0, -9.0};
      static constexpr double kTrq[4] = {1.06, 1.13, 1.22, 1.22};
      static constexpr double kPwr[4] = {1.08, 1.17, 1.28, 1.28};
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = kMass[lvl - 1];
      s.torque_scale = kTrq[lvl - 1];
      s.power_scale = kPwr[lvl - 1];
      break;
    }
    case UpgradeCategory::kExhaust: {
      static constexpr int32_t kPrice[4] = {1100, 2600, 5200, 5200};
      static constexpr double kMass[4] = {-4.0, -8.0, -13.0, -13.0};
      static constexpr double kTrq[4] = {1.025, 1.050, 1.080, 1.080};
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = kMass[lvl - 1];
      s.torque_scale = kTrq[lvl - 1];
      s.power_scale = kTrq[lvl - 1];
      break;
    }
    case UpgradeCategory::kIntake: {
      static constexpr int32_t kPrice[4] = {800, 1900, 3900, 3900};
      static constexpr double kMass[4] = {-1.5, -3.0, -5.0, -5.0};
      static constexpr double kTrq[4] = {1.020, 1.040, 1.065, 1.065};
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = kMass[lvl - 1];
      s.torque_scale = kTrq[lvl - 1];
      s.power_scale = kTrq[lvl - 1];
      break;
    }
    case UpgradeCategory::kAspiration: {
      static constexpr int32_t kPrice[4] = {1600, 3800, 7500, 7500};
      static constexpr double kMass[4] = {3.0, 5.0, 7.0, 7.0};
      static constexpr double kTrq[4] = {1.045, 1.095, 1.150, 1.150};
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = kMass[lvl - 1];
      s.torque_scale = kTrq[lvl - 1];
      s.power_scale = kTrq[lvl - 1];
      break;
    }
    case UpgradeCategory::kTurbo: {
      static constexpr int32_t kPrice[4] = {2800, 6200, 12800, 12800};
      static constexpr double kMass[4] = {4.0, 7.0, 10.0, 10.0};
      static constexpr double kTrq[4] = {1.08, 1.17, 1.28, 1.28};
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = kMass[lvl - 1];
      s.torque_scale = kTrq[lvl - 1];
      s.power_scale = kTrq[lvl - 1];
      break;
    }
    case UpgradeCategory::kBrakes: {
      static constexpr int32_t kPrice[4] = {1200, 2900, 6100, 6100};
      static constexpr double kMass[4] = {-2.0, -5.0, -9.0, -9.0};
      static constexpr double kBrk[4] = {1.08, 1.16, 1.26, 1.26};
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = kMass[lvl - 1];
      s.brake_scale = kBrk[lvl - 1];
      break;
    }
    case UpgradeCategory::kSuspension: {
      static constexpr int32_t kPrice[4] = {1400, 3200, 6800, 7200};
      static constexpr double kMass[4] = {-3.0, -6.0, -10.0, 5.0};
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = kMass[lvl - 1];
      break;
    }
    case UpgradeCategory::kAntiRollBars: {
      static constexpr int32_t kPrice[4] = {750, 1650, 3200, 3200};
      static constexpr double kMass[4] = {-1.0, -2.0, -3.5, -3.5};
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = kMass[lvl - 1];
      break;
    }
    case UpgradeCategory::kWeightReduction: {
      static constexpr int32_t kPrice[4] = {1800, 4800, 11500, 11500};
      static constexpr double kFrac[4] = {-0.045, -0.095, -0.155, -0.155};
      const double base_m = (stock_mass_kg > 500.0) ? stock_mass_kg : 1400.0;
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = std::round(base_m * kFrac[lvl - 1]);
      break;
    }
    case UpgradeCategory::kTires: {
      static constexpr int32_t kPrice[4] = {2000, 4500, 9500, 8500};
      static constexpr double kGrip[4] = {1.06, 1.13, 1.22, 1.12};
      s.price_cr = kPrice[lvl - 1];
      s.grip_scale = kGrip[lvl - 1];
      break;
    }
    case UpgradeCategory::kTransmission: {
      static constexpr int32_t kPrice[4] = {1500, 3600, 7400, 7400};
      static constexpr double kMass[4] = {-2.0, -5.0, -8.0, -8.0};
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = kMass[lvl - 1];
      break;
    }
    case UpgradeCategory::kDifferential: {
      static constexpr int32_t kPrice[4] = {1200, 2800, 5600, 5600};
      static constexpr double kMass[4] = {-1.0, -2.0, -3.0, -3.0};
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = kMass[lvl - 1];
      break;
    }
    case UpgradeCategory::kClutch: {
      static constexpr int32_t kPrice[4] = {900, 2100, 4400, 4400};
      static constexpr double kMass[4] = {-1.5, -3.5, -6.0, -6.0};
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = kMass[lvl - 1];
      break;
    }
    case UpgradeCategory::kAero: {
      static constexpr int32_t kPrice[4] = {1500, 3800, 8200, 8200};
      static constexpr double kMass[4] = {2.0, 4.0, 6.0, 6.0};
      static constexpr double kDfN[4] = {460.0, 1000.0, 1900.0, 1900.0};
      s.price_cr = kPrice[lvl - 1];
      s.mass_delta_kg = kMass[lvl - 1];
      s.downforce_delta_n = kDfN[lvl - 1];
      break;
    }
    default:
      break;
  }
  return s;
}

struct SyntheticEngineSwapSpec {
  int32_t level = 0;
  const char* label = "";
  int32_t price_cr = 0;
  double mass_delta_kg = 0.0;
  double power_scale = 1.0;
  double torque_scale = 1.0;
  int32_t cylinders = 8;
  double displacement_cc = 6162.0;
  double redline_rpm = 7000.0;
};

const std::array<SyntheticEngineSwapSpec, 3>& synthetic_engine_swaps() {
  static const std::array<SyntheticEngineSwapSpec, 3> kSwaps = {{
      {1, "3.2L I6 Swap", 14000, 18.0, 1.30, 1.25, 6, 3246.0, 8000.0},
      {2, "6.2L V8 Swap", 24000, 42.0, 1.55, 1.65, 8, 6162.0, 7000.0},
      {3, "6.5L V12 Racing Swap", 45000, 55.0, 1.88, 1.78, 12, 6498.0, 8800.0},
  }};
  return kSwaps;
}

void evaluate_torque_curve(const std::vector<double>& curve, double curve_max_rpm, double idle_rpm, double redline_rpm,
                           double torque_mult, double& out_peak_torque_nm, double& out_peak_torque_rpm,
                           double& out_peak_power_kw, double& out_peak_power_rpm) {
  if (curve.size() < 2 || curve_max_rpm <= 500.0 || torque_mult <= 0.0) return;
  size_t usable = curve.size();
  if (curve.back() < 0.0) --usable;
  if (usable < 2) return;
  const double slots = static_cast<double>(curve.size() - 1);
  double best_t = 0.0;
  double best_t_rpm = 4500.0;
  double best_p = 0.0;
  double best_p_rpm = 6500.0;
  constexpr int kSteps = 120;
  const double lo = std::max(500.0, idle_rpm);
  const double hi = std::max(lo + 500.0, redline_rpm);
  for (int i = 0; i <= kSteps; ++i) {
    const double rpm = lo + (hi - lo) * (static_cast<double>(i) / static_cast<double>(kSteps));
    const double pos = std::clamp(rpm / curve_max_rpm * slots, 0.0, static_cast<double>(usable - 1));
    const size_t idx0 = static_cast<size_t>(pos);
    const size_t idx1 = std::min(idx0 + 1, usable - 1);
    const double frac = pos - static_cast<double>(idx0);
    const double norm = curve[idx0] + (curve[idx1] - curve[idx0]) * frac;
    const double t_nm = std::max(0.0, norm * torque_mult);
    const double p_kw = t_nm * rpm * (2.0 * kPi / 60.0) * 0.001;
    if (t_nm > best_t) {
      best_t = t_nm;
      best_t_rpm = rpm;
    }
    if (p_kw > best_p) {
      best_p = p_kw;
      best_p_rpm = rpm;
    }
  }
  if (best_t > 10.0) {
    out_peak_torque_nm = best_t;
    out_peak_torque_rpm = best_t_rpm;
  }
  if (best_p > 5.0) {
    out_peak_power_kw = best_p;
    out_peak_power_rpm = best_p_rpm;
  }
}

void synthesize_torque_curve(double idle_rpm, double redline_rpm, double peak_torque_rpm, double peak_torque_nm,
                             double peak_power_kw, std::vector<double>& out_curve, double& out_curve_max_rpm,
                             double& out_torque_scale) {
  out_curve_max_rpm = std::max(redline_rpm * 1.10, 5000.0);
  out_torque_scale = std::max(50.0, peak_torque_nm);
  constexpr int kPoints = 17;
  out_curve.resize(kPoints);
  const double p_rpm_target = std::clamp(redline_rpm * 0.88, peak_torque_rpm + 300.0, redline_rpm);
  const double req_t_at_p =
      (peak_power_kw > 0.0 && p_rpm_target > 1000.0)
          ? std::clamp((peak_power_kw * 1000.0) / (p_rpm_target * (2.0 * kPi / 60.0)) / out_torque_scale, 0.55, 1.0)
          : 0.85;
  for (int i = 0; i < kPoints; ++i) {
    const double rpm = out_curve_max_rpm * (static_cast<double>(i) / static_cast<double>(kPoints - 1));
    double norm = 0.0;
    if (rpm < idle_rpm * 0.5) {
      norm = 0.50;
    } else if (rpm <= peak_torque_rpm) {
      const double u = std::clamp((rpm - idle_rpm * 0.5) / std::max(500.0, peak_torque_rpm - idle_rpm * 0.5), 0.0, 1.0);
      norm = 0.62 + 0.38 * std::sin(u * (kPi * 0.5));
    } else if (rpm <= p_rpm_target) {
      const double u = std::clamp((rpm - peak_torque_rpm) / std::max(500.0, p_rpm_target - peak_torque_rpm), 0.0, 1.0);
      norm = 1.0 - (1.0 - req_t_at_p) * (u * u);
    } else {
      const double u = std::clamp((rpm - p_rpm_target) / std::max(500.0, out_curve_max_rpm - p_rpm_target), 0.0, 1.0);
      norm = std::max(0.45, req_t_at_p * (1.0 - 0.25 * u));
    }
    out_curve[static_cast<size_t>(i)] = std::clamp(norm, 0.25, 1.0);
  }
}

bool load_physics_rows_core(const SchemaView& sv, const ForzaSqliteCatalog& catalog, int64_t car_id,
                            const CatalogFittedParts& fitted, const CatalogCarPhysicsRows* stock_ref,
                            CatalogCarPhysicsRows& out, std::string* error) {
  out = CatalogCarPhysicsRows{};
  if (!sv.db) {
    if (error) *error = "catalog database not open";
    return false;
  }

  const std::string data_car_tbl = sv.find_table({"Data_Car"});
  if (data_car_tbl.empty()) {
    if (error) *error = "Data_Car table not present";
    return false;
  }

  std::map<std::string, std::string> car_text;
  if (!sv.load_row_key(data_car_tbl, {"Id", "ID"}, car_id, "Data_Car", out.values, &out.tables_loaded, &car_text)) {
    if (error) *error = "car id " + std::to_string(car_id) + " not found in Data_Car";
    return false;
  }

  out.car_id = car_id;
  out.loaded_from_db = true;
  if (auto it = car_text.find("MediaName"); it != car_text.end()) out.media_name = it->second;
  if (auto it = car_text.find("DisplayName"); it != car_text.end()) out.display_name = it->second;
  if (const CatalogCar* meta = catalog.find_car(car_id)) {
    if (out.media_name.empty()) out.media_name = meta->media_name;
    if (out.display_name.empty()) out.display_name = meta->display_name;
    out.cylinder_count = meta->cylinder_count;
    out.aspiration_code = meta->aspiration_code;
    out.stock_pi = meta->performance_index;
    out.class_id = meta->class_id;
  }

  auto getv = [&](const std::string& grp, std::initializer_list<std::string_view> cols, double fb,
                  bool* found = nullptr) { return get_val_ci(out.values, grp, cols, fb, found); };

  if (out.stock_pi <= 0) {
    bool has_pi = false;
    const double raw_pi = getv("Data_Car", {"PerformanceIndex"}, 0.0, &has_pi);
    if (has_pi) out.stock_pi = db_raw_pi_to_shown(sv.db, raw_pi);
  }

  // Optional AutoSteerOverrides row.
  {
    bool has_as = false;
    const int64_t as_id = static_cast<int64_t>(std::llround(getv("Data_Car", {"AutoSteerOverrideID"}, -1.0, &has_as)));
    if (has_as && as_id >= 0) {
      const std::string as_tbl = sv.find_table({"AutoSteerOverrides"});
      sv.load_row_key(as_tbl, {"Id", "ID"}, as_id, "AutoSteerOverrides", out.values, &out.tables_loaded);
    }
  }

  // Optional OptionalRallyUpgrades row.
  {
    const std::string rally_tbl = sv.find_table({"OptionalRallyUpgrades"});
    if (!rally_tbl.empty()) {
      if (sv.load_row_key(rally_tbl, {"Ordinal", "CarID", "CarId", "Id", "ID"}, car_id, "OptionalRallyUpgrades",
                          out.values, &out.tables_loaded)) {
        out.has_rally_upgrades = true;
      }
    }
  }

  // Resolve effective swap IDs (supporting explicit fields, part_ids, or levels).
  int64_t req_engine_swap = fitted.engine_swap_id;
  if (req_engine_swap == 0) {
    if (auto it = fitted.part_ids.find(UpgradeCategory::kEngineSwap); it != fitted.part_ids.end()) {
      req_engine_swap = it->second;
    } else if (auto lit = fitted.levels.find(UpgradeCategory::kEngineSwap);
               lit != fitted.levels.end() && lit->second != 0) {
      req_engine_swap = lit->second;
    }
  }

  int64_t req_drivetrain_swap = fitted.drivetrain_swap_id;
  if (req_drivetrain_swap == 0) {
    if (auto it = fitted.part_ids.find(UpgradeCategory::kDrivetrainSwap); it != fitted.part_ids.end()) {
      req_drivetrain_swap = it->second;
    } else if (auto lit = fitted.levels.find(UpgradeCategory::kDrivetrainSwap);
               lit != fitted.levels.end() && lit->second != 0) {
      req_drivetrain_swap = lit->second;
    }
  }

  int64_t req_aspiration_swap = fitted.aspiration_swap_id;
  if (req_aspiration_swap == 0) {
    if (auto it = fitted.part_ids.find(UpgradeCategory::kAspirationSwap); it != fitted.part_ids.end()) {
      req_aspiration_swap = it->second;
    } else if (auto lit = fitted.levels.find(UpgradeCategory::kAspirationSwap);
               lit != fitted.levels.end() && lit->second != 0) {
      req_aspiration_swap = lit->second;
    }
  }

  // 1. Body chain: List_UpgradeCarBody -> Data_CarBody
  const std::string upg_body_tbl = sv.find_table({"List_UpgradeCarBody"});
  int64_t body_id = car_id * 1000;
  if (!upg_body_tbl.empty()) {
    CatalogFittedParts body_fit;
    if (auto tit = fitted.table_part_ids.find("List_UpgradeCarBody"); tit != fitted.table_part_ids.end()) {
      body_fit.table_part_ids["List_UpgradeCarBody"] = tit->second;
    }
    load_upgrade_slot(sv, "List_UpgradeCarBody", {"List_UpgradeCarBody"}, {"Ordinal", "CarID", "CarId"}, car_id,
                      UpgradeCategory::kWeightReduction, body_fit, out.values, out.tables_loaded);
    bool has_bid = false;
    const double bid = getv("List_UpgradeCarBody", {"CarBodyID", "CarBodyId"}, -1.0, &has_bid);
    if (has_bid && bid >= 0.0) body_id = static_cast<int64_t>(std::llround(bid));
  }
  out.active_body_id = body_id;
  const std::string data_body_tbl = sv.find_table({"Data_CarBody"});
  if (!data_body_tbl.empty()) {
    if (!sv.load_row_key(data_body_tbl, {"Id", "ID", "CarBodyID", "CarBodyId"}, body_id, "Data_CarBody", out.values,
                         &out.tables_loaded)) {
      sv.load_row_key(data_body_tbl, {"Ordinal", "CarID", "CarId", "Id", "ID"}, car_id, "Data_CarBody", out.values,
                      &out.tables_loaded);
    }
  }

  // 2. Engine chain: List_UpgradeEngine -> Data_Engine (with Engine Swap support)
  const std::string upg_eng_tbl = sv.find_table({"List_UpgradeEngine"});
  const std::string data_eng_tbl = sv.find_table({"Data_Engine"});
  int64_t engine_id = car_id;
  bool engine_swapped_from_db = false;
  int32_t synthetic_engine_swap_tier = 0;

  if (req_engine_swap != 0) {
    UpgradeCategory syn_cat{};
    int32_t syn_lvl = 0;
    if (decode_synthetic_part_id(req_engine_swap, syn_cat, syn_lvl) && syn_cat == UpgradeCategory::kEngineSwap) {
      synthetic_engine_swap_tier = syn_lvl;
    } else if (!upg_eng_tbl.empty()) {
      const std::string id_col = sv.find_col(upg_eng_tbl, {"Id", "ID"});
      const std::string eng_col = sv.find_col(upg_eng_tbl, {"EngineID", "EngineId"});
      const std::string ord_col = sv.find_col(upg_eng_tbl, {"Ordinal", "CarID", "CarId"});
      bool loaded_swap = false;
      if (!id_col.empty()) {
        const std::string sql =
            "SELECT * FROM " + quote_id(upg_eng_tbl) + " WHERE " + quote_id(id_col) + " = ? LIMIT 1";
        loaded_swap = sv.load_row_by_sql(sql, {req_engine_swap}, upg_eng_tbl, "List_UpgradeEngine", out.values,
                                         &out.tables_loaded);
      }
      if (!loaded_swap && !eng_col.empty() && !ord_col.empty()) {
        const std::string sql = "SELECT * FROM " + quote_id(upg_eng_tbl) + " WHERE " + quote_id(ord_col) + " = ? AND " +
                                quote_id(eng_col) + " = ? LIMIT 1";
        loaded_swap = sv.load_row_by_sql(sql, {car_id, req_engine_swap}, upg_eng_tbl, "List_UpgradeEngine", out.values,
                                         &out.tables_loaded);
      }
      if (!loaded_swap && !eng_col.empty()) {
        const std::string sql =
            "SELECT * FROM " + quote_id(upg_eng_tbl) + " WHERE " + quote_id(eng_col) + " = ? LIMIT 1";
        loaded_swap = sv.load_row_by_sql(sql, {req_engine_swap}, upg_eng_tbl, "List_UpgradeEngine", out.values,
                                         &out.tables_loaded);
      }
      if (loaded_swap) {
        engine_swapped_from_db = true;
        engine_id = static_cast<int64_t>(
            std::llround(getv("List_UpgradeEngine", {"EngineID", "EngineId"}, static_cast<double>(req_engine_swap))));
      }
    }
    if (!engine_swapped_from_db && synthetic_engine_swap_tier == 0 && !data_eng_tbl.empty()) {
      if (sv.load_row_key(data_eng_tbl, {"EngineID", "EngineId", "Id", "ID"}, req_engine_swap, "Data_Engine",
                          out.values, &out.tables_loaded)) {
        engine_swapped_from_db = true;
        engine_id = req_engine_swap;
      }
    }
    if (!engine_swapped_from_db && synthetic_engine_swap_tier == 0 && req_engine_swap >= 1 && req_engine_swap <= 3) {
      synthetic_engine_swap_tier = static_cast<int32_t>(req_engine_swap);
    }
  }

  if (!engine_swapped_from_db && !upg_eng_tbl.empty()) {
    CatalogFittedParts stock_eng_fit;
    if (load_upgrade_slot(sv, "List_UpgradeEngine", {"List_UpgradeEngine"}, {"Ordinal", "CarID", "CarId"}, car_id,
                          UpgradeCategory::kEngineSwap, stock_eng_fit, out.values, out.tables_loaded)
            .found) {
      bool has_eid = false;
      const double eid = getv("List_UpgradeEngine", {"EngineID", "EngineId"}, -1.0, &has_eid);
      if (has_eid && eid >= 0.0) engine_id = static_cast<int64_t>(std::llround(eid));
    }
  }
  out.active_engine_id = engine_id;

  bool loaded_data_engine = false;
  if (!data_eng_tbl.empty()) {
    loaded_data_engine = sv.load_row_key(data_eng_tbl, {"EngineID", "EngineId", "Id", "ID"}, engine_id, "Data_Engine",
                                         out.values, &out.tables_loaded);
  }

  // 3. Drivetrain chain: List_UpgradeDrivetrain -> Data_Drivetrain (with Drivetrain Swap support)
  const std::string upg_dt_tbl = sv.find_table({"List_UpgradeDrivetrain"});
  const std::string data_dt_tbl = sv.find_table({"Data_Drivetrain"});
  int64_t drivetrain_id = car_id;
  int64_t stock_drivetrain_id = car_id;
  bool drivetrain_swapped_from_db = false;
  int32_t synthetic_drivetrain_target_db = 0;  // 1=FWD, 2=RWD, 3=AWD

  // Record stock drivetrain id for fallback transmission lookup if needed.
  if (!upg_dt_tbl.empty()) {
    std::map<std::string, double> tmp_dt;
    CatalogFittedParts none_fit;
    std::vector<std::string> dummy_t;
    if (load_upgrade_slot(sv, "List_UpgradeDrivetrain", {"List_UpgradeDrivetrain"}, {"Ordinal", "CarID", "CarId"},
                          car_id, UpgradeCategory::kDrivetrainSwap, none_fit, tmp_dt, dummy_t)
            .found) {
      stock_drivetrain_id = static_cast<int64_t>(std::llround(
          get_val_ci(tmp_dt, "List_UpgradeDrivetrain", {"DrivetrainID", "DrivetrainId"}, static_cast<double>(car_id))));
    }
  }

  if (req_drivetrain_swap != 0) {
    UpgradeCategory syn_cat{};
    int32_t syn_lvl = 0;
    int32_t desired_dt_kind = 0;
    if (decode_synthetic_part_id(req_drivetrain_swap, syn_cat, syn_lvl) &&
        syn_cat == UpgradeCategory::kDrivetrainSwap) {
      desired_dt_kind = syn_lvl;  // 1=FWD, 2=RWD, 3=AWD
    } else if (req_drivetrain_swap >= 1 && req_drivetrain_swap <= 3) {
      desired_dt_kind = static_cast<int32_t>(req_drivetrain_swap);
    }

    if (desired_dt_kind == 0 && !upg_dt_tbl.empty()) {
      const std::string id_col = sv.find_col(upg_dt_tbl, {"Id", "ID"});
      const std::string dt_col = sv.find_col(upg_dt_tbl, {"DrivetrainID", "DrivetrainId"});
      bool loaded_dt = false;
      if (!id_col.empty()) {
        const std::string sql = "SELECT * FROM " + quote_id(upg_dt_tbl) + " WHERE " + quote_id(id_col) + " = ? LIMIT 1";
        loaded_dt = sv.load_row_by_sql(sql, {req_drivetrain_swap}, upg_dt_tbl, "List_UpgradeDrivetrain", out.values,
                                       &out.tables_loaded);
      }
      if (!loaded_dt && !dt_col.empty()) {
        const std::string sql = "SELECT * FROM " + quote_id(upg_dt_tbl) + " WHERE " + quote_id(dt_col) + " = ? LIMIT 1";
        loaded_dt = sv.load_row_by_sql(sql, {req_drivetrain_swap}, upg_dt_tbl, "List_UpgradeDrivetrain", out.values,
                                       &out.tables_loaded);
      }
      if (loaded_dt) {
        drivetrain_swapped_from_db = true;
        drivetrain_id = static_cast<int64_t>(std::llround(getv(
            "List_UpgradeDrivetrain", {"DrivetrainID", "DrivetrainId"}, static_cast<double>(req_drivetrain_swap))));
      }
    } else if (desired_dt_kind >= 1 && desired_dt_kind <= 3) {
      // Try finding a real DB drivetrain swap row for this car matching desired DrivetypeID.
      if (!upg_dt_tbl.empty() && !data_dt_tbl.empty()) {
        const std::string u_ord = sv.find_col(upg_dt_tbl, {"Ordinal", "CarID", "CarId"});
        const std::string u_dt = sv.find_col(upg_dt_tbl, {"DrivetrainID", "DrivetrainId"});
        const std::string d_dt = sv.find_col(data_dt_tbl, {"DrivetrainID", "DrivetrainId", "Id", "ID"});
        const std::string d_type = sv.find_col(data_dt_tbl, {"DrivetypeID", "DriveTypeID", "DriveTypeId"});
        if (!u_ord.empty() && !u_dt.empty() && !d_dt.empty() && !d_type.empty()) {
          const std::string sql = "SELECT u.* FROM " + quote_id(upg_dt_tbl) + " u JOIN " + quote_id(data_dt_tbl) +
                                  " d ON d." + quote_id(d_dt) + " = u." + quote_id(u_dt) + " WHERE u." +
                                  quote_id(u_ord) + " = ? AND d." + quote_id(d_type) + " = ? LIMIT 1";
          if (sv.load_row_by_sql(sql, {car_id, desired_dt_kind}, upg_dt_tbl, "List_UpgradeDrivetrain", out.values,
                                 &out.tables_loaded)) {
            drivetrain_swapped_from_db = true;
            drivetrain_id = static_cast<int64_t>(std::llround(
                getv("List_UpgradeDrivetrain", {"DrivetrainID", "DrivetrainId"}, static_cast<double>(car_id))));
          }
        }
      }
      if (!drivetrain_swapped_from_db) {
        synthetic_drivetrain_target_db = desired_dt_kind;
      }
    }
  }

  if (!drivetrain_swapped_from_db && !upg_dt_tbl.empty()) {
    CatalogFittedParts stock_dt_fit;
    if (load_upgrade_slot(sv, "List_UpgradeDrivetrain", {"List_UpgradeDrivetrain"}, {"Ordinal", "CarID", "CarId"},
                          car_id, UpgradeCategory::kDrivetrainSwap, stock_dt_fit, out.values, out.tables_loaded)
            .found) {
      drivetrain_id = static_cast<int64_t>(
          std::llround(getv("List_UpgradeDrivetrain", {"DrivetrainID", "DrivetrainId"}, static_cast<double>(car_id))));
    }
  }
  out.active_drivetrain_id = drivetrain_id;
  if (!data_dt_tbl.empty()) {
    sv.load_row_key(data_dt_tbl, {"DrivetrainID", "DrivetrainId", "Id", "ID"}, drivetrain_id, "Data_Drivetrain",
                    out.values, &out.tables_loaded);
  }

  // 4. Per-car upgrade tables
  const PartLoadResult r_brakes =
      load_upgrade_slot(sv, "List_UpgradeBrakes", {"List_UpgradeBrakes"}, {"Ordinal", "CarID", "CarId"}, car_id,
                        UpgradeCategory::kBrakes, fitted, out.values, out.tables_loaded);
  const PartLoadResult r_susp =
      load_upgrade_slot(sv, "List_UpgradeSpringDamper", {"List_UpgradeSpringDamper"}, {"Ordinal", "CarID", "CarId"},
                        car_id, UpgradeCategory::kSuspension, fitted, out.values, out.tables_loaded);
  const PartLoadResult r_arb_f =
      load_upgrade_slot(sv, "List_UpgradeAntiSwayFront", {"List_UpgradeAntiSwayFront"}, {"Ordinal", "CarID", "CarId"},
                        car_id, UpgradeCategory::kAntiRollBars, fitted, out.values, out.tables_loaded);
  const PartLoadResult r_arb_r =
      load_upgrade_slot(sv, "List_UpgradeAntiSwayRear", {"List_UpgradeAntiSwayRear"}, {"Ordinal", "CarID", "CarId"},
                        car_id, UpgradeCategory::kAntiRollBars, fitted, out.values, out.tables_loaded);
  const PartLoadResult r_tires =
      load_upgrade_slot(sv, "List_UpgradeTireCompound", {"List_UpgradeTireCompound"}, {"Ordinal", "CarID", "CarId"},
                        car_id, UpgradeCategory::kTires, fitted, out.values, out.tables_loaded);
  const PartLoadResult r_aero_rear = load_upgrade_slot(
      sv, "List_UpgradeRearWing", {"List_UpgradeRearWing", "List_UpgradeAeroRear"}, {"Ordinal", "CarID", "CarId"},
      car_id, UpgradeCategory::kAero, fitted, out.values, out.tables_loaded);
  const PartLoadResult r_aero_front = load_upgrade_slot(
      sv, "List_UpgradeCarBodyFrontBumper", {"List_UpgradeCarBodyFrontBumper", "List_UpgradeAeroFront"},
      {"CarBodyID", "CarBodyId", "Ordinal", "CarID", "CarId"}, body_id, UpgradeCategory::kAero, fitted, out.values,
      out.tables_loaded);
  load_upgrade_slot(sv, "List_UpgradeCarBodyRearBumper", {"List_UpgradeCarBodyRearBumper"},
                    {"CarBodyID", "CarBodyId", "Ordinal", "CarID"}, body_id, UpgradeCategory::kAero, fitted, out.values,
                    out.tables_loaded);
  load_upgrade_slot(sv, "List_UpgradeCarBodyHood", {"List_UpgradeCarBodyHood"},
                    {"CarBodyID", "CarBodyId", "Ordinal", "CarID"}, body_id, UpgradeCategory::kAero, fitted, out.values,
                    out.tables_loaded);
  load_upgrade_slot(sv, "List_UpgradeCarBodySideSkirt", {"List_UpgradeCarBodySideSkirt"},
                    {"CarBodyID", "CarBodyId", "Ordinal", "CarID"}, body_id, UpgradeCategory::kAero, fitted, out.values,
                    out.tables_loaded);
  const PartLoadResult r_tw_f =
      load_upgrade_slot(sv, "List_UpgradeCarBodyTireWidthFront", {"List_UpgradeCarBodyTireWidthFront"},
                        {"CarBodyID", "CarBodyId", "Ordinal", "CarID"}, body_id, UpgradeCategory::kTires, fitted,
                        out.values, out.tables_loaded);
  const PartLoadResult r_tw_r =
      load_upgrade_slot(sv, "List_UpgradeCarBodyTireWidthRear", {"List_UpgradeCarBodyTireWidthRear"},
                        {"CarBodyID", "CarBodyId", "Ordinal", "CarID"}, body_id, UpgradeCategory::kTires, fitted,
                        out.values, out.tables_loaded);
  const PartLoadResult r_rim_f =
      load_upgrade_slot(sv, "List_UpgradeRimSizeFront", {"List_UpgradeRimSizeFront"}, {"Ordinal", "CarID", "CarId"},
                        car_id, UpgradeCategory::kTires, fitted, out.values, out.tables_loaded);
  const PartLoadResult r_rim_r =
      load_upgrade_slot(sv, "List_UpgradeRimSizeRear", {"List_UpgradeRimSizeRear"}, {"Ordinal", "CarID", "CarId"},
                        car_id, UpgradeCategory::kTires, fitted, out.values, out.tables_loaded);

  // 5. Body-keyed weight reduction & chassis reinforcement
  PartLoadResult r_weight =
      load_upgrade_slot(sv, "List_UpgradeCarBodyWeight", {"List_UpgradeCarBodyWeight", "List_UpgradeWeightReduction"},
                        {"CarBodyId", "CarBodyID", "Ordinal", "CarID", "CarId"}, body_id,
                        UpgradeCategory::kWeightReduction, fitted, out.values, out.tables_loaded);
  if (!r_weight.found && body_id != car_id) {
    r_weight =
        load_upgrade_slot(sv, "List_UpgradeCarBodyWeight", {"List_UpgradeCarBodyWeight", "List_UpgradeWeightReduction"},
                          {"Ordinal", "CarID", "CarId", "CarBodyId", "CarBodyID"}, car_id,
                          UpgradeCategory::kWeightReduction, fitted, out.values, out.tables_loaded);
  }
  PartLoadResult r_chassis =
      load_upgrade_slot(sv, "List_UpgradeCarBodyChassisStiffness",
                        {"List_UpgradeCarBodyChassisStiffness", "List_UpgradeChassisReinforcement"},
                        {"CarbodyId", "CarBodyId", "CarBodyID", "Ordinal", "CarID", "CarId"}, body_id,
                        UpgradeCategory::kSuspension, fitted, out.values, out.tables_loaded);
  if (!r_chassis.found && body_id != car_id) {
    r_chassis = load_upgrade_slot(sv, "List_UpgradeCarBodyChassisStiffness",
                                  {"List_UpgradeCarBodyChassisStiffness", "List_UpgradeChassisReinforcement"},
                                  {"Ordinal", "CarID", "CarId", "CarbodyId", "CarBodyId", "CarBodyID"}, car_id,
                                  UpgradeCategory::kSuspension, fitted, out.values, out.tables_loaded);
  }

  // 6. Engine-keyed sub-part tables
  const PartLoadResult r_cam =
      load_upgrade_slot(sv, "List_UpgradeEngineCamshaft", {"List_UpgradeEngineCamshaft", "List_UpgradeCamshaft"},
                        {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kEngine, fitted,
                        out.values, out.tables_loaded);
  const PartLoadResult r_valves =
      load_upgrade_slot(sv, "List_UpgradeEngineValves", {"List_UpgradeEngineValves", "List_UpgradeValves"},
                        {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kEngine, fitted,
                        out.values, out.tables_loaded);
  const PartLoadResult r_disp = load_upgrade_slot(sv, "List_UpgradeEngineDisplacement",
                                                  {"List_UpgradeEngineDisplacement", "List_UpgradeDisplacement"},
                                                  {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id,
                                                  UpgradeCategory::kEngine, fitted, out.values, out.tables_loaded);
  const PartLoadResult r_pistons =
      load_upgrade_slot(sv, "List_UpgradeEnginePistonsCompression",
                        {"List_UpgradeEnginePistonsCompression", "List_UpgradePistonsCompression"},
                        {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kEngine, fitted,
                        out.values, out.tables_loaded);
  const PartLoadResult r_fuel =
      load_upgrade_slot(sv, "List_UpgradeEngineFuelSystem", {"List_UpgradeEngineFuelSystem", "List_UpgradeFuelSystem"},
                        {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kEngine, fitted,
                        out.values, out.tables_loaded);
  const PartLoadResult r_ign =
      load_upgrade_slot(sv, "List_UpgradeEngineIgnition", {"List_UpgradeEngineIgnition", "List_UpgradeIgnition"},
                        {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kEngine, fitted,
                        out.values, out.tables_loaded);
  const PartLoadResult r_manif =
      load_upgrade_slot(sv, "List_UpgradeEngineManifold", {"List_UpgradeEngineManifold", "List_UpgradeManifold"},
                        {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kEngine, fitted,
                        out.values, out.tables_loaded);
  const PartLoadResult r_oil =
      load_upgrade_slot(sv, "List_UpgradeEngineOilCooling", {"List_UpgradeEngineOilCooling", "List_UpgradeOilCooling"},
                        {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kEngine, fitted,
                        out.values, out.tables_loaded);
  const PartLoadResult r_flywheel =
      load_upgrade_slot(sv, "List_UpgradeEngineFlywheel", {"List_UpgradeEngineFlywheel", "List_UpgradeFlywheel"},
                        {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kEngine, fitted,
                        out.values, out.tables_loaded);
  const PartLoadResult r_restrictor = load_upgrade_slot(
      sv, "List_UpgradeEngineRestrictorPlate", {"List_UpgradeEngineRestrictorPlate", "List_UpgradeRestrictorPlate"},
      {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kEngine, fitted, out.values,
      out.tables_loaded);
  const PartLoadResult r_exhaust =
      load_upgrade_slot(sv, "List_UpgradeEngineExhaust", {"List_UpgradeEngineExhaust", "List_UpgradeExhaust"},
                        {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kExhaust, fitted,
                        out.values, out.tables_loaded);
  const PartLoadResult r_intake =
      load_upgrade_slot(sv, "List_UpgradeEngineIntake", {"List_UpgradeEngineIntake", "List_UpgradeIntake"},
                        {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kIntake, fitted,
                        out.values, out.tables_loaded);
  const PartLoadResult r_intercooler = load_upgrade_slot(
      sv, "List_UpgradeEngineIntercooler", {"List_UpgradeEngineIntercooler", "List_UpgradeIntercooler"},
      {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kAspiration, fitted, out.values,
      out.tables_loaded);

  // Optional List_NAEngineUpgradeTorque
  {
    const std::string na_tbl = sv.find_table({"List_NAEngineUpgradeTorque"});
    if (!na_tbl.empty()) {
      const int32_t eng_lvl = effective_category_level(fitted, UpgradeCategory::kEngine);
      const std::string eng_col = sv.find_col(na_tbl, {"EngineID", "EngineId", "Ordinal", "CarID", "Id", "ID"});
      const std::string lvl_col = sv.find_col(na_tbl, {"Level", "UpgradeLevel"});
      if (!eng_col.empty()) {
        if (eng_lvl > 0 && !lvl_col.empty()) {
          const std::string sql = "SELECT * FROM " + quote_id(na_tbl) + " WHERE " + quote_id(eng_col) + " = ? AND " +
                                  quote_id(lvl_col) + " = ? LIMIT 1";
          sv.load_row_by_sql(sql, {engine_id, eng_lvl}, na_tbl, "List_NAEngineUpgradeTorque", out.values,
                             &out.tables_loaded);
        } else {
          sv.load_row_key(na_tbl, {"EngineID", "EngineId", "Ordinal", "CarID", "Id", "ID"}, engine_id,
                          "List_NAEngineUpgradeTorque", out.values, &out.tables_loaded);
        }
      }
    }
  }

  // Optional List_UpgradeAspiration (FH2/FM4 unified aspiration conversion table when present)
  {
    const std::string asp_upg_tbl = sv.find_table({"List_UpgradeAspiration"});
    if (!asp_upg_tbl.empty()) {
      load_upgrade_slot(sv, "List_UpgradeAspiration", {"List_UpgradeAspiration"},
                        {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kAspiration, fitted,
                        out.values, out.tables_loaded);
    }
  }

  // 7. Forced induction & Aspiration Swap
  int32_t target_aspiration_kind = 0;  // 0=keep stock, 1=NA, 2=SingleTurbo, 3=TwinTurbo, 4=QuadTurbo, 5=DSC, 6=CSC
  bool aspiration_swap_loaded_from_db = false;
  if (req_aspiration_swap != 0) {
    UpgradeCategory syn_cat{};
    int32_t syn_lvl = 0;
    if (decode_synthetic_part_id(req_aspiration_swap, syn_cat, syn_lvl) &&
        syn_cat == UpgradeCategory::kAspirationSwap) {
      target_aspiration_kind = syn_lvl;
    } else if (req_aspiration_swap >= 1 && req_aspiration_swap <= 6) {
      target_aspiration_kind = static_cast<int32_t>(req_aspiration_swap);
    } else if (req_aspiration_swap > 6) {
      // Explicit row ID in one of the forced-induction tables.
      struct FiTbl {
        const char* group;
        const char* alias;
        int32_t kind;
      };
      static constexpr FiTbl kFiTables[] = {
          {"List_UpgradeEngineTurboSingle", "List_UpgradeTurboSingle", 2},
          {"List_UpgradeEngineTurboTwin", "List_UpgradeTurboTwin", 3},
          {"List_UpgradeEngineTurboQuad", "List_UpgradeTurboQuad", 4},
          {"List_UpgradeEngineDSC", "List_UpgradeSuperchargerDSC", 5},
          {"List_UpgradeEngineCSC", "List_UpgradeSuperchargerCSC", 6},
      };
      for (const auto& ft : kFiTables) {
        const std::string tbl = sv.find_table({ft.group, ft.alias});
        if (tbl.empty()) continue;
        const std::string id_col = sv.find_col(tbl, {"Id", "ID"});
        if (id_col.empty()) continue;
        const std::string sql = "SELECT * FROM " + quote_id(tbl) + " WHERE " + quote_id(id_col) + " = ? LIMIT 1";
        if (sv.load_row_by_sql(sql, {req_aspiration_swap}, tbl, ft.group, out.values, &out.tables_loaded)) {
          target_aspiration_kind = ft.kind;
          aspiration_swap_loaded_from_db = true;
          break;
        }
      }
    }
  }

  auto load_fi_for_kind = [&](int32_t kind, bool allow_stock, bool allow_nonstock) -> PartLoadResult {
    const int32_t fi_lvl = std::max(effective_category_level(fitted, UpgradeCategory::kTurbo),
                                    effective_category_level(fitted, UpgradeCategory::kAspiration));
    CatalogFittedParts fi_fit = fitted;
    if (fi_lvl > 0) {
      fi_fit.set_level(UpgradeCategory::kTurbo, fi_lvl);
      fi_fit.set_level(UpgradeCategory::kAspiration, fi_lvl);
    }
    switch (kind) {
      case 2:
        return load_upgrade_slot(sv, "List_UpgradeEngineTurboSingle",
                                 {"List_UpgradeEngineTurboSingle", "List_UpgradeTurboSingle"},
                                 {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kTurbo,
                                 fi_fit, out.values, out.tables_loaded, allow_stock, allow_nonstock);
      case 3:
        return load_upgrade_slot(sv, "List_UpgradeEngineTurboTwin",
                                 {"List_UpgradeEngineTurboTwin", "List_UpgradeTurboTwin"},
                                 {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kTurbo,
                                 fi_fit, out.values, out.tables_loaded, allow_stock, allow_nonstock);
      case 4:
        return load_upgrade_slot(sv, "List_UpgradeEngineTurboQuad",
                                 {"List_UpgradeEngineTurboQuad", "List_UpgradeTurboQuad"},
                                 {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kTurbo,
                                 fi_fit, out.values, out.tables_loaded, allow_stock, allow_nonstock);
      case 5:
        return load_upgrade_slot(sv, "List_UpgradeEngineDSC", {"List_UpgradeEngineDSC", "List_UpgradeSuperchargerDSC"},
                                 {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kAspiration,
                                 fi_fit, out.values, out.tables_loaded, allow_stock, allow_nonstock);
      case 6:
        return load_upgrade_slot(sv, "List_UpgradeEngineCSC", {"List_UpgradeEngineCSC", "List_UpgradeSuperchargerCSC"},
                                 {"EngineID", "EngineId", "Ordinal", "CarID"}, engine_id, UpgradeCategory::kAspiration,
                                 fi_fit, out.values, out.tables_loaded, allow_stock, allow_nonstock);
      default:
        return {};
    }
  };

  PartLoadResult r_fi{};
  if (target_aspiration_kind == 0) {
    // Keep stock aspiration: load whichever stock (IsStock=1) forced-induction table exists for this engine.
    for (int32_t kind = 2; kind <= 6; ++kind) {
      PartLoadResult r = load_fi_for_kind(kind, true, false);
      if (r.found) {
        r_fi = r;
        target_aspiration_kind = kind;
        aspiration_swap_loaded_from_db = true;
        break;
      }
    }
  } else if (target_aspiration_kind == 1) {
    // Explicitly Naturally Aspirated: ensure all forced-induction groups are absent.
    for (const char* g : {"List_UpgradeEngineTurboSingle", "List_UpgradeEngineTurboTwin", "List_UpgradeEngineTurboQuad",
                          "List_UpgradeEngineDSC", "List_UpgradeEngineCSC"}) {
      erase_group_values(out.values, g);
    }
  } else if (!aspiration_swap_loaded_from_db) {
    // Swap to specific forced-induction family (2..6): allow selecting its first conversion row if no IsStock=1 exists.
    r_fi = load_fi_for_kind(target_aspiration_kind, true, true);
    aspiration_swap_loaded_from_db = r_fi.found;
  }

  // Synthesize forced-induction row if a swap to 2..6 was requested but DB lacks that row.
  const int32_t req_turbo_lvl = effective_category_level(fitted, UpgradeCategory::kTurbo);
  const int32_t req_asp_lvl = effective_category_level(fitted, UpgradeCategory::kAspiration);
  if (target_aspiration_kind >= 2 && target_aspiration_kind <= 6 && !aspiration_swap_loaded_from_db) {
    const int32_t boost_lvl = std::clamp(std::max(req_turbo_lvl, req_asp_lvl), 0, 3);
    if (target_aspiration_kind >= 2 && target_aspiration_kind <= 4) {
      const char* grp = (target_aspiration_kind == 2)   ? "List_UpgradeEngineTurboSingle"
                        : (target_aspiration_kind == 3) ? "List_UpgradeEngineTurboTwin"
                                                        : "List_UpgradeEngineTurboQuad";
      const double base_max = (target_aspiration_kind == 2) ? 1.24 : (target_aspiration_kind == 3 ? 1.34 : 1.44);
      const double lvl_add = (boost_lvl == 1) ? 0.08 : (boost_lvl == 2 ? 0.17 : (boost_lvl >= 3 ? 0.28 : 0.0));
      const double max_s = base_max + lvl_add;
      const double min_s = 1.05 + 0.02 * static_cast<double>(boost_lvl);
      const double mass_d = (target_aspiration_kind == 2) ? 14.0 : (target_aspiration_kind == 3 ? 22.0 : 32.0);
      out.values[std::string(grp) + ".MinScale"] = min_s;
      out.values[std::string(grp) + ".MaxScale"] = max_s;
      out.values[std::string(grp) + ".RobScale"] = 0.96;
      out.values[std::string(grp) + ".MassDiff"] = mass_d;
      out.values[std::string(grp) + ".MomentInertia"] = (target_aspiration_kind == 3) ? 16.0 : 19.0;
      out.values[std::string(grp) + ".PowerMinScale"] = 10.0;
      out.values[std::string(grp) + ".PowerMaxScale"] = 122.0;
      out.values[std::string(grp) + ".Level"] = static_cast<double>(boost_lvl);
      r_fi.found = true;
      r_fi.satisfied_upgrade = true;
    } else {
      const char* grp = (target_aspiration_kind == 5) ? "List_UpgradeEngineDSC" : "List_UpgradeEngineCSC";
      const double zero_s = (target_aspiration_kind == 5) ? 1.18 : 1.04;
      const double base_red = (target_aspiration_kind == 5) ? 1.26 : 1.30;
      const double lvl_add = (boost_lvl == 1) ? 0.07 : (boost_lvl == 2 ? 0.15 : (boost_lvl >= 3 ? 0.24 : 0.0));
      const double mass_d = (target_aspiration_kind == 5) ? 26.0 : 18.0;
      out.values[std::string(grp) + ".ZeroRPMScale"] = zero_s + 0.5 * lvl_add;
      out.values[std::string(grp) + ".RedlineRPMScale"] = base_red + lvl_add;
      out.values[std::string(grp) + ".RobScale"] = 0.96;
      out.values[std::string(grp) + ".MassDiff"] = mass_d;
      out.values[std::string(grp) + ".Level"] = static_cast<double>(boost_lvl);
      r_fi.found = true;
      r_fi.satisfied_upgrade = true;
    }
  }

  // 8. Torque curve (List_TorqueCurve)
  bool has_db_torque_curve = false;
  {
    const std::string tc_tbl = sv.find_table({"List_TorqueCurve"});
    bool has_tc_id = false;
    const int64_t tc_id = static_cast<int64_t>(std::llround(
        getv("List_UpgradeEngineCamshaft", {"TorqueCurveFullThrottleID", "TorqueCurveID"}, -1.0, &has_tc_id)));
    if (!tc_tbl.empty() && has_tc_id && tc_id >= 0) {
      std::vector<double> samples;
      if (sv.load_curve_row(tc_tbl, {"TorqueCurveID", "Id", "ID"}, tc_id, {"NumTorqueValues", "NumValues"},
                            "List_TorqueCurve", &out.values, samples, &out.tables_loaded) &&
          samples.size() >= 2) {
        out.curves["torque"] = std::move(samples);
        has_db_torque_curve = true;
      }
    }
  }

  // 9. Drivetrain sub-part tables
  auto load_dt_slot = [&](const std::string& canonical_group, std::initializer_list<std::string_view> aliases,
                          UpgradeCategory cat) -> PartLoadResult {
    PartLoadResult r =
        load_upgrade_slot(sv, canonical_group, aliases, {"DrivetrainID", "DrivetrainId", "Ordinal", "CarID", "CarId"},
                          drivetrain_id, cat, fitted, out.values, out.tables_loaded);
    if (!r.found && drivetrain_id != stock_drivetrain_id) {
      r = load_upgrade_slot(sv, canonical_group, aliases, {"DrivetrainID", "DrivetrainId", "Ordinal", "CarID", "CarId"},
                            stock_drivetrain_id, cat, fitted, out.values, out.tables_loaded);
    }
    if (!r.found && drivetrain_id != car_id) {
      r = load_upgrade_slot(sv, canonical_group, aliases, {"Ordinal", "CarID", "CarId", "DrivetrainID", "DrivetrainId"},
                            car_id, cat, fitted, out.values, out.tables_loaded);
    }
    return r;
  };
  const PartLoadResult r_trans =
      load_dt_slot("List_UpgradeDrivetrainTransmission",
                   {"List_UpgradeDrivetrainTransmission", "List_UpgradeTransmission"}, UpgradeCategory::kTransmission);
  const PartLoadResult r_diff =
      load_dt_slot("List_UpgradeDrivetrainDifferential",
                   {"List_UpgradeDrivetrainDifferential", "List_UpgradeDifferential"}, UpgradeCategory::kDifferential);
  const PartLoadResult r_clutch = load_dt_slot(
      "List_UpgradeDrivetrainClutch", {"List_UpgradeDrivetrainClutch", "List_UpgradeClutch"}, UpgradeCategory::kClutch);
  const PartLoadResult r_driveline =
      load_dt_slot("List_UpgradeDrivetrainDriveline", {"List_UpgradeDrivetrainDriveline", "List_UpgradeDriveline"},
                   UpgradeCategory::kTransmission);
  (void)r_driveline;

  // 10. Spring/Damper physics & Anti-Sway physics
  {
    const std::string sd_tbl = sv.find_table({"List_SpringDamperPhysics"});
    const std::string as_tbl = sv.find_table({"List_AntiSwayPhysics"});
    for (const std::string& axle : {std::string("Front"), std::string("Rear")}) {
      if (!sd_tbl.empty()) {
        bool has_sd = false;
        const int64_t sd_id = static_cast<int64_t>(
            std::llround(getv("List_UpgradeSpringDamper", {axle + "SpringDamperPhysicsID"}, -1.0, &has_sd)));
        if (has_sd && sd_id >= 0) {
          sv.load_row_key(sd_tbl, {"SpringDamperPhysicsID", "Id", "ID"}, sd_id, axle + "SpringDamper", out.values,
                          &out.tables_loaded);
        }
      }
      if (!as_tbl.empty()) {
        bool has_as = false;
        const int64_t as_id = static_cast<int64_t>(
            std::llround(getv("List_UpgradeAntiSway" + axle, {"AntiSwayPhysicsID"}, -1.0, &has_as)));
        if (has_as && as_id >= 0) {
          sv.load_row_key(as_tbl, {"AntiSwayPhysicsID", "Id", "ID"}, as_id, axle + "AntiSway", out.values,
                          &out.tables_loaded);
        }
      }
    }
  }

  // 11. Tire compound, friction curves, and List_TireBrand
  {
    const std::string tc_tbl = sv.find_table({"List_TireCompound"});
    bool has_tc = false;
    const int64_t tc_id = static_cast<int64_t>(
        std::llround(getv("List_UpgradeTireCompound", {"TireCompoundID", "TireCompoundId"}, -1.0, &has_tc)));
    if (!tc_tbl.empty() && has_tc && tc_id >= 0) {
      sv.load_row_key(tc_tbl, {"TireCompoundID", "Id", "ID"}, tc_id, "List_TireCompound", out.values,
                      &out.tables_loaded);
    }
    const std::string brand_tbl = sv.find_table({"List_TireBrand"});
    if (!brand_tbl.empty()) {
      bool has_bid = false;
      int64_t brand_id = static_cast<int64_t>(
          std::llround(getv("List_UpgradeTireCompound", {"TireBrandID", "BrandID", "ManufacturerID"}, -1.0, &has_bid)));
      if (!has_bid || brand_id <= 0) {
        brand_id = static_cast<int64_t>(
            std::llround(getv("List_TireCompound", {"TireBrandID", "BrandID", "ManufacturerID"}, -1.0, &has_bid)));
      }
      if (!has_bid || brand_id <= 0) {
        brand_id =
            static_cast<int64_t>(std::llround(getv("Data_Car", {"TireBrandID", "StockTireBrandID"}, -1.0, &has_bid)));
      }
      if (has_bid && brand_id >= 0) {
        std::map<std::string, std::string> brand_txt;
        if (sv.load_row_key(brand_tbl, {"Id", "ID", "TireBrandID", "BrandID"}, brand_id, "List_TireBrand", out.values,
                            &out.tables_loaded, &brand_txt)) {
          if (auto it = brand_txt.find("DisplayName"); it != brand_txt.end())
            out.tire_brand_name = it->second;
          else if (auto it2 = brand_txt.find("Name"); it2 != brand_txt.end())
            out.tire_brand_name = it2->second;
        }
      }
    }

    const std::string mc_tbl = sv.find_table({"List_TireFrictionMultiCurve"});
    const std::string fc_tbl = sv.find_table({"List_TireFrictionCurve"});
    if (!mc_tbl.empty()) {
      struct DirSpec {
        const char* group;
        const char* col;
        const char* curve;
      };
      static constexpr DirSpec kDirs[2] = {
          {"LatMultiCurve", "FrictionMultiCurveLateralID", "lat"},
          {"LongMultiCurve", "FrictionMultiCurveLongitudinalID", "long"},
      };
      for (const auto& d : kDirs) {
        bool has_mc = false;
        const int64_t mc_id = static_cast<int64_t>(std::llround(getv("List_TireCompound", {d.col}, -1.0, &has_mc)));
        if (!has_mc || mc_id < 0) continue;
        if (!sv.load_row_key(mc_tbl, {"FrictionMultiCurveID", "Id", "ID"}, mc_id, d.group, out.values,
                             &out.tables_loaded)) {
          continue;
        }
        if (!fc_tbl.empty()) {
          for (int c = 0; c < 2; ++c) {
            bool has_fc = false;
            const std::string fcol = "TireFrictionCurveID" + std::to_string(c);
            const int64_t fc_id = static_cast<int64_t>(std::llround(getv(d.group, {fcol}, -1.0, &has_fc)));
            if (!has_fc || fc_id < 0) continue;
            std::vector<double> samples;
            double fscale = 1.0;
            if (sv.load_curve_row(fc_tbl, {"FrictionCurveID", "Id", "ID"}, fc_id, {"NumCurveValues", "NumValues"}, "",
                                  nullptr, samples, &out.tables_loaded, &fscale)) {
              if (!samples.empty()) out.curves[std::string(d.curve) + std::to_string(c)] = std::move(samples);
              out.values[std::string(d.group) + ".FrictionScale" + std::to_string(c)] = fscale;
            }
          }
        }
      }
    }
  }

  // 12. Aero physics (List_AeroPhysics)
  {
    const std::string aero_tbl = sv.find_table({"List_AeroPhysics"});
    if (!aero_tbl.empty()) {
      bool has_fb = false;
      const int64_t fb_id =
          static_cast<int64_t>(std::llround(getv("List_UpgradeCarBodyFrontBumper", {"AeroPhysicsID"}, -1.0, &has_fb)));
      if (has_fb && fb_id > 0) {
        sv.load_row_key(aero_tbl, {"AeroPhysicsID", "Id", "ID"}, fb_id, "FrontBumperAero", out.values,
                        &out.tables_loaded);
      }
      bool has_rw = false;
      const int64_t rw_id =
          static_cast<int64_t>(std::llround(getv("List_UpgradeRearWing", {"AeroPhysicsID"}, -1.0, &has_rw)));
      if (has_rw && rw_id > 0) {
        sv.load_row_key(aero_tbl, {"AeroPhysicsID", "Id", "ID"}, rw_id, "RearWingAero", out.values, &out.tables_loaded);
      }
    }
  }

  // =========================================================================
  // Compute canonical structured physics fields & apply upgrade deltas
  // =========================================================================

  // A. Geometry, tyres, mass, weight distribution, CoG
  out.wheelbase_m = getv("Data_CarBody", {"ModelWheelbase", "Wheelbase"}, 2.65);
  if (out.wheelbase_m <= 1.2 || out.wheelbase_m > 5.0) out.wheelbase_m = 2.65;

  out.front_tire_width_mm = getv("Data_Car", {"FrontTireWidthMM"}, 225.0);
  out.front_tire_aspect = getv("Data_Car", {"FrontTireAspect"}, 45.0);
  out.front_rim_diameter_in = getv("Data_Car", {"FrontWheelDiameterIN"}, 17.0);
  out.rear_tire_width_mm = getv("Data_Car", {"RearTireWidthMM"}, out.front_tire_width_mm);
  out.rear_tire_aspect = getv("Data_Car", {"RearTireAspect"}, out.front_tire_aspect);
  out.rear_rim_diameter_in = getv("Data_Car", {"RearWheelDiameterIN"}, out.front_rim_diameter_in);

  if (r_tw_f.found) {
    out.front_tire_width_mm =
        getv("List_UpgradeCarBodyTireWidthFront", {"FrontTireWidth", "TireWidthMM"}, out.front_tire_width_mm);
    out.values["Data_Car.FrontTireWidthMM"] = out.front_tire_width_mm;
  }
  if (r_tw_r.found) {
    out.rear_tire_width_mm =
        getv("List_UpgradeCarBodyTireWidthRear", {"RearTireWidth", "TireWidthMM"}, out.rear_tire_width_mm);
    out.values["Data_Car.RearTireWidthMM"] = out.rear_tire_width_mm;
  }
  if (r_rim_f.found) {
    out.front_rim_diameter_in =
        getv("List_UpgradeRimSizeFront", {"FrontWheelDiameter", "WheelDiameterIN"}, out.front_rim_diameter_in);
    out.values["Data_Car.FrontWheelDiameterIN"] = out.front_rim_diameter_in;
  }
  if (r_rim_r.found) {
    out.rear_rim_diameter_in =
        getv("List_UpgradeRimSizeRear", {"RearWheelDiameter", "WheelDiameterIN"}, out.rear_rim_diameter_in);
    out.values["Data_Car.RearWheelDiameterIN"] = out.rear_rim_diameter_in;
  }

  out.front_track_width_m = getv("Data_CarBody", {"ModelFrontTrackOuter", "FrontTrackWidth"}, 1.78);
  out.rear_track_width_m = getv("Data_CarBody", {"ModelRearTrackOuter", "RearTrackWidth"}, out.front_track_width_m);
  if (out.front_track_width_m <= 0.8 || out.front_track_width_m > 3.0) out.front_track_width_m = 1.78;
  if (out.rear_track_width_m <= 0.8 || out.rear_track_width_m > 3.0) out.rear_track_width_m = out.front_track_width_m;

  // Mass baseline
  double base_mass = 0.0;
  bool has_weight_mass = false;
  const double row_mass = getv("List_UpgradeCarBodyWeight", {"Mass"}, 0.0, &has_weight_mass);
  const double car_curb = normalize_curb_weight_kg(getv("Data_Car", {"CurbWeight"}, 0.0));
  if (has_weight_mass && row_mass >= 300.0) {
    base_mass = row_mass;
  } else if (car_curb >= 300.0) {
    base_mass = car_curb;
  } else {
    base_mass = 1400.0;
  }
  out.stock_mass_kg = stock_ref ? stock_ref->stock_mass_kg : base_mass;

  // Sum MassDiff and WeightDistDiff across all non-weight loaded upgrade rows (matching database.cpp lines 905-916).
  double total_mass_diff = 0.0;
  double total_wdist_diff = 0.0;
  if (has_weight_mass && row_mass < 300.0) {
    total_mass_diff += getv("List_UpgradeCarBodyWeight", {"MassDiff"}, 0.0);
  }
  static const char* const kDeltaTables[] = {
      "List_UpgradeEngine",
      "List_UpgradeDrivetrain",
      "List_UpgradeCarBody",
      "List_UpgradeBrakes",
      "List_UpgradeSpringDamper",
      "List_UpgradeAntiSwayFront",
      "List_UpgradeAntiSwayRear",
      "List_UpgradeTireCompound",
      "List_UpgradeRearWing",
      "List_UpgradeRimSizeFront",
      "List_UpgradeRimSizeRear",
      "List_UpgradeCarBodyFrontBumper",
      "List_UpgradeCarBodyRearBumper",
      "List_UpgradeCarBodyHood",
      "List_UpgradeCarBodySideSkirt",
      "List_UpgradeCarBodyTireWidthFront",
      "List_UpgradeCarBodyTireWidthRear",
      "List_UpgradeCarBodyChassisStiffness",
      "List_UpgradeEngineCamshaft",
      "List_UpgradeEngineValves",
      "List_UpgradeEngineDisplacement",
      "List_UpgradeEnginePistonsCompression",
      "List_UpgradeEngineFuelSystem",
      "List_UpgradeEngineIgnition",
      "List_UpgradeEngineExhaust",
      "List_UpgradeEngineIntake",
      "List_UpgradeEngineFlywheel",
      "List_UpgradeEngineManifold",
      "List_UpgradeEngineRestrictorPlate",
      "List_UpgradeEngineOilCooling",
      "List_UpgradeEngineTurboSingle",
      "List_UpgradeEngineTurboTwin",
      "List_UpgradeEngineTurboQuad",
      "List_UpgradeEngineDSC",
      "List_UpgradeEngineCSC",
      "List_UpgradeEngineIntercooler",
      "List_UpgradeAspiration",
      "List_UpgradeDrivetrainClutch",
      "List_UpgradeDrivetrainTransmission",
      "List_UpgradeDrivetrainDriveline",
      "List_UpgradeDrivetrainDifferential",
  };
  for (const char* tbl : kDeltaTables) {
    total_mass_diff += getv(tbl, {"MassDiff"}, 0.0);
    total_wdist_diff += getv(tbl, {"WeightDistDiff"}, 0.0);
  }

  // Apply synthetic mass deltas for any requested category not satisfied by a DB row.
  auto apply_synthetic_mass_if_needed = [&](UpgradeCategory cat, const PartLoadResult& lr) {
    const int32_t req_lvl = effective_category_level(fitted, cat);
    if (req_lvl > 0 && !lr.satisfied_upgrade) {
      total_mass_diff += synthetic_tier_spec(cat, req_lvl, out.stock_mass_kg).mass_delta_kg;
    }
  };
  apply_synthetic_mass_if_needed(UpgradeCategory::kWeightReduction, r_weight);
  apply_synthetic_mass_if_needed(UpgradeCategory::kBrakes, r_brakes);
  apply_synthetic_mass_if_needed(UpgradeCategory::kSuspension, r_susp);
  apply_synthetic_mass_if_needed(UpgradeCategory::kAntiRollBars, r_arb_f);
  apply_synthetic_mass_if_needed(UpgradeCategory::kExhaust, r_exhaust);
  apply_synthetic_mass_if_needed(UpgradeCategory::kIntake, r_intake);
  apply_synthetic_mass_if_needed(UpgradeCategory::kTransmission, r_trans);
  apply_synthetic_mass_if_needed(UpgradeCategory::kDifferential, r_diff);
  apply_synthetic_mass_if_needed(UpgradeCategory::kClutch, r_clutch);
  if (effective_category_level(fitted, UpgradeCategory::kAero) > 0 && !r_aero_rear.satisfied_upgrade &&
      !r_aero_front.satisfied_upgrade) {
    total_mass_diff += synthetic_tier_spec(UpgradeCategory::kAero,
                                           effective_category_level(fitted, UpgradeCategory::kAero), out.stock_mass_kg)
                           .mass_delta_kg;
  }
  if (effective_category_level(fitted, UpgradeCategory::kEngine) > 0 && !r_cam.satisfied_upgrade &&
      !r_valves.satisfied_upgrade && !r_disp.satisfied_upgrade && !r_pistons.satisfied_upgrade) {
    total_mass_diff +=
        synthetic_tier_spec(UpgradeCategory::kEngine, effective_category_level(fitted, UpgradeCategory::kEngine),
                            out.stock_mass_kg)
            .mass_delta_kg;
  }
  if (synthetic_engine_swap_tier >= 1 && synthetic_engine_swap_tier <= 3) {
    total_mass_diff += synthetic_engine_swaps()[static_cast<size_t>(synthetic_engine_swap_tier - 1)].mass_delta_kg;
  }

  // B. Drivetrain layout (stock or swapped)
  bool has_dt_type = false;
  int64_t db_dt_type =
      static_cast<int64_t>(std::llround(getv("Data_Drivetrain", {"DrivetypeID", "DriveTypeID"}, 0.0, &has_dt_type)));
  if (!has_dt_type || db_dt_type <= 0) {
    db_dt_type = static_cast<int64_t>(std::llround(getv("Data_Car", {"DriveTypeID", "DrivetypeID"}, 2.0)));
  }
  const int32_t stock_layout = stock_ref ? stock_ref->drivetrain_layout : drivetype_db_to_layout(db_dt_type);
  out.drivetrain_layout = drivetype_db_to_layout(db_dt_type);

  if (synthetic_drivetrain_target_db >= 1 && synthetic_drivetrain_target_db <= 3) {
    const int32_t new_layout = drivetype_db_to_layout(synthetic_drivetrain_target_db);
    if (new_layout != stock_layout) {
      if (new_layout == 2) {
        total_mass_diff += 45.0;  // AWD transfer case + front diff + half-shafts
        total_wdist_diff += (stock_layout == 1) ? 0.025 : -0.025;
      } else if (stock_layout == 2) {
        total_mass_diff -= 45.0;
        total_wdist_diff += (new_layout == 1) ? -0.025 : 0.025;
      }
    }
    out.drivetrain_layout = new_layout;
    out.values["Data_Drivetrain.DrivetypeID"] = static_cast<double>(synthetic_drivetrain_target_db);
    out.values["Data_Car.DriveTypeID"] = static_cast<double>(synthetic_drivetrain_target_db);
  } else {
    out.values["Data_Drivetrain.DrivetypeID"] = static_cast<double>(layout_to_drivetype_db(out.drivetrain_layout));
  }

  // Final mass, weight dist, CoG height
  out.curb_mass_kg = std::max(450.0, base_mass + total_mass_diff);

  double base_wdist = getv("List_UpgradeCarBodyWeight", {"CMBackFront"}, -1.0);
  if (base_wdist <= 0.15 || base_wdist >= 0.90) {
    const double raw_wd = getv("Data_Car", {"WeightDistribution"}, 0.52);
    if (raw_wd > 20.0 && raw_wd < 85.0)
      base_wdist = raw_wd * 0.01;
    else if (raw_wd > 0.20 && raw_wd < 0.85)
      base_wdist = raw_wd;
    else
      base_wdist = 0.52;
  }
  out.weight_dist_front = std::clamp(base_wdist + total_wdist_diff, 0.28, 0.72);

  const double base_cog = getv("List_UpgradeCarBodyWeight", {"CMHeight"}, 0.48);
  const double cm_height_diff = getv("List_UpgradeCarBodyChassisStiffness", {"CMHeightDiff"}, 1.0);
  out.cog_height_m = std::clamp(((base_cog > 0.15 && base_cog < 1.5) ? base_cog : 0.48) *
                                    ((cm_height_diff > 0.5 && cm_height_diff < 1.5) ? cm_height_diff : 1.0),
                                0.22, 1.20);

  out.values["List_UpgradeCarBodyWeight.Mass"] = out.curb_mass_kg;
  out.values["List_UpgradeCarBodyWeight.CMBackFront"] = out.weight_dist_front;
  out.values["List_UpgradeCarBodyWeight.CMHeight"] = out.cog_height_m;

  // C. Suspension, Ride Height, ARBs, Chassis Stiffness
  const double stock_f_rh =
      getv("Data_CarBody", {"ModelFrontStockRideHeight"}, getv("Data_Car", {"FrontStockRideHeight"}, 0.16));
  const double stock_r_rh =
      getv("Data_CarBody", {"ModelRearStockRideHeight"}, getv("Data_Car", {"RearStockRideHeight"}, 0.17));
  out.front_ride_height_m = getv("FrontSpringDamper", {"DefRideHeight"}, stock_f_rh);
  out.rear_ride_height_m = getv("RearSpringDamper", {"DefRideHeight"}, stock_r_rh);

  const double def_f_sp = getv("FrontSpringDamper", {"DefSpringRate"}, 32.0);
  const double def_r_sp = getv("RearSpringDamper", {"DefSpringRate"}, 34.0);
  const double def_f_bp = getv("FrontSpringDamper", {"DefDampenBumpRate"}, 2.5);
  const double def_r_bp = getv("RearSpringDamper", {"DefDampenBumpRate"}, 2.6);
  const double def_f_rb = getv("FrontSpringDamper", {"DefDampenReboundRate"}, 3.7);
  const double def_r_rb = getv("RearSpringDamper", {"DefDampenReboundRate"}, 3.8);
  const double def_f_arb = getv("FrontAntiSway", {"DefSwaybarStiffness"}, 12.5);
  const double def_r_arb = getv("RearAntiSway", {"DefSwaybarStiffness"}, 11.5);

  out.front_spring_rate_n_per_m = def_f_sp * out.curb_mass_kg;
  out.rear_spring_rate_n_per_m = def_r_sp * out.curb_mass_kg;
  out.front_damper_bump = def_f_bp * out.curb_mass_kg;
  out.rear_damper_bump = def_r_bp * out.curb_mass_kg;
  out.front_damper_rebound = def_f_rb * out.curb_mass_kg;
  out.rear_damper_rebound = def_r_rb * out.curb_mass_kg;
  out.front_arb_stiffness = def_f_arb * out.curb_mass_kg;
  out.rear_arb_stiffness = def_r_arb * out.curb_mass_kg;

  const int32_t susp_lvl = effective_category_level(fitted, UpgradeCategory::kSuspension);
  if (susp_lvl > 0 && !r_susp.satisfied_upgrade) {
    if (susp_lvl == 4) {
      out.front_ride_height_m += 0.05;
      out.rear_ride_height_m += 0.05;
      out.cog_height_m += 0.04;
      out.front_spring_rate_n_per_m *= 0.88;
      out.rear_spring_rate_n_per_m *= 0.88;
      out.front_damper_bump *= 1.25;
      out.rear_damper_bump *= 1.25;
      out.front_damper_rebound *= 1.20;
      out.rear_damper_rebound *= 1.20;
    } else {
      const double mult = (susp_lvl == 1) ? 1.18 : (susp_lvl == 2 ? 1.38 : 1.65);
      const double drop = (susp_lvl == 1) ? 0.015 : (susp_lvl == 2 ? 0.028 : 0.042);
      out.front_spring_rate_n_per_m *= mult;
      out.rear_spring_rate_n_per_m *= mult;
      out.front_damper_bump *= mult;
      out.rear_damper_bump *= mult;
      out.front_damper_rebound *= mult;
      out.rear_damper_rebound *= mult;
      out.front_ride_height_m = std::max(0.06, out.front_ride_height_m - drop);
      out.rear_ride_height_m = std::max(0.06, out.rear_ride_height_m - drop);
      out.cog_height_m = std::max(0.22, out.cog_height_m - drop);
    }
    out.values["List_UpgradeSpringDamper.Level"] = static_cast<double>(susp_lvl);
    out.values["FrontSpringDamper.DefSpringRate"] = out.front_spring_rate_n_per_m / out.curb_mass_kg;
    out.values["RearSpringDamper.DefSpringRate"] = out.rear_spring_rate_n_per_m / out.curb_mass_kg;
    out.values["FrontSpringDamper.DefDampenBumpRate"] = out.front_damper_bump / out.curb_mass_kg;
    out.values["RearSpringDamper.DefDampenBumpRate"] = out.rear_damper_bump / out.curb_mass_kg;
    out.values["FrontSpringDamper.DefDampenReboundRate"] = out.front_damper_rebound / out.curb_mass_kg;
    out.values["RearSpringDamper.DefDampenReboundRate"] = out.rear_damper_rebound / out.curb_mass_kg;
    out.values["FrontSpringDamper.DefRideHeight"] = out.front_ride_height_m;
    out.values["RearSpringDamper.DefRideHeight"] = out.rear_ride_height_m;
    out.values["List_UpgradeCarBodyWeight.CMHeight"] = out.cog_height_m;
  } else if (r_susp.found && r_susp.loaded_level >= 1) {
    const double rh_delta = 0.5 * ((out.front_ride_height_m - stock_f_rh) + (out.rear_ride_height_m - stock_r_rh));
    if (r_susp.loaded_level == 4 && rh_delta > 0.005) {
      out.cog_height_m = std::min(1.20, out.cog_height_m + std::clamp(rh_delta, 0.01, 0.25));
    } else if (r_susp.loaded_level <= 3 && rh_delta < -1e-4) {
      out.cog_height_m = std::max(0.22, out.cog_height_m + std::clamp(rh_delta, -0.15, 0.0));
    }
    out.values["List_UpgradeCarBodyWeight.CMHeight"] = out.cog_height_m;
  }

  const int32_t arb_lvl = effective_category_level(fitted, UpgradeCategory::kAntiRollBars);
  if (arb_lvl > 0 && !r_arb_f.satisfied_upgrade && !r_arb_r.satisfied_upgrade) {
    const double mult = (arb_lvl == 1) ? 1.20 : (arb_lvl == 2 ? 1.42 : 1.70);
    out.front_arb_stiffness *= mult;
    out.rear_arb_stiffness *= mult;
    out.values["List_UpgradeAntiSwayFront.Level"] = static_cast<double>(arb_lvl);
    out.values["List_UpgradeAntiSwayRear.Level"] = static_cast<double>(arb_lvl);
    out.values["FrontAntiSway.DefSwaybarStiffness"] = out.front_arb_stiffness / out.curb_mass_kg;
    out.values["RearAntiSway.DefSwaybarStiffness"] = out.rear_arb_stiffness / out.curb_mass_kg;
  }

  const double ch_f_lat = getv("List_UpgradeCarBodyChassisStiffness", {"FrontLatFrictionScale"}, 1.0);
  const double ch_r_lat = getv("List_UpgradeCarBodyChassisStiffness", {"RearLatFrictionScale"}, 1.0);
  out.chassis_stiffness_scale = 0.5 * (ch_f_lat + ch_r_lat);
  if (susp_lvl > 0 && !r_chassis.satisfied_upgrade && std::fabs(out.chassis_stiffness_scale - 1.0) < 1e-4) {
    out.chassis_stiffness_scale = (susp_lvl == 1) ? 1.015 : (susp_lvl == 2 ? 1.035 : 1.06);
  }

  // D. Engine, Power, Torque, Forced Induction
  out.engine_inertia =
      getv("Data_Engine", {"MomentInertia"}, 0.12) + getv("List_UpgradeEngineFlywheel", {"MomentInertia"}, 0.08);
  out.displacement_cc = getv("Data_Engine", {"Displacement", "EngineDisplacement", "DisplacementCC"}, 0.0);
  if (out.displacement_cc > 0.0 && out.displacement_cc < 20.0) out.displacement_cc *= 1000.0;  // litres -> cc

  // Redline / Idle RPM
  bool has_cam_redline = false;
  const double cam_redline = getv("List_UpgradeEngineCamshaft", {"RedlineRPM"}, 0.0, &has_cam_redline);
  const double cam_idle = getv("List_UpgradeEngineCamshaft", {"StallRPM"}, 0.0);
  if (cam_idle > 300.0 && cam_idle < 3000.0) out.idle_rpm = cam_idle;

  if (has_cam_redline && cam_redline > 3000.0) {
    out.redline_rpm = std::clamp(cam_redline, 4000.0, 12500.0);
  } else {
    bool has_eng_rl = false;
    const double eng_rl = getv("Data_Engine", {"RedlineRPM"}, 0.0, &has_eng_rl);
    if (has_eng_rl && eng_rl > 3000.0) {
      out.redline_rpm = std::clamp(eng_rl, 4000.0, 12500.0);
    } else {
      const double raw_rl = getv("Data_Car", {"SimRedlineAngVel"}, 0.0);
      if (raw_rl > 100.0) {
        const double rpm = (raw_rl < 2000.0) ? (raw_rl * 60.0 / (2.0 * kPi)) : raw_rl;
        out.redline_rpm = std::clamp(rpm, 4500.0, 11500.0);
      }
    }
  }
  out.rev_limit_rpm = out.redline_rpm + 350.0;
  out.peak_torque_rpm = out.redline_rpm * 0.62;
  out.peak_power_rpm = out.redline_rpm * 0.88;

  // Additive engine upgrade torque scale (matches from_physics.cpp lines 395-431).
  double upg_sum = 1.0;
  static const char* const kTorqueTables[] = {
      "List_UpgradeEngineValves",          "List_UpgradeEngineDisplacement", "List_UpgradeEnginePistonsCompression",
      "List_UpgradeEngineFuelSystem",      "List_UpgradeEngineIgnition",     "List_UpgradeEngineExhaust",
      "List_UpgradeEngineIntake",          "List_UpgradeEngineManifold",     "List_UpgradeEngineOilCooling",
      "List_UpgradeEngineRestrictorPlate", "List_NAEngineUpgradeTorque",
  };
  for (const char* tbl : kTorqueTables) {
    bool has_ts = false;
    const double ts = getv(tbl, {"TorqueScale"}, 1.0, &has_ts);
    if (has_ts && std::isfinite(ts)) upg_sum += (ts - 1.0);
  }

  // Synthetic fallback engine breathing/internals torque gains when DB tables didn't satisfy requested level.
  double syn_power_extra = 1.0;
  const int32_t req_eng_lvl = effective_category_level(fitted, UpgradeCategory::kEngine);
  if (req_eng_lvl > 0 && !r_cam.satisfied_upgrade && !r_valves.satisfied_upgrade && !r_disp.satisfied_upgrade &&
      !r_pistons.satisfied_upgrade) {
    const auto spec = synthetic_tier_spec(UpgradeCategory::kEngine, req_eng_lvl, out.stock_mass_kg);
    upg_sum += (spec.torque_scale - 1.0);
    syn_power_extra *= (spec.power_scale / std::max(0.01, spec.torque_scale));
    out.redline_rpm = std::min(11800.0, out.redline_rpm * (1.0 + 0.03 * static_cast<double>(std::min(req_eng_lvl, 3))));
    out.rev_limit_rpm = out.redline_rpm + 350.0;
    out.values["List_UpgradeEngineCamshaft.RedlineRPM"] = out.redline_rpm;
    out.values["List_UpgradeEngineCamshaft.Level"] = static_cast<double>(req_eng_lvl);
  }
  const int32_t req_exh_lvl = effective_category_level(fitted, UpgradeCategory::kExhaust);
  if (req_exh_lvl > 0 && !r_exhaust.satisfied_upgrade) {
    const auto spec = synthetic_tier_spec(UpgradeCategory::kExhaust, req_exh_lvl, out.stock_mass_kg);
    upg_sum += (spec.torque_scale - 1.0);
    out.values["List_UpgradeEngineExhaust.TorqueScale"] = spec.torque_scale;
    out.values["List_UpgradeEngineExhaust.MassDiff"] = spec.mass_delta_kg;
    out.values["List_UpgradeEngineExhaust.Level"] = static_cast<double>(req_exh_lvl);
  }
  const int32_t req_int_lvl = effective_category_level(fitted, UpgradeCategory::kIntake);
  if (req_int_lvl > 0 && !r_intake.satisfied_upgrade) {
    const auto spec = synthetic_tier_spec(UpgradeCategory::kIntake, req_int_lvl, out.stock_mass_kg);
    upg_sum += (spec.torque_scale - 1.0);
    out.values["List_UpgradeEngineIntake.TorqueScale"] = spec.torque_scale;
    out.values["List_UpgradeEngineIntake.MassDiff"] = spec.mass_delta_kg;
    out.values["List_UpgradeEngineIntake.Level"] = static_cast<double>(req_int_lvl);
  }
  if (req_asp_lvl > 0 && target_aspiration_kind <= 1 && !r_intercooler.satisfied_upgrade) {
    const auto spec = synthetic_tier_spec(UpgradeCategory::kAspiration, req_asp_lvl, out.stock_mass_kg);
    upg_sum += (spec.torque_scale - 1.0);
  }
  if (req_turbo_lvl > 0 && target_aspiration_kind <= 1) {
    // User requested turbo upgrade on a car without explicit aspiration swap -> treat as Single Turbo upgrade.
    const auto spec = synthetic_tier_spec(UpgradeCategory::kTurbo, req_turbo_lvl, out.stock_mass_kg);
    out.values["List_UpgradeEngineTurboSingle.MinScale"] = 1.04;
    out.values["List_UpgradeEngineTurboSingle.MaxScale"] = 1.0 + (spec.torque_scale - 1.0) * 1.15;
    out.values["List_UpgradeEngineTurboSingle.RobScale"] = 0.97;
    out.values["List_UpgradeEngineTurboSingle.MomentInertia"] = 18.0;
    out.values["List_UpgradeEngineTurboSingle.PowerMinScale"] = 10.0;
    out.values["List_UpgradeEngineTurboSingle.PowerMaxScale"] = 122.0;
    out.values["List_UpgradeEngineTurboSingle.Level"] = static_cast<double>(req_turbo_lvl);
    target_aspiration_kind = 2;
    r_fi.found = true;
    r_fi.satisfied_upgrade = true;
  }

  // Forced induction multiplier & boost PSI (matches from_physics.cpp lines 404-468).
  std::string turbo_grp;
  for (const char* t :
       {"List_UpgradeEngineTurboSingle", "List_UpgradeEngineTurboTwin", "List_UpgradeEngineTurboQuad"}) {
    if (out.has_value(std::string(t) + ".MaxScale")) {
      turbo_grp = t;
      break;
    }
  }
  std::string sc_grp;
  for (const char* t : {"List_UpgradeEngineDSC", "List_UpgradeEngineCSC"}) {
    if (out.has_value(std::string(t) + ".RedlineRPMScale")) {
      sc_grp = t;
      break;
    }
  }

  const double ic_scale = getv("List_UpgradeEngineIntercooler", {"MaxScaleScale"}, 1.0);
  double s_upg = upg_sum;
  if (!turbo_grp.empty()) s_upg += getv(turbo_grp, {"RobScale"}, 1.0) - 1.0;
  if (!sc_grp.empty()) s_upg += getv(sc_grp, {"RobScale"}, 1.0) - 1.0;
  s_upg = std::max(0.05, s_upg);

  double boost_scale_max = 1.0;
  double boost_psi = 0.0;
  if (!turbo_grp.empty()) {
    const double max_s = getv(turbo_grp, {"MaxScale"}, 1.0);
    boost_scale_max = 1.0 + ((max_s - 1.0) + (ic_scale - 1.0)) / s_upg;
    boost_psi = std::max(0.0, 14.7 * (2.0 * (max_s - 1.0) + 1.0));
    out.aspiration_code = 'T';
    if (turbo_grp == "List_UpgradeEngineTurboSingle")
      out.aspiration_type_id = 2;
    else if (turbo_grp == "List_UpgradeEngineTurboTwin")
      out.aspiration_type_id = 3;
    else
      out.aspiration_type_id = 4;
  } else if (!sc_grp.empty()) {
    const double red_s = getv(sc_grp, {"RedlineRPMScale"}, 1.0);
    boost_scale_max = 1.0 + ((red_s - 1.0) + (ic_scale - 1.0)) / s_upg;
    boost_psi = std::max(0.0, 14.7 * (2.0 * (red_s - 1.0) + 1.0));
    out.aspiration_code = 'S';
    out.aspiration_type_id = (sc_grp == "List_UpgradeEngineDSC") ? 5 : 6;
  } else {
    out.aspiration_code = (target_aspiration_kind == 1) ? 'N' : out.aspiration_code;
    out.aspiration_type_id = (out.aspiration_code == 'T') ? 2 : (out.aspiration_code == 'S' ? 5 : 1);
  }
  out.boost_max_psi = boost_psi;
  out.boost_scale_max = boost_scale_max;
  out.torque_scale = s_upg * boost_scale_max;

  // Baseline power & torque extraction
  // Match existing query_car_physics() Data_Car.SimPeakPower / SimPeakTorque unit decoding verbatim.
  auto decode_sim_power_kw = [](double raw_p) -> double {
    if (!std::isfinite(raw_p) || raw_p <= 0.0) return 0.0;
    double kw = raw_p;
    if (raw_p > 25000.0)
      kw = raw_p * 0.001;
    else if (raw_p > 20.0)
      kw = raw_p * 0.1;
    return std::clamp(kw, 45.0, 1500.0);
  };
  auto decode_sim_torque_nm = [](double raw_t) -> double {
    if (!std::isfinite(raw_t) || raw_t <= 0.0) return 0.0;
    const double nm = (raw_t < 30.0) ? (raw_t * 100.0) : raw_t;
    return std::clamp(nm, 80.0, 2500.0);
  };

  if (has_db_torque_curve) {
    double base_tc_scale = getv("List_TorqueCurve", {"TorqueScale"}, 300.0);
    double swap_pwr_extra = 1.0;
    if (synthetic_engine_swap_tier >= 1 && synthetic_engine_swap_tier <= 3) {
      const auto& sw = synthetic_engine_swaps()[static_cast<size_t>(synthetic_engine_swap_tier - 1)];
      base_tc_scale *= sw.torque_scale;
      swap_pwr_extra = sw.power_scale / std::max(0.05, sw.torque_scale);
      out.cylinder_count = sw.cylinders;
      out.displacement_cc = sw.displacement_cc;
      out.redline_rpm = std::max(out.redline_rpm, sw.redline_rpm);
      out.rev_limit_rpm = out.redline_rpm + 350.0;
      out.values["List_UpgradeEngineCamshaft.RedlineRPM"] = out.redline_rpm;
    }
    out.values["List_TorqueCurve.BaseTorqueScale"] = base_tc_scale;
    out.values["List_TorqueCurve.TorqueScale"] = base_tc_scale * upg_sum;
    const double tc_max_rpm = getv("List_UpgradeEngineCamshaft", {"TorqueCurveMaxRPM"}, out.redline_rpm * 1.05);
    const double eff_mult = base_tc_scale * s_upg * boost_scale_max;
    evaluate_torque_curve(out.curves["torque"], tc_max_rpm, out.idle_rpm, out.redline_rpm, eff_mult, out.peak_torque_nm,
                          out.peak_torque_rpm, out.peak_power_kw, out.peak_power_rpm);
    out.peak_power_kw *= syn_power_extra * swap_pwr_extra;
  } else {
    double base_kw = 0.0;
    double base_nm = 0.0;
    if (loaded_data_engine) {
      bool has_ep = false;
      const double ep = getv("Data_Engine", {"PeakPowerKW", "PeakPower", "SimPeakPower"}, 0.0, &has_ep);
      if (has_ep && ep > 0.0) base_kw = (ep > 25000.0) ? (ep * 0.001) : (ep > 2000.0 ? ep * 0.1 : ep);
      bool has_et = false;
      const double et = getv("Data_Engine", {"PeakTorqueNM", "PeakTorque", "SimPeakTorque"}, 0.0, &has_et);
      if (has_et && et > 0.0) base_nm = decode_sim_torque_nm(et);
    }
    if (base_kw <= 0.0) {
      base_kw = decode_sim_power_kw(getv("Data_Car", {"SimPeakPower"}, 0.0));
    }
    if (base_nm <= 0.0) {
      base_nm = decode_sim_torque_nm(getv("Data_Car", {"SimPeakTorque"}, 0.0));
    }
    if (base_kw <= 0.0) base_kw = 180.0;
    if (base_nm <= 0.0)
      base_nm = std::clamp(base_kw * 1000.0 / (out.peak_power_rpm * (2.0 * kPi / 60.0)) * 1.15, 110.0, 1800.0);

    // Apply synthetic engine swap multipliers if used.
    if (synthetic_engine_swap_tier >= 1 && synthetic_engine_swap_tier <= 3) {
      const auto& sw = synthetic_engine_swaps()[static_cast<size_t>(synthetic_engine_swap_tier - 1)];
      base_kw *= sw.power_scale;
      base_nm *= sw.torque_scale;
      out.cylinder_count = sw.cylinders;
      out.displacement_cc = sw.displacement_cc;
      out.redline_rpm = std::max(out.redline_rpm, sw.redline_rpm);
      out.rev_limit_rpm = out.redline_rpm + 350.0;
      out.peak_torque_rpm = out.redline_rpm * 0.60;
      out.peak_power_rpm = out.redline_rpm * 0.88;
    }

    // Scale relative to stock effective torque scale so stock DB cars match SimPeakPower/SimPeakTorque exactly.
    const double ref_scale =
        (stock_ref && !engine_swapped_from_db && stock_ref->torque_scale > 0.05) ? stock_ref->torque_scale : 1.0;
    const double rel_torque_mult = out.torque_scale / ref_scale;
    const double rl_ratio = (stock_ref && !engine_swapped_from_db && stock_ref->redline_rpm > 1000.0)
                                ? std::clamp(out.redline_rpm / stock_ref->redline_rpm, 0.85, 1.35)
                                : 1.0;
    out.peak_torque_nm = base_nm * rel_torque_mult;
    out.peak_power_kw = base_kw * rel_torque_mult * rl_ratio * syn_power_extra;

    // Synthesize a clean torque curve + List_TorqueCurve values for drive::apply_physics consumers.
    std::vector<double> syn_curve;
    double tc_max = 0.0;
    double tc_scale = 0.0;
    synthesize_torque_curve(out.idle_rpm, out.redline_rpm, out.peak_torque_rpm,
                            out.peak_torque_nm / std::max(0.05, boost_scale_max),
                            out.peak_power_kw / std::max(0.05, boost_scale_max), syn_curve, tc_max, tc_scale);
    out.curves["torque"] = std::move(syn_curve);
    out.values["List_TorqueCurve.BaseTorqueScale"] = tc_scale / std::max(0.05, s_upg);
    out.values["List_TorqueCurve.TorqueScale"] = tc_scale;
    out.values["List_UpgradeEngineCamshaft.TorqueCurveMaxRPM"] = tc_max;
    out.values["List_UpgradeEngineCamshaft.RedlineRPM"] = out.redline_rpm;
    out.values["List_UpgradeEngineCamshaft.StallRPM"] = out.idle_rpm;
  }

  // E. Transmission (Gear0..Gear8), Final Drive, Clutch, Differential
  out.gear_ratios = {-3.20, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
  bool loaded_gears = false;
  if (r_trans.found) {
    bool has_fd = false;
    const double fd = getv("List_UpgradeDrivetrainTransmission", {"FinalDriveRatio", "FinalDrive"}, 0.0, &has_fd);
    if (has_fd && fd > 1.5 && fd < 7.0) out.final_drive = fd;

    bool has_g0 = false;
    const double g0 = getv("List_UpgradeDrivetrainTransmission", {"GearRatio0", "Gear0"}, -3.20, &has_g0);
    if (has_g0 && std::isfinite(g0) && std::fabs(g0) > 0.5) out.gear_ratios[0] = (g0 > 0.0) ? -g0 : g0;

    bool has_ng = false;
    const int ng_raw =
        static_cast<int>(std::llround(getv("List_UpgradeDrivetrainTransmission", {"NumGears"}, 0.0, &has_ng)));
    const int max_g = has_ng ? std::clamp(ng_raw, 4, 8) : 8;
    int count = 0;
    for (int i = 1; i <= max_g && i <= 8; ++i) {
      const std::string c1 = "GearRatio" + std::to_string(i);
      const std::string c2 = "Gear" + std::to_string(i);
      bool hg = false;
      const double r = getv("List_UpgradeDrivetrainTransmission", {c1, c2}, 0.0, &hg);
      if (hg && r > 0.3 && r < 7.0) {
        out.gear_ratios[static_cast<size_t>(i)] = r;
        count = i;
      }
    }
    if (count >= 4) {
      out.num_gears = count;
      loaded_gears = true;
    }
    const double shift_t = getv("List_UpgradeDrivetrainTransmission", {"GearShiftTime"}, 0.0);
    if (shift_t > 0.01 && shift_t < 1.0) out.gear_shift_time_s = shift_t;
  }

  if (!loaded_gears) {
    const int ng = std::clamp(static_cast<int>(std::llround(getv("Data_Car", {"NumGears"}, 6.0))), 4, 8);
    out.num_gears = ng;
    const auto syn = synthesize_gear_ratios(ng);
    for (size_t i = 0; i < syn.size() && i < 8; ++i) out.gear_ratios[i + 1] = syn[i];
  }

  const int32_t trans_lvl = effective_category_level(fitted, UpgradeCategory::kTransmission);
  if (trans_lvl > 0 && !r_trans.satisfied_upgrade) {
    if (trans_lvl >= 2 && out.num_gears < 6) {
      out.num_gears = 6;
      const auto close6 = synthesize_gear_ratios(6);
      for (size_t i = 0; i < close6.size(); ++i) out.gear_ratios[i + 1] = close6[i];
    }
    out.gear_shift_time_s = (trans_lvl == 1) ? 0.13 : (trans_lvl == 2 ? 0.095 : 0.060);
    out.values["List_UpgradeDrivetrainTransmission.Level"] = static_cast<double>(trans_lvl);
    out.values["List_UpgradeDrivetrainTransmission.GearShiftTime"] = out.gear_shift_time_s;
    out.values["List_UpgradeDrivetrainTransmission.NumGears"] = static_cast<double>(out.num_gears + 1);
    out.values["List_UpgradeDrivetrainTransmission.FinalDriveRatio"] = out.final_drive;
    for (int i = 0; i <= 8; ++i) {
      out.values["List_UpgradeDrivetrainTransmission.GearRatio" + std::to_string(i)] =
          out.gear_ratios[static_cast<size_t>(i)];
    }
  }

  // Clutch
  out.clutch_max_torque_nm =
      getv("List_UpgradeDrivetrainClutch", {"ClutchMaxTorque"}, std::max(400.0, out.peak_torque_nm * 1.25));
  const int32_t clutch_lvl = effective_category_level(fitted, UpgradeCategory::kClutch);
  if (clutch_lvl > 0 && !r_clutch.satisfied_upgrade) {
    const double mult = (clutch_lvl == 1) ? 1.20 : (clutch_lvl == 2 ? 1.45 : 1.80);
    out.clutch_max_torque_nm =
        std::max(out.clutch_max_torque_nm * mult, out.peak_torque_nm * (1.10 + 0.12 * clutch_lvl));
    out.gear_shift_time_s = std::max(0.045, out.gear_shift_time_s * (1.0 - 0.08 * static_cast<double>(clutch_lvl)));
    out.values["List_UpgradeDrivetrainClutch.Level"] = static_cast<double>(clutch_lvl);
    out.values["List_UpgradeDrivetrainClutch.ClutchMaxTorque"] = out.clutch_max_torque_nm;
  }

  // Differential
  out.awd_rear_torque_split = getv("List_UpgradeDrivetrainDifferential", {"RearToqueSplit", "RearTorqueSplit"},
                                   (out.drivetrain_layout == 2) ? 0.65 : (out.drivetrain_layout == 1 ? 1.0 : 0.0));
  out.diff_front_accel_lock = getv("List_UpgradeDrivetrainDifferential", {"FrontLimitedSlipTorqueAccel"}, 0.0);
  out.diff_front_decel_lock = getv("List_UpgradeDrivetrainDifferential", {"FrontLimitedSlipTorqueDecel"}, 0.0);
  out.diff_rear_accel_lock = getv("List_UpgradeDrivetrainDifferential", {"RearLimitedSlipTorqueAccel"}, 0.0);
  out.diff_rear_decel_lock = getv("List_UpgradeDrivetrainDifferential", {"RearLimitedSlipTorqueDecel"}, 0.0);
  out.diff_center_lock = getv("List_UpgradeDrivetrainDifferential", {"CenterLimitedSlipTorqueAccel"}, 0.0);
  if (out.drivetrain_layout == 2 && synthetic_drivetrain_target_db == 3) {
    out.awd_rear_torque_split = 0.65;
    out.diff_front_accel_lock = std::max(out.diff_front_accel_lock, 450.0);
    out.diff_center_lock = std::max(out.diff_center_lock, 850.0);
    out.values["List_UpgradeDrivetrainDifferential.RearToqueSplit"] = out.awd_rear_torque_split;
  }
  const int32_t diff_lvl = effective_category_level(fitted, UpgradeCategory::kDifferential);
  if (diff_lvl > 0 && !r_diff.satisfied_upgrade) {
    const double lock_scale = (diff_lvl == 1) ? 1.35 : (diff_lvl == 2 ? 1.75 : 2.25);
    if (out.drivetrain_layout == 0 || out.drivetrain_layout == 2) {
      out.diff_front_accel_lock = std::max(450.0, out.diff_front_accel_lock) * lock_scale;
      out.diff_front_decel_lock = std::max(250.0, out.diff_front_decel_lock) * lock_scale;
    }
    if (out.drivetrain_layout == 1 || out.drivetrain_layout == 2) {
      out.diff_rear_accel_lock = std::max(650.0, out.diff_rear_accel_lock) * lock_scale;
      out.diff_rear_decel_lock = std::max(350.0, out.diff_rear_decel_lock) * lock_scale;
    }
    if (out.drivetrain_layout == 2) {
      out.diff_center_lock = std::max(800.0, out.diff_center_lock) * lock_scale;
    }
    out.values["List_UpgradeDrivetrainDifferential.Level"] = static_cast<double>(diff_lvl);
    out.values["List_UpgradeDrivetrainDifferential.FrontLimitedSlipTorqueAccel"] = out.diff_front_accel_lock;
    out.values["List_UpgradeDrivetrainDifferential.FrontLimitedSlipTorqueDecel"] = out.diff_front_decel_lock;
    out.values["List_UpgradeDrivetrainDifferential.RearLimitedSlipTorqueAccel"] = out.diff_rear_accel_lock;
    out.values["List_UpgradeDrivetrainDifferential.RearLimitedSlipTorqueDecel"] = out.diff_rear_decel_lock;
    out.values["List_UpgradeDrivetrainDifferential.CenterLimitedSlipTorqueAccel"] = out.diff_center_lock;
  }

  // F. Tyre Grip & Off-Road Grip
  double base_grip = 1.0;
  const double lat_g = getv("Data_Car", {"SimLatGees120MPH"}, 0.0);
  if (std::isfinite(lat_g) && lat_g > 0.40 && lat_g < 3.0) {
    base_grip = std::clamp(0.94 + (lat_g - 0.75) * 0.40, 0.94, 1.28);
  } else if (out.stock_pi > 0) {
    const double t = std::clamp((static_cast<double>(out.stock_pi) - 200.0) / 799.0, 0.0, 1.0);
    base_grip = std::clamp(0.94 + t * 0.34, 0.94, 1.28);
  }

  // If DB tire compound & friction scales are loaded, scale grip accurately against stock compound.
  auto compound_grip_factor = [&](const std::map<std::string, double>& vals) -> double {
    const double f0 = get_val_ci(vals, "LatMultiCurve", {"FrictionScale0"}, 1.0);
    const double f1 = get_val_ci(vals, "LatMultiCurve", {"FrictionScale1"}, 1.0);
    const double c_lat = get_val_ci(vals, "List_TireCompound", {"TorqueFreeLatFrictionScale"}, 1.0);
    const double mod_c = get_val_ci(vals, "List_TireCompound", {"TireMod_FrictionScale"}, 1.0);
    const double mod_u = get_val_ci(vals, "List_UpgradeTireCompound", {"TireMod_FrictionScale"}, 1.0);
    return std::max(0.4, 0.5 * (f0 + f1) * c_lat * mod_c * mod_u);
  };

  const double this_cf = compound_grip_factor(out.values);
  double grip_mult = 1.0;
  if (stock_ref) {
    const double stock_cf = compound_grip_factor(stock_ref->values);
    if (stock_cf > 0.1 && std::fabs(this_cf - stock_cf) > 1e-4) {
      grip_mult *= (this_cf / stock_cf);
    }
    // Width bonus when front/rear tire width increased.
    const double stock_w = 0.5 * (stock_ref->front_tire_width_mm + stock_ref->rear_tire_width_mm);
    const double cur_w = 0.5 * (out.front_tire_width_mm + out.rear_tire_width_mm);
    if (stock_w > 100.0 && cur_w > stock_w + 1.0) {
      grip_mult *= (1.0 + std::clamp((cur_w - stock_w) / stock_w * 0.35, 0.0, 0.12));
    }
  }
  grip_mult *= out.chassis_stiffness_scale;

  const int32_t tire_lvl = effective_category_level(fitted, UpgradeCategory::kTires);
  if (tire_lvl > 0 && (!r_tires.satisfied_upgrade || std::fabs(grip_mult - out.chassis_stiffness_scale) < 1e-4)) {
    const auto spec = synthetic_tier_spec(UpgradeCategory::kTires, tire_lvl, out.stock_mass_kg);
    grip_mult *= spec.grip_scale;
    out.values["List_UpgradeTireCompound.Level"] = static_cast<double>(tire_lvl);
    out.values["List_UpgradeTireCompound.TireMod_FrictionScale"] = spec.grip_scale;
  }
  out.tire_grip_scale = std::clamp(base_grip * grip_mult, 0.75, 1.85);

  const double off_f = getv("Data_Car", {"OffRoadFrontWheelGripScale"}, 1.0);
  const double off_r = getv("Data_Car", {"OffRoadRearWheelGripScale"}, off_f);
  out.offroad_grip_scale = std::clamp(0.5 * (off_f + off_r) * (tire_lvl == 4 ? 1.25 : 1.0), 0.35, 1.75);
  out.offroad_power_scale = std::clamp(getv("Data_Car", {"OffRoadEnginePowerScale"}, 1.0), 0.35, 1.50);

  // G. Brakes
  out.brake_bias_front = std::clamp(getv("List_UpgradeBrakes", {"BrakeBiasSlider"}, 0.55), 0.25, 0.85);
  out.brake_torque_slider = std::clamp(getv("List_UpgradeBrakes", {"BrakeTorqueSlider"}, 0.50), 0.10, 1.50);
  out.brake_friction_scale = std::clamp(getv("List_UpgradeBrakes", {"GameFrictionScaleBraking"}, 1.0) *
                                            getv("List_TireCompound", {"TorqueFreeLongFrictionScaleBrake"}, 1.0),
                                        0.50, 2.50);
  const int32_t brake_lvl = effective_category_level(fitted, UpgradeCategory::kBrakes);
  if (brake_lvl > 0 && !r_brakes.satisfied_upgrade) {
    const auto spec = synthetic_tier_spec(UpgradeCategory::kBrakes, brake_lvl, out.stock_mass_kg);
    out.brake_friction_scale *= spec.brake_scale;
    out.brake_torque_slider = std::min(1.0, out.brake_torque_slider + 0.08 * static_cast<double>(brake_lvl));
    out.values["List_UpgradeBrakes.Level"] = static_cast<double>(brake_lvl);
    out.values["List_UpgradeBrakes.BrakeTorqueSlider"] = out.brake_torque_slider;
    out.values["List_UpgradeBrakes.GameFrictionScaleBraking"] = out.brake_friction_scale;
  } else if (r_brakes.found && r_brakes.loaded_level > 0 && stock_ref &&
             std::fabs(out.brake_friction_scale - stock_ref->brake_friction_scale) < 1e-4 &&
             std::fabs(out.brake_torque_slider - stock_ref->brake_torque_slider) < 1e-4) {
    // Minimal DB brake row without friction/slider columns: apply gentle tier scaling.
    const auto spec = synthetic_tier_spec(UpgradeCategory::kBrakes, r_brakes.loaded_level, out.stock_mass_kg);
    out.brake_friction_scale *= spec.brake_scale;
  }
  out.brake_torque_nm = out.curb_mass_kg * 2.2 * (0.65 + 0.70 * out.brake_torque_slider) * out.brake_friction_scale;

  // H. Aerodynamics
  const double raw_drag = getv("Data_Car", {"BodyAeroLongitudinalDrag"}, 0.0);
  if (raw_drag > 5.0) {
    const double drag_quad = raw_drag * kAeroKgfToQuad * getv("Data_Car", {"GameDragScale"}, 1.0);
    out.drag_cd = std::clamp(drag_quad / (0.5 * 1.225 * out.frontal_area_m2), 0.20, 0.85);
  } else if (raw_drag > 0.10 && raw_drag <= 1.5) {
    out.drag_cd = std::clamp(raw_drag, 0.20, 0.85);
  }

  double part_drag_scale = 1.0;
  for (const char* tbl : {"List_UpgradeCarBodyFrontBumper", "List_UpgradeCarBodyHood", "List_UpgradeCarBodyRearBumper",
                          "List_UpgradeCarBodySideSkirt", "List_UpgradeRearWing", "List_UpgradeTireCompound"}) {
    part_drag_scale *= getv(tbl, {"DragScale"}, 1.0);
  }
  out.drag_cd = std::clamp(out.drag_cd * part_drag_scale, 0.18, 0.95);

  const double base_df_f = std::max(0.0, getv("Data_Car", {"BodyAeroForwardDownforceFront"}, 0.0)) * kGravity;
  const double base_df_r = std::max(0.0, getv("Data_Car", {"BodyAeroForwardDownforceRear"}, 0.0)) * kGravity;

  auto eval_aero_part = [&](const std::string& grp, double& df_out, double& df_max_out, double& drag_add_cd) {
    if (!out.has_value(grp + ".Downforce0") && !out.has_value(grp + ".Downforce1")) {
      df_out = 0.0;
      df_max_out = 0.0;
      drag_add_cd = 0.0;
      return;
    }
    const double u = std::clamp(getv(grp, {"DefaultTuneSlider"}, 0.5), 0.0, 1.0);
    const double f0 = getv(grp, {"Downforce0"}, 0.0);
    const double f1 = getv(grp, {"Downforce1"}, f0);
    const double d0 = getv(grp, {"Drag0"}, 0.0);
    const double d1 = getv(grp, {"Drag1"}, d0);
    df_out = std::max(0.0, (f0 + (f1 - f0) * u) * kGravity);
    df_max_out = std::max(0.0, std::max(f0, f1) * kGravity);
    drag_add_cd = std::max(0.0, (d0 + (d1 - d0) * u) * kAeroKgfToQuad / (0.5 * 1.225 * out.frontal_area_m2));
  };

  double part_df_f = 0.0, part_df_f_max = 0.0, part_cd_f = 0.0;
  double part_df_r = 0.0, part_df_r_max = 0.0, part_cd_r = 0.0;
  eval_aero_part("FrontBumperAero", part_df_f, part_df_f_max, part_cd_f);
  eval_aero_part("RearWingAero", part_df_r, part_df_r_max, part_cd_r);

  const int32_t aero_lvl = effective_category_level(fitted, UpgradeCategory::kAero);
  if (aero_lvl > 0 && !r_aero_rear.satisfied_upgrade && !r_aero_front.satisfied_upgrade) {
    const auto spec = synthetic_tier_spec(UpgradeCategory::kAero, aero_lvl, out.stock_mass_kg);
    const double f_add = spec.downforce_delta_n * 0.38;
    const double r_add = spec.downforce_delta_n * 0.62;
    part_df_f += f_add;
    part_df_r += r_add;
    part_df_f_max = std::max(part_df_f_max, part_df_f * 1.35);
    part_df_r_max = std::max(part_df_r_max, part_df_r * 1.35);
    part_cd_f += 0.008 * static_cast<double>(aero_lvl);
    part_cd_r += 0.014 * static_cast<double>(aero_lvl);
    out.values["FrontBumperAero.Downforce0"] = (part_df_f * 0.65) / kGravity;
    out.values["FrontBumperAero.Downforce1"] = (part_df_f * 1.35) / kGravity;
    out.values["FrontBumperAero.Drag0"] = (0.005 * aero_lvl * 0.5 * 1.225 * out.frontal_area_m2) / kAeroKgfToQuad;
    out.values["FrontBumperAero.Drag1"] = (0.011 * aero_lvl * 0.5 * 1.225 * out.frontal_area_m2) / kAeroKgfToQuad;
    out.values["FrontBumperAero.DefaultTuneSlider"] = 0.5;
    out.values["RearWingAero.Downforce0"] = (part_df_r * 0.65) / kGravity;
    out.values["RearWingAero.Downforce1"] = (part_df_r * 1.35) / kGravity;
    out.values["RearWingAero.Drag0"] = (0.009 * aero_lvl * 0.5 * 1.225 * out.frontal_area_m2) / kAeroKgfToQuad;
    out.values["RearWingAero.Drag1"] = (0.019 * aero_lvl * 0.5 * 1.225 * out.frontal_area_m2) / kAeroKgfToQuad;
    out.values["RearWingAero.DefaultTuneSlider"] = 0.5;
  }

  out.front_downforce_n = base_df_f + part_df_f;
  out.rear_downforce_n = base_df_r + part_df_r;
  out.front_aero_adjustable_max_n = part_df_f_max;
  out.rear_aero_adjustable_max_n = part_df_r_max;
  out.drag_cd = std::clamp(out.drag_cd + part_cd_f + part_cd_r, 0.18, 1.10);

  // I. Performance Index & Class
  const double cur_score = compute_perf_score(out);
  if (stock_ref) {
    const double ref_score = compute_perf_score(*stock_ref);
    const int32_t anchor = (stock_ref->stock_pi > 0) ? stock_ref->stock_pi : stock_ref->performance_index;
    out.stock_pi = anchor;
    out.performance_index = std::clamp(anchor + static_cast<int32_t>(std::lround(cur_score - ref_score)), 100, 999);
    out.class_id = class_id_from_pi(out.performance_index);
  } else {
    if (out.stock_pi > 0) {
      out.performance_index = out.stock_pi;
    } else {
      out.performance_index = std::clamp(static_cast<int32_t>(std::lround(380.0 + cur_score)), 100, 999);
      out.stock_pi = out.performance_index;
    }
    if (out.class_id <= 0) out.class_id = class_id_from_pi(out.performance_index);
  }

  return true;
}

}  // namespace

bool ForzaSqliteCatalog::query_car_physics_rows(int64_t car_id, const CatalogFittedParts& fitted,
                                                CatalogCarPhysicsRows& out, std::string* error) const {
  out = CatalogCarPhysicsRows{};
  if (!state_->db) {
    if (error) *error = "catalog database not open";
    return false;
  }
  const SchemaView sv{state_->db, state_->table_exact, state_->cols_by_table_lower};
  if (fitted.is_stock()) {
    return load_physics_rows_core(sv, *this, car_id, fitted, nullptr, out, error);
  }
  CatalogCarPhysicsRows stock;
  const CatalogFittedParts empty_fit;
  if (!load_physics_rows_core(sv, *this, car_id, empty_fit, nullptr, stock, error)) {
    return false;
  }
  return load_physics_rows_core(sv, *this, car_id, fitted, &stock, out, error);
}

bool ForzaSqliteCatalog::query_car_physics_rows(std::string_view media_name, const CatalogFittedParts& fitted,
                                                CatalogCarPhysicsRows& out, std::string* error) const {
  const CatalogCar* car = find_car_by_media(media_name);
  if (!car) {
    if (error) *error = "unknown car media_name: " + std::string(media_name);
    return false;
  }
  return query_car_physics_rows(car->id, fitted, out, error);
}

bool ForzaSqliteCatalog::query_car_upgrades(int64_t car_id, CatalogCarUpgrades& out, std::string* error) const {
  out = CatalogCarUpgrades{};
  if (!state_->db) {
    if (error) *error = "catalog database not open";
    return false;
  }

  CatalogCarPhysicsRows stock;
  if (!query_car_physics_rows(car_id, CatalogFittedParts{}, stock, error)) {
    return false;
  }

  out.car_id = car_id;
  out.media_name = stock.media_name;
  out.stock_pi = stock.stock_pi;

  const SchemaView sv{state_->db, state_->table_exact, state_->cols_by_table_lower};
  const double stock_score = compute_perf_score(stock);

  auto estimate_pi_delta = [&](const CatalogUpgradeOption& opt) -> int32_t {
    if (opt.is_stock) return 0;
    CatalogCarPhysicsRows preview = stock;
    preview.curb_mass_kg = std::max(450.0, stock.curb_mass_kg + opt.mass_delta_kg);
    preview.peak_power_kw = stock.peak_power_kw * opt.power_scale;
    preview.peak_torque_nm = stock.peak_torque_nm * opt.torque_scale;
    preview.tire_grip_scale = stock.tire_grip_scale * opt.grip_scale;
    preview.brake_friction_scale = stock.brake_friction_scale * opt.brake_scale;
    preview.brake_torque_nm = stock.brake_torque_nm * opt.brake_scale;
    preview.front_downforce_n = stock.front_downforce_n + opt.downforce_delta_n * 0.38;
    preview.rear_downforce_n = stock.rear_downforce_n + opt.downforce_delta_n * 0.62;
    if (opt.drivetrain_override) preview.drivetrain_layout = *opt.drivetrain_override;
    if (opt.category == UpgradeCategory::kSuspension && opt.level >= 1 && opt.level <= 3) {
      const double mult = (opt.level == 1) ? 1.18 : (opt.level == 2 ? 1.38 : 1.65);
      const double drop = (opt.level == 1) ? 0.015 : (opt.level == 2 ? 0.028 : 0.042);
      preview.front_spring_rate_n_per_m *= mult;
      preview.rear_spring_rate_n_per_m *= mult;
      preview.cog_height_m = std::max(0.22, preview.cog_height_m - drop);
      preview.chassis_stiffness_scale *= (1.0 + 0.018 * static_cast<double>(opt.level));
    } else if (opt.category == UpgradeCategory::kAntiRollBars && opt.level >= 1) {
      const double mult = (opt.level == 1) ? 1.20 : (opt.level == 2 ? 1.42 : 1.70);
      preview.front_arb_stiffness *= mult;
      preview.rear_arb_stiffness *= mult;
    } else if (opt.category == UpgradeCategory::kTransmission && opt.level >= 1) {
      preview.gear_shift_time_s = (opt.level == 1) ? 0.13 : (opt.level == 2 ? 0.095 : 0.060);
    } else if (opt.category == UpgradeCategory::kClutch && opt.level >= 1) {
      preview.gear_shift_time_s =
          std::max(0.045, preview.gear_shift_time_s * (1.0 - 0.08 * static_cast<double>(opt.level)));
    } else if (opt.category == UpgradeCategory::kDifferential && opt.level >= 1) {
      preview.diff_rear_accel_lock = std::max(650.0, preview.diff_rear_accel_lock) * (1.0 + 0.4 * opt.level);
    }
    return static_cast<int32_t>(std::lround(compute_perf_score(preview) - stock_score));
  };

  auto append_synthetic_tiers = [&](UpgradeCategory cat) {
    for (int32_t lvl = 0; lvl <= 3; ++lvl) {
      CatalogUpgradeOption opt;
      opt.category = cat;
      opt.level = lvl;
      opt.part_id = make_synthetic_part_id(cat, lvl);
      opt.is_stock = (lvl == 0);
      opt.from_db = false;
      opt.label = (lvl == 0) ? (std::string("Stock ") + upgrade_category_name(cat))
                             : (std::string(tier_name(lvl)) + " " + upgrade_category_name(cat));
      const auto spec = synthetic_tier_spec(cat, lvl, stock.stock_mass_kg);
      opt.price_cr = spec.price_cr;
      opt.mass_delta_kg = spec.mass_delta_kg;
      opt.power_scale = spec.power_scale;
      opt.torque_scale = spec.torque_scale;
      opt.grip_scale = spec.grip_scale;
      opt.brake_scale = spec.brake_scale;
      opt.downforce_delta_n = spec.downforce_delta_n;
      opt.pi_delta = estimate_pi_delta(opt);
      out.options.push_back(std::move(opt));
    }
  };

  // Query standard upgrade category from DB table, falling back to deterministic 4-tier stock..race options if absent.
  auto enumerate_standard = [&](UpgradeCategory cat, std::initializer_list<std::string_view> table_aliases,
                                std::initializer_list<std::string_view> key_cols, int64_t key_val,
                                int64_t alt_key_val = -1) {
    const std::string tbl = sv.find_table(table_aliases);
    std::vector<CatalogUpgradeOption> found;
    if (!tbl.empty()) {
      const std::string kcol = sv.find_col(tbl, key_cols);
      const std::string id_col = sv.find_col(tbl, {"Id", "ID"});
      const std::string lvl_col = sv.find_col(tbl, {"Level", "UpgradeLevel"});
      const std::string stock_col = sv.find_col(tbl, {"IsStock"});
      const std::string price_col = sv.find_col(tbl, {"Price", "Cost"});
      const std::string name_col = sv.find_col(tbl, {"DisplayName", "Name"});
      const std::string mass_col = sv.find_col(tbl, {"Mass"});
      const std::string mdiff_col = sv.find_col(tbl, {"MassDiff"});
      const std::string ts_col = sv.find_col(tbl, {"TorqueScale"});
      const std::string maxs_col = sv.find_col(tbl, {"MaxScale", "RedlineRPMScale"});
      const std::string brk_col = sv.find_col(tbl, {"GameFrictionScaleBraking"});
      const std::string brk_sl_col = sv.find_col(tbl, {"BrakeTorqueSlider"});
      const std::string tc_col = sv.find_col(tbl, {"TireCompoundID", "TireCompoundId"});
      const std::string aero_col = sv.find_col(tbl, {"AeroPhysicsID"});
      const std::string rl_col = sv.find_col(tbl, {"RedlineRPM"});

      auto run_query = [&](int64_t kv) {
        if (kcol.empty() || id_col.empty()) return;
        std::string sql = "SELECT * FROM " + quote_id(tbl) + " WHERE " + quote_id(kcol) + " = ? ORDER BY " +
                          (!lvl_col.empty() ? (quote_id(lvl_col) + " ASC, ") : std::string{}) + quote_id(id_col) +
                          " ASC";
        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2(sv.db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) return;
        sqlite3_bind_int64(st, 1, kv);
        const int ncols = sqlite3_column_count(st);
        auto find_idx = [&](const std::string& exact) -> int {
          if (exact.empty()) return -1;
          const std::string low = shift::core::lower_ascii(exact);
          for (int c = 0; c < ncols; ++c) {
            const char* nm = sqlite3_column_name(st, c);
            if (nm && shift::core::lower_ascii(nm) == low) return c;
          }
          return -1;
        };
        const int i_id = find_idx(id_col);
        const int i_lvl = find_idx(lvl_col);
        const int i_stk = find_idx(stock_col);
        const int i_prc = find_idx(price_col);
        const int i_nam = find_idx(name_col);
        const int i_mas = find_idx(mass_col);
        const int i_mdf = find_idx(mdiff_col);
        const int i_ts = find_idx(ts_col);
        const int i_ms = find_idx(maxs_col);
        const int i_brk = find_idx(brk_col);
        const int i_bsl = find_idx(brk_sl_col);
        const int i_tc = find_idx(tc_col);
        const int i_aer = find_idx(aero_col);
        const int i_rl = find_idx(rl_col);

        const std::string aero_tbl = sv.find_table({"List_AeroPhysics"});
        const std::string tc_tbl = sv.find_table({"List_TireCompound"});

        while (sqlite3_step(st) == SQLITE_ROW) {
          CatalogUpgradeOption opt;
          opt.category = cat;
          opt.table_name = tbl;
          opt.from_db = true;
          opt.part_id = col_i64(st, i_id);
          opt.level = static_cast<int32_t>(col_i64(st, i_lvl, 0));
          opt.is_stock = (i_stk >= 0) ? (col_i64(st, i_stk, 0) != 0) : (opt.level == 0);
          opt.price_cr = static_cast<int32_t>(col_i64(st, i_prc, 0));
          opt.label = (i_nam >= 0) ? col_text(st, i_nam) : std::string{};
          if (opt.label.empty()) {
            opt.label = std::string(tier_name(opt.level)) + " " + upgrade_category_name(cat);
          }

          if (cat == UpgradeCategory::kWeightReduction && col_has_value(st, i_mas)) {
            const double row_m = col_f64(st, i_mas, stock.stock_mass_kg);
            opt.mass_delta_kg = (row_m >= 300.0) ? (row_m - stock.stock_mass_kg) : col_f64(st, i_mdf, 0.0);
          } else if (col_has_value(st, i_mdf)) {
            opt.mass_delta_kg = col_f64(st, i_mdf, 0.0);
          }

          if (col_has_value(st, i_ts)) {
            opt.torque_scale = std::max(0.5, col_f64(st, i_ts, 1.0));
            opt.power_scale = opt.torque_scale;
          } else if (col_has_value(st, i_ms)) {
            opt.torque_scale = std::max(0.5, col_f64(st, i_ms, 1.0));
            opt.power_scale = opt.torque_scale;
          }
          if (col_has_value(st, i_rl) && stock.redline_rpm > 1000.0) {
            const double rl = col_f64(st, i_rl, stock.redline_rpm);
            if (rl > 3000.0) opt.power_scale *= std::clamp(rl / stock.redline_rpm, 0.85, 1.35);
          }

          if (cat == UpgradeCategory::kBrakes && !opt.is_stock) {
            double bscale = 1.0;
            if (col_has_value(st, i_brk) && stock.brake_friction_scale > 0.1) {
              bscale *= col_f64(st, i_brk, 1.0) / stock.brake_friction_scale;
            }
            if (col_has_value(st, i_bsl)) {
              const double sl = col_f64(st, i_bsl, stock.brake_torque_slider);
              bscale *= (0.65 + 0.70 * sl) / std::max(0.2, 0.65 + 0.70 * stock.brake_torque_slider);
            }
            if (std::fabs(bscale - 1.0) < 1e-3 && opt.level > 0) {
              bscale = synthetic_tier_spec(UpgradeCategory::kBrakes, opt.level, stock.stock_mass_kg).brake_scale;
            }
            opt.brake_scale = bscale;
          }

          if (cat == UpgradeCategory::kTires && !opt.is_stock) {
            double gscale = 1.0;
            if (col_has_value(st, i_tc) && !tc_tbl.empty()) {
              std::map<std::string, double> tc_vals;
              if (sv.load_row_key(tc_tbl, {"TireCompoundID", "Id", "ID"}, col_i64(st, i_tc), "List_TireCompound",
                                  tc_vals)) {
                const double c_lat = get_val_ci(tc_vals, "List_TireCompound", {"TorqueFreeLatFrictionScale"}, 1.0) *
                                     get_val_ci(tc_vals, "List_TireCompound", {"TireMod_FrictionScale"}, 1.0);
                const double s_lat =
                    get_val_ci(stock.values, "List_TireCompound", {"TorqueFreeLatFrictionScale"}, 1.0) *
                    get_val_ci(stock.values, "List_TireCompound", {"TireMod_FrictionScale"}, 1.0);
                if (s_lat > 0.1 && std::fabs(c_lat - s_lat) > 1e-4) gscale = c_lat / s_lat;
              }
            }
            if (std::fabs(gscale - 1.0) < 1e-3 && opt.level > 0) {
              gscale = synthetic_tier_spec(UpgradeCategory::kTires, opt.level, stock.stock_mass_kg).grip_scale;
            }
            opt.grip_scale = gscale;
          }

          if (cat == UpgradeCategory::kAero && !opt.is_stock) {
            if (col_has_value(st, i_aer) && !aero_tbl.empty()) {
              const int64_t aid = col_i64(st, i_aer);
              if (aid > 0) {
                std::map<std::string, double> avals;
                if (sv.load_row_key(aero_tbl, {"AeroPhysicsID", "Id", "ID"}, aid, "Aero", avals)) {
                  const double f0 = get_val_ci(avals, "Aero", {"Downforce0"}, 0.0);
                  const double f1 = get_val_ci(avals, "Aero", {"Downforce1"}, f0);
                  const double u = std::clamp(get_val_ci(avals, "Aero", {"DefaultTuneSlider"}, 0.5), 0.0, 1.0);
                  opt.downforce_delta_n = std::max(0.0, (f0 + (f1 - f0) * u) * kGravity);
                }
              }
            }
            if (opt.downforce_delta_n <= 0.0 && opt.level > 0) {
              opt.downforce_delta_n =
                  synthetic_tier_spec(UpgradeCategory::kAero, opt.level, stock.stock_mass_kg).downforce_delta_n;
            }
          }

          opt.pi_delta = estimate_pi_delta(opt);
          found.push_back(std::move(opt));
        }
        sqlite3_finalize(st);
      };

      run_query(key_val);
      if (found.empty() && alt_key_val >= 0 && alt_key_val != key_val) {
        run_query(alt_key_val);
      }
    }

    if (found.size() >= 2) {
      for (auto& o : found) out.options.push_back(std::move(o));
    } else {
      append_synthetic_tiers(cat);
    }
  };

  // Enumerate all 14 standard upgrade categories.
  enumerate_standard(UpgradeCategory::kEngine, {"List_UpgradeEngineCamshaft", "List_UpgradeCamshaft"},
                     {"EngineID", "EngineId", "Ordinal", "CarID"}, stock.active_engine_id, car_id);
  enumerate_standard(UpgradeCategory::kExhaust, {"List_UpgradeEngineExhaust", "List_UpgradeExhaust"},
                     {"EngineID", "EngineId", "Ordinal", "CarID"}, stock.active_engine_id, car_id);
  enumerate_standard(UpgradeCategory::kIntake, {"List_UpgradeEngineIntake", "List_UpgradeIntake"},
                     {"EngineID", "EngineId", "Ordinal", "CarID"}, stock.active_engine_id, car_id);
  enumerate_standard(UpgradeCategory::kAspiration,
                     {"List_UpgradeAspiration", "List_UpgradeEngineIntercooler", "List_UpgradeIntercooler"},
                     {"EngineID", "EngineId", "Ordinal", "CarID"}, stock.active_engine_id, car_id);
  enumerate_standard(UpgradeCategory::kTurbo,
                     {"List_UpgradeEngineTurboTwin", "List_UpgradeEngineTurboSingle", "List_UpgradeTurboTwin",
                      "List_UpgradeTurboSingle"},
                     {"EngineID", "EngineId", "Ordinal", "CarID"}, stock.active_engine_id, car_id);
  enumerate_standard(UpgradeCategory::kBrakes, {"List_UpgradeBrakes"}, {"Ordinal", "CarID", "CarId"}, car_id);
  enumerate_standard(UpgradeCategory::kSuspension, {"List_UpgradeSpringDamper"}, {"Ordinal", "CarID", "CarId"}, car_id);
  enumerate_standard(UpgradeCategory::kAntiRollBars, {"List_UpgradeAntiSwayFront"}, {"Ordinal", "CarID", "CarId"},
                     car_id);
  enumerate_standard(UpgradeCategory::kWeightReduction, {"List_UpgradeCarBodyWeight", "List_UpgradeWeightReduction"},
                     {"CarBodyId", "CarBodyID", "Ordinal", "CarID", "CarId"}, stock.active_body_id, car_id);
  enumerate_standard(UpgradeCategory::kTires, {"List_UpgradeTireCompound"}, {"Ordinal", "CarID", "CarId"}, car_id);
  enumerate_standard(UpgradeCategory::kTransmission, {"List_UpgradeDrivetrainTransmission", "List_UpgradeTransmission"},
                     {"DrivetrainID", "DrivetrainId", "Ordinal", "CarID", "CarId"}, stock.active_drivetrain_id, car_id);
  enumerate_standard(UpgradeCategory::kDifferential, {"List_UpgradeDrivetrainDifferential", "List_UpgradeDifferential"},
                     {"DrivetrainID", "DrivetrainId", "Ordinal", "CarID", "CarId"}, stock.active_drivetrain_id, car_id);
  enumerate_standard(UpgradeCategory::kClutch, {"List_UpgradeDrivetrainClutch", "List_UpgradeClutch"},
                     {"DrivetrainID", "DrivetrainId", "Ordinal", "CarID", "CarId"}, stock.active_drivetrain_id, car_id);
  enumerate_standard(UpgradeCategory::kAero, {"List_UpgradeRearWing", "List_UpgradeAeroRear"},
                     {"Ordinal", "CarID", "CarId"}, car_id);

  // 15. Engine Swaps (List_UpgradeEngine + Data_Engine, with synthetic swap fallback)
  {
    std::vector<CatalogUpgradeOption> swaps;
    const std::string eng_upg_tbl = sv.find_table({"List_UpgradeEngine"});
    const std::string data_eng_tbl = sv.find_table({"Data_Engine"});
    if (!eng_upg_tbl.empty()) {
      const std::string ord_col = sv.find_col(eng_upg_tbl, {"Ordinal", "CarID", "CarId"});
      const std::string id_col = sv.find_col(eng_upg_tbl, {"Id", "ID"});
      const std::string eid_col = sv.find_col(eng_upg_tbl, {"EngineID", "EngineId"});
      const std::string stk_col = sv.find_col(eng_upg_tbl, {"IsStock"});
      const std::string prc_col = sv.find_col(eng_upg_tbl, {"Price", "Cost"});
      const std::string mdf_col = sv.find_col(eng_upg_tbl, {"MassDiff"});
      const std::string nam_col = sv.find_col(eng_upg_tbl, {"DisplayName", "Name"});
      if (!ord_col.empty() && !id_col.empty() && !eid_col.empty()) {
        const std::string sql = "SELECT * FROM " + quote_id(eng_upg_tbl) + " WHERE " + quote_id(ord_col) +
                                " = ? ORDER BY " + quote_id(id_col) + " ASC";
        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2(sv.db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
          sqlite3_bind_int64(st, 1, car_id);
          const int ncols = sqlite3_column_count(st);
          auto idx = [&](const std::string& exact) -> int {
            if (exact.empty()) return -1;
            const std::string low = shift::core::lower_ascii(exact);
            for (int c = 0; c < ncols; ++c) {
              const char* nm = sqlite3_column_name(st, c);
              if (nm && shift::core::lower_ascii(nm) == low) return c;
            }
            return -1;
          };
          const int i_id = idx(id_col);
          const int i_eid = idx(eid_col);
          const int i_stk = idx(stk_col);
          const int i_prc = idx(prc_col);
          const int i_mdf = idx(mdf_col);
          const int i_nam = idx(nam_col);
          int32_t swap_idx = 0;
          while (sqlite3_step(st) == SQLITE_ROW) {
            CatalogUpgradeOption opt;
            opt.category = UpgradeCategory::kEngineSwap;
            opt.table_name = eng_upg_tbl;
            opt.from_db = true;
            opt.part_id = col_i64(st, i_id);
            const int64_t eid = col_i64(st, i_eid);
            opt.swap_engine_id = eid;
            opt.is_stock = (i_stk >= 0) ? (col_i64(st, i_stk, 0) != 0) : (eid == stock.active_engine_id);
            opt.level = opt.is_stock ? 0 : (++swap_idx);
            opt.price_cr = static_cast<int32_t>(col_i64(st, i_prc, opt.is_stock ? 0 : 18000));
            opt.mass_delta_kg = col_f64(st, i_mdf, 0.0);
            opt.label = (i_nam >= 0) ? col_text(st, i_nam) : std::string{};
            if (opt.label.empty() && !data_eng_tbl.empty()) {
              std::map<std::string, double> ev;
              std::map<std::string, std::string> et;
              if (sv.load_row_key(data_eng_tbl, {"EngineID", "EngineId", "Id", "ID"}, eid, "Data_Engine", ev, nullptr,
                                  &et)) {
                if (auto it = et.find("DisplayName"); it != et.end() && !it->second.empty())
                  opt.label = it->second;
                else if (auto it2 = et.find("Name"); it2 != et.end() && !it2->second.empty())
                  opt.label = it2->second;
                const double ep = get_val_ci(ev, "Data_Engine", {"PeakPowerKW", "PeakPower", "SimPeakPower"}, 0.0);
                const double etq = get_val_ci(ev, "Data_Engine", {"PeakTorqueNM", "PeakTorque", "SimPeakTorque"}, 0.0);
                if (ep > 0.0 && stock.peak_power_kw > 1.0) {
                  const double ep_kw = (ep > 25000.0) ? (ep * 0.001) : (ep > 2000.0 ? ep * 0.1 : ep);
                  opt.power_scale = std::clamp(ep_kw / stock.peak_power_kw, 0.5, 4.0);
                }
                if (etq > 0.0 && stock.peak_torque_nm > 1.0) {
                  const double et_nm = (etq < 30.0) ? (etq * 100.0) : etq;
                  opt.torque_scale = std::clamp(et_nm / stock.peak_torque_nm, 0.5, 4.0);
                }
              }
            }
            if (opt.label.empty()) {
              opt.label = opt.is_stock ? "Stock Engine" : ("Engine Swap #" + std::to_string(eid));
            }
            if (!opt.is_stock && std::fabs(opt.power_scale - 1.0) < 1e-3) {
              // Evaluate exact swapped physics to compute true power/torque scale & PI delta.
              CatalogFittedParts fp;
              fp.engine_swap_id = opt.part_id;
              CatalogCarPhysicsRows swapped;
              if (query_car_physics_rows(car_id, fp, swapped)) {
                if (stock.peak_power_kw > 1.0) opt.power_scale = swapped.peak_power_kw / stock.peak_power_kw;
                if (stock.peak_torque_nm > 1.0) opt.torque_scale = swapped.peak_torque_nm / stock.peak_torque_nm;
                opt.pi_delta = swapped.performance_index - stock.performance_index;
              }
            } else {
              opt.pi_delta = estimate_pi_delta(opt);
            }
            swaps.push_back(std::move(opt));
          }
          sqlite3_finalize(st);
        }
      }
    }
    if (swaps.size() >= 2) {
      for (auto& o : swaps) out.options.push_back(std::move(o));
    } else {
      if (swaps.empty()) {
        CatalogUpgradeOption stk;
        stk.category = UpgradeCategory::kEngineSwap;
        stk.level = 0;
        stk.part_id = make_synthetic_part_id(UpgradeCategory::kEngineSwap, 0);
        stk.label = "Stock Engine";
        stk.swap_engine_id = stock.active_engine_id;
        stk.is_stock = true;
        out.options.push_back(std::move(stk));
      } else {
        out.options.push_back(std::move(swaps.front()));
      }
      for (const auto& sw : synthetic_engine_swaps()) {
        CatalogUpgradeOption opt;
        opt.category = UpgradeCategory::kEngineSwap;
        opt.level = sw.level;
        opt.part_id = make_synthetic_part_id(UpgradeCategory::kEngineSwap, sw.level);
        opt.label = sw.label;
        opt.price_cr = sw.price_cr;
        opt.mass_delta_kg = sw.mass_delta_kg;
        opt.power_scale = sw.power_scale;
        opt.torque_scale = sw.torque_scale;
        opt.swap_engine_id = opt.part_id;
        opt.pi_delta = estimate_pi_delta(opt);
        out.options.push_back(std::move(opt));
      }
    }
  }

  // 16. Drivetrain Swaps (List_UpgradeDrivetrain + Data_Drivetrain, with synthetic conversion fallback)
  {
    std::vector<CatalogUpgradeOption> swaps;
    const std::string dt_upg_tbl = sv.find_table({"List_UpgradeDrivetrain"});
    const std::string data_dt_tbl = sv.find_table({"Data_Drivetrain"});
    if (!dt_upg_tbl.empty()) {
      const std::string ord_col = sv.find_col(dt_upg_tbl, {"Ordinal", "CarID", "CarId"});
      const std::string id_col = sv.find_col(dt_upg_tbl, {"Id", "ID"});
      const std::string dtid_col = sv.find_col(dt_upg_tbl, {"DrivetrainID", "DrivetrainId"});
      const std::string stk_col = sv.find_col(dt_upg_tbl, {"IsStock"});
      const std::string prc_col = sv.find_col(dt_upg_tbl, {"Price", "Cost"});
      const std::string mdf_col = sv.find_col(dt_upg_tbl, {"MassDiff"});
      if (!ord_col.empty() && !id_col.empty() && !dtid_col.empty()) {
        const std::string sql = "SELECT * FROM " + quote_id(dt_upg_tbl) + " WHERE " + quote_id(ord_col) +
                                " = ? ORDER BY " + quote_id(id_col) + " ASC";
        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2(sv.db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
          sqlite3_bind_int64(st, 1, car_id);
          const int ncols = sqlite3_column_count(st);
          auto idx = [&](const std::string& exact) -> int {
            if (exact.empty()) return -1;
            const std::string low = shift::core::lower_ascii(exact);
            for (int c = 0; c < ncols; ++c) {
              const char* nm = sqlite3_column_name(st, c);
              if (nm && shift::core::lower_ascii(nm) == low) return c;
            }
            return -1;
          };
          const int i_id = idx(id_col);
          const int i_dtid = idx(dtid_col);
          const int i_stk = idx(stk_col);
          const int i_prc = idx(prc_col);
          const int i_mdf = idx(mdf_col);
          while (sqlite3_step(st) == SQLITE_ROW) {
            CatalogUpgradeOption opt;
            opt.category = UpgradeCategory::kDrivetrainSwap;
            opt.table_name = dt_upg_tbl;
            opt.from_db = true;
            opt.part_id = col_i64(st, i_id);
            const int64_t dtid = col_i64(st, i_dtid);
            opt.is_stock = (i_stk >= 0) ? (col_i64(st, i_stk, 0) != 0) : (dtid == stock.active_drivetrain_id);
            opt.price_cr = static_cast<int32_t>(col_i64(st, i_prc, opt.is_stock ? 0 : 12000));
            opt.mass_delta_kg = col_f64(st, i_mdf, 0.0);
            int32_t layout = stock.drivetrain_layout;
            if (!data_dt_tbl.empty()) {
              std::map<std::string, double> dtv;
              if (sv.load_row_key(data_dt_tbl, {"DrivetrainID", "DrivetrainId", "Id", "ID"}, dtid, "Data_Drivetrain",
                                  dtv)) {
                const int64_t db_t = static_cast<int64_t>(
                    std::llround(get_val_ci(dtv, "Data_Drivetrain", {"DrivetypeID", "DriveTypeID"}, 2.0)));
                layout = drivetype_db_to_layout(db_t);
              }
            }
            opt.drivetrain_override = layout;
            opt.level = opt.is_stock ? 0 : layout_to_drivetype_db(layout);
            const char* dt_name = (layout == 0) ? "FWD" : (layout == 2 ? "AWD" : "RWD");
            opt.label = opt.is_stock ? (std::string("Stock ") + dt_name) : (std::string(dt_name) + " Conversion");
            opt.pi_delta = estimate_pi_delta(opt);
            swaps.push_back(std::move(opt));
          }
          sqlite3_finalize(st);
        }
      }
    }
    if (swaps.size() >= 2) {
      for (auto& o : swaps) out.options.push_back(std::move(o));
    } else {
      if (swaps.empty()) {
        CatalogUpgradeOption stk;
        stk.category = UpgradeCategory::kDrivetrainSwap;
        stk.level = 0;
        stk.part_id = make_synthetic_part_id(UpgradeCategory::kDrivetrainSwap, 0);
        stk.drivetrain_override = stock.drivetrain_layout;
        const char* dt_name = (stock.drivetrain_layout == 0) ? "FWD" : (stock.drivetrain_layout == 2 ? "AWD" : "RWD");
        stk.label = std::string("Stock ") + dt_name;
        stk.is_stock = true;
        out.options.push_back(std::move(stk));
      } else {
        out.options.push_back(std::move(swaps.front()));
      }
      if (stock.drivetrain_layout != 2) {
        CatalogUpgradeOption awd;
        awd.category = UpgradeCategory::kDrivetrainSwap;
        awd.level = static_cast<int32_t>(DrivetrainSwapKind::kAWD);
        awd.part_id = make_synthetic_part_id(UpgradeCategory::kDrivetrainSwap, awd.level);
        awd.label = "AWD Conversion";
        awd.price_cr = 12000;
        awd.mass_delta_kg = 45.0;
        awd.drivetrain_override = 2;
        awd.pi_delta = estimate_pi_delta(awd);
        out.options.push_back(std::move(awd));
      }
      if (stock.drivetrain_layout != 1) {
        CatalogUpgradeOption rwd;
        rwd.category = UpgradeCategory::kDrivetrainSwap;
        rwd.level = static_cast<int32_t>(DrivetrainSwapKind::kRWD);
        rwd.part_id = make_synthetic_part_id(UpgradeCategory::kDrivetrainSwap, rwd.level);
        rwd.label = "RWD Conversion";
        rwd.price_cr = 9500;
        rwd.mass_delta_kg = (stock.drivetrain_layout == 2) ? -45.0 : 12.0;
        rwd.drivetrain_override = 1;
        rwd.pi_delta = estimate_pi_delta(rwd);
        out.options.push_back(std::move(rwd));
      }
    }
  }

  // 17. Aspiration Swaps (Forced induction conversion tables + synthetic Twin Turbo / Supercharger fallback)
  {
    std::vector<CatalogUpgradeOption> swaps;
    {
      CatalogUpgradeOption stk;
      stk.category = UpgradeCategory::kAspirationSwap;
      stk.level = 0;
      stk.part_id = make_synthetic_part_id(UpgradeCategory::kAspirationSwap, 0);
      stk.label = "Stock Aspiration";
      stk.aspiration_override = stock.aspiration_type_id;
      stk.is_stock = true;
      swaps.push_back(std::move(stk));
    }

    struct FiChoice {
      const char* group;
      const char* alias;
      AspirationSwapKind kind;
      const char* label;
      int32_t default_price;
      double default_mass;
      double default_scale;
    };
    static constexpr FiChoice kChoices[] = {
        {"List_UpgradeEngineTurboSingle", "List_UpgradeTurboSingle", AspirationSwapKind::kSingleTurbo,
         "Single Turbo Conversion", 9500, 14.0, 1.24},
        {"List_UpgradeEngineTurboTwin", "List_UpgradeTurboTwin", AspirationSwapKind::kTwinTurbo,
         "Twin Turbo Conversion", 14500, 22.0, 1.34},
        {"List_UpgradeEngineCSC", "List_UpgradeSuperchargerCSC", AspirationSwapKind::kSuperchargerCSC,
         "Centrifugal Supercharger Conversion", 11000, 18.0, 1.30},
        {"List_UpgradeEngineDSC", "List_UpgradeSuperchargerDSC", AspirationSwapKind::kSuperchargerDSC,
         "Positive-Displacement Supercharger Conversion", 12500, 26.0, 1.26},
    };

    bool found_any_db_fi = false;
    for (const auto& ch : kChoices) {
      if (static_cast<int32_t>(ch.kind) == stock.aspiration_type_id) continue;
      const std::string tbl = sv.find_table({ch.group, ch.alias});
      if (tbl.empty()) continue;
      const std::string kcol = sv.find_col(tbl, {"EngineID", "EngineId", "Ordinal", "CarID"});
      const std::string id_col = sv.find_col(tbl, {"Id", "ID"});
      if (kcol.empty() || id_col.empty()) continue;
      const std::string sql = "SELECT * FROM " + quote_id(tbl) + " WHERE " + quote_id(kcol) + " = ? ORDER BY " +
                              quote_id(id_col) + " ASC LIMIT 1";
      std::map<std::string, double> fv;
      if (sv.load_row_by_sql(sql, {stock.active_engine_id}, tbl, ch.group, fv)) {
        found_any_db_fi = true;
        CatalogUpgradeOption opt;
        opt.category = UpgradeCategory::kAspirationSwap;
        opt.table_name = tbl;
        opt.from_db = true;
        opt.level = static_cast<int32_t>(ch.kind);
        opt.part_id = static_cast<int64_t>(std::llround(get_val_ci(fv, ch.group, {"Id", "ID"}, 0.0)));
        opt.label = ch.label;
        opt.price_cr = static_cast<int32_t>(
            std::llround(get_val_ci(fv, ch.group, {"Price", "Cost"}, static_cast<double>(ch.default_price))));
        opt.mass_delta_kg = get_val_ci(fv, ch.group, {"MassDiff"}, ch.default_mass);
        const double sc = get_val_ci(fv, ch.group, {"MaxScale", "RedlineRPMScale"}, ch.default_scale);
        opt.power_scale = std::max(1.0, sc);
        opt.torque_scale = std::max(1.0, sc);
        opt.aspiration_override = static_cast<int32_t>(ch.kind);
        opt.pi_delta = estimate_pi_delta(opt);
        swaps.push_back(std::move(opt));
      }
    }

    if (!found_any_db_fi) {
      for (const auto& ch : kChoices) {
        if (static_cast<int32_t>(ch.kind) == stock.aspiration_type_id) continue;
        CatalogUpgradeOption opt;
        opt.category = UpgradeCategory::kAspirationSwap;
        opt.level = static_cast<int32_t>(ch.kind);
        opt.part_id = make_synthetic_part_id(UpgradeCategory::kAspirationSwap, opt.level);
        opt.label = ch.label;
        opt.price_cr = ch.default_price;
        opt.mass_delta_kg = ch.default_mass;
        opt.power_scale = ch.default_scale;
        opt.torque_scale = ch.default_scale;
        opt.aspiration_override = opt.level;
        opt.pi_delta = estimate_pi_delta(opt);
        swaps.push_back(std::move(opt));
      }
    }
    for (auto& o : swaps) out.options.push_back(std::move(o));
  }

  return true;
}

bool ForzaSqliteCatalog::query_car_upgrades(std::string_view media_name, CatalogCarUpgrades& out,
                                            std::string* error) const {
  const CatalogCar* car = find_car_by_media(media_name);
  if (!car) {
    if (error) *error = "unknown car media_name: " + std::string(media_name);
    return false;
  }
  return query_car_upgrades(car->id, out, error);
}

}  // namespace shift::catalog
