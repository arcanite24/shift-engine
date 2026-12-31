// Vulkan 1.3 pipeline cache, D3D9 state mapping, and descriptor layouts for ShiftFixedFuncUiExecutor (Wave P2-1).
#include "render/ui4_ff_exec_cache.h"
#include "render/ui4_ff_executor.h"

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <vk_mem_alloc.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <chrono>
#include <cstring>

#include "ui4_ff_frag_spv.h"
#include "ui4_ff_vert_spv.h"
#include "ui4_overlay_frag_spv.h"
#include "ui4_overlay_vert_spv.h"
#include "ui4_vfont_frag_spv.h"
#include "ui4_vfont_vert_spv.h"

namespace carview {
namespace {

VkBlendFactor map_d3d_blend(uint8_t b, VkBlendFactor fallback) {
  // Exact Xbox 360 Xenos D3D9 D3DBLEND enum values (#476/#478):
  // 0=ZERO, 1=ONE, 4=SRCCOLOR, 5=INVSRCCOLOR, 6=SRCALPHA, 7=INVSRCALPHA, 8=DESTCOLOR, 9=INVDESTCOLOR,
  // 10=DESTALPHA, 11=INVDESTALPHA, 12=SRCALPHASAT, 13=BLENDFACTOR, 14=INVBLENDFACTOR, 15=CONSTALPHA, 16=INVCONSTALPHA.
  switch (b) {
    case 0u:
      return VK_BLEND_FACTOR_ZERO;
    case 1u:
      return VK_BLEND_FACTOR_ONE;
    case 4u:
      return VK_BLEND_FACTOR_SRC_COLOR;
    case 5u:
      return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case 6u:
      return VK_BLEND_FACTOR_SRC_ALPHA;
    case 7u:
      return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case 8u:
      return VK_BLEND_FACTOR_DST_COLOR;
    case 9u:
      return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case 10u:
      return VK_BLEND_FACTOR_DST_ALPHA;
    case 11u:
      return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case 12u:
      return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    case 13u:
      return VK_BLEND_FACTOR_CONSTANT_COLOR;
    case 14u:
      return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
    case 15u:
      return VK_BLEND_FACTOR_CONSTANT_ALPHA;
    case 16u:
      return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
    default:
      return fallback;
  }
}

VkBlendOp map_d3d_blend_op(uint8_t op) {
  switch (op) {
    case 2u:
      return VK_BLEND_OP_SUBTRACT;
    case 3u:
      return VK_BLEND_OP_REVERSE_SUBTRACT;
    case 4u:
      return VK_BLEND_OP_MIN;
    case 5u:
      return VK_BLEND_OP_MAX;
    default:
      return VK_BLEND_OP_ADD;
  }
}

VkCullModeFlags map_d3d_cull(uint8_t c) {
  // Exact Xenos PA_SU_SC_MODE_CNTL mapping (verified on live FH1FRM01 UI4 draws #4192..#4211):
  // With VK_FRONT_FACE_COUNTER_CLOCKWISE (Xenos face=0 CCW):
  //   1 = D3DCULL_NONE -> VK_CULL_MODE_NONE
  //   2 = D3DCULL_CW (X360 0x2: face=CCW, cull_back=1) -> VK_CULL_MODE_BACK_BIT (culls CW back faces)
  //   3 / 6 = D3DCULL_CCW (X360 0x6: face=CW, cull_back=1) -> VK_CULL_MODE_FRONT_BIT (culls CCW faces)
  if (c == 2u) return VK_CULL_MODE_BACK_BIT;
  if (c == 3u || c == 6u) return VK_CULL_MODE_FRONT_BIT;
  return VK_CULL_MODE_NONE;
}

VkCompareOp map_d3d_cmp(uint8_t f) {
  switch (f) {
    case 1u:
      return VK_COMPARE_OP_NEVER;
    case 2u:
      return VK_COMPARE_OP_LESS;
    case 3u:
      return VK_COMPARE_OP_EQUAL;
    case 4u:
      return VK_COMPARE_OP_LESS_OR_EQUAL;
    case 5u:
      return VK_COMPARE_OP_GREATER;
    case 6u:
      return VK_COMPARE_OP_NOT_EQUAL;
    case 7u:
      return VK_COMPARE_OP_GREATER_OR_EQUAL;
    default:
      return VK_COMPARE_OP_ALWAYS;
  }
}

VkStencilOp map_d3d_stencil_op(uint8_t op) {
  switch (op) {
    case 2u:
      return VK_STENCIL_OP_ZERO;
    case 3u:
      return VK_STENCIL_OP_REPLACE;
    case 4u:
      return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
    case 5u:
      return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
    case 6u:
      return VK_STENCIL_OP_INVERT;
    case 7u:
      return VK_STENCIL_OP_INCREMENT_AND_WRAP;
    case 8u:
      return VK_STENCIL_OP_DECREMENT_AND_WRAP;
    default:
      return VK_STENCIL_OP_KEEP;
  }
}

VkPrimitiveTopology map_topology(uint8_t prim) {
  switch (prim) {
    case SHIFT_UI4_PRIM_POINTLIST:
      return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    case SHIFT_UI4_PRIM_LINELIST:
      return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    case SHIFT_UI4_PRIM_LINESTRIP:
      return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
    case SHIFT_UI4_PRIM_TRIANGLESTRIP:
      return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    default:
      return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  }
}

bool make_shader_mod(VkDevice dev, const uint32_t* code, size_t bytes, VkShaderModule& out) {
  VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  ci.codeSize = bytes;
  ci.pCode = code;
  return vkCreateShaderModule(dev, &ci, nullptr, &out) == VK_SUCCESS;
}

uint32_t fill_vertex_input(uint32_t kind, VkVertexInputBindingDescription& binding,
                           VkVertexInputAttributeDescription attrs[4]) {
  if (kind == 0u) {
    binding = {0u, 32u, VK_VERTEX_INPUT_RATE_VERTEX};
    attrs[0] = {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, 0u};
    attrs[1] = {1u, 0u, VK_FORMAT_R32G32B32_SFLOAT, 12u};
    attrs[2] = {2u, 0u, VK_FORMAT_R32G32_SFLOAT, 24u};
    return 3u;
  }
  if (kind == 1u) {
    binding = {0u, 36u, VK_VERTEX_INPUT_RATE_VERTEX};
    attrs[0] = {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, 0u};
    attrs[1] = {1u, 0u, VK_FORMAT_R32G32B32A32_SFLOAT, 12u};
    attrs[2] = {2u, 0u, VK_FORMAT_R32G32_SFLOAT, 28u};
    return 3u;
  }
  binding = {0u, sizeof(Ui4VFontGpuVertex), VK_VERTEX_INPUT_RATE_VERTEX};
  attrs[0] = {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, 0u};
  attrs[1] = {1u, 0u, VK_FORMAT_R32G32_SFLOAT, 12u};
  attrs[2] = {2u, 0u, VK_FORMAT_R32_SFLOAT, 20u};
  attrs[3] = {3u, 0u, VK_FORMAT_R32G32B32A32_SFLOAT, 24u};
  return 4u;
}

}  // namespace

size_t Ui4FfPipelineKeyHash::operator()(const Ui4FfPipelineKey& k) const {
  uint64_t h = 0x9e3779b97f4a7c15ull;
  auto mix = [&](uint64_t v) { h ^= v + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u); };
  mix(k.kind);
  mix(static_cast<uint64_t>(k.color_format));
  mix(static_cast<uint64_t>(k.ds_format));
  const uint64_t packed = uint64_t(k.blend_enable) | (uint64_t(k.src_blend) << 4u) | (uint64_t(k.dst_blend) << 8u) |
                          (uint64_t(k.blend_op) << 12u) | (uint64_t(k.cull_mode) << 16u) |
                          (uint64_t(k.z_enable) << 20u) | (uint64_t(k.z_write) << 24u) | (uint64_t(k.z_func) << 28u) |
                          (uint64_t(k.stencil_enable) << 32u) | (uint64_t(k.stencil_func) << 36u) |
                          (uint64_t(k.stencil_pass) << 40u) | (uint64_t(k.topology) << 48u) |
                          (uint64_t(k.has_depth_att) << 56u) | (uint64_t(k.sample_count) << 58u);
  mix(packed);
  return static_cast<size_t>(h);
}

bool ShiftFixedFuncUiExecutor::init_layouts_and_shaders(std::string& error) {
  if (!make_shader_mod(device_, kUi4_ff_vert_spv, sizeof(kUi4_ff_vert_spv), ff_vert_) ||
      !make_shader_mod(device_, kUi4_ff_frag_spv, sizeof(kUi4_ff_frag_spv), ff_frag_) ||
      !make_shader_mod(device_, kUi4_overlay_vert_spv, sizeof(kUi4_overlay_vert_spv), ov_vert_) ||
      !make_shader_mod(device_, kUi4_overlay_frag_spv, sizeof(kUi4_overlay_frag_spv), ov_frag_) ||
      !make_shader_mod(device_, kUi4_vfont_vert_spv, sizeof(kUi4_vfont_vert_spv), vf_vert_) ||
      !make_shader_mod(device_, kUi4_vfont_frag_spv, sizeof(kUi4_vfont_frag_spv), vf_frag_)) {
    error = "ShiftFixedFuncUiExecutor shader module creation failed";
    return false;
  }

  // FF layout: binding 0 UBO (VS+FS) + bindings 1..3 combined image samplers (stages 0..2).
  const VkDescriptorSetLayoutBinding ff_b[4] = {
      {0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1u, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
       nullptr},
      {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {2u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {3u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
  };
  VkDescriptorSetLayoutCreateInfo dci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dci.bindingCount = 4u;
  dci.pBindings = ff_b;
  if (vkCreateDescriptorSetLayout(device_, &dci, nullptr, &ff_dsl_) != VK_SUCCESS) {
    error = "ShiftFixedFuncUiExecutor FF descriptor layout failed";
    return false;
  }

  // Overlay layout: binding 0 UBO (VS+FS) + binding 1 sampler.
  const VkDescriptorSetLayoutBinding ov_b[2] = {
      {0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1u, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
       nullptr},
      {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
  };
  dci.bindingCount = 2u;
  dci.pBindings = ov_b;
  if (vkCreateDescriptorSetLayout(device_, &dci, nullptr, &ov_dsl_) != VK_SUCCESS) {
    error = "ShiftFixedFuncUiExecutor Overlay descriptor layout failed";
    return false;
  }

  // VFont layout: binding 0 CJK R8 atlas sampler + 80-byte push constant (mat4 mvp + vec4 params).
  const VkDescriptorSetLayoutBinding vf_b[1] = {
      {0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
  };
  dci.bindingCount = 1u;
  dci.pBindings = vf_b;
  if (vkCreateDescriptorSetLayout(device_, &dci, nullptr, &vf_dsl_) != VK_SUCCESS) {
    error = "ShiftFixedFuncUiExecutor VFont descriptor layout failed";
    return false;
  }

  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = 1u;
  plci.pSetLayouts = &ff_dsl_;
  if (vkCreatePipelineLayout(device_, &plci, nullptr, &ff_layout_) != VK_SUCCESS) {
    error = "ShiftFixedFuncUiExecutor FF pipeline layout failed";
    return false;
  }
  plci.pSetLayouts = &ov_dsl_;
  if (vkCreatePipelineLayout(device_, &plci, nullptr, &ov_layout_) != VK_SUCCESS) {
    error = "ShiftFixedFuncUiExecutor Overlay pipeline layout failed";
    return false;
  }
  const VkPushConstantRange vf_pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, 80u};
  plci.pSetLayouts = &vf_dsl_;
  plci.pushConstantRangeCount = 1u;
  plci.pPushConstantRanges = &vf_pcr;
  if (vkCreatePipelineLayout(device_, &plci, nullptr, &vf_layout_) != VK_SUCCESS) {
    error = "ShiftFixedFuncUiExecutor VFont pipeline layout failed";
    return false;
  }
  return true;
}

VkPipeline ShiftFixedFuncUiExecutor::get_or_create_pipeline(const Ui4FfPipelineKey& key) {
  if (auto it = pipelines_.find(key); it != pipelines_.end()) return it->second;

  VkShaderModule vmod = (key.kind == 0u) ? ff_vert_ : ((key.kind == 1u) ? ov_vert_ : vf_vert_);
  VkShaderModule fmod = (key.kind == 0u) ? ff_frag_ : ((key.kind == 1u) ? ov_frag_ : vf_frag_);
  VkPipelineLayout layout = (key.kind == 0u) ? ff_layout_ : ((key.kind == 1u) ? ov_layout_ : vf_layout_);

  const VkPipelineShaderStageCreateInfo stages[2] = {
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vmod, "main",
       nullptr},
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fmod, "main",
       nullptr},
  };

  VkVertexInputBindingDescription binding{};
  VkVertexInputAttributeDescription attrs[4]{};
  const uint32_t attr_count = fill_vertex_input(key.kind, binding, attrs);

  VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  vi.vertexBindingDescriptionCount = 1u;
  vi.pVertexBindingDescriptions = &binding;
  vi.vertexAttributeDescriptionCount = attr_count;
  vi.pVertexAttributeDescriptions = attrs;

  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = map_topology(key.topology);

  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = 1u;
  vp.scissorCount = 1u;

  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL;
  rs.cullMode = map_d3d_cull(key.cull_mode);
  // Negative-height Vulkan viewport flips D3D9 Y-up NDC to framebuffer Y-down; live Xenos UI4 FF meshes
  // use PA_SU_SC_MODE_CNTL=0x00218002 (face=0 CCW, cull_back=1), where lit front faces wind CCW and unlit
  // back faces wind CW in framebuffer Y-down space.
  rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
  rs.lineWidth = 1.0f;

  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = (key.sample_count == 2u) ? VK_SAMPLE_COUNT_2_BIT : VK_SAMPLE_COUNT_1_BIT;

  const bool has_ds = (key.ds_format != VK_FORMAT_UNDEFINED);
  const bool has_depth = (key.has_depth_att != 0u) && (key.ds_format == VK_FORMAT_D24_UNORM_S8_UINT ||
                                                       key.ds_format == VK_FORMAT_D32_SFLOAT_S8_UINT);
  VkStencilOpState sop{};
  sop.failOp = VK_STENCIL_OP_KEEP;
  sop.passOp = map_d3d_stencil_op(key.stencil_pass);
  sop.depthFailOp = VK_STENCIL_OP_KEEP;
  sop.compareOp = map_d3d_cmp(key.stencil_func);
  sop.compareMask = 0xFFu;
  sop.writeMask = key.stencil_enable ? 0xFFu : 0x00u;

  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  ds.depthTestEnable = (has_depth && key.z_enable != 0u) ? VK_TRUE : VK_FALSE;
  ds.depthWriteEnable = (has_depth && key.z_write != 0u) ? VK_TRUE : VK_FALSE;
  ds.depthCompareOp = map_d3d_cmp(key.z_func);
  ds.stencilTestEnable = (has_ds && key.stencil_enable != 0u) ? VK_TRUE : VK_FALSE;
  ds.front = sop;
  ds.back = sop;

  VkPipelineColorBlendAttachmentState att{};
  att.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  att.blendEnable = key.blend_enable != 0u ? VK_TRUE : VK_FALSE;
  att.srcColorBlendFactor = map_d3d_blend(key.src_blend, VK_BLEND_FACTOR_SRC_ALPHA);
  att.dstColorBlendFactor = map_d3d_blend(key.dst_blend, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA);
  att.colorBlendOp = map_d3d_blend_op(key.blend_op);
  att.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
  att.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  att.alphaBlendOp = VK_BLEND_OP_ADD;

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
  rend.pColorAttachmentFormats = &key.color_format;
  if (has_depth) rend.depthAttachmentFormat = key.ds_format;
  if (has_ds) rend.stencilAttachmentFormat = key.ds_format;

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
  const auto pso_t0 = std::chrono::steady_clock::now();
  const VkResult pso_res =
      vkCreateGraphicsPipelines(device_, ui4_ff_exec_cache::pipeline_cache(this), 1u, &pci, nullptr, &pipe);
  stats_.pso_ms += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - pso_t0).count();
  if (pso_res != VK_SUCCESS) {
    return VK_NULL_HANDLE;
  }
  pipelines_.emplace(key, pipe);
  return pipe;
}

void ShiftFixedFuncUiExecutor::prewarm_common_pipelines(VkFormat main_color_format) {
  if (!initialized_ || !device_) return;
  const float saved_pso_ms = stats_.pso_ms;
  const VkFormat main_fmt =
      (main_color_format != VK_FORMAT_UNDEFINED) ? main_color_format : VK_FORMAT_A2B10G10R10_UNORM_PACK32;
  const VkFormat rtt_fmt = VK_FORMAT_R8G8B8A8_UNORM;
  // Prewarm all 4 CMapRenderer blend modes for inline World Map and offscreen minimap RTT.
  for (uint8_t bm = 0u; bm < 4u; ++bm) {
    (void)get_or_create_map_pipeline(main_fmt, ds_format_, bm);
    (void)get_or_create_map_pipeline(main_fmt, VK_FORMAT_UNDEFINED, bm);
    (void)get_or_create_map_pipeline(rtt_fmt, VK_FORMAT_UNDEFINED, bm);
  }
  // Prewarm common FH1/FH2 UI4 FF mesh, overlay, and VFont pipeline permutations so driving &
  // World Map transitions never hit 14-44 ms lazy vkCreateGraphicsPipelines stalls on Adreno.
  auto warm = [&](uint32_t kind, VkFormat cf, VkFormat dsf, uint8_t blend, uint8_t sb, uint8_t db, uint8_t cull,
                  uint8_t st_en, uint8_t st_fn, uint8_t st_pass, uint8_t topo) {
    Ui4FfPipelineKey k{};
    k.kind = kind;
    k.color_format = cf;
    k.ds_format = dsf;
    k.blend_enable = blend;
    k.src_blend = sb;
    k.dst_blend = db;
    k.cull_mode = cull;
    k.stencil_enable = st_en;
    k.stencil_func = st_fn;
    k.stencil_pass = st_pass;
    k.topology = topo;
    (void)get_or_create_pipeline(k);
  };
  for (VkFormat cf : {main_fmt, rtt_fmt}) {
    const VkFormat dsf = (cf == main_fmt) ? ds_format_ : VK_FORMAT_UNDEFINED;
    for (uint8_t topo : {uint8_t(4u), uint8_t(5u)}) {
      for (uint8_t cull : {uint8_t(1u), uint8_t(3u)}) {
        warm(0u, cf, dsf, 0u, 6u, 7u, cull, 0u, 8u, 1u, topo);
        warm(0u, cf, dsf, 1u, 6u, 7u, cull, 0u, 8u, 1u, topo);
        warm(0u, cf, dsf, 1u, 1u, 7u, cull, 0u, 8u, 1u, topo);
        warm(0u, cf, dsf, 1u, 6u, 1u, cull, 0u, 8u, 1u, topo);
      }
      warm(0u, cf, dsf, 1u, 6u, 7u, 1u, 1u, 8u, 3u, topo);
      warm(0u, cf, dsf, 1u, 6u, 7u, 1u, 1u, 3u, 1u, topo);
    }
    warm(1u, cf, dsf, 0u, 6u, 7u, 1u, 0u, 8u, 1u, 4u);
    warm(1u, cf, dsf, 1u, 6u, 7u, 1u, 0u, 8u, 1u, 4u);
    warm(2u, cf, dsf, 1u, 6u, 7u, 1u, 0u, 8u, 1u, 4u);
    warm(2u, cf, dsf, 1u, 6u, 7u, 1u, 1u, 3u, 1u, 4u);
  }
  stats_.pso_ms = saved_pso_ms;
}

uint32_t fill_vertex_input(uint32_t kind, VkVertexInputBindingDescription& binding,
                           VkVertexInputAttributeDescription attrs[4]) {
  if (kind == 0u) {
    binding = {0u, 32u, VK_VERTEX_INPUT_RATE_VERTEX};
    attrs[0] = {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, 0u};
    attrs[1] = {1u, 0u, VK_FORMAT_R32G32B32_SFLOAT, 12u};
    attrs[2] = {2u, 0u, VK_FORMAT_R32G32_SFLOAT, 24u};
    return 3u;
  }
  if (kind == 1u) {
    binding = {0u, 36u, VK_VERTEX_INPUT_RATE_VERTEX};
    attrs[0] = {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, 0u};
    attrs[1] = {1u, 0u, VK_FORMAT_R32G32B32A32_SFLOAT, 12u};
    attrs[2] = {2u, 0u, VK_FORMAT_R32G32_SFLOAT, 28u};
    return 3u;
  }
  binding = {0u, sizeof(Ui4VFontGpuVertex), VK_VERTEX_INPUT_RATE_VERTEX};
  attrs[0] = {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, 0u};
  attrs[1] = {1u, 0u, VK_FORMAT_R32G32_SFLOAT, 12u};
  attrs[2] = {2u, 0u, VK_FORMAT_R32_SFLOAT, 20u};
  attrs[3] = {3u, 0u, VK_FORMAT_R32G32B32A32_SFLOAT, 24u};
  return 4u;
}

void ShiftFixedFuncUiExecutor::destroy_msaa_slot(uint32_t slot) {
  if (slot >= kTotalSlots) return;
  auto kill = [&](MsaaColorTex& m) {
    if (m.view && device_) vkDestroyImageView(device_, m.view, nullptr);
    if (m.image && allocator_) vmaDestroyImage(allocator_, m.image, m.alloc);
    m = {};
  };
  kill(msaa_color_[slot]);
  kill(msaa_bg_[slot]);
}

bool ShiftFixedFuncUiExecutor::ensure_msaa_color(uint32_t slot, uint32_t w, uint32_t h, VkFormat fmt) {
  if (slot >= kTotalSlots || w == 0u || h == 0u || fmt == VK_FORMAT_UNDEFINED) return false;
  auto& m = msaa_color_[slot];
  if (m.image && m.width == w && m.height == h && m.format == fmt) return true;
  if (m.image || m.view) {
    GpuTex old_t{m.image, m.view, m.alloc, m.width, m.height, false};
    retire_tex(slot, old_t);
    m = {};
  }
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = fmt;
  ici.extent = {w, h, 1u};
  ici.mipLevels = 1u;
  ici.arrayLayers = 1u;
  ici.samples = VK_SAMPLE_COUNT_2_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(allocator_, &ici, &aci, &m.image, &m.alloc, nullptr) != VK_SUCCESS) return false;
  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = m.image;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = fmt;
  vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  if (vkCreateImageView(device_, &vci, nullptr, &m.view) != VK_SUCCESS) {
    vmaDestroyImage(allocator_, m.image, m.alloc);
    m = {};
    return false;
  }
  m.format = fmt;
  m.layout = VK_IMAGE_LAYOUT_UNDEFINED;
  m.width = w;
  m.height = h;
  return true;
}

bool ShiftFixedFuncUiExecutor::ensure_msaa_bg(uint32_t slot, uint32_t w, uint32_t h, VkFormat fmt) {
  if (slot >= kTotalSlots || w == 0u || h == 0u || fmt == VK_FORMAT_UNDEFINED) return false;
  auto& m = msaa_bg_[slot];
  if (m.image && m.width == w && m.height == h && m.format == fmt) return true;
  if (m.image || m.view) {
    GpuTex old_t{m.image, m.view, m.alloc, m.width, m.height, false};
    retire_tex(slot, old_t);
    m = {};
  }
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = fmt;
  ici.extent = {w, h, 1u};
  ici.mipLevels = 1u;
  ici.arrayLayers = 1u;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(allocator_, &ici, &aci, &m.image, &m.alloc, nullptr) != VK_SUCCESS) return false;
  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = m.image;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = fmt;
  vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  if (vkCreateImageView(device_, &vci, nullptr, &m.view) != VK_SUCCESS) {
    vmaDestroyImage(allocator_, m.image, m.alloc);
    m = {};
    return false;
  }
  m.format = fmt;
  m.layout = VK_IMAGE_LAYOUT_UNDEFINED;
  m.width = w;
  m.height = h;
  return true;
}

void ShiftFixedFuncUiExecutor::prepare_msaa_bg_copy(VkCommandBuffer cmd, uint32_t slot, VkImage main_image,
                                                    VkImageLayout& main_layout, VkPipelineStageFlags2& last_stage,
                                                    VkAccessFlags2& last_access, uint32_t w, uint32_t h) {
  auto& bg = msaa_bg_[slot];
  VkImageMemoryBarrier2 pre[2]{};
  pre[0] = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  pre[0].srcStageMask = last_stage;
  pre[0].srcAccessMask = last_access;
  pre[0].dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  pre[0].dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
  pre[0].oldLayout = main_layout;
  pre[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  pre[0].image = main_image;
  pre[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};

  pre[1] = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  pre[1].srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  pre[1].srcAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
  pre[1].dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  pre[1].dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  pre[1].oldLayout = bg.layout;
  pre[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  pre[1].image = bg.image;
  pre[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};

  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 2u;
  dep.pImageMemoryBarriers = pre;
  vkCmdPipelineBarrier2(cmd, &dep);

  VkImageCopy reg{};
  reg.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  reg.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  reg.extent = {w, h, 1u};
  vkCmdCopyImage(cmd, main_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, bg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 1u, &reg);

  VkImageMemoryBarrier2 post{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  post.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  post.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  post.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  post.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
  post.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  post.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  post.image = bg.image;
  post.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  dep.imageMemoryBarrierCount = 1u;
  dep.pImageMemoryBarriers = &post;
  vkCmdPipelineBarrier2(cmd, &dep);

  bg.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  main_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  last_stage = VK_PIPELINE_STAGE_2_COPY_BIT;
  last_access = VK_ACCESS_2_TRANSFER_READ_BIT;
}

}  // namespace carview
