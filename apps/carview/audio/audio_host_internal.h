// Shared internal helpers for the decomposed carview AudioHost translation units.
#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "audio/sources.h"
#include "audio_host.h"

namespace carview::detail {

using OpenSoundFilesFn = std::unique_ptr<audio::SoundFiles> (*)(const std::filesystem::path& game_root,
                                                                const std::filesystem::path& state_root);
using ResolveWorldAcousticsArchiveFn = std::filesystem::path (*)(const std::filesystem::path& game_root,
                                                                 const std::filesystem::path& world_dir,
                                                                 const std::filesystem::path& rally_package,
                                                                 bool is_rally);

void register_title_audio_source_hooks(OpenSoundFilesFn open_sf, ResolveWorldAcousticsArchiveFn resolve_acoustics);
std::unique_ptr<audio::SoundFiles> open_registered_sound_files(const std::filesystem::path& game_root,
                                                               const std::filesystem::path& state_root);
std::filesystem::path resolve_registered_world_acoustics_archive(const std::filesystem::path& game_root,
                                                                 const std::filesystem::path& world_dir,
                                                                 const std::filesystem::path& rally_package,
                                                                 bool is_rally);

struct RadioLogoCycleState {
  bool active = false;
  std::chrono::steady_clock::time_point t0{};
  std::vector<int> stations;
};

std::mutex& logo_cycle_mutex();
std::map<const AudioHost*, RadioLogoCycleState>& logo_cycles();
std::vector<uint32_t> placed_ambience_events(const audio::WorldAcousticsData& d);

}  // namespace carview::detail
