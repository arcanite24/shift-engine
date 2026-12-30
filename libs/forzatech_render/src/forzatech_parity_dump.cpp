// Deterministic runtime parity manifest & depth buffer readback for shift_forzatech_render.
#include "forzatech_parity_dump.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#include "borrowed_renderer.h"
#include "forzatech_context_internal.h"
#include "forzatech_parity_format.h"
#include "render/nextgen_frame_sync.h"
#include "render/weather_state.h"
#include "renderer_internal.h"
#include "showroom.h"

namespace carview {

bool BorrowedVulkanBridge::readback_resolved_depth(Renderer& r, uint32_t& out_w, uint32_t& out_h,
                                                   std::vector<float>& out_raw_depth, std::string& error) {
  out_w = 0u;
  out_h = 0u;
  out_raw_depth.clear();
  if (!r.device_ || !r.allocator_ || !r.pool_ || !r.queue_) {
    error = "renderer Vulkan device is not initialized";
    return false;
  }
  const bool use_resolved = (r.depth_resolved_.image != VK_NULL_HANDLE) && r.depth_resolved_inited_;
  const VkImage src_img = use_resolved ? r.depth_resolved_.image : r.depth_.image;
  if (src_img == VK_NULL_HANDLE || r.render_width_ == 0u || r.render_height_ == 0u) {
    error = "no resolved depth buffer available";
    return false;
  }
  if (!use_resolved && r.samples_ != VK_SAMPLE_COUNT_1_BIT) {
    error = "depth buffer is multisampled without resolved target";
    return false;
  }
  const uint32_t w = r.render_width_;
  const uint32_t h = r.render_height_;
  const VkDeviceSize byte_count = VkDeviceSize(w) * VkDeviceSize(h) * sizeof(float);

  Renderer::Buffer staging{};
  if (!r.create_buffer(byte_count, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, staging)) {
    error = "failed to create depth readback staging buffer";
    return false;
  }

  r.wait_idle();
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = r.pool_;
  ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount = 1u;
  if (vkAllocateCommandBuffers(r.device_, &ai, &cmd) != VK_SUCCESS) {
    r.destroy_buffer(staging);
    error = "vkAllocateCommandBuffers failed for depth readback";
    return false;
  }

  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &bi);

  const VkImageLayout orig_layout =
      use_resolved ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
  VkImageMemoryBarrier2 to_src{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  to_src.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  to_src.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
  to_src.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  to_src.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
  to_src.oldLayout = orig_layout;
  to_src.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  to_src.srcQueueFamilyIndex = to_src.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  to_src.image = src_img;
  to_src.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo dep0{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep0.imageMemoryBarrierCount = 1u;
  dep0.pImageMemoryBarriers = &to_src;
  vkCmdPipelineBarrier2(cmd, &dep0);

  VkBufferImageCopy region{};
  region.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0u, 0u, 1u};
  region.imageExtent = {w, h, 1u};
  vkCmdCopyImageToBuffer(cmd, src_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging.buffer, 1u, &region);

  VkImageMemoryBarrier2 to_orig = to_src;
  to_orig.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  to_orig.srcAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
  to_orig.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  to_orig.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
  to_orig.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  to_orig.newLayout = orig_layout;
  VkDependencyInfo dep1{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep1.imageMemoryBarrierCount = 1u;
  dep1.pImageMemoryBarriers = &to_orig;
  vkCmdPipelineBarrier2(cmd, &dep1);
  vkEndCommandBuffer(cmd);

  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount = 1u;
  submit.pCommandBuffers = &cmd;
  {
    ScopedQueueLock qlock(&r, /*is_transfer=*/false, r.queue_mutex_);
    const VkResult sr = vkQueueSubmit(r.queue_, 1u, &submit, VK_NULL_HANDLE);
    if (sr == VK_SUCCESS) vkQueueWaitIdle(r.queue_);
    if (sr != VK_SUCCESS) {
      vkFreeCommandBuffers(r.device_, r.pool_, 1u, &cmd);
      r.destroy_buffer(staging);
      error = "vkQueueSubmit failed for depth readback";
      return false;
    }
  }
  vkFreeCommandBuffers(r.device_, r.pool_, 1u, &cmd);

  void* mapped = nullptr;
  if (vmaMapMemory(r.allocator_, staging.allocation, &mapped) != VK_SUCCESS || !mapped) {
    r.destroy_buffer(staging);
    error = "vmaMapMemory failed for depth readback";
    return false;
  }
  out_raw_depth.resize(size_t(w) * size_t(h));
  std::memcpy(out_raw_depth.data(), mapped, size_t(byte_count));
  vmaUnmapMemory(r.allocator_, staging.allocation);
  r.destroy_buffer(staging);
  out_w = w;
  out_h = h;
  return true;
}

void BorrowedVulkanBridge::get_shadow_config(const Renderer& r, uint32_t& out_size, uint32_t& out_cascades) {
  out_size = r.options_.shadow.size;
  out_cascades = r.options_.shadow.cascades;
}

}  // namespace carview

namespace shift::forzatech_render {

namespace {

void collect_fog_c241_and_dynamic_lists(const ShiftRenderContext& ctx, ParityManifestInput& in) {
  const auto& pm = ctx.last_parity_meta;
  // Emit retail Xenos VS c241 (FogConsts): [fog_start, 0, 0, fog_density*0.01] for FH1/FH2
  // or [fog_start, fog_linear_slope, fog_linear_min, fog_linear_max] for FM3 linear fog.
  if (pm.has_auth_fog_c241 != 0u && ctx.tod_state.auth_lighting_active) {
    std::memcpy(in.fog_params, pm.auth_fog_c241, sizeof(in.fog_params));
  } else if (ctx.tod_state.fog_linear_mode) {
    in.fog_params[0] = ctx.tod_state.fog_start;
    in.fog_params[1] = ctx.tod_state.fog_linear_slope;
    in.fog_params[2] = ctx.tod_state.fog_linear_min;
    in.fog_params[3] = ctx.tod_state.fog_linear_max;
  } else {
    in.fog_params[0] = ctx.tod_state.fog_start;
    in.fog_params[1] = 0.0f;
    in.fog_params[2] = 0.0f;
    in.fog_params[3] = std::max(ctx.tod_state.fog_density, 0.0f) * 0.01f;
  }

  in.cars.reserve(pm.cars.size());
  for (const auto& cs : pm.cars) {
    ParityCarEntry ce{};
    ce.stable_id = cs.stable_id;
    ce.car_id = cs.car_id;
    ce.pos[0] = cs.pos[0];
    ce.pos[1] = cs.pos[1];
    ce.pos[2] = cs.pos[2];
    ce.speed_mps = cs.speed_mps;
    ce.asset_loaded = (ctx.car_asset_by_stable_id.find(cs.stable_id) != ctx.car_asset_by_stable_id.end());
    in.cars.push_back(ce);
  }
  in.particle_emitters.reserve(pm.particle_emitters.size());
  for (const auto& em : pm.particle_emitters) {
    ParityParticleEmitterEntry pe{};
    pe.effect_name = em.effect_name;
    pe.particle_count = em.particle_count;
    pe.local_space = em.local_space;
    pe.pos[0] = em.pos[0];
    pe.pos[1] = em.pos[1];
    pe.pos[2] = em.pos[2];
    in.particle_emitters.push_back(std::move(pe));
  }
  in.hud_blip_count = pm.hud_blip_count;
  in.minimap_ai_blips.reserve(pm.minimap_ai_blips.size());
  for (const auto& bl : pm.minimap_ai_blips) {
    ParityMinimapBlipEntry mb{};
    mb.kind = bl.kind;
    mb.world_x = bl.world_x;
    mb.world_z = bl.world_z;
    mb.label = bl.label;
    in.minimap_ai_blips.push_back(std::move(mb));
  }
  in.world_markers.reserve(pm.world_markers.size());
  for (const auto& wm : pm.world_markers) {
    ParityWorldMarkerEntry me{};
    me.kind = wm.kind;
    me.poi_icon_id = wm.poi_icon_id;
    me.is_active = wm.is_active != 0u;
    me.is_completed = wm.is_completed != 0u;
    me.color_rgba = wm.color_rgba;
    me.stem_height_m = wm.stem_height_m;
    me.pos[0] = wm.pos[0];
    me.pos[1] = wm.pos[1];
    me.pos[2] = wm.pos[2];
    in.world_markers.push_back(me);
  }
}

void copy_nextgen_manifest_fields(const carview::modern::NextGenGraphicsSettings& ng, const carview::Showroom* sr,
                                  ParityManifestInput& in) {
  in.nextgen_feature_mask = ng.feature_mask();
  in.nextgen_weather_quality = static_cast<uint8_t>(ng.weather);
  in.nextgen_weather_preset = static_cast<uint8_t>(ng.weather_preset);
  in.nextgen_atmosphere_quality = static_cast<uint8_t>(ng.atmosphere);
  in.nextgen_cloud_shadows = static_cast<uint8_t>(ng.cloud_shadows);
  in.nextgen_pbr_ibl_quality = static_cast<uint8_t>(ng.pbr_ibl);
  in.nextgen_foliage_quality = static_cast<uint8_t>(ng.foliage);
  in.nextgen_hdr_aa_mode = static_cast<uint8_t>(ng.hdr_aa);
  in.nextgen_bloom_grading_mode = static_cast<uint8_t>(ng.bloom_grading);
  in.nextgen_headlight_shadows = static_cast<uint8_t>(ng.headlight_shadows);
  in.nextgen_water_quality = static_cast<uint8_t>(ng.water);
  in.nextgen_wetness_override = ng.wetness_override;
  if (ng.any_active()) {
    carview::ShowroomFrame tmp{};
    const bool has_stepped = sr && (carview::modern::query_nextgen_weather_step_count(sr) > 0u);
    const carview::NextGenWeatherRuntime wrt =
        has_stepped ? carview::modern::query_nextgen_weather_for(sr) : carview::NextGenWeatherRuntime{};
    carview::pack_nextgen_frame_uniforms(tmp, ng, has_stepped ? &wrt : nullptr);
    std::memcpy(in.nextgen_weather_state, tmp.nextgen_weather, sizeof(in.nextgen_weather_state));
    std::memcpy(in.nextgen_weather_state2, tmp.nextgen_weather2, sizeof(in.nextgen_weather_state2));
  } else if (sr) {
    const auto& sf = sr->frame();
    std::memcpy(in.nextgen_weather_state, sf.nextgen_weather, sizeof(in.nextgen_weather_state));
    std::memcpy(in.nextgen_weather_state2, sf.nextgen_weather2, sizeof(in.nextgen_weather_state2));
  }
}

ParityManifestInput collect_manifest_input(const ShiftRenderContext& ctx) {
  ParityManifestInput in{};
  const auto& g = ctx.renderer.graphics_settings();
  const auto* sr = ctx.scene ? ctx.scene->showroom() : nullptr;
  const auto ws = sr ? sr->world_draw_stats() : carview::Showroom::WorldDrawStats{};
  const auto wt = sr ? sr->world_texture_stats() : carview::Showroom::WorldTextureStats{};
  const auto& pm = ctx.last_parity_meta;

  in.world_name = ctx.active_world_name;
  in.device_name = ctx.renderer.device_name();
  in.render_w = ctx.renderer.render_width();
  in.render_h = ctx.renderer.render_height();
  in.output_w = ctx.renderer.target_width();
  in.output_h = ctx.renderer.target_height();
  in.msaa = ctx.renderer.samples();
  in.quality_preset = pm.quality_preset;
  carview::BorrowedVulkanBridge::get_shadow_config(ctx.renderer, in.shadow_size, in.shadow_cascades);
  in.rt_mode = static_cast<uint32_t>(ctx.renderer.active_rt_mode());
  in.tonemapper = static_cast<uint32_t>(g.tonemapper);
  in.anisotropy = g.anisotropy;
  in.vrs_active = ctx.renderer.vrs_active();
  in.ssao_active = (g.ssao != carview::modern::SsaoQuality::kOff);
  in.ssr_active = (g.ssr != carview::modern::SsrQuality::kOff);
  in.contact_shadows = (g.contact_shadows != carview::modern::ContactShadows::kOff);
  in.vol_fog = (g.volumetric_fog != carview::modern::VolumetricFog::kOff);
  in.hex_tiling = g.hex_tiling;
  in.max_lod = g.max_lod;
  in.reverse_z = ctx.renderer.reverse_z();
  in.showroom_mode = ctx.showroom_mode;
  in.streaming_active = ctx.scene && ctx.scene->is_async_world_streaming();

  std::memcpy(in.view_proj_d, pm.view_proj_d, sizeof(in.view_proj_d));
  std::memcpy(in.eye_d, pm.eye_d, sizeof(in.eye_d));
  if (sr) {
    in.world_origin[0] = sr->world_origin_x();
    in.world_origin[1] = sr->world_origin_z();
    const auto& sf = sr->frame();
    std::memcpy(in.world_fade, sf.world_fade, sizeof(in.world_fade));
    std::memcpy(in.sun_color, sf.sun_color, sizeof(in.sun_color));
    std::memcpy(in.sky_color, sf.sky_color, sizeof(in.sky_color));
    std::memcpy(in.ground_color, sf.ground_color, sizeof(in.ground_color));
    std::memcpy(in.amb_color, sf.ambient_color, sizeof(in.amb_color));
    std::memcpy(in.fog_color, sf.fog_color, sizeof(in.fog_color));
    std::memcpy(in.fog_scatter, sf.fog_scatter, sizeof(in.fog_scatter));
    std::memcpy(in.fog_scatter_range, sf.fog_scatter_range, sizeof(in.fog_scatter_range));
    std::memcpy(in.emissive_switch, sf.emissive_switch, sizeof(in.emissive_switch));
    std::memcpy(in.track_lightmap_params, sf.track_lightmap_params, sizeof(in.track_lightmap_params));
    std::memcpy(in.sh_l1_r, sf.sh_l1_r, sizeof(in.sh_l1_r));
    std::memcpy(in.sh_l1_g, sf.sh_l1_g, sizeof(in.sh_l1_g));
    std::memcpy(in.sh_l1_b, sf.sh_l1_b, sizeof(in.sh_l1_b));
  }
  const auto& sdir =
      (ctx.has_tod || ctx.tod_state.auth_lighting_active) ? ctx.tod_state.sun_dir : ctx.sky_sample.sun_direction;
  in.sun_dir[0] = sdir[0];
  in.sun_dir[1] = sdir[1];
  in.sun_dir[2] = sdir[2];
  in.near_plane = pm.near_plane;
  in.far_plane = pm.far_plane;
  in.proj00 = pm.proj00;
  in.proj11 = pm.proj11;
  in.adapted_luminance = ctx.lum.last_luminance;
  in.tod_hours = ctx.last_tod_hours;
  in.lut_zone_id = ctx.last_lut_zone;
  in.frame_flags = pm.frame_flags;
  in.track_id = pm.track_id;
  in.game_mode = pm.game_mode;
  in.camera_mode = pm.camera_mode;
  in.world_chunks = ctx.scene ? static_cast<uint32_t>(ctx.scene->world_chunk_count()) : 0u;
  in.resident_draws = sr ? sr->gpu_resident_draws() : 0u;
  in.draws_drawn = static_cast<uint32_t>(ws.drawn);
  in.draws_culled = static_cast<uint32_t>(ws.culled);
  in.hiz_culled = sr ? sr->gpu_hiz_culled() : 0u;
  in.trees_drawn = sr ? sr->gpu_trees_drawn() : 0u;
  in.shadow_draws = sr ? static_cast<uint32_t>(sr->shadow_draw_count()) : 0u;
  in.world_triangles = static_cast<uint32_t>(ws.indices / 3u);
  in.world_tex_count = static_cast<uint32_t>(wt.resident_count);
  in.upload_queue_pending = sr ? static_cast<uint32_t>(sr->deferred_upload_queue_size()) : 0u;
  in.placeholder_white_draws = static_cast<uint32_t>(ws.white);
  in.layer_fallback_draws = static_cast<uint32_t>(ws.layer_fallback);
  const bool auth_crowds = (pm.frame_flags & SHIFT_FRAME_FLAG_AUTH_CROWDS) != 0u;
  in.visible_crowd_spectators = ctx.scene ? static_cast<uint32_t>(ctx.scene->crowd_spectator_count()) : 0u;
  in.reconciled_crowd_spectators = auth_crowds ? ctx.world_life.reconciled_crowd_count() : in.visible_crowd_spectators;
  in.crowd_spectators = auth_crowds ? in.reconciled_crowd_spectators : in.visible_crowd_spectators;
  in.live_particles = ctx.world_life.live_particle_count();
  in.particle_unresolved_effects = ctx.world_life.particle_unresolved_effects();
  in.particle_rejected_count = ctx.world_life.particle_rejected_count();
  in.particle_expired_count = ctx.world_life.particle_expired_count();
  in.particle_unresolved_names = ctx.world_life.particle_unresolved_names();
  in.skid_segments = ctx.world_life.skid_segment_count();
  in.active_debris = ctx.world_life.active_debris_count();
  in.broken_props = ctx.world_life.broken_prop_count();
  in.anim_object_count = pm.anim_object_count;
  in.hidden_world_oid_count = pm.hidden_world_oid_count;
  in.hidden_world_oids_hash = ctx.last_hidden_world_oids_hash;
  in.hud_enabled = pm.hud_enabled != 0u;
  in.wristband_tier = pm.wristband_tier;
  const auto& ps = ctx.renderer.post_settings();
  in.post_motion_blur = ps.motion_blur;
  in.motion_blur_5tap = ps.motion_blur_per_pixel_5tap;
  in.has_tod = ctx.has_tod;
  in.velocity_blur_mode = static_cast<uint32_t>(g.velocity_blur);
  in.post_fx_flags = pm.post_fx_flags;
  in.motion_blur_strength = ps.motion_blur_strength;
  copy_nextgen_manifest_fields(g.nextgen, sr, in);
  collect_fog_c241_and_dynamic_lists(ctx, in);
  return in;
}

bool write_depth_file(const std::filesystem::path& path, uint32_t w, uint32_t h, const std::vector<float>& meters,
                      std::string& error) {
  std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
  if (!ofs) {
    error = "failed to open depth dump file: " + path.string();
    return false;
  }
  const uint32_t header[4] = {0x44323346u, w, h, 1u};  // "F32D", width, height, linear_meters=1
  ofs.write(reinterpret_cast<const char*>(header), sizeof(header));
  ofs.write(reinterpret_cast<const char*>(meters.data()), static_cast<std::streamsize>(meters.size() * sizeof(float)));
  if (!ofs.good()) {
    error = "failed writing depth dump file: " + path.string();
    return false;
  }
  return true;
}

}  // namespace

void capture_parity_frame_meta(ShiftRenderContext& ctx, const ShiftFrameDesc& frame) {
  auto& pm = ctx.last_parity_meta;
  std::memcpy(pm.view_proj_d, frame.view_proj_d, sizeof(pm.view_proj_d));
  std::memcpy(pm.eye_d, frame.eye_d, sizeof(pm.eye_d));
  pm.near_plane = frame.near_plane > 0.0f ? frame.near_plane : 0.25f;
  pm.far_plane = frame.far_plane > 0.0f ? frame.far_plane : 20000.0f;
  pm.proj00 = frame.proj00;
  pm.proj11 = frame.proj11;
  pm.frame_flags = frame.frame_flags;
  pm.track_id = frame.track_id;
  pm.game_mode = frame.game_mode;
  pm.camera_mode = frame.camera_mode;
  pm.car_count = frame.car_count;
  pm.anim_object_count = frame.animated_object_count;
  pm.guest_crowd_count = frame.crowd_spectator_count;
  pm.guest_particle_count = frame.particle_count;
  pm.guest_particle_emitter_count = frame.particle_emitter_count;
  pm.hidden_world_oid_count = frame.hidden_world_oid_count;
  pm.hud_enabled = (frame.hud && frame.hud->enabled != 0u) ? 1u : 0u;
  pm.wristband_tier = frame.wristband_tier;
  pm.post_fx_flags = frame.post_fx_flags;
  pm.cars.clear();
  if (frame.cars && frame.car_count > 0u) {
    pm.cars.reserve(frame.car_count);
    for (uint32_t i = 0u; i < frame.car_count; ++i) {
      ShiftRenderContext::ParityFrameMeta::CarSnap snap{};
      snap.stable_id = frame.cars[i].stable_id;
      snap.car_id = frame.cars[i].car_id;
      snap.pos[0] = static_cast<float>(frame.cars[i].position[0]);
      snap.pos[1] = static_cast<float>(frame.cars[i].position[1]);
      snap.pos[2] = static_cast<float>(frame.cars[i].position[2]);
      snap.speed_mps = frame.cars[i].speed_mps;
      pm.cars.push_back(snap);
    }
  }
  pm.has_auth_fog_c241 = 0u;
  if (frame.auth_lighting && frame.auth_lighting->valid != 0u) {
    std::memcpy(pm.auth_fog_c241, frame.auth_lighting->fog_consts, sizeof(pm.auth_fog_c241));
    pm.has_auth_fog_c241 = 1u;
  }
  pm.particle_emitters.clear();
  if (frame.particle_emitters && frame.particle_emitter_count > 0u) {
    const uint32_t elim = std::min<uint32_t>(frame.particle_emitter_count, 64u);
    pm.particle_emitters.reserve(elim);
    for (uint32_t i = 0u; i < elim; ++i) {
      const auto& em = frame.particle_emitters[i];
      ShiftRenderContext::ParityFrameMeta::ParticleEmitterSnap snap{};
      const size_t elen = strnlen(em.effect_name, sizeof(em.effect_name));
      snap.effect_name.assign(em.effect_name, elen);
      snap.particle_count = em.particle_count;
      snap.local_space = (em.flags & SHIFT_PARTICLE_EMITTER_LOCAL_SPACE) != 0u;
      snap.pos[0] = double(em.world_mat[12]);
      snap.pos[1] = double(em.world_mat[13]);
      snap.pos[2] = double(em.world_mat[14]);
      if (!snap.local_space && frame.particles && em.particle_count > 0u && em.first_particle < frame.particle_count) {
        const uint32_t pcount = std::min<uint32_t>(em.particle_count, frame.particle_count - em.first_particle);
        double sx = 0.0, sy = 0.0, sz = 0.0;
        for (uint32_t k = 0u; k < pcount; ++k) {
          const auto& pt = frame.particles[em.first_particle + k];
          sx += double(pt.pos[0]);
          sy += double(pt.pos[1]);
          sz += double(pt.pos[2]);
        }
        if (pcount > 0u) {
          snap.pos[0] = sx / double(pcount);
          snap.pos[1] = sy / double(pcount);
          snap.pos[2] = sz / double(pcount);
        }
      }
      pm.particle_emitters.push_back(std::move(snap));
    }
  }
  pm.hud_blip_count = (frame.hud && frame.hud->blips) ? frame.hud->blip_count : 0u;
  pm.minimap_ai_blips.clear();
  if (frame.hud && frame.hud->blips && frame.hud->blip_count > 0u) {
    for (uint32_t i = 0u; i < frame.hud->blip_count && pm.minimap_ai_blips.size() < 32u; ++i) {
      const auto& bl = frame.hud->blips[i];
      if (bl.kind > 2u) continue;
      ShiftRenderContext::ParityFrameMeta::MinimapBlipSnap snap{};
      snap.kind = bl.kind;
      snap.world_x = bl.world_x;
      snap.world_z = bl.world_z;
      const size_t llen = strnlen(bl.label, sizeof(bl.label));
      snap.label.assign(bl.label, llen);
      pm.minimap_ai_blips.push_back(std::move(snap));
    }
  }
  pm.world_markers.clear();
  if (frame.world_markers && frame.world_marker_count > 0u) {
    const uint32_t mlim = std::min<uint32_t>(frame.world_marker_count, 64u);
    pm.world_markers.reserve(mlim);
    for (uint32_t i = 0u; i < mlim; ++i) {
      const auto& wm = frame.world_markers[i];
      ShiftRenderContext::ParityFrameMeta::WorldMarkerSnap snap{};
      snap.kind = wm.kind;
      snap.poi_icon_id = wm.poi_icon_id;
      snap.is_active = wm.is_active;
      snap.is_completed = wm.is_completed;
      snap.color_rgba = wm.color_rgba;
      snap.stem_height_m = wm.stem_height_m;
      snap.pos[0] = wm.pos[0];
      snap.pos[1] = wm.pos[1];
      snap.pos[2] = wm.pos[2];
      pm.world_markers.push_back(snap);
    }
  }
  pm.valid = 1u;
}

}  // namespace shift::forzatech_render

extern "C" {

SHIFT_PARITY_API int32_t shift_render_get_parity_summary(ShiftRenderContext* ctx,
                                                         ShiftParityManifestSummary* out_summary) {
  if (!ctx || !out_summary) return -1;
  *out_summary = {};
  const auto in = shift::forzatech_render::collect_manifest_input(*ctx);
  std::vector<std::string> violations;
  const bool strict_ok = shift::forzatech_render::is_strict_retail_clean(in, violations);
  out_summary->render_w = in.render_w;
  out_summary->render_h = in.render_h;
  out_summary->msaa = in.msaa;
  out_summary->quality_preset = in.quality_preset;
  out_summary->world_chunks = in.world_chunks;
  out_summary->resident_draws = in.resident_draws;
  out_summary->draws_drawn = in.draws_drawn;
  out_summary->draws_culled = in.draws_culled;
  out_summary->trees_drawn = in.trees_drawn;
  out_summary->placeholder_white_draws = in.placeholder_white_draws;
  out_summary->layer_fallback_draws = in.layer_fallback_draws;
  out_summary->upload_queue_pending = in.upload_queue_pending;
  out_summary->loaded_cars = ctx->scene ? static_cast<uint32_t>(ctx->scene->loaded_car_asset_count()) : 0u;
  out_summary->crowd_spectators = in.crowd_spectators;
  out_summary->live_particles = in.live_particles;
  out_summary->skid_segments = in.skid_segments;
  out_summary->active_debris = in.active_debris;
  out_summary->broken_props = in.broken_props;
  out_summary->hidden_world_oid_count = in.hidden_world_oid_count;
  out_summary->hidden_world_oids_hash = in.hidden_world_oids_hash;
  out_summary->adapted_luminance = in.adapted_luminance;
  out_summary->tod_hours = in.tod_hours;
  std::memcpy(out_summary->sun_dir, in.sun_dir, sizeof(out_summary->sun_dir));
  std::memcpy(out_summary->sun_color, in.sun_color, sizeof(out_summary->sun_color));
  std::memcpy(out_summary->amb_color, in.amb_color, sizeof(out_summary->amb_color));
  std::memcpy(out_summary->fog_params, in.fog_params, sizeof(out_summary->fog_params));
  out_summary->emissive_threshold = in.emissive_switch[0];
  out_summary->lightmap_gain = in.fog_scatter_range[2];
  out_summary->lut_zone_id = in.lut_zone_id;
  out_summary->auth_lighting_active = (in.emissive_switch[1] > 0.5f) ? 1u : 0u;
  out_summary->streaming_active = in.streaming_active ? 1u : 0u;
  out_summary->vrs_active = in.vrs_active ? 1u : 0u;
  out_summary->strict_retail_clean = strict_ok ? 1u : 0u;
  return 0;
}

SHIFT_PARITY_API int32_t shift_render_dump_frame_manifest(ShiftRenderContext* ctx, const char* output_dir_utf8,
                                                          uint32_t dump_flags, char* err_buf, size_t err_cap) {
  if (!ctx || !output_dir_utf8 || !*output_dir_utf8) {
    shift::forzatech_render::copy_error_str("invalid argument to shift_render_dump_frame_manifest", err_buf, err_cap);
    return -1;
  }
  std::error_code ec;
  const std::filesystem::path out_dir(output_dir_utf8);
  std::filesystem::create_directories(out_dir, ec);
  if (ec) {
    shift::forzatech_render::copy_error_str("failed to create parity dump dir: " + ec.message(), err_buf, err_cap);
    return -2;
  }

  auto in = shift::forzatech_render::collect_manifest_input(*ctx);
  if ((dump_flags & SHIFT_PARITY_DUMP_DEPTH) != 0u) {
    uint32_t dw = 0u, dh = 0u;
    std::vector<float> raw_depth;
    std::string derr;
    if (carview::BorrowedVulkanBridge::readback_resolved_depth(ctx->renderer, dw, dh, raw_depth, derr)) {
      std::vector<float> meters;
      shift::forzatech_render::linearize_depth_buffer(raw_depth, in.near_plane, in.far_plane, in.reverse_z, meters);
      if (shift::forzatech_render::write_depth_file(out_dir / "native_depth.f32", dw, dh, meters, derr)) {
        in.depth_w = dw;
        in.depth_h = dh;
        in.depth_dumped = true;
      }
    }
  }

  const std::string json = shift::forzatech_render::format_native_manifest_json(in);
  std::ofstream ofs(out_dir / "native_manifest.json", std::ios::binary | std::ios::trunc);
  if (!ofs) {
    shift::forzatech_render::copy_error_str("failed to open native_manifest.json for write", err_buf, err_cap);
    return -3;
  }
  ofs.write(json.data(), static_cast<std::streamsize>(json.size()));
  if (!ofs.good()) {
    shift::forzatech_render::copy_error_str("failed to write native_manifest.json", err_buf, err_cap);
    return -4;
  }
  return 0;
}

}  // extern "C"
