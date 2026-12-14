#include "race/series_progress.h"

#include <sqlite3.h>

#include <algorithm>
#include <iomanip>
#include <istream>
#include <ostream>
#include <unordered_map>
#include <utility>

#include "shift/core/string_utils.h"

namespace race {
namespace {

struct StmtCleanup {
  sqlite3_stmt* st = nullptr;
  ~StmtCleanup() {
    if (st) sqlite3_finalize(st);
  }
};

std::unordered_map<std::string, int> table_column_index(sqlite3* db, const std::string& table_name) {
  std::unordered_map<std::string, int> cols;
  StmtCleanup sg;
  const std::string pragma = "PRAGMA table_info(\"" + table_name + "\")";
  if (sqlite3_prepare_v2(db, pragma.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) return cols;
  int idx = 0;
  while (sqlite3_step(sg.st) == SQLITE_ROW) {
    const auto* name = reinterpret_cast<const char*>(sqlite3_column_text(sg.st, 1));
    if (name && *name) cols[shift::core::lower_ascii(name)] = idx++;
  }
  return cols;
}

std::string col_str(sqlite3_stmt* st, int col) {
  if (col < 0 || sqlite3_column_type(st, col) == SQLITE_NULL) return {};
  const auto* txt = reinterpret_cast<const char*>(sqlite3_column_text(st, col));
  return txt ? std::string(txt) : std::string{};
}

int64_t col_int(sqlite3_stmt* st, int col, int64_t fallback) {
  if (col < 0 || sqlite3_column_type(st, col) == SQLITE_NULL) return fallback;
  return sqlite3_column_int64(st, col);
}

int pick_col(const std::unordered_map<std::string, int>& cols, std::initializer_list<const char*> candidates) {
  for (const char* name : candidates) {
    const auto it = cols.find(shift::core::lower_ascii(name));
    if (it != cols.end()) return it->second;
  }
  return -1;
}

double col_dbl(sqlite3_stmt* st, int col, double fallback) {
  if (col < 0 || sqlite3_column_type(st, col) == SQLITE_NULL) return fallback;
  return sqlite3_column_double(st, col);
}

std::string sanitize_perk_key(std::string_view s) {
  std::string out;
  bool prev_us = false;
  for (unsigned char c : s) {
    if (std::isalnum(c)) {
      out.push_back(static_cast<char>(std::tolower(c)));
      prev_us = false;
    } else if (!prev_us && !out.empty()) {
      out.push_back('_');
      prev_us = true;
    }
  }
  while (!out.empty() && out.back() == '_') out.pop_back();
  return out;
}

bool set_perk_effect_by_id(PerkRecord& p) {
  const double pct = p.description_modifier > 0.0 ? p.description_modifier / 100.0 : 0.10;
  const double raw = p.description_modifier;
  using PE = PerkEffect;
  switch (p.db_id) {
    case 0:
      p.effect = PE::kWristbandBonus;
      p.effect_value = pct;
      return true;
    case 1:
      p.effect = PE::kFastTravelAnywhere;
      p.effect_value = 1.0;
      return true;
    case 2:
    case 3:
      p.effect = PE::kMultiplayerModeBonus;
      p.effect_value = raw;
      return true;
    case 4:
      p.effect = PE::kBountyBonus;
      p.effect_value = 1.0;
      return true;
    case 5:
      p.effect = PE::kGridBoost;
      p.effect_value = raw > 0.0 ? raw : 2.0;
      return true;
    case 6:
      p.effect = PE::kDifficultyBonus;
      p.effect_value = pct;
      return true;
    case 7:
      p.effect = PE::kAutoshowDiscount;
      p.effect_value = raw > 0.0 ? raw : 10.0;
      return true;
    case 8:
    case 10:
    case 20:
    case 21:
      p.effect = PE::kXpBonus;
      p.effect_value = pct;
      return true;
    case 9:
      p.effect = PE::kCreditsBonus;
      p.effect_value = pct;
      return true;
    case 11:
      p.effect = PE::kCarMeetBonus;
      p.effect_value = pct;
      return true;
    case 12:
      p.effect = PE::kUpgradeDiscount;
      p.effect_value = raw > 0.0 ? raw : 10.0;
      return true;
    case 13:
      p.effect = PE::kSponsorBonus;
      p.effect_value = pct;
      return true;
    case 14:
      p.effect = PE::kExplorationBonus;
      p.effect_value = pct;
      return true;
    case 15:
      p.effect = PE::kChallengeBonus;
      p.effect_value = pct;
      return true;
    case 16:
    case 18:
    case 19:
      p.effect = PE::kSkillChainSpeed;
      p.effect_value = pct;
      return true;
    case 17:
      p.effect = PE::kBountyBonus;
      p.effect_value = pct;
      return true;
    case 22:
      p.effect = PE::kSkillChainGrace;
      p.effect_value = raw > 0.0 ? raw : 1.0;
      return true;
    case 23:
      p.effect = PE::kSkillChainSpeed;
      p.effect_value = raw > 0.0 ? raw : 0.2;
      return true;
    case 24:
      p.effect = PE::kSkillMultiplierCap;
      p.effect_value = std::max(1.0, raw - 5.0);
      return true;
    default:
      return false;
  }
}

}  // namespace

void classify_perk_record(PerkRecord& p) {
  const bool has_table_meta = p.description.rfind("_&", 0) == 0 || !p.perk_type.empty();
  if (has_table_meta && p.db_id >= 0 && p.db_id < 25 && set_perk_effect_by_id(p)) return;
  const std::string low = shift::core::lower_ascii(p.name + " " + p.description);
  const double mod = p.description_modifier;
  if (low.find("fast travel") != std::string::npos) {
    p.effect = PerkEffect::kFastTravelAnywhere, p.effect_value = 1.0;
  } else if (low.find("upgrade") != std::string::npos || low.find("mechanic") != std::string::npos ||
             low.find("discount parts") != std::string::npos) {
    p.effect = PerkEffect::kUpgradeDiscount, p.effect_value = mod > 0.0 ? mod : 10.0;
  } else if (low.find("autoshow") != std::string::npos || low.find("dealer") != std::string::npos ||
             low.find("bargain hunter") != std::string::npos) {
    p.effect = PerkEffect::kAutoshowDiscount, p.effect_value = mod > 0.0 ? mod : 10.0;
  } else if (low.find("car meet") != std::string::npos || low.find("showdown") != std::string::npos ||
             low.find("profit share") != std::string::npos) {
    p.effect = PerkEffect::kCarMeetBonus, p.effect_value = mod > 0.0 ? mod / 100.0 : 1.0;
  } else if (low.find("multiplier") != std::string::npos || low.find("6x") != std::string::npos ||
             low.find("skill legend") != std::string::npos) {
    p.effect = PerkEffect::kSkillMultiplierCap, p.effect_value = 1.0;
  } else if (low.find("wristband") != std::string::npos || low.find("chameleon") != std::string::npos) {
    p.effect = PerkEffect::kWristbandBonus, p.effect_value = (mod > 0.0 ? mod : 25.0) / 100.0;
  } else if (low.find("sponsor") != std::string::npos || low.find("sell-out") != std::string::npos) {
    p.effect = PerkEffect::kSponsorBonus, p.effect_value = (mod > 0.0 ? mod : 25.0) / 100.0;
  } else if (low.find("xp") != std::string::npos) {
    p.effect = PerkEffect::kXpBonus, p.effect_value = (mod > 0.0 ? mod : 10.0) / 100.0;
  } else if (low.find("credit") != std::string::npos || low.find("payout") != std::string::npos) {
    p.effect = PerkEffect::kCreditsBonus, p.effect_value = (mod > 0.0 ? mod : 10.0) / 100.0;
  }
}

void load_perks_sqlite(sqlite3* db, const std::string& perks_table, const std::string& default_unlock_table,
                       std::vector<PerkRecord>& out) {
  if (!db || perks_table.empty()) return;
  std::unordered_map<int, bool> defaults;
  if (!default_unlock_table.empty()) {
    const auto cols = table_column_index(db, default_unlock_table);
    const int c_pid = pick_col(cols, {"UnlockId", "PerkId", "Id"});
    StmtCleanup sg;
    const std::string sql = "SELECT * FROM \"" + default_unlock_table + "\"";
    if (c_pid >= 0 && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK)
      while (sqlite3_step(sg.st) == SQLITE_ROW) defaults[static_cast<int>(col_int(sg.st, c_pid, -1))] = true;
  }
  const auto cols = table_column_index(db, perks_table);
  const int c_id = pick_col(cols, {"Id", "PerkId"}), c_slot = pick_col(cols, {"SlotId", "Slot", "GridSlot"});
  const int c_row = pick_col(cols, {"Row", "GridRow", "Y"}), c_col = pick_col(cols, {"Col", "Column", "GridCol", "X"});
  const int c_name = pick_col(cols, {"Name", "DisplayName", "PerkName", "Title"});
  const int c_desc = pick_col(cols, {"Description", "Desc"}), c_cost = pick_col(cols, {"Cost", "SkillPointCost"});
  const int c_display = pick_col(cols, {"DisplayName"}), c_icon = pick_col(cols, {"LargeIcon"});
  const int c_val = pick_col(cols, {"Modifier"}), c_unit = pick_col(cols, {"UnitType"});
  const int c_digits = pick_col(cols, {"FractionDigits"}), c_ptype = pick_col(cols, {"PerkType"});
  StmtCleanup sg;
  const std::string sql = "SELECT * FROM \"" + perks_table + "\"";
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) return;
  for (int idx = 0; sqlite3_step(sg.st) == SQLITE_ROW && idx < 25; ++idx) {
    PerkRecord p;
    const int db_id = static_cast<int>(col_int(sg.st, c_id, idx));
    const int slot = (c_slot >= 0) ? std::clamp(static_cast<int>(col_int(sg.st, c_slot, idx)), 0, 24) : idx;
    p.id = slot;
    p.db_id = db_id;
    p.perk_type = col_str(sg.st, c_ptype);
    p.row = (c_row >= 0) ? std::clamp(static_cast<int>(col_int(sg.st, c_row, slot / 5)), 0, 4) : (slot / 5);
    p.col = (c_col >= 0) ? std::clamp(static_cast<int>(col_int(sg.st, c_col, slot % 5)), 0, 4) : (slot % 5);
    p.name = col_str(sg.st, c_name);
    if (p.name.empty()) p.name = "Perk " + std::to_string(slot + 1);
    p.key = sanitize_perk_key(p.name);
    p.description = col_str(sg.st, c_desc);
    p.skill_point_cost = std::max(1, static_cast<int>(col_int(sg.st, c_cost, 1)));
    p.unlocked_by_default = defaults.contains(db_id);
    p.display_name_id = col_str(sg.st, c_display);
    p.large_icon = col_str(sg.st, c_icon);
    p.description_modifier = col_dbl(sg.st, c_val, 0.0);
    p.modifier_unit = col_str(sg.st, c_unit);
    p.modifier_digits = std::clamp(int(col_int(sg.st, c_digits, 0)), 0, 6);
    classify_perk_record(p);
    out.push_back(std::move(p));
  }
  std::ranges::sort(out, {}, &PerkRecord::id);
}

void populate_default_perks_grid(std::vector<PerkRecord>& perks) {
  if (perks.size() < 25u) {
    using PE = PerkEffect;
    struct Tpl {
      const char *key, *name, *desc;
      int cost;
      PE effect;
      double val;
      bool starter;
    };
    static constexpr std::array<Tpl, 25> kGrid{{
        {"road_warrior", "Road Warrior", "10% bonus XP in road trips.", 3, PE::kXpBonus, 0.10, false},
        {"fast_travel_anywhere", "Fast Travel Anywhere", "Fast travel to any road on the map.", 5,
         PE::kFastTravelAnywhere, 1.0, false},
        {"skill_master", "Skill Master", "Increases max skill chain multiplier by +1x.", 5, PE::kSkillMultiplierCap,
         1.0, false},
        {"high_roller", "High Roller", "10% bonus credits from races.", 4, PE::kCreditsBonus, 0.10, false},
        {"dealership_vip", "Dealership VIP", "10% discount on all Autoshow cars.", 4, PE::kAutoshowDiscount, 10.0,
         false},
        {"crowd_pleaser", "Crowd Pleaser", "5% bonus XP from events.", 2, PE::kXpBonus, 0.05, false},
        {"skill_surge", "Skill Surge", "Builds skill chain multiplier faster.", 2, PE::kSkillChainSpeed, 0.25, false},
        {"car_meet_regular", "Car Meet Regular", "Unlocks Car Meet Showdown bonuses.", 2, PE::kCarMeetBonus, 1.0,
         false},
        {"mechanic_friend", "Mechanic's Friend", "10% discount on performance upgrades.", 3, PE::kUpgradeDiscount, 10.0,
         false},
        {"podium_bonus", "Podium Bonus", "5% extra event credits.", 3, PE::kCreditsBonus, 0.05, false},
        {"drift_legend", "Drift Legend", "Boosts drift skill XP.", 2, PE::kXpBonus, 0.05, false},
        {"chain_starter", "Chain Starter", "Faster chain start.", 1, PE::kSkillChainSpeed, 0.15, false},
        {"horizon_welcome", "Horizon Welcome", "Festival starter perk at center of grid.", 1, PE::kNone, 0.0, true},
        {"h2h_hustler", "Head-to-Head Hustler", "5% extra credits from challenges.", 1, PE::kCreditsBonus, 0.05, false},
        {"bargain_hunter", "Bargain Hunter", "5% additional Autoshow discount.", 3, PE::kAutoshowDiscount, 5.0, false},
        {"clean_racer", "Clean Racer", "5% extra XP for clean racing.", 2, PE::kXpBonus, 0.05, false},
        {"wrecking_ball", "Wrecking Ball", "Extra skill chain pace.", 2, PE::kSkillChainSpeed, 0.15, false},
        {"tuner_discount", "Tuner Discount", "5% additional upgrade discount.", 2, PE::kUpgradeDiscount, 5.0, false},
        {"showman", "Showman", "Extra XP from stunts.", 2, PE::kXpBonus, 0.05, false},
        {"sponsor_favorite", "Sponsor Favorite", "5% extra credit payouts.", 3, PE::kCreditsBonus, 0.05, false},
        {"endurance_driver", "Endurance Driver", "5% bonus XP.", 3, PE::kXpBonus, 0.05, false},
        {"air_time", "Air Time", "Extra skill pace on jumps.", 3, PE::kSkillChainSpeed, 0.15, false},
        {"multiplier_pro", "Multiplier Pro", "+1x extra skill multiplier cap.", 5, PE::kSkillMultiplierCap, 1.0, false},
        {"collector_bonus", "Collector Bonus", "5% extra credits.", 4, PE::kCreditsBonus, 0.05, false},
        {"festival_icon", "Festival Icon", "10% bonus XP across the festival.", 5, PE::kXpBonus, 0.10, false},
    }};
    for (int i = int(perks.size()); i < 25; ++i) {
      const auto& t = kGrid[size_t(i)];
      perks.push_back({i, i / 5, i % 5, t.key, t.name, t.desc, t.cost, t.starter, t.effect, t.val});
    }
  }
  if (std::ranges::none_of(perks, &PerkRecord::unlocked_by_default) && perks.size() > 12u)
    perks[12].unlocked_by_default = true;
}

void load_wristbands_sqlite(sqlite3* db, const std::string& table_name, std::vector<WristbandRecord>& out) {
  if (!db || table_name.empty()) return;
  const auto cols = table_column_index(db, table_name);
  const int c_id = pick_col(cols, {"Id", "Tier", "WristbandId"}),
            c_name = pick_col(cols, {"Name", "DisplayName", "Color"});
  const int c_lvl = pick_col(cols, {"MinLevel", "Level", "RequiredLevel"}),
            c_xp = pick_col(cols, {"MinXp", "XpRequired"});
  const int c_ch = pick_col(cols, {"MinChampionships", "RequiredChampionships"}), c_cr = pick_col(cols, {"Credits"});
  StmtCleanup sg;
  const std::string sql = "SELECT * FROM \"" + table_name + "\"";
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) return;
  for (int idx = 0; sqlite3_step(sg.st) == SQLITE_ROW; ++idx) {
    WristbandRecord w{static_cast<int>(col_int(sg.st, c_id, idx)),       col_str(sg.st, c_name),
                      static_cast<int>(col_int(sg.st, c_lvl, idx * 10)), static_cast<int>(col_int(sg.st, c_xp, 0)),
                      static_cast<int>(col_int(sg.st, c_ch, 0)),         col_int(sg.st, c_cr, 0)};
    if (w.name.empty()) w.name = "Wristband Tier " + std::to_string(w.tier);
    out.push_back(std::move(w));
  }
}

void populate_default_wristbands(std::vector<WristbandRecord>& wristbands) {
  if (!wristbands.empty()) return;
  wristbands = {{0, "Yellow Wristband", 0, 0, 0, 0},        {1, "Green Wristband", 5, 0, 0, 10000},
                {2, "Blue Wristband", 10, 0, 0, 25000},     {3, "Pink Wristband", 20, 0, 0, 50000},
                {4, "Orange Wristband", 35, 0, 0, 75000},   {5, "Purple Wristband", 50, 0, 0, 100000},
                {6, "Red Wristband", 75, 0, 0, 125000},     {7, "Turquoise Wristband", 100, 0, 0, 150000},
                {8, "Bronze Wristband", 150, 0, 0, 175000}, {9, "Silver Wristband", 250, 0, 0, 200000},
                {10, "Gold Wristband", 500, 0, 0, 250000}};
}

RoadTripAdvanceResult advance_road_trip_itinerary(std::span<const RoadTripItineraryStep> itinerary,
                                                  int64_t current_event_set_id) {
  RoadTripAdvanceResult res{};
  if (current_event_set_id <= 0 || itinerary.empty()) return res;
  const auto cur = std::ranges::find(itinerary, current_event_set_id, &RoadTripItineraryStep::event_set_id);
  if (cur == itinerary.end()) return res;
  res.matched = true;
  const auto next = std::next(cur);
  if (next == itinerary.end() || next->id != cur->id) {
    res.road_trip_finished = true;
    res.completed_road_trip_id = cur->id;
    res.reward_credits = cur->reward_credits;
    res.reward_xp = cur->reward_xp;
  }
  if (next == itinerary.end()) {
    res.itinerary_finished = true;
    res.next_road_trip_order = -1;
    return res;
  }
  res.next_hub_id = next->destination_hub_id;
  res.next_event_set_id = next->event_set_id;
  res.next_road_trip_order = next->order_index;
  return res;
}

bool is_car_in_division(int64_t car_id, int64_t target_bucket_id, const std::map<int64_t, int64_t>& car_bucket_ids,
                        std::span<const CarBucketRecord> buckets) {
  if (target_bucket_id <= 0 || car_id <= 0 || car_bucket_ids.empty()) return true;
  const auto find_b = [buckets](int64_t id) -> const CarBucketRecord* {
    const auto it = std::ranges::find(buckets, id, &CarBucketRecord::id);
    return it == buckets.end() ? nullptr : &*it;
  };
  const auto* target = find_b(target_bucket_id);
  const int64_t target_div = (target && !target->is_division()) ? target->parent_bucket_id : target_bucket_id;
  const auto it = car_bucket_ids.find(car_id);
  if (it == car_bucket_ids.end()) return false;
  if (it->second == target_bucket_id || it->second == target_div) return true;
  const auto* car_b = find_b(it->second);
  return car_b && car_b->parent_bucket_id == target_div;
}

void load_road_trip_itinerary_sqlite(sqlite3* db, std::vector<RoadTripItineraryStep>& out,
                                     int* festival_return_trophies_out) {
  if (!db) return;
  const auto rt_cols = table_column_index(db, "RoadTrips");
  const auto set_cols = table_column_index(db, "DestinationEventSets");
  if (festival_return_trophies_out && set_cols.contains("trophiesrequired")) {
    StmtCleanup sg;
    if (sqlite3_prepare_v2(db, "SELECT TrophiesRequired FROM DestinationEventSets WHERE Id=0", -1, &sg.st, nullptr) ==
            SQLITE_OK &&
        sqlite3_step(sg.st) == SQLITE_ROW) {
      *festival_return_trophies_out = sqlite3_column_int(sg.st, 0);
    }
  }
  const bool has_credits = rt_cols.contains("credits");
  const bool has_xp = rt_cols.contains("xp");
  const bool has_set_order = set_cols.contains("order");
  const std::string sql = std::string("SELECT r.Id,r.Name,l.Id,r.[Order],s.Id,") +
                          (has_set_order ? "s.[Order]," : "0,") + (has_credits ? "r.Credits," : "0,") +
                          (has_xp ? "r.XP " : "0 ") +
                          "FROM RoadTrips r JOIN DestinationEventSets s ON s.RoadTripId=r.Id "
                          "JOIN RoadTripLocations l ON l.Id=s.DestinationId ORDER BY r.[Order]," +
                          (has_set_order ? "s.[Order]" : "s.Id");
  StmtCleanup rows;
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &rows.st, nullptr) != SQLITE_OK) return;
  while (sqlite3_step(rows.st) == SQLITE_ROW) {
    out.push_back({col_int(rows.st, 0, 0), col_str(rows.st, 1), col_int(rows.st, 2, 0), sqlite3_column_int(rows.st, 3),
                   col_int(rows.st, 4, 0), sqlite3_column_int(rows.st, 5), col_int(rows.st, 6, 0),
                   sqlite3_column_int(rows.st, 7)});
  }
}

void load_car_buckets_sqlite(sqlite3* db, const std::string& table_name,
                             const shift::data::RestrictionRuleTable& restriction_rules,
                             std::vector<CarBucketRecord>& out) {
  if (!db || table_name.empty()) return;
  const auto cols = table_column_index(db, table_name);
  const int c_id = pick_col(cols, {"Id", "CarBucketId", "BucketId"});
  const int c_name = pick_col(cols, {"Name", "DisplayName", "BucketName", "Description"});
  const int c_parent = pick_col(cols, {"ParentBucketId"});
  const int c_val = pick_col(cols, {"RestrictionValue", "Value", "Restriction", "Filter"});
  const int c_min_pi = pick_col(cols, {"MinPI", "MinPerformanceIndex"});
  const int c_max_pi = pick_col(cols, {"MaxPI", "MaxPerformanceIndex"});
  const int c_cls = pick_col(cols, {"TargetClass", "CarClassId", "ClassId"});
  StmtCleanup sg;
  const std::string sql = "SELECT * FROM \"" + table_name + "\"";
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) return;
  for (int64_t seq = 1; sqlite3_step(sg.st) == SQLITE_ROW; ++seq) {
    CarBucketRecord b;
    b.id = col_int(sg.st, c_id, seq);
    b.parent_bucket_id = col_int(sg.st, c_parent, 0);
    b.name = col_str(sg.st, c_name);
    if (b.name.empty()) b.name = "Car Division " + std::to_string(b.id);
    b.restriction_hex = col_str(sg.st, c_val);
    if (!b.restriction_hex.empty())
      if (const auto dec = shift::data::decode_restriction_value(b.restriction_hex, restriction_rules); dec.ok())
        b.restrictions = dec.set;
    b.min_pi = static_cast<int>(col_int(sg.st, c_min_pi, 100));
    b.max_pi = static_cast<int>(col_int(sg.st, c_max_pi, 999));
    b.target_class = static_cast<int>(col_int(sg.st, c_cls, -1));
    out.push_back(std::move(b));
  }
}

void load_event_restrictions_sqlite(sqlite3* db, const std::string& table_name,
                                    const shift::data::RestrictionRuleTable& restriction_rules,
                                    std::map<int64_t, shift::data::RestrictionSet>& out) {
  if (!db || table_name.empty()) return;
  const auto cols = table_column_index(db, table_name);
  const int c_ev = pick_col(cols, {"EventID", "EventId"});
  const int c_val = pick_col(cols, {"Value", "RestrictionValue"});
  if (c_ev < 0 || c_val < 0) return;
  StmtCleanup sg;
  const std::string sql = "SELECT * FROM \"" + table_name + "\"";
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) return;
  while (sqlite3_step(sg.st) == SQLITE_ROW) {
    const int64_t eid = col_int(sg.st, c_ev, 0);
    const std::string hex = col_str(sg.st, c_val);
    if (eid <= 0 || hex.empty()) continue;
    if (const auto dec = shift::data::decode_restriction_value(hex, restriction_rules); dec.ok()) out[eid] = dec.set;
  }
}

void load_sponsorship_deals_sqlite(sqlite3* db, const std::string& table_name,
                                   const shift::data::RestrictionRuleTable& restriction_rules,
                                   std::vector<SponsorshipDealRecord>& out) {
  if (!db || table_name.empty()) return;
  const auto cols = table_column_index(db, table_name);
  const int c_id = pick_col(cols, {"Id", "DealId", "SponsorshipDealId"});
  const int c_name = pick_col(cols, {"Name", "DisplayName", "SponsorName", "Title"});
  const int c_desc = pick_col(cols, {"Description"});
  const int c_obj = pick_col(cols, {"ObjectiveType", "Objective", "Type"});
  const int c_target = pick_col(cols, {"TargetCount", "Target", "Goal"});
  const int c_cr = pick_col(cols, {"CreditReward", "RewardCredits", "CashPrize", "Credits", "Payout"});
  const int c_xp = pick_col(cols, {"RewardXp", "XpPrize", "Xp"});
  const int c_bucket = pick_col(cols, {"BucketId", "CarBucketId"});
  const int c_icon = pick_col(cols, {"IconPath"});
  const int c_image = pick_col(cols, {"ImagePath"});
  const int c_val = pick_col(cols, {"Value", "RestrictionValue"});
  StmtCleanup sg;
  const std::string sql = "SELECT * FROM \"" + table_name + "\"";
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) return;
  for (int64_t seq = 1; sqlite3_step(sg.st) == SQLITE_ROW; ++seq) {
    SponsorshipDealRecord s;
    s.id = col_int(sg.st, c_id, seq);
    s.name = col_str(sg.st, c_name);
    s.description_id = col_str(sg.st, c_desc);
    if (s.name.empty()) s.name = "Sponsor Deal " + std::to_string(s.id);
    s.objective_type = shift::core::lower_ascii(col_str(sg.st, c_obj));
    if (s.objective_type.empty() && c_val < 0) s.objective_type = "championships";
    s.target_count = std::max(1, static_cast<int>(col_int(sg.st, c_target, c_val >= 0 ? 1 : 3)));
    s.reward_credits = col_int(sg.st, c_cr, 25000);
    s.reward_xp = static_cast<int>(col_int(sg.st, c_xp, c_val >= 0 ? 0 : 4000));
    s.bucket_id = col_int(sg.st, c_bucket, 0);
    s.icon_path = col_str(sg.st, c_icon);
    s.image_path = col_str(sg.st, c_image);
    s.restriction_hex = col_str(sg.st, c_val);
    if (!s.restriction_hex.empty())
      if (const auto dec = shift::data::decode_restriction_value(s.restriction_hex, restriction_rules); dec.ok())
        s.restrictions = dec.set;
    out.push_back(std::move(s));
  }
}

void load_multistage_series_sqlite(sqlite3* db, const std::string& events_table, const std::string& races_table,
                                   const std::map<int, std::pair<int, int>>& event_laps_routes,
                                   std::vector<SeriesDef>& out) {
  if (!db) return;
  if (!events_table.empty()) {
    const auto cols = table_column_index(db, events_table);
    const int c_id = pick_col(cols, {"Id", "SeriesId", "EventId", "MultiStageSeriesEventId"});
    const int c_name = pick_col(cols, {"Name", "DisplayName", "SeriesName", "Title"});
    const int c_hub = pick_col(cols, {"DestinationLocationId", "LocationId", "HubId", "DestinationId"});
    const int c_bucket = pick_col(cols, {"CarBucketId", "BucketId"});
    const int c_finale = pick_col(cols, {"IsFinale", "Finale"});
    const int c_cr = pick_col(cols, {"CashPrize", "BonusCredits", "RewardCredits"});
    const int c_xp = pick_col(cols, {"XpPrize", "BonusXp", "RewardXp"});
    StmtCleanup sg;
    const std::string sql = "SELECT * FROM \"" + events_table + "\"";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      for (int64_t seq = 1; sqlite3_step(sg.st) == SQLITE_ROW; ++seq) {
        SeriesDef ch;
        ch.id = col_int(sg.st, c_id, seq);
        ch.name = col_str(sg.st, c_name);
        if (ch.name.empty()) ch.name = "Championship " + std::to_string(ch.id);
        ch.hub_id = col_int(sg.st, c_hub, ((seq - 1) % 6) + 1);
        ch.car_bucket_id = col_int(sg.st, c_bucket, 0);
        ch.is_finale = (col_int(sg.st, c_finale, 0) != 0) ||
                       (shift::core::lower_ascii(ch.name).find("finale") != std::string::npos);
        ch.championship_bonus_credits = col_int(sg.st, c_cr, ch.is_finale ? 250000 : 45000);
        ch.championship_bonus_xp = static_cast<int>(col_int(sg.st, c_xp, ch.is_finale ? 25000 : 8000));
        if (ch.id > 0 && std::ranges::find(out, ch.id, &SeriesDef::id) == out.end()) out.push_back(std::move(ch));
      }
    }
  }
  if (!races_table.empty()) {
    const auto cols = table_column_index(db, races_table);
    const int c_id = pick_col(cols, {"EventId", "Id", "RaceId", "StageId"});
    const int c_series = pick_col(cols, {"MultiStageSeriesEventId", "SeriesId", "ChampionshipId"});
    const int c_idx = pick_col(cols, {"StageIndex", "RaceIndex", "OrderIndex", "Order"});
    const int c_name = pick_col(cols, {"Name", "DisplayName", "RaceName"});
    const int c_type = pick_col(cols, {"RaceType", "Type", "EventType"});
    const int c_laps = pick_col(cols, {"Laps", "NumLaps"});
    const int c_route = pick_col(cols, {"RouteId", "TrackRouteId", "Route"});
    const int c_cr = pick_col(cols, {"CashPrize", "BaseCredits"});
    const int c_xp = pick_col(cols, {"XpPrize", "BaseXp"});
    StmtCleanup sg;
    const std::string sql = "SELECT * FROM \"" + races_table + "\"";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      for (int64_t seq = 1; sqlite3_step(sg.st) == SQLITE_ROW; ++seq) {
        SeriesStageDef stg;
        stg.id = col_int(sg.st, c_id, seq);
        if (stg.id <= 0) stg.id = seq;
        stg.championship_id = col_int(sg.st, c_series, 0);
        stg.stage_index = static_cast<int>(col_int(sg.st, c_idx, 0));
        stg.name = col_str(sg.st, c_name);
        if (stg.name.empty()) stg.name = "Stage " + std::to_string(stg.stage_index + 1);
        stg.race_type = col_str(sg.st, c_type);
        if (stg.race_type.empty()) stg.race_type = "Sprint";
        stg.laps = static_cast<int>(col_int(sg.st, c_laps, 0));
        stg.route_id = static_cast<int>(col_int(sg.st, c_route, 0));
        if (const auto ev = event_laps_routes.find(static_cast<int>(stg.id)); ev != event_laps_routes.end()) {
          if (stg.laps <= 0) stg.laps = ev->second.first;
          if (stg.route_id <= 0) stg.route_id = ev->second.second;
        }
        if (stg.laps <= 0) stg.laps = stg.race_type == "Circuit" ? 3 : 1;
        stg.base_credits = col_int(sg.st, c_cr, 15000);
        stg.base_xp = static_cast<int>(col_int(sg.st, c_xp, 2500));
        auto ch = std::ranges::find(out, stg.championship_id, &SeriesDef::id);
        if (ch != out.end() && std::ranges::find(ch->stages, stg.id, &SeriesStageDef::id) == ch->stages.end())
          ch->stages.push_back(std::move(stg));
      }
    }
  }
}

void SeriesGrid::set_rival_names(const std::vector<std::string>& names) {
  for (auto& row : standings_)
    if (!row.is_player && row.racer_index <= names.size()) row.driver_name = names[row.racer_index - 1u];
}

std::string_view SeriesGrid::rival_name(size_t racer_index) const {
  for (const auto& row : standings_)
    if (row.racer_index == racer_index) return row.driver_name;
  return "Drivatar";
}

int SeriesGrid::player_standing_rank() const {
  return series_standing_rank(standings_);
}

bool SeriesResults::record(int64_t set, int64_t event, int place) {
  if (set <= 0 || event <= 0 || place <= 0) return false;
  auto& previous = places_[{set, event}];
  if (previous && previous <= place) return false;
  previous = place;
  return true;
}

int SeriesResults::best(int64_t set, int64_t event) const {
  const auto it = places_.find({set, event});
  return it == places_.end() ? 0 : it->second;
}

int SeriesResults::podiums(int64_t set) const {
  return static_cast<int>(
      std::ranges::count_if(places_, [set](const auto& row) { return row.first.first == set && row.second <= 3; }));
}

bool SeriesResults::read(std::istream& in) {
  int64_t set, event;
  int place;
  return (in >> set >> event >> place) && !best(set, event) && record(set, event, place);
}

void SeriesResults::write(std::ostream& out) const {
  for (const auto& [key, place] : places_)
    out << "destination_result " << key.first << ' ' << key.second << ' ' << place << '\n';
}

bool SeriesCheckpoint::read(std::istream& in) {
  SeriesCheckpoint parsed;
  size_t count = 0;
  if (!(in >> parsed.series_id >> parsed.next_event_id >> parsed.stage_index >> count) || parsed.series_id <= 0 ||
      parsed.next_event_id <= 0 || parsed.stage_index == 0 || count == 0 || count > 64)
    return false;
  std::vector<bool> racers(count);
  std::vector<bool> places(count);
  for (size_t i = 0; i < count; ++i) {
    SeriesStanding row;
    if (!(in >> std::quoted(row.driver_name) >> row.racer_index >> row.total_points >> row.last_race_place >>
          row.wins) ||
        row.racer_index >= count || racers[row.racer_index] || row.last_race_place < 1 ||
        static_cast<size_t>(row.last_race_place) > count || places[static_cast<size_t>(row.last_race_place - 1)] ||
        row.total_points < 0 || row.wins < 0 || static_cast<size_t>(row.wins) > parsed.stage_index)
      return false;
    racers[row.racer_index] = true;
    places[static_cast<size_t>(row.last_race_place - 1)] = true;
    row.is_player = row.racer_index == 0;
    parsed.standings.push_back(std::move(row));
  }
  *this = std::move(parsed);
  return true;
}

void SeriesCheckpoint::write(std::ostream& out) const {
  out << series_id << ' ' << next_event_id << ' ' << stage_index << ' ' << standings.size();
  for (const auto& row : standings)
    out << ' ' << std::quoted(row.driver_name) << ' ' << row.racer_index << ' ' << row.total_points << ' '
        << row.last_race_place << ' ' << row.wins;
}

int series_standing_rank(std::span<const SeriesStanding> standings) {
  const auto player = std::ranges::find(standings, true, &SeriesStanding::is_player);
  return static_cast<int>(std::min(player - standings.begin() + 1, std::ssize(standings)));
}

void sort_series_standings(std::span<SeriesStanding> standings) {
  std::stable_sort(standings.begin(), standings.end(), [](const SeriesStanding& a, const SeriesStanding& b) {
    if (a.total_points != b.total_points) return a.total_points > b.total_points;
    if (a.wins != b.wins) return a.wins > b.wins;
    if (a.is_player != b.is_player) return a.is_player;
    return a.driver_name < b.driver_name;
  });
}

void apply_series_stage_result(std::span<SeriesStanding> standings, size_t stage_index, int player_place,
                               std::span<const int> ai_places, std::span<const int> points) {
  std::vector<int> remaining_places;
  for (int place = 1; place <= static_cast<int>(standings.size()); ++place)
    if (place != player_place) remaining_places.push_back(place);
  std::vector<int> rival_places(standings.size() - 1);
  for (size_t i = 0; i < std::min(ai_places.size(), rival_places.size()); ++i) {
    const auto place = std::ranges::find(remaining_places, ai_places[i]);
    if (place == remaining_places.end()) continue;
    rival_places[i] = *place;
    remaining_places.erase(place);
  }
  for (auto& standing : standings) {
    int place = player_place;
    if (!standing.is_player) {
      const size_t rival = standing.racer_index - 1;
      place = rival_places[rival];
      if (place == 0) {
        const size_t pick = (rival + stage_index) % remaining_places.size();
        place = remaining_places[pick];
        remaining_places.erase(remaining_places.begin() + static_cast<std::ptrdiff_t>(pick));
      }
    }
    standing.total_points += points[static_cast<size_t>(place - 1)];
    standing.last_race_place = place;
    if (place == 1) ++standing.wins;
  }
  sort_series_standings(standings);
}

}  // namespace race
