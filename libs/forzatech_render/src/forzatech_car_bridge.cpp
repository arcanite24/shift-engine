// Car asset streaming, pose marshaling, race overlays, and interior submat 16u digital gauge bridge.
#include "forzatech_context_internal.h"
#include "forzatech_race_helpers.h"
#include "forzatech_session_ledger.h"
#include "forzatech_title_profile.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <span>

#include "render/car_driver_attribs.h"
#include "render/scene_host.h"
#include "render/scene_host_visual.h"
#include "render/showroom_autovista_bones.h"
#include "render/showroom_damage_deform.h"
#include "render/showroom_driver_variants.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"
#include "world/streaming_policy.h"

namespace {

cars::PaintFinish map_paint_finish(uint8_t finish) {
  if (finish == 0u) return cars::PaintFinish::kNormal;
  if (finish == 2u) return cars::PaintFinish::kMatte;
  if (finish == 3u) return cars::PaintFinish::kTwoTone;
  if (finish == 4u) return cars::PaintFinish::kChrome;
  if (finish == 5u) return cars::PaintFinish::kCarbon;
  return cars::PaintFinish::kMetallic;
}

float sanitize_car_steer_rad(const ShiftCarState& src) {
  if (src.is_cockpit_view == 0u) return src.steer_wheel_rad;
  return carview::clamp_cockpit_steer_wheel_rad(src.steer_wheel_rad, src.wheels[0].steer_rad, src.wheels[1].steer_rad);
}

bool map_gauge_format(uint32_t fmt, cars::bake::TextureFormat& out) {
  if (fmt == SHIFT_LIVERY_FMT_RGBA8) return out = cars::bake::TextureFormat::kRgba8, true;
  if (fmt == SHIFT_LIVERY_FMT_BC1) return out = cars::bake::TextureFormat::kBc1, true;
  if (fmt == SHIFT_LIVERY_FMT_BC3) return out = cars::bake::TextureFormat::kBc3, true;
  return false;
}

#ifdef __ANDROID__
size_t resolve_android_max_car_keys() {
  const uint64_t ram_mb = world::detect_streaming_policy().host_ram_mb;
  return (ram_mb >= 11264ull) ? 24u : ((ram_mb >= 7168ull) ? 16u : 10u);
}
size_t resolve_android_max_slod_keys() {
  const uint64_t ram_mb = world::detect_streaming_policy().host_ram_mb;
  return (ram_mb >= 11264ull) ? 12u : ((ram_mb >= 7168ull) ? 8u : 5u);
}
size_t resolve_android_retain_car_keys() {
  const uint64_t ram_mb = world::detect_streaming_policy().host_ram_mb;
  return (ram_mb >= 11264ull) ? 10u : ((ram_mb >= 7168ull) ? 6u : 4u);
}
#else
constexpr size_t kMaxCachedCarAssetKeys = 96u;
constexpr size_t kMaxCachedSlodCarKeys = 48u;
constexpr size_t kRetainCarAssetKeysOnWorldSwitch = 32u;
#endif

void touch_car_lru(std::unordered_map<std::string, uint64_t>& lru, uint64_t& tick, const std::string& key) {
  lru[key] = ++tick;
}

std::string build_car_cache_key(const ShiftRenderContext& ctx, const ShiftCarState& cs,
                                std::string* out_media = nullptr, bool force_full_cockpit = false) {
  std::string media = cs.media_name[0] ? std::string(cs.media_name) : std::string();
  if (media.empty() && ctx.catalog && cs.car_id > 0) {
    if (const auto* entry = ctx.catalog->find_car(cs.car_id)) media = entry->media_name;
  }
  if (media.empty()) media = ctx.fallback_car_media;
  if (out_media) *out_media = media;
  const uint8_t upg = cs.car_upgrade_flags & SHIFT_CAR_UPGRADE_ROLL_CAGE;
  const char* variant = cs.prefer_slod ? ":slod" : ((cs.is_player != 0u || force_full_cockpit) ? ":hi" : ":ext");
  return shift::core::lower_ascii(media) + variant + (upg != 0u ? ":cage" : "");
}

void mark_active_car_keys(ShiftRenderContext& ctx, const ShiftFrameDesc& frame) {
  ctx.active_car_keys_this_frame.clear();
  if (!frame.cars || frame.car_count == 0u) return;
  ctx.active_car_keys_this_frame.reserve(frame.car_count);
  for (uint32_t i = 0u; i < frame.car_count; ++i) {
    const std::string active_key = build_car_cache_key(ctx, frame.cars[i]);
    if (ctx.car_asset_by_key.count(active_key) != 0u) {
      touch_car_lru(ctx.car_asset_lru_tick, ctx.car_lru_tick, active_key);
      ctx.active_car_keys_this_frame.push_back(active_key);
    } else if (frame.cars[i].is_player == 0u && frame.cars[i].prefer_slod == 0u) {
      const std::string hi_key = build_car_cache_key(ctx, frame.cars[i], nullptr, /*force_full_cockpit=*/true);
      if (ctx.car_asset_by_key.count(hi_key) != 0u) {
        touch_car_lru(ctx.car_asset_lru_tick, ctx.car_lru_tick, hi_key);
        ctx.active_car_keys_this_frame.push_back(hi_key);
        continue;
      }
      ctx.active_car_keys_this_frame.push_back(active_key);
    } else {
      ctx.active_car_keys_this_frame.push_back(active_key);
    }
  }
}

bool is_active_car_key(const ShiftRenderContext& ctx, const std::string& key) {
  return std::find(ctx.active_car_keys_this_frame.begin(), ctx.active_car_keys_this_frame.end(), key) !=
         ctx.active_car_keys_this_frame.end();
}

bool is_slod_cache_key(std::string_view key) {
  return key.find(":slod") != std::string_view::npos;
}

void evict_one_car_key(ShiftRenderContext& ctx, const std::string& victim_key) {
  const auto kit = ctx.car_asset_by_key.find(victim_key);
  if (kit == ctx.car_asset_by_key.end()) return;
  const size_t victim_idx = kit->second;
  ctx.car_asset_by_key.erase(kit);
  ctx.car_asset_lru_tick.erase(victim_key);
  ctx.car_wheel_rad_by_asset.erase(victim_idx);
  ctx.car_wheel_mid_z_by_asset.erase(victim_idx);
  for (auto it = ctx.car_asset_by_stable_id.begin(); it != ctx.car_asset_by_stable_id.end();) {
    if (it->second == victim_idx) {
      ctx.car_asset_fast_cache.erase(it->first);
      it = ctx.car_asset_by_stable_id.erase(it);
    } else {
      ++it;
    }
  }
  ctx.car_streamer.forget(victim_key);
  if (ctx.scene) (void)ctx.scene->evict_car_asset(victim_idx);
}

void evict_stale_car_keys(ShiftRenderContext& ctx, const std::string& keep_key) {
  auto pick_oldest = [&](bool slod_only) -> std::string {
    std::string victim_key;
    uint64_t oldest_tick = UINT64_MAX;
    for (const auto& [k, _idx] : ctx.car_asset_by_key) {
      if (k == keep_key || is_active_car_key(ctx, k)) continue;
      if (slod_only && !is_slod_cache_key(k)) continue;
      const auto it = ctx.car_asset_lru_tick.find(k);
      const uint64_t t = (it != ctx.car_asset_lru_tick.end()) ? it->second : 0u;
      if (t < oldest_tick) {
        oldest_tick = t;
        victim_key = k;
      }
    }
    return victim_key;
  };

  auto count_slods = [&]() -> size_t {
    size_t n = 0u;
    for (const auto& [k, _idx] : ctx.car_asset_by_key) {
      if (is_slod_cache_key(k)) ++n;
    }
    return n;
  };

#ifdef __ANDROID__
  const size_t kMaxCachedSlodCarKeys = resolve_android_max_slod_keys();
  const size_t kMaxCachedCarAssetKeys = resolve_android_max_car_keys();
#endif
  while (count_slods() > kMaxCachedSlodCarKeys) {
    const std::string victim = pick_oldest(/*slod_only=*/true);
    if (victim.empty()) break;
    evict_one_car_key(ctx, victim);
  }
  while (ctx.car_asset_by_key.size() > kMaxCachedCarAssetKeys) {
    const std::string victim = pick_oldest(/*slod_only=*/false);
    if (victim.empty()) break;
    evict_one_car_key(ctx, victim);
  }
}

void drain_frame_baked_cars(ShiftRenderContext& ctx, const ShiftFrameDesc& frame, std::string& err) {
  const ShiftGameplayPhase phase = shift::forzatech_render::resolve_gameplay_phase(frame, ctx.showroom_mode);
  const bool burst_drain = (phase == SHIFT_GAMEPLAY_PHASE_PRERACE_GRID || phase == SHIFT_GAMEPLAY_PHASE_SHOWROOM ||
                            phase == SHIFT_GAMEPLAY_PHASE_CUTSCENE);
  const uint32_t max_drain = burst_drain ? std::clamp(frame.car_count, 2u, 16u) : 4u;
  const auto drain_start = std::chrono::steady_clock::now();
  for (uint32_t d = 0u; d < max_drain; ++d) {
    ctx.drain_one_baked_car(err);
    if (!burst_drain &&
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - drain_start).count() >= 2.0) {
      break;
    }
  }
}

}  // namespace

static_assert(SHIFT_CAR_UPGRADE_ROLL_CAGE == 1u, "AsyncCarStreamer/SceneHost expect bit 0 for roll cage");

void ShiftRenderContext::drain_one_baked_car(std::string& err) {
  shift::forzatech_render::ReadyCarBake ready{};
  if (!car_streamer.try_pop_ready(ready)) return;
  if (car_asset_by_key.count(ready.key) != 0u) {
    if (ready.uploaded_guest) ready.uploaded_guest->skip_wait_idle_on_destroy();
    return;
  }
  carview::LoadedCarStats stats{};
  size_t idx = 0;
  if (ready.ok) {
    const bool uploaded =
        ready.uploaded_guest
            ? scene->register_uploaded_guest_car(std::move(ready.bundle), std::move(ready.uploaded_guest),
                                                 ready.prefer_slod, stats, idx, err, ready.upgrade_flags)
            : scene->upload_prebaked_car(std::move(ready.bundle), ready.prefer_slod, ready.for_player, stats, idx, err,
                                         ready.upgrade_flags);
    if (uploaded) {
      car_asset_by_key[ready.key] = idx;
      touch_car_lru(car_asset_lru_tick, car_lru_tick, ready.key);
      evict_stale_car_keys(*this, ready.key);
      return;
    }
  }
  if (ready.uploaded_guest) ready.uploaded_guest->skip_wait_idle_on_destroy();
  // Surface procedural fallback explicitly via diagnostic counter (never silent!).
  ++car_procedural_fallback_count;
  shift::forzatech_render::record_render_session_event(SHIFT_MISSING_CAR_FALLBACK, ready.media_name,
                                                       err.empty() ? "procedural_car_fallback" : err);
  const std::array<float, 3> fallback_paint{0.6f, 0.6f, 0.6f};
  if (scene->upload_procedural_car(ready.media_name, fallback_paint, stats, idx, err)) {
    car_asset_by_key[ready.key] = idx;
    touch_car_lru(car_asset_lru_tick, car_lru_tick, ready.key);
  }
}

void ShiftRenderContext::trim_cached_car_assets_for_world_switch() {
  car_asset_fast_cache.clear();
  active_car_keys_this_frame.clear();
#ifdef __ANDROID__
  const size_t retain_limit = resolve_android_retain_car_keys();
#else
  const size_t retain_limit = kRetainCarAssetKeysOnWorldSwitch;
#endif
  while (car_asset_by_key.size() > retain_limit) {
    std::string victim_key;
    uint64_t oldest_tick = UINT64_MAX;
    for (const auto& [k, _idx] : car_asset_by_key) {
      const auto it = car_asset_lru_tick.find(k);
      const uint64_t t = (it != car_asset_lru_tick.end()) ? it->second : 0u;
      if (t < oldest_tick) {
        oldest_tick = t;
        victim_key = k;
      }
    }
    if (victim_key.empty()) break;
    evict_one_car_key(*this, victim_key);
  }
}

void ShiftRenderContext::build_car_poses(const ShiftFrameDesc& frame, std::string& err) {
  mark_active_car_keys(*this, frame);
  drain_frame_baked_cars(*this, frame, err);
  if ((frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_DIGITAL_GAUGES) != 0u) {
    scene->clear_cockpit_gauge_3d();
  }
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
        const std::array<float, 3> srgb{src.stripe_rgb[0], src.stripe_rgb[1], src.stripe_rgb[2]};
        const int8_t pref_stripe = (src.has_stripe_override == 2u) ? 1 : (src.has_stripe_override == 1u ? 0 : -1);
        const bool has_srgb = (src.has_stripe_override == 2u);
        if (asset_idx != last_paint_asset || rgb != last_paint_rgb || src.paint_finish != last_paint_finish ||
            src.has_stripe_override != last_paint_stripe || src.reserved_v12 != last_paint_oem_seq ||
            (has_srgb && srgb != last_paint_stripe_rgb)) {
          scene->set_player_body_paint(asset_idx, rgb, map_paint_finish(src.paint_finish), pref_stripe,
                                       has_srgb ? &srgb : nullptr, src.reserved_v12);
          last_paint_asset = asset_idx, last_paint_rgb = rgb, last_paint_stripe_rgb = srgb;
          last_paint_finish = src.paint_finish, last_paint_stripe = src.has_stripe_override;
          last_paint_oem_seq = src.reserved_v12;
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
    dst.has_paint_override = (src.has_paint_override != 0u);
    dst.paint_finish =
        (src.has_paint_override != 0u) ? static_cast<int8_t>(map_paint_finish(src.paint_finish)) : int8_t(-1);
    dst.brake_glow_front = src.brake_glow_front;
    dst.brake_glow_rear = src.brake_glow_rear;
    dst.active_aero_deploy = src.active_aero_deploy;
    dst.steer_wheel_rad = sanitize_car_steer_rad(src);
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
    if (src.bone_count > 0u && frame.anim_bones &&
        size_t(src.bone_offset) + size_t(src.bone_count) <= size_t(frame.anim_bone_count)) {
      const size_t nb = std::min<size_t>(src.bone_count, 64u);
      dst.autovista_bones.resize(nb);
      for (size_t bi = 0u; bi < nb; ++bi) {
        const auto& sb = frame.anim_bones[size_t(src.bone_offset) + bi];
        (void)carview::decode_autovista_bone_matrix(sb.trans, sb.rot_f16, dst.autovista_bones[bi]);
      }
    }
    pose_scratch.push_back(std::move(dst));
  }
}

void ShiftRenderContext::evict_all_cached_car_assets() {
  car_asset_by_key.clear();
  car_asset_lru_tick.clear();
  active_car_keys_this_frame.clear();
  car_asset_by_stable_id.clear();
  car_asset_fast_cache.clear();
  car_wheel_rad_by_asset.clear();
  car_wheel_mid_z_by_asset.clear();
  last_paint_asset = SIZE_MAX;
  car_streamer.forget_all();
  if (scene) (void)scene->evict_unused_car_assets({});
}

void ShiftRenderContext::push_race_overlays(const ShiftFrameDesc& frame) {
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
  const uint32_t nm = (frame.world_markers != nullptr) ? std::min(frame.world_marker_count, 512u) : 0u;
  if (has_world_markers_ || nm > 0u) {
    world_marker_scratch.clear();
    world_marker_scratch.reserve(nm);
    for (uint32_t i = 0; i < nm; ++i) {
      const auto& src = frame.world_markers[i];
      carview::WorldMarkerGpuPose dst{};
      dst.pos = {src.pos[0], src.pos[1], src.pos[2]};
      dst.color_rgba = src.color_rgba;
      dst.stem_height_m = src.stem_height_m;
      dst.kind = src.kind;
      dst.poi_icon_id = src.poi_icon_id;
      dst.is_completed = src.is_completed;
      dst.is_active = src.is_active;
      world_marker_scratch.push_back(dst);
    }
    scene->set_world_markers(world_marker_scratch);
    has_world_markers_ = (nm > 0u);
  }
}

size_t ShiftRenderContext::resolve_car_asset(const ShiftCarState& cs, std::string& error) {
  const uint8_t upg = cs.car_upgrade_flags & SHIFT_CAR_UPGRADE_ROLL_CAGE;
  if (cs.stable_id != 0u) {
    if (auto fit = car_asset_fast_cache.find(cs.stable_id);
        fit != car_asset_fast_cache.end() && fit->second.car_id == cs.car_id &&
        fit->second.prefer_slod == cs.prefer_slod && fit->second.upgrade_flags == upg) {
      return fit->second.asset_idx;
    }
  }
  std::string media;
  const std::string key = build_car_cache_key(*this, cs, &media);
  auto hit_key = [&](const std::string& k) -> size_t {
    if (auto it = car_asset_by_key.find(k); it != car_asset_by_key.end()) {
      touch_car_lru(car_asset_lru_tick, car_lru_tick, k);
      car_asset_by_stable_id[cs.stable_id] = it->second;
      if (cs.stable_id != 0u) car_asset_fast_cache[cs.stable_id] = {cs.car_id, cs.prefer_slod, upg, it->second};
      return it->second;
    }
    return SIZE_MAX;
  };
  if (const size_t idx = hit_key(key); idx != SIZE_MAX) return idx;
  // Non-player AI cars can reuse an already-resident full-cockpit (:hi) bake of the same model.
  if (cs.is_player == 0u && cs.prefer_slod == 0u) {
    if (const size_t idx = hit_key(build_car_cache_key(*this, cs, nullptr, /*force_full_cockpit=*/true));
        idx != SIZE_MAX) {
      return idx;
    }
  }
  if (content_mounted && catalog) {
    car_streamer.enqueue(key, media, cs.prefer_slod != 0u, cs.is_player != 0u, upg);
    return SIZE_MAX;
  }
  ++car_procedural_fallback_count;
  carview::LoadedCarStats stats{};
  size_t idx = 0;
  if (scene->upload_procedural_car(media, {cs.paint_rgb[0], cs.paint_rgb[1], cs.paint_rgb[2]}, stats, idx, error)) {
    car_asset_by_key[key] = idx;
    touch_car_lru(car_asset_lru_tick, car_lru_tick, key);
    car_asset_by_stable_id[cs.stable_id] = idx;
    if (cs.stable_id != 0u) car_asset_fast_cache[cs.stable_id] = {cs.car_id, cs.prefer_slod, upg, idx};
    return idx;
  }
  return SIZE_MAX;
}

extern "C" {

SHIFT_RENDER_API int32_t shift_render_has_car_asset(ShiftRenderContext* ctx, uint64_t stable_id) {
  if (!ctx || stable_id == 0u) return 0;
  return ctx->car_asset_by_stable_id.count(stable_id) != 0u ? 1 : 0;
}

SHIFT_RENDER_API int32_t shift_render_set_car_digital_gauge_rgba(ShiftRenderContext* ctx, uint64_t stable_id,
                                                                 const uint8_t* rgba, uint32_t width, uint32_t height,
                                                                 char* err_buf, size_t err_cap) {
  if (!ctx || !ctx->scene || !rgba || width == 0u || height == 0u) return -1;
  auto it = ctx->car_asset_by_stable_id.find(stable_id);
  if (it == ctx->car_asset_by_stable_id.end()) return 1;
  std::string err;
  const size_t bytes = size_t(width) * size_t(height) * 4u;
  if (!ctx->scene->set_car_digital_gauge_encoded(it->second, std::span<const uint8_t>(rgba, bytes), width, height,
                                                 cars::bake::TextureFormat::kRgba8, err)) {
    shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
    return -2;
  }
  return 0;
}

SHIFT_RENDER_API int32_t shift_render_set_car_digital_gauge_blocks(ShiftRenderContext* ctx, uint64_t stable_id,
                                                                   const uint8_t* data, size_t data_bytes,
                                                                   uint32_t width, uint32_t height, uint32_t format,
                                                                   char* err_buf, size_t err_cap) {
  cars::bake::TextureFormat fmt = cars::bake::TextureFormat::kRgba8;
  if (!ctx || !ctx->scene || !data || data_bytes == 0u || width == 0u || height == 0u || !map_gauge_format(format, fmt))
    return -1;
  auto it = ctx->car_asset_by_stable_id.find(stable_id);
  if (it == ctx->car_asset_by_stable_id.end()) return 1;
  std::string err;
  if (!ctx->scene->set_car_digital_gauge_encoded(it->second, std::span<const uint8_t>(data, data_bytes), width, height,
                                                 fmt, err)) {
    shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
    return -2;
  }
  return 0;
}

SHIFT_RENDER_API void shift_render_clear_car_digital_gauge(ShiftRenderContext* ctx, uint64_t stable_id) {
  if (!ctx || !ctx->scene) return;
  auto it = ctx->car_asset_by_stable_id.find(stable_id);
  if (it != ctx->car_asset_by_stable_id.end()) ctx->scene->clear_car_digital_gauge(it->second);
}

}  // extern "C"
