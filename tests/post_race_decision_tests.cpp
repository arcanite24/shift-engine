#include <array>
#include <cstdio>

#include "race/rewards.h"
#include "screens/result_table.h"
#include "screens/shell_host.h"

namespace {
using namespace carview;
int failures = 0;

void check(bool ok, const char* message) {
  if (ok) return;
  ++failures;
  std::fprintf(stderr, "%s\n", message);
}

void check_decisions() {
  MultiGameShell shell;
  shell.init("fh2", "FH2", 12000, 4, 9500);
  PostRaceSummary result{};
  result.page = ResultPage::kStandings;
  shell.set_post_race(result);
  shell.open(ShellScreen::kPostRace);
  const auto input = [&shell](ShellNavInput nav) { return shell.handle_input(nav); };
  input(ShellNavInput::kBack);
  check(shell.active_screen() == ShellScreen::kPostRace, "Back skipped standings");
  const auto prompt = input(ShellNavInput::kSecondary);
  check(!prompt.restart_race && !prompt.accept_race_result && shell.post_race().page == ResultPage::kRestartPrompt,
        "Restart must ask first");
  const auto cancel = input(ShellNavInput::kBack);
  check(!cancel.restart_race && !cancel.accept_race_result && shell.post_race().page == ResultPage::kStandings,
        "Cancel must return to pending standings");
  input(ShellNavInput::kSecondary);
  auto restart = input(ShellNavInput::kConfirm);
  check(restart.restart_race && !restart.accept_race_result && !restart.save_requested, "Restart banked a race");

  shell.set_post_race(result);
  shell.open(ShellScreen::kPostRace);
  const auto accept = input(ShellNavInput::kConfirm);
  check(accept.accept_race_result && !accept.restart_race && !accept.save_requested, "Only the title can settle");
  result.page = ResultPage::kRewards;
  shell.set_committed_post_race(result);
  check(!input(ShellNavInput::kSecondary).restart_race, "Restart still available after settlement");
  auto leave = input(ShellNavInput::kConfirm);
  check(!leave.accept_race_result && !leave.save_requested && shell.active_screen() == ShellScreen::kMainMenu,
        "Rewards should only dismiss");
  check(shell.credits() == 12000 && shell.driver_xp() == 9500, "Shell duplicated the title payout");
}

void check_finish_awards() {
  const race::OfflineEconomy rates{1250, 300, 450};
  const auto short_race = rates.finish_award(890, 1);
  check(short_race.xp == 450 && short_race.credits == 1112, "Minimum XP and fractional km credits");
  check(rates.finish_award(999, 3).xp == 600, "Truncate distance after counting laps");
  check(rates.finish_award(1000, 3).xp == 900, "Whole kilometre boundary");
  check(rates.finish_award(0, 1).xp == 0, "Missing distance must not pay the minimum");
  check(race::distance_race_credits(5556, 8, 1, 0) == 5600, "Winner share rounding");
  check(race::distance_race_credits(5556, 8, 8, 35) == 2635, "Difficulty bonus uses full distance credits");
  check(race::distance_race_credits(5000, 8, 9, 35) == 0, "Invalid placement cannot pay");
}

void check_columns() {
  std::array<RaceHudRow, 2> racers{};
  auto& winner = racers.front();
  winner.player = winner.finished = true;
  winner.time = 105.25;
  winner.best_lap = 30.5;
  winner.progress_01 = 1;
  racers.back().progress_01 = 0.869;
  racers.back().time = 99;
  racers.back().best_lap = 35;
  const ResultTable circuit(racers, nullptr, "", "", false);
  check(circuit.row(0).detail == "00:30.500" && circuit.row(0).total == "01:45.250", "Circuit timing columns");
  check(circuit.row(1).detail == "00:35.000" && circuit.row(1).total == "--:--.---", "Unfinished total fabricated");
  const ResultTable sprint(racers, nullptr, "", "", true);
  check(sprint.row(0).detail == "100%" && sprint.row(1).detail == "86%", "Progress must truncate, not round");
  check(sprint.row(1).total == "--:--.---", "Unfinished sprint has no finish time");
}
}  // namespace

int main() {
  check_decisions();
  check_columns();
  check_finish_awards();
  return failures ? 1 : 0;
}
