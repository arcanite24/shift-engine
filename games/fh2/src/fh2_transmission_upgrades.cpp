// Runtime SQLite loader for FH2 List_UpgradeDrivetrainTransmission rows.
#include "games/fh2/fh2_transmission_upgrades.h"

#include <sqlite3.h>

namespace shift::games::fh2 {
namespace {

struct StmtGuard {
  sqlite3_stmt* st = nullptr;
  ~StmtGuard() {
    if (st) sqlite3_finalize(st);
  }
};

}  // namespace

bool Fh2TransmissionUpgradeTable::load(sqlite3* db) {
  rows_.clear();
  if (!db) return false;
  StmtGuard g;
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
