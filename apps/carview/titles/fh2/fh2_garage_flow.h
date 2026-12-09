// FH2 Slice 5 Horizon Hub Garage, MY CARS live swap, 3D uiworkshop Auto/Custom Upgrades,
// Paint Shop Color Select, and LEAVING GARAGE interactive UI state machine.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "titles/fh2/fh2_retail_ui.h"
#include "ui.h"
#include "ui/ui4_screen_stack.h"

namespace carview {

struct GameSession;
class MultiGameShell;

enum class Fh2GaragePhase : uint8_t {
  kNone = 0,
  kHubLanding,           // SISTERON landing menu (PROGRESS 5/8 | PC SETTINGS | GARAGE)
  kGarageMenu,           // SISTERON / GARAGE or SELECT CAR / GARAGE (4 tiles)
  kMyCarsBrowser,        // MY CARS horizontal carousel + optional SELECT AN ACTION modal
  kSwapLoading,          // Saving content... + loading screen during car swap -> kGarageMenu
  kUpgradesMenu,         // GARAGE / UPGRADES (AUTO UPGRADE | CUSTOM UPGRADE | MY UPGRADE SETUPS)
  kWorkshopLoading,      // Loading 3D uipaintshop/uiworkshop bay
  kAutoUpgradeInfo,      // AUTO UPGRADE info modal ((A) Ok (B) Cancel)
  kAutoUpgradeClasses,   // UPGRADES / AUTO UPGRADE class cards (D 500 | C 600 | B 700 | A 800 | S1 900)
  kAutoUpgradeBuyModal,  // BUY AND INSTALL modal (PREVIOUS -> NEW stats + CR cost)
  kAutoUpgradeSaving,    // SAVING after auto-upgrade install -> returns to kUpgradesMenu
  kCustomUpgradeCats,    // UPGRADES / CUSTOM UPGRADE 6 category icon tiles
  kPaintShopMenu,        // GARAGE / PAINT SHOP landing tiles
  kPaintColorSelect,     // PAINT SHOP / COLOR SELECT 5 tabs + 10x24 swatch grid
  kLeavingGarageModal,   // LEAVING GARAGE confirmation modal ((A) Ok (B) Cancel)
  kLeavingLoading,       // Loading back to Sisteron open world -> kHubLanding
};

struct Fh2AutoUpgradePreview {
  int prev_pi = 0;
  int new_pi = 0;
  std::string prev_class;
  std::string new_class;
  int prev_weight_kg = 1400;
  int new_weight_kg = 1300;
  int prev_power_kw = 200;
  int new_power_kw = 250;
  float prev_lat_g = 0.75f;
  float new_lat_g = 0.82f;
  int64_t cost_cr = 0;
  bool valid = false;
};

struct Fh2GarageFlowState {
  Fh2GaragePhase phase = Fh2GaragePhase::kNone;
  double phase_elapsed_s = 0.0;
  Ui4WorkTransition load_tx{};
  bool in_workshop_bay = false;
  bool entered_workshop_paint = false;
  bool opened_from_pause = false;
  bool has_swapped_car = false;
  bool auto_upgrade_info_dismissed = false;

  std::string hub_name = "SISTERON";
  int hub_landing_cursor = 0;    // 0=PROGRESS, 1=PC SETTINGS, 2=GARAGE
  int garage_menu_cursor = 0;    // 0=PAINT SHOP, 1=UPGRADES, 2=MY CARS, 3=BARN FINDS
  int upgrades_menu_cursor = 0;  // 0=AUTO UPGRADE, 1=CUSTOM UPGRADE, 2=MY UPGRADE SETUPS
  int custom_cat_cursor = 0;     // 0..5 (Aero, Tires/Rims, Engine, Platform, Drivetrain, Conversion)
  int paint_menu_cursor = 1;     // 0=MY CARS, 1=PAINT CAR, 2=DESIGNS, ...
  int paint_tab = 0;             // 0=NORMAL, 1=METALLIC, 2=MATTE, 3=SPECIAL, 4=MANUFACTURER
  int paint_col = 1;             // 0..23 swatch column
  int paint_row = 4;             // 0..9 swatch row

  // MY CARS horizontal carousel + SELECT AN ACTION modal
  size_t my_cars_cursor = 0u;
  bool my_cars_action_open = false;
  int my_cars_action_cursor = 0;  // 0=GET IN CAR, 1=VIEW CAR, 2=SELL CAR, 3=VIEW HISTORY
  std::string pending_swap_media;
  std::string pending_swap_label;

  // AUTO UPGRADE target class (0=D 500, 1=C 600, 2=B 700, 3=A 800, 4=S1 900)
  int auto_class_cursor = 0;
  Fh2AutoUpgradePreview auto_preview{};
  Fh2GaragePhase workshop_target_phase = Fh2GaragePhase::kAutoUpgradeInfo;

  bool is_active() const { return phase != Fh2GaragePhase::kNone; }
  bool is_loading() const {
    return phase == Fh2GaragePhase::kSwapLoading || phase == Fh2GaragePhase::kWorkshopLoading ||
           phase == Fh2GaragePhase::kLeavingLoading;
  }
  bool in_workshop() const { return in_workshop_bay; }
  bool is_in_workshop_bay() const { return in_workshop_bay; }
};

namespace fh2ui {

// Opens the SISTERON / <hub> Destination Hub Landing Menu (PROGRESS | PC SETTINGS | GARAGE).
void open_fh2_hub_landing_menu(Fh2GarageFlowState& gf, std::string_view hub_name);

// Opens MY CARS browser directly (e.g. from Pause CARS tab) with clean back-stack return.
void open_fh2_my_cars_from_pause(Fh2GarageFlowState& gf, GameSession& s);

// Returns owned catalog indices in retail MY CARS order (active car first, then PI ascending).
std::vector<size_t> collect_fh2_owned_garage_order(const MultiGameShell& shell);

// Renders retail MY CARS 6-card horizontal browser + optional SELECT AN ACTION modal.
void draw_fh2_retail_my_cars_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx,
                                   const Fh2GarageFlowState& gf, float fw, float fh, ui::List& out_ui);

// Renders UPGRADES / AUTO UPGRADE 5-class selector cards (D 500 .. S1 900).
void draw_fh2_auto_upgrade_classes_scene(const Fh2RetailMenuContext& ctx, const Fh2GarageFlowState& gf, float fw,
                                         float fh, ui::List& out_ui);

// Renders BUY AND INSTALL modal (PREVIOUS -> NEW stats + CR cost + orange BUY bar).
void draw_fh2_auto_upgrade_buy_modal_scene(const Fh2RetailMenuContext& ctx, const Fh2GarageFlowState& gf, float fw,
                                           float fh, ui::List& out_ui);

// Renders UPGRADES / CUSTOM UPGRADE 6 category icon tiles.
void draw_fh2_custom_upgrade_cats_scene(const Fh2RetailMenuContext& ctx, const Fh2GarageFlowState& gf, float fw,
                                        float fh, ui::List& out_ui);

// Renders Anthem PlayerBar for garage/workshop screens.
void draw_fh2_garage_top_bar(const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui);

// Draws FH2 yellow breadcrumb banner (dim prefix + bold dark title).
void draw_fh2_yellow_breadcrumb(ui::List& l, float fw, float fh, float x0_c, float y0_c, float min_w_c,
                                const std::string& dim_prefix, const std::string& bold_title);

}  // namespace fh2ui
}  // namespace carview
