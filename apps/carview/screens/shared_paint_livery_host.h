// Title-agnostic Paint & Livery controller supporting 7 paint regions (Body, Hood,
// Wing, Mirrors, Rims, Calipers, WindowTint), OEM Combo_Colors, List_SpecialColors,
// VFS Livery.zip vector vinyls, LiveryMasks clipping, undo, and .liv persistence.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "cars/livery.h"
#include "cars/shader_settings.h"
#include "shift/catalog/racing_catalog.h"

namespace shift::vfs {
class VirtualFileSystem;
}

namespace carview {

class VfsLiveryAssets;
class VfsWorkshopContext;

enum class SharedPaintRegion : uint8_t {
  kBody = 0,
  kHood = 1,
  kWing = 2,
  kMirrors = 3,
  kRims = 4,
  kCalipers = 5,
  kWindowTint = 6,
  kCount = 7,
};

const char* shared_paint_region_name(SharedPaintRegion region);

class SharedPaintLiveryHost {
 public:
  void bind(const VfsWorkshopContext* ctx, VfsLiveryAssets* assets, const shift::catalog::IRacingCatalog* catalog,
            int64_t car_id, std::string_view car_media, const shift::vfs::VirtualFileSystem* vfs = nullptr);

  const std::vector<shift::catalog::CatalogPaintSwatch>& oem_paints() const { return oem_paints_; }
  const std::vector<cars::SpecialColorRow>& special_colors() const;
  const cars::LiveryDocument& document() const { return doc_; }
  cars::LiveryDocument& document_mut() { return doc_; }
  const cars::CarPaintSpec& paint_spec() const { return doc_.paint; }
  const cars::LiveryMaskSet& car_masks() const { return car_masks_; }

  void apply_oem_paint(size_t oem_index);
  void apply_special_color(size_t special_index);
  void set_region_color(SharedPaintRegion region, std::array<float, 3> rgb, cars::PaintFinish finish);
  void set_window_tint(float tint_01);
  void reset_paint();

  // Vinyl layer stack editing with undo history.
  size_t add_vinyl_layer(const cars::VinylLayer& layer);
  bool remove_vinyl_layer(size_t index);
  bool move_vinyl_layer(size_t from, size_t to);
  bool mirror_layer_to_opposite_side(size_t index);
  bool undo();
  bool can_undo() const { return !undo_stack_.empty(); }

  // Composites the current LiveryDocument (both disc .carbin & built-in shapes) into RGBA8.
  bool composite_rgba(const shift::vfs::VirtualFileSystem& vfs, const std::vector<cars::bake::LiveryPlane>* planes,
                      std::vector<uint8_t>& out_rgba, uint32_t size = 1024u) const;

  bool save_livery(const std::filesystem::path& path, std::string* error = nullptr) const;
  bool load_livery(const std::filesystem::path& path, std::string* error = nullptr);

 private:
  void push_undo();

  const VfsWorkshopContext* ctx_ = nullptr;
  VfsLiveryAssets* assets_ = nullptr;
  std::vector<shift::catalog::CatalogPaintSwatch> oem_paints_;
  cars::LiveryDocument doc_{};
  cars::LiveryMaskSet car_masks_{};
  std::vector<cars::LiveryDocument> undo_stack_;
};

}  // namespace carview
