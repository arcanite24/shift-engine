// FH2 GPS path sampling, Anthem.nav forward chaining, and 3D checkpoint arch builder.
#pragma once

#include <array>
#include <string_view>
#include <vector>

#include "drive/vehicle.h"
#include "games/fh2/fh2_session.h"
#include "race/race_director.h"
#include "race/racing_line_provider.h"
#include "render/scene_types.h"
#include "titles/fh2/fh2_world_fx.h"
#include "traffic/roads.h"
#include "world/vfx.h"
#include "world/world_backend.h"

namespace carview {

bool eval_fh2_path_at_s(const std::vector<Fh2GpsPathSample>& path, double target_s, Fh2GpsPathSample& out);

void sample_fh2_nav_forward_chain(const traffic::Roads* roads, const drive::Vec3& ppos, double pfx, double pfz,
                                  bool has_dest, double dest_x, double dest_z, double max_dist_m, double step_m,
                                  std::vector<Fh2GpsPathSample>& out, double& out_anchor_phase_m, bool& out_used_roads);

void build_fh2_checkpoints(const drive::Vehicle& player, const world::ICollisionWorld& col,
                           const race::IRacingLineProvider* racing_line, const race::RaceDirector& director,
                           const shift::games::fh2::Fh2OpenWorldSession* fh2_session, bool active_event_mode,
                           std::string_view mode_lo, bool has_map_waypoint,
                           const std::array<double, 3>& map_waypoint_pos, float time_sec,
                           std::vector<CheckpointArchGpuPose>& out_checkpoints,
                           std::vector<world::ParticleSprite>& alpha_sprites,
                           std::vector<world::ParticleSprite>& add_sprites,
                           const CheckpointArchGpuPose* extra_finish_arch = nullptr);

}  // namespace carview
