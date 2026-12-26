#include "shift/vfs/title_update_mount.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "shift/core/string_utils.h"

namespace shift::vfs {
namespace fs = std::filesystem;

namespace {

using shift::core::iends_with_ascii;
using shift::core::iequals_ascii;
using shift::core::lower_ascii;

constexpr uint32_t kStfsContentAvatarAward = 0x00009000u;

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
         !src.list_files("stringtables").empty() || !src.list_files("audio").empty() || !src.list_files("ui").empty() ||
         !src.list_files("cars").empty() || !src.list_files("livery").empty() || !src.list_files("wheels").empty();
}

std::string strip_game_drive_prefix(std::string mount) {
  if (mount.size() >= 6 && iequals_ascii(std::string_view(mount).substr(0, 5), "game:") &&
      (mount[5] == '\\' || mount[5] == '/')) {
    return mount.substr(6);
  }
  if (mount.size() >= 5 && iequals_ascii(std::string_view(mount).substr(0, 5), "game:")) {
    return mount.substr(5);
  }
  return mount;
}

std::string read_xml_attr_ci(std::string_view tag_orig, std::string_view tag_low, std::string_view attr_low) {
  size_t a = 0;
  while ((a = tag_low.find(attr_low, a)) != std::string::npos) {
    if (a > 0 && std::isalnum(static_cast<unsigned char>(tag_low[a - 1]))) {
      a += attr_low.size();
      continue;
    }
    size_t q = a + attr_low.size();
    while (q < tag_orig.size() && std::isspace(static_cast<unsigned char>(tag_orig[q]))) ++q;
    if (q >= tag_orig.size() || tag_orig[q] != '=') {
      a += attr_low.size();
      continue;
    }
    ++q;
    while (q < tag_orig.size() && std::isspace(static_cast<unsigned char>(tag_orig[q]))) ++q;
    if (q >= tag_orig.size() || (tag_orig[q] != '"' && tag_orig[q] != '\'')) {
      a += attr_low.size();
      continue;
    }
    const char quote = tag_orig[q++];
    const size_t qend = tag_orig.find(quote, q);
    if (qend == std::string::npos) return {};
    return std::string(tag_orig.substr(q, qend - q));
  }
  return {};
}

// Parses `<looseZip Name="..." Mount="game:\..."/>` from FM4 `tu_mount.xml`.
std::unordered_map<std::string, std::string> parse_tu_loose_zip_map(std::string_view xml) {
  std::unordered_map<std::string, std::string> out;
  const std::string low = lower_ascii(xml);
  size_t pos = 0;
  while ((pos = low.find("<loosezip", pos)) != std::string::npos) {
    if (pos + 9 < low.size() && std::isalnum(static_cast<unsigned char>(low[pos + 9]))) {
      pos += 9;
      continue;
    }
    const size_t end = xml.find('>', pos);
    if (end == std::string::npos) break;
    const std::string_view tag_orig = xml.substr(pos, end - pos);
    const std::string_view tag_low(low.data() + pos, end - pos);
    pos = end + 1;
    const std::string name = normalize_vpath(read_xml_attr_ci(tag_orig, tag_low, "name"));
    const std::string mount = normalize_vpath(strip_game_drive_prefix(read_xml_attr_ci(tag_orig, tag_low, "mount")));
    if (!name.empty() && !mount.empty()) out[name] = mount;
  }
  return out;
}

void mount_stfs_media_zip_and_loose(VirtualFileSystem& vfs, const std::shared_ptr<StfsMount>& stfs,
                                    std::string_view zip_rel, int32_t sub_priority, TitleUpdateMountStats& stats) {
  if (!stfs || !stfs->exists(zip_rel)) return;
  auto mzip = NestedZipMount::open(stfs, std::string(zip_rel), nullptr);
  if (!mzip) return;

  std::vector<uint8_t> tu_xml;
  if (mzip->exists("tu_mount.xml") && mzip->read_file("tu_mount.xml", tu_xml, nullptr)) {
    const auto loose_map =
        parse_tu_loose_zip_map(std::string_view(reinterpret_cast<const char*>(tu_xml.data()), tu_xml.size()));
    for (const auto& [src_rel, mount_target] : loose_map) {
      std::string resolved;
      if (stfs->exists(src_rel)) {
        resolved = src_rel;
      } else if (stfs->exists("disc001/" + src_rel)) {
        resolved = "disc001/" + src_rel;
      }
      if (resolved.empty()) continue;
      if (auto lzip = NestedZipMount::open(stfs, resolved, nullptr)) {
        const size_t members = lzip->member_count();
        vfs.mount(std::move(lzip), MountLayer::kTitleUpdate, sub_priority + 2, mount_target);
        stats.file_count += members;
      }
    }
  }

  const std::string prefix = needs_media_prefix(*mzip) ? "media" : "";
  const size_t members = mzip->member_count();
  vfs.mount(std::move(mzip), MountLayer::kTitleUpdate, sub_priority + 1, prefix);
  stats.media_zip_members += members;
  stats.file_count += members;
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
  if (!stfs || stfs->content_type() == kStfsContentAvatarAward) return;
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

  mount_stfs_media_zip_and_loose(vfs, stfs, "disc001/media.zip", sub_priority, stats);
  mount_stfs_media_zip_and_loose(vfs, stfs, "media.zip", sub_priority, stats);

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
                       TitleUpdateMountStats& stats, std::string* error, std::string_view explicit_mount_prefix = {}) {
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
  const std::string prefix = !explicit_mount_prefix.empty() ? normalize_vpath(explicit_mount_prefix)
                                                            : (needs_media_prefix(*zip) ? "media" : "");
  const size_t count = zip->member_count();
  const std::string desc = zip->describe();
  vfs.mount(std::move(zip), MountLayer::kTitleUpdate, sub_priority, prefix);
  stats.mounted = true;
  stats.file_count += count;
  if (stats.source_label.empty()) stats.source_label = desc;
  return true;
}

std::unordered_map<std::string, std::string> collect_dir_tu_loose_zip_map(const std::vector<fs::path>& all_files) {
  std::unordered_map<std::string, std::string> loose_map;
  for (const auto& p : all_files) {
    if (!iequals_ascii(p.filename().string(), "media.zip")) continue;
    auto zip = ZipArchiveMount::open(p, nullptr);
    if (!zip || !zip->exists("tu_mount.xml")) continue;
    std::vector<uint8_t> tu_xml;
    if (!zip->read_file("tu_mount.xml", tu_xml, nullptr)) continue;
    auto parsed = parse_tu_loose_zip_map(std::string_view(reinterpret_cast<const char*>(tu_xml.data()), tu_xml.size()));
    for (auto& [k, v] : parsed) loose_map.emplace(std::move(k), std::move(v));
  }
  return loose_map;
}

std::string lookup_tu_loose_zip_mount(const std::unordered_map<std::string, std::string>& loose_map,
                                      const fs::path& tu_root, const fs::path& zip_path) {
  if (loose_map.empty()) return {};
  std::error_code ec;
  const fs::path rel = fs::relative(zip_path, tu_root, ec);
  if (ec) return {};
  const std::string norm = normalize_vpath(rel.generic_string());
  if (auto it = loose_map.find(norm); it != loose_map.end()) return it->second;
  constexpr std::string_view kDisc001 = "disc001/";
  if (norm.size() > kDisc001.size() && norm.compare(0, kDisc001.size(), kDisc001) == 0) {
    if (auto it = loose_map.find(norm.substr(kDisc001.size())); it != loose_map.end()) return it->second;
  }
  for (const auto& [src_rel, mount_target] : loose_map) {
    if (norm.size() > src_rel.size() && norm[norm.size() - src_rel.size() - 1u] == '/' &&
        norm.compare(norm.size() - src_rel.size(), src_rel.size(), src_rel) == 0) {
      return mount_target;
    }
  }
  return {};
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

  const auto loose_zip_map = collect_dir_tu_loose_zip_map(all_files);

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
      const std::string mount_target = lookup_tu_loose_zip_mount(loose_zip_map, tu_path, p);
      const int32_t zip_pri = mount_target.empty() ? sub_priority : (sub_priority + 2);
      if (mount_tu_zip_file(vfs, p, zip_pri, stats, nullptr, mount_target)) handled = true;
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
