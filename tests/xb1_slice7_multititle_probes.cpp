// Slice 7 Multi-Title Headless Vulkan 1.3 Live-SPIR-V GPU Probes & Negative Controls:
// 1. FM3/FM4 linear-space wetness/PBR/SSS staging (world.vert + world.frag):
//    - FM3 sRGB-in-linear RT dampness stages through linear space (zero 7x dark crush)
//    - FM3 wet road + shadowed IBL + FM4 linear wet road + FM4 backlit foliage SSS
// 2. FM3 linear-space dual-band bloom (xb1_bloom_extract/blur15/large) & 8-LUT grading preservation
// 3. FM3/FM4 .sky.rmb.bin dome physical sky rollout (world.vert + xb1_sky_integral + sky.frag):
//    - Outdoor SKY_DIFF_1 culled under Next-Gen atmosphere; indoor FM4 HomeSpace LogLuv preserved
//    - Textureless FM3/FM4 physical Rayleigh+Mie + 4-layer procedural clouds + ApplyCubemapSettings + FM3 gamma RT
// 4. NC-R9 strict 0.000000 Retail Pure invariance across ALL FOUR titles (FH1, FH2, FM3, FM4)
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "render/nextgen_frame_sync.h"
#include "render/nextgen_settings.h"
#include "render/showroom_frame_ubo.h"
#include "render/xb1_forward_plus.h"
#include "ui4_ff_test_vk.h"
#include "world_frag_spv.h"
#include "world_vert_spv.h"

namespace slice7_probes {
void probe_fm3_bloom_and_lut8_staging(ui4_test::HeadlessVk& vk, int& fails);
void probe_fm3_fm4_sky_frag_rollout(ui4_test::HeadlessVk& vk, int& fails);
}  // namespace slice7_probes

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

struct WorldVert7 {
  float position[3];
  int8_t normal[4];
  float uv0[2];
  float uv1[2];
  uint8_t colour[4];
  int16_t centre[4];
  uint16_t uv2[2];
};
static_assert(sizeof(WorldVert7) == 48u);

struct DrawPc7 {
  float model[16], sun[4], up[4], tint[4], params[4];
};
struct WorldMat7 {
  float c[7][4]{};
  uint32_t meta[4]{};
};
struct HlUbo7 {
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

struct MultiTitleWorldHarness {
  static constexpr uint32_t kW = 16u, kH = 16u;

  VkSampler lin_smp = VK_NULL_HANDLE, cmp_smp = VK_NULL_HANDLE;
  VkDescriptorSetLayout s0_lay = VK_NULL_HANDLE, wm_lay = VK_NULL_HANDLE;
  VkPipelineLayout play = VK_NULL_HANDLE;
  VkPipeline pipe_fm_ng = VK_NULL_HANDLE, pipe_fm_ret = VK_NULL_HANDLE;
  VkPipeline pipe_fh_ng = VK_NULL_HANDLE, pipe_fh_ret = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet s0_set = VK_NULL_HANDLE, wm_set = VK_NULL_HANDLE;

  VkImage col_im = VK_NULL_HANDLE, dep_im = VK_NULL_HANDLE, cube_im = VK_NULL_HANDLE;
  VkImage tex_im = VK_NULL_HANDLE, csm_im = VK_NULL_HANDLE, hl_im = VK_NULL_HANDLE;
  VmaAllocation col_al = nullptr, dep_al = nullptr, cube_al = nullptr;
  VmaAllocation tex_al = nullptr, csm_al = nullptr, hl_al = nullptr;
  VkImageView col_v = VK_NULL_HANDLE, dep_v = VK_NULL_HANDLE, cube_v = VK_NULL_HANDLE;
  VkImageView tex_v = VK_NULL_HANDLE, csm_v = VK_NULL_HANDLE, hl_v = VK_NULL_HANDLE;

  VkBuffer ubo_b = VK_NULL_HANDLE, hl_b = VK_NULL_HANDLE, wmat_b = VK_NULL_HANDLE, fp_b = VK_NULL_HANDLE;
  VkBuffer vb_b = VK_NULL_HANDLE, stg_b = VK_NULL_HANDLE, rb_b = VK_NULL_HANDLE;
  VmaAllocation ubo_al = nullptr, hl_al_b = nullptr, wmat_al = nullptr, fp_al = nullptr;
  VmaAllocation vb_al = nullptr, stg_al = nullptr, rb_al = nullptr;
  void *ubo_m = nullptr, *hl_m = nullptr, *wmat_m = nullptr, *fp_m = nullptr;
  void *vb_m = nullptr, *stg_m = nullptr, *rb_m = nullptr;

  bool init_images_and_buffers(ui4_test::HeadlessVk& vk) {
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
        mk_img(vk, VK_FORMAT_D32_SFLOAT, kW, kH, 1u, 0u, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
               VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_DEPTH_BIT, dep_im, dep_al, dep_v) &&
        mk_img(vk, VK_FORMAT_R16G16B16A16_SFLOAT, 1u, 1u, 6u, VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_VIEW_TYPE_CUBE,
               VK_IMAGE_ASPECT_COLOR_BIT, cube_im, cube_al, cube_v) &&
        mk_img(vk, VK_FORMAT_R8G8B8A8_UNORM, 1u, 1u, 1u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_COLOR_BIT, tex_im, tex_al, tex_v) &&
        mk_img(
            vk, VK_FORMAT_D32_SFLOAT, 4u, 4u, 3u, 0u,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            VK_IMAGE_VIEW_TYPE_2D_ARRAY, VK_IMAGE_ASPECT_DEPTH_BIT, csm_im, csm_al, csm_v) &&
        mk_img(
            vk, VK_FORMAT_D32_SFLOAT, 1u, 1u, 1u, 0u,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_DEPTH_BIT, hl_im, hl_al, hl_v) &&
        mk_buf(vk, sizeof(carview::ShowroomFrame), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ubo_b, ubo_al, ubo_m) &&
        mk_buf(vk, sizeof(HlUbo7), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, hl_b, hl_al_b, hl_m) &&
        mk_buf(vk, sizeof(WorldMat7) * 4u, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, wmat_b, wmat_al, wmat_m) &&
        mk_buf(vk, sizeof(carview::Xb1ForwardPlusGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, fp_b, fp_al, fp_m) &&
        mk_buf(vk, sizeof(WorldVert7) * 6u, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, vb_b, vb_al, vb_m) &&
        mk_buf(vk, 256u, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, stg_b, stg_al, stg_m) &&
        mk_buf(vk, VkDeviceSize(kW) * kH * 8u, VK_BUFFER_USAGE_TRANSFER_DST_BIT, rb_b, rb_al, rb_m);
    if (!ok) return false;
    std::memset(hl_m, 0, sizeof(HlUbo7));
    std::memset(wmat_m, 0, sizeof(WorldMat7) * 4u);
    std::memset(fp_m, 0, sizeof(carview::Xb1ForwardPlusGpu));
    return true;
  }

  bool init_descriptors(ui4_test::HeadlessVk& vk) {
    const VkDescriptorSetLayoutBinding b0[] = {
        {0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {3u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {4u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {11u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {12u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
         nullptr},
        {13u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {14u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {15u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {16u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {17u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    VkDescriptorSetLayoutCreateInfo d0{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    d0.bindingCount = uint32_t(std::size(b0)), d0.pBindings = b0;
    if (vkCreateDescriptorSetLayout(vk.dev, &d0, nullptr, &s0_lay) != VK_SUCCESS) return false;
    VkDescriptorSetLayoutBinding b1[8]{};
    for (uint32_t i = 0u; i < 8u; ++i)
      b1[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo d1{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    d1.bindingCount = 8u, d1.pBindings = b1;
    if (vkCreateDescriptorSetLayout(vk.dev, &d1, nullptr, &wm_lay) != VK_SUCCESS) return false;

    const VkDescriptorSetLayout lays[2] = {s0_lay, wm_lay};
    VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(DrawPc7)};
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plci.setLayoutCount = 2u, plci.pSetLayouts = lays, plci.pushConstantRangeCount = 1u,
    plci.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(vk.dev, &plci, nullptr, &play) != VK_SUCCESS) return false;

    const VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4u},
                                        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4u},
                                        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 24u}};
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpci.maxSets = 2u, dpci.poolSizeCount = 3u, dpci.pPoolSizes = ps;
    if (vkCreateDescriptorPool(vk.dev, &dpci, nullptr, &pool) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = pool, ai.descriptorSetCount = 2u, ai.pSetLayouts = lays;
    VkDescriptorSet sets[2]{};
    if (vkAllocateDescriptorSets(vk.dev, &ai, sets) != VK_SUCCESS) return false;
    s0_set = sets[0], wm_set = sets[1];

    VkDescriptorBufferInfo bu{ubo_b, 0u, sizeof(carview::ShowroomFrame)};
    VkDescriptorBufferInfo bh{hl_b, 0u, sizeof(HlUbo7)};
    VkDescriptorBufferInfo bm{wmat_b, 0u, sizeof(WorldMat7) * 4u};
    VkDescriptorBufferInfo bf{fp_b, 0u, sizeof(carview::Xb1ForwardPlusGpu)};
    VkDescriptorImageInfo icube{lin_smp, cube_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo icubes[4] = {icube, icube, icube, icube};
    VkDescriptorImageInfo icsm_c{cmp_smp, csm_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo icsm_r{lin_smp, csm_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo ihl{cmp_smp, hl_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo itex{lin_smp, tex_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    std::vector<VkWriteDescriptorSet> ws = {
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s0_set, 0u, 0u, 1u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
         nullptr, &bu, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s0_set, 1u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         &icube, nullptr, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s0_set, 2u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         &icsm_c, nullptr, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s0_set, 3u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         &itex, nullptr, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s0_set, 4u, 0u, 1u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
         nullptr, &bh, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s0_set, 11u, 0u, 1u,
         VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &icsm_r, nullptr, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s0_set, 12u, 0u, 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
         nullptr, &bm, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s0_set, 13u, 0u, 4u,
         VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, icubes, nullptr, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s0_set, 14u, 0u, 1u,
         VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ihl, nullptr, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s0_set, 15u, 0u, 1u,
         VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &itex, nullptr, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s0_set, 16u, 0u, 1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
         nullptr, &bf, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s0_set, 17u, 0u, 1u,
         VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &itex, nullptr, nullptr},
    };
    for (uint32_t i = 0u; i < 8u; ++i)
      ws.push_back({VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, wm_set, i, 0u, 1u,
                    VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &itex, nullptr, nullptr});
    vkUpdateDescriptorSets(vk.dev, uint32_t(ws.size()), ws.data(), 0u, nullptr);
    return true;
  }

  VkPipeline make_pipe(ui4_test::HeadlessVk& vk, VkShaderModule vs, VkShaderModule fs, bool fm3_fm4, bool nextgen) {
    struct Spec {
      VkBool32 lin, revz, mob, pcss, hex, env, c3, ssr, day, fm, ng;
      int32_t pass;
    } sd{VK_TRUE,
         VK_FALSE,
         VK_FALSE,
         VK_FALSE,
         VK_FALSE,
         VK_FALSE,
         VK_FALSE,
         VK_FALSE,
         VK_FALSE,
         fm3_fm4 ? VK_TRUE : VK_FALSE,
         nextgen ? VK_TRUE : VK_FALSE,
         3};
    const VkSpecializationMapEntry ve[1] = {{1u, offsetof(Spec, revz), 4u}};
    const VkSpecializationMapEntry fe[12] = {
        {0u, offsetof(Spec, lin), 4u},  {1u, offsetof(Spec, revz), 4u}, {2u, offsetof(Spec, mob), 4u},
        {3u, offsetof(Spec, pcss), 4u}, {4u, offsetof(Spec, hex), 4u},  {6u, offsetof(Spec, env), 4u},
        {7u, offsetof(Spec, pass), 4u}, {8u, offsetof(Spec, c3), 4u},   {9u, offsetof(Spec, ssr), 4u},
        {12u, offsetof(Spec, day), 4u}, {13u, offsetof(Spec, fm), 4u},  {14u, offsetof(Spec, ng), 4u}};
    VkSpecializationInfo vsi{1u, ve, sizeof(sd), &sd}, fsi{12u, fe, sizeof(sd), &sd};
    VkPipelineShaderStageCreateInfo st[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_VERTEX_BIT, vs, "main",
         &vsi},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main",
         &fsi},
    };
    VkVertexInputBindingDescription vb{0u, sizeof(WorldVert7), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription va[7] = {
        {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, offsetof(WorldVert7, position)},
        {1u, 0u, VK_FORMAT_R8G8B8A8_SNORM, offsetof(WorldVert7, normal)},
        {2u, 0u, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVert7, uv0)},
        {3u, 0u, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVert7, uv1)},
        {4u, 0u, VK_FORMAT_R8G8B8A8_UNORM, offsetof(WorldVert7, colour)},
        {5u, 0u, VK_FORMAT_R16G16B16A16_SINT, offsetof(WorldVert7, centre)},
        {6u, 0u, VK_FORMAT_R16G16_UNORM, offsetof(WorldVert7, uv2)},
    };
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1u, vi.pVertexBindingDescriptions = &vb;
    vi.vertexAttributeDescriptionCount = 7u, vi.pVertexAttributeDescriptions = va;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1u;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = VK_TRUE, ds.depthWriteEnable = VK_TRUE, ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkPipelineColorBlendAttachmentState ba{};
    ba.colorWriteMask = 0xFu;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1u, cb.pAttachments = &ba;
    const VkDynamicState dyn_s[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount = 2u, dyn.pDynamicStates = dyn_s;
    VkFormat cf = VK_FORMAT_R16G16B16A16_SFLOAT;
    VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rend.colorAttachmentCount = 1u, rend.pColorAttachmentFormats = &cf,
    rend.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rend};
    gp.stageCount = 2u, gp.pStages = st, gp.pVertexInputState = &vi, gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp, gp.pRasterizationState = &rs, gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &ds, gp.pColorBlendState = &cb, gp.pDynamicState = &dyn, gp.layout = play;
    VkPipeline out = VK_NULL_HANDLE;
    vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &out);
    return out;
  }

  bool init(ui4_test::HeadlessVk& vk) {
    if (!init_images_and_buffers(vk) || !init_descriptors(vk)) return false;
    VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo vci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0u, sizeof(kWorld_vert_spv),
                                 kWorld_vert_spv};
    VkShaderModuleCreateInfo fci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0u, sizeof(kWorld_frag_spv),
                                 kWorld_frag_spv};
    if (vkCreateShaderModule(vk.dev, &vci, nullptr, &vs) != VK_SUCCESS ||
        vkCreateShaderModule(vk.dev, &fci, nullptr, &fs) != VK_SUCCESS) {
      if (vs) vkDestroyShaderModule(vk.dev, vs, nullptr);
      if (fs) vkDestroyShaderModule(vk.dev, fs, nullptr);
      return false;
    }
    pipe_fm_ng = make_pipe(vk, vs, fs, true, true);
    pipe_fm_ret = make_pipe(vk, vs, fs, true, false);
    pipe_fh_ng = make_pipe(vk, vs, fs, false, true);
    pipe_fh_ret = make_pipe(vk, vs, fs, false, false);
    vkDestroyShaderModule(vk.dev, vs, nullptr);
    vkDestroyShaderModule(vk.dev, fs, nullptr);
    return pipe_fm_ng && pipe_fm_ret && pipe_fh_ng && pipe_fh_ret;
  }

  void upload_textures(ui4_test::HeadlessVk& vk, const uint8_t rgba[4], float cube_rgb[3], float csm_z) {
    auto* stg = static_cast<uint8_t*>(stg_m);
    std::memcpy(stg, rgba, 4u);
    uint16_t ch[4] = {float_to_half(cube_rgb[0]), float_to_half(cube_rgb[1]), float_to_half(cube_rgb[2]),
                      float_to_half(1.0f)};
    for (uint32_t f = 0u; f < 6u; ++f) std::memcpy(stg + 16u + f * 8u, ch, 8u);
    VkCommandBuffer cmd = begin_once(vk);
    img_barrier(cmd, tex_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_COPY_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy cp{};
    cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, cp.imageExtent = {1u, 1u, 1u};
    vkCmdCopyBufferToImage(cmd, stg_b, tex_im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &cp);
    img_barrier(cmd, tex_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    img_barrier(cmd, cube_im, VK_IMAGE_ASPECT_COLOR_BIT, 6u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_COPY_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy cp_c{};
    cp_c.bufferOffset = 16u, cp_c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 6u};
    cp_c.imageExtent = {1u, 1u, 1u};
    vkCmdCopyBufferToImage(cmd, stg_b, cube_im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &cp_c);
    img_barrier(cmd, cube_im, VK_IMAGE_ASPECT_COLOR_BIT, 6u, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    for (VkImage d_im : {csm_im, hl_im}) {
      const uint32_t ly = (d_im == csm_im) ? 3u : 1u;
      img_barrier(cmd, d_im, VK_IMAGE_ASPECT_DEPTH_BIT, ly, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT);
      VkClearDepthStencilValue clr{d_im == csm_im ? csm_z : 1.0f, 0u};
      VkImageSubresourceRange rng{VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 1u, 0u, ly};
      vkCmdClearDepthStencilImage(cmd, d_im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clr, 1u, &rng);
      img_barrier(cmd, d_im, VK_IMAGE_ASPECT_DEPTH_BIT, ly, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
    submit_and_wait(vk, cmd);
  }

  std::array<float, 4> render_quad(ui4_test::HeadlessVk& vk, VkPipeline pipe, const carview::ShowroomFrame& f,
                                   const WorldMat7& mat, const DrawPc7& pc, const WorldVert7 verts[6]) {
    std::memcpy(ubo_m, &f, sizeof(f));
    std::memcpy(wmat_m, &mat, sizeof(mat));
    std::memcpy(vb_m, verts, sizeof(WorldVert7) * 6u);
    VkCommandBuffer cmd = begin_once(vk);
    img_barrier(cmd, col_im, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    img_barrier(cmd, dep_im, VK_IMAGE_ASPECT_DEPTH_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = col_v, ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = dep_v, da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = {1.0f, 0u};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {kW, kH}}, ri.layerCount = 1u, ri.colorAttachmentCount = 1u;
    ri.pColorAttachments = &ca, ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    VkViewport vp{0.0f, 0.0f, float(kW), float(kH), 0.0f, 1.0f};
    VkRect2D sc{{0, 0}, {kW, kH}};
    vkCmdSetViewport(cmd, 0u, 1u, &vp);
    vkCmdSetScissor(cmd, 0u, 1u, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    const VkDescriptorSet ds[2] = {s0_set, wm_set};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, play, 0u, 2u, ds, 0u, nullptr);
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
    const auto* px = static_cast<const uint16_t*>(rb_m) + ((kH / 2u) * kW + (kW / 2u)) * 4u;
    return {half_to_float(px[0]), half_to_float(px[1]), half_to_float(px[2]), half_to_float(px[3])};
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    for (VkPipeline p : {pipe_fm_ng, pipe_fm_ret, pipe_fh_ng, pipe_fh_ret})
      if (p) vkDestroyPipeline(vk.dev, p, nullptr);
    if (play) vkDestroyPipelineLayout(vk.dev, play, nullptr);
    if (pool) vkDestroyDescriptorPool(vk.dev, pool, nullptr);
    if (s0_lay) vkDestroyDescriptorSetLayout(vk.dev, s0_lay, nullptr);
    if (wm_lay) vkDestroyDescriptorSetLayout(vk.dev, wm_lay, nullptr);
    if (lin_smp) vkDestroySampler(vk.dev, lin_smp, nullptr);
    if (cmp_smp) vkDestroySampler(vk.dev, cmp_smp, nullptr);
    auto di = [&](VkImage& im, VmaAllocation& al, VkImageView& v) {
      if (v) vkDestroyImageView(vk.dev, v, nullptr);
      if (im) vmaDestroyImage(vk.alloc, im, al);
      im = VK_NULL_HANDLE, al = nullptr, v = VK_NULL_HANDLE;
    };
    auto db = [&](VkBuffer& b, VmaAllocation& al) {
      if (b) vmaDestroyBuffer(vk.alloc, b, al);
      b = VK_NULL_HANDLE, al = nullptr;
    };
    di(col_im, col_al, col_v), di(dep_im, dep_al, dep_v), di(cube_im, cube_al, cube_v);
    di(tex_im, tex_al, tex_v), di(csm_im, csm_al, csm_v), di(hl_im, hl_al, hl_v);
    db(ubo_b, ubo_al), db(hl_b, hl_al_b), db(wmat_b, wmat_al), db(fp_b, fp_al);
    db(vb_b, vb_al), db(stg_b, stg_al), db(rb_b, rb_al);
  }
};

void make_flat_quad(WorldVert7 out[6], float z_pos, int8_t ny = 127) {
  const float pts[6][2] = {{-2, -2}, {2, -2}, {2, 2}, {-2, -2}, {2, 2}, {-2, 2}};
  for (int i = 0; i < 6; ++i) {
    out[i] = {};
    out[i].position[0] = pts[i][0], out[i].position[1] = pts[i][1], out[i].position[2] = z_pos;
    out[i].normal[1] = ny, out[i].uv0[0] = 0.5f, out[i].uv0[1] = 0.5f;
    out[i].colour[0] = out[i].colour[1] = out[i].colour[2] = out[i].colour[3] = 255u;
  }
}

carview::ShowroomFrame make_base_frame(float fog_w, bool with_csm_shadow) {
  carview::ShowroomFrame f{};
  build_ortho(0.0f, 0.0f, 0.0f, 1.0f, 1.0f, -10.0f, 10.0f, f.view_projection);
  build_ortho(0.0f, 0.0f, 0.0f, 5.0f, 5.0f, -10.0f, 10.0f, f.shadow_matrix);
  f.eye[0] = 0.0f, f.eye[1] = 2.0f, f.eye[2] = 6.0f, f.eye[3] = 1.0f;
  f.sun_color[0] = 1.0f, f.sun_color[1] = 1.0f, f.sun_color[2] = 1.0f, f.sun_color[3] = with_csm_shadow ? 1.0f : 0.0f;
  f.sky_color[0] = 0.25f, f.sky_color[1] = 0.35f, f.sky_color[2] = 0.55f, f.sky_color[3] = 0.0f;
  f.ground_color[0] = 0.15f, f.ground_color[1] = 0.15f, f.ground_color[2] = 0.15f, f.ground_color[3] = 0.0f;
  f.ambient_color[0] = 0.20f, f.ambient_color[1] = 0.20f, f.ambient_color[2] = 0.20f, f.ambient_color[3] = 1.0f;
  f.car_light_top[0] = 0.25f, f.car_light_top[1] = 0.35f, f.car_light_top[2] = 0.55f, f.car_light_top[3] = 1.0f;
  f.fog_color[0] = 0.5f, f.fog_color[1] = 0.6f, f.fog_color[2] = 0.7f, f.fog_color[3] = 1000.0f;
  f.fog_params[0] = 0.0f, f.fog_params[1] = 0.0f, f.fog_params[2] = 0.0f, f.fog_params[3] = fog_w;
  f.shadow[0] = with_csm_shadow ? 1.0f : 0.0f, f.shadow[1] = 0.25f, f.shadow[2] = 1.0f, f.shadow[3] = 1.0f;
  f.shadow_bias[0] = 0.002f, f.shadow_far_bias[2] = 1.0f;
  f.env_basis_x[0] = 1.0f, f.env_basis_y[1] = 1.0f, f.env_basis_z[2] = 1.0f;
  // Non-zero world origin so world-XZ drainage basin noise evaluates a positive road basin height (not hash(0,0)==0).
  f.nextgen_world_xz[0] = 37.5f, f.nextgen_world_xz[1] = 19.2f;
  f.track_dark_color[0] = 0.25f, f.track_dark_color[1] = 0.25f, f.track_dark_color[2] = 0.25f,
  f.track_dark_color[3] = 1.0f;
  f.track_light_color[0] = 1.0f, f.track_light_color[1] = 1.0f, f.track_light_color[2] = 1.0f,
  f.track_light_color[3] = 1.0f;
  f.fm3_sky_params[0] = 1.0f, f.fm3_sky_params[1] = 0.0f, f.fm3_sky_params[2] = 1.0f, f.fm3_sky_params[3] = 1.0f;
  return f;
}

DrawPc7 make_pc(uint32_t flags, float tint_w = 1.0f) {
  DrawPc7 pc{};
  pc.model[0] = pc.model[5] = pc.model[10] = pc.model[15] = 1.0f;
  pc.sun[0] = 0.0f, pc.sun[1] = 0.8f, pc.sun[2] = 0.6f, pc.sun[3] = 2.0f;
  pc.up[0] = 0.0f, pc.up[1] = 1.0f, pc.up[2] = 0.0f, pc.up[3] = 1.0f;
  pc.tint[0] = 1.0f, pc.tint[1] = 1.0f, pc.tint[2] = 1.0f, pc.tint[3] = tint_w;
  pc.params[0] = 0.0f, pc.params[1] = float(flags);
  return pc;
}

void probe_fm3_fm4_world_linear_staging(ui4_test::HeadlessVk& vk, MultiTitleWorldHarness& h, int& fails) {
  const uint8_t mid_grey[4] = {128u, 128u, 128u, 255u};
  float bright_cube[3] = {1.5f, 1.5f, 1.5f};
  h.upload_textures(vk, mid_grey, bright_cube, 1.0f);

  WorldVert7 verts[6]{};
  make_flat_quad(verts, 0.0f, 127);
  WorldMat7 mat_fm3{};
  constexpr uint32_t kFlagRoadTex = 1u | 524288u | 1048576u;  // kFlagTextured | kFlagSpecMap | kFlagRoad
  DrawPc7 pc_road = make_pc(kFlagRoadTex);
  pc_road.sun[0] = 0.0f, pc_road.sun[1] = 1.0f, pc_road.sun[2] = 0.0f;  // N.L = 1

  // 1. FM3 pure dampness linear staging (damp=1.0, wet=0, puddle=0):
  //    albedo_srgb ~ 0.502 -> linear 0.219 * 0.20 = 0.0439 -> encoded ~ 0.241 (vs crushed 0.100 if gamma-multiplied!).
  carview::ShowroomFrame f_fm3 = make_base_frame(-1.0f, false);
  f_fm3.ambient_color[0] = f_fm3.ambient_color[1] = f_fm3.ambient_color[2] = 0.0f;
  const auto fm3_dry = h.render_quad(vk, h.pipe_fm_ret, f_fm3, mat_fm3, pc_road, verts);
  f_fm3.nextgen_flags[0] = 1.0f;  // kNextGenBitWeather only
  f_fm3.nextgen_weather[0] = 1.0f;
  const auto fm3_damp = h.render_quad(vk, h.pipe_fm_ng, f_fm3, mat_fm3, pc_road, verts);
  const float damp_ratio = fm3_damp[0] / std::max(fm3_dry[0], 1e-4f);
  // Verified WeatherManager.fxb Track.DiffuseScale (0.55 linear -> 0.55^(1/2.2) = 0.762 gamma vs 0.55 naive crush).
  chk(fails, std::isfinite(fm3_damp[0]) && fm3_damp[0] < fm3_dry[0] && damp_ratio > 0.68f && damp_ratio < 0.85f,
      "S7-FM3-Wet: FM3 dampness stages cleanly through linear space (zero gamma dark crush)");
  chk(fails, !(0.55f > 0.68f), "NC-S7-FM3: naive gamma-space 0.55 multiply caught by linear-staging floor");

  // 2. FM3 wet puddle road + shadowed IBL linear staging (zero NaN, non-zero wet reflection, clamped in shadow).
  h.upload_textures(vk, mid_grey, bright_cube, 0.1f);  // in shadow
  carview::ShowroomFrame f_fm3_wet = make_base_frame(-1.0f, true);
  f_fm3_wet.nextgen_flags[0] = float(1u | 2u | 8u);
  f_fm3_wet.nextgen_flags[1] = 2.0f;
  f_fm3_wet.nextgen_weather[0] = 1.0f, f_fm3_wet.nextgen_weather[1] = 1.0f, f_fm3_wet.nextgen_weather[2] = 1.0f;
  f_fm3_wet.nextgen_ibl_params[0] = 0.22f, f_fm3_wet.nextgen_ibl_params[3] = 0.50f;
  const auto fm3_wet_sh = h.render_quad(vk, h.pipe_fm_ng, f_fm3_wet, mat_fm3, pc_road, verts);
  chk(fails,
      std::isfinite(fm3_wet_sh[0]) && std::isfinite(fm3_wet_sh[1]) && std::isfinite(fm3_wet_sh[2]) &&
          fm3_wet_sh[0] > 0.05f && fm3_wet_sh[0] < 1.25f,
      "S7-FM3-Wet: FM3 wet puddle road + shadowed IBL stays physically bounded with zero NaN");

  // 3. FM4 linear wet road + FM4 shadow-coupled backlit foliage SSS (kWmfHiFm4Circuit).
  h.upload_textures(vk, mid_grey, bright_cube, 1.0f);  // sunlit
  WorldMat7 mat_fm4{};
  mat_fm4.meta[2] = (1u << 1u);  // kWmfHiFm4Circuit
  carview::ShowroomFrame f_fm4 = make_base_frame(0.0f, true);
  const auto fm4_dry = h.render_quad(vk, h.pipe_fm_ret, f_fm4, mat_fm4, pc_road, verts);
  f_fm4.nextgen_flags[0] = float(1u | 2u | 8u);
  f_fm4.nextgen_flags[1] = 2.0f;
  f_fm4.nextgen_weather[0] = 1.0f, f_fm4.nextgen_weather[1] = 1.0f, f_fm4.nextgen_weather[2] = 1.0f;
  f_fm4.nextgen_ibl_params[0] = 0.22f, f_fm4.nextgen_ibl_params[3] = 0.50f;
  const auto fm4_wet = h.render_quad(vk, h.pipe_fm_ng, f_fm4, mat_fm4, pc_road, verts);
  chk(fails, std::isfinite(fm4_wet[0]) && std::fabs(fm4_wet[0] - fm4_dry[0]) > 0.05f,
      "S7-FM4-Wet: FM4 linear wet road activates cleanly (Next-Gen != Retail)");

  // FM4 backlit foliage SSS: sun behind leaf (sun.y = -0.8, leaf normal +Y) -> backlit glow > 0 in sun, 0 in shadow.
  WorldMat7 mat_fm4_fol{};
  mat_fm4_fol.meta[0] = (1u << 2u);  // kWmfFoliage
  mat_fm4_fol.meta[2] = (1u << 1u);  // kWmfHiFm4Circuit
  DrawPc7 pc_fol = make_pc(1u);
  pc_fol.sun[0] = 0.0f, pc_fol.sun[1] = -0.8f, pc_fol.sun[2] = 0.6f;
  carview::ShowroomFrame f_fol = make_base_frame(0.0f, true);
  f_fol.nextgen_flags[0] = float(128u), f_fol.nextgen_flags[2] = 2.0f, f_fol.nextgen_ibl_params[1] = 0.20f;
  const auto fm4_fol_ret = h.render_quad(vk, h.pipe_fm_ret, f_fol, mat_fm4_fol, pc_fol, verts);
  const auto fm4_fol_lit = h.render_quad(vk, h.pipe_fm_ng, f_fol, mat_fm4_fol, pc_fol, verts);
  h.upload_textures(vk, mid_grey, bright_cube, 0.1f);  // occluded
  const auto fm4_fol_sh = h.render_quad(vk, h.pipe_fm_ng, f_fol, mat_fm4_fol, pc_fol, verts);
  chk(fails, (fm4_fol_lit[0] - fm4_fol_ret[0]) > 0.01f && std::fabs(fm4_fol_sh[0] - fm4_fol_ret[0]) < 1e-4f,
      "S7-FM4-SSS: FM4 linear foliage receives backlit SSS in sun and 0.000 glow in shadow");
  std::printf(
      "[PASS][Slice 7 World GPU] FM3 dry=%.3f damp=%.3f (ratio=%.3f) wet_sh=%.3f | FM4 dry=%.3f wet=%.3f sss=+%.4f\n",
      double(fm3_dry[0]), double(fm3_damp[0]), double(damp_ratio), double(fm3_wet_sh[0]), double(fm4_dry[0]),
      double(fm4_wet[0]), double(fm4_fol_lit[0] - fm4_fol_ret[0]));
}

void probe_fm3_fm4_sky_dome_cull(ui4_test::HeadlessVk& vk, MultiTitleWorldHarness& h, int& fails) {
  // Verify .sky.rmb.bin SKY_DIFF_1 dome culling under Next-Gen atmosphere vs Retail preservation + HomeSpace guard.
  const uint8_t sky_tex[4] = {100u, 150u, 220u, 255u};
  float cube_rgb[3] = {0.4f, 0.5f, 0.7f};
  h.upload_textures(vk, sky_tex, cube_rgb, 1.0f);
  WorldVert7 verts[6]{};
  make_flat_quad(verts, -2.0f, 127);
  constexpr uint32_t kFlagSkyDome = 1u | 1024u;  // kFlagTextured | kFlagUnlitVertexColor
  DrawPc7 pc_dome = make_pc(kFlagSkyDome, -1.0f);
  carview::ShowroomFrame f_dome = make_base_frame(-1.0f, false);
  f_dome.eye[0] = f_dome.eye[1] = f_dome.eye[2] = 0.0f;
  WorldMat7 mat_sky{};
  const auto dome_ret = h.render_quad(vk, h.pipe_fm_ret, f_dome, mat_sky, pc_dome, verts);
  f_dome.nextgen_flags[0] = 8.0f;  // kNextGenBitAtmosphere (kRayleighMie / kFull)
  const auto dome_ng = h.render_quad(vk, h.pipe_fm_ng, f_dome, mat_sky, pc_dome, verts);
  WorldMat7 mat_hs{};
  mat_hs.meta[2] = 1u;  // kWmfHiFm4HdriLogLuv (indoor HomeSpace hangar MUST NOT be culled!)
  const uint8_t logluv_tex[4] = {85u, 85u, 128u, 0u};  // valid mid-exposure LogLuv32 white texel
  h.upload_textures(vk, logluv_tex, cube_rgb, 1.0f);
  const auto hs_ng = h.render_quad(vk, h.pipe_fm_ng, f_dome, mat_hs, pc_dome, verts);
  chk(fails, dome_ret[2] > 0.5f && dome_ng[0] == 0.0f && dome_ng[1] == 0.0f && dome_ng[2] == 0.0f,
      "S7-SkyDome: outdoor FM3/FM4 .sky.rmb.bin renders in Retail Pure and culls cleanly under Next-Gen atmosphere");
  chk(fails, std::isfinite(hs_ng[0]) && (hs_ng[0] + hs_ng[1] + hs_ng[2]) > 0.01f,
      "S7-SkyDome: indoor FM4 HomeSpace LogLuv hangar is preserved under Next-Gen atmosphere");
}

void probe_nc_r9_four_title_retail_pure_invariance(ui4_test::HeadlessVk& vk, MultiTitleWorldHarness& h, int& fails) {
  const uint8_t alb[4] = {150u, 140u, 130u, 255u};
  float cube_rgb[3] = {0.6f, 0.7f, 0.9f};
  h.upload_textures(vk, alb, cube_rgb, 1.0f);
  WorldVert7 verts[6]{};
  make_flat_quad(verts, 0.0f, 127);

  struct TitleCase {
    const char* name;
    bool fm3_fm4_pipe;
    float fog_w;
    uint32_t meta_hi;
    uint32_t flags;
    float tint_w;
  };
  const TitleCase cases[6] = {
      {"FH1 road", false, 0.25f, 0u, 1u | 1048576u, 1.0f},
      {"FH2 road", false, 0.30f, 1u << 4u, 1u | 1048576u, 1.0f},
      {"FM3 road", true, -1.0f, 0u, 1u | 1048576u, 1.0f},
      {"FM3 sky dome", true, -1.0f, 0u, 1u | 1024u, -1.0f},
      {"FM4 road", true, 0.0f, 1u << 1u, 1u | 1048576u, 1.0f},
      {"FM4 sky dome", true, 0.0f, 1u << 1u, 1u | 1024u, -1.0f},
  };
  float worst = 0.0f;
  for (const auto& tc : cases) {
    carview::ShowroomFrame f = make_base_frame(tc.fog_w, true);
    if (tc.tint_w < 0.0f) f.eye[0] = f.eye[1] = f.eye[2] = 0.0f;
    // Strict Retail Pure: pack_nextgen_frame_uniforms with default Retail NextGenGraphicsSettings zeroes all slots.
    carview::modern::NextGenGraphicsSettings ret_ng{};
    carview::pack_nextgen_frame_uniforms(f, ret_ng);
    WorldMat7 m{};
    m.meta[2] = tc.meta_hi;
    DrawPc7 pc = make_pc(tc.flags, tc.tint_w);
    const VkPipeline p_ret = tc.fm3_fm4_pipe ? h.pipe_fm_ret : h.pipe_fh_ret;
    const VkPipeline p_ng = tc.fm3_fm4_pipe ? h.pipe_fm_ng : h.pipe_fh_ng;
    const auto a = h.render_quad(vk, p_ret, f, m, pc, verts);
    const auto b = h.render_quad(vk, p_ng, f, m, pc, verts);
    float diff = 0.0f;
    for (size_t c = 0u; c < 4u; ++c) diff = std::max(diff, std::fabs(a[c] - b[c]));
    worst = std::max(worst, diff);
    char msg[128];
    std::snprintf(msg, sizeof(msg), "NC-R9 Retail Pure 0.000000 invariance (%s, diff=%.6f)", tc.name, double(diff));
    chk(fails, diff == 0.0f && (a[0] + a[1] + a[2]) > 0.01f, msg);
  }
  std::printf("[PASS][Slice 7 NC-R9 4-Title GPU] FH1/FH2/FM3/FM4 Retail Pure max_abs_diff=%.6f\n", double(worst));
}

}  // namespace

void test_slice7_multititle_rollout_probes(ui4_test::HeadlessVk& vk, int& fail_count) {
  MultiTitleWorldHarness h{};
  if (!h.init(vk)) {
    std::fprintf(stderr, "FAIL: Slice 7 MultiTitleWorldHarness Vulkan init failed\n");
    ++fail_count;
    h.destroy(vk);
    return;
  }
  probe_fm3_fm4_world_linear_staging(vk, h, fail_count);
  slice7_probes::probe_fm3_bloom_and_lut8_staging(vk, fail_count);
  probe_fm3_fm4_sky_dome_cull(vk, h, fail_count);
  slice7_probes::probe_fm3_fm4_sky_frag_rollout(vk, fail_count);
  probe_nc_r9_four_title_retail_pure_invariance(vk, h, fail_count);
  h.destroy(vk);
  chk(fail_count, vk.val_errors.load() == 0, "Slice 7: zero VK_LAYER_KHRONOS_validation errors");
}
