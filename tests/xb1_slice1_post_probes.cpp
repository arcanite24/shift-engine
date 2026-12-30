// Slice 1 XB1 Post Pipeline Vulkan GPU Probes:
// 1. xb1_lut8_composite.comp.spv (blob_188 8-LUT 3D colour-grading CS vs CPU trilinear ref)
// 2. xb1_bloom_{extract,blur15,large}.comp.spv (dual-band hue-capped bloom + single exposure + persistence)
// 3. Explicit Main vs Cockpit adaptive exposure curves & camera state isolation (NC-R7)
#include <volk.h>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <vk_mem_alloc.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "render/tonemap_msaa_pass.h"
#include "render/xb1_bloom_pass.h"
#include "render/xb1_lut8_grading_pass.h"
#include "ui4_ff_test_vk.h"

namespace {

uint16_t float_to_half(float f) {
  uint32_t bits = 0u;
  std::memcpy(&bits, &f, sizeof(bits));
  const uint32_t sign = (bits >> 16) & 0x8000u;
  const int32_t exp = int32_t((bits >> 23) & 0xFFu) - 127;
  uint32_t mant = bits & 0x007FFFFFu;
  if (exp > 15) return uint16_t(sign | 0x7C00u);
  if (exp < -14) return uint16_t(sign);
  return uint16_t(sign | (uint32_t(exp + 15) << 10) | (mant >> 13));
}

float half_to_float(uint16_t h) {
  const uint32_t sign = uint32_t(h & 0x8000u) << 16;
  const uint32_t exp = (h >> 10) & 0x1Fu;
  const uint32_t mant = h & 0x03FFu;
  uint32_t bits = 0u;
  if (exp == 0u) {
    if (mant == 0u) {
      bits = sign;
    } else {
      uint32_t m = mant;
      int32_t e = -14;
      while ((m & 0x0400u) == 0u) {
        m <<= 1;
        --e;
      }
      bits = sign | (uint32_t(e + 127) << 23) | ((m & 0x03FFu) << 13);
    }
  } else if (exp == 31u) {
    bits = sign | 0x7F800000u | (mant << 13);
  } else {
    bits = sign | ((exp + 112u) << 23) | (mant << 13);
  }
  float out = 0.0f;
  std::memcpy(&out, &bits, sizeof(out));
  return out;
}

void barrier_img(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l,
                 VkPipelineStageFlags2 src_s, VkAccessFlags2 src_a, VkPipelineStageFlags2 dst_s, VkAccessFlags2 dst_a) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = src_s;
  b.srcAccessMask = src_a;
  b.dstStageMask = dst_s;
  b.dstAccessMask = dst_a;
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

bool submit_and_wait(ui4_test::HeadlessVk& vk, VkCommandBuffer cmd) {
  vkEndCommandBuffer(cmd);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u;
  si.pCommandBuffers = &cmd;
  const VkResult r = vkQueueSubmit(vk.queue, 1u, &si, VK_NULL_HANDLE);
  vkQueueWaitIdle(vk.queue);
  vkFreeCommandBuffers(vk.dev, vk.pool, 1u, &cmd);
  return r == VK_SUCCESS;
}

VkCommandBuffer begin_cmd(ui4_test::HeadlessVk& vk) {
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = vk.pool;
  ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount = 1u;
  if (vkAllocateCommandBuffers(vk.dev, &ai, &cmd) != VK_SUCCESS) return VK_NULL_HANDLE;
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &bi);
  return cmd;
}

struct HostBuf {
  VkBuffer buf = VK_NULL_HANDLE;
  VmaAllocation alloc = nullptr;
  void* mapped = nullptr;
  bool create(VmaAllocator a, VkDeviceSize sz, VkBufferUsageFlags usage) {
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = sz;
    bci.usage = usage;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    if (vmaCreateBuffer(a, &bci, &aci, &buf, &alloc, &info) != VK_SUCCESS) return false;
    mapped = info.pMappedData;
    return mapped != nullptr;
  }
  void destroy(VmaAllocator a) {
    if (buf) vmaDestroyBuffer(a, buf, alloc);
    *this = {};
  }
};

void chk(int& fails, bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++fails;
  }
}

std::array<std::vector<uint8_t>, 8> make_distinct_lut8_bank() {
  constexpr uint32_t kN = 16u;
  constexpr size_t kBytes = kN * kN * kN * 4u;
  static constexpr float kTint[8][3] = {
      {1.00f, 1.00f, 1.00f}, {0.82f, 0.96f, 1.00f}, {1.00f, 0.88f, 0.74f}, {0.72f, 0.86f, 0.94f},
      {0.48f, 0.62f, 0.92f}, {0.38f, 0.56f, 0.88f}, {0.64f, 0.52f, 0.80f}, {0.34f, 0.48f, 0.78f},
  };
  static constexpr float kBias[8][3] = {
      {0.00f, 0.00f, 0.00f}, {0.02f, 0.04f, 0.08f}, {0.06f, 0.02f, 0.00f}, {0.03f, 0.05f, 0.09f},
      {0.01f, 0.02f, 0.07f}, {0.02f, 0.04f, 0.11f}, {0.05f, 0.01f, 0.08f}, {0.01f, 0.03f, 0.12f},
  };
  std::array<std::vector<uint8_t>, 8> bank{};
  for (size_t s = 0u; s < 8u; ++s) {
    bank[s].resize(kBytes, 255u);
    for (uint32_t b = 0u; b < kN; ++b) {
      for (uint32_t g = 0u; g < kN; ++g) {
        for (uint32_t r = 0u; r < kN; ++r) {
          const size_t o = ((size_t(b) * kN + g) * kN + r) * 4u;
          const float u[3] = {float(r) / 15.0f, float(g) / 15.0f, float(b) / 15.0f};
          for (int c = 0; c < 3; ++c) {
            const float v = std::clamp(u[c] * kTint[s][c] + kBias[s][c], 0.0f, 1.0f);
            bank[s][o + size_t(c)] = uint8_t(std::lround(v * 255.0f));
          }
        }
      }
    }
  }
  return bank;
}

std::vector<uint8_t> eval_xb1_lut8_trilinear_ref(const std::array<std::vector<uint8_t>, 8>& bank, float zone_blend,
                                                 float weather_blend, float night_blend) {
  constexpr size_t kTexels = 16u * 16u * 16u;
  std::vector<uint8_t> out(kTexels * 4u, 255u);
  const float zw = std::clamp(zone_blend, 0.0f, 1.0f);
  const float ww = std::clamp(weather_blend, 0.0f, 1.0f);
  const float nw = std::clamp(night_blend, 0.0f, 1.0f);
  auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
  for (size_t i = 0u; i < kTexels; ++i) {
    for (size_t c = 0u; c < 3u; ++c) {
      const size_t o = i * 4u + c;
      auto s = [&](size_t slot) { return float(bank[slot][o]) / 255.0f; };
      const float day = lerp(lerp(s(0), s(1), ww), lerp(s(2), s(3), ww), zw);
      const float ngt = lerp(lerp(s(4), s(5), ww), lerp(s(6), s(7), ww), zw);
      out[o] = uint8_t(std::lround(std::clamp(lerp(day, ngt, nw), 0.0f, 1.0f) * 255.0f));
    }
    out[i * 4u + 3u] = 255u;
  }
  return out;
}

void probe_xb1_lut8_compute(ui4_test::HeadlessVk& vk, VkSampler smp, int& fails) {
  constexpr uint32_t kN = 16u;
  constexpr size_t kBytes = kN * kN * kN * 4u;
  VkImage dst_img = VK_NULL_HANDLE;
  VmaAllocation dst_alloc = nullptr;
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_3D;
  ici.format = VK_FORMAT_R8G8B8A8_UNORM;
  ici.extent = {kN, kN, kN};
  ici.mipLevels = 1u;
  ici.arrayLayers = 1u;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  chk(fails, vmaCreateImage(vk.alloc, &ici, &aci, &dst_img, &dst_alloc, nullptr) == VK_SUCCESS,
      "S1-LUT8: create 16^3 destination 3D image");

  HostBuf rb{};
  chk(fails, rb.create(vk.alloc, kBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT), "S1-LUT8: create readback buffer");
  if (!dst_img || !rb.buf) return;

  int owner_tag = 0;
  const auto* owner = reinterpret_cast<const carview::Renderer*>(&owner_tag);
  const auto bank = make_distinct_lut8_bank();
  carview::detail::set_xb1_lut8_bank(owner, bank);

  constexpr float kCases[3][3] = {{0.0f, 0.0f, 0.0f}, {0.35f, 0.72f, 0.41f}, {1.0f, 1.0f, 1.0f}};
  uint32_t worst_err = 0u;
  std::vector<uint8_t> mid_gpu(kBytes, 0u);
  for (int ci = 0; ci < 3; ++ci) {
    VkCommandBuffer cmd = begin_cmd(vk);
    carview::detail::Xb1Lut8Params lp{vk.dev, vk.alloc, VK_NULL_HANDLE, smp,           dst_img,
                                      kN,     ci == 0,  kCases[ci][0],  kCases[ci][1], kCases[ci][2]};
    const bool ok = carview::detail::record_xb1_lut8_grading(owner, cmd, lp);
    barrier_img(cmd, dst_img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy cp{};
    cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
    cp.imageExtent = {kN, kN, kN};
    vkCmdCopyImageToBuffer(cmd, dst_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buf, 1u, &cp);
    barrier_img(cmd, dst_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    chk(fails, ok && submit_and_wait(vk, cmd), "S1-LUT8: GPU dispatch & readback succeeds");

    const std::vector<uint8_t> ref = eval_xb1_lut8_trilinear_ref(bank, kCases[ci][0], kCases[ci][1], kCases[ci][2]);
    const auto* gpu = static_cast<const uint8_t*>(rb.mapped);
    if (ci == 1) std::memcpy(mid_gpu.data(), gpu, kBytes);
    for (size_t i = 0u; i < kBytes; ++i) {
      const uint32_t d = uint32_t(std::abs(int(gpu[i]) - int(ref[i])));
      if (d > worst_err) worst_err = d;
    }
  }
  chk(fails, worst_err <= 1u, "S1-LUT8: GPU 8-LUT trilinear CS matches CPU reference within <= 1/255");
  // Negative control: mismatched weather_blend must diverge clearly from GPU output.
  const std::vector<uint8_t> wrong_ref = eval_xb1_lut8_trilinear_ref(bank, 0.35f, 0.0f, 0.41f);
  uint32_t nc_diff = 0u;
  for (size_t i = 0u; i < kBytes; ++i) {
    nc_diff = std::max(nc_diff, uint32_t(std::abs(int(mid_gpu[i]) - int(wrong_ref[i]))));
  }
  chk(fails, nc_diff >= 10u, "S1-LUT8 NC: weather_blend perturbation diverges by >= 10 LSBs");
  std::printf("[PASS][Slice 1 GPU] xb1_lut8_composite.comp.spv max_abs_err=%u/255 (NC diff=%u/255)\n", worst_err,
              nc_diff);

  // Default-bank Wet-Day dark-shadow preservation probe (Bug 4c): perceptual S-curve LUT must not
  // clip low linear cockpit shadows (texel (1,1,1) = 1/15) toward zero while keeping (0,0,0) == 0.
  int def_owner_tag = 0;
  const auto* def_owner = reinterpret_cast<const carview::Renderer*>(&def_owner_tag);
  {
    VkCommandBuffer cmd = begin_cmd(vk);
    carview::detail::Xb1Lut8Params lp{vk.dev, vk.alloc, VK_NULL_HANDLE, smp, dst_img, kN, false, 0.0f, 1.0f, 0.0f};
    const bool ok = carview::detail::record_xb1_lut8_grading(def_owner, cmd, lp);
    barrier_img(cmd, dst_img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy cp{};
    cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
    cp.imageExtent = {kN, kN, kN};
    vkCmdCopyImageToBuffer(cmd, dst_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buf, 1u, &cp);
    barrier_img(cmd, dst_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    chk(fails, ok && submit_and_wait(vk, cmd), "S1-LUT8: default Wet-Day bank GPU dispatch succeeds");
    const auto* gpu = static_cast<const uint8_t*>(rb.mapped);
    const size_t t111 = ((1u * kN + 1u) * kN + 1u) * 4u;
    chk(fails, gpu[0] == 0u && gpu[1] == 0u && gpu[2] == 0u, "S1-LUT8: default Wet-Day black point stays exact 0");
    chk(fails, gpu[t111] >= 13u && gpu[t111 + 1u] >= 13u && gpu[t111 + 2u] >= 13u,
        "S1-LUT8: default Wet-Day preserves dark linear shadow texel (1,1,1) >= 13/255 (no black-toe crush)");
  }
  carview::detail::destroy_xb1_lut8(def_owner);
  carview::detail::destroy_xb1_lut8(owner);
  rb.destroy(vk.alloc);
  vmaDestroyImage(vk.alloc, dst_img, dst_alloc);
}

struct BloomProbeCtx {
  VkImage hdr_img = VK_NULL_HANDLE;
  VmaAllocation hdr_alloc = nullptr;
  VkImageView hdr_view = VK_NULL_HANDLE;
  VkImage lum_img = VK_NULL_HANDLE;
  VmaAllocation lum_alloc = nullptr;
  VkImageView lum_view = VK_NULL_HANDLE;
  VkImage dst_img = VK_NULL_HANDLE;
  VmaAllocation dst_alloc = nullptr;
  HostBuf upload{};
  HostBuf readback{};

  bool create(ui4_test::HeadlessVk& vk, uint32_t rw, uint32_t rh, uint32_t dw, uint32_t dh) {
    auto mk = [&](uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags use, VkImage& img, VmaAllocation& al,
                  VkImageView* view) {
      VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
      ici.imageType = VK_IMAGE_TYPE_2D;
      ici.format = fmt;
      ici.extent = {w, h, 1u};
      ici.mipLevels = 1u;
      ici.arrayLayers = 1u;
      ici.samples = VK_SAMPLE_COUNT_1_BIT;
      ici.tiling = VK_IMAGE_TILING_OPTIMAL;
      ici.usage = use;
      VmaAllocationCreateInfo aci{};
      aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
      if (vmaCreateImage(vk.alloc, &ici, &aci, &img, &al, nullptr) != VK_SUCCESS) return false;
      if (!view) return true;
      VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      iv.image = img;
      iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
      iv.format = fmt;
      iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
      return vkCreateImageView(vk.dev, &iv, nullptr, view) == VK_SUCCESS;
    };
    const VkFormat f16 = VK_FORMAT_R16G16B16A16_SFLOAT;
    if (!mk(rw, rh, f16, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, hdr_img, hdr_alloc, &hdr_view))
      return false;
    if (!mk(1u, 1u, VK_FORMAT_R16G16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, lum_img,
            lum_alloc, &lum_view))
      return false;
    if (!mk(dw, dh, f16, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
            dst_img, dst_alloc, nullptr))
      return false;
    return upload.create(vk.alloc, VkDeviceSize(rw) * rh * 8u, VK_BUFFER_USAGE_TRANSFER_SRC_BIT) &&
           readback.create(vk.alloc, VkDeviceSize(dw) * dh * 8u, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    readback.destroy(vk.alloc);
    upload.destroy(vk.alloc);
    if (dst_img) vmaDestroyImage(vk.alloc, dst_img, dst_alloc);
    if (lum_view) vkDestroyImageView(vk.dev, lum_view, nullptr);
    if (lum_img) vmaDestroyImage(vk.alloc, lum_img, lum_alloc);
    if (hdr_view) vkDestroyImageView(vk.dev, hdr_view, nullptr);
    if (hdr_img) vmaDestroyImage(vk.alloc, hdr_img, hdr_alloc);
    *this = {};
  }
};

void fill_uniform_hdr(void* mapped, uint32_t w, uint32_t h, float r, float g, float b) {
  auto* p = static_cast<uint16_t*>(mapped);
  const uint16_t hr = float_to_half(r);
  const uint16_t hg = float_to_half(g);
  const uint16_t hb = float_to_half(b);
  const uint16_t ha = float_to_half(1.0f);
  const size_t n = size_t(w) * h;
  for (size_t i = 0u; i < n; ++i) {
    p[i * 4u + 0u] = hr;
    p[i * 4u + 1u] = hg;
    p[i * 4u + 2u] = hb;
    p[i * 4u + 3u] = ha;
  }
}

bool run_bloom_uniform(ui4_test::HeadlessVk& vk, const carview::Renderer* owner, VkSampler smp, BloomProbeCtx& c,
                       uint32_t slot, const float rgb[3], float exposure, float persist_decay, float out_rgb[3]) {
  constexpr uint32_t kRw = 64u, kRh = 64u, kDw = 32u, kDh = 32u;
  fill_uniform_hdr(c.upload.mapped, kRw, kRh, rgb[0], rgb[1], rgb[2]);
  VkCommandBuffer cmd = begin_cmd(vk);
  barrier_img(cmd, c.hdr_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE,
              0u, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
  VkBufferImageCopy up{};
  up.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  up.imageExtent = {kRw, kRh, 1u};
  vkCmdCopyBufferToImage(cmd, c.upload.buf, c.hdr_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &up);
  barrier_img(cmd, c.hdr_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  barrier_img(cmd, c.lum_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

  carview::detail::Xb1BloomParams bp{};
  bp.device = vk.dev;
  bp.allocator = vk.alloc;
  bp.sampler = smp;
  bp.hdr_view = c.hdr_view;
  bp.lum_adapt_view = c.lum_view;
  bp.dst_bloom_image = c.dst_img;
  bp.dst_bloom_w = kDw;
  bp.dst_bloom_h = kDh;
  bp.render_w = kRw;
  bp.render_h = kRh;
  bp.frame_slot = slot;
  bp.exposure = exposure;
  bp.auto_exposure = false;
  bp.persist_decay = persist_decay;
  const bool ok = carview::detail::record_xb1_dual_band_bloom(owner, cmd, bp);

  barrier_img(cmd, c.dst_img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
              VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
              VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
  VkBufferImageCopy dn{};
  dn.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  dn.imageExtent = {kDw, kDh, 1u};
  vkCmdCopyImageToBuffer(cmd, c.dst_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, c.readback.buf, 1u, &dn);
  if (!ok || !submit_and_wait(vk, cmd)) return false;

  const auto* h16 = static_cast<const uint16_t*>(c.readback.mapped);
  const size_t o = (size_t(kDh / 2u) * kDw + (kDw / 2u)) * 4u;
  for (int ch = 0; ch < 3; ++ch) out_rgb[ch] = half_to_float(h16[o + size_t(ch)]);
  return true;
}

void probe_xb1_dual_band_bloom(ui4_test::HeadlessVk& vk, VkSampler smp, int& fails) {
  BloomProbeCtx ctx{};
  chk(fails, ctx.create(vk, 64u, 64u, 32u, 32u), "S1-Bloom: create 64x64 HDR + 32x32 bloom targets");
  if (!ctx.hdr_img) return;
  int owner_tag = 0;
  const auto* owner = reinterpret_cast<const carview::Renderer*>(&owner_tag);

  const float c_dim[3] = {0.4f, 0.4f, 0.4f};
  const float c_med[3] = {2.2f, 2.2f, 2.2f};
  const float c_sun[3] = {12.0f, 12.0f, 12.0f};
  const float c_red[3] = {20.0f, 2.0f, 1.0f};
  const float c_blk[3] = {0.0f, 0.0f, 0.0f};
  float o_dim[3]{}, o_dim2[3]{}, o_med[3]{}, o_sun[3]{}, o_red[3]{}, o_per[3]{};

  // 1. Below SmallCutoff=0.9 at 1x and 2x linear exposure (proves exposure applied strictly ONCE).
  chk(fails, run_bloom_uniform(vk, owner, smp, ctx, 0u, c_dim, 1.0f, 0.0f, o_dim), "S1-Bloom: dim 1x GPU dispatch");
  chk(fails, o_dim[0] < 1e-4f, "S1-Bloom: dim 0.4 below SmallCutoff=0.9 emits exact zero");
  chk(fails, run_bloom_uniform(vk, owner, smp, ctx, 1u, c_dim, 2.0f, 0.0f, o_dim2), "S1-Bloom: dim 2x GPU dispatch");
  chk(fails, o_dim2[0] < 1e-4f, "S1-Bloom: exposure=2x applied strictly ONCE (0.4*2=0.8 stays below 0.9)");

  // 2. Small band only (luma=2.2 -> excess=1.3 -> SmallCap=1.0 -> *SmallScale(0.6) = 0.600).
  chk(fails, run_bloom_uniform(vk, owner, smp, ctx, 2u, c_med, 1.0f, 0.0f, o_med), "S1-Bloom: medium GPU dispatch");
  chk(fails, std::fabs(o_med[0] - 0.60f) < 0.03f, "S1-Bloom: Small band caps at SmallCap=1.0 * SmallScale=0.6 (0.60)");

  // 3. Dual-band saturated red (20,2,1): preserves exact 20:2:1 hue ratio across Small+Large caps!
  chk(fails, run_bloom_uniform(vk, owner, smp, ctx, 0u, c_red, 1.0f, 0.0f, o_red), "S1-Bloom: red GPU dispatch");
  chk(fails,
      o_red[0] > 2.5f && std::fabs(o_red[0] / std::max(o_red[1], 1e-4f) - 10.0f) < 0.3f &&
          std::fabs(o_red[1] / std::max(o_red[2], 1e-4f) - 2.0f) < 0.1f,
      "S1-Bloom: saturated red (20,2,1) preserves exact 20:2:1 hue ratio under peak cap");

  // 4. Dual-band bright white (12.0 -> Small 1.0*0.6 + Large 4.0*1.7 = 7.400) + temporal persistence.
  chk(fails, run_bloom_uniform(vk, owner, smp, ctx, 1u, c_sun, 1.0f, 0.0f, o_sun), "S1-Bloom: sun GPU dispatch");
  chk(fails, std::fabs(o_sun[0] - 7.40f) < 0.15f,
      "S1-Bloom: Small(1.0*0.6) + Large(4.0*1.7) combines to analytic 7.40");
  chk(fails, run_bloom_uniform(vk, owner, smp, ctx, 2u, c_blk, 1.0f, 0.5f, o_per), "S1-Bloom: persist GPU dispatch");
  chk(fails, o_per[0] > 1.5f && o_per[0] < o_sun[0], "S1-Bloom: txOldBloom temporal persistence decays cleanly");
  std::printf(
      "[PASS][Slice 1 GPU] xb1_bloom dim=%.3f dim2x=%.3f small=%.3f sun=%.3f red=(%.2f,%.2f,%.2f) persist=%.3f\n",
      double(o_dim[0]), double(o_dim2[0]), double(o_med[0]), double(o_sun[0]), double(o_red[0]), double(o_red[1]),
      double(o_red[2]), double(o_per[0]));

  carview::detail::destroy_xb1_bloom(owner);
  ctx.destroy(vk);
}

void probe_main_vs_cockpit_curves(int& fails) {
  int owner_tag = 0;
  const auto* owner = reinterpret_cast<const carview::Renderer*>(&owner_tag);
  chk(fails, !carview::detail::is_cockpit_camera_active(owner), "NC-R7: cockpit camera defaults false");

  constexpr float kDummyH[6] = {0.22f, 0.30f, 0.10f, 0.20f, 0.01f, 0.30f};
  constexpr float kDummyK[4] = {0.5f, 4.0f, 16.0f, 64.0f};
  constexpr float kDummyE[4] = {1.0f, 0.0f, -0.8f, -1.6f};
  const auto main_p = carview::detail::make_tonemap_msaa_params(
      owner, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_FORMAT_R16G16B16A16_SFLOAT, VK_NULL_HANDLE,
      VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, 32u, 4u, 4u, 0u, true, true, kDummyH, 4.0f, 0.8f,
      kDummyK, kDummyE);
  chk(fails,
      std::fabs(main_p.white - 11.0f) < 1e-4f && std::fabs(main_p.exp_keys[2] - 85.0f) < 1e-4f &&
          std::fabs(main_p.exp_ev[0] - 3.0f) < 1e-4f,
      "NC-R7: chase camera receives verified Main XB1 curve (W=11.0, Keys=[0,18,85,160])");

  carview::detail::set_cockpit_camera_active(owner, true);
  chk(fails, carview::detail::is_cockpit_camera_active(owner), "NC-R7: explicit cockpit camera flag activates");
  const auto cock_p = carview::detail::make_tonemap_msaa_params(
      owner, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_FORMAT_R16G16B16A16_SFLOAT, VK_NULL_HANDLE,
      VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, 32u, 4u, 4u, 0u, true, true, kDummyH, 4.0f, 0.8f,
      kDummyK, kDummyE);
  chk(fails,
      std::fabs(cock_p.white - 5.5f) < 1e-4f && std::fabs(cock_p.exp_keys[2] - 35.0f) < 1e-4f &&
          std::fabs(cock_p.exp_ev[0] - 3.17f) < 1e-4f,
      "NC-R7: cockpit camera receives verified Cockpit XB1 curve (W=5.5, Keys=[0,7,35,101])");

  carview::detail::destroy_tonemap_msaa(owner);
  chk(fails, !carview::detail::is_cockpit_camera_active(owner), "NC-R7: destroy_tonemap_msaa clears cockpit state");
}

}  // namespace

void test_slice1_lut8_bloom_and_exposure_probes(ui4_test::HeadlessVk& vk, int& fail_count) {
  probe_main_vs_cockpit_curves(fail_count);

  VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sci.magFilter = VK_FILTER_LINEAR;
  sci.minFilter = VK_FILTER_LINEAR;
  sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  VkSampler smp = VK_NULL_HANDLE;
  if (vkCreateSampler(vk.dev, &sci, nullptr, &smp) != VK_SUCCESS) {
    chk(fail_count, false, "Slice 1 GPU probes: failed to create linear VkSampler");
    return;
  }

  probe_xb1_lut8_compute(vk, smp, fail_count);
  probe_xb1_dual_band_bloom(vk, smp, fail_count);

  vkDestroySampler(vk.dev, smp, nullptr);
  chk(fail_count, vk.val_errors.load() == 0, "Slice 1 GPU probes: zero VK_LAYER_KHRONOS_validation errors");
}
