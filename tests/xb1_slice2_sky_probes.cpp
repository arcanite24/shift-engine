// Slice 2 XB1 Atmosphere, Precomputed Sky Integral, World-XZ Cloud Shadow (NC-R1) &
// Depth-Faded Anti-Solar Rainbow Vulkan 1.3 GPU Probes.
#include <volk.h>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <vk_mem_alloc.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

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
#include "render/xb1_sky_pass.h"
#include "sky_frag_spv.h"
#include "sky_vert_spv.h"
#include "ui4_ff_test_vk.h"

namespace {

float half_to_float(uint16_t h) {
  const uint32_t sign = uint32_t(h & 0x8000u) << 16;
  const uint32_t exp = (h >> 10) & 0x1Fu;
  const uint32_t mant = h & 0x03FFu;
  uint32_t bits = 0u;
  if (exp == 0u) {
    if (mant == 0u) {
      bits = sign;
    } else {
      uint32_t m = mant;
      int32_t e = -14;
      while ((m & 0x0400u) == 0u) {
        m <<= 1;
        --e;
      }
      bits = sign | (uint32_t(e + 127) << 23) | ((m & 0x03FFu) << 13);
    }
  } else if (exp == 31u) {
    bits = sign | 0x7F800000u | (mant << 13);
  } else {
    bits = sign | ((exp + 112u) << 23) | (mant << 13);
  }
  float out = 0.0f;
  std::memcpy(&out, &bits, sizeof(out));
  return out;
}

void chk(int& fails, bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++fails;
  }
}

void barrier_img(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags asp, VkImageLayout old_l, VkImageLayout new_l,
                 VkPipelineStageFlags2 ss, VkAccessFlags2 sa, VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = ss;
  b.srcAccessMask = sa;
  b.dstStageMask = ds;
  b.dstAccessMask = da;
  b.oldLayout = old_l;
  b.newLayout = new_l;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img;
  b.subresourceRange = {asp, 0u, 1u, 0u, 1u};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1u;
  dep.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

VkCommandBuffer begin_cmd(ui4_test::HeadlessVk& vk) {
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = vk.pool;
  ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount = 1u;
  if (vkAllocateCommandBuffers(vk.dev, &ai, &cmd) != VK_SUCCESS) return VK_NULL_HANDLE;
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &bi);
  return cmd;
}

bool submit_and_wait(ui4_test::HeadlessVk& vk, VkCommandBuffer cmd) {
  vkEndCommandBuffer(cmd);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u;
  si.pCommandBuffers = &cmd;
  const VkResult r = vkQueueSubmit(vk.queue, 1u, &si, VK_NULL_HANDLE);
  vkQueueWaitIdle(vk.queue);
  vkFreeCommandBuffers(vk.dev, vk.pool, 1u, &cmd);
  return r == VK_SUCCESS;
}

struct SkyUniformsPod {
  float data[33][4]{};
};
static_assert(sizeof(SkyUniformsPod) == 33u * 16u);

void probe_xb1_tod_atmosphere_curves(int& fails) {
  using namespace carview::detail;
  const Xb1TodAtmoSample clear12 = eval_xb1_tod_atmosphere(12.0f, 0.0f, 0.0f);
  chk(fails,
      std::fabs(clear12.sun_intensity - 30.0f) < 1e-3f && std::fabs(clear12.rayleigh_scatter - 0.18f) < 1e-3f &&
          std::fabs(clear12.rayleigh_rgb[2] - 5.0f) < 1e-3f && std::fabs(clear12.mie_phase - 0.99f) < 1e-3f,
      "S2-ToD: Clear 12h matches verified TimeOfDay.fxb knots");
  const Xb1TodAtmoSample storm1 = eval_xb1_tod_atmosphere(12.0f, 0.5f, 1.0f);
  chk(fails,
      std::fabs(storm1.sun_intensity - 11.7705f) < 1e-2f && std::fabs(storm1.rayleigh_scatter - 0.8271f) < 1e-3f &&
          std::fabs(storm1.mie_phase - 0.76f) < 1e-3f,
      "S2-ToD: Storm1 12h matches verified TimeOfDay.fxb knots");
  const Xb1TodAtmoSample storm3 = eval_xb1_tod_atmosphere(12.0f, 1.0f, 1.0f);
  chk(fails,
      std::fabs(storm3.sun_intensity - 2.5f) < 1e-3f && std::fabs(storm3.mie_phase - (-0.0099f)) < 1e-3f &&
          std::fabs(storm3.cubemap_global_scale - 0.2f) < 1e-3f,
      "S2-ToD: Storm3 12h matches verified TimeOfDay.fxb overcast knots");
}

void probe_world_anchored_cloud_shadow_nc_r1(int& fails) {
  using namespace carview;
  const modern::NextGenGraphicsSettings ng = modern::default_full_nextgen(false);
  NextGenWeatherRuntime wrt{};
  wrt.cloud_shadow_intensity = 0.85f;
  wrt.wetness = 0.5f;

  // Fixed world point W = (120, 0, 340) evaluated across Frame A (origin=(0,0), yaw=0)
  // vs Frame B (car moved +10m X, +25m Z and yaw rotated +90 deg).
  const double wx = 120.0, wz = 340.0;
  const double orig_a[2] = {0.0, 0.0};
  const float xform_a[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  ShowroomFrame fa{};
  fa.env_basis_x[0] = 1.0f;
  fa.env_basis_z[2] = 1.0f;
  pack_nextgen_frame_uniforms(fa, ng, &wrt, orig_a, xform_a);

  const double orig_b[2] = {10.0, 25.0};
  // 90-deg yaw rotation: basis_x = (0,0,-1), basis_z = (1,0,0), translation t = (4.0, 0.0, -7.0).
  const float xform_b[16] = {0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 4, 0, -7, 1};
  ShowroomFrame fb{};
  fb.env_basis_x[0] = 0.0f, fb.env_basis_x[2] = -1.0f;
  fb.env_basis_z[0] = 1.0f, fb.env_basis_z[2] = 0.0f;
  pack_nextgen_frame_uniforms(fb, ng, &wrt, orig_b, xform_b);

  auto to_render_pos = [](const float m[16], const double orig[2], double x, double z, float out[3]) {
    const double dx = x - orig[0], dz = z - orig[1];
    out[0] = float(m[0] * dx + m[8] * dz + m[12]);
    out[1] = 0.0f;
    out[2] = float(m[2] * dx + m[10] * dz + m[14]);
  };
  float pa[3]{}, pb[3]{};
  to_render_pos(xform_a, orig_a, wx, wz, pa);
  to_render_pos(xform_b, orig_b, wx, wz, pb);

  auto eval_wxz = [](const ShowroomFrame& f, const float p[3], float out[2]) {
    out[0] = p[0] * f.env_basis_x[0] + p[1] * f.env_basis_x[1] + p[2] * f.env_basis_x[2] + f.nextgen_world_xz[0];
    out[1] = p[0] * f.env_basis_z[0] + p[1] * f.env_basis_z[1] + p[2] * f.env_basis_z[2] + f.nextgen_world_xz[1];
  };
  float wa[2]{}, wb[2]{};
  eval_wxz(fa, pa, wa);
  eval_wxz(fb, pb, wb);
  const float drift = std::hypot(wb[0] - wa[0], wb[1] - wa[1]);
  const float old_car_local_drift = std::hypot(pb[0] - pa[0], pb[2] - pa[2]);
  chk(fails, drift < 1e-3f, "NC-R1: world-space cloud shadow XZ has 0.000 drift under +10m drive & 90-deg yaw");
  chk(fails, old_car_local_drift > 200.0f, "NC-R1 NC: old car-local v_position.xz shifts >200m under yaw/drive");
  chk(fails, std::fabs(fa.nextgen_world_xz[3] - 0.65f) < 0.01f,
      "S2-CloudShadow: AtCameraIntensity matches verified TimeOfDay.fxb 0.65");

  // Retail Pure forces all nextgen_world_xz slots strictly zero.
  ShowroomFrame fr{};
  fr.nextgen_world_xz[0] = 42.0f;
  pack_nextgen_frame_uniforms(fr, modern::NextGenGraphicsSettings{}, &wrt, orig_b, xform_b);
  chk(fails,
      fr.nextgen_world_xz[0] == 0.0f && fr.nextgen_world_xz[1] == 0.0f && fr.nextgen_world_xz[2] == 0.0f &&
          fr.nextgen_world_xz[3] == 0.0f,
      "S2-Retail: Retail Pure zeros all nextgen_world_xz UBO fields");
  std::printf("[PASS][Slice 2 NC-R1] world_xz drift=%.5f m (old car-local drift=%.1f m)\n", double(drift),
              double(old_car_local_drift));
}

struct SkyProbeRig {
  VkImage col_img = VK_NULL_HANDLE;
  VmaAllocation col_alloc = nullptr;
  VkImageView col_view = VK_NULL_HANDLE;
  VkImage dummy_img = VK_NULL_HANDLE;
  VmaAllocation dummy_alloc = nullptr;
  VkImageView dummy_view = VK_NULL_HANDLE;
  VkBuffer ubo_buf = VK_NULL_HANDLE;
  VmaAllocation ubo_alloc = nullptr;
  void* ubo_mapped = nullptr;
  VkBuffer rb_buf = VK_NULL_HANDLE;
  VmaAllocation rb_alloc = nullptr;
  void* rb_mapped = nullptr;
  VkDescriptorSetLayout set_lay = VK_NULL_HANDLE;
  VkPipelineLayout pipe_lay = VK_NULL_HANDLE;
  VkPipeline pipe = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet set = VK_NULL_HANDLE;

  bool create(ui4_test::HeadlessVk& vk, VkSampler smp, VkImageView xb1_lut_view, VkBuffer xb1_ubo_buf,
              VkDeviceSize xb1_ubo_sz) {
    auto mk_img = [&](uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags use, VkImage& img, VmaAllocation& al,
                      VkImageView& view) {
      VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
      ici.imageType = VK_IMAGE_TYPE_2D;
      ici.format = fmt;
      ici.extent = {w, h, 1u};
      ici.mipLevels = 1u;
      ici.arrayLayers = 1u;
      ici.samples = VK_SAMPLE_COUNT_1_BIT;
      ici.tiling = VK_IMAGE_TILING_OPTIMAL;
      ici.usage = use;
      VmaAllocationCreateInfo aci{};
      aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
      if (vmaCreateImage(vk.alloc, &ici, &aci, &img, &al, nullptr) != VK_SUCCESS) return false;
      VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      iv.image = img;
      iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
      iv.format = fmt;
      iv.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
      return vkCreateImageView(vk.dev, &iv, nullptr, &view) == VK_SUCCESS;
    };
    if (!mk_img(32u, 16u, VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, col_img, col_alloc, col_view) ||
        !mk_img(1u, 1u, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                dummy_img, dummy_alloc, dummy_view))
      return false;

    auto mk_buf = [&](VkDeviceSize sz, VkBufferUsageFlags use, VkBuffer& b, VmaAllocation& al, void*& m) {
      VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
      bci.size = sz;
      bci.usage = use;
      VmaAllocationCreateInfo aci{};
      aci.usage = VMA_MEMORY_USAGE_AUTO;
      aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
      VmaAllocationInfo info{};
      if (vmaCreateBuffer(vk.alloc, &bci, &aci, &b, &al, &info) != VK_SUCCESS || !info.pMappedData) return false;
      m = info.pMappedData;
      return true;
    };
    if (!mk_buf(sizeof(SkyUniformsPod), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ubo_buf, ubo_alloc, ubo_mapped) ||
        !mk_buf(32u * 16u * 8u, VK_BUFFER_USAGE_TRANSFER_DST_BIT, rb_buf, rb_alloc, rb_mapped))
      return false;

    VkDescriptorSetLayoutBinding bnd[14]{};
    bnd[0] = {0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    for (uint32_t i = 1u; i < 13u; ++i)
      bnd[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    bnd[13] = {13u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dlci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dlci.bindingCount = 14u;
    dlci.pBindings = bnd;
    if (vkCreateDescriptorSetLayout(vk.dev, &dlci, nullptr, &set_lay) != VK_SUCCESS) return false;
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plci.setLayoutCount = 1u;
    plci.pSetLayouts = &set_lay;
    if (vkCreatePipelineLayout(vk.dev, &plci, nullptr, &pipe_lay) != VK_SUCCESS) return false;

    const VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1u},
                                        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 12u},
                                        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u}};
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpci.maxSets = 1u;
    dpci.poolSizeCount = 3u;
    dpci.pPoolSizes = ps;
    if (vkCreateDescriptorPool(vk.dev, &dpci, nullptr, &pool) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = pool;
    ai.descriptorSetCount = 1u;
    ai.pSetLayouts = &set_lay;
    if (vkAllocateDescriptorSets(vk.dev, &ai, &set) != VK_SUCCESS) return false;

    VkDescriptorBufferInfo b0{ubo_buf, 0u, sizeof(SkyUniformsPod)};
    VkDescriptorBufferInfo b13{xb1_ubo_buf, 0u, xb1_ubo_sz};
    VkDescriptorImageInfo imgs[12]{};
    VkWriteDescriptorSet w[14]{};
    w[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, set, 0u,     0u, 1u,
            VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, nullptr, &b0, nullptr};
    for (uint32_t i = 0u; i < 12u; ++i) {
      imgs[i] = {smp, (i == 11u) ? xb1_lut_view : dummy_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      w[i + 1u] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr,  set,     i + 1u, 0u, 1u,
                   VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &imgs[i], nullptr, nullptr};
    }
    w[13] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set,  13u,    0u, 1u,
             VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,      nullptr, &b13, nullptr};
    vkUpdateDescriptorSets(vk.dev, 14u, w, 0u, nullptr);
    return create_pipeline(vk);
  }

  bool create_pipeline(ui4_test::HeadlessVk& vk) {
    VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo vci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    vci.codeSize = sizeof(kSky_vert_spv);
    vci.pCode = kSky_vert_spv;
    VkShaderModuleCreateInfo fci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    fci.codeSize = sizeof(kSky_frag_spv);
    fci.pCode = kSky_frag_spv;
    if (vkCreateShaderModule(vk.dev, &vci, nullptr, &vs) != VK_SUCCESS ||
        vkCreateShaderModule(vk.dev, &fci, nullptr, &fs) != VK_SUCCESS)
      return false;

    const VkBool32 lin_out = VK_TRUE;
    const VkSpecializationMapEntry se{0u, 0u, sizeof(VkBool32)};
    const VkSpecializationInfo si_f{1u, &se, sizeof(VkBool32), &lin_out};
    const VkPipelineShaderStageCreateInfo st[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_VERTEX_BIT, vs, "main",
         nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main",
         &si_f},
    };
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
    VkPipelineColorBlendAttachmentState att{};
    att.colorWriteMask = 0xFu;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1u;
    cb.pAttachments = &att;
    const VkDynamicState ds[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount = 2u;
    dyn.pDynamicStates = ds;
    VkFormat cf = VK_FORMAT_R16G16B16A16_SFLOAT;
    VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rend.colorAttachmentCount = 1u;
    rend.pColorAttachmentFormats = &cf;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &rend;
    gp.stageCount = 2u;
    gp.pStages = st;
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &dyn;
    gp.layout = pipe_lay;
    const VkResult pr = vkCreateGraphicsPipelines(vk.dev, VK_NULL_HANDLE, 1u, &gp, nullptr, &pipe);
    vkDestroyShaderModule(vk.dev, vs, nullptr);
    vkDestroyShaderModule(vk.dev, fs, nullptr);
    return pr == VK_SUCCESS;
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    if (pipe) vkDestroyPipeline(vk.dev, pipe, nullptr);
    if (pipe_lay) vkDestroyPipelineLayout(vk.dev, pipe_lay, nullptr);
    if (pool) vkDestroyDescriptorPool(vk.dev, pool, nullptr);
    if (set_lay) vkDestroyDescriptorSetLayout(vk.dev, set_lay, nullptr);
    if (rb_buf) vmaDestroyBuffer(vk.alloc, rb_buf, rb_alloc);
    if (ubo_buf) vmaDestroyBuffer(vk.alloc, ubo_buf, ubo_alloc);
    if (dummy_view) vkDestroyImageView(vk.dev, dummy_view, nullptr);
    if (dummy_img) vmaDestroyImage(vk.alloc, dummy_img, dummy_alloc);
    if (col_view) vkDestroyImageView(vk.dev, col_view, nullptr);
    if (col_img) vmaDestroyImage(vk.alloc, col_img, col_alloc);
    *this = {};
  }
};

void run_sky_case(ui4_test::HeadlessVk& vk, const void* owner, VkSampler smp, SkyProbeRig& rig, float tod_h,
                  const float sun_d[3], const float moon_d[3], float storm_w, float over_w, int atmo_bits,
                  bool init_dummy, float out_zen[3], float out_hor[3], float& out_max) {
  SkyUniformsPod u{};
  // Look toward +Z at +25 deg pitch; ndc.y=-1 (top row) points upward toward zenith, ndc.y=+0.4 toward horizon.
  u.data[0][2] = 1.0f, u.data[0][3] = 0.0f;  // cam_fwd=(0,0,1), mode=0
  u.data[1][0] = 0.8f;                       // cam_right=(0.8,0,0)
  u.data[2][1] = 0.8f;                       // cam_up=(0,0.8,0)
  u.data[3][0] = sun_d[0], u.data[3][1] = sun_d[1], u.data[3][2] = sun_d[2], u.data[3][3] = 1.0f;
  u.data[6][0] = 0.1f, u.data[6][1] = 0.3f, u.data[6][2] = 0.8f, u.data[6][3] = 1.0f;  // retail atmo_top
  u.data[7][0] = 0.5f, u.data[7][1] = 0.6f, u.data[7][2] = 0.7f, u.data[7][3] = 0.0f;  // retail atmo_bottom
  u.data[8][3] = 1.0f;                                                                 // atmo_clamp_hi
  u.data[25][3] = 1.0f;                                                                // sky_saturation=1
  u.data[32][2] = float(atmo_bits);                                                    // atmo_tier + cube bit
  std::memcpy(rig.ubo_mapped, &u, sizeof(u));

  VkCommandBuffer cmd = begin_cmd(vk);
  if (init_dummy) {
    const VkClearColorValue z{{0.0f, 0.0f, 0.0f, 1.0f}};
    const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    barrier_img(cmd, rig.dummy_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdClearColorImage(cmd, rig.dummy_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &z, 1u, &rng);
    barrier_img(cmd, rig.dummy_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  }
  carview::detail::Xb1SkyIntegralParams sp{};
  sp.device = vk.dev;
  sp.allocator = vk.alloc;
  sp.sampler = smp;
  sp.active = (atmo_bits & 3) != 0;
  sp.tod_hours = tod_h;
  sp.storm_weight = storm_w;
  sp.overcast_weight = over_w;
  sp.force_reset = true;
  for (int i = 0; i < 3; ++i) {
    sp.sun_dir[i] = sun_d[i];
    sp.moon_dir[i] = moon_d[i];
  }
  carview::detail::record_xb1_sky_integral(owner, cmd, sp);

  barrier_img(cmd, rig.col_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
              VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  VkRenderingAttachmentInfo att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  att.imageView = rig.col_view;
  att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {32u, 16u}};
  ri.layerCount = 1u;
  ri.colorAttachmentCount = 1u;
  ri.pColorAttachments = &att;
  vkCmdBeginRendering(cmd, &ri);
  VkViewport vp{0.0f, 0.0f, 32.0f, 16.0f, 0.0f, 1.0f};
  VkRect2D sc{{0, 0}, {32u, 16u}};
  vkCmdSetViewport(cmd, 0u, 1u, &vp);
  vkCmdSetScissor(cmd, 0u, 1u, &sc);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, rig.pipe);
  const uint32_t off0 = 0u;
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, rig.pipe_lay, 0u, 1u, &rig.set, 1u, &off0);
  vkCmdDraw(cmd, 3u, 1u, 0u, 0u);
  vkCmdEndRendering(cmd);
  barrier_img(cmd, rig.col_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
              VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
              VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
  VkBufferImageCopy cp{};
  cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  cp.imageExtent = {32u, 16u, 1u};
  vkCmdCopyImageToBuffer(cmd, rig.col_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rig.rb_buf, 1u, &cp);
  submit_and_wait(vk, cmd);

  const auto* h16 = static_cast<const uint16_t*>(rig.rb_mapped);
  out_max = 0.0f;
  for (size_t i = 0u; i < 32u * 16u; ++i) {
    for (int c = 0; c < 3; ++c) out_max = std::max(out_max, half_to_float(h16[i * 4u + size_t(c)]));
  }
  const size_t z_off = (1u * 32u + 16u) * 4u;  // high elevation (+Z, +Y)
  const size_t h_off = (7u * 32u + 16u) * 4u;  // just above horizon (+Z)
  for (int c = 0; c < 3; ++c) {
    out_zen[c] = half_to_float(h16[z_off + size_t(c)]);
    out_hor[c] = half_to_float(h16[h_off + size_t(c)]);
  }
}

void probe_xb1_sky_integral_and_sky_frag(ui4_test::HeadlessVk& vk, VkSampler smp, int& fails) {
  int owner_tag = 0;
  VkImageView lut_view = VK_NULL_HANDLE;
  VkBuffer ubo_buf = VK_NULL_HANDLE;
  VkDeviceSize ubo_sz = 0u;
  chk(fails,
      carview::detail::ensure_xb1_sky_resources(&owner_tag, vk.dev, vk.alloc, VK_NULL_HANDLE, smp, lut_view, ubo_buf,
                                                ubo_sz),
      "S2-Sky: ensure_xb1_sky_resources succeeds");
  SkyProbeRig rig{};
  chk(fails, rig.create(vk, smp, lut_view, ubo_buf, ubo_sz), "S2-Sky: create sky.frag probe rig");
  if (!rig.pipe) return;

  const float sun_noon[3] = {0.0f, 0.866f, 0.50f};
  const float sun_dusk[3] = {0.0f, 0.14f, 0.99f};
  const float sun_night[3] = {0.0f, -0.50f, -0.866f};
  const float moon_fwd[3] = {0.0f, 0.60f, 0.80f};
  float z_clr[3]{}, h_clr[3]{}, z_dsk[3]{}, h_dsk[3]{}, z_stm[3]{}, h_stm[3]{}, z_ngt[3]{}, h_ngt[3]{}, z_cub[3]{},
      h_cub[3]{};
  float m_clr = 0.0f, m_dsk = 0.0f, m_stm = 0.0f, m_ngt = 0.0f, m_cub = 0.0f;

  run_sky_case(vk, &owner_tag, smp, rig, 12.0f, sun_noon, moon_fwd, 0.0f, 0.0f, 2, true, z_clr, h_clr, m_clr);
  run_sky_case(vk, &owner_tag, smp, rig, 18.0f, sun_dusk, moon_fwd, 0.0f, 0.0f, 2, false, z_dsk, h_dsk, m_dsk);
  run_sky_case(vk, &owner_tag, smp, rig, 12.0f, sun_noon, moon_fwd, 1.0f, 1.0f, 2, false, z_stm, h_stm, m_stm);
  run_sky_case(vk, &owner_tag, smp, rig, 0.0f, sun_night, moon_fwd, 0.0f, 0.0f, 2, false, z_ngt, h_ngt, m_ngt);
  run_sky_case(vk, &owner_tag, smp, rig, 12.0f, sun_noon, moon_fwd, 0.0f, 0.0f, 2 | 4, false, z_cub, h_cub, m_cub);

  chk(fails, z_clr[2] > z_clr[0] * 1.4f && z_clr[2] > 0.05f,
      "S2-Sky: Clear Noon zenith is physically Rayleigh-blue (B > 1.4*R)");
  chk(fails, (h_dsk[0] / std::max(h_dsk[2], 1e-4f)) > (z_clr[0] / std::max(z_clr[2], 1e-4f)),
      "S2-Sky: Dusk solar horizon shows warmer Rayleigh extinction than Noon zenith");
  chk(fails, z_stm[2] < z_clr[2] * 0.55f, "S2-Sky: Storm3 Noon is darker than Clear Noon");
  chk(fails, z_stm[0] > 0.01f && z_stm[1] > 0.01f && z_stm[2] > 0.01f && m_stm < z_clr[2] * 1.25f,
      "S2-Sky: Storm3 Noon overcast strata stays continuous without crushed-black holes or bright clear spikes");
  chk(fails, z_ngt[2] > 0.002f && m_ngt > z_ngt[2] * 1.05f,
      "S2-Sky: Night emits TimeOfDay airglow + real MoonDir Mie halo");
  chk(fails, m_cub <= 6.05f, "S2-Sky: ApplyCubemapSettings clamps cubemap peak <= 6.0");

  // FH1 retail DayNightPostProcess polarity (0.0=day, 1.0=night) + dark starry night radiance + negative control.
  {
    carview::detail::Xb1SkyIntegralParams noon_p{};
    noon_p.tod_hours = 12.0f, noon_p.is_moon = false, noon_p.day_night_post = 0.0f, noon_p.sun_color_luma = 1.0f;
    noon_p.has_retail_night_atmo = true;
    noon_p.sun_dir[0] = 0.0f, noon_p.sun_dir[1] = 0.866f, noon_p.sun_dir[2] = 0.50f;
    const auto noon_ev = carview::detail::eval_xb1_sky_ubo(noon_p);
    chk(fails, noon_ev.night_weight < 0.001f && noon_ev.solar_gate > 0.99f && noon_ev.eff_sun_intensity > 1.0f,
        "S2-Sky: FH1 Noon (day_night_post=0.0) keeps full Rayleigh sun intensity and zero night airglow");

    carview::detail::Xb1SkyIntegralParams mid_p{};
    mid_p.tod_hours = 0.0f, mid_p.is_moon = true, mid_p.day_night_post = 1.0f, mid_p.sun_color_luma = 0.045f;
    mid_p.has_retail_night_atmo = true;
    mid_p.sun_dir[0] = 0.25f, mid_p.sun_dir[1] = -0.35f, mid_p.sun_dir[2] = -0.90f;
    mid_p.moon_dir[0] = 0.266f, mid_p.moon_dir[1] = 0.957f, mid_p.moon_dir[2] = -0.114f;
    mid_p.night_atmo_bot[0] = 0.007f, mid_p.night_atmo_bot[1] = 0.010f, mid_p.night_atmo_bot[2] = 0.011f;
    mid_p.night_atmo_top[0] = 0.003f, mid_p.night_atmo_top[1] = 0.005f, mid_p.night_atmo_top[2] = 0.009f;
    mid_p.night_moon_color[0] = 0.020f, mid_p.night_moon_color[1] = 0.026f, mid_p.night_moon_color[2] = 0.045f;
    const auto mid_ev = carview::detail::eval_xb1_sky_ubo(mid_p);
    chk(fails,
        mid_ev.night_weight > 0.99f && mid_ev.solar_gate == 0.0f && mid_ev.eff_sun_intensity == 0.0f &&
            mid_ev.ubo.airglow_bot[2] <= 0.012f && mid_ev.ubo.moon_glow[2] <= 0.020f &&
            mid_ev.ubo.cube_tweak[0] < 1e-4f && mid_ev.ubo.cloud_bot2_col[3] < 1e-4f,
        "S2-Sky: FH1 Midnight (day_night_post=1.0, is_moon=true) zeroes sun/cube_tweak/bot2 and matches retail dark "
        "night radiance");

    // Negative control: inverted day_night_post=1.0 at noon must NOT pass daytime solar gate.
    carview::detail::Xb1SkyIntegralParams bad_noon = noon_p;
    bad_noon.day_night_post = 1.0f;
    const auto bad_ev = carview::detail::eval_xb1_sky_ubo(bad_noon);
    chk(fails, bad_ev.solar_gate < 0.01f && bad_ev.night_weight > 0.99f,
        "S2-Sky NC: inverted day_night_post=1.0 at noon zeroes solar_gate as expected");
  }
  std::printf(
      "[PASS][Slice 2 GPU] sky.frag+integral clearZen=(%.2f,%.2f,%.2f) storm3Zen=(%.2f,%.2f,%.2f) "
      "nightMax=%.3f cubeMax=%.2f\n",
      double(z_clr[0]), double(z_clr[1]), double(z_clr[2]), double(z_stm[0]), double(z_stm[1]), double(z_stm[2]),
      double(m_ngt), double(m_cub));

  rig.destroy(vk);
  carview::detail::destroy_xb1_sky(&owner_tag);
}

struct RainbowProbeTargets {
  static constexpr uint32_t kW = 64u, kH = 32u;
  VkImage col_img = VK_NULL_HANDLE, dep_img = VK_NULL_HANDLE;
  VmaAllocation col_al = nullptr, dep_al = nullptr, rb_al = nullptr;
  VkImageView col_v = VK_NULL_HANDLE, dep_v = VK_NULL_HANDLE;
  VkBuffer rb_buf = VK_NULL_HANDLE;
  void* rb_mapped = nullptr;

  bool create(ui4_test::HeadlessVk& vk) {
    auto mk = [&](VkFormat fmt, VkImageAspectFlags asp, VkImageUsageFlags use, VkImage& img, VmaAllocation& al,
                  VkImageView& view) {
      VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
      ici.imageType = VK_IMAGE_TYPE_2D, ici.format = fmt, ici.extent = {kW, kH, 1u};
      ici.mipLevels = 1u, ici.arrayLayers = 1u, ici.samples = VK_SAMPLE_COUNT_1_BIT;
      ici.tiling = VK_IMAGE_TILING_OPTIMAL, ici.usage = use;
      VmaAllocationCreateInfo aci{};
      aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
      if (vmaCreateImage(vk.alloc, &ici, &aci, &img, &al, nullptr) != VK_SUCCESS) return false;
      VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      iv.image = img, iv.viewType = VK_IMAGE_VIEW_TYPE_2D, iv.format = fmt;
      iv.subresourceRange = {asp, 0u, 1u, 0u, 1u};
      return vkCreateImageView(vk.dev, &iv, nullptr, &view) == VK_SUCCESS;
    };
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = VkDeviceSize(kW) * kH * 8u, bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo baci{};
    baci.usage = VMA_MEMORY_USAGE_AUTO;
    baci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    const bool ok =
        mk(VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_ASPECT_COLOR_BIT,
           VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, col_img, col_al, col_v) &&
        mk(VK_FORMAT_D32_SFLOAT, VK_IMAGE_ASPECT_DEPTH_BIT,
           VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, dep_img, dep_al, dep_v) &&
        vmaCreateBuffer(vk.alloc, &bci, &baci, &rb_buf, &rb_al, &info) == VK_SUCCESS && info.pMappedData;
    rb_mapped = info.pMappedData;
    return ok;
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    if (rb_buf) vmaDestroyBuffer(vk.alloc, rb_buf, rb_al);
    if (dep_v) vkDestroyImageView(vk.dev, dep_v, nullptr);
    if (dep_img) vmaDestroyImage(vk.alloc, dep_img, dep_al);
    if (col_v) vkDestroyImageView(vk.dev, col_v, nullptr);
    if (col_img) vmaDestroyImage(vk.alloc, col_img, col_al);
  }
};

void probe_xb1_rainbow_depth_occlusion(ui4_test::HeadlessVk& vk, VkSampler smp, int& fails) {
  RainbowProbeTargets t{};
  const bool ok_res = t.create(vk);
  chk(fails, ok_res, "S2-Rainbow: create color + D32 depth + readback targets");
  if (!ok_res) {
    t.destroy(vk);
    return;
  }
  constexpr uint32_t kW = RainbowProbeTargets::kW, kH = RainbowProbeTargets::kH;
  VkCommandBuffer cmd = begin_cmd(vk);
  barrier_img(cmd, t.dep_img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
              VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
              VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
  barrier_img(cmd, t.col_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0u,
              VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

  // Clear color=0; Depth Reverse-Z: right half open sky (z=0.0 -> inf), left half mountain (z=0.25/200 -> 200m < 650m).
  VkRenderingAttachmentInfo catt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  catt.imageView = t.col_v, catt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  catt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, catt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingAttachmentInfo datt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  datt.imageView = t.dep_v, datt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  datt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, datt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  datt.clearValue.depthStencil = {0.0f, 0u};
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {kW, kH}}, ri.layerCount = 1u, ri.colorAttachmentCount = 1u;
  ri.pColorAttachments = &catt, ri.pDepthAttachment = &datt;
  vkCmdBeginRendering(cmd, &ri);
  VkClearAttachment ca{VK_IMAGE_ASPECT_DEPTH_BIT, 0u, {}};
  ca.clearValue.depthStencil = {0.25f / 200.0f, 0u};
  VkClearRect cr{{{0, 0}, {kW / 2u, kH}}, 0u, 1u};
  vkCmdClearAttachments(cmd, 1u, &ca, 1u, &cr);
  vkCmdEndRendering(cmd);

  barrier_img(cmd, t.dep_img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
              VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
              VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
              VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

  int rb_owner = 0;
  carview::detail::Xb1RainbowPassParams rp{};
  rp.device = vk.dev, rp.depth_sampler = smp, rp.out_format = VK_FORMAT_R16G16B16A16_SFLOAT;
  rp.dst_color_image = t.col_img, rp.dst_color_view = t.col_v, rp.depth_view = t.dep_v;
  rp.width = kW, rp.height = kH, rp.reverse_z = true, rp.near_plane = 0.25f;
  // Sun behind camera at low elevation (0, 0.25, -0.968); camera looks +Z with wide FOV so 41.3-deg arc spans L & R!
  rp.state.active = true, rp.state.intensity = 1.0f;
  rp.state.cam_fwd[2] = 1.0f, rp.state.cam_right[0] = 1.6f, rp.state.cam_up[1] = 1.2f;
  rp.state.sun_dir[0] = 0.0f, rp.state.sun_dir[1] = 0.25f, rp.state.sun_dir[2] = -0.9682f;
  const bool ran = carview::detail::record_xb1_rainbow_pass(&rb_owner, cmd, rp);

  barrier_img(cmd, t.col_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
              VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
              VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
  VkBufferImageCopy cp{};
  cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u}, cp.imageExtent = {kW, kH, 1u};
  vkCmdCopyImageToBuffer(cmd, t.col_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t.rb_buf, 1u, &cp);
  chk(fails, ran && submit_and_wait(vk, cmd), "S2-Rainbow: GPU rainbow pass execution succeeds");

  const auto* h16 = static_cast<const uint16_t*>(t.rb_mapped);
  float max_mtn = 0.0f, max_sky = 0.0f, max_r_minus_b = 0.0f, max_b_minus_r = 0.0f;
  for (uint32_t y = 0u; y < kH; ++y) {
    for (uint32_t x = 0u; x < kW; ++x) {
      const size_t o = (size_t(y) * kW + x) * 4u;
      const float r = half_to_float(h16[o]), g = half_to_float(h16[o + 1u]), b = half_to_float(h16[o + 2u]);
      const float pk = std::max(r, std::max(g, b));
      if (x < kW / 2u) {
        max_mtn = std::max(max_mtn, pk);
      } else {
        max_sky = std::max(max_sky, pk);
        max_r_minus_b = std::max(max_r_minus_b, r - b);
        max_b_minus_r = std::max(max_b_minus_r, b - r);
      }
    }
  }
  chk(fails, max_mtn < 1e-4f, "S2-Rainbow: mountain depth (200m < 650m) occludes rainbow to exact 0.0");
  chk(fails, max_sky > 0.35f && max_r_minus_b > 0.15f && max_b_minus_r > 0.15f,
      "S2-Rainbow: open sky emits vivid spectral cos^2 dispersion arc (outer R & inner B separated)");
  std::printf("[PASS][Slice 2 GPU] xb1_rainbow mountainMax=%.4f skyMax=%.3f R-B=%.3f B-R=%.3f\n", double(max_mtn),
              double(max_sky), double(max_r_minus_b), double(max_b_minus_r));

  carview::detail::destroy_xb1_sky(&rb_owner);
  t.destroy(vk);
}

}  // namespace

void test_slice2_sky_cloud_and_rainbow_probes(ui4_test::HeadlessVk& vk, int& fail_count) {
  probe_xb1_tod_atmosphere_curves(fail_count);
  probe_world_anchored_cloud_shadow_nc_r1(fail_count);

  VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sci.magFilter = VK_FILTER_LINEAR;
  sci.minFilter = VK_FILTER_LINEAR;
  sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  VkSampler smp = VK_NULL_HANDLE;
  if (vkCreateSampler(vk.dev, &sci, nullptr, &smp) != VK_SUCCESS) {
    chk(fail_count, false, "Slice 2 GPU probes: failed to create VkSampler");
    return;
  }

  probe_xb1_sky_integral_and_sky_frag(vk, smp, fail_count);
  probe_xb1_rainbow_depth_occlusion(vk, smp, fail_count);

  vkDestroySampler(vk.dev, smp, nullptr);
  chk(fail_count, vk.val_errors.load() == 0, "Slice 2 GPU probes: zero VK_LAYER_KHRONOS_validation errors");
}
