// Helper for WorldGpu graphics pipeline assembly (keeps world_gpu.cpp under monolith ceilings).
#pragma once

#include <volk.h>

namespace carview::world_gpu_detail {

struct GfxPipeBase {
  VkDevice device = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  const VkPipelineInputAssemblyStateCreateInfo* assembly = nullptr;
  const VkPipelineViewportStateCreateInfo* viewport = nullptr;
  const VkPipelineRasterizationStateCreateInfo* base_raster = nullptr;
  const VkPipelineColorBlendAttachmentState* base_attachment = nullptr;
  const VkPipelineColorBlendStateCreateInfo* base_blend = nullptr;
  const VkPipelineDynamicStateCreateInfo* dynamic = nullptr;
  VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
  bool post_enabled = false;
  VkFormat color_format = VK_FORMAT_UNDEFINED;
  VkFormat depth_format = VK_FORMAT_UNDEFINED;
};

struct GfxPipeVariant {
  VkPipelineCache cache = VK_NULL_HANDLE;
  VkShaderModule vs = VK_NULL_HANDLE;
  VkShaderModule fs = VK_NULL_HANDLE;
  const VkSpecializationInfo* vs_spec = nullptr;
  const VkSpecializationInfo* fs_spec = nullptr;
  const VkPipelineVertexInputStateCreateInfo* vertex_input = nullptr;
  VkCullModeFlags cull = VK_CULL_MODE_NONE;
  bool coverage = false;
  bool depth_write = true;
  VkCompareOp depth_op = VK_COMPARE_OP_LESS_OR_EQUAL;
  bool color_out = true;
};

inline VkResult create_world_gfx_pipeline(const GfxPipeBase& b, const GfxPipeVariant& p, VkPipeline* dst) {
  const VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                      VK_SHADER_STAGE_VERTEX_BIT, p.vs, "main", p.vs_spec},
                                                     {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                      VK_SHADER_STAGE_FRAGMENT_BIT, p.fs, "main", p.fs_spec}};
  VkPipelineRasterizationStateCreateInfo rstate = *b.base_raster;
  rstate.cullMode = p.cull;
  VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  multisample.rasterizationSamples = b.samples;
  multisample.alphaToCoverageEnable = (p.coverage && b.samples != VK_SAMPLE_COUNT_1_BIT) ? VK_TRUE : VK_FALSE;
  VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  depth.depthTestEnable = VK_TRUE;
  depth.depthWriteEnable = p.depth_write ? VK_TRUE : VK_FALSE;
  depth.depthCompareOp = p.depth_op;
  VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rendering.colorAttachmentCount = p.color_out ? 1u : 0u;
  rendering.pColorAttachmentFormats = p.color_out ? &b.color_format : nullptr;
  rendering.depthAttachmentFormat = b.depth_format;
  VkPipelineColorBlendAttachmentState catt = *b.base_attachment;
  if (p.coverage && b.post_enabled) {
    catt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
  }
  VkPipelineColorBlendStateCreateInfo cblend = *b.base_blend;
  cblend.attachmentCount = p.color_out ? 1u : 0u;
  cblend.pAttachments = p.color_out ? &catt : nullptr;
  VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  info.pNext = &rendering;
  info.stageCount = p.fs ? 2u : 1u;
  info.pStages = stages;
  info.pVertexInputState = p.vertex_input;
  info.pInputAssemblyState = b.assembly;
  info.pViewportState = b.viewport;
  info.pRasterizationState = &rstate;
  info.pMultisampleState = &multisample;
  info.pDepthStencilState = &depth;
  info.pColorBlendState = &cblend;
  info.pDynamicState = b.dynamic;
  info.layout = b.layout;
  return vkCreateGraphicsPipelines(b.device, p.cache, 1, &info, nullptr, dst);
}

}  // namespace carview::world_gpu_detail
