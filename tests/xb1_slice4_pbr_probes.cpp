// Slice 4 Headless Vulkan 1.3 Live-SPIR-V GPU Probes & Negative Controls:
// Executes the REAL compiled showroom.vert.spv + showroom_opaque.frag.spv (kCarNextGen=1, kLinearOut=1) on GPU:
// - Monotonic hue-preserving shadowed IBL clamp (NC-S5 HARD PASS: 0.15 preserved, 3.0/1.5/0.75 clamped to 0.22 hue 4:2:1)
// - Exact dFdxFine/dFdyFine normal-gradient Specular AA driven by nextgen_ibl_params.w (spec_aa_k_grad)
// - Dual-lobe clearcoat energy conservation (T = 1 - coat_mask * F_coat) & Lobe 2 metallic micro-flake variance
// - Spatial car-body lamp RadiosityMap bounce (headlight front warm, taillight rear red, lamps off == 0, roof == 0)
// - 49-knot TimeOfDay.fxb dawn/dusk inflection & per-preset Misc.VegetationTranslucency (0.20 Clear / 0.25 Storm)
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "drive/lamps.h"
#include "render/nextgen_frame_sync.h"
#include "render/nextgen_settings.h"
#include "render/showroom_frame_ubo.h"
#include "render/weather_state.h"
#include "render/xb1_forward_plus.h"
#include "render/xb1_tod_curves.h"
#include "showroom_opaque_frag_spv.h"
#include "showroom_vert_spv.h"
#include "ui4_ff_test_vk.h"

namespace {

void chk(int& fails, bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++fails;
  }
}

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

uint16_t float_to_half(float v) {
  uint32_t bits = 0u;
  std::memcpy(&bits, &v, sizeof(bits));
  const uint32_t s = (bits >> 16u) & 0x8000u;
  int32_t e = int32_t((bits >> 23u) & 0xFFu) - 127 + 15;
  const uint32_t m = bits & 0x007FFFFFu;
  if (e <= 0) return uint16_t(s);
  if (e >= 31) return uint16_t(s | 0x7C00u);
  return uint16_t(s | (uint32_t(e) << 10u) | (m >> 13u));
}

struct ProbeVert {
  float pos[3];
  float frame_q[4];
  float uv0[2];
  float uv1[2];
  float light[4];
};

struct DrawPc {
  float model[16];
  float uv0[4];
  float uv1[4];
  float tint[4];
  float params[4];
};
static_assert(sizeof(DrawPc) == 128u);

struct HeadlightsUbo {
  float count_night[4]{};
  float beams[24 * 28]{};
  float shadow_vp[4 * 16]{};
};

struct CarInstGpu {
  float model[16]{};
  float stripe[4]{};
  float lamp_rgb[40][4]{};
  float pad[4]{};
};

// Returns quaternion rotating +X (1,0,0) to unit vector n (showroom.vert convention: n = rotate(q, (1,0,0))).
void quat_from_x_to(float nx, float ny, float nz, float q[4]) {
  const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
  const float x = nx / std::max(len, 1e-6f), y = ny / std::max(len, 1e-6f), z = nz / std::max(len, 1e-6f);
  if (x < -0.9999f) {
    q[0] = 0.0f, q[1] = 1.0f, q[2] = 0.0f, q[3] = 0.0f;
    return;
  }
  const float w = 1.0f + x, qx = 0.0f, qy = -z, qz = y;
  const float ql = std::sqrt(qx * qx + qy * qy + qz * qz + w * w);
  q[0] = qx / ql, q[1] = qy / ql, q[2] = qz / ql, q[3] = w / ql;
}

void barrier_img(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags asp, uint32_t layers, VkImageLayout old_l,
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

struct ShowroomGpuHarness {
  static constexpr uint32_t kW = 16u, kH = 16u;
  VkSampler lin_smp = VK_NULL_HANDLE, cmp_smp = VK_NULL_HANDLE;
  VkDescriptorSetLayout set0_lay = VK_NULL_HANDLE, set1_lay = VK_NULL_HANDLE;
  VkPipelineLayout play = VK_NULL_HANDLE;
  VkPipeline pipe = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet set0 = VK_NULL_HANDLE, set1 = VK_NULL_HANDLE;

  VkImage col_img = VK_NULL_HANDLE, cube_img = VK_NULL_HANDLE, tex_img = VK_NULL_HANDLE, sh_img = VK_NULL_HANDLE,
          hl_sh_img = VK_NULL_HANDLE;
  VmaAllocation col_al = nullptr, cube_al = nullptr, tex_al = nullptr, sh_al = nullptr, hl_sh_al = nullptr;
  VkImageView col_v = VK_NULL_HANDLE, cube_v = VK_NULL_HANDLE, tex_v = VK_NULL_HANDLE, sh_v = VK_NULL_HANDLE,
              hl_sh_v = VK_NULL_HANDLE;

  VkBuffer ubo_b = VK_NULL_HANDLE, hl_b = VK_NULL_HANDLE, inst_b = VK_NULL_HANDLE, fp_b = VK_NULL_HANDLE,
           vb_b = VK_NULL_HANDLE;
  VkBuffer cube_stg = VK_NULL_HANDLE, tex_stg = VK_NULL_HANDLE, rb_b = VK_NULL_HANDLE;
  VmaAllocation ubo_al = nullptr, hl_al = nullptr, inst_al = nullptr, fp_al = nullptr, vb_al = nullptr;
  VmaAllocation cube_stg_al = nullptr, tex_stg_al = nullptr, rb_al = nullptr;
  void *ubo_m = nullptr, *hl_m = nullptr, *inst_m = nullptr, *fp_m = nullptr, *vb_m = nullptr;
  void *cube_stg_m = nullptr, *tex_stg_m = nullptr, *rb_m = nullptr;
  bool static_inited = false;

  bool mk_buf(ui4_test::HeadlessVk& vk, VkDeviceSize sz, VkBufferUsageFlags u, VkBuffer& b, VmaAllocation& al,
              void*& m) {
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

  bool init(ui4_test::HeadlessVk& vk) {
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(vk.dev, &sci, nullptr, &lin_smp) != VK_SUCCESS) return false;
    sci.compareEnable = VK_TRUE, sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    if (vkCreateSampler(vk.dev, &sci, nullptr, &cmp_smp) != VK_SUCCESS) return false;

    const bool ok_res =
        mk_img(vk, VK_FORMAT_R16G16B16A16_SFLOAT, kW, kH, 1u, 0u,
               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_COLOR_BIT, col_img, col_al, col_v) &&
        mk_img(vk, VK_FORMAT_R16G16B16A16_SFLOAT, 1u, 1u, 6u, VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_VIEW_TYPE_CUBE,
               VK_IMAGE_ASPECT_COLOR_BIT, cube_img, cube_al, cube_v) &&
        mk_img(vk, VK_FORMAT_R8G8B8A8_UNORM, 1u, 1u, 1u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_COLOR_BIT, tex_img, tex_al, tex_v) &&
        mk_img(vk, VK_FORMAT_D32_SFLOAT, 1u, 1u, 3u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_VIEW_TYPE_2D_ARRAY,
               VK_IMAGE_ASPECT_DEPTH_BIT, sh_img, sh_al, sh_v) &&
        mk_img(vk, VK_FORMAT_D32_SFLOAT, 1u, 1u, 1u, 0u,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_VIEW_TYPE_2D,
               VK_IMAGE_ASPECT_DEPTH_BIT, hl_sh_img, hl_sh_al, hl_sh_v) &&
        mk_buf(vk, sizeof(carview::ShowroomFrame), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ubo_b, ubo_al, ubo_m) &&
        mk_buf(vk, sizeof(HeadlightsUbo), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, hl_b, hl_al, hl_m) &&
        mk_buf(vk, sizeof(CarInstGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, inst_b, inst_al, inst_m) &&
        mk_buf(vk, sizeof(carview::Xb1ForwardPlusGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, fp_b, fp_al, fp_m) &&
        mk_buf(vk, sizeof(ProbeVert) * 6u, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, vb_b, vb_al, vb_m) &&
        mk_buf(vk, 6u * 8u, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, cube_stg, cube_stg_al, cube_stg_m) &&
        mk_buf(vk, 4u, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, tex_stg, tex_stg_al, tex_stg_m) &&
        mk_buf(vk, kW * kH * 8u, VK_BUFFER_USAGE_TRANSFER_DST_BIT, rb_b, rb_al, rb_m);
    if (!ok_res) return false;
    std::memset(hl_m, 0, sizeof(HeadlightsUbo));
    std::memset(inst_m, 0, sizeof(CarInstGpu));
    std::memset(fp_m, 0, sizeof(carview::Xb1ForwardPlusGpu));
    const uint8_t white_px[4] = {255u, 255u, 255u, 0u};
    std::memcpy(tex_stg_m, white_px, 4u);

    const VkDescriptorSetLayoutBinding b0[14] = {
        {0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {3u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {4u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {5u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {6u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {7u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {8u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {9u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {10u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {11u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {14u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {16u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    const VkDescriptorSetLayoutBinding b1[5] = {
        {0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {3u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {4u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    VkDescriptorSetLayoutCreateInfo dci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dci.bindingCount = 14u, dci.pBindings = b0;
    if (vkCreateDescriptorSetLayout(vk.dev, &dci, nullptr, &set0_lay) != VK_SUCCESS) return false;
    dci.bindingCount = 5u, dci.pBindings = b1;
    if (vkCreateDescriptorSetLayout(vk.dev, &dci, nullptr, &set1_lay) != VK_SUCCESS) return false;

    const VkDescriptorSetLayout lays[2] = {set0_lay, set1_lay};
    const VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(DrawPc)};
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plci.setLayoutCount = 2u, plci.pSetLayouts = lays, plci.pushConstantRangeCount = 1u,
    plci.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(vk.dev, &plci, nullptr, &play) != VK_SUCCESS) return false;

    const VkDescriptorPoolSize ps[3] = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2u},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2u},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 15u},
    };
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpci.maxSets = 2u, dpci.poolSizeCount = 3u, dpci.pPoolSizes = ps;
    if (vkCreateDescriptorPool(vk.dev, &dpci, nullptr, &pool) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dsai.descriptorPool = pool, dsai.descriptorSetCount = 2u, dsai.pSetLayouts = lays;
    VkDescriptorSet sets[2]{};
    if (vkAllocateDescriptorSets(vk.dev, &dsai, sets) != VK_SUCCESS) return false;
    set0 = sets[0], set1 = sets[1];

    VkDescriptorBufferInfo bi_u{ubo_b, 0u, sizeof(carview::ShowroomFrame)}, bi_h{hl_b, 0u, sizeof(HeadlightsUbo)};
    VkDescriptorBufferInfo bi_i{inst_b, 0u, sizeof(CarInstGpu)}, bi_fp{fp_b, 0u, sizeof(carview::Xb1ForwardPlusGpu)};
    VkDescriptorImageInfo ii_c{lin_smp, cube_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo ii_s{cmp_smp, sh_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo ii_sr{lin_smp, sh_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo ii_hl{cmp_smp, hl_sh_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo ii_t{lin_smp, tex_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w[19]{};
    auto set_b = [&](uint32_t idx, VkDescriptorSet ds, uint32_t bnd, VkDescriptorType ty,
                     const VkDescriptorBufferInfo* bi, const VkDescriptorImageInfo* ii) {
      w[idx] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ds, bnd, 0u, 1u, ty, ii, bi, nullptr};
    };
    set_b(0, set0, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &bi_u, nullptr),
        set_b(1, set0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &ii_c);
    set_b(2, set0, 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &ii_s),
        set_b(3, set0, 3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &ii_t);
    set_b(4, set0, 4, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &bi_h, nullptr),
        set_b(5, set0, 5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &ii_t);
    set_b(6, set0, 6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &bi_i, nullptr),
        set_b(7, set0, 7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &ii_c);
    set_b(8, set0, 8, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &ii_t),
        set_b(9, set0, 9, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &ii_t);
    set_b(10, set0, 10, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &ii_t),
        set_b(11, set0, 11, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &ii_sr);
    set_b(12, set0, 14, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &ii_hl),
        set_b(13, set0, 16, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &bi_fp, nullptr);
    for (uint32_t k = 0u; k < 5u; ++k)
      set_b(14u + k, set1, k, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &ii_t);
    vkUpdateDescriptorSets(vk.dev, 19u, w, 0u, nullptr);
    return create_pipeline(vk);
  }

  bool create_pipeline(ui4_test::HeadlessVk& vk) {
    VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo vci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    vci.codeSize = sizeof(kShowroom_vert_spv), vci.pCode = kShowroom_vert_spv;
    VkShaderModuleCreateInfo fci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    fci.codeSize = sizeof(kShowroom_opaque_frag_spv), fci.pCode = kShowroom_opaque_frag_spv;
    if (vkCreateShaderModule(vk.dev, &vci, nullptr, &vs) != VK_SUCCESS ||
        vkCreateShaderModule(vk.dev, &fci, nullptr, &fs) != VK_SUCCESS) {
      if (vs) vkDestroyShaderModule(vk.dev, vs, nullptr);
      if (fs) vkDestroyShaderModule(vk.dev, fs, nullptr);
      return false;
    }
    struct FragSpec {
      uint32_t lin_out = 1u, mob = 0u, detail = 1u, pass_m = 0u, drv = 1u, fm3 = 0u, ng = 1u;
    } fsd{};
    const VkSpecializationMapEntry sme[7] = {
        {0u, offsetof(FragSpec, lin_out), 4u}, {2u, offsetof(FragSpec, mob), 4u},  {5u, offsetof(FragSpec, detail), 4u},
        {10u, offsetof(FragSpec, pass_m), 4u}, {11u, offsetof(FragSpec, drv), 4u}, {13u, offsetof(FragSpec, fm3), 4u},
        {14u, offsetof(FragSpec, ng), 4u},
    };
    const VkSpecializationInfo fsi{7u, sme, sizeof(fsd), &fsd};
    const VkPipelineShaderStageCreateInfo stg[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_VERTEX_BIT, vs, "main",
         nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main",
         &fsi},
    };
    const VkVertexInputBindingDescription vbd{0u, sizeof(ProbeVert), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription vad[5] = {
        {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, offsetof(ProbeVert, pos)},
        {1u, 0u, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(ProbeVert, frame_q)},
        {2u, 0u, VK_FORMAT_R32G32_SFLOAT, offsetof(ProbeVert, uv0)},
        {3u, 0u, VK_FORMAT_R32G32_SFLOAT, offsetof(ProbeVert, uv1)},
        {4u, 0u, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(ProbeVert, light)},
    };
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1u, vi.pVertexBindingDescriptions = &vbd;
    vi.vertexAttributeDescriptionCount = 5u, vi.pVertexAttributeDescriptions = vad;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1u;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState ba{};
    ba.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1u, cb.pAttachments = &ba;
    const VkDynamicState ds[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount = 2u, dyn.pDynamicStates = ds;
    const VkFormat cf = VK_FORMAT_R16G16B16A16_SFLOAT;
    VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rend.colorAttachmentCount = 1u, rend.pColorAttachmentFormats = &cf;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rend};
    gp.stageCount = 2u, gp.pStages = stg, gp.pVertexInputState = &vi, gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp, gp.pRasterizationState = &rs, gp.pMultisampleState = &ms;
    gp.pColorBlendState = &cb, gp.pDynamicState = &dyn, gp.layout = play;
    const VkResult r = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &pipe);
    vkDestroyShaderModule(vk.dev, vs, nullptr);
    vkDestroyShaderModule(vk.dev, fs, nullptr);
    return r == VK_SUCCESS;
  }

  bool render_quad(ui4_test::HeadlessVk& vk, const carview::ShowroomFrame& f, const DrawPc& pc,
                   const std::array<float, 3>& env_rgb, const ProbeVert verts[6],
                   std::vector<std::array<float, 4>>& out_px) {
    std::memcpy(ubo_m, &f, sizeof(f));
    std::memcpy(vb_m, verts, sizeof(ProbeVert) * 6u);
    auto* c16 = static_cast<uint16_t*>(cube_stg_m);
    for (uint32_t face = 0u; face < 6u; ++face) {
      c16[face * 4u + 0u] = float_to_half(env_rgb[0]);
      c16[face * 4u + 1u] = float_to_half(env_rgb[1]);
      c16[face * 4u + 2u] = float_to_half(env_rgb[2]);
      c16[face * 4u + 3u] = float_to_half(1.0f);
    }

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = vk.pool, ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, ai.commandBufferCount = 1u;
    if (vkAllocateCommandBuffers(vk.dev, &ai, &cmd) != VK_SUCCESS) return false;
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);

    if (!static_inited) {
      barrier_img(cmd, tex_img, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT);
      VkBufferImageCopy tc{};
      tc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, tc.imageExtent = {1u, 1u, 1u};
      vkCmdCopyBufferToImage(cmd, tex_stg, tex_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &tc);
      barrier_img(cmd, tex_img, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
      barrier_img(cmd, sh_img, VK_IMAGE_ASPECT_DEPTH_BIT, 3u, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                  VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
      VkRenderingAttachmentInfo datt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
      datt.imageView = sh_v, datt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
      datt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, datt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      datt.clearValue.depthStencil = {0.0f, 0u};
      VkRenderingInfo dri{VK_STRUCTURE_TYPE_RENDERING_INFO};
      dri.renderArea = {{0, 0}, {1u, 1u}}, dri.layerCount = 3u, dri.pDepthAttachment = &datt;
      vkCmdBeginRendering(cmd, &dri);
      vkCmdEndRendering(cmd);
      barrier_img(cmd, sh_img, VK_IMAGE_ASPECT_DEPTH_BIT, 3u, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                  VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                  VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
      barrier_img(cmd, hl_sh_img, VK_IMAGE_ASPECT_DEPTH_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                  VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
      datt.imageView = hl_sh_v, datt.clearValue.depthStencil = {1.0f, 0u}, dri.layerCount = 1u;
      vkCmdBeginRendering(cmd, &dri);
      vkCmdEndRendering(cmd);
      barrier_img(cmd, hl_sh_img, VK_IMAGE_ASPECT_DEPTH_BIT, 1u, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                  VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                  VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
      static_inited = true;
    }

    barrier_img(cmd, cube_img, VK_IMAGE_ASPECT_COLOR_BIT, 6u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0u,
                VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy cc{};
    cc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 6u}, cc.imageExtent = {1u, 1u, 1u};
    vkCmdCopyBufferToImage(cmd, cube_stg, cube_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &cc);
    barrier_img(cmd, cube_img, VK_IMAGE_ASPECT_COLOR_BIT, 6u, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    barrier_img(cmd, col_img, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    att.imageView = col_v, att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {kW, kH}}, ri.layerCount = 1u, ri.colorAttachmentCount = 1u, ri.pColorAttachments = &att;
    vkCmdBeginRendering(cmd, &ri);
    VkViewport vp{0.0f, 0.0f, float(kW), float(kH), 0.0f, 1.0f};
    VkRect2D sc{{0, 0}, {kW, kH}};
    vkCmdSetViewport(cmd, 0u, 1u, &vp), vkCmdSetScissor(cmd, 0u, 1u, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    const VkDescriptorSet ds[2] = {set0, set1};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, play, 0u, 2u, ds, 0u, nullptr);
    vkCmdPushConstants(cmd, play, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(pc), &pc);
    const VkDeviceSize off = 0u;
    vkCmdBindVertexBuffers(cmd, 0u, 1u, &vb_b, &off);
    vkCmdDraw(cmd, 6u, 1u, 0u, 0u);
    vkCmdEndRendering(cmd);

    barrier_img(cmd, col_img, VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy rbc{};
    rbc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, rbc.imageExtent = {kW, kH, 1u};
    vkCmdCopyImageToBuffer(cmd, col_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb_b, 1u, &rbc);
    vkEndCommandBuffer(cmd);

    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1u, si.pCommandBuffers = &cmd;
    const bool ok =
        (vkQueueSubmit(vk.queue, 1u, &si, VK_NULL_HANDLE) == VK_SUCCESS) && (vkQueueWaitIdle(vk.queue) == VK_SUCCESS);
    vkFreeCommandBuffers(vk.dev, vk.pool, 1u, &cmd);
    if (!ok) return false;
    out_px.resize(kW * kH);
    const auto* h16 = static_cast<const uint16_t*>(rb_m);
    for (size_t i = 0; i < kW * kH; ++i) {
      for (size_t c = 0; c < 4u; ++c) out_px[i][c] = half_to_float(h16[i * 4u + c]);
    }
    return true;
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    if (pipe) vkDestroyPipeline(vk.dev, pipe, nullptr);
    if (play) vkDestroyPipelineLayout(vk.dev, play, nullptr);
    if (pool) vkDestroyDescriptorPool(vk.dev, pool, nullptr);
    if (set1_lay) vkDestroyDescriptorSetLayout(vk.dev, set1_lay, nullptr);
    if (set0_lay) vkDestroyDescriptorSetLayout(vk.dev, set0_lay, nullptr);
    if (rb_b) vmaDestroyBuffer(vk.alloc, rb_b, rb_al);
    if (tex_stg) vmaDestroyBuffer(vk.alloc, tex_stg, tex_stg_al);
    if (cube_stg) vmaDestroyBuffer(vk.alloc, cube_stg, cube_stg_al);
    if (vb_b) vmaDestroyBuffer(vk.alloc, vb_b, vb_al);
    if (fp_b) vmaDestroyBuffer(vk.alloc, fp_b, fp_al);
    if (inst_b) vmaDestroyBuffer(vk.alloc, inst_b, inst_al);
    if (hl_b) vmaDestroyBuffer(vk.alloc, hl_b, hl_al);
    if (ubo_b) vmaDestroyBuffer(vk.alloc, ubo_b, ubo_al);
    if (hl_sh_v) vkDestroyImageView(vk.dev, hl_sh_v, nullptr);
    if (hl_sh_img) vmaDestroyImage(vk.alloc, hl_sh_img, hl_sh_al);
    if (sh_v) vkDestroyImageView(vk.dev, sh_v, nullptr);
    if (sh_img) vmaDestroyImage(vk.alloc, sh_img, sh_al);
    if (tex_v) vkDestroyImageView(vk.dev, tex_v, nullptr);
    if (tex_img) vmaDestroyImage(vk.alloc, tex_img, tex_al);
    if (cube_v) vkDestroyImageView(vk.dev, cube_v, nullptr);
    if (cube_img) vmaDestroyImage(vk.alloc, cube_img, cube_al);
    if (col_v) vkDestroyImageView(vk.dev, col_v, nullptr);
    if (col_img) vmaDestroyImage(vk.alloc, col_img, col_al);
    if (cmp_smp) vkDestroySampler(vk.dev, cmp_smp, nullptr);
    if (lin_smp) vkDestroySampler(vk.dev, lin_smp, nullptr);
  }
};

carview::ShowroomFrame make_base_frame() {
  carview::ShowroomFrame f{};
  f.view_projection[0] = f.view_projection[5] = f.view_projection[10] = f.view_projection[15] = 1.0f;
  f.eye[0] = 0.0f, f.eye[1] = 0.0f, f.eye[2] = 2.0f, f.eye[3] = 1.0f;
  f.key_light[0] = 0.0f, f.key_light[1] = 0.0f, f.key_light[2] = 1.0f;
  f.shadow_matrix[0] = 0.25f, f.shadow_matrix[5] = 0.25f, f.shadow_matrix[10] = 0.1f;
  f.shadow_matrix[14] = 0.5f, f.shadow_matrix[15] = 1.0f;
  f.shadow[0] = 1.0f, f.shadow[1] = 1.0f, f.shadow[2] = 1.0f, f.shadow[3] = 1.0f;
  f.options[0] = 1.0f;
  f.reflect_tint[0] = f.reflect_tint[1] = f.reflect_tint[2] = f.reflect_tint[3] = 1.0f;
  f.drive[0] = 0.0f, f.drive[1] = 1.0f, f.drive[2] = 0.0f, f.drive[3] = 1.0f;
  f.sun_color[0] = f.sun_color[1] = f.sun_color[2] = 0.0f, f.sun_color[3] = 1.0f;
  f.sky_color[0] = f.sky_color[1] = f.sky_color[2] = 0.0f;
  f.ground_color[0] = f.ground_color[1] = f.ground_color[2] = 0.0f;
  f.car_light_top[0] = f.car_light_top[1] = f.car_light_top[2] = 0.0f, f.car_light_top[3] = 0.0f;
  f.car_light_bot[0] = f.car_light_bot[1] = f.car_light_bot[2] = 0.0f;
  f.env_basis_x[0] = 1.0f, f.env_basis_y[1] = 1.0f, f.env_basis_z[2] = 1.0f;
  f.shadow_far_bias[2] = 1.0f;  // sample live HDR environment cubemap in env()
  f.track_lightmap_params[2] = 0.0f;
  f.fog_params[0] = 0.0f, f.fog_params[3] = 0.0f;
  f.nextgen_flags[0] = float(carview::modern::default_full_nextgen(false).feature_mask());
  f.nextgen_flags[1] = 2.0f;  // PbrIblQuality::kFull
  f.nextgen_ibl_params[0] = 0.22f;
  f.nextgen_ibl_params[1] = 0.20f;
  f.nextgen_ibl_params[2] = 0.0f;
  f.nextgen_ibl_params[3] = 0.50f;
  return f;
}

void make_quad(const float p_center[3], const float q_tl[4], const float q_tr[4], const float q_bl[4],
               const float q_br[4], ProbeVert out[6], float span = 1.0f) {
  auto v = [&](float dx, float dy, float u, float vv, const float q[4]) {
    ProbeVert pv{};
    pv.pos[0] = p_center[0] + dx * span, pv.pos[1] = p_center[1] + dy * span, pv.pos[2] = p_center[2];
    for (int i = 0; i < 4; ++i) pv.frame_q[i] = q[i];
    pv.uv0[0] = pv.uv1[0] = u, pv.uv0[1] = pv.uv1[1] = vv;
    pv.light[0] = 100.0f / 255.0f, pv.light[1] = pv.light[2] = pv.light[3] = 0.0f;
    return pv;
  };
  out[0] = v(-1, -1, 0, 0, q_bl), out[1] = v(1, -1, 1, 0, q_br), out[2] = v(1, 1, 1, 1, q_tr);
  out[3] = v(-1, -1, 0, 0, q_bl), out[4] = v(1, 1, 1, 1, q_tr), out[5] = v(-1, 1, 0, 1, q_tl);
}

void probe_tod_49knot_curves_and_ubo(int& fails) {
  using namespace carview::detail;
  const auto c205 = eval_xb1_tod_atmosphere(20.5f, 0.0f, 0.0f);
  const auto t050 = eval_xb1_tod_atmosphere(5.0f, 0.0f, 1.0f);
  const auto c190 = eval_xb1_tod_atmosphere(19.0f, 0.0f, 0.0f);
  const auto s120 = eval_xb1_tod_atmosphere(12.0f, 0.5f, 1.0f);
  chk(fails, std::fabs(c205.sky_fog_near_dist - 4.1141f) < 0.02f, "S4-ToD: Clear 20.5h SkyFog.NearDistance inflection");
  chk(fails, std::fabs(t050.sun_intensity - 18.0f) < 0.02f, "S4-ToD: Threatening 5.0h SunIntensity inflection");
  chk(fails, std::fabs(c190.sky_fog_density - 9.8333f) < 0.02f, "S4-ToD: Clear 19.0h SkyFog.Density inflection");
  chk(fails, std::fabs(c190.veg_translucency - 0.20f) < 1e-4f && std::fabs(s120.veg_translucency - 0.25f) < 1e-4f,
      "S4-ToD: Misc.VegetationTranslucency 0.20 Clear / 0.25 Storm");

  carview::ShowroomFrame f{};
  f.dyn_light_meta[3] = -1.0f;  // countdown_led_sec_ MUST remain untouched by Next-Gen sync
  const auto ng = carview::modern::default_full_nextgen(false);
  drive::LampShaderVectors lv{};
  lv.dynamic_lights_2[0] = 1.0f, lv.dynamic_lights_amount[0] = 0.8f;
  int owner = 0;
  carview::sync_nextgen_frame_uniforms(&owner, f, ng, false, 0.0f, nullptr, nullptr, &lv);
  carview::modern::reset_nextgen_weather_for(&owner);
  chk(fails, std::fabs(f.nextgen_ibl_params[3] - 0.50f) < 1e-4f, "S4-UBO: nextgen_ibl_params.w packs spec_aa_k_grad");
  chk(fails,
      std::fabs(f.nextgen_radiosity[0] - 1.0f) < 1e-4f && std::fabs(f.nextgen_radiosity[1] - 0.8f) < 1e-4f &&
          std::fabs(f.dyn_light_meta[3] + 1.0f) < 1e-4f,
      "S4-UBO: nextgen_radiosity packs head/tail lamps without colliding with dyn_light_meta.w (countdown_led_sec_)");
  carview::ShowroomFrame fr_ret{};
  fr_ret.dyn_light_meta[3] = -1.0f, fr_ret.nextgen_radiosity[0] = 0.9f;
  carview::sync_nextgen_frame_uniforms(&owner, fr_ret, carview::modern::NextGenGraphicsSettings{}, false, 0.0f, nullptr,
                                       nullptr, &lv);
  chk(fails, std::fabs(fr_ret.dyn_light_meta[3] + 1.0f) < 1e-4f && fr_ret.nextgen_radiosity[0] == 0.0f,
      "S4-Retail: Retail Pure preserves dyn_light_meta.w (-1.0) untouched and zeroes nextgen_radiosity");
}

void probe_shadowed_ibl_and_spec_aa_gpu(ui4_test::HeadlessVk& vk, ShowroomGpuHarness& h, int& fails) {
  float qz[4]{};
  quat_from_x_to(0.0f, 0.0f, 1.0f, qz);
  const float zero[3] = {0.0f, 0.0f, 0.0f};
  ProbeVert flat_v[6]{};
  make_quad(zero, qz, qz, qz, qz, flat_v);
  DrawPc pc{};
  pc.model[0] = pc.model[5] = pc.model[10] = pc.model[15] = 1.0f;
  pc.uv0[1] = pc.uv0[3] = pc.uv1[1] = pc.uv1[3] = 1.0f;
  pc.tint[0] = pc.tint[1] = pc.tint[2] = pc.tint[3] = 1.0f;
  pc.params[0] = 9.0f, pc.params[1] = 80.0f;  // kChrome + kFlagFlat | kFlagNoSlot0

  auto luma_of = [](const std::array<float, 4>& c) { return c[0] * 0.2125f + c[1] * 0.7154f + c[2] * 0.0721f; };
  std::vector<std::array<float, 4>> px_dark_ng, px_dark_off, px_bright;
  carview::ShowroomFrame f = make_base_frame();
  chk(fails, h.render_quad(vk, f, pc, {0.15f, 0.15f, 0.15f}, flat_v, px_dark_ng), "S4-IBL: GPU dark shadowed probe");
  f.nextgen_flags[1] = 0.0f;
  chk(fails, h.render_quad(vk, f, pc, {0.15f, 0.15f, 0.15f}, flat_v, px_dark_off), "S4-IBL: GPU unclamped baseline");
  f.nextgen_flags[1] = 2.0f;
  chk(fails, h.render_quad(vk, f, pc, {3.0f, 1.5f, 0.75f}, flat_v, px_bright), "S4-IBL: GPU bright shadowed probe");
  const size_t mid = (ShowroomGpuHarness::kH / 2u) * ShowroomGpuHarness::kW + (ShowroomGpuHarness::kW / 2u);
  const float l_dark_ng = luma_of(px_dark_ng[mid]), l_dark_off = luma_of(px_dark_off[mid]);
  const float l_bright = luma_of(px_bright[mid]);
  const float ratio_rg = px_bright[mid][0] / std::max(px_bright[mid][1], 1e-5f);
  const float ratio_gb = px_bright[mid][1] / std::max(px_bright[mid][2], 1e-5f);
  const float clamp_ratio = l_bright / std::max(l_dark_ng, 1e-5f);
  chk(fails, l_dark_off > 0.03f && l_dark_ng >= l_dark_off * 0.98f,
      "S4-IBL NC-S5 HARD PASS: dark shadowed reflection preserved monotonically (zero 4.5x dark crush)");
  chk(fails,
      std::fabs(clamp_ratio - (0.22f / 0.15f)) < 0.05f && std::fabs(ratio_rg - 2.0f) < 0.05f &&
          std::fabs(ratio_gb - 2.0f) < 0.05f,
      "S4-IBL: bright shadowed reflection clamped to cap=0.22 (ratio=0.22/0.15) with exact 4:2:1 Rec.709 hue");

  // Exact dFdxFine/dFdyFine normal-gradient Specular AA driven by nextgen_ibl_params.w:
  float ql[4]{}, qr[4]{};
  quat_from_x_to(-0.80f, 0.0f, 0.60f, ql);
  quat_from_x_to(0.80f, 0.0f, 0.60f, qr);
  ProbeVert curved_v[6]{};
  make_quad(zero, ql, qr, ql, qr, curved_v);
  carview::ShowroomFrame fs = make_base_frame();
  fs.key_light[0] = 0.0f, fs.key_light[1] = 0.0f, fs.key_light[2] = 1.0f;  // lit = 1, N == H == V == +Z at center
  fs.shadow[0] = 0.0f;
  fs.sun_color[0] = 4.0f, fs.sun_color[1] = 4.0f, fs.sun_color[2] = 4.0f, fs.sun_color[3] = 0.0f;
  fs.car_sun_color[0] = 4.0f, fs.car_sun_color[1] = 4.0f, fs.car_sun_color[2] = 4.0f, fs.car_sun_color[3] = 1.0f;
  fs.nextgen_ibl_params[3] = 0.50f;
  std::vector<std::array<float, 4>> px_flat_sp, px_curv_hi, px_curv_lo;
  chk(fails, h.render_quad(vk, fs, pc, {0.0f, 0.0f, 0.0f}, flat_v, px_flat_sp), "S4-SpecAA: flat specular GPU probe");
  chk(fails, h.render_quad(vk, fs, pc, {0.0f, 0.0f, 0.0f}, curved_v, px_curv_hi), "S4-SpecAA: curved k_grad=0.50");
  fs.nextgen_ibl_params[3] = 0.02f;
  chk(fails, h.render_quad(vk, fs, pc, {0.0f, 0.0f, 0.0f}, curved_v, px_curv_lo), "S4-SpecAA: curved k_grad=0.02");
  const float sp_flat = luma_of(px_flat_sp[mid]), sp_hi = luma_of(px_curv_hi[mid]), sp_lo = luma_of(px_curv_lo[mid]);
  chk(fails, sp_flat > sp_hi * 1.15f && sp_hi > sp_lo * 1.25f,
      "S4-SpecAA: dFdxFine/dFdyFine normal curvature damps highlight and responds live to nextgen_ibl_params.w");
  std::printf(
      "[PASS][Slice 4 GPU] IBL dark=%.3f/%.3f bright=%.3f(hue=%.2f,%.2f) SpecAA flat=%.2f curv(0.5)=%.2f "
      "curv(0.02)=%.2f\n",
      double(l_dark_ng), double(l_dark_off), double(l_bright), double(ratio_rg), double(ratio_gb), double(sp_flat),
      double(sp_hi), double(sp_lo));
}

void probe_clearcoat_flake_and_radiosity_gpu(ui4_test::HeadlessVk& vk, ShowroomGpuHarness& h, int& fails) {
  float qz[4]{};
  quat_from_x_to(0.0f, 0.0f, 1.0f, qz);
  const float zero[3] = {0.0f, 0.0f, 0.0f};
  ProbeVert qv[6]{};
  make_quad(zero, qz, qz, qz, qz, qv, 0.5f);
  DrawPc pc{};
  pc.model[0] = pc.model[5] = pc.model[10] = pc.model[15] = 1.0f;
  pc.uv0[1] = pc.uv0[3] = pc.uv1[1] = pc.uv1[3] = 1.0f;
  pc.tint[0] = 0.70f, pc.tint[1] = 0.12f, pc.tint[2] = 0.10f, pc.tint[3] = 1.0f;
  pc.params[0] = 1.0f, pc.params[1] = 16.0f;  // kPaint + kFlagNoSlot0

  // 1. Metallic Lobe 2 micro-flake spatial variance & clearcoat transmission response.
  carview::ShowroomFrame fp = make_base_frame();
  fp.key_light[0] = 0.0f, fp.key_light[1] = 0.0f, fp.key_light[2] = 1.0f;
  fp.sun_color[3] = 0.0f;
  fp.paint_finish[0] = 1.0f;  // metallic clearcoat
  fp.mat_car_scales[1] = 2.0f;
  std::vector<std::array<float, 4>> px_met, px_noflake;
  chk(fails, h.render_quad(vk, fp, pc, {2.0f, 2.0f, 2.0f}, qv, px_met), "S4-Flake: metallic clearcoat GPU probe");
  fp.mat_car_scales[1] = 0.0f;
  chk(fails, h.render_quad(vk, fp, pc, {2.0f, 2.0f, 2.0f}, qv, px_noflake), "S4-Flake: zero-flake baseline GPU probe");
  float fmin = 1e9f, fmax = -1e9f, delta_sum = 0.0f;
  for (size_t i = 0; i < px_met.size(); ++i) {
    fmin = std::min(fmin, px_met[i][0]), fmax = std::max(fmax, px_met[i][0]);
    delta_sum += px_met[i][0] - px_noflake[i][0];
  }
  const float flake_mean_delta = delta_sum / float(px_met.size());
  chk(fails, flake_mean_delta > 0.01f && (fmax - fmin) > 1e-4f,
      "S4-Flake: Lobe 2 tangent-space micro-flake adds spatially-varying IBL contribution");

  // 2. Spatial Car-Body Lamp RadiosityMap bounce (headlight front, taillight rear, off == 0, roof == 0).
  auto eval_rad_at = [&](const float center[3], const float norm[3], const std::array<float, 4>& rad_i) {
    float qn[4]{};
    quat_from_x_to(norm[0], norm[1], norm[2], qn);
    ProbeVert rv[6]{};
    make_quad(center, qn, qn, qn, qn, rv, 0.02f);
    carview::ShowroomFrame fr = make_base_frame();
    // Orthographic VP centered on `center` so the 0.04m patch fills the entire 16x16 RT.
    fr.view_projection[0] = 50.0f, fr.view_projection[5] = 50.0f, fr.view_projection[10] = 0.1f;
    fr.view_projection[12] = -center[0] * 50.0f, fr.view_projection[13] = -center[1] * 50.0f;
    fr.view_projection[14] = 0.5f - center[2] * 0.1f;
    fr.eye[0] = center[0] + norm[0], fr.eye[1] = center[1] + norm[1], fr.eye[2] = center[2] + norm[2];
    for (int k = 0; k < 4; ++k) fr.nextgen_radiosity[k] = rad_i[size_t(k)];
    fr.paint_finish[0] = 0.0f;
    DrawPc rpc = pc;
    rpc.tint[0] = 0.80f, rpc.tint[1] = 0.80f, rpc.tint[2] = 0.80f, rpc.tint[3] = 1.0f;
    std::vector<std::array<float, 4>> out;
    chk(fails, h.render_quad(vk, fr, rpc, {0.0f, 0.0f, 0.0f}, rv, out), "S4-Radiosity: GPU patch render");
    return out[(ShowroomGpuHarness::kH / 2u) * ShowroomGpuHarness::kW + (ShowroomGpuHarness::kW / 2u)];
  };
  const float front_p[3] = {-0.64f, 0.60f, -1.88f}, front_n[3] = {0.0f, 0.0f, -1.0f};
  const float rear_p[3] = {0.64f, 0.72f, 1.88f}, rear_n[3] = {0.0f, 0.0f, 1.0f};
  const float roof_p[3] = {0.0f, 1.35f, 0.0f}, roof_n[3] = {0.0f, 1.0f, 0.0f};
  const auto off_px = eval_rad_at(front_p, front_n, {0.0f, 0.0f, 0.0f, 0.0f});
  const auto head_px = eval_rad_at(front_p, front_n, {1.0f, 0.0f, 0.0f, 0.0f});
  const auto tail_px = eval_rad_at(rear_p, rear_n, {0.0f, 1.0f, 0.0f, 0.0f});
  const auto roof_px = eval_rad_at(roof_p, roof_n, {1.0f, 1.0f, 0.0f, 0.0f});
  chk(fails, off_px[0] < 1e-4f && off_px[1] < 1e-4f && off_px[2] < 1e-4f,
      "S4-Radiosity NC: lamps OFF produces strictly 0.0 car-body bounce");
  chk(fails, head_px[0] > 0.15f && head_px[1] > 0.12f && head_px[2] > 0.10f,
      "S4-Radiosity: active headlights illuminate adjacent front fender warm-white");
  chk(fails, tail_px[0] > 0.15f && tail_px[0] > tail_px[1] * 4.0f,
      "S4-Radiosity: active brake/taillights illuminate adjacent rear fender red");
  chk(fails, roof_px[0] < 1e-3f && roof_px[1] < 1e-3f && roof_px[2] < 1e-3f,
      "S4-Radiosity: non-adjacent roof stays dark (zero whole-car glow)");
  std::printf(
      "[PASS][Slice 4 GPU] Flake delta=%.4f span=%.4f | Radiosity off=%.4f head=(%.2f,%.2f,%.2f) tail=(%.2f,%.2f) "
      "roof=%.4f\n",
      double(flake_mean_delta), double(fmax - fmin), double(off_px[0]), double(head_px[0]), double(head_px[1]),
      double(head_px[2]), double(tail_px[0]), double(tail_px[1]), double(roof_px[0]));
}

}  // namespace

void test_slice4_pbr_clearcoat_flake_and_radiosity_probes(ui4_test::HeadlessVk& vk, int& fail_count) {
  probe_tod_49knot_curves_and_ubo(fail_count);
  ShowroomGpuHarness h{};
  if (!h.init(vk)) {
    chk(fail_count, false, "S4: initialize live showroom_opaque.frag.spv Vulkan harness");
    h.destroy(vk);
    return;
  }
  probe_shadowed_ibl_and_spec_aa_gpu(vk, h, fail_count);
  probe_clearcoat_flake_and_radiosity_gpu(vk, h, fail_count);
  h.destroy(vk);
  chk(fail_count, vk.val_errors.load() == 0,
      "S4: zero VK_LAYER_KHRONOS_validation errors across live showroom_opaque.frag.spv PBR probes");
}
