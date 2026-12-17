// Shared internal context definition for shift_forzatech_render translation units.
#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "borrowed_renderer.h"
#include "forzatech_car_streamer.h"
#include "forzatech_sh_scenarios.h"
#include "forzatech_world_life.h"
#include "render/scene_host.h"
#include "shift/forzatech_render_api.h"
#include "shift/vfs/vfs.h"
#include "world/material_profile.h"

namespace shift::catalog {
class ForzaSqliteCatalog;
}  // namespace shift::catalog

namespace world {
class OpenWorldBackend;
class ISkyLightingModel;
}  // namespace world

namespace shift::forzatech_render {
class ForzaTechLiveryBridge;
class ForzaTechFmvBridge;
class ForzaTechHud;

void copy_error_str(const std::string& msg, char* buf, size_t cap);

}  // namespace shift::forzatech_render

struct ShiftRenderContext {
  ShiftRenderContext();
  ~ShiftRenderContext();

  carview::Renderer renderer;
  carview::BorrowedVulkanBridge::LumReadbackState lum{};
  std::unique_ptr<carview::SceneHost> scene;

  shift::vfs::VirtualFileSystem vfs;
  std::unique_ptr<shift::catalog::ForzaSqliteCatalog> catalog;
  std::unique_ptr<world::OpenWorldBackend> backend;
  world::MaterialProfile mat_profile = world::material_profile_for_game("fh1");
  world::TodSystem tod_system;
  world::TodClock tod_clock;
  world::RealTimeSkyAssets sky_assets;
  std::unique_ptr<world::ISkyLightingModel> sky_model;
  world::SkyLightingSample sky_sample{};
  world::TodState tod_state{};
  world::PostZoneBlender zone_blender;
  world::ColorLutBlender lut_blender;
  world::ColorLut16 last_lut_target = world::ColorLut16::identity();
  bool content_mounted = false;
  bool world_loaded = false;
  bool world_static_only = false;
  bool has_tod = false;
  bool has_tod_lut = false;
  bool has_disc_lut = false;
  bool showroom_mode = false;
  int last_lut_zone = -1;
  float last_lut_day = -1.0f;
  float last_lut_night = -1.0f;
  double stream_radius_m = carview::kDefaultOpenWorldStreamRadiusM;
  int active_route = 0;
  std::string active_world_name = "colorado";
  std::filesystem::path mounted_game_root;
  shift::forzatech_render::ForzaTechWorldLife world_life;
  shift::forzatech_render::ForzaTechShScenarios sh_scenarios;
  std::unique_ptr<shift::forzatech_render::ForzaTechLiveryBridge> livery;
  std::unique_ptr<shift::forzatech_render::ForzaTechFmvBridge> fmv;
  std::unique_ptr<shift::forzatech_render::ForzaTechHud> hud;
  std::array<float, 3> last_world_pos{};
  float last_tod_hours = 12.5f;
  ShiftNativeCpuBreakdown last_cpu_ms{};

  std::unordered_map<std::string, size_t> car_asset_by_key;
  std::unordered_map<uint64_t, size_t> car_asset_by_stable_id;
  std::unordered_map<size_t, float> car_wheel_rad_by_asset;
  bool has_checkpoints_ = false;
  bool has_driving_line_ = false;
  shift::forzatech_render::AsyncCarStreamer car_streamer;
  size_t last_paint_asset = SIZE_MAX;
  std::array<float, 3> last_paint_rgb{-1.0f, -1.0f, -1.0f};
  uint8_t last_paint_finish = 255u;
  std::vector<carview::GpuCarPose> pose_scratch;
  std::vector<carview::CheckpointArchGpuPose> checkpoint_scratch;
  std::vector<world::SkidVertex> line_scratch;

  void drain_one_baked_car(std::string& err);
  void build_car_poses(const ShiftFrameDesc& frame, std::string& err);
  void push_race_overlays(const ShiftFrameDesc& frame);
  size_t resolve_car_asset(const ShiftCarState& cs, std::string& error);
  void update_tod_and_lut(const ShiftFrameDesc& frame, const float vp[16]);
  bool open_world_internal(const std::string& world_name, double focus_x, double focus_z, bool static_preload_only,
                           std::string& error);
};
