#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "drive/mesh_ground.h"
#include "forzatech360/collision.h"

namespace world::collision_trace {

// MSVC steady_clock shares the QPC epoch with the controller's perf_counter_ns.
inline int64_t qpc_ns(std::chrono::steady_clock::time_point at = std::chrono::steady_clock::now()) {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(at.time_since_epoch()).count();
}

struct TileRange {
  int64_t tile;
  uint32_t cell;
  size_t begin;
  size_t end;
};

bool enabled();
uint64_t select_tiles(std::span<const ft360::ColRecord> records, int route, size_t limit, double x = 0, double z = 0,
                      double radius = 0);
void prepared(const std::shared_ptr<drive::MeshGround>& mesh, uint64_t id, std::vector<TileRange> ranges);
void commit(const std::shared_ptr<drive::MeshGround>& previous, const std::shared_ptr<drive::MeshGround>& current,
            bool route_layer);
void cache_evict(uint32_t tile);
void ray_hit(const drive::MeshGround* mesh, int64_t triangle, bool route_layer);
void begin_route(int route);
void clear_probes();
void observe_car(unsigned race, double seconds, int64_t timestamp, size_t slot, uint32_t gate, uint32_t lap,
                 const drive::Vehicle& vehicle);
void recovery(size_t slot, double seconds, const char* reason, const drive::Vec3& from, const drive::Vec3& to);

}  // namespace world::collision_trace
