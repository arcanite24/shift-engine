// Schema-adaptive catalog loader for Forza Horizon 2 (Xbox 360) open-world gameplay.
// Reads FH2 gamedb.slt tables via in-memory SQLite (PRAGMA table_info column discovery)
// and XML definitions from media/gamemodes.zip & media/carchallenges.zip via VFS,
// with rich canonical fallbacks for synthetic CI tests and partial disc layouts.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "data/event_restrictions.h"
#include "freeroam/club.h"
#include "freeroam/speed_zones.h"
#include "race/rewards.h"
#include "shift/vfs/vfs.h"

namespace shift::games::fh2 {

struct Fh2DestinationHub {
  int64_t id = 0;
  std::string key;
  std::string display_name;
  std::array<double, 3> position{0.0, 0.0, 0.0};
  double radius_m = 140.0;
  double hub_trigger_radius_m = 25.0;
  double hub_trigger_max_mph = 50.0;
  bool is_festival_central = false;
  int64_t road_trip_id = 0;
  std::vector<int64_t> event_ids;
  double area_trigger_max_mph = 0.0;
};

struct Fh2RoadTripDef {
  int64_t id = 0;
  std::string name;
  int64_t destination_hub_id = 0;
  int order_index = 0;
  int64_t event_set_id = 0;
};

struct Fh2CarBucketDef {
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

struct Fh2RaceStageDef {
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
};

struct Fh2ChampionshipDef {
  int64_t id = 0;
  int64_t hub_id = 0;
  int64_t car_bucket_id = 0;
  std::string name;
  bool is_finale = false;
  std::vector<Fh2RaceStageDef> stages;
  int64_t championship_bonus_credits = 45000;
  int championship_bonus_xp = 8000;
  int64_t destination_event_set_id = 0;
  int trophies_required = 0;
};

enum class Fh2PerkEffect : uint8_t {
  kNone = 0,
  kFastTravelAnywhere,
  kUpgradeDiscount,
  kAutoshowDiscount,
  kXpBonus,
  kCreditsBonus,
  kSkillMultiplierCap,
  kCarMeetBonus,
  kSkillChainSpeed,
};

struct Fh2PerkDef {
  int id = 0;   // 0..24
  int row = 0;  // 0..4
  int col = 0;  // 0..4
  std::string key;
  std::string name;
  std::string description;
  int skill_point_cost = 1;
  bool unlocked_by_default = false;
  Fh2PerkEffect effect = Fh2PerkEffect::kNone;
  double effect_value = 0.0;
  std::string display_name_id;
  std::string large_icon;
  std::string modifier_unit;
  double description_modifier = 0.0;
  int modifier_digits = 0;
};

struct Fh2WristbandDef {
  int tier = 0;  // 0..6
  std::string name;
  int min_level = 1;
  int min_xp = 0;
  int min_championships = 0;
};

struct Fh2SponsorshipDealDef {
  int64_t id = 0;
  std::string name;
  std::string objective_type;  // e.g. "championships", "bucket_lists", "skills", "h2h", "boards"
  int target_count = 1;
  int64_t reward_credits = 20000;
  int reward_xp = 3000;
};

enum class Fh2BucketListObjective : uint8_t {
  kSpeed = 0,
  kSkillScore,
  kTimeToDestination,
  kDrift,
  kNearMiss,
};

struct Fh2BucketListDef {
  int id = 0;  // 1..30
  std::string name;
  std::string hero_car_media;
  std::array<double, 3> start_pos{0.0, 0.0, 0.0};
  std::array<double, 3> end_pos{0.0, 0.0, 0.0};
  double start_yaw_rad = 0.0;
  double trigger_radius_m = 25.0;
  Fh2BucketListObjective objective = Fh2BucketListObjective::kSpeed;
  double target_value = 120.0;
  double time_limit_s = 120.0;
  int64_t reward_credits = 12000;
  int reward_xp = 2500;
};

enum class Fh2BonusBoardKind : uint8_t {
  kXp = 0,
  kFastTravel,
};

struct Fh2BonusBoardDef {
  int id = 0;  // 0..149
  std::string key;
  Fh2BonusBoardKind kind = Fh2BonusBoardKind::kXp;
  int xp_value = 5000;  // 0 for Fast Travel boards; 5000 / 10000 / 20000 for XP boards
  std::array<double, 3> position{0.0, 0.0, 0.0};
  double yaw_rad = 0.0;
};

struct Fh2BarnFindDef {
  int id = 0;  // 0..9
  std::string key;
  int64_t car_id = 0;
  std::string car_media;
  std::string car_name;
  std::array<double, 3> position{0.0, 0.0, 0.0};
  double yaw_rad = 0.0;
  std::array<double, 3> rumour_center{0.0, 0.0, 0.0};
  double rumour_radius_m = 250.0;
  double trigger_radius_m = 18.0;
  double restore_distance_m = 8000.0;
  double unlock_distance_m = 0.0;
};

struct Fh2GameObjPlacement {
  std::string gameplay_id;
  std::array<double, 3> position{0.0, 0.0, 0.0};
  double yaw_rad = 0.0;
};

enum class Fh2RoadTripEventType { kUnknown = -1, kCareerRace = 0, kShowcase = 2, kFinale = 3 };

struct Fh2EventTriggerDef {
  int event_id = 0;
  std::string event_name;
  int route_id = 0;
  int laps = 3;
  double tod_start_s = 0.0;
  std::array<double, 3> position{0.0, 0.0, 0.0};
  double radius_m = 0.0;
  double max_mph = 0.0;
  std::string ticket_image_key{};
  int64_t destination_event_set_id = 0;
  Fh2RoadTripEventType road_trip_event_type = Fh2RoadTripEventType::kUnknown;
  std::string_view map_activity_type{};
};

struct Fh2ShowcaseTimingCheckpoint {
  double time_s = 0.0;
  double spline_dist_to_next = 0.0;
  double additional_rb_offset = 0.0;
};

struct Fh2ShowcaseSpec {
  int event_id = 0;
  std::string slug;
  std::string title;
  std::string rival_vehicle;
  std::string hub;
  std::string ref_name;
  std::string pgeo_stem;
  std::string anim_in_race;
  std::string pilot_name_ids;
  std::string vehicle_name_ids;
  double in_race_anim_cross_start_time = 0.0;
  double in_race_anim_cross_finish_time = 0.0;
  double duration_s = 50.0;
  std::vector<Fh2ShowcaseTimingCheckpoint> timing_checkpoints;
};

// Parses retail media/tracks/anthem/airborne_challenges.xml into Fh2ShowcaseSpec entries.
bool parse_fh2_airborne_challenges_xml(std::string_view xml, std::vector<Fh2ShowcaseSpec>& out,
                                       std::string* error = nullptr);

struct Fh2CarChallengeEntry {
  int64_t car_id = 0;
  std::string car_media;
  std::string xml_member;
  std::vector<freeroam::club::Challenge> challenges;
};

struct Fh2CatalogLoadStats {
  bool used_db = false;
  bool used_gamemodes_zip = false;
  bool used_carchallenges_zip = false;
  bool used_gameobjs_xml = false;
  bool used_airborne_challenges_xml = false;
  size_t db_tables_found = 0;
  size_t xml_files_loaded = 0;
  size_t gameobjs_parsed = 0;
  size_t boards_from_gameobjs = 0;
  size_t barns_from_gameobjs = 0;
  size_t traps_from_gameobjs = 0;
  size_t zones_from_gameobjs = 0;
  size_t bucket_transforms_parsed = 0;
  std::vector<std::string> found_tables;
  std::vector<std::string> loaded_xmls;
};

struct Fh2Catalog {
  static constexpr std::array<double, 3> kFestivalHubAnchor{6169.00, 118.00, -5935.00};

  std::vector<Fh2DestinationHub> hubs;
  std::vector<Fh2DestinationHub> festival_hub_triggers;
  std::vector<Fh2RoadTripDef> road_trips;
  std::vector<Fh2CarBucketDef> car_buckets;
  std::map<int64_t, int64_t> car_bucket_ids;
  std::vector<Fh2ChampionshipDef> championships;
  race::ProgressionTables levels;
  race::OfflineEconomy economy;
  std::vector<Fh2PerkDef> perks;
  std::vector<Fh2WristbandDef> wristbands;
  std::vector<Fh2SponsorshipDealDef> sponsorship_deals;
  std::vector<Fh2BucketListDef> bucket_lists;
  std::vector<Fh2BonusBoardDef> bonus_boards;
  std::vector<Fh2BarnFindDef> barn_finds;
  std::vector<Fh2ShowcaseSpec> showcases;
  std::vector<Fh2CarChallengeEntry> car_challenges;
  std::vector<Fh2EventTriggerDef> event_triggers;
  std::map<std::string, Fh2GameObjPlacement> game_objects;
  freeroam::SpeedActivitiesData speed_activities;
  freeroam::club::Locations named_locations;
  Fh2CatalogLoadStats stats;

  // Schema-adaptive load from VFS (gamedb.slt + GameObjs.xml + Bucket_Challenges_StartEnd_Locations.xml
  // + airborne_challenges.xml + media/gamemodes.zip + media/carchallenges.zip),
  // automatically filling missing entries with canonical FH2 fallbacks.
  bool load_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string* error = nullptr);

  // Pure canonical FH2 catalog (6 hubs, 25 perks, 30 bucket lists, 150 bonus boards, 10 barn finds, 6 showcases).
  static Fh2Catalog make_canonical_fallback();

  // Ensures canonical FH2 counts/structures exist even when partial DB/XML data is mounted.
  void populate_canonical_fallbacks();

  const Fh2DestinationHub* find_hub_by_id(int64_t id) const;
  const Fh2DestinationHub* find_hub_by_key(std::string_view key) const;
  const Fh2DestinationHub* find_nearby_hub_trigger(double x, double z, double speed_mph) const;
  const Fh2GameObjPlacement* find_game_obj(std::string_view gameplay_id) const;
  const freeroam::club::Location* find_destination_exit(std::string_view hub_key) const;
  const Fh2CarBucketDef* find_bucket(int64_t id) const;
  const Fh2CarBucketDef* find_car_division(int64_t car_id) const;
  const Fh2ChampionshipDef* find_championship(int64_t id) const;
  const Fh2ChampionshipDef* find_hub_championship(int64_t hub_id, int64_t car_id,
                                                  const std::set<int64_t>& completed_ids,
                                                  int64_t event_set_id = 0) const;
  const Fh2BucketListDef* find_bucket_list(int id) const;
  const Fh2BarnFindDef* find_barn_find(int id) const;
  const Fh2PerkDef* find_perk(int id) const;
  const Fh2ShowcaseSpec* find_showcase_by_event_id(int event_id) const;

  static void set_active_catalog(const Fh2Catalog* cat);
  static const Fh2Catalog* active_catalog();
  static const Fh2Catalog& active_or_canonical();
};

}  // namespace shift::games::fh2
