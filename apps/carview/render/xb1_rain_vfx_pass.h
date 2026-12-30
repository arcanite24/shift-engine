// FH2 Xbox One GPU Rain Particle Simulation + Quarter-Res Bilateral Upsample (blob_208/222/276/277)
// and unified post-scene hook (Rainbow + GPU Rain + Pre-Forward SSR Previous-Frame Capture).
#pragma once

#include <vk_mem_alloc.h>
#include <volk.h>

#include <cstdint>

namespace carview {
class Renderer;

namespace detail {

struct Xb1RainFrameState {
  bool active = false;
  bool cockpit_camera = false;
  float view_proj[16]{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
  float eye_pos[3] = {0.0f, 1.5f, 0.0f};
  float sun_dir[3] = {0.0f, 0.707f, 0.707f};
  float light_rgb[3] = {0.75f, 0.80f, 0.88f};
  float wind_xz[2] = {1.6f, 0.9f};
  float eff_rain = 0.0f;
  float emission_rate = 0.0f;
  float time_sec = 0.0f;
};

struct Xb1RainPassParams {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  VkPipelineCache pipe_cache = VK_NULL_HANDLE;
  VkSampler linear_sampler = VK_NULL_HANDLE;
  VkSampler depth_sampler = VK_NULL_HANDLE;
  VkFormat out_format = VK_FORMAT_R16G16B16A16_SFLOAT;
  VkImage dst_color_image = VK_NULL_HANDLE;
  VkImageView dst_color_view = VK_NULL_HANDLE;
  VkImageView depth_view = VK_NULL_HANDLE;
  uint32_t width = 0u;
  uint32_t height = 0u;
  uint32_t frame_slot = 0u;
  bool reverse_z = true;
  float near_plane = 0.25f;
  Xb1RainFrameState state{};
};

void set_xb1_rain_state(const Renderer* r, const Xb1RainFrameState& st);

// Executes GPU rain compute simulation (2048 streaks), quarter-res depth-occluded rendering,
// and depth-aware bilateral upsample onto dst_color_view (COLOR_ATTACHMENT_OPTIMAL).
bool record_xb1_rain_pass(const void* owner, VkCommandBuffer cmd, const Xb1RainPassParams& p);

// Unified Renderer::record_scene post-scene hook (shrinks renderer_frame.cpp):
// runs XB1 Rainbow + XB1 GPU Rain while hdr_img is COLOR_ATTACHMENT_OPTIMAL, transitions hdr_img
// to SHADER_READ_ONLY_OPTIMAL, and snapshots HDR + depth for next frame's Pre-Forward SSR.
void finish_xb1_hdr_scene(const Renderer* r, VkCommandBuffer cmd, VkDevice dev, VmaAllocator alloc,
                          VkPipelineCache cache, VkSampler lin_smp, VkSampler dep_smp, VkFormat hdr_fmt,
                          VkImage hdr_img, VkImageView hdr_view, VkImageView depth_view, uint32_t w, uint32_t h,
                          uint32_t slot, bool reverse_z, float near_plane, bool depth_ready);

void destroy_xb1_rain(const void* owner);

}  // namespace detail
}  // namespace carview
