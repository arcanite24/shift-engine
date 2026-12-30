#include "forzatech_world_life.h"
#include "forzatech_world_life_fm4.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "fh1data/archive.h"
#include "fh1data/xds.h"
#include "forzatech_crowd_reconcile.h"
#include "forzatech_particle_reconcile.h"
#include "forzatech_pgeo_reconcile.h"
#include "forzatech_skid_reconcile.h"
#include "freeroam/board_smash.h"
#include "render/procedural_vfx.h"
#include "render/scene_host.h"
#include "render/showroom_vfs_assets.h"
#include "render/spectator_prepack.h"
#include "renderer.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "showroom.h"
#include "titles/shared/pgeo_tex_resolve.h"
#include "world/airwalker_anim.h"
#include "world/smashables_external.h"
#include "world/vfx_vfs_loader.h"
#include "world/world_anim_vfs_loader.h"
#include "world/world_backend.h"
namespace world {
void allow_world_kind4_pgeo_scan(bool allow);
void stop_world_kind4_pgeo_scan();
}  // namespace world

namespace shift::forzatech_render {
namespace {

void resolve_vfs_host_dirs(const shift::vfs::VirtualFileSystem& vfs, const std::string& world_name,
                           const std::string& default_world, std::filesystem::path& out_media,
                           std::filesystem::path& out_world) {
  out_media.clear(), out_world.clear();
  const std::string fb = shift::core::lower_ascii(default_world.empty() ? std::string("colorado") : default_world);
  const std::string want = shift::core::lower_ascii(world_name.empty() ? fb : world_name);
  for (const std::string& w : {want, fb}) {
    if (auto p = vfs.resolve_host_path("media/tracks/" + w + "/bin.zip"); p.has_value()) {
      out_world = p->parent_path(), out_media = out_world.parent_path().parent_path();
      return;
    }
    if (auto p = vfs.resolve_host_path("media/tracks/" + w + "/tracksettings.xml"); p.has_value()) {
      out_world = p->parent_path(), out_media = out_world.parent_path().parent_path();
      return;
    }
  }
  if (auto p = vfs.resolve_host_path("media/effects.zip")) out_media = p->parent_path();
}

bool load_fh1_collectibles_from_vfs(const shift::vfs::VirtualFileSystem& vfs, freeroam::Collectibles& out) {
  shift::vfs::StreamingZipArchive modes;
  std::vector<uint8_t> flyers, barns, objs;
  if (!modes.open(vfs, "media/gamemodes.zip", nullptr) || !modes.read_member("Colorado/Flyers.xml", flyers) ||
      !modes.read_member("Colorado/barnfinds.xml", barns) ||
      !vfs.read_file("media/tracks/colorado/ribbon_00/gameobjs.xml", objs, nullptr) || objs.empty()) {
    return false;
  }
  auto sv = [](const std::vector<uint8_t>& v) {
    return std::string_view(reinterpret_cast<const char*>(v.data()), v.size());
  };
  return freeroam::parse_collectibles(sv(flyers), sv(barns), sv(objs), out, nullptr);
}

world::SmashVehicleProxy build_smash_proxy(const ShiftCarState& src, bool is_player) {
  const drive::Quat q{src.orientation_quat[0], src.orientation_quat[1], src.orientation_quat[2],
                      src.orientation_quat[3]};
  const drive::Vec3 f = drive::rotate(q, {0, 0, 1}), r = drive::rotate(q, {1, 0, 0}), u = drive::rotate(q, {0, 1, 0});
  return {{float(src.position[0]), float(src.position[1]), float(src.position[2])},
          {src.velocity[0], src.velocity[1], src.velocity[2]},
          {float(f.x), float(f.y), float(f.z)},
          {float(r.x), float(r.y), float(r.z)},
          {float(u.x), float(u.y), float(u.z)},
          0.96f,
          0.72f,
          2.25f,
          1450.0f,
          is_player};
}

drive::CarParams make_smash_proxy_params() {
  return {.mass = 1450.0, .size = {1.92, 1.44, 4.50}};
}
}  // namespace
ForzaTechWorldLife::ForzaTechWorldLife()
    : surface_table_(drive::SurfacePhysicsTable::make_fh2_offroad_defaults()),
      smash_proxy_veh_(make_smash_proxy_params()) {}
ForzaTechWorldLife::~ForzaTechWorldLife() {
  anim_worker_.stop();
  world::stop_world_kind4_pgeo_scan();
  world::stop_world_kind4_pgeo_vfs_scan();
  carview::set_active_vfx_vfs(nullptr);
  carview::pgeo_tex_resolve::set_vfs(nullptr, {});
}

void ForzaTechWorldLife::init(const shift::vfs::VirtualFileSystem& vfs, const std::string& world_name,
                              const std::string& default_world, bool showroom_mode, const world::TodSystem* tod_system,
                              const world::CircuitTrackLighting* lighting, carview::SceneHost& scene,
                              const std::string& game_id) {
  anim_worker_.stop();
  world::allow_world_kind4_pgeo_scan(false);
  world::stop_world_kind4_pgeo_vfs_scan();
  vfs_ = &vfs;
  active_world_ = shift::core::lower_ascii(world_name.empty() ? default_world : world_name);
  is_fh1_ = (game_id.empty() || game_id == "fh1");
  surface_table_ = select_world_life_surface_table(game_id);
  showroom_mode_ = showroom_mode;
  const bool keep_session_vfx =
      session_vfx_loaded_ && session_vfx_vfs_ == &vfs && session_vfx_mounts_ == vfs.mount_count() && vfx_atlas_ready_;
  vfx_atlas_ready_ = keep_session_vfx, anim_loaded_ = spectator_atlas_ready_ = airwalker_tex_failed_ = false;
  media_dir_.clear();
  smash_loaded_ = collectibles_loaded_ = has_prev_player_ = had_debris_ = false;
  skid_cache_ = {}, particle_cache_ = {}, crowd_cache_ = {}, anim_dirty_ = true, had_spectators_ = false;
  last_skid_rev_ = last_runtime_pgeo_sig_ = 0u;
  pgeo_pulse_accum_s_ = anim_accum_s_ = mesh_accum_s_ = 0.0f;
  skid_sys_.clear(), skid_slot_ids_.fill(0u), skid_slot_stamp_.fill(0u), skid_frame_stamp_ = 0u;
  particle_sys_.clear(), crowd_flashes_.reset(), guest_crowds_.reset(), crowd_pool_.reset();
  spec_verts_.clear(), spec_shadows_.clear(), base_pgeo_insts_.clear(), pgeo_insts_.clear(), anim_debris_.clear();
  had_spectators_ = had_runtime_pgeos_ = false;
  scene.set_particles({}, {}, {}, 0.25f, false), scene.set_skidmarks({}, {});
  scene.set_spectator_mesh({}, {}), scene.set_pgeo_instances({}), scene.set_debris_mesh({});
  smash_tex_uploaded_.clear(), smash_tex_requested_.clear(), smash_tex_failed_.clear();
  collectibles_ = freeroam::Collectibles{};
  sign_smashed_.clear(), applied_hidden_objs_.clear();
  std::filesystem::path media_dir, world_dir;
  resolve_vfs_host_dirs(vfs, world_name, default_world, media_dir, world_dir);
  media_dir_ = media_dir, world_dir_ = world_dir, kind4_merged_ = false;
  carview::set_active_vfx_vfs(&vfs);
  carview::pgeo_tex_resolve::set_vfs(&vfs, active_world_);
  if (!keep_session_vfx) {
    fh1_surfaces_.load(vfs);
    (void)world::load_particle_library_from_vfs(vfx_lib_, vfs, world_name, default_world, nullptr);
    carview::populate_procedural_vfx_library(vfx_lib_);
    std::string atlas_err;
    vfx_atlas_ready_ = scene.init_particle_atlas(&vfx_lib_, atlas_err);
    session_vfx_vfs_ = &vfs, session_vfx_mounts_ = vfs.mount_count(), session_vfx_loaded_ = vfx_atlas_ready_;
  } else
    world::refresh_particle_library_world_from_vfs(vfx_lib_, vfs, world_name, default_world);
  particle_sys_.set_library(&vfx_lib_);
  if (!showroom_mode && !media_dir.empty() && !world_dir.empty())
    smash_world_.set_active_route(0), smash_loaded_ = smash_world_.load(media_dir, world_dir, nullptr);
  if (!showroom_mode && is_fh1_ && !auth_world_oids_ && load_fh1_collectibles_from_vfs(vfs, collectibles_))
    collectibles_loaded_ = !collectibles_.signs.empty(), sign_smashed_.assign(collectibles_.signs.size(), 0u);
  world::TrackPostConfig anim_post_cfg = tod_system ? tod_system->post_config : world::TrackPostConfig{};
  if (!tod_system && lighting && lighting->parsed) {
    for (int k = 0; k < 3; ++k)
      anim_post_cfg.crowd_dark[k] = lighting->crowd_dark_rgb[size_t(k)],
      anim_post_cfg.crowd_light[k] = lighting->crowd_light_rgb[size_t(k)];
    anim_post_cfg.crowd_sprite_distance = lighting->crowd_sprite_dist;
  }
  const bool anim_ok = world::init_animated_world_from_vfs(anim_world_, vfs, anim_post_cfg, active_world_, nullptr);
  if (anim_ok) {
    anim_loaded_ = true;
    if (showroom_mode) {
      (void)world::load_world_kind4_pgeos_from_vfs_sync(vfs, active_world_,
                                                        const_cast<world::SpectatorCatalog&>(anim_world_.catalog()));
      kind4_merged_ = true;
    }
    std::string spec_err;
    if (anim_world_.catalog().has_3d_spectators() && !anim_world_.catalog().atlas_rgba.empty())
      spectator_atlas_ready_ = scene.init_spectator_atlas(anim_world_.catalog(), spec_err);
    ensure_airwalker_texture(scene);
    anim_worker_.start(&anim_world_, smash_loaded_ ? &smash_world_ : nullptr);
  } else if (smash_loaded_) {
    anim_worker_.start(nullptr, &smash_world_);
  }
}

void ForzaTechWorldLife::on_world_stream_swapped(carview::SceneHost& scene) {
  anim_dirty_ = true, skid_cache_.dirty = true, particle_cache_.dirty = true;
  if (anim_loaded_) {
    anim_worker_.request_invalidate_ground_cache();
    if (anim_loaded_ && !spec_verts_.empty()) scene.set_spectator_mesh(spec_verts_, spec_shadows_);
  }
  if (smash_loaded_ && !auth_world_oids_) {
    auto* sr = scene.showroom();
    const auto broken = smash_world_.broken_hidden_positions();
    if (sr && broken) {
      const double ox = sr->world_origin_x(), oz = sr->world_origin_z();
      for (const auto& h : *broken) {
        const double dx = double(h.pos[0]) - ox, dz = double(h.pos[2]) - oz;
        if (!h.persistent || dx * dx + dz * dz > 1600.0 * 1600.0) continue;
        (void)sr->hide_world_props_near(h.pos, h.radius, /*persistent=*/true, /*broad=*/true);
      }
    }
  }
}

void ForzaTechWorldLife::set_active_route(int route) {
  if (smash_loaded_) smash_world_.set_active_route(route);
  anim_dirty_ = true;
}

void ForzaTechWorldLife::trigger_collision_vfx(const double pos[3], const float normal[3], const float vel[3],
                                               float rel_speed_mps, bool should_spark, bool glass_shatter) {
  if (!vfx_atlas_ready_ || showroom_mode_ || auth_particles_active_) return;
  const std::array<float, 3> p{float(pos[0]), float(pos[1]), float(pos[2])}, n{normal[0], normal[1], normal[2]},
      v{vel[0], vel[1], vel[2]};
  particle_sys_.spawn_collision_impact(p, n, v, rel_speed_mps, should_spark);
  if (glass_shatter) particle_sys_.spawn_glass_shatter(p, v, n);
}

uint32_t ForzaTechWorldLife::alloc_skid_slot(uint64_t sid, uint32_t fallback_ci) {
  if (fallback_ci == 0u) {
    if (skid_slot_ids_[0] != sid) skid_sys_.break_vehicle(0u), skid_slot_ids_[0] = sid;
    skid_slot_stamp_[0] = skid_frame_stamp_;
    return 0u;
  }
  constexpr uint32_t kCap = static_cast<uint32_t>(world::SkidMarkSystem::kMaxSkidVehicles);
  for (uint32_t s = 1u; s < kCap; ++s) {
    if (skid_slot_ids_[s] == sid && sid != 0u) {
      skid_slot_stamp_[s] = skid_frame_stamp_;
      return s;
    }
  }
  uint32_t victim = 1u;
  for (uint32_t s = 1u; s < kCap; ++s) {
    if (skid_slot_ids_[s] == 0u) {
      victim = s;
      break;
    }
    if (skid_slot_stamp_[s] < skid_slot_stamp_[victim]) victim = s;
  }
  skid_sys_.break_vehicle(victim);
  skid_slot_ids_[victim] = sid;
  skid_slot_stamp_[victim] = skid_frame_stamp_;
  return victim;
}

world::WheelVfxInput ForzaTechWorldLife::build_wheel_vfx(const ShiftCarState& cs, const drive::Quat& q,
                                                         const std::array<float, 3>& surf_n,
                                                         const std::array<float, 3>& wcentre, float wrad_default,
                                                         size_t wi, const drive::Ground* ground,
                                                         bool& out_want_skid) const {
  const ShiftWheelState& wh = cs.wheels[wi];
  const float wrad = (wh.radius > 0.22f && wh.radius < 0.75f) ? wh.radius : wrad_default;
  // Include live suspension hub height wcentre[1] so wheel bottom stays at road level under braking/pitch.
  const drive::Vec3 ofs = drive::rotate(q, {double(wcentre[0]), double(wcentre[1]) - double(wrad), double(wcentre[2])});
  const double csn = std::cos(double(wh.steer_rad));
  const double ssn = std::sin(double(wh.steer_rad));
  const drive::Vec3 wfwd = drive::rotate(q, {ssn, 0.0, csn});
  const drive::Vec3 wright = drive::rotate(q, {csn, 0.0, -ssn});
  world::WheelVfxInput wv{};
  wv.grounded = (wh.contact != 0u);
  const bool have_guest_contact = (wh.has_contact_pos != 0u) && std::isfinite(wh.contact_pos[0]) &&
                                  std::isfinite(wh.contact_pos[1]) && std::isfinite(wh.contact_pos[2]);
  const double wx = have_guest_contact ? double(wh.contact_pos[0]) : (cs.position[0] + ofs.x);
  const double wy = have_guest_contact ? double(wh.contact_pos[1]) : (cs.position[1] + ofs.y);
  const double wz = have_guest_contact ? double(wh.contact_pos[2]) : (cs.position[2] + ofs.z);
  wv.contact_pos = {float(wx), float(wy), float(wz)};
  const float cn_len2 = wh.contact_normal[0] * wh.contact_normal[0] + wh.contact_normal[1] * wh.contact_normal[1] +
                        wh.contact_normal[2] * wh.contact_normal[2];
  if (have_guest_contact && cn_len2 > 0.25f) {
    const float inv_n = 1.0f / std::sqrt(cn_len2);
    wv.surface_normal = {wh.contact_normal[0] * inv_n, wh.contact_normal[1] * inv_n, wh.contact_normal[2] * inv_n};
  } else {
    wv.surface_normal = surf_n;
  }
  wv.wheel_right = {float(wright.x), float(wright.y), float(wright.z)};
  wv.wheel_forward = {float(wfwd.x), float(wfwd.y), float(wfwd.z)};
  wv.tyre_width_m = (wi < 2u) ? 0.24f : 0.28f;
  wv.slip_combined = std::hypot(wh.slip_ratio, wh.slip_angle);
  wv.wheel_speed_mps = std::fabs(wh.omega_rad_s * wrad);
  wv.surface_index = int(wh.surface_index);
  bool offroad = false;
  fh1_surfaces_.fill_wheel_surface_vfx(wh.surface_index, surface_table_, wv.surface, offroad);
  out_want_skid = wv.grounded && wv.surface_normal[1] > 0.5f &&
                  (wv.slip_combined >= 0.55f || (offroad && wv.wheel_speed_mps > 1.2f));
  if (!out_want_skid || have_guest_contact || !ground) return wv;
  drive::Hit hit{};
  if (!ground->raycast({wx, wy + 0.65, wz}, {0.0, -1.0, 0.0}, 1.40, hit)) return wv;
  const double gy = (wy + 0.65) - hit.distance;
  if (std::fabs(gy - wy) <= 0.45 && hit.normal.y > 0.5) {
    // SkidMarkSystem::build_geometry already lifts by kSkidLiftM (8 mm) along surface_normal — no double lift.
    wv.contact_pos[1] = float(gy);
    wv.surface_normal = {float(hit.normal.x), float(hit.normal.y), float(hit.normal.z)};
  }
  return wv;
}

void ForzaTechWorldLife::step_vehicles_vfx(const ShiftFrameDesc& frame, float dt, const drive::Ground* ground,
                                           carview::SceneHost& scene) {
  if (!frame.cars || frame.car_count == 0u) return;
  const ShiftCarState& p0 = frame.cars[0];
  const bool auth_skids = (frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_SKIDMARKS) != 0u;
  const bool auth_particles = (frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_PARTICLES) != 0u;
  if (has_prev_player_) {
    const double dx = p0.position[0] - prev_player_x_, dz = p0.position[2] - prev_player_z_;
    if (dx * dx + dz * dz > 400.0) {
      skid_sys_.clear();
      skid_slot_ids_.fill(0u);
      skid_slot_stamp_.fill(0u);
      particle_sys_.clear();
      crowd_flashes_.reset();
      skid_cache_.dirty = true;
      particle_cache_.dirty = true;
    }
  }
  prev_player_x_ = p0.position[0];
  prev_player_z_ = p0.position[2];
  has_prev_player_ = true;
  if (auth_particles) {
    if (auth_skids) return;
  }
  ++skid_frame_stamp_;
  const uint32_t max_cars =
      std::min<uint32_t>(frame.car_count, static_cast<uint32_t>(world::SkidMarkSystem::kMaxSkidVehicles));
  for (uint32_t ci = 0; ci < max_cars; ++ci) {
    const ShiftCarState& cs = frame.cars[ci];
    if (ci > 0u) {
      const double dx = cs.position[0] - p0.position[0];
      const double dz = cs.position[2] - p0.position[2];
      if (dx * dx + dz * dz > 120.0 * 120.0) continue;
    }
    const uint32_t skid_slot = alloc_skid_slot(cs.stable_id ? cs.stable_id : uint64_t(ci + 1u), ci);
    const drive::Quat q{cs.orientation_quat[0], cs.orientation_quat[1], cs.orientation_quat[2], cs.orientation_quat[3]};
    const drive::Vec3 cup = drive::rotate(q, {0.0, 1.0, 0.0});
    const std::array<float, 3> surf_n = (cup.y >= 0.45) ? std::array<float, 3>{float(cup.x), float(cup.y), float(cup.z)}
                                                        : std::array<float, 3>{0.0f, 1.0f, 0.0f};
    const float speed_mps =
        std::sqrt(cs.velocity[0] * cs.velocity[0] + cs.velocity[1] * cs.velocity[1] + cs.velocity[2] * cs.velocity[2]);
    if (ci > 0u && speed_mps < 0.5f) continue;
    const drive::Vec3 cfwd = drive::rotate(q, {0.0, 0.0, 1.0});
    const drive::Vec3 cright = drive::rotate(q, {1.0, 0.0, 0.0});
    world::VehicleVfxInput vfx_in{};
    vfx_in.vehicle_slot = skid_slot;
    vfx_in.car_pos = {float(cs.position[0]), float(cs.position[1]), float(cs.position[2])};
    vfx_in.car_vel = {cs.velocity[0], cs.velocity[1], cs.velocity[2]};
    vfx_in.car_forward = {float(cfwd.x), float(cfwd.y), float(cfwd.z)};
    vfx_in.car_right = {float(cright.x), float(cright.y), float(cright.z)};
    vfx_in.car_up = surf_n;
    vfx_in.norm_rpm = std::clamp(cs.rpm_norm, 0.0f, 1.0f);
    vfx_in.throttle = std::clamp(cs.throttle, 0.0f, 1.0f);
    if (!auth_particles && cs.backfire_pulse != 0u) {
      vfx_in.backfire_level = 2, vfx_in.audio_backfire_pulses = cs.backfire_pulse;
      const auto tips = (ci == 0u) ? scene.car_exhaust_tips_local(0u) : std::vector<std::array<float, 3>>{};
      if (!tips.empty()) {
        const size_t n = std::min<size_t>(tips.size(), 4u);
        vfx_in.exhaust_tip_count = int(n);
        for (size_t ti = 0; ti < n; ++ti) {
          const drive::Vec3 tw = drive::rotate(q, {double(tips[ti][0]), double(tips[ti][1]), double(tips[ti][2])});
          vfx_in.exhaust_tips[ti] = {float(cs.position[0] + tw.x), float(cs.position[1] + tw.y),
                                     float(cs.position[2] + tw.z)};
        }
      } else {
        vfx_in.exhaust_tip_count = 1;
        vfx_in.exhaust_tips[0] = {float(cs.position[0] - cfwd.x * 1.85 + cright.x * 0.40 - cup.x * 0.05),
                                  float(cs.position[1] - cfwd.y * 1.85 + cright.y * 0.40 - cup.y * 0.05),
                                  float(cs.position[2] - cfwd.z * 1.85 + cright.z * 0.40 - cup.z * 0.05)};
      }
    }
    if (ci == 0u && !player_wheel_geom_cached_ && scene.loaded_car_asset_count() > 0u) {
      player_wheel_geom_cached_ = scene.car_wheel_geometry(0u, player_wcentres_, player_wrad_);
    }
    const float wrad_default = (ci == 0u) ? player_wrad_ : 0.33f;
    for (size_t wi = 0; wi < 4u; ++wi) {
      bool want_skid = false;
      const auto& wl = cs.wheels[wi].local_centre;
      const bool has_local = (wl[0] * wl[0] + wl[1] * wl[1] + wl[2] * wl[2]) > 0.04f;
      const std::array<float, 3> wc = has_local ? std::array<float, 3>{wl[0], wl[1], wl[2]} : player_wcentres_[wi];
      vfx_in.wheels[wi] = build_wheel_vfx(cs, q, surf_n, wc, wrad_default, wi, ground, want_skid);
      if (!auth_skids) {
        if (want_skid) skid_cache_.dirty = true;
        skid_sys_.update_vehicle_wheel(skid_slot, wi, vfx_in.wheels[wi], vfx_time_s_);
      }
    }
    if (!auth_particles) particle_sys_.update_vehicle(vfx_in, dt);
  }
  if (!auth_skids) {
    for (uint32_t s = 1u; s < static_cast<uint32_t>(world::SkidMarkSystem::kMaxSkidVehicles); ++s) {
      if (skid_slot_ids_[s] != 0u && skid_slot_stamp_[s] != skid_frame_stamp_) skid_sys_.break_vehicle(s);
    }
  }
}

void ForzaTechWorldLife::step_smashables(const ShiftFrameDesc& frame, float dt, const drive::Ground* ground,
                                         carview::SceneHost& scene) {
  if (frame.guest_smashables_authoritative != 0u) {
    step_guest_smashables(frame, scene);
    return;
  }
  if (!smash_loaded_ || showroom_mode_ || !ground || !frame.cars || frame.car_count == 0u) return;
  smash_events_.clear();

  const ShiftCarState& p0 = frame.cars[0];
  drive::Vehicle::Pose pose{};
  pose.pos = {p0.position[0], p0.position[1], p0.position[2]};
  pose.vel = {double(p0.velocity[0]), double(p0.velocity[1]), double(p0.velocity[2])};
  if (has_prev_player_ && dt > 1e-4f) {
    const double v2 = pose.vel.x * pose.vel.x + pose.vel.y * pose.vel.y + pose.vel.z * pose.vel.z;
    if (v2 < 0.04) {
      const double fdx = (p0.position[0] - prev_player_x_) / double(dt);
      const double fdz = (p0.position[2] - prev_player_z_) / double(dt);
      if (fdx * fdx + fdz * fdz > 0.25 && fdx * fdx + fdz * fdz < 160000.0) {
        pose.vel = {fdx, 0.0, fdz};
      }
    }
  }
  pose.rot = {double(p0.orientation_quat[0]), double(p0.orientation_quat[1]), double(p0.orientation_quat[2]),
              double(p0.orientation_quat[3])};
  const double disp =
      has_prev_player_ ? std::hypot(p0.position[0] - prev_player_x_, p0.position[2] - prev_player_z_) : 0.0;
  if (disp > 1.8 && disp < 30.0) {
    const int n_sub = std::clamp(int(std::ceil(disp / 1.5)), 2, 8);
    const float sub_dt = dt / float(n_sub);
    for (int s = 1; s <= n_sub; ++s) {
      const double t = double(s) / double(n_sub);
      drive::Vehicle::Pose sp = pose;
      sp.pos.x = prev_player_x_ + (p0.position[0] - prev_player_x_) * t;
      sp.pos.z = prev_player_z_ + (p0.position[2] - prev_player_z_) * t;
      smash_proxy_veh_.set_pose(sp);
      smash_world_.step(smash_proxy_veh_, *ground, sub_dt, smash_events_);
    }
  } else {
    smash_proxy_veh_.set_pose(pose);
    smash_world_.step(smash_proxy_veh_, *ground, dt, smash_events_);
  }

  for (uint32_t ci = 1u; ci < frame.car_count; ++ci) {
    const auto proxy = build_smash_proxy(frame.cars[ci], false);
    smash_world_.collide_ai_vehicle(proxy, dt, smash_events_);
  }

  auto* sr = scene.showroom();
  for (const auto& ev : smash_events_) {
    const std::array<float, 3>& fx_pos =
        (ev.impact_pos[0] != 0.0f || ev.impact_pos[1] != 0.0f || ev.impact_pos[2] != 0.0f) ? ev.impact_pos : ev.pos;
    if (sr) {
      const float r = std::max(ev.hide_radius, 2.2f);
      (void)sr->hide_world_props_near(ev.pos, r, /*persistent=*/false, /*broad=*/true);
      const float dx = fx_pos[0] - ev.pos[0], dz = fx_pos[2] - ev.pos[2];
      if (dx * dx + dz * dz > 0.25f) {
        (void)sr->hide_world_props_near(fx_pos, r, /*persistent=*/false, /*broad=*/true);
      }
    }
    particle_sys_.spawn_smashable_burst(ev.prop_stem, fx_pos, ev.impulse_vel, ev.surface_type_index,
                                        std::max(ev.closing_speed_mps, 6.0f));
  }
  const auto respawned = smash_world_.consume_respawned_hidden();
  if (sr) {
    for (const auto& r : respawned) {
      (void)sr->unhide_world_props_near(r.pos, r.radius);
    }
  }
  step_discount_signs(p0, pose, dt, scene);
}

void ForzaTechWorldLife::step_discount_signs(const ShiftCarState& player, const drive::Vehicle::Pose& pose, float dt,
                                             carview::SceneHost& scene) {
  if (!collectibles_loaded_ || showroom_mode_) return;
  const double vx = pose.vel.x, vy = pose.vel.y, vz = pose.vel.z;
  const double spd = std::sqrt(vx * vx + vz * vz);
  const double moved = has_prev_player_
                           ? std::hypot(player.position[0] - prev_player_x_, player.position[2] - prev_player_z_)
                           : (spd * double(dt));
  if (spd < 0.15 && moved < 0.05) return;

  const drive::Vec3 fwd = drive::rotate(pose.rot, {0.0, 0.0, 1.0});
  const double flen = std::hypot(fwd.x, fwd.z);
  const freeroam::SweptCarFootprint car_fp{player.position[0],
                                           player.position[1],
                                           player.position[2],
                                           flen > 1e-4 ? fwd.x / flen : 0.0,
                                           flen > 1e-4 ? fwd.z / flen : 1.0,
                                           0.98,
                                           2.30,
                                           std::max(spd, moved / std::max(double(dt), 1e-3)),
                                           std::min(moved, 18.0)};

  auto* sr = scene.showroom();
  const std::array<float, 3> car_vel{float(vx), float(vy), float(vz)};
  for (size_t i = 0; i < collectibles_.signs.size() && i < sign_smashed_.size(); ++i) {
    if (sign_smashed_[i]) continue;
    const auto& p = collectibles_.signs[i].at;
    const double dx = p.x - car_fp.x;
    const double dz = p.z - car_fp.z;
    if (dx * dx + dz * dz > 28.0 * 28.0) continue;
    const freeroam::BoardHitBox box{
        p.x,
        p.y,
        p.z,
        {p.x_axis[0], p.x_axis[2]},
        {p.z_axis[0], p.z_axis[2]},
        freeroam::kSignBoardHalfWidth,
        freeroam::kSignBoardHalfDepth,
        freeroam::kSignHeightTolerance,
    };
    if (!freeroam::test_board_obb_hit(car_fp, box, freeroam::kSignBreakSpeed)) continue;
    sign_smashed_[i] = 1u;
    const std::array<float, 3> spos{float(p.x), float(p.y), float(p.z)};
    const std::array<float, 3> ax{float(p.x_axis[0]), float(p.x_axis[1]), float(p.x_axis[2])};
    const std::array<float, 3> ay{float(p.y_axis[0]), float(p.y_axis[1]), float(p.y_axis[2])};
    const std::array<float, 3> az{float(p.z_axis[0]), float(p.z_axis[1]), float(p.z_axis[2])};
    if (sr) (void)sr->hide_world_props_near(spos, 3.5f, /*persistent=*/true, /*broad=*/true);
    if (smash_loaded_) {
      smash_world_.record_hidden_prop(spos, 3.5f);
      (void)smash_world_.spawn_flyer_shatter(spos, ax, ay, az, car_vel);
    }
    const std::array<float, 3> burst_pos{spos[0], spos[1] + 0.9f, spos[2]};
    particle_sys_.spawn_smashable_burst("flyer", burst_pos, car_vel, 60, float(std::max(spd, 8.0)));
  }
}

void ForzaTechWorldLife::push_debris_mesh(bool mesh_updated, carview::SceneHost& scene) {
  constexpr uint32_t kSmashTexBase = 0xC0000000u;
  auto* sr = scene.showroom();
  if (sr && !showroom_mode_) {
    std::vector<std::shared_ptr<carview::WorldTextureData>> ready_tex;
    std::vector<uint32_t> failed_tex;
    anim_worker_.take_ready_smash_textures(ready_tex, failed_tex);
    if (!ready_tex.empty()) mesh_updated = true;
    for (auto& d : ready_tex) {
      if (!d) continue;
      const uint32_t raw_rec = d->record & ~kSmashTexBase;
      sr->queue_deferred_world_texture(std::move(d));
      smash_tex_uploaded_.insert(raw_rec);
      smash_tex_requested_.erase(raw_rec);
    }
    for (uint32_t f : failed_tex) {
      smash_tex_failed_.insert(f);
      smash_tex_requested_.erase(f);
    }
  }
  const bool has_smash_debris = smash_loaded_ && !showroom_mode_ && smash_world_.active_dynamic_count() > 0u;
  if (!has_smash_debris && !mesh_updated && !had_debris_) return;
  debris_tris_.clear();
  if (has_smash_debris) {
    smash_world_.build_debris_mesh(debris_tris_);
    resolve_smash_debris_textures(sr, debris_tris_);
  }
  if (!anim_debris_.empty()) {
    ensure_airwalker_texture(scene);
    debris_tris_.insert(debris_tris_.end(), anim_debris_.begin(), anim_debris_.end());
  }
  had_debris_ = has_smash_debris;
  scene.set_debris_mesh(debris_tris_);
}

void ForzaTechWorldLife::push_world_anim(const ShiftFrameDesc& frame, const drive::Ground* ground,
                                         const std::shared_ptr<const drive::Ground>& ground_shared,
                                         carview::Renderer& renderer, carview::SceneHost& scene, WorldLifeTiming* wt) {
  WorldAnimResult& done = anim_result_scratch_;
  bool mesh_updated = false, pgeo_updated = false;
  if (anim_loaded_ && anim_worker_.try_take_result(anim_result_scratch_)) {
    if (done.has_specs) {
      spec_verts_.swap(done.spec_verts), spec_shadows_.swap(done.spec_shadows);
      if (should_upload_spectator_mesh(had_spectators_, spec_verts_.size())) {
        const auto ts0 = WorldLifeTiming::Clock::now();
        const void* pv = done.packed_spec_bytes.empty() ? nullptr : done.packed_spec_bytes.data();
        const carview::PrepackedSpectatorPayload pre{pv, done.packed_spec_count, done.packed_spec_solid,
                                                     done.packed_origin_x, done.packed_origin_z};
        const carview::ScopedPrepackedSpectator guard(pv ? &pre : nullptr);
        scene.set_spectator_mesh(spec_verts_, spec_shadows_, done.visible_spectators);
        if (wt) wt->sp += WorldLifeTiming::ms(ts0, WorldLifeTiming::Clock::now()), wt->nv = spec_verts_.size();
        had_spectators_ = !spec_verts_.empty();
      }
    }
    if (done.has_pgeos) base_pgeo_insts_.swap(done.pgeo_insts), pgeo_updated = true;
    if (done.has_mesh) anim_debris_.swap(done.anim_debris), mesh_updated = true;
  }
  const double ex = frame.eye_d[0], ey = frame.eye_d[1], ez = frame.eye_d[2];
  const double dx = ex - last_anim_eye_[0], dy = ey - last_anim_eye_[1], dz = ez - last_anim_eye_[2];
  const bool eye_moved = (dx * dx + dy * dy + dz * dz) > 225.0;
#ifdef __ANDROID__
  constexpr float kSpecRebuildInterval = 1.0f / 20.0f;
#else
  constexpr float kSpecRebuildInterval = 1.0f / 60.0f;
#endif
  const bool auth_anim_pgeo = (frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_ANIM_PGEO) != 0u;
  const bool auth_crowds = (frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_CROWDS) != 0u;
  if (auth_anim_pgeo && !base_pgeo_insts_.empty()) {
    base_pgeo_insts_.clear();
    pgeo_updated = true;
  }
  const bool rebuild_specs =
      anim_loaded_ &&
      (anim_dirty_ || (!frame.is_paused && !frame.is_rewinding && anim_accum_s_ >= kSpecRebuildInterval));
  const bool rebuild_mesh =
      anim_loaded_ && (anim_dirty_ || (!frame.is_paused && (mesh_accum_s_ >= (1.0f / 30.0f) || eye_moved)));
  if ((rebuild_specs || rebuild_mesh) && !anim_worker_.is_busy()) {
    WorldAnimJob job{};
    job.eye_x = ex;
    job.eye_y = ey;
    job.eye_z = ez;
    job.real_time_sec = frame.real_time_sec;
    job.rebuild_specs = rebuild_specs;
    job.auth_crowds = auth_crowds;
    job.guest_crowds = auth_crowds ? guest_crowds_ : nullptr;
    job.rebuild_pgeos = rebuild_mesh && !auth_anim_pgeo;
    job.rebuild_mesh = rebuild_mesh, job.ground = ground_shared;
    if (auto* sr = scene.showroom()) job.origin_x = sr->world_origin_x(), job.origin_z = sr->world_origin_z();
    if (rebuild_specs) {
      const float spd = (frame.cars && frame.car_count > 0u) ? std::fabs(frame.cars[0].speed_mps) : 0.0f;
      job.frustum = build_crowd_frustum_from_frame(frame, renderer.reverse_z(), 18.0f + spd * 0.18f);
    }
    if (anim_worker_.try_submit(std::move(job))) {
      last_anim_eye_ = {ex, ey, ez};
      if (rebuild_specs) anim_accum_s_ = std::min(anim_accum_s_ - kSpecRebuildInterval, kSpecRebuildInterval);
      if (rebuild_mesh) mesh_accum_s_ = 0.0f, anim_dirty_ = false;
    }
  }
  const bool has_runtime_pgeos = anim_loaded_ && !showroom_mode_ &&
                                 ((frame.checkpoints && frame.checkpoint_count > 0u) ||
                                  (frame.animated_objects && frame.animated_object_count > 0u));
  const uint32_t rt_obj_count = has_runtime_pgeos ? (frame.checkpoint_count + frame.animated_object_count) : 0u;
  const uint64_t rt_sig = has_runtime_pgeos ? hash_runtime_pgeo_state(frame) : 0u;
  const bool rt_changed = (rt_sig != last_runtime_pgeo_sig_);
  const bool pulse_due = has_runtime_pgeos && should_refresh_pgeo_pulse(frame, pgeo_pulse_accum_s_, rt_changed);
  const bool auth_needs_clear = auth_anim_pgeo && !has_runtime_pgeos && !pgeo_insts_.empty();
  const float pgeo_dt = (frame.is_paused || frame.is_rewinding) ? 0.0f : std::clamp(frame.dt_sec, 0.001f, 0.05f);
  if (should_refresh_runtime_pgeos(pgeo_updated, auth_needs_clear, had_runtime_pgeos_ != has_runtime_pgeos,
                                   last_runtime_pgeo_count_, rt_obj_count, rt_changed, pulse_due, pgeo_anim_accum_s_,
                                   pgeo_dt)) {
    const size_t base_n = auth_anim_pgeo ? 0u : base_pgeo_insts_.size();
    const bool copy_base = (pgeo_updated || pgeo_insts_.size() < base_n) && base_n > 0u;
    pgeo_insts_.resize(base_n);
    if (copy_base) std::copy(base_pgeo_insts_.begin(), base_pgeo_insts_.end(), pgeo_insts_.begin());
    if (has_runtime_pgeos || auth_anim_pgeo) append_runtime_pgeos_to(anim_world_.catalog(), frame, ground, pgeo_insts_);
    had_runtime_pgeos_ = has_runtime_pgeos, last_runtime_pgeo_sig_ = rt_sig, last_runtime_pgeo_count_ = rt_obj_count,
    pgeo_pulse_accum_s_ = 0.0f;
    const auto tp0 = WorldLifeTiming::Clock::now();
    scene.set_pgeo_instances(pgeo_insts_, frame.gameplay_phase == SHIFT_GAMEPLAY_PHASE_CUTSCENE ||
                                              (frame.post_fx_flags & SHIFT_POST_FX_CAMERA_CUT) != 0u);
    if (wt) wt->pg += WorldLifeTiming::ms(tp0, WorldLifeTiming::Clock::now()), wt->ni = pgeo_insts_.size();
  }
  const auto td0 = WorldLifeTiming::Clock::now();
  push_debris_mesh(mesh_updated, scene);
  if (wt) wt->db += WorldLifeTiming::ms(td0, WorldLifeTiming::Clock::now());
}
void ForzaTechWorldLife::update_and_push(const ShiftFrameDesc& frame, float tod_hour,
                                         const std::array<float, 3>& wind_dir, const drive::Ground* ground,
                                         std::shared_ptr<const drive::Ground> ground_shared,
                                         carview::Renderer& renderer, carview::SceneHost& scene, char* slow_diag_buf,
                                         size_t slow_diag_cap) {
  WorldLifeTiming wt{};
  if (!showroom_mode_) sync_hidden_world_objects(frame, scene);
  if (anim_loaded_ && !anim_worker_.is_busy() && !kind4_merged_) {
    const auto t0 = WorldLifeTiming::Clock::now();
    auto& cat = const_cast<world::SpectatorCatalog&>(anim_world_.catalog());
    size_t added = 0u;
    if (!world_dir_.empty())
      world::allow_world_kind4_pgeo_scan(true), added = world::load_world_kind4_pgeos(world_dir_, cat);
    else if (vfs_ && !active_world_.empty())
      added = world::load_world_kind4_pgeos_from_vfs(*vfs_, active_world_, cat);
    if (added > 0u) anim_dirty_ = true, kind4_merged_ = true;
    wt.k4 += WorldLifeTiming::ms(t0, WorldLifeTiming::Clock::now());
  }
  const bool auth_particles = (frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_PARTICLES) != 0u;
  auth_particles_active_ = auth_particles;
  const float dt = (frame.is_paused || frame.is_rewinding) ? 0.0f : std::clamp(frame.dt_sec, 0.001f, 0.05f);
  if (dt > 0.0f) {
    vfx_time_s_ += dt, anim_accum_s_ += dt, mesh_accum_s_ += dt, pgeo_pulse_accum_s_ += dt;
    if (!showroom_mode_) {
      step_vehicles_vfx(frame, dt, ground, scene);
      const auto tsm = WorldLifeTiming::Clock::now();
      step_smashables(frame, dt, ground, scene), wt.sm += WorldLifeTiming::ms(tsm, WorldLifeTiming::Clock::now());
      if (!auth_particles) {
        const std::array<float, 3> focus =
            (frame.cars && frame.car_count > 0u)
                ? std::array<float, 3>{float(frame.cars[0].position[0]), float(frame.cars[0].position[1]),
                                       float(frame.cars[0].position[2])}
                : std::array<float, 3>{float(frame.eye_d[0]), float(frame.eye_d[1]), float(frame.eye_d[2])};
        particle_sys_.update_world_emitters(focus, tod_hour, dt);
      }
    }
    if (!auth_particles || particle_sys_.live_count() > 0u) particle_sys_.step(dt, wind_dir, 1.45f);
  }
  if (anim_loaded_ && (frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_CROWDS) != 0u &&
      should_reconcile_guest_crowds(crowd_cache_, frame.crowd_layout_hash, frame.crowd_spectator_count) &&
      should_reconcile_crowd_snapshot(crowd_cache_.valid, crowd_cache_.hash, crowd_cache_.count,
                                      frame.crowd_layout_hash, frame.crowd_spectator_count, crowd_reconcile_accum_s_,
                                      dt)) {
    const auto tcr = WorldLifeTiming::Clock::now();
    const bool force_rebuild = should_force_crowd_rebuild(crowd_cache_, frame.crowd_spectator_count);
    auto next = crowd_pool_.acquire();
    reconcile_guest_crowds(anim_world_.catalog(), frame, false, *next, nullptr);
    guest_crowds_ = std::move(next), crowd_cache_ = {true, frame.crowd_layout_hash, frame.crowd_spectator_count};
    if (force_rebuild) anim_dirty_ = true;
    wt.cr += WorldLifeTiming::ms(tcr, WorldLifeTiming::Clock::now());
  }
  if (scene.has_vfx_pipeline()) {
    const bool auth_skids = (frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_SKIDMARKS) != 0u;
    if (auth_skids) {
      if (should_reconcile_guest_skids(skid_cache_, frame.skid_layout_hash, frame.skid_quad_count)) {
        const auto tsk = WorldLifeTiming::Clock::now();
        reconcile_guest_skidmarks(frame, asphalt_skids_, rut_skids_, nullptr);
        scene.set_skidmarks(asphalt_skids_, rut_skids_);
        skid_cache_ = {false, frame.skid_layout_hash, frame.skid_quad_count};
        wt.sk += WorldLifeTiming::ms(tsk, WorldLifeTiming::Clock::now());
      }
    } else if (const size_t n = skid_sys_.segment_count();
               skid_cache_.dirty || skid_sys_.revision() != last_skid_rev_ || n != skid_cache_.count) {
      skid_sys_.build_geometry(asphalt_skids_, rut_skids_), scene.set_skidmarks(asphalt_skids_, rut_skids_);
      skid_cache_ = {false, 0u, uint32_t(n)}, last_skid_rev_ = skid_sys_.revision();
    }
    const float near_p = frame.near_plane > 0.01f ? frame.near_plane : 0.25f;
    const bool cockpit = (frame.car_count > 0u && frame.cars && frame.cars[0].is_cockpit_view != 0u);
    const std::array<float, 3> eye_f{float(frame.eye_d[0]), float(frame.eye_d[1]), float(frame.eye_d[2])};
    if (auth_particles) {
      const bool aux_live = particle_sys_.live_count() > 0u;
      if (aux_live || had_aux_particles_ ||
          should_reconcile_guest_particles(particle_cache_, frame.particle_layout_hash, frame.particle_count,
                                           frame.particle_emitter_count, near_p, cockpit, eye_f)) {
        const auto tpt = WorldLifeTiming::Clock::now();
        ParticleReconcileDiag pdiag{};
        reconcile_guest_and_aux_particles(vfx_lib_, frame, eye_f, particle_sys_, alpha_sprites_, add_sprites_,
                                          particle_tex_scratch_, &pdiag);
        last_particle_diag_ = std::move(pdiag);
        scene.set_particles(alpha_sprites_, add_sprites_, particle_tex_scratch_, near_p, cockpit);
        had_aux_particles_ = aux_live;
        const bool any_p = !alpha_sprites_.empty() || !add_sprites_.empty();
        particle_cache_ = make_guest_particle_cache_key(any_p, frame.particle_layout_hash, frame.particle_count,
                                                        frame.particle_emitter_count, near_p, cockpit, eye_f);
        wt.pt += WorldLifeTiming::ms(tpt, WorldLifeTiming::Clock::now());
      } else if (frame.particle_count == 0u) {
        last_particle_diag_ = {};
      }
    } else if (particle_sys_.live_count() > 0u || (anim_loaded_ && !showroom_mode_) || particle_cache_.had_particles) {
      last_particle_diag_ = {};
      particle_sys_.build_sprites(eye_f, alpha_sprites_, add_sprites_);
      if (anim_loaded_ && !showroom_mode_) {
        const std::array<double, 3> eye_d{frame.eye_d[0], frame.eye_d[1], frame.eye_d[2]};
        if ((frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_CROWDS) != 0u && guest_crowds_) {
          const auto fr = build_crowd_frustum_from_frame(frame, renderer.reverse_z(), 4.0f);
          crowd_flashes_.update_and_emit_guest(*guest_crowds_, eye_d, fr.active ? &fr : nullptr, tod_hour, dt,
                                               particle_sys_, add_sprites_);
        } else if ((frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_CROWDS) == 0u) {
          std::lock_guard<std::mutex> lock(anim_world_.crowds_mutex());
          crowd_flashes_.update_and_emit(anim_world_.crowds(), eye_d, tod_hour, dt, particle_sys_, add_sprites_);
        }
      }
      scene.set_particles(alpha_sprites_, add_sprites_, particle_sys_.used_textures(), near_p, cockpit);
      particle_cache_.dirty = true;
      particle_cache_.had_particles =
          particle_sys_.live_count() > 0u || !alpha_sprites_.empty() || !add_sprites_.empty();
    }
  }
  push_world_anim(frame, ground, ground_shared, renderer, scene, &wt);
  const double total_wt = WorldLifeTiming::ms(wt.enter, WorldLifeTiming::Clock::now());
  if (total_wt >= 8.0 && slow_diag_buf && slow_diag_cap > 0u) wt.format(slow_diag_buf, slow_diag_cap, total_wt);
  wt.maybe_log();
}

}  // namespace shift::forzatech_render
