// VFS-backed media/physics.zip/surfaceTypes.xml (+ TU overlay) loader for faithful wheel VFX & sparks.
#include "forzatech_vfx_surface.h"

#include <string>
#include <vector>

#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace shift::forzatech_render {
namespace {

bool read_surface_xml_from_vfs_zip(const shift::vfs::VirtualFileSystem& vfs, std::string_view zip_vpath,
                                   std::string& out_xml) {
  if (!vfs.exists(zip_vpath)) return false;
  shift::vfs::StreamingZipArchive sz;
  if (!sz.open(vfs, zip_vpath, nullptr)) return false;
  for (const auto& name : sz.list_members_with_suffix(".xml")) {
    const std::string low = shift::core::lower_ascii(name);
    if (low == "surfacetypes.xml" || low.ends_with("/surfacetypes.xml") || low.ends_with("\\surfacetypes.xml")) {
      std::vector<uint8_t> data;
      if (sz.read_member(name, data, nullptr) && !data.empty()) {
        out_xml.assign(reinterpret_cast<const char*>(data.data()), data.size());
        return true;
      }
    }
  }
  return false;
}

bool read_loose_surface_xml(const shift::vfs::VirtualFileSystem& vfs, std::string& out_xml) {
  static constexpr const char* kLoose[] = {
      "media/surfacetypes.xml",
      "media/physics/surfacetypes.xml",
      "surfacetypes.xml",
  };
  std::vector<uint8_t> data;
  for (const char* vp : kLoose) {
    if (vfs.read_file(vp, data, nullptr) && !data.empty()) {
      out_xml.assign(reinterpret_cast<const char*>(data.data()), data.size());
      return true;
    }
  }
  return false;
}

}  // namespace

void ForzaTechSurfaceVfxTable::load(const shift::vfs::VirtualFileSystem& vfs) {
  surfaces_.clear();
  std::string xml;
  if (read_surface_xml_from_vfs_zip(vfs, "media/physics.zip", xml) || read_loose_surface_xml(vfs, xml)) {
    (void)fh1::parse_surface_types(xml, surfaces_, nullptr);
  }
  std::string ov_xml;
  if (read_surface_xml_from_vfs_zip(vfs, "media/media.zip", ov_xml) ||
      read_surface_xml_from_vfs_zip(vfs, "media.zip", ov_xml)) {
    if (surfaces_.empty()) {
      (void)fh1::parse_surface_types(ov_xml, surfaces_, nullptr);
    } else {
      (void)fh1::overlay_surface_types(ov_xml, surfaces_, nullptr);
    }
  }
}

bool ForzaTechSurfaceVfxTable::should_spark(int32_t surface_index) const {
  if (surface_index >= 0 && static_cast<size_t>(surface_index) < surfaces_.size() &&
      surfaces_[static_cast<size_t>(surface_index)].defined) {
    return surfaces_[static_cast<size_t>(surface_index)].should_spark;
  }
  return true;
}

void ForzaTechSurfaceVfxTable::fill_wheel_surface_vfx(uint8_t surface_index, const drive::SurfacePhysicsTable& fallback,
                                                      fh1::SurfaceType& out, bool& out_offroad) const {
  if (static_cast<size_t>(surface_index) < surfaces_.size() && surfaces_[surface_index].defined) {
    out = surfaces_[surface_index];
    out_offroad = (out.skid_texture_index != 0) || (out.dust_weight > 0.25f) || (out.dirt_weight > 0.25f) ||
                  (out.grass_weight > 0.25f) || (out.gravel_weight > 0.25f);
    return;
  }

  const drive::SurfacePhysicsEntry wsurf = fallback.classify_from_ground_material(surface_index, true);
  const bool paved =
      (wsurf.category == drive::SurfaceCategory::kAsphalt || wsurf.category == drive::SurfaceCategory::kConcrete ||
       wsurf.category == drive::SurfaceCategory::kCobble);
  out_offroad = !paved && (wsurf.dust_weight > 0.35f);
  out.skid_r = out_offroad ? 86u : 20u;
  out.skid_g = out_offroad ? 72u : 20u;
  out.skid_b = out_offroad ? 54u : 22u;
  out.skid_a = 215u;
  out.skid_texture_index = out_offroad ? 1 : 0;
  out.skid_min_intensity = out_offroad ? 0.12f : 0.0f;
  out.smoke_weight = out_offroad ? 0.0f : wsurf.smoke_weight;
  out.dust_weight = out_offroad ? wsurf.dust_weight : 0.0f;
  if (wsurf.category == drive::SurfaceCategory::kDirt || wsurf.category == drive::SurfaceCategory::kVineyard) {
    out.dirt_weight = 0.50f;
  } else if (wsurf.category == drive::SurfaceCategory::kGravelTrap) {
    out.gravel_weight = 0.50f;
  } else if (wsurf.category == drive::SurfaceCategory::kGrass) {
    out.grass_weight = 0.80f;
    out.leaf_weight = 0.35f;
  }
}

}  // namespace shift::forzatech_render
