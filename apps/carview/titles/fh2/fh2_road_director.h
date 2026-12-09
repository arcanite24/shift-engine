// FH2 Free-Roam Road Gameplay Systems:
//  1. Road grounding & nav-graph walking utilities (quat_mul_norm, ground_road_vehicle_4wheels, walk_roads_along).
//  2. Fh2HeadToHeadDuel    - Physical rival drive::Vehicle steered by race::UnifiedSplineAiBrain
//                            along a road/destination spline to a 3D finish arch, with Rewind snapshots.
//  3. Shared freeroam::SkillTracker (in freeroam/skills.h).
// Open-world traffic & roaming Drivatars are hosted by shared-core OpenWorldTrafficHost.
// Clean-room C++20; zero Vulkan/SDL dependencies; 100% headless-testable.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "drive/vehicle.h"
#include "freeroam/skills.h"
#include "race/race_director.h"
#include "race/racing_line_provider.h"
#include "traffic/roads.h"
#include "world/world_backend.h"

namespace carview {

// Quaternion product normalized to unit length.
drive::Quat quat_mul_norm(const drive::Quat& a, const drive::Quat& b);

// Samples 4 wheel contact heights around (x, z, heading) to compute grounded chassis height + pitch/roll.
void ground_road_vehicle_4wheels(const world::ICollisionWorld& col, double x, double z, double fallback_y,
                                 double heading, double& out_y, drive::Quat& out_ori);

// Walks forward along an Anthem.nav road through connected junctions; returns false on dead-end.
bool walk_roads_along(const traffic::Roads& roads, int& road_idx, double& s, int& dir, double dist_m,
                      uint32_t branch_salt);

// ---------------------------------------------------------------------------
// Physical Fh2HeadToHeadDuel (Real drive::Vehicle + UnifiedSplineAiBrain)
// ---------------------------------------------------------------------------

enum class H2hWinner : uint8_t {
  kNone = 0,
  kPlayer = 1,
  kRival = 2,
};

struct H2hSnapshot {
  bool active = false;
  bool finished = false;
  H2hWinner winner = H2hWinner::kNone;
  bool rival_settled = false;
  std::string rival_name;
  int64_t stake_cr = 5000;
  uint8_t ai_difficulty = 50;
  drive::Vec3 start_pos{};
  double start_heading = 0.0;
  drive::Vec3 finish_pos{};
  double finish_heading_rad = 0.0;
  std::vector<std::array<float, 3>> route_pts;
  double total_distance_m = 0.0;
  double player_dist_to_finish_m = 0.0;
  double rival_dist_to_finish_m = 0.0;
  double player_lead_m = 0.0;
  double elapsed_s = 0.0;
  double step_accum_s = 0.0;
  std::optional<drive::Vehicle> rival_vehicle;
};

class Fh2HeadToHeadDuel {
 public:
  static constexpr double kFinishArchRadiusM = 18.0;

  void start(const drive::CarParams& rival_params, const drive::Vec3& start_pos, double start_heading,
             const drive::Vec3& finish_pos, const std::vector<std::array<float, 3>>& route_pts, std::string rival_name,
             int64_t stake_cr, uint8_t ai_difficulty);

  void step(double dt_s, const drive::Ground& ground, const drive::Vehicle& player);

  void cancel();
  void reset();

  drive::Vehicle* rival_vehicle() { return rival_vehicle_.get(); }
  const drive::Vehicle* rival_vehicle() const { return rival_vehicle_.get(); }

  bool active() const { return active_; }
  bool finished() const { return finished_; }
  H2hWinner winner() const { return winner_; }
  bool player_won() const { return winner_ == H2hWinner::kPlayer; }
  bool rival_won() const { return winner_ == H2hWinner::kRival; }

  const std::string& rival_name() const { return rival_name_; }
  int64_t stake_cr() const { return stake_cr_; }
  uint8_t ai_difficulty() const { return ai_difficulty_; }
  const drive::Vec3& start_pos() const { return start_pos_; }
  const drive::Vec3& finish_pos() const { return finish_pos_; }
  double finish_heading_rad() const { return finish_heading_rad_; }
  double total_distance_m() const { return total_distance_m_; }
  double player_dist_to_finish_m() const { return player_dist_to_finish_m_; }
  double rival_dist_to_finish_m() const { return rival_dist_to_finish_m_; }
  double player_lead_m() const { return player_lead_m_; }
  double elapsed_s() const { return elapsed_s_; }

  H2hSnapshot capture_snapshot() const;
  void restore_snapshot(const H2hSnapshot& snap);

 private:
  void build_spline_and_brain();
  void update_distances_and_finish(const drive::Vehicle& player);

  bool active_ = false;
  bool finished_ = false;
  H2hWinner winner_ = H2hWinner::kNone;
  bool rival_settled_ = false;

  std::string rival_name_;
  int64_t stake_cr_ = 5000;
  uint8_t ai_difficulty_ = 50;
  drive::Vec3 start_pos_{};
  double start_heading_ = 0.0;
  drive::Vec3 finish_pos_{};
  double finish_heading_rad_ = 0.0;
  std::vector<std::array<float, 3>> route_pts_;

  double total_distance_m_ = 0.0;
  double player_dist_to_finish_m_ = 0.0;
  double rival_dist_to_finish_m_ = 0.0;
  double player_lead_m_ = 0.0;
  double elapsed_s_ = 0.0;
  double step_accum_s_ = 0.0;

  std::unique_ptr<drive::Vehicle> rival_vehicle_;
  std::unique_ptr<race::OwtRacingLineProvider> line_provider_;
  std::unique_ptr<race::UnifiedSplineAiBrain> ai_brain_;
};

}  // namespace carview
