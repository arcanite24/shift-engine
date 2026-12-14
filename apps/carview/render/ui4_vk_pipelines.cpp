#include "render/ui4_vk_renderer.h"

#include "renderer_internal.h"
#include "ui4_mesh_frag_spv.h"
#include "ui4_mesh_vert_spv.h"

namespace carview {
namespace {

VkPipelineColorBlendAttachmentState blend_state_for(shift::ui::v4::BlendMode mode, bool color_write) {
  VkPipelineColorBlendAttachmentState a{};
  a.colorWriteMask =
      color_write
          ? (VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT)
          : 0u;
  a.blendEnable = color_write ? VK_TRUE : VK_FALSE;
  a.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
  a.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  a.alphaBlendOp = VK_BLEND_OP_ADD;
  a.colorBlendOp = VK_BLEND_OP_ADD;
  switch (mode) {
    case shift::ui::v4::BlendMode::kPremul:
      a.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
      a.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
      break;
    case shift::ui::v4::BlendMode::kAdditive:
      a.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
      a.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
      break;
    case shift::ui::v4::BlendMode::kMultiply:
      a.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
      a.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
      break;
    case shift::ui::v4::BlendMode::kSubtract:
      a.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
      a.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
      a.colorBlendOp = VK_BLEND_OP_REVERSE_SUBTRACT;
      break;
    case shift::ui::v4::BlendMode::kScreen:
      a.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
      a.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
      break;
    case shift::ui::v4::BlendMode::kAlpha:
    default:
      a.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
      a.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
      break;
  }
  return a;
}

VkPipeline build_ui4_pipeline(VkDevice device, VkPipelineLayout layout, VkShaderModule vert, VkShaderModule frag,
                              VkFormat color_format, VkFormat stencil_format, shift::ui::v4::BlendMode blend,
                              bool color_write, bool stencil_enable, VkCompareOp stencil_cmp, VkStencilOp pass_op,
                              uint32_t write_mask) {
  const VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                      VK_SHADER_STAGE_VERTEX_BIT, vert, "main", nullptr},
                                                     {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                      VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main", nullptr}};

  const VkVertexInputBindingDescription binding{0u, sizeof(shift::ui::v4::Ui4Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
  const VkVertexInputAttributeDescription attrs[4] = {
      {0u, 0u, VK_FORMAT_R32G32B32A32_SFLOAT, 0u},
      {1u, 0u, VK_FORMAT_R32G32_SFLOAT, 16u},
      {2u, 0u, VK_FORMAT_R32G32_SFLOAT, 24u},
      {3u, 0u, VK_FORMAT_R32G32B32A32_SFLOAT, 32u},
  };
  VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  vi.vertexBindingDescriptionCount = 1u;
  vi.pVertexBindingDescriptions = &binding;
  vi.vertexAttributeDescriptionCount = 4u;
  vi.pVertexAttributeDescriptions = attrs;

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

  VkStencilOpState sop{};
  sop.failOp = VK_STENCIL_OP_KEEP;
  sop.passOp = pass_op;
  sop.depthFailOp = VK_STENCIL_OP_KEEP;
  sop.compareOp = stencil_cmp;
  sop.compareMask = 0xFFu;
  sop.writeMask = write_mask;
  sop.reference = 0u;

  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  ds.depthTestEnable = VK_FALSE;
  ds.depthWriteEnable = VK_FALSE;
  ds.stencilTestEnable = (stencil_enable && stencil_format != VK_FORMAT_UNDEFINED) ? VK_TRUE : VK_FALSE;
  ds.front = sop;
  ds.back = sop;

  const VkPipelineColorBlendAttachmentState att = blend_state_for(blend, color_write);
  VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1u;
  cb.pAttachments = &att;

  const VkDynamicState dyn_states[3] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                        VK_DYNAMIC_STATE_STENCIL_REFERENCE};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 3u;
  dyn.pDynamicStates = dyn_states;

  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1u;
  rend.pColorAttachmentFormats = &color_format;
  if (stencil_format != VK_FORMAT_UNDEFINED) rend.stencilAttachmentFormat = stencil_format;

  VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  pci.pNext = &rend;
  pci.stageCount = 2u;
  pci.pStages = stages;
  pci.pVertexInputState = &vi;
  pci.pInputAssemblyState = &ia;
  pci.pViewportState = &vp;
  pci.pRasterizationState = &rs;
  pci.pMultisampleState = &ms;
  pci.pDepthStencilState = &ds;
  pci.pColorBlendState = &cb;
  pci.pDynamicState = &dyn;
  pci.layout = layout;

  VkPipeline pipe = VK_NULL_HANDLE;
  if (vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1u, &pci, nullptr, &pipe) != VK_SUCCESS) return VK_NULL_HANDLE;
  return pipe;
}

}  // namespace

bool Ui4VkRenderer::create_pipelines(VkFormat color_format, std::string& error) {
  VkShaderModule vert = VK_NULL_HANDLE;
  VkShaderModule frag = VK_NULL_HANDLE;
  VkShaderModuleCreateInfo vci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  vci.codeSize = sizeof(kUi4_mesh_vert_spv);
  vci.pCode = kUi4_mesh_vert_spv;
  if (vkCreateShaderModule(device_, &vci, nullptr, &vert) != VK_SUCCESS) {
    error = "Ui4VkRenderer vertex shader module failed";
    return false;
  }
  VkShaderModuleCreateInfo fci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  fci.codeSize = sizeof(kUi4_mesh_frag_spv);
  fci.pCode = kUi4_mesh_frag_spv;
  if (vkCreateShaderModule(device_, &fci, nullptr, &frag) != VK_SUCCESS) {
    vkDestroyShaderModule(device_, vert, nullptr);
    error = "Ui4VkRenderer fragment shader module failed";
    return false;
  }

  bool ok = true;
  for (uint32_t i = 0; i < kBlendPipelineCount; ++i) {
    const auto mode = static_cast<shift::ui::v4::BlendMode>(i);
    blend_pipes_[i] = build_ui4_pipeline(device_, pipe_layout_, vert, frag, color_format, stencil_format_, mode, true,
                                         false, VK_COMPARE_OP_ALWAYS, VK_STENCIL_OP_KEEP, 0x00u);
    blend_stencil_pipes_[i] = build_ui4_pipeline(device_, pipe_layout_, vert, frag, color_format, stencil_format_, mode,
                                                 true, true, VK_COMPARE_OP_EQUAL, VK_STENCIL_OP_KEEP, 0x00u);
    if (!blend_pipes_[i] || !blend_stencil_pipes_[i]) ok = false;
  }

  stencil_push_pipe_ = build_ui4_pipeline(device_, pipe_layout_, vert, frag, color_format, stencil_format_,
                                          shift::ui::v4::BlendMode::kAlpha, false, true, VK_COMPARE_OP_EQUAL,
                                          VK_STENCIL_OP_INCREMENT_AND_CLAMP, 0xFFu);
  stencil_pop_pipe_ = build_ui4_pipeline(device_, pipe_layout_, vert, frag, color_format, stencil_format_,
                                         shift::ui::v4::BlendMode::kAlpha, false, true, VK_COMPARE_OP_EQUAL,
                                         VK_STENCIL_OP_DECREMENT_AND_CLAMP, 0xFFu);
  if (!stencil_push_pipe_ || !stencil_pop_pipe_) ok = false;

  vkDestroyShaderModule(device_, vert, nullptr);
  vkDestroyShaderModule(device_, frag, nullptr);
  if (!ok) error = "Ui4VkRenderer graphics pipeline creation failed";
  return ok;
}

}  // namespace carview
