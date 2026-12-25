// Native BC1/BC3/RGBA8 livery upload & AVX2/NEON vector livery compositor bridge.
#include "forzatech_livery_bridge.h"
#include "render/showroom_damage_deform.h"

#include <algorithm>
#include <span>

#include "forzatech_context_internal.h"
#include "render/scene_host.h"
#include "render/scene_host_visual.h"
#include "shift/core/string_utils.h"

namespace shift::forzatech_render {

namespace {

bool map_livery_format(uint32_t fmt, cars::bake::TextureFormat& out) {
  switch (fmt) {
    case SHIFT_LIVERY_FMT_RGBA8:
      out = cars::bake::TextureFormat::kRgba8;
      return true;
    case SHIFT_LIVERY_FMT_BC1:
      out = cars::bake::TextureFormat::kBc1;
      return true;
    case SHIFT_LIVERY_FMT_BC3:
      out = cars::bake::TextureFormat::kBc3;
      return true;
    default:
      return false;
  }
}

cars::LiveryPlaneKind map_plane_kind(int32_t plane) {
  if (plane < 0 || plane >= int(cars::LiveryPlaneKind::kCount)) return cars::LiveryPlaneKind::kFullAtlas;
  return static_cast<cars::LiveryPlaneKind>(plane);
}

}  // namespace

ForzaTechLiveryBridge::~ForzaTechLiveryBridge() {
  join_preload();
}

void ForzaTechLiveryBridge::join_preload() {
  if (preload_thread_.joinable()) preload_thread_.join();
}

void ForzaTechLiveryBridge::set_vfs(const shift::vfs::VirtualFileSystem* vfs) {
  if (vfs == vfs_) return;
  join_preload();
  {
    std::lock_guard<std::mutex> lock(lib_mtx_);
    vfs_ = vfs;
    lib_attempted_ = false;
    masks_cache_.clear();
  }
  if (vfs) {
    preload_thread_ = std::thread([this, vfs]() {
      std::string err;
      auto pre = std::make_unique<cars::LiveryLibrary>();
      const bool ok = pre->open_from_vfs(*vfs, "media/livery.zip", &err);
      std::lock_guard<std::mutex> lock(lib_mtx_);
      if (vfs_ == vfs) {
        if (ok) lib_ = std::move(pre);
        lib_attempted_ = true;
      }
    });
  }
}

void ForzaTechLiveryBridge::ensure_library_loaded() {
  join_preload();
  std::lock_guard<std::mutex> lock(lib_mtx_);
  if (lib_attempted_ || !vfs_) return;
  lib_attempted_ = true;
  std::string err;
  auto pre = std::make_unique<cars::LiveryLibrary>();
  if (pre->open_from_vfs(*vfs_, "media/livery.zip", &err)) lib_ = std::move(pre);
}

const cars::LiveryMaskSet* ForzaTechLiveryBridge::load_masks_cached(const std::string& car_media) {
  if (car_media.empty() || !vfs_) return nullptr;
  const std::string key = shift::core::lower_ascii(car_media);
  auto it = masks_cache_.find(key);
  if (it != masks_cache_.end()) return it->second.empty() ? nullptr : &it->second;
  cars::LiveryMaskSet masks;
  std::string err;
  (void)cars::load_livery_masks_for_car_from_vfs(*vfs_, car_media, masks, &err);
  auto [ins, ok] = masks_cache_.emplace(key, std::move(masks));
  return ins->second.empty() ? nullptr : &ins->second;
}

bool ForzaTechLiveryBridge::upload_encoded(carview::SceneHost& scene, size_t asset_index, const uint8_t* data,
                                           size_t data_bytes, uint32_t width, uint32_t height, uint32_t format,
                                           std::string& error) {
  cars::bake::TextureFormat bake_fmt = cars::bake::TextureFormat::kRgba8;
  if (!data || data_bytes == 0u || width == 0u || height == 0u || !map_livery_format(format, bake_fmt)) {
    error = "invalid encoded livery parameters";
    return false;
  }
  return scene.set_car_livery_encoded(asset_index, std::span<const uint8_t>(data, data_bytes), width, height, bake_fmt,
                                      error);
}

bool ForzaTechLiveryBridge::compose_and_upload(carview::SceneHost& scene, size_t asset_index,
                                               const char* car_media_name, const ShiftVinylLayerDesc* layers,
                                               uint32_t layer_count, uint32_t size, std::string& error) {
  if (!layers || layer_count == 0u) {
    error = "empty vinyl layer stack";
    return false;
  }
  ensure_library_loaded();
  cars::LiveryDocument doc;
  doc.layers.reserve(layer_count);
  for (uint32_t i = 0; i < layer_count; ++i) {
    const ShiftVinylLayerDesc& src = layers[i];
    cars::VinylLayer dst{};
    dst.shape_path = (src.shape_path && src.shape_path[0]) ? src.shape_path : "@rect";
    dst.plane = map_plane_kind(src.plane);
    dst.x = src.x;
    dst.y = src.y;
    dst.scale_x = src.scale_x;
    dst.scale_y = src.scale_y;
    dst.rot_deg = src.rot_deg;
    dst.skew = src.skew;
    dst.rgb = src.rgb & 0xFFFFFFu;
    dst.alpha = std::clamp(src.alpha, 0.0f, 1.0f);
    dst.flip_x = src.flip_x != 0u;
    dst.flip_y = src.flip_y != 0u;
    dst.is_mask = src.is_mask != 0u;
    dst.visible = true;
    doc.layers.push_back(std::move(dst));
  }
  const uint32_t tex_size = (size >= 256u && size <= 2048u) ? size : 1024u;
  const cars::LiveryMaskSet* masks =
      (car_media_name && car_media_name[0]) ? load_masks_cached(car_media_name) : nullptr;
  const auto* planes = scene.car_livery_planes(asset_index);
  if (!cars::composite_livery(doc, (lib_ && lib_->is_open()) ? lib_.get() : nullptr, planes, compose_rgba_, tex_size,
                              masks)) {
    error = "composite_livery failed";
    return false;
  }
  return scene.set_car_livery_rgba(asset_index, compose_rgba_, tex_size, tex_size, error);
}

}  // namespace shift::forzatech_render

extern "C" {

SHIFT_RENDER_API int32_t shift_render_set_car_livery_rgba(ShiftRenderContext* ctx, uint64_t stable_id,
                                                          const uint8_t* rgba, uint32_t width, uint32_t height,
                                                          char* err_buf, size_t err_cap) {
  if (!ctx || !ctx->scene || !rgba || width == 0u || height == 0u) return -1;
  auto it = ctx->car_asset_by_stable_id.find(stable_id);
  if (it == ctx->car_asset_by_stable_id.end()) return 1;
  std::string err;
  const size_t bytes = size_t(width) * size_t(height) * 4u;
  if (!ctx->scene->set_car_livery_rgba(it->second, std::span<const uint8_t>(rgba, bytes), width, height, err)) {
    shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
    return -2;
  }
  return 0;
}

SHIFT_RENDER_API int32_t shift_render_set_car_livery_blocks(ShiftRenderContext* ctx, uint64_t stable_id,
                                                            const uint8_t* data, size_t data_bytes, uint32_t width,
                                                            uint32_t height, uint32_t format, char* err_buf,
                                                            size_t err_cap) {
  if (!ctx || !ctx->scene || !ctx->livery || !data || data_bytes == 0u || width == 0u || height == 0u) return -1;
  auto it = ctx->car_asset_by_stable_id.find(stable_id);
  if (it == ctx->car_asset_by_stable_id.end()) return 1;
  std::string err;
  if (!ctx->livery->upload_encoded(*ctx->scene, it->second, data, data_bytes, width, height, format, err)) {
    shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
    return -2;
  }
  return 0;
}

SHIFT_RENDER_API int32_t shift_render_compose_car_livery(ShiftRenderContext* ctx, uint64_t stable_id,
                                                         const char* car_media_name, const ShiftVinylLayerDesc* layers,
                                                         uint32_t layer_count, uint32_t size, char* err_buf,
                                                         size_t err_cap) {
  if (!ctx || !ctx->scene || !ctx->livery || !layers || layer_count == 0u) return -1;
  auto it = ctx->car_asset_by_stable_id.find(stable_id);
  if (it == ctx->car_asset_by_stable_id.end()) return 1;
  std::string err;
  if (!ctx->livery->compose_and_upload(*ctx->scene, it->second, car_media_name, layers, layer_count, size, err)) {
    shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
    return -2;
  }
  return 0;
}

SHIFT_RENDER_API void shift_render_clear_car_livery(ShiftRenderContext* ctx, uint64_t stable_id) {
  if (!ctx || !ctx->scene) return;
  auto it = ctx->car_asset_by_stable_id.find(stable_id);
  if (it != ctx->car_asset_by_stable_id.end()) ctx->scene->clear_car_livery(it->second);
}

SHIFT_RENDER_API void shift_render_set_car_damage(ShiftRenderContext* ctx, uint64_t stable_id, float body_dirt,
                                                  float tyre_dirt, float overall_damage, uint32_t detached_mask) {
  if (!ctx || !ctx->scene || stable_id == 0u) return;
  drive::CarDamageState dmg{};
  dmg.mode = (overall_damage > 0.001f || detached_mask != 0u) ? drive::DamageMode::kCosmetic : drive::DamageMode::kNone;
  dmg.body_dirt = std::clamp(body_dirt, 0.0f, 1.0f);
  dmg.tyre_dirt = std::clamp(tyre_dirt, 0.0f, 1.0f);
  const float ov = std::clamp(overall_damage, 0.0f, 1.0f);
  dmg.zone_front = dmg.zone_rear = dmg.zone_left = dmg.zone_right = ov;
  dmg.zone_roof = ov * 0.5f;
  dmg.scratch_amount = ov;
  dmg.glass_crack = ov * 0.6f;
  dmg.front_bumper_detached = (detached_mask & (1u << 0)) != 0u;
  dmg.rear_bumper_detached = (detached_mask & (1u << 1)) != 0u;
  dmg.left_mirror_detached = (detached_mask & (1u << 2)) != 0u;
  dmg.right_mirror_detached = (detached_mask & (1u << 3)) != 0u;
  dmg.wing_detached = (detached_mask & (1u << 4)) != 0u;
  ctx->car_damage_by_stable_id[stable_id] = dmg;
  if (ctx->player_stable_id == 0u || stable_id == ctx->player_stable_id) {
    carview::apply_scene_damage_state(*ctx->scene, dmg);
  }
}

SHIFT_RENDER_API void shift_render_set_car_damage_ex(ShiftRenderContext* ctx, uint64_t stable_id,
                                                     const ShiftCarDamageDesc* desc) {
  if (!ctx || !ctx->scene || stable_id == 0u || !desc) return;
  carview::CarVoxelDamagePayload p{};
  p.body_dirt = std::clamp(desc->body_dirt, 0.0f, 1.0f);
  p.tyre_dirt = std::clamp(desc->tyre_dirt, 0.0f, 1.0f);
  p.overall_damage = std::clamp(desc->overall_damage, 0.0f, 1.0f);
  p.detached_mask = desc->detached_mask;
  p.glass_broken_mask = desc->glass_broken_mask;
  for (size_t i = 0; i < 5u; ++i) p.glass_damage[i] = std::clamp(desc->glass_damage[i], 0.0f, 1.0f);
  p.has_voxel_grid = desc->has_voxel_grid != 0u && desc->voxel_grid_8000 != nullptr;
  if (p.has_voxel_grid) {
    for (size_t i = 0; i < 3u; ++i) {
      p.bbox_min[i] = desc->bbox_min[i];
      p.bbox_max[i] = desc->bbox_max[i];
    }
    p.voxel_grid.assign(desc->voxel_grid_8000, desc->voxel_grid_8000 + 8000u);
    p.voxel_hash = carview::hash_voxel_damage(p.voxel_grid.data(), p.bbox_min, p.bbox_max);
  }
  auto stored = std::make_shared<carview::CarVoxelDamagePayload>(std::move(p));
  ctx->car_voxel_damage_by_stable_id[stable_id] = stored;
  if (auto ait = ctx->car_asset_by_stable_id.find(stable_id); ait != ctx->car_asset_by_stable_id.end()) {
    ctx->scene->set_car_voxel_damage(ait->second, *stored);
  }
}

}  // extern "C"
