#include "games/fh2/fh2_navigation.h"

#include <array>
#include <cmath>
#include <string_view>

namespace shift::games::fh2 {
namespace {

std::string read_tunable_member(const shift::vfs::VirtualFileSystem& vfs,
                                const shift::vfs::StreamingZipArchive* zip, std::string_view basename) {
  std::vector<uint8_t> bytes;
  if (zip && zip->is_open()) {
    std::string member;
    if (zip->find_by_basename(basename, member) && zip->read_member(member, bytes)) {
      return std::string(bytes.begin(), bytes.end());
    }
  }
  const std::string loose = "media/gametunablesettings/" + std::string(basename);
  return vfs.read_file(loose, bytes) ? std::string(bytes.begin(), bytes.end()) : std::string{};
}

}  // namespace

bool Fh2NavigationSystem::load_from_vfs(const shift::vfs::VirtualFileSystem& vfs, uint64_t seed, std::string* error) {
  static constexpr std::array<std::string_view, 6> kNavPaths = {
      "media/tracks/anthem/anthem.nav",
      "media/navigation/anthem.nav",
      "media/tracks/anthem/ribbon_00/anthem.nav",
      "tracks/anthem/anthem.nav",
      "navigation/anthem.nav",
      "anthem.nav",
  };
  std::vector<uint8_t> nav_bytes;
  for (std::string_view p : kNavPaths) {
    if (vfs.read_file(p, nav_bytes) && !nav_bytes.empty()) break;
    nav_bytes.clear();
  }
  if (nav_bytes.empty()) {
    if (error) *error = "fh2_navigation: anthem.nav not found in VFS";
    return false;
  }

  traffic::NavMap parsed_nav;
  if (!traffic::parse_nav(nav_bytes, parsed_nav, error)) return false;
  traffic::TrafficConfig cfg;
  shift::vfs::StreamingZipArchive zip;
  const bool has_zip = zip.open(vfs, "media/gametunablesettings.zip", nullptr) ||
                       zip.open(vfs, "gametunablesettings.zip", nullptr);
  const std::string ai_xml = read_tunable_member(vfs, has_zip ? &zip : nullptr, "AIOpenWorld.xml");
  const std::string reg_xml = read_tunable_member(vfs, has_zip ? &zip : nullptr, "GlobalRegistry.xml");
  loaded_tunables_ =
      (!ai_xml.empty() || !reg_xml.empty()) && traffic::parse_traffic_config(ai_xml, reg_xml, cfg, nullptr, false);
  return init_from_nav(std::move(parsed_nav), std::move(cfg), seed);
}

bool Fh2NavigationSystem::init_from_nav(traffic::NavMap nav, traffic::TrafficConfig cfg, uint64_t seed) {
  ready_ = false;
  population_.reset();
  drivatars_.reset();
  gps_nav_.clear();
  nav_ = std::move(nav);
  if (std::ranges::any_of(nav_.nodes, [](const auto& node) {
        return !Fh2GpsNavigator::valid_position(node.x, node.z) || !std::isfinite(node.y);
      })) {
    nav_ = {};
  }
  config_ = std::move(cfg);
  if (config_.models.empty()) config_.models = {{1001}, {1002}, {1003}, {1004}};
  const auto fill = [](auto& entries, double min, double max, double speed, double away_chance) {
    if (!entries.empty()) return;
    for (int id = 1; id <= 5; ++id) {
      entries[id] = traffic::DensityEntry{id, min, max, speed + id * 5.0, 0.0, 0.0, away_chance, {}, {}};
    }
  };
  fill(config_.traffic, 0.6, 1.4, 40.0, 0.55);
  fill(config_.festival, 0.4, 1.0, 55.0, 0.60);
  roads_.build(nav_);
  gps_solver_.build(nav_);
  if (roads_.roads().empty()) return false;
  population_ = std::make_unique<traffic::Population>(roads_, config_, seed);
  drivatars_ = std::make_unique<freeroam::FestivalManager>(nav_, roads_, config_, seed ^ 0x9E3779B97F4A7C15ULL);
  drivatars_->set_roster({
      {2001, "LAM_Huracan_14", "Luca Rossi", "S1", 865, 1422.0},
      {2002, "FER_458Italia_09", "Camille Laurent", "S1", 850, 1485.0},
      {2003, "AUD_R8V10Plus_13", "Matteo Conti", "S1", 840, 1595.0},
      {2004, "BMW_M4_14", "Sophie Moreau", "A", 760, 1572.0},
      {2005, "ALF_4C_14", "Marco Bianchi", "A", 745, 1050.0},
      {2006, "REN_MeganeRS250_10", "Julien Fabre", "B", 640, 1387.0},
  });
  drivatars_->set_challenges_enabled(true);
  set_hour(14.0);
  return ready_ = true;
}

void Fh2NavigationSystem::set_hour(double hour) {
  if (population_) population_->set_hour(hour);
  if (drivatars_) drivatars_->set_hour(hour);
}

traffic::GpsPromptEvent Fh2NavigationSystem::set_gps_destination(double dest_x, double dest_z,
                                                                 traffic::GpsDestKind kind, const std::string& label,
                                                                 double car_x, double car_z) {
  const auto prompt = gps_nav_.set_destination(dest_x, dest_z, kind, label, car_x, car_z);
  if (gps_nav_.active() || !gps_solver_.ready() || !Fh2GpsNavigator::valid_position(car_x, car_z) ||
      !Fh2GpsNavigator::valid_position(dest_x, dest_z))
    return prompt;

  // Try a nearby approach road if the closest road belongs to an isolated component.
  constexpr double kApproachRadiusM = 35.0;
  const auto nearest = gps_solver_.nearest_road(car_x, car_z, kApproachRadiusM);
  traffic::P3 approach;
  double best = kApproachRadiusM;
  for (const auto& [road, segment] : roads_.segments_within(car_x, car_z, kApproachRadiusM)) {
    const auto& r = roads_.roads()[road];
    if (road == nearest.road || !(r.type == "dirt" || r.type == "a" || r.type == "b" || r.type == "freeway")) continue;
    const auto& a = r.points[segment];
    const auto& b = r.points[segment + 1];
    const double dx = b.x - a.x, dz = b.z - a.z, len2 = dx * dx + dz * dz;
    if (len2 == 0.0) continue;
    const double t = std::clamp(((car_x - a.x) * dx + (car_z - a.z) * dz) / len2, 0.0, 1.0);
    const double x = a.x + dx * t, z = a.z + dz * t, d = std::hypot(x - car_x, z - car_z);
    if (d < best) {
      best = d;
      approach = {x, 0.0, z};
    }
  }
  return best < kApproachRadiusM ? gps_nav_.set_destination(dest_x, dest_z, kind, label, approach.x, approach.z)
                                 : prompt;
}

void Fh2NavigationSystem::clear_gps() { gps_nav_.clear(); }

uint32_t Fh2NavigationSystem::spawn_drivatar_ahead(const traffic::P3& player_pos, double player_heading,
                                                   double distance_m) {
  if (!drivatars_) return 0;
  return drivatars_->spawn_ahead(player_pos, player_heading, distance_m);
}

bool Fh2NavigationSystem::start_head_to_head(const traffic::P3& player_pos, double player_heading, double time_s,
                                             uint32_t car_id) {
  if (!drivatars_) return false;
  return drivatars_->start_head_to_head(player_pos, player_heading, time_s, car_id);
}

void Fh2NavigationSystem::cancel_head_to_head() {
  if (drivatars_) drivatars_->cancel_head_to_head();
}

Fh2NavigationStepResult Fh2NavigationSystem::step(double dt, double time_s, const traffic::P3& player_pos,
                                                  const traffic::P3& player_vel, double player_heading,
                                                  double player_speed, int player_pi) {
  Fh2NavigationStepResult res{};
  if (!ready_ || !Fh2GpsNavigator::valid_position(player_pos.x, player_pos.z) || !std::isfinite(player_pos.y) ||
      !std::isfinite(dt) || dt < 0.0 || !std::isfinite(time_s) || !std::isfinite(player_heading) ||
      !std::isfinite(player_speed))
    return res;

  population_->step(dt, player_pos, player_vel, player_heading);
  for (auto& car : population_->cars()) {
    if (car.lane_index == 0 && car.target_lateral < 0.0) car.target_lateral = kEuropeanRightLaneOffsetM;
  }
  res.active_traffic_cars = population_->cars().size();
  const double speed = std::fabs(player_speed);
  res.gps_prompt = gps_nav_.update(player_pos.x, player_pos.z, player_heading, speed, dt);
  drivatars_->set_player_pi(player_pi);
  freeroam::HeadToHeadResult h2h_out{};
  if (drivatars_->step(dt, time_s, player_pos, player_heading, speed, &h2h_out, &population_->cars())) {
    res.h2h_finished = true;
    res.h2h_result = std::move(h2h_out);
  }
  res.active_drivatars = drivatars_->cars().size();
  return res;
}

}  // namespace shift::games::fh2
