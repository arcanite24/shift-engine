#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "shift/vfs/vfs.h"

namespace shift::vfs {

// Per-request mount read summary. Excludes ZIP member inflation, CRC, and
// unrelated reads by audio, main, or other streaming threads.
struct RangeReadStats {
  uint64_t reads = 0;
  uint64_t bytes = 0;
  double elapsed_ms = 0;
  double longest_ms = 0;

  void merge(const RangeReadStats& other) {
    reads += other.reads;
    bytes += other.bytes;
    elapsed_ms += other.elapsed_ms;
    if (other.longest_ms > longest_ms) longest_ms = other.longest_ms;
  }
};

// Lock-free accumulator safe to attach to multiple worker threads executing
// parallel I/O for a single streaming request_id.
class RangeReadAccumulator {
 public:
  void record(uint64_t bytes, uint64_t elapsed_ns, bool ok) {
    reads_.fetch_add(1u, std::memory_order_relaxed);
    if (ok) bytes_.fetch_add(bytes, std::memory_order_relaxed);
    elapsed_ns_.fetch_add(elapsed_ns, std::memory_order_relaxed);
    uint64_t prev = longest_ns_.load(std::memory_order_relaxed);
    while (elapsed_ns > prev && !longest_ns_.compare_exchange_weak(prev, elapsed_ns, std::memory_order_relaxed)) {}
  }

  RangeReadStats snapshot() const {
    RangeReadStats s{};
    s.reads = reads_.load(std::memory_order_relaxed);
    s.bytes = bytes_.load(std::memory_order_relaxed);
    s.elapsed_ms = double(elapsed_ns_.load(std::memory_order_relaxed)) * 1e-6;
    s.longest_ms = double(longest_ns_.load(std::memory_order_relaxed)) * 1e-6;
    return s;
  }

 private:
  std::atomic<uint64_t> reads_{0};
  std::atomic<uint64_t> bytes_{0};
  std::atomic<uint64_t> elapsed_ns_{0};
  std::atomic<uint64_t> longest_ns_{0};
};

class RangeReadProbe {
 public:
  explicit RangeReadProbe(RangeReadStats* stats)
      : prev_stats_(std::exchange(active_, stats)), prev_accum_(std::exchange(active_accum_, nullptr)) {}
  explicit RangeReadProbe(RangeReadAccumulator* accum)
      : prev_stats_(std::exchange(active_, nullptr)), prev_accum_(std::exchange(active_accum_, accum)) {}
  ~RangeReadProbe() {
    active_ = prev_stats_;
    active_accum_ = prev_accum_;
  }
  RangeReadProbe(const RangeReadProbe&) = delete;
  RangeReadProbe& operator=(const RangeReadProbe&) = delete;

  static RangeReadAccumulator* current_accumulator() { return active_accum_; }

  static bool read(const IMountSource& source, std::string_view path, uint64_t offset, size_t length,
                   std::vector<uint8_t>& out, std::string* error) {
    if (!active_ && !active_accum_) return source.read_file_range(path, offset, length, out, error);
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    const bool ok = source.read_file_range(path, offset, length, out, error);
    const auto elapsed_ns =
        uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count());
    if (active_accum_) {
      active_accum_->record(uint64_t(length), elapsed_ns, ok);
    } else if (active_) {
      const double ms = double(elapsed_ns) * 1e-6;
      ++active_->reads;
      if (ok) active_->bytes += length;
      active_->elapsed_ms += ms;
      if (ms > active_->longest_ms) active_->longest_ms = ms;
    }
    return ok;
  }

 private:
  inline static thread_local RangeReadStats* active_ = nullptr;
  inline static thread_local RangeReadAccumulator* active_accum_ = nullptr;
  RangeReadStats* prev_stats_;
  RangeReadAccumulator* prev_accum_;
};

}  // namespace shift::vfs
