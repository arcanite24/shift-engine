// Retail FH2 GameObjs.xml & Destination XML world-placement extractors (boards, barns, speed activities, hubs).
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <span>
#include <unordered_map>

#include "audio/xml.h"
#include "games/fh2/fh2_catalog.h"
#include "shift/core/string_utils.h"

namespace shift::games::fh2::detail {
namespace {

using shift::core::lower_ascii;

bool natural_less(std::string_view a, std::string_view b) {
  size_t ia = 0, ib = 0;
  while (ia < a.size() && ib < b.size()) {
    const unsigned char ca = static_cast<unsigned char>(a[ia]), cb = static_cast<unsigned char>(b[ib]);
    if (std::isdigit(ca) && std::isdigit(cb)) {
      uint64_t na = 0, nb = 0;
      const size_t sa = ia, sb = ib;
      while (ia < a.size() && std::isdigit(static_cast<unsigned char>(a[ia])))
        na = na * 10u + static_cast<uint64_t>(a[ia++] - '0');
      while (ib < b.size() && std::isdigit(static_cast<unsigned char>(b[ib])))
        nb = nb * 10u + static_cast<uint64_t>(b[ib++] - '0');
      if (na != nb) return na < nb;
      if (ia - sa != ib - sb) return (ia - sa) < (ib - sb);
    } else {
      const char la = static_cast<char>(std::tolower(ca)), lb = static_cast<char>(std::tolower(cb));
      if (la != lb) return la < lb;
      ++ia, ++ib;
    }
  }
  return ia == a.size() && ib < b.size();
}

std::string sanitize_key(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (unsigned char c : s) {
    if (std::isalnum(c)) {
      out.push_back(static_cast<char>(std::tolower(c)));
    } else if (c == ' ' || c == '-' || c == '_') {
      if (!out.empty() && out.back() != '_') out.push_back('_');
    }
  }
  while (!out.empty() && out.back() == '_') out.pop_back();
  return out;
}

void upsert_hub_trigger(std::vector<Fh2DestinationHub>& list, const std::string& key, const std::string& name,
                        bool has_pos, const std::array<double, 3>& pos, double area_r, double trig_r, double max_mph,
                        bool is_festival, int64_t& next_id) {
  for (auto& h : list) {
    if (h.key == key) {
      if (has_pos) h.position = pos;
      if (area_r > 5.0) h.radius_m = area_r;
      if (trig_r > 1.0) h.hub_trigger_radius_m = trig_r;
      if (max_mph > 1.0) h.hub_trigger_max_mph = max_mph;
      return;
    }
  }
  Fh2DestinationHub h{};
  h.id = next_id++;
  h.key = key;
  h.display_name = name;
  h.position = pos;
  h.radius_m = area_r > 5.0 ? area_r : 140.0;
  h.hub_trigger_radius_m = trig_r > 1.0 ? trig_r : 25.0;
  h.hub_trigger_max_mph = max_mph > 1.0 ? max_mph : 50.0;
  h.is_festival_central = is_festival || (key == "nice" || key == "festival" || key == "festival_garage");
  list.push_back(std::move(h));
}

void collect_destination_activity(const audio::XmlNode& act,
                                  const std::map<std::string, Fh2GameObjPlacement>& game_objects,
                                  std::vector<Fh2DestinationHub>& hubs,
                                  std::vector<Fh2DestinationHub>& festival_triggers, int64_t& next_id) {
  std::string authored_area_key;
  double authored_max_mph = 0.0;
  for (const auto& ch : act.children) {
    if (audio::iequals(ch.name, "RoadTrip") && !authored_area_key.empty()) {
      auto& list = authored_area_key == "festival" ? festival_triggers : hubs;
      const auto id = static_cast<int64_t>(ch.number("locationId", -1.0));
      const auto hub = std::ranges::find(list, authored_area_key, &Fh2DestinationHub::key);
      if (hub != list.end() && id >= 0 && hub->id == id) hub->area_trigger_max_mph = authored_max_mph;
      authored_area_key.clear();
      continue;
    }
    const bool is_hub_tz = audio::iequals(ch.name, "HubTriggerZone");
    const bool is_area_tz = audio::iequals(ch.name, "AreaTriggerZone");
    const bool is_fest_garage =
        audio::iequals(ch.name, "TriggerZone") && audio::iequals(ch.attr("object"), "festival_garage");
    if (!is_hub_tz && !is_area_tz && !is_fest_garage) continue;

    const std::string obj_lo = lower_ascii(ch.has("object") ? ch.attr("object") : ch.attr("name"));
    if (obj_lo.empty()) continue;
    const std::string key = normalize_hub_alias(obj_lo);
    const bool is_fest = (key == "festival" || key == "festival_garage");
    std::array<double, 3> pos{0.0, 0.0, 0.0};
    bool has_pos = false;
    if (const auto it = game_objects.find(obj_lo); it != game_objects.end()) {
      pos = it->second.position;
      has_pos = true;
    }
    const double rad = ch.number("radius", is_area_tz ? 350.0 : 25.0);
    const double mph = ch.number("maxMPH", is_fest_garage ? 60.0 : 50.0);
    if (is_area_tz && has_pos && ch.number("radius", 0.0) > 5.0 && ch.number("maxMPH", 0.0) > 0.0 &&
        audio::iequals(ch.attr("requires_input"), "false")) {
      authored_area_key = key;
      authored_max_mph = mph;
    }
    const std::string label = is_fest ? std::string("Horizon Festival") : humanize_id(key, key);
    int64_t fest_id = 0;
    upsert_hub_trigger(is_fest ? festival_triggers : hubs, key, label, has_pos, pos, is_area_tz ? rad : 0.0,
                       is_area_tz ? 0.0 : rad, is_area_tz ? 0.0 : mph, is_fest, is_fest ? fest_id : next_id);
  }
}

void walk_destination_nodes(const audio::XmlNode& node, const std::map<std::string, Fh2GameObjPlacement>& game_objects,
                            std::vector<Fh2DestinationHub>& hubs, std::vector<Fh2DestinationHub>& festival_triggers,
                            int64_t& next_id) {
  if (audio::iequals(node.name, "Activity")) {
    collect_destination_activity(node, game_objects, hubs, festival_triggers, next_id);
    return;
  }
  for (const auto& ch : node.children) {
    walk_destination_nodes(ch, game_objects, hubs, festival_triggers, next_id);
  }
}

void collect_gameobjs_recursive(const audio::XmlNode& node, std::vector<Fh2GameObjPlacement>& out) {
  if (node.has("GameplayID")) {
    const std::string gid = node.attr("GameplayID");
    if (!gid.empty()) {
      Fh2GameObjPlacement p{};
      p.gameplay_id = gid;
      if (const auto* pos = node.child("Pos")) {
        p.position = {pos->number("x", 0.0), pos->number("y", 0.0), pos->number("z", 0.0)};
      }
      if (const auto* ori = node.child("Orientation")) {
        if (const auto* zax = ori->child("ZAxis")) {
          const double zx = zax->number("x", 0.0), zz = zax->number("z", 1.0);
          if (std::hypot(zx, zz) > 1e-6) p.yaw_rad = std::atan2(zx, zz);
        } else if (const auto* xax = ori->child("XAxis")) {
          const double xx = xax->number("x", 1.0), xz = xax->number("z", 0.0);
          if (std::hypot(xx, xz) > 1e-6) p.yaw_rad = std::atan2(-xz, xx);
        }
      }
      out.push_back(std::move(p));
    }
    return;
  }
  for (const auto& ch : node.children) collect_gameobjs_recursive(ch, out);
}

freeroam::SpeedGate make_gate_from_poles(const std::array<double, 3>& left, const std::array<double, 3>& right) {
  return {left,
          right,
          {0.5 * (left[0] + right[0]), 0.5 * (left[1] + right[1]), 0.5 * (left[2] + right[2])},
          std::hypot(right[0] - left[0], right[2] - left[2])};
}

freeroam::SpeedGate make_gate_from_center_dir(const std::array<double, 3>& center, double fwd_x, double fwd_z,
                                              double half_width = 9.0) {
  const double len = std::hypot(fwd_x, fwd_z);
  const double fx = (len > 1e-6) ? (fwd_x / len) : 0.0, fz = (len > 1e-6) ? (fwd_z / len) : 1.0;
  const double rx = fz, rz = -fx;
  return make_gate_from_poles({center[0] - rx * half_width, center[1], center[2] - rz * half_width},
                              {center[0] + rx * half_width, center[1], center[2] + rz * half_width});
}

struct FarthestPair {
  size_t i = 0;
  size_t j = 1;
  double dist = -1.0;
};

FarthestPair find_farthest_xz_pair(const std::vector<Fh2GameObjPlacement>& pts) {
  FarthestPair best{};
  for (size_t i = 0; i < pts.size(); ++i) {
    for (size_t j = i + 1u; j < pts.size(); ++j) {
      const double d = std::hypot(pts[j].position[0] - pts[i].position[0], pts[j].position[2] - pts[i].position[2]);
      if (d > best.dist) best = {i, j, d};
    }
  }
  return best;
}

std::string strip_speed_suffixes(std::string_view low, size_t min_prefix, std::span<const std::string_view> suffixes,
                                 bool strip_gate_num) {
  std::string s(low);
  bool changed = true;
  while (changed) {
    changed = false;
    for (std::string_view suf : suffixes) {
      if (s.ends_with(suf) && s.size() > min_prefix + suf.size()) {
        s.resize(s.size() - suf.size());
        changed = true;
        break;
      }
    }
    if (!changed && strip_gate_num && (s.ends_with("_1") || s.ends_with("_2")) && s.size() > min_prefix + 2u) {
      s.resize(s.size() - 2u);
      changed = true;
    }
  }
  if (s.size() > min_prefix + 1u && (s.back() == 'a' || s.back() == 'b') &&
      std::isdigit(static_cast<unsigned char>(s[s.size() - 2u]))) {
    s.pop_back();
  }
  return s;
}

std::string normalize_speed_trap_base_id(std::string_view low) {
  static constexpr std::array<std::string_view, 14> kSuffixes = {
      "_pole_a", "_pole_b", "_polea", "_poleb", "_pole_1", "_pole_2", "_pole1",
      "_pole2",  "_left",   "_right", "_a",     "_b",      "_l",      "_r",
  };
  return strip_speed_suffixes(low, 1u, kSuffixes, false);
}

std::string normalize_speed_zone_base_id(std::string_view low) {
  size_t prefix_len = 0;
  if (low.rfind("speedcamerazone_", 0) == 0)
    prefix_len = 16u;
  else if (low.rfind("speed_camera_zone_", 0) == 0)
    prefix_len = 18u;
  else if (low.rfind("average_speed_", 0) == 0)
    prefix_len = 14u;
  else if (low.rfind("averagespeed_", 0) == 0)
    prefix_len = 13u;
  static constexpr std::array<std::string_view, 50> kSuffixes = {
      "_pole_a",  "_pole_b",  "_polea", "_poleb",   "_pole_1",  "_pole_2", "_pole1",  "_pole2",   "_start_a",
      "_start_b", "_end_a",   "_end_b", "_entry_a", "_entry_b", "_exit_a", "_exit_b", "_gate1_a", "_gate1_b",
      "_gate2_a", "_gate2_b", "_left1", "_right1",  "_left2",   "_right2", "_left",   "_right",   "_start1",
      "_start2",  "_end1",    "_end2",  "_start",   "_end",     "_entry",  "_exit",   "_gate_1",  "_gate_2",
      "_gate1",   "_gate2",   "_a1",    "_b1",      "_a2",      "_b2",     "_1a",     "_1b",      "_2a",
      "_2b",      "_a",       "_b",     "_l",       "_r",
  };
  return strip_speed_suffixes(low, prefix_len, kSuffixes, true);
}

int speed_zone_end_hint(std::string_view low) {
  static constexpr std::array<std::string_view, 4> kS1Sub{"_start", "_entry", "_gate1", "_gate_1"};
  static constexpr std::array<std::string_view, 7> kS1End{"_left1", "_right1", "_1", "_1a", "_1b", "_a1", "_b1"};
  static constexpr std::array<std::string_view, 4> kS2Sub{"_end", "_exit", "_gate2", "_gate_2"};
  static constexpr std::array<std::string_view, 7> kS2End{"_left2", "_right2", "_2", "_2a", "_2b", "_a2", "_b2"};
  if (std::ranges::any_of(kS1Sub, [&](auto t) { return low.find(t) != std::string_view::npos; }) ||
      std::ranges::any_of(kS1End, [&](auto t) { return low.ends_with(t); }))
    return 1;
  if (std::ranges::any_of(kS2Sub, [&](auto t) { return low.find(t) != std::string_view::npos; }) ||
      std::ranges::any_of(kS2End, [&](auto t) { return low.ends_with(t); }))
    return 2;
  return 0;
}

void extract_speed_traps(const std::map<std::string, std::vector<Fh2GameObjPlacement>>& trap_groups,
                         freeroam::SpeedActivitiesData& out, size_t& traps_added) {
  std::vector<std::string> keys;
  keys.reserve(trap_groups.size());
  for (const auto& [k, _] : trap_groups) keys.push_back(k);
  std::sort(keys.begin(), keys.end(), natural_less);

  int trap_sb = 201;
  for (const std::string& key : keys) {
    const auto& poles = trap_groups.at(key);
    if (poles.empty()) continue;
    freeroam::SpeedTrapDef trap{key, humanize_id(key, "Speed Trap"), trap_sb++, 30.0, {}};
    if (poles.size() >= 2u) {
      const auto pair = find_farthest_xz_pair(poles);
      if (pair.dist >= 4.0) {
        trap.gate = make_gate_from_poles(poles[pair.i].position, poles[pair.j].position);
      } else {
        const std::array<double, 3> mid{0.5 * (poles[pair.i].position[0] + poles[pair.j].position[0]),
                                        0.5 * (poles[pair.i].position[1] + poles[pair.j].position[1]),
                                        0.5 * (poles[pair.i].position[2] + poles[pair.j].position[2])};
        trap.gate =
            make_gate_from_center_dir(mid, std::sin(poles[pair.i].yaw_rad), std::cos(poles[pair.i].yaw_rad), 8.0);
      }
    } else {
      trap.gate =
          make_gate_from_center_dir(poles[0].position, std::sin(poles[0].yaw_rad), std::cos(poles[0].yaw_rad), 8.0);
    }
    out.traps.push_back(std::move(trap));
    ++traps_added;
  }
}

void extract_speed_zones(const std::map<std::string, std::vector<Fh2GameObjPlacement>>& zone_groups,
                         freeroam::SpeedActivitiesData& out, size_t& zones_added) {
  std::vector<std::string> keys;
  keys.reserve(zone_groups.size());
  for (const auto& [k, _] : zone_groups) keys.push_back(k);
  std::sort(keys.begin(), keys.end(), natural_less);

  int zone_sb = 101;
  for (const std::string& key : keys) {
    const auto& markers = zone_groups.at(key);
    if (markers.size() < 2u) continue;
    auto pair = find_farthest_xz_pair(markers);
    if (pair.dist < 5.0) continue;

    const int ha = speed_zone_end_hint(lower_ascii(markers[pair.i].gameplay_id));
    const int hb = speed_zone_end_hint(lower_ascii(markers[pair.j].gameplay_id));
    if ((ha == 2 && hb == 1) ||
        (ha == 0 && hb == 0 &&
         natural_less(lower_ascii(markers[pair.j].gameplay_id), lower_ascii(markers[pair.i].gameplay_id)))) {
      std::swap(pair.i, pair.j);
    }

    std::vector<Fh2GameObjPlacement> cl1, cl2;
    for (const auto& m : markers) {
      const double da =
          std::hypot(m.position[0] - markers[pair.i].position[0], m.position[2] - markers[pair.i].position[2]);
      const double db =
          std::hypot(m.position[0] - markers[pair.j].position[0], m.position[2] - markers[pair.j].position[2]);
      (da <= db ? cl1 : cl2).push_back(m);
    }
    const double cdx = markers[pair.j].position[0] - markers[pair.i].position[0];
    const double cdz = markers[pair.j].position[2] - markers[pair.i].position[2];
    auto build_end = [&](const std::vector<Fh2GameObjPlacement>& cl, const Fh2GameObjPlacement& anchor) {
      if (cl.size() >= 2u) {
        const auto ep = find_farthest_xz_pair(cl);
        if (ep.dist >= 3.0) return make_gate_from_poles(cl[ep.i].position, cl[ep.j].position);
      }
      return make_gate_from_center_dir(anchor.position, cdx, cdz, 9.0);
    };

    freeroam::SpeedZoneDef zone{};
    zone.id = key;
    zone.display_name = humanize_id(key, "Speed Zone");
    zone.scoreboard_id = zone_sb++;
    zone.min_speed_mph = 30.0;
    zone.gate1 = build_end(cl1, markers[pair.i]);
    zone.gate2 = build_end(cl2, markers[pair.j]);
    zone.midpoint = {0.5 * (zone.gate1.center[0] + zone.gate2.center[0]),
                     0.5 * (zone.gate1.center[1] + zone.gate2.center[1]),
                     0.5 * (zone.gate1.center[2] + zone.gate2.center[2])};
    zone.corridor_distance_m =
        std::hypot(zone.gate2.center[0] - zone.gate1.center[0], zone.gate2.center[2] - zone.gate1.center[2]);
    out.zones.push_back(std::move(zone));
    ++zones_added;
  }
}

Fh2BucketListDef& find_or_add_bucket_slot(std::vector<Fh2BucketListDef>& out, int id) {
  for (auto& b : out) {
    if (b.id == id) return b;
  }
  Fh2BucketListDef def{};
  def.id = id;
  def.slot_id = id;
  def.name = "Bucket List #" + std::to_string(id);
  def.trigger_radius_m = 25.0;
  def.objective = static_cast<Fh2BucketListObjective>((id - 1) % 5);
  out.push_back(std::move(def));
  return out.back();
}

}  // namespace

std::string humanize_id(std::string_view id, std::string_view prefix_label) {
  std::string out;
  bool cap_next = true;
  for (char c : id) {
    if (c == '_' || c == '-') {
      if (!out.empty() && out.back() != ' ') out.push_back(' ');
      cap_next = true;
    } else {
      out.push_back(cap_next ? static_cast<char>(std::toupper(static_cast<unsigned char>(c)))
                             : static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
      cap_next = false;
    }
  }
  return out.empty() ? std::string(prefix_label) : out;
}

std::string normalize_hub_alias(std::string_view raw) {
  const std::string k = sanitize_key(raw);
  if (k == "westnice" || k == "nicemassena" || k == "nice_massna" || k == "westnice_destination_hub") return "nice";
  if (k == "sisteron_destination_hub") return "sisteron";
  if (k == "montichello" || k == "montichello_destination_hub") return "montellino";
  if (k == "atrani" || k == "antrani" || k == "amalfi" || k == "antrani_destination_hub") return "castelletto";
  if (k == "sangiovanni" || k == "sangimignano" || k == "sangimignano_destination_hub") return "san_giovanni";
  if (k == "saintmartin" || k == "eastnice" || k == "eastnice_destination_hub") return "saint_martin";
  if (k == "festival_destination_hub" || k == "horizon_festival") return "festival";
  return k;
}

void parse_destination_xml(std::string_view xml, const std::map<std::string, Fh2GameObjPlacement>& game_objects,
                           std::vector<Fh2DestinationHub>& hubs, std::vector<Fh2DestinationHub>& festival_triggers) {
  audio::XmlNode root;
  if (!audio::parse_xml(xml, root, nullptr)) return;
  int64_t next_id = 1;
  for (const auto& h : hubs) next_id = std::max(next_id, h.id + 1);
  walk_destination_nodes(root, game_objects, hubs, festival_triggers, next_id);
}

bool parse_gameobjs_xml(std::string_view xml, std::vector<Fh2GameObjPlacement>& all_out,
                        std::map<std::string, Fh2GameObjPlacement>& map_out) {
  all_out.clear();
  map_out.clear();
  if (xml.empty()) return false;
  audio::XmlNode root;
  if (audio::parse_xml(xml, root, nullptr)) {
    collect_gameobjs_recursive(root, all_out);
  } else {
    const std::string wrapped = "<Root>" + std::string(xml) + "</Root>";
    if (audio::parse_xml(wrapped, root, nullptr)) collect_gameobjs_recursive(root, all_out);
  }
  for (const auto& p : all_out) map_out.emplace(lower_ascii(p.gameplay_id), p);
  return !all_out.empty();
}

void extract_bonus_boards_from_gameobjs(const std::vector<Fh2GameObjPlacement>& objs,
                                        std::vector<Fh2BonusBoardDef>& out) {
  struct RawBoard {
    std::string key;
    Fh2BonusBoardKind kind = Fh2BonusBoardKind::kXp;
    int tier_order = 0;
    int xp_value = 0;
    std::array<double, 3> pos{};
    double yaw_rad = 0.0;
  };
  std::vector<RawBoard> raw;
  std::unordered_map<std::string, bool> seen;
  for (const auto& obj : objs) {
    const std::string low = lower_ascii(obj.gameplay_id);
    if (seen.count(low) > 0) continue;
    RawBoard b{low, Fh2BonusBoardKind::kXp, 0, 0, obj.position, obj.yaw_rad};
    if (low.rfind("discount_board_credits_a_", 0) == 0) {
      b.tier_order = 0;
      b.xp_value = 5000;
    } else if (low.rfind("discount_board_credits_b_", 0) == 0) {
      b.tier_order = 1;
      b.xp_value = 10000;
    } else if (low.rfind("discount_board_credits_c_", 0) == 0) {
      b.tier_order = 2;
      b.xp_value = 20000;
    } else if (low.rfind("discount_board_fast_travel_", 0) == 0) {
      b.kind = Fh2BonusBoardKind::kFastTravel;
      b.tier_order = 3;
    } else {
      continue;
    }
    seen[low] = true;
    raw.push_back(std::move(b));
  }
  if (raw.empty()) return;
  std::sort(raw.begin(), raw.end(), [](const RawBoard& a, const RawBoard& b) {
    return a.tier_order != b.tier_order ? a.tier_order < b.tier_order : natural_less(a.key, b.key);
  });
  out.clear();
  out.reserve(raw.size());
  for (size_t i = 0; i < raw.size(); ++i)
    out.push_back({int(i), raw[i].key, raw[i].kind, raw[i].xp_value, raw[i].pos, raw[i].yaw_rad});
}

void extract_speed_activities_from_gameobjs(const std::vector<Fh2GameObjPlacement>& objs,
                                            freeroam::SpeedActivitiesData& out, size_t& traps_added,
                                            size_t& zones_added) {
  traps_added = 0;
  zones_added = 0;
  std::map<std::string, std::vector<Fh2GameObjPlacement>> trap_groups, zone_groups;
  for (const auto& obj : objs) {
    const std::string low = lower_ascii(obj.gameplay_id);
    if (low.rfind("speedcamerazone_", 0) == 0 || low.rfind("speed_camera_zone_", 0) == 0) {
      zone_groups[normalize_speed_zone_base_id(low)].push_back(obj);
    } else if (low.rfind("speedcamera_", 0) == 0) {
      trap_groups[normalize_speed_trap_base_id(low)].push_back(obj);
    }
  }
  extract_speed_traps(trap_groups, out, traps_added);
  extract_speed_zones(zone_groups, out, zones_added);
}

void apply_gameobjs_barn_finds(const std::vector<Fh2GameObjPlacement>& objs, std::vector<Fh2BarnFindDef>& barns,
                               size_t& barns_bound) {
  barns_bound = 0;
  std::vector<Fh2GameObjPlacement> closed;
  for (const auto& obj : objs) {
    const std::string low = lower_ascii(obj.gameplay_id);
    if (low.rfind("barn_find_", 0) == 0 && low.find("closed") != std::string::npos) closed.push_back(obj);
  }
  if (closed.empty()) return;

  std::sort(closed.begin(), closed.end(), [](const Fh2GameObjPlacement& a, const Fh2GameObjPlacement& b) {
    const std::string la = lower_ascii(a.gameplay_id), lb = lower_ascii(b.gameplay_id);
    const bool ca = la.find("coll") != std::string::npos, cb = lb.find("coll") != std::string::npos;
    return ca != cb ? !ca : natural_less(la, lb);
  });

  std::vector<Fh2GameObjPlacement> unique_barns;
  for (const auto& cand : closed) {
    const bool dup = std::ranges::any_of(unique_barns, [&](const Fh2GameObjPlacement& u) {
      return std::hypot(cand.position[0] - u.position[0], cand.position[2] - u.position[2]) < 15.0;
    });
    if (!dup) unique_barns.push_back(cand);
  }
  std::sort(unique_barns.begin(), unique_barns.end(), [](const Fh2GameObjPlacement& a, const Fh2GameObjPlacement& b) {
    return natural_less(lower_ascii(a.gameplay_id), lower_ascii(b.gameplay_id));
  });

  for (size_t i = 0; i < unique_barns.size(); ++i) {
    const auto& pl = unique_barns[i];
    const std::string low_id = lower_ascii(pl.gameplay_id);
    Fh2BarnFindDef* target = nullptr;
    for (auto& b : barns) {
      if (lower_ascii(b.key) == low_id ||
          (std::hypot(b.position[0], b.position[2]) > 1.0 &&
           std::hypot(b.position[0] - pl.position[0], b.position[2] - pl.position[2]) < 15.0)) {
        target = &b;
        break;
      }
    }
    if (!target) {
      for (auto& b : barns) {
        if (std::hypot(b.position[0], b.position[2]) < 1.0) {
          target = &b;
          break;
        }
      }
    }
    if (!target && i < barns.size()) target = &barns[i];
    if (target) {
      target->key = low_id;
      target->position = pl.position;
      target->yaw_rad = pl.yaw_rad;
      if (std::hypot(target->rumour_center[0], target->rumour_center[2]) < 1.0 ||
          std::hypot(target->rumour_center[0] - pl.position[0], target->rumour_center[2] - pl.position[2]) > 400.0) {
        target->rumour_center = pl.position;
      }
      ++barns_bound;
    }
  }
}

void apply_bucket_slot_and_gameobj_markers(const std::map<int, race::BucketListSlotTransform>& slots,
                                           const std::vector<Fh2GameObjPlacement>& objs,
                                           std::vector<Fh2BucketListDef>& out, size_t& transforms_parsed) {
  std::unordered_map<int, bool> has_start, has_end;
  for (const auto& [slot_id, tr] : slots) {
    Fh2BucketListDef& def = find_or_add_bucket_slot(out, slot_id);
    if (tr.has_start) {
      def.start_pos = tr.start_pos;
      def.start_yaw_rad = tr.start_yaw_rad;
      has_start[slot_id] = true;
      ++transforms_parsed;
    }
    if (tr.has_end) {
      def.end_pos = tr.end_pos;
      has_end[slot_id] = true;
      ++transforms_parsed;
    } else if (tr.has_start) {
      def.end_pos = {tr.start_pos[0] + std::sin(tr.start_yaw_rad) * 850.0, tr.start_pos[1],
                     tr.start_pos[2] + std::cos(tr.start_yaw_rad) * 850.0};
    }
  }
  for (const auto& obj : objs) {
    const std::string low = lower_ascii(obj.gameplay_id);
    const int slot = race::parse_bucket_slot_id(low);
    if (slot <= 0) continue;
    const bool is_end = (low.find("end") != std::string::npos || low.find("dest") != std::string::npos ||
                         low.find("finish") != std::string::npos);
    Fh2BucketListDef& def = find_or_add_bucket_slot(out, slot);
    if (is_end && !has_end[slot]) {
      def.end_pos = obj.position;
      has_end[slot] = true;
      ++transforms_parsed;
    } else if (!is_end && !has_start[slot]) {
      def.start_pos = obj.position;
      def.start_yaw_rad = obj.yaw_rad;
      has_start[slot] = true;
      if (!has_end[slot]) {
        def.end_pos = {obj.position[0] + std::sin(obj.yaw_rad) * 850.0, obj.position[1],
                       obj.position[2] + std::cos(obj.yaw_rad) * 850.0};
      }
      ++transforms_parsed;
    }
  }
}

}  // namespace shift::games::fh2::detail
