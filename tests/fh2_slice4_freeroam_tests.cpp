#include <sqlite3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "audio/fmod_session_engine.h"
#include "fh2_test_fixtures.h"
#include "freeroam/board_smash.h"
#include "freeroam/fast_travel.h"
#include "games/fh2/fh2_collectibles.h"
#include "games/fh2/fh2_save.h"
#include "games/fh2/fh2_session.h"
#include "shift/vfs/vfs.h"

namespace {

int g_fails = 0;

void check_impl(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL [line %d]: %s\n", line, expr);
    ++g_fails;
  }
}

#define CHECK(expr) check_impl(static_cast<bool>(expr), #expr, __LINE__)

std::filesystem::path make_temp_state_dir(const char* tag) {
  const auto dir = std::filesystem::temp_directory_path() / ("shift_fh2_slice4_" + std::string(tag));
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  return dir;
}

void check_championship_replays_after_reload(const shift::vfs::VirtualFileSystem& vfs) {
  namespace fh2 = shift::games::fh2;
  const auto state_dir = make_temp_state_dir("championship_replays");
  fh2::Fh2SaveState seed;
  seed.road_trip.finale_unlocked = true;
  CHECK(fh2::save_fh2_state(state_dir, seed));
  fh2::Fh2OpenWorldSession session;
  if (!session.init(vfs, state_dir)) {
    CHECK(false);
    return;
  }
  const auto& championships = session.catalog().championships;
  const auto finale = std::ranges::find(championships, true, &fh2::Fh2ChampionshipDef::is_finale);
  const auto regular = std::ranges::find(championships, false, &fh2::Fh2ChampionshipDef::is_finale);
  CHECK(finale != championships.end() && regular != championships.end());
  if (finale == championships.end() || regular == championships.end()) return;
  const auto finish = [](fh2::Fh2OpenWorldSession& career, int64_t id, int place, bool finale_replay) {
    const bool started = career.start_championship(id);
    CHECK(started);
    if (!started) return;
    const size_t stages = career.championship().total_stages();
    for (size_t i = 0; i < stages; ++i) {
      const auto payout = career.complete_championship_stage(place);
      CHECK((payout.credits > 0) == !finale_replay && (payout.xp > 0) == !finale_replay);
      CHECK(career.advance_championship_stage() == (i + 1 < stages));
    }
    const auto outcome = career.finalize_championship();
    const bool won = place == 1;
    CHECK(outcome.finished && outcome.won == won && outcome.trophy_awarded == (won && !finale_replay));
    CHECK((outcome.bonus_credits > 0) == !finale_replay && (outcome.bonus_xp > 0) == !finale_replay);
  };
  finish(session, finale->id, 8, false);
  finish(session, regular->id, 1, false);
  CHECK(session.progression().sponsor_progress().contains(81) && session.progression().sponsor_progress().at(81) == 2);
  CHECK(session.save());
  fh2::Fh2OpenWorldSession reloaded;
  CHECK(reloaded.init(vfs, state_dir));
  const auto sponsor_before = reloaded.progression().sponsor_progress();
  finish(reloaded, finale->id, 1, false);
  CHECK(reloaded.road_trip().state().finale_won);
  CHECK(reloaded.save());
  fh2::Fh2OpenWorldSession won;
  CHECK(won.init(vfs, state_dir));
  const auto credits = won.progression().credits();
  const auto xp = won.progression().driver_xp();
  finish(won, finale->id, 1, true);
  CHECK(won.progression().credits() == credits && won.progression().driver_xp() == xp);
  CHECK(regular->trophies_required == 4);
  CHECK(won.championship().destination_results().podiums(regular->destination_event_set_id) == 4);
  CHECK(!won.start_championship(regular->id));
  CHECK(won.progression().credits() == credits && won.progression().driver_xp() == xp);
  CHECK(won.progression().sponsor_progress() == sponsor_before);
  CHECK(!won.progression().sponsor_claimed().contains(81));
}

void check_legacy_destination_resume(const shift::vfs::VirtualFileSystem& vfs,
                                     const shift::games::fh2::Fh2Catalog& cat) {
  namespace fh2 = shift::games::fh2;
  const auto* hub = cat.find_hub_by_key("montellino");
  const auto series = std::ranges::find(cat.championships, 2, &fh2::Fh2ChampionshipDef::destination_event_set_id);
  CHECK(hub && series != cat.championships.end());
  if (!hub || series == cat.championships.end()) return;
  const auto state_dir = make_temp_state_dir("legacy_destinations");
  fh2::Fh2SaveState seed;
  const auto* other = cat.find_hub_by_key("nice");
  CHECK(other && hub != cat.hubs.data());
  if (!other || hub == cat.hubs.data()) return;
  seed.hubs.push_back({.hub_id = other->id, .key = hub->key, .championships_won = 2});
  seed.road_trip.active_hub_index = 0;
  seed.road_trip.convoy_arrived = true;
  seed.road_trip.road_trips_completed = 3;
  const auto check_reload = [&](int64_t expected_set, bool pending = false) {
    CHECK(fh2::save_fh2_state(state_dir, seed));
    fh2::Fh2OpenWorldSession loaded;
    CHECK(loaded.init(vfs, state_dir) && loaded.has_loaded_save());
    CHECK(loaded.road_trip().state().destination_event_set_id == expected_set);
    CHECK(loaded.championship().destination_results().podiums(expected_set) == 0);
    CHECK(loaded.road_trip().state().awaiting_choice() == pending);
    if (pending) loaded.road_trip().dismiss_choice();
    CHECK(loaded.save());
    fh2::Fh2OpenWorldSession continued;
    CHECK(continued.init(vfs, state_dir) && continued.has_loaded_save());
    CHECK(continued.road_trip().state().destination_event_set_id == expected_set);
    CHECK(!continued.road_trip().state().awaiting_choice());
    CHECK(loaded.road_trip().active_hub() && loaded.road_trip().active_hub()->key == hub->key);
    const auto& progress = loaded.road_trip().hub_progress();
    CHECK(progress[size_t(hub - cat.hubs.data())].championships_won == 2);
    CHECK(progress[size_t(other - cat.hubs.data())].championships_won == 0);
  };
  check_reload(3);
  // An explicit destination survives Continue until selected or backed out of.
  seed.road_trip.active_hub_index = int(hub - cat.hubs.data());
  seed.road_trip.destination_event_set_id = 3;
  check_reload(3, true);
  fh2::Fh2RoadTripDirector trip;
  trip.init(cat.hubs);
  trip.dismiss_choice();
  CHECK(trip.start_road_trip(seed.road_trip.active_hub_index, {}, nullptr, seed.road_trip.destination_event_set_id));
  CHECK(!trip.state().awaiting_choice());
  CHECK(trip.update_convoy({hub->position[0], hub->position[1], hub->position[2]}));
  CHECK(trip.state().awaiting_choice());
  seed.road_trip.active_hub_index = 0;
  seed.road_trip.destination_event_set_id = 0;
  fh2::Fh2ChampionshipSession championship;
  CHECK(championship.start(*series, nullptr, {}));
  (void)championship.complete_current_stage(2);
  seed.active_series = championship.checkpoint();
  check_reload(2);
  seed.active_series = {};
  seed.completed_championships = {402, 403, 408};
  check_reload(3);
  seed.completed_championships.insert(409);
  // Legacy event IDs can be non-podium finishes. Only a series ID proves completion.
  check_reload(3);
  // Two sets share this hub. Require both a saved visit and a matching mounted volume.
  seed.position = {710, 12, 90};
  check_reload(3);
  seed.completed_championships.insert(405);
  check_reload(2);
  seed.position[1] += 40;
  check_reload(3);
  const auto prior = std::ranges::find(cat.championships, 3, &fh2::Fh2ChampionshipDef::destination_event_set_id);
  CHECK(prior != cat.championships.end());
  if (prior == cat.championships.end()) return;
  seed.completed_championships.insert(prior->id);
  check_reload(2);
  seed.completed_championships.insert(series->id);
  check_reload(0);
  seed.road_trip.active = true;
  seed.road_trip.convoy_arrived = false;
  check_reload(0);
}

void check_destination_podiums(const shift::vfs::VirtualFileSystem& vfs) {
  namespace fh2 = shift::games::fh2;
  const auto dir = make_temp_state_dir("destination_podiums");
  fh2::Fh2OpenWorldSession career;
  CHECK(career.init(vfs, dir));
  const auto& catalog = career.catalog();
  const auto series = std::ranges::find(catalog.championships, 3, &fh2::Fh2ChampionshipDef::destination_event_set_id);
  CHECK(series != catalog.championships.end());
  if (series == catalog.championships.end()) return;
  auto& trip = career.road_trip();
  const auto hub = std::ranges::find(catalog.hubs, series->hub_id, &fh2::Fh2DestinationHub::id);
  CHECK(hub != catalog.hubs.end());
  if (hub == catalog.hubs.end()) return;
  const traffic::P3 pos{hub->position[0], hub->position[1], hub->position[2]};
  CHECK(trip.start_road_trip(int(hub - catalog.hubs.begin()), pos, nullptr, 3));
  CHECK(trip.update_convoy(pos));
  const auto id = series->id;
  auto finish = [&](fh2::Fh2OpenWorldSession& session, int event, int place, int expected) {
    auto& ch = session.championship();
    const auto* def = session.catalog().find_championship(id);
    CHECK(def && ch.start(*def, nullptr, {}, &vfs, nullptr, event));
    CHECK(ch.current_stage() && ch.current_stage()->id == event);
    CHECK(session.complete_championship_stage(place).place == place);
    CHECK(ch.destination_results().podiums(3) == expected);
    CHECK(session.advance_championship_stage() == (expected < 4));
    if (expected < 4) ch.suspend();
    CHECK(session.finalize_championship().finished == (expected == 4));
    CHECK(!session.finalize_championship().finished);
    ch.cancel();
    CHECK(session.save());
  };
  for (int event : {402, 403, 408, 409}) finish(career, event, 8, 0);
  CHECK(trip.total_championships_completed() == 0 && trip.state().destination_event_set_id == 3);
  finish(career, 408, 3, 1);
  finish(career, 408, 3, 1);
  finish(career, 408, 1, 1);
  finish(career, 408, 8, 1);
  fh2::Fh2OpenWorldSession resumed;
  CHECK(resumed.init(vfs, dir));
  const auto& ch = resumed.championship();
  CHECK(!ch.is_active() && ch.destination_results().best(3, 408) == 1);
  CHECK(ch.preferred_event(*series) == 402);
  const auto marker = std::ranges::find(catalog.event_triggers, 408, &fh2::Fh2EventTriggerDef::event_id);
  CHECK(marker != catalog.event_triggers.end() && resumed.destination_event_available(*marker, &*series));
  finish(resumed, 403, 2, 2);
  finish(resumed, 402, 3, 3);
  CHECK(ch.preferred_event(*series) == 409);
  finish(resumed, 409, 3, 4);
  CHECK(!resumed.start_championship(id));
  fh2::Fh2OpenWorldSession after;
  CHECK(after.init(vfs, dir));
  CHECK(after.road_trip().total_championships_completed() == 1);
  CHECK(after.road_trip().state().destination_event_set_id == 2);
  CHECK(marker != catalog.event_triggers.end() && !after.destination_event_available(*marker, &*series));
  CHECK(after.progression().credits() == resumed.progression().credits());
  CHECK(!after.start_championship(id));
}

void test_retail_destination_event_and_perk_schema() {
  namespace fh2 = shift::games::fh2;
  sqlite3* db = nullptr;
  const int open = sqlite3_open(":memory:", &db);
  CHECK(open == SQLITE_OK);
  if (open != SQLITE_OK) {
    sqlite3_close(db);
    return;
  }
  const char* sql = R"sql(
    CREATE TABLE RoadTripLocations(Id, Name, ImagePath);
    INSERT INTO RoadTripLocations VALUES (4, 'Nice', 'NiceMassena'), (7, 'Montellino', 'Montellino');
    CREATE TABLE RoadTrips(Id INT, Name TEXT, [Order] INT);
    INSERT INTO RoadTrips VALUES (1,'Tour',1);
    CREATE TABLE DestinationEventSets(Id INT, DestinationId INT, RoadTripId INT, [Order] INT, TrophiesRequired INT);
    INSERT INTO DestinationEventSets VALUES (1,4,1,1,4), (2,7,1,3,4), (3,7,1,2,4);
    CREATE TABLE CarBuckets(Id INT, Name TEXT, ParentBucketId INT);
    INSERT INTO CarBuckets VALUES (1,'Division',0);
    CREATE TABLE DestinationEvents(Id, DestinationEventSetId, EventId, RoadTripEventType);
    INSERT INTO DestinationEvents VALUES (1, 1, 301, 0), (2, 1, 302, 0), (3, 2, 401, 0),
                                         (4, 3, 402, 0), (5, 3, 403, 0), (6, 3, 404, 2),
                                         (7, 2, 405, 0), (8, 2, 406, 0), (9, 2, 407, 0),
                                         (10, 3, 408, 0), (11, 3, 409, 0), (12, 0, 201, 3);
    CREATE TABLE Events(Id, Name, CashPrize);
    INSERT INTO Events SELECT EventId,'Race '||EventId,20000 FROM DestinationEvents;
    CREATE TABLE Races(EventId, TrackId, NumLaps, RaceModeId);
    INSERT INTO Races SELECT Id,Id,1,CASE WHEN Id=301 THEN 1 ELSE 0 END FROM Events;
    CREATE TABLE Tracks(Id, RouteId);
    INSERT INTO Tracks SELECT Id,Id+1000 FROM Events;
    CREATE TABLE Perks(Id, SlotId, Name, DisplayName, Cost, Modifier, UnitType, FractionDigits, Description, LargeIcon);
    INSERT INTO Perks VALUES
      (100, 12, 'Chameleon', 'Perks:IDS_Chameleon', 1, 25, 'Percentage', 0,
       'Win {0} more Credits when you earn a new Wristband', 'Chameleon.tga'),
      (101, 17, 'It''s Not Easy Being Clean', 'Perks:IDS_CleanDriving', 1, 25, 'Percentage', 0,
       'Earn {0} more XP for Clean Racing', 'CleanDriving.tga'),
      (102, 22, 'Life in the Fast Lane', 'Perks:IDS_FastLane', 3, 10, 'Percentage', 0,
       'Permanent {0} increase in Event Finish XP', 'FastLane.tga');
    WITH RECURSIVE slots(n) AS (VALUES(0) UNION ALL SELECT n + 1 FROM slots WHERE n < 24)
    INSERT INTO Perks(Id, SlotId, Name, Cost) SELECT n, n, 'Perk ' || n, 1 FROM slots WHERE n NOT IN (12, 17, 22);
    CREATE TABLE NewProfile_PerkUnlock(UnlockId);
    INSERT INTO NewProfile_PerkUnlock VALUES (100), (101), (8), (13);
    CREATE TABLE SponsorshipDeals(Id, ObjectiveType, TargetCount);
    INSERT INTO SponsorshipDeals VALUES (81, 'championships', 3);
  )sql";
  CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
  auto mount = std::make_shared<shift::vfs::MemoryMount>("retail_schema_fixture");
  sqlite3_int64 size = 0;
  unsigned char* bytes = sqlite3_serialize(db, "main", &size, 0);
  CHECK(bytes != nullptr && size > 0);
  if (bytes && size > 0) mount->add_file("media/db/gamedb.slt", std::vector<uint8_t>(bytes, bytes + size));
  const std::string placements = R"(<GameObjs>
    <Obj1 GameplayID="e301"><Pos x="22" y="1" z="-430"/></Obj1>
    <Obj2 GameplayID="e404"><Pos x="140" y="2" z="-231"/></Obj2>
    <Obj3 GameplayID="montellino"><Pos x="140" y="2" z="-233"/></Obj3>
    <Obj4 GameplayID="e408"><Pos x="140" y="2" z="-240"/></Obj4>
    <Obj5 GameplayID="e405"><Pos x="710" y="12" z="90"/></Obj5>
  </GameObjs>)";
  mount->add_file("media/tracks/Anthem/Ribbon_00/GameObjs.xml",
                  std::vector<uint8_t>(placements.begin(), placements.end()));
  mount->add_text("media/gamemodes/Anthem/Anthem_DestinationAreas.xml", R"(<Activities><Activity>
    <AreaTriggerZone object="montellino" radius="100" maxMPH="80" requires_input="false"/>
    <RoadTrip locationId="7"/>
  </Activity></Activities>)");
  mount->add_text("media/gamemodes/Anthem/career_event_activations.xml", R"(<Activities>
    <Activity type="ActivityCareerEventActivation" name="e408"><TriggerZone object="e408" radius="30" maxMPH="150"/></Activity>
    <Activity type="ActivityCareerEventActivation" name="e405"><TriggerZone object="e405" radius="30" maxMPH="150"/></Activity>
    <Activity type="ActivityCareerEventActivation" name="e301"><TriggerZone object="e301" radius="30" maxMPH="150"/></Activity>
    <Activity type="ActivityCareerEventActivation" name="e404"><TriggerZone object="e404" radius="12" maxMPH="60"/></Activity>
  </Activities>)");
  sqlite3_free(bytes);
  sqlite3_close(db);

  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(std::move(mount), shift::vfs::MountLayer::kBaseDisc);
  fh2::Fh2Catalog catalog;
  CHECK(catalog.load_from_vfs(vfs) && catalog.stats.used_db);
  CHECK(std::ranges::none_of(catalog.championships, [](const auto& c) { return c.destination_event_set_id == 1; }));
  const auto race = std::ranges::find(catalog.event_triggers, 301, &fh2::Fh2EventTriggerDef::event_id);
  const auto showcase = std::ranges::find(catalog.event_triggers, 404, &fh2::Fh2EventTriggerDef::event_id);
  CHECK(race != catalog.event_triggers.end() && race->destination_event_set_id == 1 && race->route_id == 1301 &&
        race->road_trip_event_type == fh2::Fh2RoadTripEventType::kCareerRace && race->position[0] == 22 &&
        race->position[2] == -430 && race->map_activity_type == "streetrace" && race->radius_m == 30 &&
        race->max_mph == 150);
  CHECK(showcase != catalog.event_triggers.end() && showcase->destination_event_set_id == 3 &&
        showcase->route_id == 1404 && showcase->road_trip_event_type == fh2::Fh2RoadTripEventType::kShowcase);
  const auto* nice = catalog.find_hub_by_key("nice");
  const auto* montellino = catalog.find_hub_by_key("montellino");
  CHECK(nice && nice->event_ids.size() == 2);
  CHECK(montellino && montellino->event_ids.size() == 8);
  fh2::Fh2RoadTripDirector trip;
  trip.init(catalog.hubs);
  trip.restore_state({}, {}, {301, 302, 401, 404}, {301});
  if (nice) CHECK(trip.completed_destination_events(*nice) == 2);
  if (montellino) CHECK(trip.completed_destination_events(*montellino) == 1);
  check_legacy_destination_resume(vfs, catalog);
  check_destination_podiums(vfs);

  CHECK(catalog.perks.size() == 25u);
  const auto* chameleon = catalog.find_perk(12);
  CHECK(chameleon && chameleon->description == "Win {0} more Credits when you earn a new Wristband" &&
        chameleon->description_modifier == 25.0 && chameleon->modifier_unit == "Percentage" &&
        chameleon->large_icon == "Chameleon.tga");
  const auto* clean = catalog.find_perk(17);
  CHECK(clean && clean->description_modifier == 25.0 && clean->skill_point_cost == 1);
  const auto* fast_lane = catalog.find_perk(22);
  CHECK(fast_lane && fast_lane->description == "Permanent {0} increase in Event Finish XP" &&
        fast_lane->description_modifier == 10.0 && fast_lane->modifier_digits == 0 && fast_lane->skill_point_cost == 3);
  fh2::Fh2PerksTree perks;
  perks.init(catalog.perks);
  CHECK(perks.unlocked_count() == 4);
  int skill_points = 5;
  CHECK(perks.unlock(22, skill_points));
  CHECK(perks.unlocked_count() == 5 && skill_points == 2);
  check_championship_replays_after_reload(vfs);
}

void test_fast_travel_projects_hub_to_road_exit() {
  freeroam::club::Locations locs;
  CHECK(
      freeroam::club::parse_named_transforms("<TrackRoute><NamedTransforms><NamedTransform name='destination_exit'>"
                                             "<Transform pos.x='10' pos.y='0' pos.z='0' facing.x='-4' facing.z='0'/>"
                                             "</NamedTransform></NamedTransforms></TrackRoute>",
                                             locs, nullptr));
  const auto exit = locs.find("destination_exit");
  CHECK(exit != locs.end() && !exit->second.forward.empty());
  if (exit == locs.end() || exit->second.forward.empty()) return;
  traffic::NavMap map;
  map.nodes = {{0, -30, 0, 0}, {1, 30, 0, 0}};
  map.ways = {{2, 0, 1, 0}};
  map.way_nodes = {0, 1};
  map.keys = {"road_type"};
  map.values = {"b"};
  map.tags = {{0, 0}};
  traffic::Roads roads;
  roads.build(map);
  const auto pose = freeroam::project_hub_spawn_to_road(roads, {0.0, 1.0, 1.0}, 25.0, exit->second.forward.front());
  CHECK(pose && std::abs(pose->position[0]) < 0.001 && pose->position[2] < 0.0 && std::sin(pose->yaw_rad) < -0.999);
  CHECK(!freeroam::project_hub_spawn_to_road(roads, {0.0, 1.0, 30.0}, 25.0, exit->second.forward.front()));
}

void test_shared_board_smash_obb_and_impulse() {
  const freeroam::BoardHitBox board = freeroam::make_board_hitbox_from_yaw(100.0, 50.0, 200.0, 0.0);

  // Direct moving hit smashes cleanly.
  freeroam::SweptCarFootprint car_hit{100.0, 50.5, 199.0, 0.0, 1.0, 0.95, 2.25, 25.0, 0.4};
  CHECK(freeroam::test_board_obb_hit(car_hit, board));

  // Fast car that stepped past board center within the tick still hits via backward motion sweep.
  freeroam::SweptCarFootprint car_fast{100.0, 50.2, 203.2, 0.0, 1.0, 0.95, 2.25, 65.0, 4.5};
  CHECK(freeroam::test_board_obb_hit(car_fast, board));

  // Vertical terrace/overpass separation (5.9 m > 3.5 m tolerance, e.g. Sisteron y=73.7 vs road y=67.8) must NOT hit.
  freeroam::SweptCarFootprint car_below{100.0, 44.1, 200.0, 0.0, 1.0, 0.95, 2.25, 30.0, 0.5};
  CHECK(!freeroam::test_board_obb_hit(car_below, board));

  // Nearly stationary car below break speed threshold must NOT smash.
  freeroam::SweptCarFootprint car_idle{100.0, 50.0, 200.0, 0.0, 1.0, 0.95, 2.25, 0.05, 0.0};
  CHECK(!freeroam::test_board_obb_hit(car_idle, board));

  // Break deceleration impulse opposes velocity and scales with 20 kg board mass.
  const auto imp = freeroam::compute_board_break_impulse({20.0, 0.0, 10.0}, 1500.0);
  CHECK(imp[0] < -200.0 && imp[2] < -100.0 && std::fabs(imp[1]) < 1e-9);
  const auto zero_imp = freeroam::compute_board_break_impulse({0.1, 0.0, 0.1}, 1500.0);
  CHECK(std::fabs(zero_imp[0]) < 1e-9 && std::fabs(zero_imp[2]) < 1e-9);
}

void test_bonus_board_smash_discount_and_reload_continuity() {
  namespace fh2 = shift::games::fh2;
  const auto state_dir = make_temp_state_dir("boards");
  const auto vfs = fh2_test::make_canonical_vfs();

  fh2::Fh2OpenWorldSession sess;
  std::string err;
  CHECK(sess.init(vfs, state_dir, &err));
  CHECK(sess.collectibles().total_boards() == 150);
  CHECK(sess.fast_travel_cost_cr() == 10000);

  // Smash 17 Fast Travel boards (matching Oracle freeroam seed: 10,000 - 17*200 = 6,600 CR).
  int ft_smashed = 0;
  int next_ft_board_idx = -1;
  int next_xp_board_idx = -1;
  const auto& boards = sess.collectibles().boards();
  for (size_t i = 0; i < boards.size(); ++i) {
    if (boards[i].kind == fh2::Fh2BonusBoardKind::kFastTravel) {
      if (ft_smashed < 17) {
        CHECK(sess.collectibles().smash_board(boards[i].id));
        ++ft_smashed;
      } else if (next_ft_board_idx < 0) {
        next_ft_board_idx = static_cast<int>(i);
      }
    } else if (next_xp_board_idx < 0) {
      next_xp_board_idx = static_cast<int>(i);
    }
  }
  CHECK(ft_smashed == 17);
  CHECK(sess.fast_travel_cost_cr() == 6600);
  CHECK(next_ft_board_idx >= 0 && next_xp_board_idx >= 0);

  // Passing 6 m below an XP board must NOT smash it.
  const auto& xp_bd = boards[static_cast<size_t>(next_xp_board_idx)];
  const int xp_before = sess.progression().driver_xp();
  fh2::Fh2VehicleInput in{};
  in.position = {xp_bd.position[0], xp_bd.position[1] - 6.0, xp_bd.position[2]};
  in.speed_mps = 35.0;
  in.heading_rad = 0.0;
  sess.step(0.05, in);
  CHECK(!sess.collectibles().is_board_smashed(xp_bd.id));
  CHECK(sess.progression().driver_xp() == xp_before);

  // Driving physically through the XP board smashes it and awards XP.
  in.position = {xp_bd.position[0], xp_bd.position[1], xp_bd.position[2]};
  sess.step(0.05, in);
  CHECK(sess.collectibles().is_board_smashed(xp_bd.id));
  CHECK(sess.progression().driver_xp() > xp_before);

  // Driving physically through the 18th FT board lowers Fast Travel cost from 6,600 -> 6,400 CR.
  const auto& ft_bd = boards[static_cast<size_t>(next_ft_board_idx)];
  in.position = {ft_bd.position[0], ft_bd.position[1], ft_bd.position[2]};
  sess.step(0.05, in);
  CHECK(sess.collectibles().is_board_smashed(ft_bd.id));
  CHECK(sess.fast_travel_cost_cr() == 6400);

  const int expected_boards = sess.collectibles().boards_smashed();
  const int expected_xp = sess.progression().driver_xp();
  CHECK(sess.save(&err));

  // Reload in a brand-new session and confirm smashed boards & FT discount persist.
  fh2::Fh2OpenWorldSession reloaded;
  CHECK(reloaded.init(vfs, state_dir, &err));
  CHECK(reloaded.collectibles().boards_smashed() == expected_boards);
  CHECK(reloaded.collectibles().is_board_smashed(xp_bd.id));
  CHECK(reloaded.collectibles().is_board_smashed(ft_bd.id));
  CHECK(reloaded.fast_travel_cost_cr() == 6400);
  CHECK(reloaded.progression().driver_xp() == expected_xp);
}

void test_speed_trap_pb_rewind_cancel_and_reload() {
  namespace fh2 = shift::games::fh2;
  const auto state_dir = make_temp_state_dir("speed");
  const auto vfs = fh2_test::make_canonical_vfs();

  fh2::Fh2OpenWorldSession sess;
  std::string err;
  CHECK(sess.init(vfs, state_dir, &err));
  const auto& traps = sess.catalog().speed_activities.traps;
  CHECK(!traps.empty());
  const auto& trap = traps.front();
  const double gx = trap.gate.right[0] - trap.gate.left[0];
  const double gz = trap.gate.right[2] - trap.gate.left[2];
  const double gl = std::max(1.0, std::hypot(gx, gz));
  const double nx = -gz / gl;
  const double nz = gx / gl;

  // Cross gate at 35 m/s (~126 km/h) -> triggers PB.
  auto* st = sess.collectibles().speed_tracker();
  CHECK(st != nullptr);
  const double cx = trap.gate.center[0], cy = trap.gate.center[1], cz = trap.gate.center[2];
  auto ev1 = st->step(0.1, 1.0, cx - nx * 4.0, cz - nz * 4.0, cx + nx * 4.0, cz + nz * 4.0, 35.0, cy);
  CHECK(ev1.size() == 1u && ev1[0].kind == freeroam::SpeedActivityEvent::kTrapTriggered && ev1[0].is_new_pb);
  const double pb1 = st->best_trap_mph(trap.id);
  CHECK(pb1 > 70.0);

  // Slower crossing after cooldown does NOT overwrite PB.
  auto ev2 = st->step(0.1, 12.0, cx - nx * 4.0, cz - nz * 4.0, cx + nx * 4.0, cz + nz * 4.0, 25.0, cy);
  CHECK(ev2.size() == 1u && !ev2[0].is_new_pb);
  CHECK(std::fabs(st->best_trap_mph(trap.id) - pb1) < 1e-6);

  // Faster crossing at 55 m/s (~198 km/h) sets new PB.
  auto ev3 = st->step(0.1, 24.0, cx - nx * 4.0, cz - nz * 4.0, cx + nx * 4.0, cz + nz * 4.0, 55.0, cy);
  CHECK(ev3.size() == 1u && ev3[0].is_new_pb);
  const double pb2 = st->best_trap_mph(trap.id);
  CHECK(pb2 > pb1 + 30.0);

  // Cancel active zone helper (Rewind safety).
  st->cancel_active();
  CHECK(!st->zone_active());

  CHECK(sess.save(&err));
  fh2::Fh2OpenWorldSession reloaded;
  CHECK(reloaded.init(vfs, state_dir, &err));
  CHECK(reloaded.collectibles().speed_tracker() != nullptr);
  CHECK(std::fabs(reloaded.collectibles().speed_tracker()->best_trap_mph(trap.id) - pb2) < 1e-3);
}

void test_fast_travel_cost_deduction_and_hub_spawn_reload() {
  namespace fh2 = shift::games::fh2;
  const auto state_dir = make_temp_state_dir("fast_travel");
  const auto vfs = fh2_test::make_canonical_vfs();

  fh2::Fh2OpenWorldSession sess;
  std::string err;
  CHECK(sess.init(vfs, state_dir, &err));

  // Smash 17 FT boards -> 6,600 CR fast travel fee.
  int smashed_ft = 0;
  for (const auto& b : sess.collectibles().boards()) {
    if (b.kind == fh2::Fh2BonusBoardKind::kFastTravel && smashed_ft < 17) {
      CHECK(sess.collectibles().smash_board(b.id));
      ++smashed_ft;
    }
  }
  CHECK(sess.fast_travel_cost_cr() == 6600);
  CHECK(sess.can_fast_travel(/*is_hub=*/true));
  CHECK(!sess.can_fast_travel(/*is_hub=*/false));

  // Insufficient funds rejected cleanly.
  sess.progression().set_credits(5000);
  CHECK(!sess.fast_travel_to({2500.0, 90.0, -3200.0}, /*is_hub=*/true, &err));
  CHECK(sess.progression().credits() == 5000);

  // Valid hub Fast Travel deducts exact 6,600 CR and updates position + hub.
  sess.progression().set_credits(518551);
  CHECK(sess.fast_travel_to({2500.0, 90.0, -3200.0}, /*is_hub=*/true, &err));
  CHECK(sess.progression().credits() == 518551 - 6600);
  sess.set_active_hub("montellino");
  CHECK(sess.save(&err));

  fh2::Fh2OpenWorldSession reloaded;
  CHECK(reloaded.init(vfs, state_dir, &err));
  CHECK(reloaded.progression().credits() == 518551 - 6600);
  const auto exported = reloaded.export_save_state();
  CHECK(exported.active_hub == "montellino");
  CHECK(std::fabs(exported.position[0] - 2500.0) < 1e-3);
  CHECK(std::fabs(exported.position[2] - (-3200.0)) < 1e-3);

  for (const auto& board : reloaded.collectibles().boards()) {
    if (board.kind == fh2::Fh2BonusBoardKind::kFastTravel) (void)reloaded.collectibles().smash_board(board.id);
  }
  CHECK(reloaded.fast_travel_cost_cr() == 0);
  CHECK(!reloaded.fast_travel_to({0.0, 0.0, 0.0}, false, &err));
  CHECK(reloaded.fast_travel_to({0.0, 0.0, 0.0}, true, &err));
  CHECK(reloaded.progression().credits() == 518551 - 6600);
}

void test_perk_unlock_garage_upgrades_paint_tune_reload() {
  namespace fh2 = shift::games::fh2;
  const auto state_dir = make_temp_state_dir("perks_garage");
  const auto vfs = fh2_test::make_canonical_vfs();

  fh2::Fh2OpenWorldSession sess;
  std::string err;
  CHECK(sess.init(vfs, state_dir, &err));

  // Match Oracle freeroam seed: 7 SP, 4 unlocked perks: (2,2)=12, (3,2)=17, (2,3)=13, (1,3)=8.
  const uint32_t seed_mask = (1u << 12) | (1u << 17) | (1u << 13) | (1u << 8);
  sess.progression().perks().set_unlocked_mask(seed_mask);
  sess.progression().set_skill_points(7);
  CHECK(sess.progression().perks().unlocked_count() == 4);

  // Non-adjacent corner perk (0,0)=0 cannot be unlocked yet.
  CHECK(!sess.progression().unlock_perk(0));

  // Adjacent perk (1,2)=7 unlocks cleanly -> SP decremented by perk cost, 5/25 unlocked.
  const auto* p7 = sess.progression().perks().find_perk(7);
  CHECK(p7 != nullptr);
  const int expected_sp = 7 - (p7 ? p7->skill_point_cost : 1);
  CHECK(sess.progression().unlock_perk(7));
  CHECK(sess.progression().skill_points() == expected_sp);
  CHECK(sess.progression().perks().unlocked_count() == 5);
  CHECK(sess.progression().perks().is_unlocked(7));
  CHECK(!sess.progression().unlock_perk(7));
  CHECK(sess.progression().skill_points() == expected_sp);
  sess.progression().set_skill_points(0);
  CHECK(!sess.progression().unlock_perk(6));
  CHECK(sess.progression().skill_points() == 0);
  sess.progression().set_skill_points(expected_sp);

  // Verify perk discount helpers apply correctly.
  CHECK(fh2::fh2_discounted_autoshow_price(30000, sess.progression().perks()) <= 30000);
  CHECK(fh2::fh2_discounted_upgrade_price(10000, sess.progression().perks()) <= 10000);

  // Purchase a car into garage, persist fitted upgrades + tune + paint + ToD.
  const std::map<std::string, int64_t> init_slots{{"ShellUpg_0", 2}, {"ShellUpg_3", 3}, {"ShellEngSwap", 1}};
  int64_t bought_gid = 0;
  CHECK(garage::award_prize_car(sess.garage(), 289, 0.72, 3, 0, init_slots, &bought_gid, true));
  sess.set_active_car_media("CHE_CamaroSS_69");
  sess.set_active_paint_rgb({0.12f, 0.48f, 0.92f});
  sess.set_tod_hour(16.5f);
  drive::MotorsportTuning tune{};
  tune.tyre_psi_front = 31.5;
  tune.final_drive = 3.85;
  sess.car_tunes()[bought_gid] = tune;
  CHECK(sess.save(&err));

  // Reload in a fresh session and confirm full continuity.
  fh2::Fh2OpenWorldSession reloaded;
  CHECK(reloaded.init(vfs, state_dir, &err));
  CHECK(reloaded.progression().skill_points() == expected_sp);
  CHECK(reloaded.progression().perks().unlocked_count() == 5);
  CHECK(reloaded.progression().perks().is_unlocked(7));
  CHECK(reloaded.active_car_media() == "CHE_CamaroSS_69");
  CHECK(std::fabs(reloaded.active_paint_rgb()[0] - 0.12f) < 1e-4f);
  CHECK(std::fabs(reloaded.active_paint_rgb()[1] - 0.48f) < 1e-4f);
  CHECK(std::fabs(reloaded.active_paint_rgb()[2] - 0.92f) < 1e-4f);
  CHECK(std::fabs(reloaded.saved_tod_hour() - 16.5f) < 1e-3f);
  const garage::Car* saved_car = reloaded.garage().find(bought_gid);
  CHECK(saved_car != nullptr);
  if (saved_car) {
    CHECK(saved_car->car_id == 289);
    CHECK(saved_car->slots.count("ShellUpg_0") == 1u && saved_car->slots.at("ShellUpg_0") == 2);
    CHECK(saved_car->slots.count("ShellUpg_3") == 1u && saved_car->slots.at("ShellUpg_3") == 3);
    CHECK(saved_car->slots.count("ShellEngSwap") == 1u && saved_car->slots.at("ShellEngSwap") == 1);
  }
  CHECK(reloaded.car_tunes().count(bought_gid) == 1u);
  if (reloaded.car_tunes().count(bought_gid) == 1u) {
    CHECK(std::fabs(reloaded.car_tunes().at(bought_gid).final_drive - 3.85) < 1e-3);
  }
}

void test_showcase_progress_survives_reload() {
  namespace fh2 = shift::games::fh2;
  constexpr int first_event = 561, later_event = 210;
  const auto state_dir = make_temp_state_dir("showcases");
  const auto vfs = fh2_test::make_canonical_vfs();
  fh2::Fh2OpenWorldSession sess;
  CHECK(sess.init(vfs, state_dir));
  CHECK(!sess.showcase_unlocked(later_event));
  CHECK(!sess.showcase_completed(first_event));
  CHECK(sess.complete_showcase(first_event, false, 16000, 400).first == 4000);
  CHECK(sess.showcase_completed(first_event));
  CHECK(sess.export_save_state().won_showcases.empty());
  CHECK(sess.save());

  fh2::Fh2OpenWorldSession reloaded;
  CHECK(reloaded.init(vfs, state_dir));
  CHECK(reloaded.showcase_unlocked(first_event));
  CHECK(reloaded.showcase_completed(first_event));
  CHECK(!reloaded.export_save_state().won_showcases.contains(first_event));
  CHECK(reloaded.complete_showcase(first_event, false, 16000, 400).first == 0);
  CHECK(reloaded.complete_showcase(first_event, true, 16000, 400).first == 12000);
  CHECK(reloaded.complete_showcase(first_event, true, 16000, 400).first == 0);
  CHECK(reloaded.save());

  fh2::Fh2OpenWorldSession won;
  CHECK(won.init(vfs, state_dir));
  CHECK(won.showcase_completed(first_event));
  CHECK(won.export_save_state().won_showcases.contains(first_event));
  CHECK(!won.showcase_unlocked(later_event));
}

void test_freeroam_audio_stingers() {
  audio::FmodSessionEngine eng;

  // 1. Default radio music gain is 0.0f until explicitly enabled; biome and snapshot switching are lock-free.
  CHECK(eng.music_gain() == 0.0f);
  eng.set_biome_hint(audio::AmbienceBiome::kSeashore);
  CHECK(eng.biome_hint() == audio::AmbienceBiome::kSeashore);
  eng.set_biome_hint(audio::AmbienceBiome::kWorkshopFestival);
  CHECK(eng.biome_hint() == audio::AmbienceBiome::kWorkshopFestival);

  // 2. Anthem_ambience.xml speed fade: 1.0 <= 35 mph, linear fade, 0.0 >= 40 mph (no 0.55 floor).
  CHECK(std::fabs(audio::quad_ambience_speed_atten(0.0f) - 1.0f) < 1e-5f);
  CHECK(std::fabs(audio::quad_ambience_speed_atten(35.0f) - 1.0f) < 1e-5f);
  CHECK(std::fabs(audio::quad_ambience_speed_atten(37.5f) - 0.5f) < 1e-5f);
  CHECK(audio::quad_ambience_speed_atten(40.0f) == 0.0f);
  CHECK(audio::quad_ambience_speed_atten(120.0f) == 0.0f);

  // 3. All freeroam stingers route to real retail SfxEngine UiCues (zero synthetic oscillators).
  audio::UiCue cue = audio::UiCue::kAccept;
  CHECK(!audio::freeroam_stinger_to_ui_cue(audio::FreeroamStinger::kNone, cue));
  CHECK(audio::freeroam_stinger_to_ui_cue(audio::FreeroamStinger::kBoardSmash, cue) && cue == audio::UiCue::kSignSmash);
  CHECK(audio::freeroam_stinger_to_ui_cue(audio::FreeroamStinger::kSpeedTrapFlash, cue) &&
        cue == audio::UiCue::kSpeedCamera);
  CHECK(audio::freeroam_stinger_to_ui_cue(audio::FreeroamStinger::kPerkUnlock, cue) &&
        cue == audio::UiCue::kAchievementReward);
  eng.trigger_freeroam_stinger(audio::FreeroamStinger::kBoardSmash);
  CHECK(eng.ui_trigger_count() == 1u && eng.last_ui_cue() == audio::UiCue::kSignSmash);
  eng.trigger_freeroam_stinger(audio::FreeroamStinger::kPerkUnlock);
  CHECK(eng.ui_trigger_count() == 2u && eng.last_ui_cue() == audio::UiCue::kAchievementReward);
  eng.set_race_audio_state(2, 1);
  CHECK(eng.last_ui_cue() == audio::UiCue::kCountdown321);
  eng.set_race_audio_state(2, 2);
  CHECK(eng.last_ui_cue() == audio::UiCue::kCountdownTick);
  eng.set_race_audio_state(3, 3);
  CHECK(eng.last_ui_cue() == audio::UiCue::kCountdownGo);
}

void test_horizon_promo_rewards_each_model_once() {
  shift::vfs::VirtualFileSystem vfs;
  shift::games::fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, {}));
  const auto credits = session.progression().credits();
  const auto xp = session.progression().driver_xp();
  CHECK(session.record_photo({1, 1, 0, -1}) == 1);
  CHECK(session.record_photo({1}) == 0);
  CHECK(session.progression().credits() == credits + 1000);
  CHECK(session.progression().driver_xp() == xp);
  CHECK(session.record_photo({2, 3, 4, 5, 6, 7, 8, 9, 10}) == 9);
  CHECK(session.progression().credits() == credits + 20000);
  CHECK(session.progression().driver_xp() == xp + 1000);
  CHECK(session.record_photo({1, 9, 10}) == 0);
  CHECK(session.progression().credits() == credits + 20000);
  CHECK(session.progression().driver_xp() == xp + 1000);
}

void test_fast_travel_rebases_road_discovery_and_speed_tracker() {
  namespace fh2 = shift::games::fh2;
  shift::vfs::VirtualFileSystem vfs;
  fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, {}));
  session.progression().add_credits(25000, false);
  const int64_t cr0 = session.progression().credits();
  const int roads0 = session.hud_summary().roads_discovered;
  const auto traps0 = session.hud_summary().speed_traps_completed;
  CHECK(session.fast_travel_to({2500.0, 10.0, -1800.0}, /*is_hub=*/true));
  CHECK(session.progression().credits() == cr0 - session.fast_travel_cost_cr());
  fh2::Fh2VehicleInput in{};
  in.position = {2500.0, 10.0, -1800.0};
  in.speed_mps = 35.0;
  session.step(1.0 / 60.0, in, false, false);
  CHECK(session.hud_summary().roads_discovered == roads0);
  CHECK(session.hud_summary().speed_traps_completed == traps0);
  // Stepping inside a 3D workshop bay at {0,0,0} with freeze_pose_tracking must preserve open-world pose & distance.
  const auto saved_before = session.export_save_state();
  fh2::Fh2VehicleInput workshop_in{};
  workshop_in.position = {0.0, 0.0, 0.0};
  session.step(1.0 / 60.0, workshop_in, false, /*freeze_pose_tracking=*/true);
  const auto saved_after = session.export_save_state();
  CHECK(std::fabs(saved_after.position[0] - saved_before.position[0]) < 1e-6);
  CHECK(std::fabs(saved_after.position[2] - saved_before.position[2]) < 1e-6);
  CHECK(std::fabs(saved_after.total_distance_m - saved_before.total_distance_m) < 1e-6);
}

}  // namespace

int main() {
  test_retail_destination_event_and_perk_schema();
  test_fast_travel_projects_hub_to_road_exit();
  test_shared_board_smash_obb_and_impulse();
  test_bonus_board_smash_discount_and_reload_continuity();
  test_speed_trap_pb_rewind_cancel_and_reload();
  test_fast_travel_cost_deduction_and_hub_spawn_reload();
  test_perk_unlock_garage_upgrades_paint_tune_reload();
  test_showcase_progress_survives_reload();
  test_freeroam_audio_stingers();
  test_horizon_promo_rewards_each_model_once();
  test_fast_travel_rebases_road_discovery_and_speed_tracker();
  if (g_fails != 0) {
    std::fprintf(stderr, "fh2_slice4_freeroam_tests: %d failure(s)\n", g_fails);
    return 1;
  }
  std::printf("fh2_slice4_freeroam_tests: all 11 suites passed\n");
  return 0;
}
