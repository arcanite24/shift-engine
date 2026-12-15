#include "render/scene_host_visual.h"

#include "render/scene_host.h"
#include "showroom.h"

namespace carview {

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
