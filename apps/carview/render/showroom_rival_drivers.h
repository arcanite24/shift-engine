// Pure C++20 rival & guest driver asset indexing, selection, and visibility
// rules derived from retail FH1 gamedb.slt (AIPlayers) and Driver.zip.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace carview::rival_drivers {

inline constexpr size_t kRivalTrafficCount = 8u;  // Driver_RivalTraffic01..08
inline constexpr uint32_t kSlotFreeRoam = 0u;     // Driver01.skinbin
inline constexpr uint32_t kSlotRace = 1u;         // Driver02.skinbin (helmet + red gloves)
inline constexpr uint32_t kSlotTraffic0 = 2u;     // DriverTraffic01.skinbin
inline constexpr uint32_t kSlotTraffic1 = 3u;     // DriverTraffic02.skinbin
inline constexpr uint32_t kSlotRivalBase = 4u;    // Driver_RivalTraffic01..08 -> slots 4..11
inline constexpr uint32_t kTotalGuestSlots = 12u;

// Verified retail gamedb.slt AIPlayers mapping (DriverModelStreet / DriverModelRace):
//   Duke(97)=01, Ramona(98)=02, Zaki(99)=03, Lee(100)=04, Hailey(101)=05,
//   Darius(102,253)=07, Marko(103)=08.
inline constexpr std::array<uint8_t, 7> kRetailNemesisRivalSlots = {0u, 1u, 2u, 3u, 4u, 6u, 7u};

// Parses `driver_rivaltraffic01<suffix>` .. `driver_rivaltraffic08<suffix>` (lowercase).
// Returns 0..7 on match, or -1 otherwise.
inline int match_rival_traffic_member(std::string_view lower_base, std::string_view suffix) {
  constexpr std::string_view kPrefix = "driver_rivaltraffic";
  if (lower_base.size() != kPrefix.size() + 2u + suffix.size()) return -1;
  if (lower_base.substr(0u, kPrefix.size()) != kPrefix) return -1;
  if (lower_base.substr(lower_base.size() - suffix.size()) != suffix) return -1;
  const char d0 = lower_base[kPrefix.size()];
  const char d1 = lower_base[kPrefix.size() + 1u];
  if (d0 != '0' || d1 < '1' || d1 > '8') return -1;
  return int(d1 - '1');
}

// Returns true when a car name indicates an open-cockpit / convertible vehicle so
// exterior driver lighting avoids zeroing out the top of the driver's head via roof occlusion.
inline bool is_open_cockpit_name(std::string_view lower_name) {
  static constexpr std::string_view kOpenTopKeys[] = {
      "spider", "spyder", "roadster", "cabrio",   "convertible", "barchetta", "speedster", "targa",      "open",
      "cobra",  "ariel",  "radical",  "caterham", "x-bow",       "xbow",      "miata",     "california",
  };
  for (std::string_view k : kOpenTopKeys) {
    if (lower_name.find(k) != std::string_view::npos) return true;
  }
  return false;
}

// Non-traffic rival/opponent cars lacking a cockpit mesh (e.g. LOD1) must NOT be skipped as
// having a baked mannequin; only skip when a baked driver part actually exists or an
// unstripped civilian traffic mannequin is present.
inline bool guest_car_has_baked_driver(bool stripped_baked_driver, bool is_traffic, bool has_baked_driver_part) {
  if (stripped_baked_driver) return false;
  if (is_traffic) return true;
  return has_baked_driver_part;
}

// Selects the guest driver VB/texture slot from built slots:
// - Civilian traffic -> DriverTraffic01/02
// - Race / Free-Roam rival/opponent -> Driver_RivalTraffic01..08 (preferring Driver02/Driver01 fallback)
inline uint32_t select_guest_driver_slot(bool is_traffic, bool in_race_mode, uint64_t hash,
                                         const std::array<bool, kTotalGuestSlots>& built) {
  if (is_traffic) {
    const uint32_t pick = kSlotTraffic0 + uint32_t((hash >> 32) & 1u);
    const uint32_t alt = (pick == kSlotTraffic0) ? kSlotTraffic1 : kSlotTraffic0;
    if (built[pick]) return pick;
    if (built[alt]) return alt;
  } else {
    const size_t start = size_t((hash >> 32) % kRivalTrafficCount);
    for (size_t k = 0u; k < kRivalTrafficCount; ++k) {
      const uint32_t slot = kSlotRivalBase + uint32_t((start + k) % kRivalTrafficCount);
      if (built[slot]) return slot;
    }
    if (in_race_mode && built[kSlotRace]) return kSlotRace;
  }
  return kSlotFreeRoam;
}

struct DriverZipMembers {
  std::string body_mem, race_body_mem, hands_mem, band_mem, tex_mem, race_tex_mem, hands_tex_mem;
  std::array<std::string, 8> wristband_tex_mem;  // [0]=DriverWristBand_D.xds, [1..7]=wristbandDiffuse1..7.xds
  std::array<std::string, 2> traffic_body_mem;
  std::array<std::string, 2> traffic_tex_mem;
  std::array<std::string, kRivalTrafficCount> rival_body_mem;
  std::array<std::string, kRivalTrafficCount> rival_tex_mem;
};

inline void classify_driver_zip_member(DriverZipMembers& out, std::string_view lower_base,
                                       const std::string& raw_name) {
  if (lower_base.ends_with(".skinbin")) {
    if (int ri = match_rival_traffic_member(lower_base, ".skinbin"); ri >= 0) {
      out.rival_body_mem[size_t(ri)] = raw_name;
    } else if (lower_base == "driverhands01.skinbin" ||
               (out.hands_mem.empty() && lower_base.find("driverhands") != std::string_view::npos)) {
      out.hands_mem = raw_name;
    } else if (lower_base == "driverwristband.skinbin" ||
               (out.band_mem.empty() && lower_base.find("wrist") != std::string_view::npos)) {
      out.band_mem = raw_name;
    } else if (lower_base == "drivertraffic01.skinbin") {
      out.traffic_body_mem[0] = raw_name;
    } else if (lower_base == "drivertraffic02.skinbin") {
      out.traffic_body_mem[1] = raw_name;
    } else if (lower_base == "driver01.skinbin") {
      out.body_mem = raw_name;
    } else if (lower_base == "driver02.skinbin") {
      out.race_body_mem = raw_name;
      if (out.body_mem.empty()) out.body_mem = raw_name;
    } else if (out.body_mem.empty() && lower_base.starts_with("driver") &&
               lower_base.find("temp") == std::string_view::npos &&
               lower_base.find("hands") == std::string_view::npos &&
               lower_base.find("wrist") == std::string_view::npos &&
               lower_base.find("left") == std::string_view::npos &&
               lower_base.find("traffic") == std::string_view::npos) {
      out.body_mem = raw_name;
    }
  } else if (lower_base.ends_with(".xds")) {
    if (int ri = match_rival_traffic_member(lower_base, "_d.xds"); ri >= 0) {
      out.rival_tex_mem[size_t(ri)] = raw_name;
    } else if (lower_base == "driverwristband_d.xds") {
      out.wristband_tex_mem[0] = raw_name;
    } else if (lower_base.size() == 21u && lower_base.starts_with("wristbanddiffuse") && lower_base[16] >= '1' &&
               lower_base[16] <= '7') {
      out.wristband_tex_mem[size_t(lower_base[16] - '0')] = raw_name;
    } else if (lower_base == "driver01_d.xds") {
      out.tex_mem = raw_name;
    } else if (out.tex_mem.empty() && lower_base == "basicdiffuse01.xds") {
      out.tex_mem = raw_name;
    } else if (lower_base == "diffuseapendages01.xds" ||
               (out.hands_tex_mem.empty() && lower_base.find("apendages") != std::string_view::npos &&
                lower_base.find("nml") == std::string_view::npos &&
                lower_base.find("norm") == std::string_view::npos)) {
      out.hands_tex_mem = raw_name;
    } else if (lower_base == "driver02_d.xds" || (out.race_tex_mem.empty() && lower_base == "basicdiffuse02.xds")) {
      out.race_tex_mem = raw_name;
      if (out.tex_mem.empty()) out.tex_mem = raw_name;
    } else if (lower_base == "drivertraffic01_d.xds") {
      out.traffic_tex_mem[0] = raw_name;
    } else if (lower_base == "drivertraffic02_d.xds") {
      out.traffic_tex_mem[1] = raw_name;
    } else if (out.tex_mem.empty() && lower_base.find("driver") != std::string_view::npos &&
               lower_base.find("traffic") == std::string_view::npos &&
               lower_base.find("_d.") != std::string_view::npos) {
      out.tex_mem = raw_name;
    }
  }
}

inline uint64_t hash_guest_driver_car(uintptr_t ptr, bool has_paint, const float paint_rgb[3]) {
  uint64_t h = uint64_t(ptr) * 0x9e3779b97f4a7c15ull;
  if (has_paint) {
    h ^= uint64_t(std::lround(paint_rgb[0] * 255.0f)) * 0xbf58476d1ce4e5b9ull;
    h ^= uint64_t(std::lround(paint_rgb[1] * 255.0f)) * 0x94d049bb133111ebull;
    h ^= uint64_t(std::lround(paint_rgb[2] * 255.0f)) * 0x517cc1b727220a95ull;
  }
  return h;
}

inline void clamp_seat_to_bounds(std::array<float, 3>& seat, float head_above_pivot_y, float min_y, float max_y) {
  const float floor_limit = min_y + 0.30f;
  if (seat[1] < floor_limit) seat[1] = floor_limit;
  const float head_top_y = seat[1] + head_above_pivot_y;
  const float roof_limit = max_y - 0.13f;
  if (head_top_y > roof_limit) seat[1] -= (head_top_y - roof_limit);
}

}  // namespace carview::rival_drivers
