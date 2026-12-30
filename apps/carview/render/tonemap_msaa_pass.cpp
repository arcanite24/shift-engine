#include "render/tonemap_msaa_pass.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <unordered_map>

#include "msaa_tonemap_resolve_frag_spv.h"
#include "post_vert_spv.h"
#include "render/xb1_bloom_pass.h"
#include "render/xb1_lut8_grading_pass.h"
#include "render/xb1_rain_vfx_pass.h"
#include "render/xb1_sky_pass.h"
#include "render/xb1_ssr_pass.h"

namespace carview::detail {
namespace {

constexpr uint32_t kResolveSlots = 3u;

struct ResolvePush {
  float abc[4];
  float def[4];
  float meta[4];
  float exp_keys[4];
  float exp_ev[4];
};
static_assert(sizeof(ResolvePush) == 80u);

struct TonemapMsaaState {
  VkDevice device = VK_NULL_HANDLE;
  VkFormat format = VK_FORMAT_UNDEFINED;
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout pipe_layout = VK_NULL_HANDLE;
  VkPipeline pipeline = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::array<VkDescriptorSet, kResolveSlots> sets{};
  std::array<VkImageView, kResolveSlots> bound_msaa{};
  std::array<VkImageView, kResolveSlots> bound_lum{};
  bool failed = false;
};

std::mutex g_msaa_mutex;
std::unordered_map<const Renderer*, TonemapMsaaState> g_msaa_map;

void barrier_color(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l,
                   VkPipelineStageFlags2 src_s, VkAccessFlags2 src_a, VkPipelineStageFlags2 dst_s,
                   VkAccessFlags2 dst_a) {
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

void destroy_state(TonemapMsaaState& st) {
  if (st.device) {
    if (st.pipeline) vkDestroyPipeline(st.device, st.pipeline, nullptr);
    if (st.pipe_layout) vkDestroyPipelineLayout(st.device, st.pipe_layout, nullptr);
    if (st.set_layout) vkDestroyDescriptorSetLayout(st.device, st.set_layout, nullptr);
    if (st.pool) vkDestroyDescriptorPool(st.device, st.pool, nullptr);
  }
  st = {};
}

bool create_pipeline(const TonemapMsaaParams& p, TonemapMsaaState& st) {
  const VkDescriptorSetLayoutBinding binds[2] = {
      {0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
  };
  VkDescriptorSetLayoutCreateInfo slci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  slci.bindingCount = 2u;
  slci.pBindings = binds;
  if (vkCreateDescriptorSetLayout(p.device, &slci, nullptr, &st.set_layout) != VK_SUCCESS) return false;

  VkPushConstantRange pcr{VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(ResolvePush)};
  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = 1u;
  plci.pSetLayouts = &st.set_layout;
  plci.pushConstantRangeCount = 1u;
  plci.pPushConstantRanges = &pcr;
  if (vkCreatePipelineLayout(p.device, &plci, nullptr, &st.pipe_layout) != VK_SUCCESS) return false;

  VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kResolveSlots * 2u};
  VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets = kResolveSlots;
  dpci.poolSizeCount = 1u;
  dpci.pPoolSizes = &ps;
  if (vkCreateDescriptorPool(p.device, &dpci, nullptr, &st.pool) != VK_SUCCESS) return false;

  std::array<VkDescriptorSetLayout, kResolveSlots> layouts{};
  layouts.fill(st.set_layout);
  VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  dsai.descriptorPool = st.pool;
  dsai.descriptorSetCount = kResolveSlots;
  dsai.pSetLayouts = layouts.data();
  if (vkAllocateDescriptorSets(p.device, &dsai, st.sets.data()) != VK_SUCCESS) return false;

  auto make_mod = [&](const uint32_t* code, size_t bytes, VkShaderModule& m) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    return vkCreateShaderModule(p.device, &ci, nullptr, &m) == VK_SUCCESS;
  };
  VkShaderModule vert = VK_NULL_HANDLE;
  VkShaderModule frag = VK_NULL_HANDLE;
  if (!make_mod(kPost_vert_spv, sizeof(kPost_vert_spv), vert) ||
      !make_mod(kMsaa_tonemap_resolve_frag_spv, sizeof(kMsaa_tonemap_resolve_frag_spv), frag)) {
    if (vert) vkDestroyShaderModule(p.device, vert, nullptr);
    if (frag) vkDestroyShaderModule(p.device, frag, nullptr);
    return false;
  }

  VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = vp.scissorCount = 1u;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL;
  rs.cullMode = VK_CULL_MODE_NONE;
  rs.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  VkPipelineColorBlendAttachmentState att{};
  att.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1u;
  cb.pAttachments = &att;
  const VkDynamicState dyn_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 2u;
  dyn.pDynamicStates = dyn_states;
  const VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u,
                                                      VK_SHADER_STAGE_VERTEX_BIT, vert, "main", nullptr},
                                                     {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u,
                                                      VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main", nullptr}};
  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1u;
  rend.pColorAttachmentFormats = &p.out_format;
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
  pci.layout = st.pipe_layout;
  const VkResult r = vkCreateGraphicsPipelines(p.device, p.pipe_cache, 1u, &pci, nullptr, &st.pipeline);
  vkDestroyShaderModule(p.device, vert, nullptr);
  vkDestroyShaderModule(p.device, frag, nullptr);
  return r == VK_SUCCESS;
}

}  // namespace

TonemapMsaaParams make_tonemap_msaa_params(const Renderer* owner, VkDevice dev, VkPipelineCache cache, VkSampler smp,
                                           VkFormat fmt, VkImage msaa_img, VkImageView msaa_v, VkImage dst_img,
                                           VkImageView dst_v, VkImageView lum_v, uint32_t w, uint32_t h,
                                           uint32_t samples, uint32_t slot, bool auto_exp, bool xb1_full_curves,
                                           const float hable[6], float white, float exposure, const float exp_keys[4],
                                           const float exp_ev[4]) {
  TonemapMsaaParams p{};
  p.device = dev;
  p.pipe_cache = cache;
  p.sampler = smp;
  p.out_format = fmt;
  p.msaa_image = msaa_img;
  p.msaa_view = msaa_v;
  p.dst_image = dst_img;
  p.dst_view = dst_v;
  p.lum_adapt_view = lum_v;
  p.width = w;
  p.height = h;
  p.sample_count = samples;
  p.frame_slot = slot;
  p.auto_exposure = auto_exp && (lum_v != VK_NULL_HANDLE);
  if (xb1_full_curves) {
    const Xb1ExposureProfile prof = xb1_exposure_profile(is_cockpit_camera_active(owner), false);
    for (int i = 0; i < 6; ++i) p.hable[i] = prof.hable[i];
    p.white = prof.white;
    p.exposure = p.auto_exposure ? prof.exposure : exposure;
    for (int i = 0; i < 4; ++i) {
      p.exp_keys[i] = prof.exp_keys[i];
      p.exp_ev[i] = prof.exp_ev[i];
    }
  } else {
    for (int i = 0; i < 6; ++i) p.hable[i] = hable[i];
    p.white = white;
    p.exposure = exposure;
    for (int i = 0; i < 4; ++i) {
      p.exp_keys[i] = exp_keys[i];
      p.exp_ev[i] = exp_ev[i];
    }
  }
  return p;
}

bool record_tonemap_msaa_resolve(const Renderer* owner, VkCommandBuffer cmd, const TonemapMsaaParams& p) {
  if (!owner || !cmd || !p.device || !p.sampler || !p.msaa_image || !p.msaa_view || !p.dst_view || !p.lum_adapt_view ||
      p.width == 0u || p.height == 0u) {
    std::fprintf(stderr, "tonemap_msaa: invalid resolve parameters (missing msaa/dst/lum_adapt view)\n");
    return false;
  }
  std::lock_guard<std::mutex> lk(g_msaa_mutex);
  TonemapMsaaState& st = g_msaa_map[owner];
  if (st.failed && st.device == p.device && st.format == p.out_format) return false;
  if (st.device != p.device || st.format != p.out_format || !st.pipeline) {
    destroy_state(st);
    st.device = p.device;
    st.format = p.out_format;
    if (!create_pipeline(p, st)) {
      destroy_state(st);
      st.device = p.device;
      st.format = p.out_format;
      st.failed = true;
      std::fprintf(stderr, "tonemap_msaa: failed to create resolve pipeline\n");
      return false;
    }
  }

  const uint32_t slot = p.frame_slot % kResolveSlots;
  if (st.bound_msaa[slot] != p.msaa_view || st.bound_lum[slot] != p.lum_adapt_view) {
    VkDescriptorImageInfo imgs[2] = {
        {p.sampler, p.msaa_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {p.sampler, p.lum_adapt_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
    };
    VkWriteDescriptorSet writes[2] = {
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.sets[slot], 0u, 0u, 1u,
         VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &imgs[0], nullptr, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.sets[slot], 1u, 0u, 1u,
         VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &imgs[1], nullptr, nullptr},
    };
    vkUpdateDescriptorSets(p.device, 2u, writes, 0u, nullptr);
    st.bound_msaa[slot] = p.msaa_view;
    st.bound_lum[slot] = p.lum_adapt_view;
  }

  barrier_color(cmd, p.msaa_image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

  VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  color.imageView = p.dst_view;
  color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo rend{VK_STRUCTURE_TYPE_RENDERING_INFO};
  rend.renderArea = {{0, 0}, {p.width, p.height}};
  rend.layerCount = 1u;
  rend.colorAttachmentCount = 1u;
  rend.pColorAttachments = &color;
  vkCmdBeginRendering(cmd, &rend);
  VkViewport vp{0.0f, 0.0f, float(p.width), float(p.height), 0.0f, 1.0f};
  VkRect2D sc{{0, 0}, {p.width, p.height}};
  vkCmdSetViewport(cmd, 0u, 1u, &vp);
  vkCmdSetScissor(cmd, 0u, 1u, &sc);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.pipeline);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.pipe_layout, 0u, 1u, &st.sets[slot], 0u, nullptr);

  auto fin = [](float v, float fb) { return std::isfinite(v) ? v : fb; };
  const uint32_t flags = (p.auto_exposure ? 1u : 0u) | (p.force_full_path ? 2u : 0u);
  const float exp_val = p.auto_exposure ? std::clamp(fin(p.exposure, 0.0f), -6.0f, 6.0f)
                                        : std::clamp(fin(p.exposure, 1.0f), 1e-4f, 64.0f);
  const ResolvePush pc{
      {fin(p.hable[0], 0.301f), fin(p.hable[1], 0.10f), fin(p.hable[2], 0.20f),
       std::clamp(fin(p.white, 11.0f), 0.5f, 64.0f)},
      {fin(p.hable[3], 0.20f), fin(p.hable[4], 0.001f), fin(p.hable[5], 0.30f), exp_val},
      {float(std::clamp(p.sample_count, 1u, 8u)), float(flags), 0.0f, 0.0f},
      {fin(p.exp_keys[0], 0.0f), fin(p.exp_keys[1], 18.0f), fin(p.exp_keys[2], 85.0f), fin(p.exp_keys[3], 160.0f)},
      {fin(p.exp_ev[0], 3.0f), fin(p.exp_ev[1], 1.9f), fin(p.exp_ev[2], 1.0f), fin(p.exp_ev[3], 0.6f)},
  };
  vkCmdPushConstants(cmd, st.pipe_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(pc), &pc);
  vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
  vkCmdEndRendering(cmd);
  return true;
}

void destroy_tonemap_msaa(const Renderer* owner) {
  {
    std::lock_guard<std::mutex> lk(g_msaa_mutex);
    if (auto it = g_msaa_map.find(owner); it != g_msaa_map.end()) {
      destroy_state(it->second);
      g_msaa_map.erase(it);
    }
  }
  destroy_xb1_bloom(owner);
  destroy_xb1_lut8(owner);
  destroy_xb1_sky(owner);
  destroy_xb1_ssr(owner);
  destroy_xb1_rain(owner);
}

}  // namespace carview::detail
