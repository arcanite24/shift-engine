#pragma once

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "forzatech360/layout.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/title_update_mount.h"
#include "shift/vfs/vfs.h"
#include "world/fm4_circuit_manifest.h"
#include "world/world_backend.h"

namespace shift::forzatech_render {

inline world::WorldManifest build_track_manifest(const std::string& game_id, const std::string& track, bool is_showroom,
                                                 bool point_to_point) {
  world::WorldManifest m;
  m.game_id = game_id.empty() ? "fh1" : game_id;
  m.world_name = track;
  m.ribbon_name = "ribbon_00";
  m.kind = point_to_point ? world::WorldKind::kPointToPoint : world::WorldKind::kOpenWorld;
  m.bin_zip_vpath = "media/tracks/" + track + "/bin.zip";
  m.col_vpath = "media/tracks/" + track + "/ribbon_00/" + track + "_track_00.col";
  m.pvs_vpath = "media/tracks/" + track + "/ribbon_00/" + track + "_00.pvs";
  m.hex_vpath = "media/tracks/" + track + "/ribbon_00/" + track + "_00.hex";
  m.pvsz_lookup_vpath = "media/tracks/" + track + "/ribbon_00/pvszlookup_00.dat";
  m.filename_map_vpath = "media/tracks/" + track + "/ribbon_00/filenamemap_00.dat";
  m.track_settings_vpath = "media/tracks/" + track + "/tracksettings.xml";
  m.cubemap_vpath = "media/tracks/" + track + "/staticcarcubemap.xpr";
  m.crowd_vpath = "media/tracks/" + track + "/ribbon_00/" + track + "_00.crowd";
  m.is_showroom = is_showroom;
  m.default_spawn = is_showroom ? std::array<float, 3>{0.0f, 0.2f, 0.0f} : std::array<float, 3>{0.0f, 1.0f, 0.0f};
  m.default_heading_rad = 0.0f;
  return m;
}

inline std::string resolve_game_id(const shift::vfs::VirtualFileSystem& vfs, const char* explicit_id,
                                   const char* world_name) {
  if (explicit_id && *explicit_id) return shift::core::lower_ascii(explicit_id);
  uint32_t xex_tid = 0u;
  if (shift::vfs::read_xex2_title_id(vfs, xex_tid)) {
    if (xex_tid == 0x4D530910u) return "fm4";
    if (xex_tid == 0x4D53084Du) return "fm3";
    if (xex_tid == 0x4D530AA4u) return "fh2";
    if (xex_tid == 0x4D5309C9u) return "fh1";
  }
  if (world_name && *world_name) {
    const std::string wlo = shift::core::lower_ascii(world_name);
    if (wlo == "anthem") return "fh2";
    if (wlo.find("bernesealps") != std::string::npos || wlo == "alps" || wlo.find("topgear") != std::string::npos ||
        wlo.find("hockenheim") != std::string::npos || wlo.find("physicstrack") != std::string::npos) {
      return "fm4";
    }
  }
  if (vfs.exists("media/tracks/anthem/bin.zip")) return "fh2";
  if (vfs.exists("media/tracks/bernesealps/bin.zip") || vfs.exists("media/tracks/alps/bin.zip") ||
      vfs.exists("media/tracks/topgear/bin.zip") || vfs.exists("media/tracks/hockenheim/bin.zip") ||
      vfs.exists("media/tracks/physicstrack/bin.zip") || vfs.exists("media/tracks/homespace_alps/bin.zip")) {
    return "fm4";
  }
  if (vfs.exists("media/digitalgauges") || vfs.exists("media/tracks/lagunaseca/bin.zip") ||
      vfs.exists("media/tracks/amalfigp/bin.zip")) {
    return "fm3";
  }
  return "fh1";
}

inline std::pair<std::string, std::string> parse_circuit_world_spec(const std::string& raw) {
  const std::string s(shift::core::trim_ascii(raw));
  const size_t sep = s.find_first_of("/:#");
  if (sep == std::string::npos) return {s, "ribbon_00"};
  std::string track = s.substr(0, sep);
  std::string rib = shift::core::lower_ascii(s.substr(sep + 1));
  if (rib.empty()) return {track, "ribbon_00"};
  if (rib.rfind("ribbon_", 0) == 0) return {track, rib};
  bool digits = true;
  for (char c : rib) {
    if (!std::isdigit(static_cast<unsigned char>(c))) {
      digits = false;
      break;
    }
  }
  if (digits) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "ribbon_%02d", std::atoi(rib.c_str()));
    return {track, std::string(buf)};
  }
  return {track, rib};
}

inline bool is_fm3_showroom_track(const std::string& lo) {
  return lo == "uitrack" || lo == "homespace" || lo == "uiwhite" || lo == "uilivery" || lo == "uiupgrades" ||
         lo == "uithumbig" || lo == "uithumbnail";
}

inline bool is_fm4_showroom_track(const std::string& lo) {
  return lo.find("homespace") != std::string::npos || lo == "topgearstudio" || lo == "uitrack" || lo == "uiwhite" ||
         lo == "uilivery" || lo == "uiupgrades" || lo == "uithumbig" || lo == "uithumbnail";
}

inline world::WorldManifest select_world_manifest(const std::string& game_id, const std::string& world_name,
                                                  bool& out_is_showroom, uint32_t tod_index = 0u) {
  const std::string gid = shift::core::lower_ascii(game_id.empty() ? "fh1" : game_id);
  const std::string lo = shift::core::lower_ascii(world_name);
  out_is_showroom = false;
  if (gid == "fm4") {
    auto [track, ribbon] = parse_circuit_world_spec(world_name);
    if (track.empty()) track = "Alps";
    const std::string tlo = shift::core::lower_ascii(track);
    if (tlo == "bernesealps") track = "Alps";
    if (is_fm4_showroom_track(tlo)) {
      out_is_showroom = true;
      if (tlo == "homespace") track = "Homespace_Alps";
    }
    auto m = world::make_fm4_circuit_manifest(track, ribbon, tod_index);
    if (out_is_showroom) {
      m.is_showroom = true;
      m.default_spawn = {0.0f, 0.2f, 0.0f};
    }
    return m;
  }
  if (gid == "fm3") {
    auto [track, ribbon] = parse_circuit_world_spec(world_name);
    if (track.empty()) track = "LagunaSeca";
    const std::string tlo = shift::core::lower_ascii(track);
    if (is_fm3_showroom_track(tlo)) {
      out_is_showroom = true;
      if (tlo == "homespace") track = "UITrack";
    }
    auto m = world::make_fm3_circuit_manifest(track, ribbon);
    if (out_is_showroom) {
      m.is_showroom = true;
      m.default_spawn = {0.0f, 0.2f, 0.0f};
    }
    return m;
  }
  if (lo == "anthem" || (gid == "fh2" && lo.empty())) return world::make_fh2_anthem_manifest();
  if (lo == "coloradodirt" || lo == "rally") return build_track_manifest(gid, "coloradodirt", false, true);
  if (lo == "uiautoshow" || lo == "autoshow") {
    out_is_showroom = true;
    return build_track_manifest(gid, "uiautoshow", true, false);
  }
  if (lo == "uiworkshop" || lo == "workshop") {
    out_is_showroom = true;
    return build_track_manifest(gid, "uiworkshop", true, false);
  }
  if (lo == "uipaintshop" || lo == "paintshop") {
    out_is_showroom = true;
    return build_track_manifest(gid, "uipaintshop", true, false);
  }
  if (lo == "uithumbnail") {
    out_is_showroom = true;
    return build_track_manifest(gid, "uithumbnail", true, false);
  }
  if (lo == "uithumbig") {
    out_is_showroom = true;
    return build_track_manifest(gid, "uithumbig", true, false);
  }
  if (gid == "fh2") return world::make_fh2_anthem_manifest();
  return world::make_fh1_colorado_manifest();
}

inline void apply_fm3_catalog_overlays(const shift::vfs::VirtualFileSystem& vfs,
                                       shift::catalog::ForzaSqliteCatalog& catalog) {
  struct Overlay {
    std::string vpath;
    bool is_merge = false;
    bool has_num = false;
    uint64_t num = 0;
  };
  std::set<std::string> seen;
  std::vector<Overlay> overlays;
  auto collect = [&](std::string_view prefix) {
    for (const auto& vp : vfs.list_files(prefix)) {
      if (!seen.insert(vp).second) continue;
      const size_t sl = vp.rfind('/');
      const std::string_view base =
          (sl == std::string::npos) ? std::string_view(vp) : std::string_view(vp).substr(sl + 1);
      const bool is_merge =
          shift::core::iends_with_ascii(base, "_merge.slt") || shift::core::iends_with_ascii(base, "_patch.slt");
      const bool is_sql = shift::core::iends_with_ascii(base, ".sql");
      if (!is_merge && !is_sql) continue;
      Overlay o{vp, is_merge, false, 0};
      for (char c : base) {
        if (c < '0' || c > '9') break;
        o.has_num = true;
        o.num = o.num * 10u + static_cast<uint64_t>(c - '0');
      }
      overlays.push_back(std::move(o));
    }
  };
  collect("media/db");
  collect("content");
  if (overlays.empty()) return;
  std::sort(overlays.begin(), overlays.end(), [](const Overlay& a, const Overlay& b) {
    if (a.has_num != b.has_num) return a.has_num;
    if (a.has_num && a.num != b.num) return a.num < b.num;
    if (a.is_merge != b.is_merge) return a.is_merge;
    return a.vpath < b.vpath;
  });
  std::vector<uint8_t> bytes;
  for (const auto& ov : overlays) {
    bytes.clear();
    if (!vfs.read_file(ov.vpath, bytes, nullptr)) continue;
    if (ov.is_merge) {
      (void)catalog.apply_merge_sqlite(bytes, ov.vpath, nullptr, false);
    } else {
      size_t st = (bytes.size() >= 3 && bytes[0] == 0xEFu && bytes[1] == 0xBBu && bytes[2] == 0xBFu) ? 3u : 0u;
      size_t len = bytes.size() - st;
      while (len > 0u && bytes[st + len - 1u] == 0u) --len;
      if (len > 0u) {
        (void)catalog.apply_sql_patch(std::string_view(reinterpret_cast<const char*>(bytes.data() + st), len), ov.vpath,
                                      nullptr, false);
      }
    }
  }
  (void)catalog.refresh(nullptr);
}

inline void mount_dlc_entry(shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& entry, int32_t& pri) {
  std::error_code ec;
  if (std::filesystem::is_directory(entry, ec)) {
    size_t unpacked_pkgs = 0u;
    (void)shift::vfs::mount_disc2_stfs_directory_or_iso(vfs, entry, shift::vfs::MountPriority::kDisc2 + pri,
                                                        &unpacked_pkgs, nullptr);
    if (unpacked_pkgs > 0u) {
      pri += int32_t(unpacked_pkgs);
      return;
    }
    if (auto dm = shift::vfs::DirectoryMount::open(entry, nullptr)) {
      vfs.mount(std::move(dm), shift::vfs::MountLayer::kDlc, pri++, "");
    }
    return;
  }
  if (!std::filesystem::is_regular_file(entry, ec)) return;
  size_t stfs_pkgs = 0u;
  if (shift::vfs::mount_disc2_stfs_directory_or_iso(vfs, entry, shift::vfs::MountPriority::kDisc2 + pri, &stfs_pkgs,
                                                    nullptr) &&
      stfs_pkgs > 0u) {
    pri += int32_t(stfs_pkgs);
    return;
  }
  if (shift::core::iends_with_ascii(entry.filename().string(), ".zip")) {
    if (auto zm = shift::vfs::ZipArchiveMount::open(entry, nullptr)) {
      vfs.mount(std::move(zm), shift::vfs::MountLayer::kDlc, pri++);
    }
  }
}

inline bool mount_forzatech_content(shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& game_root,
                                    const std::filesystem::path* tu_path, const std::filesystem::path* dlc_path,
                                    std::string* error, const std::filesystem::path* disc2_path = nullptr) {
  std::error_code ec;
  if (game_root.empty() || !std::filesystem::exists(game_root, ec)) {
    if (error) *error = "game root does not exist: " + game_root.string();
    return false;
  }
  if (std::filesystem::is_regular_file(game_root, ec) &&
      shift::core::iends_with_ascii(game_root.filename().string(), ".iso")) {
    auto iso = shift::vfs::XisoMount::open(game_root, error);
    if (!iso) return false;
    vfs.mount(std::move(iso), shift::vfs::MountLayer::kBaseDisc);
  } else {
    auto dir = shift::vfs::DirectoryMount::open(game_root, error);
    if (!dir) return false;
    const std::string prefix = shift::core::iequals_ascii(game_root.filename().string(), "media") ? "media" : "";
    vfs.mount(std::move(dir), shift::vfs::MountLayer::kBaseDisc, 0, prefix);
  }
  if (tu_path && !tu_path->empty() && std::filesystem::exists(*tu_path, ec)) {
    shift::vfs::TitleUpdateMountStats tu_stats{};
    (void)shift::vfs::mount_title_update_path(vfs, *tu_path, tu_stats, 30, nullptr);
  }
  if (disc2_path && !disc2_path->empty() && std::filesystem::exists(*disc2_path, ec)) {
    size_t d2_pkgs = 0u;
    (void)shift::vfs::mount_disc2_stfs_directory_or_iso(vfs, *disc2_path, shift::vfs::MountPriority::kDisc2, &d2_pkgs,
                                                        nullptr);
  }
  int32_t pri = 1;
  if (dlc_path && !dlc_path->empty() && std::filesystem::exists(*dlc_path, ec)) {
    size_t disc2_pkgs = 0u;
    (void)shift::vfs::mount_disc2_stfs_directory_or_iso(vfs, *dlc_path, shift::vfs::MountPriority::kDisc2, &disc2_pkgs,
                                                        nullptr);
    if (disc2_pkgs == 0u) {
      if (std::filesystem::is_regular_file(*dlc_path, ec)) {
        mount_dlc_entry(vfs, *dlc_path, pri);
      } else if (std::filesystem::is_directory(*dlc_path, ec)) {
        std::vector<std::filesystem::path> entries;
        for (const auto& e : std::filesystem::directory_iterator(*dlc_path, ec)) entries.push_back(e.path());
        std::sort(entries.begin(), entries.end());
        for (const auto& e : entries) mount_dlc_entry(vfs, e, pri);
      }
    }
  }
  return true;
}

}  // namespace shift::forzatech_render
