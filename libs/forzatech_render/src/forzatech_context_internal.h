// Shared internal context definition for shift_forzatech_render translation units.
#pragma once

#include <array>
#include <atomic>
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

namespace carview {
class ShiftFixedFuncUiExecutor;
}  // namespace carview

namespace shift::forzatech_render {
class ForzaTechLiveryBridge;
class ForzaTechFmvBridge;
class ForzaTechHud;
class ForzaTechUi4CustomBridge;
struct PrimeSpawnState;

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
  std::atomic<bool> vfs_mounted{false};
  std::atomic<bool> hud_mounted{false};
  bool content_mounted = false;
  bool scene_initialized = false;
  std::atomic<bool> world_loaded{false};
  bool world_static_only = false;
  bool has_sync_stream_focus = false;
  double last_sync_stream_x = 0.0;
  double last_sync_stream_z = 0.0;
  bool has_tod = false;
  bool has_tod_lut = false;
  bool has_disc_lut = false;
  bool showroom_mode = false;
  bool lut_zone_initialized = false;
  int last_lut_zone = -1;
  double last_zone_eye_x = 0.0;
  double last_zone_eye_z = 0.0;
  float last_lut_day = -1.0f;
  float last_lut_night = -1.0f;
  bool lut_settled = false;
  bool cockpit_exp_initialized = false;
  float cockpit_exp_blend = 0.0f;
  double stream_radius_m = carview::kDefaultOpenWorldStreamRadiusM;
  int active_route = 0;
  uint64_t last_hidden_world_oids_hash = 0u;
  bool has_guest_hidden_oids = false;
  ShiftTitleId title_id = SHIFT_TITLE_FH1;
  std::string game_id = "fh1";
  std::string default_world_name = "colorado";
  std::string fallback_car_media = "cor_corrado_95";
  std::string active_world_name = "colorado";
  std::string active_ribbon_name = "ribbon_00";
  uint32_t active_tod_index = 0u;
  world::CircuitTrackLighting fm4_tod_lighting_override{};
  bool has_fm4_tod_lighting_override = false;
  uint32_t car_procedural_fallback_count = 0u;
  uint64_t car_lru_tick = 0u;
  shift::forzatech_render::ForzaTechWorldLife world_life;
  shift::forzatech_render::ForzaTechShScenarios sh_scenarios;
  shift::forzatech_render::ForzaTechMotionSync motion_sync;
  std::unique_ptr<shift::forzatech_render::ForzaTechLiveryBridge> livery;
  std::unique_ptr<shift::forzatech_render::ForzaTechFmvBridge> fmv;
  std::unique_ptr<shift::forzatech_render::ForzaTechHud> hud;
  std::unique_ptr<carview::ShiftFixedFuncUiExecutor> ui4_ff_executor;
  VkPipelineCache ui4_pipeline_cache = VK_NULL_HANDLE;
  std::unique_ptr<shift::forzatech_render::ForzaTechUi4CustomBridge> ui4_custom_bridge;
  ShiftUi4FixedFuncCommandStream pending_ui4_stream{};
  std::vector<uint8_t> pending_ui4_bytes;
  bool has_pending_ui4_stream = false;
  uint64_t ui4_stream_frame_seq = 0u;
  float last_hud_heading_rad = 0.0f;
  float last_frame_dt_sec = 1.0f / 60.0f;
  std::unique_ptr<shift::forzatech_render::PrimeSpawnState> prime_state;
  std::array<float, 3> last_world_pos{};
  float last_tod_hours = 12.5f;
  ShiftNativeCpuBreakdown last_cpu_ms{};

  struct ParityFrameMeta {
    double view_proj_d[16]{};
    double eye_d[3]{};
    float near_plane = 0.25f;
    float far_plane = 20000.0f;
    float proj00 = 1.0f;
    float proj11 = 1.0f;
    uint32_t frame_flags = 0u;
    uint32_t track_id = 0u;
    uint32_t game_mode = 0u;
    uint32_t camera_mode = 0u;
    uint32_t car_count = 0u;
    uint32_t anim_object_count = 0u;
    uint32_t guest_crowd_count = 0u;
    uint32_t guest_particle_count = 0u;
    uint32_t guest_particle_emitter_count = 0u;
    uint32_t hidden_world_oid_count = 0u;
    uint8_t hud_enabled = 0u;
    uint8_t wristband_tier = 0u;
    uint8_t quality_preset = 4u;
    uint8_t post_fx_flags = 0u;
    uint8_t valid = 0u;
    uint8_t has_auth_fog_c241 = 0u;
    float auth_fog_c241[4]{};
    uint32_t hud_blip_count = 0u;
    struct CarSnap {
      uint64_t stable_id = 0u;
      int32_t car_id = 0;
      float pos[3]{};
      float speed_mps = 0.0f;
    };
    struct ParticleEmitterSnap {
      std::string effect_name;
      uint32_t particle_count = 0u;
      bool local_space = false;
      double pos[3]{};
    };
    struct MinimapBlipSnap {
      uint8_t kind = 0u;
      double world_x = 0.0;
      double world_z = 0.0;
      std::string label;
    };
    struct WorldMarkerSnap {
      uint8_t kind = 0u;
      uint8_t poi_icon_id = 0u;
      uint8_t is_active = 0u;
      uint8_t is_completed = 0u;
      uint32_t color_rgba = 0u;
      float stem_height_m = 0.0f;
      double pos[3]{};
    };
    std::vector<CarSnap> cars;
    std::vector<ParticleEmitterSnap> particle_emitters;
    std::vector<MinimapBlipSnap> minimap_ai_blips;
    std::vector<WorldMarkerSnap> world_markers;
  } last_parity_meta{};

  struct StableCarCacheEntry {
    int32_t car_id = 0;
    uint8_t prefer_slod = 0u;
    uint8_t upgrade_flags = 0u;
    size_t asset_idx = SIZE_MAX;
  };
  std::unordered_map<std::string, size_t> car_asset_by_key;
  std::unordered_map<std::string, uint64_t> car_asset_lru_tick;
  std::vector<std::string> active_car_keys_this_frame;
  std::unordered_map<uint64_t, size_t> car_asset_by_stable_id;
  std::unordered_map<uint64_t, StableCarCacheEntry> car_asset_fast_cache;
  std::unordered_map<size_t, float> car_wheel_rad_by_asset;
  std::unordered_map<size_t, float> car_wheel_mid_z_by_asset;
  bool has_checkpoints_ = false;
  bool has_driving_line_ = false;
  bool has_world_markers_ = false;
  shift::forzatech_render::AsyncCarStreamer car_streamer;
  size_t last_paint_asset = SIZE_MAX;
  uint64_t player_stable_id = 0u;
  std::unordered_map<uint64_t, drive::CarDamageState> car_damage_by_stable_id;
  std::unordered_map<uint64_t, std::shared_ptr<carview::CarVoxelDamagePayload>> car_voxel_damage_by_stable_id;
  std::array<float, 3> last_paint_rgb{-1.0f, -1.0f, -1.0f};
  std::array<float, 3> last_paint_stripe_rgb{-1.0f, -1.0f, -1.0f};
  uint8_t last_paint_finish = 255u;
  uint8_t last_paint_stripe = 255u;
  uint8_t last_paint_oem_seq = 255u;
  std::vector<carview::GpuCarPose> pose_scratch;
  std::vector<carview::CheckpointArchGpuPose> checkpoint_scratch;
  std::vector<carview::WorldMarkerGpuPose> world_marker_scratch;
  std::vector<world::SkidVertex> line_scratch;

  bool ensure_scene_initialized(std::string& error);
  void drain_one_baked_car(std::string& err);
  void trim_cached_car_assets_for_world_switch();
  void evict_all_cached_car_assets();
  void cancel_prime_spawn();
  bool is_prime_spawn_busy() const;
  const drive::Ground* poll_frame_world_stream(const ShiftFrameDesc& frame);
  void build_car_poses(const ShiftFrameDesc& frame, std::string& err);
  void push_race_overlays(const ShiftFrameDesc& frame);
  size_t resolve_car_asset(const ShiftCarState& cs, std::string& error);
  void update_tod_and_lut(const ShiftFrameDesc& frame, const float vp[16]);
  bool flush_pending_ui4_stream(const ShiftRenderTargetDesc& target, std::string& error,
                                const ShiftDrivingHudState* hud_state = nullptr);
  bool open_world_internal(const std::string& world_name, double focus_x, double focus_z, bool static_preload_only,
                           std::string& error);
};
