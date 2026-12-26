// Disc 2 STFS & unpacked Xbox 360 Marketplace package mounter for shift::vfs.
#include "shift/vfs/vfs.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "shift/core/string_utils.h"

namespace shift::vfs {

namespace fs = std::filesystem;

namespace {

using shift::core::iequals_ascii;
using shift::core::lower_ascii;

constexpr uint32_t kStfsContentAvatarAward = 0x00009000u;

bool is_stfs_magic_bytes(const uint8_t bytes[4]) {
  return (bytes[0] == 'C' && bytes[1] == 'O' && bytes[2] == 'N' && bytes[3] == ' ') ||
         (bytes[0] == 'L' && bytes[1] == 'I' && bytes[2] == 'V' && bytes[3] == 'E') ||
         (bytes[0] == 'P' && bytes[1] == 'I' && bytes[2] == 'R' && bytes[3] == 'S');
}

uint64_t fnv1a_bytes(const uint8_t* data, size_t len) {
  uint64_t h = 14695981039346656037ULL;
  for (size_t i = 0; i < len; ++i) {
    h ^= static_cast<uint64_t>(data[i]);
    h *= 1099511628211ULL;
  }
  return h;
}

uint64_t stfs_package_fingerprint(const StfsMount& stfs, uint64_t file_size) {
  uint64_t h = 14695981039346656037ULL;
  auto mix = [&](uint64_t v) {
    h ^= v;
    h *= 1099511628211ULL;
  };
  mix(stfs.title_id());
  mix(stfs.content_type());
  mix(file_size);
  mix(stfs.file_count());
  const auto files = stfs.list_files("");
  for (const auto& f : files) {
    mix(fnv1a_bytes(reinterpret_cast<const uint8_t*>(f.data()), f.size()));
    if (auto sz = stfs.file_size(f)) mix(*sz);
  }
  return h;
}

bool needs_media_prefix(const IMountSource& src) {
  if (!src.list_files("media").empty()) return false;
  return !src.list_files("cars").empty() || !src.list_files("tracks").empty() || !src.list_files("db").empty() ||
         !src.list_files("stringtables").empty() || !src.list_files("audio").empty() || !src.list_files("ui").empty() ||
         !src.list_files("livery").empty() || !src.list_files("wheels").empty() ||
         !src.list_files("gametunablesettings").empty();
}

bool is_mountable_stfs_package(const StfsMount& stfs, uint32_t expected_title_id) {
  if (stfs.content_type() == kStfsContentAvatarAward) return false;
  if (expected_title_id != 0u && stfs.title_id() != expected_title_id) return false;
  return true;
}

bool starts_with_prefix(std::string_view key, std::string_view prefix) {
  if (prefix.empty()) return true;
  if (key.size() < prefix.size()) return false;
  if (key.compare(0, prefix.size(), prefix) != 0) return false;
  return key.size() == prefix.size() || key[prefix.size()] == '/';
}

int32_t parse_pri_suffix(std::string_view name) {
  const std::string low = lower_ascii(name);
  const size_t pos = low.find("_pri_");
  if (pos == std::string::npos) return 0;
  size_t i = pos + 5;
  int32_t val = 0;
  bool any = false;
  while (i < low.size() && low[i] >= '0' && low[i] <= '9') {
    any = true;
    val = val * 10 + (low[i] - '0');
    if (val > 100000) return 100000;
    ++i;
  }
  return any ? val : 0;
}

std::string extract_xml_attr(std::string_view tag_orig, std::string_view tag_low, std::string_view attr_low) {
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

std::unordered_map<std::string, std::string> parse_zipmount_xml(std::string_view xml) {
  std::unordered_map<std::string, std::string> out;
  const std::string low = lower_ascii(xml);
  size_t pos = 0;
  while ((pos = low.find("<zip", pos)) != std::string::npos) {
    if (pos + 4 < low.size() && std::isalnum(static_cast<unsigned char>(low[pos + 4]))) {
      pos += 4;
      continue;
    }
    const size_t end = xml.find('>', pos);
    if (end == std::string::npos) break;
    const std::string_view tag_orig = xml.substr(pos, end - pos);
    const std::string_view tag_low(low.data() + pos, end - pos);
    pos = end + 1;

    const std::string name = lower_ascii(extract_xml_attr(tag_orig, tag_low, "name"));
    std::string mount = extract_xml_attr(tag_orig, tag_low, "mount");
    if (name.empty() || mount.empty()) continue;
    if (mount.size() >= 6 && iequals_ascii(std::string_view(mount).substr(0, 5), "game:") &&
        (mount[5] == '\\' || mount[5] == '/')) {
      mount = mount.substr(6);
    } else if (mount.size() >= 5 && iequals_ascii(std::string_view(mount).substr(0, 5), "game:")) {
      mount = mount.substr(5);
    }
    out[name] = normalize_vpath(mount);
  }
  return out;
}

class SubtreeMount final : public IMountSource {
 public:
  SubtreeMount(std::shared_ptr<const IMountSource> parent, std::string strip_prefix)
      : parent_(std::move(parent)), strip_prefix_(normalize_vpath(strip_prefix)) {
    if (!parent_ || strip_prefix_.empty()) return;
    for (const auto& k : parent_->list_files(strip_prefix_)) {
      if (k.size() > strip_prefix_.size() + 1 && k[strip_prefix_.size()] == '/') {
        sorted_keys_.push_back(k.substr(strip_prefix_.size() + 1));
      }
    }
    std::sort(sorted_keys_.begin(), sorted_keys_.end());
  }

  std::string describe() const override {
    return parent_ ? ("subtree(" + strip_prefix_ + "):" + parent_->describe()) : "subtree:<null>";
  }

  bool exists(std::string_view normalized_rel) const override {
    return parent_ && !normalized_rel.empty() && parent_->exists(join(normalized_rel));
  }

  bool read_file(std::string_view normalized_rel, std::vector<uint8_t>& out,
                 std::string* error = nullptr) const override {
    return parent_ && parent_->read_file(join(normalized_rel), out, error);
  }

  std::optional<uint64_t> file_size(std::string_view normalized_rel) const override {
    return parent_ ? parent_->file_size(join(normalized_rel)) : std::nullopt;
  }

  bool read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length, std::vector<uint8_t>& out,
                       std::string* error = nullptr) const override {
    return parent_ && parent_->read_file_range(join(normalized_rel), offset, length, out, error);
  }

  std::vector<std::string> list_files(std::string_view normalized_prefix) const override {
    std::vector<std::string> out;
    for (const auto& k : sorted_keys_) {
      if (starts_with_prefix(k, normalized_prefix)) out.push_back(k);
    }
    return out;
  }

 private:
  std::string join(std::string_view normalized_rel) const {
    return strip_prefix_.empty() ? std::string(normalized_rel) : (strip_prefix_ + "/" + std::string(normalized_rel));
  }

  std::shared_ptr<const IMountSource> parent_;
  std::string strip_prefix_;
  std::vector<std::string> sorted_keys_;
};

void mount_stfs_package_with_overlays(VirtualFileSystem& vfs, std::shared_ptr<StfsMount> stfs, MountLayer layer,
                                      int32_t base_priority) {
  if (!stfs || stfs->content_type() == kStfsContentAvatarAward) return;
  vfs.mount(stfs, layer, base_priority);
  const auto dlc_files = stfs->list_files("media/dlczips");
  if (dlc_files.empty()) return;

  std::unordered_map<std::string, std::string> zip_mount_map;
  std::vector<uint8_t> xml_bytes;
  if (stfs->exists("media/dlczips/zipmount.xml") && stfs->read_file("media/dlczips/zipmount.xml", xml_bytes, nullptr)) {
    zip_mount_map =
        parse_zipmount_xml(std::string_view(reinterpret_cast<const char*>(xml_bytes.data()), xml_bytes.size()));
  }

  std::set<std::string> media_subtrees;
  std::set<std::string> all_loose_dirs;
  std::set<std::string> mounted_zip_stems;
  constexpr std::string_view kDlcPrefix = "media/dlczips/";
  for (const auto& rel : dlc_files) {
    if (rel.size() <= kDlcPrefix.size() || rel.compare(0, kDlcPrefix.size(), kDlcPrefix) != 0) continue;
    const std::string_view tail = std::string_view(rel).substr(kDlcPrefix.size());
    const size_t slash = tail.find('/');
    if (slash == std::string_view::npos) {
      if (tail.size() > 4 && tail.compare(tail.size() - 4, 4, ".zip") == 0) {
        if (auto nzip = NestedZipMount::open(stfs, rel, nullptr)) {
          const int32_t pri = base_priority + parse_pri_suffix(tail);
          auto mit = zip_mount_map.find(std::string(tail));
          std::string mount_prefix;
          if (mit != zip_mount_map.end()) {
            mount_prefix = mit->second;
          } else if (needs_media_prefix(*nzip)) {
            mount_prefix = "media";
          }
          vfs.mount(std::move(nzip), layer, pri, mount_prefix);
          mounted_zip_stems.emplace(tail.substr(0, tail.size() - 4));
        }
      }
    } else {
      const std::string_view pack_dir = tail.substr(0, slash);
      const std::string_view after_pack = tail.substr(slash + 1);
      all_loose_dirs.emplace(pack_dir);
      if (starts_with_prefix(after_pack, "media")) media_subtrees.emplace(pack_dir);
    }
  }

  for (const auto& pack_dir : all_loose_dirs) {
    const int32_t pri = base_priority + parse_pri_suffix(pack_dir);
    if (media_subtrees.count(pack_dir) > 0u) {
      auto sub = std::make_shared<SubtreeMount>(stfs, std::string(kDlcPrefix) + pack_dir);
      if (!sub->list_files("").empty()) vfs.mount(std::move(sub), layer, pri);
      continue;
    }
    if (mounted_zip_stems.count(pack_dir) > 0u) continue;
    auto mit = zip_mount_map.find(pack_dir);
    if (mit == zip_mount_map.end()) mit = zip_mount_map.find(pack_dir + ".zip");
    if (mit != zip_mount_map.end()) {
      auto sub = std::make_shared<SubtreeMount>(stfs, std::string(kDlcPrefix) + pack_dir);
      if (!sub->list_files("").empty()) vfs.mount(std::move(sub), layer, pri, mit->second);
    }
  }
}

bool has_ci_subdir(const fs::path& dir, std::string_view name, fs::path* out = nullptr) {
  std::error_code ec;
  if (!fs::is_directory(dir, ec)) return false;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    if (e.is_directory(ec) && iequals_ascii(e.path().filename().string(), name)) {
      if (out) *out = e.path();
      return true;
    }
  }
  return false;
}

bool mount_unpacked_dlczips_dir(VirtualFileSystem& vfs, const fs::path& dlczips_dir, MountLayer layer,
                                int32_t base_priority) {
  std::error_code ec;
  if (!fs::is_directory(dlczips_dir, ec)) return false;
  std::unordered_map<std::string, std::string> zip_mount_map;
  std::vector<fs::path> entries;
  for (const auto& e : fs::directory_iterator(dlczips_dir, ec)) entries.push_back(e.path());
  std::sort(entries.begin(), entries.end(),
            [](const fs::path& a, const fs::path& b) { return a.generic_string() < b.generic_string(); });

  for (const auto& p : entries) {
    if (!fs::is_regular_file(p, ec)) continue;
    if (!iequals_ascii(p.filename().string(), "zipmount.xml")) continue;
    std::ifstream in(p, std::ios::binary);
    std::string xml((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!xml.empty()) zip_mount_map = parse_zipmount_xml(xml);
    break;
  }

  bool mounted_any = false;
  std::set<std::string> mounted_zip_stems;
  for (const auto& p : entries) {
    if (!fs::is_regular_file(p, ec)) continue;
    const std::string fname = lower_ascii(p.filename().string());
    if (fname.size() <= 4u || fname.compare(fname.size() - 4u, 4u, ".zip") != 0) continue;
    if (auto zm = ZipArchiveMount::open(p, nullptr)) {
      const int32_t pri = base_priority + parse_pri_suffix(fname);
      auto mit = zip_mount_map.find(fname);
      const std::string mount_prefix = (mit != zip_mount_map.end()) ? mit->second : std::string{};
      vfs.mount(std::move(zm), layer, pri, mount_prefix);
      mounted_zip_stems.insert(fname.substr(0, fname.size() - 4u));
      mounted_any = true;
    }
  }

  for (const auto& p : entries) {
    if (!fs::is_directory(p, ec)) continue;
    const std::string dname = lower_ascii(p.filename().string());
    const int32_t pri = base_priority + parse_pri_suffix(dname);
    if (has_ci_subdir(p, "media")) {
      if (auto dm = DirectoryMount::open(p, nullptr)) {
        vfs.mount(std::move(dm), layer, pri);
        mounted_any = true;
      }
    } else if (mounted_zip_stems.count(dname) == 0u) {
      auto mit = zip_mount_map.find(dname);
      if (mit == zip_mount_map.end()) mit = zip_mount_map.find(dname + ".zip");
      if (mit != zip_mount_map.end()) {
        if (auto dm = DirectoryMount::open(p, nullptr)) {
          vfs.mount(std::move(dm), layer, pri, mit->second);
          mounted_any = true;
        }
      }
    }
  }
  return mounted_any;
}

bool mount_disc2_directory(VirtualFileSystem& vfs, const fs::path& disc2_path, int priority, size_t& packages_mounted,
                           std::string* error, uint32_t expected_title_id) {
  std::error_code ec;
  std::vector<fs::path> all_files;
  std::vector<fs::path> dlczips_dirs;
  if (iequals_ascii(disc2_path.filename().string(), "dlczips")) dlczips_dirs.push_back(disc2_path);
  for (auto it = fs::recursive_directory_iterator(disc2_path, fs::directory_options::skip_permission_denied, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    std::error_code fec;
    if (it->is_directory(fec) && iequals_ascii(it->path().filename().string(), "dlczips")) {
      dlczips_dirs.push_back(it->path());
      it.disable_recursion_pending();
      continue;
    }
    if (it->is_regular_file(fec)) all_files.push_back(it->path());
  }
  std::sort(all_files.begin(), all_files.end(),
            [](const fs::path& a, const fs::path& b) { return a.generic_string() < b.generic_string(); });
  std::sort(dlczips_dirs.begin(), dlczips_dirs.end(),
            [](const fs::path& a, const fs::path& b) { return a.generic_string() < b.generic_string(); });

  bool has_loose_files = false;
  std::set<uint64_t> seen_stfs_fingerprints;
  for (const auto& p : all_files) {
    std::error_code fec;
    const uint64_t fsz = fs::file_size(p, fec);
    uint8_t magic[4]{};
    std::ifstream f(p, std::ios::binary);
    const bool is_stfs =
        !fec && fsz >= 0x03B0u && f && f.read(reinterpret_cast<char*>(magic), 4) && is_stfs_magic_bytes(magic);
    if (!is_stfs) {
      has_loose_files = true;
      continue;
    }
    auto stfs = StfsMount::open(p, nullptr);
    if (!stfs || !is_mountable_stfs_package(*stfs, expected_title_id)) continue;
    const uint64_t fp = stfs_package_fingerprint(*stfs, fsz);
    if (!seen_stfs_fingerprints.insert(fp).second) continue;
    mount_stfs_package_with_overlays(vfs, std::move(stfs), MountLayer::kInstallDisc2, priority);
    ++packages_mounted;
  }

  for (const auto& dz : dlczips_dirs) {
    if (mount_unpacked_dlczips_dir(vfs, dz, MountLayer::kInstallDisc2, priority)) ++packages_mounted;
  }

  // Only mount root DirectoryMount when no STFS or unpacked Marketplace packages were mounted;
  // prevents Disc 2 installer root assets (e.g. CHT Media/UI/Fonts.zip) from shadowing Disc 1.
  if (packages_mounted == 0 && has_loose_files) {
    if (auto dir = DirectoryMount::open(disc2_path, nullptr)) {
      const std::string prefix = iequals_ascii(disc2_path.filename().string(), "media") ? "media" : "";
      vfs.mount(std::move(dir), MountLayer::kInstallDisc2, priority - 1, prefix);
    }
  }
  if (packages_mounted == 0 && !has_loose_files) {
    if (error) *error = "Disc 2 directory contains no STFS packages or loose files: " + disc2_path.string();
    return false;
  }
  return true;
}

bool mount_disc2_xiso_packages(VirtualFileSystem& vfs, const fs::path& disc2_path, int priority,
                               uint32_t expected_title_id, size_t& packages_mounted, std::string* error) {
  auto xiso = XisoMount::open(disc2_path, error);
  if (!xiso) return false;
  bool has_loose_files = false;
  std::set<uint64_t> seen_stfs_fingerprints;
  for (const auto& rel : xiso->list_files("")) {
    const auto sz = xiso->file_size(rel);
    std::vector<uint8_t> head;
    const bool is_stfs = sz && *sz >= 0x03B0u && xiso->read_file_range(rel, 0, 4, head, nullptr) && head.size() == 4 &&
                         is_stfs_magic_bytes(head.data());
    if (!is_stfs) {
      has_loose_files = true;
      continue;
    }
    auto stfs = StfsMount::open_from_source(xiso, rel, nullptr);
    if (!stfs || !is_mountable_stfs_package(*stfs, expected_title_id)) continue;
    const uint64_t fp = stfs_package_fingerprint(*stfs, *sz);
    if (!seen_stfs_fingerprints.insert(fp).second) continue;
    mount_stfs_package_with_overlays(vfs, std::move(stfs), MountLayer::kInstallDisc2, priority);
    ++packages_mounted;
  }
  if (packages_mounted == 0 && has_loose_files) {
    vfs.mount(xiso, MountLayer::kInstallDisc2, priority - 1);
  }
  return packages_mounted > 0 || xiso->file_count() > 0;
}

}  // namespace

bool mount_disc2_stfs_directory_or_iso(VirtualFileSystem& vfs, const fs::path& disc2_path, int priority,
                                       size_t* out_packages_mounted, std::string* error, uint32_t expected_title_id) {
  if (out_packages_mounted) *out_packages_mounted = 0;
  std::error_code ec;
  if (disc2_path.empty() || !fs::exists(disc2_path, ec)) {
    if (error) *error = "Disc 2 path does not exist: " + disc2_path.string();
    return false;
  }

  size_t packages_mounted = 0;
  if (fs::is_directory(disc2_path, ec)) {
    const bool ok = mount_disc2_directory(vfs, disc2_path, priority, packages_mounted, error, expected_title_id);
    if (out_packages_mounted) *out_packages_mounted = packages_mounted;
    return ok;
  }

  if (fs::is_regular_file(disc2_path, ec)) {
    uint8_t magic[4]{};
    {
      std::ifstream f(disc2_path, std::ios::binary);
      if (f && f.read(reinterpret_cast<char*>(magic), 4) && is_stfs_magic_bytes(magic)) {
        auto stfs = StfsMount::open(disc2_path, error);
        if (!stfs) return false;
        if (!is_mountable_stfs_package(*stfs, expected_title_id)) return true;
        mount_stfs_package_with_overlays(vfs, std::move(stfs), MountLayer::kInstallDisc2, priority);
        if (out_packages_mounted) *out_packages_mounted = 1;
        return true;
      }
    }

    const bool ok = mount_disc2_xiso_packages(vfs, disc2_path, priority, expected_title_id, packages_mounted, error);
    if (out_packages_mounted) *out_packages_mounted = packages_mounted;
    return ok;
  }

  if (error) *error = "unsupported Disc 2 path: " + disc2_path.string();
  return false;
}

}  // namespace shift::vfs
