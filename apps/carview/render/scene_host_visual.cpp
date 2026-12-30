#include "render/scene_host_visual.h"
#include "render/showroom_damage_deform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "render/material_lighting_ubo.h"
#include "render/scene_host.h"
#include "render/weather_vfx.h"
#include "showroom.h"
#include "titles/shared/vfs_carbin_bake.h"

namespace carview {

struct SceneHost::MaterialLightingState {
  world::MaterialProfile mat{};
  world::CircuitTrackLighting lighting{};
  std::array<std::array<float, 4>, 3> sh_l1{};
  float sh_blend = 0.0f;
  float lm_scale = 1.4f;
  float lm_bias = 0.0f;
  float lm_ao_floor = 0.05f;
  bool has_mat = false;
  bool has_lighting = false;
};

void SceneHost::set_material_and_lighting(const world::MaterialProfile& mat,
                                          const world::CircuitTrackLighting* lighting) {
  if (!mat_lighting_) mat_lighting_ = std::make_shared<MaterialLightingState>();
  mat_lighting_->mat = mat;
  mat_lighting_->has_mat = true;
  if (lighting != nullptr) {
    mat_lighting_->lighting = *lighting;
    mat_lighting_->has_lighting = lighting->parsed;
  } else {
    mat_lighting_->lighting = world::CircuitTrackLighting{};
    mat_lighting_->has_lighting = false;
  }
}

void SceneHost::apply_material_lighting_to_tod(world::TodState& tod, bool dynamic_tod_active) const {
  if (dynamic_tod_active || !mat_lighting_ || !mat_lighting_->has_lighting) return;
  for (int k = 0; k < 3; ++k) {
    tod.shadow_color[k] = clamp_finite_ubo(mat_lighting_->lighting.shadow_color_rgb[size_t(k)], 0.0f, 1.0f, 0.35f);
  }
  tod.cube_far_distance = clamp_finite_ubo(mat_lighting_->lighting.cubemap_far_distance, 120.0f, 750.0f, 750.0f);
  tod.cube_sky_saturation = 1.0f;
}

void SceneHost::set_sh_probe(const std::array<std::array<float, 4>, 3>& rgb, float blend) {
  if (!mat_lighting_) mat_lighting_ = std::make_shared<MaterialLightingState>();
  mat_lighting_->sh_l1 = rgb;
  mat_lighting_->sh_blend = std::clamp(blend, 0.0f, 1.0f);
}

void SceneHost::set_track_lightmap_params(float scale, float bias, float ao_floor) {
  if (!mat_lighting_) mat_lighting_ = std::make_shared<MaterialLightingState>();
  mat_lighting_->lm_scale = std::clamp(scale, 0.0f, 6.0f);
  mat_lighting_->lm_bias = std::clamp(bias, 0.0f, 0.5f);
  mat_lighting_->lm_ao_floor = std::clamp(ao_floor, 0.0f, 0.5f);
}

void SceneHost::apply_material_lighting_to_frame(ShowroomFrame& frame, bool dynamic_tod_active) const {
  if (!mat_lighting_) return;
  if (mat_lighting_->has_mat || mat_lighting_->has_lighting) {
    const world::CircuitTrackLighting* lit = mat_lighting_->has_lighting ? &mat_lighting_->lighting : nullptr;
    const MaterialLightingUboParams params = pack_material_lighting_ubo(mat_lighting_->mat, lit, dynamic_tod_active);
    carview::apply_material_lighting_to_frame(frame, params);
  }
  std::memcpy(frame.sh_l1_r, mat_lighting_->sh_l1[0].data(), sizeof(frame.sh_l1_r));
  std::memcpy(frame.sh_l1_g, mat_lighting_->sh_l1[1].data(), sizeof(frame.sh_l1_g));
  std::memcpy(frame.sh_l1_b, mat_lighting_->sh_l1[2].data(), sizeof(frame.sh_l1_b));
  frame.track_lightmap_params[0] = (frame.emissive_switch[1] > 0.5f) ? 1.0f : mat_lighting_->lm_scale;
  frame.track_lightmap_params[1] = mat_lighting_->lm_bias;
  frame.track_lightmap_params[2] = mat_lighting_->lm_ao_floor;
  frame.track_lightmap_params[3] = mat_lighting_->sh_blend;
}

bool SceneHost::set_car_livery_encoded(size_t asset_index, std::span<const uint8_t> data, uint32_t width,
                                       uint32_t height, cars::bake::TextureFormat fmt, std::string& error) {
  const size_t expected =
      (fmt == cars::bake::TextureFormat::kBc1)   ? (size_t((width + 3u) / 4u) * size_t((height + 3u) / 4u) * 8u)
      : (fmt == cars::bake::TextureFormat::kBc3) ? (size_t((width + 3u) / 4u) * size_t((height + 3u) / 4u) * 16u)
                                                 : (size_t(width) * size_t(height) * 4u);
  if (asset_index >= cars_.size() || width == 0 || height == 0 || data.size() < expected) {
    error = "invalid custom livery arguments";
    return false;
  }
  auto& slot = cars_[asset_index];
  slot.custom_livery_rgba.assign(data.begin(), data.begin() + ptrdiff_t(expected));
  slot.custom_livery_fmt = fmt;
  slot.custom_livery_w = width;
  slot.custom_livery_h = height;
  slot.has_custom_livery = true;
  if (primary_ && primary_asset_idx_ == asset_index) {
    if (!primary_->set_custom_livery(slot.custom_livery_rgba.data(), width, height, error, fmt, expected)) return false;
  }
  for (auto& g : slot.guests) {
    if (g) (void)g->set_custom_livery(slot.custom_livery_rgba.data(), width, height, error, fmt, expected);
  }
  return true;
}

bool SceneHost::set_car_livery_rgba(size_t asset_index, std::span<const uint8_t> rgba, uint32_t width, uint32_t height,
                                    std::string& error) {
  return set_car_livery_encoded(asset_index, rgba, width, height, cars::bake::TextureFormat::kRgba8, error);
}

void SceneHost::clear_car_livery(size_t asset_index) {
  if (asset_index >= cars_.size()) return;
  auto& slot = cars_[asset_index];
  slot.has_custom_livery = false;
  slot.custom_livery_rgba.clear();
  slot.custom_livery_fmt = cars::bake::TextureFormat::kRgba8;
  slot.custom_livery_w = slot.custom_livery_h = 0;
  const std::array<float, 3>* srgb_ptr = slot.has_body_paint_stripe_rgb ? &slot.body_paint_stripe_rgb : nullptr;
  if (primary_ && primary_asset_idx_ == asset_index) {
    primary_->clear_custom_livery();
    if (slot.has_body_paint_override)
      apply_vfs_body_paint(*primary_, slot.body_paint_rgb, slot.body_paint_finish, slot.body_paint_prefer_stripe,
                           srgb_ptr, slot.body_paint_oem_seq);
  }
  for (auto& g : slot.guests) {
    if (g) {
      g->clear_custom_livery();
      if (slot.has_body_paint_override)
        apply_vfs_body_paint(*g, slot.body_paint_rgb, slot.body_paint_finish, slot.body_paint_prefer_stripe, srgb_ptr,
                             slot.body_paint_oem_seq);
    }
  }
}

bool SceneHost::set_car_digital_gauge_encoded(size_t asset_index, std::span<const uint8_t> data, uint32_t width,
                                              uint32_t height, cars::bake::TextureFormat fmt, std::string& error) {
  const size_t expected =
      (fmt == cars::bake::TextureFormat::kBc1)   ? (size_t((width + 3u) / 4u) * size_t((height + 3u) / 4u) * 8u)
      : (fmt == cars::bake::TextureFormat::kBc3) ? (size_t((width + 3u) / 4u) * size_t((height + 3u) / 4u) * 16u)
                                                 : (size_t(width) * size_t(height) * 4u);
  if (asset_index >= cars_.size() || width == 0u || height == 0u || data.size() < expected) {
    error = "invalid digital gauge arguments";
    return false;
  }
  auto& slot = cars_[asset_index];
  slot.digital_gauge_bytes.assign(data.begin(), data.begin() + ptrdiff_t(expected));
  slot.digital_gauge_fmt = fmt;
  slot.digital_gauge_w = width;
  slot.digital_gauge_h = height;
  slot.has_digital_gauge = true;
  if (primary_ && primary_asset_idx_ == asset_index) {
    clear_cockpit_gauge_3d();
    return primary_->set_digital_gauge_texture(slot.digital_gauge_bytes.data(), width, height, error, fmt, expected);
  }
  return true;
}

bool SceneHost::set_car_digital_gauge_view(size_t asset_index, VkImageView view) {
  if (asset_index >= cars_.size() || !view) return false;
  clear_cockpit_gauge_3d();
  if (primary_ && primary_asset_idx_ == asset_index) {
    return primary_->set_digital_gauge_external_view(view);
  }
  return false;
}

void SceneHost::clear_car_digital_gauge(size_t asset_index) {
  if (asset_index >= cars_.size()) return;
  auto& slot = cars_[asset_index];
  slot.has_digital_gauge = false;
  slot.digital_gauge_bytes.clear();
  slot.digital_gauge_fmt = cars::bake::TextureFormat::kRgba8;
  slot.digital_gauge_w = slot.digital_gauge_h = 0;
  if (primary_ && primary_asset_idx_ == asset_index) primary_->clear_digital_gauge_texture();
}

void build_rearview_mirror_camera(const drive::Vehicle& car, float aspect, float out_vp[16],
                                  std::array<float, 3>& out_eye) {
  const drive::Vec3 pos = car.position();
  const drive::Quat rot = car.orientation();
  const drive::Vec3 offset = drive::rotate(rot, {0.0, 1.38, -1.65});
  out_eye = {float(pos.x + offset.x), float(pos.y + offset.y), float(pos.z + offset.z)};
  const auto norm3 = [](const drive::Vec3& v) -> std::array<float, 3> {
    const float l = float(std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z));
    return l > 1e-6f ? std::array<float, 3>{float(v.x) / l, float(v.y) / l, float(v.z) / l}
                     : std::array<float, 3>{0, 0, 1};
  };
  const auto fwd = norm3(drive::rotate(rot, {0.0, 0.0, 1.0})), cup = norm3(drive::rotate(rot, {0.0, 1.0, 0.0}));
  const auto rear = norm3({-fwd[0] - cup[0] * 0.045, -fwd[1] - cup[1] * 0.045, -fwd[2] - cup[2] * 0.045});
  build_vulkan_camera_vp(out_eye,
                         {out_eye[0] + rear[0] * 40.0f, out_eye[1] + rear[1] * 40.0f, out_eye[2] + rear[2] * 40.0f},
                         52.0f, (std::isfinite(aspect) && aspect > 0.1f) ? aspect : 4.0f, 0.35f, 900.0f, out_vp);
}

void SceneHost::set_player_body_paint(size_t asset_index, const std::array<float, 3>& rgb, cars::PaintFinish finish,
                                      int8_t prefer_stripe, const std::array<float, 3>* stripe_rgb,
                                      uint8_t oem_color_seq) {
  if (asset_index >= cars_.size()) return;
  auto& slot = cars_[asset_index];
  slot.has_body_paint_override = true;
  slot.body_paint_rgb = rgb;
  slot.body_paint_finish = finish;
  slot.body_paint_prefer_stripe = prefer_stripe;
  slot.body_paint_oem_seq = oem_color_seq;
  slot.has_body_paint_stripe_rgb = (stripe_rgb != nullptr);
  if (stripe_rgb) slot.body_paint_stripe_rgb = *stripe_rgb;
  if (!primary_ || primary_asset_idx_ != asset_index || slot.has_custom_livery) {
    if (slot.has_custom_livery) {
      std::fprintf(stderr, "ft: body_paint skipped (has_custom_livery=1) asset=%zu media=%s pref=%d seq=%u\n",
                   asset_index, slot.stats.media_name.c_str(), int(prefer_stripe), unsigned(oem_color_seq));
    }
    return;
  }
  apply_vfs_body_paint(*primary_, rgb, finish, prefer_stripe, stripe_rgb, oem_color_seq);
}

size_t SceneHost::configure_guest_instance_paint(size_t asset_index, const Showroom& guest, const GpuCarPose& ci,
                                                 Showroom::Instance& inst) const {
  if (!ci.has_paint_override) {
    inst.has_paint = false;
    return 0u;
  }
  const size_t colour = vfs_oem_colour_index(guest.car(), ci.paint);
  inst.has_paint = true;
  const auto to_lin = [](float c) { return std::pow(std::clamp(c, 0.0f, 1.0f), 2.2f); };
  const std::array<float, 3> rgb =
      (colour == SIZE_MAX) ? std::array<float, 3>{to_lin(ci.paint[0]), to_lin(ci.paint[1]), to_lin(ci.paint[2])}
                           : vfs_oem_linear_rgb(guest.colours()[colour]);
  std::copy(rgb.begin(), rgb.end(), inst.paint_rgb);
  if (colour != SIZE_MAX) {
    inst.paint_finish = guest.colours()[colour].metallic ? 1 : 0;
  } else if (ci.paint_finish >= 0) {
    inst.paint_finish = ci.paint_finish;
  }
  if (asset_index < cars_.size()) {
    const auto& slot = cars_[asset_index];
    if (slot.has_body_paint_override && slot.body_paint_rgb == ci.paint &&
        (colour == SIZE_MAX || slot.body_paint_finish != cars::PaintFinish::kMetallic)) {
      inst.paint_finish = static_cast<int8_t>(slot.body_paint_finish);
    }
  }
  return colour;
}

void SceneHost::set_car_voxel_damage(size_t asset_index, const CarVoxelDamagePayload& dmg) {
  if (asset_index >= cars_.size()) return;
  auto& slot = cars_[asset_index];
  slot.has_voxel_damage = true;
  slot.voxel_damage = std::make_shared<CarVoxelDamagePayload>(dmg);
  if (primary_ && primary_asset_idx_ == asset_index) {
    primary_->set_voxel_damage(dmg);
  }
  for (auto& g : slot.guests) {
    if (g) g->set_voxel_damage(dmg);
  }
}

std::vector<std::array<float, 3>> SceneHost::car_exhaust_tips_local(size_t asset_index) const {
  if (primary_ && (asset_index == primary_asset_idx_ || asset_index == 0u)) {
    return primary_->exhaust_tips_local();
  }
  if (asset_index < cars_.size()) {
    for (const auto& g : cars_[asset_index].guests) {
      if (g) return g->exhaust_tips_local();
    }
  }
  return {};
}

bool apply_scene_paint_spec(SceneHost& host, const cars::CarPaintSpec& spec) {
  Showroom* sr = host.showroom();
  if (!sr) return false;
  sr->set_paint_spec(spec);
  return true;
}

void reset_scene_paint_spec(SceneHost& host) {
  if (Showroom* sr = host.showroom()) sr->reset_paint_spec();
}

void apply_scene_damage_state(SceneHost& host, const drive::CarDamageState& dmg) {
  if (Showroom* sr = host.showroom()) sr->set_damage_state(dmg);
}

bool apply_scene_visual_overrides(SceneHost& host, const cars::VisualSetup& vis,
                                  const cars::CarPaintSpec* paint_override) {
  Showroom* sr = host.showroom();
  if (!sr) return false;
  if (paint_override) {
    cars::CarPaintSpec effective = *paint_override;
    if (!vis.wheel_is_paintable) effective.rims.active = false;
    sr->set_paint_spec(effective);
  }
  return true;
}

void record_scene_weather_poses(Showroom* sr, const std::array<float, 3>& eye, std::span<const GpuCarPose> cars,
                                float time_sec, bool indoor) {
  if (!sr) return;
  const bool has_c0 = !cars.empty();
  const auto c0_p =
      has_c0 ? std::array<float, 3>{float(cars[0].position.x), float(cars[0].position.y), float(cars[0].position.z)}
             : std::array<float, 3>{};
  const auto c0_q = has_c0 ? std::array<float, 4>{float(cars[0].orientation.x), float(cars[0].orientation.y),
                                                  float(cars[0].orientation.z), float(cars[0].orientation.w)}
                           : std::array<float, 4>{0, 0, 0, 1};
  std::vector<modern::WeatherSprayCarPose> ai;
  for (size_t i = 1; i < cars.size() && ai.size() + 1 < modern::WeatherVfxContext::kMaxSprayCars; ++i) {
    if (cars[i].fade_alpha <= 0.05f || cars[i].speed_norm <= 0.08f) continue;
    ai.push_back(
        modern::make_spray_car_pose({float(cars[i].position.x), float(cars[i].position.y), float(cars[i].position.z)},
                                    {float(cars[i].orientation.x), float(cars[i].orientation.y),
                                     float(cars[i].orientation.z), float(cars[i].orientation.w)},
                                    cars[i].speed_norm * 75.0f, false));
  }
  modern::record_weather_vfx_pose(sr, eye, has_c0, c0_p, c0_q, has_c0 ? cars[0].speed_norm * 75.0f : 0.0f, time_sec,
                                  indoor, sr->tunnel_blend(), ai);
}

}  // namespace carview
