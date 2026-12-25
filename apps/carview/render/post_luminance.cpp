#include "render/post_luminance.h"

#include <mutex>
#include <unordered_map>

#include "post_frag_spv.h"
#include "post_vert_spv.h"

namespace carview::detail {
namespace {

struct LumImage {
  VkImage image = VK_NULL_HANDLE;
  VmaAllocation alloc = nullptr;
  VkImageView view = VK_NULL_HANDLE;
};

struct PostLumState {
  VkDevice device = VK_NULL_HANDLE;
  VmaAllocator allocator = nullptr;
  LumImage stage1;
  LumImage lum64;
  VkPipeline pipe_rgb = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet set_to_64 = VK_NULL_HANDLE;
  VkDescriptorSet set_to_16 = VK_NULL_HANDLE;
  VkImageView bound_depth = VK_NULL_HANDLE;
  VkImageView bound_lut = VK_NULL_HANDLE;
  VkImageView bound_adapt1 = VK_NULL_HANDLE;
  VkBuffer bound_opt_buf = VK_NULL_HANDLE;
  bool failed = false;
};

std::mutex g_lum_mutex;
std::unordered_map<const Renderer*, PostLumState> g_lum_map;

void barrier_img(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l,
                 VkPipelineStageFlags2 src_s, VkAccessFlags2 src_a, VkPipelineStageFlags2 dst_s, VkAccessFlags2 dst_a) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = src_s;
  b.srcAccessMask = src_a;
  b.dstStageMask = dst_s;
  b.dstAccessMask = dst_a;
  b.oldLayout = old_l;
  b.newLayout = new_l;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1;
  dep.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

void destroy_lum_image(VkDevice dev, VmaAllocator alloc, LumImage& li) {
  if (li.view && dev) vkDestroyImageView(dev, li.view, nullptr);
  if (li.image && alloc) vmaDestroyImage(alloc, li.image, li.alloc);
  li = {};
}

bool create_lum_image(VkDevice dev, VmaAllocator alloc, uint32_t w, uint32_t h, LumImage& out) {
  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.imageType = VK_IMAGE_TYPE_2D;
  ii.format = VK_FORMAT_R16G16B16A16_SFLOAT;
  ii.extent = {w, h, 1};
  ii.mipLevels = 1;
  ii.arrayLayers = 1;
  ii.samples = VK_SAMPLE_COUNT_1_BIT;
  ii.tiling = VK_IMAGE_TILING_OPTIMAL;
  ii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  VmaAllocationCreateInfo ai{};
  ai.usage = VMA_MEMORY_USAGE_AUTO;
  if (vmaCreateImage(alloc, &ii, &ai, &out.image, &out.alloc, nullptr) != VK_SUCCESS) return false;
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = out.image;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = VK_FORMAT_R16G16B16A16_SFLOAT;
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (vkCreateImageView(dev, &vi, nullptr, &out.view) != VK_SUCCESS) {
    destroy_lum_image(dev, alloc, out);
    return false;
  }
  return true;
}

bool create_rgb_pipe(const PostLumParams& p, VkPipeline& out_pipe) {
  auto make_mod = [&](const uint32_t* code, size_t bytes, VkShaderModule& m) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    return vkCreateShaderModule(p.device, &ci, nullptr, &m) == VK_SUCCESS;
  };
  VkShaderModule vert = VK_NULL_HANDLE, frag = VK_NULL_HANDLE;
  if (!make_mod(kPost_vert_spv, sizeof(kPost_vert_spv), vert) ||
      !make_mod(kPost_frag_spv, sizeof(kPost_frag_spv), frag)) {
    if (vert) vkDestroyShaderModule(p.device, vert, nullptr);
    if (frag) vkDestroyShaderModule(p.device, frag, nullptr);
    return false;
  }
  VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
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
  att.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1;
  cb.pAttachments = &att;
  const VkDynamicState dyn_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 2;
  dyn.pDynamicStates = dyn_states;
  const VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                      VK_SHADER_STAGE_VERTEX_BIT, vert, "main", nullptr},
                                                     {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                      VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main", nullptr}};
  const VkFormat fmt = VK_FORMAT_R16G16B16A16_SFLOAT;
  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1;
  rend.pColorAttachmentFormats = &fmt;
  VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  pci.pNext = &rend;
  pci.stageCount = 2;
  pci.pStages = stages;
  pci.pVertexInputState = &vi;
  pci.pInputAssemblyState = &ia;
  pci.pViewportState = &vp;
  pci.pRasterizationState = &rs;
  pci.pMultisampleState = &ms;
  pci.pDepthStencilState = &ds;
  pci.pColorBlendState = &cb;
  pci.pDynamicState = &dyn;
  pci.layout = p.pipe_layout;
  const VkResult r = vkCreateGraphicsPipelines(p.device, p.pipe_cache, 1, &pci, nullptr, &out_pipe);
  vkDestroyShaderModule(p.device, vert, nullptr);
  vkDestroyShaderModule(p.device, frag, nullptr);
  return r == VK_SUCCESS;
}

void write_lum_set(const PostLumParams& p, VkDescriptorSet dst_set, VkImageView src_view) {
  VkDescriptorImageInfo imgs[12]{};
  VkDescriptorBufferInfo buf{p.opt_buf, 0, p.opt_stride};
  VkWriteDescriptorSet writes[13]{};
  const VkImageView views[4] = {src_view, src_view, p.lut_view, p.adapt1_view};
  for (uint32_t b = 0; b < 4u; ++b) {
    imgs[b] = {p.sampler, views[b], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    writes[b] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr,  dst_set, b,      0, 1,
                 VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &imgs[b], nullptr, nullptr};
  }
  imgs[4] = {p.depth_sampler, p.depth_view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
  writes[4] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr,  dst_set, 4,      0, 1,
               VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &imgs[4], nullptr, nullptr};
  writes[5] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, dst_set, 5,      0, 1,
               VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, nullptr, &buf,    nullptr};
  for (uint32_t e = 0; e < 7u; ++e) {
    imgs[5 + e] = {p.sampler, p.fallback_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    writes[6 + e] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr,      dst_set, 6u + e, 0, 1,
                     VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &imgs[5 + e], nullptr, nullptr};
  }
  vkUpdateDescriptorSets(p.device, 13, writes, 0, nullptr);
}

void destroy_state(PostLumState& st) {
  if (st.device) {
    if (st.pipe_rgb) vkDestroyPipeline(st.device, st.pipe_rgb, nullptr);
    if (st.pool) vkDestroyDescriptorPool(st.device, st.pool, nullptr);
    destroy_lum_image(st.device, st.allocator, st.stage1);
    destroy_lum_image(st.device, st.allocator, st.lum64);
  }
  st = {};
}

bool ensure_state(PostLumState& st, const PostLumParams& p, uint32_t w1, uint32_t h1) {
  if (st.failed) return false;
  if (st.device && st.device != p.device) destroy_state(st);
  if (!st.pipe_rgb) {
    st.device = p.device;
    st.allocator = p.allocator;
    if (!create_lum_image(p.device, p.allocator, w1, h1, st.stage1) ||
        !create_lum_image(p.device, p.allocator, 64u, 32u, st.lum64) || !create_rgb_pipe(p, st.pipe_rgb)) {
      destroy_state(st);
      st.failed = true;
      return false;
    }
    const VkDescriptorPoolSize sizes[2] = {
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 32},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 4},
    };
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = 2;
    pi.poolSizeCount = 2;
    pi.pPoolSizes = sizes;
    if (vkCreateDescriptorPool(p.device, &pi, nullptr, &st.pool) != VK_SUCCESS) {
      destroy_state(st);
      st.failed = true;
      return false;
    }
    const VkDescriptorSetLayout layouts[2] = {p.set_layout, p.set_layout};
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = st.pool;
    ai.descriptorSetCount = 2;
    ai.pSetLayouts = layouts;
    VkDescriptorSet sets[2]{};
    if (vkAllocateDescriptorSets(p.device, &ai, sets) != VK_SUCCESS) {
      destroy_state(st);
      st.failed = true;
      return false;
    }
    st.set_to_64 = sets[0];
    st.set_to_16 = sets[1];
  }
  if (st.bound_depth != p.depth_view || st.bound_lut != p.lut_view || st.bound_adapt1 != p.adapt1_view ||
      st.bound_opt_buf != p.opt_buf) {
    write_lum_set(p, st.set_to_64, st.stage1.view);
    write_lum_set(p, st.set_to_16, st.lum64.view);
    st.bound_depth = p.depth_view;
    st.bound_lut = p.lut_view;
    st.bound_adapt1 = p.adapt1_view;
    st.bound_opt_buf = p.opt_buf;
  }
  return true;
}

void draw_pass(VkCommandBuffer cmd, const PostLumParams& p, VkImageView target, uint32_t w, uint32_t h, VkPipeline pipe,
               VkDescriptorSet set, float push32[32], float mode, float dx, float dy) {
  VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  color.imageView = target;
  color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo rend{VK_STRUCTURE_TYPE_RENDERING_INFO};
  rend.renderArea = {{0, 0}, {w, h}};
  rend.layerCount = 1;
  rend.colorAttachmentCount = 1;
  rend.pColorAttachments = &color;
  vkCmdBeginRendering(cmd, &rend);
  VkViewport vp{0, 0, float(w), float(h), 0.0f, 1.0f};
  VkRect2D sc{{0, 0}, {w, h}};
  vkCmdSetViewport(cmd, 0, 1, &vp);
  vkCmdSetScissor(cmd, 0, 1, &sc);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p.pipe_layout, 0, 1, &set, 1, &p.opt_dyn_off);
  push32[0] = mode;
  push32[1] = dx;
  push32[2] = dy;
  push32[3] = 0.0f;
  vkCmdPushConstants(cmd, p.pipe_layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 128, push32);
  vkCmdDraw(cmd, 3, 1, 0, 0);
  vkCmdEndRendering(cmd);
}

}  // namespace

bool record_full_coverage_lum16(const Renderer* owner, VkCommandBuffer cmd, const PostLumParams& p, float push32[32]) {
  if (!owner || !p.device || !p.allocator || !p.set_layout || !p.pipe_layout || !p.lum16_pipe || !p.hdr_set ||
      !p.lum16_image || !p.lum16_view) {
    return false;
  }
#ifdef __ANDROID__
  constexpr uint32_t kW1 = 128u, kH1 = 64u;
#else
  constexpr uint32_t kW1 = 480u, kH1 = 270u;
#endif
  std::lock_guard<std::mutex> lock(g_lum_mutex);
  PostLumState& st = g_lum_map[owner];
  if (!ensure_state(st, p, kW1, kH1)) return false;

  const auto color_s = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  const auto color_a = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
  const auto read_s = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  const auto read_a = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;

  barrier_img(cmd, st.stage1.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, read_s,
              VK_ACCESS_2_NONE, color_s, color_a);
  draw_pass(cmd, p, st.stage1.view, kW1, kH1, st.pipe_rgb, p.hdr_set, push32, 5.0f, 0.25f / float(kW1),
            0.25f / float(kH1));
  barrier_img(cmd, st.stage1.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              color_s, color_a, read_s, read_a);

  barrier_img(cmd, st.lum64.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, read_s,
              VK_ACCESS_2_NONE, color_s, color_a);
  draw_pass(cmd, p, st.lum64.view, 64u, 32u, st.pipe_rgb, st.set_to_64, push32, 6.0f, 0.25f / 64.0f, 0.25f / 32.0f);
  barrier_img(cmd, st.lum64.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              color_s, color_a, read_s, read_a);

  barrier_img(cmd, p.lum16_image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, read_s,
              VK_ACCESS_2_NONE, color_s, color_a);
  draw_pass(cmd, p, p.lum16_view, 16u, 16u, p.lum16_pipe, st.set_to_16, push32, 3.0f, 0.25f / 16.0f, 0.50f / 16.0f);
  barrier_img(cmd, p.lum16_image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              color_s, color_a, read_s, read_a);
  return true;
}

void destroy_post_luminance(const Renderer* owner) {
  std::lock_guard<std::mutex> lock(g_lum_mutex);
  auto it = g_lum_map.find(owner);
  if (it == g_lum_map.end()) return;
  destroy_state(it->second);
  g_lum_map.erase(it);
}

}  // namespace carview::detail
