// Guest-authoritative CMapRenderer Vulkan 1.3 pass for ShiftFixedFuncUiExecutor (Render ABI v29).
// Implements exact retail Xenos minimap road/icon shaders and blend modes (including VK_BLEND_OP_MAX).
#include "render/ui4_ff_exec_cache.h"
#include "render/ui4_ff_executor.h"
#include "render/ui4_ff_math.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "ui4_map_frag_spv.h"
#include "ui4_map_vert_spv.h"

namespace carview {
namespace {

struct MapPushConstants {
  float view_proj[16];
  uint32_t shader_mode;
  uint32_t is_pwl_srgb;
  float chunk_alpha;
  float half_px_x;
  float half_px_y;
};
static_assert(sizeof(MapPushConstants) == 84u);

bool make_map_shader_mod(VkDevice dev, const uint32_t* code, size_t bytes, VkShaderModule& out) {
  VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  ci.codeSize = bytes;
  ci.pCode = code;
  return vkCreateShaderModule(dev, &ci, nullptr, &out) == VK_SUCCESS;
}

void fill_map_blend_state(uint8_t blend_mode, VkPipelineColorBlendAttachmentState& att) {
  att = {};
  att.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  att.blendEnable = VK_TRUE;
  // Color: 0/1 = 0x01610706 / 0x01600706 (SRC_ALPHA / INV_SRC_ALPHA / ADD);
  //        2/3 = 0x01610100 / 0x01600100 (ZERO / ONE / ADD).
  if (blend_mode == 2u || blend_mode == 3u) {
    att.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO;
    att.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
  } else {
    att.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    att.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  }
  att.colorBlendOp = VK_BLEND_OP_ADD;
  // Retail Xenos RB_BLENDCONTROL0 alpha_op=kMax (0x0160xxxx / 0x0161xxxx):
  // both Xenos hardware (spirv_translator_rb.cpp) and Vulkan VK_BLEND_OP_MAX compute max(Sa, Da).
  att.srcAlphaBlendFactor = (blend_mode == 1u || blend_mode == 3u) ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE;
  att.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
  att.alphaBlendOp = VK_BLEND_OP_MAX;
}

VkDescriptorSet alloc_map_desc_set(VkDevice dev, VkDescriptorPool pool, VkDescriptorSetLayout dsl, VkSampler sampler,
                                   VkImageView view) {
  VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  dsai.descriptorPool = pool;
  dsai.descriptorSetCount = 1u;
  dsai.pSetLayouts = &dsl;
  VkDescriptorSet dset = VK_NULL_HANDLE;
  if (vkAllocateDescriptorSets(dev, &dsai, &dset) != VK_SUCCESS) return VK_NULL_HANDLE;
  VkDescriptorImageInfo ii{sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  const VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, dset,    0u,     0u, 1u,
                               VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ii,     nullptr, nullptr};
  vkUpdateDescriptorSets(dev, 1u, &w, 0u, nullptr);
  return dset;
}

}  // namespace

bool ShiftFixedFuncUiExecutor::init_map_pass(std::string& error) {
  if (!make_map_shader_mod(device_, kUi4_map_vert_spv, sizeof(kUi4_map_vert_spv), map_vert_) ||
      !make_map_shader_mod(device_, kUi4_map_frag_spv, sizeof(kUi4_map_frag_spv), map_frag_)) {
    error = "ShiftFixedFuncUiExecutor map shader module creation failed";
    return false;
  }
  const VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u,
                                sizeof(MapPushConstants)};
  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = 1u;
  plci.pSetLayouts = &vf_dsl_;  // Reuses single binding-0 combined image sampler layout.
  plci.pushConstantRangeCount = 1u;
  plci.pPushConstantRanges = &pcr;
  if (vkCreatePipelineLayout(device_, &plci, nullptr, &map_layout_) != VK_SUCCESS) {
    error = "ShiftFixedFuncUiExecutor map pipeline layout failed";
    return false;
  }
  VkPhysicalDeviceFeatures dev_feats{};
  VkPhysicalDeviceProperties dev_props{};
  if (phys_) {
    vkGetPhysicalDeviceFeatures(phys_, &dev_feats);
    vkGetPhysicalDeviceProperties(phys_, &dev_props);
  }
  VkSamplerCreateInfo msci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  msci.magFilter = VK_FILTER_LINEAR;
  msci.minFilter = VK_FILTER_LINEAR;
  msci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
  msci.addressModeU = msci.addressModeV = msci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  msci.minLod = 0.0f;
  msci.maxLod = 1.0f;
  if (dev_feats.samplerAnisotropy && dev_props.limits.maxSamplerAnisotropy >= 2.0f) {
    msci.anisotropyEnable = VK_TRUE;
    msci.maxAnisotropy = std::min(8.0f, dev_props.limits.maxSamplerAnisotropy);
  }
  if (vkCreateSampler(device_, &msci, nullptr, &map_sampler_) != VK_SUCCESS) {
    error = "ShiftFixedFuncUiExecutor map sampler creation failed";
    return false;
  }
  return true;
}

void ShiftFixedFuncUiExecutor::destroy_map_pass() {
  if (device_) {
    for (auto& [k, p] : map_pipelines_) {
      if (p) vkDestroyPipeline(device_, p, nullptr);
    }
    for (auto& [k, s] : map_bias_samplers_) {
      if (s) vkDestroySampler(device_, s, nullptr);
    }
    if (map_sampler_) vkDestroySampler(device_, map_sampler_, nullptr);
    if (map_layout_) vkDestroyPipelineLayout(device_, map_layout_, nullptr);
    if (map_vert_) vkDestroyShaderModule(device_, map_vert_, nullptr);
    if (map_frag_) vkDestroyShaderModule(device_, map_frag_, nullptr);
  }
  map_pipelines_.clear();
  map_bias_samplers_.clear();
  map_sampler_ = VK_NULL_HANDLE;
  map_layout_ = VK_NULL_HANDLE;
  map_vert_ = VK_NULL_HANDLE;
  map_frag_ = VK_NULL_HANDLE;
  active_map_rtt_id_ = 0u;
  active_map_rtt_ = nullptr;
  active_map_inline_ = false;
}

VkSampler ShiftFixedFuncUiExecutor::get_or_create_map_sampler(float mip_lod_bias) {
  if (!device_ || std::fabs(mip_lod_bias) < 0.01f) return map_sampler_ ? map_sampler_ : sampler_linear_;
  const int32_t key = static_cast<int32_t>(std::lround(mip_lod_bias * 8.0f));
  if (key == 0) return map_sampler_ ? map_sampler_ : sampler_linear_;
  if (auto it = map_bias_samplers_.find(key); it != map_bias_samplers_.end()) return it->second;
  VkPhysicalDeviceFeatures dev_feats{};
  VkPhysicalDeviceProperties dev_props{};
  if (phys_) {
    vkGetPhysicalDeviceFeatures(phys_, &dev_feats);
    vkGetPhysicalDeviceProperties(phys_, &dev_props);
  }
  const float max_bias = (dev_props.limits.maxSamplerLodBias > 0.0f) ? dev_props.limits.maxSamplerLodBias : 4.0f;
  VkSamplerCreateInfo msci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  msci.magFilter = VK_FILTER_LINEAR;
  msci.minFilter = VK_FILTER_LINEAR;
  msci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
  msci.addressModeU = msci.addressModeV = msci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  msci.mipLodBias = std::clamp(float(key) / 8.0f, -max_bias, max_bias);
  msci.minLod = 0.0f;
  msci.maxLod = 1.0f;
  if (dev_feats.samplerAnisotropy && dev_props.limits.maxSamplerAnisotropy >= 2.0f) {
    msci.anisotropyEnable = VK_TRUE;
    msci.maxAnisotropy = std::min(8.0f, dev_props.limits.maxSamplerAnisotropy);
  }
  VkSampler smp = VK_NULL_HANDLE;
  if (vkCreateSampler(device_, &msci, nullptr, &smp) != VK_SUCCESS) {
    return map_sampler_ ? map_sampler_ : sampler_linear_;
  }
  map_bias_samplers_.emplace(key, smp);
  return smp;
}

VkPipeline ShiftFixedFuncUiExecutor::get_or_create_map_pipeline(VkFormat color_fmt, VkFormat ds_fmt,
                                                                uint8_t blend_mode) {
  const uint8_t bm = blend_mode & 3u;
  const uint64_t key = (uint64_t(color_fmt) << 20u) | (uint64_t(ds_fmt) << 4u) | uint64_t(bm);
  if (auto it = map_pipelines_.find(key); it != map_pipelines_.end()) return it->second;

  VkPipelineShaderStageCreateInfo stages[2]{};
  stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
  stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  stages[0].module = map_vert_;
  stages[0].pName = "main";
  stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
  stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[1].module = map_frag_;
  stages[1].pName = "main";

  const VkVertexInputBindingDescription binding{0u, sizeof(ShiftUi4MapVertex), VK_VERTEX_INPUT_RATE_VERTEX};
  const VkVertexInputAttributeDescription attrs[3] = {
      {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, 0u},
      {1u, 0u, VK_FORMAT_R32G32_SFLOAT, 12u},
      {2u, 0u, VK_FORMAT_R8G8B8A8_UNORM, 20u},
  };
  VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  vi.vertexBindingDescriptionCount = 1u;
  vi.pVertexBindingDescriptions = &binding;
  vi.vertexAttributeDescriptionCount = 3u;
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

  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  ds.depthTestEnable = VK_FALSE;
  ds.depthWriteEnable = VK_FALSE;

  VkPipelineColorBlendAttachmentState att{};
  fill_map_blend_state(bm, att);
  VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1u;
  cb.pAttachments = &att;

  const VkDynamicState dyn_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 2u;
  dyn.pDynamicStates = dyn_states;

  const bool has_depth = (ds_fmt == VK_FORMAT_D24_UNORM_S8_UINT || ds_fmt == VK_FORMAT_D32_SFLOAT_S8_UINT);
  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1u;
  rend.pColorAttachmentFormats = &color_fmt;
  if (has_depth) rend.depthAttachmentFormat = ds_fmt;
  if (ds_fmt != VK_FORMAT_UNDEFINED) rend.stencilAttachmentFormat = ds_fmt;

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
  pci.layout = map_layout_;

  VkPipeline pipe = VK_NULL_HANDLE;
  const auto pso_t0 = std::chrono::steady_clock::now();
  const VkResult pso_res =
      vkCreateGraphicsPipelines(device_, ui4_ff_exec_cache::pipeline_cache(this), 1u, &pci, nullptr, &pipe);
  stats_.pso_ms += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - pso_t0).count();
  if (pso_res != VK_SUCCESS) {
    return VK_NULL_HANDLE;
  }
  map_pipelines_.emplace(key, pipe);
  return pipe;
}

void ShiftFixedFuncUiExecutor::exec_map_pass_begin(VkCommandBuffer cmd, uint32_t slot, uint32_t ds_idx,
                                                   VkImage main_image, VkImageView main_view, VkFormat main_format,
                                                   VkImageLayout& main_layout, VkPipelineStageFlags2& last_stage,
                                                   VkAccessFlags2& last_access, uint32_t target_w, uint32_t target_h,
                                                   uint32_t stream_cw, uint32_t stream_ch, PassState& ps,
                                                   const uint8_t* rec, uint32_t rec_bytes, std::string* error) {
  if (rec_bytes < sizeof(ShiftUi4CmdMapPassBegin)) {
    ++stats_.invalid_records;
    return;
  }
  ShiftUi4CmdMapPassBegin mp{};
  std::memcpy(&mp, rec, sizeof(mp));
  if (mp.use_rtt == 0u) {
    // Full-screen World Map renders inline onto main_view (clear_flags=0 preserves prior pixels,
    // and subsequent BEGIN_PASS uses LOAD_OP_LOAD).
    begin_main_pass(cmd, ds_idx, main_image, main_view, main_format, main_layout, last_stage, last_access, target_w,
                    target_h, stream_cw, stream_ch, 0u, 0u, 0u, true, false, false, false, false, false, ps);
    std::memcpy(active_map_view_proj_.data(), mp.view_proj, sizeof(float) * 16u);
    std::memcpy(active_map_viewport_.data(), mp.viewport, sizeof(float) * 6u);
    active_map_inline_ = true;
    active_map_rtt_ = nullptr;
    active_map_rtt_id_ = 0u;
    return;
  }
  end_active_pass(cmd, ps);
  const uint64_t rtt_id = mp.rtt_stable_id ? mp.rtt_stable_id : 0x4D41505041535301ull;
  const uint32_t base_w = mp.width ? mp.width : (stream_cw ? stream_cw : 1280u);
  const uint32_t base_h = mp.height ? mp.height : (stream_ch ? stream_ch : 720u);
  const uint32_t ref_cw = stream_cw ? stream_cw : 1280u;
  const uint32_t ref_ch = stream_ch ? stream_ch : 720u;
  const uint32_t rw = (target_w > ref_cw && ref_cw > 0u)
                          ? std::max(base_w, uint32_t(std::lround(double(base_w) * double(target_w) / double(ref_cw))))
                          : base_w;
  const uint32_t rh = (target_h > ref_ch && ref_ch > 0u)
                          ? std::max(base_h, uint32_t(std::lround(double(base_h) * double(target_h) / double(ref_ch))))
                          : base_h;
  auto [it, ins] = rtt_group_map_.emplace(rtt_id, next_rtt_group_id_);
  if (ins) ++next_rtt_group_id_;
  Ui4RttTarget* rt = rtt_.acquire(it->second, rw, rh, error, slot);
  if (!rt) return;
  rtt_.begin_target(cmd, *rt, true);
  std::memcpy(active_map_view_proj_.data(), mp.view_proj, sizeof(float) * 16u);
  std::memcpy(active_map_viewport_.data(), mp.viewport, sizeof(float) * 6u);
  active_map_inline_ = false;
  active_map_rtt_id_ = rtt_id;
  active_map_rtt_ = rt;
  ps = {true,  true,  rtt_id, rt, rt->color_format, rt->stencil_format, rw, rh, base_w, base_h, 0u, false, false,
        false, false, false,  1u};
  in_render_pass_ = true;
  ++stats_.passes_executed;
  ++stats_.rtt_passes;
}

void ShiftFixedFuncUiExecutor::exec_map_draw(VkCommandBuffer cmd, uint32_t slot, const PassState& ps,
                                             const uint8_t* rec, uint32_t rec_bytes) {
  if ((!active_map_rtt_ && !active_map_inline_) || !ps.active || rec_bytes < sizeof(ShiftUi4CmdMapDraw)) {
    ++stats_.invalid_records;
    return;
  }
  ShiftUi4CmdMapDraw md{};
  std::memcpy(&md, rec, sizeof(md));
  const size_t path_pad = (size_t(md.tex_path_bytes) + 3u) & ~size_t(3u);
  const size_t vb_bytes = size_t(md.vertex_count) * sizeof(ShiftUi4MapVertex);
  const size_t ib_bytes = size_t(md.index_count) * sizeof(uint16_t);
  const size_t need = sizeof(md) + path_pad + vb_bytes + ib_bytes;
  if (md.vertex_count == 0u || md.index_count == 0u || rec_bytes < need) {
    ++stats_.invalid_records;
    return;
  }
  const char* path_ptr = reinterpret_cast<const char*>(rec + sizeof(md));
  const std::string_view inline_path(path_ptr, md.tex_path_bytes);
  const uint8_t* vb_src = rec + sizeof(md) + path_pad;
  const uint8_t* ib_src = vb_src + vb_bytes;

  size_t vb_off = 0u, ib_off = 0u;
  if (!ensure_buf_space(slot, vbs_[slot], vb_bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 16u, vb_off) ||
      !ensure_buf_space(slot, ibs_[slot], ib_bytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, 16u, ib_off)) {
    return;
  }
  std::memcpy(static_cast<uint8_t*>(vbs_[slot].mapped) + vb_off, vb_src, vb_bytes);
  std::memcpy(static_cast<uint8_t*>(ibs_[slot].mapped) + ib_off, ib_src, ib_bytes);

  VkPipeline pipe = get_or_create_map_pipeline(ps.color_format, ps.ds_format, md.blend_mode);
  if (!pipe) return;
  bool is_pwl_srgb = false;
  VkImageView tex_view = ((md.shader_mode == 2u || md.shader_mode == 3u || md.shader_mode == 4u) && md.tex.kind != 0u)
                             ? resolve_texture_view(md.tex, inline_path, true, &is_pwl_srgb)
                             : white_tex_.view;
  const float sx = float(ps.width) / float(std::max(1u, ps.canvas_w));
  const float sy = float(ps.height) / float(std::max(1u, ps.canvas_h));
  const float min_scale = std::min(sx, sy);
  // Short 2-mip map icon sheets (MapIconSheet[Small].xds, smallest mip >= 256) preserve guest mip
  // selection under resolution scaling via +log2(scale) LOD bias, matching Xenos scaled RTTs.
  const float icon_lod_bias = (md.shader_mode == 2u && min_scale > 1.01f) ? std::log2(min_scale) : 0.0f;
  VkSampler map_smp = get_or_create_map_sampler(icon_lod_bias);
  VkImageView bind_view = tex_view ? tex_view : white_tex_.view;
  VkDescriptorSet dset = ui4_ff_exec_cache::find_samp_desc(this, slot, map_smp, bind_view);
  if (!dset) {
    dset = alloc_map_desc_set(device_, desc_pools_[slot], vf_dsl_, map_smp, bind_view);
    if (dset) ui4_ff_exec_cache::store_samp_desc(this, slot, map_smp, bind_view, dset);
  }
  if (!dset) return;

  const float base_vw = (active_map_viewport_[2] > 1.0f) ? active_map_viewport_[2] : float(std::max(1u, ps.canvas_w));
  const float base_vh = (active_map_viewport_[3] > 1.0f) ? active_map_viewport_[3] : float(std::max(1u, ps.canvas_h));
  float vx = 0.0f, vy = 0.0f, vw = float(ps.width), vh = float(ps.height);
  if (active_map_inline_ && !ps.is_rtt) {
    // Match apply_dynamic_viewport_scissor() uniform aspect-preserving centering so fullscreen SELECT
    // World Map aligns 1:1 with UI4 cursor/legend on 16:10 (2400x1504 Astra) and 20:9 displays.
    const uint32_t cw = ps.canvas_w ? ps.canvas_w : ps.width;
    const uint32_t ch = ps.canvas_h ? ps.canvas_h : ps.height;
    const auto svp = ui4_scale_viewport_rect(active_map_viewport_[0], active_map_viewport_[1], base_vw, base_vh, cw, ch,
                                             ps.width, ps.height, false);
    vx = std::clamp(svp[0], 0.0f, float(ps.width));
    vy = std::clamp(svp[1], 0.0f, float(ps.height));
    vw = std::clamp(svp[2], 1.0f, std::max(1.0f, float(ps.width) - vx));
    vh = std::clamp(svp[3], 1.0f, std::max(1.0f, float(ps.height) - vy));
  } else {
    vx = std::clamp(active_map_viewport_[0] * sx, 0.0f, float(ps.width));
    vy = std::clamp(active_map_viewport_[1] * sy, 0.0f, float(ps.height));
    vw = (active_map_viewport_[2] > 1.0f) ? std::clamp(active_map_viewport_[2] * sx, 1.0f, float(ps.width) - vx)
                                          : float(ps.width);
    vh = (active_map_viewport_[3] > 1.0f) ? std::clamp(active_map_viewport_[3] * sy, 1.0f, float(ps.height) - vy)
                                          : float(ps.height);
  }
  const VkViewport vp{vx, vy, vw, vh, 0.0f, 1.0f};
  const VkRect2D sc{{int32_t(vx), int32_t(vy)}, {uint32_t(std::max(1.0f, vw)), uint32_t(std::max(1.0f, vh))}};
  vkCmdSetViewport(cmd, 0u, 1u, &vp);
  vkCmdSetScissor(cmd, 0u, 1u, &sc);

  MapPushConstants pc{};
  std::memcpy(pc.view_proj, active_map_view_proj_.data(), sizeof(pc.view_proj));
  pc.shader_mode = md.shader_mode;
  pc.is_pwl_srgb = is_pwl_srgb ? 1u : 0u;
  pc.chunk_alpha = md.chunk_alpha;
  // Retail Xenos D3D9 half-pixel center offset is in guest viewport pixels (base_vw, base_vh),
  // matching ui4_apply_d3d9_half_pixel_to_vulkan and Xenos resolution scaling.
  pc.half_px_x = 1.0f / std::max(base_vw, 1.0f);
  pc.half_px_y = 1.0f / std::max(base_vh, 1.0f);

  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, map_layout_, 0u, 1u, &dset, 0u, nullptr);
  vkCmdPushConstants(cmd, map_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(pc), &pc);
  const VkBuffer vbuf = vbs_[slot].buffer;
  const VkDeviceSize voff = static_cast<VkDeviceSize>(vb_off);
  vkCmdBindVertexBuffers(cmd, 0u, 1u, &vbuf, &voff);
  vkCmdBindIndexBuffer(cmd, ibs_[slot].buffer, static_cast<VkDeviceSize>(ib_off), VK_INDEX_TYPE_UINT16);
  vkCmdDrawIndexed(cmd, md.index_count, 1u, 0u, 0, 0u);
  ++stats_.custom_map_draws;
}

void ShiftFixedFuncUiExecutor::exec_map_pass_end(VkCommandBuffer cmd, PassState& ps, const uint8_t* rec,
                                                 uint32_t rec_bytes) {
  (void)rec;
  (void)rec_bytes;
  if (active_map_inline_) {
    end_active_pass(cmd, ps);
    active_map_inline_ = false;
    return;
  }
  if (!active_map_rtt_) return;
  Ui4RttTarget* rt = active_map_rtt_;
  end_active_pass(cmd, ps);
  if (rt->color_view) {
    set_active_custom_view(6u, rt->color_view);
    set_persistent_custom_view(6u, rt->color_view);
    if (active_map_rtt_id_ != 0u) {
      external_textures_.erase(active_map_rtt_id_);
    }
  }
  active_map_rtt_ = nullptr;
  active_map_rtt_id_ = 0u;
}

void ShiftFixedFuncUiExecutor::set_inline_custom_map_quad(VkImageView view, float x, float y, float w, float h,
                                                          float alpha) {
  inline_custom_map_view_ = view;
  inline_custom_map_rect_ = {x, y, w, h};
  inline_custom_map_alpha_ = std::clamp(std::isfinite(alpha) ? alpha : 1.0f, 0.0f, 1.0f);
}

void ShiftFixedFuncUiExecutor::composite_inline_custom_map(
    VkCommandBuffer cmd, uint32_t slot, uint32_t ds_idx, VkImage main_image, VkImageView main_view,
    VkFormat main_format, VkImageLayout& main_layout, VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access,
    uint32_t target_w, uint32_t target_h, uint32_t stream_cw, uint32_t stream_ch, const PassState& saved,
    bool default_gamma2, bool default_fm3_snap, bool stream_has_z, bool has_z_en, bool has_z_wr, bool preserve_depth,
    PassState& ps) {
  const VkImageView view = inline_custom_map_view_;
  const auto rect = inline_custom_map_rect_;
  const float alpha = inline_custom_map_alpha_;
  inline_custom_map_view_ = VK_NULL_HANDLE;
  if (!view || rect[2] <= 0.5f || rect[3] <= 0.5f) return;

  const uint32_t cw = saved.canvas_w ? saved.canvas_w : (stream_cw ? stream_cw : target_w);
  const uint32_t ch = saved.canvas_h ? saved.canvas_h : (stream_ch ? stream_ch : target_h);
  const bool g2 = saved.active ? saved.gamma2_encode : default_gamma2;
  const bool snap = saved.active ? saved.fm3_pixel_snap : default_fm3_snap;
  const bool revz = saved.active ? saved.fm3_revz : (default_fm3_snap && stream_has_z);
  const uint8_t proj_m = saved.active ? saved.projection_mode : 0u;
  if (!ps.active) {
    begin_main_pass(cmd, ds_idx, main_image, main_view, main_format, main_layout, last_stage, last_access, target_w,
                    target_h, cw, ch, 0u, 0u, proj_m, g2, snap, revz, has_z_en, has_z_wr, preserve_depth, ps);
  }
  if (!ps.active) return;

  struct InlineOvVert {
    float pos[3];
    float color[4];
    float uv[2];
  };
  struct alignas(16) InlineOvUbo {
    float transform[16];
    float uv_scale_offset[4];
    float diffuse_color[4];
    float ambient_color[4];
    float weights[4];
    float global_params[4];
  };

  const float fcw = float(std::max(1u, ps.canvas_w ? ps.canvas_w : ps.width));
  const float fch = float(std::max(1u, ps.canvas_h ? ps.canvas_h : ps.height));
  const float x0 = 2.0f * (rect[0] / fcw) - 1.0f;
  const float x1 = 2.0f * ((rect[0] + rect[2]) / fcw) - 1.0f;
  const float y_top = 1.0f - 2.0f * (rect[1] / fch);
  const float y_bot = 1.0f - 2.0f * ((rect[1] + rect[3]) / fch);
  const InlineOvVert verts[6] = {
      {{x0, y_top, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}},
      {{x1, y_top, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 0.0f}},
      {{x1, y_bot, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}},
      {{x0, y_top, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}},
      {{x1, y_bot, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}},
      {{x0, y_bot, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 1.0f}},
  };
  InlineOvUbo ub{};
  ub.transform[0] = ub.transform[5] = ub.transform[10] = ub.transform[15] = 1.0f;
  ub.uv_scale_offset[0] = ub.uv_scale_offset[1] = 1.0f;
  ub.weights[1] = 1.0f;
  ub.global_params[0] = alpha;
  ub.global_params[1] = 1.0f;

  size_t vb_off = 0u, ubo_off = 0u;
  if (!ensure_buf_space(slot, vbs_[slot], sizeof(verts), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 16u, vb_off) ||
      !ensure_buf_space(slot, ubos_[slot], sizeof(ub), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ubo_align_, ubo_off)) {
    return;
  }
  std::memcpy(static_cast<uint8_t*>(vbs_[slot].mapped) + vb_off, verts, sizeof(verts));
  std::memcpy(static_cast<uint8_t*>(ubos_[slot].mapped) + ubo_off, &ub, sizeof(ub));

  Ui4FfPipelineKey pk{};
  pk.kind = 1u;
  pk.color_format = ps.color_format;
  pk.ds_format = ps.ds_format;
  pk.has_depth_att = ps.is_rtt ? 0u : 1u;
  pk.sample_count = (ps.sample_count == 2u) ? 2u : 1u;
  pk.blend_enable = 1u;
  pk.src_blend = 6u;
  pk.dst_blend = 7u;
  pk.blend_op = 1u;
  pk.cull_mode = 1u;
  pk.topology = SHIFT_UI4_PRIM_TRIANGLELIST;
  VkPipeline pipe = get_or_create_pipeline(pk);
  VkDescriptorSet dset = alloc_overlay_desc_set(slot, ubos_[slot].buffer, ubo_off, sizeof(ub), view);
  if (!pipe || !dset) return;

  ShiftUi4RenderState rs{};
  if (!apply_dynamic_viewport_scissor(cmd, rs, ps)) return;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
  const uint32_t dyn_off = static_cast<uint32_t>(ubo_off);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ov_layout_, 0u, 1u, &dset, 1u, &dyn_off);
  const VkDeviceSize vbo = vb_off;
  vkCmdBindVertexBuffers(cmd, 0u, 1u, &vbs_[slot].buffer, &vbo);
  vkCmdDraw(cmd, 6u, 1u, 0u, 0u);
}

}  // namespace carview
