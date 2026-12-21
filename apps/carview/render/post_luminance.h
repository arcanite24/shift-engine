#pragma once

#include <vk_mem_alloc.h>
#include <volk.h>

#include <cstdint>

namespace carview {
class Renderer;

namespace detail {

struct PostLumParams {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  VkPipelineCache pipe_cache = VK_NULL_HANDLE;
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout pipe_layout = VK_NULL_HANDLE;
  VkPipeline lum16_pipe = VK_NULL_HANDLE;
  VkDescriptorSet hdr_set = VK_NULL_HANDLE;
  VkImage lum16_image = VK_NULL_HANDLE;
  VkImageView lum16_view = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  VkSampler depth_sampler = VK_NULL_HANDLE;
  VkImageView fallback_view = VK_NULL_HANDLE;
  VkImageView depth_view = VK_NULL_HANDLE;
  VkImageView lut_view = VK_NULL_HANDLE;
  VkImageView adapt1_view = VK_NULL_HANDLE;
  VkBuffer opt_buf = VK_NULL_HANDLE;
  VkDeviceSize opt_stride = 0;
  uint32_t opt_dyn_off = 0;
};

// Records retail 3-pass full-coverage luminance downsample:
//   HDR -> stage1 (480x270 desktop / 320x192 mobile, 4x4 linear RGB box -> sqrt)
//       -> lum64  (64x32, 4x4 squared-to-linear RGB box -> sqrt)
//       -> lum_16 (16x16, 4x2 sqrt-horiz -> linear-vert + vertical smoothstep -> Rec.709 lum).
// Returns false on allocation failure so caller can fall back to the legacy single-pass path.
bool record_full_coverage_lum16(const Renderer* owner, VkCommandBuffer cmd, const PostLumParams& p, float push32[32]);

void destroy_post_luminance(const Renderer* owner);

}  // namespace detail
}  // namespace carview
