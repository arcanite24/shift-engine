// Native FM3 Stage 4 driving HUD renderer for shift_forzatech_render.dll (100% VFS Media/UI.zip 947_HUD).
#pragma once

#include <vector>

#include "forzatech_hud_retail.h"
#include "race/owt.h"
#include "shift/forzatech_render_api.h"
#include "ui.h"

namespace shift::forzatech_render {

// Renders FM3's retail Media/UI.zip 947_HUD driving widgets (GAUGE_ANALOG/GAUGE_DIGITAL,
// EndConditionBlock, PlaceBlock, I_HUD_SCORINGBLOCK + dirty-lap PENALTY_ICON, Splits,
// MiniScoreboardBlock, I_321_Go, Pitting, WrongWay, I_HUD_DAMAGE_HEAT, and MINIMAP).
// Returns true when retail 947_HUD rendered cleanly.
bool draw_fm3_retail_hud(RetailHudAssetHost& retail, carview::ui::List& list, const ShiftFrameDesc& frame,
                         const std::vector<race::AiLinePoint>& circuit_route, float rpm_rate, float abs_flash,
                         float tcs_flash, float stm_flash, float w, float h, float s);

// Headless fallback driving HUD used only when Media/UI.zip is absent in synthetic unit tests.
void draw_fm3_driving_hud(carview::ui::List& list, const ShiftDrivingHudState& hud,
                          const std::vector<race::AiLinePoint>& circuit_route, float w, float h, float s);

}  // namespace shift::forzatech_render
