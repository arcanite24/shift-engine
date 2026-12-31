// Triple-buffered Vulkan dynamic vertex buffer side-table for CPU-skinned kind-4 `.pgeo` props/NPCs.
#pragma once

#include <vk_mem_alloc.h>
#include <volk.h>

#include <cstdint>

namespace world {
struct AnimatedPgeoSubmesh;
}

namespace carview {

class Showroom;

namespace showroom_skinned_pgeo {

// Acquires the skinned-pgeo mutex and owner state ONCE per Showroom::set_pgeo_instances()
// call instead of locking/hashing per submesh on the GPU Submission thread.
struct BatchScope {
  explicit BatchScope(const Showroom* owner);
  ~BatchScope();
  BatchScope(const BatchScope&) = delete;
  BatchScope& operator=(const BatchScope&) = delete;

 private:
  const Showroom* prev_owner_ = nullptr;
  void* prev_state_ = nullptr;
  bool locked_ = false;
};

// Maximum bone palette size per skinned `.pgeo` instance (cutscene/crowd rigs up to 512 bones).
inline constexpr uint16_t kMaxSkinnedPgeoBones = 512u;

// Skins `sm` with the packed 32-byte bone palette (`PgeoBone32[bone_count]`) into a
// persistently-mapped ring-buffered dynamic `WorldVertex` buffer keyed by
// `(owner, instance_id, submesh_index)`. Skips CPU skinning + GPU write when the bone
// palette hash is unchanged since the last upload; holds the last valid pose briefly on
// transient missing bones and never returns a static T-pose mesh.
VkBuffer upload(const Showroom* owner, VmaAllocator allocator, uint64_t instance_id, uint32_t submesh_index,
                const world::AnimatedPgeoSubmesh& sm, const void* skin_bones, uint16_t bone_count, uint32_t frame_slot,
                float* out_bounds_radius = nullptr, float out_bounds_center[3] = nullptr);

// Diagnostic count of skinned submeshes skipped due to missing/invalid bone palettes (zero silent T-pose).
uint64_t skipped_unskinned_count() noexcept;

// Releases all dynamic buffers owned by `owner` (called during Showroom::cleanup_all()).
void shutdown(const Showroom* owner, VmaAllocator allocator);

}  // namespace showroom_skinned_pgeo
}  // namespace carview
