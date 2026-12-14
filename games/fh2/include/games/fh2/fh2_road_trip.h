#pragma once

#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "data/event_restrictions.h"
#include "games/fh2/fh2_catalog.h"
#include "games/fh2/fh2_navigation.h"
#include "race/owt.h"
#include "race/series_progress.h"
#include "shift/vfs/vfs.h"
#include "traffic/roads.h"

namespace shift::games::fh2 {

enum class Fh2RaceType : uint8_t {
  kCircuit = 0,
  kSprint,
  kCrossCountry,
  kStreet,
};

const char* to_string(Fh2RaceType type);
Fh2RaceType parse_race_type(std::string_view text);

// Standard FH2 8-driver Championship points table (1st..8th).
inline constexpr std::array<int, 8> kFh2ChampionshipPoints{20, 16, 14, 12, 10, 8, 6, 4};

int championship_points_for_place(int place_1_based);

// Builds the canonical Sisteron Citadel Circuit 4-stage championship definition
// anchored to retail Route411 (3-lap asphalt circuit) + Sisteron companion stages.

struct Fh2CarEligibilityInput {
  shift::data::CarProperties props{};
  int pi = 500;
  int class_id = 3;
  int64_t car_id = 0;
};

// Tests whether a player's car satisfies a CarBuckets division definition.
bool check_car_bucket_eligibility(const Fh2CarBucketDef& bucket, const Fh2CarEligibilityInput& car,
                                  std::string* reason = nullptr);

using Fh2ChampionshipStanding = race::SeriesStanding;

struct Fh2StagePayout {
  int stage_index = 0;
  Fh2RaceType race_type = Fh2RaceType::kSprint;
  int place = 1;
  int points_awarded = 0;
  int64_t credits = 0;
  int xp = 0;
  int64_t sponsor_credits = 0;
};

struct Fh2ChampionshipOutcome {
  bool finished = false;
  int64_t championship_id = 0;
  int64_t hub_id = 0;
  bool is_finale = false;
  int final_position = 1;
  int player_points = 0;
  bool podium = false;
  bool won = false;
  bool trophy_awarded = false;
  int64_t bonus_credits = 0;
  int bonus_xp = 0;
  int64_t road_trip_bonus_credits = 0;
  int road_trip_bonus_xp = 0;
  int64_t completed_road_trip_id = 0;
  bool post_game_unlocked = false;
  std::vector<Fh2ChampionshipStanding> standings;
};

class Fh2ChampionshipSession : public race::SeriesGrid {
 public:
  bool start(const Fh2ChampionshipDef& def, const Fh2CarBucketDef* bucket, const Fh2CarEligibilityInput& player_car,
             const shift::vfs::VirtualFileSystem* vfs = nullptr, std::string* error = nullptr, int first_event_id = 0);
  void cancel();
  void suspend() { active_ = false; }
  race::SeriesResults& destination_results() { return results_; }
  const race::SeriesResults& destination_results() const { return results_; }
  int64_t preferred_event(const Fh2ChampionshipDef& def) const;
  race::SeriesCheckpoint checkpoint() const;
  bool restore_checkpoint(const Fh2ChampionshipDef& def, const race::SeriesCheckpoint& checkpoint,
                          const shift::vfs::VirtualFileSystem* vfs);
  void set_finale_replay(bool replay) { finale_replay_ = replay; }

  bool load_stage_route(const shift::vfs::VirtualFileSystem* vfs, std::string* error = nullptr);

  // Records a completed stage finish (`player_place` 1..8) and optional AI place order
  // (for the 7 AI drivers; auto-assigned deterministically when omitted).
  Fh2StagePayout complete_current_stage(int player_place, const std::vector<int>& ai_places = {},
                                        double credits_mult = 1.0, double xp_mult = 1.0,
                                        const shift::vfs::VirtualFileSystem* vfs = nullptr, int difficulty_percent = 0);

  // Acknowledges the next stage after a finish. Repeated calls cannot skip a race.
  bool advance_to_next_stage(const shift::vfs::VirtualFileSystem* vfs = nullptr);

  // Finalizes championship standings and calculates podium/victory bonus payout & trophy award.
  Fh2ChampionshipOutcome finalize(double credits_mult = 1.0, double xp_mult = 1.0);

  bool is_active() const { return active_; }
  bool is_complete() const { return active_ && stage_index_ >= def_.stages.size(); }
  bool is_championship_complete() const { return is_complete(); }
  size_t current_stage_index() const { return stage_index_; }
  size_t total_stages() const { return def_.stages.size(); }
  const Fh2ChampionshipDef& definition() const { return def_; }
  const Fh2RaceStageDef* current_stage() const;
  Fh2RaceType current_race_type() const;

  bool has_owt_route() const { return has_owt_; }
  const race::AiLineFile& active_owt() const { return active_owt_; }
  const std::vector<std::array<double, 3>>& active_waypoints() const { return active_waypoints_; }
  double active_route_length_m() const;

 private:
  bool active_ = false;
  bool finale_replay_ = false;
  Fh2ChampionshipDef def_{};
  race::SeriesResults results_;
  size_t stage_index_ = 0;
  bool stage_just_advanced_ = false;
  bool has_owt_ = false;
  race::AiLineFile active_owt_{};
  std::vector<std::array<double, 3>> active_waypoints_;
};

struct Fh2HubProgress {
  int64_t hub_id = 0;
  std::string key;
  std::string display_name;
  bool unlocked = false;
  bool visited = false;
  int championships_completed = 0;
  int championships_won = 0;
  int visit_count = 0;
};

struct Fh2RoadTripState {
  bool active = false;
  int active_hub_index = -1;
  bool convoy_arrived = false;
  double distance_remaining_m = 0.0;
  int road_trips_completed = 0;
  bool finale_unlocked = false;
  bool finale_won = false;
  int championships_required_for_finale = 15;
  int64_t destination_event_set_id = 0;
  bool choice_dismissed = false;
  bool post_game_unlocked = false;
  int current_road_trip_order = 1;

  bool is_post_game() const { return post_game_unlocked || finale_won; }
  bool awaiting_choice() const { return convoy_arrived && destination_event_set_id > 0 && !choice_dismissed; }
};

class Fh2RoadTripDirector {
 public:
  void init(const std::vector<Fh2DestinationHub>& hubs, int finale_unlock_threshold = 15);

  // Launches a Road Trip convoy route toward destination hub `hub_index` (0..hubs.size()-1).
  bool start_road_trip(int hub_index, const traffic::P3& player_pos, Fh2NavigationSystem* nav = nullptr,
                       int64_t event_set_id = 0);

  // Updates convoy GPS tracking; returns true on the exact tick the player arrives at the destination hub.
  bool update_convoy(const traffic::P3& player_pos, Fh2NavigationSystem* nav = nullptr, double speed_mph = 0.0);

  // Records a completed Championship (and checks Road Trip rewards / Horizon Finale unlock / victory).
  void record_championship_result(const Fh2ChampionshipOutcome& outcome, std::span<const Fh2RoadTripDef> itinerary = {},
                                  int64_t event_set_id = 0, race::RoadTripAdvanceResult* advance_out = nullptr);

  const std::vector<Fh2DestinationHub>& hubs() const { return hubs_; }
  const std::vector<Fh2HubProgress>& hub_progress() const { return progress_; }
  const Fh2RoadTripState& state() const { return state_; }
  void dismiss_choice() { state_.choice_dismissed = true; }
  const Fh2DestinationHub* active_hub() const;
  const std::set<int64_t>& completed_championship_ids() const { return completed_championships_; }
  const std::set<int64_t>& won_championship_ids() const { return won_championships_; }
  const std::set<int64_t>& unlocked_event_sets() const { return unlocked_event_sets_; }
  const std::set<int64_t>& completed_road_trip_ids() const { return completed_road_trip_ids_; }
  void unlock_event_set(int64_t event_set_id) {
    if (event_set_id > 0) unlocked_event_sets_.insert(event_set_id);
  }
  void set_unlocked_event_sets(std::set<int64_t> ids) { unlocked_event_sets_ = std::move(ids); }
  void set_completed_road_trip_ids(std::set<int64_t> ids) { completed_road_trip_ids_ = std::move(ids); }
  bool select_post_game_event_set(int64_t event_set_id, std::span<const Fh2RoadTripDef> itinerary);

  int total_championships_completed() const;
  int completed_destination_events(const Fh2DestinationHub& hub) const;
  int total_championships_won() const;
  int championship_trophies() const { return total_championships_won(); }
  int visited_hub_count() const;

  void restore_state(const Fh2RoadTripState& st, const std::vector<Fh2HubProgress>& prog,
                     const std::set<int64_t>& completed_ids, const std::set<int64_t>& won_ids);

 private:
  void evaluate_finale_unlock();

  std::vector<Fh2DestinationHub> hubs_;
  std::vector<Fh2HubProgress> progress_;
  Fh2RoadTripState state_{};
  bool gps_pending_ = false;
  std::set<int64_t> completed_championships_;
  std::set<int64_t> won_championships_;
  std::set<int64_t> unlocked_event_sets_;
  std::set<int64_t> completed_road_trip_ids_;
};

}  // namespace shift::games::fh2
