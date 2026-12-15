#include "titles/fh2/fh2_director.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "runtime/game_session.h"
#include "runtime/open_world_traffic_host.h"
#include "screens/engine_settings_menu.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_retail_ui.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "ui4_chrome.h"

namespace carview {

namespace fh2ui {
bool draw_fh2_starting_grid_scene(const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui);
bool draw_fh2_prerace_assists_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                                    ui::List& out_ui);
bool draw_fh2_championship_event_modal(const Fh2RetailMenuContext& ctx, int cursor, std::string_view hub_title,
                                       std::string_view event_title, std::string_view event_subtitle,
                                       std::string_view division_name, std::string_view car_label, int divs_done,
                                       int divs_total, float fw, float fh, ui::List& out_ui);
bool draw_fh2_saving_loading_screen(const Fh2RetailMenuContext& ctx, const MultiGameUi4Host* ui4_host,
                                    bool saving_active, double elapsed_s, float fw, float fh, ui::List& out_ui);
bool draw_fh2_grid_intro_banner(std::string_view hub_title, std::string_view event_title, double elapsed_s, float fw,
                                float fh, ui::List& out_ui);
bool draw_fh2_prerace_grid_menu(const Fh2RetailMenuContext& ctx, int cursor, std::string_view hub_title,
                                std::string_view event_title, float fw, float fh, ui::List& out_ui);
bool draw_fh2_countdown_words(double elapsed_s, bool is_go, double go_remaining_s, float fw, float fh,
                              ui::List& out_ui);
}  // namespace fh2ui

namespace {

constexpr float kMapZoomStep = 0.04f;

bool handle_fh2_map_sdl_event(GameSession& s, const SDL_Event& ev, float& stick_x, float& stick_y,
                              Fh2FreeroamUiFlowState& map) {
  auto& cursor = map.map_cursor;
  const auto& params = map.map_cursor_params;
  if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
      (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || ev.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
    map.map_zoom_triggers[ev.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER] =
        std::clamp(float(ev.gaxis.value) / 32767.0f, 0.0f, 1.0f);
    return true;
  }
  if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
      (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY)) {
    (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX ? stick_x : stick_y) =
        std::clamp(float(ev.gaxis.value) / 32767.0f, -1.0f, 1.0f);
    return true;
  }
  SDL_Keycode key = SDLK_UNKNOWN;
  bool repeat = false;
  if (ev.type == SDL_EVENT_KEY_DOWN) {
    key = ev.key.key;
    repeat = ev.key.repeat;
  } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
    static constexpr std::pair<SDL_GamepadButton, SDL_Keycode> bindings[] = {
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDLK_LEFT},
        {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDLK_RIGHT},
        {SDL_GAMEPAD_BUTTON_DPAD_UP, SDLK_UP},
        {SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDLK_DOWN},
        {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDLK_EQUALS},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDLK_TAB},
        {SDL_GAMEPAD_BUTTON_SOUTH, SDLK_SPACE},
        {SDL_GAMEPAD_BUTTON_EAST, SDLK_ESCAPE},
        {SDL_GAMEPAD_BUTTON_BACK, SDLK_ESCAPE},
        {SDL_GAMEPAD_BUTTON_START, SDLK_ESCAPE},
        {SDL_GAMEPAD_BUTTON_WEST, SDLK_RETURN}};
    for (const auto& [button, mapped_key] : bindings) {
      if (ev.gbutton.button == button) key = mapped_key;
    }
  }
  if (key == SDLK_LEFT || key == SDLK_A || key == SDLK_RIGHT || key == SDLK_D) {
    cursor.step((key == SDLK_LEFT || key == SDLK_A) ? -1.0f : 1.0f, 0.0f, 0.14f, params);
  } else if (key == SDLK_UP || key == SDLK_W || key == SDLK_DOWN || key == SDLK_S) {
    cursor.step(0.0f, (key == SDLK_UP || key == SDLK_W) ? -1.0f : 1.0f, 0.14f, params);
  } else if (key == SDLK_EQUALS || key == SDLK_KP_PLUS || key == SDLK_MINUS || key == SDLK_KP_MINUS) {
    map.map_zoom.adjust((key == SDLK_EQUALS || key == SDLK_KP_PLUS) ? kMapZoomStep : -kMapZoomStep);
  } else if (!repeat && (key == SDLK_TAB || key == SDLK_F || key == SDLK_Y)) {
    s.dispatch_overlay_nav(ShellNavInput::kFilter);
  } else if (!repeat && (key == SDLK_SPACE || key == SDLK_X)) {
    s.dispatch_overlay_nav(ShellNavInput::kConfirm);
  } else if (!repeat && (key == SDLK_RETURN || key == SDLK_KP_ENTER)) {
    s.dispatch_overlay_nav(ShellNavInput::kSecondary);
  } else if (!repeat && (key == SDLK_ESCAPE || key == SDLK_BACKSPACE || key == SDLK_PAUSE ||
                         (key == SDLK_M && (ev.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_SHIFT)) == 0))) {
    s.dispatch_overlay_nav(ShellNavInput::kBack);
  } else {
    return false;
  }
  return true;
}

}  // namespace

void Fh2SessionDirector::begin_interactive_frame(GameSession& /*s*/) {
  if (fh2_session_ && !car_meet_active_ && !showdown_.active && fh2_session_->car_meets().in_car_meet())
    fh2_session_->leave_car_meet();
  flow_in_ = shift::games::fh2::Fh2FlowInput{};
}

void Fh2SessionDirector::on_sdl_event(GameSession& s, const SDL_Event& ev, bool overlay_open, int px_w, int px_h,
                                      bool& running, bool& out_consumed) {
  out_consumed = false;
  const bool race_blocking =
      race_ui_flow_.phase != Fh2RaceFlowPhase::kNone && race_ui_flow_.phase != Fh2RaceFlowPhase::kRacing;
  if ((race_blocking && handle_race_flow_sdl_event(s, ev)) ||
      (garage_flow_.is_active() && !s.sys.game_shell.is_open() && handle_garage_flow_sdl_event(s, ev)) ||
      handle_freeroam_ui_sdl_event(s, ev)) {
    out_consumed = true;
    return;
  }
  if ((boot_flow_.is_starter_picker_open() || boot_flow_.is_video_calibration_active()) &&
      (ev.type == SDL_EVENT_MOUSE_MOTION ||
       (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.which != SDL_TOUCH_MOUSEID &&
        ev.button.button == SDL_BUTTON_LEFT))) {
    int win_w = int(s.fb_w), win_h = int(s.fb_h);
    if (s.win) SDL_GetWindowSize(s.win, &win_w, &win_h);
    const float raw_x = (ev.type == SDL_EVENT_MOUSE_MOTION) ? ev.motion.x : ev.button.x;
    const float raw_y = (ev.type == SDL_EVENT_MOUSE_MOTION) ? ev.motion.y : ev.button.y;
    const float mx_px = raw_x * (win_w > 0 ? float(px_w) / float(win_w) : 1.0f);
    const float my_px = raw_y * (win_h > 0 ? float(px_h) / float(win_h) : 1.0f);
    (void)boot_flow_.handle_boot_pointer(mx_px, my_px, ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN, s.last_ui_hits,
                                         flow_in_);
    out_consumed = true;
    return;
  }
  if (boot_flow_.consume_sdl_event(ev, flow_in_, running, s.sys.ui4_host.active_screen())) {
    out_consumed = true;
    return;
  }
  const bool map_active =
      !s.sys.game_shell.is_open() && s.sys.ui4_host.active_screen() == MultiGameUiScreen::kMapOrSeason;
  if (map_active && handle_fh2_map_sdl_event(s, ev, map_stick_x_, map_stick_y_, freeroam_ui_)) {
    out_consumed = true;
    return;
  }
  if (!map_active) {
    map_stick_x_ = map_stick_y_ = 0.0f;
    freeroam_ui_.map_zoom_triggers = {};
  }
  if (!s.showroom_mode && !s.sys.game_shell.is_open() && !overlay_open && !s.sys.photo_mode.active() &&
      ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat && fh2_session_) {
    if (ev.key.key == SDLK_H && !h2h_.active()) {
      (void)start_h2h_live(s, s.sys.assists_cfg.ai_difficulty);
      out_consumed = true;
    } else if ((ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) && champ_next_stage_ready_ &&
               fh2_session_->championship().is_active()) {
      if (launch_next_championship_stage(s)) s.reset_rewind_all();
      out_consumed = true;
    } else if ((ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) && intro_active_ &&
               !fh2_session_->opening().is_completed()) {
      populate_shell_starter_options(s);
      s.sys.game_shell.open_starter_car_picker();
      out_consumed = true;
    }
  }
}

void Fh2SessionDirector::on_interactive_actions(GameSession& s, const MultiGameControlActions& actions,
                                                bool overlay_open, float dt_sec) {
  const double fdt = std::max(0.0, double(dt_sec));
  freeroam_ui_.perk_flash_timer_s = std::max(0.0, freeroam_ui_.perk_flash_timer_s - fdt);
  freeroam_ui_.saving_toast_timer_s = std::max(0.0, freeroam_ui_.saving_toast_timer_s - fdt);
  if (!s.sys.game_shell.is_open() && s.sys.ui4_host.active_screen() == MultiGameUiScreen::kMapOrSeason) {
    freeroam_ui_.map_zoom.adjust(-actions.zoom_delta * (kMapZoomStep / 0.45f));
    update_world_map_cursor(s, dt_sec);
  }
  if (champ_stage_awarded_ && !s.sys.game_shell.is_open() && !overlay_open) {
    bool handled = false;
    try_handle_restart_race(s, handled);
    return;
  }
  if (s.showroom_mode || s.sys.game_shell.is_open() || overlay_open || s.sys.photo_mode.active() ||
      !actions.activate_or_h2h || !fh2_session_ || s.sys.vehicles.empty() || garage_flow_.is_active()) {
    return;
  }
  if (car_meet_active_) {
    (void)start_car_meet_showdown_live(s);
  } else if (!showdown_.active && !showcase_dir_.active() && !fh2_session_->championship().is_active() &&
             !fh2_session_->bucket_list().is_active()) {
    const drive::Vec3 p0 = s.sys.vehicles[0]->position();
    const auto enter_hub = [&]() {
      std::string label;
      if (!find_nearby_festival_or_hub(s, p0.x, p0.z, label)) return false;
      if (h2h_.active()) s.reset_rewind_all();
      s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
      fh2ui::open_fh2_hub_landing_menu(garage_flow_, label.empty() ? active_hub_name(s) : label);
      return true;
    };
    if (h2h_.active()) {
      (void)enter_hub();
      return;
    }
    if (race_ui_flow_.phase == Fh2RaceFlowPhase::kNone) {
      if (const auto* et = find_nearby_event_trigger(s)) {
        using shift::games::fh2::Fh2RoadTripEventType;
        if (et->road_trip_event_type == Fh2RoadTripEventType::kShowcase) {
          const auto& events = showcase_dir_.events();
          const auto entry = std::ranges::find(events, et->event_id, &shift::games::fh2::Fh2ShowcaseEventDef::event_id);
          if (entry != events.end())
            handle_shell_launch_mode(s, ShellStepResult{.launch_fh2_mode = "showcase", .launch_fh2_id = entry->id});
          return;
        }
        race_ui_flow_ = Fh2RaceUiFlowState{};
        race_ui_flow_.phase = Fh2RaceFlowPhase::kEventEntryMenu;
        // InGameUI.enter stores the return pose before the event menu can move the car.
        store_freeroam_return(s);
        race_ui_flow_.pending_event_id = et->event_id;
        race_ui_flow_.pending_tod_s = et->tod_start_s;
        if (const auto* hub = fh2_session_->road_trip().active_hub())
          race_ui_flow_.hub_title =
              shift::core::upper_ascii(s.resolve_localized_text(hub->display_name, hub->display_name));
        if (const std::string el = shift::core::upper_ascii(s.resolve_localized_text(et->event_name, et->event_name));
            !el.empty())
          race_ui_flow_.event_title = el;
        race_ui_flow_.event_subtitle = et->map_activity_type == "streetrace" ? "STREET RACE"
                                       : et->laps > 1                        ? std::to_string(et->laps) + " LAPS"
                                                                             : "POINT-TO-POINT";
        const auto& catalog = fh2_session_->catalog();
        if (const auto* car = s.catalog ? s.catalog->find_car_by_media(s.car_stats.media_name) : nullptr)
          if (const auto* division = catalog.find_car_division(car->id))
            race_ui_flow_.division_name = s.resolve_localized_text(division->name, division->name);
        race_ui_flow_.divisions_total =
            int(std::ranges::count_if(catalog.car_buckets, &shift::games::fh2::Fh2CarBucketDef::is_division));
        s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
        return;
      }
    }
    if (const auto* bl = find_nearby_bucket_list(p0.x, p0.z); bl && start_bucket_list_live(s, bl->id)) return;
    if (enter_hub()) return;
    if (traffic_host_) {
      const drive::Vec3 f0 = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
      if (traffic_host_->nearest_h2h_candidate(p0, std::atan2(f0.x, f0.z), 120.0, s.sim_elapsed_sec).valid)
        (void)start_h2h_live(s, s.sys.assists_cfg.ai_difficulty);
    }
  }
}

namespace {

void apply_shell_row_cursor(MultiGameShell& sh, size_t ridx) {
  const auto scr = sh.active_screen();
  if (scr == ShellScreen::kMainMenu) sh.set_main_cursor(ridx);
  if (scr == ShellScreen::kEventPicker) sh.set_event_cursor(ridx);
  if (scr == ShellScreen::kGarage) sh.set_garage_cursor(ridx);
  if (scr == ShellScreen::kPerks) sh.set_perk_cursor(ridx);
  if (scr == ShellScreen::kStarterCar) sh.set_starter_cursor(ridx);
  if (scr == ShellScreen::kPreRace) sh.set_prerace_cursor(ridx);
}

void apply_shell_tab_click(GameSession& s, int tab_index) {
  auto& sh = s.sys.game_shell;
  if (sh.is_open()) {
    if (sh.active_screen() == ShellScreen::kMainMenu)
      sh.set_fh2_pause_tab(tab_index);
    else if (sh.active_screen() == ShellScreen::kGarage)
      sh.set_garage_buy_mode(tab_index == 0);
  } else if (s.sys.ui4_host.active_screen() == MultiGameUiScreen::kPause) {
    if (sh.fh2_pause_tab() != tab_index) sh.set_main_cursor(0);
    sh.set_fh2_pause_tab(tab_index);
  }
}

}  // namespace

void Fh2SessionDirector::handle_title_pointer(GameSession& s, float mx_px, float my_px, int /*px_w*/, int /*px_h*/,
                                              bool clicked, bool /*overlay_open*/, const std::vector<ui::HitZone>& hits,
                                              bool& out_handled) {
  out_handled = false;
  if (boot_flow_.is_starter_picker_open() || boot_flow_.is_video_calibration_active()) {
    out_handled = boot_flow_.handle_boot_pointer(mx_px, my_px, clicked, hits, flow_in_);
    return;
  }
  const auto screen = s.sys.game_shell.active_screen();
  if (screen == ShellScreen::kUpgradeTuning || screen == ShellScreen::kLiveryEditor) return;
  if (hits.empty()) return;
  out_handled = true;
  ui::HitZone hz{};
  if (!ui::hit_test_zones(hits, mx_px, my_px, hz)) return;
  SDL_Event confirm{};
  confirm.type = SDL_EVENT_KEY_DOWN;
  confirm.key.key = SDLK_RETURN;
  if (freeroam_ui_.ft_confirm_open || freeroam_ui_.perk_confirm_open) {
    if (!clicked) return;
    if (freeroam_ui_.perk_confirm_open && hz.group == ui::kHitRow && hz.index >= 0 && hz.index <= 1)
      freeroam_ui_.perk_confirm_cursor = hz.index;
    else if (hz.group != ui4::kHitButton)
      return;
    if (hz.group == ui4::kHitButton && hz.index == 1) confirm.key.key = SDLK_ESCAPE;
    (void)handle_freeroam_ui_sdl_event(s, confirm);
    return;
  }
  auto& sh = s.sys.game_shell;
  if (hz.group == ui::kHitTab && clicked) {
    apply_shell_tab_click(s, hz.index);
  } else if (hz.group == ui::kHitRow) {
    const size_t ridx = size_t(std::max(0, hz.index));
    if (sh.is_open()) {
      apply_shell_row_cursor(sh, ridx);
      if (clicked && sh.active_screen() == ShellScreen::kPerks) {
        (void)handle_freeroam_ui_sdl_event(s, confirm);
      } else if (clicked) {
        s.handle_shell_result(sh.handle_input(ShellNavInput::kConfirm));
      }
    } else if (s.sys.ui4_host.active_screen() == MultiGameUiScreen::kPause) {
      sh.set_main_cursor(ridx);
      if (clicked) s.dispatch_overlay_nav(ShellNavInput::kConfirm);
    }
  } else if (clicked && (hz.group == ui::kHitConfirm || hz.group == ui::kHitCancel || hz.group == ui::kHitStepLeft ||
                         hz.group == ui::kHitStepRight)) {
    const ShellNavInput nav = hz.group == ui::kHitConfirm    ? ShellNavInput::kConfirm
                              : hz.group == ui::kHitCancel   ? ShellNavInput::kBack
                              : hz.group == ui::kHitStepLeft ? ShellNavInput::kLeft
                                                             : ShellNavInput::kRight;
    if (sh.is_open())
      s.handle_shell_result(sh.handle_input(nav));
    else
      s.dispatch_overlay_nav(nav);
  } else if (hz.group == kFh2HitFilter && clicked) {
    if (sh.is_open()) {
      if (sh.active_screen() == ShellScreen::kGarage)
        sh.cycle_garage_make_filter(+1);
      else
        s.handle_shell_result(sh.handle_input(ShellNavInput::kFilter));
    } else if (s.sys.ui4_host.active_screen() == MultiGameUiScreen::kMapOrSeason) {
      s.dispatch_overlay_nav(ShellNavInput::kFilter);
    }
  } else if (hz.group == kFh2HitWheelspin && clicked && sh.is_open()) {
    const ShellNavInput nav =
        (sh.active_screen() == ShellScreen::kWheelspin) ? ShellNavInput::kConfirm : ShellNavInput::kFilter;
    s.handle_shell_result(sh.handle_input(nav));
  } else if (hz.group == kFh2HitMapHub && clicked && !sh.is_open() &&
             s.sys.ui4_host.active_screen() == MultiGameUiScreen::kMapOrSeason) {
    if (fh2_map_icon_visible(s.sys.ui4_host.fh2_map_state().filter_mode, 0u))
      toggle_map_waypoint_from_selection(s, hz.index);
  } else if (hz.group == kFh2HitHelpBtn && clicked) {
    const bool spin_unavailable = screen == ShellScreen::kWheelspin && sh.context().fh2_pending_wheelspins <= 0;
    const ShellNavInput nav = (hz.index == 1 || spin_unavailable) ? ShellNavInput::kBack
                              : (hz.index == 0)                   ? ShellNavInput::kConfirm
                              : (hz.index == 2)                   ? ShellNavInput::kSecondary
                                                                  : ShellNavInput::kFilter;
    if (sh.is_open()) {
      s.handle_shell_result(sh.handle_input(nav));
    } else if (hz.index >= 2 && s.sys.ui4_host.active_screen() == MultiGameUiScreen::kMapOrSeason) {
      auto& map = freeroam_ui_;
      const bool can_travel = !map.map_first_discovery_open && fh2_session_ && !s.sys.vehicles.empty() &&
                              fh2_session_->can_fast_travel(map.map_snapped_is_hub);
      const bool can_filter = !map.map_first_discovery_open && !map.map_destination_arrival_open;
      const int zoom_out = 2 + int(can_travel) + int(can_filter);
      if (hz.index >= zoom_out)
        map.map_zoom.adjust(hz.index == zoom_out ? -kMapZoomStep : kMapZoomStep);
      else
        s.dispatch_overlay_nav(hz.index == 2 && can_travel ? ShellNavInput::kSecondary : ShellNavInput::kFilter);
    } else {
      s.dispatch_overlay_nav(nav);
    }
  }
}

void Fh2SessionDirector::update_radio_hud(GameSession& s, std::string_view label, bool eligible, float dt_sec) {
  if (eligible) radio_hud_.load_delays(s.vfs);
  const bool in_race = race_ui_flow_.phase == Fh2RaceFlowPhase::kRacing || h2h_.active() || showdown_.active ||
                       showcase_dir_.active() ||
                       (s.sys.racing_line && s.sys.director.phase() == race::RacePhase::kRacing);
  radio_hud_.update(label, eligible, in_race, dt_sec);
}

void Fh2SessionDirector::commit_starter_selection(GameSession& s, const shift::games::fh2::Fh2FlowActions& flow_act) {
  const auto& opts = boot_flow_.controller().starter_options();
  const int raw_idx = (flow_act.committed_starter_index >= 0) ? flow_act.committed_starter_index
                                                              : boot_flow_.controller().selected_starter_index();
  const size_t idx = opts.empty() ? 0u : size_t(std::clamp(raw_idx, 0, int(opts.size()) - 1));
  const std::string commit_media = !flow_act.request_car_swap.empty()
                                       ? flow_act.request_car_swap
                                       : (!opts.empty() ? opts[idx].media_name : s.car_stats.media_name);
  if (!commit_media.empty() && !shift::core::iequals_ascii(s.car_stats.media_name, commit_media))
    (void)s.hot_swap_player_car(commit_media, /*apply_shell_upgrades=*/false);
  else if (!commit_media.empty() && !s.sys.vehicles.empty())
    (void)s.load_engine_audio_for_car(commit_media, s.sys.vehicles[0]->params().redline_rpm);
  int32_t db_car_id = (!opts.empty()) ? opts[idx].car_id : 0;
  if (s.catalog) {
    if (const auto* cc = s.catalog->find_car_by_media(commit_media); cc && cc->id > 0)
      db_car_id = static_cast<int32_t>(cc->id);
  }
  const std::array<float, 3> paint_rgb = (flow_act.committed_paint_rgb[0] >= 0.0f)
                                             ? flow_act.committed_paint_rgb
                                             : boot_flow_.controller().selected_paint_rgb();
  if (!s.sys.car_paints.empty()) s.sys.car_paints[0] = paint_rgb;
  s.livery_base_paint = paint_rgb;
  s.sys.gpu_host.set_player_body_paint(s.player_asset_idx, paint_rgb);
  if (fh2_session_) {
    (void)fh2_session_->select_starter_car_with_id(idx, db_car_id, /*auto_start_road_trip=*/false);
    fh2_session_->set_active_car_media(commit_media);
    fh2_session_->set_active_paint_rgb(paint_rgb);
    fh2_session_->set_flow_stage(static_cast<uint8_t>(flow_act.new_stage));
    sync_garage_ownership_to_shell(s);
    sync_shell_and_map_state(s);
  }
  if (flow_act.request_festival_spawn)
    teleport_to_festival_point(s, shift::games::fh2::Fh2Catalog::kFestivalHubAnchor, 0.0, /*is_autoshow_stage=*/false);
  else
    repopulate_world_traffic_and_traps(s);
  if (fh2_session_ && !s.sys.vehicles.empty())
    fh2_session_->step(0.0, *s.sys.vehicles[0], 0, 0, 0, false, false, /*freeze_pose_tracking=*/false);
  if (fh2_session_ && start_road_trip_live(s, fh2_session_->first_road_trip_hub_index())) open_first_destination_map(s);
  if (!s.cfg->no_save && fh2_session_) (void)fh2_session_->save(nullptr);
}

void Fh2SessionDirector::apply_boot_flow_actions(GameSession& s, const shift::games::fh2::Fh2FlowActions& flow_act) {
  using Stage = shift::games::fh2::Fh2FlowStage;
  if (flow_act.request_arrived_save && fh2_session_) {
    fh2_session_->mark_arrived_at_festival();
    if (!s.cfg->no_save) queue_async_save(s);
  }
  if (flow_act.stage_changed) {
    flow_stage_driven_m_ = 0.0;
    if (fh2_session_) fh2_session_->set_flow_stage(static_cast<uint8_t>(flow_act.new_stage));
    if (flow_act.new_stage == Stage::kFestivalArrive && !s.cfg->hour_explicit)
      apply_tod_hour(s, 29460.0 / 3600.0, /*reset_exposure=*/true);
    if (s.catalog && (flow_act.new_stage == Stage::kFestivalArrive || flow_act.new_stage == Stage::kStarterCarPicker)) {
      std::vector<std::string> starters;
      for (const auto& o : boot_flow_.controller().starter_options()) starters.push_back(o.media_name);
      s.sys.gpu_host.prefetch_car_bakes_async(s.vfs, *s.catalog, starters, s.default_car);
    }
    if (flow_act.new_stage == Stage::kStarterCarPicker) {
      teleport_to_festival_point(s, shift::games::fh2::Fh2FlowController::kFestivalAutoshowStage, 0.35, true);
      last_starter_preview_paint_idx_ = -1;
    }
  }
  if (flow_act.request_starter_commit) {
    commit_starter_selection(s, flow_act);
    return;
  }

  std::string wanted_car = flow_act.request_car_swap;
  if (wanted_car.empty() && boot_flow_.is_starter_picker_open()) {
    const auto& opts = boot_flow_.controller().starter_options();
    if (!opts.empty()) {
      const size_t sel = size_t(std::clamp(boot_flow_.controller().selected_starter_index(), 0, int(opts.size()) - 1));
      wanted_car = opts[sel].media_name;
    }
  }
  auto apply_paint = [&](const std::array<float, 3>& rgb) {
    if (!s.sys.car_paints.empty()) s.sys.car_paints[0] = rgb;
    s.livery_base_paint = rgb;
    s.sys.gpu_host.set_player_body_paint(s.player_asset_idx, rgb);
  };
  if (!wanted_car.empty() && !shift::core::iequals_ascii(s.car_stats.media_name, wanted_car)) {
    if (s.hot_swap_player_car(wanted_car, /*apply_shell_upgrades=*/false, !boot_flow_.is_starter_picker_open()) &&
        boot_flow_.is_starter_picker_open()) {
      apply_paint(boot_flow_.controller().selected_paint_rgb());
      last_starter_preview_paint_idx_ = boot_flow_.controller().selected_paint_index();
    }
  }
  if (flow_act.paint_preview_changed ||
      (boot_flow_.is_starter_picker_open() &&
       boot_flow_.controller().selected_paint_index() != last_starter_preview_paint_idx_)) {
    apply_paint(flow_act.paint_preview_changed ? flow_act.preview_paint_rgb
                                               : boot_flow_.controller().selected_paint_rgb());
    last_starter_preview_paint_idx_ = boot_flow_.controller().selected_paint_index();
  }
  if (flow_act.stage_changed) {
    if (flow_act.request_coastal_spawn) teleport_to_coastal_spawn(s);
    if (flow_act.request_festival_spawn)
      teleport_to_festival_point(s, shift::games::fh2::Fh2Catalog::kFestivalHubAnchor, 0.0,
                                 /*is_autoshow_stage=*/false);
    if (flow_act.new_stage == shift::games::fh2::Fh2FlowStage::kFreeroamCareer && fh2_session_) {
      if (flow_act.request_road_trip_map && freeroam_ui_.map_destination_arrival_open)
        s.sys.ui4_host.set_screen(MultiGameUiScreen::kMapOrSeason);
      if (fh2_session_->championship().is_active())
        champ_next_stage_ready_ = champ_stage_awarded_ = true;
      else if (!flow_act.request_road_trip_map && !s.sys.game_shell.is_open()) {
        const auto& trip = fh2_session_->road_trip().state();
        if (trip.active && trip.road_trips_completed == 0 && !fh2_session_->has_seen_first_map_discovery())
          open_first_destination_map(s);
      }
    }
    if (flow_act.request_save_profile && !s.cfg->no_save && fh2_session_) {
      fh2_session_->set_flow_stage(static_cast<uint8_t>(flow_act.new_stage));
      queue_async_save(s);
    }
  }
}

static auto find_event_division(const GameSession& s, const shift::games::fh2::Fh2Catalog& catalog,
                                std::string_view name) {
  using shift::core::iequals_ascii;
  return std::ranges::find_if(catalog.car_buckets, [&](const auto& b) {
    return iequals_ascii(b.name, name) || iequals_ascii(s.resolve_localized_text(b.name, b.name), name);
  });
}

void Fh2SessionDirector::cycle_event_entry_car(GameSession& s) {
  if (!fh2_session_ || !s.catalog) return;
  auto& rf = race_ui_flow_;
  const auto& cat = fh2_session_->catalog();
  const auto bucket = find_event_division(s, cat, rf.division_name);
  std::vector<const shift::catalog::CatalogCar*> eligible, owned;
  for (const auto& gc : fh2_session_->garage().cars) {
    const auto* car = s.catalog->find_car(gc.car_id);
    if (!car || !car->drivable || std::ranges::find(owned, car) != owned.end()) continue;
    const std::string path = "media/cars/" + shift::core::lower_ascii(car->media_name);
    if (!s.vfs.exists(path + ".zip") && s.vfs.list_files(path + "/").empty()) continue;
    owned.push_back(car);
    const auto* division = cat.find_car_division(car->id);
    if (bucket != cat.car_buckets.end() && division &&
        division->id == (bucket->is_division() ? bucket->id : bucket->parent_bucket_id) &&
        shift::games::fh2::check_car_bucket_eligibility(*bucket, build_eligibility_for_car(car))) {
      eligible.push_back(car);
    }
  }
  const auto& choices = eligible.empty() ? owned : eligible;
  if (choices.empty()) return;
  const auto* active = s.catalog->find_car_by_media(s.car_stats.media_name);
  const auto current = std::ranges::find(choices, rf.pending_car_id ? rf.pending_car_id : (active ? active->id : 0),
                                         &shift::catalog::CatalogCar::id);
  const auto* next = current == choices.end() || current + 1 == choices.end() ? choices.front() : *(current + 1);
  rf.pending_car_id = next->id;
  rf.pending_car_label = s.resolve_car_label(next->media_name);
}

bool Fh2SessionDirector::handle_race_flow_sdl_event(GameSession& s, const SDL_Event& ev) {
  const bool kd = (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat);
  const bool pd = (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
  if (!kd && !pd) return false;
  const auto k = ev.key.key;
  const auto b = ev.gbutton.button;
  const bool is_a =
      (pd && b == SDL_GAMEPAD_BUTTON_SOUTH) || (kd && (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE));
  const bool is_b = (pd && b == SDL_GAMEPAD_BUTTON_EAST) || (kd && (k == SDLK_ESCAPE || k == SDLK_BACKSPACE));
  const bool is_l = (pd && b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) || (kd && (k == SDLK_LEFT || k == SDLK_A));
  const bool is_r = (pd && b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || (kd && (k == SDLK_RIGHT || k == SDLK_D));
  const bool is_u = (pd && b == SDL_GAMEPAD_BUTTON_DPAD_UP) || (kd && (k == SDLK_UP || k == SDLK_W));
  const bool is_d = (pd && b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) || (kd && (k == SDLK_DOWN || k == SDLK_S));
  auto& rf = race_ui_flow_;
  if (rf.phase == Fh2RaceFlowPhase::kEventEntryMenu) {
    if (is_r)
      rf.event_menu_cursor = (rf.event_menu_cursor == 0) ? 1 : 0;
    else if (is_l)
      rf.event_menu_cursor = 0;
    else if (is_d && rf.event_menu_cursor == 1)
      rf.event_menu_cursor = 2;
    else if (is_u && rf.event_menu_cursor == 2)
      rf.event_menu_cursor = 1;
    else if (is_b) {
      has_freeroam_return_ = false;
      rf = {};
    } else if (is_a && rf.event_menu_cursor == 0) {
      rf.phase = Fh2RaceFlowPhase::kSavingLoading;
      rf.phase_elapsed_s = 0.0;
      rf.grid_prepared = false;
      rf.grid_load_tx.begin(Ui4WorkTransition::kDefaultMinDisplaySec);
    } else if (is_a && rf.event_menu_cursor == 1 && fh2_session_ && !fh2_session_->catalog().car_buckets.empty()) {
      const auto& cat = fh2_session_->catalog();
      const auto found = find_event_division(s, cat, rf.division_name);
      const auto& buckets = cat.car_buckets;
      const auto next = (found == buckets.end() ? buckets.begin() : found) + 1;
      const auto& name = (next == buckets.end() ? buckets.front() : *next).name;
      rf.division_name = s.resolve_localized_text(name, name);
      rf.pending_car_id = 0;
      rf.pending_car_label.clear();
    } else if (is_a && rf.event_menu_cursor == 2) {
      cycle_event_entry_car(s);
    }
  } else if (rf.phase == Fh2RaceFlowPhase::kGridIntro) {
    if (is_a || (pd && b == SDL_GAMEPAD_BUTTON_START)) {
      rf.phase = Fh2RaceFlowPhase::kPreRaceMenu;
      rf.phase_elapsed_s = 0.0;
      rf.prerace_menu_cursor = 0;
    }
  } else if (rf.phase == Fh2RaceFlowPhase::kPreRaceMenu) {
    if (is_r)
      rf.prerace_menu_cursor = std::min(3, rf.prerace_menu_cursor + 1);
    else if (is_l)
      rf.prerace_menu_cursor = std::max(0, rf.prerace_menu_cursor - 1);
    else if (is_d && rf.prerace_menu_cursor == 3)
      rf.prerace_menu_cursor = 4;
    else if (is_u && rf.prerace_menu_cursor == 4)
      rf.prerace_menu_cursor = 3;
    else if (is_a && rf.prerace_menu_cursor == 0) {
      rf.phase = Fh2RaceFlowPhase::kCountdown;
      rf.phase_elapsed_s = 0.0;
    } else if (is_a && rf.prerace_menu_cursor == 1)
      rf.phase = Fh2RaceFlowPhase::kStartingGridView;
    else if (is_a && rf.prerace_menu_cursor == 2)
      rf.phase = Fh2RaceFlowPhase::kDifficultyView;
    else if (is_a && rf.prerace_menu_cursor == 3)
      s.open_engine_settings_menu(/*return_to_pause=*/false);
    else if (is_a && rf.prerace_menu_cursor == 4)
      abort_race_to_freeroam(s);
  } else if (rf.phase == Fh2RaceFlowPhase::kStartingGridView) {
    if (is_b)
      rf.phase = Fh2RaceFlowPhase::kPreRaceMenu;
    else if (is_a) {
      rf.phase = Fh2RaceFlowPhase::kCountdown;
      rf.phase_elapsed_s = 0.0;
    }
  } else if (rf.phase == Fh2RaceFlowPhase::kDifficultyView && (is_b || is_a || is_u || is_d || is_l || is_r)) {
    if (is_u || is_d || is_l || is_r) {
      const ShellNavInput nav =
          is_u ? ShellNavInput::kUp
               : (is_d ? ShellNavInput::kDown : (is_l ? ShellNavInput::kLeft : ShellNavInput::kRight));
      s.sys.game_shell.navigate_assist_list(nav);
    }
    s.sys.assists_cfg = s.sys.game_shell.assists();
    s.sync_assists_to_runtime();
    if (is_b || is_a) rf.phase = Fh2RaceFlowPhase::kPreRaceMenu;
  }
  return true;
}

bool Fh2SessionDirector::step_and_render_race_flow(GameSession& s, float dt_sec, uint32_t fb_w, uint32_t fb_h,
                                                   ui::List& out_ui) {
  auto& rf = race_ui_flow_;
  if (rf.phase == Fh2RaceFlowPhase::kNone) return false;
  const double dt = std::max(0.0, double(dt_sec));
  rf.phase_elapsed_s += dt;
  if (rf.phase == Fh2RaceFlowPhase::kRacing) {
    rf.go_banner_remaining_s = std::max(0.0, rf.go_banner_remaining_s - dt);
    return false;
  }
  const float fw = float(std::max<uint32_t>(1u, fb_w)), fh = float(std::max<uint32_t>(1u, fb_h));
  out_ui.clear();
  if (rf.phase == Fh2RaceFlowPhase::kGridIntro) {
    (void)fh2ui::draw_fh2_grid_intro_banner(rf.hub_title, rf.event_title, rf.phase_elapsed_s, fw, fh, out_ui);
    if (rf.phase_elapsed_s >= 2.2) {
      rf.phase = Fh2RaceFlowPhase::kPreRaceMenu;
      rf.phase_elapsed_s = 0.0;
      rf.prerace_menu_cursor = 0;
    }
    return true;
  }
  if (rf.phase == Fh2RaceFlowPhase::kCountdown) {
    (void)fh2ui::draw_fh2_countdown_words(rf.phase_elapsed_s, false, 0.0, fw, fh, out_ui);
    if (rf.phase_elapsed_s >= 3.85) {
      start_race_green_flag(s);
      rf.phase = Fh2RaceFlowPhase::kRacing;
      rf.phase_elapsed_s = 0.0;
      rf.go_banner_remaining_s = 0.78;
    }
    return true;
  }
  const Fh2RetailMenuContext mctx = build_retail_menu_ctx(s, s.vfx_time);
  if (rf.phase == Fh2RaceFlowPhase::kEventEntryMenu) {
    (void)fh2ui::draw_fh2_championship_event_modal(mctx, rf.event_menu_cursor, rf.hub_title, rf.event_title,
                                                   rf.event_subtitle, rf.division_name, rf.pending_car_label,
                                                   rf.divisions_done, rf.divisions_total, fw, fh, out_ui);
  } else if (rf.phase == Fh2RaceFlowPhase::kSavingLoading) {
    if (!rf.grid_prepared && rf.grid_load_tx.ready_for_work()) {
      if (!apply_event_entry_car(s)) {
        rf.pending_car_id = 0;
        rf.pending_car_label = "Car unavailable";
        rf.phase = Fh2RaceFlowPhase::kEventEntryMenu;
        rf.event_menu_cursor = 2;
        return true;
      }
      if (!prepare_destination_championship_grid(s)) {
        if (rf.phase != Fh2RaceFlowPhase::kNone) abort_race_to_freeroam(s);
        return false;
      }
      rf.grid_load_tx.mark_work_done();
    }
    const bool saving_active = (async_save_ && async_save_->is_busy());
    (void)fh2ui::draw_fh2_saving_loading_screen(mctx, &s.sys.ui4_host, saving_active, rf.phase_elapsed_s, fw, fh,
                                                out_ui);
    if (rf.grid_load_tx.step(dt)) {
      rf.phase = Fh2RaceFlowPhase::kGridIntro;
      rf.phase_elapsed_s = 0.0;
    }
  } else if (rf.phase == Fh2RaceFlowPhase::kPreRaceMenu) {
    (void)fh2ui::draw_fh2_prerace_grid_menu(mctx, rf.prerace_menu_cursor, rf.hub_title, rf.event_title, fw, fh, out_ui);
  } else if (rf.phase == Fh2RaceFlowPhase::kStartingGridView) {
    (void)fh2ui::draw_fh2_starting_grid_scene(mctx, fw, fh, out_ui);
  } else if (rf.phase == Fh2RaceFlowPhase::kDifficultyView) {
    (void)fh2ui::draw_fh2_prerace_assists_scene(s.sys.game_shell, mctx, fw, fh, out_ui);
  }
  return true;
}

bool Fh2SessionDirector::step_and_render_blocking_flow(GameSession& s, float dt_sec, uint32_t fb_w, uint32_t fb_h,
                                                       ui::List& out_ui) {
  ui_stack_.clear();
  const auto phase = race_ui_flow_.phase;
  if (phase == Fh2RaceFlowPhase::kPreRaceMenu && s.settings_menu && s.settings_menu->is_open()) return false;
  if (phase != Fh2RaceFlowPhase::kNone && phase != Fh2RaceFlowPhase::kRacing) {
    ui_stack_.push({"race_flow",
                    phase == Fh2RaceFlowPhase::kSavingLoading ? Ui4LayerKind::kLoading : Ui4LayerKind::kScreen, true,
                    true, true, race_ui_flow_.grid_prepared, race_ui_flow_.phase_elapsed_s, 0.0});
  }
  if (garage_flow_.is_active()) {
    ui_stack_.push({"garage_flow", garage_flow_.is_loading() ? Ui4LayerKind::kLoading : Ui4LayerKind::kScreen, true,
                    true, true, garage_flow_.load_tx.work_ready, garage_flow_.phase_elapsed_s, 0.0});
  }
  if (freeroam_ui_.ft_confirm_open || freeroam_ui_.perk_confirm_open) {
    ui_stack_.push({"freeroam_modal", Ui4LayerKind::kModal, true, true, true, true, 0.0, 0.0});
  }
  if ((race_ui_flow_.phase != Fh2RaceFlowPhase::kNone && step_and_render_race_flow(s, dt_sec, fb_w, fb_h, out_ui)) ||
      (garage_flow_.is_active() && step_and_render_garage_flow(s, dt_sec, fb_w, fb_h, out_ui)) ||
      step_and_render_freeroam_ui(s, dt_sec, fb_w, fb_h, out_ui)) {
    return true;
  }
  if (!s.sys.vehicles.empty()) {
    const drive::Vec3 p_now = s.sys.vehicles[0]->position();
    const double step_d = std::hypot(p_now.x - flow_last_pos_.x, p_now.z - flow_last_pos_.z);
    if (step_d < 60.0) flow_stage_driven_m_ += step_d;
    flow_last_pos_ = p_now;
    if (boot_flow_.enabled()) {
      const std::array<double, 3> p_now_arr{p_now.x, p_now.y, p_now.z};
      const auto* rp0 = s.sys.racing_line ? s.sys.director.racer(0) : nullptr;
      apply_boot_flow_actions(
          s,
          boot_flow_.step(s.vfs, s.sys.ui4_host, double(dt_sec), flow_in_, /*world_ready=*/true, flow_stage_driven_m_,
                          rp0 != nullptr && rp0->finished, rp0 ? std::max(1, int(rp0->position)) : 1, &p_now_arr,
                          fh2_session_ && fh2_session_->road_trip().state().convoy_arrived, &s.sys.renderer));
    }
  }
  if (boot_flow_.is_press_start_backdrop_active() && boot_flow_.fmv().active()) {
    out_ui.clear();
    (void)boot_flow_.render_title_backdrop(&s.sys.renderer, s.sys.ui_bridge, double(dt_sec), fb_w, fb_h, out_ui);
    (void)draw_fh2_retail_overlay_screen(MultiGameUiScreen::kTitle, &s.sys.renderer, s.sys.ui_bridge, s.sys.ui4_host,
                                         shift::ui::UiViewModel{}, build_retail_menu_ctx(s, s.vfx_time), fb_w, fb_h,
                                         out_ui);
    return true;
  }
  return boot_flow_.render_fullscreen_stage(&s.sys.renderer, s.sys.ui_bridge, s.vfs, double(dt_sec), fb_w, fb_h, out_ui,
                                            s.catalog.get());
}

namespace fh2ui {

void prefetch_fh2_buy_car_thumbnails(GameSession& s) {
  const auto& sh = s.sys.game_shell;
  if (sh.active_screen() != ShellScreen::kGarage) return;
  const std::vector<size_t> vis = sh.visible_garage_indices();
  if (vis.empty()) return;
  const size_t cur = std::min(sh.garage_cursor(), vis.size() - 1u);
  for (size_t i = (cur > 2u) ? (cur - 2u) : 0u; i < std::min(vis.size(), cur + 6u); ++i)
    (void)s.ensure_shell_car_artwork(vis[i]);
}

}  // namespace fh2ui

}  // namespace carview
