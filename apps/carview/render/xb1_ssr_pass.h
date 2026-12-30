// FH2 Xbox One (Durango ForzaTech) True Pre-Forward 3-Stage SSR Pass (blob_205 equivalent).
// Captures previous-frame HDR + D32 depth, marches 3 coarse-to-fine depth-tolerance stages into a
// mipmapped RGBA16F prefiltered reflection buffer, and binds it to Forward+ road shaders (binding 15).
#pragma once

#include <vk_mem_alloc.h>
#include <volk.h>

#include <cstdint>

namespace carview {
class Renderer;

namespace detail {

struct Xb1SsrFrameConfig {
  bool active = false;
  float proj_inv_x = 1.0f;
  float proj_inv_y = 0.5625f;
  float near_plane = 0.25f;
  bool reverse_z = true;
  float rt_refl_mag = 0.0f;
  float max_dist = 120.0f;
  float up_view[3] = {0.0f, 1.0f, 0.0f};
};

struct Xb1SsrPrepassParams {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  VkPipelineCache pipe_cache = VK_NULL_HANDLE;
  VkSampler linear_sampler = VK_NULL_HANDLE;
  VkSampler depth_sampler = VK_NULL_HANDLE;
  uint32_t width = 0u;
  uint32_t height = 0u;
  uint32_t frame_slot = 0u;
  Xb1SsrFrameConfig cfg{};
  VkImageView override_hdr_view = VK_NULL_HANDLE;
  VkImageView override_depth_view = VK_NULL_HANDLE;
  VkImage* out_ssr_image = nullptr;
  uint32_t* out_width = nullptr;
  uint32_t* out_height = nullptr;
};

struct Xb1SsrCaptureParams {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  VkPipelineCache pipe_cache = VK_NULL_HANDLE;
  VkSampler linear_sampler = VK_NULL_HANDLE;
  VkSampler depth_sampler = VK_NULL_HANDLE;
  VkImageView src_hdr_view = VK_NULL_HANDLE;
  VkImageView src_depth_view = VK_NULL_HANDLE;
  uint32_t width = 0u;
  uint32_t height = 0u;
  uint32_t frame_slot = 0u;
};

// Queries current active SSR view for a Renderer owner (returns VK_NULL_HANDLE if not yet created).
VkImageView query_xb1_ssr_view(const void* owner);
// Queries previous-frame resolved scene depth (R32F in SHADER_READ_ONLY_OPTIMAL) for Next-Gen water absorption LUT.
VkImageView query_xb1_scene_depth_view(const void* owner);

// Stores per-Renderer SSR configuration for the current frame (called from Showroom::record_sky_before).
void set_xb1_ssr_config(const Renderer* r, const Xb1SsrFrameConfig& cfg);

// Runs Pre-Forward 3-stage SSR compute pass + mip chain generation against previous-frame HDR + depth.
// Returns true if the SSR target was updated/ready for Forward+ sampling.
bool record_xb1_ssr_prepass(const void* owner, VkCommandBuffer cmd, const Xb1SsrPrepassParams& p);

// Snapshots current-frame resolved HDR + depth (in SHADER_READ_ONLY_OPTIMAL / DEPTH_STENCIL_READ_ONLY_OPTIMAL)
// into previous-frame half-res buffers for next frame's Pre-Forward SSR pass.
bool record_xb1_ssr_capture_prev(const void* owner, VkCommandBuffer cmd, const Xb1SsrCaptureParams& p);

void destroy_xb1_ssr(const void* owner);

}  // namespace detail
}  // namespace carview
