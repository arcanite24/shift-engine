// Resolved-extent read coalescing (with strict read-amplification cap) and optional
// lowest-priority foreground-yielding extent warming for StreamingZipArchive (Phase 4).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <shared_mutex>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace shift::vfs {

class VirtualFileSystem;

// Process-wide foreground streaming I/O activity tracker so background extent warmers
// yield immediately when demand reads are active.
std::atomic<uint32_t>& foreground_io_counter();

struct ForegroundIoGuard {
  ForegroundIoGuard() { foreground_io_counter().fetch_add(1u, std::memory_order_acq_rel); }
  ~ForegroundIoGuard() { foreground_io_counter().fetch_sub(1u, std::memory_order_acq_rel); }
  ForegroundIoGuard(const ForegroundIoGuard&) = delete;
  ForegroundIoGuard& operator=(const ForegroundIoGuard&) = delete;
};

struct ResolvedExtent {
  uint64_t offset = 0;
  uint64_t size = 0;
  size_t request_index = 0;
};

struct CoalescedReadWindow {
  uint64_t offset = 0;
  uint64_t length = 0;
  uint64_t useful_bytes = 0;
  std::vector<size_t> request_indices;
};

// Plans offset-sorted contiguous read windows bounded by BOTH max_window_bytes and
// max_read_amplification (window_length <= max_read_amplification * useful_bytes).
std::vector<CoalescedReadWindow> plan_coalesced_read_windows(std::span<const ResolvedExtent> sorted_extents,
                                                             size_t max_window_bytes = 2u << 20,
                                                             size_t max_gap_bytes = 256u << 10,
                                                             double max_read_amplification = 2.0);

struct ExtentCacheStats {
  uint64_t span_begin = 0;
  uint64_t span_end = 0;
  uint64_t resident_bytes = 0;
  uint64_t target_bytes = 0;
  uint64_t hits = 0;
  uint64_t misses = 0;
  bool active = false;
  bool complete = false;
};

// Optional bounded, evictable chunk store covering ONLY an archive's resolved
// deduplicated selected-member byte span (never raw duplicate archive tails).
class ArchiveExtentCache {
 public:
  static constexpr size_t kChunkBytes = 2u << 20;  // 2 MiB sequential slices

  ArchiveExtentCache() = default;
  ~ArchiveExtentCache();
  ArchiveExtentCache(const ArchiveExtentCache&) = delete;
  ArchiveExtentCache& operator=(const ArchiveExtentCache&) = delete;

  // Starts lowest-priority foreground-yielding warming over [span_begin, span_end)
  // capped by budget_bytes. Safe to call once per opened archive.
  bool start_warming(const VirtualFileSystem& vfs, std::string archive_vpath, uint64_t span_begin, uint64_t span_end,
                     size_t budget_bytes);

  // Stops any background warmer thread and releases all cached chunk memory.
  void stop_and_clear();

  // Returns true and copies [offset, offset + length) if every covered chunk is resident.
  bool try_read_range(uint64_t offset, size_t length, std::vector<uint8_t>& out) const;

  ExtentCacheStats stats() const;

 private:
  void worker_loop(const VirtualFileSystem* vfs, std::string archive_vpath);

  mutable std::shared_mutex mutex_;
  uint64_t span_begin_ = 0;
  uint64_t span_end_ = 0;
  uint64_t target_bytes_ = 0;
  std::vector<std::shared_ptr<const std::vector<uint8_t>>> chunks_;
  std::atomic<uint64_t> resident_bytes_{0};
  mutable std::atomic<uint64_t> hits_{0};
  mutable std::atomic<uint64_t> misses_{0};
  std::atomic<bool> stop_{false};
  std::atomic<bool> active_{false};
  std::atomic<bool> complete_{false};
  std::thread worker_;
};

}  // namespace shift::vfs
