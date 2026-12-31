// Unified World & Track Architecture (ARCH-17..ARCH-20).
#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "forzatech360/crowd.h"
#include "forzatech360/placements.h"
#include "forzatech360/rmb.h"
#include "forzatech360/world_texture.h"
#include "shift/vfs/vfs.h"
#include "world/hex_pvs_active_zone.h"
#include "world/mesh_collision_world.h"
#include "world/world_material_constants.h"

namespace world {
struct CachedBatchGroup;
struct OpenWorldCollisionSnapshot;
struct OpenWorldStreamCache;
struct OpenWorldStreamSnapshot;
struct StreamedPgeoExtras;

enum class WorldKind : uint8_t { kOpenWorld = 0, kCircuit = 1, kPointToPoint = 2 };

struct WorldManifest {
  std::string game_id, world_name, ribbon_name = "ribbon_00";
  WorldKind kind = WorldKind::kOpenWorld;
  std::string bin_zip_vpath, col_vpath, pvs_vpath, hex_vpath, pvsz_lookup_vpath, filename_map_vpath;
  std::string track_settings_vpath, cubemap_vpath, crowd_vpath, mlp_stem;
  std::string pvs_patch_vpath, sh_probe_vpath, patch_bin_prefix;
  uint32_t tod_index = 0u;
  bool is_showroom = false;
  std::array<float, 3> default_spawn{0.0f, 1.0f, 0.0f};
  float default_heading_rad = 0.0f;
};

WorldManifest make_fh1_colorado_manifest();
WorldManifest make_fh2_anthem_manifest();
WorldManifest make_fm3_circuit_manifest(std::string_view track_name, std::string_view ribbon = "ribbon_00");

// Resolves world-space spawn coordinates {x, y, z} for a named open-world hub.
bool try_hub_spawn_for_name(std::string_view hub_name, std::array<float, 3>& out_pos,
                            float* out_heading_rad = nullptr);
std::array<float, 3> hub_spawn_for_name(std::string_view hub_name);

// Static baked lighting & track settings parsed from FM3/FM4/FH TrackSettings.xml (ARCH-23).
struct CircuitTrackLighting {
  float skybox_height_offset = 0.0f;
  std::array<float, 3> ambient_rgb{0.25f, 0.25f, 0.25f};
  std::array<float, 3> sh_top_rgb{0.35f, 0.35f, 0.35f};
  std::array<float, 3> sh_bottom_rgb{0.05f, 0.05f, 0.05f};
  std::array<float, 3> sh_dir_rgb{0.90f, 0.86f, 0.75f};

  std::array<float, 3> sun_dir{0.46f, 0.76f, -0.45f};
  bool has_sun_dir = false;
  std::array<float, 3> shadow_color_rgb{0.35f, 0.35f, 0.35f};
  std::array<float, 3> light_color_rgb{1.0f, 0.96f, 0.88f};
  std::array<float, 3> dark_color_rgb{0.18f, 0.20f, 0.24f};

  bool fog_enabled = false;
  std::array<float, 3> fog_color_rgb{0.74f, 0.80f, 0.88f};
  float fog_near = 150.0f, fog_far = 2500.0f, fog_far_density = 0.0f;

  float bloom_cutoff = 1.0f, bloom_scale = 1.0f, tone_map_white_point = 255.0f;
  float tone_map_dark_white_point = 255.0f, tone_map_black_point = 0.0f, tone_map_dark_black_point = 0.0f;
  float tone_map_gamma = 1.0f, tone_map_dark_gamma = 1.0f, tone_map_delay = 0.02f;
  float track_lum_min = 0.0f, track_lum_max = 0.0f, track_cockpit_lum_min = 0.0f, track_cockpit_lum_max = 0.0f;
  float road_specular = 1.0f, road_glossiness = 24.0f;
  std::array<float, 3> crowd_dark_rgb{0.501f, 0.521f, 0.541f};
  std::array<float, 3> crowd_light_rgb{1.5f, 1.5f, 1.5f};
  float crowd_sprite_dist = 60.0f;
  float sh_env_map_top = 1.0f, sh_env_map_bottom = 0.15f, cubemap_far_distance = 750.0f;
  float ibl_ambient_scale = 1.0f, ibl_direct_scale = 1.0f;
  std::array<float, 6> filmic_hable{0.151f, 0.038f, 0.566f, 0.210f, 0.003f, 0.141f};
  float filmic_white = 1.50f, filmic_exposure = 0.0f, desaturate_amount = 0.94f, bloom_persist = 0.0f;
  std::array<float, 4> exp_ext_keys{0.0f, 16.0f, 65.0f, 80.0f}, exp_ext_ev{0.0f, 0.0f, 0.0f, 0.0f};
  std::array<float, 4> exp_cp_keys{0.0f, 10.0f, 65.0f, 72.0f}, exp_cp_ev{0.0f, 0.0f, 0.0f, 0.0f};
  uint32_t skybox_index = 0u;
  bool has_filmic_tone = false, has_adaptive_exp = false, has_cockpit_exp = false;
  bool has_ibl_settings = false, dynamic_cubemap = true, parsed = false;
};

bool parse_track_settings_xml(std::string_view xml, CircuitTrackLighting& out);

// Regional post-processing zones parsed from FH2 PostProcessingZones_Safe.xml (FH2-15).
struct WorldPostZone {
  std::string name;
  std::string color_grading_day;
  std::string color_grading_night;
  std::string fog_preset;
  std::vector<std::array<float, 6>> triangles_xz;  // x0, z0, x1, z1, x2, z2
};

struct WorldPostGradingSample {
  std::string zone_name;
  std::array<float, 3> tint_rgb{1.0f, 1.0f, 1.0f};
  std::array<float, 3> fog_rgb{0.72f, 0.84f, 0.95f};
  float fog_density = 1.0f;
  float warmth = 0.0f;       // [-0.25..+0.25] subtle regional warmth shift
  float saturation = 1.0f;   // [0.85..1.20]
  bool matched = false;
};

bool parse_post_processing_zones_xml(std::string_view xml, std::vector<WorldPostZone>& out_zones);
WorldPostGradingSample sample_post_processing_zones(std::span<const WorldPostZone> zones, double x, double z);

// Parses an uncompressed 16x16x16 32-bit 3D volume DDS color-grading LUT
// (e.g. ColorGradingLookup.dds / ColorGradingLookup_Night.dds) into tightly
// packed RGBA8 bytes (16 * 16 * 16 * 4 = 16384 bytes) in (x, y, z) order.
bool parse_dds_3d_lut_rgba16(std::span<const uint8_t> dds_bytes, std::vector<uint8_t>& out_rgba16x16x16);

// Material classification flags for GPU-ready world/track batches.
enum WorldMaterialFlags : uint32_t {
  kMatTextured = 1u << 0,
  kMatCutout = 1u << 1,
  kMatWater = 1u << 2,
  kMatRoad = 1u << 3,
  kMatDecal = 1u << 4,
  kMatSky = 1u << 5,
  kMatFoliage = 1u << 6,
  kMatEmissive = 1u << 7,
  kMatProp = 1u << 8,
};

struct WorldVisualVertex {
  std::array<float, 3> pos{};
  std::array<float, 3> normal{0.0f, 1.0f, 0.0f}, tangent{0.0f, 0.0f, 0.0f};
  std::array<float, 2> uv0{}, uv1{};
  float uv2[2] = {0.0f, 0.0f};
  uint32_t rgba = 0xFFFFFFFFu;
};

struct WorldVisualBatch {
  std::vector<WorldVisualVertex> vertices;
  std::vector<uint32_t> indices;
  std::array<float, 3> aabb_min{};
  std::array<float, 3> aabb_max{};
  uint32_t tex_record_id = 0;
  std::string tex_member_hint;
  std::string effect_name;
  uint32_t material_flags = 0;
  std::array<float, 4> uv_scale_offset{1.0f, 1.0f, 0.0f, 0.0f};
  std::array<float, 4> tint_rgba{1.0f, 1.0f, 1.0f, 1.0f};
  uint8_t lod_tier = 0;

  // Secondary texture slots (record ID + member hint for each).
  uint32_t layer_b_tex_id = 0;
  std::string layer_b_tex_hint;
  uint32_t splat_tex_id = 0;
  std::string splat_tex_hint;
  uint32_t light_map_tex_id = 0;
  std::string light_map_tex_hint;
  uint32_t normal_map_tex_id = 0;
  std::string normal_map_tex_hint;
  uint32_t ao_map_tex_id = 0;
  std::string ao_map_tex_hint;
  uint32_t layer_c_tex_id = 0;
  std::string layer_c_tex_hint;
  uint32_t spec_map_tex_id = 0, cubemap_tex_id = 0;
  std::string spec_map_tex_hint, cubemap_tex_hint;
  WorldMaterialConstants mat_consts;

  uint8_t layers = 0, blend_mode = 0;  // layers: 0..4; blend: 0..3
  float tiling[4] = {1.0f, 1.0f, 1.0f, 1.0f}, tiling_c[2] = {1.0f, 1.0f}, decal_noise_c4[2] = {1.0f, 1.0f};
  float emissive_force = 0.0f;
  uint8_t is_emissive_map = 0, is_road = 0, anim_flag = 0;  // emissive: 0/1/2; road: 1=surf, 2=noise, 4=mod
  bool is_interior = false, has_lm_params = false;
  float lm_scale = 1.0f, ao_floor = 0.0f;
  float road_spec_scale = 0.60f, road_glossiness = 24.0f, refl_strength = 0.0f;
  bool has_water_normal_b = false, is_decal_noise = false, is_grass = false, has_placement_origin = false;
  int32_t rmb_member = -1;
  uint32_t world_oid = 0xFFFFFFFFu;
  std::array<float, 3> placement_origin{};
  PvsLodSpec pvs_lod{};
};

// Locates `<pgeo_stem>.pgeo` (case-insensitive) inside `media/animatedobjects.zip` (or VFS),
// parses its animated/RMB geometry, and resolves sibling `.xds` texture member hints.
bool load_animated_object_pgeo_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view pgeo_stem,
                                        std::vector<WorldVisualBatch>& out_batches, std::string* error = nullptr);

// Decodes a world texture from the VFS, including `archive.zip::member` hints and `.xds` members
// inside `media/animatedobjects.zip`.
bool decode_world_texture_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view member_hint,
                                   ft360::WorldTexture& out, std::string* error = nullptr);

// Renderable world/track triangle batch decoded from .rmb.bin or collision mesh.
struct WorldTriangle {
  std::array<float, 3> a{}, b{}, c{};
  std::array<float, 3> normal{0.0f, 1.0f, 0.0f};
  std::array<float, 3> color{0.45f, 0.45f, 0.48f};
  uint8_t surface = 0;
};

struct WorldBounds {
  std::array<float, 3> min_pt{0.0f, 0.0f, 0.0f};
  std::array<float, 3> max_pt{0.0f, 0.0f, 0.0f};
  bool valid = false;
};

// Title-agnostic world/track backend interface (ARCH-17).
class IWorldBackend {
 public:
  virtual ~IWorldBackend() = default;

  virtual WorldKind kind() const = 0;
  virtual const WorldManifest& manifest() const = 0;
  virtual bool loaded() const = 0;
  virtual const ICollisionWorld& collision() const = 0;
  virtual const WorldBounds& bounds() const = 0;
  virtual const CircuitTrackLighting& lighting() const = 0;
  virtual std::span<const WorldTriangle> scenery_triangles() const = 0;
  virtual std::span<const WorldVisualBatch> visual_batches() const { return {}; }
  virtual std::span<const ft360::CrowdSpectator> crowd_instances() const { return {}; }
  virtual bool read_world_texture(uint32_t /*tex_record_id*/, std::string_view /*member_hint*/,
                                  ft360::WorldTexture& /*out*/, std::string* /*error*/ = nullptr) const {
    return false;
  }
  virtual void read_world_textures_batched(std::span<const std::pair<uint32_t, std::string_view>> reqs,
                                           std::vector<ft360::WorldTexture>& out, std::vector<uint8_t>& out_ok) const;
  virtual float floor_y() const { return 0.0f; }
  virtual uint64_t visual_generation() const { return 0; }
  virtual bool update_visual_stream(double /*focus_x*/, double /*focus_z*/, double /*radius_m*/) { return false; }
  virtual bool update_streaming(double focus_x, double focus_z, double radius_m = 450.0) {
    return update_visual_stream(focus_x, focus_z, radius_m);
  }
  virtual bool needs_stream_recenter(double /*x*/, double /*z*/, double /*desired_radius_m*/ = 0.0) const {
    return false;
  }
  virtual bool needs_collision_recenter(double /*x*/, double /*z*/) const { return false; }
  virtual bool gather_collision_snapshot_async(double, double, double, OpenWorldCollisionSnapshot&) const {
    return false;
  }
  virtual bool commit_collision_snapshot(OpenWorldCollisionSnapshot&&) { return false; }
  virtual bool gather_stream_snapshot_async(double, double, double, OpenWorldStreamSnapshot&) const { return false; }
  virtual bool can_commit_stream_snapshot(const OpenWorldStreamSnapshot&) const { return true; }
  virtual bool commit_stream_snapshot(OpenWorldStreamSnapshot&&) { return false; }
  virtual void set_active_route(int /*route*/) {}
  virtual void set_guest_hidden_oids(std::shared_ptr<const std::vector<uint32_t>> /*sorted_oids*/) {}
  virtual bool pin_route_collision(std::span<const drive::Vec3>) { return false; }
  virtual int active_route() const { return 0; }
  virtual WorldPostGradingSample sample_post_zone(double /*x*/, double /*z*/) const { return {}; }
  virtual size_t post_zone_count() const { return 0; }
  virtual bool start_background_extent_warming() { return false; }
  virtual std::string summary() const = 0;
};

// Parameterized ForzaTech 360 Open-World backend (FH1 Colorado & FH2 Anthem, ARCH-18).
class OpenWorldBackend final : public IWorldBackend {
 public:
  static constexpr double kStreamRecenterDistanceM = 120.0;
  OpenWorldBackend();
  ~OpenWorldBackend() override;
  bool open_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const WorldManifest& manifest,
                     double focus_x = 0.0, double focus_z = 0.0, double radius_m = 450.0,
                     std::string* error = nullptr);

  WorldKind kind() const override { return WorldKind::kOpenWorld; }
  const WorldManifest& manifest() const override { return manifest_; }
  bool loaded() const override { return loaded_; }
  const ICollisionWorld& collision() const override { return collision_; }
  const WorldBounds& bounds() const override { return bounds_; }
  const CircuitTrackLighting& lighting() const override { return lighting_; }
  std::span<const WorldTriangle> scenery_triangles() const override { return scenery_; }
  std::span<const WorldVisualBatch> visual_batches() const override { return visual_batches_; }
  std::span<const ft360::CrowdSpectator> crowd_instances() const override { return crowd_.spectators; }
  bool read_world_texture(uint32_t tex_record_id, std::string_view member_hint, ft360::WorldTexture& out,
                          std::string* error = nullptr) const override;
  void read_world_textures_batched(std::span<const std::pair<uint32_t, std::string_view>> reqs,
                                   std::vector<ft360::WorldTexture>& out, std::vector<uint8_t>& out_ok) const override;
  float floor_y() const override { return floor_y_; }
  uint64_t visual_generation() const override { return visual_generation_; }
  bool update_visual_stream(double focus_x, double focus_z, double radius_m) override;
  bool update_streaming(double focus_x, double focus_z, double radius_m = 450.0) override;
  bool needs_stream_recenter(double fx, double fz, double desired_radius_m = 0.0) const override;
  bool needs_collision_recenter(double fx, double fz) const override;
  bool gather_collision_snapshot_async(double fx, double fz, double r, OpenWorldCollisionSnapshot& out) const override;
  bool commit_collision_snapshot(OpenWorldCollisionSnapshot&& snapshot) override;
  bool gather_stream_snapshot_async(double fx, double fz, double r, OpenWorldStreamSnapshot& out) const override;
  bool can_commit_stream_snapshot(const OpenWorldStreamSnapshot& snapshot) const override;
  bool commit_stream_snapshot(OpenWorldStreamSnapshot&& snapshot) override;
  void set_active_route(int route) override;
  void set_guest_hidden_oids(std::shared_ptr<const std::vector<uint32_t>> sorted_oids) override;
  bool pin_route_collision(std::span<const drive::Vec3> samples) override;
  int active_route() const override { return active_route_; }
  WorldPostGradingSample sample_post_zone(double x, double z) const override {
    return sample_post_processing_zones(post_zones_, x, z);
  }
  size_t post_zone_count() const override { return post_zones_.size(); }
  bool start_background_extent_warming() override;
  std::string summary() const override;

  const ft360::ColIndex& col_index() const { return col_index_; }
  const ft360::HexGrid& hex_grid() const { return hex_grid_; }
  const ft360::PvsObjectTable& pvs_table() const { return pvs_table_; }
  const ft360::CrowdData& crowd_data() const { return crowd_; }
  uint32_t fpvs_version() const { return fpvs_version_; }
  size_t loaded_fiz_tiles() const { return loaded_tiles_; }
  double stream_focus_x() const { return stream_focus_x_; }
  double stream_focus_z() const { return stream_focus_z_; }

 private:
  bool reload_collision_window(double fx, double fz, double r, std::vector<ft360::FizTile>& out_tiles);
  bool stream_visual_batches(double fx, double fz, double r);
  bool stream_visual_batches_into(double fx, double fz, double r, double fy, int route,
                                  const std::vector<WorldTriangle>& scenery_ref,
                                  std::vector<WorldVisualBatch>& out_batches, WorldBounds& out_bounds,
                                  StreamedPgeoExtras* out_pgeo_extras = nullptr,
                                  std::vector<std::shared_ptr<const CachedBatchGroup>>* out_groups = nullptr) const;
  WorldManifest manifest_;
  std::unique_ptr<OpenWorldStreamCache> stream_cache_;
  bool loaded_ = false;
  bool have_col_ = false;
  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  std::unique_ptr<shift::vfs::StreamingZipArchive> bin_zip_;
  ft360::ColIndex col_index_;
  ft360::HexGrid hex_grid_;
  ft360::PvsObjectTable pvs_table_;
  std::vector<uint32_t> fallback_pvs_tex_ids_;
  ft360::PvszLookup pvsz_lookup_;
  ft360::FilenameMap filename_map_;
  std::unordered_map<uint32_t, std::string> zip_tex_map_;
  std::vector<std::string> rmb_members_;
  std::unordered_map<uint32_t, std::string> rmb_by_number_;
  uint32_t fpvs_version_ = 0;
  size_t loaded_tiles_ = 0;
  float floor_y_ = 0.0f;
  double stream_focus_x_ = 0.0;
  double stream_focus_z_ = 0.0;
  double stream_radius_m_ = 450.0;
  bool has_stream_focus_ = false;
  int active_route_ = 0;
  uint64_t visual_generation_ = 0;
  MeshCollisionWorld collision_;
  WorldBounds bounds_;
  CircuitTrackLighting lighting_;
  std::vector<WorldTriangle> scenery_;
  std::vector<WorldVisualBatch> visual_batches_;
  std::vector<WorldPostZone> post_zones_;
  ft360::CrowdData crowd_;
};
// ForzaTech 360 Circuit-Track backend (FM3 & FM4, ARCH-19 & ARCH-20).
class CircuitTrackBackend final : public IWorldBackend {
 public:
  ~CircuitTrackBackend() override;
  bool open_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const WorldManifest& manifest,
                     size_t max_rmb_models = 0, std::string* error = nullptr);
  WorldKind kind() const override { return WorldKind::kCircuit; }
  const WorldManifest& manifest() const override { return manifest_; }
  bool loaded() const override { return loaded_; }
  const ICollisionWorld& collision() const override { return collision_; }
  const WorldBounds& bounds() const override { return bounds_; }
  const CircuitTrackLighting& lighting() const override { return lighting_; }
  std::span<const WorldTriangle> scenery_triangles() const override { return scenery_; }
  std::span<const WorldVisualBatch> visual_batches() const override { return visual_batches_; }
  std::span<const ft360::CrowdSpectator> crowd_instances() const override { return crowd_.spectators; }
  bool read_world_texture(uint32_t tex_record_id, std::string_view member_hint, ft360::WorldTexture& out,
                          std::string* error = nullptr) const override;
  void read_world_textures_batched(std::span<const std::pair<uint32_t, std::string_view>> reqs,
                                   std::vector<ft360::WorldTexture>& out, std::vector<uint8_t>& out_ok) const override;
  float floor_y() const override { return floor_y_; }
  std::string summary() const override;
  const ft360::ColIndex& col_index() const { return col_index_; }
  const ft360::PvsObjectTable& pvs_table() const { return pvs_table_; }
  const ft360::CrowdData& crowd_data() const { return crowd_; }
  uint32_t fpvs_version() const { return fpvs_version_; }
  size_t col_tile_count() const { return col_tiles_.size(); }
  size_t rmb_models_loaded() const { return rmb_loaded_; }

 private:
  WorldManifest manifest_;
  bool loaded_ = false;
  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  std::unique_ptr<shift::vfs::StreamingZipArchive> bin_zip_;
  std::unordered_map<std::string, std::string> loose_basename_map_;
  ft360::ColIndex col_index_;
  std::vector<ft360::FizTile> col_tiles_;
  ft360::PvsObjectTable pvs_table_;
  std::vector<uint32_t> fallback_pvs_tex_ids_;
  std::unordered_map<uint32_t, std::string> zip_tex_map_;
  uint32_t fpvs_version_ = 0;
  size_t rmb_loaded_ = 0;
  float floor_y_ = 0.0f;
  MeshCollisionWorld collision_;
  WorldBounds bounds_;
  CircuitTrackLighting lighting_;
  std::vector<WorldTriangle> scenery_;
  std::vector<WorldVisualBatch> visual_batches_;
  ft360::CrowdData crowd_;
};

}  // namespace world
