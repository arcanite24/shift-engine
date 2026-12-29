// Offscreen 1-sample HDR Vulkan pipelines for cockpit rearview mirrors and dynamic cubemaps.
#include "render/showroom_mirror_pipes.h"

#include "particle_frag_spv.h"
#include "particle_vert_spv.h"
#include "showroom_frag_spv.h"
#include "showroom_internal.h"
#include "showroom_vert_spv.h"
#include "world_frag_spv.h"
#include "world_vert_spv.h"

#include <cstddef>

namespace carview {
namespace {

VkResult make_shader_module(VkDevice device, const uint32_t* code, size_t bytes, VkShaderModule& out) {
  VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  ci.codeSize = bytes;
  ci.pCode = code;
  return vkCreateShaderModule(device, &ci, nullptr, &out);
}

void create_mirror_car_glass_pipe(VkDevice device, VkPipelineCache cache, VkPipelineLayout car_layout,
                                  const VkPipelineRenderingCreateInfo& rend, const VkSpecializationInfo& spec2,
                                  const VkPipelineInputAssemblyStateCreateInfo& ia,
                                  const VkPipelineViewportStateCreateInfo& vp,
                                  const VkPipelineRasterizationStateCreateInfo& rs,
                                  const VkPipelineMultisampleStateCreateInfo& ms,
                                  const VkPipelineDepthStencilStateCreateInfo& ds,
                                  const VkPipelineDynamicStateCreateInfo& dyn, VkPipeline& out_pipe) {
  VkShaderModule sv = VK_NULL_HANDLE, sf = VK_NULL_HANDLE;
  if (make_shader_module(device, kShowroom_vert_spv, sizeof(kShowroom_vert_spv), sv) == VK_SUCCESS &&
      make_shader_module(device, kShowroom_frag_spv, sizeof(kShowroom_frag_spv), sf) == VK_SUCCESS) {
    const VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                    VK_SHADER_STAGE_VERTEX_BIT, sv, "main", nullptr},
                                                   {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                    VK_SHADER_STAGE_FRAGMENT_BIT, sf, "main", &spec2}};
    VkVertexInputBindingDescription vbind{0, sizeof(cars::bake::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription vattrs[5] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(cars::bake::Vertex, position)},
        {1, 0, VK_FORMAT_R16G16B16A16_SNORM, offsetof(cars::bake::Vertex, frame)},
        {2, 0, VK_FORMAT_R16G16_UNORM, offsetof(cars::bake::Vertex, uv0)},
        {3, 0, VK_FORMAT_R16G16_UNORM, offsetof(cars::bake::Vertex, uv1)},
        {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(cars::bake::Vertex, lighting)}};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &vbind;
    vi.vertexAttributeDescriptionCount = 5;
    vi.pVertexAttributeDescriptions = vattrs;
    VkPipelineColorBlendAttachmentState ba{};
    ba.blendEnable = VK_TRUE;
    ba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.colorBlendOp = VK_BLEND_OP_ADD;
    ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.alphaBlendOp = VK_BLEND_OP_ADD;
    ba.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &rend;
    gp.stageCount = 2;
    gp.pStages = st;
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &ds;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &dyn;
    gp.layout = car_layout;
    vkCreateGraphicsPipelines(device, cache, 1, &gp, nullptr, &out_pipe);
  }
  if (sv) vkDestroyShaderModule(device, sv, nullptr);
  if (sf) vkDestroyShaderModule(device, sf, nullptr);
}

void create_mirror_particle_pipes(
    VkDevice device, VkPipelineCache cache, VkPipelineLayout particle_layout, const VkPipelineRenderingCreateInfo& rend,
    const VkSpecializationInfo& spec2, const VkPipelineInputAssemblyStateCreateInfo& ia,
    const VkPipelineViewportStateCreateInfo& vp, const VkPipelineRasterizationStateCreateInfo& rs,
    const VkPipelineMultisampleStateCreateInfo& ms, const VkPipelineDepthStencilStateCreateInfo& ds,
    const VkPipelineDynamicStateCreateInfo& dyn, VkPipeline& out_alpha, VkPipeline& out_add) {
  VkShaderModule pv = VK_NULL_HANDLE, pf = VK_NULL_HANDLE;
  if (make_shader_module(device, kParticle_vert_spv, sizeof(kParticle_vert_spv), pv) == VK_SUCCESS &&
      make_shader_module(device, kParticle_frag_spv, sizeof(kParticle_frag_spv), pf) == VK_SUCCESS) {
    const VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                    VK_SHADER_STAGE_VERTEX_BIT, pv, "main", nullptr},
                                                   {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                    VK_SHADER_STAGE_FRAGMENT_BIT, pf, "main", &spec2}};
    VkVertexInputBindingDescription bind{0, 96, VK_VERTEX_INPUT_RATE_INSTANCE};
    const VkVertexInputAttributeDescription attrs[6] = {
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},  {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 32}, {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 48},
        {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 64}, {5, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 80}};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &bind;
    vi.vertexAttributeDescriptionCount = 6;
    vi.pVertexAttributeDescriptions = attrs;
    VkPipelineColorBlendAttachmentState ba{};
    ba.blendEnable = VK_TRUE;
    ba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.colorBlendOp = VK_BLEND_OP_ADD;
    ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.alphaBlendOp = VK_BLEND_OP_ADD;
    ba.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &rend;
    gp.stageCount = 2;
    gp.pStages = st;
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &ds;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &dyn;
    gp.layout = particle_layout;
    vkCreateGraphicsPipelines(device, cache, 1, &gp, nullptr, &out_alpha);
    ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    vkCreateGraphicsPipelines(device, cache, 1, &gp, nullptr, &out_add);
  }
  if (pv) vkDestroyShaderModule(device, pv, nullptr);
  if (pf) vkDestroyShaderModule(device, pf, nullptr);
}

void create_mirror_world_pipes(VkDevice device, VkPipelineCache cache, VkPipelineLayout world_layout,
                               const VkPipelineRenderingCreateInfo& rend, const VkSpecializationInfo& spec2,
                               bool reverse_z, const VkPipelineInputAssemblyStateCreateInfo& ia,
                               const VkPipelineViewportStateCreateInfo& vp,
                               const VkPipelineRasterizationStateCreateInfo& rs,
                               const VkPipelineMultisampleStateCreateInfo& ms,
                               const VkPipelineDepthStencilStateCreateInfo& ds, MirrorExtraPipes& out) {
  VkShaderModule wv = VK_NULL_HANDLE, wf = VK_NULL_HANDLE;
  if (make_shader_module(device, kWorld_vert_spv, sizeof(kWorld_vert_spv), wv) == VK_SUCCESS &&
      make_shader_module(device, kWorld_frag_spv, sizeof(kWorld_frag_spv), wf) == VK_SUCCESS) {
    // Pass-mode specialization for alpha-blended road markings/decals (kWorldPassMode = 5, kEnvProbe = true).
    struct AlphaSpecData {
      VkBool32 linear_out;
      VkBool32 rev_z;
      VkBool32 env_probe;
      int32_t pass_mode;
    };
    const AlphaSpecData alpha_data{VK_TRUE, reverse_z ? VK_TRUE : VK_FALSE, VK_TRUE, 5};
    const VkSpecializationMapEntry alpha_map[4] = {
        {0, offsetof(AlphaSpecData, linear_out), sizeof(VkBool32)},
        {1, offsetof(AlphaSpecData, rev_z), sizeof(VkBool32)},
        {3, offsetof(AlphaSpecData, env_probe), sizeof(VkBool32)},
        {6, offsetof(AlphaSpecData, pass_mode), sizeof(int32_t)},
    };
    const VkSpecializationInfo alpha_spec{4, alpha_map, sizeof(alpha_data), &alpha_data};

    const VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                    VK_SHADER_STAGE_VERTEX_BIT, wv, "main", &spec2},
                                                   {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                    VK_SHADER_STAGE_FRAGMENT_BIT, wf, "main", &spec2}};
    VkVertexInputBindingDescription wbind{0, sizeof(WorldVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription wattrs[7] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(WorldVertex, position)},
        {1, 0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(WorldVertex, normal)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVertex, uv0)},
        {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVertex, uv1)},
        {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(WorldVertex, colour)},
        {5, 0, VK_FORMAT_R16G16B16A16_SINT, offsetof(WorldVertex, centre)},
        {6, 0, VK_FORMAT_R16G16_SFLOAT, offsetof(WorldVertex, uv2)}};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &wbind;
    vi.vertexAttributeDescriptionCount = 7;
    vi.pVertexAttributeDescriptions = wattrs;
    VkPipelineRasterizationStateCreateInfo wrs = rs;
    wrs.frontFace = VK_FRONT_FACE_CLOCKWISE;
    wrs.depthBiasEnable = VK_TRUE;
    VkPipelineDepthStencilStateCreateInfo wds = ds;
    wds.depthWriteEnable = VK_TRUE;
    const VkDynamicState wdyn_states[3] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                           VK_DYNAMIC_STATE_DEPTH_BIAS};
    VkPipelineDynamicStateCreateInfo wdyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    wdyn.dynamicStateCount = 3;
    wdyn.pDynamicStates = wdyn_states;
    VkPipelineColorBlendAttachmentState ba{};
    ba.blendEnable = VK_TRUE;
    ba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.colorBlendOp = VK_BLEND_OP_ADD;
    ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.alphaBlendOp = VK_BLEND_OP_ADD;
    ba.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &rend;
    gp.stageCount = 2;
    gp.pStages = st;
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &wrs;
    gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &wds;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &wdyn;
    gp.layout = world_layout;
    vkCreateGraphicsPipelines(device, cache, 1, &gp, nullptr, &out.world_water);

    // 1-sample HDR world alpha pipeline for road markings / starting-grid stripes (RDLINE_*/RDDET_*)
    // in cockpit rearview & side mirrors (matches Xenos Z=on/ro(gequal) + main pass world_alpha_).
    const VkPipelineShaderStageCreateInfo st_alpha[2] = {st[0],
                                                         {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr,
                                                          0, VK_SHADER_STAGE_FRAGMENT_BIT, wf, "main", &alpha_spec}};
    VkPipelineDepthStencilStateCreateInfo ads = ds;
    ads.depthWriteEnable = VK_FALSE;
    gp.pStages = st_alpha;
    gp.pDepthStencilState = &ads;
    vkCreateGraphicsPipelines(device, cache, 1, &gp, nullptr, &out.world_alpha);

    // 1-sample HDR world dither pipeline (world_frag + back-face culling) for LOD-fading world draws.
    VkPipelineRasterizationStateCreateInfo drs = wrs;
    drs.cullMode = VK_CULL_MODE_BACK_BIT;
    VkPipelineColorBlendAttachmentState dba{};
    dba.blendEnable = VK_FALSE;
    dba.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo dcb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    dcb.attachmentCount = 1;
    dcb.pAttachments = &dba;
    gp.pStages = st;
    gp.pDepthStencilState = &wds;
    gp.pRasterizationState = &drs;
    gp.pColorBlendState = &dcb;
    vkCreateGraphicsPipelines(device, cache, 1, &gp, nullptr, &out.world_dither);
  }
  if (wv) vkDestroyShaderModule(device, wv, nullptr);
  if (wf) vkDestroyShaderModule(device, wf, nullptr);
}

}  // namespace

MirrorExtraPipes create_mirror_extra_pipes(VkDevice device, VkPipelineCache cache, VkPipelineLayout car_layout,
                                           VkPipelineLayout particle_layout, VkPipelineLayout world_layout,
                                           VkFormat hdr_fmt, VkFormat depth_format, bool reverse_z) {
  MirrorExtraPipes out{};
  const VkBool32 spec_vals[2] = {VK_TRUE, reverse_z ? VK_TRUE : VK_FALSE};
  const VkSpecializationMapEntry spec_map[2] = {{0, 0, sizeof(VkBool32)}, {1, sizeof(VkBool32), sizeof(VkBool32)}};
  const VkSpecializationInfo spec2{2, spec_map, sizeof(spec_vals), spec_vals};

  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = vp.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL;
  rs.cullMode = VK_CULL_MODE_NONE;
  rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
  rs.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  ds.depthTestEnable = VK_TRUE;
  ds.depthWriteEnable = VK_FALSE;
  ds.depthCompareOp = reverse_z ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_LESS_OR_EQUAL;
  const VkDynamicState dyn_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 2;
  dyn.pDynamicStates = dyn_states;
  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1;
  rend.pColorAttachmentFormats = &hdr_fmt;
  rend.depthAttachmentFormat = depth_format;

  if (car_layout) {
    create_mirror_car_glass_pipe(device, cache, car_layout, rend, spec2, ia, vp, rs, ms, ds, dyn, out.car_glass);
  }
  if (particle_layout) {
    create_mirror_particle_pipes(device, cache, particle_layout, rend, spec2, ia, vp, rs, ms, ds, dyn,
                                 out.particle_alpha, out.particle_add);
  }
  if (world_layout) {
    create_mirror_world_pipes(device, cache, world_layout, rend, spec2, reverse_z, ia, vp, rs, ms, ds, out);
  }
  return out;
}

void destroy_mirror_extra_pipes(VkDevice device, MirrorExtraPipes& pipes) {
  if (!device) return;
  if (pipes.car_glass) vkDestroyPipeline(device, pipes.car_glass, nullptr);
  if (pipes.particle_alpha) vkDestroyPipeline(device, pipes.particle_alpha, nullptr);
  if (pipes.particle_add) vkDestroyPipeline(device, pipes.particle_add, nullptr);
  if (pipes.world_water) vkDestroyPipeline(device, pipes.world_water, nullptr);
  if (pipes.world_dither) vkDestroyPipeline(device, pipes.world_dither, nullptr);
  if (pipes.world_alpha) vkDestroyPipeline(device, pipes.world_alpha, nullptr);
  pipes = {};
}

}  // namespace carview
