// Off-render-thread .pgeo texture decoding and in-band upload queue so
// Showroom::set_pgeo_instances() never opens archives, decodes XDS, or calls
// synchronous submit_once()/vkWaitForFences() inside VkRecord.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cars/bake.h"

namespace carview::pgeo_tex_async {

using DecodeFn = std::function<bool(const std::string& name, cars::bake::Texture& out)>;

struct ReadyTexture {
  std::string name;
  cars::bake::Texture tex;
  std::vector<uint64_t> waiter_keys;
};

struct Request {
  std::string name;
  DecodeFn decode;
};

struct OwnerState {
  std::mutex mu;
  std::condition_variable cv;
  std::deque<Request> pending;
  std::deque<ReadyTexture> ready;
  std::unordered_set<std::string> requested;
  std::unordered_map<std::string, std::vector<uint64_t>> waiters;
  bool stop = false;
  std::thread worker;

  ~OwnerState() { shutdown(); }

  void start_locked() {
    if (worker.joinable()) return;
    stop = false;
    worker = std::thread([this]() { run(); });
  }

  void run() {
    for (;;) {
      Request req{};
      {
        std::unique_lock<std::mutex> lock(mu);
        cv.wait(lock, [this]() { return stop || !pending.empty(); });
        if (stop && pending.empty()) return;
        req = std::move(pending.front());
        pending.pop_front();
      }
      cars::bake::Texture decoded{};
      const bool ok = req.decode && req.decode(req.name, decoded) && !decoded.levels.empty() &&
                      decoded.levels[0].width > 0u && decoded.levels[0].height > 0u && !decoded.levels[0].data.empty();
      std::lock_guard<std::mutex> lock(mu);
      if (!ok || stop) {
        waiters.erase(req.name);
        continue;
      }
      ReadyTexture rt{};
      rt.name = std::move(req.name);
      rt.tex = std::move(decoded);
      if (auto wit = waiters.find(rt.name); wit != waiters.end()) {
        rt.waiter_keys = std::move(wit->second);
        waiters.erase(wit);
      }
      ready.push_back(std::move(rt));
    }
  }

  void shutdown() {
    std::thread to_join;
    {
      std::lock_guard<std::mutex> lock(mu);
      stop = true;
      pending.clear();
      ready.clear();
      waiters.clear();
      to_join = std::move(worker);
    }
    cv.notify_all();
    if (to_join.joinable()) to_join.join();
  }
};

struct Registry {
  std::mutex mu;
  std::unordered_map<const void*, std::shared_ptr<OwnerState>> owners;
};

inline Registry& registry() {
  static Registry reg;
  return reg;
}

inline std::shared_ptr<OwnerState> get_or_create_owner(const void* owner) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mu);
  auto& ptr = reg.owners[owner];
  if (!ptr) ptr = std::make_shared<OwnerState>();
  return ptr;
}

inline std::shared_ptr<OwnerState> find_owner(const void* owner) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mu);
  const auto it = reg.owners.find(owner);
  return (it != reg.owners.end()) ? it->second : nullptr;
}

inline void add_waiter_locked(OwnerState& st, const std::string& name, uint64_t variant_key) {
  if (variant_key == 0u) return;
  for (auto& rt : st.ready) {
    if (rt.name == name) {
      for (uint64_t k : rt.waiter_keys) {
        if (k == variant_key) return;
      }
      rt.waiter_keys.push_back(variant_key);
      return;
    }
  }
  auto& vec = st.waiters[name];
  for (uint64_t k : vec) {
    if (k == variant_key) return;
  }
  vec.push_back(variant_key);
}

inline void request(const void* owner, const std::string& name, uint64_t variant_key, DecodeFn decode,
                    bool high_priority = false) {
  if (!owner || name.empty() || !decode) return;
  auto st = get_or_create_owner(owner);
  {
    std::lock_guard<std::mutex> lock(st->mu);
    add_waiter_locked(*st, name, variant_key);
    if (!st->requested.insert(name).second) return;
    if (high_priority)
      st->pending.push_front({name, std::move(decode)});
    else
      st->pending.push_back({name, std::move(decode)});
    st->start_locked();
  }
  st->cv.notify_one();
}

inline void add_waiter(const void* owner, const std::string& name, uint64_t variant_key) {
  if (!owner || name.empty() || variant_key == 0u) return;
  auto st = find_owner(owner);
  if (!st) return;
  std::lock_guard<std::mutex> lock(st->mu);
  add_waiter_locked(*st, name, variant_key);
}

inline std::vector<ReadyTexture> pop_ready(const void* owner, size_t max_count) {
  std::vector<ReadyTexture> out;
  if (!owner || max_count == 0u) return out;
  auto st = find_owner(owner);
  if (!st) return out;
  std::lock_guard<std::mutex> lock(st->mu);
  const size_t n = (st->ready.size() < max_count) ? st->ready.size() : max_count;
  out.reserve(n);
  for (size_t i = 0u; i < n; ++i) {
    out.push_back(std::move(st->ready.front()));
    st->ready.pop_front();
  }
  return out;
}

inline void clear_owner(const void* owner) {
  if (!owner) return;
  std::shared_ptr<OwnerState> doomed;
  {
    auto& reg = registry();
    std::lock_guard<std::mutex> lock(reg.mu);
    if (auto it = reg.owners.find(owner); it != reg.owners.end()) {
      doomed = std::move(it->second);
      reg.owners.erase(it);
    }
  }
  if (doomed) doomed->shutdown();
}

inline size_t pending_count(const void* owner) {
  auto st = find_owner(owner);
  if (!st) return 0u;
  std::lock_guard<std::mutex> lock(st->mu);
  return st->pending.size() + st->ready.size();
}

template <typename UploadOneFn>
inline size_t flush_in_band(const void* owner, size_t max_count, UploadOneFn&& upload_one) {
  auto ready = pop_ready(owner, max_count);
  size_t uploaded = 0u;
  for (auto& rt : ready) {
    if (upload_one(rt)) ++uploaded;
  }
  return uploaded;
}

#ifdef VK_VERSION_1_0
inline void record_rgba8_copy(VkCommandBuffer cmd, VkBuffer staging, VkImage image, uint32_t width, uint32_t height) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = VK_PIPELINE_STAGE_2_NONE;
  b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  b.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = image;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1;
  dep.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
  VkBufferImageCopy cp{};
  cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  cp.imageExtent = {width, height, 1};
  vkCmdCopyBufferToImage(cmd, staging, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
  b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  b.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  b.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  vkCmdPipelineBarrier2(cmd, &dep);
}

template <typename AllocatorT, typename AllocationT, typename TextureT>
inline bool map_copy_levels(AllocatorT allocator, AllocationT stg_alloc, const TextureT& tex, uint32_t levels) {
  uint8_t* mapped = nullptr;
  if (vmaMapMemory(allocator, stg_alloc, reinterpret_cast<void**>(&mapped)) != VK_SUCCESS || !mapped) return false;
  size_t off = 0u;
  for (uint32_t i = 0u; i < levels && i < tex.levels.size(); ++i) {
    const auto& lv = tex.levels[i];
    std::memcpy(mapped + off, lv.data.data(), lv.data.size());
    off += lv.data.size();
  }
  vmaUnmapMemory(allocator, stg_alloc);
  return true;
}

template <typename AllocatorT, typename AllocationT, typename LevelT>
inline bool map_copy_rgba8(AllocatorT allocator, AllocationT stg_alloc, VkBuffer stg_buf, VkImage image,
                           VkCommandBuffer cmd, const LevelT& lv) {
  void* mapped = nullptr;
  if (vmaMapMemory(allocator, stg_alloc, &mapped) != VK_SUCCESS || !mapped) return false;
  std::memcpy(mapped, lv.data.data(), lv.data.size());
  vmaUnmapMemory(allocator, stg_alloc);
  record_rgba8_copy(cmd, stg_buf, image, lv.width, lv.height);
  return true;
}
#endif

struct FrameUploadLimits {
  uint64_t max_bytes = 0;
  uint32_t max_textures = 0;
  uint32_t reserve_count = 0;
};

inline FrameUploadLimits world_upload_limits(bool initial_burst) {
#ifdef __ANDROID__
  return {initial_burst ? (8ull << 20) : (4ull << 20), initial_burst ? 24u : 12u, 24u};
#elif defined(__APPLE__)
  (void)initial_burst;
  return {2ull << 20, 6u, 6u};
#else
  constexpr uint32_t kMaxTexturesPerFrame = 32;
  return {initial_burst ? (16ull << 20) : (6ull << 20), initial_burst ? kMaxTexturesPerFrame : 16u,
          kMaxTexturesPerFrame};
#endif
}

}  // namespace carview::pgeo_tex_async
