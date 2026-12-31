// Background worker thread for non-blocking UI4 .xds VFS/ZIP reading and CPU block/RGBA8 decoding.
// Keeps SUBMISSION_WORKER free of LZX decompression and XDS untiling spikes during live gameplay.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "render/ui4_ff_vfont_gpu.h"

namespace shift::vfs {
class StreamingZipArchive;
class VirtualFileSystem;
}  // namespace shift::vfs

namespace carview {

struct Ui4DecodedXdsResult {
  std::string norm_path;
  std::vector<std::string> raw_aliases;
  bool ok = false;
  bool is_srgb = false;
  bool has_blocks = false;
  Ui4XdsBlocks blocks{};
  uint32_t width = 0u;
  uint32_t height = 0u;
  std::vector<uint8_t> rgba;
  size_t upload_bytes = 0u;
};

class Ui4XdsAsyncDecoder {
 public:
  Ui4XdsAsyncDecoder() = default;
  ~Ui4XdsAsyncDecoder();
  Ui4XdsAsyncDecoder(const Ui4XdsAsyncDecoder&) = delete;
  Ui4XdsAsyncDecoder& operator=(const Ui4XdsAsyncDecoder&) = delete;

  void start(const shift::vfs::VirtualFileSystem* vfs, Ui4AssetCodecs codecs, bool bc_supported);
  void stop();
  bool running() const;

  void enqueue(std::string_view norm_path, std::string_view raw_path);
  bool is_pending(std::string_view norm_path) const;
  void drain_completed(size_t max_count, size_t max_bytes, std::vector<Ui4DecodedXdsResult>& out);
  size_t pending_count() const;
  size_t completed_count() const;

 private:
  struct ZipMount {
    std::string mount_prefix;
    std::unique_ptr<shift::vfs::StreamingZipArchive> zip;
  };

  void worker_loop();
  void ensure_zips_opened(std::vector<ZipMount>& zips, bool& checked);
  bool read_from_zips(std::vector<ZipMount>& zips, bool& checked, std::string_view norm, std::vector<uint8_t>& out);
  Ui4DecodedXdsResult decode_one(const std::string& norm, std::vector<ZipMount>& zips, bool& checked);

  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  Ui4AssetCodecs codecs_{};
  bool bc_supported_ = false;

  mutable std::mutex mu_;
  std::condition_variable cv_;
  bool stop_requested_ = false;
  std::deque<std::string> queue_;
  std::unordered_set<std::string> pending_;
  std::unordered_map<std::string, std::vector<std::string>> pending_aliases_;
  std::deque<Ui4DecodedXdsResult> completed_;
  std::thread thread_;
};

}  // namespace carview
