// Pillar 3A (FH2 Open-World Core Loop) comprehensive unit tests:
//   FH2-19: Anthem road network (.nav), right-hand European traffic, GPS routing, roaming Drivatars + H2H
//   FH2-22: Horizon Road Trip Director (6 Destination Hubs, convoy GPS, hub visit/unlock, Horizon Finale)
//   FH2-23: 4-Race Multi-Stage Championship (CarBuckets eligibility, 20/16/14/12/10/8/6/4 points, OWTM/.owt, payouts)
//   FH2-25: Bucket List 30 challenges (5 objective types + pass/fail/badges) & carchallenges.zip runner
//   FH2-26: 5x5 Perks Tree (adjacency + modifiers), Skill Song 2x banking, XP -> Level-up -> seeded Wheelspins,
//           Wristbands & Sponsorship Deals
//   FH2-27: 150 Bonus Boards (100 XP + 50 Fast Travel linear discount -> 0 CR), 10 Barn Finds 7-state machine,
//           Speed Traps/Zones, Road Discovery, Car Meets + Showdown/Drag + .fcx showcase playback
//   FH2-28: Isolated atomic save persistence (fh2_save.txt + garage.txt + MotorsportTuning + perk-discounted upgrades)
//           & read-only LavenderShiftProfileImporter (ForzaProfile.body + PlayerDatabase.sqlite)
//
// Also supports `--corpus` mode (exit 77 when SHIFT_FH2_ISO is unset) to validate against a local FH2 XGD3 ISO.
#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "drive/motorsport_sim.h"
#include "drive/vehicle.h"
#include "fh1data/car_recording.h"
#include "fh1data/carbin.h"
#include "games/fh2/fh2_catalog.h"
#include "games/fh2/fh2_challenges.h"
#include "games/fh2/fh2_collectibles.h"
#include "games/fh2/fh2_module.h"
#include "games/fh2/fh2_navigation.h"
#include "games/fh2/fh2_progression.h"
#include "games/fh2/fh2_road_trip.h"
#include "games/fh2/fh2_save.h"
#include "games/fh2/fh2_session.h"
#include "games/fh2/fh2_showcases.h"
#include "profile/profile.h"
#include "race/owt.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/vfs/vfs.h"
#include "world/world_backend.h"

#include "../apps/carview/audio/engine_bank_scorer.h"

namespace fs = std::filesystem;
namespace fh2 = shift::games::fh2;

namespace {

int g_failures = 0;

void check(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check(static_cast<bool>(expr), #expr, __LINE__)

struct TempDir {
  fs::path path;
  explicit TempDir(const char* tag) {
    path = fs::temp_directory_path() / ("shift_fh2_test_" + std::string(tag));
    std::error_code ec;
    fs::remove_all(path, ec);
    fs::create_directories(path, ec);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

void push_u16_le(std::vector<uint8_t>& b, uint16_t v) {
  b.push_back(static_cast<uint8_t>(v & 0xFFu));
  b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}

void push_u32_le(std::vector<uint8_t>& b, uint32_t v) {
  b.push_back(static_cast<uint8_t>(v & 0xFFu));
  b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
  b.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
  b.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

void push_u16_be(std::vector<uint8_t>& b, uint16_t v) {
  b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
  b.push_back(static_cast<uint8_t>(v & 0xFFu));
}

void push_u32_be(std::vector<uint8_t>& b, uint32_t v) {
  b.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
  b.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
  b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
  b.push_back(static_cast<uint8_t>(v & 0xFFu));
}

void push_f32_be(std::vector<uint8_t>& b, float f) {
  uint32_t u = 0;
  std::memcpy(&u, &f, 4);
  push_u32_be(b, u);
}

uint32_t zip_crc32(std::span<const uint8_t> data) {
  uint32_t crc = 0xFFFFFFFFu;
  for (uint8_t b : data) {
    crc ^= b;
    for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

// Builds a standard uncompressed (method 0) ZIP archive from (name, bytes) pairs.
std::vector<uint8_t> make_stored_zip(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files) {
  std::vector<uint8_t> zip;
  std::vector<uint32_t> offsets;
  std::vector<uint32_t> crcs;
  offsets.reserve(files.size());
  crcs.reserve(files.size());
  for (const auto& [name, data] : files) {
    const uint32_t crc = zip_crc32(data);
    offsets.push_back(static_cast<uint32_t>(zip.size()));
    crcs.push_back(crc);
    push_u32_le(zip, 0x04034B50u);
    push_u16_le(zip, 20);
    push_u16_le(zip, 0);
    push_u16_le(zip, 0);  // stored
    push_u16_le(zip, 0);
    push_u16_le(zip, 0);
    push_u32_le(zip, crc);
    push_u32_le(zip, static_cast<uint32_t>(data.size()));
    push_u32_le(zip, static_cast<uint32_t>(data.size()));
    push_u16_le(zip, static_cast<uint16_t>(name.size()));
    push_u16_le(zip, 0);
    zip.insert(zip.end(), name.begin(), name.end());
    zip.insert(zip.end(), data.begin(), data.end());
  }
  const uint32_t cd_off = static_cast<uint32_t>(zip.size());
  for (size_t i = 0; i < files.size(); ++i) {
    const auto& [name, data] = files[i];
    push_u32_le(zip, 0x02014B50u);
    push_u16_le(zip, 20);
    push_u16_le(zip, 20);
    push_u16_le(zip, 0);
    push_u16_le(zip, 0);
    push_u16_le(zip, 0);
    push_u16_le(zip, 0);
    push_u32_le(zip, crcs[i]);
    push_u32_le(zip, static_cast<uint32_t>(data.size()));
    push_u32_le(zip, static_cast<uint32_t>(data.size()));
    push_u16_le(zip, static_cast<uint16_t>(name.size()));
    push_u16_le(zip, 0);
    push_u16_le(zip, 0);
    push_u16_le(zip, 0);
    push_u16_le(zip, 0);
    push_u32_le(zip, 0);
    push_u32_le(zip, offsets[i]);
    zip.insert(zip.end(), name.begin(), name.end());
  }
  const uint32_t cd_size = static_cast<uint32_t>(zip.size()) - cd_off;
  push_u32_le(zip, 0x06054B50u);
  push_u16_le(zip, 0);
  push_u16_le(zip, 0);
  push_u16_le(zip, static_cast<uint16_t>(files.size()));
  push_u16_le(zip, static_cast<uint16_t>(files.size()));
  push_u32_le(zip, cd_size);
  push_u32_le(zip, cd_off);
  push_u16_le(zip, 0);
  return zip;
}

std::vector<uint8_t> str_bytes(std::string_view s) { return std::vector<uint8_t>(s.begin(), s.end()); }

// Serializes a synthetic big-endian Forza .nav file (matching traffic::parse_nav).
struct SyntheticNavBuilder {
  struct Node {
    float x = 0, y = 0, z = 0;
  };
  struct Way {
    std::vector<uint32_t> nodes;
    std::vector<std::pair<std::string, std::string>> tags;
  };
  std::vector<Node> nodes;
  std::vector<Way> ways;

  uint32_t add_node(float x, float z, float y = 0.0f) {
    nodes.push_back(Node{x, y, z});
    return static_cast<uint32_t>(nodes.size() - 1);
  }

  void add_road(const std::vector<uint32_t>& ns, const std::string& type, const std::string& name,
                const std::string& density = "1") {
    ways.push_back(Way{ns, {{"road_type", type}, {"display_name", name}, {"traffic_density", density}}});
  }

  std::vector<uint8_t> build() const {
    std::vector<std::string> keys, values;
    auto intern = [](std::vector<std::string>& pool, const std::string& s) -> uint32_t {
      for (uint32_t i = 0; i < pool.size(); ++i) {
        if (pool[i] == s) return i;
      }
      pool.push_back(s);
      return static_cast<uint32_t>(pool.size() - 1);
    };

    std::vector<uint32_t> way_nodes;
    std::vector<std::pair<uint32_t, uint32_t>> tags;
    struct WayRec {
      uint32_t nc, nf, tc, tf;
    };
    std::vector<WayRec> w_recs;
    std::vector<std::vector<std::pair<uint32_t, uint32_t>>> back_per_node(nodes.size());

    for (uint32_t wi = 0; wi < ways.size(); ++wi) {
      const auto& w = ways[wi];
      WayRec r{};
      r.nf = static_cast<uint32_t>(way_nodes.size());
      r.nc = static_cast<uint32_t>(w.nodes.size());
      for (uint32_t pos = 0; pos < w.nodes.size(); ++pos) {
        way_nodes.push_back(w.nodes[pos]);
        back_per_node[w.nodes[pos]].push_back({wi, pos});
      }
      r.tf = static_cast<uint32_t>(tags.size());
      for (const auto& [k, v] : w.tags) {
        tags.push_back({intern(keys, k), intern(values, v)});
      }
      r.tc = static_cast<uint32_t>(tags.size()) - r.tf;
      w_recs.push_back(r);
    }

    std::vector<std::pair<uint32_t, uint32_t>> node_ways;
    std::vector<std::pair<uint32_t, uint32_t>> node_back_spans(nodes.size());
    for (size_t ni = 0; ni < nodes.size(); ++ni) {
      const uint32_t first = static_cast<uint32_t>(node_ways.size());
      for (const auto& p : back_per_node[ni]) node_ways.push_back(p);
      node_back_spans[ni] = {static_cast<uint32_t>(back_per_node[ni].size()), first};
    }

    std::vector<uint32_t> k_off, v_off;
    std::string k_blob, v_blob;
    for (const auto& k : keys) {
      k_off.push_back(static_cast<uint32_t>(k_blob.size()));
      k_blob += k;
      k_blob.push_back('\0');
    }
    for (const auto& v : values) {
      v_off.push_back(static_cast<uint32_t>(v_blob.size()));
      v_blob += v;
      v_blob.push_back('\0');
    }

    std::vector<uint8_t> out;
    push_u32_be(out, traffic::NavMap::kMagic);
    push_u32_be(out, static_cast<uint32_t>(nodes.size()));
    push_u32_be(out, static_cast<uint32_t>(ways.size()));
    push_u32_be(out, static_cast<uint32_t>(tags.size()));
    push_u32_be(out, static_cast<uint32_t>(way_nodes.size()));
    push_u32_be(out, static_cast<uint32_t>(node_ways.size()));
    push_u32_be(out, static_cast<uint32_t>(keys.size()));
    push_u32_be(out, static_cast<uint32_t>(values.size()));
    push_u32_be(out, static_cast<uint32_t>(k_blob.size()));
    push_u32_be(out, static_cast<uint32_t>(v_blob.size()));

    for (size_t i = 0; i < nodes.size(); ++i) {
      push_u32_be(out, static_cast<uint32_t>(i + 1));
      push_f32_be(out, nodes[i].x);
      push_f32_be(out, nodes[i].y);
      push_f32_be(out, nodes[i].z);
      push_u32_be(out, node_back_spans[i].first);
      push_u32_be(out, node_back_spans[i].second);
      push_u32_be(out, 0);
      push_u32_be(out, 0);
    }
    for (const auto& wr : w_recs) {
      push_u32_be(out, wr.nc);
      push_u32_be(out, wr.nf);
      push_u32_be(out, wr.tc);
      push_u32_be(out, wr.tf);
    }
    for (uint32_t wn : way_nodes) push_u32_be(out, wn);
    for (const auto& nw : node_ways) {
      push_u32_be(out, nw.first);
      push_u32_be(out, nw.second);
    }
    for (const auto& tg : tags) {
      push_u32_be(out, tg.first);
      push_u32_be(out, tg.second);
    }
    for (uint32_t o : k_off) push_u32_be(out, o);
    for (uint32_t o : v_off) push_u32_be(out, o);
    out.insert(out.end(), k_blob.begin(), k_blob.end());
    out.insert(out.end(), v_blob.begin(), v_blob.end());
    push_u32_be(out, traffic::NavMap::kMagic);
    return out;
  }
};

std::vector<uint8_t> make_synthetic_anthem_nav() {
  SyntheticNavBuilder b;
  // Long 4 km straight corridor north (0, 0) -> (0, 4000) + branch east to Nice (1450, -900) and west to Sisteron
  std::vector<uint32_t> main_highway;
  for (int i = 0; i <= 40; ++i) {
    main_highway.push_back(b.add_node(0.0f, static_cast<float>(i * 100)));
  }
  b.add_road(main_highway, "a", "Autoroute du Soleil", "1");

  const uint32_t e1 = b.add_node(700.0f, 0.0f);
  const uint32_t e2 = b.add_node(1450.0f, 0.0f);
  const uint32_t e3 = b.add_node(1450.0f, -900.0f);
  b.add_road({main_highway[0], e1, e2, e3}, "a", "Promenade des Anglais", "1");

  const uint32_t w1 = b.add_node(-600.0f, 800.0f);
  const uint32_t w2 = b.add_node(-1200.0f, 800.0f);
  b.add_road({main_highway[8], w1, w2}, "b", "Route de Sisteron", "1");

  return b.build();
}

std::vector<uint8_t> make_synthetic_owt(bool closed) {
  std::vector<uint8_t> b;
  b.insert(b.end(), {'O', 'W', 'T', 'M'});
  push_u32_be(b, 1u);
  push_u32_be(b, 0u);
  push_u32_be(b, 0u);
  push_u32_be(b, 4u);  // 4 points
  push_u32_be(b, closed ? 1u : 0u);
  push_u32_be(b, 0u);
  push_u32_be(b, 0u);

  const float pts[4][3] = {
      {0.0f, 0.0f, 0.0f},
      {0.0f, 0.0f, 300.0f},
      {300.0f, 0.0f, 300.0f},
      {300.0f, 0.0f, 0.0f},
  };
  for (int i = 0; i < 4; ++i) {
    push_f32_be(b, pts[i][0]);
    push_f32_be(b, pts[i][1]);
    push_f32_be(b, pts[i][2]);
    push_f32_be(b, 0.0f);
    push_f32_be(b, -6.0f);
    push_f32_be(b, 0.0f);
    push_f32_be(b, 0.0f);
    push_f32_be(b, 0.0f);
    push_f32_be(b, 0.1f);
    push_f32_be(b, 0.0f);
    push_f32_be(b, 0.0f);
    push_f32_be(b, 0.0f);
  }
  b.insert(b.end(), {'O', 'W', 'T', 'M'});
  push_u32_be(b, 1u);
  push_u32_be(b, 0u);
  push_u32_be(b, 0u);
  return b;
}

std::vector<uint8_t> make_synthetic_fcx() {
  std::vector<uint8_t> b;
  push_u32_be(b, 2u);  // version 2
  b.push_back(1u);     // header flag
  push_u32_be(b, 1u);  // track_count
  b.resize(28u, 0u);   // frames start at byte 28
  for (int i = 0; i < 4; ++i) {
    const float t = static_cast<float>(i) * 0.5f;
    const float z = static_cast<float>(i) * 15.0f;
    push_u16_be(b, 0u);
    push_u32_be(b, static_cast<uint32_t>(i * 500));  // tick_ms
    push_f32_be(b, t);                               // time_s
    push_u16_be(b, 0x4000u);                         // control_flags
    b.push_back(3u);                                 // gear_flags
    push_f32_be(b, 0.0f);                            // x
    push_f32_be(b, 0.2f);                            // y
    push_f32_be(b, z);                               // z
    push_u16_be(b, 0u);
    push_u16_be(b, 0u);
    push_u16_be(b, 0u);
    b.push_back(0u);
    b.push_back(0u);
    b.push_back(0u);
  }
  return b;
}

std::vector<uint8_t> build_sqlite_bytes(std::string_view sql) {
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
  char* err = nullptr;
  const int rc = sqlite3_exec(db, std::string(sql).c_str(), nullptr, nullptr, &err);
  if (rc != SQLITE_OK) {
    std::fprintf(stderr, "sqlite build error: %s\n", err ? err : "?");
    sqlite3_free(err);
    CHECK(false);
  }
  sqlite3_int64 sz = 0;
  unsigned char* raw = sqlite3_serialize(db, "main", &sz, 0);
  CHECK(raw != nullptr && sz > 0);
  std::vector<uint8_t> out(raw, raw + sz);
  sqlite3_free(raw);
  sqlite3_close(db);
  return out;
}

std::shared_ptr<shift::vfs::MemoryMount> make_synthetic_fh2_mount() {
  auto mem = std::make_shared<shift::vfs::MemoryMount>("fh2_synthetic");
  mem->add_file("media/tracks/anthem/anthem.nav", make_synthetic_anthem_nav());
  mem->add_file("media/aiopenworld/anthem/ribbon_00/route_101.owt", make_synthetic_owt(true));
  mem->add_file("media/carmeets/nice_showcase.fcx", make_synthetic_fcx());

  const std::string ai_xml =
      "<AIOpenWorld>"
      "<Settings name=\"freeroam\">"
      "<CarList numInitialTrafficCars=\"3\" numInitialFestivalCars=\"2\" maxLoadedTrafficModels=\"4\">"
      "<Car model=\"1001\"/><Car model=\"1002\"/>"
      "</CarList>"
      "<DensityList cartype=\"traffic\"><Density id=\"1\" min=\"1.0\" max=\"2.0\" speed=\"45\"/></DensityList>"
      "<DensityList cartype=\"festival\"><Density id=\"1\" min=\"0.5\" max=\"1.0\" speed=\"60\"/></DensityList>"
      "</Settings>"
      "</AIOpenWorld>";
  const std::string reg_xml =
      "<Registry>"
      "<Value id=\"AI/Spawning/MinTraffic\" type=\"float\" value=\"4\"/>"
      "<Value id=\"AI/Spawning/MaxTraffic\" type=\"float\" value=\"8\"/>"
      "</Registry>";
  mem->add_file("media/gametunablesettings.zip",
                make_stored_zip({
                    {"AIOpenWorld.xml", str_bytes(ai_xml)},
                    {"GlobalRegistry.xml", str_bytes(reg_xml)},
                }));

  const std::string db_sql = R"SQL(
    CREATE TABLE RoadTripLocations(Id INTEGER, DisplayName TEXT, PosX REAL, PosY REAL, PosZ REAL, Radius REAL);
    INSERT INTO RoadTripLocations VALUES (1, 'Nice', 1450.0, 5.0, -900.0, 140.0);
    INSERT INTO RoadTripLocations VALUES (2, 'Sisteron', -1200.0, 12.0, 800.0, 140.0);
    CREATE TABLE RoadTrips(Id INTEGER, Name TEXT, DestinationLocationId INTEGER, OrderIndex INTEGER, EventSetId INTEGER);
    INSERT INTO RoadTrips VALUES (1, 'Riviera Cruise', 1, 0, 1);
    INSERT INTO RoadTrips VALUES (2, 'Sisteron Alpine Run', 2, 1, 2);
    CREATE TABLE DestinationEventSets(Id INTEGER, Name TEXT);
    INSERT INTO DestinationEventSets VALUES (1, 'Nice Events');
    CREATE TABLE DestinationEvents(Id INTEGER, EventSetId INTEGER, Name TEXT);
    INSERT INTO DestinationEvents VALUES (1, 1, 'Nice Coastal Championship');
    CREATE TABLE CarBuckets(Id INTEGER, Name TEXT, MinPI INTEGER, MaxPI INTEGER);
    INSERT INTO CarBuckets VALUES (1, 'Modern Supercars', 700, 999);
    INSERT INTO CarBuckets VALUES (2, 'Anything Goes', 100, 999);
    CREATE TABLE MultiStageSeriesEvents(Id INTEGER, Name TEXT, DestinationLocationId INTEGER, CarBucketId INTEGER, IsFinale INTEGER, CashPrize INTEGER, XpPrize INTEGER);
    INSERT INTO MultiStageSeriesEvents VALUES (1, 'Nice Riviera Series', 1, 1, 0, 50000, 9000);
    INSERT INTO MultiStageSeriesEvents VALUES (2, 'Sisteron Alpine Series', 2, 2, 0, 50000, 9000);
    CREATE TABLE MultiStageSeriesRaces(Id INTEGER, MultiStageSeriesEventId INTEGER, StageIndex INTEGER, Name TEXT, RaceType TEXT, Laps INTEGER, RouteId INTEGER, CashPrize INTEGER, XpPrize INTEGER);
    INSERT INTO MultiStageSeriesRaces VALUES (101, 1, 0, 'Nice Harbor Circuit', 'Circuit', 3, 101, 16000, 2600);
    INSERT INTO MultiStageSeriesRaces VALUES (102, 1, 1, 'Corniche Sprint', 'Sprint', 1, 102, 16000, 2600);
    INSERT INTO MultiStageSeriesRaces VALUES (103, 1, 2, 'Vineyard Cross Country', 'CrossCountry', 1, 103, 16000, 2600);
    INSERT INTO MultiStageSeriesRaces VALUES (104, 1, 3, 'Nice Midnight Street', 'Street', 1, 104, 16000, 2600);
    CREATE TABLE Perks(Id INTEGER, Row INTEGER, Col INTEGER, Name TEXT, Description TEXT, Cost INTEGER);
    CREATE TABLE NewProfile_PerkUnlock(PerkId INTEGER);
    INSERT INTO NewProfile_PerkUnlock VALUES (12);
    CREATE TABLE Wristbands(Id INTEGER, Name TEXT, MinLevel INTEGER, MinXp INTEGER, MinChampionships INTEGER);
    INSERT INTO Wristbands VALUES (0, 'Yellow Wristband', 1, 0, 0);
    INSERT INTO Wristbands VALUES (1, 'Green Wristband', 3, 30000, 1);
    INSERT INTO Wristbands VALUES (2, 'Blue Wristband', 6, 75000, 2);
    CREATE TABLE SponsorshipDeals(Id INTEGER, Name TEXT, ObjectiveType TEXT, TargetCount INTEGER, RewardCredits INTEGER, RewardXp INTEGER);
    INSERT INTO SponsorshipDeals VALUES (1, 'Riviera Touring', 'championships', 1, 25000, 4000);
    INSERT INTO SponsorshipDeals VALUES (2, 'Skill Masters', 'skills', 1, 15000, 2000);
    CREATE TABLE BarnfindCars(Id INTEGER, CarId INTEGER, MediaName TEXT, RestoreDistance REAL);
    INSERT INTO BarnfindCars VALUES (0, 7001, 'FER_250GTO_62', 2000.0);
    CREATE TABLE CarChallenges(Id INTEGER, CarId INTEGER);
    INSERT INTO CarChallenges VALUES (1, 2001);
  )SQL";
  mem->add_file("media/db/gamedb.slt", build_sqlite_bytes(db_sql));

  const std::string dest_xml =
      "<Destinations>"
      "<Destination id=\"3\" name=\"Montellino\" x=\"2100\" y=\"18\" z=\"1100\" radius=\"140\"/>"
      "</Destinations>";
  const std::string bucket_xml =
      "<BucketLists>"
      "<Bucket id=\"1\" name=\"Huracan Coastal Blast\" car=\"LAM_Huracan_15\" startx=\"100\" starty=\"0\" startz=\"100\" endx=\"900\" endy=\"0\" endz=\"100\" radius=\"30\" objective=\"speed\" target=\"150\" timelimit=\"60\"/>"
      "</BucketLists>";
  const std::string barn_xml =
      "<BarnFinds>"
      "<BarnFind name=\"barnfind_1\" carid=\"7001\" carmedia=\"FER_250GTO_62\" x=\"500\" y=\"0\" z=\"500\" radius=\"25\" hintradius=\"200\" restoredistance=\"2000\"/>"
      "</BarnFinds>";
  const std::string trap_xml =
      "<SpeedCameras>"
      "<SpeedCamera id=\"nice_trap_01\" displayname=\"Promenade Trap\" scoreboardid=\"201\" x=\"0\" y=\"0\" z=\"500\" minspeed=\"30\"/>"
      "</SpeedCameras>";
  const std::string zone_xml =
      "<AverageSpeeds>"
      "<AverageSpeed id=\"nice_zone_01\" displayname=\"Coast Zone\" scoreboardid=\"101\" x1=\"0\" z1=\"1000\" x2=\"0\" z2=\"1400\" minspeed=\"30\"/>"
      "</AverageSpeeds>";
  mem->add_file("media/gamemodes.zip",
                make_stored_zip({
                    {"Anthem/Anthem_DestinationAreas.xml", str_bytes(dest_xml)},
                    {"Anthem/Anthem_DestinationHUB.xml", str_bytes(dest_xml)},
                    {"Anthem/Bucket_Challenges_StartEnd_Locations.xml", str_bytes(bucket_xml)},
                    {"Anthem/bucketlist_activations.xml", str_bytes(bucket_xml)},
                    {"Anthem/barnfinds.xml", str_bytes(barn_xml)},
                    {"Anthem/speed_camera.xml", str_bytes(trap_xml)},
                    {"Anthem/average_speed.xml", str_bytes(zone_xml)},
                }));

  const std::string cc_xml = R"XML(
    <car_challenges>
      <display title="IDS_CC_SpeedTest" description="IDS_CC_SpeedDesc"/>
      <pass_when>
        <speed is="more_than" value="100"/>
      </pass_when>
    </car_challenges>
  )XML";
  mem->add_file("media/carchallenges.zip", make_stored_zip({{"carchallenges_2001.xml", str_bytes(cc_xml)}}));
  return mem;
}

void test_fh2_19_navigation_traffic_drivatars() {
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(make_synthetic_fh2_mount(), shift::vfs::MountLayer::kBaseDisc);

  fh2::Fh2NavigationSystem nav;
  std::string err;
  CHECK(nav.load_from_vfs(vfs, 2014, &err));
  CHECK(nav.ready());
  CHECK(nav.loaded_tunables_from_vfs());
  CHECK(std::fabs(nav.lane_offset_m() - 2.2) < 1e-6);
  CHECK(nav.roads().roads().size() == 3u);

  // GPS route from origin to Nice hub along synthetic Anthem nav graph.
  const auto prompt = nav.set_gps_destination(1450.0, -900.0, traffic::GpsDestKind::kFestival, "Nice", 0.0, 200.0);
  CHECK(prompt.kind == traffic::GpsPromptEvent::Kind::kDestinationSet);
  CHECK(nav.gps_navigator().active());
  CHECK(nav.gps_navigator().route().valid);
  CHECK(nav.gps_navigator().route().total_length > 2000.0);

  // Step population and verify right-hand European lanes (positive lateral offset).
  for (int i = 0; i < 30; ++i) {
    const double t = static_cast<double>(i) * 0.25;
    (void)nav.step(0.25, t, {0.0, 0.0, 200.0 + t * 15.0}, {0.0, 0.0, 15.0}, 0.0, 15.0, 750);
  }
  CHECK(nav.traffic_population() != nullptr);
  CHECK(!nav.traffic_population()->cars().empty());
  for (const auto& c : nav.traffic_population()->cars()) {
    if (c.lane_index == 0) CHECK(c.target_lateral > 0.0);
  }

  // Spawn roaming Drivatar ahead & run an instant Head-to-Head challenge to completion.
  const traffic::P3 start_pos{0.0, 0.0, 100.0};
  const uint32_t opp_id = nav.spawn_drivatar_ahead(start_pos, 0.0, 18.0);
  CHECK(opp_id != 0u);
  CHECK(nav.start_head_to_head(start_pos, 0.0, 10.0, opp_id));
  CHECK(nav.drivatars()->h2h_active());

  const auto finish = nav.drivatars()->h2h_finish_pos();
  bool finished = false;
  freeroam::HeadToHeadResult result{};
  // Drive smoothly along the corridor to the finish gate so player wins cleanly.
  for (int i = 1; i <= 40; ++i) {
    const double frac = static_cast<double>(i) / 40.0;
    const traffic::P3 p{start_pos.x + (finish[0] - start_pos.x) * frac, 0.0,
                        start_pos.z + (finish[2] - start_pos.z) * frac};
    const auto st = nav.step(0.25, 10.0 + i * 0.25, p, {0.0, 0.0, 85.0}, 0.0, 85.0, 750);
    if (st.h2h_finished) {
      finished = true;
      result = st.h2h_result;
      break;
    }
  }
  CHECK(finished);
  CHECK(result.won);
  CHECK(result.payout_credits > 0);
  CHECK(result.driver_xp > 0);
}

void test_fh2_22_23_road_trips_and_championships() {
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(make_synthetic_fh2_mount(), shift::vfs::MountLayer::kBaseDisc);

  fh2::Fh2Catalog cat;
  std::string err;
  CHECK(cat.load_from_vfs(vfs, &err));
  CHECK(cat.stats.used_db);
  CHECK(cat.stats.used_gamemodes_zip);
  CHECK(cat.stats.used_carchallenges_zip);
  CHECK(cat.stats.db_tables_found >= 10u);
  CHECK(cat.hubs.size() == 6u);
  CHECK(cat.find_hub_by_key("nice") != nullptr);
  CHECK(cat.find_hub_by_key("sisteron") != nullptr);
  CHECK(cat.find_hub_by_key("montellino") != nullptr);
  CHECK(cat.find_hub_by_key("castelletto") != nullptr);
  CHECK(cat.find_hub_by_key("san_giovanni") != nullptr);
  CHECK(cat.find_hub_by_key("saint_martin") != nullptr);

  // Road Trip Director: start convoy to Sisteron (hub 1) and arrive.
  fh2::Fh2NavigationSystem nav;
  CHECK(nav.load_from_vfs(vfs, 2014, &err));
  fh2::Fh2RoadTripDirector director;
  director.init(cat.hubs, 2);
  CHECK(director.visited_hub_count() == 1);  // Nice central starts visited
  CHECK(director.start_road_trip(1, {0.0, 0.0, 200.0}, &nav));
  CHECK(director.state().active);
  CHECK(nav.gps_navigator().active());
  CHECK(!director.update_convoy({-400.0, 0.0, 600.0}, &nav));
  CHECK(director.update_convoy({-1200.0, 12.0, 800.0}, &nav));
  CHECK(!director.state().active);
  CHECK(director.state().convoy_arrived);
  CHECK(director.visited_hub_count() == 2);

  // CarBuckets eligibility check.
  const auto* supercars = cat.find_bucket(1);
  CHECK(supercars != nullptr);
  fh2::Fh2CarEligibilityInput low_car{};
  low_car.pi = 500;
  std::string reason;
  CHECK(!fh2::check_car_bucket_eligibility(*supercars, low_car, &reason));
  fh2::Fh2CarEligibilityInput huracan{};
  huracan.props.year = 2014;
  huracan.pi = 865;
  CHECK(fh2::check_car_bucket_eligibility(*supercars, huracan, &reason));

  // Points table verification: 20/16/14/12/10/8/6/4.
  const int expected_pts[8] = {20, 16, 14, 12, 10, 8, 6, 4};
  for (int place = 1; place <= 8; ++place) {
    CHECK(fh2::championship_points_for_place(place) == expected_pts[place - 1]);
  }

  // 4-Race Multi-Stage Championship with OWTM .owt on stage 0 + 4 race types.
  const auto* nice_champ = cat.find_championship(1);
  CHECK(nice_champ != nullptr);
  CHECK(nice_champ->stages.size() == 4u);
  fh2::Fh2ChampionshipSession champ;
  CHECK(champ.start(*nice_champ, supercars, huracan, &vfs, &err));
  CHECK(champ.has_owt_route());
  CHECK(champ.active_owt().points.size() == 4u);
  CHECK(champ.active_route_length_m() > 1000.0);
  CHECK(champ.current_race_type() == fh2::Fh2RaceType::kCircuit);

  const auto p0 = champ.complete_current_stage(1, {}, 1.0, 1.0, &vfs);
  CHECK(p0.points_awarded == 20 && p0.credits > 0 && p0.xp > 0);
  CHECK(champ.current_race_type() == fh2::Fh2RaceType::kSprint);
  const auto p1 = champ.complete_current_stage(2, {}, 1.0, 1.0, &vfs);
  CHECK(p1.points_awarded == 16);
  CHECK(champ.current_race_type() == fh2::Fh2RaceType::kCrossCountry);
  const auto p2 = champ.complete_current_stage(1, {}, 1.0, 1.0, &vfs);
  CHECK(p2.points_awarded == 20);
  CHECK(champ.current_race_type() == fh2::Fh2RaceType::kStreet);
  const auto p3 = champ.complete_current_stage(1, {}, 1.0, 1.0, &vfs);
  CHECK(p3.points_awarded == 20);
  CHECK(champ.is_complete());

  const auto outcome1 = champ.finalize(1.0, 1.0);
  CHECK(outcome1.finished && outcome1.won && outcome1.podium);
  CHECK(outcome1.player_points == 76);
  CHECK(outcome1.bonus_credits == nice_champ->championship_bonus_credits);
  director.record_championship_result(outcome1);
  CHECK(!director.state().finale_unlocked);

  // Complete second championship to unlock Horizon Finale (threshold = 2).
  const auto* sisteron_champ = cat.find_championship(2);
  CHECK(sisteron_champ != nullptr);
  CHECK(champ.start(*sisteron_champ, cat.find_bucket(2), huracan, &vfs, &err));
  for (size_t s = 0; s < sisteron_champ->stages.size(); ++s) {
    (void)champ.complete_current_stage(1);
  }
  director.record_championship_result(champ.finalize());
  CHECK(director.state().finale_unlocked);

  // Win Horizon Finale!
  const auto* finale = cat.find_championship(999);
  CHECK(finale != nullptr && finale->is_finale);
  CHECK(champ.start(*finale, nullptr, huracan, &vfs, &err));
  (void)champ.complete_current_stage(1);
  const auto finale_out = champ.finalize();
  CHECK(finale_out.won && finale_out.is_finale);
  director.record_championship_result(finale_out);
  CHECK(director.state().finale_won);
}

void test_fh2_25_bucket_lists_and_car_challenges() {
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(make_synthetic_fh2_mount(), shift::vfs::MountLayer::kBaseDisc);
  fh2::Fh2Catalog cat;
  CHECK(cat.load_from_vfs(vfs));
  CHECK(cat.bucket_lists.size() == 30u);

  fh2::Fh2BucketListSession bl;
  bl.init(cat.bucket_lists);
  CHECK(bl.find_nearby_trigger({105.0, 0.0, 100.0}) == 1);

  // Test all 5 objective types (ids 1..5 cover Speed, SkillScore, TimeToDestination, Drift, NearMiss).
  // 1. Speed (id 1)
  CHECK(bl.start(1));
  fh2::Fh2BucketListOutcome out{};
  CHECK(bl.step({1.0, {100.0, 0.0, 100.0}, 160.0, 0.0, 0.0, 0}, &out) == fh2::Fh2BucketListStatus::kPassed);
  CHECK(out.passed && out.newly_completed && bl.is_completed(1));

  // 2. SkillScore (id 2)
  const auto* bl2 = cat.find_bucket_list(2);
  CHECK(bl2 != nullptr && bl2->objective == fh2::Fh2BucketListObjective::kSkillScore);
  CHECK(bl.start(2));
  CHECK(bl.step({2.0, bl2->start_pos, 80.0, bl2->target_value + 100.0, 0.0, 0}, &out) ==
        fh2::Fh2BucketListStatus::kPassed);

  // 3. TimeToDestination (id 3)
  const auto* bl3 = cat.find_bucket_list(3);
  CHECK(bl3 != nullptr && bl3->objective == fh2::Fh2BucketListObjective::kTimeToDestination);
  CHECK(bl.start(3));
  CHECK(bl.step({10.0, bl3->end_pos, 100.0, 0.0, 0.0, 0}, &out) == fh2::Fh2BucketListStatus::kPassed);

  // 4. Drift (id 4)
  const auto* bl4 = cat.find_bucket_list(4);
  CHECK(bl4 != nullptr && bl4->objective == fh2::Fh2BucketListObjective::kDrift);
  CHECK(bl.start(4));
  CHECK(bl.step({5.0, bl4->start_pos, 60.0, 0.0, bl4->target_value + 50.0, 0}, &out) ==
        fh2::Fh2BucketListStatus::kPassed);

  // 5. NearMiss (id 5)
  const auto* bl5 = cat.find_bucket_list(5);
  CHECK(bl5 != nullptr && bl5->objective == fh2::Fh2BucketListObjective::kNearMiss);
  CHECK(bl.start(5));
  CHECK(bl.step({5.0, bl5->start_pos, 90.0, 0.0, 0.0, static_cast<int>(bl5->target_value) + 1}, &out) ==
        fh2::Fh2BucketListStatus::kPassed);
  CHECK(bl.completed_count() == 5u);

  // Fail on timeout (id 6)
  CHECK(bl.start(6));
  CHECK(bl.step({500.0, {0.0, 0.0, 0.0}, 10.0, 0.0, 0.0, 0}, &out) == fh2::Fh2BucketListStatus::kFailed);
  CHECK(!out.passed && !bl.is_completed(6));

  // CarChallengeRunner over carchallenges.zip XML
  fh2::Fh2CarChallengeRunner runner;
  runner.init(cat.car_challenges, cat.named_locations);
  CHECK(runner.total_cars() >= 1u);
  CHECK(runner.select_car(2001));
  freeroam::club::Signal sig{};
  sig.time = 1.0;
  sig.speed_mph = 50.0;
  CHECK(runner.step(sig).empty());
  sig.time = 2.0;
  sig.speed_mph = 125.0;
  const auto passed = runner.step(sig);
  CHECK(passed.size() == 1u);
  CHECK(runner.completed_for_car(2001) == 1u);
  CHECK(runner.total_completed() == 1u);
}

void test_fh2_26_perks_skills_wheelspin_progression() {
  const fh2::Fh2Catalog cat = fh2::Fh2Catalog::make_canonical_fallback();
  CHECK(cat.perks.size() == 25u);

  fh2::Fh2ProgressionSystem prog;
  prog.init(cat, 0x123456789ABCDEF0ULL);

  // Center perk (12) starts unlocked; non-adjacent corner (0) cannot be unlocked directly.
  CHECK(prog.perks().is_unlocked(12));
  prog.set_skill_points(50);
  CHECK(!prog.unlock_perk(0));  // non-adjacent!
  CHECK(!prog.perks().fast_travel_anywhere());

  // Walk orthogonally from center (2,2)=12 -> (1,2)=7 (Car Meet) -> (0,2)=2 (Skill Multiplier Cap)
  // -> (0,1)=1 (Fast Travel Anywhere), plus (1,3)=8 (Upgrade Discount) -> (0,3)=3 (Credits) -> (0,4)=4 (Autoshow)
  // and (1,2)=7 -> (1,1)=6 -> (1,0)=5 (XP Bonus).
  CHECK(prog.unlock_perk(7));
  CHECK(prog.perks().car_meet_perk_active());
  CHECK(prog.unlock_perk(2));
  CHECK(prog.perks().skill_chain_multiplier_bonus() >= 1.0);
  CHECK(prog.unlock_perk(1));
  CHECK(prog.perks().fast_travel_anywhere());
  CHECK(prog.unlock_perk(8));
  CHECK(prog.perks().upgrade_discount_pct() >= 10);
  CHECK(prog.unlock_perk(3));
  CHECK(prog.perks().credits_multiplier() > 1.05);
  CHECK(prog.unlock_perk(4));
  CHECK(prog.perks().autoshow_discount_pct() >= 10);
  CHECK(prog.unlock_perk(6));
  CHECK(prog.unlock_perk(5));
  CHECK(prog.perks().xp_multiplier() > 1.04);

  // Skill Chain banking: Skill Song 2x multiplier doubles banked points.
  const auto normal_bank = prog.bank_skill_chain(10000, 6.0, false);
  const auto song_bank = prog.bank_skill_chain(10000, 6.0, true);
  CHECK(normal_bank.banked_points == 60000);
  CHECK(song_bank.banked_points == 120000);
  CHECK(song_bank.applied_multiplier == normal_bank.applied_multiplier * 2.0);
  CHECK(song_bank.skill_points_earned >= 4);

  // Driver XP -> Level-up -> Wheelspins -> Deterministic Seeded Reel (credits & cars).
  const auto xp_res = prog.add_xp(150000, false);
  CHECK(xp_res.levels_gained >= 10);
  CHECK(prog.pending_wheelspins() >= 10);
  CHECK(prog.wristband_tier() >= 1);

  fh2::Fh2ProgressionSystem prog_a, prog_b;
  prog_a.init(cat, 0xCAFEBABE12345678ULL);
  prog_b.init(cat, 0xCAFEBABE12345678ULL);
  prog_a.set_pending_wheelspins(20);
  prog_b.set_pending_wheelspins(20);
  bool saw_credits = false, saw_car = false;
  for (int i = 0; i < 20; ++i) {
    fh2::Fh2WheelspinPrize pa{}, pb{};
    CHECK(prog_a.spin_wheelspin(pa));
    CHECK(prog_b.spin_wheelspin(pb));
    CHECK(pa.kind == pb.kind && pa.credits == pb.credits && pa.car_id == pb.car_id && pa.label == pb.label);
    if (pa.kind == fh2::Fh2WheelspinPrize::Kind::kCredits) saw_credits = true;
    if (pa.kind == fh2::Fh2WheelspinPrize::Kind::kCar) saw_car = true;
  }
  CHECK(saw_credits && saw_car);

  // Sponsorship Deal completion & payout.
  const int64_t cr_before = prog.credits();
  const auto spon = prog.record_sponsor_action("championships", 1);
  CHECK(spon.size() == 1u);
  CHECK(prog.credits() > cr_before);
}

void test_fh2_27_collectibles_and_car_meets() {
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(make_synthetic_fh2_mount(), shift::vfs::MountLayer::kBaseDisc);
  fh2::Fh2Catalog cat;
  CHECK(cat.load_from_vfs(vfs));

  fh2::Fh2NavigationSystem nav;
  CHECK(nav.load_from_vfs(vfs));

  fh2::Fh2CollectiblesSystem col;
  col.init(cat, &nav.nav());

  // 150 Bonus Boards (100 XP + 50 Fast Travel).
  CHECK(col.total_boards() == 150);
  CHECK(col.xp_boards_total() == 100);
  CHECK(col.fast_travel_boards_total() == 50);
  CHECK(col.fast_travel_cost(10000) == 10000);

  int xp_got = 0;
  CHECK(col.smash_board(0, &xp_got));
  CHECK(xp_got >= 1000);
  CHECK(!col.smash_board(0, &xp_got));  // idempotent

  // Smash 25 Fast Travel boards (ids 100..124) -> 50% discount -> 5000 CR.
  for (int id = 100; id < 125; ++id) CHECK(col.smash_board(id, &xp_got));
  CHECK(col.fast_travel_cost(10000) == 5000);
  // Smash remaining 25 Fast Travel boards (ids 125..149) -> 100% discount -> 0 CR.
  for (int id = 125; id < 150; ++id) CHECK(col.smash_board(id, &xp_got));
  CHECK(col.fast_travel_cost(10000) == 0);

  // 10 Barn Finds full 7-state machine: NotSpawned -> Pending -> Rumour -> Found -> Restoring -> Ready -> Collected.
  CHECK(col.total_barns() == 10);
  CHECK(col.barn_state(0) == fh2::Fh2BarnState::kNotSpawned);
  CHECK(col.trigger_barn_pending(0));
  CHECK(col.barn_state(0) == fh2::Fh2BarnState::kPending);
  CHECK(col.trigger_barn_rumour(0));
  CHECK(col.barn_state(0) == fh2::Fh2BarnState::kRumour);
  CHECK(col.discover_barn(0));
  CHECK(col.barn_state(0) == fh2::Fh2BarnState::kFound);
  CHECK(col.begin_barn_restoration(0));
  CHECK(col.barn_state(0) == fh2::Fh2BarnState::kRestoring);
  CHECK(!col.advance_barn_restoration(0, 500.0));
  CHECK(col.barn_state(0) == fh2::Fh2BarnState::kRestoring);
  CHECK(col.advance_barn_restoration(0, 5000.0));
  CHECK(col.barn_state(0) == fh2::Fh2BarnState::kReady);
  garage::Garage g;
  int64_t barn_gid = 0;
  CHECK(col.collect_barn(0, &g, &barn_gid));
  CHECK(col.barn_state(0) == fh2::Fh2BarnState::kCollected);
  CHECK(barn_gid > 0 && g.cars.size() == 1u && g.cars.front().is_prize);

  // Speed Trap + Road Discovery via step().
  const auto st1 = col.step(0.5, 1.0, 0.0, 480.0, {0.0, 0.0, 520.0}, 50.0, 40.0);
  CHECK(!st1.speed_events.empty());
  CHECK(col.speed_tracker()->traps_completed() >= 1u);
  CHECK(col.road_discovery().ready());
  CHECK(col.road_discovery().visited_node_count() > 0u);

  // Car Meets: enter hub meet, AI build browser, .fcx showcase pose playback, Showdown drag race.
  fh2::Fh2CarMeetManager meets;
  meets.init(cat.hubs, &vfs);
  CHECK(meets.enter_car_meet("nice", &vfs));
  CHECK(meets.in_car_meet());
  CHECK(meets.showcase_builds().size() >= 4u);
  CHECK(meets.showcase_builds()[0].has_recording);
  const auto pose = meets.sample_showcase_pose(0, 0.75f);
  CHECK(pose.valid);
  CHECK(pose.position[2] > 20.0f && pose.position[2] < 25.0f);

  CHECK(meets.start_showdown(0, 804.67));
  const auto sd = meets.complete_showdown(10.5, 1.1, 1.1, true);
  CHECK(sd.finished && sd.player_won && sd.reward_credits > 15000);
}

void test_fh2_28_save_persistence_and_lavender_importer() {
  TempDir tmp("save_import");
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(make_synthetic_fh2_mount(), shift::vfs::MountLayer::kBaseDisc);

  // 1. OpenWorldSession facade: init -> step(drive::Vehicle) -> actions -> save -> reload.
  {
    fh2::Fh2OpenWorldSession session;
    std::string err;
    CHECK(session.init(vfs, tmp.path, &err));
    CHECK(session.initialized());

    // Step with a real drive::Vehicle.
    drive::CarParams params{};
    drive::Vehicle veh(params);
    veh.reset({0.0, 0.5, 200.0}, 0.0);
    session.step(0.05, veh, true);

    // Trigger modes & progression.
    CHECK(session.start_road_trip(1));
    CHECK(session.start_bucket_list(1));
    session.step(1.0, fh2::Fh2VehicleInput{{100.0, 0.0, 100.0}, {0.0, 0.0, 72.0}, 0.0, 72.0, 4, false, false, false,
                                           false, 850, 0.0, 0.0, 0},
                 true);
    CHECK(session.bucket_list().is_completed(1));

    session.progression().set_skill_points(10);
    CHECK(session.progression().unlock_perk(7));
    CHECK(session.progression().unlock_perk(8));  // 10% upgrade discount

    // Perk-discounted upgrade helper.
    int64_t cr = 50000;
    cars::PartRow part{};
    part.id = 9001;
    part.part_enum = 4;
    part.price = 10000;
    const auto fit = fh2::fh2_fit_upgrade_with_perks(session.garage(), session.garage().selected, part, "Brakes",
                                                     session.progression().perks(), cr);
    CHECK(fit.ok && fit.charged == 9000 && cr == 41000);

    // Save custom MotorsportTuning setup & smash a board.
    drive::MotorsportTuning tune{};
    tune.final_drive = 4.15;
    tune.tyre_psi_front = 28.5;
    session.car_tunes()[session.garage().selected] = tune;
    int xp_out = 0;
    CHECK(session.collectibles().smash_board(100, &xp_out));

    const auto hud = session.hud_summary();
    CHECK(hud.bucket_lists_completed == 1);
    CHECK(hud.bonus_boards_smashed == 1);
    CHECK(hud.fast_travel_cost_cr < 10000);
    CHECK(hud.perks_unlocked >= 3);

    CHECK(session.save(&err));
    const auto paths = fh2::resolve_fh2_save_paths(tmp.path);
    CHECK(fs::is_regular_file(paths.default_save_dir / "fh2_save.txt"));
    CHECK(fs::is_regular_file(paths.default_save_dir / "garage.txt"));
  }

  // Reload into a brand-new session and verify isolated FH2 persistence round-trip.
  {
    fh2::Fh2OpenWorldSession reloaded;
    std::string err;
    CHECK(reloaded.init(vfs, tmp.path, &err));
    CHECK(reloaded.bucket_list().is_completed(1));
    CHECK(reloaded.collectibles().is_board_smashed(100));
    CHECK(reloaded.progression().perks().is_unlocked(7));
    CHECK(reloaded.progression().perks().is_unlocked(8));
    CHECK(reloaded.progression().perks().upgrade_discount_pct() >= 10);
    CHECK(!reloaded.garage().cars.empty());
    CHECK(reloaded.car_tunes().count(reloaded.garage().selected) == 1u);
    CHECK(std::fabs(reloaded.car_tunes().at(reloaded.garage().selected).final_drive - 4.15) < 1e-4);
  }

  // 2. LavenderShiftProfileImporter (read-only import of ForzaProfile.body + PlayerDatabase.sqlite).
  const fs::path export_dir = tmp.path / "lavender_export";
  fs::create_directories(export_dir);
  {
    profile::Body body;
    profile::set_field_int(body.fields, "Main/Credits", 425000, profile::Value::kI32);
    profile::set_field_int(body.fields, "Main/XP", 92000, profile::Value::kI32);
    profile::set_field_int(body.fields, "Main/Level", 14, profile::Value::kI32);
    profile::set_field_int(body.fields, "Main/Wristband", 3, profile::Value::kI32);
    profile::set_field_int(body.fields, "Main/SkillPoints", 9, profile::Value::kI32);
    profile::set_field_int(body.fields, "Main/PerksMask", (1 << 12) | (1 << 7), profile::Value::kU32);
    const auto bytes = profile::serialize_body(body);
    std::ofstream bf(export_dir / "ForzaProfile.body", std::ios::binary | std::ios::trunc);
    bf.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  }
  {
    sqlite3* db = nullptr;
    CHECK(sqlite3_open((export_dir / "PlayerDatabase.sqlite").string().c_str(), &db) == SQLITE_OK);
    const char* sql = R"SQL(
      CREATE TABLE Career_Garage(Id INTEGER, CarId INTEGER, PerformanceIndex REAL, ClassId INTEGER, ColorIndex INTEGER, IsPrize INTEGER);
      INSERT INTO Career_Garage VALUES (1, 2001, 0.865, 5, 2, 0);
      INSERT INTO Career_Garage VALUES (2, 7001, 0.720, 4, 0, 1);
      CREATE TABLE Career_Perks(PerkId INTEGER, Unlocked INTEGER);
      INSERT INTO Career_Perks VALUES (8, 1);
      CREATE TABLE Career_BonusBoards(BoardId INTEGER, Smashed INTEGER);
      INSERT INTO Career_BonusBoards VALUES (0, 1);
      INSERT INTO Career_BonusBoards VALUES (100, 1);
      CREATE TABLE Career_BarnFinds(BarnId INTEGER, State INTEGER, RestoreProgress REAL);
      INSERT INTO Career_BarnFinds VALUES (0, 6, 8000.0);
      CREATE TABLE Career_Championships(ChampionshipId INTEGER, Completed INTEGER, BestPlace INTEGER);
      INSERT INTO Career_Championships VALUES (1, 1, 1);
    )SQL";
    CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_close(db);
  }

  fh2::LavenderShiftProfileImporter importer;
  CHECK(importer.importer_id() == "lavender_shift_fh2");
  CHECK(importer.source_game_id() == "fh2");
  CHECK(importer.can_import(export_dir));

  const auto generic_res = importer.import_read_only(export_dir);
  CHECK(generic_res.ok);
  CHECK(generic_res.save.credits == 425000);
  CHECK(generic_res.save.driver_xp == 92000);
  CHECK(generic_res.save.level == 14);
  CHECK(generic_res.garage.cars.size() == 2u);

  fh2::Fh2SaveState imported_fh2{};
  std::vector<std::string> notes;
  std::string imp_err;
  CHECK(importer.import_to_fh2_state(export_dir, imported_fh2, &notes, &imp_err));
  CHECK(imported_fh2.credits == 425000);
  CHECK(imported_fh2.driver_xp == 92000);
  CHECK(imported_fh2.driver_level == 14);
  CHECK(imported_fh2.wristband_tier == 3);
  CHECK((imported_fh2.perks_mask & (1u << 8)) != 0u);
  CHECK(imported_fh2.bonus_boards_smashed[0] == 1u && imported_fh2.bonus_boards_smashed[100] == 1u);
  CHECK(imported_fh2.barns.size() == 1u && imported_fh2.barns[0].state == fh2::Fh2BarnState::kCollected);
  CHECK(imported_fh2.completed_championships.count(1) == 1u && imported_fh2.won_championships.count(1) == 1u);
}

// Builds a minimal valid read-only Xbox 360 STFS (LIVE) container holding `media.zip`.
std::vector<uint8_t> make_synthetic_tu_stfs(const std::vector<uint8_t>& media_zip_bytes) {
  const uint32_t data_blocks = static_cast<uint32_t>((media_zip_bytes.size() + 0xFFFu) / 0x1000u);
  const uint32_t total_blocks = 1u + std::max<uint32_t>(1u, data_blocks);  // block 0 = file table, blocks 1..N = data
  // Read-only STFS backing block index for small (<170 blocks) container: backing = data_block + 1.
  const size_t total_size = 0xA000u + static_cast<size_t>(total_blocks + 1u) * 0x1000u;
  std::vector<uint8_t> buf(total_size, 0u);

  auto wr_u16_le = [&](size_t off, uint16_t v) {
    buf[off] = static_cast<uint8_t>(v & 0xFFu);
    buf[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
  };
  auto wr_u24_le = [&](size_t off, uint32_t v) {
    buf[off] = static_cast<uint8_t>(v & 0xFFu);
    buf[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    buf[off + 2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
  };
  auto wr_u32_be = [&](size_t off, uint32_t v) {
    buf[off] = static_cast<uint8_t>((v >> 24) & 0xFFu);
    buf[off + 1] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    buf[off + 2] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    buf[off + 3] = static_cast<uint8_t>(v & 0xFFu);
  };

  std::memcpy(buf.data(), "LIVE", 4);
  wr_u32_be(0x0340u, 0xA000u);      // header_size -> data_offset = 0xA000
  wr_u32_be(0x0344u, 0x000B0000u);  // content_type = Title Update
  wr_u32_be(0x0360u, 0x4D530AA4u);  // FH2 Title ID
  buf[0x037Bu] = 0x01u;             // read_only = true
  wr_u16_le(0x037Cu, 1u);           // file_table_block_count = 1
  wr_u24_le(0x037Eu, 0u);           // file_table_block_number = 0
  wr_u32_be(0x0395u, total_blocks);
  wr_u32_be(0x03A9u, 0u);           // STFS descriptor_type = 0

  const std::string_view dname = "FH2 TU2 Synthetic";
  for (size_t i = 0; i < dname.size(); ++i) {
    buf[0x0411u + i * 2u] = 0u;
    buf[0x0411u + i * 2u + 1u] = static_cast<uint8_t>(dname[i]);
  }

  // Block 0 (backing 1 -> 0xB000): 64-byte STFS file entry for "media.zip".
  const size_t ft_off = 0xA000u + 1u * 0x1000u;
  const std::string_view fname = "media.zip";
  std::memcpy(buf.data() + ft_off, fname.data(), fname.size());
  buf[ft_off + 0x28u] = static_cast<uint8_t>(fname.size() | 0x40u);  // contiguous file
  wr_u24_le(ft_off + 0x29u, std::max<uint32_t>(1u, data_blocks));
  wr_u24_le(ft_off + 0x2Fu, 1u);  // starting_block = 1
  buf[ft_off + 0x32u] = 0xFFu;
  buf[ft_off + 0x33u] = 0xFFu;  // parent_index = -1
  wr_u32_be(ft_off + 0x34u, static_cast<uint32_t>(media_zip_bytes.size()));

  // Blocks 1..N (backing 2..N+1 -> 0xC000): payload bytes.
  const size_t payload_off = 0xA000u + 2u * 0x1000u;
  std::memcpy(buf.data() + payload_off, media_zip_bytes.data(), media_zip_bytes.size());
  return buf;
}

void test_fh2_14_16_tu2_stfs_and_offroad_surfaces() {
  // 1. FH2-16 off-road surface profiles & material classification.
  const auto asphalt = fh2::classify_fh2_surface("Road_Asphalt_Dry");
  const auto cobble = fh2::classify_fh2_surface("Nice_Plaza_Cobblestone");
  const auto dirt = fh2::classify_fh2_surface("Castelletto_Dirt_Trail");
  const auto gravel = fh2::classify_fh2_surface("Alpine_Gravel_Pass");
  const auto vineyard = fh2::classify_fh2_surface("Montellino_Vineyard_Field");
  const auto mud = fh2::classify_fh2_surface("Storm_Mud_Mire");
  const auto water = fh2::classify_fh2_surface("Coastal_Shallow_Water");

  CHECK(asphalt.kind == fh2::Fh2SurfaceKind::kAsphalt && !asphalt.off_road && asphalt.grip_scale == 1.0f);
  CHECK(cobble.kind == fh2::Fh2SurfaceKind::kCobblestone && !cobble.off_road && cobble.bumpiness_m > asphalt.bumpiness_m);
  CHECK(dirt.kind == fh2::Fh2SurfaceKind::kDirt && dirt.off_road && dirt.grip_scale < asphalt.grip_scale);
  CHECK(gravel.kind == fh2::Fh2SurfaceKind::kGravel && gravel.off_road && gravel.dust_intensity > 0.5f);
  CHECK(vineyard.kind == fh2::Fh2SurfaceKind::kVineyardField && vineyard.off_road && vineyard.rolling_drag > dirt.rolling_drag);
  CHECK(mud.kind == fh2::Fh2SurfaceKind::kMud && mud.off_road && mud.grip_scale < dirt.grip_scale);
  CHECK(water.kind == fh2::Fh2SurfaceKind::kShallowWater && water.off_road && water.rolling_drag > mud.rolling_drag);

  // 2. FH2-14 Title Update STFS-in-ZIP overlay mount at MountLayer::kTitleUpdate (priority 30 > base disc).
  TempDir tmp("tu2_mount");
  const fs::path base_dir = tmp.path / "base";
  fs::create_directories(base_dir / "media" / "db");
  {
    std::ofstream f(base_dir / "media" / "db" / "tu_marker.txt", std::ios::binary | std::ios::trunc);
    f << "BASE_DISC_V1";
  }

  const auto media_zip = make_stored_zip({
      {"db/tu_marker.txt", str_bytes("TU2_PATCHED_V2")},
      {"gamemodes/anthem/tu2_extra.xml", str_bytes("<Tu2Patch version=\"2\"/>")},
  });
  const auto stfs_bytes = make_synthetic_tu_stfs(media_zip);
  const auto tu_zip_bytes = make_stored_zip({
      {"4D530AA4/000B0000/tu00000001_00000000", stfs_bytes},
  });
  const fs::path tu_zip_path = tmp.path / "fh2_tu2_synthetic.zip";
  {
    std::ofstream f(tu_zip_path, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(tu_zip_bytes.data()), static_cast<std::streamsize>(tu_zip_bytes.size()));
  }

  fh2::Fh2GameModule mod;
  shift::vfs::VirtualFileSystem vfs;
  fh2::Fh2MountStats stats{};
  std::string err;
  CHECK(mod.mount_content(vfs, base_dir, nullptr, &err, &tu_zip_path, &stats));
  CHECK(mod.tu_mounted());
  CHECK(mod.tu_file_count() >= 3u);
  CHECK(stats.base_mounted && stats.tu_mounted);
  CHECK(stats.tu_packages_mounted == 1u);
  CHECK(stats.tu_media_zip_members == 2u);
  CHECK(stats.tu_title_id == 0x4D530AA4u);
  CHECK(stats.tu_display_name == "FH2 TU2 Synthetic");

  const auto origin = vfs.resolve_origin("media/db/tu_marker.txt");
  CHECK(origin.has_value() && origin->layer == shift::vfs::MountLayer::kTitleUpdate);
  std::vector<uint8_t> content;
  CHECK(vfs.read_file("media/db/tu_marker.txt", content, &err));
  CHECK(std::string(content.begin(), content.end()) == "TU2_PATCHED_V2");
  CHECK(vfs.exists("media/gamemodes/anthem/tu2_extra.xml"));
}

void test_fh2_24_showcases_and_festival_banners() {
  // 1. All 6 retail FH2 Showcase event definitions.
  const auto& defs = fh2::canonical_fh2_showcases();
  CHECK(defs.size() == 6u);
  CHECK(defs[0].event_id == 92 && defs[0].slug == "train" && defs[0].hub == "Castelletto" &&
        defs[0].pgeo_stem == "Anim_WBTrain");
  CHECK(defs[1].event_id == 210 && defs[1].slug == "jets" && defs[1].hub == "Nice" &&
        defs[1].pgeo_stem == "Red_Arrows");
  CHECK(defs[2].event_id == 544 && defs[2].slug == "helicopter" && defs[2].hub == "Sisteron" &&
        defs[2].pgeo_stem == "ANIM_Attack_Helicopter_Showcase");
  CHECK(defs[3].event_id == 560 && defs[3].slug == "cargo_plane" && defs[3].hub == "Montellino" &&
        defs[3].pgeo_stem == "Anim_Cargo_Plane_Showcase");
  CHECK(defs[4].event_id == 561 && defs[4].slug == "crop_duster" && defs[4].hub == "San Giovanni" &&
        defs[4].pgeo_stem == "ANIM_Crop_Duster_Showcase");
  CHECK(defs[5].event_id == 562 && defs[5].slug == "balloon" && defs[5].hub == "Saint-Martin" &&
        defs[5].pgeo_stem == "ANIM_Showcase_Event_Balloon_Race");
  for (const auto& ev : defs) {
    CHECK(!ev.title.empty() && !ev.rival_vehicle.empty() && !ev.recording_vpath.empty() && !ev.pgeo_stem.empty());
    CHECK(ev.duration_s > 10.0);
    CHECK(ev.reward_cr >= 35000 && ev.reward_xp >= 3200);
  }

  // 2. Synthetic .fcx recording parsing + smooth waypoint interpolation + invalid rejection.
  const auto fcx_bytes = make_synthetic_fcx();
  std::vector<fh2::Fh2ShowcaseWaypoint> wps;
  std::string err;
  CHECK(fh2::parse_showcase_recording(fcx_bytes, wps, &err));
  CHECK(wps.size() == 4u);
  CHECK(std::fabs(wps.front().time_s - 0.0) < 1e-4);
  CHECK(std::fabs(wps.back().time_s - 1.5) < 1e-4);
  CHECK(wps.front().speed_mps > 25.0f && wps.front().speed_mps < 35.0f);

  const auto mid = fh2::sample_showcase_waypoints(wps, 0.75);
  CHECK(std::fabs(mid.pos[2] - 22.5f) < 0.1f);
  CHECK(std::fabs(mid.pos[1] - 0.2f) < 0.05f);

  const std::vector<uint8_t> bad_bytes = {1, 2, 3, 4};
  std::vector<fh2::Fh2ShowcaseWaypoint> bad_out;
  CHECK(!fh2::parse_showcase_recording(bad_bytes, bad_out, &err));

  // 3. Fh2ShowcaseDirector with real VFS .fcx discovery -> start, step, rival_pose, player win + one-shot claim.
  shift::vfs::VirtualFileSystem vfs;
  auto mem = std::make_shared<shift::vfs::MemoryMount>("fh2_showcase_syn");
  mem->add_file("media/carrecordings/showcase_playercar.fcx", fcx_bytes);
  mem->add_file("media/carrecordings/showcase_displayteam_playercar.fcr", fcx_bytes);
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

  fh2::Fh2ShowcaseDirector director;
  CHECK(director.load_from_vfs(vfs) == 6u);
  CHECK(director.discovered_vfs_recordings() == 2u);

  const std::array<float, 3> anchor{10.0f, 0.0f, 20.0f};
  CHECK(director.start_showcase_by_name("train", &anchor, 0.0f));
  CHECK(director.active() && !director.finished() && director.using_real_recording());
  CHECK(!director.hud_banner().empty());

  int64_t claim_cr = 0;
  int claim_xp = 0;
  CHECK(!director.claim_completion(claim_cr, claim_xp));  // cannot claim before finishing

  director.step(0.75, {10.0f, 0.0f, 25.0f});
  CHECK(director.active() && !director.finished());
  CHECK(director.progress_01() > 0.45f && director.progress_01() < 0.55f);
  const auto pose = director.rival_pose();
  CHECK(std::fabs(pose.pos[0] - 10.0f) < 0.2f);
  CHECK(std::fabs(pose.pos[2] - 42.5f) < 0.2f);

  // Player crosses finish before rival reaches end -> victory!
  const auto fin = director.finish_pos();
  director.step(0.25, fin);
  CHECK(director.finished() && !director.active() && director.player_won());
  CHECK(director.progress_01() == 1.0f);
  CHECK(director.hud_banner().find("VICTORY") != std::string::npos);
  CHECK(director.claim_completion(claim_cr, claim_xp));
  CHECK(claim_cr == defs[0].reward_cr && claim_xp == defs[0].reward_xp);
  CHECK(!director.claim_completion(claim_cr, claim_xp));  // one-shot guard
  CHECK(claim_cr == 0 && claim_xp == 0);

  // 4. Deterministic spline fallback when no VFS recordings exist (rival finishes first -> loss).
  fh2::Fh2ShowcaseDirector fallback_dir;
  CHECK(fallback_dir.start_showcase_by_name("balloon"));
  CHECK(fallback_dir.active() && !fallback_dir.using_real_recording());
  const auto air_start = fallback_dir.rival_pose();
  CHECK(air_start.pos[1] > 40.0f);  // hot air balloon altitude
  fallback_dir.step(100.0, {0.0f, 0.0f, 0.0f});
  CHECK(fallback_dir.finished() && !fallback_dir.player_won());

  // 5. Animated festival banner props generator: count, symmetry, and time-varying wind sway.
  const auto banners_t0 = fh2::build_festival_banners({-344.9f, 6.5f, -5813.2f}, 0.5f, 0.0f, 8u);
  const auto banners_t1 = fh2::build_festival_banners({-344.9f, 6.5f, -5813.2f}, 0.5f, 0.75f, 8u);
  CHECK(banners_t0.size() == 8u && banners_t1.size() == 8u);
  bool sway_changed = false;
  for (size_t i = 0; i < banners_t0.size(); ++i) {
    CHECK(banners_t0[i].height_m > 3.5f && banners_t0[i].height_m < 6.0f);
    CHECK(banners_t0[i].style < 4u);
    if (std::fabs(banners_t0[i].sway_rad - banners_t1[i].sway_rad) > 0.01f) {
      sway_changed = true;
    }
  }
  CHECK(sway_changed);
}

void test_fh2_15_post_processing_zones() {
  constexpr std::string_view kZonesXml = R"xml(
<?xml version="1.0" encoding="utf-8"?>
<!-- Synthetic FH2 regional post-processing zones -->
<PostProcessingZones>
  <PostProcessingZone Name="Nice_Coast" ColorGradingMap="LUT_Nice_Day" ColorGradingMapNight="LUT_Nice_Night" Fog="Nice_Coastal">
    <PostProcessingZoneTriangle>
      <PostProcessingZoneTrianglePoint posX="-500.0" posZ="-6000.0" />
      <PostProcessingZoneTrianglePoint posX="0.0" posZ="-6000.0" />
      <PostProcessingZoneTrianglePoint posX="-250.0" posZ="-5500.0" />
    </PostProcessingZoneTriangle>
  </PostProcessingZone>
  <postprocessingzone name='Sisteron_Mountain' colorgradingmap='LUT_Alps_Day' colorgradingmapnight='LUT_Alps_Night' fog='Alpine'>
    <postprocessingzonetriangle>
      <!-- Reversed winding (CW vs CCW) to verify orientation-independent hit test -->
      <postprocessingzonetrianglepoint posX="-4500.0" posZ="-2000.0"/>
      <postprocessingzonetrianglepoint posX="-4200.0" posZ="-1400.0"/>
      <postprocessingzonetrianglepoint posX="-3900.0" posZ="-2000.0"/>
    </postprocessingzonetriangle>
  </postprocessingzone>
  <PostProcessingZone Name="Montellino_Vineyard" ColorGradingMap="LUT_Tuscany_Day" ColorGradingMapNight="LUT_Tuscany_Night" Fog="Tuscan">
    <PostProcessingZoneTriangle>
      <PostProcessingZoneTrianglePoint posX="8600.0" posZ="-3100.0" />
      <PostProcessingZoneTrianglePoint posX="9200.0" posZ="-3100.0" />
      <PostProcessingZoneTrianglePoint posX="8900.0" posZ="-2500.0" />
    </PostProcessingZoneTriangle>
  </PostProcessingZone>
  <PostProcessingZone Name="Fogsville_Tunnel" ColorGradingMap="LUT_Tunnel" ColorGradingMapNight="LUT_Tunnel" Fog="Fogsville">
    <PostProcessingZoneTriangle>
      <PostProcessingZoneTrianglePoint posX="100.0" posZ="100.0" />
      <PostProcessingZoneTrianglePoint posX="300.0" posZ="100.0" />
      <PostProcessingZoneTrianglePoint posX="200.0" posZ="300.0" />
    </PostProcessingZoneTriangle>
  </PostProcessingZone>
</PostProcessingZones>
)xml";

  std::vector<world::WorldPostZone> zones;
  CHECK(world::parse_post_processing_zones_xml(kZonesXml, zones));
  CHECK(zones.size() == 4u);
  CHECK(zones[0].name == "Nice_Coast");
  CHECK(zones[0].color_grading_day == "LUT_Nice_Day");
  CHECK(zones[0].color_grading_night == "LUT_Nice_Night");
  CHECK(zones[0].fog_preset == "Nice_Coastal");
  CHECK(zones[0].triangles_xz.size() == 1u);

  // Coastal Riviera / Nice sampling
  const auto riviera = world::sample_post_processing_zones(zones, -250.0, -5800.0);
  CHECK(riviera.matched);
  CHECK(riviera.zone_name == "Nice_Coast");
  CHECK(std::fabs(riviera.tint_rgb[0] - 1.03f) < 1e-4f);
  CHECK(std::fabs(riviera.tint_rgb[1] - 1.01f) < 1e-4f);
  CHECK(std::fabs(riviera.tint_rgb[2] - 0.97f) < 1e-4f);
  CHECK(std::fabs(riviera.fog_rgb[0] - 0.72f) < 1e-4f);
  CHECK(std::fabs(riviera.fog_rgb[1] - 0.87f) < 1e-4f);
  CHECK(std::fabs(riviera.fog_rgb[2] - 0.96f) < 1e-4f);
  CHECK(std::fabs(riviera.fog_density - 0.85f) < 1e-4f);
  CHECK(std::fabs(riviera.warmth - 0.08f) < 1e-4f);
  CHECK(std::fabs(riviera.saturation - 1.08f) < 1e-4f);

  // Alpine / Sisteron sampling (reversed triangle winding)
  const auto alpine = world::sample_post_processing_zones(zones, -4200.0, -1800.0);
  CHECK(alpine.matched);
  CHECK(alpine.zone_name == "Sisteron_Mountain");
  CHECK(std::fabs(alpine.tint_rgb[0] - 0.97f) < 1e-4f);
  CHECK(std::fabs(alpine.tint_rgb[1] - 1.00f) < 1e-4f);
  CHECK(std::fabs(alpine.tint_rgb[2] - 1.05f) < 1e-4f);
  CHECK(std::fabs(alpine.fog_rgb[0] - 0.70f) < 1e-4f);
  CHECK(std::fabs(alpine.fog_rgb[1] - 0.82f) < 1e-4f);
  CHECK(std::fabs(alpine.fog_rgb[2] - 0.96f) < 1e-4f);
  CHECK(std::fabs(alpine.fog_density - 0.92f) < 1e-4f);
  CHECK(std::fabs(alpine.warmth - (-0.05f)) < 1e-4f);
  CHECK(std::fabs(alpine.saturation - 1.04f) < 1e-4f);

  // Tuscany / Montellino sampling
  const auto tuscany = world::sample_post_processing_zones(zones, 8900.0, -2900.0);
  CHECK(tuscany.matched);
  CHECK(tuscany.zone_name == "Montellino_Vineyard");
  CHECK(std::fabs(tuscany.tint_rgb[0] - 1.06f) < 1e-4f);
  CHECK(std::fabs(tuscany.tint_rgb[1] - 1.01f) < 1e-4f);
  CHECK(std::fabs(tuscany.tint_rgb[2] - 0.93f) < 1e-4f);
  CHECK(std::fabs(tuscany.fog_rgb[0] - 0.82f) < 1e-4f);
  CHECK(std::fabs(tuscany.fog_rgb[1] - 0.86f) < 1e-4f);
  CHECK(std::fabs(tuscany.fog_rgb[2] - 0.90f) < 1e-4f);
  CHECK(std::fabs(tuscany.fog_density - 0.95f) < 1e-4f);
  CHECK(std::fabs(tuscany.warmth - 0.12f) < 1e-4f);
  CHECK(std::fabs(tuscany.saturation - 1.10f) < 1e-4f);

  // Tunnel / Fogsville elevated fog density
  const auto tunnel = world::sample_post_processing_zones(zones, 200.0, 180.0);
  CHECK(tunnel.matched);
  CHECK(tunnel.zone_name == "Fogsville_Tunnel");
  CHECK(std::fabs(tunnel.fog_density - 1.25f) < 1e-4f);

  // Outside all triangles -> unmatched default
  const auto miss = world::sample_post_processing_zones(zones, 50000.0, 50000.0);
  CHECK(!miss.matched);
  CHECK(miss.zone_name.empty());
  CHECK(std::fabs(miss.fog_density - 1.0f) < 1e-4f);

  // Empty XML returns false
  std::vector<world::WorldPostZone> empty_zones;
  CHECK(!world::parse_post_processing_zones_xml("<!-- empty -->", empty_zones));
  CHECK(empty_zones.empty());

  // OpenWorldBackend VFS integration: parses media/tracks/anthem/ribbon_00/postprocessingzones_safe.xml
  shift::vfs::VirtualFileSystem vfs;
  auto mem = std::make_shared<shift::vfs::MemoryMount>("synth_pp");
  mem->add_file("media/tracks/anthem/ribbon_00/postprocessingzones_safe.xml", str_bytes(kZonesXml));
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

  world::WorldManifest m = world::make_fh2_anthem_manifest();
  m.is_showroom = true;  // allow opening without synthetic .col binary
  world::OpenWorldBackend backend;
  CHECK(backend.open_from_vfs(vfs, m));
  const world::IWorldBackend& iface = backend;
  CHECK(iface.post_zone_count() == 4u);
  const auto via_iface = iface.sample_post_zone(-250.0, -5800.0);
  CHECK(via_iface.matched && via_iface.zone_name == "Nice_Coast");
  CHECK(std::fabs(via_iface.warmth - 0.08f) < 1e-4f);
}

std::vector<uint8_t> make_synthetic_xex2_header(uint32_t title_id) {
  std::vector<uint8_t> buf(0x60u, 0u);
  std::memcpy(buf.data(), "XEX2", 4);
  auto wr_be = [&](size_t off, uint32_t v) {
    buf[off] = static_cast<uint8_t>((v >> 24) & 0xFFu);
    buf[off + 1] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    buf[off + 2] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    buf[off + 3] = static_cast<uint8_t>(v & 0xFFu);
  };
  wr_be(0x14u, 1u);           // 1 optional header
  wr_be(0x18u, 0x00040006u);  // Execution Info key
  wr_be(0x1Cu, 0x30u);        // Execution Info offset
  wr_be(0x3Cu, title_id);     // title_id at offset + 12
  return buf;
}

void test_fh2_21_opening_sequence() {
  TempDir tmp("opening_seq");
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(make_synthetic_fh2_mount(), shift::vfs::MountLayer::kBaseDisc);

  fh2::Fh2OpenWorldSession session;
  std::string err;
  CHECK(session.init(vfs, tmp.path, &err));
  CHECK(session.initialized());

  session.start_opening_sequence();
  CHECK(session.opening().stage() == fh2::Fh2OpeningStage::kSplashIntros);
  CHECK(!session.opening().is_completed());
  CHECK(session.opening().active_video_vpath() == "Media/ui/Videos/splash_intros/Forza_Intro.wmv");
  CHECK(session.opening().cover_car_media() == "LAM_Huracan_15");
  CHECK(session.active_car_media() == "LAM_Huracan_15");

  CHECK(session.opening().advance_stage());
  CHECK(session.opening().stage() == fh2::Fh2OpeningStage::kPressStart);
  CHECK(session.opening().active_video_vpath() == "Media/ui/Videos/PressStart.wmv");

  CHECK(session.opening().advance_stage());
  CHECK(session.opening().stage() == fh2::Fh2OpeningStage::kToneVideo);
  CHECK(session.opening().active_video_vpath() == "Media/ui/Videos/anthem/ToneVideo.wmv");

  CHECK(session.opening().advance_stage());
  CHECK(session.opening().stage() == fh2::Fh2OpeningStage::kHuracanArrivalDrive);
  CHECK(session.opening().active_video_vpath().empty());
  CHECK(session.opening().cover_car_media() == "LAM_Huracan_15");

  CHECK(session.opening().advance_stage());
  CHECK(session.opening().stage() == fh2::Fh2OpeningStage::kStarterCarChoice);
  const auto& starters = session.opening().starter_options();
  CHECK(starters.size() == 3u);
  CHECK(starters[0].media_name == "CHE_CamaroSS_69" && starters[0].year == 1969);
  CHECK(starters[1].media_name == "TOY_SupraRZ_98" && starters[1].year == 1998);
  CHECK(starters[2].media_name == "BMW_Z4_11" && starters[2].year == 2011);
  CHECK(fh2::Fh2OpeningSequence::video_vpath_for_stage(fh2::Fh2OpeningStage::kRoadTripBriefing) ==
        "Media/ui/Videos/anthem/FestivalArrive.wmv");

  // Out-of-bounds starter index rejected.
  CHECK(!session.select_starter_car(99));

  // Selecting starter 0 (1969 Camaro SS) adds car to garage, activates it, kicks off Nice Road Trip, and completes.
  const size_t garage_before = session.garage().cars.size();
  CHECK(session.select_starter_car(0));
  CHECK(session.opening().is_completed());
  CHECK(session.opening().stage() == fh2::Fh2OpeningStage::kCompleted);
  CHECK(session.opening().selected_starter() != nullptr);
  CHECK(session.opening().selected_starter()->media_name == "CHE_CamaroSS_69");
  CHECK(session.active_car_media() == "CHE_CamaroSS_69");
  CHECK(session.garage().cars.size() == garage_before + 1u);
  CHECK(session.garage().selected_car() != nullptr);
  CHECK(session.road_trip().state().active);
  CHECK(session.road_trip().active_hub() != nullptr);
  CHECK(session.road_trip().active_hub()->key == "nice");
  CHECK(session.road_trip().state().distance_remaining_m > 100.0);

  // Completed sequence refuses further stage advance or re-selection.
  CHECK(!session.opening().advance_stage());
  CHECK(!session.select_starter_car(1));

  // Standalone sequence inspection of kRoadTripBriefing video path before final completion.
  fh2::Fh2OpeningSequence standalone;
  CHECK(standalone.select_starter_car(2, false));
  CHECK(standalone.stage() == fh2::Fh2OpeningStage::kRoadTripBriefing);
  CHECK(standalone.active_video_vpath() == "Media/ui/Videos/anthem/FestivalArrive.wmv");
  CHECK(standalone.advance_stage());
  CHECK(standalone.is_completed());
}

void test_fh2_36_fast_and_furious_standalone() {
  CHECK(fh2::kFh2BaseTitleId == 0x4D530AA4u);
  CHECK(fh2::kFh2FastAndFuriousTitleId == 0x4D530AB5u);

  // 1. Base FH2 VFS defaults cleanly to kBase.
  {
    shift::vfs::VirtualFileSystem base_vfs;
    auto mem = make_synthetic_fh2_mount();
    mem->add_file("default.xex", make_synthetic_xex2_header(fh2::kFh2BaseTitleId));
    base_vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
    CHECK(fh2::detect_fh2_edition(base_vfs) == fh2::Fh2EditionKind::kBase);
  }

  // 2. Detection via Title ID 4D530AB5 manifest file.
  {
    shift::vfs::VirtualFileSystem fnf_manifest_vfs;
    auto mem = make_synthetic_fh2_mount();
    mem->add_text("title.manifest", "TitleID=4D530AB5\nName=Forza Horizon 2 Presents Fast & Furious\n");
    fnf_manifest_vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
    CHECK(fh2::detect_fh2_edition(fnf_manifest_vfs) == fh2::Fh2EditionKind::kFastAndFurious);
  }

  // 3. Detection via F&F hero car media asset path.
  {
    shift::vfs::VirtualFileSystem fnf_car_vfs;
    auto mem = make_synthetic_fh2_mount();
    mem->add_file("media/cars/DOD_ChargerRT_70_FnF/car.zip", str_bytes("fnf_car"));
    fnf_car_vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
    CHECK(fh2::detect_fh2_edition(fnf_car_vfs) == fh2::Fh2EditionKind::kFastAndFurious);
  }

  // 4. Detection via XEX2 4D530AB5 header + full 10/10 Tej Parker standalone campaign completion.
  TempDir tmp("fnf_campaign");
  shift::vfs::VirtualFileSystem fnf_vfs;
  auto mem = make_synthetic_fh2_mount();
  mem->add_file("default.xex", make_synthetic_xex2_header(fh2::kFh2FastAndFuriousTitleId));
  fnf_vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
  CHECK(fh2::detect_fh2_edition(fnf_vfs) == fh2::Fh2EditionKind::kFastAndFurious);

  fh2::Fh2OpenWorldSession session;
  std::string err;
  CHECK(session.init(fnf_vfs, tmp.path, &err));
  CHECK(session.edition() == fh2::Fh2EditionKind::kFastAndFurious);
  CHECK(session.fnf_events().size() == 10u);
  CHECK(session.fnf_completed_count() == 0u);
  CHECK(!session.fnf_campaign_completed());
  CHECK(session.fnf_events()[0].hero_car_media == "DOD_ChargerRT_70_FnF");
  CHECK(session.fnf_events()[1].hero_car_media == "TOY_Supra_98_FnF");
  CHECK(session.fnf_events()[9].hero_car_media == "BUG_VeyronSS_11_FnF");

  CHECK(!session.complete_fnf_event(-1));
  CHECK(!session.complete_fnf_event(10));

  const int64_t start_credits = session.progression().credits();
  int64_t expected_reward_sum = 0;
  for (int i = 0; i < 10; ++i) {
    expected_reward_sum += session.fnf_events()[static_cast<size_t>(i)].reward_cr;
    CHECK(session.complete_fnf_event(i));
    CHECK(session.fnf_events()[static_cast<size_t>(i)].completed);
    CHECK(!session.complete_fnf_event(i));  // idempotent
  }
  CHECK(session.fnf_completed_count() == 10u);
  CHECK(session.fnf_campaign_completed());
  CHECK(session.progression().credits() >= start_credits + expected_reward_sum);
  CHECK(session.active_car_media() == "BUG_VeyronSS_11_FnF");

  const auto hud = session.hud_summary();
  CHECK(hud.edition == fh2::Fh2EditionKind::kFastAndFurious);
  CHECK(hud.fnf_events_completed == 10);
  CHECK(hud.fnf_events_total == 10);
}

std::string lower_ascii_str(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

bool ends_with_ci_str(std::string_view s, std::string_view suffix) {
  if (s.size() < suffix.size()) return false;
  const std::string_view tail = s.substr(s.size() - suffix.size());
  for (size_t i = 0; i < suffix.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(tail[i])) !=
        std::tolower(static_cast<unsigned char>(suffix[i]))) {
      return false;
    }
  }
  return true;
}

std::string_view basename_of_vpath(std::string_view path) {
  const size_t slash = path.find_last_of("/\\");
  return (slash == std::string_view::npos) ? path : path.substr(slash + 1u);
}

void test_fh2_35_e2e_career_playtest() {
  TempDir tmp("e2e_career_playtest");
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(make_synthetic_fh2_mount(), shift::vfs::MountLayer::kBaseDisc);

  int64_t expected_credits = 0;
  int expected_xp = 0;
  int expected_level = 1;
  int expected_wristband = 0;
  int expected_skill_points = 0;
  uint32_t expected_perks_mask = 0;
  int expected_perks_unlocked = 0;
  int expected_boards_smashed = 0;
  int64_t expected_ft_cost = 0;
  int expected_barns_collected = 0;
  size_t expected_traps_completed = 0;
  size_t expected_zones_completed = 0;
  double expected_best_trap_mph = 0.0;
  double expected_best_zone_mph = 0.0;
  int expected_champs_completed = 0;
  size_t expected_bucket_lists_completed = 0;
  std::string expected_active_car;
  int64_t expected_selected_gid = 0;
  std::vector<int64_t> expected_garage_car_ids;

  {
    fh2::Fh2OpenWorldSession session;
    std::string err;
    CHECK(session.init(vfs, tmp.path, &err));
    CHECK(session.initialized());

    // 1. Boot & Opening Sequence: Splash -> PressStart -> Tone -> Huracan Arrival -> Starter Choice -> Road Trip.
    session.start_opening_sequence();
    CHECK(session.opening().stage() == fh2::Fh2OpeningStage::kSplashIntros);
    CHECK(session.active_car_media() == "LAM_Huracan_15");
    CHECK(session.opening().advance_stage());
    CHECK(session.opening().stage() == fh2::Fh2OpeningStage::kPressStart);
    CHECK(session.opening().advance_stage());
    CHECK(session.opening().stage() == fh2::Fh2OpeningStage::kToneVideo);
    CHECK(session.opening().advance_stage());
    CHECK(session.opening().stage() == fh2::Fh2OpeningStage::kHuracanArrivalDrive);
    CHECK(session.opening().advance_stage());
    CHECK(session.opening().stage() == fh2::Fh2OpeningStage::kStarterCarChoice);

    const size_t garage_before_starter = session.garage().cars.size();
    CHECK(session.select_starter_car(0));
    CHECK(session.opening().is_completed());
    CHECK(session.active_car_media() == "CHE_CamaroSS_69");
    CHECK(session.garage().cars.size() == garage_before_starter + 1u);
    CHECK(session.road_trip().state().active);
    CHECK(session.road_trip().active_hub() != nullptr && session.road_trip().active_hub()->key == "nice");

    // 2. Drive & accumulate Skill Chain -> bank Skill Points -> unlock a Perk -> claim a Horizon Wheelspin reward.
    for (int i = 0; i < 12; ++i) {
      const double z = 50.0 + static_cast<double>(i) * 20.0;
      fh2::Fh2VehicleInput in{};
      in.position = {0.0, 0.0, z};
      in.velocity = {0.0, 0.0, 40.0};
      in.speed_mps = 40.0;
      in.gear = 4;
      in.is_drifting = true;
      in.player_pi = 865;
      in.skill_score_delta = 5000.0;
      session.step(0.5, in, /*skill_song_active=*/true);
    }
    // Coast cleanly for >= 4.0 s to bank the active Skill Chain with Skill Song 2x multiplier.
    for (int i = 0; i < 9; ++i) {
      const double z = 290.0 + static_cast<double>(i) * 15.0;
      fh2::Fh2VehicleInput in{};
      in.position = {0.0, 0.0, z};
      in.velocity = {0.0, 0.0, 30.0};
      in.speed_mps = 30.0;
      in.gear = 3;
      in.player_pi = 865;
      session.step(0.5, in, /*skill_song_active=*/true);
    }
    CHECK(session.progression().skill_points() >= 5);
    CHECK(session.progression().driver_level() >= 2);
    CHECK(session.progression().pending_wheelspins() >= 1);

    // Unlock adjacent perks (center 12 -> 7 Car Meet -> 8 Upgrade Discount).
    const int sp_before_perk = session.progression().skill_points();
    CHECK(session.progression().unlock_perk(7));
    CHECK(session.progression().unlock_perk(8));
    CHECK(session.progression().perks().is_unlocked(7));
    CHECK(session.progression().perks().is_unlocked(8));
    CHECK(session.progression().perks().unlocked_count() >= 3);
    CHECK(session.progression().skill_points() < sp_before_perk);

    // Claim a Horizon Wheelspin reward.
    const int ws_before = session.progression().pending_wheelspins();
    const int64_t cr_before_ws = session.progression().credits();
    const size_t garage_before_ws = session.garage().cars.size();
    fh2::Fh2WheelspinPrize ws_prize{};
    CHECK(session.progression().spin_wheelspin(ws_prize));
    CHECK(session.progression().pending_wheelspins() == ws_before - 1);
    CHECK(!ws_prize.label.empty());
    if (ws_prize.kind == fh2::Fh2WheelspinPrize::Kind::kCredits) {
      CHECK(ws_prize.credits > 0);
      CHECK(session.progression().credits() == cr_before_ws + ws_prize.credits);
    } else {
      CHECK(ws_prize.car_id > 0);
      const std::map<std::string, int64_t> stock;
      int64_t prize_gid = 0;
      CHECK(garage::award_prize_car(session.garage(), ws_prize.car_id, 0.88, 5, 0, stock, &prize_gid, false));
      CHECK(session.garage().cars.size() == garage_before_ws + 1u);
    }

    // 3. Trigger Speed Trap (z=500) & Speed Zone (z=1000..1400) -> verify records saved.
    {
      fh2::Fh2VehicleInput trap_pre{};
      trap_pre.position = {0.0, 0.0, 480.0};
      trap_pre.velocity = {0.0, 0.0, 55.0};
      trap_pre.speed_mps = 55.0;
      trap_pre.gear = 5;
      trap_pre.player_pi = 865;
      session.step(0.4, trap_pre, false);

      fh2::Fh2VehicleInput trap_post = trap_pre;
      trap_post.position = {0.0, 0.0, 520.0};
      session.step(0.7, trap_post, false);
    }
    CHECK(session.collectibles().speed_tracker() != nullptr);
    CHECK(session.collectibles().speed_tracker()->traps_completed() >= 1u);
    CHECK(session.collectibles().speed_tracker()->best_trap_mph("nice_trap_01") > 30.0);

    {
      fh2::Fh2VehicleInput zone_in{};
      zone_in.position = {0.0, 0.0, 980.0};
      zone_in.velocity = {0.0, 0.0, 50.0};
      zone_in.speed_mps = 50.0;
      zone_in.gear = 5;
      zone_in.player_pi = 865;
      session.step(0.5, zone_in, false);

      for (int z = 1020; z <= 1420; z += 40) {
        zone_in.position = {0.0, 0.0, static_cast<double>(z)};
        session.step(0.8, zone_in, false);
      }
    }
    CHECK(session.collectibles().speed_tracker()->zones_completed() >= 1u);
    CHECK(session.collectibles().speed_tracker()->best_zone_mph("nice_zone_01") > 30.0);
    CHECK(session.hud_summary().speed_traps_completed >= 1u);
    CHECK(session.hud_summary().speed_zones_completed >= 1u);

    // 4. Smash Bonus Boards (1 XP board + 10 Fast Travel boards) -> verify fast_travel_cost_cr drops cleanly.
    const int64_t ft_cost_before = session.hud_summary().fast_travel_cost_cr;
    CHECK(ft_cost_before == 10000);
    int board_xp = 0;
    CHECK(session.collectibles().smash_board(0, &board_xp));
    CHECK(board_xp >= 1000);
    (void)session.progression().add_xp(board_xp, true);
    for (int id = 100; id < 110; ++id) {
      int ft_xp = 0;
      CHECK(session.collectibles().smash_board(id, &ft_xp));
    }
    CHECK(session.collectibles().boards_smashed() == 11);
    CHECK(session.collectibles().fast_travel_boards_smashed() == 10);
    const int64_t ft_cost_after = session.hud_summary().fast_travel_cost_cr;
    CHECK(ft_cost_after < ft_cost_before);
    CHECK(ft_cost_after == 8000);

    // 5. Discover & collect a Barn Find -> verify garage / collectibles count increments.
    if (session.collectibles().barn_state(0) == fh2::Fh2BarnState::kNotSpawned) {
      CHECK(session.collectibles().trigger_barn_pending(0));
    }
    if (session.collectibles().barn_state(0) == fh2::Fh2BarnState::kPending) {
      CHECK(session.collectibles().trigger_barn_rumour(0));
    }
    if (session.collectibles().barn_state(0) == fh2::Fh2BarnState::kRumour) {
      CHECK(session.collectibles().discover_barn(0));
    }
    CHECK(session.collectibles().barn_state(0) == fh2::Fh2BarnState::kFound);
    CHECK(session.collectibles().begin_barn_restoration(0));
    CHECK(session.collectibles().barn_state(0) == fh2::Fh2BarnState::kRestoring);
    CHECK(session.collectibles().advance_barn_restoration(0, 5000.0));
    CHECK(session.collectibles().barn_state(0) == fh2::Fh2BarnState::kReady);

    const size_t garage_before_barn = session.garage().cars.size();
    int64_t barn_gid = 0;
    CHECK(session.collectibles().collect_barn(0, &session.garage(), &barn_gid));
    CHECK(barn_gid > 0);
    CHECK(session.collectibles().barn_state(0) == fh2::Fh2BarnState::kCollected);
    CHECK(session.collectibles().barns_collected_count() == 1);
    CHECK(session.hud_summary().barns_collected == 1);
    CHECK(session.garage().cars.size() == garage_before_barn + 1u);

    // 6. Fast Travel to another hub (Sisteron) -> verify discounted credits deducted & arrival.
    const auto* sisteron = session.catalog().find_hub_by_key("sisteron");
    CHECK(sisteron != nullptr);
    const int64_t cr_before_ft = session.progression().credits();
    CHECK(session.fast_travel_to(sisteron->position, /*is_hub=*/true, &err));
    CHECK(session.progression().credits() == cr_before_ft - ft_cost_after);
    const auto after_ft_state = session.export_save_state();
    CHECK(std::fabs(after_ft_state.position[0] - sisteron->position[0]) < 1e-4);
    CHECK(std::fabs(after_ft_state.position[2] - sisteron->position[2]) < 1e-4);

    // 7. Complete a 4-stage Championship -> verify 20/16/14/12/10/8/6/4 points, podium/trophy payout, completion count.
    const int expected_pts[8] = {20, 16, 14, 12, 10, 8, 6, 4};
    for (int place = 1; place <= 8; ++place) {
      CHECK(fh2::championship_points_for_place(place) == expected_pts[place - 1]);
    }
    fh2::Fh2CarEligibilityInput huracan{};
    huracan.props.year = 2014;
    huracan.pi = 865;
    CHECK(session.start_championship(1, huracan, &err));
    CHECK(session.championship().total_stages() == 4u);
    const auto st0 = session.complete_championship_stage(1);
    const auto st1 = session.complete_championship_stage(2);
    const auto st2 = session.complete_championship_stage(1);
    const auto st3 = session.complete_championship_stage(1);
    CHECK(st0.points_awarded == 20 && st0.credits > 0 && st0.xp > 0);
    CHECK(st1.points_awarded == 16);
    CHECK(st2.points_awarded == 20);
    CHECK(st3.points_awarded == 20);
    const int64_t cr_before_champ_bonus = session.progression().credits();
    const auto champ_out = session.finalize_championship();
    CHECK(champ_out.finished && champ_out.won && champ_out.podium);
    CHECK(champ_out.player_points == 76);
    CHECK(champ_out.bonus_credits > 0);
    CHECK(session.progression().credits() >= cr_before_champ_bonus + champ_out.bonus_credits);
    CHECK(session.road_trip().total_championships_completed() == 1);
    CHECK(session.hud_summary().championships_completed == 1);

    // 8. Complete a Bucket List challenge (`start_bucket_list` -> step to completion).
    CHECK(session.start_bucket_list(1));
    CHECK(session.hud_summary().bucket_list_active);
    session.step(1.0,
                 fh2::Fh2VehicleInput{{100.0, 0.0, 100.0}, {0.0, 0.0, 72.0}, 0.0, 72.0, 4, false, false, false, false,
                                      865, 0.0, 0.0, 0},
                 false);
    CHECK(session.bucket_list().is_completed(1));
    CHECK(session.hud_summary().bucket_lists_completed == 1);

    // 9. Trigger & complete a Head-to-Head Drivatar race (`start_head_to_head`) and enter/leave a Car Meet.
    const traffic::P3 h2h_start{0.0, 0.0, 100.0};
    session.step(0.1,
                 fh2::Fh2VehicleInput{{h2h_start.x, h2h_start.y, h2h_start.z}, {0.0, 0.0, 15.0}, 0.0, 15.0, 2, false,
                                      false, false, false, 865, 0.0, 0.0, 0},
                 false);
    const uint32_t opp_id = session.navigation().spawn_drivatar_ahead(h2h_start, 0.0, 18.0);
    CHECK(opp_id != 0u);
    CHECK(session.start_head_to_head(opp_id));
    CHECK(session.hud_summary().h2h_active);
    const int64_t cr_before_h2h = session.progression().credits();
    const auto h2h_finish = session.navigation().drivatars()->h2h_finish_pos();
    bool h2h_done = false;
    for (int i = 1; i <= 40; ++i) {
      const double frac = static_cast<double>(i) / 40.0;
      const std::array<double, 3> p{h2h_start.x + (h2h_finish[0] - h2h_start.x) * frac, 0.0,
                                    h2h_start.z + (h2h_finish[2] - h2h_start.z) * frac};
      session.step(0.25,
                   fh2::Fh2VehicleInput{p, {0.0, 0.0, 85.0}, 0.0, 85.0, 5, false, false, false, false, 865, 0.0, 0.0,
                                        0},
                   false);
      if (!session.navigation().drivatars()->h2h_active()) {
        h2h_done = true;
        break;
      }
    }
    CHECK(h2h_done);
    CHECK(session.progression().credits() > cr_before_h2h);

    CHECK(session.enter_car_meet("nice"));
    CHECK(session.hud_summary().in_car_meet);
    CHECK(session.hud_summary().car_meet_hub == "nice");
    CHECK(!session.car_meets().showcase_builds().empty());
    session.leave_car_meet();
    CHECK(!session.hud_summary().in_car_meet);

    // 10. Save session and capture full state snapshot for lossless round-trip assertion.
    expected_credits = session.progression().credits();
    expected_xp = session.progression().driver_xp();
    expected_level = session.progression().driver_level();
    expected_wristband = session.progression().wristband_tier();
    expected_skill_points = session.progression().skill_points();
    expected_perks_mask = session.progression().perks().unlocked_mask();
    expected_perks_unlocked = session.progression().perks().unlocked_count();
    expected_boards_smashed = session.collectibles().boards_smashed();
    expected_ft_cost = session.collectibles().fast_travel_cost();
    expected_barns_collected = session.collectibles().barns_collected_count();
    expected_traps_completed = session.collectibles().speed_tracker()->traps_completed();
    expected_zones_completed = session.collectibles().speed_tracker()->zones_completed();
    expected_best_trap_mph = session.collectibles().speed_tracker()->best_trap_mph("nice_trap_01");
    expected_best_zone_mph = session.collectibles().speed_tracker()->best_zone_mph("nice_zone_01");
    expected_champs_completed = session.road_trip().total_championships_completed();
    expected_bucket_lists_completed = session.bucket_list().completed_count();
    expected_active_car = session.active_car_media();
    expected_selected_gid = session.garage().selected;
    for (const auto& c : session.garage().cars) {
      expected_garage_car_ids.push_back(c.car_id);
    }

    CHECK(session.save(&err));
  }

  // Reload into a brand-new Fh2OpenWorldSession pointing at the same temp state_root.
  {
    fh2::Fh2OpenWorldSession reloaded;
    std::string err;
    CHECK(reloaded.init(vfs, tmp.path, &err));
    CHECK(reloaded.initialized());

    CHECK(reloaded.progression().credits() == expected_credits);
    CHECK(reloaded.progression().driver_xp() == expected_xp);
    CHECK(reloaded.progression().driver_level() == expected_level);
    CHECK(reloaded.progression().wristband_tier() == expected_wristband);
    CHECK(reloaded.progression().skill_points() == expected_skill_points);
    CHECK(reloaded.progression().perks().unlocked_mask() == expected_perks_mask);
    CHECK(reloaded.progression().perks().unlocked_count() == expected_perks_unlocked);
    CHECK(reloaded.collectibles().boards_smashed() == expected_boards_smashed);
    CHECK(reloaded.collectibles().fast_travel_cost() == expected_ft_cost);
    CHECK(reloaded.collectibles().barns_collected_count() == expected_barns_collected);
    CHECK(reloaded.collectibles().barn_state(0) == fh2::Fh2BarnState::kCollected);
    CHECK(reloaded.collectibles().speed_tracker() != nullptr);
    CHECK(reloaded.collectibles().speed_tracker()->traps_completed() == expected_traps_completed);
    CHECK(reloaded.collectibles().speed_tracker()->zones_completed() == expected_zones_completed);
    CHECK(std::fabs(reloaded.collectibles().speed_tracker()->best_trap_mph("nice_trap_01") - expected_best_trap_mph) <
          1e-3);
    CHECK(std::fabs(reloaded.collectibles().speed_tracker()->best_zone_mph("nice_zone_01") - expected_best_zone_mph) <
          1e-3);
    CHECK(reloaded.road_trip().total_championships_completed() == expected_champs_completed);
    CHECK(reloaded.bucket_list().completed_count() == expected_bucket_lists_completed);
    CHECK(reloaded.bucket_list().is_completed(1));
    CHECK(reloaded.active_car_media() == expected_active_car);
    CHECK(reloaded.garage().selected == expected_selected_gid);
    CHECK(reloaded.garage().cars.size() == expected_garage_car_ids.size());
    for (size_t i = 0; i < reloaded.garage().cars.size() && i < expected_garage_car_ids.size(); ++i) {
      CHECK(reloaded.garage().cars[i].car_id == expected_garage_car_ids[i]);
    }
  }
}

void test_wave_c1_retail_xml_placements_and_cover_car() {
  // 1. Cover car unification (LAM_Huracan_15) & real Anthem hub coordinates.
  fh2::Fh2GameModule mod;
  CHECK(mod.default_car_media_name() == "LAM_Huracan_15");
  const auto def_spawn = mod.default_spawn();
  CHECK(std::fabs(def_spawn.x - 6276.0) < 1e-3 && std::fabs(def_spawn.y - 120.0) < 1e-3 &&
        std::fabs(def_spawn.z - (-5944.0)) < 1e-3);
  CHECK(mod.named_spawns().size() == 7u);

  fh2::Fh2SaveState def_save{};
  CHECK(def_save.active_car_media == "LAM_Huracan_15");
  CHECK(std::fabs(def_save.position[0] - 6276.0) < 1e-3 && std::fabs(def_save.position[2] - (-5944.0)) < 1e-3);

  const fh2::Fh2Catalog canon = fh2::Fh2Catalog::make_canonical_fallback();
  CHECK(canon.hubs.size() == 6u);
  const auto* nice = canon.find_hub_by_key("nice");
  const auto* sisteron = canon.find_hub_by_key("sisteron");
  const auto* montellino = canon.find_hub_by_key("montellino");
  const auto* castelletto = canon.find_hub_by_key("castelletto");
  const auto* san_giovanni = canon.find_hub_by_key("san_giovanni");
  const auto* saint_martin = canon.find_hub_by_key("saint_martin");
  CHECK(nice && std::fabs(nice->position[0] - (-345.25)) < 1e-3 && std::fabs(nice->position[2] - (-5812.53)) < 1e-3);
  CHECK(sisteron && std::fabs(sisteron->position[0] - (-4254.51)) < 1e-3 &&
        std::fabs(sisteron->position[2] - (-1727.37)) < 1e-3);
  CHECK(montellino && std::fabs(montellino->position[0] - 8887.91) < 1e-3 &&
        std::fabs(montellino->position[2] - (-2859.76)) < 1e-3);
  CHECK(castelletto && std::fabs(castelletto->position[0] - 9544.5) < 1e-3 &&
        std::fabs(castelletto->position[2] - (-7944.3)) < 1e-3);
  CHECK(san_giovanni && std::fabs(san_giovanni->position[0] - 5221.8) < 1e-3 &&
        std::fabs(san_giovanni->position[2] - (-3423.0)) < 1e-3);
  CHECK(saint_martin && std::fabs(saint_martin->position[0] - 1965.0) < 1e-3 &&
        std::fabs(saint_martin->position[2] - (-3075.0)) < 1e-3);
  // Synthetic fallback boards centered around Nice instead of (0,0,0).
  CHECK(canon.bonus_boards.size() == 150u);
  double avg_bx = 0.0, avg_bz = 0.0;
  for (const auto& b : canon.bonus_boards) {
    avg_bx += b.position[0];
    avg_bz += b.position[2];
  }
  avg_bx /= static_cast<double>(canon.bonus_boards.size());
  avg_bz /= static_cast<double>(canon.bonus_boards.size());
  CHECK(std::hypot(avg_bx - (-344.9), avg_bz - (-5813.2)) < 500.0);

  // 2. Retail-format GameObjs.xml + Bucket_Challenges_StartEnd_Locations.xml + airborne_challenges.xml parsing.
  auto mem = std::make_shared<shift::vfs::MemoryMount>("fh2_retail_xml_syn");
  const std::string gameobjs_xml = R"XML(
    <GameObjs>
      <Obj0 GameplayID="DISCOUNT_BOARD_CREDITS_A_01">
        <Pos x="-310.0" y="6.5" z="-5800.0"/>
        <Orientation><XAxis x="1" y="0" z="0"/><YAxis x="0" y="1" z="0"/><ZAxis x="0" y="0" z="1"/></Orientation>
      </Obj0>
      <Obj1 GameplayID="DISCOUNT_BOARD_CREDITS_B_01">
        <Pos x="-420.0" y="7.0" z="-5700.0"/>
        <Orientation><XAxis x="0" y="0" z="-1"/><YAxis x="0" y="1" z="0"/><ZAxis x="1" y="0" z="0"/></Orientation>
      </Obj1>
      <Obj2 GameplayID="DISCOUNT_BOARD_CREDITS_C_01">
        <Pos x="8810.0" y="155.0" z="-2820.0"/>
        <Orientation><XAxis x="1" y="0" z="0"/><YAxis x="0" y="1" z="0"/><ZAxis x="0" y="0" z="1"/></Orientation>
      </Obj2>
      <Obj3 GameplayID="DISCOUNT_BOARD_FAST_TRAVEL_01">
        <Pos x="9500.0" y="4.0" z="-7900.0"/>
        <Orientation><XAxis x="1" y="0" z="0"/><YAxis x="0" y="1" z="0"/><ZAxis x="0" y="0" z="1"/></Orientation>
      </Obj3>
      <Obj4 GameplayID="BARN_FIND_01_CLOSED">
        <Pos x="-4110.0" y="68.0" z="-1700.0"/>
        <Orientation><XAxis x="1" y="0" z="0"/><YAxis x="0" y="1" z="0"/><ZAxis x="0" y="0" z="1"/></Orientation>
      </Obj4>
      <Obj5 GameplayID="BARN_FIND_01_COLL_CLOSED">
        <Pos x="-4110.5" y="68.0" z="-1700.5"/>
        <Orientation><XAxis x="1" y="0" z="0"/><YAxis x="0" y="1" z="0"/><ZAxis x="0" y="0" z="1"/></Orientation>
      </Obj5>
      <Obj6 GameplayID="BARN_FIND_02_CLOSED">
        <Pos x="5200.0" y="180.0" z="-3400.0"/>
        <Orientation><XAxis x="1" y="0" z="0"/><YAxis x="0" y="1" z="0"/><ZAxis x="0" y="0" z="1"/></Orientation>
      </Obj6>
      <Obj7 GameplayID="SPEEDCAMERA_NICE_01_A">
        <Pos x="-360.0" y="6.5" z="-5820.0"/>
        <Orientation><XAxis x="1" y="0" z="0"/><YAxis x="0" y="1" z="0"/><ZAxis x="0" y="0" z="1"/></Orientation>
      </Obj7>
      <Obj8 GameplayID="SPEEDCAMERA_NICE_01_B">
        <Pos x="-340.0" y="6.5" z="-5820.0"/>
        <Orientation><XAxis x="1" y="0" z="0"/><YAxis x="0" y="1" z="0"/><ZAxis x="0" y="0" z="1"/></Orientation>
      </Obj8>
      <Obj9 GameplayID="SPEEDCAMERAZONE_COAST_01_START_A">
        <Pos x="1955.0" y="146.0" z="-3000.0"/>
        <Orientation><XAxis x="1" y="0" z="0"/><YAxis x="0" y="1" z="0"/><ZAxis x="0" y="0" z="1"/></Orientation>
      </Obj9>
      <Obj10 GameplayID="SPEEDCAMERAZONE_COAST_01_START_B">
        <Pos x="1975.0" y="146.0" z="-3000.0"/>
        <Orientation><XAxis x="1" y="0" z="0"/><YAxis x="0" y="1" z="0"/><ZAxis x="0" y="0" z="1"/></Orientation>
      </Obj10>
      <Obj11 GameplayID="SPEEDCAMERAZONE_COAST_01_END_A">
        <Pos x="1955.0" y="146.0" z="-2400.0"/>
        <Orientation><XAxis x="1" y="0" z="0"/><YAxis x="0" y="1" z="0"/><ZAxis x="0" y="0" z="1"/></Orientation>
      </Obj11>
      <Obj12 GameplayID="SPEEDCAMERAZONE_COAST_01_END_B">
        <Pos x="1975.0" y="146.0" z="-2400.0"/>
        <Orientation><XAxis x="1" y="0" z="0"/><YAxis x="0" y="1" z="0"/><ZAxis x="0" y="0" z="1"/></Orientation>
      </Obj12>
      <Obj13 GameplayID="bl02_start">
        <Pos x="8860.0" y="156.0" z="-2790.0"/>
        <Orientation><XAxis x="0" y="0" z="-1"/><YAxis x="0" y="1" z="0"/><ZAxis x="1" y="0" z="0"/></Orientation>
      </Obj13>
    </GameObjs>
  )XML";
  mem->add_file("media/tracks/anthem/ribbon_00/gameobjs.xml", str_bytes(gameobjs_xml));

  const std::string bl_loc_xml = R"XML(
    <NamedTransforms>
      <NamedTransform name='bucket_list_slot_01_start1'>
        <Transform pos.x='-350.0' pos.y='6.5' pos.z='-5810.0' facing.x='0.0' facing.z='1.0'/>
      </NamedTransform>
      <NamedTransform name='bucket_list_slot_01_end1'>
        <Transform pos.x='-350.0' pos.y='6.5' pos.z='-4910.0' facing.x='0.0' facing.z='1.0'/>
      </NamedTransform>
    </NamedTransforms>
  )XML";
  mem->add_file("media/tracks/anthem/ribbon_00/bucket_challenges_startend_locations.xml", str_bytes(bl_loc_xml));

  const std::string barn_retail_xml = R"XML(
    <Activities>
      <Activity type="ActivityBarnFind" name="BarnFind_01">
        <TriggerZone object="BARN_FIND_01_CLOSED" radius="20" maxMPH="50"/>
        <HintRegion x_offset="40" y_offset="-30" x_radius="220" y_radius="220"/>
        <DoorInfo closed_id="BARN_FIND_01_CLOSED" open_id="BARN_FIND_01_OPEN"/>
        <UnlockCar id="7001"/>
        <DistanceDriven distanceMin="2.0" distanceMax="4.0" threshold="1.0"/>
      </Activity>
    </Activities>
  )XML";
  mem->add_file("media/gamemodes.zip", make_stored_zip({{"Anthem/barnfinds.xml", str_bytes(barn_retail_xml)}}));

  const std::string db_sql = R"SQL(
    CREATE TABLE BarnfindCars(Id INTEGER, CarId INTEGER, MediaName TEXT, RestoreDistance REAL);
    INSERT INTO BarnfindCars VALUES (0, 7001, 'FER_250GTO_62', 5000.0);
    INSERT INTO BarnfindCars VALUES (1, 7002, 'MAS_Tipo61_61', 6000.0);
  )SQL";
  mem->add_file("media/db/gamedb.slt", build_sqlite_bytes(db_sql));

  const std::string airborne_xml = R"XML(
    <AirborneChallenges>
      <ChallengeEvent eventid="92" refname="HorizonExpress">
        <Names objectfilename="Anim_WBTrain" anim_in_race="Train_Race"/>
        <Timing in_race_anim_cross_start_time="4.0" in_race_anim_cross_finish_time="58.0"/>
        <TimingCheckpoints>
          <Checkpoint time="0.0" splinedisttonext="50.0" additionalrubberbandoffset="0.0"/>
          <Checkpoint time="4.0" splinedisttonext="800.0" additionalrubberbandoffset="0.0"/>
          <Checkpoint time="58.0" splinedisttonext="0.0" additionalrubberbandoffset="0.0"/>
        </TimingCheckpoints>
      </ChallengeEvent>
      <ChallengeEvent eventid="210" refname="RedArrows">
        <Names objectfilename="Red_Arrows" anim_in_race="Jets_Race"/>
        <Timing in_race_anim_cross_start_time="2.0" in_race_anim_cross_finish_time="48.0"/>
        <TimingCheckpoints>
          <Checkpoint time="2.0" splinedisttonext="900.0" additionalrubberbandoffset="0.0"/>
          <Checkpoint time="48.0" splinedisttonext="0.0" additionalrubberbandoffset="0.0"/>
        </TimingCheckpoints>
      </ChallengeEvent>
      <ChallengeEvent eventid="544" refname="AttackHelicopter">
        <Names objectfilename="ANIM_Attack_Helicopter_Showcase" anim_in_race="Heli_Race"/>
        <Timing in_race_anim_cross_start_time="3.0" in_race_anim_cross_finish_time="55.0"/>
      </ChallengeEvent>
      <ChallengeEvent eventid="560" refname="CargoPlane">
        <Names objectfilename="Anim_Cargo_Plane_Showcase" anim_in_race="Cargo_Race"/>
        <Timing in_race_anim_cross_start_time="5.0" in_race_anim_cross_finish_time="61.0"/>
      </ChallengeEvent>
      <ChallengeEvent eventid="561" refname="CropDuster">
        <Names objectfilename="ANIM_Crop_Duster_Showcase" anim_in_race="Duster_Race"/>
        <Timing in_race_anim_cross_start_time="2.5" in_race_anim_cross_finish_time="51.5"/>
      </ChallengeEvent>
      <ChallengeEvent eventid="562" refname="Balloon">
        <Names objectfilename="ANIM_Showcase_Event_Balloon_Race" anim_in_race="Balloon_Race"/>
        <Timing in_race_anim_cross_start_time="1.0" in_race_anim_cross_finish_time="64.0"/>
      </ChallengeEvent>
    </AirborneChallenges>
  )XML";
  mem->add_file("media/tracks/anthem/airborne_challenges.xml", str_bytes(airborne_xml));

  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

  fh2::Fh2Catalog cat;
  CHECK(cat.load_from_vfs(vfs));
  CHECK(cat.stats.used_gameobjs_xml);
  CHECK(cat.stats.used_airborne_challenges_xml);
  CHECK(cat.stats.gameobjs_parsed == 14u);

  // Bonus Boards: exact 4 parsed from GameObjs.xml (NOT overwritten with synthetic spiral!).
  CHECK(cat.bonus_boards.size() == 4u);
  CHECK(cat.stats.boards_from_gameobjs == 4u);
  CHECK(cat.bonus_boards[0].kind == fh2::Fh2BonusBoardKind::kXp && cat.bonus_boards[0].xp_value == 5000);
  CHECK(std::fabs(cat.bonus_boards[0].position[0] - (-310.0)) < 1e-3);
  CHECK(cat.bonus_boards[1].kind == fh2::Fh2BonusBoardKind::kXp && cat.bonus_boards[1].xp_value == 10000);
  CHECK(cat.bonus_boards[2].kind == fh2::Fh2BonusBoardKind::kXp && cat.bonus_boards[2].xp_value == 20000);
  CHECK(cat.bonus_boards[3].kind == fh2::Fh2BonusBoardKind::kFastTravel && cat.bonus_boards[3].xp_value == 0);

  // Barn Finds: BARN_FIND_01_CLOSED deduplicated against BARN_FIND_01_COLL_CLOSED + bound to gamedb BarnfindCars.
  CHECK(cat.stats.barns_from_gameobjs == 2u);
  CHECK(cat.barn_finds.size() == 10u);
  CHECK(cat.barn_finds[0].car_id == 7001 && cat.barn_finds[0].car_media == "FER_250GTO_62");
  CHECK(std::fabs(cat.barn_finds[0].position[0] - (-4110.0)) < 1e-3 &&
        std::fabs(cat.barn_finds[0].position[2] - (-1700.0)) < 1e-3);
  CHECK(std::fabs(cat.barn_finds[0].rumour_center[0] - (-4070.0)) < 1e-3);
  CHECK(cat.barn_finds[1].car_id == 7002 && cat.barn_finds[1].car_media == "MAS_Tipo61_61");
  CHECK(std::fabs(cat.barn_finds[1].position[0] - 5200.0) < 1e-3 &&
        std::fabs(cat.barn_finds[1].position[2] - (-3400.0)) < 1e-3);

  // Speed Traps & Speed Zones from GameObjs.xml paired A/B poles & entry/exit markers.
  CHECK(cat.stats.traps_from_gameobjs == 1u);
  CHECK(cat.speed_activities.traps.size() == 1u);
  CHECK(std::fabs(cat.speed_activities.traps[0].gate.center[0] - (-350.0)) < 1e-3);
  CHECK(std::fabs(cat.speed_activities.traps[0].gate.width - 20.0) < 1e-3);
  CHECK(cat.stats.zones_from_gameobjs == 1u);
  CHECK(cat.speed_activities.zones.size() == 1u);
  CHECK(std::fabs(cat.speed_activities.zones[0].gate1.center[2] - (-3000.0)) < 1e-3);
  CHECK(std::fabs(cat.speed_activities.zones[0].gate2.center[2] - (-2400.0)) < 1e-3);
  CHECK(std::fabs(cat.speed_activities.zones[0].corridor_distance_m - 600.0) < 1e-3);

  // Bucket Lists from NamedTransform + GameObjs bl02_start.
  const auto* bl1 = cat.find_bucket_list(1);
  const auto* bl2 = cat.find_bucket_list(2);
  CHECK(bl1 != nullptr && std::fabs(bl1->start_pos[0] - (-350.0)) < 1e-3 &&
        std::fabs(bl1->end_pos[2] - (-4910.0)) < 1e-3);
  CHECK(bl2 != nullptr && std::fabs(bl2->start_pos[0] - 8860.0) < 1e-3 &&
        std::fabs(bl2->start_yaw_rad - 1.5707963) < 1e-2);

  // airborne_challenges.xml 6 Showcases on catalog + Fh2ShowcaseDirector.
  CHECK(cat.showcases.size() == 6u);
  const auto* sc92 = cat.find_showcase_by_event_id(92);
  const auto* sc210 = cat.find_showcase_by_event_id(210);
  const auto* sc544 = cat.find_showcase_by_event_id(544);
  const auto* sc560 = cat.find_showcase_by_event_id(560);
  const auto* sc561 = cat.find_showcase_by_event_id(561);
  const auto* sc562 = cat.find_showcase_by_event_id(562);
  CHECK(sc92 && sc92->pgeo_stem == "Anim_WBTrain" && std::fabs(sc92->duration_s - 54.0) < 1e-3 &&
        sc92->timing_checkpoints.size() == 3u);
  CHECK(sc210 && sc210->pgeo_stem == "Red_Arrows" && std::fabs(sc210->duration_s - 46.0) < 1e-3);
  CHECK(sc544 && sc544->pgeo_stem == "ANIM_Attack_Helicopter_Showcase" && std::fabs(sc544->duration_s - 52.0) < 1e-3);
  CHECK(sc560 && sc560->pgeo_stem == "Anim_Cargo_Plane_Showcase" && std::fabs(sc560->duration_s - 56.0) < 1e-3);
  CHECK(sc561 && sc561->pgeo_stem == "ANIM_Crop_Duster_Showcase" && std::fabs(sc561->duration_s - 49.0) < 1e-3);
  CHECK(sc562 && sc562->pgeo_stem == "ANIM_Showcase_Event_Balloon_Race" && std::fabs(sc562->duration_s - 63.0) < 1e-3);

  fh2::Fh2ShowcaseDirector dir;
  (void)dir.load_from_vfs(vfs);
  CHECK(dir.loaded_airborne_xml());
  CHECK(dir.events().size() == 6u);
  CHECK(dir.start_showcase(544));  // start by retail event_id (Attack Helicopter)
  CHECK(dir.active_event() != nullptr && dir.active_event()->event_id == 544);
  CHECK(std::fabs(dir.duration_sec() - 52.0) < 0.2);
  const auto fin = dir.finish_pos();
  dir.step(10.0, fin);
  CHECK(dir.finished() && dir.player_won());
  int64_t cr = 0;
  int xp = 0;
  CHECK(dir.claim_completion(cr, xp));
  CHECK(cr == 42000 && xp == 3800);
  CHECK(!dir.claim_completion(cr, xp));  // one-shot payout guard
}

void test_wave_c1_bucket_lists_speed_rerun_championship_fast_travel() {
  TempDir tmp("wave_c1_gameplay");
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(make_synthetic_fh2_mount(), shift::vfs::MountLayer::kBaseDisc);

  fh2::Fh2OpenWorldSession session;
  std::string err;
  CHECK(session.init(vfs, tmp.path, &err));
  CHECK(session.active_car_media() == "LAM_Huracan_15");

  // 1. All 5 Bucket List objective types completing via Fh2OpenWorldSession::step() (including drive::Vehicle overload).
  //    (a) kSpeed (id 1)
  CHECK(session.start_bucket_list(1));
  session.step(1.0,
               fh2::Fh2VehicleInput{{100.0, 0.0, 100.0}, {0.0, 0.0, 75.0}, 0.0, 75.0, 5, false, false, false, false,
                                    865, 0.0, 0.0, 0},
               false);
  CHECK(session.bucket_list().is_completed(1));

  //    (b) kSkillScore (id 2) via extended drive::Vehicle step() overload!
  const auto* bl2 = session.catalog().find_bucket_list(2);
  CHECK(bl2 != nullptr && bl2->objective == fh2::Fh2BucketListObjective::kSkillScore);
  drive::CarParams params{};
  drive::Vehicle veh(params);
  veh.reset({bl2->start_pos[0], bl2->start_pos[1], bl2->start_pos[2]}, 0.0);
  CHECK(session.start_bucket_list(2));
  session.step(1.0, veh, bl2->target_value + 250.0, 0.0, 0, false, true);
  CHECK(session.bucket_list().is_completed(2));

  //    (c) kTimeToDestination (id 3) via extended drive::Vehicle step() overload!
  const auto* bl3 = session.catalog().find_bucket_list(3);
  CHECK(bl3 != nullptr && bl3->objective == fh2::Fh2BucketListObjective::kTimeToDestination);
  CHECK(session.start_bucket_list(3));
  veh.reset({bl3->end_pos[0], bl3->end_pos[1], bl3->end_pos[2]}, 0.0);
  session.step(1.0, veh, 0.0, 0.0, 0, false, false);
  CHECK(session.bucket_list().is_completed(3));

  //    (d) kDrift (id 4) via extended drive::Vehicle step() overload!
  const auto* bl4 = session.catalog().find_bucket_list(4);
  CHECK(bl4 != nullptr && bl4->objective == fh2::Fh2BucketListObjective::kDrift);
  CHECK(session.start_bucket_list(4));
  session.step(1.0, veh, 0.0, bl4->target_value + 500.0, 0, false, false);
  CHECK(session.bucket_list().is_completed(4));

  //    (e) kNearMiss (id 5) via extended drive::Vehicle step() overload!
  const auto* bl5 = session.catalog().find_bucket_list(5);
  CHECK(bl5 != nullptr && bl5->objective == fh2::Fh2BucketListObjective::kNearMiss);
  CHECK(session.start_bucket_list(5));
  session.step(1.0, veh, 0.0, 0.0, static_cast<int>(bl5->target_value) + 1, false, false);
  CHECK(session.bucket_list().is_completed(5));
  CHECK(session.hud_summary().bucket_lists_completed == 5);

  // 2. Speed Trap re-run PB & Speed Zone live average speed + Road Discovery on Fh2HudSummary.
  fh2::Fh2VehicleInput in{};
  in.position = {0.0, 0.0, 480.0};
  in.velocity = {0.0, 0.0, 45.0};
  in.speed_mps = 45.0;  // ~100.7 mph
  session.step(0.5, in, false);
  in.position = {0.0, 0.0, 520.0};
  session.step(0.8, in, false);
  const double pb1 = session.collectibles().speed_tracker()->best_trap_mph("nice_trap_01");
  CHECK(pb1 > 95.0 && pb1 < 106.0);
  CHECK(session.hud_summary().speed_traps_cleared == 1u);
  CHECK(session.hud_summary().last_speed_event_is_pb);

  // Wait past 8s cooldown and re-run the SAME Speed Trap faster -> beats personal best!
  in.position = {0.0, 0.0, 480.0};
  in.speed_mps = 65.0;  // ~145.4 mph
  session.step(9.0, in, false);
  in.position = {0.0, 0.0, 520.0};
  session.step(0.6, in, false);
  const double pb2 = session.collectibles().speed_tracker()->best_trap_mph("nice_trap_01");
  CHECK(pb2 > pb1 + 35.0);
  CHECK(session.hud_summary().last_speed_event_is_pb);
  CHECK(session.hud_summary().last_speed_event_kmh > 220.0);

  // Speed Zone live tracking & completion (z=1000..1400).
  in.position = {0.0, 0.0, 980.0};
  in.speed_mps = 50.0;
  session.step(0.5, in, false);
  in.position = {0.0, 0.0, 1040.0};
  session.step(1.2, in, false);
  in.position = {0.0, 0.0, 1200.0};
  session.step(3.2, in, false);
  const auto mid_hud = session.hud_summary();
  CHECK(mid_hud.speed_zone_active);
  CHECK(!mid_hud.active_speed_zone_name.empty());
  CHECK(mid_hud.active_speed_zone_avg_kmh > 50.0);
  in.position = {0.0, 0.0, 1420.0};
  session.step(4.4, in, false);
  const auto end_hud = session.hud_summary();
  CHECK(!end_hud.speed_zone_active);
  CHECK(end_hud.speed_zones_cleared == 1u);
  CHECK(end_hud.roads_total > 0);

  // 3. 4-Stage Championship progression with advance_to_next_stage(), is_championship_complete(), trophy award.
  fh2::Fh2CarEligibilityInput huracan{};
  huracan.props.year = 2015;
  huracan.pi = 865;
  CHECK(session.start_championship(1, huracan, &err));
  CHECK(!session.championship().is_championship_complete());
  for (int stage = 0; stage < 4; ++stage) {
    const auto p = session.complete_championship_stage(1);
    CHECK(p.points_awarded == 20);
    const bool has_next = session.advance_championship_stage();
    CHECK(has_next == (stage < 3));
  }
  CHECK(session.championship().is_championship_complete());
  const auto ch_out = session.finalize_championship();
  CHECK(ch_out.finished && ch_out.won && ch_out.trophy_awarded);
  CHECK(ch_out.player_points == 80);
  CHECK(session.hud_summary().championship_trophies == 1);

  // 4. Fast Travel cost formula: ONLY Fast Travel boards reduce cost; XP boards do NOT; perk gates non-hub travel.
  CHECK(session.fast_travel_cost_cr() == 10000);
  CHECK(!session.can_fast_travel(/*is_hub=*/false));
  CHECK(session.can_fast_travel(/*is_hub=*/true));
  int xp_got = 0;
  for (int id = 0; id < 20; ++id) CHECK(session.collectibles().smash_board(id, &xp_got));
  CHECK(session.fast_travel_cost_cr() == 10000);  // XP boards did not change Fast Travel cost!
  for (int id = 100; id < 150; ++id) CHECK(session.collectibles().smash_board(id, &xp_got));
  CHECK(session.fast_travel_cost_cr() == 0);  // 50/50 Fast Travel boards -> 0 CR!
  session.progression().set_skill_points(20);
  CHECK(session.progression().unlock_perk(7));
  CHECK(session.progression().unlock_perk(2));
  CHECK(session.progression().unlock_perk(1));  // Fast Travel Anywhere
  CHECK(session.can_fast_travel(/*is_hub=*/false));
  CHECK(session.fast_travel_to({-344.9, 6.5, -5813.2}, /*is_hub=*/false, &err));
}

int run_corpus() {
  const char* iso_env = std::getenv("SHIFT_FH2_ISO");
  if (!iso_env || !*iso_env) iso_env = std::getenv("SHIFT_FH2_ROOT");
  if (!iso_env || !*iso_env) {
    std::printf("fh2_gameplay_tests --corpus: SHIFT_FH2_ISO/SHIFT_FH2_ROOT unset, skipping\n");
    return 77;
  }
  const fs::path iso_path(iso_env);
  std::error_code ec;
  if (!fs::exists(iso_path, ec)) {
    std::printf("fh2_gameplay_tests --corpus: SHIFT_FH2_ISO/SHIFT_FH2_ROOT path does not exist, skipping\n");
    return 77;
  }

  fs::path tu_path;
  const char* tu_env = std::getenv("SHIFT_FH2_TU");
  if (tu_env && *tu_env && fs::exists(fs::path(tu_env), ec)) {
    tu_path = fs::path(tu_env);
  }

  fh2::Fh2GameModule mod;
  shift::vfs::VirtualFileSystem vfs;
  fh2::Fh2MountStats mount_stats{};
  std::string err;
  CHECK(mod.mount_content(vfs, iso_path, nullptr, &err, tu_path.empty() ? nullptr : &tu_path, &mount_stats));
  if (!tu_path.empty()) {
    CHECK(mod.tu_mounted());
    CHECK(mod.tu_file_count() > 0u);
    CHECK(mount_stats.tu_packages_mounted >= 1u || fs::is_directory(tu_path));
    const auto db_origin = vfs.resolve_origin("media/db/gamedb.slt");
    CHECK(db_origin.has_value() && db_origin->layer == shift::vfs::MountLayer::kTitleUpdate);
  }

  // 1. Validate FH2 Catalog from real gamedb.slt + gamemodes.zip + carchallenges.zip.
  fh2::Fh2Catalog cat;
  CHECK(cat.load_from_vfs(vfs, &err));
  CHECK(cat.stats.used_db);
  CHECK(cat.stats.db_tables_found >= 6u);
  CHECK(cat.hubs.size() == 6u);
  CHECK(cat.perks.size() == 25u);
  CHECK(cat.bucket_lists.size() >= 30u);
  CHECK(cat.bonus_boards.size() >= 150u);
  CHECK(cat.barn_finds.size() >= 10u);

  // 2. Validate real Anthem.nav & GPS routing.
  fh2::Fh2NavigationSystem nav;
  CHECK(nav.load_from_vfs(vfs, 2014, &err));
  CHECK(nav.ready());
  CHECK(nav.nav().nodes.size() > 1000u);
  CHECK(nav.roads().roads().size() > 100u);
  CHECK(nav.gps_solver().ready());

  // 3. Validate Car Meet .fcx recording playback when present on disc.
  fh2::Fh2CarMeetManager meets;
  meets.init(cat.hubs, &vfs);
  CHECK(meets.enter_car_meet("nice", &vfs));
  for (size_t i = 0; i < meets.showcase_builds().size(); ++i) {
    if (meets.showcase_builds()[i].has_recording) {
      const auto pose = meets.sample_showcase_pose(i, 0.5f);
      CHECK(pose.valid);
      break;
    }
  }

  // 4. Validate real FH2 disc .fcx/.fcr Showcase Event discovery & playback (FH2-24).
  fh2::Fh2ShowcaseDirector showcases;
  const size_t paired = showcases.load_from_vfs(vfs);
  CHECK(showcases.discovered_vfs_recordings() > 0u);
  CHECK(paired == 6u);
  CHECK(showcases.start_showcase_by_name("jets"));
  CHECK(showcases.active() && showcases.using_real_recording());
  const auto p0 = showcases.rival_pose();
  showcases.step(2.0, {0.0f, 0.0f, 0.0f});
  const auto p1 = showcases.rival_pose();
  CHECK(std::hypot(p1.pos[0] - p0.pos[0], p1.pos[2] - p0.pos[2]) > 0.1f);

  // 5. Full-disc car archive sweep (FH2-05 / FH2-09): all Media/cars/*.zip containing .carbin.
  size_t car_zips_total = 0;
  size_t car_zips_passed = 0;
  for (const auto& zpath : vfs.list_files("media/cars")) {
    if (!ends_with_ci_str(zpath, ".zip")) continue;
    shift::vfs::StreamingZipArchive szip;
    std::string zerr;
    if (!szip.open(vfs, zpath, &zerr)) {
      std::fprintf(stderr, "corpus car zip open failed (%s): %s\n", zpath.c_str(), zerr.c_str());
      ++car_zips_total;
      continue;
    }
    const auto members = szip.list_members();
    std::vector<std::string> exterior_carbins;
    std::vector<std::string> fallback_carbins;
    bool has_xds = false;
    for (const auto& m : members) {
      const std::string ml = lower_ascii_str(m);
      const std::string_view base = basename_of_vpath(ml);
      if (ends_with_ci_str(base, ".xds")) {
        has_xds = true;
      } else if (ends_with_ci_str(base, ".carbin")) {
        if (base.rfind("stripped_", 0) == 0u) continue;
        if (ml.find("cockpit") == std::string::npos && ml.find("damage") == std::string::npos &&
            ml.find("decal") == std::string::npos && ml.find("wheel") == std::string::npos &&
            ml.find("rotor") == std::string::npos && ml.find("caliper") == std::string::npos &&
            ml.find("brake") == std::string::npos) {
          exterior_carbins.push_back(m);
        } else {
          fallback_carbins.push_back(m);
        }
      }
    }
    if (exterior_carbins.empty() && fallback_carbins.empty()) {
      continue;  // non-car helper archive
    }
    ++car_zips_total;
    auto by_len = [](const std::string& a, const std::string& b) {
      return (a.size() != b.size()) ? (a.size() < b.size()) : (a < b);
    };
    std::sort(exterior_carbins.begin(), exterior_carbins.end(), by_len);
    std::sort(fallback_carbins.begin(), fallback_carbins.end(), by_len);
    std::vector<std::string> ordered = std::move(exterior_carbins);
    ordered.insert(ordered.end(), fallback_carbins.begin(), fallback_carbins.end());

    bool car_ok = false;
    std::string last_cerr;
    for (const auto& cb_mem : ordered) {
      std::vector<uint8_t> cb_bytes;
      fh1::Carbin carbin{};
      if (!szip.read_member(cb_mem, cb_bytes, &last_cerr) || !fh1::parse_carbin(cb_bytes, carbin, &last_cerr)) {
        continue;
      }
      size_t mesh_count = 0;
      size_t vertex_count = 0;
      for (const auto& part : carbin.parts) {
        mesh_count += part.subsections.size();
        vertex_count += part.lod0_pool.vertex_count() + part.lod_pool.vertex_count();
      }
      if (!carbin.parts.empty() && mesh_count > 0u && vertex_count > 0u) {
        car_ok = true;
        break;
      }
    }
    if (car_ok && has_xds) {
      ++car_zips_passed;
    } else {
      std::fprintf(stderr, "corpus car zip check failed (%s): parsed=%d has_xds=%d err=%s\n", zpath.c_str(),
                   car_ok ? 1 : 0, has_xds ? 1 : 0, last_cerr.c_str());
    }
  }
  std::printf("  cars: %zu/%zu\n", car_zips_passed, car_zips_total);
  CHECK(car_zips_total >= 200u);
  CHECK(car_zips_passed == car_zips_total);

  // 6. All gamedb.slt drivable cars (216/216): physics unit scaling, PI, redline, OEM paints & engine metadata.
  shift::catalog::ForzaSqliteCatalog sql_cat;
  CHECK(sql_cat.load_from_vfs(vfs, mod.layout(), &err));
  CHECK(sql_cat.has_table("Combo_Colors"));
  size_t drivable_total = 0;
  size_t drivable_valid = 0;
  size_t oem_paint_cars = 0;
  size_t cyl_meta_cars = 0;
  size_t asp_meta_cars = 0;
  for (const auto& c : sql_cat.cars()) {
    if (!c.drivable || c.media_name.empty()) continue;
    ++drivable_total;
    const auto phys = sql_cat.query_car_physics(c.id);
    const double mass_kg = (phys.mass_kg > 0.0) ? phys.mass_kg : c.curb_weight;
    const bool mass_ok = std::isfinite(mass_kg) && mass_kg >= 300.0 && mass_kg <= 5000.0;
    const bool power_ok = std::isfinite(phys.peak_power_kw) && phys.peak_power_kw > 0.0;
    const bool pi_ok = c.performance_index >= 100 && c.performance_index <= 999;
    const bool redline_ok = std::isfinite(phys.redline_rpm) && phys.redline_rpm >= 3000.0 &&
                            phys.redline_rpm <= 15000.0;
    if (mass_ok && power_ok && pi_ok && redline_ok) {
      ++drivable_valid;
    } else {
      std::fprintf(stderr,
                   "corpus gamedb car invalid (%s id=%lld): mass=%.1f power=%.1f pi=%d redline=%.1f\n",
                   c.media_name.c_str(), static_cast<long long>(c.id), mass_kg, phys.peak_power_kw,
                   c.performance_index, phys.redline_rpm);
    }
    if (c.has_oem_paint || !sql_cat.query_car_oem_paints(c.id).empty()) ++oem_paint_cars;
    if (c.cylinder_count > 0) ++cyl_meta_cars;
    if (c.aspiration_code == 'N' || c.aspiration_code == 'T' || c.aspiration_code == 'S') ++asp_meta_cars;
  }
  std::printf("  gamedb drivable cars: %zu/%zu (oem_paints=%zu, cyl=%zu, asp=%zu)\n", drivable_valid, drivable_total,
              oem_paint_cars, cyl_meta_cars, asp_meta_cars);
  CHECK(drivable_total >= 200u);
  CHECK(drivable_valid == drivable_total);
  CHECK(oem_paint_cars > 180u);
  CHECK(cyl_meta_cars >= 180u);
  CHECK(asp_meta_cars == drivable_total);

  // 7. 970 Engine FSB4 Banks (Media/audio/cars/Engines/Soundbanks/LOD1/*.fsb) + signature matching.
  std::vector<std::string> lod1_fsbs;
  for (const auto& f : vfs.list_files("media/audio/cars/engines/soundbanks/lod1")) {
    if (ends_with_ci_str(f, ".fsb")) lod1_fsbs.push_back(f);
  }
  CHECK(lod1_fsbs.size() >= 900u);
  size_t fsb4_magic_ok = 0;
  for (const auto& f : lod1_fsbs) {
    std::vector<uint8_t> hdr;
    const bool got = vfs.read_file_range(f, 0, 4, hdr, nullptr) || vfs.read_file(f, hdr, nullptr);
    if (got && hdr.size() >= 4u && std::memcmp(hdr.data(), "FSB4", 4) == 0) {
      ++fsb4_magic_ok;
    }
  }
  CHECK(fsb4_magic_ok == lod1_fsbs.size());

  struct EngineProbe {
    const char* car_media;
    int cylinders;
    char aspiration;
    bool rotary;
  };
  static constexpr EngineProbe kEngineProbes[] = {
      {"FER_F40_87", 8, 'T', false},
      {"ACU_IntegraR_01", 4, 'N', false},
      {"LAM_Huracan_15", 10, 'N', false},
      {"FER_Enzo_02", 12, 'N', false},
      {"MAZ_RX7_97", 2, 'N', true},
  };
  for (const auto& probe : kEngineProbes) {
    int best_score = -100000;
    std::string best_bank;
    for (const auto& bank : lod1_fsbs) {
      const int s = carview::score_fh2_engine_bank_candidate(bank, probe.car_media, probe.cylinders,
                                                             probe.aspiration, probe.rotary);
      if (s > best_score) {
        best_score = s;
        best_bank = bank;
      }
    }
    const auto sig = carview::detail::parse_fh2_engine_bank_signature(lower_ascii_str(best_bank));
    CHECK(!best_bank.empty() && best_score > 600);
    CHECK(sig.valid && !sig.is_traffic);
    CHECK(sig.cylinders == probe.cylinders && sig.aspiration == probe.aspiration && sig.is_rotary == probe.rotary);
  }

  // 8. 90 .owt Routes (Media/aiopenworld.zip).
  shift::vfs::StreamingZipArchive owt_zip;
  CHECK(owt_zip.open(vfs, "media/aiopenworld.zip", &err));
  const auto owt_members = owt_zip.list_members_with_suffix(".owt");
  CHECK(owt_members.size() >= 80u);
  size_t owt_parsed = 0;
  std::string first_owt_err;
  for (const auto& m : owt_members) {
    std::vector<uint8_t> owt_bytes;
    race::AiLineFile line{};
    std::string oerr;
    if (owt_zip.read_member(m, owt_bytes, &oerr) && race::parse_owt(owt_bytes, line, &oerr) &&
        !line.points.empty()) {
      ++owt_parsed;
    } else if (first_owt_err.empty()) {
      first_owt_err = m + ": " + oerr;
    }
  }
  std::printf("  owt routes: parsed=%zu/%zu%s%s\n", owt_parsed, owt_members.size(),
              first_owt_err.empty() ? "" : " first_err=", first_owt_err.c_str());
  CHECK(owt_parsed == owt_members.size());

  // 9. 273 .fcx/.fcr Car Recordings (Media/carrecordings/).
  size_t car_recordings_total = 0;
  for (const auto& f : vfs.list_files("media/carrecordings")) {
    if (ends_with_ci_str(f, ".fcx") || ends_with_ci_str(f, ".fcr")) {
      ++car_recordings_total;
    }
  }
  CHECK(car_recordings_total >= 270u);

  // 10. 16 .dt VFonts (Media/ui/Fonts.zip) & 787 UI4 payloads (Media/UI.zip).
  shift::vfs::StreamingZipArchive fonts_zip;
  CHECK(fonts_zip.open(vfs, "media/ui/fonts.zip", &err));
  const auto dt_fonts = fonts_zip.list_members_with_suffix(".dt");
  CHECK(dt_fonts.size() >= 16u);

  shift::vfs::StreamingZipArchive ui_zip;
  CHECK(ui_zip.open(vfs, "media/ui.zip", &err));
  size_t ui4_payloads = 0;
  for (const auto& m : ui_zip.list_members()) {
    if (ends_with_ci_str(m, ".bgf") || ends_with_ci_str(m, ".bsg") || ends_with_ci_str(m, ".fbf") ||
        ends_with_ci_str(m, ".ui4")) {
      ++ui4_payloads;
    }
  }
  CHECK(ui4_payloads >= 780u);

  // 11. Anthem collision tiles in Media/Tracks/Anthem/bin.zip (7,804 unique .col lattice tiles indexed via StreamingZipArchive).
  shift::vfs::StreamingZipArchive anthem_bin;
  CHECK(anthem_bin.open(vfs, "media/tracks/anthem/bin.zip", &err));
  const auto fiz_tiles = anthem_bin.list_members_with_suffix(".fiz");
  std::printf("  anthem bin.zip: total_members=%zu fiz_tiles=%zu\n", anthem_bin.member_count(), fiz_tiles.size());
  CHECK(fiz_tiles.size() >= 7800u);

  // 12. Retail 16^3 3D LUTs (ColorGradingLookup.dds & ColorGradingLookup_Night.dds).
  {
    std::vector<uint8_t> day_dds, night_dds;
    std::vector<uint8_t> day_lut, night_lut;
    CHECK(vfs.read_file("media/tracks/anthem/colorgradinglookup.dds", day_dds, &err));
    CHECK(vfs.read_file("media/tracks/anthem/colorgradinglookup_night.dds", night_dds, &err));
    CHECK(world::parse_dds_3d_lut_rgba16(day_dds, day_lut));
    CHECK(world::parse_dds_3d_lut_rgba16(night_dds, night_lut));
    CHECK(day_lut.size() == 16384u);
    CHECK(night_lut.size() == 16384u);
  }

  // 13. Showrooms (uiautoshow, uiworkshop, uipaintshop): bin.zip + staticcarcubemap.xpr exist in VFS.
  for (const char* room : {"uiautoshow", "uiworkshop", "uipaintshop"}) {
    const std::string base = std::string("media/tracks/") + room + "/";
    CHECK(vfs.exists(base + "bin.zip"));
    CHECK(vfs.exists(base + "staticcarcubemap.xpr"));
  }

  // 14. Automated End-to-End FH2 Career Playtest (also runs in default CI mode).
  test_fh2_35_e2e_career_playtest();

  if (g_failures) {
    std::fprintf(stderr, "fh2_gameplay_tests --corpus: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf(
      "fh2_gameplay_tests --corpus: passed (tables=%zu, xmls=%zu, nav_nodes=%zu, roads=%zu, tu_files=%zu, "
      "cars=%zu/%zu, db_cars=%zu/%zu, fsb4=%zu, owt=%zu/%zu, rec=%zu, fonts=%zu, ui4=%zu, fiz=%zu)\n",
      cat.stats.db_tables_found, cat.stats.xml_files_loaded, nav.nav().nodes.size(), nav.roads().roads().size(),
      mount_stats.tu_file_count, car_zips_passed, car_zips_total, drivable_valid, drivable_total, fsb4_magic_ok,
      owt_parsed, owt_members.size(), car_recordings_total, dt_fonts.size(), ui4_payloads, fiz_tiles.size());
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") {
      return run_corpus();
    }
  }

  test_fh2_19_navigation_traffic_drivatars();
  test_fh2_22_23_road_trips_and_championships();
  test_fh2_25_bucket_lists_and_car_challenges();
  test_fh2_26_perks_skills_wheelspin_progression();
  test_fh2_27_collectibles_and_car_meets();
  test_fh2_28_save_persistence_and_lavender_importer();
  test_fh2_14_16_tu2_stfs_and_offroad_surfaces();
  test_fh2_24_showcases_and_festival_banners();
  test_fh2_15_post_processing_zones();
  test_fh2_21_opening_sequence();
  test_fh2_36_fast_and_furious_standalone();
  test_fh2_35_e2e_career_playtest();
  test_wave_c1_retail_xml_placements_and_cover_car();
  test_wave_c1_bucket_lists_speed_rerun_championship_fast_travel();

  if (g_failures) {
    std::fprintf(stderr, "fh2_gameplay_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("fh2_gameplay_tests: all synthetic Pillar 3A checks passed\n");
  return 0;
}
