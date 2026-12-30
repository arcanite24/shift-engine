// FH2 Xbox One (Durango ForzaTech) Clustered Forward+ 3D Light Culling Pass (blob_158/160).
#include "render/xb1_forward_plus.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>

#include "render/xb1_shadow_pass.h"
#include "showroom_internal.h"
#include "xb1_cluster_cull_comp_spv.h"

namespace carview {
struct Xb1ForwardPlus::Impl {
  struct Host {
    Renderer::Buffer ssbo[Renderer::kFramesInFlight]{};
    Renderer::Buffer counter[Renderer::kFramesInFlight]{};
    bool ready = false;
  };
  static uint32_t gather_scene_lights(const Showroom& sr, Xb1LightGpu out_lights[Xb1ForwardPlusGpu::kMaxLights]);
};

namespace {

constexpr uint32_t kCullSlots = Renderer::kFramesInFlight;
using ForwardPlusHost = Xb1ForwardPlus::Impl::Host;

struct CullPush {
  float eye_tanx[4];
  float right_tany[4];
  float down_far[4];
};
static_assert(sizeof(CullPush) == 48u);

struct CullPipeState {
  VkDevice device = VK_NULL_HANDLE;
  VkDescriptorSetLayout set_lay = VK_NULL_HANDLE;
  VkPipelineLayout play = VK_NULL_HANDLE;
  VkPipeline pipe = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet sets[kCullSlots]{};
  VkBuffer bound_fp[kCullSlots]{};
  VkBuffer bound_cnt[kCullSlots]{};
  bool failed = false;
};

std::mutex g_fp_mutex;
std::unordered_map<const Showroom*, std::unique_ptr<ForwardPlusHost>> g_fp_by_sr;
std::unordered_map<const Renderer*, const Showroom*> g_fp_by_r;
std::unordered_map<const void*, CullPipeState> g_cull_pipes;

void buf_barrier(VkCommandBuffer cmd, VkBuffer buf, VkPipelineStageFlags2 ss, VkAccessFlags2 sa,
                 VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
  VkBufferMemoryBarrier2 b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
  b.srcStageMask = ss, b.srcAccessMask = sa, b.dstStageMask = ds, b.dstAccessMask = da;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.buffer = buf, b.offset = 0u, b.size = VK_WHOLE_SIZE;
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.bufferMemoryBarrierCount = 1u, dep.pBufferMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

void destroy_cull_state(CullPipeState& st) {
  if (st.device) {
    if (st.pipe) vkDestroyPipeline(st.device, st.pipe, nullptr);
    if (st.play) vkDestroyPipelineLayout(st.device, st.play, nullptr);
    if (st.pool) vkDestroyDescriptorPool(st.device, st.pool, nullptr);
    if (st.set_lay) vkDestroyDescriptorSetLayout(st.device, st.set_lay, nullptr);
  }
  st = {};
}

bool ensure_cull_pipeline(CullPipeState& st, VkDevice dev, VkPipelineCache cache) {
  if (st.device == dev && st.pipe) return true;
  if (st.failed && st.device == dev) return false;
  destroy_cull_state(st);
  st.device = dev;

  const VkDescriptorSetLayoutBinding bs[2] = {
      {0u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {1u, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
  };
  VkDescriptorSetLayoutCreateInfo dci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dci.bindingCount = 2u, dci.pBindings = bs;
  if (vkCreateDescriptorSetLayout(dev, &dci, nullptr, &st.set_lay) != VK_SUCCESS) {
    st.failed = true;
    return false;
  }

  VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(CullPush)};
  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = 1u, plci.pSetLayouts = &st.set_lay;
  plci.pushConstantRangeCount = 1u, plci.pPushConstantRanges = &pr;
  if (vkCreatePipelineLayout(dev, &plci, nullptr, &st.play) != VK_SUCCESS) {
    destroy_cull_state(st);
    st.device = dev, st.failed = true;
    return false;
  }

  VkShaderModule cs = VK_NULL_HANDLE;
  VkShaderModuleCreateInfo smci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  smci.codeSize = sizeof(kXb1_cluster_cull_comp_spv), smci.pCode = kXb1_cluster_cull_comp_spv;
  if (vkCreateShaderModule(dev, &smci, nullptr, &cs) != VK_SUCCESS) {
    destroy_cull_state(st);
    st.device = dev, st.failed = true;
    return false;
  }
  VkComputePipelineCreateInfo cpci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cpci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                nullptr,
                0u,
                VK_SHADER_STAGE_COMPUTE_BIT,
                cs,
                "main",
                nullptr};
  cpci.layout = st.play;
  const VkResult pr_res = vkCreateComputePipelines(dev, cache, 1u, &cpci, nullptr, &st.pipe);
  vkDestroyShaderModule(dev, cs, nullptr);
  if (pr_res != VK_SUCCESS) {
    destroy_cull_state(st);
    st.device = dev, st.failed = true;
    return false;
  }

  const VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kCullSlots * 2u};
  VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets = kCullSlots, dpci.poolSizeCount = 1u, dpci.pPoolSizes = &ps;
  if (vkCreateDescriptorPool(dev, &dpci, nullptr, &st.pool) != VK_SUCCESS) {
    destroy_cull_state(st);
    st.device = dev, st.failed = true;
    return false;
  }
  VkDescriptorSetLayout lays[kCullSlots] = {st.set_lay, st.set_lay, st.set_lay};
  VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  dsai.descriptorPool = st.pool, dsai.descriptorSetCount = kCullSlots, dsai.pSetLayouts = lays;
  if (vkAllocateDescriptorSets(dev, &dsai, st.sets) != VK_SUCCESS) {
    destroy_cull_state(st);
    st.device = dev, st.failed = true;
    return false;
  }
  return true;
}

void extract_camera_basis(const float vp[16], float out_right[3], float out_down[3], float out_fwd[3], float& out_tanx,
                          float& out_tany) {
  float f[3] = {vp[3], vp[7], vp[11]};
  float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
  if (fl < 1e-6f) {
    out_right[0] = 1.0f, out_right[1] = 0.0f, out_right[2] = 0.0f;
    out_down[0] = 0.0f, out_down[1] = -1.0f, out_down[2] = 0.0f;
    out_fwd[0] = 0.0f, out_fwd[1] = 0.0f, out_fwd[2] = 1.0f;
    out_tanx = 1.0f, out_tany = 0.5625f;
    return;
  }
  const float inv_fl = 1.0f / fl;
  for (int i = 0; i < 3; ++i) out_fwd[i] = f[i] * inv_fl;

  float r0[3] = {vp[0] * inv_fl, vp[4] * inv_fl, vp[8] * inv_fl};
  float r1[3] = {vp[1] * inv_fl, vp[5] * inv_fl, vp[9] * inv_fl};
  const float jx = r0[0] * out_fwd[0] + r0[1] * out_fwd[1] + r0[2] * out_fwd[2];
  const float jy = r1[0] * out_fwd[0] + r1[1] * out_fwd[1] + r1[2] * out_fwd[2];
  for (int i = 0; i < 3; ++i) {
    r0[i] -= jx * out_fwd[i];
    r1[i] -= jy * out_fwd[i];
  }
  const float rl = std::sqrt(r0[0] * r0[0] + r0[1] * r0[1] + r0[2] * r0[2]);
  const float dl = std::sqrt(r1[0] * r1[0] + r1[1] * r1[1] + r1[2] * r1[2]);
  out_tanx = (rl > 1e-4f) ? std::clamp(1.0f / rl, 0.1f, 8.0f) : 1.0f;
  out_tany = (dl > 1e-4f) ? std::clamp(1.0f / dl, 0.1f, 8.0f) : 0.5625f;
  if (rl > 1e-5f) {
    for (int i = 0; i < 3; ++i) out_right[i] = r0[i] / rl;
  } else {
    out_right[0] = 1.0f, out_right[1] = 0.0f, out_right[2] = 0.0f;
  }
  if (dl > 1e-5f) {
    for (int i = 0; i < 3; ++i) out_down[i] = r1[i] / dl;
  } else {
    out_down[0] = 0.0f, out_down[1] = -1.0f, out_down[2] = 0.0f;
  }
}

}  // namespace

uint32_t Xb1ForwardPlus::Impl::gather_scene_lights(const Showroom& sr,
                                                   Xb1LightGpu out_lights[Xb1ForwardPlusGpu::kMaxLights]) {
  uint32_t count = 0u;
  const float night_w = sr.tod_active_ ? std::clamp(sr.tod_state_.switch_on_lights, 0.0f, 1.0f) : 0.0f;
  // 1. Gather dynamic streetlamp & festival lights from world_glows_ (overflow beyond the 6-light Retail UBO cap).
  if (sr.world_lit_ && !sr.world_glows_.empty() && night_w > 0.04f) {
    const float* wt = sr.world_transform_;
    const float ex = sr.frame_.eye[0], ey = sr.frame_.eye[1], ez = sr.frame_.eye[2];
    const int skip_first = std::clamp(int(sr.frame_.dyn_light_meta[0] + 0.5f), 0, 6);
    int seen_glows = 0;
    for (const auto& g : sr.world_glows_) {
      if (count >= Xb1ForwardPlusGpu::kMaxLights - 8u) break;
      const float sx = float(double(g.position[0]) - sr.world_origin_[0]);
      const float sy = g.position[1];
      const float sz = float(double(g.position[2]) - sr.world_origin_[1]);
      const float rx = wt[0] * sx + wt[4] * sy + wt[8] * sz + wt[12];
      const float ry = wt[1] * sx + wt[5] * sy + wt[9] * sz + wt[13];
      const float rz = wt[2] * sx + wt[6] * sy + wt[10] * sz + wt[14];
      const float dx = rx - ex, dy = ry - ey, dz = rz - ez;
      if (dx * dx + dy * dy + dz * dz > 180.0f * 180.0f) continue;
      if (++seen_glows <= skip_first) continue;  // Already covered by Retail dyn_light_pos[0..5]
      Xb1LightGpu& dst = out_lights[count++];
      dst.pos_radius[0] = rx, dst.pos_radius[1] = ry, dst.pos_radius[2] = rz;
      dst.pos_radius[3] = std::clamp(g.radius * 5.0f, 6.0f, 26.0f);
      dst.dir_cos[0] = 0.0f, dst.dir_cos[1] = -1.0f, dst.dir_cos[2] = 0.0f, dst.dir_cos[3] = -2.0f;
      const float scale = night_w * 0.85f;
      dst.color_type[0] = g.color[0] * scale;
      dst.color_type[1] = g.color[1] * scale;
      dst.color_type[2] = g.color[2] * scale;
      dst.color_type[3] = 0.0f;  // Point light
      dst.spot_params[0] = 0.0f, dst.spot_params[1] = 0.55f, dst.spot_params[2] = -1.0f, dst.spot_params[3] = 0.022f;
    }
  }
  // 2. Mirror active volumetric headlight cones as Spot lights for GPU rain & Forward+ lighting.
  if (sr.vol_night_factor_ > 0.02f && sr.vol_beam_count_ > 0u) {
    for (uint32_t bi = 0u; bi < sr.vol_beam_count_ && bi < 8u && count < Xb1ForwardPlusGpu::kMaxLights; ++bi) {
      const auto& vb = sr.vol_beams_[bi];
      if (vb.dir_power[3] <= 0.01f || vb.origin_range[3] <= 2.0f) continue;
      Xb1LightGpu& dst = out_lights[count++];
      for (int k = 0; k < 4; ++k) dst.pos_radius[k] = vb.origin_range[k];
      dst.dir_cos[0] = vb.dir_power[0], dst.dir_cos[1] = vb.dir_power[1], dst.dir_cos[2] = vb.dir_power[2];
      dst.dir_cos[3] = std::clamp(vb.color_cos[3], 0.55f, 0.96f);
      const float pwr = std::min(vb.dir_power[3], 2.5f) * sr.vol_night_factor_ * 0.35f;
      dst.color_type[0] = vb.color_cos[0] * pwr;
      dst.color_type[1] = vb.color_cos[1] * pwr;
      dst.color_type[2] = vb.color_cos[2] * pwr;
      dst.color_type[3] = 3.0f;  // Rain-only mirrored headlight spot (road/car use dedicated shadowed cookie pass)
      dst.spot_params[0] = std::min(dst.dir_cos[3] + 0.14f, 0.98f);
      dst.spot_params[1] = 0.0f;
      dst.spot_params[2] = -2.0f;  // Sentinel: skipped by opaque road/car Forward+ loops to prevent NC-R5 bypass
      dst.spot_params[3] = 0.028f;
    }
  }
  return count;
}

bool Xb1ForwardPlus::init(Showroom& sr, std::string& error) {
  if (sr.guest_ || !sr.r_.device_) return true;
  {
    std::lock_guard<std::mutex> lk(g_fp_mutex);
    if (g_fp_by_sr.count(&sr)) return true;
  }

  auto h = std::make_unique<ForwardPlusHost>();
  for (uint32_t s = 0u; s < kCullSlots; ++s) {
    if (!sr.r_.create_buffer(sizeof(Xb1ForwardPlusGpu),
                             VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, h->ssbo[s]) ||
        !sr.r_.create_buffer(16u, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, h->counter[s])) {
      for (uint32_t k = 0u; k <= s; ++k) {
        sr.r_.destroy_buffer(h->ssbo[k]);
        sr.r_.destroy_buffer(h->counter[k]);
      }
      error = "xb1 forward+ cluster buffers";
      return false;
    }
  }

  const bool cleared = sr.r_.submit_once([&](VkCommandBuffer cmd) {
    for (uint32_t s = 0u; s < kCullSlots; ++s) {
      vkCmdFillBuffer(cmd, h->ssbo[s].buffer, 0u, sizeof(Xb1ForwardPlusGpu), 0u);
      vkCmdFillBuffer(cmd, h->counter[s].buffer, 0u, 16u, 0u);
      buf_barrier(cmd, h->ssbo[s].buffer, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                  VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    }
  });
  if (!cleared) {
    for (uint32_t s = 0u; s < kCullSlots; ++s) {
      sr.r_.destroy_buffer(h->ssbo[s]);
      sr.r_.destroy_buffer(h->counter[s]);
    }
    error = "xb1 forward+ initial clear";
    return false;
  }

  h->ready = true;
  {
    std::lock_guard<std::mutex> lk(g_fp_mutex);
    g_fp_by_sr[&sr] = std::move(h);
    g_fp_by_r[&sr.r_] = &sr;
  }
  return true;
}

void Xb1ForwardPlus::destroy(const Showroom& sr) {
  std::unique_ptr<ForwardPlusHost> doomed;
  {
    std::lock_guard<std::mutex> lk(g_fp_mutex);
    if (auto it = g_fp_by_sr.find(&sr); it != g_fp_by_sr.end()) {
      doomed = std::move(it->second);
      g_fp_by_sr.erase(it);
    }
    if (auto rit = g_fp_by_r.find(&sr.r_); rit != g_fp_by_r.end() && rit->second == &sr) g_fp_by_r.erase(rit);
  }
  destroy_cull_owner(&sr);
  if (!doomed || !sr.r_.device_) return;
  for (uint32_t s = 0u; s < kCullSlots; ++s) {
    sr.r_.destroy_buffer(doomed->ssbo[s]);
    sr.r_.destroy_buffer(doomed->counter[s]);
  }
}

void Xb1ForwardPlus::destroy_cull_owner(const void* owner) {
  if (!owner) return;
  std::lock_guard<std::mutex> lk(g_fp_mutex);
  if (auto it = g_cull_pipes.find(owner); it != g_cull_pipes.end()) {
    destroy_cull_state(it->second);
    g_cull_pipes.erase(it);
  }
}

bool Xb1ForwardPlus::descriptor_for(const Showroom* sr, uint32_t slot, VkBuffer& out_buf, VkDeviceSize& out_off,
                                    VkDeviceSize& out_range) {
  std::lock_guard<std::mutex> lk(g_fp_mutex);
  auto it = g_fp_by_sr.find(sr);
  if (it == g_fp_by_sr.end() || !it->second || !it->second->ready) return false;
  out_buf = it->second->ssbo[slot % kCullSlots].buffer;
  out_off = 0u;
  out_range = sizeof(Xb1ForwardPlusGpu);
  return out_buf != VK_NULL_HANDLE;
}

bool Xb1ForwardPlus::descriptor_for_renderer(const Renderer* r, uint32_t slot, VkBuffer& out_buf, VkDeviceSize& out_off,
                                             VkDeviceSize& out_range) {
  std::lock_guard<std::mutex> lk(g_fp_mutex);
  auto rit = g_fp_by_r.find(r);
  if (rit == g_fp_by_r.end()) return false;
  auto it = g_fp_by_sr.find(rit->second);
  if (it == g_fp_by_sr.end() || !it->second || !it->second->ready) return false;
  out_buf = it->second->ssbo[slot % kCullSlots].buffer;
  out_off = 0u;
  out_range = sizeof(Xb1ForwardPlusGpu);
  return out_buf != VK_NULL_HANDLE;
}

bool Xb1ForwardPlus::dispatch_cull(const void* owner, VkCommandBuffer cmd, const Xb1ClusterCullDispatch& d) {
  if (!owner || !cmd || !d.device || !d.fplus_buf || !d.counter_buf) return false;
  std::lock_guard<std::mutex> lk(g_fp_mutex);
  CullPipeState& st = g_cull_pipes[owner];
  if (!ensure_cull_pipeline(st, d.device, d.pipe_cache)) return false;

  const uint32_t s = d.slot % kCullSlots;
  if (st.bound_fp[s] != d.fplus_buf || st.bound_cnt[s] != d.counter_buf) {
    VkDescriptorBufferInfo bi0{d.fplus_buf, 0u, d.fplus_size};
    VkDescriptorBufferInfo bi1{d.counter_buf, 0u, 16u};
    VkWriteDescriptorSet w[2]{};
    w[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.sets[s], 0u,     0u, 1u,
            VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,      nullptr, &bi0,       nullptr};
    w[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, st.sets[s], 1u,     0u, 1u,
            VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,      nullptr, &bi1,       nullptr};
    vkUpdateDescriptorSets(d.device, 2u, w, 0u, nullptr);
    st.bound_fp[s] = d.fplus_buf;
    st.bound_cnt[s] = d.counter_buf;
  }

  vkCmdFillBuffer(cmd, d.counter_buf, 0u, 4u, 0u);
  buf_barrier(cmd, d.counter_buf, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
              VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

  CullPush pc{};
  std::memcpy(pc.eye_tanx, d.eye_tanx, sizeof(pc.eye_tanx));
  std::memcpy(pc.right_tany, d.right_tany, sizeof(pc.right_tany));
  std::memcpy(pc.down_far, d.down_far, sizeof(pc.down_far));

  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, st.play, 0u, 1u, &st.sets[s], 0u, nullptr);
  vkCmdPushConstants(cmd, st.play, VK_SHADER_STAGE_COMPUTE_BIT, 0u, sizeof(pc), &pc);
  vkCmdDispatch(cmd, Xb1ForwardPlusGpu::kGridX / 4u, Xb1ForwardPlusGpu::kGridY / 4u, Xb1ForwardPlusGpu::kGridZ / 4u);

  const VkPipelineStageFlags2 dst_stage = d.host_readback_barrier
                                              ? (VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COPY_BIT)
                                              : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  const VkAccessFlags2 dst_acc = d.host_readback_barrier
                                     ? (VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_TRANSFER_READ_BIT)
                                     : VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
  buf_barrier(cmd, d.fplus_buf, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, dst_stage,
              dst_acc);
  return true;
}

void Xb1ForwardPlus::record_frame(Showroom& sr, VkCommandBuffer cmd, uint32_t slot) {
  if (sr.guest_ || !sr.r_.graphics_settings().nextgen.any_active()) return;

  VkBuffer fp_buf = VK_NULL_HANDLE;
  VkBuffer cnt_buf = VK_NULL_HANDLE;
  {
    std::lock_guard<std::mutex> lk(g_fp_mutex);
    auto it = g_fp_by_sr.find(&sr);
    if (it == g_fp_by_sr.end() || !it->second || !it->second->ready) return;
    fp_buf = it->second->ssbo[slot % kCullSlots].buffer;
    cnt_buf = it->second->counter[slot % kCullSlots].buffer;
  }

  struct UploadBlock {
    Xb1ForwardPlusHeaderGpu hdr;
    Xb1LightGpu lights[Xb1ForwardPlusGpu::kMaxLights];
  } up{};
  static_assert(sizeof(UploadBlock) == sizeof(Xb1ForwardPlusHeaderGpu) + sizeof(Xb1LightGpu) * 64u);

  const uint32_t rw = std::max(sr.r_.render_width(), 1u);
  const uint32_t rh = std::max(sr.r_.render_height(), 1u);
  const float z_near = std::max(sr.r_.cam_near_, 0.10f);
  const float z_far = std::clamp(sr.r_.cam_far_, 120.0f, 320.0f);
  const float log_scale = float(Xb1ForwardPlusGpu::kGridZ) / std::log2(z_far / z_near);
  const float log_bias = -std::log2(z_near) * log_scale;

  float cam_right[3]{}, cam_down[3]{}, cam_fwd[3]{};
  float tan_x = 1.0f, tan_y = 0.5625f;
  extract_camera_basis(sr.frame_.view_projection, cam_right, cam_down, cam_fwd, tan_x, tan_y);

  up.hdr.grid_dims[0] = Xb1ForwardPlusGpu::kGridX;
  up.hdr.grid_dims[1] = Xb1ForwardPlusGpu::kGridY;
  up.hdr.grid_dims[2] = Xb1ForwardPlusGpu::kGridZ;
  up.hdr.grid_dims[3] = Impl::gather_scene_lights(sr, up.lights);
  up.hdr.depth_params[0] = log_scale;
  up.hdr.depth_params[1] = log_bias;
  up.hdr.depth_params[2] = 1.0f / float(rw);
  up.hdr.depth_params[3] = 1.0f / float(rh);
  up.hdr.cam_fwd_near[0] = cam_fwd[0], up.hdr.cam_fwd_near[1] = cam_fwd[1], up.hdr.cam_fwd_near[2] = cam_fwd[2];
  up.hdr.cam_fwd_near[3] = z_near;

  Xb1ShadowFrameInfo sh{};
  if (Xb1ShadowPass::query_frame_info(&sr, sh) && sh.csm4_active) {
    up.hdr.shadow_params[0] = 1.0f;
    up.hdr.shadow_params[1] = sh.pssm_active ? 1.0f : 0.0f;
    up.hdr.shadow_params[2] = sh.csm3_bias;
    up.hdr.shadow_params[3] = sh.pssm_inv_size;
    up.hdr.pssm_biases[0] = sh.pssm_biases[0];
    up.hdr.pssm_biases[1] = sh.pssm_biases[1];
    up.hdr.pssm_biases[2] = sh.pssm_biases[2];
    up.hdr.pssm_biases[3] = 0.05f;
    std::memcpy(up.hdr.csm3_matrix, sh.csm3_matrix, sizeof(up.hdr.csm3_matrix));
    std::memcpy(up.hdr.pssm_matrix, sh.pssm_matrix, sizeof(up.hdr.pssm_matrix));
  }

  vkCmdUpdateBuffer(cmd, fp_buf, 0u, sizeof(UploadBlock), &up);
  buf_barrier(cmd, fp_buf, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
              VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
              VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

  Xb1ClusterCullDispatch cd{};
  cd.device = sr.r_.device_;
  cd.pipe_cache = sr.r_.pipeline_cache();
  cd.fplus_buf = fp_buf;
  cd.fplus_size = sizeof(Xb1ForwardPlusGpu);
  cd.counter_buf = cnt_buf;
  cd.slot = slot;
  cd.eye_tanx[0] = sr.frame_.eye[0], cd.eye_tanx[1] = sr.frame_.eye[1], cd.eye_tanx[2] = sr.frame_.eye[2];
  cd.eye_tanx[3] = tan_x;
  cd.right_tany[0] = cam_right[0], cd.right_tany[1] = cam_right[1], cd.right_tany[2] = cam_right[2];
  cd.right_tany[3] = tan_y;
  cd.down_far[0] = cam_down[0], cd.down_far[1] = cam_down[1], cd.down_far[2] = cam_down[2];
  cd.down_far[3] = z_far;
  dispatch_cull(&sr, cmd, cd);
  sr.r_.mark(cmd, "xb1_fplus");
}

}  // namespace carview
