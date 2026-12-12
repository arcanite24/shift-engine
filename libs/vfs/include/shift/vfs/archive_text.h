#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "shift/vfs/vfs.h"

namespace shift::vfs {

// A qualified member selects an exact loose override first. Legacy basename
// requests search the archive, then the loose directory and optional subfolder.
inline std::string read_archive_text(const VirtualFileSystem& vfs, const StreamingZipArchive* zip, std::string_view key,
                                     std::string_view loose_dir, std::string* matched = nullptr,
                                     std::string_view subfolder = {}) {
  std::vector<uint8_t> bytes;
  const std::string prefix = std::string(loose_dir) + "/";
  const bool exact = key.find('/') != std::string_view::npos;
  std::string member = prefix + std::string(key);
  bool found = exact && vfs.read_file(member, bytes);
  if (!found && zip && zip->is_open()) {
    member = key;
    found = (exact || zip->find_by_basename(key, member)) && zip->read_member(member, bytes);
  }
  if (!found && !exact) {
    member = prefix + std::string(key);
    found = vfs.read_file(member, bytes);
    if (!found && !subfolder.empty()) {
      member = prefix + std::string(subfolder) + "/" + std::string(key);
      found = vfs.read_file(member, bytes);
    }
  }
  if (!found) return {};
  if (matched) *matched = member;
  return std::string(bytes.begin(), bytes.end());
}

}  // namespace shift::vfs
