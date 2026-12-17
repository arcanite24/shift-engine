// Borrowed-device VkQueryPool GPU pass timestamp helpers (keeps borrowed_renderer.cpp compact).
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "renderer.h"
#include "shift/forzatech_render_api.h"

namespace carview::borrowed_timing {

inline void init_query_pools(VkPhysicalDevice physical, VkDevice device, uint32_t queue_family,
                             const VkPhysicalDeviceProperties& props, bool& out_has_ts, double& out_ts_ns,
                             VkQueryPool* pools, uint32_t slot_count, uint32_t query_count) {
  out_has_ts = false;
  out_ts_ns = 0.0;
  uint32_t qf_count = 0u;
  vkGetPhysicalDeviceQueueFamilyProperties(physical, &qf_count, nullptr);
  std::vector<VkQueueFamilyProperties> qfs(qf_count);
  if (qf_count > 0u) vkGetPhysicalDeviceQueueFamilyProperties(physical, &qf_count, qfs.data());
  if (queue_family >= qfs.size() || qfs[queue_family].timestampValidBits == 0u ||
      props.limits.timestampPeriod <= 0.0f) {
    return;
  }
  out_ts_ns = double(props.limits.timestampPeriod);
  bool any_created = false;
  for (uint32_t i = 0u; i < slot_count; ++i) {
    VkQueryPoolCreateInfo ci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    ci.queryType = VK_QUERY_TYPE_TIMESTAMP;
    ci.queryCount = query_count;
    if (vkCreateQueryPool(device, &ci, nullptr, &pools[i]) == VK_SUCCESS && pools[i] != VK_NULL_HANDLE) {
      any_created = true;
    } else {
      pools[i] = VK_NULL_HANDLE;
    }
  }
  out_has_ts = any_created;
}

inline constexpr uint32_t kMaxBorrowedQueries = 64u;

inline bool try_collect_slot(VkDevice device, VkQueryPool pool, uint32_t mark_end,
                             const std::vector<const char*>& labels, double timestamp_ns, bool& io_timed,
                             double& out_gpu_frame_ms, std::vector<std::pair<std::string, double>>& out_stages) {
  if (!io_timed || pool == VK_NULL_HANDLE || timestamp_ns <= 0.0) return true;
  if (mark_end == 0u || mark_end >= kMaxBorrowedQueries) {
    io_timed = false;
    return true;
  }
  uint64_t ticks[kMaxBorrowedQueries]{};
  const VkResult res = vkGetQueryPoolResults(device, pool, 0u, mark_end + 1u, sizeof(ticks), ticks, sizeof(uint64_t),
                                             VK_QUERY_RESULT_64_BIT);
  if (res == VK_NOT_READY) return false;
  io_timed = false;
  if (res != VK_SUCCESS) return true;

  auto ms = [&](uint32_t a, uint32_t b) {
    if (ticks[b] < ticks[a]) return 0.0;
    return double(ticks[b] - ticks[a]) * timestamp_ns / 1e6;
  };
  out_gpu_frame_ms = ms(0u, mark_end);
  out_stages.clear();
  for (uint32_t i = 0u; i < labels.size() && (i + 1u) <= mark_end; ++i) {
    out_stages.push_back({labels[i] ? labels[i] : "pass", ms(i, i + 1u)});
  }
  if (uint32_t(labels.size()) < mark_end) {
    out_stages.push_back({"rest", ms(uint32_t(labels.size()), mark_end)});
  }
  return true;
}

inline void copy_passes_to_abi(const std::vector<std::pair<std::string, double>>& stages,
                               ShiftGpuPassTiming* dst_passes, uint32_t& dst_count) {
  dst_count = 0u;
  if (!dst_passes) return;
  const size_t n = std::min<size_t>(stages.size(), SHIFT_RENDER_MAX_GPU_PASSES);
  for (size_t i = 0u; i < n; ++i) {
    ShiftGpuPassTiming& p = dst_passes[i];
    p = {};
    const size_t len = std::min(stages[i].first.size(), sizeof(p.name) - 1u);
    if (len > 0u) std::memcpy(p.name, stages[i].first.data(), len);
    p.name[len] = '\0';
    p.gpu_ms = static_cast<float>(stages[i].second);
  }
  dst_count = static_cast<uint32_t>(n);
}

}  // namespace carview::borrowed_timing
