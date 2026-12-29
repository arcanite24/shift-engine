// Live Vulkan 2x2 512x512 D32 headlight spot-shadow atlas pass for FH1/FH2/FM3/FM4 night driving.
#include "render/headlight_shadow_gpu.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "render/headlight_shadow_pass.h"
#include "render/shadow_perf_helper.h"
#include "showroom_internal.h"

namespace carview {
struct HeadlightShadowGpu::AtlasState {
  Renderer::Image atlas{};
  VkSampler compare_sampler = VK_NULL_HANDLE;
  Showroom::MappedRing tile_ubo{};
  VkDescriptorSet tile_sets[Renderer::kFramesInFlight][HeadlightShadowGpu::kMaxTiles]{};
  bool tile_sets_ready = false;
  bool ready = false;

  uint32_t active_tile_count = 0u;
  int32_t tile_beam_idx[HeadlightShadowGpu::kMaxTiles]{-1, -1, -1, -1};
  float tile_vp[HeadlightShadowGpu::kMaxTiles][16]{};
  std::array<float, 3> tile_origin[HeadlightShadowGpu::kMaxTiles]{};
  float tile_range[HeadlightShadowGpu::kMaxTiles]{};
  bool tile_is_player[HeadlightShadowGpu::kMaxTiles]{};
};

namespace {

std::mutex g_hl_shadow_mutex;
std::unordered_map<const Showroom*, std::unique_ptr<HeadlightShadowGpu::AtlasState>> g_hl_by_sr;
std::unordered_map<const Renderer*, const Showroom*> g_hl_by_renderer;

void depth_barrier(VkCommandBuffer cmd, VkImage img, VkImageLayout old_layout, VkImageLayout new_layout,
                   VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
                   VkAccessFlags2 dst_access) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = src_stage;
  b.srcAccessMask = src_access;
  b.dstStageMask = dst_stage;
  b.dstAccessMask = dst_access;
  b.oldLayout = old_layout;
  b.newLayout = new_layout;
  b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img;
  b.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1u;
  dep.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

void extract_frustum_planes(const float vp[16], const float world_xf[16], float planes[6][4]) {
  float clip[16];
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      float sum = 0.0f;
      for (int k = 0; k < 4; ++k) sum += vp[k * 4 + r] * world_xf[c * 4 + k];
      clip[c * 4 + r] = sum;
    }
  }
  for (int c = 0; c < 4; ++c) {
    const float x = clip[c * 4 + 0];
    const float y = clip[c * 4 + 1];
    const float z = clip[c * 4 + 2];
    const float w = clip[c * 4 + 3];
    planes[0][c] = w + x;
    planes[1][c] = w - x;
    planes[2][c] = w + y;
    planes[3][c] = w - y;
    planes[4][c] = z;
    planes[5][c] = w - z;
  }
}

bool aabb_outside(const float planes[6][4], const float bmin[3], const float bmax[3]) {
  for (int p = 0; p < 6; ++p) {
    const float x = planes[p][0] >= 0.0f ? bmax[0] : bmin[0];
    const float y = planes[p][1] >= 0.0f ? bmax[1] : bmin[1];
    const float z = planes[p][2] >= 0.0f ? bmax[2] : bmin[2];
    if (planes[p][0] * x + planes[p][1] * y + planes[p][2] * z + planes[p][3] < 0.0f) return true;
  }
  return false;
}

bool sphere_in_frustum(const float vp[16], const float center[3], float radius) {
  for (int p = 0; p < 6; ++p) {
    float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f;
    if (p == 0) {
      a = vp[3] + vp[0], b = vp[7] + vp[4], c = vp[11] + vp[8], d = vp[15] + vp[12];
    } else if (p == 1) {
      a = vp[3] - vp[0], b = vp[7] - vp[4], c = vp[11] - vp[8], d = vp[15] - vp[12];
    } else if (p == 2) {
      a = vp[3] + vp[1], b = vp[7] + vp[5], c = vp[11] + vp[9], d = vp[15] + vp[13];
    } else if (p == 3) {
      a = vp[3] - vp[1], b = vp[7] - vp[5], c = vp[11] - vp[9], d = vp[15] - vp[13];
    } else if (p == 4) {
      a = vp[2], b = vp[6], c = vp[10], d = vp[14];
    } else {
      a = vp[3] - vp[2], b = vp[7] - vp[6], c = vp[11] - vp[10], d = vp[15] - vp[14];
    }
    const float len = std::sqrt(a * a + b * b + c * c);
    if (a * center[0] + b * center[1] + c * center[2] + d + radius * len < 0.0f) return false;
  }
  return true;
}

}  // namespace

HeadlightShadowGpu::AtlasState* HeadlightShadowGpu::find_state(const Showroom* sr) {
  std::lock_guard<std::mutex> lk(g_hl_shadow_mutex);
  auto it = g_hl_by_sr.find(sr);
  return (it != g_hl_by_sr.end()) ? it->second.get() : nullptr;
}

bool HeadlightShadowGpu::ensure_tile_sets(Showroom& sr, AtlasState& st) {
  if (st.tile_sets_ready) return true;
  if (!sr.r_.device_ || !sr.pool_ || !sr.frame_layout_ || !st.tile_ubo.ready()) return false;
  constexpr uint32_t kTotal = Renderer::kFramesInFlight * kMaxTiles;
  VkDescriptorSetLayout layouts[kTotal];
  for (uint32_t i = 0; i < kTotal; ++i) layouts[i] = sr.frame_layout_;
  VkDescriptorSet raw[kTotal]{};
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = sr.pool_;
  ai.descriptorSetCount = kTotal;
  ai.pSetLayouts = layouts;
  if (vkAllocateDescriptorSets(sr.r_.device_, &ai, raw) != VK_SUCCESS) return false;
  for (uint32_t s = 0; s < Renderer::kFramesInFlight; ++s) {
    for (uint32_t t = 0; t < kMaxTiles; ++t) {
      const uint32_t idx = s * kMaxTiles + t;
      st.tile_sets[s][t] = raw[idx];
      VkDescriptorBufferInfo ubo_info{st.tile_ubo.buf.buffer, st.tile_ubo.offset(idx), sizeof(ShowroomFrame)};
      VkDescriptorBufferInfo inst_info{
          sr.car_inst_buf_.ready() ? sr.car_inst_buf_.buf.buffer : sr.empty_inst_ssbo_.buffer, 0, VK_WHOLE_SIZE};
      VkWriteDescriptorSet w[2]{};
      w[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      w[0].dstSet = raw[idx];
      w[0].dstBinding = 0u;
      w[0].descriptorCount = 1u;
      w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
      w[0].pBufferInfo = &ubo_info;
      w[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      w[1].dstSet = raw[idx];
      w[1].dstBinding = 6u;
      w[1].descriptorCount = 1u;
      w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      w[1].pBufferInfo = &inst_info;
      vkUpdateDescriptorSets(sr.r_.device_, 2u, w, 0u, nullptr);
    }
  }
  st.tile_sets_ready = true;
  return true;
}

void HeadlightShadowGpu::draw_tile_cars(Showroom& sr, VkCommandBuffer cmd, uint32_t slot, VkDescriptorSet tset,
                                        const AtlasState& st, uint32_t t) {
  if (sr.instances_.empty() || !sr.car_inst_buf_.ready() || !sr.shadow_car_) return;
  thread_local std::vector<shadow_perf::ShadowCarGroup<Showroom*>> car_groups;
  thread_local std::vector<uint32_t> car_members;
  shadow_perf::build_shadow_car_groups(sr.instances_, Showroom::kMaxCarInstances, car_groups, car_members);
  const uint32_t slot_base = slot * Showroom::kMaxCarInstances;
  const float max_r2 = (st.tile_range[t] + 5.0f) * (st.tile_range[t] + 5.0f);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sr.shadow_car_);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sr.pipeline_layout_, 0, 1, &tset, 0, nullptr);
  for (const auto& cg : car_groups) {
    Showroom* g = cg.car;
    if (cg.solid_count == 0u || !g) continue;
    bool any_in = false;
    for (uint32_t mi = 0u; mi < cg.member_count; ++mi) {
      const auto& in = sr.instances_[car_members[cg.first_member + mi]];
      const float c[3] = {in.model[12], in.model[13] + 0.7f, in.model[14]};
      const float dx = c[0] - st.tile_origin[t][0];
      const float dy = c[1] - st.tile_origin[t][1];
      const float dz = c[2] - st.tile_origin[t][2];
      const float d2 = dx * dx + dy * dy + dz * dz;
      if (d2 >= 9.0f && d2 <= max_r2 && sphere_in_frustum(st.tile_vp[t], c, 3.2f)) {
        any_in = true;
        break;
      }
    }
    const auto& sdraws = !g->far_draws_.empty() ? g->far_draws_ : g->draws_;
    if (!any_in || sdraws.empty() || g->shadow_body_count_ == 0u) continue;
    const VkDeviceSize zero = 0u;
    vkCmdBindVertexBuffers(cmd, 0, 1, &g->vertex_buffer_.buffer, &zero);
    vkCmdBindIndexBuffer(cmd, g->index_buffer_.buffer, 0, VK_INDEX_TYPE_UINT32);
    ShowroomPush bpush{};
    std::memcpy(bpush.model, g->shadow_body_model_, sizeof(bpush.model));
    bpush.params[1] = float(8192u);
    vkCmdPushConstants(cmd, sr.pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof(bpush), &bpush);
    vkCmdDrawIndexed(cmd, g->shadow_body_count_, cg.solid_count, g->shadow_body_first_, 0, slot_base + cg.offset);
  }
}

bool HeadlightShadowGpu::init(Showroom& sr, std::string& error) {
  if (sr.guest_ || !sr.r_.device_) return true;
  if (find_state(&sr)) return true;

  auto st = std::make_unique<AtlasState>();
  if (!sr.r_.create_image(kAtlasSize, kAtlasSize, 1u, Renderer::kShadowFormat, VK_SAMPLE_COUNT_1_BIT,
                          VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                          VK_IMAGE_ASPECT_DEPTH_BIT, st->atlas)) {
    error = "headlight shadow atlas image";
    return false;
  }

  VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sci.magFilter = VK_FILTER_LINEAR;
  sci.minFilter = VK_FILTER_LINEAR;
  sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.compareEnable = VK_TRUE;
  sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
  sci.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
  if (vkCreateSampler(sr.r_.device_, &sci, nullptr, &st->compare_sampler) != VK_SUCCESS) {
    sr.r_.destroy_image(st->atlas);
    error = "headlight shadow compare sampler";
    return false;
  }

  if (!sr.create_ubo_ring(st->tile_ubo, sizeof(ShowroomFrame), Renderer::kFramesInFlight * kMaxTiles, error)) {
    vkDestroySampler(sr.r_.device_, st->compare_sampler, nullptr);
    sr.r_.destroy_image(st->atlas);
    return false;
  }

  const bool cleared = sr.r_.submit_once([&](VkCommandBuffer cmd) {
    depth_barrier(cmd, st->atlas.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                  VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                  VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo depth_att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth_att.imageView = st->atlas.view;
    depth_att.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depth_att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth_att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth_att.clearValue.depthStencil = {1.0f, 0u};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {kAtlasSize, kAtlasSize}};
    ri.layerCount = 1u;
    ri.pDepthAttachment = &depth_att;
    vkCmdBeginRendering(cmd, &ri);
    vkCmdEndRendering(cmd);
    depth_barrier(cmd, st->atlas.image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                  VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  });
  if (!cleared) {
    sr.destroy_ubo_ring(st->tile_ubo);
    vkDestroySampler(sr.r_.device_, st->compare_sampler, nullptr);
    sr.r_.destroy_image(st->atlas);
    error = "headlight shadow atlas init clear";
    return false;
  }

  st->ready = true;
  {
    std::lock_guard<std::mutex> lk(g_hl_shadow_mutex);
    g_hl_by_sr[&sr] = std::move(st);
    g_hl_by_renderer[&sr.r_] = &sr;
  }
  sr.r_.update_modern_descriptors();
  return true;
}

void HeadlightShadowGpu::destroy(const Showroom& sr) {
  std::unique_ptr<AtlasState> doomed;
  {
    std::lock_guard<std::mutex> lk(g_hl_shadow_mutex);
    auto it = g_hl_by_sr.find(&sr);
    if (it != g_hl_by_sr.end()) {
      doomed = std::move(it->second);
      g_hl_by_sr.erase(it);
    }
    auto rit = g_hl_by_renderer.find(&sr.r_);
    if (rit != g_hl_by_renderer.end() && rit->second == &sr) g_hl_by_renderer.erase(rit);
  }
  if (!doomed || !sr.r_.device_) return;
  if (doomed->tile_ubo.mapped && doomed->tile_ubo.buf.allocation) {
    vmaUnmapMemory(sr.r_.allocator_, doomed->tile_ubo.buf.allocation);
    doomed->tile_ubo.mapped = nullptr;
  }
  sr.r_.destroy_buffer(doomed->tile_ubo.buf);
  if (doomed->compare_sampler) vkDestroySampler(sr.r_.device_, doomed->compare_sampler, nullptr);
  sr.r_.destroy_image(doomed->atlas);
}

bool HeadlightShadowGpu::descriptor_for(const Showroom* sr, VkSampler& out_sampler, VkImageView& out_view) {
  std::lock_guard<std::mutex> lk(g_hl_shadow_mutex);
  auto it = g_hl_by_sr.find(sr);
  if (it != g_hl_by_sr.end() && it->second && it->second->ready) {
    out_sampler = it->second->compare_sampler;
    out_view = it->second->atlas.view;
    return true;
  }
  return false;
}

bool HeadlightShadowGpu::descriptor_for_renderer(const Renderer* r, VkSampler& out_sampler, VkImageView& out_view) {
  std::lock_guard<std::mutex> lk(g_hl_shadow_mutex);
  auto rit = g_hl_by_renderer.find(r);
  if (rit == g_hl_by_renderer.end()) return false;
  auto it = g_hl_by_sr.find(rit->second);
  if (it == g_hl_by_sr.end() || !it->second || !it->second->ready) return false;
  out_sampler = it->second->compare_sampler;
  out_view = it->second->atlas.view;
  return true;
}

void HeadlightShadowGpu::prepare_tiles(Showroom& sr, Showroom::HeadlightUbo& hl, int beam_count, float beam_gate,
                                       bool player_has_beam) {
  hl.count_night[3] = 0.0f;
  for (int i = 0; i < beam_count && i < Showroom::kMaxHeadlightBeams; ++i) hl.beams[i].color[3] = -1.0f;

  AtlasState* st = find_state(&sr);
  if (!st || !st->ready) return;
  st->active_tile_count = 0u;
  for (uint32_t t = 0; t < kMaxTiles; ++t) st->tile_beam_idx[t] = -1;

  const auto hl_q = sr.r_.graphics_settings().nextgen.headlight_shadows;
  if (hl_q == modern::HeadlightShadowsQuality::kOff || beam_gate <= 0.015f || beam_count <= 0 || !sr.world_textured_ ||
      sr.hub_room_active_) {
    return;
  }

  const uint32_t max_tiles = (hl_q == modern::HeadlightShadowsQuality::kPlayerOnly)
                                 ? (player_has_beam ? 1u : 0u)
                                 : std::min<uint32_t>(kMaxTiles, uint32_t(beam_count));
  const std::array<float, 3> up_hint{sr.world_up_[0], sr.world_up_[1], sr.world_up_[2]};
  uint32_t count = 0u;
  for (uint32_t bi = 0; bi < max_tiles && bi < uint32_t(beam_count); ++bi) {
    const auto& b = hl.beams[bi];
    if (b.dir_power[3] <= 0.01f || b.origin_range[3] <= 2.0f) continue;
    const std::array<float, 3> origin{b.origin_range[0], b.origin_range[1], b.origin_range[2]};
    const std::array<float, 3> dir{b.dir_power[0], b.dir_power[1], b.dir_power[2]};
    modern::build_headlight_spot_frustum_asym(origin, dir, up_hint, 1.45f, b.origin_range[3], 2.2f, 0.48f,
                                              st->tile_vp[count]);
    std::memcpy(hl.shadow_vp[count], st->tile_vp[count], sizeof(st->tile_vp[count]));
    hl.beams[bi].color[3] = float(count);
    st->tile_beam_idx[count] = int32_t(bi);
    st->tile_origin[count] = origin;
    st->tile_range[count] = b.origin_range[3];
    st->tile_is_player[count] = (player_has_beam && bi == 0u);
    ++count;
  }
  st->active_tile_count = count;
  hl.count_night[3] = float(count);
}

void HeadlightShadowGpu::fill_volumetric(const Showroom& sr, Renderer::VolumetricState& vs) {
  std::memset(vs.hl_shadow_vp, 0, sizeof(vs.hl_shadow_vp));
  for (int i = 0; i < 4; ++i) vs.hl_shadow_info[i] = -1.0f;
  AtlasState* st = find_state(&sr);
  if (!st || !st->ready || st->active_tile_count == 0u) return;
  for (uint32_t t = 0; t < st->active_tile_count && t < kMaxTiles; ++t) {
    std::memcpy(vs.hl_shadow_vp[t], st->tile_vp[t], sizeof(st->tile_vp[t]));
    vs.hl_shadow_info[t] = float(st->tile_beam_idx[t]);
  }
}

void HeadlightShadowGpu::record_depth_pass(Showroom& sr, VkCommandBuffer cmd, uint32_t slot) {
  AtlasState* st = find_state(&sr);
  if (!st || !st->ready || st->active_tile_count == 0u || !sr.shadow_world_ || !sr.world_textured_) return;
  if (!ensure_tile_sets(sr, *st)) return;

  for (uint32_t t = 0; t < st->active_tile_count; ++t) {
    ShowroomFrame sf = sr.frame_;
    std::memcpy(sf.view_projection, st->tile_vp[t], sizeof(sf.view_projection));
    std::memcpy(st->tile_ubo.ptr(slot * kMaxTiles + t), &sf, sizeof(ShowroomFrame));
  }

  depth_barrier(cmd, st->atlas.image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);

  VkRenderingAttachmentInfo depth_att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  depth_att.imageView = st->atlas.view;
  depth_att.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  depth_att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  depth_att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  depth_att.clearValue.depthStencil = {1.0f, 0u};
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {kAtlasSize, kAtlasSize}};
  ri.layerCount = 1u;
  ri.pDepthAttachment = &depth_att;
  vkCmdBeginRendering(cmd, &ri);

  // Skip sky, billboards, unlit overlays, water, grass, and flat road strips (eliminates road self-shadow acne).
  constexpr uint32_t kSkipMask = 2u | 32u | 1024u | 32768u | 262144u | 1048576u;
  for (uint32_t t = 0; t < st->active_tile_count; ++t) {
    const int32_t tx = int32_t((t & 1u) * kTileSize);
    const int32_t ty = int32_t(((t >> 1u) & 1u) * kTileSize);
    const VkViewport vp{float(tx), float(ty), float(kTileSize), float(kTileSize), 0.0f, 1.0f};
    const VkRect2D sc{{tx, ty}, {kTileSize, kTileSize}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);

    VkDescriptorSet tset = st->tile_sets[slot][t];
    float planes[6][4];
    extract_frustum_planes(st->tile_vp[t], sr.world_transform_, planes);

    sr.world_bind_buffers(cmd, false);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sr.shadow_world_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sr.world_pipeline_layout_, 0, 1, &tset, 0, nullptr);
    for (const auto& d : sr.world_draws_) {
      if (d.blend != 0 || d.decal || (d.flags_u32 & kSkipMask) != 0u || (d.flags_u32 & 256u) != 0u) continue;
      if (d.cull && aabb_outside(planes, d.box_min, d.box_max)) continue;
      ShowroomPush push = d.push;
      sr.world_draw_model(d, sr.world_transform_, push.model);
      std::memcpy(push.uv0, sr.world_sun_, sizeof(push.uv0));
      std::memcpy(push.uv1, sr.world_up_, sizeof(push.uv1));
      push.params[2] = 0.0f;
      vkCmdPushConstants(cmd, sr.world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                         sizeof(ShowroomPush), &push);
      vkCmdDrawIndexed(cmd, d.index_count, 1u, d.first_index, d.vertex_offset, 0u);
    }

    if (!st->tile_is_player[t] && sr.draw_car_) {
      const float player_c[3] = {0.0f, 0.7f, 0.0f};
      if (sphere_in_frustum(st->tile_vp[t], player_c, 3.2f)) sr.record_shadow_car(cmd, nullptr, tset);
    }
    draw_tile_cars(sr, cmd, slot, tset, *st, t);
  }

  vkCmdEndRendering(cmd);
  depth_barrier(cmd, st->atlas.image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  sr.r_.mark(cmd, "hl_shadows");
}

}  // namespace carview
