// Title-agnostic runtime session helpers: post-processing, camera projection,
// pose construction, mirror layout, CLI mode parsing, and multi-car OBB contacts.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "drive/vehicle.h"
#include "render/scene_types.h"
#include "render_modern.h"
#include "runtime/camera_rig.h"
#include "runtime/driving_assists.h"
#include "screens/photo_mode_session.h"

namespace drive {
struct CarContactEvent;
struct MotorsportTuning;
struct MultiCarContactConfig;
}  // namespace drive
namespace shift::catalog {
class IRacingCatalog;
}
namespace shift::vfs {
class VirtualFileSystem;
}
namespace ui {
struct TextStyle;
}
namespace world {
struct CircuitTrackLighting;
struct ColorLut16;
class ParticleSystem;
struct PostZoneBlender;
struct SkyLightingSample;
struct TodState;
struct TodSystem;
struct WorldManifest;
}  // namespace world

namespace carview {

struct DriveConfig;
struct PostSettings;

struct CameraProjParams {
  float near_z = 0.25f;
  float far_z = 4500.0f;
  float proj00 = 1.0f;
  float proj11 = -1.0f;
};

using PostCalibrationFn = std::function<void(const DriveConfig&, const world::TodState&, PostSettings&)>;

std::filesystem::path resolve_ci_dir(const std::filesystem::path& base, std::string_view child);
std::string format_out_png(const std::string& out_prefix, int shot_index, bool multi_shot);
std::string format_comma_int(int value);
std::string fit_hud_text(std::string_view text, const ui::TextStyle& st, float max_w);

std::array<float, 3> resolve_oem_paint_for_car(const shift::catalog::IRacingCatalog* catalog,
                                               std::string_view media_name, std::array<float, 3> fallback);
void sync_tuning_defaults_from_car_params(const drive::CarParams& stock, drive::MotorsportTuning& t);

GpuCarPose make_gpu_car_pose(const drive::Vehicle& vehicle, const std::array<float, 3>& paint, size_t asset_index);
void build_chase_camera(const drive::Vehicle& vehicle, uint32_t fb_w, uint32_t fb_h, float out_vp[16],
                        std::array<float, 3>& out_eye);
CameraProjParams compute_vulkan_proj_params(float fovy_deg, float aspect, float near_z, float far_z);
CameraProjParams extract_vulkan_proj_params(const float vp[16], float near_z, float far_z);

const char* ssao_quality_label(modern::SsaoQuality q);
const char* aa_mode_label(modern::AaMode m);
bool has_non_identity_lut(const world::ColorLut16& lut);
bool try_load_track_lut_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const world::WorldManifest& manifest,
                                 world::ColorLut16& out_lut);
void populate_sun_post_projection(PostSettings& ps, const std::array<float, 3>& sun_dir_raw, const float vp[16],
                                  const CameraProjParams& cam_proj, bool suppress_sun_body);

PostSettings build_session_post_settings(const DriveConfig& cfg, bool has_tod, const world::TodSystem& tod_system,
                                         const world::TodState& tod_state, const world::PostZoneBlender& zone_blender,
                                         const world::CircuitTrackLighting& track_lighting,
                                         const world::SkyLightingSample& sky_sample, bool is_night_preset,
                                         bool showroom_mode, bool has_lut, bool is_cockpit, const float vp[16],
                                         const CameraProjParams& cam_proj, float dt_sec, float elapsed_sec,
                                         const PostCalibrationFn& tod_calibration = {});

DriveCameraMode parse_camera_mode_arg(std::string_view s);
PhotoFilterPreset parse_photo_preset_arg(std::string_view s);
SuggestedLineMode parse_braking_line_arg(std::string_view s);

void compute_mirror_layout(uint32_t fb_w, uint32_t fb_h, float& out_x0, float& out_y0, float& out_x1, float& out_y1,
                           std::array<float, 4>& out_ndc);

drive::MultiCarContactConfig load_multi_car_contact_config(const shift::vfs::VirtualFileSystem& vfs);

void resolve_obb_multi_car_contacts(std::vector<std::unique_ptr<drive::Vehicle>>& vehicles, size_t total_cars,
                                    const std::vector<std::array<float, 3>>& car_half_extents,
                                    std::vector<drive::Vehicle::DamageMods>& car_sim_damage,
                                    drive::Vehicle* extra_rival_veh, const std::array<float, 3>& extra_rival_extents,
                                    drive::Vehicle::DamageMods* extra_rival_sim_damage, bool sim_damage_enabled,
                                    world::ParticleSystem& particle_sys,
                                    std::vector<drive::CarContactEvent>& out_contacts, bool player_ghost = false,
                                    const drive::MultiCarContactConfig* contact_cfg = nullptr);

}  // namespace carview
