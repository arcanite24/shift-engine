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

class VfsZipAudioMount final : public shift::vfs::IMountSource {
 public:
  static std::shared_ptr<VfsZipAudioMount> open(const shift::vfs::VirtualFileSystem& vfs, std::string archive_vpath) {
    auto sz = std::make_unique<shift::vfs::StreamingZipArchive>();
    if (!sz->open(vfs, archive_vpath, nullptr)) return nullptr;
    auto m = std::make_shared<VfsZipAudioMount>();
    m->archive_vpath_ = std::move(archive_vpath);
    m->members_ = sz->list_members();
    std::sort(m->members_.begin(), m->members_.end());
    m->zip_ = std::move(sz);
    return m;
  }

  std::string describe() const override { return "vfs-zip:" + archive_vpath_; }
  bool exists(std::string_view normalized_rel) const override { return zip_ && zip_->has_member(normalized_rel); }
  bool read_file(std::string_view normalized_rel, std::vector<uint8_t>& out, std::string* error) const override {
    return zip_ && zip_->read_member(normalized_rel, out, error);
  }
  std::vector<std::string> list_files(std::string_view normalized_prefix) const override {
    std::vector<std::string> out;
    for (const auto& k : members_) {
      if (normalized_prefix.empty() ||
          (k.size() >= normalized_prefix.size() && k.compare(0, normalized_prefix.size(), normalized_prefix) == 0 &&
           (k.size() == normalized_prefix.size() || k[normalized_prefix.size()] == '/'))) {
        out.push_back(k);
      }
    }
    return out;
  }

 private:
  std::string archive_vpath_;
  std::unique_ptr<shift::vfs::StreamingZipArchive> zip_;
  std::vector<std::string> members_;
};

void mount_base_audio_archives(shift::vfs::VirtualFileSystem& vfs, const ShiftAudioMountDesc& desc,
                               std::string_view gid) {
  for (const char* vpath : {"media/media.zip", "media/audio.zip"}) {
    if (auto host = vfs.resolve_host_path(vpath)) {
      if (auto zm = shift::vfs::ZipArchiveMount::open(*host, nullptr)) {
        vfs.mount(std::move(zm), shift::vfs::MountLayer::kBaseDisc, 1);
      }
    } else if (vfs.exists(vpath)) {
      if (auto vzm = VfsZipAudioMount::open(vfs, vpath)) {
        vfs.mount(std::move(vzm), shift::vfs::MountLayer::kBaseDisc, 1);
      }
    }
  }
  int32_t pri = -10;
  if (desc.world_name && *desc.world_name) {
    if (mount_track_audio_zip(vfs, desc.world_name, pri)) pri -= 2;
  }
  if (gid == "fm4") {
    for (const char* hs : {"homespace_alps", "topgearstudio"}) {
      if (mount_track_audio_zip(vfs, hs, pri)) pri -= 2;
    }
    return;
  }
  if (gid == "fm3") return;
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
  if (track == "bernesealps") track = "alps";
  const std::string bin_vpath = "media/tracks/" + track + "/bin.zip";
  if (auto host = vfs.resolve_host_path(bin_vpath)) {
    if (auto zm = shift::vfs::ZipArchiveMount::open(*host, nullptr)) {
      vfs.mount(zm, shift::vfs::MountLayer::kBaseDisc, sub_priority, "media/audio/ambience");
      vfs.mount(std::move(zm), shift::vfs::MountLayer::kBaseDisc, sub_priority - 1, "media/audio/tracks/" + track);
      return true;
    }
  }
  if (vfs.exists(bin_vpath)) {
    if (auto vzm = VfsZipAudioMount::open(vfs, bin_vpath)) {
      vfs.mount(vzm, shift::vfs::MountLayer::kBaseDisc, sub_priority, "media/audio/ambience");
      vfs.mount(std::move(vzm), shift::vfs::MountLayer::kBaseDisc, sub_priority - 1, "media/audio/tracks/" + track);
      return true;
    }
  }
  return !vfs.list_files("media/tracks/" + track).empty() || !vfs.list_files("media/audio/tracks/" + track).empty();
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

  const std::string gid = resolve_audio_game_id(vfs, desc);
  mount_base_audio_archives(vfs, desc, gid);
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
  uint32_t xex_tid = 0u;
  if (shift::vfs::read_xex2_title_id(vfs, xex_tid)) {
    if (xex_tid == 0x4D530910u) return "fm4";
    if (xex_tid == 0x4D53084Du) return "fm3";
    if (xex_tid == 0x4D530AA4u) return "fh2";
    if (xex_tid == 0x4D5309C9u) return "fh1";
  }
  if (desc.world_name && *desc.world_name) {
    const std::string wlo = shift::core::lower_ascii(desc.world_name);
    if (wlo == "anthem") return "fh2";
    if (wlo.find("bernesealps") != std::string::npos || wlo == "alps" || wlo.find("topgear") != std::string::npos ||
        wlo.find("hockenheim") != std::string::npos || wlo.find("physicstrack") != std::string::npos) {
      return "fm4";
    }
  }
  if (vfs.exists("media/tracks/anthem/bin.zip")) return "fh2";
  // Detect FM4 strictly BEFORE LagunaSeca (FM4 also ships LagunaSeca!).
  if (vfs.exists("media/tracks/bernesealps/bin.zip") || vfs.exists("media/tracks/alps/bin.zip") ||
      vfs.exists("media/tracks/topgear/bin.zip") || vfs.exists("media/tracks/hockenheim/bin.zip") ||
      vfs.exists("media/tracks/physicstrack/bin.zip") || vfs.exists("media/tracks/homespace_alps/bin.zip")) {
    return "fm4";
  }
  if (vfs.exists("media/digitalgauges") || vfs.exists("media/tracks/lagunaseca/bin.zip") ||
      vfs.exists("media/tracks/amalfigp/bin.zip") || vfs.exists("media/audio/music/environmentlayermapping.xml")) {
    return "fm3";
  }
  return "fh1";
}

}  // namespace shift::forzatech_audio
