// VFS content mounting, Disc 2 STFS/unpacked package support, title detection,
// and dynamic track bin.zip audio mounting for shift_forzatech_audio.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "shift/forzatech_audio_api.h"
#include "shift/vfs/vfs.h"

namespace shift::forzatech_audio {

// Mounts base disc (directory or ISO), title update, Disc 2 (raw STFS or unpacked
// Marketplace packages), DLC, user mods, and base audio archives into `vfs`.
bool mount_audio_vfs(shift::vfs::VirtualFileSystem& vfs, const ShiftAudioMountDesc& desc, std::string& err);

// Mounts a track's bin.zip archive (if present in `vfs`) under media/audio/ambience
// and media/audio/tracks/<track> so track-local ambience FEV/FSB banks resolve via VFS.
bool mount_track_audio_zip(shift::vfs::VirtualFileSystem& vfs, std::string_view world_name, int32_t sub_priority);

// Resolves canonical lowercase game_id ("fh1", "fh2", "fm3", "fm4") from title_id,
// explicit game_id string, world_name, or mounted VFS probes.
std::string resolve_audio_game_id(const shift::vfs::VirtualFileSystem& vfs, const ShiftAudioMountDesc& desc);

}  // namespace shift::forzatech_audio
