// Pure layout math and retail FH1 947_HUD car nametag renderer (f27215/xenos.png).
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "forzatech_hud_popularity_math.h"
#include "shift/forzatech_render_api.h"
#include "ui.h"

namespace shift::forzatech_render {

// Measured on 4K f27215/xenos.png (divided by 3 -> 1280x720 canonical canvas px).
inline constexpr float kNametagPillH = 22.0f;
inline constexpr float kNametagPadL = 8.0f;
inline constexpr float kNametagPadR = 8.0f;
inline constexpr float kNametagTextSize = 14.0f;
inline constexpr float kNametagNotchW = 10.0f;
inline constexpr float kNametagNotchH = 5.5f;
inline constexpr float kNametagStarOuterR = 10.5f;
inline constexpr float kNametagRoofOffsetM = 2.15f;

// Draws retail FH1 distressed brushed-tape nametags with downward caret and optional leader star.
void render_car_nametags(carview::ui::List& list, const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame,
                         float fw, float fh, float sc_val);

}  // namespace shift::forzatech_render
