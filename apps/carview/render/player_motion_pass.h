// Pixel-exact player-car & driver motion-vector pass (replaces the player-car 3D OBB
// pass so under-car asphalt blurs continuously while car body/bumpers/tires/driver stay sharp).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#ifndef CARVIEW_PLAYER_MOTION_RULES_ONLY
#include <volk.h>
#endif

namespace carview {

// Pure per-part inclusion rule for the pixel-exact player-car motion pass.
// Matches main-pass visibility while skipping transparent window glass (so road/world pixels
// viewed through windshield/side windows keep Pass 0 static-world velocity and blur cleanly).
inline bool should_draw_player_motion_part(bool draw_car, bool detached, bool lod_skipped, bool cull_external_cockpit,
                                           bool is_glass, bool is_blur_rim, bool is_static_spoke, float blur_weight,
                                           int8_t cockpit_role, uint32_t material_class) {
  if (!draw_car || detached || lod_skipped) return false;
  if (cull_external_cockpit && (cockpit_role >= 1 || material_class == 5u)) return false;
  if (is_blur_rim) return blur_weight > 0.05f;
  const bool fading_spoke = is_static_spoke && blur_weight > 0.35f && blur_weight < 0.85f;
  if (is_static_spoke && blur_weight >= 0.85f) return false;
  if (is_glass && !fading_spoke) return false;
  return true;
}

// Projects the local player-car AABB (expanded for driver head/mirrors/suspension travel) into a
// 16-px tile-aligned screen renderArea so tile-based GPUs (Adreno GMEM) only load/store RGBA16F
// motion + D32F depth tiles covering the player vehicle instead of the entire viewport.
inline std::array<uint32_t, 4> compute_player_motion_render_area(const float vp[16], const float bmin[3],
                                                                 const float bmax[3], float safe_near, uint32_t rw,
                                                                 uint32_t rh, bool& out_visible) {
  out_visible = true;
  if (!vp || !bmin || !bmax || rw == 0u || rh == 0u) return {0u, 0u, rw, rh};
  const float hx = bmax[0] - bmin[0], hy = bmax[1] - bmin[1], hz = bmax[2] - bmin[2];
  if (hx <= 0.1f || hy <= 0.1f || hz <= 0.1f) return {0u, 0u, rw, rh};
  const float ex_min[3] = {bmin[0] - 0.25f, bmin[1] - 0.25f, bmin[2] - 0.25f};
  const float ex_max[3] = {bmax[0] + 0.25f, bmax[1] + 0.35f, bmax[2] + 0.25f};
  float u0 = 1.0f, v0 = 1.0f, u1 = 0.0f, v1 = 0.0f;
  bool any_in_front = false, any_near = false;
  const float w_eps = std::max(safe_near, 0.05f) * 0.25f;
  for (int c = 0; c < 8; ++c) {
    const float x = (c & 1) ? ex_max[0] : ex_min[0];
    const float y = (c & 2) ? ex_max[1] : ex_min[1];
    const float z = (c & 4) ? ex_max[2] : ex_min[2];
    const float cx = vp[0] * x + vp[4] * y + vp[8] * z + vp[12];
    const float cy = vp[1] * x + vp[5] * y + vp[9] * z + vp[13];
    const float cw = vp[3] * x + vp[7] * y + vp[11] * z + vp[15];
    if (cw <= w_eps) {
      any_near = true;
    } else {
      any_in_front = true;
      const float u = (cx / cw) * 0.5f + 0.5f;
      const float v = (cy / cw) * 0.5f + 0.5f;
      u0 = std::min(u0, u);
      v0 = std::min(v0, v);
      u1 = std::max(u1, u);
      v1 = std::max(v1, v);
    }
  }
  if (!any_in_front) {
    out_visible = false;
    return {0u, 0u, 0u, 0u};
  }
  if (any_near) return {0u, 0u, rw, rh};
  if (u1 <= 0.0f || v1 <= 0.0f || u0 >= 1.0f || v0 >= 1.0f) {
    out_visible = false;
    return {0u, 0u, 0u, 0u};
  }
  const int32_t raw_x0 = std::clamp(int32_t(std::floor(u0 * float(rw))) - 16, 0, int32_t(rw));
  const int32_t raw_y0 = std::clamp(int32_t(std::floor(v0 * float(rh))) - 16, 0, int32_t(rh));
  const int32_t raw_x1 = std::clamp(int32_t(std::ceil(u1 * float(rw))) + 16, 0, int32_t(rw));
  const int32_t raw_y1 = std::clamp(int32_t(std::ceil(v1 * float(rh))) + 16, 0, int32_t(rh));
  const uint32_t x0 = uint32_t(raw_x0) & ~15u;
  const uint32_t y0 = uint32_t(raw_y0) & ~15u;
  const uint32_t x1 = std::min(rw, (uint32_t(raw_x1) + 15u) & ~15u);
  const uint32_t y1 = std::min(rh, (uint32_t(raw_y1) + 15u) & ~15u);
  if (x1 <= x0 || y1 <= y0) {
    out_visible = false;
    return {0u, 0u, 0u, 0u};
  }
  return {x0, y0, x1 - x0, y1 - y0};
}

#ifndef CARVIEW_PLAYER_MOTION_RULES_ONLY

class Renderer;
class Showroom;

struct PlayerMotionParams {
  VkDevice device = VK_NULL_HANDLE;
  VkPipelineCache pipe_cache = VK_NULL_HANDLE;
  VkFormat depth_format = VK_FORMAT_UNDEFINED;
  VkImage motion_image = VK_NULL_HANDLE;
  VkImageView motion_view = VK_NULL_HANDLE;
  VkImageView depth_view = VK_NULL_HANDLE;
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t frame_slot = 0;
  float reproj[16]{};
  float jitter_x = 0.0f;
  float jitter_y = 0.0f;
  float near_plane = 0.2f;
  bool reverse_z = true;
  bool need_reactive = false;
  uint32_t area_x = 0;
  uint32_t area_y = 0;
  uint32_t area_w = 0;
  uint32_t area_h = 0;
};

struct PlayerMotionPass {
  static void register_showroom(Showroom& sr);
  static void unregister_showroom(const Showroom& sr);
  static bool active_for(const Renderer* r);
  static bool record(const Renderer* r, VkCommandBuffer cmd, const PlayerMotionParams& p);

  struct State;

 private:
  static void destroy_state(State& st);
  static bool create_ubo_and_layout(State& st, Showroom& sr, VkDevice dev);
  static bool ensure_ready(State& st, Showroom& sr, const PlayerMotionParams& p);
  static void draw_player(Showroom& sr, const State& st, VkCommandBuffer cmd, VkDescriptorSet ubo_set);
};

inline PlayerMotionParams make_player_motion_params(VkDevice dev, VkPipelineCache cache, VkFormat depth_fmt,
                                                    VkImage mv_img, VkImageView mv_view, VkImageView depth_view,
                                                    uint32_t w, uint32_t h, uint32_t slot, const float reproj[16],
                                                    float jit_x, float jit_y, float near_p, bool rev_z,
                                                    bool need_reactive, const float* cam_vp = nullptr,
                                                    const float* bmin = nullptr, const float* bmax = nullptr) {
  PlayerMotionParams p{dev,   cache, depth_fmt, mv_img, mv_view,       depth_view, w,  h, slot, {},
                       jit_x, jit_y, near_p,    rev_z,  need_reactive, 0u,         0u, w, h};
  for (int i = 0; i < 16; ++i) p.reproj[i] = reproj[i];
  if (cam_vp && bmin && bmax) {
    bool vis = true;
    const auto area = compute_player_motion_render_area(cam_vp, bmin, bmax, near_p, w, h, vis);
    p.area_x = area[0], p.area_y = area[1], p.area_w = vis ? area[2] : 0u, p.area_h = vis ? area[3] : 0u;
  }
  return p;
}

#endif  // CARVIEW_PLAYER_MOTION_RULES_ONLY

}  // namespace carview
