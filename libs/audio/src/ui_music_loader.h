#pragma once

#include <array>
#include <filesystem>
#include <vector>

namespace audio {

// Resolves UI music source for FH1/FH2 (UIInGame_Streams.fsb), FM3 (Music/InDefaultUIPlaylist.xml
// / Music/UI_*.xma), or UIInGame.fsb fallback. Populates `out_source_path` and mode subsound/index slots.
bool resolve_ui_music_source(const std::filesystem::path& game_root, std::filesystem::path& out_source_path,
                             std::array<int, 6>& out_subsounds);

// Decodes a single UI music track (FSB4 subsound, FM3 playlist XML track index, or loose .xma)
// into interleaved stereo float32 PCM.
bool decode_ui_music_track(const std::filesystem::path& source_path, int sub, std::vector<float>& out_stereo_f32,
                           int& out_rate, const std::filesystem::path& ffmpeg);

}  // namespace audio
