// Parallel deterministic circuit .rmb.bin decode & merge helper for CircuitTrackBackend.
#pragma once

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

#include "fh1data/worker_pool.h"
#include "world/world_backend.h"

namespace world {

struct CircuitRmbWorkOut {
  std::vector<WorldVisualBatch> batches;
  std::vector<WorldTriangle> scenery;
  WorldBounds bounds{};
  size_t visual_tris = 0u;
  bool loaded = false;
};

inline void merge_world_bounds(WorldBounds& dst, const WorldBounds& src) {
  if (!src.valid) return;
  if (!dst.valid) {
    dst = src;
    return;
  }
  for (int i = 0; i < 3; ++i) {
    dst.min_pt[size_t(i)] = std::min(dst.min_pt[size_t(i)], src.min_pt[size_t(i)]);
    dst.max_pt[size_t(i)] = std::max(dst.max_pt[size_t(i)], src.max_pt[size_t(i)]);
  }
}

template <typename ProcessFn>
void parallel_decode_circuit_rmbs(size_t count, size_t max_rmb_models, size_t max_circuit_tris, ProcessFn&& process_one,
                                  std::vector<WorldVisualBatch>& out_batches, std::vector<WorldTriangle>& out_scenery,
                                  WorldBounds& out_bounds, size_t& out_rmb_loaded) {
  if (count == 0u) return;
  const bool run_parallel = (max_rmb_models == 0u && count >= 4u);
  if (!run_parallel) {
    size_t total_tris = 0u;
    for (size_t i = 0u; i < count; ++i) {
      CircuitRmbWorkOut item{};
      process_one(i, item);
      if (!item.loaded) continue;
      for (auto& b : item.batches) out_batches.push_back(std::move(b));
      for (auto& s : item.scenery) out_scenery.push_back(std::move(s));
      merge_world_bounds(out_bounds, item.bounds);
      total_tris += item.visual_tris;
      ++out_rmb_loaded;
      if (max_rmb_models > 0u && out_rmb_loaded >= max_rmb_models) break;
      if (max_circuit_tris > 0u && total_tris >= max_circuit_tris) break;
    }
    return;
  }

  std::vector<CircuitRmbWorkOut> results(count);
  fh1::parallel_for(count, [&process_one, &results](size_t i) { process_one(i, results[i]); });

  size_t total_batches = 0u;
  size_t total_scenery = 0u;
  for (const auto& r : results) {
    if (!r.loaded) continue;
    total_batches += r.batches.size();
    total_scenery += r.scenery.size();
  }
  out_batches.reserve(out_batches.size() + total_batches);
  out_scenery.reserve(out_scenery.size() + total_scenery);

  size_t total_tris = 0u;
  for (auto& r : results) {
    if (!r.loaded) continue;
    for (auto& b : r.batches) out_batches.push_back(std::move(b));
    for (auto& s : r.scenery) out_scenery.push_back(std::move(s));
    merge_world_bounds(out_bounds, r.bounds);
    total_tris += r.visual_tris;
    ++out_rmb_loaded;
    if (max_circuit_tris > 0u && total_tris >= max_circuit_tris) break;
  }
}

}  // namespace world
