// C ABI context hosting Shift Engine's Renderer + SceneHost + FH1 world/cars.
#include "shift/forzatech_render_api.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "borrowed_renderer.h"
#include "forzatech_auth_lighting.h"
#include "forzatech_car_streamer.h"
#include "forzatech_content_mount.h"
#include "forzatech_context_internal.h"
#include "forzatech_fmv_bridge.h"
#include "forzatech_hud.h"
#include "forzatech_livery_bridge.h"
#include "forzatech_parity_dump.h"
#include "forzatech_post_sync.h"
#include "forzatech_prime_async.h"
#include "forzatech_race_helpers.h"
#include "forzatech_world_life.h"
#include "render/scene_host.h"
#include "render/scene_host_visual.h"
#include "render/showroom_damage_deform.h"
#include "render/showroom_driver_variants.h"
#include "render/showroom_studio_lighting.h"
#include "render/showroom_vfs_assets.h"
#include "render/tod_post_sync.h"
#include "render/world_lights.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "world/material_profile.h"
#include "world/sky_lighting.h"
#include "world/tod.h"
#include "world/world_backend.h"

namespace carview {
void set_driver_wristband_color(uint32_t rgba);
}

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
  if (finish == 0u) return cars::PaintFinish::kNormal;
  if (finish == 2u) return cars::PaintFinish::kMatte;
  if (finish == 3u) return cars::PaintFinish::kTwoTone;
  if (finish == 4u) return cars::PaintFinish::kChrome;
  if (finish == 5u) return cars::PaintFinish::kCarbon;
  return cars::PaintFinish::kMetallic;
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

void ShiftRenderContext::drain_one_baked_car(std::string& err) {
  shift::forzatech_render::ReadyCarBake ready{};
  if (!car_streamer.try_pop_ready(ready)) return;
  if (car_asset_by_key.count(ready.key) != 0u) return;
  carview::LoadedCarStats stats{};
  size_t idx = 0;
  if (ready.ok) {
    const bool uploaded =
        ready.uploaded_guest
            ? scene->register_uploaded_guest_car(std::move(ready.bundle), std::move(ready.uploaded_guest),
                                                 ready.prefer_slod, stats, idx, err)
            : scene->upload_prebaked_car(std::move(ready.bundle), ready.prefer_slod, ready.for_player, stats, idx, err);
    if (uploaded) {
      car_asset_by_key[ready.key] = idx;
      return;
    }
  }
  const std::array<float, 3> fallback_paint{0.6f, 0.6f, 0.6f};
  if (scene->upload_procedural_car(ready.media_name, fallback_paint, stats, idx, err)) {
    car_asset_by_key[ready.key] = idx;
  }
}

void ShiftRenderContext::build_car_poses(const ShiftFrameDesc& frame, std::string& err) {
  // Drain ready baked rival cars during pre-race so grid opponents appear on early frames;
  // pace to 1/frame during active driving to keep GPU upload timing smooth.
  const bool burst_drain = (frame.game_mode == 3u || frame.game_mode == 18u) && frame.race_started == 0u;
  const uint32_t max_drain = burst_drain ? std::clamp(frame.car_count, 1u, 16u) : 1u;
  for (uint32_t d = 0u; d < max_drain; ++d) drain_one_baked_car(err);
  pose_scratch.clear();
  pose_scratch.reserve(frame.car_count);
  for (uint32_t i = 0; i < frame.car_count; ++i) {
    const ShiftCarState& src = frame.cars[i];
    const size_t asset_idx = resolve_car_asset(src, err);
    if (asset_idx == SIZE_MAX) continue;
    if (src.is_player) {
      carview::set_driver_hands_mode(src.driver_hands_mode);
      if (src.stable_id != 0u && src.stable_id != player_stable_id) {
        player_stable_id = src.stable_id;
        if (auto vit = car_voxel_damage_by_stable_id.find(player_stable_id);
            vit != car_voxel_damage_by_stable_id.end() && vit->second) {
          scene->set_car_voxel_damage(asset_idx, *vit->second);
        } else {
          auto dit = car_damage_by_stable_id.find(player_stable_id);
          carview::apply_scene_damage_state(
              *scene, dit != car_damage_by_stable_id.end() ? dit->second : drive::CarDamageState{});
        }
      }
      if (src.has_paint_override) {
        const std::array<float, 3> rgb{src.paint_rgb[0], src.paint_rgb[1], src.paint_rgb[2]};
        const int8_t pref_stripe = (src.has_stripe_override == 2u) ? 1 : (src.has_stripe_override == 1u ? 0 : -1);
        if (asset_idx != last_paint_asset || rgb != last_paint_rgb || src.paint_finish != last_paint_finish ||
            src.has_stripe_override != last_paint_stripe) {
          scene->set_player_body_paint(asset_idx, rgb, map_paint_finish(src.paint_finish), pref_stripe);
          last_paint_asset = asset_idx;
          last_paint_rgb = rgb;
          last_paint_finish = src.paint_finish;
          last_paint_stripe = src.has_stripe_override;
        }
      }
    }
    carview::GpuCarPose dst{};
    dst.asset_index = asset_idx;
    dst.orientation = {src.orientation_quat[0], src.orientation_quat[1], src.orientation_quat[2],
                       src.orientation_quat[3]};
    dst.exact_chassis_transform = src.exact_chassis_transform != 0u;
    if (dst.exact_chassis_transform) {
      dst.position = {src.position[0], src.position[1], src.position[2]};
    } else {
      // Offset physics wheel-hub origin by tyre radius (up) and axle midpoint (fwd) to match body model_to_world_d.
      float wheel_rad = 0.0f, wheel_mid_z = 0.0f;
      if (auto wit = car_wheel_rad_by_asset.find(asset_idx); wit != car_wheel_rad_by_asset.end()) {
        wheel_rad = wit->second;
        wheel_mid_z = car_wheel_mid_z_by_asset[asset_idx];
      } else {
        std::array<std::array<float, 3>, 4> wheel_centres{};
        if (scene->car_wheel_geometry(asset_idx, wheel_centres, wheel_rad)) {
          const float mean_r = 0.5f * (wheel_centres[0][1] + wheel_centres[2][1]);
          if (std::isfinite(mean_r) && mean_r > 0.22f && mean_r < 0.75f) wheel_rad = mean_r;
          const float mz = 0.5f * (wheel_centres[0][2] + wheel_centres[2][2]);
          if (std::isfinite(mz)) wheel_mid_z = std::clamp(mz, -0.35f, 0.35f);
          car_wheel_rad_by_asset[asset_idx] = wheel_rad;
          car_wheel_mid_z_by_asset[asset_idx] = wheel_mid_z;
        } else {
          wheel_rad = (src.wheels[0].radius > 0.20f && src.wheels[0].radius < 0.75f) ? src.wheels[0].radius : 0.31f;
        }
      }
      const drive::Vec3 up_axis = drive::rotate(dst.orientation, {0.0, 1.0, 0.0});
      const drive::Vec3 fwd_axis = drive::rotate(dst.orientation, {0.0, 0.0, 1.0});
      dst.position = {src.position[0] - up_axis.x * double(wheel_rad) - fwd_axis.x * double(wheel_mid_z),
                      src.position[1] - up_axis.y * double(wheel_rad) - fwd_axis.y * double(wheel_mid_z),
                      src.position[2] - up_axis.z * double(wheel_rad) - fwd_axis.z * double(wheel_mid_z)};
    }
    dst.paint = {src.paint_rgb[0], src.paint_rgb[1], src.paint_rgb[2]};
    dst.brake_glow_front = src.brake_glow_front;
    dst.brake_glow_rear = src.brake_glow_rear;
    dst.active_aero_deploy = src.active_aero_deploy;
    dst.steer_wheel_rad = src.steer_wheel_rad;
    dst.speed_norm = std::clamp(src.speed_mps / 95.0f, 0.0f, 1.0f);
    dst.tach_norm = std::clamp(src.rpm_norm, 0.0f, 1.0f);
    dst.boost_norm = std::clamp(src.throttle, 0.0f, 1.0f);
    dst.is_cockpit_view = src.is_cockpit_view != 0u;
    dst.has_wheel_suspension = src.has_wheel_suspension != 0u;
    dst.fade_alpha = src.fade_alpha > 0.0f ? src.fade_alpha : 1.0f;
    dst.gear = int(src.gear);
    dst.speed_mps = src.speed_mps;
    dst.handbrake_on = src.handbrake != 0u;
    dst.shifting = src.shifting != 0u;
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

void ShiftRenderContext::push_race_overlays(const ShiftFrameDesc& frame) {
  // Retail FH1 renders checkpoints via ANIM_GPLY_Laser_Checkpoint/.Final_Laser .pgeo beacons
  // inside ForzaTechWorldLife (no procedural yellow arches).
  if (has_checkpoints_) {
    checkpoint_scratch.clear();
    scene->set_checkpoints(checkpoint_scratch);
    has_checkpoints_ = false;
  }
  if (has_driving_line_ || frame.driving_line_vertex_count > 0u) {
    shift::forzatech_render::build_driving_line_ribbon(frame.driving_line_vertices, frame.driving_line_vertex_count,
                                                       line_scratch);
    scene->set_racing_line(line_scratch);
    has_driving_line_ = frame.driving_line_vertex_count > 0u;
  }
}

size_t ShiftRenderContext::resolve_car_asset(const ShiftCarState& cs, std::string& error) {
  if (cs.stable_id != 0u) {
    if (auto fit = car_asset_fast_cache.find(cs.stable_id); fit != car_asset_fast_cache.end() &&
                                                            fit->second.car_id == cs.car_id &&
                                                            fit->second.prefer_slod == cs.prefer_slod)
      return fit->second.asset_idx;
  }
  std::string media = cs.media_name[0] ? std::string(cs.media_name) : std::string();
  if (media.empty() && catalog && cs.car_id > 0)
    if (const auto* entry = catalog->find_car(cs.car_id)) media = entry->media_name;
  if (media.empty()) media = fallback_car_media;
  const std::string key = shift::core::lower_ascii(media) + (cs.prefer_slod ? ":slod" : ":hi");
  if (auto it = car_asset_by_key.find(key); it != car_asset_by_key.end()) {
    car_asset_by_stable_id[cs.stable_id] = it->second;
    if (cs.stable_id != 0u) car_asset_fast_cache[cs.stable_id] = {cs.car_id, cs.prefer_slod, it->second};
    return it->second;
  }
  if (content_mounted && catalog) {
    car_streamer.enqueue(key, media, cs.prefer_slod != 0u, cs.is_player != 0u);
    return SIZE_MAX;
  }
  carview::LoadedCarStats stats{};
  size_t idx = 0;
  if (scene->upload_procedural_car(media, {cs.paint_rgb[0], cs.paint_rgb[1], cs.paint_rgb[2]}, stats, idx, error)) {
    car_asset_by_key[key] = idx;
    car_asset_by_stable_id[cs.stable_id] = idx;
    if (cs.stable_id != 0u) car_asset_fast_cache[cs.stable_id] = {cs.car_id, cs.prefer_slod, idx};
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
  const bool zone_teleported = shift::forzatech_render::compute_zone_teleported(lut_zone_initialized, eye_x, eye_z,
                                                                                last_zone_eye_x, last_zone_eye_z);
  if (has_tod) {
    tod_state = tod_system.evaluate(tod_clock);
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
  }
  sky_sample = sky_model->evaluate(float(hour));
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
  auto ps = renderer.post_settings();
  if (has_tod) {
    const float cb = shift::forzatech_render::advance_cockpit_exposure_blend(
        cockpit_exp_blend, cockpit_exp_initialized, is_cockpit, frame.dt_sec, zone_teleported || showroom_mode);
    shift::forzatech_render::sync_fh1_tod_post_settings(
        tod_system, tod_state, zone_blender, has_tod_lut || has_disc_lut, is_cockpit, cb, frame.is_paused != 0u,
        frame.is_rewinding != 0u, showroom_mode || frame.is_showroom != 0u, frame.camera_mode == 6u,
        frame.post_fx_flags, player_speed, frame.dt_sec, 1.0f, frame.real_time_sec,
        frame.near_plane > 0.0f ? frame.near_plane : 0.25f, vp, frame.proj00, frame.proj11, ps);
    sh_scenarios.apply_frame(frame, float(hour), tod_state, ps);
    scene->set_sh_probe(sh_scenarios.active_sh().c, sh_scenarios.active_sh_blend());
  } else {
    const auto* st = showroom_mode ? carview::active_studio_interior_lighting() : nullptr;
    if (st) {
      carview::apply_studio_interior_post(*st, 0.0, ps);
      ps.lut_enabled = false;
    } else if (backend && backend->kind() == world::WorldKind::kCircuit) {
      shift::forzatech_render::apply_circuit_filmic_post(backend->lighting(), sky_sample.exposure, ps);
    }
    const float mb_min = (game_id == "fm3") ? 6.0f : 12.0f;
    const float mb_span = (game_id == "fm3") ? 22.0f : 55.0f;
    ps.motion_blur = !showroom_mode && ((frame.post_fx_flags & 1u) == 0u) && !frame.is_paused && !frame.is_rewinding &&
                     (player_speed > mb_min);
    ps.motion_blur_strength = ps.motion_blur ? std::clamp((player_speed - mb_min) / mb_span, 0.0f, 1.0f) * 0.85f : 0.0f;
    ps.backdrop_blur = frame.is_paused != 0u;
    ps.dof_max_blur = frame.is_paused ? 0.65f : 0.0f;
    ps.time_sec = frame.real_time_sec;
  }
  for (int k = 0; k < 4; ++k) ps.screen_fade_rgba[k] = std::clamp(frame.screen_fade_rgba[k], 0.0f, 1.0f);
  if (frame.wristband_tier >= 1u && frame.wristband_tier <= 7u) {
    static constexpr uint32_t kHorizonWristbandRgba[8] = {
        0xFFD628FFu, 0xFFD628FFu, 0x28C850FFu, 0x1E88E5FFu, 0xE91E78FFu, 0xFF7014FFu, 0x8E38E8FFu, 0xF5C238FFu,
    };
    carview::set_driver_wristband_color(kHorizonWristbandRgba[frame.wristband_tier]);
  }
  renderer.set_post_settings(ps);
}

bool ShiftRenderContext::open_world_internal(const std::string& world_name, double focus_x, double focus_z,
                                             bool static_preload_only, std::string& error) {
  if (!content_mounted) {
    error = "content not mounted";
    return false;
  }
  cancel_prime_spawn();
  scene->shutdown_async_world_stream();
  if (world_loaded) renderer.wait_idle();
  bool is_showroom = false;
  auto manifest = shift::forzatech_render::select_world_manifest(game_id, world_name, is_showroom);
  const double rad = static_preload_only ? 0.0 : (is_showroom ? 200.0 : std::min(stream_radius_m, 180.0));
  const double fx = (focus_x != 0.0 || focus_z != 0.0) ? focus_x : double(manifest.default_spawn[0]);
  const double fz = (focus_x != 0.0 || focus_z != 0.0) ? focus_z : double(manifest.default_spawn[2]);

  const bool is_circuit = (manifest.kind == world::WorldKind::kCircuit);
  if (is_circuit) {
    auto cb = std::make_unique<world::CircuitTrackBackend>();
    if (!cb->open_from_vfs(vfs, manifest, 0u, &error)) return false;
    backend = std::move(cb);
  } else {
    auto ow = std::make_unique<world::OpenWorldBackend>();
    if (!ow->open_from_vfs(vfs, manifest, fx, fz, rad, &error)) return false;
    backend = std::move(ow);
  }
  active_route = 0;
  showroom_mode = is_showroom;
  active_world_name = world_name.empty() ? default_world_name : world_name;
  sh_scenarios.init(mounted_game_root, active_world_name, &vfs);
  scene->set_showroom_interior(is_showroom && game_id != "fm3");
  has_tod = has_tod_lut = has_disc_lut = false;
  lut_zone_initialized = cockpit_exp_initialized = false;
  last_lut_zone = -1;
  if (!is_showroom && !is_circuit) {
    const std::string td = "media/tracks/" + shift::core::lower_ascii(active_world_name);
    const std::string fb = "media/tracks/" + default_world_name;
    if (tod_system.load_from_vfs(vfs, td, nullptr) || tod_system.load_from_vfs(vfs, fb, nullptr)) {
      has_tod = true;
      has_tod_lut = !tod_system.zones.luts.empty();
    }
    shift::forzatech_render::load_disc_color_luts(vfs, td, default_world_name, *scene, has_disc_lut);
    scene->set_external_post_lut_active(has_tod_lut);
    if (!tod_system.sky_assets.loaded() && !sky_assets.loaded())
      (void)sky_assets.load_from_vfs(vfs, "media/realtimesky.zip", nullptr);
    std::vector<uint8_t> cb, gb;
    const bool gc = vfs.read_file(td + "/ribbon_00/collobjs.xml", cb, nullptr) ||
                    vfs.read_file(fb + "/ribbon_00/collobjs.xml", cb, nullptr);
    const bool gg = vfs.read_file(td + "/ribbon_00/gameobjs.xml", gb, nullptr) ||
                    vfs.read_file(fb + "/ribbon_00/gameobjs.xml", gb, nullptr);
    if (gc || gg) {
      auto sv = [](const std::vector<uint8_t>& v, bool ok) {
        return ok ? std::string_view(reinterpret_cast<const char*>(v.data()), v.size()) : std::string_view{};
      };
      carview::ingest_world_coll_obj_lights_text(scene.get(), sv(cb, gc), sv(gb, gg));
    } else {
      carview::ingest_world_coll_obj_lights(scene.get(), mounted_game_root / "media" / "tracks" / active_world_name);
    }
  }
  sky_model = world::create_sky_lighting_model(backend->manifest(), &backend->lighting(), world::IblTodPreset::kNoon,
                                               has_tod ? &tod_system : nullptr);
  sky_sample = sky_model->evaluate(12.5f);
  if ((is_showroom || is_circuit) && !manifest.cubemap_vpath.empty()) {
    std::string cerr;
    const std::string cm =
        vfs.exists(manifest.cubemap_vpath) ? manifest.cubemap_vpath : std::string("media/tracks/staticcarcubemap.xpr");
    (void)scene->upload_environment_cubemap(vfs, cm, sky_sample, cerr);
  }
  if (const auto* rs =
          tod_system.sky_assets.loaded() ? &tod_system.sky_assets : (sky_assets.loaded() ? &sky_assets : nullptr)) {
    (void)scene->upload_sky_assets(rs, error);
  }
  (void)scene->upload_sky_dome(sky_sample, error);
  if (!static_preload_only || is_circuit) {
    size_t wt = 0, wtex = 0;
    if (!scene->upload_world(*backend, mat_profile, nullptr, vfs, wt, wtex, error)) return false;
  }
  scene->set_material_and_lighting(mat_profile, &backend->lighting());
  shift::forzatech_render::sync_graphics_lod_state(this, /*update_stream_radius=*/false);
  if (auto* sr = scene->showroom()) sr->set_world_swap_fade(0.35);
  world_life.init(mounted_game_root, manifest.world_name, default_world_name, showroom_mode,
                  has_tod ? &tod_system : nullptr, &backend->lighting(), *scene, game_id);
  if (hud) hud->init(vfs, mounted_game_root, manifest.world_name, default_world_name, manifest.mlp_stem, game_id);
  world_loaded = true;
  world_static_only = static_preload_only && !is_circuit;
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
  ctx->scene = std::make_unique<carview::SceneHost>(ctx->renderer);
  if (!ctx->scene->init(err)) {
    carview::BorrowedVulkanBridge::shutdown_lum_readback(ctx->renderer, ctx->lum);
    copy_error(err, err_buf, err_cap);
    return -4;
  }
  shift::forzatech_render::sync_graphics_lod_state(ctx.get(), /*update_stream_radius=*/true);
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
  owned->cancel_prime_spawn();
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
  ctx->game_id = shift::forzatech_render::resolve_game_id(ctx->vfs, mount->game_id, mount->world_name);
  const auto layout = ::ft360::forza360_layout_for_id(ctx->game_id);
  ctx->default_world_name = shift::core::lower_ascii(layout.default_track);
  ctx->active_world_name = ctx->default_world_name;
  ctx->mat_profile = world::material_profile_for_game(ctx->game_id);
  auto sql_cat = std::make_unique<shift::catalog::ForzaSqliteCatalog>();
  if (!sql_cat->load_from_vfs(ctx->vfs, layout, &err)) {
    copy_error(err, err_buf, err_cap);
    return -3;
  }
  if (ctx->game_id == "fm3") shift::forzatech_render::apply_fm3_catalog_overlays(ctx->vfs, *sql_cat);
  ctx->fallback_car_media =
      (ctx->game_id == "fh2") ? "lam_huracan_15" : ((ctx->game_id == "fm3") ? "fer_458_10" : "cor_corrado_95");
  if (!sql_cat->cars().empty() && !sql_cat->cars().front().media_name.empty()) {
    ctx->fallback_car_media = sql_cat->cars().front().media_name;
  }
  ctx->catalog = std::move(sql_cat);
  ctx->mounted_game_root = game_root;
  ctx->scene->set_game_root(game_root);
  if (ctx->livery) ctx->livery->set_game_root(game_root);
  ctx->content_mounted = true;
  if (auto* sr = ctx->scene->showroom()) {
    std::string cl_err;
    (void)carview::upload_carlights_from_vfs(*sr, ctx->vfs, cl_err);
  }
  ctx->car_streamer.start(&ctx->vfs, ctx->catalog.get(), &ctx->renderer, ctx->mounted_game_root,
                          ctx->fallback_car_media);
  if (mount->stream_radius_m > 0.0f) ctx->stream_radius_m = double(mount->stream_radius_m);
  if (mount->world_name && *mount->world_name) {
    const bool static_only = (mount->initial_focus_x == 0.0 && mount->initial_focus_z == 0.0);
    if (!ctx->open_world_internal(mount->world_name, mount->initial_focus_x, mount->initial_focus_z, static_only,
                                  err)) {
      copy_error(err, err_buf, err_cap);
      return -4;
    }
  } else {
    (void)ctx->open_world_internal(ctx->default_world_name, 0.0, 0.0, /*static_preload_only=*/true, err);
  }
  return 0;
}

SHIFT_RENDER_API int32_t shift_render_set_world(ShiftRenderContext* ctx, const char* world_name, double focus_x,
                                                double focus_z, char* err_buf, size_t err_cap) {
  if (!ctx || !world_name || !*world_name) return copy_error("invalid world_name", err_buf, err_cap), -1;
  std::string err;
  if (!ctx->open_world_internal(world_name, focus_x, focus_z, /*static_preload_only=*/false, err))
    return copy_error(err, err_buf, err_cap), -2;
  return 0;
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
  const auto fmt = color_format ? static_cast<VkFormat>(color_format) : VK_FORMAT_A2B10G10R10_UNORM_PACK32;
  if (!carview::BorrowedVulkanBridge::prewarm_targets_ex(ctx->renderer, width, height, fmt, want_motion_vectors != 0u,
                                                         err)) {
    copy_error(err, err_buf, err_cap);
    return -2;
  }
  if (auto* sr = ctx->scene ? ctx->scene->showroom() : nullptr) sr->prewarm_offscreen_pipelines();
  ctx->renderer.save_pipeline_cache(false);
  return 0;
}

SHIFT_RENDER_API int32_t shift_render_has_car_asset(ShiftRenderContext* ctx, uint64_t stable_id) {
  if (!ctx || stable_id == 0u) return 0;
  return ctx->car_asset_by_stable_id.count(stable_id) != 0u ? 1 : 0;
}

SHIFT_RENDER_API int32_t shift_render_prime_spawn(ShiftRenderContext* ctx, const char* world_name, double focus_x,
                                                  double focus_z, int32_t player_car_id, const char* player_media_name,
                                                  uint64_t player_stable_id, uint8_t* out_ready, char* err_buf,
                                                  size_t err_cap) {
  if (out_ready) *out_ready = 0u;
  if (!ctx || !ctx->scene || !ctx->content_mounted) return -1;
  std::string err;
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
  if (!ctx->world_loaded || !shift::core::iequals_ascii(ctx->active_world_name, want_world)) {
    if (!ctx->open_world_internal(want_world, focus_x, focus_z, /*static_preload_only=*/false, err)) {
      return copy_error(err, err_buf, err_cap), -2;
    }
    world_ready = (ctx->scene->world_chunk_count() > 0u);
  } else if (ctx->backend && !ctx->showroom_mode && ctx->backend->kind() != world::WorldKind::kCircuit && need_prime) {
    // Stage 180 m halo off-lock on a worker thread so ctx_mutex_ never stalls across VFS/GPU uploads.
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
    world_ready = ctx->world_loaded && have_world_chunks();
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
  std::string err;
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
  ctx->scene->set_showroom_interior((ctx->showroom_mode || frame->is_showroom != 0u) && ctx->game_id != "fm3");
  ctx->scene->set_rearview_mirror(frame->rearview_mirror_enabled != 0u, frame->mirror_vp,
                                  {frame->mirror_eye[0], frame->mirror_eye[1], frame->mirror_eye[2]});

  const std::array<float, 3> eye_f{float(frame->eye_d[0]), float(frame->eye_d[1]), float(frame->eye_d[2])};
  const std::array<double, 3> eye_d{frame->eye_d[0], frame->eye_d[1], frame->eye_d[2]};
  ctx->renderer.set_camera_projection(frame->near_plane > 0.0f ? frame->near_plane : 0.25f,
                                      frame->far_plane > 0.0f ? frame->far_plane : 20000.0f, frame->proj00,
                                      frame->proj11);
  float cd_sec = 11.0f;
  if (frame->hud && frame->hud->countdown_digit > 0u)
    cd_sec = std::clamp(6.0f - float(frame->hud->countdown_digit), 0.0f, 5.9f);
  else if (frame->hud && frame->hud->in_race != 0u && frame->race_time_s >= 0.0f && frame->race_time_s < 4.5f)
    cd_sec = 6.0f + frame->race_time_s;
  ctx->scene->set_countdown_led_sec(cd_sec);
  double vp_jit_d[16]{};
  float vp_jit_f[16]{};
  ctx->motion_sync.apply_clip_jitter(frame->view_proj_d, frame->jitter_uv_x, frame->jitter_uv_y, vp_jit_d, vp_jit_f);
  ctx->scene->set_frame_state(vp_jit_f, eye_f, ctx->sky_sample, ctx->pose_scratch,
                              ctx->has_tod ? &ctx->tod_state : nullptr, frame->real_time_sec, vp_jit_d, &eye_d);
  if (ctx->motion_sync.finalize_jittered_motion(ctx->renderer, *frame, ctx->scene->model_view_projection(), vp_jit_f,
                                                ctx->showroom_mode, ctx->has_tod))
    ctx->scene->invalidate_world_hiz();
  float wl_wx = 1.0f, wl_wz = 0.0f;
  if (ctx->has_tod) carview::normalize_wind_direction_xz(ctx->tod_system.post_config, wl_wx, wl_wz);
  const auto t_wl0 = Clock::now();
  const auto active_ground_shared = ctx->backend ? ctx->backend->collision().ground_shared() : nullptr;
  ctx->world_life.update_and_push(*frame, tod_hours, {wl_wx, 0.0f, wl_wz}, active_ground, active_ground_shared,
                                  ctx->renderer, *ctx->scene);
  const auto t_wl1 = Clock::now();
  cpu_ms.world_life_ms = elapsed_ms(t_wl0, t_wl1);

  carview::FrameConstants fc{};
  std::memcpy(fc.view_projection, vp_jit_f, sizeof(vp_jit_f));
  const auto& sun_dir = ctx->has_tod ? ctx->tod_state.sun_dir : ctx->sky_sample.sun_direction;
  std::memcpy(fc.light_direction, sun_dir.data(), sizeof(fc.light_direction));
  std::memcpy(fc.eye, eye_f.data(), sizeof(fc.eye));
  const auto t_hud0 = Clock::now();
  if (frame->hud_only_diff_mode == 2u) {
    ctx->renderer.set_ui({});
  } else if (ctx->hud) {
    ctx->hud->build_and_push(*frame, target->width, target->height, ctx->renderer);
  }
  const auto t_hud1 = Clock::now();
  cpu_ms.hud_build_ms = elapsed_ms(t_hud0, t_hud1);
  ShiftRenderFrameOutput info{};
  if (!carview::BorrowedVulkanBridge::record_borrowed_frame(ctx->renderer, ctx->lum, *target, fc,
                                                            frame->want_motion_vectors != 0u,
                                                            frame->hud_only_diff_mode == 1u, info, err)) {
    copy_error(err, err_buf, err_cap);
    return -2;
  }
  const auto t_end = Clock::now();
  cpu_ms.vk_record_ms = elapsed_ms(t_hud1, t_end);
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

SHIFT_RENDER_API void shift_render_trim_caches(ShiftRenderContext* ctx) {
  if (!ctx || !ctx->scene) return;
  ctx->scene->invalidate_async_world_live_keys();
  ctx->renderer.wait_idle();
}

}  // extern "C"
