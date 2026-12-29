// Lock-free 10-second stereo PCM ringbuffer and missing-cue ledger implementation for shift_forzatech_audio.
#include "forzatech_audio_session.h"

#include <algorithm>
#include <cstring>
#include <vector>

#include "shift/core/session_ledger.h"

namespace shift::forzatech_audio {

void LockFreePcmRing::set_recording(bool enabled, uint32_t sample_rate) {
  if (sample_rate > 0u) sample_rate_.store(sample_rate, std::memory_order_relaxed);
  if (enabled) {
    if (!allocated_.load(std::memory_order_acquire)) {
      std::lock_guard<std::mutex> lk(alloc_mu_);
      if (!allocated_.load(std::memory_order_relaxed)) {
        buf_.assign(size_t(cap_) * 2u, 0.0f);
        allocated_.store(true, std::memory_order_release);
      }
    }
    if (!active_.load(std::memory_order_relaxed)) {
      epoch_start_.store(write_pos_.load(std::memory_order_acquire), std::memory_order_release);
      active_.store(true, std::memory_order_release);
    }
  } else {
    active_.store(false, std::memory_order_release);
  }
}

void LockFreePcmRing::push_stereo(const float* interleaved_lr, uint32_t frames) noexcept {
  if (!active_.load(std::memory_order_acquire) || !allocated_.load(std::memory_order_acquire) || !interleaved_lr ||
      frames == 0u) {
    return;
  }
  const float* src = interleaved_lr;
  uint32_t to_write = frames;
  uint64_t pos = write_pos_.load(std::memory_order_relaxed);
  if (to_write > cap_) {
    const uint32_t skip = to_write - cap_;
    src += size_t(skip) * 2u;
    pos += skip;
    to_write = cap_;
  }
  const uint32_t idx = static_cast<uint32_t>(pos % uint64_t(cap_));
  const uint32_t first = std::min(to_write, cap_ - idx);
  std::memcpy(buf_.data() + size_t(idx) * 2u, src, size_t(first) * 2u * sizeof(float));
  const uint32_t second = to_write - first;
  if (second > 0u) {
    std::memcpy(buf_.data(), src + size_t(first) * 2u, size_t(second) * 2u * sizeof(float));
  }
  write_pos_.store(pos + to_write, std::memory_order_release);
}

uint32_t LockFreePcmRing::copy_recent(float* out_interleaved_lr, uint32_t max_frames,
                                      uint32_t* out_sample_rate) const noexcept {
  if (out_sample_rate) *out_sample_rate = sample_rate_.load(std::memory_order_relaxed);
  if (!out_interleaved_lr || max_frames == 0u || !allocated_.load(std::memory_order_acquire)) return 0u;
  for (int attempt = 0; attempt < 4; ++attempt) {
    const uint64_t w0 = write_pos_.load(std::memory_order_acquire);
    const uint64_t e0 = epoch_start_.load(std::memory_order_acquire);
    if (w0 <= e0) return 0u;
    const uint64_t span = std::min<uint64_t>(w0 - e0, uint64_t(cap_));
    const uint32_t n = static_cast<uint32_t>(std::min<uint64_t>(span, uint64_t(max_frames)));
    if (n == 0u) return 0u;
    const uint64_t start = w0 - uint64_t(n);
    const uint32_t idx = static_cast<uint32_t>(start % uint64_t(cap_));
    const uint32_t first = std::min(n, cap_ - idx);
    std::memcpy(out_interleaved_lr, buf_.data() + size_t(idx) * 2u, size_t(first) * 2u * sizeof(float));
    const uint32_t second = n - first;
    if (second > 0u) {
      std::memcpy(out_interleaved_lr + size_t(first) * 2u, buf_.data(), size_t(second) * 2u * sizeof(float));
    }
    const uint64_t w1 = write_pos_.load(std::memory_order_acquire);
    if (w1 >= start && (w1 - start) <= uint64_t(cap_)) return n;
  }
  return 0u;
}

void record_audio_session_event(ShiftAudioMissingCategory cat, std::string_view key, std::string_view detail) {
  auto& ledger = shift::core::audio_session_ledger();
  if (!ledger.enabled()) return;
  ledger.record_in_context(static_cast<uint32_t>(cat), key, detail);
}

uint32_t drain_audio_session_events(ShiftAudioMissingEvent* out_events, uint32_t max_events) {
  if (!out_events || max_events == 0u) return 0u;
  std::vector<shift::core::SessionLedgerEntry> drained;
  const size_t n = shift::core::audio_session_ledger().drain(drained, max_events);
  for (size_t i = 0; i < n; ++i) {
    const auto& src = drained[i];
    auto& dst = out_events[i];
    dst = {};
    dst.category = src.category;
    dst.count = src.count;
    dst.first_frame = src.first_frame;
    dst.last_frame = src.last_frame;
    dst.car_id = src.car_id;
    dst.world_pos[0] = src.world_pos[0];
    dst.world_pos[1] = src.world_pos[1];
    dst.world_pos[2] = src.world_pos[2];
    std::memcpy(dst.key, src.key, sizeof(dst.key));
    std::memcpy(dst.detail, src.detail, sizeof(dst.detail));
  }
  return static_cast<uint32_t>(n);
}

}  // namespace shift::forzatech_audio
