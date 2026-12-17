// Living-world VFX, crowds, roadside grass, birds, falling leaves, and smashables
// for the embedded Shift Engine ForzaTech native renderer.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_set>
#include <vector>

#include "drive/surface_types.h"
#include "drive/vehicle.h"
#include "freeroam/collectibles.h"
#include "shift/forzatech_render_api.h"
#include "world/smashables.h"
#include "world/tod.h"
#include "world/vfx.h"
#include "world/world_anim.h"

namespace carview {
class Renderer;
class SceneHost;
}  // namespace carview

namespace world {
struct CircuitTrackLighting;
}  // namespace world

namespace shift::forzatech_render {

class ForzaTechWorldLife {
 public:
  ForzaTechWorldLife();
  ~ForzaTechWorldLife();

  void init(const std::filesystem::path& game_root, const std::string& world_name, bool showroom_mode,
            const world::TodSystem* tod_system, const world::CircuitTrackLighting* lighting, carview::SceneHost& scene);

  void on_world_stream_swapped(carview::SceneHost& scene);
  void set_active_route(int route);
  void trigger_collision_vfx(const double pos[3], const float normal[3], const float vel[3], float rel_speed_mps,
                             bool should_spark, bool glass_shatter);

  void update_and_push(const ShiftFrameDesc& frame, float tod_hour, const std::array<float, 3>& wind_dir,
                       const drive::Ground* ground, carview::Renderer& renderer, carview::SceneHost& scene);

  uint32_t live_particle_count() const { return static_cast<uint32_t>(particle_sys_.live_count()); }
  uint32_t skid_segment_count() const { return static_cast<uint32_t>(skid_sys_.segment_count()); }
  uint32_t active_debris_count() const { return static_cast<uint32_t>(smash_world_.active_dynamic_count()); }
  uint32_t broken_prop_count() const { return static_cast<uint32_t>(smash_world_.broken_prop_count()); }
  bool vfx_ready() const { return vfx_atlas_ready_; }
  bool crowds_ready() const { return anim_loaded_ && spectator_atlas_ready_; }
  bool smashables_ready() const { return smash_loaded_; }

 private:
  uint32_t alloc_skid_slot(uint64_t stable_id, uint32_t fallback_ci);
  world::WheelVfxInput build_wheel_vfx(const ShiftCarState& cs, const drive::Quat& q,
                                       const std::array<float, 3>& surf_n, const std::array<float, 3>& wcentre,
                                       float wrad_default, size_t wi, const drive::Ground* ground,
                                       bool& out_want_skid) const;
  void step_vehicles_vfx(const ShiftFrameDesc& frame, float dt, const drive::Ground* ground, carview::SceneHost& scene);
  void step_smashables(const ShiftFrameDesc& frame, float dt, const drive::Ground* ground, carview::SceneHost& scene);
  void step_discount_signs(const ShiftCarState& player, const drive::Vehicle::Pose& pose, float dt,
                           carview::SceneHost& scene);
  void ensure_airwalker_texture(carview::SceneHost& scene);
  void append_runtime_pgeos(const ShiftFrameDesc& frame, const drive::Ground* ground);
  void push_world_anim(const ShiftFrameDesc& frame, const drive::Ground* ground, carview::Renderer& renderer,
                       carview::SceneHost& scene);

  world::ParticleLibrary vfx_lib_;
  world::ParticleSystem particle_sys_;
  world::SkidMarkSystem skid_sys_;
  world::AnimatedWorldSystem anim_world_;
  world::SmashableWorld smash_world_;
  freeroam::Collectibles collectibles_;
  drive::SurfacePhysicsTable surface_table_;
  drive::Vehicle smash_proxy_veh_;

  std::filesystem::path media_dir_;
  bool showroom_mode_ = false;
  bool vfx_atlas_ready_ = false;
  bool anim_loaded_ = false;
  bool spectator_atlas_ready_ = false;
  bool airwalker_tex_failed_ = false;
  bool smash_loaded_ = false;
  bool collectibles_loaded_ = false;
  double prev_player_x_ = 0.0;
  double prev_player_z_ = 0.0;
  bool has_prev_player_ = false;
  float vfx_time_s_ = 0.0f;
  bool skids_dirty_ = true;
  bool had_particles_ = false;
  bool anim_dirty_ = true;
  bool had_debris_ = false;
  bool player_wheel_geom_cached_ = false;
  std::array<std::array<float, 3>, 4> player_wcentres_{{
      {-0.78f, 0.33f, 1.28f},
      {0.78f, 0.33f, 1.28f},
      {0.78f, 0.33f, -1.28f},
      {-0.78f, 0.33f, -1.28f},
  }};
  float player_wrad_ = 0.33f;
  size_t last_skid_count_ = 0;
  float anim_accum_s_ = 0.0f;
  std::array<double, 3> last_anim_eye_{0.0, 0.0, 0.0};

  std::vector<world::SkidVertex> asphalt_skids_;
  std::vector<world::SkidVertex> rut_skids_;
  std::vector<world::ParticleSprite> alpha_sprites_;
  std::vector<world::ParticleSprite> add_sprites_;
  std::vector<world::SmashEvent> smash_events_;
  std::vector<world::DebrisVertex> debris_tris_;
  std::vector<world::DebrisVertex> anim_debris_;
  std::vector<world::SpectatorVertex> spec_verts_;
  std::vector<std::array<float, 4>> spec_shadows_;
  std::vector<world::AnimatedPgeoInstance> pgeo_insts_;
  std::unordered_set<uint32_t> smash_tex_uploaded_;
  std::unordered_set<uint32_t> smash_tex_failed_;
  std::vector<uint8_t> sign_smashed_;
  std::array<uint64_t, world::SkidMarkSystem::kMaxSkidVehicles> skid_slot_ids_{};
  std::array<uint32_t, world::SkidMarkSystem::kMaxSkidVehicles> skid_slot_stamp_{};
  uint32_t skid_frame_stamp_ = 0u;
};

}  // namespace shift::forzatech_render
