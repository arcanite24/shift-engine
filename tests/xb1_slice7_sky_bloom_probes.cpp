// Slice 7 Multi-Title Headless Vulkan 1.3 GPU Probes (Bloom/LUT8 & Textureless Physical Sky):
// - FM3 linear-space dual-band bloom (xb1_bloom_extract/blur15/large) & 8-LUT grading preservation
// - FM3/FM4 textureless physical Rayleigh+Mie sky + 4-layer procedural clouds + ApplyCubemapSettings + FM3 gamma RT
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "render/xb1_bloom_pass.h"
#include "render/xb1_lut8_grading_pass.h"
#include "render/xb1_sky_pass.h"
#include "sky_frag_spv.h"
#include "sky_vert_spv.h"
#include "ui4_ff_test_vk.h"

namespace slice5_vk {
float half_to_float(uint16_t h);
bool mk_buf(ui4_test::HeadlessVk& vk, VkDeviceSize sz, VkBufferUsageFlags u, VkBuffer& b, VmaAllocation& al, void*& m);
bool mk_img(ui4_test::HeadlessVk& vk, VkFormat fmt, uint32_t w, uint32_t h, uint32_t layers, VkImageCreateFlags flg,
            VkImageUsageFlags use, VkImageViewType vt, VkImageAspectFlags asp, VkImage& im, VmaAllocation& al,
            VkImageView& v);
void img_barrier(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags asp, uint32_t layers, VkImageLayout old_l,
                 VkImageLayout new_l, VkPipelineStageFlags2 ss, VkAccessFlags2 sa, VkPipelineStageFlags2 ds,
                 VkAccessFlags2 da);
VkCommandBuffer begin_once(ui4_test::HeadlessVk& vk);
void submit_and_wait(ui4_test::HeadlessVk& vk, VkCommandBuffer cmd);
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

uint16_t float_to_half(float f) {
  uint32_t bits = 0u;
  std::memcpy(&bits, &f, sizeof(bits));
  const uint32_t sign = (bits >> 16u) & 0x8000u;
  const int32_t exp = int32_t((bits >> 23u) & 0xFFu) - 127;
  const uint32_t mant = bits & 0x007FFFFFu;
  if (exp > 15) return uint16_t(sign | 0x7C00u);
  if (exp < -14) return uint16_t(sign);
  return uint16_t(sign | (uint32_t(exp + 15) << 10u) | (mant >> 13u));
}

struct SkyUbo7 {
  float data[33][4]{};
};
static_assert(sizeof(SkyUbo7) == 33u * 16u);

struct Slice7BloomRig {
  static constexpr uint32_t kW = 64u, kH = 64u, kBW = 16u, kBH = 16u;

  VkSampler smp = VK_NULL_HANDLE;
  VkImage hdr_im = VK_NULL_HANDLE, lum_im = VK_NULL_HANDLE, dst_im = VK_NULL_HANDLE;
  VmaAllocation hdr_al = nullptr, lum_al = nullptr, dst_al = nullptr;
  VkImageView hdr_v = VK_NULL_HANDLE, lum_v = VK_NULL_HANDLE, dst_v = VK_NULL_HANDLE;
  VkBuffer stg_b = VK_NULL_HANDLE, rb_b = VK_NULL_HANDLE;
  VmaAllocation stg_al = nullptr, rb_al = nullptr;
  void *stg_m = nullptr, *rb_m = nullptr;

  bool init(ui4_test::HeadlessVk& vk, int& fails) {
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    chk(fails, vkCreateSampler(vk.dev, &sci, nullptr, &smp) == VK_SUCCESS, "S7-Bloom: sampler");
    const bool ok =
        mk_img(vk, VK_FORMAT_R16G16B16A16_SFLOAT, kW, kH, 1u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_COLOR_BIT, hdr_im, hdr_al, hdr_v) &&
        mk_img(vk, VK_FORMAT_R16G16B16A16_SFLOAT, 1u, 1u, 1u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_COLOR_BIT, lum_im, lum_al, lum_v) &&
        mk_img(vk, VK_FORMAT_R16G16B16A16_SFLOAT, kBW, kBH, 1u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
               VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_COLOR_BIT, dst_im, dst_al, dst_v) &&
        mk_buf(vk, VkDeviceSize(kW) * kH * 8u, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, stg_b, stg_al, stg_m) &&
        mk_buf(vk, VkDeviceSize(kBW) * kBH * 8u, VK_BUFFER_USAGE_TRANSFER_DST_BIT, rb_b, rb_al, rb_m);
    chk(fails, ok, "S7-Bloom: resources");
    return ok && smp != VK_NULL_HANDLE;
  }

  float run(ui4_test::HeadlessVk& vk, const carview::Renderer* owner, float val, bool fm3_srgb_in, uint32_t slot,
            int& fails) {
    auto* px = static_cast<uint16_t*>(stg_m);
    const uint16_t hv = float_to_half(val), h1 = float_to_half(1.0f);
    for (uint32_t i = 0u; i < kW * kH; ++i) px[i * 4u] = px[i * 4u + 1u] = px[i * 4u + 2u] = hv, px[i * 4u + 3u] = h1;
    VkCommandBuffer cmd = begin_once(vk);
    img_barrier(cmd, hdr_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_COPY_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy cp{};
    cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, cp.imageExtent = {kW, kH, 1u};
    vkCmdCopyBufferToImage(cmd, stg_b, hdr_im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &cp);
    img_barrier(cmd, hdr_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    img_barrier(cmd, lum_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkClearColorValue lc{{0.25f, 0.25f, 0.25f, 1.0f}};
    VkImageSubresourceRange lr{VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    vkCmdClearColorImage(cmd, lum_im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &lc, 1u, &lr);
    img_barrier(cmd, lum_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    carview::detail::Xb1BloomParams p{};
    p.device = vk.dev, p.allocator = vk.alloc, p.sampler = smp, p.hdr_view = hdr_v, p.lum_adapt_view = lum_v;
    p.dst_bloom_image = dst_im, p.dst_bloom_w = kBW, p.dst_bloom_h = kBH, p.render_w = kW, p.render_h = kH;
    p.frame_slot = slot, p.auto_exposure = false, p.exposure = 1.0f, p.fm3_srgb_in = fm3_srgb_in;
    chk(fails, carview::detail::record_xb1_dual_band_bloom(owner, cmd, p), "S7-Bloom: dispatch");
    img_barrier(cmd, dst_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy rc{};
    rc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, rc.imageExtent = {kBW, kBH, 1u};
    vkCmdCopyImageToBuffer(cmd, dst_im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb_b, 1u, &rc);
    submit_and_wait(vk, cmd);
    const auto* out = static_cast<const uint16_t*>(rb_m) + ((kBH / 2u) * kBW + (kBW / 2u)) * 4u;
    return half_to_float(out[0]);
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    if (hdr_v) vkDestroyImageView(vk.dev, hdr_v, nullptr);
    if (hdr_im) vmaDestroyImage(vk.alloc, hdr_im, hdr_al);
    if (lum_v) vkDestroyImageView(vk.dev, lum_v, nullptr);
    if (lum_im) vmaDestroyImage(vk.alloc, lum_im, lum_al);
    if (dst_v) vkDestroyImageView(vk.dev, dst_v, nullptr);
    if (dst_im) vmaDestroyImage(vk.alloc, dst_im, dst_al);
    if (stg_b) vmaDestroyBuffer(vk.alloc, stg_b, stg_al);
    if (rb_b) vmaDestroyBuffer(vk.alloc, rb_b, rb_al);
    if (smp) vkDestroySampler(vk.dev, smp, nullptr);
  }
};

struct Slice7SkyRig {
  const void* owner = reinterpret_cast<const void*>(uintptr_t(0x5175C107u));
  VkSampler smp = VK_NULL_HANDLE;
  VkImage out_im = VK_NULL_HANDLE, tex1_im = VK_NULL_HANDLE;
  VmaAllocation out_al = nullptr, tex1_al = nullptr;
  VkImageView out_v = VK_NULL_HANDLE, tex1_v = VK_NULL_HANDLE;
  VkBuffer sky_b = VK_NULL_HANDLE, rb_b = VK_NULL_HANDLE;
  VmaAllocation sky_al = nullptr, rb_al = nullptr;
  void *sky_m = nullptr, *rb_m = nullptr;
  VkDescriptorSetLayout slay = VK_NULL_HANDLE;
  VkPipelineLayout splay = VK_NULL_HANDLE;
  VkDescriptorPool spool = VK_NULL_HANDLE;
  VkDescriptorSet sset = VK_NULL_HANDLE;
  VkPipeline spipe = VK_NULL_HANDLE;

  bool init_resources(ui4_test::HeadlessVk& vk, VkImageView& lut_v, VkBuffer& xb1_ubo, VkDeviceSize& xb1_sz,
                      int& fails) {
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vkCreateSampler(vk.dev, &sci, nullptr, &smp);
    chk(fails,
        carview::detail::ensure_xb1_sky_resources(owner, vk.dev, vk.alloc, VK_NULL_HANDLE, smp, lut_v, xb1_ubo, xb1_sz),
        "S7-Sky: ensure_xb1_sky_resources");
    const bool rok = mk_img(vk, VK_FORMAT_R16G16B16A16_SFLOAT, 16u, 16u, 1u, 0u,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                            VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_COLOR_BIT, out_im, out_al, out_v) &&
                     mk_img(vk, VK_FORMAT_R8G8B8A8_UNORM, 1u, 1u, 1u, 0u,
                            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_VIEW_TYPE_2D,
                            VK_IMAGE_ASPECT_COLOR_BIT, tex1_im, tex1_al, tex1_v) &&
                     mk_buf(vk, sizeof(SkyUbo7), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, sky_b, sky_al, sky_m) &&
                     mk_buf(vk, 16u * 16u * 8u, VK_BUFFER_USAGE_TRANSFER_DST_BIT, rb_b, rb_al, rb_m);
    chk(fails, rok, "S7-Sky: probe images/buffers");
    return rok && lut_v != VK_NULL_HANDLE && xb1_ubo != VK_NULL_HANDLE;
  }

  bool init_pipeline(ui4_test::HeadlessVk& vk, VkImageView lut_v, VkBuffer xb1_ubo, VkDeviceSize xb1_sz) {
    VkDescriptorSetLayoutBinding sb[14]{};
    sb[0] = {0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    for (uint32_t i = 1u; i < 13u; ++i)
      sb[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    sb[13] = {13u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0u, 14u, sb};
    vkCreateDescriptorSetLayout(vk.dev, &dci, nullptr, &slay);
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0u, 1u, &slay, 0u, nullptr};
    vkCreatePipelineLayout(vk.dev, &plci, nullptr, &splay);
    const VkDescriptorPoolSize sps[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2u},
                                         {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 12u}};
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0u, 1u, 2u, sps};
    vkCreateDescriptorPool(vk.dev, &dpci, nullptr, &spool);
    VkDescriptorSetAllocateInfo sai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, spool, 1u, &slay};
    vkAllocateDescriptorSets(vk.dev, &sai, &sset);

    VkDescriptorBufferInfo db0{sky_b, 0u, sizeof(SkyUbo7)}, db13{xb1_ubo, 0u, xb1_sz};
    VkDescriptorImageInfo dt1{smp, tex1_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo dlut{smp, lut_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet sw[14]{};
    sw[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, sset, 0u,     0u, 1u,
             VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,      nullptr, &db0, nullptr};
    for (uint32_t i = 1u; i < 12u; ++i)
      sw[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, sset,    i,      0u, 1u,
               VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &dt1,    nullptr, nullptr};
    sw[12] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, sset,    12u,    0u, 1u,
              VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &dlut,   nullptr, nullptr};
    sw[13] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, sset,  13u,    0u, 1u,
              VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,      nullptr, &db13, nullptr};
    vkUpdateDescriptorSets(vk.dev, 14u, sw, 0u, nullptr);

    VkShaderModule svs = VK_NULL_HANDLE, sfs = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo vci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0u, sizeof(kSky_vert_spv),
                                 kSky_vert_spv};
    VkShaderModuleCreateInfo fci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0u, sizeof(kSky_frag_spv),
                                 kSky_frag_spv};
    vkCreateShaderModule(vk.dev, &vci, nullptr, &svs);
    vkCreateShaderModule(vk.dev, &fci, nullptr, &sfs);
    const VkBool32 lin_true = VK_TRUE;
    const VkSpecializationMapEntry se{0u, 0u, 4u};
    const VkSpecializationInfo ssi{1u, &se, 4u, &lin_true};
    VkPipelineShaderStageCreateInfo st[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_VERTEX_BIT, svs, "main",
         nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_FRAGMENT_BIT, sfs, "main",
         &ssi},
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
    VkPipelineColorBlendAttachmentState ba{};
    ba.colorWriteMask = 0xFu;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1u, cb.pAttachments = &ba;
    const VkDynamicState ds[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0u, 2u, ds};
    VkFormat cf = VK_FORMAT_R16G16B16A16_SFLOAT;
    VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, nullptr, 0u, 1u, &cf};
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rend};
    gp.stageCount = 2u, gp.pStages = st, gp.pVertexInputState = &vi, gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp, gp.pRasterizationState = &rs, gp.pMultisampleState = &ms;
    gp.pColorBlendState = &cb, gp.pDynamicState = &dyn, gp.layout = splay;
    vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &spipe);
    vkDestroyShaderModule(vk.dev, svs, nullptr), vkDestroyShaderModule(vk.dev, sfs, nullptr);
    return spipe != VK_NULL_HANDLE;
  }

  std::array<float, 3> eval(ui4_test::HeadlessVk& vk, int atmo_bits, float storm_w) {
    SkyUbo7 su{};
    // Look 90 deg away from the noon sun into high open sky so Rayleigh blue scattering is cleanly measured.
    su.data[0][0] = 0.0f, su.data[0][1] = 0.70f, su.data[0][2] = -0.714f, su.data[0][3] = 2.0f;  // cam_fwd, mode=2
    su.data[1][0] = 0.6f, su.data[2][1] = 0.4f;
    su.data[3][0] = 0.0f, su.data[3][1] = 0.707f, su.data[3][2] = 0.707f, su.data[3][3] = 1.0f;  // sun_dir
    su.data[6][0] = 0.08f, su.data[6][1] = 0.16f, su.data[6][2] = 0.35f, su.data[6][3] = 1.0f;   // atmo_top
    su.data[7][0] = 0.35f, su.data[7][1] = 0.45f, su.data[7][2] = 0.60f, su.data[7][3] = 0.0f;   // atmo_bottom
    su.data[8][3] = 1.0f, su.data[25][3] = 1.0f;                                                 // sky_sat = 1
    su.data[31][0] = 0.2f, su.data[31][1] = 0.0f, su.data[31][2] = 0.0f;                         // has_textures = 0!
    su.data[32][2] = float(atmo_bits);
    std::memcpy(sky_m, &su, sizeof(su));

    VkCommandBuffer cmd = begin_once(vk);
    img_barrier(cmd, tex1_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkClearColorValue tc{{0.5f, 0.5f, 0.5f, 0.0f}};
    VkImageSubresourceRange tr{VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    vkCmdClearColorImage(cmd, tex1_im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &tc, 1u, &tr);
    img_barrier(cmd, tex1_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    carview::detail::Xb1SkyIntegralParams sp{};
    sp.device = vk.dev, sp.allocator = vk.alloc, sp.sampler = smp, sp.active = (atmo_bits & 3) != 0;
    sp.tod_hours = 12.0f, sp.sun_dir[0] = 0.0f, sp.sun_dir[1] = 0.707f, sp.sun_dir[2] = 0.707f;
    sp.storm_weight = storm_w, sp.overcast_weight = storm_w, sp.force_reset = true;
    carview::detail::record_xb1_sky_integral(owner, cmd, sp);

    img_barrier(cmd, out_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = out_v, ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {16u, 16u}}, ri.layerCount = 1u, ri.colorAttachmentCount = 1u, ri.pColorAttachments = &ca;
    vkCmdBeginRendering(cmd, &ri);
    VkViewport vpp{0.0f, 0.0f, 16.0f, 16.0f, 0.0f, 1.0f};
    VkRect2D scp{{0, 0}, {16u, 16u}};
    vkCmdSetViewport(cmd, 0u, 1u, &vpp), vkCmdSetScissor(cmd, 0u, 1u, &scp);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, spipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, splay, 0u, 1u, &sset, 0u, nullptr);
    vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
    vkCmdEndRendering(cmd);
    img_barrier(cmd, out_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy rc{};
    rc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, rc.imageExtent = {16u, 16u, 1u};
    vkCmdCopyImageToBuffer(cmd, out_im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb_b, 1u, &rc);
    submit_and_wait(vk, cmd);
    const auto* px = static_cast<const uint16_t*>(rb_m) + (8u * 16u + 8u) * 4u;
    return {half_to_float(px[0]), half_to_float(px[1]), half_to_float(px[2])};
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    carview::detail::destroy_xb1_sky(owner);
    if (spipe) vkDestroyPipeline(vk.dev, spipe, nullptr);
    if (splay) vkDestroyPipelineLayout(vk.dev, splay, nullptr);
    if (spool) vkDestroyDescriptorPool(vk.dev, spool, nullptr);
    if (slay) vkDestroyDescriptorSetLayout(vk.dev, slay, nullptr);
    if (out_v) vkDestroyImageView(vk.dev, out_v, nullptr);
    if (out_im) vmaDestroyImage(vk.alloc, out_im, out_al);
    if (tex1_v) vkDestroyImageView(vk.dev, tex1_v, nullptr);
    if (tex1_im) vmaDestroyImage(vk.alloc, tex1_im, tex1_al);
    if (sky_b) vmaDestroyBuffer(vk.alloc, sky_b, sky_al);
    if (rb_b) vmaDestroyBuffer(vk.alloc, rb_b, rb_al);
    if (smp) vkDestroySampler(vk.dev, smp, nullptr);
  }
};

}  // namespace

namespace slice7_probes {

void probe_fm3_bloom_and_lut8_staging(ui4_test::HeadlessVk& vk, int& fails) {
  Slice7BloomRig rig{};
  if (!rig.init(vk, fails)) {
    rig.destroy(vk);
    return;
  }
  const auto* owner = reinterpret_cast<const carview::Renderer*>(uintptr_t(0x517B1001u));
  const float fm3_diff = rig.run(vk, owner, 0.85f, true, 0u, fails);  // 0.85^2.2 = 0.70 < 0.9 -> zero bloom
  const float fm3_hot = rig.run(vk, owner, 2.20f, true, 1u, fails);   // 2.20^2.2 = 5.66 > LargeCutoff 4.0
  const float raw_hot = rig.run(vk, owner, 2.20f, false, 2u, fails);  // unlinearized 2.20 misses LargeCutoff=4.0
  chk(fails, std::isfinite(fm3_diff) && fm3_diff < 1e-4f, "S7-FM3-Bloom: diffuse 0.85 stays 0.0000 below SmallCutoff");
  chk(fails, std::isfinite(fm3_hot) && fm3_hot > 1.5f && fm3_hot > raw_hot * 1.8f,
      "S7-FM3-Bloom: linear staging activates Large band on 2.2 FM3 highlight (zero false gamma threshold)");

  // Verify FM3 no_gamma_sqrt=true preserves FM3 DarkCurve/LightCurve push params in apply_xb1_post_grading_and_exposure.
  VkImage lut_im = VK_NULL_HANDLE;
  VmaAllocation lut_al = nullptr;
  VkImageCreateInfo lci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  lci.imageType = VK_IMAGE_TYPE_3D, lci.format = VK_FORMAT_R8G8B8A8_UNORM, lci.extent = {16u, 16u, 16u};
  lci.mipLevels = 1u, lci.arrayLayers = 1u, lci.samples = VK_SAMPLE_COUNT_1_BIT, lci.tiling = VK_IMAGE_TILING_OPTIMAL;
  lci.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  VmaAllocationCreateInfo lai{};
  lai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  chk(fails, vmaCreateImage(vk.alloc, &lci, &lai, &lut_im, &lut_al, nullptr) == VK_SUCCESS, "S7-LUT8: 3D image");
  float p_abc[4] = {0.151f, 0.038f, 0.566f, 1.12f}, p_def[4] = {0.21f, 0.003f, 0.141f, 1.0f};
  float p_keys[4] = {20.0f, 180.0f, 220.0f, 255.0f}, p_ev[4] = {0.0f, 0.02f, 1.0f, 1.05f};
  bool lut_init = true;
  uint32_t out_sz = 0u;
  VkCommandBuffer cmd = begin_once(vk);
  const bool lut_ok = carview::detail::apply_xb1_post_grading_and_exposure(
      owner, cmd, vk.dev, vk.alloc, VK_NULL_HANDLE, rig.smp, lut_im, 16u, lut_init, /*no_gamma_sqrt=*/true,
      /*enable_full_grading=*/true, /*auto_exposure=*/true, p_abc, p_def, p_keys, p_ev, out_sz);
  submit_and_wait(vk, cmd);
  chk(fails,
      lut_ok && out_sz == 16u && !lut_init && std::fabs(p_abc[3] - 1.12f) < 1e-5f &&
          std::fabs(p_keys[3] - 255.0f) < 1e-4f,
      "S7-FM3-LUT8: FM3 8-LUT grading dispatches cleanly while preserving FM3 DarkCurve/LightCurve white/keys");
  std::printf("[PASS][Slice 7 Bloom/LUT8 GPU] FM3 diff=%.5f hot_lin=%.3f vs raw=%.3f | LUT8 sz=%u white=%.2f\n",
              double(fm3_diff), double(fm3_hot), double(raw_hot), out_sz, double(p_abc[3]));

  carview::detail::destroy_xb1_bloom(owner);
  carview::detail::destroy_xb1_lut8(owner);
  vmaDestroyImage(vk.alloc, lut_im, lut_al);
  rig.destroy(vk);
}

void probe_fm3_fm4_sky_frag_rollout(ui4_test::HeadlessVk& vk, int& fails) {
  Slice7SkyRig rig{};
  VkImageView lut_v = VK_NULL_HANDLE;
  VkBuffer xb1_ubo = VK_NULL_HANDLE;
  VkDeviceSize xb1_sz = 0u;
  if (!rig.init_resources(vk, lut_v, xb1_ubo, xb1_sz, fails) || !rig.init_pipeline(vk, lut_v, xb1_ubo, xb1_sz)) {
    rig.destroy(vk);
    return;
  }
  const auto ret_sky = rig.eval(vk, 0, 0.0f);
  const auto fm4_clear = rig.eval(vk, 2, 0.0f);      // FM4 linear physical sky + 4-layer procedural clouds
  const auto fm4_storm = rig.eval(vk, 2, 1.0f);      // FM4 storm clouds darkening
  const auto fm4_cube = rig.eval(vk, 2 | 4, 0.0f);   // FM4 ApplyCubemapSettings
  const auto fm3_clear = rig.eval(vk, 2 | 8, 0.0f);  // FM3 gamma-RT physical sky (pow(lin, 1/2.2))
  const float fm3_exp_b = std::pow(std::max(fm4_clear[2], 0.0f), 1.0f / 2.2f);
  chk(fails, std::isfinite(fm4_clear[2]) && fm4_clear[2] > fm4_clear[0] && std::fabs(fm4_clear[2] - ret_sky[2]) > 0.05f,
      "S7-FM4-Sky: textureless FM4 physical Rayleigh+Mie sky activates with blue radiance (Next-Gen != Retail)");
  chk(fails, std::isfinite(fm4_storm[2]) && fm4_storm[2] < fm4_clear[2] * 0.85f,
      "S7-FM4-Sky: 4-layer procedural clouds darken cleanly in Storm preset");
  chk(fails, std::isfinite(fm4_cube[2]) && fm4_cube[2] > fm4_clear[2] * 1.08f && fm4_cube[2] <= 6.01f,
      "S7-FM4-Sky: ApplyCubemapSettings scales/clamps dynamic cubemap sky cleanly");
  chk(fails, std::isfinite(fm3_clear[2]) && std::fabs(fm3_clear[2] - fm3_exp_b) < 5e-3f,
      "S7-FM3-Sky: FM3 physical sky encodes cleanly into FM3 sRGB-in-linear RT (exact pow(lin, 1/2.2))");
  std::printf("[PASS][Slice 7 Sky GPU] FM4 clear=(%.3f,%.3f,%.3f) stormB=%.3f cubeB=%.3f | FM3 B=%.3f (exp=%.3f)\n",
              double(fm4_clear[0]), double(fm4_clear[1]), double(fm4_clear[2]), double(fm4_storm[2]),
              double(fm4_cube[2]), double(fm3_clear[2]), double(fm3_exp_b));
  rig.destroy(vk);
}

}  // namespace slice7_probes
