#include "world/mesh_collision_world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_set>

#include "drive/wheel_probe.h"
#include "world/collision_trace.h"
#include "world/open_world_async_streamer.h"

namespace world {

// ---- MeshCollisionWorld ----

void MeshCollisionWorld::set_ground(std::shared_ptr<drive::MeshGround> mesh) {
  (void)swap_ground(std::move(mesh));
}

std::shared_ptr<drive::MeshGround> MeshCollisionWorld::swap_ground(std::shared_ptr<drive::MeshGround> mesh) {
  mesh_.swap(mesh);
  collision_trace::commit(mesh, mesh_, false);
  return mesh;
}

void MeshCollisionWorld::set_route_ground(std::shared_ptr<drive::MeshGround> mesh) {
  route_.swap(mesh);
  collision_trace::commit(mesh, route_, true);
}

void MeshCollisionWorld::build_from_tiles(const std::vector<ft360::FizTile>& tiles) {
  std::vector<std::array<float, 3>> positions;
  std::vector<float> grip;
  std::vector<uint8_t> surface;
  size_t total_tris = 0;
  for (const auto& t : tiles) total_tris += t.triangles.size();
  positions.reserve(total_tris * 3);
  grip.reserve(total_tris);
  surface.reserve(total_tris);

  for (const auto& tile : tiles) {
    for (const auto& tri : tile.triangles) {
      if (tri.v[0] >= tile.vertices.size() || tri.v[1] >= tile.vertices.size() || tri.v[2] >= tile.vertices.size()) {
        continue;
      }
      positions.push_back(tile.vertices[tri.v[0]]);
      positions.push_back(tile.vertices[tri.v[1]]);
      positions.push_back(tile.vertices[tri.v[2]]);
      grip.push_back(1.0f);
      surface.push_back(tri.surface);
    }
  }
  if (!positions.empty()) {
    mesh_ = std::make_shared<drive::MeshGround>(std::move(positions), std::move(grip), std::move(surface));
  } else {
    mesh_.reset();
  }
}

void MeshCollisionWorld::build_flat_fallback(float half_extent, float y) {
  std::vector<std::array<float, 3>> pos = {
      {-half_extent, y, -half_extent}, {half_extent, y, -half_extent}, {half_extent, y, half_extent},
      {-half_extent, y, -half_extent}, {half_extent, y, half_extent},  {-half_extent, y, half_extent},
  };
  std::vector<float> grip = {1.0f, 1.0f};
  std::vector<uint8_t> surf = {0u, 0u};
  mesh_ = std::make_shared<drive::MeshGround>(std::move(pos), std::move(grip), std::move(surf));
}

bool MeshCollisionWorld::sample_height(double x, double z, double& out_y, int* out_surface) const {
  drive::Hit hit{};
  const drive::Vec3 origin{x, 2000.0, z};
  const drive::Vec3 dir{0.0, -1.0, 0.0};
  if (!raycast(origin, dir, 4000.0, hit)) return false;
  out_y = origin.y + dir.y * hit.distance;
  if (out_surface) *out_surface = hit.surface;
  return true;
}

// The object returned by ground() stays stable while the render worker replaces
// the local mesh. Both layers are real FIZ, so use the nearest hit, including
// horizontal wall rays and elevated roads. Prefer the local mesh on exact ties.
bool MeshCollisionWorld::raycast(const drive::Vec3& origin, const drive::Vec3& dir, double max_distance,
                                 drive::Hit& hit) const {
  const bool local = mesh_ && mesh_->raycast(origin, dir, max_distance, hit);
  if (local && drive::wheel_probe_observer) collision_trace::ray_hit(mesh_.get(), hit.triangle, false);
  if (!route_) return local;
  drive::Hit other{};
  if (!route_->raycast(origin, dir, local ? hit.distance : max_distance, other)) return local;
  if (!local || other.distance < hit.distance) {
    hit = other;
    if (drive::wheel_probe_observer) collision_trace::ray_hit(route_.get(), hit.triangle, true);
  }
  return true;
}

void MeshCollisionWorld::sphere_contacts(const drive::Vec3& inside, const drive::SphereQuery* spheres, int n,
                                         drive::SphereHit* hits) const {
  if (n <= 0) return;
  if (mesh_)
    mesh_->sphere_contacts(inside, spheres, n, hits);
  else
    std::fill_n(hits, n, drive::SphereHit{});
  if (!route_) return;
  std::array<drive::SphereHit, 32> other;
  for (int base = 0; base < n; base += int(other.size())) {
    const int count = std::min(n - base, int(other.size()));
    route_->sphere_contacts(inside, spheres + base, count, other.data());
    for (int i = 0; i < count; ++i)
      if (other[i].depth > hits[base + i].depth) hits[base + i] = other[i];
  }
}

std::vector<ft360::ColRecord> route_collision_records(const ft360::ColIndex& index,
                                                      std::span<const drive::Vec3> samples) {
  if (!index.width || !index.height || !(index.cell_size > 0) || samples.empty()) return {};
  std::unordered_set<uint32_t> wanted;
  const auto add = [&index, &wanted](double x, double z) {
    const auto cx = std::floor((x - index.x0) / index.cell_size);
    const auto cz = std::floor((z - index.z0) / index.cell_size);
    if (!(cx >= 0 && cx < index.width && cz >= 0 && cz < index.height)) return false;
    for (int64_t j = int64_t(cz) - 1; j <= int64_t(cz) + 1; ++j) {
      if (j < 0 || j >= index.height) continue;
      for (int64_t i = int64_t(cx) - 1; i <= int64_t(cx) + 1; ++i) {
        if (i >= 0 && i < index.width) wanted.insert(uint32_t(j * index.width + i));
      }
    }
    return true;
  };
  auto prev = samples.front();
  for (const auto& point : samples) {
    if (!add(point.x, point.z)) return {};
    const double dx = point.x - prev.x, dz = point.z - prev.z;
    const double steps = std::ceil(std::max(std::abs(dx), std::abs(dz)) / index.cell_size);
    for (double i = 1; i < steps; ++i) add(prev.x + dx * i / steps, prev.z + dz * i / steps);
    prev = point;
  }
  std::vector<ft360::ColRecord> selected;
  for (const auto& rec : index.records)
    if (wanted.contains(rec.cell)) selected.push_back(rec);
  return selected;
}

bool OpenWorldBackend::pin_route_collision(std::span<const drive::Vec3> samples) {
  if (!loaded_ || !have_col_ || !stream_cache_ || !bin_zip_ || !bin_zip_->is_open()) return false;
  const auto records = route_collision_records(col_index_, samples);
  if (records.empty()) return false;
  std::shared_ptr<drive::MeshGround> route;
  if (!stream_cache_->build_route_ground(*bin_zip_, col_index_, records, active_route_, route)) return false;
  collision_.set_route_ground(std::move(route));
  return true;
}

}  // namespace world
