// Generic Xbox 360 Title Update (STFS / ZIP / loose directory) VFS mounting helpers.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>

#include "shift/vfs/vfs.h"

namespace shift::vfs {

struct TitleUpdateMountStats {
  bool mounted = false;
  size_t packages_mounted = 0;
  size_t file_count = 0;
  size_t media_zip_members = 0;
  uint32_t title_id = 0;
  std::string display_name;
  std::string source_label;
};

// Mounts an Xbox 360 Title Update package (`.zip` wrapping an STFS container or loose overlay,
// raw STFS `CON `/`LIVE`/`PIRS`, or a directory containing STFS packages / ZIPs / loose files)
// into `vfs` at MountLayer::kTitleUpdate with `sub_priority`.
bool mount_title_update_path(VirtualFileSystem& vfs, const std::filesystem::path& tu_path, TitleUpdateMountStats& stats,
                             int32_t sub_priority = 30, std::string* error = nullptr);

// Extracts the Xbox 360 XEX2 Execution Info Title ID from `default.xex` mounted in `vfs`, if present.
bool read_xex2_title_id(const VirtualFileSystem& vfs, uint32_t& out_title_id);

// Case-insensitive host filesystem path resolver across path components under `root`.
std::filesystem::path resolve_host_path_ci(const std::filesystem::path& root,
                                           std::initializer_list<std::string_view> parts);

}  // namespace shift::vfs
