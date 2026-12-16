// Budgeted multi-frame GPU world copy slice scheduler & split publication generations.
// Keeps live-driving graphics-queue copy submits bounded (preventing f+2 queue stalls)
// while draining remaining slices in one shot on blocking/loading transitions.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "renderer_internal.h"
#include "world_gpu.h"

namespace carview {

struct WorldPublicationGenerations {
  uint64_t arena_place_gen = 0;
  uint64_t content_gen = 0;
  uint64_t origin_gen = 0;
  uint64_t lighting_gen = 0;
  uint64_t tree_gen = 0;
  uint64_t shadow_gen = 0;
};

struct WorldUploadSlicePlan {
  std::vector<WorldGpu::Copy> vertex_copies;
  std::vector<WorldGpu::Copy> index_copies;
  size_t vertex_cursor = 0;
  size_t index_cursor = 0;
  bool active = false;
  bool all_submitted = true;
  uint32_t slices_submitted = 0;

  bool has_remaining() const {
    return active && (vertex_cursor < vertex_copies.size() || index_cursor < index_copies.size());
  }

  void clear() {
    vertex_copies.clear();
    index_copies.clear();
    vertex_cursor = 0;
    index_cursor = 0;
    active = false;
    all_submitted = true;
    slices_submitted = 0;
  }
};

namespace world_upload_scheduler {

struct HostState {
  WorldUploadSlicePlan plan;
  WorldPublicationGenerations gens;
  bool arena_active = false;
};

struct Registry {
  std::mutex mutex;
  std::unordered_map<const void*, HostState> hosts;
};

inline Registry& registry() {
  static Registry reg;
  return reg;
}

inline uint64_t live_upload_budget_bytes() {
#if defined(__ANDROID__)
  uint64_t budget = 4ull << 20;
#elif defined(__APPLE__)
  uint64_t budget = 8ull << 20;
#else
  uint64_t budget = 16ull << 20;  // 16 MiB/submit keeps graphics queue latency < 2 ms
#endif
  if (const char* e = std::getenv("SHIFT_WORLD_UPLOAD_BUDGET_MB"); e && *e) {
    const long mb = std::atol(e);
    if (mb > 0) budget = uint64_t(mb) << 20;
  }
  return budget;
}

inline uint32_t live_upload_max_regions() {
  return 512u;
}

// Phase 5A: optional same-family secondary transfer queue for decoupled world copy submits
// (reversible via SHIFT_ASYNC_WORLD_TRANSFER=0; requires transfer_queue != VK_NULL_HANDLE).
inline bool use_async_world_transfer(VkQueue transfer_queue) {
  if (transfer_queue == VK_NULL_HANDLE) return false;
  if (const char* e = std::getenv("SHIFT_ASYNC_WORLD_TRANSFER"); e && *e) {
    return e[0] == '1';
  }
  return false;
}

inline void set_arena_active(const void* key, bool active) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  reg.hosts[key].arena_active = active;
}

inline bool is_arena_active(const void* key) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.hosts.find(key);
  return it != reg.hosts.end() && it->second.arena_active;
}

inline uint64_t next_place_gen(const void* key) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  return ++reg.hosts[key].gens.arena_place_gen;
}

inline void note_published(const void* key, bool content_changed, bool origin_changed, bool trees_changed) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  auto& g = reg.hosts[key].gens;
  if (content_changed) {
    ++g.content_gen;
    ++g.lighting_gen;
    ++g.shadow_gen;
  }
  if (origin_changed) {
    ++g.origin_gen;
    ++g.shadow_gen;
  }
  if (trees_changed) ++g.tree_gen;
}

inline WorldPublicationGenerations generations(const void* key) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.hosts.find(key);
  return it == reg.hosts.end() ? WorldPublicationGenerations{} : it->second.gens;
}

inline bool slice_batch(std::vector<WorldGpu::Copy>& src, size_t& cursor, uint64_t& bytes_left, uint32_t& regions_left,
                        bool unbounded, std::vector<WorldGpu::Copy>& out) {
  bool took_any = false;
  while (cursor < src.size()) {
    const auto& c = src[cursor];
    const uint64_t sz = uint64_t(c.size);
    if (!unbounded && took_any && (sz > bytes_left || regions_left == 0u)) break;
    out.push_back(c);
    ++cursor;
    took_any = true;
    if (!unbounded) {
      bytes_left = (sz < bytes_left) ? (bytes_left - sz) : 0u;
      if (regions_left > 0u) --regions_left;
      if (bytes_left == 0u || regions_left == 0u) break;
    }
  }
  return took_any;
}

// Initializes a budgeted slice plan for a new arena upload and extracts the first slice.
// Returns true if everything fit in one slice, false if more slices remain for poll_world().
inline bool begin_plan(const void* key, std::vector<WorldGpu::Copy>&& all_v, std::vector<WorldGpu::Copy>&& all_i,
                       bool unbounded, std::vector<WorldGpu::Copy>& out_v, std::vector<WorldGpu::Copy>& out_i) {
  out_v.clear();
  out_i.clear();
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  auto& p = reg.hosts[key].plan;
  p.clear();
  if (all_v.empty() && all_i.empty()) return true;
  if (unbounded) {
    out_v = std::move(all_v);
    out_i = std::move(all_i);
    p.all_submitted = true;
    p.slices_submitted = 1u;
    return true;
  }
  p.vertex_copies = std::move(all_v);
  p.index_copies = std::move(all_i);
  p.active = true;
  uint64_t bytes_left = live_upload_budget_bytes();
  uint32_t regions_left = live_upload_max_regions();
  (void)slice_batch(p.vertex_copies, p.vertex_cursor, bytes_left, regions_left, false, out_v);
  (void)slice_batch(p.index_copies, p.index_cursor, bytes_left, regions_left, false, out_i);
  p.slices_submitted = 1u;
  p.all_submitted = !p.has_remaining();
  if (p.all_submitted) p.clear();
  return p.all_submitted;
}

// Extracts the next budgeted slice (or drains all remaining slices when unbounded == true).
// Returns true if a non-empty slice was extracted.
inline bool next_slice(const void* key, bool unbounded, std::vector<WorldGpu::Copy>& out_v,
                       std::vector<WorldGpu::Copy>& out_i) {
  out_v.clear();
  out_i.clear();
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.hosts.find(key);
  if (it == reg.hosts.end() || !it->second.plan.has_remaining()) return false;
  auto& p = it->second.plan;
  uint64_t bytes_left = live_upload_budget_bytes();
  uint32_t regions_left = live_upload_max_regions();
  const bool tv = slice_batch(p.vertex_copies, p.vertex_cursor, bytes_left, regions_left, unbounded, out_v);
  const bool ti = slice_batch(p.index_copies, p.index_cursor, bytes_left, regions_left, unbounded, out_i);
  if (!tv && !ti) {
    p.clear();
    return false;
  }
  ++p.slices_submitted;
  p.all_submitted = !p.has_remaining();
  if (p.all_submitted) {
    p.vertex_copies.clear();
    p.index_copies.clear();
    p.active = false;
  }
  return true;
}

inline bool submit_next_slice(const void* key, VkDevice device, VkCommandPool pool, VkQueue queue,
                              std::mutex& queue_mutex, WorldGpu& gpu_world, VkBuffer staged_v, VkBuffer staged_i,
                              bool wait, VkCommandBuffer& cmd, VkFence& fence, bool& out_submitted_new,
                              const Renderer* renderer_key = nullptr, bool is_transfer = false) {
  out_submitted_new = false;
  std::vector<WorldGpu::Copy> next_v, next_i;
  if (!next_slice(key, wait, next_v, next_i)) return true;
  if (fence) vkDestroyFence(device, fence, nullptr), fence = VK_NULL_HANDLE;
  if (cmd) vkFreeCommandBuffers(device, pool, 1, &cmd), cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  a.commandPool = pool, a.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, a.commandBufferCount = 1;
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  if (vkAllocateCommandBuffers(device, &a, &cmd) != VK_SUCCESS ||
      vkCreateFence(device, &fi, nullptr, &fence) != VK_SUCCESS) {
    return false;
  }
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &bi);
  gpu_world.record_copies(cmd, staged_v, next_v, staged_i, next_i);
  vkEndCommandBuffer(cmd);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1, si.pCommandBuffers = &cmd;
  VkResult sr;
  {
    ScopedQueueLock ql(renderer_key, is_transfer, queue_mutex);
    sr = vkQueueSubmit(queue, 1, &si, fence);
  }
  if (sr != VK_SUCCESS) return false;
  out_submitted_new = true;
  return true;
}

inline bool has_remaining_slices(const void* key) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.hosts.find(key);
  return it != reg.hosts.end() && it->second.plan.has_remaining();
}

inline bool all_slices_submitted(const void* key) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.hosts.find(key);
  return it == reg.hosts.end() || it->second.plan.all_submitted;
}

inline void clear_plan(const void* key) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  if (auto it = reg.hosts.find(key); it != reg.hosts.end()) it->second.plan.clear();
}

inline void erase_host(const void* key) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  reg.hosts.erase(key);
}

}  // namespace world_upload_scheduler
}  // namespace carview
