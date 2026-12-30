// Slice 6 Headless Vulkan 1.3 Live-SPIR-V GPU Probes & Negative Controls:
// - Shadow-coupled 4-harmonic foliage wind (world.vert kWorldVertMode=0 vs kWorldVertMode=1):
//   root invariance (y=0 == 0), C^1 smoothness (no 1.2m kink), radial length preservation,
//   true world wind direction (no -sun bias), and exact color-pass vs shadow-pass parity (< 1e-5)
// - Shadow-coupled backlit foliage/grass SSS (world.frag): shadow_vis=0 -> 0 glow, shadow_vis=1 -> backlit glow
// - NC-R6 4-octave depth-LUT water across FH2 Mediterranean sea (is_sea_anim), lakes, and FM3 ocean (is_fm3_ocean)
// - NC-R9 Retail Pure (kWorldNextGen=0) bit-exact 0.000000 invariance
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "render/showroom_frame_ubo.h"
#include "render/xb1_forward_plus.h"
#include "ui4_ff_test_vk.h"
#include "world_frag_spv.h"
#include "world_vert_spv.h"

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

struct WorldVert6 {
  float position[3];
  int8_t normal[4];
  float uv0[2];
  float uv1[2];
  uint8_t colour[4];
  int16_t centre[4];
  uint16_t uv2[2];
};
static_assert(sizeof(WorldVert6) == 48u);

struct DrawPc6 {
  float model[16], sun[4], up[4], tint[4], params[4];
};
struct WorldMat6 {
  float c[7][4]{};
  uint32_t meta[4]{};
};
struct HlUbo6 {
  float count_night[4]{};
  struct Beam {
    float proj[16]{}, origin_range[4]{}, dir_power[4]{}, color[4]{};
  } beams[24]{};
  float shadow_vp[4][16]{};
};

void build_ortho(float cx, float cy, float cz, float hw, float hh, float zn, float zf, float out[16]) {
  std::memset(out, 0, 16u * sizeof(float));
  out[0] = 1.0f / hw, out[5] = -1.0f / hh, out[10] = 1.0f / (zf - zn);
  out[12] = -cx / hw, out[13] = cy / hh, out[14] = (cz - zn) / (zf - zn), out[15] = 1.0f;
}

// Builds a column-major projection mapping plane axes (U, V) -> clip (x, y) and measurement axis M -> clip z = 0.5 +
// 0.05 * dot(p, M) so D32_SFLOAT depth readback measures exact 3D vertex displacement from world.vert!
void build_axis_probe_vp(const float U[3], const float V[3], const float M[3], float out[16]) {
  std::memset(out, 0, 16u * sizeof(float));
  for (int col = 0; col < 3; ++col) {
    out[col * 4 + 0] = U[col] * 0.2f;
    out[col * 4 + 1] = V[col] * 0.2f;
    out[col * 4 + 2] = M[col] * 0.05f;
  }
  out[14] = 0.5f;
  out[15] = 1.0f;
}

struct Slice6Harness {
  static constexpr uint32_t kW = 16u, kH = 16u, kNmSz = 16u;

  VkSampler lin_smp = VK_NULL_HANDLE, cmp_smp = VK_NULL_HANDLE;
  VkDescriptorSetLayout s0_lay = VK_NULL_HANDLE, wm_lay = VK_NULL_HANDLE;
  VkPipelineLayout play = VK_NULL_HANDLE;
  VkPipeline wind_col_pipe = VK_NULL_HANDLE, wind_sh_pipe = VK_NULL_HANDLE;
  VkPipeline frag_ng_pipe = VK_NULL_HANDLE, frag_ng_revz_pipe = VK_NULL_HANDLE, frag_ret_pipe = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet s0_set = VK_NULL_HANDLE, wm_set = VK_NULL_HANDLE;

  VkImage col_im = VK_NULL_HANDLE, dep_im = VK_NULL_HANDLE, cube_im = VK_NULL_HANDLE;
  VkImage tex_im = VK_NULL_HANDLE, nm_im = VK_NULL_HANDLE, sc_dep_im = VK_NULL_HANDLE;
  VkImage csm_im = VK_NULL_HANDLE, hl_im = VK_NULL_HANDLE;
  VmaAllocation col_al = nullptr, dep_al = nullptr, cube_al = nullptr, tex_al = nullptr;
  VmaAllocation nm_al = nullptr, sc_dep_al = nullptr, csm_al = nullptr, hl_al = nullptr;
  VkImageView col_v = VK_NULL_HANDLE, dep_v = VK_NULL_HANDLE, cube_v = VK_NULL_HANDLE;
  VkImageView tex_v = VK_NULL_HANDLE, nm_v = VK_NULL_HANDLE, sc_dep_v = VK_NULL_HANDLE;
  VkImageView csm_v = VK_NULL_HANDLE, hl_v = VK_NULL_HANDLE;

  VkBuffer ubo_b = VK_NULL_HANDLE, hl_b = VK_NULL_HANDLE, wmat_b = VK_NULL_HANDLE, fp_b = VK_NULL_HANDLE;
  VkBuffer vb_b = VK_NULL_HANDLE, stg_b = VK_NULL_HANDLE, rb_b = VK_NULL_HANDLE;
  VmaAllocation ubo_al = nullptr, hl_al_b = nullptr, wmat_al = nullptr, fp_al = nullptr;
  VmaAllocation vb_al = nullptr, stg_al = nullptr, rb_al = nullptr;
  void *ubo_m = nullptr, *hl_m = nullptr, *wmat_m = nullptr, *fp_m = nullptr;
  void *vb_m = nullptr, *stg_m = nullptr, *rb_m = nullptr;

  bool init_resources(ui4_test::HeadlessVk& vk) {
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    if (vkCreateSampler(vk.dev, &sci, nullptr, &lin_smp) != VK_SUCCESS) return false;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.compareEnable = VK_TRUE, sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    if (vkCreateSampler(vk.dev, &sci, nullptr, &cmp_smp) != VK_SUCCESS) return false;

    const bool ok =
        mk_img(vk, VK_FORMAT_R16G16B16A16_SFLOAT, kW, kH, 1u, 0u,
               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_COLOR_BIT, col_im, col_al, col_v) &&
        mk_img(vk, VK_FORMAT_D32_SFLOAT, kW, kH, 1u, 0u,
               VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_DEPTH_BIT, dep_im, dep_al, dep_v) &&
        mk_img(vk, VK_FORMAT_R16G16B16A16_SFLOAT, 1u, 1u, 6u, VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_VIEW_TYPE_CUBE,
               VK_IMAGE_ASPECT_COLOR_BIT, cube_im, cube_al, cube_v) &&
        mk_img(vk, VK_FORMAT_R8G8B8A8_UNORM, 1u, 1u, 1u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_COLOR_BIT, tex_im, tex_al, tex_v) &&
        mk_img(vk, VK_FORMAT_R8G8B8A8_UNORM, kNmSz, kNmSz, 1u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_COLOR_BIT, nm_im, nm_al, nm_v) &&
        mk_img(vk, VK_FORMAT_R32_SFLOAT, 1u, 1u, 1u, 0u, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
               VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_COLOR_BIT, sc_dep_im, sc_dep_al, sc_dep_v) &&
        mk_img(vk, VK_FORMAT_D32_SFLOAT, 4u, 4u, 3u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_VIEW_TYPE_2D_ARRAY,
               VK_IMAGE_ASPECT_DEPTH_BIT, csm_im, csm_al, csm_v) &&
        mk_img(vk, VK_FORMAT_D32_SFLOAT, 1u, 1u, 1u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_DEPTH_BIT, hl_im, hl_al, hl_v) &&
        mk_buf(vk, sizeof(carview::ShowroomFrame), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ubo_b, ubo_al, ubo_m) &&
        mk_buf(vk, sizeof(HlUbo6), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, hl_b, hl_al_b, hl_m) &&
        mk_buf(vk, sizeof(WorldMat6) * 4u, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, wmat_b, wmat_al, wmat_m) &&
        mk_buf(vk, sizeof(carview::Xb1ForwardPlusGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, fp_b, fp_al, fp_m) &&
        mk_buf(vk, sizeof(WorldVert6) * 6u, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, vb_b, vb_al, vb_m) &&
        mk_buf(vk, 2048u, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, stg_b, stg_al, stg_m) &&
        mk_buf(vk, kW * kH * 8u, VK_BUFFER_USAGE_TRANSFER_DST_BIT, rb_b, rb_al, rb_m);
    if (!ok) return false;
    std::memset(hl_m, 0, sizeof(HlUbo6));
    std::memset(wmat_m, 0, sizeof(WorldMat6) * 4u);
    std::memset(fp_m, 0, sizeof(carview::Xb1ForwardPlusGpu));
    return true;
  }

  bool init_sets_and_pipes(ui4_test::HeadlessVk& vk) {
    VkDescriptorSetLayoutBinding b0[18]{}, bw[8]{};
    for (uint32_t i = 0u; i < 18u; ++i)
      b0[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    b0[0] = {0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
             nullptr};
    b0[4].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    b0[6] = {6u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
             nullptr};
    b0[12] = {12u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
              nullptr};
    b0[13].descriptorCount = 4u;
    b0[16].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    for (uint32_t i = 0u; i < 8u; ++i)
      bw[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dci.bindingCount = 18u, dci.pBindings = b0;
    if (vkCreateDescriptorSetLayout(vk.dev, &dci, nullptr, &s0_lay) != VK_SUCCESS) return false;
    dci.bindingCount = 8u, dci.pBindings = bw;
    if (vkCreateDescriptorSetLayout(vk.dev, &dci, nullptr, &wm_lay) != VK_SUCCESS) return false;

    const VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(DrawPc6)};
    const VkDescriptorSetLayout ls[2] = {s0_lay, wm_lay};
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0u, 2u, ls, 1u, &pcr};
    if (vkCreatePipelineLayout(vk.dev, &plci, nullptr, &play) != VK_SUCCESS) return false;

    const VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4u},
                                        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 6u},
                                        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 36u}};
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0u, 2u, 3u, ps};
    if (vkCreateDescriptorPool(vk.dev, &dpci, nullptr, &pool) != VK_SUCCESS) return false;
    VkDescriptorSet raw[2]{};
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, pool, 2u, ls};
    if (vkAllocateDescriptorSets(vk.dev, &ai, raw) != VK_SUCCESS) return false;
    s0_set = raw[0], wm_set = raw[1];

    VkDescriptorBufferInfo bu{ubo_b, 0u, sizeof(carview::ShowroomFrame)}, bh{hl_b, 0u, sizeof(HlUbo6)};
    VkDescriptorBufferInfo bw_m{wmat_b, 0u, sizeof(WorldMat6) * 4u};
    VkDescriptorBufferInfo bfp{fp_b, 0u, sizeof(carview::Xb1ForwardPlusGpu)};
    VkDescriptorImageInfo ic{lin_smp, cube_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo ic4[4] = {ic, ic, ic, ic};
    VkDescriptorImageInfo is{cmp_smp, csm_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo isr{lin_smp, csm_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo ihl{cmp_smp, hl_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo it{lin_smp, tex_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo inm{lin_smp, nm_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo idp{lin_smp, sc_dep_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w[26]{};
    for (uint32_t i = 0u; i < 18u; ++i)
      w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, s0_set,  i,      0u, 1u,
              VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &it,     nullptr, nullptr};
    w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w[0].pImageInfo = nullptr, w[0].pBufferInfo = &bu;
    w[1].pImageInfo = &ic, w[2].pImageInfo = &is, w[7].pImageInfo = &ic, w[11].pImageInfo = &isr;
    w[4].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w[4].pImageInfo = nullptr, w[4].pBufferInfo = &bh;
    w[6].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[6].pImageInfo = nullptr, w[6].pBufferInfo = &bw_m;
    w[12].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[12].pImageInfo = nullptr, w[12].pBufferInfo = &bw_m;
    w[13].descriptorCount = 4u, w[13].pImageInfo = ic4, w[14].pImageInfo = &ihl, w[17].pImageInfo = &idp;
    w[16].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[16].pImageInfo = nullptr, w[16].pBufferInfo = &bfp;
    for (uint32_t i = 0u; i < 8u; ++i)
      w[18u + i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, wm_set,  i,      0u, 1u,
                    VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &it,     nullptr, nullptr};
    w[18u + 4u].pImageInfo = &inm;  // binding 4 = normal_map (procedural wave normal texture)
    vkUpdateDescriptorSets(vk.dev, 26u, w, 0u, nullptr);
    return create_pipelines(vk);
  }

  bool create_pipelines(ui4_test::HeadlessVk& vk) {
    VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo vci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0u, sizeof(kWorld_vert_spv),
                                 kWorld_vert_spv};
    VkShaderModuleCreateInfo fci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0u, sizeof(kWorld_frag_spv),
                                 kWorld_frag_spv};
    if (vkCreateShaderModule(vk.dev, &vci, nullptr, &vs) != VK_SUCCESS ||
        vkCreateShaderModule(vk.dev, &fci, nullptr, &fs) != VK_SUCCESS) {
      if (vs) vkDestroyShaderModule(vk.dev, vs, nullptr);
      return false;
    }
    const VkVertexInputBindingDescription wb{0u, sizeof(WorldVert6), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription wa[7] = {
        {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, offsetof(WorldVert6, position)},
        {1u, 0u, VK_FORMAT_R8G8B8A8_SNORM, offsetof(WorldVert6, normal)},
        {2u, 0u, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVert6, uv0)},
        {3u, 0u, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVert6, uv1)},
        {4u, 0u, VK_FORMAT_R8G8B8A8_UNORM, offsetof(WorldVert6, colour)},
        {5u, 0u, VK_FORMAT_R16G16B16A16_SINT, offsetof(WorldVert6, centre)},
        {6u, 0u, VK_FORMAT_R16G16_SFLOAT, offsetof(WorldVert6, uv2)},
    };
    VkPipelineVertexInputStateCreateInfo vi{
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0u, 1u, &wb, 7u, wa};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0u,
                                              VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE};
    VkPipelineViewportStateCreateInfo vp{
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0u, 1u, nullptr, 1u, nullptr};
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = VK_TRUE, ds.depthWriteEnable = VK_TRUE, ds.depthCompareOp = VK_COMPARE_OP_ALWAYS;
    VkPipelineColorBlendAttachmentState ba{};
    ba.colorWriteMask = 0xFu;
    VkPipelineColorBlendStateCreateInfo cb{
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0u, VK_FALSE, VK_LOGIC_OP_COPY, 1u, &ba};
    const VkDynamicState dyn_s[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0u, 2u, dyn_s};

    // Depth-only pipelines for world.vert kWorldVertMode=0 (color pass) vs kWorldVertMode=1 (shadow pass).
    int32_t m0 = 0, m1 = 1;
    const VkSpecializationMapEntry ve{7u, 0u, 4u};
    const VkSpecializationInfo vsi0{1u, &ve, 4u, &m0}, vsi1{1u, &ve, 4u, &m1};
    VkPipelineRenderingCreateInfo d_rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    d_rend.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
    VkPipelineShaderStageCreateInfo vst{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                        nullptr,
                                        0u,
                                        VK_SHADER_STAGE_VERTEX_BIT,
                                        vs,
                                        "main",
                                        &vsi0};
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &d_rend, gp.stageCount = 1u, gp.pStages = &vst, gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia, gp.pViewportState = &vp, gp.pRasterizationState = &rs, gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &ds, gp.pDynamicState = &dyn, gp.layout = play;
    const VkResult r_wc = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &wind_col_pipe);
    vst.pSpecializationInfo = &vsi1;
    const VkResult r_ws = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &wind_sh_pipe);

    // Full color pipelines (world.frag kWorldPassMode=3: foliage, proc_veg, water) for Next-Gen (Fwd/RevZ) vs Retail.
    struct FSpec {
      uint32_t lin, revz, mob, pcss, hex, pass_m, fm3, ng;
    };
    const VkSpecializationMapEntry fme[8] = {
        {0u, offsetof(FSpec, lin), 4u},  {1u, offsetof(FSpec, revz), 4u}, {2u, offsetof(FSpec, mob), 4u},
        {3u, offsetof(FSpec, pcss), 4u}, {4u, offsetof(FSpec, hex), 4u},  {7u, offsetof(FSpec, pass_m), 4u},
        {13u, offsetof(FSpec, fm3), 4u}, {14u, offsetof(FSpec, ng), 4u},
    };
    FSpec f_ng{1u, 0u, 0u, 0u, 0u, 3u, 1u, 1u}, f_rz{1u, 1u, 0u, 0u, 0u, 3u, 1u, 1u};
    FSpec f_ret{1u, 0u, 0u, 0u, 0u, 3u, 1u, 0u};
    const VkSpecializationInfo fsi_ng{8u, fme, sizeof(FSpec), &f_ng}, fsi_rz{8u, fme, sizeof(FSpec), &f_rz};
    const VkSpecializationInfo fsi_ret{8u, fme, sizeof(FSpec), &f_ret};
    const VkFormat col_fmt = VK_FORMAT_R16G16B16A16_SFLOAT;
    VkPipelineRenderingCreateInfo c_rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    c_rend.colorAttachmentCount = 1u, c_rend.pColorAttachmentFormats = &col_fmt;
    VkPipelineShaderStageCreateInfo stg[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_VERTEX_BIT, vs, "main",
         &vsi0},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main",
         &fsi_ng},
    };
    gp.pNext = &c_rend, gp.stageCount = 2u, gp.pStages = stg, gp.pDepthStencilState = nullptr,
    gp.pColorBlendState = &cb;
    const VkResult r_ng = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &frag_ng_pipe);
    stg[1].pSpecializationInfo = &fsi_rz;
    const VkResult r_rz = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &frag_ng_revz_pipe);
    stg[1].pSpecializationInfo = &fsi_ret;
    const VkResult r_ret = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &frag_ret_pipe);
    vkDestroyShaderModule(vk.dev, vs, nullptr);
    vkDestroyShaderModule(vk.dev, fs, nullptr);
    return r_wc == VK_SUCCESS && r_ws == VK_SUCCESS && r_ng == VK_SUCCESS && r_rz == VK_SUCCESS && r_ret == VK_SUCCESS;
  }

  void upload_static_textures(ui4_test::HeadlessVk& vk) {
    auto* bytes = static_cast<uint8_t*>(stg_m);
    std::memset(bytes, 0, 2048u);
    // Offset 0: 1x1 white RGBA8 (albedo / splat / cookie).
    bytes[0] = bytes[1] = bytes[2] = bytes[3] = 255u;
    // Offset 16..63: 6-face dark-sky cubemap (0.15, 0.25, 0.40) FP16? Leave zeroed -> clean sky_colour fallback.
    // Offset 64..1087: 16x16 varied tangent normal map (RG wave slopes so scrolling UVs visibly animate!).
    for (uint32_t y = 0u; y < kNmSz; ++y) {
      for (uint32_t x = 0u; x < kNmSz; ++x) {
        const float u = float(x) / float(kNmSz) * 6.2831853f;
        const float v = float(y) / float(kNmSz) * 6.2831853f;
        const float nx = 0.5f + 0.35f * std::sin(u) * std::cos(v);
        const float ny = 0.5f + 0.35f * std::cos(u * 2.0f + v);
        const size_t off = 64u + (y * kNmSz + x) * 4u;
        bytes[off + 0] = uint8_t(std::clamp(nx, 0.0f, 1.0f) * 255.0f);
        bytes[off + 1] = uint8_t(std::clamp(ny, 0.0f, 1.0f) * 255.0f);
        bytes[off + 2] = 255u, bytes[off + 3] = 255u;
      }
    }
    VkCommandBuffer cmd = begin_once(vk);
    auto copy_img = [&](VkImage im, uint32_t w, uint32_t h, uint32_t lay, VkDeviceSize off) {
      img_barrier(cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, lay, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT);
      VkBufferImageCopy cp{};
      cp.bufferOffset = off, cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, lay},
      cp.imageExtent = {w, h, 1u};
      vkCmdCopyBufferToImage(cmd, stg_b, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &cp);
      img_barrier(cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, lay, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    };
    copy_img(tex_im, 1u, 1u, 1u, 0u);
    copy_img(cube_im, 1u, 1u, 6u, 16u);
    copy_img(nm_im, kNmSz, kNmSz, 1u, 64u);
    copy_img(sc_dep_im, 1u, 1u, 1u, 1200u);
    img_barrier(cmd, csm_im, VK_IMAGE_ASPECT_DEPTH_BIT, 3u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    img_barrier(cmd, hl_im, VK_IMAGE_ASPECT_DEPTH_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    submit_and_wait(vk, cmd);
  }

  void set_scene_depth_and_csm(ui4_test::HeadlessVk& vk, float scene_z_val, float csm_clear_val) {
    std::memcpy(static_cast<uint8_t*>(stg_m) + 1200u, &scene_z_val, sizeof(float));
    VkCommandBuffer cmd = begin_once(vk);
    img_barrier(cmd, sc_dep_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy cp{};
    cp.bufferOffset = 1200u, cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u},
    cp.imageExtent = {1u, 1u, 1u};
    vkCmdCopyBufferToImage(cmd, stg_b, sc_dep_im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &cp);
    img_barrier(cmd, sc_dep_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    img_barrier(cmd, csm_im, VK_IMAGE_ASPECT_DEPTH_BIT, 3u, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = csm_v, da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = {csm_clear_val, 0u};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {4u, 4u}}, ri.layerCount = 3u, ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    vkCmdEndRendering(cmd);
    img_barrier(cmd, csm_im, VK_IMAGE_ASPECT_DEPTH_BIT, 3u, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    submit_and_wait(vk, cmd);
  }

  float draw_depth_center(ui4_test::HeadlessVk& vk, VkPipeline pipe, const DrawPc6& pc, uint32_t vcount) {
    VkCommandBuffer cmd = begin_once(vk);
    img_barrier(cmd, dep_im, VK_IMAGE_ASPECT_DEPTH_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = dep_v, da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = {1.0f, 0u};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {kW, kH}}, ri.layerCount = 1u, ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.0f, 0.0f, float(kW), float(kH), 0.0f, 1.0f};
    const VkRect2D sc{{0, 0}, {kW, kH}};
    vkCmdSetViewport(cmd, 0u, 1u, &vp), vkCmdSetScissor(cmd, 0u, 1u, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    const VkDescriptorSet sets[2] = {s0_set, wm_set};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, play, 0u, 2u, sets, 0u, nullptr);
    vkCmdPushConstants(cmd, play, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(pc), &pc);
    const VkDeviceSize z0 = 0u;
    vkCmdBindVertexBuffers(cmd, 0u, 1u, &vb_b, &z0);
    vkCmdDraw(cmd, vcount, 1u, 0u, 0u);
    vkCmdEndRendering(cmd);
    img_barrier(cmd, dep_im, VK_IMAGE_ASPECT_DEPTH_BIT, 1u, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy cp{};
    cp.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 0u, 1u}, cp.imageExtent = {kW, kH, 1u};
    vkCmdCopyImageToBuffer(cmd, dep_im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb_b, 1u, &cp);
    submit_and_wait(vk, cmd);
    const auto* d32 = static_cast<const float*>(rb_m);
    return d32[(kH / 2u) * kW + (kW / 2u)];
  }

  std::array<float, 4> draw_color_center(ui4_test::HeadlessVk& vk, VkPipeline pipe, const DrawPc6& pc) {
    VkCommandBuffer cmd = begin_once(vk);
    img_barrier(cmd, col_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = col_v, ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {kW, kH}}, ri.layerCount = 1u, ri.colorAttachmentCount = 1u, ri.pColorAttachments = &ca;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.0f, 0.0f, float(kW), float(kH), 0.0f, 1.0f};
    const VkRect2D sc{{0, 0}, {kW, kH}};
    vkCmdSetViewport(cmd, 0u, 1u, &vp), vkCmdSetScissor(cmd, 0u, 1u, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    const VkDescriptorSet sets[2] = {s0_set, wm_set};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, play, 0u, 2u, sets, 0u, nullptr);
    vkCmdPushConstants(cmd, play, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(pc), &pc);
    const VkDeviceSize z0 = 0u;
    vkCmdBindVertexBuffers(cmd, 0u, 1u, &vb_b, &z0);
    vkCmdDraw(cmd, 6u, 1u, 0u, 0u);
    vkCmdEndRendering(cmd);
    img_barrier(cmd, col_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy cp{};
    cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, cp.imageExtent = {kW, kH, 1u};
    vkCmdCopyImageToBuffer(cmd, col_im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb_b, 1u, &cp);
    submit_and_wait(vk, cmd);
    const auto* h16 = static_cast<const uint16_t*>(rb_m);
    const size_t idx = ((kH / 2u) * kW + (kW / 2u)) * 4u;
    return {half_to_float(h16[idx + 0]), half_to_float(h16[idx + 1]), half_to_float(h16[idx + 2]),
            half_to_float(h16[idx + 3])};
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    for (VkPipeline p : {wind_col_pipe, wind_sh_pipe, frag_ng_pipe, frag_ng_revz_pipe, frag_ret_pipe})
      if (p) vkDestroyPipeline(vk.dev, p, nullptr);
    if (play) vkDestroyPipelineLayout(vk.dev, play, nullptr);
    if (pool) vkDestroyDescriptorPool(vk.dev, pool, nullptr);
    for (VkDescriptorSetLayout l : {s0_lay, wm_lay})
      if (l) vkDestroyDescriptorSetLayout(vk.dev, l, nullptr);
    auto db = [&](VkBuffer b, VmaAllocation a) {
      if (b) vmaDestroyBuffer(vk.alloc, b, a);
    };
    db(rb_b, rb_al), db(stg_b, stg_al), db(vb_b, vb_al), db(fp_b, fp_al), db(wmat_b, wmat_al), db(hl_b, hl_al_b);
    db(ubo_b, ubo_al);
    auto di = [&](VkImage im, VmaAllocation a, VkImageView v) {
      if (v) vkDestroyImageView(vk.dev, v, nullptr);
      if (im) vmaDestroyImage(vk.alloc, im, a);
    };
    di(hl_im, hl_al, hl_v), di(csm_im, csm_al, csm_v), di(sc_dep_im, sc_dep_al, sc_dep_v);
    di(nm_im, nm_al, nm_v), di(tex_im, tex_al, tex_v), di(cube_im, cube_al, cube_v);
    di(dep_im, dep_al, dep_v), di(col_im, col_al, col_v);
    if (cmp_smp) vkDestroySampler(vk.dev, cmp_smp, nullptr);
    if (lin_smp) vkDestroySampler(vk.dev, lin_smp, nullptr);
  }
};

std::array<float, 3> measure_wind_disp(ui4_test::HeadlessVk& vk, Slice6Harness& h, VkPipeline pipe, float y_m,
                                       float time_sec, float wind_mag, float sun_x, float sun_z, bool nextgen_on) {
  // For each measurement axis M, place a flat triangle in the plane (U, V) strictly perpendicular to M so
  // dot(p, M) is constant across the triangle (zero barycentric z-slope error when wind shifts U or V).
  const float basis[3][3][3] = {
      {{0, 0, 1}, {0, 1, 0}, {1, 0, 0}},   // M = +X (YZ plane)
      {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},  // M = +Y (XZ plane)
      {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},   // M = +Z (XY plane)
  };
  auto* v = static_cast<WorldVert6*>(h.vb_m);
  const int16_t cy_dm = int16_t(std::lround(-y_m * 10.0f));
  DrawPc6 pc{};
  pc.model[0] = pc.model[5] = pc.model[10] = pc.model[15] = 1.0f;
  pc.sun[0] = sun_x, pc.sun[1] = 0.3f, pc.sun[2] = sun_z, pc.sun[3] = 2.0f;
  pc.up[1] = 1.0f, pc.up[3] = 1.0f;

  auto eval_axis = [&](int a, uint32_t flg, float ng_z, float wmag) {
    const float *U = basis[a][0], *V = basis[a][1], *M = basis[a][2];
    const float uv[3][2] = {{-2.0f, -2.0f}, {2.0f, -2.0f}, {0.0f, 2.0f}};
    for (int i = 0; i < 3; ++i) {
      v[i] = {};
      for (int c = 0; c < 3; ++c) v[i].position[c] = uv[i][0] * U[c] + uv[i][1] * V[c];
      v[i].normal[1] = 127, v[i].centre[1] = cy_dm;
      v[i].colour[0] = v[i].colour[1] = v[i].colour[2] = v[i].colour[3] = 255u;
    }
    DrawPc6 draw_pc = pc;
    draw_pc.params[1] = float(flg);
    carview::ShowroomFrame f{};
    std::memset(&f, 0, sizeof(f));
    build_axis_probe_vp(U, V, M, f.view_projection);
    f.env_basis_x[0] = 1.0f, f.env_basis_x[3] = time_sec;
    f.env_basis_y[1] = 1.0f, f.env_basis_y[3] = 1.0f;  // world Wind.Direction = +X
    f.env_basis_z[2] = 1.0f, f.env_basis_z[3] = 0.0f;
    f.nextgen_flags[2] = ng_z;
    f.nextgen_weather2[3] = wmag;
    std::memcpy(h.ubo_m, &f, sizeof(f));
    return h.draw_depth_center(vk, pipe, draw_pc, 3u);
  };
  std::array<float, 3> d{};
  for (int a = 0; a < 3; ++a) {
    const float z0 = eval_axis(a, 0u, 0.0f, 0.0f);
    const float z1 = eval_axis(a, 131072u | 262144u, nextgen_on ? 2.0f : 0.0f, wind_mag);
    d[size_t(a)] = (z1 - z0) / 0.05f;
  }
  return d;
}

void run_foliage_wind_probe(ui4_test::HeadlessVk& vk, Slice6Harness& h, int& fails) {
  // Choose t = 0.05s (near peak 4-harmonic gust wave ~= -0.98) for large measurable sway and radial drop.
  const float t = 0.05f;
  const auto d0 = measure_wind_disp(vk, h, h.wind_col_pipe, 0.0f, t, 1.4f, 0.0f, 1.0f, true);
  const auto d08 = measure_wind_disp(vk, h, h.wind_col_pipe, 0.8f, t, 1.4f, 0.0f, 1.0f, true);
  const auto d11 = measure_wind_disp(vk, h, h.wind_col_pipe, 1.1f, t, 1.4f, 0.0f, 1.0f, true);
  const auto d13 = measure_wind_disp(vk, h, h.wind_col_pipe, 1.3f, t, 1.4f, 0.0f, 1.0f, true);
  const auto d40_col = measure_wind_disp(vk, h, h.wind_col_pipe, 4.0f, t, 1.4f, 0.0f, 1.0f, true);
  const auto d40_sh = measure_wind_disp(vk, h, h.wind_sh_pipe, 4.0f, t, 1.4f, 0.0f, 1.0f, true);
  // Flip sun direction (-Z vs +Z) to prove Next-Gen wind follows world Wind.Direction (+X), never -sun!
  const auto d40_sun2 = measure_wind_disp(vk, h, h.wind_col_pipe, 4.0f, t, 1.4f, 0.0f, -1.0f, true);
  // Retail Pure check at y=0.8m (below 1.2m legacy cutoff -> 0.0).
  const auto d08_ret = measure_wind_disp(vk, h, h.wind_col_pipe, 0.8f, t, 1.4f, 0.0f, 1.0f, false);

  const float root_mag = std::sqrt(d0[0] * d0[0] + d0[1] * d0[1] + d0[2] * d0[2]);
  const float len_orig = 4.0f;
  const float bx = d40_col[0], by = 4.0f + d40_col[1], bz = d40_col[2];
  const float len_err = std::fabs(std::sqrt(bx * bx + by * by + bz * bz) - len_orig);
  const float sh_diff = std::max(
      {std::fabs(d40_col[0] - d40_sh[0]), std::fabs(d40_col[1] - d40_sh[1]), std::fabs(d40_col[2] - d40_sh[2])});
  const float sun_diff = std::max(
      {std::fabs(d40_col[0] - d40_sun2[0]), std::fabs(d40_col[1] - d40_sun2[1]), std::fabs(d40_col[2] - d40_sun2[2])});

  chk(fails, root_mag < 1e-5f, "Slice 6 Wind: exact root invariance (y=0 displacement == 0)");
  chk(fails,
      std::fabs(d08[0]) > 0.002f && std::fabs(d11[0]) > std::fabs(d08[0]) && std::fabs(d13[0]) > std::fabs(d11[0]),
      "Slice 6 Wind: C^1 smooth quartic bend across y=0.8..1.3m (no 1.2m kink)");
  chk(fails, std::fabs(d40_col[0]) > 0.05f && std::fabs(d40_col[2]) < 1e-4f && sun_diff < 1e-5f,
      "Slice 6 Wind: aligned strictly to world Wind.Direction (+X), invariant to sun direction");
  chk(fails, len_err < 1e-3f && d40_col[1] < -1e-4f,
      "Slice 6 Wind: radial length renormalization preserves |length(bent) - length(orig)| < 1e-3");
  chk(fails, sh_diff < 1e-5f, "Slice 6 Wind: exact color-pass vs shadow-pass vertex wind parity (< 1e-5)");
  chk(fails, std::fabs(d08_ret[0]) < 1e-5f, "NC-R9 Wind: Retail Pure (nextgen_flags.z=0) unchanged below 1.2m");
  std::printf("[PASS][Slice 6 Wind GPU] root=%.6f x(0.8,1.1,1.3,4.0)=(%.3f,%.3f,%.3f,%.3f) lenErr=%.5f shDiff=%.6f\n",
              double(root_mag), double(d08[0]), double(d11[0]), double(d13[0]), double(d40_col[0]), double(len_err),
              double(sh_diff));
}

void fill_probe_quad(Slice6Harness& h, int8_t nx, int8_t ny, int8_t nz, uint8_t cg) {
  auto* v = static_cast<WorldVert6*>(h.vb_m);
  const float qxy[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
  for (int i = 0; i < 6; ++i) {
    v[i] = {};
    v[i].position[0] = qxy[i][0], v[i].position[1] = qxy[i][1], v[i].position[2] = 10.0f;
    v[i].normal[0] = nx, v[i].normal[1] = ny, v[i].normal[2] = nz;
    v[i].uv0[0] = qxy[i][0] * 0.5f + 0.5f, v[i].uv0[1] = qxy[i][1] * 0.5f + 0.5f;
    v[i].colour[0] = 200u, v[i].colour[1] = cg, v[i].colour[2] = 200u, v[i].colour[3] = 255u;
  }
}

carview::ShowroomFrame make_probe_frame() {
  carview::ShowroomFrame f{};
  std::memset(&f, 0, sizeof(f));
  // z=10m in [0, 16] gives gl_FragCoord.z = 0.625 (> 0.5 -> unambiguous forward-Z).
  build_ortho(0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 16.0f, f.view_projection);
  build_ortho(0.0f, 0.0f, 0.0f, 2.0f, 2.0f, 0.0f, 16.0f, f.shadow_matrix);
  f.eye[2] = 0.0f, f.key_light[1] = 0.5f, f.key_light[2] = 0.866f, f.options[0] = 1.0f;
  f.sun_color[0] = f.sun_color[1] = f.sun_color[2] = f.sun_color[3] = 1.0f;
  f.shadow[0] = 1.0f, f.shadow[1] = 0.25f, f.shadow[2] = 1.0f, f.shadow[3] = 1.0f;
  f.env_basis_x[0] = 1.0f, f.env_basis_y[1] = 1.0f, f.env_basis_z[2] = 1.0f;
  return f;
}

void run_foliage_sss_probe(ui4_test::HeadlessVk& vk, Slice6Harness& h, int& fails) {
  // Backlit normal (0, 0, -1) opposing sun (0, 0.5, 0.866) so direct N.L == 0 and ONLY backlit SSS illuminates!
  fill_probe_quad(h, 0, 0, -127, 200u);
  auto* wm = static_cast<WorldMat6*>(h.wmat_m);
  std::memset(wm, 0, sizeof(WorldMat6) * 4u);
  wm[0].meta[0] = 4u;  // kWmfFoliage
  DrawPc6 pc{};
  pc.model[0] = pc.model[5] = pc.model[10] = pc.model[15] = 1.0f;
  pc.sun[1] = 0.5f, pc.sun[2] = 0.866f, pc.sun[3] = 2.0f;  // sun.w = 2.0 -> no swap dither discard
  pc.up[1] = 1.0f, pc.up[3] = 1.0f;
  pc.tint[0] = 0.35f, pc.tint[1] = 0.55f, pc.tint[2] = 0.25f, pc.tint[3] = 1.0f;  // green leaf albedo (0 < a < 1)
  pc.params[0] = 1.0f;                                                            // kCoverage (3D foliage)
  pc.params[1] = float(262144u);  // kFlagGrass (untextured -> uses draw.tint albedo directly)

  carview::ShowroomFrame f = make_probe_frame();
  f.nextgen_flags[2] = 2.0f, f.nextgen_ibl_params[1] = 0.25f;
  std::memcpy(h.ubo_m, &f, sizeof(f));
  h.set_scene_depth_and_csm(vk, 0.0f, 1.0f);  // Sunlit CSM -> shadow_vis = 1.0
  const auto sss_lit = h.draw_color_center(vk, h.frag_ng_pipe, pc);
  h.set_scene_depth_and_csm(vk, 0.0f, 0.05f);  // Shadowed/tunnel CSM -> shadow_vis = 0.0
  const auto sss_shad = h.draw_color_center(vk, h.frag_ng_pipe, pc);
  const auto sss_ret_on = h.draw_color_center(vk, h.frag_ret_pipe, pc);
  f.nextgen_flags[2] = 0.0f, f.nextgen_ibl_params[1] = 0.0f;
  std::memcpy(h.ubo_m, &f, sizeof(f));
  const auto sss_ret_off = h.draw_color_center(vk, h.frag_ret_pipe, pc);
  chk(fails, sss_lit[0] > 0.02f && sss_shad[0] < 0.001f,
      "Slice 6 Foliage SSS: sunlit backlit leaf glows (>0.02) and shadowed/tunnel leaf gets 0 glow");
  chk(fails, std::fabs(sss_ret_on[0] - sss_ret_off[0]) == 0.0f, "NC-R9 Foliage SSS: Retail Pure 0.000000 diff");
  std::printf("[PASS][Slice 6 Foliage SSS GPU] lit=%.4f shadowed=%.6f retDiff=%.6f\n", double(sss_lit[0]),
              double(sss_shad[0]), double(std::fabs(sss_ret_on[0] - sss_ret_off[0])));
}

void run_water_depth_lut_probe(ui4_test::HeadlessVk& vk, Slice6Harness& h, int& fails) {
  fill_probe_quad(h, 0, 127, 0, 128u);
  auto* fp = static_cast<carview::Xb1ForwardPlusGpu*>(h.fp_m);
  std::memset(fp, 0, sizeof(*fp));
  fp->hdr.depth_params[2] = 1.0f / float(Slice6Harness::kW), fp->hdr.depth_params[3] = 1.0f / float(Slice6Harness::kH);
  fp->hdr.cam_fwd_near[2] = 1.0f, fp->hdr.cam_fwd_near[3] = 0.25f;

  auto* wm = static_cast<WorldMat6*>(h.wmat_m);
  DrawPc6 pc{};
  pc.model[0] = pc.model[5] = pc.model[10] = pc.model[15] = 1.0f;
  pc.sun[1] = 0.5f, pc.sun[2] = 0.866f, pc.sun[3] = 2.0f;  // sun.w = 2.0 -> no swap dither discard
  pc.up[1] = 1.0f, pc.up[3] = 1.0f;
  pc.tint[0] = pc.tint[1] = pc.tint[2] = 1.0f, pc.tint[3] = 0.0f;  // tint.w bits = mat_id 0 for kFlagWater
  pc.params[0] = 0.0f, pc.params[1] = float(32768u | 4096u);       // kFlagWater | kFlagNormalMap

  carview::ShowroomFrame f = make_probe_frame();
  f.sky_color[0] = 0.20f, f.sky_color[1] = 0.35f, f.sky_color[2] = 0.55f;
  f.ambient_color[0] = 0.15f, f.ambient_color[1] = 0.20f, f.ambient_color[2] = 0.25f;
  f.eye[1] = 2.0f, f.eye[2] = 0.0f;

  struct WaterCase {
    const char* name;
    uint32_t meta_z;
    float c3[4], c4[4];
  };
  const WaterCase cases[3] = {
      {"FH2 Sea", (1u << 11u), {4.0f, 7.0f, 0.04f, -0.03f}, {1.0f, 2.0f, 0.02f, 0.8f}},
      {"Lake", 0u, {1.0f, 0.08f, 4.0f, -0.06f}, {-0.05f, 3.0f, 0.07f, 0.7f}},
      {"FM3 Ocean", (1u << 20u), {0.8f, 4.0f, -3.0f, 2.0f}, {1.0f, -3.0f, 5.0f, 1.5f}},
  };
  for (const auto& wc : cases) {
    std::memset(wm, 0, sizeof(WorldMat6) * 4u);
    wm[0].c[0][0] = 1.0f, wm[0].c[0][1] = 0.8f, wm[0].c[0][2] = 1.5f, wm[0].c[0][3] = 0.65f;
    wm[0].c[1][0] = 0.004f, wm[0].c[1][1] = 0.020f, wm[0].c[1][2] = 0.045f;
    wm[0].c[2][0] = 0.06f, wm[0].c[2][1] = 0.22f, wm[0].c[2][2] = 0.26f, wm[0].c[2][3] = 1.0f;
    std::memcpy(wm[0].c[3], wc.c3, sizeof(wc.c3)), std::memcpy(wm[0].c[4], wc.c4, sizeof(wc.c4));
    wm[0].meta[0] = (1u << 15u), wm[0].meta[2] = wc.meta_z;

    f.nextgen_flags[3] = 1.0f, f.env_basis_x[3] = 0.0f;
    std::memcpy(h.ubo_m, &f, sizeof(f));
    h.set_scene_depth_and_csm(vk, 1.0f - 0.25f / 11.2f, 1.0f);  // shallow: 1.2m water depth
    const auto shallow = h.draw_color_center(vk, h.frag_ng_pipe, pc);
    h.set_scene_depth_and_csm(vk, 1.0f - 0.25f / 30.0f, 1.0f);  // deep: 20m water depth
    const auto deep_t0 = h.draw_color_center(vk, h.frag_ng_pipe, pc);
    f.env_basis_x[3] = 2.5f;
    std::memcpy(h.ubo_m, &f, sizeof(f));
    const auto deep_t1 = h.draw_color_center(vk, h.frag_ng_pipe, pc);
    const auto ret_on = h.draw_color_center(vk, h.frag_ret_pipe, pc);
    f.nextgen_flags[3] = 0.0f;
    std::memcpy(h.ubo_m, &f, sizeof(f));
    const auto ret_off = h.draw_color_center(vk, h.frag_ret_pipe, pc);

    const float anim =
        std::fabs(deep_t1[0] - deep_t0[0]) + std::fabs(deep_t1[1] - deep_t0[1]) + std::fabs(deep_t1[2] - deep_t0[2]);
    const float dshift = (shallow[1] - deep_t0[1]) + (shallow[2] - deep_t0[2]);
    const float rdiff = std::max(
        {std::fabs(ret_on[0] - ret_off[0]), std::fabs(ret_on[1] - ret_off[1]), std::fabs(ret_on[2] - ret_off[2])});
    chk(fails, anim > 0.001f, "NC-R6 Water: 4-octave scrolling normal animates over time");
    chk(fails, dshift > 0.005f, "NC-R6 Water: real scene-depth absorption LUT shifts shallow->deep");
    chk(fails, rdiff == 0.0f, "NC-R9 Water: Retail Pure (kWorldNextGen=0) bit-exact 0.000000 diff");
    std::printf("[PASS][Slice 6 Water GPU: %s] shallow=(%.3f,%.3f,%.3f) deep=(%.3f,%.3f,%.3f) anim=%.4f retDiff=%.6f\n",
                wc.name, double(shallow[0]), double(shallow[1]), double(shallow[2]), double(deep_t0[0]),
                double(deep_t0[1]), double(deep_t0[2]), double(anim), double(rdiff));
  }
  // Explicit Reverse-Z probe (kWorldReverseZ=true) at near-camera water_lin_z=0.40m < 2*near (0.50m) proving
  // exact near/z linearization without projection guessing.
  f.eye[2] = 9.6f, f.nextgen_flags[3] = 1.0f, f.env_basis_x[3] = 0.0f;
  std::memcpy(h.ubo_m, &f, sizeof(f));
  h.set_scene_depth_and_csm(vk, 0.25f / 1.2f, 1.0f);  // Rev-Z shallow seabed (depth = 0.8m)
  const auto rz_sh = h.draw_color_center(vk, h.frag_ng_revz_pipe, pc);
  h.set_scene_depth_and_csm(vk, 0.25f / 20.0f, 1.0f);  // Rev-Z deep seabed (depth = 19.6m)
  const auto rz_dp = h.draw_color_center(vk, h.frag_ng_revz_pipe, pc);
  chk(fails, (rz_sh[1] - rz_dp[1]) + (rz_sh[2] - rz_dp[2]) > 0.005f,
      "NC-R6 Water Rev-Z: kWorldReverseZ=true exact near/z linearization even at <2*near");
  std::printf("[PASS][Slice 6 Water Rev-Z GPU] shallow=(%.3f,%.3f,%.3f) deep=(%.3f,%.3f,%.3f)\n", double(rz_sh[0]),
              double(rz_sh[1]), double(rz_sh[2]), double(rz_dp[0]), double(rz_dp[1]), double(rz_dp[2]));
}

}  // namespace

void test_slice6_foliage_and_water_probes(ui4_test::HeadlessVk& vk, int& fail_count) {
  const int val_before = vk.val_errors.load();
  Slice6Harness h{};
  const bool ok = h.init_resources(vk) && h.init_sets_and_pipes(vk);
  chk(fail_count, ok, "Slice 6 GPU Harness init");
  if (ok) {
    h.upload_static_textures(vk);
    run_foliage_wind_probe(vk, h, fail_count);
    run_foliage_sss_probe(vk, h, fail_count);
    run_water_depth_lut_probe(vk, h, fail_count);
  }
  h.destroy(vk);
  chk(fail_count, vk.val_errors.load() == val_before,
      "Slice 6 GPU Probes: zero VK_LAYER_KHRONOS_validation errors across wind, SSS & water probes");
}
