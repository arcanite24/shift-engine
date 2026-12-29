#include "titles/shared/forzatech_car_filter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>

#include "shift/core/string_utils.h"

namespace carview {
namespace {

std::string basename_lower(std::string_view p) {
  const size_t s = p.find_last_of("/\\");
  return shift::core::lower_ascii((s == std::string_view::npos) ? p : p.substr(s + 1u));
}

bool parse_upgrade_family(std::string_view base, std::string& out_family, std::string& out_suffix) {
  // Exhaust letter variants: exhaust[lr]?[a-z]
  if (base.rfind("exhaust", 0) == 0) {
    const size_t rem = base.size() - 7u;
    if (rem == 1u && base[7] >= 'a' && base[7] <= 'z') {
      out_family = "exhaust";
      out_suffix = std::string(1u, base[7]);
      return true;
    }
    if (rem == 2u && (base[7] == 'l' || base[7] == 'r') && base[8] >= 'a' && base[8] <= 'z') {
      out_family = std::string(base.substr(0, 8u));
      out_suffix = std::string(1u, base[8]);
      return true;
    }
  }
  // Standard Forza List_PartsStrings upgrade families (matching FH1 showroom_core.cpp).
  static constexpr std::array<std::string_view, 20> kFamilies = {
      "bumperframef", "bumperframer", "bumperf",  "bumperr", "skirtl",  "skirtr",   "wingcenter",
      "wingendl",     "wingendr",     "wing",     "spoiler", "hood",    "rollcage", "fenderfl",
      "fenderfr",     "fenderrl",     "fenderrr", "fenderl", "fenderr", "fender",
  };
  for (std::string_view fam : kFamilies) {
    if (base.size() <= fam.size() || base.compare(0, fam.size(), fam) != 0) continue;
    const std::string_view suf = base.substr(fam.size());
    // Stock left/right fenders (`fenderL` / `fenderR`) are sided base parts, not upgrade variants.
    if (fam == "fender" && (suf == "l" || suf == "r")) continue;
    if ((suf.size() == 1u && suf[0] >= 'a' && suf[0] <= 'z') || suf == "race") {
      out_family = std::string(fam);
      out_suffix = std::string(suf);
      return true;
    }
  }
  return false;
}

bool is_broken_glass_variant(std::string_view base) {
  if ((base.rfind("glass", 0) != 0 && base.rfind("lexan", 0) != 0) || base.size() <= 5u || base.back() != 'b') {
    return false;
  }
  for (size_t i = 5u; i + 1u < base.size(); ++i) {
    const char c = base[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) return false;
  }
  return true;
}

std::string canonical_shell_key(std::string_view name) {
  std::string lo = shift::core::lower_ascii(name);
  std::string fam, suf;
  if (parse_upgrade_family(lo, fam, suf)) return fam;
  return lo;
}

}  // namespace

void CarUpgradeFilter::index_carbin(const fh1::Carbin& cb) {
  for (const auto& p : cb.parts) {
    if (!p.empty_box()) present_lower_parts.insert(shift::core::lower_ascii(p.name));
  }
}

bool CarUpgradeFilter::should_skip_upgrade_variant(std::string_view part_name) const {
  const std::string base = shift::core::lower_ascii(part_name);
  if (base.empty()) return true;
  if (is_broken_glass_variant(base)) return true;

  std::string family;
  std::string suffix;
  if (!parse_upgrade_family(base, family, suffix)) return false;

  // Always hide rollcage & explicit race kits in stock configuration.
  if (family == "rollcage" || suffix == "race") return true;
  // If an unsuffixed stock part exists in this family (e.g. `bumperf`, `hood`, `wing`),
  // skip all lettered upgrade kits (`bumperfa`, `bumperfb`, ...).
  if (present_lower_parts.count(family) > 0u) return true;
  // Otherwise (e.g. `exhausta`/`exhaustb` or `hooda`/`hoodb` with no unsuffixed stock),
  // keep strictly the first variant ('a') and skip 'b'..'z'.
  return suffix != "a";
}

bool is_stub_carbin_pool(const fh1::CarbinPool& pool) {
  const size_t n = pool.vertices.size();
  if (n <= 6u) return true;
  if (n > 24u) return false;
  // Check if all vertices sit on the pool's AABB corners (stand-in cube/box).
  std::array<int32_t, 3> lo = {pool.vertices[0].position[0], pool.vertices[0].position[1],
                               pool.vertices[0].position[2]};
  std::array<int32_t, 3> hi = lo;
  for (const auto& v : pool.vertices) {
    for (int k = 0; k < 3; ++k) {
      lo[size_t(k)] = std::min(lo[size_t(k)], int32_t(v.position[size_t(k)]));
      hi[size_t(k)] = std::max(hi[size_t(k)], int32_t(v.position[size_t(k)]));
    }
  }
  if (n == 17u) {
    const int32_t dx = hi[0] - lo[0], dy = hi[1] - lo[1], dz = hi[2] - lo[2];
    const int32_t span_max = std::max({dx, dy, dz});
    const int32_t span_min = std::min({dx, dy, dz});
    if (span_max > 0 && (span_max - span_min) * 10 <= span_max) return true;
  }
  for (const auto& v : pool.vertices) {
    for (int k = 0; k < 3; ++k) {
      if (std::abs(int32_t(v.position[size_t(k)]) - lo[size_t(k)]) > 4 &&
          std::abs(int32_t(v.position[size_t(k)]) - hi[size_t(k)]) > 4) {
        return false;
      }
    }
  }
  return true;
}

uint32_t choose_best_carbin_lod(const fh1::CarbinPart& part, bool* out_rejected_coarse_lod0) {
  if (out_rejected_coarse_lod0) *out_rejected_coarse_lod0 = false;
  std::set<uint32_t> lods;
  for (const auto& sub : part.subsections) {
    if (!sub.indices.empty()) lods.insert(sub.lod);
  }
  if (lods.empty()) return 0xFFFFFFFFu;

  const bool has_lod0 = lods.count(0u) > 0u && !part.lod0_pool.vertices.empty();
  const bool has_higher = lods.size() > (has_lod0 ? 1u : 0u) && !part.lod_pool.vertices.empty();
  const bool lod0_coarse =
      has_lod0 && has_higher && (part.lod0_pool.vertices.size() * 4u < part.lod_pool.vertices.size());
  if (lod0_coarse && out_rejected_coarse_lod0) *out_rejected_coarse_lod0 = true;

  for (uint32_t lod : lods) {
    if (lod == 0u && (lod0_coarse || is_stub_carbin_pool(part.lod0_pool))) continue;
    const fh1::CarbinPool& pool = (lod == 0u && !part.lod0_pool.vertices.empty()) ? part.lod0_pool : part.lod_pool;
    if (!is_stub_carbin_pool(pool)) return lod;
  }
  return *lods.begin();
}

PartBoundsRecord build_carbin_part_bounds(const fh1::CarbinPart& part, bool from_cockpit) {
  PartBoundsRecord rec{};
  rec.name = part.name;
  rec.from_cockpit = from_cockpit;
  const float x0 = part.bounds[0] + part.bounds[3];
  const float y0 = part.bounds[1] + part.bounds[4];
  const float z0 = part.bounds[2] + part.bounds[5];
  const float x1 = part.bounds[0] + part.bounds[6];
  const float y1 = part.bounds[1] + part.bounds[7];
  const float z1 = part.bounds[2] + part.bounds[8];
  rec.min_xyz = {std::min(x0, x1), std::min(y0, y1), std::min(-z0, -z1)};
  rec.max_xyz = {std::max(x0, x1), std::max(y0, y1), std::max(-z0, -z1)};
  return rec;
}

bool is_cockpit_exterior_shell_part(std::string_view n) {
  static constexpr std::array<std::string_view, 17> kPrefs = {
      "hood",      "bonnet",    "door",   "ldoor",  "rdoor",  "trunk", "boot",  "wing",  "spoiler",
      "headlight", "taillight", "mirror", "bumper", "fender", "skirt", "glass", "lexan",
  };
  for (std::string_view p : kPrefs) {
    if (n.find(p) != std::string_view::npos) return true;
  }
  return n.rfind("grille", 0) == 0 || n.rfind("body", 0) == 0 || n.rfind("roof", 0) == 0 || n.rfind("wiper", 0) == 0;
}

bool is_cockpit_part_duplicate(const PartBoundsRecord& cand, const std::vector<PartBoundsRecord>& emitted_exterior,
                               float iou_threshold) {
  const std::string cand_key = canonical_shell_key(cand.name);
  for (const auto& ext : emitted_exterior) {
    if (canonical_shell_key(ext.name) == cand_key) return true;
    const float iou = compute_aabb_iou(cand.min_xyz, cand.max_xyz, ext.min_xyz, ext.max_xyz);
    if (iou >= iou_threshold) return true;
  }
  return false;
}

CarAtlasSelection select_car_atlas_members(const std::vector<std::string>& member_names, std::string_view media_name,
                                           bool loaded_lod0) {
  CarAtlasSelection out{};
  const std::string mlo = shift::core::lower_ascii(media_name);
  int best_l0 = 0;
  int best_l1 = 0;
  for (const auto& m : member_names) {
    const std::string base = basename_lower(m);
    if (!shift::core::iends_with_ascii(base, ".xds")) continue;
    if (base.find("badge") != std::string::npos || base.find("emblem") != std::string::npos) {
      if (out.badge_xds.empty() || base.find("lod0") != std::string::npos) out.badge_xds = m;
      continue;
    }
    if (base.find("interior_alpha") != std::string::npos || base.find("interioralpha") != std::string::npos) {
      if (out.interior_alpha_xds.empty() || base.find("lod0") != std::string::npos) out.interior_alpha_xds = m;
      continue;
    }
    if (base.find("damage") != std::string::npos && base.find("nodamage") == std::string::npos) continue;
    if (base.find("interior") != std::string::npos || base.find("light") != std::string::npos ||
        base.find("wood") != std::string::npos || base.find("cockpit") != std::string::npos ||
        base.find("dirt") != std::string::npos || base.find("livery") != std::string::npos) {
      continue;
    }
    const bool is_l0 = base.find("lod0") != std::string::npos;
    int s0 = 0;
    int s1 = 0;
    if (base == "nodamage_lod0.xds" || base == "nodamage_s_lod0.xds") {
      s0 = 110;
      s1 = 70;
    } else if (base == "nodamage.xds") {
      s0 = 80;
      s1 = 110;
    } else if (base.find("nodamage_lod0") != std::string::npos) {
      s0 = 100;
      s1 = 65;
    } else if (base.find("nodamage") != std::string::npos) {
      s0 = 75;
      s1 = 100;
    } else if (base.find("exterior") != std::string::npos) {
      s0 = is_l0 ? 72 : 60;
      s1 = is_l0 ? 60 : 72;
    } else {
      s0 = is_l0 ? 55 : 40;
      s1 = is_l0 ? 40 : 55;
    }
    // Prefer color-matched OEM variant when a car ships a black/secondary nodamage atlas.
    if (mlo == "lot_2eleven_09" && base.find("nodamageblack") != std::string::npos) {
      s0 += 20;
      s1 += 20;
    }
    if (s0 > best_l0) {
      best_l0 = s0;
      out.body_lod0_xds = m;
    }
    if (s1 > best_l1) {
      best_l1 = s1;
      out.body_lod1_xds = m;
    }
  }
  if (!loaded_lod0 && !out.body_lod1_xds.empty()) out.body_lod0_xds = out.body_lod1_xds;
  if (out.body_lod1_xds.empty()) out.body_lod1_xds = out.body_lod0_xds;
  return out;
}

}  // namespace carview
