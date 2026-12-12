#include "games/fh2/fh2_profile_export.h"

#include <sqlite3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <unordered_set>

#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"

namespace shift::games::fh2 {
namespace {

namespace fs = std::filesystem;

struct SqlDbGuard {
  sqlite3* db = nullptr;
  ~SqlDbGuard() {
    if (db) sqlite3_close(db);
  }
};

struct SqlStmtGuard {
  sqlite3_stmt* st = nullptr;
  ~SqlStmtGuard() {
    if (st) sqlite3_finalize(st);
  }
};

int64_t body_int_or(const profile::Body& body, std::string_view path, int64_t fallback) {
  const profile::Field* f = profile::find(body.fields, path);
  return f ? f->value.as_int() : fallback;
}

double body_double_or(const profile::Body& body, std::string_view path, double fallback) {
  const profile::Field* f = profile::find(body.fields, path);
  return f ? f->value.as_double() : fallback;
}

bool table_exists(sqlite3* db, std::string_view name) {
  SqlStmtGuard st;
  if (sqlite3_prepare_v2(db, "SELECT 1 FROM sqlite_master WHERE type='table' AND lower(name)=lower(?) LIMIT 1", -1,
                         &st.st, nullptr) != SQLITE_OK) {
    return false;
  }
  sqlite3_bind_text(st.st, 1, name.data(), static_cast<int>(name.size()), SQLITE_TRANSIENT);
  return sqlite3_step(st.st) == SQLITE_ROW;
}

void read_fh2_sqlite_extras(sqlite3* db, Fh2RetailProfileMirror& out) {
  if (table_exists(db, "LastUsedGarageId")) {
    SqlStmtGuard st;
    if (sqlite3_prepare_v2(db, "SELECT LastUsedGarageId FROM LastUsedGarageId LIMIT 1", -1, &st.st, nullptr) ==
            SQLITE_OK &&
        sqlite3_step(st.st) == SQLITE_ROW) {
      out.last_used_garage_id = sqlite3_column_int64(st.st, 0);
      out.save.garage.selected = out.last_used_garage_id;
    }
  }
  if (table_exists(db, "PerkUnlock")) {
    SqlStmtGuard st;
    if (sqlite3_prepare_v2(db, "SELECT UnlockId FROM PerkUnlock ORDER BY UnlockId", -1, &st.st, nullptr) == SQLITE_OK) {
      out.unlocked_perks.clear();
      while (sqlite3_step(st.st) == SQLITE_ROW) {
        const int64_t pid = sqlite3_column_int64(st.st, 0);
        out.unlocked_perks.push_back(pid);
        if (pid >= 0 && pid < 25) {
          out.save.perks_mask |= (1u << static_cast<uint32_t>(pid));
        }
      }
    }
  }
  if (table_exists(db, "RoadTripDestinationVisits")) {
    SqlStmtGuard st;
    if (sqlite3_prepare_v2(
            db, "SELECT RoadTripLocationID, VisitCount FROM RoadTripDestinationVisits ORDER BY RoadTripLocationID", -1,
            &st.st, nullptr) == SQLITE_OK) {
      out.destination_visits.clear();
      while (sqlite3_step(st.st) == SQLITE_ROW) {
        out.destination_visits.push_back({sqlite3_column_int64(st.st, 0), sqlite3_column_int64(st.st, 1)});
      }
    }
  }
  if (table_exists(db, "RoadTripDestinationEventSetUnlocks")) {
    SqlStmtGuard st;
    if (sqlite3_prepare_v2(
            db, "SELECT DestinationEventSetId FROM RoadTripDestinationEventSetUnlocks ORDER BY DestinationEventSetId",
            -1, &st.st, nullptr) == SQLITE_OK) {
      out.destination_event_set_unlocks.clear();
      while (sqlite3_step(st.st) == SQLITE_ROW) {
        out.destination_event_set_unlocks.push_back(sqlite3_column_int64(st.st, 0));
      }
    }
  }
  if (table_exists(db, "RoadTripEventProgress")) {
    SqlStmtGuard st;
    if (sqlite3_prepare_v2(db,
                           "SELECT EventId, CarBucket, Place, RivalsBeaten, SponsorDealComplete, RewardCarAwarded "
                           "FROM RoadTripEventProgress ORDER BY EventId",
                           -1, &st.st, nullptr) == SQLITE_OK) {
      out.road_trip_events.clear();
      while (sqlite3_step(st.st) == SQLITE_ROW) {
        Fh2RoadTripEventRow row{};
        row.event_id = sqlite3_column_int64(st.st, 0);
        row.car_bucket = sqlite3_column_int64(st.st, 1);
        row.place = sqlite3_column_int64(st.st, 2);
        row.rivals_beaten = sqlite3_column_int64(st.st, 3);
        row.sponsor_complete = sqlite3_column_int64(st.st, 4);
        row.reward_awarded = sqlite3_column_int64(st.st, 5);
        out.road_trip_events.push_back(row);
      }
    }
  }
}

bool write_bytes_atomic(const fs::path& dst, const std::vector<uint8_t>& bytes, std::string* error) {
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

void sync_sqlite_tables(sqlite3* db, const Fh2RetailProfileMirror& mirror) {
  if (table_exists(db, "LastUsedGarageId") && mirror.last_used_garage_id > 0) {
    sqlite3_exec(db, "DELETE FROM LastUsedGarageId;", nullptr, nullptr, nullptr);
    SqlStmtGuard st;
    if (sqlite3_prepare_v2(db, "INSERT INTO LastUsedGarageId (LastUsedGarageId) VALUES (?);", -1, &st.st, nullptr) ==
        SQLITE_OK) {
      sqlite3_bind_int64(st.st, 1, mirror.last_used_garage_id);
      sqlite3_step(st.st);
    }
  }
  if (table_exists(db, "PerkUnlock") && !mirror.unlocked_perks.empty()) {
    std::unordered_set<int64_t> existing;
    {
      SqlStmtGuard st;
      if (sqlite3_prepare_v2(db, "SELECT UnlockId FROM PerkUnlock", -1, &st.st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          existing.insert(sqlite3_column_int64(st.st, 0));
        }
      }
    }
    for (int64_t pid : mirror.unlocked_perks) {
      if (existing.count(pid)) continue;
      SqlStmtGuard ins;
      if (sqlite3_prepare_v2(db, "INSERT INTO PerkUnlock (UnlockId) VALUES (?);", -1, &ins.st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(ins.st, 1, pid);
        sqlite3_step(ins.st);
      }
    }
  }
  if (table_exists(db, "Career_Garage") && !mirror.save.garage.cars.empty()) {
    std::unordered_set<int64_t> existing_ids;
    {
      SqlStmtGuard st;
      if (sqlite3_prepare_v2(db, "SELECT Id FROM Career_Garage", -1, &st.st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          existing_ids.insert(sqlite3_column_int64(st.st, 0));
        }
      }
    }
    for (const auto& car : mirror.save.garage.cars) {
      if (existing_ids.count(car.id)) continue;
      SqlStmtGuard ins;
      if (sqlite3_prepare_v2(db,
                             "INSERT INTO Career_Garage (Id, CarId, PerformanceIndex, ClassID) VALUES (?, ?, ?, ?);",
                             -1, &ins.st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(ins.st, 1, car.id);
        sqlite3_bind_int64(ins.st, 2, car.car_id);
        sqlite3_bind_double(ins.st, 3, car.performance_index);
        sqlite3_bind_int64(ins.st, 4, car.class_id);
        sqlite3_step(ins.st);
      }
    }
  }
  if (table_exists(db, "RoadTripEventProgress") && !mirror.road_trip_events.empty()) {
    std::unordered_set<int64_t> existing_ev;
    {
      SqlStmtGuard st;
      if (sqlite3_prepare_v2(db, "SELECT EventId FROM RoadTripEventProgress", -1, &st.st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) existing_ev.insert(sqlite3_column_int64(st.st, 0));
      }
    }
    for (const auto& ev : mirror.road_trip_events) {
      if (existing_ev.count(ev.event_id)) continue;
      SqlStmtGuard ins;
      const char* q =
          "INSERT INTO RoadTripEventProgress (EventId, CarBucket, Place, RivalsBeaten, SponsorDealComplete, "
          "RewardCarAwarded) VALUES (?, ?, ?, ?, ?, ?);";
      if (sqlite3_prepare_v2(db, q, -1, &ins.st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(ins.st, 1, ev.event_id);
        sqlite3_bind_int64(ins.st, 2, ev.car_bucket);
        sqlite3_bind_int64(ins.st, 3, ev.place);
        sqlite3_bind_int64(ins.st, 4, ev.rivals_beaten);
        sqlite3_bind_int64(ins.st, 5, ev.sponsor_complete);
        sqlite3_bind_int64(ins.st, 6, ev.reward_awarded);
        sqlite3_step(ins.st);
      }
    }
  }
}

bool create_fresh_fh2_database(const fs::path& db_path, const Fh2RetailProfileMirror& mirror, std::string* error) {
  SqlDbGuard sg;
  if (sqlite3_open_v2(db_path.string().c_str(), &sg.db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) !=
      SQLITE_OK) {
    if (error) *error = "failed to create FH2 PlayerDatabase.sqlite";
    return false;
  }
  const char* ddl =
      "CREATE TABLE IF NOT EXISTS Career_Garage ("
      "Id INTEGER PRIMARY KEY, CarId INTEGER, PerformanceIndex REAL, ClassID INTEGER, "
      "DefaultManufacturerColorIndex INTEGER DEFAULT 0, CurbWeight REAL DEFAULT 0, SimPeakPower REAL DEFAULT 0, "
      "SimPeakTorque REAL DEFAULT 0, SimRedlineAngVel REAL DEFAULT 0, TireCompound INTEGER DEFAULT 0, "
      "Transmission INTEGER DEFAULT 0, Clutch INTEGER DEFAULT 0);"
      "CREATE TABLE IF NOT EXISTS LastUsedGarageId (LastUsedGarageId INTEGER);"
      "CREATE TABLE IF NOT EXISTS PerkUnlock (UnlockId INTEGER);"
      "CREATE TABLE IF NOT EXISTS RoadTripDestinationVisits (RoadTripLocationID INTEGER, VisitCount INTEGER);"
      "CREATE TABLE IF NOT EXISTS RoadTripDestinationEventSetUnlocks (DestinationEventSetId INTEGER);"
      "CREATE TABLE IF NOT EXISTS RoadTripEventProgress ("
      "EventId INTEGER, CarBucket INTEGER, Place INTEGER, RivalsBeaten INTEGER, "
      "SponsorDealComplete INTEGER, RewardCarAwarded INTEGER);";
  if (sqlite3_exec(sg.db, ddl, nullptr, nullptr, nullptr) != SQLITE_OK) {
    if (error) *error = "failed to initialize FH2 PlayerDatabase schema";
    return false;
  }
  sync_sqlite_tables(sg.db, mirror);
  return true;
}

int fh2_display_pi_from_norm(double pi_norm) {
  // Exact FH2 gamedb.slt CarClasses breakpoints (MaxPerformanceIndex -> MaxDisplayPerformanceIndex).
  static constexpr double kNorm[] = {0.0, 0.525628, 0.584622, 0.659986, 0.748432, 0.848113, 0.997086, 1.0};
  static constexpr int kDisp[] = {100, 500, 600, 700, 800, 900, 998, 999};
  if (pi_norm <= 0.0) return 100;
  if (pi_norm >= 0.997086) return 999;
  for (int i = 1; i < 7; ++i) {
    if (pi_norm <= kNorm[i]) {
      const double lo_n = kNorm[i - 1];
      const double hi_n = kNorm[i];
      const double t = (hi_n > lo_n) ? std::clamp((pi_norm - lo_n) / (hi_n - lo_n), 0.0, 1.0) : 0.0;
      const double lo_d = double(kDisp[i - 1] + (i > 1 ? 1 : 0));
      const double hi_d = double(kDisp[i]);
      return std::clamp(int(std::lround(lo_d + t * (hi_d - lo_d))), 100, 999);
    }
  }
  return 998;
}

int fh2_wristband_tier_for_level(int level) {
  static constexpr int kLevels[] = {0, 5, 10, 20, 35, 50, 75, 100, 150, 250, 500};
  int tier = 0;
  for (int i = 0; i < 11; ++i) {
    if (level >= kLevels[i]) tier = i;
  }
  return tier;
}

void read_fh2_garage_rows(sqlite3* db, Fh2RetailProfileMirror& out) {
  if (!table_exists(db, "Career_Garage")) return;
  SqlStmtGuard st;
  if (sqlite3_prepare_v2(
          db,
          "SELECT Id, CarId, PerformanceIndex, ClassID, DefaultManufacturerColorIndex, "
          "CurbWeight, SimPeakPower, SimPeakTorque, SimRedlineAngVel, TireCompound, Transmission, Clutch, "
          "OriginalOwner, Intake, Exhaust, Camshaft, AspirationTypeId FROM Career_Garage ORDER BY Id",
          -1, &st.st, nullptr) != SQLITE_OK) {
    if (sqlite3_prepare_v2(
            db,
            "SELECT Id, CarId, PerformanceIndex, ClassID, DefaultManufacturerColorIndex, "
            "CurbWeight, SimPeakPower, SimPeakTorque, SimRedlineAngVel, TireCompound, Transmission, Clutch, "
            "OriginalOwner FROM Career_Garage ORDER BY Id",
            -1, &st.st, nullptr) != SQLITE_OK) {
      if (sqlite3_prepare_v2(
              db,
              "SELECT Id, CarId, PerformanceIndex, ClassID, DefaultManufacturerColorIndex, "
              "CurbWeight, SimPeakPower, SimPeakTorque, SimRedlineAngVel, TireCompound, Transmission, Clutch "
              "FROM Career_Garage ORDER BY Id",
              -1, &st.st, nullptr) != SQLITE_OK) {
        return;
      }
    }
  }
  const int ncols = sqlite3_column_count(st.st);
  while (sqlite3_step(st.st) == SQLITE_ROW) {
    garage::Car car{};
    car.id = sqlite3_column_int64(st.st, 0);
    car.car_id = sqlite3_column_int64(st.st, 1);
    car.performance_index = sqlite3_column_double(st.st, 2);
    car.class_id = static_cast<int>(sqlite3_column_int64(st.st, 3));
    car.colour = static_cast<int>(sqlite3_column_int64(st.st, 4));
    if (ncols >= 13 && out.player_name.empty()) {
      const unsigned char* own = sqlite3_column_text(st.st, 12);
      if (own && own[0] != '\0') out.player_name = reinterpret_cast<const char*>(own);
    }
    out.save.garage.last_id = std::max(out.save.garage.last_id, car.id);
    out.save.garage.cars.push_back(car);
    if (car.id != out.career_car_garage_id && out.career_car_garage_id != 0) continue;
    const double cw = sqlite3_column_double(st.st, 5);
    const double sp = sqlite3_column_double(st.st, 6);
    if (cw <= 1.0 || sp <= 10.0) continue;
    const int64_t tc_id = sqlite3_column_int64(st.st, 9);
    const int64_t tr_id = sqlite3_column_int64(st.st, 10);
    const int64_t cl_id = sqlite3_column_int64(st.st, 11);
    out.active_car_upgrades.valid = true;
    out.active_car_upgrades.garage_id = car.id;
    out.active_car_upgrades.car_id = car.car_id;
    out.active_car_upgrades.performance_index = car.performance_index;
    out.active_car_upgrades.class_id = car.class_id;
    out.active_car_upgrades.display_pi = fh2_display_pi_from_norm(car.performance_index);
    out.active_car_upgrades.curb_weight_kg = cw * 100.0;
    out.active_car_upgrades.sim_peak_power_hp = (sp * 100.0) / 745.699872;
    out.active_car_upgrades.sim_peak_torque_nm = sqlite3_column_double(st.st, 7) * 100.0;
    out.active_car_upgrades.sim_redline_rpm = sqlite3_column_double(st.st, 8) * 9.5492965855;
    out.active_car_upgrades.tire_compound_part_id = tc_id;
    out.active_car_upgrades.transmission_part_id = tr_id;
    out.active_car_upgrades.tire_compound_level = static_cast<int>(tc_id % 10);
    out.active_car_upgrades.transmission_level = static_cast<int>(tr_id % 10);
    out.active_car_upgrades.clutch_level = static_cast<int>(cl_id % 10);
    if (ncols >= 17) {
      const auto part_lvl = [](int64_t pid) { return pid > 0 ? std::clamp(int(pid % 1000), 0, 3) : 0; };
      out.active_car_upgrades.intake_level = part_lvl(sqlite3_column_int64(st.st, 13));
      out.active_car_upgrades.exhaust_level = part_lvl(sqlite3_column_int64(st.st, 14));
      out.active_car_upgrades.camshaft_level = part_lvl(sqlite3_column_int64(st.st, 15));
      const int asp = static_cast<int>(sqlite3_column_int64(st.st, 16));
      if (asp > 0) out.active_car_upgrades.aspiration_type_id = asp;
    }
  }
}

}  // namespace

bool import_fh2_retail_profile(const fs::path& export_dir, Fh2RetailProfileMirror& out, std::string* error) {
  out = Fh2RetailProfileMirror{};
  out.source_dir = export_dir;

  const fs::path body_path = export_dir / "ForzaProfile.body";
  const fs::path db_path = export_dir / "PlayerDatabase.sqlite";
  if (!fs::is_regular_file(body_path)) {
    if (error) *error = "missing ForzaProfile.body in " + export_dir.string();
    return false;
  }

  std::vector<uint8_t> raw_bytes;
  if (!shift::core::read_binary_file(body_path, raw_bytes)) {
    if (error) *error = "failed to read " + body_path.string();
    return false;
  }
  if (!profile::parse_body(raw_bytes, out.raw_body, error)) {
    return false;
  }
  out.has_raw_body = true;

  out.save.credits = body_int_or(out.raw_body, "Main/Credits", out.save.credits);
  out.save.driver_xp = static_cast<int>(body_int_or(out.raw_body, "Main/XP", 0));
  if (out.save.driver_xp == 0) {
    out.save.driver_xp = static_cast<int>(body_int_or(out.raw_body, "Main/OfflineXP", 0));
  }
  out.save.driver_level = static_cast<int>(body_int_or(out.raw_body, "Main/Level", 0)) + 1;
  out.save.wristband_tier = static_cast<int>(body_int_or(out.raw_body, "Main/Wristband", 0));
  out.display_driver_level = std::max(out.save.driver_level, 1 + std::max(0, out.save.driver_xp) / 10000);
  out.display_wristband_tier =
      std::max(out.save.wristband_tier, fh2_wristband_tier_for_level(out.display_driver_level));
  out.save.skill_points = static_cast<int>(body_int_or(out.raw_body, "Main/NumSkillTokens", 0));
  out.save.total_distance_m = body_double_or(out.raw_body, "Main/TotalDistanceDriven", 0.0);
  out.current_car_distance_m = body_double_or(out.raw_body, "Main/CurrentCarDistanceDriven", 0.0);
  out.time_driven_s = body_int_or(out.raw_body, "Main/TimeDriven", 0);
  out.current_car_time_driven_s = body_int_or(out.raw_body, "Main/CurrentCarTimeDriven", 0);

  out.total_winnings = body_int_or(out.raw_body, "Main/TotalWinnings", 0);
  out.num_races = body_int_or(out.raw_body, "Main/NumRaces", 0);
  out.num_podiums = body_int_or(out.raw_body, "Main/NumPodiums", 0);
  out.top_speed_mps = body_double_or(out.raw_body, "Main/TopSpeed", 0.0);
  out.career_car_garage_id = body_int_or(out.raw_body, "Main/CareerCar", 0);
  out.fast_travel_discount = body_int_or(out.raw_body, "Main/FastTravelDiscount", 0);
  out.upgrade_discount = body_int_or(out.raw_body, "Main/UpgradeDiscount", 0);
  out.championships_completed = body_int_or(out.raw_body, "Main/ChampionshipsCompleted", 0);
  out.championship_trophies_won = body_int_or(out.raw_body, "Main/ChampionshipTrophiesWon", 0);
  out.current_road_trip_order = body_int_or(out.raw_body, "Main/CurrentRoadTripOrder", 0);
  out.current_road_trip_state = body_int_or(out.raw_body, "Main/CurrentRoadTripState", 0);
  out.last_discovered_location_id = body_int_or(out.raw_body, "Main/LastDiscoveredRoadTripLocationId", 0);

  if (fs::is_regular_file(db_path)) {
    SqlDbGuard sg;
    if (sqlite3_open_v2(db_path.string().c_str(), &sg.db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
      if (error) *error = "failed to open PlayerDatabase.sqlite";
      return false;
    }
    read_fh2_garage_rows(sg.db, out);
    read_fh2_sqlite_extras(sg.db, out);
  }

  if (out.save.garage.selected == 0 && out.career_car_garage_id > 0) {
    out.save.garage.selected = out.career_car_garage_id;
  }
  const int64_t ev_won = body_int_or(out.raw_body, "CompareStats/CarChampionshipEventsWon", 0);
  const int64_t sc_won = body_int_or(out.raw_body, "CompareStats/ShowcasesWon", 0);
  const double prog_frac =
      std::clamp(double(ev_won) / 168.0 * 0.42 + double(out.championships_completed) / 28.0 * 0.25 +
                     double(sc_won) / 5.0 * 0.10 + double(out.unlocked_perks.size()) / 25.0 * 0.10,
                 0.0, 1.0);
  out.overall_completion_pct = std::clamp(int(std::lround(prog_frac * 100.0)), 0, 100);
  return true;
}

bool export_fh2_retail_profile(const Fh2RetailProfileMirror& mirror, const fs::path& out_dir,
                               const fs::path& template_dir, std::string* error) {
  std::error_code ec;
  fs::create_directories(out_dir, ec);
  if (ec) {
    if (error) *error = "failed to create export directory: " + ec.message();
    return false;
  }

  const fs::path eff_tpl = !template_dir.empty() ? template_dir : mirror.source_dir;
  profile::Body body{};
  if (mirror.has_raw_body) {
    body = mirror.raw_body;
  } else if (!eff_tpl.empty() && fs::is_regular_file(eff_tpl / "ForzaProfile.body")) {
    std::vector<uint8_t> tpl_bytes;
    if (shift::core::read_binary_file(eff_tpl / "ForzaProfile.body", tpl_bytes)) {
      (void)profile::parse_body(tpl_bytes, body, nullptr);
    }
  }

  profile::set_field_int(body.fields, "Main/Credits", mirror.save.credits);
  profile::set_field_int(body.fields, "Main/XP", mirror.save.driver_xp);
  profile::set_field_int(body.fields, "Main/OfflineXP", mirror.save.driver_xp);
  profile::set_field_int(body.fields, "Main/Level", std::max(0, mirror.save.driver_level - 1));
  profile::set_field_int(body.fields, "Main/Wristband", mirror.save.wristband_tier);
  profile::set_field_int(body.fields, "Main/NumSkillTokens", mirror.save.skill_points);
  profile::set_field_int(body.fields, "Main/TotalDistanceDriven",
                         static_cast<int64_t>(std::llround(mirror.save.total_distance_m)));
  profile::set_field_int(body.fields, "Main/CurrentCarDistanceDriven",
                         static_cast<int64_t>(std::llround(mirror.current_car_distance_m)));
  profile::set_field_int(body.fields, "Main/TimeDriven", mirror.time_driven_s);
  profile::set_field_int(body.fields, "Main/CurrentCarTimeDriven", mirror.current_car_time_driven_s);
  profile::set_field_int(body.fields, "Main/TotalWinnings", mirror.total_winnings);
  profile::set_field_int(body.fields, "Main/NumRaces", mirror.num_races);
  profile::set_field_int(body.fields, "Main/NumPodiums", mirror.num_podiums);
  profile::set_field_double(body.fields, "Main/TopSpeed", mirror.top_speed_mps);
  profile::set_field_int(body.fields, "Main/CareerCar", mirror.career_car_garage_id);
  profile::set_field_int(body.fields, "Main/FastTravelDiscount", mirror.fast_travel_discount);
  profile::set_field_int(body.fields, "Main/UpgradeDiscount", mirror.upgrade_discount);
  profile::set_field_int(body.fields, "Main/ChampionshipsCompleted", mirror.championships_completed);
  profile::set_field_int(body.fields, "Main/ChampionshipTrophiesWon", mirror.championship_trophies_won);
  profile::set_field_int(body.fields, "Main/CurrentRoadTripOrder", mirror.current_road_trip_order);
  profile::set_field_int(body.fields, "Main/CurrentRoadTripState", mirror.current_road_trip_state);
  profile::set_field_int(body.fields, "Main/LastDiscoveredRoadTripLocationId", mirror.last_discovered_location_id);

  const std::vector<uint8_t> encoded_body = profile::serialize_body(body);
  if (!write_bytes_atomic(out_dir / "ForzaProfile.body", encoded_body, error)) {
    return false;
  }

  const fs::path dst_db = out_dir / "PlayerDatabase.sqlite";
  const fs::path src_db = !eff_tpl.empty() ? (eff_tpl / "PlayerDatabase.sqlite") : fs::path{};
  if (!src_db.empty() && fs::is_regular_file(src_db)) {
    fs::copy_file(src_db, dst_db, fs::copy_options::overwrite_existing, ec);
    if (ec) {
      if (error) *error = "failed to copy template PlayerDatabase.sqlite: " + ec.message();
      return false;
    }
    SqlDbGuard sg;
    if (sqlite3_open_v2(dst_db.string().c_str(), &sg.db, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
      if (error) *error = "failed to open copied PlayerDatabase.sqlite";
      return false;
    }
    sync_sqlite_tables(sg.db, mirror);
  } else if (!create_fresh_fh2_database(dst_db, mirror, error)) {
    return false;
  }

  std::ostringstream js;
  js << "{\n"
     << "  \"game\": \"fh2\",\n"
     << "  \"active_car\": \"" << shift::core::json_escape(mirror.save.active_car_media) << "\",\n"
     << "  \"credits\": " << mirror.save.credits << ",\n"
     << "  \"xp\": " << mirror.save.driver_xp << ",\n"
     << "  \"num_races\": " << mirror.num_races << ",\n"
     << "  \"num_podiums\": " << mirror.num_podiums << ",\n"
     << "  \"garage_cars\": " << mirror.save.garage.cars.size() << ",\n"
     << "  \"unlocked_perks\": " << mirror.unlocked_perks.size() << ",\n"
     << "  \"championships_completed\": " << mirror.championships_completed << "\n"
     << "}\n";
  const std::string js_str = js.str();
  std::vector<uint8_t> js_bytes(js_str.begin(), js_str.end());
  (void)write_bytes_atomic(out_dir / "profile_export.json", js_bytes, nullptr);
  return true;
}

}  // namespace shift::games::fh2
