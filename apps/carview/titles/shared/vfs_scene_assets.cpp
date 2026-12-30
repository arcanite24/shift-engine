// ForzaTech / VFS asset loaders bridging shift_vfs, IRacingCatalog, and IWorldBackend
// into the title-agnostic Showroom-backed SceneHost.
#include "render/scene_host.h"
#include "render/scene_host_guest_cloner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "fh1data/xds.h"
#include "render/showroom_studio_lighting.h"
#include "render/world_lights.h"
#include "render/world_mesh_parallel_build.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "titles/shared/vfs_carbin_bake.h"
#include "titles/shared/world_backend_render_source.h"
#include "world/open_world_async_streamer.h"
#include "world/world_backend.h"

namespace carview {
namespace {

uint8_t pack_u8_rgb(float v) {
  return uint8_t(std::clamp(int(std::lround(v * 255.0f)), 0, 255));
}

struct CarBakePrefetchJob {
  std::string media_name;
  std::string key;
};

struct CarBakePrefetchHostState {
  std::mutex mu;
  std::condition_variable cv;
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  const shift::catalog::IRacingCatalog* catalog = nullptr;
  std::string default_car;
  std::deque<CarBakePrefetchJob> queue;
  std::string in_flight_key;
  std::unordered_map<std::string, VfsCarBakeBundle> ready;
  bool stop = false;
  std::thread worker;
};

std::mutex& prefetch_registry_mutex() {
  static std::mutex mu;
  return mu;
}

std::unordered_map<const SceneHost*, std::shared_ptr<CarBakePrefetchHostState>>& prefetch_registry() {
  static std::unordered_map<const SceneHost*, std::shared_ptr<CarBakePrefetchHostState>> map;
  return map;
}

void car_bake_prefetch_worker(const std::shared_ptr<CarBakePrefetchHostState>& st) {
  while (true) {
    CarBakePrefetchJob job{};
    const shift::vfs::VirtualFileSystem* vfs = nullptr;
    const shift::catalog::IRacingCatalog* catalog = nullptr;
    std::string default_car;
    {
      std::unique_lock<std::mutex> lk(st->mu);
      st->cv.wait(lk, [&]() { return st->stop || !st->queue.empty(); });
      if (st->stop) return;
      job = std::move(st->queue.front());
      st->queue.pop_front();
      if (st->ready.count(job.key) != 0u) continue;
      st->in_flight_key = job.key;
      vfs = st->vfs;
      catalog = st->catalog;
      default_car = st->default_car;
    }

    VfsCarBakeBundle bundle{};
    std::string err;
    const bool ok = (vfs && catalog) && build_car_bake_from_vfs(*vfs, *catalog, job.media_name, default_car,
                                                                /*prefer_slod=*/false, bundle, err);
    {
      std::lock_guard<std::mutex> lk(st->mu);
      if (ok && !st->stop) st->ready[job.key] = std::move(bundle);
      st->in_flight_key.clear();
    }
    st->cv.notify_all();
  }
}

bool take_prefetched_car_bake(const SceneHost* host, std::string_view media_name, VfsCarBakeBundle& out) {
  if (media_name.empty()) return false;
  std::shared_ptr<CarBakePrefetchHostState> st;
  {
    std::lock_guard<std::mutex> lk(prefetch_registry_mutex());
    const auto it = prefetch_registry().find(host);
    if (it == prefetch_registry().end()) return false;
    st = it->second;
  }
  const std::string key = shift::core::lower_ascii(media_name);
  std::unique_lock<std::mutex> lk(st->mu);
  if (st->in_flight_key == key) {
    st->cv.wait(lk, [&]() { return st->stop || st->in_flight_key != key; });
  }
  const auto rit = st->ready.find(key);
  if (rit != st->ready.end()) {
    out = std::move(rit->second);
    st->ready.erase(rit);
    return true;
  }
  // Remove from pending queue so the worker doesn't duplicate main-thread work.
  st->queue.erase(
      std::remove_if(st->queue.begin(), st->queue.end(), [&](const CarBakePrefetchJob& j) { return j.key == key; }),
      st->queue.end());
  return false;
}

}  // namespace

void SceneHost::prefetch_car_bakes_async(const shift::vfs::VirtualFileSystem& vfs,
                                         const shift::catalog::IRacingCatalog& catalog,
                                         std::span<const std::string> media_names, std::string_view default_car) {
  if (media_names.empty()) return;
  std::shared_ptr<CarBakePrefetchHostState> st;
  {
    std::lock_guard<std::mutex> lk(prefetch_registry_mutex());
    auto& entry = prefetch_registry()[this];
    if (!entry) entry = std::make_shared<CarBakePrefetchHostState>();
    st = entry;
  }
  std::lock_guard<std::mutex> lk(st->mu);
  if (st->stop) return;
  st->vfs = &vfs;
  st->catalog = &catalog;
  st->default_car = std::string(default_car);
  for (const auto& name : media_names) {
    if (name.empty()) continue;
    const bool already_loaded = std::any_of(cars_.begin(), cars_.end(), [&](const CarAssetSlot& slot) {
      return !slot.is_slod && shift::core::iequals_ascii(slot.stats.media_name, name);
    });
    if (already_loaded) continue;
    const std::string key = shift::core::lower_ascii(name);
    if (st->ready.count(key) != 0u || st->in_flight_key == key) continue;
    const bool queued =
        std::any_of(st->queue.begin(), st->queue.end(), [&](const CarBakePrefetchJob& j) { return j.key == key; });
    if (!queued) st->queue.push_back({name, key});
  }
  if (!st->queue.empty() && !st->worker.joinable()) {
    st->worker = std::thread(car_bake_prefetch_worker, st);
  }
  stop_car_prefetch_fn_ = [](SceneHost* host) { host->stop_car_bake_prefetch(); };
  st->cv.notify_all();
}

void SceneHost::stop_car_bake_prefetch() {
  std::shared_ptr<CarBakePrefetchHostState> st;
  {
    std::lock_guard<std::mutex> lk(prefetch_registry_mutex());
    const auto it = prefetch_registry().find(this);
    if (it == prefetch_registry().end()) return;
    st = std::move(it->second);
    prefetch_registry().erase(it);
  }
  std::thread worker;
  {
    std::lock_guard<std::mutex> lk(st->mu);
    st->stop = true;
    st->queue.clear();
    worker = std::move(st->worker);
  }
  st->cv.notify_all();
  if (worker.joinable()) worker.join();
  std::lock_guard<std::mutex> lk(st->mu);
  st->ready.clear();
}

bool SceneHost::upload_environment_cubemap(const shift::vfs::VirtualFileSystem& vfs, std::string_view cubemap_vpath,
                                           const world::SkyLightingSample& /*sky*/, std::string& error) {
  has_xpr_cubemap_ = false;
  if (!primary_ || cubemap_vpath.empty()) return true;
  (void)parse_studio_track_settings_from_vfs(vfs, cubemap_vpath, studio_lighting_);
  std::vector<uint8_t> raw;
  if (!vfs.read_file(cubemap_vpath, raw) || raw.empty()) {
    if (showroom_interior_) set_active_studio_interior_lighting(&studio_lighting_);
    return true;
  }
  fh1::XprCubemap xpr{};
  std::string xerr;
  if (!fh1::decode_xpr_cubemap(raw, xpr, &xerr) || xpr.size == 0 || (xpr.size & (xpr.size - 1u)) != 0u) {
    if (showroom_interior_) set_active_studio_interior_lighting(&studio_lighting_);
    return true;
  }
  if (!primary_->upload_environment_faces(xpr.size, xpr.faces, error)) return false;
  update_studio_cubemap_mean(xpr.faces, studio_lighting_);
  if (showroom_interior_) set_active_studio_interior_lighting(&studio_lighting_);
  has_xpr_cubemap_ = true;
  return true;
}

bool SceneHost::prepare_world_upload(const world::IWorldBackend& backend, const world::MaterialProfile& mat,
                                     const race::MlpCircuitData* mlp, PreparedWorldUpload& out, std::string& error) {
  out = PreparedWorldUpload{};
  if (!primary_) {
    error = "SceneHost not initialized";
    return false;
  }
  const auto& bnd = backend.bounds();
  double origin_x = bnd.valid ? 0.5 * (double(bnd.min_pt[0]) + double(bnd.max_pt[0])) : 0.0;
  double origin_z = bnd.valid ? 0.5 * (double(bnd.min_pt[2]) + double(bnd.max_pt[2])) : 0.0;
  if (backend.kind() == world::WorldKind::kOpenWorld) {
    const auto* ow = static_cast<const world::OpenWorldBackend*>(&backend);
    origin_x = ow->stream_focus_x();
    origin_z = ow->stream_focus_z();
  }
  WorldTriangles wt{};
  if (!build_world_triangles_from_backend(backend, mat, mlp, this, origin_x, origin_z, wt, out.world_tris,
                                          out.xds_textures_used, error)) {
    return false;
  }
  out.chunk_count = std::max<size_t>(wt.materials.size(), wt.positions.empty() ? 0u : 1u);
  WorldGeometry geom = primary_->build_world(wt);
  set_monolithic_world_stage_hint(true);
  const bool staged_ok = primary_->stage_world(std::move(geom), out.staged, error, wt.origin_x, wt.origin_z);
  set_monolithic_world_stage_hint(false);
  return staged_ok;
}

bool SceneHost::commit_prepared_world_upload(PreparedWorldUpload&& prepared, std::string& error) {
  if (!primary_) {
    error = "SceneHost not initialized";
    return false;
  }
  if (!primary_->set_world(std::move(prepared.staged), error)) {
    return false;
  }
  invalidate_async_world_live_keys();
  world_origin_x_ = primary_->world_origin_x();
  world_origin_z_ = primary_->world_origin_z();
  world_chunk_count_ = prepared.chunk_count;
  primary_->set_world_glows(collect_world_light_glows(this, world_origin_x_, world_origin_z_));
  world_glows_synced_ = false;
  last_streamed_glow_gen_ = world::streamed_pgeo_extras_generation();
  overlay_.set_event_balloons(showroom_interior_ ? std::vector<EventBalloonGpuPose>{}
                                                 : collect_world_event_balloons(this));
  return true;
}

bool SceneHost::upload_world(const world::IWorldBackend& backend, const world::MaterialProfile& mat,
                             const race::MlpCircuitData* mlp, const shift::vfs::VirtualFileSystem& /*vfs*/,
                             size_t& out_world_tris, size_t& out_xds_textures_used, std::string& error) {
  out_world_tris = 0;
  out_xds_textures_used = 0;
  PreparedWorldUpload prepared{};
  if (!prepare_world_upload(backend, mat, mlp, prepared, error)) return false;
  out_world_tris = prepared.world_tris;
  out_xds_textures_used = prepared.xds_textures_used;
  return commit_prepared_world_upload(std::move(prepared), error);
}

bool SceneHost::load_and_upload_car(const shift::vfs::VirtualFileSystem& vfs,
                                    const shift::catalog::IRacingCatalog& catalog, std::string_view requested_car,
                                    std::string_view default_car, const world::MaterialProfile& /*mat*/,
                                    LoadedCarStats& out_stats, size_t& out_asset_index, std::string& error,
                                    bool prefer_slod, bool for_player) {
  if (!requested_car.empty()) {
    for (size_t i = 0; i < cars_.size(); ++i) {
      if (cars_[i].is_slod == prefer_slod && shift::core::iequals_ascii(cars_[i].stats.media_name, requested_car)) {
        if (for_player && !ensure_primary_car_active(i)) {
          error = "failed to activate cached player car";
          return false;
        }
        out_stats = cars_[i].stats;
        out_asset_index = i;
        return true;
      }
    }
  }
  VfsCarBakeBundle bundle{};
  const bool from_prefetch = !prefer_slod && take_prefetched_car_bake(this, requested_car, bundle);
  if (!from_prefetch &&
      !build_car_bake_from_vfs(vfs, catalog, requested_car, default_car, prefer_slod, bundle, error)) {
    return false;
  }
  out_stats = bundle.stats;
  if (primary_) store_vfs_car_paint(this, cars_.size(), std::move(bundle.paint));
  return register_car_bakes(std::move(bundle.car), std::move(bundle.wheel), std::move(bundle.tyre),
                            std::move(bundle.tyre_textures), std::move(bundle.shared), std::move(bundle.stats),
                            bundle.body_lift_y, prefer_slod, for_player, out_asset_index, error);
}

bool SceneHost::upload_prebaked_car(VfsCarBakeBundle&& bundle, bool prefer_slod, bool for_player,
                                    LoadedCarStats& out_stats, size_t& out_asset_index, std::string& error,
                                    uint8_t upgrade_flags) {
  if (!primary_) {
    error = "SceneHost not initialized";
    return false;
  }
  out_stats = bundle.stats;
  store_vfs_car_paint(this, cars_.size(), std::move(bundle.paint));
  return register_car_bakes(std::move(bundle.car), std::move(bundle.wheel), std::move(bundle.tyre),
                            std::move(bundle.tyre_textures), std::move(bundle.shared), std::move(bundle.stats),
                            bundle.body_lift_y, prefer_slod, for_player, out_asset_index, error, upgrade_flags);
}

bool SceneHost::register_uploaded_guest_car(VfsCarBakeBundle&& bundle, std::unique_ptr<Showroom> uploaded_guest,
                                            bool prefer_slod, LoadedCarStats& out_stats, size_t& out_asset_index,
                                            std::string& error, uint8_t upgrade_flags) {
  if (!primary_ || !uploaded_guest) {
    return upload_prebaked_car(std::move(bundle), prefer_slod, false, out_stats, out_asset_index, error, upgrade_flags);
  }
  if (primary_asset_idx_ == SIZE_MAX) {
    return upload_prebaked_car(std::move(bundle), prefer_slod, true, out_stats, out_asset_index, error, upgrade_flags);
  }
  out_stats = bundle.stats;
  const size_t idx = cars_.size();
  store_vfs_car_paint(this, idx, std::move(bundle.paint));
  CarAssetSlot slot{};
  slot.bakes = std::make_shared<SharedCarBakes>(SharedCarBakes{std::move(bundle.car), std::move(bundle.wheel),
                                                               std::move(bundle.tyre), std::move(bundle.tyre_textures),
                                                               std::move(bundle.shared)});
  slot.stats = std::move(bundle.stats);
  slot.body_lift_y = bundle.body_lift_y;
  slot.is_slod = prefer_slod;
  slot.upgrade_flags = upgrade_flags;
  slot.guests.push_back(std::move(uploaded_guest));
  cars_.push_back(std::move(slot));
  out_asset_index = idx;
  return true;
}

bool SceneHost::upload_procedural_car(std::string_view media_name, const std::array<float, 3>& paint_rgb,
                                      LoadedCarStats& out_stats, size_t& out_asset_idx, std::string& error) {
  VfsCarBakeBundle bundle{};
  if (!build_procedural_car_bake(media_name, paint_rgb, bundle, error)) return false;
  out_stats = bundle.stats;
  return register_car_bakes(std::move(bundle.car), std::move(bundle.wheel), std::move(bundle.tyre),
                            std::move(bundle.tyre_textures), std::move(bundle.shared), std::move(bundle.stats),
                            bundle.body_lift_y, /*is_slod=*/false, /*for_player=*/false, out_asset_idx, error);
}

bool SceneHost::load_showcase_pgeo_model(const shift::vfs::VirtualFileSystem& vfs, std::string_view pgeo_stem,
                                         std::string& error) {
  clear_showcase_pgeo_model();
  if (pgeo_stem.empty()) return false;
  std::vector<world::WorldVisualBatch> batches;
  if (!world::load_animated_object_pgeo_from_vfs(vfs, pgeo_stem, batches, &error) || batches.empty()) {
    return false;
  }
  for (const auto& b : batches) {
    const size_t n_idx = (b.indices.size() / 3u) * 3u;
    for (size_t i = 0; i < n_idx; ++i) {
      const uint32_t vi = b.indices[i];
      if (vi >= b.vertices.size()) continue;
      const auto& v = b.vertices[vi];
      Showroom::ShowcaseVertex sv{};
      sv.pos = v.pos;
      sv.normal = v.normal;
      sv.uv = v.uv0;
      const float vr = float((v.rgba >> 0u) & 0xFFu) / 255.0f;
      const float vg = float((v.rgba >> 8u) & 0xFFu) / 255.0f;
      const float vb = float((v.rgba >> 16u) & 0xFFu) / 255.0f;
      sv.rgba = {pack_u8_rgb(vr * b.tint_rgba[0]), pack_u8_rgb(vg * b.tint_rgba[1]), pack_u8_rgb(vb * b.tint_rgba[2]),
                 255};
      showcase_pgeo_verts_.push_back(sv);
    }
  }
  return !showcase_pgeo_verts_.empty();
}

}  // namespace carview
