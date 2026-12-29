// Lock-free 10-second stereo PCM ringbuffer and cold-path missing-cue helpers for shift_forzatech_audio.
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string_view>
#include <vector>

#include "shift/forzatech_audio_session_api.h"

namespace shift::forzatech_audio {

class LockFreePcmRing {
 public:
  static constexpr uint32_t kDefaultSampleRate = 48000u;
  static constexpr uint32_t kCapacityFrames = kDefaultSampleRate * 10u;  // 480,000 stereo frames = 10 s @ 48 kHz

  explicit LockFreePcmRing(uint32_t capacity_frames = kCapacityFrames) : cap_(capacity_frames ? capacity_frames : 1u) {}

  void set_recording(bool enabled, uint32_t sample_rate = kDefaultSampleRate);
  bool recording() const noexcept { return active_.load(std::memory_order_relaxed); }

  // Wait-free writer called on the real-time audio render thread (zero mutexes).
  void push_stereo(const float* interleaved_lr, uint32_t frames) noexcept;

  // Lock-free reader returning up to max_frames chronologically oldest -> newest.
  uint32_t copy_recent(float* out_interleaved_lr, uint32_t max_frames, uint32_t* out_sample_rate) const noexcept;

  uint32_t capacity_frames() const noexcept { return cap_; }
  uint32_t sample_rate() const noexcept { return sample_rate_.load(std::memory_order_relaxed); }

 private:
  uint32_t cap_ = kCapacityFrames;
  mutable std::mutex alloc_mu_;
  std::vector<float> buf_;
  std::atomic<bool> allocated_{false};
  std::atomic<bool> active_{false};
  std::atomic<uint32_t> sample_rate_{kDefaultSampleRate};
  std::atomic<uint64_t> write_pos_{0u};
  std::atomic<uint64_t> epoch_start_{0u};
};

void record_audio_session_event(ShiftAudioMissingCategory cat, std::string_view key, std::string_view detail);
uint32_t drain_audio_session_events(ShiftAudioMissingEvent* out_events, uint32_t max_events);

}  // namespace shift::forzatech_audio
