#pragma once

#include <filesystem>
#include <string_view>

#include "audio/radio.h"
#include "audio/snapshots.h"

namespace audio {

struct RetailMixLevels {
  static constexpr float kPlayerReference = 0.45f;
  static constexpr float kTyreReference = 0.25f;
  static constexpr float kCollisionReference = 0.75f;
  static constexpr float kMusicReference = 0.40f;

  float player = kPlayerReference, opponent = 0.25f, tyre = kTyreReference, collision = kCollisionReference,
        wind = 1.0f, ambience = 1.0f, music = kMusicReference;
  float active_aero = 1.0f;
  float ambience_dynamic = 1.0f;
  float driving_bed_gain = 1.0f;
  std::array<float, kBuses> countdown{};
  float speech_music = 0.3f, speech_engine = 0.7f, speech_fade = 0.2f;

  RetailMixLevels() { countdown.fill(1.0f); }
  void load(const std::filesystem::path& game_root);
  void load_for_title(const std::filesystem::path& game_root, std::string_view game_id);
  float scale(Bus bus, std::string_view gameplay = {}) const;
};

std::filesystem::path find_track_audio_bank(const std::filesystem::path& game_root, std::string_view track,
                                            std::string_view bank);
bool countdown_dsp_active(const GlobalDspConfig& config, double sequence_s);
float apply_radio_duck(float* stereo, size_t frames, float gain, bool speaking, const RadioLevels& levels, int rate);
void mix_quad_bed(const float* bed, size_t frames, size_t& cursor, float& gain, float target, float* stereo,
                  size_t out_frames);

}  // namespace audio
