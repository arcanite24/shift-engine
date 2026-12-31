#include "shift/vfs/positioned_reader.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <utility>
#include <vector>

#include "shift/vfs/io_arbiter.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#endif

namespace shift::vfs {

struct PositionedFileReader::BlockCache {
  static constexpr size_t kBlockBytes = 256u << 10;
  static constexpr size_t kSlots = 16u;

  struct Slot {
    uint64_t block_index = UINT64_MAX;
    uint64_t stamp = 0u;
    size_t valid_len = 0u;
    std::vector<uint8_t> data;
  };

  std::mutex mu;
  std::array<Slot, kSlots> slots{};
  uint64_t tick = 0u;
};

PositionedFileReader::~PositionedFileReader() {
  close();
}

PositionedFileReader::PositionedFileReader(PositionedFileReader&& other) noexcept
#if defined(_WIN32)
    : win_handle_(std::exchange(other.win_handle_, nullptr)),
#else
    : fd_(std::exchange(other.fd_, -1)),
#endif
      file_size_(std::exchange(other.file_size_, 0u)),
      block_cache_(std::move(other.block_cache_)) {
}

PositionedFileReader& PositionedFileReader::operator=(PositionedFileReader&& other) noexcept {
  if (this == &other) return *this;
  close();
#if defined(_WIN32)
  win_handle_ = std::exchange(other.win_handle_, nullptr);
#else
  fd_ = std::exchange(other.fd_, -1);
#endif
  file_size_ = std::exchange(other.file_size_, 0u);
  block_cache_ = std::move(other.block_cache_);
  return *this;
}

bool PositionedFileReader::handle_valid() const {
#if defined(_WIN32)
  return win_handle_ != nullptr;
#else
  return fd_ >= 0;
#endif
}

void PositionedFileReader::close() {
#if defined(_WIN32)
  if (win_handle_) {
    CloseHandle(static_cast<HANDLE>(win_handle_));
    win_handle_ = nullptr;
  }
#else
  if (fd_ >= 0) {
    ::close(fd_);
    fd_ = -1;
  }
#endif
  file_size_ = 0;
  block_cache_.reset();
}

bool PositionedFileReader::open(const std::filesystem::path& path, std::string* error) {
  close();
#if defined(_WIN32)
  HANDLE fh =
      CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS | FILE_FLAG_OVERLAPPED, nullptr);
  if (fh == INVALID_HANDLE_VALUE) {
    if (error) *error = "cannot open file: " + path.string();
    return false;
  }
  LARGE_INTEGER li{};
  if (!GetFileSizeEx(fh, &li) || li.QuadPart < 0) {
    CloseHandle(fh);
    if (error) *error = "cannot query file size: " + path.string();
    return false;
  }
  win_handle_ = fh;
  file_size_ = static_cast<uint64_t>(li.QuadPart);
  if (file_size_ >= (512u << 10)) block_cache_ = std::make_shared<BlockCache>();
  return true;
#else
  const int fd = ::open(path.c_str(), O_RDONLY);
  if (fd < 0) {
    if (error) *error = "cannot open file: " + path.string();
    return false;
  }
  struct stat st{};
  if (::fstat(fd, &st) != 0 || st.st_size < 0) {
    ::close(fd);
    if (error) *error = "cannot stat file: " + path.string();
    return false;
  }
  fd_ = fd;
  file_size_ = static_cast<uint64_t>(st.st_size);
  if (file_size_ >= (512u << 10)) block_cache_ = std::make_shared<BlockCache>();
  return true;
#endif
}

bool PositionedFileReader::read_at(uint64_t offset, void* dst, size_t len) const {
  if (offset > file_size_ || len > file_size_ - offset) return false;
  if (len == 0u) return true;
  if (!dst || !handle_valid()) return false;

  const bool use_cache = block_cache_ && len <= BlockCache::kBlockBytes &&
                         (len <= (64u << 10) || StorageIoArbiter::instance().is_slow_storage());
  if (!use_cache) return read_at_raw(offset, dst, len);

  auto* out = static_cast<uint8_t*>(dst);
  size_t done = 0u;
  while (done < len) {
    const uint64_t cur = offset + done;
    const uint64_t bidx = cur / BlockCache::kBlockBytes;
    const size_t boff = static_cast<size_t>(cur % BlockCache::kBlockBytes);
    const size_t take = std::min(len - done, BlockCache::kBlockBytes - boff);

    bool hit = false;
    {
      std::lock_guard<std::mutex> lk(block_cache_->mu);
      for (auto& s : block_cache_->slots) {
        if (s.block_index == bidx && boff + take <= s.valid_len) {
          std::memcpy(out + done, s.data.data() + boff, take);
          s.stamp = ++block_cache_->tick;
          hit = true;
          break;
        }
      }
    }
    if (!hit) {
      const uint64_t blk_off = bidx * BlockCache::kBlockBytes;
      const size_t blk_len = static_cast<size_t>(std::min<uint64_t>(BlockCache::kBlockBytes, file_size_ - blk_off));
      std::vector<uint8_t> tmp(blk_len);
      if (!read_at_raw(blk_off, tmp.data(), blk_len)) return false;
      std::memcpy(out + done, tmp.data() + boff, take);
      std::lock_guard<std::mutex> lk(block_cache_->mu);
      size_t victim = 0u;
      for (size_t i = 0u; i < BlockCache::kSlots; ++i) {
        if (block_cache_->slots[i].block_index == bidx) {
          victim = i;
          break;
        }
        if (block_cache_->slots[i].stamp < block_cache_->slots[victim].stamp) victim = i;
      }
      auto& slot = block_cache_->slots[victim];
      slot.block_index = bidx;
      slot.stamp = ++block_cache_->tick;
      slot.valid_len = blk_len;
      slot.data = std::move(tmp);
    }
    done += take;
  }
  return true;
}

bool PositionedFileReader::read_at_raw(uint64_t offset, void* dst, size_t len) const {
  const bool sample_bw = len >= (64u << 10);
  const auto t0 = sample_bw ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
  auto* out = static_cast<uint8_t*>(dst);
#if defined(_WIN32)
  struct ThreadEvent {
    HANDLE h = nullptr;
    // Manual-reset event is required by GetOverlappedResult with FILE_FLAG_OVERLAPPED.
    ThreadEvent() : h(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {}
    ~ThreadEvent() {
      if (h) CloseHandle(h);
    }
  };
  thread_local ThreadEvent tl_ev;
  if (!tl_ev.h) return false;
  HANDLE fh = static_cast<HANDLE>(win_handle_);
  size_t done = 0;
  while (done < len) {
    ResetEvent(tl_ev.h);
    const uint64_t pos = offset + done;
    const DWORD chunk = static_cast<DWORD>(std::min<size_t>(len - done, 0x40000000u));
    OVERLAPPED ov{};
    ov.Offset = static_cast<DWORD>(pos & 0xFFFFFFFFull);
    ov.OffsetHigh = static_cast<DWORD>(pos >> 32);
    ov.hEvent = tl_ev.h;
    DWORD got = 0;
    if (!ReadFile(fh, out + done, chunk, &got, &ov)) {
      if (GetLastError() != ERROR_IO_PENDING) return false;
      if (!GetOverlappedResult(fh, &ov, &got, TRUE)) return false;
    }
    if (got == 0u) return false;
    done += static_cast<size_t>(got);
  }
  if (sample_bw) {
    const uint64_t ns = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
    StorageIoArbiter::instance().record_read_sample(len, ns);
  }
  return true;
#else
  size_t done = 0;
  while (done < len) {
    const ssize_t n = ::pread(fd_, out + done, len - done, static_cast<off_t>(offset + done));
    if (n < 0) {
      if (errno == EINTR) continue;
      return false;
    }
    if (n == 0) return false;
    done += static_cast<size_t>(n);
  }
  if (sample_bw) {
    const uint64_t ns = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
    StorageIoArbiter::instance().record_read_sample(len, ns);
  }
  return true;
#endif
}

std::shared_ptr<const PositionedFileReader> PositionedFilePool::get_or_open(const std::filesystem::path& path,
                                                                            std::string* error) {
  const std::string key = path.generic_string();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (auto it = map_.find(key); it != map_.end()) {
      lru_.splice(lru_.begin(), lru_, it->second.lru_it);
      return it->second.reader;
    }
  }
  auto reader = std::make_shared<PositionedFileReader>();
  if (!reader->open(path, error)) return nullptr;

  std::lock_guard<std::mutex> lock(mutex_);
  if (auto it = map_.find(key); it != map_.end()) {
    lru_.splice(lru_.begin(), lru_, it->second.lru_it);
    return it->second.reader;
  }
  while (map_.size() >= max_handles_ && !lru_.empty()) {
    const std::string victim = lru_.back();
    lru_.pop_back();
    map_.erase(victim);
  }
  lru_.push_front(key);
  map_.emplace(key, Entry{reader, lru_.begin()});
  return reader;
}

void PositionedFilePool::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  map_.clear();
  lru_.clear();
}

size_t PositionedFilePool::size() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return map_.size();
}

}  // namespace shift::vfs
