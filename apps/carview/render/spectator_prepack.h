// Pure RAII handoff for worker-thread pre-packed spectator vertices (Vulkan-free).
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace carview {

constexpr size_t kPackedSpectatorVertBytes = 48u;
constexpr size_t kPackedSpectatorAlphaByteOffset = 35u;

struct PrepackedSpectatorPayload {
  const void* world_verts = nullptr;
  uint32_t vert_count = 0u;
  uint32_t solid_count = 0u;
  double origin_x = 0.0;
  double origin_z = 0.0;
};

inline bool spectator_prepack_origin_matches(double packed_ox, double packed_oz, double cur_ox, double cur_oz,
                                             double tol = 1e-6) {
  return std::fabs(packed_ox - cur_ox) <= tol && std::fabs(packed_oz - cur_oz) <= tol;
}

inline const PrepackedSpectatorPayload*& scoped_prepacked_spectator_slot() {
  thread_local const PrepackedSpectatorPayload* slot = nullptr;
  return slot;
}

inline const PrepackedSpectatorPayload* current_prepacked_spectator() {
  return scoped_prepacked_spectator_slot();
}

// Exposes a worker-packed spectator vertex buffer solely for the synchronous
// duration of set_spectator_mesh() on the render thread.
class ScopedPrepackedSpectator {
 public:
  explicit ScopedPrepackedSpectator(const PrepackedSpectatorPayload* payload)
      : prev_(scoped_prepacked_spectator_slot()) {
    scoped_prepacked_spectator_slot() = payload;
  }
  ~ScopedPrepackedSpectator() { scoped_prepacked_spectator_slot() = prev_; }
  ScopedPrepackedSpectator(const ScopedPrepackedSpectator&) = delete;
  ScopedPrepackedSpectator& operator=(const ScopedPrepackedSpectator&) = delete;

 private:
  const PrepackedSpectatorPayload* prev_ = nullptr;
};

}  // namespace carview
