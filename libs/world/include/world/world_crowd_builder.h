// Lock-free guest-authoritative crowd mesh builder (supports TU4's 500 3D
// skinned spectators + distant sprites.xds impostors without locking
// AnimatedWorldSystem's shared cache mutex).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "world/world_anim.h"

namespace world {

struct GuestCrowdSpectator {
  std::array<float, 3> pos{};
  float yaw_rad = 0.0f;
  float scale = 1.0f;
  uint8_t crowd_class = 0u;
  uint8_t model_seed = 0u;
  bool is_walker = false;
  bool has_scale = false;
  std::array<uint8_t, 3> lm_rgb{0u, 0u, 0u};
};

struct GuestCrowdBuildStats {
  uint32_t skinned_3d_count = 0u;
  uint32_t impostor_count = 0u;
  uint32_t culled_count = 0u;
  uint32_t unresolved_class_count = 0u;
};

// Builds 3D skinned spectator meshes (up to TU4's 500-spectator cap) and
// distant sprites.xds impostors directly from guest-authoritative spectators.
// Thread-safe & lock-free: reads only immutable `cat` and caller-owned `guests`.
void build_guest_crowd_mesh(const SpectatorCatalog& cat, const TrackPostConfig& post_cfg,
                            std::span<const GuestCrowdSpectator> guests, double eye_x, double eye_y, double eye_z,
                            float time_sec, const SpectatorFrustum* frustum, std::vector<SpectatorVertex>& out_verts,
                            std::vector<std::array<float, 4>>* out_shadows, GuestCrowdBuildStats* out_stats = nullptr);

}  // namespace world
