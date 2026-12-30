// FH2 Xbox One (Durango ForzaTech) Precomputed Physical Atmosphere Integral (blob_264/265/119),
// 4-Layer Dynamic Clouds (blob_120/155), and Depth-Faded Anti-Solar Rainbow Pass (blob_290/221).
// Side-table keyed by owner pointer so Showroom / Renderer headers stay at +0 LOC growth.
#pragma once

#include <vk_mem_alloc.h>
#include <volk.h>

#include <cstdint>

namespace carview {
class Renderer;

namespace detail {

struct Xb1TodAtmoSample {
  float sun_intensity = 30.0f;
  float rayleigh_scatter = 0.18f;
  float rayleigh_rgb[3] = {1.25f, 2.61f, 5.00f};
  float rayleigh_extinction = 1.30f;
  float mie_scatter = 0.01f;
  float mie_phase = 0.99f;
  float mie_extinction = 0.0f;
  float cubemap_global_scale = 1.1f;
  float sky_fog_density = 9.83f;
  float sky_fog_near_dist = 9.23f;
  float cloud_storm_darken = 1.0f;
};

// Evaluates verified Spire 1.0.0.6 TimeOfDay.fxb Atmosphere & SkyFog curves across [0..24h]
// and weather state (storm_weight in [0..1], overcast_weight in [0..1]).
Xb1TodAtmoSample eval_xb1_tod_atmosphere(float tod_hours, float storm_weight, float overcast_weight);

struct Xb1SkyUbo {
  float rayleigh_mie_k[4]{};
  float airglow_bot[4]{};
  float airglow_top[4]{};
  float moon_dir[4]{};
  float moon_glow[4]{};
  float moon_mie[4]{};
  float cube_tweak[4]{};
  float cube_scale_fog[4]{};
  float sky_fog_col[4]{};
  float cloud_layer_w[4]{};
  float cloud_speeds[4]{};
  float cloud_bot2_col[4]{};
  float cloud_bot2_p[4]{};
};
static_assert(sizeof(Xb1SkyUbo) == 13u * 16u);

struct Xb1SkyIntegralParams {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  VkPipelineCache pipe_cache = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  bool active = false;
  bool is_moon = false;
  float tod_hours = 12.0f;
  float real_time_sec = 0.0f;
  float sun_dir[3] = {0.0f, 0.707f, 0.707f};
  float moon_dir[3] = {0.0f, 0.5f, -0.866f};
  float fog_color[3] = {0.55f, 0.65f, 0.78f};
  float storm_weight = 0.0f;
  float overcast_weight = 0.0f;
  float blend_factor = 0.25f;
  bool force_reset = false;
};

struct Xb1RainbowFrameState {
  bool active = false;
  float cam_fwd[3] = {0.0f, 0.0f, 1.0f};
  float cam_right[3] = {1.0f, 0.0f, 0.0f};
  float cam_up[3] = {0.0f, 1.0f, 0.0f};
  float sun_dir[3] = {0.0f, 0.5f, 0.866f};
  float intensity = 0.0f;
  float rainbow_depth_m = 650.0f;
  float depth_fade_rcp = 0.008f;
};

struct Xb1RainbowPassParams {
  VkDevice device = VK_NULL_HANDLE;
  VkPipelineCache pipe_cache = VK_NULL_HANDLE;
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
  Xb1RainbowFrameState state{};
};

// Allocates per-owner 128x32 RGBA16F precomputed sky integral LUT & Xb1SkyUbo for sky.frag bindings 12/13.
bool ensure_xb1_sky_resources(const void* owner, VkDevice dev, VmaAllocator alloc, VkPipelineCache cache, VkSampler smp,
                              VkImageView& out_lut_view, VkBuffer& out_ubo_buf, VkDeviceSize& out_ubo_size);

// Updates Xb1SkyUbo from TimeOfDay.fxb curves and dispatches xb1_sky_integral.comp (or initializes LUT layout if off).
bool record_xb1_sky_integral(const void* owner, VkCommandBuffer cmd, const Xb1SkyIntegralParams& p);

// Stores per-Renderer rainbow state for the current frame (called from Showroom::record_sky_before).
void set_xb1_rainbow_state(const Renderer* r, const Xb1RainbowFrameState& st);

// Executes standalone depth-faded anti-solar rainbow pass additively onto dst_color_view (COLOR_ATTACHMENT_OPTIMAL).
bool record_xb1_rainbow_pass(const void* owner, VkCommandBuffer cmd, const Xb1RainbowPassParams& p);

// Renderer::record_scene convenience hook (no-op unless Next-Gen atmosphere >= kFull & rainbow active).
bool record_xb1_rainbow(const Renderer* r, VkCommandBuffer cmd, VkDevice dev, VkPipelineCache cache,
                        VkSampler depth_smp, VkFormat hdr_fmt, VkImage hdr_img, VkImageView hdr_view,
                        VkImageView depth_view, uint32_t w, uint32_t h, uint32_t slot, bool reverse_z,
                        float near_plane);

void destroy_xb1_sky(const void* owner);

}  // namespace detail
}  // namespace carview
