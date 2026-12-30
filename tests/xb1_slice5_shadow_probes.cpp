// Slice 5 Headless Vulkan 1.3 Live-SPIR-V GPU Probes (Shadows & Headlight Atlas):
// - NC-R5: World wall caster inside player headlight frustum drops occluded road lighting >= 80%
//          AND occluded car behind wall receives ~0 headlight spill (plus unobstructed negative control)
// - 4-Cascade World CSM + 5% Border Blend + 3-Cascade Car PSSM (min(pssm, csm)) + 16-Tap Tent PCF continuity
// - NC-R9: Retail Pure (kWorldNextGen=0 / kCarNextGen=0) zero-mutation / bit-exact guard
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "render/headlight_shadow_gpu.h"
#include "render/showroom_frame_ubo.h"
#include "render/xb1_forward_plus.h"
#include "showroom_opaque_frag_spv.h"
#include "showroom_vert_spv.h"
#include "ui4_ff_test_vk.h"
#include "world_opaque_frag_spv.h"
#include "world_vert_spv.h"

void test_slice5_cluster_and_volumetric_probes(ui4_test::HeadlessVk& vk, int& fail_count);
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

void build_ortho_vp(float cx, float cy, float cz, float half_w, float half_h, float z_near, float z_far,
                    float out[16]) {
  std::memset(out, 0, 16u * sizeof(float));
  out[0] = 1.0f / half_w, out[5] = -1.0f / half_h, out[10] = 1.0f / (z_far - z_near);
  out[12] = -cx / half_w, out[13] = cy / half_h, out[14] = (cz - z_near) / (z_far - z_near), out[15] = 1.0f;
}

struct WorldVertGpu {
  float position[3];
  int8_t normal[4];
  float uv0[2];
  float uv1[2];
  uint8_t colour[4];
  int16_t centre[4];
  uint16_t uv2[2];
};
static_assert(sizeof(WorldVertGpu) == 48u);

struct CarVertGpu {
  float pos[3], frame_q[4], uv0[2], uv1[2], light[4];
};
struct DrawPc {
  float model[16], uv0[4], uv1[4], tint[4], params[4];
};
struct WorldMatGpu {
  float c[7][4]{};
  uint32_t meta[4]{};
};
struct HeadlightsUboGpu {
  float count_night[4]{};
  struct Beam {
    float proj[16]{}, origin_range[4]{}, dir_power[4]{}, color[4]{};
  } beams[24]{};
  float shadow_vp[4][16]{};
};
struct CarInstGpu {
  float model[16]{}, stripe[4]{}, lamp_rgb[40][4]{}, pad[4]{};
};

void quat_from_x_to(float nx, float ny, float nz, float q[4]) {
  const float len = std::max(std::sqrt(nx * nx + ny * ny + nz * nz), 1e-6f);
  const float x = nx / len, y = ny / len, z = nz / len;
  if (x < -0.9999f) {
    q[0] = 0.0f, q[1] = 1.0f, q[2] = 0.0f, q[3] = 0.0f;
    return;
  }
  const float w = 1.0f + x, qy = -z, qz = y;
  const float ql = std::sqrt(qy * qy + qz * qz + w * w);
  q[0] = 0.0f, q[1] = qy / ql, q[2] = qz / ql, q[3] = w / ql;
}

bool make_shader(VkDevice dev, const uint32_t* spv, size_t sz, VkShaderModule& out) {
  VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  ci.codeSize = sz, ci.pCode = spv;
  return vkCreateShaderModule(dev, &ci, nullptr, &out) == VK_SUCCESS;
}

struct Slice5GpuHarness {
  static constexpr uint32_t kOutW = 32u, kOutH = 16u, kAtlasSz = 1024u, kCsmSz = 64u;

  VkSampler lin_smp = VK_NULL_HANDLE, cmp_smp = VK_NULL_HANDLE;
  VkDescriptorSetLayout s0_lay = VK_NULL_HANDLE, wmat_lay = VK_NULL_HANDLE, cmat_lay = VK_NULL_HANDLE;
  VkPipelineLayout w_play = VK_NULL_HANDLE, c_play = VK_NULL_HANDLE;
  VkPipeline w_ng_pipe = VK_NULL_HANDLE, w_ret_pipe = VK_NULL_HANDLE, w_sh_pipe = VK_NULL_HANDLE;
  VkPipeline c_ng_pipe = VK_NULL_HANDLE, c_ret_pipe = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet s0_set = VK_NULL_HANDLE, s0_hl_set = VK_NULL_HANDLE;
  VkDescriptorSet wmat_set = VK_NULL_HANDLE, cmat_set = VK_NULL_HANDLE;

  VkImage col_im = VK_NULL_HANDLE, cube_im = VK_NULL_HANDLE, tex_im = VK_NULL_HANDLE;
  VkImage csm_im = VK_NULL_HANDLE, hl_im = VK_NULL_HANDLE;
  VmaAllocation col_al = nullptr, cube_al = nullptr, tex_al = nullptr, csm_al = nullptr, hl_al = nullptr;
  VkImageView col_v = VK_NULL_HANDLE, cube_v = VK_NULL_HANDLE, tex_v = VK_NULL_HANDLE;
  VkImageView csm_arr_v = VK_NULL_HANDLE, csm_layer_v[7]{}, hl_v = VK_NULL_HANDLE;

  VkBuffer ubo_b = VK_NULL_HANDLE, hl_ubo_b = VK_NULL_HANDLE, tile_ubo_b = VK_NULL_HANDLE;
  VkBuffer wmat_b = VK_NULL_HANDLE, inst_b = VK_NULL_HANDLE, fp_b = VK_NULL_HANDLE;
  VkBuffer wvb_b = VK_NULL_HANDLE, cvb_b = VK_NULL_HANDLE, wall_vb_b = VK_NULL_HANDLE;
  VkBuffer stg_b = VK_NULL_HANDLE, rb_b = VK_NULL_HANDLE;
  VmaAllocation ubo_al = nullptr, hl_ubo_al = nullptr, tile_ubo_al = nullptr;
  VmaAllocation wmat_al = nullptr, inst_al = nullptr, fp_al = nullptr;
  VmaAllocation wvb_al = nullptr, cvb_al = nullptr, wall_vb_al = nullptr;
  VmaAllocation stg_al = nullptr, rb_al = nullptr;
  void *ubo_m = nullptr, *hl_ubo_m = nullptr, *tile_ubo_m = nullptr;
  void *wmat_m = nullptr, *inst_m = nullptr, *fp_m = nullptr;
  void *wvb_m = nullptr, *cvb_m = nullptr, *wall_vb_m = nullptr;
  void *stg_m = nullptr, *rb_m = nullptr;

  bool init_resources(ui4_test::HeadlessVk& vk) {
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(vk.dev, &sci, nullptr, &lin_smp) != VK_SUCCESS) return false;
    sci.compareEnable = VK_TRUE, sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    if (vkCreateSampler(vk.dev, &sci, nullptr, &cmp_smp) != VK_SUCCESS) return false;
    const bool ok =
        mk_img(vk, VK_FORMAT_R16G16B16A16_SFLOAT, kOutW, kOutH, 1u, 0u,
               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_COLOR_BIT, col_im, col_al, col_v) &&
        mk_img(vk, VK_FORMAT_R16G16B16A16_SFLOAT, 1u, 1u, 6u, VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_VIEW_TYPE_CUBE,
               VK_IMAGE_ASPECT_COLOR_BIT, cube_im, cube_al, cube_v) &&
        mk_img(vk, VK_FORMAT_R8G8B8A8_UNORM, 1u, 1u, 1u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_COLOR_BIT, tex_im, tex_al, tex_v) &&
        mk_img(vk, VK_FORMAT_D32_SFLOAT, kCsmSz, kCsmSz, 7u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_VIEW_TYPE_2D_ARRAY,
               VK_IMAGE_ASPECT_DEPTH_BIT, csm_im, csm_al, csm_arr_v) &&
        mk_img(vk, VK_FORMAT_D32_SFLOAT, kAtlasSz, kAtlasSz, 1u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_DEPTH_BIT, hl_im, hl_al, hl_v) &&
        mk_buf(vk, sizeof(carview::ShowroomFrame), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ubo_b, ubo_al, ubo_m) &&
        mk_buf(vk, sizeof(HeadlightsUboGpu), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, hl_ubo_b, hl_ubo_al, hl_ubo_m) &&
        mk_buf(vk, sizeof(carview::ShowroomFrame), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, tile_ubo_b, tile_ubo_al,
               tile_ubo_m) &&
        mk_buf(vk, sizeof(WorldMatGpu) * 4u, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, wmat_b, wmat_al, wmat_m) &&
        mk_buf(vk, sizeof(CarInstGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, inst_b, inst_al, inst_m) &&
        mk_buf(vk, sizeof(carview::Xb1ForwardPlusGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, fp_b, fp_al, fp_m) &&
        mk_buf(vk, sizeof(WorldVertGpu) * 6u, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, wvb_b, wvb_al, wvb_m) &&
        mk_buf(vk, sizeof(CarVertGpu) * 6u, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, cvb_b, cvb_al, cvb_m) &&
        mk_buf(vk, sizeof(WorldVertGpu) * 6u, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, wall_vb_b, wall_vb_al, wall_vb_m) &&
        mk_buf(vk, 64u, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, stg_b, stg_al, stg_m) &&
        mk_buf(vk, kOutW * kOutH * 8u, VK_BUFFER_USAGE_TRANSFER_DST_BIT, rb_b, rb_al, rb_m);
    if (!ok) return false;
    for (uint32_t l = 0u; l < 7u; ++l) {
      VkImageViewCreateInfo lv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      lv.image = csm_im, lv.viewType = VK_IMAGE_VIEW_TYPE_2D, lv.format = VK_FORMAT_D32_SFLOAT;
      lv.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 1u, l, 1u};
      if (vkCreateImageView(vk.dev, &lv, nullptr, &csm_layer_v[l]) != VK_SUCCESS) return false;
    }
    std::memset(wmat_m, 0, sizeof(WorldMatGpu) * 4u);
    std::memset(inst_m, 0, sizeof(CarInstGpu));
    std::memset(fp_m, 0, sizeof(carview::Xb1ForwardPlusGpu));
    std::memset(stg_m, 0, 64u);
    const uint8_t white[4] = {255u, 255u, 255u, 255u};
    std::memcpy(stg_m, white, 4u);
    return true;
  }

  bool init_layouts_and_sets(ui4_test::HeadlessVk& vk) {
    const VkDescriptorSetLayoutBinding b0[17] = {
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {8, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {9, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {10, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {11, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {12, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {13, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {14, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {15, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {16, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    VkDescriptorSetLayoutBinding bw[8]{}, bc[5]{};
    for (uint32_t i = 0u; i < 8u; ++i)
      bw[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    for (uint32_t i = 0u; i < 5u; ++i)
      bc[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dci.bindingCount = 17u, dci.pBindings = b0;
    if (vkCreateDescriptorSetLayout(vk.dev, &dci, nullptr, &s0_lay) != VK_SUCCESS) return false;
    dci.bindingCount = 8u, dci.pBindings = bw;
    if (vkCreateDescriptorSetLayout(vk.dev, &dci, nullptr, &wmat_lay) != VK_SUCCESS) return false;
    dci.bindingCount = 5u, dci.pBindings = bc;
    if (vkCreateDescriptorSetLayout(vk.dev, &dci, nullptr, &cmat_lay) != VK_SUCCESS) return false;

    const VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(DrawPc)};
    const VkDescriptorSetLayout wl[2] = {s0_lay, wmat_lay}, cl[2] = {s0_lay, cmat_lay};
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plci.setLayoutCount = 2u, plci.pushConstantRangeCount = 1u, plci.pPushConstantRanges = &pcr;
    plci.pSetLayouts = wl;
    if (vkCreatePipelineLayout(vk.dev, &plci, nullptr, &w_play) != VK_SUCCESS) return false;
    plci.pSetLayouts = cl;
    if (vkCreatePipelineLayout(vk.dev, &plci, nullptr, &c_play) != VK_SUCCESS) return false;

    const VkDescriptorPoolSize ps[3] = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 8u},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 12u},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 64u},
    };
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpci.maxSets = 6u, dpci.poolSizeCount = 3u, dpci.pPoolSizes = ps;
    if (vkCreateDescriptorPool(vk.dev, &dpci, nullptr, &pool) != VK_SUCCESS) return false;
    const VkDescriptorSetLayout alloc_l[4] = {s0_lay, s0_lay, wmat_lay, cmat_lay};
    VkDescriptorSet raw[4]{};
    VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, pool, 4u, alloc_l};
    if (vkAllocateDescriptorSets(vk.dev, &dsai, raw) != VK_SUCCESS) return false;
    s0_set = raw[0], s0_hl_set = raw[1], wmat_set = raw[2], cmat_set = raw[3];
    write_descriptors(vk);
    return true;
  }

  void write_descriptors(ui4_test::HeadlessVk& vk) {
    VkDescriptorBufferInfo bi_u{ubo_b, 0u, sizeof(carview::ShowroomFrame)};
    VkDescriptorBufferInfo bi_tu{tile_ubo_b, 0u, sizeof(carview::ShowroomFrame)};
    VkDescriptorBufferInfo bi_h{hl_ubo_b, 0u, sizeof(HeadlightsUboGpu)};
    VkDescriptorBufferInfo bi_i{inst_b, 0u, sizeof(CarInstGpu)};
    VkDescriptorBufferInfo bi_wm{wmat_b, 0u, sizeof(WorldMatGpu) * 4u};
    VkDescriptorBufferInfo bi_fp{fp_b, 0u, sizeof(carview::Xb1ForwardPlusGpu)};
    VkDescriptorImageInfo ii_c{lin_smp, cube_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo ii_c4[4] = {ii_c, ii_c, ii_c, ii_c};
    VkDescriptorImageInfo ii_s{cmp_smp, csm_arr_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo ii_sr{lin_smp, csm_arr_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo ii_hl{cmp_smp, hl_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo ii_t{lin_smp, tex_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    auto write_s0 = [&](VkDescriptorSet ds, const VkDescriptorBufferInfo* ubo_bi) {
      VkWriteDescriptorSet w[17]{};
      for (uint32_t i = 0u; i < 17u; ++i)
        w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, ds,      i,      0u, 1u,
                VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ii_t,   nullptr, nullptr};
      w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w[0].pImageInfo = nullptr, w[0].pBufferInfo = ubo_bi;
      w[1].pImageInfo = &ii_c, w[2].pImageInfo = &ii_s, w[7].pImageInfo = &ii_c, w[11].pImageInfo = &ii_sr;
      w[4].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w[4].pImageInfo = nullptr, w[4].pBufferInfo = &bi_h;
      w[6].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[6].pImageInfo = nullptr, w[6].pBufferInfo = &bi_i;
      w[12].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[12].pImageInfo = nullptr, w[12].pBufferInfo = &bi_wm;
      w[13].descriptorCount = 4u, w[13].pImageInfo = ii_c4, w[14].pImageInfo = &ii_hl;
      w[16].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[16].pImageInfo = nullptr, w[16].pBufferInfo = &bi_fp;
      vkUpdateDescriptorSets(vk.dev, 17u, w, 0u, nullptr);
    };
    write_s0(s0_set, &bi_u);
    write_s0(s0_hl_set, &bi_tu);

    VkWriteDescriptorSet mw[13]{};
    for (uint32_t i = 0u; i < 8u; ++i)
      mw[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, wmat_set, i,      0u, 1u,
               VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ii_t,   nullptr,  nullptr};
    for (uint32_t i = 0u; i < 5u; ++i)
      mw[8u + i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, cmat_set, i,      0u, 1u,
                    VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ii_t,   nullptr,  nullptr};
    vkUpdateDescriptorSets(vk.dev, 13u, mw, 0u, nullptr);
  }

  void init_static_images(ui4_test::HeadlessVk& vk) {
    VkCommandBuffer cmd = begin_once(vk);
    img_barrier(cmd, tex_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy tc{};
    tc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, tc.imageExtent = {1u, 1u, 1u};
    vkCmdCopyBufferToImage(cmd, stg_b, tex_im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &tc);
    img_barrier(cmd, tex_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    img_barrier(cmd, cube_im, VK_IMAGE_ASPECT_COLOR_BIT, 6u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy cc{};
    cc.bufferOffset = 16u, cc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 6u}, cc.imageExtent = {1u, 1u, 1u};
    vkCmdCopyBufferToImage(cmd, stg_b, cube_im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &cc);
    img_barrier(cmd, cube_im, VK_IMAGE_ASPECT_COLOR_BIT, 6u, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    img_barrier(cmd, csm_im, VK_IMAGE_ASPECT_DEPTH_BIT, 7u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    img_barrier(cmd, hl_im, VK_IMAGE_ASPECT_DEPTH_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    submit_and_wait(vk, cmd);
  }

  bool create_world_pipelines(ui4_test::HeadlessVk& vk, VkGraphicsPipelineCreateInfo gp,
                              const VkPipelineRenderingCreateInfo& rend) {
    VkShaderModule wv = VK_NULL_HANDLE, wf = VK_NULL_HANDLE;
    if (!make_shader(vk.dev, kWorld_vert_spv, sizeof(kWorld_vert_spv), wv) ||
        !make_shader(vk.dev, kWorld_opaque_frag_spv, sizeof(kWorld_opaque_frag_spv), wf)) {
      if (wv) vkDestroyShaderModule(vk.dev, wv, nullptr);
      return false;
    }
    const VkVertexInputBindingDescription wb{0u, sizeof(WorldVertGpu), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription wa[7] = {
        {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, offsetof(WorldVertGpu, position)},
        {1u, 0u, VK_FORMAT_R8G8B8A8_SNORM, offsetof(WorldVertGpu, normal)},
        {2u, 0u, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVertGpu, uv0)},
        {3u, 0u, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVertGpu, uv1)},
        {4u, 0u, VK_FORMAT_R8G8B8A8_UNORM, offsetof(WorldVertGpu, colour)},
        {5u, 0u, VK_FORMAT_R16G16B16A16_SINT, offsetof(WorldVertGpu, centre)},
        {6u, 0u, VK_FORMAT_R16G16_SFLOAT, offsetof(WorldVertGpu, uv2)},
    };
    VkPipelineVertexInputStateCreateInfo wvi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    wvi.vertexBindingDescriptionCount = 1u, wvi.pVertexBindingDescriptions = &wb;
    wvi.vertexAttributeDescriptionCount = 7u, wvi.pVertexAttributeDescriptions = wa;
    gp.pVertexInputState = &wvi, gp.layout = w_play;

    const int32_t sh_mode = 1;
    const VkSpecializationMapEntry sh_e{7u, 0u, 4u};
    const VkSpecializationInfo sh_si{1u, &sh_e, 4u, &sh_mode};
    VkPipelineDepthStencilStateCreateInfo ds_on{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds_on.depthTestEnable = VK_TRUE, ds_on.depthWriteEnable = VK_TRUE,
    ds_on.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkPipelineRenderingCreateInfo sh_rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    sh_rend.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
    VkPipelineShaderStageCreateInfo sh_stg{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                           nullptr,
                                           0u,
                                           VK_SHADER_STAGE_VERTEX_BIT,
                                           wv,
                                           "main",
                                           &sh_si};
    VkGraphicsPipelineCreateInfo sh_gp = gp;
    sh_gp.pNext = &sh_rend, sh_gp.stageCount = 1u, sh_gp.pStages = &sh_stg;
    sh_gp.pDepthStencilState = &ds_on, sh_gp.pColorBlendState = nullptr;
    const VkResult r_sh = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &sh_gp, nullptr, &w_sh_pipe);

    struct WSpec {
      uint32_t lin, mob, pcss, hex, pass_m, fm3, ng;
    };
    const VkSpecializationMapEntry wme[7] = {
        {0u, offsetof(WSpec, lin), 4u}, {2u, offsetof(WSpec, mob), 4u},    {3u, offsetof(WSpec, pcss), 4u},
        {4u, offsetof(WSpec, hex), 4u}, {7u, offsetof(WSpec, pass_m), 4u}, {13u, offsetof(WSpec, fm3), 4u},
        {14u, offsetof(WSpec, ng), 4u},
    };
    WSpec w_ng{1u, 0u, 0u, 0u, 0u, 0u, 1u}, w_ret{1u, 0u, 0u, 0u, 0u, 0u, 0u};
    const VkSpecializationInfo wsi_ng{7u, wme, sizeof(WSpec), &w_ng}, wsi_ret{7u, wme, sizeof(WSpec), &w_ret};
    VkPipelineShaderStageCreateInfo wstg[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_VERTEX_BIT, wv, "main",
         nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_FRAGMENT_BIT, wf, "main",
         &wsi_ng},
    };
    gp.pNext = &rend, gp.stageCount = 2u, gp.pStages = wstg;
    const VkResult r_ng = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &w_ng_pipe);
    wstg[1].pSpecializationInfo = &wsi_ret;
    const VkResult r_ret = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &w_ret_pipe);
    vkDestroyShaderModule(vk.dev, wv, nullptr);
    vkDestroyShaderModule(vk.dev, wf, nullptr);
    return r_sh == VK_SUCCESS && r_ng == VK_SUCCESS && r_ret == VK_SUCCESS;
  }

  bool create_car_pipelines(ui4_test::HeadlessVk& vk, VkGraphicsPipelineCreateInfo gp,
                            const VkPipelineRenderingCreateInfo& rend) {
    VkShaderModule cv = VK_NULL_HANDLE, cf = VK_NULL_HANDLE;
    if (!make_shader(vk.dev, kShowroom_vert_spv, sizeof(kShowroom_vert_spv), cv) ||
        !make_shader(vk.dev, kShowroom_opaque_frag_spv, sizeof(kShowroom_opaque_frag_spv), cf)) {
      if (cv) vkDestroyShaderModule(vk.dev, cv, nullptr);
      return false;
    }
    const VkVertexInputBindingDescription cb{0u, sizeof(CarVertGpu), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription ca[5] = {
        {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, offsetof(CarVertGpu, pos)},
        {1u, 0u, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(CarVertGpu, frame_q)},
        {2u, 0u, VK_FORMAT_R32G32_SFLOAT, offsetof(CarVertGpu, uv0)},
        {3u, 0u, VK_FORMAT_R32G32_SFLOAT, offsetof(CarVertGpu, uv1)},
        {4u, 0u, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(CarVertGpu, light)},
    };
    VkPipelineVertexInputStateCreateInfo cvi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    cvi.vertexBindingDescriptionCount = 1u, cvi.pVertexBindingDescriptions = &cb;
    cvi.vertexAttributeDescriptionCount = 5u, cvi.pVertexAttributeDescriptions = ca;
    struct CSpec {
      uint32_t lin, mob, det, pass_m, drv, fm3, ng;
    };
    const VkSpecializationMapEntry cme[7] = {
        {0u, offsetof(CSpec, lin), 4u},     {2u, offsetof(CSpec, mob), 4u},  {5u, offsetof(CSpec, det), 4u},
        {10u, offsetof(CSpec, pass_m), 4u}, {11u, offsetof(CSpec, drv), 4u}, {13u, offsetof(CSpec, fm3), 4u},
        {14u, offsetof(CSpec, ng), 4u},
    };
    CSpec c_ng{1u, 0u, 0u, 0u, 1u, 0u, 1u}, c_ret{1u, 0u, 0u, 0u, 1u, 0u, 0u};
    const VkSpecializationInfo csi_ng{7u, cme, sizeof(CSpec), &c_ng}, csi_ret{7u, cme, sizeof(CSpec), &c_ret};
    VkPipelineShaderStageCreateInfo cstg[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_VERTEX_BIT, cv, "main",
         nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_FRAGMENT_BIT, cf, "main",
         &csi_ng},
    };
    gp.pNext = &rend, gp.stageCount = 2u, gp.pStages = cstg, gp.pVertexInputState = &cvi, gp.layout = c_play;
    const VkResult r_ng = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &c_ng_pipe);
    cstg[1].pSpecializationInfo = &csi_ret;
    const VkResult r_ret = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &c_ret_pipe);
    vkDestroyShaderModule(vk.dev, cv, nullptr);
    vkDestroyShaderModule(vk.dev, cf, nullptr);
    return r_ng == VK_SUCCESS && r_ret == VK_SUCCESS;
  }

  bool init(ui4_test::HeadlessVk& vk) {
    if (!init_resources(vk) || !init_layouts_and_sets(vk)) return false;
    init_static_images(vk);
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1u, vp.scissorCount = 1u;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE,
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState ba{};
    ba.colorWriteMask = 0xFu;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1u, cb.pAttachments = &ba;
    const VkDynamicState dyn_s[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount = 2u, dyn.pDynamicStates = dyn_s;
    const VkFormat col_fmt = VK_FORMAT_R16G16B16A16_SFLOAT;
    VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rend.colorAttachmentCount = 1u, rend.pColorAttachmentFormats = &col_fmt;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pInputAssemblyState = &ia, gp.pViewportState = &vp, gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms, gp.pColorBlendState = &cb, gp.pDynamicState = &dyn;
    return create_world_pipelines(vk, gp, rend) && create_car_pipelines(vk, gp, rend);
  }

  void render_hl_wall_atlas(ui4_test::HeadlessVk& vk, const float spot_vp[16], bool draw_wall) {
    carview::ShowroomFrame tf{};
    std::memcpy(tf.view_projection, spot_vp, sizeof(tf.view_projection));
    std::memcpy(tile_ubo_m, &tf, sizeof(tf));
    auto* v = static_cast<WorldVertGpu*>(wall_vb_m);
    const float coords[6][3] = {
        {-3.5f, -0.5f, 8.0f}, {3.5f, -0.5f, 8.0f}, {3.5f, 3.0f, 8.0f},
        {-3.5f, -0.5f, 8.0f}, {3.5f, 3.0f, 8.0f},  {-3.5f, 3.0f, 8.0f},
    };
    for (int i = 0; i < 6; ++i) {
      v[i] = {};
      v[i].position[0] = coords[i][0], v[i].position[1] = coords[i][1], v[i].position[2] = coords[i][2];
      v[i].normal[2] = -127;
    }
    VkCommandBuffer cmd = begin_once(vk);
    img_barrier(cmd, hl_im, VK_IMAGE_ASPECT_DEPTH_BIT, 1u, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = hl_v, da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = {1.0f, 0u};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {kAtlasSz, kAtlasSz}}, ri.layerCount = 1u, ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    if (draw_wall) {
      const VkViewport vp{0.0f, 0.0f, 512.0f, 512.0f, 0.0f, 1.0f};
      const VkRect2D sc{{0, 0}, {512u, 512u}};
      vkCmdSetViewport(cmd, 0u, 1u, &vp), vkCmdSetScissor(cmd, 0u, 1u, &sc);
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, w_sh_pipe);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, w_play, 0u, 1u, &s0_hl_set, 0u, nullptr);
      DrawPc pc{};
      pc.model[0] = pc.model[5] = pc.model[10] = pc.model[15] = 1.0f;
      vkCmdPushConstants(cmd, w_play, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(pc), &pc);
      const VkDeviceSize z0 = 0u;
      vkCmdBindVertexBuffers(cmd, 0u, 1u, &wall_vb_b, &z0);
      vkCmdDraw(cmd, 6u, 1u, 0u, 0u);
    }
    vkCmdEndRendering(cmd);
    img_barrier(cmd, hl_im, VK_IMAGE_ASPECT_DEPTH_BIT, 1u, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    submit_and_wait(vk, cmd);
  }

  void fill_csm_layers(ui4_test::HeadlessVk& vk, const float clear_vals[7], bool layer0_half_step) {
    VkCommandBuffer cmd = begin_once(vk);
    img_barrier(cmd, csm_im, VK_IMAGE_ASPECT_DEPTH_BIT, 7u, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    for (uint32_t l = 0u; l < 7u; ++l) {
      VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
      da.imageView = csm_layer_v[l], da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
      da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      da.clearValue.depthStencil = {clear_vals[l], 0u};
      VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
      ri.renderArea = {{0, 0}, {kCsmSz, kCsmSz}}, ri.layerCount = 1u, ri.pDepthAttachment = &da;
      vkCmdBeginRendering(cmd, &ri);
      if (l == 0u && layer0_half_step) {
        VkClearAttachment ca{VK_IMAGE_ASPECT_DEPTH_BIT, 0u, {}};
        ca.clearValue.depthStencil = {0.1f, 0u};
        VkClearRect cr{{{0, 0}, {kCsmSz / 2u, kCsmSz}}, 0u, 1u};
        vkCmdClearAttachments(cmd, 1u, &ca, 1u, &cr);
      }
      vkCmdEndRendering(cmd);
    }
    img_barrier(cmd, csm_im, VK_IMAGE_ASPECT_DEPTH_BIT, 7u, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    submit_and_wait(vk, cmd);
  }

  std::vector<std::array<float, 4>> draw_and_read(ui4_test::HeadlessVk& vk, VkPipeline pipe, VkPipelineLayout play,
                                                  VkDescriptorSet mat_set, VkBuffer vb, const DrawPc& pc) {
    VkCommandBuffer cmd = begin_once(vk);
    img_barrier(cmd, col_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = col_v, ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {kOutW, kOutH}}, ri.layerCount = 1u, ri.colorAttachmentCount = 1u,
    ri.pColorAttachments = &ca;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.0f, 0.0f, float(kOutW), float(kOutH), 0.0f, 1.0f};
    const VkRect2D sc{{0, 0}, {kOutW, kOutH}};
    vkCmdSetViewport(cmd, 0u, 1u, &vp), vkCmdSetScissor(cmd, 0u, 1u, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    const VkDescriptorSet sets[2] = {s0_set, mat_set};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, play, 0u, 2u, sets, 0u, nullptr);
    vkCmdPushConstants(cmd, play, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(pc), &pc);
    const VkDeviceSize z0 = 0u;
    vkCmdBindVertexBuffers(cmd, 0u, 1u, &vb, &z0);
    vkCmdDraw(cmd, 6u, 1u, 0u, 0u);
    vkCmdEndRendering(cmd);
    img_barrier(cmd, col_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy cp{};
    cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, cp.imageExtent = {kOutW, kOutH, 1u};
    vkCmdCopyImageToBuffer(cmd, col_im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb_b, 1u, &cp);
    submit_and_wait(vk, cmd);
    std::vector<std::array<float, 4>> out(size_t(kOutW) * kOutH);
    const auto* h16 = static_cast<const uint16_t*>(rb_m);
    for (size_t i = 0u; i < out.size(); ++i)
      for (size_t c = 0u; c < 4u; ++c) out[i][c] = half_to_float(h16[i * 4u + c]);
    return out;
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    for (VkPipeline p : {w_ng_pipe, w_ret_pipe, w_sh_pipe, c_ng_pipe, c_ret_pipe})
      if (p) vkDestroyPipeline(vk.dev, p, nullptr);
    if (w_play) vkDestroyPipelineLayout(vk.dev, w_play, nullptr);
    if (c_play) vkDestroyPipelineLayout(vk.dev, c_play, nullptr);
    if (pool) vkDestroyDescriptorPool(vk.dev, pool, nullptr);
    for (VkDescriptorSetLayout l : {s0_lay, wmat_lay, cmat_lay})
      if (l) vkDestroyDescriptorSetLayout(vk.dev, l, nullptr);
    auto db = [&](VkBuffer b, VmaAllocation a) {
      if (b) vmaDestroyBuffer(vk.alloc, b, a);
    };
    db(rb_b, rb_al), db(stg_b, stg_al), db(wall_vb_b, wall_vb_al), db(cvb_b, cvb_al), db(wvb_b, wvb_al);
    db(fp_b, fp_al), db(inst_b, inst_al), db(wmat_b, wmat_al), db(tile_ubo_b, tile_ubo_al);
    db(hl_ubo_b, hl_ubo_al), db(ubo_b, ubo_al);
    for (VkImageView v : csm_layer_v)
      if (v) vkDestroyImageView(vk.dev, v, nullptr);
    auto di = [&](VkImage im, VmaAllocation a, VkImageView v) {
      if (v) vkDestroyImageView(vk.dev, v, nullptr);
      if (im) vmaDestroyImage(vk.alloc, im, a);
    };
    di(hl_im, hl_al, hl_v), di(csm_im, csm_al, csm_arr_v);
    di(tex_im, tex_al, tex_v), di(cube_im, cube_al, cube_v), di(col_im, col_al, col_v);
    if (cmp_smp) vkDestroySampler(vk.dev, cmp_smp, nullptr);
    if (lin_smp) vkDestroySampler(vk.dev, lin_smp, nullptr);
  }
};

void run_nc_r5_headlight_probe(ui4_test::HeadlessVk& vk, Slice5GpuHarness& h, int& fails) {
  float spot_vp[16]{};
  carview::HeadlightShadowGpu::build_spot_vp({0.0f, 0.7f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, 1.15f, 60.0f,
                                             2.2f, 0.36f, spot_vp);
  auto* hl = static_cast<HeadlightsUboGpu*>(h.hl_ubo_m);
  std::memset(hl, 0, sizeof(*hl));
  hl->count_night[0] = 1.0f, hl->count_night[1] = 1.0f, hl->count_night[3] = 1.0f;
  float* bp = hl->beams[0].proj;
  bp[0] = 1.0f / 2.2f, bp[5] = -1.0f / 0.30f, bp[10] = 1.0f, bp[11] = 1.0f, bp[13] = 0.7f / 0.30f;
  hl->beams[0].origin_range[1] = 0.7f, hl->beams[0].origin_range[3] = 60.0f;
  hl->beams[0].dir_power[2] = 1.0f, hl->beams[0].dir_power[3] = 2.0f;
  hl->beams[0].color[0] = 1.0f, hl->beams[0].color[1] = 0.96f, hl->beams[0].color[2] = 0.88f;
  std::memcpy(hl->shadow_vp[0], spot_vp, sizeof(spot_vp));

  // Mirror an active rain-only headlight spot (color_type.w=3.0, spot_params.z=-2.0) into EVERY Forward+ cluster
  // alongside the wall blocker to verify zero unshadowed Forward+ double-lighting / NC-R5 bypass on road & car!
  auto* fp_hl = static_cast<carview::Xb1ForwardPlusGpu*>(h.fp_m);
  std::memset(fp_hl, 0, sizeof(*fp_hl));
  fp_hl->hdr.grid_dims[0] = 16u, fp_hl->hdr.grid_dims[1] = 8u, fp_hl->hdr.grid_dims[2] = 24u;
  fp_hl->hdr.grid_dims[3] = 1u;
  fp_hl->hdr.depth_params[0] = 3.0f, fp_hl->hdr.depth_params[2] = 1.0f / float(Slice5GpuHarness::kOutW);
  fp_hl->hdr.depth_params[3] = 1.0f / float(Slice5GpuHarness::kOutH);
  fp_hl->hdr.cam_fwd_near[2] = 1.0f, fp_hl->hdr.cam_fwd_near[3] = 0.25f;
  fp_hl->lights[0].pos_radius[1] = 0.7f, fp_hl->lights[0].pos_radius[3] = 60.0f;
  fp_hl->lights[0].dir_cos[2] = 1.0f, fp_hl->lights[0].dir_cos[3] = 0.55f;
  fp_hl->lights[0].color_type[0] = 2.0f, fp_hl->lights[0].color_type[1] = 1.9f, fp_hl->lights[0].color_type[2] = 1.7f;
  fp_hl->lights[0].color_type[3] = 3.0f;
  fp_hl->lights[0].spot_params[0] = 0.85f, fp_hl->lights[0].spot_params[2] = -2.0f;
  for (uint32_t c = 0u; c < carview::Xb1ForwardPlusGpu::kClusterCount; ++c) fp_hl->cluster_grid[c] = 1u;
  fp_hl->cluster_indices[0] = 0u;

  carview::ShowroomFrame f{};
  std::memset(&f, 0, sizeof(f));
  build_ortho_vp(0.0f, 0.25f, 0.0f, 1.0f, 1.0f, 0.0f, 30.0f, f.view_projection);
  f.eye[1] = 0.5f, f.eye[2] = 2.0f, f.key_light[1] = 1.0f, f.options[0] = 1.0f;
  f.drive[1] = 1.0f, f.drive[3] = 1.0f, f.sky_color[3] = 1.0f;
  f.env_basis_x[0] = 1.0f, f.env_basis_y[1] = 1.0f, f.env_basis_z[2] = 1.0f;
  f.nextgen_flags[0] = float(16384u);
  std::memcpy(h.ubo_m, &f, sizeof(f));

  const float rxy[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
  auto* wv = static_cast<WorldVertGpu*>(h.wvb_m);
  for (int i = 0; i < 6; ++i) {
    wv[i] = {};
    wv[i].position[0] = rxy[i][0] * 0.8f, wv[i].position[1] = 0.25f + rxy[i][1] * 0.4f, wv[i].position[2] = 14.0f;
    wv[i].normal[1] = 127;
    wv[i].colour[0] = wv[i].colour[1] = wv[i].colour[2] = wv[i].colour[3] = 255u;
  }
  DrawPc wpc{};
  wpc.model[0] = wpc.model[5] = wpc.model[10] = wpc.model[15] = 1.0f;
  wpc.uv0[1] = 1.0f, wpc.uv1[1] = 1.0f, wpc.uv1[3] = 1.0f, wpc.params[3] = 1.0f;
  wpc.tint[0] = wpc.tint[1] = wpc.tint[2] = wpc.tint[3] = 1.0f;

  h.render_hl_wall_atlas(vk, spot_vp, false);
  const auto road_open = h.draw_and_read(vk, h.w_ng_pipe, h.w_play, h.wmat_set, h.wvb_b, wpc);
  h.render_hl_wall_atlas(vk, spot_vp, true);
  const auto road_occ = h.draw_and_read(vk, h.w_ng_pipe, h.w_play, h.wmat_set, h.wvb_b, wpc);
  const size_t mid_px = (Slice5GpuHarness::kOutH / 2u) * Slice5GpuHarness::kOutW + (Slice5GpuHarness::kOutW / 2u);
  const float road_drop = (road_open[mid_px][0] > 1e-4f) ? (1.0f - road_occ[mid_px][0] / road_open[mid_px][0]) : 0.0f;
  chk(fails, road_open[mid_px][0] > 0.05f && road_drop >= 0.80f,
      "NC-R5: wall caster in headlight_shadow_atlas drops occluded road lighting >= 80%");

  auto* cv = static_cast<CarVertGpu*>(h.cvb_m);
  float q_back[4]{};
  quat_from_x_to(0.0f, 0.0f, -1.0f, q_back);
  for (int i = 0; i < 6; ++i) {
    cv[i] = {};
    cv[i].pos[0] = rxy[i][0] * 0.8f, cv[i].pos[1] = 0.25f + rxy[i][1] * 0.4f, cv[i].pos[2] = 14.0f;
    for (int k = 0; k < 4; ++k) cv[i].frame_q[k] = q_back[k];
    cv[i].light[0] = 1.0f;
  }
  DrawPc cpc{};
  cpc.model[0] = cpc.model[5] = cpc.model[10] = cpc.model[15] = 1.0f;
  cpc.tint[0] = cpc.tint[1] = cpc.tint[2] = cpc.tint[3] = 1.0f, cpc.params[1] = 64.0f;

  h.render_hl_wall_atlas(vk, spot_vp, false);
  const auto car_open = h.draw_and_read(vk, h.c_ng_pipe, h.c_play, h.cmat_set, h.cvb_b, cpc);
  h.render_hl_wall_atlas(vk, spot_vp, true);
  const auto car_occ = h.draw_and_read(vk, h.c_ng_pipe, h.c_play, h.cmat_set, h.cvb_b, cpc);
  const float car_drop = (car_open[mid_px][0] > 1e-4f) ? (1.0f - car_occ[mid_px][0] / car_open[mid_px][0]) : 0.0f;
  chk(fails, car_open[mid_px][0] > 0.02f && car_occ[mid_px][0] < 0.005f && car_drop >= 0.90f,
      "NC-R5: occluded car behind wall gets ~0 headlight spill (drop >= 90% vs open NC)");
  std::printf("[PASS][Slice 5 NC-R5 GPU] road=%.3f->%.3f(drop=%.1f%%) car=%.3f->%.3f(drop=%.1f%%)\n",
              double(road_open[mid_px][0]), double(road_occ[mid_px][0]), double(road_drop * 100.0f),
              double(car_open[mid_px][0]), double(car_occ[mid_px][0]), double(car_drop * 100.0f));
}

void run_csm_pssm_and_retail_probes(ui4_test::HeadlessVk& vk, Slice5GpuHarness& h, int& fails) {
  auto* fp = static_cast<carview::Xb1ForwardPlusGpu*>(h.fp_m);
  std::memset(fp, 0, sizeof(*fp));
  std::memset(h.hl_ubo_m, 0, sizeof(HeadlightsUboGpu));
  carview::ShowroomFrame f{};
  std::memset(&f, 0, sizeof(f));
  build_ortho_vp(0.0f, 0.25f, 0.0f, 1.0f, 1.0f, 0.0f, 30.0f, f.view_projection);
  f.eye[1] = 0.5f, f.eye[2] = 2.0f, f.key_light[1] = 1.0f, f.options[0] = 1.0f;
  f.drive[1] = 1.0f, f.drive[3] = 1.0f, f.sky_color[3] = 0.0f;
  f.env_basis_x[0] = 1.0f, f.env_basis_y[1] = 1.0f, f.env_basis_z[2] = 1.0f;
  f.sun_color[0] = f.sun_color[1] = f.sun_color[2] = f.sun_color[3] = 1.0f;
  f.car_sun_color[0] = f.car_sun_color[1] = f.car_sun_color[2] = f.car_sun_color[3] = 1.0f;
  f.shadow[0] = 1.0f, f.shadow[1] = 1.0f / float(Slice5GpuHarness::kCsmSz), f.shadow[2] = 1.0f, f.shadow[3] = 4.0f;
  f.shadow_mid_bias[1] = 1.0f, f.shadow_mid_bias[3] = 4.0f, f.shadow_far_bias[1] = 1.0f;
  build_ortho_vp(0.0f, 0.25f, 0.0f, 1.0f, 1.0f, 0.0f, 28.0f, f.shadow_matrix);
  build_ortho_vp(0.0f, 0.25f, 0.0f, 2.0f, 2.0f, 0.0f, 28.0f, f.shadow_matrix_mid);
  build_ortho_vp(0.0f, 0.25f, 0.0f, 4.0f, 4.0f, 0.0f, 28.0f, f.shadow_matrix_far);
  build_ortho_vp(0.0f, 0.25f, 0.0f, 8.0f, 8.0f, 0.0f, 28.0f, fp->hdr.csm3_matrix);
  build_ortho_vp(0.0f, 0.25f, 0.0f, 1.0f, 1.0f, 0.0f, 28.0f, fp->hdr.pssm_matrix[0]);
  build_ortho_vp(0.0f, 0.25f, 0.0f, 2.0f, 2.0f, 0.0f, 28.0f, fp->hdr.pssm_matrix[1]);
  build_ortho_vp(0.0f, 0.25f, 0.0f, 4.0f, 4.0f, 0.0f, 28.0f, fp->hdr.pssm_matrix[2]);
  fp->hdr.shadow_params[0] = 1.0f, fp->hdr.shadow_params[1] = 1.0f;
  fp->hdr.shadow_params[3] = 1.0f / float(Slice5GpuHarness::kCsmSz), fp->hdr.pssm_biases[3] = 0.05f;
  std::memcpy(h.ubo_m, &f, sizeof(f));

  const float rxy[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
  auto* wv = static_cast<WorldVertGpu*>(h.wvb_m);
  auto* cv = static_cast<CarVertGpu*>(h.cvb_m);
  float q_up[4]{};
  quat_from_x_to(0.0f, 1.0f, 0.0f, q_up);
  for (int i = 0; i < 6; ++i) {
    wv[i] = {};
    wv[i].position[0] = rxy[i][0], wv[i].position[1] = 0.25f + rxy[i][1], wv[i].position[2] = 14.0f;
    wv[i].normal[1] = 127;
    wv[i].colour[0] = wv[i].colour[1] = wv[i].colour[2] = wv[i].colour[3] = 255u;
    cv[i] = {};
    cv[i].pos[0] = rxy[i][0], cv[i].pos[1] = 0.25f + rxy[i][1], cv[i].pos[2] = 14.0f;
    for (int k = 0; k < 4; ++k) cv[i].frame_q[k] = q_up[k];
    cv[i].light[0] = 1.0f;
  }
  DrawPc wpc{}, cpc{};
  wpc.model[0] = wpc.model[5] = wpc.model[10] = wpc.model[15] = 1.0f;
  wpc.uv0[1] = 1.0f, wpc.uv1[1] = 1.0f, wpc.uv1[3] = 1.0f, wpc.params[3] = 1.0f;
  wpc.tint[0] = wpc.tint[1] = wpc.tint[2] = wpc.tint[3] = 1.0f;
  cpc.model[0] = cpc.model[5] = cpc.model[10] = cpc.model[15] = 1.0f;
  cpc.tint[0] = cpc.tint[1] = cpc.tint[2] = cpc.tint[3] = 1.0f, cpc.params[1] = 64.0f;

  const size_t row = (Slice5GpuHarness::kOutH / 2u) * Slice5GpuHarness::kOutW;
  const size_t mid_px = row + (Slice5GpuHarness::kOutW / 2u);
  const float all_lit[7] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
  h.fill_csm_layers(vk, all_lit, true);
  const auto tent_px = h.draw_and_read(vk, h.w_ng_pipe, h.w_play, h.wmat_set, h.wvb_b, wpc);
  chk(fails,
      tent_px[row + 4u][0] < tent_px[row + 15u][0] && tent_px[row + 15u][0] < tent_px[row + 16u][0] &&
          tent_px[row + 16u][0] < tent_px[row + 27u][0],
      "Slice 5 Tent16 PCF: strictly monotonic smooth transition across shadow edge");

  const float blend_c[7] = {0.1f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
  h.fill_csm_layers(vk, blend_c, false);
  const auto blend_px = h.draw_and_read(vk, h.w_ng_pipe, h.w_play, h.wmat_set, h.wvb_b, wpc);
  chk(fails, blend_px[row + 0u][0] > blend_px[row + 1u][0] && blend_px[row + 1u][0] > blend_px[row + 6u][0],
      "Slice 5 5% Border Blend: CSM0->CSM1 border smoothly ramps from lit edge into occluded interior");

  const float pssm_occ_c[7] = {1.0f, 1.0f, 1.0f, 1.0f, 0.1f, 1.0f, 1.0f};
  h.fill_csm_layers(vk, all_lit, false);
  const auto pssm_open = h.draw_and_read(vk, h.c_ng_pipe, h.c_play, h.cmat_set, h.cvb_b, cpc);
  h.fill_csm_layers(vk, pssm_occ_c, false);
  const auto pssm_occ = h.draw_and_read(vk, h.c_ng_pipe, h.c_play, h.cmat_set, h.cvb_b, cpc);
  chk(fails, pssm_open[mid_px][0] > 0.40f && pssm_occ[mid_px][0] < 0.05f,
      "Slice 5 Car PSSM3: occluded PSSM0 layer darkens hero car via min(pssm, csm)");

  const auto ret_w_on = h.draw_and_read(vk, h.w_ret_pipe, h.w_play, h.wmat_set, h.wvb_b, wpc);
  const auto ret_c_on = h.draw_and_read(vk, h.c_ret_pipe, h.c_play, h.cmat_set, h.cvb_b, cpc);
  std::memset(fp, 0, sizeof(*fp));
  const auto ret_w_off = h.draw_and_read(vk, h.w_ret_pipe, h.w_play, h.wmat_set, h.wvb_b, wpc);
  const auto ret_c_off = h.draw_and_read(vk, h.c_ret_pipe, h.c_play, h.cmat_set, h.cvb_b, cpc);
  float max_ret_diff = 0.0f;
  for (size_t i = 0u; i < ret_w_on.size(); ++i)
    for (size_t c = 0u; c < 3u; ++c)
      max_ret_diff = std::max(max_ret_diff, std::max(std::fabs(ret_w_on[i][c] - ret_w_off[i][c]),
                                                     std::fabs(ret_c_on[i][c] - ret_c_off[i][c])));
  chk(fails, max_ret_diff == 0.0f, "NC-R9: Retail Pure (kNextGen=0) bit-exact invariant to CSM4/PSSM3/Forward+ state");
  std::printf(
      "[PASS][Slice 5 CSM4/PSSM3/NC-R9 GPU] tent=[%.2f,%.2f,%.2f,%.2f] blend=[%.2f,%.2f,%.2f] "
      "pssm=%.2f->%.2f ret_diff=%.6f\n",
      double(tent_px[row + 4u][0]), double(tent_px[row + 15u][0]), double(tent_px[row + 16u][0]),
      double(tent_px[row + 27u][0]), double(blend_px[row + 0u][0]), double(blend_px[row + 1u][0]),
      double(blend_px[row + 6u][0]), double(pssm_open[mid_px][0]), double(pssm_occ[mid_px][0]), double(max_ret_diff));
}

}  // namespace

void test_slice5_shadow_and_forward_plus_probes(ui4_test::HeadlessVk& vk, int& fail_count) {
  const int val_before = vk.val_errors.load();
  test_slice5_cluster_and_volumetric_probes(vk, fail_count);
  Slice5GpuHarness h{};
  chk(fail_count, h.init(vk), "Slice 5 GPU Harness init");
  if (h.w_ng_pipe) {
    run_nc_r5_headlight_probe(vk, h, fail_count);
    run_csm_pssm_and_retail_probes(vk, h, fail_count);
  }
  h.destroy(vk);
  chk(fail_count, vk.val_errors.load() == val_before,
      "Slice 5 GPU Probes: zero VK_LAYER_KHRONOS_validation errors across all shadow & Forward+ probes");
}
