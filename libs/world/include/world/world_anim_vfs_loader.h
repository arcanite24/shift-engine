// 100% VFS-backed SpectatorCatalog & AnimatedWorldSystem loader (FH1, FH2, FM3).
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "world/tod.h"

namespace shift::vfs {
class VirtualFileSystem;
}

namespace world {

class AnimatedWorldSystem;
struct SpectatorCatalog;

// Loads `media/spectators.zip` (FH1/FH2 `Male01` AND FM3 `Adam_01.dds.xds` textures,
// `.skinbin`, `.anim.bin`, `sprites.xds`, `shadow.dds`) and `media/animatedobjects.zip`
// (`.pgeo`, including FH2 Air Display Team / showcase aircraft / balloons) strictly via VFS.
bool load_spectator_catalog_from_vfs(SpectatorCatalog& cat, const shift::vfs::VirtualFileSystem& vfs,
                                     std::string* error = nullptr);

// Initializes `AnimatedWorldSystem` strictly via VFS (zero host-FS paths).
bool init_animated_world_from_vfs(AnimatedWorldSystem& anim, const shift::vfs::VirtualFileSystem& vfs,
                                  const TrackPostConfig& post_cfg, std::string_view world_name,
                                  std::string* error = nullptr);

// Scans `media/tracks/<world>/bin.zip` for kind-4 animated `.pgeo` assets via VFS.
// Async poll version returns >0 once background scan completes and merges into `catalog`.
size_t load_world_kind4_pgeos_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view world_name,
                                       SpectatorCatalog& catalog);
size_t load_world_kind4_pgeos_from_vfs_sync(const shift::vfs::VirtualFileSystem& vfs, std::string_view world_name,
                                            SpectatorCatalog& catalog);
void stop_world_kind4_pgeo_vfs_scan();

}  // namespace world
