// VFS-backed ForzaTech .carbin + .xds -> cars::bake::Bake builder and procedural car fallback
// for loading any title's cars directly into the unified Showroom renderer.
#pragma once

#include <array>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "cars/bake_format.h"
#include "cars/shader_settings.h"
#include "render/car_driver_attribs.h"
#include "render/scene_types.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/vfs/vfs.h"

namespace carview {

class SceneHost;
class Showroom;
struct ShowroomOptions;

struct VfsCarPaint {
  cars::ShaderSettingsSet settings;
  cars::CarShaderOverrides overrides;
  CarDriverAttribs driver_attribs;
  bool has_rear_wing_anim = false;
  bool has_headlight_anim = false;
  bool has_engine_vent_anim = false;
};

void append_vfs_oem_colours(std::span<const shift::catalog::CatalogPaintSwatch> swatches,
                            const cars::bake::Colour& atlas, std::vector<cars::bake::Colour>& colours,
                            const std::set<std::string>* available_textures = nullptr);
void add_vfs_color_override(VfsCarPaint& paint, std::span<const cars::bake::Colour> colours, int sequence,
                            std::string_view xml);
size_t vfs_oem_colour_index(const cars::bake::CarInfo& car, const std::array<float, 3>& rgb, int8_t prefer_stripe = -1,
                            const std::array<float, 3>* stripe_rgb = nullptr, uint8_t oem_color_seq = 0u);
std::array<float, 3> vfs_oem_linear_rgb(const cars::bake::Colour& colour);
void apply_vfs_body_paint(Showroom& showroom, const std::array<float, 3>& rgb, cars::PaintFinish finish,
                          int8_t prefer_stripe = -1, const std::array<float, 3>* stripe_rgb = nullptr,
                          uint8_t oem_color_seq = 0u);

void store_vfs_car_paint(const SceneHost* host, size_t asset, VfsCarPaint paint);
void clear_vfs_car_paint(const SceneHost* host);

// The synchronous Showroom load borrows the asset's settings for these options.
class VfsCarPaintScope {
 public:
  VfsCarPaintScope(const ShowroomOptions& options, const SceneHost* host, size_t asset);
  VfsCarPaintScope(const ShowroomOptions& options, std::shared_ptr<const VfsCarPaint> paint);
  VfsCarPaintScope(const VfsCarPaintScope&) = delete;
  VfsCarPaintScope& operator=(const VfsCarPaintScope&) = delete;
  ~VfsCarPaintScope();
  static const VfsCarPaint* get(const ShowroomOptions& options);

 private:
  static thread_local const VfsCarPaintScope* active_;
  const VfsCarPaintScope* previous_;
  const ShowroomOptions& options_;
  std::shared_ptr<const VfsCarPaint> paint_;
};

struct VfsCarBakeBundle {
  cars::bake::Bake car;
  cars::bake::Bake wheel;
  cars::bake::Bake tyre;
  cars::bake::Bake tyre_textures;
  cars::bake::Bake shared;
  VfsCarPaint paint;
  LoadedCarStats stats;
  float body_lift_y = 0.0f;
  std::array<float, 3> half_extents{0.95f, 0.68f, 2.25f};
};

// Loads a ForzaTech car (.zip or loose directory under media/cars/) plus wheel, tyre,
// and Shared.zip textures directly from `vfs` into a Showroom-ready Bake bundle.
// Set `include_cockpit = false` for non-player AI/traffic cars to skip inflating *_cockpit.carbin.
bool build_car_bake_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const shift::catalog::IRacingCatalog& catalog,
                             std::string_view requested_car, std::string_view default_car, bool prefer_slod,
                             VfsCarBakeBundle& out, std::string& error, bool include_cockpit = true);

// Builds a procedural GT race-car Bake bundle (body + 4 wheels + 4 brake rotors)
// for non-ForzaTech cartridges (e.g. demo_arcade) with zero external car archives.
bool build_procedural_car_bake(std::string_view media_name, const std::array<float, 3>& paint_rgb,
                               VfsCarBakeBundle& out, std::string& error);

}  // namespace carview
