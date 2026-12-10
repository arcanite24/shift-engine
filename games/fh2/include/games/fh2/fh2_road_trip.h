// FH2-22 & FH2-23: Horizon Road Trip Director (6 Destination Hubs + Convoy GPS + Horizon Finale)
// and 4-Race Multi-Stage Championship Session (CarBuckets eligibility, 20/16/14/12/10/8/6/4 points,
// Circuit/Sprint/CrossCountry/Street race types, OWTM .owt or waypoint routing, podium & payout).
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
Fh2ChampionshipDef make_sisteron_citadel_championship_def(const Fh2Catalog& catalog);

struct Fh2CarEligibilityInput {
  shift::data::CarProperties props{};
  int pi = 500;
  int class_id = 3;
};

// Tests whether a player's car satisfies a CarBuckets division definition.
bool check_car_bucket_eligibility(const Fh2CarBucketDef& bucket, const Fh2CarEligibilityInput& car,
                                  std::string* reason = nullptr);

struct Fh2ChampionshipStanding {
  std::string driver_name;
  bool is_player = false;
  int total_points = 0;
  int last_race_place = 0;
  int wins = 0;
  size_t racer_index = 0;
};

struct Fh2StagePayout {
  int stage_index = 0;
  Fh2RaceType race_type = Fh2RaceType::kSprint;
  int place = 1;
  int points_awarded = 0;
  int64_t credits = 0;
  int xp = 0;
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
  std::vector<Fh2ChampionshipStanding> standings;
};

class Fh2ChampionshipSession {
 public:
  bool start(const Fh2ChampionshipDef& def, const Fh2CarBucketDef* bucket, const Fh2CarEligibilityInput& player_car,
             const shift::vfs::VirtualFileSystem* vfs = nullptr, std::string* error = nullptr);
  void cancel();

  bool load_stage_route(const shift::vfs::VirtualFileSystem* vfs, std::string* error = nullptr);

  // Records a completed stage finish (`player_place` 1..8) and optional AI place order
  // (for the 7 AI drivers; auto-assigned deterministically when omitted).
  Fh2StagePayout complete_current_stage(int player_place, const std::vector<int>& ai_places = {},
                                        double credits_mult = 1.0, double xp_mult = 1.0,
                                        const shift::vfs::VirtualFileSystem* vfs = nullptr);

  // Advances to the next stage (1..4) and loads its route; returns false once all stages are finished.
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

  const std::vector<Fh2ChampionshipStanding>& standings() const { return standings_; }
  void set_rival_names(const std::vector<std::string>& names);
  std::string_view rival_name(size_t racer_index) const;
  int player_standing_rank() const;

 private:
  void sort_standings();

  bool active_ = false;
  Fh2ChampionshipDef def_{};
  size_t stage_index_ = 0;
  bool stage_just_advanced_ = false;
  bool has_owt_ = false;
  race::AiLineFile active_owt_{};
  std::vector<std::array<double, 3>> active_waypoints_;
  std::vector<Fh2ChampionshipStanding> standings_;
};

struct Fh2HubProgress {
  int64_t hub_id = 0;
  std::string key;
  std::string display_name;
  bool unlocked = false;
  bool visited = false;
  int championships_completed = 0;
  int championships_won = 0;
};

struct Fh2RoadTripState {
  bool active = false;
  int active_hub_index = -1;
  bool convoy_arrived = false;
  double distance_remaining_m = 0.0;
  int road_trips_completed = 0;
  bool finale_unlocked = false;
  bool finale_won = false;
  int championships_required_for_finale = 6;
};

class Fh2RoadTripDirector {
 public:
  void init(const std::vector<Fh2DestinationHub>& hubs, int finale_unlock_threshold = 6);

  // Launches a Road Trip convoy route toward destination hub `hub_index` (0..hubs.size()-1).
  bool start_road_trip(int hub_index, const traffic::P3& player_pos, Fh2NavigationSystem* nav = nullptr);

  // Updates convoy GPS tracking; returns true on the exact tick the player arrives at the destination hub.
  bool update_convoy(const traffic::P3& player_pos, Fh2NavigationSystem* nav = nullptr);

  // Records a completed Championship (and checks Horizon Finale unlock / victory).
  void record_championship_result(const Fh2ChampionshipOutcome& outcome);

  const std::vector<Fh2DestinationHub>& hubs() const { return hubs_; }
  const std::vector<Fh2HubProgress>& hub_progress() const { return progress_; }
  const Fh2RoadTripState& state() const { return state_; }
  const Fh2DestinationHub* active_hub() const;
  const std::set<int64_t>& completed_championship_ids() const { return completed_championships_; }
  const std::set<int64_t>& won_championship_ids() const { return won_championships_; }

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
  std::set<int64_t> completed_championships_;
  std::set<int64_t> won_championships_;
};

}  // namespace shift::games::fh2
