// C ABI context hosting Shift Engine's Renderer + SceneHost + FH1 world/cars.
#include "shift/forzatech_render_api.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "borrowed_renderer.h"
#include "forzatech_car_streamer.h"
#include "forzatech_content_mount.h"
#include "forzatech_context_internal.h"
#include "forzatech_fmv_bridge.h"
#include "forzatech_hud.h"
#include "forzatech_livery_bridge.h"
#include "forzatech_post_sync.h"
#include "forzatech_world_life.h"
#include "render/scene_host.h"
#include "render/scene_host_visual.h"
#include "render/tod_post_sync.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "world/material_profile.h"
#include "world/sky_lighting.h"
#include "world/tod.h"
#include "world/world_backend.h"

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

cars::PaintFinish map_paint_finish(uint8_t finish) {
  switch (finish) {
    case 0u:
      return cars::PaintFinish::kNormal;
    case 2u:
      return cars::PaintFinish::kMatte;
    case 3u:
      return cars::PaintFinish::kTwoTone;
    case 4u:
      return cars::PaintFinish::kChrome;
    case 5u:
      return cars::PaintFinish::kCarbon;
    default:
      return cars::PaintFinish::kMetallic;
  }
}

}  // namespace

ShiftRenderContext::ShiftRenderContext()
    : livery(std::make_unique<shift::forzatech_render::ForzaTechLiveryBridge>()),
      fmv(std::make_unique<shift::forzatech_render::ForzaTechFmvBridge>()),
      hud(std::make_unique<shift::forzatech_render::ForzaTechHud>()) {}
ShiftRenderContext::~ShiftRenderContext() = default;

void ShiftRenderContext::build_driving_line_ribbon(const ShiftDrivingLineVertex* verts, uint32_t count) {
  line_scratch.clear();
  if (!verts || count < 2u) return;
  const uint32_t n = std::min(count, 256u);
  line_scratch.reserve(size_t(n - 1u) * 6u);
  constexpr float kHalfW = 0.55f;
  for (uint32_t i = 0; i + 1u < n; ++i) {
    const auto& a = verts[i];
    const auto& b = verts[i + 1u];
    const float dx = b.position[0] - a.position[0];
    const float dz = b.position[2] - a.position[2];
    const float len = std::sqrt(dx * dx + dz * dz);
    if (len < 0.05f || len > 40.0f) continue;
    const float rx = (dz / len) * kHalfW;
    const float rz = (-dx / len) * kHalfW;
    auto mk = [](float x, float y, float z, float u, float v, const float c[4]) {
      world::SkidVertex sv{};
      sv.pos = {x, y + 0.06f, z};
      sv.normal = {0.0f, 1.0f, 0.0f};
      sv.uv = {u, v};
      sv.rgba = {uint8_t(std::clamp(c[0], 0.0f, 1.0f) * 255.0f), uint8_t(std::clamp(c[1], 0.0f, 1.0f) * 255.0f),
                 uint8_t(std::clamp(c[2], 0.0f, 1.0f) * 255.0f), uint8_t(std::clamp(c[3], 0.0f, 1.0f) * 255.0f)};
      return sv;
    };
    const auto lb = mk(a.position[0] - rx, a.position[1], a.position[2] - rz, 0.0f, 0.0f, a.color_rgba);
    const auto rb = mk(a.position[0] + rx, a.position[1], a.position[2] + rz, 1.0f, 0.0f, a.color_rgba);
    const auto rf = mk(b.position[0] + rx, b.position[1], b.position[2] + rz, 1.0f, 1.0f, b.color_rgba);
    const auto lf = mk(b.position[0] - rx, b.position[1], b.position[2] - rz, 0.0f, 1.0f, b.color_rgba);
    line_scratch.push_back(lb);
    line_scratch.push_back(rb);
    line_scratch.push_back(rf);
    line_scratch.push_back(lb);
    line_scratch.push_back(rf);
    line_scratch.push_back(lf);
  }
}

void ShiftRenderContext::drain_one_baked_car(std::string& err) {
  shift::forzatech_render::ReadyCarBake ready{};
  if (!car_streamer.try_pop_ready(ready)) return;
  if (car_asset_by_key.count(ready.key) != 0u) return;
  carview::LoadedCarStats stats{};
  size_t idx = 0;
  if (ready.ok &&
      scene->upload_prebaked_car(std::move(ready.bundle), ready.prefer_slod, ready.for_player, stats, idx, err)) {
    car_asset_by_key[ready.key] = idx;
    return;
  }
  const std::array<float, 3> fallback_paint{0.6f, 0.6f, 0.6f};
  if (scene->upload_procedural_car(ready.media_name, fallback_paint, stats, idx, err)) {
    car_asset_by_key[ready.key] = idx;
  }
}

void ShiftRenderContext::build_car_poses(const ShiftFrameDesc& frame, std::string& err) {
  for (int drained = 0; drained < 2; ++drained) {
    drain_one_baked_car(err);
  }
  pose_scratch.clear();
  pose_scratch.reserve(frame.car_count);
  for (uint32_t i = 0; i < frame.car_count; ++i) {
    const ShiftCarState& src = frame.cars[i];
    const size_t asset_idx = resolve_car_asset(src, err);
    if (asset_idx == SIZE_MAX) continue;
    if (src.is_player && src.has_paint_override) {
      const std::array<float, 3> rgb{src.paint_rgb[0], src.paint_rgb[1], src.paint_rgb[2]};
      if (asset_idx != last_paint_asset || rgb != last_paint_rgb || src.paint_finish != last_paint_finish) {
        scene->set_player_body_paint(asset_idx, rgb, map_paint_finish(src.paint_finish));
        last_paint_asset = asset_idx;
        last_paint_rgb = rgb;
        last_paint_finish = src.paint_finish;
      }
    }
    carview::GpuCarPose dst{};
    dst.asset_index = asset_idx;
    dst.orientation = {src.orientation_quat[0], src.orientation_quat[1], src.orientation_quat[2],
                       src.orientation_quat[3]};
    // src.position is the physics wheel-hub plane origin (CG minus live CG-to-hub height);
    // drop by this car's exact tyre outer radius along chassis up so tyres sit flush on the road
    // when SceneHost::model_to_world_d applies car().lift internally.
    float wheel_rad = 0.0f;
    if (auto wit = car_wheel_rad_by_asset.find(asset_idx); wit != car_wheel_rad_by_asset.end()) {
      wheel_rad = wit->second;
    } else {
      std::array<std::array<float, 3>, 4> wheel_centres{};
      if (scene->car_wheel_geometry(asset_idx, wheel_centres, wheel_rad)) {
        const float mean_r = 0.5f * (wheel_centres[0][1] + wheel_centres[2][1]);
        if (std::isfinite(mean_r) && mean_r > 0.22f && mean_r < 0.75f) wheel_rad = mean_r;
        car_wheel_rad_by_asset[asset_idx] = wheel_rad;
      } else {
        wheel_rad = (src.wheels[0].radius > 0.20f && src.wheels[0].radius < 0.75f) ? src.wheels[0].radius : 0.31f;
      }
    }
    const drive::Vec3 up_axis = drive::rotate(dst.orientation, {0.0, 1.0, 0.0});
    dst.position = {src.position[0] - up_axis.x * double(wheel_rad), src.position[1] - up_axis.y * double(wheel_rad),
                    src.position[2] - up_axis.z * double(wheel_rad)};
    dst.paint = {src.paint_rgb[0], src.paint_rgb[1], src.paint_rgb[2]};
    dst.brake_glow_front = src.brake_glow_front;
    dst.brake_glow_rear = src.brake_glow_rear;
    dst.active_aero_deploy = src.active_aero_deploy;
    dst.steer_wheel_rad = src.steer_wheel_rad;
    dst.is_cockpit_view = src.is_cockpit_view != 0u;
    dst.has_wheel_suspension = src.has_wheel_suspension != 0u;
    dst.fade_alpha = src.fade_alpha > 0.0f ? src.fade_alpha : 1.0f;
    dst.has_lamp_vectors = src.has_lamp_vectors != 0u;
    std::memcpy(dst.lamp_vectors.dynamic_lights_amount, src.dynamic_lights_amount, sizeof(src.dynamic_lights_amount));
    std::memcpy(dst.lamp_vectors.dynamic_lights_2, src.dynamic_lights_2, sizeof(src.dynamic_lights_2));
    std::memcpy(dst.lamp_vectors.dynamic_lights_3, src.dynamic_lights_3, sizeof(src.dynamic_lights_3));
    dst.headlights_on = src.dynamic_lights_2[0] > 0.5f;
    dst.brake_lights_on = src.dynamic_lights_amount[0] > 0.5f;
    dst.reverse_lights_on = src.dynamic_lights_amount[1] > 0.5f;
    for (int w = 0; w < 4; ++w) {
      dst.wheels[w].local_centre = {src.wheels[w].local_centre[0], src.wheels[w].local_centre[1],
                                    src.wheels[w].local_centre[2]};
      dst.wheels[w].steer_rad = src.wheels[w].steer_rad;
      dst.wheels[w].spin_rad = src.wheels[w].spin_rad;
      dst.wheels[w].radius = src.wheels[w].radius > 0.05f ? src.wheels[w].radius : 0.33f;
      dst.wheels[w].right_side = src.wheels[w].right_side != 0u;
      dst.wheels[w].omega_rad_s = src.wheels[w].omega_rad_s;
    }
    pose_scratch.push_back(dst);
  }
}

size_t ShiftRenderContext::resolve_car_asset(const ShiftCarState& cs, std::string& error) {
  std::string media = cs.media_name[0] ? std::string(cs.media_name) : std::string();
  if (media.empty() && catalog && cs.car_id > 0) {
    if (const auto* entry = catalog->find_car(cs.car_id)) media = entry->media_name;
  }
  if (media.empty()) media = "cor_corrado_95";
  const std::string key = shift::core::lower_ascii(media) + (cs.prefer_slod ? ":slod" : ":hi");
  auto it = car_asset_by_key.find(key);
  if (it != car_asset_by_key.end()) {
    car_asset_by_stable_id[cs.stable_id] = it->second;
    return it->second;
  }
  if (content_mounted && catalog) {
    car_streamer.enqueue(key, media, cs.prefer_slod != 0u, cs.is_player != 0u);
    return SIZE_MAX;
  }
  carview::LoadedCarStats stats{};
  size_t idx = 0;
  const std::array<float, 3> paint{cs.paint_rgb[0], cs.paint_rgb[1], cs.paint_rgb[2]};
  if (scene->upload_procedural_car(media, paint, stats, idx, error)) {
    car_asset_by_key[key] = idx;
    car_asset_by_stable_id[cs.stable_id] = idx;
    return idx;
  }
  return SIZE_MAX;
}

void ShiftRenderContext::update_tod_and_lut(const ShiftFrameDesc& frame, const float vp[16]) {
  if (!sky_model) return;
  const double eye_x = frame.eye_d[0];
  const double eye_z = frame.eye_d[2];
  double hour = std::fmod(double(frame.time_of_day_sec) / 3600.0, 24.0);
  if (hour < 0.0) hour += 24.0;
  tod_clock.set_hour(hour);
  if (has_tod) {
    tod_state = tod_system.evaluate(tod_clock);
    // FH1 Colorado uses live TimeOfDayA SunPos for both lighting and shadows;
    // TrackSettings.xml OverrideShadowLightDirection is a static-track leftover.
    tod_state.shadow_light_dir = {};
    carview::update_post_zone_blender(zone_blender, tod_system, float(eye_x), float(eye_z), frame.dt_sec,
                                      last_lut_zone < 0);
    carview::apply_zone_fog_to_tod(tod_state, zone_blender);
    carview::apply_tunnel_and_sun_bounds_to_tod(tod_state, tod_system.post_config, 0.0f);
    float wx = 1.0f, wz = 0.0f;
    carview::normalize_wind_direction_xz(tod_system.post_config, wx, wz);
    scene->set_wind_direction(wx, wz);
    scene->set_moon_phase(tod_clock.moon_phase());
  }
  sky_sample = sky_model->evaluate(float(hour));
  if (has_tod && has_tod_lut) {
    const int zone = tod_system.zones.find_zone(eye_x, eye_z);
    if (zone != last_lut_zone || std::fabs(tod_state.day_color_grade - last_lut_day) > 0.01f ||
        std::fabs(tod_state.night_color_grade - last_lut_night) > 0.01f) {
      const auto target =
          world::ColorLut16::blend(tod_system.zones.day_lut_for(zone), tod_system.zones.night_lut_for(zone),
                                   tod_state.day_color_grade, tod_state.night_color_grade);
      if (last_lut_zone < 0) {
        lut_blender.snap(target);
      } else {
        (void)lut_blender.update(target, std::clamp(frame.dt_sec, 0.001f, 0.25f));
      }
      renderer.set_post_lut(lut_blender.current.rgba);
      last_lut_zone = zone;
      last_lut_day = tod_state.day_color_grade;
      last_lut_night = tod_state.night_color_grade;
    }
  }
  const bool is_cockpit = (frame.car_count > 0u && frame.cars && frame.cars[0].is_cockpit_view != 0u);
  float player_speed = 0.0f;
  if (frame.car_count > 0u && frame.cars) {
    const auto& v = frame.cars[0].velocity;
    player_speed = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  }
  if (has_tod) {
    auto ps = renderer.post_settings();
    shift::forzatech_render::sync_fh1_tod_post_settings(
        tod_system, tod_state, zone_blender, has_tod_lut || has_disc_lut, is_cockpit, frame.is_paused != 0u,
        player_speed, frame.dt_sec, frame.real_time_sec, frame.near_plane > 0.0f ? frame.near_plane : 0.25f, vp,
        frame.proj00, frame.proj11, ps);
    renderer.set_post_settings(ps);
  } else {
    auto ps = renderer.post_settings();
    ps.backdrop_blur = frame.is_paused != 0u;
    ps.dof_max_blur = frame.is_paused ? 0.65f : 0.0f;
    ps.time_sec = frame.real_time_sec;
    renderer.set_post_settings(ps);
  }
}

bool ShiftRenderContext::open_world_internal(const std::string& world_name, double focus_x, double focus_z,
                                             std::string& error) {
  if (!content_mounted) {
    error = "content not mounted";
    return false;
  }
  scene->shutdown_async_world_stream();
  bool is_showroom = false;
  auto manifest = shift::forzatech_render::select_world_manifest(world_name, is_showroom);
  const double rad = is_showroom ? 200.0 : stream_radius_m;
  const double fx = (focus_x != 0.0 || focus_z != 0.0) ? focus_x : double(manifest.default_spawn[0]);
  const double fz = (focus_x != 0.0 || focus_z != 0.0) ? focus_z : double(manifest.default_spawn[2]);

  auto ow = std::make_unique<world::OpenWorldBackend>();
  if (!ow->open_from_vfs(vfs, manifest, fx, fz, rad, &error)) return false;

  backend = std::move(ow);
  showroom_mode = is_showroom;
  active_world_name = world_name.empty() ? "colorado" : world_name;
  scene->set_showroom_interior(is_showroom);

  has_tod = false;
  has_tod_lut = false;
  has_disc_lut = false;
  last_lut_zone = -1;
  if (!is_showroom) {
    const std::string tod_dir = shift::core::iequals_ascii(active_world_name, "coloradodirt")
                                    ? "media/tracks/coloradodirt"
                                    : "media/tracks/colorado";
    if (tod_system.load_from_vfs(vfs, tod_dir, nullptr) ||
        tod_system.load_from_vfs(vfs, "media/tracks/colorado", nullptr)) {
      has_tod = true;
      has_tod_lut = !tod_system.zones.luts.empty();
    }
    shift::forzatech_render::load_disc_color_luts(vfs, tod_dir, *scene, has_disc_lut);
    scene->set_external_post_lut_active(has_tod_lut);
    if (!tod_system.sky_assets.loaded() && !sky_assets.loaded()) {
      (void)sky_assets.load_from_vfs(vfs, "media/realtimesky.zip", nullptr);
    }
  }
  sky_model = world::create_sky_lighting_model(backend->manifest(), &backend->lighting(), world::IblTodPreset::kNoon,
                                               has_tod ? &tod_system : nullptr);
  sky_sample = sky_model->evaluate(12.5f);
  const auto* rtsky =
      tod_system.sky_assets.loaded() ? &tod_system.sky_assets : (sky_assets.loaded() ? &sky_assets : nullptr);
  if (rtsky) (void)scene->upload_sky_assets(rtsky, error);
  (void)scene->upload_sky_dome(sky_sample, error);

  size_t world_tris = 0, world_tex = 0;
  if (!scene->upload_world(*backend, mat_profile, nullptr, vfs, world_tris, world_tex, error)) return false;
  scene->set_material_and_lighting(mat_profile, &backend->lighting());
  scene->set_world_fade(150.0f, 35.0f, 480.0f, 560.0f);
  world_life.init(mounted_game_root, active_world_name, showroom_mode, has_tod ? &tod_system : nullptr,
                  &backend->lighting(), *scene);
  if (hud) hud->init(vfs, mounted_game_root, active_world_name);
  return true;
}

extern "C" {

SHIFT_RENDER_API int32_t shift_render_create(const ShiftBorrowedVulkanDesc* vk_desc, ShiftRenderContext** out_ctx,
                                             char* err_buf, size_t err_cap) {
  if (!vk_desc || !out_ctx) {
    copy_error("null argument to shift_render_create", err_buf, err_cap);
    return -1;
  }
  if (vk_desc->abi_version != SHIFT_FORZATECH_RENDER_ABI_VERSION) {
    copy_error("ABI version mismatch in ShiftBorrowedVulkanDesc", err_buf, err_cap);
    return -2;
  }
  auto ctx = std::make_unique<ShiftRenderContext>();
  std::string err;
  if (!carview::BorrowedVulkanBridge::init_borrowed(ctx->renderer, *vk_desc, ctx->lum, err)) {
    copy_error(err, err_buf, err_cap);
    return -3;
  }
  ctx->scene = std::make_unique<carview::SceneHost>(ctx->renderer);
  if (!ctx->scene->init(err)) {
    carview::BorrowedVulkanBridge::shutdown_lum_readback(ctx->renderer, ctx->lum);
    copy_error(err, err_buf, err_cap);
    return -4;
  }
  ctx->sky_model = world::create_sky_lighting_model(world::make_fh1_colorado_manifest(), nullptr,
                                                    world::IblTodPreset::kNoon, nullptr);
  ctx->sky_sample = ctx->sky_model->evaluate(12.5f);
  (void)ctx->scene->upload_sky_dome(ctx->sky_sample, err);
  *out_ctx = ctx.release();
  return 0;
}

SHIFT_RENDER_API void shift_render_destroy(ShiftRenderContext* ctx) {
  if (!ctx) return;
  std::unique_ptr<ShiftRenderContext> owned(ctx);
  owned->car_streamer.stop();
  if (owned->scene) {
    owned->scene->shutdown_async_world_stream();
    owned->scene->shutdown();
    owned->scene.reset();
  }
  if (owned->fmv) owned->fmv->shutdown_gpu(owned->renderer);
  carview::BorrowedVulkanBridge::shutdown_lum_readback(owned->renderer, owned->lum);
}

SHIFT_RENDER_API int32_t shift_render_mount_content(ShiftRenderContext* ctx, const ShiftContentMountDesc* mount,
                                                    char* err_buf, size_t err_cap) {
  if (!ctx || !mount || !mount->game_root || !*mount->game_root) {
    copy_error("invalid mount descriptor", err_buf, err_cap);
    return -1;
  }
  std::filesystem::path game_root(mount->game_root);
  std::filesystem::path tu_path =
      (mount->tu_path && *mount->tu_path) ? std::filesystem::path(mount->tu_path) : std::filesystem::path();
  std::filesystem::path dlc_dir =
      (mount->dlc_dir && *mount->dlc_dir) ? std::filesystem::path(mount->dlc_dir) : std::filesystem::path();
  const auto* tu_ptr = tu_path.empty() ? nullptr : &tu_path;
  const auto* dlc_ptr = dlc_dir.empty() ? nullptr : &dlc_dir;
  std::string err;
  if (!shift::forzatech_render::mount_forzatech_content(ctx->vfs, game_root, tu_ptr, dlc_ptr, &err)) {
    copy_error(err, err_buf, err_cap);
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
  auto sql_cat = std::make_unique<shift::catalog::ForzaSqliteCatalog>();
  if (!sql_cat->load_from_vfs(ctx->vfs, ::ft360::forza360_layout_fh1(), &err)) {
    copy_error(err, err_buf, err_cap);
    return -3;
  }
  ctx->catalog = std::move(sql_cat);
  ctx->mounted_game_root = game_root;
  if (ctx->livery) ctx->livery->set_game_root(game_root);
  ctx->content_mounted = true;
  ctx->car_streamer.start(&ctx->vfs, ctx->catalog.get());
  if (mount->stream_radius_m > 0.0f) ctx->stream_radius_m = double(mount->stream_radius_m);
  const std::string wname = (mount->world_name && *mount->world_name) ? std::string(mount->world_name) : "colorado";
  if (!ctx->open_world_internal(wname, mount->initial_focus_x, mount->initial_focus_z, err)) {
    copy_error(err, err_buf, err_cap);
    return -4;
  }
  return 0;
}

SHIFT_RENDER_API int32_t shift_render_set_world(ShiftRenderContext* ctx, const char* world_name, double focus_x,
                                                double focus_z, char* err_buf, size_t err_cap) {
  if (!ctx || !world_name || !*world_name) {
    copy_error("invalid world_name", err_buf, err_cap);
    return -1;
  }
  std::string err;
  if (!ctx->open_world_internal(world_name, focus_x, focus_z, err)) {
    copy_error(err, err_buf, err_cap);
    return -2;
  }
  return 0;
}

SHIFT_RENDER_API int32_t shift_render_prewarm(ShiftRenderContext* ctx, uint32_t width, uint32_t height,
                                              uint32_t color_format, char* err_buf, size_t err_cap) {
  if (!ctx) return -1;
  std::string err;
  const auto fmt = color_format ? static_cast<VkFormat>(color_format) : VK_FORMAT_A2B10G10R10_UNORM_PACK32;
  if (!carview::BorrowedVulkanBridge::ensure_target_format_and_size(ctx->renderer, width, height, fmt, err)) {
    copy_error(err, err_buf, err_cap);
    return -2;
  }
  return 0;
}

SHIFT_RENDER_API void shift_render_set_car_damage(ShiftRenderContext* ctx, uint64_t stable_id, float body_dirt,
                                                  float tyre_dirt, float overall_damage, uint32_t detached_mask) {
  if (!ctx || !ctx->scene) return;
  (void)stable_id;
  drive::CarDamageState dmg{};
  dmg.mode = (overall_damage > 0.001f || detached_mask != 0u) ? drive::DamageMode::kCosmetic : drive::DamageMode::kNone;
  dmg.body_dirt = std::clamp(body_dirt, 0.0f, 1.0f);
  dmg.tyre_dirt = std::clamp(tyre_dirt, 0.0f, 1.0f);
  const float ov = std::clamp(overall_damage, 0.0f, 1.0f);
  dmg.zone_front = ov;
  dmg.zone_rear = ov;
  dmg.zone_left = ov;
  dmg.zone_right = ov;
  dmg.zone_roof = ov * 0.5f;
  dmg.scratch_amount = ov;
  dmg.glass_crack = ov * 0.6f;
  dmg.front_bumper_detached = (detached_mask & (1u << 0)) != 0u;
  dmg.rear_bumper_detached = (detached_mask & (1u << 1)) != 0u;
  dmg.left_mirror_detached = (detached_mask & (1u << 2)) != 0u;
  dmg.right_mirror_detached = (detached_mask & (1u << 3)) != 0u;
  dmg.wing_detached = (detached_mask & (1u << 4)) != 0u;
  carview::apply_scene_damage_state(*ctx->scene, dmg);
}

SHIFT_RENDER_API int32_t shift_render_record_frame(ShiftRenderContext* ctx, const ShiftFrameDesc* frame,
                                                   const ShiftRenderTargetDesc* target,
                                                   ShiftRenderFrameOutput* out_info, char* err_buf, size_t err_cap) {
  if (!ctx || !ctx->scene || !frame || !target || !target->cmd || !target->color_image || !target->color_view) {
    copy_error("invalid argument to shift_render_record_frame", err_buf, err_cap);
    return -1;
  }
  std::string err;
  float vp_f[16]{};
  for (int i = 0; i < 16; ++i) vp_f[i] = float(frame->view_proj_d[i]);
  ctx->update_tod_and_lut(*frame, vp_f);

  const drive::Ground* active_ground = ctx->backend ? ctx->backend->collision().ground() : nullptr;
  if (ctx->backend && !ctx->showroom_mode) {
    double focus_x = frame->eye_d[0];
    double focus_z = frame->eye_d[2];
    double vel_x = 0.0, vel_z = 0.0;
    if (frame->cars && frame->car_count > 0u) {
      focus_x = frame->cars[0].position[0];
      focus_z = frame->cars[0].position[2];
      vel_x = double(frame->cars[0].velocity[0]);
      vel_z = double(frame->cars[0].velocity[2]);
    }
    ctx->scene->request_async_world_stream(ctx->backend.get(), focus_x, focus_z, vel_x, vel_z, ctx->stream_radius_m);
    const drive::Ground* stream_ground = nullptr;
    bool swapped = false;
    ctx->scene->poll_async_world_stream(stream_ground, &swapped);
    if (stream_ground) active_ground = stream_ground;
    if (swapped) ctx->world_life.on_world_stream_swapped(*ctx->scene);
  }

  ctx->build_car_poses(*frame, err);

  if (ctx->has_checkpoints_ || frame->checkpoint_count > 0u) {
    ctx->checkpoint_scratch.clear();
    for (uint32_t i = 0; i < frame->checkpoint_count; ++i) {
      const ShiftCheckpointState& c = frame->checkpoints[i];
      ctx->checkpoint_scratch.push_back({{c.center[0], c.center[1], c.center[2]},
                                         c.heading_rad,
                                         c.width_m,
                                         {c.accent_rgb[0], c.accent_rgb[1], c.accent_rgb[2]},
                                         c.is_finish != 0u});
    }
    ctx->scene->set_checkpoints(ctx->checkpoint_scratch);
    ctx->has_checkpoints_ = frame->checkpoint_count > 0u;
  }
  if (ctx->has_driving_line_ || frame->driving_line_vertex_count > 0u) {
    ctx->build_driving_line_ribbon(frame->driving_line_vertices, frame->driving_line_vertex_count);
    ctx->scene->set_racing_line(ctx->line_scratch);
    ctx->has_driving_line_ = frame->driving_line_vertex_count > 0u;
  }

  const float tod_hours = std::fmod(std::max(frame->time_of_day_sec, 0.0f), 86400.0f) / 3600.0f;
  ctx->last_tod_hours = tod_hours;
  if (frame->cars && frame->car_count > 0u) {
    ctx->last_world_pos = {float(frame->cars[0].position[0]), float(frame->cars[0].position[1]),
                           float(frame->cars[0].position[2])};
  } else {
    ctx->last_world_pos = {float(frame->eye_d[0]), float(frame->eye_d[1]), float(frame->eye_d[2])};
  }
  ctx->world_life.update_and_push(*frame, tod_hours, {1.0f, 0.0f, 0.0f}, active_ground, ctx->renderer, *ctx->scene);

  ctx->renderer.set_temporal_freeze(frame->is_paused != 0u);
  ctx->scene->set_rearview_mirror(frame->rearview_mirror_enabled != 0u, frame->mirror_vp,
                                  {frame->mirror_eye[0], frame->mirror_eye[1], frame->mirror_eye[2]});

  const std::array<float, 3> eye_f{float(frame->eye_d[0]), float(frame->eye_d[1]), float(frame->eye_d[2])};
  const std::array<double, 3> eye_d{frame->eye_d[0], frame->eye_d[1], frame->eye_d[2]};
  ctx->renderer.set_camera_projection(frame->near_plane > 0.0f ? frame->near_plane : 0.25f,
                                      frame->far_plane > 0.0f ? frame->far_plane : 20000.0f, frame->proj00,
                                      frame->proj11);
  ctx->renderer.set_camera_vp(vp_f, frame->jitter_uv_x, frame->jitter_uv_y);
  ctx->scene->set_frame_state(vp_f, eye_f, ctx->sky_sample, ctx->pose_scratch, ctx->has_tod ? &ctx->tod_state : nullptr,
                              frame->real_time_sec, frame->view_proj_d, &eye_d);

  carview::FrameConstants fc{};
  std::memcpy(fc.view_projection, vp_f, sizeof(vp_f));
  const auto& sun_dir = ctx->has_tod ? ctx->tod_state.sun_dir : ctx->sky_sample.sun_direction;
  fc.light_direction[0] = sun_dir[0];
  fc.light_direction[1] = sun_dir[1];
  fc.light_direction[2] = sun_dir[2];
  fc.eye[0] = eye_f[0];
  fc.eye[1] = eye_f[1];
  fc.eye[2] = eye_f[2];

  if (ctx->hud) ctx->hud->build_and_push(*frame, target->width, target->height, ctx->renderer);

  ShiftRenderFrameOutput info{};
  if (!carview::BorrowedVulkanBridge::record_borrowed_frame(ctx->renderer, ctx->lum, *target, fc,
                                                            frame->want_motion_vectors != 0u, info, err)) {
    copy_error(err, err_buf, err_cap);
    return -2;
  }
  info.loaded_world_chunks = static_cast<uint32_t>(ctx->scene->world_chunk_count());
  info.loaded_car_assets = static_cast<uint32_t>(ctx->scene->loaded_car_asset_count());
  info.world_streaming_active = ctx->scene->is_async_world_streaming() ? 1u : 0u;
  if (out_info) *out_info = info;
  return 0;
}

SHIFT_RENDER_API int32_t shift_render_set_quality(ShiftRenderContext* ctx, uint32_t msaa, uint32_t shadow_size,
                                                  uint32_t shadow_cascades, uint8_t rt_mode, uint8_t quality_preset,
                                                  char* err_buf, size_t err_cap) {
  if (!ctx) return -1;
  std::string err;
  auto g = ctx->renderer.graphics_settings();
  carview::BorrowedVulkanBridge::apply_quality_preset(g, quality_preset, rt_mode, msaa);
  ctx->renderer.set_graphics_settings(g);
  if (msaa > 0u && !ctx->renderer.set_msaa(msaa, err)) {
    copy_error(err, err_buf, err_cap);
    return -2;
  }
  if (shadow_size > 0u) {
    carview::ShadowSettings ss{};
    ss.size = shadow_size;
    ss.cascades = (shadow_cascades == 3u) ? 3u : 2u;
    ss.taps = 4u;
    ss.radius = 60.0f;
    if (!ctx->renderer.reconfigure_shadows(ss, err)) {
      copy_error(err, err_buf, err_cap);
      return -3;
    }
  }
  return 0;
}

SHIFT_RENDER_API void shift_render_trim_caches(ShiftRenderContext* ctx) {
  if (!ctx || !ctx->scene) return;
  ctx->scene->invalidate_async_world_live_keys();
  ctx->renderer.wait_idle();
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
  out_stats->live_particles = ctx->world_life.live_particle_count();
  out_stats->skid_segments = ctx->world_life.skid_segment_count();
  out_stats->crowd_spectators = ctx->scene ? static_cast<uint32_t>(ctx->scene->crowd_spectator_count()) : 0u;
  out_stats->active_debris = ctx->world_life.active_debris_count();
  out_stats->broken_props = ctx->world_life.broken_prop_count();
  out_stats->vram_used_bytes = vram.device_local_usage ? vram.device_local_usage : vram.allocation_bytes;
  out_stats->vram_budget_bytes = vram.device_local_budget;
  out_stats->world_tex_bytes = wt.resident_bytes;
  out_stats->gpu_frame_ms = static_cast<float>(ctx->renderer.gpu_frame_ms());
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
  copy_error(ctx->renderer.device_name(), out_stats->device_name, sizeof(out_stats->device_name));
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
  copy_error(feat, out_stats->features, sizeof(out_stats->features));
  return 0;
}

}  // extern "C"
