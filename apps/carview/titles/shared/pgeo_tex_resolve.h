// Retail texture key selection and off-thread decoding for kind-4 animated `.pgeo`
// props (both `animatedobjects.zip` `.xds` textures and Colorado world-PVS `.bix`/`.bin`
// textures referenced by the `OEGP + 0x40` table, e.g. fairground attractions).
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "cars/bake.h"
#include "world/world_anim.h"

namespace shift::vfs {
class VirtualFileSystem;
}

namespace carview::pgeo_tex_resolve {

// Registers the active VFS and world name for zero-host-FS `.pgeo` texture decoding
// (`media/animatedobjects.zip` `.xds` and `media/tracks/<world>/bin.zip` `.bix`/`.bin`).
void set_vfs(const shift::vfs::VirtualFileSystem* vfs, std::string_view world_name);
bool has_vfs();

// Returns the deterministic cache/decode key for `sm`, or empty when the submesh
// carries no retail texture reference. Never invents heuristic filenames.
std::string select_texture_key(const world::AnimatedPgeoInstance& inst, const world::AnimatedPgeoSubmesh& sm);

// Decodes a retail `.pgeo` texture off-thread into `out` (native BC1..BC5/RGBA8
// mip chain for `world_pvs:<rec_id>`, or decoded RGBA8 mip0 for `animatedobjects.zip` `.xds`).
bool decode_texture(const std::filesystem::path& game_root, const std::string& key, cars::bake::Texture& out);

}  // namespace carview::pgeo_tex_resolve
