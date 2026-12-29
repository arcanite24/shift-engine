// Dedicated FM4 Stage 4 driving HUD renderer driven by retail Media/UI.zip 947_HUD assets
// and ABI v26 ShiftCircuitHudExt (standard circuit, Rivals, Top Gear Car Bowling, Autocross).
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "forzatech_custom_map.h"
#include "forzatech_hud_retail.h"
#include "race/owt.h"
#include "shift/forzatech_render_api.h"
#include "ui.h"

namespace shift::forzatech_render {

// Composite & transmittance policy for Stage 4 <-> Stage 3 HUD-before-scene and
// separate native-resolution HUD overlay over SGSR2 / DLSS / FSR3 / frame generation.
struct Fm4HudCompositePolicy {
  bool skip_hud_in_scene_pass = false;
  bool render_hud_only_transmittance = false;
  bool emit_ui = false;
};

// Formatted FM4 challenge widget payload (Rivals, Top Gear Car Bowling, Autocross).
struct Fm4ChallengeSummary {
  bool active = false;
  uint8_t mode = 0u;  // 1=rivals, 2=topgear_bowling, 3=autocross
  std::string header;
  std::string primary_value;
  std::string secondary_value;
  uint32_t accent_rgba = 0u;
};

Fm4HudCompositePolicy evaluate_fm4_hud_composite_policy(uint8_t hud_only_diff_mode, bool hud_enabled);

// Formats FM4 lap/progress counter with strict zero-lap protection (never emits "0/0").
std::string format_fm4_end_condition_ratio(const ShiftDrivingHudState& hud);

// Formats ABI v26 ShiftCircuitHudExt Rivals / Top Gear Car Bowling / Autocross challenge fields.
Fm4ChallengeSummary format_fm4_challenge_hud(const ShiftCircuitHudExt& ext);

// Renders FM4's retail Media/UI.zip 947_HUD widgets + ABI v26 Rivals / Top Gear / Autocross panels.
// Returns true when retail 947_HUD rendered cleanly.
bool draw_fm4_retail_hud(RetailHudAssetHost& retail, carview::ui::List& list, const ShiftFrameDesc& frame,
                         const std::vector<race::AiLinePoint>& circuit_route, float rpm_rate, float abs_flash,
                         float tcs_flash, float stm_flash, float w, float h, float s);

// Headless fallback driving HUD used only when Media/UI.zip is absent in synthetic unit tests.
void draw_fm4_driving_hud(carview::ui::List& list, const ShiftDrivingHudState& hud, const ShiftCircuitHudExt* ext,
                          const std::vector<race::AiLinePoint>& circuit_route, float w, float h, float s);

// Rasterizes FM4's retail car-centered heading-up circuit minimap spline + AI dots + gold player chevron
// onto a transparent RGBA8 surface (193x186 default) for inline CUIMinimapRenderer CUSTOM_MAP compositing.
bool raster_fm4_inline_minimap_rgba(double focus_x, double focus_z, float heading_rad, uint32_t w, uint32_t h,
                                    std::span<const race::AiLinePoint> circuit_route,
                                    std::span<const CustomMapBlip> blips, std::vector<uint8_t>& out_rgba);

}  // namespace shift::forzatech_render
