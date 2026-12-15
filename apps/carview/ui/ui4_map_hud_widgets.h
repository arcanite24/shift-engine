// Shared title-agnostic UI4 driving HUD & world-map visual widgets:
// radial tachometer dial sweep, minimap GPS distance pin, and world-map cursor / 2-band POI card.
#pragma once

#include <array>
#include <string>
#include <string_view>

#include "ui.h"

namespace carview::ui4hud {

// Draws the soft dark dial backdrop, translucent grey unlit track, bright opaque white RPM ring,
// and bright red-orange redline band cleanly below Anark 947_HUD hatches and numbers.
void draw_radial_tach_dial(ui::List& l, float hx, float hy, float s, float a_start, float fill_end, float a_red0,
                           float a_end);

// Draws the green teardrop GPS destination pin + formatted distance ("6.0 MI" / "9.6 KM")
// floating above the driving minimap whenever an active GPS route is plotted.
void draw_minimap_gps_distance_pin(ui::List& l, float cx, float cy, float rad, float s, double route_dist_m,
                                   bool metric_units);

// Draws either a sleek thin unsnapped map crosshair or a retail 2-band dark tooltip card
// (header title + subtitle/detail rows) anchored above the enlarged snapped world-map POI.
void draw_world_map_cursor_and_card(ui::List& l, float sx, float sy, float r, float fw, float fh, float s, bool snapped,
                                    std::string_view title, std::string_view subtitle, std::string_view detail,
                                    float card_alpha = 1.0f);

// Draws the crisp white player directional chevron with dark casing on the driving minimap.
void draw_minimap_player_chevron(ui::List& l, float cx, float cy, float r);

// Substitutes retail "{0}" (target value or single-token car name) and "{1}" (car name) placeholders
// in localized activity titles without duplicating car_name into numeric target slots.
std::string substitute_activity_car_token(std::string_view text, std::string_view car_name,
                                          std::string_view target_text = {});

// Formats an authored Bucket List objective target for "{0}" substitution (e.g. "140 MPH", "2:00", "15,000").
std::string format_bucket_list_target(uint8_t objective_kind, double target_value, double time_limit_s,
                                      bool metric_units);

// Returns the standard retail world-map tooltip subtitle for a POI kind & event style.
std::string_view map_poi_card_subtitle(uint8_t kind, uint8_t career_style);

// Draws exact retail 5x5 skill-tree grid backing and dark Description/Progress header+body panels
// aligned to the actual item bounding box and header baselines (in 1280x720 scene space via SceneFrame).
void draw_skill_tree_panel_backers(ui::List& l, float ox, float oy, float s, const std::array<float, 4>& grid_rect,
                                   float desc_title_cy, float prog_title_cy, float right_x1 = 1126.0f);

// Returns a compact driver surname for overhead race nameplates (e.g. "Paul West" -> "West").
std::string_view compact_race_driver_name(std::string_view full_name);

}  // namespace carview::ui4hud
