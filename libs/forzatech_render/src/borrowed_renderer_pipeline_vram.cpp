// Borrowed-device Renderer pipeline-cache, VRAM telemetry, and GPU timing helpers.
#include "borrowed_gpu_timing.h"
#include "borrowed_renderer.h"
#include "renderer_internal.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace carview {
namespace {
std::mutex& borrowed_pipeline_cache_mutex() {
  static std::mutex m;
  return m;
}
}  // namespace

void Renderer::save_pipeline_cache(bool) const {
  if (!device_ || !pipeline_cache_ || options_.pipeline_cache_path.empty()) return;
  std::vector<uint8_t> data;
  size_t bytes = 0;
  {
    std::lock_guard<std::mutex> lock(borrowed_pipeline_cache_mutex());
    if (vkGetPipelineCacheData(device_, pipeline_cache_, &bytes, nullptr) != VK_SUCCESS || bytes == 0u) return;
    data.resize(bytes);
    if (vkGetPipelineCacheData(device_, pipeline_cache_, &bytes, data.data()) != VK_SUCCESS || bytes == 0u) return;
  }
  std::error_code ec;
  const std::filesystem::path dst(options_.pipeline_cache_path);
  if (dst.has_parent_path()) std::filesystem::create_directories(dst.parent_path(), ec);
  std::filesystem::path tmp = dst;
  tmp += ".tmp";
  std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
  if (!out || !out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(bytes))) return;
  out.close();
  std::filesystem::rename(tmp, dst, ec);
}

bool Renderer::compile_pipelines_parallel(const std::vector<std::function<VkResult(VkPipelineCache)>>& tasks,
                                          std::string& error) {
  if (tasks.size() <= 1u) {
    for (const auto& fn : tasks) {
      const VkResult vr = fn(pipeline_cache_);
      if (vr != VK_SUCCESS) {
        error = "borrowed pipeline compile failed (VkResult " + std::to_string(int(vr)) + ")";
        return false;
      }
    }
    return true;
  }
  const uint32_t hw = std::max(1u, std::thread::hardware_concurrency());
  const uint32_t nworkers = std::min<uint32_t>(uint32_t(tasks.size()), std::min(hw, 8u));
  std::atomic<size_t> next_idx{0};
  std::atomic<int> first_err{int(VK_SUCCESS)};
  std::atomic<size_t> first_err_idx{tasks.size()};
  // When pipeline_cache_ is already warm (loaded from disk or populated earlier in the session),
  // share it directly across workers for instant driver cache hits instead of cold sub-caches.
  const bool use_private_caches = !pipeline_cache_loaded_ && pipeline_cache_ != VK_NULL_HANDLE;
  std::vector<VkPipelineCache> sub_caches(use_private_caches ? nworkers : 0u, VK_NULL_HANDLE);
  std::vector<std::thread> threads;
  threads.reserve(nworkers);
  for (uint32_t w = 0; w < nworkers; ++w) {
    VkPipelineCache cache = pipeline_cache_;
    if (use_private_caches) {
      VkPipelineCacheCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
      if (vkCreatePipelineCache(device_, &ci, nullptr, &sub_caches[w]) == VK_SUCCESS && sub_caches[w]) {
        cache = sub_caches[w];
      }
    }
    threads.emplace_back([&, cache]() {
      while (first_err.load(std::memory_order_relaxed) == int(VK_SUCCESS)) {
        const size_t i = next_idx.fetch_add(1u, std::memory_order_relaxed);
        if (i >= tasks.size()) break;
        const VkResult vr = tasks[i](cache);
        if (vr != VK_SUCCESS) {
          int expected = int(VK_SUCCESS);
          if (first_err.compare_exchange_strong(expected, int(vr), std::memory_order_acq_rel)) first_err_idx.store(i);
        }
      }
    });
  }
  for (auto& t : threads) t.join();
  if (use_private_caches) {
    std::vector<VkPipelineCache> valid_subs;
    for (VkPipelineCache c : sub_caches) {
      if (c) valid_subs.push_back(c);
    }
    if (pipeline_cache_ && !valid_subs.empty()) {
      std::lock_guard<std::mutex> lock(borrowed_pipeline_cache_mutex());
      (void)vkMergePipelineCaches(device_, pipeline_cache_, uint32_t(valid_subs.size()), valid_subs.data());
    }
    for (VkPipelineCache c : valid_subs) vkDestroyPipelineCache(device_, c, nullptr);
  }
  if (pipeline_cache_) pipeline_cache_loaded_ = true;
  const int err_code = first_err.load(std::memory_order_acquire);
  if (err_code != int(VK_SUCCESS)) {
    error = "borrowed pipeline compile failed at task " + std::to_string(first_err_idx.load()) + "/" +
            std::to_string(tasks.size()) + " (VkResult " + std::to_string(err_code) + ")";
    return false;
  }
  return true;
}

VkDeviceSize Renderer::device_local_bytes() const {
  VkDeviceSize total = 0;
  for (uint32_t i = 0; i < memory_properties_.memoryHeapCount; ++i)
    if (memory_properties_.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
      total += memory_properties_.memoryHeaps[i].size;
  return total > 0 ? total : vram_stats(false).device_local_budget;
}

Renderer::VramStats Renderer::vram_stats(bool fresh) const {
  if (!allocator_) return {};
  const auto now = std::chrono::steady_clock::now();
  if (!fresh) {
    std::lock_guard<std::mutex> lock(vram_cache_mutex_);
    if (vram_cache_valid_ && (now - vram_cache_at_) < std::chrono::milliseconds(250)) return vram_cache_;
  }
  VramStats s{};
  VmaBudget budgets[VK_MAX_MEMORY_HEAPS]{};
  vmaGetHeapBudgets(allocator_, budgets);
  for (uint32_t i = 0; i < memory_properties_.memoryHeapCount; ++i) {
    s.block_count += budgets[i].statistics.blockCount;
    s.allocation_count += budgets[i].statistics.allocationCount;
    s.block_bytes += budgets[i].statistics.blockBytes;
    s.allocation_bytes += budgets[i].statistics.allocationBytes;
    if (memory_properties_.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
      s.device_local_usage += budgets[i].usage, s.device_local_budget += budgets[i].budget;
    }
  }
  std::lock_guard<std::mutex> lock(vram_cache_mutex_);
  vram_cache_ = s, vram_cache_at_ = now, vram_cache_valid_ = true;
  return s;
}

Renderer::VramStats Renderer::vram_detailed_stats() const {
  return vram_stats(true);
}

void Renderer::mark(VkCommandBuffer cmd, const char* label) {
  if (!timing_ || !ts_pool_ || mark_labels_.size() + 2u >= kTimestamps) return;
  static const bool force_inner_ts =
      std::getenv("SHIFT_INNER_TIMESTAMPS") && std::getenv("SHIFT_INNER_TIMESTAMPS")[0] == '1';
  if (lazy_memory_supported_ && in_render_pass_ && !force_inner_ts) return;
  mark_labels_.push_back(label);
  vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, ts_pool_, uint32_t(mark_labels_.size()));
}

void Renderer::collect_slot_timing(FrameSlot& s) {
  (void)borrowed_timing::try_collect_slot(device_, s.timestamps, s.mark_end, s.labels, timestamp_ns_, s.timed,
                                          gpu_frame_ms_, slot_stages_);
}

}  // namespace carview
