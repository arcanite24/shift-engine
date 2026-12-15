#include "screens/shared_paint_livery_host.h"

#include <algorithm>

#include "runtime/vfs_livery_assets.h"
#include "runtime/vfs_workshop_context.h"

namespace carview {
namespace {

uint32_t u32_from_rgb(const std::array<float, 3>& rgb) {
  const uint32_t r = uint32_t(std::clamp(rgb[0], 0.0f, 1.0f) * 255.0f + 0.5f);
  const uint32_t g = uint32_t(std::clamp(rgb[1], 0.0f, 1.0f) * 255.0f + 0.5f);
  const uint32_t b = uint32_t(std::clamp(rgb[2], 0.0f, 1.0f) * 255.0f + 0.5f);
  return (r << 16) | (g << 8) | b;
}

}  // namespace

const char* shared_paint_region_name(SharedPaintRegion region) {
  switch (region) {
    case SharedPaintRegion::kBody:
      return "Body";
    case SharedPaintRegion::kHood:
      return "Hood";
    case SharedPaintRegion::kWing:
      return "Wing";
    case SharedPaintRegion::kMirrors:
      return "Mirrors";
    case SharedPaintRegion::kRims:
      return "Rims";
    case SharedPaintRegion::kCalipers:
      return "Brake Calipers";
    case SharedPaintRegion::kWindowTint:
      return "Window Tint";
    default:
      return "Body";
  }
}

void SharedPaintLiveryHost::bind(const VfsWorkshopContext* ctx, VfsLiveryAssets* assets,
                                 const shift::catalog::IRacingCatalog* catalog, int64_t car_id,
                                 std::string_view car_media, const shift::vfs::VirtualFileSystem* vfs) {
  ctx_ = ctx;
  assets_ = assets;
  oem_paints_.clear();
  car_masks_.planes.clear();
  undo_stack_.clear();
  doc_ = {};
  doc_.car_id = car_id;
  if (catalog && car_id > 0) oem_paints_ = catalog->query_car_oem_paints(car_id);
  if (vfs && !car_media.empty()) (void)VfsLiveryAssets::load_car_masks_from_vfs(*vfs, car_media, car_masks_, nullptr);
}

const std::vector<cars::SpecialColorRow>& SharedPaintLiveryHost::special_colors() const {
  static const std::vector<cars::SpecialColorRow> kEmpty;
  return ctx_ ? ctx_->special_colors() : kEmpty;
}

void SharedPaintLiveryHost::push_undo() {
  if (undo_stack_.size() >= 32u) undo_stack_.erase(undo_stack_.begin());
  undo_stack_.push_back(doc_);
}

void SharedPaintLiveryHost::apply_oem_paint(size_t oem_index) {
  if (oem_index >= oem_paints_.size()) return;
  push_undo();
  const auto& p = oem_paints_[oem_index];
  doc_.paint.body.active = true;
  doc_.paint.body.rgb = u32_from_rgb(p.rgb);
  doc_.paint.body.finish = p.metallic ? cars::PaintFinish::kMetallic : cars::PaintFinish::kNormal;
}

void SharedPaintLiveryHost::apply_special_color(size_t special_index) {
  const auto& rows = special_colors();
  if (special_index >= rows.size()) return;
  push_undo();
  const auto& row = rows[special_index];
  doc_.paint.body.active = true;
  doc_.paint.body.rgb = row.pri_rgb;
  doc_.paint.body.sec_rgb = row.sec_valid ? row.sec_rgb : row.pri_rgb;
  doc_.paint.body.finish =
      static_cast<cars::PaintFinish>(std::clamp(row.finish, 0, int(cars::PaintFinish::kCount) - 1));
  doc_.paint.body.two_tone_scale = row.two_tone_scale;
  doc_.paint.body.two_tone_bias = row.two_tone_bias;
  doc_.paint.body.two_tone_power = row.two_tone_power;
}

void SharedPaintLiveryHost::set_region_color(SharedPaintRegion region, std::array<float, 3> rgb,
                                             cars::PaintFinish finish) {
  push_undo();
  const uint32_t packed = u32_from_rgb(rgb);
  auto apply_region = [packed, finish](cars::PaintRegionSpec& dst) {
    dst.active = true;
    dst.rgb = packed;
    dst.finish = finish;
  };
  switch (region) {
    case SharedPaintRegion::kBody:
      apply_region(doc_.paint.body);
      break;
    case SharedPaintRegion::kHood:
      apply_region(doc_.paint.hood);
      break;
    case SharedPaintRegion::kWing:
      apply_region(doc_.paint.wing);
      break;
    case SharedPaintRegion::kMirrors:
      apply_region(doc_.paint.mirrors);
      break;
    case SharedPaintRegion::kRims:
      apply_region(doc_.paint.rims);
      break;
    case SharedPaintRegion::kCalipers:
      apply_region(doc_.paint.calipers);
      break;
    case SharedPaintRegion::kWindowTint:
      doc_.paint.window_tint = std::clamp((rgb[0] + rgb[1] + rgb[2]) / 3.0f, 0.0f, 1.0f);
      break;
    default:
      break;
  }
}

void SharedPaintLiveryHost::set_window_tint(float tint_01) {
  push_undo();
  doc_.paint.window_tint = std::clamp(tint_01, 0.0f, 1.0f);
}

void SharedPaintLiveryHost::reset_paint() {
  push_undo();
  doc_.paint = {};
}

size_t SharedPaintLiveryHost::add_vinyl_layer(const cars::VinylLayer& layer) {
  push_undo();
  doc_.layers.push_back(layer);
  return doc_.layers.size() - 1u;
}

bool SharedPaintLiveryHost::remove_vinyl_layer(size_t index) {
  if (index >= doc_.layers.size()) return false;
  push_undo();
  doc_.layers.erase(doc_.layers.begin() + ptrdiff_t(index));
  return true;
}

bool SharedPaintLiveryHost::move_vinyl_layer(size_t from, size_t to) {
  if (from >= doc_.layers.size() || to >= doc_.layers.size() || from == to) return false;
  push_undo();
  cars::VinylLayer item = std::move(doc_.layers[from]);
  doc_.layers.erase(doc_.layers.begin() + ptrdiff_t(from));
  doc_.layers.insert(doc_.layers.begin() + ptrdiff_t(to), std::move(item));
  return true;
}

bool SharedPaintLiveryHost::mirror_layer_to_opposite_side(size_t index) {
  if (index >= doc_.layers.size()) return false;
  const auto& src = doc_.layers[index];
  if (src.plane != cars::LiveryPlaneKind::kLeft && src.plane != cars::LiveryPlaneKind::kRight) return false;
  push_undo();
  cars::VinylLayer mirrored = src;
  mirrored.plane =
      (src.plane == cars::LiveryPlaneKind::kLeft) ? cars::LiveryPlaneKind::kRight : cars::LiveryPlaneKind::kLeft;
  mirrored.x = 1.0f - src.x;
  mirrored.flip_x = !src.flip_x;
  mirrored.rot_deg = -src.rot_deg;
  doc_.layers.push_back(std::move(mirrored));
  return true;
}

bool SharedPaintLiveryHost::undo() {
  if (undo_stack_.empty()) return false;
  doc_ = std::move(undo_stack_.back());
  undo_stack_.pop_back();
  return true;
}

bool SharedPaintLiveryHost::composite_rgba(const shift::vfs::VirtualFileSystem& vfs,
                                           const std::vector<cars::bake::LiveryPlane>* planes,
                                           std::vector<uint8_t>& out_rgba, uint32_t size) const {
  if (assets_) return assets_->composite(vfs, doc_, planes, car_masks_.empty() ? nullptr : &car_masks_, out_rgba, size);
  return cars::composite_livery(doc_, nullptr, planes, out_rgba, size, car_masks_.empty() ? nullptr : &car_masks_);
}

bool SharedPaintLiveryHost::save_livery(const std::filesystem::path& path, std::string* error) const {
  return cars::save_livery_file(path, doc_, error);
}

bool SharedPaintLiveryHost::load_livery(const std::filesystem::path& path, std::string* error) {
  cars::LiveryDocument loaded{};
  if (!cars::load_livery_file(path, loaded, error)) return false;
  push_undo();
  doc_ = std::move(loaded);
  return true;
}

}  // namespace carview
