#include "shift/vfs/title_update_mount.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <memory>
#include <string_view>
#include <vector>

#include "shift/core/string_utils.h"

namespace shift::vfs {
namespace fs = std::filesystem;

namespace {

using shift::core::iends_with_ascii;
using shift::core::iequals_ascii;

bool is_stfs_magic_bytes(const uint8_t* p) {
  return (std::memcmp(p, "CON ", 4) == 0) || (std::memcmp(p, "LIVE", 4) == 0) || (std::memcmp(p, "PIRS", 4) == 0);
}

bool is_zip_magic_bytes(const uint8_t* p) {
  return p[0] == 0x50u && p[1] == 0x4Bu && p[2] == 0x03u && p[3] == 0x04u;
}

bool read_file_magic(const fs::path& p, uint8_t out[4]) {
  std::ifstream f(p, std::ios::binary);
  return static_cast<bool>(f && f.read(reinterpret_cast<char*>(out), 4));
}

bool needs_media_prefix(const IMountSource& src) {
  if (!src.list_files("media").empty()) return false;
  return !src.list_files("db").empty() || !src.list_files("gamemodes").empty() ||
         !src.list_files("gametunablesettings").empty() || !src.list_files("tracks").empty() ||
         !src.list_files("stringtables").empty() || !src.list_files("audio").empty() || !src.list_files("ui").empty();
}

bool looks_like_stfs_candidate_name(std::string_view rel, size_t total_members) {
  if (total_members <= 16u) return true;
  const size_t slash = rel.rfind('/');
  const std::string_view base = (slash == std::string_view::npos) ? rel : rel.substr(slash + 1);
  if (base.size() >= 2 && std::tolower(static_cast<unsigned char>(base[0])) == 't' &&
      std::tolower(static_cast<unsigned char>(base[1])) == 'u') {
    return true;
  }
  if (base.find('.') == std::string_view::npos) return true;
  return iends_with_ascii(base, ".stfs") || iends_with_ascii(base, ".bin") || iends_with_ascii(base, ".pkg");
}

void mount_stfs_package(VirtualFileSystem& vfs, std::shared_ptr<StfsMount> stfs, int32_t sub_priority,
                        TitleUpdateMountStats& stats) {
  if (!stfs) return;
  const size_t stfs_files = stfs->file_count();
  const uint32_t tid = stfs->title_id();
  const std::string dname = stfs->display_name();
  const std::string desc = stfs->describe();

  vfs.mount(stfs, MountLayer::kTitleUpdate, sub_priority);
  stats.mounted = true;
  ++stats.packages_mounted;
  stats.file_count += stfs_files;
  if (stats.title_id == 0u && tid != 0u) stats.title_id = tid;
  if (stats.display_name.empty() && !dname.empty()) stats.display_name = dname;
  if (stats.source_label.empty()) stats.source_label = desc;

  if (stfs->exists("media.zip")) {
    if (auto mzip = NestedZipMount::open(stfs, "media.zip", nullptr)) {
      const std::string prefix = needs_media_prefix(*mzip) ? "media" : "";
      const size_t members = mzip->member_count();
      vfs.mount(std::move(mzip), MountLayer::kTitleUpdate, sub_priority + 1, prefix);
      stats.media_zip_members += members;
      stats.file_count += members;
    }
  }

  constexpr std::string_view kDlcPrefix = "media/dlczips/";
  for (const auto& rel : stfs->list_files("media/dlczips")) {
    if (rel.size() <= kDlcPrefix.size() || rel.compare(0, kDlcPrefix.size(), kDlcPrefix) != 0) continue;
    const std::string_view tail = std::string_view(rel).substr(kDlcPrefix.size());
    if (tail.find('/') != std::string_view::npos || !iends_with_ascii(tail, ".zip")) continue;
    if (auto nzip = NestedZipMount::open(stfs, rel, nullptr)) {
      const size_t members = nzip->member_count();
      vfs.mount(std::move(nzip), MountLayer::kTitleUpdate, sub_priority + 2);
      stats.file_count += members;
    }
  }
}

bool mount_tu_zip_file(VirtualFileSystem& vfs, const fs::path& zip_path, int32_t sub_priority,
                       TitleUpdateMountStats& stats, std::string* error) {
  auto zip = ZipArchiveMount::open(zip_path, error);
  if (!zip) return false;

  const auto members = zip->list_files("");
  size_t stfs_found = 0;
  for (const auto& rel : members) {
    if (!looks_like_stfs_candidate_name(rel, members.size())) continue;
    std::vector<uint8_t> raw;
    if (!zip->read_file(rel, raw, nullptr)) continue;
    if (raw.size() < 0x03B0u || !is_stfs_magic_bytes(raw.data())) continue;
    auto shared_buf = std::make_shared<std::vector<uint8_t>>(std::move(raw));
    if (auto stfs = StfsMount::open_buffer(std::move(shared_buf), rel, nullptr)) {
      mount_stfs_package(vfs, std::move(stfs), sub_priority, stats);
      ++stfs_found;
    }
  }
  if (stfs_found > 0) return true;

  if (zip->member_count() == 0) {
    if (error) *error = "Title Update ZIP archive is empty: " + zip_path.string();
    return false;
  }
  const std::string prefix = needs_media_prefix(*zip) ? "media" : "";
  const size_t count = zip->member_count();
  const std::string desc = zip->describe();
  vfs.mount(std::move(zip), MountLayer::kTitleUpdate, sub_priority, prefix);
  stats.mounted = true;
  stats.file_count += count;
  if (stats.source_label.empty()) stats.source_label = desc;
  return true;
}

bool mount_tu_directory(VirtualFileSystem& vfs, const fs::path& tu_path, int32_t sub_priority,
                        TitleUpdateMountStats& stats, std::string* error) {
  const size_t before_pkgs = stats.packages_mounted;
  const size_t before_files = stats.file_count;

  std::error_code ec;
  std::vector<fs::path> all_files;
  for (auto it = fs::recursive_directory_iterator(tu_path, fs::directory_options::skip_permission_denied, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    std::error_code fec;
    if (it->is_regular_file(fec)) all_files.push_back(it->path());
  }
  std::sort(all_files.begin(), all_files.end(),
            [](const fs::path& a, const fs::path& b) { return a.generic_string() < b.generic_string(); });

  bool has_loose_files = false;
  for (const auto& p : all_files) {
    std::error_code fec;
    const uint64_t fsz = fs::file_size(p, fec);
    uint8_t magic[4]{};
    bool handled = false;
    if (!fec && fsz >= 0x03B0u && read_file_magic(p, magic) && is_stfs_magic_bytes(magic)) {
      if (auto stfs = StfsMount::open(p, nullptr)) {
        mount_stfs_package(vfs, std::move(stfs), sub_priority, stats);
        handled = true;
      }
    } else if (!fec && fsz >= 22u && iequals_ascii(p.extension().string(), ".zip") && read_file_magic(p, magic) &&
               is_zip_magic_bytes(magic)) {
      if (mount_tu_zip_file(vfs, p, sub_priority, stats, nullptr)) handled = true;
    }
    if (!handled) has_loose_files = true;
  }

  if (has_loose_files) {
    if (auto dir = DirectoryMount::open(tu_path, nullptr)) {
      const std::string prefix =
          (iequals_ascii(tu_path.filename().string(), "media") || needs_media_prefix(*dir)) ? "media" : "";
      const size_t cnt = dir->file_count();
      const std::string desc = dir->describe();
      vfs.mount(std::move(dir), MountLayer::kTitleUpdate, sub_priority - 1, prefix);
      stats.mounted = true;
      stats.file_count += cnt;
      if (stats.source_label.empty()) stats.source_label = desc;
    }
  }

  if (stats.packages_mounted == before_pkgs && stats.file_count == before_files) {
    if (error) *error = "Title Update directory contains no STFS packages or overlay files: " + tu_path.string();
    return false;
  }
  return true;
}

}  // namespace

bool mount_title_update_path(VirtualFileSystem& vfs, const fs::path& tu_path, TitleUpdateMountStats& stats,
                             int32_t sub_priority, std::string* error) {
  std::error_code ec;
  if (tu_path.empty() || !fs::exists(tu_path, ec)) {
    if (error) *error = "Title Update path does not exist: " + tu_path.string();
    return false;
  }

  if (fs::is_regular_file(tu_path, ec)) {
    uint8_t magic[4]{};
    if (!read_file_magic(tu_path, magic)) {
      if (error) *error = "cannot read Title Update file: " + tu_path.string();
      return false;
    }
    if (is_stfs_magic_bytes(magic)) {
      auto stfs = StfsMount::open(tu_path, error);
      if (!stfs) return false;
      mount_stfs_package(vfs, std::move(stfs), sub_priority, stats);
      return true;
    }
    if (is_zip_magic_bytes(magic) || iequals_ascii(tu_path.extension().string(), ".zip")) {
      return mount_tu_zip_file(vfs, tu_path, sub_priority, stats, error);
    }
    if (error) *error = "unsupported Title Update file (expected .zip or STFS container): " + tu_path.string();
    return false;
  }

  if (fs::is_directory(tu_path, ec)) {
    return mount_tu_directory(vfs, tu_path, sub_priority, stats, error);
  }

  if (error) *error = "unsupported Title Update path: " + tu_path.string();
  return false;
}

bool read_xex2_title_id(const VirtualFileSystem& vfs, uint32_t& out_title_id) {
  if (!vfs.exists("default.xex")) return false;
  std::vector<uint8_t> buf;
  bool ok = vfs.read_file_range("default.xex", 0, 4096, buf, nullptr);
  if (!ok) {
    const auto sz = vfs.file_size("default.xex");
    if (!sz || *sz <= 65536u) ok = vfs.read_file("default.xex", buf, nullptr);
  }
  if (!ok || buf.size() < 0x18u || std::memcmp(buf.data(), "XEX2", 4) != 0) return false;
  auto rd32 = [](const uint8_t* p) -> uint32_t {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
  };
  const uint32_t limit = std::min<uint32_t>(rd32(buf.data() + 0x14u), 64u);
  for (uint32_t i = 0; i < limit; ++i) {
    const size_t off = 0x18u + static_cast<size_t>(i) * 8u;
    if (off + 8u > buf.size()) break;
    if (rd32(buf.data() + off) == 0x00040006u) {
      const size_t val = static_cast<size_t>(rd32(buf.data() + off + 4u));
      if (val + 16u > buf.size()) return false;
      out_title_id = rd32(buf.data() + val + 12u);
      return true;
    }
  }
  return false;
}

fs::path resolve_host_path_ci(const fs::path& root, std::initializer_list<std::string_view> parts) {
  std::error_code ec;
  fs::path cur = root;
  for (std::string_view part : parts) {
    if (!fs::is_directory(cur, ec)) return {};
    const fs::path direct = cur / part;
    if (fs::exists(direct, ec)) {
      cur = direct;
      continue;
    }
    fs::path matched;
    for (const auto& entry : fs::directory_iterator(cur, ec)) {
      if (iequals_ascii(entry.path().filename().string(), part)) {
        matched = entry.path();
        break;
      }
    }
    if (matched.empty()) return {};
    cur = std::move(matched);
  }
  return cur;
}

}  // namespace shift::vfs
