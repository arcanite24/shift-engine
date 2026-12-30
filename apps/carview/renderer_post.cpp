#include "render/post_luminance.h"
#include "render/xb1_bloom_pass.h"
#include "render/xb1_lut8_grading_pass.h"
#include "renderer_internal.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>

#include "bloom_down_frag_spv.h"
#include "bloom_up_frag_spv.h"
#include "post_composite_vert_spv.h"
#include "post_frag_spv.h"
#include "post_vert_spv.h"

namespace carview {
namespace {

#ifdef __ANDROID__
constexpr VkBool32 kMobilePostFast = VK_TRUE;
#else
constexpr VkBool32 kMobilePostFast = VK_FALSE;
#endif
struct VirtualMirrorHookState {
  VkImageView view = VK_NULL_HANDLE;
  bool active = false;
};

std::mutex g_vmirror_mutex;
std::unordered_map<const Renderer*, VirtualMirrorHookState> g_vmirror_map;
std::atomic<bool> g_vmirror_active_fast{false};
std::atomic<const Renderer*> g_vmirror_owner_fast{nullptr};
void refresh_vmirror_fast() {
  const Renderer* owner = nullptr;
  for (const auto& [k, v] : g_vmirror_map)
    if (v.view != VK_NULL_HANDLE && v.active) owner = k;
  g_vmirror_owner_fast.store(owner, std::memory_order_release);
  g_vmirror_active_fast.store(owner != nullptr, std::memory_order_release);
}
}  // namespace
namespace detail {
void register_virtual_mirror(const Renderer* r, VkImageView view) {
  std::lock_guard<std::mutex> lock(g_vmirror_mutex);
  g_vmirror_map[r].view = view;
  refresh_vmirror_fast();
}
void unregister_virtual_mirror(const Renderer* r) {
  std::lock_guard<std::mutex> lock(g_vmirror_mutex);
  g_vmirror_map.erase(r);
  refresh_vmirror_fast();
}
void set_virtual_mirror_active(const Renderer* r, bool active) {
  std::lock_guard<std::mutex> lock(g_vmirror_mutex);
  if (auto it = g_vmirror_map.find(r); it != g_vmirror_map.end()) it->second.active = active;
  refresh_vmirror_fast();
}
}  // namespace detail

void Renderer::set_post_lut(std::span<const uint8_t> rgba, uint32_t size) {
  if (size < 2 || size > 65) return;
  const size_t want = size_t(size) * size * size * 4u;
  if (rgba.size() < want) return;
  lut_pending_.assign(rgba.begin(), rgba.begin() + ptrdiff_t(want));
  lut_pending_size_ = size;
  lut_dirty_ = true;
}

bool Renderer::ensure_lut_image(uint32_t size, std::string& error) {
  if (size < 2 || size > 65) return false;
  if (lut3d_.image && size <= lut_tex_extent_) {
    lut_image_size_ = size;
    return true;
  }
  if (device_ && frames_submitted_ > frames_done_) wait_idle();
  destroy_image(lut3d_);
  const uint32_t alloc_ext = std::max(size, 33u);
  VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  info.imageType = VK_IMAGE_TYPE_3D;
  info.format = VK_FORMAT_R8G8B8A8_UNORM;
  info.extent = {alloc_ext, alloc_ext, alloc_ext};
  info.mipLevels = 1;
  info.arrayLayers = 1;
  info.samples = VK_SAMPLE_COUNT_1_BIT;
  info.tiling = VK_IMAGE_TILING_OPTIMAL;
  info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  VmaAllocationCreateInfo alloc{};
  alloc.usage = VMA_MEMORY_USAGE_AUTO;
  VmaAllocationInfo alloc_info{};
  VK_TRY(vmaCreateImage(allocator_, &info, &alloc, &lut3d_.image, &lut3d_.allocation, &alloc_info),
         "vmaCreateImage (3D LUT)");
  lut3d_.bytes = alloc_info.size;
  VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  view.image = lut3d_.image;
  view.viewType = VK_IMAGE_VIEW_TYPE_3D;
  view.format = VK_FORMAT_R8G8B8A8_UNORM;
  view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VK_TRY(vkCreateImageView(device_, &view, nullptr, &lut3d_.view), "vkCreateImageView (3D LUT)");
  lut_tex_extent_ = alloc_ext;
  lut_image_size_ = size;
  lut_needs_layout_init_ = true;
  if (post_pool_ && post_sampler_) {
    std::vector<VkDescriptorImageInfo> imgs(kPostSetCount);
    std::vector<VkWriteDescriptorSet> writes(kPostSetCount);
    for (uint32_t s = 0; s < kPostSetCount; ++s) {
      imgs[s] = {post_sampler_, lut3d_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      writes[s] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      writes[s].dstSet = post_sets_[s];
      writes[s].dstBinding = 2;
      writes[s].descriptorCount = 1;
      writes[s].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
      writes[s].pImageInfo = &imgs[s];
    }
    vkUpdateDescriptorSets(device_, kPostSetCount, writes.data(), 0, nullptr);
  }
  return true;
}

bool Renderer::rebuild_post_final_pipeline(std::string& error) {
  if (!device_ || !post_layout_) return true;
  if (post_final_) {
    vkDestroyPipeline(device_, post_final_, nullptr);
    post_final_ = VK_NULL_HANDLE;
  }
  if (post_final_fast_) {
    vkDestroyPipeline(device_, post_final_fast_, nullptr);
    post_final_fast_ = VK_NULL_HANDLE;
  }
  auto make_module = [&](const uint32_t* code, size_t bytes, VkShaderModule& module) {
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = bytes;
    info.pCode = code;
    return vkCreateShaderModule(device_, &info, nullptr, &module);
  };
  VkShaderModule vert = VK_NULL_HANDLE, frag = VK_NULL_HANDLE;
  VK_TRY(make_module(kPost_composite_vert_spv, sizeof(kPost_composite_vert_spv), vert), "post vertex shader");
  if (make_module(kPost_frag_spv, sizeof(kPost_frag_spv), frag) != VK_SUCCESS) {
    vkDestroyShaderModule(device_, vert, nullptr);
    error = "post fragment shader failed";
    return false;
  }
  VkPipelineVertexInputStateCreateInfo vertex_input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  viewport.viewportCount = viewport.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  raster.polygonMode = VK_POLYGON_MODE_FILL;
  raster.cullMode = VK_CULL_MODE_NONE;
  raster.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  VkPipelineColorBlendAttachmentState attachment{};
  attachment.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  blend.attachmentCount = 1;
  blend.pAttachments = &attachment;
  const VkDynamicState dynamic_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dynamic.dynamicStateCount = 2;
  dynamic.pDynamicStates = dynamic_states;
  const VkPipelineShaderStageCreateInfo stages[2] = {
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vert, "main",
       nullptr},
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main",
       nullptr}};
  const VkFormat out_fmt = color_format_;
  VkPipelineRenderingCreateInfo render_info{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  render_info.colorAttachmentCount = 1;
  render_info.pColorAttachmentFormats = &out_fmt;
  VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  info.pNext = &render_info;
  info.stageCount = 2;
  info.pStages = stages;
  info.pVertexInputState = &vertex_input;
  info.pInputAssemblyState = &assembly;
  info.pViewportState = &viewport;
  info.pRasterizationState = &raster;
  info.pMultisampleState = &multisample;
  info.pDepthStencilState = &depth;
  info.pColorBlendState = &blend;
  info.pDynamicState = &dynamic;
  info.layout = post_layout_;
  struct PostSpecData {
    VkBool32 composite_only, enable_sota, hable_only, mobile_fast;
  };
  const PostSpecData fast_spec_data{VK_TRUE, VK_FALSE, VK_TRUE, kMobilePostFast};
  const VkSpecializationMapEntry fast_spec_map[4] = {
      {0, offsetof(PostSpecData, composite_only), sizeof(VkBool32)},
      {1, offsetof(PostSpecData, enable_sota), sizeof(VkBool32)},
      {2, offsetof(PostSpecData, hable_only), sizeof(VkBool32)},
      {4, offsetof(PostSpecData, mobile_fast), sizeof(VkBool32)},
  };
  const VkSpecializationInfo fast_spec{4, fast_spec_map, sizeof(PostSpecData), &fast_spec_data};
  const VkPipelineShaderStageCreateInfo stages_fast[2] = {
      stages[0],
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main",
       &fast_spec}};
  VkGraphicsPipelineCreateInfo infos[2] = {info, info};
  infos[1].pStages = stages_fast;
  VkPipeline pipes[2] = {};
  const VkResult result = vkCreateGraphicsPipelines(device_, pipeline_cache_, 2, infos, nullptr, pipes);
  post_final_ = pipes[0];
  post_final_fast_ = pipes[1];
  vkDestroyShaderModule(device_, vert, nullptr);
  vkDestroyShaderModule(device_, frag, nullptr);
  VK_TRY(result, "post final pipeline");
  return true;
}

bool Renderer::create_post(std::string& error) {
  if (post_final_) return true;
  if (post_layout_) return rebuild_post_final_pipeline(error);
  // Create auto-exposure targets (16x16 + 1x1 ping-pong) and 33x33x33 3D LUT once
  // (holds 16^3, 17^3, 32^3, and 33^3 LUTs in-place without ever recreating or stalling).
  const VkFormat bfmt = bloom_format();
  // Select a high-precision 2-channel float format with linear filtering for lum_16_ / lum_adapt_
  // (mode 3 outputs (lum*w, w) and mode 4 performs 8x8 bilinear reduction) instead of 6-bit-mantissa
  // B10G11R11_UFLOAT so dark night luminances (< 0.02) do not quantize or stall adaptation.
  VkFormat lum_fmt = bfmt;
  {
    const VkFormatFeatureFlags need =
        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    const VkFormat candidates[3] = {
        VK_FORMAT_R32G32_SFLOAT,
        VK_FORMAT_R16G16_SFLOAT,
        VK_FORMAT_R16G16B16A16_SFLOAT,
    };
    for (VkFormat cand : candidates) {
      VkFormatProperties fp{};
      vkGetPhysicalDeviceFormatProperties(physical_, cand, &fp);
      if ((fp.optimalTilingFeatures & need) == need) {
        lum_fmt = cand;
        break;
      }
    }
  }
  const VkImageUsageFlags lum_usage =
      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
      VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  if (!create_image(16, 16, 1, lum_fmt, VK_SAMPLE_COUNT_1_BIT, lum_usage, VK_IMAGE_ASPECT_COLOR_BIT, lum_16_) ||
      !create_image(1, 1, 1, lum_fmt, VK_SAMPLE_COUNT_1_BIT, lum_usage, VK_IMAGE_ASPECT_COLOR_BIT,
                    lum_adapt_[0]) ||
      !create_image(1, 1, 1, lum_fmt, VK_SAMPLE_COUNT_1_BIT, lum_usage, VK_IMAGE_ASPECT_COLOR_BIT,
                    lum_adapt_[1])) {
    error = "post luminance targets";
    return false;
  }
  // Create 33x33x33 3D RGBA8 LUT backing image (143 KiB) + initial 16^3 identity ramp.
  {
    constexpr uint32_t kDefaultLutExtent = 33;
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_3D;
    info.format = VK_FORMAT_R8G8B8A8_UNORM;
    info.extent = {kDefaultLutExtent, kDefaultLutExtent, kDefaultLutExtent};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO;
    VmaAllocationInfo alloc_info{};
    VK_TRY(vmaCreateImage(allocator_, &info, &alloc, &lut3d_.image, &lut3d_.allocation, &alloc_info),
           "vmaCreateImage (3D LUT)");
    lut3d_.bytes = alloc_info.size;
    lut_tex_extent_ = kDefaultLutExtent;
    lut_image_size_ = 16;
    lut_needs_layout_init_ = false;
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = lut3d_.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_3D;
    view.format = VK_FORMAT_R8G8B8A8_UNORM;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VK_TRY(vkCreateImageView(device_, &view, nullptr, &lut3d_.view), "vkCreateImageView (3D LUT)");

    constexpr VkDeviceSize kLutBytes = 16 * 16 * 16 * 4;
    Buffer lut_staging;
    if (!create_buffer(kLutBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, lut_staging)) {
      error = "3D LUT staging buffer";
      return false;
    }
    void* lut_staging_mapped = nullptr;
    VK_TRY(vmaMapMemory(allocator_, lut_staging.allocation, &lut_staging_mapped), "map 3D LUT staging");
    // Fill identity ramp by default.
    auto* dst = static_cast<uint8_t*>(lut_staging_mapped);
    for (uint32_t b = 0; b < 16; ++b)
      for (uint32_t g = 0; g < 16; ++g)
        for (uint32_t r = 0; r < 16; ++r) {
          const size_t o = ((size_t(b) * 16 + g) * 16 + r) * 4;
          dst[o + 0] = uint8_t(std::lround(double(r) * 255.0 / 15.0));
          dst[o + 1] = uint8_t(std::lround(double(g) * 255.0 / 15.0));
          dst[o + 2] = uint8_t(std::lround(double(b) * 255.0 / 15.0));
          dst[o + 3] = 255;
        }
    const bool ok = submit_once([&](VkCommandBuffer cmd) {
      image_barrier(cmd, lut3d_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                    VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
      VkBufferImageCopy reg{};
      reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      reg.imageExtent = {16, 16, 16};
      vkCmdCopyBufferToImage(cmd, lut_staging.buffer, lut3d_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
      image_barrier(cmd, lut3d_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
      // Clear lum_adapt_[0..1] to neutral initial luminance and transition to SHADER_READ_ONLY_OPTIMAL.
      const VkClearColorValue init_lum{{0.35f, 0.35f, 0.0f, 1.0f}};
      const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      for (int i = 0; i < 2; ++i) {
        image_barrier(cmd, lum_adapt_[i].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                      VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        vkCmdClearColorImage(cmd, lum_adapt_[i].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &init_lum, 1, &range);
        image_barrier(cmd, lum_adapt_[i].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                      VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
      }
    });
    vmaUnmapMemory(allocator_, lut_staging.allocation);
    destroy_buffer(lut_staging);
    if (!ok) {
      error = "3D LUT initial upload";
      return false;
    }
    lum_reset_ = true;
  }

  VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
  sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  VK_TRY(vkCreateSampler(device_, &sampler, nullptr, &post_sampler_), "post sampler");
  VkSamplerCreateInfo dsampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  dsampler.magFilter = dsampler.minFilter = VK_FILTER_NEAREST;
  dsampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  dsampler.addressModeU = dsampler.addressModeV = dsampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  dsampler.maxLod = VK_LOD_CLAMP_NONE;
  VK_TRY(vkCreateSampler(device_, &dsampler, nullptr, &post_depth_sampler_), "post depth sampler");
  constexpr VkDeviceSize kOpticalUboBytes = 17 * 16;  // 17 vec4s = 272 bytes
  static_assert(kOpticalUboBytes <= kOpticalUboStride);
  if (!create_buffer(kOpticalUboStride * kFramesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, post_optical_buf_) ||
      vmaMapMemory(allocator_, post_optical_buf_.allocation, &post_optical_mapped_) != VK_SUCCESS) {
    error = "post optical UBO";
    return false;
  }
  const VkDescriptorSetLayoutBinding bindings[13] = {
      {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
       nullptr},
      {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {5, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
       nullptr},
      {6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {8, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {9, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {10, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {11, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {12, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
  VkDescriptorSetLayoutCreateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set.bindingCount = 13;
  set.pBindings = bindings;
  VK_TRY(vkCreateDescriptorSetLayout(device_, &set, nullptr, &post_set_layout_), "post set layout");
  VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 128};
  VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  layout.setLayoutCount = 1;
  layout.pSetLayouts = &post_set_layout_;
  layout.pushConstantRangeCount = 1;
  layout.pPushConstantRanges = &push;
  VK_TRY(vkCreatePipelineLayout(device_, &layout, nullptr, &post_layout_), "post pipeline layout");
  const VkDescriptorPoolSize pool_sizes[2] = {
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kPostSetCount * 12},
      {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, kPostSetCount}};
  VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool.maxSets = kPostSetCount;
  pool.poolSizeCount = 2;
  pool.pPoolSizes = pool_sizes;
  VK_TRY(vkCreateDescriptorPool(device_, &pool, nullptr, &post_pool_), "post descriptor pool");
  VkDescriptorSetLayout layouts[kPostSetCount];
  for (uint32_t i = 0; i < kPostSetCount; ++i) layouts[i] = post_set_layout_;
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  alloc.descriptorPool = post_pool_;
  alloc.descriptorSetCount = kPostSetCount;
  alloc.pSetLayouts = layouts;
  VK_TRY(vkAllocateDescriptorSets(device_, &alloc, post_sets_), "post descriptor sets");
  {
    VkImageView vm_view = lum_adapt_[1].view;
    {
      std::lock_guard<std::mutex> lock(g_vmirror_mutex);
      auto it = g_vmirror_map.find(this);
      if (it != g_vmirror_map.end() && it->second.view != VK_NULL_HANDLE) vm_view = it->second.view;
    }
    VkDescriptorImageInfo vm_imgs[kPostSetCount];
    VkWriteDescriptorSet vm_writes[kPostSetCount];
    for (uint32_t s = 0; s < kPostSetCount; ++s) {
      vm_imgs[s] = {post_sampler_, vm_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      vm_writes[s] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      vm_writes[s].dstSet = post_sets_[s];
      vm_writes[s].dstBinding = 12;
      vm_writes[s].descriptorCount = 1;
      vm_writes[s].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
      vm_writes[s].pImageInfo = &vm_imgs[s];
    }
    vkUpdateDescriptorSets(device_, kPostSetCount, vm_writes, 0, nullptr);
  }

  auto make_module = [&](const uint32_t* code, size_t bytes, VkShaderModule& module) {
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = bytes;
    info.pCode = code;
    return vkCreateShaderModule(device_, &info, nullptr, &module);
  };
  VkShaderModule vert = VK_NULL_HANDLE, vert_comp = VK_NULL_HANDLE, frag = VK_NULL_HANDLE, frag_bdown = VK_NULL_HANDLE,
                 frag_bup = VK_NULL_HANDLE;
  VK_TRY(make_module(kPost_vert_spv, sizeof(kPost_vert_spv), vert), "post vertex shader");
  VK_TRY(make_module(kPost_composite_vert_spv, sizeof(kPost_composite_vert_spv), vert_comp), "post composite vertex");
  VK_TRY(make_module(kPost_frag_spv, sizeof(kPost_frag_spv), frag), "post fragment shader");
  VK_TRY(make_module(kBloom_down_frag_spv, sizeof(kBloom_down_frag_spv), frag_bdown), "bloom down shader");
  VK_TRY(make_module(kBloom_up_frag_spv, sizeof(kBloom_up_frag_spv), frag_bup), "bloom up shader");
  VkPipelineVertexInputStateCreateInfo vertex_input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  viewport.viewportCount = viewport.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  raster.polygonMode = VK_POLYGON_MODE_FILL;
  raster.cullMode = VK_CULL_MODE_NONE;
  raster.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  VkPipelineColorBlendAttachmentState attachment{};
  attachment.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  blend.attachmentCount = 1;
  blend.pAttachments = &attachment;
  const VkDynamicState dynamic_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dynamic.dynamicStateCount = 2;
  dynamic.pDynamicStates = dynamic_states;
  struct PostSpecData {
    VkBool32 composite_only, enable_sota, hable_only, viewport_drs, mobile_fast;
  };
  const PostSpecData quarter_spec_data{VK_FALSE, VK_TRUE, VK_FALSE, VK_TRUE, VK_FALSE};
  const PostSpecData fast_spec_data{VK_TRUE, VK_FALSE, VK_TRUE, VK_FALSE, kMobilePostFast};
  const PostSpecData fast_drs_spec_data{VK_TRUE, VK_FALSE, VK_TRUE, VK_TRUE, kMobilePostFast};
  const VkSpecializationMapEntry fast_spec_map[5] = {
      {0, offsetof(PostSpecData, composite_only), sizeof(VkBool32)},
      {1, offsetof(PostSpecData, enable_sota), sizeof(VkBool32)},
      {2, offsetof(PostSpecData, hable_only), sizeof(VkBool32)},
      {3, offsetof(PostSpecData, viewport_drs), sizeof(VkBool32)},
      {4, offsetof(PostSpecData, mobile_fast), sizeof(VkBool32)},
  };
  const VkSpecializationInfo quarter_spec{5, fast_spec_map, sizeof(PostSpecData), &quarter_spec_data};
  const VkSpecializationInfo fast_spec{5, fast_spec_map, sizeof(PostSpecData), &fast_spec_data};
  const VkSpecializationInfo fast_drs_spec{5, fast_spec_map, sizeof(PostSpecData), &fast_drs_spec_data};
  const VkFormat formats[8] = {lum_fmt, bfmt, bfmt, color_format_, VK_FORMAT_R8G8B8A8_UNORM, color_format_,
                               VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM};
  const VkShaderModule fmods[8] = {frag, frag_bdown, frag_bup, frag, frag, frag, frag, frag};
#ifdef __ANDROID__
  const VkSpecializationInfo* fspecs[8] = {&quarter_spec, &fast_spec, &fast_spec, nullptr,
                                           nullptr,       &fast_spec, &fast_spec, &fast_drs_spec};
#else
  const VkSpecializationInfo* fspecs[8] = {&quarter_spec, nullptr, nullptr, nullptr, nullptr, &fast_spec, &fast_spec,
                                           &fast_drs_spec};
#endif
  VkPipelineShaderStageCreateInfo stages[8][2]{};
  VkPipelineRenderingCreateInfo render_infos[8]{};
  VkGraphicsPipelineCreateInfo infos[8]{};
  for (int i = 0; i < 8; ++i) {
    stages[i][0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                    nullptr,
                    0,
                    VK_SHADER_STAGE_VERTEX_BIT,
                    (fmods[i] == frag) ? vert_comp : vert,
                    "main",
                    nullptr};
    stages[i][1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT,
                    fmods[i], "main", fspecs[i]};
    render_infos[i] = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    render_infos[i].colorAttachmentCount = 1;
    render_infos[i].pColorAttachmentFormats = &formats[i];
    infos[i] = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    infos[i].pNext = &render_infos[i];
    infos[i].stageCount = 2;
    infos[i].pStages = stages[i];
    infos[i].pVertexInputState = &vertex_input;
    infos[i].pInputAssemblyState = &assembly;
    infos[i].pViewportState = &viewport;
    infos[i].pRasterizationState = &raster;
    infos[i].pMultisampleState = &multisample;
    infos[i].pDepthStencilState = &depth;
    infos[i].pColorBlendState = &blend;
    infos[i].pDynamicState = &dynamic;
    infos[i].layout = post_layout_;
  }
  VkPipeline pipes[8] = {};
  const VkResult result = vkCreateGraphicsPipelines(device_, pipeline_cache_, 8, infos, nullptr, pipes);
  post_quarter_ = pipes[0];
  post_bloom_down_ = pipes[1];
  post_bloom_up_ = pipes[2];
  post_final_ = pipes[3];
  post_final_sdr_ = pipes[4];
  post_final_fast_ = pipes[5];
  post_final_sdr_fast_ = pipes[6];
  post_final_sdr_fast_drs_ = pipes[7];
  for (VkShaderModule m : {vert, vert_comp, frag, frag_bdown, frag_bup}) vkDestroyShaderModule(device_, m, nullptr);
  VK_TRY(result, "post pipelines");
  return true;
}

void Renderer::record_post(VkCommandBuffer cmd, VkImageView final_view, VkPipeline pipe, float out_alpha,
                           VkPipeline inline_ui_pipe, const float* inline_ui_xform) {
  const PostSettings& s = options_.post;
  const uint32_t aw = active_render_width(), ah = active_render_height();
  const float vp_uv_sc = viewport_uv_scale();
  if (post_optical_buf_.buffer) {
    struct PostOpticalUbo {
      float flags_near[4], mblur[4], dof[4], sun[4], sun_color[4];
      float vig_top_col[4], vig_top_geom[4], vig_top_rot[4];
      float vig_bot_col[4], vig_bot_geom[4], vig_bot_rot[4];
      float texel_size[4], modern_p[4], sota_p[4], phase_b[4], display_p[4], screen_fade[4];
    };
    static_assert(sizeof(PostOpticalUbo) == 272);
    const bool mb_on = s.motion_blur && (graphics_.velocity_blur != modern::VelocityBlur::kOff) && motion_vec_.view;
    const bool mb_ret = mb_on && graphics_.velocity_blur == modern::VelocityBlur::kRetail;
    const float mb_taps =
        !mb_on ? 0.0f
               : (mb_ret ? (s.motion_blur_per_pixel_5tap ? 6.0f : 5.0f)
                         : (mblur_neighbor_.view ? float(modern::velocity_blur_taps(graphics_.velocity_blur)) : 0.f));
    const uint32_t oflags = ((s.motion_blur_directional ? (mb_taps > 0.5f) : s.motion_blur) ? 1u : 0u) |
                            (s.dof ? 2u : 0u) | (s.god_rays ? 4u : 0u) | (s.lens_flare ? 8u : 0u) |
                            (options_.reverse_z ? 16u : 0u) | (s.paired_vignette ? 32u : 0u) |
                            (s.motion_blur_directional ? 64u : 0u) | (s.backdrop_blur ? (128u | 2u) : 0u);
    PostOpticalUbo u{};
    auto set4 = [](float d[4], float x, float y, float z, float w) { d[0] = x, d[1] = y, d[2] = z, d[3] = w; };
    set4(u.flags_near, float(oflags), (cam_vp_set_ && cam_near_ > 0.01f) ? cam_near_ : s.near_plane, s.contrast,
         s.brightness);
    u.mblur[0] = s.motion_blur_center[0], u.mblur[1] = s.motion_blur_center[1];
    // The camera's rotation against the world, not against the player car.
    float clip_from_world[16];
    motion_math::clip_from_world(cam_vp_, motion_scene_.has_world_transform, motion_scene_.world_transform,
                                 clip_from_world);
    if (s.motion_blur_directional) {
      // Camera motion blur (FEEL-31): xy carries camera screen motion over last frame, capped at 4%.
      float m[2] = {0.0f, 0.0f};
      if (!(cam_vp_set_ && post_prev_vp_valid_ &&
            motion_math::camera_rotation_uv_motion(post_prev_vp_, clip_from_world, m)))
        m[0] = m[1] = 0.0f;
      const float len = std::sqrt(m[0] * m[0] + m[1] * m[1]);
      if (len > 0.04f) m[0] *= 0.04f / len, m[1] *= 0.04f / len;
      u.mblur[0] = m[0], u.mblur[1] = m[1];
    }
    if (cam_vp_set_) {
      std::memcpy(post_prev_vp_, clip_from_world, sizeof(post_prev_vp_));
      post_prev_vp_valid_ = true;
    }
    u.mblur[2] = s.motion_blur_strength, u.mblur[3] = motion_scene_.has_player_car ? 0.0f : s.motion_blur_car_protect;
    float eff_dof_blur = s.dof_max_blur;
    if (s.backdrop_blur && s.backdrop_blur_radius > 0.0f)
      eff_dof_blur = std::max(eff_dof_blur, std::clamp(s.backdrop_blur_radius / 6.0f, 0.0f, 1.0f));
    set4(u.dof, s.dof_focal_distance, s.dof_focal_range, eff_dof_blur, s.sepia);
    set4(u.sun, s.sun_screen_uv[0], s.sun_screen_uv[1], s.sun_visibility, s.god_ray_strength);
    set4(u.sun_color, s.sun_scatter_color[0], s.sun_scatter_color[1], s.sun_scatter_color[2], s.lens_flare_strength);
    set4(u.vig_top_col, s.vig_top_color[0], s.vig_top_color[1], s.vig_top_color[2], s.vig_top_opacity);
    set4(u.vig_top_geom, s.vig_top_center[0], s.vig_top_center[1], s.vig_top_radius[0], s.vig_top_radius[1]);
    set4(u.vig_top_rot, std::cos(s.vig_top_rot), std::sin(s.vig_top_rot), s.vig_top_feather, float(lut_tex_extent_));
    set4(u.vig_bot_col, s.vig_bot_color[0], s.vig_bot_color[1], s.vig_bot_color[2], s.vig_bot_opacity);
    set4(u.vig_bot_geom, s.vig_bot_center[0], s.vig_bot_center[1], s.vig_bot_radius[0], s.vig_bot_radius[1]);
    const bool vm_on = g_vmirror_active_fast.load(std::memory_order_acquire) &&
                       g_vmirror_owner_fast.load(std::memory_order_acquire) == this;
    set4(u.vig_bot_rot, std::cos(s.vig_bot_rot), std::sin(s.vig_bot_rot), s.vig_bot_feather, vm_on ? 1.0f : 0.0f);
    set4(u.texel_size, aw ? 1.0f / float(aw) : 1.0f / 1280.0f, ah ? 1.0f / float(ah) : 1.0f / 720.0f, s.time_sec,
         stochastic_jitter());
    // Gate raster screen-space passes off when hardware RT is active (matches renderer_frame.cpp).
    const bool rt_active = options_.post.enabled && (post_final_ != VK_NULL_HANDLE) &&
                           (active_rt_mode() != rt::RtMode::kOff) && bool(scene_.record_rt);
    const bool ssao_on = !rt_active && modern_ready_ && (graphics_.ssao != modern::SsaoQuality::kOff) &&
                         ao_raw_.view && ao_tmp_.view;
    const float ao_strength = !ssao_on                                        ? 0.0f
                              : graphics_.ssao == modern::SsaoQuality::kLow   ? 0.50f
                              : graphics_.ssao == modern::SsaoQuality::kMedium ? 0.72f
                              : graphics_.ssao == modern::SsaoQuality::kHigh  ? 0.88f
                              : graphics_.ssao == modern::SsaoQuality::kUltra ? 0.96f
                                                                              : 0.0f;
    const bool xb1_lut =
        (uint8_t(graphics_.nextgen.bloom_grading) >= 2u) && !s.output_no_gamma_sqrt && graphics_.lut.empty();
    set4(u.modern_p, ao_strength, xb1_lut ? 16.0f : float(lut_image_size_),
         xb1_lut ? std::max(lut_strength_, 1.0f) : lut_strength_, out_alpha);
    const bool sscs_on = !rt_active && modern_ready_ && sscs_pipe_ &&
                         (graphics_.contact_shadows != modern::ContactShadows::kOff) && sscs_.view;
    const float sscs_strength = !sscs_on                                                        ? 0.0f
                                : graphics_.contact_shadows == modern::ContactShadows::kLow     ? 0.70f
                                : graphics_.contact_shadows == modern::ContactShadows::kHigh    ? 0.85f
                                : graphics_.contact_shadows == modern::ContactShadows::kUltra   ? 0.95f
                                                                                                : 0.0f;
    u.sota_p[0] = float(int(graphics_.tonemapper)), u.sota_p[1] = sscs_strength, u.sota_p[2] = mb_taps;
    u.sota_p[3] = !ssao_on ? 0.0f
                           : ((graphics_.ssao == modern::SsaoQuality::kHigh ||
                               graphics_.ssao == modern::SsaoQuality::kUltra)
                                  ? 1.0f
                                  : 0.55f);
    const bool ssr_on = !rt_active && modern_ready_ && ssr_pipe_ &&
                        (graphics_.ssr != modern::SsrQuality::kOff) && ssr_raw_.view && ssr_blur_.view;
    const bool vol_on = !rt_active && modern_ready_ && vol_pipe_ &&
                        (graphics_.volumetric_fog != modern::VolumetricFog::kOff) && vol_raw_.view && vol_blur_.view &&
                        vol_ubo_.buffer && vol_state_valid_;
    u.phase_b[0] = ssr_on ? (graphics_.ssr == modern::SsrQuality::kFull ? 0.90f : 0.80f) : 0.0f;
    u.phase_b[1] = vol_on ? 1.0f : 0.0f;
    u.phase_b[2] = vol_width_ ? 1.0f / float(vol_width_) : 0.0f;
    u.phase_b[3] = vol_height_ ? 1.0f / float(vol_height_) : 0.0f;
    const bool need_hdr_stage =
        hdr_mode_ != modern::HdrMode::kOff || graphics_.hdr_compare || hdr_pattern_ != 0u;
    const float cockpit_w = (!s.output_no_gamma_sqrt && detail::is_cockpit_camera_active(this)) ? 1.0f : 0.0f;
    set4(u.display_p, !need_hdr_stage ? display_brightness_offset_ : 0.0f, 0.25f * cockpit_w, 0.40f * cockpit_w,
         (vp_uv_sc < 0.999f) ? vp_uv_sc : 0.0f);
    for (int k = 0; k < 4; ++k) u.screen_fade[k] = std::clamp(s.screen_fade_rgba[k], 0.0f, 1.0f);
    if (post_optical_mapped_) {
      std::memcpy(static_cast<uint8_t*>(post_optical_mapped_) + size_t(slot_ * kOpticalUboStride), &u, sizeof u);
    }
  }
  // Upload updated N^3 3D LUT when dirty (zero pipeline stall).
  const size_t want_lut_bytes = size_t(lut_image_size_) * lut_image_size_ * lut_image_size_ * 4u;
  if (lut_dirty_ && lut_pending_size_ == lut_image_size_ && lut_pending_.size() == want_lut_bytes) {
    FrameSlot& fs = slot();
    if (fs.lut_staging.size < want_lut_bytes) {
      if (fs.lut_staging_mapped) vmaUnmapMemory(allocator_, fs.lut_staging.allocation);
      fs.lut_staging_mapped = nullptr;
      destroy_buffer(fs.lut_staging);
      if (create_buffer(want_lut_bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, fs.lut_staging) &&
          vmaMapMemory(allocator_, fs.lut_staging.allocation, &fs.lut_staging_mapped) != VK_SUCCESS)
        fs.lut_staging_mapped = nullptr;
    }
  }
  if (lut_dirty_ && slot().lut_staging_mapped && lut_pending_size_ == lut_image_size_ &&
      lut_pending_.size() == want_lut_bytes) {
    lut_dirty_ = false;
    std::memcpy(slot().lut_staging_mapped, lut_pending_.data(), lut_pending_.size());
    const VkImageLayout src_layout =
        lut_needs_layout_init_ ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const VkPipelineStageFlags2 src_stage =
        lut_needs_layout_init_ ? VK_PIPELINE_STAGE_2_NONE : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    const VkAccessFlags2 src_acc = lut_needs_layout_init_ ? VK_ACCESS_2_NONE : VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    lut_needs_layout_init_ = false;
    image_barrier(cmd, lut3d_.image, VK_IMAGE_ASPECT_COLOR_BIT, src_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  src_stage, src_acc, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy reg{};
    reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    reg.imageExtent = {lut_image_size_, lut_image_size_, lut_image_size_};
    vkCmdCopyBufferToImage(cmd, slot().lut_staging.buffer, lut3d_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
    image_barrier(cmd, lut3d_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  } else if (lut_needs_layout_init_ && lut3d_.image) {
    lut_needs_layout_init_ = false;
    image_barrier(cmd, lut3d_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                  VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  }

  auto finite_or = [](float v, float fallback) -> float { return std::isfinite(v) ? v : fallback; };
  const float safe_exposure = std::clamp(finite_or(s.exposure, 0.8f), -6.0f, 6.0f);
  const float safe_white = std::clamp(finite_or(s.white, 4.0f), 0.25f, 64.0f);
  const float safe_bloom_cutoff = std::clamp(finite_or(s.bloom_cutoff, 1.0f), 0.05f, 32.0f);
  const float safe_bloom_scale = std::clamp(finite_or(s.bloom_scale, 0.25f), 0.0f, 4.0f);
  const float safe_adapt_alpha = std::clamp(finite_or(s.adapt_alpha, 0.075f), 0.0f, 1.0f);
  const bool lut_perceptual = !graphics_.lut.empty() || (lut_image_size_ != 16u);
  const uint32_t ng_bg = uint8_t(graphics_.nextgen.bloom_grading);
  uint32_t flags = (s.bloom ? 1u : 0u) | (s.lut_enabled ? 2u : 0u) | (s.auto_exposure ? 4u : 0u) |
                   (lut_perceptual ? 8u : 0u) | (s.output_no_gamma_sqrt ? 16u : 0u) | (ng_bg >= 2u ? 64u : 0u);
  float eff_desat = std::clamp(finite_or(s.desaturate, 0.0f), 0.0f, 1.5f);
  float eff_balance[3] = {finite_or(s.balance[0], 1.0f), finite_or(s.balance[1], 1.0f), finite_or(s.balance[2], 1.0f)};
  if (s.backdrop_blur) {
    eff_desat *= (1.0f - std::clamp(finite_or(s.backdrop_blur_desat, 0.0f), 0.0f, 1.0f));
    const float tint_a = std::clamp(finite_or(s.backdrop_blur_tint[3], 0.0f), 0.0f, 1.0f);
    if (tint_a > 0.001f)
      for (int c = 0; c < 3; ++c)
        eff_balance[c] *= (1.0f - tint_a) + tint_a * std::clamp(finite_or(s.backdrop_blur_tint[c], 0.0f), 0.0f, 1.0f);
  }
  struct {
    float mode[4], abc[4], def[4], desat[4], bloom[4], balance[4], exp_keys[4], exp_ev[4];
  } push = {{0, 0, 0, 0},
            {finite_or(s.hable[0], 0.22f), finite_or(s.hable[1], 0.30f), finite_or(s.hable[2], 0.10f), safe_white},
            {finite_or(s.hable[3], 0.20f), finite_or(s.hable[4], 0.01f), finite_or(s.hable[5], 0.30f), safe_exposure},
            {finite_or(s.luminance[0], 0.2125f), finite_or(s.luminance[1], 0.7154f), finite_or(s.luminance[2], 0.0721f),
             eff_desat},
            {safe_bloom_cutoff, safe_bloom_scale, float(flags), std::max(finite_or(s.bloom_lower_grad, 0.0f), 0.0f)},
            {eff_balance[0], eff_balance[1], eff_balance[2],
             std::max(finite_or(s.bloom_upper_grad, 1.0f), 0.01f)},
            {finite_or(s.exp_keys[0], 0.5f), finite_or(s.exp_keys[1], 4.0f), finite_or(s.exp_keys[2], 16.0f),
             finite_or(s.exp_keys[3], 64.0f)},
            {finite_or(s.exp_ev[0], 1.0f), finite_or(s.exp_ev[1], 0.0f), finite_or(s.exp_ev[2], -0.8f),
             finite_or(s.exp_ev[3], -1.6f)}};
  static_assert(sizeof(push) == 128);
  if (detail::apply_xb1_post_grading_and_exposure(
          this, cmd, device_, allocator_, pipeline_cache_, post_sampler_, lut3d_.image, lut_tex_extent_,
          lut_needs_layout_init_, s.output_no_gamma_sqrt, ng_bg >= 2u && graphics_.lut.empty(), s.auto_exposure,
          push.abc, push.def, push.exp_keys, push.exp_ev, lut_image_size_)) {
    flags = (flags | 2u) & ~8u;
    push.bloom[2] = float(flags);
  }
  const auto color_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  const auto color_write = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
  const auto read_stage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                          VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  const auto read = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  auto to_read = [&](const Image& i) {
    image_barrier(cmd, i.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, color_stage, color_write, read_stage, read);
  };
  auto to_write = [&](const Image& i) {
    image_barrier(cmd, i.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, read_stage, VK_ACCESS_2_NONE, color_stage, color_write);
  };
  auto pass = [&](VkImageView target, uint32_t w, uint32_t h, VkPipeline pipeline, VkDescriptorSet set, float mode,
                  float dx, float dy, float mw = 0.0f, bool draw_inline_ui = false) {
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = target;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea = {{0, 0}, {w, h}};
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &rendering);
    VkViewport viewport{0, 0, float(w), float(h), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, {w, h}};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    const uint32_t opt_dyn_off = uint32_t(slot_ * kOpticalUboStride);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, post_layout_, 0, 1, &set, 1, &opt_dyn_off);
    push.mode[0] = mode, push.mode[1] = dx, push.mode[2] = dy, push.mode[3] = mw;
    vkCmdPushConstants(cmd, post_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push,
                       &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    if (draw_inline_ui && inline_ui_pipe && inline_ui_xform) {
      draw_ui_in_pass(cmd, inline_ui_pipe, inline_ui_xform);
    }
    vkCmdEndRendering(cmd);
  };

  // hdr_ was transitioned to SHADER_READ_ONLY_OPTIMAL in record_scene before SSR/Volumetrics.

  // 1. Adaptive auto-exposure: 16x16 centre-weighted reduction -> 1x1 temporal adaptation.
#ifdef __ANDROID__
  const bool run_lum_update = s.auto_exposure && (lum_reset_ || (frames_submitted_ & 3ull) == 0ull);
  const float eff_adapt_alpha = lum_reset_ ? 1.0f : std::min(1.0f, safe_adapt_alpha * 4.0f);
#else
  const bool run_lum_update = s.auto_exposure;
  const float eff_adapt_alpha = lum_reset_ ? 1.0f : safe_adapt_alpha;
#endif
  if (run_lum_update) {
    const detail::PostLumParams lp(device_, allocator_, pipeline_cache_, post_set_layout_, post_layout_, post_quarter_,
                                   post_sets_[0], lum_16_.image, lum_16_.view, post_sampler_, post_depth_sampler_,
                                   ao_white_.view, depth_resolved_view(), lut3d_.view, lum_adapt_[1].view,
                                   post_optical_buf_.buffer, kOpticalUboStride, uint32_t(slot_ * kOpticalUboStride));
    if (!detail::record_full_coverage_lum16(this, cmd, lp, push.mode)) {
      to_write(lum_16_);
      pass(lum_16_.view, 16, 16, post_quarter_, post_sets_[0], 3, 0.25f / 16.0f, 0.25f / 16.0f);
      to_read(lum_16_);
    }
    to_write(lum_adapt_[0]);
    const float alpha = eff_adapt_alpha;
    lum_reset_ = false;
    pass(lum_adapt_[0].view, 1, 1, post_quarter_, post_sets_[1], 4, 0, 0, alpha);
    image_barrier(cmd, lum_adapt_[0].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, color_stage, color_write, VK_PIPELINE_STAGE_2_COPY_BIT,
                  VK_ACCESS_2_TRANSFER_READ_BIT);
    image_barrier(cmd, lum_adapt_[1].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, read_stage, read, VK_PIPELINE_STAGE_2_COPY_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageCopy cp{{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {}, {1, 1, 1}};
    vkCmdCopyImage(cmd, lum_adapt_[0].image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, lum_adapt_[1].image,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
    image_barrier(cmd, lum_adapt_[0].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                  VK_ACCESS_2_TRANSFER_READ_BIT, read_stage, read);
    image_barrier(cmd, lum_adapt_[1].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT, read_stage, read);
  }
  const float xb1_persist = std::clamp(finite_or(s.bloom_persist, 0.0f), 0.0f, 0.85f);
  if (s.bloom && ng_bg >= 1u && !s.output_no_gamma_sqrt && bloom_b_[0].image &&
      detail::record_xb1_bloom_if_active(this, cmd, device_, allocator_, pipeline_cache_, post_sampler_, hdr_.view,
                                         lum_adapt_[1].view, bloom_b_[0].image, bloom_w_[0], bloom_h_[0], render_width_,
                                         render_height_, slot_, vp_uv_sc, s.auto_exposure, push.def[3], push.exp_keys,
                                         push.exp_ev, xb1_persist)) {
    flags |= 32u;
    push.bloom[2] = float(flags);
    bloom_prev_valid_ = true, bloom_zero_cleared_ = false, mark(cmd, "bloom");
  } else if (s.bloom && bloom_a_[0].image && bloom_b_[0].image && post_bloom_down_ && post_bloom_up_) {
    Image& persist_img = bloom_b_[5].image ? bloom_b_[5] : bloom_b_[0];
    // On first bloom frame (or after resize), clear & transition persist target to SHADER_READ_ONLY_OPTIMAL
    // so binding 1 (`aux`) in post_sets_[2] is always in a valid readable layout.
    if (!bloom_prev_valid_) {
      const VkClearColorValue zero_col{{0.0f, 0.0f, 0.0f, 0.0f}};
      const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      image_barrier(cmd, persist_img.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, read_stage, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT);
      vkCmdClearColorImage(cmd, persist_img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero_col, 1, &range);
      image_barrier(cmd, persist_img.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT, read_stage, read);
    }
    // Downsample mip 0 (Karis average + soft-knee prefilter + temporal bloom_persist from previous mip-0 bright-pass).
#ifdef __ANDROID__
    constexpr uint32_t kActiveBloomLevels = 4u;
    const float raw_persist = 0.0f;
#else
    constexpr uint32_t kActiveBloomLevels = kBloomLevels;
    const float raw_persist = std::clamp(finite_or(s.bloom_persist, 0.0f), 0.0f, 0.35f);
#endif
    const bool use_persist = raw_persist > 0.005f;
    const float safe_persist = (bloom_prev_valid_ && use_persist) ? raw_persist : 0.0f;
    to_write(bloom_a_[0]);
    const float saved_abc0 = push.abc[0];
    if (vp_uv_sc < 0.999f) push.abc[0] = -vp_uv_sc;
    pass(bloom_a_[0].view, bloom_w_[0], bloom_h_[0], post_bloom_down_, post_sets_[2], 0.0f,
         1.0f / float(std::max(1u, render_width_)), 1.0f / float(std::max(1u, render_height_)), safe_persist);
    push.abc[0] = saved_abc0;
    if (use_persist && bloom_b_[5].image) {
      image_barrier(cmd, bloom_a_[0].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, color_stage, color_write, VK_PIPELINE_STAGE_2_COPY_BIT,
                    VK_ACCESS_2_TRANSFER_READ_BIT);
      image_barrier(cmd, bloom_b_[5].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, read_stage, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_COPY_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT);
      VkImageCopy bcp{};
      bcp.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      bcp.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      bcp.extent = {bloom_w_[0], bloom_h_[0], 1};
      vkCmdCopyImage(cmd, bloom_a_[0].image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, bloom_b_[5].image,
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bcp);
      image_barrier(cmd, bloom_a_[0].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                    VK_ACCESS_2_TRANSFER_READ_BIT, read_stage, read);
      image_barrier(cmd, bloom_b_[5].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT, read_stage, read);
    } else {
      to_read(bloom_a_[0]);
    }
    const bool retail_bloom_profile =
        (graphics_.tonemapper == modern::Tonemapper::kHable) &&
        (graphics_.ssao == modern::SsaoQuality::kOff) &&
        (graphics_.ssr == modern::SsrQuality::kOff) &&
        (graphics_.volumetric_fog == modern::VolumetricFog::kOff);
    for (uint32_t k = 1; k < kActiveBloomLevels; ++k) {
      to_write(bloom_a_[k]);
      pass(bloom_a_[k].view, bloom_w_[k], bloom_h_[k], post_bloom_down_, post_sets_[2 + k], float(k),
           1.0f / float(std::max(1u, bloom_w_[k - 1])), 1.0f / float(std::max(1u, bloom_h_[k - 1])), 0.0f);
      to_read(bloom_a_[k]);
    }
    float mip_w[kBloomLevels];
    float bloom_pyramid_scale = 0.0f, tent_radius = 1.0f;
    detail::compute_bloom_pyramid_weights(s.bloom_weights, kActiveBloomLevels, retail_bloom_profile, mip_w,
                                          bloom_pyramid_scale, tent_radius);
    for (int k = int(kActiveBloomLevels) - 2; k >= 0; --k) {
      const uint32_t set_idx = 8u + uint32_t((int(kBloomLevels) - 2) - k);
      const float w_cur = mip_w[k] * bloom_pyramid_scale;
      const float w_prev = (k == int(kActiveBloomLevels) - 2) ? (mip_w[k + 1] * bloom_pyramid_scale) : 1.0f;
      to_write(bloom_b_[k]);
      pass(bloom_b_[k].view, bloom_w_[k], bloom_h_[k], post_bloom_up_, post_sets_[set_idx], w_cur,
           tent_radius / float(std::max(1u, bloom_w_[k + 1])), tent_radius / float(std::max(1u, bloom_h_[k + 1])),
           w_prev);
      to_read(bloom_b_[k]);
    }
    bloom_prev_valid_ = true;
    bloom_zero_cleared_ = false;
    mark(cmd, "bloom");
  } else if (bloom_b_[0].image && !bloom_zero_cleared_) {
    bloom_prev_valid_ = false;
    bloom_zero_cleared_ = true;
    const VkClearColorValue zero_col{{0.0f, 0.0f, 0.0f, 0.0f}};
    const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    image_barrier(cmd, bloom_b_[0].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, read_stage, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdClearColorImage(cmd, bloom_b_[0].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero_col, 1, &range);
    image_barrier(cmd, bloom_b_[0].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT, read_stage, read);
  } else if (bloom_b_[0].image) {
    bloom_prev_valid_ = false;
  }

  // 3. Final composite (scene + McGuire MBlur + XeGTAO + SSCS + bloom -> exposure -> selected tonemapper -> LUT -> display).
  const bool use_fast_post = ng_bg < 2u && graphics_.ssao == modern::SsaoQuality::kOff &&
                             graphics_.contact_shadows == modern::ContactShadows::kOff &&
                             graphics_.ssr == modern::SsrQuality::kOff &&
                             graphics_.volumetric_fog == modern::VolumetricFog::kOff &&
                             (!s.motion_blur || graphics_.velocity_blur == modern::VelocityBlur::kOff) &&
                             graphics_.tonemapper == modern::Tonemapper::kHable;
  VkPipeline comp_pipe = pipe;
  if (use_fast_post) {
    if (pipe == post_final_ && post_final_fast_) comp_pipe = post_final_fast_;
    else if (pipe == post_final_sdr_)
      comp_pipe = (vp_uv_sc < 0.999f && post_final_sdr_fast_drs_)
                      ? post_final_sdr_fast_drs_
                      : (post_final_sdr_fast_ ? post_final_sdr_fast_ : pipe);
  }
  pass(final_view, aw, ah, comp_pipe, post_sets_[13], 2, 0, 0, s.vignette_amount,
       inline_ui_pipe != VK_NULL_HANDLE);
  mark(cmd, "post");
}

}  // namespace carview
