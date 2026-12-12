#pragma once

#include <array>
#include <string>

#include "games/fh2/fh2_profile_export.h"
#include "hud_scene.h"
#include "scene_screen.h"
#include "titles/fh2/fh2_retail_ui.h"
#include "ui.h"

namespace carview {

class DrivingMinimapProjection;
struct Fh2WorldMapState;
struct MapProfileStyle;
struct WorldMapBounds;

// Maps a Southern Europe world coordinate (wx, wz) to its nearest Horizon Festival hub name.
std::string fh2_nearest_hub_name(double wx, double wz);

// Resolves the Anthem PlayerBar wristband texture path in Textures.zip for `driver_level`.
std::string fh2_wristband_pb_texture(int driver_level);

// Populates Fh2RetailMenuContext car PI/class/year, driver level, wristband, player name,
// completion percentage, and nearest hub from an imported retail profile mirror.
void apply_fh2_mirror_to_menu_ctx(const shift::games::fh2::Fh2RetailProfileMirror& mirror, bool has_mirror,
                                  int car_year, double player_x, double player_z, Fh2RetailMenuContext& ctx);

inline constexpr std::array<float, 2> kFh2MapCenter = {0.4210f, 0.3812f};
WorldMapBounds fh2_map_bounds();
std::array<float, 4> fh2_map_content_uv();
std::array<float, 2> fh2_map_half_size(float zoom, float aspect, const std::array<float, 4>& frame_uv);
std::array<float, 4> fh2_map_viewport(const Fh2WorldMapState& state, float aspect);

void draw_fh2_map_roads(ui::List& out_ui, const Fh2RetailMenuContext& ctx, float vis_u0, float vis_v0, float vis_u1,
                        float vis_v1, float fw, float fh, float sc_val, const MapProfileStyle& profile);

// Returns the 256-entry Xbox 360 map gamma lift LUT for H_MAP satellite tiles.
const std::array<uint8_t, 256>& fh2_map_gamma_lut();

// Draws retail HUD minimap hub/event icons, crisp white player arrow, and proximity event
// entry prompt (`SISTERON / CITADEL CIRCUIT / (X) Enter Race`) when parked at an event.
void draw_fh2_hud_minimap_overlays(ui::List& out_ui, const Fh2RetailHudInput& in, float cx, float cy, float rad,
                                   const DrivingMinimapProjection& projection, float fw, float fh, float sc_val);

}  // namespace carview
