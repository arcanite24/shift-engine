// Pillar 5 unit tests: Interactive End-to-End Multi-Game Shell (FM3 & FH2).
// Verifies full career navigation, Showroom car purchase & swap, Upgrade PI/class
// deltas, live MotorsportTuning sliders, Pre-Race assists/CR bonus, Post-Race payout
// & save trigger, and HiDPI ui::List geometry invariants at 1280x720 & 2560x1440.
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "drive/motorsport_sim.h"
#include "screens/shell_host.h"
#include "ui.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

std::vector<carview::ShellCarEntry> make_fm3_cars() {
  std::vector<carview::ShellCarEntry> cars;
  {
    carview::ShellCarEntry c{};
    c.ordinal = 1;
    c.media_name = "AUD_R8_08";
    c.display_name = "2008 Audi R8 4.2 FSI";
    c.make_name = "Audi";
    c.year = 2008;
    c.base_pi = 555;
    c.current_pi = 555;
    c.class_letter = "A";
    c.price_cr = 120000;
    c.owned = true;
    c.stats_0_10 = {7.1f, 6.8f, 7.2f, 7.6f, 6.7f};
    cars.push_back(c);
  }
  {
    carview::ShellCarEntry c{};
    c.ordinal = 2;
    c.media_name = "ACU_15_ARX01B_08";
    c.display_name = "2008 Acura #15 Lowe's Fernandez ARX-01b";
    c.make_name = "Acura";
    c.year = 2008;
    c.base_pi = 845;
    c.current_pi = 845;
    c.class_letter = "R2";
    c.price_cr = 45000;
    c.owned = false;
    c.stats_0_10 = {8.4f, 9.2f, 8.8f, 8.3f, 9.1f};
    cars.push_back(c);
  }
  {
    carview::ShellCarEntry c{};
    c.ordinal = 3;
    c.media_name = "PEU_908_09";
    c.display_name = "2009 Peugeot #9 Team Total 908 HDi FAP";
    c.make_name = "Peugeot";
    c.year = 2009;
    c.base_pi = 965;
    c.current_pi = 965;
    c.class_letter = "R1";
    c.price_cr = 1500000;
    c.owned = false;
    c.stats_0_10 = {9.4f, 9.6f, 9.3f, 8.9f, 9.5f};
    cars.push_back(c);
  }
  return cars;
}

std::vector<carview::ShellCarEntry> make_fh2_cars() {
  std::vector<carview::ShellCarEntry> cars;
  {
    carview::ShellCarEntry c{};
    c.ordinal = 101;
    c.media_name = "REN_MeganeRS250_10";
    c.display_name = "2010 Renault Megane RS 250";
    c.make_name = "Renault";
    c.year = 2010;
    c.base_pi = 640;
    c.current_pi = 640;
    c.class_letter = "B";
    c.price_cr = 28000;
    c.owned = true;
    c.stats_0_10 = {6.1f, 6.4f, 6.3f, 6.0f, 6.2f};
    cars.push_back(c);
  }
  {
    carview::ShellCarEntry c{};
    c.ordinal = 102;
    c.media_name = "LAM_Huracan_14";
    c.display_name = "2014 Lamborghini Huracan LP 610-4";
    c.make_name = "Lamborghini";
    c.year = 2014;
    c.base_pi = 880;
    c.current_pi = 880;
    c.class_letter = "S1";
    c.price_cr = 60000;
    c.owned = false;
    c.stats_0_10 = {8.6f, 8.2f, 9.0f, 9.2f, 8.3f};
    cars.push_back(c);
  }
  return cars;
}

bool instance_finite_and_in_bounds(const carview::ui::Instance& it, float fb_w, float fb_h) {
  for (int k = 0; k < 4; ++k) {
    if (!std::isfinite(it.rect[k]) || !std::isfinite(it.p[k]) || !std::isfinite(it.q[k]) ||
        !std::isfinite(it.r[k]) || !std::isfinite(it.m[k])) {
      return false;
    }
  }
  if (it.rect[0] > it.rect[2] || it.rect[1] > it.rect[3]) return false;
  if (it.rect[0] < -1.0f || it.rect[1] < -1.0f || it.rect[2] > fb_w + 1.0f || it.rect[3] > fb_h + 1.0f) {
    return false;
  }
  return true;
}

void verify_screen_render(const carview::MultiGameShell& shell, carview::ShellScreen screen, const char* tag,
                          bool expect_open_center) {
  carview::MultiGameShell copy = shell;
  copy.open(screen);

  carview::ui::List list_720;
  copy.render(list_720, 1280, 720, "LAGUNA SECA | FULL", "2008 Acura ARX-01b");

  carview::ui::List list_1440;
  copy.render(list_1440, 2560, 1440, "LAGUNA SECA | FULL", "2008 Acura ARX-01b");

  char buf[160];
  std::snprintf(buf, sizeof(buf), "%s: 1280x720 non-empty (%zu items)", tag, list_720.items().size());
  check(list_720.items().size() >= 30, buf);

  std::snprintf(buf, sizeof(buf), "%s: 2560x1440 exact item parity with 1280x720", tag);
  check(list_1440.items().size() == list_720.items().size(), buf);

  bool all_ok_720 = true;
  bool all_ok_1440 = true;
  bool scale_ok = true;
  bool center_clear = true;

  for (size_t i = 0; i < list_720.items().size(); ++i) {
    const auto& a = list_720.items()[i];
    if (!instance_finite_and_in_bounds(a, 1280.0f, 720.0f)) {
      all_ok_720 = false;
      std::fprintf(stderr, "  720p OOB/NaN in %s item %zu: [%.2f, %.2f, %.2f, %.2f] kind=%u\n", tag, i, a.rect[0],
                   a.rect[1], a.rect[2], a.rect[3], a.kind);
      break;
    }
    if (i < list_1440.items().size()) {
      const auto& b = list_1440.items()[i];
      if (!instance_finite_and_in_bounds(b, 2560.0f, 1440.0f)) {
        all_ok_1440 = false;
        std::fprintf(stderr, "  1440p OOB/NaN in %s item %zu: [%.2f, %.2f, %.2f, %.2f] kind=%u\n", tag, i, b.rect[0],
                     b.rect[1], b.rect[2], b.rect[3], b.kind);
        break;
      }
      for (int k = 0; k < 4; ++k) {
        if (std::fabs(b.rect[k] - a.rect[k] * 2.0f) > 1e-2f) {
          scale_ok = false;
        }
      }
    }
    // Confirm center 3D showroom window [440..940] x [76..660] is completely unobstructed on rail screens.
    if (expect_open_center && a.kind == carview::ui::kRoundRect) {
      const bool overlaps_center =
          (a.rect[2] > 440.0f) && (a.rect[0] < 940.0f) && (a.rect[3] > 76.0f) && (a.rect[1] < 660.0f);
      if (overlaps_center) {
        center_clear = false;
      }
    }
  }

  std::snprintf(buf, sizeof(buf), "%s: all 1280x720 instances finite and in-bounds", tag);
  check(all_ok_720, buf);
  std::snprintf(buf, sizeof(buf), "%s: all 2560x1440 instances finite and in-bounds", tag);
  check(all_ok_1440, buf);
  std::snprintf(buf, sizeof(buf), "%s: 2560x1440 geometry scales exactly 2.0x from 1280x720", tag);
  check(scale_ok, buf);
  if (expect_open_center) {
    std::snprintf(buf, sizeof(buf), "%s: center 3D showroom viewport remains unobstructed", tag);
    check(center_clear, buf);
  }
}

}  // namespace

int main() {
  using namespace carview;

  // 1. Screen argument parsing & screen names.
  check(MultiGameShell::parse_screen_arg("main") == ShellScreen::kMainMenu, "parse main");
  check(MultiGameShell::parse_screen_arg("EVENTS") == ShellScreen::kEventPicker, "parse EVENTS");
  check(MultiGameShell::parse_screen_arg("garage") == ShellScreen::kGarage, "parse garage");
  check(MultiGameShell::parse_screen_arg("buy") == ShellScreen::kGarage, "parse buy -> kGarage");
  check(MultiGameShell::parse_screen_arg("upgrade") == ShellScreen::kUpgradeTuning, "parse upgrade");
  check(MultiGameShell::parse_screen_arg("tuning") == ShellScreen::kUpgradeTuning, "parse tuning");
  check(MultiGameShell::parse_screen_arg("prerace") == ShellScreen::kPreRace, "parse prerace");
  check(MultiGameShell::parse_screen_arg("postrace") == ShellScreen::kPostRace, "parse postrace");
  check(MultiGameShell::parse_screen_arg("livery") == ShellScreen::kLiveryEditor, "parse livery");
  check(MultiGameShell::parse_screen_arg("paint") == ShellScreen::kLiveryEditor, "parse paint");
  check(MultiGameShell::parse_screen_arg("vinyl") == ShellScreen::kLiveryEditor, "parse vinyl");
  check(MultiGameShell::parse_screen_arg("editor") == ShellScreen::kLiveryEditor, "parse editor");
  check(MultiGameShell::parse_screen_arg("liveryeditor") == ShellScreen::kLiveryEditor, "parse liveryeditor");
  check(MultiGameShell::parse_screen_arg("perks") == ShellScreen::kPerks, "parse perks -> kPerks");
  check(MultiGameShell::parse_screen_arg("SKILLS") == ShellScreen::kPerks, "parse SKILLS -> kPerks");
  check(MultiGameShell::parse_screen_arg("starter") == ShellScreen::kStarterCar, "parse starter -> kStarterCar");
  check(MultiGameShell::parse_screen_arg("startercar") == ShellScreen::kStarterCar, "parse startercar -> kStarterCar");
  check(MultiGameShell::parse_screen_arg("none") == ShellScreen::kHidden, "parse none");
  check(std::string(MultiGameShell::screen_name(ShellScreen::kMainMenu)) == "MAIN MENU", "screen_name main");
  check(std::string(MultiGameShell::screen_name(ShellScreen::kLiveryEditor)) == "LIVERY EDITOR",
        "screen_name livery editor");
  check(std::string(MultiGameShell::screen_name(ShellScreen::kPerks)) == "PERKS", "screen_name perks");
  check(std::string(MultiGameShell::screen_name(ShellScreen::kStarterCar)) == "STARTER CAR", "screen_name starter car");

  // 2. PI -> Class mapping across FM3 (F..R1) and FH2 (D..X).
  check(MultiGameShell::class_letter_for_pi("fm3", 150) == "F", "FM3 PI 150 -> F");
  check(MultiGameShell::class_letter_for_pi("fm3", 250) == "E", "FM3 PI 250 -> E");
  check(MultiGameShell::class_letter_for_pi("fm3", 340) == "D", "FM3 PI 340 -> D");
  check(MultiGameShell::class_letter_for_pi("fm3", 410) == "C", "FM3 PI 410 -> C");
  check(MultiGameShell::class_letter_for_pi("fm3", 495) == "B", "FM3 PI 495 -> B");
  check(MultiGameShell::class_letter_for_pi("fm3", 580) == "A", "FM3 PI 580 -> A");
  check(MultiGameShell::class_letter_for_pi("fm3", 680) == "S", "FM3 PI 680 -> S");
  check(MultiGameShell::class_letter_for_pi("fm3", 790) == "R3", "FM3 PI 790 -> R3");
  check(MultiGameShell::class_letter_for_pi("fm3", 860) == "R2", "FM3 PI 860 -> R2");
  check(MultiGameShell::class_letter_for_pi("fm3", 950) == "R1", "FM3 PI 950 -> R1");

  check(MultiGameShell::class_letter_for_pi("fh2", 450) == "D", "FH2 PI 450 -> D");
  check(MultiGameShell::class_letter_for_pi("fh2", 560) == "C", "FH2 PI 560 -> C");
  check(MultiGameShell::class_letter_for_pi("fh2", 670) == "B", "FH2 PI 670 -> B");
  check(MultiGameShell::class_letter_for_pi("fh2", 780) == "A", "FH2 PI 780 -> A");
  check(MultiGameShell::class_letter_for_pi("fh2", 880) == "S1", "FH2 PI 880 -> S1");
  check(MultiGameShell::class_letter_for_pi("fh2", 950) == "S2", "FH2 PI 950 -> S2");
  check(MultiGameShell::class_letter_for_pi("fh2", 999) == "X", "FH2 PI 999 -> X");

  // 3. FM3 End-to-End Interactive Shell Workflow:
  //    kMainMenu -> kGarage -> Buy Car -> Select Car -> kUpgradeTuning -> Buy Upgrade (+PI delta)
  //    -> Adjust Tuning Sliders -> kEventPicker -> kPreRace -> Start Race -> kPostRace -> Save & Continue.
  MultiGameShell fm3;
  fm3.init("fm3", "FM3", /*start_credits=*/100000, /*start_level=*/2, /*start_xp=*/3200);
  fm3.set_catalog_cars(make_fm3_cars());
  fm3.set_tuning(drive::MotorsportTuning{});
  DrivingAssistsConfig fm3_assists{};
  fm3_assists.abs = true;
  fm3_assists.tcs = true;
  fm3_assists.stm = true;
  fm3_assists.autobrake = false;
  fm3_assists.suggested_line = SuggestedLineMode::kFull;
  fm3.set_assists(fm3_assists);

  check(!fm3.is_open(), "shell starts hidden");
  {
    ui::List hidden_list;
    fm3.render(hidden_list, 1280, 720, "Laguna Seca", "Audi R8");
    check(hidden_list.empty(), "kHidden emits zero UI instances");
  }

  // Open Main Menu -> navigate down twice to index 2 ("BUY CARS") -> Confirm -> kGarage.
  fm3.open(ShellScreen::kMainMenu);
  check(fm3.is_open() && fm3.active_screen() == ShellScreen::kMainMenu, "opened main menu");
  (void)fm3.handle_input(ShellNavInput::kDown);  // 1: Event List
  (void)fm3.handle_input(ShellNavInput::kDown);  // 2: Buy Cars
  (void)fm3.handle_input(ShellNavInput::kConfirm);
  check(fm3.active_screen() == ShellScreen::kGarage, "MainMenu -> Buy Cars opens kGarage");
  check(fm3.garage_buy_mode(), "Buy Cars opens showroom buy tab");

  // Try buying car index 2 (Peugeot 908, 1,500,000 CR) -> must fail cleanly.
  (void)fm3.handle_input(ShellNavInput::kDown);  // idx 1: Acura ARX-01b (45,000 CR)
  (void)fm3.handle_input(ShellNavInput::kDown);  // idx 2: Peugeot 908 (1,500,000 CR)
  const ShellStepResult fail_buy = fm3.handle_input(ShellNavInput::kConfirm);
  check(!fail_buy.swap_car && !fail_buy.save_requested, "insufficient CR blocks purchase");
  check(fm3.credits() == 100000, "credits unchanged on rejected purchase");

  // Move up to Acura ARX-01b (45,000 CR) -> Confirm buys & equips it!
  (void)fm3.handle_input(ShellNavInput::kUp);  // idx 1
  const ShellStepResult buy_res = fm3.handle_input(ShellNavInput::kConfirm);
  check(buy_res.swap_car && buy_res.selected_car_media == "ACU_15_ARX01B_08", "buy car emits swap_car");
  check(buy_res.save_requested, "buy car requests career save");
  check(fm3.credits() == 55000, "buy car deducts 45,000 CR (100000 -> 55000)");
  check(fm3.active_car_media() == "ACU_15_ARX01B_08", "active car updated to Acura ARX-01b");
  check(fm3.active_car_pi() == 845, "Acura ARX-01b base PI = 845");

  // Switch to MY CARS tab and select owned car -> emits swap_car again.
  (void)fm3.handle_input(ShellNavInput::kTabNext);
  check(!fm3.garage_buy_mode(), "TabNext switches to MY CARS tab");
  const ShellStepResult sel_owned = fm3.handle_input(ShellNavInput::kConfirm);
  check(sel_owned.swap_car && sel_owned.selected_car_media == "AUD_R8_08", "select owned Audi R8 emits swap_car");
  (void)fm3.handle_input(ShellNavInput::kDown);
  const ShellStepResult sel_acura = fm3.handle_input(ShellNavInput::kConfirm);
  check(sel_acura.swap_car && sel_acura.selected_car_media == "ACU_15_ARX01B_08", "re-select Acura emits swap_car");

  // Back -> MainMenu -> Paint & Livery opens kLiveryEditor -> Back -> Upgrade & Tuning.
  (void)fm3.handle_input(ShellNavInput::kBack);
  check(fm3.active_screen() == ShellScreen::kMainMenu, "Back from Garage returns to Main Menu");
  (void)fm3.handle_input(ShellNavInput::kDown);  // 3: My Cars
  (void)fm3.handle_input(ShellNavInput::kDown);  // 4: Upgrade & Tuning
  (void)fm3.handle_input(ShellNavInput::kDown);  // 5: Paint & Livery
  (void)fm3.handle_input(ShellNavInput::kConfirm);
  check(fm3.active_screen() == ShellScreen::kLiveryEditor, "Paint & Livery opens kLiveryEditor");
  (void)fm3.handle_input(ShellNavInput::kBack);
  check(fm3.active_screen() == ShellScreen::kMainMenu, "Back from Livery Editor returns to Main Menu");
  (void)fm3.handle_input(ShellNavInput::kUp);  // 4: Upgrade & Tuning
  (void)fm3.handle_input(ShellNavInput::kConfirm);
  check(fm3.active_screen() == ShellScreen::kUpgradeTuning, "entered Upgrade & Tuning");
  check(fm3.upgrade_tab() == 0, "Upgrade & Tuning starts on Upgrades tab");

  // Buy Street Engine (+14 PI, 4,500 CR) and Sport Engine (+12 PI, 9,000 CR) -> PI crosses R2 -> R1 (>= 876)!
  const int pi_before = fm3.active_car_pi();
  const uint64_t cr_before_upg = fm3.credits();
  const ShellStepResult upg1 = fm3.handle_input(ShellNavInput::kConfirm);
  check(upg1.apply_tuning && upg1.save_requested, "Engine Street upgrade triggers apply_tuning & save");
  check(fm3.upgrade_tier(0) == 1, "Engine tier advanced to 1 (Street)");
  check(fm3.active_car_pi() == pi_before + 14, "Engine Street adds +14 PI");
  check(fm3.credits() == cr_before_upg - 4500, "Engine Street deducted 4,500 CR");

  check(fm3.buy_or_install_upgrade(0), "Engine Sport install succeeds");
  check(fm3.buy_or_install_upgrade(0), "Engine Race install succeeds");
  check(fm3.upgrade_tier(0) == 3, "Engine at Race tier 3");
  check(!fm3.buy_or_install_upgrade(0), "cannot upgrade past Race tier 3");
  check(fm3.active_car_pi() == 885, "845 + 40 Engine Race = 885 PI");
  check(fm3.active_car() && fm3.active_car()->class_letter == "R1", "PI 885 promotes R2 -> R1 class");

  // Install Aero upgrade (cat 7) and verify live MotorsportTuning downforce increases!
  const double df_before = fm3.tuning().downforce_front_n;
  check(fm3.buy_or_install_upgrade(7), "Aero Street install succeeds");
  check(fm3.tuning().downforce_front_n > df_before, "Aero upgrade increases MotorsportTuning downforce_front_n");

  // Switch to Tuning tab (kTabNext) and adjust all 7 MotorsportTuning sliders!
  (void)fm3.handle_input(ShellNavInput::kTabNext);
  check(fm3.upgrade_tab() == 1, "TabNext switches to Tuning tab");
  const double psi_f0 = fm3.tuning().tyre_psi_front;
  const ShellStepResult t_psi = fm3.handle_input(ShellNavInput::kRight);
  check(t_psi.apply_tuning && fm3.tuning().tyre_psi_front > psi_f0, "slider 0 adjusts tyre_psi_front");

  (void)fm3.handle_input(ShellNavInput::kDown);  // 1: Tyre PSI Rear
  const double psi_r0 = fm3.tuning().tyre_psi_rear;
  (void)fm3.handle_input(ShellNavInput::kLeft);
  check(fm3.tuning().tyre_psi_rear < psi_r0, "slider 1 adjusts tyre_psi_rear");

  (void)fm3.handle_input(ShellNavInput::kDown);  // 2: Final Drive
  const double fd0 = fm3.tuning().final_drive;
  (void)fm3.handle_input(ShellNavInput::kRight);
  check(fm3.tuning().final_drive > fd0, "slider 2 adjusts final_drive");

  (void)fm3.handle_input(ShellNavInput::kDown);  // 3: Downforce Front
  const double dff0 = fm3.tuning().downforce_front_n;
  (void)fm3.handle_input(ShellNavInput::kRight);
  check(fm3.tuning().downforce_front_n > dff0, "slider 3 adjusts downforce_front_n");

  (void)fm3.handle_input(ShellNavInput::kDown);  // 4: Downforce Rear
  const double dfr0 = fm3.tuning().downforce_rear_n;
  (void)fm3.handle_input(ShellNavInput::kRight);
  check(fm3.tuning().downforce_rear_n > dfr0, "slider 4 adjusts downforce_rear_n");

  (void)fm3.handle_input(ShellNavInput::kDown);  // 5: Brake Balance
  const double bb0 = fm3.tuning().brake_balance_front;
  (void)fm3.handle_input(ShellNavInput::kRight);
  check(fm3.tuning().brake_balance_front > bb0, "slider 5 adjusts brake_balance_front");

  (void)fm3.handle_input(ShellNavInput::kDown);  // 6: Diff Accel Rear
  const double da0 = fm3.tuning().diff_accel_rear;
  (void)fm3.handle_input(ShellNavInput::kRight);
  check(fm3.tuning().diff_accel_rear > da0, "slider 6 adjusts diff_accel_rear");

  // Back -> MainMenu -> Event Picker -> Pre-Race -> Toggle Assists -> Start Race.
  (void)fm3.handle_input(ShellNavInput::kBack);
  check(fm3.active_screen() == ShellScreen::kMainMenu, "Back from Upgrade/Tuning -> Main Menu");
  fm3.open(ShellScreen::kEventPicker);
  (void)fm3.handle_input(ShellNavInput::kDown);  // Sebring
  const ShellStepResult ev_res = fm3.handle_input(ShellNavInput::kConfirm);
  check(ev_res.switch_hub_or_track && ev_res.selected_world_or_hub == "sebring", "EventPicker emits selected track");
  check(fm3.active_screen() == ShellScreen::kPreRace, "EventPicker Confirm opens kPreRace");

  // Toggle assists on Pre-Race and verify live CR bonus climbs!
  const int bonus_initial = fm3.assist_cr_bonus_pct();
  (void)fm3.handle_input(ShellNavInput::kUp);  // row 3: Braking Line
  (void)fm3.handle_input(ShellNavInput::kRight);
  (void)fm3.handle_input(ShellNavInput::kUp);  // row 2: STM
  (void)fm3.handle_input(ShellNavInput::kConfirm);
  (void)fm3.handle_input(ShellNavInput::kUp);  // row 1: TCS
  (void)fm3.handle_input(ShellNavInput::kConfirm);
  (void)fm3.handle_input(ShellNavInput::kUp);  // row 0: ABS
  (void)fm3.handle_input(ShellNavInput::kConfirm);
  check(!fm3.assists().abs && !fm3.assists().tcs && !fm3.assists().stm, "PreRace toggles ABS/TCS/STM off");
  check(fm3.assist_cr_bonus_pct() > bonus_initial + 25, "toggling assists off increases CR bonus live");

  // Move to row 4 (START RACE) and Confirm -> closes shell & emits start_race.
  (void)fm3.handle_input(ShellNavInput::kUp);  // wraps from 0 -> 4 (START RACE)
  const ShellStepResult start_res = fm3.handle_input(ShellNavInput::kConfirm);
  check(start_res.start_race, "PreRace START RACE emits start_race");
  check(!fm3.is_open() && fm3.active_screen() == ShellScreen::kHidden, "START RACE hides shell for live driving");

  // Post-Race -> Save & Continue claims payout once and saves.
  PostRaceSummary summary{};
  summary.event_title = "SEBRING GT CHALLENGE";
  summary.finish_position = 1;
  summary.total_racers = 8;
  summary.best_lap_s = 82.45;
  summary.clean_lap = true;
  summary.base_cr = 12000;
  summary.assist_bonus_cr = 4200;
  summary.clean_bonus_cr = 1500;
  summary.xp_earned = 1850;
  summary.driver_level = 3;
  summary.level_progress_01 = 0.74f;
  summary.car_level = 4;
  summary.affinity_discount_pct = 20;
  summary.standings_rows = {
      "1. PLAYER (ACU_15_ARX01B_08) - 1:22.45",
      "2. M. ROSSI (PEU_908_09) - 1:23.18",
      "3. A. TAKAHASHI (AUD_R15_09) - 1:23.92",
      "4. L. LAURENT (AST_DBR1_09) - 1:24.60",
  };
  fm3.set_post_race(summary);
  fm3.open(ShellScreen::kPostRace);
  const uint64_t cr_before_post = fm3.credits();
  const ShellStepResult post_res = fm3.handle_input(ShellNavInput::kConfirm);
  check(post_res.save_requested, "PostRace SAVE & CONTINUE requests save");
  check(fm3.active_screen() == ShellScreen::kMainMenu, "PostRace transitions to Main Menu");
  check(fm3.credits() == cr_before_post + 17700, "PostRace credits payout applied accurately");
  check(fm3.driver_level() == 3, "PostRace updates driver level");
  check(fm3.selected_event() && fm3.selected_event()->completed, "PostRace marks event completed");

  // Double-confirming PostRace without new set_post_race must not double-pay.
  fm3.open(ShellScreen::kPostRace);
  const uint64_t cr_after_claim = fm3.credits();
  (void)fm3.handle_input(ShellNavInput::kConfirm);
  check(fm3.credits() == cr_after_claim, "PostRace payout is idempotent per summary");

  // 4. Verify all 7 screens render cleanly at 1280x720 AND 2560x1440 for FM3!
  verify_screen_render(fm3, ShellScreen::kMainMenu, "FM3/MainMenu", /*expect_open_center=*/true);
  verify_screen_render(fm3, ShellScreen::kEventPicker, "FM3/EventPicker", /*expect_open_center=*/true);
  verify_screen_render(fm3, ShellScreen::kGarage, "FM3/Garage", /*expect_open_center=*/true);
  fm3.set_upgrade_tab(0);
  verify_screen_render(fm3, ShellScreen::kUpgradeTuning, "FM3/Upgrades", /*expect_open_center=*/true);
  fm3.set_upgrade_tab(1);
  verify_screen_render(fm3, ShellScreen::kUpgradeTuning, "FM3/Tuning", /*expect_open_center=*/true);
  fm3.set_livery_tab(0);
  verify_screen_render(fm3, ShellScreen::kLiveryEditor, "FM3/LiveryPaint", /*expect_open_center=*/true);
  fm3.set_livery_tab(1);
  verify_screen_render(fm3, ShellScreen::kLiveryEditor, "FM3/LiveryVinyls", /*expect_open_center=*/true);
  fm3.set_livery_tab(2);
  verify_screen_render(fm3, ShellScreen::kLiveryEditor, "FM3/LiveryLayers", /*expect_open_center=*/true);
  verify_screen_render(fm3, ShellScreen::kPreRace, "FM3/PreRace", /*expect_open_center=*/false);
  verify_screen_render(fm3, ShellScreen::kPostRace, "FM3/PostRace", /*expect_open_center=*/false);

  // 5. FH2 Verification (Horizon amber theme, 6 hubs, Autoshow -> S1 -> S2 upgrade, all 7 screens).
  MultiGameShell fh2;
  fh2.init("fh2", "FH2", 120000, 4, 9500);
  fh2.set_catalog_cars(make_fh2_cars());
  fh2.set_post_race(summary);
  fh2.open_from_arg("buy");
  check(fh2.active_screen() == ShellScreen::kGarage && fh2.garage_buy_mode(), "FH2 open_from_arg(buy)");
  (void)fh2.handle_input(ShellNavInput::kDown);  // Lamborghini Huracan LP 610-4 (60,000 CR, S1 880)
  const ShellStepResult fh2_buy = fh2.handle_input(ShellNavInput::kConfirm);
  check(fh2_buy.swap_car && fh2_buy.selected_car_media == "LAM_Huracan_14", "FH2 buys & swaps Huracan");
  check(fh2.credits() == 60000, "FH2 Huracan deducts 60,000 CR");
  check(fh2.active_car() && fh2.active_car()->class_letter == "S1", "FH2 Huracan starts in S1");
  check(fh2.buy_or_install_upgrade(2), "FH2 Turbo Street (+18 PI -> 898)");
  check(fh2.buy_or_install_upgrade(2), "FH2 Turbo Sport (+16 PI -> 914 -> S2)");
  check(fh2.active_car_pi() == 914 && fh2.active_car()->class_letter == "S2", "FH2 upgrades Huracan S1 -> S2");

  verify_screen_render(fh2, ShellScreen::kMainMenu, "FH2/MainMenu", /*expect_open_center=*/true);
  verify_screen_render(fh2, ShellScreen::kEventPicker, "FH2/EventPicker", /*expect_open_center=*/true);
  verify_screen_render(fh2, ShellScreen::kGarage, "FH2/Garage", /*expect_open_center=*/true);
  fh2.set_upgrade_tab(0);
  verify_screen_render(fh2, ShellScreen::kUpgradeTuning, "FH2/Upgrades", /*expect_open_center=*/true);
  fh2.set_upgrade_tab(1);
  verify_screen_render(fh2, ShellScreen::kUpgradeTuning, "FH2/Tuning", /*expect_open_center=*/true);
  fh2.set_livery_tab(0);
  verify_screen_render(fh2, ShellScreen::kLiveryEditor, "FH2/LiveryPaint", /*expect_open_center=*/true);
  fh2.set_livery_tab(1);
  verify_screen_render(fh2, ShellScreen::kLiveryEditor, "FH2/LiveryVinyls", /*expect_open_center=*/true);
  fh2.set_livery_tab(2);
  verify_screen_render(fh2, ShellScreen::kLiveryEditor, "FH2/LiveryLayers", /*expect_open_center=*/true);
  verify_screen_render(fh2, ShellScreen::kPreRace, "FH2/PreRace", /*expect_open_center=*/false);
  verify_screen_render(fh2, ShellScreen::kPostRace, "FH2/PostRace", /*expect_open_center=*/false);

  // 6. CPU Rasterization sanity check (proves every glyph & shape rasterizes cleanly).
  {
    ui::List list;
    fm3.open(ShellScreen::kPreRace);
    fm3.render(list, 1280, 720, "SEBRING", "ACURA ARX-01B");
    std::vector<uint8_t> fb(1280u * 720u * 4u, 0u);
    ui::rasterize(list.items(), fb, 1280, 720);
    size_t lit_pixels = 0;
    for (size_t i = 3; i < fb.size(); i += 4) {
      if (fb[i] > 0) ++lit_pixels;
    }
    check(lit_pixels > 100000, "CPU rasterize produces crisp non-empty shell framebuffer");
  }

  // 7. Mouse hover & click hit-testing at BOTH 1280x720 (scale 1.0) and 2560x1440 (scale 2.0) HiDPI.
  for (int res_idx = 0; res_idx < 2; ++res_idx) {
    const uint32_t fb_w = (res_idx == 0) ? 1280u : 2560u;
    const uint32_t fb_h = (res_idx == 0) ? 720u : 1440u;
    const float sc = (res_idx == 0) ? 1.0f : 2.0f;

    MultiGameShell ms;
    ms.init("fm3", "FM3", /*start_credits=*/150000, /*start_level=*/2, /*start_xp=*/3200);
    ms.set_catalog_cars(make_fm3_cars());
    ms.set_tuning(drive::MotorsportTuning{});
    DrivingAssistsConfig a{};
    a.abs = true;
    a.tcs = true;
    a.stm = true;
    a.autobrake = false;
    a.suggested_line = SuggestedLineMode::kFull;
    ms.set_assists(a);

    // Main Menu: hover row 2 (BUY CARS: list_y0=134, row_step=58 -> row 2 y=[250..302]), click opens kGarage.
    ms.open(ShellScreen::kMainMenu);
    (void)ms.handle_pointer(200.0f * sc, 275.0f * sc, fb_w, fb_h, /*clicked=*/false);
    check(ms.main_cursor() == 2,
          res_idx == 0 ? "720p MainMenu hover row 2" : "1440p MainMenu hover row 2");
    (void)ms.handle_pointer(200.0f * sc, 275.0f * sc, fb_w, fb_h, /*clicked=*/true);
    check(ms.active_screen() == ShellScreen::kGarage && ms.garage_buy_mode(),
          res_idx == 0 ? "720p MainMenu click Buy Cars -> kGarage" : "1440p MainMenu click Buy Cars -> kGarage");

    // Garage: click MY CARS tab (rx0=20, rw=388, tab_w=176, tab 1 x=[218..394], y=[82..112]).
    (void)ms.handle_pointer(300.0f * sc, 96.0f * sc, fb_w, fb_h, /*clicked=*/true);
    check(!ms.garage_buy_mode(),
          res_idx == 0 ? "720p Garage click MY CARS tab" : "1440p Garage click MY CARS tab");
    // Switch back to BUY CARS tab (tab 0 x=[34..210], y=[82..112]).
    (void)ms.handle_pointer(120.0f * sc, 96.0f * sc, fb_w, fb_h, /*clicked=*/true);
    check(ms.garage_buy_mode(),
          res_idx == 0 ? "720p Garage click BUY CARS tab" : "1440p Garage click BUY CARS tab");

    // Hover car row 1 (Acura ARX-01b: list_y0=132, row_step=64 -> row 1 y=[196..254]), then click Buy CTA button.
    (void)ms.handle_pointer(200.0f * sc, 225.0f * sc, fb_w, fb_h, /*clicked=*/false);
    check(ms.garage_cursor() == 1,
          res_idx == 0 ? "720p Garage hover car row 1" : "1440p Garage hover car row 1");
    // Right Spec Card CTA button: cw=292, cx0=968, cy0=68, ch=414 -> x=[986..1242], y=[420..464].
    const ShellStepResult g_buy = ms.handle_pointer(1114.0f * sc, 442.0f * sc, fb_w, fb_h, /*clicked=*/true);
    check(g_buy.swap_car && g_buy.selected_car_media == "ACU_15_ARX01B_08" && g_buy.save_requested,
          res_idx == 0 ? "720p Garage click Buy CTA buys & swaps Acura" : "1440p Garage click Buy CTA buys & swaps Acura");

    // Upgrade & Tuning: open screen, hover upgrade row 0 (Engine: list_y0=130, row_h=58 -> y=[130..188]), click installs.
    ms.open(ShellScreen::kUpgradeTuning);
    (void)ms.handle_pointer(200.0f * sc, 158.0f * sc, fb_w, fb_h, /*clicked=*/false);
    check(ms.upgrade_cursor() == 0,
          res_idx == 0 ? "720p Upgrade hover row 0" : "1440p Upgrade hover row 0");
    const ShellStepResult u_click = ms.handle_pointer(200.0f * sc, 158.0f * sc, fb_w, fb_h, /*clicked=*/true);
    check(u_click.apply_tuning && u_click.save_requested && ms.upgrade_tier(0) == 1,
          res_idx == 0 ? "720p Upgrade click row 0 installs Street Engine"
                       : "1440p Upgrade click row 0 installs Street Engine");

    // Click TUNING tab (rx0=20, rw=404, tab_w=184, tab 1 x=[226..410], y=[82..112]).
    (void)ms.handle_pointer(310.0f * sc, 96.0f * sc, fb_w, fb_h, /*clicked=*/true);
    check(ms.upgrade_tab() == 1,
          res_idx == 0 ? "720p UpgradeTuning click TUNING tab" : "1440p UpgradeTuning click TUNING tab");

    // Hover & click slider row 2 (Final Drive: list_y0=130, row_step=73 -> row 2 y=[276..341]).
    const double fd_before = ms.tuning().final_drive;
    (void)ms.handle_pointer(360.0f * sc, 310.0f * sc, fb_w, fb_h, /*clicked=*/false);
    check(ms.tuning_cursor() == 2,
          res_idx == 0 ? "720p Tuning hover slider row 2" : "1440p Tuning hover slider row 2");
    const ShellStepResult t_click = ms.handle_pointer(380.0f * sc, 310.0f * sc, fb_w, fb_h, /*clicked=*/true);
    check(t_click.apply_tuning && ms.tuning().final_drive > fd_before,
          res_idx == 0 ? "720p Tuning click slider right increases final_drive"
                       : "1440p Tuning click slider right increases final_drive");
    // Click right-hand SAVE & APPLY CTA (cw=300, cx0=960, cy0=68, ch=472 -> x=[978..1242], y=[482..522]).
    const ShellStepResult t_save = ms.handle_pointer(1110.0f * sc, 502.0f * sc, fb_w, fb_h, /*clicked=*/true);
    check(t_save.apply_tuning && t_save.save_requested,
          res_idx == 0 ? "720p Tuning click SAVE & APPLY CTA" : "1440p Tuning click SAVE & APPLY CTA");

    // Event Picker: hover card 1 (Sebring: list_y0=124, row_step=74 -> row 1 y=[198..264]), click opens Pre-Race.
    ms.open(ShellScreen::kEventPicker);
    (void)ms.handle_pointer(200.0f * sc, 230.0f * sc, fb_w, fb_h, /*clicked=*/false);
    check(ms.event_cursor() == 1,
          res_idx == 0 ? "720p EventPicker hover row 1" : "1440p EventPicker hover row 1");
    const ShellStepResult e_click = ms.handle_pointer(200.0f * sc, 230.0f * sc, fb_w, fb_h, /*clicked=*/true);
    check(e_click.switch_hub_or_track && e_click.selected_world_or_hub == "sebring" &&
              ms.active_screen() == ShellScreen::kPreRace && ms.selected_event() != nullptr &&
              ms.selected_event()->laps == 4,
          res_idx == 0 ? "720p EventPicker click selects event & opens PreRace"
                       : "1440p EventPicker click selects event & opens PreRace");

    // Pre-Race: click ABS assist row 0 (rx0=654, col_w=368, a_y0=200 -> y=[200..248]) to toggle ABS off.
    const int bonus_pre = ms.assist_cr_bonus_pct();
    (void)ms.handle_pointer(800.0f * sc, 224.0f * sc, fb_w, fb_h, /*clicked=*/true);
    check(!ms.assists().abs && ms.assist_cr_bonus_pct() == bonus_pre + 10,
          res_idx == 0 ? "720p PreRace click ABS row toggles off (+10% CR)"
                       : "1440p PreRace click ABS row toggles off (+10% CR)");

    // Click START RACE CTA (rx0=654, col_w=368, btn_y0=562..630).
    const ShellStepResult sr_click = ms.handle_pointer(800.0f * sc, 596.0f * sc, fb_w, fb_h, /*clicked=*/true);
    check(sr_click.start_race && !ms.is_open(),
          res_idx == 0 ? "720p PreRace click START RACE launches race"
                       : "1440p PreRace click START RACE launches race");

    // Post-Race: click SAVE & CONTINUE CTA (mx0=220, rx0=668.4, right_w=369.6, btn_y0=572..636).
    ms.set_post_race(summary);
    ms.open(ShellScreen::kPostRace);
    const uint64_t cr_before_click = ms.credits();
    const ShellStepResult pr_click = ms.handle_pointer(850.0f * sc, 604.0f * sc, fb_w, fb_h, /*clicked=*/true);
    check(pr_click.save_requested && ms.active_screen() == ShellScreen::kMainMenu &&
              ms.credits() == cr_before_click + 17700,
          res_idx == 0 ? "720p PostRace click SAVE & CONTINUE claims rewards"
                       : "1440p PostRace click SAVE & CONTINUE claims rewards");
  }

  // 8. RaceFlowController: 3-2-1-GO countdown lock/release, lap finish transition, and PostRaceSummary payout.
  {
    RaceFlowController rfc;
    check(rfc.state() == RaceFlowState::kIdle && !rfc.controls_locked() && rfc.countdown_label().empty(),
          "RaceFlowController starts kIdle");
    check(!rfc.should_open_post_race(), "RaceFlowController kIdle does not trigger post-race");

    rfc.start_race("SEBRING GT CHALLENGE", /*total_laps=*/3, /*base_cr=*/20000, /*base_xp=*/1800, /*countdown=*/true);
    check(rfc.state() == RaceFlowState::kCountdown && rfc.controls_locked(),
          "start_race(countdown=true) enters kCountdown with controls locked");
    check(rfc.countdown_label() == "3" && rfc.countdown_progress_01() <= 0.01f, "countdown t=0 -> '3'");

    rfc.step(1.0, 1, false, 7, 8, 0.0, true);
    check(rfc.controls_locked() && rfc.countdown_label() == "2", "countdown t=1.0 -> '2' (locked)");
    check(rfc.countdown_progress_01() > 0.30f && rfc.countdown_progress_01() < 0.38f, "countdown t=1.0 progress ~0.33");

    rfc.step(1.0, 1, false, 7, 8, 0.0, true);
    check(rfc.controls_locked() && rfc.countdown_label() == "1", "countdown t=2.0 -> '1' (locked)");
    check(rfc.countdown_progress_01() > 0.63f && rfc.countdown_progress_01() < 0.71f, "countdown t=2.0 progress ~0.67");

    rfc.step(1.0, 1, false, 5, 8, 0.0, true);
    check(rfc.state() == RaceFlowState::kRacing && !rfc.controls_locked(),
          "countdown t=3.0 releases controls & enters kRacing");
    check(rfc.countdown_label() == "GO!" && rfc.countdown_progress_01() == 1.0f, "countdown t=3.0 shows 'GO!' banner");

    rfc.step(0.4, 1, false, 3, 8, 0.0, true);
    check(rfc.countdown_label() == "GO!", "GO! banner stays visible at +0.4s");

    rfc.step(0.5, 2, false, 2, 8, 84.10, true);
    check(rfc.countdown_label().empty(), "GO! banner clears after 0.8s");
    check(!rfc.should_open_post_race(), "mid-race does not trigger post-race");

    // Complete final lap (lap 4 > total_laps 3) in P1 with clean lap -> kFinished + one-shot post-race trigger.
    rfc.step(0.1, 4, false, 1, 8, 81.25, true);
    check(rfc.state() == RaceFlowState::kFinished, "lap > total_laps transitions to kFinished");
    check(rfc.should_open_post_race(), "should_open_post_race fires once on finish");
    check(!rfc.should_open_post_race(), "should_open_post_race is strictly one-shot");

    DrivingAssistsConfig hard_assists{};
    hard_assists.abs = false;
    hard_assists.tcs = false;
    hard_assists.stm = false;
    hard_assists.autobrake = false;
    hard_assists.suggested_line = SuggestedLineMode::kOff;  // +55% CR bonus

    const std::vector<std::string> standings = {
        "1. PLAYER (ACU_15_ARX01B_08) - 1:21.25",
        "2. M. ROSSI (PEU_908_09) - 1:22.10",
    };
    const PostRaceSummary p1_sum =
        rfc.build_post_race_summary(hard_assists, /*driver_level=*/2, /*driver_xp=*/3200, /*car_level=*/2, standings);
    check(p1_sum.event_title == "SEBRING GT CHALLENGE", "P1 summary preserves event title");
    check(p1_sum.finish_position == 1 && p1_sum.total_racers == 8, "P1 summary preserves position/racers");
    check(p1_sum.base_cr == 20000, "P1 receives 100% base CR (20,000)");
    check(p1_sum.assist_bonus_cr == 11000, "P1 assist bonus CR = 55% of 20,000 (11,000)");
    check(p1_sum.clean_bonus_cr == 2400, "P1 clean-lap bonus CR = 12% of 20,000 (2,400)");
    check(p1_sum.xp_earned == 2070, "P1 clean XP = 1800 * 1.15 = 2070");
    check(p1_sum.driver_level == 3, "3200 + 2070 = 5270 XP advances driver level 2 -> 3");
    check(p1_sum.level_progress_01 > 0.20f && p1_sum.level_progress_01 < 0.30f, "driver level progress bar accurate");
    check(p1_sum.car_level == 3 && p1_sum.affinity_discount_pct == 15, "podium advances car level 2 -> 3 (15% disc)");
    check(p1_sum.standings_rows.size() == 2, "summary preserves standings rows");

    // Second place with dirty lap via explicit race_finished=true (countdown=false).
    RaceFlowController rfc2;
    rfc2.start_race("LAGUNA SECA", 3, 20000, 1800, /*countdown=*/false);
    check(rfc2.state() == RaceFlowState::kRacing && !rfc2.controls_locked(),
          "start_race(countdown=false) starts immediately in kRacing");
    rfc2.step(1.0, 3, /*race_finished=*/true, /*position=*/2, 8, 83.5, /*clean_lap=*/false);
    check(rfc2.state() == RaceFlowState::kFinished && rfc2.should_open_post_race(),
          "explicit race_finished=true transitions to kFinished");
    const PostRaceSummary p2_sum = rfc2.build_post_race_summary(fm3_assists, 1, 0, 1, standings);
    check(p2_sum.base_cr == 15000, "P2 receives 75% base CR (15,000)");
    check(p2_sum.clean_bonus_cr == 0, "dirty lap earns 0 clean-lap bonus CR");
    check(p2_sum.xp_earned == 1530, "P2 dirty XP = 1800 * 0.85 = 1530");
  }

  // 9. Countdown overlay rendering at 1280x720 & 2560x1440 HiDPI (exact 2.0x scale parity & in-bounds).
  {
    const std::array<const char*, 4> labels = {"3", "2", "1", "GO!"};
    const std::array<float, 4> progs = {0.10f, 0.45f, 0.80f, 1.00f};
    for (size_t k = 0; k < labels.size(); ++k) {
      ui::List c720, c1440;
      fm3.render_countdown_overlay(c720, 1280, 720, labels[k], progs[k], ui::rgba(220, 44, 40, 255));
      fm3.render_countdown_overlay(c1440, 2560, 1440, labels[k], progs[k], ui::rgba(220, 44, 40, 255));
      check(c720.items().size() >= 15, "countdown overlay emits start lights + label");
      check(c720.items().size() == c1440.items().size(), "countdown overlay 1440p exact item parity");
      bool ok = true;
      for (size_t i = 0; i < c720.items().size(); ++i) {
        if (!instance_finite_and_in_bounds(c720.items()[i], 1280.0f, 720.0f) ||
            !instance_finite_and_in_bounds(c1440.items()[i], 2560.0f, 1440.0f)) {
          ok = false;
          break;
        }
        for (int r = 0; r < 4; ++r) {
          if (std::fabs(c1440.items()[i].rect[r] - c720.items()[i].rect[r] * 2.0f) > 1e-2f) {
            ok = false;
          }
        }
      }
      check(ok, "countdown overlay 720p/1440p finite, in-bounds, and exact 2.0x HiDPI scale");
    }
    ui::List empty_cd;
    fm3.render_countdown_overlay(empty_cd, 1280, 720, "", 0.0f, 0u);
    check(empty_cd.empty(), "empty countdown label emits zero instances");
  }

  // 10. Interactive Paint & Vinyl Livery Editor (UI-17, FM3-30):
  //     open via --menu livery & Main Menu, paint finish/swatches/presets, vinyl stamping/transforms/
  //     Mirror L<->R/delete, layer stack reorder, serialize/parse round-trip, disc Livery.zip badge,
  //     and mouse hit-testing + HiDPI 720p/1440p rendering parity.
  {
    MultiGameShell liv;
    liv.init("fm3", "FM3", 100000, 3, 4500);
    liv.set_catalog_cars(make_fm3_cars());

    // Starts with clean Motorsport base paint + 2 starter stripes.
    check(liv.livery_layer_count() == 2, "livery editor starts with 2 starter stripes");
    check(liv.livery_document().base_finish == cars::livery::VinylFinish::kMetallic,
          "default livery starts with Metallic finish");

    // Open via --menu arg variants.
    liv.open_from_arg("livery");
    check(liv.active_screen() == ShellScreen::kLiveryEditor && liv.livery_tab() == 0,
          "open_from_arg(livery) opens kLiveryEditor on PAINT tab");
    liv.open_from_arg("vinyl");
    check(liv.active_screen() == ShellScreen::kLiveryEditor && liv.livery_tab() == 1,
          "open_from_arg(vinyl) opens kLiveryEditor on VINYLS tab");
    liv.open_from_arg("paint");
    check(liv.active_screen() == ShellScreen::kLiveryEditor && liv.livery_tab() == 0,
          "open_from_arg(paint) opens kLiveryEditor on PAINT tab");

    // Tab 0 (PAINT): finish change + swatch change + Clean Stock preset emit apply_custom_livery.
    const ShellStepResult fin_res = liv.handle_input(ShellNavInput::kRight);  // Metallic -> Matte
    check(fin_res.apply_custom_livery, "changing paint finish emits apply_custom_livery");
    check(liv.livery_document().base_finish == cars::livery::VinylFinish::kMatte,
          "finish right advances to MATTE");

    (void)liv.handle_input(ShellNavInput::kDown);  // row 1: Swatch
    const auto rgb0 = liv.livery_document().base_paint_rgb;
    const ShellStepResult sw_res = liv.handle_input(ShellNavInput::kRight);  // Rosso Corsa -> Racing Blue
    check(sw_res.apply_custom_livery, "changing paint swatch emits apply_custom_livery");
    check(std::fabs(liv.livery_document().base_paint_rgb[2] - rgb0[2]) > 0.3f,
          "swatch selection updates base_paint_rgb to Racing Blue");

    (void)liv.handle_input(ShellNavInput::kDown);  // row 2: Quick Preset
    (void)liv.handle_input(ShellNavInput::kLeft);  // wrap 0 -> 3 (CLEAN STOCK)
    const ShellStepResult clean_res = liv.handle_input(ShellNavInput::kConfirm);
    check(clean_res.apply_custom_livery && liv.livery_layer_count() == 0,
          "Clean Stock preset clears layers and emits apply_custom_livery");

    // Tab 1 (VINYLS): select CHEVRON, stamp layer, transform X/Y/Scale/Rot, change ink, Mirror L<->R, Delete.
    (void)liv.handle_input(ShellNavInput::kTabNext);
    check(liv.livery_tab() == 1, "TabNext switches PAINT -> VINYLS");
    (void)liv.handle_input(ShellNavInput::kRight);  // row 0: Racing Stripe -> Chevron
    const ShellStepResult stamp_res = liv.handle_input(ShellNavInput::kConfirm);
    check(stamp_res.apply_custom_livery && liv.livery_layer_count() == 1,
          "stamping CHEVRON adds 1 layer and emits apply_custom_livery");
    check(liv.livery_document().layers[0].shape == cars::livery::VinylShapeKind::kChevron &&
              liv.livery_document().layers[0].side == cars::livery::VinylSide::kLeft,
          "stamped vinyl is CHEVRON on kLeft");

    // Transform POS X (+0.15 -> x = 0.65), POS Y (-0.10 -> y = 0.40), SCALE (+0.05), ROTATION (+30 deg).
    (void)liv.handle_input(ShellNavInput::kDown);  // row 1: POS X
    ShellStepResult x_res{};
    for (int k = 0; k < 3; ++k) x_res = liv.handle_input(ShellNavInput::kRight);
    check(x_res.apply_custom_livery && std::fabs(liv.livery_document().layers[0].x - 0.65f) < 1e-3f,
          "POS X transform updates layer.x to 0.65 and rebakes");

    (void)liv.handle_input(ShellNavInput::kDown);  // row 2: POS Y
    ShellStepResult y_res{};
    for (int k = 0; k < 2; ++k) y_res = liv.handle_input(ShellNavInput::kLeft);
    check(y_res.apply_custom_livery && std::fabs(liv.livery_document().layers[0].y - 0.40f) < 1e-3f,
          "POS Y transform updates layer.y to 0.40 and rebakes");

    (void)liv.handle_input(ShellNavInput::kDown);  // row 3: SCALE
    const float sc_before = liv.livery_document().layers[0].scale_x;
    const ShellStepResult sc_res = liv.handle_input(ShellNavInput::kRight);
    check(sc_res.apply_custom_livery && liv.livery_document().layers[0].scale_x > sc_before + 0.04f,
          "SCALE transform increases scale_x and rebakes");

    (void)liv.handle_input(ShellNavInput::kDown);  // row 4: ROTATION
    ShellStepResult rot_res{};
    for (int k = 0; k < 6; ++k) rot_res = liv.handle_input(ShellNavInput::kRight);  // +30 deg
    check(rot_res.apply_custom_livery && std::fabs(liv.livery_document().layers[0].rotation_deg - 30.0f) < 1e-3f,
          "ROTATION transform sets rotation_deg to 30 and rebakes");

    (void)liv.handle_input(ShellNavInput::kDown);  // row 5: VINYL INK
    const ShellStepResult ink_res = liv.handle_input(ShellNavInput::kRight);  // White -> Carbon Black
    check(ink_res.apply_custom_livery && liv.livery_document().layers[0].rgba[0] < 0.2f,
          "VINYL INK change updates active layer rgba and rebakes");

    // MIRROR L <-> R (row 7): doubles 1 -> 2 layers with mirrored X (0.35), flipped rotation (330), side kRight!
    (void)liv.handle_input(ShellNavInput::kDown);  // row 6: STAMP NEW LAYER
    (void)liv.handle_input(ShellNavInput::kDown);  // row 7: MIRROR L <-> R
    const ShellStepResult mir_res = liv.handle_input(ShellNavInput::kConfirm);
    check(mir_res.apply_custom_livery && liv.livery_layer_count() == 2,
          "Mirror L<->R doubles layer count (1 -> 2) and rebakes");
    const auto& mirrored = liv.livery_document().layers[1];
    check(mirrored.side == cars::livery::VinylSide::kRight, "mirrored layer placed on kRight");
    check(std::fabs(mirrored.x - 0.35f) < 1e-3f && std::fabs(mirrored.y - 0.40f) < 1e-3f,
          "mirrored layer has exact mirrored X (1 - 0.65 = 0.35) and same Y");
    check(std::fabs(mirrored.rotation_deg - 330.0f) < 1e-3f && mirrored.mirror_x,
          "mirrored layer flips rotation (30 -> 330 deg) and toggles mirror_x");

    // Export / Import round-trip via LiveryCompositor::serialize_livery / parse_livery.
    const std::string exported = liv.export_livery_text();
    check(exported.find("shift-livery-comp 1") == 0, "export_livery_text emits valid compositor header");

    MultiGameShell restored;
    restored.init("fm3", "FM3", 50000, 1, 0);
    check(!restored.import_livery_text("bad-livery-data"), "import_livery_text rejects malformed text");
    check(restored.import_livery_text(exported), "import_livery_text parses exported livery");
    check(restored.livery_layer_count() == 2, "round-trip preserves layer count");
    check(restored.livery_document().base_finish == cars::livery::VinylFinish::kMatte,
          "round-trip preserves base_finish");
    check(std::fabs(restored.livery_document().layers[1].x - 0.35f) < 1e-4f &&
              std::fabs(restored.livery_document().layers[1].rotation_deg - 330.0f) < 1e-4f &&
              restored.livery_document().layers[1].side == cars::livery::VinylSide::kRight,
          "round-trip preserves mirrored layer transform & side");

    // Tab 2 (LAYERS): reorder & switch back, then delete layer.
    (void)liv.handle_input(ShellNavInput::kTabNext);
    check(liv.livery_tab() == 2, "TabNext switches VINYLS -> LAYERS");
    const ShellStepResult reord = liv.handle_input(ShellNavInput::kLeft);  // swap layer 1 -> slot 0
    check(reord.apply_custom_livery && liv.livery_layer_cursor() == 0 &&
              liv.livery_document().layers[0].side == cars::livery::VinylSide::kRight,
          "LAYERS tab Left reorders active layer up and rebakes");
    (void)liv.handle_input(ShellNavInput::kTabPrev);
    check(liv.livery_tab() == 1, "TabPrev switches LAYERS -> VINYLS");

    // Row 8: DELETE LAYER removes active layer (2 -> 1).
    (void)liv.handle_input(ShellNavInput::kDown);  // row 8: DELETE LAYER
    const ShellStepResult del_res = liv.handle_input(ShellNavInput::kConfirm);
    check(del_res.apply_custom_livery && liv.livery_layer_count() == 1,
          "DELETE LAYER removes active layer (2 -> 1) and rebakes");

    // Disc Livery.zip shape catalog badge & HiDPI render check across all 3 tabs.
    std::vector<std::string> disc_shapes;
    for (int i = 0; i < 48; ++i) {
      disc_shapes.push_back("Shape_" + std::to_string(i + 1));
    }
    liv.set_disc_vinyl_shapes(disc_shapes);
    check(liv.disc_vinyl_shapes().size() == 48, "set_disc_vinyl_shapes stores 48 disc shapes");
    for (int tab = 0; tab < 3; ++tab) {
      liv.set_livery_tab(tab);
      verify_screen_render(liv, ShellScreen::kLiveryEditor,
                           tab == 0 ? "LiveryEditor/DiscPaint"
                                    : (tab == 1 ? "LiveryEditor/DiscVinyls" : "LiveryEditor/DiscLayers"),
                           /*expect_open_center=*/true);
    }

    // Mouse hover & click hit-testing at BOTH 1280x720 (scale 1.0) and 2560x1440 (scale 2.0) HiDPI.
    for (int res_idx = 0; res_idx < 2; ++res_idx) {
      const uint32_t fb_w = (res_idx == 0) ? 1280u : 2560u;
      const uint32_t fb_h = (res_idx == 0) ? 720u : 1440u;
      const float sc = (res_idx == 0) ? 1.0f : 2.0f;

      MultiGameShell ml;
      ml.init("fm3", "FM3", 100000, 2, 1200);
      ml.set_catalog_cars(make_fm3_cars());
      ml.open(ShellScreen::kMainMenu);

      // Click Main Menu row 5 ("PAINT & LIVERY": y=[424..476]) -> opens kLiveryEditor.
      (void)ml.handle_pointer(200.0f * sc, 450.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(ml.active_screen() == ShellScreen::kLiveryEditor,
            res_idx == 0 ? "720p MainMenu click PAINT & LIVERY -> kLiveryEditor"
                         : "1440p MainMenu click PAINT & LIVERY -> kLiveryEditor");

      // Click MATTE finish button (i=2 -> x=[259..366], y=[144..174]).
      const ShellStepResult mf = ml.handle_pointer(312.0f * sc, 159.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(mf.apply_custom_livery && ml.livery_document().base_finish == cars::livery::VinylFinish::kMatte,
            res_idx == 0 ? "720p Livery click MATTE finish" : "1440p Livery click MATTE finish");

      // Click Gulf Powder Blue swatch (i=7 -> row 1 col 2: x=[170..230], y=[328..400]).
      const ShellStepResult ms = ml.handle_pointer(200.0f * sc, 364.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(ms.apply_custom_livery && ml.livery_paint_swatch() == 7,
            res_idx == 0 ? "720p Livery click Gulf Powder Blue swatch"
                         : "1440p Livery click Gulf Powder Blue swatch");

      // Click CLEAN STOCK preset (i=3 -> x=[204..366], y=[492..538]).
      const ShellStepResult mp = ml.handle_pointer(285.0f * sc, 515.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(mp.apply_custom_livery && ml.livery_layer_count() == 0,
            res_idx == 0 ? "720p Livery click Clean Stock preset" : "1440p Livery click Clean Stock preset");

      // Click VINYLS tab (tab 1 -> x=[147..253], y=[80..108]).
      (void)ml.handle_pointer(200.0f * sc, 94.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(ml.livery_tab() == 1, res_idx == 0 ? "720p Livery click VINYLS tab" : "1440p Livery click VINYLS tab");

      // Click STAR shape (i=3 -> x=[288..366], y=[142..182]) then STAMP NEW LAYER (x=[34..366], y=[518..556]).
      (void)ml.handle_pointer(325.0f * sc, 162.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(ml.livery_shape_index() == 3,
            res_idx == 0 ? "720p Livery click STAR shape" : "1440p Livery click STAR shape");
      const ShellStepResult mst = ml.handle_pointer(200.0f * sc, 537.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(mst.apply_custom_livery && ml.livery_layer_count() == 1 &&
                ml.livery_document().layers[0].shape == cars::livery::VinylShapeKind::kStar,
            res_idx == 0 ? "720p Livery click STAMP NEW LAYER" : "1440p Livery click STAMP NEW LAYER");

      // Click POS X slider at t=0.75 (x=278, y=265) and ROTATION slider at t=0.25 (x=122, y=415).
      const ShellStepResult mx = ml.handle_pointer(278.0f * sc, 265.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(mx.apply_custom_livery && std::fabs(ml.livery_document().layers[0].x - 0.75f) < 1e-3f,
            res_idx == 0 ? "720p Livery click POS X slider" : "1440p Livery click POS X slider");
      const ShellStepResult mr = ml.handle_pointer(122.0f * sc, 415.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(mr.apply_custom_livery && std::fabs(ml.livery_document().layers[0].rotation_deg - 90.0f) < 5.1f,
            res_idx == 0 ? "720p Livery click ROTATION slider" : "1440p Livery click ROTATION slider");

      // Click MIRROR L <-> R button (x=[34..196], y=[562..598]).
      const ShellStepResult mm = ml.handle_pointer(115.0f * sc, 580.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(mm.apply_custom_livery && ml.livery_layer_count() == 2 &&
                ml.livery_document().layers[1].side == cars::livery::VinylSide::kRight &&
                std::fabs(ml.livery_document().layers[1].x - 0.25f) < 1e-3f,
            res_idx == 0 ? "720p Livery click MIRROR L<->R" : "1440p Livery click MIRROR L<->R");

      // Click SAVE DESIGN button (x=[34..196], y=[604..640]).
      const ShellStepResult msv = ml.handle_pointer(115.0f * sc, 622.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(msv.save_livery_file && msv.save_requested,
            res_idx == 0 ? "720p Livery click SAVE DESIGN" : "1440p Livery click SAVE DESIGN");

      // Click right-hand APPLY & REBAKE LIVERY CTA (x=[978..1242], y=[438..478]).
      const ShellStepResult mrb = ml.handle_pointer(1110.0f * sc, 458.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(mrb.apply_custom_livery,
            res_idx == 0 ? "720p Livery click right APPLY & REBAKE CTA"
                         : "1440p Livery click right APPLY & REBAKE CTA");

      // Click LAYERS tab (tab 2 -> x=[259..366], y=[80..108]).
      (void)ml.handle_pointer(312.0f * sc, 94.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(ml.livery_tab() == 2, res_idx == 0 ? "720p Livery click LAYERS tab" : "1440p Livery click LAYERS tab");
    }
  }

  // 11. FM4 Dark Slate / Crimson + Cool Steel-Silver Theme, ShellContext (World Tour / Affinity /
  //     Rivals / FM3 Loyalty), 100% Free Affinity Upgrades, AUTOVISTA Quick-Launch & HiDPI Parity.
  {
    MultiGameShell fm4;
    fm4.init("fm4", "FM4", /*start_credits=*/180000, /*start_level=*/12, /*start_xp=*/98500);
    check(fm4.profile().is_motorsport_v4, "FM4 shell identifies motorsport v4 profile");
    check(fm4.theme_accent_color() == ui::rgba(198, 28, 42, 255), "FM4 crimson accent color matches spec");
    check(fm4.theme_secondary_color() == ui::rgba(166, 184, 206, 255), "FM4 steel-silver secondary color matches spec");

    std::vector<ShellCarEntry> fm4_cars;
    {
      ShellCarEntry c{};
      c.ordinal = 263;
      c.media_name = "POR_997GT3_07";
      c.display_name = "2007 Porsche 911 GT3";
      c.make_name = "Porsche";
      c.year = 2007;
      c.base_pi = 585;
      c.current_pi = 585;
      c.class_letter = "A";
      c.price_cr = 80000;
      c.owned = true;
      c.stats_0_10 = {7.4f, 7.6f, 7.5f, 7.2f, 7.8f};
      fm4_cars.push_back(c);
    }
    {
      ShellCarEntry c{};
      c.ordinal = 400;
      c.media_name = "VIP_Viper_13";
      c.display_name = "2013 SRT Viper GTS";
      c.make_name = "SRT";
      c.year = 2013;
      c.base_pi = 638;
      c.current_pi = 638;
      c.class_letter = "S";
      c.price_cr = 95000;
      c.owned = false;
      c.stats_0_10 = {8.1f, 7.4f, 8.2f, 7.9f, 7.6f};
      fm4_cars.push_back(c);
    }
    fm4.set_catalog_cars(fm4_cars);

    ShellContext ctx{};
    ctx.fm4_world_tour_season = 3;
    ctx.fm4_world_tour_max_seasons = 10;
    ctx.fm4_affinity_level = 4;
    ctx.fm4_affinity_discount_pct = 100;
    ctx.fm4_affinity_make = "Porsche";
    ctx.fm4_loyalty_imported = true;
    ctx.fm4_rivals_summary = "RIVALS BEATEN: 4 (5 EVENTS)";
    fm4.set_context(ctx);

    const std::string status_line = fm4.format_fm4_status_line();
    check(status_line.find("WORLD TOUR SEASON 3/10") != std::string::npos, "FM4 status line includes World Tour Season");
    check(status_line.find("AFFINITY LV 4 (100% FREE PARTS)") != std::string::npos,
          "FM4 status line includes Affinity Lv 4 100% Free Parts");
    check(status_line.find("FM3 LOYALTY") != std::string::npos, "FM4 status line includes FM3 Loyalty");

    // Verify 100% Affinity upgrade discount makes Porsche upgrades free (0 CR deducted)!
    const uint64_t cr_before_free = fm4.credits();
    check(fm4.buy_or_install_upgrade(0), "FM4 Affinity Lv 4 free Engine Street upgrade installs");
    check(fm4.credits() == cr_before_free, "FM4 100% Affinity discount deducts 0 CR for matching make");

    // Verify FM4 Main Menu row 6 ("AUTOVISTA") emits launch_autovista and closes shell via keyboard.
    fm4.open(ShellScreen::kMainMenu);
    for (int k = 0; k < 6; ++k) (void)fm4.handle_input(ShellNavInput::kDown);
    check(fm4.main_cursor() == 6, "FM4 Main Menu cursor reaches row 6 (AUTOVISTA)");
    const ShellStepResult av_kbd = fm4.handle_input(ShellNavInput::kConfirm);
    check(av_kbd.launch_autovista && !av_kbd.start_race && !fm4.is_open(),
          "FM4 Main Menu AUTOVISTA Confirm sets launch_autovista and hides shell");

    // Verify FM4 Main Menu row 6 ("AUTOVISTA") pointer click at BOTH 1280x720 and 2560x1440 HiDPI!
    for (int res_idx = 0; res_idx < 2; ++res_idx) {
      const uint32_t fb_w = (res_idx == 0) ? 1280u : 2560u;
      const uint32_t fb_h = (res_idx == 0) ? 720u : 1440u;
      const float sc = (res_idx == 0) ? 1.0f : 2.0f;
      fm4.open(ShellScreen::kMainMenu);
      // list_y0 = 134, row_step = 58 -> row 6 y=[482..534] -> click y=508.
      const ShellStepResult av_ptr = fm4.handle_pointer(200.0f * sc, 508.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(av_ptr.launch_autovista && !fm4.is_open(),
            res_idx == 0 ? "720p FM4 MainMenu click AUTOVISTA launches Autovista"
                         : "1440p FM4 MainMenu click AUTOVISTA launches Autovista");
    }

    // Verify all 7 FM4 screens render cleanly at 1280x720 AND 2560x1440 with unobstructed 3D center!
    PostRaceSummary fm4_post = summary;
    fm4_post.event_title = "BERNESE ALPS WORLD TOUR";
    fm4_post.car_level = 4;
    fm4_post.affinity_discount_pct = 100;
    fm4.set_post_race(fm4_post);

    verify_screen_render(fm4, ShellScreen::kMainMenu, "FM4/MainMenu", /*expect_open_center=*/true);
    verify_screen_render(fm4, ShellScreen::kEventPicker, "FM4/EventPicker", /*expect_open_center=*/true);
    verify_screen_render(fm4, ShellScreen::kGarage, "FM4/Garage", /*expect_open_center=*/true);
    fm4.set_upgrade_tab(0);
    verify_screen_render(fm4, ShellScreen::kUpgradeTuning, "FM4/Upgrades", /*expect_open_center=*/true);
    fm4.set_upgrade_tab(1);
    verify_screen_render(fm4, ShellScreen::kUpgradeTuning, "FM4/Tuning", /*expect_open_center=*/true);
    fm4.set_livery_tab(0);
    verify_screen_render(fm4, ShellScreen::kLiveryEditor, "FM4/LiveryPaint", /*expect_open_center=*/true);
    verify_screen_render(fm4, ShellScreen::kPreRace, "FM4/PreRace", /*expect_open_center=*/false);
    verify_screen_render(fm4, ShellScreen::kPostRace, "FM4/PostRace", /*expect_open_center=*/false);
  }

  // 12. Retail .xds Artwork API (set_car_artwork, set_title_logo, catalog_car_count, catalog_car)
  //     & kImage UV emission + HiDPI parity across MainMenu, Garage, UpgradeTuning & PreRace.
  {
    auto has_image_uv = [](const ui::List& list, const std::array<float, 4>& expected_uv) -> size_t {
      size_t matches = 0;
      for (const auto& it : list.items()) {
        if (it.kind != ui::kImage) continue;
        if (std::fabs(it.q[0] - expected_uv[0]) < 1e-5f && std::fabs(it.q[1] - expected_uv[1]) < 1e-5f &&
            std::fabs(it.q[2] - expected_uv[2]) < 1e-5f && std::fabs(it.q[3] - expected_uv[3]) < 1e-5f) {
          ++matches;
        }
      }
      return matches;
    };

    MultiGameShell art;
    art.init("fh2", "FH2", /*start_credits=*/150000, /*start_level=*/5, /*start_xp=*/12000);
    art.set_catalog_cars(make_fh2_cars());

    check(art.catalog_car_count() == 2, "catalog_car_count returns 2 FH2 cars");
    check(art.catalog_car(0) != nullptr && art.catalog_car(0)->media_name == "REN_MeganeRS250_10",
          "catalog_car(0) returns first car");
    check(art.catalog_car(1) != nullptr && art.catalog_car(1)->media_name == "LAM_Huracan_14",
          "catalog_car(1) returns second car");
    check(art.catalog_car(2) == nullptr && art.catalog_car(999) == nullptr,
          "catalog_car out-of-range returns nullptr");
    check(!art.catalog_car(0)->has_thumb && !art.catalog_car(0)->has_make_logo,
          "cars start with no artwork flags set");

    const std::array<float, 4> title_uv{0.05f, 0.52f, 0.25f, 0.60f};
    const std::array<float, 4> ren_thumb_uv{0.10f, 0.62f, 0.34f, 0.76f};
    const std::array<float, 4> ren_logo_uv{0.40f, 0.62f, 0.46f, 0.68f};
    const std::array<float, 4> lam_thumb_uv{0.50f, 0.62f, 0.74f, 0.76f};
    const std::array<float, 4> lam_logo_uv{0.80f, 0.62f, 0.86f, 0.68f};

    art.set_title_logo(title_uv, 2.8f);
    art.set_car_artwork(0, ren_thumb_uv, true, ren_logo_uv, true);
    art.set_car_artwork(1, lam_thumb_uv, true, lam_logo_uv, true);
    art.set_car_artwork(99, lam_thumb_uv, true, lam_logo_uv, true);  // out-of-range safe no-op

    check(art.catalog_car(0)->has_thumb && art.catalog_car(0)->thumb_uv == ren_thumb_uv,
          "set_car_artwork stores car 0 thumb_uv");
    check(art.catalog_car(0)->has_make_logo && art.catalog_car(0)->make_logo_uv == ren_logo_uv,
          "set_car_artwork stores car 0 make_logo_uv");
    check(art.catalog_car(1)->has_thumb && art.catalog_car(1)->thumb_uv == lam_thumb_uv,
          "set_car_artwork stores car 1 thumb_uv");
    check(art.catalog_car(1)->has_make_logo && art.catalog_car(1)->make_logo_uv == lam_logo_uv,
          "set_car_artwork stores car 1 make_logo_uv");

    // kMainMenu emits title logo + active car (car 0) thumbnail + make logo.
    {
      art.open(ShellScreen::kMainMenu);
      ui::List main_list;
      art.render(main_list, 1280, 720, "CASTELLETTO", "2010 Renault Megane RS 250");
      check(has_image_uv(main_list, title_uv) == 1, "kMainMenu emits exact title_logo kImage UV");
      check(has_image_uv(main_list, ren_thumb_uv) == 1, "kMainMenu emits exact active car thumb kImage UV");
      check(has_image_uv(main_list, ren_logo_uv) == 1, "kMainMenu emits exact active car make_logo kImage UV");
    }

    // kGarage emits title logo + left-row make logos + right detail card thumb & make logo.
    {
      art.open(ShellScreen::kGarage);
      art.set_garage_buy_mode(true);
      ui::List gar_list;
      art.render(gar_list, 1280, 720, "CASTELLETTO", "2010 Renault Megane RS 250");
      check(has_image_uv(gar_list, title_uv) == 1, "kGarage emits exact title_logo kImage UV");
      check(has_image_uv(gar_list, ren_thumb_uv) == 1, "kGarage emits selected car 0 thumb kImage UV");
      check(has_image_uv(gar_list, ren_logo_uv) >= 2,
            "kGarage emits car 0 make_logo in both list row and detail card");
      check(has_image_uv(gar_list, lam_logo_uv) == 1, "kGarage emits car 1 make_logo in list row");

      // Move selection down to Huracan (car 1) and verify right card switches to Huracan thumbnail.
      (void)art.handle_input(ShellNavInput::kDown);
      ui::List gar_list2;
      art.render(gar_list2, 1280, 720, "CASTELLETTO", "2010 Renault Megane RS 250");
      check(has_image_uv(gar_list2, lam_thumb_uv) == 1, "kGarage switches right card thumb UV to selected Huracan");
      check(has_image_uv(gar_list2, lam_logo_uv) >= 2, "kGarage emits Huracan make_logo in list row and detail card");

      // Verify expanded right spec card CTA click still purchases & swaps Huracan at 720p!
      // With thumb on non-FM4: ch=494, cy0=68 -> by0=500, by1=544 -> click y=522.
      const ShellStepResult buy_art = art.handle_pointer(1114.0f, 522.0f, 1280, 720, /*clicked=*/true);
      check(buy_art.swap_car && buy_art.selected_car_media == "LAM_Huracan_14" && buy_art.save_requested,
            "kGarage expanded artwork detail card CTA click purchases & swaps Huracan");
    }

    // kUpgradeTuning & kPreRace emit title logo + active car (Huracan) make logo.
    {
      art.open(ShellScreen::kUpgradeTuning);
      ui::List upg_list;
      art.render(upg_list, 1280, 720, "CASTELLETTO", "2014 Lamborghini Huracan LP 610-4");
      check(has_image_uv(upg_list, title_uv) == 1, "kUpgradeTuning emits exact title_logo kImage UV");
      check(has_image_uv(upg_list, lam_logo_uv) == 1, "kUpgradeTuning emits active car make_logo kImage UV");

      art.open(ShellScreen::kPreRace);
      ui::List pre_list;
      art.render(pre_list, 1280, 720, "CASTELLETTO", "2014 Lamborghini Huracan LP 610-4");
      check(has_image_uv(pre_list, title_uv) == 1, "kPreRace emits exact title_logo kImage UV");
      check(has_image_uv(pre_list, lam_logo_uv) == 1, "kPreRace emits active car make_logo kImage UV");
    }

    // Full 720p & 1440p HiDPI scaling, bounds & unobstructed 3D showroom checks with artwork active!
    verify_screen_render(art, ShellScreen::kMainMenu, "FH2Art/MainMenu", /*expect_open_center=*/true);
    verify_screen_render(art, ShellScreen::kGarage, "FH2Art/Garage", /*expect_open_center=*/true);
    verify_screen_render(art, ShellScreen::kUpgradeTuning, "FH2Art/UpgradeTuning", /*expect_open_center=*/true);
    verify_screen_render(art, ShellScreen::kPreRace, "FH2Art/PreRace", /*expect_open_center=*/false);
    verify_screen_render(art, ShellScreen::kPerks, "FH2Art/Perks", /*expect_open_center=*/false);
  }

  // 13. FH2 5x5 Perks Grid, Horizon Wheelspin, Wristband/SP Header, World Map & Autoshow Make Filter.
  {
    MultiGameShell psh;
    psh.init("fh2", "FH2", /*start_credits=*/250000, /*start_level=*/8, /*start_xp=*/24000);

    std::vector<ShellCarEntry> make_cars;
    auto add_car = [&](int32_t ord, const char* media, const char* disp, const char* mk, int pi, uint64_t price,
                       bool owned) {
      ShellCarEntry c{};
      c.ordinal = ord;
      c.media_name = media;
      c.display_name = disp;
      c.make_name = mk;
      c.year = 2014;
      c.base_pi = pi;
      c.current_pi = pi;
      c.price_cr = price;
      c.owned = owned;
      make_cars.push_back(c);
    };
    add_car(1, "FER_458_10", "2010 Ferrari 458 Italia", "Ferrari", 865, 110000, false);
    add_car(2, "BMW_M4_14", "2014 BMW M4 Coupe", "BMW", 760, 62000, true);
    add_car(3, "ACU_NSX_05", "2005 Acura NSX", "Acura", 680, 48000, false);
    add_car(4, "CHE_C7_14", "2014 Chevrolet Corvette Stingray", "Chevrolet", 790, 58000, false);
    add_car(5, "FER_LAF_13", "2013 Ferrari LaFerrari", "Ferrari", 968, 950000, false);
    psh.set_catalog_cars(make_cars);

    ShellContext fh2_ctx{};
    fh2_ctx.fh2_wristband_name = "Blue Wristband";
    fh2_ctx.fh2_skill_points = 3;
    fh2_ctx.fh2_pending_wheelspins = 2;
    fh2_ctx.fh2_perks_mask = (1u << 12);  // center root (2,2) unlocked
    fh2_ctx.fh2_bucket_lists_done = 7;
    fh2_ctx.fh2_bucket_lists_total = 30;
    fh2_ctx.fh2_championships_done = 4;
    fh2_ctx.fh2_last_wheelspin_label = "75,000 CR JACKPOT";
    psh.set_context(fh2_ctx);

    // FH2 Main Menu: row 3 -> PERKS & WHEELSPINS, row 4 -> WORLD MAP.
    psh.open(ShellScreen::kMainMenu);
    for (int k = 0; k < 4; ++k) (void)psh.handle_input(ShellNavInput::kDown);
    check(psh.main_cursor() == 4, "FH2 Main Menu reaches row 4 (WORLD MAP)");
    const ShellStepResult map_res = psh.handle_input(ShellNavInput::kConfirm);
    check(map_res.open_fh2_world_map && !psh.is_open(), "FH2 WORLD MAP emits open_fh2_world_map and hides shell");

    psh.open(ShellScreen::kMainMenu);
    (void)psh.handle_input(ShellNavInput::kUp);  // 4 -> 3 (PERKS & WHEELSPINS)
    check(psh.main_cursor() == 3, "FH2 Main Menu reaches row 3 (PERKS & WHEELSPINS)");
    (void)psh.handle_input(ShellNavInput::kConfirm);
    check(psh.active_screen() == ShellScreen::kPerks, "FH2 PERKS & WHEELSPINS opens ShellScreen::kPerks");
    check(psh.perk_cursor() == 12, "kPerks starts centered on index 12 (HORIZON ROOKIE)");

    // 2D Grid movement + wrap-around checks.
    psh.set_perk_cursor(99);
    check(psh.perk_cursor() == 24, "set_perk_cursor clamps to 24");
    (void)psh.handle_input(ShellNavInput::kRight);  // (4,4) -> (4,0) = 20
    check(psh.perk_cursor() == 20, "kPerks Right wraps col 4 -> 0");
    (void)psh.handle_input(ShellNavInput::kDown);  // (4,0) -> (0,0) = 0
    check(psh.perk_cursor() == 0, "kPerks Down wraps row 4 -> 0");

    // Non-adjacent corner tile (0) must be rejected cleanly.
    const ShellStepResult rej_nonadj = psh.handle_input(ShellNavInput::kConfirm);
    check(rej_nonadj.unlock_fh2_perk_id == -1 && psh.context().fh2_skill_points == 3 &&
              psh.context().fh2_perks_mask == (1u << 12),
          "kPerks rejects non-adjacent tile unlock");

    // Diagonal tile (6 = row 1 col 1) is NOT 4-neighbor adjacent to center (12) -> must also reject.
    psh.set_perk_cursor(6);
    const ShellStepResult rej_diag = psh.handle_input(ShellNavInput::kConfirm);
    check(rej_diag.unlock_fh2_perk_id == -1 && psh.context().fh2_skill_points == 3,
          "kPerks rejects diagonal non-orthogonal tile unlock");

    // Move right from 6 -> 7 (row 1 col 2, SKILL CHAIN 2X, cost 1 SP, adjacent to 12) -> unlocks!
    (void)psh.handle_input(ShellNavInput::kRight);
    check(psh.perk_cursor() == 7, "kPerks Right moves 6 -> 7");
    const ShellStepResult unl_7 = psh.handle_input(ShellNavInput::kConfirm);
    check(unl_7.unlock_fh2_perk_id == 7 && unl_7.save_requested, "kPerks unlocks adjacent tile 7 & emits perk id");
    check(psh.context().fh2_skill_points == 2 && (psh.context().fh2_perks_mask & (1u << 7)) != 0u,
          "kPerks deducts 1 SP and sets bit 7 in fh2_perks_mask");

    // Re-confirming already unlocked tile 7 must not spend SP or emit again.
    const ShellStepResult dup_7 = psh.handle_input(ShellNavInput::kConfirm);
    check(dup_7.unlock_fh2_perk_id == -1 && psh.context().fh2_skill_points == 2,
          "kPerks ignores re-unlock of already unlocked tile");

    // Now tile 6 (left of newly unlocked 7, AIRTIME BONUS, cost 1 SP) IS 4-neighbor adjacent -> unlocks!
    (void)psh.handle_input(ShellNavInput::kLeft);
    check(psh.perk_cursor() == 6, "kPerks Left moves 7 -> 6");
    const ShellStepResult unl_6 = psh.handle_input(ShellNavInput::kConfirm);
    check(unl_6.unlock_fh2_perk_id == 6 && psh.context().fh2_skill_points == 1,
          "kPerks chained adjacency unlocks tile 6 (SP 2 -> 1)");

    // Tile 2 (FAST TRAVEL ANYWHERE, above 7, cost 2 SP) fails cleanly when only 1 SP remains!
    psh.set_perk_cursor(2);
    const ShellStepResult low_sp = psh.handle_input(ShellNavInput::kConfirm);
    check(low_sp.unlock_fh2_perk_id == -1 && psh.context().fh2_skill_points == 1,
          "kPerks rejects 2 SP perk when only 1 SP remains");

    // Wheelspin trigger via kTabNext (2 -> 1 pending).
    const ShellStepResult spin1 = psh.handle_input(ShellNavInput::kTabNext);
    check(spin1.spin_fh2_wheelspin && spin1.save_requested && psh.context().fh2_pending_wheelspins == 1,
          "kPerks TabNext triggers Horizon Wheelspin (2 -> 1 pending)");

    // Pointer hover/click on kPerks at BOTH 1280x720 and 2560x1440 HiDPI!
    for (int res_idx = 0; res_idx < 2; ++res_idx) {
      const uint32_t fb_w = (res_idx == 0) ? 1280u : 2560u;
      const uint32_t fb_h = (res_idx == 0) ? 720u : 1440u;
      const float sc = (res_idx == 0) ? 1.0f : 2.0f;

      MultiGameShell mp = psh;
      mp.open(ShellScreen::kPerks);
      // Tile 11 (row 2 col 1, DRIFT KING, cost 1 SP): grid_x0=38, grid_y0=134, tile_w=156, tile_h=96, gap=10
      // col 1 x=[204..360], row 2 y=[346..442] -> center (282, 394).
      (void)mp.handle_pointer(282.0f * sc, 394.0f * sc, fb_w, fb_h, /*clicked=*/false);
      check(mp.perk_cursor() == 11, res_idx == 0 ? "720p kPerks hover tile 11" : "1440p kPerks hover tile 11");

      // Click right-hand UNLOCK PERK CTA button (cx0=892, cw=368, unlock_btn_y0=344..392 -> center 1076, 368).
      const ShellStepResult pk_ptr = mp.handle_pointer(1076.0f * sc, 368.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(pk_ptr.unlock_fh2_perk_id == 11 && mp.context().fh2_skill_points == 0,
            res_idx == 0 ? "720p kPerks click UNLOCK PERK CTA unlocks tile 11"
                         : "1440p kPerks click UNLOCK PERK CTA unlocks tile 11");

      // Click right-hand SPIN WHEELSPIN CTA button (spin_btn_y0=604..656 -> center 1076, 630).
      const ShellStepResult ws_ptr = mp.handle_pointer(1076.0f * sc, 630.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(ws_ptr.spin_fh2_wheelspin && mp.context().fh2_pending_wheelspins == 0,
            res_idx == 0 ? "720p kPerks click SPIN WHEELSPIN CTA triggers spin"
                         : "1440p kPerks click SPIN WHEELSPIN CTA triggers spin");

      // Clicking SPIN WHEELSPIN again with 0 pending spins must not fire.
      const ShellStepResult ws_empty = mp.handle_pointer(1076.0f * sc, 630.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(!ws_empty.spin_fh2_wheelspin,
            res_idx == 0 ? "720p kPerks rejects wheelspin at 0 pending"
                         : "1440p kPerks rejects wheelspin at 0 pending");
    }

    // Verify kPerks renders cleanly at 720p & 1440p HiDPI!
    verify_screen_render(psh, ShellScreen::kPerks, "FH2/Perks5x5", /*expect_open_center=*/false);
    verify_screen_render(psh, ShellScreen::kMainMenu, "FH2/MainMenu10", /*expect_open_center=*/true);

    // kBack from kPerks returns cleanly to Main Menu.
    (void)psh.handle_input(ShellNavInput::kBack);
    check(psh.active_screen() == ShellScreen::kMainMenu, "kPerks Back returns to Main Menu");

    // Autoshow Manufacturer Filter verification:
    // Sorted unique makes: ALL, ACURA, BMW, CHEVROLET, FERRARI.
    psh.open(ShellScreen::kGarage);
    psh.set_garage_buy_mode(true);
    check(psh.garage_make_filter() == "ALL", "garage make filter starts at ALL");

    psh.cycle_garage_make_filter(1);
    check(psh.garage_make_filter() == "ACURA", "cycle +1 -> ACURA");
    psh.cycle_garage_make_filter(1);
    check(psh.garage_make_filter() == "BMW", "cycle +1 -> BMW");
    psh.cycle_garage_make_filter(1);
    check(psh.garage_make_filter() == "CHEVROLET", "cycle +1 -> CHEVROLET");
    psh.cycle_garage_make_filter(1);
    check(psh.garage_make_filter() == "FERRARI", "cycle +1 -> FERRARI");
    psh.cycle_garage_make_filter(1);
    check(psh.garage_make_filter() == "ALL", "cycle +1 wraps FERRARI -> ALL");

    // Keyboard kLeft wraps ALL -> FERRARI and filters visible cars strictly to Ferrari!
    (void)psh.handle_input(ShellNavInput::kLeft);
    check(psh.garage_make_filter() == "FERRARI", "kGarage Left cycles make filter ALL -> FERRARI");
    const ShellStepResult buy_fer = psh.handle_input(ShellNavInput::kConfirm);
    check(buy_fer.swap_car && buy_fer.selected_car_media == "FER_458_10",
          "FERRARI make filter buys first Ferrari (458 Italia)");
    check(psh.credits() == 140000, "Ferrari 458 purchase deducts 110,000 CR");

    // Filtered garage renders cleanly at 720p & 1440p (both non-empty and empty owned make filter).
    verify_screen_render(psh, ShellScreen::kGarage, "FH2/GarageFilteredFerrari", /*expect_open_center=*/true);
    (void)psh.handle_input(ShellNavInput::kTabNext);  // MY GARAGE
    (void)psh.handle_input(ShellNavInput::kLeft);     // CHEVROLET (0 owned -> empty filtered state)
    check(!psh.garage_buy_mode() && psh.garage_make_filter() == "CHEVROLET",
          "TabNext switches to MY GARAGE & Left filters to CHEVROLET");
    verify_screen_render(psh, ShellScreen::kGarage, "FH2/GarageFilteredEmpty", /*expect_open_center=*/true);

    // Clicking the Make Filter pill bar and 3D Autoshow Turntable button at 720p & 1440p.
    for (int res_idx = 0; res_idx < 2; ++res_idx) {
      const uint32_t fb_w = (res_idx == 0) ? 1280u : 2560u;
      const uint32_t fb_h = (res_idx == 0) ? 720u : 1440u;
      const float sc = (res_idx == 0) ? 1.0f : 2.0f;

      MultiGameShell mg = psh;
      mg.open(ShellScreen::kGarage);
      mg.set_garage_buy_mode(true);
      // Click right side of Make Filter pill (y=[118..144], x=[34..394]) -> CHEVROLET -> FERRARI.
      (void)mg.handle_pointer(300.0f * sc, 130.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(mg.garage_make_filter() == "FERRARI",
            res_idx == 0 ? "720p Garage click Make Filter pill advances make"
                         : "1440p Garage click Make Filter pill advances make");

      // Click FH2 3D Autoshow Turntable button below right spec card (cy0=68, ch=414 -> sh_y0=492..526 -> y=508).
      const ShellStepResult sh_res = mg.handle_pointer(1114.0f * sc, 508.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(sh_res.open_fh2_showroom && !mg.is_open(),
            res_idx == 0 ? "720p FH2 Garage click 3D Autoshow Turntable emits open_fh2_showroom"
                         : "1440p FH2 Garage click 3D Autoshow Turntable emits open_fh2_showroom");
    }
  }

  // 14. FH2 Live Career Events Launch, Starter Car Choice (ShellScreen::kStarterCar), Barn Find Summary & Claim,
  //     and HiDPI 720p/1440p Geometry + Pointer Hit-Testing.
  {
    MultiGameShell fh2c;
    fh2c.init("fh2", "FH2", /*start_credits=*/95000, /*start_level=*/3, /*start_xp=*/6200);
    fh2c.set_catalog_cars(make_fh2_cars());

    std::vector<Fh2CareerEventRow> career_rows = {
        {"championship", 101, "CHAMPIONSHIP", "RIVIERA MODERN SUPERCAR", "NICE // 4 STAGES // MODERN SUPERCAR",
         "25,000 CR", false},
        {"roadtrip", 2, "ROAD TRIP", "SISTERON ALPINE CONVOY", "NICE -> SISTERON // OPEN ROAD CONVOY", "15,000 CR",
         false},
        {"bucketlist", 7, "BUCKET LIST", "COTE D'AZUR SPEED ZONE", "BUCKET LIST #7 // CLASS S1", "18,000 CR", true},
        {"showcase", 4, "SHOWCASE", "JET FIGHTER COASTAL SHOWDOWN", "CASTELLETTO // SPECIAL SHOWCASE", "50,000 CR",
         false},
        {"carmeet", 1, "CAR MEET", "NICE HARBOUR CAR MEET", "SHOWDOWN & TUNING MEET", "10,000 CR", false},
    };
    fh2c.set_fh2_career_events(career_rows);
    check(fh2c.fh2_career_events().size() == 5, "set_fh2_career_events stores 5 FH2 career rows");

    std::vector<Fh2BarnFindRow> barns = {
        {0, "1968 Alfa Romeo 33 Stradale", "ALF_33Stradale_68", "Castelletto", true, true, false, 1.0f},
        {1, "1973 Renault Alpine A110 1600S", "REN_AlpineA110_73", "Nice", true, false, false, 0.45f},
        {2, "1961 Jaguar E-Type S1", "JAG_EType_61", "Sisteron", false, false, false, 0.0f},
        {3, "1962 Ferrari 250 GT Berlinetta", "FER_250GT_62", "Montellino", false, false, false, 0.0f},
        {4, "1956 Ford F-100", "FOR_F100_56", "San Giovanni", false, false, false, 0.0f},
        {5, "1981 Volkswagen Scirocco S", "VOL_SciroccoS_81", "Saint-Martin", false, false, false, 0.0f},
        {6, "1967 Lamborghini Miura P400", "LAM_Miura_67", "Castelletto", false, false, false, 0.0f},
        {7, "1965 Alfa Romeo Giulia TZ2", "ALF_GiuliaTZ2_65", "Nice", false, false, false, 0.0f},
        {8, "1970 Ferrari 365 GTB/4", "FER_365GTB4_70", "Sisteron", false, false, false, 0.0f},
        {9, "1954 Mercedes-Benz 300 SL", "MER_300SL_54", "Montellino", false, false, false, 0.0f},
    };
    fh2c.set_fh2_barn_finds(barns);
    check(fh2c.fh2_barn_finds().size() == 10, "set_fh2_barn_finds stores 10 barn finds");

    // Navigate from Main Menu row 0 (CAREER EVENTS) -> Event Picker -> move down to row 1 (roadtrip id 2) -> Confirm!
    fh2c.open(ShellScreen::kMainMenu);
    check(fh2c.main_cursor() == 0, "FH2 Main Menu starts at row 0 (CAREER EVENTS)");
    (void)fh2c.handle_input(ShellNavInput::kConfirm);
    check(fh2c.active_screen() == ShellScreen::kEventPicker, "FH2 CAREER EVENTS opens kEventPicker");
    check(fh2c.event_cursor() == 0, "EventPicker starts at index 0");

    (void)fh2c.handle_input(ShellNavInput::kDown);  // row 1: roadtrip id 2
    check(fh2c.event_cursor() == 1, "EventPicker Down moves to row 1");
    const ShellStepResult rt_res = fh2c.handle_input(ShellNavInput::kConfirm);
    check(rt_res.launch_fh2_mode == "roadtrip" && rt_res.launch_fh2_id == 2 && !fh2c.is_open(),
          "FH2 EventPicker Confirm emits launch_fh2_mode=roadtrip, launch_fh2_id=2 and closes");

    // Navigate to bucketlist (row 2) and showcase (row 3) and confirm launch_fh2_mode + launch_fh2_id!
    fh2c.open(ShellScreen::kEventPicker);
    (void)fh2c.handle_input(ShellNavInput::kDown);  // row 2: bucketlist id 7
    (void)fh2c.handle_input(ShellNavInput::kDown);  // row 3: showcase id 4
    const ShellStepResult sc_res = fh2c.handle_input(ShellNavInput::kConfirm);
    check(sc_res.launch_fh2_mode == "showcase" && sc_res.launch_fh2_id == 4 && !fh2c.is_open(),
          "FH2 EventPicker Confirm emits launch_fh2_mode=showcase, launch_fh2_id=4 and closes");

    // Verify FH2 Main Menu row 2 (BUCKET LISTS) pre-focuses the bucketlist entry in EventPicker!
    fh2c.open(ShellScreen::kMainMenu);
    (void)fh2c.handle_input(ShellNavInput::kDown);  // 1: ROAD TRIP
    (void)fh2c.handle_input(ShellNavInput::kDown);  // 2: BUCKET LISTS
    (void)fh2c.handle_input(ShellNavInput::kConfirm);
    check(fh2c.active_screen() == ShellScreen::kEventPicker && fh2c.event_cursor() == 2,
          "FH2 Main Menu BUCKET LISTS focuses bucketlist event row");
    const ShellStepResult bl_res = fh2c.handle_input(ShellNavInput::kConfirm);
    check(bl_res.launch_fh2_mode == "bucketlist" && bl_res.launch_fh2_id == 7 && !fh2c.is_open(),
          "FH2 EventPicker bucketlist Confirm emits mode=bucketlist, id=7");

    // Verify claiming a restored Barn Find via EventPicker TabNext and Garage pointer click.
    {
      MultiGameShell bfe = fh2c;
      bfe.open(ShellScreen::kEventPicker);
      const ShellStepResult bf_tab = bfe.handle_input(ShellNavInput::kTabNext);
      check(bf_tab.claim_barn_find_idx == 0 && bf_tab.save_requested,
            "FH2 EventPicker TabNext claims restored Barn Find index 0");
      const ShellStepResult bf_dup = bfe.handle_input(ShellNavInput::kTabNext);
      check(bf_dup.claim_barn_find_idx == -1, "Barn Find claim is idempotent once claimed");
    }

    // Verify Starter Car Choice screen (ShellScreen::kStarterCar):
    // set_fh2_starter_options -> open_starter_car_picker() -> kRight -> kConfirm emits second car's starter_car_media!
    std::vector<Fh2StarterOption> starters = {
        {"BMW_Z4sDrive35is_11", "2011 BMW Z4 sDrive35is", "BMW", 2011, 610, "B",
         "BALANCED TWIN-TURBO ROADSTER BUILT FOR RIVIERA COASTAL ROADS"},
        {"CHE_CamaroSS_10", "2010 Chevrolet Camaro SS Coupe", "Chevrolet", 2010, 622, "B",
         "V8 MUSCLE COUPE WITH STRONG STRAIGHT-LINE PUNCH ACROSS EUROPE"},
        {"TOY_SupraRZ_98", "1998 Toyota Supra RZ", "Toyota", 1998, 598, "C",
         "ICONIC TWIN-TURBO GRAND TOURER READY FOR FESTIVAL UPGRADES"},
    };
    fh2c.set_fh2_starter_options(starters);
    check(fh2c.fh2_starter_options().size() == 3, "set_fh2_starter_options stores 3 starter cars");

    fh2c.open_starter_car_picker();
    check(fh2c.is_open() && fh2c.active_screen() == ShellScreen::kStarterCar && fh2c.starter_cursor() == 0,
          "open_starter_car_picker opens ShellScreen::kStarterCar at cursor 0");
    (void)fh2c.handle_input(ShellNavInput::kRight);
    check(fh2c.starter_cursor() == 1, "kStarterCar Right advances cursor 0 -> 1");
    const ShellStepResult st_res = fh2c.handle_input(ShellNavInput::kConfirm);
    check(st_res.starter_car_media == "CHE_CamaroSS_10" && !fh2c.is_open(),
          "kStarterCar Confirm emits second starter car's starter_car_media and closes modal");

    // Pointer hover & click on BOTH kEventPicker (FH2 career events) and kStarterCar at 1280x720 & 2560x1440 HiDPI!
    for (int res_idx = 0; res_idx < 2; ++res_idx) {
      const uint32_t fb_w = (res_idx == 0) ? 1280u : 2560u;
      const uint32_t fb_h = (res_idx == 0) ? 720u : 1440u;
      const float sc = (res_idx == 0) ? 1.0f : 2.0f;

      MultiGameShell mp = fh2c;
      mp.open(ShellScreen::kEventPicker);
      // Click row 0 (championship id 101: list_y0=124, row_h=66 -> y=[124..190], center x=200, y=156).
      const ShellStepResult ev_ptr = mp.handle_pointer(200.0f * sc, 156.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(ev_ptr.launch_fh2_mode == "championship" && ev_ptr.launch_fh2_id == 101 && !mp.is_open(),
            res_idx == 0 ? "720p FH2 EventPicker click row 0 launches championship 101"
                         : "1440p FH2 EventPicker click row 0 launches championship 101");

      // Click Garage Barn Find Claim card below 3D Autoshow Turntable button (bf_y0=536..590 -> center 1114, 560).
      mp.open(ShellScreen::kGarage);
      const ShellStepResult bf_ptr = mp.handle_pointer(1114.0f * sc, 560.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(bf_ptr.claim_barn_find_idx == 0 && bf_ptr.save_requested,
            res_idx == 0 ? "720p FH2 Garage click Barn Find banner claims index 0"
                         : "1440p FH2 Garage click Barn Find banner claims index 0");

      // Starter Car Choice: hover card 2 (right card, center x=1002, y=380), then click -> selects Supra RZ!
      mp.open_starter_car_picker();
      (void)mp.handle_pointer(1002.0f * sc, 380.0f * sc, fb_w, fb_h, /*clicked=*/false);
      check(mp.starter_cursor() == 2,
            res_idx == 0 ? "720p kStarterCar hover right card focuses index 2"
                         : "1440p kStarterCar hover right card focuses index 2");
      const ShellStepResult sc_ptr = mp.handle_pointer(1002.0f * sc, 380.0f * sc, fb_w, fb_h, /*clicked=*/true);
      check(sc_ptr.starter_car_media == "TOY_SupraRZ_98" && !mp.is_open(),
            res_idx == 0 ? "720p kStarterCar click right card selects TOY_SupraRZ_98 & closes"
                         : "1440p kStarterCar click right card selects TOY_SupraRZ_98 & closes");
    }

    // Verify clean non-empty ui::List rendering, finite in-bounds geometry, and exact 2.0x HiDPI parity
    // at 1280x720 AND 2560x1440 for FH2 Main Menu (with Barn Finds), FH2 Career Events, FH2 Garage (with Barn Find),
    // and ShellScreen::kStarterCar!
    verify_screen_render(fh2c, ShellScreen::kMainMenu, "FH2Career/MainMenu", /*expect_open_center=*/true);
    verify_screen_render(fh2c, ShellScreen::kEventPicker, "FH2Career/EventPicker", /*expect_open_center=*/true);
    verify_screen_render(fh2c, ShellScreen::kGarage, "FH2Career/GarageBarnFind", /*expect_open_center=*/true);
    verify_screen_render(fh2c, ShellScreen::kStarterCar, "FH2Career/StarterCar", /*expect_open_center=*/false);
  }

  if (g_fail == 0) {
    std::printf("PASS: multi_game_shell_tests (FM3 + FM4 + FH2 full workflow, Livery Editor & HiDPI 720p/1440p geometry)\n");
    return 0;
  }
  std::fprintf(stderr, "FAILED: %d check(s) failed\n", g_fail);
  return 1;
}
