// Persistent binary .rep replay export/import bridging MultiGameReplayDirector
// with libs/drive/src/replay.cpp (magic "SHFTREPL", CRC32 verified).
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "runtime/replay_rewind.h"

namespace carview {

bool export_session_replay_rep(const MultiGameReplayDirector& dir, const std::filesystem::path& out_path,
                               std::string_view event_name, std::string_view car_media, std::string* error = nullptr);

bool export_session_replay_auto(const MultiGameReplayDirector& dir, const std::filesystem::path& replays_dir,
                                std::string_view event_name, std::string_view car_media,
                                std::filesystem::path& out_path, std::string* error = nullptr);

bool import_session_replay_rep(const std::filesystem::path& in_path, MultiGameReplayDirector& out_dir,
                               std::string* out_event_name = nullptr, std::string* error = nullptr);

}  // namespace carview
