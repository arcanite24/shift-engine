// Native FM3 Stage 4 driving HUD renderer for shift_forzatech_render.dll.
#pragma once

#include <vector>

#include "race/owt.h"
#include "shift/forzatech_render_api.h"
#include "ui.h"

namespace shift::forzatech_render {

// Renders FM3's retail driving HUD (top-left PLACE, top-right LAPS & race clock,
// bottom-left static circuit minimap, and bottom-right analog tachometer/speedo).
void draw_fm3_driving_hud(carview::ui::List& list, const ShiftDrivingHudState& hud,
                          const std::vector<race::AiLinePoint>& circuit_route, float w, float h, float s);

}  // namespace shift::forzatech_render
