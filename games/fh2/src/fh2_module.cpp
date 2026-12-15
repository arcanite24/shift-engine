#include "games/fh2/fh2_module.h"

#include <algorithm>
#include <memory>
#include <vector>

#include "shift/core/string_utils.h"
#include "shift/vfs/title_update_mount.h"

namespace shift::games::fh2 {
namespace fs = std::filesystem;

namespace {

constexpr int32_t kTitleUpdateSubPriority = 30;
using shift::core::iequals_ascii;
using shift::core::lower_ascii;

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
      "dod_chargerrt_70_fnf",    "toy_supra_98_fnf",    "ply_roadrunner_70_fnf", "nis_gtr_12_fnf",
      "ply_cuda_70_fnf",         "jee_wrangler_13_fnf", "mas_ghiblis_14_fnf",    "dod_chargerrt_15_fnf",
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
  uint32_t title_id = 0;
  if (shift::vfs::read_xex2_title_id(vfs, title_id) && title_id == kFh2FastAndFuriousTitleId) {
    return Fh2EditionKind::kFastAndFurious;
  }

  const auto files = vfs.list_files("");
  std::vector<std::string> manifest_candidates;
  for (const auto& rel : files) {
    if (path_has_fnf_marker(rel)) return Fh2EditionKind::kFastAndFurious;
    if (is_edition_manifest_candidate(rel)) manifest_candidates.push_back(rel);
  }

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
    return fs::is_directory(shift::vfs::resolve_host_path_ci(game_root, {"media", "tracks", "anthem"}), ec) ||
           fs::is_regular_file(shift::vfs::resolve_host_path_ci(game_root, {"media", "carchallenges.zip"}), ec) ||
           fs::is_directory(shift::vfs::resolve_host_path_ci(game_root, {"tracks", "anthem"}), ec);
  }
  if (fs::is_regular_file(game_root, ec) && iequals_ascii(game_root.extension().string(), ".iso")) {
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
  if (has("mud") || has("mire") || has("bog")) return fh2_surface_profile(Fh2SurfaceKind::kMud);
  if (has("sand") || has("beach") || has("dune")) return fh2_surface_profile(Fh2SurfaceKind::kSand);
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
  shift::vfs::TitleUpdateMountStats tu{
      last_mount_stats_.tu_mounted,           last_mount_stats_.tu_packages_mounted, last_mount_stats_.tu_file_count,
      last_mount_stats_.tu_media_zip_members, last_mount_stats_.tu_title_id,         last_mount_stats_.tu_display_name,
      last_mount_stats_.tu_source_label,
  };
  if (!shift::vfs::mount_title_update_path(vfs, tu_path, tu, kTitleUpdateSubPriority, error)) return false;
  last_mount_stats_.tu_mounted = tu.mounted;
  last_mount_stats_.tu_packages_mounted = tu.packages_mounted;
  last_mount_stats_.tu_file_count = tu.file_count;
  last_mount_stats_.tu_media_zip_members = tu.media_zip_members;
  last_mount_stats_.tu_title_id = tu.title_id;
  last_mount_stats_.tu_display_name = std::move(tu.display_name);
  last_mount_stats_.tu_source_label = std::move(tu.source_label);
  if (out_stats) *out_stats = last_mount_stats_;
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
    const std::string prefix = iequals_ascii(base_disc_or_iso.filename().string(), "media") ? "media" : "";
    vfs.mount(std::move(m), shift::vfs::MountLayer::kBaseDisc, 0, prefix);
  } else {
    auto m = shift::vfs::XisoMount::open(base_disc_or_iso, error);
    if (!m) return false;
    vfs.mount(std::move(m), shift::vfs::MountLayer::kBaseDisc);
  }
  last_mount_stats_.base_mounted = true;

  if (state_root && !state_root->empty() && fs::is_directory(*state_root, ec)) {
    const fs::path tu_dir = *state_root / "title-update";
    if (fs::is_directory(tu_dir, ec)) (void)mount_title_update(vfs, tu_dir, nullptr, nullptr);
    const fs::path mods_dir = *state_root / "mods";
    if (fs::is_directory(mods_dir, ec)) {
      if (auto mods = shift::vfs::DirectoryMount::open(mods_dir, nullptr)) {
        vfs.mount(std::move(mods), shift::vfs::MountLayer::kUserMod);
      }
    }
  }

  if (tu_path && !tu_path->empty() && !mount_title_update(vfs, *tu_path, nullptr, error)) return false;
  if (out_stats) *out_stats = last_mount_stats_;
  return true;
}

void register_fh2_module(shift::TitleRegistry& registry) {
  registry.register_module(std::make_unique<Fh2GameModule>());
}

}  // namespace shift::games::fh2
