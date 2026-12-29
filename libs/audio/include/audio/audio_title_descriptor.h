// Shared title-agnostic ForzaTech FMOD audio descriptor, mixer snapshot states,
// regional ambience biomes, and freeroam stinger mappings across all titles.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "audio/sfx_engine.h"

namespace audio {

// Gameplay snapshot states mapped directly to AudioMixerSnapshots.xml.
enum class AudioSnapshotMode : uint8_t {
  kFreeRoam = 0,
  kRace,
  kUiExterior,
  kUiInterior,
  kLoading,
  kPaused,
  kRewind,
  kVideo,
};

// Regional biome quad ambience beds (e.g. AMB_Quads_Stream.fsb / AMB_Festival.fsb / AMB_FA_Paintshop.fsb).
enum class AmbienceBiome : uint8_t {
  kTown = 0,
  kFestival,
  kSeashore,
  kWorkshopFestival,
  kCount,
};

// Open-world freeroam UI / activity stingers routed to retail UIInGame cues.
enum class FreeroamStinger : uint8_t {
  kNone = 0,
  kBoardSmash = 1,
  kSpeedTrapFlash = 2,
  kSpeedTrapPb = 3,
  kPerkUnlock = 4,
  kFastTravel = 5,
  kRewindTapeStart = 6,
  kSpeedZoneEnter = 7,
  kH2hStart = 8,
  kH2hVictory = 9,
  kH2hDefeat = 10,
};

// Per-car audio upgrade tiers (intake, exhaust, forced induction, cam, transmission, engine swap).
struct CarAudioUpgrades {
  int intake_level = 0;
  int exhaust_level = 0;
  int aspiration_level = 0;
  int cam_level = 0;
  int transmission_level = 0;
  int engine_swap_id = -1;
  bool turbo = false;
  bool supercharger = false;
  bool explicit_levels = false;  // When false and levels are all 0, resolve retail IsStock=1 levels from gamedb.slt.
  int stock_intake_level = 0;
  int stock_exhaust_level = 0;
  int stock_cam_level = 0;
};

struct QuadBiomeBankSpec {
  AmbienceBiome biome = AmbienceBiome::kTown;
  std::string fsb_vpath;
  uint32_t sub_a = 0;
  uint32_t sub_b = 0;
  float gain_a = 0.0f;
  float gain_b = 0.0f;
  bool has_sub_b = false;
};

// Title-supplied audio asset layout descriptor (eliminates hardcoded world/speaker/bank names in shared code).
struct AudioTitleDescriptor {
  std::string game_id;
  std::string world_key;  // e.g. "anthem", "colorado", or circuit track key
  std::string ribbon_key = "Ribbon_00";
  std::string language = "EN";
  bool metric_units = true;
  std::string off_station_name = "Radio4_Silent";
  std::vector<std::string> dj_speakers;
  std::vector<std::string> ambience_fev_names;
  std::vector<QuadBiomeBankSpec> quad_biomes;
};

const char* audio_snapshot_name(AudioSnapshotMode mode) noexcept;
float audio_snapshot_ambient_static_gain(AudioSnapshotMode mode) noexcept;
float audio_snapshot_game_music_gain(AudioSnapshotMode mode) noexcept;
float quad_ambience_speed_atten(float speed_mph) noexcept;
bool freeroam_stinger_to_ui_cue(FreeroamStinger kind, UiCue& out_cue) noexcept;
AudioTitleDescriptor default_audio_title_descriptor(std::string_view game_id);

}  // namespace audio
