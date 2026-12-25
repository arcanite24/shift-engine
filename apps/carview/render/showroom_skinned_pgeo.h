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

// Skins `sm` with the packed 32-byte bone palette (`PgeoBone32[bone_count]`) into a
// persistently-mapped triple-buffered dynamic `WorldVertex` buffer keyed by `(owner, mesh_key)`.
// Skips CPU skinning + GPU write when the bone palette hash is unchanged since the last upload.
// Returns the active `VkBuffer` handle directly (or `VK_NULL_HANDLE` on failure) and populates
// tight object-space bounding sphere (`out_bounds_center[3]`, `out_bounds_radius`).
VkBuffer upload(const Showroom* owner, VmaAllocator allocator, const void* mesh_key,
                const world::AnimatedPgeoSubmesh& sm, const void* skin_bones, uint16_t bone_count, uint32_t frame_slot,
                float* out_bounds_radius = nullptr, float out_bounds_center[3] = nullptr);

// Releases all dynamic buffers owned by `owner` (called during Showroom::cleanup_all()).
void shutdown(const Showroom* owner, VmaAllocator allocator);

}  // namespace showroom_skinned_pgeo
}  // namespace carview
