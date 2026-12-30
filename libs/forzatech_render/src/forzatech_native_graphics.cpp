// Granular Native ForzaTech graphics settings application (ABI v6).
#include "forzatech_native_graphics.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "borrowed_renderer.h"
#include "forzatech_context_internal.h"
#include "forzatech_hud.h"
#include "render/world_gpu_pipe_helper.h"
#include "render_modern.h"

namespace shift::forzatech_render {
namespace {

void copy_gfx_error(const std::string& msg, char* buf, size_t cap) {
  if (!buf || cap == 0u) return;
  std::snprintf(buf, cap, "%s", msg.c_str());
}

carview::modern::LodQuality to_lod_quality(uint8_t v) {
  switch (v) {
    case 0u:
      return carview::modern::LodQuality::kLow;
    case 1u:
      return carview::modern::LodQuality::kMedium;
    case 3u:
      return carview::modern::LodQuality::kUltra;
    default:
      return carview::modern::LodQuality::kHigh;
  }
}

carview::modern::SsaoQuality to_ssao(uint8_t v) {
  switch (v) {
    case 1u:
      return carview::modern::SsaoQuality::kLow;
    case 2u:
      return carview::modern::SsaoQuality::kMedium;
    case 3u:
      return carview::modern::SsaoQuality::kHigh;
    case 4u:
      return carview::modern::SsaoQuality::kUltra;
    default:
      return carview::modern::SsaoQuality::kOff;
  }
}

carview::modern::ContactShadows to_contact_shadows(uint8_t v) {
  if (v == 1u) return carview::modern::ContactShadows::kLow;
  if (v == 2u) return carview::modern::ContactShadows::kHigh;
  if (v >= 3u) return carview::modern::ContactShadows::kUltra;
  return carview::modern::ContactShadows::kOff;
}

carview::modern::ShadowPcss to_shadow_pcss(uint8_t v) {
  if (v == 1u) return carview::modern::ShadowPcss::kLow;
  if (v == 2u) return carview::modern::ShadowPcss::kHigh;
  if (v >= 3u) return carview::modern::ShadowPcss::kUltra;
  return carview::modern::ShadowPcss::kOff;
}

carview::modern::SsrQuality to_ssr(uint8_t v) {
  switch (v) {
    case 1u:
      return carview::modern::SsrQuality::kHalf;
    case 2u:
      return carview::modern::SsrQuality::kFull;
    default:
      return carview::modern::SsrQuality::kOff;
  }
}

carview::modern::VolumetricFog to_vol_fog(uint8_t v) {
  switch (v) {
    case 1u:
      return carview::modern::VolumetricFog::kQuarter;
    case 2u:
      return carview::modern::VolumetricFog::kHalf;
    default:
      return carview::modern::VolumetricFog::kOff;
  }
}

carview::modern::VelocityBlur to_vel_blur(uint8_t v) {
  switch (v) {
    case 1u:
      return carview::modern::VelocityBlur::kLow;
    case 2u:
      return carview::modern::VelocityBlur::kHigh;
    case 3u:
      return carview::modern::VelocityBlur::kRetail;
    default:
      return carview::modern::VelocityBlur::kOff;
  }
}

carview::modern::Tonemapper to_tonemapper(uint8_t v) {
  switch (v) {
    case 1u:
      return carview::modern::Tonemapper::kAgX;
    case 2u:
      return carview::modern::Tonemapper::kGtFilmic;
    case 3u:
      return carview::modern::Tonemapper::kPbrNeutral;
    default:
      return carview::modern::Tonemapper::kHable;
  }
}

carview::modern::TextureCap to_tex_cap(uint8_t v) {
  switch (v) {
    case 1u:
      return carview::modern::TextureCap::k1024;
    case 2u:
      return carview::modern::TextureCap::k512;
    case 3u:
      return carview::modern::TextureCap::k256;
    default:
      return carview::modern::TextureCap::kFull;
  }
}

carview::modern::ShadowDistance to_shadow_dist(uint8_t v) {
  switch (v) {
    case 1u:
      return carview::modern::ShadowDistance::kFar;
    case 2u:
      return carview::modern::ShadowDistance::kUltra;
    case 3u:
      return carview::modern::ShadowDistance::kVeryFar;
    case 4u:
      return carview::modern::ShadowDistance::kUltra;
    default:
      return carview::modern::ShadowDistance::kDefault;
  }
}

carview::modern::NextGenGraphicsSettings unpack_requested_nextgen(const ShiftNativeGraphicsDesc& desc) {
  carview::modern::NextGenGraphicsSettings ng{};
  ng.weather = static_cast<carview::modern::WeatherQuality>(desc.weather_quality);
  ng.weather_preset = static_cast<carview::modern::WeatherPreset>(desc.weather_preset);
  ng.wetness_override = desc.wetness_override;
  ng.atmosphere = static_cast<carview::modern::AtmosphereQuality>(desc.atmosphere_quality);
  ng.cloud_shadows = static_cast<carview::modern::CloudShadowsQuality>(desc.cloud_shadows);
  ng.pbr_ibl = static_cast<carview::modern::PbrIblQuality>(desc.pbr_ibl_quality);
  ng.foliage = static_cast<carview::modern::FoliageQuality>(desc.foliage_quality);
  ng.hdr_aa = static_cast<carview::modern::HdrAaMode>(desc.hdr_aa_mode);
  ng.bloom_grading = static_cast<carview::modern::BloomGradingMode>(desc.bloom_grading_mode);
  ng.headlight_shadows = static_cast<carview::modern::HeadlightShadowsQuality>(desc.headlight_shadows);
  ng.water = static_cast<carview::modern::WaterQuality>(desc.water_quality);
  return ng;
}

void apply_granular_overrides(carview::modern::GraphicsSettings& g, const ShiftNativeGraphicsDesc& desc) {
  if (desc.anisotropy > 0.0f) g.anisotropy = std::clamp(desc.anisotropy, 1.0f, 16.0f);
  g.mip_bias = std::clamp(desc.mip_bias, -2.0f, 0.5f);
  g.texture_cap = to_tex_cap(desc.texture_cap);
  g.ssao = to_ssao(desc.ssao);
  g.contact_shadows = to_contact_shadows(desc.contact_shadows);
  g.ssr = to_ssr(desc.ssr);
  g.volumetric_fog = to_vol_fog(desc.volumetric_fog);
  g.shadow_pcss = to_shadow_pcss(desc.shadow_pcss);
  g.shadow_distance = to_shadow_dist(desc.shadow_distance);
  g.velocity_blur = to_vel_blur(desc.velocity_blur);
  g.vrs = (desc.vrs != 0u);
  g.tonemapper = to_tonemapper(desc.tonemapper);
  g.car_detail = (desc.car_detail != 0u);
  g.hex_tiling = (desc.hex_tiling != 0u);
  g.model_lod = to_lod_quality(desc.model_lod);
  g.draw_distance = to_lod_quality(desc.draw_distance);
  g.max_lod = (desc.max_lod != 0u);
  g.rt_bounces = std::clamp(int(desc.rt_bounces ? desc.rt_bounces : 2u), 1, 4);
  g.rt_spp = std::clamp(int(desc.rt_spp ? desc.rt_spp : 1u), 1, 4);
  g.rt_denoise = (desc.rt_denoise != 0u);
}

void apply_nextgen_partial_overrides(carview::modern::GraphicsSettings& g, const ShiftNativeGraphicsDesc& desc) {
  if (desc.anisotropy > 0.0f) g.anisotropy = std::clamp(desc.anisotropy, 1.0f, 16.0f);
  if (std::fabs(desc.mip_bias) > 1e-4f) g.mip_bias = std::clamp(desc.mip_bias, -2.0f, 0.5f);
  if (desc.texture_cap != 0u) g.texture_cap = to_tex_cap(desc.texture_cap);
  if (desc.ssao != 0u) g.ssao = to_ssao(desc.ssao);
  if (desc.contact_shadows != 0u) g.contact_shadows = to_contact_shadows(desc.contact_shadows);
  if (desc.ssr != 0u) g.ssr = to_ssr(desc.ssr);
  if (desc.volumetric_fog != 0u) g.volumetric_fog = to_vol_fog(desc.volumetric_fog);
  if (desc.shadow_pcss != 0u) g.shadow_pcss = to_shadow_pcss(desc.shadow_pcss);
  if (desc.shadow_distance != 0u) g.shadow_distance = to_shadow_dist(desc.shadow_distance);
  if (desc.velocity_blur != 0u && desc.velocity_blur <= 3u) g.velocity_blur = to_vel_blur(desc.velocity_blur);
  if (desc.vrs != 0u) g.vrs = true;
  if (desc.tonemapper != 0u) g.tonemapper = to_tonemapper(desc.tonemapper);
  if (desc.model_lod != 0u) g.model_lod = to_lod_quality(desc.model_lod);
  if (desc.draw_distance != 0u) g.draw_distance = to_lod_quality(desc.draw_distance);
  if (desc.rt_bounces != 0u) g.rt_bounces = std::clamp(int(desc.rt_bounces), 1, 4);
  if (desc.rt_spp != 0u) g.rt_spp = std::clamp(int(desc.rt_spp), 1, 4);
}

void wire_nextgen_hdr_aa(carview::modern::GraphicsSettings& g) {
  if (g.nextgen.hdr_aa == carview::modern::HdrAaMode::kTaaNative) {
    g.aa = carview::modern::AaMode::kTaa;
  } else if (g.nextgen.hdr_aa == carview::modern::HdrAaMode::kUpscalerNativeAa) {
    const bool temporal_up =
        (g.upscaler == carview::modern::Upscaler::kFsr2 || g.upscaler == carview::modern::Upscaler::kFsr3 ||
         g.upscaler == carview::modern::Upscaler::kDlss || g.upscaler == carview::modern::Upscaler::kMetalFxTemporal);
    if (!temporal_up) g.upscaler = carview::modern::Upscaler::kFsr2;
    g.scale = 0;
  }
}

float model_lod_scale_for(const carview::modern::GraphicsSettings& g) {
  if (g.max_lod) return 1.80f;
  switch (g.model_lod) {
    case carview::modern::LodQuality::kLow:
      return 0.65f;
    case carview::modern::LodQuality::kMedium:
      return 0.85f;
    case carview::modern::LodQuality::kUltra:
      return 1.45f;
    default:
      return 1.0f;
  }
}

}  // namespace

void sync_graphics_lod_state(ShiftRenderContext* ctx, bool update_stream_radius) {
  if (!ctx) return;
  const auto& g = ctx->renderer.graphics_settings();
  const auto eff_cap = g.max_lod ? carview::modern::TextureCap::kFull : g.texture_cap;
  if (ctx->scene) {
    if (auto* sr = ctx->scene->showroom()) {
      sr->set_texture_cap(eff_cap);
      sr->set_model_lod_scale(model_lod_scale_for(g));
      sr->set_force_max_lod(g.max_lod);
    }
#ifdef __ANDROID__
    if (g.max_lod || g.draw_distance == carview::modern::LodQuality::kUltra) {
      ctx->scene->set_world_fade(240.0f, 50.0f, 560.0f, 680.0f);
      if (update_stream_radius) ctx->stream_radius_m = 560.0;
    } else if (g.draw_distance == carview::modern::LodQuality::kHigh) {
      ctx->scene->set_world_fade(150.0f, 35.0f, 360.0f, 440.0f);
      if (update_stream_radius) ctx->stream_radius_m = 360.0;
    } else if (g.draw_distance == carview::modern::LodQuality::kMedium) {
      ctx->scene->set_world_fade(100.0f, 25.0f, 240.0f, 300.0f);
      if (update_stream_radius) ctx->stream_radius_m = 250.0;
    } else {
      ctx->scene->set_world_fade(75.0f, 20.0f, 190.0f, 245.0f);
      if (update_stream_radius) ctx->stream_radius_m = 210.0;
    }
#else
    // Calibrated against retail FH2 Anthem/TrackSettings.xml (screenAreaDistances mainScene="350.0"):
    // High matches retail 350 m primary detail range; Ultra/max_lod extends smoothly beyond retail.
    if (g.max_lod || g.draw_distance == carview::modern::LodQuality::kUltra) {
      ctx->scene->set_world_fade(480.0f, 90.0f, 1100.0f, 1320.0f);
      if (update_stream_radius) ctx->stream_radius_m = 950.0;
    } else if (g.draw_distance == carview::modern::LodQuality::kHigh) {
      ctx->scene->set_world_fade(350.0f, 60.0f, 820.0f, 960.0f);
      if (update_stream_radius) ctx->stream_radius_m = 750.0;
    } else if (g.draw_distance == carview::modern::LodQuality::kMedium) {
      ctx->scene->set_world_fade(220.0f, 45.0f, 620.0f, 740.0f);
      if (update_stream_radius) ctx->stream_radius_m = 560.0;
    } else {
      ctx->scene->set_world_fade(140.0f, 30.0f, 440.0f, 540.0f);
      if (update_stream_radius) ctx->stream_radius_m = 420.0;
    }
#endif
  }
#ifdef __ANDROID__
  ctx->car_streamer.set_prefer_lod1(!g.max_lod && g.model_lod < carview::modern::LodQuality::kUltra);
#else
  // Desktop Retail/High/Ultra use full retail LOD0 cars; only Medium/Low prefer LOD1.
  ctx->car_streamer.set_prefer_lod1(!g.max_lod && g.model_lod <= carview::modern::LodQuality::kMedium);
#endif
}

int32_t apply_native_graphics_desc(ShiftRenderContext* ctx, const ShiftNativeGraphicsDesc& desc, char* err_buf,
                                   size_t err_cap) {
  if (!ctx) return -1;
  std::string err;
  auto g = ctx->renderer.graphics_settings();
  auto spec_mask_of = [](const carview::modern::GraphicsSettings& gs) -> uint32_t {
    return ((gs.shadow_pcss != carview::modern::ShadowPcss::kOff) ? 1u : 0u) | (gs.hex_tiling ? 2u : 0u) |
           (gs.car_detail ? 4u : 0u) | ((gs.ssr != carview::modern::SsrQuality::kOff) ? 8u : 0u) |
           (carview::world_gpu_detail::nextgen_world_features_enabled(gs.nextgen) ? 16u : 0u);
  };
  const uint32_t prev_spec_mask = spec_mask_of(g);
  const auto prev_scene_fmt = ctx->renderer.scene_format();
  uint32_t prev_shadow_size = 0u, prev_shadow_cascades = 0u;
  carview::BorrowedVulkanBridge::get_shadow_config(ctx->renderer, prev_shadow_size, prev_shadow_cascades);
  const uint64_t prev_shadow_view = carview::BorrowedVulkanBridge::shadow_view_handle(ctx->renderer);
  auto* sr = ctx->scene ? ctx->scene->showroom() : nullptr;
  const auto prev_cap = sr ? sr->texture_cap() : carview::modern::TextureCap::kFull;
#ifdef __ANDROID__
  constexpr bool kMobile = true;
#else
  constexpr bool kMobile = false;
#endif
  const uint8_t base_preset =
      (desc.quality_preset == SHIFT_RENDER_QUALITY_CUSTOM) ? SHIFT_RENDER_QUALITY_HIGH : desc.quality_preset;
  const uint32_t default_preset_msaa =
      (desc.quality_preset == SHIFT_RENDER_QUALITY_RETAIL && desc.apply_overrides == 0u) ? 2u
      : (desc.quality_preset == SHIFT_RENDER_QUALITY_NEXTGEN && !kMobile)                ? 4u
                                                                                         : ctx->renderer.samples();
  const uint32_t target_msaa = desc.msaa ? uint32_t(desc.msaa) : default_preset_msaa;
  carview::BorrowedVulkanBridge::apply_quality_preset(g, base_preset, desc.rt_mode, target_msaa);
  if (desc.quality_preset == SHIFT_RENDER_QUALITY_NEXTGEN) {
    if (desc.apply_overrides != 0u) apply_nextgen_partial_overrides(g, desc);
  } else if (desc.apply_overrides != 0u || desc.quality_preset == SHIFT_RENDER_QUALITY_CUSTOM) {
    apply_granular_overrides(g, desc);
  } else if (desc.quality_preset == SHIFT_RENDER_QUALITY_RETAIL) {
    // Allow Retail preset hardware tiers (e.g. Desktop Ultra) to upgrade LOD/draw-distance cleanly
    // while keeping zero-initialized ShiftNativeGraphicsDesc{} at the Retail High baseline.
    if (desc.model_lod > 0u) g.model_lod = std::max(g.model_lod, to_lod_quality(desc.model_lod));
    if (desc.draw_distance > 0u) g.draw_distance = std::max(g.draw_distance, to_lod_quality(desc.draw_distance));
    if (desc.max_lod != 0u) g.max_lod = true;
  }
  g.nextgen = carview::modern::resolve_nextgen_for_native_preset(desc.quality_preset, desc.apply_overrides != 0u,
                                                                 kMobile, unpack_requested_nextgen(desc));
  wire_nextgen_hdr_aa(g);
  if (desc.apply_overrides != 0u && desc.quality_preset != SHIFT_RENDER_QUALITY_NEXTGEN) {
    if (desc.velocity_blur <= 3u) g.velocity_blur = to_vel_blur(desc.velocity_blur);
  }
  if (desc.anisotropy > 0.0f) g.anisotropy = std::clamp(desc.anisotropy, 1.0f, 16.0f);
  if (std::fabs(desc.mip_bias) > 1e-4f || desc.apply_overrides != 0u) {
    g.mip_bias = std::clamp(desc.mip_bias, -2.0f, 0.5f);
  }
  g = carview::modern::clamp_graphics(g);
  ctx->renderer.set_graphics_settings(g);
  ctx->last_parity_meta.quality_preset = desc.quality_preset;

  const bool sampler_changed = ctx->renderer.set_sampler_filtering(g.anisotropy, g.mip_bias);
  sync_graphics_lod_state(ctx, /*update_stream_radius=*/true);
  if (sr) {
    if (sampler_changed) {
      ctx->renderer.wait_idle();
      if (!sr->rebuild_sampler(err)) {
        copy_gfx_error(err, err_buf, err_cap);
        return -4;
      }
    }
    const auto eff_cap = g.max_lod ? carview::modern::TextureCap::kFull : g.texture_cap;
    if (eff_cap != prev_cap) {
      ctx->renderer.wait_idle();
      sr->flush_world_textures_for_cap();
    }
  }

  bool pipelines_rebuilt = (ctx->renderer.scene_format() != prev_scene_fmt);
  if (target_msaa > 0u && target_msaa != ctx->renderer.samples()) {
    ctx->renderer.wait_idle();
    if (!ctx->renderer.set_msaa(target_msaa, err) || (sr && !sr->rebuild_msaa_pipelines(err))) {
      copy_gfx_error(err, err_buf, err_cap);
      return -2;
    }
    pipelines_rebuilt = true;
  }
  if (desc.shadow_size > 0u) {
    carview::ShadowSettings ss{};
    ss.size = desc.shadow_size;
    ss.cascades = (desc.shadow_cascades == 3u) ? 3u : 2u;
#ifdef __ANDROID__
    ss.taps = (g.shadow_pcss != carview::modern::ShadowPcss::kOff) ? 4u : 1u;
#else
    ss.taps = (g.shadow_pcss != carview::modern::ShadowPcss::kOff) ? 8u : 4u;
#endif
    ss.radius = (g.shadow_distance == carview::modern::ShadowDistance::kUltra) ? 100.0f
                : (g.shadow_distance == carview::modern::ShadowDistance::kFar) ? 80.0f
                                                                               : 60.0f;
    if (!ctx->renderer.reconfigure_shadows(ss, err)) {
      copy_gfx_error(err, err_buf, err_cap);
      return -3;
    }
  }
  uint32_t new_shadow_size = 0u, new_shadow_cascades = 0u;
  carview::BorrowedVulkanBridge::get_shadow_config(ctx->renderer, new_shadow_size, new_shadow_cascades);
  const uint64_t new_shadow_view = carview::BorrowedVulkanBridge::shadow_view_handle(ctx->renderer);
  const uint32_t new_spec_mask = spec_mask_of(g);
  if (sr && (new_shadow_view != prev_shadow_view || new_shadow_cascades != prev_shadow_cascades)) {
    sr->refresh_shadow_descriptors();
  }
  if (sr && !pipelines_rebuilt && (new_shadow_cascades != prev_shadow_cascades || new_spec_mask != prev_spec_mask)) {
    ctx->renderer.wait_idle();
    if (!sr->rebuild_msaa_pipelines(err)) {
      copy_gfx_error(err, err_buf, err_cap);
      return -5;
    }
    pipelines_rebuilt = true;
  }
  if (pipelines_rebuilt) {
    ctx->renderer.save_pipeline_cache(false);
  }
  return 0;
}

}  // namespace shift::forzatech_render

extern "C" {

SHIFT_RENDER_API int32_t shift_render_set_quality(ShiftRenderContext* ctx, uint32_t msaa, uint32_t shadow_size,
                                                  uint32_t shadow_cascades, uint8_t rt_mode, uint8_t quality_preset,
                                                  char* err_buf, size_t err_cap) {
  ShiftNativeGraphicsDesc desc{};
  desc.struct_size = sizeof(ShiftNativeGraphicsDesc);
  desc.quality_preset = quality_preset;
  desc.apply_overrides = 0u;
  desc.msaa = uint8_t(msaa);
  desc.shadow_size = shadow_size;
  desc.shadow_cascades = uint8_t(shadow_cascades);
  desc.rt_mode = rt_mode;
  desc.velocity_blur = 255u;  // Preserve quality preset's default velocity blur mode.
  return shift::forzatech_render::apply_native_graphics_desc(ctx, desc, err_buf, err_cap);
}

SHIFT_RENDER_API int32_t shift_render_set_graphics(ShiftRenderContext* ctx, const ShiftNativeGraphicsDesc* desc,
                                                   char* err_buf, size_t err_cap) {
  if (!ctx || !desc || desc->struct_size < sizeof(ShiftNativeGraphicsDesc)) {
    return -1;
  }
  return shift::forzatech_render::apply_native_graphics_desc(ctx, *desc, err_buf, err_cap);
}

SHIFT_RENDER_API int32_t shift_render_record_hud_overlay(ShiftRenderContext* ctx, const ShiftFrameDesc* frame,
                                                         const ShiftRenderTargetDesc* target, char* err_buf,
                                                         size_t err_cap) {
  if (!ctx || !frame || !target || !target->cmd || !target->color_image || !target->color_view) {
    shift::forzatech_render::copy_gfx_error("invalid argument to shift_render_record_hud_overlay", err_buf, err_cap);
    return -1;
  }
  std::string err;
  if (ctx->has_pending_ui4_stream) {
    // Skip legacy synthesized HUD overlay when the guest-authoritative UI4 stream is active.
    if (!ctx->flush_pending_ui4_stream(*target, err)) {
      shift::forzatech_render::copy_gfx_error(err, err_buf, err_cap);
      return -3;
    }
    return 0;
  }
  if (ctx->hud) ctx->hud->build_and_push(*frame, target->width, target->height, ctx->renderer);
  if (!carview::BorrowedVulkanBridge::record_hud_overlay(ctx->renderer, *target, err)) {
    shift::forzatech_render::copy_gfx_error(err, err_buf, err_cap);
    return -2;
  }
  return 0;
}

}  // extern "C"
