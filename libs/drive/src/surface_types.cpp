#include "drive/surface_types.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <unordered_map>

#include "shift/core/string_utils.h"

namespace drive {
namespace {

constexpr double kBaselineRollingResistance = 0.015;
constexpr double kMinGrip = 0.15;

using shift::core::ascii_is_space;

bool fail(std::string* error, std::string_view msg) {
  if (error) *error = std::string(msg);
  return false;
}

bool is_tag_name_char(char c) {
  const unsigned char uc = static_cast<unsigned char>(c);
  return std::isalnum(uc) != 0 || c == '_' || c == '-' || c == ':' || c == '.';
}

bool parse_double(std::string_view text, double& out) {
  text = shift::core::trim_ascii(text);
  if (text.empty()) return false;
  std::string tmp(text);
  char* end = nullptr;
  const double v = std::strtod(tmp.c_str(), &end);
  if (end != tmp.c_str() + tmp.size() || !std::isfinite(v)) return false;
  out = v;
  return true;
}

bool parse_u32(std::string_view text, uint32_t& out) {
  text = shift::core::trim_ascii(text);
  if (text.empty()) return false;
  const char* end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, out);
  return result.ec == std::errc{} && result.ptr == end;
}

size_t find_tag_end(std::string_view xml, size_t open_lt, size_t limit) {
  bool in_quote = false;
  char quote_ch = '\0';
  for (size_t i = open_lt; i < limit; ++i) {
    const char c = xml[i];
    if (in_quote) {
      if (c == quote_ch) in_quote = false;
    } else if (c == '"' || c == '\'') {
      in_quote = true;
      quote_ch = c;
    } else if (c == '>') {
      return i;
    }
  }
  return std::string_view::npos;
}

bool is_self_closing(std::string_view xml, size_t open_lt, size_t gt) {
  if (gt <= open_lt) return false;
  size_t i = gt;
  while (i > open_lt && ascii_is_space(xml[i - 1])) --i;
  return i > open_lt && xml[i - 1] == '/';
}

size_t find_element(std::string_view xml, std::string_view tag, size_t from, size_t to) {
  size_t pos = from;
  while (pos < to) {
    const size_t lt = xml.find('<', pos);
    if (lt == std::string_view::npos || lt >= to) return std::string_view::npos;
    if (lt + 1 + tag.size() <= to && xml.compare(lt + 1, tag.size(), tag) == 0) {
      const size_t after = lt + 1 + tag.size();
      if (after < to && (xml[after] == '>' || xml[after] == '/' || ascii_is_space(xml[after]))) {
        return lt;
      }
    }
    pos = lt + 1;
  }
  return std::string_view::npos;
}

size_t find_closing_tag(std::string_view xml, std::string_view tag, size_t from, size_t to) {
  const std::string needle = "</" + std::string(tag);
  size_t pos = from;
  while (pos < to) {
    const size_t hit = xml.find(needle, pos);
    if (hit == std::string_view::npos || hit >= to) return std::string_view::npos;
    size_t after = hit + needle.size();
    while (after < to && ascii_is_space(xml[after])) ++after;
    if (after < to && xml[after] == '>') return hit;
    pos = hit + 2;
  }
  return std::string_view::npos;
}

bool read_attribute(std::string_view xml, size_t open_lt, size_t limit, std::string_view attr_name,
                    std::string& out_value) {
  const size_t gt = find_tag_end(xml, open_lt, limit);
  if (gt == std::string_view::npos) return false;

  // Skip "<tagName"
  size_t i = open_lt + 1;
  while (i < gt && is_tag_name_char(xml[i])) ++i;

  while (i < gt) {
    while (i < gt && (ascii_is_space(xml[i]) || xml[i] == '/')) ++i;
    if (i >= gt) break;
    const size_t name_start = i;
    while (i < gt && is_tag_name_char(xml[i])) ++i;
    const std::string_view found_name = xml.substr(name_start, i - name_start);
    while (i < gt && ascii_is_space(xml[i])) ++i;
    if (i >= gt || xml[i] != '=') {
      while (i < gt && !ascii_is_space(xml[i]) && xml[i] != '>') ++i;
      continue;
    }
    ++i;  // skip '='
    while (i < gt && ascii_is_space(xml[i])) ++i;
    if (i >= gt) break;

    std::string_view val;
    if (xml[i] == '"' || xml[i] == '\'') {
      const char q = xml[i++];
      const size_t val_start = i;
      while (i < gt && xml[i] != q) ++i;
      val = xml.substr(val_start, i - val_start);
      if (i < gt && xml[i] == q) ++i;
    } else {
      const size_t val_start = i;
      while (i < gt && !ascii_is_space(xml[i]) && xml[i] != '/' && xml[i] != '>') ++i;
      val = xml.substr(val_start, i - val_start);
    }

    if (shift::core::iequals_ascii(found_name, attr_name)) {
      out_value = std::string(val);
      return true;
    }
  }
  return false;
}

bool read_child_value_str(std::string_view xml, size_t from, size_t to, std::string_view child_tag,
                          std::string& out_value) {
  const size_t el = find_element(xml, child_tag, from, to);
  if (el == std::string_view::npos) return false;
  return read_attribute(xml, el, to, "value", out_value);
}

bool read_child_value_double(std::string_view xml, size_t from, size_t to, std::string_view child_tag,
                             double& out_val) {
  std::string str;
  if (!read_child_value_str(xml, from, to, child_tag, str)) return false;
  return parse_double(str, out_val);
}

bool find_sub_range(std::string_view xml, size_t from, size_t to, std::string_view group,
                    size_t& out_from, size_t& out_to) {
  const size_t g = find_element(xml, group, from, to);
  if (g == std::string_view::npos) return false;
  const size_t gt = find_tag_end(xml, g, to);
  if (gt == std::string_view::npos) return false;
  if (is_self_closing(xml, g, gt)) {
    out_from = g;
    out_to = gt + 1;
    return true;
  }
  const size_t close = find_closing_tag(xml, group, gt + 1, to);
  if (close == std::string_view::npos) return false;
  out_from = gt + 1;
  out_to = close;
  return true;
}

SurfaceCategory classify_surface_category(std::string_view name, std::string_view xml_category) {
  const std::string lower = shift::core::lower_ascii(name);
  const std::string cat_lower = shift::core::lower_ascii(xml_category);

  if (lower.find("water") != std::string::npos || lower.find("puddle") != std::string::npos) {
    return SurfaceCategory::kWater;
  }
  if (lower.find("vineyard") != std::string::npos) {
    return SurfaceCategory::kVineyard;
  }
  if (lower.find("cobble") != std::string::npos || lower.find("brick") != std::string::npos) {
    return SurfaceCategory::kCobble;
  }
  if (lower.find("rumble") != std::string::npos || lower.find("curb") != std::string::npos ||
      lower.find("kerb") != std::string::npos || lower.find("speedbump") != std::string::npos ||
      cat_lower == "rumblestrip") {
    return SurfaceCategory::kRumbleCurb;
  }
  if (lower.find("gravel") != std::string::npos) {
    return SurfaceCategory::kGravelTrap;
  }
  if (lower.find("sand") != std::string::npos) {
    return SurfaceCategory::kSand;
  }
  if (lower.find("grass") != std::string::npos) {
    return SurfaceCategory::kGrass;
  }
  if (lower.find("dirt") != std::string::npos || lower.find("mud") != std::string::npos ||
      lower.find("earth") != std::string::npos) {
    return SurfaceCategory::kDirt;
  }
  if (lower.find("barrier") != std::string::npos || lower.find("wall") != std::string::npos ||
      lower.find("rail") != std::string::npos || lower.find("fence") != std::string::npos ||
      lower.find("hay") != std::string::npos || lower.find("foam") != std::string::npos ||
      lower.find("wood") != std::string::npos || lower.find("plastic") != std::string::npos ||
      cat_lower == "guardrail" || cat_lower == "tirewall") {
    return SurfaceCategory::kWall;
  }
  if (lower.find("concrete") != std::string::npos) {
    return SurfaceCategory::kConcrete;
  }
  return SurfaceCategory::kAsphalt;
}

const SurfacePhysicsEntry& default_asphalt_entry() {
  static const SurfacePhysicsEntry kAsphalt{
      0u, "Asphalt", SurfaceCategory::kAsphalt, 1.00, kBaselineRollingResistance, 1.0, 0.0, 0.0, 0.0f, 1.0f};
  return kAsphalt;
}

void read_aero_drag(std::string_view xml, size_t from, size_t to, SurfacePhysicsEntry& entry) {
  find_sub_range(xml, from, to, "Aerodynamics", from, to);
  double scale = 1.0;
  if ((read_child_value_double(xml, from, to, "DragScale", scale) ||
       read_child_value_double(xml, from, to, "DragMultiplier", scale)) &&
      scale > 0.0) {
    entry.aero_drag_mult = std::clamp(scale, 0.5, 4.0);
  }
  double linear_drag = 0.0;
  if (read_child_value_double(xml, from, to, "LinearDrag", linear_drag) && linear_drag > 0.0) {
    entry.aero_drag_mult = std::clamp(entry.aero_drag_mult + linear_drag * 0.5, 0.5, 4.0);
  }
}

SurfacePhysicsEntry parse_surface_block(std::string_view xml, size_t open_lt, size_t block_end,
                                        std::string_view tag_name, uint32_t default_id) {
  SurfacePhysicsEntry entry{};
  entry.id = default_id;
  entry.name = std::string(tag_name);

  std::string attr_name;
  if (read_attribute(xml, open_lt, block_end, "name", attr_name) && !attr_name.empty()) {
    entry.name = shift::core::trim_ascii(attr_name);
  }
  std::string attr_id;
  if (read_attribute(xml, open_lt, block_end, "id", attr_id)) {
    uint32_t parsed_id = default_id;
    if (parse_u32(attr_id, parsed_id)) entry.id = parsed_id;
  }

  std::string xml_category;
  read_attribute(xml, open_lt, block_end, "Category", xml_category);
  entry.category = classify_surface_category(entry.name, xml_category);

  // Category-informed baseline particle defaults before reading <SkidData>.
  switch (entry.category) {
    case SurfaceCategory::kGrass:
    case SurfaceCategory::kGravelTrap:
    case SurfaceCategory::kDirt:
    case SurfaceCategory::kSand:
    case SurfaceCategory::kVineyard:
      entry.dust_weight = 0.75f;
      entry.smoke_weight = 0.0f;
      break;
    case SurfaceCategory::kWall:
    case SurfaceCategory::kWater:
      entry.dust_weight = 0.0f;
      entry.smoke_weight = 0.0f;
      break;
    default:
      entry.dust_weight = 0.0f;
      entry.smoke_weight = 1.0f;
      break;
  }

  // Optional direct attributes for compact synthetic XML definitions.
  std::string attr_val;
  double v = 0.0;
  if (read_attribute(xml, open_lt, block_end, "grip_mult", attr_val) && parse_double(attr_val, v)) {
    entry.grip_mult = std::clamp(v, kMinGrip, 2.0);
  }
  if (read_attribute(xml, open_lt, block_end, "rolling_resistance", attr_val) && parse_double(attr_val, v)) {
    entry.rolling_resistance = std::clamp(v, 0.005, 0.50);
  }
  if (read_attribute(xml, open_lt, block_end, "aero_drag_mult", attr_val) && parse_double(attr_val, v)) {
    entry.aero_drag_mult = std::clamp(v, 0.5, 4.0);
  }
  if (read_attribute(xml, open_lt, block_end, "rumble_amp", attr_val) && parse_double(attr_val, v)) {
    entry.rumble_amp = std::clamp(v, 0.0, 1.0);
  }
  if (read_attribute(xml, open_lt, block_end, "rumble_hz", attr_val) && parse_double(attr_val, v)) {
    entry.rumble_hz = std::max(0.0, v);
  }
  if (read_attribute(xml, open_lt, block_end, "dust_weight", attr_val) && parse_double(attr_val, v)) {
    entry.dust_weight = static_cast<float>(std::clamp(v, 0.0, 1.0));
  }
  if (read_attribute(xml, open_lt, block_end, "smoke_weight", attr_val) && parse_double(attr_val, v)) {
    entry.smoke_weight = static_cast<float>(std::clamp(v, 0.0, 1.0));
  }

  // <Friction> block (FM3 / FH1 / FH2 / FM4 schema)
  size_t g0 = 0, g1 = 0;
  if (find_sub_range(xml, open_lt, block_end, "Friction", g0, g1)) {
    double fric = 1.0;
    if (read_child_value_double(xml, g0, g1, "FrictionScale", fric)) {
      entry.grip_mult = std::clamp(fric, kMinGrip, 2.0);
    }
    double explicit_rr = 0.0;
    if (read_child_value_double(xml, g0, g1, "RollingResistance", explicit_rr)) {
      entry.rolling_resistance = std::clamp(explicit_rr, 0.005, 0.50);
    } else {
      size_t v0 = 0, v1 = 0;
      if (find_sub_range(xml, g0, g1, "VelDepFriction", v0, v1)) {
        double long_coeff = 0.01;
        if (read_child_value_double(xml, v0, v1, "LongCoeff", long_coeff)) {
          // Retail Forza VelDepFriction LongCoeff: 0.01 (asphalt), 0.5 (grass/dirt),
          // 5.0 (gravel/sand -> ~0.14 rolling drag), 8..10 (slow grass / quicksand).
          const double excess = std::max(0.0, long_coeff - 0.01);
          entry.rolling_resistance = std::clamp(kBaselineRollingResistance + excess * 0.025, 0.010, 0.35);
        }
      }
    }
  } else {
    // Allow ungrouped child tags directly inside the surface block.
    double fric = 1.0;
    if (read_child_value_double(xml, open_lt, block_end, "FrictionScale", fric)) {
      entry.grip_mult = std::clamp(fric, kMinGrip, 2.0);
    }
    double rr = 0.0;
    if (read_child_value_double(xml, open_lt, block_end, "RollingResistance", rr)) {
      entry.rolling_resistance = std::clamp(rr, 0.005, 0.50);
    }
  }

  read_aero_drag(xml, open_lt, block_end, entry);

  // <Bumpiness> block
  if (find_sub_range(xml, open_lt, block_end, "Bumpiness", g0, g1)) {
    std::string noise_type;
    read_child_value_str(xml, g0, g1, "NoiseType", noise_type);
    const auto noise = shift::core::trim_ascii(noise_type);
    const bool has_noise = !noise.empty() && noise != "0" && !shift::core::iequals_ascii(noise, "none");

    double rumble = 0.0;
    if (read_child_value_double(xml, g0, g1, "Rumble", rumble)) {
      entry.rumble_amp = std::clamp(rumble, 0.0, 1.0);
    }
    double freq = 0.0;
    if (read_child_value_double(xml, g0, g1, "Frequency", freq) && freq > 0.0) {
      if (has_noise || entry.rumble_amp > 0.0) {
        // Spatial frequency (cycles/m, typically 0.5..5.0) scaled at 20 m/s reference speed;
        // values already in Hz (>= 10.0) are preserved directly.
        entry.rumble_hz = (freq < 10.0) ? (freq * 20.0) : freq;
      }
    }
  }

  // <SkidData><SmokeType ... /></SkidData>
  if (find_sub_range(xml, open_lt, block_end, "SkidData", g0, g1)) {
    const size_t smoke_el = find_element(xml, "SmokeType", g0, g1);
    if (smoke_el != std::string_view::npos) {
      double smoke_v = 0.0;
      if (read_attribute(xml, smoke_el, g1, "Smoke", attr_val) && parse_double(attr_val, smoke_v)) {
        entry.smoke_weight = static_cast<float>(std::clamp(smoke_v, 0.0, 1.0));
      }
      double max_dust = 0.0;
      bool saw_dust_attr = false;
      for (const char* k : {"Dust", "Dirt", "Grass", "GravelBits"}) {
        double dv = 0.0;
        if (read_attribute(xml, smoke_el, g1, k, attr_val) && parse_double(attr_val, dv)) {
          saw_dust_attr = true;
          max_dust = std::max(max_dust, dv);
        }
      }
      if (saw_dust_attr) {
        entry.dust_weight = static_cast<float>(std::clamp(max_dust, 0.0, 1.0));
      }
    }
  }

  return entry;
}

const SurfacePhysicsEntry* find_by_category(const std::vector<SurfacePhysicsEntry>& entries,
                                            SurfaceCategory cat) {
  for (const auto& e : entries) {
    if (e.category == cat) return &e;
  }
  return nullptr;
}

std::string_view wet_road_variant(std::string_view name) {
  using shift::core::icontains_ascii;
  if (icontains_ascii(name, "asphalt") || icontains_ascii(name, "asphault") || icontains_ascii(name, "tarmac")) {
    if (icontains_ascii(name, "wet")) return "wet";
    if (icontains_ascii(name, "damp")) return "damp";
  }
  return {};
}

}  // namespace

const char* surface_category_name(SurfaceCategory category) {
  switch (category) {
    case SurfaceCategory::kAsphalt: return "Asphalt";
    case SurfaceCategory::kRumbleCurb: return "RumbleCurb";
    case SurfaceCategory::kConcrete: return "Concrete";
    case SurfaceCategory::kGrass: return "Grass";
    case SurfaceCategory::kGravelTrap: return "GravelTrap";
    case SurfaceCategory::kDirt: return "Dirt";
    case SurfaceCategory::kSand: return "Sand";
    case SurfaceCategory::kCobble: return "Cobble";
    case SurfaceCategory::kVineyard: return "Vineyard";
    case SurfaceCategory::kWall: return "Wall";
    case SurfaceCategory::kWater: return "Water";
  }
  return "Asphalt";
}

void SurfacePhysicsTable::add_entry(SurfacePhysicsEntry entry) {
  entries_.push_back(std::move(entry));
}

SurfacePhysicsTable SurfacePhysicsTable::make_fm3_defaults() {
  SurfacePhysicsTable t;
  // IDs align with FM3 retail `Media/Physics/surfaceTypes.xml` ordering.
  t.add_entry({0u, "Asphalt", SurfaceCategory::kAsphalt, 1.00, 0.015, 1.00, 0.00, 0.0, 0.00f, 1.00f});
  t.add_entry({1u, "Dirt", SurfaceCategory::kDirt, 0.62, 0.055, 1.05, 0.25, 26.0, 0.85f, 0.00f});
  t.add_entry({2u, "Grass", SurfaceCategory::kGrass, 0.58, 0.075, 1.05, 0.18, 22.0, 0.55f, 0.00f});
  t.add_entry({4u, "Wall", SurfaceCategory::kWall, 0.30, 0.030, 1.00, 0.00, 0.0, 0.00f, 0.00f});
  t.add_entry({6u, "RumbleStrip", SurfaceCategory::kRumbleCurb, 0.92, 0.020, 1.00, 0.35, 38.0, 0.00f, 0.40f});
  t.add_entry({23u, "Gravel", SurfaceCategory::kGravelTrap, 0.42, 0.140, 1.15, 0.42, 45.0, 0.95f, 0.00f});
  t.add_entry({24u, "Sand", SurfaceCategory::kSand, 0.40, 0.150, 1.15, 0.35, 40.0, 1.00f, 0.00f});
  t.add_entry({28u, "Concrete", SurfaceCategory::kConcrete, 0.96, 0.015, 1.00, 0.05, 18.0, 0.00f, 0.95f});
  t.add_entry({46u, "Cobblestone", SurfaceCategory::kCobble, 0.90, 0.022, 1.00, 0.28, 32.0, 0.05f, 0.70f});
  return t;
}

SurfacePhysicsTable SurfacePhysicsTable::make_fh2_offroad_defaults() {
  SurfacePhysicsTable t;
  t.add_entry({0u, "Asphalt", SurfaceCategory::kAsphalt, 1.00, 0.015, 1.00, 0.00, 0.0, 0.00f, 1.00f});
  t.add_entry({1u, "Cobble", SurfaceCategory::kCobble, 0.91, 0.020, 1.00, 0.26, 28.0, 0.10f, 0.75f});
  t.add_entry({2u, "Dirt", SurfaceCategory::kDirt, 0.76, 0.042, 1.03, 0.22, 24.0, 0.85f, 0.00f});
  t.add_entry({3u, "Grass", SurfaceCategory::kGrass, 0.68, 0.052, 1.04, 0.16, 20.0, 0.65f, 0.00f});
  t.add_entry({4u, "Vineyard", SurfaceCategory::kVineyard, 0.62, 0.068, 1.06, 0.30, 26.0, 0.90f, 0.00f});
  t.add_entry({5u, "Gravel", SurfaceCategory::kGravelTrap, 0.64, 0.060, 1.05, 0.32, 34.0, 0.95f, 0.00f});
  t.add_entry({6u, "Concrete", SurfaceCategory::kConcrete, 0.96, 0.015, 1.00, 0.04, 18.0, 0.00f, 0.95f});
  t.add_entry({7u, "Water", SurfaceCategory::kWater, 0.48, 0.120, 1.20, 0.12, 15.0, 0.00f, 0.00f});
  t.add_entry({8u, "Wall", SurfaceCategory::kWall, 0.30, 0.030, 1.00, 0.00, 0.0, 0.00f, 0.00f});
  return t;
}

const SurfacePhysicsEntry& SurfacePhysicsTable::lookup(uint32_t surface_id) const {
  for (const auto& e : entries_) {
    if (e.id == surface_id) return e;
  }
  if (surface_id != 0) return lookup(0);
  return default_asphalt_entry();
}

const SurfacePhysicsEntry& SurfacePhysicsTable::lookup_by_name(std::string_view name) const {
  name = shift::core::trim_ascii(name);
  for (const auto& e : entries_) {
    if (shift::core::iequals_ascii(e.name, name)) return e;
  }
  if (const auto variant = wet_road_variant(name); !variant.empty()) {
    for (const auto& e : entries_) {
      if (e.category == SurfaceCategory::kAsphalt && wet_road_variant(e.name) == variant) return e;
    }
  }
  const SurfaceCategory alias_cat = classify_surface_category(name, {});
  if (alias_cat != SurfaceCategory::kAsphalt) {
    if (const auto* by_cat = find_by_category(entries_, alias_cat)) return *by_cat;
  }
  return lookup(0);
}

SurfacePhysicsEntry SurfacePhysicsTable::classify_from_ground_material(uint8_t ground_surface_id,
                                                                       bool is_fh2_offroad) const {
  const uint32_t sid = static_cast<uint32_t>(ground_surface_id);
  static const SurfacePhysicsTable fm3 = make_fm3_defaults();
  static const SurfacePhysicsTable fh2 = make_fh2_offroad_defaults();

  for (const auto& e : entries_) {
    if (e.id == sid) {
      // Only the stock FM3 fallback table needs Horizon's category-based adaptation.
      const bool use_fh2_defaults =
          is_fh2_offroad && std::equal(entries_.begin(), entries_.end(), fm3.entries_.begin(), fm3.entries_.end(),
                                       [](const SurfacePhysicsEntry& a, const SurfacePhysicsEntry& b) {
                                         return a.id == b.id && a.name == b.name && a.grip_mult == b.grip_mult &&
                                                a.rolling_resistance == b.rolling_resistance;
                                       });
      if (use_fh2_defaults) {
        const auto* mapped = find_by_category(fh2.entries_, e.category);
        if (mapped == nullptr) return e;
        SurfacePhysicsEntry out = *mapped;
        out.id = e.id;
        return out;
      }
      return e;
    }
  }

  return (is_fh2_offroad ? fh2 : fm3).lookup(sid);
}

bool parse_surface_types_xml(std::string_view xml_text, SurfacePhysicsTable& out, std::string* error) {
  out.clear();
  if (xml_text.empty()) {
    return fail(error, "empty surfaceTypes.xml");
  }

  const std::string clean = shift::core::strip_xml_comments(xml_text);
  const std::string_view xml = clean;

  // Optional <SurfaceTypesList> (present in FH1/FH2/FM4; absent in FM3).
  std::vector<std::string> ordered_names;
  const size_t list_open = find_element(xml, "SurfaceTypesList", 0, xml.size());
  if (list_open != std::string_view::npos) {
    const size_t list_gt = find_tag_end(xml, list_open, xml.size());
    const size_t list_close =
        (list_gt != std::string_view::npos)
            ? find_closing_tag(xml, "SurfaceTypesList", list_gt + 1, xml.size())
            : std::string_view::npos;
    if (list_close == std::string_view::npos) {
      return fail(error, "unclosed <SurfaceTypesList>");
    }
    for (size_t p = find_element(xml, "SurfaceType", list_gt + 1, list_close);
         p != std::string_view::npos;
         p = find_element(xml, "SurfaceType", p + 1, list_close)) {
      std::string name;
      if (!read_attribute(xml, p, list_close, "value", name) || shift::core::trim_ascii(name).empty()) {
        return fail(error, "<SurfaceType> without a value");
      }
      ordered_names.emplace_back(shift::core::trim_ascii(name));
    }
  }

  const size_t defs_open = find_element(xml, "SurfaceTypes", 0, xml.size());
  if (defs_open == std::string_view::npos) {
    return fail(error, "missing <SurfaceTypes> element");
  }
  const size_t defs_gt = find_tag_end(xml, defs_open, xml.size());
  if (defs_gt == std::string_view::npos) {
    return fail(error, "malformed <SurfaceTypes> tag");
  }
  const size_t defs_close = find_closing_tag(xml, "SurfaceTypes", defs_gt + 1, xml.size());
  if (defs_close == std::string_view::npos) {
    return fail(error, "unclosed <SurfaceTypes> element");
  }

  // Walk direct child elements inside <SurfaceTypes>...</SurfaceTypes>.
  std::vector<SurfacePhysicsEntry> parsed_blocks;
  std::unordered_map<std::string, size_t> block_by_lower_name;

  size_t pos = defs_gt + 1;
  while (pos < defs_close) {
    const size_t lt = xml.find('<', pos);
    if (lt == std::string_view::npos || lt >= defs_close) break;
    if (lt + 1 >= defs_close) break;

    const char next = xml[lt + 1];
    if (next == '/' || next == '?' || next == '!') {
      const size_t gt = find_tag_end(xml, lt, defs_close);
      if (gt == std::string_view::npos) break;
      pos = gt + 1;
      continue;
    }

    size_t name_end = lt + 1;
    while (name_end < defs_close && is_tag_name_char(xml[name_end])) ++name_end;
    const std::string_view tag_name = xml.substr(lt + 1, name_end - (lt + 1));
    const size_t gt = find_tag_end(xml, lt, defs_close);
    if (gt == std::string_view::npos || tag_name.empty()) break;

    size_t block_end = gt + 1;
    size_t next_pos = gt + 1;
    if (!is_self_closing(xml, lt, gt)) {
      const size_t close_tag = find_closing_tag(xml, tag_name, gt + 1, defs_close);
      if (close_tag == std::string_view::npos) {
        return fail(error, "unclosed surface definition inside <SurfaceTypes>");
      }
      const size_t close_gt = find_tag_end(xml, close_tag, defs_close);
      block_end = close_tag;
      next_pos = (close_gt != std::string_view::npos) ? (close_gt + 1) : (close_tag + 2);
    }

    SurfacePhysicsEntry entry =
        parse_surface_block(xml, lt, block_end, tag_name, static_cast<uint32_t>(parsed_blocks.size()));
    const std::string key = shift::core::lower_ascii(entry.name);
    block_by_lower_name[key] = parsed_blocks.size();
    parsed_blocks.push_back(std::move(entry));
    pos = next_pos;
  }

  if (parsed_blocks.empty()) {
    return fail(error, "no surface definitions found inside <SurfaceTypes>");
  }

  if (!ordered_names.empty()) {
    const auto base = block_by_lower_name.find(shift::core::lower_ascii(ordered_names.front()));
    const auto& fallback = base != block_by_lower_name.end() ? parsed_blocks[base->second] : default_asphalt_entry();
    for (size_t i = 0; i < ordered_names.size(); ++i) {
      const auto it = block_by_lower_name.find(shift::core::lower_ascii(ordered_names[i]));
      SurfacePhysicsEntry e = (it != block_by_lower_name.end()) ? parsed_blocks[it->second] : fallback;
      e.id = static_cast<uint32_t>(i);
      e.name = ordered_names[i];
      if (it == block_by_lower_name.end()) {
        e.category = classify_surface_category(e.name, {});
      }
      out.add_entry(std::move(e));
    }
  } else {
    for (auto& e : parsed_blocks) {
      out.add_entry(std::move(e));
    }
  }

  return !out.empty();
}

DamageMods surface_to_vehicle_mods(const SurfacePhysicsEntry& s, const DamageMods& base) {
  DamageMods out = base;
  const double grip_scale = std::isfinite(s.grip_mult) ? std::clamp(s.grip_mult, kMinGrip, 1.50) : 1.0;
  for (double& g : out.tyre_grip) {
    g *= grip_scale;
  }

  const double rr =
      std::isfinite(s.rolling_resistance) ? std::clamp(s.rolling_resistance, 0.005, 0.50) : kBaselineRollingResistance;
  const double aero = std::isfinite(s.aero_drag_mult) ? std::clamp(s.aero_drag_mult, 0.50, 4.0) : 1.0;
  const double extra_rr = std::max(0.0, rr - kBaselineRollingResistance);
  const double drag_mult = std::clamp(aero * (1.0 + extra_rr * 45.0), 0.50, 12.00);
  out.aero_drag *= drag_mult;
  return out;
}

}  // namespace drive
