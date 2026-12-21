#include "render/world_draw_grid.h"
#include "showroom_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <mutex>
#include <unordered_map>

namespace carview {
namespace {

constexpr uint32_t kMaxShadowTrees = 2048;
// Cross-quad (X-card: 2 orthogonal vertical cards) + horizontal canopy crown cap = 3 quads (18 verts) per tree
// so noon sun casts full dappled foliage shadows instead of razor-thin vertical slivers.
constexpr uint32_t kVertsPerShadowTree = 18u;
constexpr uint32_t kMaxShadowTreeVerts = kMaxShadowTrees * kVertsPerShadowTree;

struct ShadowTreeBatch {
  uint32_t texture = kNoWorldTexture;
  uint32_t first_vertex = 0;
  uint32_t vertex_count = 0;
};

struct ShadowTreeCache {
  Renderer::Buffer vb;
  void* mapped = nullptr;
  std::vector<WorldVertex> cpu;
  std::vector<ShadowTreeBatch> batches;
  uint64_t world_gen = 0;
  float eye_sc[3] = {1e9f, 1e9f, 1e9f};
  float sun_sc[3] = {0.0f, 1.0f, 0.0f};
  float max_tree_r = 0.0f;
  uint64_t ver = 0;
  uint64_t slot_ver[Renderer::kFramesInFlight] = {};
};

std::mutex g_shadow_tree_mutex;
std::unordered_map<const Showroom*, std::unique_ptr<ShadowTreeCache>> g_shadow_tree_caches;

}  // namespace

bool Showroom::shadows_on() const {
  return shadow_set_ && shadow_world_ && r_.shadow_size_ > 1 && world_textured_ && !world_draws_.empty() &&
         (!tod_active_ || tod_state_.shadow_intensity > 0.001f);
}

void Showroom::place_shadow() {
  const ShadowSettings& s = r_.options_.shadow;
  const auto pcss_q = r_.graphics_settings().shadow_pcss;
  const bool three_cascades = (r_.shadow_cascades_ >= 3u) && (shadow_set_mid_ != VK_NULL_HANDLE) &&
                              (shadow_set_far_ != VK_NULL_HANDLE);
  // Wire parsed TrackSettings.xml ShadowEnds (ShadowNear / InGameShadowEnd) into stabilized CSM splits.
  // In 2-cascade retail mode, give Near enough reach (~34 m) so high-res car & roadside shadows stay crisp
  // and let Far extend out to ~210+ m with building/tree shadow casters enabled.
  const float parsed_near = tod_active_ ? std::clamp(tod_state_.shadow_near, 38.0f, 55.0f)
                                        : (three_cascades ? 38.0f : std::min(s.radius, 45.0f));
  const float parsed_far =
      tod_active_ ? std::clamp(tod_state_.shadow_far, 180.0f, 360.0f)
                  : (three_cascades ? 320.0f : std::max(s.radius * 3.5f, 210.0f));
  const float dist_scale = carview::modern::shadow_distance_scale(r_.graphics_settings().shadow_distance);
#ifdef __ANDROID__
  // Keep Near cascade tightly focused around the player car (22-24 m radius -> 2.3-4.3 cm/texel
  // at 1024-2048) instead of stretching to 34 m, while Far covers the full 180-220 m horizon.
  const float base_near = three_cascades ? std::min(parsed_near, 22.0f) : std::min(s.radius, 24.0f);
  const float base_far = three_cascades
                             ? (pcss_q == modern::ShadowPcss::kUltra ? std::max(parsed_far, 260.0f) : parsed_far)
                             : std::max(s.radius * 5.5f, parsed_far);
#else
  const float base_near = three_cascades ? parsed_near : std::max(std::min(s.radius, parsed_near), 34.0f);
  const float base_far = three_cascades
                             ? (pcss_q == modern::ShadowPcss::kUltra ? std::max(parsed_far, 260.0f) : parsed_far)
                             : std::max(s.radius * 3.5f, parsed_far);
#endif
  // Keep near_radius tight around the player car while stretching mid & far cascades by shadow_distance_scale.
  const float near_radius = base_near * std::clamp(0.85f + 0.15f * dist_scale, 0.85f, 1.35f);
  const float far_radius = std::clamp(base_far * dist_scale, 140.0f, 1150.0f);
  const float mid_radius = std::clamp(std::sqrt(near_radius * far_radius), near_radius * 2.2f, far_radius * 0.55f);
  const float kDepth = std::max(1200.0f, far_radius * 2.5f);
  auto dot3 = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
  auto normalise = [&](float* v) {
    const float l = std::sqrt(dot3(v, v));
    if (l < 1e-6f) return false;
    for (int k = 0; k < 3; ++k) v[k] /= l;
    return true;
  };
  auto cross = [](const float* a, const float* b, float* out) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
  };
  const float* from = shadow_direction_set_ ? shadow_direction_ : world_sun_;
  float sun[3] = {from[0], from[1], from[2]};
  float up[3] = {world_up_[0], world_up_[1], world_up_[2]};
  if (!normalise(sun)) sun[0] = 0, sun[1] = 1, sun[2] = 0;
  if (!normalise(up)) up[0] = 0, up[1] = 1, up[2] = 0;
  const float* vp = frame_.view_projection;
  float ahead[3] = {vp[3], vp[7], vp[11]};
  const float along_up = dot3(ahead, up);
  for (int k = 0; k < 3; ++k) ahead[k] -= along_up * up[k];
  if (!normalise(ahead)) ahead[0] = 0, ahead[1] = 0, ahead[2] = 1;
  const float forward[3] = {-sun[0], -sun[1], -sun[2]};
  float right[3], across[3];
  cross(forward, up, right);
  if (!normalise(right)) {
    const float x[3] = {1, 0, 0};
    cross(forward, x, right);
    normalise(right);
  }
  cross(right, forward, across);
  // Anchor texel grid to a LOCAL 64 m world cell origin (lever arm <= 45 m instead of 2-5 km
  // Colorado origin) so continuous TOD sun progression and idle suspension micro-heave produce
  // zero float32 rounding shimmer on static shadows!
  const double cell_gx = std::floor(world_origin_[0] / 64.0) * 64.0;
  const double cell_gz = std::floor(world_origin_[1] / 64.0) * 64.0;
  const float local_dx = float(cell_gx - world_origin_[0]);
  const float local_dz = float(cell_gz - world_origin_[1]);
  const float local_anchor[3] = {
      world_transform_[12] + world_transform_[0] * local_dx + world_transform_[8] * local_dz,
      world_transform_[13] + world_transform_[1] * local_dx + world_transform_[9] * local_dz,
      world_transform_[14] + world_transform_[2] * local_dx + world_transform_[10] * local_dz,
  };
  const float ox = dot3(local_anchor, right), oy = dot3(local_anchor, across), oz = dot3(local_anchor, sun);

  auto build_cascade = [&](float radius, float ahead_bias, float m[16], float& texel_out, float centre_out[3]) {
    for (int k = 0; k < 3; ++k) centre_out[k] = frame_.eye[k] + ahead[k] * radius * ahead_bias;
    const float texel =
        64.0f / std::max(1.0f, std::round(64.0f / std::max(2.0f * radius / float(r_.shadow_size_), 1e-4f)));
    radius = 0.5f * texel * float(r_.shadow_size_), texel_out = texel;
    float cx = dot3(centre_out, right), cy = dot3(centre_out, across);
    cx = ox + std::round((cx - ox) / texel) * texel;
    cy = oy + std::round((cy - oy) / texel) * texel;
    const float depth_step = (2.0f * kDepth) / 1048576.0f;
    const float cz = oz + std::round((dot3(centre_out, sun) - oz) / depth_step) * depth_step;
    std::memset(m, 0, 16 * sizeof(float));
    for (int k = 0; k < 3; ++k) {
      m[k * 4 + 0] = right[k] / radius;
      m[k * 4 + 1] = across[k] / radius;
      m[k * 4 + 2] = -sun[k] / (2.0f * kDepth);
    }
    m[12] = -cx / radius;
    m[13] = -cy / radius;
    m[14] = 0.5f + cz / (2.0f * kDepth);
    m[15] = 1.0f;
  };

  float m_near[16], m_mid[16], m_far[16];
  float texel_near = 0.0f, texel_mid = 0.0f, texel_far = 0.0f;
  float centre_near[3], centre_mid[3], centre_far[3];
  build_cascade(near_radius, 0.28f, m_near, texel_near, centre_near);
  if (three_cascades) {
    build_cascade(mid_radius, 0.50f, m_mid, texel_mid, centre_mid);
  } else {
    std::memset(m_mid, 0, sizeof m_mid);
    centre_mid[0] = centre_mid[1] = centre_mid[2] = 0.0f;
  }
  build_cascade(far_radius, 0.52f, m_far, texel_far, centre_far);

  // Compute inverse of rigid/affine world_transform_ so cached shadow cascades stored in
  // scenery-space stay pixel-locked across turns and driving (zero 30 Hz shadow sliding).
  auto mul_mat4 = [](const float a[16], const float b[16], float out[16]) {
    for (int col = 0; col < 4; ++col) {
      for (int row = 0; row < 4; ++row) {
        out[col * 4 + row] = a[0 * 4 + row] * b[col * 4 + 0] + a[1 * 4 + row] * b[col * 4 + 1] +
                             a[2 * 4 + row] * b[col * 4 + 2] + a[3 * 4 + row] * b[col * 4 + 3];
      }
    }
  };
  auto invert_affine = [](const float m[16], float inv[16]) -> bool {
    const float a00 = m[0], a01 = m[4], a02 = m[8];
    const float a10 = m[1], a11 = m[5], a12 = m[9];
    const float a20 = m[2], a21 = m[6], a22 = m[10];
    const float c00 = a11 * a22 - a12 * a21;
    const float c01 = -(a10 * a22 - a12 * a20);
    const float c02 = a10 * a21 - a11 * a20;
    const float det = a00 * c00 + a01 * c01 + a02 * c02;
    if (std::fabs(det) < 1e-8f) return false;
    const float id = 1.0f / det;
    const float r00 = c00 * id;
    const float r01 = -(a01 * a22 - a02 * a21) * id;
    const float r02 = (a01 * a12 - a02 * a11) * id;
    const float r10 = c01 * id;
    const float r11 = (a00 * a22 - a02 * a20) * id;
    const float r12 = -(a00 * a12 - a02 * a10) * id;
    const float r20 = c02 * id;
    const float r21 = -(a00 * a21 - a01 * a20) * id;
    const float r22 = (a00 * a11 - a01 * a10) * id;
    const float tx = m[12], ty = m[13], tz = m[14];
    inv[0] = r00; inv[4] = r01; inv[8]  = r02; inv[12] = -(r00 * tx + r01 * ty + r02 * tz);
    inv[1] = r10; inv[5] = r11; inv[9]  = r12; inv[13] = -(r10 * tx + r11 * ty + r12 * tz);
    inv[2] = r20; inv[6] = r21; inv[10] = r22; inv[14] = -(r20 * tx + r21 * ty + r22 * tz);
    inv[3] = 0.0f; inv[7] = 0.0f; inv[11] = 0.0f; inv[15] = 1.0f;
    return true;
  };
  float inv_world[16];
  const bool have_inv_world = invert_affine(world_transform_, inv_world);

  // Compare sun direction in scenery space so vehicle turns do not trigger spurious cascade resets;
  // only actual time-of-day sun movement invalidates the cached cascade.
  float sun_sc[3] = {sun[0], sun[1], sun[2]};
  if (have_inv_world) {
    sun_sc[0] = inv_world[0] * sun[0] + inv_world[4] * sun[1] + inv_world[8] * sun[2];
    sun_sc[1] = inv_world[1] * sun[0] + inv_world[5] * sun[1] + inv_world[9] * sun[2];
    sun_sc[2] = inv_world[2] * sun[0] + inv_world[6] * sun[1] + inv_world[10] * sun[2];
    const float len = std::sqrt(sun_sc[0] * sun_sc[0] + sun_sc[1] * sun_sc[1] + sun_sc[2] * sun_sc[2]);
    if (len > 1e-6f) {
      sun_sc[0] /= len;
      sun_sc[1] /= len;
      sun_sc[2] /= len;
    }
  }
  const float sun_dot =
      sun_sc[0] * shadow_cached_sun_[0] + sun_sc[1] * shadow_cached_sun_[1] + sun_sc[2] * shadow_cached_sun_[2];
  const bool atlas_reset = !shadow_atlas_valid_ || (shadow_atlas_world_gen_ != world_generation_) || (sun_dot < 0.9999f);
  if (atlas_reset) {
    shadow_cached_sun_[0] = sun_sc[0];
    shadow_cached_sun_[1] = sun_sc[1];
    shadow_cached_sun_[2] = sun_sc[2];
  }
#if defined(__ANDROID__)
  // With per-layer 2D array cascades (each layer cleared independently with UBWC-safe
  // LOAD_OP_CLEAR), refresh Near every frame (120 Hz) and stagger the world-locked Far
  // cascade to every 4th frame (30 Hz at 120 FPS, matching retail FH1 with zero shimmer),
  // phase-locked to (frame % 4 == 2) so it never stacks with env_cubemap (% 4 == 0) or
  // env_prefilter (% 4 == 1).
  const bool need_far_now = !shadow_atlas_valid_ || (sun_dot < 0.9999f) || !have_inv_world;
  if (need_far_now) {
    shadow_update_mid_ = three_cascades;
    shadow_update_far_ = true;
  } else if (scene_frozen_) {
    shadow_update_mid_ = false;
    shadow_update_far_ = false;
  } else {
    shadow_update_mid_ = three_cascades && ((world_frame_ & 1ull) == 1ull);
    shadow_update_far_ = ((world_frame_ & 3ull) == 2ull);
  }
#elif defined(__EMSCRIPTEN__)
  // Refresh all active cascades every frame on WebGPU.
  shadow_update_mid_ = three_cascades;
  shadow_update_far_ = true;
#elif defined(__APPLE__)
  // Alternate world-locked Mid (odd frames, 60 Hz) and Far (even frames, 60 Hz) cascades on
  // Apple Silicon TBDR (2x retail 30 Hz, zero shimmer) so dense outposts never triple shadow draws.
  const bool need_far_now = !shadow_atlas_valid_ || (sun_dot < 0.9999f) || !have_inv_world;
  if (need_far_now) {
    shadow_update_mid_ = true;
    shadow_update_far_ = true;
  } else if (scene_frozen_) {
    shadow_update_mid_ = false;
    shadow_update_far_ = false;
  } else {
    shadow_update_mid_ = ((world_frame_ & 1ull) == 1ull);
    shadow_update_far_ = ((world_frame_ & 1ull) == 0ull);
  }
#else
  // Refresh Near and Mid every frame on desktop (zero driving shadow lag flicker); refresh Far every 2 frames.
  if (!shadow_atlas_valid_ || !have_inv_world || (sun_dot < 0.9999f)) {
    shadow_update_mid_ = true, shadow_update_far_ = true;
  } else {
    shadow_update_mid_ = !scene_frozen_;
    shadow_update_far_ = !scene_frozen_ && ((world_frame_ & 1ull) == 0ull);
  }
#endif
  if (three_cascades) {
    if (shadow_update_mid_) {
      mul_mat4(m_mid, world_transform_, shadow_cached_mid_matrix_);
      shadow_cached_mid_bias_ = std::min(1.25f * texel_mid, 0.10f);
    } else {
      mul_mat4(shadow_cached_mid_matrix_, inv_world, m_mid);
    }
  }
  if (shadow_update_far_) {
    mul_mat4(m_far, world_transform_, shadow_cached_far_matrix_);
    // WLD-24: Tune receiver normal bias separately from gentler hardware slope bias
    // to prevent peter-panning at thin walls/fences while avoiding hillside acne.
    shadow_cached_far_bias_ = std::min(1.85f * texel_far, 0.75f * std::clamp(dist_scale, 1.0f, 2.5f));
  } else {
    mul_mat4(shadow_cached_far_matrix_, inv_world, m_far);
  }

  std::memcpy(frame_.shadow_matrix, m_near, sizeof m_near);
  std::memcpy(frame_.shadow_matrix_mid, m_mid, sizeof m_mid);
  std::memcpy(frame_.shadow_matrix_far, m_far, sizeof m_far);
  // Preserve full RGB TrackSettings ShadowColor in shadow_bias[3] (tagged with safe normal-float
  // exponent 0x3Fu so it never NaNs/denorms) and keep shadow[2] as shadow intensity [0.12..1.0].
  // Shaders keep sun_shadow()/drive_shadow() strictly in [0, 1] so tunnels/buildings leak 0 direct sun,
  // modulating only shadowed ambient/hemisphere light with RGB shadow_color.
  const float shadow_rgb[3] = {
      tod_active_ ? std::clamp(tod_state_.shadow_color[0], 0.0f, 1.0f) : std::clamp(s.strength, 0.0f, 1.0f),
      tod_active_ ? std::clamp(tod_state_.shadow_color[1], 0.0f, 1.0f) : std::clamp(s.strength, 0.0f, 1.0f),
      tod_active_ ? std::clamp(tod_state_.shadow_color[2], 0.0f, 1.0f) : std::clamp(s.strength, 0.0f, 1.0f),
  };
  const uint32_t sr = uint32_t(std::lround(shadow_rgb[0] * 255.0f)) & 0xFFu;
  const uint32_t sg = uint32_t(std::lround(shadow_rgb[1] * 255.0f)) & 0xFFu;
  const uint32_t sb = uint32_t(std::lround(shadow_rgb[2] * 255.0f)) & 0xFFu;
  const uint32_t packed_shadow_rgb = (0x3Fu << 24u) | (sb << 16u) | (sg << 8u) | sr;
  float shadow_rgb_bits = 0.0f;
  std::memcpy(&shadow_rgb_bits, &packed_shadow_rgb, sizeof(shadow_rgb_bits));
  const float shadow_intensity =
      tod_active_ ? std::clamp(tod_state_.shadow_intensity, 0.0f, 1.0f) : 1.0f;
  frame_.shadow[0] = 1.0f;
  frame_.shadow[1] = 1.0f / float(r_.shadow_size_);
  frame_.shadow[2] = shadow_intensity;
  frame_.shadow[3] = float(s.taps);
  frame_.shadow_bias[0] = std::min(1.00f * texel_near, 0.028f);
  frame_.shadow_bias[1] = frame_.shadow_bias[2] = 0.0f;
  frame_.shadow_bias[3] = shadow_rgb_bits;
  frame_.shadow_mid_bias[0] = three_cascades ? shadow_cached_mid_bias_ : std::min(1.25f * texel_mid, 0.10f);
  frame_.shadow_mid_bias[1] = three_cascades ? 1.0f : 0.0f;
  frame_.shadow_mid_bias[2] = (pcss_q == modern::ShadowPcss::kUltra) ? 2.0f
                            : (pcss_q == modern::ShadowPcss::kHigh)  ? 1.0f
                                                                     : 0.0f;
  frame_.shadow_mid_bias[3] = float(r_.shadow_cascades_);
  frame_.shadow_far_bias[0] = shadow_cached_far_bias_;
  frame_.shadow_far_bias[1] = shadow_set_far_ ? 1.0f : 0.0f;

  auto fill_shadow_frame = [&](ShowroomFrame& dst, const float m[16]) {
    dst = frame_;
    // Preserve wind direction (env_basis_y/z.w); shadow vertex pass omits wind flutter.
    std::memcpy(dst.view_projection, m, 16 * sizeof(float));
    std::memcpy(dst.transparent_view_projection, m, 16 * sizeof(float));
    // Preserve camera eye and apply a crisp midpoint prop LOD split so LOD00 (kFlagLodNear) and
    // LOD02 (kFlagLodFar) are NEVER drawn simultaneously into the shadow map (no double overdraw / acne).
    if (frame_.world_fade[1] > 0.0f) {
      dst.world_fade[0] = frame_.world_fade[0] + 0.5f * frame_.world_fade[1];
      dst.world_fade[1] = 0.01f;
    }
  };
  fill_shadow_frame(shadow_frame_, m_near);
  if (three_cascades) fill_shadow_frame(shadow_frame_mid_, m_mid);
  fill_shadow_frame(shadow_frame_far_, m_far);
}

void Showroom::record_shadow(VkCommandBuffer cmd) {
  const uint32_t size = r_.shadow_size_;
  const uint32_t cascades = std::max(1u, r_.shadow_cascades_);
  const bool force_all = !shadow_atlas_valid_ || (shadow_atlas_world_gen_ != world_generation_);
  const bool do_mid = (cascades >= 3u && shadow_set_mid_ && r_.shadow_cascade_views_[1] &&
                       (force_all || shadow_update_mid_));
  const uint32_t far_layer = (cascades >= 3u) ? 2u : 1u;
  const bool do_far = (cascades >= 2u && shadow_set_far_ && r_.shadow_cascade_views_[far_layer] &&
                       (force_all || shadow_update_far_));

  auto transition_layer = [&](uint32_t layer, VkImageLayout old_l, VkImageLayout new_l,
                              VkPipelineStageFlags2 src_s, VkAccessFlags2 src_a,
                              VkPipelineStageFlags2 dst_s, VkAccessFlags2 dst_a) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = src_s;
    b.srcAccessMask = src_a;
    b.dstStageMask = dst_s;
    b.dstAccessMask = dst_a;
    b.oldLayout = old_l;
    b.newLayout = new_l;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = r_.shadow_map_.image;
    b.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, layer, 1};
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
  };

  auto begin_shadow_layer = [&](uint32_t layer) {
    transition_layer(layer, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                         VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                     VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                     VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = r_.shadow_cascade_views_[layer];
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth.clearValue.depthStencil = {1.0f, 0};
    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea = {{0, 0}, {size, size}};
    rendering.layerCount = 1;
    rendering.pDepthAttachment = &depth;
    vkCmdBeginRendering(cmd, &rendering);
  };

  auto end_shadow_layer = [&](uint32_t layer) {
    vkCmdEndRendering(cmd);
    transition_layer(layer, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                     VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                     VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  };

  shadow_drawn_ = shadow_cars_ = 0;
  const auto eye = eye_in_scenery(world_transform_);
  const bool ultra_pcss = r_.graphics_settings().shadow_pcss == modern::ShadowPcss::kUltra;
  const float dist_scale = carview::modern::shadow_distance_scale(r_.graphics_settings().shadow_distance);
  const bool extended_shadows = dist_scale > 1.01f;
  const float lod_mid = (world_fade_[1] > 0.0f) ? (world_fade_[0] + 0.5f * world_fade_[1]) : 0.0f;

  // Build / refresh sun-facing alpha-tested shadow quads for GPU-instanced trees (`world_trees_`)
  // within Near/Mid shadow reach so Colorado forests cast dappled tree shadows onto roads & cars.
  ShadowTreeCache* tree_cache = nullptr;
  VkDeviceSize tree_vb_offset = 0;
#ifdef __ANDROID__
  // Skip expensive alpha-cutout shadow passes only on Android low preset (low_memory_mode_)
  // or ultra-low (< 1024) shadow maps; keep crisp foliage/fence cutout shadows on Retail High.
  const bool allow_shadow_cutouts = !low_memory_mode_ && (r_.shadow_size_ >= 1024u);
#else
  const bool allow_shadow_cutouts = true;
#endif
  if (allow_shadow_cutouts && !world_trees_.empty() && shadow_cutout_) {
    const float* from = shadow_direction_set_ ? shadow_direction_ : world_sun_;
    float sun_sc[3] = {
        world_transform_[0] * from[0] + world_transform_[1] * from[1] + world_transform_[2] * from[2],
        world_transform_[4] * from[0] + world_transform_[5] * from[1] + world_transform_[6] * from[2],
        world_transform_[8] * from[0] + world_transform_[9] * from[1] + world_transform_[10] * from[2],
    };
    const float sl = std::sqrt(sun_sc[0] * sun_sc[0] + sun_sc[1] * sun_sc[1] + sun_sc[2] * sun_sc[2]);
    if (sl > 1e-5f) sun_sc[0] /= sl, sun_sc[1] /= sl, sun_sc[2] /= sl;
    else sun_sc[0] = 0.0f, sun_sc[1] = 1.0f, sun_sc[2] = 0.0f;

    std::lock_guard<std::mutex> lock(g_shadow_tree_mutex);
    auto& ptr = g_shadow_tree_caches[this];
    if (!ptr) {
      auto c = std::make_unique<ShadowTreeCache>();
      const VkDeviceSize region = VkDeviceSize(kMaxShadowTreeVerts) * sizeof(WorldVertex);
      if (r_.create_buffer(region * Renderer::kFramesInFlight, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, c->vb)) {
        if (vmaMapMemory(r_.allocator_, c->vb.allocation, &c->mapped) != VK_SUCCESS) {
          c->mapped = nullptr;
          r_.destroy_buffer(c->vb);
        }
      }
      if (c->mapped) {
        ptr = std::move(c);
        Renderer* rptr = &r_;
        const Showroom* key = this;
        retired_.push_back({std::numeric_limits<uint64_t>::max(), [rptr, key]() {
                              std::unique_ptr<ShadowTreeCache> doomed;
                              {
                                std::lock_guard<std::mutex> lk(g_shadow_tree_mutex);
                                auto jt = g_shadow_tree_caches.find(key);
                                if (jt != g_shadow_tree_caches.end()) {
                                  doomed = std::move(jt->second);
                                  g_shadow_tree_caches.erase(jt);
                                }
                              }
                              if (doomed && doomed->vb.allocation) {
                                if (doomed->mapped) vmaUnmapMemory(rptr->allocator_, doomed->vb.allocation);
                                rptr->destroy_buffer(doomed->vb);
                              }
                            }});
      }
    }
    if (ptr && ptr->mapped) {
      tree_cache = ptr.get();
      const float moved2 = (eye[0] - tree_cache->eye_sc[0]) * (eye[0] - tree_cache->eye_sc[0]) +
                           (eye[1] - tree_cache->eye_sc[1]) * (eye[1] - tree_cache->eye_sc[1]) +
                           (eye[2] - tree_cache->eye_sc[2]) * (eye[2] - tree_cache->eye_sc[2]);
      const float sun_dot = sun_sc[0] * tree_cache->sun_sc[0] + sun_sc[1] * tree_cache->sun_sc[1] +
                            sun_sc[2] * tree_cache->sun_sc[2];
#ifdef __ANDROID__
      // On Android default shadow distance, tree shadow cards only cast into the 24 m Near
      // cascade (+10 m ahead bias -> 34 m max reach): bound radius to 36 m and 128 nearest trees.
      const float max_tree_r =
          extended_shadows ? std::clamp(200.0f * dist_scale, 150.0f, 820.0f)
                           : (low_memory_mode_ ? 34.0f : 36.0f);
#else
      const float max_tree_r =
          low_memory_mode_ ? std::clamp(85.0f * dist_scale, 70.0f, 180.0f)
                           : std::clamp(200.0f * dist_scale, 150.0f, 820.0f);
#endif
      // WLD-23: Lower recenter threshold from 25 m to 10 m, prioritize trees inside the
      // camera frustum + sun corridor, and smoothly fade tree card extents at the cache rim.
      if (tree_cache->world_gen != world_generation_ || moved2 > 100.0f || sun_dot < 0.99996f ||
          std::fabs(tree_cache->max_tree_r - max_tree_r) > 1.0f || tree_cache->ver == 0) {
        tree_cache->world_gen = world_generation_;
        tree_cache->max_tree_r = max_tree_r;
        for (int k = 0; k < 3; ++k) tree_cache->eye_sc[k] = eye[size_t(k)], tree_cache->sun_sc[k] = sun_sc[k];
        const float max_tree_r2 = max_tree_r * max_tree_r;
        const float rim_start = max_tree_r * 0.78f;
        const float rim_span = std::max(max_tree_r - rim_start, 1.0f);
#ifdef __ANDROID__
        const size_t cap_trees = extended_shadows ? 512u : 128u;
#elif defined(__APPLE__)
        const size_t cap_trees =
            low_memory_mode_
                ? 256u
                : std::clamp(size_t(std::lround(512.0 * double(std::max(dist_scale, 1.0f)))), size_t(512u),
                             size_t(kMaxShadowTrees));
#else
        const size_t cap_trees = low_memory_mode_ ? 256u : kMaxShadowTrees;
#endif
        // Transform camera forward & side frustum planes into scenery space to prioritize
        // road-visible trees and upwind sun-corridor casters over behind-camera trees.
        float cam_clip[16];
        for (int c = 0; c < 4; ++c) {
          for (int r = 0; r < 4; ++r) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) s += frame_.view_projection[k * 4 + r] * world_transform_[c * 4 + k];
            cam_clip[c * 4 + r] = s;
          }
        }
        float cam_planes[4][4];
        float cam_pad[4];
        for (int c = 0; c < 4; ++c) {
          const float x = cam_clip[c * 4 + 0], y = cam_clip[c * 4 + 1], wv = cam_clip[c * 4 + 3];
          cam_planes[0][c] = wv + x;
          cam_planes[1][c] = wv - x;
          cam_planes[2][c] = wv + y;
          cam_planes[3][c] = wv - y;
        }
        for (int p = 0; p < 4; ++p) {
          cam_pad[p] = std::sqrt(cam_planes[p][0] * cam_planes[p][0] + cam_planes[p][1] * cam_planes[p][1] +
                                 cam_planes[p][2] * cam_planes[p][2]) * 18.0f;
        }
        float fwd_sc[3] = {
            world_transform_[0] * frame_.view_projection[3] + world_transform_[1] * frame_.view_projection[7] +
                world_transform_[2] * frame_.view_projection[11],
            world_transform_[4] * frame_.view_projection[3] + world_transform_[5] * frame_.view_projection[7] +
                world_transform_[6] * frame_.view_projection[11],
            world_transform_[8] * frame_.view_projection[3] + world_transform_[9] * frame_.view_projection[7] +
                world_transform_[10] * frame_.view_projection[11],
        };
        const float fwd_len = std::sqrt(fwd_sc[0] * fwd_sc[0] + fwd_sc[1] * fwd_sc[1] + fwd_sc[2] * fwd_sc[2]);
        if (fwd_len > 1e-5f) fwd_sc[0] /= fwd_len, fwd_sc[1] /= fwd_len, fwd_sc[2] /= fwd_len;
        else fwd_sc[0] = 0.0f, fwd_sc[1] = 0.0f, fwd_sc[2] = 1.0f;

        auto in_cam_frustum = [&](float px, float py, float pz) -> bool {
          for (int p = 0; p < 4; ++p) {
            if (cam_planes[p][0] * px + cam_planes[p][1] * py + cam_planes[p][2] * pz + cam_planes[p][3] + cam_pad[p] <
                0.0f) {
              return false;
            }
          }
          return true;
        };

        struct Cand {
          float score;
          float dist;
          uint32_t tex;
          size_t idx;
        };
        std::vector<Cand> cands;
        cands.reserve(512);
        const float sun_inv_y = 1.0f / std::max(std::fabs(sun_sc[1]), 0.18f);
        for (size_t i = 0; i < world_trees_.size(); ++i) {
          const auto& t = world_trees_[i];
          if (t.texture == kNoWorldTexture || t.half_width <= 0.01f || t.height <= 0.01f) continue;
          const float dx = t.base[0] - eye[0];
          const float dy = t.base[1] - eye[1];
          const float dz = t.base[2] - eye[2];
          const float d2 = dx * dx + dy * dy + dz * dz;
          if (d2 > max_tree_r2) continue;
          const float dist = std::sqrt(d2);
          const float crown_y = t.base[1] + t.height * 0.5f;
          // Project tree canopy shadow landing point along -sun onto ground height to catch
          // upwind sun-corridor trees just outside the frustum whose shadows cross the road.
          const float proj_s = std::min(t.height * sun_inv_y, 35.0f);
          const bool visible_or_corridor =
              in_cam_frustum(t.base[0], crown_y, t.base[2]) ||
              in_cam_frustum(t.base[0] - sun_sc[0] * proj_s, t.base[1], t.base[2] - sun_sc[2] * proj_s);
          const float fwd_dot = dx * fwd_sc[0] + dy * fwd_sc[1] + dz * fwd_sc[2];
          const float weight = visible_or_corridor ? 0.35f : (fwd_dot > -15.0f ? 0.70f : 1.75f);
          cands.push_back({d2 * weight, dist, t.texture, i});
        }
        if (cands.size() > cap_trees) {
          std::nth_element(cands.begin(), cands.begin() + ptrdiff_t(cap_trees), cands.end(),
                           [](const Cand& a, const Cand& b) { return a.score < b.score; });
          cands.resize(cap_trees);
        }
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.tex < b.tex; });
        tree_cache->cpu.clear();
        tree_cache->cpu.reserve(cands.size() * kVertsPerShadowTree);
        tree_cache->batches.clear();
        static constexpr int kQuad[6] = {0, 1, 2, 0, 2, 3};
        for (const auto& c : cands) {
          const auto& t = world_trees_[c.idx];
          // Smooth rim taper over [0.78 * max_tree_r, max_tree_r] so outer shadows dissolve
          // cleanly instead of popping in/out in discrete rings.
          const float rt = std::clamp((max_tree_r - c.dist) / rim_span, 0.0f, 1.0f);
          const float rim_scale = rt * rt * (3.0f - 2.0f * rt);
          const float hw = t.half_width * rim_scale;
          const float th = t.height * rim_scale;
          if (hw <= 0.02f || th <= 0.02f) continue;
          float u[3] = {t.up[0], t.up[1], t.up[2]};
          const float ul = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
          if (ul > 1e-4f) u[0] /= ul, u[1] /= ul, u[2] /= ul;
          else u[0] = 0.0f, u[1] = 1.0f, u[2] = 0.0f;
          // Build orthonormal horizontal basis (r, f) perpendicular to trunk axis u for cross-quad (X-card) geometry.
          float rx = u[1] * sun_sc[2] - u[2] * sun_sc[1];
          float ry = u[2] * sun_sc[0] - u[0] * sun_sc[2];
          float rz = u[0] * sun_sc[1] - u[1] * sun_sc[0];
          const float rl = std::sqrt(rx * rx + ry * ry + rz * rz);
          if (rl > 1e-4f) {
            rx /= rl, ry /= rl, rz /= rl;
          } else {
            // Near-zenith noon sun: pick stable horizontal reference perpendicular to u.
            const float ref_x = std::fabs(u[0]) < 0.9f ? 1.0f : 0.0f;
            const float ref_z = std::fabs(u[0]) < 0.9f ? 0.0f : 1.0f;
            rx = u[1] * ref_z;
            ry = u[2] * ref_x - u[0] * ref_z;
            rz = -u[1] * ref_x;
            const float fl = std::sqrt(rx * rx + ry * ry + rz * rz);
            if (fl > 1e-4f) rx /= fl, ry /= fl, rz /= fl;
            else rx = 1.0f, ry = 0.0f, rz = 0.0f;
          }
          float fx = u[1] * rz - u[2] * ry;
          float fy = u[2] * rx - u[0] * rz;
          float fz = u[0] * ry - u[1] * rx;
          const float flen = std::sqrt(fx * fx + fy * fy + fz * fz);
          if (flen > 1e-4f) fx /= flen, fy /= flen, fz /= flen;
          else fx = 0.0f, fy = 0.0f, fz = 1.0f;

          const uint32_t first_v = uint32_t(tree_cache->cpu.size());
          auto emit_card = [&](float ax, float ay, float az) {
            for (int qi = 0; qi < 6; ++qi) {
              const int corner = kQuad[qi];
              const float ox = (corner == 1 || corner == 2) ? hw : -hw;
              const float oy = (corner >= 2) ? th : 0.0f;
              WorldVertex v{};
              v.position[0] = t.base[0] + ax * ox + u[0] * oy;
              v.position[1] = t.base[1] + ay * ox + u[1] * oy;
              v.position[2] = t.base[2] + az * ox + u[2] * oy;
              v.uv0[0] = (corner == 1 || corner == 2) ? t.uv[2] : t.uv[0];
              v.uv0[1] = (corner >= 2) ? t.uv[1] : t.uv[3];
              tree_cache->cpu.push_back(v);
            }
          };
          // Card 1 & Card 2: orthogonal vertical X-cards for full volumetric azimuth silhouettes.
          emit_card(rx, ry, rz);
          emit_card(fx, fy, fz);
          // Card 3: horizontal leafy crown cap in the upper canopy so high-noon sun casts full dappled shadows.
          const float crown_y = th * 0.58f;
          const float crown_r = hw * 0.84f;
          const float crown_v_bot = t.uv[1] + (t.uv[3] - t.uv[1]) * 0.64f;
          for (int qi = 0; qi < 6; ++qi) {
            const int corner = kQuad[qi];
            const float ox = (corner == 1 || corner == 2) ? crown_r : -crown_r;
            const float oz = (corner >= 2) ? crown_r : -crown_r;
            WorldVertex v{};
            v.position[0] = t.base[0] + u[0] * crown_y + rx * ox + fx * oz;
            v.position[1] = t.base[1] + u[1] * crown_y + ry * ox + fy * oz;
            v.position[2] = t.base[2] + u[2] * crown_y + rz * ox + fz * oz;
            v.uv0[0] = (corner == 1 || corner == 2) ? t.uv[2] : t.uv[0];
            v.uv0[1] = (corner >= 2) ? t.uv[1] : crown_v_bot;
            tree_cache->cpu.push_back(v);
          }
          if (!tree_cache->batches.empty() && tree_cache->batches.back().texture == c.tex) {
            tree_cache->batches.back().vertex_count += kVertsPerShadowTree;
          } else {
            tree_cache->batches.push_back({c.tex, first_v, kVertsPerShadowTree});
          }
        }
        ++tree_cache->ver;
      }
      const uint32_t slot = r_.frame_slot();
      const VkDeviceSize region = VkDeviceSize(kMaxShadowTreeVerts) * sizeof(WorldVertex);
      tree_vb_offset = VkDeviceSize(slot) * region;
      if (tree_cache->slot_ver[slot] != tree_cache->ver && !tree_cache->cpu.empty()) {
        std::memcpy(static_cast<uint8_t*>(tree_cache->mapped) + tree_vb_offset, tree_cache->cpu.data(),
                    tree_cache->cpu.size() * sizeof(WorldVertex));
        tree_cache->slot_ver[slot] = tree_cache->ver;
      }
    }
  }

  auto draw_cascade = [&](VkDescriptorSet cascade_set, const ShowroomFrame& sf, bool is_far,
                          bool draw_cars, bool allow_middist) {
    const VkViewport viewport{0.0f, 0.0f, float(size), float(size), 0.0f, 1.0f};
    const VkRect2D scissor{{0, 0}, {size, size}};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    const float* vp = sf.view_projection;
    const float inv_cascade_r = std::sqrt(vp[0] * vp[0] + vp[4] * vp[4] + vp[8] * vp[8]);
    const float cascade_radius = inv_cascade_r > 1e-6f ? (1.0f / inv_cascade_r) : 0.0f;
    const bool allow_uberlod = is_far && cascade_radius > 420.0f;
    float clip[16];
    for (int c = 0; c < 4; ++c)
      for (int r = 0; r < 4; ++r) {
        float s = 0;
        for (int k = 0; k < 4; ++k) s += vp[k * 4 + r] * world_transform_[c * 4 + k];
        clip[c * 4 + r] = s;
      }
    float planes[6][4];
    for (int c = 0; c < 4; ++c) {
      const float x = clip[c * 4 + 0], y = clip[c * 4 + 1], z = clip[c * 4 + 2], w = clip[c * 4 + 3];
      planes[0][c] = w + x, planes[1][c] = w - x, planes[2][c] = w + y, planes[3][c] = w - y;
      planes[4][c] = z, planes[5][c] = w - z;
    }
    auto outside = [&](const WorldGeometry::Draw& d) {
      for (const auto& p : planes) {
        const float x = p[0] >= 0 ? d.box_max[0] : d.box_min[0];
        const float y = p[1] >= 0 ? d.box_max[1] : d.box_min[1];
        const float z = p[2] >= 0 ? d.box_max[2] : d.box_min[2];
        if (p[0] * x + p[1] * y + p[2] * z + p[3] < 0) return true;
      }
      return false;
    };
    world_bind_buffers(cmd, false);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 0, 1, &cascade_set, 0,
                            nullptr);
    VkPipeline bound = VK_NULL_HANDLE;
    VkDescriptorSet bound_set = VK_NULL_HANDLE;
    thread_local std::vector<uint32_t> touched_textures, cutout_indices, shadow_cands;
    touched_textures.clear(), cutout_indices.clear();
    world_draw_grid::query_shadow_cascade(this, world_generation_, world_draws_, clip, allow_middist, allow_uberlod,
                                          shadow_cands);
    const bool touch_lru = (world_frame_ & 7ull) == 0ull;
    // Pass 1: all depth-only opaque shadow casters (no FS, 2x Z-only rate on Adreno, zero pipeline switches).
    for (uint32_t di : shadow_cands) {
      const auto& d = world_draws_[di];
      if (!allow_uberlod && d.push.params[2] > 1.5f) continue;  // allow UberLOD mountains in extended Far cascade (>420 m)
#ifdef __ANDROID__
      // On Android low shadows, skip distant MIDDIST terrain (>300 m) in all shadow cascades.
      if ((!allow_middist || !allow_shadow_cutouts) && d.push.params[2] > 0.5f) continue;
#else
      if (!allow_middist && d.push.params[2] > 0.5f) continue;  // skip MIDDIST (>300 m) only in Near cascade
#endif
      const uint32_t fl = d.flags_u32;
      if (outside(d) || near_lod_beyond(d, eye)) continue;
      // Skip LOD02 / LOD-one props wholly beyond edge_end (invisible in main pass).
      if ((fl & (256u | 512u)) != 0u && world_fade_[1] > 0.0f && world_fade_[3] > 0.0f) {
        const float edge_end = world_fade_[3] + d.prop_reach + 1.0f;
        float min_d2 = 0.0f;
        for (int k = 0; k < 3; ++k) {
          const float q = std::max({d.box_min[k] - eye[size_t(k)], 0.0f, eye[size_t(k)] - d.box_max[k]});
          min_d2 += q * q;
        }
        if (min_d2 > edge_end * edge_end) continue;
      }
      // Skip LOD02 cells wholly inside the LOD00 midpoint radius (complements near_lod_beyond).
      const float draw_reach = d.prop_reach + 1.0f;
      if ((fl & 256u) != 0u && lod_mid > draw_reach) {
        const float max_r = lod_mid - draw_reach;
        float max_d2 = 0.0f;
        for (int k = 0; k < 3; ++k) {
          const float q = std::max(std::fabs(d.box_min[k] - eye[size_t(k)]), std::fabs(d.box_max[k] - eye[size_t(k)]));
          max_d2 += q * q;
        }
        if (max_d2 < max_r * max_r) continue;
      }
      if (d.blend == 1) {
        if (!allow_shadow_cutouts) continue;
        if (is_far && !ultra_pcss && !extended_shadows) continue;
        if (!is_far && !ultra_pcss) {
          if ((fl & 262144u) != 0u && (fl & 131072u) == 0u) continue;
          const float h_m = d.box_max[1] - d.box_min[1];
          const float w_m = std::max(d.box_max[0] - d.box_min[0], d.box_max[2] - d.box_min[2]);
          if (h_m < 1.2f && w_m < 1.6f) continue;
        }
        if (is_far && !ultra_pcss) {
          const float h_m = d.box_max[1] - d.box_min[1];
          const float w_m = std::max(d.box_max[0] - d.box_min[0], d.box_max[2] - d.box_min[2]);
          if (h_m < 1.8f && w_m < 2.2f) continue;
        }
        cutout_indices.push_back(di);
        continue;
      }
      if (!allow_shadow_cutouts && is_far) {
        if ((fl & (128u | 256u | 512u)) != 0u) continue;
        const float h_m = d.box_max[1] - d.box_min[1];
        const float w_m = std::max(d.box_max[0] - d.box_min[0], d.box_max[2] - d.box_min[2]);
        if (h_m < 5.5f && w_m < 14.0f) continue;
      }
      if (!is_far && (fl & (128u | 256u | 512u)) != 0u) {
        const float h_m = d.box_max[1] - d.box_min[1];
        const float w_m = std::max(d.box_max[0] - d.box_min[0], d.box_max[2] - d.box_min[2]);
        if (!allow_shadow_cutouts ? (h_m < 1.8f && w_m < 2.2f) : (h_m < 0.75f && w_m < 1.0f)) continue;
      }
      if (is_far && !ultra_pcss && (fl & (128u | 256u | 512u)) != 0u) {
#ifdef __ANDROID__
        if ((fl & 128u) != 0u) continue;
        const float h_m = d.box_max[1] - d.box_min[1];
        const float w_m = std::max(d.box_max[0] - d.box_min[0], d.box_max[2] - d.box_min[2]);
        if (h_m < 6.0f && w_m < 8.0f) continue;
#else
        const float h_m = d.box_max[1] - d.box_min[1];
        const float w_m = std::max(d.box_max[0] - d.box_min[0], d.box_max[2] - d.box_min[2]);
        if (h_m < 3.0f && w_m < 3.5f) continue;
#endif
      }
      ++shadow_drawn_;
      if (shadow_world_ != bound) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bound = shadow_world_);
      ShowroomPush push = d.push;
      world_draw_model(d, world_transform_, push.model);
      std::memcpy(push.uv0, world_sun_, sizeof push.uv0);
      std::memcpy(push.uv1, world_up_, sizeof push.uv1);
      push.params[2] = 0;
      vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                         sizeof(ShowroomPush), &push);
      vkCmdDrawIndexed(cmd, d.index_count, 1, d.first_index, d.vertex_offset, 0);
    }
    // Pass 2: alpha-tested shadow cutouts (grouped together after opaque to preserve LRZ and minimize binds).
    if (!cutout_indices.empty() && shadow_cutout_) {
      if (shadow_cutout_ != bound) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bound = shadow_cutout_);
      for (uint32_t di : cutout_indices) {
        const auto& d = world_draws_[di];
        ++shadow_drawn_;
        ShowroomPush push = d.push;
        VkDescriptorSet set = VK_NULL_HANDLE;
        if (d.cached_set_gen == world_sets_gen_ && d.cached_set != VK_NULL_HANDLE) {
          set = d.cached_set;
        } else if (d.texture != kNoWorldTexture) {
          set = world_set(d.texture);
        }
        if (set) {
          if (touch_lru && d.texture != kNoWorldTexture) touched_textures.push_back(d.texture);
        } else {
          set = world_white_set_;
          push.params[1] = 0;
        }
        if (set != bound_set)
          vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 1, 1,
                                  &(bound_set = set), 0, nullptr);
        world_draw_model(d, world_transform_, push.model);
        std::memcpy(push.uv0, world_sun_, sizeof push.uv0);
        std::memcpy(push.uv1, world_up_, sizeof push.uv1);
        push.params[2] = 0;
        vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(ShowroomPush), &push);
        vkCmdDrawIndexed(cmd, d.index_count, 1, d.first_index, d.vertex_offset, 0);
      }
    }
    if (!touched_textures.empty()) {
      std::lock_guard<std::mutex> lock(world_textures_mutex_);
      for (uint32_t rec : touched_textures) world_lru_.touch(rec, world_frame_);
    }
    // Dynamic shadow casters: instanced trees, debris/animated props, crowds, and showcase actors.
    {
      ShowroomPush dpc{};
      std::memcpy(dpc.model, world_transform_, sizeof dpc.model);
      std::memcpy(dpc.uv0, world_sun_, sizeof dpc.uv0);
      std::memcpy(dpc.uv1, world_up_, sizeof dpc.uv1);
      dpc.tint[0] = dpc.tint[1] = dpc.tint[2] = dpc.tint[3] = 1.0f;
      dpc.params[0] = 0.0f;
      dpc.params[1] = 0.0f;
      dpc.params[2] = 0.0f;
      dpc.params[3] = 1.0f;
#if defined(__ANDROID__)
      // Keep Near/Mid tree shadows on mobile; allow Far-cascade trees when extended shadows are enabled.
      if (tree_cache && !tree_cache->batches.empty() && shadow_cutout_ && (!is_far || extended_shadows)) {
#elif defined(__APPLE__)
      // Include instanced tree shadow cards in the Far cascade on macOS unless low-memory (or if extended).
      if (tree_cache && !tree_cache->batches.empty() && shadow_cutout_ &&
          (!is_far || !low_memory_mode_ || extended_shadows)) {
#else
      if (tree_cache && !tree_cache->batches.empty() && shadow_cutout_ && (!is_far || !low_memory_mode_)) {
#endif
        if (shadow_cutout_ != bound) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bound = shadow_cutout_);
        vkCmdBindVertexBuffers(cmd, 0, 1, &tree_cache->vb.buffer, &tree_vb_offset);
        for (const auto& tb : tree_cache->batches) {
          if (tb.vertex_count == 0) continue;
          VkDescriptorSet tset = world_set(tb.texture);
          if (!tset) continue;
          if (tset != bound_set)
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 1, 1,
                                    &(bound_set = tset), 0, nullptr);
          dpc.params[0] = 1.0f;
          dpc.params[1] = 1.0f;  // kFlagTextured for alpha-test in shadow.frag
          vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                             sizeof dpc, &dpc);
          vkCmdDraw(cmd, tb.vertex_count, 1, tb.first_vertex, 0);
          ++shadow_drawn_;
        }
      }
      if (vfx_ready_ && !is_far && debris_count_ > 0 && debris_buf_.ready()) {
        const VkDeviceSize at = dyn_sync(debris_buf_, VkDeviceSize(debris_count_) * sizeof(WorldVertex));
        vkCmdBindVertexBuffers(cmd, 0, 1, &debris_buf_.buf.buffer, &at);
        for (const auto& db : debris_batches_) {
          if (db.vertex_count == 0) continue;
          if (db.cutout && is_far && !ultra_pcss) continue;
          const VkPipeline pipe = (db.cutout && shadow_cutout_) ? shadow_cutout_ : shadow_world_;
          if (pipe != bound) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bound = pipe);
          dpc.params[0] = db.cutout ? 1.0f : 0.0f;
          dpc.params[1] = 0.0f;
          if (db.cutout && shadow_cutout_) {
            VkDescriptorSet tset =
                (db.texture_record != kNoWorldTexture) ? world_set(db.texture_record) : VK_NULL_HANDLE;
            if (tset) {
              dpc.params[1] = 1.0f;
            } else {
              tset = world_white_set_;
            }
            if (tset && tset != bound_set)
              vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 1, 1,
                                      &(bound_set = tset), 0, nullptr);
          }
          vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                             sizeof dpc, &dpc);
          vkCmdDraw(cmd, db.vertex_count, 1, db.first_vertex, 0);
          ++shadow_drawn_;
        }
      }
      if (vfx_ready_ && !is_far && !allow_middist && allow_shadow_cutouts && spectator_solid_count_ > 0 &&
          spectator_count_ > 0 && spectator_buf_.ready()) {
        if (shadow_world_ != bound) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bound = shadow_world_);
        dpc.params[0] = dpc.params[1] = 0.0f;
        vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof dpc, &dpc);
        const VkDeviceSize at =
            dyn_sync(spectator_buf_, VkDeviceSize(spectator_count_ + spectator_shadow_count_) * sizeof(WorldVertex));
        vkCmdBindVertexBuffers(cmd, 0, 1, &spectator_buf_.buf.buffer, &at);
        vkCmdDraw(cmd, std::min(spectator_solid_count_, spectator_count_), 1, 0, 0);
        ++shadow_drawn_;
      }
      if (vfx_ready_ && showcase_count_ > 0 && showcase_buf_.ready()) {
        if (shadow_world_ != bound) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bound = shadow_world_);
        dpc.params[0] = 0.0f;
        dpc.params[1] = 0.0f;
        vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof dpc, &dpc);
        const VkDeviceSize at = dyn_sync(showcase_buf_, VkDeviceSize(showcase_count_) * sizeof(WorldVertex));
        vkCmdBindVertexBuffers(cmd, 0, 1, &showcase_buf_.buf.buffer, &at);
        vkCmdDraw(cmd, showcase_count_, 1, 0, 0);
        ++shadow_drawn_;
      }
    }
    // Player & traffic cars cast crisp shadows in Near (~34m) and Mid (~90m) cascades;
    // player car is always dead-center inside Near, so skip redundant player LOD0 draw in Far.
    if (draw_cars) {
      if (draw_car_ && !is_far) record_shadow_car(cmd, nullptr, cascade_set);
      if (!instances_.empty() && car_inst_buf_.ready() && shadow_car_) {
        // Extract ortho clip planes directly from this cascade's car-space view_projection
        // so cars outside the Near (~25 m) or Mid (~70 m) ortho box are never rasterized into it.
        float cplanes[4][4];
        for (int c = 0; c < 4; ++c) {
          const float x = vp[c * 4 + 0];
          const float y = vp[c * 4 + 1];
          const float wv = vp[c * 4 + 3];
          cplanes[0][c] = wv + x;
          cplanes[1][c] = wv - x;
          cplanes[2][c] = wv + y;
          cplanes[3][c] = wv - y;
        }
        float crad[4];
        for (int p = 0; p < 4; ++p) {
          crad[p] = std::sqrt(cplanes[p][0] * cplanes[p][0] + cplanes[p][1] * cplanes[p][1] +
                              cplanes[p][2] * cplanes[p][2]) * 4.0f;
        }
        auto in_cascade_box = [&](const float m[16]) -> bool {
          const float px = m[12], py = m[13] + 0.7f, pz = m[14];
          for (int p = 0; p < 4; ++p) {
            if (cplanes[p][0] * px + cplanes[p][1] * py + cplanes[p][2] * pz + cplanes[p][3] + crad[p] < 0.0f) {
              return false;
            }
          }
          return true;
        };
        thread_local std::vector<Showroom*> groups;
        groups.clear();
        for (const auto& in : instances_) {
          if (in.car && std::find(groups.begin(), groups.end(), in.car) == groups.end()) groups.push_back(in.car);
        }
        const uint32_t slot_base = r_.frame_slot() * kMaxCarInstances;
        uint32_t offset = 0;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow_car_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 0, 1, &cascade_set, 0, nullptr);
        for (Showroom* g : groups) {
          uint32_t solid_count = 0, fade_count = 0;
          float min_d2 = 1e18f;
          bool any_in_box = false;
          for (const auto& in : instances_) {
            if (in.car != g) continue;
            if (in_cascade_box(in.model)) {
              any_in_box = true;
              const float dx = in.model[12] - frame_.eye[0];
              const float dy = in.model[13] - frame_.eye[1];
              const float dz = in.model[14] - frame_.eye[2];
              const float d2 = dx * dx + dy * dy + dz * dz;
              if (d2 < min_d2) min_d2 = d2;
            }
            if (in.fade_alpha >= 0.99f && offset + solid_count < kMaxCarInstances) ++solid_count;
          }
          for (const auto& in : instances_)
            if (in.car == g && in.fade_alpha < 0.99f && offset + solid_count + fade_count < kMaxCarInstances)
              ++fade_count;
#ifdef __ANDROID__
          const float near_car_d = (!allow_shadow_cutouts || r_.shadow_size_ <= 1024u) ? 26.0f : (low_memory_mode_ ? 28.0f : 32.0f);
          const float max_shadow_car_d = is_far ? (low_memory_mode_ ? 50.0f : 75.0f) : near_car_d;
#elif defined(__APPLE__)
          const float max_shadow_car_d = is_far ? 120.0f : 65.0f;
#else
          const float max_shadow_car_d = is_far ? 340.0f : 120.0f;
#endif
          const bool skip_far_shadow = !any_in_box || min_d2 > max_shadow_car_d * max_shadow_car_d;
          const auto& shadow_draws = !g->far_draws_.empty() ? g->far_draws_ : g->draws_;
          if (!skip_far_shadow && solid_count > 0 && !shadow_draws.empty()) {
            const VkDeviceSize zero = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &g->vertex_buffer_.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, g->index_buffer_.buffer, 0, VK_INDEX_TYPE_UINT32);
            if (g->shadow_body_count_ > 0) {
              ShowroomPush bpush{};
              std::memcpy(bpush.model, g->shadow_body_model_, sizeof(bpush.model));
              bpush.params[1] = float(8192u);  // kFlagInstanced
              vkCmdPushConstants(cmd, pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                                 sizeof(ShowroomPush), &bpush);
              vkCmdDrawIndexed(cmd, g->shadow_body_count_, solid_count, g->shadow_body_first_, 0, slot_base + offset);
#if defined(__ANDROID__) || defined(__APPLE__)
              const bool draw_inst_wheel_sh = (min_d2 < 20.0f * 20.0f);
#else
              const bool draw_inst_wheel_sh = true;
#endif
              if (draw_inst_wheel_sh) {
                for (const auto& ws : g->shadow_wheel_slices_) {
                  if (ws.draw_idx >= shadow_draws.size()) continue;
                  const auto& d = shadow_draws[ws.draw_idx];
                  if (d.detached) continue;
                  ShowroomPush push = d.push;
                  push.params[1] = float(uint32_t(push.params[1]) | 8192u);
                  vkCmdPushConstants(cmd, pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                                     sizeof(ShowroomPush), &push);
                  vkCmdDrawIndexed(cmd, ws.index_count, solid_count, ws.first_index, ws.vertex_offset,
                                   slot_base + offset);
                }
              }
            } else {
              for (const auto& d : shadow_draws) {
                if (d.glass || d.detached || d.is_blur_rim || d.cockpit_role >= 0) continue;
                const uint32_t kl = uint32_t(d.push.params[0] + 0.5f);
#if defined(__ANDROID__) || defined(__APPLE__)
                if (kl == 4u || kl == 5u || kl == 8u) continue;  // kInterior, kGauge, kCaliper
#else
                if (kl == 5u || kl == 8u) continue;  // keep kInterior casting shadows on desktop
#endif
                ShowroomPush push = d.push;
                push.params[1] = float(uint32_t(push.params[1]) | 8192u);
                vkCmdPushConstants(cmd, pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                                   sizeof(ShowroomPush), &push);
                vkCmdDrawIndexed(cmd, d.index_count, solid_count, d.first_index, d.vertex_offset, slot_base + offset);
              }
            }
            shadow_cars_ += solid_count;
          }
          offset += solid_count + fade_count;
        }
      }
    }
  };

  if (r_.shadow_cascade_views_[0]) {
    begin_shadow_layer(0u);
    draw_cascade(shadow_set_, shadow_frame_, false, true, false);
    end_shadow_layer(0u);
  }
  if (do_mid) {
    begin_shadow_layer(1u);
    draw_cascade(shadow_set_mid_, shadow_frame_mid_, false, true, true);
    end_shadow_layer(1u);
  }
  if (do_far) {
    begin_shadow_layer(far_layer);
#if defined(__ANDROID__) || defined(__APPLE__)
    draw_cascade(shadow_set_far_, shadow_frame_far_, true, false, true);
#else
    draw_cascade(shadow_set_far_, shadow_frame_far_, true, !low_memory_mode_, true);
#endif
    end_shadow_layer(far_layer);
  }
  shadow_atlas_valid_ = true;
  shadow_atlas_world_gen_ = world_generation_;
}

void Showroom::record_shadow_car(VkCommandBuffer cmd, const float* m, VkDescriptorSet cascade_set) {
  VkDescriptorSet set = cascade_set ? cascade_set : shadow_set_;
  if (draws_.empty() || !shadow_car_ || !set) return;
  VkDeviceSize zero = 0;
  vkCmdBindVertexBuffers(cmd, 0, 1, &vertex_buffer_.buffer, &zero);
  vkCmdBindIndexBuffer(cmd, index_buffer_.buffer, 0, VK_INDEX_TYPE_UINT32);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow_car_);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 0, 1, &set, 0, nullptr);
#ifdef __ANDROID__
  const auto& shadow_src = (!far_draws_.empty() && !hub_room_active_) ? far_draws_ : draws_;
  if (shadow_body_count_ > 0 && !hub_room_active_) {
    ShowroomPush bpush{};
    if (m) multiply(m, shadow_body_model_, bpush.model);
    else std::memcpy(bpush.model, shadow_body_model_, sizeof(bpush.model));
    vkCmdPushConstants(cmd, pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof(ShowroomPush), &bpush);
    vkCmdDrawIndexed(cmd, shadow_body_count_, 1, shadow_body_first_, 0, 0);
    for (const auto& ws : shadow_wheel_slices_) {
      if (ws.draw_idx >= shadow_src.size()) continue;
      const auto& d = shadow_src[ws.draw_idx];
      if (d.detached) continue;
      ShowroomPush push = d.push;
      if (m) multiply(m, d.push.model, push.model);
      vkCmdPushConstants(cmd, pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                         sizeof(ShowroomPush), &push);
      vkCmdDrawIndexed(cmd, ws.index_count, 1, ws.first_index, ws.vertex_offset, 0);
    }
    return;
  }
#else
  const auto& shadow_src = draws_;
#endif
  for (const auto& d : shadow_src) {
    if (d.glass || d.detached || d.is_blur_rim || (!cockpit_camera_active_ && d.cockpit_role >= 0))
      continue;  // skip glass, detached, blur_rim, non-cockpit cabin parts
    if (have_drive_lod1_ && !cockpit_camera_active_ && !hub_room_active_ && (d.lod_group == 1u || d.lod_group == 3u)) continue;   // cast car shadows from compact LOD1 + wheels
    const uint32_t kl = uint32_t(d.push.params[0] + 0.5f);
#ifdef __ANDROID__
    if (kl == 4u || kl == 5u || kl == 8u) continue;  // kInterior, kGauge, kCaliper
#else
    if (kl == 5u || kl == 8u) continue;  // keep kInterior casting shadows so cabins/convertibles don't leak sun
#endif
    ShowroomPush push = d.push;
    if (m) multiply(m, d.push.model, push.model);
    vkCmdPushConstants(cmd, pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof(ShowroomPush), &push);
    vkCmdDrawIndexed(cmd, d.index_count, 1, d.first_index, d.vertex_offset, 0);
  }
}


bool Showroom::render_mask(uint32_t width, uint32_t height, std::vector<uint8_t>& mask,
                           std::string& error, bool fraction) {
  // Drawn at the colour pass's MSAA and resolved; a pixel is covered when
  // any of its samples is, as the reference masks count every pixel the
  // car's draws change after the resolve (AUTOSHOW_REFERENCE, Mask).
  const bool msaa = r_.samples_ != VK_SAMPLE_COUNT_1_BIT;
  Renderer::Image target, multi;
  if (!r_.create_image(width, height, 1, VK_FORMAT_R8_UNORM, VK_SAMPLE_COUNT_1_BIT,
                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                       VK_IMAGE_ASPECT_COLOR_BIT, target) ||
      (msaa && !r_.create_image(width, height, 1, VK_FORMAT_R8_UNORM, r_.samples_,
                                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT,
                                VK_IMAGE_ASPECT_COLOR_BIT, multi))) {
    r_.destroy_image(target);
    r_.destroy_image(multi);
    error = "mask target";
    return false;
  }
  Renderer::Buffer readback;
  const VkDeviceSize bytes = VkDeviceSize(width) * height;
  if (!r_.create_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, readback)) {
    r_.destroy_image(target);
    r_.destroy_image(multi);
    error = "mask readback";
    return false;
  }
  const bool ok = r_.submit_once([&](VkCommandBuffer cmd) {
    update_frame(cmd);
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    b.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = target.image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
    if (msaa) {
      b.image = multi.image;
      vkCmdPipelineBarrier2(cmd, &dep);
      b.image = target.image;
    }
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = msaa ? multi.view : target.view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = msaa ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = {{0, 0, 0, 0}};
    if (msaa) {
      color.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
      color.resolveImageView = target.view;
      color.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea = {{0, 0}, {width, height}};
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &rendering);
    VkViewport viewport{0, 0, float(width), float(height), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, {width, height}};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    record_draws(cmd, mask_, mask_);
    vkCmdEndRendering(cmd);
    b.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    b.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    vkCmdPipelineBarrier2(cmd, &dep);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {width, height, 1};
    vkCmdCopyImageToBuffer(cmd, target.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.buffer, 1, &copy);
    VkMemoryBarrier2 host{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    host.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo host_dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    host_dep.memoryBarrierCount = 1;
    host_dep.pMemoryBarriers = &host;
    vkCmdPipelineBarrier2(cmd, &host_dep);
  });
  bool readback_ok = ok;
  if (ok) {
    void* mapped = nullptr;
    if (vmaMapMemory(r_.allocator_, readback.allocation, &mapped) == VK_SUCCESS) {
      const uint8_t* src = static_cast<const uint8_t*>(mapped);
      mask.resize(size_t(bytes));
      for (size_t i = 0; i < mask.size(); ++i) mask[i] = fraction ? src[i] : (src[i] != 0 ? 255 : 0);
      vmaUnmapMemory(r_.allocator_, readback.allocation);
    } else {
      error = "mask readback map failed";
      readback_ok = false;
    }
  } else {
    error = "mask render submission failed";
  }
  r_.destroy_buffer(readback);
  r_.destroy_image(target);
  r_.destroy_image(multi);
  return readback_ok;
}


}  // namespace carview
