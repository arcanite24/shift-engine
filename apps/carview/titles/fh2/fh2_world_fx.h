// FH2 world FX helpers: bonus-board splinter debris, rewind sidecar glue, road/skill-chain step,
// GPS ribbon mesh, checkpoint smoke flares, and oncoming traffic Doppler audio calculation.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/replay_rewind.h"
#include "titles/fh2/fh2_road_director.h"
#include "wave_d_physics_bridge.h"

namespace drive {
struct CarContactEvent;
class Ground;
}  // namespace drive
namespace race {
class IRacingLineProvider;
class RaceDirector;
class UnifiedSplineAiBrain;
}  // namespace race
namespace shift::games::fh2 {
class Fh2OpenWorldSession;
class Fh2ShowcaseDirector;
}  // namespace shift::games::fh2
namespace traffic {
class Roads;
}
namespace world {
class ICollisionWorld;
struct ParticleSprite;
class ParticleSystem;
struct SkidVertex;
struct SmashEvent;
}  // namespace world

namespace carview {

struct CheckpointArchGpuPose;
class OpenWorldTrafficHost;

struct Fh2SpeedTrapInstance {
  std::string id;
  std::string name;
  std::array<double, 3> road_center{};
  std::array<float, 3> gantry_pos{};
  float yaw_rad = 0.0f;
  bool triggered = false;
  double best_kmh = 0.0;
};

struct BoardDebrisParticle {
  std::array<float, 3> pos{};
  std::array<float, 3> vel{};
  float spin = 0.0f;
  float spin_rate = 0.0f;
  float size_x = 0.14f;
  float size_y = 0.34f;
  float age = 0.0f;
  float life = 1.6f;
  float ground_y = 0.0f;
  bool is_gold = false;
};

struct Fh2GpsPathSample {
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
  double tx = 0.0;
  double tz = 1.0;
  double s_m = 0.0;
};

bool fh2_perks_has_extra_life(const shift::games::fh2::Fh2OpenWorldSession* session);
uint32_t fh2_class_badge_color(std::string_view cls, uint8_t alpha);

void spawn_board_splinter_burst(std::vector<BoardDebrisParticle>& board_debris, uint64_t& rng_state,
                                const std::array<float, 3>& origin, const std::array<float, 3>& impact_vel,
                                float ground_y);
void advance_board_debris(std::vector<BoardDebrisParticle>& board_debris, float step_dt_f);

struct Fh2SkillStepSummary {
  bool banked = false;
  int64_t base_score = 0;
  double base_multiplier = 1.0;
  int64_t total_banked_score = 0;
  bool skill_song_active = false;
  bool chain_lost = false;
  bool extra_life_saved = false;
  double step_skill_delta = 0.0;
  double step_drift_delta = 0.0;
  int step_near_miss_delta = 0;
};

RewindAuxSnapshot build_fh2_rewind_aux(const race::IRacingLineProvider* racing_line, const race::RaceDirector& director,
                                       const freeroam::SkillTracker& skill_chain, double sim_time_s,
                                       const Fh2HeadToHeadDuel& h2h,
                                       const shift::games::fh2::Fh2ShowcaseDirector& showcase_dir);
WaveDRewindSidecarEntry capture_fh2_rewind_sidecar(
    double sim_time_s, const race::IRacingLineProvider* racing_line, const race::RaceDirector& director,
    const std::vector<std::unique_ptr<race::UnifiedSplineAiBrain>>& brains, const OpenWorldTrafficHost* traffic_host,
    const Fh2HeadToHeadDuel& h2h, const freeroam::SkillTracker& skill_chain, double showcase_elapsed_s);
void restore_fh2_rewind_sidecar(const WaveDRewindSidecarEntry* se, const race::IRacingLineProvider* racing_line,
                                race::RaceDirector& director,
                                std::vector<std::unique_ptr<race::UnifiedSplineAiBrain>>& brains,
                                OpenWorldTrafficHost* traffic_host, Fh2HeadToHeadDuel& h2h,
                                freeroam::SkillTracker& skill_chain);

Fh2SkillStepSummary step_fh2_road_and_skills(std::vector<std::unique_ptr<drive::Vehicle>>& vehicles, size_t total_cars,
                                             OpenWorldTrafficHost* traffic_host, Fh2HeadToHeadDuel& fh2_h2h,
                                             freeroam::SkillTracker& fh2_skill_chain, const drive::Ground& ground,
                                             double sim_time, double tod_sec, bool traffic_suppressed,
                                             bool reset_ghost_active, bool smash_world_loaded,
                                             const std::vector<world::SmashEvent>& smash_events,
                                             const std::vector<drive::CarContactEvent>& car_contacts,
                                             const shift::games::fh2::Fh2OpenWorldSession* fh2_session,
                                             bool skill_song_active, world::ParticleSystem& particle_sys);

void build_fh2_gps_ribbon_mesh(const std::vector<Fh2GpsPathSample>& samples, const world::ICollisionWorld& col,
                               double near_m, double far_m, float time_sec, std::vector<world::SkidVertex>& out_tris);

void append_fh2_checkpoint_smoke_flares(const std::vector<CheckpointArchGpuPose>& checkpoints,
                                        const world::ICollisionWorld& col, const std::array<float, 3>& player_pos,
                                        float time_sec, std::vector<world::ParticleSprite>& alpha_sprites,
                                        std::vector<world::ParticleSprite>& add_sprites);

}  // namespace carview
