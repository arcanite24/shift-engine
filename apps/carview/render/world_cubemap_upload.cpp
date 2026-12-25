#include "render/world_cubemap_upload.h"

#include <vk_mem_alloc.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include "cars/bake.h"

namespace carview {
namespace {

VkFormat cubemap_vk_format(cars::bake::TextureFormat f, bool srgb) {
  switch (f) {
    case cars::bake::TextureFormat::kBc1:
      return srgb ? VK_FORMAT_BC1_RGBA_SRGB_BLOCK : VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    case cars::bake::TextureFormat::kBc2:
      return srgb ? VK_FORMAT_BC2_SRGB_BLOCK : VK_FORMAT_BC2_UNORM_BLOCK;
    case cars::bake::TextureFormat::kBc3:
      return srgb ? VK_FORMAT_BC3_SRGB_BLOCK : VK_FORMAT_BC3_UNORM_BLOCK;
    case cars::bake::TextureFormat::kBc4:
      return VK_FORMAT_BC4_UNORM_BLOCK;
    case cars::bake::TextureFormat::kBc5:
      return VK_FORMAT_BC5_UNORM_BLOCK;
    default:
      return srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
  }
}

VkComponentSwizzle cubemap_swizzle(uint8_t s) {
  switch (s) {
    case 0:
      return VK_COMPONENT_SWIZZLE_R;
    case 1:
      return VK_COMPONENT_SWIZZLE_G;
    case 2:
      return VK_COMPONENT_SWIZZLE_B;
    case 3:
      return VK_COMPONENT_SWIZZLE_A;
    case 4:
      return VK_COMPONENT_SWIZZLE_ZERO;
    case 5:
      return VK_COMPONENT_SWIZZLE_ONE;
    default:
      return VK_COMPONENT_SWIZZLE_IDENTITY;
  }
}

void destroy_cube_slot(VkDevice device, VmaAllocator allocator, WorldCubemapBank::CubeSlot& s) {
  if (s.view && device) vkDestroyImageView(device, s.view, nullptr);
  if (s.image && allocator) vmaDestroyImage(allocator, s.image, s.allocation);
  s = {};
}

bool create_cube_gpu_image(VkDevice device, VmaAllocator allocator, const WorldTextureData& t, uint32_t base_w,
                           uint32_t base_h, uint32_t levels, WorldCubemapBank::CubeSlot& out, std::string& error) {
  const VkFormat fmt = cubemap_vk_format(t.texture.format, t.srgb);
  VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  info.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
  info.imageType = VK_IMAGE_TYPE_2D;
  info.format = fmt;
  info.extent = {base_w, base_h, 1u};
  info.mipLevels = levels;
  info.arrayLayers = 6u;
  info.samples = VK_SAMPLE_COUNT_1_BIT;
  info.tiling = VK_IMAGE_TILING_OPTIMAL;
  info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  VmaAllocationCreateInfo alloc{};
  alloc.usage = VMA_MEMORY_USAGE_AUTO;
  VmaAllocationInfo ai{};
  if (vmaCreateImage(allocator, &info, &alloc, &out.image, &out.allocation, &ai) != VK_SUCCESS) {
    error = "vmaCreateImage world cubemap failed";
    return false;
  }
  out.bytes = ai.size;

  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = out.image;
  vi.viewType = VK_IMAGE_VIEW_TYPE_CUBE;
  vi.format = fmt;
  vi.components = {cubemap_swizzle(t.texture.swizzle[0]), cubemap_swizzle(t.texture.swizzle[1]),
                   cubemap_swizzle(t.texture.swizzle[2]), cubemap_swizzle(t.texture.swizzle[3])};
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, levels, 0u, 6u};
  if (vkCreateImageView(device, &vi, nullptr, &out.view) != VK_SUCCESS) {
    destroy_cube_slot(device, allocator, out);
    error = "vkCreateImageView world cubemap failed";
    return false;
  }
  return true;
}

void record_cube_copy_cmd(VkCommandBuffer cmd, VkBuffer staging_buf, VkImage image, uint32_t levels,
                          const std::vector<VkBufferImageCopy>& copies) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = image;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, levels, 0u, 6u};
  b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                       nullptr, 1, &b);
  vkCmdCopyBufferToImage(cmd, staging_buf, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(copies.size()),
                         copies.data());
  b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0,
                       nullptr, 1, &b);
}

struct StagedCubeCopy {
  VkBuffer staging_buf = VK_NULL_HANDLE;
  VmaAllocation staging_alloc = nullptr;
  WorldCubemapBank::CubeSlot slot{};
  uint32_t levels = 0u;
  std::vector<VkBufferImageCopy> copies;
};

bool stage_cube_copy(VkDevice device, VmaAllocator allocator, const WorldTextureData& t, StagedCubeCopy& out,
                     std::string& error) {
  uint32_t levels = 64u;
  for (size_t f = 0; f < 6u; ++f) {
    if (t.cube_faces[f].empty()) return false;
    levels = std::min<uint32_t>(levels, uint32_t(t.cube_faces[f].size()));
  }
  const uint32_t base_w = t.cube_faces[0][0].width;
  const uint32_t base_h = t.cube_faces[0][0].height;
  if (levels == 0u || base_w == 0u || base_h == 0u) return false;
  VkDeviceSize total_bytes = 0;
  for (size_t f = 0; f < 6u; ++f) {
    for (uint32_t m = 0; m < levels; ++m) {
      total_bytes = (total_bytes + 15u) & ~VkDeviceSize(15u);
      total_bytes += t.cube_faces[f][m].data.size();
    }
  }
  if (total_bytes == 0u) return false;
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = total_bytes;
  bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  VmaAllocationCreateInfo ba{};
  ba.usage = VMA_MEMORY_USAGE_AUTO;
  ba.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  VmaAllocationInfo bai{};
  if (vmaCreateBuffer(allocator, &bi, &ba, &out.staging_buf, &out.staging_alloc, &bai) != VK_SUCCESS ||
      !bai.pMappedData) {
    error = "world cubemap staging buffer";
    return false;
  }
  auto* dst = static_cast<uint8_t*>(bai.pMappedData);
  out.copies.reserve(size_t(levels) * 6u);
  VkDeviceSize cursor = 0;
  for (uint32_t f = 0; f < 6u; ++f) {
    for (uint32_t m = 0; m < levels; ++m) {
      cursor = (cursor + 15u) & ~VkDeviceSize(15u);
      const auto& lvl = t.cube_faces[f][m];
      std::memcpy(dst + cursor, lvl.data.data(), lvl.data.size());
      VkBufferImageCopy c{};
      c.bufferOffset = cursor;
      c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, f, 1u};
      c.imageExtent = {std::max(1u, lvl.width), std::max(1u, lvl.height), 1u};
      out.copies.push_back(c);
      cursor += lvl.data.size();
    }
  }
  vmaFlushAllocation(allocator, out.staging_alloc, 0, VK_WHOLE_SIZE);
  if (!create_cube_gpu_image(device, allocator, t, base_w, base_h, levels, out.slot, error)) {
    vmaDestroyBuffer(allocator, out.staging_buf, out.staging_alloc);
    out.staging_buf = VK_NULL_HANDLE;
    out.staging_alloc = nullptr;
    return false;
  }
  out.levels = levels;
  return true;
}

}  // namespace

void WorldCubemapBank::destroy(VkDevice device, VmaAllocator allocator) {
  for (uint32_t i = 1u; i < kMaxSlots; ++i) destroy_cube_slot(device, allocator, textures[i]);
  record_to_slot.clear();
  next_slot = 1u;
  descriptors_dirty = false;
}

uint32_t WorldCubemapBank::slot_for_record(uint32_t record) const {
  if (record == kNoWorldTexture) return 0u;
  if (const auto it = record_to_slot.find(record); it != record_to_slot.end()) return it->second;
  return 0u;
}

uint32_t WorldCubemapBank::upload_cubemap(
    VkDevice device, VmaAllocator allocator,
    const std::function<bool(const std::function<void(VkCommandBuffer)>&)>& submit_once, const WorldTextureData& t,
    std::string& error) {
  if (!t.is_cubemap || !device || !allocator) return 0u;
  if (const auto it = record_to_slot.find(t.record); it != record_to_slot.end()) return it->second;
  if (next_slot >= kMaxSlots) return 0u;
  StagedCubeCopy staged{};
  if (!stage_cube_copy(device, allocator, t, staged, error)) return 0u;
  const bool ok = submit_once([&](VkCommandBuffer cmd) {
    record_cube_copy_cmd(cmd, staged.staging_buf, staged.slot.image, staged.levels, staged.copies);
  });
  vmaDestroyBuffer(allocator, staged.staging_buf, staged.staging_alloc);
  if (!ok) {
    destroy_cube_slot(device, allocator, staged.slot);
    error = "world cubemap upload submit failed";
    return 0u;
  }
  const uint32_t slot = next_slot++;
  textures[slot] = staged.slot;
  record_to_slot[t.record] = slot;
  descriptors_dirty = true;
  return slot;
}

uint32_t WorldCubemapBank::record_cubemap_upload(VkDevice device, VmaAllocator allocator, VkCommandBuffer cmd,
                                                 const std::function<void(std::function<void()>)>& retire,
                                                 const WorldTextureData& t, std::string& error) {
  if (!t.is_cubemap || !device || !allocator || !cmd || !retire) return 0u;
  if (const auto it = record_to_slot.find(t.record); it != record_to_slot.end()) return it->second;
  if (next_slot >= kMaxSlots) return 0u;
  StagedCubeCopy staged{};
  if (!stage_cube_copy(device, allocator, t, staged, error)) return 0u;
  record_cube_copy_cmd(cmd, staged.staging_buf, staged.slot.image, staged.levels, staged.copies);
  const VkBuffer sb = staged.staging_buf;
  const VmaAllocation sa = staged.staging_alloc;
  retire([allocator, sb, sa]() { vmaDestroyBuffer(allocator, sb, sa); });
  const uint32_t slot = next_slot++;
  textures[slot] = staged.slot;
  record_to_slot[t.record] = slot;
  descriptors_dirty = true;
  return slot;
}

void WorldCubemapBank::fill_image_infos(VkSampler sampler, VkImageView fallback_cube,
                                        std::array<VkDescriptorImageInfo, kMaxSlots>& out) const {
  for (uint32_t i = 0; i < kMaxSlots; ++i) {
    const VkImageView v = (i > 0u && textures[i].view) ? textures[i].view : fallback_cube;
    out[i] = {sampler, v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  }
}

}  // namespace carview
