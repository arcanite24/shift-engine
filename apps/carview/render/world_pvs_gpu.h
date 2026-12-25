#pragma once

#include <vk_mem_alloc.h>
#include <volk.h>

#include <cstdint>
#include <vector>

#include "world/hex_pvs_active_zone.h"

namespace carview {

// std430 SSBO entry bound at set=0, binding=5 of world_cull.comp (64 bytes).
// Index 0 is always the neutral disabled entry (flags == 0).
struct DrawPvsLodGpu {
  float center_d0sq[4]{0.0f, 0.0f, 0.0f, 0.0f};     // xyz OBB center in scenery frame, w d0^2
  float axis0_d1sq[4]{1.0f, 0.0f, 0.0f, 0.0f};      // xyz axis 0 in scenery frame, w d1^2
  float axis1_d2sq[4]{0.0f, 1.0f, 0.0f, 0.0f};      // xyz axis 1 in scenery frame, w d2^2
  float half_ext_flags[4]{0.0f, 0.0f, 0.0f, 0.0f};  // xyz half-extents, w uint bits of pvs_flags
};
static_assert(sizeof(DrawPvsLodGpu) == 64);

DrawPvsLodGpu pack_draw_pvs_lod(const world::PvsLodSpec& spec, double origin_x, double origin_z);

// Per-generation mapped SSBO ring storing per-draw 4-tier OBB PVS-LOD records for world_cull.comp.
// Retired buffers are retained until the GPU completes the frame that referenced them.
class WorldPvsLodGpuBuffer {
 public:
  WorldPvsLodGpuBuffer() = default;
  ~WorldPvsLodGpuBuffer() = default;

  void destroy(VmaAllocator allocator);
  bool upload(VmaAllocator allocator, const std::vector<DrawPvsLodGpu>& lods, uint64_t frames_submitted = 0u,
              uint64_t frames_completed = 0u);
  VkBuffer buffer() const { return active_ >= 0 ? slots_[size_t(active_)].buffer : VK_NULL_HANDLE; }
  uint64_t buffer_generation() const { return buffer_gen_; }
  uint32_t count() const { return count_; }

 private:
  struct Slot {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    void* mapped = nullptr;
    VkDeviceSize capacity = 0;
    uint64_t retired_after_frame = 0;
  };

  std::vector<Slot> slots_;
  int active_ = -1;
  uint32_t count_ = 0;
  uint64_t buffer_gen_ = 0;
};

}  // namespace carview
