#include "games/fh2/fh2_catalog.h"

#include <sqlite3.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <unordered_map>

#include "audio/xml.h"
#include "profile/forza_profile_helpers.h"
#include "shift/catalog/sqlite_columns.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/archive_text.h"

namespace shift::games::fh2 {
namespace {

using SqliteGuard = profile::SqliteDbGuard;
using StmtGuard = profile::SqliteStmtGuard;
using shift::catalog::col_f64;
using shift::catalog::col_i64;
using shift::catalog::col_text;
using shift::catalog::ColSelector;
using shift::catalog::deserialize_into;
using shift::catalog::list_table_columns;
using shift::core::lower_ascii;

std::map<std::string, race::NamedPlacement> build_activity_placements(
    const std::map<std::string, Fh2GameObjPlacement>& game_objects, const freeroam::SpeedActivitiesData& speed_data) {
  std::map<std::string, race::NamedPlacement> out;
  for (const auto& [k, v] : game_objects) out[k] = {v.position, v.yaw_rad};
  for (const auto& t : speed_data.traps) out[lower_ascii(t.id)] = {t.gate.center, 0.0};
  for (const auto& z : speed_data.zones) out[lower_ascii(z.id)] = {z.midpoint, 0.0};
  return out;
}

void parse_event_activations(std::string_view xml, const std::map<std::string, Fh2GameObjPlacement>& objects,
                             const std::unordered_map<int, Fh2EventTriggerDef>& db_events,
                             std::vector<Fh2EventTriggerDef>& out) {
  out.clear();
  audio::XmlNode root;
  if (!audio::parse_xml(xml, root, nullptr)) return;
  for (const auto& act : root.children) {
    if (!audio::iequals(act.attr("type"), "ActivityCareerEventActivation")) continue;
    const auto* trigger = act.child("TriggerZone");
    if (!trigger) continue;
    const std::string low = lower_ascii(act.attr("name"));
    if (low.size() < 2u || low[0] != 'e') continue;
    int eid = 0;
    const auto [end, error] = std::from_chars(low.data() + 1, low.data() + low.size(), eid);
    if (error != std::errc{} || end != low.data() + low.size() || eid <= 0) continue;
    const auto data = db_events.find(eid);
    const auto obj = objects.find(lower_ascii(trigger->attr("object")));
    if (data == db_events.end() || obj == objects.end()) continue;
    auto ev = data->second;
    ev.position = obj->second.position;
    ev.radius_m = trigger->number("radius", 0.0);
    ev.max_mph = trigger->number("maxMPH", 0.0);
    out.push_back(std::move(ev));
  }
  std::ranges::sort(out, {}, &Fh2EventTriggerDef::event_id);
}

void read_sqlite_event_table(sqlite3* db, const std::string& tbl,
                             const std::unordered_map<int, std::pair<std::string, int>>& track_meta, Fh2Catalog& cat,
                             std::unordered_map<int, Fh2EventTriggerDef>& db_events,
                             const std::unordered_map<int64_t, int64_t>* set_to_dest = nullptr) {
  if (tbl.empty()) return;
  ColSelector sel(list_table_columns(db, "main", tbl));
  const int c_id = sel.pick({"EventId", "Id", "DestinationEventId"});
  const int c_nm = sel.pick({"DisplayName", "Name", "EventName", "Title", "StringId"});
  const int c_rt = sel.pick({"TrackRouteId", "RouteId"}), c_tr = sel.pick({"TrackId"});
  const int c_lp = sel.pick({"Laps", "NumLaps", "LapCount"});
  const int c_ch = sel.pick({"ChampionshipId", "MultiStageSeriesEventId", "DestinationEventSetId", "EventSetId"});
  const int c_tod = sel.pick({"TimeOfDayStart", "TimeOfDay", "StartTime"});
  const int c_rtet = sel.pick({"RoadTripEventType"}), c_image = sel.pick({"ImagePath"});
  StmtGuard sg;
  const std::string sql = sel.build_select(tbl);
  if (sql.empty() || sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) return;
  while (sqlite3_step(sg.st) == SQLITE_ROW) {
    const int eid = int(col_i64(sg.st, c_id, 0));
    if (eid <= 0) continue;
    auto& ev = db_events[eid];
    ev.event_id = eid;
    if (set_to_dest) ev.ticket_image_key = col_text(sg.st, c_image);
    if (const std::string nm = col_text(sg.st, c_nm); !nm.empty()) ev.event_name = nm;
    if (const int rt = int(col_i64(sg.st, c_rt, 0)); rt > 0) ev.route_id = rt;
    if (auto it = track_meta.find(int(col_i64(sg.st, c_tr, 0))); it != track_meta.end()) {
      if (ev.event_name.empty()) ev.event_name = it->second.first;
      if (ev.route_id <= 0 && it->second.second > 0) ev.route_id = it->second.second;
    }
    if (const int lp = int(col_i64(sg.st, c_lp, 0)); lp > 0) ev.laps = lp;
    if (const double tod = col_f64(sg.st, c_tod, 0.0); tod > 0.0) ev.tod_start_s = tod;
    if (set_to_dest && c_ch >= 0 && col_i64(sg.st, c_rtet, 0) != 2) {
      if (auto dit = set_to_dest->find(col_i64(sg.st, c_ch, -1)); dit != set_to_dest->end()) {
        const auto hub = std::ranges::find(cat.hubs, dit->second, &Fh2DestinationHub::id);
        if (hub != cat.hubs.end() && std::ranges::find(hub->event_ids, eid) == hub->event_ids.end())
          hub->event_ids.push_back(eid);
      }
    }
  }
}

std::string find_sqlite_table(const std::unordered_map<std::string, std::string>& tables, Fh2Catalog& cat,
                              std::string_view name) {
  const auto it = tables.find(lower_ascii(name));
  if (it == tables.end()) return {};
  cat.stats.found_tables.push_back(it->second);
  ++cat.stats.db_tables_found;
  return it->second;
}

void load_sqlite_events(sqlite3* db, const std::unordered_map<std::string, std::string>& tables, Fh2Catalog& cat,
                        std::unordered_map<int, Fh2EventTriggerDef>& db_events) {
  std::unordered_map<int, std::pair<std::string, int>> track_meta;
  if (const std::string tbl = find_sqlite_table(tables, cat, "Tracks"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, "main", tbl));
    const int c_id = sel.pick({"Id", "TrackId"}), c_nm = sel.pick({"DisplayName", "Name", "TrackName"});
    const int c_rt = sel.pick({"RouteId", "TrackRouteId", "RibbonId"});
    StmtGuard sg;
    if (const std::string sql = sel.build_select(tbl);
        !sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(sg.st) == SQLITE_ROW)
        if (const int tid = int(col_i64(sg.st, c_id, 0)); tid > 0)
          track_meta[tid] = {col_text(sg.st, c_nm), int(col_i64(sg.st, c_rt, 0))};
    }
  }
  std::unordered_map<int64_t, int64_t> set_to_dest;
  if (const std::string tbl = find_sqlite_table(tables, cat, "DestinationEventSets"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, "main", tbl));
    const int c_id = sel.pick({"Id", "DestinationEventSetId", "EventSetId"});
    const int c_dest = sel.pick({"DestinationId", "DestinationLocationId", "RoadTripLocationId", "LocationId"});
    StmtGuard sg;
    if (const std::string sql = sel.build_select(tbl);
        !sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(sg.st) == SQLITE_ROW)
        if (const int64_t sid = col_i64(sg.st, c_id, -1), did = col_i64(sg.st, c_dest, -1); sid >= 0 && did > 0)
          set_to_dest[sid] = did;
    }
  }
  read_sqlite_event_table(db, find_sqlite_table(tables, cat, "Events"), track_meta, cat, db_events);
  read_sqlite_event_table(db, find_sqlite_table(tables, cat, "DestinationEvents"), track_meta, cat, db_events,
                          &set_to_dest);
}

void record_destination_showcase_row(sqlite3_stmt* st, int id, int set, const Fh2EventTriggerDef& ev, Fh2Catalog& cat) {
  Fh2ShowcaseSpec sc{};
  sc.event_id = id;
  sc.destination_event_set_id = set;
  sc.track_id = sqlite3_column_int(st, 11);
  sc.route_id = ev.route_id;
  sc.route_length_m = sqlite3_column_int(st, 10);
  sc.player_car_id = col_i64(st, 12, 0);
  if (const auto* hub = cat.find_hub_by_id(sqlite3_column_int(st, 2))) sc.hub = hub->display_name;
  for (size_t i = 0; i < cat.road_trips.size(); ++i)
    if (cat.road_trips[i].event_set_id == set) sc.itinerary_destination_order = static_cast<int>(i + 1u);
  apply_fh2_showcase_metadata(sc);
  if (!cat.find_showcase_by_event_id(id)) cat.showcases.push_back(std::move(sc));
}

bool load_destination_championships(sqlite3* db, Fh2Catalog& cat, std::unordered_map<int, Fh2EventTriggerDef>& events) {
  const bool trophies =
      ColSelector(list_table_columns(db, "main", "DestinationEventSets")).pick({"TrophiesRequired"}) >= 0;
  ColSelector tracks(list_table_columns(db, "main", "Tracks"));
  const bool ribbon = tracks.pick({"RibbonConfiguration"}) >= 0, length = tracks.pick({"Length"}) >= 0;
  ColSelector dest_cols(list_table_columns(db, "main", "DestinationEvents"));
  const bool has_car = dest_cols.pick({"PlayerCarId"}) >= 0, has_sponsor = dest_cols.pick({"SponsorshipDealID"}) >= 0;
  const std::string sql =
      "SELECT d.EventId,s.Id,s.DestinationId,d.RoadTripEventType,r.NumLaps,t.RouteId,r.RaceModeId,e.CashPrize," +
      std::string(trophies ? "s.TrophiesRequired," : "0,") + (ribbon ? "t.RibbonConfiguration IN (2,3,4,6,8)," : "0,") +
      (length ? "t.Length," : "0,") + "r.TrackId," + (has_car ? "d.PlayerCarId," : "0,") +
      (has_sponsor ? "d.SponsorshipDealID " : "0 ") +
      "FROM DestinationEvents d LEFT JOIN DestinationEventSets s ON s.Id=d.DestinationEventSetId "
      "JOIN Races r ON r.EventId=d.EventId JOIN Tracks t ON t.Id=r.TrackId JOIN Events e ON e.Id=d.EventId "
      "WHERE d.EventId>0 AND t.RouteId>0 ORDER BY d.Id";
  StmtGuard rows;
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &rows.st, nullptr) != SQLITE_OK) return false;

  std::map<int64_t, Fh2ChampionshipDef> sets;
  while (sqlite3_step(rows.st) == SQLITE_ROW) {
    const int id = sqlite3_column_int(rows.st, 0), set = sqlite3_column_int(rows.st, 1);
    auto& ev = events[id];
    ev.destination_event_set_id = set;
    ev.road_trip_event_type = static_cast<Fh2RoadTripEventType>(sqlite3_column_int(rows.st, 3));
    ev.route_id = sqlite3_column_int(rows.st, 5);
    ev.laps = std::max(1, sqlite3_column_int(rows.st, 4));
    ev.sponsorship_deal_id = col_i64(rows.st, 13, 0);
    if (ev.road_trip_event_type == Fh2RoadTripEventType::kHeats) {
      cat.opening_heat_event_id = id;
      ev.map_activity_type = "race";
      continue;
    }
    if (ev.road_trip_event_type == Fh2RoadTripEventType::kShowcase) {
      record_destination_showcase_row(rows.st, id, set, ev, cat);
      continue;
    }
    const bool finale = ev.road_trip_event_type == Fh2RoadTripEventType::kFinale;
    if (!finale && ev.road_trip_event_type != Fh2RoadTripEventType::kCareerRace) continue;
    const auto* hub = cat.find_hub_by_id(sqlite3_column_int(rows.st, 2));
    if ((!hub || set <= 0) && !finale) continue;
    auto& ch = sets.try_emplace(finale ? -id : set, finale ? id : set, hub ? hub->id : 0, 0,
                                finale ? "Horizon Finale" : hub->display_name, finale)
                   .first->second;
    ch.destination_event_set_id = set;
    ch.trophies_required = finale ? 0 : sqlite3_column_int(rows.st, 8);
    if (std::ranges::find(ch.stages, id, &Fh2RaceStageDef::id) != ch.stages.end()) continue;
    const int mode = sqlite3_column_int(rows.st, 6);
    ev.map_activity_type = mode == 1 ? "streetrace" : "race";
    const char* type = mode == 1 ? "Street" : mode == 2 ? "CrossCountry" : ev.laps > 1 ? "Circuit" : "Sprint";
    Fh2RaceStageDef st{id, ch.id, int(ch.stages.size()), finale ? ch.name : ev.event_name, type, ev.laps, ev.route_id};
    if (!finale && length) {
      const auto award = cat.economy.finish_award(sqlite3_column_int(rows.st, 10), ev.laps);
      st.base_credits = award.credits;
      st.base_xp = award.xp;
      st.distance_award = true;
    } else {
      st.base_credits = std::max<int64_t>(st.base_credits, col_i64(rows.st, 7, 0));
    }
    st.ticket_image_key = ev.ticket_image_key;
    st.point_to_point = sqlite3_column_int(rows.st, 9) != 0;
    st.sponsorship_deal_id = ev.sponsorship_deal_id;
    ch.stages.push_back(std::move(st));
    if (finale) cat.championships.push_back(ch);
  }
  for (const auto& [set, ch] : sets) {
    if (ch.is_finale || (trophies && (ch.trophies_required < 1 || ch.trophies_required > int(ch.stages.size()))))
      continue;
    for (const auto& bucket : cat.car_buckets) {
      if (!bucket.is_division() || bucket.id <= 0 || bucket.id >= 100) continue;
      auto entry = ch;
      entry.id = 10000 + set * 100 + bucket.id;
      entry.car_bucket_id = bucket.id;
      for (auto& st : entry.stages) st.championship_id = entry.id;
      cat.championships.push_back(std::move(entry));
    }
  }
  return std::ranges::any_of(cat.championships, [](const auto& ch) { return !ch.is_finale; });
}

void load_showcase_reward_cars(sqlite3* db, const std::unordered_map<std::string, std::string>& tables,
                               Fh2Catalog& cat) {
  if (const std::string tbl = find_sqlite_table(tables, cat, "Rewards_EventCars"); !tbl.empty()) {
    ColSelector sel(list_table_columns(db, "main", tbl));
    const int c_ev = sel.pick({"EventId"}), c_car = sel.pick({"CarId"}), c_col = sel.pick({"ColorIndex"});
    const int c_place = sel.pick({"MinFinishPlace"});
    StmtGuard sg;
    if (const std::string sql = sel.build_select(tbl);
        !sql.empty() && sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(sg.st) == SQLITE_ROW) {
        const int eid = static_cast<int>(col_i64(sg.st, c_ev, 0));
        const int64_t cid = col_i64(sg.st, c_car, 0);
        if (eid <= 0 || cid <= 0) continue;
        for (auto& sc : cat.showcases) {
          if (sc.event_id != eid) continue;
          sc.reward_car_id = cid;
          sc.reward_color_index = static_cast<int>(col_i64(sg.st, c_col, 1));
          sc.reward_min_finish_place = std::max(1, static_cast<int>(col_i64(sg.st, c_place, 1)));
        }
      }
    }
  }
  if (const std::string tbl = find_sqlite_table(tables, cat, "Data_Car"); !tbl.empty() && !cat.showcases.empty()) {
    StmtGuard sg;
    if (sqlite3_prepare_v2(db, "SELECT Id,MediaName FROM Data_Car", -1, &sg.st, nullptr) == SQLITE_OK) {
      while (sqlite3_step(sg.st) == SQLITE_ROW) {
        const int64_t cid = col_i64(sg.st, 0, 0);
        const std::string media = col_text(sg.st, 1);
        for (auto& sc : cat.showcases)
          if (sc.player_car_id == cid && !media.empty()) sc.player_car_media = media;
      }
    }
  }
}

void merge_airborne_xml_specs(std::vector<Fh2ShowcaseSpec>& xml_specs, std::vector<Fh2ShowcaseSpec>& showcases) {
  if (showcases.empty()) {
    for (auto& sp : xml_specs)
      if (sp.event_id == 561 || sp.event_id == 544 || sp.event_id == 92 || sp.event_id == 210)
        showcases.push_back(std::move(sp));
    return;
  }
  for (const auto& sp : xml_specs) {
    for (auto& dst : showcases) {
      if (dst.event_id != sp.event_id) continue;
      dst.ref_name = sp.ref_name;
      if (!sp.pgeo_stem.empty()) dst.pgeo_stem = sp.pgeo_stem;
      if (!sp.anim_in_race.empty()) dst.anim_in_race = sp.anim_in_race;
      if (!sp.pilot_name_ids.empty()) dst.pilot_name_ids = sp.pilot_name_ids;
      if (!sp.vehicle_name_ids.empty()) dst.vehicle_name_ids = sp.vehicle_name_ids;
      dst.in_race_anim_cross_start_time = sp.in_race_anim_cross_start_time;
      dst.in_race_anim_cross_finish_time = sp.in_race_anim_cross_finish_time;
      if (sp.duration_s > 1.0) dst.duration_s = sp.duration_s;
      dst.timing_checkpoints = sp.timing_checkpoints;
    }
  }
}

void load_sqlite_hubs(sqlite3* db, const std::string& tbl, Fh2Catalog& cat) {
  if (tbl.empty()) return;
  ColSelector sel(list_table_columns(db, "main", tbl));
  const int c_id = sel.pick({"Id", "LocationId", "RoadTripLocationId"});
  const int c_name = sel.pick({"DisplayName", "Name", "LocationName", "MediaName", "StringId"});
  const int c_img = sel.pick({"ImagePath"}), c_lt = sel.pick({"LocationType"});
  const int c_x = sel.pick({"PosX", "X", "WorldX"}), c_y = sel.pick({"PosY", "Y", "WorldY"});
  const int c_z = sel.pick({"PosZ", "Z", "WorldZ"}), c_rad = sel.pick({"Radius", "TriggerRadius"});
  StmtGuard sg;
  if (const std::string sql = sel.build_select(tbl);
      sql.empty() || sqlite3_prepare_v2(db, sql.c_str(), -1, &sg.st, nullptr) != SQLITE_OK) {
    return;
  }
  for (int64_t seq = 1; sqlite3_step(sg.st) == SQLITE_ROW; ++seq) {
    Fh2DestinationHub hub;
    hub.id = col_i64(sg.st, c_id, seq);
    const std::string img = col_text(sg.st, c_img);
    hub.display_name = col_text(sg.st, c_name);
    hub.key = detail::normalize_hub_alias(!img.empty() ? img : hub.display_name);
    if ((c_lt >= 0 && col_i64(sg.st, c_lt, 1) == 0) || hub.key == "festival") continue;
    if (hub.display_name.empty() || hub.display_name.rfind("_&", 0) == 0)
      hub.display_name = hub.key == "nice" ? "Nice Masséna" : detail::humanize_id(hub.key, img);
    hub.position = {col_f64(sg.st, c_x, 0.0), col_f64(sg.st, c_y, 0.0), col_f64(sg.st, c_z, 0.0)};
    hub.radius_m = std::max(30.0, col_f64(sg.st, c_rad, 140.0));
    hub.is_festival_central = (hub.key.find("nice") != std::string::npos || (c_lt < 0 && seq == 1));
    cat.hubs.push_back(std::move(hub));
  }
}

void load_sqlite_tables(sqlite3* db, Fh2Catalog& cat, std::unordered_map<int, Fh2EventTriggerDef>& db_events) {
  const auto tables = profile::list_sqlite_tables_ci(db);
  const auto find_table = [&](std::string_view name) { return find_sqlite_table(tables, cat, name); };

  load_sqlite_hubs(db, find_table("RoadTripLocations"), cat);
  if (!find_table("RoadTrips").empty())
    race::load_road_trip_itinerary_sqlite(db, cat.road_trips, &cat.festival_return_trophies_required);
  if (const std::string tbl = find_table("CarBuckets"); !tbl.empty())
    race::load_car_buckets_sqlite(db, tbl, shift::data::restriction_rules_fh2(), cat.car_buckets);
  if (const std::string tbl = find_table("EventRestrictions"); !tbl.empty())
    race::load_event_restrictions_sqlite(db, tbl, shift::data::restriction_rules_fh2(), cat.event_restrictions);
  load_sqlite_events(db, tables, cat, db_events);

  const bool retail_destinations = load_destination_championships(db, cat, db_events);
  const std::string ms_events = find_table("MultiStageSeriesEvents"), ms_races = find_table("MultiStageSeriesRaces");
  if (!retail_destinations && (!ms_events.empty() || !ms_races.empty())) {
    std::map<int, std::pair<int, int>> ev_laps_routes;
    for (const auto& [eid, ev] : db_events) ev_laps_routes[eid] = {ev.laps, ev.route_id};
    race::load_multistage_series_sqlite(db, ms_events, ms_races, ev_laps_routes, cat.championships);
  }
  const std::string perk_unlock_tbl = find_table("NewProfile_PerkUnlock");
  if (const std::string tbl = find_table("Perks"); !tbl.empty())
    race::load_perks_sqlite(db, tbl, perk_unlock_tbl, cat.perks);
  if (const std::string tbl = find_table("Wristbands"); !tbl.empty())
    race::load_wristbands_sqlite(db, tbl, cat.wristbands);
  if (const std::string tbl = find_table("SponsorshipDeals"); !tbl.empty())
    race::load_sponsorship_deals_sqlite(db, tbl, shift::data::restriction_rules_fh2(), cat.sponsorship_deals);
  if (const std::string car_tbl = find_table("Data_Car"); !car_tbl.empty())
    race::load_car_media_map_sqlite(db, car_tbl, cat.car_media_by_id);
  if (const std::string tbl = find_table("BarnfindCars"); !tbl.empty())
    race::load_barn_find_cars_sqlite(db, tbl, cat.car_media_by_id, cat.barn_finds);
  load_showcase_reward_cars(db, tables, cat);
  (void)find_table("CarChallenges");
}

std::string load_gamemode_xml(const shift::vfs::VirtualFileSystem& vfs, const shift::vfs::StreamingZipArchive* gm_ptr,
                              std::string_view basename, Fh2Catalog& cat) {
  std::string matched;
  std::string text = read_archive_text(vfs, gm_ptr, basename, "media/gamemodes", &matched, "anthem");
  if (!text.empty()) {
    ++cat.stats.xml_files_loaded;
    cat.stats.loaded_xmls.push_back(matched);
  }
  return text;
}

void load_bucket_list_activities(const shift::vfs::VirtualFileSystem& vfs,
                                 const shift::vfs::StreamingZipArchive* gm_ptr,
                                 const std::vector<Fh2GameObjPlacement>& all_game_objs, Fh2Catalog& cat) {
  std::map<int, race::BucketListSlotTransform> slots;
  std::map<int, race::BucketListActivation> activations;
  std::string start_end_xml;
  for (std::string_view p : {"media/tracks/anthem/ribbon_00/bucket_challenges_startend_locations.xml",
                             "tracks/anthem/ribbon_00/bucket_challenges_startend_locations.xml"}) {
    if (std::vector<uint8_t> bytes; vfs.read_file(p, bytes) && !bytes.empty()) {
      start_end_xml.assign(bytes.begin(), bytes.end());
      ++cat.stats.xml_files_loaded;
      cat.stats.loaded_xmls.emplace_back(p);
      break;
    }
  }
  if (start_end_xml.empty())
    start_end_xml = load_gamemode_xml(vfs, gm_ptr, "Bucket_Challenges_StartEnd_Locations.xml", cat);
  const size_t slot_parsed = race::parse_bucket_list_transforms_xml(start_end_xml, slots);
  (void)race::parse_bucket_list_activations_xml(load_gamemode_xml(vfs, gm_ptr, "bucketlist_activations.xml", cat),
                                                activations);

  const auto targets = build_activity_placements(cat.game_objects, cat.speed_activities);
  std::vector<Fh2BucketListDef> retail_missions;
  for (std::string_view fn : {"mission_destinations.xml", "mission_prstunts.xml", "mission_skillmastery.xml",
                              "mission_speedstunts.xml", "mission_speedzones.xml"}) {
    if (const std::string xml = load_gamemode_xml(vfs, gm_ptr, fn, cat); !xml.empty()) {
      (void)race::parse_bucket_list_mission_xml(xml, cat.car_media_by_id, slots, activations, targets,
                                                cat.economy.bucket_list_cr_scalar, cat.economy.bucket_list_xp_scalar,
                                                retail_missions);
    }
  }
  if (!retail_missions.empty()) {
    cat.bucket_lists = std::move(retail_missions);
    cat.stats.bucket_transforms_parsed = slot_parsed;
    return;
  }
  detail::apply_bucket_slot_and_gameobj_markers(slots, all_game_objs, cat.bucket_lists,
                                                cat.stats.bucket_transforms_parsed);
}

void load_barn_find_tuning(const shift::vfs::VirtualFileSystem& vfs, Fh2Catalog& cat) {
  for (std::string_view p :
       {"media/gametunablesettings/globalregistry.xml", "gametunablesettings/globalregistry.xml"}) {
    if (std::vector<uint8_t> bytes; vfs.read_file(p, bytes) && !bytes.empty()) {
      (void)race::parse_barn_find_tuning_xml(
          std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), cat.barn_find_tuning);
      return;
    }
  }
}

void load_db_from_vfs(const shift::vfs::VirtualFileSystem& vfs, Fh2Catalog& cat,
                      std::unordered_map<int, Fh2EventTriggerDef>& db_events, std::string* error) {
  static constexpr std::array<std::string_view, 4> kDbPaths = {"media/db/gamedb.slt", "db/gamedb.slt",
                                                               "media/gamedb.slt", "gamedb.slt"};
  for (std::string_view p : kDbPaths) {
    std::vector<uint8_t> db_bytes;
    if (!vfs.read_file(p, db_bytes) || db_bytes.empty()) continue;
    SqliteGuard guard;
    if (sqlite3_open_v2(":memory:", &guard.db, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK &&
        deserialize_into(guard.db, "main", db_bytes, error)) {
      cat.stats.used_db = true;
      cat.levels.load_driver_levels(guard.db, 1);
      cat.levels.load_affinity_levels(guard.db);
      load_sqlite_tables(guard.db, cat, db_events);
      StmtGuard buckets;
      if (sqlite3_prepare_v2(guard.db, "SELECT CarId, CarBucket FROM Data_Car_Buckets", -1, &buckets.st, nullptr) ==
          SQLITE_OK) {
        while (sqlite3_step(buckets.st) == SQLITE_ROW)
          cat.car_bucket_ids.emplace(col_i64(buckets.st, 0), col_i64(buckets.st, 1));
      }
    }
    break;
  }
}

void load_gamemodes_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view gameobjs_xml,
                             const std::vector<Fh2GameObjPlacement>& all_game_objs,
                             const std::unordered_map<int, Fh2EventTriggerDef>& db_events, Fh2Catalog& cat) {
  shift::vfs::StreamingZipArchive gm_zip;
  const bool has_gm_zip =
      gm_zip.open(vfs, "media/gamemodes.zip", nullptr) || gm_zip.open(vfs, "gamemodes.zip", nullptr);
  if (has_gm_zip) cat.stats.used_gamemodes_zip = true;
  const shift::vfs::StreamingZipArchive* gm_ptr = has_gm_zip ? &gm_zip : nullptr;

  if (const std::string xml = load_gamemode_xml(vfs, gm_ptr, "Anthem/Anthem_DestinationAreas.xml", cat); !xml.empty())
    detail::parse_destination_xml(xml, cat.game_objects, cat.hubs, cat.festival_hub_triggers);
  if (const std::string xml = load_gamemode_xml(vfs, gm_ptr, "Anthem_DestinationHUB.xml", cat); !xml.empty())
    detail::parse_destination_xml(xml, cat.game_objects, cat.hubs, cat.festival_hub_triggers);
  if (const std::string xml = load_gamemode_xml(vfs, gm_ptr, "Anthem/career_event_activations.xml", cat); !xml.empty())
    parse_event_activations(xml, cat.game_objects, db_events, cat.event_triggers);

  load_bucket_list_activities(vfs, gm_ptr, all_game_objs, cat);

  if (const std::string xml = load_gamemode_xml(vfs, gm_ptr, "barnfinds.xml", cat); !xml.empty()) {
    const auto placements = build_activity_placements(cat.game_objects, {});
    (void)race::parse_barn_find_activities_xml(xml, placements, cat.car_media_by_id, cat.barn_finds);
  }
  const bool all_barns_placed = !cat.barn_finds.empty() && std::ranges::all_of(cat.barn_finds, [](const auto& b) {
    return std::hypot(b.position[0], b.position[2]) > 1.0;
  });
  if (all_barns_placed) {
    cat.stats.barns_from_gameobjs = cat.barn_finds.size();
  } else if (!all_game_objs.empty()) {
    detail::apply_gameobjs_barn_finds(all_game_objs, cat.barn_finds, cat.stats.barns_from_gameobjs);
  }

  if (const std::string xml = load_gamemode_xml(vfs, gm_ptr, "named_transforms.xml", cat); !xml.empty())
    (void)freeroam::club::parse_named_transforms(xml, cat.named_locations, nullptr);
  freeroam::club::Locations route_locations;
  if (freeroam::club::parse_named_transforms(
          read_archive_text(vfs, nullptr, "TrackRoute000.xml", "media/tracks/anthem/ribbon_00", nullptr, "anthem"),
          route_locations, nullptr)) {
    cat.named_locations.merge(route_locations);
  }

  const std::string speed_cam_xml = load_gamemode_xml(vfs, gm_ptr, "speed_camera.xml", cat);
  const std::string avg_speed_xml = load_gamemode_xml(vfs, gm_ptr, "average_speed.xml", cat);
  if ((!speed_cam_xml.empty() || !avg_speed_xml.empty()) && cat.speed_activities.traps.empty() &&
      cat.speed_activities.zones.empty() && !gameobjs_xml.empty()) {
    (void)freeroam::parse_speed_activities(speed_cam_xml, avg_speed_xml, gameobjs_xml, cat.speed_activities, nullptr);
  }
}

void load_car_challenges_from_vfs(const shift::vfs::VirtualFileSystem& vfs, Fh2Catalog& cat) {
  int64_t next_car_id = 1;
  auto push_entry = [&cat, &next_car_id](const std::string& label, const std::vector<uint8_t>& bytes, bool parse_id) {
    std::vector<freeroam::club::Challenge> parsed;
    if (bytes.empty() ||
        !freeroam::club::parse_challenges(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()),
                                          parsed, nullptr) ||
        parsed.empty()) {
      return;
    }
    Fh2CarChallengeEntry entry{next_car_id, label, label, std::move(parsed)};
    if (parse_id) {
      std::string stem = label;
      if (const size_t slash = stem.find_last_of("/\\"); slash != std::string::npos) stem = stem.substr(slash + 1);
      if (stem.size() > 4) stem.resize(stem.size() - 4);
      const std::string suffix = (lower_ascii(stem).rfind("carchallenges_", 0) == 0) ? stem.substr(14) : stem;
      char* end = nullptr;
      const long long id_val = std::strtoll(suffix.c_str(), &end, 10);
      if (end != suffix.c_str() && *end == '\0' && id_val > 0) {
        entry.car_id = static_cast<int64_t>(id_val);
        entry.car_media = "car_" + suffix;
      } else {
        entry.car_id = next_car_id++;
        entry.car_media = suffix;
      }
    } else {
      ++next_car_id;
    }
    cat.car_challenges.push_back(std::move(entry));
    ++cat.stats.xml_files_loaded;
    cat.stats.loaded_xmls.push_back(label);
  };
  shift::vfs::StreamingZipArchive cc_zip;
  if (cc_zip.open(vfs, "media/carchallenges.zip", nullptr) || cc_zip.open(vfs, "carchallenges.zip", nullptr)) {
    cat.stats.used_carchallenges_zip = true;
    for (const std::string& member : cc_zip.list_members_with_suffix(".xml")) {
      std::vector<uint8_t> bytes;
      if (cc_zip.read_member(member, bytes)) push_entry(member, bytes, true);
    }
    return;
  }
  for (const std::string& vpath : vfs.list_files("media/carchallenges")) {
    std::vector<uint8_t> bytes;
    if (shift::core::iends_with_ascii(vpath, ".xml") && vfs.read_file(vpath, bytes)) push_entry(vpath, bytes, false);
  }
}

const Fh2Catalog* g_active_fh2_catalog = nullptr;

template <typename T, typename Pred>
const T* find_in(const std::vector<T>& v, Pred&& pred) {
  for (const auto& x : v)
    if (pred(x)) return &x;
  return nullptr;
}

}  // namespace

bool Fh2Catalog::load_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string* error) {
  *this = Fh2Catalog{};
  std::unordered_map<int, Fh2EventTriggerDef> db_events;
  economy = race::OfflineEconomy::load(vfs);
  load_db_from_vfs(vfs, *this, db_events, error);

  std::string gameobjs_xml;
  std::vector<Fh2GameObjPlacement> all_game_objs;
  for (std::string_view p : {"media/tracks/anthem/ribbon_00/gameobjs.xml", "tracks/anthem/ribbon_00/gameobjs.xml"}) {
    std::vector<uint8_t> bytes;
    if (!vfs.read_file(p, bytes) || bytes.empty()) continue;
    gameobjs_xml.assign(bytes.begin(), bytes.end());
    if (detail::parse_gameobjs_xml(gameobjs_xml, all_game_objs, game_objects)) {
      stats.used_gameobjs_xml = true;
      stats.gameobjs_parsed = all_game_objs.size();
      ++stats.xml_files_loaded;
      stats.loaded_xmls.emplace_back(p);
      detail::extract_bonus_boards_from_gameobjs(all_game_objs, bonus_boards);
      stats.boards_from_gameobjs = bonus_boards.size();
      detail::extract_speed_activities_from_gameobjs(all_game_objs, speed_activities, stats.traps_from_gameobjs,
                                                     stats.zones_from_gameobjs);
    }
    break;
  }

  load_barn_find_tuning(vfs, *this);
  load_gamemodes_from_vfs(vfs, gameobjs_xml, all_game_objs, db_events, *this);

  for (std::string_view p : {"media/tracks/anthem/airborne_challenges.xml", "tracks/anthem/airborne_challenges.xml"}) {
    std::vector<uint8_t> ac_bytes;
    if (!vfs.read_file(p, ac_bytes) || ac_bytes.empty()) continue;
    std::vector<Fh2ShowcaseSpec> xml_specs;
    if (parse_fh2_airborne_challenges_xml(
            std::string_view(reinterpret_cast<const char*>(ac_bytes.data()), ac_bytes.size()), xml_specs, nullptr)) {
      stats.used_airborne_challenges_xml = true;
      ++stats.xml_files_loaded;
      stats.loaded_xmls.emplace_back(p);
      merge_airborne_xml_specs(xml_specs, showcases);
    }
    break;
  }

  load_car_challenges_from_vfs(vfs, *this);

  if (festival_hub_triggers.empty()) {
    festival_hub_triggers.push_back(
        Fh2DestinationHub{0, "festival", "Horizon Festival", kFestivalHubAnchor, 350.0, 25.0, 50.0, true, 0});
  }
  for (auto& ch : championships) std::ranges::stable_sort(ch.stages, {}, &Fh2RaceStageDef::stage_index);
  std::ranges::sort(bucket_lists, {}, &Fh2BucketListDef::id);
  race::populate_default_perks_grid(perks);
  race::populate_default_wristbands(wristbands);
  return true;
}

void Fh2Catalog::set_active_catalog(const Fh2Catalog* cat) {
  g_active_fh2_catalog = cat;
}
const Fh2Catalog* Fh2Catalog::active_catalog() {
  return g_active_fh2_catalog;
}

const Fh2Catalog& Fh2Catalog::active_or_canonical() {
  if (g_active_fh2_catalog) return *g_active_fh2_catalog;
  static const Fh2Catalog kMinimal = [] {
    Fh2Catalog cat;
    cat.festival_hub_triggers.push_back(
        Fh2DestinationHub{0, "festival", "Horizon Festival", kFestivalHubAnchor, 350.0, 25.0, 50.0, true, 0});
    return cat;
  }();
  return kMinimal;
}

const Fh2DestinationHub* Fh2Catalog::find_hub_by_id(int64_t id) const {
  return find_in(hubs, [id](const auto& h) { return h.id == id; });
}
const Fh2DestinationHub* Fh2Catalog::find_hub_by_key(std::string_view key) const {
  const std::string k = detail::normalize_hub_alias(key);
  return find_in(hubs, [&k](const auto& h) { return h.key == k; });
}
const Fh2GameObjPlacement* Fh2Catalog::find_game_obj(std::string_view gameplay_id) const {
  const auto it = game_objects.find(lower_ascii(gameplay_id));
  return it != game_objects.end() ? &it->second : nullptr;
}
const freeroam::club::Location* Fh2Catalog::find_destination_exit(std::string_view hub_key) const {
  constexpr std::string_view prefix = "destination_car_place_exit_locator_";
  for (const auto& [key, location] : named_locations)
    if (key.starts_with(prefix) && detail::normalize_hub_alias(std::string_view(key).substr(prefix.size())) == hub_key)
      return &location;
  return nullptr;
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
const Fh2SponsorshipDealDef* Fh2Catalog::find_sponsorship_deal(int64_t id) const {
  return find_in(sponsorship_deals, [id](const auto& s) { return s.id == id; });
}
const Fh2ShowcaseSpec* Fh2Catalog::find_showcase_by_event_id(int event_id) const {
  return find_in(showcases, [event_id](const auto& s) { return s.event_id == event_id; });
}

}  // namespace shift::games::fh2
