#include "render/scene_host_visual.h"

#include <memory>

#include "render/material_lighting_ubo.h"
#include "render/scene_host.h"
#include "showroom.h"

namespace carview {

struct SceneHost::MaterialLightingState {
  world::MaterialProfile mat{};
  world::CircuitTrackLighting lighting{};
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

void SceneHost::apply_material_lighting_to_frame(ShowroomFrame& frame, bool dynamic_tod_active) const {
  if (!mat_lighting_ || (!mat_lighting_->has_mat && !mat_lighting_->has_lighting)) return;
  const world::CircuitTrackLighting* lit = mat_lighting_->has_lighting ? &mat_lighting_->lighting : nullptr;
  const MaterialLightingUboParams params = pack_material_lighting_ubo(mat_lighting_->mat, lit, dynamic_tod_active);
  carview::apply_material_lighting_to_frame(frame, params);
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
