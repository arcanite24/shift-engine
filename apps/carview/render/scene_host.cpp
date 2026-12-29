// Unified Showroom-backed SceneHost implementation (title-agnostic core).
#include "render/scene_host.h"
#include "render/showroom_damage_deform.h"
#include "render/showroom_mirror_override.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "drive/from_bake.h"
#include "render/render_depth.h"
#include "render/scene_host_guest_cloner.h"
#include "render/shadow_cascade_math.h"
#include "render/weather_vfx.h"
#include "render/world_lights.h"
#include "shift/core/string_utils.h"
#include "titles/shared/vfs_carbin_bake.h"
#include "world/open_world_async_streamer.h"

namespace carview {

std::filesystem::path resolve_world_game_root(const void* host_key);

namespace {

std::array<float, 3> transform_pt_4x4(const float m[16], const std::array<float, 3>& p) {
  return {m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12], m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
          m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]};
}

drive::CarLampState build_lamp_state(const GpuCarPose& pose) {
  drive::CarLampState st{};
  if (pose.has_lamp_vectors) {
    const auto& l0 = pose.lamp_vectors.dynamic_lights_amount;
    const auto& l2 = pose.lamp_vectors.dynamic_lights_2;
    const auto& l3 = pose.lamp_vectors.dynamic_lights_3;
    st.brake_on = l0[0] > 0.5f, st.reverse_on = l0[1] > 0.5f, st.ind_left = l0[2], st.ind_right = l0[3];
    st.headlamps_on = l2[0] > 0.5f, st.fullbeam_on = l2[1] > 0.5f, st.drl_on = l2[2] > 0.5f, st.fog_on = l2[3] > 0.5f;
    st.left_ind_active = l3[0] > 0.5f, st.right_ind_active = l3[1] > 0.5f;
    return st;
  }
  st.headlamps_on = pose.headlights_on, st.brake_on = pose.brake_lights_on, st.reverse_on = pose.reverse_lights_on;
  st.left_ind_active = pose.turn_left_on || pose.hazard_on;
  st.right_ind_active = pose.turn_right_on || pose.hazard_on;
  st.ind_left = st.left_ind_active ? 1.0f : 0.0f, st.ind_right = st.right_ind_active ? 1.0f : 0.0f;
  return st;
}
world::TodState synthesize_tod_from_sky(const world::SkyLightingSample& sky) {
  world::TodState t{};
  t.sun_dir = t.sun_object_dir = t.haze_dir = sky.sun_direction;
  t.sun_color = t.car_sun_color = sky.sun_rgb;
  t.ambient_color = sky.ambient_rgb, t.hl_top = sky.sh_top_rgb, t.hl_bottom = sky.sh_bottom_rgb;
  t.car_hl_top = sky.sh_top_rgb;
  t.car_hl_bottom = sky.sh_bottom_rgb;
  t.atmo_top = sky.sky_top_rgb;
  t.atmo_bottom = sky.sky_horizon_rgb;
  t.fog_color = sky.fog_rgb;
  t.fog_start = 150.0f;
  t.fog_density = sky.fog_density * 100.0f;
  const float top_sum = sky.sky_top_rgb[0] + sky.sky_top_rgb[1] + sky.sky_top_rgb[2];
  t.switch_on_lights = (sky.sun_direction[1] < 0.08f || top_sum < 0.30f) ? 1.0f : 0.0f;
  return t;
}

void build_showcase_transform(const ShowcaseRivalGpuPose& rv, double origin_x, double origin_z, float out_m[16]) {
  const float cy = std::cos(rv.yaw_rad), sy = std::sin(rv.yaw_rad);
  const float cp = std::cos(rv.pitch_rad), sp = std::sin(rv.pitch_rad);
  const float cr = std::cos(rv.roll_rad), sr = std::sin(rv.roll_rad);
  const float s = std::clamp(rv.scale, 0.2f, 8.0f);

  float ry[16], rx[16], rz[16], sc[16], m1[16], m2[16];
  motion_math::mat4_identity(ry);
  ry[0] = cy;
  ry[2] = -sy;
  ry[8] = sy;
  ry[10] = cy;
  motion_math::mat4_identity(rx);
  rx[5] = cp;
  rx[6] = sp;
  rx[9] = -sp;
  rx[10] = cp;
  motion_math::mat4_identity(rz);
  rz[0] = cr;
  rz[1] = sr;
  rz[4] = -sr;
  rz[5] = cr;
  motion_math::mat4_identity(sc);
  sc[0] = sc[5] = sc[10] = s;

  motion_math::mat4_mul(ry, rx, m1);
  motion_math::mat4_mul(m1, rz, m2);
  motion_math::mat4_mul(m2, sc, out_m);
  out_m[12] = float(double(rv.position[0]) - origin_x);
  out_m[13] = rv.position[1];
  out_m[14] = float(double(rv.position[2]) - origin_z);
}

void apply_car_wheels(Showroom& sr, const GpuCarPose& pose) {
  WheelPose wp[4]{};
  const auto& centres = sr.car().wheel_centres_body;
  const float cp = std::cos(sr.car().pitch), sp = std::sin(sr.car().pitch);
  const float lift = sr.car().lift;
  for (int c = 0; c < 4; ++c) {
    const auto& gw = pose.wheels[size_t(c)];
    wp[c].centre[0] = centres[size_t(c)][0];
    wp[c].centre[1] = centres[size_t(c)][1];
    wp[c].centre[2] = centres[size_t(c)][2];
    if (pose.has_wheel_suspension) {
      if (pose.exact_chassis_transform) {
        // gw.local_centre is chassis-space hub offset from .carbin origin (+Z forward);
        // map model-space (lx, ly, -lz) through inverse of Showroom::body_to_model_.
        const float my = gw.local_centre[1];
        const float mz = -gw.local_centre[2];
        const float bx = gw.local_centre[0];
        const float by = cp * my + sp * mz + lift;
        const float bz = sp * my - cp * mz;
        if (std::isfinite(bx) && std::isfinite(by) && std::isfinite(bz) &&
            std::fabs(bx - centres[size_t(c)][0]) < 0.25f && std::fabs(by - centres[size_t(c)][1]) < 0.35f &&
            std::fabs(bz - centres[size_t(c)][2]) < 0.25f) {
          wp[c].centre[0] = bx;
          wp[c].centre[1] = by;
          wp[c].centre[2] = bz;
        }
      } else {
        wp[c].centre[1] = gw.local_centre[1];
      }
    }
    wp[c].steer = gw.steer_rad;
    wp[c].spin = gw.spin_rad;
    wp[c].omega = gw.omega_rad_s;
  }
  sr.set_wheel_poses(wp);
}

void apply_player_car_frame(Showroom& sr, const GpuCarPose& p0, float real_time_sec, float dt) {
  apply_car_wheels(sr, p0);
  if (p0.has_lamp_vectors)
    sr.set_lamp_vectors(p0.lamp_vectors);
  else
    sr.set_lamp_state(build_lamp_state(p0));
  sr.set_rotor_heat(p0.brake_glow_front, p0.brake_glow_rear);
  sr.set_animated_car_parts(p0.active_aero_deploy, p0.headlights_on ? 1.0f : 0.0f, real_time_sec, dt);
  sr.set_articulated_panels(p0.hood_open, p0.door_left_open, p0.door_right_open, p0.trunk_open);
  if (!p0.autovista_bones.empty()) sr.apply_autovista_bones(p0.autovista_bones);
  Showroom::CockpitTelemetry ct{};
  ct.gear = p0.gear;
  ct.speed_mps = p0.speed_mps;
  ct.handbrake_active = p0.handbrake_on;
  ct.shifting = p0.shifting;
  ct.dt = dt;
  sr.set_cockpit_telemetry(ct);
  sr.set_cockpit_anim({p0.steer_wheel_rad, p0.speed_norm, p0.tach_norm, p0.boost_norm, 0.85f}, p0.is_cockpit_view);
}

}  // namespace

SceneHost::SceneHost(Renderer& renderer) : r_(renderer), cockpit_gauge_(renderer) {}

SceneHost::~SceneHost() {
  shutdown();
}

bool SceneHost::init(std::string& error) {
  shutdown();
  set_multi_game_reverse_z_active(r_.reverse_z());
  primary_ = std::make_unique<Showroom>(r_);
  ShowroomOptions opt{};
  opt.game_root = resolve_world_game_root(this);
  cars::bake::Bake empty{};
  if (!primary_->load_from_bakes(make_bootstrap_placeholder_car(), empty, empty, empty, empty, opt, error)) {
    primary_.reset();
    return false;
  }
  if (!primary_->upload(error)) {
    primary_.reset();
    return false;
  }
  primary_->set_draw_car(false);
  primary_->set_driver_visible(false);
#ifdef __ANDROID__
  primary_->set_world_fade(85.0f, 25.0f, 215.0f, 280.0f);
#else
  primary_->set_world_fade(150.0f, 35.0f, 360.0f, 440.0f);
#endif
  primary_->set_extra_scene_hooks([this](VkCommandBuffer cmd) { cockpit_gauge_.record_before(cmd); },
                                  [this](VkCommandBuffer cmd) { cockpit_gauge_.record_draw(cmd); });
  return true;
}

void SceneHost::set_game_root(const std::filesystem::path& root) {
  set_world_game_root(this, root);
}
bool SceneHost::upload_sky_dome(const world::SkyLightingSample& sky, std::string& error) {
  (void)error;
  sky_sample_ = sky;
  if (primary_) primary_->set_background(sky.sky_horizon_rgb[0], sky.sky_horizon_rgb[1], sky.sky_horizon_rgb[2]);
  return true;
}

bool SceneHost::upload_sky_assets(const world::RealTimeSkyAssets* assets, std::string& error) {
  if (!primary_ || !assets || !assets->loaded()) return true;
  return primary_->upload_sky(*assets, error);
}

bool SceneHost::register_car_bakes(cars::bake::Bake car, cars::bake::Bake wheel, cars::bake::Bake tyre,
                                   cars::bake::Bake tyre_textures, cars::bake::Bake shared, LoadedCarStats stats,
                                   float body_lift_y, bool is_slod, bool for_player, size_t& out_asset_index,
                                   std::string& error, uint8_t upgrade_flags) {
  if (!primary_) {
    error = "SceneHost not initialized";
    return false;
  }
  CarAssetSlot slot{};
  slot.bakes = std::make_shared<SharedCarBakes>(
      SharedCarBakes{std::move(car), std::move(wheel), std::move(tyre), std::move(tyre_textures), std::move(shared)});
  slot.stats = std::move(stats);
  slot.body_lift_y = body_lift_y;
  slot.is_slod = is_slod;
  slot.upgrade_flags = upgrade_flags;

  const size_t idx = cars_.size();
  cars_.push_back(std::move(slot));
  if (primary_asset_idx_ == SIZE_MAX || for_player) {
    if (!ensure_primary_car_active(idx)) {
      error = "failed to upload primary car bake";
      return false;
    }
  } else {
    if (!ensure_guest_car(idx, 0u, /*allow_sync=*/true)) {
      error = "failed to upload guest car bake";
      return false;
    }
  }
  out_asset_index = idx;
  return true;
}

const std::vector<cars::bake::LiveryPlane>* SceneHost::car_livery_planes(size_t asset_index) const {
  return (asset_index < cars_.size() && cars_[asset_index].bakes) ? &cars_[asset_index].bakes->car.livery : nullptr;
}

bool SceneHost::ensure_primary_car_active(size_t asset_index) {
  if (!primary_ || asset_index >= cars_.size() || cars_[asset_index].evicted) return false;
  if (primary_asset_idx_ == asset_index) return primary_->set_draw_car(true), true;
  auto& slot = cars_[asset_index];
  if (!slot.bakes) return false;
  ShowroomOptions opt{};
  opt.game_root = resolve_world_game_root(this);
  opt.visual.show_roll_cage = (slot.upgrade_flags & 1u) != 0u;
  const size_t colour = vfs_oem_colour_index(slot.bakes->car.car, slot.body_paint_rgb, slot.body_paint_prefer_stripe);
  if (slot.has_body_paint_override && colour != SIZE_MAX) opt.colour = colour;
  const VfsCarPaintScope paint_scope(opt, this, asset_index);
  std::string err;
  const auto& b = *slot.bakes;
  if (!primary_->reload_car_from_bakes(b.car, b.wheel, b.tyre, b.tyre_textures, b.shared, opt, err)) {
    return false;
  }
  if (!slot.stats.media_name.empty()) {
    std::string lamp_car = slot.stats.media_name;
    if (shift::core::iends_with_ascii(lamp_car, "_slod") && lamp_car.size() > 5u) lamp_car.resize(lamp_car.size() - 5u);
    if (vfs_) primary_->load_car_lamps_from_vfs(*vfs_, lamp_car);
#ifndef SHIFT_FORZATECH_RENDER_EXPORTS
    else if (!opt.game_root.empty())
      primary_->load_car_lamps(opt.game_root, lamp_car);
#endif
  }
  primary_asset_idx_ = asset_index;
  primary_->set_draw_car(true);
  if (slot.has_body_paint_override && !slot.has_custom_livery) {
    apply_vfs_body_paint(*primary_, slot.body_paint_rgb, slot.body_paint_finish, slot.body_paint_prefer_stripe);
  }
  if (slot.has_custom_livery && !slot.custom_livery_rgba.empty()) {
    std::string lerr;
    (void)primary_->set_custom_livery(slot.custom_livery_rgba.data(), slot.custom_livery_w, slot.custom_livery_h, lerr,
                                      slot.custom_livery_fmt, slot.custom_livery_rgba.size());
  }
  if (slot.has_digital_gauge && !slot.digital_gauge_bytes.empty()) {
    std::string gerr;
    (void)primary_->set_digital_gauge_texture(slot.digital_gauge_bytes.data(), slot.digital_gauge_w,
                                              slot.digital_gauge_h, gerr, slot.digital_gauge_fmt,
                                              slot.digital_gauge_bytes.size());
  }
  if (slot.has_voxel_damage && slot.voxel_damage) {
    primary_->set_voxel_damage(*slot.voxel_damage);
  }
  return true;
}

void SceneHost::drain_ready_guest_clones() {
  if (!guest_cloner_) return;
  ReadyGuestClone ready{};
  while (guest_cloner_->try_pop_ready(ready)) {
    if (ready.asset_index >= cars_.size()) {
      if (ready.guest) ready.guest->skip_wait_idle_on_destroy();
      continue;
    }
    auto& slot = cars_[ready.asset_index];
    if (slot.pending_guest_clones > 0u) --slot.pending_guest_clones;
    if (ready.guest && slot.guests.size() < kMaxGuestWheelClones) {
      slot.guests.push_back(std::move(ready.guest));
    } else if (ready.guest) {
      ready.guest->skip_wait_idle_on_destroy();
    }
  }
}

Showroom* SceneHost::ensure_guest_car(size_t asset_index, size_t clone_index, bool allow_sync) {
  if (!primary_ || asset_index >= cars_.size() || cars_[asset_index].evicted) return nullptr;
  auto& slot = cars_[asset_index];
  const size_t clamped = std::min(clone_index, kMaxGuestWheelClones - 1u);
  if (clamped < slot.guests.size() && slot.guests[clamped]) return slot.guests[clamped].get();
  if (!slot.bakes) return slot.guests.empty() ? nullptr : slot.guests.front().get();
  GuestCloneRequest req{asset_index,
                        this,
                        &r_,
                        vfs_,
                        slot.bakes,
                        resolve_world_game_root(this),
                        slot.stats.media_name,
                        slot.has_custom_livery,
                        slot.custom_livery_rgba,
                        slot.custom_livery_fmt,
                        slot.custom_livery_w,
                        slot.custom_livery_h,
                        slot.upgrade_flags};
  if (!allow_sync) {
    if (slot.guests.size() + slot.pending_guest_clones <= clamped) {
      if (!guest_cloner_) guest_cloner_ = std::make_unique<AsyncGuestCloner>();
      guest_cloner_->enqueue(std::move(req));
      ++slot.pending_guest_clones;
    }
    return slot.guests.empty() ? nullptr : slot.guests.front().get();
  }
  while (slot.guests.size() <= clamped) {
    auto gs = build_guest_car_sync(req);
    if (!gs) return slot.guests.empty() ? nullptr : slot.guests.front().get();
    slot.guests.push_back(std::move(gs));
  }
  return slot.guests[clamped].get();
}

void SceneHost::update_guest_instances(const double m_inv_d[16], const std::array<float, 3>& eye,
                                       std::span<const GpuCarPose> cars) {
  drain_ready_guest_clones();
  struct GuestRef {
    size_t idx = 0;
    float dist2 = 0.0f;
  };
  thread_local std::vector<GuestRef> order;
  order.clear();
  for (size_t i = 1u; i < cars.size(); ++i) {
    if (cars[i].asset_index >= cars_.size() || cars[i].fade_alpha <= 0.01f) continue;
    const float dx = float(cars[i].position.x) - eye[0];
    const float dy = float(cars[i].position.y) - eye[1];
    const float dz = float(cars[i].position.z) - eye[2];
    order.push_back({i, dx * dx + dy * dy + dz * dz});
  }
  std::sort(order.begin(), order.end(), [](const GuestRef& a, const GuestRef& b) { return a.dist2 < b.dist2; });

  thread_local std::vector<size_t> clone_used;
  clone_used.assign(cars_.size(), 0u);
  std::vector<Showroom::Instance> insts;
  insts.reserve(order.size());
  for (const auto& ref : order) {
    const auto& ci = cars[ref.idx];
    const size_t clone_idx = clone_used[ci.asset_index];
    const bool unique_clone = (clone_idx < kMaxGuestWheelClones);
    Showroom* guest = ensure_guest_car(ci.asset_index, unique_clone ? clone_idx : 0u, /*allow_sync=*/false);
    if (!guest) continue;
    const size_t colour = vfs_oem_colour_index(guest->car(), ci.paint);
    const bool own_clone = unique_clone && clone_idx < cars_[ci.asset_index].guests.size() &&
                           guest == cars_[ci.asset_index].guests[clone_idx].get();
    if (own_clone) {
      apply_car_wheels(*guest, ci);
      const size_t stock = colour == SIZE_MAX ? 0u : colour;
      if (stock != guest->colour_index()) guest->preview_colour(stock);
      ++clone_used[ci.asset_index];
    }
    double G_d[16];
    const double g_pitch = ci.exact_chassis_transform ? 0.0 : guest->car().pitch;
    const double g_lift = ci.exact_chassis_transform ? 0.0 : guest->car().lift;
    model_to_world_d(g_pitch, g_lift, ci.orientation, ci.position, G_d);
    Showroom::Instance inst{};
    inst.car = guest;
    mat4_mul_d_to_f(m_inv_d, G_d, inst.model);
    inst.has_paint = true;
    const auto rgb = colour == SIZE_MAX ? ci.paint : vfs_oem_linear_rgb(guest->colours()[colour]);
    std::copy(rgb.begin(), rgb.end(), inst.paint_rgb);
    if (colour != SIZE_MAX) inst.paint_finish = guest->colours()[colour].metallic ? 1 : 0;
    const auto& slot = cars_[ci.asset_index];
    if (slot.has_body_paint_override && slot.body_paint_rgb == ci.paint &&
        (colour == SIZE_MAX || slot.body_paint_finish != cars::PaintFinish::kMetallic)) {
      inst.paint_finish = static_cast<int8_t>(slot.body_paint_finish);
    }
    inst.has_lamps = true;
    inst.lamps = ci.has_lamp_vectors ? ci.lamp_vectors : build_lamp_state(ci).vectors();
    inst.fade_alpha = std::clamp(ci.fade_alpha, 0.0f, 1.0f);
    insts.push_back(inst);
  }
  primary_->set_instances(std::move(insts));
}

void SceneHost::set_frame_state(const float view_proj[16], const std::array<float, 3>& eye,
                                const world::SkyLightingSample& sky, std::span<const GpuCarPose> cars,
                                const world::TodState* tod_state, float real_time_sec, const double* view_proj_d,
                                const std::array<double, 3>* eye_d) {
  if (!primary_) return;
  sky_sample_ = sky;
  const float dt =
      has_last_frame_time_ ? std::clamp(real_time_sec - last_frame_time_sec_, 0.0f, 0.25f) : (1.0f / 60.0f);
  last_frame_time_sec_ = real_time_sec;
  has_last_frame_time_ = true;
  world::TodState eff_tod = showroom_interior_ ? build_studio_interior_tod(studio_lighting_)
                                               : (tod_state ? *tod_state : synthesize_tod_from_sky(sky));
  if (showroom_interior_)
    apply_showroom_auth_lighting_override(tod_state, eff_tod);
  else
    apply_material_lighting_to_tod(eff_tod, tod_state != nullptr);
  grading_.update(r_, dt, sky, showroom_interior_ ? nullptr : tod_state);
  const bool has_c0 = !cars.empty();
  const std::array<float, 3> c0_p =
      has_c0 ? std::array<float, 3>{float(cars[0].position.x), float(cars[0].position.y), float(cars[0].position.z)}
             : std::array<float, 3>{};
  const std::array<float, 4> c0_q =
      has_c0 ? std::array<float, 4>{float(cars[0].orientation.x), float(cars[0].orientation.y),
                                    float(cars[0].orientation.z), float(cars[0].orientation.w)}
             : std::array<float, 4>{0, 0, 0, 1};
  modern::record_weather_vfx_pose(primary_.get(), eye, has_c0, c0_p, c0_q, has_c0 ? cars[0].speed_norm * 75.0f : 0.0f,
                                  real_time_sec, showroom_interior_, primary_->tunnel_blend());
  double M_d[16]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  double M_inv_d[16]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  float M_inv[16];
  motion_math::mat4_identity(M_inv);
  bool have_player = false;
  if (!cars.empty() && cars[0].asset_index < cars_.size()) {
    have_player = ensure_primary_car_active(cars[0].asset_index);
    if (have_player) {
      const bool ex = cars[0].exact_chassis_transform;
      model_to_world_d(ex ? 0.0 : primary_->car().pitch, ex ? 0.0 : primary_->car().lift, cars[0].orientation,
                       cars[0].position, M_d);
      mat4_inv_rigid_d(M_d, M_inv_d);
      for (int i = 0; i < 16; ++i) M_inv[i] = float(M_inv_d[i]);
    }
  }
  primary_->set_draw_car(have_player && cars[0].fade_alpha > 0.01f);
  double vp_d[16];
  for (int i = 0; i < 16; ++i) vp_d[i] = view_proj_d ? view_proj_d[i] : double(view_proj[i]);
  float vp_model[16];
  mat4_mul_d_to_f(vp_d, M_d, vp_model);
  const std::array<double, 3> eff_eye_d = eye_d ? *eye_d : std::array<double, 3>{eye[0], eye[1], eye[2]};
  const auto eye_model = transform_pt_4x4_d(M_inv_d, eff_eye_d);
  double t_orig_d[16]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, world_origin_x_, 0.0, world_origin_z_, 1.0};
  float world_xform[16];
  mat4_mul_d_to_f(M_inv_d, t_orig_d, world_xform);
  primary_->set_world_transform(world_xform);

  const auto sun_model = transform_render_direction(M_inv, eff_tod.sun_dir);
  const auto shadow_model = shadow_direction_in_model_space(eff_tod, M_inv, sun_model);
  const auto up_model = transform_render_direction(M_inv, {0.0f, 1.0f, 0.0f});
  const float world_gain = (showroom_interior_ || tod_state != nullptr) ? 1.0f : std::max(0.25f, sky.exposure);
  primary_->set_world_light(sun_model.data(), up_model.data(), world_gain);
  const auto shadow_sun_w =
      (eff_tod.shadow_light_dir == std::array<float, 3>{}) ? eff_tod.sun_dir : eff_tod.shadow_light_dir;
  primary_->set_shadow_direction(shadow_model.data());
  shadow_cascade::set_world_pose(primary_.get(), M_d, eff_eye_d.data(), shadow_sun_w.data());
  primary_->set_sky_hidden(showroom_interior_);
  primary_->set_hub_room_active(showroom_interior_);
  primary_->set_tod(eff_tod, moon_phase_, real_time_sec, eye[1]);
  primary_->set_virtual_mirror_enabled(mirror_enabled_);
  update_showroom_mirror_from_world(primary_.get(), mirror_enabled_, guest_mirror_valid_, guest_mirror_vp_,
                                    guest_mirror_eye_, M_d, M_inv_d, vp_d);

  ShowroomFrame frame = primary_->frame();
  std::memcpy(frame.view_projection, vp_model, sizeof(vp_model));
  std::memcpy(frame.transparent_view_projection, vp_model, sizeof(vp_model));
  const float eye_v[4] = {eye_model[0], eye_model[1], eye_model[2], 1.0f};
  const float key_v[4] = {sun_model[0], sun_model[1], sun_model[2], 1.0f};
  const float fill_v[4] = {-0.60f, 0.35f, 0.72f, 0.35f};
  std::memcpy(frame.eye, eye_v, sizeof(eye_v));
  std::memcpy(frame.key_light, key_v, sizeof(key_v));
  std::memcpy(frame.fill_light, fill_v, sizeof(fill_v));
  frame.options[0] = world_gain;
  frame.options[1] = frame.options[3] = 1.0f;
  frame.tint[0] = frame.tint[1] = frame.tint[2] = frame.tint[3] = 1.0f;
  if (showroom_interior_) {
    frame.reflect_tint[0] = frame.reflect_tint[1] = frame.reflect_tint[2] = 1.12f;
    frame.reflect_tint[3] = 1.0f;
    frame.ground_color[3] = -1.0f;
  } else {
    compute_night_reflect_tint(eff_tod.switch_on_lights, frame.reflect_tint,
                               tod_state && frame.shadow_far_bias[2] > 0.5f);
  }
  apply_material_lighting_to_frame(frame, showroom_interior_ || (tod_state != nullptr && !tod_state->fog_linear_mode));
  primary_->set_frame(frame);

  primary_->set_driver_visible(!showroom_interior_);
  if (have_player) apply_player_car_frame(*primary_, cars[0], real_time_sec, dt);

  update_guest_instances(M_inv_d, eye, cars);
  cockpit_gauge_.set_frame_camera(view_proj, eye);
  const uint64_t glow_gen = world::streamed_pgeo_extras_generation();
  if (!world_glows_synced_ || glow_gen != last_streamed_glow_gen_) {
    primary_->set_world_glows(collect_world_light_glows(this, world_origin_x_, world_origin_z_));
    world_glows_synced_ = true, last_streamed_glow_gen_ = glow_gen;
  }
  if (showroom_interior_)
    overlay_scratch_.clear();
  else {
    if (!overlay_.has_event_balloons())
      if (auto balloons = collect_world_event_balloons(this); !balloons.empty()) overlay_.set_event_balloons(balloons);
    overlay_.set_ocean_night_factor(eff_tod.switch_on_lights, eff_tod.fog_color);
    overlay_.set_world_marker_ambient(eff_tod.ambient_color);
    overlay_.build_overlay(world_origin_x_, world_origin_z_, eye, real_time_sec, !showcase_pgeo_verts_.empty(),
                           overlay_scratch_);
  }
  primary_->set_world_overlay(overlay_scratch_);
  update_showcase_mesh();
}

void SceneHost::update_showcase_mesh() {
  if (!primary_) return;
  const auto& rv = overlay_.showcase_rival();
  if (!rv.active || showcase_pgeo_verts_.empty()) {
    if (!showcase_transformed_.empty()) {
      showcase_transformed_.clear();
      primary_->set_showcase_mesh(showcase_transformed_);
    }
    return;
  }
  float m[16];
  build_showcase_transform(rv, world_origin_x_, world_origin_z_, m);
  showcase_transformed_.resize(showcase_pgeo_verts_.size());
  for (size_t i = 0; i < showcase_pgeo_verts_.size(); ++i) {
    const auto& s = showcase_pgeo_verts_[i];
    auto& d = showcase_transformed_[i];
    d.pos = transform_pt_4x4(m, s.pos);
    d.normal = transform_render_direction(m, s.normal);
    d.uv = s.uv;
    d.rgba = s.rgba;
  }
  primary_->set_showcase_mesh(showcase_transformed_);
}

bool SceneHost::update_cockpit_gauge_3d(const CockpitGaugeQuadPose& quad, std::span<const uint8_t> rgba, uint32_t w,
                                        uint32_t h) {
  return cockpit_gauge_.update(quad, rgba, w, h);
}

void SceneHost::clear_cockpit_gauge_3d() {
  cockpit_gauge_.clear();
}

void SceneHost::set_rearview_mirror(bool enabled, const float mirror_vp[16], const std::array<float, 3>& mirror_eye,
                                    const std::array<float, 4>& /*ndc_rect*/) {
  mirror_enabled_ = enabled;
  store_guest_mirror_vp(enabled, mirror_vp, mirror_eye, guest_mirror_valid_, guest_mirror_vp_, guest_mirror_eye_);
  if (primary_) primary_->set_virtual_mirror_enabled(enabled);
}

void SceneHost::set_skidmarks(std::span<const world::SkidVertex> asphalt_skids,
                              std::span<const world::SkidVertex> rut_skids) {
  if (!primary_ || !vfx_initialized_) return;
  primary_->set_skidmarks(asphalt_skids, rut_skids);
}

void SceneHost::set_particles(std::span<const world::ParticleSprite> alpha_particles,
                              std::span<const world::ParticleSprite> add_particles,
                              std::span<const std::string> used_textures, float near_plane, bool cockpit_camera) {
  if (!primary_ || !vfx_initialized_) return;
  alpha_part_scratch_.assign(alpha_particles.begin(), alpha_particles.end());
  modern::append_weather_vfx_for_owner(primary_.get(), r_.graphics_settings().nextgen, cockpit_camera,
                                       alpha_part_scratch_);
  add_part_scratch_.assign(add_particles.begin(), add_particles.end());
  part_tex_scratch_.assign(used_textures.begin(), used_textures.end());
  primary_->set_particles(alpha_part_scratch_, add_part_scratch_, part_tex_scratch_,
                          near_plane > 0.01f ? near_plane : 0.25f, cockpit_camera);
}

bool SceneHost::init_particle_atlas(const world::ParticleLibrary* lib, std::string& error) {
  if (!primary_) return false;
  vfx_initialized_ = primary_->init_vfx(lib, error);
  return vfx_initialized_;
}

void SceneHost::set_racing_line(std::span<const world::SkidVertex> line_tris) {
  overlay_.set_racing_line(line_tris);
}
void SceneHost::set_gps_ribbon(std::span<const world::SkidVertex> gps_tris) {
  overlay_.set_gps_ribbon(gps_tris);
}

bool SceneHost::init_spectator_atlas(const world::SpectatorCatalog& cat, std::string& error) {
  if (!primary_) return false;
  return primary_->upload_spectator_atlas(cat, error);
}

void SceneHost::set_spectator_mesh(std::span<const world::SpectatorVertex> verts,
                                   std::span<const std::array<float, 4>> shadow_discs, uint32_t visible_spectators) {
  crowd_spectators_ = (visible_spectators != ~uint32_t(0u)) ? visible_spectators : shadow_discs.size();
  if (primary_) primary_->set_external_spectator_mesh(verts, shadow_discs);
}

void SceneHost::set_pgeo_instances(const std::vector<world::AnimatedPgeoInstance>& instances) {
  if (primary_) primary_->set_pgeo_instances(instances);
}

void SceneHost::set_debris_mesh(std::span<const world::DebrisVertex> tris) {
  if (!primary_) return;
  debris_scratch_.assign(tris.begin(), tris.end());
  primary_->set_debris_mesh(debris_scratch_);
}

void SceneHost::clear_showcase_pgeo_model() {
  showcase_pgeo_verts_.clear();
  showcase_transformed_.clear();
  if (primary_) primary_->set_showcase_mesh(showcase_transformed_);
}

void SceneHost::set_showroom_interior(bool on) {
  showroom_interior_ = on;
  if (primary_) {
    primary_->set_sky_hidden(on);
    primary_->set_hub_room_active(on);
  }
  set_active_studio_interior_lighting(on ? &studio_lighting_ : nullptr);
}

void SceneHost::set_external_post_lut_active(bool active) {
  grading_.set_external_lut_active(active);
}
void SceneHost::set_moon_phase(int phase) {
  moon_phase_ = ((phase % 5) + 5) % 5;
}
void SceneHost::set_world_fade(float lod0_end, float band, float edge_start, float edge_end) {
  if (primary_) primary_->set_world_fade(lod0_end, band, edge_start, edge_end);
}
void SceneHost::set_wind_direction(float wx, float wz) {
  if (primary_) primary_->set_wind_direction(wx, wz);
}
void SceneHost::set_tunnel_blend(float blend) {
  if (primary_) primary_->set_tunnel_blend(blend);
}
void SceneHost::set_countdown_led_sec(float sec) {
  if (primary_) primary_->set_countdown_led_sec(sec);
}
bool SceneHost::car_wheel_geometry(size_t asset_index, std::array<std::array<float, 3>, 4>& out_centres,
                                   float& out_radius) const {
  if (asset_index >= cars_.size()) return false;
  const Showroom* sr = nullptr;
  if (primary_ && primary_asset_idx_ == asset_index) {
    sr = primary_.get();
  } else if (!cars_[asset_index].guests.empty() && cars_[asset_index].guests.front()) {
    sr = cars_[asset_index].guests.front().get();
  }
  if (!sr) return false;
  for (size_t i = 0; i < 4u; ++i) {
    out_centres[i] = {sr->car().wheel_centres_body[i][0], sr->car().wheel_centres_body[i][1],
                      sr->car().wheel_centres_body[i][2]};
  }
  out_radius = std::clamp(out_centres[0][1], 0.26f, 0.75f);
  return true;
}
void SceneHost::set_checkpoints(std::span<const CheckpointArchGpuPose> cps) {
  overlay_.set_checkpoints(cps);
}
void SceneHost::set_bonus_boards(std::span<const BonusBoardPose> boards) {
  overlay_.set_bonus_boards(boards);
}
void SceneHost::set_festival_banners(std::span<const FestivalBannerGpuPose> b) {
  overlay_.set_festival_banners(b);
}
void SceneHost::set_showcase_rival(const ShowcaseRivalGpuPose& rival) {
  overlay_.set_showcase_rival(rival);
}
void SceneHost::set_ocean_plane(bool on, float y, std::array<float, 3> c) {
  overlay_.set_ocean_plane(on, y, c);
}
void SceneHost::set_speed_traps(std::span<const SpeedTrapGpuPose> traps) {
  overlay_.set_speed_traps(traps);
}
void SceneHost::set_regional_grading(const RegionalGradingParams& grading) {
  grading_.set_regional_grading(grading);
}
void SceneHost::set_disc_color_luts(std::span<const uint8_t> day_lut, std::span<const uint8_t> night_lut) {
  grading_.set_disc_luts(day_lut, night_lut);
}

void SceneHost::shutdown() {
  if (guest_cloner_) {
    guest_cloner_->stop();
    guest_cloner_.reset();
  }
  if (stop_car_prefetch_fn_) {
    stop_car_prefetch_fn_(this);
    stop_car_prefetch_fn_ = nullptr;
  }
  set_active_studio_interior_lighting(nullptr);
  clear_world_light_fixtures(this);
  clear_vfs_car_paint(this);
  if (primary_) {
    primary_->clear_digital_gauge_texture();
    clear_showroom_mirror_override(primary_.get());
    shadow_cascade::clear_world_pose(primary_.get());
    primary_->set_instances({});
  }
  cockpit_gauge_.shutdown();
  for (auto& slot : cars_) {
    for (auto& g : slot.guests) {
      if (g) g->skip_wait_idle_on_destroy();
    }
    slot.guests.clear();
  }
  cars_.clear();
  primary_asset_idx_ = SIZE_MAX;
  primary_.reset();
  overlay_.clear();
  showcase_pgeo_verts_.clear();
  showcase_transformed_.clear();
  world_chunk_count_ = crowd_spectators_ = 0;
  vfx_initialized_ = world_glows_synced_ = has_xpr_cubemap_ = has_last_frame_time_ = false;
  last_streamed_glow_gen_ = 0u;
  mat_lighting_.reset();
}

void SceneHost::commit_primed_world(double ox, double oz, size_t chunk_count) {
  world_origin_x_ = ox, world_origin_z_ = oz, world_chunk_count_ = chunk_count;
  if (primary_) primary_->set_world_glows(collect_world_light_glows(this, ox, oz));
}

void build_vulkan_camera_vp_with_up(const std::array<float, 3>& eye, const std::array<float, 3>& target,
                                    const std::array<float, 3>& up_vec, float fovy_deg, float aspect, float near_z,
                                    float far_z, float out_vp[16]) {
  build_multi_game_camera_vp(eye, target, up_vec, fovy_deg, aspect, near_z, far_z, multi_game_reverse_z_active(),
                             out_vp);
}

void build_vulkan_camera_vp_with_up_d(const std::array<double, 3>& eye, const std::array<double, 3>& target,
                                      const std::array<double, 3>& up_vec, float fovy_deg, float aspect, float near_z,
                                      float far_z, double out_vp_d[16], float out_vp_f[16]) {
  build_multi_game_camera_vp_d(eye, target, up_vec, fovy_deg, aspect, near_z, far_z, multi_game_reverse_z_active(),
                               out_vp_d, out_vp_f);
}

void build_vulkan_camera_vp(const std::array<float, 3>& eye, const std::array<float, 3>& target, float fovy_deg,
                            float aspect, float near_z, float far_z, float out_vp[16]) {
  build_vulkan_camera_vp_with_up(eye, target, {0.0f, 1.0f, 0.0f}, fovy_deg, aspect, near_z, far_z, out_vp);
}

}  // namespace carview
