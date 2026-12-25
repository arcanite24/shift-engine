// Authoritative Stage 4 HUD prompt, wristband-ring, and notification helpers.
#include "forzatech_hud_auth.h"

#include <array>

namespace shift::forzatech_render {
namespace {

constexpr uint32_t kDefaultGreenRingAbgr = 0xFC28DE66u;  // Green wristband ring fallback

}  // namespace

bool map_poi_icon_cell(uint8_t poi_icon_id, int& out_col, int& out_row, bool& out_has_ring) {
  struct CellDef {
    int col;
    int row;
    bool ring;
  };
  static constexpr std::array<CellDef, 14> kCells{{
      {4, 2, false},  // 0: racecentral / festival hub
      {1, 2, false},  // 1: gas_station / horizon outpost
      {3, 2, false},  // 2: workshop / garage
      {6, 2, false},  // 3: autoshow
      {2, 2, false},  // 4: paintshop
      {5, 2, false},  // 5: carclub
      {7, 2, false},  // 6: dlccenter / marketplace
      {1, 0, true},   // 7: career race event (+ wristband ring)
      {2, 1, false},  // 8: streetrace
      {0, 1, false},  // 9: exhibition / showcase
      {1, 3, false},  // 10: speed camera
      {7, 4, false},  // 11: speed zone
      {6, 3, false},  // 12: discount sign / flyer
      {0, 4, false},  // 13: barn find
  }};
  if (poi_icon_id >= kCells.size()) return false;
  out_col = kCells[poi_icon_id].col;
  out_row = kCells[poi_icon_id].row;
  out_has_ring = kCells[poi_icon_id].ring;
  return true;
}

AuthPromptIconSpec resolve_prompt_icon_spec(uint32_t frame_flags, const ShiftDrivingHudState& hud,
                                            std::string_view ev_name, bool has_subtitle) {
  int col = 1;
  int row = 0;
  bool def_ring = false;
  if (hud.prompt_icon_id != 0xFFu && map_poi_icon_cell(hud.prompt_icon_id, col, row, def_ring)) {
    const bool has_ring = (hud.prompt_has_ring != 0u) || (def_ring && hud.prompt_ring_rgba != 0u);
    const uint32_t ring = has_ring ? (hud.prompt_ring_rgba != 0u ? hud.prompt_ring_rgba : kDefaultGreenRingAbgr) : 0u;
    return {col, row, has_ring, ring, true};
  }
  if ((frame_flags & SHIFT_FRAME_FLAG_AUTH_HUD) != 0u) {
    // Under guest HUD authority, never invent icon classification via English title substrings.
    const bool has_ring = (hud.prompt_has_ring != 0u) || (has_subtitle && hud.prompt_ring_rgba != 0u);
    const uint32_t ring = has_ring ? (hud.prompt_ring_rgba != 0u ? hud.prompt_ring_rgba : kDefaultGreenRingAbgr) : 0u;
    return {1, 0, has_ring, ring, false};
  }
  // Standalone non-auth fallback for legacy callers.
  if (ev_name.find("GARAGE") != std::string_view::npos || ev_name.find("WORKSHOP") != std::string_view::npos)
    return {3, 2, false, 0u, false};
  if (ev_name.find("AUTOSHOW") != std::string_view::npos) return {6, 2, false, 0u, false};
  if (ev_name.find("PAINTSHOP") != std::string_view::npos) return {2, 2, false, 0u, false};
  if (ev_name.find("MARKETPLACE") != std::string_view::npos) return {7, 2, false, 0u, false};
  if (ev_name.find("OUTPOST") != std::string_view::npos) return {1, 2, false, 0u, false};
  if (ev_name.find("HUB") != std::string_view::npos) return {4, 2, false, 0u, false};
  if (ev_name.find("FESTIVAL") != std::string_view::npos && !has_subtitle) return {4, 2, false, 0u, false};
  return {1, 0, has_subtitle, has_subtitle ? kDefaultGreenRingAbgr : 0u, false};
}

bool should_synthesize_static_poi_prompt(uint32_t frame_flags, const ShiftDrivingHudState& hud) {
  if ((frame_flags & SHIFT_FRAME_FLAG_AUTH_HUD) != 0u) return false;
  return !hud.prompt_title[0] && !hud.in_race && hud.show_minimap;
}

AuthNotifyResolved resolve_auth_notify_text(uint32_t frame_flags, const ShiftDrivingHudState& hud,
                                            std::string_view loc_flyer_title, std::string_view loc_flyer_msg) {
  AuthNotifyResolved out;
  out.icon = hud.notify_icon;
  out.tag = hud.notify_tag;
  const bool auth = (frame_flags & SHIFT_FRAME_FLAG_AUTH_HUD) != 0u;
  if (hud.notify_title[0] != '\0' && (auth || hud.notify_kind != 1u)) {
    out.title = hud.notify_title;
    out.detail = hud.notify_message;
    out.from_guest = true;
    return out;
  }
  if (hud.notify_kind == 1u) {
    out.title = !loc_flyer_title.empty() ? std::string(loc_flyer_title) : "{0}/{1} DISCOUNT SIGNS SMASHED";
    out.detail = !loc_flyer_msg.empty() ? std::string(loc_flyer_msg) : "Total upgrades discount: {0}";
    out.from_guest = false;
    return out;
  }
  out.title = hud.notify_title;
  out.detail = hud.notify_message;
  out.from_guest = (hud.notify_title[0] != '\0');
  return out;
}

}  // namespace shift::forzatech_render
