// Runtime FH1 Spherical Harmonics (.sh) light-probe cache and renderscenarios.zip resolver.
#pragma once

#include <condition_variable>
#include <deque>
#include <filesystem>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "fh1data/archive.h"
#include "fh1data/render_scenarios.h"
#include "fh1data/sh_probes.h"
#include "shift/forzatech_render_api.h"

namespace shift::vfs {
class StreamingZipArchive;
class VirtualFileSystem;
}  // namespace shift::vfs

namespace world {
struct TodState;
}  // namespace world

namespace carview {
struct PostSettings;
}  // namespace carview

namespace shift::forzatech_render {

// Parses Colorado hex-grid world-coordinate `.sh` filenames (e.g.
// `Colorado__shdata__n2550x_n1645z.sh`) as well as integer grid filenames
// (`..._x12_z-5.sh`). Sets `is_world_meters = true` when coordinates are in
// world meters (`n` prefix = negative, `x`/`z` suffixes).
bool parse_sh_tile_world_xz(std::string_view name, int32_t& out_x, int32_t& out_z, bool& is_world_meters);

class ForzaTechShScenarios {
 public:
  ForzaTechShScenarios() = default;
  ~ForzaTechShScenarios();
  ForzaTechShScenarios(const ForzaTechShScenarios&) = delete;
  ForzaTechShScenarios& operator=(const ForzaTechShScenarios&) = delete;

  void init(const std::filesystem::path& game_root, const std::string& world_name,
            const shift::vfs::VirtualFileSystem* vfs = nullptr);
  void prefetch_sync(float x, float z);
  void apply_frame(const ShiftFrameDesc& frame, float tod_hours, world::TodState& tod, carview::PostSettings& post);
  bool has_sh_probes() const { return !sh_members_.empty(); }
  size_t matched_sh_probe_count() const { return matched_sh_count_; }
  size_t scenario_count() const { return scenarios_.count(); }
  const fh1::ShL1Rgb& active_sh() const { return active_sh_; }
  float active_sh_blend() const { return active_sh_blend_; }

  // Temporal smoothing helpers (exposed for deterministic unit/negative-control testing).
  static void smooth_sh_probe_step(fh1::ShL1Rgb& cur, float& cur_blend, const fh1::ShL1Rgb& target, float target_blend,
                                   float dt_sec, bool snap);
  static float smooth_scenario_ev_step(float& cur_ev, bool& initialized, float target_ev, float dt_sec, bool snap);

 private:
  void stop_sh_worker();
  void sh_worker_loop();
  void start_bin_index_async();
  void poll_bin_index_async();
  void drain_ready_tiles();
  void enqueue_sh_tile(size_t idx);
  bool read_and_parse_sh_tile(size_t idx, fh1::ShProbeTile& out) const;
  void insert_cached_tile(size_t idx, fh1::ShProbeTile&& tile);
  bool load_sh_probe_for(float x, float z, fh1::ShL1Rgb& out, float tod_hours);

  fh1::RenderScenarioTable scenarios_;
  std::shared_ptr<fh1::Archive> bin_archive_;
  std::unique_ptr<shift::vfs::StreamingZipArchive> vfs_bin_zip_;
  struct ShTileEntry {
    float wx = 0.0f;
    float wz = 0.0f;
    const fh1::ArchiveMember* member = nullptr;
    std::string vfs_member;
  };
  struct ReadyShTile {
    size_t idx = 0u;
    bool ok = false;
    fh1::ShProbeTile tile{};
  };
  std::vector<ShTileEntry> sh_members_;
  size_t matched_sh_count_ = 0u;
  std::unordered_map<size_t, fh1::ShProbeTile> tile_cache_;
  std::unordered_map<size_t, uint64_t> tile_use_seq_;
  std::unordered_set<size_t> failed_tiles_;
  uint64_t tile_seq_ = 0u;
  std::unordered_map<uint64_t, std::vector<size_t>> bucket_to_members_;
  std::string active_world_;
  std::filesystem::path pending_game_root_;
  const shift::vfs::VirtualFileSystem* pending_vfs_ = nullptr;
  bool bin_index_loaded_ = false;
  bool bin_index_started_ = false;
  struct PendingShIndex {
    std::shared_ptr<fh1::Archive> bin_archive;
    std::unique_ptr<shift::vfs::StreamingZipArchive> vfs_bin_zip;
    std::vector<ShTileEntry> sh_members;
    std::unordered_map<uint64_t, std::vector<size_t>> bucket_to_members;
    size_t matched_sh_count = 0u;
  };
  std::future<PendingShIndex> bin_index_future_;
  fh1::ShL1Rgb active_sh_{};
  float active_sh_blend_ = 0.0f;
  bool has_last_sh_pos_ = false;
  float last_sh_x_ = 0.0f;
  float last_sh_z_ = 0.0f;
  bool scenario_ev_init_ = false;
  float scenario_ev_delta_ = 0.0f;
  std::mutex sh_mutex_;
  std::condition_variable sh_cv_;
  std::thread sh_worker_;
  bool sh_stopping_ = false;
  std::deque<size_t> sh_pending_;
  std::unordered_set<size_t> sh_queued_;
  std::vector<ReadyShTile> sh_ready_;
};

}  // namespace shift::forzatech_render
