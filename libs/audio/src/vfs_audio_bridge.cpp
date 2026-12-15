#include "audio/vfs_audio_bridge.h"

#include <atomic>
#include <fstream>
#include <iterator>
#include <mutex>
#include <shared_mutex>
#include <sstream>
#include <system_error>
#include <unordered_map>

#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace audio {
namespace {

struct VfsAudioRegistry {
  std::shared_mutex mu;
  std::unordered_map<uint64_t, const shift::vfs::VirtualFileSystem*> mounts;
  std::atomic<uint64_t> next_id{1u};
};

VfsAudioRegistry& registry() {
  static VfsAudioRegistry reg;
  return reg;
}

bool parse_vfs_uri(const std::filesystem::path& path, uint64_t& out_id, std::string& out_rel) {
  std::string s = path.generic_string();
  for (char& c : s) {
    if (c == '\\') c = '/';
  }
  constexpr std::string_view kPrefix = "vfs://m";
  if (s.size() <= kPrefix.size()) return false;
  if (!shift::core::istarts_with_ascii(s, kPrefix)) return false;
  size_t pos = kPrefix.size();
  uint64_t id = 0;
  size_t digits = 0;
  while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') {
    id = id * 10u + uint64_t(s[pos] - '0');
    ++pos;
    ++digits;
  }
  if (digits == 0u || id == 0u) return false;
  if (pos < s.size() && s[pos] != '/') return false;
  while (pos < s.size() && s[pos] == '/') ++pos;
  out_id = id;
  out_rel = shift::vfs::normalize_vpath(std::string_view(s).substr(pos));
  return true;
}

}  // namespace

ScopedVfsAudioMount::ScopedVfsAudioMount(const shift::vfs::VirtualFileSystem* vfs) {
  reset(vfs);
}

ScopedVfsAudioMount::~ScopedVfsAudioMount() {
  reset(nullptr);
}

ScopedVfsAudioMount::ScopedVfsAudioMount(ScopedVfsAudioMount&& other) noexcept
    : id_(other.id_), root_(std::move(other.root_)) {
  other.id_ = 0u;
  other.root_.clear();
}

ScopedVfsAudioMount& ScopedVfsAudioMount::operator=(ScopedVfsAudioMount&& other) noexcept {
  if (this != &other) {
    reset(nullptr);
    id_ = other.id_;
    root_ = std::move(other.root_);
    other.id_ = 0u;
    other.root_.clear();
  }
  return *this;
}

void ScopedVfsAudioMount::reset(const shift::vfs::VirtualFileSystem* vfs) {
  if (id_ != 0u) {
    std::unique_lock<std::shared_mutex> lk(registry().mu);
    registry().mounts.erase(id_);
    id_ = 0u;
    root_.clear();
  }
  if (vfs != nullptr) {
    id_ = registry().next_id.fetch_add(1u, std::memory_order_relaxed);
    {
      std::unique_lock<std::shared_mutex> lk(registry().mu);
      registry().mounts[id_] = vfs;
    }
    root_ = std::filesystem::path("vfs://m" + std::to_string(id_));
  }
}

bool is_vfs_audio_path(const std::filesystem::path& path) {
  uint64_t id = 0;
  std::string rel;
  return parse_vfs_uri(path, id, rel);
}

const shift::vfs::VirtualFileSystem* resolve_vfs_audio_path(const std::filesystem::path& path, std::string& out_vpath) {
  uint64_t id = 0;
  if (!parse_vfs_uri(path, id, out_vpath)) return nullptr;
  std::shared_lock<std::shared_mutex> lk(registry().mu);
  auto it = registry().mounts.find(id);
  return (it != registry().mounts.end()) ? it->second : nullptr;
}

bool io_exists(const std::filesystem::path& path) {
  if (path.empty()) return false;
  std::string vpath;
  if (const auto* vfs = resolve_vfs_audio_path(path, vpath)) {
    return !vpath.empty() && vfs->exists(vpath);
  }
  if (is_vfs_audio_path(path)) return false;
  std::error_code ec;
  return std::filesystem::exists(path, ec);
}

bool io_file_size(const std::filesystem::path& path, uint64_t& out_size) {
  out_size = 0;
  if (path.empty()) return false;
  std::string vpath;
  if (const auto* vfs = resolve_vfs_audio_path(path, vpath)) {
    if (vpath.empty()) return false;
    const auto sz = vfs->file_size(vpath);
    if (!sz.has_value()) return false;
    out_size = *sz;
    return true;
  }
  if (is_vfs_audio_path(path)) return false;
  std::error_code ec;
  const uint64_t sz = std::filesystem::file_size(path, ec);
  if (ec) return false;
  out_size = sz;
  return true;
}

bool io_read_bytes(const std::filesystem::path& path, std::vector<uint8_t>& out) {
  out.clear();
  if (path.empty()) return false;
  std::string vpath;
  if (const auto* vfs = resolve_vfs_audio_path(path, vpath)) {
    return !vpath.empty() && vfs->read_file(vpath, out, nullptr) && !out.empty();
  }
  if (is_vfs_audio_path(path)) return false;
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  return !out.empty();
}

std::string io_read_text(const std::filesystem::path& path) {
  if (path.empty()) return {};
  std::string vpath;
  if (const auto* vfs = resolve_vfs_audio_path(path, vpath)) {
    std::vector<uint8_t> raw;
    if (vpath.empty() || !vfs->read_file(vpath, raw, nullptr) || raw.empty()) return {};
    return std::string(reinterpret_cast<const char*>(raw.data()), raw.size());
  }
  if (is_vfs_audio_path(path)) return {};
  std::ifstream f(path, std::ios::binary);
  if (!f) return {};
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

bool io_read_range(const std::filesystem::path& path, uint64_t offset, uint32_t bytes, std::vector<uint8_t>& out) {
  out.clear();
  if (path.empty() || bytes == 0u) return false;
  std::string vpath;
  if (const auto* vfs = resolve_vfs_audio_path(path, vpath)) {
    if (vpath.empty()) return false;
    if (vfs->read_file_range(vpath, offset, size_t(bytes), out, nullptr) && out.size() == size_t(bytes)) {
      return true;
    }
    std::vector<uint8_t> full;
    if (!vfs->read_file(vpath, full, nullptr)) return false;
    if (offset > full.size() || size_t(bytes) > full.size() - size_t(offset)) return false;
    out.assign(full.begin() + std::ptrdiff_t(offset), full.begin() + std::ptrdiff_t(offset + bytes));
    return true;
  }
  if (is_vfs_audio_path(path)) return false;
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  f.seekg(std::streamoff(offset), std::ios::beg);
  if (!f) return false;
  out.resize(bytes);
  return bool(f.read(reinterpret_cast<char*>(out.data()), std::streamsize(bytes)));
}

std::vector<std::string> io_list_files(const std::filesystem::path& root, std::string_view prefix) {
  std::string base_vpath;
  if (const auto* vfs = resolve_vfs_audio_path(root, base_vpath)) {
    const std::string full = base_vpath.empty() ? shift::vfs::normalize_vpath(prefix)
                                                : shift::vfs::normalize_vpath(base_vpath + "/" + std::string(prefix));
    return vfs->list_files(full);
  }
  return {};
}

std::vector<std::filesystem::path> io_list_dir(const std::filesystem::path& dir) {
  std::vector<std::filesystem::path> out;
  std::string rel;
  if (const auto* vfs = resolve_vfs_audio_path(dir, rel)) {
    // Reconstruct the mount root ("vfs://m<id>") from `dir` so returned paths remain mount-qualified.
    const std::string s = dir.generic_string();
    const size_t prefix_end = s.find('/', 6u);  // after "vfs://"
    const std::filesystem::path mount_root =
        (prefix_end == std::string::npos) ? std::filesystem::path(s) : std::filesystem::path(s.substr(0, prefix_end));
    for (const auto& vp : vfs->list_files(rel)) out.push_back(mount_root / std::filesystem::path(vp));
    return out;
  }
  std::error_code ec;
  if (std::filesystem::is_directory(dir, ec)) {
    for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
      if (e.is_regular_file(ec)) out.push_back(e.path());
    }
  }
  return out;
}

}  // namespace audio
