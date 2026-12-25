#pragma once

#include <vk_mem_alloc.h>
#include <volk.h>

#include <algorithm>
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

inline void compute_bloom_pyramid_weights(const float bloom_weights[5], uint32_t active_levels, bool retail_profile,
                                          float mip_w[6], float& out_scale, float& out_tent_radius) {
  float w_sum = 0.0f;
  for (uint32_t k = 0; k < 4u; ++k) {
    mip_w[k] = std::max(bloom_weights[k], 0.0f);
    w_sum += mip_w[k];
  }
  const float w4 = std::max(bloom_weights[4], 0.0f);
  mip_w[4] = w4 * 0.65f;
  mip_w[5] = w4 * 0.35f;
  w_sum += w4;
  out_scale = retail_profile ? (active_levels == 4u ? 0.25f : 0.2f)
                             : ((w_sum > 1e-4f) ? (1.0f / w_sum) : (1.0f / float(active_levels)));
  out_tent_radius = retail_profile ? 1.0f : 1.15f;
}

}  // namespace detail
}  // namespace carview
