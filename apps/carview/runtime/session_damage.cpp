#include "runtime/session_damage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

#include "traffic/roads.h"
#include "world/world_backend.h"

namespace carview {
namespace {

drive::DamageMode to_drive_damage_mode(DamageMode mode) {
  if (mode == DamageMode::kNone) return drive::DamageMode::kNone;
  if (mode == DamageMode::kSimulation) return drive::DamageMode::kSimulation;
  return drive::DamageMode::kCosmetic;
}

void sync_sim_mods_from_state(const drive::CarDamageState& st, DamageMode mode, drive::Vehicle::DamageMods& out) {
  if (mode != DamageMode::kSimulation) {
    out = {};
    out.mechanical_damage = false;
    return;
  }
  const auto m = st.multipliers();
  out.engine_torque = m.engine_torque;
  out.aero_drag = m.aero_drag;
  out.aero_downforce = m.aero_downforce;
  out.aero_downforce_front = m.aero_downforce_front;
  out.aero_downforce_rear = m.aero_downforce_rear;
  out.brake_power = m.brake_power;
  out.brake_power_axle = m.brake_power_axle;
  out.steer_pull_rad = m.steer_pull_rad;
  out.shift_time_add = m.shift_time_add;
  out.shift_time_scale = m.shift_time_scale;
  out.tyre_grip = m.tyre_grip;
  out.suspension_scale = m.suspension_scale;
  out.clutch_capacity = m.clutch_capacity;
  out.mechanical_damage = true;
}

bool surface_is_safe_for_reset(const world::ICollisionWorld* col, double x, double z, double ref_y, double& out_y) {
  if (!col) return false;
  double gy = ref_y;
  if (!col->sample_height(x, z, gy) || !std::isfinite(gy)) return false;
  if (std::fabs(gy - ref_y) > 4.0) return false;
  // Check local 4-point slope around the candidate (~2.5 m) to reject steep cliffs or drop-offs.
  double h_n = gy, h_s = gy, h_e = gy, h_w = gy;
  if (!col->sample_height(x, z + 2.2, h_n) || !col->sample_height(x, z - 2.2, h_s) ||
      !col->sample_height(x + 2.2, z, h_e) || !col->sample_height(x - 2.2, z, h_w)) {
    return false;
  }
  const double max_drop =
      std::max({std::fabs(h_n - gy), std::fabs(h_s - gy), std::fabs(h_e - gy), std::fabs(h_w - gy)});
  if (max_drop > 1.35) return false;
  out_y = gy;
  return true;
}

}  // namespace

void SessionDamageHost::resize(size_t car_count, DamageMode mode) {
  const auto dm = to_drive_damage_mode(mode);
  const size_t prev = states_.size();
  states_.resize(car_count);
  for (size_t i = prev; i < car_count; ++i) {
    states_[i].reset();
    states_[i].mode = dm;
  }
}

void SessionDamageHost::set_mode(DamageMode mode) {
  const auto dm = to_drive_damage_mode(mode);
  for (auto& st : states_) {
    st.mode = dm;
    if (mode == DamageMode::kNone) st.reset();
  }
}

void SessionDamageHost::repair_all() {
  for (auto& st : states_) {
    const auto saved_mode = st.mode;
    st.reset();
    st.mode = saved_mode;
  }
}

void SessionDamageHost::repair_car(size_t index) {
  if (index >= states_.size()) return;
  const auto saved_mode = states_[index].mode;
  states_[index].reset();
  states_[index].mode = saved_mode;
}

void SessionDamageHost::apply_car_contacts(const std::vector<drive::CarContactEvent>& contacts,
                                           const std::vector<std::unique_ptr<drive::Vehicle>>& vehicles,
                                           DamageMode mode, double sim_time_s,
                                           std::vector<drive::Vehicle::DamageMods>& out_sim_mods) {
  if (states_.size() < vehicles.size()) resize(vehicles.size(), mode);
  if (mode == DamageMode::kNone) return;
  const auto dm = to_drive_damage_mode(mode);
  for (const auto& ev : contacts) {
    if (ev.relative_speed_ms < 2.2) continue;
    auto hit_car = [&](size_t idx, float sign) {
      if (idx >= vehicles.size() || !vehicles[idx] || idx >= states_.size()) return;
      auto& st = states_[idx];
      st.mode = dm;
      const drive::Vec3 world_n{ev.world_normal.x * double(sign), ev.world_normal.y * double(sign),
                                ev.world_normal.z * double(sign)};
      const drive::Quat inv_q{vehicles[idx]->orientation().w, -vehicles[idx]->orientation().x,
                              -vehicles[idx]->orientation().y, -vehicles[idx]->orientation().z};
      const drive::Vec3 local_n = drive::rotate(inv_q, world_n);
      st.record_collision(float(local_n.x) * 0.9f, 0.45f, float(local_n.z) * 2.1f, float(ev.relative_speed_ms), 1.0f,
                          1.0f, sim_time_s, false);
      if (idx < out_sim_mods.size()) sync_sim_mods_from_state(st, mode, out_sim_mods[idx]);
    };
    hit_car(ev.vehicle_a, -1.0f);
    hit_car(ev.vehicle_b, 1.0f);
  }
}

void SessionDamageHost::step_player(double dt_s, const drive::Vehicle& vehicle, bool offroad, DamageMode mode,
                                    drive::Vehicle::DamageMods& out_sim_mods) {
  if (states_.empty()) resize(1u, mode);
  auto& st = states_[0];
  st.mode = to_drive_damage_mode(mode);
  std::array<double, 4> slips{};
  const auto& ws = vehicle.wheels();
  for (size_t i = 0; i < 4u; ++i) slips[i] = std::hypot(ws[i].slip_ratio, ws[i].slip_angle);
  const double rpm_norm = std::clamp(vehicle.rpm() / std::max(1000.0, vehicle.params().redline_rpm), 0.0, 1.2);
  st.step(dt_s, std::fabs(vehicle.speed()), offroad, vehicle.applied_throttle(), rpm_norm, slips);
  sync_sim_mods_from_state(st, mode, out_sim_mods);
}

float SessionDamageHost::visual_damage_factor(size_t index) const {
  if (index >= states_.size()) return 0.0f;
  const auto& s = states_[index];
  const float max_zone = std::max({s.zone_front, s.zone_rear, s.zone_left, s.zone_right, s.zone_roof});
  return std::clamp(std::max(max_zone, s.scratch_amount), 0.0f, 1.0f);
}

const drive::CarDamageState* SessionDamageHost::state(size_t index) const {
  return index < states_.size() ? &states_[index] : nullptr;
}

drive::CarDamageState* SessionDamageHost::state_mut(size_t index) {
  return index < states_.size() ? &states_[index] : nullptr;
}

bool place_vehicle_on_safe_road(const world::ICollisionWorld* collision, const traffic::Roads* roads,
                                drive::Vehicle& vehicle, const drive::Vec3& fallback_pos, double fallback_heading,
                                double* out_distance) {
  const drive::Vec3 at = vehicle.position();
  const bool pos_finite = std::isfinite(at.x) && std::isfinite(at.y) && std::isfinite(at.z);
  const bool void_drop = !pos_finite || at.y < -150.0;

  auto place_fallback = [&]() -> bool {
    if (!std::isfinite(fallback_pos.x) || !std::isfinite(fallback_pos.y) || !std::isfinite(fallback_pos.z)) {
      return false;
    }
    double fy = fallback_pos.y;
    if (collision) (void)collision->sample_height(fallback_pos.x, fallback_pos.z, fy);
    vehicle.place({fallback_pos.x, fy + 0.15, fallback_pos.z}, fallback_heading);
    if (out_distance) {
      *out_distance = pos_finite
                          ? std::sqrt((fallback_pos.x - at.x) * (fallback_pos.x - at.x) + (fy - at.y) * (fy - at.y) +
                                      (fallback_pos.z - at.z) * (fallback_pos.z - at.z))
                          : 0.0;
    }
    return true;
  };

  if (void_drop || !roads || !collision) return place_fallback();

  const drive::Vec3 fwd = drive::rotate(vehicle.orientation(), {0.0, 0.0, 1.0});
  const auto& all_roads = roads->roads();
  constexpr std::array<double, 3> kRadii = {60.0, 250.0, 600.0};
  for (const double radius : kRadii) {
    const auto segs = roads->segments_within(at.x, at.z, radius);
    if (segs.empty()) continue;
    double best_d2 = 1e18;
    drive::Vec3 best_pos{};
    double best_hdg = fallback_heading;
    bool found = false;
    for (const auto& s : segs) {
      const int road_idx = s.first;
      const int seg_idx = s.second;
      if (road_idx < 0 || size_t(road_idx) >= all_roads.size()) continue;
      const auto& rd = all_roads[size_t(road_idx)];
      if (seg_idx < 0 || size_t(seg_idx + 1) >= rd.points.size()) continue;
      const auto& a = rd.points[size_t(seg_idx)];
      const auto& b = rd.points[size_t(seg_idx + 1)];
      const double dx = b.x - a.x, dz = b.z - a.z;
      const double seg_len2 = dx * dx + dz * dz;
      const double t = seg_len2 > 1e-4 ? std::clamp(((at.x - a.x) * dx + (at.z - a.z) * dz) / seg_len2, 0.0, 1.0) : 0.0;
      const double cx = a.x + dx * t;
      const double cy = a.y + (b.y - a.y) * t;
      const double cz = a.z + dz * t;
      const double dist2 = (cx - at.x) * (cx - at.x) + (cz - at.z) * (cz - at.z);
      if (dist2 >= best_d2) continue;
      double gy = cy;
      if (!surface_is_safe_for_reset(collision, cx, cz, cy, gy)) continue;
      const double dot = dx * fwd.x + dz * fwd.z;
      const double dir = dot >= 0.0 ? 1.0 : -1.0;
      best_d2 = dist2;
      best_pos = {cx, gy + 0.15, cz};
      best_hdg = std::atan2(dx * dir, dz * dir);
      found = true;
    }
    if (found) {
      vehicle.place(best_pos, best_hdg);
      if (out_distance) *out_distance = std::sqrt(best_d2);
      return true;
    }
  }
  return place_fallback();
}

}  // namespace carview
