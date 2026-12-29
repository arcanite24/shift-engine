// FM4 circuit track manifest & TU v4 patch/Multi-TOD resolution helpers.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "forzatech360/placements.h"
#include "shift/vfs/vfs.h"
#include "world/world_backend.h"

namespace world {

// Builds a canonical Forza Motorsport 4 circuit track manifest, supporting both forward
// (`ribbon_00`..`ribbon_15`) and reverse (`ribbon_07_r`..`ribbon_13_r`) ribbons,
// FM4 `<track>_track_<NN>.crowd` naming, `.pvspatch`, `patch_bin/`, per-ribbon `*.sh`,
// and discrete Multi-TOD `TrackSettings<tod_index>.xml` / `staticCarCubemap<tod_index>.xpr`.
WorldManifest make_fm4_circuit_manifest(std::string_view track_name, std::string_view ribbon = "ribbon_00",
                                        uint32_t tod_index = 0u);

// Resolves FM4/FM3 TrackSettings*.xml & staticCarCubemap*.xpr using exact TU4 discrete
// TimeOfDayIndex lookup order (`Ribbon_XX/TrackSettings%d.xml` -> `Ribbon_XX/TrackSettings.xml`
// -> `<track>/TrackSettings%d.xml` -> `<track>/TrackSettings.xml` -> `Tracks/TrackSettings.xml`).
void resolve_circuit_track_settings_and_cubemap(const shift::vfs::VirtualFileSystem& vfs, WorldManifest& manifest,
                                                CircuitTrackLighting& out_lighting);

// Loads and applies optional `.pvspatch` onto `pvs_table` when `manifest.pvs_patch_vpath` exists.
bool apply_fm4_pvs_patch_if_present(const shift::vfs::VirtualFileSystem& vfs, const WorldManifest& manifest,
                                    ft360::PvsObjectTable& pvs_table);

// Indexes TU4 `patch_bin/` override files (`.bix`, `.stx.bin`, `.rmb.bin`) into `loose_basename_map`
// and `zip_tex_map`, and builds the merged `.rmb.bin` member list (bin.zip + patch_bin overrides/additions).
std::vector<std::string> collect_circuit_rmb_members(const shift::vfs::VirtualFileSystem& vfs,
                                                     const shift::vfs::StreamingZipArchive* bin_zip,
                                                     const WorldManifest& manifest,
                                                     const std::vector<std::string>& loose_rmb_list,
                                                     std::unordered_map<std::string, std::string>& loose_basename_map,
                                                     std::unordered_map<uint32_t, std::string>& zip_tex_map);

// Reads an `.rmb.bin` chunk, checking VFS `patch_bin/` overrides strictly BEFORE `bin_zip`.
bool read_circuit_rmb_with_patch_override(const shift::vfs::VirtualFileSystem& vfs,
                                          const shift::vfs::StreamingZipArchive* bin_zip, const WorldManifest& manifest,
                                          const std::unordered_map<std::string, std::string>& loose_basename_map,
                                          const std::string& member, std::vector<uint8_t>& out_bytes);

// Filters FM4 multi-ToD tracks containing multiple overlapping `SKY_DIFF_1` sky domes so only the single
// active dome selected by `TrackSettings*.xml` `<SkyboxIndex>` remains (eliminating dome Z-fighting).
void filter_fm4_active_skybox_batches(std::vector<WorldVisualBatch>& batches, const CircuitTrackLighting& lighting);

// Parses retail FM4 TrackSettings*.xml <filmicTone>, <ToneMapAdaptiveExposure>,
// <ToneMapCockpitExposure>, <DesaturateAmount>, and <bloomPersist>.
bool parse_fm4_filmic_tonemap_xml(std::string_view clean_xml, CircuitTrackLighting& out);

}  // namespace world
