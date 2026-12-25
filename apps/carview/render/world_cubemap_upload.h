#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>

#include "render/world_material_ssbo.h"
#include "showroom.h"

namespace carview {

// Manages up to 3 resident 6-face CAFF world cubemaps (slots 1..3; slot 0 is the dynamic environment fallback).
struct WorldCubemapBank {
  struct CubeSlot {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    VkImageView view = VK_NULL_HANDLE;
    VkDeviceSize bytes = 0;
  };
  static constexpr uint32_t kMaxSlots = WorldMaterialTable::kMaxWorldCubemaps;
  std::array<CubeSlot, kMaxSlots> textures{};
  std::unordered_map<uint32_t, uint32_t> record_to_slot;
  uint32_t next_slot = 1u;
  bool descriptors_dirty = false;

  void destroy(VkDevice device, VmaAllocator allocator);
  uint32_t slot_for_record(uint32_t record) const;
  uint32_t upload_cubemap(VkDevice device, VmaAllocator allocator,
                          const std::function<bool(const std::function<void(VkCommandBuffer)>&)>& submit_once,
                          const WorldTextureData& t, std::string& error);
  uint32_t record_cubemap_upload(VkDevice device, VmaAllocator allocator, VkCommandBuffer cmd,
                                 const std::function<void(std::function<void()>)>& retire, const WorldTextureData& t,
                                 std::string& error);
  void fill_image_infos(VkSampler sampler, VkImageView fallback_cube,
                        std::array<VkDescriptorImageInfo, kMaxSlots>& out) const;
};

}  // namespace carview
