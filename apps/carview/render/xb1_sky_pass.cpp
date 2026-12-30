// FH2 Xbox One Precomputed Sky Integral Compute Pass (blob_264/265/119) & Depth-Faded Rainbow (blob_290/221).
#include "render/xb1_sky_pass.h"

#include "post_vert_spv.h"
#include "xb1_rainbow_frag_spv.h"
#include "xb1_sky_integral_comp_spv.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace carview::detail {
namespace {

constexpr uint32_t kSkyLutW = 128u;
constexpr uint32_t kSkyLutH = 32u;
constexpr uint32_t kRainbowSlots = 3u;
constexpr float kPi = 3.14159265359f;

struct AtmoIntegralCb {
  float sun_dir_int[4];
  float rayleigh_rgb_s[4];
  float mie_ext[4];
  float geom_p[4];
};
static_assert(sizeof(AtmoIntegralCb) == 64u);

struct RainbowCb {
  float cam_fwd[4];
  float cam_right[4];
  float cam_up[4];
  float sun_dir[4];
  float arc_cfg[4];
};
static_assert(sizeof(RainbowCb) == 80u);

// Clean-room piecewise-linear curve knots across [0,4,6,8,12,16,18,20,22,24]h verified against TimeOfDay.fxb.
constexpr int kKnots = 10;
constexpr float kHours[kKnots] = {0.0f, 4.0f, 6.0f, 8.0f, 12.0f, 16.0f, 18.0f, 20.0f, 22.0f, 24.0f};

struct PresetCurves {
  float sun_int[kKnots];
  float r_scat[kKnots];
  float r_red[kKnots];
  float r_grn[kKnots];
  float r_blu[kKnots];
  float r_ext[kKnots];
  float m_scat[kKnots];
  float m_phase[kKnots];
  float m_ext[kKnots];
  float cube_scale[kKnots];
  float fog_dens[kKnots];
  float fog_near[kKnots];
  float cloud_darken;
};

constexpr PresetCurves kClearCurves = {
    {0.0f, 10.0f, 23.0f, 27.7691f, 30.0f, 30.0f, 26.0f, 12.0f, 5.0f, 0.0f},
    {0.0f, 0.25f, 0.2494f, 0.2633f, 0.18f, 0.145f, 0.12f, 0.2713f, 0.0f, 0.0f},
    {1.0f, 1.0f, 1.2236f, 1.3333f, 1.25f, 1.55f, 1.8f, 1.0f, 1.0f, 1.0f},
    {2.36f, 2.36f, 2.4786f, 2.6033f, 2.61f, 2.55f, 2.8f, 2.36f, 2.36f, 2.36f},
    {4.07f, 4.07f, 4.2817f, 4.6667f, 5.0f, 4.9f, 4.8f, 4.07f, 4.07f, 4.07f},
    {0.0f, 0.494f, 1.3277f, 1.3f, 1.3f, 1.25f, 1.2f, 1.1f, 0.0f, 0.0f},
    {0.0f, 0.0837f, 0.06f, 0.0367f, 0.01f, 0.03f, 0.05f, 0.15f, 0.11f, 0.0f},
    {0.66f, 0.9325f, 0.997f, 0.9933f, 0.99f, 0.98f, 0.97f, 0.9777f, 0.66f, 0.66f},
    {0.0f, 0.2692f, 0.015f, 0.0f, 0.0f, 0.0f, 0.0f, 0.05f, 0.23f, 0.0f},
    {1.0f, 1.1f, 1.1f, 1.1f, 1.1f, 1.1f, 1.1f, 1.1f, 1.0f, 1.0f},
    {0.8f, 0.8f, 9.8301f, 9.8306f, 9.8316f, 9.8325f, 9.833f, 1.6463f, 0.8f, 0.8f},
    {2.2222f, 2.4552f, 9.2256f, 9.2256f, 9.2256f, 9.2256f, 9.2256f, 20.3565f, 3.6099f, 2.2222f},
    1.0f,
};

constexpr PresetCurves kThreatCurves = {
    {0.0f, 1.6853f, 20.0f, 24.6667f, 30.0f, 24.0f, 18.0f, 10.0f, 0.0f, 0.0f},
    {0.0f, 0.7f, 0.2393f, 0.2856f, 0.2467f, 0.1783f, 0.12f, 0.37f, 0.0f, 0.0f},
    {2.0f, 0.8077f, 1.2236f, 1.3333f, 1.25f, 1.55f, 1.8f, 1.67f, 2.0f, 2.0f},
    {2.61f, 1.6019f, 2.4652f, 2.6033f, 2.61f, 2.55f, 2.8f, 2.5f, 3.0f, 2.61f},
    {5.0f, 3.5198f, 4.3167f, 4.6667f, 5.0f, 4.9f, 4.8f, 5.0f, 4.39f, 5.0f},
    {0.0f, 0.0873f, 1.3277f, 1.2444f, 1.1333f, 1.1667f, 1.2f, 0.8333f, 0.0f, 0.0f},
    {0.01f, 0.0724f, 0.06f, 0.0367f, 0.01f, 0.03f, 0.05f, 0.15f, 0.11f, 0.01f},
    {0.99f, 0.9f, 0.9775f, 0.9933f, 0.99f, 0.98f, 0.97f, 0.9999f, 0.82f, 0.99f},
    {0.0f, 0.2692f, 0.015f, 0.0f, 0.0f, 0.0f, 0.0f, 0.05f, 0.23f, 0.0f},
    {1.0f, 0.8419f, 0.8f, 0.8f, 0.8f, 0.8f, 0.8f, 0.8f, 1.0f, 1.0f},
    {0.4f, 0.1933f, 0.0299f, 0.0404f, 0.0615f, 0.0826f, 0.0931f, 2.9579f, 0.4f, 0.4f},
    {5.0f, 5.0f, 5.0f, 5.0f, 5.0f, 5.0f, 5.0f, 5.0f, 5.0f, 5.0f},
    0.72f,
};

constexpr PresetCurves kStorm1Curves = {
    {1.0f, 7.0204f, 10.0995f, 11.1569f, 11.7705f, 11.2613f, 8.5001f, 5.3001f, 0.5701f, 1.0f},
    {0.55f, 0.6757f, 0.7386f, 0.7962f, 0.8271f, 0.781f, 0.7232f, 0.6655f, 0.6077f, 0.55f},
    {1.0f, 1.9764f, 2.4646f, 2.8316f, 2.8174f, 2.7923f, 2.752f, 2.1861f, 1.593f, 1.0f},
    {2.36f, 2.6028f, 2.7243f, 2.8056f, 2.8056f, 2.7879f, 2.6809f, 2.5739f, 2.467f, 2.36f},
    {4.07f, 3.258f, 2.852f, 2.614f, 2.6283f, 2.6173f, 2.5765f, 2.8529f, 3.4614f, 4.07f},
    {1.0f, 0.9078f, 0.8617f, 0.8157f, 0.7514f, 0.8349f, 0.8762f, 0.9175f, 0.9587f, 1.0f},
    {0.21f, 0.3434f, 0.4101f, 0.4768f, 0.527f, 0.4712f, 0.4045f, 0.3378f, 0.2711f, 0.21f},
    {0.76f, 0.76f, 0.76f, 0.76f, 0.76f, 0.76f, 0.76f, 0.76f, 0.76f, 0.76f},
    {1.1f, 0.8492f, 0.7238f, 0.5984f, 0.5f, 0.6845f, 0.7884f, 0.8922f, 0.9961f, 1.1f},
    {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f},
    {0.4f, 1.0155f, 1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 0.4f, 0.4f},
    {2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f},
    0.58f,
};

constexpr PresetCurves kStorm3Curves = {
    {1.0f, 2.5f, 2.5f, 2.5f, 2.5f, 2.5f, 2.5f, 2.5f, 0.5701f, 1.0f},
    {0.15f, 0.15f, 0.15f, 0.15f, 0.15f, 0.15f, 0.1833f, 0.3f, 0.3f, 0.15f},
    {2.2f, 2.2118f, 2.2178f, 2.222f, 2.2203f, 2.2175f, 2.2131f, 2.2087f, 2.2044f, 2.2f},
    {2.81f, 2.8682f, 2.8973f, 2.9167f, 2.9167f, 2.8941f, 2.7606f, 2.627f, 2.4935f, 2.81f},
    {2.61f, 2.6106f, 2.6109f, 2.614f, 2.6283f, 2.6173f, 2.5765f, 2.8529f, 3.4614f, 2.61f},
    {1.0f, 0.9078f, 0.8617f, 0.8157f, 0.7514f, 0.8349f, 0.8762f, 0.9175f, 0.9587f, 1.0f},
    {0.21f, 0.3434f, 0.4101f, 0.4768f, 0.527f, 0.4712f, 0.4045f, 0.3378f, 0.2711f, 0.21f},
    {0.76f, 0.4547f, 0.302f, 0.1493f, -0.0099f, 0.1597f, 0.3098f, 0.4598f, 0.6099f, 0.76f},
    {1.1f, 0.8492f, 0.7238f, 0.5984f, 0.5f, 0.6845f, 0.7884f, 0.8922f, 0.9961f, 1.1f},
    {0.6f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.6f, 0.6f},
    {0.4f, 0.5119f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.4f, 0.4f},
    {2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f},
    0.38f,
};

float sample_curve(const float vals[kKnots], float h) {
  float hr = std::fmod(h, 24.0f);
  if (hr < 0.0f) hr += 24.0f;
  for (int i = 0; i + 1 < kKnots; ++i) {
    if (hr >= kHours[i] && hr <= kHours[i + 1]) {
      const float t = (hr - kHours[i]) / std::max(kHours[i + 1] - kHours[i], 1e-4f);
      return vals[i] + (vals[i + 1] - vals[i]) * t;
    }
  }
  return vals[0];
}

Xb1TodAtmoSample eval_preset(const PresetCurves& c, float h) {
  Xb1TodAtmoSample s{};
  s.sun_intensity = sample_curve(c.sun_int, h);
  s.rayleigh_scatter = sample_curve(c.r_scat, h);
  s.rayleigh_rgb[0] = sample_curve(c.r_red, h);
  s.rayleigh_rgb[1] = sample_curve(c.r_grn, h);
  s.rayleigh_rgb[2] = sample_curve(c.r_blu, h);
  s.rayleigh_extinction = sample_curve(c.r_ext, h);
  s.mie_scatter = sample_curve(c.m_scat, h);
  s.mie_phase = sample_curve(c.m_phase, h);
  s.mie_extinction = sample_curve(c.m_ext, h);
  s.cubemap_global_scale = sample_curve(c.cube_scale, h);
  s.sky_fog_density = sample_curve(c.fog_dens, h);
  s.sky_fog_near_dist = sample_curve(c.fog_near, h);
  s.cloud_storm_darken = c.cloud_darken;
  return s;
}

Xb1TodAtmoSample lerp_sample(const Xb1TodAtmoSample& a, const Xb1TodAtmoSample& b, float t) {
  auto l = [&](float x, float y) { return x + (y - x) * t; };
  Xb1TodAtmoSample o{};
  o.sun_intensity = l(a.sun_intensity, b.sun_intensity);
  o.rayleigh_scatter = l(a.rayleigh_scatter, b.rayleigh_scatter);
  for (int i = 0; i < 3; ++i) o.rayleigh_rgb[i] = l(a.rayleigh_rgb[i], b.rayleigh_rgb[i]);
  o.rayleigh_extinction = l(a.rayleigh_extinction, b.rayleigh_extinction);
  o.mie_scatter = l(a.mie_scatter, b.mie_scatter);
  o.mie_phase = l(a.mie_phase, b.mie_phase);
  o.mie_extinction = l(a.mie_extinction, b.mie_extinction);
  o.cubemap_global_scale = l(a.cubemap_global_scale, b.cubemap_global_scale);
  o.sky_fog_density = l(a.sky_fog_density, b.sky_fog_density);
  o.sky_fog_near_dist = l(a.sky_fog_near_dist, b.sky_fog_near_dist);
  o.cloud_storm_darken = l(a.cloud_storm_darken, b.cloud_storm_darken);
  return o;
}

struct SkyImg {
  VkImage image = VK_NULL_HANDLE;
  VmaAllocation alloc = nullptr;
  VkImageView view = VK_NULL_HANDLE;
};

struct Xb1SkyState {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  SkyImg lut_curr{};
  SkyImg lut_prev{};
  VkBuffer ubo_buf = VK_NULL_HANDLE;
  VmaAllocation ubo_alloc = nullptr;
  void* ubo_mapped = nullptr;
  VkDescriptorSetLayout comp_lay = VK_NULL_HANDLE;
  VkPipelineLayout comp_play = VK_NULL_HANDLE;
  VkPipeline comp_pipe = VK_NULL_HANDLE;
  VkDescriptorPool comp_pool = VK_NULL_HANDLE;
  VkDescriptorSet comp_set = VK_NULL_HANDLE;
  bool lut_inited = false;
  bool prev_valid = false;
  bool failed = false;
};

struct Xb1RainbowState {
  VkDevice device = VK_NULL_HANDLE;
  VkFormat format = VK_FORMAT_UNDEFINED;
  VkDescriptorSetLayout set_lay = VK_NULL_HANDLE;
  VkPipelineLayout pipe_lay = VK_NULL_HANDLE;
  VkPipeline pipe = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet sets[kRainbowSlots] = {};
  bool failed = false;
};

std::mutex g_sky_mutex;
std::unordered_map<const void*, Xb1SkyState> g_sky_map;
std::unordered_map<const void*, Xb1RainbowState> g_rb_pipe_map;
std::unordered_map<const Renderer*, Xb1RainbowFrameState> g_rb_frame_map;

void barrier_2d(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l, VkPipelineStageFlags2 ss,
                VkAccessFlags2 sa, VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = ss;
  b.srcAccessMask = sa;
  b.dstStageMask = ds;
  b.dstAccessMask = da;
  b.oldLayout = old_l;
  b.newLayout = new_l;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1u;
  dep.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

void barrier_buf(VkCommandBuffer cmd, VkBuffer buf, VkPipelineStageFlags2 ss, VkAccessFlags2 sa,
                 VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
  VkBufferMemoryBarrier2 b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
  b.srcStageMask = ss, b.srcAccessMask = sa, b.dstStageMask = ds, b.dstAccessMask = da;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.buffer = buf, b.offset = 0u, b.size = VK_WHOLE_SIZE;
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.bufferMemoryBarrierCount = 1u, dep.pBufferMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

bool create_sky_img(VkDevice dev, VmaAllocator alloc, VkImageUsageFlags usage, SkyImg& out) {
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = VK_FORMAT_R16G16B16A16_SFLOAT;
  ici.extent = {kSkyLutW, kSkyLutH, 1u};
  ici.mipLevels = 1u;
  ici.arrayLayers = 1u;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = usage;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(alloc, &ici, &aci, &out.image, &out.alloc, nullptr) != VK_SUCCESS) return false;
  VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  iv.image = out.image;
  iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
  iv.format = VK_FORMAT_R16G16B16A16_SFLOAT;
  iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  return vkCreateImageView(dev, &iv, nullptr, &out.view) == VK_SUCCESS;
}

void destroy_sky_img(VkDevice dev, VmaAllocator alloc, SkyImg& img) {
  if (img.view && dev) vkDestroyImageView(dev, img.view, nullptr);
  if (img.image && alloc) vmaDestroyImage(alloc, img.image, img.alloc);
  img = {};
}

void destroy_sky_state(Xb1SkyState& st) {
  if (st.device) {
    if (st.comp_pipe) vkDestroyPipeline(st.device, st.comp_pipe, nullptr);
    if (st.comp_play) vkDestroyPipelineLayout(st.device, st.comp_play, nullptr);
    if (st.comp_pool) vkDestroyDescriptorPool(st.device, st.comp_pool, nullptr);
    if (st.comp_lay) vkDestroyDescriptorSetLayout(st.device, st.comp_lay, nullptr);
  }
  if (st.ubo_buf && st.allocator) vmaDestroyBuffer(st.allocator, st.ubo_buf, st.ubo_alloc);
  destroy_sky_img(st.device, st.allocator, st.lut_curr);
  destroy_sky_img(st.device, st.allocator, st.lut_prev);
  st = {};
}

void destroy_rb_state(Xb1RainbowState& st) {
  if (st.device) {
    if (st.pipe) vkDestroyPipeline(st.device, st.pipe, nullptr);
    if (st.pipe_lay) vkDestroyPipelineLayout(st.device, st.pipe_lay, nullptr);
    if (st.pool) vkDestroyDescriptorPool(st.device, st.pool, nullptr);
    if (st.set_lay) vkDestroyDescriptorSetLayout(st.device, st.set_lay, nullptr);
  }
  st = {};
}

void pack_xb1_sky_ubo(const Xb1SkyIntegralParams& p, const Xb1TodAtmoSample& s, Xb1SkyUbo& u) {
  const float g = std::clamp(s.mie_phase, -0.95f, 0.985f), g2 = g * g;
  const float night_w = 1.0f - std::clamp((p.sun_dir[1] + 0.14f) / 0.24f, 0.0f, 1.0f);
  const float nw = night_w * night_w * (3.0f - 2.0f * night_w);
  const float ml =
      std::sqrt(p.moon_dir[0] * p.moon_dir[0] + p.moon_dir[1] * p.moon_dir[1] + p.moon_dir[2] * p.moon_dir[2]);
  const float mx = ml > 1e-4f ? p.moon_dir[0] / ml : 0.0f;
  const float my = ml > 1e-4f ? p.moon_dir[1] / ml : 0.5f;
  const float mz = ml > 1e-4f ? p.moon_dir[2] / ml : -0.866f;
  constexpr float kMg = 0.72f, kMg2 = kMg * kMg;
  const float ov = std::clamp(p.overcast_weight, 0.0f, 1.0f), st = std::clamp(p.storm_weight, 0.0f, 1.0f);
  const float cs = s.cloud_storm_darken, rt = p.real_time_sec * 0.002f;
  u = Xb1SkyUbo{
      {3.0f / (16.0f * kPi), (3.0f / (8.0f * kPi)) * ((1.0f - g2) / (2.0f + g2)), 1.0f + g2, 2.0f * g},
      {0.018f * nw, 0.036f * nw, 0.072f * nw, 2.2f},
      {0.006f * nw, 0.012f * nw, 0.028f * nw, 1.4f},
      {mx, my, mz, 1.0f},
      {0.34f * nw, 0.40f * nw, 0.52f * nw, (3.0f / (8.0f * kPi)) * ((1.0f - kMg2) / (2.0f + kMg2))},
      {1.0f + kMg2, 2.0f * kMg, 48.0f, cs},
      {0.08f, 0.07f, 0.06f, 4.0f},
      {std::clamp(s.cubemap_global_scale, 0.15f, 1.5f), 6.0f, std::max(s.sky_fog_density, 0.0f),
       std::max(s.sky_fog_near_dist, 0.0f)},
      {std::max(p.fog_color[0], 0.0f), std::max(p.fog_color[1], 0.0f), std::max(p.fog_color[2], 0.0f), 0.0f},
      {std::clamp(0.45f + 0.35f * (1.0f - st), 0.15f, 1.0f),
       std::clamp(0.35f + 0.50f * ov * (1.0f - 0.5f * st), 0.15f, 1.0f),
       std::clamp(0.20f + 0.80f * std::max(ov, st), 0.10f, 1.0f), std::clamp(0.10f + 0.90f * st, 0.05f, 1.0f)},
      {std::fmod(rt * 0.2f, 1.0f), std::fmod(rt * 0.3f, 1.0f), std::fmod(rt * 1.0f, 1.0f), std::fmod(rt * 0.7f, 1.0f)},
      {0.22f * cs, 0.24f * cs, 0.28f * cs, 0.35f},
      {2.0f, 1.25f, 1.25f, std::clamp(s.cubemap_global_scale, 0.2f, 1.3f)},
  };
}

bool create_sky_state(VkDevice dev, VmaAllocator alloc, VkPipelineCache cache, VkSampler smp, Xb1SkyState& st) {
  st.device = dev;
  st.allocator = alloc;
  const VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                                VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  if (!create_sky_img(dev, alloc, use, st.lut_curr) || !create_sky_img(dev, alloc, use, st.lut_prev)) return false;

  VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bci.size = sizeof(Xb1SkyUbo);
  bci.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO;
  aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  VmaAllocationInfo binfo{};
  if (vmaCreateBuffer(alloc, &bci, &aci, &st.ubo_buf, &st.ubo_alloc, &binfo) != VK_SUCCESS || !binfo.pMappedData)
    return false;
  st.ubo_mapped = binfo.pMappedData;
  Xb1SkyIntegralParams def_p{};
  Xb1SkyUbo def_u{};
  pack_xb1_sky_ubo(def_p, eval_xb1_tod_atmosphere(12.0f, 0.0f, 0.0f), def_u);
  std::memcpy(st.ubo_mapped, &def_u, sizeof(def_u));

  const VkDescriptorSetLayoutBinding bnd[2] = {
      {0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {1u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
  };
  VkDescriptorSetLayoutCreateInfo dlci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dlci.bindingCount = 2u;
  dlci.pBindings = bnd;
  if (vkCreateDescriptorSetLayout(dev, &dlci, nullptr, &st.comp_lay) != VK_SUCCESS) return false;
  VkPushConstantRange pcr{VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(AtmoIntegralCb)};
  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = 1u;
  plci.pSetLayouts = &st.comp_lay;
  plci.pushConstantRangeCount = 1u;
  plci.pPushConstantRanges = &pcr;
  if (vkCreatePipelineLayout(dev, &plci, nullptr, &st.comp_play) != VK_SUCCESS) return false;

  VkShaderModuleCreateInfo smci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  smci.codeSize = sizeof(kXb1_sky_integral_comp_spv);
  smci.pCode = kXb1_sky_integral_comp_spv;
  VkShaderModule cs = VK_NULL_HANDLE;
  if (vkCreateShaderModule(dev, &smci, nullptr, &cs) != VK_SUCCESS) return false;
  VkComputePipelineCreateInfo cpci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cpci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                nullptr,
                0u,
                VK_SHADER_STAGE_COMPUTE_BIT,
                cs,
                "main",
                nullptr};
  cpci.layout = st.comp_play;
  const VkResult pr = vkCreateComputePipelines(dev, cache, 1u, &cpci, nullptr, &st.comp_pipe);
  vkDestroyShaderModule(dev, cs, nullptr);
  if (pr != VK_SUCCESS) return false;

  const VkDescriptorPoolSize ps[2] = {
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u},
      {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1u},
  };
  VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets = 1u;
  dpci.poolSizeCount = 2u;
  dpci.pPoolSizes = ps;
  if (vkCreateDescriptorPool(dev, &dpci, nullptr, &st.comp_pool) != VK_SUCCESS) return false;
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = st.comp_pool;
  ai.descriptorSetCount = 1u;
  ai.pSetLayouts = &st.comp_lay;
  if (vkAllocateDescriptorSets(dev, &ai, &st.comp_set) != VK_SUCCESS) return false;

  VkDescriptorImageInfo i0{smp, st.lut_prev.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkDescriptorImageInfo i1{VK_NULL_HANDLE, st.lut_curr.view, VK_IMAGE_LAYOUT_GENERAL};
  VkWriteDescriptorSet w[2] = {
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.comp_set, 0u, 0u, 1u,
       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &i0, nullptr, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.comp_set, 1u, 0u, 1u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &i1,
       nullptr, nullptr},
  };
  vkUpdateDescriptorSets(dev, 2u, w, 0u, nullptr);
  return true;
}

bool create_rb_pipeline(const Xb1RainbowPassParams& p, Xb1RainbowState& st) {
  st.device = p.device;
  st.format = p.out_format;
  VkDescriptorSetLayoutBinding bnd{0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT,
                                   nullptr};
  VkDescriptorSetLayoutCreateInfo dlci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dlci.bindingCount = 1u;
  dlci.pBindings = &bnd;
  if (vkCreateDescriptorSetLayout(p.device, &dlci, nullptr, &st.set_lay) != VK_SUCCESS) return false;

  VkPushConstantRange pcr{VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(RainbowCb)};
  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = 1u;
  plci.pSetLayouts = &st.set_lay;
  plci.pushConstantRangeCount = 1u;
  plci.pPushConstantRanges = &pcr;
  if (vkCreatePipelineLayout(p.device, &plci, nullptr, &st.pipe_lay) != VK_SUCCESS) return false;

  VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kRainbowSlots};
  VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets = kRainbowSlots;
  dpci.poolSizeCount = 1u;
  dpci.pPoolSizes = &ps;
  if (vkCreateDescriptorPool(p.device, &dpci, nullptr, &st.pool) != VK_SUCCESS) return false;
  VkDescriptorSetLayout lays[kRainbowSlots] = {st.set_lay, st.set_lay, st.set_lay};
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = st.pool;
  ai.descriptorSetCount = kRainbowSlots;
  ai.pSetLayouts = lays;
  if (vkAllocateDescriptorSets(p.device, &ai, st.sets) != VK_SUCCESS) return false;

  VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
  VkShaderModuleCreateInfo vci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  vci.codeSize = sizeof(kPost_vert_spv);
  vci.pCode = kPost_vert_spv;
  VkShaderModuleCreateInfo fci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  fci.codeSize = sizeof(kXb1_rainbow_frag_spv);
  fci.pCode = kXb1_rainbow_frag_spv;
  if (vkCreateShaderModule(p.device, &vci, nullptr, &vs) != VK_SUCCESS ||
      vkCreateShaderModule(p.device, &fci, nullptr, &fs) != VK_SUCCESS) {
    if (vs) vkDestroyShaderModule(p.device, vs, nullptr);
    if (fs) vkDestroyShaderModule(p.device, fs, nullptr);
    return false;
  }

  const VkPipelineShaderStageCreateInfo stages[2] = {
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_VERTEX_BIT, vs, "main",
       nullptr},
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main",
       nullptr},
  };
  VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = vp.scissorCount = 1u;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineColorBlendAttachmentState att{
      VK_TRUE,
      VK_BLEND_FACTOR_ONE,
      VK_BLEND_FACTOR_ONE,
      VK_BLEND_OP_ADD,
      VK_BLEND_FACTOR_ZERO,
      VK_BLEND_FACTOR_ONE,
      VK_BLEND_OP_ADD,
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT};
  VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1u, cb.pAttachments = &att;
  const VkDynamicState dstates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 2u, dyn.pDynamicStates = dstates;
  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1u, rend.pColorAttachmentFormats = &p.out_format;
  VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rend};
  gp.stageCount = 2u, gp.pStages = stages, gp.pVertexInputState = &vi, gp.pInputAssemblyState = &ia;
  gp.pViewportState = &vp, gp.pRasterizationState = &rs, gp.pMultisampleState = &ms;
  gp.pColorBlendState = &cb, gp.pDynamicState = &dyn, gp.layout = st.pipe_lay;
  const VkResult pr = vkCreateGraphicsPipelines(p.device, p.pipe_cache, 1u, &gp, nullptr, &st.pipe);
  vkDestroyShaderModule(p.device, vs, nullptr);
  vkDestroyShaderModule(p.device, fs, nullptr);
  return pr == VK_SUCCESS;
}

}  // namespace

Xb1TodAtmoSample eval_xb1_tod_atmosphere(float tod_hours, float storm_weight, float overcast_weight) {
  const float ov = std::clamp(overcast_weight, 0.0f, 1.0f);
  const float st = std::clamp(storm_weight, 0.0f, 1.0f);
  const Xb1TodAtmoSample s_clear = eval_preset(kClearCurves, tod_hours);
  if (ov <= 1e-4f && st <= 1e-4f) return s_clear;
  const Xb1TodAtmoSample s_threat = eval_preset(kThreatCurves, tod_hours);
  if (st <= 1e-4f) return lerp_sample(s_clear, s_threat, ov);
  const Xb1TodAtmoSample s_s1 = eval_preset(kStorm1Curves, tod_hours);
  if (st <= 0.5f) {
    const Xb1TodAtmoSample base = lerp_sample(s_clear, s_threat, ov);
    return lerp_sample(base, s_s1, st * 2.0f);
  }
  const Xb1TodAtmoSample s_s3 = eval_preset(kStorm3Curves, tod_hours);
  return lerp_sample(s_s1, s_s3, (st - 0.5f) * 2.0f);
}

bool ensure_xb1_sky_resources(const void* owner, VkDevice dev, VmaAllocator alloc, VkPipelineCache cache, VkSampler smp,
                              VkImageView& out_lut_view, VkBuffer& out_ubo_buf, VkDeviceSize& out_ubo_size) {
  out_lut_view = VK_NULL_HANDLE;
  out_ubo_buf = VK_NULL_HANDLE;
  out_ubo_size = 0u;
  if (!owner || !dev || !alloc || !smp) return false;
  std::lock_guard<std::mutex> lk(g_sky_mutex);
  Xb1SkyState& st = g_sky_map[owner];
  if (st.failed && st.device == dev) return false;
  if (st.device != dev || !st.comp_pipe) {
    destroy_sky_state(st);
    if (!create_sky_state(dev, alloc, cache, smp, st)) {
      destroy_sky_state(st);
      st.device = dev;
      st.failed = true;
      std::fprintf(stderr, "xb1_sky: failed to initialize precomputed sky integral resources\n");
      return false;
    }
  }
  out_lut_view = st.lut_curr.view;
  out_ubo_buf = st.ubo_buf;
  out_ubo_size = sizeof(Xb1SkyUbo);
  return true;
}

bool record_xb1_sky_integral(const void* owner, VkCommandBuffer cmd, const Xb1SkyIntegralParams& p) {
  if (!owner || !cmd || !p.device || !p.allocator || !p.sampler) return false;
  std::lock_guard<std::mutex> lk(g_sky_mutex);
  Xb1SkyState& st = g_sky_map[owner];
  if (st.failed && st.device == p.device) return false;
  if (st.device != p.device || !st.comp_pipe) {
    destroy_sky_state(st);
    if (!create_sky_state(p.device, p.allocator, p.pipe_cache, p.sampler, st)) {
      destroy_sky_state(st);
      st.device = p.device;
      st.failed = true;
      return false;
    }
  }

  if (!p.active) {
    if (!st.lut_inited) {
      const VkClearColorValue z{{0.0f, 0.0f, 0.0f, 1.0f}};
      const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
      barrier_2d(cmd, st.lut_curr.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
      vkCmdClearColorImage(cmd, st.lut_curr.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &z, 1u, &rng);
      barrier_2d(cmd, st.lut_curr.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                 VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
      st.lut_inited = true;
    }
    return true;
  }

  const Xb1TodAtmoSample s = eval_xb1_tod_atmosphere(p.tod_hours, p.storm_weight, p.overcast_weight);
  Xb1SkyUbo ubo{};
  pack_xb1_sky_ubo(p, s, ubo);
  barrier_buf(cmd, st.ubo_buf, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_UNIFORM_READ_BIT,
              VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
  vkCmdUpdateBuffer(cmd, st.ubo_buf, 0u, sizeof(ubo), &ubo);
  barrier_buf(cmd, st.ubo_buf, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
              VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_UNIFORM_READ_BIT);

  if (!st.prev_valid) {
    const VkClearColorValue z{{0.0f, 0.0f, 0.0f, 1.0f}};
    const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    barrier_2d(cmd, st.lut_prev.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
               VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdClearColorImage(cmd, st.lut_prev.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &z, 1u, &rng);
    barrier_2d(cmd, st.lut_prev.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
               VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  }

  const VkImageLayout old_curr = st.lut_inited ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
  const VkPipelineStageFlags2 old_st =
      st.lut_inited ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_2_NONE;
  const VkAccessFlags2 old_ac = st.lut_inited ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : VK_ACCESS_2_NONE;
  barrier_2d(cmd, st.lut_curr.image, old_curr, VK_IMAGE_LAYOUT_GENERAL, old_st, old_ac,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

  AtmoIntegralCb cb{
      {p.sun_dir[0], p.sun_dir[1], p.sun_dir[2], s.sun_intensity},
      {s.rayleigh_rgb[0], s.rayleigh_rgb[1], s.rayleigh_rgb[2], s.rayleigh_scatter},
      {s.rayleigh_extinction, s.mie_scatter, s.mie_extinction, std::clamp(p.blend_factor, 0.05f, 1.0f)},
      {6360.0f, 6420.0f, 0.1f, (p.force_reset || !st.prev_valid) ? 1.0f : 0.0f},
  };
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.comp_pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.comp_play, 0u, 1u, &st.comp_set, 0u, nullptr);
  vkCmdPushConstants(cmd, st.comp_play, VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(cb), &cb);
  vkCmdDispatch(cmd, kSkyLutW / 8u, kSkyLutH / 8u, 1u);

  // Copy lut_curr -> lut_prev for temporal AtmosphericColourBlend, then transition lut_curr for sky.frag.
  barrier_2d(cmd, st.lut_curr.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
             VK_ACCESS_2_TRANSFER_READ_BIT);
  barrier_2d(cmd, st.lut_prev.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
             VK_ACCESS_2_TRANSFER_WRITE_BIT);
  VkImageCopy cp{{VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u},
                 {},
                 {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u},
                 {},
                 {kSkyLutW, kSkyLutH, 1u}};
  vkCmdCopyImage(cmd, st.lut_curr.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, st.lut_prev.image,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &cp);
  barrier_2d(cmd, st.lut_prev.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
             VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  barrier_2d(cmd, st.lut_curr.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
             VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  st.lut_inited = true;
  st.prev_valid = true;
  return true;
}

void set_xb1_rainbow_state(const Renderer* r, const Xb1RainbowFrameState& st) {
  if (!r) return;
  std::lock_guard<std::mutex> lk(g_sky_mutex);
  g_rb_frame_map[r] = st;
}

bool record_xb1_rainbow_pass(const void* owner, VkCommandBuffer cmd, const Xb1RainbowPassParams& p) {
  if (!owner || !cmd || !p.device || !p.depth_sampler || !p.dst_color_view || !p.depth_view || p.width == 0u ||
      p.height == 0u || !p.state.active || p.state.intensity <= 0.001f) {
    return false;
  }
  std::lock_guard<std::mutex> lk(g_sky_mutex);
  Xb1RainbowState& st = g_rb_pipe_map[owner];
  if (st.failed && st.device == p.device && st.format == p.out_format) return false;
  if (st.device != p.device || st.format != p.out_format || !st.pipe) {
    destroy_rb_state(st);
    if (!create_rb_pipeline(p, st)) {
      destroy_rb_state(st);
      st.device = p.device;
      st.format = p.out_format;
      st.failed = true;
      std::fprintf(stderr, "xb1_rainbow: pipeline initialization failed\n");
      return false;
    }
  }

  const uint32_t slot = p.frame_slot % kRainbowSlots;
  VkDescriptorImageInfo di{p.depth_sampler, p.depth_view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, st.sets[slot], 0u,     0u, 1u,
                         VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &di,     nullptr,       nullptr};
  vkUpdateDescriptorSets(p.device, 1u, &w, 0u, nullptr);

  VkRenderingAttachmentInfo att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  att.imageView = p.dst_color_view;
  att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
  att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {p.width, p.height}};
  ri.layerCount = 1u;
  ri.colorAttachmentCount = 1u;
  ri.pColorAttachments = &att;

  RainbowCb cb{
      {p.state.cam_fwd[0], p.state.cam_fwd[1], p.state.cam_fwd[2], p.state.intensity},
      {p.state.cam_right[0], p.state.cam_right[1], p.state.cam_right[2], p.state.rainbow_depth_m},
      {p.state.cam_up[0], p.state.cam_up[1], p.state.cam_up[2], p.state.depth_fade_rcp},
      {p.state.sun_dir[0], p.state.sun_dir[1], p.state.sun_dir[2], std::max(p.near_plane, 0.05f)},
      {41.3f, 1.3f, 0.45f, p.reverse_z ? 1.0f : 0.0f},
  };
  if (p.dst_color_image) {
    barrier_2d(cmd, p.dst_color_image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
               VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
               VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
               VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  }
  vkCmdBeginRendering(cmd, &ri);
  VkViewport vp{0.0f, 0.0f, float(p.width), float(p.height), 0.0f, 1.0f};
  VkRect2D sc{{0, 0}, {p.width, p.height}};
  vkCmdSetViewport(cmd, 0u, 1u, &vp);
  vkCmdSetScissor(cmd, 0u, 1u, &sc);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.pipe_lay, 0u, 1u, &st.sets[slot], 0u, nullptr);
  vkCmdPushConstants(cmd, st.pipe_lay, VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(cb), &cb);
  vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
  vkCmdEndRendering(cmd);
  return true;
}

bool record_xb1_rainbow(const Renderer* r, VkCommandBuffer cmd, VkDevice dev, VkPipelineCache cache,
                        VkSampler depth_smp, VkFormat hdr_fmt, VkImage hdr_img, VkImageView hdr_view,
                        VkImageView depth_view, uint32_t w, uint32_t h, uint32_t slot, bool reverse_z,
                        float near_plane) {
  if (!r || !depth_view || !hdr_view) return false;
  Xb1RainbowFrameState st{};
  {
    std::lock_guard<std::mutex> lk(g_sky_mutex);
    auto it = g_rb_frame_map.find(r);
    if (it == g_rb_frame_map.end() || !it->second.active || it->second.intensity <= 0.005f) return false;
    st = it->second;
  }
  Xb1RainbowPassParams p{dev, cache, depth_smp, hdr_fmt,   hdr_img,    hdr_view, depth_view,
                         w,   h,     slot,      reverse_z, near_plane, st};
  return record_xb1_rainbow_pass(r, cmd, p);
}

void destroy_xb1_sky(const void* owner) {
  std::lock_guard<std::mutex> lk(g_sky_mutex);
  if (auto it = g_sky_map.find(owner); it != g_sky_map.end()) {
    destroy_sky_state(it->second);
    g_sky_map.erase(it);
  }
  if (auto it = g_rb_pipe_map.find(owner); it != g_rb_pipe_map.end()) {
    destroy_rb_state(it->second);
    g_rb_pipe_map.erase(it);
  }
  g_rb_frame_map.erase(reinterpret_cast<const Renderer*>(owner));
}

}  // namespace carview::detail
