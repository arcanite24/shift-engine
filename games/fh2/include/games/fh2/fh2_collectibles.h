// FH2-27: 150 Bonus Boards (100 XP + 50 Fast Travel Discount), 10 Barn Finds state machine
// (NotSpawned -> Pending -> Rumour -> Found -> Restoring -> Ready -> Collected),
// Speed Traps & Speed Zones (SpeedActivityTracker), Road Discovery (RoadDiscovery),
// and offline Hub Car Meets + Showdown/Drag + .fcx/.fcr showcase playback.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "fh1data/car_recording.h"
#include "freeroam/road_discovery.h"
#include "freeroam/speed_zones.h"
#include "games/fh2/fh2_catalog.h"
#include "garage/garage.h"
#include "shift/vfs/vfs.h"
#include "traffic/nav.h"

namespace shift::games::fh2 {

using Fh2SpeedTracker = freeroam::SpeedActivityTracker;

enum class Fh2BarnState : uint8_t {
  kNotSpawned = 0,
  kPending = 1,
  kRumour = 2,
  kFound = 3,
  kRestoring = 4,
  kReady = 5,
  kCollected = 6,
};

const char* to_string(Fh2BarnState state);

struct Fh2BarnRuntime {
  int id = 0;
  Fh2BarnState state = Fh2BarnState::kNotSpawned;
  double found_at_distance_m = 0.0;
  double restore_progress_m = 0.0;
};

struct Fh2CollectiblesStepResult {
  std::vector<int> boards_smashed;
  int xp_awarded = 0;
  int64_t credits_awarded = 0;
  std::vector<int> barns_pending;
  std::vector<int> barns_rumoured;
  std::vector<int> barns_found;
  std::vector<int> barns_restoring;
  std::vector<int> barns_ready;
  std::vector<freeroam::SpeedActivityEvent> speed_events;
  std::vector<freeroam::RoadDiscoveredEvent> road_events;
};

class Fh2CollectiblesSystem {
 public:
  static constexpr double kBoardSmashRadiusM = 4.5;
  static constexpr int64_t kDefaultFastTravelBaseCost = 10000;

  void init(const Fh2Catalog& catalog, const traffic::NavMap* nav = nullptr);

  // One open-world simulation step for Bonus Boards, Barn Finds, Speed Traps/Zones, and Road Discovery.
  Fh2CollectiblesStepResult step(double dt, double time_s, double prev_x, double prev_z,
                                 const std::array<double, 3>& pos, double speed_mps, double distance_delta_m,
                                 bool off_road = false, double heading_rad = 0.0, bool has_heading = false);

  // Bonus Boards API
  bool smash_board(int board_id, int* xp_out = nullptr, int64_t* credits_out = nullptr);
  bool is_board_smashed(int board_id) const;
  int total_boards() const { return static_cast<int>(boards_.size()); }
  int boards_smashed() const;
  int xp_boards_total() const;
  int xp_boards_smashed() const;
  int fast_travel_boards_total() const;
  int fast_travel_boards_smashed() const;
  // Scales fast travel cost from `base_cost` (or Economy.xml FastTravelCost) down to 0 CR as boards are smashed.
  int64_t fast_travel_cost(int64_t base_cost = -1) const;
  const std::vector<Fh2BonusBoardDef>& boards() const { return boards_; }
  const std::vector<uint8_t>& board_smashed_flags() const { return board_smashed_; }
  void set_board_smashed_flags(const std::vector<uint8_t>& flags);

  // Barn Finds state machine: NotSpawned -> Pending -> Rumour -> Found -> Restoring -> Ready -> Collected
  bool trigger_barn_pending(int barn_id);
  bool trigger_barn_rumour(int barn_id);
  bool discover_barn(int barn_id);
  bool begin_barn_restoration(int barn_id);
  bool advance_barn_restoration(int barn_id, double driven_distance_m);
  bool collect_barn(int barn_id, garage::Garage* garage_out = nullptr, int64_t* awarded_garage_id = nullptr);
  Fh2BarnState barn_state(int barn_id) const;
  int barns_found_count() const;
  int barns_collected_count() const;
  int total_barns() const { return static_cast<int>(barns_.size()); }
  const std::vector<Fh2BarnFindDef>& barn_defs() const { return barns_; }
  const std::vector<Fh2BarnRuntime>& barn_states() const { return barn_runtime_; }
  void set_barn_states(const std::vector<Fh2BarnRuntime>& states, double total_distance_m);

  // Speed Traps / Speed Zones & Road Discovery
  freeroam::SpeedActivityTracker* speed_tracker() { return speed_tracker_.get(); }
  const freeroam::SpeedActivityTracker* speed_tracker() const { return speed_tracker_.get(); }
  freeroam::RoadDiscovery& road_discovery() { return road_discovery_; }
  const freeroam::RoadDiscovery& road_discovery() const { return road_discovery_; }
  double total_distance_m() const { return total_distance_m_; }

  static std::string encode_boards_hex(const std::vector<uint8_t>& flags);
  static bool decode_boards_hex(std::string_view hex, size_t board_count, std::vector<uint8_t>& out);

 private:
  std::vector<Fh2BonusBoardDef> boards_;
  std::vector<uint8_t> board_smashed_;
  std::vector<Fh2BarnFindDef> barns_;
  std::vector<Fh2BarnRuntime> barn_runtime_;
  double total_distance_m_ = 0.0;
  double barn_min_speed_mps_ = 8.9408;
  int64_t fast_travel_base_cost_ = kDefaultFastTravelBaseCost;
  int fast_travel_discount_pct_per_board_ = 0;

  freeroam::SpeedActivitiesData speed_data_;
  std::unique_ptr<freeroam::SpeedActivityTracker> speed_tracker_;
  freeroam::RoadDiscovery road_discovery_;
};

struct Fh2CarMeetEntry {
  std::string driver_name;
  int64_t car_id = 0;
  std::string car_media;
  std::string car_name;
  int pi = 750;
  std::string tune_label;
  std::string recording_vpath;
  ::fh1::CarRecording recording;
  bool has_recording = false;
};

struct Fh2ShowdownResult {
  bool active = false;
  bool finished = false;
  bool player_won = false;
  std::string hub_key;
  std::string opponent_name;
  double distance_m = 804.67;  // half-mile drag/showdown default
  double player_time_s = 0.0;
  double opponent_time_s = 0.0;
  int64_t reward_credits = 0;
  int reward_xp = 0;
};

class Fh2CarMeetManager {
 public:
  void init(const std::vector<Fh2DestinationHub>& hubs, const shift::vfs::VirtualFileSystem* vfs = nullptr);

  bool enter_car_meet(std::string_view hub_key, const shift::vfs::VirtualFileSystem* vfs = nullptr);
  void leave_car_meet();
  bool in_car_meet() const { return in_meet_; }
  const std::string& active_hub_key() const { return active_hub_key_; }

  // AI build browser for the active car meet.
  const std::vector<Fh2CarMeetEntry>& showcase_builds() const { return entries_; }

  // Attaches raw .fcx/.fcr car recording bytes to a showcase car and samples pose via fh1::sample_car_recording.
  bool attach_recording(size_t entry_index, std::span<const uint8_t> fcx_bytes, std::string* error = nullptr);
  ::fh1::SampledCarRecordingPose sample_showcase_pose(size_t entry_index, float time_s) const;

  // Launches & completes a Showdown / Drag race from the active Car Meet.
  bool start_showdown(size_t opponent_index, double distance_m = 804.67);
  bool showdown_active() const { return showdown_.active; }
  Fh2ShowdownResult complete_showdown(double player_time_s, double credits_mult = 1.0, double xp_mult = 1.0,
                                      bool car_meet_perk_active = false);

 private:
  void load_hub_recordings(const shift::vfs::VirtualFileSystem* vfs);

  std::vector<Fh2DestinationHub> hubs_;
  bool in_meet_ = false;
  std::string active_hub_key_;
  std::vector<Fh2CarMeetEntry> entries_;
  Fh2ShowdownResult showdown_{};
};

}  // namespace shift::games::fh2
