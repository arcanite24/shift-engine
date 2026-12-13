// ForzaTech / VFS asset loaders bridging shift_vfs, IRacingCatalog, and IWorldBackend
// into the title-agnostic Showroom-backed SceneHost.
#include "render/scene_host.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "fh1data/xds.h"
#include "render/showroom_studio_lighting.h"
#include "render/world_lights.h"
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

}  // namespace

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

bool SceneHost::upload_world(const world::IWorldBackend& backend, const world::MaterialProfile& mat,
                             const race::MlpCircuitData* mlp, const shift::vfs::VirtualFileSystem& /*vfs*/,
                             size_t& out_world_tris, size_t& out_xds_textures_used, std::string& error) {
  out_world_tris = 0;
  out_xds_textures_used = 0;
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
  if (!build_world_triangles_from_backend(backend, mat, mlp, this, origin_x, origin_z, wt, out_world_tris,
                                          out_xds_textures_used, error)) {
    return false;
  }
  const size_t new_chunk_count = std::max<size_t>(wt.materials.size(), wt.positions.empty() ? 0u : 1u);
  if (!primary_->set_world(wt, error)) return false;
  invalidate_async_world_live_keys();
  world_origin_x_ = primary_->world_origin_x();
  world_origin_z_ = primary_->world_origin_z();
  world_chunk_count_ = new_chunk_count;
  primary_->set_world_glows(collect_world_light_glows(this, world_origin_x_, world_origin_z_));
  world_glows_synced_ = false;
  last_streamed_glow_gen_ = world::streamed_pgeo_extras_generation();
  overlay_.set_event_balloons(showroom_interior_ ? std::vector<EventBalloonGpuPose>{}
                                                 : collect_world_event_balloons(this));
  return true;
}

bool SceneHost::load_and_upload_car(const shift::vfs::VirtualFileSystem& vfs,
                                    const shift::catalog::IRacingCatalog& catalog, std::string_view requested_car,
                                    std::string_view default_car, const world::MaterialProfile& /*mat*/,
                                    LoadedCarStats& out_stats, size_t& out_asset_index, std::string& error,
                                    bool prefer_slod) {
  VfsCarBakeBundle bundle{};
  if (!build_car_bake_from_vfs(vfs, catalog, requested_car, default_car, prefer_slod, bundle, error)) {
    return false;
  }
  out_stats = bundle.stats;
  if (primary_) store_vfs_car_paint(this, cars_.size(), std::move(bundle.paint));
  return register_car_bakes(std::move(bundle.car), std::move(bundle.wheel), std::move(bundle.tyre),
                            std::move(bundle.tyre_textures), std::move(bundle.shared), std::move(bundle.stats),
                            bundle.body_lift_y, out_asset_index, error);
}

bool SceneHost::upload_procedural_car(std::string_view media_name, const std::array<float, 3>& paint_rgb,
                                      LoadedCarStats& out_stats, size_t& out_asset_idx, std::string& error) {
  VfsCarBakeBundle bundle{};
  if (!build_procedural_car_bake(media_name, paint_rgb, bundle, error)) return false;
  out_stats = bundle.stats;
  return register_car_bakes(std::move(bundle.car), std::move(bundle.wheel), std::move(bundle.tyre),
                            std::move(bundle.tyre_textures), std::move(bundle.shared), std::move(bundle.stats),
                            bundle.body_lift_y, out_asset_idx, error);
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
