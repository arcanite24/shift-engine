#include "audio/pcm_tap_clock.h"

#include <chrono>
#include <fstream>

namespace audio {

void PcmTapClock::reset() {
  frames_ = 0;
  points_.clear();
  points_.reserve(65536);
}

void PcmTapClock::record(size_t frames, bool first_chunk) {
  if (first_chunk && points_.size() < points_.capacity()) {
    using namespace std::chrono;
    // MSVC steady_clock and Python perf_counter_ns both use the system QPC.
    points_.push_back({frames_, duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count()});
  }
  frames_ += frames;
}

bool PcmTapClock::write(const std::filesystem::path& wav_path, size_t written_frames) const {
  auto path = wav_path;
  path += ".clock.csv";
  std::ofstream out(path, std::ios::trunc);
  out << "frame,qpc_ns\n";
  for (const auto& point : points_) {
    if (point.frame >= written_frames) break;
    out << point.frame << ',' << point.time_ns << '\n';
  }
  return out.good();
}

}  // namespace audio
