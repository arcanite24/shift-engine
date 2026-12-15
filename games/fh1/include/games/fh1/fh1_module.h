// Forza Horizon 1 (Xbox 360) game module cartridge (ARCH-03, ARCH-04).
//
// Encapsulates FH1's GameDescriptor, Forza360Layout, Colorado spawns & world
// manifests, EventRestrictions ruleset, campaign/expansion metadata, and VFS
// content mounting behind shift::IGameModule. Zero libraries under libs/
// depend on games/fh1, and shift_game_fh1 remains completely headless with
// zero apps/carview dependencies.
#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "data/event_restrictions.h"
#include "fh1data/car_recording.h"
#include "forzatech360/layout.h"
#include "games/fh1/fh1_ui_catalog.h"
#include "shift/game_module.h"
#include "shift/title_registry.h"
#include "shift/vfs/vfs.h"
#include "world/world_backend.h"

namespace fh1 {
struct SurfacePhysicsTable;
struct ParticleEffectSpec;
struct CompositeEffectSpec;
struct TrackSystemEffects;
struct GamemodeStateGroup;
struct CutsceneManifest;
struct EngineAudioTuningSpec;
struct TireSurfaceAudioMap;
struct DialogueScriptCatalog;
}  // namespace fh1

namespace shift::vfs {
class ArchiveCodecRegistry;
class TextureCodecRegistry;
}  // namespace shift::vfs

namespace shift::games::fh1 {

struct Fh1OpeningCarSpec {
  std::string media_name;
  int car_id = 0;
  std::string role;
};

struct Fh1FestivalOutpostMeta {
  std::string id;        // e.g. "GasStation_01"
  int index = 0;         // 1..10
  std::string name_key;  // e.g. "IDS_GasStationName_01"
  std::string display_name;
};

struct Fh1BarnFindMeta {
  std::string id;        // e.g. "barnfind_01"
  int index = 0;         // 1..9
  std::string name_key;  // e.g. "IDS_BarnFind_01"
};

struct Fh1CampaignConfig {
  std::string opening_car_media = "VIP_Viper_13";
  int opening_car_id = 1544;
  std::string starter_career_car_media = "VW_Corrado_95";
  int starter_career_car_id = 309;
  int qualify_route_id = 16;
  std::string default_free_roam_car_media = "NIS_SkylineGTRVSpecII_02";
  std::string main_world_name = "colorado";
  std::string rally_world_name = "ColoradoDirt";
  uint32_t wristband_levels = 7;
  uint32_t discount_sign_count = 100;
  uint32_t barn_find_count = 9;
  uint32_t festival_outpost_count = 10;
  bool supports_rally_expansion = true;
  bool supports_1000_club = true;
};

class Fh1GameModule final : public shift::IGameModule {
 public:
  Fh1GameModule();

  const shift::GameDescriptor& descriptor() const override { return desc_; }
  shift::WorldSpawn default_spawn() const override;
  std::vector<shift::WorldSpawn> named_spawns() const override;
  std::string default_car_media_name() const override { return campaign_.default_free_roam_car_media; }
  std::string default_world_name() const override { return campaign_.main_world_name; }
  bool matches_directory(const std::filesystem::path& game_root) const override;
  bool playable_runtime_ready() const override { return true; }

  const ::ft360::Forza360Layout& layout() const { return layout_; }
  const shift::data::RestrictionRuleTable& restriction_rules() const { return restriction_rules_; }
  const Fh1CampaignConfig& campaign_config() const { return campaign_; }

  // World & hub showroom manifests (Colorado, Horizon Rally ColoradoDirt, Autoshow/Workshop/Paintshop).
  world::WorldManifest default_world_manifest() const;
  world::WorldManifest rally_world_manifest() const;
  world::WorldManifest showroom_manifest(std::string_view room = "autoshow") const;

  // Canonical FH1 Colorado opening, festival outpost, and barn-find metadata (headless).
  Fh1OpeningCarSpec opening_viper() const;
  Fh1OpeningCarSpec starter_corrado() const;
  std::vector<Fh1FestivalOutpostMeta> festival_outposts() const;
  std::vector<Fh1BarnFindMeta> barn_finds() const;
  std::span<const Fh1UiSceneEntry> ui4_scene_catalog() const;

  // Parses a recorded AI/showcase vehicle trajectory from the mounted VFS.
  bool load_car_recording(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath, ::fh1::CarRecording& out,
                          std::string* error = nullptr) const;

  // Parses FH1 retail XML schemas from the mounted VFS (physics surfaces,
  // particle/composite/track effects, gamemode flows/cutscenes, audio tuning).
  bool load_surface_physics_table(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                  ::fh1::SurfacePhysicsTable& out, std::string* error = nullptr) const;
  bool load_particle_effect(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                            ::fh1::ParticleEffectSpec& out, std::string* error = nullptr) const;
  bool load_composite_effect(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                             ::fh1::CompositeEffectSpec& out, std::string* error = nullptr) const;
  bool load_track_effects(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                          ::fh1::TrackSystemEffects& out, std::string* error = nullptr) const;
  bool load_gamemode_state_group(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                 ::fh1::GamemodeStateGroup& out, std::string* error = nullptr) const;
  bool load_cutscene_manifest(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                              ::fh1::CutsceneManifest& out, std::string* error = nullptr) const;
  bool load_engine_audio_tuning(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                ::fh1::EngineAudioTuningSpec& out, std::string* error = nullptr) const;
  bool load_tire_surface_audio(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                               ::fh1::TireSurfaceAudioMap& out, std::string* error = nullptr) const;
  bool load_dialogue_script(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                            ::fh1::DialogueScriptCatalog& out, std::string* error = nullptr) const;

  // Registers built-in ForzaTech 360 archive and texture codecs for FH1 VFS mounts.
  void register_vfs_codecs(shift::vfs::ArchiveCodecRegistry& archive_codecs,
                           shift::vfs::TextureCodecRegistry& texture_codecs) const;

  // Mounts FH1 Base Disc (directory or XISO), optional Title Update v4 (explicit path or
  // state_paths/updates_dir/media.zip), installed DLC folders/STFS packs, and user mods into `vfs`.
  bool mount_content(shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& game_root,
                     const shift::GameStatePaths* state_paths = nullptr, std::string* error = nullptr,
                     const std::filesystem::path* tu_path = nullptr,
                     const std::filesystem::path* dlc_path = nullptr) const;

 private:
  shift::GameDescriptor desc_;
  ::ft360::Forza360Layout layout_;
  shift::data::RestrictionRuleTable restriction_rules_;
  Fh1CampaignConfig campaign_;
};

// Registers the playable FH1 cartridge into `registry`.
void register_fh1_module(shift::TitleRegistry& registry);

// Registers FH1 plus the built-in FH2/FM3/FM4 descriptor modules into `registry`.
void register_all_builtin_games(shift::TitleRegistry& registry);

}  // namespace shift::games::fh1
