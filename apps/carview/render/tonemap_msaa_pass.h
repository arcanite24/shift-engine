// Side-table Vulkan pass for FH2 Xbox One Tonemap-Aware HDR MSAA Resolve (blob_022).
// Uses per-frame-in-flight VkDescriptorSets and live lum_adapt exposure with zero monolith growth.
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
  VkImageView lum_adapt_view = VK_NULL_HANDLE;
  uint32_t width = 0u;
  uint32_t height = 0u;
  uint32_t sample_count = 4u;
  uint32_t frame_slot = 0u;
  bool auto_exposure = false;
  bool force_full_path = false;
  float hable[6] = {0.301f, 0.10f, 0.20f, 0.20f, 0.001f, 0.30f};
  float white = 11.0f;
  float exposure = 1.0f;
  float exp_keys[4] = {0.0f, 18.0f, 85.0f, 160.0f};
  float exp_ev[4] = {3.0f, 1.9f, 1.0f, 0.6f};
};

// Transitions msaa_image (COLOR_ATTACHMENT_OPTIMAL -> SHADER_READ_ONLY_OPTIMAL), runs
// msaa_tonemap_resolve.frag into dst_view (leaving dst_image in COLOR_ATTACHMENT_OPTIMAL).
bool record_tonemap_msaa_resolve(const Renderer* owner, VkCommandBuffer cmd, const TonemapMsaaParams& p);

// Helper constructing TonemapMsaaParams with live Main/Cockpit XB1 exposure curves.
TonemapMsaaParams make_tonemap_msaa_params(const Renderer* owner, VkDevice dev, VkPipelineCache cache, VkSampler smp,
                                           VkFormat fmt, VkImage msaa_img, VkImageView msaa_v, VkImage dst_img,
                                           VkImageView dst_v, VkImageView lum_v, uint32_t w, uint32_t h,
                                           uint32_t samples, uint32_t slot, bool auto_exp, bool xb1_full_curves,
                                           const float hable[6], float white, float exposure, const float exp_keys[4],
                                           const float exp_ev[4]);

void destroy_tonemap_msaa(const Renderer* owner);

}  // namespace detail
}  // namespace carview
