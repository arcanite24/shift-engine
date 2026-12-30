// FH2 Xbox One GPU Rain Particle Simulation + Quarter-Res Bilateral Upsample (blob_208/222/276/277).
#include "render/xb1_rain_vfx_pass.h"

#include "post_vert_spv.h"
#include "render/xb1_forward_plus.h"
#include "render/xb1_sky_pass.h"
#include "render/xb1_ssr_pass.h"
#include "xb1_rain_particles_comp_spv.h"
#include "xb1_rain_particles_frag_spv.h"
#include "xb1_rain_particles_vert_spv.h"
#include "xb1_rain_upsample_frag_spv.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace carview::detail {
namespace {

constexpr uint32_t kRainCount = 2048u;
constexpr uint32_t kRainSlots = 3u;
constexpr VkDeviceSize kRainDropBytes = 32u;  // 2 * vec4 per RainDropGpu

struct RainSimPc {
  float eye_time[4];
  float wind_rain[4];
  float flags_cnt[4];
};
static_assert(sizeof(RainSimPc) == 48u);

struct RainDrawPc {
  float view_proj[16];
  float eye_near[4];
  float light_revz[4];
  float light_col_r[4];
};
static_assert(sizeof(RainDrawPc) == 112u);

struct RainUpsamplePc {
  float params[4];
};
static_assert(sizeof(RainUpsamplePc) == 16u);

struct Xb1RainState {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  VkFormat out_fmt = VK_FORMAT_UNDEFINED;
  VkBuffer drop_buf = VK_NULL_HANDLE;
  VmaAllocation drop_alloc = nullptr;
  VkBuffer dummy_fp_buf = VK_NULL_HANDLE;
  VmaAllocation dummy_fp_alloc = nullptr;
  bool dummy_fp_cleared = false;
  VkImage q_img = VK_NULL_HANDLE;
  VmaAllocation q_alloc = nullptr;
  VkImageView q_view = VK_NULL_HANDLE;
  uint32_t q_w = 0u, q_h = 0u;
  VkDescriptorSetLayout sim_lay = VK_NULL_HANDLE, draw_lay = VK_NULL_HANDLE, up_lay = VK_NULL_HANDLE;
  VkPipelineLayout sim_play = VK_NULL_HANDLE, draw_play = VK_NULL_HANDLE, up_play = VK_NULL_HANDLE;
  VkPipeline sim_pipe = VK_NULL_HANDLE, draw_pipe = VK_NULL_HANDLE, up_pipe = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet sim_set = VK_NULL_HANDLE;
  VkDescriptorSet draw_sets[kRainSlots] = {};
  VkDescriptorSet up_sets[kRainSlots] = {};
  bool failed = false;
};

std::mutex g_rain_mutex;
std::unordered_map<const void*, Xb1RainState> g_rain_pipe_map;
std::unordered_map<const Renderer*, Xb1RainFrameState> g_rain_frame_map;

void barrier_img(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l, VkPipelineStageFlags2 ss,
                 VkAccessFlags2 sa, VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = ss, b.srcAccessMask = sa, b.dstStageMask = ds, b.dstAccessMask = da;
  b.oldLayout = old_l, b.newLayout = new_l;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1u, dep.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

void barrier_buf(VkCommandBuffer cmd, VkBuffer buf, VkPipelineStageFlags2 ss, VkAccessFlags2 sa,
                 VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
  VkBufferMemoryBarrier2 b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
  b.srcStageMask = ss, b.srcAccessMask = sa, b.dstStageMask = ds, b.dstAccessMask = da;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.buffer = buf, b.offset = 0u, b.size = VK_WHOLE_SIZE;
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.bufferMemoryBarrierCount = 1u, dep.pBufferMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

void destroy_quarter_rt(Xb1RainState& st) {
  if (st.q_view && st.device) vkDestroyImageView(st.device, st.q_view, nullptr);
  if (st.q_img && st.allocator) vmaDestroyImage(st.allocator, st.q_img, st.q_alloc);
  st.q_view = VK_NULL_HANDLE, st.q_img = VK_NULL_HANDLE, st.q_alloc = nullptr, st.q_w = st.q_h = 0u;
}

void destroy_rain_state(Xb1RainState& st) {
  destroy_quarter_rt(st);
  if (st.drop_buf && st.allocator) vmaDestroyBuffer(st.allocator, st.drop_buf, st.drop_alloc);
  if (st.dummy_fp_buf && st.allocator) vmaDestroyBuffer(st.allocator, st.dummy_fp_buf, st.dummy_fp_alloc);
  if (st.device) {
    if (st.sim_pipe) vkDestroyPipeline(st.device, st.sim_pipe, nullptr);
    if (st.draw_pipe) vkDestroyPipeline(st.device, st.draw_pipe, nullptr);
    if (st.up_pipe) vkDestroyPipeline(st.device, st.up_pipe, nullptr);
    if (st.sim_play) vkDestroyPipelineLayout(st.device, st.sim_play, nullptr);
    if (st.draw_play) vkDestroyPipelineLayout(st.device, st.draw_play, nullptr);
    if (st.up_play) vkDestroyPipelineLayout(st.device, st.up_play, nullptr);
    if (st.pool) vkDestroyDescriptorPool(st.device, st.pool, nullptr);
    if (st.sim_lay) vkDestroyDescriptorSetLayout(st.device, st.sim_lay, nullptr);
    if (st.draw_lay) vkDestroyDescriptorSetLayout(st.device, st.draw_lay, nullptr);
    if (st.up_lay) vkDestroyDescriptorSetLayout(st.device, st.up_lay, nullptr);
  }
  st = {};
}

bool make_mod(VkDevice dev, const uint32_t* code, size_t bytes, VkShaderModule& out) {
  VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  ci.codeSize = bytes, ci.pCode = code;
  return vkCreateShaderModule(dev, &ci, nullptr, &out) == VK_SUCCESS;
}

bool create_gfx_pipe(VkDevice dev, VkPipelineCache cache, VkPipelineLayout play, VkFormat fmt, const uint32_t* vs_code,
                     size_t vs_sz, const uint32_t* fs_code, size_t fs_sz, bool premul_alpha_preserve,
                     VkPipeline& out_pipe) {
  VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
  if (!make_mod(dev, vs_code, vs_sz, vs) || !make_mod(dev, fs_code, fs_sz, fs)) {
    if (vs) vkDestroyShaderModule(dev, vs, nullptr);
    if (fs) vkDestroyShaderModule(dev, fs, nullptr);
    return false;
  }
  const VkPipelineShaderStageCreateInfo stages[2] = {
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_VERTEX_BIT, vs, "main",
       nullptr},
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main",
       nullptr},
  };
  VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = vp.scissorCount = 1u;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineColorBlendAttachmentState att{
      VK_TRUE,
      VK_BLEND_FACTOR_ONE,
      VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
      VK_BLEND_OP_ADD,
      premul_alpha_preserve ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE,
      premul_alpha_preserve ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
      VK_BLEND_OP_ADD,
      VkColorComponentFlags(premul_alpha_preserve
                                ? (VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT)
                                : (VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                                   VK_COLOR_COMPONENT_A_BIT)),
  };
  VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1u, cb.pAttachments = &att;
  const VkDynamicState ds[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 2u, dyn.pDynamicStates = ds;
  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1u, rend.pColorAttachmentFormats = &fmt;
  VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rend};
  gp.stageCount = 2u, gp.pStages = stages, gp.pVertexInputState = &vi, gp.pInputAssemblyState = &ia;
  gp.pViewportState = &vp, gp.pRasterizationState = &rs, gp.pMultisampleState = &ms;
  gp.pColorBlendState = &cb, gp.pDynamicState = &dyn, gp.layout = play;
  const VkResult r = vkCreateGraphicsPipelines(dev, cache, 1u, &gp, nullptr, &out_pipe);
  vkDestroyShaderModule(dev, vs, nullptr);
  vkDestroyShaderModule(dev, fs, nullptr);
  return r == VK_SUCCESS;
}

bool create_rain_state(const Xb1RainPassParams& p, Xb1RainState& st) {
  st.device = p.device, st.allocator = p.allocator, st.out_fmt = p.out_format;
  VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bci.size = kRainCount * kRainDropBytes, bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
  VmaAllocationCreateInfo baci{};
  baci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateBuffer(p.allocator, &bci, &baci, &st.drop_buf, &st.drop_alloc, nullptr) != VK_SUCCESS) return false;
  VkBufferCreateInfo fpci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  fpci.size = sizeof(Xb1ForwardPlusGpu);
  fpci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  if (vmaCreateBuffer(p.allocator, &fpci, &baci, &st.dummy_fp_buf, &st.dummy_fp_alloc, nullptr) != VK_SUCCESS) {
    return false;
  }

  const VkDescriptorSetLayoutBinding sb{0u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_COMPUTE_BIT,
                                        nullptr};
  const VkDescriptorSetLayoutBinding db[3] = {
      {0u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
      {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {2u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
  };
  const VkDescriptorSetLayoutBinding ub[2] = {
      {0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
  };
  VkDescriptorSetLayoutCreateInfo dci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dci.bindingCount = 1u, dci.pBindings = &sb;
  if (vkCreateDescriptorSetLayout(p.device, &dci, nullptr, &st.sim_lay) != VK_SUCCESS) return false;
  dci.bindingCount = 3u, dci.pBindings = db;
  if (vkCreateDescriptorSetLayout(p.device, &dci, nullptr, &st.draw_lay) != VK_SUCCESS) return false;
  dci.bindingCount = 2u, dci.pBindings = ub;
  if (vkCreateDescriptorSetLayout(p.device, &dci, nullptr, &st.up_lay) != VK_SUCCESS) return false;

  auto mk_play = [&](VkDescriptorSetLayout lay, VkShaderStageFlags stg, uint32_t sz, VkPipelineLayout& out) {
    VkPushConstantRange pr{stg, 0u, sz};
    VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pi.setLayoutCount = 1u, pi.pSetLayouts = &lay, pi.pushConstantRangeCount = 1u, pi.pPushConstantRanges = &pr;
    return vkCreatePipelineLayout(p.device, &pi, nullptr, &out) == VK_SUCCESS;
  };
  if (!mk_play(st.sim_lay, VK_SHADER_STAGE_COMPUTE_BIT, sizeof(RainSimPc), st.sim_play) ||
      !mk_play(st.draw_lay, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(RainDrawPc),
               st.draw_play) ||
      !mk_play(st.up_lay, VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(RainUpsamplePc), st.up_play)) {
    return false;
  }

  VkShaderModule cs = VK_NULL_HANDLE;
  if (!make_mod(p.device, kXb1_rain_particles_comp_spv, sizeof(kXb1_rain_particles_comp_spv), cs)) return false;
  VkComputePipelineCreateInfo cci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
               nullptr,
               0u,
               VK_SHADER_STAGE_COMPUTE_BIT,
               cs,
               "main",
               nullptr};
  cci.layout = st.sim_play;
  const VkResult cr = vkCreateComputePipelines(p.device, p.pipe_cache, 1u, &cci, nullptr, &st.sim_pipe);
  vkDestroyShaderModule(p.device, cs, nullptr);
  if (cr != VK_SUCCESS) return false;

  if (!create_gfx_pipe(p.device, p.pipe_cache, st.draw_play, VK_FORMAT_R16G16B16A16_SFLOAT,
                       kXb1_rain_particles_vert_spv, sizeof(kXb1_rain_particles_vert_spv), kXb1_rain_particles_frag_spv,
                       sizeof(kXb1_rain_particles_frag_spv), false, st.draw_pipe) ||
      !create_gfx_pipe(p.device, p.pipe_cache, st.up_play, p.out_format, kPost_vert_spv, sizeof(kPost_vert_spv),
                       kXb1_rain_upsample_frag_spv, sizeof(kXb1_rain_upsample_frag_spv), true, st.up_pipe)) {
    return false;
  }

  const VkDescriptorPoolSize ps[2] = {
      {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u + kRainSlots * 2u},
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kRainSlots * 3u},
  };
  VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets = 1u + kRainSlots * 2u, dpci.poolSizeCount = 2u, dpci.pPoolSizes = ps;
  if (vkCreateDescriptorPool(p.device, &dpci, nullptr, &st.pool) != VK_SUCCESS) return false;

  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = st.pool, ai.descriptorSetCount = 1u, ai.pSetLayouts = &st.sim_lay;
  if (vkAllocateDescriptorSets(p.device, &ai, &st.sim_set) != VK_SUCCESS) return false;
  VkDescriptorSetLayout dlays[kRainSlots] = {st.draw_lay, st.draw_lay, st.draw_lay};
  VkDescriptorSetLayout ulays[kRainSlots] = {st.up_lay, st.up_lay, st.up_lay};
  ai.descriptorSetCount = kRainSlots, ai.pSetLayouts = dlays;
  if (vkAllocateDescriptorSets(p.device, &ai, st.draw_sets) != VK_SUCCESS) return false;
  ai.pSetLayouts = ulays;
  if (vkAllocateDescriptorSets(p.device, &ai, st.up_sets) != VK_SUCCESS) return false;

  VkDescriptorBufferInfo bi{st.drop_buf, 0u, kRainCount * kRainDropBytes};
  VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.sim_set, 0u,     0u, 1u,
                         VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,      nullptr, &bi,        nullptr};
  vkUpdateDescriptorSets(p.device, 1u, &w, 0u, nullptr);
  return true;
}

bool ensure_quarter_rt(Xb1RainState& st, uint32_t full_w, uint32_t full_h) {
  const uint32_t qw = std::max(full_w / 4u, 1u), qh = std::max(full_h / 4u, 1u);
  if (st.q_img && st.q_w == qw && st.q_h == qh) return true;
  if (st.q_img) vkDeviceWaitIdle(st.device);
  destroy_quarter_rt(st);
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D, ici.format = VK_FORMAT_R16G16B16A16_SFLOAT, ici.extent = {qw, qh, 1u};
  ici.mipLevels = 1u, ici.arrayLayers = 1u, ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(st.allocator, &ici, &aci, &st.q_img, &st.q_alloc, nullptr) != VK_SUCCESS) return false;
  VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  iv.image = st.q_img, iv.viewType = VK_IMAGE_VIEW_TYPE_2D, iv.format = VK_FORMAT_R16G16B16A16_SFLOAT;
  iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  if (vkCreateImageView(st.device, &iv, nullptr, &st.q_view) != VK_SUCCESS) return false;
  st.q_w = qw, st.q_h = qh;
  return true;
}

void bind_rain_descriptors(const void* owner, VkCommandBuffer cmd, const Xb1RainPassParams& p, Xb1RainState& st,
                           uint32_t slot) {
  VkBuffer fp_buf = st.dummy_fp_buf;
  VkDeviceSize fp_off = 0u, fp_rng = sizeof(Xb1ForwardPlusGpu);
  if (!Xb1ForwardPlus::descriptor_for_renderer(static_cast<const Renderer*>(owner), slot, fp_buf, fp_off, fp_rng) &&
      !st.dummy_fp_cleared) {
    vkCmdFillBuffer(cmd, st.dummy_fp_buf, 0u, sizeof(Xb1ForwardPlusGpu), 0u);
    barrier_buf(cmd, st.dummy_fp_buf, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    st.dummy_fp_cleared = true;
  }
  VkDescriptorBufferInfo bi{st.drop_buf, 0u, kRainCount * kRainDropBytes};
  VkDescriptorBufferInfo fp_bi{fp_buf, fp_off, fp_rng};
  VkDescriptorImageInfo dep_i{p.depth_sampler, p.depth_view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
  VkDescriptorImageInfo q_i{p.linear_sampler, st.q_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet w[5] = {
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.draw_sets[slot], 0u, 0u, 1u,
       VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bi, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.draw_sets[slot], 1u, 0u, 1u,
       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &dep_i, nullptr, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.draw_sets[slot], 2u, 0u, 1u,
       VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &fp_bi, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.up_sets[slot], 0u, 0u, 1u,
       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &q_i, nullptr, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.up_sets[slot], 1u, 0u, 1u,
       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &dep_i, nullptr, nullptr},
  };
  vkUpdateDescriptorSets(p.device, 5u, w, 0u, nullptr);
}

}  // namespace

void set_xb1_rain_state(const Renderer* r, const Xb1RainFrameState& st) {
  if (!r) return;
  std::lock_guard<std::mutex> lk(g_rain_mutex);
  g_rain_frame_map[r] = st;
}

bool record_xb1_rain_pass(const void* owner, VkCommandBuffer cmd, const Xb1RainPassParams& p) {
  if (!owner || !cmd || !p.device || !p.allocator || !p.linear_sampler || !p.depth_sampler || !p.dst_color_view ||
      !p.depth_view || p.width == 0u || p.height == 0u || !p.state.active || p.state.eff_rain <= 0.01f) {
    return false;
  }
  std::lock_guard<std::mutex> lk(g_rain_mutex);
  Xb1RainState& st = g_rain_pipe_map[owner];
  if (st.failed && st.device == p.device && st.out_fmt == p.out_format) return false;
  if (st.device != p.device || st.out_fmt != p.out_format || !st.sim_pipe) {
    destroy_rain_state(st);
    if (!create_rain_state(p, st)) {
      destroy_rain_state(st);
      st.device = p.device, st.out_fmt = p.out_format, st.failed = true;
      std::fprintf(stderr, "xb1_rain: pipeline initialization failed\n");
      return false;
    }
  }
  if (!ensure_quarter_rt(st, p.width, p.height)) return false;

  const uint32_t slot = p.frame_slot % kRainSlots;
  bind_rain_descriptors(owner, cmd, p, st, slot);

  // 1. GPU rain streak simulation CS (2048 particles).
  barrier_buf(cmd, st.drop_buf, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
  const float eff = std::clamp(p.state.eff_rain, 0.0f, 1.0f);
  const RainSimPc spc{
      {p.state.eye_pos[0], p.state.eye_pos[1], p.state.eye_pos[2], p.state.time_sec},
      {p.state.wind_xz[0], 11.5f + 5.5f * eff, p.state.wind_xz[1], eff},
      {float(kRainCount), p.state.cockpit_camera ? 1.0f : 0.0f, 0.45f + 0.30f * eff,
       std::clamp(p.state.emission_rate, eff, 1.0f)},
  };
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.sim_pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.sim_play, 0u, 1u, &st.sim_set, 0u, nullptr);
  vkCmdPushConstants(cmd, st.sim_play, VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(spc), &spc);
  vkCmdDispatch(cmd, (kRainCount + 63u) / 64u, 1u, 1u);
  barrier_buf(cmd, st.drop_buf, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
              VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);

  // 2. Quarter-res Forward+-lit depth-occluded rain streak rendering.
  barrier_img(cmd, st.q_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
              VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0u, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
              VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  VkRenderingAttachmentInfo qatt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  qatt.imageView = st.q_view, qatt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  qatt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, qatt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo qri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  qri.renderArea = {{0, 0}, {st.q_w, st.q_h}}, qri.layerCount = 1u, qri.colorAttachmentCount = 1u;
  qri.pColorAttachments = &qatt;
  RainDrawPc dpc{};
  std::memcpy(dpc.view_proj, p.state.view_proj, sizeof(dpc.view_proj));
  dpc.eye_near[0] = p.state.eye_pos[0], dpc.eye_near[1] = p.state.eye_pos[1], dpc.eye_near[2] = p.state.eye_pos[2];
  dpc.eye_near[3] = std::max(p.near_plane, 0.05f);
  const float rain_flags = float((p.reverse_z ? 1u : 0u) | (p.state.cockpit_camera ? 2u : 0u));
  dpc.light_revz[0] = p.state.sun_dir[0], dpc.light_revz[1] = p.state.sun_dir[1],
  dpc.light_revz[2] = p.state.sun_dir[2], dpc.light_revz[3] = rain_flags;
  dpc.light_col_r[0] = p.state.light_rgb[0], dpc.light_col_r[1] = p.state.light_rgb[1],
  dpc.light_col_r[2] = p.state.light_rgb[2], dpc.light_col_r[3] = eff;
  vkCmdBeginRendering(cmd, &qri);
  VkViewport qvp{0.0f, 0.0f, float(st.q_w), float(st.q_h), 0.0f, 1.0f};
  VkRect2D qsc{{0, 0}, {st.q_w, st.q_h}};
  vkCmdSetViewport(cmd, 0u, 1u, &qvp), vkCmdSetScissor(cmd, 0u, 1u, &qsc);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.draw_pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.draw_play, 0u, 1u, &st.draw_sets[slot], 0u, nullptr);
  vkCmdPushConstants(cmd, st.draw_play, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(dpc),
                     &dpc);
  vkCmdDraw(cmd, kRainCount * 6u, 1u, 0u, 0u);
  vkCmdEndRendering(cmd);

  // 3. Depth-aware bilateral upsample onto full-res hdr_.image (COLOR_ATTACHMENT_OPTIMAL).
  barrier_img(cmd, st.q_img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
              VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  if (p.dst_color_image) {
    barrier_img(cmd, p.dst_color_image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  }
  VkRenderingAttachmentInfo uatt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  uatt.imageView = p.dst_color_view, uatt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  uatt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, uatt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo uri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  uri.renderArea = {{0, 0}, {p.width, p.height}}, uri.layerCount = 1u, uri.colorAttachmentCount = 1u;
  uri.pColorAttachments = &uatt;
  const RainUpsamplePc upc{{1.0f / float(st.q_w), 1.0f / float(st.q_h), std::max(p.near_plane, 0.05f), rain_flags}};
  vkCmdBeginRendering(cmd, &uri);
  VkViewport fvp{0.0f, 0.0f, float(p.width), float(p.height), 0.0f, 1.0f};
  VkRect2D fsc{{0, 0}, {p.width, p.height}};
  vkCmdSetViewport(cmd, 0u, 1u, &fvp), vkCmdSetScissor(cmd, 0u, 1u, &fsc);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.up_pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.up_play, 0u, 1u, &st.up_sets[slot], 0u, nullptr);
  vkCmdPushConstants(cmd, st.up_play, VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(upc), &upc);
  vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
  vkCmdEndRendering(cmd);
  return true;
}

void finish_xb1_hdr_scene(const Renderer* r, VkCommandBuffer cmd, VkDevice dev, VmaAllocator alloc,
                          VkPipelineCache cache, VkSampler lin_smp, VkSampler dep_smp, VkFormat hdr_fmt,
                          VkImage hdr_img, VkImageView hdr_view, VkImageView depth_view, uint32_t w, uint32_t h,
                          uint32_t slot, bool reverse_z, float near_plane, bool depth_ready) {
  if (depth_ready && r && depth_view && hdr_view) {
    record_xb1_rainbow(r, cmd, dev, cache, dep_smp, hdr_fmt, hdr_img, hdr_view, depth_view, w, h, slot, reverse_z,
                       near_plane);
    Xb1RainFrameState st{};
    bool has_rain = false;
    {
      std::lock_guard<std::mutex> lk(g_rain_mutex);
      auto it = g_rain_frame_map.find(r);
      if (it != g_rain_frame_map.end() && it->second.active && it->second.eff_rain > 0.01f) {
        st = it->second;
        has_rain = true;
      }
    }
    if (has_rain) {
      Xb1RainPassParams rp{dev,        alloc, cache, lin_smp, dep_smp,   hdr_fmt,    hdr_img, hdr_view,
                           depth_view, w,     h,     slot,    reverse_z, near_plane, st};
      record_xb1_rain_pass(r, cmd, rp);
    }
  }
  if (hdr_img) {
    barrier_img(cmd, hdr_img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  }
  if (depth_ready && r && hdr_view && depth_view) {
    Xb1SsrCaptureParams cp{dev, alloc, cache, lin_smp, dep_smp, hdr_view, depth_view, w, h, slot};
    record_xb1_ssr_capture_prev(r, cmd, cp);
  }
}

void destroy_xb1_rain(const void* owner) {
  if (!owner) return;
  std::lock_guard<std::mutex> lk(g_rain_mutex);
  if (auto it = g_rain_pipe_map.find(owner); it != g_rain_pipe_map.end()) {
    destroy_rain_state(it->second);
    g_rain_pipe_map.erase(it);
  }
  g_rain_frame_map.erase(static_cast<const Renderer*>(owner));
}

}  // namespace carview::detail
