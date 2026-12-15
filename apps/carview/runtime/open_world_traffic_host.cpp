#include "runtime/open_world_traffic_host.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "drive/cameras.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace {

double tod_sec_to_hour(double tod_sec) {
  if (!std::isfinite(tod_sec)) return 12.0;
  double wrapped = std::fmod(tod_sec, 86400.0);
  if (wrapped < 0.0) wrapped += 86400.0;
  return wrapped / 3600.0;
}

std::vector<traffic::ExternalVehicle> collect_external_vehicles(const std::vector<drive::Vehicle*>& race_ai) {
  std::vector<traffic::ExternalVehicle> out;
  out.reserve(race_ai.size());
  for (const drive::Vehicle* rv : race_ai) {
    if (!rv) continue;
    const drive::Vec3 p = rv->position();
    const drive::Vec3 v = rv->velocity();
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) continue;
    traffic::ExternalVehicle ev{};
    ev.position = {p.x, p.y, p.z};
    ev.velocity = {v.x, v.y, v.z};
    ev.race_ai = true;
    out.push_back(ev);
  }
  return out;
}

struct ActiveGroundGuard {
  const drive::Ground*& slot;
  const drive::Ground* prev = nullptr;
  ActiveGroundGuard(const drive::Ground*& s, const drive::Ground* next) : slot(s), prev(s) { slot = next; }
  ~ActiveGroundGuard() { slot = prev; }
};

}  // namespace

OpenWorldTrafficHost::OpenWorldTrafficHost() = default;

OpenWorldTrafficHost::~OpenWorldTrafficHost() {
  drive::clear_camera_vehicle_obbs(drive::CameraObstacleSource::kTraffic);
  drive::clear_camera_vehicle_obbs(drive::CameraObstacleSource::kFestivalAi);
  drive::clear_camera_vehicle_obbs(drive::CameraObstacleSource::kRaceAi);
}

const drive::CarParams& OpenWorldTrafficHost::default_sedan_params() {
  static const drive::CarParams kDefault = []() {
    drive::CarParams p{};
    constexpr double r = 0.33;
    p.wheel_centres = {drive::Vec3{-0.78, r, 1.32}, drive::Vec3{0.78, r, 1.32}, drive::Vec3{-0.78, r, -1.32},
                       drive::Vec3{0.78, r, -1.32}};
    p.tyre_radius = {r, r, r, r};
    p.centre_of_mass = {0.0, 0.52, 0.05};
    p.size = {1.84, 1.44, 4.40};
    return p;
  }();
  return kDefault;
}

void OpenWorldTrafficHost::configure(const traffic::Roads* roads, const traffic::NavMap* nav,
                                     const traffic::TrafficConfig& cfg,
                                     const std::vector<freeroam::FestivalRacerSpec>& roster, uint64_t seed) {
  roads_ = roads;
  nav_ = nav;
  config_ = cfg;
  roster_ = roster;
  seed_ = seed;
  hidden_drivatar_id_ = -1;
  last_sim_time_ = 0.0;
  last_step_ = {};
  clear_agents();
  if (!roads_) {
    population_.reset();
    bodies_.reset();
    festival_.reset();
    return;
  }
  rebuild_subsystems();
}

void OpenWorldTrafficHost::rebuild_subsystems() {
  if (!roads_) return;
  traffic::TrafficConfig effective_cfg = config_;
  if (effective_cfg.models.empty() && !models_.empty()) {
    for (const auto& m : models_) effective_cfg.models.push_back({m.car_id, 0, false, false});
  }
  population_ = std::make_unique<traffic::Population>(*roads_, effective_cfg, seed_);
  population_->set_ground(
      [this](double x, double z, double y_hint, double& y) { return sample_ground_height(x, z, y_hint, y); });
  sync_available_models();

  const traffic::BodiesOptions bo = traffic::bodies_options(effective_cfg);
  bodies_ = std::make_unique<traffic::Bodies>(
      *population_, [this](int64_t model_id) { return lookup_model_params(model_id); }, bo);

  const traffic::NavMap& effective_nav = nav_ ? *nav_ : empty_nav_;
  festival_ = std::make_unique<freeroam::FestivalManager>(effective_nav, *roads_, effective_cfg, seed_ ^ 0x517cc1b7ull);
  festival_->set_ground(
      [this](double x, double z, double y_hint, double& y) { return sample_ground_height(x, z, y_hint, y); });
  festival_->set_roster(roster_);
  festival_->set_player_pi(player_pi_);
  festival_->set_difficulty_scale(difficulty_scale_);
  festival_->set_challenges_enabled(challenges_enabled_);
}

void OpenWorldTrafficHost::register_model(const TrafficModelSlot& slot) {
  TrafficModelSlot normalized = slot;
  if (normalized.params.size.z <= 0.1 || normalized.params.size.x <= 0.1) {
    normalized.params = default_sedan_params();
  }
  if (!normalized.has_wheel_centres) {
    for (size_t wi = 0; wi < 4; ++wi) {
      normalized.wheel_centres_body[wi] = {float(normalized.params.wheel_centres[wi].x),
                                           float(normalized.params.wheel_centres[wi].y),
                                           float(normalized.params.wheel_centres[wi].z)};
    }
    const double r = normalized.params.tyre_radius[0];
    normalized.wheel_radius = float(std::clamp(r > 0.1 ? r : 0.33, 0.22, 0.75));
    normalized.has_wheel_centres = true;
  } else {
    if (normalized.wheel_radius <= 0.1f) {
      normalized.wheel_radius = std::clamp(normalized.wheel_centres_body[0][1], 0.22f, 0.75f);
    }
    // Keep physics wheel hubs & OBB footprint aligned with the rendered .carbin mesh so
    // kinematic -> physics promotion produces zero wheel jump on vans, trucks, and subcompacts.
    bool valid_mesh_wheels = true;
    double max_wx = 0.0, max_wz = 0.0;
    for (size_t wi = 0; wi < 4; ++wi) {
      const auto& wc = normalized.wheel_centres_body[wi];
      if (!std::isfinite(wc[0]) || !std::isfinite(wc[1]) || !std::isfinite(wc[2]) || std::fabs(wc[0]) < 0.40f ||
          std::fabs(wc[0]) > 1.50f || std::fabs(wc[2]) < 0.65f || std::fabs(wc[2]) > 4.20f || wc[1] < 0.18f ||
          wc[1] > 0.85f) {
        valid_mesh_wheels = false;
        break;
      }
      max_wx = std::max(max_wx, double(std::fabs(wc[0])));
      max_wz = std::max(max_wz, double(std::fabs(wc[2])));
    }
    if (valid_mesh_wheels) {
      const double rad = std::clamp(double(normalized.wheel_radius), 0.22, 0.75);
      for (size_t wi = 0; wi < 4; ++wi) {
        const auto& wc = normalized.wheel_centres_body[wi];
        normalized.params.wheel_centres[wi] = {double(wc[0]), double(wc[1]), double(wc[2])};
        normalized.params.tyre_radius[wi] = rad;
      }
      normalized.params.size.x = std::max(normalized.params.size.x, 2.0 * max_wx + 0.24);
      normalized.params.size.z = std::max(normalized.params.size.z, 2.0 * max_wz + 0.65);
    }
  }

  size_t idx = models_.size();
  if (normalized.car_id != 0) {
    if (const auto it = model_by_id_.find(normalized.car_id); it != model_by_id_.end()) {
      idx = it->second;
      models_[idx] = normalized;
    } else {
      models_.push_back(normalized);
      model_by_id_[normalized.car_id] = idx;
    }
  } else {
    models_.push_back(normalized);
  }
  if (!normalized.media_name.empty()) {
    model_by_media_[shift::core::lower_ascii(normalized.media_name)] = idx;
  }
  sync_available_models();
}

void OpenWorldTrafficHost::clear_models() {
  models_.clear();
  model_by_id_.clear();
  model_by_media_.clear();
  locked_traffic_models_.clear();
  sync_available_models();
}

void OpenWorldTrafficHost::sync_available_models() {
  if (!population_) return;
  std::vector<int64_t> ids;
  ids.reserve(models_.size());
  for (const auto& m : models_) {
    if (m.car_id != 0) ids.push_back(m.car_id);
  }
  if (!ids.empty()) population_->set_available(std::move(ids));
}

bool OpenWorldTrafficHost::sample_ground_height(double x, double z, double y_hint, double& out_y) const {
  if (!active_ground_ || !std::isfinite(y_hint)) return false;
  drive::Hit h{};
  // Probe the authored deck before widening the search to nearby geometry.
  for (const double above : {1.0, 4.0}) {
    if (active_ground_->raycast({x, y_hint + above, z}, {0.0, -1.0, 0.0}, above + 8.0, h) && h.normal.y > 0.25 &&
        std::isfinite(h.distance)) {
      out_y = y_hint + above - h.distance;
      return true;
    }
  }
  return false;
}

const drive::CarParams* OpenWorldTrafficHost::lookup_model_params(int64_t model_id) const {
  if (const auto it = model_by_id_.find(model_id); it != model_by_id_.end() && it->second < models_.size()) {
    return &models_[it->second].params;
  }
  if (!models_.empty()) return &models_.front().params;
  return &default_sedan_params();
}

const TrafficModelSlot* OpenWorldTrafficHost::resolve_traffic_slot(uint32_t car_id, int64_t model_id) const {
  if (models_.empty()) return nullptr;
  if (const auto lit = locked_traffic_models_.find(car_id); lit != locked_traffic_models_.end()) {
    if (const auto it = model_by_id_.find(lit->second); it != model_by_id_.end() && it->second < models_.size()) {
      return &models_[it->second];
    }
  }
  if (const auto it = model_by_id_.find(model_id); it != model_by_id_.end() && it->second < models_.size()) {
    return &models_[it->second];
  }
  return &models_[size_t(car_id) % models_.size()];
}

const TrafficModelSlot* OpenWorldTrafficHost::resolve_drivatar_slot(const freeroam::FestivalAiCar& fc) const {
  if (models_.empty()) return nullptr;
  if (fc.spec.car_id != 0) {
    if (const auto it = model_by_id_.find(fc.spec.car_id); it != model_by_id_.end() && it->second < models_.size()) {
      return &models_[it->second];
    }
  }
  if (!fc.spec.car_media.empty()) {
    const std::string key = shift::core::lower_ascii(fc.spec.car_media);
    if (const auto it = model_by_media_.find(key); it != model_by_media_.end() && it->second < models_.size()) {
      return &models_[it->second];
    }
  }
  return &models_[size_t(fc.id) % models_.size()];
}

void OpenWorldTrafficHost::clear_agents() {
  if (population_) population_->restore({});
  if (bodies_) bodies_->restore({});
  if (festival_) festival_->restore_rewind({});
  hidden_drivatar_id_ = -1;
  before_traffic_.clear();
  before_drivatars_.clear();
  traffic_lamps_.clear();
  drivatar_lamps_.clear();
  traffic_wheel_spin_.clear();
  drivatar_wheel_spin_.clear();
  traffic_tunnel_cache_.clear();
  drivatar_tunnel_cache_.clear();
  locked_traffic_models_.clear();
  last_step_ = {};
  drive::clear_camera_vehicle_obbs(drive::CameraObstacleSource::kTraffic);
  drive::clear_camera_vehicle_obbs(drive::CameraObstacleSource::kFestivalAi);
  drive::clear_camera_vehicle_obbs(drive::CameraObstacleSource::kRaceAi);
}

void OpenWorldTrafficHost::repopulate(const drive::Vec3& player_pos, const drive::Vec3& player_fwd,
                                      const drive::Ground& ground, double tod_sec) {
  if (!roads_) return;
  clear_agents();
  rebuild_subsystems();
  if (!population_) return;

  const ActiveGroundGuard ground_guard(active_ground_, &ground);
  const traffic::ScopedWallGround wall_guard(&ground);
  const double hour = tod_sec_to_hour(tod_sec);
  population_->set_hour(hour);
  if (festival_) festival_->set_hour(hour);

  const double heading = (std::hypot(player_fwd.x, player_fwd.z) > 1e-4) ? std::atan2(player_fwd.x, player_fwd.z) : 0.0;
  const traffic::P3 p3{player_pos.x, player_pos.y, player_pos.z};
  population_->step(drive::Vehicle::kStep, p3, {0.0, 0.0, 0.0}, heading, {});
  if (bodies_) bodies_->step(ground, nullptr);
  if (festival_) {
    festival_->step(drive::Vehicle::kStep, last_sim_time_, p3, heading, 0.0, nullptr, &population_->cars());
  }
  snapshot_before_poses();
  update_lamps_and_wheels(drive::Vehicle::kStep, tod_sec, player_pos, ground);
  publish_camera_obbs(player_pos, {});
}

void OpenWorldTrafficHost::set_player_pi(int pi) {
  player_pi_ = std::clamp(pi, 100, 999);
  if (festival_) festival_->set_player_pi(player_pi_);
}

void OpenWorldTrafficHost::set_difficulty_scale(double scale) {
  difficulty_scale_ = std::clamp(scale, 0.5, 2.5);
  if (festival_) festival_->set_difficulty_scale(difficulty_scale_);
}

void OpenWorldTrafficHost::set_challenges_enabled(bool enabled) {
  challenges_enabled_ = enabled;
  if (festival_) festival_->set_challenges_enabled(enabled);
}

OpenWorldTrafficStepResult OpenWorldTrafficHost::step(double dt, double sim_time, drive::Vehicle& player_veh,
                                                      const drive::Ground& ground,
                                                      const std::vector<drive::Vehicle*>& race_ai,
                                                      bool reset_ghost_active, double tod_sec, bool suppressed) {
  last_step_ = {};
  last_sim_time_ = sim_time;
  if (!population_) return last_step_;
  if (suppressed) {
    if (!population_->cars().empty() || (bodies_ && bodies_->count() > 0) ||
        (festival_ && !festival_->cars().empty())) {
      clear_agents();
    }
    return last_step_;
  }
  if (!(dt > 0.0) || !std::isfinite(dt)) return last_step_;

  const ActiveGroundGuard ground_guard(active_ground_, &ground);
  const traffic::ScopedWallGround wall_guard(&ground);
  snapshot_before_poses();

  const double hour = tod_sec_to_hour(tod_sec);
  population_->set_hour(hour);
  if (festival_) festival_->set_hour(hour);

  const drive::Vec3 ppos = player_veh.position();
  const drive::Vec3 pvel = player_veh.velocity();
  const drive::Vec3 pfwd = drive::rotate(player_veh.orientation(), {0.0, 0.0, 1.0});
  const double phead = std::atan2(pfwd.x, pfwd.z);
  const traffic::P3 p3{ppos.x, ppos.y, ppos.z};
  const traffic::P3 v3{pvel.x, pvel.y, pvel.z};
  const std::vector<traffic::ExternalVehicle> ext_obs = collect_external_vehicles(race_ai);
  std::vector<traffic::ExternalVehicle> pop_obs = ext_obs;
  if (festival_) {
    pop_obs.reserve(pop_obs.size() + festival_->cars().size());
    for (const auto& fc : festival_->cars()) {
      if (is_drivatar_hidden(fc.id)) continue;
      if (!std::isfinite(fc.position.x) || !std::isfinite(fc.position.y) || !std::isfinite(fc.position.z)) continue;
      traffic::ExternalVehicle ev{};
      ev.position = fc.position;
      ev.velocity = {std::sin(fc.heading) * fc.speed, 0.0, std::cos(fc.heading) * fc.speed};
      ev.race_ai = false;
      pop_obs.push_back(ev);
    }
  }

  population_->step(dt, p3, v3, phead, pop_obs);

  if (bodies_) {
    const int substeps = std::clamp(int(std::llround(dt / drive::Vehicle::kStep)), 1, 4);
    drive::Vehicle* collide_player = reset_ghost_active ? nullptr : &player_veh;
    for (int s = 0; s < substeps; ++s) {
      bodies_->step(ground, collide_player);
      last_step_.traffic_player_impulse = std::max(last_step_.traffic_player_impulse, bodies_->player_impulse());
      last_step_.traffic_player_closing_speed =
          std::max(last_step_.traffic_player_closing_speed, bodies_->player_closing_speed());
    }
  }

  if (festival_) {
    freeroam::HeadToHeadResult hres{};
    if (festival_->step(dt, sim_time, p3, phead, player_veh.speed(), &hres, &population_->cars())) {
      last_step_.h2h_finished = true;
      last_step_.h2h_result = hres;
    }
    if (!reset_ghost_active) {
      const auto fcol = festival_->resolve_player_collision(p3, {pvel.x, pvel.y, pvel.z}, player_veh.params().mass, dt);
      if (fcol.hit && fcol.impulse_magnitude > 1.0 && !is_drivatar_hidden(fcol.car_id)) {
        constexpr double kFestivalAngularImpulseScale = 0.02;
        player_veh.apply_impulse({fcol.contact_point[0], fcol.contact_point[1], fcol.contact_point[2]},
                                 {fcol.player_impulse[0], fcol.player_impulse[1], fcol.player_impulse[2]},
                                 kFestivalAngularImpulseScale);
        last_step_.festival_collision = fcol;
      }
    }
  }

  prune_stale_car_maps();
  update_lamps_and_wheels(dt, tod_sec, ppos, ground);
  publish_camera_obbs(ppos, ext_obs);
  return last_step_;
}

void OpenWorldTrafficHost::snapshot_before_poses() {
  before_traffic_.clear();
  if (population_) {
    before_traffic_.reserve(population_->cars().size());
    for (const auto& c : population_->cars()) {
      const drive::Vehicle* body = bodies_ ? bodies_->body(c.id) : nullptr;
      OpenWorldPoseSnap snap{
          body ? body->position() : drive::Vec3{c.position.x, c.position.y, c.position.z},
          body ? body->orientation() : lane_orientation(c.heading, c.pitch, c.roll),
      };
      before_traffic_.emplace_back(c.id, snap);
    }
    std::sort(before_traffic_.begin(), before_traffic_.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
  }
  before_drivatars_.clear();
  if (festival_) {
    before_drivatars_.reserve(festival_->cars().size());
    for (const auto& fc : festival_->cars()) {
      OpenWorldPoseSnap snap{{fc.position.x, fc.position.y, fc.position.z},
                             lane_orientation(fc.heading, fc.pitch, fc.roll)};
      before_drivatars_.emplace_back(fc.id, snap);
    }
    std::sort(before_drivatars_.begin(), before_drivatars_.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
  }
}

void OpenWorldTrafficHost::prune_stale_car_maps() {
  std::unordered_set<uint32_t> alive_t;
  if (population_) {
    for (const auto& c : population_->cars()) {
      alive_t.insert(c.id);
      if (!locked_traffic_models_.count(c.id) && !models_.empty()) {
        if (const auto* slot = resolve_traffic_slot(c.id, c.model); slot && slot->car_id != 0) {
          locked_traffic_models_[c.id] = slot->car_id;
        }
      }
    }
  }
  for (auto it = traffic_lamps_.begin(); it != traffic_lamps_.end();)
    it = alive_t.count(it->first) ? std::next(it) : traffic_lamps_.erase(it);
  for (auto it = traffic_wheel_spin_.begin(); it != traffic_wheel_spin_.end();)
    it = alive_t.count(it->first) ? std::next(it) : traffic_wheel_spin_.erase(it);
  for (auto it = traffic_tunnel_cache_.begin(); it != traffic_tunnel_cache_.end();)
    it = alive_t.count(it->first) ? std::next(it) : traffic_tunnel_cache_.erase(it);
  for (auto it = locked_traffic_models_.begin(); it != locked_traffic_models_.end();)
    it = alive_t.count(it->first) ? std::next(it) : locked_traffic_models_.erase(it);

  std::unordered_set<uint32_t> alive_f;
  if (festival_) {
    for (const auto& fc : festival_->cars()) alive_f.insert(fc.id);
  }
  for (auto it = drivatar_lamps_.begin(); it != drivatar_lamps_.end();)
    it = alive_f.count(it->first) ? std::next(it) : drivatar_lamps_.erase(it);
  for (auto it = drivatar_wheel_spin_.begin(); it != drivatar_wheel_spin_.end();)
    it = alive_f.count(it->first) ? std::next(it) : drivatar_wheel_spin_.erase(it);
  for (auto it = drivatar_tunnel_cache_.begin(); it != drivatar_tunnel_cache_.end();)
    it = alive_f.count(it->first) ? std::next(it) : drivatar_tunnel_cache_.erase(it);
}

void OpenWorldTrafficHost::publish_camera_obbs(const drive::Vec3& player_pos,
                                               const std::vector<traffic::ExternalVehicle>& race_obs) const {
  std::vector<drive::CameraVehicleObb> traffic_obbs;
  if (population_) {
    for (const auto& c : population_->cars()) {
      const drive::Vehicle* body = bodies_ ? bodies_->body(c.id) : nullptr;
      const drive::Vec3 at = body ? body->position() : drive::Vec3{c.position.x, c.position.y, c.position.z};
      const double dx = at.x - player_pos.x, dy = at.y - player_pos.y, dz = at.z - player_pos.z;
      if (dx * dx + dy * dy + dz * dz > 25.0 * 25.0) continue;
      const drive::Quat rot = body ? body->orientation() : lane_orientation(c.heading, c.pitch, c.roll);
      const drive::Vec3 ax = drive::rotate(rot, {1.0, 0.0, 0.0});
      const drive::Vec3 ay = drive::rotate(rot, {0.0, 1.0, 0.0});
      const drive::Vec3 az = drive::rotate(rot, {0.0, 0.0, 1.0});
      const drive::CarParams* mp = body ? &body->params() : lookup_model_params(c.model);
      const drive::Vec3 sz = mp ? mp->size : drive::Vec3{1.9, 1.5, 4.4};
      const double hx = std::clamp(0.5 * sz.x, 0.75, 1.65);
      const double hy = std::clamp(0.5 * sz.y, 0.55, 2.20);
      const double hz = std::clamp(0.5 * sz.z, 1.60, 6.50);
      drive::CameraVehicleObb obb{};
      obb.axis_x = {ax.x, ax.y, ax.z};
      obb.axis_y = {ay.x, ay.y, ay.z};
      obb.axis_z = {az.x, az.y, az.z};
      obb.half_extents = {hx, hy, hz};
      obb.center = {at.x + ay.x * hy, at.y + ay.y * hy, at.z + ay.z * hy};
      traffic_obbs.push_back(obb);
    }
  }
  drive::set_camera_vehicle_obbs(drive::CameraObstacleSource::kTraffic, std::move(traffic_obbs));

  std::vector<drive::CameraVehicleObb> fest_obbs;
  if (festival_) {
    for (const auto& fc : festival_->cars()) {
      if (fc.ghosted() || is_drivatar_hidden(fc.id)) continue;
      const double dx = fc.position.x - player_pos.x, dz = fc.position.z - player_pos.z;
      if (dx * dx + dz * dz > 25.0 * 25.0) continue;
      const drive::Quat rot = lane_orientation(fc.heading, fc.pitch, fc.roll);
      const drive::Vec3 ax = drive::rotate(rot, {1.0, 0.0, 0.0});
      const drive::Vec3 ay = drive::rotate(rot, {0.0, 1.0, 0.0});
      const drive::Vec3 az = drive::rotate(rot, {0.0, 0.0, 1.0});
      drive::CameraVehicleObb obb{};
      obb.axis_x = {ax.x, ax.y, ax.z};
      obb.axis_y = {ay.x, ay.y, ay.z};
      obb.axis_z = {az.x, az.y, az.z};
      obb.half_extents = {0.98, 0.72, 2.25};
      obb.center = {fc.position.x + ay.x * 0.72, fc.position.y + ay.y * 0.72, fc.position.z + ay.z * 0.72};
      fest_obbs.push_back(obb);
    }
  }
  drive::set_camera_vehicle_obbs(drive::CameraObstacleSource::kFestivalAi, std::move(fest_obbs));

  std::vector<drive::CameraVehicleObb> race_obbs;
  race_obbs.reserve(race_obs.size());
  for (const auto& ev : race_obs) {
    const double spd = std::hypot(ev.velocity.x, ev.velocity.z);
    const double heading = spd > 0.25 ? std::atan2(ev.velocity.x, ev.velocity.z) : 0.0;
    const double ch = std::cos(heading), sh = std::sin(heading);
    drive::CameraVehicleObb obb{};
    obb.axis_x = {ch, 0.0, -sh};
    obb.axis_y = {0.0, 1.0, 0.0};
    obb.axis_z = {sh, 0.0, ch};
    obb.half_extents = {0.98, 0.72, 2.25};
    obb.center = {ev.position.x, ev.position.y + 0.72, ev.position.z};
    race_obbs.push_back(obb);
  }
  drive::set_camera_vehicle_obbs(drive::CameraObstacleSource::kRaceAi, std::move(race_obbs));
}

void OpenWorldTrafficHost::contact_bodies(std::vector<drive::ContactBody>& out, int group) {
  if (!bodies_) return;
  const double scale = bodies_->torque_scale();
  bodies_->for_each([&](drive::Vehicle& v) { out.push_back({&v, scale, group, drive::ContactRole::kTraffic}); });
}

OpenWorldTrafficHost::RewindSnapshot OpenWorldTrafficHost::capture_rewind() const {
  RewindSnapshot snap{};
  if (!configured()) return snap;
  snap.valid = true;
  if (population_) snap.population = population_->snapshot();
  if (bodies_) snap.bodies = bodies_->snapshot();
  if (festival_) snap.festival = festival_->capture_rewind();
  for (const auto& [id, p] : before_traffic_) snap.before_traffic.emplace(id, p);
  for (const auto& [id, p] : before_drivatars_) snap.before_drivatars.emplace(id, p);
  snap.traffic_lamps = traffic_lamps_;
  snap.drivatar_lamps = drivatar_lamps_;
  snap.traffic_wheel_spin = traffic_wheel_spin_;
  snap.drivatar_wheel_spin = drivatar_wheel_spin_;
  snap.locked_traffic_models = locked_traffic_models_;
  snap.hidden_drivatar_id = hidden_drivatar_id_;
  snap.last_sim_time = last_sim_time_;
  return snap;
}

void OpenWorldTrafficHost::restore_rewind(const RewindSnapshot& snap) {
  if (!snap.valid || !configured()) return;
  if (population_) population_->restore(snap.population);
  if (bodies_) bodies_->restore(snap.bodies);
  if (festival_) festival_->restore_rewind(snap.festival);
  before_traffic_.clear();
  before_traffic_.reserve(snap.before_traffic.size());
  for (const auto& [id, p] : snap.before_traffic) before_traffic_.emplace_back(id, p);
  before_drivatars_.clear();
  before_drivatars_.reserve(snap.before_drivatars.size());
  for (const auto& [id, p] : snap.before_drivatars) before_drivatars_.emplace_back(id, p);
  traffic_lamps_ = snap.traffic_lamps;
  drivatar_lamps_ = snap.drivatar_lamps;
  traffic_wheel_spin_ = snap.traffic_wheel_spin;
  drivatar_wheel_spin_ = snap.drivatar_wheel_spin;
  locked_traffic_models_ = snap.locked_traffic_models;
  hidden_drivatar_id_ = snap.hidden_drivatar_id;
  last_sim_time_ = snap.last_sim_time;
  traffic_tunnel_cache_.clear();
  drivatar_tunnel_cache_.clear();
  last_step_ = {};
}

}  // namespace carview
