#pragma once

#include <array>
#include <memory>

#include "games/fh2/fh2_catalog.h"
#include "games/fh2/fh2_flow_controller.h"
#include "shift/vfs/vfs.h"

namespace fh2_test {

inline constexpr std::array<double, 3> kRevealPosition{100.0, 5.0, 200.0};

inline shift::games::fh2::Fh2ChampionshipDef citadel_championship_fixture() {
  shift::games::fh2::Fh2ChampionshipDef series{2, 2, 0, "Sisteron Supercars Championship"};
  series.championship_bonus_credits = 45000;
  series.championship_bonus_xp = 8000;
  series.stages = {{21, 2, 0, "Citadel Circuit", "Circuit", 3, 411},
                   {22, 2, 1, "Sisteron Valley Circuit", "Circuit", 3, 412},
                   {23, 2, 2, "Sisteron Hilltop Circuit", "Circuit", 3, 413},
                   {24, 2, 3, "Sisteron Mountain Sprint", "Sprint", 1, 2412}};
  return series;
}

inline bool load_arrival_settings(shift::games::fh2::Fh2FlowController& flow) {
  auto source = std::make_shared<shift::vfs::MemoryMount>();
  source->add_text("media/gametunablesettings/FirstTimeCareerAnthem.xml", R"xml(
    <FirstTimeSettings>
      <FestivalWaypoints><FestivalWaypoint PositionX="110" PositionY="5" PositionZ="200"/></FestivalWaypoints>
      <FestivalRevealTriggerPosition PositionX="100" PositionY="5" PositionZ="200"/>
      <FestivalRevealBackupTriggerPosition PositionX="300" PositionY="5" PositionZ="200"/>
    </FirstTimeSettings>)xml");
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(source, shift::vfs::MountLayer::kTitleUpdate);
  return flow.load_arrival_settings(vfs);
}

}  // namespace fh2_test
