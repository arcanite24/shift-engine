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
#include "forzatech_motion_sync.h"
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
class IWorldBackend;
class ISkyLightingModel;
}  // namespace world

namespace shift::forzatech_render {
class ForzaTechLiveryBridge;
class ForzaTechFmvBridge;
class ForzaTechHud;

void copy_error_str(const std::string& msg, char* buf, size_t cap);
void sync_graphics_lod_state(ShiftRenderContext* ctx, bool update_stream_radius);

}  // namespace shift::forzatech_render

struct ShiftRenderContext {
  ShiftRenderContext();
  ~ShiftRenderContext();

  carview::Renderer renderer;
  carview::BorrowedVulkanBridge::LumReadbackState lum{};
  std::unique_ptr<carview::SceneHost> scene;

  shift::vfs::VirtualFileSystem vfs;
  std::unique_ptr<shift::catalog::ForzaSqliteCatalog> catalog;
  std::unique_ptr<world::IWorldBackend> backend;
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
  bool has_sync_stream_focus = false;
  double last_sync_stream_x = 0.0;
  double last_sync_stream_z = 0.0;
  bool has_tod = false;
  bool has_tod_lut = false;
  bool has_disc_lut = false;
  bool showroom_mode = false;
  int last_lut_zone = -1;
  double last_zone_eye_x = 0.0;
  double last_zone_eye_z = 0.0;
  float last_lut_day = -1.0f;
  float last_lut_night = -1.0f;
  bool lut_settled = false;
  double stream_radius_m = carview::kDefaultOpenWorldStreamRadiusM;
  int active_route = 0;
  std::string game_id = "fh1";
  std::string default_world_name = "colorado";
  std::string fallback_car_media = "cor_corrado_95";
  std::string active_world_name = "colorado";
  std::filesystem::path mounted_game_root;
  shift::forzatech_render::ForzaTechWorldLife world_life;
  shift::forzatech_render::ForzaTechShScenarios sh_scenarios;
  shift::forzatech_render::ForzaTechMotionSync motion_sync;
  std::unique_ptr<shift::forzatech_render::ForzaTechLiveryBridge> livery;
  std::unique_ptr<shift::forzatech_render::ForzaTechFmvBridge> fmv;
  std::unique_ptr<shift::forzatech_render::ForzaTechHud> hud;
  std::array<float, 3> last_world_pos{};
  float last_tod_hours = 12.5f;
  ShiftNativeCpuBreakdown last_cpu_ms{};

  struct StableCarCacheEntry {
    int32_t car_id = 0;
    uint8_t prefer_slod = 0u;
    size_t asset_idx = SIZE_MAX;
  };
  std::unordered_map<std::string, size_t> car_asset_by_key;
  std::unordered_map<uint64_t, size_t> car_asset_by_stable_id;
  std::unordered_map<uint64_t, StableCarCacheEntry> car_asset_fast_cache;
  std::unordered_map<size_t, float> car_wheel_rad_by_asset;
  std::unordered_map<size_t, float> car_wheel_mid_z_by_asset;
  bool has_checkpoints_ = false;
  bool has_driving_line_ = false;
  shift::forzatech_render::AsyncCarStreamer car_streamer;
  size_t last_paint_asset = SIZE_MAX;
  uint64_t player_stable_id = 0u;
  std::unordered_map<uint64_t, drive::CarDamageState> car_damage_by_stable_id;
  std::unordered_map<uint64_t, std::shared_ptr<carview::CarVoxelDamagePayload>> car_voxel_damage_by_stable_id;
  std::array<float, 3> last_paint_rgb{-1.0f, -1.0f, -1.0f};
  uint8_t last_paint_finish = 255u;
  uint8_t last_paint_stripe = 255u;
  std::vector<carview::GpuCarPose> pose_scratch;
  std::vector<carview::CheckpointArchGpuPose> checkpoint_scratch;
  std::vector<world::SkidVertex> line_scratch;

  void drain_one_baked_car(std::string& err);
  const drive::Ground* poll_frame_world_stream(const ShiftFrameDesc& frame);
  void build_car_poses(const ShiftFrameDesc& frame, std::string& err);
  void push_race_overlays(const ShiftFrameDesc& frame);
  size_t resolve_car_asset(const ShiftCarState& cs, std::string& error);
  void update_tod_and_lut(const ShiftFrameDesc& frame, const float vp[16]);
  bool open_world_internal(const std::string& world_name, double focus_x, double focus_z, bool static_preload_only,
                           std::string& error);
};
