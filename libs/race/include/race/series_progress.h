#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "data/event_restrictions.h"

struct sqlite3;

namespace race {

struct RoadTripItineraryStep {
  int64_t id = 0;
  std::string name;
  int64_t destination_hub_id = 0;
  int order_index = 0;
  int64_t event_set_id = 0;
  int set_order = 0;
  int64_t reward_credits = 0;
  int reward_xp = 0;
};

struct RoadTripAdvanceResult {
  bool matched = false;
  bool road_trip_finished = false;
  bool itinerary_finished = false;
  int64_t completed_road_trip_id = 0;
  int64_t reward_credits = 0;
  int reward_xp = 0;
  int64_t next_hub_id = 0;
  int64_t next_event_set_id = 0;
  int next_road_trip_order = -1;
};

struct CarBucketRecord {
  int64_t id = 0;
  std::string name;
  std::string restriction_hex;
  shift::data::RestrictionSet restrictions;
  int min_pi = 100;
  int max_pi = 999;
  int target_class = -1;  // <0: any class
  int64_t parent_bucket_id = 0;
  bool is_division() const { return parent_bucket_id == 0; }
};

struct SeriesStageDef {
  int64_t id = 0;
  int64_t championship_id = 0;
  int stage_index = 0;
  std::string name;
  std::string race_type = "Sprint";  // Circuit, Sprint, CrossCountry, Street
  int laps = 3;
  int route_id = 0;
  std::string owt_vpath;
  std::vector<std::array<double, 3>> waypoints;
  int64_t base_credits = 15000;
  int base_xp = 2500;
  std::string ticket_image_key{};
  bool point_to_point = false;
  bool distance_award = false;
  int64_t sponsorship_deal_id = 0;
};

struct SeriesDef {
  int64_t id = 0;
  int64_t hub_id = 0;
  int64_t car_bucket_id = 0;
  std::string name;
  bool is_finale = false;
  std::vector<SeriesStageDef> stages;
  int64_t championship_bonus_credits = 45000;
  int championship_bonus_xp = 8000;
  int64_t destination_event_set_id = 0;
  int trophies_required = 0;
};

struct SponsorshipDealRecord {
  int64_t id = 0;
  std::string name;
  std::string objective_type;  // legacy synthetic fallback objective type
  int target_count = 1;
  int64_t reward_credits = 20000;
  int reward_xp = 3000;
  int64_t bucket_id = 0;
  std::string description_id;
  std::string icon_path;
  std::string image_path;
  std::string restriction_hex;
  shift::data::RestrictionSet restrictions;
};

enum class PerkEffect : uint8_t {
  kNone = 0,
  kFastTravelAnywhere,
  kUpgradeDiscount,
  kAutoshowDiscount,
  kXpBonus,
  kCreditsBonus,
  kSkillMultiplierCap,
  kCarMeetBonus,
  kSkillChainSpeed,
  kWristbandBonus,
  kSponsorBonus,
  kDifficultyBonus,
  kGridBoost,
  kSkillChainGrace,
  kBountyBonus,
  kChallengeBonus,
  kExplorationBonus,
  kMultiplayerModeBonus,
};

struct PerkRecord {
  int id = 0;   // 0..24 (SlotId)
  int row = 0;  // 0..4
  int col = 0;  // 0..4
  std::string key;
  std::string name;
  std::string description;
  int skill_point_cost = 1;
  bool unlocked_by_default = false;
  PerkEffect effect = PerkEffect::kNone;
  double effect_value = 0.0;
  std::string display_name_id;
  std::string large_icon;
  std::string modifier_unit;
  double description_modifier = 0.0;
  int modifier_digits = 0;
  int db_id = -1;
  std::string perk_type;
};

struct WristbandRecord {
  int tier = 0;
  std::string name;
  int min_level = 0;
  int min_xp = 0;
  int min_championships = 0;
  int64_t bonus_credits = 0;
};

void classify_perk_record(PerkRecord& perk);
void load_perks_sqlite(sqlite3* db, const std::string& perks_table, const std::string& default_unlock_table,
                       std::vector<PerkRecord>& out);
void populate_default_perks_grid(std::vector<PerkRecord>& perks);
void load_wristbands_sqlite(sqlite3* db, const std::string& table_name, std::vector<WristbandRecord>& out);
void populate_default_wristbands(std::vector<WristbandRecord>& wristbands);

void load_sponsorship_deals_sqlite(sqlite3* db, const std::string& table_name,
                                   const shift::data::RestrictionRuleTable& restriction_rules,
                                   std::vector<SponsorshipDealRecord>& out);

void load_multistage_series_sqlite(sqlite3* db, const std::string& events_table, const std::string& races_table,
                                   const std::map<int, std::pair<int, int>>& event_laps_routes,
                                   std::vector<SeriesDef>& out);

RoadTripAdvanceResult advance_road_trip_itinerary(std::span<const RoadTripItineraryStep> itinerary,
                                                  int64_t current_event_set_id);

bool is_car_in_division(int64_t car_id, int64_t target_bucket_id, const std::map<int64_t, int64_t>& car_bucket_ids,
                        std::span<const CarBucketRecord> buckets);

void load_road_trip_itinerary_sqlite(sqlite3* db, std::vector<RoadTripItineraryStep>& out,
                                     int* festival_return_trophies_out = nullptr);

void load_car_buckets_sqlite(sqlite3* db, const std::string& table_name,
                             const shift::data::RestrictionRuleTable& restriction_rules,
                             std::vector<CarBucketRecord>& out);

void load_event_restrictions_sqlite(sqlite3* db, const std::string& table_name,
                                    const shift::data::RestrictionRuleTable& restriction_rules,
                                    std::map<int64_t, shift::data::RestrictionSet>& out);

// Personal bests belong to an event set, independent of the current grid or selected division.
class SeriesResults {
 public:
  bool record(int64_t set, int64_t event, int place);
  int best(int64_t set, int64_t event) const;
  int podiums(int64_t set) const;
  bool read(std::istream& in);
  void write(std::ostream& out) const;

  // Consider only events present in the current catalog. Try unplayed races before retries.
  template <class Series>
  size_t next(const Series& series, size_t start = 0) const {
    const size_t count = series.stages.size();
    size_t unplayed = count, retry = count;
    int trophies = 0;
    for (size_t offset = 0; offset < count; ++offset) {
      const size_t index = (start + offset) % count;
      const int place = best(series.destination_event_set_id, series.stages[index].id);
      if (!place && unplayed == count) unplayed = index;
      if (place > 3 && retry == count) retry = index;
      if (place > 0 && place <= 3) ++trophies;
    }
    if (trophies >= series.trophies_required) return count;
    return unplayed < count ? unplayed : retry;
  }

 private:
  std::map<std::pair<int64_t, int64_t>, int> places_;
};

struct SeriesStanding {
  std::string driver_name;
  bool is_player = false;
  int total_points = 0;
  int last_race_place = 0;
  int wins = 0;
  size_t racer_index = 0;
};

class SeriesGrid {
 public:
  const std::vector<SeriesStanding>& standings() const { return standings_; }
  void set_rival_names(const std::vector<std::string>& names);
  std::string_view rival_name(size_t racer_index) const;
  int player_standing_rank() const;

 protected:
  std::vector<SeriesStanding> standings_;
};

struct SeriesCheckpoint {
  int64_t series_id = 0;
  int64_t next_event_id = 0;
  size_t stage_index = 0;
  std::vector<SeriesStanding> standings;

  bool read(std::istream& in);
  void write(std::ostream& out) const;
};

int series_standing_rank(std::span<const SeriesStanding> standings);
void sort_series_standings(std::span<SeriesStanding> standings);
void apply_series_stage_result(std::span<SeriesStanding> standings, size_t stage_index, int player_place,
                               std::span<const int> ai_places, std::span<const int> points);

}  // namespace race
