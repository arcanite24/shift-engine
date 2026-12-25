// VFS-backed LiveryLibrary & per-car LiveryMasks loader (works across folders, XISO, and STFS).
#include "cars/livery.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "cars/bake.h"
#include "cars/util.h"
#include "fh1data/carbin.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace cars {
namespace {

using shift::core::iends_with_ascii;
using shift::core::lower_ascii;

void push_tga_mask(const std::string& plane_stem, const std::vector<uint8_t>& bytes, LiveryMaskSet& out) {
  uint32_t w = 0, h = 0;
  std::vector<uint8_t> rgba;
  if (!decode_tga(bytes, w, h, rgba, nullptr) || w == 0 || h == 0) return;
  LiveryPlaneMask m;
  m.plane_name = lower_ascii(plane_stem);
  m.width = w;
  m.height = h;
  m.alpha.resize(size_t(w) * h);
  for (size_t i = 0; i < m.alpha.size(); ++i) m.alpha[i] = rgba[4u * i + 3u];
  out.planes.push_back(std::move(m));
}

std::string stem_of(std::string_view p) {
  const size_t sl = p.find_last_of("/\\");
  std::string_view fn = (sl == std::string_view::npos) ? p : p.substr(sl + 1u);
  const size_t dot = fn.rfind('.');
  if (dot != std::string_view::npos) fn = fn.substr(0, dot);
  return std::string(fn);
}

void classify_livery_member(const std::string& name, std::vector<std::string>& vinyls,
                            std::vector<std::string>& decals) {
  const std::string ln = lower_ascii(name);
  if (ln.rfind("vinyls/", 0) == 0 && iends_with_ascii(ln, ".carbin")) {
    vinyls.push_back(name);
  } else if (ln.rfind("decals/", 0) == 0 && iends_with_ascii(ln, ".carbin")) {
    decals.push_back(name);
  }
}

}  // namespace

LiveryLibrary::LiveryLibrary() = default;
LiveryLibrary::~LiveryLibrary() = default;

bool LiveryLibrary::open(const std::filesystem::path& livery_zip, std::string* error) {
  archive_.reset();
  vfs_archive_.reset();
  vinyls_.clear();
  decals_.clear();
  cache_.clear();
  archive_ = fh1::Archive::open(livery_zip, error);
  if (!archive_) return false;
  for (const auto& m : archive_->members()) classify_livery_member(m.name, vinyls_, decals_);
  std::sort(vinyls_.begin(), vinyls_.end());
  std::sort(decals_.begin(), decals_.end());
  return !vinyls_.empty() || !decals_.empty();
}

bool LiveryLibrary::open_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                  std::string* error) {
  archive_.reset();
  vfs_archive_.reset();
  vinyls_.clear();
  decals_.clear();
  cache_.clear();
  auto sz = std::make_unique<shift::vfs::StreamingZipArchive>();
  if (!sz->open(vfs, vpath, error)) return false;
  for (const auto& name : sz->list_members()) classify_livery_member(name, vinyls_, decals_);
  std::sort(vinyls_.begin(), vinyls_.end());
  std::sort(decals_.begin(), decals_.end());
  vfs_archive_ = std::move(sz);
  return !vinyls_.empty() || !decals_.empty();
}

const VinylMesh* LiveryLibrary::load_shape(const std::string& member_path, std::string* error) {
  if (auto it = cache_.find(member_path); it != cache_.end()) return &it->second;
  std::vector<uint8_t> raw;
  if (vfs_archive_) {
    if (!vfs_archive_->read_member(member_path, raw, error)) return nullptr;
  } else if (archive_) {
    auto r = archive_->read(member_path);
    if (!r.ok()) {
      if (error) *error = member_path + ": " + r.error;
      return nullptr;
    }
    raw = std::move(r.data);
  } else {
    if (error) *error = "Livery.zip not open";
    return nullptr;
  }
  VinylMesh mesh;
  if (!parse_vinyl_carbin(raw, mesh, error)) return nullptr;
  auto [ins, _] = cache_.emplace(member_path, std::move(mesh));
  return &ins->second;
}

bool load_livery_masks_for_car_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const std::string& car_media,
                                        LiveryMaskSet& out, std::string* error) {
  out.planes.clear();
  if (car_media.empty()) return false;
  const std::string car_lo = lower_ascii(car_media);
  const std::string loose_prefix = "media/cars/" + car_lo + "/liverymasks";
  for (const auto& vp : vfs.list_files(loose_prefix)) {
    if (!iends_with_ascii(vp, ".tga")) continue;
    std::vector<uint8_t> bytes;
    if (vfs.read_file(vp, bytes, nullptr) && !bytes.empty()) push_tga_mask(stem_of(vp), bytes, out);
  }
  if (!out.planes.empty()) return true;

  const std::string zip_cands[2] = {
      "media/cars/" + car_lo + ".zip",
      "media/cars/" + car_lo + "/" + car_lo + ".zip",
  };
  for (const auto& zp : zip_cands) {
    if (!vfs.exists(zp)) continue;
    shift::vfs::StreamingZipArchive sz;
    if (!sz.open(vfs, zp, nullptr)) continue;
    for (const auto& m : sz.list_members_with_suffix(".tga")) {
      const std::string ml = lower_ascii(m);
      if (ml.find("liverymasks/") == std::string::npos && ml.find("liverymasks\\") == std::string::npos) continue;
      std::vector<uint8_t> bytes;
      if (sz.read_member(m, bytes, nullptr) && !bytes.empty()) push_tga_mask(stem_of(m), bytes, out);
    }
    if (!out.planes.empty()) return true;
  }
  if (error) *error = "LiveryMasks not found in VFS for " + car_media;
  return false;
}

namespace {

std::string lamp_base_lower(std::string_view p) {
  const std::string lo = lower_ascii(p);
  const size_t sl = lo.find_last_of("/\\");
  return (sl == std::string::npos) ? lo : lo.substr(sl + 1u);
}

bool is_primary_lamp_carbin(const std::string& ml, const std::string& base) {
  return iends_with_ascii(ml, ".carbin") && base.rfind("stripped_", 0) != 0 &&
         ml.find("_cockpit") == std::string::npos && ml.find("_lod0") == std::string::npos &&
         ml.find("_damage") == std::string::npos;
}

void ingest_lamp_bytes(const std::string& ml, const std::string& base, const std::vector<uint8_t>& data,
                       std::vector<fh1::CarbinLampPoint>& pts, std::string& shader_xml, bool fallback_pass) {
  if (data.empty()) return;
  if (!fallback_pass && base == "shadersettings.xml" && shader_xml.empty()) {
    shader_xml.assign(reinterpret_cast<const char*>(data.data()), data.size());
    return;
  }
  if (!pts.empty()) return;
  if (fallback_pass ? iends_with_ascii(ml, ".carbin") : is_primary_lamp_carbin(ml, base)) {
    auto parsed = fh1::parse_carbin_lamp_points(data);
    if (!parsed.empty()) pts = std::move(parsed);
  }
}

}  // namespace

bool load_car_lamps_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const std::string& car_media,
                             std::vector<fh1::CarbinLampPoint>& out_pts, std::string& out_shader_xml) {
  out_pts.clear();
  out_shader_xml.clear();
  if (car_media.empty()) return false;
  const std::string car_lo = lower_ascii(car_media);
  std::string base_lo = car_lo;
  if (iends_with_ascii(base_lo, "_slod") && base_lo.size() > 5u) base_lo.resize(base_lo.size() - 5u);

  const auto loose = vfs.list_files("media/cars/" + base_lo);
  if (!loose.empty()) {
    for (int pass = 0; pass < 2; ++pass) {
      for (const auto& vp : loose) {
        const std::string ml = lower_ascii(vp);
        const std::string base = lamp_base_lower(ml);
        if (pass == 0 && base != "shadersettings.xml" && !is_primary_lamp_carbin(ml, base)) continue;
        if (pass == 1 && (!out_pts.empty() || !iends_with_ascii(ml, ".carbin"))) continue;
        std::vector<uint8_t> data;
        if (vfs.read_file(vp, data, nullptr)) ingest_lamp_bytes(ml, base, data, out_pts, out_shader_xml, pass == 1);
      }
      if (!out_pts.empty()) break;
    }
    if (!out_pts.empty() || !out_shader_xml.empty()) return true;
  }

  const std::string zip_cands[4] = {
      "media/cars/" + car_lo + ".zip",
      "media/cars/" + base_lo + ".zip",
      "media/cars/" + base_lo + "/" + base_lo + ".zip",
      "cars/" + base_lo + ".zip",
  };
  for (const auto& zp : zip_cands) {
    if (!vfs.exists(zp)) continue;
    shift::vfs::StreamingZipArchive sz;
    if (!sz.open(vfs, zp, nullptr)) continue;
    const auto members = sz.list_members();
    for (int pass = 0; pass < 2; ++pass) {
      for (const auto& m : members) {
        const std::string ml = lower_ascii(m);
        const std::string base = lamp_base_lower(ml);
        if (pass == 0 && base != "shadersettings.xml" && !is_primary_lamp_carbin(ml, base)) continue;
        if (pass == 1 && (!out_pts.empty() || !iends_with_ascii(ml, ".carbin"))) continue;
        std::vector<uint8_t> data;
        if (sz.read_member(m, data, nullptr)) ingest_lamp_bytes(ml, base, data, out_pts, out_shader_xml, pass == 1);
      }
      if (!out_pts.empty()) break;
    }
    if (!out_pts.empty() || !out_shader_xml.empty()) return true;
  }
  return false;
}

}  // namespace cars
