#include "shift/vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <fstream>
#include <mutex>
#include <set>
#include <unordered_set>

#include "fh1data/archive.h"
#include "fh1data/inflate.h"
#include "fh1data/xmem.h"
#include "shift/vfs/range_read_probe.h"

namespace shift::vfs {
namespace fs = std::filesystem;

namespace {

uint16_t rd_u16_le(const uint8_t* p) { return uint16_t(p[0]) | (uint16_t(p[1]) << 8); }
uint32_t rd_u32_le(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
uint64_t rd_u64_le(const uint8_t* p) { return uint64_t(rd_u32_le(p)) | (uint64_t(rd_u32_le(p + 4)) << 32); }
uint32_t rd_u24_le(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16); }
uint16_t rd_u16_be(const uint8_t* p) { return static_cast<uint16_t>((uint16_t(p[0]) << 8) | uint16_t(p[1])); }
uint32_t rd_u24_be(const uint8_t* p) { return (uint32_t(p[0]) << 16) | (uint32_t(p[1]) << 8) | uint32_t(p[2]); }
uint32_t rd_u32_be(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

bool eq_ci(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

std::string lower_ascii(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (unsigned char c : s) out.push_back(static_cast<char>(std::tolower(c)));
  return out;
}

bool is_stfs_magic_bytes(const uint8_t bytes[4]) {
  return std::memcmp(bytes, "CON ", 4) == 0 || std::memcmp(bytes, "LIVE", 4) == 0 ||
         std::memcmp(bytes, "PIRS", 4) == 0;
}

std::string decode_utf16be(const uint8_t* bytes, size_t max_bytes) {
  std::string out;
  for (size_t i = 0; i + 1 < max_bytes; i += 2) {
    const uint16_t cp = rd_u16_be(bytes + i);
    if (cp == 0) break;
    if (cp < 0x80u) {
      out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800u) {
      out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
      out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
      out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
      out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
      out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
  }
  return out;
}

constexpr uint32_t kStfsBlockSize = 0x1000u;
constexpr uint32_t kStfsBlocksPerHashTable = 170u;
constexpr uint32_t kStfsBlocksPerL1 = kStfsBlocksPerHashTable * kStfsBlocksPerHashTable;  // 28900
constexpr uint32_t kStfsHashEntrySize = 24u;
constexpr size_t kStfsFileEntrySize = 64u;
constexpr uint32_t kStfsEndBlock = 0xFFFFFFu;

uint32_t stfs_data_block_to_backing(bool read_only, uint32_t block) {
  const uint32_t shift = read_only ? 0u : 1u;
  uint32_t backing = block + (((block + kStfsBlocksPerHashTable) / kStfsBlocksPerHashTable) << shift);
  if (block < kStfsBlocksPerHashTable) return backing;
  backing += ((block / kStfsBlocksPerL1) + 1u) << shift;
  if (block < kStfsBlocksPerL1) return backing;
  backing += 1u << shift;
  return backing;
}

uint32_t stfs_l0_table_backing(bool read_only, uint32_t data_block) {
  const uint32_t shift = read_only ? 0u : 1u;
  const uint32_t group_start = (data_block / kStfsBlocksPerHashTable) * kStfsBlocksPerHashTable;
  return stfs_data_block_to_backing(read_only, group_start) - (1u << shift);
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

    auto extract_attr = [&](std::string_view attr_low) -> std::string {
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
    };

    const std::string name = lower_ascii(extract_attr("name"));
    std::string mount = extract_attr("mount");
    if (name.empty() || mount.empty()) continue;
    if (mount.size() >= 6 && eq_ci(std::string_view(mount).substr(0, 5), "game:") &&
        (mount[5] == '\\' || mount[5] == '/')) {
      mount = mount.substr(6);
    } else if (mount.size() >= 5 && eq_ci(std::string_view(mount).substr(0, 5), "game:")) {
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
    if (!parent_) return false;
    return parent_->read_file(join(normalized_rel), out, error);
  }

  std::vector<std::string> list_files(std::string_view normalized_prefix) const override {
    std::vector<std::string> out;
    for (const auto& k : sorted_keys_) {
      if (starts_with_prefix(k, normalized_prefix)) out.push_back(k);
    }
    return out;
  }

  std::optional<uint64_t> file_size(std::string_view normalized_rel) const override {
    if (!parent_ || normalized_rel.empty()) return std::nullopt;
    return parent_->file_size(join(normalized_rel));
  }

  bool read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length, std::vector<uint8_t>& out,
                       std::string* error = nullptr) const override {
    if (!parent_) return false;
    return parent_->read_file_range(join(normalized_rel), offset, length, out, error);
  }

 private:
  std::string join(std::string_view rel) const {
    if (strip_prefix_.empty()) return std::string(rel);
    return strip_prefix_ + "/" + std::string(rel);
  }

  std::shared_ptr<const IMountSource> parent_;
  std::string strip_prefix_;
  std::vector<std::string> sorted_keys_;
};

}  // namespace

std::string normalize_vpath(std::string_view raw) {
  std::vector<std::string> parts;
  size_t pos = 0;
  while (pos < raw.size()) {
    size_t next = raw.find_first_of("/\\", pos);
    std::string_view seg = (next == std::string_view::npos) ? raw.substr(pos) : raw.substr(pos, next - pos);
    pos = (next == std::string_view::npos) ? raw.size() : next + 1;
    if (seg.empty() || seg == ".") continue;
    if (seg == "..") {
      if (!parts.empty()) parts.pop_back();
      continue;
    }
    std::string lower;
    lower.reserve(seg.size());
    for (unsigned char c : seg) lower.push_back(static_cast<char>(std::tolower(c)));
    parts.push_back(std::move(lower));
  }
  std::string out;
  for (size_t i = 0; i < parts.size(); ++i) {
    if (i) out.push_back('/');
    out += parts[i];
  }
  return out;
}

const char* to_string(MountLayer layer) {
  switch (layer) {
    case MountLayer::kBaseDisc: return "base_disc";
    case MountLayer::kInstallDisc2: return "install_disc2";
    case MountLayer::kTitleUpdate: return "title_update";
    case MountLayer::kDlc: return "dlc";
    case MountLayer::kUserMod: return "user_mod";
  }
  return "unknown";
}

// ---- DirectoryMount ----

std::shared_ptr<DirectoryMount> DirectoryMount::open(const fs::path& root, std::string* error) {
  std::error_code ec;
  if (root.empty() || !fs::is_directory(root, ec)) {
    if (error) *error = "directory does not exist: " + root.string();
    return nullptr;
  }
  auto m = std::make_shared<DirectoryMount>();
  m->root_ = root;
  for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    std::error_code fec;
    if (!it->is_regular_file(fec)) continue;
    const fs::path rel = fs::relative(it->path(), root, fec);
    if (fec) continue;
    std::string key = normalize_vpath(rel.generic_string());
    if (key.empty()) continue;
    m->files_[key] = it->path();
  }
  m->sorted_keys_.reserve(m->files_.size());
  for (const auto& [k, _] : m->files_) m->sorted_keys_.push_back(k);
  std::sort(m->sorted_keys_.begin(), m->sorted_keys_.end());
  return m;
}

std::string DirectoryMount::describe() const { return "dir:" + root_.string(); }

bool DirectoryMount::exists(std::string_view normalized_rel) const {
  return files_.find(std::string(normalized_rel)) != files_.end();
}

bool DirectoryMount::read_file(std::string_view normalized_rel, std::vector<uint8_t>& out, std::string* error) const {
  auto it = files_.find(std::string(normalized_rel));
  if (it == files_.end()) {
    if (error) *error = "not found in directory mount: " + std::string(normalized_rel);
    return false;
  }
  std::ifstream f(it->second, std::ios::binary | std::ios::ate);
  if (!f) {
    if (error) *error = "cannot open file: " + it->second.string();
    return false;
  }
  const std::streamoff sz = f.tellg();
  if (sz < 0) {
    if (error) *error = "cannot stat file: " + it->second.string();
    return false;
  }
  out.resize(static_cast<size_t>(sz));
  if (sz == 0) return true;
  f.seekg(0, std::ios::beg);
  if (!f.read(reinterpret_cast<char*>(out.data()), sz)) {
    if (error) *error = "read failed: " + it->second.string();
    return false;
  }
  return true;
}

std::vector<std::string> DirectoryMount::list_files(std::string_view normalized_prefix) const {
  std::vector<std::string> out;
  for (const auto& k : sorted_keys_) {
    if (starts_with_prefix(k, normalized_prefix)) out.push_back(k);
  }
  return out;
}

std::optional<fs::path> DirectoryMount::host_path(std::string_view normalized_rel) const {
  auto it = files_.find(std::string(normalized_rel));
  if (it == files_.end()) return std::nullopt;
  return it->second;
}

std::optional<uint64_t> DirectoryMount::file_size(std::string_view normalized_rel) const {
  auto it = files_.find(std::string(normalized_rel));
  if (it == files_.end()) return std::nullopt;
  std::error_code ec;
  const uint64_t sz = fs::file_size(it->second, ec);
  if (ec) return std::nullopt;
  return sz;
}

bool DirectoryMount::read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length,
                                     std::vector<uint8_t>& out, std::string* error) const {
  auto it = files_.find(std::string(normalized_rel));
  if (it == files_.end()) {
    if (error) *error = "not found in directory mount: " + std::string(normalized_rel);
    return false;
  }
  std::ifstream f(it->second, std::ios::binary | std::ios::ate);
  if (!f) {
    if (error) *error = "cannot open file: " + it->second.string();
    return false;
  }
  const auto sz = static_cast<uint64_t>(f.tellg());
  if (offset > sz || offset + length > sz) {
    if (error) *error = "range out of bounds";
    return false;
  }
  out.resize(length);
  if (length == 0) return true;
  f.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
  return static_cast<bool>(f.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(length)));
}

// ---- ZipArchiveMount ----

struct ZipArchiveMount::Impl {
  std::shared_ptr<fh1::Archive> archive;
};

std::shared_ptr<ZipArchiveMount> ZipArchiveMount::open(const fs::path& zip_path, std::string* error) {
  auto arc = fh1::Archive::open_shared(zip_path, error);
  if (!arc) return nullptr;
  auto m = std::make_shared<ZipArchiveMount>();
  m->impl_ = std::make_shared<Impl>();
  m->impl_->archive = std::move(arc);
  std::set<std::string> uniq;
  for (const auto& mem : m->impl_->archive->members()) {
    std::string k = normalize_vpath(mem.name);
    if (!k.empty()) uniq.insert(std::move(k));
  }
  m->sorted_keys_.assign(uniq.begin(), uniq.end());
  return m;
}

std::string ZipArchiveMount::describe() const {
  return impl_ && impl_->archive ? "zip:" + impl_->archive->path().string() : "zip:<null>";
}

bool ZipArchiveMount::exists(std::string_view normalized_rel) const {
  return impl_ && impl_->archive && impl_->archive->find(normalized_rel) != nullptr;
}

bool ZipArchiveMount::read_file(std::string_view normalized_rel, std::vector<uint8_t>& out, std::string* error) const {
  if (!impl_ || !impl_->archive) return false;
  auto res = impl_->archive->read(normalized_rel);
  if (!res.ok()) {
    if (error) *error = res.error;
    return false;
  }
  out = std::move(res.data);
  return true;
}

std::vector<std::string> ZipArchiveMount::list_files(std::string_view normalized_prefix) const {
  std::vector<std::string> out;
  for (const auto& k : sorted_keys_) {
    if (starts_with_prefix(k, normalized_prefix)) out.push_back(k);
  }
  return out;
}

// ---- XisoMount (GDFX / XISO direct streaming) ----

struct XisoMount::Impl {
  struct FileSpan {
    uint64_t offset = 0;
    uint64_t size = 0;
  };

  fs::path iso_path;
  mutable std::mutex io_mutex;
  mutable std::ifstream stream;
  uint64_t file_size = 0;
  uint64_t partition_offset = 0;
  std::string format_label;
  std::unordered_map<std::string, FileSpan> files;

  bool read_at(uint64_t offset, void* dst, size_t len) const {
    if (offset > file_size || len > file_size - offset) return false;
    std::lock_guard<std::mutex> lock(io_mutex);
    stream.clear();
    stream.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    return bool(stream.read(static_cast<char*>(dst), static_cast<std::streamsize>(len)));
  }

  void walk_dir(uint32_t sector, uint32_t size, const std::string& prefix, int depth) {
    if (sector == 0 || size == 0 || depth > 32 || size > 64u * 1024u * 1024u) return;
    std::vector<uint8_t> buf(size);
    if (!read_at(partition_offset + uint64_t(sector) * 2048ull, buf.data(), size)) return;

    std::vector<size_t> stack = {0};
    std::vector<uint8_t> visited(size / 4 + 1, 0);
    while (!stack.empty()) {
      const size_t off = stack.back();
      stack.pop_back();
      if (off + 14 > buf.size()) continue;
      if (visited[off / 4]) continue;
      visited[off / 4] = 1;

      const uint16_t left = rd_u16_le(buf.data() + off);
      const uint16_t right = rd_u16_le(buf.data() + off + 2);
      const uint32_t f_sec = rd_u32_le(buf.data() + off + 4);
      const uint32_t f_size = rd_u32_le(buf.data() + off + 8);
      const uint8_t attr = buf[off + 12];
      const uint8_t name_len = buf[off + 13];
      if (left != 0 && left != 0xFFFFu) stack.push_back(size_t(left) * 4);
      if (right != 0 && right != 0xFFFFu) stack.push_back(size_t(right) * 4);
      if (off + 14 + name_len > buf.size()) continue;

      std::string name(reinterpret_cast<const char*>(buf.data() + off + 14), name_len);
      std::string rel = prefix.empty() ? name : (prefix + "/" + name);
      if (attr & 0x10u) {
        walk_dir(f_sec, f_size, rel, depth + 1);
      } else {
        const std::string key = normalize_vpath(rel);
        if (!key.empty()) {
          files[key] = FileSpan{partition_offset + uint64_t(f_sec) * 2048ull, uint64_t(f_size)};
        }
      }
    }
  }
};

std::shared_ptr<XisoMount> XisoMount::open(const fs::path& iso_path, std::string* error) {
  auto impl = std::make_shared<Impl>();
  impl->iso_path = iso_path;
  impl->stream.open(iso_path, std::ios::binary | std::ios::ate);
  if (!impl->stream) {
    if (error) *error = "cannot open XISO: " + iso_path.string();
    return nullptr;
  }
  const std::streamoff sz = impl->stream.tellg();
  if (sz <= 0) {
    if (error) *error = "empty XISO: " + iso_path.string();
    return nullptr;
  }
  impl->file_size = static_cast<uint64_t>(sz);

  struct Candidate {
    uint64_t offset;
    const char* label;
  };
  constexpr Candidate kCandidates[] = {
      {0x0ull, "XISO"},
      {0x02080000ull, "XGD3"},
      {0x0FD90000ull, "XGD2"},
      {0x18300000ull, "XGD1"},
  };
  constexpr char kMagic[] = "MICROSOFT*XBOX*MEDIA";

  bool found = false;
  uint32_t root_sector = 0;
  uint32_t root_size = 0;
  for (const auto& c : kCandidates) {
    uint8_t hdr[64]{};
    if (!impl->read_at(c.offset + 32ull * 2048ull, hdr, sizeof(hdr))) continue;
    if (std::memcmp(hdr, kMagic, 20) == 0) {
      impl->partition_offset = c.offset;
      impl->format_label = c.label;
      root_sector = rd_u32_le(hdr + 20);
      root_size = rd_u32_le(hdr + 24);
      found = true;
      break;
    }
  }
  if (!found) {
    if (error) *error = "no GDFX/XISO volume descriptor found in " + iso_path.string();
    return nullptr;
  }

  impl->walk_dir(root_sector, root_size, {}, 0);

  auto m = std::make_shared<XisoMount>();
  m->impl_ = impl;
  m->sorted_keys_.reserve(impl->files.size());
  for (const auto& [k, _] : impl->files) m->sorted_keys_.push_back(k);
  std::sort(m->sorted_keys_.begin(), m->sorted_keys_.end());
  return m;
}

std::string XisoMount::describe() const {
  return impl_ ? ("xiso(" + impl_->format_label + "):" + impl_->iso_path.string()) : "xiso:<null>";
}

uint64_t XisoMount::partition_offset() const { return impl_ ? impl_->partition_offset : 0; }
std::string XisoMount::format_label() const { return impl_ ? impl_->format_label : ""; }

bool XisoMount::exists(std::string_view normalized_rel) const {
  return impl_ && impl_->files.find(std::string(normalized_rel)) != impl_->files.end();
}

bool XisoMount::read_file(std::string_view normalized_rel, std::vector<uint8_t>& out, std::string* error) const {
  if (!impl_) return false;
  auto it = impl_->files.find(std::string(normalized_rel));
  if (it == impl_->files.end()) {
    if (error) *error = "not found in XISO: " + std::string(normalized_rel);
    return false;
  }
  out.resize(static_cast<size_t>(it->second.size));
  if (it->second.size == 0) return true;
  if (!impl_->read_at(it->second.offset, out.data(), out.size())) {
    if (error) *error = "XISO read failed: " + std::string(normalized_rel);
    return false;
  }
  return true;
}

std::vector<std::string> XisoMount::list_files(std::string_view normalized_prefix) const {
  std::vector<std::string> out;
  for (const auto& k : sorted_keys_) {
    if (starts_with_prefix(k, normalized_prefix)) out.push_back(k);
  }
  return out;
}

std::optional<uint64_t> XisoMount::file_size(std::string_view normalized_rel) const {
  if (!impl_) return std::nullopt;
  auto it = impl_->files.find(std::string(normalized_rel));
  if (it == impl_->files.end()) return std::nullopt;
  return it->second.size;
}

bool XisoMount::read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length,
                                std::vector<uint8_t>& out, std::string* error) const {
  if (!impl_) return false;
  auto it = impl_->files.find(std::string(normalized_rel));
  if (it == impl_->files.end()) {
    if (error) *error = "not found in XISO: " + std::string(normalized_rel);
    return false;
  }
  if (offset > it->second.size || offset + length > it->second.size) {
    if (error) *error = "XISO range out of bounds";
    return false;
  }
  out.resize(length);
  if (length == 0) return true;
  if (!impl_->read_at(it->second.offset + offset, out.data(), length)) {
    if (error) *error = "XISO range read failed";
    return false;
  }
  return true;
}

// ---- MemoryMount ----

MemoryMount::MemoryMount(std::string label) : label_(std::move(label)) {}

void MemoryMount::add_file(std::string_view vpath, std::vector<uint8_t> bytes) {
  const std::string key = normalize_vpath(vpath);
  if (key.empty()) return;
  std::unique_lock<std::shared_mutex> lock(mutex_);
  files_[key] = std::move(bytes);
}

void MemoryMount::add_text(std::string_view vpath, std::string_view text) {
  std::vector<uint8_t> bytes(text.size());
  if (!text.empty()) std::memcpy(bytes.data(), text.data(), text.size());
  add_file(vpath, std::move(bytes));
}

bool MemoryMount::exists(std::string_view normalized_rel) const {
  std::shared_lock<std::shared_mutex> lock(mutex_);
  return files_.find(std::string(normalized_rel)) != files_.end();
}

bool MemoryMount::read_file(std::string_view normalized_rel, std::vector<uint8_t>& out, std::string* error) const {
  std::shared_lock<std::shared_mutex> lock(mutex_);
  auto it = files_.find(std::string(normalized_rel));
  if (it == files_.end()) {
    if (error) *error = "not found in memory mount: " + std::string(normalized_rel);
    return false;
  }
  out = it->second;
  return true;
}

std::vector<std::string> MemoryMount::list_files(std::string_view normalized_prefix) const {
  std::shared_lock<std::shared_mutex> lock(mutex_);
  std::vector<std::string> out;
  for (const auto& [k, _] : files_) {
    if (starts_with_prefix(k, normalized_prefix)) out.push_back(k);
  }
  std::sort(out.begin(), out.end());
  return out;
}

std::optional<uint64_t> MemoryMount::file_size(std::string_view normalized_rel) const {
  std::shared_lock<std::shared_mutex> lock(mutex_);
  auto it = files_.find(std::string(normalized_rel));
  if (it == files_.end()) return std::nullopt;
  return static_cast<uint64_t>(it->second.size());
}

bool MemoryMount::read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length,
                                  std::vector<uint8_t>& out, std::string* error) const {
  std::shared_lock<std::shared_mutex> lock(mutex_);
  auto it = files_.find(std::string(normalized_rel));
  if (it == files_.end()) {
    if (error) *error = "not found in memory mount: " + std::string(normalized_rel);
    return false;
  }
  if (offset > it->second.size() || offset + length > it->second.size()) {
    if (error) *error = "memory mount range out of bounds";
    return false;
  }
  out.assign(it->second.begin() + static_cast<std::ptrdiff_t>(offset),
             it->second.begin() + static_cast<std::ptrdiff_t>(offset + length));
  return true;
}

// ---- In-memory ZIP/LZX member reader ----

bool read_zip_member_from_bytes(std::span<const uint8_t> zip_bytes, std::string_view member_name,
                                std::vector<uint8_t>& out, std::string* error) {
  if (zip_bytes.size() < 22) {
    if (error) *error = "zip buffer too small";
    return false;
  }
  // Find End of Central Directory (PK\x05\x06) searching backwards up to 65 KiB.
  const size_t min_pos = zip_bytes.size() > 65557 ? zip_bytes.size() - 65557 : 0;
  size_t eocd = std::string::npos;
  for (size_t i = zip_bytes.size() - 22; ; --i) {
    if (zip_bytes[i] == 0x50 && zip_bytes[i + 1] == 0x4B && zip_bytes[i + 2] == 0x05 && zip_bytes[i + 3] == 0x06) {
      eocd = i;
      break;
    }
    if (i == min_pos) break;
  }
  if (eocd == std::string::npos) {
    if (error) *error = "zip EOCD not found";
    return false;
  }
  const uint64_t cd_size = rd_u32_le(zip_bytes.data() + eocd + 12);
  const uint64_t cd_off = rd_u32_le(zip_bytes.data() + eocd + 16);
  if (cd_off + cd_size > zip_bytes.size()) {
    if (error) *error = "zip central directory out of bounds";
    return false;
  }

  const std::string target = normalize_vpath(member_name);
  size_t pos = static_cast<size_t>(cd_off);
  const size_t cd_end = static_cast<size_t>(cd_off + cd_size);
  while (pos + 46 <= cd_end) {
    if (zip_bytes[pos] != 0x50 || zip_bytes[pos + 1] != 0x4B || zip_bytes[pos + 2] != 0x01 ||
        zip_bytes[pos + 3] != 0x02) {
      break;
    }
    const uint16_t method = rd_u16_le(zip_bytes.data() + pos + 10);
    const uint32_t expected_crc = rd_u32_le(zip_bytes.data() + pos + 16);
    const uint64_t comp_sz = rd_u32_le(zip_bytes.data() + pos + 20);
    const uint64_t uncomp_sz = rd_u32_le(zip_bytes.data() + pos + 24);
    const uint16_t name_len = rd_u16_le(zip_bytes.data() + pos + 28);
    const uint16_t extra_len = rd_u16_le(zip_bytes.data() + pos + 30);
    const uint16_t comment_len = rd_u16_le(zip_bytes.data() + pos + 32);
    const uint64_t local_off = rd_u32_le(zip_bytes.data() + pos + 42);
    if (pos + 46 + name_len + extra_len + comment_len > cd_end) break;

    std::string_view name_sv(reinterpret_cast<const char*>(zip_bytes.data() + pos + 46), name_len);
    std::optional<uint64_t> payload_off_1123;
    size_t ex = pos + 46 + name_len;
    const size_t ex_end = ex + extra_len;
    while (ex + 4 <= ex_end) {
      const uint16_t tag = rd_u16_le(zip_bytes.data() + ex);
      const uint16_t len = rd_u16_le(zip_bytes.data() + ex + 2);
      if (ex + 4 + len > ex_end) break;
      if (tag == 0x1123u && len >= 8) {
        payload_off_1123 = rd_u64_le(zip_bytes.data() + ex + 4);
      } else if (tag == 0x1123u && len == 4) {
        payload_off_1123 = rd_u32_le(zip_bytes.data() + ex + 4);
      }
      ex += 4 + len;
    }

    pos += 46 + name_len + extra_len + comment_len;
    if (normalize_vpath(name_sv) != target) continue;

    uint64_t payload_off = 0;
    if (payload_off_1123) {
      payload_off = *payload_off_1123;
    } else {
      if (local_off + 30 > zip_bytes.size() || zip_bytes[local_off] != 0x50 || zip_bytes[local_off + 1] != 0x4B ||
          zip_bytes[local_off + 2] != 0x03 || zip_bytes[local_off + 3] != 0x04) {
        if (error) *error = "invalid zip local header";
        return false;
      }
      const uint16_t l_name = rd_u16_le(zip_bytes.data() + local_off + 26);
      const uint16_t l_extra = rd_u16_le(zip_bytes.data() + local_off + 28);
      payload_off = local_off + 30 + l_name + l_extra;
    }
    if (payload_off + comp_sz > zip_bytes.size()) {
      if (error) *error = "zip payload out of bounds";
      return false;
    }

    const std::span<const uint8_t> comp(zip_bytes.data() + payload_off, static_cast<size_t>(comp_sz));
    if (method == 0) {
      out.assign(comp.begin(), comp.end());
    } else if (method == 8) {
      auto dec = fh1::inflate_raw(comp, static_cast<size_t>(uncomp_sz));
      if (!dec) {
        if (error) *error = "zip deflate failed";
        return false;
      }
      out = std::move(*dec);
    } else if (method == 21) {
      auto dec = fh1::xmem_decompress(comp, static_cast<size_t>(uncomp_sz), expected_crc);
      if (!dec) {
        if (error) *error = "zip xmem lzx decompress failed";
        return false;
      }
      out = std::move(*dec);
    } else {
      if (error) *error = "unsupported zip compression method " + std::to_string(method);
      return false;
    }
    if (fh1::crc32(out) != expected_crc) {
      if (error) *error = "zip member CRC mismatch";
      return false;
    }
    return true;
  }

  if (error) *error = "zip member not found: " + target;
  return false;
}

bool list_zip_members_from_bytes(std::span<const uint8_t> zip_bytes, std::vector<ZipMemberInfo>& out,
                                 std::string* error) {
  out.clear();
  if (zip_bytes.size() < 22) {
    if (error) *error = "zip buffer too small";
    return false;
  }
  size_t eocd = std::string::npos;
  const size_t min_pos = zip_bytes.size() > 65557 ? zip_bytes.size() - 65557 : 0;
  for (size_t i = zip_bytes.size() - 22;; --i) {
    if (zip_bytes[i] == 0x50 && zip_bytes[i + 1] == 0x4B && zip_bytes[i + 2] == 0x05 && zip_bytes[i + 3] == 0x06) {
      eocd = i;
      break;
    }
    if (i == min_pos) break;
  }
  if (eocd == std::string::npos) {
    if (error) *error = "zip EOCD not found";
    return false;
  }
  const uint64_t cd_size = rd_u32_le(zip_bytes.data() + eocd + 12);
  const uint64_t cd_off = rd_u32_le(zip_bytes.data() + eocd + 16);
  if (cd_off + cd_size > zip_bytes.size()) {
    if (error) *error = "zip central directory out of bounds";
    return false;
  }
  size_t pos = static_cast<size_t>(cd_off);
  const size_t cd_end = static_cast<size_t>(cd_off + cd_size);
  while (pos + 46 <= cd_end) {
    if (zip_bytes[pos] != 0x50 || zip_bytes[pos + 1] != 0x4B || zip_bytes[pos + 2] != 0x01 ||
        zip_bytes[pos + 3] != 0x02) {
      break;
    }
    ZipMemberInfo info;
    info.method = rd_u16_le(zip_bytes.data() + pos + 10);
    info.compressed_size = rd_u32_le(zip_bytes.data() + pos + 20);
    info.uncompressed_size = rd_u32_le(zip_bytes.data() + pos + 24);
    const uint16_t name_len = rd_u16_le(zip_bytes.data() + pos + 28);
    const uint16_t extra_len = rd_u16_le(zip_bytes.data() + pos + 30);
    const uint16_t comment_len = rd_u16_le(zip_bytes.data() + pos + 32);
    if (pos + 46 + name_len + extra_len + comment_len > cd_end) break;
    info.name.assign(reinterpret_cast<const char*>(zip_bytes.data() + pos + 46), name_len);
    out.push_back(std::move(info));
    pos += 46 + name_len + extra_len + comment_len;
  }
  return true;
}

// ---- VirtualFileSystem ----

bool VirtualFileSystem::strip_prefix(std::string_view full, std::string_view prefix, std::string& rel) {
  if (prefix.empty()) {
    rel = std::string(full);
    return true;
  }
  if (full.size() <= prefix.size()) return false;
  if (full.compare(0, prefix.size(), prefix) != 0) return false;
  if (full[prefix.size()] != '/') return false;
  rel = std::string(full.substr(prefix.size() + 1));
  return true;
}

void VirtualFileSystem::mount(std::shared_ptr<IMountSource> source, MountLayer layer, int32_t sub_priority,
                              std::string_view prefix) {
  if (!source) return;
  std::unique_lock<std::shared_mutex> lock(mutex_);
  Entry e;
  e.source = std::move(source);
  e.priority = MountPriority{layer, sub_priority, next_order_++};
  e.prefix = normalize_vpath(prefix);
  mounts_.push_back(std::move(e));
  std::stable_sort(mounts_.begin(), mounts_.end(),
                   [](const Entry& a, const Entry& b) { return b.priority < a.priority; });
}

void VirtualFileSystem::unmount_layer(MountLayer layer) {
  std::unique_lock<std::shared_mutex> lock(mutex_);
  mounts_.erase(std::remove_if(mounts_.begin(), mounts_.end(),
                               [layer](const Entry& e) { return e.priority.layer == layer; }),
                mounts_.end());
}

void VirtualFileSystem::clear() {
  std::unique_lock<std::shared_mutex> lock(mutex_);
  mounts_.clear();
}

size_t VirtualFileSystem::mount_count() const {
  std::shared_lock<std::shared_mutex> lock(mutex_);
  return mounts_.size();
}

bool VirtualFileSystem::exists(std::string_view vpath) const {
  const std::string key = normalize_vpath(vpath);
  if (key.empty()) return false;
  std::shared_lock<std::shared_mutex> lock(mutex_);
  std::string rel;
  for (const auto& m : mounts_) {
    if (strip_prefix(key, m.prefix, rel) && m.source->exists(rel)) return true;
  }
  return false;
}

bool VirtualFileSystem::read_file(std::string_view vpath, std::vector<uint8_t>& out, std::string* error) const {
  const std::string key = normalize_vpath(vpath);
  if (key.empty()) {
    if (error) *error = "empty virtual path";
    return false;
  }
  std::shared_lock<std::shared_mutex> lock(mutex_);
  std::string rel;
  for (const auto& m : mounts_) {
    if (strip_prefix(key, m.prefix, rel) && m.source->exists(rel)) {
      return m.source->read_file(rel, out, error);
    }
  }
  if (error) *error = "virtual path not found: " + key;
  return false;
}

std::optional<MountOrigin> VirtualFileSystem::resolve_origin(std::string_view vpath) const {
  const std::string key = normalize_vpath(vpath);
  if (key.empty()) return std::nullopt;
  std::shared_lock<std::shared_mutex> lock(mutex_);
  std::string rel;
  for (const auto& m : mounts_) {
    if (strip_prefix(key, m.prefix, rel) && m.source->exists(rel)) {
      return MountOrigin{m.priority.layer, m.priority.sub_priority, m.source->describe(), rel};
    }
  }
  return std::nullopt;
}

std::optional<uint64_t> VirtualFileSystem::file_size(std::string_view vpath) const {
  const std::string key = normalize_vpath(vpath);
  if (key.empty()) return std::nullopt;
  std::shared_lock<std::shared_mutex> lock(mutex_);
  std::string rel;
  for (const auto& m : mounts_) {
    if (strip_prefix(key, m.prefix, rel) && m.source->exists(rel)) {
      return m.source->file_size(rel);
    }
  }
  return std::nullopt;
}

bool VirtualFileSystem::read_file_range(std::string_view vpath, uint64_t offset, size_t length,
                                        std::vector<uint8_t>& out, std::string* error) const {
  const std::string key = normalize_vpath(vpath);
  if (key.empty()) {
    if (error) *error = "invalid virtual path";
    return false;
  }
  std::shared_lock<std::shared_mutex> lock(mutex_);
  std::string rel;
  for (const auto& m : mounts_) {
    if (strip_prefix(key, m.prefix, rel) && m.source->exists(rel))
      return RangeReadProbe::read(*m.source, rel, offset, length, out, error);
  }
  if (error) *error = "file not found in VFS: " + key;
  return false;
}

std::optional<fs::path> VirtualFileSystem::resolve_host_path(std::string_view vpath) const {
  const std::string key = normalize_vpath(vpath);
  if (key.empty()) return std::nullopt;
  std::shared_lock<std::shared_mutex> lock(mutex_);
  std::string rel;
  for (const auto& m : mounts_) {
    if (strip_prefix(key, m.prefix, rel) && m.source->exists(rel)) {
      return m.source->host_path(rel);
    }
  }
  return std::nullopt;
}

bool VirtualFileSystem::read_nested_member(std::string_view archive_vpath, std::string_view member_name,
                                           std::vector<uint8_t>& out, std::string* error) const {
  // Fast path: host-backed ZIP archive via fh1::Archive::open_shared.
  if (auto hp = resolve_host_path(archive_vpath)) {
    auto arc = fh1::Archive::open_shared(*hp, error);
    if (!arc) return false;
    auto res = arc->read(member_name);
    if (!res.ok()) {
      if (error) *error = res.error;
      return false;
    }
    out = std::move(res.data);
    return true;
  }
  // Fallback: read archive bytes from VFS (XISO or MemoryMount) and decode member in memory.
  std::vector<uint8_t> zip_bytes;
  if (!read_file(archive_vpath, zip_bytes, error)) return false;
  return read_zip_member_from_bytes(zip_bytes, member_name, out, error);
}

std::vector<std::string> VirtualFileSystem::list_files(std::string_view prefix) const {
  const std::string norm_prefix = normalize_vpath(prefix);
  std::shared_lock<std::shared_mutex> lock(mutex_);
  std::set<std::string> merged;
  for (const auto& m : mounts_) {
    std::string sub_prefix;
    if (!norm_prefix.empty()) {
      if (m.prefix.empty()) {
        sub_prefix = norm_prefix;
      } else if (norm_prefix == m.prefix) {
        sub_prefix.clear();
      } else if (starts_with_prefix(norm_prefix, m.prefix)) {
        sub_prefix = norm_prefix.substr(m.prefix.size() + 1);
      } else if (!starts_with_prefix(m.prefix, norm_prefix)) {
        continue;
      }
    }
    for (const auto& rel : m.source->list_files(sub_prefix)) {
      std::string full = m.prefix.empty() ? rel : (m.prefix + "/" + rel);
      if (starts_with_prefix(full, norm_prefix)) merged.insert(std::move(full));
    }
  }
  return std::vector<std::string>(merged.begin(), merged.end());
}

// ---- StreamingZipArchive (random-access ZIP/LZX over XISO/Directory/Memory VFS) ----

bool StreamingZipArchive::open(const VirtualFileSystem& vfs, std::string_view archive_vpath, std::string* error) {
  vfs_ = nullptr;
  archive_vpath_.clear();
  archive_size_ = 0;
  entries_.clear();
  ordered_members_.clear();
  basename_index_.clear();

  const auto sz_opt = vfs.file_size(archive_vpath);
  if (!sz_opt || *sz_opt < 22u) {
    if (error) *error = "streaming zip: missing or too small: " + std::string(archive_vpath);
    return false;
  }
  const uint64_t total_sz = *sz_opt;
  const size_t tail_len = static_cast<size_t>(std::min<uint64_t>(total_sz, 65557u));
  std::vector<uint8_t> tail;
  if (!vfs.read_file_range(archive_vpath, total_sz - tail_len, tail_len, tail, error)) return false;

  size_t eocd = std::string::npos;
  for (size_t i = tail.size() - 22;; --i) {
    if (tail[i] == 0x50 && tail[i + 1] == 0x4B && tail[i + 2] == 0x05 && tail[i + 3] == 0x06) {
      eocd = i;
      break;
    }
    if (i == 0) break;
  }
  if (eocd == std::string::npos) {
    if (error) *error = "streaming zip: EOCD not found";
    return false;
  }

  uint64_t cd_size = rd_u32_le(tail.data() + eocd + 12);
  uint64_t cd_off = rd_u32_le(tail.data() + eocd + 16);

  // Check optional ZIP64 EOCD Locator (20 bytes immediately before EOCD).
  if ((cd_size == 0xFFFFFFFFu || cd_off == 0xFFFFFFFFu) && eocd >= 20 && tail[eocd - 20] == 0x50 &&
      tail[eocd - 19] == 0x4B && tail[eocd - 18] == 0x06 && tail[eocd - 17] == 0x07) {
    const uint64_t z64_off = rd_u64_le(tail.data() + eocd - 12);
    std::vector<uint8_t> z64;
    if (vfs.read_file_range(archive_vpath, z64_off, 56u, z64, error) && z64.size() == 56u && z64[0] == 0x50 &&
        z64[1] == 0x4B && z64[2] == 0x06 && z64[3] == 0x06) {
      cd_size = rd_u64_le(z64.data() + 40);
      cd_off = rd_u64_le(z64.data() + 48);
    }
  }

  if (cd_size == 0 || cd_off + cd_size > total_sz || cd_size > 128ull * 1024ull * 1024ull) {
    if (error) *error = "streaming zip: invalid central directory range";
    return false;
  }

  std::vector<uint8_t> cd;
  if (!vfs.read_file_range(archive_vpath, cd_off, static_cast<size_t>(cd_size), cd, error)) return false;

  const size_t est = static_cast<size_t>(cd_size / 64u) + 16u;
  entries_.reserve(est);
  ordered_members_.reserve(est);
  basename_index_.reserve(est);
  size_t pos = 0;
  while (pos + 46 <= cd.size()) {
    if (cd[pos] != 0x50 || cd[pos + 1] != 0x4B || cd[pos + 2] != 0x01 || cd[pos + 3] != 0x02) break;
    Entry e{};
    e.method = rd_u16_le(cd.data() + pos + 10);
    e.crc32 = rd_u32_le(cd.data() + pos + 16);
    e.compressed_size = rd_u32_le(cd.data() + pos + 20);
    e.uncompressed_size = rd_u32_le(cd.data() + pos + 24);
    const uint16_t name_len = rd_u16_le(cd.data() + pos + 28);
    const uint16_t extra_len = rd_u16_le(cd.data() + pos + 30);
    const uint16_t comment_len = rd_u16_le(cd.data() + pos + 32);
    e.local_header_offset = rd_u32_le(cd.data() + pos + 42);
    if (pos + 46 + name_len + extra_len + comment_len > cd.size()) break;

    const std::string_view name_sv(reinterpret_cast<const char*>(cd.data() + pos + 46), name_len);
    size_t ex = pos + 46 + name_len;
    const size_t ex_end = ex + extra_len;
    while (ex + 4 <= ex_end) {
      const uint16_t tag = rd_u16_le(cd.data() + ex);
      const uint16_t len = rd_u16_le(cd.data() + ex + 2);
      if (ex + 4 + len > ex_end) break;
      if (tag == 0x1123u && len >= 8) {
        e.payload_offset_1123 = rd_u64_le(cd.data() + ex + 4);
        e.has_payload_offset_1123 = true;
      } else if (tag == 0x1123u && len == 4) {
        e.payload_offset_1123 = rd_u32_le(cd.data() + ex + 4);
        e.has_payload_offset_1123 = true;
      } else if (tag == 0x0001u) {
        size_t z = ex + 4;
        if (e.uncompressed_size == 0xFFFFFFFFu && z + 8 <= ex + 4 + len) {
          e.uncompressed_size = rd_u64_le(cd.data() + z);
          z += 8;
        }
        if (e.compressed_size == 0xFFFFFFFFu && z + 8 <= ex + 4 + len) {
          e.compressed_size = rd_u64_le(cd.data() + z);
          z += 8;
        }
        if (e.local_header_offset == 0xFFFFFFFFu && z + 8 <= ex + 4 + len) {
          e.local_header_offset = rd_u64_le(cd.data() + z);
        }
      }
      ex += 4 + len;
    }

    const std::string key = normalize_vpath(name_sv);
    if (!key.empty()) {
      auto [it, inserted] = entries_.emplace(key, e);
      if (inserted) {
        ordered_members_.push_back(key);
        const size_t slash = key.rfind('/');
        const std::string base = (slash == std::string::npos) ? key : key.substr(slash + 1);
        if (!base.empty()) {
          basename_index_.emplace(base, key);
        }
      }
    }
    pos += 46 + name_len + extra_len + comment_len;
  }

  vfs_ = &vfs;
  archive_vpath_ = normalize_vpath(archive_vpath);
  archive_size_ = total_sz;
  return !entries_.empty();
}

bool StreamingZipArchive::has_member(std::string_view member_name) const {
  return entries_.find(normalize_vpath(member_name)) != entries_.end();
}

std::vector<std::string> StreamingZipArchive::list_members() const {
  return ordered_members_;
}

std::vector<std::string> StreamingZipArchive::list_members_with_suffix(std::string_view suffix) const {
  std::string norm_suffix;
  norm_suffix.reserve(suffix.size());
  for (unsigned char c : suffix) {
    char ch = (c == '\\') ? '/' : static_cast<char>(std::tolower(c));
    norm_suffix.push_back(ch);
  }
  std::vector<std::string> out;
  if (norm_suffix.empty()) return ordered_members_;
  for (const auto& m : ordered_members_) {
    if (m.size() >= norm_suffix.size() &&
        m.compare(m.size() - norm_suffix.size(), norm_suffix.size(), norm_suffix) == 0) {
      out.push_back(m);
    }
  }
  return out;
}

bool StreamingZipArchive::find_by_basename(std::string_view basename, std::string& out_member) const {
  if (basename.empty()) return false;
  const size_t slash = basename.find_last_of("/\\");
  std::string_view leaf = (slash == std::string_view::npos) ? basename : basename.substr(slash + 1);
  if (leaf.empty()) return false;
  std::string lower;
  lower.reserve(leaf.size());
  for (unsigned char c : leaf) lower.push_back(static_cast<char>(std::tolower(c)));
  auto it = basename_index_.find(lower);
  if (it == basename_index_.end()) return false;
  out_member = it->second;
  return true;
}

bool StreamingZipArchive::read_member(std::string_view member_name, std::vector<uint8_t>& out,
                                      std::string* error) const {
  if (!vfs_) return false;
  const std::string key = normalize_vpath(member_name);
  auto it = entries_.find(key);
  if (it == entries_.end()) {
    if (error) *error = "streaming zip member not found: " + key;
    return false;
  }
  const Entry& e = it->second;
  uint64_t payload_off = 0;
  if (e.has_payload_offset_1123) {
    payload_off = e.payload_offset_1123;
  } else {
    std::vector<uint8_t> lhdr;
    if (!vfs_->read_file_range(archive_vpath_, e.local_header_offset, 30u, lhdr, error) || lhdr.size() != 30u ||
        lhdr[0] != 0x50 || lhdr[1] != 0x4B || lhdr[2] != 0x03 || lhdr[3] != 0x04) {
      if (error) *error = "streaming zip: invalid local header";
      return false;
    }
    const uint16_t l_name = rd_u16_le(lhdr.data() + 26);
    const uint16_t l_extra = rd_u16_le(lhdr.data() + 28);
    payload_off = e.local_header_offset + 30u + l_name + l_extra;
  }
  if (payload_off + e.compressed_size > archive_size_) {
    if (error) *error = "streaming zip: payload out of bounds";
    return false;
  }

  std::vector<uint8_t> comp;
  if (!vfs_->read_file_range(archive_vpath_, payload_off, static_cast<size_t>(e.compressed_size), comp, error)) {
    return false;
  }
  if (e.method == 0) {
    out = std::move(comp);
  } else if (e.method == 8) {
    auto dec = fh1::inflate_raw(comp, static_cast<size_t>(e.uncompressed_size));
    if (!dec) {
      if (error) *error = "streaming zip deflate failed";
      return false;
    }
    out = std::move(*dec);
  } else if (e.method == 21) {
    auto dec = fh1::xmem_decompress(comp, static_cast<size_t>(e.uncompressed_size), e.crc32);
    if (!dec) {
      if (error) *error = "streaming zip xmem lzx failed";
      return false;
    }
    out = std::move(*dec);
  } else {
    if (error) *error = "streaming zip unsupported method " + std::to_string(e.method);
    return false;
  }
  if (fh1::crc32(out) != e.crc32) {
    if (error) *error = "streaming zip CRC mismatch";
    return false;
  }
  return true;
}

// ---- StfsMount (Read-only Xbox 360 CON / LIVE / PIRS container) ----

struct StfsMount::Impl {
  struct FileEntry {
    uint32_t starting_block = 0;
    uint32_t valid_blocks = 0;
    uint32_t size = 0;
    bool contiguous = false;
  };

  std::string label;
  uint64_t container_size = 0;

  // Backing storage (exactly one active):
  fs::path host_path;
  mutable std::mutex io_mutex;
  mutable std::ifstream stream;
  std::shared_ptr<const std::vector<uint8_t>> buffer;
  std::shared_ptr<const IMountSource> parent;
  std::string parent_rel;

  // Parsed STFS header metadata:
  std::string magic;
  uint32_t title_id = 0;
  uint32_t content_type = 0;
  std::string display_name;
  bool read_only = false;
  bool root_active_index = false;
  uint32_t allocated_block_count = 0;
  uint32_t data_offset = 0;

  std::unordered_map<std::string, FileEntry> files;

  bool read_raw(uint64_t offset, void* dst, size_t len, std::string* error) const {
    if (len == 0) return true;
    if (offset > container_size || len > container_size - offset) {
      if (error) *error = "STFS read out of bounds";
      return false;
    }
    if (buffer) {
      std::memcpy(dst, buffer->data() + static_cast<size_t>(offset), len);
      return true;
    }
    if (parent) {
      std::vector<uint8_t> tmp;
      if (!parent->read_file_range(parent_rel, offset, len, tmp, error) || tmp.size() != len) {
        if (error && error->empty()) *error = "STFS parent range read failed";
        return false;
      }
      std::memcpy(dst, tmp.data(), len);
      return true;
    }
    std::lock_guard<std::mutex> lock(io_mutex);
    stream.clear();
    stream.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!stream.read(static_cast<char*>(dst), static_cast<std::streamsize>(len))) {
      if (error) *error = "STFS host file read failed: " + host_path.string();
      return false;
    }
    return true;
  }

  bool read_next_block(uint32_t data_block, uint32_t& next_block, std::string* error) const {
    uint32_t table_backing = stfs_l0_table_backing(read_only, data_block);
    if (!read_only && allocated_block_count <= kStfsBlocksPerHashTable && root_active_index) {
      table_backing += 1u;
    }
    const uint32_t entry_idx = data_block % kStfsBlocksPerHashTable;
    const uint64_t entry_off = static_cast<uint64_t>(data_offset) +
                               static_cast<uint64_t>(table_backing) * kStfsBlockSize +
                               static_cast<uint64_t>(entry_idx) * kStfsHashEntrySize;
    uint8_t entry[kStfsHashEntrySize]{};
    if (!read_raw(entry_off, entry, sizeof(entry), error)) return false;
    next_block = rd_u24_be(entry + 21);
    return true;
  }

  bool read_block_chain(uint32_t start_block, uint32_t block_count, bool contiguous, uint64_t byte_limit,
                        std::vector<uint8_t>& out, std::string* error) const {
    out.clear();
    if (byte_limit == 0 || block_count == 0) return true;
    out.resize(static_cast<size_t>(byte_limit));

    uint32_t cur = start_block;
    uint64_t remaining = byte_limit;
    size_t written = 0;
    std::unordered_set<uint32_t> visited;

    for (uint32_t i = 0; i < block_count && remaining > 0; ++i) {
      if (cur >= kStfsEndBlock) {
        if (error) *error = "STFS block chain ended early";
        return false;
      }
      if (!contiguous && !visited.insert(cur).second) {
        if (error) *error = "STFS block chain contains a cycle";
        return false;
      }
      const uint32_t backing = stfs_data_block_to_backing(read_only, cur);
      const uint64_t off = static_cast<uint64_t>(data_offset) + static_cast<uint64_t>(backing) * kStfsBlockSize;
      const size_t want = static_cast<size_t>(std::min<uint64_t>(remaining, kStfsBlockSize));
      if (!read_raw(off, out.data() + written, want, error)) return false;
      written += want;
      remaining -= want;
      if (remaining == 0 || i + 1 >= block_count) break;
      if (contiguous) {
        ++cur;
      } else {
        if (!read_next_block(cur, cur, error)) return false;
      }
    }
    return true;
  }

  bool read_entry_range(const FileEntry& e, uint64_t offset, size_t length, std::vector<uint8_t>& out,
                        std::string* error) const {
    if (offset > e.size || length > static_cast<uint64_t>(e.size) - offset) {
      if (error) *error = "STFS range out of bounds";
      return false;
    }
    out.clear();
    if (length == 0) return true;
    out.resize(length);

    const uint32_t start_block_idx = static_cast<uint32_t>(offset / kStfsBlockSize);
    size_t in_block_off = static_cast<size_t>(offset % kStfsBlockSize);
    size_t remaining = length;
    size_t written = 0;

    if (e.contiguous) {
      uint32_t cur = e.starting_block + start_block_idx;
      while (remaining > 0) {
        if (cur >= kStfsEndBlock) {
          if (error) *error = "STFS contiguous block out of range";
          return false;
        }
        // Within a 170-block L0 hash group, logical blocks map to physically contiguous backing blocks.
        const uint32_t group_rem_blocks = kStfsBlocksPerHashTable - (cur % kStfsBlocksPerHashTable);
        const uint64_t group_rem_bytes =
            static_cast<uint64_t>(group_rem_blocks) * kStfsBlockSize - static_cast<uint64_t>(in_block_off);
        const size_t take = static_cast<size_t>(std::min<uint64_t>(remaining, group_rem_bytes));
        const uint32_t backing = stfs_data_block_to_backing(read_only, cur);
        const uint64_t phys_off = static_cast<uint64_t>(data_offset) +
                                  static_cast<uint64_t>(backing) * kStfsBlockSize +
                                  static_cast<uint64_t>(in_block_off);
        if (!read_raw(phys_off, out.data() + written, take, error)) return false;
        written += take;
        remaining -= take;
        if (remaining > 0) {
          cur += group_rem_blocks;
          in_block_off = 0;
        }
      }
      return true;
    }

    // Non-contiguous block chain: walk via L0 hash tables to start_block_idx, then read.
    uint32_t cur = e.starting_block;
    std::unordered_set<uint32_t> visited;
    for (uint32_t step = 0; step < start_block_idx; ++step) {
      if (cur >= kStfsEndBlock) {
        if (error) *error = "STFS block chain ended before requested range";
        return false;
      }
      if (!visited.insert(cur).second) {
        if (error) *error = "STFS block chain cycle";
        return false;
      }
      if (!read_next_block(cur, cur, error)) return false;
    }

    while (remaining > 0) {
      if (cur >= kStfsEndBlock) {
        if (error) *error = "STFS block chain ended early";
        return false;
      }
      if (!visited.insert(cur).second) {
        if (error) *error = "STFS block chain cycle";
        return false;
      }
      const uint32_t backing = stfs_data_block_to_backing(read_only, cur);
      const uint64_t phys_off = static_cast<uint64_t>(data_offset) +
                                static_cast<uint64_t>(backing) * kStfsBlockSize +
                                static_cast<uint64_t>(in_block_off);
      const size_t take = std::min<size_t>(remaining, kStfsBlockSize - in_block_off);
      if (!read_raw(phys_off, out.data() + written, take, error)) return false;
      written += take;
      remaining -= take;
      in_block_off = 0;
      if (remaining > 0) {
        if (!read_next_block(cur, cur, error)) return false;
      }
    }
    return true;
  }

  bool parse_and_index(std::string* error) {
    if (container_size < 0x03B0u) {
      if (error) *error = "STFS container too small";
      return false;
    }
    const size_t hdr_read = static_cast<size_t>(std::min<uint64_t>(container_size, 0x1711u));
    std::vector<uint8_t> hdr(hdr_read, 0);
    if (!read_raw(0, hdr.data(), hdr.size(), error)) return false;
    if (!is_stfs_magic_bytes(hdr.data())) {
      if (error) *error = "not an STFS package (expected CON, LIVE, or PIRS magic)";
      return false;
    }

    magic.assign(reinterpret_cast<const char*>(hdr.data()), 4);
    const uint32_t header_size = rd_u32_be(hdr.data() + 0x0340);
    content_type = rd_u32_be(hdr.data() + 0x0344);
    title_id = rd_u32_be(hdr.data() + 0x0360);

    const uint8_t block_sep = hdr[0x037B];
    read_only = (block_sep & 0x01u) != 0;
    root_active_index = (block_sep & 0x02u) != 0;
    const uint16_t file_table_block_count = rd_u16_le(hdr.data() + 0x037C);
    const uint32_t file_table_block_number = rd_u24_le(hdr.data() + 0x037E);
    allocated_block_count = rd_u32_be(hdr.data() + 0x0395);

    const uint32_t descriptor_type = rd_u32_be(hdr.data() + 0x03A9);
    if (descriptor_type != 0u) {
      if (error) *error = "SVOD containers are not supported (expected STFS volume descriptor)";
      return false;
    }

    uint32_t aligned = (header_size + 0xFFFu) & ~0xFFFu;
    if (aligned < 0xA000u) aligned = 0xA000u;
    data_offset = aligned;
    if (data_offset > container_size) {
      if (error) *error = "STFS header size exceeds container length";
      return false;
    }

    if (hdr.size() >= 0x0491u) {
      display_name = decode_utf16be(hdr.data() + 0x0411, 0x80u);
    }

    if (file_table_block_count == 0) return true;

    std::vector<uint8_t> table;
    const uint64_t table_bytes = static_cast<uint64_t>(file_table_block_count) * kStfsBlockSize;
    if (!read_block_chain(file_table_block_number, file_table_block_count, false, table_bytes, table, error)) {
      return false;
    }

    struct RawEntry {
      std::string name;
      uint32_t starting_block = 0;
      uint32_t valid_blocks = 0;
      uint32_t file_size = 0;
      int16_t parent_index = -1;
      bool is_directory = false;
      bool contiguous = false;
      bool valid = false;
    };

    const size_t count = table.size() / kStfsFileEntrySize;
    std::vector<RawEntry> raw(count);
    for (size_t i = 0; i < count; ++i) {
      const uint8_t* p = table.data() + i * kStfsFileEntrySize;
      const uint8_t flags = p[0x28];
      const uint8_t name_len = flags & 0x3Fu;
      if (name_len == 0 || name_len > 40u) continue;
      RawEntry e;
      e.name.assign(reinterpret_cast<const char*>(p), name_len);
      e.valid_blocks = rd_u24_le(p + 0x29);
      e.starting_block = rd_u24_le(p + 0x2F);
      e.parent_index = static_cast<int16_t>(rd_u16_be(p + 0x32));
      e.file_size = rd_u32_be(p + 0x34);
      e.contiguous = (flags & 0x40u) != 0;
      e.is_directory = (flags & 0x80u) != 0;
      e.valid = true;
      raw[i] = std::move(e);
    }

    for (size_t i = 0; i < raw.size(); ++i) {
      if (!raw[i].valid || raw[i].is_directory) continue;
      std::vector<std::string> parts;
      parts.push_back(raw[i].name);
      int16_t parent_idx = raw[i].parent_index;
      int guard = 0;
      bool bad = false;
      while (parent_idx != -1 && guard < 64) {
        if (parent_idx < 0 || static_cast<size_t>(parent_idx) >= raw.size() ||
            !raw[static_cast<size_t>(parent_idx)].valid) {
          bad = true;
          break;
        }
        parts.push_back(raw[static_cast<size_t>(parent_idx)].name);
        parent_idx = raw[static_cast<size_t>(parent_idx)].parent_index;
        ++guard;
      }
      if (bad || guard >= 64) {
        if (error) *error = "STFS directory table has invalid parent chain";
        return false;
      }
      std::reverse(parts.begin(), parts.end());
      std::string joined;
      for (size_t k = 0; k < parts.size(); ++k) {
        if (k) joined.push_back('/');
        joined += parts[k];
      }
      const std::string key = normalize_vpath(joined);
      if (!key.empty()) {
        files[key] = FileEntry{raw[i].starting_block, raw[i].valid_blocks, raw[i].file_size, raw[i].contiguous};
      }
    }
    return true;
  }
};

std::shared_ptr<StfsMount> StfsMount::open(const fs::path& stfs_path, std::string* error) {
  auto impl = std::make_shared<Impl>();
  impl->host_path = stfs_path;
  impl->label = "stfs:" + stfs_path.string();
  impl->stream.open(stfs_path, std::ios::binary | std::ios::ate);
  if (!impl->stream) {
    if (error) *error = "cannot open STFS package: " + stfs_path.string();
    return nullptr;
  }
  const std::streamoff sz = impl->stream.tellg();
  if (sz <= 0) {
    if (error) *error = "empty STFS package: " + stfs_path.string();
    return nullptr;
  }
  impl->container_size = static_cast<uint64_t>(sz);
  if (!impl->parse_and_index(error)) return nullptr;

  auto m = std::make_shared<StfsMount>();
  m->impl_ = impl;
  m->sorted_keys_.reserve(impl->files.size());
  for (const auto& [k, _] : impl->files) m->sorted_keys_.push_back(k);
  std::sort(m->sorted_keys_.begin(), m->sorted_keys_.end());
  return m;
}

std::shared_ptr<StfsMount> StfsMount::open_buffer(std::shared_ptr<const std::vector<uint8_t>> buffer, std::string label,
                                                  std::string* error) {
  if (!buffer || buffer->empty()) {
    if (error) *error = "empty STFS buffer";
    return nullptr;
  }
  auto impl = std::make_shared<Impl>();
  impl->buffer = std::move(buffer);
  impl->container_size = impl->buffer->size();
  impl->label = "stfs_buf:" + label;
  if (!impl->parse_and_index(error)) return nullptr;

  auto m = std::make_shared<StfsMount>();
  m->impl_ = impl;
  m->sorted_keys_.reserve(impl->files.size());
  for (const auto& [k, _] : impl->files) m->sorted_keys_.push_back(k);
  std::sort(m->sorted_keys_.begin(), m->sorted_keys_.end());
  return m;
}

std::shared_ptr<StfsMount> StfsMount::open_from_source(std::shared_ptr<const IMountSource> parent,
                                                       std::string parent_rel_path, std::string* error) {
  if (!parent) {
    if (error) *error = "null parent mount source for STFS";
    return nullptr;
  }
  const std::string rel = normalize_vpath(parent_rel_path);
  const auto sz = parent->file_size(rel);
  if (!sz || *sz == 0) {
    if (error) *error = "STFS source missing or unsized: " + rel;
    return nullptr;
  }
  auto impl = std::make_shared<Impl>();
  impl->parent = std::move(parent);
  impl->parent_rel = rel;
  impl->container_size = *sz;
  impl->label = "stfs(" + impl->parent->describe() + "):" + rel;
  if (!impl->parse_and_index(error)) return nullptr;

  auto m = std::make_shared<StfsMount>();
  m->impl_ = impl;
  m->sorted_keys_.reserve(impl->files.size());
  for (const auto& [k, _] : impl->files) m->sorted_keys_.push_back(k);
  std::sort(m->sorted_keys_.begin(), m->sorted_keys_.end());
  return m;
}

std::string StfsMount::describe() const { return impl_ ? impl_->label : "stfs:<null>"; }
std::string StfsMount::magic() const { return impl_ ? impl_->magic : ""; }
uint32_t StfsMount::title_id() const { return impl_ ? impl_->title_id : 0u; }
uint32_t StfsMount::content_type() const { return impl_ ? impl_->content_type : 0u; }
std::string StfsMount::display_name() const { return impl_ ? impl_->display_name : ""; }

bool StfsMount::exists(std::string_view normalized_rel) const {
  return impl_ && impl_->files.find(std::string(normalized_rel)) != impl_->files.end();
}

std::optional<uint64_t> StfsMount::file_size(std::string_view normalized_rel) const {
  if (!impl_) return std::nullopt;
  auto it = impl_->files.find(std::string(normalized_rel));
  if (it == impl_->files.end()) return std::nullopt;
  return static_cast<uint64_t>(it->second.size);
}

bool StfsMount::read_file(std::string_view normalized_rel, std::vector<uint8_t>& out, std::string* error) const {
  if (!impl_) return false;
  auto it = impl_->files.find(std::string(normalized_rel));
  if (it == impl_->files.end()) {
    if (error) *error = "not found in STFS: " + std::string(normalized_rel);
    return false;
  }
  return impl_->read_entry_range(it->second, 0, it->second.size, out, error);
}

bool StfsMount::read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length,
                                std::vector<uint8_t>& out, std::string* error) const {
  if (!impl_) return false;
  auto it = impl_->files.find(std::string(normalized_rel));
  if (it == impl_->files.end()) {
    if (error) *error = "not found in STFS: " + std::string(normalized_rel);
    return false;
  }
  return impl_->read_entry_range(it->second, offset, length, out, error);
}

std::vector<std::string> StfsMount::list_files(std::string_view normalized_prefix) const {
  std::vector<std::string> out;
  for (const auto& k : sorted_keys_) {
    if (starts_with_prefix(k, normalized_prefix)) out.push_back(k);
  }
  return out;
}

// ---- NestedZipMount (Random-access ForzaTech ZIP/LZX over any IMountSource) ----

struct NestedZipMount::Impl {
  std::shared_ptr<const IMountSource> parent;
  std::string archive_rel;
  uint64_t archive_size = 0;
  std::unordered_map<std::string, StreamingZipArchive::Entry> entries;

  bool resolve_payload_offset(const StreamingZipArchive::Entry& e, uint64_t& payload_off, std::string* error) const {
    if (e.has_payload_offset_1123) {
      payload_off = e.payload_offset_1123;
      return true;
    }
    std::vector<uint8_t> lhdr;
    if (!parent->read_file_range(archive_rel, e.local_header_offset, 30u, lhdr, error) || lhdr.size() != 30u ||
        lhdr[0] != 0x50 || lhdr[1] != 0x4B || lhdr[2] != 0x03 || lhdr[3] != 0x04) {
      if (error) *error = "nested zip: invalid local header";
      return false;
    }
    const uint16_t l_name = rd_u16_le(lhdr.data() + 26);
    const uint16_t l_extra = rd_u16_le(lhdr.data() + 28);
    payload_off = e.local_header_offset + 30u + l_name + l_extra;
    return true;
  }
};

std::shared_ptr<NestedZipMount> NestedZipMount::open(std::shared_ptr<const IMountSource> parent,
                                                     std::string archive_rel_path, std::string* error) {
  if (!parent) {
    if (error) *error = "nested zip: null parent mount";
    return nullptr;
  }
  const std::string rel = normalize_vpath(archive_rel_path);
  const auto sz_opt = parent->file_size(rel);
  if (!sz_opt || *sz_opt < 22u) {
    if (error) *error = "nested zip: missing or too small: " + rel;
    return nullptr;
  }
  const uint64_t total_sz = *sz_opt;
  const size_t tail_len = static_cast<size_t>(std::min<uint64_t>(total_sz, 65557u));
  std::vector<uint8_t> tail;
  if (!parent->read_file_range(rel, total_sz - tail_len, tail_len, tail, error) || tail.size() < 22u) {
    return nullptr;
  }

  size_t eocd = std::string::npos;
  for (size_t i = tail.size() - 22;; --i) {
    if (tail[i] == 0x50 && tail[i + 1] == 0x4B && tail[i + 2] == 0x05 && tail[i + 3] == 0x06) {
      eocd = i;
      break;
    }
    if (i == 0) break;
  }
  if (eocd == std::string::npos) {
    if (error) *error = "nested zip: EOCD not found";
    return nullptr;
  }

  uint64_t cd_size = rd_u32_le(tail.data() + eocd + 12);
  uint64_t cd_off = rd_u32_le(tail.data() + eocd + 16);
  if ((cd_size == 0xFFFFFFFFu || cd_off == 0xFFFFFFFFu) && eocd >= 20 && tail[eocd - 20] == 0x50 &&
      tail[eocd - 19] == 0x4B && tail[eocd - 18] == 0x06 && tail[eocd - 17] == 0x07) {
    const uint64_t z64_off = rd_u64_le(tail.data() + eocd - 12);
    std::vector<uint8_t> z64;
    if (parent->read_file_range(rel, z64_off, 56u, z64, error) && z64.size() == 56u && z64[0] == 0x50 &&
        z64[1] == 0x4B && z64[2] == 0x06 && z64[3] == 0x06) {
      cd_size = rd_u64_le(z64.data() + 40);
      cd_off = rd_u64_le(z64.data() + 48);
    }
  }
  if (cd_size == 0 || cd_off + cd_size > total_sz || cd_size > 128ull * 1024ull * 1024ull) {
    if (error) *error = "nested zip: invalid central directory";
    return nullptr;
  }

  std::vector<uint8_t> cd;
  if (!parent->read_file_range(rel, cd_off, static_cast<size_t>(cd_size), cd, error)) return nullptr;

  auto impl = std::make_shared<Impl>();
  impl->parent = std::move(parent);
  impl->archive_rel = rel;
  impl->archive_size = total_sz;
  impl->entries.reserve(static_cast<size_t>(cd_size / 64u) + 16u);

  size_t pos = 0;
  while (pos + 46 <= cd.size()) {
    if (cd[pos] != 0x50 || cd[pos + 1] != 0x4B || cd[pos + 2] != 0x01 || cd[pos + 3] != 0x02) break;
    StreamingZipArchive::Entry e{};
    e.method = rd_u16_le(cd.data() + pos + 10);
    e.crc32 = rd_u32_le(cd.data() + pos + 16);
    e.compressed_size = rd_u32_le(cd.data() + pos + 20);
    e.uncompressed_size = rd_u32_le(cd.data() + pos + 24);
    const uint16_t name_len = rd_u16_le(cd.data() + pos + 28);
    const uint16_t extra_len = rd_u16_le(cd.data() + pos + 30);
    const uint16_t comment_len = rd_u16_le(cd.data() + pos + 32);
    e.local_header_offset = rd_u32_le(cd.data() + pos + 42);
    if (pos + 46 + name_len + extra_len + comment_len > cd.size()) break;

    const std::string_view name_sv(reinterpret_cast<const char*>(cd.data() + pos + 46), name_len);
    const bool is_dir = !name_sv.empty() && (name_sv.back() == '/' || name_sv.back() == '\\');
    size_t ex = pos + 46 + name_len;
    const size_t ex_end = ex + extra_len;
    while (ex + 4 <= ex_end) {
      const uint16_t tag = rd_u16_le(cd.data() + ex);
      const uint16_t len = rd_u16_le(cd.data() + ex + 2);
      if (ex + 4 + len > ex_end) break;
      if (tag == 0x1123u && len >= 8) {
        e.payload_offset_1123 = rd_u64_le(cd.data() + ex + 4);
        e.has_payload_offset_1123 = true;
      } else if (tag == 0x1123u && len == 4) {
        e.payload_offset_1123 = rd_u32_le(cd.data() + ex + 4);
        e.has_payload_offset_1123 = true;
      } else if (tag == 0x0001u) {
        size_t z = ex + 4;
        if (e.uncompressed_size == 0xFFFFFFFFu && z + 8 <= ex + 4 + len) {
          e.uncompressed_size = rd_u64_le(cd.data() + z);
          z += 8;
        }
        if (e.compressed_size == 0xFFFFFFFFu && z + 8 <= ex + 4 + len) {
          e.compressed_size = rd_u64_le(cd.data() + z);
          z += 8;
        }
        if (e.local_header_offset == 0xFFFFFFFFu && z + 8 <= ex + 4 + len) {
          e.local_header_offset = rd_u64_le(cd.data() + z);
        }
      }
      ex += 4 + len;
    }

    if (!is_dir) {
      const std::string key = normalize_vpath(name_sv);
      if (!key.empty()) impl->entries.emplace(key, e);
    }
    pos += 46 + name_len + extra_len + comment_len;
  }

  auto m = std::make_shared<NestedZipMount>();
  m->impl_ = impl;
  m->sorted_keys_.reserve(impl->entries.size());
  for (const auto& [k, _] : impl->entries) m->sorted_keys_.push_back(k);
  std::sort(m->sorted_keys_.begin(), m->sorted_keys_.end());
  return m;
}

std::string NestedZipMount::describe() const {
  return impl_ ? ("nested_zip(" + impl_->parent->describe() + "):" + impl_->archive_rel) : "nested_zip:<null>";
}

bool NestedZipMount::exists(std::string_view normalized_rel) const {
  return impl_ && impl_->entries.find(std::string(normalized_rel)) != impl_->entries.end();
}

std::optional<uint64_t> NestedZipMount::file_size(std::string_view normalized_rel) const {
  if (!impl_) return std::nullopt;
  auto it = impl_->entries.find(std::string(normalized_rel));
  if (it == impl_->entries.end()) return std::nullopt;
  return it->second.uncompressed_size;
}

bool NestedZipMount::read_file(std::string_view normalized_rel, std::vector<uint8_t>& out, std::string* error) const {
  if (!impl_) return false;
  auto it = impl_->entries.find(std::string(normalized_rel));
  if (it == impl_->entries.end()) {
    if (error) *error = "not found in nested zip: " + std::string(normalized_rel);
    return false;
  }
  const auto& e = it->second;
  uint64_t payload_off = 0;
  if (!impl_->resolve_payload_offset(e, payload_off, error)) return false;
  if (payload_off + e.compressed_size > impl_->archive_size) {
    if (error) *error = "nested zip: payload out of bounds";
    return false;
  }
  std::vector<uint8_t> comp;
  if (!impl_->parent->read_file_range(impl_->archive_rel, payload_off, static_cast<size_t>(e.compressed_size), comp,
                                      error)) {
    return false;
  }
  if (e.method == 0) {
    out = std::move(comp);
  } else if (e.method == 8) {
    auto dec = fh1::inflate_raw(comp, static_cast<size_t>(e.uncompressed_size));
    if (!dec) {
      if (error) *error = "nested zip deflate failed";
      return false;
    }
    out = std::move(*dec);
  } else if (e.method == 21) {
    auto dec = fh1::xmem_decompress(comp, static_cast<size_t>(e.uncompressed_size), e.crc32);
    if (!dec) {
      if (error) *error = "nested zip xmem lzx failed";
      return false;
    }
    out = std::move(*dec);
  } else {
    if (error) *error = "nested zip unsupported method " + std::to_string(e.method);
    return false;
  }
  if (fh1::crc32(out) != e.crc32) {
    if (error) *error = "nested zip CRC mismatch";
    return false;
  }
  return true;
}

bool NestedZipMount::read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length,
                                     std::vector<uint8_t>& out, std::string* error) const {
  if (!impl_) return false;
  auto it = impl_->entries.find(std::string(normalized_rel));
  if (it == impl_->entries.end()) {
    if (error) *error = "not found in nested zip: " + std::string(normalized_rel);
    return false;
  }
  const auto& e = it->second;
  if (offset > e.uncompressed_size || length > e.uncompressed_size - offset) {
    if (error) *error = "nested zip range out of bounds";
    return false;
  }
  if (length == 0) {
    out.clear();
    return true;
  }
  if (e.method == 0) {
    uint64_t payload_off = 0;
    if (!impl_->resolve_payload_offset(e, payload_off, error)) return false;
    return impl_->parent->read_file_range(impl_->archive_rel, payload_off + offset, length, out, error);
  }
  std::vector<uint8_t> full;
  if (!read_file(normalized_rel, full, error)) return false;
  out.assign(full.begin() + static_cast<std::ptrdiff_t>(offset),
             full.begin() + static_cast<std::ptrdiff_t>(offset + length));
  return true;
}

std::vector<std::string> NestedZipMount::list_files(std::string_view normalized_prefix) const {
  std::vector<std::string> out;
  for (const auto& k : sorted_keys_) {
    if (starts_with_prefix(k, normalized_prefix)) out.push_back(k);
  }
  return out;
}

// ---- Disc 2 STFS Directory / ISO Mounter (FM3-04) ----

namespace {

void mount_stfs_package_with_overlays(VirtualFileSystem& vfs, std::shared_ptr<StfsMount> stfs, MountLayer layer,
                                      int32_t base_priority) {
  if (!stfs) return;
  vfs.mount(stfs, layer, base_priority);

  // Inspect optional ForzaTech DLCZips overlay layout inside the STFS container:
  //   media/dlczips/zipmount.xml  -> maps secondary *_pri_*.zip archives to target prefixes
  //   media/dlczips/<pack>_pri_<N>.zip -> primary root-relative overlay ZIPs (cars, db/patch, tracks)
  //   media/dlczips/<pack>_pri_<N>/media/... -> loose unpacked track/audio overlay files
  const auto dlc_files = stfs->list_files("media/dlczips");
  if (dlc_files.empty()) return;

  std::unordered_map<std::string, std::string> zip_mount_map;
  std::vector<uint8_t> xml_bytes;
  if (stfs->exists("media/dlczips/zipmount.xml") && stfs->read_file("media/dlczips/zipmount.xml", xml_bytes, nullptr)) {
    zip_mount_map = parse_zipmount_xml(
        std::string_view(reinterpret_cast<const char*>(xml_bytes.data()), xml_bytes.size()));
  }

  std::set<std::string> loose_subtrees;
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
          const std::string mount_prefix = (mit != zip_mount_map.end()) ? mit->second : std::string{};
          vfs.mount(std::move(nzip), layer, pri, mount_prefix);
        }
      }
    } else {
      const std::string_view pack_dir = tail.substr(0, slash);
      const std::string_view after_pack = tail.substr(slash + 1);
      if (starts_with_prefix(after_pack, "media")) {
        loose_subtrees.emplace(pack_dir);
      }
    }
  }

  for (const auto& pack_dir : loose_subtrees) {
    auto sub = std::make_shared<SubtreeMount>(stfs, std::string(kDlcPrefix) + pack_dir);
    if (!sub->list_files("").empty()) {
      const int32_t pri = base_priority + parse_pri_suffix(pack_dir);
      vfs.mount(std::move(sub), layer, pri);
    }
  }
}

}  // namespace

bool mount_disc2_stfs_directory_or_iso(VirtualFileSystem& vfs, const fs::path& disc2_path, int priority,
                                       size_t* out_packages_mounted, std::string* error) {
  if (out_packages_mounted) *out_packages_mounted = 0;
  std::error_code ec;
  if (disc2_path.empty() || !fs::exists(disc2_path, ec)) {
    if (error) *error = "Disc 2 path does not exist: " + disc2_path.string();
    return false;
  }

  size_t packages_mounted = 0;

  if (fs::is_directory(disc2_path, ec)) {
    std::vector<fs::path> all_files;
    for (auto it = fs::recursive_directory_iterator(disc2_path, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
      std::error_code fec;
      if (!it->is_regular_file(fec)) continue;
      all_files.push_back(it->path());
    }
    std::sort(all_files.begin(), all_files.end(),
              [](const fs::path& a, const fs::path& b) { return a.generic_string() < b.generic_string(); });

    bool has_loose_files = false;
    for (const auto& p : all_files) {
      std::error_code fec;
      const uint64_t fsz = fs::file_size(p, fec);
      bool mounted_as_stfs = false;
      if (!fec && fsz >= 0x03B0u) {
        uint8_t magic[4]{};
        std::ifstream f(p, std::ios::binary);
        if (f && f.read(reinterpret_cast<char*>(magic), 4) && is_stfs_magic_bytes(magic)) {
          if (auto stfs = StfsMount::open(p, nullptr)) {
            mount_stfs_package_with_overlays(vfs, std::move(stfs), MountLayer::kInstallDisc2, priority);
            ++packages_mounted;
            mounted_as_stfs = true;
          }
        }
      }
      if (!mounted_as_stfs) has_loose_files = true;
    }

    if (has_loose_files) {
      if (auto dir = DirectoryMount::open(disc2_path, nullptr)) {
        const std::string prefix = eq_ci(disc2_path.filename().string(), "media") ? "media" : "";
        vfs.mount(std::move(dir), MountLayer::kInstallDisc2, priority - 1, prefix);
      }
    }

    if (out_packages_mounted) *out_packages_mounted = packages_mounted;
    if (packages_mounted == 0 && !has_loose_files) {
      if (error) *error = "Disc 2 directory contains no STFS packages or loose files: " + disc2_path.string();
      return false;
    }
    return true;
  }

  if (fs::is_regular_file(disc2_path, ec)) {
    // Check if the file itself is a standalone STFS container (CON / LIVE / PIRS).
    uint8_t magic[4]{};
    {
      std::ifstream f(disc2_path, std::ios::binary);
      if (f && f.read(reinterpret_cast<char*>(magic), 4) && is_stfs_magic_bytes(magic)) {
        auto stfs = StfsMount::open(disc2_path, error);
        if (!stfs) return false;
        mount_stfs_package_with_overlays(vfs, std::move(stfs), MountLayer::kInstallDisc2, priority);
        if (out_packages_mounted) *out_packages_mounted = 1;
        return true;
      }
    }

    // Otherwise open as an Xbox 360 GDFX / XISO disc image and scan for embedded STFS packages.
    auto xiso = XisoMount::open(disc2_path, error);
    if (!xiso) return false;

    bool has_loose_files = false;
    for (const auto& rel : xiso->list_files("")) {
      const auto sz = xiso->file_size(rel);
      bool mounted_as_stfs = false;
      if (sz && *sz >= 0x03B0u) {
        std::vector<uint8_t> head;
        if (xiso->read_file_range(rel, 0, 4, head, nullptr) && head.size() == 4 && is_stfs_magic_bytes(head.data())) {
          if (auto stfs = StfsMount::open_from_source(xiso, rel, nullptr)) {
            mount_stfs_package_with_overlays(vfs, std::move(stfs), MountLayer::kInstallDisc2, priority);
            ++packages_mounted;
            mounted_as_stfs = true;
          }
        }
      }
      if (!mounted_as_stfs) has_loose_files = true;
    }

    if (has_loose_files) {
      vfs.mount(xiso, MountLayer::kInstallDisc2, priority - 1);
    }

    if (out_packages_mounted) *out_packages_mounted = packages_mounted;
    return packages_mounted > 0 || xiso->file_count() > 0;
  }

  if (error) *error = "unsupported Disc 2 path: " + disc2_path.string();
  return false;
}

}  // namespace shift::vfs
