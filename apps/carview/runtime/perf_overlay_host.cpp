#include "runtime/perf_overlay_host.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <utility>

#include "drive/vehicle.h"
#include "render_modern.h"
#include "renderer.h"
#include "showroom.h"

#ifndef SHIFT_GIT_COMMIT
#define SHIFT_GIT_COMMIT "unknown"
#endif
#ifndef SHIFT_BUILD_CONFIG
#define SHIFT_BUILD_CONFIG "unknown"
#endif

namespace carview {
namespace {

double monotonic_now_s() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void append_feature_tag(std::string& dst, const char* tag) {
  if (!tag || !*tag) return;
  if (!dst.empty()) dst += ' ';
  dst += tag;
}

std::string format_render_features(const Renderer& renderer, const modern::GraphicsSettings& gfx) {
  std::string feat;
  const uint32_t msaa = renderer.samples();
  if (msaa > 1u) {
    char mb[16];
    std::snprintf(mb, sizeof mb, "MSAA%ux", msaa);
    append_feature_tag(feat, mb);
  }
  if (gfx.aa == modern::AaMode::kFxaaWorld || gfx.aa == modern::AaMode::kFxaaAll) append_feature_tag(feat, "FXAA");
  else if (gfx.aa == modern::AaMode::kSmaa)
    append_feature_tag(feat, "SMAA");
  else if (gfx.aa == modern::AaMode::kTaa)
    append_feature_tag(feat, "TAA");
  if (gfx.ssao != modern::SsaoQuality::kOff) append_feature_tag(feat, "GTAO");
  if (gfx.contact_shadows != modern::ContactShadows::kOff) append_feature_tag(feat, "SSCS");
  if (gfx.ssr != modern::SsrQuality::kOff) append_feature_tag(feat, "SSR");
  if (gfx.volumetric_fog != modern::VolumetricFog::kOff) append_feature_tag(feat, "VOL");
  if (renderer.active_rt_mode() != rt::RtMode::kOff) append_feature_tag(feat, "RT");
  if (renderer.vrs_active()) append_feature_tag(feat, "VRS");
  return feat;
}

const char* vsync_label(modern::VSync mode) {
  switch (mode) {
    case modern::VSync::kImmediate:
      return "IMMEDIATE";
    case modern::VSync::kMailbox:
      return "MAILBOX";
    case modern::VSync::kFifo:
    default:
      return "FIFO";
  }
}

void populate_timing_and_hw(const PerfOverlayRefs& refs, const Renderer& renderer, double now_s, bool headless,
                            const modern::GraphicsSettings& gfx, PerfInfo& pinfo) {
  if (refs.frame_stats) {
    pinfo.fps = refs.frame_stats->fps();
    pinfo.fps_1pct_low = refs.frame_stats->ms_low_fps(0.01);
    pinfo.fps_01pct_low = refs.frame_stats->ms_low_fps(0.001, 5.0, 600);
    pinfo.generated_fps = refs.frame_stats->generated_fps();
    pinfo.frame_ms_history = refs.frame_stats->recent_frame_ms(96);
  }
  const double raw_cpu =
      refs.last_cpu_ms >= 0.0 ? refs.last_cpu_ms : (refs.frame_stats ? refs.frame_stats->ms_avg() : -1.0);
  const double dt_s = pinfo.fps > 1.0 ? (1.0 / pinfo.fps) : (1.0 / 60.0);
  if (refs.smoother) {
    refs.smoother->update(dt_s, raw_cpu, renderer.gpu_frame_ms(), renderer.gpu_stages(), pinfo);
  } else {
    pinfo.cpu_ms = raw_cpu;
    pinfo.gpu_ms = renderer.gpu_frame_ms();
    pinfo.gpu_stages = renderer.gpu_stages();
  }
  const double hw_frame_ms = pinfo.fps > 1.0 ? (1000.0 / pinfo.fps) : (dt_s * 1000.0);
  if (refs.hw_sampler) {
    const auto& hw = refs.hw_sampler->sample(now_s, pinfo.gpu_ms, hw_frame_ms, 0.5);
    pinfo.rss_mib = hw.proc_rss_mib;
    pinfo.has_hw_telemetry = hw.valid;
    pinfo.sys_cpu_pct = hw.sys_cpu_pct;
    pinfo.proc_cpu_pct = hw.proc_cpu_pct;
    pinfo.gpu_util_pct = hw.gpu_util_pct;
    pinfo.sys_ram_used_gib = hw.sys_ram_used_gib;
    pinfo.sys_ram_total_gib = hw.sys_ram_total_gib;
    pinfo.swap_used_gib = hw.swap_used_gib;
    pinfo.hw_pressure_badge = hw.pressure_badge;
  }
  if (headless && pinfo.fps < 0.5 && pinfo.cpu_ms > 0.1) pinfo.fps = 1000.0 / pinfo.cpu_ms;
  pinfo.show_graph = true;
  pinfo.target_fps = gfx.fps_cap > 0 ? gfx.fps_cap : refs.display_hz;
}

void populate_scene_and_render_state(const PerfOverlayInputs& in, const Renderer& renderer,
                                     const modern::GraphicsSettings& gfx, uint32_t vw, uint32_t vh, PerfInfo& pinfo) {
  const auto vram = renderer.vram_stats();
  const auto ws = in.showroom ? in.showroom->world_draw_stats() : Showroom::WorldDrawStats{};
  const auto wt = in.showroom ? in.showroom->world_texture_stats() : Showroom::WorldTextureStats{};
  const auto up = renderer.active_upscaler();
  const auto fg = renderer.active_frame_gen();
  const auto rex = renderer.render_width() ? modern::Extent{renderer.render_width(), renderer.render_height()}
                                           : renderer.expected_render_extent(vw, vh);

  pinfo.render_w = rex.w;
  pinfo.render_h = rex.h;
  pinfo.output_w = renderer.target_width() ? renderer.target_width() : vw;
  pinfo.output_h = renderer.target_height() ? renderer.target_height() : vh;
  pinfo.pixel_density = renderer.pixel_density();
  pinfo.drs_scale = renderer.drs_scale();
  pinfo.vram_used = vram.device_local_usage ? vram.device_local_usage : vram.allocation_bytes;
  pinfo.vram_budget = vram.device_local_budget;
  pinfo.world_tex_count = wt.resident_count;
  pinfo.world_tex_bytes = wt.resident_bytes;
  pinfo.upload_queue = in.showroom ? uint32_t(in.showroom->deferred_upload_queue_size()) : 0u;
  pinfo.streaming_active = in.streaming_active;
  pinfo.resident_draws = in.showroom ? in.showroom->gpu_resident_draws() : 0u;
  pinfo.resident_cells = in.resident_cells;
  pinfo.draws_drawn = uint32_t(ws.drawn);
  pinfo.draws_culled = uint32_t(ws.culled);
  pinfo.world_triangles = uint32_t(ws.indices / 3u);
  pinfo.shadow_draws = in.showroom ? uint32_t(in.showroom->shadow_draw_count()) : 0u;
  pinfo.hiz_culled = in.showroom ? in.showroom->gpu_hiz_culled() : 0u;
  pinfo.ui_shapes = renderer.last_ui_shape_count();
  pinfo.hdr = renderer.hdr_active() != modern::HdrMode::kOff;
  pinfo.vsync = vsync_label(renderer.vsync_active());
  pinfo.upscaler = up.label;
  pinfo.frame_generation = modern::frame_gen_name(fg);
  pinfo.render_features = format_render_features(renderer, gfx);
  pinfo.backend = renderer.active_backend_label();
  pinfo.device = renderer.device_name();
  pinfo.build = std::string("shift-engine ") + SHIFT_GIT_COMMIT + " (" + SHIFT_BUILD_CONFIG + ")";
}

void populate_vehicle_and_hitch(const PerfOverlayRefs& refs, const PerfOverlayInputs& in, double now_s,
                                PerfInfo& pinfo) {
  pinfo.audio_underruns = in.audio_underruns;
  if (in.vehicle) {
    const auto pos = in.vehicle->position();
    pinfo.has_world_telemetry = true;
    pinfo.speed_kmh = std::fabs(in.vehicle->speed()) * 3.6;
    pinfo.metric_units = in.metric_units;
    pinfo.gear = in.vehicle->gear();
    pinfo.rpm = in.vehicle->rpm();
    pinfo.world_pos = {float(pos.x), float(pos.y), float(pos.z)};
  }
  if (refs.last_hitch_text && !refs.last_hitch_text->empty() && now_s <= refs.last_hitch_until_s) {
    pinfo.last_hitch_text = *refs.last_hitch_text;
  }
}

}  // namespace

void PerfOverlayState::init(bool cli_open, Renderer& renderer, SDL_Window* win) {
  open = cli_open;
  display_hz = 60;
  if (win) {
    const SDL_DisplayID disp = SDL_GetDisplayForWindow(win);
    if (const SDL_DisplayMode* dm = disp ? SDL_GetCurrentDisplayMode(disp) : nullptr) {
      if (dm->refresh_rate > 10.0f) display_hz = int(std::lround(dm->refresh_rate));
    }
  }
  renderer.set_display_hz(display_hz);
  renderer.set_gpu_timing(open);
}

void PerfOverlayState::toggle(Renderer& renderer, bool keep_gpu_timing) {
  open = !open;
  renderer.set_gpu_timing(open || keep_gpu_timing);
}

void PerfOverlayState::record_frame(const Renderer& renderer, double cpu_ms, double frame_ms) {
  last_cpu_ms = cpu_ms;
  double sample_s = 0.0;
  if (frame_ms > 0.0) {
    clock_s = (clock_s < 0.0) ? 0.0 : (clock_s + frame_ms * 0.001);
    sample_s = clock_s;
  } else {
    sample_s = monotonic_now_s();
    clock_s = sample_s;
  }
  frame_stats.frame(sample_s);
  if (renderer.last_frame_generated()) frame_stats.generated(1);
}

void PerfOverlayState::record_hitch(double now_s, double total_ms, const char* culprit, double sim_ms, double stream_ms,
                                    double hud_ms, double gpu_wait_ms, double present_ms) {
  if (total_ms < 30.0) return;
  const char* safe_culprit = (culprit && *culprit) ? culprit : "CPU";
  char hbuf[160];
  std::snprintf(hbuf, sizeof hbuf, "HITCH %.1fms [%s] sim:%.1f str:%.1f hud:%.1f gpuw:%.1f prs:%.1f", total_ms,
                safe_culprit, sim_ms, stream_ms, hud_ms, gpu_wait_ms, present_ms);
  last_hitch_text = hbuf;
  last_hitch_until_s = now_s + 5.0;
}

float append_shared_perf_overlay(const PerfOverlayRefs& refs, const PerfOverlayInputs& in, ui::List& out_ui) {
  if (!refs.open || !in.renderer) return 0.0f;
  const Renderer& renderer = *in.renderer;
  const modern::GraphicsSettings& gfx = in.graphics ? *in.graphics : renderer.graphics_settings();
  const uint32_t vw = std::max(1u, in.viewport_w);
  const uint32_t vh = std::max(1u, in.viewport_h);
  const double now_s = (in.now_s >= 0.0) ? in.now_s : monotonic_now_s();

  PerfInfo pinfo;
  populate_timing_and_hw(refs, renderer, now_s, in.headless, gfx, pinfo);
  populate_scene_and_render_state(in, renderer, gfx, vw, vh, pinfo);
  populate_vehicle_and_hitch(refs, in, now_s, pinfo);
  build_perf_overlay(out_ui, pinfo, float(vw), float(vh), in.scale);
  return perf_overlay_right_inset(pinfo, float(vw), float(vh), in.scale);
}

float append_shared_perf_overlay(PerfOverlayState& st, const PerfOverlayInputs& in, ui::List& out_ui) {
  const PerfOverlayRefs refs{st.open,      st.last_cpu_ms, st.display_hz,       &st.frame_stats,
                             &st.smoother, &st.hw_sampler, &st.last_hitch_text, st.last_hitch_until_s};
  return append_shared_perf_overlay(refs, in, out_ui);
}

}  // namespace carview
