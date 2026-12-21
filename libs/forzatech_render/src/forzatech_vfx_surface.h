// FH1 media/physics.zip/surfaceTypes.xml (+ TU4 overlay) loader for faithful wheel VFX & sparks.
#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

#include "drive/surface_types.h"
#include "fh1data/collision.h"
#include "world/vfx.h"

namespace shift::forzatech_render {

class ForzaTechSurfaceVfxTable {
 public:
  void load(const std::filesystem::path& media_dir, const std::filesystem::path& world_dir);
  bool loaded() const { return !surfaces_.empty(); }
  bool should_spark(int32_t surface_index) const;
  void fill_wheel_surface_vfx(uint8_t surface_index, const drive::SurfacePhysicsTable& fallback, fh1::SurfaceType& out,
                              bool& out_offroad) const;

 private:
  std::vector<fh1::SurfaceType> surfaces_;
};

}  // namespace shift::forzatech_render
