// Native-aspect Vulkan particle texture pool and per-(primary, gradient) descriptor batcher.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <volk.h>

struct VmaAllocator_T;
struct VmaAllocation_T;
using VmaAllocator = VmaAllocator_T*;
using VmaAllocation = VmaAllocation_T*;

namespace world {
class ParticleLibrary;
}  // namespace world

namespace carview {

struct ParticleDrawRun {
  uint32_t first_instance = 0u;
  uint32_t instance_count = 0u;
  uint16_t prim_slot = 0u;
  uint16_t grad_slot = 0u;
};

class ParticleGpuPool {
 public:
  using ImmediateFn = std::function<bool(std::function<void(VkCommandBuffer)>)>;

  bool init(VkDevice device, VmaAllocator allocator, const ImmediateFn& immediate_fn, const world::ParticleLibrary* lib,
            VkImageView fallback_depth_view, VkSampler tex_sampler, VkSampler depth_sampler,
            VkDescriptorSetLayout set_layout, std::string& error);
  void destroy(VkDevice device, VmaAllocator allocator);

  void sync_depth_view(VkDevice device, VkImageView depth_view, uint32_t target_gen);
  void invalidate_depth() { bound_depth_ = VK_NULL_HANDLE; }
  bool has_scene_depth() const { return bound_depth_ != VK_NULL_HANDLE; }
  bool ready() const { return pool_ != VK_NULL_HANDLE && !textures_.empty(); }

  uint16_t resolve_slot(const std::string& tex_name) const;
  std::pair<uint32_t, uint32_t> texture_dims(uint16_t slot) const;

  void clear_runs();
  void append_run(bool additive, bool mirror, uint32_t first_instance, uint32_t count, uint16_t prim_slot,
                  uint16_t grad_slot);

  void record_runs(VkDevice device, VkCommandBuffer cmd, VkPipeline pipe, VkPipelineLayout layout,
                   VkDescriptorSet frame_set, VkBuffer vb, VkDeviceSize vb_offset, const void* push_data,
                   uint32_t push_bytes, bool additive, bool mirror);

 private:
  struct NativeTexEntry {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    uint32_t width = 1u;
    uint32_t height = 1u;
  };

  bool upload_rgba_mips(VkDevice device, VmaAllocator allocator, const ImmediateFn& immediate_fn, const uint8_t* pixels,
                        uint32_t w, uint32_t h, uint32_t mips, bool srgb, NativeTexEntry& dst, const char* label,
                        std::string& error);
  VkDescriptorSet get_or_create_set(VkDevice device, uint16_t prim_slot, uint16_t grad_slot);

  std::vector<NativeTexEntry> textures_;
  std::unordered_map<std::string, uint16_t> name_to_slot_;
  NativeTexEntry white_grad_{};
  VkSampler tex_sampler_ = VK_NULL_HANDLE;
  VkSampler grad_sampler_ = VK_NULL_HANDLE;
  VkSampler depth_sampler_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
  VkDescriptorPool pool_ = VK_NULL_HANDLE;
  VkImageView fallback_depth_ = VK_NULL_HANDLE;
  VkImageView bound_depth_ = VK_NULL_HANDLE;
  uint32_t bound_target_gen_ = 0u;
  std::unordered_map<uint32_t, VkDescriptorSet> pair_sets_;
  std::vector<ParticleDrawRun> main_alpha_runs_;
  std::vector<ParticleDrawRun> main_add_runs_;
  std::vector<ParticleDrawRun> mirror_alpha_runs_;
  std::vector<ParticleDrawRun> mirror_add_runs_;
};

}  // namespace carview
