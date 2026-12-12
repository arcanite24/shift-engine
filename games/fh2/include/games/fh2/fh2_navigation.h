#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

#include "freeroam/festival_ai.h"
#include "shift/vfs/vfs.h"
#include "traffic/config.h"
#include "traffic/gps.h"
#include "traffic/nav.h"
#include "traffic/population.h"
#include "traffic/roads.h"

namespace shift::games::fh2 {

class Fh2GpsNavigator : public traffic::GpsNavigator {
 public:
  explicit Fh2GpsNavigator(const traffic::GpsSolver& solver) : GpsNavigator(&solver), solver_(solver) {}

  traffic::GpsPromptEvent set_destination(double x, double z, traffic::GpsDestKind kind, const std::string& label,
                                          double car_x, double car_z,
                                          traffic::GpsRouting mode = traffic::GpsRouting::kNormal) {
    clear();
    retry_delay_ = 0.0;
    if (!valid_position(x, z) || !valid_position(car_x, car_z))
      return {traffic::GpsPromptEvent::Kind::kDestinationCannotBeSet, traffic::GpsTurnKind::kNone, kind};
    return GpsNavigator::set_destination(x, z, kind, label, car_x, car_z, mode);
  }

  traffic::GpsPromptEvent update(double x, double z, double heading, double speed, double dt) {
    if (!valid_position(x, z) || !std::isfinite(heading) || !std::isfinite(speed) || !std::isfinite(dt) || dt < 0.0)
      return {};
    retry_delay_ = std::max(0.0, retry_delay_ - dt);
    const bool may_reroute = retry_delay_ == 0.0;
    if (!may_reroute) set_solver(nullptr);
    const auto prompt = GpsNavigator::update(x, z, heading, speed, dt);
    if (!may_reroute) set_solver(&solver_);
    if (may_reroute && guidance().off_route_m > kOffRouteMeters) retry_delay_ = kRerouteCooldownSec;
    return prompt;
  }

  static bool valid_position(double x, double z) { return std::abs(x) < 1e9 && std::abs(z) < 1e9; }

 private:
  const traffic::GpsSolver& solver_;
  double retry_delay_ = 0.0;
};

struct Fh2NavigationStepResult {
  traffic::GpsPromptEvent gps_prompt{};
  bool h2h_finished = false;
  freeroam::HeadToHeadResult h2h_result{};
  size_t active_traffic_cars = 0;
  size_t active_drivatars = 0;
};

class Fh2NavigationSystem {
 public:
  static constexpr double kEuropeanRightLaneOffsetM = 2.2;

  Fh2NavigationSystem() = default;
  Fh2NavigationSystem(const Fh2NavigationSystem&) = delete;
  Fh2NavigationSystem& operator=(const Fh2NavigationSystem&) = delete;

  bool load_from_vfs(const shift::vfs::VirtualFileSystem& vfs, uint64_t seed = 2014, std::string* error = nullptr);
  bool init_from_nav(traffic::NavMap nav, traffic::TrafficConfig cfg = {}, uint64_t seed = 2014);

  bool ready() const { return ready_; }
  bool loaded_tunables_from_vfs() const { return loaded_tunables_; }
  double lane_offset_m() const { return kEuropeanRightLaneOffsetM; }

  const traffic::NavMap& nav() const { return nav_; }
  const traffic::Roads& roads() const { return roads_; }
  const traffic::TrafficConfig& traffic_config() const { return config_; }
  traffic::Population* traffic_population() { return population_.get(); }
  const traffic::Population* traffic_population() const { return population_.get(); }
  const traffic::GpsSolver& gps_solver() const { return gps_solver_; }
  Fh2GpsNavigator& gps_navigator() { return gps_nav_; }
  const Fh2GpsNavigator& gps_navigator() const { return gps_nav_; }
  freeroam::FestivalManager* drivatars() { return drivatars_.get(); }
  const freeroam::FestivalManager* drivatars() const { return drivatars_.get(); }

  void set_hour(double hour);

  traffic::GpsPromptEvent set_gps_destination(double dest_x, double dest_z, traffic::GpsDestKind kind,
                                              const std::string& label, double car_x, double car_z,
                                              traffic::GpsRouting mode = traffic::GpsRouting::kNormal);
  void clear_gps();

  uint32_t spawn_drivatar_ahead(const traffic::P3& player_pos, double player_heading, double distance_m = 20.0);
  bool start_head_to_head(const traffic::P3& player_pos, double player_heading, double time_s, uint32_t car_id = 0);
  void cancel_head_to_head();

  Fh2NavigationStepResult step(double dt, double time_s, const traffic::P3& player_pos, const traffic::P3& player_vel,
                               double player_heading, double player_speed, int player_pi = 550);

 private:
  bool ready_ = false;
  bool loaded_tunables_ = false;
  traffic::NavMap nav_;
  traffic::Roads roads_;
  traffic::TrafficConfig config_;
  traffic::GpsSolver gps_solver_;
  Fh2GpsNavigator gps_nav_{gps_solver_};
  std::unique_ptr<traffic::Population> population_;
  std::unique_ptr<freeroam::FestivalManager> drivatars_;
};

}  // namespace shift::games::fh2
