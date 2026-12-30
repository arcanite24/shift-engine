// FH2 Xbox One (Durango ForzaTech) Dual-Band 15-Tap Hue-Capped Separable Bloom Compute Pass.
// Implements blob_189 (quarter-res luminance hot extract + single exposure), blob_037 (temporal
// persistence), blob_194 (SmallCap=1.0 + 15-tap separable Gaussian), blob_198/195/200 (LargeCutoff=4.0,
// LargeCap=4.0, LargeBlurSpread=0.7 pyramid), and blob_043 (SmallScale=0.6 + LargeScale=1.7 combine).
#pragma once

#include <vk_mem_alloc.h>
#include <volk.h>

#include <cstdint>

namespace carview {
class Renderer;

namespace detail {

struct Xb1BloomParams {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  VkPipelineCache pipe_cache = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  VkImageView hdr_view = VK_NULL_HANDLE;
  VkImageView lum_adapt_view = VK_NULL_HANDLE;
  VkImage dst_bloom_image = VK_NULL_HANDLE;
  uint32_t dst_bloom_w = 0u;
  uint32_t dst_bloom_h = 0u;
  uint32_t render_w = 0u;
  uint32_t render_h = 0u;
  uint32_t frame_slot = 0u;
  float uv_scale = 1.0f;
  float exposure = 0.0f;
  bool auto_exposure = true;
  float exp_keys[4] = {0.0f, 18.0f, 85.0f, 160.0f};
  float exp_ev[4] = {3.0f, 1.9f, 1.0f, 0.6f};
  float small_cutoff = 0.9f;
  float small_cap = 1.0f;
  float small_scale = 0.6f;
  float large_cutoff = 4.0f;
  float large_cap = 4.0f;
  float large_spread = 0.7f;
  float large_scale = 1.7f;
  float persist_decay = 0.0f;
  float persist_sub = 0.002f;
  bool fm3_srgb_in = false;
};

// Executes the full 4-stage XB1 dual-band bloom pipeline and blits the combined output
// into dst_bloom_image (leaving dst_bloom_image in SHADER_READ_ONLY_OPTIMAL).
bool record_xb1_dual_band_bloom(const Renderer* owner, VkCommandBuffer cmd, const Xb1BloomParams& p);

// Convenience wrapper for Renderer::record_post (keeps renderer_post.cpp at +0 LOC).
bool record_xb1_bloom_if_active(const Renderer* owner, VkCommandBuffer cmd, VkDevice dev, VmaAllocator alloc,
                                VkPipelineCache cache, VkSampler smp, VkImageView hdr_v, VkImageView lum_v,
                                VkImage dst_img, uint32_t dst_w, uint32_t dst_h, uint32_t rw, uint32_t rh,
                                uint32_t slot, float uv_sc, bool auto_exp, float exposure, const float keys[4],
                                const float ev[4], float persist_decay, bool fm3_srgb_in = false);

void destroy_xb1_bloom(const Renderer* owner);

}  // namespace detail
}  // namespace carview
