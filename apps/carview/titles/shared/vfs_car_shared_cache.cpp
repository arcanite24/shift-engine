#include "titles/shared/vfs_car_shared_cache.h"

#include <mutex>
#include <unordered_map>

#include "shift/core/string_utils.h"

namespace carview {
namespace {

struct VfsCacheBucket {
  size_t mount_count = 0u;
  std::shared_ptr<const VfsCarSharedPayload> shared;
  std::unordered_map<std::string, std::shared_ptr<const cars::bake::Bake>> wheels;
};

struct GlobalVfsCarCache {
  std::mutex mu;
  std::unordered_map<const shift::vfs::VirtualFileSystem*, VfsCacheBucket> by_vfs;
};

GlobalVfsCarCache& global_cache() {
  static GlobalVfsCarCache c;
  return c;
}

constexpr size_t kMaxCachedWheelsPerVfs = 64u;

}  // namespace

std::shared_ptr<const VfsCarSharedPayload> get_or_build_vfs_car_shared_cache(const shift::vfs::VirtualFileSystem& vfs,
                                                                             const VfsCarSharedBuilderFn& builder) {
  const size_t mc = vfs.mount_count();
  auto& gc = global_cache();
  {
    std::lock_guard<std::mutex> lk(gc.mu);
    auto it = gc.by_vfs.find(&vfs);
    if (it != gc.by_vfs.end() && it->second.mount_count == mc && it->second.shared) {
      return it->second.shared;
    }
  }
  auto built = std::make_shared<VfsCarSharedPayload>();
  builder(*built);
  std::lock_guard<std::mutex> lk(gc.mu);
  auto& bucket = gc.by_vfs[&vfs];
  if (bucket.mount_count != mc) {
    bucket.mount_count = mc;
    bucket.wheels.clear();
  }
  if (!bucket.shared) bucket.shared = std::move(built);
  return bucket.shared;
}

bool get_or_build_vfs_wheel_cache(const shift::vfs::VirtualFileSystem& vfs, std::string_view wheel_stem, bool is_tyre,
                                  const VfsWheelBuilderFn& builder, cars::bake::Bake& out) {
  if (wheel_stem.empty()) return false;
  const size_t mc = vfs.mount_count();
  const std::string key = shift::core::lower_ascii(wheel_stem) + (is_tyre ? ":t" : ":w");
  auto& gc = global_cache();
  {
    std::lock_guard<std::mutex> lk(gc.mu);
    auto it = gc.by_vfs.find(&vfs);
    if (it != gc.by_vfs.end() && it->second.mount_count == mc) {
      auto wit = it->second.wheels.find(key);
      if (wit != it->second.wheels.end()) {
        if (!wit->second) return false;
        out = *wit->second;
        return true;
      }
    }
  }
  auto built = std::make_shared<cars::bake::Bake>();
  const bool ok = builder(*built);
  {
    std::lock_guard<std::mutex> lk(gc.mu);
    auto& bucket = gc.by_vfs[&vfs];
    if (bucket.mount_count != mc) {
      bucket.mount_count = mc;
      bucket.shared.reset();
      bucket.wheels.clear();
    }
    if (bucket.wheels.size() >= kMaxCachedWheelsPerVfs) bucket.wheels.clear();
    bucket.wheels[key] = ok ? built : std::shared_ptr<const cars::bake::Bake>{};
  }
  if (ok) out = std::move(*built);
  return ok;
}

void clear_vfs_car_shared_cache(const shift::vfs::VirtualFileSystem* vfs) {
  auto& gc = global_cache();
  std::lock_guard<std::mutex> lk(gc.mu);
  if (vfs) {
    gc.by_vfs.erase(vfs);
  } else {
    gc.by_vfs.clear();
  }
}

}  // namespace carview
