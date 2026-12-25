// Thread-safe, heap-byte-accounted LRU cache of immutable render-ready geometry units
// plus resident-aware delta WorldGeometry assembly (Phase 2).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "showroom.h"

namespace shift::vfs {
class RangeReadAccumulator;
}
namespace world {
struct CachedBatchGroup;
class IWorldBackend;
struct MaterialProfile;
struct WorldVisualBatch;
}  // namespace world

namespace carview {

struct CachedRenderUnit {
  uint64_t unit_key = 0;
  double origin_x = 0.0;
  double origin_z = 0.0;
  size_t triangles = 0;
  size_t approx_bytes = 0;
  float near_prop_reach = 0.0f;
  std::vector<WorldVertex> vertices;  // relative to (origin_x, origin_z)
  std::vector<uint32_t> indices;      // localized per draw (0..vertex_count-1)
  std::vector<WorldGeometry::Draw> draws;
  std::vector<Showroom::StagedWorld::TreeRaw> trees;  // relative to (origin_x, origin_z)
  std::vector<std::pair<uint64_t, std::vector<gpuworld::PropSpan>>> prop_spans;
  std::vector<uint32_t> all_textures;
  std::vector<uint32_t> required_base_textures;
  size_t material_count = 0;
};

class WorldRenderChunkCache {
 public:
  explicit WorldRenderChunkCache(size_t max_bytes = default_budget_bytes());
  static size_t default_budget_bytes();
  std::shared_ptr<const CachedRenderUnit> find(uint64_t key);
  void insert(std::shared_ptr<const CachedRenderUnit> unit);
  void clear();
  size_t bytes() const;
  uint64_t hits() const;
  uint64_t misses() const;

 private:
  struct Entry {
    std::shared_ptr<const CachedRenderUnit> value;
    size_t bytes = 0;
    std::list<uint64_t>::iterator lru_it;
  };
  mutable std::mutex mutex_;
  std::unordered_map<uint64_t, Entry> map_;
  std::list<uint64_t> lru_;
  size_t bytes_ = 0;
  size_t max_bytes_ = 512u << 20;
  uint64_t hits_ = 0;
  uint64_t misses_ = 0;
};

namespace world_chunk_cache {

// Partitions decoded batch groups + extra batches into deterministic canonical render units
// (one unit per world chunk, one unit per 64 m prop cell, one unit per 96 m billboard cell),
// resolves cache hits in O(1), and builds cache misses in parallel via fh1::parallel_for.
bool build_units_for_snapshot(WorldRenderChunkCache& cache, const world::IWorldBackend& backend,
                              std::span<const std::shared_ptr<const world::CachedBatchGroup>> batch_groups,
                              std::span<const world::WorldVisualBatch> extra_batches, const world::MaterialProfile& mat,
                              Showroom* primary, const std::atomic<bool>* cancel_flag,
                              shift::vfs::RangeReadAccumulator* io_accum,
                              std::vector<std::shared_ptr<const CachedRenderUnit>>& out_units, size_t& out_new_textures,
                              std::string& out_error,
                              std::vector<std::shared_ptr<const WorldTextureData>>* out_textures = nullptr);

void assemble_delta_geometry(std::span<const std::shared_ptr<const CachedRenderUnit>> units,
                             const std::unordered_set<uint64_t>& live_keys, bool omit_live_verts, double target_ox,
                             double target_oz, WorldGeometry& out_geom,
                             std::vector<Showroom::StagedWorld::TreeRaw>& out_trees,
                             std::vector<std::pair<uint64_t, std::vector<gpuworld::PropSpan>>>& out_prop_spans,
                             std::vector<uint32_t>& out_pins, std::vector<uint32_t>& out_required_base,
                             size_t& out_chunk_count, bool merge_static_draws = false);

}  // namespace world_chunk_cache
}  // namespace carview
