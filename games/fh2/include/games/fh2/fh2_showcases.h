// FH2-24: All 6 retail Forza Horizon 2 Showcase Events driven by airborne_challenges.xml
// and real disc .fcx/.fcr recordings (with deterministic spline fallback) plus animated festival banner props.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "games/fh2/fh2_catalog.h"
#include "shift/vfs/vfs.h"

namespace shift::games::fh2 {

struct Fh2ShowcaseWaypoint {
  double time_s = 0.0;
  std::array<float, 3> pos{};
  float yaw_rad = 0.0f;
  float pitch_rad = 0.0f;
  float roll_rad = 0.0f;
  float speed_mps = 0.0f;
};

struct Fh2ShowcaseEventDef {
  int id = 0;
  int event_id = 0;
  std::string slug;
  std::string title;
  std::string rival_vehicle;
  std::string hub;
  std::string pgeo_stem;
  std::string recording_vpath;
  std::array<float, 3> start_pos{};
  float start_heading_rad = 0.0f;
  float rival_scale = 1.0f;
  double duration_s = 50.0;
  int64_t reward_cr = 35000;
  int reward_xp = 3200;
  std::vector<Fh2ShowcaseTimingCheckpoint> timing_checkpoints;
  bool has_authored_duration = false;
  int64_t destination_event_set_id = 0;
  int route_id = 0;
  int64_t player_car_id = 0;
  std::string player_car_media;
  int64_t reward_car_id = 0;
};

using Fh2ShowcaseEvent = Fh2ShowcaseEventDef;

// Returns the 4 retail Forza Horizon 2 Showcase Events in career order:
//   0 (561): crop_duster - Crop Duster Showcase (Castelletto 1, Route 8005, DOD_ChargerRT_69)
//   1 (544): helicopter  - Attack Helicopter Showcase (San Giovanni 1, Route 8002, BOW_NemesisEXR_12)
//   2 (92):  train       - Horizon Express Showcase (Saint-Martin 1, Route 8001, CHE_Corvette_60)
//   3 (210): jets        - Red Arrows Showcase (Castelletto 2, Route 8003, AST_Vanquish_13)
const std::vector<Fh2ShowcaseEventDef>& canonical_fh2_showcases();

// Parses a real FH2 .fcx or .fcr showcase recording (big-endian v2 telemetry frames)
// into interpolated showcase waypoints with derived heading, pitch, roll, and speed.
bool parse_showcase_recording(std::span<const uint8_t> bytes, std::vector<Fh2ShowcaseWaypoint>& out,
                              std::string* error = nullptr);

// Smoothly samples a sorted waypoint sequence at `time_s` (clamped to [front, back]).
Fh2ShowcaseWaypoint sample_showcase_waypoints(std::span<const Fh2ShowcaseWaypoint> waypoints, double time_s);

class Fh2ShowcaseDirector {
 public:
  Fh2ShowcaseDirector();

  const std::vector<Fh2ShowcaseEventDef>& events() const { return events_; }
  const Fh2ShowcaseEventDef* active_event() const;

  // Loads airborne_challenges.xml, retail OWT routes, and .fcx/.fcr recordings from VFS,
  // pairing them with the 4 retail showcase events (and optional catalog DB metadata).
  size_t load_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const Fh2Catalog* catalog = nullptr);

  // Starts a showcase by 0-based index / id (0..5) or retail event_id (92, 210, 544, 560, 561, 562).
  // If `anchor_pos` is provided, the showcase trajectory is anchored at `*anchor_pos` rotated by `anchor_heading_rad`.
  bool start_showcase(int index_or_id, const std::array<float, 3>* anchor_pos = nullptr,
                      float anchor_heading_rad = 0.0f);

  // Starts a showcase by slug ("train", "jets", "helicopter", "cargo_plane", "crop_duster", "balloon"),
  // numeric string ("0".."5" or retail event_id), hub name, pgeo stem, or partial title/rival match.
  bool start_showcase_by_name(std::string_view name, const std::array<float, 3>* anchor_pos = nullptr,
                              float anchor_heading_rad = 0.0f);

  void step(double dt_sec, const std::array<float, 3>& player_pos);

  // Smooth interpolated live 3D pose of the showcase rival vehicle.
  Fh2ShowcaseWaypoint rival_pose() const;
  std::string hud_banner() const;

  bool active() const { return active_; }
  bool finished() const { return finished_; }
  bool player_won() const { return player_won_; }
  // One-shot payout guard: returns true exactly once after a showcase finishes and outputs CR/XP reward.
  bool claim_completion(int64_t& out_cr, int& out_xp);
  bool completion_claimed() const { return completion_claimed_; }
  bool loaded_airborne_xml() const { return loaded_airborne_xml_; }
  float progress_01() const;
  bool using_real_recording() const { return using_real_recording_; }

  double elapsed_sec() const { return elapsed_s_; }
  double duration_sec() const { return duration_s_; }
  std::array<float, 3> finish_pos() const;
  const std::vector<Fh2ShowcaseWaypoint>& active_waypoints() const { return active_track_; }
  size_t discovered_vfs_recordings() const { return discovered_recordings_.size(); }
  const std::vector<std::string>& discovered_recording_paths() const { return discovered_recordings_; }

  void reset();

 private:
  std::vector<Fh2ShowcaseEventDef> events_;
  std::vector<std::vector<Fh2ShowcaseWaypoint>> vfs_tracks_;
  std::map<int64_t, int> paid_reward_quarters_;
  std::vector<std::string> discovered_recordings_;

  int active_index_ = -1;
  bool active_ = false;
  bool finished_ = false;
  bool player_won_ = false;
  bool completion_claimed_ = false;
  bool loaded_airborne_xml_ = false;
  bool using_real_recording_ = false;
  double elapsed_s_ = 0.0;
  double duration_s_ = 0.0;
  float finish_radius_m_ = 35.0f;
  bool finish_armed_ = false;
  std::vector<Fh2ShowcaseWaypoint> active_track_;
};

// Animated festival banner / stage prop pose generator for Horizon hubs and showcase arenas.
struct FestivalBannerPose {
  std::array<float, 3> position{};
  float yaw_rad = 0.0f;
  float sway_rad = 0.0f;
  float height_m = 4.5f;
  uint8_t style = 0;
};

std::vector<FestivalBannerPose> build_festival_banners(const std::array<float, 3>& hub_center, float heading_rad,
                                                       float time_sec, size_t count = 8);

}  // namespace shift::games::fh2
