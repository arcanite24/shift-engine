// Exterior-vs-cockpit part partitioning and LOD-group visibility predicates (title-agnostic).
#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "shift/core/string_utils.h"

namespace carview {

// Draw::lod_group tags (shared between Showroom draw assembly, color/Z-prepass, and shadows).
inline constexpr uint8_t kLodGroupShared = 0u;
inline constexpr uint8_t kLodGroupLod0Body = 1u;
inline constexpr uint8_t kLodGroupLod1Drive = 2u;
inline constexpr uint8_t kLodGroupLod0Cockpit = 3u;
inline constexpr uint8_t kLodGroupCockpitOnly = 4u;   // _cockpit.carbin part shadowed by exterior counterpart
inline constexpr uint8_t kLodGroupExteriorOnly = 5u;  // .carbin exterior part shadowed by cockpit counterpart

// Returns true when a car draw with `lod_group` must be skipped for the active camera/LOD mode.
inline bool showroom_lod_group_skipped(uint8_t lod_group, bool have_drive_lod1, bool use_drive_lod1,
                                       bool cockpit_camera_active) {
  if (lod_group == kLodGroupCockpitOnly) return !cockpit_camera_active;
  if (lod_group == kLodGroupExteriorOnly) return cockpit_camera_active || (have_drive_lod1 && use_drive_lod1);
  if (!have_drive_lod1) return false;
  return use_drive_lod1 ? (lod_group == kLodGroupLod0Body || lod_group == kLodGroupLod0Cockpit)
                        : (lod_group == kLodGroupLod1Drive);
}

// Result of partitioning cockpit-model parts against the LOD0 body and LOD1-5 exterior models.
struct CockpitExteriorSplit {
  std::vector<std::string> shared_cockpit_parts;  // cockpit parts with no exterior counterpart
  std::vector<std::string> cockpit_only_parts;    // cockpit parts drawn only when cockpit camera is active (group 4)
  std::vector<std::string> exterior_only_parts;   // exterior parts drawn only outside cockpit camera (group 5)
  std::set<std::string> split_lower_names;        // lower-case names handled by the split (skip in stand-ins)
};

// Returns true for parts authored in `_cockpit.carbin` that have distinct exterior counterparts
// in `.carbin`: cabin-interior meshes (`interior`, `seatL`/`seatR`, `steering_wheel`) and
// headlamp housings (`headlightL`/`headlightR`, where retail exterior driving renders `.carbin`
// LOD1 + `lights.xds`, e.g. VIP_Viper_13's black DRL strip + ribbed bezel vs white `lights_LOD0.xds`),
// while keeping shared LOD0 bodywork/glass/mirrors (`hooda`, `glassF`, `mirrorL`/`mirrorR`) at LOD0.
inline bool is_cabin_interior_split_part(std::string_view lower_name) {
  return lower_name == "interior" || lower_name.rfind("interior", 0) == 0 || lower_name == "dash" ||
         lower_name.rfind("dash", 0) == 0 || lower_name == "console" || lower_name.rfind("console", 0) == 0 ||
         lower_name == "cockpit" || lower_name.rfind("cockpit", 0) == 0 || lower_name == "steering_wheel" ||
         lower_name == "seatl" || lower_name == "seatr" || lower_name.rfind("seat", 0) == 0 ||
         lower_name == "headlightl" || lower_name == "headlightr";
}

// Partitions real cockpit parts that are absent from `body_real` into:
// - `cockpit_only_parts` + matching `exterior_only_parts` when the part is a cabin-interior
//   mesh and `exterior` also provides a real mesh for that part (e.g. FM3 FOR_Fiesta_09
//   `[19] interior` in `_cockpit.carbin` vs dark `[24] interior` in exterior `.carbin`), so
//   exterior chase/showroom views never leak bright cockpit consoles through windows while
//   cockpit view renders the full high-detail `_cockpit.carbin` interior;
// - `shared_cockpit_parts` for LOD0 bodywork/glass/mirrors authored in `_cockpit.carbin`
//   (`hooda`, `glassF`, `mirrorL`/`mirrorR`) and cockpit-only parts absent from `exterior`.
template <typename PartT, typename PlaceholderFn, typename HiddenFn>
CockpitExteriorSplit partition_cockpit_exterior_parts(
    const std::vector<PartT>& cockpit_parts, const std::vector<PartT>* exterior_parts,
    const std::set<std::string>& body_names, const std::set<std::string>& body_real, PlaceholderFn&& is_placeholder,
    HiddenFn&& is_hidden, std::vector<std::string>* skipped_out = nullptr, const std::string& cockpit_model_name = {}) {
  CockpitExteriorSplit out;
  std::set<std::string> ext_real;
  if (exterior_parts) {
    for (const auto& ep : *exterior_parts) {
      if (!is_placeholder(ep)) ext_real.insert(shift::core::lower_ascii(ep.name));
    }
  }
  for (const auto& p : cockpit_parts) {
    const std::string n = shift::core::lower_ascii(p.name);
    const bool needle = shift::core::iends_with_ascii(n, "_mid") || shift::core::iends_with_ascii(n, "_max");
    if (needle || is_placeholder(p) || is_hidden(n)) {
      if (skipped_out) skipped_out->push_back(cockpit_model_name + "/" + p.name);
      continue;
    }
    if (body_real.count(n) != 0u) {
      if (skipped_out) skipped_out->push_back(cockpit_model_name + "/" + p.name);
      continue;
    }
    if (is_cabin_interior_split_part(n) && ext_real.count(n) != 0u) {
      out.cockpit_only_parts.push_back(p.name);
      out.split_lower_names.insert(n);
      continue;
    }
    if (body_names.count(n) != 0u) {
      if (skipped_out) skipped_out->push_back(cockpit_model_name + "/" + p.name);
      continue;
    }
    out.shared_cockpit_parts.push_back(p.name);
  }
  if (exterior_parts && !out.split_lower_names.empty()) {
    std::set<std::string> added_ext;
    for (const auto& ep : *exterior_parts) {
      if (is_placeholder(ep)) continue;
      const std::string n = shift::core::lower_ascii(ep.name);
      if (out.split_lower_names.count(n) != 0u && added_ext.insert(n).second)
        out.exterior_only_parts.push_back(ep.name);
    }
  }
  return out;
}

}  // namespace carview
