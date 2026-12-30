// Unified hardware GPU Scene Host built directly on Showroom + WorldGpu.
// Replaces the duplicated MultiGameGpuHost so FH1, FH2, FM3, FM4, and Demo titles
// share ONE renderer, ONE world pipeline, ONE sky/TOD system, ONE CSM shadow path,
// ONE VFX/particle/skidmark/spectator system, and ONE PBR car pipeline.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "render/cockpit_gauge_quad.h"
#include "render/color_grading.h"
#include "render/scene_types.h"
#include "render/showroom_studio_lighting.h"
#include "render/world_props_overlay.h"
#include "showroom.h"
#include "world/sky_lighting.h"

namespace shift::vfs {
class VirtualFileSystem;
}
namespace shift::catalog {
class IRacingCatalog;
}
namespace world {
struct CircuitTrackLighting;
class IWorldBackend;
struct MaterialProfile;
struct WorldVisualBatch;
}  // namespace world
namespace drive {
class Ground;
}
namespace race {
struct MlpCircuitData;
}

namespace carview {

class AsyncGuestCloner;
class WorldRenderChunkCache;
struct SharedCarBakes;
struct VfsCarBakeBundle;

#ifdef __ANDROID__
inline constexpr double kDefaultOpenWorldStreamRadiusM = 350.0;
#else
inline constexpr double kDefaultOpenWorldStreamRadiusM = 500.0;
#endif

class SceneHost {
 public:
  explicit SceneHost(Renderer& renderer);
  ~SceneHost();
  SceneHost(const SceneHost&) = delete;
  SceneHost& operator=(const SceneHost&) = delete;

  bool init(std::string& error);
  void set_game_root(const std::filesystem::path& root);
  void set_vfs(const shift::vfs::VirtualFileSystem* vfs) { vfs_ = vfs; }
  const shift::vfs::VirtualFileSystem* vfs() const { return vfs_; }
  bool upload_sky_dome(const world::SkyLightingSample& sky, std::string& error);
  bool upload_sky_assets(const world::RealTimeSkyAssets* assets, std::string& error);
  bool upload_environment_cubemap(const shift::vfs::VirtualFileSystem& vfs, std::string_view cubemap_vpath,
                                  const world::SkyLightingSample& sky, std::string& error);
  struct PreparedWorldUpload {
    Showroom::StagedWorld staged;
    size_t chunk_count = 0u;
    size_t world_tris = 0u;
    size_t xds_textures_used = 0u;
  };
  bool prepare_world_upload(const world::IWorldBackend& backend, const world::MaterialProfile& mat,
                            const race::MlpCircuitData* mlp, PreparedWorldUpload& out, std::string& error);
  bool commit_prepared_world_upload(PreparedWorldUpload&& prepared, std::string& error);
  bool upload_world(const world::IWorldBackend& backend, const world::MaterialProfile& mat,
                    const race::MlpCircuitData* mlp, const shift::vfs::VirtualFileSystem& vfs, size_t& out_world_tris,
                    size_t& out_xds_textures_used, std::string& error);
  // Non-blocking background open-world streaming (recenters on >=120m move or route change).
  bool request_async_world_stream(world::IWorldBackend* backend, double focus_x, double focus_z, double vel_x,
                                  double vel_z, double radius_m = 450.0);
  // Main-thread per-frame non-blocking poll: commits completed snapshots (updating `out_ground`)
  // and advances Showroom::begin_world / poll_world without ever stalling the GPU.
  bool poll_async_world_stream(const drive::Ground*& out_ground, bool* out_swapped = nullptr);
  // Stamps actual presentation time on any recently swapped async world stream sample.
  void note_frame_presented(uint32_t frame_index);
  void invalidate_async_world_live_keys();
  void seed_async_world_live_keys(std::vector<uint64_t> keys);
  void commit_primed_world(double ox, double oz, size_t chunk_count);
  bool is_async_world_streaming() const;
  void cancel_async_world_stream();
  void shutdown_async_world_stream();
  std::shared_ptr<WorldRenderChunkCache> shared_render_cache();
  void prefetch_car_bakes_async(const shift::vfs::VirtualFileSystem& vfs, const shift::catalog::IRacingCatalog& catalog,
                                std::span<const std::string> media_names, std::string_view default_car);
  void stop_car_bake_prefetch();
  bool load_and_upload_car(const shift::vfs::VirtualFileSystem& vfs, const shift::catalog::IRacingCatalog& catalog,
                           std::string_view requested_car, std::string_view default_car,
                           const world::MaterialProfile& mat, LoadedCarStats& out_stats, size_t& out_asset_index,
                           std::string& error, bool prefer_slod = false, bool for_player = false);
  bool upload_prebaked_car(VfsCarBakeBundle&& bundle, bool prefer_slod, bool for_player, LoadedCarStats& out_stats,
                           size_t& out_asset_index, std::string& error, uint8_t upgrade_flags = 0u);
  bool register_uploaded_guest_car(VfsCarBakeBundle&& bundle, std::unique_ptr<Showroom> uploaded_guest,
                                   bool prefer_slod, LoadedCarStats& out_stats, size_t& out_asset_index,
                                   std::string& error, uint8_t upgrade_flags = 0u);
  bool upload_procedural_car(std::string_view media_name, const std::array<float, 3>& paint_rgb,
                             LoadedCarStats& out_stats, size_t& out_asset_idx, std::string& error);
  size_t evict_car_asset(size_t asset_index);
  size_t evict_unused_car_assets(std::span<const size_t> keep_indices);
  size_t resident_car_asset_count() const;

  void set_frame_state(const float view_proj[16], const std::array<float, 3>& eye, const world::SkyLightingSample& sky,
                       std::span<const GpuCarPose> cars, const world::TodState* tod_state = nullptr,
                       float real_time_sec = 0.0f, const double* view_proj_d = nullptr,
                       const std::array<double, 3>* eye_d = nullptr);
  const float* model_view_projection() const { return primary_ ? primary_->frame().view_projection : nullptr; }

  bool update_cockpit_gauge_3d(const CockpitGaugeQuadPose& quad, std::span<const uint8_t> rgba, uint32_t w, uint32_t h);
  void clear_cockpit_gauge_3d();

  void set_rearview_mirror(bool enabled, const float mirror_vp[16], const std::array<float, 3>& mirror_eye,
                           const std::array<float, 4>& ndc_rect = {-0.28125f, -0.96111f, 0.28125f, -0.71111f});
  bool has_rearview_mirror() const { return primary_ != nullptr; }
  bool rearview_mirror_active() const { return primary_ && mirror_enabled_ && primary_->virtual_mirror_active(); }

  void set_skidmarks(std::span<const world::SkidVertex> asphalt_skids, std::span<const world::SkidVertex> rut_skids);
  void set_particles(std::span<const world::ParticleSprite> alpha_particles,
                     std::span<const world::ParticleSprite> add_particles,
                     std::span<const std::string> used_textures = {}, float near_plane = 0.25f,
                     bool cockpit_camera = false);
  void set_vfx(std::span<const world::SkidVertex> asphalt_skids, std::span<const world::SkidVertex> rut_skids,
               std::span<const world::ParticleSprite> alpha_particles,
               std::span<const world::ParticleSprite> add_particles, std::span<const std::string> used_textures = {}) {
    set_skidmarks(asphalt_skids, rut_skids);
    set_particles(alpha_particles, add_particles, used_textures);
  }
  bool init_particle_atlas(const world::ParticleLibrary* lib, std::string& error);
  void set_racing_line(std::span<const world::SkidVertex> line_tris);
  void set_gps_ribbon(std::span<const world::SkidVertex> gps_tris);

  bool init_spectator_atlas(const world::SpectatorCatalog& cat, std::string& error);
  void set_spectator_mesh(std::span<const world::SpectatorVertex> verts,
                          std::span<const std::array<float, 4>> shadow_discs,
                          uint32_t visible_spectators = ~uint32_t(0u));
  void set_pgeo_instances(const std::vector<world::AnimatedPgeoInstance>& instances, bool burst_uploads = false);
  void set_debris_mesh(std::span<const world::DebrisVertex> tris);

  bool load_showcase_pgeo_model(const shift::vfs::VirtualFileSystem& vfs, std::string_view pgeo_stem,
                                std::string& error);
  void clear_showcase_pgeo_model();
  bool has_showcase_pgeo_model() const { return !showcase_pgeo_verts_.empty(); }

  void set_showroom_interior(bool on);
  bool showroom_interior() const { return showroom_interior_; }
  void set_driver_hidden(bool hidden) { driver_hidden_ = hidden; }
  bool driver_hidden() const { return driver_hidden_; }
  void set_external_post_lut_active(bool active);
  bool external_post_lut_active() const { return grading_.external_lut_active(); }
  void set_moon_phase(int phase);
  void set_world_fade(float lod0_end, float band, float edge_start, float edge_end);
  void set_wind_direction(float wx, float wz);
  void set_tunnel_blend(float blend);
  void set_countdown_led_sec(float sec);
  void set_material_and_lighting(const world::MaterialProfile& mat,
                                 const world::CircuitTrackLighting* lighting = nullptr);
  void set_sh_probe(const std::array<std::array<float, 4>, 3>& rgb, float blend);
  void set_track_lightmap_params(float scale, float bias, float ao_floor);
  bool car_wheel_geometry(size_t asset_index, std::array<std::array<float, 3>, 4>& out_centres,
                          float& out_radius) const;
  std::vector<std::array<float, 3>> car_exhaust_tips_local(size_t asset_index) const;

  void set_checkpoints(std::span<const CheckpointArchGpuPose> checkpoints);
  void set_bonus_boards(std::span<const BonusBoardPose> boards);
  void set_festival_banners(std::span<const FestivalBannerGpuPose> banners);
  void set_world_markers(std::span<const WorldMarkerGpuPose> markers) { overlay_.set_world_markers(markers); }
  void set_showcase_rival(const ShowcaseRivalGpuPose& rival);
  void set_ocean_plane(bool enabled, float sea_level_y, std::array<float, 3> deep_color = {0.03f, 0.24f, 0.40f});
  void set_speed_traps(std::span<const SpeedTrapGpuPose> traps);
  void set_regional_grading(const RegionalGradingParams& grading);
  void set_disc_color_luts(std::span<const uint8_t> day_lut_16_rgba, std::span<const uint8_t> night_lut_16_rgba);

  bool set_car_livery_rgba(size_t asset_index, std::span<const uint8_t> rgba, uint32_t width, uint32_t height,
                           std::string& error);
  bool set_car_livery_encoded(size_t asset_index, std::span<const uint8_t> data, uint32_t width, uint32_t height,
                              cars::bake::TextureFormat fmt, std::string& error);
  void clear_car_livery(size_t asset_index);
  bool set_car_digital_gauge_encoded(size_t asset_index, std::span<const uint8_t> data, uint32_t width, uint32_t height,
                                     cars::bake::TextureFormat fmt, std::string& error);
  bool set_car_digital_gauge_view(size_t asset_index, VkImageView view);
  void clear_car_digital_gauge(size_t asset_index);
  const std::vector<cars::bake::LiveryPlane>* car_livery_planes(size_t asset_index) const;
  void set_player_body_paint(size_t asset_index, const std::array<float, 3>& rgb,
                             cars::PaintFinish finish = cars::PaintFinish::kMetallic, int8_t prefer_stripe = -1,
                             const std::array<float, 3>* stripe_rgb = nullptr, uint8_t oem_color_seq = 0u);
  void set_car_voxel_damage(size_t asset_index, const struct CarVoxelDamagePayload& dmg);
  bool has_car_livery(size_t asset_index) const {
    return asset_index < cars_.size() && cars_[asset_index].has_custom_livery;
  }
  float body_lift_y(size_t asset_index) const {
    return asset_index < cars_.size() ? cars_[asset_index].body_lift_y : 0.0f;
  }

  bool has_world_pipeline() const { return primary_ != nullptr; }
  bool has_car_pbr_pipeline() const { return primary_ != nullptr; }
  bool has_vfx_pipeline() const { return primary_ != nullptr && vfx_initialized_; }
  bool has_csm_shadows() const { return primary_ != nullptr; }
  bool has_xpr_cubemap() const { return has_xpr_cubemap_; }
  size_t loaded_car_asset_count() const { return cars_.size(); }
  size_t world_chunk_count() const { return world_chunk_count_; }
  size_t crowd_spectator_count() const { return crowd_spectators_; }

  Showroom* showroom() { return primary_.get(); }
  const Showroom* showroom() const { return primary_.get(); }
  void shutdown();

 private:
  static constexpr size_t kMaxGuestWheelClones = 8u;

  struct CarAssetSlot {
    std::vector<std::unique_ptr<Showroom>> guests;
    size_t pending_guest_clones = 0u;
    std::shared_ptr<SharedCarBakes> bakes;
    LoadedCarStats stats{};
    float body_lift_y = 0.0f;
    bool is_slod = false;
    uint8_t upgrade_flags = 0u;
    bool has_custom_livery = false;
    std::vector<uint8_t> custom_livery_rgba;
    cars::bake::TextureFormat custom_livery_fmt = cars::bake::TextureFormat::kRgba8;
    uint32_t custom_livery_w = 0;
    uint32_t custom_livery_h = 0;
    bool has_body_paint_override = false;
    std::array<float, 3> body_paint_rgb{0.92f, 0.80f, 0.10f};
    cars::PaintFinish body_paint_finish = cars::PaintFinish::kMetallic;
    int8_t body_paint_prefer_stripe = -1;
    uint8_t body_paint_oem_seq = 0u;
    bool has_body_paint_stripe_rgb = false;
    std::array<float, 3> body_paint_stripe_rgb{};
    bool has_voxel_damage = false;
    std::shared_ptr<CarVoxelDamagePayload> voxel_damage;
    bool has_digital_gauge = false;
    std::vector<uint8_t> digital_gauge_bytes;
    cars::bake::TextureFormat digital_gauge_fmt = cars::bake::TextureFormat::kRgba8;
    uint32_t digital_gauge_w = 0;
    uint32_t digital_gauge_h = 0;
    bool evicted = false;
  };

  bool register_car_bakes(cars::bake::Bake car, cars::bake::Bake wheel, cars::bake::Bake tyre,
                          cars::bake::Bake tyre_textures, cars::bake::Bake shared, LoadedCarStats stats,
                          float body_lift_y, bool is_slod, bool for_player, size_t& out_asset_index, std::string& error,
                          uint8_t upgrade_flags = 0u);
  bool ensure_primary_car_active(size_t asset_index);
  Showroom* ensure_guest_car(size_t asset_index, size_t clone_index = 0u, bool allow_sync = true);
  void drain_ready_guest_clones();
  void update_guest_instances(const double m_inv_d[16], const std::array<float, 3>& eye,
                              std::span<const GpuCarPose> cars);
  void update_showcase_mesh();

  Renderer& r_;
  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  std::unique_ptr<Showroom> primary_;
  std::vector<CarAssetSlot> cars_;
  size_t primary_asset_idx_ = SIZE_MAX;
  ColorGradingController grading_;
  WorldPropsOverlay overlay_;
  CockpitGaugeQuad cockpit_gauge_;
  std::vector<WorldVertex> overlay_scratch_;
  std::vector<world::SkidVertex> skid_asphalt_scratch_;
  std::vector<world::SkidVertex> skid_rut_scratch_;
  std::vector<world::ParticleSprite> alpha_part_scratch_;
  std::vector<world::ParticleSprite> add_part_scratch_;
  std::vector<std::string> part_tex_scratch_;
  std::vector<world::DebrisVertex> debris_scratch_;
  std::vector<Showroom::ShowcaseVertex> showcase_pgeo_verts_;
  std::vector<Showroom::ShowcaseVertex> showcase_transformed_;
  world::SkyLightingSample sky_sample_{};
  StudioInteriorLighting studio_lighting_{};
  double world_origin_x_ = 0.0;
  double world_origin_z_ = 0.0;
  size_t world_chunk_count_ = 0;
  size_t crowd_spectators_ = 0;
  int moon_phase_ = 2;
  float last_frame_time_sec_ = 0.0f;
  bool has_last_frame_time_ = false;
  bool showroom_interior_ = false;
  bool driver_hidden_ = false;
  bool has_xpr_cubemap_ = false;
  bool vfx_initialized_ = false;
  bool world_glows_synced_ = false;
  uint64_t last_streamed_glow_gen_ = 0u;
  struct AsyncWorldState;
  std::shared_ptr<AsyncWorldState> async_world_;
  struct MaterialLightingState;
  std::shared_ptr<MaterialLightingState> mat_lighting_;
  void apply_material_lighting_to_tod(world::TodState& tod, bool dynamic_tod_active) const;
  void apply_material_lighting_to_frame(ShowroomFrame& frame, bool dynamic_tod_active) const;
  size_t configure_guest_instance_paint(size_t asset_index, const Showroom& guest, const GpuCarPose& ci,
                                        Showroom::Instance& inst) const;
  std::unique_ptr<AsyncGuestCloner> guest_cloner_;
  void (*stop_car_prefetch_fn_)(SceneHost*) = nullptr;
  bool mirror_enabled_ = false;
  bool guest_mirror_valid_ = false;
  float guest_mirror_vp_[16]{};
  std::array<float, 3> guest_mirror_eye_{0.0f, 0.0f, 0.0f};

 public:
  void invalidate_world_hiz() {
    if (primary_) primary_->invalidate_world_hiz();
  }
};

}  // namespace carview
