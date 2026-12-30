// Slice 5 Headless Vulkan 1.3 Live-SPIR-V GPU Probes (Clustered Forward+ Compute & Rain Mist Volumetrics):
// - xb1_cluster_cull.comp GPU compute probe verifying logarithmic cluster assignment & out-of-frustum NC
// - volumetric.frag Rain.MistOpacity coupling & non-double-occlusion verification
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "post_vert_spv.h"
#include "render/headlight_shadow_gpu.h"
#include "render/xb1_forward_plus.h"
#include "renderer.h"
#include "ui4_ff_test_vk.h"
#include "volumetric_frag_spv.h"

namespace slice5_vk {

float half_to_float(uint16_t h) {
  const uint32_t s = uint32_t(h & 0x8000u) << 16u;
  const uint32_t e = (h >> 10u) & 0x1Fu;
  const uint32_t m = h & 0x03FFu;
  uint32_t f = 0u;
  if (e == 0u) {
    if (m != 0u) {
      int sh = -1;
      uint32_t mm = m;
      do {
        ++sh;
        mm <<= 1u;
      } while ((mm & 0x0400u) == 0u);
      f = s | uint32_t(127 - 14 - sh) << 23u | ((mm & 0x03FFu) << 13u);
    } else {
      f = s;
    }
  } else if (e == 31u) {
    f = s | 0x7F800000u | (m << 13u);
  } else {
    f = s | ((e + 112u) << 23u) | (m << 13u);
  }
  float out = 0.0f;
  std::memcpy(&out, &f, sizeof(out));
  return out;
}

bool mk_buf(ui4_test::HeadlessVk& vk, VkDeviceSize sz, VkBufferUsageFlags u, VkBuffer& b, VmaAllocation& al, void*& m) {
  VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  ci.size = sz, ci.usage = u;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO;
  aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  VmaAllocationInfo inf{};
  if (vmaCreateBuffer(vk.alloc, &ci, &aci, &b, &al, &inf) != VK_SUCCESS || !inf.pMappedData) return false;
  m = inf.pMappedData;
  return true;
}

bool mk_img(ui4_test::HeadlessVk& vk, VkFormat fmt, uint32_t w, uint32_t h, uint32_t layers, VkImageCreateFlags flg,
            VkImageUsageFlags use, VkImageViewType vt, VkImageAspectFlags asp, VkImage& im, VmaAllocation& al,
            VkImageView& v) {
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.flags = flg, ici.imageType = VK_IMAGE_TYPE_2D, ici.format = fmt, ici.extent = {w, h, 1u};
  ici.mipLevels = 1u, ici.arrayLayers = layers, ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL, ici.usage = use;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(vk.alloc, &ici, &aci, &im, &al, nullptr) != VK_SUCCESS) return false;
  VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  iv.image = im, iv.viewType = vt, iv.format = fmt, iv.subresourceRange = {asp, 0u, 1u, 0u, layers};
  return vkCreateImageView(vk.dev, &iv, nullptr, &v) == VK_SUCCESS;
}

void img_barrier(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags asp, uint32_t layers, VkImageLayout old_l,
                 VkImageLayout new_l, VkPipelineStageFlags2 ss, VkAccessFlags2 sa, VkPipelineStageFlags2 ds,
                 VkAccessFlags2 da) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = ss, b.srcAccessMask = sa, b.dstStageMask = ds, b.dstAccessMask = da;
  b.oldLayout = old_l, b.newLayout = new_l;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img, b.subresourceRange = {asp, 0u, 1u, 0u, layers};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1u, dep.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

VkCommandBuffer begin_once(ui4_test::HeadlessVk& vk) {
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, vk.pool,
                                 VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1u};
  vkAllocateCommandBuffers(vk.dev, &ai, &cmd);
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                              VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
  vkBeginCommandBuffer(cmd, &bi);
  return cmd;
}

void submit_and_wait(ui4_test::HeadlessVk& vk, VkCommandBuffer cmd) {
  vkEndCommandBuffer(cmd);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u, si.pCommandBuffers = &cmd;
  vkQueueSubmit(vk.queue, 1u, &si, VK_NULL_HANDLE);
  vkQueueWaitIdle(vk.queue);
  vkFreeCommandBuffers(vk.dev, vk.pool, 1u, &cmd);
}

}  // namespace slice5_vk

namespace {

using slice5_vk::begin_once;
using slice5_vk::half_to_float;
using slice5_vk::img_barrier;
using slice5_vk::mk_buf;
using slice5_vk::mk_img;
using slice5_vk::submit_and_wait;

void chk(int& fails, bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++fails;
  }
}

void clear_depth_img(VkCommandBuffer cmd, VkImage im, VkImageView iv, uint32_t layers, float dv) {
  img_barrier(cmd, im, VK_IMAGE_ASPECT_DEPTH_BIT, layers, VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
              VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
              VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
  VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  da.imageView = iv, da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  da.clearValue.depthStencil = {dv, 0u};
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {1u, 1u}}, ri.layerCount = layers, ri.pDepthAttachment = &da;
  vkCmdBeginRendering(cmd, &ri);
  vkCmdEndRendering(cmd);
  img_barrier(cmd, im, VK_IMAGE_ASPECT_DEPTH_BIT, layers, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
              VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
              VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

bool cluster_has_light(const carview::Xb1ForwardPlusGpu& fp, uint32_t cx, uint32_t cy, uint32_t cz, uint32_t li) {
  const uint32_t packed = fp.cluster_grid[(cz * 8u + cy) * 16u + cx];
  const uint32_t off = packed >> 8u;
  const uint32_t cnt = packed & 0xFFu;
  for (uint32_t k = 0u; k < cnt && off + k < carview::Xb1ForwardPlusGpu::kMaxClusterIndices; ++k) {
    if (fp.cluster_indices[off + k] == li) return true;
  }
  return false;
}

void run_cluster_cull_probe(ui4_test::HeadlessVk& vk, int& fails) {
  VkBuffer fp_b = VK_NULL_HANDLE, cnt_b = VK_NULL_HANDLE;
  VmaAllocation fp_al = nullptr, cnt_al = nullptr;
  void *fp_m = nullptr, *cnt_m = nullptr;
  const bool ok_b =
      mk_buf(vk, sizeof(carview::Xb1ForwardPlusGpu),
             VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
             fp_b, fp_al, fp_m) &&
      mk_buf(vk, 16u, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, cnt_b, cnt_al, cnt_m);
  chk(fails, ok_b, "Slice 5 Cluster Cull: allocate host-visible SSBO + counter");
  if (!ok_b) return;

  auto* fp = static_cast<carview::Xb1ForwardPlusGpu*>(fp_m);
  std::memset(fp, 0, sizeof(*fp));
  const float z_near = 0.25f, z_far = 200.0f;
  const float log_scale = float(carview::Xb1ForwardPlusGpu::kGridZ) / std::log2(z_far / z_near);
  const float log_bias = -std::log2(z_near) * log_scale;
  fp->hdr.grid_dims[0] = 16u, fp->hdr.grid_dims[1] = 8u, fp->hdr.grid_dims[2] = 24u, fp->hdr.grid_dims[3] = 3u;
  fp->hdr.depth_params[0] = log_scale, fp->hdr.depth_params[1] = log_bias;
  fp->hdr.depth_params[2] = 1.0f / 1920.0f, fp->hdr.depth_params[3] = 1.0f / 1080.0f;
  fp->hdr.cam_fwd_near[2] = 1.0f, fp->hdr.cam_fwd_near[3] = z_near;

  fp->lights[0].pos_radius[2] = 10.0f, fp->lights[0].pos_radius[3] = 2.5f, fp->lights[0].dir_cos[3] = -2.0f;
  fp->lights[0].color_type[0] = 1.0f, fp->lights[0].color_type[1] = 0.9f, fp->lights[0].color_type[2] = 0.8f;

  fp->lights[1].pos_radius[0] = 500.0f, fp->lights[1].pos_radius[1] = 500.0f, fp->lights[1].pos_radius[2] = -50.0f;
  fp->lights[1].pos_radius[3] = 2.0f, fp->lights[1].dir_cos[3] = -2.0f;

  fp->lights[2].pos_radius[2] = 25.0f, fp->lights[2].pos_radius[3] = 15.0f;
  fp->lights[2].dir_cos[2] = 1.0f, fp->lights[2].dir_cos[3] = 0.85f;
  fp->lights[2].color_type[3] = 3.0f, fp->lights[2].spot_params[0] = 0.95f, fp->lights[2].spot_params[2] = -2.0f;

  const int owner_tag = 51;
  VkCommandBuffer cmd = begin_once(vk);
  carview::Xb1ClusterCullDispatch cd{};
  cd.device = vk.dev, cd.fplus_buf = fp_b, cd.fplus_size = sizeof(*fp), cd.counter_buf = cnt_b, cd.slot = 0u;
  cd.eye_tanx[3] = 1.0f, cd.right_tany[0] = 1.0f, cd.right_tany[3] = 0.5625f;
  cd.down_far[1] = -1.0f, cd.down_far[3] = z_far, cd.host_readback_barrier = true;
  const bool disp_ok = carview::Xb1ForwardPlus::dispatch_cull(&owner_tag, cmd, cd);
  VkMemoryBarrier2 hb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
  hb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, hb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
  hb.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT, hb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
  VkDependencyInfo hdep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  hdep.memoryBarrierCount = 1u, hdep.pMemoryBarriers = &hb;
  vkCmdPipelineBarrier2(cmd, &hdep);
  submit_and_wait(vk, cmd);
  chk(fails, disp_ok, "Slice 5 Cluster Cull: live xb1_cluster_cull.comp GPU dispatch succeeded");

  const uint32_t expected_z0 = uint32_t(std::clamp(int(std::floor(std::log2(10.0f) * log_scale + log_bias)), 0, 23));
  const uint32_t expected_z2 = uint32_t(std::clamp(int(std::floor(std::log2(32.0f) * log_scale + log_bias)), 0, 23));
  uint32_t c0 = 0u, c1 = 0u, c2 = 0u;
  for (uint32_t cz = 0u; cz < 24u; ++cz) {
    for (uint32_t cy = 0u; cy < 8u; ++cy) {
      for (uint32_t cx = 0u; cx < 16u; ++cx) {
        if (cluster_has_light(*fp, cx, cy, cz, 0u)) ++c0;
        if (cluster_has_light(*fp, cx, cy, cz, 1u)) ++c1;
        if (cluster_has_light(*fp, cx, cy, cz, 2u)) ++c2;
      }
    }
  }
  chk(fails, cluster_has_light(*fp, 8u, 4u, expected_z0, 0u),
      "Slice 5 Cluster Cull: center point light assigned to exact logarithmic slice");
  chk(fails, !cluster_has_light(*fp, 8u, 4u, 0u, 0u) && !cluster_has_light(*fp, 8u, 4u, 23u, 0u),
      "Slice 5 Cluster Cull: point light excluded from near(z0) and far(z23) slices");
  chk(fails, c1 == 0u, "Slice 5 Cluster Cull NC: out-of-frustum light appears in 0 clusters");
  chk(fails, cluster_has_light(*fp, 8u, 4u, expected_z2, 2u) && !cluster_has_light(*fp, 8u, 4u, 0u, 2u),
      "Slice 5 Cluster Cull: forward spotlight assigned to [25..40m] slice and excluded from slice 0");
  std::printf("[PASS][Slice 5 Cluster Cull GPU] z0=%u(cnt=%u) z2=%u(cnt=%u) out_of_frustum=%u\n", expected_z0, c0,
              expected_z2, c2, c1);

  carview::Xb1ForwardPlus::destroy_cull_owner(&owner_tag);
  vmaDestroyBuffer(vk.alloc, cnt_b, cnt_al);
  vmaDestroyBuffer(vk.alloc, fp_b, fp_al);
}

struct VolMistHarness {
  static constexpr uint32_t kW = 16u, kH = 16u;
  struct VolPc {
    float proj[4], vol[4];
  };
  VkSampler lin_smp = VK_NULL_HANDLE, cmp_smp = VK_NULL_HANDLE;
  VkImage col_im = VK_NULL_HANDLE, dep_im = VK_NULL_HANDLE, sh_im = VK_NULL_HANDLE, hl_im = VK_NULL_HANDLE;
  VmaAllocation col_al = nullptr, dep_al = nullptr, sh_al = nullptr, hl_al = nullptr;
  VkImageView col_v = VK_NULL_HANDLE, dep_v = VK_NULL_HANDLE, sh_v = VK_NULL_HANDLE, hl_v = VK_NULL_HANDLE;
  VkBuffer ubo_b = VK_NULL_HANDLE, rb_b = VK_NULL_HANDLE;
  VmaAllocation ubo_al = nullptr, rb_al = nullptr;
  void *ubo_m = nullptr, *rb_m = nullptr;
  VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
  VkPipelineLayout play = VK_NULL_HANDLE;
  VkPipeline pipe = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet dset = VK_NULL_HANDLE;

  bool init(ui4_test::HeadlessVk& vk) {
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(vk.dev, &sci, nullptr, &lin_smp) != VK_SUCCESS) return false;
    sci.compareEnable = VK_TRUE, sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    if (vkCreateSampler(vk.dev, &sci, nullptr, &cmp_smp) != VK_SUCCESS) return false;
    const bool ok = mk_img(vk, VK_FORMAT_R16G16B16A16_SFLOAT, kW, kH, 1u, 0u,
                           VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_VIEW_TYPE_2D,
                           VK_IMAGE_ASPECT_COLOR_BIT, col_im, col_al, col_v) &&
                    mk_img(vk, VK_FORMAT_D32_SFLOAT, 1u, 1u, 1u, 0u,
                           VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                           VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_DEPTH_BIT, dep_im, dep_al, dep_v) &&
                    mk_img(vk, VK_FORMAT_D32_SFLOAT, 1u, 1u, 3u, 0u,
                           VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                           VK_IMAGE_VIEW_TYPE_2D_ARRAY, VK_IMAGE_ASPECT_DEPTH_BIT, sh_im, sh_al, sh_v) &&
                    mk_img(vk, VK_FORMAT_D32_SFLOAT, 1u, 1u, 1u, 0u,
                           VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                           VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_DEPTH_BIT, hl_im, hl_al, hl_v) &&
                    mk_buf(vk, sizeof(carview::Renderer::VolumetricState), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ubo_b,
                           ubo_al, ubo_m) &&
                    mk_buf(vk, kW * kH * 8u, VK_BUFFER_USAGE_TRANSFER_DST_BIT, rb_b, rb_al, rb_m);
    if (!ok) return false;
    return init_pipeline_and_sets(vk);
  }

  bool init_pipeline_and_sets(ui4_test::HeadlessVk& vk) {
    const VkDescriptorSetLayoutBinding bs[5] = {
        {0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {3u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {4u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    VkDescriptorSetLayoutCreateInfo dci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0u, 5u, bs};
    if (vkCreateDescriptorSetLayout(vk.dev, &dci, nullptr, &dsl) != VK_SUCCESS) return false;
    VkPushConstantRange pr{VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(VolPc)};
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0u, 1u, &dsl, 1u, &pr};
    if (vkCreatePipelineLayout(vk.dev, &plci, nullptr, &play) != VK_SUCCESS) return false;

    VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo vci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0u, sizeof(kPost_vert_spv),
                                 kPost_vert_spv};
    VkShaderModuleCreateInfo fci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0u, sizeof(kVolumetric_frag_spv),
                                 kVolumetric_frag_spv};
    if (vkCreateShaderModule(vk.dev, &vci, nullptr, &vs) != VK_SUCCESS ||
        vkCreateShaderModule(vk.dev, &fci, nullptr, &fs) != VK_SUCCESS) {
      if (vs) vkDestroyShaderModule(vk.dev, vs, nullptr);
      return false;
    }
    const VkPipelineShaderStageCreateInfo stg[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_VERTEX_BIT, vs, "main",
         nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main",
         nullptr},
    };
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1u, vp.scissorCount = 1u;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState ba{};
    ba.colorWriteMask = 0xFu;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1u, cb.pAttachments = &ba;
    const VkDynamicState ds_a[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount = 2u, dyn.pDynamicStates = ds_a;
    const VkFormat fmt = VK_FORMAT_R16G16B16A16_SFLOAT;
    VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rend.colorAttachmentCount = 1u, rend.pColorAttachmentFormats = &fmt;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &rend, gp.stageCount = 2u, gp.pStages = stg, gp.pVertexInputState = &vi, gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp, gp.pRasterizationState = &rs, gp.pMultisampleState = &ms, gp.pColorBlendState = &cb;
    gp.pDynamicState = &dyn, gp.layout = play;
    const VkResult pr_res = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &pipe);
    vkDestroyShaderModule(vk.dev, vs, nullptr);
    vkDestroyShaderModule(vk.dev, fs, nullptr);
    if (pr_res != VK_SUCCESS) return false;

    const VkDescriptorPoolSize dps[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4u},
                                         {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u}};
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0u, 1u, 2u, dps};
    if (vkCreateDescriptorPool(vk.dev, &dpci, nullptr, &pool) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, pool, 1u, &dsl};
    if (vkAllocateDescriptorSets(vk.dev, &dsai, &dset) != VK_SUCCESS) return false;
    VkDescriptorImageInfo i0{lin_smp, dep_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo i1{cmp_smp, sh_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo i4{cmp_smp, hl_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorBufferInfo b3{ubo_b, 0u, sizeof(carview::Renderer::VolumetricState)};
    VkWriteDescriptorSet ws[5] = {
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dset, 0u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         &i0, nullptr, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dset, 1u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         &i1, nullptr, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dset, 2u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         &i0, nullptr, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dset, 3u, 0u, 1u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr,
         &b3, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dset, 4u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         &i4, nullptr, nullptr},
    };
    vkUpdateDescriptorSets(vk.dev, 5u, ws, 0u, nullptr);
    return true;
  }

  float run_case(ui4_test::HeadlessVk& vk, float mist_op, float hl_depth_clear) {
    VkCommandBuffer cmd = begin_once(vk);
    clear_depth_img(cmd, dep_im, dep_v, 1u, 1.0f);
    clear_depth_img(cmd, sh_im, sh_v, 3u, 1.0f);
    clear_depth_img(cmd, hl_im, hl_v, 1u, hl_depth_clear);
    img_barrier(cmd, col_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = col_v, ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {kW, kH}}, ri.layerCount = 1u, ri.colorAttachmentCount = 1u, ri.pColorAttachments = &ca;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vpr{0.0f, 0.0f, float(kW), float(kH), 0.0f, 1.0f};
    const VkRect2D scr{{0, 0}, {kW, kH}};
    vkCmdSetViewport(cmd, 0u, 1u, &vpr), vkCmdSetScissor(cmd, 0u, 1u, &scr);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, play, 0u, 1u, &dset, 0u, nullptr);
    const VolPc pc{{0.25f, 260.0f, 0.0f, mist_op}, {16.0f, 1.0f / float(kW), 0.0f, 1.0f / float(kH)}};
    vkCmdPushConstants(cmd, play, VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(pc), &pc);
    vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
    vkCmdEndRendering(cmd);
    img_barrier(cmd, col_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy cp{};
    cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, cp.imageExtent = {kW, kH, 1u};
    vkCmdCopyImageToBuffer(cmd, col_im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb_b, 1u, &cp);
    submit_and_wait(vk, cmd);
    const auto* h16 = static_cast<const uint16_t*>(rb_m);
    const size_t c_idx = (kH / 2u) * kW + (kW / 2u);
    return half_to_float(h16[c_idx * 4u]);
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    if (pipe) vkDestroyPipeline(vk.dev, pipe, nullptr);
    if (play) vkDestroyPipelineLayout(vk.dev, play, nullptr);
    if (pool) vkDestroyDescriptorPool(vk.dev, pool, nullptr);
    if (dsl) vkDestroyDescriptorSetLayout(vk.dev, dsl, nullptr);
    if (rb_b) vmaDestroyBuffer(vk.alloc, rb_b, rb_al);
    if (ubo_b) vmaDestroyBuffer(vk.alloc, ubo_b, ubo_al);
    auto di = [&](VkImage im, VmaAllocation al, VkImageView iv) {
      if (iv) vkDestroyImageView(vk.dev, iv, nullptr);
      if (im) vmaDestroyImage(vk.alloc, im, al);
    };
    di(hl_im, hl_al, hl_v), di(sh_im, sh_al, sh_v), di(dep_im, dep_al, dep_v), di(col_im, col_al, col_v);
    if (cmp_smp) vkDestroySampler(vk.dev, cmp_smp, nullptr);
    if (lin_smp) vkDestroySampler(vk.dev, lin_smp, nullptr);
  }
};

void run_volumetric_mist_probe(ui4_test::HeadlessVk& vk, int& fails) {
  VolMistHarness vh{};
  const bool ok = vh.init(vk);
  chk(fails, ok, "Slice 5 Volumetric Probe: allocate resources");
  if (!ok) {
    vh.destroy(vk);
    return;
  }
  auto* ubo = static_cast<carview::Renderer::VolumetricState*>(vh.ubo_m);
  std::memset(ubo, 0, sizeof(*ubo));
  ubo->inv_view_proj[0] = 10.0f, ubo->inv_view_proj[5] = -10.0f;
  ubo->inv_view_proj[10] = 20.0f, ubo->inv_view_proj[15] = 1.0f;
  ubo->sun_dir_vis[1] = 1.0f, ubo->fog_col_dens[3] = 0.004f;
  ubo->shadow_p[2] = 1.0f, ubo->shadow_p[3] = 1.0f, ubo->up_eyey[1] = 1.0f;
  ubo->beams[0].origin_range[3] = 60.0f;
  ubo->beams[0].dir_power[2] = 1.0f, ubo->beams[0].dir_power[3] = 2.0f;
  ubo->beams[0].color_cos[0] = 1.0f, ubo->beams[0].color_cos[1] = 0.95f;
  ubo->beams[0].color_cos[2] = 0.85f, ubo->beams[0].color_cos[3] = 0.72f;
  carview::HeadlightShadowGpu::build_spot_vp({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, 1.0f, 60.0f,
                                             2.2f, 0.36f, ubo->hl_shadow_vp[0]);
  ubo->hl_shadow_info[0] = 0.0f, ubo->hl_shadow_info[1] = -1.0f;
  ubo->hl_shadow_info[2] = -1.0f, ubo->hl_shadow_info[3] = -1.0f;

  const float vol_dry = vh.run_case(vk, 0.0f, 1.0f);
  const float vol_storm = vh.run_case(vk, 1.0f, 1.0f);
  const float vol_occ = vh.run_case(vk, 1.0f, 0.0f);
  chk(fails, vol_dry > 0.001f && vol_storm > vol_dry * 2.0f && vol_occ < vol_storm * 0.05f,
      "Slice 5 Volumetric: Rain.MistOpacity boosts scatter >=2x and shadow atlas occludes cone cleanly");
  std::printf("[PASS][Slice 5 Volumetric GPU] dry=%.4f storm=%.4f(ratio=%.2fx) occluded=%.4f\n", double(vol_dry),
              double(vol_storm), double(vol_storm / std::max(vol_dry, 1e-6f)), double(vol_occ));
  vh.destroy(vk);
}

}  // namespace

void test_slice5_cluster_and_volumetric_probes(ui4_test::HeadlessVk& vk, int& fail_count) {
  run_cluster_cull_probe(vk, fail_count);
  run_volumetric_mist_probe(vk, fail_count);
}
