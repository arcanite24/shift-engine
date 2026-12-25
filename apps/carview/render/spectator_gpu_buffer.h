// Staged HOST_CACHED ring + DEVICE_LOCAL vertex buffer for external 3D festival spectators.
// Eliminates double write-combined PCIe/BAR memcpy in dyn_sync() and intermediate CPU copies.
#pragma once

#include <vk_mem_alloc.h>
#include <volk.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <mutex>
#include <unordered_map>

namespace carview {

class Showroom;

namespace spectator_gpu_buffer {

inline constexpr uint32_t kRingSlots = 4u;

struct Entry {
  VmaAllocator allocator = VK_NULL_HANDLE;
  VkBuffer staging = VK_NULL_HANDLE;
  VmaAllocation staging_alloc = VK_NULL_HANDLE;
  uint8_t* staging_mapped = nullptr;
  VkBuffer device_vb = VK_NULL_HANDLE;
  VmaAllocation device_alloc = VK_NULL_HANDLE;
  VkDeviceSize cap = 0u;
  uint32_t write_slot = 0u;
  uint32_t pending_slot = 0u;
  VkDeviceSize pending_bytes = 0u;
};

inline std::mutex& table_mutex() {
  static std::mutex m;
  return m;
}

inline std::unordered_map<const Showroom*, Entry>& table() {
  static std::unordered_map<const Showroom*, Entry> t;
  return t;
}

inline void destroy_buffers(VmaAllocator alloc, VkBuffer stg, VmaAllocation stg_a, VkBuffer dev, VmaAllocation dev_a) {
  if (!alloc) return;
  if (stg && stg_a) vmaDestroyBuffer(alloc, stg, stg_a);
  if (dev && dev_a) vmaDestroyBuffer(alloc, dev, dev_a);
}

inline bool alloc_pair(VmaAllocator alloc, VkDeviceSize cap, Entry& out) {
  VkBufferCreateInfo sci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  sci.size = cap * kRingSlots;
  sci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  VmaAllocationCreateInfo sac{};
  sac.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
  sac.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  VmaAllocationInfo sinfo{};
  if (vmaCreateBuffer(alloc, &sci, &sac, &out.staging, &out.staging_alloc, &sinfo) != VK_SUCCESS ||
      !sinfo.pMappedData) {
    destroy_buffers(alloc, out.staging, out.staging_alloc, VK_NULL_HANDLE, VK_NULL_HANDLE);
    out.staging = VK_NULL_HANDLE;
    out.staging_alloc = VK_NULL_HANDLE;
    out.staging_mapped = nullptr;
    return false;
  }
  out.staging_mapped = static_cast<uint8_t*>(sinfo.pMappedData);

  VkBufferCreateInfo dci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  dci.size = cap;
  dci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  VmaAllocationCreateInfo dac{};
  dac.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateBuffer(alloc, &dci, &dac, &out.device_vb, &out.device_alloc, nullptr) != VK_SUCCESS) {
    destroy_buffers(alloc, out.staging, out.staging_alloc, out.device_vb, out.device_alloc);
    out = {};
    return false;
  }
  out.allocator = alloc;
  out.cap = cap;
  return true;
}

inline bool init(const Showroom* owner, VmaAllocator allocator, VkDeviceSize initial_cap) {
  if (!owner || !allocator || initial_cap == 0u) return false;
  std::lock_guard<std::mutex> lk(table_mutex());
  auto& e = table()[owner];
  if (e.device_vb && e.cap >= initial_cap) return true;
  Entry fresh{};
  if (!alloc_pair(allocator, initial_cap, fresh)) return false;
  destroy_buffers(e.allocator, e.staging, e.staging_alloc, e.device_vb, e.device_alloc);
  e = fresh;
  return true;
}

inline bool has_device_buffer(const Showroom* owner) {
  if (!owner) return false;
  std::lock_guard<std::mutex> lk(table_mutex());
  const auto it = table().find(owner);
  return it != table().end() && it->second.device_vb != VK_NULL_HANDLE;
}

inline VkBuffer device_buffer(const Showroom* owner) {
  if (!owner) return VK_NULL_HANDLE;
  std::lock_guard<std::mutex> lk(table_mutex());
  const auto it = table().find(owner);
  return (it != table().end()) ? it->second.device_vb : VK_NULL_HANDLE;
}

inline void bind_vb(VkCommandBuffer cmd, VkBuffer staged_vb, VkBuffer fallback_vb, VkDeviceSize fallback_off) {
  const VkBuffer vb = staged_vb ? staged_vb : fallback_vb;
  const VkDeviceSize off = staged_vb ? VkDeviceSize(0) : fallback_off;
  vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &off);
}

inline void* acquire_write_ptr(const Showroom* owner, VmaAllocator allocator, VkDeviceSize want_bytes,
                               const std::function<void(std::function<void()>)>& retire_fn, VkDeviceSize& out_cap) {
  out_cap = 0u;
  if (!owner || !allocator || want_bytes == 0u) return nullptr;
  std::lock_guard<std::mutex> lk(table_mutex());
  auto it = table().find(owner);
  if (it == table().end() || !it->second.device_vb) return nullptr;
  auto& e = it->second;
  if (want_bytes > e.cap) {
    VkDeviceSize next_cap = std::max(e.cap * 2u, want_bytes);
    next_cap = (next_cap + 65535u) & ~VkDeviceSize(65535u);
    Entry fresh{};
    if (!alloc_pair(allocator, next_cap, fresh)) return nullptr;
    const VmaAllocator old_a = e.allocator;
    const VkBuffer old_s = e.staging, old_d = e.device_vb;
    const VmaAllocation old_sa = e.staging_alloc, old_da = e.device_alloc;
    if (retire_fn) {
      retire_fn([old_a, old_s, old_sa, old_d, old_da]() { destroy_buffers(old_a, old_s, old_sa, old_d, old_da); });
    } else {
      destroy_buffers(old_a, old_s, old_sa, old_d, old_da);
    }
    e = fresh;
  }
  e.write_slot = (e.write_slot + 1u) % kRingSlots;
  out_cap = e.cap;
  return e.staging_mapped + e.cap * e.write_slot;
}

inline void commit(const Showroom* owner, VkDeviceSize used_bytes) {
  if (!owner) return;
  std::lock_guard<std::mutex> lk(table_mutex());
  auto it = table().find(owner);
  if (it == table().end() || !it->second.device_vb) return;
  auto& e = it->second;
  const VkDeviceSize clamped = std::min(used_bytes, e.cap);
  e.pending_slot = e.write_slot;
  e.pending_bytes = clamped;
  if (clamped > 0u && e.allocator && e.staging_alloc) {
    vmaFlushAllocation(e.allocator, e.staging_alloc, e.cap * e.pending_slot, clamped);
  }
}

inline void flush_copy(const Showroom* owner, VkCommandBuffer cmd) {
  if (!owner || !cmd) return;
  VkBuffer src = VK_NULL_HANDLE, dst = VK_NULL_HANDLE;
  VkDeviceSize src_off = 0u, bytes = 0u;
  {
    std::lock_guard<std::mutex> lk(table_mutex());
    auto it = table().find(owner);
    if (it == table().end() || it->second.pending_bytes == 0u || !it->second.device_vb || !it->second.staging) return;
    auto& e = it->second;
    src = e.staging;
    dst = e.device_vb;
    src_off = e.cap * e.pending_slot;
    bytes = e.pending_bytes;
    e.pending_bytes = 0u;
  }
  VkBufferMemoryBarrier2 pre{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
  pre.srcStageMask = VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT;
  pre.srcAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT;
  pre.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  pre.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  pre.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  pre.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  pre.buffer = dst;
  pre.offset = 0u;
  pre.size = bytes;
  VkDependencyInfo dep_pre{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep_pre.bufferMemoryBarrierCount = 1u;
  dep_pre.pBufferMemoryBarriers = &pre;
  vkCmdPipelineBarrier2(cmd, &dep_pre);

  VkBufferCopy region{src_off, 0u, bytes};
  vkCmdCopyBuffer(cmd, src, dst, 1u, &region);

  VkBufferMemoryBarrier2 post{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
  post.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  post.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  post.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT;
  post.dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT;
  post.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  post.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  post.buffer = dst;
  post.offset = 0u;
  post.size = bytes;
  VkDependencyInfo dep_post{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep_post.bufferMemoryBarrierCount = 1u;
  dep_post.pBufferMemoryBarriers = &post;
  vkCmdPipelineBarrier2(cmd, &dep_post);
}

inline void shutdown(const Showroom* owner, VmaAllocator allocator) {
  if (!owner) return;
  std::lock_guard<std::mutex> lk(table_mutex());
  auto it = table().find(owner);
  if (it == table().end()) return;
  destroy_buffers(allocator ? allocator : it->second.allocator, it->second.staging, it->second.staging_alloc,
                  it->second.device_vb, it->second.device_alloc);
  table().erase(it);
}

}  // namespace spectator_gpu_buffer
}  // namespace carview
