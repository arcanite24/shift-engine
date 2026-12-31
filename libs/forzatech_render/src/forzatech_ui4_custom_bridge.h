// Native Wave P2-3 custom UI4 renderers bridge (CUIMapRenderer, CUIMovieRenderer/WMV9,
// CUI4PresentationRenderer / UIThumbnail / UIThumBig / CLiveryRenderManager RTTs).
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "shift/forzatech_ui4_stream_wire.h"

struct VkCommandBuffer_T;
using VkCommandBuffer = VkCommandBuffer_T*;
struct VkImageView_T;
using VkImageView = VkImageView_T*;
struct ShiftDrivingHudState;

namespace carview {
class FmvPlayer;
class ShiftFixedFuncUiExecutor;
}  // namespace carview

namespace shift::vfs {
class VirtualFileSystem;
}

namespace shift::forzatech_render {

class ForzaTechHud;

// Snaps a CUIMapRenderer material viewport dimension down to multiples of 8 px (EDRAM resolve contract).
uint32_t snap_ui4_map_vp_dim(float raw_dim, uint32_t fallback = 256u);

// Applies retail 7-float CUIMovieRenderer color grading (alpha, sat, biasRGB, brightness, contrast) to RGBA8.
void apply_ui4_movie_color_grade(std::span<const uint8_t> src_rgba, const float grade[7],
                                 std::vector<uint8_t>& out_rgba);

class ForzaTechUi4CustomBridge {
 public:
  ForzaTechUi4CustomBridge();
  ~ForzaTechUi4CustomBridge();
  ForzaTechUi4CustomBridge(const ForzaTechUi4CustomBridge&) = delete;
  ForzaTechUi4CustomBridge& operator=(const ForzaTechUi4CustomBridge&) = delete;

  void attach(carview::ShiftFixedFuncUiExecutor& exec, const shift::vfs::VirtualFileSystem* vfs,
              const ForzaTechHud* hud);
  void set_frame_context(std::array<float, 3> world_pos, float heading_rad, float dt_sec,
                         const ShiftDrivingHudState* hud_state = nullptr);
  // Pre-warms kind=6 minimap RTT before the first HUD draw so Frame-1 cold-start has 0 unresolved textures.
  void prewarm_map(carview::ShiftFixedFuncUiExecutor& exec, uint32_t canvas_w, uint32_t canvas_h);
  // Stops & joins the async minimap worker before mutating ForzaTechHud state (e.g. world reload).
  void stop_async_map_worker();
  void shutdown();

  uint32_t map_renders() const { return map_renders_; }
  uint32_t movie_renders() const { return movie_renders_; }
  uint32_t present_renders() const { return present_renders_; }

 private:
  struct MovieSlot {
    std::string vfs_path;
    std::unique_ptr<carview::FmvPlayer> player;
    bool loop = false;
  };
  struct AsyncMapWorker;

  void upload_and_cache_map(carview::ShiftFixedFuncUiExecutor& exec, VkCommandBuffer cmd, uint64_t rtt_id,
                            uint32_t cache_dim, uint32_t upload_w, uint32_t upload_h, uint32_t vx, uint32_t vy,
                            uint32_t dim, bool embed_in_canvas, bool is_fm4_inline, float fm4_x, float fm4_y,
                            uint32_t fm4_w, uint32_t fm4_h, float fm4_alpha, double fx, double fz, float hdg,
                            uint64_t content_sig, bool in_race, const std::vector<uint8_t>& pixels);
  bool drain_async_map_result(carview::ShiftFixedFuncUiExecutor& exec, VkCommandBuffer cmd, uint64_t rtt_id,
                              uint32_t cache_dim, uint32_t dim, uint32_t upload_w, uint32_t upload_h);
  void handle_map(carview::ShiftFixedFuncUiExecutor& exec, VkCommandBuffer cmd, const ShiftUi4CmdCustomMap& cm,
                  const ShiftUi4CustomMapExt* ext, uint32_t target_w, uint32_t target_h);
  void handle_movie(carview::ShiftFixedFuncUiExecutor& exec, VkCommandBuffer cmd, const ShiftUi4CmdCustomMovie& cm,
                    const ShiftUi4CustomMovieExt* ext, const ShiftUi4CustomMovieSyncExt* sync_ext, uint32_t target_w,
                    uint32_t target_h);
  void handle_present(carview::ShiftFixedFuncUiExecutor& exec, VkCommandBuffer cmd, const ShiftUi4CmdCustomPresent& cp,
                      const ShiftUi4CustomPresentExt* ext, uint32_t target_w, uint32_t target_h);

  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  const ForzaTechHud* hud_ = nullptr;
  const ShiftDrivingHudState* hud_state_ = nullptr;
  std::array<float, 3> world_pos_{};
  float heading_rad_ = 0.0f;
  float dt_sec_ = 1.0f / 60.0f;
  std::vector<uint8_t> map_rgba_scratch_;
  std::vector<uint8_t> movie_grade_scratch_;
  std::unordered_map<uint64_t, MovieSlot> movies_;
  const carview::ShiftFixedFuncUiExecutor* cached_map_exec_ = nullptr;
  VkImageView cached_map_view_ = nullptr;
  uint64_t cached_map_rtt_id_ = 0u;
  double cached_map_x_ = 1e9;
  double cached_map_z_ = 1e9;
  float cached_map_hdg_ = 0.0f;
  uint32_t cached_map_dim_ = 0u;
  uint32_t cached_map_cw_ = 0u;
  uint32_t cached_map_ch_ = 0u;
  uint64_t cached_map_sig_ = 0u;
  bool cached_map_in_race_ = false;
  float cached_map_age_s_ = 1e9f;
  uint32_t map_renders_ = 0u;
  uint32_t movie_renders_ = 0u;
  uint32_t present_renders_ = 0u;
  std::unique_ptr<AsyncMapWorker> async_map_;
};

}  // namespace shift::forzatech_render
