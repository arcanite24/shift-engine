#include "audio/event_configs.h"
#include "audio/vfs_audio_bridge.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>
#include <system_error>

#include "audio/xml.h"
#include "cars/mods.h"
#include "cars/sources.h"
#include "fh1data/archive.h"

namespace audio {
namespace {

std::string lower_ascii(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

inline unsigned char tolower_ascii_fast(unsigned char c) noexcept {
  return (c >= 'A' && c <= 'Z') ? static_cast<unsigned char>(c + 32u) : c;
}

inline bool iequals_low_key(std::string_view pre_low, std::string_view orig, std::string_view query) noexcept {
  const std::string_view key = !pre_low.empty() ? pre_low : orig;
  if (key.size() != query.size()) return false;
  if (!pre_low.empty()) {
    for (size_t i = 0; i < key.size(); ++i) {
      if (static_cast<unsigned char>(key[i]) != tolower_ascii_fast(static_cast<unsigned char>(query[i]))) return false;
    }
    return true;
  }
  for (size_t i = 0; i < key.size(); ++i) {
    if (tolower_ascii_fast(static_cast<unsigned char>(key[i])) !=
        tolower_ascii_fast(static_cast<unsigned char>(query[i]))) {
      return false;
    }
  }
  return true;
}

inline bool istarts_with_low_key(std::string_view query, std::string_view pre_low) noexcept {
  if (query.size() < pre_low.size()) return false;
  for (size_t i = 0; i < pre_low.size(); ++i) {
    if (tolower_ascii_fast(static_cast<unsigned char>(query[i])) != static_cast<unsigned char>(pre_low[i])) {
      return false;
    }
  }
  return true;
}

std::string read_text(const std::filesystem::path& p) {
  return io_read_text(p);
}

std::string normalize_rel(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    if (c == '\\') c = '/';
    else c = char(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

// Reads a TU4 override XML (e.g. "audio/cars/Tires/SurfaceChanges.xml" or
// "audio/collisions/CollisionData.xml") from title-update-v4/media.zip or
// an extracted TU4 directory under `state_root`.
std::string read_tu4_override_xml(const std::filesystem::path& game_root, const std::filesystem::path& state_root,
                                  std::string_view rel_under_media) {
  if (state_root.empty() || rel_under_media.empty()) return {};
  std::error_code ec;
  const std::string want = normalize_rel(rel_under_media);
  const std::string want_media = "media/" + want;

  // 1. Loose extracted TU4 files under state_root/title-update-v4/.
  const std::filesystem::path loose_candidates[] = {
      state_root / "title-update-v4" / "media" / rel_under_media,
      state_root / "title-update-v4" / rel_under_media,
  };
  for (const auto& p : loose_candidates) {
    if (std::filesystem::exists(p, ec)) {
      std::string txt = read_text(p);
      if (!txt.empty()) return txt;
    }
  }

  // 2. title-update-v4/media.zip (discovered via cars::Install or directly under state_root).
  std::filesystem::path v4_zip;
  cars::Install inst;
  if (!game_root.empty() && cars::discover_install(game_root, state_root, {}, inst, nullptr) &&
      !inst.v4_media_zip.empty()) {
    v4_zip = inst.v4_media_zip;
  } else {
    const auto direct = state_root / "title-update-v4" / "media.zip";
    if (std::filesystem::exists(direct, ec)) v4_zip = direct;
  }
  if (v4_zip.empty() || !std::filesystem::exists(v4_zip, ec)) return {};
  if (auto z = fh1::Archive::open(v4_zip, nullptr)) {
    for (const auto& m : z->members()) {
      const std::string nm = normalize_rel(m.name);
      if (nm == want || nm == want_media) {
        const auto rr = z->read(m.name);
        if (rr.ok() && !rr.data.empty()) {
          return std::string(reinterpret_cast<const char*>(rr.data.data()), rr.data.size());
        }
      }
    }
  }
  return {};
}

std::string join_group_event(const XmlNode* n) {
  if (!n) return {};
  const std::string g = n->attr("Group");
  const std::string e = n->attr("Event");
  if (g.empty() || e.empty()) return {};
  return g + "/" + e;
}

Param read_param_node(const XmlNode* node) {
  Param p;
  if (!node) return p;
  const XmlNode* coeff = node->child("PhysicsCoeff");
  const XmlNode* curve = node->child("ThreePointCurve");
  if (!coeff || !curve) return p;
  p.present = true;
  auto c01 = [](double v) { return std::clamp(v, 0.0, 1.0); };
  p.rpm = c01(coeff->number("RPM"));
  p.throttle = c01(coeff->number("Throttle"));
  p.pos_torque = c01(coeff->number("PosTorque"));
  p.neg_torque = c01(coeff->number("NegTorque"));
  for (int k = 0; k < 3; ++k) {
    const std::string i = std::to_string(k);
    p.x[size_t(k)] = c01(curve->number("x" + i, 0.5 * k));
    p.y[size_t(k)] = curve->number("y" + i, 1.0);
  }
  return p;
}

void read_rolloff(const XmlNode* section, bool replay, RolloffCurve& out) {
  if (!section) return;
  const XmlNode* node = section->child(replay ? "Replay" : "Gameplay");
  if (!node) node = section->child("Gameplay");
  if (!node) return;
  out.min_dist = float(node->number("minDist", out.min_dist));
  out.max_dist = float(node->number("maxDist", out.max_dist));
  out.begin_fade_to_zero_dist = float(node->number("beginFadeToZeroDist", out.begin_fade_to_zero_dist));
  out.fade_to_zero_dist = float(node->number("fadeToZeroDist", out.fade_to_zero_dist));
}

}  // namespace

// --------------------------------------------------------------- TiresConfig

bool TiresConfig::parse_tires(std::string_view xml, std::string* error) {
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  surfaces.clear();
  for (const auto& ch : root.children) {
    if (!iequals(ch.name, "SurfaceMap")) continue;
    TireSurfaceEntry e;
    e.physics_surface = ch.attr("PhysicsSurface");
    e.lod1_group = ch.attr("Lod1EventGroup");
    e.lod2_group = ch.attr("Lod2EventGroup");
    e.surface_index = int(ch.number("SurfaceIndex", 0));
    e.physics_surface_low = lower_ascii(e.physics_surface);
    e.lod1_group_low = lower_ascii(e.lod1_group);
    if (!e.physics_surface.empty()) surfaces.push_back(std::move(e));
  }
  return !surfaces.empty();
}

bool TiresConfig::parse_surface_changes(std::string_view xml, std::string* error) {
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  changes.clear();
  auto read_gain = [](const XmlNode& n) {
    if (n.has("Gain")) return float(std::clamp(n.number("Gain", 1.0), 0.0, 4.0));
    if (n.has("Volume")) return float(std::clamp(n.number("Volume", 1.0), 0.0, 4.0));
    return 1.0f;
  };
  auto read_pitch = [](const XmlNode& n) {
    return float(std::clamp(n.number("Pitch", 1.0), 0.25, 4.0));
  };
  for (const auto& ch : root.children) {
    if (!iequals(ch.name, "Surfaces")) continue;
    SurfaceChangePair p;
    p.s1 = ch.attr("Surface1");
    p.s2 = ch.attr("Surface2");
    p.s1_low = lower_ascii(p.s1);
    p.s2_low = lower_ascii(p.s2);
    if (const XmlNode* a = ch.child("S1toS2")) {
      p.s1_to_s2 = a->attr("Event");
      p.s1_to_s2_gain = read_gain(*a);
      p.s1_to_s2_pitch = read_pitch(*a);
    }
    if (const XmlNode* b = ch.child("S2toS1")) {
      p.s2_to_s1 = b->attr("Event");
      p.s2_to_s1_gain = read_gain(*b);
      p.s2_to_s1_pitch = read_pitch(*b);
    }
    if (!p.s1.empty() && !p.s2.empty()) changes.push_back(std::move(p));
  }
  return !changes.empty();
}

bool TiresConfig::merge_tires(std::string_view xml, std::string* error) {
  TiresConfig overlay;
  if (!overlay.parse_tires(xml, error)) return false;
  for (auto& ov : overlay.surfaces) {
    bool replaced = false;
    for (auto& s : surfaces) {
      if (iequals(s.physics_surface, ov.physics_surface)) {
        s = ov;
        replaced = true;
        break;
      }
    }
    if (!replaced) surfaces.push_back(std::move(ov));
  }
  return true;
}

bool TiresConfig::merge_surface_changes(std::string_view xml, std::string* error) {
  TiresConfig overlay;
  if (!overlay.parse_surface_changes(xml, error)) return false;
  for (auto& ov : overlay.changes) {
    bool replaced = false;
    for (auto& c : changes) {
      if ((iequals(c.s1, ov.s1) && iequals(c.s2, ov.s2)) || (iequals(c.s1, ov.s2) && iequals(c.s2, ov.s1))) {
        c = ov;
        replaced = true;
        break;
      }
    }
    if (!replaced) changes.push_back(std::move(ov));
  }
  return true;
}

bool TiresConfig::apply_physics_surface_types_xml(std::string_view xml) {
  XmlNode root;
  if (!parse_xml(xml, root, nullptr)) return false;
  const XmlNode* list = iequals(root.name, "SurfaceTypes") ? &root : root.child("SurfaceTypes");
  if (!list || list->children.empty()) return false;
  physics_surfaces_by_index.clear();
  physics_surfaces_by_index.reserve(list->children.size());
  for (const auto& ch : list->children) {
    if (!ch.name.empty()) physics_surfaces_by_index.push_back(ch.name);
  }
  if (physics_surfaces_by_index.empty()) return false;
  bool any_explicit = false;
  for (const auto& s : surfaces) {
    if (s.surface_index != 0) {
      any_explicit = true;
      break;
    }
  }
  if (!any_explicit) {
    for (auto& s : surfaces) {
      int matched = -1;
      for (size_t i = 0; i < physics_surfaces_by_index.size(); ++i) {
        if (iequals(physics_surfaces_by_index[i], s.physics_surface)) {
          matched = int(i);
          break;
        }
      }
      s.surface_index = matched;
    }
    surface_index_from_physics_xml = true;
  }
  return true;
}

bool TiresConfig::load(const std::filesystem::path& game_root, std::string* error,
                       const std::filesystem::path& state_root) {
  const auto dir = game_root / "media" / "audio" / "cars" / "Tires";
  const auto base_tires = dir / "Tires.xml";
  const auto resolved_tires = cars::mods::resolve(base_tires);
  const bool mod_tires = (resolved_tires != base_tires);

  const auto base_sc = dir / "SurfaceChanges.xml";
  const auto resolved_sc = cars::mods::resolve(base_sc);
  const bool mod_sc = (resolved_sc != base_sc);

  const std::string t = read_text(resolved_tires);
  bool ok = !t.empty() && parse_tires(t, error);
  if (!mod_tires && !state_root.empty()) {
    const std::string tu4_t = read_tu4_override_xml(game_root, state_root, "audio/cars/Tires/Tires.xml");
    if (!tu4_t.empty()) {
      ok = ok ? (merge_tires(tu4_t, nullptr) || ok) : parse_tires(tu4_t, error);
    }
  }
  if (!ok) return false;

  bool any_nonzero_idx = false;
  for (const auto& s : surfaces) {
    if (s.surface_index != 0) {
      any_nonzero_idx = true;
      break;
    }
  }
  if (!any_nonzero_idx) {
    const std::string st_xml = read_text(cars::mods::resolve(game_root / "media" / "physics" / "surfaceTypes.xml"));
    if (!st_xml.empty()) (void)apply_physics_surface_types_xml(st_xml);
  }

  const std::string sc = read_text(resolved_sc);
  bool have_sc = !sc.empty() && parse_surface_changes(sc, nullptr);
  if (!mod_sc && !state_root.empty()) {
    const std::string tu4_sc = read_tu4_override_xml(game_root, state_root, "audio/cars/Tires/SurfaceChanges.xml");
    if (!tu4_sc.empty()) {
      if (have_sc) merge_surface_changes(tu4_sc, nullptr);
      else parse_surface_changes(tu4_sc, nullptr);
    }
  }
  return true;
}

const TireSurfaceEntry* TiresConfig::find_surface(std::string_view physics_surface) const noexcept {
  for (const auto& s : surfaces)
    if (iequals_low_key(s.physics_surface_low, s.physics_surface, physics_surface)) return &s;
  return nullptr;
}

const TireSurfaceEntry* TiresConfig::find_surface_by_index(int surface_index) const noexcept {
  if (surface_index < 0) return nullptr;
  for (const auto& s : surfaces)
    if (s.surface_index == surface_index) return &s;
  return nullptr;
}

std::string_view TiresConfig::physics_surface_name_by_index(int surface_index) const noexcept {
  if (surface_index < 0 || size_t(surface_index) >= physics_surfaces_by_index.size()) return {};
  return physics_surfaces_by_index[size_t(surface_index)];
}

int TiresConfig::find_surface_entry_index(std::string_view physics_surface) const noexcept {
  for (size_t i = 0; i < surfaces.size(); ++i)
    if (iequals_low_key(surfaces[i].physics_surface_low, surfaces[i].physics_surface, physics_surface)) return int(i);
  return -1;
}

const TireSurfaceEntry* TiresConfig::surface_at(int entry_index) const noexcept {
  if (entry_index < 0 || size_t(entry_index) >= surfaces.size()) return nullptr;
  return &surfaces[size_t(entry_index)];
}

std::string TiresConfig::surface_change_event(std::string_view from_surface, std::string_view to_surface) const {
  return surface_change_spec(from_surface, to_surface).event;
}

SurfaceChangeSpecView TiresConfig::surface_change_spec_view(std::string_view from_surface,
                                                            std::string_view to_surface) const noexcept {
  if (iequals_low_key({}, from_surface, to_surface)) return {};
  for (const auto& c : changes) {
    if (iequals_low_key(c.s1_low, c.s1, from_surface) && iequals_low_key(c.s2_low, c.s2, to_surface)) {
      return {c.s1_to_s2, c.s1_to_s2_gain, c.s1_to_s2_pitch};
    }
    if (iequals_low_key(c.s2_low, c.s2, from_surface) && iequals_low_key(c.s1_low, c.s1, to_surface)) {
      return {c.s2_to_s1, c.s2_to_s1_gain, c.s2_to_s1_pitch};
    }
  }
  return {};
}

SurfaceChangeSpecView TiresConfig::surface_change_spec_view_by_index(int from_idx, int to_idx) const noexcept {
  if (from_idx == to_idx || from_idx < 0 || to_idx < 0) return {};
  const auto* a = find_surface_by_index(from_idx);
  const auto* b = find_surface_by_index(to_idx);
  if (!a || !b) return {};
  return surface_change_spec_view(a->physics_surface, b->physics_surface);
}

SurfaceChangeSpecView TiresConfig::surface_change_spec_view_by_entry(int from_entry, int to_entry) const noexcept {
  if (from_entry == to_entry || from_entry < 0 || to_entry < 0) return {};
  const auto* a = surface_at(from_entry);
  const auto* b = surface_at(to_entry);
  if (!a || !b) return {};
  return surface_change_spec_view(a->physics_surface, b->physics_surface);
}

SurfaceChangeSpec TiresConfig::surface_change_spec(std::string_view from_surface, std::string_view to_surface) const {
  const auto v = surface_change_spec_view(from_surface, to_surface);
  return {std::string(v.event), v.gain, v.pitch};
}

SurfaceChangeSpec TiresConfig::surface_change_spec_by_index(int from_idx, int to_idx) const {
  const auto v = surface_change_spec_view_by_index(from_idx, to_idx);
  return {std::string(v.event), v.gain, v.pitch};
}

// ------------------------------------------------------ CollisionAudioConfig

bool CollisionAudioConfig::parse(std::string_view xml, std::string* error) {
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  ms_between_diff_collisions = root.number("MSBetweenDiffCollisions", 75.0);
  pairs.clear();
  for (const auto& ch : root.children) {
    const bool is_break = iequals(ch.name, "BreakEvent");
    if (!iequals(ch.name, "CollisionEvent") && !is_break) continue;
    CollisionEventSpec s;
    s.surface1 = ch.attr("Surface1");
    s.surface2 = ch.attr("Surface2");
    s.surface1_low = lower_ascii(s.surface1);
    s.surface2_low = lower_ascii(s.surface2);
    if (is_break) {
      std::string sm = ch.attr("Smashable");
      if (sm.empty()) sm = ch.attr("Object");
      if (sm.empty()) sm = ch.attr("Name");
      const size_t dot = sm.find('.');
      s.smashable_stem = lower_ascii(dot == std::string::npos ? sm : sm.substr(0, dot));
    }
    s.is_break = is_break;
    s.impact3d = join_group_event(ch.child("Impact3D"));
    s.impact_lfe = join_group_event(ch.child("ImpactLFE"));
    const std::string lfe_low = lower_ascii(s.impact_lfe);
    s.impact_lfe_silent = s.impact_lfe.empty() || lfe_low == "none" || lfe_low == "silent";
    s.scrape3d = join_group_event(ch.child("Scrape3D"));
    s.whoosh3d = join_group_event(ch.child("Whoosh3D"));
    pairs.push_back(std::move(s));
  }
  return !pairs.empty();
}

bool CollisionAudioConfig::merge(std::string_view xml, std::string* error) {
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  if (root.has("MSBetweenDiffCollisions")) {
    ms_between_diff_collisions = root.number("MSBetweenDiffCollisions", ms_between_diff_collisions);
  }
  CollisionAudioConfig overlay;
  if (!overlay.parse(xml, error)) return false;
  for (auto& ov : overlay.pairs) {
    bool replaced = false;
    for (auto& p : pairs) {
      if (p.is_break != ov.is_break) continue;
      bool match = false;
      if (p.is_break && (!p.smashable_stem.empty() || !ov.smashable_stem.empty())) {
        match = iequals(p.smashable_stem, ov.smashable_stem);
      } else {
        match = (iequals(p.surface1, ov.surface1) && iequals(p.surface2, ov.surface2)) ||
                (iequals(p.surface1, ov.surface2) && iequals(p.surface2, ov.surface1));
      }
      if (match) {
        p = ov;
        replaced = true;
        break;
      }
    }
    if (!replaced) pairs.push_back(std::move(ov));
  }
  return true;
}

bool CollisionAudioConfig::load(const std::filesystem::path& game_root, std::string* error,
                                const std::filesystem::path& state_root) {
  const auto base_p = game_root / "media" / "audio" / "collisions" / "CollisionData.xml";
  const auto p = cars::mods::resolve(base_p);
  const bool mod_overridden = (p != base_p);
  const std::string t = read_text(p);
  bool ok = !t.empty() && parse(t, error);
  if (!mod_overridden && !state_root.empty()) {
    const std::string tu4 = read_tu4_override_xml(game_root, state_root, "audio/collisions/CollisionData.xml");
    if (!tu4.empty()) {
      ok = ok ? (merge(tu4, nullptr) || ok) : parse(tu4, error);
    }
  }
  if (!ok && error && error->empty()) *error = "cannot read " + p.string();
  return ok;
}

const CollisionEventSpec* CollisionAudioConfig::find_pair(std::string_view s1, std::string_view s2) const noexcept {
  for (const auto& p : pairs) {
    if (p.is_break) continue;
    if ((iequals_low_key(p.surface1_low, p.surface1, s1) && iequals_low_key(p.surface2_low, p.surface2, s2)) ||
        (iequals_low_key(p.surface1_low, p.surface1, s2) && iequals_low_key(p.surface2_low, p.surface2, s1)))
      return &p;
  }
  return nullptr;
}

const CollisionEventSpec* CollisionAudioConfig::find_break(std::string_view smashable_stem) const noexcept {
  if (smashable_stem.empty()) return nullptr;
  const size_t dot = smashable_stem.find('.');
  const std::string_view want = (dot == std::string_view::npos) ? smashable_stem : smashable_stem.substr(0, dot);
  for (const auto& p : pairs) {
    if (!p.is_break || p.smashable_stem.empty()) continue;
    if (iequals_low_key(p.smashable_stem, p.smashable_stem, want)) return &p;
  }
  // Suffix-stripped fallback (e.g. co_clrd_fencef_01 -> co_clrd_fencef), zero heap allocation.
  for (const auto& p : pairs) {
    if (!p.is_break || p.smashable_stem.size() < 4) continue;
    if (want.size() > p.smashable_stem.size() && istarts_with_low_key(want, p.smashable_stem) &&
        (want[p.smashable_stem.size()] == '_' || want[p.smashable_stem.size()] == '.')) {
      return &p;
    }
  }
  return nullptr;
}

// ---------------------------------------------------------------- UiAudioMap

bool UiAudioEntry::is_blank() const {
  return cue.empty() || iequals(cue, "Blank") || group.empty() || iequals(group, "UIInGame/UI/Blank");
}

std::string UiAudioEntry::full_path() const {
  if (is_blank()) return {};
  return group + "/" + cue;
}

bool UiAudioMap::parse(std::string_view xml, std::string* error) {
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  defaults.clear();
  overrides.clear();
  scene_overrides.clear();

  auto read_event_node = [](const XmlNode& n) -> UiAudioEntry {
    UiAudioEntry e;
    e.play = n.attr("play");
    // Tolerates the disc typo `ggroup` on VO_PopUp_OthersStorefront.
    e.group = n.has("group") ? n.attr("group") : n.attr("ggroup");
    // XmlNode::attr returns the first matching attribute (first-wins rule).
    e.cue = n.attr("cue");
    e.is_looping = iequals(n.attr("isLooping"), "true");
    return e;
  };

  if (const XmlNode* defs = root.child("defaults")) {
    for (const auto& ch : defs->children)
      if (iequals(ch.name, "event")) defaults.push_back(read_event_node(ch));
  }
  if (const XmlNode* ovs = root.child("overrides")) {
    for (const auto& ov : ovs->children) {
      if (!iequals(ov.name, "override")) continue;
      auto& list = overrides[lower_ascii(ov.attr("name"))];
      for (const auto& ch : ov.children)
        if (iequals(ch.name, "event")) list.push_back(read_event_node(ch));
    }
  }
  if (const XmlNode* sovs = root.child("scene_overrides")) {
    for (const auto& sc : sovs->children)
      if (iequals(sc.name, "scene")) scene_overrides[lower_ascii(sc.attr("name"))] = lower_ascii(sc.attr("override"));
  }
  return !defaults.empty();
}

bool UiAudioMap::load(const std::filesystem::path& game_root, std::string* error) {
  const auto p = cars::mods::resolve(game_root / "media" / "audio" / "UI" / "ui4audio.xml");
  const std::string t = read_text(p);
  if (t.empty()) {
    if (error) *error = "cannot read " + p.string();
    return false;
  }
  return parse(t, error);
}

int UiAudioMap::total_entries() const {
  int n = int(defaults.size());
  for (const auto& [k, list] : overrides) n += int(list.size());
  return n;
}

const UiAudioEntry* UiAudioMap::resolve(std::string_view play_name, std::string_view scene_name) const {
  if (!scene_name.empty()) {
    if (auto sit = scene_overrides.find(lower_ascii(scene_name)); sit != scene_overrides.end()) {
      if (auto oit = overrides.find(sit->second); oit != overrides.end()) {
        for (const auto& e : oit->second)
          if (iequals(e.play, play_name)) return &e;
      }
    }
  }
  for (const auto& e : defaults)
    if (iequals(e.play, play_name)) return &e;
  return nullptr;
}

// ------------------------------------------------------------ BackfireConfig

bool BackfireConfig::parse_timer(std::string_view xml, std::string* error) {
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  size_t idx = 0;
  for (const auto& ch : root.children) {
    if (!iequals(ch.name, "Backfire") || idx >= levels.size()) continue;
    if (const XmlNode* tm = ch.child("Timer")) {
      levels[idx].min_time_ms = tm->number("MinTime", 0);
      levels[idx].max_time_ms = tm->number("MaxTime", 0);
      levels[idx].min_norm_rpm = tm->number("MinNormRPM", 0);
      levels[idx].max_norm_rpm = tm->number("MaxNormRPM", 0);
      levels[idx].silence_weighting = tm->number("SilenceWeighting", 100);
    }
    ++idx;
  }
  return idx > 0;
}

bool BackfireConfig::parse_volume(std::string_view xml, std::string* error) {
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  size_t idx = 0;
  for (const auto& ch : root.children) {
    if (!iequals(ch.name, "Backfire") || idx >= levels.size()) continue;
    levels[idx].volume = read_param_node(ch.child("Volume"));
    ++idx;
  }
  return idx > 0;
}

bool BackfireConfig::load(const std::filesystem::path& game_root, std::string* error) {
  const auto dir = game_root / "media" / "audio";
  const std::string t = read_text(cars::mods::resolve(dir / "BackfireTimerConfig.xml"));
  const std::string v = read_text(cars::mods::resolve(dir / "BackfireVolumeConfig.xml"));
  if (t.empty() || !parse_timer(t, error)) return false;
  if (!v.empty()) parse_volume(v, nullptr);
  return true;
}

// ------------------------------------------------------------- RolloffConfig

float RolloffCurve::eval(float distance_m, float fov_scale) const {
  const float s = std::max(0.01f, fov_scale);
  const float d = std::max(0.0f, distance_m);
  const float p1 = min_dist * s;
  const float p2 = max_dist * s;
  const float p3 = begin_fade_to_zero_dist * s;
  const float p4 = fade_to_zero_dist * s;
  const float p5 = p4 + 100.0f;
  auto lerp_seg = [](float x, float x0, float y0, float x1, float y1) {
    const float span = x1 - x0;
    if (span <= 1e-6f) return y1;
    return y0 + (y1 - y0) * ((x - x0) / span);
  };
  if (d <= p1) return 1.0f;
  if (d <= p2) return lerp_seg(d, p1, 1.0f, p2, vol_pct1);
  if (d <= p3) return lerp_seg(d, p2, vol_pct1, p3, vol_pct2);
  if (d <= p4) return lerp_seg(d, p3, vol_pct2, p4, vol_pct3);
  if (d <= p5) return lerp_seg(d, p4, vol_pct3, p5, 0.0f);
  return 0.0f;
}

void RolloffConfig::set_volume_percentages(float p1, float p2, float p3) {
  const float c1 = std::clamp(p1, 0.0f, 1.0f);
  const float c2 = std::clamp(p2, 0.0f, c1);
  const float c3 = std::clamp(p3, 0.0f, c2);
  for (RolloffCurve* c :
       {&intake_chuff, &burble, &backfire, &chassis_intake, &chassis_ambient, &chassis_exhaust_l, &chassis_exhaust_r}) {
    c->vol_pct1 = c1, c->vol_pct2 = c2, c->vol_pct3 = c3;
  }
}

bool RolloffConfig::parse(std::string_view xml, bool replay, std::string* error) {
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  read_rolloff(root.child("IntakeChuff"), replay, intake_chuff);
  read_rolloff(root.child("Burble"), replay, burble);
  read_rolloff(root.child("Backfire"), replay, backfire);
  if (const XmlNode* ch = root.child("Chassis")) {
    read_rolloff(ch->child("EngineIntake"), replay, chassis_intake);
    read_rolloff(ch->child("EngineAmbient"), replay, chassis_ambient);
    read_rolloff(ch->child("ExhaustL"), replay, chassis_exhaust_l);
    read_rolloff(ch->child("ExhaustR"), replay, chassis_exhaust_r);
  }
  return true;
}

bool RolloffConfig::load(const std::filesystem::path& game_root, bool traffic, bool replay, std::string* error) {
  const auto p = cars::mods::resolve(game_root / "media" / "audio" /
                                     (traffic ? "GlobalRolloffsTraffic.xml" : "GlobalRolloffs.xml"));
  const std::string t = read_text(p);
  if (t.empty()) {
    if (error) *error = "cannot read " + p.string();
    return false;
  }
  return parse(t, replay, error);
}

float replay_fov_rolloff_scale(float fov_rad, float fov_ref_rad, float listener_scalar) {
  const float u = std::clamp((fov_rad - fov_ref_rad) * (-1.8867925f), 0.0f, 1.0f);
  return 1.0f + u * listener_scalar;
}

float collision_momentum_diff_from_si(float impulse_si_ns) {
  if (!std::isfinite(impulse_si_ns)) return 0.0f;
  return std::clamp(std::fabs(impulse_si_ns) / 100.0f, 0.0f, 299.0f);
}

Vec3f clamp_audio_position(Vec3f p) {
  return {std::clamp(p.x, -20000.0f, 20000.0f), std::clamp(p.y, -20000.0f, 20000.0f),
          std::clamp(p.z, -20000.0f, 20000.0f)};
}

Vec3f clamp_audio_velocity(Vec3f v) {
  return {std::clamp(v.x, -300.0f, 300.0f), std::clamp(v.y, -300.0f, 300.0f), std::clamp(v.z, -300.0f, 300.0f)};
}

float compute_doppler_pitch(Vec3f listener_pos, Vec3f listener_vel, Vec3f emitter_pos, Vec3f emitter_vel,
                            float doppler_factor) {
  if (doppler_factor <= 0.0f) return 1.0f;
  const Vec3f lp = clamp_audio_position(listener_pos);
  const Vec3f ep = clamp_audio_position(emitter_pos);
  const Vec3f lv = clamp_audio_velocity(listener_vel);
  const Vec3f ev = clamp_audio_velocity(emitter_vel);
  const float dx = ep.x - lp.x, dy = ep.y - lp.y, dz = ep.z - lp.z;
  const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
  if (dist < 1e-3f) return 1.0f;
  const float nx = dx / dist, ny = dy / dist, nz = dz / dist;
  // Positive radial speed = moving away from listener.
  const float v_em = (ev.x * nx + ev.y * ny + ev.z * nz) * doppler_factor;
  const float v_ls = (lv.x * nx + lv.y * ny + lv.z * nz) * doppler_factor;
  constexpr float kSpeedOfSound = 340.0f;
  const float num = std::max(10.0f, kSpeedOfSound + v_ls);
  const float den = std::max(10.0f, kSpeedOfSound + v_em);
  return std::clamp(num / den, 0.5f, 2.0f);
}

void compute_stereo_pan(Vec3f listener_pos, Vec3f listener_right, Vec3f emitter_pos, float& left, float& right) {
  const Vec3f lp = clamp_audio_position(listener_pos);
  const Vec3f ep = clamp_audio_position(emitter_pos);
  const float dx = ep.x - lp.x, dy = ep.y - lp.y, dz = ep.z - lp.z;
  const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
  if (dist < 1e-3f) {
    left = right = 0.70710678f;
    return;
  }
  const float pan = std::clamp((dx * listener_right.x + dy * listener_right.y + dz * listener_right.z) / dist,
                               -1.0f, 1.0f);
  const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;  // 0..pi/2
  left = std::cos(angle);
  right = std::sin(angle);
}

BovVariant select_bov_variant(double turbo_psi) {
  if (turbo_psi > 13.0) return BovVariant::kHi;
  if (turbo_psi > 4.5) return BovVariant::kLo;
  return BovVariant::kNone;
}

}  // namespace audio
