#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace carview {

struct WorldUploadMetrics {
  uint64_t staged_vertex_bytes = 0;
  uint64_t staged_index_bytes = 0;
  uint64_t copied_vertex_bytes = 0;
  uint64_t copied_index_bytes = 0;
  uint32_t raw_copy_regions = 0;
  uint32_t coalesced_copy_regions = 0;
  uint32_t draws_total = 0;
  uint32_t draws_resident_hit = 0;
  uint32_t draws_uploaded = 0;
  uint32_t arena_deferred = 0;
  uint32_t arena_resets = 0;
  double table_build_ms = 0.0;
  uint32_t gpu_table_white = 0;
  uint32_t gpu_table_missing = 0;
  uint32_t gpu_table_rows = 0;
  uint32_t gpu_tree_count = 0;
  uint64_t vram_alloc_bytes = 0;
  uint64_t vram_device_usage = 0;
};

namespace stream_metrics {

struct Registry {
  std::mutex mutex;
  std::unordered_map<const void*, WorldUploadMetrics> by_host;
};

inline Registry& registry() {
  static Registry reg;
  return reg;
}

template <typename CopyT>
inline uint32_t count_coalesced_regions(const std::vector<CopyT>& copies, uint64_t& out_bytes) {
  out_bytes = 0;
  if (copies.empty()) return 0;
  uint32_t coalesced = 0;
  uint64_t prev_src_end = 0;
  uint64_t prev_dst_end = 0;
  bool have_prev = false;
  for (const auto& c : copies) {
    out_bytes += uint64_t(c.size);
    if (have_prev && prev_src_end == uint64_t(c.src) && prev_dst_end == uint64_t(c.dst)) {
      prev_src_end += uint64_t(c.size);
      prev_dst_end += uint64_t(c.size);
    } else {
      ++coalesced;
      prev_src_end = uint64_t(c.src) + uint64_t(c.size);
      prev_dst_end = uint64_t(c.dst) + uint64_t(c.size);
      have_prev = true;
    }
  }
  return coalesced;
}

inline void begin_upload(const void* key, uint64_t staged_v, uint64_t staged_i, uint32_t draws_total) {
  if (!key) return;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  WorldUploadMetrics& m = reg.by_host[key];
  m = WorldUploadMetrics{};
  m.staged_vertex_bytes = staged_v;
  m.staged_index_bytes = staged_i;
  m.draws_total = draws_total;
}

template <typename CopyT>
inline void record_arena_placement(const void* key, uint32_t hits, uint32_t uploaded,
                                   const std::vector<CopyT>& v_copies, const std::vector<CopyT>& i_copies,
                                   bool deferred, bool reset) {
  if (!key) return;
  uint64_t v_bytes = 0;
  uint64_t i_bytes = 0;
  const uint32_t v_coal = count_coalesced_regions(v_copies, v_bytes);
  const uint32_t i_coal = count_coalesced_regions(i_copies, i_bytes);
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  WorldUploadMetrics& m = reg.by_host[key];
  if (deferred) {
    ++m.arena_deferred;
    return;
  }
  if (reset) ++m.arena_resets;
  m.draws_resident_hit = hits;
  m.draws_uploaded = uploaded;
  m.copied_vertex_bytes = v_bytes;
  m.copied_index_bytes = i_bytes;
  m.raw_copy_regions = uint32_t(v_copies.size() + i_copies.size());
  m.coalesced_copy_regions = v_coal + i_coal;
}

inline void record_non_arena_copy(const void* key, uint64_t v_bytes, uint64_t i_bytes, uint32_t draws_total) {
  if (!key) return;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  WorldUploadMetrics& m = reg.by_host[key];
  m.draws_total = draws_total;
  m.draws_uploaded = draws_total;
  m.copied_vertex_bytes = v_bytes;
  m.copied_index_bytes = i_bytes;
  m.raw_copy_regions = 2u;
  m.coalesced_copy_regions = 2u;
}

inline void record_table_build(const void* key, double table_build_ms, uint32_t white, uint32_t missing, uint32_t rows,
                               uint32_t trees, uint64_t vram_alloc, uint64_t vram_usage) {
  if (!key) return;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  WorldUploadMetrics& m = reg.by_host[key];
  m.table_build_ms = table_build_ms;
  m.gpu_table_white = white;
  m.gpu_table_missing = missing;
  m.gpu_table_rows = rows;
  m.gpu_tree_count = trees;
  m.vram_alloc_bytes = vram_alloc;
  m.vram_device_usage = vram_usage;
}

inline WorldUploadMetrics snapshot(const void* key) {
  if (!key) return {};
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.by_host.find(key);
  return it == reg.by_host.end() ? WorldUploadMetrics{} : it->second;
}

inline void erase(const void* key) {
  if (!key) return;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  reg.by_host.erase(key);
}

}  // namespace stream_metrics
}  // namespace carview
