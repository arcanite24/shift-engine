// Pixel-exact player-car & driver motion-vector Vulkan pass.
// Rasterizes live player car draws + driver geometry directly into motion_vec_ (RGBA16F)
// using read-only resolved scene depth so road/asphalt underneath and beside the car
// keeps Pass 0 static-world velocity without any 3D OBB under-car unblurred rectangle.
#include "render/player_motion_pass.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include "car_motion_frag_spv.h"
#include "render/showroom_cockpit_vis.h"
#include "showroom_internal.h"
#include "showroom_vert_spv.h"
#include "world_vert_spv.h"

namespace carview {

struct PlayerMotionPass::State {
  Showroom* sr = nullptr;
  VkDevice device = VK_NULL_HANDLE;
  VkFormat depth_format = VK_FORMAT_UNDEFINED;
  VkDescriptorSetLayout frame_layout = VK_NULL_HANDLE;
  bool reverse_z = true;
  VkDescriptorSetLayout ubo_set_layout = VK_NULL_HANDLE;
  VkPipelineLayout pipe_layout = VK_NULL_HANDLE;
  VkDescriptorPool ubo_pool = VK_NULL_HANDLE;
  VkDescriptorSet ubo_sets[Renderer::kFramesInFlight]{};
  Showroom::MappedRing ubo{};
  VkPipeline car_pipe = VK_NULL_HANDLE;
  VkPipeline driver_pipe = VK_NULL_HANDLE;
  bool failed = false;
};

namespace {

struct CarMotionUbo {
  float prev_vp_inv_curr_vp[16];
  float inv_size_jit[4];
  float params[4];
};
static_assert(sizeof(CarMotionUbo) == 96);

std::mutex g_pm_mutex;
std::unordered_map<const Renderer*, std::unique_ptr<PlayerMotionPass::State>> g_pm_by_renderer;

VkShaderModule create_module(VkDevice dev, const uint32_t* words, size_t bytes) {
  VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  ci.codeSize = bytes;
  ci.pCode = words;
  VkShaderModule mod = VK_NULL_HANDLE;
  if (vkCreateShaderModule(dev, &ci, nullptr, &mod) != VK_SUCCESS) return VK_NULL_HANDLE;
  return mod;
}

bool create_motion_pipelines(PlayerMotionPass::State& st, const PlayerMotionParams& p) {
  VkShaderModule car_vs = create_module(p.device, kShowroom_vert_spv, sizeof(kShowroom_vert_spv));
  VkShaderModule drv_vs = create_module(p.device, kWorld_vert_spv, sizeof(kWorld_vert_spv));
  VkShaderModule fs = create_module(p.device, kCar_motion_frag_spv, sizeof(kCar_motion_frag_spv));
  if (!car_vs || !drv_vs || !fs) {
    if (car_vs) vkDestroyShaderModule(p.device, car_vs, nullptr);
    if (drv_vs) vkDestroyShaderModule(p.device, drv_vs, nullptr);
    if (fs) vkDestroyShaderModule(p.device, fs, nullptr);
    return false;
  }

  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = 1;
  vp.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL;
  rs.cullMode = VK_CULL_MODE_NONE;
  rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
  rs.depthBiasEnable = VK_TRUE;
  rs.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  ds.depthTestEnable = VK_TRUE;
  ds.depthWriteEnable = VK_FALSE;
  ds.depthCompareOp = p.reverse_z ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_LESS_OR_EQUAL;
  VkPipelineColorBlendAttachmentState ba{};
  ba.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1;
  cb.pAttachments = &ba;
  const VkDynamicState dyn_states[3] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                        VK_DYNAMIC_STATE_DEPTH_BIAS};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 3;
  dyn.pDynamicStates = dyn_states;

  const VkFormat color_fmt = VK_FORMAT_R16G16B16A16_SFLOAT;
  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1;
  rend.pColorAttachmentFormats = &color_fmt;
  rend.depthAttachmentFormat = p.depth_format;

  // 1. Player car pipeline (showroom.vert kCarVertMode=0 + car_motion.frag).
  VkVertexInputBindingDescription car_bind{0, sizeof(bake::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
  const VkVertexInputAttributeDescription car_attr[5] = {
      {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(bake::Vertex, position)},
      {1, 0, VK_FORMAT_R16G16B16A16_SNORM, offsetof(bake::Vertex, frame)},
      {2, 0, VK_FORMAT_R16G16_UNORM, offsetof(bake::Vertex, uv0)},
      {3, 0, VK_FORMAT_R16G16_UNORM, offsetof(bake::Vertex, uv1)},
      {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(bake::Vertex, lighting)}};
  VkPipelineVertexInputStateCreateInfo car_vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  car_vi.vertexBindingDescriptionCount = 1;
  car_vi.pVertexBindingDescriptions = &car_bind;
  car_vi.vertexAttributeDescriptionCount = 5;
  car_vi.pVertexAttributeDescriptions = car_attr;
  const VkPipelineShaderStageCreateInfo car_stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr,
                                                          0, VK_SHADER_STAGE_VERTEX_BIT, car_vs, "main", nullptr},
                                                         {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr,
                                                          0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main", nullptr}};
  VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  pci.pNext = &rend;
  pci.stageCount = 2;
  pci.pStages = car_stages;
  pci.pVertexInputState = &car_vi;
  pci.pInputAssemblyState = &ia;
  pci.pViewportState = &vp;
  pci.pRasterizationState = &rs;
  pci.pMultisampleState = &ms;
  pci.pDepthStencilState = &ds;
  pci.pColorBlendState = &cb;
  pci.pDynamicState = &dyn;
  pci.layout = st.pipe_layout;
  const VkResult r_car = vkCreateGraphicsPipelines(p.device, p.pipe_cache, 1, &pci, nullptr, &st.car_pipe);

  // 2. Player driver pipeline (world.vert kWorldVertMode=1 fast position-only path + car_motion.frag).
  struct WorldVertSpec {
    VkBool32 reverse_z;
    int32_t world_vert_mode;
  } wspec{p.reverse_z ? VK_TRUE : VK_FALSE, 1};
  const VkSpecializationMapEntry wentries[2] = {{1, offsetof(WorldVertSpec, reverse_z), sizeof(VkBool32)},
                                                {7, offsetof(WorldVertSpec, world_vert_mode), sizeof(int32_t)}};
  const VkSpecializationInfo wspec_info{2, wentries, sizeof(wspec), &wspec};
  VkVertexInputBindingDescription drv_bind{0, sizeof(WorldVertex), VK_VERTEX_INPUT_RATE_VERTEX};
  const VkVertexInputAttributeDescription drv_attr[7] = {
      {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(WorldVertex, position)},
      {1, 0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(WorldVertex, normal)},
      {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVertex, uv0)},
      {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(WorldVertex, uv1)},
      {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(WorldVertex, colour)},
      {5, 0, VK_FORMAT_R16G16B16A16_SINT, offsetof(WorldVertex, centre)},
      {6, 0, VK_FORMAT_R16G16_SFLOAT, offsetof(WorldVertex, uv2)}};
  VkPipelineVertexInputStateCreateInfo drv_vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  drv_vi.vertexBindingDescriptionCount = 1;
  drv_vi.pVertexBindingDescriptions = &drv_bind;
  drv_vi.vertexAttributeDescriptionCount = 7;
  drv_vi.pVertexAttributeDescriptions = drv_attr;
  const VkPipelineShaderStageCreateInfo drv_stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr,
                                                          0, VK_SHADER_STAGE_VERTEX_BIT, drv_vs, "main", &wspec_info},
                                                         {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr,
                                                          0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main", nullptr}};
  pci.pStages = drv_stages;
  pci.pVertexInputState = &drv_vi;
  const VkResult r_drv = vkCreateGraphicsPipelines(p.device, p.pipe_cache, 1, &pci, nullptr, &st.driver_pipe);

  vkDestroyShaderModule(p.device, car_vs, nullptr);
  vkDestroyShaderModule(p.device, drv_vs, nullptr);
  vkDestroyShaderModule(p.device, fs, nullptr);
  if (r_car != VK_SUCCESS || r_drv != VK_SUCCESS) {
    std::fprintf(stderr, "ft: PlayerMotionPass pipelines failed: car=%d drv=%d depth_fmt=%d rev_z=%d\n", int(r_car),
                 int(r_drv), int(p.depth_format), int(p.reverse_z));
    return false;
  }
  return true;
}

}  // namespace

void PlayerMotionPass::destroy_state(State& st) {
  if (st.sr && st.ubo.buf.buffer) st.sr->destroy_ubo_ring(st.ubo);
  if (!st.device) return;
  if (st.car_pipe) vkDestroyPipeline(st.device, st.car_pipe, nullptr);
  if (st.driver_pipe) vkDestroyPipeline(st.device, st.driver_pipe, nullptr);
  if (st.pipe_layout) vkDestroyPipelineLayout(st.device, st.pipe_layout, nullptr);
  if (st.ubo_pool) vkDestroyDescriptorPool(st.device, st.ubo_pool, nullptr);
  if (st.ubo_set_layout) vkDestroyDescriptorSetLayout(st.device, st.ubo_set_layout, nullptr);
  st.car_pipe = VK_NULL_HANDLE;
  st.driver_pipe = VK_NULL_HANDLE;
  st.pipe_layout = VK_NULL_HANDLE;
  st.ubo_pool = VK_NULL_HANDLE;
  st.ubo_set_layout = VK_NULL_HANDLE;
  for (auto& ds : st.ubo_sets) ds = VK_NULL_HANDLE;
}

bool PlayerMotionPass::create_ubo_and_layout(State& st, Showroom& sr, VkDevice dev) {
  std::string err;
  if (!sr.create_ubo_ring(st.ubo, sizeof(CarMotionUbo), Renderer::kFramesInFlight, err)) {
    std::fprintf(stderr, "ft: PlayerMotionPass create_ubo_ring failed: %s\n", err.c_str());
    return false;
  }

  VkDescriptorSetLayoutBinding ubo_b{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  VkDescriptorSetLayoutCreateInfo dsl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dsl.bindingCount = 1;
  dsl.pBindings = &ubo_b;
  if (vkCreateDescriptorSetLayout(dev, &dsl, nullptr, &st.ubo_set_layout) != VK_SUCCESS) return false;

  VkDescriptorPoolSize psz{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, Renderer::kFramesInFlight};
  VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dp.maxSets = Renderer::kFramesInFlight;
  dp.poolSizeCount = 1;
  dp.pPoolSizes = &psz;
  if (vkCreateDescriptorPool(dev, &dp, nullptr, &st.ubo_pool) != VK_SUCCESS) return false;

  VkDescriptorSetLayout layouts[Renderer::kFramesInFlight];
  for (uint32_t i = 0; i < Renderer::kFramesInFlight; ++i) layouts[i] = st.ubo_set_layout;
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = st.ubo_pool;
  ai.descriptorSetCount = Renderer::kFramesInFlight;
  ai.pSetLayouts = layouts;
  if (vkAllocateDescriptorSets(dev, &ai, st.ubo_sets) != VK_SUCCESS) return false;

  for (uint32_t i = 0; i < Renderer::kFramesInFlight; ++i) {
    VkDescriptorBufferInfo bi{st.ubo.buf.buffer, st.ubo.offset(i), sizeof(CarMotionUbo)};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = st.ubo_sets[i];
    w.dstBinding = 0;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    w.pBufferInfo = &bi;
    vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
  }

  const VkDescriptorSetLayout set_layouts[2] = {sr.frame_layout_, st.ubo_set_layout};
  VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(ShowroomPush)};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount = 2;
  pl.pSetLayouts = set_layouts;
  pl.pushConstantRangeCount = 1;
  pl.pPushConstantRanges = &pcr;
  return vkCreatePipelineLayout(dev, &pl, nullptr, &st.pipe_layout) == VK_SUCCESS;
}

bool PlayerMotionPass::ensure_ready(State& st, Showroom& sr, const PlayerMotionParams& p) {
  if (st.failed) return false;
  if (!sr.frame_layout_ || !p.device || p.depth_format == VK_FORMAT_UNDEFINED) return false;
  if (st.car_pipe && st.driver_pipe && st.device == p.device && st.depth_format == p.depth_format &&
      st.reverse_z == p.reverse_z && st.frame_layout == sr.frame_layout_) {
    return true;
  }
  if (st.device) destroy_state(st);
  st.device = p.device;
  st.depth_format = p.depth_format;
  st.frame_layout = sr.frame_layout_;
  st.reverse_z = p.reverse_z;
  if (!create_ubo_and_layout(st, sr, p.device) || !create_motion_pipelines(st, p)) {
    destroy_state(st);
    st.failed = true;
    return false;
  }
  return true;
}

void PlayerMotionPass::draw_player(Showroom& sr, const State& st, VkCommandBuffer cmd, VkDescriptorSet ubo_set) {
  const VkDescriptorSet sets[2] = {sr.frame_set_, ubo_set};
  if (!sr.draws_.empty() && sr.vertex_buffer_.buffer && sr.index_buffer_.buffer) {
    const VkDeviceSize zero = 0;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.car_pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.pipe_layout, 0, 2, sets, 0, nullptr);
    vkCmdBindVertexBuffers(cmd, 0, 1, &sr.vertex_buffer_.buffer, &zero);
    vkCmdBindIndexBuffer(cmd, sr.index_buffer_.buffer, 0, VK_INDEX_TYPE_UINT32);
    const bool use_drive_lod1 = sr.have_drive_lod1_ && !sr.force_max_lod_ && sr.world_lit_ && !sr.hub_room_active_ &&
                                !sr.cockpit_camera_active_;
    const bool cull_ext_cp = !sr.cockpit_camera_active_ && sr.world_lit_ && !sr.hub_room_active_;
    for (const auto& d : sr.draws_) {
      const bool lod_skip =
          showroom_lod_group_skipped(d.lod_group, sr.have_drive_lod1_, use_drive_lod1, sr.cockpit_camera_active_);
      const uint32_t klass = uint32_t(d.push.params[0] + 0.5f);
      if (!should_draw_player_motion_part(true, d.detached, lod_skip, cull_ext_cp, d.glass, d.is_blur_rim,
                                          d.is_static_spoke, d.push.params[3], d.cockpit_role, klass)) {
        continue;
      }
      vkCmdPushConstants(cmd, st.pipe_layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                         sizeof(ShowroomPush), &d.push);
      vkCmdDrawIndexed(cmd, d.index_count, 1, d.first_index, d.vertex_offset, 0);
    }
  }

  if (!sr.draw_driver_ || sr.hub_room_active_ || !sr.vfx_ready_ || !sr.driver_buf_.ready() || sr.driver_count_ == 0u) {
    return;
  }
  const auto& ranges = sr.player_driver_ranges_;
  const bool have_ranges = sr.has_player_driver_ranges_;
  const uint32_t fallback_v = sr.cockpit_camera_active_ ? sr.driver_hands_count_ : sr.driver_count_;
  const uint32_t main_v = have_ranges ? ((sr.cockpit_camera_active_ && !ranges.built_for_cockpit)
                                             ? std::min(sr.driver_hands_count_, sr.driver_count_)
                                             : std::min(ranges.main_count, sr.driver_count_))
                                      : fallback_v;
  const uint32_t band_first = have_ranges ? std::min(ranges.wristband_first, sr.driver_count_) : 0u;
  const uint32_t band_v =
      (have_ranges && band_first + ranges.wristband_count <= sr.driver_count_) ? ranges.wristband_count : 0u;
  if (main_v == 0u && band_v == 0u) return;

  const VkDeviceSize at = sr.dyn_sync(sr.driver_buf_, VkDeviceSize(sr.driver_count_) * sizeof(WorldVertex));
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.driver_pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, st.pipe_layout, 0, 2, sets, 0, nullptr);
  vkCmdBindVertexBuffers(cmd, 0, 1, &sr.driver_buf_.buf.buffer, &at);
  ShowroomPush pc{};
  identity(pc.model);
  pc.params[1] = 4194304.0f;  // kFlagDriver
  vkCmdPushConstants(cmd, st.pipe_layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                     sizeof(ShowroomPush), &pc);
  if (main_v > 0u) vkCmdDraw(cmd, main_v, 1, have_ranges ? ranges.main_first : 0u, 0);
  if (band_v > 0u) vkCmdDraw(cmd, band_v, 1, band_first, 0);
}

void PlayerMotionPass::register_showroom(Showroom& sr) {
  if (sr.guest_) return;
  std::lock_guard<std::mutex> lk(g_pm_mutex);
  auto& entry = g_pm_by_renderer[&sr.r_];
  if (entry && entry->sr == &sr) return;
  if (entry) destroy_state(*entry);
  entry = std::make_unique<State>();
  entry->sr = &sr;
}

void PlayerMotionPass::unregister_showroom(const Showroom& sr) {
  std::lock_guard<std::mutex> lk(g_pm_mutex);
  auto it = g_pm_by_renderer.find(&sr.r_);
  if (it == g_pm_by_renderer.end() || it->second->sr != &sr) return;
  destroy_state(*it->second);
  g_pm_by_renderer.erase(it);
}

bool PlayerMotionPass::active_for(const Renderer* r) {
  if (!r) return false;
  std::lock_guard<std::mutex> lk(g_pm_mutex);
  auto it = g_pm_by_renderer.find(r);
  return it != g_pm_by_renderer.end() && it->second && it->second->sr && !it->second->failed &&
         it->second->sr->frame_layout_ != VK_NULL_HANDLE;
}

bool PlayerMotionPass::record(const Renderer* r, VkCommandBuffer cmd, const PlayerMotionParams& p) {
  if (!r || !cmd || !p.motion_image || !p.motion_view || !p.depth_view || p.width == 0u || p.height == 0u) {
    return false;
  }
  std::lock_guard<std::mutex> lk(g_pm_mutex);
  auto it = g_pm_by_renderer.find(r);
  if (it == g_pm_by_renderer.end() || !it->second || !it->second->sr) return false;
  State& st = *it->second;
  Showroom& sr = *st.sr;
  if (!sr.draw_car_) return true;
  if (p.area_w == 0u || p.area_h == 0u) return true;
  if (!sr.frame_set_ || !ensure_ready(st, sr, p)) return false;

  const uint32_t slot = p.frame_slot % Renderer::kFramesInFlight;
  CarMotionUbo ubo{};
  std::memcpy(ubo.prev_vp_inv_curr_vp, p.reproj, sizeof(ubo.prev_vp_inv_curr_vp));
  ubo.inv_size_jit[0] = 1.0f / float(p.width);
  ubo.inv_size_jit[1] = 1.0f / float(p.height);
  ubo.inv_size_jit[2] = p.jitter_x;
  ubo.inv_size_jit[3] = p.jitter_y;
  ubo.params[0] = std::max(p.near_plane, 0.05f);
  ubo.params[1] = p.reverse_z ? 1.0f : 0.0f;
  ubo.params[2] = p.need_reactive ? 1.0f : 0.0f;
  std::memcpy(st.ubo.ptr(slot), &ubo, sizeof(ubo));

  VkImageMemoryBarrier2 bar{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  bar.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  bar.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
  bar.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  bar.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
  bar.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  bar.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  bar.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  bar.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  bar.image = p.motion_image;
  bar.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1;
  dep.pImageMemoryBarriers = &bar;
  vkCmdPipelineBarrier2(cmd, &dep);

  VkRenderingAttachmentInfo col{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  col.imageView = p.motion_view;
  col.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  col.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
  col.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  depth.imageView = p.depth_view;
  depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
  depth.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
  const VkRect2D area{{int32_t(p.area_x), int32_t(p.area_y)},
                      {std::min(p.area_w, p.width - std::min(p.area_x, p.width)),
                       std::min(p.area_h, p.height - std::min(p.area_y, p.height))}};
  if (area.extent.width == 0u || area.extent.height == 0u) return true;
  VkRenderingInfo rend{VK_STRUCTURE_TYPE_RENDERING_INFO};
  rend.renderArea = area;
  rend.layerCount = 1;
  rend.colorAttachmentCount = 1;
  rend.pColorAttachments = &col;
  rend.pDepthAttachment = &depth;
  vkCmdBeginRendering(cmd, &rend);
  VkViewport vp{0.0f, 0.0f, float(p.width), float(p.height), 0.0f, 1.0f};
  vkCmdSetViewport(cmd, 0, 1, &vp);
  vkCmdSetScissor(cmd, 0, 1, &area);
  const float sign = p.reverse_z ? 1.0f : -1.0f;
  vkCmdSetDepthBias(cmd, sign * 12.0f, 0.0f, sign * 2.0f);

  draw_player(sr, st, cmd, st.ubo_sets[slot]);
  vkCmdEndRendering(cmd);
  return true;
}

}  // namespace carview
