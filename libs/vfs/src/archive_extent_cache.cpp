#include "shift/vfs/archive_extent_cache.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <mutex>
#include <unordered_map>

#include "fh1data/archive.h"
#include "fh1data/inflate.h"
#include "fh1data/worker_pool.h"
#include "fh1data/xmem.h"
#include "shift/vfs/io_arbiter.h"
#include "shift/vfs/range_read_probe.h"
#include "shift/vfs/vfs.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace shift::vfs {

std::atomic<uint32_t>& foreground_io_counter() {
  static std::atomic<uint32_t> counter{0};
  return counter;
}

std::vector<CoalescedReadWindow> plan_coalesced_read_windows(std::span<const ResolvedExtent> sorted_extents,
                                                             size_t max_window_bytes, size_t max_gap_bytes,
                                                             double max_read_amplification) {
  std::vector<CoalescedReadWindow> windows;
  if (sorted_extents.empty()) return windows;
  const double amp_cap = std::max(1.0, max_read_amplification);

  for (const auto& ext : sorted_extents) {
    if (ext.size == 0u) continue;
    const uint64_t ext_end = ext.offset + ext.size;
    if (!windows.empty()) {
      auto& cur = windows.back();
      const uint64_t cur_end = cur.offset + cur.length;
      const uint64_t gap = (ext.offset > cur_end) ? (ext.offset - cur_end) : 0u;
      const uint64_t next_end = std::max(cur_end, ext_end);
      const uint64_t next_len = next_end - cur.offset;
      const uint64_t next_useful = cur.useful_bytes + ext.size;
      const bool fits_window = next_len <= max_window_bytes;
      const bool fits_gap = gap <= max_gap_bytes;
      const bool fits_amp = static_cast<double>(next_len) <= amp_cap * static_cast<double>(next_useful);
      if (fits_window && fits_gap && fits_amp) {
        cur.length = next_len;
        cur.useful_bytes = next_useful;
        cur.request_indices.push_back(ext.request_index);
        continue;
      }
    }
    CoalescedReadWindow w{};
    w.offset = ext.offset;
    w.length = ext.size;
    w.useful_bytes = ext.size;
    w.request_indices.push_back(ext.request_index);
    windows.push_back(std::move(w));
  }
  return windows;
}

ArchiveExtentCache::~ArchiveExtentCache() {
  stop_and_clear();
}

bool ArchiveExtentCache::start_warming(const VirtualFileSystem& vfs, std::string archive_vpath, uint64_t span_begin,
                                       uint64_t span_end, size_t budget_bytes) {
  stop_and_clear();
  if (span_end <= span_begin || budget_bytes < kChunkBytes) return false;
  const uint64_t raw_span = span_end - span_begin;
  const uint64_t clamped_len = std::min<uint64_t>(raw_span, static_cast<uint64_t>(budget_bytes));
  const uint64_t effective_end = span_begin + clamped_len;
  const size_t num_chunks = static_cast<size_t>((clamped_len + kChunkBytes - 1u) / kChunkBytes);
  {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    span_begin_ = span_begin;
    span_end_ = effective_end;
    target_bytes_ = clamped_len;
    chunks_.assign(num_chunks, nullptr);
  }
  resident_bytes_.store(0u, std::memory_order_release);
  stop_.store(false, std::memory_order_release);
  complete_.store(false, std::memory_order_release);
  active_.store(true, std::memory_order_release);
  worker_ = std::thread(&ArchiveExtentCache::worker_loop, this, &vfs, std::move(archive_vpath));
  return true;
}

void ArchiveExtentCache::stop_and_clear() {
  stop_.store(true, std::memory_order_release);
  if (worker_.joinable()) worker_.join();
  active_.store(false, std::memory_order_release);
  complete_.store(false, std::memory_order_release);
  std::unique_lock<std::shared_mutex> lock(mutex_);
  chunks_.clear();
  span_begin_ = 0;
  span_end_ = 0;
  target_bytes_ = 0;
  resident_bytes_.store(0u, std::memory_order_release);
}

void ArchiveExtentCache::worker_loop(const VirtualFileSystem* vfs, std::string archive_vpath) {
#if defined(_WIN32)
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#endif
  uint64_t begin = 0;
  uint64_t end = 0;
  size_t num_chunks = 0;
  {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    begin = span_begin_;
    end = span_end_;
    num_chunks = chunks_.size();
  }
  for (size_t idx = 0; idx < num_chunks && !stop_.load(std::memory_order_acquire); ++idx) {
    while (foreground_io_counter().load(std::memory_order_acquire) > 0u && !stop_.load(std::memory_order_acquire)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    if (stop_.load(std::memory_order_acquire)) break;
    const uint64_t chunk_off = begin + static_cast<uint64_t>(idx) * kChunkBytes;
    const size_t chunk_len = static_cast<size_t>(std::min<uint64_t>(kChunkBytes, end - chunk_off));
    auto buf = std::make_shared<std::vector<uint8_t>>();
    bool read_ok = false;
    {
      StorageIoArbiter::ScopedReadSlot io_slot(IoPriority::kLow);
      read_ok = vfs->read_file_range(archive_vpath, chunk_off, chunk_len, *buf, nullptr) && buf->size() == chunk_len;
    }
    if (!read_ok) {
      break;
    }
    {
      std::unique_lock<std::shared_mutex> lock(mutex_);
      if (stop_.load(std::memory_order_acquire) || idx >= chunks_.size()) break;
      chunks_[idx] = std::move(buf);
    }
    resident_bytes_.fetch_add(chunk_len, std::memory_order_relaxed);
  }
  if (!stop_.load(std::memory_order_acquire) && resident_bytes_.load(std::memory_order_relaxed) >= (end - begin)) {
    complete_.store(true, std::memory_order_release);
  }
  active_.store(false, std::memory_order_release);
}

bool ArchiveExtentCache::try_read_range(uint64_t offset, size_t length, std::vector<uint8_t>& out) const {
  if (length == 0u) {
    out.clear();
    return true;
  }
  std::shared_lock<std::shared_mutex> lock(mutex_);
  if (chunks_.empty() || offset < span_begin_ || offset + length > span_end_) {
    misses_.fetch_add(1u, std::memory_order_relaxed);
    return false;
  }
  const uint64_t rel = offset - span_begin_;
  const size_t first_idx = static_cast<size_t>(rel / kChunkBytes);
  const size_t last_idx = static_cast<size_t>((rel + length - 1u) / kChunkBytes);
  if (last_idx >= chunks_.size()) {
    misses_.fetch_add(1u, std::memory_order_relaxed);
    return false;
  }
  for (size_t idx = first_idx; idx <= last_idx; ++idx) {
    if (!chunks_[idx]) {
      misses_.fetch_add(1u, std::memory_order_relaxed);
      return false;
    }
  }
  out.resize(length);
  size_t copied = 0;
  uint64_t cur = rel;
  for (size_t idx = first_idx; idx <= last_idx; ++idx) {
    const size_t in_chunk = static_cast<size_t>(cur - static_cast<uint64_t>(idx) * kChunkBytes);
    const size_t take = std::min<size_t>(length - copied, chunks_[idx]->size() - in_chunk);
    std::memcpy(out.data() + copied, chunks_[idx]->data() + in_chunk, take);
    copied += take;
    cur += take;
  }
  hits_.fetch_add(1u, std::memory_order_relaxed);
  return true;
}

ExtentCacheStats ArchiveExtentCache::stats() const {
  std::shared_lock<std::shared_mutex> lock(mutex_);
  ExtentCacheStats s{};
  s.span_begin = span_begin_;
  s.span_end = span_end_;
  s.resident_bytes = resident_bytes_.load(std::memory_order_relaxed);
  s.target_bytes = target_bytes_;
  s.hits = hits_.load(std::memory_order_relaxed);
  s.misses = misses_.load(std::memory_order_relaxed);
  s.active = active_.load(std::memory_order_relaxed);
  s.complete = complete_.load(std::memory_order_relaxed);
  return s;
}

namespace {

bool decompress_zip_payload(const StreamingZipArchive::Entry& e, std::span<const uint8_t> comp,
                            std::vector<uint8_t>& out, std::string* error) {
  if (e.method == 0) {
    out.assign(comp.begin(), comp.end());
  } else if (e.method == 8) {
    auto dec = fh1::inflate_raw(comp, static_cast<size_t>(e.uncompressed_size));
    if (!dec) {
      if (error) *error = "streaming zip deflate failed";
      return false;
    }
    out = std::move(*dec);
  } else if (e.method == 21) {
    // Contract: xmem_decompress validates expected_crc internally on all non-nullopt returns.
    auto dec = fh1::xmem_decompress(comp, static_cast<size_t>(e.uncompressed_size), e.crc32);
    if (!dec) {
      if (error) *error = "streaming zip xmem lzx failed";
      return false;
    }
    out = std::move(*dec);
    return true;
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

}  // namespace

std::pair<uint64_t, uint64_t> StreamingZipArchive::resolved_selected_span() const {
  if (entries_.empty()) return {0u, 0u};
  uint64_t lo = UINT64_MAX;
  uint64_t hi = 0u;
  for (const auto& [_, e] : entries_) {
    if (!e.has_payload_offset_1123) continue;
    const uint64_t end = e.payload_offset_1123 + e.compressed_size;
    if (end > archive_size_) continue;
    lo = std::min(lo, e.payload_offset_1123);
    hi = std::max(hi, end);
  }
  return (lo < hi) ? std::pair<uint64_t, uint64_t>{lo, hi} : std::pair<uint64_t, uint64_t>{0u, 0u};
}

bool StreamingZipArchive::start_extent_warming(size_t budget_bytes) {
  if (!vfs_ || entries_.empty() || budget_bytes < ArchiveExtentCache::kChunkBytes) return false;
  const auto [lo, hi] = resolved_selected_span();
  if (hi <= lo) return false;
  if (!extent_cache_) extent_cache_ = std::make_shared<ArchiveExtentCache>();
  return extent_cache_->start_warming(*vfs_, archive_vpath_, lo, hi, budget_bytes);
}

void StreamingZipArchive::stop_extent_warming() {
  if (extent_cache_) extent_cache_->stop_and_clear();
}

ExtentCacheStats StreamingZipArchive::extent_cache_stats() const {
  return extent_cache_ ? extent_cache_->stats() : ExtentCacheStats{};
}

struct StreamingZipArchive::PayloadOffsetCache {
  std::mutex mutex;
  std::unordered_map<std::string, uint64_t> offsets;
};

void StreamingZipArchive::reset_payload_offset_cache() {
  payload_cache_ = std::make_shared<PayloadOffsetCache>();
}

bool StreamingZipArchive::resolve_entry_payload_offset(const std::string& key, const Entry& e, uint64_t& out_offset,
                                                       std::string* error) const {
  if (e.has_payload_offset_1123) {
    out_offset = e.payload_offset_1123;
    return true;
  }
  if (payload_cache_) {
    std::lock_guard<std::mutex> lock(payload_cache_->mutex);
    if (const auto it = payload_cache_->offsets.find(key); it != payload_cache_->offsets.end()) {
      out_offset = it->second;
      return true;
    }
  }
  std::vector<uint8_t> lhdr;
  if (!vfs_->read_file_range(archive_vpath_, e.local_header_offset, 30u, lhdr, error) || lhdr.size() != 30u ||
      lhdr[0] != 0x50 || lhdr[1] != 0x4B || lhdr[2] != 0x03 || lhdr[3] != 0x04) {
    if (error) *error = "streaming zip: invalid local header";
    return false;
  }
  const uint16_t l_name = static_cast<uint16_t>(uint16_t(lhdr[26]) | (uint16_t(lhdr[27]) << 8));
  const uint16_t l_extra = static_cast<uint16_t>(uint16_t(lhdr[28]) | (uint16_t(lhdr[29]) << 8));
  out_offset = e.local_header_offset + 30u + l_name + l_extra;
  if (payload_cache_) {
    std::lock_guard<std::mutex> lock(payload_cache_->mutex);
    payload_cache_->offsets.emplace(key, out_offset);
  }
  return true;
}

size_t StreamingZipArchive::read_members_batched(std::span<const std::string_view> member_names,
                                                 std::vector<std::vector<uint8_t>>& out_buffers,
                                                 std::vector<uint8_t>& out_ok, size_t max_window_bytes,
                                                 double max_read_amplification) const {
  out_buffers.assign(member_names.size(), {});
  out_ok.assign(member_names.size(), 0u);
  if (!vfs_ || member_names.empty()) return 0u;
  ForegroundIoGuard fg;

  struct Item {
    const Entry* entry = nullptr;
    uint64_t payload_off = 0;
  };
  std::vector<Item> items(member_names.size());
  std::vector<ResolvedExtent> to_fetch;
  to_fetch.reserve(member_names.size());
  size_t ok_count = 0u;

  for (size_t i = 0; i < member_names.size(); ++i) {
    const std::string key = normalize_vpath(member_names[i]);
    const auto it = entries_.find(key);
    if (it == entries_.end()) continue;
    const Entry& e = it->second;
    uint64_t payload_off = 0;
    if (!resolve_entry_payload_offset(key, e, payload_off, nullptr) ||
        payload_off + e.compressed_size > archive_size_) {
      continue;
    }
    if (extent_cache_) {
      std::vector<uint8_t> comp;
      if (extent_cache_->try_read_range(payload_off, static_cast<size_t>(e.compressed_size), comp)) {
        if (decompress_zip_payload(e, comp, out_buffers[i], nullptr)) out_ok[i] = 1u, ++ok_count;
        continue;
      }
    }
    items[i] = {&e, payload_off};
    to_fetch.push_back({payload_off, e.compressed_size, i});
  }

  std::sort(to_fetch.begin(), to_fetch.end(), [](const ResolvedExtent& a, const ResolvedExtent& b) {
    return a.offset != b.offset ? (a.offset < b.offset) : (a.size < b.size);
  });
  const bool slow_io = StorageIoArbiter::instance().is_slow_storage();
  const size_t eff_window = slow_io ? std::max<size_t>(max_window_bytes, 4u << 20) : max_window_bytes;
  const size_t eff_gap = slow_io ? (512u << 10) : (256u << 10);
  const auto windows = plan_coalesced_read_windows(to_fetch, eff_window, eff_gap, max_read_amplification);

  std::atomic<size_t> batch_ok{0u};
  auto* io_acc = RangeReadProbe::current_accumulator();
  if (slow_io) {
    // Stream coalesced 4 MiB windows sequentially on queue-depth-1 mobile/SD storage to avoid seek
    // thrashing, while fanning out LZX/inflate decompression across CPU cores per window.
    std::vector<uint8_t> win_buf;
    for (const auto& w : windows) {
      bool ok_win = false;
      {
        StorageIoArbiter::ScopedReadSlot io_slot(IoPriority::kHigh);
        ok_win = vfs_->read_file_range(archive_vpath_, w.offset, static_cast<size_t>(w.length), win_buf, nullptr) &&
                 win_buf.size() >= w.length;
      }
      if (!ok_win) continue;
      fh1::parallel_for(w.request_indices.size(), [&](size_t ri) {
        const size_t idx = w.request_indices[ri];
        const auto& item = items[idx];
        if (!item.entry) return;
        const uint64_t rel = item.payload_off - w.offset;
        if (rel + item.entry->compressed_size > win_buf.size()) return;
        const std::span<const uint8_t> comp(win_buf.data() + rel, static_cast<size_t>(item.entry->compressed_size));
        if (decompress_zip_payload(*item.entry, comp, out_buffers[idx], nullptr)) {
          out_ok[idx] = 1u;
          batch_ok.fetch_add(1u, std::memory_order_relaxed);
        }
      });
    }
  } else {
    fh1::parallel_for(windows.size(), [&, io_acc](size_t wi) {
      RangeReadProbe probe(io_acc);
      const auto& w = windows[wi];
      std::vector<uint8_t> win_buf;
      if (!vfs_->read_file_range(archive_vpath_, w.offset, static_cast<size_t>(w.length), win_buf, nullptr) ||
          win_buf.size() < w.length) {
        return;
      }
      for (size_t idx : w.request_indices) {
        const auto& item = items[idx];
        if (!item.entry) continue;
        const uint64_t rel = item.payload_off - w.offset;
        if (rel + item.entry->compressed_size > win_buf.size()) continue;
        const std::span<const uint8_t> comp(win_buf.data() + rel, static_cast<size_t>(item.entry->compressed_size));
        if (decompress_zip_payload(*item.entry, comp, out_buffers[idx], nullptr)) {
          out_ok[idx] = 1u;
          batch_ok.fetch_add(1u, std::memory_order_relaxed);
        }
      }
    });
  }
  return ok_count + batch_ok.load(std::memory_order_relaxed);
}

}  // namespace shift::vfs
