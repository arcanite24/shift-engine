// Title-agnostic VFS bridge for loading Showroom carlight cookies, glow sprites,
// and per-car lamp definitions from mounted virtual filesystems (loose folders,
// ZIP archives, or disc images).
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace shift::vfs {
class VirtualFileSystem;
}

namespace fh1 {
struct RgbaImage;
}

namespace carview {

class Showroom;

// Registers the active VFS for Showroom VFX texture lookups (e.g., retail treadmark).
void set_active_vfx_vfs(const shift::vfs::VirtualFileSystem* vfs);

// Loads retail tyre treadmark texture from VFS (`media/tracks/treadmark.xds`, FM3 `media/treadmark.dds`,
// or `media/cars/shared.zip`).
bool load_retail_treadmark_from_vfs(const shift::vfs::VirtualFileSystem& vfs, fh1::RgbaImage& out);
bool load_active_vfs_treadmark(fh1::RgbaImage& out);

// Resolves a carlight `.xds` texture (e.g. "headlight_beam_dip.xds") from loose VFS paths
// or nested archives (`media/carlights.zip`, `media/ui/textures.zip`, `media/cars/shared.zip`).
bool resolve_carlight_xds_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view filename,
                                   std::vector<uint8_t>& out_bytes);

// Stages available carlight cookies + glow sprites from VFS and uploads them into Showroom.
// Falls back to Showroom's smooth radial spotlight cookie whenever an XDS is absent from VFS.
bool upload_carlights_from_vfs(Showroom& sr, const shift::vfs::VirtualFileSystem& vfs, std::string& err);

// Loads per-car `.carbin` lamp points and `ShaderSettings.xml` from VFS into Showroom.
void load_car_lamps_from_vfs(Showroom& sr, const shift::vfs::VirtualFileSystem& vfs, std::string_view car_media);

// Stages `media/cars/driver.zip` from VFS and loads driver/hands/wristband meshes + textures into Showroom.
bool load_driver_assets_from_vfs(Showroom& sr, const shift::vfs::VirtualFileSystem& vfs);

}  // namespace carview
