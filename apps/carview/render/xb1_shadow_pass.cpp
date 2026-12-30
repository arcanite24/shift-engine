// FH2 Xbox One (Durango ForzaTech) 4-Cascade World CSM + 3-Cascade Hero Car PSSM Pass.
#include "render/xb1_shadow_pass.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "render/shadow_cascade_math.h"
#include "render/shadow_perf_helper.h"
#include "showroom_internal.h"
#include "world_gpu.h"
#include "world_gpu_shadow_frag_spv.h"
#include "world_gpu_vert_spv.h"

namespace carview {
struct Xb1ShadowPass::Impl {
  struct ShadowGpuPipes {
    VkDevice device = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline opaque = VK_NULL_HANDLE;
    VkPipeline cutout = VK_NULL_HANDLE;
    bool failed = false;
  };

  struct State {
    Renderer::Image array_img{};
    VkImageView layer_views[Xb1ShadowPass::kTotalLayers]{};
    uint32_t size = 0u;
    Showroom::MappedRing layer_ubo{};
    VkDescriptorSet layer_sets[Renderer::kFramesInFlight][Xb1ShadowPass::kTotalLayers]{};
    bool sets_ready = false;
    bool ready = false;
    bool bound_to_showroom = false;
    Xb1ShadowFrameInfo info{};
    ShadowGpuPipes gpu_pipes{};
  };

  static void layer_barrier(VkCommandBuffer cmd, VkImage img, uint32_t base_layer, uint32_t layer_count,
                            VkImageLayout old_l, VkImageLayout new_l, VkPipelineStageFlags2 ss, VkAccessFlags2 sa,
                            VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = ss, b.srcAccessMask = sa, b.dstStageMask = ds, b.dstAccessMask = da;
    b.oldLayout = old_l, b.newLayout = new_l;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 1u, base_layer, layer_count};
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1u, dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
  }

  static void destroy_gpu_pipes(ShadowGpuPipes& gp) {
    if (gp.device) {
      if (gp.opaque) vkDestroyPipeline(gp.device, gp.opaque, nullptr);
      if (gp.cutout) vkDestroyPipeline(gp.device, gp.cutout, nullptr);
    }
    gp = {};
  }

  static bool ensure_gpu_shadow_pipes(Showroom& sr, ShadowGpuPipes& gp);
  static void destroy_array_views(VkDevice dev, State& st);
  static bool ensure_shadow_array(Showroom& sr, State& st, uint32_t want_size);
  static void draw_cpu_world_fallback(Showroom& sr, VkCommandBuffer cmd, VkDescriptorSet lset, bool include_cutouts);
  static void draw_cascade_cars(Showroom& sr, VkCommandBuffer cmd, uint32_t slot, VkDescriptorSet lset,
                                float max_dist_m);
  static void update_cascades(Showroom& sr, State& st, uint32_t slot, double csm_r[4], double pssm_r[3]);
};

namespace {

constexpr uint32_t kTotalLayers = Xb1ShadowPass::kTotalLayers;
using Xb1ShadowState = Xb1ShadowPass::Impl::State;

std::mutex g_sh_mutex;
std::unordered_map<const Showroom*, std::unique_ptr<Xb1ShadowState>> g_sh_by_sr;
std::unordered_map<const Renderer*, const Showroom*> g_sh_by_r;

}  // namespace

bool Xb1ShadowPass::Impl::ensure_gpu_shadow_pipes(Showroom& sr, ShadowGpuPipes& gp) {
  if (!sr.arena_on() || !sr.gpu_world_ || !sr.gpu_world_->pipeline_layout()) return false;
  const VkPipelineLayout lay = sr.gpu_world_->pipeline_layout();
  if (gp.device == sr.r_.device_ && gp.layout == lay && gp.opaque) return true;
  if (gp.failed && gp.device == sr.r_.device_ && gp.layout == lay) return false;
  destroy_gpu_pipes(gp);
  gp.device = sr.r_.device_, gp.layout = lay;

  auto mk_mod = [&](const uint32_t* code, size_t bytes, VkShaderModule& out) -> bool {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes, ci.pCode = code;
    return vkCreateShaderModule(sr.r_.device_, &ci, nullptr, &out) == VK_SUCCESS;
  };
  VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
  if (!mk_mod(kWorld_gpu_vert_spv, sizeof(kWorld_gpu_vert_spv), vs) ||
      !mk_mod(kWorld_gpu_shadow_frag_spv, sizeof(kWorld_gpu_shadow_frag_spv), fs)) {
    if (vs) vkDestroyShaderModule(sr.r_.device_, vs, nullptr);
    if (fs) vkDestroyShaderModule(sr.r_.device_, fs, nullptr);
    gp.failed = true;
    return false;
  }

  struct VertSpec {
    VkBool32 rev_z;
    int32_t mode;
  };
  const VkSpecializationMapEntry entries[2] = {
      {1u, offsetof(VertSpec, rev_z), sizeof(VkBool32)},
      {7u, offsetof(VertSpec, mode), sizeof(int32_t)},
  };
  const VertSpec sp_op{VK_FALSE, 1};
  const VertSpec sp_cut{VK_FALSE, 2};
  const VkSpecializationInfo si_op{2u, entries, sizeof(VertSpec), &sp_op};
  const VkSpecializationInfo si_cut{2u, entries, sizeof(VertSpec), &sp_cut};

  VkVertexInputBindingDescription vbind{0u, sizeof(WorldVertex), VK_VERTEX_INPUT_RATE_VERTEX};
  const VkVertexInputAttributeDescription vattrs[7] = {
      {0u, 0u, VK_FORMAT_R32G32B32_SFLOAT, offsetof(WorldVertex, position)},
      {1u, 0u, VK_FORMAT_R8G8B8A8_SNORM, offsetof(WorldVertex, normal)},
      {2u, 0u, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVertex, uv0)},
      {3u, 0u, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVertex, uv1)},
      {4u, 0u, VK_FORMAT_R8G8B8A8_UNORM, offsetof(WorldVertex, colour)},
      {5u, 0u, VK_FORMAT_R16G16B16A16_SINT, offsetof(WorldVertex, centre)},
      {6u, 0u, VK_FORMAT_R16G16_SFLOAT, offsetof(WorldVertex, uv2)},
  };
  VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  vi.vertexBindingDescriptionCount = 1u, vi.pVertexBindingDescriptions = &vbind;
  vi.vertexAttributeDescriptionCount = 7u, vi.pVertexAttributeDescriptions = vattrs;
  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = 1u, vp.scissorCount = 1u;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.frontFace = VK_FRONT_FACE_CLOCKWISE;
  rs.lineWidth = 1.0f, rs.depthBiasEnable = VK_TRUE, rs.depthBiasConstantFactor = 1.25f,
  rs.depthBiasSlopeFactor = 1.75f;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  ds.depthTestEnable = VK_TRUE, ds.depthWriteEnable = VK_TRUE, ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
  const VkDynamicState dyn_s[3] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 3u, dyn.pDynamicStates = dyn_s;
  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.depthAttachmentFormat = Renderer::kShadowFormat;

  VkPipelineShaderStageCreateInfo st_op{
      VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_VERTEX_BIT, vs, "main", &si_op};
  VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  pci.pNext = &rend, pci.stageCount = 1u, pci.pStages = &st_op, pci.pVertexInputState = &vi;
  pci.pInputAssemblyState = &ia, pci.pViewportState = &vp, pci.pRasterizationState = &rs;
  pci.pMultisampleState = &ms, pci.pDepthStencilState = &ds, pci.pDynamicState = &dyn, pci.layout = lay;
  const VkResult r_op = vkCreateGraphicsPipelines(sr.r_.device_, sr.r_.pipeline_cache(), 1u, &pci, nullptr, &gp.opaque);

  VkPipelineShaderStageCreateInfo st_cut[2] = {
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_VERTEX_BIT, vs, "main",
       &si_cut},
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0u, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main",
       nullptr},
  };
  pci.stageCount = 2u, pci.pStages = st_cut;
  const VkResult r_cut =
      vkCreateGraphicsPipelines(sr.r_.device_, sr.r_.pipeline_cache(), 1u, &pci, nullptr, &gp.cutout);

  vkDestroyShaderModule(sr.r_.device_, vs, nullptr);
  vkDestroyShaderModule(sr.r_.device_, fs, nullptr);
  if (r_op != VK_SUCCESS || r_cut != VK_SUCCESS) {
    destroy_gpu_pipes(gp);
    gp.device = sr.r_.device_, gp.layout = lay, gp.failed = true;
    return false;
  }
  return true;
}

void Xb1ShadowPass::Impl::destroy_array_views(VkDevice dev, State& st) {
  for (uint32_t i = 0u; i < kTotalLayers; ++i) {
    if (st.layer_views[i] && dev) {
      vkDestroyImageView(dev, st.layer_views[i], nullptr);
      st.layer_views[i] = VK_NULL_HANDLE;
    }
  }
}

bool Xb1ShadowPass::Impl::ensure_shadow_array(Showroom& sr, State& st, uint32_t want_size) {
  want_size = std::clamp(want_size, 512u, 2048u);
  if (st.ready && st.size == want_size && st.array_img.view) return true;
  if (st.array_img.image) {
    sr.r_.wait_idle();
    destroy_array_views(sr.r_.device_, st);
    sr.r_.destroy_image(st.array_img);
    st.ready = false, st.bound_to_showroom = false;
  }

  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D, ici.format = Renderer::kShadowFormat, ici.extent = {want_size, want_size, 1u};
  ici.mipLevels = 1u, ici.arrayLayers = kTotalLayers, ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage =
      VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO;
  VmaAllocationInfo ai{};
  if (vmaCreateImage(sr.r_.allocator_, &ici, &aci, &st.array_img.image, &st.array_img.allocation, &ai) != VK_SUCCESS) {
    return false;
  }
  st.array_img.bytes = ai.size;

  VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  iv.image = st.array_img.image, iv.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY, iv.format = Renderer::kShadowFormat;
  iv.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 1u, 0u, kTotalLayers};
  if (vkCreateImageView(sr.r_.device_, &iv, nullptr, &st.array_img.view) != VK_SUCCESS) {
    sr.r_.destroy_image(st.array_img);
    return false;
  }
  for (uint32_t i = 0u; i < kTotalLayers; ++i) {
    VkImageViewCreateInfo lv = iv;
    lv.viewType = VK_IMAGE_VIEW_TYPE_2D;
    lv.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 1u, i, 1u};
    if (vkCreateImageView(sr.r_.device_, &lv, nullptr, &st.layer_views[i]) != VK_SUCCESS) {
      destroy_array_views(sr.r_.device_, st);
      sr.r_.destroy_image(st.array_img);
      return false;
    }
  }
  if (!st.layer_ubo.ready()) {
    std::string uerr;
    if (!sr.create_ubo_ring(st.layer_ubo, sizeof(ShowroomFrame), Renderer::kFramesInFlight * kTotalLayers, uerr)) {
      destroy_array_views(sr.r_.device_, st);
      sr.r_.destroy_image(st.array_img);
      return false;
    }
  }
  if (!st.sets_ready && sr.pool_ && sr.frame_layout_) {
    constexpr uint32_t kTotal = Renderer::kFramesInFlight * kTotalLayers;
    VkDescriptorSetLayout lays[kTotal];
    for (uint32_t i = 0u; i < kTotal; ++i) lays[i] = sr.frame_layout_;
    VkDescriptorSet raw[kTotal]{};
    VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dai.descriptorPool = sr.pool_, dai.descriptorSetCount = kTotal, dai.pSetLayouts = lays;
    if (vkAllocateDescriptorSets(sr.r_.device_, &dai, raw) != VK_SUCCESS) return false;
    for (uint32_t s = 0u; s < Renderer::kFramesInFlight; ++s) {
      for (uint32_t l = 0u; l < kTotalLayers; ++l) {
        const uint32_t idx = s * kTotalLayers + l;
        st.layer_sets[s][l] = raw[idx];
        VkDescriptorBufferInfo bi0{st.layer_ubo.buf.buffer, st.layer_ubo.offset(idx), sizeof(ShowroomFrame)};
        VkDescriptorBufferInfo bi6{sr.car_inst_buf_.ready() ? sr.car_inst_buf_.buf.buffer : sr.empty_inst_ssbo_.buffer,
                                   0u, VK_WHOLE_SIZE};
        const bool has_mat = !sr.guest_ && sr.world_mat_buf_.ready();
        VkDescriptorBufferInfo bi12{has_mat ? sr.world_mat_buf_.buf.buffer : sr.empty_inst_ssbo_.buffer,
                                    has_mat ? (sr.world_mat_buf_.cap * s) : 0u,
                                    has_mat ? sr.world_mat_buf_.cap : VK_WHOLE_SIZE};
        VkWriteDescriptorSet w[3]{};
        w[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, raw[idx], 0u,     0u, 1u,
                VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,      nullptr, &bi0,     nullptr};
        w[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, raw[idx], 6u,     0u, 1u,
                VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,      nullptr, &bi6,     nullptr};
        w[2] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, raw[idx], 12u,    0u, 1u,
                VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,      nullptr, &bi12,    nullptr};
        vkUpdateDescriptorSets(sr.r_.device_, 3u, w, 0u, nullptr);
      }
    }
    st.sets_ready = true;
  }

  const bool cleared = sr.r_.submit_once([&](VkCommandBuffer cmd) {
    layer_barrier(cmd, st.array_img.image, 0u, kTotalLayers, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                  VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    const VkClearDepthStencilValue far_v{1.0f, 0u};
    const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 1u, 0u, kTotalLayers};
    vkCmdClearDepthStencilImage(cmd, st.array_img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &far_v, 1u, &rng);
    layer_barrier(cmd, st.array_img.image, 0u, kTotalLayers, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  });
  if (!cleared) return false;

  st.size = want_size;
  st.ready = true;
  return true;
}

void Xb1ShadowPass::Impl::draw_cpu_world_fallback(Showroom& sr, VkCommandBuffer cmd, VkDescriptorSet lset,
                                                  bool include_cutouts) {
  if (sr.world_draws_.empty() || !sr.shadow_world_) return;
  sr.world_bind_buffers(cmd, false);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sr.shadow_world_);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sr.world_pipeline_layout_, 0u, 1u, &lset, 0u, nullptr);
  constexpr uint32_t kSkipMask = 2u | 32u | 1024u | 32768u;
  for (const auto& d : sr.world_draws_) {
    if (d.decal || (d.flags_u32 & kSkipMask) != 0u) continue;
    if (d.blend != 0 && (!include_cutouts || d.blend != 1)) continue;
    ShowroomPush push = d.push;
    sr.world_draw_model(d, sr.world_transform_, push.model);
    push.params[2] = 0.0f;
    vkCmdPushConstants(cmd, sr.world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u,
                       sizeof(ShowroomPush), &push);
    vkCmdDrawIndexed(cmd, d.index_count, 1u, d.first_index, d.vertex_offset, 0u);
  }
}

void Xb1ShadowPass::Impl::draw_cascade_cars(Showroom& sr, VkCommandBuffer cmd, uint32_t slot, VkDescriptorSet lset,
                                            float max_dist_m) {
  if (sr.draw_car_) sr.record_shadow_car(cmd, nullptr, lset);
  if (sr.instances_.empty() || !sr.car_inst_buf_.ready() || !sr.shadow_car_) return;
  thread_local std::vector<shadow_perf::ShadowCarGroup<Showroom*>> groups;
  thread_local std::vector<uint32_t> members;
  shadow_perf::build_shadow_car_groups(sr.instances_, Showroom::kMaxCarInstances, groups, members);
  const uint32_t slot_base = slot * Showroom::kMaxCarInstances;
  const float max_r2 = max_dist_m * max_dist_m;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sr.shadow_car_);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sr.pipeline_layout_, 0u, 1u, &lset, 0u, nullptr);
  for (const auto& cg : groups) {
    Showroom* g = cg.car;
    if (!g || cg.solid_count == 0u || g->shadow_body_count_ == 0u) continue;
    bool any_near = false;
    for (uint32_t mi = 0u; mi < cg.member_count; ++mi) {
      const auto& in = sr.instances_[members[cg.first_member + mi]];
      const float dx = in.model[12], dy = in.model[13], dz = in.model[14];
      if (dx * dx + dy * dy + dz * dz <= max_r2) {
        any_near = true;
        break;
      }
    }
    if (!any_near) continue;
    const VkDeviceSize zero = 0u;
    vkCmdBindVertexBuffers(cmd, 0u, 1u, &g->vertex_buffer_.buffer, &zero);
    vkCmdBindIndexBuffer(cmd, g->index_buffer_.buffer, 0u, VK_INDEX_TYPE_UINT32);
    ShowroomPush bpush{};
    std::memcpy(bpush.model, g->shadow_body_model_, sizeof(bpush.model));
    bpush.params[1] = float(8192u);
    vkCmdPushConstants(cmd, sr.pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u,
                       sizeof(bpush), &bpush);
    vkCmdDrawIndexed(cmd, g->shadow_body_count_, cg.solid_count, g->shadow_body_first_, 0, slot_base + cg.offset);
  }
}

void Xb1ShadowPass::destroy(const Showroom& sr) {
  std::unique_ptr<Xb1ShadowState> doomed;
  {
    std::lock_guard<std::mutex> lk(g_sh_mutex);
    if (auto it = g_sh_by_sr.find(&sr); it != g_sh_by_sr.end()) {
      doomed = std::move(it->second);
      g_sh_by_sr.erase(it);
    }
    if (auto rit = g_sh_by_r.find(&sr.r_); rit != g_sh_by_r.end() && rit->second == &sr) g_sh_by_r.erase(rit);
  }
  if (!doomed || !sr.r_.device_) return;
  Impl::destroy_gpu_pipes(doomed->gpu_pipes);
  if (doomed->layer_ubo.mapped && doomed->layer_ubo.buf.allocation) {
    vmaUnmapMemory(sr.r_.allocator_, doomed->layer_ubo.buf.allocation);
    doomed->layer_ubo.mapped = nullptr;
  }
  sr.r_.destroy_buffer(doomed->layer_ubo.buf);
  Impl::destroy_array_views(sr.r_.device_, *doomed);
  sr.r_.destroy_image(doomed->array_img);
}

bool Xb1ShadowPass::descriptor_for(const Showroom* sr, VkSampler& out_cmp, VkSampler& out_raw, VkImageView& out_view) {
  std::lock_guard<std::mutex> lk(g_sh_mutex);
  auto it = g_sh_by_sr.find(sr);
  if (it == g_sh_by_sr.end() || !it->second || !it->second->ready || !it->second->bound_to_showroom ||
      !it->second->array_img.view) {
    return false;
  }
  if (!sr->r_.graphics_settings().nextgen.any_active()) return false;
  out_cmp = sr->r_.shadow_sampler_;
  out_raw = sr->r_.shadow_raw_sampler_;
  out_view = it->second->array_img.view;
  return out_cmp != VK_NULL_HANDLE && out_view != VK_NULL_HANDLE;
}

bool Xb1ShadowPass::descriptor_for_renderer(const Renderer* r, VkSampler& out_cmp, VkImageView& out_view) {
  std::lock_guard<std::mutex> lk(g_sh_mutex);
  auto rit = g_sh_by_r.find(r);
  if (rit == g_sh_by_r.end()) return false;
  auto it = g_sh_by_sr.find(rit->second);
  if (it == g_sh_by_sr.end() || !it->second || !it->second->ready || !it->second->bound_to_showroom ||
      !it->second->array_img.view) {
    return false;
  }
  if (!r->graphics_settings().nextgen.any_active()) return false;
  out_cmp = r->shadow_sampler_;
  out_view = it->second->array_img.view;
  return out_cmp != VK_NULL_HANDLE && out_view != VK_NULL_HANDLE;
}

bool Xb1ShadowPass::query_frame_info(const Showroom* sr, Xb1ShadowFrameInfo& out) {
  std::lock_guard<std::mutex> lk(g_sh_mutex);
  auto it = g_sh_by_sr.find(sr);
  if (it == g_sh_by_sr.end() || !it->second || !it->second->ready) return false;
  out = it->second->info;
  return true;
}

void Xb1ShadowPass::record_gpu_world_shadow_casters(Showroom& sr, VkCommandBuffer cmd, VkDescriptorSet frame_set,
                                                    bool include_cutouts) {
  if (!sr.arena_on() || !sr.gpu_world_ || !sr.gpu_world_->has_active_indirect()) {
    Impl::draw_cpu_world_fallback(sr, cmd, frame_set, include_cutouts);
    return;
  }
  Xb1ShadowState* st = nullptr;
  {
    std::lock_guard<std::mutex> lk(g_sh_mutex);
    auto& up = g_sh_by_sr[&sr];
    if (!up) up = std::make_unique<Xb1ShadowState>();
    st = up.get();
    g_sh_by_r[&sr.r_] = &sr;
  }
  if (!Impl::ensure_gpu_shadow_pipes(sr, st->gpu_pipes)) {
    Impl::draw_cpu_world_fallback(sr, cmd, frame_set, include_cutouts);
    return;
  }
  WorldGpu& wg = *sr.gpu_world_;
  const VkDescriptorSet sets[4] = {frame_set, wg.bindless_set(), wg.active_table_set(), wg.active_vis_set()};
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, wg.pipeline_layout(), 0u, 4u, sets, 0u, nullptr);
  struct GpuPush {
    float model[16], sun[4], up[4], swap_pad[4], pad[4];
  } pc{};
  std::memcpy(pc.model, sr.world_transform_, sizeof(pc.model));
  for (int i = 0; i < 3; ++i) pc.sun[i] = sr.world_sun_[i], pc.up[i] = sr.world_up_[i];
  pc.swap_pad[0] = 2.0f;
  vkCmdPushConstants(cmd, wg.pipeline_layout(), VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u,
                     sizeof(pc), &pc);
  const VkDeviceSize zero = 0u;
  const VkBuffer vb = wg.vertex_buffer(), ib = wg.index_buffer();
  vkCmdBindVertexBuffers(cmd, 0u, 1u, &vb, &zero);
  vkCmdBindIndexBuffer(cmd, ib, 0u, VK_INDEX_TYPE_UINT32);
  vkCmdSetDepthBias(cmd, 1.25f, 0.0f, 1.75f);

  const bool use_cnt = sr.r_.draw_indirect_count_supported();
  const VkBuffer cmds = wg.active_commands_buffer(), cnts = wg.active_counts_buffer();
  auto emit_batch = [&](uint32_t b, VkPipeline pipe) {
    const uint32_t cap = wg.active_batch_cap(b);
    if (cap == 0u || !pipe) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    const VkDeviceSize off = VkDeviceSize(b) * WorldGpu::kMaxPerBatch * sizeof(gpuworld::IndirectCommand);
    if (use_cnt) {
      vkCmdDrawIndexedIndirectCount(cmd, cmds, off, cnts, VkDeviceSize(b) * sizeof(uint32_t), cap,
                                    sizeof(gpuworld::IndirectCommand));
    } else {
      vkCmdDrawIndexedIndirect(cmd, cmds, off, cap, sizeof(gpuworld::IndirectCommand));
    }
  };
  emit_batch(gpuworld::kOpaque, st->gpu_pipes.opaque);
  emit_batch(gpuworld::kOpaqueDither, st->gpu_pipes.opaque);
  emit_batch(gpuworld::kOpaqueFar, st->gpu_pipes.opaque);
  if (include_cutouts) {
    emit_batch(gpuworld::kCutout, st->gpu_pipes.cutout);
    emit_batch(gpuworld::kCutoutDecal, st->gpu_pipes.cutout);
  }
  vkCmdSetDepthBias(cmd, 0.0f, 0.0f, 0.0f);
}

void Xb1ShadowPass::Impl::update_cascades(Showroom& sr, State& st, uint32_t slot, double csm_r[4], double pssm_r[3]) {
  shadow_cascade::ShadowWorldPose wpose{};
  const bool has_wpose = shadow_cascade::get_world_pose(&sr, wpose);
  const float* from = sr.shadow_direction_set_ ? sr.shadow_direction_ : sr.world_sun_;
  double raw_sun_w[3] = {has_wpose ? wpose.sun_w[0] : double(from[0]), has_wpose ? wpose.sun_w[1] : double(from[1]),
                         has_wpose ? wpose.sun_w[2] : double(from[2])};
  double sun_w[3]{};
  shadow_cascade::update_host_sun_latch(&sr, raw_sun_w, sr.world_generation_, sun_w);
  const double* m_d = wpose.model_to_world;
  const double eye_w[3] = {has_wpose ? wpose.eye_w[0] : double(sr.frame_.eye[0]),
                           has_wpose ? wpose.eye_w[1] : double(sr.frame_.eye[1]),
                           has_wpose ? wpose.eye_w[2] : double(sr.frame_.eye[2])};
  const float* vp = sr.frame_.view_projection;
  double ahead_w[3] = {m_d[0] * double(vp[3]) + m_d[4] * double(vp[7]) + m_d[8] * double(vp[11]), 0.0,
                       m_d[2] * double(vp[3]) + m_d[6] * double(vp[7]) + m_d[10] * double(vp[11])};
  if (!shadow_cascade::normalize3_d(ahead_w)) ahead_w[0] = 0.0, ahead_w[1] = 0.0, ahead_w[2] = 1.0;

  const float dist_scale = carview::modern::shadow_distance_scale(sr.r_.graphics_settings().shadow_distance);
  csm_r[0] = sr.cockpit_camera_active_ ? 10.0 : 16.0;
  csm_r[1] = 44.0, csm_r[2] = 118.0;
  csm_r[3] = std::clamp(310.0 * double(dist_scale), 240.0, 960.0);
  const double csm_a[4] = {sr.cockpit_camera_active_ ? 0.05 : 0.18, 0.36, 0.45, 0.50};
  pssm_r[0] = 2.6, pssm_r[1] = 5.8, pssm_r[2] = 14.0;
  const double car_w[3] = {m_d[12], m_d[13] + 0.7, m_d[14]};
  const double depth_span = std::max(1200.0, csm_r[3] * 2.5);

  float mats[kTotalLayers][16]{};
  float texels[kTotalLayers]{};
  for (uint32_t c = 0u; c < kCsmLayers; ++c) {
    shadow_cascade::build_stabilized_world_cascade(sun_w, eye_w, ahead_w, m_d, csm_r[c], csm_a[c], depth_span, st.size,
                                                   true, mats[c], texels[c]);
  }
  for (uint32_t p = 0u; p < kPssmLayers; ++p) {
    shadow_cascade::build_stabilized_world_cascade(sun_w, car_w, ahead_w, m_d, pssm_r[p], 0.0, 120.0, st.size, true,
                                                   mats[kCsmLayers + p], texels[kCsmLayers + p]);
  }

  std::memcpy(sr.frame_.shadow_matrix, mats[0], sizeof(mats[0]));
  std::memcpy(sr.frame_.shadow_matrix_mid, mats[1], sizeof(mats[1]));
  std::memcpy(sr.frame_.shadow_matrix_far, mats[2], sizeof(mats[2]));
  sr.frame_.shadow[1] = 1.0f / float(st.size);
  sr.frame_.shadow_bias[0] = std::clamp(1.15f * texels[0], 0.010f, 0.065f);
  sr.frame_.shadow_mid_bias[0] = std::clamp(1.30f * texels[1], 0.025f, 0.14f);
  sr.frame_.shadow_far_bias[0] = std::clamp(1.55f * texels[2], 0.060f, 0.35f);

  st.info.csm4_active = true;
  st.info.pssm_active = sr.draw_car_;
  st.info.csm3_bias = std::clamp(1.80f * texels[3], 0.12f, 0.75f);
  st.info.pssm_inv_size = 1.0f / float(st.size);
  for (uint32_t p = 0u; p < kPssmLayers; ++p) {
    std::memcpy(st.info.pssm_matrix[p], mats[kCsmLayers + p], sizeof(mats[0]));
    st.info.pssm_biases[p] = std::clamp(1.20f * texels[kCsmLayers + p], 0.004f, 0.045f);
  }
  std::memcpy(st.info.csm3_matrix, mats[3], sizeof(mats[3]));
  // Re-sync current frame UBO and active volumetric god-ray shadow matrices with Next-Gen CSM0..2.
  sr.write_frame_ubo(sr.frame_buffer_, slot, sr.frame_);
  if (sr.r_.vol_state_valid_) {
    std::memcpy(sr.r_.vol_state_.shadow_matrix, mats[0], sizeof(mats[0]));
    std::memcpy(sr.r_.vol_state_.shadow_matrix_mid, mats[1], sizeof(mats[1]));
    std::memcpy(sr.r_.vol_state_.shadow_matrix_far, mats[2], sizeof(mats[2]));
    sr.r_.vol_state_.shadow_p[0] = sr.frame_.shadow[0];
    sr.r_.vol_state_.shadow_p[1] = sr.frame_.shadow_mid_bias[1];
  }
  for (uint32_t l = 0u; l < kTotalLayers; ++l) {
    ShowroomFrame sf = sr.frame_;
    std::memcpy(sf.view_projection, mats[l], sizeof(sf.view_projection));
    std::memcpy(sf.transparent_view_projection, mats[l], sizeof(sf.transparent_view_projection));
    std::memcpy(st.layer_ubo.ptr(slot * kTotalLayers + l), &sf, sizeof(ShowroomFrame));
  }
}

bool Xb1ShadowPass::record_nextgen_shadows(Showroom& sr, VkCommandBuffer cmd, uint32_t slot) {
  const bool want_nextgen = !sr.guest_ && sr.r_.graphics_settings().nextgen.any_active() && sr.world_textured_ &&
                            sr.r_.shadow_size_ > 1u && sr.r_.shadow_sampler_ != VK_NULL_HANDLE;
  if (!want_nextgen) {
    bool need_unbind = false;
    {
      std::lock_guard<std::mutex> lk(g_sh_mutex);
      if (auto it = g_sh_by_sr.find(&sr); it != g_sh_by_sr.end() && it->second) {
        it->second->info.csm4_active = false;
        it->second->info.pssm_active = false;
        if (it->second->bound_to_showroom) {
          it->second->bound_to_showroom = false;
          need_unbind = true;
        }
      }
    }
    if (need_unbind) {
      sr.r_.wait_idle();
      sr.refresh_shadow_descriptors();
      sr.r_.update_modern_descriptors();
    }
    return false;
  }

  Xb1ShadowState* st = nullptr;
  {
    std::lock_guard<std::mutex> lk(g_sh_mutex);
    auto& up = g_sh_by_sr[&sr];
    if (!up) up = std::make_unique<Xb1ShadowState>();
    st = up.get();
    g_sh_by_r[&sr.r_] = &sr;
  }
  if (!Impl::ensure_shadow_array(sr, *st, sr.r_.shadow_size_) || !st->sets_ready) return false;
  if (!st->bound_to_showroom) {
    sr.r_.wait_idle();
    st->bound_to_showroom = true;
    sr.refresh_shadow_descriptors();
    sr.r_.update_modern_descriptors();
  }

  double csm_r[4]{};
  double pssm_r[3]{};
  Impl::update_cascades(sr, *st, slot, csm_r, pssm_r);

  const uint32_t active_layers = st->info.pssm_active ? kTotalLayers : kCsmLayers;
  Impl::layer_barrier(cmd, st->array_img.image, 0u, active_layers, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                      VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                      VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                      VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                      VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);

  const VkViewport vp_r{0.0f, 0.0f, float(st->size), float(st->size), 0.0f, 1.0f};
  const VkRect2D sc_r{{0, 0}, {st->size, st->size}};
  for (uint32_t l = 0u; l < active_layers; ++l) {
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = st->layer_views[l], da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = {1.0f, 0u};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = sc_r, ri.layerCount = 1u, ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    vkCmdSetViewport(cmd, 0u, 1u, &vp_r);
    vkCmdSetScissor(cmd, 0u, 1u, &sc_r);
    VkDescriptorSet lset = st->layer_sets[slot][l];
    if (l < kCsmLayers) {
      record_gpu_world_shadow_casters(sr, cmd, lset, l < 3u);
      Impl::draw_cascade_cars(sr, cmd, slot, lset, float(csm_r[l]) + 16.0f);
    } else {
      Impl::draw_cascade_cars(sr, cmd, slot, lset, float(pssm_r[l - kCsmLayers]) + 6.0f);
      if (l == kCsmLayers + 2u) record_gpu_world_shadow_casters(sr, cmd, lset, false);
    }
    vkCmdEndRendering(cmd);
  }

  Impl::layer_barrier(cmd, st->array_img.image, 0u, active_layers, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                      VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                      VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  sr.shadow_atlas_valid_ = true;
  sr.shadow_atlas_world_gen_ = sr.world_generation_;
  return true;
}

}  // namespace carview
