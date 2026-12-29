// Side-table Vulkan pass for FH2 Xbox One Tonemap-Aware HDR MSAA Resolve.
// Keeps Renderer / renderer.h at zero LOC growth while resolving msaa_color_ -> hdr_ perceptually.
#pragma once

#include <volk.h>

#include <cstdint>

namespace carview {
class Renderer;

namespace detail {

struct TonemapMsaaParams {
  VkDevice device = VK_NULL_HANDLE;
  VkPipelineCache pipe_cache = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  VkFormat out_format = VK_FORMAT_R16G16B16A16_SFLOAT;
  VkImage msaa_image = VK_NULL_HANDLE;
  VkImageView msaa_view = VK_NULL_HANDLE;
  VkImage dst_image = VK_NULL_HANDLE;
  VkImageView dst_view = VK_NULL_HANDLE;
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t sample_count = 4;
  float hable[6] = {0.22f, 0.30f, 0.10f, 0.20f, 0.01f, 0.30f};
  float white = 11.0f;
  float exposure = 1.0f;
};

// Transitions msaa_image (COLOR_ATTACHMENT_OPTIMAL -> SHADER_READ_ONLY_OPTIMAL), runs
// msaa_tonemap_resolve.frag into dst_view (leaving dst_image in COLOR_ATTACHMENT_OPTIMAL).
bool record_tonemap_msaa_resolve(const Renderer* owner, VkCommandBuffer cmd, const TonemapMsaaParams& p);

inline TonemapMsaaParams make_tonemap_msaa_params(VkDevice dev, VkPipelineCache cache, VkSampler smp, VkFormat fmt,
                                                  VkImage msaa_img, VkImageView msaa_v, VkImage dst_img,
                                                  VkImageView dst_v, uint32_t w, uint32_t h, uint32_t samples,
                                                  const float hable[6], float white) {
  TonemapMsaaParams p{dev, cache, smp, fmt, msaa_img, msaa_v, dst_img, dst_v, w, h, samples, {}, white, 1.0f};
  for (int i = 0; i < 6; ++i) p.hable[i] = hable[i];
  return p;
}

void destroy_tonemap_msaa(const Renderer* owner);

}  // namespace detail
}  // namespace carview
