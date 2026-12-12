#include <cstdint>
#include <cstdio>
#include <memory>
#include <string_view>

#include "race/rewards.h"
#include "shift/vfs/vfs.h"

namespace {
int failures = 0;

void expect(int actual, int expected, const char* context) {
  if (actual == expected) return;
  ++failures;
  std::fprintf(stderr, "%s expected %d, got %d\n", context, expected, actual);
}

race::OfflineEconomy load(std::string_view thresholds) {
  auto mount = std::make_shared<shift::vfs::MemoryMount>();
  mount->add_text("media/gametunablesettings/Economy.xml", R"(
    <Economy><CreditsPerKm Value="70"/><OfflineXPPerKm Value="40"/><minFinishLineXP Value="25"/></Economy>)");
  if (!thresholds.empty()) mount->add_text("media/gametunablesettings/eventskillsxpthresholds.xml", thresholds);
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mount, shift::vfs::MountLayer::kBaseDisc);
  return race::OfflineEconomy::load(vfs);
}

void check_thresholds() {
  const auto economy = load(R"(
    <EventSkillsThresholds>
      <EventSkillsThreshold MinRequiredPoints="10" SkillPointsMultiple="4" XPPerMultiple="11"/>
      <EventSkillsThreshold MinRequiredPoints="27" SkillPointsMultiple="5" XPPerMultiple="7"/>
      <EventSkillsThreshold MinRequiredPoints="80" SkillPointsMultiple="8" XPPerMultiple="3"/>
    </EventSkillsThresholds>)");
  expect(economy.event_skill_xp(-1), 0, "negative points");
  expect(economy.event_skill_xp(9), 0, "below first threshold");
  expect(economy.event_skill_xp(10), 22, "first threshold includes the prior points");
  expect(economy.event_skill_xp(26), 66, "incomplete multiples round down");
  expect(economy.event_skill_xp(27), 35, "new rate applies to all points");
  expect(economy.event_skill_xp(30), 42, "exact multiple");
  expect(economy.event_skill_xp(80), 30, "last row");
  expect(economy.event_skill_xp(INT64_MAX), 0, "unrepresentable XP");
}

void check_missing_data() {
  const auto missing = load({});
  expect(missing.event_skill_xp(10000), 0, "missing table");
  expect(missing.finish_award(1000, 1).xp, 40, "missing table preserves finish XP");
  const auto malformed = load(R"(
    <EventSkillsThresholds>
      <EventSkillsThreshold MinRequiredPoints="0" SkillPointsMultiple="4" XPPerMultiple="11"/>
      <EventSkillsThreshold MinRequiredPoints="27" SkillPointsMultiple="0" XPPerMultiple="7"/>
    </EventSkillsThresholds>)");
  expect(malformed.event_skill_xp(35), 0, "invalid multiplier must not fall back to another rate");
  expect(malformed.finish_award(1000, 1).xp, 40, "invalid table preserves finish XP");
}
}  // namespace

int main() {
  check_thresholds();
  check_missing_data();
  return failures ? 1 : 0;
}
