// Shared FH2 synthetic retail-format VFS and canonical catalog fixtures for unit tests.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "games/fh2/fh2_catalog.h"
#include "shift/vfs/vfs.h"

namespace fh2_test {

struct CanonicalHubFixture {
  int64_t id;
  const char* key;
  const char* xml_obj;
  const char* name;
  std::array<double, 3> pos;
  bool central;
};

inline constexpr std::array<CanonicalHubFixture, 6> kCanonicalHubs{{
    {1, "nice", "nicemassena", "Nice Masséna", {-345.25, 5.11, -5812.53}, true},
    {2, "sisteron", "sisteron", "Sisteron", {-4254.51, 67.83, -1727.37}, false},
    {3, "montellino", "montellino", "Montellino", {8887.91, 156.20, -2859.76}, false},
    {4, "castelletto", "castelletto", "Castelletto", {9544.5, 3.8, -7944.3}, false},
    {5, "san_giovanni", "sangiovanni", "San Giovanni", {5221.8, 181.5, -3423.0}, false},
    {6, "saint_martin", "eastnice", "Saint-Martin", {1965.0, 146.0, -3075.0}, false},
}};

inline std::string make_canonical_gameobjs_xml() {
  std::ostringstream os;
  os << "<GameObjs>\n";
  int idx = 0;
  auto emit = [&os, &idx](const std::string& gid, double x, double y, double z) {
    os << "  <Obj" << idx++ << " GameplayID=\"" << gid << "\"><Pos x=\"" << x << "\" y=\"" << y << "\" z=\"" << z
       << "\"/></Obj" << (idx - 1) << ">\n";
  };
  for (const auto& h : kCanonicalHubs) emit(h.xml_obj, h.pos[0], h.pos[1], h.pos[2]);

  const auto o = kCanonicalHubs[0].pos;
  for (int id = 0; id < 150; ++id) {
    const std::string k = id >= 100 ? ("DISCOUNT_BOARD_FAST_TRAVEL_" + std::to_string(id - 99))
                          : id < 50 ? ("DISCOUNT_BOARD_CREDITS_A_" + std::to_string(id + 1))
                          : id < 85 ? ("DISCOUNT_BOARD_CREDITS_B_" + std::to_string(id - 49))
                                    : ("DISCOUNT_BOARD_CREDITS_C_" + std::to_string(id - 84));
    const double a = double(id) * 0.42, r = 250.0 + double(id) * 18.0;
    emit(k, o[0] + std::cos(a) * r, o[1], o[2] + std::sin(a) * r);
  }
  for (size_t i = 0; i < kCanonicalHubs.size(); ++i) {
    const auto& p = kCanonicalHubs[i].pos;
    emit("SPEEDCAMERA_ANTHEM_0" + std::to_string(i + 1) + "_A", p[0] + 90.0, p[1], p[2]);
    emit("SPEEDCAMERA_ANTHEM_0" + std::to_string(i + 1) + "_B", p[0] + 110.0, p[1], p[2]);
  }
  for (size_t i = 0; i < 3u; ++i) {
    const auto& p = kCanonicalHubs[i].pos;
    const std::string pfx = "SPEEDCAMERAZONE_ANTHEM_0" + std::to_string(i + 1);
    emit(pfx + "_START_A", p[0] - 10.0, p[1], p[2] + 120.0);
    emit(pfx + "_START_B", p[0] + 10.0, p[1], p[2] + 120.0);
    emit(pfx + "_END_A", p[0] - 10.0, p[1], p[2] + 520.0);
    emit(pfx + "_END_B", p[0] + 10.0, p[1], p[2] + 520.0);
  }
  for (int i = 0; i < 10; ++i) {
    const auto& p = kCanonicalHubs[size_t(i % 6)].pos;
    emit("BARN_FIND_" + std::to_string(i + 1) + "_CLOSED", p[0] - 220.0 - i * 35.0, p[1], p[2] + 180.0 + i * 25.0);
  }
  os << "</GameObjs>\n";
  return os.str();
}

inline std::string make_canonical_destination_areas_xml() {
  std::ostringstream os;
  os << "<ActivityManager>\n";
  for (const auto& h : kCanonicalHubs) {
    os << "  <Activity name=\"" << h.key << "\"><AreaTriggerZone object=\"" << h.xml_obj
       << "\" radius=\"140\" maxMPH=\"50\" requires_input=\"false\"/><RoadTrip locationId=\"" << h.id
       << "\"/></Activity>\n";
  }
  os << "</ActivityManager>\n";
  return os.str();
}

inline std::string make_canonical_airborne_challenges_xml() {
  return R"XML(<EventIDtoShowcaseMap>
  <ShowcaseEvent eventid="561" refname="Crop_Duster"><Names objectfilename="ANIM_Crop_Duster_Showcase.pgeo"/><Timing in_race_anim_cross_start_time="4.8" in_race_anim_cross_finish_time="180.2"/></ShowcaseEvent>
  <ShowcaseEvent eventid="544" refname="Attack_Helicopter"><Names objectfilename="ANIM_Attack_Helicopter_Showcase.pgeo"/><Timing in_race_anim_cross_start_time="3.0" in_race_anim_cross_finish_time="166.33"/></ShowcaseEvent>
  <ShowcaseEvent eventid="92" refname="Horizon_Express"><Names objectfilename="Anim_WBTrain.pgeo"/><Timing in_race_anim_cross_start_time="2.869" in_race_anim_cross_finish_time="155.775"/></ShowcaseEvent>
  <ShowcaseEvent eventid="210" refname="Red_Arrows"><Names objectfilename="Red_Arrows.pgeo"/><Timing in_race_anim_cross_start_time="2.9" in_race_anim_cross_finish_time="125.749"/></ShowcaseEvent>
</EventIDtoShowcaseMap>)XML";
}

inline std::shared_ptr<shift::vfs::MemoryMount> make_canonical_fh2_mount() {
  auto mem = std::make_shared<shift::vfs::MemoryMount>("fh2_canonical_test_mount");
  mem->add_text("media/tracks/anthem/ribbon_00/gameobjs.xml", make_canonical_gameobjs_xml());
  mem->add_text("media/gamemodes/anthem/Anthem_DestinationAreas.xml", make_canonical_destination_areas_xml());
  mem->add_text("media/tracks/anthem/airborne_challenges.xml", make_canonical_airborne_challenges_xml());
  mem->add_text("media/gametunablesettings/economy.xml",
                "<Economy><CreditsPerKm Value=\"1000\"/><OfflineXPPerKm Value=\"500\"/>"
                "<minFinishLineXP Value=\"100\"/><DestinationRewardXPAmount Value=\"1500\"/></Economy>");
  return mem;
}

struct CanonicalVfs {
  std::unique_ptr<shift::vfs::VirtualFileSystem> vfs;
  operator const shift::vfs::VirtualFileSystem&() const { return *vfs; }
  const shift::vfs::VirtualFileSystem& get() const { return *vfs; }
};

inline CanonicalVfs make_canonical_vfs() {
  auto vfs = std::make_unique<shift::vfs::VirtualFileSystem>();
  vfs->mount(make_canonical_fh2_mount(), shift::vfs::MountLayer::kBaseDisc);
  return CanonicalVfs{std::move(vfs)};
}

inline void populate_canonical_bucket_and_barn_fallbacks(shift::games::fh2::Fh2Catalog& cat) {
  namespace fh2 = shift::games::fh2;
  static constexpr std::array<const char*, 6> kHeroCars{"LAM_Huracan_15",   "FER_LaFerrari_13", "MCL_P1_13",
                                                        "AUD_R8V10Plus_13", "POR_918Spyder_14", "NIS_GTR_12"};
  for (int id = 1; id <= 30; ++id) {
    if (cat.find_bucket_list(id)) continue;
    fh2::Fh2BucketListDef b{};
    b.id = id;
    b.name = "Bucket List #" + std::to_string(id);
    b.hero_car_media = kHeroCars[size_t((id - 1) % 6)];
    b.trigger_radius_m = 25.0;
    b.objective = static_cast<fh2::Fh2BucketListObjective>((id - 1) % 5);
    b.target_value = (b.objective == fh2::Fh2BucketListObjective::kSpeed)        ? 140.0 + (id % 5) * 15.0
                     : (b.objective == fh2::Fh2BucketListObjective::kSkillScore) ? 25000.0 + (id % 4) * 10000.0
                     : (b.objective == fh2::Fh2BucketListObjective::kDrift)      ? 15000.0 + (id % 3) * 5000.0
                     : (b.objective == fh2::Fh2BucketListObjective::kNearMiss)   ? 5.0 + (id % 6)
                                                                                 : 1.0;
    b.time_limit_s = 100.0;
    const auto& hub = cat.hubs[size_t((id - 1) % cat.hubs.size())];
    b.start_pos = {hub.position[0] + double(id * 45), hub.position[1], hub.position[2] - double(id * 20)};
    b.end_pos = {b.start_pos[0] + 850.0, b.start_pos[1], b.start_pos[2] + 350.0};
    cat.bucket_lists.push_back(std::move(b));
  }
  std::ranges::sort(cat.bucket_lists, {}, &fh2::Fh2BucketListDef::id);

  struct BarnCar {
    int64_t id;
    const char* media;
  };
  static constexpr std::array<BarnCar, 10> kBarns{{
      {637, "LAM_MiuraP400_67"},
      {1578, "FER_250GTLusso_63"},
      {2151, "VW_Type2_63"},
      {358, "FER_GTO_84"},
      {1485, "JAG_XK120_54"},
      {2049, "JEE_WillysMB_45"},
      {2161, "ALF_GiuliaTZ2_65"},
      {1524, "MAS_Tipo61_60"},
      {51536, "REN_AlpineA110_73"},
      {51529, "FOR_Capri_74"},
  }};
  for (int i = int(cat.barn_finds.size()); i < 10; ++i) {
    const auto& p = cat.hubs[size_t(i % cat.hubs.size())].position;
    const std::array<double, 3> bp{p[0] - 220.0 - i * 35.0, p[1], p[2] + 180.0 + i * 25.0};
    cat.barn_finds.push_back({i,
                              "barnfind_" + std::to_string(i + 1),
                              kBarns[size_t(i)].id,
                              kBarns[size_t(i)].media,
                              kBarns[size_t(i)].media,
                              bp,
                              0.0,
                              {bp[0] + 45.0, bp[1], bp[2] - 35.0},
                              250.0,
                              18.0,
                              6000.0 + i * 500.0,
                              double(i) * 4000.0});
  }
}

inline shift::games::fh2::Fh2Catalog make_canonical_fallback() {
  namespace fh2 = shift::games::fh2;
  fh2::Fh2Catalog cat;
  (void)cat.load_from_vfs(make_canonical_vfs());
  if (cat.sponsorship_deals.empty()) {
    cat.sponsorship_deals = {{1, "Riviera Touring Co.", "championships", 1, 25000, 4000},
                             {2, "Alpine Skill Syndicate", "skills", 5, 20000, 3500},
                             {3, "Mediterranean Bucket Club", "bucket_lists", 3, 30000, 5000},
                             {4, "Autostrada Speed Works", "h2h", 2, 22000, 3000},
                             {5, "Horizon Board Hunters", "boards", 10, 18000, 2500}};
  }
  populate_canonical_bucket_and_barn_fallbacks(cat);
  return cat;
}

inline std::string make_synthetic_gameplay_gameobjs_xml() {
  std::ostringstream os;
  os << "<GameObjs>\n";
  int gidx = 0;
  auto add_obj = [&os, &gidx](const std::string& gid, double x, double y, double z) {
    os << "  <Obj" << gidx++ << " GameplayID=\"" << gid << "\"><Pos x=\"" << x << "\" y=\"" << y << "\" z=\"" << z
       << "\"/></Obj" << (gidx - 1) << ">\n";
  };
  add_obj("SPEEDCAMERA_NICE_01_A", -8.0, 0.0, 500.0);
  add_obj("SPEEDCAMERA_NICE_01_B", 8.0, 0.0, 500.0);
  add_obj("SPEEDCAMERAZONE_NICE_01_START_A", -8.0, 0.0, 1000.0);
  add_obj("SPEEDCAMERAZONE_NICE_01_START_B", 8.0, 0.0, 1000.0);
  add_obj("SPEEDCAMERAZONE_NICE_01_END_A", -8.0, 0.0, 1400.0);
  add_obj("SPEEDCAMERAZONE_NICE_01_END_B", 8.0, 0.0, 1400.0);
  add_obj("BARN_FIND_01_CLOSED", 500.0, 0.0, 500.0);
  for (int id = 0; id < 150; ++id) {
    const std::string k = id >= 100 ? ("DISCOUNT_BOARD_FAST_TRAVEL_" + std::to_string(id - 99))
                          : id < 50 ? ("DISCOUNT_BOARD_CREDITS_A_" + std::to_string(id + 1))
                          : id < 85 ? ("DISCOUNT_BOARD_CREDITS_B_" + std::to_string(id - 49))
                                    : ("DISCOUNT_BOARD_CREDITS_C_" + std::to_string(id - 84));
    const double a = double(id) * 0.42, r = 250.0 + double(id) * 18.0;
    add_obj(k, -345.25 + std::cos(a) * r, 5.11, -5812.53 + std::sin(a) * r);
  }
  os << "</GameObjs>\n";
  return os.str();
}

inline std::vector<std::pair<std::string, std::string>> make_synthetic_gameplay_gamemodes_xmls() {
  std::ostringstream bl_loc, bl_act, m_spd, m_pr, m_dst, m_sk;
  bl_loc << "<TrackRoute><NamedTransforms>\n";
  bl_act << "<ActivityManager>\n";
  m_spd << "<ActivityManager>\n";
  m_pr << "<ActivityManager>\n";
  m_dst << "<ActivityManager>\n";
  m_sk << "<ActivityManager>\n";
  for (int id = 1; id <= 30; ++id) {
    const double sx = (id == 1) ? 100.0 : (200.0 + id * 45.0), sz = (id == 1) ? 100.0 : (-100.0 - id * 20.0);
    bl_loc << "  <NamedTransform name=\"bucket_list_slot_" << id << "_start1\"><Transform pos.x=\"" << sx
           << "\" pos.y=\"0\" pos.z=\"" << sz << "\" facing.x=\"1\" facing.z=\"0\"/></NamedTransform>\n";
    bl_act << "  <Activity type=\"ActivityBucketlistActivation\" name=\"bl" << id << "\"><TriggerZone object=\"bl" << id
           << "\" radius=\"30\" maxMPH=\"150\"/><BucketList activity=\"bl" << id
           << "\"/><DiscoveryZone radius=\"50\"/></Activity>\n";
    const int kind = (id - 1) % 5;
    if (kind == 0) {
      m_spd << "  <Activity type=\"ActivitySpeedStunt\" name=\"s" << id << "\"><Mission id=\"" << id
            << "\" difficulty=\"1\" description=\"BL" << id << "\" slotID=\"" << id
            << "\"><Car carID=\"2001\"/></Mission><Speed value=\"150\"/><Time value=\"60\"/></Activity>\n";
    } else if (kind == 1) {
      m_pr << "  <Activity type=\"ActivityPRStunt\" name=\"p" << id << "\"><Mission id=\"" << id
           << "\" difficulty=\"1\" description=\"BL" << id << "\" slotID=\"" << id
           << "\"><Car carID=\"2001\"/></Mission><Popularity value=\"25000\"/><TimeLimit value=\"120\"/></Activity>\n";
    } else if (kind == 2) {
      m_dst << "  <Activity type=\"ActivityDestination\" name=\"d" << id << "\"><Mission id=\"" << id
            << "\" difficulty=\"1\" description=\"BL" << id << "\" slotID=\"" << id
            << "\"><Car carID=\"2001\"/></Mission><Destination x=\"" << (sx + 800.0) << "\" y=\"0\" z=\"" << sz
            << "\"/><TimeLimit value=\"105\"/></Activity>\n";
    } else if (kind == 3) {
      m_sk << "  <Activity type=\"ActivitySkillMastery\" name=\"k" << id << "\"><Mission id=\"" << id
           << "\" difficulty=\"1\" description=\"BL" << id << "\" slotID=\"" << id
           << "\"><Car carID=\"2001\"/></Mission><Target amount=\"15000\" skill=\"2\" rank=\"1\"/>"
              "<TimeLimit value=\"110\"/></Activity>\n";
    } else {
      m_sk << "  <Activity type=\"ActivitySkillMastery\" name=\"n" << id << "\"><Mission id=\"" << id
           << "\" difficulty=\"1\" description=\"BL" << id << "\" slotID=\"" << id
           << "\"><Car carID=\"2001\"/></Mission><Target amount=\"5\" skill=\"8\" rank=\"1\"/>"
              "<TimeLimit value=\"95\"/></Activity>\n";
    }
  }
  bl_loc << "</NamedTransforms></TrackRoute>\n";
  bl_act << "</ActivityManager>\n";
  m_spd << "</ActivityManager>\n";
  m_pr << "</ActivityManager>\n";
  m_dst << "</ActivityManager>\n";
  m_sk << "</ActivityManager>\n";
  const std::string barn_xml =
      "<ActivityManager><Activity type=\"ActivityBarnFind\" name=\"BarnFind_01\">"
      "<TriggerZone object=\"BARN_FIND_01_CLOSED\" radius=\"25\" maxMPH=\"50\"/>"
      "<HintRegion x_offset=\"0\" y_offset=\"0\" x_radius=\"200\" y_radius=\"200\"/>"
      "<DoorInfo closed_id=\"BARN_FIND_01_CLOSED\" open_id=\"BARN_FIND_01_OPEN\"/>"
      "<UnlockCar id=\"7001\"/></Activity></ActivityManager>";
  return {
      {"Anthem/Bucket_Challenges_StartEnd_Locations.xml", bl_loc.str()},
      {"Anthem/bucketlist_activations.xml", bl_act.str()},
      {"Anthem/mission_speedstunts.xml", m_spd.str()},
      {"Anthem/mission_prstunts.xml", m_pr.str()},
      {"Anthem/mission_destinations.xml", m_dst.str()},
      {"Anthem/mission_skillmastery.xml", m_sk.str()},
      {"Anthem/barnfinds.xml", barn_xml},
  };
}

}  // namespace fh2_test
