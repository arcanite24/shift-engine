// Generic Xbox 360 STFS/DLC content-root and ForzaTech track-directory discovery
// helpers shared across Shift Engine libraries (no hardcoded Title IDs or world names).
#pragma once

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "shift/core/string_utils.h"

namespace shift::core {

inline std::vector<std::filesystem::path> find_xbox_title_dirs(const std::filesystem::path& state_root) {
  std::vector<std::filesystem::path> out;
  std::error_code ec;
  const auto content_root = state_root / "user" / "0000000000000000";
  if (!std::filesystem::is_directory(content_root, ec)) return out;
  for (const auto& entry : std::filesystem::directory_iterator(content_root, ec)) {
    if (entry.is_directory(ec)) out.push_back(entry.path());
  }
  std::sort(out.begin(), out.end());
  return out;
}

inline std::filesystem::path first_xbox_title_dir(const std::filesystem::path& state_root) {
  auto dirs = find_xbox_title_dirs(state_root);
  return dirs.empty() ? std::filesystem::path{} : std::move(dirs.front());
}

inline std::filesystem::path first_xbox_dlc_dir(const std::filesystem::path& state_root) {
  const auto title = first_xbox_title_dir(state_root);
  return title.empty() ? std::filesystem::path{} : (title / "00000002");
}

inline std::vector<std::filesystem::path> find_xbox_dlc_package_roots(const std::filesystem::path& root) {
  std::vector<std::filesystem::path> out;
  std::error_code ec;
  auto push_if_dir = [&](const std::filesystem::path& p) {
    if (!p.empty() && std::filesystem::is_directory(p, ec)) out.push_back(p);
  };
  for (const auto& td : find_xbox_title_dirs(root)) push_if_dir(td / "00000002");
  push_if_dir(root / "00000002");
  push_if_dir(root);
  return out;
}

inline std::vector<std::filesystem::path> find_track_subdirs(const std::filesystem::path& tracks_root) {
  std::vector<std::filesystem::path> out;
  std::error_code ec;
  if (!std::filesystem::is_directory(tracks_root, ec)) return out;
  for (const auto& entry : std::filesystem::directory_iterator(tracks_root, ec)) {
    if (entry.is_directory(ec)) out.push_back(entry.path());
  }
  std::sort(out.begin(), out.end());
  return out;
}

inline std::filesystem::path find_track_file_by_suffix(const std::filesystem::path& tracks_root,
                                                       std::string_view suffix_lower) {
  std::error_code ec;
  for (const auto& dir : find_track_subdirs(tracks_root)) {
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
      if (!entry.is_regular_file(ec)) continue;
      if (iends_with_ascii(entry.path().filename().string(), suffix_lower)) return entry.path();
    }
  }
  return {};
}

inline std::filesystem::path find_track_subpath(const std::filesystem::path& tracks_root,
                                                const std::filesystem::path& rel_subpath) {
  std::error_code ec;
  for (const auto& dir : find_track_subdirs(tracks_root)) {
    const auto cand = dir / rel_subpath;
    if (std::filesystem::exists(cand, ec)) return cand;
  }
  return {};
}

}  // namespace shift::core
