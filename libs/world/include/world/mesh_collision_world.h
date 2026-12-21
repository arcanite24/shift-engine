#pragma once

#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "drive/mesh_ground.h"
#include "forzatech360/collision.h"

namespace world {

// Title-agnostic collision query interface (ARCH-17).
class ICollisionWorld {
 public:
  virtual ~ICollisionWorld() = default;
  virtual const drive::Ground* ground() const = 0;
  virtual std::shared_ptr<const drive::Ground> ground_shared() const { return {}; }
  virtual size_t triangle_count() const = 0;
  virtual bool sample_height(double x, double z, double& out_y, int* out_surface = nullptr) const = 0;
};

// Concrete BVH8-backed collision world.
class MeshCollisionWorld final : public ICollisionWorld, private drive::Ground {
 public:
  void build_from_tiles(const std::vector<ft360::FizTile>& tiles);
  void build_flat_fallback(float half_extent = 500.0f, float y = 0.0f);
  void set_ground(std::shared_ptr<drive::MeshGround> mesh);
  std::shared_ptr<drive::MeshGround> swap_ground(std::shared_ptr<drive::MeshGround> mesh);
  void set_route_ground(std::shared_ptr<drive::MeshGround> mesh);
  const drive::Ground* ground() const override { return mesh_ || route_ ? this : nullptr; }
  std::shared_ptr<const drive::Ground> ground_shared() const override {
    if (mesh_) return std::static_pointer_cast<const drive::Ground>(mesh_);
    return std::static_pointer_cast<const drive::Ground>(route_);
  }
  size_t triangle_count() const override {
    return (mesh_ ? mesh_->triangle_count() : 0) + (route_ ? route_->triangle_count() : 0);
  }
  bool sample_height(double x, double z, double& out_y, int* out_surface = nullptr) const override;

 private:
  bool raycast(const drive::Vec3& origin, const drive::Vec3& dir, double max_distance, drive::Hit& hit) const override;
  void sphere_contacts(const drive::Vec3& inside, const drive::SphereQuery* spheres, int n,
                       drive::SphereHit* hits) const override;
  std::shared_ptr<drive::MeshGround> mesh_;
  std::shared_ptr<drive::MeshGround> route_;
};

// Select the authored course cells plus their immediate neighbours (grid starts,
// driving lanes and seam crossings). Cell size and lattice origin come from COL.
std::vector<ft360::ColRecord> route_collision_records(const ft360::ColIndex& index,
                                                      std::span<const drive::Vec3> samples);

}  // namespace world
