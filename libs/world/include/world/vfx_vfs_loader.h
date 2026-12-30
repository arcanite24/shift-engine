// 100% VFS-backed particle library loader & multi-format image decoder (XDS / DDS / TGA)
// for FH1 (base + TU4), FH2 (ISO + TU2), and FM3 (loose media/effects/*).
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "fh1data/xds.h"

namespace shift::vfs {
class VirtualFileSystem;
}

namespace world {

class ParticleLibrary;

// Decodes retail particle/skidmark image bytes into RGBA8. Supports Xbox 360 `.xds`,
// PC `.dds` (DXT1/DXT3/DXT5 and uncompressed 24/32-bit), and `.tga` (uncompressed/RLE
// 8/24/32-bit). Uses magic bytes first, then `hint_name` extension.
bool decode_image_bytes_to_rgba(std::span<const uint8_t> bytes, std::string_view hint_name, fh1::RgbaImage& out);

// Loads particle effects, texture index, Ribbon_00 SmashableEffects/ParticleEmitters XMLs,
// and BackfireTimerConfig.xml strictly through `vfs` (zero host-FS paths).
// Reads `media/effects.zip` when present (FH1/FH2), then overlays loose `media/effects/*`
// files (TU4 overrides & FM3 loose XML/TGA/DDS assets).
bool load_particle_library_from_vfs(ParticleLibrary& lib, const shift::vfs::VirtualFileSystem& vfs,
                                    std::string_view world_name, std::string_view default_world,
                                    std::string* error = nullptr);

// Refreshes per-world rally flag and Ribbon_00 SmashableEffects/ParticleEmitters XMLs on an
// already-loaded session ParticleLibrary without re-reading media/effects.zip or rebuilding atlases.
void refresh_particle_library_world_from_vfs(ParticleLibrary& lib, const shift::vfs::VirtualFileSystem& vfs,
                                             std::string_view world_name, std::string_view default_world);

// Parses FM3 classic Media/Effects/particles.xml (<particles><glass>/<smoke>/<spark>)
// into named `fm3_*` ParticleEffectDef entries with 2x2 smoke.dds UV quadrants.
bool parse_fm3_classic_particles_xml(std::string_view xml, ParticleLibrary& lib);

// Internal hooks called by ParticleLibrary::~ParticleLibrary / load / decode_texture.
bool try_decode_vfs_particle_texture(const ParticleLibrary* lib, std::string_view key, fh1::RgbaImage& out);
void clear_vfs_particle_source(const ParticleLibrary* lib);

}  // namespace world
