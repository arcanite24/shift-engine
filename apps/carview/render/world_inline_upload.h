// Inline frame-command-buffer world arena upload slices for single-queue GPUs.
// Avoids standalone vkQueueSubmit + queue_mutex_ contention against vkQueuePresentKHR
// on mobile GPUs (e.g. Adreno single-queue Vulkan) during live open-world streaming.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "render/world_upload_scheduler.h"
#include "renderer_internal.h"
#include "world_gpu.h"

namespace carview::world_inline_upload {

using BufferPtr = std::shared_ptr<Renderer::Buffer>;
using RetireBuffers = std::vector<BufferPtr>;

struct CancelResult {
  bool was_active = false;
  bool ever_recorded = false;
  RetireBuffers keep_alive;
};

struct HostState {
  bool active = false;
  bool recorded = false;
  bool ever_recorded = false;
  uint64_t submitted_frame = 0;
  BufferPtr staged_v;
  BufferPtr staged_i;
  BufferPtr staged_texels;
  std::vector<WorldGpu::Copy> slice_v;
  std::vector<WorldGpu::Copy> slice_i;
  std::function<void(VkCommandBuffer)> record_textures;
};

struct Registry {
  std::mutex mutex;
  std::unordered_map<const void*, HostState> hosts;
};

inline Registry& registry() {
  static Registry reg;
  return reg;
}

inline bool enabled() {
  if (const char* e = std::getenv("SHIFT_INLINE_WORLD_UPLOAD"); e && *e) return e[0] != '0';
  return true;
}

inline bool is_active(const void* key) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.hosts.find(key);
  return it != reg.hosts.end() && it->second.active;
}

inline void enqueue(const void* key, BufferPtr staged_v, BufferPtr staged_i, BufferPtr staged_texels,
                    std::vector<WorldGpu::Copy>&& slice_v, std::vector<WorldGpu::Copy>&& slice_i,
                    std::function<void(VkCommandBuffer)> record_textures) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  HostState& st = reg.hosts[key];
  st.active = true;
  st.recorded = false;
  st.ever_recorded = false;
  st.submitted_frame = 0;
  st.staged_v = std::move(staged_v);
  st.staged_i = std::move(staged_i);
  st.staged_texels = std::move(staged_texels);
  st.slice_v = std::move(slice_v);
  st.slice_i = std::move(slice_i);
  st.record_textures = std::move(record_textures);
}

inline void record_into(const void* key, VkCommandBuffer cmd, WorldGpu& gpu_world, uint64_t target_frame) {
  BufferPtr sv, si;
  std::vector<WorldGpu::Copy> cv, ci;
  std::function<void(VkCommandBuffer)> tex_cb;
  {
    auto& reg = registry();
    std::lock_guard<std::mutex> lock(reg.mutex);
    const auto it = reg.hosts.find(key);
    if (it == reg.hosts.end() || !it->second.active || it->second.recorded) return;
    HostState& st = it->second;
    sv = st.staged_v;
    si = st.staged_i;
    cv.swap(st.slice_v);
    ci.swap(st.slice_i);
    tex_cb = std::move(st.record_textures);
    st.record_textures = nullptr;
    st.recorded = true;
    st.ever_recorded = true;
    st.submitted_frame = target_frame;
  }
  if (sv && si && (!cv.empty() || !ci.empty())) {
    gpu_world.record_copies(cmd, sv->buffer, cv, si->buffer, ci);
  }
  if (tex_cb) tex_cb(cmd);
}

inline CancelResult cancel(const void* key) {
  CancelResult out{};
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.hosts.find(key);
  if (it == reg.hosts.end()) return out;
  HostState& st = it->second;
  out.was_active = st.active;
  out.ever_recorded = st.ever_recorded;
  if (st.ever_recorded) {
    if (st.staged_v) out.keep_alive.push_back(std::move(st.staged_v));
    if (st.staged_i) out.keep_alive.push_back(std::move(st.staged_i));
    if (st.staged_texels) out.keep_alive.push_back(std::move(st.staged_texels));
  }
  st = HostState{};
  return out;
}

inline void erase_host(const void* key) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  reg.hosts.erase(key);
}

template <typename SubmitOnceFn, typename WaitIdleFn>
inline bool poll(const void* key, bool wait, uint64_t frames_submitted, SubmitOnceFn&& submit_once,
                 WaitIdleFn&& wait_idle, WorldGpu& gpu_world, bool& out_ready_to_swap, RetireBuffers& out_retire) {
  out_ready_to_swap = true;
  out_retire.clear();
  HostState snap{};
  {
    auto& reg = registry();
    std::lock_guard<std::mutex> lock(reg.mutex);
    const auto it = reg.hosts.find(key);
    if (it == reg.hosts.end() || !it->second.active) return true;
    if (!wait) {
      if (!it->second.recorded || frames_submitted < it->second.submitted_frame) {
        out_ready_to_swap = false;
        return true;
      }
    }
    snap.recorded = it->second.recorded;
    snap.ever_recorded = it->second.ever_recorded;
    snap.submitted_frame = it->second.submitted_frame;
    snap.staged_v = it->second.staged_v;
    snap.staged_i = it->second.staged_i;
    snap.staged_texels = it->second.staged_texels;
  }
  if (!wait) {
    std::vector<WorldGpu::Copy> next_v, next_i;
    if (world_upload_scheduler::next_slice(key, false, next_v, next_i)) {
      auto& reg = registry();
      std::lock_guard<std::mutex> lock(reg.mutex);
      HostState& st = reg.hosts[key];
      st.slice_v = std::move(next_v);
      st.slice_i = std::move(next_i);
      st.recorded = false;
      out_ready_to_swap = false;
      return true;
    }
    CancelResult done = cancel(key);
    out_retire = std::move(done.keep_alive);
    out_ready_to_swap = true;
    return true;
  }
  // Blocking wait path: flush pending unrecorded slice + all remaining slices synchronously.
  std::vector<WorldGpu::Copy> pending_v, pending_i, rem_v, rem_i;
  std::function<void(VkCommandBuffer)> tex_cb;
  {
    auto& reg = registry();
    std::lock_guard<std::mutex> lock(reg.mutex);
    HostState& st = reg.hosts[key];
    if (!st.recorded) {
      pending_v.swap(st.slice_v);
      pending_i.swap(st.slice_i);
      tex_cb = std::move(st.record_textures);
      st.record_textures = nullptr;
    }
    st = HostState{};
  }
  (void)world_upload_scheduler::next_slice(key, true, rem_v, rem_i);
  if (snap.staged_v && snap.staged_i &&
      (!pending_v.empty() || !pending_i.empty() || !rem_v.empty() || !rem_i.empty() || tex_cb)) {
    const bool ok = submit_once([&](VkCommandBuffer cmd) {
      if (!pending_v.empty() || !pending_i.empty())
        gpu_world.record_copies(cmd, snap.staged_v->buffer, pending_v, snap.staged_i->buffer, pending_i);
      if (tex_cb) tex_cb(cmd);
      if (!rem_v.empty() || !rem_i.empty())
        gpu_world.record_copies(cmd, snap.staged_v->buffer, rem_v, snap.staged_i->buffer, rem_i);
    });
    if (!ok) return false;
  } else if (snap.ever_recorded) {
    wait_idle();
  }
  out_ready_to_swap = true;
  return true;
}

}  // namespace carview::world_inline_upload
