// Layered, case-insensitive Virtual File System for multi-game mounting (ARCH-05).
//
// Mount priority order (higher wins):
//   Base Disc (10) < Install Disc 2 (20) < Title Update (30) < DLC (40) < User Mod (50)
// Within a layer, higher `sub_priority` wins (e.g., DLC *_pri_65 > *_pri_50);
// ties break in favor of the most recently mounted source.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace shift::vfs {

class ArchiveExtentCache;
struct ExtentCacheStats;
class PositionedFilePool;

enum class MountLayer : uint8_t {
  kBaseDisc = 10,
  kInstallDisc2 = 20,
  kTitleUpdate = 30,
  kDlc = 40,
  kUserMod = 50,
};

struct MountPriority {
  static constexpr int32_t kDisc2 = static_cast<int32_t>(MountLayer::kInstallDisc2);

  MountLayer layer = MountLayer::kBaseDisc;
  int32_t sub_priority = 0;
  uint32_t order = 0;  // auto-assigned monotonically by VirtualFileSystem::mount

  bool operator<(const MountPriority& o) const {
    if (layer != o.layer) return static_cast<uint8_t>(layer) < static_cast<uint8_t>(o.layer);
    if (sub_priority != o.sub_priority) return sub_priority < o.sub_priority;
    return order < o.order;
  }
};

struct MountOrigin {
  MountLayer layer = MountLayer::kBaseDisc;
  int32_t sub_priority = 0;
  std::string mount_name;
  std::string resolved_path;
};

// Normalizes a virtual path: '\' -> '/', strips leading/trailing '/', collapses
// duplicate slashes and '.', rejects '..' traversal, lowercases ASCII.
std::string normalize_vpath(std::string_view raw);

class IMountSource {
 public:
  virtual ~IMountSource() = default;

  virtual std::string describe() const = 0;
  virtual bool exists(std::string_view normalized_rel) const = 0;
  virtual bool read_file(std::string_view normalized_rel, std::vector<uint8_t>& out,
                         std::string* error = nullptr) const = 0;
  virtual std::vector<std::string> list_files(std::string_view normalized_prefix) const = 0;

  // Optional fast path: if this file exists directly on the host filesystem,
  // returns its physical path so large archives can stream via Archive::open_shared.
  virtual std::optional<std::filesystem::path> host_path(std::string_view /*normalized_rel*/) const {
    return std::nullopt;
  }

  // Random-access byte range support for multi-GB nested ZIPs (e.g. FH2 Anthem/bin.zip inside XGD3 ISO).
  virtual std::optional<uint64_t> file_size(std::string_view /*normalized_rel*/) const { return std::nullopt; }
  virtual bool read_file_range(std::string_view /*normalized_rel*/, uint64_t /*offset*/, size_t /*length*/,
                               std::vector<uint8_t>& /*out*/, std::string* /*error*/ = nullptr) const {
    return false;
  }
};

// Mounts a host directory recursively with a case-insensitive path index.
class DirectoryMount final : public IMountSource {
 public:
  static std::shared_ptr<DirectoryMount> open(const std::filesystem::path& root, std::string* error = nullptr);

  std::string describe() const override;
  bool exists(std::string_view normalized_rel) const override;
  bool read_file(std::string_view normalized_rel, std::vector<uint8_t>& out,
                 std::string* error = nullptr) const override;
  std::vector<std::string> list_files(std::string_view normalized_prefix) const override;
  std::optional<std::filesystem::path> host_path(std::string_view normalized_rel) const override;
  std::optional<uint64_t> file_size(std::string_view normalized_rel) const override;
  bool read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length, std::vector<uint8_t>& out,
                       std::string* error = nullptr) const override;

  const std::filesystem::path& root() const { return root_; }
  size_t file_count() const;

 private:
  void ensure_indexed() const;
  std::optional<std::filesystem::path> resolve_rel(std::string_view normalized_rel) const;
  std::optional<std::filesystem::path> resolve_dir(std::string_view normalized_dir) const;

  std::filesystem::path root_;
  mutable std::mutex index_mu_;
  mutable bool indexed_ = false;
  mutable std::unordered_map<std::string, std::filesystem::path> files_;
  mutable std::unordered_map<std::string, std::optional<std::filesystem::path>> resolve_cache_;
  mutable std::unordered_map<std::string, std::unordered_map<std::string, std::filesystem::path>> dir_entries_cache_;
  mutable std::vector<std::string> sorted_keys_;
  std::shared_ptr<PositionedFilePool> handle_pool_;
};

// Mounts a ForzaTech ZIP/LZX archive (methods 0, 8, 21) via fh1::Archive::open_shared.
class ZipArchiveMount final : public IMountSource {
 public:
  static std::shared_ptr<ZipArchiveMount> open(const std::filesystem::path& zip_path, std::string* error = nullptr);

  std::string describe() const override;
  bool exists(std::string_view normalized_rel) const override;
  bool read_file(std::string_view normalized_rel, std::vector<uint8_t>& out,
                 std::string* error = nullptr) const override;
  std::vector<std::string> list_files(std::string_view normalized_prefix) const override;

  size_t member_count() const { return sorted_keys_.size(); }

 private:
  struct Impl;
  std::shared_ptr<Impl> impl_;
  std::vector<std::string> sorted_keys_;
};

// Mounts an Xbox 360 GDFX / XISO disc image directly (zero extraction).
class XisoMount final : public IMountSource {
 public:
  static std::shared_ptr<XisoMount> open(const std::filesystem::path& iso_path, std::string* error = nullptr);

  std::string describe() const override;
  bool exists(std::string_view normalized_rel) const override;
  bool read_file(std::string_view normalized_rel, std::vector<uint8_t>& out,
                 std::string* error = nullptr) const override;
  std::vector<std::string> list_files(std::string_view normalized_prefix) const override;
  std::optional<uint64_t> file_size(std::string_view normalized_rel) const override;
  bool read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length, std::vector<uint8_t>& out,
                       std::string* error = nullptr) const override;

  uint64_t partition_offset() const;
  std::string format_label() const;
  size_t file_count() const { return sorted_keys_.size(); }

 private:
  struct Impl;
  std::shared_ptr<Impl> impl_;
  std::vector<std::string> sorted_keys_;
};

// Read-only Xbox 360 STFS (CON / LIVE / PIRS) package mount (FM3-04).
// Supports zero-extraction random-access streaming from host files, in-memory byte
// buffers, or nested inside another IMountSource (such as a Disc 2 XisoMount).
class StfsMount final : public IMountSource {
 public:
  static std::shared_ptr<StfsMount> open(const std::filesystem::path& stfs_path, std::string* error = nullptr);
  static std::shared_ptr<StfsMount> open_buffer(std::shared_ptr<const std::vector<uint8_t>> buffer,
                                                std::string label = "stfs_buffer", std::string* error = nullptr);
  static std::shared_ptr<StfsMount> open_from_source(std::shared_ptr<const IMountSource> parent,
                                                     std::string parent_rel_path, std::string* error = nullptr);

  std::string describe() const override;
  bool exists(std::string_view normalized_rel) const override;
  bool read_file(std::string_view normalized_rel, std::vector<uint8_t>& out,
                 std::string* error = nullptr) const override;
  std::vector<std::string> list_files(std::string_view normalized_prefix) const override;
  std::optional<uint64_t> file_size(std::string_view normalized_rel) const override;
  bool read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length, std::vector<uint8_t>& out,
                       std::string* error = nullptr) const override;

  std::string magic() const;
  uint32_t title_id() const;
  uint32_t content_type() const;
  std::string display_name() const;
  size_t file_count() const { return sorted_keys_.size(); }

 private:
  struct Impl;
  std::shared_ptr<Impl> impl_;
  std::vector<std::string> sorted_keys_;
};

// Random-access ForzaTech ZIP/LZX (methods 0, 8, 21) mount backed by any IMountSource
// (e.g. DLC / Disc 2 *_pri_*.zip archives inside an StfsMount or XisoMount).
class NestedZipMount final : public IMountSource {
 public:
  static std::shared_ptr<NestedZipMount> open(std::shared_ptr<const IMountSource> parent,
                                              std::string archive_rel_path, std::string* error = nullptr);

  std::string describe() const override;
  bool exists(std::string_view normalized_rel) const override;
  bool read_file(std::string_view normalized_rel, std::vector<uint8_t>& out,
                 std::string* error = nullptr) const override;
  std::vector<std::string> list_files(std::string_view normalized_prefix) const override;
  std::optional<uint64_t> file_size(std::string_view normalized_rel) const override;
  bool read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length, std::vector<uint8_t>& out,
                       std::string* error = nullptr) const override;

  size_t member_count() const { return sorted_keys_.size(); }

 private:
  struct Impl;
  std::shared_ptr<Impl> impl_;
  std::vector<std::string> sorted_keys_;
};

// In-memory mount (used for synthetic tests and runtime virtual overlays).
class MemoryMount final : public IMountSource {
 public:
  explicit MemoryMount(std::string label = "memory");

  void add_file(std::string_view vpath, std::vector<uint8_t> bytes);
  void add_text(std::string_view vpath, std::string_view text);

  std::string describe() const override { return label_; }
  bool exists(std::string_view normalized_rel) const override;
  bool read_file(std::string_view normalized_rel, std::vector<uint8_t>& out,
                 std::string* error = nullptr) const override;
  std::vector<std::string> list_files(std::string_view normalized_prefix) const override;
  std::optional<uint64_t> file_size(std::string_view normalized_rel) const override;
  bool read_file_range(std::string_view normalized_rel, uint64_t offset, size_t length, std::vector<uint8_t>& out,
                       std::string* error = nullptr) const override;

 private:
  std::string label_;
  mutable std::shared_mutex mutex_;
  std::unordered_map<std::string, std::vector<uint8_t>> files_;
};

// Thread-safe priority-ordered Virtual File System.
class VirtualFileSystem {
 public:
  // Mounts `source` at optional virtual `prefix` (e.g. "media" or "").
  void mount(std::shared_ptr<IMountSource> source, MountLayer layer, int32_t sub_priority = 0,
             std::string_view prefix = {});

  void unmount_layer(MountLayer layer);
  void clear();
  size_t mount_count() const;

  bool exists(std::string_view vpath) const;
  bool read_file(std::string_view vpath, std::vector<uint8_t>& out, std::string* error = nullptr) const;
  std::optional<uint64_t> file_size(std::string_view vpath) const;
  bool read_file_range(std::string_view vpath, uint64_t offset, size_t length, std::vector<uint8_t>& out,
                       std::string* error = nullptr) const;
  std::optional<MountOrigin> resolve_origin(std::string_view vpath) const;
  // Inspection only. Preserve lookup order, including shadowed mounts for this exact key.
  std::vector<MountOrigin> resolve_candidates(std::string_view vpath) const {
    const std::string key = normalize_vpath(vpath);
    std::vector<MountOrigin> result;
    if (key.empty()) return result;
    std::shared_lock lock(mutex_);
    std::string rel;
    for (const auto& m : mounts_) {
      if (strip_prefix(key, m.prefix, rel) && m.source->exists(rel))
        result.push_back({m.priority.layer, m.priority.sub_priority, m.source->describe(), rel});
    }
    return result;
  }
  std::optional<std::filesystem::path> resolve_host_path(std::string_view vpath) const;

  // Reads a member inside a ZIP/LZX archive located at `archive_vpath` (works
  // seamlessly for host-backed, XISO-backed, and in-memory ZIP archives).
  bool read_nested_member(std::string_view archive_vpath, std::string_view member_name, std::vector<uint8_t>& out,
                          std::string* error = nullptr) const;

  // Returns deduplicated, sorted normalized virtual paths matching `prefix`.
  std::vector<std::string> list_files(std::string_view prefix = {}) const;

 private:
  struct Entry {
    std::shared_ptr<IMountSource> source;
    MountPriority priority;
    std::string prefix;  // normalized, empty or no leading/trailing '/'
  };

  static bool strip_prefix(std::string_view full, std::string_view prefix, std::string& rel);

  mutable std::shared_mutex mutex_;
  std::vector<Entry> mounts_;  // kept sorted descending by priority
  uint32_t next_order_ = 1;
};

struct ZipMemberInfo {
  std::string name;
  uint16_t method = 0;
  uint32_t compressed_size = 0;
  uint32_t uncompressed_size = 0;
};

// Utility: lists all members in an in-memory ZIP buffer.
bool list_zip_members_from_bytes(std::span<const uint8_t> zip_bytes, std::vector<ZipMemberInfo>& out,
                                 std::string* error = nullptr);

// Utility: reads one member (method 0, 8, or 21) from an in-memory ZIP buffer.
bool read_zip_member_from_bytes(std::span<const uint8_t> zip_bytes, std::string_view member_name,
                                std::vector<uint8_t>& out, std::string* error = nullptr);

// Random-access ZIP/LZX reader over any VFS file (including multi-GB archives like
// FH2 media/tracks/Anthem/bin.zip inside an 8.7 GB XGD3 XISO) without buffering the
// whole archive in RAM (FH2-10 / FH2-13).
class StreamingZipArchive {
 public:
  struct Entry {
    uint64_t local_header_offset = 0;
    uint64_t payload_offset_1123 = 0;
    bool has_payload_offset_1123 = false;
    uint64_t compressed_size = 0;
    uint64_t uncompressed_size = 0;
    uint32_t crc32 = 0;
    uint16_t method = 0;
  };

  bool open(const VirtualFileSystem& vfs, std::string_view archive_vpath, std::string* error = nullptr);
  bool is_open() const { return vfs_ != nullptr && !entries_.empty(); }
  size_t member_count() const { return entries_.size(); }
  bool has_member(std::string_view member_name) const;
  std::optional<Entry> member_info(std::string_view member_name) const {
    const auto it = entries_.find(normalize_vpath(member_name));
    if (it == entries_.end()) return std::nullopt;
    return it->second;
  }
  bool read_member(std::string_view member_name, std::vector<uint8_t>& out, std::string* error = nullptr) const;
  bool resolve_entry_payload_offset(const std::string& key, const Entry& e, uint64_t& out_offset,
                                    std::string* error = nullptr) const;
  size_t read_members_batched(std::span<const std::string_view> member_names,
                              std::vector<std::vector<uint8_t>>& out_buffers, std::vector<uint8_t>& out_ok,
                              size_t max_window_bytes = 2u << 20, double max_read_amplification = 2.0) const;
  std::pair<uint64_t, uint64_t> resolved_selected_span() const;
  bool start_extent_warming(size_t budget_bytes);
  void stop_extent_warming();
  ExtentCacheStats extent_cache_stats() const;
  std::vector<std::string> list_members() const;
  std::vector<std::string> list_members_with_suffix(std::string_view suffix) const;
  bool find_by_basename(std::string_view basename, std::string& out_member) const;

 private:
  const VirtualFileSystem* vfs_ = nullptr;
  std::string archive_vpath_;
  uint64_t archive_size_ = 0;
  std::unordered_map<std::string, Entry> entries_;
  std::vector<std::string> ordered_members_;
  std::unordered_map<std::string, std::string> basename_index_;
  struct PayloadOffsetCache;
  void reset_payload_offset_cache();
  std::shared_ptr<ArchiveExtentCache> extent_cache_;
  mutable std::shared_ptr<PayloadOffsetCache> payload_cache_;
};

// Mounts an Xbox 360 Content Install Disc 2 directory, standalone STFS package, or
// XISO disc image into `vfs` at MountLayer::kInstallDisc2. Recursively discovers and
// mounts CON/LIVE/PIRS STFS packages (plus nested DLCZips/*.zip & zipmount.xml overlays)
// and loose files when present.
bool mount_disc2_stfs_directory_or_iso(VirtualFileSystem& vfs, const std::filesystem::path& disc2_path,
                                       int priority = 0, size_t* out_packages_mounted = nullptr,
                                       std::string* error = nullptr, uint32_t expected_title_id = 0u);

const char* to_string(MountLayer layer);

}  // namespace shift::vfs
