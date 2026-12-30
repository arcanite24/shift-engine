// FH2 Xbox One (Durango ForzaTech) 8-LUT 3D Colour-Grading Compute Pass (blob_188)
// and explicit Main vs Cockpit adaptive exposure / Hable curve state.
#include "render/xb1_lut8_grading_pass.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>

#include "render/weather_state.h"
#include "xb1_lut8_composite_comp_spv.h"

namespace carview::detail {
namespace {

constexpr uint32_t kLutDim = 16u;
constexpr size_t kLutTexels = size_t(kLutDim) * kLutDim * kLutDim;
constexpr size_t kLutBytes = kLutTexels * 4u;

struct CompositeCb {
  float zone_blend;
  float weather_blend;
  float night_blend;
  float pad;
};
static_assert(sizeof(CompositeCb) == 16u);

struct Lut3dImg {
  VkImage image = VK_NULL_HANDLE;
  VmaAllocation alloc = nullptr;
  VkImageView view = VK_NULL_HANDLE;
};

struct Lut8State {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout pipe_layout = VK_NULL_HANDLE;
  VkPipeline pipeline = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet set = VK_NULL_HANDLE;
  std::array<Lut3dImg, 8> in_luts{};
  Lut3dImg out_lut{};
  VkBuffer staging = VK_NULL_HANDLE;
  VmaAllocation staging_alloc = nullptr;
  void* staging_mapped = nullptr;
  std::array<std::vector<uint8_t>, 8> pending_bank{};
  bool bank_dirty = true;
  bool inputs_inited = false;
  bool out_inited = false;
  bool failed = false;
};

struct OwnerMeta {
  bool cockpit_cam = false;
  const void* weather_owner = nullptr;
};

std::mutex g_lut8_mutex;
std::unordered_map<const Renderer*, Lut8State> g_lut8_map;
std::unordered_map<const Renderer*, OwnerMeta> g_owner_meta;

void barrier_3d(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l, VkPipelineStageFlags2 src_s,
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

void destroy_lut3d_img(VkDevice dev, VmaAllocator alloc, Lut3dImg& img) {
  if (img.view && dev) vkDestroyImageView(dev, img.view, nullptr);
  if (img.image && alloc) vmaDestroyImage(alloc, img.image, img.alloc);
  img = {};
}

bool create_lut3d_img(VkDevice dev, VmaAllocator alloc, VkImageUsageFlags usage, Lut3dImg& out) {
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_3D;
  ci.format = VK_FORMAT_R8G8B8A8_UNORM;
  ci.extent = {kLutDim, kLutDim, kLutDim};
  ci.mipLevels = 1u;
  ci.arrayLayers = 1u;
  ci.samples = VK_SAMPLE_COUNT_1_BIT;
  ci.tiling = VK_IMAGE_TILING_OPTIMAL;
  ci.usage = usage;
  VmaAllocationCreateInfo ai{};
  ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(alloc, &ci, &ai, &out.image, &out.alloc, nullptr) != VK_SUCCESS) return false;
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = out.image;
  vi.viewType = VK_IMAGE_VIEW_TYPE_3D;
  vi.format = VK_FORMAT_R8G8B8A8_UNORM;
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  if (vkCreateImageView(dev, &vi, nullptr, &out.view) != VK_SUCCESS) {
    destroy_lut3d_img(dev, alloc, out);
    return false;
  }
  return true;
}

std::vector<uint8_t> build_graded_lut(float tint_r, float tint_g, float tint_b, float sat, float contrast) {
  std::vector<uint8_t> data(kLutBytes, 255u);
  const float inv = 1.0f / float(kLutDim - 1u);
  // Operate saturation and black-preserving S-curve contrast in perceptual gamma-2.0 space before
  // squaring back to linear post-tonemap space so dark cockpit shadows (0..0.03 linear) never clip to 0.
  const float s_amt = std::clamp(contrast - 1.0f, -0.5f, 0.5f);
  auto apply_s_curve = [s_amt](float v) {
    const float c = std::clamp(v, 0.0f, 1.0f);
    const float sc = c * c * (3.0f - 2.0f * c);
    return std::clamp(c + (sc - c) * (s_amt * 2.5f), 0.0f, 1.0f);
  };
  for (uint32_t b = 0u; b < kLutDim; ++b) {
    for (uint32_t g = 0u; g < kLutDim; ++g) {
      for (uint32_t r = 0u; r < kLutDim; ++r) {
        float pr = std::sqrt(float(r) * inv);
        float pg = std::sqrt(float(g) * inv);
        float pb = std::sqrt(float(b) * inv);
        const float lum = pr * 0.2126f + pg * 0.7152f + pb * 0.0722f;
        pr = apply_s_curve(lum + (pr - lum) * sat);
        pg = apply_s_curve(lum + (pg - lum) * sat);
        pb = apply_s_curve(lum + (pb - lum) * sat);
        const float cr = std::clamp(pr * pr * tint_r, 0.0f, 1.0f);
        const float cg = std::clamp(pg * pg * tint_g, 0.0f, 1.0f);
        const float cb = std::clamp(pb * pb * tint_b, 0.0f, 1.0f);
        const size_t idx = ((size_t(b) * kLutDim + g) * kLutDim + r) * 4u;
        data[idx + 0u] = uint8_t(std::lround(cr * 255.0f));
        data[idx + 1u] = uint8_t(std::lround(cg * 255.0f));
        data[idx + 2u] = uint8_t(std::lround(cb * 255.0f));
        data[idx + 3u] = 255u;
      }
    }
  }
  return data;
}

std::array<std::vector<uint8_t>, 8> make_default_lut8_bank() {
  return {
      build_graded_lut(1.00f, 1.00f, 1.00f, 1.00f, 1.00f),  // 0: ZoneA Dry Day
      build_graded_lut(0.95f, 0.99f, 1.04f, 0.92f, 1.03f),  // 1: ZoneA Wet Day
      build_graded_lut(1.01f, 1.00f, 0.99f, 1.02f, 1.01f),  // 2: ZoneB Dry Day
      build_graded_lut(0.94f, 0.99f, 1.05f, 0.90f, 1.04f),  // 3: ZoneB Wet Day
      build_graded_lut(0.96f, 0.98f, 1.04f, 0.94f, 1.02f),  // 4: ZoneA Dry Night
      build_graded_lut(0.92f, 0.97f, 1.07f, 0.88f, 1.05f),  // 5: ZoneA Wet Night
      build_graded_lut(0.97f, 0.98f, 1.03f, 0.95f, 1.02f),  // 6: ZoneB Dry Night
      build_graded_lut(0.91f, 0.97f, 1.08f, 0.87f, 1.05f),  // 7: ZoneB Wet Night
  };
}

void destroy_lut8_state(Lut8State& st) {
  if (st.device) {
    if (st.pipeline) vkDestroyPipeline(st.device, st.pipeline, nullptr);
    if (st.pipe_layout) vkDestroyPipelineLayout(st.device, st.pipe_layout, nullptr);
    if (st.set_layout) vkDestroyDescriptorSetLayout(st.device, st.set_layout, nullptr);
    if (st.pool) vkDestroyDescriptorPool(st.device, st.pool, nullptr);
    for (auto& img : st.in_luts) destroy_lut3d_img(st.device, st.allocator, img);
    destroy_lut3d_img(st.device, st.allocator, st.out_lut);
  }
  if (st.staging && st.allocator) vmaDestroyBuffer(st.allocator, st.staging, st.staging_alloc);
  st = {};
}

bool create_lut8_state(const Xb1Lut8Params& p, Lut8State& st) {
  st.device = p.device;
  st.allocator = p.allocator;
  const VkDescriptorSetLayoutBinding bindings[2] = {
      {0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {1u, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
  };
  VkDescriptorSetLayoutCreateInfo slci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  slci.bindingCount = 2u;
  slci.pBindings = bindings;
  if (vkCreateDescriptorSetLayout(p.device, &slci, nullptr, &st.set_layout) != VK_SUCCESS) return false;

  VkPushConstantRange pcr{VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(CompositeCb)};
  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = 1u;
  plci.pSetLayouts = &st.set_layout;
  plci.pushConstantRangeCount = 1u;
  plci.pPushConstantRanges = &pcr;
  if (vkCreatePipelineLayout(p.device, &plci, nullptr, &st.pipe_layout) != VK_SUCCESS) return false;

  VkShaderModuleCreateInfo smci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  smci.codeSize = sizeof(kXb1_lut8_composite_comp_spv);
  smci.pCode = kXb1_lut8_composite_comp_spv;
  VkShaderModule cs = VK_NULL_HANDLE;
  if (vkCreateShaderModule(p.device, &smci, nullptr, &cs) != VK_SUCCESS) return false;

  VkComputePipelineCreateInfo cpci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cpci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                nullptr,
                0u,
                VK_SHADER_STAGE_COMPUTE_BIT,
                cs,
                "main",
                nullptr};
  cpci.layout = st.pipe_layout;
  const VkResult pr = vkCreateComputePipelines(p.device, p.pipe_cache, 1u, &cpci, nullptr, &st.pipeline);
  vkDestroyShaderModule(p.device, cs, nullptr);
  if (pr != VK_SUCCESS) return false;

  const VkDescriptorPoolSize sizes[2] = {
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8u},
      {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1u},
  };
  VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets = 1u;
  dpci.poolSizeCount = 2u;
  dpci.pPoolSizes = sizes;
  if (vkCreateDescriptorPool(p.device, &dpci, nullptr, &st.pool) != VK_SUCCESS) return false;

  VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  dsai.descriptorPool = st.pool;
  dsai.descriptorSetCount = 1u;
  dsai.pSetLayouts = &st.set_layout;
  if (vkAllocateDescriptorSets(p.device, &dsai, &st.set) != VK_SUCCESS) return false;

  for (size_t i = 0u; i < 8u; ++i) {
    if (!create_lut3d_img(p.device, p.allocator, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                          st.in_luts[i])) {
      return false;
    }
  }
  if (!create_lut3d_img(p.device, p.allocator, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                        st.out_lut)) {
    return false;
  }

  VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bci.size = VkDeviceSize(kLutBytes) * 8u;
  bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  VmaAllocationCreateInfo baci{};
  baci.usage = VMA_MEMORY_USAGE_AUTO;
  baci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  VmaAllocationInfo binfo{};
  if (vmaCreateBuffer(p.allocator, &bci, &baci, &st.staging, &st.staging_alloc, &binfo) != VK_SUCCESS ||
      !binfo.pMappedData) {
    return false;
  }
  st.staging_mapped = binfo.pMappedData;

  VkDescriptorImageInfo in_infos[8]{};
  for (size_t i = 0u; i < 8u; ++i) {
    in_infos[i] = {p.sampler, st.in_luts[i].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  }
  VkDescriptorImageInfo out_info{VK_NULL_HANDLE, st.out_lut.view, VK_IMAGE_LAYOUT_GENERAL};
  VkWriteDescriptorSet writes[2]{};
  writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr,  st.set,  0u,     0u, 8u,
               VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, in_infos, nullptr, nullptr};
  writes[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr,   st.set,  1u,     0u, 1u,
               VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,       &out_info, nullptr, nullptr};
  vkUpdateDescriptorSets(p.device, 2u, writes, 0u, nullptr);
  if (st.pending_bank[0].size() != kLutBytes) st.pending_bank = make_default_lut8_bank();
  st.bank_dirty = true;
  st.inputs_inited = false;
  st.out_inited = false;
  return true;
}

}  // namespace

Xb1ExposureProfile xb1_exposure_profile(bool is_cockpit, bool is_night) {
  Xb1ExposureProfile p{};
  if (is_cockpit) {
    // Verified Spire dynamicpost/Presets.xml Cockpit curve:
    //   Keys=[0,7,35,101], ExpEV=[3.17,1.9,1.0,0.6], Hable W=5.5 A=0.20 B=0.15 C=0.20 D=0.20 E=0.01 F=0.26/0.18
    p.hable[0] = 0.20f;
    p.hable[1] = 0.15f;
    p.hable[2] = 0.20f;
    p.hable[3] = 0.20f;
    p.hable[4] = 0.01f;
    p.hable[5] = is_night ? 0.18f : 0.26f;
    p.white = 5.5f;
    p.exposure = 0.0f;
    p.exp_keys[0] = 0.0f;
    p.exp_keys[1] = 7.0f;
    p.exp_keys[2] = 35.0f;
    p.exp_keys[3] = 101.0f;
    p.exp_ev[0] = 3.17f;
    p.exp_ev[1] = 1.9f;
    p.exp_ev[2] = 1.0f;
    p.exp_ev[3] = 0.6f;
  } else {
    // Verified Spire dynamicpost/Presets.xml Main curve:
    //   Keys=[0,18,85,160], ExpEV=[3.0,1.9,1.0,0.6], Hable W=11.0 A=0.301 B=0.10 C=0.20 D=0.20 E=0.001 F=0.30
    p.hable[0] = 0.301f;
    p.hable[1] = 0.10f;
    p.hable[2] = 0.20f;
    p.hable[3] = 0.20f;
    p.hable[4] = 0.001f;
    p.hable[5] = 0.30f;
    p.white = 11.0f;
    p.exposure = 0.0f;
    p.exp_keys[0] = 0.0f;
    p.exp_keys[1] = 18.0f;
    p.exp_keys[2] = 85.0f;
    p.exp_keys[3] = 160.0f;
    p.exp_ev[0] = 3.0f;
    p.exp_ev[1] = 1.9f;
    p.exp_ev[2] = 1.0f;
    p.exp_ev[3] = 0.6f;
  }
  return p;
}

void set_cockpit_camera_active(const Renderer* owner, bool active) {
  if (!owner) return;
  std::lock_guard<std::mutex> lk(g_lut8_mutex);
  g_owner_meta[owner].cockpit_cam = active;
}

bool is_cockpit_camera_active(const Renderer* owner) {
  if (!owner) return false;
  std::lock_guard<std::mutex> lk(g_lut8_mutex);
  auto it = g_owner_meta.find(owner);
  return (it != g_owner_meta.end()) ? it->second.cockpit_cam : false;
}

void set_xb1_weather_owner(const Renderer* owner, const void* showroom_key) {
  if (!owner) return;
  std::lock_guard<std::mutex> lk(g_lut8_mutex);
  g_owner_meta[owner].weather_owner = showroom_key;
}

float query_xb1_weather_blend(const Renderer* owner) {
  const void* key = nullptr;
  {
    std::lock_guard<std::mutex> lk(g_lut8_mutex);
    auto it = g_owner_meta.find(owner);
    if (it != g_owner_meta.end()) key = it->second.weather_owner;
  }
  if (!key) return 0.0f;
  return std::clamp(modern::query_nextgen_weather_for(key).dry_wet_blend, 0.0f, 1.0f);
}

// ST1-TEST-HOOK: external 8-LUT .swatchbin bank injection API verified by xb1_slice1_post_probes.
void set_xb1_lut8_bank(const Renderer* owner, const std::array<std::vector<uint8_t>, 8>& bank) {
  if (!owner) return;
  for (const auto& lut : bank) {
    if (lut.size() != kLutBytes) return;
  }
  std::lock_guard<std::mutex> lk(g_lut8_mutex);
  Lut8State& st = g_lut8_map[owner];
  st.pending_bank = bank;
  st.bank_dirty = true;
}

bool record_xb1_lut8_grading(const Renderer* owner, VkCommandBuffer cmd, const Xb1Lut8Params& p) {
  if (!owner || !cmd || !p.device || !p.allocator || !p.sampler || !p.dst_lut3d_image || p.dst_lut3d_extent < kLutDim) {
    return false;
  }
  std::lock_guard<std::mutex> lk(g_lut8_mutex);
  Lut8State& st = g_lut8_map[owner];
  if (st.failed && st.device == p.device) return false;
  if (st.device != p.device || !st.pipeline) {
    auto saved_bank = std::move(st.pending_bank);
    destroy_lut8_state(st);
    st.pending_bank = std::move(saved_bank);
    if (!create_lut8_state(p, st)) {
      destroy_lut8_state(st);
      st.device = p.device;
      st.failed = true;
      std::fprintf(stderr, "xb1_lut8: compute pipeline initialization failed\n");
      return false;
    }
  }

  if (st.bank_dirty && st.staging_mapped) {
    auto* dst = static_cast<uint8_t*>(st.staging_mapped);
    for (size_t i = 0u; i < 8u; ++i) {
      std::memcpy(dst + i * kLutBytes, st.pending_bank[i].data(), kLutBytes);
      const VkImageLayout old_l =
          st.inputs_inited ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
      const VkPipelineStageFlags2 src_s =
          st.inputs_inited ? VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_2_NONE;
      const VkAccessFlags2 src_a = st.inputs_inited ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : VK_ACCESS_2_NONE;
      barrier_3d(cmd, st.in_luts[i].image, old_l, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, src_s, src_a,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
      VkBufferImageCopy cp{};
      cp.bufferOffset = VkDeviceSize(i) * kLutBytes;
      cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
      cp.imageExtent = {kLutDim, kLutDim, kLutDim};
      vkCmdCopyBufferToImage(cmd, st.staging, st.in_luts[i].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &cp);
      barrier_3d(cmd, st.in_luts[i].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
    st.bank_dirty = false;
    st.inputs_inited = true;
  }

  barrier_3d(cmd, st.out_lut.image, st.out_inited ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
             VK_IMAGE_LAYOUT_GENERAL, st.out_inited ? VK_PIPELINE_STAGE_2_COPY_BIT : VK_PIPELINE_STAGE_2_NONE,
             st.out_inited ? VK_ACCESS_2_TRANSFER_READ_BIT : VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
             VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
  st.out_inited = true;

  const CompositeCb cb{std::clamp(p.zone_blend, 0.0f, 1.0f), std::clamp(p.weather_blend, 0.0f, 1.0f),
                       std::clamp(p.night_blend, 0.0f, 1.0f), 0.0f};
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.pipeline);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.pipe_layout, 0u, 1u, &st.set, 0u, nullptr);
  vkCmdPushConstants(cmd, st.pipe_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(cb), &cb);
  vkCmdDispatch(cmd, 2u, 2u, 16u);

  barrier_3d(cmd, st.out_lut.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
             VK_ACCESS_2_TRANSFER_READ_BIT);
  barrier_3d(cmd, p.dst_lut3d_image,
             p.dst_lut3d_undefined ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
             p.dst_lut3d_undefined ? VK_PIPELINE_STAGE_2_NONE : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
             p.dst_lut3d_undefined ? VK_ACCESS_2_NONE : VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
             VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);

  VkImageCopy ic{};
  ic.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  ic.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  ic.extent = {kLutDim, kLutDim, kLutDim};
  vkCmdCopyImage(cmd, st.out_lut.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, p.dst_lut3d_image,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &ic);

  barrier_3d(cmd, p.dst_lut3d_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
             VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  return true;
}

bool apply_xb1_post_grading_and_exposure(const Renderer* owner, VkCommandBuffer cmd, VkDevice dev, VmaAllocator alloc,
                                         VkPipelineCache cache, VkSampler smp, VkImage lut_img, uint32_t lut_ext,
                                         bool& lut_needs_init, bool no_gamma_sqrt, bool enable_full_grading,
                                         bool auto_exposure, float push_abc[4], float push_def[4], float push_keys[4],
                                         float push_ev[4], uint32_t& out_lut_size) {
  if (!enable_full_grading) return false;
  if (!no_gamma_sqrt) {
    const bool cockpit = is_cockpit_camera_active(owner);
    const Xb1ExposureProfile prof = xb1_exposure_profile(cockpit, /*is_night=*/false);
    push_abc[0] = prof.hable[0];
    push_abc[1] = prof.hable[1];
    push_abc[2] = prof.hable[2];
    push_abc[3] = prof.white;
    push_def[0] = prof.hable[3];
    push_def[1] = prof.hable[4];
    push_def[2] = prof.hable[5];
    if (auto_exposure) push_def[3] = prof.exposure;
    for (int i = 0; i < 4; ++i) {
      push_keys[i] = prof.exp_keys[i];
      push_ev[i] = prof.exp_ev[i];
    }
  }
  const Xb1Lut8Params lp{dev, alloc, cache, smp, lut_img, lut_ext, lut_needs_init, 0.0f, query_xb1_weather_blend(owner),
                         0.0f};
  if (record_xb1_lut8_grading(owner, cmd, lp)) {
    lut_needs_init = false;
    out_lut_size = kLutDim;
    return true;
  }
  return false;
}

void destroy_xb1_lut8(const Renderer* owner) {
  std::lock_guard<std::mutex> lk(g_lut8_mutex);
  if (auto it = g_lut8_map.find(owner); it != g_lut8_map.end()) {
    destroy_lut8_state(it->second);
    g_lut8_map.erase(it);
  }
  g_owner_meta.erase(owner);
}

}  // namespace carview::detail
