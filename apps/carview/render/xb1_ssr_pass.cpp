// FH2 Xbox One True Pre-Forward 3-Stage SSR Pass (blob_205 equivalent).
#include "render/xb1_ssr_pass.h"

#include "xb1_ssr_prepass_comp_spv.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <unordered_map>

namespace carview::detail {
namespace {

constexpr uint32_t kSsrMips = 5u;
constexpr uint32_t kCapSlots = 3u;

struct SsrPrepassPc {
  float proj_params[4];
  float dims_params[4];
  float stage_params[4];
  float up_mode[4];
};
static_assert(sizeof(SsrPrepassPc) == 64u);

struct SsrImg {
  VkImage image = VK_NULL_HANDLE;
  VmaAllocation alloc = nullptr;
  VkImageView view = VK_NULL_HANDLE;
  VkImageView mip0_view = VK_NULL_HANDLE;
  uint32_t width = 0u;
  uint32_t height = 0u;
  uint32_t mips = 1u;
  bool inited = false;
};

struct Xb1SsrState {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  VkDescriptorSetLayout set_lay = VK_NULL_HANDLE;
  VkPipelineLayout pipe_lay = VK_NULL_HANDLE;
  VkPipeline comp_pipe = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet march_sets[kCapSlots] = {};
  VkDescriptorSet cap_sets[kCapSlots] = {};
  SsrImg ssr_tex{};
  SsrImg prev_hdr{};
  SsrImg prev_depth{};
  SsrImg dummy_r32{};
  bool prev_valid = false;
  bool failed = false;
  Xb1SsrFrameConfig cfg{};
};

std::mutex g_ssr_mutex;
std::unordered_map<const void*, Xb1SsrState> g_ssr_map;

void barrier_img(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l, VkPipelineStageFlags2 ss,
                 VkAccessFlags2 sa, VkPipelineStageFlags2 ds, VkAccessFlags2 da, uint32_t base_mip = 0u,
                 uint32_t mip_cnt = 1u) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = ss, b.srcAccessMask = sa, b.dstStageMask = ds, b.dstAccessMask = da;
  b.oldLayout = old_l, b.newLayout = new_l;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, base_mip, mip_cnt, 0u, 1u};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1u, dep.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

void destroy_img(VkDevice dev, VmaAllocator alloc, SsrImg& im) {
  if (im.mip0_view && dev) vkDestroyImageView(dev, im.mip0_view, nullptr);
  if (im.view && dev) vkDestroyImageView(dev, im.view, nullptr);
  if (im.image && alloc) vmaDestroyImage(alloc, im.image, im.alloc);
  im = {};
}

bool create_img(VkDevice dev, VmaAllocator alloc, uint32_t w, uint32_t h, uint32_t mips, VkFormat fmt,
                VkImageUsageFlags usage, SsrImg& out) {
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D, ici.format = fmt, ici.extent = {w, h, 1u};
  ici.mipLevels = mips, ici.arrayLayers = 1u, ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL, ici.usage = usage;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(alloc, &ici, &aci, &out.image, &out.alloc, nullptr) != VK_SUCCESS) return false;
  VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  iv.image = out.image, iv.viewType = VK_IMAGE_VIEW_TYPE_2D, iv.format = fmt;
  iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, mips, 0u, 1u};
  if (vkCreateImageView(dev, &iv, nullptr, &out.view) != VK_SUCCESS) return false;
  if (mips > 1u) {
    iv.subresourceRange.levelCount = 1u;
    if (vkCreateImageView(dev, &iv, nullptr, &out.mip0_view) != VK_SUCCESS) return false;
  }
  out.width = w, out.height = h, out.mips = mips, out.inited = false;
  return true;
}

void destroy_state(Xb1SsrState& st) {
  if (st.device) {
    if (st.comp_pipe) vkDestroyPipeline(st.device, st.comp_pipe, nullptr);
    if (st.pipe_lay) vkDestroyPipelineLayout(st.device, st.pipe_lay, nullptr);
    if (st.pool) vkDestroyDescriptorPool(st.device, st.pool, nullptr);
    if (st.set_lay) vkDestroyDescriptorSetLayout(st.device, st.set_lay, nullptr);
  }
  destroy_img(st.device, st.allocator, st.ssr_tex);
  destroy_img(st.device, st.allocator, st.prev_hdr);
  destroy_img(st.device, st.allocator, st.prev_depth);
  destroy_img(st.device, st.allocator, st.dummy_r32);
  st = {};
}

bool create_pipeline(VkDevice dev, VmaAllocator alloc, VkPipelineCache cache, Xb1SsrState& st) {
  st.device = dev, st.allocator = alloc;
  const VkDescriptorSetLayoutBinding bnd[4] = {
      {0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {2u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {3u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
  };
  VkDescriptorSetLayoutCreateInfo dlci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dlci.bindingCount = 4u, dlci.pBindings = bnd;
  if (vkCreateDescriptorSetLayout(dev, &dlci, nullptr, &st.set_lay) != VK_SUCCESS) return false;

  VkPushConstantRange pcr{VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(SsrPrepassPc)};
  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = 1u, plci.pSetLayouts = &st.set_lay;
  plci.pushConstantRangeCount = 1u, plci.pPushConstantRanges = &pcr;
  if (vkCreatePipelineLayout(dev, &plci, nullptr, &st.pipe_lay) != VK_SUCCESS) return false;

  VkShaderModuleCreateInfo smci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  smci.codeSize = sizeof(kXb1_ssr_prepass_comp_spv), smci.pCode = kXb1_ssr_prepass_comp_spv;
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
  cpci.layout = st.pipe_lay;
  const VkResult pr = vkCreateComputePipelines(dev, cache, 1u, &cpci, nullptr, &st.comp_pipe);
  vkDestroyShaderModule(dev, cs, nullptr);
  if (pr != VK_SUCCESS) return false;

  constexpr uint32_t kSets = kCapSlots * 2u;
  const VkDescriptorPoolSize ps[2] = {
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kSets * 2u},
      {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, kSets * 2u},
  };
  VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets = kSets, dpci.poolSizeCount = 2u, dpci.pPoolSizes = ps;
  if (vkCreateDescriptorPool(dev, &dpci, nullptr, &st.pool) != VK_SUCCESS) return false;

  VkDescriptorSetLayout lays[kSets] = {st.set_lay, st.set_lay, st.set_lay, st.set_lay, st.set_lay, st.set_lay};
  VkDescriptorSet out_sets[kSets]{};
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = st.pool, ai.descriptorSetCount = kSets, ai.pSetLayouts = lays;
  if (vkAllocateDescriptorSets(dev, &ai, out_sets) != VK_SUCCESS) return false;
  for (uint32_t i = 0u; i < kCapSlots; ++i) {
    st.march_sets[i] = out_sets[i];
    st.cap_sets[i] = out_sets[kCapSlots + i];
  }
  return true;
}

uint32_t calc_mips(uint32_t w, uint32_t h) {
  uint32_t m = 1u, d = std::min(w, h);
  while (d > 1u && m < kSsrMips) {
    d >>= 1u;
    ++m;
  }
  return m;
}

bool ensure_targets(Xb1SsrState& st, uint32_t full_w, uint32_t full_h) {
  const uint32_t hw = std::max(full_w / 2u, 1u);
  const uint32_t hh = std::max(full_h / 2u, 1u);
  if (st.ssr_tex.image && st.ssr_tex.width == hw && st.ssr_tex.height == hh) return true;
  if (st.ssr_tex.image) vkDeviceWaitIdle(st.device);
  destroy_img(st.device, st.allocator, st.ssr_tex);
  destroy_img(st.device, st.allocator, st.prev_hdr);
  destroy_img(st.device, st.allocator, st.prev_depth);
  st.prev_valid = false;
  const uint32_t mips = calc_mips(hw, hh);
  const VkImageUsageFlags ssr_use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  const VkImageUsageFlags prev_use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
  const bool ok_dummy = st.dummy_r32.image ||
                        create_img(st.device, st.allocator, 1u, 1u, 1u, VK_FORMAT_R32_SFLOAT, prev_use, st.dummy_r32);
  return ok_dummy &&
         create_img(st.device, st.allocator, hw, hh, mips, VK_FORMAT_R16G16B16A16_SFLOAT, ssr_use, st.ssr_tex) &&
         create_img(st.device, st.allocator, hw, hh, 1u, VK_FORMAT_R16G16B16A16_SFLOAT, prev_use, st.prev_hdr) &&
         create_img(st.device, st.allocator, hw, hh, 1u, VK_FORMAT_R32_SFLOAT, prev_use, st.prev_depth);
}

void write_ssr_set(VkDevice dev, VkDescriptorSet ds, VkSampler hdr_smp, VkImageView hdr_v, VkSampler dep_smp,
                   VkImageView dep_v, VkImageLayout dep_layout, VkImageView out_col, VkImageView out_dep) {
  VkDescriptorImageInfo i0{hdr_smp, hdr_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkDescriptorImageInfo i1{dep_smp, dep_v, dep_layout};
  VkDescriptorImageInfo i2{VK_NULL_HANDLE, out_col, VK_IMAGE_LAYOUT_GENERAL};
  VkDescriptorImageInfo i3{VK_NULL_HANDLE, out_dep, VK_IMAGE_LAYOUT_GENERAL};
  VkWriteDescriptorSet w[4] = {
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, 0u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &i0,
       nullptr, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, 1u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &i1,
       nullptr, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, 2u, 0u, 1u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &i2, nullptr,
       nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, 3u, 0u, 1u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &i3, nullptr,
       nullptr},
  };
  vkUpdateDescriptorSets(dev, 4u, w, 0u, nullptr);
}

void generate_ssr_mips(VkCommandBuffer cmd, SsrImg& tex) {
  if (tex.mips <= 1u) {
    barrier_img(cmd, tex.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, 0u, 1u);
    return;
  }
  barrier_img(cmd, tex.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
              VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, 0u, 1u);
  int32_t mw = int32_t(tex.width), mh = int32_t(tex.height);
  for (uint32_t m = 1u; m < tex.mips; ++m) {
    const int32_t nw = std::max(mw / 2, 1), nh = std::max(mh / 2, 1);
    barrier_img(cmd, tex.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0u, VK_PIPELINE_STAGE_2_BLIT_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT, m, 1u);
    VkImageBlit bl{};
    bl.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m - 1u, 0u, 1u};
    bl.srcOffsets[1] = {mw, mh, 1};
    bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0u, 1u};
    bl.dstOffsets[1] = {nw, nh, 1};
    vkCmdBlitImage(cmd, tex.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, tex.image,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &bl, VK_FILTER_LINEAR);
    barrier_img(cmd, tex.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, m - 1u, 1u);
    barrier_img(cmd, tex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                (m + 1u < tex.mips) ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                (m + 1u < tex.mips) ? VK_PIPELINE_STAGE_2_BLIT_BIT : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                (m + 1u < tex.mips) ? VK_ACCESS_2_TRANSFER_READ_BIT : VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, m, 1u);
    mw = nw, mh = nh;
  }
}

void clear_ssr_to_zero(VkCommandBuffer cmd, SsrImg& tex) {
  const VkClearColorValue z{{0.0f, 0.0f, 0.0f, 0.0f}};
  const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0u, tex.mips, 0u, 1u};
  barrier_img(cmd, tex.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
              VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0u, VK_PIPELINE_STAGE_2_CLEAR_BIT,
              VK_ACCESS_2_TRANSFER_WRITE_BIT, 0u, tex.mips);
  vkCmdClearColorImage(cmd, tex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &z, 1u, &rng);
  barrier_img(cmd, tex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, 0u, tex.mips);
  tex.inited = true;
}

bool ensure_state_ready(Xb1SsrState& st, VkDevice dev, VmaAllocator alloc, VkPipelineCache cache, uint32_t w,
                        uint32_t h) {
  if (st.failed && st.device == dev) return false;
  if (st.device != dev || !st.comp_pipe) {
    destroy_state(st);
    if (!create_pipeline(dev, alloc, cache, st)) {
      destroy_state(st);
      st.device = dev, st.failed = true;
      std::fprintf(stderr, "xb1_ssr: pipeline initialization failed\n");
      return false;
    }
  }
  if (!ensure_targets(st, w, h)) {
    st.failed = true;
    return false;
  }
  return true;
}

void dispatch_ssr_march(VkCommandBuffer cmd, Xb1SsrState& st, const Xb1SsrFrameConfig& cfg, uint32_t slot) {
  const VkImageLayout old_l = st.ssr_tex.inited ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
  const VkPipelineStageFlags2 old_s =
      st.ssr_tex.inited ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_2_NONE;
  const VkAccessFlags2 old_a = st.ssr_tex.inited ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : VK_ACCESS_2_NONE;
  barrier_img(cmd, st.ssr_tex.image, old_l, VK_IMAGE_LAYOUT_GENERAL, old_s, old_a,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, 0u, 1u);

  const SsrPrepassPc pc{
      {std::max(cfg.proj_inv_x, 0.05f), std::max(cfg.proj_inv_y, 0.05f), std::max(cfg.near_plane, 0.05f),
       cfg.reverse_z ? 1.0f : 0.0f},
      {float(st.ssr_tex.width), float(st.ssr_tex.height), std::max(cfg.max_dist, 8.0f),
       std::clamp(cfg.rt_refl_mag, 0.0f, 1.0f)},
      {16.0f, 8.0f, 6.0f, 1.0f},
      {cfg.up_view[0], cfg.up_view[1], cfg.up_view[2], 0.0f},
  };
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.comp_pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.pipe_lay, 0u, 1u, &st.march_sets[slot], 0u, nullptr);
  vkCmdPushConstants(cmd, st.pipe_lay, VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(pc), &pc);
  vkCmdDispatch(cmd, (st.ssr_tex.width + 7u) / 8u, (st.ssr_tex.height + 7u) / 8u, 1u);
  generate_ssr_mips(cmd, st.ssr_tex);
  st.ssr_tex.inited = true;
}

}  // namespace

VkImageView query_xb1_ssr_view(const void* owner) {
  if (!owner) return VK_NULL_HANDLE;
  std::lock_guard<std::mutex> lk(g_ssr_mutex);
  auto it = g_ssr_map.find(owner);
  return (it != g_ssr_map.end()) ? it->second.ssr_tex.view : VK_NULL_HANDLE;
}

VkImageView query_xb1_scene_depth_view(const void* owner) {
  if (!owner) return VK_NULL_HANDLE;
  std::lock_guard<std::mutex> lk(g_ssr_mutex);
  auto it = g_ssr_map.find(owner);
  return (it != g_ssr_map.end() && it->second.prev_valid) ? it->second.prev_depth.view : VK_NULL_HANDLE;
}

void set_xb1_ssr_config(const Renderer* r, const Xb1SsrFrameConfig& cfg) {
  if (!r) return;
  std::lock_guard<std::mutex> lk(g_ssr_mutex);
  g_ssr_map[r].cfg = cfg;
}

bool record_xb1_ssr_prepass(const void* owner, VkCommandBuffer cmd, const Xb1SsrPrepassParams& p) {
  if (!owner || !cmd || !p.device || !p.allocator || !p.linear_sampler || !p.depth_sampler) return false;
  std::lock_guard<std::mutex> lk(g_ssr_mutex);
  Xb1SsrState& st = g_ssr_map[owner];
  const uint32_t w = p.width > 0u ? p.width : 2u;
  const uint32_t h = p.height > 0u ? p.height : 2u;
  if (!ensure_state_ready(st, p.device, p.allocator, p.pipe_cache, w, h)) return false;

  const bool has_override = (p.override_hdr_view != VK_NULL_HANDLE && p.override_depth_view != VK_NULL_HANDLE);
  if (!p.cfg.active || p.cfg.rt_refl_mag <= 0.005f || (!st.prev_valid && !has_override)) {
    if (!st.ssr_tex.inited || st.prev_valid || has_override) clear_ssr_to_zero(cmd, st.ssr_tex);
    if (p.out_ssr_image) *p.out_ssr_image = st.ssr_tex.image;
    if (p.out_width) *p.out_width = st.ssr_tex.width;
    if (p.out_height) *p.out_height = st.ssr_tex.height;
    return true;
  }

  if (!st.dummy_r32.inited) {
    barrier_img(cmd, st.dummy_r32.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_NONE,
                0u, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    st.dummy_r32.inited = true;
  }
  const uint32_t slot = p.frame_slot % kCapSlots;
  const VkImageView in_hdr = has_override ? p.override_hdr_view : st.prev_hdr.view;
  const VkImageView in_dep = has_override ? p.override_depth_view : st.prev_depth.view;
  const VkImageView out_v = st.ssr_tex.mip0_view ? st.ssr_tex.mip0_view : st.ssr_tex.view;
  write_ssr_set(p.device, st.march_sets[slot], p.linear_sampler, in_hdr, p.depth_sampler, in_dep,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, out_v, st.dummy_r32.view);
  dispatch_ssr_march(cmd, st, p.cfg, slot);
  if (p.out_ssr_image) *p.out_ssr_image = st.ssr_tex.image;
  if (p.out_width) *p.out_width = st.ssr_tex.width;
  if (p.out_height) *p.out_height = st.ssr_tex.height;
  return true;
}

bool record_xb1_ssr_capture_prev(const void* owner, VkCommandBuffer cmd, const Xb1SsrCaptureParams& p) {
  if (!owner || !cmd || !p.device || !p.allocator || !p.linear_sampler || !p.depth_sampler || !p.src_hdr_view ||
      !p.src_depth_view || p.width == 0u || p.height == 0u) {
    return false;
  }
  std::lock_guard<std::mutex> lk(g_ssr_mutex);
  Xb1SsrState& st = g_ssr_map[owner];
  if (!st.cfg.active || st.cfg.rt_refl_mag <= 0.005f) return false;
  if (!ensure_state_ready(st, p.device, p.allocator, p.pipe_cache, p.width, p.height)) return false;

  const uint32_t slot = p.frame_slot % kCapSlots;
  write_ssr_set(p.device, st.cap_sets[slot], p.linear_sampler, p.src_hdr_view, p.depth_sampler, p.src_depth_view,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, st.prev_hdr.view, st.prev_depth.view);

  const VkImageLayout old_h = st.prev_hdr.inited ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
  const VkImageLayout old_d =
      st.prev_depth.inited ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
  const VkPipelineStageFlags2 old_s_h =
      st.prev_hdr.inited ? VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_2_NONE;
  const VkAccessFlags2 old_a_h = st.prev_hdr.inited ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : VK_ACCESS_2_NONE;
  const VkPipelineStageFlags2 old_s_d =
      st.prev_depth.inited ? (VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT)
                           : VK_PIPELINE_STAGE_2_NONE;
  const VkAccessFlags2 old_a_d = st.prev_depth.inited ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : VK_ACCESS_2_NONE;
  barrier_img(cmd, st.prev_hdr.image, old_h, VK_IMAGE_LAYOUT_GENERAL, old_s_h, old_a_h,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
  barrier_img(cmd, st.prev_depth.image, old_d, VK_IMAGE_LAYOUT_GENERAL, old_s_d, old_a_d,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

  const SsrPrepassPc pc{
      {1.0f, 1.0f, 0.25f, 1.0f},
      {float(st.prev_hdr.width), float(st.prev_hdr.height), 1.0f, 1.0f},
      {1.0f, 1.0f, 1.0f, 1.0f},
      {0.0f, 1.0f, 0.0f, 1.0f},
  };
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.comp_pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.pipe_lay, 0u, 1u, &st.cap_sets[slot], 0u, nullptr);
  vkCmdPushConstants(cmd, st.pipe_lay, VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(pc), &pc);
  vkCmdDispatch(cmd, (st.prev_hdr.width + 7u) / 8u, (st.prev_hdr.height + 7u) / 8u, 1u);

  barrier_img(cmd, st.prev_hdr.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  barrier_img(cmd, st.prev_depth.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  st.prev_hdr.inited = st.prev_depth.inited = st.prev_valid = true;
  return true;
}

void destroy_xb1_ssr(const void* owner) {
  if (!owner) return;
  std::lock_guard<std::mutex> lk(g_ssr_mutex);
  if (auto it = g_ssr_map.find(owner); it != g_ssr_map.end()) {
    destroy_state(it->second);
    g_ssr_map.erase(it);
  }
}

}  // namespace carview::detail
