#include "games/fh2/fh2_save.h"
#include <sqlite3.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <mutex>
#include <sstream>
#include <unordered_map>
#include "drive/save.h"
#include "freeroam/road_discovery.h"
#include "profile/profile.h"
#include "shift/catalog/sqlite_columns.h"
#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"
namespace shift::games::fh2 {
namespace fs = std::filesystem;
namespace {
using shift::catalog::col_f64;
using shift::catalog::col_i64;
using shift::catalog::ColSelector;
using shift::core::lower_ascii;
std::string encode_token(std::string_view s) {
  std::string out(s);
  for (char& c : out)
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') c = '_';
  return out.empty() ? "_" : out;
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
template <class Set>
void read_ids(std::istringstream& ls, Set& ids) {
  typename Set::value_type id{};
  while (!ls.eof() && (ls >> std::ws) && !ls.eof() && (ls >> id)) ids.insert(id);
}

bool parse_m4_save_field(std::istringstream& ls, const std::string& key, Fh2SaveState& out) {
  if (key == "unlocked_event_sets") {
    read_ids(ls, out.unlocked_event_sets);
    return true;
  }
  if (key == "completed_road_trip_ids") {
    read_ids(ls, out.completed_road_trip_ids);
    return true;
  }
  if (key == "sponsor_events") {
    read_ids(ls, out.completed_sponsor_events);
    return true;
  }
  if (key == "reward_cars_awarded") {
    read_ids(ls, out.reward_cars_awarded);
    return true;
  }
  if (key == "make_affinity") {
    int64_t make_id = 0;
    int xp = 0;
    if (ls >> make_id >> xp) {
      if (make_id > 0 && xp > 0) out.make_affinity_xp[make_id] = xp;
    }
    return true;
  }
  return false;
}

void import_retail_m4_sqlite_tables(sqlite3* db, const std::unordered_map<std::string, std::string>& tables,
                                    Fh2SaveState& out) {
  auto find_tbl = [&](std::initializer_list<std::string_view> names) -> std::string {
    for (std::string_view n : names) {
      if (auto it = tables.find(lower_ascii(n)); it != tables.end()) return it->second;
    }
    return {};
  };
  if (const auto tbl = find_tbl({"PerkUnlock", "NewProfile_PerkUnlock"}); !tbl.empty()) {
    StmtGuard st;
    const std::string sql = "SELECT UnlockId FROM \"" + tbl + "\"";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(st.st) == SQLITE_ROW) {
        const int pid = static_cast<int>(col_i64(st.st, 0, -1));
        if (pid >= 0 && pid < 25) out.perks_mask |= (1u << static_cast<uint32_t>(pid));
      }
    }
  }
  if (const auto tbl = find_tbl({"RoadTripDestinationEventSetUnlocks"}); !tbl.empty()) {
    StmtGuard st;
    const std::string sql = "SELECT DestinationEventSetId FROM \"" + tbl + "\"";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(st.st) == SQLITE_ROW) {
        if (const int64_t sid = col_i64(st.st, 0, 0); sid > 0) out.unlocked_event_sets.insert(sid);
      }
    }
  }
  if (const auto tbl = find_tbl({"RoadTripDestinationVisits"}); !tbl.empty()) {
    StmtGuard st;
    const std::string sql = "SELECT RoadTripLocationID, VisitCount FROM \"" + tbl + "\"";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(st.st) == SQLITE_ROW) {
        const int64_t hid = col_i64(st.st, 0, 0);
        const int visits = static_cast<int>(col_i64(st.st, 1, 0));
        if (hid <= 0 || visits <= 0) continue;
        auto it = std::ranges::find(out.hubs, hid, &Fh2HubProgress::hub_id);
        if (it != out.hubs.end()) {
          it->visited = true;
          it->unlocked = true;
          it->visit_count = std::max(it->visit_count, visits);
        } else {
          out.hubs.push_back(Fh2HubProgress{hid, {}, {}, true, true, 0, 0, visits});
        }
      }
    }
  }
  if (const auto tbl = find_tbl({"RoadTripEventProgress"}); !tbl.empty()) {
    StmtGuard st;
    const std::string sql = "SELECT EventId, Place, SponsorDealComplete, RewardCarAwarded FROM \"" + tbl + "\"";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(st.st) == SQLITE_ROW) {
        const int64_t eid = col_i64(st.st, 0, 0);
        const int64_t place = col_i64(st.st, 1, 0);
        if (eid <= 0) continue;
        if (col_i64(st.st, 2, 0) != 0) out.completed_sponsor_events.insert(eid);
        if (col_i64(st.st, 3, 0) != 0) out.reward_cars_awarded.insert(eid);
        if (eid == 561 || eid == 544 || eid == 92 || eid == 210) {
          out.completed_showcases.insert(static_cast<int>(eid));
          if (place == 1) out.won_showcases.insert(static_cast<int>(eid));
        } else if (eid == 201 && place == 1) {
          out.road_trip.finale_unlocked = true;
          out.road_trip.finale_won = true;
          out.road_trip.post_game_unlocked = true;
        }
      }
    }
  }
  if (const auto tbl = find_tbl({"Career_Affinity"}); !tbl.empty()) {
    StmtGuard st;
    const std::string sql = "SELECT GroupId, XP FROM \"" + tbl + "\"";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(st.st) == SQLITE_ROW) {
        const int64_t gid = col_i64(st.st, 0, 0);
        const int xp = static_cast<int>(col_i64(st.st, 1, 0));
        if (gid > 0 && xp > 0) out.make_affinity_xp[gid] = xp;
      }
    }
  }
}

void parse_save_field(std::istringstream& ls, const std::string& key, Fh2SaveState& out) {
  if (key == "car")
    ls >> out.active_car_media;
  else if (key == "position")
    ls >> out.position[0] >> out.position[1] >> out.position[2];
  else if (key == "heading")
    ls >> out.heading_rad;
  else if (key == "tod_hour")
    ls >> out.tod_hour;
  else if (key == "distance")
    ls >> out.total_distance_m;
  else if (key == "credits")
    ls >> out.credits;
  else if (key == "driver_xp")
    ls >> out.driver_xp;
  else if (key == "driver_level")
    ls >> out.driver_level;
  else if (key == "wristband")
    ls >> out.wristband_tier;
  else if (key == "skill_points")
    ls >> out.skill_points >> out.skill_point_progress;
  else if (key == "perks_mask")
    ls >> out.perks_mask;
  else if (key == "wheelspins")
    ls >> out.pending_wheelspins >> out.wheelspin_rng_state >> out.wheelspins_spun;
  else if (key == "destination_choice_dismissed")
    ls >> out.road_trip.choice_dismissed;
  else if (key == "road_trip") {
    int act = 0, arr = 0, fu = 0, fw = 0;
    ls >> act >> out.road_trip.active_hub_index >> arr >> out.road_trip.road_trips_completed >> fu >> fw >>
        out.road_trip.championships_required_for_finale;
    if (!ls.fail() && !ls.eof() && (ls >> std::ws) && !ls.eof()) ls >> out.road_trip.destination_event_set_id;
    if (!ls.fail() && !ls.eof() && (ls >> std::ws) && !ls.eof()) {
      int pg = 0;
      if (ls >> pg) out.road_trip.post_game_unlocked = (pg != 0);
    }
    if (!ls.fail() && !ls.eof() && (ls >> std::ws) && !ls.eof()) ls >> out.road_trip.current_road_trip_order;
    out.road_trip.active = (act != 0);
    out.road_trip.convoy_arrived = (arr != 0);
    out.road_trip.finale_unlocked = (fu != 0);
    out.road_trip.finale_won = (fw != 0);
  } else if (key == "hub") {
    Fh2HubProgress hp;
    int unl = 0, vis = 0;
    if (ls >> hp.hub_id >> hp.key >> unl >> vis >> hp.championships_completed >> hp.championships_won) {
      hp.unlocked = (unl != 0);
      hp.visited = (vis != 0);
      if (!ls.eof() && (ls >> std::ws) && !ls.eof()) ls >> hp.visit_count;
      out.hubs.push_back(std::move(hp));
    }
  } else if (key == "active_series") {
    if (!out.active_series.read(ls)) ls.setstate(std::ios::failbit);
  } else if (key == "destination_result") {
    if (!out.destination_results.read(ls)) ls.setstate(std::ios::failbit);
  } else if (key == "championships_done" || key == "championships_won") {
    read_ids(ls, key == "championships_done" ? out.completed_championships : out.won_championships);
  } else if (key == "showcases_done" || key == "showcases_won") {
    read_ids(ls, key == "showcases_done" ? out.completed_showcases : out.won_showcases);
  } else if (key == "bucket_lists") {
    read_ids(ls, out.completed_bucket_lists);
  } else if (key == "car_challenges") {
    int64_t car_id = 0;
    if (ls >> car_id) read_ids(ls, out.completed_car_challenges[car_id]);
  } else if (key == "sponsor") {
    int64_t deal_id = 0;
    int count = 0, claimed = 0;
    if (ls >> deal_id >> count >> claimed) {
      out.sponsor_progress[deal_id] = count;
      if (claimed != 0) out.sponsor_claimed.insert(deal_id);
    }
  } else if (key == "bonus_boards") {
    size_t count = 0;
    std::string hex;
    if ((ls >> count >> hex) && (hex.size() / 2 != count / 8 + (count % 8 != 0) ||
                                 !Fh2CollectiblesSystem::decode_boards_hex(hex, count, out.bonus_boards_smashed)))
      ls.setstate(std::ios::failbit);
  } else if (key == "barn") {
    Fh2BarnRuntime br;
    int st = 0;
    if (ls >> br.id >> st >> br.found_at_distance_m >> br.restore_progress_m) {
      br.state = static_cast<Fh2BarnState>(std::clamp(st, 0, static_cast<int>(Fh2BarnState::kCollected)));
      out.barns.push_back(br);
      if (!std::isfinite(br.found_at_distance_m) || !std::isfinite(br.restore_progress_m))
        ls.setstate(std::ios::failbit);
    }
  } else if (key == "speed_trap" || key == "speed_zone") {
    std::string id;
    double mph = 0.0;
    auto& records = key == "speed_trap" ? out.speed_traps : out.speed_zones;
    if ((ls >> id >> mph) && std::isfinite(mph))
      records.emplace_back(std::move(id), mph);
    else
      ls.setstate(std::ios::failbit);
  } else if (key == "road_discovery") {
    uint32_t nodes = 0;
    std::string hex;
    if (ls >> nodes >> hex) {
      out.road_discovery_nodes = nodes;
      if (!freeroam::RoadDiscovery::decode_hex(hex, out.road_discovery_words) ||
          out.road_discovery_words.size() > (uint64_t(nodes) + 31) / 32)
        ls.setstate(std::ios::failbit);
    }
  } else if (key == "car_tune") {
    int64_t gid = 0;
    std::string compact;
    if (ls >> gid >> compact) {
      std::ranges::replace(compact, ';', '\n');
      drive::MotorsportTuning tune{};
      if (drive::parse_tuning(compact, tune))
        out.car_tunes[gid] = tune;
      else
        ls.setstate(std::ios::failbit);
    }
  } else if (!parse_m4_save_field(ls, key, out)) {
    ls.setstate(std::ios::eofbit);
  }
}

}  // namespace

profile::profiles::TitleSavePaths resolve_fh2_save_paths(const fs::path& state_root) {
  return profile::profiles::resolve_title_save_paths(state_root, "fh2", false);
}

std::string serialize_fh2_save(const Fh2SaveState& s) {
  std::ostringstream os;
  os << std::setprecision(std::numeric_limits<double>::max_digits10);
  os << "shift-fh2-save " << Fh2SaveState::kVersion << "\n";
  os << "car " << encode_token(s.active_car_media) << "\n";
  os << "arrived_at_festival " << s.arrived_at_festival << "\n";
  os << "opening_completed " << s.opening_completed << "\n";
  os << "seen_first_map_discovery " << s.seen_first_map_discovery << "\n";
  if (s.road_trip.choice_dismissed) os << "destination_choice_dismissed 1\n";
  os << "flow_stage " << static_cast<unsigned>(s.flow_stage) << "\n";
  os << "selected_starter_index " << s.selected_starter_index << "\n";
  os << "active_hub " << std::quoted(s.active_hub) << "\n";
  os << "active_paint_rgb";
  for (float channel : s.active_paint_rgb) os << ' ' << channel;
  os << '\n';
  if (s.tod_hour >= 0.0f) os << "tod_hour " << s.tod_hour << "\n";
  os << "position " << s.position[0] << " " << s.position[1] << " " << s.position[2] << "\n";
  os << "heading " << s.heading_rad << "\n";
  os << "distance " << s.total_distance_m << "\n";
  os << "credits " << s.credits << "\n";
  os << "driver_xp " << s.driver_xp << "\n";
  os << "driver_level " << s.driver_level << "\n";
  os << "wristband " << s.wristband_tier << "\n";
  os << "skill_points " << s.skill_points << " " << s.skill_point_progress << "\n";
  os << "perks_mask " << s.perks_mask << "\n";
  os << "wheelspins " << s.pending_wheelspins << " " << s.wheelspin_rng_state << " " << s.wheelspins_spun << "\n";
  os << "road_trip " << (s.road_trip.active ? 1 : 0) << " " << s.road_trip.active_hub_index << " "
     << (s.road_trip.convoy_arrived ? 1 : 0) << " " << s.road_trip.road_trips_completed << " "
     << (s.road_trip.finale_unlocked ? 1 : 0) << " " << (s.road_trip.finale_won ? 1 : 0) << " "
     << s.road_trip.championships_required_for_finale << ' ' << s.road_trip.destination_event_set_id << ' '
     << (s.road_trip.post_game_unlocked ? 1 : 0) << ' ' << s.road_trip.current_road_trip_order << '\n';
  for (const auto& h : s.hubs) {
    os << "hub " << h.hub_id << " " << encode_token(h.key) << " " << (h.unlocked ? 1 : 0) << " " << (h.visited ? 1 : 0)
       << " " << h.championships_completed << " " << h.championships_won << " " << h.visit_count << "\n";
  }
  auto write_ids = [&os](std::string_view key, const auto& ids) {
    if (ids.empty()) return;
    os << key;
    for (auto id : ids) os << ' ' << id;
    os << '\n';
  };
  write_ids("unlocked_event_sets", s.unlocked_event_sets);
  write_ids("completed_road_trip_ids", s.completed_road_trip_ids);
  write_ids("championships_done", s.completed_championships);
  write_ids("championships_won", s.won_championships);
  s.destination_results.write(os);
  if (s.active_series.series_id > 0) {
    os << "active_series ";
    s.active_series.write(os);
    os << '\n';
  }
  write_ids("showcases_done", s.completed_showcases);
  write_ids("showcases_won", s.won_showcases);
  write_ids("reward_cars_awarded", s.reward_cars_awarded);
  write_ids("bucket_lists", s.completed_bucket_lists);
  for (const auto& [car_id, hashes] : s.completed_car_challenges)
    write_ids("car_challenges " + std::to_string(car_id), hashes);
  for (const auto& [deal_id, count] : s.sponsor_progress) {
    os << "sponsor " << deal_id << " " << count << " " << (s.sponsor_claimed.count(deal_id) > 0 ? 1 : 0) << "\n";
  }
  write_ids("sponsor_events", s.completed_sponsor_events);
  for (const auto& [make_id, xp] : s.make_affinity_xp) {
    if (make_id > 0 && xp > 0) os << "make_affinity " << make_id << " " << xp << "\n";
  }
  if (!s.bonus_boards_smashed.empty()) {
    os << "bonus_boards " << s.bonus_boards_smashed.size() << " "
       << Fh2CollectiblesSystem::encode_boards_hex(s.bonus_boards_smashed) << "\n";
  }
  for (const auto& b : s.barns) {
    os << "barn " << b.id << " " << static_cast<int>(b.state) << " " << b.found_at_distance_m << " "
       << b.restore_progress_m << "\n";
  }
  for (const auto& [id, mph] : s.speed_traps) os << "speed_trap " << encode_token(id) << " " << mph << "\n";
  for (const auto& [id, mph] : s.speed_zones) os << "speed_zone " << encode_token(id) << " " << mph << "\n";
  if (s.road_discovery_nodes > 0 && !s.road_discovery_words.empty()) {
    os << "road_discovery " << s.road_discovery_nodes << " "
       << freeroam::RoadDiscovery::encode_hex(s.road_discovery_words) << "\n";
  }
  for (const auto& [gid, tune] : s.car_tunes) {
    std::string compact = drive::serialize_tuning(tune);
    std::erase(compact, '\r');
    std::ranges::replace(compact, '\n', ';');
    os << "car_tune " << gid << " " << compact << "\n";
  }
  const std::string garage_text = garage::to_text(s.garage);
  os << "garage " << garage_text.size() << "\n" << garage_text;
  return os.str();
}

static bool parse_save(std::string_view text, Fh2SaveState& out, int& version, std::string* error) {
  Fh2SaveState parsed;
  std::istringstream is{std::string(text)};
  std::string line;
  if (!std::getline(is, line)) {
    if (error) *error = "empty FH2 save file";
    return false;
  }
  {
    std::istringstream hs(line);
    std::string magic;
    if (!(hs >> magic >> version) || magic != "shift-fh2-save") {
      if (error) *error = "bad FH2 save header";
      return false;
    }
    if (version > Fh2SaveState::kVersion || version < 1) {
      if (error) *error = "unsupported FH2 save version " + std::to_string(version);
      return false;
    }
  }
  bool has_opening_completed = false;
  bool has_garage = false;
  while (std::getline(is, line)) {
    if (line.empty()) continue;
    std::istringstream ls(line);
    std::string key;
    if (!(ls >> key)) continue;
    if (version >= 2 && key == "garage") {
      size_t size = 0;
      const std::string payload((std::istreambuf_iterator<char>(is)), std::istreambuf_iterator<char>());
      if (!(ls >> size) || size != payload.size() || !garage::from_text(payload, parsed.garage, error)) {
        if (error) *error = "invalid FH2 garage";
        return false;
      }
      has_garage = true;
      break;
    }
    if (key == "arrived_at_festival") {
      ls >> parsed.arrived_at_festival;
    } else if (key == "opening_completed") {
      has_opening_completed = true;
      ls >> parsed.opening_completed;
    } else if (key == "seen_first_map_discovery") {
      ls >> parsed.seen_first_map_discovery;
    } else if (key == "flow_stage") {
      unsigned stage = 0;
      ls >> stage;
      if (stage > 255u) ls.setstate(std::ios::failbit);
      parsed.flow_stage = static_cast<uint8_t>(stage);
    } else if (key == "selected_starter_index") {
      ls >> parsed.selected_starter_index;
    } else if (key == "active_hub") {
      ls >> std::quoted(parsed.active_hub);
    } else if (key == "active_paint_rgb") {
      ls >> parsed.active_paint_rgb[0] >> parsed.active_paint_rgb[1] >> parsed.active_paint_rgb[2];
    } else {
      parse_save_field(ls, key, parsed);
    }
    if (!ls.fail() && !ls.eof()) ls >> std::ws;
    if (ls.fail() || !ls.eof()) {
      if (error) *error = "invalid FH2 save field: " + key;
      return false;
    }
  }
  if ((version >= 2 && !has_garage) ||
      !std::ranges::all_of(parsed.position, [](double v) { return std::isfinite(v); }) ||
      !std::ranges::all_of(parsed.active_paint_rgb, [](float v) { return std::isfinite(v); }) ||
      !std::isfinite(parsed.heading_rad) || !std::isfinite(parsed.tod_hour) ||
      !std::isfinite(parsed.total_distance_m) || parsed.credits < 0) {
    if (error) *error = "incomplete or invalid FH2 save";
    return false;
  }
  if (!has_opening_completed) {
    parsed.opening_completed =
        parsed.driver_xp > 0 || (!parsed.active_car_media.empty() && parsed.active_car_media != "LAM_Huracan_15");
  }
  out = std::move(parsed);
  if (error) error->clear();
  return true;
}

bool parse_fh2_save(std::string_view text, Fh2SaveState& out, std::string* error) {
  int version = 0;
  return parse_save(text, out, version, error);
}

bool save_fh2_state(const fs::path& state_root, const Fh2SaveState& state, std::string* error) {
  static std::mutex save_mutex;
  const std::lock_guard lock(save_mutex);
  const auto paths = resolve_fh2_save_paths(state_root);
  if (!drive::atomic_write_file(paths.default_save_dir / "fh2_save.txt", serialize_fh2_save(state), error))
    return false;
  return drive::atomic_write_file(paths.default_save_dir / "garage.txt", garage::to_text(state.garage), error);
}

bool load_fh2_state(const fs::path& state_root, Fh2SaveState& out, std::string* error) {
  const auto paths = resolve_fh2_save_paths(state_root);
  const fs::path save_path = paths.default_save_dir / "fh2_save.txt";
  std::error_code ec;
  if (!fs::is_regular_file(save_path, ec)) {
    if (error) *error = ec && ec != std::errc::no_such_file_or_directory ? ec.message() : std::string{};
    return false;
  }
  std::string text;
  if (!shift::core::read_text_file(save_path, text)) {
    if (error) *error = "failed to open " + save_path.string();
    return false;
  }
  Fh2SaveState parsed;
  int version = 0;
  if (!parse_save(text, parsed, version, error)) return false;
  const fs::path garage_path = paths.default_save_dir / "garage.txt";
  if (version == 1 && fs::is_regular_file(garage_path, ec) && !garage::read_garage(garage_path, parsed.garage, error))
    return false;
  if (parsed.garage.selected > 0 && !parsed.garage.find(parsed.garage.selected)) {
    if (error) *error = "FH2 garage is missing its selected car";
    return false;
  }
  out = std::move(parsed);
  return true;
}

int64_t fh2_discounted_upgrade_price(int64_t base_price, const Fh2PerksTree& perks) {
  return garage::discounted_price(base_price, perks.upgrade_discount_pct());
}

int64_t fh2_discounted_autoshow_price(int64_t base_price, const Fh2PerksTree& perks) {
  return garage::discounted_price(base_price, perks.autoshow_discount_pct());
}

garage::FitResult fh2_fit_upgrade_with_perks(garage::Garage& g, int64_t garage_id, const cars::PartRow& part,
                                             const char* column, const Fh2PerksTree& perks, int64_t& credits) {
  if (const auto* car = g.find(garage_id)) {
    const auto fitted = car->slots.find(column);
    if (fitted != car->slots.end() && fitted->second == part.id) return {.ok = true, .refit = true};
  }
  return garage::fit_part(g, garage_id, part, column, perks.upgrade_discount_pct(), credits);
}

bool LavenderShiftProfileImporter::can_import(const fs::path& export_dir) const {
  std::error_code ec;
  if (!fs::is_directory(export_dir, ec)) return false;
  return fs::is_regular_file(export_dir / "ForzaProfile.body", ec) ||
         fs::is_regular_file(export_dir / "PlayerDatabase.sqlite", ec);
}

bool LavenderShiftProfileImporter::import_to_fh2_state(const fs::path& export_dir, Fh2SaveState& out,
                                                       std::vector<std::string>* notes, std::string* error) const {
  if (!can_import(export_dir)) {
    if (error) *error = "FH2 export directory missing ForzaProfile.body and PlayerDatabase.sqlite";
    return false;
  }
  out = Fh2SaveState{};
  out.bonus_boards_smashed.assign(150u, 0u);
  std::error_code ec;
  // 1. Read-only parse of ForzaProfile.body (if present).
  const fs::path body_path = export_dir / "ForzaProfile.body";
  if (fs::is_regular_file(body_path, ec)) {
    std::ifstream bf(body_path, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(bf)), std::istreambuf_iterator<char>());
    profile::Body body;
    std::string berr;
    if (!bytes.empty() && profile::parse_body(bytes, body, &berr)) {
      if (const auto* f = profile::find(body.fields, "Main/Credits")) out.credits = f->value.as_int();
      if (const auto* f = profile::find(body.fields, "Main/XP")) {
        out.driver_xp = static_cast<int>(f->value.as_int());
      } else if (const auto* f2 = profile::find(body.fields, "Main/DriverXP")) {
        out.driver_xp = static_cast<int>(f2->value.as_int());
      }
      if (const auto* f = profile::find(body.fields, "Main/Level")) {
        out.driver_level = std::max(1, static_cast<int>(f->value.as_int()));
      } else if (const auto* f2 = profile::find(body.fields, "Main/DriverLevel")) {
        out.driver_level = std::max(1, static_cast<int>(f2->value.as_int()));
      }
      if (const auto* f = profile::find(body.fields, "Main/Wristband")) {
        out.wristband_tier = std::max(0, static_cast<int>(f->value.as_int()));
      } else if (const auto* f2 = profile::find(body.fields, "Main/WristbandLevel")) {
        out.wristband_tier = std::max(0, static_cast<int>(f2->value.as_int()));
      }
      if (const auto* f = profile::find(body.fields, "Main/SkillPoints"))
        out.skill_points = std::max(0, static_cast<int>(f->value.as_int()));
      if (const auto* f = profile::find(body.fields, "Main/PerksMask"))
        out.perks_mask = static_cast<uint32_t>(f->value.as_int()) & ((1u << 25) - 1u);
      if (const auto* f = profile::find(body.fields, "Main/Wheelspins"))
        out.pending_wheelspins = std::max(0, static_cast<int>(f->value.as_int()));
      if (const auto* f = profile::find(body.fields, "Main/TotalDistance"))
        out.total_distance_m = std::max(0.0, f->value.as_double());
      if (notes) notes->push_back("Imported ForzaProfile.body fields (read-only)");
    } else if (!berr.empty() && notes) {
      notes->push_back("Skipped ForzaProfile.body: " + berr);
    }
  }
  // 2. Read-only schema-adaptive import of PlayerDatabase.sqlite (if present).
  const fs::path db_path = export_dir / "PlayerDatabase.sqlite";
  if (fs::is_regular_file(db_path, ec)) {
    SqliteGuard sg;
    if (sqlite3_open_v2(db_path.string().c_str(), &sg.db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
      if (error) *error = "failed to open PlayerDatabase.sqlite read-only";
      return false;
    }
    std::unordered_map<std::string, std::string> tables;
    {
      StmtGuard st;
      if (sqlite3_prepare_v2(sg.db, "SELECT name FROM sqlite_master WHERE type='table'", -1, &st.st, nullptr) ==
          SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          const unsigned char* t = sqlite3_column_text(st.st, 0);
          if (t) {
            std::string name(reinterpret_cast<const char*>(t));
            tables[lower_ascii(name)] = name;
          }
        }
      }
    }
    auto find_any_table = [&](std::initializer_list<std::string_view> names) -> std::string {
      for (std::string_view n : names) {
        auto it = tables.find(lower_ascii(n));
        if (it != tables.end()) return it->second;
      }
      return {};
    };
    // Garage cars
    if (const std::string tbl = find_any_table({"Career_Garage", "Garage", "PlayerCars"}); !tbl.empty()) {
      ColSelector columns(shift::catalog::list_table_columns(sg.db, "main", tbl));
      const int c_id = columns.pick({"Id", "GarageId"});
      const int c_car = columns.pick({"CarId", "Ordinal", "DataCarId"});
      const int c_pi = columns.pick({"PerformanceIndex", "PI"});
      const int c_cls = columns.pick({"ClassId", "CarClassId"});
      const int c_col = columns.pick({"ColorIndex", "ColourIndex", "Color"});
      const int c_prize = columns.pick({"IsPrize", "PrizeCar", "IsGift"});
      StmtGuard st;
      if (const std::string sql = columns.build_select(tbl);
          !sql.empty() && sqlite3_prepare_v2(sg.db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
        int64_t next_id = 1;
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          garage::Car car;
          car.id = col_i64(st.st, c_id, next_id);
          car.car_id = col_i64(st.st, c_car, 0);
          car.performance_index = col_f64(st.st, c_pi, 0.5);
          car.class_id = static_cast<int>(col_i64(st.st, c_cls, 3));
          car.colour = static_cast<int>(col_i64(st.st, c_col, 0));
          car.is_prize = (col_i64(st.st, c_prize, 0) != 0);
          if (car.car_id > 0) {
            out.garage.last_id = std::max(out.garage.last_id, car.id);
            if (out.garage.selected == 0) out.garage.selected = car.id;
            out.garage.cars.push_back(std::move(car));
            next_id = std::max(next_id, out.garage.last_id + 1);
          }
        }
        if (notes) notes->push_back("Imported " + std::to_string(out.garage.cars.size()) + " FH2 garage car(s)");
      }
    }
    // Perks
    if (const std::string tbl = find_any_table({"Career_Perks", "Perks", "PlayerPerks"}); !tbl.empty()) {
      ColSelector columns(shift::catalog::list_table_columns(sg.db, "main", tbl));
      const int c_id = columns.pick({"PerkId", "Id"});
      const int c_unl = columns.pick({"Unlocked", "IsUnlocked", "Owned"});
      StmtGuard st;
      if (const std::string sql = columns.build_select(tbl);
          !sql.empty() && sqlite3_prepare_v2(sg.db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          const int pid = static_cast<int>(col_i64(st.st, c_id, -1));
          const bool unlocked = (c_unl < 0) || (col_i64(st.st, c_unl, 1) != 0);
          if (unlocked && pid >= 0 && pid < 25) {
            out.perks_mask |= (1u << static_cast<uint32_t>(pid));
          }
        }
      }
    }
    // Bonus boards
    if (const std::string tbl = find_any_table({"Career_BonusBoards", "BonusBoards", "Boards"}); !tbl.empty()) {
      ColSelector columns(shift::catalog::list_table_columns(sg.db, "main", tbl));
      const int c_id = columns.pick({"BoardId", "Id"});
      const int c_sm = columns.pick({"Smashed", "Found", "Collected"});
      StmtGuard st;
      if (const std::string sql = columns.build_select(tbl);
          !sql.empty() && sqlite3_prepare_v2(sg.db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          const int bid = static_cast<int>(col_i64(st.st, c_id, -1));
          const bool smashed = (c_sm < 0) || (col_i64(st.st, c_sm, 1) != 0);
          if (smashed && bid >= 0 && static_cast<size_t>(bid) < out.bonus_boards_smashed.size()) {
            out.bonus_boards_smashed[static_cast<size_t>(bid)] = 1u;
          }
        }
      }
    }
    // Barn finds
    if (const std::string tbl = find_any_table({"Career_BarnFinds", "BarnFinds", "BarnfindState"}); !tbl.empty()) {
      ColSelector columns(shift::catalog::list_table_columns(sg.db, "main", tbl));
      const int c_id = columns.pick({"BarnId", "Id"}), c_st = columns.pick({"State", "Status"}),
                c_dist = columns.pick({"FoundAt", "RestoreProgress"});
      StmtGuard st;
      if (const std::string sql = columns.build_select(tbl);
          !sql.empty() && sqlite3_prepare_v2(sg.db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          const int st_val = static_cast<int>(col_i64(st.st, c_st, 0));
          out.barns.push_back(
              {static_cast<int>(col_i64(st.st, c_id, 0)),
               static_cast<Fh2BarnState>(std::clamp(st_val, 0, static_cast<int>(Fh2BarnState::kCollected))),
               col_f64(st.st, c_dist, 0.0)});
        }
      }
    }
    // Individual RoadTripEventProgress rows carry no championship completion flag.
    if (const auto tbl = find_any_table({"Career_Championships", "Championships", "SeriesProgress"}); !tbl.empty()) {
      ColSelector columns(shift::catalog::list_table_columns(sg.db, "main", tbl));
      const int c_id = columns.pick({"ChampionshipId", "SeriesId", "Id"}),
                c_done = columns.pick({"Completed", "Finished"}), c_won = columns.pick({"Won", "BestPlace", "Place"});
      StmtGuard st;
      if (const std::string sql = columns.build_select(tbl);
          !sql.empty() && sqlite3_prepare_v2(sg.db, sql.c_str(), -1, &st.st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st.st) == SQLITE_ROW) {
          const int64_t cid = col_i64(st.st, c_id, 0);
          if (cid <= 0) continue;
          const int64_t place = (c_won >= 0) ? col_i64(st.st, c_won, 0) : 0;
          if ((c_done >= 0) ? (col_i64(st.st, c_done, 1) != 0) : (c_won < 0 || place > 0))
            out.completed_championships.insert(cid);
          if (place == 1) out.won_championships.insert(cid);
        }
      }
    }
    import_retail_m4_sqlite_tables(sg.db, tables, out);
  }
  return true;
}

profile::ProfileImportResult LavenderShiftProfileImporter::import_read_only(const fs::path& export_dir) const {
  profile::ProfileImportResult res{};
  res.source_game_id = "fh2";
  res.target_game_id = "fh2";
  Fh2SaveState fh2_state{};
  if (!import_to_fh2_state(export_dir, fh2_state, &res.notes, &res.error)) {
    res.ok = false;
    return res;
  }
  res.ok = true;
  res.save.car = fh2_state.active_car_media;
  res.save.credits = fh2_state.credits;
  res.save.driver_xp = fh2_state.driver_xp;
  res.save.level = fh2_state.driver_level;
  res.save.wristband_points = fh2_state.wristband_tier;
  res.save.total_distance = fh2_state.total_distance_m;
  res.save.owned_garage = !fh2_state.garage.cars.empty();
  for (const auto& c : fh2_state.garage.cars) {
    res.save.garage.push_back(static_cast<int>(c.car_id));
  }
  res.garage = std::move(fh2_state.garage);
  return res;
}

}  // namespace shift::games::fh2
