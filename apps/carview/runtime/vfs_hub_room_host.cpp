#include "runtime/vfs_hub_room_host.h"

#include <cmath>
#include <cstdio>

#include "runtime/game_session.h"

namespace carview {
namespace {

bool upload_hub_room_world(GameSession& s, const world::WorldManifest& manifest, double radius_m, bool interior,
                           float sky_hour, std::string* error) {
  std::string err;
  auto new_backend = std::make_unique<world::OpenWorldBackend>();
  if (!new_backend->open_from_vfs(s.vfs, manifest, double(manifest.default_spawn[0]), double(manifest.default_spawn[2]),
                                  radius_m, &err)) {
    if (error) *error = err;
    return false;
  }
  s.sys.gpu_host.shutdown_async_world_stream();
  s.sys.renderer.wait_idle();
  world::AnimatedWorldSystem::clear_last_ground(nullptr);
  s.backend = std::move(new_backend);
  s.uploaded_world_gen = s.backend->visual_generation();
  s.sys.ground = s.backend->collision().ground() ? s.backend->collision().ground() : &s.sys.fallback_ground;
  if (s.smash_world_loaded) s.smash_world.clear_debris();
  s.skid_sys.clear();
  s.sys.gpu_host.set_showroom_interior(interior);

  s.sky_model = world::create_sky_lighting_model(manifest, &s.backend->lighting(),
                                                 interior ? world::IblTodPreset::kNoon : s.tod_preset,
                                                 (!interior && s.has_tod) ? &s.tod_system : nullptr);
  s.sky_sample = s.sky_model->evaluate(sky_hour);
  (void)s.sys.gpu_host.upload_sky_dome(s.sky_sample, err);
  (void)s.sys.gpu_host.upload_environment_cubemap(s.vfs, manifest.cubemap_vpath, s.sky_sample, err);
  size_t tris = 0u, tex = 0u;
  if (!s.sys.gpu_host.upload_world(*s.backend, s.mat_profile, nullptr, s.vfs, tris, tex, err)) {
    if (error) *error = err;
    return false;
  }
  return true;
}

}  // namespace

bool VfsHubRoomHost::enter_room(GameSession& s, SharedHubRoom room, const world::WorldManifest& room_manifest,
                                std::string* error) {
  if (room == SharedHubRoom::kNone) return false;
  if (active_room_ == room && active_world_name_ == room_manifest.world_name) return true;

  if (!is_in_room()) {
    saved_had_pose_ = !s.sys.vehicles.empty() && s.sys.vehicles[0] != nullptr;
    if (saved_had_pose_) {
      const drive::Vec3 p = s.sys.vehicles[0]->position();
      const drive::Vec3 fwd = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
      saved_pos_ = {p.x, p.y, p.z};
      saved_heading_ = std::atan2(fwd.x, fwd.z);
    }
    saved_has_tod_ = s.has_tod;
    saved_tod_hour_ = s.has_tod ? s.tod_clock.hour() : 12.0;
    saved_showroom_interior_ = s.sys.gpu_host.showroom_interior();
  }

  s.has_tod = false;
  s.sys.gpu_host.set_ocean_plane(false, -100.0f);
  s.sys.gpu_host.set_external_post_lut_active(false);
  if (!upload_hub_room_world(s, room_manifest, 200.0, /*interior=*/true, 12.0f, error)) return false;
  active_room_ = room;
  active_world_name_ = room_manifest.world_name;

  if (!s.sys.vehicles.empty() && s.sys.vehicles[0]) {
    const double floor_y = double(s.backend->floor_y());
    s.sys.vehicles[0]->reset(
        {double(room_manifest.default_spawn[0]), floor_y + 0.06, double(room_manifest.default_spawn[2])},
        double(room_manifest.default_heading_rad));
    if (s.sys.ground) s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
    s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]);
    s.sys.drive_cam.reset();
    s.sys.drive_cam_stepped = false;
    s.sys.has_vehicle_poses_before = false;
  }
  return true;
}

bool VfsHubRoomHost::exit_room(GameSession& s, const world::WorldManifest& return_manifest, std::string* error) {
  if (!is_in_room()) return true;
  world::WorldManifest ret = return_manifest;
  if (saved_had_pose_) {
    ret.default_spawn = {float(saved_pos_[0]), float(saved_pos_[1]), float(saved_pos_[2])};
    ret.default_heading_rad = float(saved_heading_);
  }
  s.has_tod = saved_has_tod_;
  s.tod_clock.set_hour(saved_tod_hour_);
  if (!upload_hub_room_world(s, ret, 500.0, saved_showroom_interior_, float(saved_tod_hour_), error)) return false;
  active_room_ = SharedHubRoom::kNone;
  active_world_name_.clear();
  if (s.anim_world_loaded) {
    s.anim_world.invalidate_spectator_ground_cache();
    s.anim_world.invalidate_grass_ground_cache();
  }
  if (s.sys.renderer.post() && s.has_tod && s.has_tod_lut) s.sys.gpu_host.set_external_post_lut_active(true);
  s.zone_blender.initialized = false;
  s.have_uploaded_tod_lut = false;
  if (saved_had_pose_ && !s.sys.vehicles.empty() && s.sys.vehicles[0]) {
    double gy = saved_pos_[1];
    if (s.backend) (void)s.backend->collision().sample_height(saved_pos_[0], saved_pos_[2], gy);
    s.sys.vehicles[0]->reset({saved_pos_[0], gy + 0.18, saved_pos_[2]}, saved_heading_);
    if (s.sys.ground) s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
    s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]);
    s.sys.drive_cam.reset();
    s.sys.drive_cam_stepped = false;
    s.sys.has_vehicle_poses_before = false;
  }
  return true;
}

}  // namespace carview
