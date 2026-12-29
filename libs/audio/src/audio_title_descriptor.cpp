#include "audio/audio_title_descriptor.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "shift/core/string_utils.h"

namespace audio {
namespace {

struct SnapshotMeta {
  const char* name;
  float ambient_static;
  float game_music;
};

constexpr SnapshotMeta kSnapshotMeta[] = {
    {"FreeRoam", 1.0f, 1.0f}, {"Race", 1.0f, 1.0f},    {"UIExterior", 1.0f, 0.46f}, {"UIInterior", 1.0f, 0.40f},
    {"Loading", 0.0f, 0.20f}, {"Paused", 0.0f, 0.20f}, {"Rewind", 0.0f, 0.20f},     {"Video", 0.0f, 0.0f},
};

const SnapshotMeta& snapshot_meta(AudioSnapshotMode mode) noexcept {
  const size_t idx = static_cast<size_t>(mode);
  return kSnapshotMeta[idx < std::size(kSnapshotMeta) ? idx : 0u];
}

}  // namespace

const char* audio_snapshot_name(AudioSnapshotMode mode) noexcept {
  return snapshot_meta(mode).name;
}

float audio_snapshot_ambient_static_gain(AudioSnapshotMode mode) noexcept {
  return snapshot_meta(mode).ambient_static;
}

float audio_snapshot_game_music_gain(AudioSnapshotMode mode) noexcept {
  return snapshot_meta(mode).game_music;
}

float quad_ambience_speed_atten(float speed_mph) noexcept {
  // Matches Anthem_ambience.xml: BackgroundStreamStartBelowSpeed=35.0, StopAboveSpeed=40.0.
  return std::isfinite(speed_mph) ? std::clamp((40.0f - speed_mph) / 5.0f, 0.0f, 1.0f) : 1.0f;
}

bool freeroam_stinger_to_ui_cue(FreeroamStinger kind, UiCue& out_cue) noexcept {
  static constexpr UiCue kStingerCues[] = {
      UiCue::kAccept,  UiCue::kSignSmash,       UiCue::kSpeedCamera, UiCue::kSpeedCamera, UiCue::kAchievementReward,
      UiCue::kAccept,  UiCue::kRewindTapeStart, UiCue::kSpeedCamera, UiCue::kH2hGo,       UiCue::kRaceFinish,
      UiCue::kH2hLoss,
  };
  const size_t idx = static_cast<size_t>(kind);
  if (idx == 0u || idx >= std::size(kStingerCues)) return false;
  out_cue = kStingerCues[idx];
  return true;
}

AudioTitleDescriptor default_audio_title_descriptor(std::string_view game_id) {
  AudioTitleDescriptor d{};
  d.game_id = shift::core::lower_ascii(game_id);
  if (d.game_id == "fh2") {
    d.world_key = "Anthem";
    d.ribbon_key = "Ribbon_00";
    d.off_station_name = "Radio4_Silent";
    d.dj_speakers = {"Amy Simpson", "Scott Tyler", "Rob da Bank", "Ben"};
    d.ambience_fev_names = {
        "AMB_Quads.fev",        "AMB_Default.fev",       "AMB_Festival.fev",    "AMB_Airfield.fev",
        "AMB_Amalfi.fev",       "AMB_Amalifi_Coast.fev", "AMB_Castiglione.fev", "AMB_Docks.fev",
        "AMB_Golf_Course.fev",  "AMB_Manarola.fev",      "AMB_Nice.fev",        "AMB_Park.fev",
        "AMB_Ruined_Abbey.fev", "AMB_SanGimino.fev",     "AMB_Warehouses.fev",  "Triggerable_Events.fev",
        "AMB_FA_Paintshop.fev",
    };
    // Retail AMB_Quads_Stream.fsb Front/Rear pairs: Town 16/17, Festival 2/3, Seashore 14/15;
    // Workshop uses AMB_FA_Paintshop.fsb sub 1 (fallback 0, fallback AMB_Quads_Stream 20/21).
    d.quad_biomes = {
        {AmbienceBiome::kTown, "media/audio/tracks/Anthem/AMB_Quads_Stream.fsb", 16u, 17u, 1.0f, 0.7071f, true},
        {AmbienceBiome::kFestival, "media/audio/tracks/Anthem/AMB_Quads_Stream.fsb", 2u, 3u, 1.0f, 0.7071f, true},
        {AmbienceBiome::kFestival, "media/audio/tracks/Anthem/AMB_Festival.fsb", 7u, 10u, 0.35f, 0.35f, true},
        {AmbienceBiome::kSeashore, "media/audio/tracks/Anthem/AMB_Quads_Stream.fsb", 14u, 15u, 1.0f, 0.7071f, true},
        {AmbienceBiome::kWorkshopFestival, "media/audio/tracks/UIPaintshop/AMB_FA_Paintshop.fsb", 1u, 0u, 1.0f, 1.0f,
         false},
        {AmbienceBiome::kWorkshopFestival, "media/audio/tracks/Anthem/AMB_Quads_Stream.fsb", 20u, 21u, 1.0f, 0.7071f,
         true},
    };
  } else if (d.game_id == "fh1") {
    d.world_key = "Colorado";
    d.ribbon_key = "Ribbon_00";
    d.off_station_name = "Radio4_Silent";
    d.dj_speakers = {"Holly Cruz", "Scott Tyler", "Phoenix Fox"};
    d.ambience_fev_names = {
        "AMB_Quads.fev",         "AMB_Default.fev",        "AMB_Festival_Ambience.fev", "AMB_Festival.fev",
        "AMB_Foothills.fev",     "AMB_Main_Town.fev",      "AMB_Mountains.fev",         "AMB_Plains.fev",
        "AMB_Red_Rock.fev",      "AMB_Redstone.fev",       "AMB_Reservoir.fev",         "Colorado_Festival.fev",
        "Colorado_Ambience.fev", "Triggerable_Events.fev",
    };
  } else if (d.game_id == "fm3") {
    d.world_key = "LagunaSeca";
    d.ribbon_key = "Ribbon_00";
    d.off_station_name = "Off";
  } else if (d.game_id == "fm4") {
    d.world_key = "BerneseAlps";
    d.ribbon_key = "Ribbon_00";
    d.off_station_name = "Off";
    d.ambience_fev_names = {"hs_env_desert.fev", "ActiveAero.fev", "VO_DLC.fev"};
  } else {
    d.world_key = d.game_id;
    d.ribbon_key = "Ribbon_00";
    d.off_station_name = "Off";
  }
  return d;
}

}  // namespace audio
