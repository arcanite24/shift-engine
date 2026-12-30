// Live Vulkan 2x2 512x512 D32 headlight spot-shadow atlas pass for FH1/FH2/FM3/FM4 night driving.
// Renders GPU-driven world arena indirect casters + cutouts + all cars (removing <3m rival cull),
// unified spot projection / Vulkan Y-down parity, separate player L/R slots 0..1 + nearest AI 2..3.
#include "render/headlight_shadow_gpu.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "render/shadow_perf_helper.h"
#include "render/weather_state.h"
#include "render/xb1_forward_plus.h"
#include "render/xb1_shadow_pass.h"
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
  float mist_opacity = 0.0f;
};

namespace {

std::mutex g_hl_shadow_mutex;
std::unordered_map<const Showroom*, std::unique_ptr<HeadlightShadowGpu::AtlasState>> g_hl_by_sr;
std::unordered_map<const Renderer*, const Showroom*> g_hl_by_renderer;

std::array<float, 3> norm3(std::array<float, 3> v) {
  const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  return (l > 1e-6f) ? std::array<float, 3>{v[0] / l, v[1] / l, v[2] / l} : std::array<float, 3>{0.0f, 0.0f, 1.0f};
}

std::array<float, 3> cross3(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

float dot3(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

void mul4x4(const float a[16], const float b[16], float out[16]) {
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      float sum = 0.0f;
      for (int k = 0; k < 4; ++k) sum += a[k * 4 + row] * b[col * 4 + k];
      out[col * 4 + row] = sum;
    }
  }
}

void depth_barrier(VkCommandBuffer cmd, VkImage img, VkImageLayout old_layout, VkImageLayout new_layout,
                   VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
                   VkAccessFlags2 dst_access) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = src_stage, b.srcAccessMask = src_access;
  b.dstStageMask = dst_stage, b.dstAccessMask = dst_access;
  b.oldLayout = old_layout, b.newLayout = new_layout;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img, b.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1u, dep.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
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

void HeadlightShadowGpu::build_spot_vp(const std::array<float, 3>& origin, const std::array<float, 3>& dir,
                                       const std::array<float, 3>& up_hint, float near_m, float far_m, float tan_x,
                                       float tan_y, float out_vp[16]) {
  const std::array<float, 3> fwd = norm3(dir);
  std::array<float, 3> up_ref = norm3(up_hint);
  if (std::fabs(dot3(fwd, up_ref)) > 0.96f) {
    up_ref =
        (std::fabs(fwd[1]) < 0.96f) ? std::array<float, 3>{0.0f, 1.0f, 0.0f} : std::array<float, 3>{1.0f, 0.0f, 0.0f};
  }
  const std::array<float, 3> right = norm3(cross3(up_ref, fwd));
  const std::array<float, 3> up = cross3(fwd, right);

  // Unified Vulkan clip convention: +X right, -Y up (matching showroom_lights.cpp beam.proj), +Z forward [0, 1].
  float view[16]{};
  view[0] = right[0], view[4] = right[1], view[8] = right[2], view[12] = -dot3(right, origin);
  view[1] = -up[0], view[5] = -up[1], view[9] = -up[2], view[13] = dot3(up, origin);
  view[2] = fwd[0], view[6] = fwd[1], view[10] = fwd[2], view[14] = -dot3(fwd, origin);
  view[15] = 1.0f;

  const float zn = std::clamp(near_m, 0.1f, 3.0f);
  const float zf = std::max(far_m, zn + 5.0f);
  const float tx = std::clamp(tan_x, 0.12f, 4.0f);
  const float ty = std::clamp(tan_y, 0.12f, 4.0f);
  float proj[16]{};
  proj[0] = 1.0f / tx;
  proj[5] = 1.0f / ty;
  proj[10] = zf / (zf - zn);
  proj[11] = 1.0f;
  proj[14] = (-zn * zf) / (zf - zn);

  mul4x4(proj, view, out_vp);
}

void HeadlightShadowGpu::resolve_player_lr_origins(const Showroom& sr, const std::array<float, 3>& fallback_origin,
                                                   std::array<float, 3>& out_left, std::array<float, 3>& out_right) {
  float sum_l[3]{}, sum_r[3]{};
  int cnt_l = 0, cnt_r = 0;
  for (const auto& pt : sr.lamp_points_) {
    if ((pt.channel_mask & 0x01u) == 0u || pt.position[2] < 0.5f) continue;
    if (pt.position[0] < 0.0f) {
      for (int i = 0; i < 3; ++i) sum_l[i] += pt.position[size_t(i)];
      ++cnt_l;
    } else {
      for (int i = 0; i < 3; ++i) sum_r[i] += pt.position[size_t(i)];
      ++cnt_r;
    }
  }
  if (cnt_l > 0) {
    out_left = {sum_l[0] / float(cnt_l), sum_l[1] / float(cnt_l), sum_l[2] / float(cnt_l)};
  } else {
    out_left = {fallback_origin[0] - 0.68f, fallback_origin[1], fallback_origin[2]};
  }
  if (cnt_r > 0) {
    out_right = {sum_r[0] / float(cnt_r), sum_r[1] / float(cnt_r), sum_r[2] / float(cnt_r)};
  } else {
    out_right = {fallback_origin[0] + 0.68f, fallback_origin[1], fallback_origin[2]};
  }
}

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
  for (uint32_t i = 0u; i < kTotal; ++i) layouts[i] = sr.frame_layout_;
  VkDescriptorSet raw[kTotal]{};
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = sr.pool_, ai.descriptorSetCount = kTotal, ai.pSetLayouts = layouts;
  if (vkAllocateDescriptorSets(sr.r_.device_, &ai, raw) != VK_SUCCESS) return false;
  for (uint32_t s = 0u; s < Renderer::kFramesInFlight; ++s) {
    for (uint32_t t = 0u; t < kMaxTiles; ++t) {
      const uint32_t idx = s * kMaxTiles + t;
      st.tile_sets[s][t] = raw[idx];
      VkDescriptorBufferInfo ubo_info{st.tile_ubo.buf.buffer, st.tile_ubo.offset(idx), sizeof(ShowroomFrame)};
      VkDescriptorBufferInfo inst_info{
          sr.car_inst_buf_.ready() ? sr.car_inst_buf_.buf.buffer : sr.empty_inst_ssbo_.buffer, 0u, VK_WHOLE_SIZE};
      const bool has_mat = !sr.guest_ && sr.world_mat_buf_.ready();
      VkDescriptorBufferInfo mat_info{has_mat ? sr.world_mat_buf_.buf.buffer : sr.empty_inst_ssbo_.buffer,
                                      has_mat ? (sr.world_mat_buf_.cap * s) : 0u,
                                      has_mat ? sr.world_mat_buf_.cap : VK_WHOLE_SIZE};
      VkWriteDescriptorSet w[3]{};
      w[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, raw[idx],  0u,     0u, 1u,
              VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,      nullptr, &ubo_info, nullptr};
      w[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, raw[idx],   6u,     0u, 1u,
              VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,      nullptr, &inst_info, nullptr};
      w[2] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, raw[idx],  12u,    0u, 1u,
              VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,      nullptr, &mat_info, nullptr};
      vkUpdateDescriptorSets(sr.r_.device_, 3u, w, 0u, nullptr);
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
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sr.pipeline_layout_, 0u, 1u, &tset, 0u, nullptr);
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
      // Include ALL rival cars inside the spot frustum (removed buggy < 3 m cull; only skip exact emitter self).
      if (d2 >= 0.36f && d2 <= max_r2 && sphere_in_frustum(st.tile_vp[t], c, 3.2f)) {
        any_in = true;
        break;
      }
    }
    const auto& sdraws = !g->far_draws_.empty() ? g->far_draws_ : g->draws_;
    if (!any_in || sdraws.empty() || g->shadow_body_count_ == 0u) continue;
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
  sci.magFilter = VK_FILTER_LINEAR, sci.minFilter = VK_FILTER_LINEAR, sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.compareEnable = VK_TRUE, sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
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
    depth_att.imageView = st->atlas.view, depth_att.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depth_att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, depth_att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth_att.clearValue.depthStencil = {1.0f, 0u};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {kAtlasSize, kAtlasSize}}, ri.layerCount = 1u, ri.pDepthAttachment = &depth_att;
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

float HeadlightShadowGpu::volumetric_mist_opacity(const Renderer* r) {
  std::lock_guard<std::mutex> lk(g_hl_shadow_mutex);
  auto rit = g_hl_by_renderer.find(r);
  if (rit == g_hl_by_renderer.end()) return 0.0f;
  auto it = g_hl_by_sr.find(rit->second);
  if (it == g_hl_by_sr.end() || !it->second) return 0.0f;
  return it->second->mist_opacity;
}

void HeadlightShadowGpu::prepare_tiles(Showroom& sr, Showroom::HeadlightUbo& hl, int beam_count, float beam_gate,
                                       int player_beam_count) {
  hl.count_night[3] = 0.0f;
  for (int i = 0; i < beam_count && i < Showroom::kMaxHeadlightBeams; ++i) hl.beams[i].color[3] = -1.0f;

  AtlasState* st = find_state(&sr);
  if (!st || !st->ready) return;
  st->active_tile_count = 0u;
  for (uint32_t t = 0u; t < kMaxTiles; ++t) st->tile_beam_idx[t] = -1;

  const auto& ng = sr.r_.graphics_settings().nextgen;
  if (ng.any_active() && ng.weather != modern::WeatherQuality::kOff) {
    st->mist_opacity = std::clamp(modern::query_nextgen_weather_for(&sr).mist_opacity, 0.0f, 1.0f);
  } else {
    st->mist_opacity = 0.0f;
  }

  const auto hl_q = ng.headlight_shadows;
  if (hl_q == modern::HeadlightShadowsQuality::kOff || beam_gate <= 0.015f || beam_count <= 0 || !sr.world_textured_ ||
      sr.hub_room_active_) {
    return;
  }

  // Player Left & Right headlamps occupy slots 0..1; nearest AI/traffic occupy slots 2..3.
  const uint32_t max_tiles = (hl_q == modern::HeadlightShadowsQuality::kPlayerOnly)
                                 ? uint32_t(std::clamp(player_beam_count, 0, 2))
                                 : std::min<uint32_t>(kMaxTiles, uint32_t(beam_count));
  const std::array<float, 3> up_hint{sr.world_up_[0], sr.world_up_[1], sr.world_up_[2]};
  uint32_t count = 0u;
  for (uint32_t bi = 0u; bi < uint32_t(beam_count) && count < max_tiles; ++bi) {
    const auto& b = hl.beams[bi];
    if (b.dir_power[3] <= 0.01f || b.origin_range[3] <= 2.0f) continue;
    const std::array<float, 3> origin{b.origin_range[0], b.origin_range[1], b.origin_range[2]};
    const std::array<float, 3> dir{b.dir_power[0], b.dir_power[1], b.dir_power[2]};
    build_spot_vp(origin, dir, up_hint, 1.15f, b.origin_range[3], 2.2f, 0.36f, st->tile_vp[count]);
    std::memcpy(hl.shadow_vp[count], st->tile_vp[count], sizeof(st->tile_vp[count]));
    hl.beams[bi].color[3] = float(count);
    st->tile_beam_idx[count] = int32_t(bi);
    st->tile_origin[count] = origin;
    st->tile_range[count] = b.origin_range[3];
    st->tile_is_player[count] = (int(bi) < player_beam_count);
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
  for (uint32_t t = 0u; t < st->active_tile_count && t < kMaxTiles; ++t) {
    std::memcpy(vs.hl_shadow_vp[t], st->tile_vp[t], sizeof(st->tile_vp[t]));
    vs.hl_shadow_info[t] = float(st->tile_beam_idx[t]);
  }
}

void HeadlightShadowGpu::record_depth_pass(Showroom& sr, VkCommandBuffer cmd, uint32_t slot) {
  // Always dispatch Next-Gen Clustered Forward+ cull + shadow transport (0.0 ms no-op on Retail Pure).
  Xb1ForwardPlus::record_frame(sr, cmd, slot);

  AtlasState* st = find_state(&sr);
  if (!st || !st->ready || st->active_tile_count == 0u || !sr.world_textured_) return;
  if (!ensure_tile_sets(sr, *st)) return;

  for (uint32_t t = 0u; t < st->active_tile_count; ++t) {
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
  depth_att.imageView = st->atlas.view, depth_att.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  depth_att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, depth_att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  depth_att.clearValue.depthStencil = {1.0f, 0u};
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {kAtlasSize, kAtlasSize}}, ri.layerCount = 1u, ri.pDepthAttachment = &depth_att;
  vkCmdBeginRendering(cmd, &ri);

  for (uint32_t t = 0u; t < st->active_tile_count; ++t) {
    const int32_t tx = int32_t((t & 1u) * kTileSize);
    const int32_t ty = int32_t(((t >> 1u) & 1u) * kTileSize);
    const VkViewport vp{float(tx), float(ty), float(kTileSize), float(kTileSize), 0.0f, 1.0f};
    const VkRect2D sc{{tx, ty}, {kTileSize, kTileSize}};
    vkCmdSetViewport(cmd, 0u, 1u, &vp);
    vkCmdSetScissor(cmd, 0u, 1u, &sc);

    VkDescriptorSet tset = st->tile_sets[slot][t];
    // Render GPU-driven world arena indirect casters (opaque + alpha cutouts; falls back to CPU list when !arena_on).
    Xb1ShadowPass::record_gpu_world_shadow_casters(sr, cmd, tset, true);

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
