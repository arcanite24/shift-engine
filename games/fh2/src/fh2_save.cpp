#include "games/fh2/fh2_save.h"
#include <sqlite3.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include "drive/save.h"
#include "freeroam/road_discovery.h"
#include "profile/profile.h"
#include "shift/core/string_utils.h"
namespace shift::games::fh2 {
namespace fs = std::filesystem;
namespace {
using shift::core::lower_ascii;
std::string quote_id(std::string_view id) {
  std::string out = "\"";
  for (char c : id) {
    if (c == '"') {
      out += "\"\"";
    } else {
      out.push_back(c);
    }
  }
  out.push_back('"');
  return out;
}
[[maybe_unused]] std::string col_text(sqlite3_stmt* st, int idx) {
  if (idx < 0 || sqlite3_column_type(st, idx) == SQLITE_NULL) return {};
  const unsigned char* t = sqlite3_column_text(st, idx);
  return t ? reinterpret_cast<const char*>(t) : std::string{};
}
int64_t col_i64(sqlite3_stmt* st, int idx, int64_t fallback = 0) {
  if (idx < 0 || sqlite3_column_type(st, idx) == SQLITE_NULL) return fallback;
  return sqlite3_column_int64(st, idx);
}
double col_f64(sqlite3_stmt* st, int idx, double fallback = 0.0) {
  if (idx < 0 || sqlite3_column_type(st, idx) == SQLITE_NULL) return fallback;
  return sqlite3_column_double(st, idx);
}
std::string encode_token(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      out.push_back('_');
    } else {
      out.push_back(c);
    }
  }
  return out.empty() ? std::string("_") : out;
}
struct SqliteGuard {
  sqlite3* db = nullptr;
  ~SqliteGuard() {
    if (db) sqlite3_close(db);
  }
};
struct StmtGuard {
  sqlite3_stmt* st = nullptr;
  ~StmtGuard() {
    if (st) sqlite3_finalize(st);
  }
};
std::vector<std::string> list_cols(sqlite3* db, std::string_view table) {
  std::vector<std::string> out;
  StmtGuard sg;
  const std::string sql = "PRAGMA table_info(" + quote_id(table) + ")";
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) return out;
  while (sqlite3_step(sg.st) == SQLITE_ROW) {
    const unsigned char* t = sqlite3_column_text(sg.st, 1);
    if (t) out.emplace_back(reinterpret_cast<const char*>(t));
  }
  return out;
}

int find_col_index(const std::vector<std::string>& cols, std::initializer_list<std::string_view> names) {
  for (std::string_view cand : names) {
    const std::string low = lower_ascii(cand);
    for (size_t i = 0; i < cols.size(); ++i) {
      if (lower_ascii(cols[i]) == low) return static_cast<int>(i);
    }
  }
  return -1;
}

std::string select_all_sql(std::string_view table, const std::vector<std::string>& cols) {
  if (cols.empty()) return {};
  std::string sql = "SELECT ";
  for (size_t i = 0; i < cols.size(); ++i) {
    if (i > 0) sql += ", ";
    sql += quote_id(cols[i]);
  }
  sql += " FROM " + quote_id(table);
  return sql;
}

void parse_save_field(std::istringstream& ls, const std::string& key, Fh2SaveState& out) {
  if (key == "car") {
    ls >> out.active_car_media;
  } else if (key == "position") {
    ls >> out.position[0] >> out.position[1] >> out.position[2];
  } else if (key == "heading") {
    ls >> out.heading_rad;
  } else if (key == "tod_hour") {
    ls >> out.tod_hour;
  } else if (key == "distance") {
    ls >> out.total_distance_m;
  } else if (key == "credits") {
    ls >> out.credits;
  } else if (key == "driver_xp") {
    ls >> out.driver_xp;
  } else if (key == "driver_level") {
    ls >> out.driver_level;
  } else if (key == "wristband") {
    ls >> out.wristband_tier;
  } else if (key == "skill_points") {
    ls >> out.skill_points >> out.skill_point_progress;
  } else if (key == "perks_mask") {
    ls >> out.perks_mask;
  } else if (key == "wheelspins") {
    ls >> out.pending_wheelspins >> out.wheelspin_rng_state >> out.wheelspins_spun;
  } else if (key == "road_trip") {
    int act = 0, arr = 0, fu = 0, fw = 0;
    ls >> act >> out.road_trip.active_hub_index >> arr >> out.road_trip.road_trips_completed >> fu >> fw >>
        out.road_trip.championships_required_for_finale;
    out.road_trip.active = (act != 0);
    out.road_trip.convoy_arrived = (arr != 0);
    out.road_trip.finale_unlocked = (fu != 0);
    out.road_trip.finale_won = (fw != 0);
  } else if (key == "hub") {
    Fh2HubProgress hp;
    int unl = 0, vis = 0;
    if (ls >> hp.hub_id >> hp.key >> unl >> vis >> hp.championships_completed >> hp.championships_won) {
      hp.unlocked = (unl != 0);
      hp.visited = (vis != 0);
      out.hubs.push_back(std::move(hp));
    }
  } else if (key == "championships_done") {
    int64_t id = 0;
    while (ls >> id) out.completed_championships.insert(id);
  } else if (key == "championships_won") {
    int64_t id = 0;
    while (ls >> id) out.won_championships.insert(id);
  } else if (key == "bucket_lists") {
    int id = 0;
    while (ls >> id) out.completed_bucket_lists.insert(id);
  } else if (key == "car_challenges") {
    int64_t car_id = 0;
    if (ls >> car_id) {
      uint32_t h = 0;
      while (ls >> h) out.completed_car_challenges[car_id].insert(h);
    }
  } else if (key == "sponsor") {
    int64_t deal_id = 0;
    int count = 0, claimed = 0;
    if (ls >> deal_id >> count >> claimed) {
      out.sponsor_progress[deal_id] = count;
      if (claimed != 0) out.sponsor_claimed.insert(deal_id);
    }
  } else if (key == "bonus_boards") {
    size_t count = 0;
    std::string hex;
    if (ls >> count >> hex) {
      (void)Fh2CollectiblesSystem::decode_boards_hex(hex, count, out.bonus_boards_smashed);
    }
  } else if (key == "barn") {
    Fh2BarnRuntime br;
    int st = 0;
    if (ls >> br.id >> st >> br.found_at_distance_m >> br.restore_progress_m) {
      br.state = static_cast<Fh2BarnState>(std::clamp(st, 0, static_cast<int>(Fh2BarnState::kCollected)));
      out.barns.push_back(br);
    }
  } else if (key == "speed_trap") {
    std::string id;
    double mph = 0.0;
    if (ls >> id >> mph) out.speed_traps.emplace_back(std::move(id), mph);
  } else if (key == "speed_zone") {
    std::string id;
    double mph = 0.0;
    if (ls >> id >> mph) out.speed_zones.emplace_back(std::move(id), mph);
  } else if (key == "road_discovery") {
    uint32_t nodes = 0;
    std::string hex;
    if (ls >> nodes >> hex) {
      out.road_discovery_nodes = nodes;
      (void)freeroam::RoadDiscovery::decode_hex(hex, out.road_discovery_words);
    }
  } else if (key == "car_tune") {
    int64_t gid = 0;
    std::string compact;
    if (ls >> gid >> compact) {
      for (char& c : compact) {
        if (c == ';') c = '\n';
      }
      drive::MotorsportTuning tune{};
      if (drive::parse_tuning(compact, tune)) {
        out.car_tunes[gid] = tune;
      }
    }
  }
}

}  // namespace

profile::profiles::TitleSavePaths resolve_fh2_save_paths(const fs::path& state_root) {
  return profile::profiles::resolve_title_save_paths(state_root, "fh2", false);
}

std::string serialize_fh2_save(const Fh2SaveState& s) {
  std::ostringstream os;
  os << std::setprecision(10);
  os << "shift-fh2-save " << Fh2SaveState::kVersion << "\n";
  os << "car " << encode_token(s.active_car_media) << "\n";
  os << "arrived_at_festival " << s.arrived_at_festival << "\n";
  os << "opening_completed " << s.opening_completed << "\n";
  os << "flow_stage " << static_cast<unsigned>(s.flow_stage) << "\n";
  os << "selected_starter_index " << s.selected_starter_index << "\n";
  os << "active_hub " << std::quoted(s.active_hub) << "\n";
  os << "active_paint_rgb " << s.active_paint_rgb[0] << " " << s.active_paint_rgb[1] << " " << s.active_paint_rgb[2]
     << "\n";
  if (s.tod_hour >= 0.0f) os << "tod_hour " << s.tod_hour << "\n";
  os << "position " << s.position[0] << " " << s.position[1] << " " << s.position[2] << "\n";
  os << "heading " << s.heading_rad << "\n";
  os << "distance " << s.total_distance_m << "\n";
  os << "credits " << s.credits << "\n";
  os << "driver_xp " << s.driver_xp << "\n";
  os << "driver_level " << s.driver_level << "\n";
  os << "wristband " << s.wristband_tier << "\n";
  os << "skill_points " << s.skill_points << " " << s.skill_point_progress << "\n";
  os << "perks_mask " << s.perks_mask << "\n";
  os << "wheelspins " << s.pending_wheelspins << " " << s.wheelspin_rng_state << " " << s.wheelspins_spun << "\n";
  os << "road_trip " << (s.road_trip.active ? 1 : 0) << " " << s.road_trip.active_hub_index << " "
     << (s.road_trip.convoy_arrived ? 1 : 0) << " " << s.road_trip.road_trips_completed << " "
     << (s.road_trip.finale_unlocked ? 1 : 0) << " " << (s.road_trip.finale_won ? 1 : 0) << " "
     << s.road_trip.championships_required_for_finale << "\n";
  for (const auto& h : s.hubs) {
    os << "hub " << h.hub_id << " " << encode_token(h.key) << " " << (h.unlocked ? 1 : 0) << " " << (h.visited ? 1 : 0)
       << " " << h.championships_completed << " " << h.championships_won << "\n";
  }
  if (!s.completed_championships.empty()) {
    os << "championships_done";
    for (int64_t id : s.completed_championships) os << " " << id;
    os << "\n";
  }
  if (!s.won_championships.empty()) {
    os << "championships_won";
    for (int64_t id : s.won_championships) os << " " << id;
    os << "\n";
  }
  if (!s.completed_bucket_lists.empty()) {
    os << "bucket_lists";
    for (int id : s.completed_bucket_lists) os << " " << id;
    os << "\n";
  }
  for (const auto& [car_id, hashes] : s.completed_car_challenges) {
    if (hashes.empty()) continue;
    os << "car_challenges " << car_id;
    for (uint32_t h : hashes) os << " " << h;
    os << "\n";
  }
  for (const auto& [deal_id, count] : s.sponsor_progress) {
    os << "sponsor " << deal_id << " " << count << " " << (s.sponsor_claimed.count(deal_id) > 0 ? 1 : 0) << "\n";
  }
  if (!s.bonus_boards_smashed.empty()) {
    os << "bonus_boards " << s.bonus_boards_smashed.size() << " "
       << Fh2CollectiblesSystem::encode_boards_hex(s.bonus_boards_smashed) << "\n";
  }
  for (const auto& b : s.barns) {
    os << "barn " << b.id << " " << static_cast<int>(b.state) << " " << b.found_at_distance_m << " "
       << b.restore_progress_m << "\n";
  }
  for (const auto& [id, mph] : s.speed_traps) {
    os << "speed_trap " << encode_token(id) << " " << mph << "\n";
  }
  for (const auto& [id, mph] : s.speed_zones) {
    os << "speed_zone " << encode_token(id) << " " << mph << "\n";
  }
  if (s.road_discovery_nodes > 0 && !s.road_discovery_words.empty()) {
    os << "road_discovery " << s.road_discovery_nodes << " "
       << freeroam::RoadDiscovery::encode_hex(s.road_discovery_words) << "\n";
  }
  for (const auto& [gid, tune] : s.car_tunes) {
    std::string raw = drive::serialize_tuning(tune);
    std::string compact;
    compact.reserve(raw.size());
    for (char c : raw) {
      if (c == '\r') continue;
      if (c == '\n') {
        if (!compact.empty() && compact.back() != ';') compact.push_back(';');
      } else {
        compact.push_back(c);
      }
    }
    os << "car_tune " << gid << " " << compact << "\n";
  }
  return os.str();
}

bool parse_fh2_save(std::string_view text, Fh2SaveState& out, std::string* error) {
  out = Fh2SaveState{};
  std::istringstream is{std::string(text)};
  std::string line;
  if (!std::getline(is, line)) {
    if (error) *error = "empty FH2 save file";
    return false;
  }
  {
    std::istringstream hs(line);
    std::string magic;
    int version = 0;
    if (!(hs >> magic >> version) || magic != "shift-fh2-save") {
      if (error) *error = "bad FH2 save header";
      return false;
    }
    if (version > Fh2SaveState::kVersion || version < 1) {
      if (error) *error = "unsupported FH2 save version " + std::to_string(version);
      return false;
    }
  }
  bool has_opening_completed = false;
  while (std::getline(is, line)) {
    if (line.empty()) continue;
    std::istringstream ls(line);
    std::string key;
    if (!(ls >> key)) continue;
    if (key == "arrived_at_festival") {
      ls >> out.arrived_at_festival;
    } else if (key == "opening_completed") {
      has_opening_completed = true;
      ls >> out.opening_completed;
    } else if (key == "flow_stage") {
      unsigned stage = 0;
      ls >> stage;
      if (stage > 255u) ls.setstate(std::ios::failbit);
      out.flow_stage = static_cast<uint8_t>(stage);
    } else if (key == "selected_starter_index") {
      ls >> out.selected_starter_index;
    } else if (key == "active_hub") {
      ls >> std::quoted(out.active_hub);
    } else if (key == "active_paint_rgb") {
      ls >> out.active_paint_rgb[0] >> out.active_paint_rgb[1] >> out.active_paint_rgb[2];
    } else {
      parse_save_field(ls, key, out);
      continue;
    }
    if (ls.fail()) {
      if (error) *error = "invalid FH2 save field: " + key;
      return false;
    }
  }
  if (!has_opening_completed) {
    out.opening_completed =
        out.driver_xp > 0 || (!out.active_car_media.empty() && out.active_car_media != "LAM_Huracan_15");
  }
  return true;
}

bool save_fh2_state(const fs::path& state_root, const Fh2SaveState& state, std::string* error) {
  const auto paths = resolve_fh2_save_paths(state_root);
  std::error_code ec;
  fs::create_directories(paths.default_save_dir, ec);
  if (ec) {
    if (error) *error = "create_directories failed: " + ec.message();
    return false;
  }
  const fs::path save_path = paths.default_save_dir / "fh2_save.txt";
  const fs::path garage_path = paths.default_save_dir / "garage.txt";
  if (!drive::atomic_write_file(save_path, serialize_fh2_save(state), error)) {
    return false;
  }
  if (!garage::write_garage(garage_path, state.garage, error)) {
    return false;
  }
  return true;
}

bool load_fh2_state(const fs::path& state_root, Fh2SaveState& out, std::string* error) {
  const auto paths = resolve_fh2_save_paths(state_root);
  const fs::path save_path = paths.default_save_dir / "fh2_save.txt";
  std::error_code ec;
  if (!fs::is_regular_file(save_path, ec)) {
    if (error) error->clear();
    return false;
  }
  std::ifstream f(save_path, std::ios::binary);
  if (!f) {
    if (error) *error = "failed to open " + save_path.string();
    return false;
  }
  const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (!parse_fh2_save(text, out, error)) return false;
  const fs::path garage_path = paths.default_save_dir / "garage.txt";
  if (fs::is_regular_file(garage_path, ec)) {
    std::string gerr;
    if (!garage::read_garage(garage_path, out.garage, &gerr) && !gerr.empty()) {
      if (error) *error = gerr;
      return false;
    }
  }
  return true;
}

int64_t fh2_discounted_upgrade_price(int64_t base_price, const Fh2PerksTree& perks) {
  return garage::discounted_price(base_price, perks.upgrade_discount_pct());
}

int64_t fh2_discounted_autoshow_price(int64_t base_price, const Fh2PerksTree& perks) {
  return garage::discounted_price(base_price, perks.autoshow_discount_pct());
}

garage::FitResult fh2_fit_upgrade_with_perks(garage::Garage& g, int64_t garage_id, const cars::PartRow& part,
                                             const char* column, const Fh2PerksTree& perks, int64_t& credits) {
  return garage::fit_part(g, garage_id, part, column, perks.upgrade_discount_pct(), credits);
}

bool LavenderShiftProfileImporter::can_import(const fs::path& export_dir) const {
  std::error_code ec;
  if (!fs::is_directory(export_dir, ec)) return false;
  return fs::is_regular_file(export_dir / "ForzaProfile.body", ec) ||
         fs::is_regular_file(export_dir / "PlayerDatabase.sqlite", ec);
}

bool LavenderShiftProfileImporter::import_to_fh2_state(const fs::path& export_dir, Fh2SaveState& out,
                                                       std::vector<std::string>* notes, std::string* error) const {
  if (!can_import(export_dir)) {
    if (error) *error = "FH2 export directory missing ForzaProfile.body and PlayerDatabase.sqlite";
    return false;
  }
  out = Fh2SaveState{};
  out.bonus_boards_smashed.assign(150u, 0u);
  std::error_code ec;
  // 1. Read-only parse of ForzaProfile.body (if present).
  const fs::path body_path = export_dir / "ForzaProfile.body";
  if (fs::is_regular_file(body_path, ec)) {
    std::ifstream bf(body_path, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(bf)), std::istreambuf_iterator<char>());
    profile::Body body;
    std::string berr;
    if (!bytes.empty() && profile::parse_body(bytes, body, &berr)) {
      if (const auto* f = profile::find(body.fields, "Main/Credits")) out.credits = f->value.as_int();
      if (const auto* f = profile::find(body.fields, "Main/XP")) {
        out.driver_xp = static_cast<int>(f->value.as_int());
      } else if (const auto* f2 = profile::find(body.fields, "Main/DriverXP")) {
        out.driver_xp = static_cast<int>(f2->value.as_int());
      }
      if (const auto* f = profile::find(body.fields, "Main/Level")) {
        out.driver_level = std::max(1, static_cast<int>(f->value.as_int()));
      } else if (const auto* f2 = profile::find(body.fields, "Main/DriverLevel")) {
        out.driver_level = std::max(1, static_cast<int>(f2->value.as_int()));
      }
      if (const auto* f = profile::find(body.fields, "Main/Wristband")) {
        out.wristband_tier = std::max(0, static_cast<int>(f->value.as_int()));
      } else if (const auto* f2 = profile::find(body.fields, "Main/WristbandLevel")) {
        out.wristband_tier = std::max(0, static_cast<int>(f2->value.as_int()));
      }
      if (const auto* f = profile::find(body.fields, "Main/SkillPoints")) {
        out.skill_points = std::max(0, static_cast<int>(f->value.as_int()));
      }
      if (const auto* f = profile::find(body.fields, "Main/PerksMask")) {
        out.perks_mask = static_cast<uint32_t>(f->value.as_int()) & ((1u << 25) - 1u);
      }
      if (const auto* f = profile::find(body.fields, "Main/Wheelspins")) {
        out.pending_wheelspins = std::max(0, static_cast<int>(f->value.as_int()));
      }
      if (const auto* f = profile::find(body.fields, "Main/TotalDistance")) {
        out.total_distance_m = std::max(0.0, f->value.as_double());
      }
      if (notes) notes->push_back("Imported ForzaProfile.body fields (read-only)");
    } else if (!berr.empty() && notes) {
      notes->push_back("Skipped ForzaProfile.body: " + berr);
    }
  }
  // 2. Read-only schema-adaptive import of PlayerDatabase.sqlite (if present).
  const fs::path db_path = export_dir / "PlayerDatabase.sqlite";
  if (fs::is_regular_file(db_path, ec)) {
    SqliteGuard sg;
    if (sqlite3_open_v2(db_path.string().c_str(), &sg.db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
      if (error) *error = "failed to open PlayerDatabase.sqlite read-only";
      return false;
    }
    std::unordered_map<std::string, std::string> tables;
    {
      StmtGuard st;
      if (sqlite3_prepare_v2(sg.db, "SELECT name FROM sqlite_master WHERE type='table'", -1, &st.st, nullptr) ==
          SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          const unsigned char* t = sqlite3_column_text(st.st, 0);
          if (t) {
            std::string name(reinterpret_cast<const char*>(t));
            tables[lower_ascii(name)] = name;
          }
        }
      }
    }
    auto find_any_table = [&](std::initializer_list<std::string_view> names) -> std::string {
      for (std::string_view n : names) {
        auto it = tables.find(lower_ascii(n));
        if (it != tables.end()) return it->second;
      }
      return {};
    };
    // Garage cars
    if (const std::string tbl = find_any_table({"Career_Garage", "Garage", "PlayerCars"}); !tbl.empty()) {
      const auto cols = list_cols(sg.db, tbl);
      const std::string sql = select_all_sql(tbl, cols);
      const int c_id = find_col_index(cols, {"Id", "GarageId"});
      const int c_car = find_col_index(cols, {"CarId", "Ordinal", "DataCarId"});
      const int c_pi = find_col_index(cols, {"PerformanceIndex", "PI"});
      const int c_cls = find_col_index(cols, {"ClassId", "CarClassId"});
      const int c_col = find_col_index(cols, {"ColorIndex", "ColourIndex", "Color"});
      const int c_prize = find_col_index(cols, {"IsPrize", "PrizeCar", "IsGift"});
      StmtGuard st;
      if (!sql.empty() && sqlite3_prepare_v2(sg.db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
        int64_t next_id = 1;
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          garage::Car car;
          car.id = col_i64(st.st, c_id, next_id);
          car.car_id = col_i64(st.st, c_car, 0);
          car.performance_index = col_f64(st.st, c_pi, 0.5);
          car.class_id = static_cast<int>(col_i64(st.st, c_cls, 3));
          car.colour = static_cast<int>(col_i64(st.st, c_col, 0));
          car.is_prize = (col_i64(st.st, c_prize, 0) != 0);
          if (car.car_id > 0) {
            out.garage.last_id = std::max(out.garage.last_id, car.id);
            if (out.garage.selected == 0) out.garage.selected = car.id;
            out.garage.cars.push_back(std::move(car));
            next_id = std::max(next_id, out.garage.last_id + 1);
          }
        }
        if (notes) notes->push_back("Imported " + std::to_string(out.garage.cars.size()) + " FH2 garage car(s)");
      }
    }
    // Perks
    if (const std::string tbl = find_any_table({"Career_Perks", "Perks", "PlayerPerks"}); !tbl.empty()) {
      const auto cols = list_cols(sg.db, tbl);
      const std::string sql = select_all_sql(tbl, cols);
      const int c_id = find_col_index(cols, {"PerkId", "Id"});
      const int c_unl = find_col_index(cols, {"Unlocked", "IsUnlocked", "Owned"});
      StmtGuard st;
      if (!sql.empty() && sqlite3_prepare_v2(sg.db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          const int pid = static_cast<int>(col_i64(st.st, c_id, -1));
          const bool unlocked = (c_unl < 0) || (col_i64(st.st, c_unl, 1) != 0);
          if (unlocked && pid >= 0 && pid < 25) {
            out.perks_mask |= (1u << static_cast<uint32_t>(pid));
          }
        }
      }
    }
    // Bonus boards
    if (const std::string tbl = find_any_table({"Career_BonusBoards", "BonusBoards", "Boards"}); !tbl.empty()) {
      const auto cols = list_cols(sg.db, tbl);
      const std::string sql = select_all_sql(tbl, cols);
      const int c_id = find_col_index(cols, {"BoardId", "Id"});
      const int c_sm = find_col_index(cols, {"Smashed", "Found", "Collected"});
      StmtGuard st;
      if (!sql.empty() && sqlite3_prepare_v2(sg.db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          const int bid = static_cast<int>(col_i64(st.st, c_id, -1));
          const bool smashed = (c_sm < 0) || (col_i64(st.st, c_sm, 1) != 0);
          if (smashed && bid >= 0 && static_cast<size_t>(bid) < out.bonus_boards_smashed.size()) {
            out.bonus_boards_smashed[static_cast<size_t>(bid)] = 1u;
          }
        }
      }
    }
    // Barn finds
    if (const std::string tbl = find_any_table({"Career_BarnFinds", "BarnFinds", "BarnfindState"}); !tbl.empty()) {
      const auto cols = list_cols(sg.db, tbl);
      const int c_id = find_col_index(cols, {"BarnId", "Id"}), c_st = find_col_index(cols, {"State", "Status"}),
                c_dist = find_col_index(cols, {"FoundAt", "RestoreProgress"});
      StmtGuard st;
      if (const std::string sql = select_all_sql(tbl, cols);
          !sql.empty() && sqlite3_prepare_v2(sg.db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          const int st_val = static_cast<int>(col_i64(st.st, c_st, 0));
          out.barns.push_back(
              {static_cast<int>(col_i64(st.st, c_id, 0)),
               static_cast<Fh2BarnState>(std::clamp(st_val, 0, static_cast<int>(Fh2BarnState::kCollected))),
               col_f64(st.st, c_dist, 0.0)});
        }
      }
    }
    // Championships & retail RoadTripEventProgress
    if (const std::string tbl =
            find_any_table({"RoadTripEventProgress", "Career_Championships", "Championships", "SeriesProgress"});
        !tbl.empty()) {
      const auto cols = list_cols(sg.db, tbl);
      const int c_id = find_col_index(cols, {"EventId", "ChampionshipId", "SeriesId", "Id"}),
                c_done = find_col_index(cols, {"Completed", "Finished"}),
                c_won = find_col_index(cols, {"Won", "BestPlace", "Place"});
      StmtGuard st;
      if (const std::string sql = select_all_sql(tbl, cols);
          !sql.empty() && sqlite3_prepare_v2(sg.db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          const int64_t cid = col_i64(st.st, c_id, 0);
          if (cid <= 0) continue;
          const int64_t place = (c_won >= 0) ? col_i64(st.st, c_won, 0) : 0;
          if ((c_done >= 0) ? (col_i64(st.st, c_done, 1) != 0) : (c_won < 0 || place > 0))
            out.completed_championships.insert(cid);
          if (place == 1) out.won_championships.insert(cid);
        }
      }
    }
  }
  return true;
}

profile::ProfileImportResult LavenderShiftProfileImporter::import_read_only(const fs::path& export_dir) const {
  profile::ProfileImportResult res{};
  res.source_game_id = "fh2";
  res.target_game_id = "fh2";
  Fh2SaveState fh2_state{};
  if (!import_to_fh2_state(export_dir, fh2_state, &res.notes, &res.error)) {
    res.ok = false;
    return res;
  }
  res.ok = true;
  res.save.car = fh2_state.active_car_media;
  res.save.credits = fh2_state.credits;
  res.save.driver_xp = fh2_state.driver_xp;
  res.save.level = fh2_state.driver_level;
  res.save.wristband_points = fh2_state.wristband_tier;
  res.save.total_distance = fh2_state.total_distance_m;
  res.save.owned_garage = !fh2_state.garage.cars.empty();
  for (const auto& c : fh2_state.garage.cars) {
    res.save.garage.push_back(static_cast<int>(c.car_id));
  }
  res.garage = std::move(fh2_state.garage);
  return res;
}

}  // namespace shift::games::fh2
