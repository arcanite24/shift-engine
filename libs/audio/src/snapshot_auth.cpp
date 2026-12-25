// Lock-free guest-authoritative category mix override for SnapshotMatrix / AudioEngine.
#include "audio/audio_engine.h"
#include "audio/snapshots.h"

#include <algorithm>
#include <cmath>

namespace audio {

void SnapshotMatrix::set_auth_category_gains(const float* gains, size_t count) {
  if (!gains || count == 0u) {
    clear_auth_category_gains();
    return;
  }
  const size_t n = std::min<size_t>(count, size_t(kMaxAuthCategories));
  for (size_t i = 0; i < n; ++i) {
    const float v = gains[i];
    const float clean = std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
    auth_mix_.gains[i].store(clean, std::memory_order_relaxed);
  }
  for (size_t i = n; i < size_t(kMaxAuthCategories); ++i) {
    auth_mix_.gains[i].store(1.0f, std::memory_order_relaxed);
  }
  auth_mix_.count.store(uint32_t(n), std::memory_order_release);
  auth_mix_.active.store(true, std::memory_order_release);
}

void SnapshotMatrix::clear_auth_category_gains() {
  auth_mix_.active.store(false, std::memory_order_release);
}

void AudioEngine::set_auth_category_gains(const float* gains, size_t count) {
  matrix_.set_auth_category_gains(gains, count);
}

void AudioEngine::clear_auth_category_gains() {
  matrix_.clear_auth_category_gains();
}

}  // namespace audio
