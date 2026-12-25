#include "renderer_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>

#include "render/ui4_vk_renderer.h"
#include "ui_fast_frag_spv.h"
#include "ui_fast_vert_spv.h"
#include "ui_frag_spv.h"
#include "ui_vert_spv.h"

namespace carview {

namespace {
struct RendererUi4Bridge {
  std::unique_ptr<Ui4VkRenderer> vk_ui4;
  shift::ui::v4::Ui4DrawList pending_list;
  bool has_pending = false;
  Ui4BackdropBlurRequest pending_blur{};
  uint64_t frame_counter = 0;
};
std::mutex g_ui4_bridge_mutex;
std::unordered_map<const Renderer*, RendererUi4Bridge> g_ui4_bridges;
}  // namespace

Ui4VkRenderer* Ui4VkRenderer::for_renderer(const Renderer* r) {
  std::lock_guard<std::mutex> lk(g_ui4_bridge_mutex);
  const auto it = g_ui4_bridges.find(r);
  return (it != g_ui4_bridges.end()) ? it->second.vk_ui4.get() : nullptr;
}

void Ui4VkRenderer::set_pending_draw_list(const Renderer* r, shift::ui::v4::Ui4DrawList draw_list) {
  std::lock_guard<std::mutex> lk(g_ui4_bridge_mutex);
  auto& b = g_ui4_bridges[r];
  b.pending_list = std::move(draw_list);
  b.has_pending = !b.pending_list.commands.empty();
}

void Ui4VkRenderer::clear_pending_draw_list(const Renderer* r) {
  std::lock_guard<std::mutex> lk(g_ui4_bridge_mutex);
  const auto it = g_ui4_bridges.find(r);
  if (it != g_ui4_bridges.end()) {
    it->second.pending_list.clear();
    it->second.has_pending = false;
    it->second.pending_blur = Ui4BackdropBlurRequest{};
  }
}

void Ui4VkRenderer::set_pending_backdrop_blur(const Renderer* r, const Ui4BackdropBlurRequest& req) {
  std::lock_guard<std::mutex> lk(g_ui4_bridge_mutex);
  g_ui4_bridges[r].pending_blur = req;
}

void Ui4VkRenderer::clear_pending_backdrop_blur(const Renderer* r) {
  std::lock_guard<std::mutex> lk(g_ui4_bridge_mutex);
  if (const auto it = g_ui4_bridges.find(r); it != g_ui4_bridges.end()) {
    it->second.pending_blur = Ui4BackdropBlurRequest{};
  }
}

bool ui4_pending(const Renderer* r) {
  std::lock_guard<std::mutex> lk(g_ui4_bridge_mutex);
  const auto it = g_ui4_bridges.find(r);
  return it != g_ui4_bridges.end() && (it->second.has_pending || it->second.pending_blur.active);
}

void ui4_vk_shutdown_for(const Renderer* r, VkDevice dev, VkDescriptorPool pool, VkSampler sampler) {
  {
    std::lock_guard<std::mutex> lk(g_ui4_bridge_mutex);
    const auto it = g_ui4_bridges.find(r);
    if (it != g_ui4_bridges.end()) {
      if (it->second.vk_ui4) it->second.vk_ui4->shutdown();
      g_ui4_bridges.erase(it);
    }
  }
  if (dev && pool) vkDestroyDescriptorPool(dev, pool, nullptr);
  if (dev && sampler) vkDestroySampler(dev, sampler, nullptr);
}

void Renderer::set_ui(std::span<const ui::Instance> items) { ui_items_.assign(items.begin(), items.end()); }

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
    if (!create_image(sdf.width, sdf.height, 1, VK_FORMAT_R8_UNORM, VK_SAMPLE_COUNT_1_BIT,
                      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                      ui_stroke_sdf_)) {
      error = "UI stroke SDF atlas";
      return false;
    }
    const uint32_t atlas_sz = options_.ui_atlas_size ? options_.ui_atlas_size : kUiAtlas;
    if (!create_image(atlas_sz, atlas_sz, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
                      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT, ui_atlas_)) {
      error = "UI atlas";
      return false;
    }
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_TRY(vkCreateSampler(device_, &sampler, nullptr, &ui_sampler_), "UI sampler");
    const VkDescriptorSetLayoutBinding bindings[2] = {
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    set.bindingCount = 2;
    set.pBindings = bindings;
    VK_TRY(vkCreateDescriptorSetLayout(device_, &set, nullptr, &ui_set_layout_), "UI set layout");
    VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT, 0, 16};
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &ui_set_layout_;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &push;
    VK_TRY(vkCreatePipelineLayout(device_, &layout, nullptr, &ui_layout_), "UI pipeline layout");
    const VkDescriptorPoolSize sizes[1] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2}};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets = 1;
    pool.poolSizeCount = 1;
    pool.pPoolSizes = sizes;
    VK_TRY(vkCreateDescriptorPool(device_, &pool, nullptr, &ui_pool_), "UI descriptor pool");
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = ui_pool_;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &ui_set_layout_;
    VK_TRY(vkAllocateDescriptorSets(device_, &alloc, &ui_set_), "UI descriptor set");
    VkDescriptorImageInfo sdf_info{ui_sampler_, ui_stroke_sdf_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo atlas_info{ui_sampler_, ui_atlas_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet writes[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    writes[0].dstSet = ui_set_, writes[0].dstBinding = 0, writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, writes[0].pImageInfo = &sdf_info;
    writes[1].dstSet = ui_set_, writes[1].dstBinding = 1, writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, writes[1].pImageInfo = &atlas_info;
    vkUpdateDescriptorSets(device_, 2, writes, 0, nullptr);

    Buffer sdf_stage;
    if (!create_buffer(sdf.pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, sdf_stage)) {
      error = "UI stroke SDF staging";
      return false;
    }
    void* mapped = nullptr;
    if (vmaMapMemory(allocator_, sdf_stage.allocation, &mapped) != VK_SUCCESS || !mapped) {
      destroy_buffer(sdf_stage);
      error = "UI stroke SDF map";
      return false;
    }
    std::memcpy(mapped, sdf.pixels.data(), sdf.pixels.size());
    vmaUnmapMemory(allocator_, sdf_stage.allocation);

    // Upload the pre-baked stroke SDF atlas and clear the main UI atlas to transparent.
    const bool ok = submit_once([&](VkCommandBuffer cmd) {
      image_barrier(cmd, ui_stroke_sdf_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                    VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
      VkBufferImageCopy region{};
      region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      region.imageExtent = {sdf.width, sdf.height, 1};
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
    if (!ok) {
      error = "UI atlas upload";
      return false;
    }
  }
  if (ui_fast_pipeline_sdr_ && ui_fast_pipeline_sdr_ != ui_fast_pipeline_)
    vkDestroyPipeline(device_, ui_fast_pipeline_sdr_, nullptr);
  ui_fast_pipeline_sdr_ = VK_NULL_HANDLE;
  if (ui_fast_pipeline_) vkDestroyPipeline(device_, ui_fast_pipeline_, nullptr), ui_fast_pipeline_ = VK_NULL_HANDLE;
  if (ui_pipeline_sdr_ && ui_pipeline_sdr_ != ui_pipeline_) vkDestroyPipeline(device_, ui_pipeline_sdr_, nullptr);
  ui_pipeline_sdr_ = VK_NULL_HANDLE;
  if (ui_pipeline_) vkDestroyPipeline(device_, ui_pipeline_, nullptr), ui_pipeline_ = VK_NULL_HANDLE;

  auto make_module = [&](const uint32_t* code, size_t bytes, VkShaderModule& module) {
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = bytes;
    info.pCode = code;
    return vkCreateShaderModule(device_, &info, nullptr, &module);
  };
  VkShaderModule vert = VK_NULL_HANDLE, frag = VK_NULL_HANDLE;
  VK_TRY(make_module(kUi_vert_spv, sizeof(kUi_vert_spv), vert), "UI vertex shader");
  VK_TRY(make_module(kUi_frag_spv, sizeof(kUi_frag_spv), frag), "UI fragment shader");
  const VkPipelineShaderStageCreateInfo stages[2] = {
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vert, "main",
       nullptr},
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main",
       nullptr}};
  const VkVertexInputBindingDescription binding{0, sizeof(ui::Instance), VK_VERTEX_INPUT_RATE_INSTANCE};
  const VkVertexInputAttributeDescription attributes[6] = {{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
                                                           {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16},
                                                           {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 32},
                                                           {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 48},
                                                           {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 64},
                                                           {5, 0, VK_FORMAT_R32G32B32A32_UINT, 80}};
  VkPipelineVertexInputStateCreateInfo vertex_input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  vertex_input.vertexBindingDescriptionCount = 1;
  vertex_input.pVertexBindingDescriptions = &binding;
  vertex_input.vertexAttributeDescriptionCount = 6;
  vertex_input.pVertexAttributeDescriptions = attributes;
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
  attachment.blendEnable = VK_TRUE;  // premultiplied
  attachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
  attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  attachment.colorBlendOp = VK_BLEND_OP_ADD;
  attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
  attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  attachment.alphaBlendOp = VK_BLEND_OP_ADD;
  attachment.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  blend.attachmentCount = 1;
  blend.pAttachments = &attachment;
  const VkDynamicState dynamic_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dynamic.dynamicStateCount = 2;
  dynamic.pDynamicStates = dynamic_states;
  ui_format_ = color_format_;
  VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rendering.colorAttachmentCount = 1;
  rendering.pColorAttachmentFormats = &ui_format_;
  VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  info.pNext = &rendering;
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
  info.layout = ui_layout_;
  VkResult result = vkCreateGraphicsPipelines(device_, pipeline_cache_, 1, &info, nullptr, &ui_pipeline_);
  if (result == VK_SUCCESS) {
    if (ui_format_ == VK_FORMAT_R8G8B8A8_UNORM) {
      ui_pipeline_sdr_ = ui_pipeline_;
    } else {
      const VkFormat sdr_fmt = VK_FORMAT_R8G8B8A8_UNORM;
      rendering.pColorAttachmentFormats = &sdr_fmt;
      result = vkCreateGraphicsPipelines(device_, pipeline_cache_, 1, &info, nullptr, &ui_pipeline_sdr_);
    }
  }
  vkDestroyShaderModule(device_, vert, nullptr);
  vkDestroyShaderModule(device_, frag, nullptr);
  VK_TRY(result, "UI pipeline");

  // Ultra-thin fast-path UI pipeline for plain textured quads (glyphs/sprites)
  // and flat solid/gradient rects sharing the exact ui::Instance vertex buffer.
  VkShaderModule fvert = VK_NULL_HANDLE, ffrag = VK_NULL_HANDLE;
  VK_TRY(make_module(kUi_fast_vert_spv, sizeof(kUi_fast_vert_spv), fvert), "UI fast vertex shader");
  VK_TRY(make_module(kUi_fast_frag_spv, sizeof(kUi_fast_frag_spv), ffrag), "UI fast fragment shader");
  const VkPipelineShaderStageCreateInfo fstages[2] = {
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, fvert, "main",
       nullptr},
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, ffrag, "main",
       nullptr}};
  const VkVertexInputAttributeDescription fattrs[3] = {{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
                                                       {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 32},
                                                       {2, 0, VK_FORMAT_R32G32B32A32_UINT, 80}};
  VkPipelineVertexInputStateCreateInfo fvin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  fvin.vertexBindingDescriptionCount = 1;
  fvin.pVertexBindingDescriptions = &binding;
  fvin.vertexAttributeDescriptionCount = 3;
  fvin.pVertexAttributeDescriptions = fattrs;
  rendering.pColorAttachmentFormats = &ui_format_;
  info.pStages = fstages;
  info.pVertexInputState = &fvin;
  result = vkCreateGraphicsPipelines(device_, pipeline_cache_, 1, &info, nullptr, &ui_fast_pipeline_);
  if (result == VK_SUCCESS) {
    if (ui_format_ == VK_FORMAT_R8G8B8A8_UNORM) {
      ui_fast_pipeline_sdr_ = ui_fast_pipeline_;
    } else {
      const VkFormat sdr_fmt = VK_FORMAT_R8G8B8A8_UNORM;
      rendering.pColorAttachmentFormats = &sdr_fmt;
      result = vkCreateGraphicsPipelines(device_, pipeline_cache_, 1, &info, nullptr, &ui_fast_pipeline_sdr_);
    }
  }
  vkDestroyShaderModule(device_, fvert, nullptr);
  vkDestroyShaderModule(device_, ffrag, nullptr);
  VK_TRY(result, "UI fast pipeline");
  return true;
}

bool Renderer::prepare_ui_draw(VkCommandBuffer cmd, VkPipeline& pipeline, uint32_t width, uint32_t height,
                               float xform_out[4]) {
  if (ui_items_.empty() && ui_puts_.empty()) return false;
  if (!ui_ready_) {
    if (ui_failed_) return false;
    std::string e;
    if (!create_ui(e)) {
      std::fprintf(stderr, "carview: UI layer off: %s\n", e.c_str());
      ui_failed_ = true;
      return false;
    }
    ui_ready_ = true;
  }
  if (!pipeline) pipeline = (ui_format_ == VK_FORMAT_R8G8B8A8_UNORM) ? ui_pipeline_sdr_ : ui_pipeline_;
  // Atlas uploads: staged, copied, back to sampled.
  if (!ui_puts_.empty()) {
    VkDeviceSize bytes = 0;
    for (const auto& p : ui_puts_) bytes += (VkDeviceSize(p.rgba.size()) + 15) & ~VkDeviceSize(15);
    FrameSlot& fs = slot();
    if (fs.ui_staging.size < bytes) {
      // This slot's last frame is done (its fence): the buffer is free to replace.
      if (fs.ui_staging_mapped) vmaUnmapMemory(allocator_, fs.ui_staging.allocation);
      fs.ui_staging_mapped = nullptr;
      destroy_buffer(fs.ui_staging);
      if (create_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, fs.ui_staging) &&
          vmaMapMemory(allocator_, fs.ui_staging.allocation, &fs.ui_staging_mapped) != VK_SUCCESS)
        fs.ui_staging_mapped = nullptr;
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
  } else if (!skip_ui_staging_shrink_) {
    // Release oversized transient UI staging buffers (> 24 MiB) once this slot's fence
    // has passed; keeping up to 24 MiB hot avoids VMA alloc/free thrashing across UI4 bursts.
    FrameSlot& fs = slot();
    if (fs.ui_staging.size > (24ULL << 20)) {
      if (fs.ui_staging_mapped) vmaUnmapMemory(allocator_, fs.ui_staging.allocation);
      fs.ui_staging_mapped = nullptr;
      destroy_buffer(fs.ui_staging);
    }
  }
  if (ui_items_.empty() || !pipeline) return false;
  const VkDeviceSize bytes = ui_items_.size() * sizeof(ui::Instance);
  FrameSlot& us = slot();
  const bool reuse_fg_instances =
      skip_ui_staging_shrink_ && us.ui_instances_mapped != nullptr && us.ui_instances.size >= bytes;
  if (!reuse_fg_instances) {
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
  }
  const float inv_w = 2.0f / float(std::max(1u, width));
  const float inv_h = 2.0f / float(std::max(1u, height));
  const float hud_scale = hud_layout_.virtual_w > 0 ? hud_layout_.scale : 1.0f;
  const float off_x = hud_layout_.virtual_w > 0 ? hud_layout_.origin_x : 0.0f;
  const float off_y = hud_layout_.virtual_w > 0 ? hud_layout_.origin_y : 0.0f;
  bool has_cover_items = false;
  for (const auto& it : ui_items_) {
    if ((it.flags & ui::kUiFlagFullscreenCover) != 0u) {
      has_cover_items = true;
      break;
    }
  }
  const bool need_fullscreen_fixup =
      has_cover_items ||
      (hud_layout_.virtual_w > 0 &&
       (off_x != 0.0f || off_y != 0.0f || hud_scale != 1.0f ||
        std::fabs(hud_layout_.virtual_w - float(width)) > 0.5f ||
        std::fabs(hud_layout_.virtual_h - float(height)) > 0.5f));
  if (reuse_fg_instances) {
    // Buffer already holds this frame's exact instances from cmd_fg; avoid host-writing
    // into it while cmd_fg is still in flight on the GPU.
  } else if (!need_fullscreen_fixup) {
    std::memcpy(us.ui_instances_mapped, ui_items_.data(), size_t(bytes));
  } else {
    const float hs = std::max(1e-4f, hud_scale);
    const float vx0 = -off_x / hs;
    const float vy0 = -off_y / hs;
    const float vx1 = (float(width) - off_x) / hs;
    const float vy1 = (float(height) - off_y) / hs;
    const float phys_aspect = float(width) / std::max(1.0f, float(height));
    auto* dst = static_cast<ui::Instance*>(us.ui_instances_mapped);
    for (size_t i = 0; i < ui_items_.size(); ++i) {
      ui::Instance it = ui_items_[i];
      if ((it.flags & ui::kUiFlagFullscreen) != 0u) {
        it.rect[0] = vx0;
        it.rect[1] = vy0;
        it.rect[2] = vx1;
        it.rect[3] = vy1;
      } else if ((it.flags & ui::kUiFlagFullscreenX) != 0u) {
        it.rect[0] = vx0;
        it.rect[2] = vx1;
      } else if ((it.flags & ui::kUiFlagFullscreenCover) != 0u) {
        // True aspect-preserving cover fill across every aspect ratio (4:3, 16:10, 16:9, 21:9, 32:9)
        // with zero black pillarbox or letterbox bars.
        const float video_aspect = it.r[0] > 0.01f ? it.r[0] : (16.0f / 9.0f);
        float du0 = it.m[0], dv0 = it.m[1], du1 = it.m[2], dv1 = it.m[3];
        const float u_span = du1 - du0;
        const float v_span = dv1 - dv0;
        if (phys_aspect < video_aspect) {
          const float keep = std::clamp(phys_aspect / video_aspect, 0.20f, 1.0f);
          const float trim = 0.5f * (1.0f - keep) * u_span;
          du0 += trim;
          du1 -= trim;
        } else if (phys_aspect > video_aspect * 1.005f) {
          const float keep = std::clamp(video_aspect / phys_aspect, 0.25f, 1.0f);
          const float trim = 0.5f * (1.0f - keep) * v_span;
          dv0 += trim;
          dv1 -= trim;
        }
        it.rect[0] = vx0;
        it.rect[1] = vy0;
        it.rect[2] = vx1;
        it.rect[3] = vy1;
        it.q[0] = du0;
        it.q[1] = dv0;
        it.q[2] = du1;
        it.q[3] = dv1;
      }
      dst[i] = it;
    }
  }
  xform_out[0] = hud_scale * inv_w;
  xform_out[1] = hud_scale * inv_h;
  xform_out[2] = off_x * inv_w - 1.0f;
  xform_out[3] = off_y * inv_h - 1.0f;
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
    if (it.kind == ui::kImage) {
      return it.p[0] <= 0.0f && it.p[1] <= 0.0f && (it.flags & ui::kUiFlagUvXform) == 0u;
    }
    if (it.kind == ui::kRoundRect) {
      return it.p[0] <= 0.0f && it.p[1] <= 0.0f && it.p[2] <= 0.0f && it.q[0] <= 0.0f;
    }
    return false;
  };

  VkPipeline bound = VK_NULL_HANDLE;
  const size_t n = ui_items_.size();
  size_t i = 0;
  while (i < n) {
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
  const VkFormat target_fmt = (pipeline == ui_pipeline_sdr_) ? VK_FORMAT_R8G8B8A8_UNORM : color_format_;
  const bool target_supports_blit_src = (pipeline == ui_pipeline_sdr_) || capture_supported_;
  {
    std::lock_guard<std::mutex> lk(g_ui4_bridge_mutex);
    auto& b = g_ui4_bridges[this];
    if (b.pending_blur.active && target_supports_blit_src && device_ && physical_ && allocator_ && queue_) {
      if (!b.vk_ui4) {
        b.vk_ui4 = std::make_unique<Ui4VkRenderer>();
        std::string uerr;
        if (!b.vk_ui4->init(device_, physical_, allocator_, queue_, queue_family_, target_fmt, uerr, &queue_mutex_,
                            this)) {
          std::fprintf(stderr, "[ui4-vk] init failed: %s\n", uerr.c_str());
        }
      }
      if (b.vk_ui4 && b.vk_ui4->is_initialized()) {
        ++b.frame_counter;
        b.vk_ui4->begin_frame(b.frame_counter);
        b.vk_ui4->record_backdrop_blur(cmd, final_image, final_view, target_fmt, layout, last_stage, last_access, width,
                                       height, b.frame_counter, b.pending_blur);
      }
    }
  }
  float xform[4] = {};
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
  mark(cmd, "ui");

  // Layer 3 shared Vulkan UI4 mesh/stencil/blend pass (if a v4 Ui4DrawList was queued this frame).
  std::lock_guard<std::mutex> lk(g_ui4_bridge_mutex);
  auto& b = g_ui4_bridges[this];
  if (b.has_pending && device_ && physical_ && allocator_ && queue_) {
    if (!b.vk_ui4) {
      b.vk_ui4 = std::make_unique<Ui4VkRenderer>();
      std::string uerr;
      const VkFormat fmt = (pipeline == ui_pipeline_sdr_) ? VK_FORMAT_R8G8B8A8_UNORM : color_format_;
      b.vk_ui4->init(device_, physical_, allocator_, queue_, queue_family_, fmt, uerr, &queue_mutex_, this);
    }
    if (b.vk_ui4 && b.vk_ui4->is_initialized()) {
      ++b.frame_counter;
      b.vk_ui4->begin_frame(b.frame_counter);
      CompiledUi4Frame compiled;
      compile_ui4_draw_list(b.pending_list, width, height, &b.vk_ui4->texture_pool(), b.frame_counter, compiled);
      b.vk_ui4->record_pass(cmd, final_image, final_view, layout, last_stage, last_access, width, height,
                            b.frame_counter, compiled, false);
    }
  }
}

void Renderer::set_overlay(std::vector<uint8_t> rgba, uint32_t width, uint32_t height, int32_t x, int32_t y,
                           int layer) {
  set_overlay_scaled(std::move(rgba), width, height, x, y, 0, 0, layer);
}

void Renderer::set_overlay_scaled(std::vector<uint8_t> rgba, uint32_t width, uint32_t height, int32_t x, int32_t y,
                                  uint32_t dst_w, uint32_t dst_h, int layer) {
  if (layer < 0 || layer >= kOverlayLayers) return;
  if (rgba.size() != size_t(width) * height * 4) rgba.clear();
  OverlayLayer& l = overlays_[layer];
  l.pixels = std::move(rgba);
  l.width = l.pixels.empty() ? 0 : width;
  l.height = l.pixels.empty() ? 0 : height;
  l.dst_w = l.pixels.empty() ? 0 : dst_w;
  l.dst_h = l.pixels.empty() ? 0 : dst_h;
  l.x = x;
  l.y = y;
  l.dirty = true;
  ++l.version;
}

bool Renderer::stage_overlay(VkFormat final_format, bool has_capture_dst) {
  overlay_staged_ = false;
  for (auto& l : overlays_) {
    l.staged = false;
    l.scaled = false;
    l.upload_needed = false;
  }
  const bool need_hdr_stage =
      (hdr_mode_ != modern::HdrMode::kOff) || graphics_.hdr_compare || (hdr_pattern_ != 0);
  const bool to_standin = will_skip_scene(has_capture_dst) ? need_hdr_stage : uses_standin_target();
  if (!overlay_supported_ && !to_standin) return false;
  // Overlays copy into stand_in_ (VK_FORMAT_R8G8B8A8_UNORM) when routing through
  // stand_in_, and directly into final_image otherwise. Match the exact
  // destination format so R/B channels are never double-swapped and sRGB blits
  // preserve gamma 1:1.
  const VkFormat eff_final = (final_format == VK_FORMAT_UNDEFINED) ? color_format_ : final_format;
  const VkFormat dst_fmt = to_standin ? VK_FORMAT_R8G8B8A8_UNORM : eff_final;
  const bool dst_srgb = dst_fmt == VK_FORMAT_B8G8R8A8_SRGB || dst_fmt == VK_FORMAT_R8G8B8A8_SRGB;
  const VkFormat scaled_fmt = dst_srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
  // Where each layer that fits goes, packed one after another (16-byte
  // aligned offsets, as copies want a multiple of the texel size).
  VkDeviceSize bytes = 0, offsets[kOverlayLayers]{};
  bool any_staged = false;
  for (int i = 0; i < kOverlayLayers; ++i) {
    OverlayLayer& l = overlays_[i];
    if (l.pixels.empty()) continue;
    const bool want_scale = l.dst_w > 0 && l.dst_h > 0 && (l.dst_w != l.width || l.dst_h != l.height);
    const uint32_t eff_w = want_scale ? l.dst_w : l.width;
    const uint32_t eff_h = want_scale ? l.dst_h : l.height;
    const int64_t x = l.x < 0 ? int64_t(target_width_) - eff_w + l.x + 1 : l.x;
    const int64_t y = l.y < 0 ? int64_t(target_height_) - eff_h + l.y + 1 : l.y;
    if (x < 0 || y < 0 || x + eff_w > target_width_ || y + eff_h > target_height_) continue;
    l.at = {int32_t(x), int32_t(y)};
    if (want_scale) {
      if (l.gpu_w != l.width || l.gpu_h != l.height || l.gpu_fmt != scaled_fmt || l.gpu_img.image == VK_NULL_HANDLE) {
        if (l.gpu_img.image != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
          wait_idle();
          destroy_image(l.gpu_img);
        }
        if (!create_image(l.width, l.height, 1, scaled_fmt, VK_SAMPLE_COUNT_1_BIT,
                          VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                          VK_IMAGE_ASPECT_COLOR_BIT, l.gpu_img)) {
          l.gpu_w = l.gpu_h = 0;
          l.gpu_fmt = VK_FORMAT_UNDEFINED;
          l.gpu_ver = 0;
          l.gpu_layout = VK_IMAGE_LAYOUT_UNDEFINED;
          continue;
        }
        l.gpu_w = l.width;
        l.gpu_h = l.height;
        l.gpu_fmt = scaled_fmt;
        l.gpu_ver = 0;
        l.gpu_layout = VK_IMAGE_LAYOUT_UNDEFINED;
      }
      l.scaled = true;
      l.staged = true;
      any_staged = true;
      if (l.gpu_ver != l.version) {
        l.upload_needed = true;
        offsets[i] = bytes;
        bytes += (VkDeviceSize(l.pixels.size()) + 15) & ~VkDeviceSize(15);
      }
    } else {
      l.staged = true;
      any_staged = true;
      offsets[i] = bytes;
      bytes += (VkDeviceSize(l.pixels.size()) + 15) & ~VkDeviceSize(15);
    }
  }
  if (!any_staged) return false;
  bool all = false;  // every staged unscaled layer is copied again (a new buffer, moved offsets)
  FrameSlot& os = slot();
  if (bytes > 0 && os.overlay.size < bytes) {
    if (os.overlay_mapped) vmaUnmapMemory(allocator_, os.overlay.allocation);
    os.overlay_mapped = nullptr;
    destroy_buffer(os.overlay);
    if (!create_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, os.overlay))
      return false;
    if (vmaMapMemory(allocator_, os.overlay.allocation, &os.overlay_mapped) != VK_SUCCESS) {
      os.overlay_mapped = nullptr;
      return false;
    }
    all = true;
  }
  const bool bgra = dst_fmt == VK_FORMAT_B8G8R8A8_UNORM || dst_fmt == VK_FORMAT_B8G8R8A8_SRGB;
  for (int i = 0; i < kOverlayLayers; ++i) {
    OverlayLayer& l = overlays_[i];
    if (!l.staged) continue;
    if (l.scaled) {
      if (!l.upload_needed) continue;
      l.offset = offsets[i];
      auto* out = static_cast<uint8_t*>(os.overlay_mapped) + l.offset;
      std::memcpy(out, l.pixels.data(), l.pixels.size());
      continue;
    }
    // Each slot's buffer remembers which version & channel order of a layer it holds.
    if (!all && os.overlay_ver[i] == l.version && os.overlay_off[i] == offsets[i] && os.overlay_bgra[i] == bgra) continue;
    os.overlay_off[i] = offsets[i];
    os.overlay_ver[i] = l.version;
    os.overlay_bgra[i] = bgra;
    auto* out = static_cast<uint8_t*>(os.overlay_mapped) + os.overlay_off[i];
    for (size_t k = 0; k < l.pixels.size(); k += 4) {
      out[k + 0] = l.pixels[k + (bgra ? 2 : 0)];
      out[k + 1] = l.pixels[k + 1];
      out[k + 2] = l.pixels[k + (bgra ? 0 : 2)];
      out[k + 3] = l.pixels[k + 3];
    }
  }
  overlay_staged_ = true;
  return true;
}

}  // namespace carview
