// FH2 Xbox One (Durango ForzaTech) 8-LUT 3D Colour-Grading Compute Pass (blob_188)
// and explicit Main vs Cockpit adaptive exposure / Hable curve state (dynamicpost/Presets.xml).
// Side-table keyed by const Renderer* so Renderer / renderer.h remain at zero LOC growth.
#pragma once

#include <vk_mem_alloc.h>
#include <volk.h>

#include <array>
#include <cstdint>
#include <vector>

namespace carview {
class Renderer;

namespace detail {

struct Xb1ExposureProfile {
  float hable[6]{};
  float white = 11.0f;
  float exposure = 0.0f;
  float exp_keys[4]{};
  float exp_ev[4]{};
};

// Verified Spire 1.0.0.6 dynamicpost/Presets.xml Main vs Cockpit curves.
Xb1ExposureProfile xb1_exposure_profile(bool is_cockpit, bool is_night = false);

// Explicit per-Renderer camera & weather owner state (replaces broken exp_keys[2] heuristic
// and process-global g_latest_dry_wet_blend atomic).
void set_cockpit_camera_active(const Renderer* owner, bool active);
bool is_cockpit_camera_active(const Renderer* owner);
void set_xb1_weather_owner(const Renderer* owner, const void* showroom_key);
float query_xb1_weather_blend(const Renderer* owner);

// Optionally supplies 8 custom 16x16x16 RGBA8 LUTs (16,384 bytes each) in verified SRV order:
//   0: ZoneAWeatherA, 1: ZoneAWeatherB, 2: ZoneBWeatherA, 3: ZoneBWeatherB,
//   4: ZoneAWeatherANight, 5: ZoneAWeatherBNight, 6: ZoneBWeatherANight, 7: ZoneBWeatherBNight.
void set_xb1_lut8_bank(const Renderer* owner, const std::array<std::vector<uint8_t>, 8>& bank);

struct Xb1Lut8Params {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  VkPipelineCache pipe_cache = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  VkImage dst_lut3d_image = VK_NULL_HANDLE;
  uint32_t dst_lut3d_extent = 16u;
  bool dst_lut3d_undefined = false;
  float zone_blend = 0.0f;
  float weather_blend = 0.0f;
  float night_blend = 0.0f;
};

// Runs xb1_lut8_composite.comp (2x2x16 workgroups -> 16x16x16 RGBA8_UNORM) and copies
// into dst_lut3d_image (leaving dst_lut3d_image in SHADER_READ_ONLY_OPTIMAL).
bool record_xb1_lut8_grading(const Renderer* owner, VkCommandBuffer cmd, const Xb1Lut8Params& p);

// Convenience helper for Renderer::record_post (keeps renderer_post.cpp at +0 LOC).
bool apply_xb1_post_grading_and_exposure(const Renderer* owner, VkCommandBuffer cmd, VkDevice dev, VmaAllocator alloc,
                                         VkPipelineCache cache, VkSampler smp, VkImage lut_img, uint32_t lut_ext,
                                         bool& lut_needs_init, bool no_gamma_sqrt, bool enable_full_grading,
                                         bool auto_exposure, float push_abc[4], float push_def[4], float push_keys[4],
                                         float push_ev[4], uint32_t& out_lut_size);

void destroy_xb1_lut8(const Renderer* owner);

}  // namespace detail
}  // namespace carview
