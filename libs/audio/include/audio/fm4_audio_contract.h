// FM4 native audio contract: 20-category live mixer mapping (including gameActiveAero),
// retail AudioEngineConfig.xml / ungrouped AudioMixerSnapshots.xml parsing, and 100% VFS
// resolution of FM4 Homespace/Autovista, VO_DLC, and Disc 1 FEV1 0x00400000 audio banks.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "audio/snapshots.h"

namespace shift::vfs {
class VirtualFileSystem;
}  // namespace shift::vfs

namespace audio {

struct XmlNode;

inline constexpr size_t kFm4AudioCategoryCount = 20u;
inline constexpr uint32_t kFm4FevVersion = 0x00400000u;

struct Fm4AudioCategorySpec {
  size_t index = 0u;
  const char* config_attr = "";
  float retail_default = 1.0f;
  Category matrix_category = Category::kFocusCar;
  bool isolate_in_native_driving = true;  // false for MenuMusic / MenuMovieMusic / MenuUI / GameUI / DefaultCue
};

struct Fm4AudioConfigGains {
  std::array<float, kFm4AudioCategoryCount> gains{};
  float car_on_car_collision_mod = 6.0f;
  float car_bottomout_collision_val = 4.0f;
  bool parsed = false;
};

struct Fm4AudioVfsLayout {
  std::vector<std::string> homespace_track_zips;
  std::string homespace_env_fev;
  std::string homespace_car_audio_xml;
  std::string homespace_env_audio_xml;
  std::string homespace_car_vo_xml;
  std::string autovista_car_fev;
  std::string autovista_car_vo_fev;
  std::string vo_dlc_fev;
  std::string tires_fev;
  std::string active_aero_fev;
  std::string ie_music_fev;
  std::string disc2_music_fev;
  std::string env_layer_mapping_xml;
  std::string race_layer1_xml;
  std::string race_layer2_xml;
};

// Complete 20-category FM4 audio mixer table (gamePlayerEngine..defaultAudioCue, with gameActiveAero at slot 9).
std::span<const Fm4AudioCategorySpec> fm4_audio_category_specs() noexcept;

// Retail FM4 Homespace & Autovista studio track directory keys (lowercase VFS keys).
std::span<const std::string_view> fm4_homespace_studio_track_keys() noexcept;

// Parses FM4 retail AudioEngineConfig.xml into all 20 category gains + collision scalars.
bool parse_fm4_audio_engine_config(std::string_view xml, Fm4AudioConfigGains& out);

// Maps FM4's 20-category live gains + VO ducking scalar [0..1] into the 22-category SnapshotMatrix layout.
// Preserves menu/UI/VO categories clear of world VO ducking and combines gameActiveAero onto active_aero_out.
void map_fm4_auth_category_gains(std::span<const float> fm4_gains, float vo_duck_scalar,
                                 std::array<float, kCategories>& out_matrix_gains,
                                 float* active_aero_out = nullptr) noexcept;

// SnapshotMatrix::parse helpers supporting both FH1/FH2 grouped XML and FM4 ungrouped XML
// (<Crash>, <Topspeed>, <EnterZone>, <ExitZone>, top-level <MusicHighpass>).
bool consume_snapshot_dynamics_node(const XmlNode& child, DynamicsData& dynamics);
bool resolve_snapshot_node_group(const XmlNode& child, DynamicsData& dynamics, SnapshotGroup& out_group);

// Resolves FM4 Homespace/Autovista, per-car Autovista banks, Porsche VO_DLC.fev, and Disc 1
// soundtrack/tires FEV1 0x00400000 paths strictly through VirtualFileSystem (zero resolve_host_path).
Fm4AudioVfsLayout resolve_fm4_audio_vfs_paths(const shift::vfs::VirtualFileSystem& vfs, std::string_view car_media,
                                              std::string_view lang = "EN");

}  // namespace audio
