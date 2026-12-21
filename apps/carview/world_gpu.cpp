#include "world_gpu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <vk_mem_alloc.h>

#include "hiz_gen_comp_spv.h"
#include "render/world_upload_scheduler.h"
#include "showroom.h"  // WorldVertex
#include "tree_cull_comp_spv.h"
#include "world_cull_comp_spv.h"
#include "world_gpu_frag_spv.h"
#include "world_gpu_opaque_frag_spv.h"
#include "world_gpu_vert_spv.h"
#include "world_tree_gpu_vert_spv.h"

namespace carview {

namespace {
#define WG_TRY(call, what)                                                        \
  do {                                                                            \
    const VkResult wg_r = (call);                                                 \
    if (wg_r != VK_SUCCESS) {                                                     \
      error = std::string(what) + " failed (" + std::to_string(int(wg_r)) + ")";  \
      return false;                                                               \
    }                                                                             \
  } while (0)

void buffer_barrier(VkCommandBuffer cmd, VkBuffer buffer, VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access,
                    VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access) {
  VkBufferMemoryBarrier2 b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
  b.srcStageMask = src_stage;
  b.srcAccessMask = src_access;
  b.dstStageMask = dst_stage;
  b.dstAccessMask = dst_access;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.buffer = buffer;
  b.size = VK_WHOLE_SIZE;
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.bufferMemoryBarrierCount = 1;
  dep.pBufferMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

void img_barrier(VkCommandBuffer cmd, VkImage image, VkImageLayout old_layout, VkImageLayout new_layout,
                 VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
                 VkAccessFlags2 dst_access, uint32_t base_mip, uint32_t mip_count) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = src_stage;
  b.srcAccessMask = src_access;
  b.dstStageMask = dst_stage;
  b.dstAccessMask = dst_access;
  b.oldLayout = old_layout;
  b.newLayout = new_layout;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = image;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, base_mip, mip_count, 0, 1};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1;
  dep.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

struct CullUniformsGpu {
  float planes[4][4];
  float eye_reach[4];
  uint32_t info[4];
  float prev_vp[16];
  uint32_t hiz_info[4];
  float lod_bands[4];
};
static_assert(sizeof(CullUniformsGpu) == 192);

constexpr VkDeviceSize kCountsBytes = VkDeviceSize(gpuworld::kBatchCount) * 3u * sizeof(uint32_t);

bool hiz_camera_stable_cpu(const gpuworld::CullView& view) {
  // Tighter stability gate (2.5 deg turn, 1.5 m eye step) prevents 1-frame previous-frame Hi-Z
  // occlusion popping when cresting hills or rounding walls at speed.
  constexpr float kHizMaxTurnCos = 0.99904822f;  // cos(2.5 deg)
  const float cx = view.planes[0][0] + view.planes[1][0];
  const float cy = view.planes[0][1] + view.planes[1][1];
  const float cz = view.planes[0][2] + view.planes[1][2];
  const float px = view.prev_vp[3];
  const float py = view.prev_vp[7];
  const float pz = view.prev_vp[11];
  const float cl2 = cx * cx + cy * cy + cz * cz;
  const float pl2 = px * px + py * py + pz * pz;
  if (cl2 < 1e-6f || pl2 < 1e-6f) return false;
  const float dot_fwd = (cx * px + cy * py + cz * pz) / std::sqrt(cl2 * pl2);
  if (dot_fwd < kHizMaxTurnCos) return false;
  const float ex = view.eye[0], ey = view.eye[1], ez = view.eye[2];
  const float pex = view.prev_vp[0] * ex + view.prev_vp[4] * ey + view.prev_vp[8] * ez + view.prev_vp[12];
  const float pey = view.prev_vp[1] * ex + view.prev_vp[5] * ey + view.prev_vp[9] * ez + view.prev_vp[13];
  const float pew = view.prev_vp[3] * ex + view.prev_vp[7] * ey + view.prev_vp[11] * ez + view.prev_vp[15];
  if (std::fabs(pew) > 1.5f || (pex * pex + pey * pey) > 2.25f) return false;
  return true;
}

}  // namespace

WorldGpu::~WorldGpu() {
  VkDevice d = r_.device_;
  if (!d) return;
  std::lock_guard<std::mutex> lock(mutex_);
  for (Generation& g : table_gens_) destroy_generation(g, false);
  table_gens_.clear();
  active_gen_ = -1;
  for (SlotBuffers& s : slots_) {
    if (s.stats_mapped) vmaUnmapMemory(r_.allocator_, s.stats.allocation);
    if (s.tree_stats_mapped) vmaUnmapMemory(r_.allocator_, s.tree_stats.allocation);
    r_.destroy_buffer(s.commands);
    r_.destroy_buffer(s.counts);
    r_.destroy_buffer(s.stats);
    r_.destroy_buffer(s.cull_ubo);
    r_.destroy_buffer(s.tree_cull_ubo);
    r_.destroy_buffer(s.tree_vis);
    r_.destroy_buffer(s.tree_cmd);
    r_.destroy_buffer(s.tree_stats);
    if (s.pool) vkDestroyDescriptorPool(d, s.pool, nullptr);
  }
  for (VkImageView v : hiz_mip_views_) {
    if (v) vkDestroyImageView(d, v, nullptr);
  }
  if (hiz_sampler_) vkDestroySampler(d, hiz_sampler_, nullptr);
  if (clamp_sampler_) vkDestroySampler(d, clamp_sampler_, nullptr);
  r_.destroy_image(hiz_image_);
  for (VkPipeline p :
       {opaque_, opaque_after_z_, opaque_dither_, z_prepass_, coverage_, tree_coverage_, opaque_day_,
        opaque_after_z_day_, opaque_dither_day_, coverage_day_, tree_coverage_day_, cull_, tree_cull_, hiz_gen_}) {
    if (p) vkDestroyPipeline(d, p, nullptr);
  }
  if (layout_) vkDestroyPipelineLayout(d, layout_, nullptr);
  if (cull_pipeline_layout_) vkDestroyPipelineLayout(d, cull_pipeline_layout_, nullptr);
  if (hiz_pipeline_layout_) vkDestroyPipelineLayout(d, hiz_pipeline_layout_, nullptr);
  if (bindless_pool_) vkDestroyDescriptorPool(d, bindless_pool_, nullptr);
  if (table_pool_) vkDestroyDescriptorPool(d, table_pool_, nullptr);
  if (vis_pool_) vkDestroyDescriptorPool(d, vis_pool_, nullptr);
  if (bindless_layout_) vkDestroyDescriptorSetLayout(d, bindless_layout_, nullptr);
  if (table_layout_) vkDestroyDescriptorSetLayout(d, table_layout_, nullptr);
  if (vis_layout_) vkDestroyDescriptorSetLayout(d, vis_layout_, nullptr);
  if (cull_layout_) vkDestroyDescriptorSetLayout(d, cull_layout_, nullptr);
  if (hiz_set_layout_) vkDestroyDescriptorSetLayout(d, hiz_set_layout_, nullptr);
  r_.destroy_buffer(vertices_);
  r_.destroy_buffer(indices_);
  r_.destroy_buffer(empty_ssbo_);
  pvs_lod_buf_.destroy(r_.allocator_);
}

VkDeviceSize WorldGpu::arena_bytes() const { return vertices_.size + indices_.size; }

bool WorldGpu::rebuild_pipelines(std::string& error) {
  if (!ready_ || !r_.device_) return true;
  VkDevice d = r_.device_;
  std::lock_guard<std::mutex> lock(mutex_);
  for (VkPipeline* p : {&opaque_, &opaque_after_z_, &opaque_dither_, &z_prepass_, &coverage_, &tree_coverage_,
                        &opaque_day_, &opaque_after_z_day_, &opaque_dither_day_, &coverage_day_, &tree_coverage_day_,
                        &cull_, &tree_cull_, &hiz_gen_}) {
    if (*p) {
      vkDestroyPipeline(d, *p, nullptr);
      *p = VK_NULL_HANDLE;
    }
  }
  hiz_valid_ = false;
  return create_pipelines(error);
}

namespace {
void update_bindless_sampler(VkDevice device, VkDescriptorSet set, uint32_t binding, VkSampler sampler) {
  VkDescriptorImageInfo info{sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
  VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  w.dstSet = set;
  w.dstBinding = binding;
  w.descriptorCount = 1;
  w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  w.pImageInfo = &info;
  vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
}

VkSamplerCreateInfo make_clamp_sampler_info(float max_lod) {
  VkSamplerCreateInfo cs{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  cs.magFilter = cs.minFilter = VK_FILTER_LINEAR;
  cs.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
  cs.addressModeU = cs.addressModeV = cs.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  cs.maxLod = max_lod;
  cs.maxAnisotropy = 1.0f;
  return cs;
}
}  // namespace

void WorldGpu::set_sampler(VkSampler sampler) {
  if (!ready_ || !r_.device_ || !bindless_set_ || !sampler) return;
  setup_.sampler = sampler;
  update_bindless_sampler(r_.device_, bindless_set_, 0, sampler);
}

void WorldGpu::rebuild_clamp_sampler() {
  if (!ready_ || !r_.device_ || !bindless_set_) return;
  const VkSamplerCreateInfo cs = make_clamp_sampler_info(r_.sampler_max_lod());
  VkSampler next = VK_NULL_HANDLE;
  if (vkCreateSampler(r_.device_, &cs, nullptr, &next) != VK_SUCCESS) return;
  VkSampler old = clamp_sampler_;
  clamp_sampler_ = next;
  update_bindless_sampler(r_.device_, bindless_set_, 2, clamp_sampler_);
  if (old) vkDestroySampler(r_.device_, old, nullptr);
}

void WorldGpu::set_world_fade(float lod0, float band, float edge_start, float edge_end, float prop_reach) {
  world_fade_[0] = lod0;
  world_fade_[1] = band;
  world_fade_[2] = edge_start;
  world_fade_[3] = edge_end;
  prop_reach_ = std::max(prop_reach, 1.0f);
  has_world_fade_ = true;
}

bool WorldGpu::init(const Setup& setup, std::string& error) {
  setup_ = setup;
  VkDevice d = r_.device_;
  resident_.reset(setup.vertex_capacity, setup.index_capacity);
  const VkBufferUsageFlags rt_geom_flags =
      r_.rt_supported()
          ? (VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
             VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
             VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)
          : 0u;
  if (!r_.create_buffer(VkDeviceSize(setup.vertex_capacity) * sizeof(WorldVertex),
                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | rt_geom_flags,
                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, vertices_) ||
      !r_.create_buffer(VkDeviceSize(setup.index_capacity) * sizeof(uint32_t),
                        VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | rt_geom_flags,
                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, indices_) ||
      !r_.create_buffer(64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, empty_ssbo_)) {
    error = "world arena buffers";
    return false;
  }
  // Split bindless array (set 1): 0=mutable REPEAT sampler, 1=SAMPLED_IMAGE[kMaxTextures],
  // 2=CLAMP_TO_EDGE sampler (Light_Map/AO/Splat, avoids tile seams within 16-sampler limit).
  {
    const VkSamplerCreateInfo cs = make_clamp_sampler_info(r_.sampler_max_lod());
    WG_TRY(vkCreateSampler(d, &cs, nullptr, &clamp_sampler_), "world clamp sampler");
    const VkShaderStageFlags bindless_stages =
        VK_SHADER_STAGE_FRAGMENT_BIT | (r_.rt_supported() ? VK_SHADER_STAGE_COMPUTE_BIT : 0u);
    const VkDescriptorSetLayoutBinding bindings[3] = {
        {0, VK_DESCRIPTOR_TYPE_SAMPLER, 1, bindless_stages, nullptr},
        {1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, kMaxTextures, bindless_stages, nullptr},
        {2, VK_DESCRIPTOR_TYPE_SAMPLER, 1, bindless_stages, nullptr},
    };
    const VkDescriptorBindingFlags flags[3] = {
        0,
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT |
            VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT,
        0,
    };
    VkDescriptorSetLayoutBindingFlagsCreateInfo bf{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
    bf.bindingCount = 3;
    bf.pBindingFlags = flags;
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.pNext = &bf;
    li.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    li.bindingCount = 3;
    li.pBindings = bindings;
    WG_TRY(vkCreateDescriptorSetLayout(d, &li, nullptr, &bindless_layout_), "bindless layout");
    const VkDescriptorPoolSize sizes[2] = {
        {VK_DESCRIPTOR_TYPE_SAMPLER, 2},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, kMaxTextures},
    };
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    pi.maxSets = 1;
    pi.poolSizeCount = 2;
    pi.pPoolSizes = sizes;
    WG_TRY(vkCreateDescriptorPool(d, &pi, nullptr, &bindless_pool_), "bindless pool");
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = bindless_pool_;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &bindless_layout_;
    WG_TRY(vkAllocateDescriptorSets(d, &ai, &bindless_set_), "bindless set");
    VkDescriptorImageInfo samp_info{setup.sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
    VkDescriptorImageInfo clamp_info{clamp_sampler_, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
    std::vector<VkDescriptorImageInfo> infos(kMaxTextures,
                                             {VK_NULL_HANDLE, setup.white, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
    infos[kDefaultBlack].imageView = setup.black;
    infos[kDefaultFlatNormal].imageView = setup.flat_normal ? setup.flat_normal : setup.white;
    VkWriteDescriptorSet writes[3]{};
    writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[0].dstSet = bindless_set_;
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    writes[0].pImageInfo = &samp_info;
    writes[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[1].dstSet = bindless_set_;
    writes[1].dstBinding = 1;
    writes[1].descriptorCount = kMaxTextures;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[1].pImageInfo = infos.data();
    writes[2] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[2].dstSet = bindless_set_;
    writes[2].dstBinding = 2;
    writes[2].descriptorCount = 1;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    writes[2].pImageInfo = &clamp_info;
    vkUpdateDescriptorSets(d, 3, writes, 0, nullptr);
  }
  // Table (set 2), visible tree indices (set 3), cull pass (layout), and hiz pass (layout).
  {
    VkDescriptorSetLayoutBinding tb[2] = {
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 2;
    li.pBindings = tb;
    WG_TRY(vkCreateDescriptorSetLayout(d, &li, nullptr, &table_layout_), "table layout");
    VkDescriptorSetLayoutBinding vb{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
    li.bindingCount = 1;
    li.pBindings = &vb;
    WG_TRY(vkCreateDescriptorSetLayout(d, &li, nullptr, &vis_layout_), "vis layout");
    VkDescriptorSetLayoutBinding cb[6] = {
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    li.bindingCount = 6;
    li.pBindings = cb;
    WG_TRY(vkCreateDescriptorSetLayout(d, &li, nullptr, &cull_layout_), "cull layout");
    VkDescriptorSetLayoutBinding hb[6] = {
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {5, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    li.bindingCount = 6;
    li.pBindings = hb;
    WG_TRY(vkCreateDescriptorSetLayout(d, &li, nullptr, &hiz_set_layout_), "hiz layout");
    const VkDescriptorPoolSize tsize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 128};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    pi.maxSets = 64;
    pi.poolSizeCount = 1;
    pi.pPoolSizes = &tsize;
    WG_TRY(vkCreateDescriptorPool(d, &pi, nullptr, &table_pool_), "table pool");

    const VkDescriptorPoolSize vsize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, Renderer::kFramesInFlight};
    pi.flags = 0;
    pi.maxSets = Renderer::kFramesInFlight;
    pi.pPoolSizes = &vsize;
    WG_TRY(vkCreateDescriptorPool(d, &pi, nullptr, &vis_pool_), "vis pool");
  }
  const VkDescriptorSetLayout set_layouts[4] = {setup.frame_layout, bindless_layout_, table_layout_, vis_layout_};
  VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 128};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount = 4;
  pl.pSetLayouts = set_layouts;
  pl.pushConstantRangeCount = 1;
  pl.pPushConstantRanges = &push;
  WG_TRY(vkCreatePipelineLayout(d, &pl, nullptr, &layout_), "world gpu pipeline layout");

  pl.setLayoutCount = 1;
  pl.pSetLayouts = &cull_layout_;
  pl.pushConstantRangeCount = 0;
  pl.pPushConstantRanges = nullptr;
  WG_TRY(vkCreatePipelineLayout(d, &pl, nullptr, &cull_pipeline_layout_), "cull pipeline layout");

  VkPushConstantRange hpush{VK_SHADER_STAGE_COMPUTE_BIT, 0, 24};
  pl.setLayoutCount = 1;
  pl.pSetLayouts = &hiz_set_layout_;
  pl.pushConstantRangeCount = 1;
  pl.pPushConstantRanges = &hpush;
  WG_TRY(vkCreatePipelineLayout(d, &pl, nullptr, &hiz_pipeline_layout_), "hiz pipeline layout");

  if (!create_hiz(error) || !create_pipelines(error) || !create_buffers(error)) return false;
  ready_ = true;
  return true;
}

bool WorldGpu::create_hiz(std::string& error) {
  VkDevice d = r_.device_;
  // RG32F stores dual-channel depth bounds: .r = conservative farthest Z (occlusion culling),
  // .g = conservative nearest Z (Hi-Z SSR acceleration).
  if (!r_.create_image(kHizWidth, kHizHeight, kHizMips, VK_FORMAT_R32G32_SFLOAT, VK_SAMPLE_COUNT_1_BIT,
                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                       VK_IMAGE_ASPECT_COLOR_BIT, hiz_image_)) {
    error = "hiz image";
    return false;
  }
  for (uint32_t m = 0; m < kHizMips; ++m) {
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = hiz_image_.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R32G32_SFLOAT;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, m, 1, 0, 1};
    WG_TRY(vkCreateImageView(d, &vi, nullptr, &hiz_mip_views_[m]), "hiz mip view");
  }
  VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  si.magFilter = VK_FILTER_NEAREST;
  si.minFilter = VK_FILTER_NEAREST;
  si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  si.maxLod = float(kHizMips - 1);
  WG_TRY(vkCreateSampler(d, &si, nullptr, &hiz_sampler_), "hiz sampler");

  const bool ok = r_.submit_once([&](VkCommandBuffer cmd) {
    img_barrier(cmd, hiz_image_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT, 0, kHizMips);
    const float clear_z = r_.reverse_z() ? 0.0f : 1.0f;
    const VkClearColorValue clr{{clear_z, clear_z, 0.0f, 0.0f}};
    const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0, kHizMips, 0, 1};
    vkCmdClearColorImage(cmd, hiz_image_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clr, 1, &rng);
    img_barrier(cmd, hiz_image_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, 0, kHizMips);
  });
  if (!ok) {
    error = "hiz init clear";
    return false;
  }
  r_.set_hiz_dimensions(kHizWidth, kHizHeight, kHizMips);
  hiz_valid_ = false;
  return true;
}

bool WorldGpu::create_pipelines(std::string& error) {
  VkDevice d = r_.device_;
  auto module = [&](const uint32_t* code, size_t bytes, VkShaderModule& out) {
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = bytes;
    info.pCode = code;
    return vkCreateShaderModule(d, &info, nullptr, &out);
  };
  VkShaderModule vert = VK_NULL_HANDLE, tree_vert = VK_NULL_HANDLE, frag = VK_NULL_HANDLE,
                 frag_opaque = VK_NULL_HANDLE, cull_comp = VK_NULL_HANDLE, tree_comp = VK_NULL_HANDLE,
                 hiz_comp = VK_NULL_HANDLE;
  WG_TRY(module(kWorld_gpu_vert_spv, sizeof(kWorld_gpu_vert_spv), vert), "world_gpu.vert");
  WG_TRY(module(kWorld_tree_gpu_vert_spv, sizeof(kWorld_tree_gpu_vert_spv), tree_vert), "world_tree_gpu.vert");
  WG_TRY(module(kWorld_gpu_frag_spv, sizeof(kWorld_gpu_frag_spv), frag), "world_gpu.frag");
  WG_TRY(module(kWorld_gpu_opaque_frag_spv, sizeof(kWorld_gpu_opaque_frag_spv), frag_opaque), "world_gpu_opaque.frag");
  WG_TRY(module(kWorld_cull_comp_spv, sizeof(kWorld_cull_comp_spv), cull_comp), "world_cull.comp");
  WG_TRY(module(kTree_cull_comp_spv, sizeof(kTree_cull_comp_spv), tree_comp), "tree_cull.comp");
  WG_TRY(module(kHiz_gen_comp_spv, sizeof(kHiz_gen_comp_spv), hiz_comp), "hiz_gen.comp");

  std::vector<std::function<VkResult(VkPipelineCache)>> tasks;
  tasks.reserve(9);
  auto queue_comp = [&](VkShaderModule mod, VkPipelineLayout playout, VkPipeline& out) {
    VkPipeline* dst = &out;
    tasks.emplace_back([d, mod, playout, dst](VkPipelineCache cache) -> VkResult {
      VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
      ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, mod,
                  "main", nullptr};
      ci.layout = playout;
      return vkCreateComputePipelines(d, cache, 1, &ci, nullptr, dst);
    });
  };
  queue_comp(cull_comp, cull_pipeline_layout_, cull_);
  queue_comp(tree_comp, cull_pipeline_layout_, tree_cull_);
  queue_comp(hiz_comp, hiz_pipeline_layout_, hiz_gen_);

  const auto& gs = r_.graphics_settings();
  struct WorldGpuSpec {
    VkBool32 linear_out, reverse_z, mobile_fast, enable_pcss, enable_hex, enable_car_detail, env_probe;
    int32_t world_pass_mode;
    VkBool32 three_cascades, enable_ssr, day_only;
  };
  const VkSpecializationMapEntry vert_spec_entries[1] = {{1, offsetof(WorldGpuSpec, reverse_z), sizeof(VkBool32)}};
  const VkSpecializationMapEntry frag_spec_entries[9] = {
      {0, offsetof(WorldGpuSpec, linear_out), sizeof(VkBool32)},
      {2, offsetof(WorldGpuSpec, mobile_fast), sizeof(VkBool32)},
      {3, offsetof(WorldGpuSpec, enable_pcss), sizeof(VkBool32)},
      {4, offsetof(WorldGpuSpec, enable_hex), sizeof(VkBool32)},
      {6, offsetof(WorldGpuSpec, env_probe), sizeof(VkBool32)},
      {7, offsetof(WorldGpuSpec, world_pass_mode), sizeof(int32_t)},
      {8, offsetof(WorldGpuSpec, three_cascades), sizeof(VkBool32)},
      {9, offsetof(WorldGpuSpec, enable_ssr), sizeof(VkBool32)},
      {12, offsetof(WorldGpuSpec, day_only), sizeof(VkBool32)},
  };
  auto make_spec = [&](int32_t pass_mode, bool day_only) -> WorldGpuSpec {
    return {r_.post() ? VK_TRUE : VK_FALSE,
            r_.reverse_z() ? VK_TRUE : VK_FALSE,
            VK_FALSE,
            gs.shadow_pcss != carview::modern::ShadowPcss::kOff ? VK_TRUE : VK_FALSE,
            gs.hex_tiling ? VK_TRUE : VK_FALSE,
            gs.car_detail ? VK_TRUE : VK_FALSE,
            VK_FALSE,
            pass_mode,
            r_.shadow_cascades_ >= 3u ? VK_TRUE : VK_FALSE,
            gs.ssr != carview::modern::SsrQuality::kOff ? VK_TRUE : VK_FALSE,
            day_only ? VK_TRUE : VK_FALSE};
  };
  const WorldGpuSpec spec_opaque_data = make_spec(0, false), spec_dither_data = make_spec(1, false),
                     spec_cov_data = make_spec(2, false), spec_opaque_day_data = make_spec(0, true),
                     spec_dither_day_data = make_spec(1, true), spec_cov_day_data = make_spec(2, true);
  const VkSpecializationInfo vert_spec{1, vert_spec_entries, sizeof spec_opaque_data, &spec_opaque_data};
  const VkSpecializationInfo spec_opaque{9, frag_spec_entries, sizeof spec_opaque_data, &spec_opaque_data};
  const VkSpecializationInfo spec_dither{9, frag_spec_entries, sizeof spec_dither_data, &spec_dither_data};
  const VkSpecializationInfo spec_cov{9, frag_spec_entries, sizeof spec_cov_data, &spec_cov_data};
  const VkSpecializationInfo spec_opaque_day{9, frag_spec_entries, sizeof spec_opaque_day_data, &spec_opaque_day_data};
  const VkSpecializationInfo spec_dither_day{9, frag_spec_entries, sizeof spec_dither_day_data, &spec_dither_day_data};
  const VkSpecializationInfo spec_cov_day{9, frag_spec_entries, sizeof spec_cov_day_data, &spec_cov_day_data};

  VkVertexInputBindingDescription binding{0, sizeof(WorldVertex), VK_VERTEX_INPUT_RATE_VERTEX};
  const VkVertexInputAttributeDescription attributes[7] = {
      {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(WorldVertex, position)},
      {1, 0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(WorldVertex, normal)},
      {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVertex, uv0)},
      {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVertex, uv1)},
      {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(WorldVertex, colour)},
      {5, 0, VK_FORMAT_R16G16B16A16_SINT, offsetof(WorldVertex, centre)},
      {6, 0, VK_FORMAT_R16G16_SFLOAT, offsetof(WorldVertex, uv2)}};
  VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  input.vertexBindingDescriptionCount = 1;
  input.pVertexBindingDescriptions = &binding;
  input.vertexAttributeDescriptionCount = 7;
  input.pVertexAttributeDescriptions = attributes;
  VkPipelineVertexInputStateCreateInfo empty_input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};

  VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  viewport.viewportCount = viewport.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  raster.polygonMode = VK_POLYGON_MODE_FILL;
  // world_transform_ includes the game->render Z mirror (det = -1), flipping scenery CCW to CW.
  raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
  raster.lineWidth = 1.0f;
  raster.depthBiasEnable = VK_TRUE;
  const VkDynamicState dyn[4] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS,
                                 VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR};
  VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dynamic.dynamicStateCount = r_.vrs_supported() ? 4u : 3u;
  dynamic.pDynamicStates = dyn;
  VkPipelineColorBlendAttachmentState attachment{};
  attachment.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  blend.attachmentCount = 1;
  blend.pAttachments = &attachment;

  const VkFormat color_format = r_.scene_format();
  auto queue_gfx = [&](VkShaderModule vs, VkShaderModule fs, const VkPipelineVertexInputStateCreateInfo& vi,
                       VkCullModeFlags cull, bool coverage, bool depth_write, VkCompareOp depth_op, bool color_out,
                       const VkSpecializationInfo* spec_ptr, VkPipeline& out) {
    const VkPipelineVertexInputStateCreateInfo* vi_ptr = &vi;
    VkPipeline* dst = &out;
    tasks.emplace_back([&, vs, fs, vi_ptr, cull, coverage, depth_write, depth_op, color_out, spec_ptr,
                        dst](VkPipelineCache cache) -> VkResult {
      const VkPipelineShaderStageCreateInfo stages[2] = {
          {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main",
           &vert_spec},
          {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main",
           spec_ptr}};
      VkPipelineRasterizationStateCreateInfo rstate = raster;
      rstate.cullMode = cull;
      VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
      multisample.rasterizationSamples = r_.samples_;
      multisample.alphaToCoverageEnable = (coverage && r_.samples_ != VK_SAMPLE_COUNT_1_BIT) ? VK_TRUE : VK_FALSE;
      VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
      depth.depthTestEnable = VK_TRUE;
      depth.depthWriteEnable = depth_write ? VK_TRUE : VK_FALSE;
      depth.depthCompareOp = depth_op;
      VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
      rendering.colorAttachmentCount = color_out ? 1u : 0u;
      rendering.pColorAttachmentFormats = color_out ? &color_format : nullptr;
      rendering.depthAttachmentFormat = r_.depth_format_;
      VkPipelineColorBlendAttachmentState catt = attachment;
      if (coverage && r_.post()) {
        // Alpha-to-coverage consumes fragment .a before colorWriteMask; keeping A_BIT off prevents
        // matte foliage/trees from stamping gloss into hdr_.a for Hi-Z SSR.
        catt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
      }
      VkPipelineColorBlendStateCreateInfo cblend = blend;
      cblend.attachmentCount = color_out ? 1u : 0u;
      cblend.pAttachments = color_out ? &catt : nullptr;
      VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
      info.pNext = &rendering;
      info.stageCount = fs ? 2u : 1u;
      info.pStages = stages;
      info.pVertexInputState = vi_ptr;
      info.pInputAssemblyState = &assembly;
      info.pViewportState = &viewport;
      info.pRasterizationState = &rstate;
      info.pMultisampleState = &multisample;
      info.pDepthStencilState = &depth;
      info.pColorBlendState = &cblend;
      info.pDynamicState = &dynamic;
      info.layout = layout_;
      return vkCreateGraphicsPipelines(d, cache, 1, &info, nullptr, dst);
    });
  };

  const VkCullModeFlags opaque_cull = r_.backface_cull() ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
  const VkCompareOp less_eq = r_.reverse_z() ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_LESS_OR_EQUAL;
  queue_gfx(vert, frag_opaque, input, opaque_cull, false, true, less_eq, true, &spec_opaque, opaque_);
  queue_gfx(vert, frag_opaque, input, opaque_cull, false, false, VK_COMPARE_OP_EQUAL, true, &spec_opaque, opaque_after_z_);
  queue_gfx(vert, frag, input, opaque_cull, false, true, less_eq, true, &spec_dither, opaque_dither_);
  queue_gfx(vert, VK_NULL_HANDLE, input, opaque_cull, false, true, less_eq, false, &spec_opaque, z_prepass_);
  queue_gfx(vert, frag, input, VK_CULL_MODE_NONE, true, true, less_eq, true, &spec_cov, coverage_);
  queue_gfx(tree_vert, frag, empty_input, VK_CULL_MODE_NONE, true, true, less_eq, true, &spec_cov, tree_coverage_);
  queue_gfx(vert, frag_opaque, input, opaque_cull, false, true, less_eq, true, &spec_opaque_day, opaque_day_);
  queue_gfx(vert, frag_opaque, input, opaque_cull, false, false, VK_COMPARE_OP_EQUAL, true, &spec_opaque_day,
            opaque_after_z_day_);
  queue_gfx(vert, frag, input, opaque_cull, false, true, less_eq, true, &spec_dither_day, opaque_dither_day_);
  queue_gfx(vert, frag, input, VK_CULL_MODE_NONE, true, true, less_eq, true, &spec_cov_day, coverage_day_);
  queue_gfx(tree_vert, frag, empty_input, VK_CULL_MODE_NONE, true, true, less_eq, true, &spec_cov_day,
            tree_coverage_day_);

  const bool pipes_ok = r_.compile_pipelines_parallel(tasks, error);

  vkDestroyShaderModule(d, vert, nullptr);
  vkDestroyShaderModule(d, tree_vert, nullptr);
  vkDestroyShaderModule(d, frag, nullptr);
  vkDestroyShaderModule(d, frag_opaque, nullptr);
  vkDestroyShaderModule(d, cull_comp, nullptr);
  vkDestroyShaderModule(d, tree_comp, nullptr);
  vkDestroyShaderModule(d, hiz_comp, nullptr);
  return pipes_ok;
}

bool WorldGpu::create_buffers(std::string& error) {
  VkDevice d = r_.device_;
  for (SlotBuffers& s : slots_) {
    if (!r_.create_buffer(VkDeviceSize(gpuworld::kBatchCount) * kMaxPerBatch * sizeof(gpuworld::IndirectCommand),
                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                              VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, s.commands) ||
        !r_.create_buffer(kCountsBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                                            VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, s.counts) ||
        !r_.create_buffer(kCountsBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, s.stats) ||
        !r_.create_buffer(sizeof(CullUniformsGpu),
                          VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, s.cull_ubo) ||
        !r_.create_buffer(sizeof(CullUniformsGpu),
                          VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, s.tree_cull_ubo) ||
        !r_.create_buffer(VkDeviceSize(kMaxTrees) * sizeof(uint32_t),
                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, s.tree_vis) ||
        !r_.create_buffer(16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                                  VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, s.tree_cmd) ||
        !r_.create_buffer(16, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, s.tree_stats) ||
        vmaMapMemory(r_.allocator_, s.stats.allocation, &s.stats_mapped) != VK_SUCCESS ||
        vmaMapMemory(r_.allocator_, s.tree_stats.allocation, &s.tree_stats_mapped) != VK_SUCCESS) {
      error = "world cull buffers";
      s.stats_mapped = s.tree_stats_mapped = nullptr;
      return false;
    }
    std::memset(s.stats_mapped, 0, size_t(kCountsBytes));
    std::memset(s.tree_stats_mapped, 0, 16);

    const VkDescriptorPoolSize sizes[4] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 8},
                                           {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 + kHizMips},
                                           {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2},
                                           {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, kHizMips}};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = 2 + kHizMips;
    pi.poolSizeCount = 4;
    pi.pPoolSizes = sizes;
    WG_TRY(vkCreateDescriptorPool(d, &pi, nullptr, &s.pool), "cull pool");

    // Pre-allocate persistent cull_draw_set, cull_tree_set, and hiz_sets[0..9] ONCE per slot
    // (eliminates per-frame vkResetDescriptorPool + 12 set allocations + 30 descriptor writes).
    const VkDescriptorSetLayout cull_layouts[2] = {cull_layout_, cull_layout_};
    VkDescriptorSet cull_pair[2] = {};
    VkDescriptorSetAllocateInfo cai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    cai.descriptorPool = s.pool;
    cai.descriptorSetCount = 2;
    cai.pSetLayouts = cull_layouts;
    WG_TRY(vkAllocateDescriptorSets(d, &cai, cull_pair), "cull sets");
    s.cull_draw_set = cull_pair[0];
    s.cull_tree_set = cull_pair[1];

    const VkDescriptorImageInfo hiz_ro{hiz_sampler_, hiz_image_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    auto init_cull_set = [&](VkDescriptorSet dst_set, VkBuffer b1, VkBuffer b2, VkBuffer ubo) {
      const VkDescriptorBufferInfo bi0{empty_ssbo_.buffer, 0, VK_WHOLE_SIZE}, bi1{b1, 0, VK_WHOLE_SIZE},
          bi2{b2, 0, VK_WHOLE_SIZE}, ubi{ubo, 0, sizeof(CullUniformsGpu)};
      VkWriteDescriptorSet ws[6] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dst_set, 0, 0, 1,
                                     VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bi0, nullptr},
                                    {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dst_set, 1, 0, 1,
                                     VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bi1, nullptr},
                                    {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dst_set, 2, 0, 1,
                                     VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bi2, nullptr},
                                    {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dst_set, 3, 0, 1,
                                     VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &hiz_ro, nullptr, nullptr},
                                    {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dst_set, 4, 0, 1,
                                     VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &ubi, nullptr},
                                    {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dst_set, 5, 0, 1,
                                     VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bi0, nullptr}};
      vkUpdateDescriptorSets(d, 6, ws, 0, nullptr);
    };
    init_cull_set(s.cull_draw_set, s.commands.buffer, s.counts.buffer, s.cull_ubo.buffer);
    init_cull_set(s.cull_tree_set, s.tree_vis.buffer, s.tree_cmd.buffer, s.tree_cull_ubo.buffer);
    s.bound_table_buf = s.bound_trees_buf = s.bound_pvs_lod_buf = empty_ssbo_.buffer;
    std::array<VkDescriptorSetLayout, 2> hiz_layouts = {hiz_set_layout_, hiz_set_layout_};
    VkDescriptorSetAllocateInfo hai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    hai.descriptorPool = s.pool;
    hai.descriptorSetCount = 2;
    hai.pSetLayouts = hiz_layouts.data();
    WG_TRY(vkAllocateDescriptorSets(d, &hai, s.hiz_sets.data()), "hiz sets");
    // 2-dispatch LDS SPD Hi-Z sets: [0] depth->mips 0..4, [1] mip 4->mips 5..9.
    std::array<VkDescriptorImageInfo, kHizMips> dst_infos{};
    for (uint32_t m = 0; m < kHizMips; ++m) {
      dst_infos[m] = {VK_NULL_HANDLE, hiz_mip_views_[m], VK_IMAGE_LAYOUT_GENERAL};
    }
    const VkDescriptorImageInfo pass1_src_info{hiz_sampler_, hiz_mip_views_[4],
                                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    std::vector<VkWriteDescriptorSet> hw;
    hw.reserve(11);
    for (uint32_t k = 0; k < 5u; ++k) {
      hw.push_back({VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s.hiz_sets[0], 1u + k, 0, 1,
                    VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &dst_infos[k], nullptr, nullptr});
      hw.push_back({VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s.hiz_sets[1], 1u + k, 0, 1,
                    VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &dst_infos[5u + k], nullptr, nullptr});
    }
    hw.push_back({VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s.hiz_sets[1], 0, 0, 1,
                  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &pass1_src_info, nullptr, nullptr});
    vkUpdateDescriptorSets(d, uint32_t(hw.size()), hw.data(), 0, nullptr);
    s.bound_hiz_depth = VK_NULL_HANDLE;
    VkDescriptorSetAllocateInfo vi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    vi.descriptorPool = vis_pool_;
    vi.descriptorSetCount = 1;
    vi.pSetLayouts = &vis_layout_;
    WG_TRY(vkAllocateDescriptorSets(d, &vi, &s.vis_set), "vis set");
    VkDescriptorBufferInfo vbi{s.tree_vis.buffer, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet vw{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    vw.dstSet = s.vis_set;
    vw.dstBinding = 0;
    vw.descriptorCount = 1;
    vw.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    vw.pBufferInfo = &vbi;
    vkUpdateDescriptorSets(d, 1, &vw, 0, nullptr);
  }
  return true;
}

void WorldGpu::destroy_generation(Generation& g, bool lock_mutex) {
  if (g.set) {
    std::unique_lock<std::mutex> lock;
    if (lock_mutex) lock = std::unique_lock<std::mutex>(mutex_);
    vkFreeDescriptorSets(r_.device_, table_pool_, 1, &g.set);
  }
  g.set = VK_NULL_HANDLE;
  g.bound_table = VK_NULL_HANDLE;
  g.bound_trees = VK_NULL_HANDLE;
  for (auto& sl : slots_) {
    if (g.table.buffer && sl.bound_table_buf == g.table.buffer) sl.bound_table_buf = VK_NULL_HANDLE;
    if (g.trees.buffer && sl.bound_trees_buf == g.trees.buffer) sl.bound_trees_buf = VK_NULL_HANDLE;
  }
  if (g.table_staging_mapped) {
    vmaUnmapMemory(r_.allocator_, g.table_staging.allocation);
    g.table_staging_mapped = nullptr;
  }
  if (g.trees_staging_mapped) {
    vmaUnmapMemory(r_.allocator_, g.trees_staging.allocation);
    g.trees_staging_mapped = nullptr;
  }
  r_.destroy_buffer(g.table);
  r_.destroy_buffer(g.trees);
  r_.destroy_buffer(g.table_staging);
  r_.destroy_buffer(g.trees_staging);
  g.table_cap = g.trees_cap = 0;
  g.table_bytes = g.trees_bytes = 0;
  g.rows = g.trees_count = 0;
  g.pending_upload = false;
  g.retired_after_frame = 0;
}

void WorldGpu::record_copies(VkCommandBuffer cmd, VkBuffer staged_vertices, const std::vector<Copy>& vertex_copies,
                             VkBuffer staged_indices, const std::vector<Copy>& index_copies) {
  auto run = [&](VkBuffer src, VkBuffer dst, const std::vector<Copy>& copies) {
    if (copies.empty()) return;
    std::vector<VkBufferCopy> regions;
    regions.reserve(copies.size());
    for (const Copy& c : copies) {
      if (!regions.empty() && regions.back().srcOffset + regions.back().size == c.src &&
          regions.back().dstOffset + regions.back().size == c.dst)
        regions.back().size += c.size;
      else
        regions.push_back({c.src, c.dst, c.size});
    }
    vkCmdCopyBuffer(cmd, src, dst, uint32_t(regions.size()), regions.data());
  };
  world_upload_scheduler::arena_war_barrier(cmd, vertices_.buffer, indices_.buffer, vertex_copies, index_copies);
  run(staged_vertices, vertices_.buffer, vertex_copies), run(staged_indices, indices_.buffer, index_copies);
  if (vertex_copies.empty() && index_copies.empty()) return;
  VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT,
                     VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT};
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 1, &mb, 0, nullptr,
                       0, nullptr);
}

void WorldGpu::queue_index_zero(uint32_t first_index, uint32_t count) {
  if (count == 0) return;
  std::lock_guard<std::mutex> lock(mutex_);
  pending_index_patches_.push_back({first_index, count, {}});
}

void WorldGpu::queue_index_restore(uint32_t first_index, std::vector<uint32_t> indices) {
  if (indices.empty()) return;
  std::lock_guard<std::mutex> lock(mutex_);
  pending_index_patches_.push_back({first_index, uint32_t(indices.size()), std::move(indices)});
}

uint32_t WorldGpu::texture_slot(uint32_t record) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto it = texture_slots_.find(record);
  return it == texture_slots_.end() ? kDefaultWhite : it->second;
}

bool WorldGpu::has_texture(uint32_t record) const {
  std::lock_guard<std::mutex> lock(mutex_);
  return texture_slots_.count(record) != 0;
}

void WorldGpu::reclaim_retired_slots_locked() {
  if (retiring_slots_.empty() || !bindless_set_ || !r_.device_) return;
  const uint64_t done = r_.frames_done();
  std::vector<uint32_t> ready_slots;
  size_t write = 0;
  for (size_t i = 0; i < retiring_slots_.size(); ++i) {
    const auto [tag, slot] = retiring_slots_[i];
    if (tag <= done && !slot_active(slot)) {
      ready_slots.push_back(slot);
    } else {
      retiring_slots_[write++] = retiring_slots_[i];
    }
  }
  retiring_slots_.resize(write);
  if (ready_slots.empty()) return;
  const VkDescriptorImageInfo info{VK_NULL_HANDLE, setup_.white, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  std::vector<VkWriteDescriptorSet> writes;
  writes.reserve(ready_slots.size());
  for (uint32_t slot : ready_slots) {
    writes.push_back({VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, bindless_set_, 1, slot, 1,
                      VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &info, nullptr, nullptr});
  }
  vkUpdateDescriptorSets(r_.device_, uint32_t(writes.size()), writes.data(), 0, nullptr);
  free_slots_.insert(free_slots_.end(), ready_slots.begin(), ready_slots.end());
}

void WorldGpu::reclaim_retired_slots() {
  std::lock_guard<std::mutex> lock(mutex_);
  reclaim_retired_slots_locked();
}

uint32_t WorldGpu::add_texture(uint32_t record, VkImageView view) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (const auto it = texture_slots_.find(record); it != texture_slots_.end()) return it->second;
  reclaim_retired_slots_locked();
  uint32_t slot;
  if (!free_slots_.empty()) {
    slot = free_slots_.back();
    free_slots_.pop_back();
  } else if (next_slot_ < kMaxTextures) {
    slot = next_slot_++;
  } else {
    return kDefaultWhite;
  }
  VkDescriptorImageInfo info{VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, bindless_set_, 1,      slot, 1,
                         VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,       &info,   nullptr,       nullptr};
  vkUpdateDescriptorSets(r_.device_, 1, &w, 0, nullptr);
  texture_slots_[record] = slot;
  return slot;
}

bool WorldGpu::update_texture(uint32_t record, VkImageView view) {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto it = texture_slots_.find(record);
  if (it == texture_slots_.end() || !bindless_set_ || !view) return false;
  VkDescriptorImageInfo info{VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, bindless_set_, 1,      it->second, 1,
                         VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,       &info,   nullptr,       nullptr};
  vkUpdateDescriptorSets(r_.device_, 1, &w, 0, nullptr);
  return true;
}

void WorldGpu::remove_texture(uint32_t record) {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto it = texture_slots_.find(record);
  if (it == texture_slots_.end()) return;
  const uint32_t slot = it->second;
  texture_slots_.erase(it);
  // Never recycle a bindless slot while the active DrawGpu/TreeInstanceGpu table still
  // references it or while in-flight GPU frames may still sample it.
  if (slot_active(slot)) {
    held_evicted_slots_.push_back(slot);
  } else {
    retiring_slots_.emplace_back(r_.frames_submitted(), slot);
  }
}

bool WorldGpu::set_table(const std::vector<gpuworld::DrawGpu>& rows, std::string& error,
                         const std::vector<gpuworld::TreeInstanceGpu>& trees) {
  // Non-blocking table swap using recycled device-local + mapped staging buffer generations.
  auto ensure_pair = [&](const void* data, VkDeviceSize bytes, Renderer::Buffer& device_buf,
                         Renderer::Buffer& staging_buf, void*& staging_mapped, VkDeviceSize& cap) -> bool {
    constexpr VkDeviceSize kGranularity = 65536;
    constexpr VkDeviceSize kShrinkMinCap = 4ull << 20;
    const bool need_grow = bytes > cap;
    const bool need_shrink = !need_grow && cap > kShrinkMinCap && cap > std::max(bytes, kGranularity) * 4u;
    if (need_grow || need_shrink) {
      const VkDeviceSize target =
          need_grow ? std::max(bytes, cap ? cap * 2 : kGranularity) : std::max(bytes * 2, kGranularity);
      const VkDeviceSize new_cap = (target + kGranularity - 1) & ~(kGranularity - 1);
      if (device_buf.buffer) {
        for (auto& sl : slots_) {
          if (sl.bound_table_buf == device_buf.buffer) sl.bound_table_buf = VK_NULL_HANDLE;
          if (sl.bound_trees_buf == device_buf.buffer) sl.bound_trees_buf = VK_NULL_HANDLE;
        }
      }
      if (staging_mapped) {
        vmaUnmapMemory(r_.allocator_, staging_buf.allocation);
        staging_mapped = nullptr;
      }
      r_.destroy_buffer(staging_buf);
      r_.destroy_buffer(device_buf);
      cap = 0;
      if (!r_.create_buffer(new_cap, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, device_buf)) {
        return false;
      }
      if (!r_.create_buffer(new_cap, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, staging_buf)) {
        r_.destroy_buffer(device_buf);
        return false;
      }
      if (vmaMapMemory(r_.allocator_, staging_buf.allocation, &staging_mapped) != VK_SUCCESS) {
        staging_mapped = nullptr;
        r_.destroy_buffer(staging_buf);
        r_.destroy_buffer(device_buf);
        return false;
      }
      cap = new_cap;
    }
    std::memcpy(staging_mapped, data, size_t(bytes));
    return true;
  };
  const uint32_t n = uint32_t(std::min<size_t>(rows.size(), size_t(kMaxTableRows)));
  std::vector<gpuworld::TreeInstanceGpu> valid_trees;
  const gpuworld::TreeInstanceGpu* tree_data = trees.data();
  uint32_t tn = (n > 0) ? uint32_t(std::min<size_t>(trees.size(), size_t(kMaxTrees))) : 0u;
  if (tn > 0) {
    bool any_oob = false;
    for (uint32_t i = 0; i < tn; ++i) {
      if (trees[i].col_tex[2] >= n) {
        any_oob = true;
        break;
      }
    }
    if (any_oob) {
      valid_trees.reserve(tn);
      for (uint32_t i = 0; i < tn; ++i) {
        if (trees[i].col_tex[2] < n) valid_trees.push_back(trees[i]);
      }
      tree_data = valid_trees.data();
      tn = uint32_t(valid_trees.size());
    }
  }
  const uint64_t done = r_.frames_done();
  int chosen = -1;
  if (n > 0) {
    const VkDeviceSize need_table = VkDeviceSize(n) * sizeof(gpuworld::DrawGpu);
    const VkDeviceSize need_trees = VkDeviceSize(tn) * sizeof(gpuworld::TreeInstanceGpu);
    // If active_gen_ has not been recorded/submitted yet, overwrite it in-place rather than
    // allocating a new generation and descriptor set on repeated same-frame table rebuilds.
    if (active_gen_ >= 0 && table_gens_[size_t(active_gen_)].pending_upload) {
      chosen = active_gen_;
    } else {
      for (int i = 0; i < int(table_gens_.size()); ++i) {
        if (i == active_gen_) continue;
        if (table_gens_[size_t(i)].retired_after_frame > done) continue;
        if (chosen < 0 ||
            (table_gens_[size_t(i)].table_cap >= need_table && table_gens_[size_t(i)].trees_cap >= need_trees &&
             (table_gens_[size_t(chosen)].table_cap < need_table ||
              table_gens_[size_t(chosen)].trees_cap < need_trees))) {
          chosen = i;
        }
      }
    }
    if (chosen < 0) {
      chosen = int(table_gens_.size());
      table_gens_.emplace_back();
    }
    Generation& next = table_gens_[size_t(chosen)];
    if (!ensure_pair(rows.data(), need_table, next.table, next.table_staging, next.table_staging_mapped,
                     next.table_cap)) {
      error = "world draw table";
      return false;
    }
    next.table_bytes = need_table;
    if (tn > 0) {
      if (!ensure_pair(tree_data, need_trees, next.trees, next.trees_staging, next.trees_staging_mapped,
                       next.trees_cap)) {
        error = "world tree instances";
        return false;
      }
      next.trees_bytes = need_trees;
    } else {
      next.trees_bytes = 0;
    }
    if (!next.set) {
      VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
      ai.descriptorPool = table_pool_;
      ai.descriptorSetCount = 1;
      ai.pSetLayouts = &table_layout_;
      VkResult res;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        res = vkAllocateDescriptorSets(r_.device_, &ai, &next.set);
      }
      if (res != VK_SUCCESS) {
        error = "world table set";
        return false;
      }
    }
    const VkBuffer want_trees = (tn > 0) ? next.trees.buffer : empty_ssbo_.buffer;
    if (next.bound_table != next.table.buffer || next.bound_trees != want_trees) {
      const VkDescriptorBufferInfo bis[2] = {
          {next.table.buffer, 0, VK_WHOLE_SIZE},
          {want_trees, 0, VK_WHOLE_SIZE}};
      VkWriteDescriptorSet ws[2]{};
      for (uint32_t k = 0; k < 2; ++k) {
        ws[k] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        ws[k].dstSet = next.set;
        ws[k].dstBinding = k;
        ws[k].descriptorCount = 1;
        ws[k].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        ws[k].pBufferInfo = &bis[k];
      }
      vkUpdateDescriptorSets(r_.device_, 2, ws, 0, nullptr);
      next.bound_table = next.table.buffer;
      next.bound_trees = want_trees;
    }
    next.rows = n;
    next.trees_count = tn;
    next.batch_rows.fill(0u);
    for (uint32_t i = 0; i < n; ++i) {
      if (rows[i].draw[0] == 0u) continue;
      const uint32_t b = std::min<uint32_t>(rows[i].draw[3], gpuworld::kBatchCount - 1u);
      ++next.batch_rows[b];
    }
    next.pending_upload = true;
  }
  std::array<uint64_t, kSlotBitWords> next_active{};
  auto record_slot = [&](uint32_t s) {
    if (s >= 3u && s < kMaxTextures) next_active[s >> 6u] |= (1ull << (s & 63u));
  };
  for (uint32_t i = 0; i < n; ++i) {
    const auto& row = rows[i];
    for (uint32_t k = 0; k < 4; ++k) record_slot(row.tex0[k]);
    for (uint32_t k = 0; k < 3; ++k) record_slot(row.tex1[k]);
    record_slot(row.tex1[3] >> 1u);
  }
  if (active_gen_ >= 0 && active_gen_ != chosen) {
    Generation& prev = table_gens_[size_t(active_gen_)];
    if (prev.pending_upload) {
      prev.pending_upload = false, prev.retired_after_frame = 0;
    } else {
      prev.retired_after_frame = r_.frames_submitted() + 1;
    }
  }
  active_gen_ = chosen;
  constexpr size_t kMaxRetainedGens = Renderer::kFramesInFlight + 2;
  if (table_gens_.size() > kMaxRetainedGens) {
    for (size_t i = table_gens_.size(); i > 0 && table_gens_.size() > kMaxRetainedGens; --i) {
      const size_t idx = i - 1;
      if (int(idx) == active_gen_ || table_gens_[idx].retired_after_frame > done) continue;
      destroy_generation(table_gens_[idx]);
      table_gens_.erase(table_gens_.begin() + ptrdiff_t(idx));
      if (active_gen_ > int(idx)) --active_gen_;
    }
  }
  {
    std::lock_guard<std::mutex> lock(mutex_);
    active_table_slots_ = next_active;
    if (!held_evicted_slots_.empty()) {
      const uint64_t tag = r_.frames_submitted();
      size_t keep = 0;
      for (uint32_t slot : held_evicted_slots_) {
        if (slot_active(slot))
          held_evicted_slots_[keep++] = slot;
        else
          retiring_slots_.emplace_back(tag, slot);
      }
      held_evicted_slots_.resize(keep);
    }
    reclaim_retired_slots_locked();
  }
  return true;
}

void WorldGpu::set_pvs_lods(const std::vector<DrawPvsLodGpu>& lods) {
  const VkBuffer prev = pvs_lod_buf_.buffer();
  if (pvs_lod_buf_.upload(r_.allocator_, lods, r_.frames_submitted(), r_.frames_done()) &&
      pvs_lod_buf_.buffer() != prev)
    for (auto& sl : slots_) sl.bound_pvs_lod_buf = VK_NULL_HANDLE;
}

void WorldGpu::flush_index_patches(VkCommandBuffer cmd) {
  std::vector<IndexPatch> patches;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    patches.swap(pending_index_patches_);
  }
  if (patches.empty() || !indices_.buffer) return;
  buffer_barrier(cmd, indices_.buffer, VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT | VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT,
                 VK_ACCESS_2_INDEX_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
  const VkDeviceSize max_bytes = indices_.size;
  bool patched = false;
  for (const auto& pt : patches) {
    if (pt.count == 0) continue;
    const VkDeviceSize byte_off = VkDeviceSize(pt.first_index) * sizeof(uint32_t);
    const VkDeviceSize byte_len = VkDeviceSize(pt.count) * sizeof(uint32_t);
    if (byte_off >= max_bytes || byte_len > max_bytes - byte_off) continue;
    if (pt.data.empty()) {
      vkCmdFillBuffer(cmd, indices_.buffer, byte_off, byte_len, 0u);
      patched = true;
    } else {
      // vkCmdUpdateBuffer supports up to 65536 bytes (16384 uint32_t) per call.
      const size_t total_u32 = std::min<size_t>(pt.count, pt.data.size());
      for (size_t done = 0; done < total_u32; done += 16384u) {
        const size_t chunk = std::min<size_t>(16384u, total_u32 - done);
        vkCmdUpdateBuffer(cmd, indices_.buffer, byte_off + VkDeviceSize(done) * sizeof(uint32_t),
                          VkDeviceSize(chunk) * sizeof(uint32_t), pt.data.data() + done);
      }
      patched = true;
    }
  }
  if (patched) {
    buffer_barrier(cmd, indices_.buffer, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                   VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT | VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT,
                   VK_ACCESS_2_INDEX_READ_BIT);
  }
}

void WorldGpu::record_cull(VkCommandBuffer cmd, const gpuworld::CullView& view) {
  reclaim_retired_slots();
  SlotBuffers& s = slots_[r_.frame_slot()];
  recorded_slot_ = r_.frame_slot();
  if (s.used && s.stats_mapped) {
    const auto* c = static_cast<const uint32_t*>(s.stats_mapped);
    uint32_t drawn = 0, tested = 0, hiz_culled = 0;
    for (uint32_t b = 0; b < gpuworld::kBatchCount; ++b) {
      drawn += std::min(c[b], kMaxPerBatch);
      tested += c[gpuworld::kBatchCount + b];
      hiz_culled += c[gpuworld::kBatchCount * 2u + b];
    }
    last_drawn_ = drawn;
    last_tested_ = tested;
    last_hiz_culled_ = hiz_culled;
  }
  if (s.used && s.tree_stats_mapped) {
    const auto* tc = static_cast<const uint32_t*>(s.tree_stats_mapped);
    last_trees_drawn_ = std::min(tc[1], kMaxTrees);
  }
  // Apply any remaining queued per-instance smashable prop hides/restores (normally already
  // flushed before record_env_and_mirror, so this is a zero-cost no-op).
  flush_index_patches(cmd);
  if (active_gen_ < 0) return;
  Generation& gen = table_gens_[size_t(active_gen_)];
  if (gen.rows == 0) return;
  if (gen.pending_upload) {
    gen.pending_upload = false;
    if (gen.table_staging.buffer && gen.table.buffer && gen.table_bytes > 0) {
      const VkBufferCopy copy{0, 0, gen.table_bytes};
      vkCmdCopyBuffer(cmd, gen.table_staging.buffer, gen.table.buffer, 1, &copy);
      buffer_barrier(cmd, gen.table.buffer, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                         VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                     VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    }
    if (gen.trees_staging.buffer && gen.trees.buffer && gen.trees_bytes > 0) {
      const VkBufferCopy copy{0, 0, gen.trees_bytes};
      vkCmdCopyBuffer(cmd, gen.trees_staging.buffer, gen.trees.buffer, 1, &copy);
      buffer_barrier(cmd, gen.trees.buffer, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
                     VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    }
  }
  const bool have_trees = (gen.trees_count > 0 && gen.trees.buffer != VK_NULL_HANDLE);
  VkDescriptorBufferInfo tbl_bi{}, tree_bi{}, pvs_bi{};
  VkWriteDescriptorSet desc_writes[3]{};
  uint32_t desc_write_count = 0;
  if (s.bound_table_buf != gen.table.buffer) {
    tbl_bi = {gen.table.buffer, 0, VK_WHOLE_SIZE};
    desc_writes[desc_write_count++] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s.cull_draw_set, 0,      0, 1,
                                       VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,      nullptr, &tbl_bi,         nullptr};
    s.bound_table_buf = gen.table.buffer;
  }
  if (have_trees && s.bound_trees_buf != gen.trees.buffer) {
    tree_bi = {gen.trees.buffer, 0, VK_WHOLE_SIZE};
    desc_writes[desc_write_count++] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s.cull_tree_set, 0,      0, 1,
                                       VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,      nullptr, &tree_bi,        nullptr};
    s.bound_trees_buf = gen.trees.buffer;
  }
  const VkBuffer want_pvs = pvs_lod_buf_.buffer() ? pvs_lod_buf_.buffer() : empty_ssbo_.buffer;
  if (s.bound_pvs_lod_buf != want_pvs) {
    pvs_bi = {want_pvs, 0, VK_WHOLE_SIZE};
    desc_writes[desc_write_count++] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s.cull_draw_set, 5,      0, 1,
                                       VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,      nullptr, &pvs_bi,         nullptr};
    s.bound_pvs_lod_buf = want_pvs;
  }
  if (desc_write_count > 0) vkUpdateDescriptorSets(r_.device_, desc_write_count, desc_writes, 0, nullptr);
  // Hoist Hi-Z camera stability check once on CPU (avoiding 64k+ redundant GPU thread checks).
  // Invalidate previous-frame Hi-Z whenever Renderer recreated render/depth targets.
  const uint32_t cur_tgen = r_.target_recreate_count();
  if (hiz_target_gen_ != cur_tgen) hiz_valid_ = false;
  const bool hiz_on = view.hiz && hiz_valid_ && hiz_camera_stable_cpu(view);
  CullUniformsGpu u{};
  std::memcpy(u.planes, view.planes, sizeof u.planes);
  u.eye_reach[0] = view.eye[0], u.eye_reach[1] = view.eye[1], u.eye_reach[2] = view.eye[2];
  u.eye_reach[3] = view.lod_reach;
  u.info[0] = gen.rows, u.info[1] = kMaxPerBatch, u.info[2] = view.frustum ? 1u : 0u, u.info[3] = pvs_lod_buf_.count();
  std::memcpy(u.prev_vp, view.prev_vp, sizeof u.prev_vp);
  u.hiz_info[0] = hiz_on ? 1u : 0u;
  u.hiz_info[1] = view.reverse_z ? 1u : 0u;
  u.hiz_info[2] = kHizWidth;
  u.hiz_info[3] = kHizHeight;
  if (has_world_fade_) {
    if (world_fade_[1] > 0.0f) {
      const float margin = prop_reach_ + 1.0f;
      u.lod_bands[0] = std::max(0.0f, world_fade_[0] - margin);
      u.lod_bands[1] = (world_fade_[3] > 0.0f) ? (world_fade_[3] + margin) : 0.0f;
    }
  } else if (view.lod_reach > 0.0f) {
    static const struct EnvWorldFade {
      bool valid = false;
      float f[4] = {0.0f, 0.0f, 0.0f, 0.0f};
      EnvWorldFade() {
        if (const char* e = std::getenv("SHIFT_WORLD_FADE")) {
          valid = (std::sscanf(e, "%f %f %f %f", &f[0], &f[1], &f[2], &f[3]) == 4);
        }
      }
    } s_env_fade;
    constexpr float kConservativeReach = 60.0f;
    if (s_env_fade.valid) {
      if (s_env_fade.f[1] > 0.0f) {
        u.lod_bands[0] = std::max(0.0f, s_env_fade.f[0] - kConservativeReach);
        u.lod_bands[1] = (s_env_fade.f[3] > 0.0f) ? (s_env_fade.f[3] + kConservativeReach) : 0.0f;
      }
    } else {
      // Conservative inner/outer LOD bands matching CPU draw culling (showroom_draw.cpp):
      // lod_reach = lod0 + band (~35) + prop_reach (~40..60).
      u.lod_bands[0] = std::max(0.0f, view.lod_reach - 135.0f);
      const auto& gs = r_.graphics_settings();
      const float dist_mul = gs.draw_distance == modern::LodQuality::kLow      ? 0.60f
                             : gs.draw_distance == modern::LodQuality::kMedium ? 0.80f
                             : gs.draw_distance == modern::LodQuality::kUltra  ? 1.35f
                                                                               : 1.0f;
      const float prop_r = std::clamp(720.0f * dist_mul, 320.0f, 1050.0f);
      const float edge_end = std::max(view.lod_reach + 20.0f, prop_r - 170.0f);
      u.lod_bands[1] = edge_end + kConservativeReach;
    }
  }
  vkCmdUpdateBuffer(cmd, s.cull_ubo.buffer, 0, sizeof u, &u);
  vkCmdFillBuffer(cmd, s.counts.buffer, 0, kCountsBytes, 0);
  const bool use_indirect_count = r_.draw_indirect_count_supported();
  if (!use_indirect_count) {
    // Zero per-batch active command slots so vkCmdDrawIndexedIndirect skips culled tail
    // entries (instanceCount == 0) in hardware when VK_KHR_draw_indirect_count is absent.
    for (uint32_t b = 0; b < gpuworld::kBatchCount; ++b) {
      const uint32_t cnt = std::min(gen.batch_rows[b], kMaxPerBatch);
      if (cnt == 0u) continue;
      vkCmdFillBuffer(cmd, s.commands.buffer, VkDeviceSize(b) * kMaxPerBatch * sizeof(gpuworld::IndirectCommand),
                      VkDeviceSize(cnt) * sizeof(gpuworld::IndirectCommand), 0);
    }
  }
  VkBufferMemoryBarrier2 pre_barriers[5]{};
  uint32_t pre_n = 0;
  auto add_b = [](VkBufferMemoryBarrier2* arr, uint32_t& count, VkBuffer buf, VkPipelineStageFlags2 ss,
                  VkAccessFlags2 sa, VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
    VkBufferMemoryBarrier2& b = arr[count++];
    b = {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
    b.srcStageMask = ss;
    b.srcAccessMask = sa;
    b.dstStageMask = ds;
    b.dstAccessMask = da;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.buffer = buf;
    b.size = VK_WHOLE_SIZE;
  };
  add_b(pre_barriers, pre_n, s.cull_ubo.buffer, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_UNIFORM_READ_BIT);
  add_b(pre_barriers, pre_n, s.counts.buffer, VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_CLEAR_BIT,
        VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
  if (!use_indirect_count) {
    add_b(pre_barriers, pre_n, s.commands.buffer, VK_PIPELINE_STAGE_2_CLEAR_BIT | VK_PIPELINE_STAGE_2_TRANSFER_BIT,
          VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
          VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
  }
  if (have_trees) {
    CullUniformsGpu tu = u;
    tu.info[0] = gen.trees_count;
    tu.info[1] = kMaxTrees;
    vkCmdUpdateBuffer(cmd, s.tree_cull_ubo.buffer, 0, sizeof tu, &tu);
    const uint32_t init_cmd[4] = {6u, 0u, 0u, 0u};
    vkCmdUpdateBuffer(cmd, s.tree_cmd.buffer, 0, sizeof init_cmd, init_cmd);
    add_b(pre_barriers, pre_n, s.tree_cull_ubo.buffer, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
          VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_UNIFORM_READ_BIT);
    add_b(pre_barriers, pre_n, s.tree_cmd.buffer, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
          VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
          VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
  }
  {
    VkDependencyInfo pre_dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    pre_dep.bufferMemoryBarrierCount = pre_n;
    pre_dep.pBufferMemoryBarriers = pre_barriers;
    vkCmdPipelineBarrier2(cmd, &pre_dep);
  }
  // Dispatch world draw culling AND tree culling back-to-back with separate UBOs so the GPU
  // can overlap both compute dispatches concurrently with zero inter-pass barrier.
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cull_);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cull_pipeline_layout_, 0, 1, &s.cull_draw_set, 0,
                          nullptr);
  vkCmdDispatch(cmd, (gen.rows + 63) / 64, 1, 1);
  if (have_trees) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, tree_cull_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cull_pipeline_layout_, 0, 1, &s.cull_tree_set, 0,
                            nullptr);
    vkCmdDispatch(cmd, (gen.trees_count + 63) / 64, 1, 1);
  }
  VkBufferMemoryBarrier2 post_barriers[4]{};
  uint32_t post_n = 0;
  add_b(post_barriers, post_n, s.commands.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT,
        VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT);
  add_b(post_barriers, post_n, s.counts.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COPY_BIT,
        VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_TRANSFER_READ_BIT);
  if (have_trees) {
    add_b(post_barriers, post_n, s.tree_vis.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
          VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
          VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    add_b(post_barriers, post_n, s.tree_cmd.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
          VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COPY_BIT,
          VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_TRANSFER_READ_BIT);
  }
  {
    VkDependencyInfo post_dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    post_dep.bufferMemoryBarrierCount = post_n;
    post_dep.pBufferMemoryBarriers = post_barriers;
    vkCmdPipelineBarrier2(cmd, &post_dep);
  }
  const VkBufferCopy copy{0, 0, kCountsBytes};
  vkCmdCopyBuffer(cmd, s.counts.buffer, s.stats.buffer, 1, &copy);
  if (have_trees) {
    const VkBufferCopy tcopy{0, 0, 16};
    vkCmdCopyBuffer(cmd, s.tree_cmd.buffer, s.tree_stats.buffer, 1, &tcopy);
  }
  VkBufferMemoryBarrier2 host_b[2]{};
  uint32_t host_n = 0;
  add_b(host_b, host_n, s.stats.buffer, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
  if (have_trees)
    add_b(host_b, host_n, s.tree_stats.buffer, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
          VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO, nullptr, 0, 0, nullptr, host_n, host_b};
  vkCmdPipelineBarrier2(cmd, &dep);
  s.used = true;
}

void WorldGpu::record_z_prepass(VkCommandBuffer cmd, const DrawParams& p) {
  if (active_gen_ < 0 || !slots_[recorded_slot_].used || !z_prepass_ || p.swap < 1.5f) return;
  const Generation& gen = table_gens_[size_t(active_gen_)];
  if (gen.rows == 0) return;
  SlotBuffers& s = slots_[recorded_slot_];
  const VkDescriptorSet sets[4] = {p.frame_set, bindless_set_, gen.set, s.vis_set};
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 4, sets, 0, nullptr);
  struct Push {
    float model[16];
    float sun[4];
    float up[4];
    float swap_pad[4];
    float pad[4];
  } pc{};
  std::memcpy(pc.model, p.model, sizeof pc.model);
  for (int i = 0; i < 3; ++i) pc.sun[i] = p.sun[i];
  for (int i = 0; i < 4; ++i) pc.up[i] = p.up[i];
  pc.swap_pad[0] = p.swap;
  pc.pad[0] = p.time_sec;
  pc.pad[1] = p.wind_speed;
  pc.pad[2] = p.wind_amplitude;
  vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
  const VkDeviceSize zero = 0;
  vkCmdBindVertexBuffers(cmd, 0, 1, &vertices_.buffer, &zero);
  vkCmdBindIndexBuffer(cmd, indices_.buffer, 0, VK_INDEX_TYPE_UINT32);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, z_prepass_);
  // Batches 0..1 (kOpaque, kOpaqueDecal) are strictly discard-free solid terrain/roads/buildings.
  const bool use_indirect_count = r_.draw_indirect_count_supported();
  constexpr uint32_t kZBatches[3] = {gpuworld::kOpaque, gpuworld::kOpaqueFar, gpuworld::kOpaqueDecal};
  for (uint32_t b : kZBatches) {
    const uint32_t batch_cap = std::min(gen.batch_rows[b], kMaxPerBatch);
    if (batch_cap == 0u) continue;
    const bool decal = (b == gpuworld::kOpaqueDecal);
    vkCmdSetDepthBias(cmd, decal ? p.bias_sign * p.decal_bias_constant : 0.0f, 0.0f,
                      decal ? p.bias_sign * p.decal_bias_slope : 0.0f);
    const VkDeviceSize cmd_off = VkDeviceSize(b) * kMaxPerBatch * sizeof(gpuworld::IndirectCommand);
    if (use_indirect_count) {
      vkCmdDrawIndexedIndirectCount(cmd, s.commands.buffer, cmd_off, s.counts.buffer,
                                    VkDeviceSize(b) * sizeof(uint32_t), batch_cap,
                                    sizeof(gpuworld::IndirectCommand));
    } else {
      vkCmdDrawIndexedIndirect(cmd, s.commands.buffer, cmd_off, batch_cap, sizeof(gpuworld::IndirectCommand));
    }
  }
  vkCmdSetDepthBias(cmd, 0.0f, 0.0f, 0.0f);
}

void WorldGpu::record_draw(VkCommandBuffer cmd, const DrawParams& p) {
  if (active_gen_ < 0 || !slots_[recorded_slot_].used) return;
  const Generation& gen = table_gens_[size_t(active_gen_)];
  if (gen.rows == 0) return;
  SlotBuffers& s = slots_[recorded_slot_];
  const VkDescriptorSet sets[4] = {p.frame_set, bindless_set_, gen.set, s.vis_set};
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 4, sets, 0, nullptr);
  struct Push {
    float model[16];
    float sun[4];
    float up[4];
    float swap_pad[4];
    float pad[4];
  } pc{};
  std::memcpy(pc.model, p.model, sizeof pc.model);
  for (int i = 0; i < 3; ++i) pc.sun[i] = p.sun[i];
  for (int i = 0; i < 4; ++i) pc.up[i] = p.up[i];
  pc.swap_pad[0] = p.swap;
  pc.pad[0] = p.time_sec;
  pc.pad[1] = p.wind_speed;
  pc.pad[2] = p.wind_amplitude;
  vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
  const VkDeviceSize zero = 0;
  vkCmdBindVertexBuffers(cmd, 0, 1, &vertices_.buffer, &zero);
  vkCmdBindIndexBuffer(cmd, indices_.buffer, 0, VK_INDEX_TYPE_UINT32);
  VkPipeline bound = VK_NULL_HANDLE;
  const bool swap_fading = (p.swap < 1.5f);
  const VkPipeline op_pipe = (p.day_only && opaque_day_) ? opaque_day_ : opaque_;
  const VkPipeline opz_pipe = (p.day_only && opaque_after_z_day_) ? opaque_after_z_day_ : opaque_after_z_;
  const VkPipeline dither_pipe =
      (p.day_only && opaque_dither_day_) ? opaque_dither_day_ : (opaque_dither_ ? opaque_dither_ : op_pipe);
  const VkPipeline solid_pipe =
      (swap_fading && dither_pipe) ? dither_pipe : ((p.depth_prepass && opz_pipe) ? opz_pipe : op_pipe);
  const VkPipeline cov_pipe = (p.day_only && coverage_day_) ? coverage_day_ : coverage_;
  const VkPipeline tree_pipe = (p.day_only && tree_coverage_day_) ? tree_coverage_day_ : tree_coverage_;
  constexpr uint32_t kOrder[gpuworld::kBatchCount] = {
      gpuworld::kOpaque,       gpuworld::kOpaqueFar,         gpuworld::kOpaqueDecal,
      gpuworld::kOpaqueDither, gpuworld::kOpaqueDitherDecal, gpuworld::kCutout,
      gpuworld::kCutoutDecal};
  const bool use_indirect_count = r_.draw_indirect_count_supported();
  for (uint32_t b : kOrder) {
    const uint32_t batch_cap = std::min(gen.batch_rows[b], kMaxPerBatch);
    if (batch_cap == 0u) continue;
    const VkPipeline pipeline =
        (b == gpuworld::kCutout || b == gpuworld::kCutoutDecal)
            ? cov_pipe
            : ((b == gpuworld::kOpaqueDither || b == gpuworld::kOpaqueDitherDecal) ? dither_pipe : solid_pipe);
    if (pipeline != bound) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bound = pipeline);
    // Apply 2x2 VRS only to distant terrain (kOpaqueFar); keep near roads/terrain/decals/cutouts at 1x1.
    if (b == gpuworld::kOpaqueFar)
      r_.apply_vrs(cmd);
    else
      r_.reset_vrs(cmd);
    const bool decal =
        (b == gpuworld::kOpaqueDecal || b == gpuworld::kOpaqueDitherDecal || b == gpuworld::kCutoutDecal);
    vkCmdSetDepthBias(cmd, decal ? p.bias_sign * p.decal_bias_constant : 0.0f, 0.0f,
                      decal ? p.bias_sign * p.decal_bias_slope : 0.0f);
    const VkDeviceSize cmd_off = VkDeviceSize(b) * kMaxPerBatch * sizeof(gpuworld::IndirectCommand);
    if (use_indirect_count) {
      vkCmdDrawIndexedIndirectCount(cmd, s.commands.buffer, cmd_off, s.counts.buffer,
                                    VkDeviceSize(b) * sizeof(uint32_t), batch_cap,
                                    sizeof(gpuworld::IndirectCommand));
    } else {
      vkCmdDrawIndexedIndirect(cmd, s.commands.buffer, cmd_off, batch_cap, sizeof(gpuworld::IndirectCommand));
    }
  }
  if (gen.trees_count > 0 && tree_pipe) {
    vkCmdSetDepthBias(cmd, 0.0f, 0.0f, 0.0f);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, tree_pipe);
    r_.reset_vrs(cmd);
    vkCmdDrawIndirect(cmd, s.tree_cmd.buffer, 0, 1, sizeof(VkDrawIndirectCommand));
  }
  vkCmdSetDepthBias(cmd, 0.0f, 0.0f, 0.0f);
}

void WorldGpu::record_hiz(VkCommandBuffer cmd, VkImageView depth_view, uint32_t depth_w, uint32_t depth_h,
                          bool reverse_z) {
  if (!ready_ || !hiz_gen_ || !depth_view || !depth_w || !depth_h) return;
  SlotBuffers& s = slots_[recorded_slot_];
  // Update mip-0 input descriptor whenever the depth view handle OR Renderer
  // target generation changes (prevents ABA VkImageView pointer reuse on MoltenVK).
  const uint32_t cur_tgen = r_.target_recreate_count();
  if (s.bound_hiz_depth != depth_view || s.bound_hiz_target_gen != cur_tgen) {
    const VkDescriptorImageInfo src_info{hiz_sampler_, depth_view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = s.hiz_sets[0];
    w.dstBinding = 0;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &src_info;
    vkUpdateDescriptorSets(r_.device_, 1, &w, 0, nullptr);
    s.bound_hiz_depth = depth_view;
    s.bound_hiz_target_gen = cur_tgen;
  }
  img_barrier(cmd, hiz_image_.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, 0, kHizMips);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, hiz_gen_);

  // 2-dispatch LDS SPD Hi-Z: collapses 10 dispatches + 10 barriers into 2 dispatches + 2 barriers.
  static_assert(kHizWidth == 512u && kHizHeight == 256u && kHizMips == 10u,
                "hiz_gen.comp Pass 1 hardcodes 512x256x10 pyramid dimensions");
  struct Push {
    uint32_t src_w, src_h, dst_w, dst_h, rev_z, pass_idx;
  };
  const Push pc0{depth_w, depth_h, kHizWidth, kHizHeight, reverse_z ? 1u : 0u, 0u};
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, hiz_pipeline_layout_, 0, 1, &s.hiz_sets[0], 0, nullptr);
  vkCmdPushConstants(cmd, hiz_pipeline_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc0, &pc0);
  vkCmdDispatch(cmd, kHizWidth / 16u, kHizHeight / 16u, 1u);
  img_barrier(cmd, hiz_image_.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, 0u, 5u);
  const Push pc1{kHizWidth >> 4u, kHizHeight >> 4u, kHizWidth >> 5u, kHizHeight >> 5u, reverse_z ? 1u : 0u, 1u};
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, hiz_pipeline_layout_, 0, 1, &s.hiz_sets[1], 0, nullptr);
  vkCmdPushConstants(cmd, hiz_pipeline_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc1, &pc1);
  vkCmdDispatch(cmd, 1u, 1u, 1u);

  img_barrier(cmd, hiz_image_.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, 5u, kHizMips - 5u);
  r_.set_hiz_dimensions(kHizWidth, kHizHeight, kHizMips), hiz_target_gen_ = cur_tgen, hiz_valid_ = true;
}

}  // namespace carview
