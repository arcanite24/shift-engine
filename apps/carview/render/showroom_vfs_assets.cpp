// Title-agnostic VFS bridge for Showroom carlight cookies, glow sprites, and car lamps.
#include "render/showroom_vfs_assets.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <utility>

#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "showroom.h"
#include "world/vfx_vfs_loader.h"

namespace carview {
namespace {

namespace fs = std::filesystem;

struct ScopedTempDir {
  fs::path root;

  explicit ScopedTempDir(std::string_view prefix) {
    static std::atomic<uint64_t> s_seq{1};
    const uint64_t tick = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    const uint64_t seq = s_seq.fetch_add(1u, std::memory_order_relaxed);
    std::error_code ec;
    fs::path base = fs::temp_directory_path(ec);
    if (ec || base.empty()) base = fs::current_path(ec);
    root = base / (std::string(prefix) + "_" + std::to_string(tick) + "_" + std::to_string(seq));
    fs::create_directories(root, ec);
  }

  ~ScopedTempDir() {
    if (!root.empty()) {
      std::error_code ec;
      fs::remove_all(root, ec);
    }
  }

  ScopedTempDir(const ScopedTempDir&) = delete;
  ScopedTempDir& operator=(const ScopedTempDir&) = delete;
};

bool write_binary_file(const fs::path& dst, const std::vector<uint8_t>& bytes) {
  std::error_code ec;
  if (dst.has_parent_path()) fs::create_directories(dst.parent_path(), ec);
  std::ofstream out(dst, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  if (!bytes.empty()) out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
  return out.good();
}

uint32_t crc32_ieee(const uint8_t* data, size_t len) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) {
    crc ^= uint32_t(data[i]);
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1u) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return ~crc;
}

void push_le16(std::vector<uint8_t>& buf, uint16_t v) {
  buf.push_back(uint8_t(v & 0xFFu));
  buf.push_back(uint8_t((v >> 8u) & 0xFFu));
}

void push_le32(std::vector<uint8_t>& buf, uint32_t v) {
  buf.push_back(uint8_t(v & 0xFFu));
  buf.push_back(uint8_t((v >> 8u) & 0xFFu));
  buf.push_back(uint8_t((v >> 16u) & 0xFFu));
  buf.push_back(uint8_t((v >> 24u) & 0xFFu));
}

bool write_store_zip(const fs::path& zip_path, const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files) {
  if (files.empty()) return false;
  struct CentralEntry {
    std::string name;
    uint32_t crc = 0;
    uint32_t size = 0;
    uint32_t offset = 0;
  };
  std::vector<uint8_t> out;
  std::vector<CentralEntry> cd;
  cd.reserve(files.size());
  for (const auto& [name, data] : files) {
    const uint32_t off = uint32_t(out.size());
    const uint32_t crc = crc32_ieee(data.data(), data.size());
    const uint32_t sz = uint32_t(data.size());
    const uint16_t nlen = uint16_t(name.size());
    push_le32(out, 0x04034B50u);
    push_le16(out, 20u);
    push_le16(out, 0u);
    push_le16(out, 0u);  // store
    push_le16(out, 0u);
    push_le16(out, 0u);
    push_le32(out, crc);
    push_le32(out, sz);
    push_le32(out, sz);
    push_le16(out, nlen);
    push_le16(out, 0u);
    out.insert(out.end(), name.begin(), name.end());
    out.insert(out.end(), data.begin(), data.end());
    cd.push_back({name, crc, sz, off});
  }
  const uint32_t cd_off = uint32_t(out.size());
  for (const auto& e : cd) {
    const uint16_t nlen = uint16_t(e.name.size());
    push_le32(out, 0x02014B50u);
    push_le16(out, 20u);
    push_le16(out, 20u);
    push_le16(out, 0u);
    push_le16(out, 0u);
    push_le16(out, 0u);
    push_le16(out, 0u);
    push_le32(out, e.crc);
    push_le32(out, e.size);
    push_le32(out, e.size);
    push_le16(out, nlen);
    push_le16(out, 0u);
    push_le16(out, 0u);
    push_le16(out, 0u);
    push_le16(out, 0u);
    push_le32(out, 0u);
    push_le32(out, e.offset);
    out.insert(out.end(), e.name.begin(), e.name.end());
  }
  const uint32_t cd_sz = uint32_t(out.size()) - cd_off;
  push_le32(out, 0x06054B50u);
  push_le16(out, 0u);
  push_le16(out, 0u);
  push_le16(out, uint16_t(cd.size()));
  push_le16(out, uint16_t(cd.size()));
  push_le32(out, cd_sz);
  push_le32(out, cd_off);
  push_le16(out, 0u);
  return write_binary_file(zip_path, out);
}

bool try_read_from_archive(const shift::vfs::VirtualFileSystem& vfs, std::string_view archive_vpath,
                           std::string_view filename, std::vector<uint8_t>& out_bytes) {
  if (!vfs.exists(archive_vpath)) return false;
  if (vfs.read_nested_member(archive_vpath, filename, out_bytes, nullptr) && !out_bytes.empty()) return true;
  if (vfs.read_nested_member(archive_vpath, std::string("carlights/") + std::string(filename), out_bytes, nullptr) &&
      !out_bytes.empty()) {
    return true;
  }
  shift::vfs::StreamingZipArchive szip;
  if (!szip.open(vfs, archive_vpath, nullptr)) return false;
  std::string member;
  if (szip.find_by_basename(filename, member) && szip.read_member(member, out_bytes, nullptr) && !out_bytes.empty()) {
    return true;
  }
  return false;
}

}  // namespace

bool resolve_carlight_xds_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view filename,
                                   std::vector<uint8_t>& out_bytes) {
  out_bytes.clear();
  if (filename.empty()) return false;
  const std::string lower_name = shift::core::lower_ascii(filename);
  const std::array<std::string, 3> loose_paths = {
      "media/carlights/" + lower_name,
      "carlights/" + lower_name,
      "media/cars/shared/" + lower_name,
  };
  for (const auto& vp : loose_paths) {
    if (vfs.read_file(vp, out_bytes, nullptr) && !out_bytes.empty()) return true;
  }
  static constexpr std::array<const char*, 3> kArchives = {
      "media/carlights.zip",
      "media/ui/textures.zip",
      "media/cars/shared.zip",
  };
  for (const char* arch : kArchives) {
    if (try_read_from_archive(vfs, arch, lower_name, out_bytes)) return true;
  }
  return false;
}

bool upload_carlights_from_vfs(Showroom& sr, const shift::vfs::VirtualFileSystem& vfs, std::string& err) {
  ScopedTempDir tmp("shift_vfs_carlights");
  const fs::path media_dir = tmp.root / "media";
  const fs::path carlights_dir = media_dir / "carlights";
  std::error_code ec;
  fs::create_directories(carlights_dir, ec);

  static constexpr std::array<const char*, 9> kCarlightAssets = {
      "headlight_beam_dip.xds", "headlight_beam_full.xds", "headlight_glow_1.xds",
      "headlight_glow_2.xds",   "headlight_glow_3.xds",    "headlight_glow_4.xds",
      "headlight_glow_5.xds",   "headlight_glow_6.xds",    "headlight_glow_7.xds",
  };
  std::vector<uint8_t> bytes;
  for (const char* name : kCarlightAssets) {
    if (resolve_carlight_xds_from_vfs(vfs, name, bytes)) {
      (void)write_binary_file(carlights_dir / name, bytes);
    }
  }
  // Showroom::upload_carlights replaces the 1x1 white default cookie with headlight_beam_dip.xds
  // when present, or a smooth physically tapered radial spotlight cookie otherwise.
  return sr.upload_carlights(media_dir, err);
}

void load_car_lamps_from_vfs(Showroom& sr, const shift::vfs::VirtualFileSystem& vfs, std::string_view car_media) {
  if (car_media.empty()) return;
  sr.load_car_lamps_from_vfs(vfs, std::string(car_media));
}

bool load_driver_assets_from_vfs(Showroom& sr, const shift::vfs::VirtualFileSystem& vfs) {
  std::vector<uint8_t> zip_bytes;
  if (vfs.read_file("media/cars/driver.zip", zip_bytes, nullptr) && !zip_bytes.empty()) {
    ScopedTempDir tmp("shift_vfs_driver");
    const fs::path zip_path = tmp.root / "Driver.zip";
    return write_binary_file(zip_path, zip_bytes) && sr.load_driver_assets(zip_path);
  }
  if (vfs.read_file("cars/driver.zip", zip_bytes, nullptr) && !zip_bytes.empty()) {
    ScopedTempDir tmp("shift_vfs_driver");
    const fs::path zip_path = tmp.root / "Driver.zip";
    return write_binary_file(zip_path, zip_bytes) && sr.load_driver_assets(zip_path);
  }
  // FM3 loose retail driver assets: media/cars/driver/driver.skinbin + driver.xds.
  std::vector<uint8_t> skin_bytes;
  std::vector<uint8_t> tex_bytes;
  if (!vfs.read_file("media/cars/driver/driver.skinbin", skin_bytes, nullptr) || skin_bytes.empty()) {
    return false;
  }
  if (!vfs.read_file("media/cars/driver/driver.xds", tex_bytes, nullptr) || tex_bytes.empty()) {
    (void)vfs.read_file("media/cars/shared/driver.xds", tex_bytes, nullptr);
  }
  std::vector<std::pair<std::string, std::vector<uint8_t>>> entries;
  entries.emplace_back("Driver01.skinbin", std::move(skin_bytes));
  if (!tex_bytes.empty()) entries.emplace_back("Driver01_D.xds", std::move(tex_bytes));
  ScopedTempDir tmp("shift_vfs_driver_loose");
  const fs::path zip_path = tmp.root / "Driver.zip";
  return write_store_zip(zip_path, entries) && sr.load_driver_assets(zip_path);
}

namespace {
std::atomic<const shift::vfs::VirtualFileSystem*> g_active_vfx_vfs{nullptr};
}

void set_active_vfx_vfs(const shift::vfs::VirtualFileSystem* vfs) {
  g_active_vfx_vfs.store(vfs, std::memory_order_release);
}

bool load_retail_treadmark_from_vfs(const shift::vfs::VirtualFileSystem& vfs, fh1::RgbaImage& out) {
  static constexpr std::array<const char*, 3> kTreadPaths = {
      "media/tracks/treadmark.xds",
      "media/treadmark.dds",
      "media/tracks/treadmark.dds",
  };
  std::vector<uint8_t> bytes;
  for (const char* vp : kTreadPaths) {
    if (vfs.read_file(vp, bytes, nullptr) && !bytes.empty() && world::decode_image_bytes_to_rgba(bytes, vp, out) &&
        out.width >= 32u && out.height >= 32u) {
      return true;
    }
  }
  shift::vfs::StreamingZipArchive szip;
  std::string member;
  if (szip.open(vfs, "media/cars/shared.zip", nullptr) && szip.find_by_basename("treadmark.xds", member) &&
      szip.read_member(member, bytes, nullptr) && !bytes.empty() &&
      world::decode_image_bytes_to_rgba(bytes, member, out) && out.width >= 32u && out.height >= 32u) {
    return true;
  }
  return false;
}

bool load_active_vfs_treadmark(fh1::RgbaImage& out) {
  const auto* vfs = g_active_vfx_vfs.load(std::memory_order_acquire);
  return vfs != nullptr && load_retail_treadmark_from_vfs(*vfs, out);
}

}  // namespace carview
