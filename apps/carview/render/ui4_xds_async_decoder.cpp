// Background worker thread for non-blocking UI4 .xds VFS/ZIP reading and CPU block/RGBA8 decoding.
#include "render/ui4_xds_async_decoder.h"

#include <algorithm>
#include <array>
#include <utility>
#ifdef __ANDROID__
#include <sys/resource.h>
#endif

#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace carview {

Ui4XdsAsyncDecoder::~Ui4XdsAsyncDecoder() {
  stop();
}

void Ui4XdsAsyncDecoder::start(const shift::vfs::VirtualFileSystem* vfs, Ui4AssetCodecs codecs, bool bc_supported) {
  stop();
  if (!vfs) return;
  vfs_ = vfs;
  codecs_ = std::move(codecs);
  bc_supported_ = bc_supported;
  stop_requested_ = false;
  thread_ = std::thread(&Ui4XdsAsyncDecoder::worker_loop, this);
}

void Ui4XdsAsyncDecoder::stop() {
  {
    std::lock_guard<std::mutex> lk(mu_);
    stop_requested_ = true;
  }
  cv_.notify_all();
  if (thread_.joinable()) thread_.join();
  std::lock_guard<std::mutex> lk(mu_);
  queue_.clear();
  pending_.clear();
  pending_aliases_.clear();
  completed_.clear();
  vfs_ = nullptr;
  stop_requested_ = false;
}

bool Ui4XdsAsyncDecoder::running() const {
  return thread_.joinable();
}

void Ui4XdsAsyncDecoder::enqueue(std::string_view norm_path, std::string_view raw_path) {
  if (norm_path.empty()) return;
  std::lock_guard<std::mutex> lk(mu_);
  if (stop_requested_ || !vfs_) return;
  const std::string norm(norm_path);
  if (!raw_path.empty()) {
    auto& aliases = pending_aliases_[norm];
    if (std::find(aliases.begin(), aliases.end(), raw_path) == aliases.end()) {
      aliases.emplace_back(raw_path);
    }
  }
  if (pending_.insert(norm).second) {
    queue_.push_back(norm);
    cv_.notify_one();
  }
}

bool Ui4XdsAsyncDecoder::is_pending(std::string_view norm_path) const {
  if (norm_path.empty()) return false;
  std::lock_guard<std::mutex> lk(mu_);
  return pending_.find(std::string(norm_path)) != pending_.end();
}

void Ui4XdsAsyncDecoder::drain_completed(size_t max_count, size_t max_bytes, std::vector<Ui4DecodedXdsResult>& out) {
  out.clear();
  std::lock_guard<std::mutex> lk(mu_);
  size_t used_bytes = 0u;
  while (!completed_.empty() && out.size() < max_count) {
    const size_t next_bytes = completed_.front().upload_bytes;
    if (!out.empty() && max_bytes > 0u && used_bytes + next_bytes > max_bytes) break;
    used_bytes += next_bytes;
    out.push_back(std::move(completed_.front()));
    completed_.pop_front();
  }
}

size_t Ui4XdsAsyncDecoder::pending_count() const {
  std::lock_guard<std::mutex> lk(mu_);
  return pending_.size();
}

size_t Ui4XdsAsyncDecoder::completed_count() const {
  std::lock_guard<std::mutex> lk(mu_);
  return completed_.size();
}

void Ui4XdsAsyncDecoder::ensure_zips_opened(std::vector<ZipMount>& zips, bool& checked) {
  if (checked || !vfs_) return;
  checked = true;
  std::unordered_set<std::string> opened;
  auto try_open = [&](std::string_view zip_vpath, std::string_view prefix) {
    const std::string key = shift::core::lower_ascii(zip_vpath);
    if (!opened.insert(key).second) return;
    auto zip = std::make_unique<shift::vfs::StreamingZipArchive>();
    if (zip->open(*vfs_, key, nullptr) && zip->is_open()) {
      zips.push_back({std::string(prefix), std::move(zip)});
    }
  };
  try_open("media/ui/textures/horizon.zip", "media/ui/textures/horizon/");
  try_open("media/ui/textures.zip", "media/ui/textures/");
  try_open("media/ui/ui.zip", "media/ui/");
  for (const auto& vp : vfs_->list_files("media/ui/")) {
    const std::string lo = shift::core::lower_ascii(vp);
    if (lo.size() <= 4u || lo.compare(lo.size() - 4u, 4u, ".zip") != 0) continue;
    if (lo.find("fonts.zip") != std::string::npos) continue;
    try_open(lo, lo.substr(0u, lo.size() - 4u) + "/");
  }
}

bool Ui4XdsAsyncDecoder::read_from_zips(std::vector<ZipMount>& zips, bool& checked, std::string_view norm,
                                        std::vector<uint8_t>& out) {
  ensure_zips_opened(zips, checked);
  if (zips.empty()) return false;
  auto try_zip = [&](const ZipMount& m, std::string_view rel) -> bool {
    if (rel.empty() || !m.zip->has_member(rel)) return false;
    out.clear();
    return m.zip->read_member(rel, out) && !out.empty();
  };
  for (const auto& m : zips) {
    if (!m.mount_prefix.empty() && norm.rfind(m.mount_prefix, 0) == 0 &&
        try_zip(m, norm.substr(m.mount_prefix.size()))) {
      return true;
    }
  }
  for (const auto& m : zips) {
    if (try_zip(m, norm)) return true;
    constexpr std::string_view kTexPref = "media/ui/textures/";
    if (norm.rfind(kTexPref, 0) == 0 && try_zip(m, norm.substr(kTexPref.size()))) return true;
    constexpr std::string_view kUiPref = "media/ui/";
    if (norm.rfind(kUiPref, 0) == 0 && try_zip(m, norm.substr(kUiPref.size()))) return true;
  }
  return false;
}

Ui4DecodedXdsResult Ui4XdsAsyncDecoder::decode_one(const std::string& norm, std::vector<ZipMount>& zips,
                                                   bool& checked) {
  Ui4DecodedXdsResult res{};
  res.norm_path = norm;
  if (!vfs_) return res;
  const std::array<std::string, 4> probes = {
      norm,
      "media/ui/textures/" + norm,
      "media/ui/textures/horizon/" + norm,
      "media/ui/" + norm,
  };
  std::vector<uint8_t> raw_bytes;
  for (const auto& p : probes) {
    if (vfs_->read_file(p, raw_bytes, nullptr) && !raw_bytes.empty()) break;
    raw_bytes.clear();
  }
  if (raw_bytes.empty()) (void)read_from_zips(zips, checked, norm, raw_bytes);
  if (raw_bytes.empty()) return res;

  if (bc_supported_ && codecs_.decode_xds_blocks) {
    Ui4XdsBlocks blocks{};
    if (codecs_.decode_xds_blocks(raw_bytes, blocks) && blocks.bc_format >= 1u && blocks.bc_format <= 5u &&
        !blocks.levels.empty()) {
      const uint32_t bw = blocks.levels[0].width;
      const uint32_t bh = blocks.levels[0].height;
      if (bw > 0u && bh > 0u && (bw & 3u) == 0u && (bh & 3u) == 0u) {
        size_t bytes = 0u;
        for (const auto& lv : blocks.levels) bytes += lv.blocks.size();
        res.ok = true;
        res.is_srgb = blocks.is_srgb;
        res.has_blocks = true;
        res.width = bw;
        res.height = bh;
        res.upload_bytes = bytes;
        res.blocks = std::move(blocks);
        return res;
      }
    }
  }
  if (!codecs_.decode_xds) return res;
  uint32_t dec_w = 0u, dec_h = 0u;
  std::vector<uint8_t> dec_rgba;
  if (!codecs_.decode_xds(raw_bytes, dec_w, dec_h, dec_rgba) || dec_w == 0u || dec_h == 0u || dec_rgba.empty()) {
    return res;
  }
  res.ok = true;
  res.is_srgb = (codecs_.is_xds_srgb && codecs_.is_xds_srgb(raw_bytes));
  res.has_blocks = false;
  res.width = dec_w;
  res.height = dec_h;
  res.upload_bytes = dec_rgba.size();
  res.rgba = std::move(dec_rgba);
  return res;
}

void Ui4XdsAsyncDecoder::worker_loop() {
#ifdef __ANDROID__
  setpriority(PRIO_PROCESS, 0, 10);
#endif
  std::vector<ZipMount> zips;
  bool zips_checked = false;
  // Pre-open media/ui texture archives off the submission thread so the first .xds miss never stalls.
  ensure_zips_opened(zips, zips_checked);
  for (;;) {
    std::string job;
    {
      std::unique_lock<std::mutex> lk(mu_);
      cv_.wait(lk, [this] { return stop_requested_ || !queue_.empty(); });
      if (stop_requested_) break;
      job = std::move(queue_.front());
      queue_.pop_front();
    }
    Ui4DecodedXdsResult res = decode_one(job, zips, zips_checked);
    std::lock_guard<std::mutex> lk(mu_);
    if (stop_requested_) break;
    if (auto ait = pending_aliases_.find(job); ait != pending_aliases_.end()) {
      res.raw_aliases = std::move(ait->second);
      pending_aliases_.erase(ait);
    }
    pending_.erase(job);
    completed_.push_back(std::move(res));
  }
}

}  // namespace carview
