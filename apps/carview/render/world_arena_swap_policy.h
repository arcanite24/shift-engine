// Atomic world-arena swap state & prerace stream wait policy shared across Showroom and tests.
#pragma once

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace carview::world_arena_swap {

struct Registry {
  std::mutex mutex;
  std::unordered_map<const void*, bool> reset_pending;
};

inline Registry& registry() {
  static Registry reg;
  return reg;
}

inline void mark_arena_reset(const void* key, bool did_reset) {
  if (!key) return;
  auto& reg = registry();
  std::lock_guard<std::mutex> lk(reg.mutex);
  if (did_reset) {
    reg.reset_pending[key] = true;
  } else {
    reg.reset_pending.erase(key);
  }
}

inline bool consume_arena_reset(const void* key) {
  if (!key) return false;
  auto& reg = registry();
  std::lock_guard<std::mutex> lk(reg.mutex);
  const auto it = reg.reset_pending.find(key);
  if (it == reg.reset_pending.end()) return false;
  const bool was = it->second;
  reg.reset_pending.erase(it);
  return was;
}

inline void clear_arena_reset(const void* key) {
  mark_arena_reset(key, false);
}

// When place_world_arena had to reset the shared GPU arena for a far teleport, we keep the old
// world_draws_/gpu_world_ untouched until poll_world(true) drains the replacement upload and
// atomically publishes the new world (eliminating empty void frames on race teleports).
inline bool should_immediate_swap(bool deferred_arena_place, bool had_world_before, bool arena_was_reset,
                                  bool arena_active, bool world_draws_empty, bool has_staged_buffers,
                                  bool has_staged_draws) {
  if (deferred_arena_place || !arena_active || !has_staged_buffers || !has_staged_draws) return false;
  return arena_was_reset || (had_world_before && world_draws_empty);
}

// Allow cold race-teleport route streaming up to 3.5 s while an async gather/upload is active
// before giving up on frame-0 prerace synchronization; stay bounded at 1.5 s once idle.
inline double prerace_stream_wait_cap_ms(bool streaming_active) {
  return streaming_active ? 3500.0 : 1500.0;
}

// Reject committing a tiny partial route/world stub (<= 16 chunks and <= 64 draws) over an
// already-populated open world (> 100 draws or > 64 chunks) so transient empty PVS gathers
// during race-entry transitions never drop a 4,000-chunk world to a 3-chunk void.
inline bool should_reject_partial_world_stub(size_t current_draws, size_t current_chunks, size_t incoming_draws,
                                             size_t incoming_chunks) {
  const bool has_populated_world = (current_draws > 100u || current_chunks > 64u);
  const bool is_tiny_stub = (incoming_chunks <= 16u && incoming_draws <= 64u);
  return has_populated_world && is_tiny_stub;
}

// Prioritizes world-space terrain/horizon draws ahead of placed props when a tight vertex arena
// must drop excess draws, preventing distant mountainsides from vanishing behind floating trees.
template <typename DrawT, typename PropSpanVecT>
inline std::vector<size_t> build_tight_arena_draw_order(
    const std::vector<DrawT>& draws, const std::vector<std::pair<uint64_t, PropSpanVecT>>& prop_spans) {
  std::unordered_set<uint64_t> prop_keys;
  prop_keys.reserve(prop_spans.size() * 2u + 8u);
  for (const auto& [k, _] : prop_spans) prop_keys.insert(k);
  std::vector<size_t> order(draws.size());
  for (size_t i = 0; i < draws.size(); ++i) order[i] = i;
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    const auto &da = draws[a], &db = draws[b];
    const bool wa = (da.push.params[2] > 0.5f) || (prop_keys.count(da.key) == 0u);
    const bool wb = (db.push.params[2] > 0.5f) || (prop_keys.count(db.key) == 0u);
    if (wa != wb) return wa;
    const float ax = 0.5f * (da.box_min[0] + da.box_max[0]), az = 0.5f * (da.box_min[2] + da.box_max[2]);
    const float bx = 0.5f * (db.box_min[0] + db.box_max[0]), bz = 0.5f * (db.box_min[2] + db.box_max[2]);
    return (ax * ax + az * az) < (bx * bx + bz * bz);
  });
  return order;
}

}  // namespace carview::world_arena_swap
