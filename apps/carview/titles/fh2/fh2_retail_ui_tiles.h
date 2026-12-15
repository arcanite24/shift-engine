#pragma once

#include <array>
#include <string>
#include <string_view>

#include "games/fh2/fh2_profile_export.h"
#include "ui.h"
#include "ui/ui4_retail_types.h"

namespace carview {

inline constexpr std::array<float, 2> kFh2MapCenter = {0.4210f, 0.3812f};

// Maps a Southern Europe world coordinate (wx, wz) to its nearest Horizon Festival hub name.
std::string fh2_nearest_hub_name(double wx, double wz);

// Resolves the Anthem PlayerBar wristband texture path in Textures.zip for `driver_level`.
std::string fh2_wristband_pb_texture(int driver_level);

// Resolves the FH2 radio station logo texture key from `station` name.
std::string_view fh2_station_logo_texture(std::string_view station);

// Populates RetailMenuContext car PI/class/year, driver level, wristband, player name,
// completion percentage, and nearest hub from an imported retail profile mirror.
void apply_fh2_mirror_to_menu_ctx(const shift::games::fh2::Fh2RetailProfileMirror& mirror, bool has_mirror,
                                  int car_year, double player_x, double player_z, RetailMenuContext& ctx);

// Builds the FH2 title callback table consumed by the shared ForzaTech 360 UI4 scenes and HUD.
RetailUiCallbacks build_fh2_retail_ui_callbacks();

// Renders the FH2 hub proximity prompt when parked inside a festival/destination hub trigger.
void draw_fh2_hub_proximity_prompt(ui::List& out_ui, double px, double pz,
                                   const shift::catalog::StringTableResolver* loc, float fw, float fh, float sc_val);

// Seeds FH2 title/map/boot fields into `ctx` before per-session progression is filled.
class Fh2BootFlowHost;
class MultiGameUi4Host;
void init_fh2_retail_menu_ctx(const MultiGameUi4Host& ui4_host, const Fh2BootFlowHost& boot_flow,
                              const RetailUiCallbacks& cb, RetailMenuContext& ctx);

}  // namespace carview
