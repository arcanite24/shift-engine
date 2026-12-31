// Persistent bounded LRU streaming cache and async snapshot structures for
// OpenWorldBackend (zero-stutter background world streaming across recentering).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "world/world_backend.h"

namespace fh1 {
struct PgeoLightMapTile;
}  // namespace fh1

namespace world {

struct CachedBatchGroup;
struct StreamedAnimProp;
struct StreamedLightGlow;
struct StreamedCrowdSpot;

struct OpenWorldCacheStats {
  uint64_t rmb_hits = 0;
  uint64_t rmb_misses = 0;
  uint64_t pvsz_hits = 0;
  uint64_t pvsz_misses = 0;
  uint64_t pgeo_hits = 0;
  uint64_t pgeo_misses = 0;
  uint64_t fiz_hits = 0;
  uint64_t fiz_misses = 0;
};

struct CachedRmbData {
  std::vector<uint8_t> raw;
  ft360::RenderModel model;
  bool is_world_space = false;
  bool valid = false;
};

struct LoadedFizTile {
  std::shared_ptr<const ft360::FizTile> tile;
  uint32_t cell = 0;
};

struct StreamedPlacedProp {
  uint32_t mid = 0;
  uint32_t oid = 0xFFFFFFFFu;
  uint8_t lod_rank = 3u;
  int64_t qx = 0;
  int64_t qz = 0;
  double dist2 = 0.0;
  ft360::Placement placement{};
  PvsLodSpec pvs_lod{};
};

struct StreamedAnimProp {
  std::string pgeo_name;
  std::array<float, 3> pos{};
  float yaw = 0.0f;
  float scale = 1.0f;
  std::array<std::array<float, 3>, 3> linear{{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};
  bool has_linear = false;
};

struct StreamedLightGlow {
  std::array<float, 3> pos{};
  std::array<float, 3> color{1.0f, 0.80f, 0.45f};
  float radius = 0.70f;
  float point_radius = 0.0f;
  float point_intensity = 0.0f;
  bool is_streetlamp = true;
  std::array<float, 3> direction{0.0f, -1.0f, 0.0f};
  float shaft_length = 0.0f;
  bool is_shaft = false;
};

struct StreamedLightMapTile {
  std::array<float, 2> origin_xz{};
  float cell_size_m = 128.0f;
  uint32_t tile_ix = 0u;
  uint32_t tile_iz = 0u;
  uint32_t tex_ref = 0u;
  std::shared_ptr<const fh1::PgeoLightMapTile> tile;
};

struct StreamedCrowdSpot {
  std::array<float, 3> origin{};
  float dir_x = 1.0f;
  float dir_z = 0.0f;
  float face_x = 0.0f;
  float face_z = 1.0f;
  int count = 8;
  float spacing = 1.15f;
  uint8_t crowd_flags = 1u;  // 0-based PgeoCrowdChar::flags (default 1 = Stand, 0xFF = unknown)
  bool sitting = false;
  bool stage_lit = false;
};

struct StreamedPgeoExtras {
  uint64_t generation = 0;
  std::vector<StreamedAnimProp> anim_props;
  std::vector<StreamedLightGlow> light_glows;
  std::vector<StreamedLightMapTile> light_maps;
  std::vector<StreamedCrowdSpot> crowd_spots;
};

// Publishes/queries the latest kind-3/4/5/6 procedural .pgeo props, glows, and crowds
// gathered from active open-world hex PVS zones.
void publish_streamed_pgeo_extras(StreamedPgeoExtras extras);
uint64_t streamed_pgeo_extras_generation();
StreamedPgeoExtras latest_streamed_pgeo_extras();
std::shared_ptr<const StreamedPgeoExtras> latest_streamed_pgeo_extras_shared();
std::array<float, 3> sample_streamed_world_lightmap_rgb(double world_x, double world_z);

struct HexPvsGatherResult {
  std::vector<uint32_t> primary_world_ids;
  std::vector<uint32_t> secondary_world_ids;
  std::unordered_map<uint32_t, PvsLodSpec> world_lod_specs;
  std::vector<StreamedPlacedProp> placed_items;
  std::vector<WorldVisualBatch> billboard_batches;
  StreamedPgeoExtras pgeo_extras;
  bool has_pgeo_extras = false;
  bool active_zone_pvs = false;
};

// Independent Priority-0 collision ground snapshot (published at simulation boundary).
struct OpenWorldCollisionSnapshot {
  double focus_x = 0.0;
  double focus_z = 0.0;
  double radius_m = 420.0;
  int active_route = 0;
  size_t loaded_fiz_tiles = 0;
  std::shared_ptr<drive::MeshGround> ground;
  bool valid = false;
};

// Self-contained open-world streaming snapshot assembled off-thread and committed
// atomically on the main thread (collision BVH8 + filtered scenery + visual batches).
struct OpenWorldStreamSnapshot {
  double focus_x = 0.0;
  double focus_z = 0.0;
  double radius_m = 450.0;
  double origin_x = 0.0;
  double origin_z = 0.0;
  int active_route = 0;
  size_t loaded_fiz_tiles = 0;
  std::shared_ptr<drive::MeshGround> ground;
  WorldBounds bounds{};
  std::vector<WorldTriangle> scenery;
  std::vector<WorldVisualBatch> visual_batches;
  std::vector<std::shared_ptr<const CachedBatchGroup>> cached_batch_groups;
  StreamedPgeoExtras pgeo_extras;
  bool has_pgeo_extras = false;
  bool valid = false;
};

// Thread-safe persistent bounded LRU cache for parsed .rmb.bin, .pvsz, .pgeo,
// and .fiz tiles plus VFS collision surface physics and lattice occupancy.
struct OpenWorldStreamCache {
  static constexpr size_t kDefaultMaxCollisionTiles = 100u;

  using MaterialFallbackFn = std::function<bool(std::span<const uint8_t>, ft360::RenderModel&,
                                                const std::unordered_map<uint32_t, std::string>&)>;

  OpenWorldStreamCache();
  ~OpenWorldStreamCache();
  OpenWorldStreamCache(const OpenWorldStreamCache&) = delete;
  OpenWorldStreamCache& operator=(const OpenWorldStreamCache&) = delete;

  void clear();
  void load_surfaces(const shift::vfs::VirtualFileSystem& vfs);
  void set_occupied_cells(const ft360::ColIndex& col_index);
  void set_active_route(int route);
  int active_route() const;
  void set_guest_hidden_oids(std::shared_ptr<const std::vector<uint32_t>> sorted_oids);
  static bool is_oid_hidden(const std::vector<uint32_t>* sorted_oids, uint32_t oid);
  void set_floor_y(float y);
  float floor_y() const;
  OpenWorldCacheStats stats() const;

  // Gathers up to `max_tiles` nearby .fiz tiles from the persistent LRU cache,
  // filters car-collidable triangles (CameraCollision/flags/route/8m apron),
  // and builds a BVH8 MeshGround + filtered debug scenery.
  bool gather_collision_window(const shift::vfs::StreamingZipArchive& bin_zip, const ft360::ColIndex& col_index,
                               double focus_x, double focus_z, double radius_m, int active_route,
                               std::vector<LoadedFizTile>& out_tiles, std::shared_ptr<drive::MeshGround>& out_ground,
                               std::vector<WorldTriangle>& out_scenery,
                               size_t max_tiles = kDefaultMaxCollisionTiles) const;
  bool build_route_ground(const shift::vfs::StreamingZipArchive& bin_zip, const ft360::ColIndex& col_index,
                          std::span<const ft360::ColRecord> records, int active_route,
                          std::shared_ptr<drive::MeshGround>& out_ground) const;

  // Fetches or parses & caches a .rmb.bin model with materials already resolved.
  std::shared_ptr<const CachedRmbData> get_or_load_rmb(const shift::vfs::StreamingZipArchive& bin_zip,
                                                       const std::string& member_path,
                                                       const std::unordered_map<uint32_t, std::string>& zip_tex_map,
                                                       const MaterialFallbackFn& fallback_fn) const;

  // Warms uncached .rmb.bin members via offset-sorted coalesced I/O + parallel parse.
  bool is_rmb_cached(const std::string& member_path) const;
  void ingest_rmb_bytes(const std::string& member_path, std::vector<uint8_t> raw,
                        const std::unordered_map<uint32_t, std::string>& zip_tex_map,
                        const MaterialFallbackFn& fallback_fn) const;
  void prefetch_rmbs_parallel(const shift::vfs::StreamingZipArchive& bin_zip,
                              std::span<const std::string* const> member_paths,
                              const std::unordered_map<uint32_t, std::string>& zip_tex_map,
                              const MaterialFallbackFn& fallback_fn) const;

  // Gathers 4-ring hex-grid PVS zones (.pvsz + .pgeo) through persistent LRU
  // caches using un-truncated 16-bit placement route IDs.
  void gather_hex_pvs_zones(const shift::vfs::StreamingZipArchive& bin_zip, const ft360::HexGrid& hex_grid,
                            const ft360::PvsObjectTable& pvs_table, const ft360::PvszLookup& pvsz_lookup,
                            const ft360::FilenameMap& filename_map, double focus_x, double focus_y, double focus_z,
                            double prop_rad, int active_route, HexPvsGatherResult& out) const;

 private:
  bool build_collision_tiles(const shift::vfs::StreamingZipArchive& bin_zip, const ft360::ColIndex& col_index,
                             std::span<const ft360::ColRecord> records, int active_route, size_t max_tiles,
                             std::vector<LoadedFizTile>& out_tiles, std::shared_ptr<drive::MeshGround>& out_ground,
                             std::vector<WorldTriangle>* scenery, uint64_t trace_id) const;
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// Collects unique world + placed-prop RMB member paths from a PVS gather and
// warms any cache misses in parallel before sequential LOD filtering.
void prefetch_gather_rmbs(const OpenWorldStreamCache& cache, const shift::vfs::StreamingZipArchive& bin_zip,
                          const HexPvsGatherResult& gather,
                          const std::unordered_map<uint32_t, std::string>& rmb_by_number,
                          const std::unordered_map<uint32_t, std::string>& zip_tex_map,
                          const OpenWorldStreamCache::MaterialFallbackFn& fallback_fn, size_t max_world_chunks,
                          size_t max_placed_props);

}  // namespace world
