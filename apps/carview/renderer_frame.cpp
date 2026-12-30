#include "render/tonemap_msaa_pass.h"
#include "render/xb1_sky_pass.h"
#include "renderer_internal.h"

#include <algorithm>
#include <cstring>
#include <tuple>

namespace carview {
namespace {
void transition_idle_once(VkCommandBuffer cmd, VkImage img, VkImageView view, uint32_t w, uint32_t h, bool is_mv) {
  if (!img) return;
  thread_local std::tuple<VkImage, VkImageView, uint64_t> s_idle[2]{};
  const auto key = std::make_tuple(img, view, (uint64_t(w) << 32) | h);
  if (s_idle[is_mv ? 1 : 0] == key) return;
  s_idle[is_mv ? 1 : 0] = key;
  const auto dst = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | (is_mv ? VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT : 0ull);
  image_barrier(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, dst,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}
}  // namespace

void Renderer::record_scene(VkCommandBuffer cmd, VkImage final_image, VkImageView final_view,
                            VkImageLayout final_layout, const FrameConstants& constants, VkBuffer capture_dst,
                            bool capture_before_ui, VkFormat final_format, VkBuffer inspector_dst) {
  if (final_format == VK_FORMAT_UNDEFINED) final_format = color_format_;
  const auto color_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  const auto color_write = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;

  auto emit_overlays = [&](VkImage dst_img, VkImageLayout& dst_layout, VkPipelineStageFlags2& dst_stage,
                           VkAccessFlags2& dst_access) {
    if (!overlay_staged_) return;
    const VkPipelineStageFlags2 xfer_stage = VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_BLIT_BIT;
    image_barrier(cmd, dst_img, VK_IMAGE_ASPECT_COLOR_BIT, dst_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, dst_stage,
                  dst_access, xfer_stage, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy regions[kOverlayLayers]{};
    uint32_t copy_count = 0;
    auto flush_copies = [&]() {
      if (copy_count > 0) {
        vkCmdCopyBufferToImage(cmd, slot().overlay.buffer, dst_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, copy_count,
                               regions);
        copy_count = 0;
      }
    };
    // Emit layers in strict ascending order (0..kOverlayLayers-1) so higher
    // unscaled layers are never overwritten by a lower scaled layer.
    for (int li = 0; li < kOverlayLayers; ++li) {
      auto& l = overlays_[li];
      if (!l.staged) continue;
      if (!l.scaled) {
        VkBufferImageCopy& region = regions[copy_count++];
        region.bufferOffset = slot().overlay_off[li];
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset = {l.at.x, l.at.y, 0};
        region.imageExtent = {l.width, l.height, 1};
        continue;
      }
      flush_copies();
      if (l.gpu_img.image == VK_NULL_HANDLE) continue;
      if (l.upload_needed) {
        const VkPipelineStageFlags2 prev_stage = l.gpu_layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
                                                     ? VK_PIPELINE_STAGE_2_BLIT_BIT
                                                     : VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        const VkAccessFlags2 prev_access =
            l.gpu_layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL ? VK_ACCESS_2_TRANSFER_READ_BIT : VK_ACCESS_2_NONE;
        image_barrier(cmd, l.gpu_img.image, VK_IMAGE_ASPECT_COLOR_BIT, l.gpu_layout,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, prev_stage, prev_access, VK_PIPELINE_STAGE_2_COPY_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkBufferImageCopy region{};
        region.bufferOffset = l.offset;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset = {0, 0, 0};
        region.imageExtent = {l.width, l.height, 1};
        vkCmdCopyBufferToImage(cmd, slot().overlay.buffer, l.gpu_img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                               &region);
        image_barrier(cmd, l.gpu_img.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        l.gpu_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        l.gpu_ver = l.version;
        l.upload_needed = false;
      }
      if (l.gpu_layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[0] = {0, 0, 0};
        blit.srcOffsets[1] = {int32_t(l.width), int32_t(l.height), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[0] = {l.at.x, l.at.y, 0};
        blit.dstOffsets[1] = {l.at.x + int32_t(l.dst_w), l.at.y + int32_t(l.dst_h), 1};
        vkCmdBlitImage(cmd, l.gpu_img.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst_img,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
      }
    }
    flush_copies();
    dst_layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    dst_stage = xfer_stage;
    dst_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  };

  // Fast path when a 100% opaque fullscreen overlay covers the viewport.
  const bool need_hdr_stage_fast = (hdr_mode_ != modern::HdrMode::kOff) || graphics_.hdr_compare || (hdr_pattern_ != 0);
  if (will_skip_scene(capture_dst != VK_NULL_HANDLE)) {
    const bool route_standin = need_hdr_stage_fast;
    VkImage dst_img = route_standin ? stand_in_.image : final_image;
    VkImageView dst_view = route_standin ? stand_in_.view : final_view;
    VkPipeline dst_ui_pipe = route_standin ? ui_pipeline_sdr_ : ui_pipeline_;
    image_barrier(cmd, dst_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, color_stage, VK_ACCESS_2_NONE, color_stage, color_write);
    VkImageLayout layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkPipelineStageFlags2 last_stage = color_stage;
    VkAccessFlags2 last_access = color_write;
    if (overlay_staged_) {
      emit_overlays(dst_img, layout, last_stage, last_access);
    } else {
      VkRenderingAttachmentInfo clr{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
      clr.imageView = dst_view;
      clr.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      clr.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
      clr.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      clr.clearValue.color = {{0.0f, 0.0f, 0.0f, 1.0f}};
      VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
      ri.renderArea = {{0, 0}, {target_width_, target_height_}};
      ri.layerCount = 1;
      ri.colorAttachmentCount = 1;
      ri.pColorAttachments = &clr;
      vkCmdBeginRendering(cmd, &ri);
      vkCmdEndRendering(cmd);
    }
    record_ui(cmd, dst_img, dst_view, layout, last_stage, last_access, dst_ui_pipe, target_width_, target_height_);
    if (route_standin) {
      image_barrier(cmd, stand_in_.image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    last_stage, last_access, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
      image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, color_stage, VK_ACCESS_2_NONE, color_stage, color_write);
      record_hdr_output(cmd, hdr_set_standin_, final_image, final_view, final_format, target_width_, target_height_);
      layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      last_stage = color_stage;
      last_access = color_write;
    }
    if (final_layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
      if (layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
        image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, final_layout, last_stage, last_access,
                      VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
      }
    } else {
      image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, final_layout, last_stage, last_access,
                    VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE);
    }
    return;
  }

  const bool msaa = samples_ != VK_SAMPLE_COUNT_1_BIT;
  if (scene_.before) scene_.before(cmd);
  const bool post = options_.post.enabled && hdr_.view;
  // Clear HDR to black when raster color is skipped so rt_pathtrace.comp always evaluates eval_tod_sky.
  const rt::RtMode active_rt = active_rt_mode();
  const bool rt_full_pt = post && bool(scene_.record_rt) && bool(scene_.draw_z_prepass) &&
                          (active_rt == rt::RtMode::kPathTraced || active_rt == rt::RtMode::kPhotoModePt ||
                           (photo_pt_accumulate() && active_rt != rt::RtMode::kOff));
  if (!post) {
    image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, color_stage, color_write, color_stage, color_write);
  }
  if (msaa)
    image_barrier(cmd, msaa_color_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, color_stage, color_write, color_stage, color_write);
  const uint32_t rw = render_width();
  const uint32_t rh = render_height();
  const uint32_t aw = active_render_width();
  const uint32_t ah = active_render_height();
  const VkImageView scene_view = post ? hdr_.view : final_view;
  const auto hdr_rd = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  if (post)
    image_barrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, hdr_rd, VK_ACCESS_2_NONE, color_stage, color_write);
  const auto depth_stages = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
  image_barrier(cmd, depth_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, depth_stages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                depth_stages,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

  const VkImageView depth_res_view = depth_resolved_view();
  VkRect2D particle_area{{0, 0}, {aw, ah}};
  bool two_pass = !rt_full_pt && bool(scene_.draw_particles) && depth_res_view != VK_NULL_HANDLE &&
                  (!scene_.has_particles || scene_.has_particles());
  if (two_pass && scene_.particle_render_area) {
    if (!scene_.particle_render_area(aw, ah, particle_area)) {
      two_pass = false;
    }
  }
  const bool need_hiz = !rt_full_pt && bool(scene_.build_hiz) && depth_res_view != VK_NULL_HANDLE;
  const bool mb_needs_depth =
      options_.post.motion_blur && options_.post.motion_blur_strength > 0.005f &&
      (!options_.post.motion_blur_directional || graphics_.velocity_blur != modern::VelocityBlur::kOff);
  const bool need_post_depth =
      post &&
      (active_rt != rt::RtMode::kOff || graphics_.ssao != modern::SsaoQuality::kOff ||
       graphics_.contact_shadows != modern::ContactShadows::kOff || graphics_.ssr != modern::SsrQuality::kOff ||
       graphics_.volumetric_fog != modern::VolumetricFog::kOff ||
       graphics_.velocity_blur != modern::VelocityBlur::kOff ||
       graphics_.nextgen.atmosphere >= modern::AtmosphereQuality::kFull || active_upscaler().temporal ||
       active_frame_gen() == modern::FrameGen::kMetalFx || inspector_active_ || options_.post.backdrop_blur ||
       mb_needs_depth || (options_.post.dof && options_.post.dof_max_blur > 0.005f) ||
       (options_.post.god_rays && options_.post.sun_visibility > 0.01f && options_.post.god_ray_strength > 0.005f) ||
       (options_.post.lens_flare && options_.post.sun_visibility > 0.01f &&
        options_.post.lens_flare_strength > 0.005f));
  const bool need_depth_resolve = two_pass || need_hiz || need_post_depth || !depth_resolved_inited_;
  const bool can_msaa_depth_resolve = msaa && depth_resolve_supported_ && depth_resolved_.view != VK_NULL_HANDLE;
  const bool gmem_msaa_resolve = can_msaa_depth_resolve;
  if (msaa && need_depth_resolve && depth_resolved_.image)
    image_barrier(
        cmd, depth_resolved_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
        can_msaa_depth_resolve ? VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_NONE,
        can_msaa_depth_resolve ? (depth_stages | color_stage) : VK_PIPELINE_STAGE_2_COPY_BIT,
        can_msaa_depth_resolve ? (VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | color_write)
                               : VK_ACCESS_2_TRANSFER_WRITE_BIT);

  auto set_vrs = [&](uint32_t w, uint32_t h) {
    if (!vrs_supported_ || !vkCmdSetFragmentShadingRateKHR) return;
    const VkExtent2D sz{w, h};
    const VkFragmentShadingRateCombinerOpKHR ops[2] = {VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR,
                                                       VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR};
    vkCmdSetFragmentShadingRateKHR(cmd, &sz, ops);
  };

  const bool run_z_prepass = (options_.z_prepass || rt_full_pt) && bool(scene_.draw_z_prepass);
  if (run_z_prepass) {
    VkRenderingAttachmentInfo z_depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    z_depth.imageView = depth_.view;
    z_depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    z_depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    z_depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    z_depth.clearValue.depthStencil = {options_.reverse_z ? 0.0f : 1.0f, 0};
    VkRenderingInfo z_rend{VK_STRUCTURE_TYPE_RENDERING_INFO};
    z_rend.renderArea = {{0, 0}, {aw, ah}};
    z_rend.layerCount = 1;
    z_rend.pDepthAttachment = &z_depth;
    vkCmdBeginRendering(cmd, &z_rend);
    VkViewport viewport{0, 0, float(aw), float(ah), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, {aw, ah}};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    set_vrs(1, 1);
    scene_.draw_z_prepass(cmd);
    vkCmdEndRendering(cmd);
    image_barrier(cmd, depth_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                  VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, depth_stages,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, depth_stages,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    mark(cmd, "zpre");
  }

  const bool tm_msaa = msaa && post && graphics_.nextgen.hdr_aa == modern::HdrAaMode::kTonemapMsaa && post_sampler_;
  const bool resolve_pass1 = msaa && (!two_pass || gmem_msaa_resolve);
  VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  color.imageView = msaa ? msaa_color_.view : scene_view;
  color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  color.storeOp = (resolve_pass1 && !tm_msaa) ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
  color.clearValue.color = {{scene_.clear[0], scene_.clear[1], scene_.clear[2], scene_.clear[3]}};
  if (post) {
    if (rt_full_pt) {
      color.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    } else {
      for (int k = 0; k < 3; ++k) {
        const float c = scene_.clear[k];
        color.clearValue.color.float32[k] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
      }
      color.clearValue.color.float32[3] = 0.0f;
    }
  }
  if (resolve_pass1 && !tm_msaa) {
    color.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT, color.resolveImageView = scene_view;
    color.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  }
  VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  depth.imageView = depth_.view, depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
  depth.loadOp = run_z_prepass ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
  const bool need_depth_store = depth_readable_ || (!gmem_msaa_resolve && two_pass) || (!msaa && need_depth_resolve);
  depth.storeOp = need_depth_store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
  depth.clearValue.depthStencil = {options_.reverse_z ? 0.0f : 1.0f, 0};
  if (can_msaa_depth_resolve && need_depth_resolve) {
    depth.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT, depth.resolveImageView = depth_resolved_.view;
    depth.resolveImageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
  }
  VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
  rendering.renderArea = {{0, 0}, {aw, ah}}, rendering.layerCount = 1, rendering.colorAttachmentCount = 1;
  rendering.pColorAttachments = &color, rendering.pDepthAttachment = &depth;
  vkCmdBeginRendering(cmd, &rendering);
  in_render_pass_ = true;
  VkViewport viewport{0, 0, float(aw), float(ah), 0.0f, 1.0f};
  VkRect2D scissor{{0, 0}, {aw, ah}};
  vkCmdSetViewport(cmd, 0, 1, &viewport);
  vkCmdSetScissor(cmd, 0, 1, &scissor);
  set_vrs(graphics_.vrs ? 2u : 1u, graphics_.vrs ? 2u : 1u);
  if (!rt_full_pt) {
    if (scene_.draw) {
      scene_.draw(cmd);
    } else if (index_count_ > 0 && vertex_buffer_.buffer != VK_NULL_HANDLE && index_buffer_.buffer != VK_NULL_HANDLE) {
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 0, 1, &descriptor_set_, 0,
                              nullptr);
      vkCmdPushConstants(cmd, pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                         sizeof(FrameConstants), &constants);
      VkDeviceSize zero = 0;
      vkCmdBindVertexBuffers(cmd, 0, 1, &vertex_buffer_.buffer, &zero);
      vkCmdBindIndexBuffer(cmd, index_buffer_.buffer, 0, VK_INDEX_TYPE_UINT32);
      vkCmdDrawIndexed(cmd, index_count_, 1, 0, 0, 0);
    }
  }
  in_render_pass_ = false;
  vkCmdEndRendering(cmd);
  auto tm_resolve = [&]() {
    const auto& p = options_.post;
    const bool x = graphics_.nextgen.bloom_grading >= modern::BloomGradingMode::kFull && !p.output_no_gamma_sqrt;
    const auto tp = detail::make_tonemap_msaa_params(
        this, device_, pipeline_cache_, post_sampler_, scene_format(), msaa_color_.image, msaa_color_.view, hdr_.image,
        hdr_.view, lum_adapt_[1].view, aw, ah, uint32_t(samples_), slot_, p.auto_exposure, x, p.hable, p.white,
        p.exposure, p.exp_keys, p.exp_ev);
    if (!detail::record_tonemap_msaa_resolve(this, cmd, tp)) mark(cmd, "tm_msaa_err");
  };
  if (resolve_pass1 && tm_msaa) tm_resolve();
  if (lazy_memory_supported_) mark(cmd, "scene");

  VkImageLayout depth_layout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
  if (need_depth_resolve) {
    const auto read_stages = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    if (can_msaa_depth_resolve) {
      image_barrier(cmd, depth_resolved_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, depth_stages | color_stage,
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | color_write, read_stages | depth_stages,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
      depth_resolved_inited_ = true;
    } else if (!msaa) {
      image_barrier(cmd, depth_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, depth_stages,
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, read_stages | depth_stages,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
      depth_layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
      depth_resolved_inited_ = true;
    } else if (depth_resolved_.image) {
      const VkClearDepthStencilValue far_v{options_.reverse_z ? 0.0f : 1.0f, 0};
      const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
      vkCmdClearDepthStencilImage(cmd, depth_resolved_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &far_v, 1, &rng);
      image_barrier(cmd, depth_resolved_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT, read_stages, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
      depth_resolved_inited_ = true;
    }
    if (need_hiz) {
      scene_.build_hiz(cmd, depth_res_view, rw, rh, options_.reverse_z);
      mark(cmd, "hiz_build");
    }
  }

  if (two_pass) {
    if (gmem_msaa_resolve) {
      // Draw soft particles at 1x MSAA directly onto the resolved HDR/final image with
      // read-only resolved depth so Pass 1 keeps MSAA color & depth 100% transient in GMEM.
      const VkImage resolved_col_img = post ? hdr_.image : final_image;
      image_barrier(cmd, resolved_col_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, color_stage, color_write, color_stage,
                    VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | color_write);
      color.imageView = scene_view;
      color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      color.resolveMode = VK_RESOLVE_MODE_NONE;
      color.resolveImageView = VK_NULL_HANDLE;
      depth.imageView = depth_resolved_.view;
      depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
      depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      depth.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
      depth.resolveMode = VK_RESOLVE_MODE_NONE;
      depth.resolveImageView = VK_NULL_HANDLE;
    } else if (!msaa) {
      color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      depth.imageView = depth_.view;
      depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
      depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      depth.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
      depth.resolveMode = VK_RESOLVE_MODE_NONE;
      depth.resolveImageView = VK_NULL_HANDLE;
    } else {
      color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      color.storeOp = tm_msaa ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
      if (!tm_msaa) {
        color.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        color.resolveImageView = scene_view;
        color.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      }
      depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      depth.storeOp = depth_readable_ ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
      depth.resolveMode = VK_RESOLVE_MODE_NONE;
      depth.resolveImageView = VK_NULL_HANDLE;
    }
    const bool tight_particle_area = gmem_msaa_resolve || !msaa;
    rendering.renderArea = tight_particle_area ? particle_area : VkRect2D{{0, 0}, {aw, ah}};
    vkCmdBeginRendering(cmd, &rendering);
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, tight_particle_area ? &particle_area : &scissor);
    set_vrs(1, 1);
    scene_.draw_particles(cmd);
    vkCmdEndRendering(cmd);
    if (!gmem_msaa_resolve && tm_msaa) tm_resolve();
    mark(cmd, "particles");
  }
  const bool rt_active = post && (active_rt_mode() != rt::RtMode::kOff) && bool(scene_.record_rt);
  if (post && !rt_active) {
    if (need_depth_resolve)
      detail::record_xb1_rainbow(this, cmd, device_, pipeline_cache_, post_depth_sampler_, scene_format(), hdr_.image,
                                 hdr_.view, depth_res_view, aw, ah, slot_, options_.reverse_z, cam_near_);
    image_barrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, color_stage, color_write, hdr_rd,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    record_ssao(cmd);
    record_sscs(cmd);
    record_ssr(cmd);
    record_volumetric(cmd);
  }
  const bool vel_on = graphics_.velocity_blur != modern::VelocityBlur::kOff;
  const bool need_mblur_tiles = post && options_.post.motion_blur && vel_on && mblur_tile_.view &&
                                mblur_neighbor_.view && graphics_.velocity_blur != modern::VelocityBlur::kRetail;
  const bool need_motion =
      post && (active_upscaler().temporal || active_frame_gen() == modern::FrameGen::kMetalFx || vel_on || rt_active ||
               (inspector_active_ && inspector_view_ == InspectorView::kMotion));
  if (need_motion && motion_vec_.view != VK_NULL_HANDLE)
    record_motion_vectors(cmd);
  else if (post)
    transition_idle_once(cmd, motion_vec_.image, motion_vec_.view, rw, rh, true);
  if (rt_active) {
    image_barrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_IMAGE_LAYOUT_GENERAL, color_stage, color_write, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                  VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    const VkImageView mv = motion_vec_.view ? motion_vec_.view : vel_zero_.view;
    scene_.record_rt(cmd, hdr_.image, hdr_.view, depth_res_view, mv, rw, rh);
    image_barrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                  VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, hdr_rd, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  }
  if (need_mblur_tiles)
    record_mblur_tiles(cmd);
  else if (post)
    transition_idle_once(cmd, mblur_neighbor_.image, mblur_neighbor_.view, rw, rh, false);
  const bool need_hdr_stage = (hdr_mode_ != modern::HdrMode::kOff) || graphics_.hdr_compare || (hdr_pattern_ != 0);
  const bool need_fxaa_world = modern::aa_uses_world_post(graphics_.aa) && fxaa_pipe_ != VK_NULL_HANDLE;
  const bool need_fxaa_all = (graphics_.aa == modern::AaMode::kFxaaAll) && fxaa_pipe_ != VK_NULL_HANDLE;
  const bool use_modern_chain = uses_modern_chain();

  if (depth_readable_) {
    image_barrier(cmd, depth_.image, VK_IMAGE_ASPECT_DEPTH_BIT, depth_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                  depth_stages | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                  VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
  }

  VkImageLayout layout = post ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  VkPipelineStageFlags2 last_stage = color_stage;
  VkAccessFlags2 last_access = post ? VK_ACCESS_2_NONE : color_write;
  auto record_capture_copy = [&]() {
    image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, last_stage,
                  last_access, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {target_width_, target_height_, 1};
    vkCmdCopyImageToBuffer(cmd, final_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, capture_dst, 1, &copy);
    VkMemoryBarrier2 host{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    host.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &host;
    vkCmdPipelineBarrier2(cmd, &dependency);
    layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    last_stage = VK_PIPELINE_STAGE_2_COPY_BIT;
    last_access = VK_ACCESS_2_TRANSFER_READ_BIT;
  };
  auto copy_overlays = [&](VkImage dst_img, VkImageLayout& dst_layout, VkPipelineStageFlags2& dst_stage,
                           VkAccessFlags2& dst_access) { emit_overlays(dst_img, dst_layout, dst_stage, dst_access); };

  if (!use_modern_chain) {
    const bool can_inline_ui = post && !overlay_staged_ && !ui4_pending(this) &&
                               !(capture_dst != VK_NULL_HANDLE && capture_before_ui) &&
                               render_width_ == target_width_ && render_height_ == target_height_;
    VkPipeline inline_ui_pipe = ui_pipeline_;
    float ui_xform[4] = {};
    const bool draw_inline_ui =
        can_inline_ui && prepare_ui_draw(cmd, inline_ui_pipe, target_width_, target_height_, ui_xform);
    if (post) {
      image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    last_stage, last_access, color_stage, color_write);
      layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      last_stage = color_stage;
      last_access = color_write;
      record_post(cmd, final_view, post_final_, 1.0f, draw_inline_ui ? inline_ui_pipe : VK_NULL_HANDLE,
                  draw_inline_ui ? ui_xform : nullptr);
    }
    if (capture_dst != VK_NULL_HANDLE && capture_before_ui) record_capture_copy();
    copy_overlays(final_image, layout, last_stage, last_access);
    if (!can_inline_ui) {
      record_ui(cmd, final_image, final_view, layout, last_stage, last_access, ui_pipeline_, target_width_,
                target_height_);
    }
    if (capture_dst != VK_NULL_HANDLE && !capture_before_ui) record_capture_copy();
  } else {
    const bool direct_to_final = !need_fxaa_all && !need_hdr_stage;
    const bool bypass_1to1_upscale = !direct_to_final && !need_fxaa_world && !inspector_active_ && aw == rw &&
                                     ah == rh && rw == target_width_ && rh == target_height_ &&
                                     graphics_.upscaler == modern::Upscaler::kBilinear && !active_upscaler().temporal;
    if (bypass_1to1_upscale) {
      // Native 1:1 bilinear + HDR/standin path (e.g. Ultra / Ultra HDR): render post
      // directly into stand_in_ and skip the redundant 1080p bilinear upscale pass.
      image_barrier(cmd, stand_in_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
                    color_stage, color_write);
      record_post(cmd, stand_in_.view, post_final_sdr_, 0.0f);
    } else {
      image_barrier(cmd, scene_sdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
                    color_stage, color_write);
      record_post(cmd, scene_sdr_.view, post_final_sdr_, 0.0f);
      image_barrier(cmd, scene_sdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, color_stage, color_write,
                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
      record_virtual_mirror_motion_mask(cmd);
    }

    VkImage cur_img = scene_sdr_.image;
    VkDescriptorSet cur_up_set = upscale_set_scene_;
    bool cur_is_fxaa = false;
    if (!bypass_1to1_upscale && need_fxaa_world) {
      record_fxaa(cmd, fxaa_set_scene_, scene_fxaa_.image, scene_fxaa_.view, rw, rh);
      cur_img = scene_fxaa_.image;
      cur_up_set = upscale_set_fxaa_;
      cur_is_fxaa = true;
    }
    if (inspector_active_ && inspector_dst != VK_NULL_HANDLE) {
      record_inspector_preview(cmd, inspector_dst);
    }
    if (direct_to_final) {
      const VkPipeline up_pipe =
          (final_format == color_format_ && upscale_pipe_swap_) ? upscale_pipe_swap_ : upscale_pipe_;
      const bool can_inline_ui = !overlay_staged_ && !ui4_pending(this) && !(capture_dst && capture_before_ui);
      VkPipeline inline_ui_pipe = ui_pipeline_;
      float ui_xform[4] = {};
      const bool draw_inline_ui =
          can_inline_ui && prepare_ui_draw(cmd, inline_ui_pipe, target_width_, target_height_, ui_xform);
      record_upscale(cmd, cur_img, cur_up_set, cur_is_fxaa, rw, rh, final_image, final_view, target_width_,
                     target_height_, up_pipe, true, draw_inline_ui ? inline_ui_pipe : VK_NULL_HANDLE,
                     draw_inline_ui ? ui_xform : nullptr);
      layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      last_stage = color_stage;
      last_access = color_write;
      if (capture_dst != VK_NULL_HANDLE && capture_before_ui) record_capture_copy();
      copy_overlays(final_image, layout, last_stage, last_access);
      if (!can_inline_ui) {
        record_ui(cmd, final_image, final_view, layout, last_stage, last_access, ui_pipeline_, target_width_,
                  target_height_);
      }
      if (capture_dst != VK_NULL_HANDLE && !capture_before_ui) record_capture_copy();
    } else {
      VkImageLayout si_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      VkPipelineStageFlags2 si_stage = color_stage;
      VkAccessFlags2 si_access = color_write;
      if (!bypass_1to1_upscale) {
        record_upscale(cmd, cur_img, cur_up_set, cur_is_fxaa, rw, rh, stand_in_.image, stand_in_.view, target_width_,
                       target_height_);
        si_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        si_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        si_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
      }

      auto resolve_standin_to_final = [&]() {
        VkDescriptorSet hdr_set = hdr_set_standin_;
        VkImage src_img = stand_in_.image;
        if (need_fxaa_all) {
          if (si_layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            image_barrier(cmd, stand_in_.image, VK_IMAGE_ASPECT_COLOR_BIT, si_layout,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, si_stage, si_access,
                          VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
          }
          record_fxaa(cmd, fxaa_set_standin_, stand_in_fxaa_.image, stand_in_fxaa_.view, target_width_, target_height_);
          hdr_set = hdr_set_fxaa_;
          src_img = stand_in_fxaa_.image;
          si_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
          si_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
          si_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        }
        if (need_hdr_stage) {
          if (si_layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            image_barrier(cmd, src_img, VK_IMAGE_ASPECT_COLOR_BIT, si_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                          si_stage, si_access, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                          VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
          }
          image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        last_stage, last_access, color_stage, color_write);
          record_hdr_output(cmd, hdr_set, final_image, final_view, final_format, target_width_, target_height_);
          layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
          last_stage = color_stage;
          last_access = color_write;
        } else {
          image_barrier(cmd, src_img, VK_IMAGE_ASPECT_COLOR_BIT, si_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        si_stage, si_access, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
          image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        last_stage, last_access, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
          VkImageBlit blit{};
          blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
          blit.srcOffsets[1] = {int32_t(target_width_), int32_t(target_height_), 1};
          blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
          blit.dstOffsets[1] = {int32_t(target_width_), int32_t(target_height_), 1};
          vkCmdBlitImage(cmd, src_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, final_image,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
          layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
          last_stage = VK_PIPELINE_STAGE_2_BLIT_BIT;
          last_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
          si_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
          si_stage = VK_PIPELINE_STAGE_2_BLIT_BIT;
          si_access = VK_ACCESS_2_TRANSFER_READ_BIT;
        }
      };

      if (capture_dst != VK_NULL_HANDLE && capture_before_ui) {
        resolve_standin_to_final();
        record_capture_copy();
      }
      copy_overlays(stand_in_.image, si_layout, si_stage, si_access);
      record_ui(cmd, stand_in_.image, stand_in_.view, si_layout, si_stage, si_access, ui_pipeline_sdr_, target_width_,
                target_height_);
      if (!(capture_dst != VK_NULL_HANDLE && capture_before_ui)) {
        resolve_standin_to_final();
      }
      if (capture_dst != VK_NULL_HANDLE && !capture_before_ui) record_capture_copy();
    }
  }

  if (final_layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
    if (layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
      image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, final_layout, last_stage, last_access,
                    VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    }
  } else {
    image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, final_layout, last_stage, last_access,
                  VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE);
  }
}

bool Renderer::uses_standin_target() const {
  if (!uses_modern_chain()) return false;
  const bool need_hdr_stage = (hdr_mode_ != modern::HdrMode::kOff) || graphics_.hdr_compare || (hdr_pattern_ != 0);
  const bool need_fxaa_all = (graphics_.aa == modern::AaMode::kFxaaAll) && fxaa_pipe_ != VK_NULL_HANDLE;
  return need_fxaa_all || need_hdr_stage;
}

bool Renderer::will_skip_scene(bool has_capture_dst) const {
  if (!skip_scene_ || inspector_active_ || has_capture_dst) return false;
  const bool need_hdr_stage = (hdr_mode_ != modern::HdrMode::kOff) || graphics_.hdr_compare || (hdr_pattern_ != 0);
  return !need_hdr_stage ||
         (uses_modern_chain() && stand_in_.view != VK_NULL_HANDLE && hdr_pipe_sdr_ != VK_NULL_HANDLE);
}

bool Renderer::uses_modern_chain() const {
  const bool post = options_.post.enabled && hdr_.view != VK_NULL_HANDLE;
  if (!post || !modern_ready_ || !scene_sdr_.view) return false;
  const uint32_t rw = render_width();
  const uint32_t rh = render_height();
  const bool need_scale = (rw != target_width_ || rh != target_height_);
  const bool drs_active_scale = (vp_drs_scale_ < 0.995f);
#ifdef __ANDROID__
  // On Android, skip the full-res scene_sdr_ -> CAS roundtrip when rendering 1:1 native
  // (CAS still runs whenever scaling e.g. 720p -> 1080p on Odin 2 Portal, or when DRS dips < 1.0x).
  const bool need_upscaler =
      need_scale || drs_active_scale ||
      (graphics_.upscaler != modern::Upscaler::kBilinear && graphics_.upscaler != modern::Upscaler::kCas) ||
      active_upscaler().temporal || active_frame_gen() == modern::FrameGen::kMetalFx;
#else
  const bool need_upscaler = need_scale || drs_active_scale || graphics_.upscaler != modern::Upscaler::kBilinear ||
                             active_upscaler().temporal || active_frame_gen() == modern::FrameGen::kMetalFx;
#endif
  const bool need_hdr_stage = (hdr_mode_ != modern::HdrMode::kOff) || graphics_.hdr_compare || (hdr_pattern_ != 0);
  const bool need_fxaa_world = modern::aa_uses_world_post(graphics_.aa) && fxaa_pipe_ != VK_NULL_HANDLE;
  const bool need_fxaa_all = (graphics_.aa == modern::AaMode::kFxaaAll) && fxaa_pipe_ != VK_NULL_HANDLE;
  if ((need_hdr_stage || need_fxaa_all) && !stand_in_.view) return false;
  return need_upscaler || need_hdr_stage || need_fxaa_world || need_fxaa_all || inspector_active_;
}

void Renderer::record_scene_pre_metalfx(VkCommandBuffer cmd, const FrameConstants& constants, VkBuffer inspector_dst,
                                        bool prep_upscale_tmp, bool prep_fg_interp, MetalFxPreState& out) {
  const auto color_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  const auto color_write = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
  const auto depth_stages = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
  const bool msaa = samples_ != VK_SAMPLE_COUNT_1_BIT;
  if (scene_.before) scene_.before(cmd);
  const rt::RtMode active_rt = active_rt_mode();
  const bool rt_full_pt = bool(scene_.record_rt) && bool(scene_.draw_z_prepass) &&
                          (active_rt == rt::RtMode::kPathTraced || active_rt == rt::RtMode::kPhotoModePt ||
                           (photo_pt_accumulate() && active_rt != rt::RtMode::kOff));
  if (msaa)
    image_barrier(cmd, msaa_color_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, color_stage, color_write, color_stage, color_write);
  const uint32_t rw = render_width();
  const uint32_t rh = render_height();
  const uint32_t aw = active_render_width();
  const uint32_t ah = active_render_height();
  const auto hdr_rd = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
  image_barrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, hdr_rd, VK_ACCESS_2_NONE, color_stage, color_write);
  image_barrier(cmd, depth_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, depth_stages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                depth_stages,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

  const VkImageView depth_res_view = depth_resolved_view();
  VkRect2D particle_area{{0, 0}, {aw, ah}};
  bool two_pass = !rt_full_pt && bool(scene_.draw_particles) && depth_res_view != VK_NULL_HANDLE &&
                  (!scene_.has_particles || scene_.has_particles());
  if (two_pass && scene_.particle_render_area) {
    if (!scene_.particle_render_area(aw, ah, particle_area)) {
      two_pass = false;
    }
  }
  const bool need_hiz = !rt_full_pt && bool(scene_.build_hiz) && depth_res_view != VK_NULL_HANDLE;
  const bool can_msaa_depth_resolve = msaa && depth_resolve_supported_ && depth_resolved_.view != VK_NULL_HANDLE;
  const bool gmem_msaa_resolve = can_msaa_depth_resolve;
  if (msaa && depth_resolved_.image) {
    image_barrier(
        cmd, depth_resolved_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
        can_msaa_depth_resolve ? VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_NONE,
        can_msaa_depth_resolve ? (depth_stages | color_stage) : VK_PIPELINE_STAGE_2_COPY_BIT,
        can_msaa_depth_resolve ? (VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | color_write)
                               : VK_ACCESS_2_TRANSFER_WRITE_BIT);
  }

  auto set_vrs = [&](uint32_t w, uint32_t h) {
    if (!vrs_supported_ || !vkCmdSetFragmentShadingRateKHR) return;
    const VkExtent2D sz{w, h};
    const VkFragmentShadingRateCombinerOpKHR ops[2] = {VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR,
                                                       VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR};
    vkCmdSetFragmentShadingRateKHR(cmd, &sz, ops);
  };

  const bool run_z_prepass = (options_.z_prepass || rt_full_pt) && bool(scene_.draw_z_prepass);
  if (run_z_prepass) {
    VkRenderingAttachmentInfo z_depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    z_depth.imageView = depth_.view;
    z_depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    z_depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    z_depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    z_depth.clearValue.depthStencil = {options_.reverse_z ? 0.0f : 1.0f, 0};
    VkRenderingInfo z_rend{VK_STRUCTURE_TYPE_RENDERING_INFO};
    z_rend.renderArea = {{0, 0}, {aw, ah}};
    z_rend.layerCount = 1;
    z_rend.pDepthAttachment = &z_depth;
    vkCmdBeginRendering(cmd, &z_rend);
    VkViewport viewport{0, 0, float(aw), float(ah), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, {aw, ah}};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    set_vrs(1, 1);
    scene_.draw_z_prepass(cmd);
    vkCmdEndRendering(cmd);
    image_barrier(cmd, depth_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                  VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, depth_stages,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, depth_stages,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    mark(cmd, "zpre");
  }

  const bool tm_msaa = msaa && graphics_.nextgen.hdr_aa == modern::HdrAaMode::kTonemapMsaa && post_sampler_;
  const bool resolve_pass1 = msaa && (!two_pass || gmem_msaa_resolve);
  VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  color.imageView = msaa ? msaa_color_.view : hdr_.view;
  color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  color.storeOp = (resolve_pass1 && !tm_msaa) ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
  if (rt_full_pt) {
    color.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
  } else {
    for (int k = 0; k < 3; ++k) {
      const float c = scene_.clear[k];
      color.clearValue.color.float32[k] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }
    color.clearValue.color.float32[3] = 0.0f;
  }
  if (resolve_pass1 && !tm_msaa) {
    color.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
    color.resolveImageView = hdr_.view;
    color.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  }
  VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  depth.imageView = depth_.view;
  depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
  depth.loadOp = run_z_prepass ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
  const bool need_depth_store = depth_readable_ || (!gmem_msaa_resolve && two_pass) || !msaa;
  depth.storeOp = need_depth_store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
  depth.clearValue.depthStencil = {options_.reverse_z ? 0.0f : 1.0f, 0};
  if (can_msaa_depth_resolve) {
    depth.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
    depth.resolveImageView = depth_resolved_.view;
    depth.resolveImageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
  }
  VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
  rendering.renderArea = {{0, 0}, {aw, ah}};
  rendering.layerCount = 1;
  rendering.colorAttachmentCount = 1;
  rendering.pColorAttachments = &color;
  rendering.pDepthAttachment = &depth;
  vkCmdBeginRendering(cmd, &rendering);
  in_render_pass_ = true;
  VkViewport viewport{0, 0, float(aw), float(ah), 0.0f, 1.0f};
  VkRect2D scissor{{0, 0}, {aw, ah}};
  vkCmdSetViewport(cmd, 0, 1, &viewport);
  vkCmdSetScissor(cmd, 0, 1, &scissor);
  set_vrs(graphics_.vrs ? 2u : 1u, graphics_.vrs ? 2u : 1u);
  if (!rt_full_pt) {
    if (scene_.draw) {
      scene_.draw(cmd);
    } else if (index_count_ > 0 && vertex_buffer_.buffer != VK_NULL_HANDLE && index_buffer_.buffer != VK_NULL_HANDLE) {
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 0, 1, &descriptor_set_, 0,
                              nullptr);
      vkCmdPushConstants(cmd, pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                         sizeof(FrameConstants), &constants);
      VkDeviceSize zero = 0;
      vkCmdBindVertexBuffers(cmd, 0, 1, &vertex_buffer_.buffer, &zero);
      vkCmdBindIndexBuffer(cmd, index_buffer_.buffer, 0, VK_INDEX_TYPE_UINT32);
      vkCmdDrawIndexed(cmd, index_count_, 1, 0, 0, 0);
    }
  }
  in_render_pass_ = false;
  vkCmdEndRendering(cmd);
  auto tm_resolve = [&]() {
    const auto& p = options_.post;
    const bool x = graphics_.nextgen.bloom_grading >= modern::BloomGradingMode::kFull && !p.output_no_gamma_sqrt;
    const auto tp = detail::make_tonemap_msaa_params(
        this, device_, pipeline_cache_, post_sampler_, scene_format(), msaa_color_.image, msaa_color_.view, hdr_.image,
        hdr_.view, lum_adapt_[1].view, aw, ah, uint32_t(samples_), slot_, p.auto_exposure, x, p.hable, p.white,
        p.exposure, p.exp_keys, p.exp_ev);
    if (!detail::record_tonemap_msaa_resolve(this, cmd, tp)) mark(cmd, "tm_msaa_err");
  };
  if (resolve_pass1 && tm_msaa) tm_resolve();
  if (lazy_memory_supported_) mark(cmd, "scene");

  {
    const auto read_stages = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    if (can_msaa_depth_resolve) {
      image_barrier(cmd, depth_resolved_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, depth_stages | color_stage,
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | color_write, read_stages | depth_stages,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    } else if (!msaa) {
      image_barrier(cmd, depth_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, depth_stages,
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, read_stages | depth_stages,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    } else if (depth_resolved_.image) {
      const VkClearDepthStencilValue far_v{options_.reverse_z ? 0.0f : 1.0f, 0};
      const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
      vkCmdClearDepthStencilImage(cmd, depth_resolved_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &far_v, 1, &rng);
      image_barrier(cmd, depth_resolved_.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT, read_stages, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
    if (need_hiz) {
      scene_.build_hiz(cmd, depth_res_view, rw, rh, options_.reverse_z);
      mark(cmd, "hiz_build");
    }
  }

  if (two_pass) {
    if (gmem_msaa_resolve) {
      image_barrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, color_stage, color_write, color_stage,
                    VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | color_write);
      color.imageView = hdr_.view;
      color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      color.resolveMode = VK_RESOLVE_MODE_NONE;
      color.resolveImageView = VK_NULL_HANDLE;
      depth.imageView = depth_resolved_.view;
      depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
      depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      depth.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
      depth.resolveMode = VK_RESOLVE_MODE_NONE;
      depth.resolveImageView = VK_NULL_HANDLE;
    } else if (!msaa) {
      color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      depth.imageView = depth_.view;
      depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
      depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      depth.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
      depth.resolveMode = VK_RESOLVE_MODE_NONE;
      depth.resolveImageView = VK_NULL_HANDLE;
    } else {
      color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      color.storeOp = tm_msaa ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
      color.resolveMode = tm_msaa ? VK_RESOLVE_MODE_NONE : VK_RESOLVE_MODE_AVERAGE_BIT;
      color.resolveImageView = tm_msaa ? VK_NULL_HANDLE : hdr_.view;
      color.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      depth.storeOp = depth_readable_ ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
      depth.resolveMode = VK_RESOLVE_MODE_NONE;
      depth.resolveImageView = VK_NULL_HANDLE;
    }
    const bool tight_particle_area = gmem_msaa_resolve || !msaa;
    rendering.renderArea = tight_particle_area ? particle_area : VkRect2D{{0, 0}, {aw, ah}};
    vkCmdBeginRendering(cmd, &rendering);
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, tight_particle_area ? &particle_area : &scissor);
    set_vrs(1, 1);
    scene_.draw_particles(cmd);
    vkCmdEndRendering(cmd);
    if (!gmem_msaa_resolve && tm_msaa) tm_resolve();
    mark(cmd, "particles");
  }
  const bool rt_active = (active_rt_mode() != rt::RtMode::kOff) && bool(scene_.record_rt);
  if (!rt_active) {
    detail::record_xb1_rainbow(this, cmd, device_, pipeline_cache_, post_depth_sampler_, scene_format(), hdr_.image,
                               hdr_.view, depth_res_view, aw, ah, slot_, options_.reverse_z, cam_near_);
    image_barrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, color_stage, color_write, hdr_rd,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    record_ssao(cmd);
    record_sscs(cmd);
    record_ssr(cmd);
    record_volumetric(cmd);
  }
  const bool vel_on = graphics_.velocity_blur != modern::VelocityBlur::kOff;
  const bool need_mblur_tiles = options_.post.motion_blur && vel_on && mblur_tile_.view && mblur_neighbor_.view &&
                                graphics_.velocity_blur != modern::VelocityBlur::kRetail;
  const bool need_motion = active_upscaler().temporal || active_frame_gen() == modern::FrameGen::kMetalFx || vel_on ||
                           rt_active || (inspector_active_ && inspector_view_ == InspectorView::kMotion);
  if (need_motion && motion_vec_.view != VK_NULL_HANDLE)
    record_motion_vectors(cmd);
  else
    transition_idle_once(cmd, motion_vec_.image, motion_vec_.view, rw, rh, true);
  if (rt_active) {
    image_barrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_IMAGE_LAYOUT_GENERAL, color_stage, color_write, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                  VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    const VkImageView mv = motion_vec_.view ? motion_vec_.view : vel_zero_.view;
    scene_.record_rt(cmd, hdr_.image, hdr_.view, depth_res_view, mv, rw, rh);
    image_barrier(cmd, hdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                  VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, hdr_rd, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  }
  if (need_mblur_tiles) {
    record_mblur_tiles(cmd);
  } else
    transition_idle_once(cmd, mblur_neighbor_.image, mblur_neighbor_.view, rw, rh, false);

  image_barrier(cmd, scene_sdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
                color_stage, color_write);
  record_post(cmd, scene_sdr_.view, post_final_sdr_, 0.0f);
  image_barrier(cmd, scene_sdr_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, color_stage, color_write,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  record_virtual_mirror_motion_mask(cmd);

  out.cur_img = scene_sdr_.image;
  out.cur_up_set = upscale_set_scene_;
  out.cur_is_fxaa = false;
  const bool need_fxaa_world = modern::aa_uses_world_post(graphics_.aa) && fxaa_pipe_ != VK_NULL_HANDLE;
  if (need_fxaa_world && scene_fxaa_.view != VK_NULL_HANDLE) {
    record_fxaa(cmd, fxaa_set_scene_, scene_fxaa_.image, scene_fxaa_.view, rw, rh);
    out.cur_img = scene_fxaa_.image;
    out.cur_up_set = upscale_set_fxaa_;
    out.cur_is_fxaa = true;
  }
  if (inspector_active_ && inspector_dst != VK_NULL_HANDLE) {
    record_inspector_preview(cmd, inspector_dst);
  }
  if (prep_upscale_tmp && upscale_tmp_.image != VK_NULL_HANDLE) {
    image_barrier(cmd, upscale_tmp_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_NONE,
                  VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT);
  }
  if (prep_fg_interp && fg_interp_color_.image != VK_NULL_HANDLE) {
    image_barrier(cmd, fg_interp_color_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_NONE,
                  VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT);
  }
}

void Renderer::record_scene_post_metalfx(VkCommandBuffer cmd, VkImage final_image, VkImageView final_view,
                                         VkImageLayout final_layout, const MetalFxPreState& pre, bool use_upscale_tmp,
                                         bool use_fg_interp, VkBuffer capture_dst, bool capture_before_ui,
                                         VkFormat final_format) {
  if (final_format == VK_FORMAT_UNDEFINED) final_format = color_format_;
  const auto color_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  const auto color_write = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
  const uint32_t rw = render_width();
  const uint32_t rh = render_height();
  const bool need_hdr_stage = (hdr_mode_ != modern::HdrMode::kOff) || graphics_.hdr_compare || (hdr_pattern_ != 0);
  const bool need_fxaa_all = (graphics_.aa == modern::AaMode::kFxaaAll) && fxaa_pipe_ != VK_NULL_HANDLE;
  const bool direct_to_final = !need_fxaa_all && !need_hdr_stage;
  const float sharp = graphics_.sharpening / 100.0f;

  auto draw_sampled_fullscreen = [&](VkDescriptorSet src_set, uint32_t sw, uint32_t sh, VkImage dst_img,
                                     VkImageView dst_view, float mode, VkPipeline pipe, bool leave_color_att) {
    image_barrier(cmd, dst_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  leave_color_att ? color_stage : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_NONE,
                  color_stage, color_write);
    VkRenderingAttachmentInfo col{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    col.imageView = dst_view;
    col.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    col.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    col.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo rend{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rend.renderArea = {{0, 0}, {target_width_, target_height_}};
    rend.layerCount = 1;
    rend.colorAttachmentCount = 1;
    rend.pColorAttachments = &col;
    vkCmdBeginRendering(cmd, &rend);
    VkViewport vp{0, 0, float(target_width_), float(target_height_), 0.0f, 1.0f};
    VkRect2D sc{{0, 0}, {target_width_, target_height_}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, upscale_layout_, 0, 1, &src_set, 0, nullptr);
    struct {
      float src_size[4], dst_size[4], params[4];
    } pc = {{float(sw), float(sh), 1.0f / float(std::max(1u, sw)), 1.0f / float(std::max(1u, sh))},
            {float(target_width_), float(target_height_), 1.0f / float(std::max(1u, target_width_)),
             1.0f / float(std::max(1u, target_height_))},
            {mode, sharp, 0.0f, 0.0f}};
    vkCmdPushConstants(cmd, upscale_layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    if (!leave_color_att) {
      image_barrier(cmd, dst_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, color_stage, color_write,
                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
  };

  auto emit_overlays = [&](VkImage dst_img, VkImageLayout& dst_layout, VkPipelineStageFlags2& dst_stage,
                           VkAccessFlags2& dst_access) {
    if (!overlay_staged_) return;
    const VkPipelineStageFlags2 xfer_stage = VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_BLIT_BIT;
    image_barrier(cmd, dst_img, VK_IMAGE_ASPECT_COLOR_BIT, dst_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, dst_stage,
                  dst_access, xfer_stage, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy regions[kOverlayLayers]{};
    uint32_t copy_count = 0;
    auto flush_copies = [&]() {
      if (copy_count > 0) {
        vkCmdCopyBufferToImage(cmd, slot().overlay.buffer, dst_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, copy_count,
                               regions);
        copy_count = 0;
      }
    };
    for (int li = 0; li < kOverlayLayers; ++li) {
      auto& l = overlays_[li];
      if (!l.staged) continue;
      if (!l.scaled) {
        VkBufferImageCopy& region = regions[copy_count++];
        region.bufferOffset = slot().overlay_off[li];
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset = {l.at.x, l.at.y, 0};
        region.imageExtent = {l.width, l.height, 1};
        continue;
      }
      flush_copies();
      if (l.gpu_img.image == VK_NULL_HANDLE) continue;
      if (l.upload_needed) {
        const VkPipelineStageFlags2 prev_stage = l.gpu_layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
                                                     ? VK_PIPELINE_STAGE_2_BLIT_BIT
                                                     : VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        const VkAccessFlags2 prev_access =
            l.gpu_layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL ? VK_ACCESS_2_TRANSFER_READ_BIT : VK_ACCESS_2_NONE;
        image_barrier(cmd, l.gpu_img.image, VK_IMAGE_ASPECT_COLOR_BIT, l.gpu_layout,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, prev_stage, prev_access, VK_PIPELINE_STAGE_2_COPY_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkBufferImageCopy region{};
        region.bufferOffset = l.offset;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset = {0, 0, 0};
        region.imageExtent = {l.width, l.height, 1};
        vkCmdCopyBufferToImage(cmd, slot().overlay.buffer, l.gpu_img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                               &region);
        image_barrier(cmd, l.gpu_img.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        l.gpu_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        l.gpu_ver = l.version;
        l.upload_needed = false;
      }
      if (l.gpu_layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[0] = {0, 0, 0};
        blit.srcOffsets[1] = {int32_t(l.width), int32_t(l.height), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[0] = {l.at.x, l.at.y, 0};
        blit.dstOffsets[1] = {l.at.x + int32_t(l.dst_w), l.at.y + int32_t(l.dst_h), 1};
        vkCmdBlitImage(cmd, l.gpu_img.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst_img,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
      }
    }
    flush_copies();
    dst_layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    dst_stage = xfer_stage;
    dst_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  };

  if (use_fg_interp && fg_interp_color_.image != VK_NULL_HANDLE) {
    image_barrier(cmd, fg_interp_color_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                  VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  } else if (use_upscale_tmp && upscale_tmp_.image != VK_NULL_HANDLE) {
    image_barrier(cmd, upscale_tmp_.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                  VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  }

  VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
  VkPipelineStageFlags2 last_stage = color_stage;
  VkAccessFlags2 last_access = VK_ACCESS_2_NONE;

  auto record_capture_copy = [&]() {
    image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, last_stage,
                  last_access, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {target_width_, target_height_, 1};
    vkCmdCopyImageToBuffer(cmd, final_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, capture_dst, 1, &copy);
    VkMemoryBarrier2 host{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    host.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &host;
    vkCmdPipelineBarrier2(cmd, &dependency);
    layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    last_stage = VK_PIPELINE_STAGE_2_COPY_BIT;
    last_access = VK_ACCESS_2_TRANSFER_READ_BIT;
  };

  auto emit_upscaled_to = [&](VkImage dst_img, VkImageView dst_view, VkPipeline pipe, bool leave_color_att) {
    if (use_fg_interp && upscale_set_fg_) {
      const uint32_t fg_w = fg_width_ ? fg_width_ : rw;
      const uint32_t fg_h = fg_height_ ? fg_height_ : rh;
      // When Frame Gen interpolated MetalFX's already-upscaled output (upscale_tmp_),
      // match the real frame's sharpening (mode 0.0f) to eliminate 60 Hz sharpness flicker.
      const bool fg_already_upscaled = use_upscale_tmp && fg_w == target_width_ && fg_h == target_height_;
      const float fg_mode = (!fg_already_upscaled && sharp > 0.0f) ? 1.0f : 0.0f;
      draw_sampled_fullscreen(upscale_set_fg_, fg_w, fg_h, dst_img, dst_view, fg_mode, pipe, leave_color_att);
      mark(cmd, "metalfx_fg");
    } else if (use_upscale_tmp && upscale_set_tmp_) {
      // MetalFX Spatial/Temporal already sharpens internally; do not stack AMD RCAS
      // on top (double-sharpening amplifies high-frequency noise on roads & foliage).
      draw_sampled_fullscreen(upscale_set_tmp_, target_width_, target_height_, dst_img, dst_view, 0.0f, pipe,
                              leave_color_att);
      mark(cmd, "metalfx");
    } else {
      record_upscale(cmd, pre.cur_img, pre.cur_up_set, pre.cur_is_fxaa, rw, rh, dst_img, dst_view, target_width_,
                     target_height_, pipe, leave_color_att);
    }
  };

  if (direct_to_final) {
    const VkPipeline up_pipe =
        (final_format == color_format_ && upscale_pipe_swap_) ? upscale_pipe_swap_ : upscale_pipe_;
    const bool can_inline_ui = !use_fg_interp && !use_upscale_tmp && !overlay_staged_ && !ui4_pending(this) &&
                               !(capture_dst != VK_NULL_HANDLE && capture_before_ui);
    if (can_inline_ui) {
      VkPipeline inline_ui_pipe = ui_pipeline_;
      float ui_xform[4] = {};
      const bool draw_inline_ui = prepare_ui_draw(cmd, inline_ui_pipe, target_width_, target_height_, ui_xform);
      record_upscale(cmd, pre.cur_img, pre.cur_up_set, pre.cur_is_fxaa, rw, rh, final_image, final_view, target_width_,
                     target_height_, up_pipe, true, draw_inline_ui ? inline_ui_pipe : VK_NULL_HANDLE,
                     draw_inline_ui ? ui_xform : nullptr);
      layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      last_stage = color_stage;
      last_access = color_write;
      if (capture_dst != VK_NULL_HANDLE && !capture_before_ui) record_capture_copy();
    } else {
      emit_upscaled_to(final_image, final_view, up_pipe, true);
      layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      last_stage = color_stage;
      last_access = color_write;
      if (capture_dst != VK_NULL_HANDLE && capture_before_ui) record_capture_copy();
      emit_overlays(final_image, layout, last_stage, last_access);
      record_ui(cmd, final_image, final_view, layout, last_stage, last_access, ui_pipeline_, target_width_,
                target_height_);
      if (capture_dst != VK_NULL_HANDLE && !capture_before_ui) record_capture_copy();
    }
  } else {
    emit_upscaled_to(stand_in_.image, stand_in_.view, upscale_pipe_, false);
    VkImageLayout si_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkPipelineStageFlags2 si_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    VkAccessFlags2 si_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;

    auto resolve_standin_to_final = [&]() {
      VkDescriptorSet hdr_set = hdr_set_standin_;
      VkImage src_img = stand_in_.image;
      if (need_fxaa_all) {
        if (si_layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
          image_barrier(cmd, stand_in_.image, VK_IMAGE_ASPECT_COLOR_BIT, si_layout,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, si_stage, si_access,
                        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        }
        record_fxaa(cmd, fxaa_set_standin_, stand_in_fxaa_.image, stand_in_fxaa_.view, target_width_, target_height_);
        hdr_set = hdr_set_fxaa_;
        src_img = stand_in_fxaa_.image;
        si_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        si_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        si_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
      }
      if (need_hdr_stage) {
        if (si_layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
          image_barrier(cmd, src_img, VK_IMAGE_ASPECT_COLOR_BIT, si_layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        si_stage, si_access, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                        VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        }
        image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      last_stage, last_access, color_stage, color_write);
        record_hdr_output(cmd, hdr_set, final_image, final_view, final_format, target_width_, target_height_);
        layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        last_stage = color_stage;
        last_access = color_write;
      } else {
        image_barrier(cmd, src_img, VK_IMAGE_ASPECT_COLOR_BIT, si_layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      si_stage, si_access, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      last_stage, last_access, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[1] = {int32_t(target_width_), int32_t(target_height_), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[1] = {int32_t(target_width_), int32_t(target_height_), 1};
        vkCmdBlitImage(cmd, src_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, final_image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
        layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        last_stage = VK_PIPELINE_STAGE_2_BLIT_BIT;
        last_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        si_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        si_stage = VK_PIPELINE_STAGE_2_BLIT_BIT;
        si_access = VK_ACCESS_2_TRANSFER_READ_BIT;
      }
    };

    if (capture_dst != VK_NULL_HANDLE && capture_before_ui) {
      resolve_standin_to_final();
      record_capture_copy();
    }
    emit_overlays(stand_in_.image, si_layout, si_stage, si_access);
    record_ui(cmd, stand_in_.image, stand_in_.view, si_layout, si_stage, si_access, ui_pipeline_sdr_, target_width_,
              target_height_);
    resolve_standin_to_final();
    if (capture_dst != VK_NULL_HANDLE && !capture_before_ui) record_capture_copy();
  }

  if (final_layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
    if (layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
      image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, final_layout, last_stage, last_access,
                    VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    }
  } else {
    image_barrier(cmd, final_image, VK_IMAGE_ASPECT_COLOR_BIT, layout, final_layout, last_stage, last_access,
                  VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE);
  }
}

}  // namespace carview
