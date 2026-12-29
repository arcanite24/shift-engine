// Car prewarming and debug/timing stats C ABI exports for shift_forzatech_render.
#include "shift/forzatech_render_api.h"

#include <cstdio>
#include <string>

#include "borrowed_gpu_timing.h"
#include "forzatech_context_internal.h"
#include "forzatech_session_ledger.h"
#include "render/ui4_ff_executor.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/session_ledger.h"
#include "shift/core/string_utils.h"
#include "showroom.h"

namespace shift::forzatech_render {

void record_render_frame_session_fallbacks(const ShiftRenderContext& ctx, const ShiftFrameDesc& frame) {
  auto& ledger = shift::core::render_session_ledger();
  if (!ledger.enabled()) return;

  int32_t player_car_id = 0;
  if (frame.cars && frame.car_count > 0u) player_car_id = frame.cars[0].car_id;
  ledger.set_frame_context(frame.frame_seq, ctx.last_world_pos.data(), player_car_id);

  if (const auto* sr = ctx.scene ? ctx.scene->showroom() : nullptr) {
    const auto ws = sr->world_draw_stats();
    if (ws.white > 0u) {
      char buf[64];
      std::snprintf(buf, sizeof(buf), "placeholder_white_draws=%zu", ws.white);
      ledger.record(SHIFT_MISSING_TEXTURE, "world:placeholder_white", buf, frame.frame_seq, ctx.last_world_pos.data(),
                    player_car_id);
    }
    if (ws.layer_fallback > 0u) {
      char buf[64];
      std::snprintf(buf, sizeof(buf), "layer_fallback_draws=%zu", ws.layer_fallback);
      ledger.record(SHIFT_MISSING_MATERIAL_FALLBACK, "world:layer_fallback", buf, frame.frame_seq,
                    ctx.last_world_pos.data(), player_car_id);
    }
  }

  for (const auto& eff : ctx.world_life.particle_unresolved_names()) {
    ledger.record(SHIFT_MISSING_PARTICLE_PROP, eff, "unresolved_particle_effect", frame.frame_seq,
                  ctx.last_world_pos.data(), player_car_id);
  }

  if (ctx.ui4_ff_executor) {
    const auto& ustats = ctx.ui4_ff_executor->last_stats();
    if (ustats.unresolved_fonts > 0u) {
      char buf[64];
      std::snprintf(buf, sizeof(buf), "unresolved_fonts=%u", ustats.unresolved_fonts);
      ledger.record(SHIFT_MISSING_UI4_TEXTURE, "ui4:unresolved_font", buf, frame.frame_seq, ctx.last_world_pos.data(),
                    player_car_id);
    }
  }
}

}  // namespace shift::forzatech_render

extern "C" {

SHIFT_RENDER_API int32_t shift_render_prewarm_car(ShiftRenderContext* ctx, int32_t car_id, const char* media_name,
                                                  uint64_t stable_id) {
  if (!ctx || !ctx->content_mounted || !ctx->catalog) return -1;
  std::string media = (media_name && *media_name) ? std::string(media_name) : std::string();
  if (media.empty() && car_id > 0) {
    if (const auto* entry = ctx->catalog->find_car(car_id)) media = entry->media_name;
  }
  if (media.empty()) return 0;
  const std::string key = shift::core::lower_ascii(media) + ":hi";
  auto it = ctx->car_asset_by_key.find(key);
  if (it != ctx->car_asset_by_key.end()) {
    if (stable_id != 0u) ctx->car_asset_by_stable_id[stable_id] = it->second;
    return 1;
  }
  ctx->car_streamer.enqueue(key, media, /*prefer_slod=*/false, /*for_player=*/true);
  return 0;
}

SHIFT_RENDER_API int32_t shift_render_get_debug_stats(ShiftRenderContext* ctx, ShiftRenderDebugStats* out_stats) {
  if (!ctx || !out_stats) return -1;
  *out_stats = {};
  const auto vram = ctx->renderer.vram_stats();
  const auto* sr = ctx->scene ? ctx->scene->showroom() : nullptr;
  const auto ws = sr ? sr->world_draw_stats() : carview::Showroom::WorldDrawStats{};
  const auto wt = sr ? sr->world_texture_stats() : carview::Showroom::WorldTextureStats{};
  out_stats->render_w = ctx->renderer.render_width();
  out_stats->render_h = ctx->renderer.render_height();
  out_stats->output_w = ctx->renderer.target_width();
  out_stats->output_h = ctx->renderer.target_height();
  out_stats->msaa = ctx->renderer.samples();
  out_stats->resident_draws = sr ? sr->gpu_resident_draws() : 0u;
  out_stats->draws_drawn = static_cast<uint32_t>(ws.drawn);
  out_stats->draws_culled = static_cast<uint32_t>(ws.culled);
  out_stats->hiz_culled = sr ? sr->gpu_hiz_culled() : 0u;
  out_stats->shadow_draws = sr ? static_cast<uint32_t>(sr->shadow_draw_count()) : 0u;
  out_stats->world_triangles = static_cast<uint32_t>(ws.indices / 3u);
  out_stats->world_chunks = ctx->scene ? static_cast<uint32_t>(ctx->scene->world_chunk_count()) : 0u;
  out_stats->world_tex_count = wt.resident_count;
  out_stats->upload_queue = sr ? static_cast<uint32_t>(sr->deferred_upload_queue_size()) : 0u;
  out_stats->loaded_cars = ctx->scene ? static_cast<uint32_t>(ctx->scene->loaded_car_asset_count()) : 0u;
  out_stats->car_procedural_fallbacks = ctx->car_procedural_fallback_count;
  out_stats->live_particles = ctx->world_life.live_particle_count();
  out_stats->skid_segments = ctx->world_life.skid_segment_count();
  out_stats->crowd_spectators = ctx->scene ? static_cast<uint32_t>(ctx->scene->crowd_spectator_count()) : 0u;
  out_stats->active_debris = ctx->world_life.active_debris_count();
  out_stats->broken_props = ctx->world_life.broken_prop_count();
  out_stats->vram_used_bytes = vram.device_local_usage ? vram.device_local_usage : vram.allocation_bytes;
  out_stats->vram_budget_bytes = vram.device_local_budget;
  out_stats->world_tex_bytes = wt.resident_bytes;
  const double gpu_ms = ctx->renderer.gpu_frame_ms();
  out_stats->gpu_frame_ms = (gpu_ms >= 0.0) ? static_cast<float>(gpu_ms) : 0.0f;
  out_stats->tod_hours = ctx->last_tod_hours;
  out_stats->adapted_luminance = ctx->lum.last_luminance;
  out_stats->world_pos[0] = ctx->last_world_pos[0];
  out_stats->world_pos[1] = ctx->last_world_pos[1];
  out_stats->world_pos[2] = ctx->last_world_pos[2];
  out_stats->streaming_active = (ctx->scene && ctx->scene->is_async_world_streaming()) ? 1u : 0u;
  out_stats->has_tod = ctx->has_tod ? 1u : 0u;
  out_stats->has_lut = (ctx->has_tod_lut || ctx->has_disc_lut) ? 1u : 0u;
  out_stats->vfx_ready = ctx->world_life.vfx_ready() ? 1u : 0u;
  out_stats->crowds_ready = ctx->world_life.crowds_ready() ? 1u : 0u;
  out_stats->smashables_ready = ctx->world_life.smashables_ready() ? 1u : 0u;
  shift::forzatech_render::copy_error_str(ctx->renderer.device_name(), out_stats->device_name,
                                          sizeof(out_stats->device_name));
  const auto& gfx = ctx->renderer.graphics_settings();
  std::string feat;
  auto add_tag = [&](const char* t) {
    if (!feat.empty()) feat += ' ';
    feat += t;
  };
  if (out_stats->msaa > 1u) {
    char mb[16];
    std::snprintf(mb, sizeof(mb), "MSAA%ux", out_stats->msaa);
    add_tag(mb);
  }
  if (gfx.ssao != carview::modern::SsaoQuality::kOff) add_tag("GTAO");
  if (gfx.contact_shadows != carview::modern::ContactShadows::kOff) add_tag("SSCS");
  if (gfx.ssr != carview::modern::SsrQuality::kOff) add_tag("SSR");
  if (gfx.volumetric_fog != carview::modern::VolumetricFog::kOff) add_tag("VOL");
  if (ctx->renderer.active_rt_mode() != carview::rt::RtMode::kOff) add_tag("RT");
  if (ctx->renderer.vrs_active()) add_tag("VRS");
  shift::forzatech_render::copy_error_str(feat, out_stats->features, sizeof(out_stats->features));
  carview::borrowed_timing::copy_passes_to_abi(ctx->renderer.gpu_stages(), out_stats->gpu_passes,
                                               out_stats->gpu_pass_count);
  out_stats->cpu_ms = ctx->last_cpu_ms;
  return 0;
}

}  // extern "C"
