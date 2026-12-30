// FH2 Xbox One (Durango ForzaTech) Dual-Band 15-Tap Hue-Capped Separable Bloom Compute Pass.
#include "render/xb1_bloom_pass.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <unordered_map>

#include "xb1_bloom_blur15_comp_spv.h"
#include "xb1_bloom_extract_comp_spv.h"
#include "xb1_bloom_large_comp_spv.h"

namespace carview::detail {
namespace {

constexpr uint32_t kBloomSlots = 3u;
constexpr uint32_t kLargeMips = 4u;

struct ExtractCb {
  float params[4];
  float exp_cfg[4];
  float exp_keys[4];
  float exp_ev[4];
};
struct Blur15Cb {
  float dir_cap[4];
  float w03[4];
  float w47[4];
};
struct LargeCb {
  float mode_p[4];
  float src_inv[4];
};
static_assert(sizeof(ExtractCb) == 64u && sizeof(Blur15Cb) == 48u && sizeof(LargeCb) == 32u);

struct BloomImg {
  VkImage image = VK_NULL_HANDLE;
  VmaAllocation alloc = nullptr;
  VkImageView view = VK_NULL_HANDLE;
  uint32_t w = 0u;
  uint32_t h = 0u;
};

struct Xb1BloomState {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  VkDescriptorSetLayout lay_ext = VK_NULL_HANDLE;
  VkDescriptorSetLayout lay_blur = VK_NULL_HANDLE;
  VkDescriptorSetLayout lay_lrg = VK_NULL_HANDLE;
  VkPipelineLayout play_ext = VK_NULL_HANDLE;
  VkPipelineLayout play_blur = VK_NULL_HANDLE;
  VkPipelineLayout play_lrg = VK_NULL_HANDLE;
  VkPipeline pipe_ext = VK_NULL_HANDLE;
  VkPipeline pipe_blur = VK_NULL_HANDLE;
  VkPipeline pipe_lrg = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::array<VkDescriptorSet, kBloomSlots> set_ext{};
  VkDescriptorSet set_blur_h = VK_NULL_HANDLE;
  VkDescriptorSet set_blur_v = VK_NULL_HANDLE;
  std::array<VkDescriptorSet, kLargeMips> set_down{};
  std::array<VkDescriptorSet, kLargeMips - 1u> set_up{};
  VkDescriptorSet set_comb = VK_NULL_HANDLE;
  BloomImg hot{};
  BloomImg old_hot{};
  BloomImg small_tmp{};
  BloomImg small_out{};
  BloomImg combined{};
  std::array<BloomImg, kLargeMips> large_dn{};
  std::array<BloomImg, kLargeMips - 1u> large_up{};
  uint32_t q_w = 0u;
  uint32_t q_h = 0u;
  bool old_valid = false;
  bool failed = false;
};

std::mutex g_bloom_mutex;
std::unordered_map<const Renderer*, Xb1BloomState> g_bloom_map;

void barrier_2d(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l, VkPipelineStageFlags2 src_s,
                VkAccessFlags2 src_a, VkPipelineStageFlags2 dst_s, VkAccessFlags2 dst_a) {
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

void destroy_bloom_img(VkDevice dev, VmaAllocator alloc, BloomImg& bi) {
  if (bi.view && dev) vkDestroyImageView(dev, bi.view, nullptr);
  if (bi.image && alloc) vmaDestroyImage(alloc, bi.image, bi.alloc);
  bi = {};
}

bool create_bloom_img(VkDevice dev, VmaAllocator alloc, uint32_t w, uint32_t h, VkImageUsageFlags extra,
                      BloomImg& out) {
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_2D;
  ci.format = VK_FORMAT_R16G16B16A16_SFLOAT;
  ci.extent = {std::max(1u, w), std::max(1u, h), 1u};
  ci.mipLevels = 1u;
  ci.arrayLayers = 1u;
  ci.samples = VK_SAMPLE_COUNT_1_BIT;
  ci.tiling = VK_IMAGE_TILING_OPTIMAL;
  ci.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | extra;
  VmaAllocationCreateInfo ai{};
  ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(alloc, &ci, &ai, &out.image, &out.alloc, nullptr) != VK_SUCCESS) return false;
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = out.image;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = VK_FORMAT_R16G16B16A16_SFLOAT;
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  if (vkCreateImageView(dev, &vi, nullptr, &out.view) != VK_SUCCESS) {
    destroy_bloom_img(dev, alloc, out);
    return false;
  }
  out.w = std::max(1u, w);
  out.h = std::max(1u, h);
  return true;
}

void destroy_bloom_images(Xb1BloomState& st) {
  destroy_bloom_img(st.device, st.allocator, st.hot);
  destroy_bloom_img(st.device, st.allocator, st.old_hot);
  destroy_bloom_img(st.device, st.allocator, st.small_tmp);
  destroy_bloom_img(st.device, st.allocator, st.small_out);
  destroy_bloom_img(st.device, st.allocator, st.combined);
  for (auto& img : st.large_dn) destroy_bloom_img(st.device, st.allocator, img);
  for (auto& img : st.large_up) destroy_bloom_img(st.device, st.allocator, img);
  st.q_w = st.q_h = 0u;
  st.old_valid = false;
}

void destroy_bloom_state(Xb1BloomState& st) {
  destroy_bloom_images(st);
  if (st.device) {
    if (st.pipe_ext) vkDestroyPipeline(st.device, st.pipe_ext, nullptr);
    if (st.pipe_blur) vkDestroyPipeline(st.device, st.pipe_blur, nullptr);
    if (st.pipe_lrg) vkDestroyPipeline(st.device, st.pipe_lrg, nullptr);
    if (st.play_ext) vkDestroyPipelineLayout(st.device, st.play_ext, nullptr);
    if (st.play_blur) vkDestroyPipelineLayout(st.device, st.play_blur, nullptr);
    if (st.play_lrg) vkDestroyPipelineLayout(st.device, st.play_lrg, nullptr);
    if (st.lay_ext) vkDestroyDescriptorSetLayout(st.device, st.lay_ext, nullptr);
    if (st.lay_blur) vkDestroyDescriptorSetLayout(st.device, st.lay_blur, nullptr);
    if (st.lay_lrg) vkDestroyDescriptorSetLayout(st.device, st.lay_lrg, nullptr);
    if (st.pool) vkDestroyDescriptorPool(st.device, st.pool, nullptr);
  }
  st = {};
}

bool make_comp_pipe(VkDevice dev, VkPipelineCache cache, const uint32_t* spv, size_t bytes, uint32_t pc_bytes,
                    const VkDescriptorSetLayoutBinding* binds, uint32_t bind_count, VkDescriptorSetLayout& out_lay,
                    VkPipelineLayout& out_play, VkPipeline& out_pipe) {
  VkDescriptorSetLayoutCreateInfo slci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  slci.bindingCount = bind_count;
  slci.pBindings = binds;
  if (vkCreateDescriptorSetLayout(dev, &slci, nullptr, &out_lay) != VK_SUCCESS) return false;
  VkPushConstantRange pcr{VK_SHADER_STAGE_COMPUTE_BIT, 0u, pc_bytes};
  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = 1u;
  plci.pSetLayouts = &out_lay;
  plci.pushConstantRangeCount = 1u;
  plci.pPushConstantRanges = &pcr;
  if (vkCreatePipelineLayout(dev, &plci, nullptr, &out_play) != VK_SUCCESS) return false;
  VkShaderModuleCreateInfo smci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  smci.codeSize = bytes;
  smci.pCode = spv;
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
  cpci.layout = out_play;
  const VkResult r = vkCreateComputePipelines(dev, cache, 1u, &cpci, nullptr, &out_pipe);
  vkDestroyShaderModule(dev, cs, nullptr);
  return r == VK_SUCCESS;
}

bool create_bloom_pipelines(const Xb1BloomParams& p, Xb1BloomState& st) {
  st.device = p.device;
  st.allocator = p.allocator;
  const VkDescriptorSetLayoutBinding b_ext[4] = {
      {0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {2u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {3u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
  };
  const VkDescriptorSetLayoutBinding b_blur[2] = {
      {0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {1u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
  };
  const VkDescriptorSetLayoutBinding b_lrg[3] = {
      {0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {2u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
  };
  if (!make_comp_pipe(p.device, p.pipe_cache, kXb1_bloom_extract_comp_spv, sizeof(kXb1_bloom_extract_comp_spv),
                      sizeof(ExtractCb), b_ext, 4u, st.lay_ext, st.play_ext, st.pipe_ext) ||
      !make_comp_pipe(p.device, p.pipe_cache, kXb1_bloom_blur15_comp_spv, sizeof(kXb1_bloom_blur15_comp_spv),
                      sizeof(Blur15Cb), b_blur, 2u, st.lay_blur, st.play_blur, st.pipe_blur) ||
      !make_comp_pipe(p.device, p.pipe_cache, kXb1_bloom_large_comp_spv, sizeof(kXb1_bloom_large_comp_spv),
                      sizeof(LargeCb), b_lrg, 3u, st.lay_lrg, st.play_lrg, st.pipe_lrg)) {
    return false;
  }

  // Total sets: 3 ext + 2 blur + 4 down + 3 up + 1 combine = 13 sets.
  const VkDescriptorPoolSize sizes[2] = {
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 32u},
      {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 16u},
  };
  VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets = 16u;
  dpci.poolSizeCount = 2u;
  dpci.pPoolSizes = sizes;
  if (vkCreateDescriptorPool(p.device, &dpci, nullptr, &st.pool) != VK_SUCCESS) return false;

  auto alloc_set = [&](VkDescriptorSetLayout lay, VkDescriptorSet& dst) {
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = st.pool;
    ai.descriptorSetCount = 1u;
    ai.pSetLayouts = &lay;
    return vkAllocateDescriptorSets(p.device, &ai, &dst) == VK_SUCCESS;
  };
  for (uint32_t i = 0u; i < kBloomSlots; ++i)
    if (!alloc_set(st.lay_ext, st.set_ext[i])) return false;
  if (!alloc_set(st.lay_blur, st.set_blur_h) || !alloc_set(st.lay_blur, st.set_blur_v)) return false;
  for (uint32_t i = 0u; i < kLargeMips; ++i)
    if (!alloc_set(st.lay_lrg, st.set_down[i])) return false;
  for (uint32_t i = 0u; i + 1u < kLargeMips; ++i)
    if (!alloc_set(st.lay_lrg, st.set_up[i])) return false;
  return alloc_set(st.lay_lrg, st.set_comb);
}

void write_2d_pair(VkDevice dev, VkSampler smp, VkDescriptorSet set, VkImageView src, VkImageView dst) {
  VkDescriptorImageInfo i0{smp, src, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkDescriptorImageInfo i1{VK_NULL_HANDLE, dst, VK_IMAGE_LAYOUT_GENERAL};
  VkWriteDescriptorSet w[2] = {
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &i0,
       nullptr, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 1u, 0u, 1u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &i1, nullptr,
       nullptr},
  };
  vkUpdateDescriptorSets(dev, 2u, w, 0u, nullptr);
}

void write_2d_tri(VkDevice dev, VkSampler smp, VkDescriptorSet set, VkImageView a, VkImageView b, VkImageView dst) {
  VkDescriptorImageInfo i0{smp, a, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkDescriptorImageInfo i1{smp, b, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkDescriptorImageInfo i2{VK_NULL_HANDLE, dst, VK_IMAGE_LAYOUT_GENERAL};
  VkWriteDescriptorSet w[3] = {
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &i0,
       nullptr, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 1u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &i1,
       nullptr, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 2u, 0u, 1u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &i2, nullptr,
       nullptr},
  };
  vkUpdateDescriptorSets(dev, 3u, w, 0u, nullptr);
}

bool ensure_bloom_images(const Xb1BloomParams& p, Xb1BloomState& st, uint32_t qw, uint32_t qh) {
  if (st.q_w == qw && st.q_h == qh && st.hot.image) return true;
  destroy_bloom_images(st);
  const VkImageUsageFlags xfer = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  if (!create_bloom_img(p.device, p.allocator, qw, qh, xfer, st.hot) ||
      !create_bloom_img(p.device, p.allocator, qw, qh, xfer, st.old_hot) ||
      !create_bloom_img(p.device, p.allocator, qw, qh, 0u, st.small_tmp) ||
      !create_bloom_img(p.device, p.allocator, qw, qh, 0u, st.small_out) ||
      !create_bloom_img(p.device, p.allocator, qw, qh, VK_IMAGE_USAGE_TRANSFER_SRC_BIT, st.combined)) {
    destroy_bloom_images(st);
    return false;
  }
  uint32_t lw = std::max(1u, qw / 2u);
  uint32_t lh = std::max(1u, qh / 2u);
  for (uint32_t k = 0u; k < kLargeMips; ++k) {
    if (!create_bloom_img(p.device, p.allocator, lw, lh, 0u, st.large_dn[k])) {
      destroy_bloom_images(st);
      return false;
    }
    if (k + 1u < kLargeMips && !create_bloom_img(p.device, p.allocator, lw, lh, 0u, st.large_up[k])) {
      destroy_bloom_images(st);
      return false;
    }
    lw = std::max(1u, lw / 2u);
    lh = std::max(1u, lh / 2u);
  }
  write_2d_pair(p.device, p.sampler, st.set_blur_h, st.hot.view, st.small_tmp.view);
  write_2d_pair(p.device, p.sampler, st.set_blur_v, st.small_tmp.view, st.small_out.view);
  write_2d_tri(p.device, p.sampler, st.set_down[0], st.hot.view, st.hot.view, st.large_dn[0].view);
  for (uint32_t k = 1u; k < kLargeMips; ++k) {
    write_2d_tri(p.device, p.sampler, st.set_down[k], st.large_dn[k - 1u].view, st.large_dn[k - 1u].view,
                 st.large_dn[k].view);
  }
  for (int k = int(kLargeMips) - 2; k >= 0; --k) {
    VkImageView up_src = (k == int(kLargeMips) - 2) ? st.large_dn[k + 1].view : st.large_up[k + 1].view;
    write_2d_tri(p.device, p.sampler, st.set_up[size_t(k)], up_src, st.large_dn[size_t(k)].view,
                 st.large_up[size_t(k)].view);
  }
  write_2d_tri(p.device, p.sampler, st.set_comb, st.small_out.view, st.large_up[0].view, st.combined.view);
  st.q_w = qw;
  st.q_h = qh;
  st.old_valid = false;
  return true;
}

void record_small_and_large_passes(VkCommandBuffer cmd, const Xb1BloomParams& p, Xb1BloomState& st) {
  const auto cs_st = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  const auto cs_w = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
  const auto cs_r = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  auto prep_write = [&](const BloomImg& img) {
    barrier_2d(cmd, img.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, cs_st, 0u, cs_st, cs_w);
  };
  auto to_read = [&](const BloomImg& img) {
    barrier_2d(cmd, img.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, cs_st, cs_w, cs_st,
               cs_r);
  };

  // Symmetric 15-tap Gaussian (sigma = 2.6, sum = 1.0): w[0] + 2*sum(w[1..7]) == 1.0.
  static constexpr float kGauss[8] = {0.1538f, 0.1429f, 0.1149f, 0.0798f, 0.0478f, 0.0247f, 0.0110f, 0.0020f};
  Blur15Cb bcb{{1.0f / float(st.q_w), 0.0f, p.small_cap, 0.0f},
               {kGauss[0], kGauss[1], kGauss[2], kGauss[3]},
               {kGauss[4], kGauss[5], kGauss[6], kGauss[7]}};
  prep_write(st.small_tmp);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.pipe_blur);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.play_blur, 0u, 1u, &st.set_blur_h, 0u, nullptr);
  vkCmdPushConstants(cmd, st.play_blur, VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(bcb), &bcb);
  vkCmdDispatch(cmd, (st.q_w + 15u) / 16u, (st.q_h + 15u) / 16u, 1u);
  to_read(st.small_tmp);

  bcb.dir_cap[0] = 0.0f;
  bcb.dir_cap[1] = 1.0f / float(st.q_h);
  bcb.dir_cap[2] = 0.0f;
  prep_write(st.small_out);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.play_blur, 0u, 1u, &st.set_blur_v, 0u, nullptr);
  vkCmdPushConstants(cmd, st.play_blur, VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(bcb), &bcb);
  vkCmdDispatch(cmd, (st.q_w + 15u) / 16u, (st.q_h + 15u) / 16u, 1u);
  to_read(st.small_out);

  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.pipe_lrg);
  for (uint32_t k = 0u; k < kLargeMips; ++k) {
    const uint32_t sw = (k == 0u) ? st.q_w : st.large_dn[k - 1u].w;
    const uint32_t sh = (k == 0u) ? st.q_h : st.large_dn[k - 1u].h;
    const LargeCb lcb{
        {k == 0u ? 0.0f : 1.0f, p.large_cutoff, p.large_cap, 0.0f},
        {1.0f / float(sw), 1.0f / float(sh), 1.0f / float(st.large_dn[k].w), 1.0f / float(st.large_dn[k].h)}};
    prep_write(st.large_dn[k]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.play_lrg, 0u, 1u, &st.set_down[k], 0u, nullptr);
    vkCmdPushConstants(cmd, st.play_lrg, VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(lcb), &lcb);
    vkCmdDispatch(cmd, (st.large_dn[k].w + 7u) / 8u, (st.large_dn[k].h + 7u) / 8u, 1u);
    to_read(st.large_dn[k]);
  }
  for (int k = int(kLargeMips) - 2; k >= 0; --k) {
    const auto& src_img = (k == int(kLargeMips) - 2) ? st.large_dn[size_t(k + 1)] : st.large_up[size_t(k + 1)];
    const auto& dst_img = st.large_up[size_t(k)];
    const LargeCb lcb{
        {2.0f, p.large_spread, 0.0f, 0.0f},
        {1.0f / float(src_img.w), 1.0f / float(src_img.h), 1.0f / float(dst_img.w), 1.0f / float(dst_img.h)}};
    prep_write(dst_img);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.play_lrg, 0u, 1u, &st.set_up[size_t(k)], 0u,
                            nullptr);
    vkCmdPushConstants(cmd, st.play_lrg, VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(lcb), &lcb);
    vkCmdDispatch(cmd, (dst_img.w + 7u) / 8u, (dst_img.h + 7u) / 8u, 1u);
    to_read(dst_img);
  }

  const LargeCb comb_cb{{3.0f, p.small_scale, p.large_scale, 0.0f},
                        {1.0f / float(st.q_w), 1.0f / float(st.q_h), 1.0f / float(st.q_w), 1.0f / float(st.q_h)}};
  prep_write(st.combined);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.play_lrg, 0u, 1u, &st.set_comb, 0u, nullptr);
  vkCmdPushConstants(cmd, st.play_lrg, VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(comb_cb), &comb_cb);
  vkCmdDispatch(cmd, (st.q_w + 7u) / 8u, (st.q_h + 7u) / 8u, 1u);
}

}  // namespace

bool record_xb1_dual_band_bloom(const Renderer* owner, VkCommandBuffer cmd, const Xb1BloomParams& p) {
  if (!owner || !cmd || !p.device || !p.allocator || !p.sampler || !p.hdr_view || !p.lum_adapt_view ||
      !p.dst_bloom_image || p.render_w == 0u || p.render_h == 0u || p.dst_bloom_w == 0u || p.dst_bloom_h == 0u) {
    return false;
  }
  std::lock_guard<std::mutex> lk(g_bloom_mutex);
  Xb1BloomState& st = g_bloom_map[owner];
  if (st.failed && st.device == p.device) return false;
  if (st.device != p.device || !st.pipe_ext) {
    destroy_bloom_state(st);
    if (!create_bloom_pipelines(p, st)) {
      destroy_bloom_state(st);
      st.device = p.device;
      st.failed = true;
      std::fprintf(stderr, "xb1_bloom: compute pipeline init failed\n");
      return false;
    }
  }
  const uint32_t qw = std::max(8u, p.render_w / 4u);
  const uint32_t qh = std::max(8u, p.render_h / 4u);
  if (!ensure_bloom_images(p, st, qw, qh)) {
    std::fprintf(stderr, "xb1_bloom: failed to allocate %ux%u targets\n", qw, qh);
    return false;
  }

  if (!st.old_valid) {
    const VkClearColorValue zero{{0.0f, 0.0f, 0.0f, 0.0f}};
    const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    barrier_2d(cmd, st.old_hot.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
               VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdClearColorImage(cmd, st.old_hot.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1u, &rng);
    barrier_2d(cmd, st.old_hot.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
               VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  }

  const uint32_t slot = p.frame_slot % kBloomSlots;
  VkDescriptorImageInfo e0{p.sampler, p.hdr_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkDescriptorImageInfo e1{p.sampler, p.lum_adapt_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkDescriptorImageInfo e2{p.sampler, st.old_hot.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkDescriptorImageInfo e3{VK_NULL_HANDLE, st.hot.view, VK_IMAGE_LAYOUT_GENERAL};
  VkWriteDescriptorSet ew[4] = {
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.set_ext[slot], 0u, 0u, 1u,
       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &e0, nullptr, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.set_ext[slot], 1u, 0u, 1u,
       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &e1, nullptr, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.set_ext[slot], 2u, 0u, 1u,
       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &e2, nullptr, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.set_ext[slot], 3u, 0u, 1u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
       &e3, nullptr, nullptr},
  };
  vkUpdateDescriptorSets(p.device, 4u, ew, 0u, nullptr);

  const float decay = st.old_valid ? std::clamp(p.persist_decay, 0.0f, 0.70f) : 0.0f;
  const uint32_t exp_flags = (p.auto_exposure ? 1u : 0u) | (p.fm3_srgb_in ? 2u : 0u);
  ExtractCb ecb{{p.small_cutoff, 16.0f, decay, p.persist_sub},
                {p.exposure, float(exp_flags), p.uv_scale, 0.0f},
                {p.exp_keys[0], p.exp_keys[1], p.exp_keys[2], p.exp_keys[3]},
                {p.exp_ev[0], p.exp_ev[1], p.exp_ev[2], p.exp_ev[3]}};
  barrier_2d(cmd, st.hot.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, 0u, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
             VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.pipe_ext);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.play_ext, 0u, 1u, &st.set_ext[slot], 0u, nullptr);
  vkCmdPushConstants(cmd, st.play_ext, VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(ecb), &ecb);
  vkCmdDispatch(cmd, (qw + 15u) / 16u, (qh + 15u) / 16u, 1u);

  // Copy hot -> old_hot for next-frame temporal bloom persistence, then transition hot for sampling.
  barrier_2d(cmd, st.hot.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
             VK_ACCESS_2_TRANSFER_READ_BIT);
  barrier_2d(cmd, st.old_hot.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
             VK_ACCESS_2_TRANSFER_WRITE_BIT);
  VkImageCopy hcp{{VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u},
                  {0, 0, 0},
                  {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u},
                  {0, 0, 0},
                  {qw, qh, 1u}};
  vkCmdCopyImage(cmd, st.hot.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, st.old_hot.image,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &hcp);
  barrier_2d(cmd, st.hot.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
             VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  barrier_2d(cmd, st.old_hot.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
             VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  st.old_valid = true;

  record_small_and_large_passes(cmd, p, st);

  // Blit combined dual-band bloom into dst_bloom_image (handles RGBA16F -> RGBA16F or B10G11R11 cleanly).
  barrier_2d(cmd, st.combined.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_BLIT_BIT,
             VK_ACCESS_2_TRANSFER_READ_BIT);
  barrier_2d(cmd, p.dst_bloom_image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
             VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0u, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
  VkImageBlit blit{};
  blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  blit.srcOffsets[1] = {int32_t(qw), int32_t(qh), 1};
  blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  blit.dstOffsets[1] = {int32_t(p.dst_bloom_w), int32_t(p.dst_bloom_h), 1};
  vkCmdBlitImage(cmd, st.combined.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, p.dst_bloom_image,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &blit, VK_FILTER_LINEAR);
  barrier_2d(cmd, p.dst_bloom_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
             VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  return true;
}

bool record_xb1_bloom_if_active(const Renderer* owner, VkCommandBuffer cmd, VkDevice dev, VmaAllocator alloc,
                                VkPipelineCache cache, VkSampler smp, VkImageView hdr_v, VkImageView lum_v,
                                VkImage dst_img, uint32_t dst_w, uint32_t dst_h, uint32_t rw, uint32_t rh,
                                uint32_t slot, float uv_sc, bool auto_exp, float exposure, const float keys[4],
                                const float ev[4], float persist_decay, bool fm3_srgb_in) {
  Xb1BloomParams p{};
  p.device = dev;
  p.allocator = alloc;
  p.pipe_cache = cache;
  p.sampler = smp;
  p.hdr_view = hdr_v;
  p.lum_adapt_view = lum_v;
  p.dst_bloom_image = dst_img;
  p.dst_bloom_w = dst_w;
  p.dst_bloom_h = dst_h;
  p.render_w = rw;
  p.render_h = rh;
  p.frame_slot = slot;
  p.uv_scale = uv_sc;
  // FM3 sRGB-in-linear RT uses DarkCurve/LightCurve white/black points in exp_keys/exp_ev rather than EV stops;
  // stage hdr_src to linear in xb1_bloom_extract.comp with unit linear exposure so highlights bloom accurately.
  p.fm3_srgb_in = fm3_srgb_in;
  p.auto_exposure = fm3_srgb_in ? false : auto_exp;
  p.exposure = fm3_srgb_in ? 1.0f : exposure;
  for (int i = 0; i < 4; ++i) {
    p.exp_keys[i] = keys[i];
    p.exp_ev[i] = ev[i];
  }
  p.persist_decay = std::clamp(std::isfinite(persist_decay) ? persist_decay : 0.0f, 0.0f, 0.35f);
  return record_xb1_dual_band_bloom(owner, cmd, p);
}

void destroy_xb1_bloom(const Renderer* owner) {
  std::lock_guard<std::mutex> lk(g_bloom_mutex);
  if (auto it = g_bloom_map.find(owner); it != g_bloom_map.end()) {
    destroy_bloom_state(it->second);
    g_bloom_map.erase(it);
  }
}

}  // namespace carview::detail
