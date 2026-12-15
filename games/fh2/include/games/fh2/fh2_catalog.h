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
#include "race/open_world_activities.h"
#include "race/rewards.h"
#include "race/series_progress.h"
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

using Fh2RoadTripDef = race::RoadTripItineraryStep;
using Fh2CarBucketDef = race::CarBucketRecord;
using Fh2RaceStageDef = race::SeriesStageDef;
using Fh2ChampionshipDef = race::SeriesDef;

using Fh2PerkEffect = race::PerkEffect;
using Fh2PerkDef = race::PerkRecord;
using Fh2WristbandDef = race::WristbandRecord;
using Fh2SponsorshipDealDef = race::SponsorshipDealRecord;

using Fh2BucketListObjective = race::BucketListObjective;
using Fh2BucketListDef = race::BucketListRecord;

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
  int credit_value = 0;  // Economy.xml Flyer_Credit_Tiers (1000 / 5000 / 10000)
};

using Fh2BarnFindDef = race::BarnFindRecord;

struct Fh2GameObjPlacement {
  std::string gameplay_id;
  std::array<double, 3> position{0.0, 0.0, 0.0};
  double yaw_rad = 0.0;
};

enum class Fh2RoadTripEventType {
  kUnknown = -1,
  kCareerRace = 0,
  kRoadTrip = 1,
  kShowcase = 2,
  kFinale = 3,
  kHeats = 4,
  kSumoSpecial = 5,
};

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
  int64_t sponsorship_deal_id = 0;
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
  int64_t destination_event_set_id = 0;
  int itinerary_destination_order = 0;
  int track_id = 0;
  int route_id = 0;
  int route_length_m = 0;
  int64_t player_car_id = 0;
  std::string player_car_media;
  int64_t reward_car_id = 0;
  int reward_car_class = 0;
  double reward_car_pi = 0.52;
  int reward_color_index = 1;
  int reward_min_finish_place = 1;
};

// Applies canonical retail FH2 showcase metadata (slug, title, hub, route, prize car) to `spec`.
void apply_fh2_showcase_metadata(Fh2ShowcaseSpec& spec);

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
  std::map<int64_t, shift::data::RestrictionSet> event_restrictions;
  int festival_return_trophies_required = 0;
  int opening_heat_event_id = 0;
  std::vector<Fh2ChampionshipDef> championships;
  race::ProgressionTables levels;
  race::OfflineEconomy economy;
  std::vector<Fh2PerkDef> perks;
  std::vector<Fh2WristbandDef> wristbands;
  std::vector<Fh2SponsorshipDealDef> sponsorship_deals;
  std::vector<Fh2BucketListDef> bucket_lists;
  std::vector<Fh2BonusBoardDef> bonus_boards;
  std::vector<Fh2BarnFindDef> barn_finds;
  race::BarnFindTuning barn_find_tuning;
  std::map<int64_t, std::string> car_media_by_id;
  std::vector<Fh2ShowcaseSpec> showcases;
  std::vector<Fh2CarChallengeEntry> car_challenges;
  std::vector<Fh2EventTriggerDef> event_triggers;
  std::map<std::string, Fh2GameObjPlacement> game_objects;
  freeroam::SpeedActivitiesData speed_activities;
  freeroam::club::Locations named_locations;
  Fh2CatalogLoadStats stats;

  // Schema-adaptive load from mounted VFS (gamedb.slt + GameObjs.xml + Bucket_Challenges_StartEnd_Locations.xml
  // + airborne_challenges.xml + media/gamemodes.zip + media/carchallenges.zip).
  bool load_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string* error = nullptr);

  const Fh2DestinationHub* find_hub_by_id(int64_t id) const;
  const Fh2DestinationHub* find_hub_by_key(std::string_view key) const;
  const Fh2DestinationHub* find_nearby_hub_trigger(double x, double z, double speed_mph) const;
  const Fh2GameObjPlacement* find_game_obj(std::string_view gameplay_id) const;
  const freeroam::club::Location* find_destination_exit(std::string_view hub_key) const;
  const Fh2CarBucketDef* find_bucket(int64_t id) const;
  const Fh2CarBucketDef* find_car_division(int64_t car_id) const;
  bool is_car_in_division(int64_t car_id, int64_t bucket_id) const;
  const Fh2ChampionshipDef* find_championship(int64_t id) const;
  const Fh2ChampionshipDef* find_hub_championship(int64_t hub_id, int64_t car_id,
                                                  const std::set<int64_t>& completed_ids,
                                                  int64_t event_set_id = 0) const;
  const Fh2BucketListDef* find_bucket_list(int id) const;
  const Fh2BarnFindDef* find_barn_find(int id) const;
  const Fh2PerkDef* find_perk(int id) const;
  const Fh2SponsorshipDealDef* find_sponsorship_deal(int64_t id) const;
  const Fh2ShowcaseSpec* find_showcase_by_event_id(int event_id) const;

  static void set_active_catalog(const Fh2Catalog* cat);
  static const Fh2Catalog* active_catalog();
  static const Fh2Catalog& active_or_canonical();
};

namespace detail {
std::string normalize_hub_alias(std::string_view raw);
std::string humanize_id(std::string_view id, std::string_view prefix_label);
bool parse_gameobjs_xml(std::string_view xml, std::vector<Fh2GameObjPlacement>& all_out,
                        std::map<std::string, Fh2GameObjPlacement>& map_out);
void parse_destination_xml(std::string_view xml, const std::map<std::string, Fh2GameObjPlacement>& game_objects,
                           std::vector<Fh2DestinationHub>& hubs, std::vector<Fh2DestinationHub>& festival_triggers);
void extract_bonus_boards_from_gameobjs(const std::vector<Fh2GameObjPlacement>& objs,
                                        std::vector<Fh2BonusBoardDef>& out);
void extract_speed_activities_from_gameobjs(const std::vector<Fh2GameObjPlacement>& objs,
                                            freeroam::SpeedActivitiesData& out, size_t& traps_added,
                                            size_t& zones_added);
void apply_gameobjs_barn_finds(const std::vector<Fh2GameObjPlacement>& objs, std::vector<Fh2BarnFindDef>& barns,
                               size_t& barns_bound);
void apply_bucket_slot_and_gameobj_markers(const std::map<int, race::BucketListSlotTransform>& slots,
                                           const std::vector<Fh2GameObjPlacement>& objs,
                                           std::vector<Fh2BucketListDef>& out, size_t& transforms_parsed);
}  // namespace detail

}  // namespace shift::games::fh2
