// Title-agnostic VirtualFileSystem cutscene loader parameterized by world key
// (e.g. "Colorado", "Anthem", or circuit track sets) without hardcoded disc paths.
#pragma once

#include <string>
#include <string_view>

#include "cutscene/cutscene.h"

namespace shift::vfs {
class VirtualFileSystem;
}

namespace cutscene {

std::string freeroam_cutscenes_member(std::string_view world_key);
std::string race_cutscenes_member(std::string_view world_key);
std::string track_cutscenes_member_for_world(std::string_view world_key, std::string_view dev_name);

// Appends cutscenes from a loose VFS path ("media/gamemodes/<member>") or from
// inside "media/gamemodes.zip" mounted in `vfs`.
bool load_cutscene_member_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view member, Library& out,
                                   std::string* error = nullptr);

bool load_freeroam_cutscenes_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view world_key,
                                      Library& out, std::string* error = nullptr);

bool load_race_cutscenes_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view world_key,
                                  std::string_view dev_name, Library& out, std::string* error = nullptr);

}  // namespace cutscene
