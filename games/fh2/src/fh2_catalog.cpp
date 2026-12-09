#include "games/fh2/fh2_catalog.h"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

#include "audio/xml.h"
#include "shift/core/string_utils.h"

namespace shift::games::fh2 {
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

bool ends_with(std::string_view s, std::string_view suffix) {
  return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}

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
  if (out.empty()) return std::string(prefix_label);
  return out;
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

std::string quote_id(std::string_view id) {
  std::string out = "\"";
  for (char c : id) out += (c == '"') ? "\"\"" : std::string(1, c);
  return out + '"';
}

std::string col_text(sqlite3_stmt* st, int idx) {
  if (idx < 0 || sqlite3_column_type(st, idx) == SQLITE_NULL) return {};
  const unsigned char* t = sqlite3_column_text(st, idx);
  return t ? reinterpret_cast<const char*>(t) : std::string{};
}

int64_t col_i64(sqlite3_stmt* st, int idx, int64_t fallback = 0) {
  if (idx < 0 || sqlite3_column_type(st, idx) == SQLITE_NULL) return fallback;
  return sqlite3_column_int64(st, idx);
}

double col_f64(sqlite3_stmt* st, int idx, double fallback = 0.0) {
  if (idx < 0 || sqlite3_column_type(st, idx) == SQLITE_NULL) return fallback;
  return sqlite3_column_double(st, idx);
}

struct SqliteGuard {
  sqlite3* db = nullptr;
  ~SqliteGuard() {
    if (db) sqlite3_close(db);
  }
};

struct StmtGuard {
  sqlite3_stmt* st = nullptr;
  ~StmtGuard() {
    if (st) sqlite3_finalize(st);
  }
};

struct ColSelector {
  std::unordered_map<std::string, std::string> avail;  // lower -> exact
  std::vector<std::string> selected;
  std::unordered_map<std::string, int> index_by_lower;

  explicit ColSelector(const std::vector<std::string>& cols) {
    for (const auto& c : cols) avail[lower_ascii(c)] = c;
  }

  int pick(std::initializer_list<std::string_view> candidates) {
    for (std::string_view cand : candidates) {
      const std::string low = lower_ascii(cand);
      auto it = avail.find(low);
      if (it == avail.end()) continue;
      auto ex = index_by_lower.find(low);
      if (ex != index_by_lower.end()) return ex->second;
      const int idx = static_cast<int>(selected.size());
      selected.push_back(it->second);
      index_by_lower[low] = idx;
      return idx;
    }
    return -1;
  }

  std::string build_select(std::string_view table) const {
    if (selected.empty()) return {};
    std::string sql = "SELECT ";
    for (size_t i = 0; i < selected.size(); ++i) {
      if (i > 0) sql += ", ";
      sql += quote_id(selected[i]);
    }
    sql += " FROM " + quote_id(table);
    return sql;
  }
};

std::vector<std::string> list_table_columns(sqlite3* db, std::string_view table) {
  std::vector<std::string> out;
  StmtGuard sg;
  const std::string sql = "PRAGMA table_info(" + quote_id(table) + ")";
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) return out;
  while (sqlite3_step(sg.st) == SQLITE_ROW) {
    const unsigned char* t = sqlite3_column_text(sg.st, 1);
    if (t) out.emplace_back(reinterpret_cast<const char*>(t));
  }
  return out;
}

bool deserialize_db(sqlite3* db, std::span<const uint8_t> bytes, std::string* error) {
  if (bytes.empty()) {
    if (error) *error = "empty SQLite bytes";
    return false;
  }
  auto* copy = static_cast<unsigned char*>(sqlite3_malloc64(bytes.size()));
  if (!copy) {
    if (error) *error = "sqlite3_malloc64 failed";
    return false;
  }
  std::memcpy(copy, bytes.data(), bytes.size());
  const int rc = sqlite3_deserialize(db, "main", copy, static_cast<sqlite3_int64>(bytes.size()),
                                     static_cast<sqlite3_int64>(bytes.size()),
                                     SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_RESIZEABLE);
  if (rc != SQLITE_OK) {
    if (error) *error = std::string("sqlite3_deserialize: ") + sqlite3_errmsg(db);
    return false;
  }
  return true;
}

// Lightweight clean-room XML tag & attribute scanner for FH2 gamemodes XML files.
struct XmlTag {
  std::string name;                                    // lowercased
  std::unordered_map<std::string, std::string> attrs;  // lowercased key -> value

  std::string attr(std::initializer_list<std::string_view> names, std::string_view fallback = {}) const {
    for (std::string_view n : names) {
      auto it = attrs.find(lower_ascii(n));
      if (it != attrs.end()) return it->second;
    }
    return std::string(fallback);
  }

  double attr_f64(std::initializer_list<std::string_view> names, double fallback = 0.0) const {
    const std::string v = attr(names);
    if (v.empty()) return fallback;
    char* end = nullptr;
    const double d = std::strtod(v.c_str(), &end);
    return (end != v.c_str() && std::isfinite(d)) ? d : fallback;
  }

  int64_t attr_i64(std::initializer_list<std::string_view> names, int64_t fallback = 0) const {
    const std::string v = attr(names);
    if (v.empty()) return fallback;
    char* end = nullptr;
    const long long val = std::strtoll(v.c_str(), &end, 10);
    return (end != v.c_str()) ? static_cast<int64_t>(val) : fallback;
  }
};

std::vector<XmlTag> scan_xml_tags(std::string_view xml) {
  std::vector<XmlTag> tags;
  size_t i = 0;
  const size_t n = xml.size();
  while (i < n) {
    const size_t lt = xml.find('<', i);
    if (lt == std::string_view::npos) break;
    if (lt + 1 >= n) break;
    if (xml[lt + 1] == '!') {
      if (lt + 3 < n && xml[lt + 2] == '-' && xml[lt + 3] == '-') {
        const size_t end_c = xml.find("-->", lt + 4);
        i = (end_c == std::string_view::npos) ? n : end_c + 3;
        continue;
      }
      const size_t gt = xml.find('>', lt + 2);
      i = (gt == std::string_view::npos) ? n : gt + 1;
      continue;
    }
    if (xml[lt + 1] == '?' || xml[lt + 1] == '/') {
      const size_t gt = xml.find('>', lt + 2);
      i = (gt == std::string_view::npos) ? n : gt + 1;
      continue;
    }

    size_t p = lt + 1;
    while (p < n && std::isspace(static_cast<unsigned char>(xml[p]))) ++p;
    const size_t name_start = p;
    while (p < n && !std::isspace(static_cast<unsigned char>(xml[p])) && xml[p] != '>' && xml[p] != '/') ++p;
    if (p == name_start) {
      i = p + 1;
      continue;
    }

    XmlTag tag;
    tag.name = lower_ascii(xml.substr(name_start, p - name_start));

    while (p < n) {
      while (p < n && std::isspace(static_cast<unsigned char>(xml[p]))) ++p;
      if (p >= n || xml[p] == '>') {
        if (p < n) ++p;
        break;
      }
      if (xml[p] == '/') {
        const size_t gt = xml.find('>', p);
        p = (gt == std::string_view::npos) ? n : gt + 1;
        break;
      }
      const size_t k_start = p;
      while (p < n && xml[p] != '=' && !std::isspace(static_cast<unsigned char>(xml[p])) && xml[p] != '>' &&
             xml[p] != '/') {
        ++p;
      }
      const std::string key = lower_ascii(xml.substr(k_start, p - k_start));
      while (p < n && std::isspace(static_cast<unsigned char>(xml[p]))) ++p;
      if (p < n && xml[p] == '=') {
        ++p;
        while (p < n && std::isspace(static_cast<unsigned char>(xml[p]))) ++p;
        if (p < n && (xml[p] == '"' || xml[p] == '\'')) {
          const char q = xml[p++];
          const size_t v_start = p;
          while (p < n && xml[p] != q) ++p;
          tag.attrs[key] = std::string(xml.substr(v_start, p - v_start));
          if (p < n && xml[p] == q) ++p;
        } else {
          const size_t v_start = p;
          while (p < n && !std::isspace(static_cast<unsigned char>(xml[p])) && xml[p] != '>' && xml[p] != '/') ++p;
          tag.attrs[key] = std::string(xml.substr(v_start, p - v_start));
        }
      }
    }
    tags.push_back(std::move(tag));
    i = p;
  }
  return tags;
}

bool parse_vec3_attr(std::string_view text, std::array<double, 3>& out) {
  if (text.empty()) return false;
  std::string norm(text);
  for (char& c : norm) {
    if (c == ',' || c == ';' || c == '(' || c == ')') c = ' ';
  }
  char* p = norm.data();
  char* end = nullptr;
  double v[3] = {0.0, 0.0, 0.0};
  int count = 0;
  for (int k = 0; k < 3; ++k) {
    while (*p && std::isspace(static_cast<unsigned char>(*p))) ++p;
    if (!*p) break;
    v[k] = std::strtod(p, &end);
    if (end == p) break;
    p = end;
    ++count;
  }
  if (count == 2) {
    out = {v[0], 0.0, v[1]};
    return true;
  }
  if (count == 3) {
    out = {v[0], v[1], v[2]};
    return true;
  }
  return false;
}

Fh2BucketListObjective parse_bucket_objective(std::string_view text, int index_fallback) {
  const std::string low = lower_ascii(text);
  if (low.find("speed") != std::string::npos || low.find("trap") != std::string::npos) {
    return Fh2BucketListObjective::kSpeed;
  }
  if (low.find("skill") != std::string::npos || low.find("score") != std::string::npos) {
    return Fh2BucketListObjective::kSkillScore;
  }
  if (low.find("drift") != std::string::npos) {
    return Fh2BucketListObjective::kDrift;
  }
  if (low.find("near") != std::string::npos || low.find("miss") != std::string::npos) {
    return Fh2BucketListObjective::kNearMiss;
  }
  if (low.find("time") != std::string::npos || low.find("dest") != std::string::npos ||
      low.find("a2b") != std::string::npos) {
    return Fh2BucketListObjective::kTimeToDestination;
  }
  return static_cast<Fh2BucketListObjective>(index_fallback % 5);
}

std::string read_xml_from_zip_or_vfs(const shift::vfs::VirtualFileSystem& vfs,
                                     const shift::vfs::StreamingZipArchive* zip, std::string_view basename,
                                     std::string_view loose_prefix, std::string* matched_name = nullptr) {
  std::vector<uint8_t> bytes;
  if (zip && zip->is_open()) {
    std::string member;
    if (zip->find_by_basename(basename, member) && zip->read_member(member, bytes)) {
      if (matched_name) *matched_name = member;
      return std::string(bytes.begin(), bytes.end());
    }
  }
  const std::string loose_a = std::string(loose_prefix) + "/" + std::string(basename);
  if (vfs.read_file(loose_a, bytes)) {
    if (matched_name) *matched_name = loose_a;
    return std::string(bytes.begin(), bytes.end());
  }
  const std::string loose_b = std::string(loose_prefix) + "/anthem/" + std::string(basename);
  if (vfs.read_file(loose_b, bytes)) {
    if (matched_name) *matched_name = loose_b;
    return std::string(bytes.begin(), bytes.end());
  }
  return {};
}

std::string normalize_hub_alias(std::string_view raw) {
  const std::string k = sanitize_key(raw);
  if (k == "westnice" || k == "nicemassena" || k == "westnice_destination_hub") return "nice";
  if (k == "sisteron_destination_hub") return "sisteron";
  if (k == "montichello" || k == "montichello_destination_hub") return "montellino";
  if (k == "antrani" || k == "amalfi" || k == "antrani_destination_hub") return "castelletto";
  if (k == "sangiovanni" || k == "sangimignano" || k == "sangimignano_destination_hub") return "san_giovanni";
  if (k == "saintmartin" || k == "eastnice" || k == "eastnice_destination_hub") return "saint_martin";
  if (k == "festival_destination_hub" || k == "horizon_festival") return "festival";
  return k;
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

void parse_destination_xml(std::string_view xml, const std::map<std::string, Fh2GameObjPlacement>& game_objects,
                           std::vector<Fh2DestinationHub>& hubs, std::vector<Fh2DestinationHub>& festival_triggers) {
  const auto tags = scan_xml_tags(xml);
  int64_t next_id = 1;
  for (const auto& h : hubs) next_id = std::max(next_id, h.id + 1);
  for (const auto& t : tags) {
    const bool is_hub_tz = (t.name == "hubtriggerzone");
    const bool is_area_tz = (t.name == "areatriggerzone");
    const bool is_fest_garage = (t.name == "triggerzone" && lower_ascii(t.attr({"object"})) == "festival_garage");
    if (is_hub_tz || is_area_tz || is_fest_garage) {
      const std::string obj_lo = lower_ascii(t.attr({"object", "name"}));
      if (obj_lo.empty()) continue;
      const std::string key = normalize_hub_alias(obj_lo);
      const bool is_fest = (key == "festival" || key == "festival_garage");
      std::array<double, 3> pos{0.0, 0.0, 0.0};
      bool has_pos = false;
      if (const auto it = game_objects.find(obj_lo); it != game_objects.end()) {
        pos = it->second.position;
        has_pos = true;
      }
      const double rad = t.attr_f64({"radius"}, is_area_tz ? 350.0 : 25.0);
      const double mph = t.attr_f64({"maxmph"}, is_fest_garage ? 60.0 : 50.0);
      const std::string label = is_fest ? std::string("Horizon Festival") : humanize_id(key, key);
      int64_t fest_id = 0;
      upsert_hub_trigger(is_fest ? festival_triggers : hubs, key, label, has_pos, pos, is_area_tz ? rad : 0.0,
                         is_area_tz ? 0.0 : rad, is_area_tz ? 0.0 : mph, is_fest, is_fest ? fest_id : next_id);
      continue;
    }
    if (t.name != "destination" && t.name != "hub" && t.name != "destinationhub" && t.name != "area" &&
        t.name != "destinationarea" && t.name != "location") {
      continue;
    }
    const std::string name = t.attr({"name", "displayname", "id", "hubname", "areaname"});
    const std::string key = normalize_hub_alias(name);
    if (name.empty() || key.empty()) continue;
    std::array<double, 3> pos{0.0, 0.0, 0.0};
    bool has_pos = parse_vec3_attr(t.attr({"pos", "position", "center", "centre", "location"}), pos);
    if (!has_pos && (t.attrs.count("x") || t.attrs.count("z"))) {
      pos = {t.attr_f64({"x"}, 0.0), t.attr_f64({"y"}, 0.0), t.attr_f64({"z"}, 0.0)};
      has_pos = true;
    }
    const double radius = t.attr_f64({"radius", "triggerradius"}, 140.0);
    int64_t id = t.attr_i64({"id", "hubid"}, next_id);
    upsert_hub_trigger(hubs, key, name, has_pos, pos, std::max(25.0, radius), 0.0, 0.0, false, id);
    next_id = std::max(next_id, id + 1);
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
          const double zx = zax->number("x", 0.0);
          const double zz = zax->number("z", 1.0);
          if (std::hypot(zx, zz) > 1e-6) {
            p.yaw_rad = std::atan2(zx, zz);
          }
        } else if (const auto* xax = ori->child("XAxis")) {
          const double xx = xax->number("x", 1.0);
          const double xz = xax->number("z", 0.0);
          if (std::hypot(xx, xz) > 1e-6) {
            p.yaw_rad = std::atan2(-xz, xx);
          }
        }
      }
      out.push_back(std::move(p));
    }
    return;
  }
  for (const auto& ch : node.children) {
    collect_gameobjs_recursive(ch, out);
  }
}

bool parse_gameobjs_xml(std::string_view xml, std::vector<Fh2GameObjPlacement>& all_out,
                        std::map<std::string, Fh2GameObjPlacement>& map_out) {
  all_out.clear();
  map_out.clear();
  if (xml.empty()) return false;

  audio::XmlNode root;
  if (audio::parse_xml(xml, root, nullptr)) {
    collect_gameobjs_recursive(root, all_out);
  }

  // Fallback tag scan for rootless GameObjs snippets.
  if (all_out.empty()) {
    const auto tags = scan_xml_tags(xml);
    bool have_cur = false;
    Fh2GameObjPlacement cur{};
    auto flush = [&]() {
      if (have_cur && !cur.gameplay_id.empty()) {
        all_out.push_back(std::move(cur));
      }
      have_cur = false;
      cur = Fh2GameObjPlacement{};
    };
    for (const auto& t : tags) {
      const std::string gid = t.attr({"gameplayid"});
      if (!gid.empty()) {
        flush();
        have_cur = true;
        cur.gameplay_id = gid;
      } else if (have_cur && t.name == "pos") {
        cur.position = {t.attr_f64({"x"}, 0.0), t.attr_f64({"y"}, 0.0), t.attr_f64({"z"}, 0.0)};
      } else if (have_cur && t.name == "zaxis") {
        const double zx = t.attr_f64({"x"}, 0.0);
        const double zz = t.attr_f64({"z"}, 1.0);
        if (std::hypot(zx, zz) > 1e-6) cur.yaw_rad = std::atan2(zx, zz);
      }
    }
    flush();
  }

  for (const auto& p : all_out) {
    map_out.emplace(lower_ascii(p.gameplay_id), p);
  }
  return !all_out.empty();
}

void extract_bonus_boards_from_gameobjs(const std::vector<Fh2GameObjPlacement>& objs,
                                        std::vector<Fh2BonusBoardDef>& out) {
  struct RawBoard {
    std::string key;
    Fh2BonusBoardKind kind = Fh2BonusBoardKind::kXp;
    int tier_order = 0;  // 0=A (5k), 1=B (10k), 2=C (20k), 3=FastTravel
    int xp_value = 0;
    std::array<double, 3> pos{};
    double yaw_rad = 0.0;
  };
  std::vector<RawBoard> raw;
  std::unordered_map<std::string, bool> seen;
  for (const auto& obj : objs) {
    const std::string low = lower_ascii(obj.gameplay_id);
    if (seen.count(low) > 0) continue;

    RawBoard b{};
    b.key = low;
    b.pos = obj.position;
    b.yaw_rad = obj.yaw_rad;

    if (low.rfind("discount_board_credits_a_", 0) == 0) {
      b.kind = Fh2BonusBoardKind::kXp;
      b.tier_order = 0;
      b.xp_value = 5000;
    } else if (low.rfind("discount_board_credits_b_", 0) == 0) {
      b.kind = Fh2BonusBoardKind::kXp;
      b.tier_order = 1;
      b.xp_value = 10000;
    } else if (low.rfind("discount_board_credits_c_", 0) == 0) {
      b.kind = Fh2BonusBoardKind::kXp;
      b.tier_order = 2;
      b.xp_value = 20000;
    } else if (low.rfind("discount_board_fast_travel_", 0) == 0) {
      b.kind = Fh2BonusBoardKind::kFastTravel;
      b.tier_order = 3;
      b.xp_value = 0;
    } else {
      continue;
    }
    seen[low] = true;
    raw.push_back(std::move(b));
  }
  if (raw.empty()) return;

  std::sort(raw.begin(), raw.end(), [](const RawBoard& a, const RawBoard& b) {
    if (a.tier_order != b.tier_order) return a.tier_order < b.tier_order;
    return natural_less(a.key, b.key);
  });

  out.clear();
  out.reserve(raw.size());
  for (size_t i = 0; i < raw.size(); ++i)
    out.push_back({int(i), raw[i].key, raw[i].kind, raw[i].xp_value, raw[i].pos, raw[i].yaw_rad});
}

freeroam::SpeedGate make_gate_from_poles(const std::array<double, 3>& left, const std::array<double, 3>& right) {
  freeroam::SpeedGate g{};
  g.left = left;
  g.right = right;
  g.center = {0.5 * (left[0] + right[0]), 0.5 * (left[1] + right[1]), 0.5 * (left[2] + right[2])};
  g.width = std::hypot(right[0] - left[0], right[2] - left[2]);
  return g;
}

freeroam::SpeedGate make_gate_from_center_dir(const std::array<double, 3>& center, double fwd_x, double fwd_z,
                                              double half_width = 9.0) {
  const double len = std::hypot(fwd_x, fwd_z);
  const double fx = (len > 1e-6) ? (fwd_x / len) : 0.0;
  const double fz = (len > 1e-6) ? (fwd_z / len) : 1.0;
  // Perpendicular right vector in XZ plane: (fz, -fx)
  const double rx = fz;
  const double rz = -fx;
  return make_gate_from_poles({center[0] - rx * half_width, center[1], center[2] - rz * half_width},
                              {center[0] + rx * half_width, center[1], center[2] + rz * half_width});
}

std::string normalize_speed_trap_base_id(std::string_view low) {
  std::string s(low);
  static constexpr std::array<std::string_view, 14> kSuffixes = {
      "_pole_a", "_pole_b", "_polea", "_poleb", "_pole_1", "_pole_2", "_pole1",
      "_pole2",  "_left",   "_right", "_a",     "_b",      "_l",      "_r",
  };
  bool changed = true;
  while (changed) {
    changed = false;
    for (std::string_view suf : kSuffixes) {
      if (ends_with(s, suf) && s.size() > suf.size() + 1u) {
        s.resize(s.size() - suf.size());
        changed = true;
        break;
      }
    }
  }
  if (s.size() >= 3u) {
    const char last = s.back();
    const char prev = s[s.size() - 2u];
    if ((last == 'a' || last == 'b') && std::isdigit(static_cast<unsigned char>(prev))) {
      s.pop_back();
    }
  }
  return s;
}

std::string normalize_speed_zone_base_id(std::string_view low) {
  std::string s(low);
  size_t prefix_len = 0;
  if (s.rfind("speedcamerazone_", 0) == 0) {
    prefix_len = 16u;
  } else if (s.rfind("speed_camera_zone_", 0) == 0) {
    prefix_len = 18u;
  } else if (s.rfind("average_speed_", 0) == 0) {
    prefix_len = 14u;
  } else if (s.rfind("averagespeed_", 0) == 0) {
    prefix_len = 13u;
  }

  static constexpr std::array<std::string_view, 34> kSuffixes = {
      "_pole_a",  "_pole_b",  "_polea", "_poleb",   "_pole_1",  "_pole_2", "_pole1",  "_pole2",   "_start_a",
      "_start_b", "_end_a",   "_end_b", "_entry_a", "_entry_b", "_exit_a", "_exit_b", "_gate1_a", "_gate1_b",
      "_gate2_a", "_gate2_b", "_left1", "_right1",  "_left2",   "_right2", "_left",   "_right",   "_start1",
      "_start2",  "_end1",    "_end2",  "_start",   "_end",     "_entry",  "_exit",
  };
  static constexpr std::array<std::string_view, 16> kShortSuffixes = {
      "_gate_1", "_gate_2", "_gate1", "_gate2", "_a1", "_b1", "_a2", "_b2",
      "_1a",     "_1b",     "_2a",    "_2b",    "_a",  "_b",  "_l",  "_r",
  };

  bool changed = true;
  while (changed) {
    changed = false;
    for (std::string_view suf : kSuffixes) {
      if (ends_with(s, suf) && s.size() > prefix_len + suf.size()) {
        s.resize(s.size() - suf.size());
        changed = true;
        break;
      }
    }
    if (changed) continue;
    for (std::string_view suf : kShortSuffixes) {
      if (ends_with(s, suf) && s.size() > prefix_len + suf.size()) {
        s.resize(s.size() - suf.size());
        changed = true;
        break;
      }
    }
    if (changed) continue;
    // Strip secondary gate index `_1` / `_2` only when another underscore already exists after prefix.
    if ((ends_with(s, "_1") || ends_with(s, "_2")) && s.size() > prefix_len + 2u) {
      const std::string_view tail = std::string_view(s).substr(prefix_len, s.size() - prefix_len - 2u);
      if (tail.find('_') != std::string_view::npos || !tail.empty()) {
        // Keep `speedcamerazone_1` intact (tail would be empty); strip `speedcamerazone_01_1` -> `speedcamerazone_01`.
        s.resize(s.size() - 2u);
        changed = true;
      }
    }
  }
  if (s.size() > prefix_len + 1u) {
    const char last = s.back();
    const char prev = s[s.size() - 2u];
    if ((last == 'a' || last == 'b') && std::isdigit(static_cast<unsigned char>(prev))) {
      s.pop_back();
    }
  }
  return s;
}

int speed_zone_end_hint(std::string_view low) {
  if (low.find("_start") != std::string_view::npos || low.find("_entry") != std::string_view::npos ||
      low.find("_gate1") != std::string_view::npos || low.find("_gate_1") != std::string_view::npos ||
      ends_with(low, "_left1") || ends_with(low, "_right1") || ends_with(low, "_1") || ends_with(low, "_1a") ||
      ends_with(low, "_1b") || ends_with(low, "_a1") || ends_with(low, "_b1")) {
    return 1;
  }
  if (low.find("_end") != std::string_view::npos || low.find("_exit") != std::string_view::npos ||
      low.find("_gate2") != std::string_view::npos || low.find("_gate_2") != std::string_view::npos ||
      ends_with(low, "_left2") || ends_with(low, "_right2") || ends_with(low, "_2") || ends_with(low, "_2a") ||
      ends_with(low, "_2b") || ends_with(low, "_a2") || ends_with(low, "_b2")) {
    return 2;
  }
  return 0;
}

void extract_speed_activities_from_gameobjs(const std::vector<Fh2GameObjPlacement>& objs,
                                            freeroam::SpeedActivitiesData& out, size_t& traps_added,
                                            size_t& zones_added) {
  traps_added = 0;
  zones_added = 0;
  std::map<std::string, std::vector<Fh2GameObjPlacement>> trap_groups;
  std::map<std::string, std::vector<Fh2GameObjPlacement>> zone_groups;

  for (const auto& obj : objs) {
    const std::string low = lower_ascii(obj.gameplay_id);
    if (low.rfind("speedcamerazone_", 0) == 0 || low.rfind("speed_camera_zone_", 0) == 0) {
      const std::string base = normalize_speed_zone_base_id(low);
      zone_groups[base].push_back(obj);
    } else if (low.rfind("speedcamera_", 0) == 0) {
      const std::string base = normalize_speed_trap_base_id(low);
      trap_groups[base].push_back(obj);
    }
  }

  std::vector<std::string> trap_keys;
  trap_keys.reserve(trap_groups.size());
  for (const auto& [k, _] : trap_groups) trap_keys.push_back(k);
  std::sort(trap_keys.begin(), trap_keys.end(), natural_less);

  int trap_sb = 201;
  for (const std::string& key : trap_keys) {
    const auto& poles = trap_groups[key];
    if (poles.empty()) continue;

    freeroam::SpeedTrapDef trap{};
    trap.id = key;
    trap.display_name = humanize_id(key, "Speed Trap");
    trap.scoreboard_id = trap_sb++;
    trap.min_speed_mph = 30.0;

    if (poles.size() >= 2u) {
      size_t best_i = 0, best_j = 1;
      double best_d = -1.0;
      for (size_t i = 0; i < poles.size(); ++i) {
        for (size_t j = i + 1u; j < poles.size(); ++j) {
          const double d =
              std::hypot(poles[j].position[0] - poles[i].position[0], poles[j].position[2] - poles[i].position[2]);
          if (d > best_d) {
            best_d = d;
            best_i = i;
            best_j = j;
          }
        }
      }
      if (best_d >= 4.0) {
        trap.gate = make_gate_from_poles(poles[best_i].position, poles[best_j].position);
      } else {
        const std::array<double, 3> mid = {
            0.5 * (poles[best_i].position[0] + poles[best_j].position[0]),
            0.5 * (poles[best_i].position[1] + poles[best_j].position[1]),
            0.5 * (poles[best_i].position[2] + poles[best_j].position[2]),
        };
        trap.gate =
            make_gate_from_center_dir(mid, std::sin(poles[best_i].yaw_rad), std::cos(poles[best_i].yaw_rad), 8.0);
      }
    } else {
      trap.gate =
          make_gate_from_center_dir(poles[0].position, std::sin(poles[0].yaw_rad), std::cos(poles[0].yaw_rad), 8.0);
    }

    out.traps.push_back(std::move(trap));
    ++traps_added;
  }

  std::vector<std::string> zone_keys;
  zone_keys.reserve(zone_groups.size());
  for (const auto& [k, _] : zone_groups) zone_keys.push_back(k);
  std::sort(zone_keys.begin(), zone_keys.end(), natural_less);

  int zone_sb = 101;
  for (const std::string& key : zone_keys) {
    const auto& markers = zone_groups[key];
    if (markers.size() < 2u) continue;

    // Pick the two farthest markers to identify the entry and exit ends of the speed zone.
    size_t far_a = 0, far_b = 1;
    double max_d = -1.0;
    for (size_t i = 0; i < markers.size(); ++i) {
      for (size_t j = i + 1u; j < markers.size(); ++j) {
        const double d = std::hypot(markers[j].position[0] - markers[i].position[0],
                                    markers[j].position[2] - markers[i].position[2]);
        if (d > max_d) {
          max_d = d;
          far_a = i;
          far_b = j;
        }
      }
    }
    if (max_d < 5.0) continue;

    const int hint_a = speed_zone_end_hint(lower_ascii(markers[far_a].gameplay_id));
    const int hint_b = speed_zone_end_hint(lower_ascii(markers[far_b].gameplay_id));
    if (hint_a == 2 && hint_b == 1) {
      std::swap(far_a, far_b);
    } else if (hint_a == 0 && hint_b == 0 &&
               natural_less(lower_ascii(markers[far_b].gameplay_id), lower_ascii(markers[far_a].gameplay_id))) {
      std::swap(far_a, far_b);
    }

    std::vector<Fh2GameObjPlacement> cluster1, cluster2;
    for (const auto& m : markers) {
      const double da =
          std::hypot(m.position[0] - markers[far_a].position[0], m.position[2] - markers[far_a].position[2]);
      const double db =
          std::hypot(m.position[0] - markers[far_b].position[0], m.position[2] - markers[far_b].position[2]);
      if (da <= db) {
        cluster1.push_back(m);
      } else {
        cluster2.push_back(m);
      }
    }

    const double corr_dx = markers[far_b].position[0] - markers[far_a].position[0];
    const double corr_dz = markers[far_b].position[2] - markers[far_a].position[2];

    auto build_end_gate = [&](const std::vector<Fh2GameObjPlacement>& cl, const Fh2GameObjPlacement& anchor) {
      if (cl.size() >= 2u) {
        size_t bi = 0, bj = 1;
        double bd = -1.0;
        for (size_t i = 0; i < cl.size(); ++i) {
          for (size_t j = i + 1u; j < cl.size(); ++j) {
            const double d = std::hypot(cl[j].position[0] - cl[i].position[0], cl[j].position[2] - cl[i].position[2]);
            if (d > bd) {
              bd = d;
              bi = i;
              bj = j;
            }
          }
        }
        if (bd >= 3.0) {
          return make_gate_from_poles(cl[bi].position, cl[bj].position);
        }
      }
      return make_gate_from_center_dir(anchor.position, corr_dx, corr_dz, 9.0);
    };

    freeroam::SpeedZoneDef zone{};
    zone.id = key;
    zone.display_name = humanize_id(key, "Speed Zone");
    zone.scoreboard_id = zone_sb++;
    zone.min_speed_mph = 30.0;
    zone.gate1 = build_end_gate(cluster1, markers[far_a]);
    zone.gate2 = build_end_gate(cluster2, markers[far_b]);
    zone.midpoint = {
        0.5 * (zone.gate1.center[0] + zone.gate2.center[0]),
        0.5 * (zone.gate1.center[1] + zone.gate2.center[1]),
        0.5 * (zone.gate1.center[2] + zone.gate2.center[2]),
    };
    zone.corridor_distance_m =
        std::hypot(zone.gate2.center[0] - zone.gate1.center[0], zone.gate2.center[2] - zone.gate1.center[2]);
    out.zones.push_back(std::move(zone));
    ++zones_added;
  }
}

int parse_bucket_slot_number(std::string_view low) {
  auto extract_after = [&](std::string_view prefix) -> int {
    const size_t pos = low.find(prefix);
    if (pos == std::string_view::npos) return 0;
    size_t p = pos + prefix.size();
    while (p < low.size() && (low[p] == '_' || low[p] == '-')) ++p;
    if (p >= low.size() || !std::isdigit(static_cast<unsigned char>(low[p]))) return 0;
    int val = 0;
    while (p < low.size() && std::isdigit(static_cast<unsigned char>(low[p]))) {
      val = val * 10 + (low[p++] - '0');
    }
    return (val >= 1 && val <= 30) ? val : 0;
  };

  if (int s = extract_after("bucket_list_slot_"); s > 0) return s;
  if (int s = extract_after("bucketlist_slot_"); s > 0) return s;
  if (int s = extract_after("bucket_list_"); s > 0) return s;
  if (int s = extract_after("bucketlist_"); s > 0) return s;
  if (low.size() >= 3u && low[0] == 'b' && low[1] == 'l' &&
      (std::isdigit(static_cast<unsigned char>(low[2])) || low[2] == '_')) {
    size_t p = 2u;
    while (p < low.size() && low[p] == '_') ++p;
    if (p < low.size() && std::isdigit(static_cast<unsigned char>(low[p]))) {
      int val = 0;
      while (p < low.size() && std::isdigit(static_cast<unsigned char>(low[p]))) {
        val = val * 10 + (low[p++] - '0');
      }
      if (val >= 1 && val <= 30) return val;
    }
  }
  return 0;
}

constexpr std::array<const char*, 6> kFallbackBucketHeroCars = {
    "LAM_Huracan_15", "FER_LaFerrari_13", "MCL_P1_13", "AUD_R8V10Plus_13", "POR_918Spyder_14", "NIS_GTR_12",
};

constexpr std::array<const char*, 10> kFallbackBarnCars = {
    "FER_250GTO_62", "MAS_Tipo61_61", "REN_AlpineA110_73",  "VOL_Type2_63",      "JAG_XK120_54",
    "FER_250GT_57",  "LAM_Miura_67",  "FOR_CapriRS3100_73", "ALF_33Stradale_68", "BUG_EB110_92",
};

Fh2BucketListDef& ensure_bucket_entry(std::vector<Fh2BucketListDef>& out, int id) {
  for (auto& b : out) {
    if (b.id == id) return b;
  }
  Fh2BucketListDef def{};
  def.id = id;
  def.name = "Bucket List #" + std::to_string(id);
  def.hero_car_media = kFallbackBucketHeroCars[static_cast<size_t>((id - 1) % kFallbackBucketHeroCars.size())];
  def.trigger_radius_m = 25.0;
  def.objective = static_cast<Fh2BucketListObjective>((id - 1) % 5);
  switch (def.objective) {
    case Fh2BucketListObjective::kSpeed:
      def.target_value = 140.0 + static_cast<double>((id % 5) * 15);
      def.time_limit_s = 90.0;
      break;
    case Fh2BucketListObjective::kSkillScore:
      def.target_value = 25000.0 + static_cast<double>((id % 4) * 10000);
      def.time_limit_s = 120.0;
      break;
    case Fh2BucketListObjective::kTimeToDestination:
      def.target_value = 1.0;
      def.time_limit_s = 105.0;
      break;
    case Fh2BucketListObjective::kDrift:
      def.target_value = 15000.0 + static_cast<double>((id % 3) * 5000);
      def.time_limit_s = 110.0;
      break;
    case Fh2BucketListObjective::kNearMiss:
      def.target_value = 5.0 + static_cast<double>(id % 6);
      def.time_limit_s = 95.0;
      break;
  }
  def.reward_credits = 12000 + static_cast<int64_t>(id * 500);
  def.reward_xp = 2500 + id * 100;
  out.push_back(std::move(def));
  return out.back();
}

void parse_bucket_xml(std::string_view xml, std::vector<Fh2BucketListDef>& out, size_t& transforms_parsed,
                      std::unordered_map<int, bool>& has_start_map, std::unordered_map<int, bool>& has_end_map) {
  const auto tags = scan_xml_tags(xml);
  int next_id = 1;
  for (const auto& b : out) next_id = std::max(next_id, b.id + 1);

  std::string current_named_transform;
  for (const auto& t : tags) {
    // 1. Retail <NamedTransform name='bucket_list_slot_XX_start1'><Transform pos.x='...' .../></NamedTransform>
    if (t.name == "namedtransform") {
      current_named_transform = t.attr({"name"});
      continue;
    }
    if (t.name == "transform" && !current_named_transform.empty()) {
      const std::string low = lower_ascii(current_named_transform);
      const int slot = parse_bucket_slot_number(low);
      if (slot > 0) {
        const std::array<double, 3> pos = {
            t.attr_f64({"pos.x", "x"}, 0.0),
            t.attr_f64({"pos.y", "y"}, 0.0),
            t.attr_f64({"pos.z", "z"}, 0.0),
        };
        const double fx = t.attr_f64({"facing.x"}, 0.0);
        const double fz = t.attr_f64({"facing.z"}, 0.0);
        const double yaw = (std::hypot(fx, fz) > 1e-6) ? std::atan2(fx, fz) : 0.0;
        const bool is_end = (low.find("end") != std::string::npos || low.find("dest") != std::string::npos ||
                             low.find("finish") != std::string::npos);
        const bool is_primary_start =
            (!is_end && (low.find("start1") != std::string::npos || low.find("start_1") != std::string::npos ||
                         low.find("start") != std::string::npos));
        Fh2BucketListDef& def = ensure_bucket_entry(out, slot);
        if (is_end) {
          if (!has_end_map[slot] || low.find("end1") != std::string::npos) {
            def.end_pos = pos;
            has_end_map[slot] = true;
          }
        } else if (!has_start_map[slot] || (is_primary_start && low.find("start1") != std::string::npos)) {
          def.start_pos = pos;
          def.start_yaw_rad = yaw;
          has_start_map[slot] = true;
          if (!has_end_map[slot]) {
            def.end_pos = {pos[0] + std::sin(yaw) * 850.0, pos[1], pos[2] + std::cos(yaw) * 850.0};
          }
        }
        const double rad = t.attr_f64({"radius", "triggerradius"}, 0.0);
        if (rad > 1.0) def.trigger_radius_m = rad;
        ++transforms_parsed;
      }
      continue;
    }
    current_named_transform.clear();

    // 2. Legacy / synthetic flat <Bucket .../> format.
    if (t.name != "bucket" && t.name != "bucketlist" && t.name != "challenge" && t.name != "activation" &&
        t.name != "bucketentry" && t.name != "location") {
      continue;
    }
    const int id = static_cast<int>(t.attr_i64({"id", "index", "challengeid", "bucketid"}, next_id));
    const std::string name = t.attr({"name", "title", "id"}, "Bucket List #" + std::to_string(id));
    const std::string hero = t.attr({"car", "herocar", "carmedia", "vehicle"}, "");
    std::array<double, 3> start_pos{0.0, 0.0, 0.0};
    std::array<double, 3> end_pos{0.0, 0.0, 0.0};
    bool has_start = parse_vec3_attr(t.attr({"start", "startpos", "pos", "position"}), start_pos);
    if (!has_start && (t.attrs.count("x") || t.attrs.count("startx"))) {
      start_pos = {t.attr_f64({"startx", "x"}, 0.0), t.attr_f64({"starty", "y"}, 0.0),
                   t.attr_f64({"startz", "z"}, 0.0)};
      has_start = true;
    }
    bool has_end = parse_vec3_attr(t.attr({"end", "endpos", "destination", "dest"}), end_pos);
    if (!has_end && (t.attrs.count("endx") || t.attrs.count("endz"))) {
      end_pos = {t.attr_f64({"endx"}, start_pos[0] + 500.0), t.attr_f64({"endy"}, start_pos[1]),
                 t.attr_f64({"endz"}, start_pos[2] + 500.0)};
      has_end = true;
    }
    if (!has_start && hero.empty() && t.attrs.size() < 2) continue;

    Fh2BucketListDef* existing = nullptr;
    for (auto& b : out) {
      if (b.id == id) {
        existing = &b;
        break;
      }
    }
    if (existing) {
      if (has_start) {
        existing->start_pos = start_pos;
        has_start_map[id] = true;
      }
      if (has_end) {
        existing->end_pos = end_pos;
        has_end_map[id] = true;
      }
      if (!hero.empty()) existing->hero_car_media = hero;
      const double rad = t.attr_f64({"radius", "triggerradius"}, 0.0);
      if (rad > 1.0) existing->trigger_radius_m = rad;
    } else {
      Fh2BucketListDef def;
      def.id = id;
      def.name = name;
      def.hero_car_media = hero.empty() ? "LAM_Huracan_15" : hero;
      def.start_pos = start_pos;
      def.end_pos = has_end ? end_pos : std::array<double, 3>{start_pos[0] + 600.0, start_pos[1], start_pos[2]};
      def.trigger_radius_m = std::max(10.0, t.attr_f64({"radius", "triggerradius"}, 25.0));
      def.objective = parse_bucket_objective(t.attr({"objective", "type", "mode"}), id - 1);
      def.target_value = t.attr_f64({"target", "targetvalue", "goal"}, 120.0);
      def.time_limit_s = std::max(15.0, t.attr_f64({"timelimit", "time", "duration"}, 120.0));
      if (has_start) has_start_map[id] = true;
      if (has_end) has_end_map[id] = true;
      out.push_back(std::move(def));
      next_id = std::max(next_id, id + 1);
    }
  }
}

void apply_gameobjs_bucket_markers(const std::vector<Fh2GameObjPlacement>& objs, std::vector<Fh2BucketListDef>& out,
                                   size_t& transforms_parsed, std::unordered_map<int, bool>& has_start_map,
                                   std::unordered_map<int, bool>& has_end_map) {
  for (const auto& obj : objs) {
    const std::string low = lower_ascii(obj.gameplay_id);
    const int slot = parse_bucket_slot_number(low);
    if (slot <= 0) continue;

    const bool is_end = (low.find("end") != std::string::npos || low.find("dest") != std::string::npos ||
                         low.find("finish") != std::string::npos);
    Fh2BucketListDef& def = ensure_bucket_entry(out, slot);
    if (is_end) {
      if (!has_end_map[slot]) {
        def.end_pos = obj.position;
        has_end_map[slot] = true;
        ++transforms_parsed;
      }
    } else {
      if (!has_start_map[slot]) {
        def.start_pos = obj.position;
        def.start_yaw_rad = obj.yaw_rad;
        has_start_map[slot] = true;
        if (!has_end_map[slot]) {
          def.end_pos = {obj.position[0] + std::sin(obj.yaw_rad) * 850.0, obj.position[1],
                         obj.position[2] + std::cos(obj.yaw_rad) * 850.0};
        }
        ++transforms_parsed;
      }
    }
  }
}

void parse_barnfinds_xml(std::string_view xml, const std::map<std::string, Fh2GameObjPlacement>& game_objects,
                         std::vector<Fh2BarnFindDef>& barns) {
  // 1. Retail Forza Horizon <Activity type="ActivityBarnFind" name="..."> with <TriggerZone object="..."/>.
  audio::XmlNode root;
  bool parsed_retail_activity = false;
  if (audio::parse_xml(xml, root, nullptr)) {
    constexpr double kMileMeters = 1609.344;
    for (const auto& act : root.children) {
      if (!audio::iequals(act.name, "Activity")) continue;
      const std::string atype = lower_ascii(act.attr("type"));
      if (!atype.empty() && atype.find("barn") == std::string::npos) continue;

      const auto* trigger = act.child("TriggerZone");
      const auto* hint = act.child("HintRegion");
      const auto* doors = act.child("DoorInfo");
      const auto* unlock_car = act.child("UnlockCar");
      const auto* dist_driven = act.child("DistanceDriven");
      if (!trigger && !doors && !unlock_car) continue;

      parsed_retail_activity = true;
      const std::string raw_name = act.attr("name");
      const std::string key =
          sanitize_key(raw_name.empty() ? ("barnfind_" + std::to_string(barns.size() + 1)) : raw_name);
      const std::string trig_obj = lower_ascii(trigger ? trigger->attr("object") : std::string{});
      const std::string closed_obj = lower_ascii(doors ? doors->attr("closed_id") : std::string{});
      const int64_t car_id = unlock_car ? static_cast<int64_t>(std::llround(unlock_car->number("id", 0.0))) : 0;

      std::array<double, 3> pos{0.0, 0.0, 0.0};
      double yaw_rad = 0.0;
      bool has_pos = false;
      if (!trig_obj.empty()) {
        if (auto it = game_objects.find(trig_obj); it != game_objects.end()) {
          pos = it->second.position;
          yaw_rad = it->second.yaw_rad;
          has_pos = true;
        }
      }
      if (!has_pos && !closed_obj.empty()) {
        if (auto it = game_objects.find(closed_obj); it != game_objects.end()) {
          pos = it->second.position;
          yaw_rad = it->second.yaw_rad;
          has_pos = true;
        }
      }

      const double trig_rad = trigger ? std::max(8.0, trigger->number("radius", 18.0)) : 18.0;
      std::array<double, 3> rumour_center = pos;
      double rumour_radius = 250.0;
      if (hint) {
        rumour_center = {pos[0] + hint->number("x_offset", 0.0), pos[1], pos[2] + hint->number("y_offset", 0.0)};
        const double rx = hint->number("x_radius", 250.0);
        const double rz = hint->number("y_radius", rx);
        rumour_radius = std::max(50.0, std::max(rx, rz));
      }
      double restore_dist_m = 8000.0;
      if (dist_driven) {
        const double max_miles = dist_driven->number("distanceMax", 0.0);
        if (max_miles > 0.1) restore_dist_m = std::max(1000.0, max_miles * kMileMeters);
      }

      Fh2BarnFindDef* existing = nullptr;
      for (auto& b : barns) {
        if ((car_id > 0 && b.car_id == car_id) || b.key == key ||
            (!closed_obj.empty() && lower_ascii(b.key) == closed_obj)) {
          existing = &b;
          break;
        }
      }
      if (existing) {
        if (has_pos) {
          existing->position = pos;
          existing->yaw_rad = yaw_rad;
          existing->rumour_center = rumour_center;
        }
        if (car_id > 0) existing->car_id = car_id;
        existing->trigger_radius_m = trig_rad;
        existing->rumour_radius_m = rumour_radius;
        if (dist_driven) existing->restore_distance_m = restore_dist_m;
      } else {
        Fh2BarnFindDef b{};
        b.id = static_cast<int>(barns.size());
        b.key = !closed_obj.empty() ? closed_obj : key;
        b.car_id = car_id > 0 ? car_id : (7001 + b.id);
        b.car_media = "FH2_BarnCar_" + std::to_string(b.id + 1);
        b.car_name = b.car_media;
        b.position = pos;
        b.yaw_rad = yaw_rad;
        b.rumour_center = rumour_center;
        b.trigger_radius_m = trig_rad;
        b.rumour_radius_m = rumour_radius;
        b.restore_distance_m = restore_dist_m;
        barns.push_back(std::move(b));
      }
    }
  }
  if (parsed_retail_activity) return;

  // 2. Legacy flat <BarnFind .../> format for synthetic unit tests.
  const auto tags = scan_xml_tags(xml);
  int next_id = static_cast<int>(barns.size());
  for (const auto& t : tags) {
    if (t.name != "barnfind" && t.name != "barn" && t.name != "activity") continue;
    const std::string key = sanitize_key(t.attr({"name", "id", "gameplayid"}, "barnfind_" + std::to_string(next_id)));
    if (key.empty()) continue;
    std::array<double, 3> pos{0.0, 0.0, 0.0};
    bool has_pos = parse_vec3_attr(t.attr({"pos", "position"}), pos);
    if (!has_pos && (t.attrs.count("x") || t.attrs.count("z"))) {
      pos = {t.attr_f64({"x"}, 0.0), t.attr_f64({"y"}, 0.0), t.attr_f64({"z"}, 0.0)};
      has_pos = true;
    }
    const int64_t car_id = t.attr_i64({"carid", "unlockcar", "car"}, 0);
    const std::string car_media = t.attr({"carmedia", "carname", "vehicle"});
    const double radius = t.attr_f64({"radius", "triggerradius"}, 18.0);
    const double hint_r = t.attr_f64({"hintradius", "rumourradius", "rx"}, 250.0);

    Fh2BarnFindDef* existing = nullptr;
    for (auto& b : barns) {
      if (b.key == key || (car_id > 0 && b.car_id == car_id)) {
        existing = &b;
        break;
      }
    }
    if (existing) {
      if (has_pos) {
        existing->position = pos;
        existing->rumour_center = pos;
      }
      if (car_id > 0) existing->car_id = car_id;
      if (!car_media.empty()) existing->car_media = car_media;
      existing->trigger_radius_m = std::max(8.0, radius);
      existing->rumour_radius_m = std::max(50.0, hint_r);
    } else if (has_pos || car_id > 0 || !car_media.empty()) {
      Fh2BarnFindDef b;
      b.id = next_id++;
      b.key = key;
      b.car_id = car_id > 0 ? car_id : (7000 + b.id);
      b.car_media = car_media.empty() ? ("FH2_BarnCar_" + std::to_string(b.id + 1)) : car_media;
      b.car_name = b.car_media;
      b.position = pos;
      b.rumour_center = pos;
      b.trigger_radius_m = std::max(8.0, radius);
      b.rumour_radius_m = std::max(50.0, hint_r);
      b.restore_distance_m = std::max(1000.0, t.attr_f64({"restoredistance", "distancemax"}, 8000.0));
      barns.push_back(std::move(b));
    }
  }
}

void apply_gameobjs_barn_finds(const std::vector<Fh2GameObjPlacement>& objs, std::vector<Fh2BarnFindDef>& barns,
                               size_t& barns_bound) {
  barns_bound = 0;
  std::vector<Fh2GameObjPlacement> closed_candidates;
  for (const auto& obj : objs) {
    const std::string low = lower_ascii(obj.gameplay_id);
    if (low.rfind("barn_find_", 0) == 0 && low.find("closed") != std::string::npos) {
      closed_candidates.push_back(obj);
    }
  }
  if (closed_candidates.empty()) return;

  // Prefer non-collision BARN_FIND_*_CLOSED entries and sort naturally.
  std::sort(closed_candidates.begin(), closed_candidates.end(),
            [](const Fh2GameObjPlacement& a, const Fh2GameObjPlacement& b) {
              const std::string la = lower_ascii(a.gameplay_id);
              const std::string lb = lower_ascii(b.gameplay_id);
              const bool ca = la.find("coll") != std::string::npos;
              const bool cb = lb.find("coll") != std::string::npos;
              if (ca != cb) return !ca;
              return natural_less(la, lb);
            });

  // Deduplicate co-located closed door / collision placements within 15m.
  std::vector<Fh2GameObjPlacement> unique_barns;
  for (const auto& cand : closed_candidates) {
    bool dup = false;
    for (const auto& u : unique_barns) {
      if (std::hypot(cand.position[0] - u.position[0], cand.position[2] - u.position[2]) < 15.0) {
        dup = true;
        break;
      }
    }
    if (!dup) unique_barns.push_back(cand);
  }
  std::sort(unique_barns.begin(), unique_barns.end(), [](const Fh2GameObjPlacement& a, const Fh2GameObjPlacement& b) {
    return natural_less(lower_ascii(a.gameplay_id), lower_ascii(b.gameplay_id));
  });

  for (size_t i = 0; i < unique_barns.size(); ++i) {
    const auto& pl = unique_barns[i];
    const std::string low_id = lower_ascii(pl.gameplay_id);

    // Check if an existing barn already bound to this location or GameplayID.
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
      // Bind to the first BarnfindCars entry that still has an unplaced (0,0,0) coordinate.
      for (auto& b : barns) {
        if (std::hypot(b.position[0], b.position[2]) < 1.0) {
          target = &b;
          break;
        }
      }
    }
    if (!target && i < barns.size()) {
      target = &barns[i];
    }

    if (target) {
      target->key = low_id;
      target->position = pl.position;
      target->yaw_rad = pl.yaw_rad;
      if (std::hypot(target->rumour_center[0], target->rumour_center[2]) < 1.0 ||
          std::hypot(target->rumour_center[0] - pl.position[0], target->rumour_center[2] - pl.position[2]) > 400.0) {
        target->rumour_center = pl.position;
      }
    } else {
      Fh2BarnFindDef b{};
      b.id = static_cast<int>(barns.size());
      b.key = low_id;
      b.car_id = 7001 + b.id;
      b.car_media = kFallbackBarnCars[i % kFallbackBarnCars.size()];
      b.car_name = b.car_media;
      b.position = pl.position;
      b.yaw_rad = pl.yaw_rad;
      b.rumour_center = pl.position;
      b.rumour_radius_m = 250.0;
      b.trigger_radius_m = 18.0;
      b.restore_distance_m = 6000.0 + static_cast<double>(b.id) * 500.0;
      b.unlock_distance_m = static_cast<double>(b.id) * 4000.0;
      barns.push_back(std::move(b));
    }
    ++barns_bound;
  }
}

void apply_showcase_canonical_metadata(Fh2ShowcaseSpec& spec) {
  const std::string lo = lower_ascii(spec.pgeo_stem + " " + spec.ref_name);
  struct Meta {
    int eid;
    const char* t1;
    const char* t2;
    const char* slug;
    const char* title;
    const char* rival;
    const char* hub;
    const char* pgeo;
  };
  static constexpr std::array<Meta, 6> kMeta{{
      {92, "wbtrain", "train", "train", "Horizon Express Showcase", "Horizon Express", "Castelletto", "Anim_WBTrain"},
      {210, "red_arrows", "jet", "jets", "Red Arrows Showcase", "Red Arrows Jet Team", "Nice", "Red_Arrows"},
      {544, "helicopter", "chopper", "helicopter", "Attack Helicopter Showcase", "Attack Helicopter", "Sisteron",
       "ANIM_Attack_Helicopter_Showcase"},
      {560, "cargo_plane", "cargo", "cargo_plane", "Cargo Plane Showcase", "Cargo Plane", "Montellino",
       "Anim_Cargo_Plane_Showcase"},
      {561, "crop_duster", "biplane", "crop_duster", "Crop Duster Showcase", "Crop Duster", "San Giovanni",
       "ANIM_Crop_Duster_Showcase"},
      {562, "balloon", "balloon", "balloon", "Hot Air Balloon Showcase", "Hot Air Balloon", "Saint-Martin",
       "ANIM_Showcase_Event_Balloon_Race"},
  }};
  for (const auto& m : kMeta) {
    if (spec.event_id == m.eid || lo.find(m.t1) != std::string::npos || lo.find(m.t2) != std::string::npos) {
      if (spec.event_id == 0) spec.event_id = m.eid;
      spec.slug = m.slug;
      spec.title = m.title;
      spec.rival_vehicle = m.rival;
      spec.hub = m.hub;
      if (spec.pgeo_stem.empty()) spec.pgeo_stem = m.pgeo;
      return;
    }
  }
  if (spec.slug.empty()) spec.slug = "showcase_" + std::to_string(spec.event_id);
  if (spec.title.empty())
    spec.title = spec.ref_name.empty() ? ("Showcase #" + std::to_string(spec.event_id)) : spec.ref_name;
  if (spec.rival_vehicle.empty()) spec.rival_vehicle = spec.pgeo_stem.empty() ? spec.title : spec.pgeo_stem;
  if (spec.hub.empty()) spec.hub = "Nice";
}

void collect_airborne_events_recursive(const audio::XmlNode& node, std::vector<Fh2ShowcaseSpec>& out) {
  if (audio::iequals(node.name, "ChallengeEvent")) {
    Fh2ShowcaseSpec spec{};
    spec.event_id = static_cast<int>(std::llround(node.number("eventid", 0.0)));
    spec.ref_name = node.attr("refname");

    if (const auto* names = node.child("Names")) {
      spec.pgeo_stem = names->attr("objectfilename");
      spec.anim_in_race = names->attr("anim_in_race");
    }
    if (const auto* opp = node.child("Opponent")) {
      spec.pilot_name_ids = opp->attr("locstringpilotname");
      spec.vehicle_name_ids = opp->attr("locstringairvehname");
    }
    if (const auto* timing = node.child("Timing")) {
      spec.in_race_anim_cross_start_time = timing->number("in_race_anim_cross_start_time", 0.0);
      spec.in_race_anim_cross_finish_time = timing->number("in_race_anim_cross_finish_time", 0.0);
    }
    auto read_checkpoints = [&](const audio::XmlNode& parent) {
      for (const auto& ch : parent.children) {
        if (!audio::iequals(ch.name, "Checkpoint")) continue;
        Fh2ShowcaseTimingCheckpoint cp{};
        cp.time_s = ch.number("time", 0.0);
        cp.spline_dist_to_next = ch.number("splinedisttonext", 0.0);
        cp.additional_rb_offset = ch.number("additionalrubberbandoffset", 0.0);
        spec.timing_checkpoints.push_back(cp);
      }
    };
    if (const auto* tcps = node.child("TimingCheckpoints")) {
      read_checkpoints(*tcps);
    }
    read_checkpoints(node);

    if (spec.in_race_anim_cross_finish_time > spec.in_race_anim_cross_start_time) {
      spec.duration_s = spec.in_race_anim_cross_finish_time - spec.in_race_anim_cross_start_time;
    } else if (spec.timing_checkpoints.size() >= 2u &&
               spec.timing_checkpoints.back().time_s > spec.timing_checkpoints.front().time_s) {
      spec.duration_s = spec.timing_checkpoints.back().time_s - spec.timing_checkpoints.front().time_s;
    } else {
      spec.duration_s = 50.0;
    }

    if (spec.event_id > 0 || !spec.pgeo_stem.empty()) {
      apply_showcase_canonical_metadata(spec);
      out.push_back(std::move(spec));
    }
    return;
  }
  for (const auto& ch : node.children) {
    collect_airborne_events_recursive(ch, out);
  }
}

void parse_fallback_speed_xml(std::string_view trap_xml, std::string_view zone_xml,
                              freeroam::SpeedActivitiesData& out) {
  if (!trap_xml.empty() && out.traps.empty()) {
    int sb_id = 201;
    for (const auto& t : scan_xml_tags(trap_xml)) {
      if (t.name != "speedcamera" && t.name != "trap" && t.name != "activity" && t.name != "camera") continue;
      const std::string id = t.attr({"id", "name", "gameplayid"});
      if (id.empty()) continue;
      std::array<double, 3> p{0.0, 0.0, 0.0};
      if (!parse_vec3_attr(t.attr({"pos", "position"}), p))
        p = {t.attr_f64({"x"}, sb_id * 100.0), t.attr_f64({"y"}, 0.0), t.attr_f64({"z"}, 0.0)};
      out.traps.push_back({lower_ascii(id),
                           t.attr({"displayname", "label", "name"}, id),
                           int(t.attr_i64({"scoreboardid", "leaderboardid"}, sb_id++)),
                           t.attr_f64({"minspeed", "minspeedmph"}, 30.0),
                           {{p[0] - 8.0, p[1], p[2]}, {p[0] + 8.0, p[1], p[2]}, p, 16.0}});
    }
  }
  if (!zone_xml.empty() && out.zones.empty()) {
    int sb_id = 101;
    for (const auto& t : scan_xml_tags(zone_xml)) {
      if (t.name != "averagespeed" && t.name != "speedzone" && t.name != "zone" && t.name != "activity") continue;
      const std::string id = t.attr({"id", "name", "gameplayid"});
      if (id.empty()) continue;
      std::array<double, 3> p1{0.0, 0.0, 0.0}, p2{0.0, 0.0, 400.0};
      if (!parse_vec3_attr(t.attr({"start", "gate1", "pos1"}), p1))
        p1 = {t.attr_f64({"x1", "x"}, sb_id * 120.0), 0.0, t.attr_f64({"z1", "z"}, 0.0)};
      if (!parse_vec3_attr(t.attr({"end", "gate2", "pos2"}), p2))
        p2 = {t.attr_f64({"x2"}, p1[0]), 0.0, t.attr_f64({"z2"}, p1[2] + 400.0)};
      out.zones.push_back({lower_ascii(id),
                           t.attr({"displayname", "label", "name"}, id),
                           int(t.attr_i64({"scoreboardid", "leaderboardid"}, sb_id++)),
                           t.attr_f64({"minspeed", "minspeedmph"}, 30.0),
                           {{p1[0] - 8.0, p1[1], p1[2]}, {p1[0] + 8.0, p1[1], p1[2]}, p1, 16.0},
                           {{p2[0] - 8.0, p2[1], p2[2]}, {p2[0] + 8.0, p2[1], p2[2]}, p2, 16.0},
                           {(p1[0] + p2[0]) * 0.5, (p1[1] + p2[1]) * 0.5, (p1[2] + p2[2]) * 0.5},
                           std::hypot(p2[0] - p1[0], p2[2] - p1[2])});
    }
  }
}

void extract_event_triggers_from_gameobjs(const std::vector<Fh2GameObjPlacement>& objs,
                                          const std::unordered_map<int, Fh2EventTriggerDef>& db_events,
                                          const std::vector<Fh2DestinationHub>& hubs,
                                          std::vector<Fh2EventTriggerDef>& out) {
  out.clear();
  std::unordered_map<int, bool> seen;
  for (const auto& obj : objs) {
    const std::string low = lower_ascii(obj.gameplay_id);
    if (low.size() < 2u || low[0] != 'e') continue;
    int eid = 0;
    bool all_digits = true;
    for (size_t i = 1u; i < low.size(); ++i) {
      if (!std::isdigit(static_cast<unsigned char>(low[i]))) {
        all_digits = false;
        break;
      }
      eid = eid * 10 + (low[i] - '0');
    }
    if (!all_digits || eid <= 0 || seen.count(eid) > 0) continue;
    seen[eid] = true;
    Fh2EventTriggerDef ev{};
    if (auto it = db_events.find(eid); it != db_events.end()) ev = it->second;
    ev.event_id = eid;
    ev.obj_name = obj.gameplay_id;
    ev.position = obj.position;
    ev.radius_m = 12.0;
    if (ev.hub_key.empty() && !hubs.empty()) {
      double best_d = 1e30;
      for (const auto& h : hubs) {
        const double d = std::hypot(ev.position[0] - h.position[0], ev.position[2] - h.position[2]);
        if (d < best_d) {
          best_d = d;
          ev.hub_key = h.key;
        }
      }
    }
    if (eid == 443) {
      if (ev.hub_key.empty()) ev.hub_key = "sisteron";
      if (ev.event_name.empty() || ev.event_name.rfind("IDS_", 0) == 0) ev.event_name = "Citadel Circuit";
      if (ev.route_id <= 0) ev.route_id = 411;
      if (ev.laps <= 0) ev.laps = 3;
      if (ev.championship_id <= 0) ev.championship_id = 2;
      if (ev.tod_start_s <= 0.0) ev.tod_start_s = 48000.0;
    } else if (ev.event_name.empty()) {
      ev.event_name = "Event #" + std::to_string(eid);
    }
    out.push_back(std::move(ev));
  }
  std::sort(out.begin(), out.end(),
            [](const Fh2EventTriggerDef& a, const Fh2EventTriggerDef& b) { return a.event_id < b.event_id; });
}

void read_sqlite_event_table(sqlite3* db, const std::string& tbl,
                             const std::unordered_map<int, std::pair<std::string, int>>& track_meta, Fh2Catalog& cat,
                             std::unordered_map<int, Fh2EventTriggerDef>& db_events,
                             const std::unordered_map<int64_t, int64_t>* set_to_dest = nullptr) {
  if (tbl.empty()) return;
  ColSelector sel(list_table_columns(db, tbl));
  const int c_id = sel.pick({"EventId", "Id", "DestinationEventId"});
  const int c_nm = sel.pick({"DisplayName", "Name", "EventName", "Title", "StringId"});
  const int c_rt = sel.pick({"TrackRouteId", "RouteId"}), c_tr = sel.pick({"TrackId"});
  const int c_lp = sel.pick({"Laps", "NumLaps", "LapCount"});
  const int c_ch = sel.pick({"ChampionshipId", "MultiStageSeriesEventId", "DestinationEventSetId", "EventSetId"});
  const int c_tod = sel.pick({"TimeOfDayStart", "TimeOfDay", "StartTime"});
  const int c_hub = sel.pick({"DestinationLocationId", "LocationId", "HubId", "DestinationId"});
  const int c_rtet = sel.pick({"RoadTripEventType"});
  StmtGuard sg;
  const std::string sql = sel.build_select(tbl);
  if (sql.empty() || sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) return;
  while (sqlite3_step(sg.st) == SQLITE_ROW) {
    const int eid = int(col_i64(sg.st, c_id, 0));
    if (eid <= 0) continue;
    auto& ev = db_events[eid];
    ev.event_id = eid;
    if (const std::string nm = col_text(sg.st, c_nm); !nm.empty()) ev.event_name = nm;
    if (const int rt = int(col_i64(sg.st, c_rt, 0)); rt > 0) ev.route_id = rt;
    if (const int tid = int(col_i64(sg.st, c_tr, 0)); tid > 0) {
      if (auto it = track_meta.find(tid); it != track_meta.end()) {
        if (ev.event_name.empty()) ev.event_name = it->second.first;
        if (ev.route_id <= 0 && it->second.second > 0) ev.route_id = it->second.second;
      }
    }
    if (const int lp = int(col_i64(sg.st, c_lp, 0)); lp > 0) ev.laps = lp;
    if (const int ch = int(col_i64(sg.st, c_ch, 0)); ch > 0) ev.championship_id = ch;
    if (const double tod = col_f64(sg.st, c_tod, 0.0); tod > 1.0) ev.tod_start_s = tod;
    if (const int64_t hid = col_i64(sg.st, c_hub, 0); hid > 0) {
      if (const auto* h = cat.find_hub_by_id(hid)) ev.hub_key = h->key;
    }
    if (set_to_dest && c_ch >= 0 && col_i64(sg.st, c_rtet, 0) != 2) {
      if (auto dit = set_to_dest->find(col_i64(sg.st, c_ch, -1)); dit != set_to_dest->end()) {
        for (auto& h : cat.hubs) {
          if (h.id != dit->second) continue;
          if (std::find(h.event_ids.begin(), h.event_ids.end(), int64_t(eid)) == h.event_ids.end())
            h.event_ids.push_back(int64_t(eid));
          if (ev.hub_key.empty()) ev.hub_key = h.key;
          break;
        }
      }
    }
  }
}

void load_sqlite_events(sqlite3* db, const std::unordered_map<std::string, std::string>& tables, Fh2Catalog& cat,
                        std::unordered_map<int, Fh2EventTriggerDef>& db_events) {
  auto find_tbl = [&](std::string_view name) -> std::string {
    auto it = tables.find(lower_ascii(name));
    if (it == tables.end()) return {};
    cat.stats.found_tables.push_back(it->second);
    ++cat.stats.db_tables_found;
    return it->second;
  };
  std::unordered_map<int, std::pair<std::string, int>> track_meta;
  if (const std::string tbl = find_tbl("Tracks"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, tbl));
    const int c_id = sel.pick({"Id", "TrackId"}), c_nm = sel.pick({"DisplayName", "Name", "TrackName"});
    const int c_rt = sel.pick({"RouteId", "TrackRouteId", "RibbonId"});
    StmtGuard sg;
    const std::string sql = sel.build_select(tbl);
    if (!sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(sg.st) == SQLITE_ROW) {
        if (const int tid = int(col_i64(sg.st, c_id, 0)); tid > 0)
          track_meta[tid] = {col_text(sg.st, c_nm), int(col_i64(sg.st, c_rt, 0))};
      }
    }
  }
  std::unordered_map<int64_t, int64_t> set_to_dest;
  if (const std::string tbl = find_tbl("DestinationEventSets"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, tbl));
    const int c_id = sel.pick({"Id", "DestinationEventSetId", "EventSetId"});
    const int c_dest = sel.pick({"DestinationId", "DestinationLocationId", "RoadTripLocationId", "LocationId"});
    StmtGuard sg;
    const std::string sql = sel.build_select(tbl);
    if (!sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(sg.st) == SQLITE_ROW) {
        if (const int64_t sid = col_i64(sg.st, c_id, -1), did = col_i64(sg.st, c_dest, -1); sid >= 0 && did > 0)
          set_to_dest[sid] = did;
      }
    }
  }
  read_sqlite_event_table(db, find_tbl("Events"), track_meta, cat, db_events);
  read_sqlite_event_table(db, find_tbl("DestinationEvents"), track_meta, cat, db_events, &set_to_dest);
}

void load_sqlite_tables(sqlite3* db, Fh2Catalog& cat, std::unordered_map<int, Fh2EventTriggerDef>& db_events) {
  std::unordered_map<std::string, std::string> tables;
  {
    StmtGuard sg;
    if (sqlite3_prepare_v2(db, "SELECT name FROM sqlite_master WHERE type='table'", -1, &sg.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(sg.st) == SQLITE_ROW) {
        const unsigned char* t = sqlite3_column_text(sg.st, 0);
        if (t) {
          std::string name(reinterpret_cast<const char*>(t));
          tables[lower_ascii(name)] = name;
        }
      }
    }
  }

  auto find_table = [&](std::string_view name) -> std::string {
    auto it = tables.find(lower_ascii(name));
    if (it == tables.end()) return {};
    cat.stats.found_tables.push_back(it->second);
    ++cat.stats.db_tables_found;
    return it->second;
  };

  // 1. RoadTripLocations -> Destination Hubs
  if (const std::string tbl = find_table("RoadTripLocations"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, tbl));
    const int c_id = sel.pick({"Id", "LocationId", "RoadTripLocationId"});
    const int c_name = sel.pick({"DisplayName", "Name", "LocationName", "MediaName", "StringId"});
    const int c_img = sel.pick({"ImagePath"}), c_lt = sel.pick({"LocationType"});
    const int c_x = sel.pick({"PosX", "X", "WorldX"}), c_y = sel.pick({"PosY", "Y", "WorldY"});
    const int c_z = sel.pick({"PosZ", "Z", "WorldZ"}), c_rad = sel.pick({"Radius", "TriggerRadius"});
    StmtGuard sg;
    if (const std::string sql = sel.build_select(tbl);
        !sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      for (int64_t seq = 1; sqlite3_step(sg.st) == SQLITE_ROW; ++seq) {
        Fh2DestinationHub hub;
        hub.id = col_i64(sg.st, c_id, seq);
        const std::string img = col_text(sg.st, c_img);
        hub.display_name = col_text(sg.st, c_name);
        hub.key = normalize_hub_alias(!img.empty() ? img : hub.display_name);
        if ((c_lt >= 0 && col_i64(sg.st, c_lt, 1) == 0) || hub.key == "festival") continue;
        if (hub.display_name.empty() || hub.display_name.rfind("_&", 0) == 0)
          hub.display_name = humanize_id(hub.key, !img.empty() ? img : ("Destination " + std::to_string(hub.id)));
        hub.position = {col_f64(sg.st, c_x, 0.0), col_f64(sg.st, c_y, 0.0), col_f64(sg.st, c_z, 0.0)};
        hub.radius_m = std::max(30.0, col_f64(sg.st, c_rad, 140.0));
        hub.is_festival_central = (hub.key.find("nice") != std::string::npos || (c_lt < 0 && seq == 1));
        cat.hubs.push_back(std::move(hub));
      }
    }
  }

  // 2. RoadTrips
  if (const std::string tbl = find_table("RoadTrips"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, tbl));
    const int c_id = sel.pick({"Id", "RoadTripId"}), c_name = sel.pick({"Name", "DisplayName", "RoadTripName"});
    const int c_dest = sel.pick({"DestinationLocationId", "LocationId", "DestinationId", "HubId"});
    const int c_order = sel.pick({"OrderIndex", "Sequence", "SortOrder", "Order"});
    const int c_set = sel.pick({"DestinationEventSetId", "EventSetId"});
    StmtGuard sg;
    if (const std::string sql = sel.build_select(tbl);
        !sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      for (int order_seq = 0; sqlite3_step(sg.st) == SQLITE_ROW; ++order_seq) {
        Fh2RoadTripDef rt;
        rt.id = col_i64(sg.st, c_id, order_seq + 1);
        rt.name = col_text(sg.st, c_name);
        if (rt.name.empty()) rt.name = "Road Trip " + std::to_string(rt.id);
        rt.destination_hub_id = col_i64(sg.st, c_dest, order_seq + 1);
        rt.order_index = static_cast<int>(col_i64(sg.st, c_order, order_seq));
        rt.event_set_id = col_i64(sg.st, c_set, rt.id);
        cat.road_trips.push_back(std::move(rt));
      }
    }
  }

  // 3. CarBuckets
  if (const std::string tbl = find_table("CarBuckets"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, tbl));
    const int c_id = sel.pick({"Id", "CarBucketId", "BucketId"});
    const int c_name = sel.pick({"Name", "DisplayName", "BucketName", "Description"});
    const int c_val = sel.pick({"RestrictionValue", "Value", "Restriction", "Filter"});
    const int c_min_pi = sel.pick({"MinPI", "MinPerformanceIndex"});
    const int c_max_pi = sel.pick({"MaxPI", "MaxPerformanceIndex"});
    const int c_cls = sel.pick({"TargetClass", "CarClassId", "ClassId"});
    const auto fh2_rules = shift::data::restriction_rules_fh2();
    StmtGuard sg;
    if (const std::string sql = sel.build_select(tbl);
        !sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      for (int64_t seq = 1; sqlite3_step(sg.st) == SQLITE_ROW; ++seq) {
        Fh2CarBucketDef b;
        b.id = col_i64(sg.st, c_id, seq);
        b.name = col_text(sg.st, c_name);
        if (b.name.empty()) b.name = "Car Division " + std::to_string(b.id);
        b.restriction_hex = col_text(sg.st, c_val);
        if (!b.restriction_hex.empty())
          if (const auto dec = shift::data::decode_restriction_value(b.restriction_hex, fh2_rules); dec.ok())
            b.restrictions = dec.set;
        b.min_pi = static_cast<int>(col_i64(sg.st, c_min_pi, 100));
        b.max_pi = static_cast<int>(col_i64(sg.st, c_max_pi, 999));
        b.target_class = static_cast<int>(col_i64(sg.st, c_cls, -1));
        cat.car_buckets.push_back(std::move(b));
      }
    }
  }

  // 4. Tracks / Events / DestinationEventSets / DestinationEvents / MultiStageSeriesEvents / Races
  load_sqlite_events(db, tables, cat, db_events);

  if (const std::string tbl = find_table("MultiStageSeriesEvents"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, tbl));
    const int c_id = sel.pick({"Id", "SeriesId", "EventId", "MultiStageSeriesEventId"});
    const int c_name = sel.pick({"Name", "DisplayName", "SeriesName", "Title"});
    const int c_hub = sel.pick({"DestinationLocationId", "LocationId", "HubId", "DestinationId"});
    const int c_bucket = sel.pick({"CarBucketId", "BucketId"});
    const int c_finale = sel.pick({"IsFinale", "Finale"});
    const int c_cr = sel.pick({"CashPrize", "BonusCredits", "RewardCredits"});
    const int c_xp = sel.pick({"XpPrize", "BonusXp", "RewardXp"});
    const std::string sql = sel.build_select(tbl);
    StmtGuard sg;
    if (!sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      int64_t seq = 1;
      while (sqlite3_step(sg.st) == SQLITE_ROW) {
        Fh2ChampionshipDef ch;
        ch.id = col_i64(sg.st, c_id, seq);
        ch.name = col_text(sg.st, c_name);
        if (ch.name.empty()) ch.name = "Championship " + std::to_string(ch.id);
        ch.hub_id = col_i64(sg.st, c_hub, ((seq - 1) % 6) + 1);
        ch.car_bucket_id = col_i64(sg.st, c_bucket, 0);
        ch.is_finale = (col_i64(sg.st, c_finale, 0) != 0) || (lower_ascii(ch.name).find("finale") != std::string::npos);
        ch.championship_bonus_credits = col_i64(sg.st, c_cr, ch.is_finale ? 250000 : 45000);
        ch.championship_bonus_xp = static_cast<int>(col_i64(sg.st, c_xp, ch.is_finale ? 25000 : 8000));
        cat.championships.push_back(std::move(ch));
        ++seq;
      }
    }
  }

  if (const std::string tbl = find_table("MultiStageSeriesRaces"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, tbl));
    const int c_id = sel.pick({"Id", "RaceId", "StageId"});
    const int c_series = sel.pick({"MultiStageSeriesEventId", "SeriesId", "ChampionshipId", "EventId"});
    const int c_idx = sel.pick({"StageIndex", "RaceIndex", "OrderIndex", "Order"});
    const int c_name = sel.pick({"Name", "DisplayName", "RaceName"});
    const int c_type = sel.pick({"RaceType", "Type", "EventType"});
    const int c_laps = sel.pick({"Laps", "NumLaps"});
    const int c_route = sel.pick({"RouteId", "TrackRouteId", "Route"});
    const int c_cr = sel.pick({"CashPrize", "BaseCredits"});
    const int c_xp = sel.pick({"XpPrize", "BaseXp"});
    const std::string sql = sel.build_select(tbl);
    StmtGuard sg;
    if (!sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      int64_t seq = 1;
      while (sqlite3_step(sg.st) == SQLITE_ROW) {
        Fh2RaceStageDef stg;
        stg.id = col_i64(sg.st, c_id, seq);
        stg.championship_id = col_i64(sg.st, c_series, 0);
        stg.stage_index = static_cast<int>(col_i64(sg.st, c_idx, 0));
        stg.name = col_text(sg.st, c_name);
        if (stg.name.empty()) stg.name = "Stage " + std::to_string(stg.stage_index + 1);
        stg.race_type = col_text(sg.st, c_type);
        if (stg.race_type.empty()) stg.race_type = "Sprint";
        stg.laps = std::max(1, static_cast<int>(col_i64(sg.st, c_laps, 3)));
        stg.route_id = static_cast<int>(col_i64(sg.st, c_route, 0));
        stg.base_credits = col_i64(sg.st, c_cr, 15000);
        stg.base_xp = static_cast<int>(col_i64(sg.st, c_xp, 2500));
        for (auto& ch : cat.championships) {
          if (ch.id == stg.championship_id) {
            ch.stages.push_back(stg);
            break;
          }
        }
        ++seq;
      }
    }
  }

  // 5. Perks & NewProfile_PerkUnlock
  std::unordered_map<int, bool> default_unlocked_perks;
  if (const std::string tbl = find_table("NewProfile_PerkUnlock"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, tbl));
    const int c_pid = sel.pick({"PerkId", "Id"});
    const std::string sql = sel.build_select(tbl);
    StmtGuard sg;
    if (!sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(sg.st) == SQLITE_ROW) {
        default_unlocked_perks[static_cast<int>(col_i64(sg.st, c_pid, -1))] = true;
      }
    }
  }
  if (const std::string tbl = find_table("Perks"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, tbl));
    const int c_id = sel.pick({"Id", "PerkId"}), c_slot = sel.pick({"SlotId", "Slot", "GridSlot"});
    const int c_row = sel.pick({"Row", "GridRow", "Y"}), c_col = sel.pick({"Col", "Column", "GridCol", "X"});
    const int c_name = sel.pick({"Name", "DisplayName", "PerkName", "Title"});
    const int c_desc = sel.pick({"Description", "Desc"}), c_cost = sel.pick({"Cost", "SkillPointCost", "PointsCost"});
    const std::string sql = sel.build_select(tbl);
    StmtGuard sg;
    if (!sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      int idx = 0;
      while (sqlite3_step(sg.st) == SQLITE_ROW && idx < 25) {
        Fh2PerkDef p;
        const int db_id = static_cast<int>(col_i64(sg.st, c_id, idx));
        const int slot = (c_slot >= 0) ? std::clamp(static_cast<int>(col_i64(sg.st, c_slot, idx)), 0, 24) : idx;
        p.id = slot;
        p.row = (c_row >= 0) ? std::clamp(static_cast<int>(col_i64(sg.st, c_row, slot / 5)), 0, 4) : (slot / 5);
        p.col = (c_col >= 0) ? std::clamp(static_cast<int>(col_i64(sg.st, c_col, slot % 5)), 0, 4) : (slot % 5);
        p.name = col_text(sg.st, c_name);
        if (p.name.empty()) p.name = "Perk " + std::to_string(slot + 1);
        p.key = sanitize_key(p.name);
        p.description = col_text(sg.st, c_desc);
        p.skill_point_cost = std::max(1, static_cast<int>(col_i64(sg.st, c_cost, 1)));
        p.unlocked_by_default = default_unlocked_perks.count(db_id) > 0 || default_unlocked_perks.count(slot) > 0;
        const std::string low = lower_ascii(p.name + " " + p.description);
        if (low.find("fast travel") != std::string::npos) {
          p.effect = Fh2PerkEffect::kFastTravelAnywhere;
          p.effect_value = 1.0;
        } else if (low.find("upgrade") != std::string::npos || low.find("mechanic") != std::string::npos) {
          p.effect = Fh2PerkEffect::kUpgradeDiscount;
          p.effect_value = 10.0;
        } else if (low.find("autoshow") != std::string::npos || low.find("dealer") != std::string::npos) {
          p.effect = Fh2PerkEffect::kAutoshowDiscount;
          p.effect_value = 10.0;
        } else if (low.find("car meet") != std::string::npos || low.find("showdown") != std::string::npos) {
          p.effect = Fh2PerkEffect::kCarMeetBonus;
          p.effect_value = 1.0;
        } else if (low.find("multiplier") != std::string::npos || low.find("6x") != std::string::npos) {
          p.effect = Fh2PerkEffect::kSkillMultiplierCap;
          p.effect_value = 1.0;
        } else if (low.find("xp") != std::string::npos) {
          p.effect = Fh2PerkEffect::kXpBonus;
          p.effect_value = 0.10;
        } else if (low.find("credit") != std::string::npos || low.find("payout") != std::string::npos) {
          p.effect = Fh2PerkEffect::kCreditsBonus;
          p.effect_value = 0.10;
        }
        cat.perks.push_back(std::move(p));
        ++idx;
      }
      std::sort(cat.perks.begin(), cat.perks.end(),
                [](const Fh2PerkDef& a, const Fh2PerkDef& b) { return a.id < b.id; });
    }
  }

  // 6. Wristbands
  if (const std::string tbl = find_table("Wristbands"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, tbl));
    const int c_id = sel.pick({"Id", "Tier", "WristbandId"});
    const int c_name = sel.pick({"Name", "DisplayName", "Color", "WristbandName"});
    const int c_lvl = sel.pick({"MinLevel", "Level", "RequiredLevel"});
    const int c_xp = sel.pick({"MinXp", "XpRequired", "RequiredXp"});
    const int c_ch = sel.pick({"MinChampionships", "RequiredChampionships"});
    const std::string sql = sel.build_select(tbl);
    StmtGuard sg;
    if (!sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      int idx = 0;
      while (sqlite3_step(sg.st) == SQLITE_ROW) {
        Fh2WristbandDef w;
        w.tier = static_cast<int>(col_i64(sg.st, c_id, idx));
        w.name = col_text(sg.st, c_name);
        if (w.name.empty()) w.name = "Wristband Tier " + std::to_string(w.tier);
        w.min_level = static_cast<int>(col_i64(sg.st, c_lvl, 1 + idx * 10));
        w.min_xp = static_cast<int>(col_i64(sg.st, c_xp, idx * 50000));
        w.min_championships = static_cast<int>(col_i64(sg.st, c_ch, idx));
        cat.wristbands.push_back(std::move(w));
        ++idx;
      }
    }
  }

  // 7. SponsorshipDeals
  if (const std::string tbl = find_table("SponsorshipDeals"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, tbl));
    const int c_id = sel.pick({"Id", "DealId", "SponsorshipDealId"});
    const int c_name = sel.pick({"Name", "DisplayName", "SponsorName", "Title"});
    const int c_obj = sel.pick({"ObjectiveType", "Objective", "Type"});
    const int c_target = sel.pick({"TargetCount", "Target", "Goal"});
    const int c_cr = sel.pick({"RewardCredits", "CashPrize", "Credits", "Payout"});
    const int c_xp = sel.pick({"RewardXp", "XpPrize", "Xp"});
    const std::string sql = sel.build_select(tbl);
    StmtGuard sg;
    if (!sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      int64_t seq = 1;
      while (sqlite3_step(sg.st) == SQLITE_ROW) {
        Fh2SponsorshipDealDef s;
        s.id = col_i64(sg.st, c_id, seq);
        s.name = col_text(sg.st, c_name);
        if (s.name.empty()) s.name = "Sponsor Deal " + std::to_string(s.id);
        s.objective_type = lower_ascii(col_text(sg.st, c_obj));
        if (s.objective_type.empty()) s.objective_type = "championships";
        s.target_count = std::max(1, static_cast<int>(col_i64(sg.st, c_target, 3)));
        s.reward_credits = col_i64(sg.st, c_cr, 25000);
        s.reward_xp = static_cast<int>(col_i64(sg.st, c_xp, 4000));
        cat.sponsorship_deals.push_back(std::move(s));
        ++seq;
      }
    }
  }

  // 8. BarnfindCars
  if (const std::string tbl = find_table("BarnfindCars"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, tbl));
    const int c_id = sel.pick({"Id", "BarnfindId", "OrderIndex"});
    const int c_car = sel.pick({"CarId", "DataCarId", "UnlockCarId"});
    const int c_media = sel.pick({"MediaName", "CarMediaName", "CarName"});
    const int c_dist = sel.pick({"RestoreDistance", "UnlockDistance"});
    const std::string sql = sel.build_select(tbl);
    StmtGuard sg;
    if (!sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      int idx = 0;
      while (sqlite3_step(sg.st) == SQLITE_ROW) {
        Fh2BarnFindDef b;
        b.id = idx;
        b.key = "barnfind_" + std::to_string(idx + 1);
        b.car_id = col_i64(sg.st, c_car, 7000 + col_i64(sg.st, c_id, idx + 1));
        b.car_media = col_text(sg.st, c_media);
        if (b.car_media.empty()) b.car_media = "FH2_BarnCar_" + std::to_string(idx + 1);
        b.car_name = b.car_media;
        b.restore_distance_m = std::max(1500.0, col_f64(sg.st, c_dist, 8000.0));
        cat.barn_finds.push_back(std::move(b));
        ++idx;
      }
    }
  }

  // 9. CarChallenges (metadata table presence check)
  (void)find_table("CarChallenges");
}

}  // namespace

bool parse_fh2_airborne_challenges_xml(std::string_view xml, std::vector<Fh2ShowcaseSpec>& out, std::string* error) {
  out.clear();
  if (xml.empty()) {
    if (error) *error = "airborne_challenges.xml: empty XML";
    return false;
  }

  audio::XmlNode root;
  if (audio::parse_xml(xml, root, nullptr)) {
    collect_airborne_events_recursive(root, out);
  }

  // Fallback tag scan for rootless or partial XML snippets.
  if (out.empty()) {
    const auto tags = scan_xml_tags(xml);
    bool in_ev = false;
    Fh2ShowcaseSpec cur{};
    auto flush = [&]() {
      if (!in_ev) return;
      if (cur.event_id > 0 || !cur.pgeo_stem.empty()) {
        if (cur.in_race_anim_cross_finish_time > cur.in_race_anim_cross_start_time) {
          cur.duration_s = cur.in_race_anim_cross_finish_time - cur.in_race_anim_cross_start_time;
        } else if (cur.timing_checkpoints.size() >= 2u &&
                   cur.timing_checkpoints.back().time_s > cur.timing_checkpoints.front().time_s) {
          cur.duration_s = cur.timing_checkpoints.back().time_s - cur.timing_checkpoints.front().time_s;
        } else {
          cur.duration_s = 50.0;
        }
        apply_showcase_canonical_metadata(cur);
        out.push_back(std::move(cur));
      }
      in_ev = false;
      cur = Fh2ShowcaseSpec{};
    };
    for (const auto& t : tags) {
      if (t.name == "challengeevent") {
        flush();
        in_ev = true;
        cur = Fh2ShowcaseSpec{};
        cur.event_id = static_cast<int>(t.attr_i64({"eventid"}, 0));
        cur.ref_name = t.attr({"refname"});
      } else if (!in_ev) {
        continue;
      } else if (t.name == "names") {
        cur.pgeo_stem = t.attr({"objectfilename"}, cur.pgeo_stem);
        cur.anim_in_race = t.attr({"anim_in_race"}, cur.anim_in_race);
      } else if (t.name == "opponent") {
        cur.pilot_name_ids = t.attr({"locstringpilotname"}, cur.pilot_name_ids);
        cur.vehicle_name_ids = t.attr({"locstringairvehname"}, cur.vehicle_name_ids);
      } else if (t.name == "timing") {
        cur.in_race_anim_cross_start_time =
            t.attr_f64({"in_race_anim_cross_start_time"}, cur.in_race_anim_cross_start_time);
        cur.in_race_anim_cross_finish_time =
            t.attr_f64({"in_race_anim_cross_finish_time"}, cur.in_race_anim_cross_finish_time);
      } else if (t.name == "checkpoint") {
        Fh2ShowcaseTimingCheckpoint cp{};
        cp.time_s = t.attr_f64({"time"}, 0.0);
        cp.spline_dist_to_next = t.attr_f64({"splinedisttonext"}, 0.0);
        cp.additional_rb_offset = t.attr_f64({"additionalrubberbandoffset"}, 0.0);
        cur.timing_checkpoints.push_back(cp);
      }
    }
    flush();
  }

  if (out.empty()) {
    if (error) *error = "airborne_challenges.xml: no ChallengeEvent entries found";
    return false;
  }
  return true;
}

bool Fh2Catalog::load_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string* error) {
  *this = Fh2Catalog{};
  std::unordered_map<int, Fh2EventTriggerDef> db_events;

  // 1. Load gamedb.slt if available in VFS.
  static constexpr std::array<std::string_view, 4> kDbPaths = {
      "media/db/gamedb.slt",
      "db/gamedb.slt",
      "media/gamedb.slt",
      "gamedb.slt",
  };
  for (std::string_view p : kDbPaths) {
    std::vector<uint8_t> db_bytes;
    if (vfs.read_file(p, db_bytes) && !db_bytes.empty()) {
      SqliteGuard guard;
      if (sqlite3_open_v2(":memory:", &guard.db, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK &&
          deserialize_db(guard.db, db_bytes, error)) {
        stats.used_db = true;
        load_sqlite_tables(guard.db, *this, db_events);
      }
      break;
    }
  }

  // 2. Load retail media/tracks/anthem/ribbon_00/gameobjs.xml if present in VFS.
  std::string gameobjs_xml;
  std::vector<Fh2GameObjPlacement> all_game_objs;
  for (std::string_view p : {"media/tracks/anthem/ribbon_00/gameobjs.xml", "tracks/anthem/ribbon_00/gameobjs.xml"}) {
    std::vector<uint8_t> gameobjs_bytes;
    if (vfs.read_file(p, gameobjs_bytes) && !gameobjs_bytes.empty()) {
      gameobjs_xml.assign(gameobjs_bytes.begin(), gameobjs_bytes.end());
      if (parse_gameobjs_xml(gameobjs_xml, all_game_objs, game_objects)) {
        stats.used_gameobjs_xml = true;
        stats.gameobjs_parsed = all_game_objs.size();
        ++stats.xml_files_loaded;
        stats.loaded_xmls.emplace_back(p);

        extract_bonus_boards_from_gameobjs(all_game_objs, bonus_boards);
        stats.boards_from_gameobjs = bonus_boards.size();
        extract_speed_activities_from_gameobjs(all_game_objs, speed_activities, stats.traps_from_gameobjs,
                                               stats.zones_from_gameobjs);
      }
      break;
    }
  }

  // 3. Load retail ribbon_00 Bucket_Challenges_StartEnd_Locations.xml and media/gamemodes.zip XMLs.
  std::unordered_map<int, bool> bucket_has_start;
  std::unordered_map<int, bool> bucket_has_end;
  for (std::string_view p : {"media/tracks/anthem/ribbon_00/bucket_challenges_startend_locations.xml",
                             "tracks/anthem/ribbon_00/bucket_challenges_startend_locations.xml"}) {
    std::vector<uint8_t> bl_bytes;
    if (vfs.read_file(p, bl_bytes) && !bl_bytes.empty()) {
      std::string bl_xml(bl_bytes.begin(), bl_bytes.end());
      parse_bucket_xml(bl_xml, bucket_lists, stats.bucket_transforms_parsed, bucket_has_start, bucket_has_end);
      ++stats.xml_files_loaded;
      stats.loaded_xmls.emplace_back(p);
      break;
    }
  }

  shift::vfs::StreamingZipArchive gm_zip;
  const bool has_gm_zip =
      gm_zip.open(vfs, "media/gamemodes.zip", nullptr) || gm_zip.open(vfs, "gamemodes.zip", nullptr);
  if (has_gm_zip) stats.used_gamemodes_zip = true;
  const shift::vfs::StreamingZipArchive* gm_ptr = has_gm_zip ? &gm_zip : nullptr;

  auto load_gm_xml = [&](std::string_view basename) -> std::string {
    std::string matched;
    std::string text = read_xml_from_zip_or_vfs(vfs, gm_ptr, basename, "media/gamemodes", &matched);
    if (!text.empty()) {
      ++stats.xml_files_loaded;
      stats.loaded_xmls.push_back(matched);
    }
    return text;
  };

  if (const std::string xml = load_gm_xml("Anthem_DestinationAreas.xml"); !xml.empty()) {
    parse_destination_xml(xml, game_objects, hubs, festival_hub_triggers);
  }
  if (const std::string xml = load_gm_xml("Anthem_DestinationHUB.xml"); !xml.empty()) {
    parse_destination_xml(xml, game_objects, hubs, festival_hub_triggers);
  }
  if (!all_game_objs.empty()) {
    extract_event_triggers_from_gameobjs(all_game_objs, db_events, hubs, event_triggers);
  }
  if (const std::string xml = load_gm_xml("Bucket_Challenges_StartEnd_Locations.xml"); !xml.empty()) {
    parse_bucket_xml(xml, bucket_lists, stats.bucket_transforms_parsed, bucket_has_start, bucket_has_end);
  }
  if (const std::string xml = load_gm_xml("bucketlist_activations.xml"); !xml.empty()) {
    parse_bucket_xml(xml, bucket_lists, stats.bucket_transforms_parsed, bucket_has_start, bucket_has_end);
  }
  if (!all_game_objs.empty()) {
    apply_gameobjs_bucket_markers(all_game_objs, bucket_lists, stats.bucket_transforms_parsed, bucket_has_start,
                                  bucket_has_end);
  }

  if (const std::string xml = load_gm_xml("barnfinds.xml"); !xml.empty()) {
    parse_barnfinds_xml(xml, game_objects, barn_finds);
  }
  if (!all_game_objs.empty()) {
    apply_gameobjs_barn_finds(all_game_objs, barn_finds, stats.barns_from_gameobjs);
  }
  if (const std::string xml = load_gm_xml("named_transforms.xml"); !xml.empty()) {
    (void)freeroam::club::parse_named_transforms(xml, named_locations, nullptr);
  }

  const std::string speed_cam_xml = load_gm_xml("speed_camera.xml");
  const std::string avg_speed_xml = load_gm_xml("average_speed.xml");
  if (!speed_cam_xml.empty() || !avg_speed_xml.empty()) {
    if (speed_activities.traps.empty() && speed_activities.zones.empty() && !gameobjs_xml.empty()) {
      (void)freeroam::parse_speed_activities(speed_cam_xml, avg_speed_xml, gameobjs_xml, speed_activities, nullptr);
    }
    parse_fallback_speed_xml(speed_cam_xml, avg_speed_xml, speed_activities);
  }

  // 4. Load retail media/tracks/anthem/airborne_challenges.xml (6 Showcases).
  for (std::string_view p : {"media/tracks/anthem/airborne_challenges.xml", "tracks/anthem/airborne_challenges.xml"}) {
    std::vector<uint8_t> ac_bytes;
    if (vfs.read_file(p, ac_bytes) && !ac_bytes.empty()) {
      std::string ac_xml(ac_bytes.begin(), ac_bytes.end());
      if (parse_fh2_airborne_challenges_xml(ac_xml, showcases, nullptr)) {
        stats.used_airborne_challenges_xml = true;
        ++stats.xml_files_loaded;
        stats.loaded_xmls.emplace_back(p);
      }
      break;
    }
  }

  // 5. Load media/carchallenges.zip (or loose media/carchallenges/).
  shift::vfs::StreamingZipArchive cc_zip;
  const bool has_cc_zip =
      cc_zip.open(vfs, "media/carchallenges.zip", nullptr) || cc_zip.open(vfs, "carchallenges.zip", nullptr);
  if (has_cc_zip) {
    stats.used_carchallenges_zip = true;
    int64_t next_car_id = 1;
    for (const std::string& member : cc_zip.list_members_with_suffix(".xml")) {
      std::vector<uint8_t> bytes;
      if (!cc_zip.read_member(member, bytes) || bytes.empty()) continue;
      std::string xml(bytes.begin(), bytes.end());
      std::vector<freeroam::club::Challenge> parsed;
      if (freeroam::club::parse_challenges(xml, parsed, nullptr) && !parsed.empty()) {
        Fh2CarChallengeEntry entry;
        entry.xml_member = member;
        // Extract car id or media stem from filename like carchallenges_123.xml or carchallenges_lam_huracan_14.xml
        std::string stem = member;
        if (const size_t slash = stem.find_last_of("/\\"); slash != std::string::npos) {
          stem = stem.substr(slash + 1);
        }
        if (stem.size() > 4) stem.resize(stem.size() - 4);
        const std::string low_stem = lower_ascii(stem);
        std::string suffix = stem;
        if (low_stem.rfind("carchallenges_", 0) == 0) {
          suffix = stem.substr(14);
        }
        char* end = nullptr;
        const long long id_val = std::strtoll(suffix.c_str(), &end, 10);
        if (end != suffix.c_str() && *end == '\0' && id_val > 0) {
          entry.car_id = static_cast<int64_t>(id_val);
          entry.car_media = "car_" + suffix;
        } else {
          entry.car_id = next_car_id++;
          entry.car_media = suffix;
        }
        entry.challenges = std::move(parsed);
        car_challenges.push_back(std::move(entry));
        ++stats.xml_files_loaded;
        stats.loaded_xmls.push_back(member);
      }
    }
  } else {
    int64_t next_car_id = 1;
    for (const std::string& vpath : vfs.list_files("media/carchallenges")) {
      if (vpath.size() < 4 || lower_ascii(vpath.substr(vpath.size() - 4)) != ".xml") continue;
      std::vector<uint8_t> bytes;
      if (!vfs.read_file(vpath, bytes) || bytes.empty()) continue;
      std::string xml(bytes.begin(), bytes.end());
      std::vector<freeroam::club::Challenge> parsed;
      if (freeroam::club::parse_challenges(xml, parsed, nullptr) && !parsed.empty()) {
        Fh2CarChallengeEntry entry;
        entry.car_id = next_car_id++;
        entry.car_media = vpath;
        entry.xml_member = vpath;
        entry.challenges = std::move(parsed);
        car_challenges.push_back(std::move(entry));
        ++stats.xml_files_loaded;
        stats.loaded_xmls.push_back(vpath);
      }
    }
  }

  populate_canonical_fallbacks();
  return true;
}

Fh2Catalog Fh2Catalog::make_canonical_fallback() {
  Fh2Catalog cat;
  cat.populate_canonical_fallbacks();
  return cat;
}

void Fh2Catalog::populate_canonical_fallbacks() {
  struct CanonicalHub {
    int64_t id;
    const char* key;
    const char* name;
    std::array<double, 3> pos;
    bool central;
  };
  static constexpr std::array<CanonicalHub, 6> kCanonicalHubs{{
      {1, "nice", "Nice", {-345.25, 5.11, -5812.53}, true},
      {2, "sisteron", "Sisteron", {-4254.51, 67.83, -1727.37}, false},
      {3, "montellino", "Montellino", {8887.91, 156.20, -2859.76}, false},
      {4, "castelletto", "Castelletto", {9544.5, 3.8, -7944.3}, false},
      {5, "san_giovanni", "San Giovanni", {5221.8, 181.5, -3423.0}, false},
      {6, "saint_martin", "Saint-Martin", {1965.0, 146.0, -3075.0}, false},
  }};
  if (!stats.used_db || !stats.used_gameobjs_xml || hubs.empty()) {
    for (const auto& ch : kCanonicalHubs) {
      Fh2DestinationHub* existing = nullptr;
      for (auto& h : hubs)
        if (h.key == ch.key) {
          existing = &h;
          break;
        }
      if (existing) {
        if (std::hypot(existing->position[0], existing->position[2]) < 1.0) existing->position = ch.pos;
      } else {
        hubs.push_back(Fh2DestinationHub{ch.id, ch.key, ch.name, ch.pos, 140.0, 25.0, 50.0, ch.central, ch.id});
      }
    }
  }
  if (festival_hub_triggers.empty()) {
    festival_hub_triggers.push_back(
        Fh2DestinationHub{0, "festival", "Horizon Festival", kFestivalHubAnchor, 350.0, 25.0, 50.0, true, 0});
  }
  if (road_trips.empty()) {
    for (size_t i = 0; i < hubs.size(); ++i)
      road_trips.push_back({hubs[i].id, "Road Trip to " + hubs[i].display_name, hubs[i].id, int(i), hubs[i].id});
  }
  if (car_buckets.empty()) {
    auto add_b = [&](int64_t id, const char* name, int lo, int hi, auto setup) {
      Fh2CarBucketDef b{id, name, {}, {}, lo, hi, -1};
      setup(b.restrictions);
      car_buckets.push_back(std::move(b));
    };
    add_b(1, "Modern Supercars", 700, 999, [](auto& r) { r.year_min = 2010u; });
    add_b(2, "Retro Hot Hatch", 300, 700, [](auto& r) { r.year_min = 1980u, r.year_max = 1999u; });
    add_b(3, "Classic Rally", 500, 800, [](auto& r) { r.drive_type = shift::data::kDriveAwd; });
    add_b(4, "Hypercars", 850, 999, [](auto& r) { r.value_min = 500000u; });
    add_b(5, "Anything Goes", 100, 999, [](auto&) {});
  }

  if (championships.empty()) {
    static constexpr std::array<const char*, 4> kTypes = {"Circuit", "Sprint", "CrossCountry", "Street"};
    for (size_t i = 0; i < hubs.size(); ++i) {
      Fh2ChampionshipDef ch{int64_t(i + 1),
                            hubs[i].id,
                            car_buckets[i % car_buckets.size()].id,
                            hubs[i].display_name + " Championship",
                            false,
                            {},
                            45000,
                            8000};
      for (int s = 0; s < 4; ++s) {
        const auto& p = hubs[i].position;
        const std::vector<std::array<double, 3>> wps{
            p, {p[0] + 400.0 * (s + 1), p[1], p[2] + 250.0}, {p[0] + 800.0 * (s + 1), p[1], p[2] - 150.0}};
        const std::string nm = hubs[i].display_name + " " + kTypes[size_t(s)] + " #" + std::to_string(s + 1);
        ch.stages.push_back({ch.id * 100 + s + 1, ch.id, s, nm, kTypes[size_t(s)], (s == 0) ? 3 : 1,
                             int(ch.id * 100 + s + 1), "", wps, 15000, 2500});
      }
      championships.push_back(std::move(ch));
    }
  }
  bool has_finale = false;
  for (auto& ch : championships) {
    if (ch.is_finale) has_finale = true;
    const auto* hub = find_hub_by_id(ch.hub_id);
    const auto anchor = hub ? hub->position : (hubs.empty() ? kFestivalHubAnchor : hubs.front().position);
    while (ch.stages.size() < 4 && !ch.is_finale) {
      const int idx = int(ch.stages.size());
      const std::vector<std::array<double, 3>> wps{
          anchor, {anchor[0] + 600.0, anchor[1], anchor[2]}, {anchor[0] + 1200.0, anchor[1], anchor[2] + 400.0}};
      ch.stages.push_back({ch.id * 100 + idx + 1, ch.id, idx, ch.name + " Stage " + std::to_string(idx + 1),
                           (idx == 0) ? "Circuit" : (idx == 2 ? "CrossCountry" : "Sprint"), (idx == 0) ? 3 : 1, 0, "",
                           wps, 15000, 2500});
    }
  }
  if (!has_finale && !hubs.empty()) {
    std::vector<std::array<double, 3>> fwp;
    for (const auto& h : hubs) fwp.push_back(h.position);
    Fh2ChampionshipDef fin{999,  hubs.front().id, car_buckets.back().id, "Horizon Europe Finale", true, {}, 250000,
                           30000};
    fin.stages.push_back({99901, 999, 0, "The Horizon Finale", "Sprint", 1, 0, "", std::move(fwp), 100000, 15000});
    championships.push_back(std::move(fin));
  }

  if (perks.size() < 25) {
    struct PerkTpl {
      const char* key;
      const char* name;
      const char* desc;
      int cost;
      Fh2PerkEffect effect;
      double val;
      bool starter;
    };
    static constexpr std::array<PerkTpl, 25> kGrid{{
        {"road_warrior", "Road Warrior", "10% bonus XP in road trips.", 3, Fh2PerkEffect::kXpBonus, 0.10, false},
        {"fast_travel_anywhere", "Fast Travel Anywhere", "Fast travel to any road on the map.", 5,
         Fh2PerkEffect::kFastTravelAnywhere, 1.0, false},
        {"skill_master", "Skill Master", "Increases max skill chain multiplier by +1x.", 5,
         Fh2PerkEffect::kSkillMultiplierCap, 1.0, false},
        {"high_roller", "High Roller", "10% bonus credits from races.", 4, Fh2PerkEffect::kCreditsBonus, 0.10, false},
        {"dealership_vip", "Dealership VIP", "10% discount on all Autoshow cars.", 4, Fh2PerkEffect::kAutoshowDiscount,
         10.0, false},
        {"crowd_pleaser", "Crowd Pleaser", "5% bonus XP from events.", 2, Fh2PerkEffect::kXpBonus, 0.05, false},
        {"skill_surge", "Skill Surge", "Builds skill chain multiplier faster.", 2, Fh2PerkEffect::kSkillChainSpeed,
         0.25, false},
        {"car_meet_regular", "Car Meet Regular", "Unlocks Car Meet Showdown bonuses.", 2, Fh2PerkEffect::kCarMeetBonus,
         1.0, false},
        {"mechanic_friend", "Mechanic's Friend", "10% discount on performance upgrades.", 3,
         Fh2PerkEffect::kUpgradeDiscount, 10.0, false},
        {"podium_bonus", "Podium Bonus", "5% extra event credits.", 3, Fh2PerkEffect::kCreditsBonus, 0.05, false},
        {"drift_legend", "Drift Legend", "Boosts drift skill XP.", 2, Fh2PerkEffect::kXpBonus, 0.05, false},
        {"chain_starter", "Chain Starter", "Faster chain start.", 1, Fh2PerkEffect::kSkillChainSpeed, 0.15, false},
        {"horizon_welcome", "Horizon Welcome", "Festival starter perk at center of grid.", 1, Fh2PerkEffect::kNone, 0.0,
         true},
        {"h2h_hustler", "Head-to-Head Hustler", "5% extra credits from challenges.", 1, Fh2PerkEffect::kCreditsBonus,
         0.05, false},
        {"bargain_hunter", "Bargain Hunter", "5% additional Autoshow discount.", 3, Fh2PerkEffect::kAutoshowDiscount,
         5.0, false},
        {"clean_racer", "Clean Racer", "5% extra XP for clean racing.", 2, Fh2PerkEffect::kXpBonus, 0.05, false},
        {"wrecking_ball", "Wrecking Ball", "Extra skill chain pace.", 2, Fh2PerkEffect::kSkillChainSpeed, 0.15, false},
        {"tuner_discount", "Tuner Discount", "5% additional upgrade discount.", 2, Fh2PerkEffect::kUpgradeDiscount, 5.0,
         false},
        {"showman", "Showman", "Extra XP from stunts.", 2, Fh2PerkEffect::kXpBonus, 0.05, false},
        {"sponsor_favorite", "Sponsor Favorite", "5% extra credit payouts.", 3, Fh2PerkEffect::kCreditsBonus, 0.05,
         false},
        {"endurance_driver", "Endurance Driver", "5% bonus XP.", 3, Fh2PerkEffect::kXpBonus, 0.05, false},
        {"air_time", "Air Time", "Extra skill pace on jumps.", 3, Fh2PerkEffect::kSkillChainSpeed, 0.15, false},
        {"multiplier_pro", "Multiplier Pro", "+1x extra skill multiplier cap.", 5, Fh2PerkEffect::kSkillMultiplierCap,
         1.0, false},
        {"collector_bonus", "Collector Bonus", "5% extra credits.", 4, Fh2PerkEffect::kCreditsBonus, 0.05, false},
        {"festival_icon", "Festival Icon", "10% bonus XP across Horizon Europe.", 5, Fh2PerkEffect::kXpBonus, 0.10,
         false},
    }};
    for (int i = int(perks.size()); i < 25; ++i) {
      const auto& t = kGrid[size_t(i)];
      perks.push_back({i, i / 5, i % 5, t.key, t.name, t.desc, t.cost, t.starter, t.effect, t.val});
    }
  }
  bool any_default = false;
  for (const auto& p : perks)
    if (p.unlocked_by_default) any_default = true;
  if (!any_default && perks.size() > 12) perks[12].unlocked_by_default = true;

  if (wristbands.empty()) {
    wristbands = {{0, "Yellow Wristband", 1, 0, 0},       {1, "Green Wristband", 5, 60000, 1},
                  {2, "Blue Wristband", 12, 165000, 2},   {3, "Pink Wristband", 20, 285000, 3},
                  {4, "Purple Wristband", 30, 435000, 4}, {5, "Orange Wristband", 45, 660000, 5},
                  {6, "Gold Wristband", 60, 885000, 6}};
  }
  if (sponsorship_deals.empty()) {
    sponsorship_deals = {{1, "Riviera Touring Co.", "championships", 1, 25000, 4000},
                         {2, "Alpine Skill Syndicate", "skills", 5, 20000, 3500},
                         {3, "Mediterranean Bucket Club", "bucket_lists", 3, 30000, 5000},
                         {4, "Autostrada Speed Works", "h2h", 2, 22000, 3000},
                         {5, "Horizon Board Hunters", "boards", 10, 18000, 2500}};
  }
  if (!stats.used_gameobjs_xml || bucket_lists.empty()) {
    for (int id = 1; id <= 30; ++id) {
      if (find_bucket_list(id)) continue;
      Fh2BucketListDef& b = ensure_bucket_entry(bucket_lists, id);
      const auto& hub = hubs[size_t((id - 1) % hubs.size())];
      b.start_pos = {hub.position[0] + double(id * 45), hub.position[1], hub.position[2] - double(id * 20)};
      b.end_pos = {b.start_pos[0] + 850.0, b.start_pos[1], b.start_pos[2] + 350.0};
    }
  }
  std::sort(bucket_lists.begin(), bucket_lists.end(),
            [](const Fh2BucketListDef& a, const Fh2BucketListDef& b) { return a.id < b.id; });

  if (bonus_boards.empty()) {
    const auto nice_origin =
        find_hub_by_key("nice") ? find_hub_by_key("nice")->position : std::array<double, 3>{-345.25, 5.11, -5812.53};
    for (int id = 0; id < 150; ++id) {
      const bool is_ft = (id >= 100);
      const std::string key = is_ft     ? ("discount_board_fast_travel_" + std::to_string(id - 99))
                              : id < 50 ? ("discount_board_credits_a_" + std::to_string(id + 1))
                              : id < 85 ? ("discount_board_credits_b_" + std::to_string(id - 49))
                                        : ("discount_board_credits_c_" + std::to_string(id - 84));
      const int xp = is_ft ? 0 : (id < 50 ? 5000 : (id < 85 ? 10000 : 20000));
      const double a = double(id) * 0.42, r = 250.0 + double(id) * 18.0;
      const std::array<double, 3> pos{nice_origin[0] + std::cos(a) * r, nice_origin[1],
                                      nice_origin[2] + std::sin(a) * r};
      bonus_boards.push_back({id, key, is_ft ? Fh2BonusBoardKind::kFastTravel : Fh2BonusBoardKind::kXp, xp, pos, 0.0});
    }
  }
  for (int i = int(barn_finds.size()); i < 10; ++i) {
    const auto& hub = hubs[size_t(i % hubs.size())];
    const std::array<double, 3> bp{hub.position[0] - 220.0 - i * 35.0, hub.position[1],
                                   hub.position[2] + 180.0 + i * 25.0};
    const std::array<double, 3> sc{bp[0] + 45.0, bp[1], bp[2] - 35.0};
    const char* car = kFallbackBarnCars[size_t(i)];
    barn_finds.push_back({i, "barnfind_" + std::to_string(i + 1), 7001 + i, car, car, bp, 0.0, sc, 250.0, 18.0,
                          6000.0 + i * 500.0, double(i) * 4000.0});
  }
  auto mk_gate = [](double x, double y, double z, double dx) {
    return freeroam::SpeedGate{{x - dx, y, z}, {x + dx, y, z}, {x, y, z}, 20.0};
  };
  if (speed_activities.traps.empty()) {
    for (size_t i = 0; i < hubs.size(); ++i) {
      const auto& p = hubs[i].position;
      speed_activities.traps.push_back({"anthem_trap_" + std::to_string(i + 1), hubs[i].display_name + " Speed Trap",
                                        201 + int(i), 30.0, mk_gate(p[0] + 100.0, p[1], p[2], 10.0)});
    }
  }
  if (speed_activities.zones.empty()) {
    for (size_t i = 0; i < 3 && i < hubs.size(); ++i) {
      const auto& p = hubs[i].position;
      speed_activities.zones.push_back({"anthem_zone_" + std::to_string(i + 1),
                                        hubs[i].display_name + " Speed Zone",
                                        101 + int(i),
                                        30.0,
                                        mk_gate(p[0], p[1], p[2] + 120.0, 10.0),
                                        mk_gate(p[0], p[1], p[2] + 520.0, 10.0),
                                        {p[0], p[1], p[2] + 320.0},
                                        400.0});
    }
  }
  if (showcases.empty()) {
    struct CSc {
      int eid;
      const char *slug, *title, *rival, *hub, *pgeo;
      double dur;
    };
    static constexpr std::array<CSc, 6> kSc{{
        {92, "train", "Horizon Express Showcase", "Horizon Express", "Castelletto", "Anim_WBTrain", 52.0},
        {210, "jets", "Red Arrows Showcase", "Red Arrows Jet Team", "Nice", "Red_Arrows", 46.0},
        {544, "helicopter", "Attack Helicopter Showcase", "Attack Helicopter", "Sisteron",
         "ANIM_Attack_Helicopter_Showcase", 50.0},
        {560, "cargo_plane", "Cargo Plane Showcase", "Cargo Plane", "Montellino", "Anim_Cargo_Plane_Showcase", 54.0},
        {561, "crop_duster", "Crop Duster Showcase", "Crop Duster", "San Giovanni", "ANIM_Crop_Duster_Showcase", 48.0},
        {562, "balloon", "Hot Air Balloon Showcase", "Hot Air Balloon", "Saint-Martin",
         "ANIM_Showcase_Event_Balloon_Race", 60.0},
    }};
    for (const auto& c : kSc)
      showcases.push_back({c.eid, c.slug, c.title, c.rival, c.hub, {}, c.pgeo, {}, {}, {}, 0.0, c.dur, c.dur, {}});
  }
  bool has_e443 = false;
  for (auto& et : event_triggers) {
    if (et.event_id == 443) has_e443 = true;
    if (et.hub_key.empty() && !hubs.empty()) {
      double best_d = 1e30;
      for (const auto& h : hubs) {
        if (const double d = std::hypot(et.position[0] - h.position[0], et.position[2] - h.position[2]); d < best_d) {
          best_d = d;
          et.hub_key = h.key;
        }
      }
    }
  }
  if (!has_e443)
    event_triggers.push_back(
        {443, "e443", "sisteron", "Citadel Circuit", 411, 3, 2, 48000.0, {-4155.52, 67.83, -1741.41}, 12.0});
}

namespace {
const Fh2Catalog* g_active_fh2_catalog = nullptr;
template <typename T, typename Pred>
const T* find_in(const std::vector<T>& v, Pred&& pred) {
  for (const auto& x : v)
    if (pred(x)) return &x;
  return nullptr;
}
}  // namespace

void Fh2Catalog::set_active_catalog(const Fh2Catalog* cat) {
  g_active_fh2_catalog = cat;
}
const Fh2Catalog* Fh2Catalog::active_catalog() {
  return g_active_fh2_catalog;
}
const Fh2Catalog& Fh2Catalog::active_or_canonical() {
  if (g_active_fh2_catalog) return *g_active_fh2_catalog;
  static const Fh2Catalog kCanon = make_canonical_fallback();
  return kCanon;
}
const Fh2DestinationHub* Fh2Catalog::find_hub_by_id(int64_t id) const {
  return find_in(hubs, [id](const auto& h) { return h.id == id; });
}
const Fh2DestinationHub* Fh2Catalog::find_hub_by_key(std::string_view key) const {
  const std::string k = normalize_hub_alias(key);
  return find_in(hubs, [&k](const auto& h) { return h.key == k; });
}
const Fh2DestinationHub* Fh2Catalog::find_nearby_hub_trigger(double x, double z, double speed_mph) const {
  const Fh2DestinationHub* best = nullptr;
  double best_d = 1e18;
  auto check = [&](const std::vector<Fh2DestinationHub>& list) {
    for (const auto& h : list) {
      if (h.hub_trigger_radius_m <= 0.0 || speed_mph > h.hub_trigger_max_mph) continue;
      if (const double d = std::hypot(x - h.position[0], z - h.position[2]); d <= h.hub_trigger_radius_m && d < best_d)
        best_d = d, best = &h;
    }
  };
  check(festival_hub_triggers), check(hubs);
  return best;
}
const Fh2EventTriggerDef* Fh2Catalog::find_nearby_event_trigger(double px, double pz) const {
  const Fh2EventTriggerDef* best = nullptr;
  double best_d = 1e18;
  for (const auto& et : event_triggers) {
    if (et.radius_m <= 0.0) continue;
    if (const double d = std::hypot(px - et.position[0], pz - et.position[2]); d <= et.radius_m && d < best_d)
      best_d = d, best = &et;
  }
  return best;
}
const Fh2GameObjPlacement* Fh2Catalog::find_game_obj(std::string_view gameplay_id) const {
  const auto it = game_objects.find(lower_ascii(gameplay_id));
  return it != game_objects.end() ? &it->second : nullptr;
}
const Fh2CarBucketDef* Fh2Catalog::find_bucket(int64_t id) const {
  return find_in(car_buckets, [id](const auto& b) { return b.id == id; });
}
const Fh2ChampionshipDef* Fh2Catalog::find_championship(int64_t id) const {
  return find_in(championships, [id](const auto& c) { return c.id == id; });
}
const Fh2BucketListDef* Fh2Catalog::find_bucket_list(int id) const {
  return find_in(bucket_lists, [id](const auto& b) { return b.id == id; });
}
const Fh2BarnFindDef* Fh2Catalog::find_barn_find(int id) const {
  return find_in(barn_finds, [id](const auto& b) { return b.id == id; });
}
const Fh2PerkDef* Fh2Catalog::find_perk(int id) const {
  return find_in(perks, [id](const auto& p) { return p.id == id; });
}
const Fh2ShowcaseSpec* Fh2Catalog::find_showcase_by_event_id(int event_id) const {
  return find_in(showcases, [event_id](const auto& s) { return s.event_id == event_id; });
}

}  // namespace shift::games::fh2
