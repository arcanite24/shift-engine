#include "forzatech_world_life.h"

#include <algorithm>
#include <cmath>

#include "freeroam/board_smash.h"
#include "render/procedural_vfx.h"
#include "render/scene_host.h"
#include "renderer.h"
#include "rhi/meshlet.h"
#include "shift/core/string_utils.h"
#include "showroom.h"
#include "world/world_backend.h"

namespace shift::forzatech_render {
namespace {

std::filesystem::path find_ci_child(const std::filesystem::path& parent, std::string_view name) {
  std::error_code ec;
  if (parent.empty() || !std::filesystem::is_directory(parent, ec)) return {};
  for (const auto& entry : std::filesystem::directory_iterator(parent, ec)) {
    if (shift::core::iequals_ascii(entry.path().filename().string(), name)) return entry.path();
  }
  return {};
}

void resolve_media_and_world_dirs(const std::filesystem::path& game_root, const std::string& world_name,
                                  std::filesystem::path& out_media, std::filesystem::path& out_world) {
  out_media.clear();
  out_world.clear();
  std::error_code ec;
  if (game_root.empty() || !std::filesystem::is_directory(game_root, ec)) return;
  if (shift::core::iequals_ascii(game_root.filename().string(), "media")) {
    out_media = game_root;
  } else {
    out_media = find_ci_child(game_root, "media");
  }
  if (out_media.empty()) return;
  const auto tracks = find_ci_child(out_media, "tracks");
  if (tracks.empty()) return;
  const std::string want = world_name.empty() ? "colorado" : world_name;
  out_world = find_ci_child(tracks, want);
  if (out_world.empty()) out_world = find_ci_child(tracks, "colorado");
}

void mat4_mul_col(const float a[16], const float b[16], float out[16]) {
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      float sum = 0.0f;
      for (int k = 0; k < 4; ++k) sum += a[k * 4 + r] * b[c * 4 + k];
      out[c * 4 + r] = sum;
    }
  }
}

world::SmashVehicleProxy build_smash_proxy(const ShiftCarState& src, bool is_player) {
  const drive::Quat q{src.orientation_quat[0], src.orientation_quat[1], src.orientation_quat[2],
                      src.orientation_quat[3]};
  const drive::Vec3 fwd = drive::rotate(q, {0.0, 0.0, 1.0});
  const drive::Vec3 right = drive::rotate(q, {1.0, 0.0, 0.0});
  const drive::Vec3 up = drive::rotate(q, {0.0, 1.0, 0.0});
  world::SmashVehicleProxy proxy{};
  proxy.pos = {float(src.position[0]), float(src.position[1]), float(src.position[2])};
  proxy.vel = {src.velocity[0], src.velocity[1], src.velocity[2]};
  proxy.fwd = {float(fwd.x), float(fwd.y), float(fwd.z)};
  proxy.right = {float(right.x), float(right.y), float(right.z)};
  proxy.up = {float(up.x), float(up.y), float(up.z)};
  proxy.half_w = 0.96f;
  proxy.half_h = 0.72f;
  proxy.half_l = 2.25f;
  proxy.mass_kg = 1450.0f;
  proxy.is_player = is_player;
  return proxy;
}

drive::CarParams make_smash_proxy_params() {
  drive::CarParams p{};
  p.mass = 1450.0;
  p.size = {1.92, 1.44, 4.50};
  return p;
}

}  // namespace

ForzaTechWorldLife::ForzaTechWorldLife()
    : surface_table_(drive::SurfacePhysicsTable::make_fh2_offroad_defaults()),
      smash_proxy_veh_(make_smash_proxy_params()) {}

ForzaTechWorldLife::~ForzaTechWorldLife() = default;

void ForzaTechWorldLife::init(const std::filesystem::path& game_root, const std::string& world_name, bool showroom_mode,
                              const world::TodSystem* tod_system, const world::CircuitTrackLighting* lighting,
                              carview::SceneHost& scene) {
  showroom_mode_ = showroom_mode;
  vfx_atlas_ready_ = false;
  anim_loaded_ = false;
  spectator_atlas_ready_ = false;
  smash_loaded_ = false;
  collectibles_loaded_ = false;
  has_prev_player_ = false;
  skids_dirty_ = true;
  anim_dirty_ = true;
  had_debris_ = false;
  last_skid_count_ = 0;
  anim_accum_s_ = 0.0f;
  skid_sys_.clear();
  particle_sys_.clear();
  smash_tex_uploaded_.clear();
  smash_tex_failed_.clear();
  collectibles_ = freeroam::Collectibles{};
  sign_smashed_.clear();

  std::filesystem::path media_dir, world_dir;
  resolve_media_and_world_dirs(game_root, world_name, media_dir, world_dir);

  if (!media_dir.empty()) {
    (void)vfx_lib_.load(media_dir, world_dir, nullptr);
  }
  carview::populate_procedural_vfx_library(vfx_lib_);
  particle_sys_.set_library(&vfx_lib_);
  std::string atlas_err;
  vfx_atlas_ready_ = scene.init_particle_atlas(&vfx_lib_, atlas_err);

  if (showroom_mode || media_dir.empty()) return;

  if (!world_dir.empty()) {
    smash_world_.set_active_route(0);
    smash_loaded_ = smash_world_.load(media_dir, world_dir, nullptr);
  }
  const std::filesystem::path root_for_collectibles = media_dir.parent_path();
  if (!root_for_collectibles.empty() && freeroam::load_collectibles(root_for_collectibles, collectibles_, nullptr)) {
    collectibles_loaded_ = !collectibles_.signs.empty();
    sign_smashed_.assign(collectibles_.signs.size(), 0u);
  }

  world::TrackPostConfig anim_post_cfg = tod_system ? tod_system->post_config : world::TrackPostConfig{};
  if (!tod_system && lighting && lighting->parsed) {
    for (int k = 0; k < 3; ++k) {
      anim_post_cfg.crowd_dark[k] = lighting->crowd_dark_rgb[size_t(k)];
      anim_post_cfg.crowd_light[k] = lighting->crowd_light_rgb[size_t(k)];
    }
    anim_post_cfg.crowd_sprite_distance = lighting->crowd_sprite_dist;
  }
  if (anim_world_.init(media_dir, anim_post_cfg, nullptr, world_dir)) {
    anim_loaded_ = true;
    if (anim_world_.catalog().has_3d_spectators() && !anim_world_.catalog().atlas_rgba.empty()) {
      std::string spec_err;
      spectator_atlas_ready_ = scene.init_spectator_atlas(anim_world_.catalog(), spec_err);
    }
  }
}

void ForzaTechWorldLife::on_world_stream_swapped(carview::SceneHost& scene) {
  anim_dirty_ = true;
  if (anim_loaded_) {
    anim_world_.invalidate_spectator_ground_cache();
    anim_world_.invalidate_grass_ground_cache();
  }
  if (smash_loaded_) {
    auto* sr = scene.showroom();
    const auto broken = smash_world_.broken_hidden_positions();
    if (sr && broken) {
      for (const auto& h : *broken) {
        (void)sr->hide_world_props_near(h.pos, h.radius, /*persistent=*/h.persistent, /*broad=*/true);
      }
    }
  }
}

void ForzaTechWorldLife::step_vehicles_vfx(const ShiftFrameDesc& frame, float dt, carview::SceneHost& scene) {
  if (!frame.cars || frame.car_count == 0u) return;
  const ShiftCarState& p0 = frame.cars[0];
  if (has_prev_player_) {
    const double dx = p0.position[0] - prev_player_x_;
    const double dz = p0.position[2] - prev_player_z_;
    if (dx * dx + dz * dz > 400.0) {
      skid_sys_.clear();
      particle_sys_.clear();
      skids_dirty_ = true;
    }
  }
  prev_player_x_ = p0.position[0];
  prev_player_z_ = p0.position[2];
  has_prev_player_ = true;

  const uint32_t max_cars =
      std::min<uint32_t>(frame.car_count, static_cast<uint32_t>(world::SkidMarkSystem::kMaxSkidVehicles));
  for (uint32_t ci = 0; ci < max_cars; ++ci) {
    const ShiftCarState& cs = frame.cars[ci];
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
    vfx_in.vehicle_slot = ci;
    vfx_in.car_pos = {float(cs.position[0]), float(cs.position[1]), float(cs.position[2])};
    vfx_in.car_vel = {cs.velocity[0], cs.velocity[1], cs.velocity[2]};
    vfx_in.car_forward = {float(cfwd.x), float(cfwd.y), float(cfwd.z)};
    vfx_in.car_right = {float(cright.x), float(cright.y), float(cright.z)};
    vfx_in.car_up = surf_n;
    vfx_in.exhaust_tip_count = 0;

    std::array<std::array<float, 3>, 4> wcentres = player_wcentres_;
    float wrad_default = 0.33f;
    if (ci == 0u) {
      if (!player_wheel_geom_cached_ && scene.loaded_car_asset_count() > 0u) {
        player_wheel_geom_cached_ = scene.car_wheel_geometry(0u, player_wcentres_, player_wrad_);
      }
      wcentres = player_wcentres_;
      wrad_default = player_wrad_;
    }

    for (size_t wi = 0; wi < 4u; ++wi) {
      const ShiftWheelState& wh = cs.wheels[wi];
      const float wrad = (wh.radius > 0.22f && wh.radius < 0.75f) ? wh.radius : wrad_default;
      const double lx = double(wcentres[wi][0]);
      const double lz = double(wcentres[wi][2]);
      const drive::Vec3 ofs = drive::rotate(q, {lx, -double(wrad), lz});
      const double csn = std::cos(double(wh.steer_rad));
      const double ssn = std::sin(double(wh.steer_rad));
      const drive::Vec3 wfwd = drive::rotate(q, {ssn, 0.0, csn});
      const drive::Vec3 wright = drive::rotate(q, {csn, 0.0, -ssn});

      world::WheelVfxInput wv{};
      wv.grounded = (wh.contact != 0u);
      wv.contact_pos = {float(cs.position[0] + ofs.x), float(cs.position[1] + ofs.y), float(cs.position[2] + ofs.z)};
      wv.surface_normal = surf_n;
      wv.wheel_right = {float(wright.x), float(wright.y), float(wright.z)};
      wv.wheel_forward = {float(wfwd.x), float(wfwd.y), float(wfwd.z)};
      wv.tyre_width_m = (wi < 2u) ? 0.24f : 0.28f;
      wv.slip_combined = std::hypot(wh.slip_ratio, wh.slip_angle);
      wv.wheel_speed_mps = std::fabs(wh.omega_rad_s * wrad);
      wv.surface_index = int(wh.surface_index);

      const drive::SurfacePhysicsEntry wsurf = surface_table_.classify_from_ground_material(wh.surface_index, true);
      const bool offroad = (wsurf.dust_weight > 0.35f) || (wh.surface_index >= 6u && wh.surface_index != 64u);
      wv.surface.skid_r = offroad ? 86u : 20u;
      wv.surface.skid_g = offroad ? 72u : 20u;
      wv.surface.skid_b = offroad ? 54u : 22u;
      wv.surface.skid_a = 215u;
      wv.surface.skid_texture_index = offroad ? 1 : 0;
      wv.surface.skid_min_intensity = 0.25f;
      wv.surface.smoke_weight = offroad ? 0.0f : std::max(wsurf.smoke_weight, 0.85f);
      wv.surface.dust_weight = offroad ? std::max(wsurf.dust_weight, 0.70f) : wsurf.dust_weight;
      if (wsurf.category == drive::SurfaceCategory::kDirt || wsurf.category == drive::SurfaceCategory::kVineyard) {
        wv.surface.dirt_weight = 0.85f;
      } else if (wsurf.category == drive::SurfaceCategory::kGravelTrap) {
        wv.surface.gravel_weight = 0.85f;
      } else if (wsurf.category == drive::SurfaceCategory::kGrass) {
        wv.surface.grass_weight = 0.80f;
        wv.surface.leaf_weight = 0.35f;
      }

      vfx_in.wheels[wi] = wv;
      if (wv.grounded && wv.slip_combined >= wv.surface.skid_min_intensity) {
        skids_dirty_ = true;
      }
      skid_sys_.update_vehicle_wheel(ci, wi, wv, vfx_time_s_);
    }
    particle_sys_.update_vehicle(vfx_in, dt);
  }
}

void ForzaTechWorldLife::step_smashables(const ShiftFrameDesc& frame, float dt, const drive::Ground* ground,
                                         carview::SceneHost& scene) {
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
  smash_proxy_veh_.set_pose(pose);
  smash_world_.step(smash_proxy_veh_, *ground, dt, smash_events_);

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
  const double vx = pose.vel.x;
  const double vy = pose.vel.y;
  const double vz = pose.vel.z;
  const double spd = std::sqrt(vx * vx + vz * vz);
  const double moved = has_prev_player_
                           ? std::hypot(player.position[0] - prev_player_x_, player.position[2] - prev_player_z_)
                           : (spd * double(dt));
  if (spd < 0.15 && moved < 0.05) return;

  const drive::Vec3 fwd = drive::rotate(pose.rot, {0.0, 0.0, 1.0});
  const double flen = std::hypot(fwd.x, fwd.z);
  const freeroam::SweptCarFootprint car_fp{
      player.position[0],
      player.position[1],
      player.position[2],
      flen > 1e-4 ? fwd.x / flen : 0.0,
      flen > 1e-4 ? fwd.z / flen : 1.0,
      0.98,
      2.30,
      std::max(spd, moved / std::max(double(dt), 1e-3)),
      std::min(moved, 18.0),
  };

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

void ForzaTechWorldLife::push_world_anim(const ShiftFrameDesc& frame, const drive::Ground* ground,
                                         carview::Renderer& renderer, carview::SceneHost& scene) {
  const double ex = frame.eye_d[0];
  const double ey = frame.eye_d[1];
  const double ez = frame.eye_d[2];
  const double move_dx = ex - last_anim_eye_[0];
  const double move_dy = ey - last_anim_eye_[1];
  const double move_dz = ez - last_anim_eye_[2];
  const bool eye_moved = (move_dx * move_dx + move_dy * move_dy + move_dz * move_dz) > 0.25;
  const bool rebuild_anim = anim_loaded_ && !showroom_mode_ &&
                            (anim_dirty_ || (!frame.is_paused && (anim_accum_s_ >= (1.0f / 60.0f) || eye_moved)));
  if (rebuild_anim) {
    anim_dirty_ = false;
    anim_accum_s_ = 0.0f;
    last_anim_eye_ = {ex, ey, ez};
    world::SpectatorFrustum frustum{};
    if (const auto* sr = scene.showroom()) {
      float clip[16], planes[6][4];
      mat4_mul_col(sr->frame().view_projection, sr->world_transform(), clip);
      shift::rhi::extract_frustum_planes(clip, planes);
      for (size_t i = 0; i < 4u; ++i) std::copy_n(planes[i], 4u, frustum.planes[i].begin());
      std::copy_n(planes[renderer.reverse_z() ? 5 : 4], 4u, frustum.planes[4].begin());
      frustum.origin_x = sr->world_origin_x();
      frustum.origin_z = sr->world_origin_z();
      frustum.active = true;
    }
    spec_verts_.clear();
    spec_shadows_.clear();
    anim_world_.build_spectator_mesh(ex, ey, ez, frame.real_time_sec, ground, spec_verts_, &spec_shadows_, &frustum,
                                     nullptr);
    scene.set_spectator_mesh(spec_verts_, spec_shadows_);

    pgeo_insts_.clear();
    anim_debris_.clear();
    anim_world_.build_pgeo_instances(ex, ey, ez, frame.real_time_sec, ground, pgeo_insts_, anim_debris_);
    scene.set_pgeo_instances(pgeo_insts_);
    anim_world_.build_mesh(ex, ey, ez, frame.real_time_sec, ground, anim_debris_, /*include_grass=*/false,
                           /*skip_rigid_pgeo=*/true);
  }
  const bool has_smash_debris = smash_loaded_ && !showroom_mode_ && smash_world_.active_dynamic_count() > 0u;
  if (has_smash_debris || rebuild_anim || had_debris_) {
    debris_tris_.clear();
    if (has_smash_debris) {
      smash_world_.build_debris_mesh(debris_tris_);
      // SmashableWorld emits raw colorado.pvs texture table indices, whereas
      // OpenWorldBackend keys Showroom::world_textures_ by hex texture ID (and
      // 0x80000000|rec for bundle textures). Remap smashable textures into a
      // disjoint 0xC0000000|rec namespace and upload via SmashableWorld::read_texture
      // so smashed signs never collide with unrelated world foliage textures.
      constexpr uint32_t kSmashTexBase = 0xC0000000u;
      auto* sr = scene.showroom();
      for (auto& v : debris_tris_) {
        const uint32_t raw_rec = v.texture_record;
        if (raw_rec == carview::kNoWorldTexture) continue;
        if (smash_tex_uploaded_.count(raw_rec) != 0u && sr &&
            sr->has_or_queued_world_texture(kSmashTexBase | raw_rec)) {
          v.texture_record = kSmashTexBase | raw_rec;
          continue;
        }
        if (smash_tex_failed_.count(raw_rec) != 0u || !sr) {
          v.texture_record = carview::kNoWorldTexture;
          continue;
        }
        fh1::WorldTexture wt;
        if (smash_world_.read_texture(raw_rec, wt, nullptr) && !wt.blocks.levels.empty()) {
          auto d = std::make_shared<carview::WorldTextureData>();
          d->record = kSmashTexBase | raw_rec;
          d->srgb = wt.format.gamma;
          d->cutout_alpha = fh1::world_texture_has_cutout(wt) ? 1 : 0;
          d->texture.format = cars::bake::TextureFormat(uint32_t(wt.blocks.format));
          d->texture.swizzle = wt.blocks.swizzle;
          d->texture.levels.reserve(wt.blocks.levels.size());
          for (auto& lvl : wt.blocks.levels) {
            d->texture.levels.push_back({lvl.width, lvl.height, std::move(lvl.blocks)});
          }
          sr->queue_deferred_world_texture(std::move(d));
          smash_tex_uploaded_.insert(raw_rec);
          v.texture_record = kSmashTexBase | raw_rec;
        } else {
          smash_tex_failed_.insert(raw_rec);
          v.texture_record = carview::kNoWorldTexture;
        }
      }
    }
    if (!anim_debris_.empty()) {
      debris_tris_.insert(debris_tris_.end(), anim_debris_.begin(), anim_debris_.end());
    }
    had_debris_ = !debris_tris_.empty();
    scene.set_debris_mesh(debris_tris_);
  }
}

void ForzaTechWorldLife::update_and_push(const ShiftFrameDesc& frame, float tod_hour,
                                         const std::array<float, 3>& wind_dir, const drive::Ground* ground,
                                         carview::Renderer& renderer, carview::SceneHost& scene) {
  const float dt = frame.is_paused ? 0.0f : std::clamp(frame.dt_sec, 0.001f, 0.05f);
  if (dt > 0.0f) {
    vfx_time_s_ += dt;
    anim_accum_s_ += dt;
    if (!showroom_mode_) {
      step_vehicles_vfx(frame, dt, scene);
      step_smashables(frame, dt, ground, scene);
      const std::array<float, 3> focus =
          (frame.cars && frame.car_count > 0u)
              ? std::array<float, 3>{float(frame.cars[0].position[0]), float(frame.cars[0].position[1]),
                                     float(frame.cars[0].position[2])}
              : std::array<float, 3>{float(frame.eye_d[0]), float(frame.eye_d[1]), float(frame.eye_d[2])};
      particle_sys_.update_world_emitters(focus, tod_hour, dt);
    }
    particle_sys_.step(dt, wind_dir, 1.45f);
  }

  if (scene.has_vfx_pipeline()) {
    const size_t seg_count = skid_sys_.segment_count();
    if (skids_dirty_ || seg_count != last_skid_count_) {
      skid_sys_.build_geometry(asphalt_skids_, rut_skids_);
      scene.set_skidmarks(asphalt_skids_, rut_skids_);
      last_skid_count_ = seg_count;
      skids_dirty_ = false;
    }
    const bool has_live_particles = particle_sys_.live_count() > 0u;
    if (has_live_particles || had_particles_) {
      const std::array<float, 3> eye_f{float(frame.eye_d[0]), float(frame.eye_d[1]), float(frame.eye_d[2])};
      particle_sys_.build_sprites(eye_f, alpha_sprites_, add_sprites_);
      scene.set_particles(alpha_sprites_, add_sprites_, particle_sys_.used_textures());
      had_particles_ = has_live_particles || !alpha_sprites_.empty() || !add_sprites_.empty();
    }
  }

  push_world_anim(frame, ground, renderer, scene);
}

}  // namespace shift::forzatech_render
