#include "render/scene_host_visual.h"
#include "render/showroom_damage_deform.h"

#include <memory>

#include "render/material_lighting_ubo.h"
#include "render/scene_host.h"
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
  if (primary_ && primary_asset_idx_ == asset_index) {
    primary_->clear_custom_livery();
    if (slot.has_body_paint_override)
      apply_vfs_body_paint(*primary_, slot.body_paint_rgb, slot.body_paint_finish, slot.body_paint_prefer_stripe);
  }
  for (auto& g : slot.guests) {
    if (g) {
      g->clear_custom_livery();
      if (slot.has_body_paint_override)
        apply_vfs_body_paint(*g, slot.body_paint_rgb, slot.body_paint_finish, slot.body_paint_prefer_stripe);
    }
  }
}

void SceneHost::set_player_body_paint(size_t asset_index, const std::array<float, 3>& rgb, cars::PaintFinish finish,
                                      int8_t prefer_stripe) {
  if (asset_index >= cars_.size()) return;
  auto& slot = cars_[asset_index];
  slot.has_body_paint_override = true;
  slot.body_paint_rgb = rgb;
  slot.body_paint_finish = finish;
  slot.body_paint_prefer_stripe = prefer_stripe;
  if (!primary_ || primary_asset_idx_ != asset_index || slot.has_custom_livery) return;
  apply_vfs_body_paint(*primary_, rgb, finish, prefer_stripe);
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

}  // namespace carview
