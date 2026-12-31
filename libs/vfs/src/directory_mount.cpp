// Lazy case-insensitive host directory mount for VirtualFileSystem.
// Avoids upfront recursive_directory_iterator walks (3,200+ FUSE syscalls on Android cold boot):
// direct path lookups resolve on demand with per-directory case-fold caching, while full
// indexing runs only when enumerating the entire mount root.
#include "shift/vfs/vfs.h"

#include <algorithm>
#include <cctype>
#include <fstream>

#include "shift/core/string_utils.h"
#include "shift/vfs/positioned_reader.h"

namespace shift::vfs {

namespace fs = std::filesystem;

namespace {

bool starts_with_prefix(std::string_view key, std::string_view prefix) {
  if (prefix.empty()) return true;
  if (key.size() < prefix.size()) return false;
  if (key.compare(0, prefix.size(), prefix) != 0) return false;
  return key.size() == prefix.size() || prefix.back() == '/' || key[prefix.size()] == '/';
}

std::string lower_ascii_str(std::string_view s) {
  return shift::core::lower_ascii(s);
}

}  // namespace

std::shared_ptr<DirectoryMount> DirectoryMount::open(const fs::path& root, std::string* error) {
  std::error_code ec;
  if (root.empty() || !fs::is_directory(root, ec)) {
    if (error) *error = "directory does not exist: " + root.string();
    return nullptr;
  }
  auto m = std::make_shared<DirectoryMount>();
  m->root_ = root;
  m->handle_pool_ = std::make_shared<PositionedFilePool>(64u);
  return m;
}

std::string DirectoryMount::describe() const {
  return "dir:" + root_.string();
}

void DirectoryMount::ensure_indexed() const {
  std::lock_guard<std::mutex> lk(index_mu_);
  if (indexed_) return;
  std::error_code ec;
  for (auto it = fs::recursive_directory_iterator(root_, fs::directory_options::skip_permission_denied, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    std::error_code fec;
    if (!it->is_regular_file(fec)) continue;
    const fs::path rel = fs::relative(it->path(), root_, fec);
    if (fec) continue;
    std::string key = normalize_vpath(rel.generic_string());
    if (key.empty()) continue;
    files_[key] = it->path();
  }
  sorted_keys_.reserve(files_.size());
  for (const auto& [k, _] : files_) sorted_keys_.push_back(k);
  std::sort(sorted_keys_.begin(), sorted_keys_.end());
  indexed_ = true;
}

std::optional<fs::path> DirectoryMount::resolve_dir(std::string_view normalized_dir) const {
  if (normalized_dir.empty()) return root_;
  fs::path cur = root_;
  std::string cur_key;
  size_t pos = 0u;
  while (pos < normalized_dir.size()) {
    const size_t slash = normalized_dir.find('/', pos);
    const std::string_view seg =
        (slash == std::string_view::npos) ? normalized_dir.substr(pos) : normalized_dir.substr(pos, slash - pos);
    pos = (slash == std::string_view::npos) ? normalized_dir.size() : (slash + 1u);
    if (seg.empty()) continue;

    fs::path direct = cur / fs::path(std::string(seg));
    std::error_code ec;
    if (fs::is_directory(direct, ec)) {
      cur = std::move(direct);
      if (!cur_key.empty()) cur_key.push_back('/');
      cur_key.append(seg);
      continue;
    }
    auto dit = dir_entries_cache_.find(cur_key);
    if (dit == dir_entries_cache_.end()) {
      std::unordered_map<std::string, fs::path> entries;
      std::error_code dec;
      for (auto it = fs::directory_iterator(cur, fs::directory_options::skip_permission_denied, dec);
           !dec && it != fs::directory_iterator(); it.increment(dec)) {
        entries.emplace(lower_ascii_str(it->path().filename().generic_string()), it->path());
      }
      dit = dir_entries_cache_.emplace(cur_key, std::move(entries)).first;
    }
    const auto eit = dit->second.find(std::string(seg));
    if (eit == dit->second.end() || !fs::is_directory(eit->second, ec)) return std::nullopt;
    cur = eit->second;
    if (!cur_key.empty()) cur_key.push_back('/');
    cur_key.append(seg);
  }
  return cur;
}

std::optional<fs::path> DirectoryMount::resolve_rel(std::string_view normalized_rel) const {
  if (normalized_rel.empty()) return std::nullopt;
  std::lock_guard<std::mutex> lk(index_mu_);
  if (indexed_) {
    const auto it = files_.find(std::string(normalized_rel));
    return (it != files_.end()) ? std::optional<fs::path>(it->second) : std::nullopt;
  }
  const std::string key(normalized_rel);
  if (const auto cit = resolve_cache_.find(key); cit != resolve_cache_.end()) return cit->second;

  // Fast path: direct stat against root_/rel (1 syscall on Windows or exact-case paths).
  std::error_code ec;
  fs::path direct = root_ / fs::path(key);
  if (fs::is_regular_file(direct, ec)) {
    resolve_cache_.emplace(key, direct);
    return direct;
  }

  // Case-insensitive fallback (Android/Linux): resolve parent directory + leaf via per-dir cache.
  const size_t last_slash = normalized_rel.rfind('/');
  const std::string_view dir_part =
      (last_slash == std::string_view::npos) ? std::string_view{} : normalized_rel.substr(0u, last_slash);
  const std::string_view leaf_part =
      (last_slash == std::string_view::npos) ? normalized_rel : normalized_rel.substr(last_slash + 1u);
  const auto parent = resolve_dir(dir_part);
  if (!parent.has_value()) {
    resolve_cache_.emplace(key, std::nullopt);
    return std::nullopt;
  }
  const std::string dir_key(dir_part);
  auto dit = dir_entries_cache_.find(dir_key);
  if (dit == dir_entries_cache_.end()) {
    std::unordered_map<std::string, fs::path> entries;
    std::error_code dec;
    for (auto it = fs::directory_iterator(*parent, fs::directory_options::skip_permission_denied, dec);
         !dec && it != fs::directory_iterator(); it.increment(dec)) {
      entries.emplace(lower_ascii_str(it->path().filename().generic_string()), it->path());
    }
    dit = dir_entries_cache_.emplace(dir_key, std::move(entries)).first;
  }
  const auto eit = dit->second.find(std::string(leaf_part));
  if (eit != dit->second.end() && fs::is_regular_file(eit->second, ec)) {
    resolve_cache_.emplace(key, eit->second);
    return eit->second;
  }
  resolve_cache_.emplace(key, std::nullopt);
  return std::nullopt;
}

size_t DirectoryMount::file_count() const {
  ensure_indexed();
  std::lock_guard<std::mutex> lk(index_mu_);
  return files_.size();
}

bool DirectoryMount::exists(std::string_view normalized_rel) const {
  return resolve_rel(normalized_rel).has_value();
}

bool DirectoryMount::read_file(std::string_view normalized_rel, std::vector<uint8_t>& out, std::string* error) const {
  const auto resolved = resolve_rel(normalized_rel);
  if (!resolved.has_value()) {
    if (error) *error = "not found in directory mount: " + std::string(normalized_rel);
    return false;
  }
  if (handle_pool_) {
    const auto reader = handle_pool_->get_or_open(*resolved, error);
    if (!reader) return false;
    const uint64_t sz = reader->file_size();
    out.resize(static_cast<size_t>(sz));
    if (sz == 0u) return true;
    if (!reader->read_at(0u, out.data(), static_cast<size_t>(sz))) {
      if (error) *error = "read failed: " + resolved->string();
      return false;
    }
    return true;
  }
  std::ifstream f(*resolved, std::ios::binary | std::ios::ate);
  if (!f) {
    if (error) *error = "cannot open file: " + resolved->string();
    return false;
  }
  const std::streamoff sz = f.tellg();
  if (sz < 0) {
    if (error) *error = "cannot stat file: " + resolved->string();
    return false;
  }
  out.resize(static_cast<size_t>(sz));
  if (sz == 0) return true;
  f.seekg(0, std::ios::beg);
  if (!f.read(reinterpret_cast<char*>(out.data()), sz)) {
    if (error) *error = "read failed: " + resolved->string();
    return false;
  }
  return true;
}

std::vector<std::string> DirectoryMount::list_files(std::string_view normalized_prefix) const {
  // Fast scoped listing for directory prefixes (e.g. "media/cars/") without indexing the entire disc.
  if (!normalized_prefix.empty()) {
    std::string_view dir_pref = normalized_prefix;
    while (!dir_pref.empty() && dir_pref.back() == '/') dir_pref.remove_suffix(1u);
    std::optional<fs::path> sub;
    {
      std::lock_guard<std::mutex> lk(index_mu_);
      if (!indexed_) sub = resolve_dir(dir_pref);
    }
    if (sub.has_value()) {
      std::vector<std::string> out;
      std::error_code ec;
      for (auto it = fs::recursive_directory_iterator(*sub, fs::directory_options::skip_permission_denied, ec);
           !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code fec;
        if (!it->is_regular_file(fec)) continue;
        const fs::path rel = fs::relative(it->path(), root_, fec);
        if (fec) continue;
        std::string key = normalize_vpath(rel.generic_string());
        if (!key.empty() && starts_with_prefix(key, normalized_prefix)) out.push_back(std::move(key));
      }
      std::sort(out.begin(), out.end());
      return out;
    }
  }
  ensure_indexed();
  std::lock_guard<std::mutex> lk(index_mu_);
  std::vector<std::string> out;
  for (const auto& k : sorted_keys_) {
    if (starts_with_prefix(k, normalized_prefix)) out.push_back(k);
  }
  return out;
}

std::optional<fs::path> DirectoryMount::host_path(std::string_view normalized_rel) const {
  return resolve_rel(normalized_rel);
}

std::optional<uint64_t> DirectoryMount::file_size(std::string_view normalized_rel) const {
  const auto resolved = resolve_rel(normalized_rel);
  if (!resolved.has_value()) return std::nullopt;
  std::error_code ec;
  const uint64_t sz = fs::file_size(*resolved, ec);
  if (ec) return std::nullopt;
  return sz;
}

bool DirectoryMount::read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length,
                                     std::vector<uint8_t>& out, std::string* error) const {
  const auto resolved = resolve_rel(normalized_rel);
  if (!resolved.has_value()) {
    if (error) *error = "not found in directory mount: " + std::string(normalized_rel);
    return false;
  }
  auto reader = handle_pool_ ? handle_pool_->get_or_open(*resolved, error) : nullptr;
  if (!reader) return false;
  if (offset > reader->file_size() || length > reader->file_size() - offset) {
    if (error) *error = "range out of bounds";
    return false;
  }
  out.resize(length);
  return length == 0u || reader->read_at(offset, out.data(), length);
}

}  // namespace shift::vfs
