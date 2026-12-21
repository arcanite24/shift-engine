// FH1 media/physics.zip/surfaceTypes.xml (+ TU4 overlay) loader for faithful wheel VFX & sparks.
#include "forzatech_vfx_surface.h"

#include <algorithm>
#include <string>

#include "fh1data/archive.h"
#include "shift/core/string_utils.h"

namespace shift::forzatech_render {
namespace {

bool read_surface_xml_from_zip(const std::filesystem::path& zip_path, std::string& out_xml) {
  std::error_code ec;
  if (!std::filesystem::exists(zip_path, ec)) return false;
  auto ar = fh1::Archive::open(zip_path, nullptr);
  if (!ar) return false;
  for (const auto& m : ar->members()) {
    const std::string low = shift::core::lower_ascii(m.name);
    if (low == "surfacetypes.xml" || low.ends_with("/surfacetypes.xml") || low.ends_with("\\surfacetypes.xml")) {
      const auto res = ar->read(m);
      if (res.ok() && !res.data.empty()) {
        out_xml.assign(reinterpret_cast<const char*>(res.data.data()), res.data.size());
        return true;
      }
    }
  }
  return false;
}

std::filesystem::path find_tu4_overlay_zip(const std::filesystem::path& media_dir,
                                           const std::filesystem::path& world_dir) {
  std::error_code ec;
  const std::filesystem::path candidates[] = {
      media_dir / "media.zip",
      media_dir.parent_path() / "media.zip",
      world_dir.empty() ? std::filesystem::path{} : world_dir.parent_path().parent_path() / "media.zip",
  };
  for (const auto& p : candidates) {
    if (!p.empty() && std::filesystem::exists(p, ec)) return p;
  }
  return {};
}

}  // namespace

void ForzaTechSurfaceVfxTable::load(const std::filesystem::path& media_dir, const std::filesystem::path& world_dir) {
  surfaces_.clear();
  if (media_dir.empty()) return;
  std::string xml;
  if (read_surface_xml_from_zip(media_dir / "physics.zip", xml)) {
    (void)fh1::parse_surface_types(xml, surfaces_, nullptr);
  }
  if (const auto tu4 = find_tu4_overlay_zip(media_dir, world_dir); !tu4.empty()) {
    std::string ov_xml;
    if (read_surface_xml_from_zip(tu4, ov_xml)) {
      if (surfaces_.empty()) {
        (void)fh1::parse_surface_types(ov_xml, surfaces_, nullptr);
      } else {
        (void)fh1::overlay_surface_types(ov_xml, surfaces_, nullptr);
      }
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

  // Fallback for non-FH1 titles (FM3/FH2) without media/physics.zip/surfaceTypes.xml.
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
