// Native static HUD POI & hub proximity loader parsed from mounted track GameObjs.xml.
#pragma once

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace shift::forzatech_render {

struct StaticHudPoi {
  double x = 0.0;
  double z = 0.0;
  float y = 0.0f;
  uint8_t icon_id = 7u;
  float prompt_radius_m = 0.0f;
  std::string title;
  std::string action;
};

namespace hud_poi_detail {

inline bool parse_xml_float_attr(std::string_view tag, std::string_view attr, float& out) {
  const size_t p = tag.find(attr);
  if (p == std::string_view::npos) return false;
  const size_t q0 = tag.find('"', p + attr.size());
  if (q0 == std::string_view::npos) return false;
  const size_t q1 = tag.find('"', q0 + 1u);
  if (q1 == std::string_view::npos || q1 <= q0 + 1u) return false;
  char buf[32];
  const size_t n = std::min(q1 - q0 - 1u, sizeof(buf) - 1u);
  std::memcpy(buf, tag.data() + q0 + 1u, n);
  buf[n] = '\0';
  char* endp = nullptr;
  const float v = std::strtof(buf, &endp);
  if (endp == buf || !std::isfinite(v)) return false;
  out = v;
  return true;
}

inline uint64_t poi_cell_key(float x, float z, float cell_m) {
  const int32_t ix = int32_t(std::floor(x / cell_m));
  const int32_t iz = int32_t(std::floor(z / cell_m));
  return (uint64_t(uint32_t(ix)) << 32) | uint64_t(uint32_t(iz));
}

inline std::string hub_prompt_title(std::string_view gid) {
  if (gid == "festival_destination_hub") return "HORIZON|FESTIVAL";
  if (gid == "sisteron_destination_hub") return "SISTERON|HUB";
  if (gid == "eastnice_destination_hub" || gid == "westnice_destination_hub") return "NICE|HUB";
  if (gid == "montichello_destination_hub") return "MONTELINO|HUB";
  if (gid == "sangimignano_destination_hub") return "SAN GIOVANNI|HUB";
  if (gid == "antrani_destination_hub") return "CASTELLETTO|HUB";
  const size_t suffix = gid.find("_destination_hub");
  const std::string_view stem = (suffix != std::string_view::npos && suffix > 0u) ? gid.substr(0u, suffix) : gid;
  return shift::core::upper_ascii(stem) + "|HUB";
}

}  // namespace hud_poi_detail

inline void load_static_hud_pois_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const std::string& world_name,
                                          const std::string& default_world, std::vector<StaticHudPoi>& out) {
  out.clear();
  const std::string wlo = shift::core::lower_ascii(world_name.empty() ? default_world : world_name);
  const std::string dlo = shift::core::lower_ascii(default_world.empty() ? std::string("colorado") : default_world);
  std::vector<uint8_t> bytes;
  if (!vfs.read_file("media/tracks/" + wlo + "/ribbon_00/gameobjs.xml", bytes) &&
      !vfs.read_file("media/tracks/" + dlo + "/ribbon_00/gameobjs.xml", bytes)) {
    return;
  }
  const std::string_view gv(reinterpret_cast<const char*>(bytes.data()), bytes.size());
  std::unordered_set<uint64_t> seen_hubs;
  std::unordered_set<uint64_t> seen_other;
  std::unordered_set<uint64_t> seen_speed_cams;
  size_t gp = 0u;
  while ((gp = gv.find("GameplayID=\"", gp)) != std::string_view::npos) {
    const size_t g0 = gp + 12u;
    const size_t g1 = gv.find('"', g0);
    if (g1 == std::string_view::npos) break;
    gp = g1 + 1u;
    const std::string gid = shift::core::lower_ascii(gv.substr(g0, g1 - g0));
    const bool is_hub = (gid.find("destination_hub") != std::string::npos);
    const bool is_race = (gid.size() >= 2u && gid[0] == 'e' && std::isdigit(static_cast<unsigned char>(gid[1])) &&
                          gid.rfind("e3", 0) != 0);
    const bool is_bucket =
        (gid.size() >= 3u && gid[0] == 'b' && gid[1] == 'l' && std::isdigit(static_cast<unsigned char>(gid[2])));
    const bool is_speed_cam = (gid.rfind("speedcamerazone_", 0) == 0);
    if (!is_hub && !is_race && !is_bucket && !is_speed_cam) continue;
    const size_t ptag = gv.find("<Pos ", gp);
    if (ptag == std::string_view::npos || ptag - gp > 256u) continue;
    const size_t pend = gv.find('>', ptag);
    if (pend == std::string_view::npos) break;
    const std::string_view tag = gv.substr(ptag, pend - ptag + 1u);
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (!hud_poi_detail::parse_xml_float_attr(tag, "x=", x) || !hud_poi_detail::parse_xml_float_attr(tag, "y=", y) ||
        !hud_poi_detail::parse_xml_float_attr(tag, "z=", z)) {
      continue;
    }
    if (std::fabs(x) < 1.0f && std::fabs(z) < 1.0f) continue;
    if (is_hub) {
      if (!seen_hubs.insert(hud_poi_detail::poi_cell_key(x, z, 28.0f)).second) continue;
      out.push_back({double(x), double(z), y, 0u, 34.0f, hud_poi_detail::hub_prompt_title(gid), "Enter Now"});
    } else if (is_speed_cam) {
      if (!seen_speed_cams.insert(hud_poi_detail::poi_cell_key(x, z, 45.0f)).second) continue;
      out.push_back({double(x), double(z), y, 10u, 0.0f, {}, {}});
    } else {
      if (!seen_other.insert(hud_poi_detail::poi_cell_key(x, z, 18.0f)).second) continue;
      const uint8_t icon = is_bucket ? 9u : 7u;
      if (is_race && gid == "e443") {
        out.push_back({double(x), double(z), y, icon, 20.0f, "SISTERON|CITADEL CIRCUIT", "Enter Race"});
      } else {
        out.push_back({double(x), double(z), y, icon, 0.0f, {}, {}});
      }
    }
  }
}

}  // namespace shift::forzatech_render
