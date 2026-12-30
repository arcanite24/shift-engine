// Offscreen native Vulkan car-thumbnail renderer for TU4 UIThumBig (303) / UIThumbnail (302).
#include "forzatech_thumbnail_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "borrowed_renderer.h"
#include "forzatech_context_internal.h"
#include "render/scene_host.h"
#include "render/showroom_studio_lighting.h"
#include "renderer_internal.h"
#include "rt_scene.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"
#include "showroom.h"
#include "titles/shared/vfs_carbin_bake.h"
#include "world/sky_lighting.h"
#include "world/world_backend.h"

namespace shift::forzatech_render {
namespace {

uint32_t vk_format_bytes_per_pixel(VkFormat fmt) {
  return (fmt == VK_FORMAT_R16G16B16A16_SFLOAT) ? 8u : 4u;
}

cars::PaintFinish map_thumb_paint_finish(uint8_t finish) {
  if (finish == 0u) return cars::PaintFinish::kNormal;
  if (finish == 2u) return cars::PaintFinish::kMatte;
  if (finish == 3u) return cars::PaintFinish::kTwoTone;
  if (finish == 4u) return cars::PaintFinish::kChrome;
  if (finish == 5u) return cars::PaintFinish::kCarbon;
  return cars::PaintFinish::kMetallic;
}

size_t ensure_thumbnail_car_asset(ShiftRenderContext& ctx, const ShiftCarThumbnailDesc& desc, std::string& error) {
  std::string media = desc.media_name[0] ? std::string(desc.media_name) : std::string();
  if (media.empty() && ctx.catalog && desc.car_id > 0) {
    if (const auto* entry = ctx.catalog->find_car(desc.car_id)) media = entry->media_name;
  }
  if (media.empty()) media = ctx.fallback_car_media;
  const uint8_t upg = desc.car_upgrade_flags & SHIFT_CAR_UPGRADE_ROLL_CAGE;
  const std::string key =
      shift::core::lower_ascii(media) + (desc.prefer_slod ? ":slod" : ":hi") + (upg != 0u ? ":cage" : "");
  if (auto it = ctx.car_asset_by_key.find(key); it != ctx.car_asset_by_key.end()) return it->second;
  if (!ctx.content_mounted || !ctx.catalog) {
    error = "thumbnail car asset not loaded and content is not mounted: " + media;
    return SIZE_MAX;
  }
  carview::VfsCarBakeBundle bundle{};
  if (!carview::build_car_bake_from_vfs(ctx.vfs, *ctx.catalog, media, ctx.fallback_car_media, desc.prefer_slod != 0u,
                                        bundle, error)) {
    return SIZE_MAX;
  }
  carview::LoadedCarStats stats{};
  size_t idx = SIZE_MAX;
  if (!ctx.scene->upload_prebaked_car(std::move(bundle), desc.prefer_slod != 0u, true, stats, idx, error, upg)) {
    return SIZE_MAX;
  }
  ctx.car_asset_by_key[key] = idx;
  ctx.car_asset_lru_tick[key] = ++ctx.car_lru_tick;
  if (desc.stable_id != 0u) {
    ctx.car_asset_by_stable_id[desc.stable_id] = idx;
    ctx.car_asset_fast_cache[desc.stable_id] = {desc.car_id, desc.prefer_slod, upg, idx};
  }
  return idx;
}

ThumbnailTonemapParams load_thumb_studio_lighting(ShiftRenderContext& ctx, uint32_t track_id,
                                                  carview::StudioInteriorLighting& out_studio,
                                                  std::string& out_cube_vpath) {
  const std::string track = (track_id == 302u || track_id == 10302u) ? "uithumbnail" : "uithumbig";
  out_cube_vpath = "media/tracks/" + track + "/staticcarcubemap.xpr";
  out_studio = carview::StudioInteriorLighting{};
  (void)carview::parse_studio_track_settings_from_vfs(ctx.vfs, out_cube_vpath, out_studio);
  ThumbnailTonemapParams tm{};
  for (size_t i = 0; i < 6u; ++i) tm.hable[i] = out_studio.hable[i];
  tm.white_point = std::max(out_studio.white, 0.25f);
  tm.exposure_mul = std::clamp(std::exp2(out_studio.exposure_ev), 0.25f, 4.0f);
  tm.reverse_z = ctx.renderer.reverse_z();
  return tm;
}

void apply_thumbnail_studio_override(carview::Showroom& sr, const carview::StudioInteriorLighting& studio,
                                     const world::TodState& studio_tod, float eye_y) {
  if (!studio.parsed_xml) return;
  const float up_dir[3] = {0.0f, 1.0f, 0.0f};
  sr.set_world_light(studio_tod.sun_dir.data(), up_dir, 1.0f);
  sr.set_tod(studio_tod, 0, 0.0f, eye_y);
  carview::ShowroomFrame tf = sr.frame();
  tf.key_light[0] = studio_tod.sun_dir[0];
  tf.key_light[1] = studio_tod.sun_dir[1];
  tf.key_light[2] = studio_tod.sun_dir[2];
  tf.key_light[3] = 1.0f;
  sr.set_frame(tf);
  carview::set_active_studio_interior_lighting(&studio);
}

}  // namespace
}  // namespace shift::forzatech_render

namespace carview {

namespace {

bool create_thumb_image(VmaAllocator alloc, VkDevice dev, VkFormat fmt, uint32_t w, uint32_t h,
                        VkSampleCountFlagBits samples, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                        VkImage& out_img, VmaAllocation& out_alloc, VkImageView& out_view) {
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_2D;
  ci.format = fmt;
  ci.extent = {w, h, 1u};
  ci.mipLevels = 1u;
  ci.arrayLayers = 1u;
  ci.samples = samples;
  ci.tiling = VK_IMAGE_TILING_OPTIMAL;
  ci.usage = usage;
  ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  VmaAllocationCreateInfo ai{};
  ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(alloc, &ci, &ai, &out_img, &out_alloc, nullptr) != VK_SUCCESS) return false;
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = out_img;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = fmt;
  vi.subresourceRange = {aspect, 0u, 1u, 0u, 1u};
  return vkCreateImageView(dev, &vi, nullptr, &out_view) == VK_SUCCESS;
}

void record_thumb_pass(VkCommandBuffer cmd, Showroom& sr, uint32_t w, uint32_t h, bool use_msaa, bool reverse_z,
                       VkImage col_msaa, VkImageView col_msaa_v, VkImage col_res, VkImageView col_res_v,
                       VkImage dep_msaa, VkImageView dep_msaa_v, VkImage dep_res, VkImageView dep_res_v,
                       VkBuffer col_stg, VkBuffer dep_stg) {
  const auto col_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  const auto dep_stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
  image_barrier(cmd, col_res, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, col_stage,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  image_barrier(cmd, dep_res, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, dep_stage,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
  if (use_msaa) {
    image_barrier(cmd, col_msaa, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, col_stage,
                  VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    image_barrier(cmd, dep_msaa, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, dep_stage,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
  }
  VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  color.imageView = use_msaa ? col_msaa_v : col_res_v;
  color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  color.storeOp = use_msaa ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
  color.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
  if (use_msaa) {
    color.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
    color.resolveImageView = col_res_v;
    color.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  }
  VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  depth.imageView = use_msaa ? dep_msaa_v : dep_res_v;
  depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
  depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  depth.storeOp = use_msaa ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
  depth.clearValue.depthStencil = {reverse_z ? 0.0f : 1.0f, 0u};
  if (use_msaa) {
    depth.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
    depth.resolveImageView = dep_res_v;
    depth.resolveImageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
  }
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {w, h}};
  ri.layerCount = 1u;
  ri.colorAttachmentCount = 1u;
  ri.pColorAttachments = &color;
  ri.pDepthAttachment = &depth;
  vkCmdBeginRendering(cmd, &ri);
  VkViewport vp{0.0f, 0.0f, float(w), float(h), 0.0f, 1.0f};
  VkRect2D sc{{0, 0}, {w, h}};
  vkCmdSetViewport(cmd, 0u, 1u, &vp);
  vkCmdSetScissor(cmd, 0u, 1u, &sc);
  RtScene::record_showroom_car_only(sr, cmd);
  vkCmdEndRendering(cmd);

  image_barrier(cmd, col_res, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, col_stage, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
  image_barrier(cmd, dep_res, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dep_stage, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  reg.imageExtent = {w, h, 1u};
  vkCmdCopyImageToBuffer(cmd, col_res, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, col_stg, 1u, &reg);
  reg.imageSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
  vkCmdCopyImageToBuffer(cmd, dep_res, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dep_stg, 1u, &reg);
}

}  // namespace

void RtScene::record_showroom_car_only(Showroom& sr, VkCommandBuffer cmd) {
  sr.update_frame(cmd);
  sr.record_draws(cmd, sr.opaque_, sr.glass_, 0);
}

bool BorrowedVulkanBridge::render_car_thumbnail_hdr(Renderer& r, Showroom& sr, uint32_t width, uint32_t height,
                                                    uint32_t& out_color_format, std::vector<uint8_t>& out_color_bytes,
                                                    std::vector<float>& out_depth, std::string& error) {
  out_color_format = 0u;
  out_color_bytes.clear();
  out_depth.clear();
  if (!r.device_ || !r.allocator_ || !r.pool_ || !r.queue_ || width == 0u || height == 0u) {
    error = "invalid renderer state for car thumbnail";
    return false;
  }
  r.wait_idle();
  const VkFormat col_fmt = r.scene_format();
  const VkFormat dep_fmt = r.depth_format_;
  const bool use_msaa = (r.samples_ != VK_SAMPLE_COUNT_1_BIT);
  Renderer::Image col_msaa{}, col_res{}, dep_msaa{}, dep_res{};
  Renderer::Buffer col_stg{}, dep_stg{};
  auto cleanup = [&]() {
    r.destroy_buffer(col_stg);
    r.destroy_buffer(dep_stg);
    r.destroy_image(col_msaa);
    r.destroy_image(col_res);
    r.destroy_image(dep_msaa);
    r.destroy_image(dep_res);
  };
  const auto res_col_usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  const auto res_dep_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  const auto host_props = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  const size_t col_bytes = size_t(width) * size_t(height) * shift::forzatech_render::vk_format_bytes_per_pixel(col_fmt);
  const size_t dep_count = size_t(width) * size_t(height);
  bool ok = create_thumb_image(r.allocator_, r.device_, col_fmt, width, height, VK_SAMPLE_COUNT_1_BIT, res_col_usage,
                               VK_IMAGE_ASPECT_COLOR_BIT, col_res.image, col_res.allocation, col_res.view) &&
            create_thumb_image(r.allocator_, r.device_, dep_fmt, width, height, VK_SAMPLE_COUNT_1_BIT, res_dep_usage,
                               VK_IMAGE_ASPECT_DEPTH_BIT, dep_res.image, dep_res.allocation, dep_res.view) &&
            (!use_msaa || (create_thumb_image(r.allocator_, r.device_, col_fmt, width, height, r.samples_,
                                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                                              col_msaa.image, col_msaa.allocation, col_msaa.view) &&
                           create_thumb_image(r.allocator_, r.device_, dep_fmt, width, height, r.samples_,
                                              VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT,
                                              dep_msaa.image, dep_msaa.allocation, dep_msaa.view))) &&
            r.create_buffer(col_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, host_props, col_stg) &&
            r.create_buffer(dep_count * sizeof(float), VK_BUFFER_USAGE_TRANSFER_DST_BIT, host_props, dep_stg);
  if (!ok) {
    cleanup();
    error = "failed to allocate offscreen thumbnail Vulkan targets";
    return false;
  }
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = r.pool_;
  ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount = 1u;
  if (vkAllocateCommandBuffers(r.device_, &ai, &cmd) != VK_SUCCESS) {
    cleanup();
    error = "vkAllocateCommandBuffers failed for car thumbnail";
    return false;
  }
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &bi);
  record_thumb_pass(cmd, sr, width, height, use_msaa, r.reverse_z(), col_msaa.image, col_msaa.view, col_res.image,
                    col_res.view, dep_msaa.image, dep_msaa.view, dep_res.image, dep_res.view, col_stg.buffer,
                    dep_stg.buffer);
  vkEndCommandBuffer(cmd);

  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VkFence fence = VK_NULL_HANDLE;
  if (vkCreateFence(r.device_, &fci, nullptr, &fence) != VK_SUCCESS) {
    vkFreeCommandBuffers(r.device_, r.pool_, 1u, &cmd);
    cleanup();
    error = "vkCreateFence failed for car thumbnail";
    return false;
  }
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u;
  si.pCommandBuffers = &cmd;
  VkResult sr_res = VK_ERROR_UNKNOWN;
  {
    ScopedQueueLock qlock(&r, false, r.queue_mutex_);
    sr_res = vkQueueSubmit(r.queue_, 1u, &si, fence);
  }
  ok = (sr_res == VK_SUCCESS) && (vkWaitForFences(r.device_, 1u, &fence, VK_TRUE, 15'000'000'000ull) == VK_SUCCESS);
  vkDestroyFence(r.device_, fence, nullptr);
  vkFreeCommandBuffers(r.device_, r.pool_, 1u, &cmd);
  if (!ok) {
    cleanup();
    error = "thumbnail GPU submit/wait failed";
    return false;
  }
  void* cmap = nullptr;
  void* dmap = nullptr;
  const bool mapped = (vmaMapMemory(r.allocator_, col_stg.allocation, &cmap) == VK_SUCCESS && cmap) &&
                      (vmaMapMemory(r.allocator_, dep_stg.allocation, &dmap) == VK_SUCCESS && dmap);
  if (mapped) {
    out_color_bytes.resize(col_bytes);
    std::memcpy(out_color_bytes.data(), cmap, col_bytes);
    out_depth.resize(dep_count);
    std::memcpy(out_depth.data(), dmap, dep_count * sizeof(float));
    out_color_format = uint32_t(col_fmt);
  } else {
    error = "failed to map thumbnail readback staging buffers";
  }
  if (cmap) vmaUnmapMemory(r.allocator_, col_stg.allocation);
  if (dmap) vmaUnmapMemory(r.allocator_, dep_stg.allocation);
  cleanup();
  return mapped;
}

}  // namespace carview

extern "C" {

SHIFT_RENDER_API int32_t shift_render_car_thumbnail_rgba(ShiftRenderContext* ctx, const ShiftCarThumbnailDesc* desc,
                                                         uint8_t* out_rgba, size_t out_rgba_bytes, char* err_buf,
                                                         size_t err_cap) {
  using namespace shift::forzatech_render;
  std::string err;
  if (!ctx || !ctx->scene || !desc || !out_rgba) {
    copy_error_str("invalid argument to shift_render_car_thumbnail_rgba", err_buf, err_cap);
    return -1;
  }
  if (!ctx->ensure_scene_initialized(err) || !ctx->scene->showroom()) {
    copy_error_str(err.empty() ? "scene init failed" : err, err_buf, err_cap);
    return -1;
  }
  if (desc->struct_size != sizeof(ShiftCarThumbnailDesc)) {
    copy_error_str("struct_size mismatch in ShiftCarThumbnailDesc", err_buf, err_cap);
    return -2;
  }
  if (desc->width < 16u || desc->width > 2048u || desc->height < 16u || desc->height > 2048u ||
      out_rgba_bytes < size_t(desc->width) * size_t(desc->height) * 4u) {
    copy_error_str("invalid thumbnail dimensions or output buffer too small", err_buf, err_cap);
    return -3;
  }
  ThumbnailCameraSpec cam{};
  if (!build_thumbnail_camera_vp(*desc, ctx->renderer.reverse_z(), cam, ctx->title_id)) {
    copy_error_str("failed to build thumbnail camera view-projection", err_buf, err_cap);
    return -4;
  }
  float inv_vp[16]{};
  if (!carview::mat4_inv(cam.view_proj, inv_vp)) {
    copy_error_str("thumbnail view-projection is singular", err_buf, err_cap);
    return -5;
  }
  const size_t asset_idx = ensure_thumbnail_car_asset(*ctx, *desc, err);
  if (asset_idx == SIZE_MAX) {
    copy_error_str(err, err_buf, err_cap);
    return -6;
  }

  auto* sr = ctx->scene->showroom();
  const carview::ShowroomFrame saved_frame = sr->frame();
  const bool saved_interior = ctx->scene->showroom_interior();
  const auto* saved_studio_ptr = carview::active_studio_interior_lighting();
  const bool had_saved_studio = (saved_studio_ptr != nullptr);
  const carview::StudioInteriorLighting saved_studio =
      had_saved_studio ? *saved_studio_ptr : carview::StudioInteriorLighting{};
  const std::string prev_cube_vpath = ctx->backend ? ctx->backend->manifest().cubemap_vpath : std::string();

  carview::StudioInteriorLighting thumb_studio{};
  std::string thumb_cube_vpath;
  const ThumbnailTonemapParams tm = load_thumb_studio_lighting(*ctx, desc->track_id, thumb_studio, thumb_cube_vpath);
  const bool swapped_cube = !thumb_cube_vpath.empty() && ctx->vfs.exists(thumb_cube_vpath) &&
                            shift::core::lower_ascii(thumb_cube_vpath) != shift::core::lower_ascii(prev_cube_vpath);
  if (swapped_cube) {
    std::string cerr;
    (void)ctx->scene->upload_environment_cubemap(ctx->vfs, thumb_cube_vpath, ctx->sky_sample, cerr);
  }
  if (thumb_studio.parsed_xml) carview::set_active_studio_interior_lighting(&thumb_studio);

  const world::TodState studio_tod_raw = carview::build_studio_interior_tod(thumb_studio);
  world::TodState studio_tod = studio_tod_raw;
  if (thumb_studio.parsed_xml) {
    studio_tod.ambient_color = thumb_studio.ambient;
    studio_tod.car_hl_top = thumb_studio.hemi_top;
    studio_tod.car_hl_bottom = thumb_studio.hemi_bottom;
    studio_tod.car_sun_color = thumb_studio.world_key;
  }
  carview::GpuCarPose pose{};
  pose.asset_index = asset_idx;
  pose.position = {0.0, 0.0, 0.0};
  pose.orientation = {0.0f, 0.0f, 0.0f, 1.0f};
  pose.fade_alpha = 1.0f;
  pose.has_lamp_vectors = true;
  pose.lamp_vectors = {};
  pose.exact_chassis_transform = (desc->exact_chassis_transform != 0u);
  if (desc->has_paint_override != 0u) {
    const std::array<float, 3> rgb{desc->paint_rgb[0], desc->paint_rgb[1], desc->paint_rgb[2]};
    const int8_t pref_stripe = (desc->has_stripe_override == 2u) ? 1 : (desc->has_stripe_override == 1u ? 0 : -1);
    ctx->scene->set_player_body_paint(asset_idx, rgb, map_thumb_paint_finish(desc->paint_finish), pref_stripe);
    pose.paint = rgb;
  }
  ctx->scene->set_showroom_interior(true);
  const std::array<float, 3> eye{cam.eye[0], cam.eye[1], cam.eye[2]};
  ctx->scene->set_frame_state(cam.view_proj, eye, ctx->sky_sample, std::span<const carview::GpuCarPose>(&pose, 1u),
                              &studio_tod, 0.0f);
  apply_thumbnail_studio_override(*sr, thumb_studio, studio_tod, eye[1]);
  sr->set_draw_car(true);
  sr->set_driver_visible(false);
  sr->set_sky_hidden(true);
  sr->set_hub_room_active(true);
  sr->set_instances({});
  sr->set_world_overlay({});

  uint32_t col_fmt = 0u;
  std::vector<uint8_t> hdr_bytes;
  std::vector<float> dep_2x;
  const bool ok = carview::BorrowedVulkanBridge::render_car_thumbnail_hdr(
      ctx->renderer, *sr, desc->width * 2u, desc->height * 2u, col_fmt, hdr_bytes, dep_2x, err);
  if (ok) {
    const auto bmin = sr->bounds_min();
    const auto bmax = sr->bounds_max();
    downsample_thumbnail_2x_with_alpha(desc->width, desc->height, col_fmt, hdr_bytes.data(), dep_2x.data(), inv_vp,
                                       bmin.data(), bmax.data(), tm, out_rgba);
  }

  if (swapped_cube && !prev_cube_vpath.empty() && ctx->vfs.exists(prev_cube_vpath)) {
    std::string cerr;
    (void)ctx->scene->upload_environment_cubemap(ctx->vfs, prev_cube_vpath, ctx->sky_sample, cerr);
  }
  carview::set_active_studio_interior_lighting(had_saved_studio ? &saved_studio : nullptr);
  ctx->scene->set_showroom_interior(saved_interior);
  sr->set_frame(saved_frame);
  ctx->last_paint_asset = SIZE_MAX;

  if (!ok) {
    copy_error_str(err, err_buf, err_cap);
    return -7;
  }
  return 0;
}

}  // extern "C"
