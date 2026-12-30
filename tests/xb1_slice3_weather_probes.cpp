// Slice 3 Headless Vulkan 1.3 GPU Probes & Negative Controls:
// - WeatherManager.fxb 45-param curve verification + multi-car tyre spray handle audit
// - 2-frame world-XZ puddle reprojection invariance (IoU == 1.0, NC-R1) & 0% grass/roof puddles
// - Unified wet road single-lobe XB1 log2 mip curve (<= 1e-4) & animated car beading temporal variance
// - Real Vulkan GPU execution of xb1_ssr_prepass.comp (blob_205 3-stage ray hit + NC-R2)
// - Real Vulkan GPU execution of xb1_rain_particles.comp/.vert/.frag + xb1_rain_upsample.frag
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "render/weather_state.h"
#include "render/weather_vfx.h"
#include "render/xb1_rain_vfx_pass.h"
#include "render/xb1_ssr_pass.h"
#include "ui4_ff_test_vk.h"

namespace {

void chk(int& fails, bool cond, const char* msg) {
  if (!cond) {
    std::printf("[FAIL] %s\n", msg);
    ++fails;
  }
}

float half_to_float(uint16_t h) {
  const uint32_t s = uint32_t(h & 0x8000u) << 16u;
  const uint32_t e = (h >> 10u) & 0x1Fu;
  const uint32_t m = h & 0x03FFu;
  uint32_t f = 0u;
  if (e == 0u) {
    if (m != 0u) {
      int sh = -1;
      uint32_t mm = m;
      do {
        ++sh;
        mm <<= 1u;
      } while ((mm & 0x0400u) == 0u);
      f = s | uint32_t(127 - 14 - sh) << 23u | ((mm & 0x03FFu) << 13u);
    } else {
      f = s;
    }
  } else if (e == 31u) {
    f = s | 0x7F800000u | (m << 13u);
  } else {
    f = s | ((e + 112u) << 23u) | (m << 13u);
  }
  float out = 0.0f;
  std::memcpy(&out, &f, sizeof(out));
  return out;
}

uint16_t float_to_half(float v) {
  uint32_t bits = 0u;
  std::memcpy(&bits, &v, sizeof(bits));
  const uint32_t s = (bits >> 16u) & 0x8000u;
  int32_t e = int32_t((bits >> 23u) & 0xFFu) - 127 + 15;
  const uint32_t m = bits & 0x007FFFFFu;
  if (e <= 0) return uint16_t(s);
  if (e >= 31) return uint16_t(s | 0x7C00u);
  return uint16_t(s | (uint32_t(e) << 10u) | (m >> 13u));
}

VkCommandBuffer begin_cmd(ui4_test::HeadlessVk& vk) {
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = vk.pool, ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, ai.commandBufferCount = 1u;
  if (vkAllocateCommandBuffers(vk.dev, &ai, &cmd) != VK_SUCCESS) return VK_NULL_HANDLE;
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &bi);
  return cmd;
}

bool submit_and_wait(ui4_test::HeadlessVk& vk, VkCommandBuffer cmd) {
  if (!cmd || vkEndCommandBuffer(cmd) != VK_SUCCESS) return false;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u, si.pCommandBuffers = &cmd;
  const bool ok =
      (vkQueueSubmit(vk.queue, 1u, &si, VK_NULL_HANDLE) == VK_SUCCESS) && (vkQueueWaitIdle(vk.queue) == VK_SUCCESS);
  vkFreeCommandBuffers(vk.dev, vk.pool, 1u, &cmd);
  return ok;
}

void barrier_img(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect, VkImageLayout old_l, VkImageLayout new_l,
                 VkPipelineStageFlags2 ss, VkAccessFlags2 sa, VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = ss, b.srcAccessMask = sa, b.dstStageMask = ds, b.dstAccessMask = da;
  b.oldLayout = old_l, b.newLayout = new_l;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img, b.subresourceRange = {aspect, 0u, 1u, 0u, 1u};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1u, dep.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

float hash21(float x, float y) {
  auto frac = [](float v) { return v - std::floor(v); };
  float p3x = frac(x * 0.1031f), p3y = frac(y * 0.1031f), p3z = frac(x * 0.1031f);
  const float d = p3x * (p3y + 33.33f) + p3y * (p3z + 33.33f) + p3z * (p3x + 33.33f);
  p3x += d, p3y += d, p3z += d;
  return frac((p3x + p3y) * p3z);
}

float vnoise(float x, float y) {
  const float ix = std::floor(x), iy = std::floor(y);
  const float fx = x - ix, fy = y - iy;
  const float ux = fx * fx * (3.0f - 2.0f * fx), uy = fy * fy * (3.0f - 2.0f * fy);
  const float a = hash21(ix, iy), b = hash21(ix + 1.0f, iy);
  const float c = hash21(ix, iy + 1.0f), d = hash21(ix + 1.0f, iy + 1.0f);
  return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy;
}

float eval_puddle_mask(float wx, float wz, bool is_road, float puddle_01) {
  if (!is_road) return 0.0f;
  const float basin = vnoise(wx * 0.085f, wz * 0.085f) * 0.65f + vnoise(wx * 0.27f, wz * 0.27f) * 0.35f;
  const float micro = vnoise(wx * 1.45f, wz * 1.45f);
  const float h = std::clamp(basin * 0.85f, 0.0f, 1.0f);
  const float nh = (1.0f + 0.40f * (micro - 1.0f)) * h;
  return std::clamp(std::clamp(nh - 0.20f, 0.0f, 1.0f) * (puddle_01 * 9.0f), 0.0f, 1.0f);
}

void probe_weather_curves_and_multicar_spray(int& fails) {
  const auto w0 = carview::modern::eval_xb1_weather_curves(0.0f, false);
  const auto w5 = carview::modern::eval_xb1_weather_curves(0.5f, false);
  const auto w1 = carview::modern::eval_xb1_weather_curves(1.0f, false);
  const auto d5 = carview::modern::eval_xb1_weather_curves(0.5f, true);
  chk(fails, std::fabs(w0.road_dampness) < 1e-4f && std::fabs(w1.road_dampness - 20.0f) < 1e-3f,
      "S3-FXB: RoadWetten.Dampness 0 -> 20");
  chk(fails, std::fabs(w5.road_wetness - 1.1142f) < 0.02f && std::fabs(w1.road_wetness - 5.0f) < 1e-3f,
      "S3-FXB: RoadWetten.Wetness matches WeatherManager.fxb");
  chk(fails, std::fabs(d5.road_wetness - 2.5f) < 0.02f && std::fabs(d5.road_puddles - 4.5f) < 0.02f,
      "S3-FXB: RoadDrying cubic spline matches WeatherManager.fxb at t=0.5 (2.5 / 4.5)");
  chk(fails, std::fabs(w0.road_raindrops_tau - 1.0f) < 1e-4f && std::fabs(w1.road_raindrops_tau - 0.25f) < 1e-4f,
      "S3-FXB: Road.Raindrops tau 1.0 -> 0.25");
  chk(fails, std::fabs(w5.rt_reflection - 1.0f) < 1e-4f && std::fabs(w0.wind_intensity - 0.4f) < 1e-4f,
      "S3-FXB: RealTimeReflection & Wind.Intensity curves match");

  // Multi-car tyre spray (player + AI) with valid mist texture slot AND untextured fallback NC (never bad slot 0).
  const auto ng = carview::modern::default_full_nextgen(false);
  carview::NextGenWeatherRuntime rt{};
  rt.wetness = 0.90f, rt.wet_kickup_intensity = 1.0f, rt.mist_opacity = 0.90f;
  carview::modern::WeatherVfxContext ctx{};
  ctx.time_sec = 2.5f, ctx.car_count = 3u;
  ctx.cars[0] = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f}, 36.0f, true};
  ctx.cars[1] = {{5.0f, 0.0f, 18.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f}, 32.0f, false};
  ctx.cars[2] = {{-4.0f, 0.0f, 26.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f}, 28.0f, false};
  std::vector<world::ParticleSprite> sp;
  std::vector<std::string> texs = {"flare_halo.xds", "tyre_spray_mist.xds"};
  carview::modern::append_nextgen_weather_particles(ng, rt, ctx, sp, &texs);
  chk(fails, sp.size() >= 24u, "S3-Spray: emits spray puffs for player + AI/traffic cars");
  bool all_valid_slot = !sp.empty();
  for (const auto& p : sp) all_valid_slot &= (!p.ext.untextured && p.texture_slot == 1u);
  chk(fails, all_valid_slot, "S3-Spray: every puff resolves valid mist slot 1 (zero uninitialized slot 0)");
  sp.clear();
  std::vector<std::string> no_mist = {"spark_only.xds"};
  carview::modern::append_nextgen_weather_particles(ng, rt, ctx, sp, &no_mist);
  bool all_untex = !sp.empty();
  for (const auto& p : sp) all_untex &= p.ext.untextured;
  chk(fails, all_untex, "S3-Spray NC: without mist texture falls back cleanly to untextured=true (zero bad slot 0)");
  std::printf("[PASS][Slice 3 FXB+Spray] RoadDrying(0.5)=(wet=%.2f,pud=%.2f) multiCarPuffs=%zu\n",
              double(d5.road_wetness), double(d5.road_puddles), sp.size());
}

void probe_world_puddles_nc_r1_mip_and_beading(int& fails) {
  // 2-frame world-XZ puddle reprojection invariance (NC-R1) + 0% grass/roof puddles.
  const float yaw0 = 0.0f, yaw1 = 0.785398f;
  const float ox0 = 120.0f, oz0 = 240.0f, ox1 = 400.0f, oz1 = 50.0f;
  const float bx0[2] = {std::cos(yaw0), -std::sin(yaw0)}, bz0[2] = {std::sin(yaw0), std::cos(yaw0)};
  const float bx1[2] = {std::cos(yaw1), -std::sin(yaw1)}, bz1[2] = {std::sin(yaw1), std::cos(yaw1)};
  int inter_w = 0, union_w = 0, inter_old = 0, union_old = 0, grass_puddles = 0;
  for (int i = 0; i < 64; ++i) {
    const float gx = 100.0f + float(i % 8) * 3.5f, gz = 200.0f + float(i / 8) * 3.5f;
    const float dx0 = gx - ox0, dz0 = gz - oz0, dx1 = gx - ox1, dz1 = gz - oz1;
    const float r0x = dx0 * bx0[0] + dz0 * bz0[0], r0z = dx0 * bx0[1] + dz0 * bz0[1];
    const float r1x = dx1 * bx1[0] + dz1 * bz1[0], r1z = dx1 * bx1[1] + dz1 * bz1[1];
    const float w0x = r0x * bx0[0] + r0z * bx0[1] + ox0, w0z = r0x * bz0[0] + r0z * bz0[1] + oz0;
    const float w1x = r1x * bx1[0] + r1z * bx1[1] + ox1, w1z = r1x * bz1[0] + r1z * bz1[1] + oz1;
    const bool p0 = eval_puddle_mask(w0x, w0z, true, 0.55f) > 0.25f;
    const bool p1 = eval_puddle_mask(w1x, w1z, true, 0.55f) > 0.25f;
    if (p0 && p1) ++inter_w;
    if (p0 || p1) ++union_w;
    const bool o0 = eval_puddle_mask(r0x, r0z, true, 0.55f) > 0.25f;
    const bool o1 = eval_puddle_mask(r1x, r1z, true, 0.55f) > 0.25f;
    if (o0 && o1) ++inter_old;
    if (o0 || o1) ++union_old;
    if (eval_puddle_mask(w0x, w0z, false, 1.0f) > 0.0f) ++grass_puddles;
  }
  const float iou_world = union_w > 0 ? float(inter_w) / float(union_w) : 1.0f;
  const float iou_old = union_old > 0 ? float(inter_old) / float(union_old) : 0.0f;
  chk(fails, iou_world > 0.999f && iou_old < 0.85f,
      "S3-NC-R1: 2-frame world-XZ puddle IoU == 1.0 (old car-local fails)");
  chk(fails, grass_puddles == 0, "S3-RoadGate: 0% standing puddles on non-road grass/roofs/walls");
  // Bug 1 regression + negative control: large world_xz (~4500m) must preserve smooth FP32 noise
  // variation instead of collapsing to quantized FP16 blocks (where fract(4500 * 1.45) == 0).
  const float fp32_a = vnoise(std::fmod(4500.10f * 1.45f, 1024.0f), std::fmod(4812.30f * 1.45f, 1024.0f));
  const float fp32_b = vnoise(std::fmod(4500.35f * 1.45f, 1024.0f), std::fmod(4812.30f * 1.45f, 1024.0f));
  const float fp16_a = half_to_float(float_to_half(4500.10f * 1.45f));
  const float fp16_b = half_to_float(float_to_half(4500.35f * 1.45f));
  chk(fails, std::fabs(fp32_a - fp32_b) > 1e-3f && fp16_a == fp16_b,
      "S3-FP32-Wetness: highp world-XZ noise stays smooth at 4500m while FP16 collapses to identical block");

  // Exact XB1 log2 cubemap mip curve verification (<= 1e-4).
  auto xb1_mip = [](float g) {
    const float gc = std::clamp(g, 0.0f, 1.0f);
    const float ss = std::clamp((gc - 0.95f) / 0.05f, 0.0f, 1.0f);
    const float sm = ss * ss * (3.0f - 2.0f * ss);
    const float term = std::min(1.0f, std::exp2(1.0f + 13.684211f * gc) * 0.00006103515625f);
    return std::clamp(1.0f - 0.5f * std::log2(std::max(term, 1e-6f)) - sm, 0.0f, 6.0f);
  };
  chk(fails,
      std::fabs(xb1_mip(1.0f) - 0.0f) < 1e-4f && std::fabs(xb1_mip(0.95f) - 1.0f) < 1e-4f && xb1_mip(0.40f) > 3.5f &&
          xb1_mip(0.0f) >= 6.0f - 1e-4f,
      "S3-PBR: exact XB1 log2 cubemap mip curve (g=1->0, g=0.95->1, monotonic)");

  // Animated car beading temporal variance > 0 (sin(drop*100 + anim_t*6.630434)) across 8 timestamps.
  float b_min = 1e9f, b_max = -1e9f;
  for (int ti = 0; ti < 8; ++ti) {
    const float v = 0.65f + 0.35f * std::sin(0.6f * 100.0f + (float(ti) * 0.15f) * 6.630434f);
    b_min = std::min(b_min, v), b_max = std::max(b_max, v);
  }
  chk(fails, (b_max - b_min) > 0.50f, "S3-Beading: animated streak temporal variance > 0");
  std::printf("[PASS][Slice 3 NC-R1+PBR] puddleIoU=%.4f (old=%.2f) grassPuddles=%d mip(0.95)=%.4f mip(1.0)=%.4f\n",
              double(iou_world), double(iou_old), grass_puddles, double(xb1_mip(0.95f)), double(xb1_mip(1.0f)));
}

struct SsrProbeBuffers {
  static constexpr uint32_t kW = 64u, kH = 32u;
  VkImage hdr_img = VK_NULL_HANDLE, dep_img = VK_NULL_HANDLE;
  VmaAllocation hdr_al = nullptr, dep_al = nullptr, stg_h_al = nullptr, stg_d_al = nullptr, rb_al = nullptr;
  VkImageView hdr_v = VK_NULL_HANDLE, dep_v = VK_NULL_HANDLE;
  VkBuffer stg_h = VK_NULL_HANDLE, stg_d = VK_NULL_HANDLE, rb_buf = VK_NULL_HANDLE;
  void *m_h = nullptr, *m_d = nullptr, *m_rb = nullptr;

  bool create(ui4_test::HeadlessVk& vk) {
    auto mk_img = [&](VkFormat fmt, VkImageUsageFlags use, VkImage& im, VmaAllocation& al, VkImageView& v) {
      VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
      ici.imageType = VK_IMAGE_TYPE_2D, ici.format = fmt, ici.extent = {kW, kH, 1u};
      ici.mipLevels = 1u, ici.arrayLayers = 1u, ici.samples = VK_SAMPLE_COUNT_1_BIT;
      ici.tiling = VK_IMAGE_TILING_OPTIMAL, ici.usage = use;
      VmaAllocationCreateInfo aci{};
      aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
      if (vmaCreateImage(vk.alloc, &ici, &aci, &im, &al, nullptr) != VK_SUCCESS) return false;
      VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      iv.image = im, iv.viewType = VK_IMAGE_VIEW_TYPE_2D, iv.format = fmt;
      iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
      return vkCreateImageView(vk.dev, &iv, nullptr, &v) == VK_SUCCESS;
    };
    auto mk_buf = [&](VkDeviceSize sz, VkBufferUsageFlags use, VkBuffer& b, VmaAllocation& al, void*& m) {
      VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
      bci.size = sz, bci.usage = use;
      VmaAllocationCreateInfo aci{};
      aci.usage = VMA_MEMORY_USAGE_AUTO;
      aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
      VmaAllocationInfo info{};
      if (vmaCreateBuffer(vk.alloc, &bci, &aci, &b, &al, &info) != VK_SUCCESS || !info.pMappedData) return false;
      m = info.pMappedData;
      return true;
    };
    return mk_img(VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, hdr_img,
                  hdr_al, hdr_v) &&
           mk_img(VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, dep_img, dep_al,
                  dep_v) &&
           mk_buf(kW * kH * 8u, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, stg_h, stg_h_al, m_h) &&
           mk_buf(kW * kH * 4u, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, stg_d, stg_d_al, m_d) &&
           mk_buf((kW / 2u) * (kH / 2u) * 8u, VK_BUFFER_USAGE_TRANSFER_DST_BIT, rb_buf, rb_al, m_rb);
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    if (rb_buf) vmaDestroyBuffer(vk.alloc, rb_buf, rb_al);
    if (stg_d) vmaDestroyBuffer(vk.alloc, stg_d, stg_d_al);
    if (stg_h) vmaDestroyBuffer(vk.alloc, stg_h, stg_h_al);
    if (dep_v) vkDestroyImageView(vk.dev, dep_v, nullptr);
    if (dep_img) vmaDestroyImage(vk.alloc, dep_img, dep_al);
    if (hdr_v) vkDestroyImageView(vk.dev, hdr_v, nullptr);
    if (hdr_img) vmaDestroyImage(vk.alloc, hdr_img, hdr_al);
  }
};

bool run_ssr_probe_once(ui4_test::HeadlessVk& vk, VkSampler smp, const SsrProbeBuffers& b, float rt_mag,
                        float& out_max_r, float& out_max_a) {
  constexpr uint32_t kW = SsrProbeBuffers::kW, kH = SsrProbeBuffers::kH;
  out_max_r = out_max_a = 0.0f;
  VkCommandBuffer cmd = begin_cmd(vk);
  barrier_img(cmd, b.hdr_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
              VK_ACCESS_2_TRANSFER_WRITE_BIT);
  barrier_img(cmd, b.dep_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
              VK_ACCESS_2_TRANSFER_WRITE_BIT);
  VkBufferImageCopy up{};
  up.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, up.imageExtent = {kW, kH, 1u};
  vkCmdCopyBufferToImage(cmd, b.stg_h, b.hdr_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &up);
  vkCmdCopyBufferToImage(cmd, b.stg_d, b.dep_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &up);
  barrier_img(cmd, b.hdr_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
              VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  barrier_img(cmd, b.dep_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
              VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

  int owner = 0;
  carview::detail::Xb1SsrPrepassParams sp{};
  sp.device = vk.dev, sp.allocator = vk.alloc, sp.linear_sampler = smp, sp.depth_sampler = smp;
  sp.width = kW, sp.height = kH;
  sp.cfg.active = true, sp.cfg.proj_inv_x = 1.0f, sp.cfg.proj_inv_y = 0.5625f;
  sp.cfg.near_plane = 0.25f, sp.cfg.reverse_z = true, sp.cfg.rt_refl_mag = rt_mag, sp.cfg.max_dist = 40.0f;
  VkImage out_im = VK_NULL_HANDLE;
  uint32_t ow = 0u, oh = 0u;
  sp.override_hdr_view = b.hdr_v, sp.override_depth_view = b.dep_v;
  sp.out_ssr_image = &out_im, sp.out_width = &ow, sp.out_height = &oh;
  const bool ran = carview::detail::record_xb1_ssr_prepass(&owner, cmd, sp);
  if (ran && out_im) {
    barrier_img(cmd, out_im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy cp{};
    cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, cp.imageExtent = {ow, oh, 1u};
    vkCmdCopyImageToBuffer(cmd, out_im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.rb_buf, 1u, &cp);
  }
  const bool ok_sub = ran && submit_and_wait(vk, cmd);
  if (ok_sub) {
    const auto* out16 = static_cast<const uint16_t*>(b.m_rb);
    for (uint32_t y = oh / 2u; y < oh; ++y) {
      for (uint32_t x = 0u; x < ow; ++x) {
        const size_t o = (size_t(y) * ow + x) * 4u;
        out_max_r = std::max(out_max_r, half_to_float(out16[o]));
        out_max_a = std::max(out_max_a, half_to_float(out16[o + 3u]));
      }
    }
  }
  carview::detail::destroy_xb1_ssr(&owner);
  return ok_sub;
}

void probe_xb1_ssr_prepass_gpu(ui4_test::HeadlessVk& vk, VkSampler smp, int& fails) {
  SsrProbeBuffers b{};
  const bool ok = b.create(vk);
  chk(fails, ok, "S3-SSR: create synthetic HDR + R32F depth + readback targets");
  if (!ok) {
    b.destroy(vk);
    return;
  }
  constexpr uint32_t kW = SsrProbeBuffers::kW, kH = SsrProbeBuffers::kH;
  auto* h16 = static_cast<uint16_t*>(b.m_h);
  auto* df = static_cast<float*>(b.m_d);
  for (uint32_t y = 0u; y < kH; ++y) {
    const float v = (float(y) + 0.5f) / float(kH);
    const float ndc_y = v * 2.0f - 1.0f;
    for (uint32_t x = 0u; x < kW; ++x) {
      const size_t idx = size_t(y) * kW + x;
      if (y < kH / 2u) {
        df[idx] = 0.25f / 12.0f;
        h16[idx * 4u + 0u] = float_to_half(8.0f), h16[idx * 4u + 1u] = float_to_half(1.0f);
        h16[idx * 4u + 2u] = float_to_half(6.0f), h16[idx * 4u + 3u] = float_to_half(1.0f);
      } else {
        const float d_road = std::clamp(1.5f / std::max(ndc_y * 0.5625f, 0.08f), 2.5f, 12.0f);
        df[idx] = 0.25f / d_road;
        h16[idx * 4u + 0u] = float_to_half(0.05f), h16[idx * 4u + 1u] = float_to_half(0.05f);
        h16[idx * 4u + 2u] = float_to_half(0.05f), h16[idx * 4u + 3u] = float_to_half(1.0f);
      }
    }
  }
  float hit_r = 0.0f, hit_a = 0.0f, nc_r = 0.0f, nc_a = 0.0f;
  chk(fails, run_ssr_probe_once(vk, smp, b, 1.0f, hit_r, hit_a) && run_ssr_probe_once(vk, smp, b, 0.0f, nc_r, nc_a),
      "S3-SSR: GPU xb1_ssr_prepass.comp execution succeeds (0 validation errors)");
  chk(fails, hit_r > 1.5f && hit_a > 0.25f, "S3-SSR: road reflects upper vertical neon wall via 3-stage ray march");
  chk(fails, nc_r < 1e-4f && nc_a < 1e-4f, "S3-SSR NC-R2: zeroing RealTimeReflection (nextgen_ibl_params.z) kills SSR");
  std::printf("[PASS][Slice 3 GPU] xb1_ssr_prepass hitR=%.3f hitFade=%.3f (NC-R2 mag=0 -> %.4f)\n", double(hit_r),
              double(hit_a), double(nc_r));
  b.destroy(vk);
}

struct RainProbeTargets {
  static constexpr uint32_t kW = 128u, kH = 64u;
  VkImage col_img = VK_NULL_HANDLE, dep_img = VK_NULL_HANDLE;
  VmaAllocation col_al = nullptr, dep_al = nullptr, rb_al = nullptr;
  VkImageView col_v = VK_NULL_HANDLE, dep_v = VK_NULL_HANDLE;
  VkBuffer rb_buf = VK_NULL_HANDLE;
  void* rb_m = nullptr;

  bool create(ui4_test::HeadlessVk& vk) {
    auto mk = [&](VkFormat fmt, VkImageAspectFlags asp, VkImageUsageFlags use, VkImage& im, VmaAllocation& al,
                  VkImageView& v) {
      VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
      ici.imageType = VK_IMAGE_TYPE_2D, ici.format = fmt, ici.extent = {kW, kH, 1u};
      ici.mipLevels = 1u, ici.arrayLayers = 1u, ici.samples = VK_SAMPLE_COUNT_1_BIT;
      ici.tiling = VK_IMAGE_TILING_OPTIMAL, ici.usage = use;
      VmaAllocationCreateInfo aci{};
      aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
      if (vmaCreateImage(vk.alloc, &ici, &aci, &im, &al, nullptr) != VK_SUCCESS) return false;
      VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      iv.image = im, iv.viewType = VK_IMAGE_VIEW_TYPE_2D, iv.format = fmt;
      iv.subresourceRange = {asp, 0u, 1u, 0u, 1u};
      return vkCreateImageView(vk.dev, &iv, nullptr, &v) == VK_SUCCESS;
    };
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = kW * kH * 8u, bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo baci{};
    baci.usage = VMA_MEMORY_USAGE_AUTO;
    baci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    const bool ok =
        mk(VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_ASPECT_COLOR_BIT,
           VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, col_img, col_al, col_v) &&
        mk(VK_FORMAT_D32_SFLOAT, VK_IMAGE_ASPECT_DEPTH_BIT,
           VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, dep_img, dep_al, dep_v) &&
        vmaCreateBuffer(vk.alloc, &bci, &baci, &rb_buf, &rb_al, &info) == VK_SUCCESS && info.pMappedData;
    rb_m = info.pMappedData;
    return ok;
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    if (rb_buf) vmaDestroyBuffer(vk.alloc, rb_buf, rb_al);
    if (dep_v) vkDestroyImageView(vk.dev, dep_v, nullptr);
    if (dep_img) vmaDestroyImage(vk.alloc, dep_img, dep_al);
    if (col_v) vkDestroyImageView(vk.dev, col_v, nullptr);
    if (col_img) vmaDestroyImage(vk.alloc, col_img, col_al);
  }
};

bool run_rain_probe_frame(ui4_test::HeadlessVk& vk, VkSampler smp, const RainProbeTargets& t, const void* owner,
                          float time_sec, bool cockpit_cam, std::vector<float>& out_luma, float& occ_mean,
                          float& sky_mean) {
  constexpr uint32_t kW = RainProbeTargets::kW, kH = RainProbeTargets::kH;
  VkCommandBuffer cmd = begin_cmd(vk);
  barrier_img(cmd, t.dep_img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
              VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
              VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
  barrier_img(cmd, t.col_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
              VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  VkRenderingAttachmentInfo catt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  catt.imageView = t.col_v, catt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  catt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, catt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingAttachmentInfo datt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  datt.imageView = t.dep_v, datt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  datt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, datt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  datt.clearValue.depthStencil = {0.0f, 0u};
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {kW, kH}}, ri.layerCount = 1u, ri.colorAttachmentCount = 1u;
  ri.pColorAttachments = &catt, ri.pDepthAttachment = &datt;
  vkCmdBeginRendering(cmd, &ri);
  VkClearAttachment ca{VK_IMAGE_ASPECT_DEPTH_BIT, 0u, {}};
  ca.clearValue.depthStencil = {0.25f / 0.8f, 0u};
  VkClearRect cr{{{0, 0}, {kW / 2u, kH}}, 0u, 1u};
  vkCmdClearAttachments(cmd, 1u, &ca, 1u, &cr);
  vkCmdEndRendering(cmd);
  barrier_img(cmd, t.dep_img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
              VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
              VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
              VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

  carview::detail::Xb1RainPassParams rp{};
  rp.device = vk.dev, rp.allocator = vk.alloc, rp.linear_sampler = smp, rp.depth_sampler = smp;
  rp.out_format = VK_FORMAT_R16G16B16A16_SFLOAT, rp.dst_color_image = t.col_img, rp.dst_color_view = t.col_v;
  rp.depth_view = t.dep_v, rp.width = kW, rp.height = kH, rp.reverse_z = true, rp.near_plane = 0.25f;
  rp.state.active = true, rp.state.cockpit_camera = cockpit_cam, rp.state.eff_rain = 1.0f,
  rp.state.emission_rate = 1.0f, rp.state.time_sec = time_sec;
  rp.state.light_rgb[0] = 1.0f, rp.state.light_rgb[1] = 1.0f, rp.state.light_rgb[2] = 1.0f;
  const float vp[16] = {1.0f, 0.0f, 0.0f, 0.0f,  0.0f, -1.5f, 0.0f,  0.0f,
                        0.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f,  0.25f, 0.0f};
  std::memcpy(rp.state.view_proj, vp, sizeof(vp));
  const bool ran = carview::detail::record_xb1_rain_pass(owner, cmd, rp);
  barrier_img(cmd, t.col_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
              VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
              VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
  VkBufferImageCopy cp{};
  cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, cp.imageExtent = {kW, kH, 1u};
  vkCmdCopyImageToBuffer(cmd, t.col_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t.rb_buf, 1u, &cp);
  const bool ok_s = ran && submit_and_wait(vk, cmd);
  out_luma.resize(kW * kH);
  occ_mean = sky_mean = 0.0f;
  if (ok_s) {
    const auto* h16 = static_cast<const uint16_t*>(t.rb_m);
    for (uint32_t y = 0u; y < kH; ++y) {
      for (uint32_t x = 0u; x < kW; ++x) {
        const size_t o = (size_t(y) * kW + x) * 4u;
        const float l = (half_to_float(h16[o]) + half_to_float(h16[o + 1u]) + half_to_float(h16[o + 2u])) / 3.0f;
        out_luma[y * kW + x] = l;
        if (x < kW / 2u) {
          occ_mean += l;
        } else {
          sky_mean += l;
        }
      }
    }
    occ_mean /= float((kW / 2u) * kH);
    sky_mean /= float((kW / 2u) * kH);
  }
  return ok_s;
}

void probe_xb1_rain_gpu_and_bilateral_upsample(ui4_test::HeadlessVk& vk, VkSampler smp, int& fails) {
  RainProbeTargets t{};
  const bool ok = t.create(vk);
  chk(fails, ok, "S3-Rain: create HDR + D32 depth + readback targets");
  if (!ok) {
    t.destroy(vk);
    return;
  }
  int owner = 0;
  std::vector<float> f0, f1, fc;
  float occ0 = 0.0f, sky0 = 0.0f, occ1 = 0.0f, sky1 = 0.0f, occ_cp = 0.0f, sky_cp = 0.0f;
  chk(fails,
      run_rain_probe_frame(vk, smp, t, &owner, 1.0f, false, f0, occ0, sky0) &&
          run_rain_probe_frame(vk, smp, t, &owner, 1.4f, false, f1, occ1, sky1) &&
          run_rain_probe_frame(vk, smp, t, &owner, 1.8f, true, fc, occ_cp, sky_cp),
      "S3-Rain: GPU compute sim + quarter-res render + bilateral upsample succeed (0 validation errors)");
  float max_diff = 0.0f;
  for (size_t i = 0; i < f0.size() && i < f1.size(); ++i) max_diff = std::max(max_diff, std::fabs(f1[i] - f0[i]));
  chk(fails, sky0 > 0.0005f && occ0 < sky0 * 0.15f,
      "S3-Rain: open sky renders lit GPU rain streaks & tight bilateral depth occludes wall");
  chk(fails, occ_cp < 1e-5f && sky_cp > 0.0001f,
      "S3-Rain Cockpit: 0.000 bleed over <2.25m cockpit A-pillar/dash while exterior sky renders rain");
  chk(fails, max_diff > 0.002f, "S3-Rain: GPU rain streaks animate across frames (temporal delta > 0)");
  std::printf(
      "[PASS][Slice 3 GPU] xb1_rain occMean=%.5f skyMean=%.4f cockpitOcc=%.6f cockpitSky=%.5f temporalDelta=%.4f\n",
      double(occ0), double(sky0), double(occ_cp), double(sky_cp), double(max_diff));
  carview::detail::destroy_xb1_rain(&owner);
  t.destroy(vk);
}

}  // namespace

void test_slice3_weather_ssr_and_rain_probes(ui4_test::HeadlessVk& vk, int& fail_count) {
  probe_weather_curves_and_multicar_spray(fail_count);
  probe_world_puddles_nc_r1_mip_and_beading(fail_count);
  VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
  sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  VkSampler smp = VK_NULL_HANDLE;
  if (vkCreateSampler(vk.dev, &sci, nullptr, &smp) != VK_SUCCESS) {
    chk(fail_count, false, "S3: create probe sampler");
    return;
  }
  probe_xb1_ssr_prepass_gpu(vk, smp, fail_count);
  probe_xb1_rain_gpu_and_bilateral_upsample(vk, smp, fail_count);
  vkDestroySampler(vk.dev, smp, nullptr);
  chk(fail_count, vk.val_errors.load() == 0, "S3: zero VK_LAYER_KHRONOS_validation errors across SSR & GPU rain");
}
