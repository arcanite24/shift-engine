#pragma once

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "forzatech360/layout.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/title_update_mount.h"
#include "shift/vfs/vfs.h"
#include "world/world.h"
#include "world/world_backend.h"

namespace shift::forzatech_render {

inline world::WorldManifest build_track_manifest(const std::string& track, bool is_showroom, bool point_to_point) {
  world::WorldManifest m;
  m.game_id = "fh1";
  m.world_name = track;
  m.ribbon_name = "ribbon_00";
  m.kind = point_to_point ? world::WorldKind::kPointToPoint : world::WorldKind::kOpenWorld;
  m.bin_zip_vpath = "media/tracks/" + track + "/bin.zip";
  m.col_vpath = "media/tracks/" + track + "/ribbon_00/" + track + "_track_00.col";
  m.pvs_vpath = "media/tracks/" + track + "/ribbon_00/" + track + "_00.pvs";
  m.hex_vpath = "media/tracks/" + track + "/ribbon_00/" + track + "_00.hex";
  m.pvsz_lookup_vpath = "media/tracks/" + track + "/ribbon_00/pvszlookup_00.dat";
  m.filename_map_vpath = "media/tracks/" + track + "/ribbon_00/filenamemap_00.dat";
  m.track_settings_vpath = "media/tracks/" + track + "/tracksettings.xml";
  m.cubemap_vpath = "media/tracks/" + track + "/staticcarcubemap.xpr";
  m.crowd_vpath = "media/tracks/" + track + "/ribbon_00/" + track + "_00.crowd";
  m.is_showroom = is_showroom;
  m.default_spawn = is_showroom ? std::array<float, 3>{0.0f, 0.2f, 0.0f} : std::array<float, 3>{0.0f, 1.0f, 0.0f};
  m.default_heading_rad = 0.0f;
  return m;
}

inline world::WorldManifest select_world_manifest(const std::string& world_name, bool& out_is_showroom) {
  const std::string lo = shift::core::lower_ascii(world_name);
  out_is_showroom = false;
  if (lo == "coloradodirt" || lo == "rally") return build_track_manifest("coloradodirt", false, true);
  if (lo == "uiautoshow" || lo == "autoshow") {
    out_is_showroom = true;
    return build_track_manifest("uiautoshow", true, false);
  }
  if (lo == "uiworkshop" || lo == "workshop") {
    out_is_showroom = true;
    return build_track_manifest("uiworkshop", true, false);
  }
  if (lo == "uipaintshop" || lo == "paintshop") {
    out_is_showroom = true;
    return build_track_manifest("uipaintshop", true, false);
  }
  return world::make_fh1_colorado_manifest();
}

inline void mount_dlc_entry(shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& entry, int32_t& pri) {
  std::error_code ec;
  if (std::filesystem::is_directory(entry, ec)) {
    if (auto dm = shift::vfs::DirectoryMount::open(entry, nullptr)) {
      vfs.mount(std::move(dm), shift::vfs::MountLayer::kDlc, pri++, "");
    }
    return;
  }
  if (!std::filesystem::is_regular_file(entry, ec)) return;
  if (auto stfs = shift::vfs::StfsMount::open(entry, nullptr)) {
    vfs.mount(stfs, shift::vfs::MountLayer::kDlc, pri++);
    for (const auto& rel : stfs->list_files("media/dlczips")) {
      if (shift::core::iends_with_ascii(rel, ".zip")) {
        if (auto nz = shift::vfs::NestedZipMount::open(stfs, rel, nullptr)) {
          vfs.mount(std::move(nz), shift::vfs::MountLayer::kDlc, pri++);
        }
      }
    }
  } else if (shift::core::iends_with_ascii(entry.filename().string(), ".zip")) {
    if (auto zm = shift::vfs::ZipArchiveMount::open(entry, nullptr)) {
      vfs.mount(std::move(zm), shift::vfs::MountLayer::kDlc, pri++);
    }
  }
}

inline bool mount_forzatech_content(shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& game_root,
                                    const std::filesystem::path* tu_path, const std::filesystem::path* dlc_path,
                                    std::string* error) {
  std::error_code ec;
  if (game_root.empty() || !std::filesystem::exists(game_root, ec)) {
    if (error) *error = "game root does not exist: " + game_root.string();
    return false;
  }
  if (std::filesystem::is_regular_file(game_root, ec) &&
      shift::core::iends_with_ascii(game_root.filename().string(), ".iso")) {
    auto iso = shift::vfs::XisoMount::open(game_root, error);
    if (!iso) return false;
    vfs.mount(std::move(iso), shift::vfs::MountLayer::kBaseDisc);
  } else {
    auto dir = shift::vfs::DirectoryMount::open(game_root, error);
    if (!dir) return false;
    const std::string prefix = shift::core::iequals_ascii(game_root.filename().string(), "media") ? "media" : "";
    vfs.mount(std::move(dir), shift::vfs::MountLayer::kBaseDisc, 0, prefix);
  }
  if (tu_path && !tu_path->empty() && std::filesystem::exists(*tu_path, ec)) {
    shift::vfs::TitleUpdateMountStats tu_stats{};
    (void)shift::vfs::mount_title_update_path(vfs, *tu_path, tu_stats, 30, nullptr);
  }
  int32_t pri = 1;
  if (dlc_path && !dlc_path->empty() && std::filesystem::exists(*dlc_path, ec)) {
    if (std::filesystem::is_regular_file(*dlc_path, ec)) {
      mount_dlc_entry(vfs, *dlc_path, pri);
    } else if (std::filesystem::is_directory(*dlc_path, ec)) {
      std::vector<std::filesystem::path> entries;
      for (const auto& e : std::filesystem::directory_iterator(*dlc_path, ec)) entries.push_back(e.path());
      std::sort(entries.begin(), entries.end());
      for (const auto& e : entries) mount_dlc_entry(vfs, e, pri);
    }
  }
  return true;
}

}  // namespace shift::forzatech_render
