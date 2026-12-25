// Independent Priority-0 local collision residency tracking per OpenWorldBackend (Phase 3).
// Decouples local MeshGround updates from heavy visual streaming & texture queues.
#pragma once

#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>

#include "drive/mesh_ground.h"

namespace world {
namespace collision_residency {

struct State {
  bool has_focus = false;
  double focus_x = 0.0;
  double focus_z = 0.0;
  double radius_m = 420.0;
  int route = 0;
  uint64_t generation = 0;
  std::shared_ptr<const drive::MeshGround> ground;
};

struct Registry {
  std::mutex mutex;
  std::unordered_map<const void*, State> by_backend;
};

inline Registry& registry() {
  static Registry reg;
  return reg;
}

inline std::shared_ptr<const drive::MeshGround> record_committed(
    const void* key, double focus_x, double focus_z, double radius_m, int route,
    std::shared_ptr<const drive::MeshGround> ground = nullptr) {
  if (!key) return nullptr;
  std::shared_ptr<const drive::MeshGround> prev;
  {
    auto& reg = registry();
    std::lock_guard<std::mutex> lock(reg.mutex);
    auto& st = reg.by_backend[key];
    st.has_focus = true;
    st.focus_x = focus_x;
    st.focus_z = focus_z;
    st.radius_m = radius_m;
    st.route = route;
    if (ground) prev = std::exchange(st.ground, std::move(ground));
    ++st.generation;
  }
  return prev;
}

inline std::shared_ptr<const drive::MeshGround> latest_ground(const void* key) {
  if (!key) return nullptr;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.by_backend.find(key);
  return (it != reg.by_backend.end()) ? it->second.ground : nullptr;
}

inline bool sample_height(const void* key, double x, double z, double& out_y) {
  if (!key) return false;
  std::shared_ptr<const drive::MeshGround> ground;
  {
    auto& reg = registry();
    std::lock_guard<std::mutex> lock(reg.mutex);
    const auto it = reg.by_backend.find(key);
    if (it == reg.by_backend.end() || !it->second.ground) return false;
    ground = it->second.ground;
  }
  drive::Hit hit{};
  if (!ground->raycast({x, 2000.0, z}, {0.0, -1.0, 0.0}, 4000.0, hit)) return false;
  out_y = 2000.0 - hit.distance;
  return true;
}

inline void invalidate_route(const void* key, int new_route) {
  if (!key) return;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  if (auto it = reg.by_backend.find(key); it != reg.by_backend.end()) {
    if (it->second.route != new_route) it->second.has_focus = false;
  }
}

inline bool needs_recenter(const void* key, double x, double z, int route, double trigger_m) {
  if (!key) return false;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.by_backend.find(key);
  if (it == reg.by_backend.end() || !it->second.has_focus || it->second.route != route) return true;
  return std::hypot(x - it->second.focus_x, z - it->second.focus_z) >= trigger_m;
}

inline bool is_fresh_near(const void* key, double x, double z, int route, double max_drift_m) {
  if (!key) return false;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.by_backend.find(key);
  if (it == reg.by_backend.end() || !it->second.has_focus || it->second.route != route) return false;
  return std::hypot(x - it->second.focus_x, z - it->second.focus_z) <= max_drift_m;
}

inline void erase(const void* key) {
  if (!key) return;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  reg.by_backend.erase(key);
}

}  // namespace collision_residency
}  // namespace world
