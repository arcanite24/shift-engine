// Living-world VFX, crowds, roadside grass, birds, falling leaves, and smashables
// for the embedded Shift Engine ForzaTech native renderer.
#pragma once

#include <filesystem>
#include <string>
#include <unordered_set>
#include <vector>

#include "drive/surface_types.h"
#include "drive/vehicle.h"
#include "forzatech_bone_interp.h"
#include "forzatech_crowd_flashes.h"
#include "forzatech_particle_reconcile.h"
#include "forzatech_vfx_surface.h"
#include "forzatech_world_anim_worker.h"
#include "forzatech_world_life_cache.h"
#include "freeroam/collectibles.h"
#include "world/smashables.h"
#include "world/world_anim.h"

namespace carview {
class Renderer;
class SceneHost;
class Showroom;
}  // namespace carview

namespace shift::vfs {
class VirtualFileSystem;
}

namespace world {
struct CircuitTrackLighting;
struct TodSystem;
}  // namespace world

namespace shift::forzatech_render {

class ForzaTechWorldLife {
 public:
  ForzaTechWorldLife();
  ~ForzaTechWorldLife();

  void init(const shift::vfs::VirtualFileSystem& vfs, const std::string& world_name, const std::string& default_world,
            bool showroom_mode, const world::TodSystem* tod_system, const world::CircuitTrackLighting* lighting,
            carview::SceneHost& scene, const std::string& game_id = "fh1");

  void on_world_stream_swapped(carview::SceneHost& scene);
  void set_auth_world_oids(bool on) { auth_world_oids_ = on; }
  void set_active_route(int route);
  void trigger_collision_vfx(const double pos[3], const float normal[3], const float vel[3], float rel_speed_mps,
                             bool should_spark, bool glass_shatter);
  void trigger_collision_vfx_ex(const double pos[3], const float normal[3], const float vel[3], float rel_speed_mps,
                                int32_t surface_index, bool is_scrape, bool glass_shatter);
  void trigger_world_vfx(uint32_t kind, const double pos[3], const float dir[3], float intensity);

  void update_and_push(const ShiftFrameDesc& frame, float tod_hour, const std::array<float, 3>& wind_dir,
                       const drive::Ground* ground, std::shared_ptr<const drive::Ground> ground_shared,
                       carview::Renderer& renderer, carview::SceneHost& scene, char* slow_diag_buf = nullptr,
                       size_t slow_diag_cap = 0u);

  uint32_t live_particle_count() const {
    return auth_particles_active_ ? static_cast<uint32_t>(alpha_sprites_.size() + add_sprites_.size())
                                  : static_cast<uint32_t>(particle_sys_.live_count());
  }
  uint32_t reconciled_crowd_count() const { return guest_crowds_ ? static_cast<uint32_t>(guest_crowds_->size()) : 0u; }
  uint32_t particle_unresolved_effects() const { return last_particle_diag_.unresolved_effect_count; }
  uint32_t particle_rejected_count() const { return last_particle_diag_.rejected_particle_count; }
  uint32_t particle_expired_count() const { return last_particle_diag_.expired_particle_count; }
  const std::vector<std::string>& particle_unresolved_names() const { return last_particle_diag_.unresolved_effects; }
  uint32_t consume_firework_detonations() { return particle_sys_.consume_firework_detonations(); }
  uint32_t skid_segment_count() const { return skid_cache_.count; }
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
  void step_guest_smashables(const ShiftFrameDesc& frame, carview::SceneHost& scene);
  void sync_hidden_world_objects(const ShiftFrameDesc& frame, carview::SceneHost& scene);
  void step_discount_signs(const ShiftCarState& player, const drive::Vehicle::Pose& pose, float dt,
                           carview::SceneHost& scene);
  void ensure_airwalker_texture(carview::SceneHost& scene);
  void resolve_smash_debris_textures(carview::Showroom* sr, std::vector<world::DebrisVertex>& tris);
  void push_debris_mesh(bool mesh_updated, carview::SceneHost& scene);
  void push_world_anim(const ShiftFrameDesc& frame, const drive::Ground* ground,
                       const std::shared_ptr<const drive::Ground>& ground_shared, carview::Renderer& renderer,
                       carview::SceneHost& scene, WorldLifeTiming* wt = nullptr);

  world::ParticleLibrary vfx_lib_;
  world::ParticleSystem particle_sys_;
  world::SkidMarkSystem skid_sys_;
  world::AnimatedWorldSystem anim_world_;
  ForzaTechWorldAnimWorker anim_worker_;
  ForzaTechCrowdFlashes crowd_flashes_;
  world::SmashableWorld smash_world_;
  freeroam::Collectibles collectibles_;
  ForzaTechSurfaceVfxTable fh1_surfaces_;
  drive::SurfacePhysicsTable surface_table_;
  drive::Vehicle smash_proxy_veh_;

  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  const shift::vfs::VirtualFileSystem* session_vfx_vfs_ = nullptr;
  size_t session_vfx_mounts_ = 0u;
  bool session_vfx_loaded_ = false;
  std::string active_world_;
  std::filesystem::path media_dir_;
  std::filesystem::path world_dir_;
  bool is_fh1_ = true;
  bool showroom_mode_ = false;
  bool vfx_atlas_ready_ = false;
  bool anim_loaded_ = false;
  bool kind4_merged_ = false;
  bool spectator_atlas_ready_ = false;
  bool airwalker_tex_failed_ = false;
  bool smash_loaded_ = false;
  bool collectibles_loaded_ = false;
  double prev_player_x_ = 0.0;
  double prev_player_z_ = 0.0;
  bool has_prev_player_ = false;
  float vfx_time_s_ = 0.0f;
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
  GuestSkidCacheKey skid_cache_;
  GuestParticleCacheKey particle_cache_;
  GuestCrowdCacheKey crowd_cache_;
  uint64_t last_skid_rev_ = 0u;
  uint64_t last_runtime_pgeo_sig_ = 0u;
  uint32_t last_runtime_pgeo_count_ = 0u;
  float pgeo_anim_accum_s_ = 0.0f;
  float crowd_reconcile_accum_s_ = 0.0f;
  float pgeo_pulse_accum_s_ = 0.0f;
  float anim_accum_s_ = 0.0f;
  float mesh_accum_s_ = 0.0f;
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
  WorldAnimResult anim_result_scratch_;
  std::vector<world::AnimatedPgeoInstance> base_pgeo_insts_;
  std::vector<world::AnimatedPgeoInstance> pgeo_insts_;
  AnimBoneInterpolator bone_interp_;
  std::vector<world::ExternalSmashBody> ext_smash_scratch_;
  std::vector<std::string> particle_tex_scratch_;
  bool had_runtime_pgeos_ = false;
  bool had_spectators_ = false;
  bool auth_particles_active_ = false;
  bool had_aux_particles_ = false;
  ParticleReconcileDiag last_particle_diag_;
  std::shared_ptr<const std::vector<world::GuestCrowdSpectator>> guest_crowds_;
  CrowdSnapshotPool<world::GuestCrowdSpectator> crowd_pool_;
  bool auth_world_oids_ = false;
  std::unordered_set<uint32_t> smash_tex_uploaded_;
  std::unordered_set<uint32_t> smash_tex_requested_;
  std::unordered_set<uint32_t> smash_tex_failed_;
  std::vector<uint8_t> sign_smashed_;
  std::vector<ShiftHiddenWorldObject> applied_hidden_objs_;
  std::array<uint64_t, world::SkidMarkSystem::kMaxSkidVehicles> skid_slot_ids_{};
  std::array<uint32_t, world::SkidMarkSystem::kMaxSkidVehicles> skid_slot_stamp_{};
  uint32_t skid_frame_stamp_ = 0u;
};

}  // namespace shift::forzatech_render
