// Authoritative Stage 4 HUD prompt, wristband-ring, and notification helpers.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "shift/forzatech_render_hud_types.h"

namespace shift::forzatech_render {

struct AuthPromptIconSpec {
  int col = 1;
  int row = 0;
  bool has_ring = false;
  uint32_t ring_rgba = 0u;
  bool from_auth = false;
};

struct AuthNotifyResolved {
  std::string title;
  std::string detail;
  std::string tag;
  uint8_t icon = 0u;
  bool from_guest = false;
};

// Map retail MapIconSheetSmall POI index (0..13) to its (col, row, default_ring) cell.
bool map_poi_icon_cell(uint8_t poi_icon_id, int& out_col, int& out_row, bool& out_has_ring);

// Resolve prompt icon cell and wristband-tier ring tint; under SHIFT_FRAME_FLAG_AUTH_HUD
// never falls back to English title substring heuristics when prompt_icon_id is valid.
AuthPromptIconSpec resolve_prompt_icon_spec(uint32_t frame_flags, const ShiftDrivingHudState& hud,
                                            std::string_view ev_name, bool has_subtitle);

// Whether host static_pois_ fallback prompts may be synthesized when guest prompt_title is empty.
bool should_synthesize_static_poi_prompt(uint32_t frame_flags, const ShiftDrivingHudState& hud);

// Resolve CombinedNotification title/detail preserving live guest localized strings when present.
AuthNotifyResolved resolve_auth_notify_text(uint32_t frame_flags, const ShiftDrivingHudState& hud,
                                            std::string_view loc_flyer_title, std::string_view loc_flyer_msg);

}  // namespace shift::forzatech_render
