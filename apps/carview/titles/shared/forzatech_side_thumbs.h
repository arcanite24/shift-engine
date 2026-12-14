// Title-agnostic asynchronous 288x160 side-profile car thumbnail generator & disk cache.
// Renders clean studio side-profile shots directly from mounted `.carbin` + `nodamage.xds` +
// `media/thumbnailcamsettings.xml` + `CatalogCarVisualGeometry` on a background worker thread,
// matching retail ForzaTech 360 carousel cards with zero main-thread stalls.
#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "shift/catalog/racing_catalog.h"
#include "shift/vfs/vfs.h"

namespace carview {

struct SideThumbCamera {
  std::array<float, 3> pos{11.101906f, 1.077774f, 1.148407f};
  std::array<float, 3> face{-0.995442f, 0.0f, -0.095370f};
  float fov_deg = 17.5f;
};

struct SideThumbRequest {
  size_t shell_index = 0;
  int32_t ordinal = 0;
  std::string media_name;
  std::array<float, 3> paint_rgb{0.84f, 0.85f, 0.87f};
  bool metallic = true;
  bool has_geom = false;
  shift::catalog::CatalogCarVisualGeometry geom{};
};

struct SideThumbReady {
  size_t shell_index = 0;
  int32_t ordinal = 0;
  uint32_t width = 288;
  uint32_t height = 160;
  std::vector<uint8_t> rgba;
};

class Ui4SideThumbCache {
 public:
  static constexpr uint32_t kWidth = 288;
  static constexpr uint32_t kHeight = 160;

  Ui4SideThumbCache() = default;
  ~Ui4SideThumbCache();

  Ui4SideThumbCache(const Ui4SideThumbCache&) = delete;
  Ui4SideThumbCache& operator=(const Ui4SideThumbCache&) = delete;

  void init(const shift::vfs::VirtualFileSystem* vfs, const std::filesystem::path& cache_dir);
  void shutdown();

  // Synchronously reads a cached side thumbnail if already on disk; otherwise queues async render.
  bool try_load_cached(int32_t ordinal, std::vector<uint8_t>& out_rgba) const;
  void request(SideThumbRequest req);
  std::vector<SideThumbReady> take_ready();

  // Exposed for unit testing and offline inspection.
  static bool parse_camera_xml(std::string_view xml_text, std::unordered_map<int32_t, SideThumbCamera>& out_cams,
                               SideThumbCamera& out_default);
  bool render_car_now(const SideThumbRequest& req, std::vector<uint8_t>& out_rgba) const;

 private:
  void worker_loop();
  std::filesystem::path cache_file_path(int32_t ordinal) const;
  void write_cache_file(int32_t ordinal, const std::vector<uint8_t>& rgba) const;

  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  std::filesystem::path cache_dir_;
  SideThumbCamera default_cam_{};
  std::unordered_map<int32_t, SideThumbCamera> cameras_;

  std::mutex mu_;
  std::condition_variable cv_;
  std::deque<SideThumbRequest> queue_;
  std::unordered_set<int32_t> inflight_or_done_;
  std::vector<SideThumbReady> ready_;
  std::atomic<bool> stop_{false};
  std::thread worker_;
};

Ui4SideThumbCache& ui4_side_thumb_cache();

}  // namespace carview
