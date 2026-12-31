// Global priority slow-storage I/O arbiter for VFS positioned & batched reads.
// Detects slow storage (measured read throughput < 60 MB/s, e.g. microSD / Android FUSE / HDD)
// and serializes competing disk windows with foreground-over-background priority while
// staying lock-free (single atomic load) on fast NVMe / SSD storage.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace shift::vfs {

enum class IoPriority : uint8_t {
  kLow = 0,   // Background extent warming / opportunistic prefetch
  kHigh = 1,  // Foreground world/car/UI streaming
};

class StorageIoArbiter {
 public:
  static constexpr double kSlowStorageThresholdMbps = 60.0;

  static StorageIoArbiter& instance() {
    static StorageIoArbiter inst;
    return inst;
  }

  void record_read_sample(size_t bytes, uint64_t elapsed_ns) noexcept {
    if (bytes < (64u << 10) || elapsed_ns == 0u) return;
    const double mbps = (static_cast<double>(bytes) / 1048576.0) / (static_cast<double>(elapsed_ns) * 1e-9);
    if (mbps <= 0.0 || mbps > 200000.0) return;
    std::lock_guard<std::mutex> lock(stats_mu_);
    if (!has_sample_) {
      ewma_mbps_ = mbps;
      has_sample_ = true;
    } else {
      ewma_mbps_ = ewma_mbps_ * 0.75 + mbps * 0.25;
    }
    slow_detected_.store(ewma_mbps_ < kSlowStorageThresholdMbps, std::memory_order_release);
  }

  bool is_slow_storage() const noexcept {
    const int ov = test_override_.load(std::memory_order_acquire);
    if (ov >= 0) return ov != 0;
    return slow_detected_.load(std::memory_order_acquire);
  }

  double measured_mbps() const noexcept {
    std::lock_guard<std::mutex> lock(stats_mu_);
    return ewma_mbps_;
  }

  // Test hook: -1 = auto (measured), 0 = force fast, 1 = force slow.
  void set_slow_storage_override_for_test(int state) noexcept {
    test_override_.store(state, std::memory_order_release);
  }

  class ScopedReadSlot {
   public:
    explicit ScopedReadSlot(IoPriority prio) : arbiter_(StorageIoArbiter::instance()) {
      if (!arbiter_.is_slow_storage()) return;
      arbiter_.acquire(prio);
      held_ = true;
    }
    ~ScopedReadSlot() {
      if (held_) arbiter_.release();
    }
    ScopedReadSlot(const ScopedReadSlot&) = delete;
    ScopedReadSlot& operator=(const ScopedReadSlot&) = delete;
    bool serialized() const noexcept { return held_; }

   private:
    StorageIoArbiter& arbiter_;
    bool held_ = false;
  };

 private:
  StorageIoArbiter() {
#ifdef __ANDROID__
    slow_detected_.store(true, std::memory_order_release);
#else
    slow_detected_.store(false, std::memory_order_release);
#endif
  }

  void acquire(IoPriority prio) {
    std::unique_lock<std::mutex> lock(io_mu_);
    if (prio == IoPriority::kHigh) {
      ++high_waiters_;
      io_cv_.wait(lock, [this]() { return !busy_; });
      --high_waiters_;
    } else {
      io_cv_.wait(lock, [this]() { return !busy_ && high_waiters_ == 0u; });
    }
    busy_ = true;
  }

  void release() {
    {
      std::lock_guard<std::mutex> lock(io_mu_);
      busy_ = false;
    }
    io_cv_.notify_all();
  }

  mutable std::mutex stats_mu_;
  double ewma_mbps_ = 0.0;
  bool has_sample_ = false;
  std::atomic<bool> slow_detected_{false};
  std::atomic<int> test_override_{-1};

  std::mutex io_mu_;
  std::condition_variable io_cv_;
  bool busy_ = false;
  uint32_t high_waiters_ = 0u;
};

}  // namespace shift::vfs
