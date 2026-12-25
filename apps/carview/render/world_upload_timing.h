// Lightweight timing diagnostics for world GPU upload submits (no monolith growth).
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>

#include "renderer_internal.h"
#include "world_gpu.h"

namespace carview::world_upload_timing {

inline uint64_t sum_copy_bytes(const std::vector<WorldGpu::Copy>& copies) {
  uint64_t total = 0u;
  for (const auto& c : copies) total += uint64_t(c.size);
  return total;
}

inline VkResult submit_pending_cmd_timed(const Renderer& r, bool use_xfer, VkQueue dst_q, std::mutex& dst_m,
                                         const VkSubmitInfo& submit, VkFence fence, uint64_t v_bytes, uint64_t i_bytes,
                                         size_t tex_count, size_t region_count, bool allow_reset) {
  const auto t0 = std::chrono::steady_clock::now();
  VkResult res;
  {
    ScopedQueueLock qlock(&r, use_xfer, dst_m);
    res = vkQueueSubmit(dst_q, 1, &submit, fence);
  }
  const double submit_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  const uint64_t total_bytes = v_bytes + i_bytes;
  if (submit_ms >= 10.0 || total_bytes >= (8ull << 20) || tex_count >= 32u) {
    std::fprintf(stderr,
                 "carview: world_upload_submit %.2fms [v=%.2fMB i=%.2fMB tex=%zu reg=%zu reset=%d xfer=%d res=%d]\n",
                 submit_ms, double(v_bytes) / 1048576.0, double(i_bytes) / 1048576.0, tex_count, region_count,
                 allow_reset ? 1 : 0, use_xfer ? 1 : 0, int(res));
  }
  return res;
}

}  // namespace carview::world_upload_timing
