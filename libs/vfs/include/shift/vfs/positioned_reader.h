// Lock-free positioned file reader and bounded handle pool for concurrent VFS I/O (Phase 4).
// Uses FILE_FLAG_OVERLAPPED + thread-local event on Windows and pread() on POSIX.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace shift::vfs {

class PositionedFileReader {
 public:
  PositionedFileReader() = default;
  ~PositionedFileReader();
  PositionedFileReader(const PositionedFileReader&) = delete;
  PositionedFileReader& operator=(const PositionedFileReader&) = delete;
  PositionedFileReader(PositionedFileReader&& other) noexcept;
  PositionedFileReader& operator=(PositionedFileReader&& other) noexcept;

  bool open(const std::filesystem::path& path, std::string* error = nullptr);
  void close();

  bool is_open() const { return file_size_ > 0 || handle_valid(); }
  uint64_t file_size() const { return file_size_; }

  // Thread-safe, lock-free positioned read. Does not mutate any shared file cursor.
  bool read_at(uint64_t offset, void* dst, size_t len) const;

 private:
  struct BlockCache;
  bool handle_valid() const;
  bool read_at_raw(uint64_t offset, void* dst, size_t len) const;

#if defined(_WIN32)
  void* win_handle_ = nullptr;
#else
  int fd_ = -1;
#endif
  uint64_t file_size_ = 0;
  mutable std::shared_ptr<BlockCache> block_cache_;
};

// Bounded LRU pool of open PositionedFileReader handles for DirectoryMount::read_file_range.
// Avoids per-read open/close churn while keeping open descriptor count strictly capped.
class PositionedFilePool {
 public:
  explicit PositionedFilePool(size_t max_handles = 16u) : max_handles_(max_handles > 0 ? max_handles : 1u) {}

  std::shared_ptr<const PositionedFileReader> get_or_open(const std::filesystem::path& path,
                                                          std::string* error = nullptr);
  void clear();
  size_t size() const;

 private:
  struct Entry {
    std::shared_ptr<PositionedFileReader> reader;
    std::list<std::string>::iterator lru_it;
  };

  size_t max_handles_ = 16u;
  mutable std::mutex mutex_;
  std::list<std::string> lru_;
  std::unordered_map<std::string, Entry> map_;
};

}  // namespace shift::vfs
