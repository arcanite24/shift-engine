// Session-scoped cache for decoded media/cars/shared.zip, base ShaderSettings XMLs,
// media/wheels/tirec.zip + tirea.zip, and recently decoded wheel bakes (avoids 12x LZX
// re-decompression per race grid).
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "cars/bake_format.h"
#include "cars/shader_settings.h"
#include "shift/vfs/vfs.h"

namespace carview {

struct VfsCarSharedPayload {
  cars::bake::Bake shared;
  cars::bake::Bake tyre;
  cars::bake::Bake tyre_textures;
  cars::ShaderSettingsSet base_shader_settings;
};

using VfsCarSharedBuilderFn = std::function<void(VfsCarSharedPayload&)>;
using VfsWheelBuilderFn = std::function<bool(cars::bake::Bake&)>;

// Returns cached shared/tyre/base-shader-settings payload for `vfs`, invoking `builder`
// once per VFS instance/mount_count. Thread-safe across AsyncCarStreamer workers.
std::shared_ptr<const VfsCarSharedPayload> get_or_build_vfs_car_shared_cache(const shift::vfs::VirtualFileSystem& vfs,
                                                                             const VfsCarSharedBuilderFn& builder);

// Returns cached decoded wheel/rim bake for `(vfs, wheel_stem, is_tyre)` (bounded LRU),
// invoking `builder` on cache miss.
bool get_or_build_vfs_wheel_cache(const shift::vfs::VirtualFileSystem& vfs, std::string_view wheel_stem, bool is_tyre,
                                  const VfsWheelBuilderFn& builder, cars::bake::Bake& out);

// Clears cached payloads associated with `vfs` (safe to call on shutdown/remount).
void clear_vfs_car_shared_cache(const shift::vfs::VirtualFileSystem* vfs = nullptr);

}  // namespace carview
