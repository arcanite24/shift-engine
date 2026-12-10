#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace audio {

// Frame positions on the host monotonic clock at SDL callback entry.
class PcmTapClock {
 public:
  void reset();
  void record(size_t frames, bool first_chunk);
  bool write(const std::filesystem::path& wav_path, size_t written_frames) const;

 private:
  struct Point {
    size_t frame;
    int64_t time_ns;
  };

  size_t frames_ = 0;
  std::vector<Point> points_;
};

}  // namespace audio
