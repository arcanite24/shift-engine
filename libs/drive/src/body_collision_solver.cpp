#include "body_collision_solver.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace drive::detail {
namespace {

constexpr double kMphToMps = 0.44704;
constexpr int kMaxSpheres = 64;
constexpr int kMaxContacts = 16;

double vec_length(const Vec3& a) {
  return std::sqrt(dot(a, a));
}

bool valid_contact(SphereHit& hit) {
  if (!(hit.depth > 0.0) || !std::isfinite(hit.depth)) return false;
  const double length_sq = dot(hit.normal, hit.normal);
  if (!(length_sq > 1e-12) || !std::isfinite(length_sq)) return false;
  hit.normal = hit.normal * (1.0 / std::sqrt(length_sq));
  return true;
}

bool positive_finite(double value) {
  return value > 1e-12 && std::isfinite(value);
}

const std::vector<CarParams::CollSphere>& select_collision_spheres(const CarParams& p,
                                                                   std::vector<CarParams::CollSphere>& fallback) {
  if (!p.body_collision.spheres.empty()) return p.body_collision.spheres;
  fallback.clear();
  const double r = 0.15;
  const Vec3 h{0.5 * p.size.x - r, 0.5 * p.size.y - r, 0.5 * p.size.z - r};
  const Vec3 c{0, p.sill_height + 0.5 * p.size.y, p.body_box_z};
  for (int k = 0; k < 27; ++k) {
    const int ix = k % 3 - 1, iy = k / 3 % 3 - 1, iz = k / 9 - 1;
    const int nz = (ix != 0) + (iy != 0) + (iz != 0);
    if (nz != 3 && nz != 1) continue;
    fallback.push_back({c + Vec3{ix * h.x, iy * h.y, iz * h.z}, r, iy < 0 && nz == 3 ? 1 : 2});
  }
  return fallback;
}

double blend_contact_friction(const SurfaceTyre& tyre, const CarParams::BodyCollision& bc, double speed_mps) {
  double mu = tyre.coll_friction;
  if (tyre.coll_low_speed_friction < 0.0) return std::max(0.0, mu);
  const double span = bc.friction_high_mph - bc.friction_low_mph;
  const double t = span > 0.0 ? std::clamp((speed_mps / kMphToMps - bc.friction_low_mph) / span, 0.0, 1.0) : 1.0;
  mu = tyre.coll_low_speed_friction + (tyre.coll_friction - tyre.coll_low_speed_friction) * t;
  return std::max(0.0, mu);
}

Vec3 apply_scaled_inv_inertia(const Quat& rot, const Vec3& inertia, const Vec3& t_scale, const Vec3& moment_world) {
  const Vec3 l = rotate_inverse(rot, moment_world);
  return rotate(rot, Vec3{l.x * t_scale.x / inertia.x, l.y * t_scale.y / inertia.y, l.z * t_scale.z / inertia.z});
}

}  // namespace

void solve_body_contacts(const CarParams& p, double dt, double step_dt, const Ground& ground, BodyContactState& s) {
  s.body_force = 0.0;
  if (!positive_finite(p.mass) || !positive_finite(dt) || !positive_finite(s.inertia.x) ||
      !positive_finite(s.inertia.y) || !positive_finite(s.inertia.z)) {
    return;
  }
  const auto& bc = p.body_collision;
  const Vec3 up = rotate(s.rot, {0, 1, 0});

  thread_local std::vector<CarParams::CollSphere> box_spheres;
  const auto& spheres = select_collision_spheres(p, box_spheres);

  double ground_y = 1e9;
  for (int i = 0; i < kWheels; ++i) ground_y = std::min(ground_y, s.wheels[size_t(i)].centre.y - p.tyre_radius[i]);

  const int n_spheres = int(std::min<size_t>(spheres.size(), kMaxSpheres));
  SphereQuery query[kMaxSpheres];
  SphereHit hits[kMaxSpheres];
  for (int k = 0; k < n_spheres; ++k) {
    const auto& sp = spheres[size_t(k)];
    Vec3 c = sp.centre;
    const double lift = (sp.flags & 1) ? bc.ground_min_above_ground : bc.min_above_ground;
    if (c.y - sp.radius < ground_y + lift) c.y = ground_y + lift + sp.radius;
    query[k] = {s.pos + rotate(s.rot, c - s.com_local), sp.radius};
  }
  const Vec3 inside_local{0, p.sill_height + 0.5 * p.size.y, p.body_box_z};
  const Vec3 inside = s.pos + rotate(s.rot, inside_local - s.com_local);
  ground.sphere_contacts(inside, query, n_spheres, hits);

  int order[kMaxSpheres];
  int n = 0;
  for (int k = 0; k < n_spheres; ++k)
    if (valid_contact(hits[k])) order[n++] = k;
  std::sort(order, order + n, [&](int a, int b) { return hits[a].depth > hits[b].depth; });
  n = std::min(n, kMaxContacts);
  if (n == 0) {
    s.body_free_time += dt;
    return;
  }

  Vec3 push{};
  for (int i = 0; i < n; ++i) {
    const SphereHit& h = hits[order[i]];
    const double rem = h.depth - dot(push, h.normal);
    if (rem > 0.0) push = push + h.normal * rem;
  }
  const Vec3 queried_pos = s.pos;
  s.pos = s.pos + push;
  const double lift_along_up = dot(push, up);
  for (int i = 0; i < kWheels; ++i) s.prev_compression[i] -= lift_along_up;

  const Vec3 t_scale{
      std::max(0.0, bc.world_torque_scale.x),
      std::max(0.0, bc.world_torque_scale.y),
      std::max(0.0, bc.world_torque_scale.z),
  };
  const Vec3 wall_t_scale = t_scale * std::max(0.0, bc.car_world_torque_scale);
  const Vec3 unit_scale{1.0, 1.0, 1.0};
  const double inv_mass = 1.0 / p.mass;
  Vec3 sum_p{}, sum_dw{};
  int closing_n = 0;
  double closing = 0.0;
  Vec3 closing_normal = hits[order[0]].normal;

  for (int i = 0; i < n; ++i) {
    const SphereHit& h = hits[order[i]];
    const SphereQuery& sphere = query[order[i]];
    const bool is_wall = std::fabs(h.normal.y) < 0.25;
    const Vec3 at = sphere.centre - h.normal * sphere.radius;
    // Wall push-out moves the body and sphere together. It cannot lengthen the torque arm.
    const Vec3 arm = at - (is_wall ? queried_pos : s.pos);
    const Vec3 u = s.vel + cross(s.ang, arm);
    const double vn = dot(u, h.normal);
    if (vn >= 0.0) continue;
    if (-vn > closing) {
      closing = -vn;
      closing_normal = h.normal;
    }
    const Vec3& c_scale = is_wall ? wall_t_scale : t_scale;
    const double elasticity = std::isfinite(h.tyre.coll_elasticity) ? h.tyre.coll_elasticity : 0.0;
    const double max_restitution = h.depth > sphere.radius ? 0.0 : 1.0;
    const double eff_e = std::clamp(elasticity, is_wall ? 0.0 : -1.0, max_restitution);
    const Vec3 rot_n = apply_scaled_inv_inertia(s.rot, s.inertia, unit_scale, cross(arm, h.normal));
    const double k_n = inv_mass + dot(h.normal, cross(rot_n, arm));
    const double j = k_n > 1e-12 ? std::max(0.0, -(1.0 + eff_e) * vn / k_n) : 0.0;
    const double mu = blend_contact_friction(h.tyre, bc, is_wall ? -vn : vec_length(u));
    const Vec3 v_ref = is_wall ? s.vel : u;
    const Vec3 vt = v_ref - h.normal * dot(v_ref, h.normal);
    const double vt2 = dot(vt, vt);
    const double vt_len = std::sqrt(vt2);
    const Vec3 dir = vt2 > 25.0 ? vt * (-1.0 / vt_len) : vt * -0.2;
    const double jt = std::min(mu * std::min(j, p.mass * 7.0 * kMphToMps), p.mass * vt_len);
    const Vec3 imp = h.normal * j + dir * jt;
    sum_p = sum_p + imp;
    sum_dw = sum_dw + apply_scaled_inv_inertia(s.rot, s.inertia, c_scale, cross(arm, imp));
    ++closing_n;
  }

  if (closing_n > 0) {
    const Vec3 imp = sum_p * (1.0 / closing_n);
    s.vel = s.vel + imp * inv_mass;
    s.ang = s.ang + sum_dw * (1.0 / closing_n);
    s.body_force = vec_length(imp) / dt;
  }

  const SphereHit& deepest = hits[order[0]];
  if (s.body_force >= s.strongest.force)
    s.strongest = {deepest.point, deepest.normal, s.body_force, deepest.surface, deepest.triangle};
  if (s.body_free_time >= step_dt - 1e-9) {
    s.impact.normal = closing_normal;
    s.impact.speed = closing;
    ++s.impact.count;
  }
  s.body_free_time = 0.0;
}

}  // namespace drive::detail
