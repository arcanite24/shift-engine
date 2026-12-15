// Title-agnostic ForzaTech 360 world-map UX: retail 9-row icon filter set
// and analog/D-pad input router (Left Stick pan, Right Stick Y zoom, LB Filter,
// A Route, X Fast Travel, B Exit).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "ui/map_cursor.h"

union SDL_Event;

namespace shift::catalog {
class StringTableResolver;
}  // namespace shift::catalog

namespace carview {

enum class WorldMapFilterRow : uint8_t {
  kAll = 0,
  kNew = 1,
  kFestivalEvents = 2,
  kShowcases = 3,
  kBucketList = 4,
  kDestinationHubs = 5,
  kSpeedCameras = 6,
  kRewardBoards = 7,
  kBarnFinds = 8,
  kCount = 9,
};

inline constexpr int kWorldMapFilterRowCount = int(WorldMapFilterRow::kCount);
// Bits 0 (All) and 2..8 (all 7 categories) enabled; bit 1 (New-only) off by default.
inline constexpr uint32_t kDefaultWorldMapFilterMask = 0x1FDu;

struct WorldMapFilterSet {
  std::array<bool, kWorldMapFilterRowCount> ticked{true, false, true, true, true, true, true, true, true};
  bool open = false;
  int focused_row = 0;
  int scroll_first = 0;

  void reset();
  void move_focus(int delta);
  bool toggle_row(int row);
  bool set_row(int row, bool enabled);
  bool matches(uint8_t poi_kind, uint8_t career_style, bool completed) const;
  uint32_t to_bitmask() const;
  static WorldMapFilterSet from_bitmask(uint32_t mask);

 private:
  void sync_all_tick();
};

std::string world_map_filter_row_label(const shift::catalog::StringTableResolver* loc, int row);
bool world_map_filter_mask_matches(uint32_t mask, uint8_t poi_kind, uint8_t career_style, bool completed);

struct WorldMapInputState {
  float left_stick_x = 0.0f;
  float left_stick_y = 0.0f;
  float right_stick_y = 0.0f;
  bool dpad_left = false;
  bool dpad_right = false;
  bool dpad_up = false;
  bool dpad_down = false;
  int filter_stick_latch_y = 0;

  void reset();
  float combined_pan_x() const;
  float combined_pan_y() const;
  // Retail Right Stick Y zoom: push UP (-1) -> zoom IN (+1), pull DOWN (+1) -> zoom OUT (-1).
  float zoom_axis() const { return -right_stick_y; }
};

enum class WorldMapAction : uint8_t {
  kNone = 0,
  kConfirmRoute = 1,
  kExitMap = 2,
  kFastTravel = 3,
  kOpenFilter = 4,
  kCloseFilter = 5,
};

struct WorldMapInputResult {
  bool consumed = false;
  WorldMapAction action = WorldMapAction::kNone;
  bool filter_changed = false;
  std::string_view audio_cue{};
};

namespace ui4retail {

WorldMapInputResult handle_world_map_sdl_event(const SDL_Event& ev, WorldMapInputState& input,
                                               WorldMapFilterSet& filter, MapZoom& zoom, bool allow_filter,
                                               float key_zoom_step = 0.04f);

// Handles high-level overlay navigation (kUp/kDown/kLeft/kRight/kConfirm/kBack/kFilter)
// when the filter popup is open. Returns true if consumed.
bool handle_world_map_filter_nav(int nav_input, WorldMapFilterSet& filter, WorldMapInputState& input,
                                 bool& out_filter_changed, std::string_view& out_audio_cue);

}  // namespace ui4retail
}  // namespace carview
