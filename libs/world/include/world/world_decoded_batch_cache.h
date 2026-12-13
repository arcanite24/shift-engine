// Thread-safe, heap-byte-accounted LRU cache of immutable decoded WorldVisualBatch
// groups per world-space RMB chunk and per static placed prop (Phase 2).
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <memory>
#include <mutex>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "fh1data/worker_pool.h"
#include "forzatech360/placements.h"
#include "shift/vfs/range_read_probe.h"
#include "world/streaming_policy.h"
#include "world/world_backend.h"

namespace world {

struct CachedBatchGroup {
  uint64_t unit_key = 0;
  bool is_placed_prop = false;
  std::array<float, 3> aabb_min{1e30f, 1e30f, 1e30f};
  std::array<float, 3> aabb_max{-1e30f, -1e30f, -1e30f};
  size_t triangle_count = 0;
  size_t approx_bytes = 0;
  std::vector<WorldVisualBatch> batches;
};

inline uint64_t batch_hash_mix(uint64_t h, uint64_t v) {
  h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
  return h;
}

inline uint64_t batch_hash_string(uint64_t h, std::string_view s) {
  for (unsigned char c : s) h = batch_hash_mix(h, uint64_t(c));
  return batch_hash_mix(h, uint64_t(s.size()));
}

inline uint64_t make_world_chunk_unit_key(std::string_view member_path, bool is_secondary, uint64_t suppression_hash) {
  uint64_t h = 0x517cc1b727220a95ull;
  h = batch_hash_string(h, member_path);
  h = batch_hash_mix(h, is_secondary ? 1ull : 0ull);
  h = batch_hash_mix(h, suppression_hash);
  return h == 0 ? 1ull : h;
}

inline uint64_t make_placed_prop_unit_key(std::string_view member_path, const fh1::Placement& pl) {
  uint64_t h = 0x9e3779b97f4a7c15ull;
  h = batch_hash_string(h, member_path);
  for (int i = 0; i < 3; ++i) {
    h = batch_hash_mix(h, uint64_t(std::llround(pl.offset[size_t(i)] * 1000.0)));
    for (int j = 0; j < 3; ++j) {
      h = batch_hash_mix(h, uint64_t(std::llround(pl.linear[size_t(i)][size_t(j)] * 10000.0)));
    }
  }
  return h == 0 ? 2ull : h;
}

inline size_t compute_batch_group_bytes(const CachedBatchGroup& g) {
  size_t bytes = sizeof(CachedBatchGroup) + g.batches.capacity() * sizeof(WorldVisualBatch);
  for (const auto& b : g.batches) {
    bytes += b.vertices.capacity() * sizeof(WorldVisualVertex);
    bytes += b.indices.capacity() * sizeof(uint32_t);
    bytes += b.tex_member_hint.capacity() + b.effect_name.capacity();
  }
  return bytes;
}

inline void finalize_batch_group_metadata(CachedBatchGroup& g) {
  g.aabb_min = {1e30f, 1e30f, 1e30f};
  g.aabb_max = {-1e30f, -1e30f, -1e30f};
  g.triangle_count = 0;
  for (const auto& b : g.batches) {
    g.triangle_count += b.indices.size() / 3u;
    for (int k = 0; k < 3; ++k) {
      if (b.aabb_min[size_t(k)] <= b.aabb_max[size_t(k)]) {
        g.aabb_min[size_t(k)] = std::min(g.aabb_min[size_t(k)], b.aabb_min[size_t(k)]);
        g.aabb_max[size_t(k)] = std::max(g.aabb_max[size_t(k)], b.aabb_max[size_t(k)]);
      }
    }
  }
  g.approx_bytes = compute_batch_group_bytes(g);
}

class WorldDecodedBatchCache {
 public:
  explicit WorldDecodedBatchCache(size_t max_bytes = default_budget_bytes()) : max_bytes_(max_bytes) {}

  static size_t default_budget_bytes() {
    size_t bytes = detect_streaming_policy().batch_cache_bytes;
    if (const char* e = std::getenv("SHIFT_WORLD_BATCH_CACHE_MB"); e && *e) {
      const long v = std::atol(e);
      if (v >= 64) bytes = size_t(v) << 20;
    }
    return bytes;
  }

  std::shared_ptr<const CachedBatchGroup> find(uint64_t key) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = map_.find(key);
    if (it == map_.end()) {
      ++misses_;
      return nullptr;
    }
    ++hits_;
    lru_.splice(lru_.begin(), lru_, it->second.lru_it);
    return it->second.value;
  }

  void insert(std::shared_ptr<const CachedBatchGroup> group) {
    if (!group || group->unit_key == 0) return;
    std::lock_guard<std::mutex> lock(mutex_);
    const uint64_t key = group->unit_key;
    auto it = map_.find(key);
    if (it != map_.end()) {
      lru_.splice(lru_.begin(), lru_, it->second.lru_it);
      return;
    }
    const size_t sz = std::max<size_t>(group->approx_bytes, sizeof(CachedBatchGroup));
    lru_.push_front(key);
    map_.emplace(key, Entry{std::move(group), sz, lru_.begin()});
    bytes_ += sz;
    while (bytes_ > max_bytes_ && lru_.size() > 1u) {
      const uint64_t victim = lru_.back();
      lru_.pop_back();
      if (auto vit = map_.find(victim); vit != map_.end()) {
        bytes_ -= std::min(bytes_, vit->second.bytes);
        map_.erase(vit);
      }
    }
  }

  void clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    map_.clear();
    lru_.clear();
    bytes_ = 0;
  }

  size_t bytes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return bytes_;
  }
  uint64_t hits() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return hits_;
  }
  uint64_t misses() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return misses_;
  }

 private:
  struct Entry {
    std::shared_ptr<const CachedBatchGroup> value;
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

namespace world_batch_cache {

struct Registry {
  std::mutex mutex;
  std::unordered_map<const void*, std::shared_ptr<WorldDecodedBatchCache>> by_backend;
};

inline Registry& registry() {
  static Registry reg;
  return reg;
}

inline std::shared_ptr<WorldDecodedBatchCache> for_backend(const void* key) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  auto& ptr = reg.by_backend[key];
  if (!ptr) ptr = std::make_shared<WorldDecodedBatchCache>();
  return ptr;
}

inline void erase(const void* key) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  reg.by_backend.erase(key);
}

template <typename RmbT, typename LodFilterT, typename SkipFn, typename ExtractFn, typename BoundsFn>
inline uint64_t compute_lod_suppression_hash(const RmbT& rmb, const LodFilterT& flt, bool is_sec, SkipFn&& skip_fn,
                                             ExtractFn&& extract_fn, BoundsFn&& bounds_fn) {
  uint64_t h = 0x100000001b3ull;
  for (size_t oi = 0; oi < rmb.objects.size(); ++oi) {
    const auto& obj = rmb.objects[oi];
    if (obj.vertex_count == 0 || obj.stride < 12 || skip_fn(obj.name, false)) continue;
    int lvl = -1;
    const std::string fam = extract_fn(obj.name, lvl);
    std::array<float, 3> mn{}, mx{};
    bounds_fn(obj, rmb, mn, mx);
    if (flt.is_object_suppressed(fam, lvl, mn, mx, is_sec)) h = batch_hash_mix(h, uint64_t(oi + 1u));
  }
  return h;
}

template <typename Fn>
inline void parallel_for_background(size_t count, Fn&& fn) {
  fh1::parallel_for(count, std::forward<Fn>(fn));
}

template <typename JobT, typename DecodeFn>
inline void run_parallel_cached_decode(const void* backend_key, const std::vector<JobT>& jobs, size_t max_visual_tris,
                                       DecodeFn&& decode_fn, std::vector<WorldVisualBatch>& out_batches,
                                       std::vector<std::shared_ptr<const CachedBatchGroup>>* out_batch_groups,
                                       WorldBounds& out_bounds, size_t& total_tris) {
  auto batch_cache = world_batch_cache::for_backend(backend_key);
  std::vector<std::shared_ptr<const CachedBatchGroup>> groups(jobs.size());
  auto* io_acc = shift::vfs::RangeReadProbe::current_accumulator();
  fh1::parallel_for(jobs.size(), [&jobs, &groups, &batch_cache, &decode_fn, io_acc](size_t ji) {
    shift::vfs::RangeReadProbe probe(io_acc);
    const auto& job = jobs[ji];
    if (auto hit = batch_cache->find(job.unit_key)) {
      groups[ji] = std::move(hit);
      return;
    }
    auto g = std::make_shared<CachedBatchGroup>();
    g->unit_key = job.unit_key;
    g->is_placed_prop = (job.placement != nullptr);
    decode_fn(job, g->batches);
    finalize_batch_group_metadata(*g);
    if (!g->batches.empty()) batch_cache->insert(g);
    groups[ji] = std::move(g);
  });
  for (auto& g : groups) {
    if (!g || g->batches.empty() || total_tris >= max_visual_tris) continue;
    total_tris += g->triangle_count;
    for (int k = 0; k < 3; ++k) {
      if (!out_bounds.valid) {
        out_bounds.min_pt[size_t(k)] = g->aabb_min[size_t(k)];
        out_bounds.max_pt[size_t(k)] = g->aabb_max[size_t(k)];
      } else {
        out_bounds.min_pt[size_t(k)] = std::min(out_bounds.min_pt[size_t(k)], g->aabb_min[size_t(k)]);
        out_bounds.max_pt[size_t(k)] = std::max(out_bounds.max_pt[size_t(k)], g->aabb_max[size_t(k)]);
      }
    }
    out_bounds.valid = true;
    if (out_batch_groups) {
      out_batch_groups->push_back(std::move(g));
    } else {
      out_batches.insert(out_batches.end(), g->batches.begin(), g->batches.end());
    }
  }
}

}  // namespace world_batch_cache
}  // namespace world
