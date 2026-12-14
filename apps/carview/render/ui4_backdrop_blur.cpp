#include "render/ui4_backdrop_blur.h"

#include <algorithm>
#include <cmath>

#include "post_vert_spv.h"
#include "renderer_internal.h"
#include "ui_blur_frag_spv.h"

namespace carview {
namespace {

VkPipeline create_kawase_pipeline(VkDevice device, VkPipelineLayout layout, VkShaderModule vert_mod,
                                  VkShaderModule frag_mod, VkFormat color_format, bool blend) {
  VkPipelineShaderStageCreateInfo stages[2]{};
  stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  stages[0].module = vert_mod;
  stages[0].pName = "main";
  stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[1].module = frag_mod;
  stages[1].pName = "main";

  VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = 1u;
  vp.scissorCount = 1u;

  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL;
  rs.cullMode = VK_CULL_MODE_NONE;
  rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
  rs.lineWidth = 1.0f;

  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

  VkPipelineColorBlendAttachmentState cba{};
  cba.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  cba.blendEnable = blend ? VK_TRUE : VK_FALSE;
  cba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
  cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  cba.colorBlendOp = VK_BLEND_OP_ADD;
  cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
  cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  cba.alphaBlendOp = VK_BLEND_OP_ADD;

  VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1u;
  cb.pAttachments = &cba;

  const VkDynamicState dyn_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 2u;
  dyn.pDynamicStates = dyn_states;

  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1u;
  rend.pColorAttachmentFormats = &color_format;

  VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  pci.pNext = &rend;
  pci.stageCount = 2u;
  pci.pStages = stages;
  pci.pVertexInputState = &vi;
  pci.pInputAssemblyState = &ia;
  pci.pViewportState = &vp;
  pci.pRasterizationState = &rs;
  pci.pMultisampleState = &ms;
  pci.pColorBlendState = &cb;
  pci.pDynamicState = &dyn;
  pci.layout = layout;

  VkPipeline pipe = VK_NULL_HANDLE;
  if (vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1u, &pci, nullptr, &pipe) != VK_SUCCESS) return VK_NULL_HANDLE;
  return pipe;
}

}  // namespace

Ui4BackdropBlur::~Ui4BackdropBlur() {
  shutdown();
}

bool Ui4BackdropBlur::init(VkDevice device, VmaAllocator_T* allocator, VkFormat primary_format, std::string& error) {
  shutdown();
  device_ = device;
  allocator_ = allocator;
  primary_format_ = primary_format;

  VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sci.magFilter = VK_FILTER_LINEAR;
  sci.minFilter = VK_FILTER_LINEAR;
  sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  VK_TRY(vkCreateSampler(device_, &sci, nullptr, &sampler_), "Ui4BackdropBlur sampler");

  VkDescriptorSetLayoutBinding bind{};
  bind.binding = 0u;
  bind.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  bind.descriptorCount = 1u;
  bind.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  VkDescriptorSetLayoutCreateInfo dsl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dsl.bindingCount = 1u;
  dsl.pBindings = &bind;
  VK_TRY(vkCreateDescriptorSetLayout(device_, &dsl, nullptr, &desc_layout_), "Ui4BackdropBlur desc layout");

  VkPushConstantRange push{VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(PushData)};
  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = 1u;
  plci.pSetLayouts = &desc_layout_;
  plci.pushConstantRangeCount = 1u;
  plci.pPushConstantRanges = &push;
  VK_TRY(vkCreatePipelineLayout(device_, &plci, nullptr, &pipe_layout_), "Ui4BackdropBlur pipeline layout");

  VkDescriptorPoolSize dps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3u};
  VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets = 3u;
  dpci.poolSizeCount = 1u;
  dpci.pPoolSizes = &dps;
  VK_TRY(vkCreateDescriptorPool(device_, &dpci, nullptr, &desc_pool_), "Ui4BackdropBlur desc pool");

  const VkDescriptorSetLayout layouts[3] = {desc_layout_, desc_layout_, desc_layout_};
  VkDescriptorSet sets[3]{};
  VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  dsai.descriptorPool = desc_pool_;
  dsai.descriptorSetCount = 3u;
  dsai.pSetLayouts = layouts;
  VK_TRY(vkAllocateDescriptorSets(device_, &dsai, sets), "Ui4BackdropBlur desc sets");
  half_a_.desc_set = sets[0];
  quarter_.desc_set = sets[1];
  half_b_.desc_set = sets[2];

  VkShaderModuleCreateInfo vci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  vci.codeSize = sizeof(kPost_vert_spv);
  vci.pCode = kPost_vert_spv;
  VK_TRY(vkCreateShaderModule(device_, &vci, nullptr, &vert_mod_), "Ui4BackdropBlur vert shader");
  VkShaderModuleCreateInfo fci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  fci.codeSize = sizeof(kUi_blur_frag_spv);
  fci.pCode = kUi_blur_frag_spv;
  VK_TRY(vkCreateShaderModule(device_, &fci, nullptr, &frag_mod_), "Ui4BackdropBlur frag shader");

  if (!create_pipeline(VK_FORMAT_R8G8B8A8_UNORM, false, pipe_intermediate_, error)) return false;
  if (!create_pipeline(primary_format_, true, pipe_composite_primary_, error)) return false;
  initialized_ = true;
  return true;
}

void Ui4BackdropBlur::shutdown() {
  if (!device_) return;
  auto free_target = [&](Target& t) {
    if (t.view) vkDestroyImageView(device_, t.view, nullptr);
    if (allocator_ && t.image) vmaDestroyImage(allocator_, t.image, t.alloc);
    t = Target{};
  };
  free_target(half_a_);
  free_target(quarter_);
  free_target(half_b_);
  for (auto& r : retired_) {
    if (r.view) vkDestroyImageView(device_, r.view, nullptr);
    if (allocator_ && r.image) vmaDestroyImage(allocator_, r.image, r.alloc);
  }
  retired_.clear();
  if (pipe_intermediate_) vkDestroyPipeline(device_, pipe_intermediate_, nullptr);
  if (pipe_composite_primary_) vkDestroyPipeline(device_, pipe_composite_primary_, nullptr);
  if (pipe_composite_alt_) vkDestroyPipeline(device_, pipe_composite_alt_, nullptr);
  if (vert_mod_) vkDestroyShaderModule(device_, vert_mod_, nullptr);
  if (frag_mod_) vkDestroyShaderModule(device_, frag_mod_, nullptr);
  if (pipe_layout_) vkDestroyPipelineLayout(device_, pipe_layout_, nullptr);
  if (desc_pool_) vkDestroyDescriptorPool(device_, desc_pool_, nullptr);
  if (desc_layout_) vkDestroyDescriptorSetLayout(device_, desc_layout_, nullptr);
  if (sampler_) vkDestroySampler(device_, sampler_, nullptr);
  pipe_intermediate_ = pipe_composite_primary_ = pipe_composite_alt_ = VK_NULL_HANDLE;
  vert_mod_ = frag_mod_ = VK_NULL_HANDLE;
  pipe_layout_ = VK_NULL_HANDLE;
  desc_pool_ = VK_NULL_HANDLE;
  desc_layout_ = VK_NULL_HANDLE;
  sampler_ = VK_NULL_HANDLE;
  cached_w_ = cached_h_ = 0u;
  primary_format_ = alt_format_ = VK_FORMAT_UNDEFINED;
  device_ = VK_NULL_HANDLE;
  allocator_ = nullptr;
  initialized_ = false;
}

void Ui4BackdropBlur::begin_frame(uint64_t frame_index) {
  if (!initialized_) return;
  while (!retired_.empty() && retired_.front().retire_frame <= frame_index) {
    auto& r = retired_.front();
    if (r.view) vkDestroyImageView(device_, r.view, nullptr);
    if (allocator_ && r.image) vmaDestroyImage(allocator_, r.image, r.alloc);
    retired_.pop_front();
  }
}

bool Ui4BackdropBlur::create_pipeline(VkFormat format, bool blend, VkPipeline& out_pipe, std::string& error) {
  out_pipe = create_kawase_pipeline(device_, pipe_layout_, vert_mod_, frag_mod_, format, blend);
  if (!out_pipe) {
    error = "Ui4BackdropBlur pipeline creation failed";
    return false;
  }
  return true;
}

VkPipeline Ui4BackdropBlur::composite_pipeline_for(VkFormat format) {
  if (format == primary_format_ || format == VK_FORMAT_UNDEFINED) return pipe_composite_primary_;
  if (format == alt_format_ && pipe_composite_alt_) return pipe_composite_alt_;
  if (pipe_composite_alt_) {
    vkDestroyPipeline(device_, pipe_composite_alt_, nullptr);
    pipe_composite_alt_ = VK_NULL_HANDLE;
  }
  std::string err;
  if (!create_pipeline(format, true, pipe_composite_alt_, err)) return pipe_composite_primary_;
  alt_format_ = format;
  return pipe_composite_alt_;
}

bool Ui4BackdropBlur::allocate_target(Target& t, uint32_t w, uint32_t h, uint64_t frame_index) {
  if (t.image) {
    retired_.push_back({t.image, t.view, t.alloc, frame_index + kRetireFrames});
    t.image = VK_NULL_HANDLE;
    t.view = VK_NULL_HANDLE;
    t.alloc = nullptr;
  }
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = VK_FORMAT_R8G8B8A8_UNORM;
  ici.extent = {w, h, 1u};
  ici.mipLevels = 1u;
  ici.arrayLayers = 1u;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(allocator_, &ici, &aci, &t.image, &t.alloc, nullptr) != VK_SUCCESS) return false;

  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = t.image;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = VK_FORMAT_R8G8B8A8_UNORM;
  vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  if (vkCreateImageView(device_, &vci, nullptr, &t.view) != VK_SUCCESS) {
    vmaDestroyImage(allocator_, t.image, t.alloc);
    t.image = VK_NULL_HANDLE;
    t.alloc = nullptr;
    return false;
  }
  t.width = w;
  t.height = h;
  t.layout = VK_IMAGE_LAYOUT_UNDEFINED;
  t.stage = VK_PIPELINE_STAGE_2_NONE;
  t.access = VK_ACCESS_2_NONE;

  VkDescriptorImageInfo info{sampler_, t.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet wds{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  wds.dstSet = t.desc_set;
  wds.dstBinding = 0u;
  wds.descriptorCount = 1u;
  wds.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  wds.pImageInfo = &info;
  vkUpdateDescriptorSets(device_, 1u, &wds, 0u, nullptr);
  return true;
}

bool Ui4BackdropBlur::ensure_targets(uint32_t width, uint32_t height, uint64_t frame_index) {
  if (cached_w_ == width && cached_h_ == height && half_a_.image && quarter_.image && half_b_.image) return true;
  const uint32_t hw = std::max(2u, width / 2u);
  const uint32_t hh = std::max(2u, height / 2u);
  const uint32_t qw = std::max(2u, width / 4u);
  const uint32_t qh = std::max(2u, height / 4u);
  if (!allocate_target(half_a_, hw, hh, frame_index) || !allocate_target(quarter_, qw, qh, frame_index) ||
      !allocate_target(half_b_, hw, hh, frame_index)) {
    return false;
  }
  cached_w_ = width;
  cached_h_ = height;
  return true;
}

void Ui4BackdropBlur::record_blur_step(VkCommandBuffer cmd, Target& src, Target& dst, float offset_px) {
  image_barrier(cmd, src.image, VK_IMAGE_ASPECT_COLOR_BIT, src.layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                src.stage, src.access, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  src.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  src.stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  src.access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;

  image_barrier(cmd, dst.image, VK_IMAGE_ASPECT_COLOR_BIT, dst.layout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                dst.stage, dst.access, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  dst.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  dst.stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  dst.access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;

  VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  ca.imageView = dst.view;
  ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  ca.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {dst.width, dst.height}};
  ri.layerCount = 1u;
  ri.colorAttachmentCount = 1u;
  ri.pColorAttachments = &ca;

  vkCmdBeginRendering(cmd, &ri);
  VkViewport vp{0.0f, 0.0f, static_cast<float>(dst.width), static_cast<float>(dst.height), 0.0f, 1.0f};
  VkRect2D sc{{0, 0}, {dst.width, dst.height}};
  vkCmdSetViewport(cmd, 0u, 1u, &vp);
  vkCmdSetScissor(cmd, 0u, 1u, &sc);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_intermediate_);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout_, 0u, 1u, &src.desc_set, 0u, nullptr);
  PushData pc{};
  pc.inv_tex_w = 1.0f / static_cast<float>(std::max(1u, src.width));
  pc.inv_tex_h = 1.0f / static_cast<float>(std::max(1u, src.height));
  pc.offset_px = offset_px;
  pc.alpha = -1.0f;
  vkCmdPushConstants(cmd, pipe_layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(pc), &pc);
  vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
  vkCmdEndRendering(cmd);
}

bool Ui4BackdropBlur::record(VkCommandBuffer cmd, VkImage final_image, VkImageView final_view, VkFormat final_format,
                             VkImageLayout& layout, VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access,
                             uint32_t width, uint32_t height, uint64_t frame_index, const Ui4BackdropBlurRequest& req) {
  if (!initialized_ || !req.active || req.alpha <= 1e-3f || req.radius_px <= 0.25f || width < 4u || height < 4u) {
    return false;
  }
  if (!ensure_targets(width, height, frame_index)) return false;

  // 1. Hardware linear downsample blit from final_image -> half_a_.
  image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, last_stage,
                last_access, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
  layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  last_stage = VK_PIPELINE_STAGE_2_BLIT_BIT;
  last_access = VK_ACCESS_2_TRANSFER_READ_BIT;

  image_barrier(cmd, half_a_.image, VK_IMAGE_ASPECT_COLOR_BIT, half_a_.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                half_a_.stage, half_a_.access, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
  half_a_.layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  half_a_.stage = VK_PIPELINE_STAGE_2_BLIT_BIT;
  half_a_.access = VK_ACCESS_2_TRANSFER_WRITE_BIT;

  VkImageBlit blit{};
  blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  blit.srcOffsets[1] = {static_cast<int32_t>(width), static_cast<int32_t>(height), 1};
  blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  blit.dstOffsets[1] = {static_cast<int32_t>(half_a_.width), static_cast<int32_t>(half_a_.height), 1};
  vkCmdBlitImage(cmd, final_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, half_a_.image,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &blit, VK_FILTER_LINEAR);

  // 2. Three ping-pong Kawase blur passes (1/2 -> 1/4 -> 1/2 -> 1/4) for smooth bokeh glass blur.
  const float r_scale = std::clamp(req.radius_px / 14.0f, 0.35f, 2.5f);
  record_blur_step(cmd, half_a_, quarter_, 1.25f * r_scale);
  record_blur_step(cmd, quarter_, half_b_, 1.85f * r_scale);
  record_blur_step(cmd, half_b_, quarter_, 1.45f * r_scale);

  // 3. Final frosted-glass alpha-blended composite back onto final_image.
  image_barrier(cmd, quarter_.image, VK_IMAGE_ASPECT_COLOR_BIT, quarter_.layout,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, quarter_.stage, quarter_.access,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  quarter_.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  quarter_.stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  quarter_.access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;

  image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                last_stage, last_access, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  last_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  last_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;

  VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  ca.imageView = final_view;
  ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  ca.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
  ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {width, height}};
  ri.layerCount = 1u;
  ri.colorAttachmentCount = 1u;
  ri.pColorAttachments = &ca;

  vkCmdBeginRendering(cmd, &ri);
  VkViewport vp{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f};
  VkRect2D sc{{0, 0}, {width, height}};
  vkCmdSetViewport(cmd, 0u, 1u, &vp);
  vkCmdSetScissor(cmd, 0u, 1u, &sc);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, composite_pipeline_for(final_format));
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout_, 0u, 1u, &quarter_.desc_set, 0u, nullptr);
  PushData pc{};
  pc.inv_tex_w = 1.0f / static_cast<float>(std::max(1u, quarter_.width));
  pc.inv_tex_h = 1.0f / static_cast<float>(std::max(1u, quarter_.height));
  pc.offset_px = 1.15f * r_scale;
  pc.alpha = std::clamp(req.alpha, 0.0f, 1.0f);
  pc.tint_r = req.tint[0];
  pc.tint_g = req.tint[1];
  pc.tint_b = req.tint[2];
  pc.desat = std::clamp(req.desat, 0.0f, 1.0f);
  vkCmdPushConstants(cmd, pipe_layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(pc), &pc);
  vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
  vkCmdEndRendering(cmd);
  return true;
}

}  // namespace carview
