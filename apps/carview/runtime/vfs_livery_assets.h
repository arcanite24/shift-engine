// Title-agnostic VFS vinyl shape library (`media/Livery.zip` .carbin shapes),
// per-car `LiveryMasks/*.tga` loader, and 1024x1024 RGBA8 livery rasterizer.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "cars/livery.h"

namespace shift::vfs {
class VirtualFileSystem;
}

namespace carview {

class VfsLiveryAssets {
 public:
  bool open_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string* error = nullptr);
  bool is_open() const { return !vinyls_.empty() || !decals_.empty(); }

  const std::vector<std::string>& vinyl_names() const { return vinyls_; }
  const std::vector<std::string>& decal_names() const { return decals_; }
  size_t total_shapes() const { return vinyls_.size() + decals_.size(); }

  const cars::VinylMesh* load_shape(const shift::vfs::VirtualFileSystem& vfs, const std::string& member_path,
                                    std::string* error = nullptr);

  // Loads per-plane LiveryMasks/<plane>.tga alpha masks from the car's VFS archive.
  static bool load_car_masks_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view car_media,
                                      cars::LiveryMaskSet& out, std::string* error = nullptr);

  // Composites `doc` (both disc .carbin vector shapes and built-in primitives) to RGBA8.
  bool composite(const shift::vfs::VirtualFileSystem& vfs, const cars::LiveryDocument& doc,
                 const std::vector<cars::bake::LiveryPlane>* planes, const cars::LiveryMaskSet* masks,
                 std::vector<uint8_t>& out_rgba, uint32_t size = 1024u);

 private:
  std::string archive_vpath_;
  std::vector<std::string> vinyls_;
  std::vector<std::string> decals_;
  std::map<std::string, cars::VinylMesh> cache_;
};

}  // namespace carview
