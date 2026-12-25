#include "forzatech_audio_mount.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "shift/core/string_utils.h"
#include "shift/vfs/title_update_mount.h"

namespace shift::forzatech_audio {
namespace {

namespace fs = std::filesystem;

void mount_audio_dlc_entry(shift::vfs::VirtualFileSystem& vfs, const fs::path& entry, int32_t& pri) {
  std::error_code ec;
  if (fs::is_directory(entry, ec)) {
    size_t pkgs = 0u;
    (void)shift::vfs::mount_disc2_stfs_directory_or_iso(vfs, entry, shift::vfs::MountPriority::kDisc2 + pri, &pkgs,
                                                        nullptr);
    if (pkgs > 0u) {
      pri += int32_t(pkgs);
      return;
    }
    if (auto dm = shift::vfs::DirectoryMount::open(entry, nullptr)) {
      vfs.mount(std::move(dm), shift::vfs::MountLayer::kDlc, pri++);
    }
    for (const auto& sub : fs::recursive_directory_iterator(entry, ec)) {
      if (!sub.is_regular_file(ec)) continue;
      if (!shift::core::iends_with_ascii(sub.path().filename().string(), ".zip")) continue;
      if (auto zm = shift::vfs::ZipArchiveMount::open(sub.path(), nullptr)) {
        vfs.mount(std::move(zm), shift::vfs::MountLayer::kDlc, pri++);
      }
    }
    return;
  }
  if (!fs::is_regular_file(entry, ec)) return;
  size_t pkgs = 0u;
  if (shift::vfs::mount_disc2_stfs_directory_or_iso(vfs, entry, shift::vfs::MountPriority::kDisc2 + pri, &pkgs,
                                                    nullptr) &&
      pkgs > 0u) {
    pri += int32_t(pkgs);
    return;
  }
  if (shift::core::iends_with_ascii(entry.filename().string(), ".zip")) {
    if (auto zm = shift::vfs::ZipArchiveMount::open(entry, nullptr)) {
      vfs.mount(std::move(zm), shift::vfs::MountLayer::kDlc, pri++);
    }
  }
}

void mount_base_audio_archives(shift::vfs::VirtualFileSystem& vfs, const ShiftAudioMountDesc& desc) {
  for (const char* vpath : {"media/media.zip", "media/audio.zip"}) {
    if (auto host = vfs.resolve_host_path(vpath)) {
      if (auto zm = shift::vfs::ZipArchiveMount::open(*host, nullptr)) {
        vfs.mount(std::move(zm), shift::vfs::MountLayer::kBaseDisc, 1);
      }
    }
  }
  int32_t pri = -10;
  if (desc.world_name && *desc.world_name) {
    if (mount_track_audio_zip(vfs, desc.world_name, pri)) pri -= 2;
  }
  for (const char* homespace : {"uiautoshow", "uiworkshop", "uipaintshop"}) {
    if (mount_track_audio_zip(vfs, homespace, pri)) pri -= 2;
  }
}

}  // namespace

bool mount_track_audio_zip(shift::vfs::VirtualFileSystem& vfs, std::string_view world_name, int32_t sub_priority) {
  if (world_name.empty()) return false;
  std::string track = shift::core::lower_ascii(world_name);
  const size_t sep = track.find_first_of("/:#");
  if (sep != std::string::npos) track.resize(sep);
  if (track.empty()) return false;
  const std::string bin_vpath = "media/tracks/" + track + "/bin.zip";
  if (auto host = vfs.resolve_host_path(bin_vpath)) {
    if (auto zm = shift::vfs::ZipArchiveMount::open(*host, nullptr)) {
      vfs.mount(zm, shift::vfs::MountLayer::kBaseDisc, sub_priority, "media/audio/ambience");
      vfs.mount(std::move(zm), shift::vfs::MountLayer::kBaseDisc, sub_priority - 1, "media/audio/tracks/" + track);
      return true;
    }
  }
  return vfs.exists(bin_vpath);
}

bool mount_audio_vfs(shift::vfs::VirtualFileSystem& vfs, const ShiftAudioMountDesc& desc, std::string& err) {
  const fs::path root(desc.game_root);
  std::error_code ec;
  if (!fs::exists(root, ec)) {
    err = "game_root does not exist: " + root.string();
    return false;
  }
  if (fs::is_regular_file(root, ec) && shift::core::iends_with_ascii(root.filename().string(), ".iso")) {
    auto iso = shift::vfs::XisoMount::open(root, &err);
    if (!iso) return false;
    vfs.mount(std::move(iso), shift::vfs::MountLayer::kBaseDisc, 0);
  } else {
    auto base_dir = shift::vfs::DirectoryMount::open(root);
    if (!base_dir) {
      err = "failed to open game_root directory mount";
      return false;
    }
    const std::string prefix = shift::core::iequals_ascii(root.filename().string(), "media") ? "media" : "";
    vfs.mount(std::move(base_dir), shift::vfs::MountLayer::kBaseDisc, 0, prefix);
  }

  if (desc.tu_path && *desc.tu_path) {
    const fs::path tp(desc.tu_path);
    if (fs::exists(tp, ec)) {
      shift::vfs::TitleUpdateMountStats tu_stats{};
      (void)shift::vfs::mount_title_update_path(vfs, tp, tu_stats, 30, nullptr);
    }
  }
  if (desc.disc2_path && *desc.disc2_path) {
    const fs::path d2(desc.disc2_path);
    if (fs::exists(d2, ec)) {
      size_t d2_pkgs = 0u;
      (void)shift::vfs::mount_disc2_stfs_directory_or_iso(vfs, d2, shift::vfs::MountPriority::kDisc2, &d2_pkgs,
                                                          nullptr);
    }
  }
  if (desc.dlc_dir && *desc.dlc_dir) {
    const fs::path dp(desc.dlc_dir);
    size_t disc2_pkgs = 0u;
    (void)shift::vfs::mount_disc2_stfs_directory_or_iso(vfs, dp, shift::vfs::MountPriority::kDisc2, &disc2_pkgs,
                                                        nullptr);
    if (disc2_pkgs == 0u && fs::exists(dp, ec)) {
      int32_t pri = 1;
      if (fs::is_regular_file(dp, ec)) {
        mount_audio_dlc_entry(vfs, dp, pri);
      } else if (fs::is_directory(dp, ec)) {
        std::vector<fs::path> entries;
        for (const auto& e : fs::directory_iterator(dp, ec)) entries.push_back(e.path());
        std::sort(entries.begin(), entries.end());
        for (const auto& e : entries) mount_audio_dlc_entry(vfs, e, pri);
      }
    }
  }
  const uint32_t nmods = std::min<uint32_t>(desc.mod_root_count, SHIFT_AUDIO_MAX_EXTRA_ROOTS);
  for (uint32_t i = 0; i < nmods; ++i) {
    if (desc.mod_roots[i] && *desc.mod_roots[i]) {
      if (auto dm = shift::vfs::DirectoryMount::open(fs::path(desc.mod_roots[i]))) {
        vfs.mount(std::move(dm), shift::vfs::MountLayer::kUserMod, int32_t(i));
      }
    }
  }

  mount_base_audio_archives(vfs, desc);
  return true;
}

std::string resolve_audio_game_id(const shift::vfs::VirtualFileSystem& vfs, const ShiftAudioMountDesc& desc) {
  switch (desc.title_id) {
    case 1u:
      return "fh1";
    case 2u:
      return "fh2";
    case 3u:
      return "fm3";
    case 4u:
      return "fm4";
    default:
      break;
  }
  if (desc.game_id && *desc.game_id) return shift::core::lower_ascii(desc.game_id);
  if ((desc.world_name && shift::core::iequals_ascii(desc.world_name, "anthem")) ||
      vfs.exists("media/tracks/anthem/bin.zip")) {
    return "fh2";
  }
  if (vfs.exists("media/digitalgauges") || vfs.exists("media/tracks/lagunaseca/bin.zip") ||
      vfs.exists("media/tracks/amalfigp/bin.zip") || vfs.exists("media/audio/music/environmentlayermapping.xml")) {
    return "fm3";
  }
  return "fh1";
}

}  // namespace shift::forzatech_audio
