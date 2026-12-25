// FM3/FM4 interactive soundtrack XML parsers (EnvironmentLayerMapping.xml,
// InRaceLayer1/2Playlist.xml, paired *_Intro.xma stems) and FH2 360 .lst radio
// soundbank index parser.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace audio {

struct Fm3PlaylistSong {
  std::string vfs_path;        // normalized lowercase VFS path, e.g. "media/audio/music/foo.xma"
  std::string intro_vfs_path;  // optional paired intro stem, e.g. "media/audio/music/foo_intro.xma"
  std::string title;
  std::string artist;
  std::string album;
  uint32_t intro_offset_ms = 0u;
  bool initial_experience = false;
};

// Parses Media/Audio/Music/EnvironmentLayerMapping.xml and returns the layer mask
// (1 = Layer 1, 2 = Layer 2, 3 = Layers 1+2, 0 = unmapped).
int parse_fm3_environment_layer(std::string_view mapping_xml, std::string_view world_name);

// Parses InRaceLayer1Playlist.xml / InRaceLayer2Playlist.xml / InDefaultUIPlaylist.xml.
std::vector<Fm3PlaylistSong> parse_fm3_playlist_xml(std::string_view playlist_xml);

// Parses FH2 Xbox 360 Radio_Music.lst / Radio_VO_<lang>.lst lines into
// (lowercase clip stem, 0-based FSB4 subsound index) pairs.
bool parse_radio_lst_entries(std::string_view lst_text,
                             std::vector<std::pair<std::string, uint32_t>>& out_name_to_subsound);

// Synthesizes a SoundBanks XML document from an FH2 .lst file so parse_radio()
// can resolve subsound indices even when RadioSoundbankInfo_*.xml is absent.
std::string synthesize_soundbank_info_xml_from_lst(std::string_view lst_text, double default_length_ms = 180000.0);

}  // namespace audio
