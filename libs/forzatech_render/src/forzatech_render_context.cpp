// Core C ABI lifecycle, ToD/post synchronization, and frame recording for shift_forzatech_render.
#include "shift/forzatech_render_api.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

#include "borrowed_renderer.h"
#include "forzatech_auth_lighting.h"
#include "forzatech_auth_lighting_fm4.h"
#include "forzatech_context_internal.h"
#include "forzatech_fmv_bridge.h"
#include "forzatech_hud.h"
#include "forzatech_livery_bridge.h"
#include "forzatech_parity_dump.h"
#include "forzatech_post_sync.h"
#include "forzatech_prime_async.h"
#include "forzatech_race_helpers.h"
#include "forzatech_session_ledger.h"
#include "forzatech_title_profile.h"
#include "forzatech_ui4_custom_bridge.h"
#include "render/scene_host.h"
#include "render/showroom_studio_lighting.h"
#include "render/tod_post_sync.h"
#include "render/ui4_ff_executor.h"
#include "render/world_gpu_pipe_helper.h"
#include "shift/core/string_utils.h"
#include "titles/shared/ui4_ff_forzatech_codecs.h"
#include "titles/shared/vfs_car_shared_cache.h"
#include "world/sky_lighting.h"
#include "world/tod_posteffects.h"
#include "world/world_backend.h"

namespace carview {
void set_driver_wristband_color(uint32_t rgba);
void set_driver_wristband_tier(uint8_t tier);
}  // namespace carview

namespace shift::forzatech_render {
void copy_error_str(const std::string& msg, char* buf, size_t cap) {
  if (!buf || cap == 0u) return;
  const size_t n = std::min(msg.size(), cap - 1u);
  if (n > 0u) std::memcpy(buf, msg.data(), n);
  buf[n] = '\0';
}
}  // namespace shift::forzatech_render

namespace {
void copy_error(const std::string& msg, char* buf, size_t cap) {
  shift::forzatech_render::copy_error_str(msg, buf, cap);
}

void maybe_switch_fm4_runtime_tod(ShiftRenderContext& ctx, uint32_t new_tod_index, float hour) {
  if (ctx.game_id != "fm4" || !ctx.backend || ctx.backend->kind() != world::WorldKind::kCircuit ||
      new_tod_index == ctx.active_tod_index) {
    return;
  }
  shift::forzatech_render::Fm4DiscreteTodSelection tod_sel{};
  if (!shift::forzatech_render::resolve_fm4_discrete_tod_assets(
          ctx.vfs, ctx.backend->manifest().world_name, ctx.backend->manifest().ribbon_name, new_tod_index, tod_sel)) {
    return;
  }
  ctx.active_tod_index = new_tod_index;
  ctx.fm4_tod_lighting_override = tod_sel.lighting;
  ctx.has_fm4_tod_lighting_override = tod_sel.lighting.parsed;
  const auto* eff_lit = ctx.has_fm4_tod_lighting_override ? &ctx.fm4_tod_lighting_override : &ctx.backend->lighting();
  ctx.sky_model =
      world::create_sky_lighting_model(ctx.backend->manifest(), eff_lit, world::IblTodPreset::kNoon, nullptr);
  ctx.sky_sample = ctx.sky_model->evaluate(hour);
  if (!tod_sel.cubemap_vpath.empty() && ctx.vfs.exists(tod_sel.cubemap_vpath)) {
    std::string cerr;
    (void)ctx.scene->upload_environment_cubemap(ctx.vfs, tod_sel.cubemap_vpath, ctx.sky_sample, cerr);
  }
  ctx.scene->set_material_and_lighting(ctx.mat_profile, eff_lit);
}

void update_circuit_tod_and_auth(ShiftRenderContext& ctx, const ShiftFrameDesc& frame, float hour) {
  maybe_switch_fm4_runtime_tod(ctx, frame.tod_index, hour);
  ctx.tod_state.auth_lighting_active = false;
  ctx.tod_state.has_auth_sh_l1 = false;
  const auto* track_lit =
      (ctx.game_id == "fm4" && ctx.has_fm4_tod_lighting_override)
          ? &ctx.fm4_tod_lighting_override
          : ((ctx.backend && ctx.backend->kind() == world::WorldKind::kCircuit) ? &ctx.backend->lighting() : nullptr);
  if (ctx.game_id == "fm4") {
    ctx.tod_state.fm4_car_lighting = true;
    ctx.tod_state.fm4_skybox_index = (track_lit && track_lit->parsed) ? track_lit->skybox_index : 0u;
  }
  if (((frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_LIGHTING) == 0u) || !frame.auth_lighting) return;
  const bool auth_ok = (ctx.game_id == "fm4") ? shift::forzatech_render::apply_fm4_guest_auth_lighting(
                                                    *frame.auth_lighting, ctx.sky_sample, track_lit, ctx.tod_state)
                                              : shift::forzatech_render::apply_circuit_guest_auth_lighting(
                                                    *frame.auth_lighting, ctx.sky_sample, track_lit, ctx.tod_state);
  if (!auth_ok) return;
  if (ctx.tod_state.has_auth_sh_l1) ctx.scene->set_sh_probe(ctx.tod_state.auth_sh_l1, 1.0f);
  if (frame.auth_lighting->track_lightmap_params[3] > 0.5f) {
    ctx.scene->set_track_lightmap_params(frame.auth_lighting->track_lightmap_params[0],
                                         frame.auth_lighting->track_lightmap_params[1],
                                         frame.auth_lighting->track_lightmap_params[2]);
  }
}
}  // namespace

ShiftRenderContext::ShiftRenderContext()
    : livery(std::make_unique<shift::forzatech_render::ForzaTechLiveryBridge>()),
      fmv(std::make_unique<shift::forzatech_render::ForzaTechFmvBridge>()),
      hud(std::make_unique<shift::forzatech_render::ForzaTechHud>()) {}

ShiftRenderContext::~ShiftRenderContext() {
  cancel_prime_spawn();
}

void ShiftRenderContext::cancel_prime_spawn() {
  if (prime_state) prime_state->cancel_and_join();
}

bool ShiftRenderContext::is_prime_spawn_busy() const {
  return prime_state && prime_state->is_busy();
}

void ShiftRenderContext::update_tod_and_lut(const ShiftFrameDesc& frame, const float vp[16]) {
  if (!sky_model) return;
  const double eye_x = frame.eye_d[0];
  const double eye_z = frame.eye_d[2];
  double hour = std::fmod(double(frame.time_of_day_sec) / 3600.0, 24.0);
  if (hour < 0.0) hour += 24.0;
  tod_clock.set_hour(hour);
  const bool zone_teleported = shift::forzatech_render::compute_zone_teleported(lut_zone_initialized, eye_x, eye_z,
                                                                                last_zone_eye_x, last_zone_eye_z);
  sky_sample = sky_model->evaluate(float(hour));
  if (has_tod) {
    tod_state =
        world::evaluate_tod_blended(tod_system, tod_clock, frame.tod_preset_b_active != 0u, frame.tod_preset_blend);
    tod_state.shadow_light_dir = {};
    carview::update_post_zone_blender(zone_blender, tod_system, float(eye_x), float(eye_z), frame.dt_sec,
                                      zone_teleported);
    const bool auth_lit = ((frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_LIGHTING) != 0u) && frame.auth_lighting &&
                          shift::forzatech_render::apply_guest_auth_lighting(*frame.auth_lighting, tod_state);
    const float tunnel = std::clamp(frame.tunnel_blend, 0.0f, 1.0f);
    if (!auth_lit) {
      carview::apply_zone_fog_to_tod(tod_state, zone_blender);
      carview::apply_tunnel_and_sun_bounds_to_tod(tod_state, tod_system.post_config, tunnel);
    }
    scene->set_tunnel_blend(tunnel);
    float wx = 1.0f, wz = 0.0f;
    carview::normalize_wind_direction_xz(tod_system.post_config, wx, wz);
    scene->set_wind_direction(wx, wz);
    scene->set_moon_phase(0);
  } else {
    update_circuit_tod_and_auth(*this, frame, float(hour));
  }
  if (has_tod && has_tod_lut) {
    shift::forzatech_render::sync_tod_zone_lut(tod_system, tod_state, eye_x, eye_z, frame.dt_sec, zone_teleported,
                                               lut_blender, last_lut_target, last_lut_zone, last_lut_day,
                                               last_lut_night, lut_settled, renderer);
  }
  const bool is_cockpit = (frame.car_count > 0u && frame.cars && frame.cars[0].is_cockpit_view != 0u);
  float player_speed = 0.0f;
  if (frame.car_count > 0u && frame.cars) {
    const auto& v = frame.cars[0].velocity;
    player_speed = std::max(std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), std::fabs(frame.cars[0].speed_mps));
  }
  const ShiftGameplayPhase phase = shift::forzatech_render::resolve_gameplay_phase(frame, showroom_mode);
  const bool in_showroom = (phase == SHIFT_GAMEPLAY_PHASE_SHOWROOM);
  const bool in_photo_mode = (phase == SHIFT_GAMEPLAY_PHASE_PHOTO_MODE);
  scene->set_driver_hidden(in_showroom);
  auto ps = renderer.post_settings();
  if (has_tod) {
    const float cb = shift::forzatech_render::advance_cockpit_exposure_blend(
        cockpit_exp_blend, cockpit_exp_initialized, is_cockpit, frame.dt_sec, zone_teleported || in_showroom);
    shift::forzatech_render::sync_fh1_tod_post_settings(
        tod_system, tod_state, zone_blender, has_tod_lut || has_disc_lut, is_cockpit, cb, frame.is_paused != 0u,
        frame.is_rewinding != 0u, in_showroom, in_photo_mode, frame.post_fx_flags, player_speed, frame.dt_sec, 1.0f,
        frame.real_time_sec, frame.near_plane > 0.0f ? frame.near_plane : 0.25f, vp, frame.proj00, frame.proj11, ps,
        frame.camera_mode);
    sh_scenarios.apply_frame(frame, float(hour), tod_state, ps);
    if (!tod_state.has_auth_sh_l1) {
      scene->set_sh_probe(sh_scenarios.active_sh().c, sh_scenarios.active_sh_blend());
    }
  } else {
    const auto* st = in_showroom ? carview::active_studio_interior_lighting() : nullptr;
    if (game_id == "fm3") {
      // Retail FM3 ToneMap PS runs in gamma space with non-gamma k_8_8_8_8 output on both tracks
      // and UITrack showroom; never apply FH1's linear studio post sqrt() over FM3 gamma space.
      static constexpr world::CircuitTrackLighting kDefaultFm3Lighting{};
      const auto& tl =
          (backend && backend->kind() == world::WorldKind::kCircuit) ? backend->lighting() : kDefaultFm3Lighting;
      shift::forzatech_render::apply_circuit_filmic_post(tl, sky_sample.exposure, ps, /*is_fm3_gamma_space=*/true,
                                                         is_cockpit);
    } else if (st) {
      carview::apply_studio_interior_post(*st, 0.0, ps);
      if ((frame.post_fx_flags & SHIFT_POST_FX_DISABLE_BLOOM) != 0u) ps.bloom = false;
      ps.lut_enabled = false;
    } else if (backend && backend->kind() == world::WorldKind::kCircuit) {
      const auto& eff_tl =
          (game_id == "fm4" && has_fm4_tod_lighting_override) ? fm4_tod_lighting_override : backend->lighting();
      shift::forzatech_render::apply_circuit_filmic_post(eff_tl, sky_sample.exposure, ps, false, is_cockpit);
    }
    const bool is_circuit_title = (game_id == "fm3" || game_id == "fm4");
    const float mb_min = is_circuit_title ? 6.0f : 12.0f;
    const float mb_span = is_circuit_title ? 22.0f : 55.0f;
    ps.motion_blur = !in_showroom && ((frame.post_fx_flags & 1u) == 0u) && !frame.is_paused && !frame.is_rewinding &&
                     (player_speed > mb_min);
    ps.motion_blur_strength = ps.motion_blur ? std::clamp((player_speed - mb_min) / mb_span, 0.0f, 1.0f) * 0.85f : 0.0f;
    ps.backdrop_blur = frame.is_paused != 0u;
    ps.dof_max_blur = frame.is_paused ? 0.65f : 0.0f;
    ps.time_sec = frame.real_time_sec;
  }
  for (int k = 0; k < 4; ++k) ps.screen_fade_rgba[k] = std::clamp(frame.screen_fade_rgba[k], 0.0f, 1.0f);
  carview::set_driver_wristband_tier(frame.wristband_tier);
  if (frame.wristband_tier >= 1u && frame.wristband_tier <= 7u) {
    static constexpr uint32_t kHorizonWristbandRgba[8] = {
        0xFFD628FFu, 0xFFD628FFu, 0x28C850FFu, 0x1E88E5FFu, 0xE91E78FFu, 0xFF7014FFu, 0x8E38E8FFu, 0xF5C238FFu,
    };
    carview::set_driver_wristband_color(kHorizonWristbandRgba[frame.wristband_tier]);
  }
  ps.motion_blur_per_pixel_5tap = (game_id == "fh2");
  renderer.set_post_settings(ps);
}

bool ShiftRenderContext::ensure_scene_initialized(std::string& error) {
  if (!carview::BorrowedVulkanBridge::ensure_3d_passes_initialized(renderer, error)) return false;
  if (scene_initialized) return true;
  if (!scene) return error = "SceneHost not created", false;
  if (!scene->init(error)) return false;
  scene_initialized = true;
  shift::forzatech_render::sync_graphics_lod_state(this, /*update_stream_radius=*/true);
  if (sky_model) (void)scene->upload_sky_dome(sky_sample, error);
  return true;
}

extern "C" {

SHIFT_RENDER_API int32_t shift_render_create(const ShiftBorrowedVulkanDesc* vk_desc, ShiftRenderContext** out_ctx,
                                             char* err_buf, size_t err_cap) {
  if (!vk_desc || !out_ctx) return copy_error("null argument to shift_render_create", err_buf, err_cap), -1;
  if (vk_desc->abi_version != SHIFT_FORZATECH_RENDER_ABI_VERSION)
    return copy_error("ABI version mismatch in ShiftBorrowedVulkanDesc", err_buf, err_cap), -2;
  auto ctx = std::make_unique<ShiftRenderContext>();
  std::string err;
  if (!carview::BorrowedVulkanBridge::init_borrowed(ctx->renderer, *vk_desc, ctx->lum, err)) {
    copy_error(err, err_buf, err_cap);
    return -3;
  }
  // Defer SceneHost::init() until shift_render_mount_content() resolves title_id (or first
  // draw/prewarm) so FM3/FM4 never compile world pipelines twice at boot.
  ctx->scene = std::make_unique<carview::SceneHost>(ctx->renderer);
  ctx->sky_model = world::create_sky_lighting_model(world::make_fh1_colorado_manifest(), nullptr,
                                                    world::IblTodPreset::kNoon, nullptr);
  ctx->sky_sample = ctx->sky_model->evaluate(12.5f);
  *out_ctx = ctx.release();
  return 0;
}

SHIFT_RENDER_API void shift_render_destroy(ShiftRenderContext* ctx) {
  if (!ctx) return;
  std::unique_ptr<ShiftRenderContext> owned(ctx);
  owned->cancel_prime_spawn();
  owned->car_streamer.stop();
  carview::clear_vfs_car_shared_cache(&owned->vfs);
  if (owned->ui4_ff_executor) {
    owned->ui4_ff_executor->shutdown();
    owned->ui4_ff_executor.reset();
  }
  carview::BorrowedVulkanBridge::destroy_ui4_pipeline_cache(owned->renderer, owned->ui4_pipeline_cache);
  if (owned->scene) {
    owned->scene->shutdown_async_world_stream();
    owned->scene->shutdown();
    owned->scene.reset();
  }
  if (owned->fmv) owned->fmv->shutdown_gpu(owned->renderer);
  carview::world_gpu_detail::set_horizon_title_only(&owned->renderer, false);
  carview::BorrowedVulkanBridge::shutdown_lum_readback(owned->renderer, owned->lum);
}

SHIFT_RENDER_API int32_t shift_render_prewarm(ShiftRenderContext* ctx, uint32_t width, uint32_t height,
                                              uint32_t color_format, char* err_buf, size_t err_cap) {
  return shift_render_prewarm_ex(ctx, width, height, color_format, 0u, err_buf, err_cap);
}

SHIFT_RENDER_API int32_t shift_render_prewarm_ex(ShiftRenderContext* ctx, uint32_t width, uint32_t height,
                                                 uint32_t color_format, uint8_t want_motion_vectors, char* err_buf,
                                                 size_t err_cap) {
  if (!ctx) return -1;
  std::string err;
  if (!ctx->ensure_scene_initialized(err)) {
    copy_error(err, err_buf, err_cap);
    return -3;
  }
  const auto fmt = color_format ? static_cast<VkFormat>(color_format) : VK_FORMAT_A2B10G10R10_UNORM_PACK32;
  if (!carview::BorrowedVulkanBridge::prewarm_targets_ex(ctx->renderer, width, height, fmt, want_motion_vectors != 0u,
                                                         err)) {
    copy_error(err, err_buf, err_cap);
    return -2;
  }
  if (auto* sr = ctx->scene ? ctx->scene->showroom() : nullptr) sr->prewarm_offscreen_pipelines();
  if (ctx->vfs_mounted.load(std::memory_order_acquire)) {
    carview::prewarm_ui4_vfonts_from_vfs(&ctx->vfs, carview::make_forzatech_ui4_asset_codecs());
  }
  ctx->renderer.save_pipeline_cache(false);
  return 0;
}

SHIFT_RENDER_API int32_t shift_render_prime_spawn(ShiftRenderContext* ctx, const char* world_name, double focus_x,
                                                  double focus_z, int32_t player_car_id, const char* player_media_name,
                                                  uint64_t player_stable_id, uint8_t* out_ready, char* err_buf,
                                                  size_t err_cap) {
  if (out_ready) *out_ready = 0u;
  if (!ctx || !ctx->scene || !ctx->content_mounted) return -1;
  std::string err;
  if (!ctx->ensure_scene_initialized(err)) return copy_error(err, err_buf, err_cap), -2;
  const auto try_ready_car = [&]() -> bool {
    if (player_car_id <= 0 && (!player_media_name || !*player_media_name)) return true;
    ShiftCarState cs{};
    cs.stable_id = player_stable_id;
    cs.car_id = player_car_id;
    cs.is_player = 1u;
    if (player_media_name && *player_media_name)
      std::snprintf(cs.media_name, sizeof(cs.media_name), "%s", player_media_name);
    ctx->drain_one_baked_car(err);
    return ctx->resolve_car_asset(cs, err) != SIZE_MAX;
  };
  bool car_ready = try_ready_car();
  std::string want_world = (world_name && *world_name) ? std::string(world_name) : ctx->default_world_name;
  shift::forzatech_render::apply_prime_route(*ctx, want_world);
  const auto have_world_chunks = [&]() -> bool {
    return (ctx->scene->world_chunk_count() > 0u) || (ctx->prime_state && ctx->prime_state->world_ready);
  };
  bool world_ready = false;
  const bool need_prime = ctx->world_static_only || !ctx->has_sync_stream_focus ||
                          std::hypot(focus_x - ctx->last_sync_stream_x, focus_z - ctx->last_sync_stream_z) > 250.0 ||
                          ctx->is_prime_spawn_busy();
  if (!ctx->world_loaded.load(std::memory_order_acquire) ||
      !shift::core::iequals_ascii(ctx->active_world_name, want_world)) {
    if (!ctx->open_world_internal(want_world, focus_x, focus_z, /*static_preload_only=*/false, err)) {
      return copy_error(err, err_buf, err_cap), -2;
    }
    world_ready = (ctx->scene->world_chunk_count() > 0u);
  } else if (ctx->backend && !ctx->showroom_mode && ctx->backend->kind() != world::WorldKind::kCircuit && need_prime) {
    if (!shift::forzatech_render::step_async_prime_spawn(*ctx, want_world, focus_x, focus_z, world_ready, err)) {
      return copy_error(err, err_buf, err_cap), -2;
    }
  } else if (ctx->backend && !ctx->showroom_mode && ctx->backend->kind() != world::WorldKind::kCircuit) {
    ctx->scene->request_async_world_stream(ctx->backend.get(), focus_x, focus_z, 0.0, 0.0, ctx->stream_radius_m);
    const drive::Ground* sg = nullptr;
    bool swapped = false;
    ctx->scene->poll_async_world_stream(sg, &swapped);
    if (swapped) ctx->world_life.on_world_stream_swapped(*ctx->scene);
    world_ready = have_world_chunks() && !ctx->scene->is_async_world_streaming();
  } else {
    world_ready = ctx->world_loaded.load(std::memory_order_acquire) && have_world_chunks();
  }
  if (!car_ready) car_ready = try_ready_car();
  const bool is_ready = world_ready && car_ready;
  if (is_ready && ctx->prime_state && ctx->prime_state->last_timing[0]) {
    copy_error(ctx->prime_state->last_timing, err_buf, err_cap);
  }
  if (out_ready) *out_ready = is_ready ? 1u : 0u;
  return 0;
}

SHIFT_RENDER_API void shift_render_reset_auto_exposure(ShiftRenderContext* ctx) {
  if (!ctx) return;
  carview::BorrowedVulkanBridge::reset_auto_exposure(ctx->renderer);
}

SHIFT_RENDER_API void shift_render_trigger_collision_vfx(ShiftRenderContext* ctx, const double pos[3],
                                                         const float normal[3], const float vel[3], float rel_speed_mps,
                                                         uint8_t should_spark, uint8_t glass_shatter) {
  if (!ctx || !pos || !normal || !vel) return;
  ctx->world_life.trigger_collision_vfx(pos, normal, vel, rel_speed_mps, should_spark != 0u, glass_shatter != 0u);
}

namespace {

int32_t record_hud_only_diff_frame(ShiftRenderContext& ctx, const ShiftFrameDesc& frame,
                                   const ShiftRenderTargetDesc& target, std::chrono::steady_clock::time_point t_start,
                                   ShiftNativeCpuBreakdown& cpu_ms, ShiftRenderFrameOutput* out_info, char* err_buf,
                                   size_t err_cap) {
  std::string err;
  ShiftRenderFrameOutput info{};
  // Pure target clear: never touch Renderer::ui_ready_/ui_items_/color_format_/pipeline_cache_
  // so concurrent Phase-2 mount_content/prewarm_ex runs 100% data-race-free.
  carview::BorrowedVulkanBridge::record_clear_only_frame(ctx.lum, target, info);
  const auto t_ui4_0 = std::chrono::steady_clock::now();
  const uint64_t ui4_os_before = ctx.ui4_ff_executor ? ctx.ui4_ff_executor->oneshot_submit_count() : 0u;
  if (ctx.has_pending_ui4_stream && !ctx.flush_pending_ui4_stream(target, err, frame.hud)) {
    copy_error(err, err_buf, err_cap);
    return -3;
  }
  const auto t_end = std::chrono::steady_clock::now();
  const float ui4_ms = static_cast<float>(std::chrono::duration<double, std::milli>(t_end - t_ui4_0).count());
  cpu_ms.vk_record_ms = ui4_ms;
  cpu_ms.total_ms = static_cast<float>(std::chrono::duration<double, std::milli>(t_end - t_start).count());
  if (ui4_ms >= 8.0f && err_buf && err_cap > 0u) {
    const auto ustats = ctx.ui4_ff_executor ? ctx.ui4_ff_executor->last_stats() : carview::Ui4FfExecStats{};
    const uint64_t os_delta = (ctx.ui4_ff_executor && ctx.ui4_ff_executor->oneshot_submit_count() >= ui4_os_before)
                                  ? (ctx.ui4_ff_executor->oneshot_submit_count() - ui4_os_before)
                                  : 0u;
    std::snprintf(err_buf, err_cap, "hud_only[ui4=%.2f(ff=%u tx=%u mp=%u os=%llu prep=%.1f pso=%.1f map=%.1f dr=%.1f)]",
                  ui4_ms, ustats.ff_mesh_draws, ustats.text_draws, ustats.custom_map_draws,
                  static_cast<unsigned long long>(os_delta), ustats.prep_ms, ustats.pso_ms, ustats.map_ms,
                  ustats.draw_ms);
  }
  info.cpu_ms = cpu_ms;
  if (out_info) *out_info = info;
  return 0;
}

void update_scene_and_world_life(ShiftRenderContext& ctx, const ShiftFrameDesc& frame, float tod_hours,
                                 const drive::Ground* active_ground, const std::array<float, 3>& eye_f,
                                 const std::array<double, 3>& eye_d, float vp_jit_f[16], char* err_buf,
                                 size_t err_cap) {
  const auto t0 = std::chrono::steady_clock::now();
  const ShiftGameplayPhase phase = shift::forzatech_render::resolve_gameplay_phase(frame, ctx.showroom_mode);
  ctx.scene->set_showroom_interior(phase == SHIFT_GAMEPLAY_PHASE_SHOWROOM && ctx.game_id != "fm3" &&
                                   ctx.game_id != "fm4");
  ctx.scene->set_rearview_mirror(frame.rearview_mirror_enabled != 0u, frame.mirror_vp,
                                 {frame.mirror_eye[0], frame.mirror_eye[1], frame.mirror_eye[2]});
  ctx.renderer.set_camera_projection(frame.near_plane > 0.0f ? frame.near_plane : 0.25f,
                                     frame.far_plane > 0.0f ? frame.far_plane : 20000.0f, frame.proj00, frame.proj11);
  float cd_sec = 11.0f;
  if (frame.hud && frame.hud->countdown_digit > 0u)
    cd_sec = std::clamp(6.0f - float(frame.hud->countdown_digit), 0.0f, 5.9f);
  else if (frame.hud && frame.hud->in_race != 0u && frame.race_time_s >= 0.0f && frame.race_time_s < 4.5f)
    cd_sec = 6.0f + frame.race_time_s;
  ctx.scene->set_countdown_led_sec(cd_sec);
  double vp_jit_d[16]{};
  ctx.motion_sync.apply_clip_jitter(frame.view_proj_d, frame.jitter_uv_x, frame.jitter_uv_y, vp_jit_d, vp_jit_f);
  const bool use_tod_state = ctx.has_tod || ctx.tod_state.auth_lighting_active;
  ctx.scene->set_frame_state(vp_jit_f, eye_f, ctx.sky_sample, ctx.pose_scratch,
                             use_tod_state ? &ctx.tod_state : nullptr, frame.real_time_sec, vp_jit_d, &eye_d);
  const auto t1 = std::chrono::steady_clock::now();
  if (ctx.motion_sync.finalize_jittered_motion(ctx.renderer, frame, ctx.scene->model_view_projection(), vp_jit_f,
                                               ctx.showroom_mode, ctx.has_tod))
    ctx.scene->invalidate_world_hiz();
  const auto t2 = std::chrono::steady_clock::now();
  float wl_wx = 1.0f, wl_wz = 0.0f;
  if (ctx.has_tod) carview::normalize_wind_direction_xz(ctx.tod_system.post_config, wl_wx, wl_wz);
  const auto active_ground_shared = ctx.backend ? ctx.backend->collision().ground_shared() : nullptr;
  char wl_diag[192]{};
  ctx.world_life.update_and_push(frame, tod_hours, {wl_wx, 0.0f, wl_wz}, active_ground, active_ground_shared,
                                 ctx.renderer, *ctx.scene, wl_diag, sizeof(wl_diag));
  const auto t3 = std::chrono::steady_clock::now();
  const double total_ms = std::chrono::duration<double, std::milli>(t3 - t0).count();
  if (total_ms >= 8.0 && err_buf && err_cap > 0u) {
    const double fs_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double mot_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
    std::snprintf(err_buf, err_cap, "upd=%.2f[fs=%.2f mot=%.2f %s]", total_ms, fs_ms, mot_ms,
                  wl_diag[0] ? wl_diag : "wl=<8");
  }
}

void append_slow_vk_diag(const ShiftRenderContext& ctx, float vk_ms, float sc_ms, float ui4_ms, uint64_t os_before,
                         char* err_buf, size_t err_cap) {
  if (vk_ms < 8.0f) return;
  char vk_diag[208]{};
  const auto ustats = ctx.ui4_ff_executor ? ctx.ui4_ff_executor->last_stats() : carview::Ui4FfExecStats{};
  const uint64_t os_delta = (ctx.ui4_ff_executor && ctx.ui4_ff_executor->oneshot_submit_count() >= os_before)
                                ? (ctx.ui4_ff_executor->oneshot_submit_count() - os_before)
                                : 0u;
  if (ui4_ms >= 3.0f) {
    std::snprintf(
        vk_diag, sizeof(vk_diag), "vk[sc=%.2f ui4=%.2f(ff=%u tx=%u mp=%u os=%llu prep=%.1f pso=%.1f map=%.1f dr=%.1f)]",
        sc_ms, ui4_ms, ustats.ff_mesh_draws, ustats.text_draws, ustats.custom_map_draws,
        static_cast<unsigned long long>(os_delta), ustats.prep_ms, ustats.pso_ms, ustats.map_ms, ustats.draw_ms);
  } else {
    std::snprintf(vk_diag, sizeof(vk_diag), "vk[sc=%.2f ui4=%.2f(ff=%u tx=%u mp=%u os=%llu)]", sc_ms, ui4_ms,
                  ustats.ff_mesh_draws, ustats.text_draws, ustats.custom_map_draws,
                  static_cast<unsigned long long>(os_delta));
  }
  if (err_buf && err_cap > 0u) {
    const size_t len = std::strlen(err_buf);
    if (len + 2u < err_cap) {
      std::snprintf(err_buf + len, err_cap - len, "%s%s", len ? " " : "", vk_diag);
    }
  }
  std::fprintf(stderr, "ft: slow vk_record %.2fms [scene=%.2f ui4=%.2f chunks=%u]\n", vk_ms, sc_ms, ui4_ms,
               static_cast<uint32_t>(ctx.scene->world_chunk_count()));
}

}  // namespace

SHIFT_RENDER_API int32_t shift_render_record_frame(ShiftRenderContext* ctx, const ShiftFrameDesc* frame,
                                                   const ShiftRenderTargetDesc* target,
                                                   ShiftRenderFrameOutput* out_info, char* err_buf, size_t err_cap) {
  if (!ctx || !ctx->scene || !frame || !target || !target->cmd || !target->color_image || !target->color_view) {
    copy_error("invalid argument to shift_render_record_frame", err_buf, err_cap);
    return -1;
  }
  using Clock = std::chrono::steady_clock;
  auto elapsed_ms = [](Clock::time_point a, Clock::time_point b) -> float {
    return static_cast<float>(std::chrono::duration<double, std::milli>(b - a).count());
  };
  const auto t_start = Clock::now();
  shift::forzatech_render::capture_parity_frame_meta(*ctx, *frame);
  ShiftNativeCpuBreakdown cpu_ms{};
  if (frame->hud_only_diff_mode == 1u &&
      (ctx->has_pending_ui4_stream || !ctx->world_loaded.load(std::memory_order_acquire) || frame->car_count == 0u)) {
    return record_hud_only_diff_frame(*ctx, *frame, *target, t_start, cpu_ms, out_info, err_buf, err_cap);
  }
  std::string err;
  if (!ctx->ensure_scene_initialized(err)) {
    copy_error(err, err_buf, err_cap);
    return -2;
  }
  if (ctx->world_static_only && !ctx->world_loaded.load(std::memory_order_acquire) && ctx->content_mounted &&
      !ctx->active_world_name.empty()) {
    (void)ctx->open_world_internal(ctx->active_world_name, 0.0, 0.0, /*static_preload_only=*/false, err);
  }
  float vp_f[16]{};
  for (int i = 0; i < 16; ++i) vp_f[i] = float(frame->view_proj_d[i]);
  ctx->update_tod_and_lut(*frame, vp_f);
  const auto t_tod = Clock::now();
  cpu_ms.tod_lut_ms = elapsed_ms(t_start, t_tod);

  const drive::Ground* active_ground = ctx->poll_frame_world_stream(*frame);
  const auto t_stream = Clock::now();
  cpu_ms.stream_poll_ms = elapsed_ms(t_tod, t_stream);

  ctx->build_car_poses(*frame, err);
  const auto t_cars = Clock::now();
  cpu_ms.car_drain_ms = elapsed_ms(t_stream, t_cars);
  ctx->push_race_overlays(*frame);

  const float tod_hours = std::fmod(std::max(frame->time_of_day_sec, 0.0f), 86400.0f) / 3600.0f;
  ctx->last_tod_hours = tod_hours;
  if (frame->cars && frame->car_count > 0u) {
    ctx->last_world_pos = {float(frame->cars[0].position[0]), float(frame->cars[0].position[1]),
                           float(frame->cars[0].position[2])};
  } else {
    ctx->last_world_pos = {float(frame->eye_d[0]), float(frame->eye_d[1]), float(frame->eye_d[2])};
  }
  ctx->renderer.set_temporal_freeze(frame->is_paused != 0u);
  const std::array<float, 3> eye_f{float(frame->eye_d[0]), float(frame->eye_d[1]), float(frame->eye_d[2])};
  const std::array<double, 3> eye_d{frame->eye_d[0], frame->eye_d[1], frame->eye_d[2]};
  const bool use_tod_state = ctx->has_tod || ctx->tod_state.auth_lighting_active;
  float vp_jit_f[16]{};
  const auto t_wl0 = Clock::now();
  if (err_buf && err_cap > 0u) err_buf[0] = '\0';
  update_scene_and_world_life(*ctx, *frame, tod_hours, active_ground, eye_f, eye_d, vp_jit_f, err_buf, err_cap);
  const auto t_wl1 = Clock::now();
  cpu_ms.world_life_ms = elapsed_ms(t_wl0, t_wl1);

  carview::FrameConstants fc{};
  std::memcpy(fc.view_projection, vp_jit_f, sizeof(vp_jit_f));
  const auto& sun_dir = use_tod_state ? ctx->tod_state.sun_dir : ctx->sky_sample.sun_direction;
  std::memcpy(fc.light_direction, sun_dir.data(), sizeof(fc.light_direction));
  std::memcpy(fc.eye, eye_f.data(), sizeof(fc.eye));
  const auto t_hud0 = Clock::now();
  if (frame->hud) {
    ctx->last_hud_heading_rad = frame->hud->player_heading_rad;
    if (std::isfinite(frame->hud->player_x) && std::isfinite(frame->hud->player_z) &&
        (std::fabs(frame->hud->player_x) > 1e-3 || std::fabs(frame->hud->player_z) > 1e-3)) {
      ctx->last_world_pos[0] = float(frame->hud->player_x);
      ctx->last_world_pos[2] = float(frame->hud->player_z);
    }
  }
  ctx->last_frame_dt_sec = (std::isfinite(frame->dt_sec) && frame->dt_sec > 0.0f) ? frame->dt_sec : (1.0f / 60.0f);
  if (ctx->has_pending_ui4_stream) {
    if (ctx->hud && frame->hud && !ctx->showroom_mode) {
      ctx->hud->build_and_push_nametags_only(*frame, target->width, target->height, ctx->renderer);
    } else {
      ctx->renderer.set_ui({});
    }
  } else if (frame->hud_only_diff_mode == 2u) {
    ctx->renderer.set_ui({});
  } else if (ctx->hud) {
    ctx->hud->build_and_push(*frame, target->width, target->height, ctx->renderer);
  }
  const auto t_hud1 = Clock::now();
  cpu_ms.hud_build_ms = elapsed_ms(t_hud0, t_hud1);
  ShiftRenderFrameOutput info{};
  const auto t_scene0 = Clock::now();
  if (!carview::BorrowedVulkanBridge::record_borrowed_frame(ctx->renderer, ctx->lum, *target, fc,
                                                            frame->want_motion_vectors != 0u,
                                                            frame->hud_only_diff_mode == 1u, info, err)) {
    copy_error(err, err_buf, err_cap);
    return -2;
  }
  const auto t_ui4_0 = Clock::now();
  const uint64_t ui4_os_before = ctx->ui4_ff_executor ? ctx->ui4_ff_executor->oneshot_submit_count() : 0u;
  if (ctx->has_pending_ui4_stream && !ctx->flush_pending_ui4_stream(*target, err, frame->hud)) {
    copy_error(err, err_buf, err_cap);
    return -3;
  }
  shift::forzatech_render::record_render_frame_session_fallbacks(*ctx, *frame);
  const auto t_end = Clock::now();
  const float scene_rec_ms = elapsed_ms(t_scene0, t_ui4_0);
  const float ui4_exec_ms = elapsed_ms(t_ui4_0, t_end);
  cpu_ms.vk_record_ms = elapsed_ms(t_hud1, t_end);
  append_slow_vk_diag(*ctx, cpu_ms.vk_record_ms, scene_rec_ms, ui4_exec_ms, ui4_os_before, err_buf, err_cap);
  cpu_ms.total_ms = elapsed_ms(t_start, t_end);
  ctx->last_cpu_ms = cpu_ms;
  info.cpu_ms = cpu_ms;
  info.loaded_world_chunks = static_cast<uint32_t>(ctx->scene->world_chunk_count());
  info.loaded_car_assets = static_cast<uint32_t>(ctx->scene->loaded_car_asset_count());
  info.world_streaming_active = ctx->scene->is_async_world_streaming() ? 1u : 0u;
  info.firework_detonations = uint8_t(std::min<uint32_t>(ctx->world_life.consume_firework_detonations(), 255u));
  if (out_info) *out_info = info;
  return 0;
}

bool ShiftRenderContext::flush_pending_ui4_stream(const ShiftRenderTargetDesc& target, std::string& error,
                                                  const ShiftDrivingHudState* hud_state) {
  if (!has_pending_ui4_stream) return true;
  if (!ui4_ff_executor) {
    ui4_ff_executor = std::make_unique<carview::ShiftFixedFuncUiExecutor>();
    ui4_ff_executor->set_asset_codecs(carview::make_forzatech_ui4_asset_codecs());
  }
  if (!ui4_custom_bridge) {
    ui4_custom_bridge = std::make_unique<shift::forzatech_render::ForzaTechUi4CustomBridge>();
  }
  const bool vfs_ok = vfs_mounted.load(std::memory_order_acquire);
  const bool hud_ok = hud_mounted.load(std::memory_order_acquire);
  const shift::vfs::VirtualFileSystem* ui_vfs = vfs_ok ? &vfs : nullptr;
  const bool is_fm4 = vfs_ok && (game_id == "fm4");
  const bool is_fh2 = vfs_ok && (game_id == "fh2" || title_id == SHIFT_TITLE_FH2);
  ui4_ff_executor->set_vfs(ui_vfs);
  ui4_ff_executor->set_fm4_alpha_sq(is_fm4);
  ui4_ff_executor->set_vfont_straight_grad_clamp(is_fh2);
  ui4_custom_bridge->set_frame_context(last_world_pos, last_hud_heading_rad, last_frame_dt_sec, hud_state);
  ui4_custom_bridge->attach(*ui4_ff_executor, ui_vfs, hud_ok ? hud.get() : nullptr);
  bool default_gamma2 = true;
  bool default_fm3_snap = false;
  if (vfs_ok) {
    default_gamma2 = (game_id != "fm3");
    default_fm3_snap = (game_id == "fm3" || game_id == "fm4");
  }
  ShiftUi4FixedFuncCommandStream st = pending_ui4_stream;
  st.command_bytes = pending_ui4_bytes.empty() ? nullptr : pending_ui4_bytes.data();
  st.command_bytes_size = static_cast<uint32_t>(pending_ui4_bytes.size());
  if (ui4_ff_executor->is_initialized() ||
      carview::BorrowedVulkanBridge::init_ui4_ff_executor(renderer, *ui4_ff_executor, ui4_pipeline_cache, error)) {
    ui4_custom_bridge->prewarm_map(*ui4_ff_executor, st.canvas_width ? st.canvas_width : 1280u,
                                   st.canvas_height ? st.canvas_height : 720u);
  }
  const bool ok = carview::BorrowedVulkanBridge::record_ui4_ff_stream(renderer, *ui4_ff_executor, ui4_pipeline_cache,
                                                                      target, st, ++ui4_stream_frame_seq,
                                                                      default_gamma2, default_fm3_snap, error);
  if (ok && scene && hud_ok && player_stable_id != 0u) {
    if (const uint64_t gid = ui4_ff_executor->last_digital_gauge_rtt_id(); gid != 0u) {
      if (const auto* rtt = ui4_ff_executor->find_rtt_target(gid); rtt && rtt->color_view) {
        if (auto it = car_asset_by_stable_id.find(player_stable_id); it != car_asset_by_stable_id.end()) {
          (void)scene->set_car_digital_gauge_view(it->second, rtt->color_view);
        }
      }
    }
  }
  has_pending_ui4_stream = false;
  return ok;
}

SHIFT_RENDER_API int32_t shift_render_submit_ui4_stream(ShiftRenderContext* ctx,
                                                        const ShiftUi4FixedFuncCommandStream* stream, char* err_buf,
                                                        size_t err_cap) {
  if (!ctx || !stream) {
    copy_error("null argument to shift_render_submit_ui4_stream", err_buf, err_cap);
    return -1;
  }
  if (stream->abi_version != SHIFT_UI4_STREAM_ABI_VERSION) {
    copy_error("ABI version mismatch in ShiftUi4FixedFuncCommandStream", err_buf, err_cap);
    return -2;
  }
  if (stream->command_count > 0u && (!stream->command_bytes || stream->command_bytes_size == 0u)) {
    copy_error("non-zero command_count with empty command_bytes", err_buf, err_cap);
    return -3;
  }
  ctx->pending_ui4_stream = *stream;
  ctx->pending_ui4_stream.command_bytes = nullptr;
  if (stream->command_count > 0u && stream->command_bytes && stream->command_bytes_size > 0u) {
    ctx->pending_ui4_bytes.assign(stream->command_bytes, stream->command_bytes + stream->command_bytes_size);
    ctx->has_pending_ui4_stream = true;
  } else {
    ctx->pending_ui4_bytes.clear();
    ctx->has_pending_ui4_stream = false;
  }
  return 0;
}

SHIFT_RENDER_API void shift_render_trim_caches(ShiftRenderContext* ctx) {
  if (!ctx || !ctx->scene) return;
  ctx->scene->invalidate_async_world_live_keys();
}

}  // extern "C"
