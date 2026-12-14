// Shared ForzaTech 360 open-world activity loaders (Barn Finds & Bucket List).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

struct sqlite3;

namespace race {

struct NamedPlacement {
  std::array<double, 3> position{0.0, 0.0, 0.0};
  double yaw_rad = 0.0;
};

struct BarnFindTuning {
  double time_between_ticks_s = 300.0;
  double min_time_before_spawn_s = 15.0;
  double min_speed_before_spawn_mps = 8.9408;          // 20 mph
  double min_distance_before_next_spawn_m = 48280.32;  // 30 miles
  double time_prompt_on_screen_s = 8.0;
  double max_idle_time_s = 600.0;
};

struct BarnFindRecord {
  int id = 0;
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
  double trigger_max_mph = 50.0;
  std::string door_open_id;
  std::string door_closed_id;
  std::string fmv_vpath;
};

enum class BucketListObjective : uint8_t {
  kSpeed = 0,
  kSkillScore,
  kTimeToDestination,
  kDrift,
  kNearMiss,
};

struct BucketListRecord {
  int id = 0;
  std::string name;
  std::string hero_car_media;
  std::array<double, 3> start_pos{0.0, 0.0, 0.0};
  std::array<double, 3> end_pos{0.0, 0.0, 0.0};
  double start_yaw_rad = 0.0;
  double trigger_radius_m = 25.0;
  BucketListObjective objective = BucketListObjective::kSpeed;
  double target_value = 120.0;
  double time_limit_s = 120.0;
  int64_t reward_credits = 12000;
  int reward_xp = 2500;
  int slot_id = 0;
  int difficulty = 0;
  int64_t hero_car_id = 0;
  std::string activity_name;
  std::string target_object_id;
  double trigger_max_mph = 150.0;
  double discovery_radius_m = 50.0;
  int skill_type = 0;
  int skill_rank = 0;
  bool from_retail_mission = false;
};

struct BucketListSlotTransform {
  std::array<double, 3> start_pos{0.0, 0.0, 0.0};
  double start_yaw_rad = 0.0;
  bool has_start = false;
  std::array<double, 3> end_pos{0.0, 0.0, 0.0};
  bool has_end = false;
};

struct BucketListActivation {
  int slot_id = 0;
  std::string object_id;
  std::string activity_name;
  double trigger_radius_m = 15.0;
  double trigger_max_mph = 150.0;
  double discovery_radius_m = 50.0;
};

// Parses Activities/BarnFinds/* values from GlobalRegistry.xml.
bool parse_barn_find_tuning_xml(std::string_view xml, BarnFindTuning& out);

// Loads Data_Car (Id -> MediaName) map for resolving car references in activity tables/XMLs.
void load_car_media_map_sqlite(sqlite3* db, std::string_view car_table, std::map<int64_t, std::string>& out);

// Loads BarnfindCars (Ordinal joined with Data_Car, or legacy CarId/MediaName schemas).
bool load_barn_find_cars_sqlite(sqlite3* db, std::string_view barn_table,
                                const std::map<int64_t, std::string>& car_media_by_id,
                                std::vector<BarnFindRecord>& out);

// Parses retail <Activity type="ActivityBarnFind"> blocks (and legacy flat <BarnFind/> XML).
bool parse_barn_find_activities_xml(std::string_view xml, const std::map<std::string, NamedPlacement>& objects,
                                    const std::map<int64_t, std::string>& car_media_by_id,
                                    std::vector<BarnFindRecord>& barns);

// Extracts slot id (1..99) from bucket_list_slot_XX / blXX identifiers.
int parse_bucket_slot_id(std::string_view text);

// Parses <NamedTransform name='bucket_list_slot_XX_start1'> entries.
size_t parse_bucket_list_transforms_xml(std::string_view xml, std::map<int, BucketListSlotTransform>& slots);

// Parses <Activity type="ActivityBucketlistActivation" name="blXX"> entries.
size_t parse_bucket_list_activations_xml(std::string_view xml, std::map<int, BucketListActivation>& activations);

// Parses ActivityDestination / ActivityPRStunt / ActivitySkillMastery / ActivitySpeedStunt / ActivitySpeedZone XMLs.
size_t parse_bucket_list_mission_xml(std::string_view xml, const std::map<int64_t, std::string>& car_media_by_id,
                                     const std::map<int, BucketListSlotTransform>& slots,
                                     const std::map<int, BucketListActivation>& activations,
                                     const std::map<std::string, NamedPlacement>& target_objects, double cr_scalar,
                                     double xp_scalar, std::vector<BucketListRecord>& out);

}  // namespace race
