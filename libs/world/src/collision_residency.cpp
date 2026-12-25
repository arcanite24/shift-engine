#include "world/collision_residency.h"

#include <string_view>
#include <unordered_set>
#include <vector>

#include "fh1data/worker_pool.h"
#include "shift/vfs/range_read_probe.h"
#include "world/open_world_async_streamer.h"
#include "world/streaming_policy.h"
#include "world/world_anim.h"
#include "world/world_backend.h"

namespace world {

bool OpenWorldBackend::needs_collision_recenter(double focus_x, double focus_z) const {
  if (!loaded_ || manifest_.is_showroom || !have_col_) return false;
  const double trigger_m = detect_streaming_policy().collision_recenter_m;
  return collision_residency::needs_recenter(this, focus_x, focus_z, active_route_, trigger_m);
}

bool OpenWorldBackend::gather_collision_snapshot_async(double focus_x, double focus_z, double radius_m,
                                                       OpenWorldCollisionSnapshot& out) const {
  out = OpenWorldCollisionSnapshot{};
  if (!loaded_ || manifest_.is_showroom || !have_col_ || !bin_zip_ || !bin_zip_->is_open() || !stream_cache_) {
    return false;
  }
  const double eff_radius = (radius_m > 0.0) ? radius_m : detect_streaming_policy().collision_radius_m;
  const int route = stream_cache_->active_route();
  std::vector<LoadedFizTile> loaded;
  std::vector<WorldTriangle> dummy_scenery;
  if (!stream_cache_->gather_collision_window(*bin_zip_, col_index_, focus_x, focus_z, eff_radius, route, loaded,
                                              out.ground, dummy_scenery)) {
    return false;
  }
  out.focus_x = focus_x;
  out.focus_z = focus_z;
  out.radius_m = eff_radius;
  out.active_route = route;
  out.loaded_fiz_tiles = loaded.size();
  out.valid = (out.ground != nullptr);
  return out.valid;
}

bool OpenWorldBackend::commit_collision_snapshot(OpenWorldCollisionSnapshot&& snapshot) {
  if (!loaded_ || !snapshot.valid || !snapshot.ground || snapshot.active_route != active_route_) return false;
  auto prev_reg = collision_residency::record_committed(this, snapshot.focus_x, snapshot.focus_z, snapshot.radius_m,
                                                        snapshot.active_route, snapshot.ground);
  const drive::Ground* old_ground = collision_.ground();
  auto old_mesh = collision_.swap_ground(std::move(snapshot.ground));
  if (old_ground && old_ground != collision_.ground()) AnimatedWorldSystem::clear_last_ground(old_ground);
  // Hand the displaced MeshGround BVH back via snapshot.ground so callers dispose it off the render thread.
  snapshot.ground = std::move(old_mesh);
  (void)prev_reg;
  loaded_tiles_ = snapshot.loaded_fiz_tiles;
  return true;
}

void prefetch_gather_rmbs(const OpenWorldStreamCache& cache, const shift::vfs::StreamingZipArchive& bin_zip,
                          const HexPvsGatherResult& gather,
                          const std::unordered_map<uint32_t, std::string>& rmb_by_number,
                          const std::unordered_map<uint32_t, std::string>& zip_tex_map,
                          const OpenWorldStreamCache::MaterialFallbackFn& fallback_fn, size_t max_world_chunks,
                          size_t max_placed_props) {
  std::unordered_set<uint32_t> seen;
  seen.reserve(gather.primary_world_ids.size() + gather.secondary_world_ids.size() + 256u);
  std::vector<const std::string*> paths;
  paths.reserve(seen.bucket_count());
  auto add_mid = [&](uint32_t mid) {
    if (!seen.insert(mid).second) return;
    if (auto it = rmb_by_number.find(mid); it != rmb_by_number.end()) paths.push_back(&it->second);
  };
  for (size_t i = 0; i < gather.primary_world_ids.size() && i < max_world_chunks; ++i) {
    add_mid(gather.primary_world_ids[i]);
  }
  for (size_t i = 0; i < gather.secondary_world_ids.size() && i < max_world_chunks; ++i) {
    add_mid(gather.secondary_world_ids[i]);
  }
  for (size_t i = 0; i < gather.placed_items.size() && i < max_placed_props; ++i) {
    add_mid(gather.placed_items[i].mid);
  }
  cache.prefetch_rmbs_parallel(bin_zip, paths, zip_tex_map, fallback_fn);
}

void OpenWorldStreamCache::prefetch_rmbs_parallel(const shift::vfs::StreamingZipArchive& bin_zip,
                                                  std::span<const std::string* const> member_paths,
                                                  const std::unordered_map<uint32_t, std::string>& zip_tex_map,
                                                  const MaterialFallbackFn& fallback_fn) const {
  if (member_paths.empty()) return;
  std::vector<const std::string*> missing;
  std::vector<std::string_view> names;
  missing.reserve(member_paths.size());
  names.reserve(member_paths.size());
  for (const std::string* p : member_paths) {
    if (p && !is_rmb_cached(*p)) {
      missing.push_back(p);
      names.emplace_back(*p);
    }
  }
  if (missing.empty()) return;
  std::vector<std::vector<uint8_t>> raw_buffers;
  std::vector<uint8_t> ok_flags;
  (void)bin_zip.read_members_batched(names, raw_buffers, ok_flags, /*max_window_bytes=*/2u << 20,
                                     /*max_read_amplification=*/2.0);
  fh1::parallel_for(missing.size(), [this, &missing, &raw_buffers, &ok_flags, &zip_tex_map, &fallback_fn](size_t i) {
    ingest_rmb_bytes(*missing[i], ok_flags[i] ? std::move(raw_buffers[i]) : std::vector<uint8_t>{}, zip_tex_map,
                     fallback_fn);
  });
}

}  // namespace world
