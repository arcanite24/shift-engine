#include "games/fh2/fh2_profile_export.h"

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <sstream>
#include <unordered_set>

#include "games/fh2/fh2_transmission_upgrades.h"
#include "profile/forza_profile_helpers.h"
#include "shift/core/string_utils.h"

namespace shift::games::fh2 {
namespace {

namespace fs = std::filesystem;
using SqlDbGuard = profile::SqliteDbGuard;
using SqlStmtGuard = profile::SqliteStmtGuard;

void read_fh2_sqlite_extras(sqlite3* db, Fh2RetailProfileMirror& out) {
  if (profile::sqlite_table_exists(db, "LastUsedGarageId")) {
    SqlStmtGuard st;
    if (sqlite3_prepare_v2(db, "SELECT LastUsedGarageId FROM LastUsedGarageId LIMIT 1", -1, &st.st, nullptr) ==
            SQLITE_OK &&
        sqlite3_step(st.st) == SQLITE_ROW) {
      out.last_used_garage_id = sqlite3_column_int64(st.st, 0);
      out.save.garage.selected = out.last_used_garage_id;
    }
  }
  if (profile::sqlite_table_exists(db, "PerkUnlock")) {
    SqlStmtGuard st;
    if (sqlite3_prepare_v2(db, "SELECT UnlockId FROM PerkUnlock ORDER BY UnlockId", -1, &st.st, nullptr) == SQLITE_OK) {
      out.unlocked_perks.clear();
      while (sqlite3_step(st.st) == SQLITE_ROW) {
        const int64_t pid = sqlite3_column_int64(st.st, 0);
        out.unlocked_perks.push_back(pid);
        if (pid >= 0 && pid < 25) out.save.perks_mask |= (1u << static_cast<uint32_t>(pid));
      }
    }
  }
  if (profile::sqlite_table_exists(db, "RoadTripDestinationVisits")) {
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
  if (profile::sqlite_table_exists(db, "RoadTripDestinationEventSetUnlocks")) {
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
  if (profile::sqlite_table_exists(db, "RoadTripEventProgress")) {
    SqlStmtGuard st;
    if (sqlite3_prepare_v2(db,
                           "SELECT EventId, CarBucket, Place, RivalsBeaten, SponsorDealComplete, RewardCarAwarded "
                           "FROM RoadTripEventProgress ORDER BY EventId",
                           -1, &st.st, nullptr) == SQLITE_OK) {
      out.road_trip_events.clear();
      while (sqlite3_step(st.st) == SQLITE_ROW) {
        out.road_trip_events.push_back({sqlite3_column_int64(st.st, 0), sqlite3_column_int64(st.st, 1),
                                        sqlite3_column_int64(st.st, 2), sqlite3_column_int64(st.st, 3),
                                        sqlite3_column_int64(st.st, 4), sqlite3_column_int64(st.st, 5)});
      }
    }
  }
}

std::unordered_set<int64_t> query_existing_i64(sqlite3* db, const char* sql) {
  std::unordered_set<int64_t> out;
  SqlStmtGuard st;
  if (sqlite3_prepare_v2(db, sql, -1, &st.st, nullptr) == SQLITE_OK) {
    while (sqlite3_step(st.st) == SQLITE_ROW) out.insert(sqlite3_column_int64(st.st, 0));
  }
  return out;
}

void sync_sqlite_tables(sqlite3* db, const Fh2RetailProfileMirror& mirror) {
  if (profile::sqlite_table_exists(db, "LastUsedGarageId") && mirror.last_used_garage_id > 0) {
    sqlite3_exec(db, "DELETE FROM LastUsedGarageId;", nullptr, nullptr, nullptr);
    SqlStmtGuard st;
    if (sqlite3_prepare_v2(db, "INSERT INTO LastUsedGarageId (LastUsedGarageId) VALUES (?);", -1, &st.st, nullptr) ==
        SQLITE_OK) {
      sqlite3_bind_int64(st.st, 1, mirror.last_used_garage_id);
      sqlite3_step(st.st);
    }
  }
  if (profile::sqlite_table_exists(db, "PerkUnlock") && !mirror.unlocked_perks.empty()) {
    const auto existing = query_existing_i64(db, "SELECT UnlockId FROM PerkUnlock");
    for (int64_t pid : mirror.unlocked_perks) {
      if (existing.count(pid)) continue;
      SqlStmtGuard ins;
      if (sqlite3_prepare_v2(db, "INSERT INTO PerkUnlock (UnlockId) VALUES (?);", -1, &ins.st, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(ins.st, 1, pid);
        sqlite3_step(ins.st);
      }
    }
  }
  if (profile::sqlite_table_exists(db, "Career_Garage") && !mirror.save.garage.cars.empty()) {
    const auto existing_ids = query_existing_i64(db, "SELECT Id FROM Career_Garage");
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
  if (profile::sqlite_table_exists(db, "RoadTripEventProgress") && !mirror.road_trip_events.empty()) {
    const auto existing_ev = query_existing_i64(db, "SELECT EventId FROM RoadTripEventProgress");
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
  static constexpr double kNorm[] = {0.0, 0.525628, 0.584622, 0.659986, 0.748432, 0.848113, 0.997086, 1.0};
  static constexpr int kDisp[] = {100, 500, 600, 700, 800, 900, 998, 999};
  if (pi_norm <= 0.0) return 100;
  if (pi_norm >= 0.997086) return 999;
  for (int i = 1; i < 7; ++i) {
    if (pi_norm <= kNorm[i]) {
      const double lo_n = kNorm[i - 1], hi_n = kNorm[i];
      const double t = (hi_n > lo_n) ? std::clamp((pi_norm - lo_n) / (hi_n - lo_n), 0.0, 1.0) : 0.0;
      const double lo_d = double(kDisp[i - 1] + (i > 1 ? 1 : 0)), hi_d = double(kDisp[i]);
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
  if (!profile::sqlite_table_exists(db, "Career_Garage")) return;
  SqlStmtGuard st;
  static constexpr const char* kQueries[] = {
      "SELECT Id, CarId, PerformanceIndex, ClassID, DefaultManufacturerColorIndex, "
      "CurbWeight, SimPeakPower, SimPeakTorque, SimRedlineAngVel, TireCompound, Transmission, Clutch, "
      "OriginalOwner, Intake, Exhaust, Camshaft, AspirationTypeId FROM Career_Garage ORDER BY Id",
      "SELECT Id, CarId, PerformanceIndex, ClassID, DefaultManufacturerColorIndex, "
      "CurbWeight, SimPeakPower, SimPeakTorque, SimRedlineAngVel, TireCompound, Transmission, Clutch, "
      "OriginalOwner FROM Career_Garage ORDER BY Id",
      "SELECT Id, CarId, PerformanceIndex, ClassID, DefaultManufacturerColorIndex, "
      "CurbWeight, SimPeakPower, SimPeakTorque, SimRedlineAngVel, TireCompound, Transmission, Clutch "
      "FROM Career_Garage ORDER BY Id",
  };
  bool ok = false;
  for (const char* q : kQueries) {
    if (sqlite3_prepare_v2(db, q, -1, &st.st, nullptr) == SQLITE_OK) {
      ok = true;
      break;
    }
  }
  if (!ok) return;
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
    const double cw = sqlite3_column_double(st.st, 5), sp = sqlite3_column_double(st.st, 6);
    if (cw <= 1.0 || sp <= 10.0) continue;
    const int64_t tc_id = sqlite3_column_int64(st.st, 9), tr_id = sqlite3_column_int64(st.st, 10),
                  cl_id = sqlite3_column_int64(st.st, 11);
    auto& u = out.active_car_upgrades;
    u.valid = true;
    u.garage_id = car.id;
    u.car_id = car.car_id;
    u.performance_index = car.performance_index;
    u.class_id = car.class_id;
    u.display_pi = fh2_display_pi_from_norm(car.performance_index);
    u.curb_weight_kg = cw * 100.0;
    u.sim_peak_power_hp = (sp * 100.0) / 745.699872;
    u.sim_peak_torque_nm = sqlite3_column_double(st.st, 7) * 100.0;
    u.sim_redline_rpm = sqlite3_column_double(st.st, 8) * 9.5492965855;
    u.tire_compound_part_id = tc_id;
    u.transmission_part_id = tr_id;
    u.tire_compound_level = static_cast<int>(tc_id % 10);
    u.transmission_level = static_cast<int>(tr_id % 10);
    u.clutch_level = static_cast<int>(cl_id % 10);
    if (ncols >= 17) {
      const auto part_lvl = [](int64_t pid) { return pid > 0 ? std::clamp(int(pid % 1000), 0, 3) : 0; };
      u.intake_level = part_lvl(sqlite3_column_int64(st.st, 13));
      u.exhaust_level = part_lvl(sqlite3_column_int64(st.st, 14));
      u.camshaft_level = part_lvl(sqlite3_column_int64(st.st, 15));
      if (const int asp = static_cast<int>(sqlite3_column_int64(st.st, 16)); asp > 0) u.aspiration_type_id = asp;
    }
  }
}

struct MirrorIntField {
  const char* path;
  int64_t Fh2RetailProfileMirror::* member;
};

constexpr std::array<MirrorIntField, 13> kMirrorIntFields{{
    {"Main/TimeDriven", &Fh2RetailProfileMirror::time_driven_s},
    {"Main/CurrentCarTimeDriven", &Fh2RetailProfileMirror::current_car_time_driven_s},
    {"Main/TotalWinnings", &Fh2RetailProfileMirror::total_winnings},
    {"Main/NumRaces", &Fh2RetailProfileMirror::num_races},
    {"Main/NumPodiums", &Fh2RetailProfileMirror::num_podiums},
    {"Main/CareerCar", &Fh2RetailProfileMirror::career_car_garage_id},
    {"Main/FastTravelDiscount", &Fh2RetailProfileMirror::fast_travel_discount},
    {"Main/UpgradeDiscount", &Fh2RetailProfileMirror::upgrade_discount},
    {"Main/ChampionshipsCompleted", &Fh2RetailProfileMirror::championships_completed},
    {"Main/ChampionshipTrophiesWon", &Fh2RetailProfileMirror::championship_trophies_won},
    {"Main/CurrentRoadTripOrder", &Fh2RetailProfileMirror::current_road_trip_order},
    {"Main/CurrentRoadTripState", &Fh2RetailProfileMirror::current_road_trip_state},
    {"Main/LastDiscoveredRoadTripLocationId", &Fh2RetailProfileMirror::last_discovered_location_id},
}};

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
  if (!profile::load_body_file(body_path, out.raw_body, error)) return false;
  out.has_raw_body = true;

  out.save.credits = profile::body_int_or(out.raw_body, "Main/Credits", out.save.credits);
  out.save.driver_xp = static_cast<int>(profile::body_int_or(out.raw_body, "Main/XP", 0));
  if (out.save.driver_xp == 0) {
    out.save.driver_xp = static_cast<int>(profile::body_int_or(out.raw_body, "Main/OfflineXP", 0));
  }
  out.save.driver_level = static_cast<int>(profile::body_int_or(out.raw_body, "Main/Level", 0)) + 1;
  out.save.wristband_tier = static_cast<int>(profile::body_int_or(out.raw_body, "Main/Wristband", 0));
  out.display_driver_level = std::max(out.save.driver_level, 1 + std::max(0, out.save.driver_xp) / 10000);
  out.display_wristband_tier =
      std::max(out.save.wristband_tier, fh2_wristband_tier_for_level(out.display_driver_level));
  out.save.skill_points = static_cast<int>(profile::body_int_or(out.raw_body, "Main/NumSkillTokens", 0));
  out.save.total_distance_m = profile::body_double_or(out.raw_body, "Main/TotalDistanceDriven", 0.0);
  out.current_car_distance_m = profile::body_double_or(out.raw_body, "Main/CurrentCarDistanceDriven", 0.0);
  out.top_speed_mps = profile::body_double_or(out.raw_body, "Main/TopSpeed", 0.0);
  for (const auto& f : kMirrorIntFields) out.*(f.member) = profile::body_int_or(out.raw_body, f.path, 0);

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
  const int64_t ev_won = profile::body_int_or(out.raw_body, "CompareStats/CarChampionshipEventsWon", 0);
  const int64_t sc_won = profile::body_int_or(out.raw_body, "CompareStats/ShowcasesWon", 0);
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
    (void)profile::load_body_file(eff_tpl / "ForzaProfile.body", body, nullptr);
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
  profile::set_field_double(body.fields, "Main/TopSpeed", mirror.top_speed_mps);
  for (const auto& f : kMirrorIntFields) profile::set_field_int(body.fields, f.path, mirror.*(f.member));

  const std::vector<uint8_t> encoded_body = profile::serialize_body(body);
  if (!profile::write_bytes_atomic(out_dir / "ForzaProfile.body", encoded_body, error)) return false;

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
  (void)profile::write_bytes_atomic(
      out_dir / "profile_export.json",
      std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(js_str.data()), js_str.size()), nullptr);
  return true;
}

bool Fh2TransmissionUpgradeTable::load(sqlite3* db) {
  rows_.clear();
  if (!db) return false;
  SqlStmtGuard g;
  const char* sql =
      "SELECT Id, DrivetrainID, Level, GearShiftTime, FinalDriveRatio, NumGears, "
      "GearRatio0, GearRatio1, GearRatio2, GearRatio3, GearRatio4, GearRatio5, "
      "GearRatio6, GearRatio7, GearRatio8 FROM List_UpgradeDrivetrainTransmission";
  if (sqlite3_prepare_v2(db, sql, -1, &g.st, nullptr) != SQLITE_OK) return false;
  decltype(rows_) loaded;
  int status = SQLITE_OK;
  while ((status = sqlite3_step(g.st)) == SQLITE_ROW) {
    Fh2TransmissionUpgradeRow r{};
    r.id = sqlite3_column_int64(g.st, 0);
    r.drivetrain_id = sqlite3_column_int64(g.st, 1);
    r.level = sqlite3_column_int(g.st, 2);
    r.gear_shift_time = sqlite3_column_double(g.st, 3);
    r.final_drive_ratio = sqlite3_column_double(g.st, 4);
    r.num_gears = sqlite3_column_int(g.st, 5);
    for (int k = 0; k < 9; ++k) r.ratios[k] = sqlite3_column_double(g.st, 6 + k);
    loaded[r.id] = r;
  }
  if (status != SQLITE_DONE || loaded.empty()) return false;
  rows_ = std::move(loaded);
  return true;
}

const Fh2TransmissionUpgradeRow* Fh2TransmissionUpgradeTable::find(int64_t upgrade_id) const {
  const auto it = rows_.find(upgrade_id);
  return it != rows_.end() ? &it->second : nullptr;
}

}  // namespace shift::games::fh2
