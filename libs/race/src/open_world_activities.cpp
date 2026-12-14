#include "race/open_world_activities.h"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "audio/xml.h"
#include "shift/core/string_utils.h"

namespace race {
namespace {

using shift::core::iequals_ascii;
using shift::core::lower_ascii;

struct StmtGuard {
  sqlite3_stmt* st = nullptr;
  ~StmtGuard() {
    if (st) sqlite3_finalize(st);
  }
};

std::string col_text(sqlite3_stmt* st, int col) {
  if (col < 0) return {};
  const auto* txt = sqlite3_column_text(st, col);
  return txt ? std::string(reinterpret_cast<const char*>(txt)) : std::string{};
}

int64_t col_i64(sqlite3_stmt* st, int col, int64_t def = 0) {
  if (col < 0 || sqlite3_column_type(st, col) == SQLITE_NULL) return def;
  return sqlite3_column_int64(st, col);
}

double col_f64(sqlite3_stmt* st, int col, double def = 0.0) {
  if (col < 0 || sqlite3_column_type(st, col) == SQLITE_NULL) return def;
  return sqlite3_column_double(st, col);
}

std::string sanitize_key(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    const unsigned char uc = static_cast<unsigned char>(c);
    if (std::isalnum(uc)) {
      out.push_back(static_cast<char>(std::tolower(uc)));
    } else if (c == '_' || c == '-' || c == ' ') {
      if (out.empty() || out.back() != '_') out.push_back('_');
    }
  }
  while (!out.empty() && out.back() == '_') out.pop_back();
  return out;
}

int parse_trailing_int(std::string_view s) {
  size_t end = s.size();
  while (end > 0 && !std::isdigit(static_cast<unsigned char>(s[end - 1]))) --end;
  size_t start = end;
  while (start > 0 && std::isdigit(static_cast<unsigned char>(s[start - 1]))) --start;
  if (start == end) return 0;
  int val = 0;
  const auto [ptr, ec] = std::from_chars(s.data() + start, s.data() + end, val);
  return (ec == std::errc{} && ptr == s.data() + end) ? val : 0;
}

std::string normalize_vpath(std::string_view raw) {
  std::string s(raw);
  if (s.size() >= 6 && iequals_ascii(std::string_view(s).substr(0, 6), "game:\\")) s.erase(0, 6);
  for (char& c : s) {
    if (c == '\\') c = '/';
  }
  return s;
}

std::string find_movie_filename(const audio::XmlNode& node) {
  if (iequals_ascii(node.name, "Behaviour") && iequals_ascii(node.attr("id"), "CShowMovieScreen")) {
    const std::string fn = node.attr("filename");
    if (!fn.empty()) return normalize_vpath(fn);
  }
  for (const auto& ch : node.children) {
    if (const std::string found = find_movie_filename(ch); !found.empty()) return found;
  }
  return {};
}

const audio::XmlNode* find_descendant(const audio::XmlNode& node, std::string_view tag_name) {
  for (const auto& ch : node.children) {
    if (iequals_ascii(ch.name, tag_name)) return &ch;
    if (const auto* nested = find_descendant(ch, tag_name)) return nested;
  }
  return nullptr;
}

std::string resolve_car_media(int64_t car_id, const std::map<int64_t, std::string>& car_media_by_id,
                              std::string_view fallback) {
  if (const auto it = car_media_by_id.find(car_id); it != car_media_by_id.end() && !it->second.empty()) {
    return it->second;
  }
  return std::string(fallback);
}

BucketListObjective classify_skill_mastery(int skill_type) {
  switch (skill_type) {
    case 2:
    case 11:
      return BucketListObjective::kDrift;
    case 3:
    case 8:
      return BucketListObjective::kNearMiss;
    default:
      return BucketListObjective::kSkillScore;
  }
}

void resolve_barn_position(const std::string& trig_obj, const std::string& closed_obj,
                           const std::map<std::string, NamedPlacement>& objects, std::array<double, 3>& pos,
                           double& yaw_rad, bool& has_pos) {
  if (!trig_obj.empty()) {
    if (const auto it = objects.find(trig_obj); it != objects.end()) {
      pos = it->second.position;
      yaw_rad = it->second.yaw_rad;
      has_pos = true;
      return;
    }
  }
  if (!closed_obj.empty()) {
    if (const auto it = objects.find(closed_obj); it != objects.end()) {
      pos = it->second.position;
      yaw_rad = it->second.yaw_rad;
      has_pos = true;
    }
  }
}

void collect_bucket_transforms_node(const audio::XmlNode& node, std::map<int, BucketListSlotTransform>& slots,
                                    size_t& count) {
  if (iequals_ascii(node.name, "NamedTransform")) {
    const std::string low = lower_ascii(node.attr("name"));
    const int slot = parse_bucket_slot_id(low);
    const auto* tr = node.child("Transform");
    if (slot > 0 && tr) {
      const std::array<double, 3> pos{tr->number("pos.x", 0.0), tr->number("pos.y", 0.0), tr->number("pos.z", 0.0)};
      const double fx = tr->number("facing.x", 0.0);
      const double fz = tr->number("facing.z", 0.0);
      const double yaw = (std::hypot(fx, fz) > 1e-6) ? std::atan2(fx, fz) : 0.0;
      const bool is_end = (low.find("end") != std::string::npos || low.find("dest") != std::string::npos ||
                           low.find("finish") != std::string::npos);
      auto& st = slots[slot];
      if (is_end) {
        if (!st.has_end || low.find("end1") != std::string::npos) {
          st.end_pos = pos;
          st.has_end = true;
        }
      } else if (!st.has_start || low.find("start1") != std::string::npos) {
        st.start_pos = pos;
        st.start_yaw_rad = yaw;
        st.has_start = true;
      }
      ++count;
    }
    return;
  }
  for (const auto& ch : node.children) collect_bucket_transforms_node(ch, slots, count);
}

}  // namespace

bool parse_barn_find_tuning_xml(std::string_view xml, BarnFindTuning& out) {
  audio::XmlNode root;
  if (!audio::parse_xml(xml, root, nullptr)) return false;
  bool any = false;
  for (const auto& node : root.children) {
    if (!iequals_ascii(node.name, "Value")) continue;
    const std::string id = lower_ascii(node.attr("id"));
    if (id.rfind("activities/barnfinds/", 0) != 0) continue;
    const double val = node.number("value", -1.0);
    if (val < 0.0) continue;
    if (id == "activities/barnfinds/timebetweenticks") {
      out.time_between_ticks_s = val;
      any = true;
    } else if (id == "activities/barnfinds/mintimebeforespawn") {
      out.min_time_before_spawn_s = val;
      any = true;
    } else if (id == "activities/barnfinds/minspeedbeforespawn") {
      out.min_speed_before_spawn_mps = val;
      any = true;
    } else if (id == "activities/barnfinds/mindistancebeforenextspawn") {
      out.min_distance_before_next_spawn_m = val;
      any = true;
    } else if (id == "activities/barnfinds/timepromptonscreen") {
      out.time_prompt_on_screen_s = val;
      any = true;
    } else if (id == "activities/barnfinds/maxidletime") {
      out.max_idle_time_s = val;
      any = true;
    }
  }
  return any;
}

void load_car_media_map_sqlite(sqlite3* db, std::string_view car_table, std::map<int64_t, std::string>& out) {
  if (!db || car_table.empty()) return;
  StmtGuard sg;
  const std::string sql = "SELECT Id, MediaName FROM \"" + std::string(car_table) + "\"";
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) return;
  while (sqlite3_step(sg.st) == SQLITE_ROW) {
    const int64_t id = col_i64(sg.st, 0, 0);
    const std::string media = col_text(sg.st, 1);
    if (id > 0 && !media.empty()) out[id] = media;
  }
}

bool load_barn_find_cars_sqlite(sqlite3* db, std::string_view barn_table,
                                const std::map<int64_t, std::string>& car_media_by_id,
                                std::vector<BarnFindRecord>& out) {
  if (!db || barn_table.empty()) return false;
  std::vector<std::string> cols;
  {
    StmtGuard pragma;
    const std::string pq = "PRAGMA main.table_info(\"" + std::string(barn_table) + "\")";
    if (sqlite3_prepare_v2(db, pq.c_str(), -1, &pragma.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(pragma.st) == SQLITE_ROW) cols.push_back(col_text(pragma.st, 1));
    }
  }
  auto find_col = [&](std::initializer_list<const char*> names) -> std::string {
    for (const char* n : names) {
      for (const auto& c : cols) {
        if (iequals_ascii(c, n)) return c;
      }
    }
    return {};
  };
  const std::string c_id = find_col({"Id", "BarnfindId", "OrderIndex"});
  const std::string c_car = find_col({"Ordinal", "CarId", "DataCarId", "UnlockCarId"});
  const std::string c_media = find_col({"MediaName", "CarMediaName", "CarName"});
  const std::string c_dist = find_col({"RestoreDistance", "UnlockDistance"});
  if (c_car.empty() && c_id.empty()) return false;

  std::string sql = "SELECT ";
  int idx_id = -1, idx_car = -1, idx_media = -1, idx_dist = -1, cur = 0;
  auto add_col = [&](const std::string& name, int& slot) {
    if (name.empty()) return;
    if (cur > 0) sql += ", ";
    sql += "\"" + name + "\"";
    slot = cur++;
  };
  add_col(c_id, idx_id);
  add_col(c_car, idx_car);
  add_col(c_media, idx_media);
  add_col(c_dist, idx_dist);
  sql += " FROM \"" + std::string(barn_table) + "\"";

  StmtGuard sg;
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) return false;
  int idx = 0;
  while (sqlite3_step(sg.st) == SQLITE_ROW) {
    BarnFindRecord b{};
    b.id = idx;
    b.key = "barnfind_" + std::to_string(idx + 1);
    b.car_id = col_i64(sg.st, idx_car, 7000 + col_i64(sg.st, idx_id, idx + 1));
    b.car_media = col_text(sg.st, idx_media);
    if (b.car_media.empty()) {
      b.car_media = resolve_car_media(b.car_id, car_media_by_id, "BarnCar_" + std::to_string(b.car_id));
    }
    b.car_name = b.car_media;
    b.restore_distance_m = std::max(1500.0, col_f64(sg.st, idx_dist, 16093.44));
    b.unlock_distance_m = static_cast<double>(idx) * 4000.0;
    out.push_back(std::move(b));
    ++idx;
  }
  return idx > 0;
}

bool parse_barn_find_activities_xml(std::string_view xml, const std::map<std::string, NamedPlacement>& objects,
                                    const std::map<int64_t, std::string>& car_media_by_id,
                                    std::vector<BarnFindRecord>& barns) {
  audio::XmlNode root;
  if (!audio::parse_xml(xml, root, nullptr)) return false;

  constexpr double kMileMeters = 1609.344;
  std::vector<std::pair<int, int64_t>> retail_order;
  bool parsed_retail = false;

  for (const auto& act : root.children) {
    if (!iequals_ascii(act.name, "Activity")) continue;
    if (!iequals_ascii(act.attr("type"), "ActivityBarnFind")) continue;

    const auto* trigger = act.child("TriggerZone");
    const auto* hint = act.child("HintRegion");
    const auto* doors = act.child("DoorInfo");
    const auto* unlock_car = act.child("UnlockCar");
    const auto* dist_driven = act.child("DistanceDriven");
    if (!trigger && !doors && !unlock_car) continue;

    parsed_retail = true;
    const std::string raw_name = act.attr("name");
    const int seq_num = parse_trailing_int(raw_name);
    const std::string key =
        sanitize_key(raw_name.empty() ? ("barnfind_" + std::to_string(barns.size() + 1)) : raw_name);
    const std::string trig_obj = lower_ascii(trigger ? trigger->attr("object") : std::string{});
    const std::string open_obj = lower_ascii(doors ? doors->attr("open_id") : std::string{});
    const std::string closed_obj = lower_ascii(doors ? doors->attr("closed_id") : std::string{});
    const int64_t car_id = unlock_car ? static_cast<int64_t>(std::llround(unlock_car->number("id", 0.0))) : 0;

    std::array<double, 3> pos{0.0, 0.0, 0.0};
    double yaw_rad = 0.0;
    bool has_pos = false;
    resolve_barn_position(trig_obj, closed_obj, objects, pos, yaw_rad, has_pos);

    const double trig_rad = trigger ? std::max(8.0, trigger->number("radius", 10.0)) : 10.0;
    const double max_mph = trigger ? std::max(10.0, trigger->number("maxMPH", 50.0)) : 50.0;
    std::array<double, 3> rumour_center = pos;
    double rumour_radius = 445.0;
    if (hint) {
      rumour_center = {pos[0] + hint->number("x_offset", 0.0), pos[1], pos[2] + hint->number("y_offset", 0.0)};
      rumour_radius = std::max(50.0, std::max(hint->number("x_radius", 445.0), hint->number("y_radius", 445.0)));
    }
    double restore_dist_m = 16093.44;
    if (dist_driven) {
      const double max_miles = dist_driven->number("distanceMax", 0.0);
      if (max_miles > 0.1) restore_dist_m = std::max(1000.0, max_miles * kMileMeters);
    }
    const std::string fmv = find_movie_filename(act);

    BarnFindRecord* existing = nullptr;
    for (auto& b : barns) {
      if ((car_id > 0 && b.car_id == car_id) || b.key == key ||
          (!closed_obj.empty() && lower_ascii(b.key) == closed_obj)) {
        existing = &b;
        break;
      }
    }
    if (!existing) {
      barns.push_back(BarnFindRecord{});
      existing = &barns.back();
      existing->id = static_cast<int>(barns.size()) - 1;
      existing->car_id = car_id > 0 ? car_id : (7001 + existing->id);
    }
    if (!closed_obj.empty())
      existing->key = closed_obj;
    else if (existing->key.empty())
      existing->key = key;
    if (car_id > 0) existing->car_id = car_id;
    const std::string media = resolve_car_media(existing->car_id, car_media_by_id, existing->car_media);
    if (!media.empty()) {
      existing->car_media = media;
      existing->car_name = media;
    }
    if (has_pos) {
      existing->position = pos;
      existing->yaw_rad = yaw_rad;
      existing->rumour_center = rumour_center;
    }
    existing->trigger_radius_m = trig_rad;
    existing->trigger_max_mph = max_mph;
    existing->rumour_radius_m = rumour_radius;
    if (dist_driven) existing->restore_distance_m = restore_dist_m;
    if (!open_obj.empty()) existing->door_open_id = open_obj;
    if (!closed_obj.empty()) existing->door_closed_id = closed_obj;
    if (!fmv.empty()) existing->fmv_vpath = fmv;
    if (seq_num > 0 && existing->car_id > 0) retail_order.emplace_back(seq_num, existing->car_id);
  }

  if (parsed_retail && retail_order.size() >= 2u) {
    std::map<int64_t, int> rank_by_car;
    for (const auto& [seq, cid] : retail_order) rank_by_car[cid] = seq;
    std::stable_sort(barns.begin(), barns.end(), [&](const BarnFindRecord& a, const BarnFindRecord& b) {
      const auto ia = rank_by_car.find(a.car_id);
      const auto ib = rank_by_car.find(b.car_id);
      const int ra = (ia != rank_by_car.end()) ? ia->second : 999;
      const int rb = (ib != rank_by_car.end()) ? ib->second : 999;
      return ra < rb;
    });
    for (size_t i = 0; i < barns.size(); ++i) {
      barns[i].id = static_cast<int>(i);
      barns[i].unlock_distance_m = static_cast<double>(i) * 4000.0;
    }
  }
  return parsed_retail;
}

int parse_bucket_slot_id(std::string_view text) {
  const std::string low = lower_ascii(text);
  auto extract_after = [&](std::string_view prefix) -> int {
    const size_t pos = low.find(prefix);
    if (pos == std::string_view::npos) return 0;
    size_t p = pos + prefix.size();
    while (p < low.size() && (low[p] == '_' || low[p] == '-')) ++p;
    if (p >= low.size() || !std::isdigit(static_cast<unsigned char>(low[p]))) return 0;
    int val = 0;
    while (p < low.size() && std::isdigit(static_cast<unsigned char>(low[p]))) val = val * 10 + (low[p++] - '0');
    return (val >= 1 && val <= 99) ? val : 0;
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
      while (p < low.size() && std::isdigit(static_cast<unsigned char>(low[p]))) val = val * 10 + (low[p++] - '0');
      if (val >= 1 && val <= 99) return val;
    }
  }
  return 0;
}

size_t parse_bucket_list_transforms_xml(std::string_view xml, std::map<int, BucketListSlotTransform>& slots) {
  audio::XmlNode root;
  if (!audio::parse_xml(xml, root, nullptr)) return 0;
  size_t count = 0;
  collect_bucket_transforms_node(root, slots, count);
  return count;
}

size_t parse_bucket_list_activations_xml(std::string_view xml, std::map<int, BucketListActivation>& activations) {
  audio::XmlNode root;
  if (!audio::parse_xml(xml, root, nullptr)) return 0;
  size_t count = 0;
  for (const auto& act : root.children) {
    if (!iequals_ascii(act.name, "Activity")) continue;
    if (!iequals_ascii(act.attr("type"), "ActivityBucketlistActivation")) continue;
    const int slot = parse_bucket_slot_id(act.attr("name"));
    if (slot <= 0) continue;
    const auto* trig = act.child("TriggerZone");
    const auto* bl = act.child("BucketList");
    const auto* disc = act.child("DiscoveryZone");
    BucketListActivation item{};
    item.slot_id = slot;
    item.object_id = lower_ascii(trig ? trig->attr("object") : act.attr("name"));
    item.activity_name = lower_ascii(bl ? bl->attr("activity") : std::string{});
    item.trigger_radius_m = trig ? std::max(5.0, trig->number("radius", 15.0)) : 15.0;
    item.trigger_max_mph = trig ? std::max(10.0, trig->number("maxMPH", 150.0)) : 150.0;
    item.discovery_radius_m = disc ? std::max(10.0, disc->number("radius", 50.0)) : 50.0;
    activations[slot] = std::move(item);
    ++count;
  }
  return count;
}

size_t parse_bucket_list_mission_xml(std::string_view xml, const std::map<int64_t, std::string>& car_media_by_id,
                                     const std::map<int, BucketListSlotTransform>& slots,
                                     const std::map<int, BucketListActivation>& activations,
                                     const std::map<std::string, NamedPlacement>& target_objects, double cr_scalar,
                                     double xp_scalar, std::vector<BucketListRecord>& out) {
  audio::XmlNode root;
  if (!audio::parse_xml(xml, root, nullptr)) return 0;
  const double cr_scale = cr_scalar > 0.0 ? cr_scalar : 1.0;
  const double xp_scale = xp_scalar > 0.0 ? xp_scalar : 1.0;
  size_t added = 0;

  for (const auto& act : root.children) {
    if (!iequals_ascii(act.name, "Activity")) continue;
    const std::string atype = lower_ascii(act.attr("type"));
    const auto* mission = act.child("Mission");
    if (!mission) continue;

    const int id = static_cast<int>(std::llround(mission->number("id", 0.0)));
    const int slot = static_cast<int>(std::llround(mission->number("slotID", 0.0)));
    const int diff = std::clamp(static_cast<int>(std::llround(mission->number("difficulty", 0.0))), 0, 2);
    if (id <= 0) continue;

    BucketListRecord rec{};
    rec.id = id;
    rec.slot_id = slot;
    rec.difficulty = diff;
    rec.activity_name = lower_ascii(act.attr("name"));
    rec.name = mission->attr("description");
    if (rec.name.empty()) rec.name = "Bucket List #" + std::to_string(id);
    rec.from_retail_mission = true;

    if (const auto* car = find_descendant(*mission, "Car")) {
      rec.hero_car_id = static_cast<int64_t>(std::llround(car->number("carID", 0.0)));
      rec.hero_car_media =
          resolve_car_media(rec.hero_car_id, car_media_by_id, "Car_" + std::to_string(rec.hero_car_id));
    }

    if (const auto sit = slots.find(slot); sit != slots.end() && sit->second.has_start) {
      rec.start_pos = sit->second.start_pos;
      rec.start_yaw_rad = sit->second.start_yaw_rad;
      rec.end_pos = sit->second.has_end ? sit->second.end_pos : sit->second.start_pos;
    }
    if (const auto ait = activations.find(slot); ait != activations.end()) {
      rec.trigger_radius_m = ait->second.trigger_radius_m;
      rec.trigger_max_mph = ait->second.trigger_max_mph;
      rec.discovery_radius_m = ait->second.discovery_radius_m;
      if (std::hypot(rec.start_pos[0], rec.start_pos[2]) < 1.0) {
        if (const auto oit = target_objects.find(ait->second.object_id); oit != target_objects.end()) {
          rec.start_pos = oit->second.position;
          rec.start_yaw_rad = oit->second.yaw_rad;
          rec.end_pos = oit->second.position;
        }
      }
    }

    if (const auto* dest = act.child("Destination")) {
      rec.end_pos = {dest->number("x", rec.start_pos[0]), dest->number("y", rec.start_pos[1]),
                     dest->number("z", rec.start_pos[2])};
    }

    if (atype == "activitydestination") {
      rec.objective = BucketListObjective::kTimeToDestination;
      rec.target_value = 1.0;
      rec.time_limit_s =
          act.child("TimeLimit") ? std::max(10.0, act.child("TimeLimit")->number("value", 120.0)) : 120.0;
    } else if (atype == "activityprstunt") {
      rec.objective = BucketListObjective::kSkillScore;
      rec.target_value =
          act.child("Popularity") ? std::max(1000.0, act.child("Popularity")->number("value", 15000.0)) : 15000.0;
      rec.time_limit_s =
          act.child("TimeLimit") ? std::max(10.0, act.child("TimeLimit")->number("value", 150.0)) : 150.0;
    } else if (atype == "activityskillmastery") {
      const auto* tgt = act.child("Target");
      rec.skill_type = tgt ? static_cast<int>(std::llround(tgt->number("skill", 0.0))) : 0;
      rec.skill_rank = tgt ? static_cast<int>(std::llround(tgt->number("rank", 1.0))) : 1;
      rec.objective = classify_skill_mastery(rec.skill_type);
      rec.target_value = tgt ? std::max(1.0, tgt->number("amount", 10.0)) : 10.0;
      rec.time_limit_s =
          act.child("TimeLimit") ? std::max(10.0, act.child("TimeLimit")->number("value", 150.0)) : 150.0;
    } else if (atype == "activityspeedstunt" || atype == "activityspeedzone") {
      rec.objective = BucketListObjective::kSpeed;
      rec.target_value = act.child("Speed") ? std::max(30.0, act.child("Speed")->number("value", 100.0)) : 100.0;
      rec.time_limit_s = act.child("Time") ? std::max(10.0, act.child("Time")->number("value", 90.0)) : 90.0;
      const auto* obj_node = act.child("SpeedTrap") ? act.child("SpeedTrap") : act.child("SpeedZone");
      if (obj_node) {
        rec.target_object_id = lower_ascii(obj_node->attr("name"));
        if (const auto tit = target_objects.find(rec.target_object_id); tit != target_objects.end()) {
          rec.end_pos = tit->second.position;
        }
      }
    } else {
      continue;
    }

    const int64_t base_cr = (diff == 0) ? 10000 : (diff == 1 ? 15000 : 20000);
    const int base_xp = (diff == 0) ? 2000 : (diff == 1 ? 3000 : 4000);
    rec.reward_credits = static_cast<int64_t>(std::llround(static_cast<double>(base_cr) * cr_scale));
    rec.reward_xp = static_cast<int>(std::llround(static_cast<double>(base_xp) * xp_scale));

    auto it = std::find_if(out.begin(), out.end(), [id](const BucketListRecord& b) { return b.id == id; });
    if (it != out.end()) {
      *it = std::move(rec);
    } else {
      out.push_back(std::move(rec));
    }
    ++added;
  }
  return added;
}

}  // namespace race
