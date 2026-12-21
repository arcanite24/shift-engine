// Parsed XML <Composite> particle effect registry (via fh1::parse_composite_effect_xml).
#include "world/vfx_composites.h"

#include <mutex>
#include <unordered_map>

#include "fh1data/xml_effects.h"
#include "shift/core/string_utils.h"

namespace world {
namespace {

struct CompositeTable {
  std::unordered_map<std::string, fh1::CompositeEffectSpec> by_stem;
};

std::mutex g_comp_mu;
std::unordered_map<const void*, CompositeTable> g_comp_tables;

std::string strip_stem(std::string_view path) {
  std::string s = shift::core::lower_ascii(path);
  const size_t slash = s.find_last_of("/\\");
  if (slash != std::string::npos) s = s.substr(slash + 1u);
  if (s.size() > 4u && s.substr(s.size() - 4u) == ".xml") s.resize(s.size() - 4u);
  return s;
}

std::vector<std::string> fallback_expand_composite(const std::string& low) {
  if (low.find("firework") != std::string::npos) {
    return {"amb_fireworktrail", "amb_fireworktrail_sparkle", "amb_fireworktrailsmoke", "amb_fireworkspark",
            "amb_fireworksmoke"};
  }
  if (low.find("sparkcannon") != std::string::npos) {
    return {"amb_sparkcannon_sparks", "amb_sparkcannon_flare", "amb_sparkcannon_smoke"};
  }
  if (low.find("confetticannon") != std::string::npos) {
    return {"amb_confetti_canon", "amb_confetti_canon_burst", "amb_confetti_canon_burst_flare", "amb_confetti_smoke"};
  }
  if (low.find("mainstage") != std::string::npos) {
    return {"amb_confetti_canon",     "amb_confetti_smoke",    "amb_main_stage_large_ambient_smoke",
            "amb_sparkcannon_sparks", "amb_sparkcannon_flare", "amb_fireworksmoke"};
  }
  if (low.find("substage") != std::string::npos) {
    return {"amb_confetti_canon", "amb_confetti_smoke", "amb_substage_large_ambient_smoke", "amb_sparkcannon_sparks"};
  }
  if (low.find("fountain") != std::string::npos) {
    return {"amb_fountainwater", "amb_fountainwaterspray", "amb_fountainwatermist"};
  }
  if (low.find("flaregun") != std::string::npos) {
    return {"amb_flaregun_redtrailsmoke", "amb_flaregun_sparks"};
  }
  if (low.find("flare") != std::string::npos) {
    std::string gf = "amb_ground_flare";
    if (low.size() >= 2u && low[low.size() - 2u] == '_' && low.back() >= '1' && low.back() <= '7') {
      gf += '_';
      gf += low.back();
    }
    return {gf, "amb_handflare_smoke"};
  }
  if (low.find("campfire") != std::string::npos) return {"amb_fire_flame", "amb_fire_base", "amb_fire_smoke"};
  if (low.find("chimney") != std::string::npos) {
    return {"amb_ind_chimney_smoke_dark", "amb_ind_chimney_smoke_white", "amb_housesmoke"};
  }
  return {};
}

}  // namespace

void clear_composite_effects(const void* owner) {
  if (!owner) return;
  std::lock_guard<std::mutex> lk(g_comp_mu);
  g_comp_tables.erase(owner);
}

bool register_composite_effect_xml(const void* owner, std::string_view stem, std::string_view xml) {
  if (!owner || stem.empty() || xml.empty()) return false;
  if (xml.find("<Composite") == std::string_view::npos && xml.find("<composite") == std::string_view::npos) {
    return false;
  }
  fh1::CompositeEffectSpec spec{};
  if (!fh1::parse_composite_effect_xml(xml, spec) || spec.effects.empty()) return false;
  std::lock_guard<std::mutex> lk(g_comp_mu);
  g_comp_tables[owner].by_stem[shift::core::lower_ascii(stem)] = std::move(spec);
  return true;
}

std::vector<std::string> resolve_composite_effect(const void* owner, std::string_view effect_name) {
  const std::string low = shift::core::lower_ascii(effect_name);
  if (owner) {
    std::lock_guard<std::mutex> lk(g_comp_mu);
    if (auto oit = g_comp_tables.find(owner); oit != g_comp_tables.end()) {
      if (auto it = oit->second.by_stem.find(low); it != oit->second.by_stem.end()) {
        std::vector<std::string> out;
        out.reserve(it->second.effects.size());
        for (const auto& sub : it->second.effects) {
          std::string s = strip_stem(!sub.file_name.empty() ? sub.file_name : sub.emitter_name);
          if (!s.empty()) out.push_back(std::move(s));
        }
        if (!out.empty()) return out;
      }
    }
  }
  if (low.rfind("_composite_", 0u) != 0u) return {low};
  return fallback_expand_composite(low);
}

std::vector<std::string> expand_composite_effect(std::string_view effect_name) {
  return resolve_composite_effect(nullptr, effect_name);
}

}  // namespace world
