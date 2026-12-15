// FH2 Open-World Session Facade: integrates Catalog, Navigation/Drivatars, Road Trips,
// Multi-Stage Championships, Bucket Lists, Car Challenges, Perks/Wheelspins/Progression,
// Bonus Boards/Barn Finds/Speed Activities/Road Discovery, Car Meets, and Atomic Persistence.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "drive/vehicle.h"
#include "games/fh2/fh2_catalog.h"
#include "games/fh2/fh2_challenges.h"
#include "games/fh2/fh2_module.h"
#include "games/fh2/fh2_navigation.h"
#include "games/fh2/fh2_save.h"
#include "shift/vfs/vfs.h"

namespace shift::games::fh2 {

// Opening stages in career order.
enum class Fh2OpeningStage : uint8_t {
  kSplashIntros = 0,
  kPressStart,
  kToneVideo,
  kHuracanArrivalDrive,
  kStarterCarChoice,
  kRoadTripBriefing,
  kCompleted,
};

const char* to_string(Fh2OpeningStage stage);

struct Fh2StarterCarOption {
  std::string media_name;
  std::string display_name;
  std::string make_name;
  int year = 2000;
  int pi = 550;
  std::string class_letter = "B";
  int32_t car_id = 0;
};

class Fh2OpeningSequence {
 public:
  Fh2OpeningSequence();

  void reset();
  void mark_completed();

  Fh2OpeningStage stage() const { return stage_; }
  bool is_completed() const { return stage_ == Fh2OpeningStage::kCompleted; }
  std::string active_video_vpath() const;
  static std::string video_vpath_for_stage(Fh2OpeningStage stage);

  const std::string& cover_car_media() const { return cover_car_media_; }
  const std::vector<Fh2StarterCarOption>& starter_options() const { return starter_options_; }
  int selected_starter_index() const { return selected_starter_index_; }
  const Fh2StarterCarOption* selected_starter() const;

  bool advance_stage();
  bool select_starter_car(size_t idx, bool complete_immediately = true);

 private:
  Fh2OpeningStage stage_ = Fh2OpeningStage::kSplashIntros;
  std::string cover_car_media_ = "LAM_Huracan_15";
  std::vector<Fh2StarterCarOption> starter_options_;
  int selected_starter_index_ = -1;
};

// FH2-36 Forza Horizon 2 Presents Fast & Furious standalone campaign event.
struct Fh2FnfCampaignEvent {
  int index = 0;
  std::string title;
  std::string hero_car_media;
  std::string objective;
  int64_t reward_cr = 15000;
  bool completed = false;
};

std::vector<Fh2FnfCampaignEvent> build_fnf_campaign_events();

struct Fh2VehicleInput {
  std::array<double, 3> position{0.0, 0.0, 0.0};
  std::array<double, 3> velocity{0.0, 0.0, 0.0};
  double heading_rad = 0.0;
  double speed_mps = 0.0;
  int gear = 1;
  bool in_air = false;
  bool is_drifting = false;
  bool collided = false;
  bool off_road = false;
  int player_pi = 750;
  double skill_score_delta = 0.0;
  double drift_score_delta = 0.0;
  int near_miss_delta = 0;
  double skill_chain_score = 0.0;
};

struct Fh2HudSummary {
  int64_t credits = 0;
  int driver_xp = 0;
  int driver_level = 1;
  int wristband_tier = 0;
  std::string wristband_name;
  int skill_points = 0;
  int pending_wheelspins = 0;
  int perks_unlocked = 0;
  bool skill_song_active = false;

  std::string active_hub_name;
  bool road_trip_active = false;
  double road_trip_distance_m = 0.0;
  int hubs_visited = 0;
  int total_hubs = 6;
  int championships_completed = 0;
  bool finale_unlocked = false;
  bool finale_won = false;
  bool post_game_unlocked = false;

  bool championship_active = false;
  std::string active_championship_name;
  int active_stage_index = 0;
  int total_stages = 0;

  bool bucket_list_active = false;
  std::string active_bucket_list_name;
  double bucket_list_time_remaining_s = 0.0;
  int bucket_lists_completed = 0;
  int bucket_lists_total = 30;

  int bonus_boards_smashed = 0;
  int bonus_boards_total = 150;
  int fast_travel_boards_smashed = 0;
  int fast_travel_boards_total = 50;
  int64_t fast_travel_cost_cr = 10000;
  bool fast_travel_anywhere = false;
  int barns_found = 0;
  int barns_collected = 0;
  int barns_total = 10;
  int roads_discovered = 0;
  int roads_total = 0;
  std::string last_road_discovered_name;
  size_t speed_traps_completed = 0;
  size_t speed_zones_completed = 0;
  size_t speed_traps_cleared = 0;
  size_t speed_zones_cleared = 0;
  bool speed_zone_active = false;
  std::string active_speed_zone_name;
  double active_speed_zone_avg_kmh = 0.0;
  std::string last_speed_event_label;
  double last_speed_event_kmh = 0.0;
  bool last_speed_event_is_pb = false;
  int championship_trophies = 0;

  bool gps_active = false;
  double gps_distance_m = 0.0;
  std::string gps_destination;
  bool h2h_active = false;
  size_t active_traffic_count = 0;
  size_t active_drivatar_count = 0;

  bool in_car_meet = false;
  std::string car_meet_hub;

  Fh2OpeningStage opening_stage = Fh2OpeningStage::kCompleted;
  Fh2EditionKind edition = Fh2EditionKind::kBase;
  int fnf_events_completed = 0;
  int fnf_events_total = 0;
};

class Fh2OpenWorldSession {
 public:
  static constexpr const char* kPostFinalEventVideoVpath = "Media/ui/Videos/Anthem/PostFinalEvent.wmv";
  bool init(const shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& state_root,
            std::string* error = nullptr);

  void step(double dt, const drive::Vehicle& vehicle, bool skill_song_active = false,
            bool freeze_pose_tracking = false);
  void step(double dt, const drive::Vehicle& vehicle, double skill_score_delta, double drift_score_delta,
            int near_miss_delta = 0, bool off_road = false, bool skill_song_active = false,
            bool freeze_pose_tracking = false, double skill_chain_score = 0.0);
  void step(double dt, const Fh2VehicleInput& input, bool skill_song_active = false, bool freeze_pose_tracking = false);
  bool save(std::string* error = nullptr);
  Fh2SaveState export_save_state() const;
  const std::filesystem::path& state_root() const { return state_root_; }
  Fh2HudSummary hud_summary() const;
  // Opening sequence (FH2-21)
  void start_opening_sequence();
  bool select_starter_car(size_t idx, bool auto_start_road_trip = true);
  bool select_starter_car_with_id(size_t index, int32_t db_car_id, bool auto_start_road_trip = true);
  int first_road_trip_hub_index() const;
  bool has_loaded_save() const noexcept { return has_loaded_save_; }
  bool has_arrived_at_festival() const noexcept { return arrived_at_festival_; }
  void mark_arrived_at_festival() noexcept { arrived_at_festival_ = true; }
  bool has_seen_first_map_discovery() const noexcept { return seen_first_map_discovery_; }
  void mark_first_map_discovery_seen() noexcept { seen_first_map_discovery_ = true; }
  void set_active_car_media(std::string_view media) { active_car_media_ = media; }
  void set_active_hub(std::string_view hub_key) { active_hub_ = hub_key; }
  void set_active_paint_rgb(const std::array<float, 3>& rgb) noexcept { active_paint_rgb_ = rgb; }
  std::array<float, 3> active_paint_rgb() const noexcept { return active_paint_rgb_; }
  void set_tod_hour(float hr) noexcept { tod_hour_ = hr; }
  float saved_tod_hour() const noexcept { return tod_hour_; }
  void set_flow_stage(uint8_t stage) noexcept { flow_stage_ = stage; }
  uint8_t saved_flow_stage() const noexcept { return flow_stage_; }
  std::array<double, 3> saved_position() const noexcept { return last_pos_; }
  double saved_heading_rad() const noexcept { return last_heading_; }
  Fh2OpeningSequence& opening() { return opening_; }
  const Fh2OpeningSequence& opening() const { return opening_; }
  const std::string& active_car_media() const { return active_car_media_; }
  // Fast & Furious standalone campaign (FH2-36)
  Fh2EditionKind edition() const { return edition_; }
  const std::vector<Fh2FnfCampaignEvent>& fnf_events() const { return fnf_events_; }
  bool complete_fnf_event(int idx);
  size_t fnf_completed_count() const;
  bool fnf_campaign_completed() const;
  // Mode triggers
  bool start_road_trip(int hub_idx);
  size_t record_photo(const std::vector<int>& car_ids);
  bool start_bucket_list(int id);
  bool showcase_unlocked(int event_id) const;
  const Fh2ChampionshipDef* destination_championship(int64_t car_id) const;
  bool destination_event_available(const Fh2EventTriggerDef& event, const Fh2ChampionshipDef* series) const;
  bool showcase_completed(int event_id) const { return completed_showcases_.contains(event_id); }
  std::pair<int64_t, int> complete_showcase(int event_id, bool won, int64_t reward_cr, int reward_xp);
  bool start_championship(int64_t id, const Fh2CarEligibilityInput& player_car = {}, std::string* error = nullptr);
  Fh2StagePayout complete_championship_stage(int player_place, const std::vector<int>& ai_places = {},
                                             int difficulty_percent = 0, int64_t race_skill_points = 0,
                                             const shift::data::CarProperties* player_car_props = nullptr);
  bool advance_championship_stage();
  Fh2ChampionshipOutcome finalize_championship();
  bool start_head_to_head(uint32_t car_id = 0);
  bool enter_car_meet(std::string_view hub_key);
  void leave_car_meet();
  int64_t fast_travel_cost_cr() const;
  bool can_fast_travel(bool is_hub = false) const;
  bool fast_travel_to(const std::array<double, 3>& dest, bool is_hub = false, std::string* err = nullptr,
                      bool free = false);
  const std::vector<freeroam::SpeedActivityEvent>& last_speed_events() const { return last_speed_events_; }
  const std::vector<freeroam::RoadDiscoveredEvent>& last_road_events() const { return last_road_events_; }
  const traffic::GpsPromptEvent& last_gps_prompt() const { return last_gps_prompt_; }
  bool cancel_active_speed_zone();
  // Subsystem accessors
  const Fh2Catalog& catalog() const { return catalog_; }
  Fh2NavigationSystem& navigation() { return navigation_; }
  const Fh2NavigationSystem& navigation() const { return navigation_; }
  Fh2RoadTripDirector& road_trip() { return road_trip_; }
  const Fh2RoadTripDirector& road_trip() const { return road_trip_; }
  Fh2ChampionshipSession& championship() { return championship_; }
  const Fh2ChampionshipSession& championship() const { return championship_; }
  Fh2BucketListSession& bucket_list() { return bucket_list_; }
  const Fh2BucketListSession& bucket_list() const { return bucket_list_; }
  Fh2CarChallengeRunner& car_challenges() { return car_challenges_; }
  const Fh2CarChallengeRunner& car_challenges() const { return car_challenges_; }
  Fh2ProgressionSystem& progression() { return progression_; }
  const Fh2ProgressionSystem& progression() const { return progression_; }
  Fh2CollectiblesSystem& collectibles() { return collectibles_; }
  const Fh2CollectiblesSystem& collectibles() const { return collectibles_; }
  Fh2CarMeetManager& car_meets() { return car_meets_; }
  const Fh2CarMeetManager& car_meets() const { return car_meets_; }
  bool select_owned_car(int64_t car_id);
  garage::Garage& garage() { return garage_; }
  const garage::Garage& garage() const { return garage_; }
  std::map<int64_t, drive::MotorsportTuning>& car_tunes() { return car_tunes_; }
  const std::map<int64_t, drive::MotorsportTuning>& car_tunes() const { return car_tunes_; }
  bool initialized() const { return initialized_; }
  void set_external_traffic_host(bool enabled) noexcept { external_traffic_host_ = enabled; }
  bool external_traffic_host() const noexcept { return external_traffic_host_; }
  void set_external_traffic_counts(size_t traffic_count, size_t drivatar_count) noexcept {
    last_traffic_count_ = traffic_count;
    last_drivatar_count_ = drivatar_count;
  }

 private:
  void apply_save_state(const Fh2SaveState& state);
  void step_challenges(double dt, const Fh2VehicleInput& input);
  bool initialized_ = false;
  bool external_traffic_host_ = false;
  bool has_loaded_save_ = false;
  bool arrived_at_festival_ = false;
  bool seen_first_map_discovery_ = false;
  uint8_t flow_stage_ = 0u;
  std::string active_hub_;
  std::array<float, 3> active_paint_rgb_ = {-1.0f, -1.0f, -1.0f};
  float tod_hour_ = -1.0f;
  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  std::filesystem::path state_root_;
  std::set<int> photographed_cars_;
  std::set<int64_t> completed_finales_;

  Fh2Catalog catalog_;
  Fh2NavigationSystem navigation_;
  Fh2RoadTripDirector road_trip_;
  Fh2ChampionshipSession championship_;
  Fh2BucketListSession bucket_list_;
  std::set<int> completed_showcases_, won_showcases_;
  Fh2CarChallengeRunner car_challenges_;
  Fh2ProgressionSystem progression_;
  Fh2CollectiblesSystem collectibles_;
  Fh2CarMeetManager car_meets_;
  garage::Garage garage_;
  std::map<int64_t, drive::MotorsportTuning> car_tunes_;

  Fh2OpeningSequence opening_;
  Fh2EditionKind edition_ = Fh2EditionKind::kBase;
  std::vector<Fh2FnfCampaignEvent> fnf_events_;

  std::string active_car_media_ = "LAM_Huracan_15";
  std::array<double, 3> last_pos_{6276.0, 120.0, -5944.0};
  double last_heading_ = 0.0;
  bool has_last_pos_ = false;
  double session_time_s_ = 0.0;
  bool skill_song_active_ = false;
  size_t last_traffic_count_ = 0;
  size_t last_drivatar_count_ = 0;
  bool speed_zone_active_ = false;
  std::string active_speed_zone_name_;
  double active_speed_zone_avg_kmh_ = 0.0;
  std::string last_speed_event_label_;
  double last_speed_event_kmh_ = 0.0;
  bool last_speed_event_is_pb_ = false;
  std::string last_road_discovered_name_;
  std::vector<freeroam::SpeedActivityEvent> last_speed_events_;
  std::vector<freeroam::RoadDiscoveredEvent> last_road_events_;
  traffic::GpsPromptEvent last_gps_prompt_{};
};

}  // namespace shift::games::fh2
