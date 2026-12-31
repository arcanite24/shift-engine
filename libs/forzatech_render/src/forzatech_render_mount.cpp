// Content mounting, world/ribbon switching, and title capability C ABI for shift_forzatech_render.
#include "forzatech_content_mount.h"
#include "forzatech_context_internal.h"
#include "forzatech_hud.h"
#include "forzatech_livery_bridge.h"
#include "forzatech_post_sync.h"
#include "forzatech_session_ledger.h"
#include "forzatech_title_profile.h"
#include "forzatech_ui4_custom_bridge.h"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "forzatech360/layout.h"
#include "render/mobile_circuit_budget.h"
#include "render/scene_host.h"
#include "render/scene_host_visual.h"
#include "render/shadow_tree_policy.h"
#include "render/showroom_studio_lighting.h"
#include "render/showroom_vfs_assets.h"
#include "render/world_gpu_pipe_helper.h"
#include "render/world_lights.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"
#include "shift/forzatech_render_api.h"
#include "world/sky_lighting.h"
#include "world/world_backend.h"

namespace {

std::string combine_world_and_ribbon(const char* world_name, const char* ribbon_name) {
  std::string w = (world_name && *world_name) ? std::string(world_name) : std::string();
  if (w.empty() || !ribbon_name || !*ribbon_name) return w;
  if (w.find_first_of("/:#") != std::string::npos) return w;
  return w + "/" + std::string(ribbon_name);
}

std::string resolve_circuit_cubemap(const shift::vfs::VirtualFileSystem& vfs, const std::string& game_id,
                                    const world::WorldManifest& manifest, const std::string& fallback_vpath) {
  const std::string resolved_cm = shift::core::lower_ascii(fallback_vpath);
  const std::string wlo = shift::core::lower_ascii(manifest.world_name);
  const std::string rlo = shift::core::lower_ascii(manifest.ribbon_name);
  const std::string rib_cm = (game_id != "fm4" && !wlo.empty() && !rlo.empty())
                                 ? ("media/tracks/" + wlo + "/" + rlo + "/staticcarcubemap.xpr")
                                 : std::string();
  if (!rib_cm.empty() && vfs.exists(rib_cm)) return rib_cm;
  return vfs.exists(resolved_cm) ? resolved_cm : std::string("media/tracks/staticcarcubemap.xpr");
}

void load_open_world_tod_and_lights(ShiftRenderContext& ctx, const world::WorldManifest& manifest) {
  const std::string td = "media/tracks/" + shift::core::lower_ascii(manifest.world_name);
  const std::string fb = "media/tracks/" + ctx.default_world_name;
  if (ctx.tod_system.load_from_vfs(ctx.vfs, td, nullptr) || ctx.tod_system.load_from_vfs(ctx.vfs, fb, nullptr)) {
    ctx.has_tod = true;
    ctx.has_tod_lut = !ctx.tod_system.zones.luts.empty();
  }
  shift::forzatech_render::load_disc_color_luts(ctx.vfs, td, ctx.default_world_name, *ctx.scene, ctx.has_disc_lut);
  ctx.scene->set_external_post_lut_active(ctx.has_tod_lut);
  if (!ctx.tod_system.sky_assets.loaded() && !ctx.sky_assets.loaded()) {
    (void)ctx.sky_assets.load_from_vfs(ctx.vfs, "media/realtimesky.zip", nullptr);
  }
  std::vector<uint8_t> cb, gb;
  const bool gc = ctx.vfs.read_file(td + "/ribbon_00/collobjs.xml", cb, nullptr) ||
                  ctx.vfs.read_file(fb + "/ribbon_00/collobjs.xml", cb, nullptr);
  const bool gg = ctx.vfs.read_file(td + "/ribbon_00/gameobjs.xml", gb, nullptr) ||
                  ctx.vfs.read_file(fb + "/ribbon_00/gameobjs.xml", gb, nullptr);
  if (gc || gg) {
    auto sv = [](const std::vector<uint8_t>& v, bool ok) {
      return ok ? std::string_view(reinterpret_cast<const char*>(v.data()), v.size()) : std::string_view{};
    };
    carview::ingest_world_coll_obj_lights_text(ctx.scene.get(), sv(cb, gc), sv(gb, gg));
  }
}

void apply_mobile_circuit_budget_if_needed(ShiftRenderContext& ctx, bool is_circuit) {
#ifdef __ANDROID__
  if (!is_circuit) return;
  if (auto* sr = ctx.scene->showroom()) {
    const bool low_mem = ctx.renderer.device_local_bytes() > 0u && ctx.renderer.device_local_bytes() < (4ULL << 30);
    const auto mplan = carview::modern::plan_mobile_circuit_budget(ctx.renderer.device_local_bytes(), low_mem, true);
    sr->set_world_texture_budget({mplan.texture_lru_bytes, mplan.texture_lru_count});
    if (sr->texture_cap() == carview::modern::TextureCap::kFull) sr->set_texture_cap(mplan.texture_cap);
  }
#else
  (void)ctx;
  (void)is_circuit;
#endif
}

}  // namespace

bool ShiftRenderContext::open_world_internal(const std::string& world_name, double focus_x, double focus_z,
                                             bool static_preload_only, std::string& error) {
  if (!content_mounted) {
    error = "content not mounted";
    return false;
  }
  if (!ensure_scene_initialized(error)) return false;
  cancel_prime_spawn();
  scene->shutdown_async_world_stream();
  bool is_showroom = false;
  auto manifest = shift::forzatech_render::select_world_manifest(game_id, world_name, is_showroom, active_tod_index);
  const bool is_circuit = (manifest.kind == world::WorldKind::kCircuit);
  const std::string target_world = world_name.empty() ? default_world_name : world_name;
  const std::string target_ribbon = manifest.ribbon_name.empty() ? "ribbon_00" : manifest.ribbon_name;
  // Honor static_preload_only for circuits so cold boot before Title Screen never
  // synchronously parses & GPU-uploads a full circuit track only to discard it.
  if (is_circuit && static_preload_only) {
    active_route = 0;
    showroom_mode = is_showroom;
    active_world_name = target_world;
    active_ribbon_name = target_ribbon;
    sky_model = world::create_sky_lighting_model(manifest, nullptr, world::IblTodPreset::kNoon, nullptr);
    sky_sample = sky_model->evaluate(12.5f);
    (void)scene->upload_sky_dome(sky_sample, error);
    world_loaded.store(false, std::memory_order_release);
    world_static_only = true;
    return true;
  }
  std::unique_ptr<world::IWorldBackend> new_backend;
  carview::SceneHost::PreparedWorldUpload prepared_circuit{};
  bool has_prepared_circuit = false;
  const double rad = static_preload_only ? 0.0 : (is_showroom ? 200.0 : std::min(stream_radius_m, 180.0));
  const double fx = (focus_x != 0.0 || focus_z != 0.0) ? focus_x : double(manifest.default_spawn[0]);
  const double fz = (focus_x != 0.0 || focus_z != 0.0) ? focus_z : double(manifest.default_spawn[2]);

  // Prepare CPU circuit backend + textures + mesh + Vulkan staging BEFORE wait_idle().
  if (is_circuit) {
    apply_mobile_circuit_budget_if_needed(*this, true);
    auto cb = std::make_unique<world::CircuitTrackBackend>();
    if (!cb->open_from_vfs(vfs, manifest, 0u, &error)) {
      shift::forzatech_render::record_render_session_event(SHIFT_MISSING_WORLD_ASSET, world_name, error);
      return false;
    }
    if (!scene->prepare_world_upload(*cb, mat_profile, nullptr, prepared_circuit, error)) return false;
    has_prepared_circuit = true;
    new_backend = std::move(cb);
  } else {
    auto ow = std::make_unique<world::OpenWorldBackend>();
    if (!ow->open_from_vfs(vfs, manifest, fx, fz, rad, &error)) {
      shift::forzatech_render::record_render_session_event(SHIFT_MISSING_WORLD_ASSET, world_name, error);
      return false;
    }
    new_backend = std::move(ow);
  }
  if (world_loaded.load(std::memory_order_acquire)) {
    renderer.wait_idle();
    trim_cached_car_assets_for_world_switch();
  }
  backend = std::move(new_backend);
  active_route = 0;
  showroom_mode = is_showroom;
  active_world_name = world_name.empty() ? default_world_name : world_name;
  active_ribbon_name = manifest.ribbon_name.empty() ? "ribbon_00" : manifest.ribbon_name;
  sh_scenarios.init(vfs, manifest.world_name.empty() ? active_world_name : manifest.world_name);
  scene->set_showroom_interior(is_showroom && game_id != "fm3" && game_id != "fm4");
  has_tod = has_tod_lut = has_disc_lut = false;
  lut_zone_initialized = cockpit_exp_initialized = false;
  last_lut_zone = -1;
  if (!is_showroom && !is_circuit) load_open_world_tod_and_lights(*this, manifest);
  sky_model = world::create_sky_lighting_model(backend->manifest(), &backend->lighting(), world::IblTodPreset::kNoon,
                                               has_tod ? &tod_system : nullptr);
  sky_sample = sky_model->evaluate(12.5f);
  if ((is_showroom || is_circuit) && !backend->manifest().cubemap_vpath.empty()) {
    std::string cerr;
    const std::string cm = resolve_circuit_cubemap(vfs, game_id, manifest, backend->manifest().cubemap_vpath);
    (void)scene->upload_environment_cubemap(vfs, cm, sky_sample, cerr);
  }
  if (auto* sr = scene->showroom()) {
    bool dyn_cube = !backend->lighting().parsed || backend->lighting().dynamic_cubemap;
    if (is_showroom && !is_circuit) {
      const auto* st = carview::active_studio_interior_lighting();
      dyn_cube = (st && st->parsed_xml) ? st->dynamic_cubemap : false;
    }
    sr->set_dynamic_cubemap_enabled(dyn_cube);
  }
  has_fm4_tod_lighting_override = false;
  const auto* rs =
      tod_system.sky_assets.loaded() ? &tod_system.sky_assets : (sky_assets.loaded() ? &sky_assets : nullptr);
  (void)scene->upload_sky_assets(rs, error);
  (void)scene->upload_sky_dome(sky_sample, error);
  if (!static_preload_only || is_circuit) {
    if (has_prepared_circuit) {
      if (!scene->commit_prepared_world_upload(std::move(prepared_circuit), error)) return false;
    } else {
      size_t wt = 0, wtex = 0;
      if (!scene->upload_world(*backend, mat_profile, nullptr, vfs, wt, wtex, error)) return false;
    }
  }
  scene->set_material_and_lighting(mat_profile, &backend->lighting());
  shift::forzatech_render::sync_graphics_lod_state(this, /*update_stream_radius=*/false);
  if (auto* sr = scene->showroom()) {
    sr->set_world_swap_fade(0.35);
    sr->invalidate_dyn_env();
  }
  world_life.init(vfs, manifest.world_name, default_world_name, showroom_mode, has_tod ? &tod_system : nullptr,
                  &backend->lighting(), *scene, game_id);
  if (hud) {
    if (ui4_custom_bridge) ui4_custom_bridge->stop_async_map_worker();
    hud_mounted.store(false, std::memory_order_release);
    hud->init(vfs, manifest.world_name, default_world_name, manifest.mlp_stem, game_id);
    hud_mounted.store(true, std::memory_order_release);
  }
  world_loaded.store(true, std::memory_order_release);
  world_static_only = static_preload_only && !is_circuit;
  return true;
}

extern "C" {

SHIFT_RENDER_API int32_t shift_render_get_title_caps(uint32_t title_id, ShiftTitleCapabilities* out_caps) {
  if (!out_caps) return -1;
  shift::forzatech_render::fill_title_capabilities(static_cast<ShiftTitleId>(title_id), *out_caps);
  return 0;
}

SHIFT_RENDER_API int32_t shift_render_mount_content(ShiftRenderContext* ctx, const ShiftContentMountDesc* mount,
                                                    char* err_buf, size_t err_cap) {
  if (!ctx || !mount || !mount->game_root || !*mount->game_root) {
    shift::forzatech_render::copy_error_str("invalid mount descriptor", err_buf, err_cap);
    return -1;
  }
  const std::filesystem::path game_root(mount->game_root);
  const std::filesystem::path tu_path =
      (mount->tu_path && *mount->tu_path) ? std::filesystem::path(mount->tu_path) : std::filesystem::path();
  const std::filesystem::path dlc_dir =
      (mount->dlc_dir && *mount->dlc_dir) ? std::filesystem::path(mount->dlc_dir) : std::filesystem::path();
  const std::filesystem::path disc2_path =
      (mount->disc2_path && *mount->disc2_path) ? std::filesystem::path(mount->disc2_path) : std::filesystem::path();
  std::string err;
  if (!shift::forzatech_render::mount_forzatech_content(ctx->vfs, game_root, tu_path.empty() ? nullptr : &tu_path,
                                                        dlc_dir.empty() ? nullptr : &dlc_dir, &err,
                                                        disc2_path.empty() ? nullptr : &disc2_path)) {
    shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
    return -2;
  }
  const uint32_t nmods = std::min<uint32_t>(mount->mod_root_count, SHIFT_RENDER_MAX_EXTRA_ROOTS);
  for (uint32_t i = 0; i < nmods; ++i) {
    if (mount->mod_roots[i] && *mount->mod_roots[i]) {
      if (auto dm = shift::vfs::DirectoryMount::open(std::filesystem::path(mount->mod_roots[i]))) {
        ctx->vfs.mount(std::move(dm), shift::vfs::MountLayer::kUserMod, int32_t(i));
      }
    }
  }
  ctx->title_id =
      shift::forzatech_render::resolve_title_id(ctx->vfs, mount->title_id, mount->game_id, mount->world_name);
  ctx->game_id = shift::forzatech_render::title_id_to_game_id(ctx->title_id);
  // Publish VFS immediately (<10 ms with lazy DirectoryMount) so concurrent Title Screen UI4
  // frames resolve fonts/textures/pressstart.wmv while Phase-2 3D world/shader init runs below.
  ctx->vfs_mounted.store(true, std::memory_order_release);
  const auto layout = ::ft360::forza360_layout_for_id(ctx->game_id);
  ctx->default_world_name = shift::core::lower_ascii(layout.default_track);
  ctx->active_world_name = ctx->default_world_name;
  ctx->mat_profile = world::material_profile_for_game(ctx->game_id);
  auto sql_cat = std::make_unique<shift::catalog::ForzaSqliteCatalog>();
  if (!sql_cat->load_from_vfs(ctx->vfs, layout, &err)) {
    shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
    return -3;
  }
  if (ctx->game_id == "fm3" || ctx->game_id == "fm4") {
    shift::forzatech_render::apply_fm3_catalog_overlays(ctx->vfs, *sql_cat);
  }
  ctx->active_tod_index = mount->tod_index;
  ShiftTitleCapabilities caps{};
  shift::forzatech_render::fill_title_capabilities(ctx->title_id, caps);
  ctx->fallback_car_media = caps.fallback_car_media;
  if (!sql_cat->cars().empty() && !sql_cat->cars().front().media_name.empty()) {
    ctx->fallback_car_media = sql_cat->cars().front().media_name;
  }
  ctx->catalog = std::move(sql_cat);
  ctx->scene->set_vfs(&ctx->vfs);
  if (ctx->livery) ctx->livery->set_vfs(&ctx->vfs);
  ctx->content_mounted = true;
  // Set horizon_only BEFORE initializing SceneHost so FM3/FM4 compile pipelines ONCE.
  const bool horizon_only = (ctx->title_id == SHIFT_TITLE_FH1 || ctx->title_id == SHIFT_TITLE_FH2);
  const bool was_init = ctx->scene_initialized;
  const bool prev_horizon = carview::world_gpu_detail::is_horizon_title_only(&ctx->renderer);
  carview::world_gpu_detail::set_horizon_title_only(&ctx->renderer, horizon_only);
  if (!ctx->ensure_scene_initialized(err)) {
    shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
    return -5;
  }
  if (auto* sr = ctx->scene->showroom()) {
    if (was_init && prev_horizon != horizon_only) {
      std::string pipe_err;
      (void)sr->rebuild_msaa_pipelines(pipe_err);
    }
    carview::shadow_tree::set_tree_crown_cap_enabled(sr, ctx->title_id != SHIFT_TITLE_FH2);
    std::string cl_err;
    (void)carview::upload_carlights_from_vfs(*sr, ctx->vfs, cl_err);
    (void)carview::load_driver_assets_from_vfs(*sr, ctx->vfs);
  }
  ctx->car_streamer.start(&ctx->vfs, ctx->catalog.get(), &ctx->renderer, ctx->fallback_car_media);
  if (mount->stream_radius_m > 0.0f) ctx->stream_radius_m = double(mount->stream_radius_m);
  const std::string init_world = combine_world_and_ribbon(mount->world_name, mount->ribbon_name);
  if (!init_world.empty()) {
    const bool static_only = (mount->initial_focus_x == 0.0 && mount->initial_focus_z == 0.0);
    if (!ctx->open_world_internal(init_world, mount->initial_focus_x, mount->initial_focus_z, static_only, err)) {
      shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
      return -4;
    }
  } else {
    (void)ctx->open_world_internal(ctx->default_world_name, 0.0, 0.0, /*static_preload_only=*/true, err);
  }
  return 0;
}

SHIFT_RENDER_API int32_t shift_render_set_world(ShiftRenderContext* ctx, const char* world_name, double focus_x,
                                                double focus_z, char* err_buf, size_t err_cap) {
  if (!ctx || !world_name || !*world_name) {
    shift::forzatech_render::copy_error_str("invalid world_name", err_buf, err_cap);
    return -1;
  }
  std::string err;
  if (!ctx->open_world_internal(world_name, focus_x, focus_z, /*static_preload_only=*/false, err)) {
    shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
    return -2;
  }
  return 0;
}

}  // extern "C"
