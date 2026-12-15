// Shared SceneHost / Showroom visual bridge for multi-region CarPaintSpec,
// cosmetic CarDamageState, and aftermarket VisualSetup (rims, paint, livery).
#pragma once

#include <cstddef>
#include <string>

#include "cars/shader_settings.h"
#include "cars/visual_setup.h"
#include "drive/damage.h"

namespace carview {

class SceneHost;

// Applies full 7-region CarPaintSpec (Body, Hood, Wing, Mirrors, Rims, Calipers, WindowTint)
// and Two-Tone/Chrome/Carbon finish directly onto SceneHost's active Showroom car.
bool apply_scene_paint_spec(SceneHost& host, const cars::CarPaintSpec& spec);
void reset_scene_paint_spec(SceneHost& host);

// Pushes cosmetic vehicle damage (dents, scratches, cracked glass, dirt) onto SceneHost's primary car.
void apply_scene_damage_state(SceneHost& host, const drive::CarDamageState& dmg);

// Applies a resolved VisualSetup's body paint overrides / wheel paintability onto the active Showroom car.
bool apply_scene_visual_overrides(SceneHost& host, const cars::VisualSetup& vis,
                                  const cars::CarPaintSpec* paint_override = nullptr);

}  // namespace carview
