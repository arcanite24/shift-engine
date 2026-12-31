// Borrowed-VkDevice 2D UI rendering pass (inline inside record_post or standalone pass).
#include "borrowed_gpu_timing.h"
#include "borrowed_renderer.h"
#include "render/ui4_ff_executor.h"
#include "renderer_internal.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "ui_fast_frag_spv.h"
#include "ui_fast_vert_spv.h"
#include "ui_frag_spv.h"
#include "ui_vert_spv.h"

namespace carview {

namespace {

VkResult make_ui_module(VkDevice dev, const uint32_t* code, size_t bytes, VkShaderModule& module) {
  VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  info.codeSize = bytes;
  info.pCode = code;
  return vkCreateShaderModule(dev, &info, nullptr, &module);
}

bool create_ui_pipeline_pair(VkDevice dev, VkPipelineCache cache, VkPipelineLayout layout, VkFormat fmt,
                             const uint32_t* vcode, size_t vbytes, const uint32_t* fcode, size_t fbytes,
                             const VkVertexInputAttributeDescription* attrs, uint32_t attr_count, VkPipeline& out_main,
                             VkPipeline& out_sdr, std::string& error, const char* label) {
  VkShaderModule vert = VK_NULL_HANDLE, frag = VK_NULL_HANDLE;
  if (make_ui_module(dev, vcode, vbytes, vert) != VK_SUCCESS ||
      make_ui_module(dev, fcode, fbytes, frag) != VK_SUCCESS) {
    if (vert) vkDestroyShaderModule(dev, vert, nullptr);
    if (frag) vkDestroyShaderModule(dev, frag, nullptr);
    error = std::string(label) + " shader module failed";
    return false;
  }
  const VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                      VK_SHADER_STAGE_VERTEX_BIT, vert, "main", nullptr},
                                                     {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                      VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main", nullptr}};
  const VkVertexInputBindingDescription binding{0, sizeof(ui::Instance), VK_VERTEX_INPUT_RATE_INSTANCE};
  VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  vin.vertexBindingDescriptionCount = 1;
  vin.pVertexBindingDescriptions = &binding;
  vin.vertexAttributeDescriptionCount = attr_count;
  vin.pVertexAttributeDescriptions = attrs;
  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = vp.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL;
  rs.cullMode = VK_CULL_MODE_NONE;
  rs.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  VkPipelineColorBlendAttachmentState att{};
  att.blendEnable = VK_TRUE;
  att.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
  att.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  att.colorBlendOp = VK_BLEND_OP_ADD;
  att.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
  att.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  att.alphaBlendOp = VK_BLEND_OP_ADD;
  att.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1;
  cb.pAttachments = &att;
  const VkDynamicState dyn_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 2;
  dyn.pDynamicStates = dyn_states;
  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1;
  rend.pColorAttachmentFormats = &fmt;
  VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  pci.pNext = &rend;
  pci.stageCount = 2;
  pci.pStages = stages;
  pci.pVertexInputState = &vin;
  pci.pInputAssemblyState = &ia;
  pci.pViewportState = &vp;
  pci.pRasterizationState = &rs;
  pci.pMultisampleState = &ms;
  pci.pDepthStencilState = &ds;
  pci.pColorBlendState = &cb;
  pci.pDynamicState = &dyn;
  pci.layout = layout;
  VkResult vr = vkCreateGraphicsPipelines(dev, cache, 1, &pci, nullptr, &out_main);
  if (vr == VK_SUCCESS) {
    if (fmt == VK_FORMAT_R8G8B8A8_UNORM) {
      out_sdr = out_main;
    } else {
      const VkFormat sdr_fmt = VK_FORMAT_R8G8B8A8_UNORM;
      rend.pColorAttachmentFormats = &sdr_fmt;
      vr = vkCreateGraphicsPipelines(dev, cache, 1, &pci, nullptr, &out_sdr);
    }
  }
  vkDestroyShaderModule(dev, vert, nullptr);
  vkDestroyShaderModule(dev, frag, nullptr);
  if (vr != VK_SUCCESS) {
    error = std::string(label) + " pipeline creation failed";
    return false;
  }
  return true;
}

}  // namespace

void Renderer::set_ui(std::span<const ui::Instance> items) {
  ui_items_.assign(items.begin(), items.end());
}

void Renderer::ui_atlas_put(uint32_t x, uint32_t y, uint32_t w, uint32_t h, std::span<const uint8_t> rgba) {
  const uint32_t atlas_sz = options_.ui_atlas_size ? options_.ui_atlas_size : kUiAtlas;
  if (!w || !h || x + w > atlas_sz || y + h > atlas_sz || rgba.size() < size_t(w) * h * 4) return;
  ui_puts_.push_back({x, y, w, h, std::vector<uint8_t>(rgba.begin(), rgba.begin() + ptrdiff_t(size_t(w) * h * 4))});
}

void Renderer::ui_atlas_put(uint32_t x, uint32_t y, uint32_t w, uint32_t h, std::vector<uint8_t>&& rgba) {
  const uint32_t atlas_sz = options_.ui_atlas_size ? options_.ui_atlas_size : kUiAtlas;
  const size_t need = size_t(w) * h * 4;
  if (!w || !h || x + w > atlas_sz || y + h > atlas_sz || rgba.size() < need) return;
  if (rgba.size() > need) rgba.resize(need);
  ui_puts_.push_back({x, y, w, h, std::move(rgba)});
}

bool Renderer::create_ui(std::string& error) {
  if (!ui_stroke_sdf_.image) {
    const ui::StrokeSdfAtlas& sdf = ui::stroke_sdf_atlas();
    const uint32_t atlas_sz = options_.ui_atlas_size ? options_.ui_atlas_size : kUiAtlas;
    if (!create_image(sdf.width, sdf.height, 1, VK_FORMAT_R8_UNORM, VK_SAMPLE_COUNT_1_BIT,
                      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                      ui_stroke_sdf_) ||
        !create_image(atlas_sz, atlas_sz, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
                      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                      ui_atlas_)) {
      error = "UI atlas image creation failed";
      return false;
    }
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_TRY(vkCreateSampler(device_, &sampler, nullptr, &ui_sampler_), "UI sampler");
    const VkDescriptorSetLayoutBinding bindings[2] = {
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, 2, bindings};
    VK_TRY(vkCreateDescriptorSetLayout(device_, &set, nullptr, &ui_set_layout_), "UI set layout");
    VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT, 0, 16};
    VkPipelineLayoutCreateInfo layout{
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &ui_set_layout_, 1, &push};
    VK_TRY(vkCreatePipelineLayout(device_, &layout, nullptr, &ui_layout_), "UI pipeline layout");
    const VkDescriptorPoolSize sizes[1] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2}};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 1, 1, sizes};
    VK_TRY(vkCreateDescriptorPool(device_, &pool, nullptr, &ui_pool_), "UI descriptor pool");
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, ui_pool_, 1,
                                      &ui_set_layout_};
    VK_TRY(vkAllocateDescriptorSets(device_, &alloc, &ui_set_), "UI descriptor set");
    const VkImageView ivs[2] = {ui_stroke_sdf_.view, ui_atlas_.view};
    VkDescriptorImageInfo infos[2] = {{ui_sampler_, ivs[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                      {ui_sampler_, ivs[1], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
    VkWriteDescriptorSet writes[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ui_set_, 0, 0, 1,
                                       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &infos[0], nullptr, nullptr},
                                      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ui_set_, 1, 0, 1,
                                       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &infos[1], nullptr, nullptr}};
    vkUpdateDescriptorSets(device_, 2, writes, 0, nullptr);
    Buffer sdf_stage;
    if (!create_buffer(sdf.pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, sdf_stage))
      return error = "UI stroke SDF staging", false;
    void* mapped = nullptr;
    if (vmaMapMemory(allocator_, sdf_stage.allocation, &mapped) != VK_SUCCESS || !mapped)
      return destroy_buffer(sdf_stage), error = "UI stroke SDF map", false;
    std::memcpy(mapped, sdf.pixels.data(), sdf.pixels.size()), vmaUnmapMemory(allocator_, sdf_stage.allocation);
    const bool ok = submit_once([&](VkCommandBuffer cmd) {
      image_barrier(cmd, ui_stroke_sdf_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                    VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
      VkBufferImageCopy region{};
      region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, region.imageExtent = {sdf.width, sdf.height, 1};
      vkCmdCopyBufferToImage(cmd, sdf_stage.buffer, ui_stroke_sdf_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                             &region);
      image_barrier(cmd, ui_stroke_sdf_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
      image_barrier(cmd, ui_atlas_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                    VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
      VkClearColorValue clear{};
      VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vkCmdClearColorImage(cmd, ui_atlas_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1, &range);
      image_barrier(cmd, ui_atlas_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    });
    destroy_buffer(sdf_stage);
    if (!ok) return error = "UI atlas upload", false;
  }
  if (ui_fast_pipeline_sdr_ && ui_fast_pipeline_sdr_ != ui_fast_pipeline_)
    vkDestroyPipeline(device_, ui_fast_pipeline_sdr_, nullptr);
  if (ui_fast_pipeline_) vkDestroyPipeline(device_, ui_fast_pipeline_, nullptr);
  if (ui_pipeline_sdr_ && ui_pipeline_sdr_ != ui_pipeline_) vkDestroyPipeline(device_, ui_pipeline_sdr_, nullptr);
  if (ui_pipeline_) vkDestroyPipeline(device_, ui_pipeline_, nullptr);
  ui_fast_pipeline_ = ui_fast_pipeline_sdr_ = ui_pipeline_ = ui_pipeline_sdr_ = VK_NULL_HANDLE;
  ui_format_ = color_format_;
  const VkVertexInputAttributeDescription attrs[6] = {
      {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},  {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16},
      {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 32}, {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 48},
      {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 64}, {5, 0, VK_FORMAT_R32G32B32A32_UINT, 80}};
  const VkVertexInputAttributeDescription fattrs[3] = {{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
                                                       {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 32},
                                                       {2, 0, VK_FORMAT_R32G32B32A32_UINT, 80}};
  if (!create_ui_pipeline_pair(device_, pipeline_cache_, ui_layout_, ui_format_, kUi_vert_spv, sizeof(kUi_vert_spv),
                               kUi_frag_spv, sizeof(kUi_frag_spv), attrs, 6, ui_pipeline_, ui_pipeline_sdr_, error,
                               "UI") ||
      !create_ui_pipeline_pair(device_, pipeline_cache_, ui_layout_, ui_format_, kUi_fast_vert_spv,
                               sizeof(kUi_fast_vert_spv), kUi_fast_frag_spv, sizeof(kUi_fast_frag_spv), fattrs, 3,
                               ui_fast_pipeline_, ui_fast_pipeline_sdr_, error, "UI fast"))
    return false;
  for (uint32_t i = 0u; i < kFramesInFlight; ++i) {
    auto& us = slots_[i];
    if (us.ui_instances.size >= 65536u) continue;
    if (us.ui_instances_mapped)
      vmaUnmapMemory(allocator_, us.ui_instances.allocation), us.ui_instances_mapped = nullptr;
    destroy_buffer(us.ui_instances);
    if (create_buffer(65536u, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, us.ui_instances) &&
        vmaMapMemory(allocator_, us.ui_instances.allocation, &us.ui_instances_mapped) != VK_SUCCESS)
      us.ui_instances_mapped = nullptr;
  }
  return true;
}

bool Renderer::prepare_ui_draw(VkCommandBuffer cmd, VkPipeline& pipeline, uint32_t width, uint32_t height,
                               float xform_out[4]) {
  if (ui_items_.empty() && ui_puts_.empty()) return false;
  if (!ui_ready_) {
    if (ui_failed_) return false;
    std::string e;
    if (!create_ui(e)) {
      ui_failed_ = true;
      return false;
    }
    ui_ready_ = true;
    pipeline = VK_NULL_HANDLE;
  }
  if (!pipeline) pipeline = (ui_format_ == VK_FORMAT_R8G8B8A8_UNORM) ? ui_pipeline_sdr_ : ui_pipeline_;
  if (!ui_puts_.empty()) {
    VkDeviceSize bytes = 0;
    for (const auto& p : ui_puts_) bytes += (VkDeviceSize(p.rgba.size()) + 15) & ~VkDeviceSize(15);
    FrameSlot& fs = slot();
    if (fs.ui_staging.size < bytes) {
      if (fs.ui_staging_mapped) vmaUnmapMemory(allocator_, fs.ui_staging.allocation);
      fs.ui_staging_mapped = nullptr;
      destroy_buffer(fs.ui_staging);
      if (create_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, fs.ui_staging) &&
          vmaMapMemory(allocator_, fs.ui_staging.allocation, &fs.ui_staging_mapped) != VK_SUCCESS) {
        fs.ui_staging_mapped = nullptr;
      }
    }
    if (fs.ui_staging_mapped) {
      std::vector<VkBufferImageCopy> regions;
      regions.reserve(ui_puts_.size());
      VkDeviceSize at = 0;
      for (const auto& p : ui_puts_) {
        std::memcpy(static_cast<uint8_t*>(fs.ui_staging_mapped) + at, p.rgba.data(), p.rgba.size());
        VkBufferImageCopy r{};
        r.bufferOffset = at;
        r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        r.imageOffset = {int32_t(p.x), int32_t(p.y), 0};
        r.imageExtent = {p.w, p.h, 1};
        regions.push_back(r);
        at += (VkDeviceSize(p.rgba.size()) + 15) & ~VkDeviceSize(15);
      }
      image_barrier(cmd, ui_atlas_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
      vkCmdCopyBufferToImage(cmd, fs.ui_staging.buffer, ui_atlas_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             uint32_t(regions.size()), regions.data());
      image_barrier(cmd, ui_atlas_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
      ui_puts_.clear();
    }
  }
  if (ui_items_.empty() || !pipeline) return false;
  const VkDeviceSize bytes = ui_items_.size() * sizeof(ui::Instance);
  FrameSlot& us = slot();
  if (us.ui_instances.size < bytes) {
    if (us.ui_instances_mapped) vmaUnmapMemory(allocator_, us.ui_instances.allocation);
    us.ui_instances_mapped = nullptr;
    destroy_buffer(us.ui_instances);
    const VkDeviceSize cap = std::max<VkDeviceSize>(bytes * 2, 64 * 1024);
    if (!create_buffer(cap, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, us.ui_instances) ||
        vmaMapMemory(allocator_, us.ui_instances.allocation, &us.ui_instances_mapped) != VK_SUCCESS) {
      us.ui_instances_mapped = nullptr;
      return false;
    }
  }
  std::memcpy(us.ui_instances_mapped, ui_items_.data(), size_t(bytes));
  xform_out[0] = 2.0f / float(std::max(1u, width));
  xform_out[1] = 2.0f / float(std::max(1u, height));
  xform_out[2] = -1.0f;
  xform_out[3] = -1.0f;
  return true;
}

void Renderer::draw_ui_in_pass(VkCommandBuffer cmd, VkPipeline pipeline, const float xform[4]) {
  if (ui_items_.empty() || !pipeline) return;
  FrameSlot& us = slot();
  VkPipeline fast_pipe = (pipeline == ui_pipeline_sdr_) ? ui_fast_pipeline_sdr_ : ui_fast_pipeline_;
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ui_layout_, 0, 1, &ui_set_, 0, nullptr);
  vkCmdPushConstants(cmd, ui_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(float) * 4u, xform);
  VkDeviceSize zero = 0;
  vkCmdBindVertexBuffers(cmd, 0, 1, &us.ui_instances.buffer, &zero);
  if (!fast_pipe) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdDraw(cmd, 6, uint32_t(ui_items_.size()), 0, 0);
    return;
  }
  auto is_fast = [](const ui::Instance& it) -> bool {
    if (it.kind == ui::kImage) return it.p[0] <= 0.0f && it.p[1] <= 0.0f && (it.flags & ui::kUiFlagUvXform) == 0u;
    if (it.kind == ui::kRoundRect) return it.p[0] <= 0.0f && it.p[1] <= 0.0f && it.p[2] <= 0.0f && it.q[0] <= 0.0f;
    return false;
  };
  VkPipeline bound = VK_NULL_HANDLE;
  const size_t n = ui_items_.size();
  for (size_t i = 0; i < n;) {
    const bool fast = is_fast(ui_items_[i]);
    size_t j = i + 1;
    while (j < n && is_fast(ui_items_[j]) == fast) ++j;
    VkPipeline want = fast ? fast_pipe : pipeline;
    if (want != bound) {
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, want);
      bound = want;
    }
    vkCmdDraw(cmd, 6, uint32_t(j - i), 0, uint32_t(i));
    i = j;
  }
}

void Renderer::record_ui(VkCommandBuffer cmd, VkImage final_image, VkImageView final_view, VkImageLayout& layout,
                         VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access, VkPipeline pipeline,
                         uint32_t width, uint32_t height) {
  float xform[4]{};
  if (!prepare_ui_draw(cmd, pipeline, width, height, xform)) return;
  image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                last_stage, last_access, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  last_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  last_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
  VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  color.imageView = final_view;
  color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
  color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
  rendering.renderArea = {{0, 0}, {width, height}};
  rendering.layerCount = 1;
  rendering.colorAttachmentCount = 1;
  rendering.pColorAttachments = &color;
  vkCmdBeginRendering(cmd, &rendering);
  VkViewport viewport{0, 0, float(width), float(height), 0.0f, 1.0f};
  VkRect2D scissor{{0, 0}, {width, height}};
  vkCmdSetViewport(cmd, 0, 1, &viewport);
  vkCmdSetScissor(cmd, 0, 1, &scissor);
  draw_ui_in_pass(cmd, pipeline, xform);
  vkCmdEndRendering(cmd);
}

bool BorrowedVulkanBridge::record_hud_overlay(Renderer& r, const ShiftRenderTargetDesc& target, std::string& error) {
  if (!target.cmd || !target.color_image || !target.color_view || target.width == 0u || target.height == 0u) {
    error = "invalid target for record_hud_overlay";
    return false;
  }
  auto cmd = reinterpret_cast<VkCommandBuffer>(target.cmd);
  auto img = reinterpret_cast<VkImage>(target.color_image);
  auto view = reinterpret_cast<VkImageView>(target.color_view);
  const auto final_layout = static_cast<VkImageLayout>(target.color_final_layout);
  const VkFormat fmt = target.color_format ? static_cast<VkFormat>(target.color_format) : VK_FORMAT_R8G8B8A8_UNORM;
  VkPipeline ui_pipe = (fmt == VK_FORMAT_R8G8B8A8_UNORM) ? r.ui_pipeline_sdr_ : r.ui_pipeline_;
  float xform[4]{};
  const bool has_ui = r.prepare_ui_draw(cmd, ui_pipe, target.width, target.height, xform);
  image_barrier(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  color.imageView = view;
  color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  color.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {target.width, target.height}};
  ri.layerCount = 1;
  ri.colorAttachmentCount = 1;
  ri.pColorAttachments = &color;
  vkCmdBeginRendering(cmd, &ri);
  VkViewport vp{0, 0, float(target.width), float(target.height), 0.0f, 1.0f};
  VkRect2D sc{{0, 0}, {target.width, target.height}};
  vkCmdSetViewport(cmd, 0, 1, &vp);
  vkCmdSetScissor(cmd, 0, 1, &sc);
  if (has_ui) r.draw_ui_in_pass(cmd, ui_pipe, xform);
  vkCmdEndRendering(cmd);
  image_barrier(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, final_layout,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  return true;
}

bool BorrowedVulkanBridge::record_clear_only_frame(const LumReadbackState& lum, const ShiftRenderTargetDesc& target,
                                                   ShiftRenderFrameOutput& out) {
  auto cmd = reinterpret_cast<VkCommandBuffer>(target.cmd);
  auto img = reinterpret_cast<VkImage>(target.color_image);
  auto view = reinterpret_cast<VkImageView>(target.color_view);
  const auto final_layout = static_cast<VkImageLayout>(target.color_final_layout);
  image_barrier(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  color.imageView = view;
  color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {target.width, target.height}};
  ri.layerCount = 1;
  ri.colorAttachmentCount = 1;
  ri.pColorAttachments = &color;
  vkCmdBeginRendering(cmd, &ri);
  vkCmdEndRendering(cmd);
  image_barrier(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, final_layout,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  out.adapted_luminance = lum.last_luminance;
  out.output_is_pre_gamma_sqrt = 1u;
  return true;
}

bool BorrowedVulkanBridge::init_ui4_ff_executor(Renderer& r, ShiftFixedFuncUiExecutor& exec, VkPipelineCache& ui4_cache,
                                                std::string& error) {
  if (exec.is_initialized()) return true;
  if (!r.device_ || !r.physical_ || !r.allocator_ || !r.queue_) {
    error = "BorrowedVulkanBridge::init_ui4_ff_executor renderer not initialized";
    return false;
  }
  if (!exec.init(r.device_, r.physical_, r.allocator_, r.queue_, r.queue_family_, VK_FORMAT_A2B10G10R10_UNORM_PACK32,
                 error, &r.queue_mutex_)) {
    return false;
  }
  const auto hooks = get_borrowed_queue_hooks(&r);
  exec.set_queue_lock_hooks({hooks.user, hooks.lock, hooks.unlock});
  // Keep UI4 on its own private VkPipelineCache backed by a sibling cache file so
  // concurrent Phase-2 vkMergePipelineCaches on r.pipeline_cache_ never violates external-sync
  // rules and warm runs skip 20-325 ms UI4/World Map vkCreateGraphicsPipelines stalls on Adreno.
  if (!ui4_cache) {
    std::filesystem::path ui4_cache_path;
    if (!r.options_.pipeline_cache_path.empty()) {
      ui4_cache_path = r.options_.pipeline_cache_path;
      ui4_cache_path.replace_filename("shift_forzatech_ui4_vk_cache.bin");
    }
    (void)borrowed_timing::create_pipeline_cache_from_disk(r.device_, ui4_cache_path, ui4_cache);
  }
  exec.set_pipeline_cache(ui4_cache);
  const char* oracle_dir = std::getenv("SHIFT_UI4_ORACLE_DUMP_DIR");
  exec.set_async_xds_decode(oracle_dir == nullptr || oracle_dir[0] == '\0');
  exec.prewarm_common_pipelines(VK_FORMAT_A2B10G10R10_UNORM_PACK32);
  if (ui4_cache && !r.options_.pipeline_cache_path.empty()) {
    std::filesystem::path ui4_cache_path = r.options_.pipeline_cache_path;
    ui4_cache_path.replace_filename("shift_forzatech_ui4_vk_cache.bin");
    borrowed_timing::save_pipeline_cache_to_disk(r.device_, ui4_cache, ui4_cache_path);
  }
  return true;
}

void BorrowedVulkanBridge::destroy_ui4_pipeline_cache(Renderer& r, VkPipelineCache& ui4_cache) {
  if (ui4_cache && r.device_) {
    if (!r.options_.pipeline_cache_path.empty()) {
      std::filesystem::path ui4_cache_path = r.options_.pipeline_cache_path;
      ui4_cache_path.replace_filename("shift_forzatech_ui4_vk_cache.bin");
      borrowed_timing::save_pipeline_cache_to_disk(r.device_, ui4_cache, ui4_cache_path);
    }
    vkDestroyPipelineCache(r.device_, ui4_cache, nullptr);
  }
  ui4_cache = VK_NULL_HANDLE;
}

bool BorrowedVulkanBridge::record_ui4_ff_stream(Renderer& r, ShiftFixedFuncUiExecutor& exec, VkPipelineCache& ui4_cache,
                                                const ShiftRenderTargetDesc& target,
                                                const ShiftUi4FixedFuncCommandStream& stream, uint64_t frame_index,
                                                bool default_gamma2, bool default_fm3_snap, std::string& error) {
  if (!init_ui4_ff_executor(r, exec, ui4_cache, error)) return false;
  auto cmd = reinterpret_cast<VkCommandBuffer>(target.cmd);
  auto img = reinterpret_cast<VkImage>(target.color_image);
  auto view = reinterpret_cast<VkImageView>(target.color_view);
  const VkFormat fmt =
      target.color_format ? static_cast<VkFormat>(target.color_format) : VK_FORMAT_A2B10G10R10_UNORM_PACK32;
  const auto final_layout = static_cast<VkImageLayout>(target.color_final_layout);

  VkImageLayout layout = final_layout;
  VkPipelineStageFlags2 stage = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  VkAccessFlags2 access = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
  if (!exec.execute_stream(cmd, img, view, fmt, layout, stage, access, target.width, target.height, frame_index, stream,
                           default_gamma2, default_fm3_snap, &error)) {
    return false;
  }
  if (layout != final_layout) {
    image_barrier(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, layout, final_layout, stage, access,
                  VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT);
  }
  if (const char* dump_dir = std::getenv("SHIFT_UI4_ORACLE_DUMP_DIR"); dump_dir && dump_dir[0] != '\0') {
    const uint64_t oracle_frame = (stream.frame_index != 0u) ? stream.frame_index : frame_index;
    std::string oracle_err;
    if (!exec.dump_stream_oracle_frame(std::filesystem::path(dump_dir), oracle_frame, stream, default_gamma2,
                                       default_fm3_snap, &oracle_err)) {
      std::fprintf(stderr, "[ui4-oracle] dump_stream_oracle_frame failed: %s\n", oracle_err.c_str());
    }
  }
  return true;
}

}  // namespace carview
