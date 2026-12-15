#include "screens/map/world_map_ux.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "screens/shell_types.h"
#include "shift/catalog/string_table_resolver.h"

namespace carview {

namespace {

constexpr int kFilterVisibleRows = 8;

std::string resolve_map_loc(const shift::catalog::StringTableResolver* loc, std::string_view table,
                            std::string_view key, std::string_view fallback) {
  if (loc) {
    if (auto s = loc->resolve_in_table(table, key); s && !s->empty()) return *s;
    if (auto s = loc->resolve(key); s && !s->empty()) return *s;
  }
  return std::string(fallback);
}

}  // namespace

void WorldMapFilterSet::reset() {
  ticked = {true, false, true, true, true, true, true, true, true};
  open = false;
  focused_row = 0;
  scroll_first = 0;
}

void WorldMapFilterSet::move_focus(int delta) {
  if (delta == 0) return;
  focused_row = (focused_row + delta + kWorldMapFilterRowCount) % kWorldMapFilterRowCount;
  if (focused_row < scroll_first) scroll_first = focused_row;
  if (focused_row >= scroll_first + kFilterVisibleRows) scroll_first = focused_row - kFilterVisibleRows + 1;
  scroll_first = std::clamp(scroll_first, 0, std::max(0, kWorldMapFilterRowCount - kFilterVisibleRows));
}

void WorldMapFilterSet::sync_all_tick() {
  bool all_cats = true;
  for (int i = int(WorldMapFilterRow::kFestivalEvents); i < kWorldMapFilterRowCount; ++i) {
    all_cats = all_cats && ticked[size_t(i)];
  }
  ticked[size_t(WorldMapFilterRow::kAll)] = all_cats && !ticked[size_t(WorldMapFilterRow::kNew)];
}

bool WorldMapFilterSet::toggle_row(int row) {
  if (row < 0 || row >= kWorldMapFilterRowCount) return false;
  return set_row(row, !ticked[size_t(row)]);
}

bool WorldMapFilterSet::set_row(int row, bool enabled) {
  if (row < 0 || row >= kWorldMapFilterRowCount) return false;
  if (ticked[size_t(row)] == enabled) return false;
  if (row == int(WorldMapFilterRow::kAll)) {
    ticked[size_t(WorldMapFilterRow::kAll)] = enabled;
    ticked[size_t(WorldMapFilterRow::kNew)] = false;
    for (int i = int(WorldMapFilterRow::kFestivalEvents); i < kWorldMapFilterRowCount; ++i) {
      ticked[size_t(i)] = enabled;
    }
    return true;
  }
  if (row == int(WorldMapFilterRow::kNew)) {
    ticked[size_t(WorldMapFilterRow::kNew)] = enabled;
    if (enabled) {
      bool any_cat = false;
      for (int i = int(WorldMapFilterRow::kFestivalEvents); i < kWorldMapFilterRowCount; ++i) {
        any_cat = any_cat || ticked[size_t(i)];
      }
      if (!any_cat) {
        for (int i = int(WorldMapFilterRow::kFestivalEvents); i < kWorldMapFilterRowCount; ++i) {
          ticked[size_t(i)] = true;
        }
      }
    }
    sync_all_tick();
    return true;
  }
  ticked[size_t(row)] = enabled;
  sync_all_tick();
  return true;
}

bool WorldMapFilterSet::matches(uint8_t poi_kind, uint8_t career_style, bool completed) const {
  if (ticked[size_t(WorldMapFilterRow::kNew)] && completed) return false;
  switch (poi_kind) {
    case 0u:
    case 6u:
      return ticked[size_t(WorldMapFilterRow::kDestinationHubs)];
    case 1u:
    case 7u:
      return ticked[size_t(WorldMapFilterRow::kSpeedCameras)];
    case 2u:
      return ticked[size_t(WorldMapFilterRow::kBarnFinds)];
    case 3u:
    case 4u:
      return ticked[size_t(WorldMapFilterRow::kRewardBoards)];
    case 5u:
      return ticked[size_t(WorldMapFilterRow::kBucketList)];
    case 8u:
      return (career_style == 5u) ? ticked[size_t(WorldMapFilterRow::kShowcases)]
                                  : ticked[size_t(WorldMapFilterRow::kFestivalEvents)];
    default:
      return ticked[size_t(WorldMapFilterRow::kAll)];
  }
}

uint32_t WorldMapFilterSet::to_bitmask() const {
  uint32_t mask = 0u;
  for (int i = 0; i < kWorldMapFilterRowCount; ++i) {
    if (ticked[size_t(i)]) mask |= (1u << uint32_t(i));
  }
  return mask;
}

WorldMapFilterSet WorldMapFilterSet::from_bitmask(uint32_t mask) {
  WorldMapFilterSet set{};
  for (int i = 0; i < kWorldMapFilterRowCount; ++i) {
    set.ticked[size_t(i)] = ((mask & (1u << uint32_t(i))) != 0u);
  }
  return set;
}

std::string world_map_filter_row_label(const shift::catalog::StringTableResolver* loc, int row) {
  struct Spec {
    std::string_view key;
    std::string_view fallback;
  };
  static constexpr std::array<Spec, kWorldMapFilterRowCount> kRows{{
      {"IDS_Filter_All", "All"},
      {"IDS_Filter_New", "New"},
      {"IDS_Filter_FestivalEvents", "Events"},
      {"IDS_Filter_Showcases", "Showcases"},
      {"IDS_Filter_PRStunts", "Bucket List"},
      {"IDS_Filter_DestinationAreas", "Destination Hubs"},
      {"IDS_Filter_SpeedCameras", "Speed Cameras"},
      {"IDS_Filter_Flyers", "Reward Boards"},
      {"IDS_Filter_BarnFinds", "Barn Finds"},
  }};
  if (row < 0 || row >= kWorldMapFilterRowCount) return {};
  return resolve_map_loc(loc, "InGame", kRows[size_t(row)].key, kRows[size_t(row)].fallback);
}

bool world_map_filter_mask_matches(uint32_t mask, uint8_t poi_kind, uint8_t career_style, bool completed) {
  return WorldMapFilterSet::from_bitmask(mask).matches(poi_kind, career_style, completed);
}

void WorldMapInputState::reset() {
  left_stick_x = 0.0f;
  left_stick_y = 0.0f;
  right_stick_y = 0.0f;
  dpad_left = dpad_right = dpad_up = dpad_down = false;
  filter_stick_latch_y = 0;
}

float WorldMapInputState::combined_pan_x() const {
  const float digital = (dpad_right ? 1.0f : 0.0f) - (dpad_left ? 1.0f : 0.0f);
  return (digital != 0.0f) ? digital : left_stick_x;
}

float WorldMapInputState::combined_pan_y() const {
  const float digital = (dpad_down ? 1.0f : 0.0f) - (dpad_up ? 1.0f : 0.0f);
  return (digital != 0.0f) ? digital : left_stick_y;
}

namespace ui4retail {

namespace {

WorldMapInputResult handle_filter_popup_event(const SDL_Event& ev, WorldMapInputState& input,
                                              WorldMapFilterSet& filter) {
  WorldMapInputResult res{};
  if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
    if (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
      const float v = std::clamp(float(ev.gaxis.value) / 32767.0f, -1.0f, 1.0f);
      if (v > 0.55f && input.filter_stick_latch_y <= 0) {
        input.filter_stick_latch_y = 1;
        filter.move_focus(+1);
        res.audio_cue = "Menu_Navigate";
      } else if (v < -0.55f && input.filter_stick_latch_y >= 0) {
        input.filter_stick_latch_y = -1;
        filter.move_focus(-1);
        res.audio_cue = "Menu_Navigate";
      } else if (std::fabs(v) < 0.25f) {
        input.filter_stick_latch_y = 0;
      }
    }
    res.consumed = true;
    return res;
  }
  const bool kd = (ev.type == SDL_EVENT_KEY_DOWN);
  const bool pd = (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
  if (!kd && !pd) return res;
  const SDL_Keycode key = kd ? ev.key.key : SDLK_UNKNOWN;
  const bool repeat = kd && ev.key.repeat;
  const int btn = pd ? ev.gbutton.button : -1;
  res.consumed = true;
  if ((pd && btn == SDL_GAMEPAD_BUTTON_DPAD_UP) || (kd && (key == SDLK_UP || key == SDLK_W))) {
    filter.move_focus(-1);
    res.audio_cue = "Menu_Navigate";
  } else if ((pd && btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) || (kd && (key == SDLK_DOWN || key == SDLK_S))) {
    filter.move_focus(+1);
    res.audio_cue = "Menu_Navigate";
  } else if (!repeat && ((pd && btn == SDL_GAMEPAD_BUTTON_SOUTH) ||
                         (kd && (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE)))) {
    res.filter_changed = filter.toggle_row(filter.focused_row);
    res.audio_cue = "Menu_Select";
  } else if (!repeat && ((pd && btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) || (kd && (key == SDLK_LEFT || key == SDLK_A)))) {
    res.filter_changed = filter.set_row(filter.focused_row, false);
    if (res.filter_changed) res.audio_cue = "Menu_Select";
  } else if (!repeat &&
             ((pd && btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || (kd && (key == SDLK_RIGHT || key == SDLK_D)))) {
    res.filter_changed = filter.set_row(filter.focused_row, true);
    if (res.filter_changed) res.audio_cue = "Menu_Select";
  } else if (!repeat && ((pd && (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ||
                                 btn == SDL_GAMEPAD_BUTTON_BACK || btn == SDL_GAMEPAD_BUTTON_START)) ||
                         (kd && (key == SDLK_ESCAPE || key == SDLK_BACKSPACE || key == SDLK_TAB || key == SDLK_F)))) {
    filter.open = false;
    input.filter_stick_latch_y = 0;
    res.action = WorldMapAction::kCloseFilter;
    res.audio_cue = "Menu_Back";
  }
  return res;
}

bool update_pan_digital_state(const SDL_Event& ev, WorldMapInputState& input) {
  if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) {
    const bool down = (ev.type == SDL_EVENT_KEY_DOWN);
    const SDL_Keycode k = ev.key.key;
    if (k == SDLK_LEFT || k == SDLK_A) {
      input.dpad_left = down;
      return true;
    }
    if (k == SDLK_RIGHT || k == SDLK_D) {
      input.dpad_right = down;
      return true;
    }
    if (k == SDLK_UP || k == SDLK_W) {
      input.dpad_up = down;
      return true;
    }
    if (k == SDLK_DOWN || k == SDLK_S) {
      input.dpad_down = down;
      return true;
    }
  } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || ev.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
    const bool down = (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
    const int b = ev.gbutton.button;
    if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
      input.dpad_left = down;
      return true;
    }
    if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
      input.dpad_right = down;
      return true;
    }
    if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) {
      input.dpad_up = down;
      return true;
    }
    if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
      input.dpad_down = down;
      return true;
    }
  }
  return false;
}

}  // namespace

WorldMapInputResult handle_world_map_sdl_event(const SDL_Event& ev, WorldMapInputState& input,
                                               WorldMapFilterSet& filter, MapZoom& zoom, bool allow_filter,
                                               float key_zoom_step) {
  if (filter.open) return handle_filter_popup_event(ev, input, filter);

  WorldMapInputResult res{};
  if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
    if (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) {
      input.left_stick_x = std::clamp(float(ev.gaxis.value) / 32767.0f, -1.0f, 1.0f);
      res.consumed = true;
      return res;
    }
    if (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
      input.left_stick_y = std::clamp(float(ev.gaxis.value) / 32767.0f, -1.0f, 1.0f);
      res.consumed = true;
      return res;
    }
    if (ev.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTY) {
      input.right_stick_y = std::clamp(float(ev.gaxis.value) / 32767.0f, -1.0f, 1.0f);
      res.consumed = true;
      return res;
    }
    // Consume trigger & right-stick-X motion on map without triggering zoom.
    if (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || ev.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER ||
        ev.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTX) {
      res.consumed = true;
      return res;
    }
    return res;
  }

  if (update_pan_digital_state(ev, input)) {
    res.consumed = true;
    return res;
  }

  const bool kd = (ev.type == SDL_EVENT_KEY_DOWN);
  const bool pd = (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
  if (!kd && !pd) return res;
  const SDL_Keycode key = kd ? ev.key.key : SDLK_UNKNOWN;
  const bool repeat = kd && ev.key.repeat;
  const int btn = pd ? ev.gbutton.button : -1;

  if (kd && (key == SDLK_EQUALS || key == SDLK_KP_PLUS || key == SDLK_MINUS || key == SDLK_KP_MINUS)) {
    zoom.adjust((key == SDLK_EQUALS || key == SDLK_KP_PLUS) ? key_zoom_step : -key_zoom_step);
    res.consumed = true;
    return res;
  }
  if (!repeat && ((pd && btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) || (kd && (key == SDLK_TAB || key == SDLK_F)))) {
    res.consumed = true;
    if (allow_filter) {
      filter.open = true;
      input.reset();
      res.action = WorldMapAction::kOpenFilter;
      res.audio_cue = "Menu_Select";
    }
    return res;
  }
  if (!repeat && ((pd && btn == SDL_GAMEPAD_BUTTON_SOUTH) || (kd && key == SDLK_SPACE))) {
    res.consumed = true;
    res.action = WorldMapAction::kConfirmRoute;
    return res;
  }
  if (!repeat && ((pd && btn == SDL_GAMEPAD_BUTTON_WEST) || (kd && (key == SDLK_RETURN || key == SDLK_KP_ENTER)))) {
    res.consumed = true;
    res.action = WorldMapAction::kFastTravel;
    return res;
  }
  if (!repeat &&
      ((pd && (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_BACK || btn == SDL_GAMEPAD_BUTTON_START)) ||
       (kd && (key == SDLK_ESCAPE || key == SDLK_BACKSPACE || key == SDLK_PAUSE ||
               (key == SDLK_M && (ev.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_SHIFT)) == 0))))) {
    res.consumed = true;
    res.action = WorldMapAction::kExitMap;
    return res;
  }
  return res;
}

bool handle_world_map_filter_nav(int nav_input, WorldMapFilterSet& filter, WorldMapInputState& input,
                                 bool& out_filter_changed, std::string_view& out_audio_cue) {
  out_filter_changed = false;
  out_audio_cue = {};
  if (!filter.open) return false;
  const auto nav = static_cast<ShellNavInput>(nav_input);
  if (nav == ShellNavInput::kBack || nav == ShellNavInput::kFilter) {
    filter.open = false;
    input.filter_stick_latch_y = 0;
    out_audio_cue = "Menu_Back";
  } else if (nav == ShellNavInput::kUp || nav == ShellNavInput::kDown) {
    filter.move_focus(nav == ShellNavInput::kUp ? -1 : +1);
    out_audio_cue = "Menu_Navigate";
  } else if (nav == ShellNavInput::kConfirm || nav == ShellNavInput::kLeft || nav == ShellNavInput::kRight) {
    out_filter_changed = (nav == ShellNavInput::kConfirm)
                             ? filter.toggle_row(filter.focused_row)
                             : filter.set_row(filter.focused_row, nav == ShellNavInput::kRight);
    if (out_filter_changed) out_audio_cue = "Menu_Select";
  }
  return true;
}

}  // namespace ui4retail
}  // namespace carview
