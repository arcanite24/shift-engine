// FH2 Xbox One (Durango ForzaTech) Clustered Forward+ 3D Light Culling (blob_158/160 equivalent)
// + Next-Gen CSM4 / Car PSSM3 GPU buffer transport (set 0 binding 16; 0 overhead on Retail Pure).
#pragma once

#include <vk_mem_alloc.h>
#include <volk.h>

#include <cstdint>
#include <string>

#include "renderer.h"
#include "showroom.h"

namespace carview {

struct Xb1LightGpu {
  float pos_radius[4]{};   // xyz render-space pos, w radius (m)
  float dir_cos[4]{};      // xyz unit spot dir, w cos(outer_half_angle) (<-1.5 for point)
  float color_type[4]{};   // rgb linear HDR color, w type (0=Point, 1=PointAmbient, 2=Spot, 3=SpotSimple)
  float spot_params[4]{};  // x cos(inner_half_angle), y spec_scale, z shadow_tile (-1=none), w atten_k
};
static_assert(sizeof(Xb1LightGpu) == 64u);

struct Xb1ForwardPlusHeaderGpu {
  uint32_t grid_dims[4]{16u, 8u, 24u, 0u};              // nx, ny, nz, active_light_count
  float depth_params[4]{};                              // log_scale, log_bias, inv_w, inv_h
  float cam_fwd_near[4]{0.0f, 0.0f, 1.0f, 0.25f};       // xyz cam_fwd, w near_plane
  float shadow_params[4]{};                             // x csm4_on, y pssm_on, z csm3_bias, w pssm_inv_size
  float pssm_biases[4]{0.012f, 0.025f, 0.050f, 0.05f};  // x/y/z pssm0..2 bias, w border_blend (0.05)
  float csm3_matrix[16]{};                              // 4th World CSM cascade matrix
  float pssm_matrix[3][16]{};                           // 3-cascade Hero Car PSSM matrices
};
static_assert(sizeof(Xb1ForwardPlusHeaderGpu) == 336u);

struct Xb1ForwardPlusGpu {
  static constexpr uint32_t kGridX = 16u;
  static constexpr uint32_t kGridY = 8u;
  static constexpr uint32_t kGridZ = 24u;
  static constexpr uint32_t kClusterCount = kGridX * kGridY * kGridZ;
  static constexpr uint32_t kMaxLights = 64u;
  static constexpr uint32_t kMaxClusterIndices = 16384u;

  Xb1ForwardPlusHeaderGpu hdr{};
  Xb1LightGpu lights[kMaxLights]{};
  uint32_t cluster_grid[kClusterCount]{};
  uint32_t cluster_indices[kMaxClusterIndices]{};
};
static_assert(sizeof(Xb1ForwardPlusGpu) == 82256u);

struct Xb1ClusterCullDispatch {
  VkDevice device = VK_NULL_HANDLE;
  VkPipelineCache pipe_cache = VK_NULL_HANDLE;
  VkBuffer fplus_buf = VK_NULL_HANDLE;
  VkDeviceSize fplus_size = sizeof(Xb1ForwardPlusGpu);
  VkBuffer counter_buf = VK_NULL_HANDLE;
  uint32_t slot = 0u;
  float eye_tanx[4]{};
  float right_tany[4]{};
  float down_far[4]{};
  bool host_readback_barrier = false;
};

struct Xb1ForwardPlus {
  struct Impl;
  static bool init(Showroom& sr, std::string& error);
  static void destroy(const Showroom& sr);
  static void destroy_cull_owner(const void* owner);

  // Descriptor lookup for Showroom set 0 binding 16 and GPU rain set 0 binding 2.
  static bool descriptor_for(const Showroom* sr, uint32_t slot, VkBuffer& out_buf, VkDeviceSize& out_off,
                             VkDeviceSize& out_range);
  static bool descriptor_for_renderer(const Renderer* r, uint32_t slot, VkBuffer& out_buf, VkDeviceSize& out_off,
                                      VkDeviceSize& out_range);

  // Uploads Next-Gen CSM4/PSSM3 + scene dynamic lights and dispatches xb1_cluster_cull.comp.
  // Strict 0.0 ms no-op when Retail Pure (nextgen.any_active() == false).
  static void record_frame(Showroom& sr, VkCommandBuffer cmd, uint32_t slot);

  // Executes xb1_cluster_cull.comp (4x4x4 workgroups) against fplus_buf + counter_buf.
  static bool dispatch_cull(const void* owner, VkCommandBuffer cmd, const Xb1ClusterCullDispatch& d);
};

}  // namespace carview
