// Runtime FH1 Spherical Harmonics (.sh) light-probe cache and renderscenarios.zip resolver.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "fh1data/archive.h"
#include "fh1data/render_scenarios.h"
#include "fh1data/sh_probes.h"
#include "shift/forzatech_render_api.h"
#include "shift/vfs/vfs.h"

namespace shift::vfs {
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
  void init(const std::filesystem::path& game_root, const std::string& world_name,
            const shift::vfs::VirtualFileSystem* vfs = nullptr);
  void apply_frame(const ShiftFrameDesc& frame, float tod_hours, world::TodState& tod, carview::PostSettings& post);
  bool has_sh_probes() const { return !sh_members_.empty(); }
  size_t matched_sh_probe_count() const { return matched_sh_count_; }
  size_t scenario_count() const { return scenarios_.count(); }
  const fh1::ShL1Rgb& active_sh() const { return active_sh_; }

 private:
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
  std::vector<ShTileEntry> sh_members_;
  size_t matched_sh_count_ = 0u;
  std::unordered_map<size_t, fh1::ShProbeTile> tile_cache_;
  std::unordered_map<size_t, uint64_t> tile_use_seq_;
  uint64_t tile_seq_ = 0u;
  std::unordered_map<uint64_t, std::vector<size_t>> bucket_to_members_;
  std::string active_world_;
  fh1::ShL1Rgb active_sh_{};
};

}  // namespace shift::forzatech_render
