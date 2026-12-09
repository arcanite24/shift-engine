#include "games/fh2/fh2_module.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <vector>

namespace shift::games::fh2 {
namespace fs = std::filesystem;

namespace {

constexpr int32_t kTitleUpdateSubPriority = 30;

std::string lower_ascii(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

bool eq_ci(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

bool ends_with_ci(std::string_view s, std::string_view suffix) {
  if (s.size() < suffix.size()) return false;
  return eq_ci(s.substr(s.size() - suffix.size()), suffix);
}

bool is_stfs_magic_bytes(const uint8_t* p) {
  return (std::memcmp(p, "CON ", 4) == 0) || (std::memcmp(p, "LIVE", 4) == 0) || (std::memcmp(p, "PIRS", 4) == 0);
}

bool is_zip_magic_bytes(const uint8_t* p) { return p[0] == 0x50u && p[1] == 0x4Bu && p[2] == 0x03u && p[3] == 0x04u; }

bool read_file_magic(const fs::path& p, uint8_t out[4]) {
  std::ifstream f(p, std::ios::binary);
  return static_cast<bool>(f && f.read(reinterpret_cast<char*>(out), 4));
}

bool needs_media_prefix(const shift::vfs::IMountSource& src) {
  if (!src.list_files("media").empty()) return false;
  return !src.list_files("db").empty() || !src.list_files("gamemodes").empty() ||
         !src.list_files("gametunablesettings").empty() || !src.list_files("tracks").empty() ||
         !src.list_files("stringtables").empty() || !src.list_files("audio").empty() || !src.list_files("ui").empty();
}

bool looks_like_stfs_candidate_name(std::string_view rel, size_t total_members) {
  if (total_members <= 16u) return true;
  const size_t slash = rel.rfind('/');
  const std::string_view base = (slash == std::string_view::npos) ? rel : rel.substr(slash + 1);
  if (base.size() >= 2 && std::tolower(static_cast<unsigned char>(base[0])) == 't' &&
      std::tolower(static_cast<unsigned char>(base[1])) == 'u') {
    return true;
  }
  if (base.find('.') == std::string_view::npos) return true;
  return ends_with_ci(base, ".stfs") || ends_with_ci(base, ".bin") || ends_with_ci(base, ".pkg");
}

void mount_stfs_title_update_package(shift::vfs::VirtualFileSystem& vfs, std::shared_ptr<shift::vfs::StfsMount> stfs,
                                     int32_t sub_priority, Fh2MountStats& stats) {
  if (!stfs) return;
  const size_t stfs_files = stfs->file_count();
  const uint32_t tid = stfs->title_id();
  const std::string dname = stfs->display_name();
  const std::string desc = stfs->describe();

  vfs.mount(stfs, shift::vfs::MountLayer::kTitleUpdate, sub_priority);
  stats.tu_mounted = true;
  ++stats.tu_packages_mounted;
  stats.tu_file_count += stfs_files;
  if (stats.tu_title_id == 0u && tid != 0u) stats.tu_title_id = tid;
  if (stats.tu_display_name.empty() && !dname.empty()) stats.tu_display_name = dname;
  if (stats.tu_source_label.empty()) stats.tu_source_label = desc;

  // Xbox 360 FH2 Title Updates (TU1/TU2) bundle patched assets inside root `media.zip`
  // (e.g. db/gamedb.slt, gamemodes/*, stringtables/*, ui/* compressed with XMem LZX).
  if (stfs->exists("media.zip")) {
    if (auto mzip = shift::vfs::NestedZipMount::open(stfs, "media.zip", nullptr)) {
      const std::string prefix = needs_media_prefix(*mzip) ? "media" : "";
      const size_t members = mzip->member_count();
      vfs.mount(std::move(mzip), shift::vfs::MountLayer::kTitleUpdate, sub_priority + 1, prefix);
      stats.tu_media_zip_members += members;
      stats.tu_file_count += members;
    }
  }

  // Also mount any ForzaTech DLCZips/*.zip overlays if present inside the STFS package.
  constexpr std::string_view kDlcPrefix = "media/dlczips/";
  for (const auto& rel : stfs->list_files("media/dlczips")) {
    if (rel.size() <= kDlcPrefix.size() || rel.compare(0, kDlcPrefix.size(), kDlcPrefix) != 0) continue;
    const std::string_view tail = std::string_view(rel).substr(kDlcPrefix.size());
    if (tail.find('/') != std::string_view::npos || !ends_with_ci(tail, ".zip")) continue;
    if (auto nzip = shift::vfs::NestedZipMount::open(stfs, rel, nullptr)) {
      const size_t members = nzip->member_count();
      vfs.mount(std::move(nzip), shift::vfs::MountLayer::kTitleUpdate, sub_priority + 2);
      stats.tu_file_count += members;
    }
  }
}

bool mount_tu_zip_file(shift::vfs::VirtualFileSystem& vfs, const fs::path& zip_path, int32_t sub_priority,
                       Fh2MountStats& stats, std::string* error) {
  auto zip = shift::vfs::ZipArchiveMount::open(zip_path, error);
  if (!zip) return false;

  const auto members = zip->list_files("");
  size_t stfs_found = 0;
  for (const auto& rel : members) {
    if (!looks_like_stfs_candidate_name(rel, members.size())) continue;
    std::vector<uint8_t> raw;
    if (!zip->read_file(rel, raw, nullptr)) continue;
    if (raw.size() < 0x03B0u || !is_stfs_magic_bytes(raw.data())) continue;
    auto shared_buf = std::make_shared<std::vector<uint8_t>>(std::move(raw));
    if (auto stfs = shift::vfs::StfsMount::open_buffer(std::move(shared_buf), rel, nullptr)) {
      mount_stfs_title_update_package(vfs, std::move(stfs), sub_priority, stats);
      ++stfs_found;
    }
  }

  if (stfs_found > 0) return true;

  // No embedded STFS package found: mount the ZIP archive itself as a loose Title Update overlay.
  if (zip->member_count() == 0) {
    if (error) *error = "Title Update ZIP archive is empty: " + zip_path.string();
    return false;
  }
  const std::string prefix = needs_media_prefix(*zip) ? "media" : "";
  const size_t count = zip->member_count();
  const std::string desc = zip->describe();
  vfs.mount(std::move(zip), shift::vfs::MountLayer::kTitleUpdate, sub_priority, prefix);
  stats.tu_mounted = true;
  stats.tu_file_count += count;
  if (stats.tu_source_label.empty()) stats.tu_source_label = desc;
  return true;
}

fs::path resolve_ci(const fs::path& root, std::initializer_list<std::string_view> parts) {
  std::error_code ec;
  fs::path cur = root;
  for (std::string_view part : parts) {
    if (!fs::is_directory(cur, ec)) return {};
    const fs::path direct = cur / part;
    if (fs::exists(direct, ec)) {
      cur = direct;
      continue;
    }
    fs::path matched;
    for (const auto& entry : fs::directory_iterator(cur, ec)) {
      if (eq_ci(entry.path().filename().string(), part)) {
        matched = entry.path();
        break;
      }
    }
    if (matched.empty()) return {};
    cur = std::move(matched);
  }
  return cur;
}

uint32_t read_u32_be(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

bool xex2_title_id_from_bytes(const std::vector<uint8_t>& buf, uint32_t& out_title_id) {
  if (buf.size() < 0x18u || std::memcmp(buf.data(), "XEX2", 4) != 0) return false;
  const uint32_t header_count = read_u32_be(buf.data() + 0x14u);
  const uint32_t limit = std::min<uint32_t>(header_count, 64u);
  for (uint32_t i = 0; i < limit; ++i) {
    const size_t off = 0x18u + static_cast<size_t>(i) * 8u;
    if (off + 8u > buf.size()) break;
    const uint32_t key = read_u32_be(buf.data() + off);
    const uint32_t val = read_u32_be(buf.data() + off + 4u);
    if (key == 0x00040006u) {  // XEX2 Execution Info optional header
      if (static_cast<size_t>(val) + 16u <= buf.size()) {
        out_title_id = read_u32_be(buf.data() + static_cast<size_t>(val) + 12u);
        return true;
      }
      return false;
    }
  }
  return false;
}

bool path_has_fnf_marker(std::string_view low_path) {
  if (low_path.find("4d530ab5") != std::string_view::npos) return true;
  if (low_path.find("fastandfurious") != std::string_view::npos ||
      low_path.find("fast_and_furious") != std::string_view::npos ||
      low_path.find("fast_furious") != std::string_view::npos) {
    return true;
  }
  if (low_path.find("_fnf") != std::string_view::npos || low_path.find("/fnf/") != std::string_view::npos ||
      low_path.find("/fnf_") != std::string_view::npos || low_path.find("/fnf.") != std::string_view::npos ||
      low_path.rfind("fnf/", 0) == 0 || low_path.rfind("fnf_", 0) == 0) {
    return true;
  }
  static constexpr std::string_view kFnfCarMarkers[] = {
      "dod_chargerrt_70_fnf", "toy_supra_98_fnf",   "ply_roadrunner_70_fnf",   "nis_gtr_12_fnf",
      "ply_cuda_70_fnf",      "jee_wrangler_13_fnf", "mas_ghiblis_14_fnf",     "dod_chargerrt_15_fnf",
      "dod_challengerrt_15_fnf", "bug_veyronss_11_fnf",
  };
  for (std::string_view marker : kFnfCarMarkers) {
    if (low_path.find(marker) != std::string_view::npos) return true;
  }
  return false;
}

bool is_edition_manifest_candidate(std::string_view low_path) {
  const size_t slash = low_path.rfind('/');
  const std::string_view base = (slash == std::string_view::npos) ? low_path : low_path.substr(slash + 1);
  return base.find("manifest") != std::string_view::npos || base.find("titleid") != std::string_view::npos ||
         base.find("title_id") != std::string_view::npos || base.find("edition") != std::string_view::npos ||
         base.find("sku") != std::string_view::npos;
}

}  // namespace

Fh2EditionKind detect_fh2_edition(const shift::vfs::VirtualFileSystem& vfs) {
  // 1. Check Xbox 360 XEX2 Execution Info Title ID when default.xex is mounted.
  if (vfs.exists("default.xex")) {
    std::vector<uint8_t> hdr;
    bool ok = vfs.read_file_range("default.xex", 0, 4096, hdr, nullptr);
    if (!ok) {
      const auto sz = vfs.file_size("default.xex");
      if (!sz || *sz <= 65536u) {
        ok = vfs.read_file("default.xex", hdr, nullptr);
      }
    }
    uint32_t title_id = 0;
    if (ok && xex2_title_id_from_bytes(hdr, title_id)) {
      if (title_id == kFh2FastAndFuriousTitleId) return Fh2EditionKind::kFastAndFurious;
    }
  }

  // 2. Scan mounted VFS paths for Title ID 4D530AB5, Fast & Furious directories, or _FnF hero cars.
  const auto files = vfs.list_files("");
  std::vector<std::string> manifest_candidates;
  for (const auto& rel : files) {
    if (path_has_fnf_marker(rel)) {
      return Fh2EditionKind::kFastAndFurious;
    }
    if (is_edition_manifest_candidate(rel)) {
      manifest_candidates.push_back(rel);
    }
  }

  // 3. Inspect small manifest / title-id / edition files for 4D530AB5 or Fast & Furious markers.
  for (const auto& rel : manifest_candidates) {
    const auto sz = vfs.file_size(rel);
    if (sz && *sz > 65536u) continue;
    std::vector<uint8_t> raw;
    if (!vfs.read_file(rel, raw, nullptr) || raw.size() > 65536u) continue;
    const std::string text = lower_ascii(std::string_view(reinterpret_cast<const char*>(raw.data()), raw.size()));
    if (text.find("4d530ab5") != std::string::npos || text.find("fastandfurious") != std::string::npos ||
        text.find("fast_and_furious") != std::string::npos || text.find("fast & furious") != std::string::npos ||
        text.find("presents fast") != std::string::npos) {
      return Fh2EditionKind::kFastAndFurious;
    }
  }

  return Fh2EditionKind::kBase;
}

Fh2GameModule::Fh2GameModule()
    : desc_(make_fh2_descriptor()),
      layout_(ft360::forza360_layout_fh2()),
      rules_(shift::data::restriction_rules_fh2()) {}

WorldSpawn Fh2GameModule::default_spawn() const {
  return WorldSpawn{
      "festival", "Horizon Europe Festival (Anthem)", 6276.0, 120.0, -5944.0, 0.0, 0,
  };
}

std::vector<WorldSpawn> Fh2GameModule::named_spawns() const {
  return {
      default_spawn(),
      WorldSpawn{"nice", "Nice", -345.25, 5.11, -5812.53, 77.01, 0},
      WorldSpawn{"sisteron", "Sisteron", -4150.0, 67.8, -1727.4, 180.0, 0},
      WorldSpawn{"montellino", "Montellino", 8845.0, 156.2, -2810.0, 0.0, 0},
      WorldSpawn{"castelletto", "Castelletto", 9544.5, 3.8, -7944.3, 0.0, 0},
      WorldSpawn{"san_giovanni", "San Giovanni", 5221.8, 181.5, -3423.0, 0.0, 0},
      WorldSpawn{"saint_martin", "Saint-Martin", 1965.0, 146.0, -3075.0, 0.0, 0},
  };
}

world::WorldManifest Fh2GameModule::showroom_manifest(std::string_view room) const {
  const std::string rlo = room.empty() ? std::string("uiautoshow") : lower_ascii(room);
  world::WorldManifest m;
  m.game_id = "fh2";
  m.world_name = rlo;
  m.ribbon_name = "ribbon_00";
  m.kind = world::WorldKind::kOpenWorld;
  m.bin_zip_vpath = "media/tracks/" + rlo + "/bin.zip";
  m.col_vpath = "media/tracks/" + rlo + "/ribbon_00/" + rlo + "_track_00.col";
  m.pvs_vpath = "media/tracks/" + rlo + "/ribbon_00/" + rlo + "_00.pvs";
  m.hex_vpath = "media/tracks/" + rlo + "/ribbon_00/" + rlo + "_00.hex";
  m.pvsz_lookup_vpath = "media/tracks/" + rlo + "/ribbon_00/pvszlookup_00.dat";
  m.filename_map_vpath = "media/tracks/" + rlo + "/ribbon_00/filenamemap_00.dat";
  m.track_settings_vpath = "media/tracks/" + rlo + "/tracksettings.xml";
  m.cubemap_vpath = "media/tracks/" + rlo + "/staticcarcubemap.xpr";
  m.crowd_vpath = "media/tracks/" + rlo + "/ribbon_00/" + rlo + "_00.crowd";
  m.is_showroom = true;
  m.default_spawn = {0.0f, 0.2f, 0.0f};
  m.default_heading_rad = 0.0f;
  return m;
}

bool Fh2GameModule::matches_directory(const fs::path& game_root) const {
  std::error_code ec;
  if (fs::is_directory(game_root, ec)) {
    return fs::is_directory(resolve_ci(game_root, {"media", "tracks", "anthem"}), ec) ||
           fs::is_regular_file(resolve_ci(game_root, {"media", "carchallenges.zip"}), ec) ||
           fs::is_directory(resolve_ci(game_root, {"tracks", "anthem"}), ec);
  }
  if (fs::is_regular_file(game_root, ec) && eq_ci(game_root.extension().string(), ".iso")) {
    auto iso = shift::vfs::XisoMount::open(game_root, nullptr);
    return iso && (iso->exists("media/tracks/anthem/bin.zip") || iso->exists("media/carchallenges.zip"));
  }
  return false;
}

Fh2OffRoadSurfaceProfile fh2_surface_profile(Fh2SurfaceKind kind) {
  switch (kind) {
    case Fh2SurfaceKind::kAsphalt:
      return {Fh2SurfaceKind::kAsphalt, "asphalt", 1.00f, 0.00f, 0.004f, 0.00f, false};
    case Fh2SurfaceKind::kCobblestone:
      return {Fh2SurfaceKind::kCobblestone, "cobblestone", 0.90f, 0.02f, 0.028f, 0.08f, false};
    case Fh2SurfaceKind::kDirt:
      return {Fh2SurfaceKind::kDirt, "dirt", 0.72f, 0.08f, 0.045f, 0.85f, true};
    case Fh2SurfaceKind::kGravel:
      return {Fh2SurfaceKind::kGravel, "gravel", 0.76f, 0.06f, 0.038f, 0.75f, true};
    case Fh2SurfaceKind::kGrass:
      return {Fh2SurfaceKind::kGrass, "grass", 0.66f, 0.11f, 0.055f, 0.45f, true};
    case Fh2SurfaceKind::kVineyardField:
      return {Fh2SurfaceKind::kVineyardField, "vineyard_field", 0.64f, 0.13f, 0.065f, 0.70f, true};
    case Fh2SurfaceKind::kMud:
      return {Fh2SurfaceKind::kMud, "mud", 0.54f, 0.18f, 0.070f, 0.95f, true};
    case Fh2SurfaceKind::kSand:
      return {Fh2SurfaceKind::kSand, "sand", 0.60f, 0.16f, 0.050f, 0.90f, true};
    case Fh2SurfaceKind::kShallowWater:
      return {Fh2SurfaceKind::kShallowWater, "shallow_water", 0.58f, 0.24f, 0.025f, 1.00f, true};
  }
  return {Fh2SurfaceKind::kAsphalt, "asphalt", 1.00f, 0.00f, 0.004f, 0.00f, false};
}

Fh2OffRoadSurfaceProfile classify_fh2_surface(std::string_view material_or_surface_name) {
  const std::string lo = lower_ascii(material_or_surface_name);
  auto has = [&](std::string_view tok) { return lo.find(tok) != std::string::npos; };
  if (has("water") || has("puddle") || has("stream") || has("creek") || has("river")) {
    return fh2_surface_profile(Fh2SurfaceKind::kShallowWater);
  }
  if (has("mud") || has("mire") || has("bog")) {
    return fh2_surface_profile(Fh2SurfaceKind::kMud);
  }
  if (has("sand") || has("beach") || has("dune")) {
    return fh2_surface_profile(Fh2SurfaceKind::kSand);
  }
  if (has("vineyard") || has("field") || has("crop") || has("lavender") || has("olive") || has("farm") ||
      has("meadow")) {
    return fh2_surface_profile(Fh2SurfaceKind::kVineyardField);
  }
  if (has("gravel") || has("pebble") || has("shingle") || has("stone_track")) {
    return fh2_surface_profile(Fh2SurfaceKind::kGravel);
  }
  if (has("dirt") || has("earth") || has("soil") || has("trail") || has("offroad") || has("dust")) {
    return fh2_surface_profile(Fh2SurfaceKind::kDirt);
  }
  if (has("grass") || has("turf") || has("verge") || has("lawn") || has("bush")) {
    return fh2_surface_profile(Fh2SurfaceKind::kGrass);
  }
  if (has("cobble") || has("pave") || has("brick") || has("flagstone") || has("plaza")) {
    return fh2_surface_profile(Fh2SurfaceKind::kCobblestone);
  }
  return fh2_surface_profile(Fh2SurfaceKind::kAsphalt);
}

bool Fh2GameModule::mount_title_update(shift::vfs::VirtualFileSystem& vfs, const fs::path& tu_path,
                                       Fh2MountStats* out_stats, std::string* error) const {
  std::error_code ec;
  if (tu_path.empty() || !fs::exists(tu_path, ec)) {
    if (error) *error = "Title Update path does not exist: " + tu_path.string();
    return false;
  }

  Fh2MountStats stats = last_mount_stats_;
  const size_t before_pkgs = stats.tu_packages_mounted;
  const size_t before_files = stats.tu_file_count;

  if (fs::is_regular_file(tu_path, ec)) {
    uint8_t magic[4]{};
    if (!read_file_magic(tu_path, magic)) {
      if (error) *error = "cannot read Title Update file: " + tu_path.string();
      return false;
    }

    if (is_stfs_magic_bytes(magic)) {
      auto stfs = shift::vfs::StfsMount::open(tu_path, error);
      if (!stfs) return false;
      mount_stfs_title_update_package(vfs, std::move(stfs), kTitleUpdateSubPriority, stats);
    } else if (is_zip_magic_bytes(magic) || eq_ci(tu_path.extension().string(), ".zip")) {
      if (!mount_tu_zip_file(vfs, tu_path, kTitleUpdateSubPriority, stats, error)) return false;
    } else {
      if (error) *error = "unsupported Title Update file (expected .zip or STFS container): " + tu_path.string();
      return false;
    }
  } else if (fs::is_directory(tu_path, ec)) {
    std::vector<fs::path> all_files;
    for (auto it = fs::recursive_directory_iterator(tu_path, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
      std::error_code fec;
      if (!it->is_regular_file(fec)) continue;
      all_files.push_back(it->path());
    }
    std::sort(all_files.begin(), all_files.end(),
              [](const fs::path& a, const fs::path& b) { return a.generic_string() < b.generic_string(); });

    bool has_loose_files = false;
    for (const auto& p : all_files) {
      std::error_code fec;
      const uint64_t fsz = fs::file_size(p, fec);
      uint8_t magic[4]{};
      bool handled = false;
      if (!fec && fsz >= 0x03B0u && read_file_magic(p, magic) && is_stfs_magic_bytes(magic)) {
        if (auto stfs = shift::vfs::StfsMount::open(p, nullptr)) {
          mount_stfs_title_update_package(vfs, std::move(stfs), kTitleUpdateSubPriority, stats);
          handled = true;
        }
      } else if (!fec && fsz >= 22u && eq_ci(p.extension().string(), ".zip") && read_file_magic(p, magic) &&
                 is_zip_magic_bytes(magic)) {
        if (mount_tu_zip_file(vfs, p, kTitleUpdateSubPriority, stats, nullptr)) {
          handled = true;
        }
      }
      if (!handled) has_loose_files = true;
    }

    if (has_loose_files) {
      if (auto dir = shift::vfs::DirectoryMount::open(tu_path, nullptr)) {
        const std::string prefix =
            (eq_ci(tu_path.filename().string(), "media") || needs_media_prefix(*dir)) ? "media" : "";
        const size_t cnt = dir->file_count();
        const std::string desc = dir->describe();
        vfs.mount(std::move(dir), shift::vfs::MountLayer::kTitleUpdate, kTitleUpdateSubPriority - 1, prefix);
        stats.tu_mounted = true;
        stats.tu_file_count += cnt;
        if (stats.tu_source_label.empty()) stats.tu_source_label = desc;
      }
    }

    if (stats.tu_packages_mounted == before_pkgs && stats.tu_file_count == before_files) {
      if (error) *error = "Title Update directory contains no STFS packages or overlay files: " + tu_path.string();
      return false;
    }
  } else {
    if (error) *error = "unsupported Title Update path: " + tu_path.string();
    return false;
  }

  last_mount_stats_ = stats;
  if (out_stats) *out_stats = stats;
  return true;
}

bool Fh2GameModule::mount_content(shift::vfs::VirtualFileSystem& vfs, const fs::path& base_disc_or_iso,
                                  const fs::path* state_root, std::string* error, const fs::path* tu_path,
                                  Fh2MountStats* out_stats) const {
  last_mount_stats_ = Fh2MountStats{};
  std::error_code ec;
  if (fs::is_directory(base_disc_or_iso, ec)) {
    auto m = shift::vfs::DirectoryMount::open(base_disc_or_iso, error);
    if (!m) return false;
    const std::string prefix = eq_ci(base_disc_or_iso.filename().string(), "media") ? "media" : "";
    vfs.mount(std::move(m), shift::vfs::MountLayer::kBaseDisc, 0, prefix);
  } else {
    auto m = shift::vfs::XisoMount::open(base_disc_or_iso, error);
    if (!m) return false;
    vfs.mount(std::move(m), shift::vfs::MountLayer::kBaseDisc);
  }
  last_mount_stats_.base_mounted = true;

  if (state_root && !state_root->empty() && fs::is_directory(*state_root, ec)) {
    const fs::path tu_dir = *state_root / "title-update";
    if (fs::is_directory(tu_dir, ec)) {
      (void)mount_title_update(vfs, tu_dir, nullptr, nullptr);
    }
    const fs::path mods_dir = *state_root / "mods";
    if (fs::is_directory(mods_dir, ec)) {
      if (auto mods = shift::vfs::DirectoryMount::open(mods_dir, nullptr)) {
        vfs.mount(std::move(mods), shift::vfs::MountLayer::kUserMod);
      }
    }
  }

  if (tu_path && !tu_path->empty()) {
    if (!mount_title_update(vfs, *tu_path, nullptr, error)) {
      return false;
    }
  }

  if (out_stats) *out_stats = last_mount_stats_;
  return true;
}

void register_fh2_module(shift::TitleRegistry& registry) {
  registry.register_module(std::make_unique<Fh2GameModule>());
}

}  // namespace shift::games::fh2
