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

ShellStepResult MultiGameShell::handle_input_upgrade_tuning(ShellNavInput nav) {
  ShellStepResult res{};
  if (nav == ShellNavInput::kBack) {
    open(ShellScreen::kMainMenu);
    return res;
  }
  if (nav == ShellNavInput::kTabNext || nav == ShellNavInput::kTabPrev) {
    upgrade_tab_ = (upgrade_tab_ == 0) ? 1 : 0;
    return res;
  }
  if (upgrade_tab_ == 0) {
    if (nav == ShellNavInput::kUp) {
      upgrade_cursor_ = (upgrade_cursor_ + kUpgradeCategoryCount - 1) % kUpgradeCategoryCount;
    } else if (nav == ShellNavInput::kDown) {
      upgrade_cursor_ = (upgrade_cursor_ + 1) % kUpgradeCategoryCount;
    } else if (nav == ShellNavInput::kConfirm) {
      if (buy_or_install_upgrade(upgrade_cursor_)) {
        res.apply_tuning = true;
        res.dirty_physics_rebuild = true;
        res.save_requested = true;
      }
    }
  } else {
    if (nav == ShellNavInput::kUp) {
      tuning_cursor_ = (tuning_cursor_ + kTuningSliderCount - 1) % kTuningSliderCount;
    } else if (nav == ShellNavInput::kDown) {
      tuning_cursor_ = (tuning_cursor_ + 1) % kTuningSliderCount;
    } else if (nav == ShellNavInput::kLeft || nav == ShellNavInput::kRight) {
      const double dir = (nav == ShellNavInput::kRight) ? 1.0 : -1.0;
      switch (tuning_cursor_) {
        case 0:
          tuning_.tyre_psi_front = std::clamp(tuning_.tyre_psi_front + dir * 0.5, 15.0, 55.0);
          break;
        case 1:
          tuning_.tyre_psi_rear = std::clamp(tuning_.tyre_psi_rear + dir * 0.5, 15.0, 55.0);
          break;
        case 2:
          tuning_.final_drive = std::clamp(tuning_.final_drive + dir * 0.05, 2.20, 6.10);
          break;
        case 3:
          tuning_.downforce_front_n = std::clamp(tuning_.downforce_front_n + dir * 25.0, 100.0, 1800.0);
          break;
        case 4:
          tuning_.downforce_rear_n = std::clamp(tuning_.downforce_rear_n + dir * 25.0, 150.0, 2400.0);
          break;
        case 5:
          tuning_.brake_balance_front = std::clamp(tuning_.brake_balance_front + dir * 0.02, 0.30, 0.75);
          break;
        case 6:
          tuning_.diff_accel_rear = std::clamp(tuning_.diff_accel_rear + dir * 0.05, 0.00, 1.00);
          break;
        case 7:
          tuning_.camber_front_deg = std::clamp(tuning_.camber_front_deg + dir * 0.1, -5.0, 5.0);
          break;
        case 8:
          tuning_.camber_rear_deg = std::clamp(tuning_.camber_rear_deg + dir * 0.1, -5.0, 5.0);
          break;
        case 9:
          tuning_.arb_front = std::clamp(tuning_.arb_front + dir * 1.0, 1.0, 65.0);
          break;
        case 10:
          tuning_.arb_rear = std::clamp(tuning_.arb_rear + dir * 1.0, 1.0, 65.0);
          break;
        case 11:
          tuning_.spring_front_n_per_mm = std::clamp(tuning_.spring_front_n_per_mm + dir * 5.0, 40.0, 260.0);
          break;
        case 12:
          tuning_.spring_rear_n_per_mm = std::clamp(tuning_.spring_rear_n_per_mm + dir * 5.0, 40.0, 260.0);
          break;
        case 13:
          tuning_.ride_height_front_m = std::clamp(tuning_.ride_height_front_m + dir * 0.005, -0.06, 0.06);
          break;
        case 14:
          tuning_.diff_decel_rear = std::clamp(tuning_.diff_decel_rear + dir * 0.05, 0.00, 1.00);
          break;
        case 15:
          tuning_.diff_center_split = std::clamp(tuning_.diff_center_split + dir * 0.05, 0.00, 1.00);
          break;
        default:
          break;
      }
      dirty_physics_rebuild_ = true;
      res.apply_tuning = true;
      res.dirty_physics_rebuild = true;
      status_banner_ = "LIVE TUNING UPDATED";
    } else if (nav == ShellNavInput::kConfirm) {
      dirty_physics_rebuild_ = true;
      res.apply_tuning = true;
      res.dirty_physics_rebuild = true;
      res.save_requested = true;
      status_banner_ = "TUNING SETUP SAVED & APPLIED";
    }
  }
  return res;
}

ShellStepResult MultiGameShell::handle_input_pre_race(ShellNavInput nav) {
  ShellStepResult res{};
  if (nav == ShellNavInput::kBack) {
    open(ShellScreen::kEventPicker);
    return res;
  }
  if (nav == ShellNavInput::kTabNext || nav == ShellNavInput::kTabPrev) {
    set_prerace_tab(prerace_tab_ == 0 ? 1 : 0);
    return res;
  }
  const size_t kPreRaceRows = (prerace_tab_ == 0) ? 5u : 6u;
  const size_t kStartRow = kPreRaceRows - 1u;
  if (nav == ShellNavInput::kUp) {
    prerace_cursor_ = (prerace_cursor_ + kPreRaceRows - 1) % kPreRaceRows;
  } else if (nav == ShellNavInput::kDown) {
    prerace_cursor_ = (prerace_cursor_ + 1) % kPreRaceRows;
  } else if (nav == ShellNavInput::kLeft || nav == ShellNavInput::kRight || nav == ShellNavInput::kConfirm) {
    const int delta = (nav == ShellNavInput::kLeft) ? -1 : 1;
    if (prerace_cursor_ == kStartRow && nav == ShellNavInput::kConfirm) {
      if (const auto* ev = selected_event(); ev && !ev->world_or_hub.empty()) {
        res.selected_world_or_hub = ev->world_or_hub;
      }
      res.start_race = true;
      close();
    } else if (prerace_tab_ == 0) {
      if (prerace_cursor_ == 0) {
        res.assists_changed = step_assist_setting("abs", delta);
      } else if (prerace_cursor_ == 1) {
        res.assists_changed = step_assist_setting("tcs", delta);
      } else if (prerace_cursor_ == 2) {
        res.assists_changed = step_assist_setting("stm", delta);
      } else if (prerace_cursor_ == 3) {
        res.assists_changed = step_assist_setting("suggested_line", delta);
      }
    } else {
      if (prerace_cursor_ == 0) {
        res.assists_changed = step_assist_setting("steering_mode", delta);
      } else if (prerace_cursor_ == 1) {
        res.assists_changed = step_assist_setting("shifting_mode", delta);
      } else if (prerace_cursor_ == 2) {
        res.assists_changed = step_assist_setting("damage_mode", delta);
      } else if (prerace_cursor_ == 3) {
        res.assists_changed = step_assist_setting("rewind_enabled", delta);
      } else if (prerace_cursor_ == 4) {
        res.assists_changed = step_assist_setting("ai_difficulty", delta);
      }
    }
  }
  return res;
}

ShellStepResult MultiGameShell::handle_input_post_race(ShellNavInput nav) {
  ShellStepResult res{};
  auto& page = post_race_.page;
  if (page == ResultPage::kStandings) {
    if (nav == ShellNavInput::kSecondary) page = ResultPage::kRestartPrompt;
    if (nav == ShellNavInput::kConfirm) res.accept_race_result = true;
    return res;
  }
  if (page == ResultPage::kRestartPrompt) {
    if (nav == ShellNavInput::kBack) page = ResultPage::kStandings;
    if (nav == ShellNavInput::kConfirm) res.restart_race = true;
    return res;
  }
  if (page == ResultPage::kRewards) {
    if (nav == ShellNavInput::kConfirm) open(ShellScreen::kMainMenu);
    return res;
  }
  if (nav == ShellNavInput::kConfirm) {
    if (!post_race_claimed_) {
      credits_ += post_race_.base_cr + post_race_.assist_bonus_cr + post_race_.clean_bonus_cr;
      driver_xp_ += post_race_.xp_earned;
      driver_level_ = std::max(driver_level_, post_race_.driver_level);
      if (selected_event_idx_ < events_.size()) {
        events_[selected_event_idx_].completed = true;
      }
      post_race_claimed_ = true;
    }
    res.save_requested = true;
    status_banner_ = "RESULTS SAVED - +" +
                     format_credits(post_race_.base_cr + post_race_.assist_bonus_cr + post_race_.clean_bonus_cr);
    open(ShellScreen::kMainMenu);
  } else if (nav == ShellNavInput::kSecondary) {
    res.restart_race = true;
    status_banner_ = "RESTARTING RACE";
    close();
  } else if (nav == ShellNavInput::kBack) {
    open(ShellScreen::kMainMenu);
  }
  return res;
}

void MultiGameShell::handle_input_livery_paint(ShellNavInput nav, ShellStepResult& res) {
  constexpr size_t kPaintRows = 3;
  if (nav == ShellNavInput::kUp) {
    livery_paint_row_ = (livery_paint_row_ + kPaintRows - 1) % kPaintRows;
  } else if (nav == ShellNavInput::kDown) {
    livery_paint_row_ = (livery_paint_row_ + 1) % kPaintRows;
  } else if (nav == ShellNavInput::kLeft || nav == ShellNavInput::kRight) {
    const bool right = (nav == ShellNavInput::kRight);
    if (livery_paint_row_ == 0) {
      apply_livery_finish(right ? ((livery_finish_idx_ + 1) % kPaintFinishCount)
                                : ((livery_finish_idx_ + kPaintFinishCount - 1) % kPaintFinishCount));
      res.apply_custom_livery = true;
    } else if (livery_paint_row_ == 1) {
      apply_livery_swatch(right ? ((livery_swatch_idx_ + 1) % kPaintSwatchCount)
                                : ((livery_swatch_idx_ + kPaintSwatchCount - 1) % kPaintSwatchCount));
      res.apply_custom_livery = true;
    } else {
      livery_preset_idx_ = right ? ((livery_preset_idx_ + 1) % kLiveryPresetCount)
                                 : ((livery_preset_idx_ + kLiveryPresetCount - 1) % kLiveryPresetCount);
    }
  } else if (nav == ShellNavInput::kConfirm) {
    if (livery_paint_row_ == 0)
      apply_livery_finish((livery_finish_idx_ + 1) % kPaintFinishCount);
    else if (livery_paint_row_ == 1)
      apply_livery_swatch(livery_swatch_idx_);
    else
      load_livery_preset(livery_preset_idx_);
    res.apply_custom_livery = true;
  }
}

void MultiGameShell::handle_input_livery_vinyls(ShellNavInput nav, ShellStepResult& res) {
  if (nav == ShellNavInput::kUp) {
    livery_vinyl_row_ = (livery_vinyl_row_ + kLiveryVinylRowCount - 1) % kLiveryVinylRowCount;
    return;
  }
  if (nav == ShellNavInput::kDown) {
    livery_vinyl_row_ = (livery_vinyl_row_ + 1) % kLiveryVinylRowCount;
    return;
  }
  if (nav == ShellNavInput::kLeft || nav == ShellNavInput::kRight) {
    const bool right = (nav == ShellNavInput::kRight);
    const float dir = right ? 1.0f : -1.0f;
    if (livery_vinyl_row_ == 0) {
      livery_shape_idx_ = right ? ((livery_shape_idx_ + 1) % kVinylShapeCount)
                                : ((livery_shape_idx_ + kVinylShapeCount - 1) % kVinylShapeCount);
      status_banner_ = std::string("SHAPE: ") + vinyl_shapes()[livery_shape_idx_].full_name;
    } else if (livery_vinyl_row_ == 5) {
      livery_ink_idx_ =
          right ? ((livery_ink_idx_ + 1) % kVinylInkCount) : ((livery_ink_idx_ + kVinylInkCount - 1) % kVinylInkCount);
      if (!livery_doc_.layers.empty()) {
        livery_doc_.layers[std::min(livery_layer_cursor_, livery_doc_.layers.size() - 1)].rgba =
            vinyl_inks()[livery_ink_idx_].rgba;
        res.apply_custom_livery = true;
      }
      status_banner_ = std::string("VINYL INK: ") + vinyl_inks()[livery_ink_idx_].name;
    } else if (livery_vinyl_row_ >= 1 && livery_vinyl_row_ <= 4) {
      if (livery_doc_.layers.empty()) {
        status_banner_ = "STAMP A VINYL LAYER FIRST";
        return;
      }
      auto& layer = livery_doc_.layers[std::min(livery_layer_cursor_, livery_doc_.layers.size() - 1)];
      if (livery_vinyl_row_ == 1)
        layer.x = std::clamp(layer.x + dir * 0.05f, 0.0f, 1.0f);
      else if (livery_vinyl_row_ == 2)
        layer.y = std::clamp(layer.y + dir * 0.05f, 0.0f, 1.0f);
      else if (livery_vinyl_row_ == 3) {
        layer.scale_x = std::clamp(layer.scale_x + dir * 0.05f, 0.05f, 0.95f);
        layer.scale_y = std::clamp(layer.scale_y + dir * 0.05f, 0.05f, 0.95f);
      } else {
        layer.rotation_deg = wrap_deg_0_355(layer.rotation_deg + dir * 5.0f);
      }
      res.apply_custom_livery = true;
      status_banner_ = "TRANSFORM UPDATED - LIVE REBAKE";
    }
    return;
  }
  if (nav != ShellNavInput::kConfirm) return;
  if (livery_vinyl_row_ == 0 || livery_vinyl_row_ == 6) {
    if (stamp_new_vinyl_layer()) res.apply_custom_livery = true;
  } else if (livery_vinyl_row_ == 7) {
    if (mirror_active_vinyl_layer()) res.apply_custom_livery = true;
  } else if (livery_vinyl_row_ == 8) {
    if (delete_active_vinyl_layer()) res.apply_custom_livery = true;
  } else if (livery_vinyl_row_ == 9) {
    saved_livery_snapshot_ = export_livery_text();
    res.save_livery_file = true;
    res.save_requested = true;
    status_banner_ = "LIVERY DESIGN SAVED";
  } else if (livery_vinyl_row_ == 10) {
    res.load_livery_file = true;
    if (!saved_livery_snapshot_.empty() && import_livery_text(saved_livery_snapshot_))
      res.apply_custom_livery = true;
    else
      status_banner_ = "LOAD LIVERY FILE REQUESTED";
  } else {
    res.apply_custom_livery = true;
    status_banner_ = "LIVERY REBAKED";
  }
}

void MultiGameShell::handle_input_livery_layers(ShellNavInput nav, ShellStepResult& res) {
  if (livery_doc_.layers.empty()) return;
  if (nav == ShellNavInput::kUp) {
    livery_layer_cursor_ = (livery_layer_cursor_ + livery_doc_.layers.size() - 1) % livery_doc_.layers.size();
  } else if (nav == ShellNavInput::kDown) {
    livery_layer_cursor_ = (livery_layer_cursor_ + 1) % livery_doc_.layers.size();
  } else if (nav == ShellNavInput::kLeft) {
    if (reorder_active_vinyl_layer(-1)) res.apply_custom_livery = true;
  } else if (nav == ShellNavInput::kRight) {
    if (reorder_active_vinyl_layer(+1)) res.apply_custom_livery = true;
  } else if (nav == ShellNavInput::kConfirm) {
    livery_tab_ = 1;
    livery_vinyl_row_ = 1;
  }
}

ShellStepResult MultiGameShell::handle_input_livery(ShellNavInput nav) {
  ShellStepResult res{};
  if (nav == ShellNavInput::kBack) {
    open(ShellScreen::kMainMenu);
    return res;
  }
  if (nav == ShellNavInput::kTabNext) {
    livery_tab_ = (livery_tab_ + 1) % 3;
    clamp_cursors();
    return res;
  }
  if (nav == ShellNavInput::kTabPrev) {
    livery_tab_ = (livery_tab_ + 2) % 3;
    clamp_cursors();
    return res;
  }
  if (livery_tab_ == 0)
    handle_input_livery_paint(nav, res);
  else if (livery_tab_ == 1)
    handle_input_livery_vinyls(nav, res);
  else
    handle_input_livery_layers(nav, res);
  return res;
}

}  // namespace carview
