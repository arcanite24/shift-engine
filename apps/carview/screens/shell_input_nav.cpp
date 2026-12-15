#include "screens/shell_host.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <utility>

#include "screens/shell_internal.h"
#include "shift/core/string_utils.h"

namespace carview {
using namespace shell_detail;
using shift::core::lower_ascii;
using shift::core::upper_ascii;

ShellStepResult MultiGameShell::handle_input(ShellNavInput nav) {
  ShellStepResult res{};
  if (screen_ == ShellScreen::kHidden || nav == ShellNavInput::kNone) return res;
  switch (screen_) {
    case ShellScreen::kMainMenu:
      return handle_input_main_menu(nav);
    case ShellScreen::kEventPicker:
      return handle_input_event_picker(nav);
    case ShellScreen::kGarage:
      return handle_input_garage(nav);
    case ShellScreen::kUpgradeTuning:
      return handle_input_upgrade_tuning(nav);
    case ShellScreen::kPreRace:
      return handle_input_pre_race(nav);
    case ShellScreen::kPostRace:
      return handle_input_post_race(nav);
    case ShellScreen::kLiveryEditor:
      return handle_input_livery(nav);
    case ShellScreen::kPerks:
      return handle_input_perks(nav);
    case ShellScreen::kWheelspin:
      if (nav == ShellNavInput::kBack)
        open(ShellScreen::kMainMenu);
      else if (nav == ShellNavInput::kConfirm || nav == ShellNavInput::kFilter)
        res.spin_fh2_wheelspin = true;
      return res;
    case ShellScreen::kStarterCar:
      return handle_input_starter_car(nav);
    case ShellScreen::kHidden:
      break;
  }
  return res;
}

namespace {

enum class Fh2MenuAction {
  kNone,
  kEvents,
  kModeRoadtrip,
  kModeBucketList,
  kModeChampionship,
  kModeShowcase,
  kModeCarMeet,
  kPerks,
  kWheelspin,
  kWorldMap,
  kAutoshow,
  kMyGarage,
  kShowroom,
  kUpgrades,
  kTuning,
  kLivery,
  kPhotoMode,
  kControls,
  kEngineSettings,
  kPreRace,
  kStartRace,
};

Fh2MenuAction lookup_fh2_menu_action(int tab, size_t cursor) {
  static constexpr std::array<Fh2MenuAction, 10> kTab0 = {
      Fh2MenuAction::kEvents,   Fh2MenuAction::kModeRoadtrip, Fh2MenuAction::kModeBucketList, Fh2MenuAction::kPerks,
      Fh2MenuAction::kWorldMap, Fh2MenuAction::kAutoshow,     Fh2MenuAction::kEngineSettings, Fh2MenuAction::kUpgrades,
      Fh2MenuAction::kLivery,   Fh2MenuAction::kStartRace};
  static constexpr std::array<Fh2MenuAction, 6> kTab1 = {
      Fh2MenuAction::kWorldMap,       Fh2MenuAction::kModeRoadtrip, Fh2MenuAction::kModeChampionship,
      Fh2MenuAction::kModeBucketList, Fh2MenuAction::kModeShowcase, Fh2MenuAction::kStartRace};
  static constexpr std::array<Fh2MenuAction, 6> kTab2 = {Fh2MenuAction::kMyGarage, Fh2MenuAction::kAutoshow,
                                                         Fh2MenuAction::kUpgrades, Fh2MenuAction::kLivery,
                                                         Fh2MenuAction::kShowroom, Fh2MenuAction::kStartRace};
  static constexpr std::array<Fh2MenuAction, 5> kTab3 = {Fh2MenuAction::kModeCarMeet, Fh2MenuAction::kModeShowcase,
                                                         Fh2MenuAction::kPhotoMode, Fh2MenuAction::kEvents,
                                                         Fh2MenuAction::kStartRace};
  static constexpr std::array<Fh2MenuAction, 6> kTab4 = {
      Fh2MenuAction::kPerks,          Fh2MenuAction::kWheelspin,
      Fh2MenuAction::kModeBucketList, Fh2MenuAction::kModeChampionship,
      Fh2MenuAction::kModeShowcase,   Fh2MenuAction::kStartRace};
  static constexpr std::array<Fh2MenuAction, 5> kTab5 = {Fh2MenuAction::kEngineSettings, Fh2MenuAction::kControls,
                                                         Fh2MenuAction::kPreRace, Fh2MenuAction::kPhotoMode,
                                                         Fh2MenuAction::kTuning};
  switch (std::clamp(tab, 0, 5)) {
    case 0:
      return cursor < kTab0.size() ? kTab0[cursor] : Fh2MenuAction::kNone;
    case 1:
      return cursor < kTab1.size() ? kTab1[cursor] : Fh2MenuAction::kNone;
    case 2:
      return cursor < kTab2.size() ? kTab2[cursor] : Fh2MenuAction::kNone;
    case 3:
      return cursor < kTab3.size() ? kTab3[cursor] : Fh2MenuAction::kNone;
    case 4:
      return cursor < kTab4.size() ? kTab4[cursor] : Fh2MenuAction::kNone;
    default:
      return cursor < kTab5.size() ? kTab5[cursor] : Fh2MenuAction::kNone;
  }
}

}  // namespace

void MultiGameShell::handle_input_main_menu_fh2_confirm(ShellStepResult& res) {
  auto focus_fh2_mode = [&](std::string_view want) {
    open(ShellScreen::kEventPicker);
    if (!has_fh2_career_events()) return;
    for (size_t idx = 0; idx < fh2_career_events_.size(); ++idx) {
      if (lower_ascii(fh2_career_events_[idx].mode) == want) {
        event_cursor_ = idx;
        break;
      }
    }
  };
  switch (lookup_fh2_menu_action(fh2_pause_tab_, main_cursor_)) {
    case Fh2MenuAction::kEvents:
      open(ShellScreen::kEventPicker);
      break;
    case Fh2MenuAction::kModeRoadtrip:
      focus_fh2_mode("roadtrip");
      break;
    case Fh2MenuAction::kModeBucketList:
      focus_fh2_mode("bucketlist");
      break;
    case Fh2MenuAction::kModeChampionship:
      focus_fh2_mode("championship");
      break;
    case Fh2MenuAction::kModeShowcase:
      focus_fh2_mode("showcase");
      break;
    case Fh2MenuAction::kModeCarMeet:
      if (has_fh2_career_events()) {
        focus_fh2_mode("carmeet");
      } else {
        res.launch_fh2_mode = "carmeet";
        res.launch_fh2_id = 0;
        status_banner_ = "ENTERING HORIZON CAR MEET";
        close();
      }
      break;
    case Fh2MenuAction::kPerks:
      open(ShellScreen::kPerks);
      break;
    case Fh2MenuAction::kWheelspin:
      open(ShellScreen::kWheelspin);
      break;
    case Fh2MenuAction::kWorldMap:
      res.open_fh2_world_map = true;
      status_banner_ = "OPENING HORIZON WORLD MAP";
      close();
      break;
    case Fh2MenuAction::kAutoshow:
      garage_tab_ = 0;
      open(ShellScreen::kGarage);
      break;
    case Fh2MenuAction::kMyGarage:
      garage_tab_ = 1;
      open(ShellScreen::kGarage);
      break;
    case Fh2MenuAction::kShowroom:
      res.open_fh2_showroom = true;
      status_banner_ = "LAUNCHING HORIZON AUTOSHOW TURNTABLE";
      close();
      break;
    case Fh2MenuAction::kUpgrades:
      upgrade_tab_ = 0;
      open(ShellScreen::kUpgradeTuning);
      break;
    case Fh2MenuAction::kTuning:
      upgrade_tab_ = 1;
      open(ShellScreen::kUpgradeTuning);
      break;
    case Fh2MenuAction::kLivery:
      open(ShellScreen::kLiveryEditor);
      break;
    case Fh2MenuAction::kPhotoMode:
      res.open_photo_mode = true;
      status_banner_ = "LAUNCHING PHOTO MODE";
      close();
      break;
    case Fh2MenuAction::kControls:
      res.open_controls = true;
      status_banner_ = "OPENING CONTROLS LAYOUT";
      close();
      break;
    case Fh2MenuAction::kEngineSettings:
      res.open_engine_settings = true;
      status_banner_ = "OPENING ENGINE SETTINGS";
      close();
      break;
    case Fh2MenuAction::kPreRace:
      open(ShellScreen::kPreRace);
      break;
    case Fh2MenuAction::kStartRace:
      close();
      res.start_race = true;
      break;
    case Fh2MenuAction::kNone:
      break;
  }
}

void MultiGameShell::handle_input_main_menu_fm_confirm(ShellStepResult& res) {
  if (main_cursor_ == 0 || main_cursor_ == 1)
    open(ShellScreen::kEventPicker);
  else if (main_cursor_ == 2) {
    garage_tab_ = 0;
    open(ShellScreen::kGarage);
  } else if (main_cursor_ == 3) {
    garage_tab_ = 1;
    open(ShellScreen::kGarage);
  } else if (main_cursor_ == 4) {
    upgrade_tab_ = 0;
    open(ShellScreen::kUpgradeTuning);
  } else if (main_cursor_ == 5)
    open(ShellScreen::kLiveryEditor);
  else if (main_cursor_ == 6) {
    if (profile_.has_autovista) {
      res.launch_autovista = true;
      status_banner_ = "LAUNCHING AUTOVISTA SHOWROOM";
      close();
    } else {
      open(ShellScreen::kPreRace);
    }
  } else if (main_cursor_ == 7) {
    close();
    res.start_race = true;
  }
}

ShellStepResult MultiGameShell::handle_input_main_menu(ShellNavInput nav) {
  ShellStepResult res{};
  const size_t kMenuCount = shell_titles::main_menu_items(profile_, fh2_pause_tab_).second;
  if (profile_.has_pause_tabs && nav == ShellNavInput::kTabNext) {
    set_fh2_pause_tab((fh2_pause_tab_ + 1) % 6);
    return res;
  }
  if (profile_.has_pause_tabs && nav == ShellNavInput::kTabPrev) {
    set_fh2_pause_tab((fh2_pause_tab_ + 5) % 6);
    return res;
  }
  if (nav == ShellNavInput::kUp || (profile_.has_pause_tabs && nav == ShellNavInput::kLeft)) {
    main_cursor_ = (main_cursor_ + kMenuCount - 1) % kMenuCount;
  } else if (nav == ShellNavInput::kDown || (profile_.has_pause_tabs && nav == ShellNavInput::kRight)) {
    main_cursor_ = (main_cursor_ + 1) % kMenuCount;
  } else if (nav == ShellNavInput::kBack) {
    close();
  } else if (nav == ShellNavInput::kConfirm) {
    if (profile_.has_pause_tabs)
      handle_input_main_menu_fh2_confirm(res);
    else
      handle_input_main_menu_fm_confirm(res);
  }
  return res;
}

ShellStepResult MultiGameShell::handle_input_event_picker(ShellNavInput nav) {
  ShellStepResult res{};
  if (nav == ShellNavInput::kBack) {
    open(ShellScreen::kMainMenu);
    return res;
  }
  if (profile_.has_barn_finds && nav == ShellNavInput::kTabNext) {
    const int slot = first_claimable_barn_find_slot();
    if (slot >= 0) {
      auto& barn = fh2_barn_finds_[static_cast<size_t>(slot)];
      barn.claimed = true;
      res.claim_barn_find_idx = barn.index;
      res.save_requested = true;
      status_banner_ = "CLAIMED BARN FIND: " + upper_ascii(barn.name);
    }
    return res;
  }
  if (has_fh2_career_events()) {
    if (nav == ShellNavInput::kUp) {
      event_cursor_ = (event_cursor_ + fh2_career_events_.size() - 1) % fh2_career_events_.size();
    } else if (nav == ShellNavInput::kDown) {
      event_cursor_ = (event_cursor_ + 1) % fh2_career_events_.size();
    } else if (nav == ShellNavInput::kConfirm) {
      const auto& row = fh2_career_events_[std::min(event_cursor_, fh2_career_events_.size() - 1)];
      res.launch_fh2_mode = row.mode;
      res.launch_fh2_id = row.id;
      status_banner_ = "LAUNCHING " + fh2_career_category_label(row) + ": " + upper_ascii(row.title);
      close();
    }
    return res;
  }
  if (events_.empty()) return res;
  if (nav == ShellNavInput::kUp) {
    event_cursor_ = (event_cursor_ + events_.size() - 1) % events_.size();
  } else if (nav == ShellNavInput::kDown) {
    event_cursor_ = (event_cursor_ + 1) % events_.size();
  } else if (nav == ShellNavInput::kConfirm) {
    selected_event_idx_ = event_cursor_;
    const auto& ev = events_[selected_event_idx_];
    if (!ev.world_or_hub.empty()) {
      res.switch_hub_or_track = true;
      res.selected_world_or_hub = ev.world_or_hub;
    }
    status_banner_ = "SELECTED EVENT: " + ev.title;
    open(ShellScreen::kPreRace);
  }
  return res;
}

ShellStepResult MultiGameShell::handle_input_garage(ShellNavInput nav) {
  ShellStepResult res{};
  if (nav == ShellNavInput::kBack) {
    open(ShellScreen::kMainMenu);
    return res;
  }
  if (nav == ShellNavInput::kTabNext || nav == ShellNavInput::kTabPrev) {
    garage_tab_ = (garage_tab_ == 0) ? 1 : 0;
    garage_cursor_ = 0;
    clamp_cursors();
    return res;
  }
  if (nav == ShellNavInput::kLeft) {
    cycle_garage_make_filter(-1);
    return res;
  }
  if (nav == ShellNavInput::kRight || nav == ShellNavInput::kFilter) {
    cycle_garage_make_filter(+1);
    return res;
  }
  if (profile_.has_garage_showroom_turntable && nav == ShellNavInput::kSecondary) {
    res.open_fh2_showroom = true;
    status_banner_ = "LAUNCHING HORIZON AUTOSHOW TURNTABLE";
    close();
    return res;
  }
  const auto vis = visible_garage_indices();
  if (vis.empty()) return res;
  if (nav == ShellNavInput::kUp) {
    garage_cursor_ = (garage_cursor_ + vis.size() - 1) % vis.size();
  } else if (nav == ShellNavInput::kDown) {
    garage_cursor_ = (garage_cursor_ + 1) % vis.size();
  } else if (nav == ShellNavInput::kConfirm) {
    const size_t idx = vis[garage_cursor_];
    auto& car = cars_[idx];
    if (!car.owned) {
      if (credits_ >= car.price_cr) {
        credits_ -= car.price_cr;
        car.owned = true;
        active_car_idx_ = idx;
        res.swap_car = true;
        res.selected_car_media = car.media_name;
        res.save_requested = true;
        status_banner_ = "PURCHASED " + car.display_name + " (" + format_credits(car.price_cr) + ")";
      } else {
        status_banner_ = "INSUFFICIENT CREDITS - NEED " + format_credits(car.price_cr - credits_);
      }
    } else {
      active_car_idx_ = idx;
      res.swap_car = true;
      res.selected_car_media = car.media_name;
      status_banner_ = "EQUIPPED " + car.display_name;
    }
  }
  return res;
}

ShellStepResult MultiGameShell::handle_input_perks(ShellNavInput nav) {
  ShellStepResult res{};
  if (nav == ShellNavInput::kBack) {
    open(ShellScreen::kMainMenu);
    return res;
  }
  const size_t idx = std::min<size_t>(perk_cursor_, kFh2PerkCount - 1u);
  size_t row = idx / 5u;
  size_t col = idx % 5u;
  if (nav == ShellNavInput::kUp) {
    row = (row + 4u) % 5u;
    perk_cursor_ = row * 5u + col;
  } else if (nav == ShellNavInput::kDown) {
    row = (row + 1u) % 5u;
    perk_cursor_ = row * 5u + col;
  } else if (nav == ShellNavInput::kLeft) {
    col = (col + 4u) % 5u;
    perk_cursor_ = row * 5u + col;
  } else if (nav == ShellNavInput::kRight) {
    col = (col + 1u) % 5u;
    perk_cursor_ = row * 5u + col;
  } else if (nav == ShellNavInput::kConfirm) {
    const ResolvedFh2Perk perk = resolve_fh2_perk_at(fh2_perks_, idx);
    if (fh2_perk_unlocked_id(context_.fh2_perks_mask, perk.id)) {
      status_banner_ = perk.title + " ALREADY UNLOCKED";
    } else if (!fh2_perk_adjacent_to_unlocked_grid(fh2_perks_, context_.fh2_perks_mask, idx)) {
      status_banner_ = "LOCKED - UNLOCK AN ADJACENT PERK FIRST";
    } else if (context_.fh2_skill_points < perk.cost_sp) {
      status_banner_ = "NEED " + std::to_string(perk.cost_sp) + " SP FOR " + perk.title;
    } else {
      if (perk.id >= 0 && perk.id < static_cast<int>(kFh2PerkCount)) {
        context_.fh2_perks_mask |= (1u << static_cast<uint32_t>(perk.id));
      }
      context_.fh2_skill_points -= perk.cost_sp;
      res.unlock_fh2_perk_id = perk.id;
      res.save_requested = true;
      status_banner_ = "UNLOCKED PERK: " + perk.title;
    }
  } else if (nav == ShellNavInput::kFilter || nav == ShellNavInput::kTabNext) {
    const bool open_wheelspin_screen = (nav == ShellNavInput::kFilter || !fh2_perks_.empty());
    if (context_.fh2_pending_wheelspins > 0) {
      --context_.fh2_pending_wheelspins;
      res.spin_fh2_wheelspin = true;
      res.save_requested = true;
      status_banner_ = "SPINNING HORIZON WHEELSPIN!";
      if (open_wheelspin_screen) {
        open(ShellScreen::kWheelspin);
      }
    } else {
      status_banner_ = "NO PENDING WHEELSPINS - LEVEL UP TO EARN SPINS";
    }
  }
  return res;
}

ShellStepResult MultiGameShell::handle_input_starter_car(ShellNavInput nav) {
  ShellStepResult res{};
  const auto& opts = effective_starter_options();
  if (nav == ShellNavInput::kBack) {
    open(ShellScreen::kMainMenu);
    return res;
  }
  if (opts.empty()) return res;
  if (nav == ShellNavInput::kLeft || nav == ShellNavInput::kUp || nav == ShellNavInput::kTabPrev) {
    starter_cursor_ = (starter_cursor_ + opts.size() - 1) % opts.size();
  } else if (nav == ShellNavInput::kRight || nav == ShellNavInput::kDown || nav == ShellNavInput::kTabNext) {
    starter_cursor_ = (starter_cursor_ + 1) % opts.size();
  } else if (nav == ShellNavInput::kConfirm) {
    const auto& opt = opts[std::min(starter_cursor_, opts.size() - 1)];
    res.starter_car_media = opt.media_name;
    status_banner_ = "STARTER CAR SELECTED: " + upper_ascii(opt.display_name);
    close();
  }
  return res;
}

}  // namespace carview
