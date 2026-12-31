// Borrowed-device VkQueryPool GPU pass timestamp helpers (keeps borrowed_renderer.cpp compact).
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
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

inline void maybe_log_gpu_stages(double frame_ms, const std::vector<std::pair<std::string, double>>& stages) {
  static const bool s_enabled = []() {
    const char* v = std::getenv("SHIFT_GPU_STAGE_LOG");
    return v && v[0] == '1';
  }();
  if (!s_enabled) return;
  static uint32_t s_frames = 0u;
  static double s_total_ms = 0.0;
  static std::vector<std::pair<std::string, double>> s_acc;
  s_total_ms += frame_ms;
  for (const auto& [name, ms] : stages) {
    auto it = std::find_if(s_acc.begin(), s_acc.end(), [&](const auto& p) { return p.first == name; });
    if (it != s_acc.end())
      it->second += ms;
    else
      s_acc.emplace_back(name, ms);
  }
  if (++s_frames < 300u) return;
  const double inv = 1.0 / double(s_frames);
  std::fprintf(stdout, "[GPU_STAGES %uf] total=%.3fms |", s_frames, s_total_ms * inv);
  for (const auto& [name, sum] : s_acc) std::fprintf(stdout, " %s=%.3f", name.c_str(), sum * inv);
  std::fprintf(stdout, "\n");
  std::fflush(stdout);
  s_frames = 0u;
  s_total_ms = 0.0;
  s_acc.clear();
}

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
  maybe_log_gpu_stages(out_gpu_frame_ms, out_stages);
  return true;
}

inline void copy_passes_to_abi(const std::vector<std::pair<std::string, double>>& stages,
                               ShiftGpuPassTiming* dst_passes, uint32_t& dst_count) {
  dst_count = 0u;
  if (!dst_passes) return;
  for (size_t i = 0u; i < stages.size() && dst_count < SHIFT_RENDER_MAX_GPU_PASSES; ++i) {
    if (stages[i].second < 0.05) continue;
    ShiftGpuPassTiming& p = dst_passes[dst_count++];
    p = {};
    const size_t len = std::min(stages[i].first.size(), sizeof(p.name) - 1u);
    if (len > 0u) std::memcpy(p.name, stages[i].first.data(), len);
    p.name[len] = '\0';
    p.gpu_ms = static_cast<float>(stages[i].second);
  }
}

inline void maybe_log_slow_borrowed_frame(double tgt_ms, double rec_ms, uint32_t w, uint32_t h, VkFormat fmt) {
  if (tgt_ms < 10.0 && rec_ms < 20.0) return;
  std::fprintf(stderr, "ft: slow borrowed_frame tgt=%.2fms rec=%.2fms (%ux%u fmt=%d)\n", tgt_ms, rec_ms, w, h,
               int(fmt));
}

inline double elapsed_ms_since(std::chrono::steady_clock::time_point t0) {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

inline void log_rec_if_slow(std::chrono::steady_clock::time_point t0, uint32_t w, uint32_t h, VkFormat fmt) {
  maybe_log_slow_borrowed_frame(0.0, elapsed_ms_since(t0), w, h, fmt);
}

inline size_t create_pipeline_cache_from_disk(VkDevice dev, const std::filesystem::path& path, VkPipelineCache& out) {
  std::vector<uint8_t> cache_bytes;
  if (!path.empty()) {
    std::ifstream cf(path, std::ios::binary | std::ios::ate);
    if (cf) {
      const auto sz = cf.tellg();
      if (sz > 0 && sz < 128ll * 1024 * 1024) {
        cache_bytes.resize(size_t(sz));
        cf.seekg(0, std::ios::beg);
        if (!cf.read(reinterpret_cast<char*>(cache_bytes.data()), sz)) cache_bytes.clear();
      }
    }
  }
  VkPipelineCacheCreateInfo pci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
  pci.initialDataSize = cache_bytes.size();
  pci.pInitialData = cache_bytes.empty() ? nullptr : cache_bytes.data();
  if (vkCreatePipelineCache(dev, &pci, nullptr, &out) != VK_SUCCESS && !cache_bytes.empty()) {
    cache_bytes.clear();
    pci.initialDataSize = 0;
    pci.pInitialData = nullptr;
    (void)vkCreatePipelineCache(dev, &pci, nullptr, &out);
  }
  return cache_bytes.size();
}

inline void save_pipeline_cache_to_disk(VkDevice dev, VkPipelineCache cache, const std::filesystem::path& path) {
  if (!dev || !cache || path.empty()) return;
  size_t bytes = 0u;
  if (vkGetPipelineCacheData(dev, cache, &bytes, nullptr) != VK_SUCCESS || bytes == 0u) return;
  std::vector<uint8_t> data(bytes);
  if (vkGetPipelineCacheData(dev, cache, &bytes, data.data()) != VK_SUCCESS || bytes == 0u) return;
  std::error_code ec;
  if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
  std::filesystem::path tmp = path;
  tmp += ".tmp";
  std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
  if (!out || !out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(bytes))) return;
  out.close();
  std::filesystem::rename(tmp, path, ec);
  if (ec) std::filesystem::remove(tmp, ec);
}

}  // namespace carview::borrowed_timing
