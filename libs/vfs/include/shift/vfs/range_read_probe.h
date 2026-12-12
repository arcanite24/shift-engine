#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "shift/vfs/vfs.h"

namespace shift::vfs {

// Scope to the streaming worker. Excludes ZIP member inflation, CRC and
// unrelated reads by the audio, main and other streaming threads.
struct RangeReadStats {
  uint64_t reads = 0;
  uint64_t bytes = 0;
  double elapsed_ms = 0;
  double longest_ms = 0;
};

class RangeReadProbe {
 public:
  explicit RangeReadProbe(RangeReadStats* stats) : previous_(std::exchange(active_, stats)) {}
  ~RangeReadProbe() { active_ = previous_; }
  RangeReadProbe(const RangeReadProbe&) = delete;
  RangeReadProbe& operator=(const RangeReadProbe&) = delete;

  static bool read(const IMountSource& source, std::string_view path, uint64_t offset, size_t length,
                   std::vector<uint8_t>& out, std::string* error) {
    if (!active_) return source.read_file_range(path, offset, length, out, error);
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    const bool ok = source.read_file_range(path, offset, length, out, error);
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    ++active_->reads;
    if (ok) active_->bytes += length;
    active_->elapsed_ms += ms;
    if (ms > active_->longest_ms) active_->longest_ms = ms;
    return ok;
  }

 private:
  inline static thread_local RangeReadStats* active_ = nullptr;
  RangeReadStats* previous_;
};

}  // namespace shift::vfs
