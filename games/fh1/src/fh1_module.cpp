#include "games/fh1/fh1_module.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <memory>

#include "fh1data/xml_audio_tuning.h"
#include "fh1data/xml_effects.h"
#include "fh1data/xml_gamemode_flow.h"
#include "fh1data/xml_surface_physics.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/codecs.h"
#include "shift/vfs/title_update_mount.h"
#include "world/world.h"

namespace shift::games::fh1 {
namespace fs = std::filesystem;

namespace {

using shift::core::iends_with_ascii;
using shift::core::iequals_ascii;
using shift::core::lower_ascii;

std::string resolve_showroom_track_name(std::string_view room) {
  const std::string rlo = lower_ascii(room);
  if (rlo.empty() || rlo == "autoshow" || rlo == "uiautoshow") return "uiautoshow";
  if (rlo == "workshop" || rlo == "garage" || rlo == "uiworkshop") return "uiworkshop";
  if (rlo == "paintshop" || rlo == "paint" || rlo == "uipaintshop") return "uipaintshop";
  return rlo;
}

bool read_vfs_text(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath, std::string& out,
                   std::string* error) {
  std::vector<uint8_t> bytes;
  if (!vfs.read_file(std::string(vpath), bytes, error)) return false;
  out.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
  return true;
}

void mount_fh1_dlc_entry(shift::vfs::VirtualFileSystem& vfs, const fs::path& entry, int32_t& pri) {
  std::error_code ec;
  if (fs::is_directory(entry, ec)) {
    if (auto dm = shift::vfs::DirectoryMount::open(entry, nullptr)) {
      vfs.mount(std::move(dm), shift::vfs::MountLayer::kDlc, pri++, "");
    }
    return;
  }
  if (!fs::is_regular_file(entry, ec)) return;
  if (auto stfs = shift::vfs::StfsMount::open(entry, nullptr)) {
    vfs.mount(stfs, shift::vfs::MountLayer::kDlc, pri++);
    for (const auto& rel : stfs->list_files("media/dlczips")) {
      if (iends_with_ascii(rel, ".zip")) {
        if (auto nz = shift::vfs::NestedZipMount::open(stfs, rel, nullptr)) {
          vfs.mount(std::move(nz), shift::vfs::MountLayer::kDlc, pri++);
        }
      }
    }
  } else if (iends_with_ascii(entry.filename().string(), ".zip")) {
    if (auto zm = shift::vfs::ZipArchiveMount::open(entry, nullptr)) {
      vfs.mount(std::move(zm), shift::vfs::MountLayer::kDlc, pri++);
    }
  }
}

}  // namespace

Fh1GameModule::Fh1GameModule()
    : desc_(shift::make_fh1_descriptor()),
      layout_(::ft360::forza360_layout_fh1()),
      restriction_rules_(shift::data::restriction_rules_fh1()) {}

shift::WorldSpawn Fh1GameModule::default_spawn() const {
  shift::WorldSpawn s;
  s.id = "festival_road";
  s.label = "Horizon Festival Reference Road";
  s.x = world::kDumpCameraX;
  s.y = 0.0;
  s.z = world::kDumpCameraZ;
  s.heading_deg = world::kDumpCameraHeading;
  s.ribbon_id = 0;
  return s;
}

std::vector<shift::WorldSpawn> Fh1GameModule::named_spawns() const {
  return {
      default_spawn(),
      {"opening_highway", "Colorado Highway Opening Start", 2002.96, 143.38, 960.00, 126.09, 0},
      {"festival_gate", "Horizon Festival Main Gate", -1360.0, 2.0, -210.0, 0.0, 0},
      {"daks_workshop", "Dak's Garage & Workshop", -1027.3, 0.0, -145.6, 0.0, 0},
      {"red_rock", "Red Rock Canyon", -5423.0, 0.0, -3181.0, 0.0, 0},
      {"rally_colorado_dirt", "Horizon Rally (ColoradoDirt)", 0.0, 0.0, 0.0, 0.0, 0},
  };
}

world::WorldManifest Fh1GameModule::default_world_manifest() const {
  return world::make_fh1_colorado_manifest();
}

world::WorldManifest Fh1GameModule::rally_world_manifest() const {
  const std::string wlo = lower_ascii(campaign_.rally_world_name);
  world::WorldManifest m;
  m.game_id = "fh1";
  m.world_name = wlo;
  m.ribbon_name = "ribbon_00";
  m.kind = world::WorldKind::kPointToPoint;
  m.bin_zip_vpath = "media/tracks/" + wlo + "/bin.zip";
  m.col_vpath = "media/tracks/" + wlo + "/ribbon_00/" + wlo + "_track_00.col";
  m.pvs_vpath = "media/tracks/" + wlo + "/ribbon_00/" + wlo + "_00.pvs";
  m.hex_vpath = "media/tracks/" + wlo + "/ribbon_00/" + wlo + "_00.hex";
  m.pvsz_lookup_vpath = "media/tracks/" + wlo + "/ribbon_00/pvszlookup_00.dat";
  m.filename_map_vpath = "media/tracks/" + wlo + "/ribbon_00/filenamemap_00.dat";
  m.track_settings_vpath = "media/tracks/" + wlo + "/tracksettings.xml";
  m.cubemap_vpath = "media/tracks/" + wlo + "/staticcarcubemap.xpr";
  m.crowd_vpath = "media/tracks/" + wlo + "/ribbon_00/" + wlo + "_00.crowd";
  m.default_spawn = {0.0f, 1.0f, 0.0f};
  m.default_heading_rad = 0.0f;
  return m;
}

world::WorldManifest Fh1GameModule::showroom_manifest(std::string_view room) const {
  const std::string rlo = resolve_showroom_track_name(room);
  world::WorldManifest m;
  m.game_id = "fh1";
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

Fh1OpeningCarSpec Fh1GameModule::opening_viper() const {
  return Fh1OpeningCarSpec{campaign_.opening_car_media, campaign_.opening_car_id, "opening_drive"};
}

Fh1OpeningCarSpec Fh1GameModule::starter_corrado() const {
  return Fh1OpeningCarSpec{campaign_.starter_career_car_media, campaign_.starter_career_car_id, "starter_career"};
}

std::vector<Fh1FestivalOutpostMeta> Fh1GameModule::festival_outposts() const {
  std::vector<Fh1FestivalOutpostMeta> out;
  out.reserve(campaign_.festival_outpost_count);
  for (uint32_t i = 1; i <= campaign_.festival_outpost_count; ++i) {
    char id_buf[32]{};
    char key_buf[48]{};
    char disp_buf[48]{};
    std::snprintf(id_buf, sizeof(id_buf), "GasStation_%02u", i);
    std::snprintf(key_buf, sizeof(key_buf), "IDS_GasStationName_%02u", i);
    std::snprintf(disp_buf, sizeof(disp_buf), "Horizon Outpost #%u", i);
    out.push_back(Fh1FestivalOutpostMeta{id_buf, static_cast<int>(i), key_buf, disp_buf});
  }
  return out;
}

std::vector<Fh1BarnFindMeta> Fh1GameModule::barn_finds() const {
  std::vector<Fh1BarnFindMeta> out;
  out.reserve(campaign_.barn_find_count);
  for (uint32_t i = 1; i <= campaign_.barn_find_count; ++i) {
    char id_buf[32]{};
    char key_buf[48]{};
    std::snprintf(id_buf, sizeof(id_buf), "barnfind_%02u", i);
    std::snprintf(key_buf, sizeof(key_buf), "IDS_BarnFind_%02u", i);
    out.push_back(Fh1BarnFindMeta{id_buf, static_cast<int>(i), key_buf});
  }
  return out;
}

std::span<const Fh1UiSceneEntry> Fh1GameModule::ui4_scene_catalog() const {
  return fh1_sp_ui4_scene_catalog();
}

bool Fh1GameModule::load_car_recording(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                       ::fh1::CarRecording& out, std::string* error) const {
  std::vector<uint8_t> bytes;
  if (!vfs.read_file(std::string(vpath), bytes, error)) return false;
  return ::fh1::parse_car_recording(bytes, out, error);
}

bool Fh1GameModule::load_surface_physics_table(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                               ::fh1::SurfacePhysicsTable& out, std::string* error) const {
  std::string xml;
  if (!read_vfs_text(vfs, vpath, xml, error)) return false;
  return ::fh1::parse_surface_physics_table(xml, out);
}

bool Fh1GameModule::load_particle_effect(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                         ::fh1::ParticleEffectSpec& out, std::string* error) const {
  std::string xml;
  if (!read_vfs_text(vfs, vpath, xml, error)) return false;
  return ::fh1::parse_particle_effect_xml(xml, out);
}

bool Fh1GameModule::load_composite_effect(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                          ::fh1::CompositeEffectSpec& out, std::string* error) const {
  std::string xml;
  if (!read_vfs_text(vfs, vpath, xml, error)) return false;
  return ::fh1::parse_composite_effect_xml(xml, out);
}

bool Fh1GameModule::load_track_effects(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                       ::fh1::TrackSystemEffects& out, std::string* error) const {
  std::string xml;
  if (!read_vfs_text(vfs, vpath, xml, error)) return false;
  return ::fh1::parse_track_effects_xml(xml, out);
}

bool Fh1GameModule::load_gamemode_state_group(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                              ::fh1::GamemodeStateGroup& out, std::string* error) const {
  std::string xml;
  if (!read_vfs_text(vfs, vpath, xml, error)) return false;
  return ::fh1::parse_gamemode_state_group_xml(xml, out);
}

bool Fh1GameModule::load_cutscene_manifest(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                           ::fh1::CutsceneManifest& out, std::string* error) const {
  std::string xml;
  if (!read_vfs_text(vfs, vpath, xml, error)) return false;
  return ::fh1::parse_cutscene_manifest_xml(xml, out);
}

bool Fh1GameModule::load_engine_audio_tuning(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                             ::fh1::EngineAudioTuningSpec& out, std::string* error) const {
  std::string xml;
  if (!read_vfs_text(vfs, vpath, xml, error)) return false;
  return ::fh1::parse_engine_audio_tuning_xml(xml, out);
}

bool Fh1GameModule::load_tire_surface_audio(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                            ::fh1::TireSurfaceAudioMap& out, std::string* error) const {
  std::string xml;
  if (!read_vfs_text(vfs, vpath, xml, error)) return false;
  return ::fh1::parse_tire_surface_audio_xml(xml, out);
}

bool Fh1GameModule::load_dialogue_script(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                         ::fh1::DialogueScriptCatalog& out, std::string* error) const {
  std::string xml;
  if (!read_vfs_text(vfs, vpath, xml, error)) return false;
  return ::fh1::parse_dialogue_script_xml(xml, out);
}

void Fh1GameModule::register_vfs_codecs(shift::vfs::ArchiveCodecRegistry& archive_codecs,
                                        shift::vfs::TextureCodecRegistry& texture_codecs) const {
  shift::vfs::register_builtin_archive_codecs(archive_codecs);
  shift::vfs::register_builtin_texture_codecs(texture_codecs);
}

bool Fh1GameModule::matches_directory(const fs::path& game_root) const {
  std::error_code ec;
  if (game_root.empty() || !fs::is_directory(game_root, ec)) return false;
  const fs::path db = ::ft360::resolve_layout_path(game_root, layout_.db_rel_path);
  const fs::path colorado_bin = ::ft360::resolve_layout_path(game_root, layout_.track_bin_zip("colorado"));
  return !db.empty() && !colorado_bin.empty();
}

bool Fh1GameModule::mount_content(shift::vfs::VirtualFileSystem& vfs, const fs::path& game_root,
                                  const shift::GameStatePaths* state_paths, std::string* error, const fs::path* tu_path,
                                  const fs::path* dlc_path) const {
  std::error_code ec;
  if (game_root.empty() || !fs::exists(game_root, ec)) {
    if (error) *error = "FH1 game root does not exist: " + game_root.string();
    return false;
  }

  // Layer 1: Base Disc (ISO or extracted directory).
  if (fs::is_regular_file(game_root, ec) && iends_with_ascii(game_root.filename().string(), ".iso")) {
    auto iso = shift::vfs::XisoMount::open(game_root, error);
    if (!iso) return false;
    vfs.mount(std::move(iso), shift::vfs::MountLayer::kBaseDisc);
  } else {
    auto dir = shift::vfs::DirectoryMount::open(game_root, error);
    if (!dir) return false;
    const std::string prefix = iequals_ascii(game_root.filename().string(), "media") ? "media" : "";
    vfs.mount(std::move(dir), shift::vfs::MountLayer::kBaseDisc, 0, prefix);
  }

  // Layer 3: Explicit Title Update v4 (ZIP / STFS / directory) when supplied.
  if (tu_path && !tu_path->empty() && fs::exists(*tu_path, ec)) {
    shift::vfs::TitleUpdateMountStats tu_stats{};
    (void)shift::vfs::mount_title_update_path(vfs, *tu_path, tu_stats, 30, nullptr);
  }

  // Layer 4: Explicit DLC path (single STFS/ZIP pack or directory of packs).
  int32_t pri = 1;
  if (dlc_path && !dlc_path->empty() && fs::exists(*dlc_path, ec)) {
    if (fs::is_regular_file(*dlc_path, ec)) {
      mount_fh1_dlc_entry(vfs, *dlc_path, pri);
    } else if (fs::is_directory(*dlc_path, ec)) {
      std::vector<fs::path> entries;
      for (const auto& e : fs::directory_iterator(*dlc_path, ec)) entries.push_back(e.path());
      std::sort(entries.begin(), entries.end());
      for (const auto& e : entries) mount_fh1_dlc_entry(vfs, e, pri);
    }
  }

  if (!state_paths) return true;

  // Layer 3b: State-root Title Update v4 media.zip (when present).
  const fs::path tu_media_zip = state_paths->updates_dir / "media.zip";
  if (fs::is_regular_file(tu_media_zip, ec)) {
    if (auto tu = shift::vfs::ZipArchiveMount::open(tu_media_zip, nullptr)) {
      vfs.mount(std::move(tu), shift::vfs::MountLayer::kTitleUpdate, 0, "media");
    }
  }

  // Layer 4b: Installed DLC directories under state_paths (sorted deterministically).
  const fs::path dlc_container = state_paths->using_legacy_fh1_layout
                                     ? (state_paths->dlc_dir / "0000000000000000" / "4D5309C9" / "00000002")
                                     : state_paths->dlc_dir;
  if (fs::is_directory(dlc_container, ec)) {
    std::vector<fs::path> dlc_dirs;
    for (const auto& entry : fs::directory_iterator(dlc_container, ec)) {
      if (entry.is_directory(ec)) dlc_dirs.push_back(entry.path());
    }
    std::sort(dlc_dirs.begin(), dlc_dirs.end());
    for (const auto& d : dlc_dirs) mount_fh1_dlc_entry(vfs, d, pri);
  }

  // Layer 5: User Mods directory (highest priority).
  if (fs::is_directory(state_paths->mods_dir, ec)) {
    if (auto mm = shift::vfs::DirectoryMount::open(state_paths->mods_dir, nullptr)) {
      vfs.mount(std::move(mm), shift::vfs::MountLayer::kUserMod, 0, "");
    }
  }

  return true;
}

void register_fh1_module(shift::TitleRegistry& registry) {
  registry.register_module(std::make_unique<Fh1GameModule>());
}

void register_all_builtin_games(shift::TitleRegistry& registry) {
  register_fh1_module(registry);
  shift::register_builtin_forza360_descriptors(registry);
}

}  // namespace shift::games::fh1
