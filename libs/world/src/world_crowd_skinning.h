// Parallel multi-LOD AVX2/NEON spectator skeletal skinning with compact per-LOD SoA caches.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "world/world_anim.h"

namespace world {

struct CrowdAnimTrackData;

struct SkinnedSpectatorTask {
  const SpectatorMeshLod* mesh = nullptr;
  const std::vector<uint16_t>* indices = nullptr;
  const CrowdAnimTrackData* track = nullptr;
  size_t lod_idx = 0;
  size_t max_rig_bones = 19;
  size_t out_offset = 0;
  float px = 0.0f;
  float py = 0.0f;
  float pz = 0.0f;
  float scale = 1.0f;
  float cyaw = 1.0f;
  float syaw = 0.0f;
  float anim_time_sec = 0.0f;
  std::array<float, 2> diff_off{};
  std::array<float, 2> lm_off{};
  bool has_rig = false;
};

// Skins a batch of spectators in parallel across all LODs (0..3) using compact per-LOD SoA
// arrays + AVX2/NEON kernels (with exact scalar fallback), writing into `out_verts`.
void skin_spectator_batch_parallel(const std::vector<SkinnedSpectatorTask>& tasks, float inv_grid, float uv_pad,
                                   const std::array<float, 3>& tint_dark, const std::array<float, 3>& tint_light,
                                   SpectatorVertex* out_verts);

}  // namespace world
