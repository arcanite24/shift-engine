// Pixel-exact player-car & driver motion-vector pass (replaces the player-car 3D OBB
// pass so under-car asphalt blurs continuously while car body/bumpers/tires/driver stay sharp).
#pragma once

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
                                                    bool need_reactive) {
  PlayerMotionParams p{dev, cache, depth_fmt, mv_img, mv_view, depth_view,   w, h, slot,
                       {},  jit_x, jit_y,     near_p, rev_z,   need_reactive};
  for (int i = 0; i < 16; ++i) p.reproj[i] = reproj[i];
  return p;
}

#endif  // CARVIEW_PLAYER_MOTION_RULES_ONLY

}  // namespace carview
