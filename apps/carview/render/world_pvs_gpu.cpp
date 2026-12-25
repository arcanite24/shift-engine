#include "render/world_pvs_gpu.h"

#include <algorithm>
#include <cstring>

namespace carview {

DrawPvsLodGpu pack_draw_pvs_lod(const world::PvsLodSpec& spec, double origin_x, double origin_z) {
  DrawPvsLodGpu out{};
  out.center_d0sq[0] = float(double(spec.obb_center_game[0]) - origin_x);
  out.center_d0sq[1] = spec.obb_center_game[1];
  out.center_d0sq[2] = float(double(spec.obb_center_game[2]) - origin_z);
  out.center_d0sq[3] = spec.d0_sq;
  out.axis0_d1sq[0] = spec.obb_axis0_game[0];
  out.axis0_d1sq[1] = spec.obb_axis0_game[1];
  out.axis0_d1sq[2] = spec.obb_axis0_game[2];
  out.axis0_d1sq[3] = spec.d1_sq;
  out.axis1_d2sq[0] = spec.obb_axis1_game[0];
  out.axis1_d2sq[1] = spec.obb_axis1_game[1];
  out.axis1_d2sq[2] = spec.obb_axis1_game[2];
  out.axis1_d2sq[3] = spec.d2_sq;
  out.half_ext_flags[0] = spec.obb_half_ext[0];
  out.half_ext_flags[1] = spec.obb_half_ext[1];
  out.half_ext_flags[2] = spec.obb_half_ext[2];
  std::memcpy(&out.half_ext_flags[3], &spec.pvs_flags, sizeof(uint32_t));
  return out;
}

void WorldPvsLodGpuBuffer::destroy(VmaAllocator allocator) {
  for (auto& sl : slots_) {
    if (sl.buffer && allocator) vmaDestroyBuffer(allocator, sl.buffer, sl.allocation);
  }
  slots_.clear();
  active_ = -1;
  count_ = 0;
  ++buffer_gen_;
}

bool WorldPvsLodGpuBuffer::upload(VmaAllocator allocator, const std::vector<DrawPvsLodGpu>& lods,
                                  uint64_t frames_submitted, uint64_t frames_completed) {
  if (!allocator) return false;
  DrawPvsLodGpu empty{};
  const DrawPvsLodGpu* src = lods.empty() ? &empty : lods.data();
  const uint32_t n = lods.empty() ? 1u : uint32_t(lods.size());
  const VkDeviceSize bytes = VkDeviceSize(n) * sizeof(DrawPvsLodGpu);

  int chosen = -1;
  for (size_t i = 0; i < slots_.size(); ++i) {
    if (int(i) == active_) continue;
    if (slots_[i].retired_after_frame <= frames_completed) {
      chosen = int(i);
      break;
    }
  }
  if (chosen < 0) {
    chosen = int(slots_.size());
    slots_.push_back(Slot{});
  }
  Slot& dst = slots_[size_t(chosen)];
  const bool switched = (active_ != chosen);
  bool reallocated = false;
  if (bytes > dst.capacity || !dst.buffer) {
    if (dst.buffer) {
      vmaDestroyBuffer(allocator, dst.buffer, dst.allocation);
      dst = Slot{};
    }
    const VkDeviceSize alloc_bytes = std::max<VkDeviceSize>(bytes, 65536u);
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = alloc_bytes;
    bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO;
    ai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    if (vmaCreateBuffer(allocator, &bi, &ai, &dst.buffer, &dst.allocation, &info) != VK_SUCCESS || !info.pMappedData) {
      return false;
    }
    dst.mapped = info.pMappedData;
    dst.capacity = alloc_bytes;
    reallocated = true;
  }
  std::memcpy(dst.mapped, src, size_t(bytes));
  vmaFlushAllocation(allocator, dst.allocation, 0, bytes);
  dst.retired_after_frame = 0;
  if (active_ >= 0 && active_ != chosen) {
    slots_[size_t(active_)].retired_after_frame = frames_submitted + 1u;
  }
  active_ = chosen;
  count_ = n;
  if (switched || reallocated) ++buffer_gen_;
  // Prune excess completed slots beyond the active + 4 retained ring entries.
  constexpr size_t kMaxRetainedSlots = 5u;
  for (size_t i = slots_.size(); i > 0 && slots_.size() > kMaxRetainedSlots; --i) {
    const size_t idx = i - 1u;
    if (int(idx) == active_ || slots_[idx].retired_after_frame > frames_completed) continue;
    if (slots_[idx].buffer) vmaDestroyBuffer(allocator, slots_[idx].buffer, slots_[idx].allocation);
    slots_.erase(slots_.begin() + ptrdiff_t(idx));
    if (active_ > int(idx)) --active_;
  }
  return true;
}

}  // namespace carview
