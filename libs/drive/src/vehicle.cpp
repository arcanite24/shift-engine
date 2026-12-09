#include "drive/vehicle.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "body_collision_solver.h"

namespace drive {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kKgf = 9.80665;  // N per kilogram-force (the curves' load unit)
constexpr double kRpm = 60 / (2 * kPi);
// The wheel query's fixed limits (Q101): the least normal . up a wheel
// stands on, and how far the tyre sphere at the top of its sweep may be
// into a face that still carries it.
constexpr double kWheelMinNormalUp = 0.17;
constexpr double kWheelMaxStepInto = 0.3;
// Interim (Q101): the engine has no tyre spring, so the sweep's top takes
// the tyre's largest allowed compression, TireSpringMaxCompression's
// built-in 0.06 m; the title's per-car value is at most that.
constexpr double kTyreMaxCompression = 0.06;

double length(const Vec3& a) { return std::sqrt(dot(a, a)); }
Vec3 normalized(const Vec3& a) {
  const double l = length(a);
  return l > 1e-12 ? a * (1.0 / l) : Vec3{};
}
double approach(double from, double to, double rate, double dt) {
  const double d = to - from, step = rate * dt;
  return std::fabs(d) <= step ? to : from + (d > 0 ? step : -step);
}
double lerp(double a, double b, double t) { return a + (b - a) * t; }
double ramp(double x, double x0, double x1) {  // 0 at x0, 1 at x1, clamped
  if (x1 == x0) return x >= x1 ? 1 : 0;
  return std::clamp((x - x0) / (x1 - x0), 0.0, 1.0);
}
double sign(double x) { return x > 0 ? 1 : x < 0 ? -1 : 0; }
double slip_denom(double d, bool brk, const CarParams& p) {
  return brk ? d : std::max(d, p.long_slip_speed_floor);
}

bool solve_4x4(double a[4][4], double b[4], double x[4]) {
  for (int col = 0; col < 4; ++col) {
    int piv = col;
    double best = std::fabs(a[col][col]);
    for (int r = col + 1; r < 4; ++r) {
      const double v = std::fabs(a[r][col]);
      if (v > best) {
        best = v;
        piv = r;
      }
    }
    if (best < 1e-12) return false;
    if (piv != col) {
      for (int c = col; c < 4; ++c) std::swap(a[col][c], a[piv][c]);
      std::swap(b[col], b[piv]);
    }
    const double inv = 1.0 / a[col][col];
    for (int r = col + 1; r < 4; ++r) {
      const double f = a[r][col] * inv;
      for (int c = col + 1; c < 4; ++c) a[r][c] -= f * a[col][c];
      b[r] -= f * b[col];
    }
  }
  for (int r = 3; r >= 0; --r) {
    double s = b[r];
    for (int c = r + 1; c < 4; ++c) s -= a[r][c] * x[c];
    x[r] = s / a[r][r];
  }
  return true;
}

// Deterministic 2D smooth value noise and analytical gradient for Bumpiness
// NoiseType 1..8 (COLLISION.md, Runtime SurfaceType evaluation).
double hash2d(int ix, int iz) {
  uint32_t h = uint32_t(ix) * 374761393u + uint32_t(iz) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return double(h & 0xFFFFu) / 32767.5 - 1.0;  // [-1, 1]
}
void smooth_noise2d(double x, double z, double& val, double& dx, double& dz) {
  const int ix = int(std::floor(x)), iz = int(std::floor(z));
  const double fx = x - ix, fz = z - iz;
  const double u = fx * fx * (3.0 - 2.0 * fx), du = 6.0 * fx * (1.0 - fx);
  const double v = fz * fz * (3.0 - 2.0 * fz), dv = 6.0 * fz * (1.0 - fz);
  const double a = hash2d(ix, iz), b = hash2d(ix + 1, iz);
  const double c = hash2d(ix, iz + 1), d = hash2d(ix + 1, iz + 1);
  const double ab = a + (b - a) * u, cd = c + (d - c) * u;
  val = ab + (cd - ab) * v;
  dx = ((b - a) * (1.0 - v) + (d - c) * v) * du;
  dz = (cd - ab) * dv;
}

}  // namespace

BumpSample eval_surface_bumpiness(const SurfaceTyre& s, double x, double z) {
  BumpSample out;
  if (s.bump_noise_type <= 0 || s.bump_frequency <= 0 || s.bump_scale == 0) return out;
  const double f = s.bump_frequency;
  const double xf = x * f, zf = z * f;
  double h_raw = 0, dhx = 0, dhz = 0;
  switch (s.bump_noise_type) {
    case 9: {  // SinWave (COLLISION.md exact formula)
      const double u = 2.0 * kPi * xf, v = 2.0 * kPi * zf;
      h_raw = 0.5 * (std::sin(u) + std::sin(v));
      dhx = 0.5 * f * 2.0 * kPi * std::cos(u);
      dhz = 0.5 * f * 2.0 * kPi * std::cos(v);
      break;
    }
    case 3: {  // Ridges (rational remapping, squares h^2, scales gradient by 2*h)
      double n = 0, nx = 0, nz = 0;
      smooth_noise2d(xf, zf, n, nx, nz);
      const double r = 1.0 - std::fabs(n);
      const double rs = n >= 0 ? -1.0 : 1.0;
      h_raw = r * r;
      dhx = 2.0 * r * rs * nx * f;
      dhz = 2.0 * r * rs * nz * f;
      break;
    }
    case 5:
    case 6:
    case 7: {  // Simplex4 / Simplex4Power / Simplex4Abs
      double amp = 0.5, freq_m = 1.0;
      for (int o = 0; o < 4; ++o) {
        double n = 0, nx = 0, nz = 0;
        smooth_noise2d(xf * freq_m, zf * freq_m, n, nx, nz);
        if (s.bump_noise_type == 7) {
          const double sg = n >= 0 ? 1.0 : -1.0;
          h_raw += amp * std::fabs(n);
          dhx += amp * sg * nx * f * freq_m;
          dhz += amp * sg * nz * f * freq_m;
        } else {
          h_raw += amp * n;
          dhx += amp * nx * f * freq_m;
          dhz += amp * nz * f * freq_m;
        }
        amp *= 0.5;
        freq_m *= 2.0;
      }
      if (s.bump_noise_type == 6) {
        const double h0 = h_raw;
        h_raw = h0 * h0;
        dhx *= 2.0 * h0;
        dhz *= 2.0 * h0;
      }
      break;
    }
    case 8: {  // Simplex3Multiplied
      double n1 = 0, n1x = 0, n1z = 0, n2 = 0, n2x = 0, n2z = 0, n3 = 0, n3x = 0, n3z = 0;
      smooth_noise2d(xf, zf, n1, n1x, n1z);
      smooth_noise2d(xf * 2.0, zf * 2.0, n2, n2x, n2z);
      smooth_noise2d(xf * 4.0, zf * 4.0, n3, n3x, n3z);
      h_raw = n1 * n2 * n3;
      dhx = f * (n1x * n2 * n3 + 2.0 * n1 * n2x * n3 + 4.0 * n1 * n2 * n3x);
      dhz = f * (n1z * n2 * n3 + 2.0 * n1 * n2z * n3 + 4.0 * n1 * n2 * n3z);
      break;
    }
    default: {  // HeightGrid (1), Simplex (2), RidgesAndBumps (4)
      double n = 0, nx = 0, nz = 0;
      smooth_noise2d(xf, zf, n, nx, nz);
      h_raw = n;
      dhx = nx * f;
      dhz = nz * f;
      break;
    }
  }
  double h_clamped = h_raw;
  if (h_raw < s.bump_clamp_min) {
    h_clamped = s.bump_clamp_min;
    dhx = dhz = 0;
  } else if (h_raw > s.bump_clamp_max) {
    h_clamped = s.bump_clamp_max;
    dhx = dhz = 0;
  }
  out.height = s.bump_offset + h_clamped * s.bump_scale;
  out.dh_dx = dhx * s.bump_scale;
  out.dh_dz = dhz * s.bump_scale;
  return out;
}

int substeps_for(double dt, double hz) {
  dt = std::min(dt, 0.1);
  // A hair under the product so that dt x hz landing on an integer by
  // rounding does not add a substep.
  return std::max(1, int(std::ceil(dt * hz - 1e-9)));
}

double FrictionCurve::peak_slip() const {
  if (values.size() < 2) return max_slip;
  size_t best = 0;
  for (size_t i = 1; i < values.size(); ++i)
    if (values[i] >= values[best]) best = i;
  return max_slip * double(best) / double(values.size() - 1);
}

double FrictionCurve::at(double slip, double stretch) const {
  if (values.empty()) return 0;
  if (values.size() == 1 || max_slip <= 0) return values.back();
  const double spacing = stretch * max_slip / double(values.size() - 1);
  const double x = std::fabs(slip) / spacing;
  const size_t last = values.size() - 1;
  if (x >= double(last)) return values[last];
  const size_t i = size_t(x);
  return lerp(values[i], values[i + 1], x - double(i));
}

void Ground::sphere_contacts(const Vec3& inside, const SphereQuery* spheres, int n, SphereHit* hits) const {
  for (int i = 0; i < n; ++i) {
    SphereHit& out = hits[i];
    out = {};
    const Vec3 c = spheres[i].centre;
    const double r = spheres[i].radius;
    auto take = [&](const Vec3& origin, const Vec3& dir, double reach) {
      Hit hit;
      if (!raycast(origin, dir, reach, hit)) return;
      const Vec3 n_out = dot(hit.normal, dir) > 0 ? hit.normal * -1.0 : hit.normal;
      const Vec3 at = origin + dir * hit.distance;
      const double depth = r - dot(c - at, n_out);
      if (depth > out.depth) {
        out.point = at;
        out.normal = n_out;
        out.depth = depth;
        out.grip = hit.grip;
        out.surface = hit.surface;
        out.tyre = hit.tyre;
        out.triangle = hit.triangle;
      }
    };
    const Vec3 ray = c - inside;
    const double len = length(ray);
    if (len > 1e-6) take(inside, ray * (1 / len), len + r);
    take(c, {0, -1, 0}, r);
  }
}

double TyreCurves::blend(double load_kgf) const {
  return ramp(std::min(load_kgf, load_clamp_kgf), light_load_kgf, heavy_load_kgf);
}
double TyreCurves::peak_slip(double load_kgf, double stretch) const {
  return stretch * lerp(light.peak_slip(), heavy.peak_slip(), blend(load_kgf));
}
double TyreCurves::value(double slip, double load_kgf, double stretch, const std::array<double, 2>& scale) const {
  return lerp(light.at(slip, stretch) * scale[0], heavy.at(slip, stretch) * scale[1], blend(load_kgf));
}

FrictionCurve synthetic_curve(double max_slip, double peak, double tail) {
  FrictionCurve c;
  c.max_slip = max_slip;
  c.values.resize(100);
  for (size_t i = 0; i < c.values.size(); ++i) {
    const double x = max_slip * double(i) / 99.0;
    c.values[i] = x <= peak ? std::sin(0.5 * kPi * x / peak)
                            : lerp(1.0, tail, std::min(1.0, (x - peak) / (0.4 * max_slip)));
  }
  return c;
}

double CarParams::TireAffectCurve::evaluate(double temp_c) const {
  if (values.size() >= 2 && temp_max_c > temp_min_c) {
    const double u = std::clamp((temp_c - temp_min_c) / (temp_max_c - temp_min_c), 0.0, 1.0);
    const double idx = u * double(values.size() - 1);
    const size_t i0 = std::min(values.size() - 2, size_t(idx));
    const double f = idx - double(i0);
    return std::clamp(lerp(values[i0], values[i0 + 1], f), 0.5, 1.5);
  }
  return 1.0;  // no curve: no effect (the engine's old thermal window was invented, FEEL-02)
}

double tyre_peak_mu(const CarParams& p, int axle, TyrePeak kind, double load_n, double speed) {
  const bool lat = kind == TyrePeak::kLateral;
  const TyreCurves& c = lat ? p.lateral : p.longitudinal;
  const auto& scale = lat ? p.lat_curve_scale : p.long_curve_scale;
  const double kgf = std::max(0.0, load_n) / kKgf;
  // The light- and heavy-load curves' peaks (times their FrictionScale),
  // blended by load (SPEC-RACE-AI, the capacity queries).
  auto top = [](const FrictionCurve& f) {
    double m = 0;
    for (double x : f.values) m = std::max(m, x);
    return m;
  };
  double peak = top(c.light) * scale[0] + (top(c.heavy) * scale[1] - top(c.light) * scale[0]) * c.blend(kgf);
  peak *= p.width_scale[size_t(axle)] * p.long_misc_scale * p.tire_mod_friction_scale;
  if (lat) return peak * p.lat_scale[size_t(axle)] * p.lat_compound_scale;
  peak *= p.long_scale[size_t(axle)];
  if (kind == TyrePeak::kBraking) return peak * p.brake_friction_scale;
  return peak * lerp(p.accel_scale0, p.accel_scale1, ramp(std::fabs(speed), p.accel_speed0, p.accel_speed1));
}

double friction_torque_mod_yaw(const CarParams::FrictionTorqueMod& m, int table, double off_road_weight,
                               double mass_kg, double i_yaw, double speed_sq, double cos_yaw, double yaw_rate,
                               double torque_yaw) {
  // FrictionTorqueMod: rescales and clamps the tyres' summed yaw torque. The
  // steering table is chosen by steering mode, then multiplied by the drivetrain
  // row and continuously blended with the off-road row across grounded wheels.
  using Row = CarParams::FrictionTorqueModRow;
  const auto& st = m.steering[size_t(std::clamp(table, 0, 2))];
  const double ow = std::clamp(off_road_weight, 0.0, 1.0);
  auto combine = [&](int r) {
    const Row& a = st[size_t(r)];
    const Row& d = m.drivetrain[size_t(r)];
    const Row& o = m.off_road[size_t(r)];
    auto ob = [&](double v) { return lerp(1.0, v, ow); };
    Row c;
    c.cos_yaw0 = a.cos_yaw0 * d.cos_yaw0 * ob(o.cos_yaw0);
    c.cos_yaw1 = a.cos_yaw1 * d.cos_yaw1 * ob(o.cos_yaw1);
    c.turn_scale0 = a.turn_scale0 * d.turn_scale0 * ob(o.turn_scale0);
    c.straighten_scale0 = a.straighten_scale0 * d.straighten_scale0 * ob(o.straighten_scale0);
    c.turn_clamp0 = a.turn_clamp0 * d.turn_clamp0 * ob(o.turn_clamp0);
    c.straighten_clamp0 = a.straighten_clamp0 * d.straighten_clamp0 * ob(o.straighten_clamp0);
    c.turn_scale1 = a.turn_scale1 * d.turn_scale1 * ob(o.turn_scale1);
    c.straighten_scale1 = a.straighten_scale1 * d.straighten_scale1 * ob(o.straighten_scale1);
    c.turn_clamp1 = a.turn_clamp1 * d.turn_clamp1 * ob(o.turn_clamp1);
    c.straighten_clamp1 = a.straighten_clamp1 * d.straighten_clamp1 * ob(o.straighten_clamp1);
    return c;
  };
  const Row r0 = combine(0), r1 = combine(1);
  const double span = m.mass1_kg - m.mass0_kg;
  const double um = span != 0 ? std::clamp((mass_kg - m.mass0_kg) / span, 0.0, 1.0) : 0.0;
  const double cos0 = lerp(r0.cos_yaw0, r1.cos_yaw0, um), cos1 = lerp(r0.cos_yaw1, r1.cos_yaw1, um);
  const double cmin = std::min(cos0, cos1), cmax = std::max(cos0, cos1);
  double uy = cmax > cmin ? (cmax - cos_yaw) / (cmax - cmin) : 0.0;
  if (cos_yaw >= cmax) uy = 0.0;
  if (cos_yaw <= cmin) uy = 1.0;
  const bool turning = yaw_rate * torque_yaw > 0;
  const double sc0 = lerp(turning ? r0.turn_scale0 : r0.straighten_scale0,
                          turning ? r1.turn_scale0 : r1.straighten_scale0, um);
  const double sc1 = lerp(turning ? r0.turn_scale1 : r0.straighten_scale1,
                          turning ? r1.turn_scale1 : r1.straighten_scale1, um);
  const double cl0 = lerp(turning ? r0.turn_clamp0 : r0.straighten_clamp0,
                          turning ? r1.turn_clamp0 : r1.straighten_clamp0, um);
  const double cl1 = lerp(turning ? r0.turn_clamp1 : r0.straighten_clamp1,
                          turning ? r1.turn_clamp1 : r1.straighten_clamp1, um);
  const double scale = lerp(sc0, sc1, uy), clamp_deg = lerp(cl0, cl1, uy);
  // Speed blend: no effect below 8 m/s, full effect from 15 m/s.
  const double s = std::clamp((speed_sq - 64.0) / (225.0 - 64.0), 0.0, 1.0);
  double t = torque_yaw * lerp(1.0, scale, s);
  const double lim = std::fabs(clamp_deg * (kPi / 180.0) * i_yaw * lerp(10.0, 1.0, s));
  return std::clamp(t, -lim, lim);
}

double friction_torque_mod_yaw(const CarParams::FrictionTorqueMod& m, int table, bool off_road, double mass_kg,
                               double i_yaw, double speed_sq, double cos_yaw, double yaw_rate, double torque_yaw) {
  return friction_torque_mod_yaw(m, table, off_road ? 1.0 : 0.0, mass_kg, i_yaw, speed_sq, cos_yaw, yaw_rate,
                                 torque_yaw);
}

Vec3 rotate(const Quat& q, const Vec3& v) {
  const Vec3 u{q.x, q.y, q.z};
  const Vec3 t = cross(u, v) * 2.0;
  return v + t * q.w + cross(u, t);
}
Vec3 rotate_inverse(const Quat& q, const Vec3& v) { return rotate(Quat{-q.x, -q.y, -q.z, q.w}, v); }

bool FlatGround::raycast(const Vec3& origin, const Vec3& dir, double max_distance, Hit& hit) const {
  if (dir.y > -1e-9) return false;
  const double d = (height_ - origin.y) / dir.y;
  if (d < 0 || d > max_distance) return false;
  hit.distance = d;
  hit.normal = {0, 1, 0};
  hit.grip = 1;
  return true;
}

Vehicle::Vehicle(const CarParams& params) : p_(params) {
  com_local_ = p_.centre_of_mass;
  inertia_ = p_.inertia;
  if (inertia_.x <= 0 || inertia_.y <= 0 || inertia_.z <= 0) {
    // SPEC-CAR-PHYSICS: the mass as a solid box (X across, Y up, Z along).
    const double x = p_.inertia_box.x, y = p_.inertia_box.y, z = p_.inertia_box.z, m = p_.mass / 12.0;
    inertia_ = {m * (y * y + z * z), m * (x * x + z * z), m * (x * x + y * y)};
  }
  substeps_ = substeps_for(kStep, p_.physics_hz);
  // Static load per wheel from the centre of mass between the axles and
  // across each axle; the preloaded springs hold the car at the baked pose.
  const double z_front = (p_.wheel_centres[0].z + p_.wheel_centres[1].z) / 2;
  const double z_rear = (p_.wheel_centres[2].z + p_.wheel_centres[3].z) / 2;
  const double span = z_front - z_rear;
  const double front_share = std::fabs(span) > 1e-6 ? (com_local_.z - z_rear) / span : 0.5;
  for (int i = 0; i < kWheels; ++i) {
    const int a = axle_of(i);
    const double share = a == 0 ? front_share : 1 - front_share;
    const double xl = p_.wheel_centres[a == 0 ? 0 : 2].x, xr = p_.wheel_centres[a == 0 ? 1 : 3].x;
    const double side = std::fabs(xr - xl) > 1e-6 ? (i % 2 == 1 ? (com_local_.x - xl) / (xr - xl)
                                                                 : (xr - com_local_.x) / (xr - xl))
                                                   : 0.5;
    preload_[i] = p_.mass * p_.gravity * share * side;
    droop_[i] = std::min(p_.max_droop[a], preload_[i] / std::max(1.0, p_.spring_rate[a]));
  }
  const double rf_awd = std::max(1e-3, 0.5 * (p_.tyre_radius[0] + p_.tyre_radius[1]));
  const double rr_awd = std::max(1e-3, 0.5 * (p_.tyre_radius[2] + p_.tyre_radius[3]));
  const double awd_r_denom = std::max(1e-6, p_.rear_split * rf_awd + (1.0 - p_.rear_split) * rr_awd);
  for (int i = 0; i < kWheels; ++i) {
    const bool front = axle_of(i) == 0;
    switch (p_.layout) {
      case CarParams::Layout::kRear: weight_[i] = front ? 0 : 0.5; break;
      case CarParams::Layout::kFront: weight_[i] = front ? 0.5 : 0; break;
      case CarParams::Layout::kAll:
        // SPEC-CAR-PHYSICS, AWD: open torque weights scale by rolling-radius ratio
        // R_rear / (s_r * R_front + (1 - s_r) * R_rear) front and R_front / (...) rear.
        weight_[i] = 0.5 * (front ? (1.0 - p_.rear_split) * (rr_awd / awd_r_denom)
                                  : p_.rear_split * (rf_awd / awd_r_denom));
        break;
    }
  }
  // Compute peak boosted power RPM (w_peak_power) for closed-throttle curve
  // via the sequential P_prev turbo bin sweep (SPEC-CAR-PHYSICS, Engine items 1-2).
  {
    double best_p = -1.0, best_rpm = std::max(p_.idle_rpm + 500.0, 0.85 * p_.redline_rpm);
    const bool has_curve = !p_.torque_curve.empty();
    const double slots = has_curve
                             ? (p_.torque_curve_slots > 0
                                    ? p_.torque_curve_slots
                                    : (p_.torque_curve.size() > 1 ? double(p_.torque_curve.size() - 1) : 1.0))
                             : 100.0;
    const double d_rpm =
        has_curve ? (p_.torque_curve_max_rpm / std::max(1.0, slots)) : (p_.redline_rpm / 100.0);
    const double d_omega = d_rpm * (kPi / 30.0);
    const double w_red = p_.redline_rpm * (kPi / 30.0);
    const int max_bins = has_curve ? std::min(int(p_.torque_curve.size()), 186) : 101;
    const int count =
        std::clamp(int(std::llround(w_red / std::max(1e-9, d_omega))) + 1, 1, std::max(1, max_bins));
    const double p_lo = std::min(p_.turbo_power_min, p_.turbo_power_max);
    const double p_hi = std::max(p_.turbo_power_min, p_.turbo_power_max);
    const double p_span = p_hi - p_lo;
    double p_prev = 0.0;
    for (int i = 0; i < count; ++i) {
      const double r = double(i) * d_rpm;
      const double omega_i = double(i) * d_omega;
      const double base =
          has_curve ? p_.torque_curve[size_t(i)]
                    : (r < 2000.0 ? 0.6 + 0.4 * r / 2000.0
                                  : r > 5500.0 ? 1.0 - 0.3 * ramp(r, 5500.0, p_.redline_rpm) : 1.0);
      double f_b = 1.0;
      if (p_.has_turbo) {
        const double u_p =
            p_span > 1e-9 ? std::clamp((p_prev - p_lo) / p_span, 0.0, 1.0) : (p_prev >= p_hi ? 1.0 : 0.0);
        f_b = lerp(p_.boost_scale_min, p_.boost_scale_max, u_p);
        if (f_b > 1.0 && p_.turbo_dropoff_rpm0 != p_.turbo_dropoff_rpm1) {
          const double u = ramp(r, std::min(p_.turbo_dropoff_rpm0, p_.turbo_dropoff_rpm1),
                                std::max(p_.turbo_dropoff_rpm0, p_.turbo_dropoff_rpm1));
          f_b = lerp(p_.turbo_dropoff_scale0 * (f_b - 1.0) + 1.0, p_.turbo_dropoff_scale1 * (f_b - 1.0) + 1.0, u);
        }
      }
      double f_s = 1.0;
      if (p_.has_supercharger) {
        f_s = lerp(p_.sc_scale_zero, p_.sc_scale_redline, ramp(r, 0.0, p_.redline_rpm));
        if (f_s > 1.0 && p_.sc_dropoff_rpm0 != p_.sc_dropoff_rpm1) {
          const double u = ramp(r, std::min(p_.sc_dropoff_rpm0, p_.sc_dropoff_rpm1),
                                std::max(p_.sc_dropoff_rpm0, p_.sc_dropoff_rpm1));
          f_s = lerp(p_.sc_dropoff_scale0 * (f_s - 1.0) + 1.0, p_.sc_dropoff_scale1 * (f_s - 1.0) + 1.0, u);
        }
      }
      const double t_wot = base * p_.torque_scale * (1.0 + (f_b - 1.0) + (f_s - 1.0));
      const double power_w = omega_i * t_wot;
      p_prev = power_w;
      if (power_w > best_p) {
        best_p = power_w;
        best_rpm = r;
      }
    }
    peak_power_rpm_ = std::max(std::max(800.0, p_.idle_rpm) + 100.0, std::min(best_rpm, p_.redline_rpm));
  }
  init_brakes();
  init_steer_curve();
  reset({0, 0, 0});
}

double Vehicle::steer_grip_accel(double speed_mps) const {
  // The steering model's lateral grip query (SPEC_QUESTIONS Q69, decoded):
  // the axle loads from the static weight split and the aero downforce at
  // this speed (not clamped below zero, then each axle floored at 0), half
  // to each wheel; six passes in which each wheel's peak lateral friction
  // at its load gives the axle's lateral force, and that force x the arm
  // over the track moves load from the inner wheel (at least 0) to the
  // outer (at most the axle's load). The result is the four wheels' loads
  // after the last pass x the frictions of that pass, over the mass.
  const double z_front = 0.5 * (p_.wheel_centres[0].z + p_.wheel_centres[1].z);
  const double z_rear = 0.5 * (p_.wheel_centres[2].z + p_.wheel_centres[3].z);
  const double wb = std::max(0.5, std::fabs(z_front - z_rear));
  const double front_share = std::clamp((com_local_.z - z_rear) / wb, 0.0, 1.0);
  const double v = std::max(0.0, speed_mps);
  const double m = std::max(1.0, p_.mass);
  // The original's weight uses 9.80665 (kgf), not the car's gravity.
  const double nf = std::max(0.0, m * kKgf * front_share + (p_.aero_df_front + p_.aero_part_df_front) * v * v);
  const double nr = std::max(0.0, m * kKgf * (1 - front_share) + (p_.aero_df_rear + p_.aero_part_df_rear) * v * v);
  const double track_f = std::max(0.5, std::fabs(p_.wheel_centres[1].x - p_.wheel_centres[0].x));
  const double track_r = std::max(0.5, std::fabs(p_.wheel_centres[3].x - p_.wheel_centres[2].x));
  // The arm: the original reads two fields of each axle's wheel block (not
  // identified). Interim: the centre of mass's height above the ground
  // under it, which makes the transfer the whole steady-state moment.
  const double arm = std::max(0.0, com_local_.y);
  const double hf = 0.5 * nf, hr = 0.5 * nr;
  double load[kWheels] = {hf, hf, hr, hr};  // inner front, outer front, inner rear, outer rear
  double mu[kWheels] = {};
  for (int pass = 0; pass < 6; ++pass) {
    for (int i = 0; i < kWheels; ++i) mu[i] = tyre_peak_mu(p_, axle_of(i), TyrePeak::kLateral, load[i], v);
    const double ff = load[0] * mu[0] + load[1] * mu[1];
    const double fr = load[2] * mu[2] + load[3] * mu[3];
    const double dnf = ff * arm / track_f, dnr = fr * arm / track_r;
    load[0] = std::max(0.0, hf - dnf);
    load[1] = std::min(nf, hf + dnf);
    load[2] = std::max(0.0, hr - dnr);
    load[3] = std::min(nr, hr + dnr);
  }
  double f = 0;
  for (int i = 0; i < kWheels; ++i) f += load[i] * mu[i];
  return f / m;
}

void Vehicle::init_steer_curve() {
  // Built once per car (Q69): sample i at max(0.01, i / 0.4623) m/s (31 steps to 150 mph),
  // atan(MaxGees x L x a(v) / v^2) clamped between MinMaxAngle and SteerMaxAngle.
  const double wb = std::fabs((p_.wheel_centres[0].z + p_.wheel_centres[1].z) / 2 -
                              (p_.wheel_centres[2].z + p_.wheel_centres[3].z) / 2);
  const double lo = std::min(p_.steer_min_lock, p_.max_steer), hi = std::max(p_.steer_min_lock, p_.max_steer);
  for (int i = 0; i < kSteerCurveSamples; ++i) {
    const double v = std::max(0.01, double(i) / kSteerCurvePerMps);
    steer_curve_[size_t(i)] = std::clamp(std::atan(p_.steer_max_gees * wb * steer_grip_accel(v) / (v * v)), lo, hi);
  }
}

double Vehicle::steer_curve_at(double speed_mps) const {
  // A four-point (Catmull-Rom) cubic through the samples around the speed.
  constexpr int n = kSteerCurveSamples;
  const double u = std::clamp(std::fabs(speed_mps) * kSteerCurvePerMps, 0.0, double(n - 1));
  const int i1 = std::min(n - 2, int(std::floor(u)));
  const double t = u - double(i1);
  const int i0 = std::max(0, i1 - 1), i2 = std::min(n - 1, i1 + 1), i3 = std::min(n - 1, i1 + 2);
  const double p0 = steer_curve_[size_t(i0)], p1 = steer_curve_[size_t(i1)];
  const double p2 = steer_curve_[size_t(i2)], p3 = steer_curve_[size_t(i3)];
  const double t2 = t * t, t3 = t2 * t;
  return 0.5 * ((2.0 * p1) + (-p0 + p2) * t + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2 +
                (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3);
}

void Vehicle::init_brakes() {
  // SPEC-CAR-PHYSICS, Brakes: 6 fixed-point longitudinal load-transfer
  // iterations at 80 mph, 200 mph, 50 mph, and 10 speed samples (0..200 mph).
  const double z_front = 0.5 * (p_.wheel_centres[0].z + p_.wheel_centres[1].z);
  const double z_rear = 0.5 * (p_.wheel_centres[2].z + p_.wheel_centres[3].z);
  const double L = std::max(0.5, std::fabs(z_front - z_rear));
  const double front_share = std::clamp((com_local_.z - z_rear) / L, 0.1, 0.9);
  const double h_cg = std::max(0.1, com_local_.y);
  const double df_f_c = p_.aero_df_front + p_.aero_part_df_front;
  const double df_r_c = p_.aero_df_rear + p_.aero_part_df_rear;

  auto solve_decel = [&](double v, double& ff_out, double& fr_out) {
    const double nf0 = p_.mass * kKgf * front_share + df_f_c * v * v;
    const double nr0 = p_.mass * kKgf * (1.0 - front_share) + df_r_c * v * v;
    double a = 0.0, ff = 0.0, fr = 0.0;
    for (int it = 0; it < 6; ++it) {
      const double dn = p_.mass * a * h_cg / L;
      const double nf = std::max(1.0, nf0 + dn);
      const double nr = std::max(1.0, nr0 - dn);
      const double mu_f = tyre_peak_mu(p_, 0, TyrePeak::kBraking, 0.5 * nf, v);
      const double mu_r = tyre_peak_mu(p_, 1, TyrePeak::kBraking, 0.5 * nr, v);
      ff = nf * mu_f;
      fr = nr * mu_r;
      a = (ff + fr) / std::max(1.0, p_.mass);
    }
    ff_out = ff;
    fr_out = fr;
    return std::max(0.0980665, a);
  };

  double ff80 = 0, fr80 = 0, ff200 = 0, fr200 = 0, ff50 = 0, fr50 = 0;
  const double a80 = solve_decel(35.7632, ff80, fr80);
  const double a200 = solve_decel(89.408, ff200, fr200);
  const double a50 = solve_decel(22.352, ff50, fr50);
  const double a_max = std::max(a80, a200);
  brake_a_max_ = a_max;
  const double g_max = a_max / kKgf;
  const double p_min = std::min(p_.brake_pressure_min_share, 1.0 - p_.brake_pressure_min_share);
  const double f_tot80 = std::max(1e-4, ff80) + std::max(1e-4, fr80);
  const double bias_opt = std::clamp(std::max(1e-4, ff80) / f_tot80, p_min, 1.0 - p_min);
  const double bias_eff = std::clamp(p_.brake_bias_slider - 0.5 * p_.brake_bias_offset_rear, 0.0, 1.0);
  const double s = std::clamp(p_.brake_torque_slider, 0.0, 1.0);
  const double pressure_mult =
      s <= 0.5 ? lerp(0.0, 1.8181818, s / 0.5) : lerp(1.8181818, 4.3478260, (s - 0.5) / 0.5);
  brake_const_[0] = 4.0 * bias_opt * bias_eff * g_max * pressure_mult;
  brake_const_[1] = 4.0 * (1.0 - bias_opt) * (1.0 - bias_eff) * g_max * pressure_mult;
  handbrake_const_ = std::clamp(p_.bias_handbrake, 0.0, 5.5) * (a50 / kKgf);

  for (int i = 0; i < 10; ++i) {
    const double v = std::max(0.01, double(i) / 0.1006621346);
    double ff = 0, fr = 0;
    decel_table_[size_t(i)] = solve_decel(v, ff, fr) / std::max(1e-4, a_max);
  }
}

double Vehicle::decel_table_at(double speed_ms) const {
  // Catmull-Rom interpolation of decel_table_[0..9] over 0..89.408 m/s.
  const double u = std::clamp(std::fabs(speed_ms) * 0.1006621346, 0.0, 9.0);
  const int i1 = std::min(8, int(std::floor(u)));
  const double t = u - double(i1);
  const int i0 = std::max(0, i1 - 1);
  const int i2 = std::min(9, i1 + 1);
  const int i3 = std::min(9, i1 + 2);
  const double p0 = decel_table_[size_t(i0)], p1 = decel_table_[size_t(i1)];
  const double p2 = decel_table_[size_t(i2)], p3 = decel_table_[size_t(i3)];
  const double t2 = t * t, t3 = t2 * t;
  return 0.5 * ((2.0 * p1) + (-p0 + p2) * t + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2 +
                (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3);
}

void Vehicle::place(const Vec3& position, double heading) {
  const double t = time_;
  reset(position, heading);
  time_ = t;
}

void Vehicle::launch(const Vec3& position, double heading, double speed, double pitch) {
  place(position, heading);
  const Quat yaw = rot_;
  // Nose up: a rotation about the body's +x by -pitch (z forward, y up).
  const Quat tilt{std::sin(-pitch / 2), 0, 0, std::cos(-pitch / 2)};
  rot_ = {yaw.w * tilt.x + yaw.x * tilt.w + yaw.y * tilt.z - yaw.z * tilt.y,
          yaw.w * tilt.y - yaw.x * tilt.z + yaw.y * tilt.w + yaw.z * tilt.x,
          yaw.w * tilt.z + yaw.x * tilt.y - yaw.y * tilt.x + yaw.z * tilt.w,
          yaw.w * tilt.w - yaw.x * tilt.x - yaw.y * tilt.y - yaw.z * tilt.z};
  pos_ = position + rotate(rot_, com_local_);
  vel_ = rotate(rot_, Vec3{0, 0, speed});
  for (int i = 0; i < kWheels; ++i) w_[i].omega = p_.tyre_radius[i] > 0 ? speed / p_.tyre_radius[i] : 0;
  // The highest gear that keeps the engine above the floor and below the
  // up-shift point (first gear when none does), using driven-axle tyre radius.
  double r_num = 0, r_den = 0;
  for (int i = 0; i < kWheels; ++i) {
    if (weight_[i] > 0 && p_.tyre_radius[i] > 0) {
      r_num += weight_[i] * p_.tyre_radius[i];
      r_den += weight_[i];
    }
  }
  const double driven_r = r_den > 0 ? (r_num / r_den) : std::max(1e-3, p_.tyre_radius[2]);
  int gear = 1;
  const double floor = std::max(p_.idle_rpm * 1.8, 0.55 * p_.redline_rpm);
  for (int g = 1; g <= int(p_.gears.size()); ++g) {
    const double rpm = speed / std::max(1e-3, driven_r) * ratio(g) * kRpm;
    if (rpm < p_.upshift_fraction * p_.redline_rpm && rpm >= floor) gear = g;
  }
  gear_ = target_gear_ = gear_before_ = gear;
  state_ = GearState::kEngaged;
  manual_hold_timer_ = 0;
  upshift_cooldown_ = 0;
  queued_manual_shift_ = 0;
  clutch_ = 1;
  locked_ = true;
  engine_omega_ = std::max(p_.idle_rpm / kRpm + 0.1, speed / std::max(1e-3, driven_r) * ratio(gear));
  prev_rpm_ = engine_omega_ * kRpm;
  turbo_power_ = 0;
  boost_psi_ = p_.boost_min_psi;
  sc_psi_ = p_.boost_min_psi;
  bov_open_ = true;
  bov_revmatch_timer_ = 0.0;
  boost_factor_ = 1.0;
  engine_torque_prev_ = 0;
  rev_cut_active_ = false;
  rev_cut_timer_ = 0;
  applied_throttle_ = 0;
  tcs_cut_state_ = 1.0;
  wheel_scale_ = 1.0;
  wheel_scale_init_ = false;
  pad_narrow_blend_ = 1.0;
  rest_hold_ = false;  // on the move
}

void Vehicle::apply_impulse(const Vec3& point, const Vec3& impulse, double angular_scale) {
  vel_ = vel_ + impulse * (1 / p_.mass);
  const Vec3 tw = cross(point - pos_, impulse) * angular_scale;
  const Vec3 tl = rotate_inverse(rot_, tw);
  ang_ = ang_ + rotate(rot_, Vec3{tl.x / inertia_.x, tl.y / inertia_.y, tl.z / inertia_.z});
}

Vec3 Vehicle::point_velocity(const Vec3& point) const { return vel_ + cross(ang_, point - pos_); }

double Vehicle::inverse_mass_along(const Vec3& point, const Vec3& n, double angular_scale) const {
  const Vec3 rn = rotate_inverse(rot_, cross(point - pos_, n));
  const Vec3 w = rotate(rot_, Vec3{rn.x / inertia_.x, rn.y / inertia_.y, rn.z / inertia_.z});
  return 1 / p_.mass + angular_scale * dot(cross(w, point - pos_), n);
}

void Vehicle::reset(const Vec3& position, double heading) {
  rot_ = {0, std::sin(heading / 2), 0, std::cos(heading / 2)};
  pos_ = position + rotate(rot_, com_local_);  // pos_ holds the centre of mass
  vel_ = ang_ = {};
  gear_ = target_gear_ = gear_before_ = 1;
  state_ = GearState::kOpen;
  state_time_ = 0;
  manual_hold_timer_ = 0;
  upshift_cooldown_ = 0;
  queued_manual_shift_ = 0;
  reverse_hold_time_ = 0;
  // Put down at rest: held from the start, as the original's car is from
  // its spawn (Q281).
  rest_hold_ = true;
  rest_time_ = 0;
  pedal_swap_ = false;
  clutch_ = 0;
  locked_ = rev_matching_ = false;
  launch_target_ = 0;
  engine_omega_ = p_.idle_rpm / kRpm + 0.1;
  prev_rpm_ = engine_omega_ * kRpm;
  spool_ = engine_throttle_ = driver_throttle_ = 0;
  turbo_power_ = 0;
  boost_psi_ = p_.boost_min_psi;
  sc_psi_ = p_.boost_min_psi;
  bov_open_ = true;
  bov_revmatch_timer_ = 0.0;
  boost_factor_ = 1.0;
  engine_torque_prev_ = 0;
  slip_pos_ = 0;
  time_ = 0;
  steer_angle_ = 0;
  steer_ang_vel_ = 0;
  steer_lock_ext_ = 0;
  wheel_scale_ = 1.0;
  wheel_scale_init_ = false;
  pad_narrow_blend_ = 1.0;
  sputter_time_ = 0;
  sputter_active_ = sputter_cut_ = false;
  kb_steer_hold_time_ = 0;
  kb_steer_dir_ = 0;
  kb_steer_filtered_ = 0;
  rev_cut_active_ = false;
  rev_cut_timer_ = 0;
  applied_throttle_ = 0;
  handbrake_shaped_ = 0;
  body_free_time_ = 1.0;  // contacts before the reset do not join the next one
  abs_flag_ = false;
  tcs_flag_ = false;
  stm_flag_ = false;
  tcs_amount_ = 0;
  tcs_cut_state_ = 1.0;
  stm_amount_ = 0;
  shifted_without_clutch_ = false;
  manual_shift_dwell_ = 0;
  trans_damage_ = 0;
  clutch_damage_ = 0;
  stall_timer_ = 0;
  lateral_g_ = 0;
  raw_ = shaped_ = {};
  for (int i = 0; i < kWheels; ++i) {
    w_[i] = {};
    w_[i].centre = p_.wheel_centres[i];
    w_[i].contact = true;
    prev_compression_[i] = 0;
    abs_timer_[i] = 0;
    abs_scale_[i] = 1.0;
    vel_dep_long_[i] = vel_dep_lat_[i] = sliding_state_[i] = 0;
    spring_defl_[i] = 0;
    tyre_temp_c_[size_t(i)] = 80.0;
    for (double& s : spring_ring_[i]) s = 0;
    for (double& h : slip_hist_[i]) h = 0;
  }
  spring_ring_pos_ = 0;
  surface_bump_rumble_ = 0;
  surf_steer_lock_cap_rad_ = 1e9;
  surf_steer_rate_mult_ = 1.0;
  surf_chase_cam_spring_mult_ = 1.0;
  surf_steer_torque_scale_ = 1.0;
  surf_airborne_timer_ = 0.0;
  redline_pin_timer_ = downshift_cooldown_ = 0.0;
  for (double& b : bump_h_filt_) b = 0.0;
  hand_of_god_ = false;
}

void Vehicle::settle_on_ground(const Ground& ground) {
  const Vec3 base_pos = position();
  const Vec3 fwd = rotate(rot_, {0, 0, 1});
  const double heading = std::atan2(fwd.x, fwd.z);
  const Quat yaw_q{0, std::sin(heading * 0.5), 0, std::cos(heading * 0.5)};

  // Probe the road height under each of the 4 wheel XZ footprints from 1.8 m above
  // (safely beneath start/finish gantries and overhead arches) to align height, pitch, and roll.
  double wy[kWheels] = {};
  bool hit_ok[kWheels] = {};
  int hits = 0;
  for (int i = 0; i < kWheels; ++i) {
    const Vec3 w_world = base_pos + rotate(yaw_q, p_.wheel_centres[i]);
    Hit h{};
    double probe_top = base_pos.y + 1.8;
    if (ground.raycast({w_world.x, probe_top, w_world.z}, {0, -1, 0}, 8.0, h) && h.normal.y >= 0.45) {
      wy[i] = probe_top - h.distance;
      hit_ok[i] = true;
      ++hits;
    } else {
      probe_top = base_pos.y + 6.0;
      if (ground.raycast({w_world.x, probe_top, w_world.z}, {0, -1, 0}, 20.0, h) && h.normal.y >= 0.45) {
        wy[i] = probe_top - h.distance;
        hit_ok[i] = true;
        ++hits;
      }
    }
  }

  if (hits >= 3) {
    double sum_y = 0.0;
    for (int i = 0; i < kWheels; ++i)
      if (hit_ok[i]) sum_y += wy[i];
    const double avg_y = sum_y / double(hits);
    for (int i = 0; i < kWheels; ++i)
      if (!hit_ok[i]) wy[i] = avg_y;

    // Fit gentle road pitch & roll from the 4 wheel ground heights.
    const double front_y = 0.5 * (wy[0] + wy[1]);
    const double rear_y = 0.5 * (wy[2] + wy[3]);
    const double left_y = 0.5 * (wy[0] + wy[2]);
    const double right_y = 0.5 * (wy[1] + wy[3]);
    const double wb = std::max(1.2, std::fabs(p_.wheel_centres[0].z - p_.wheel_centres[2].z));
    const double tr = std::max(1.0, std::fabs(p_.wheel_centres[1].x - p_.wheel_centres[0].x));
    const double pitch = std::clamp(-std::atan2(front_y - rear_y, wb), -0.35, 0.35);
    const double roll = std::clamp(std::atan2(right_y - left_y, tr), -0.35, 0.35);

    const Quat q_pitch{std::sin(pitch * 0.5), 0, 0, std::cos(pitch * 0.5)};
    const Quat q_roll{0, 0, std::sin(roll * 0.5), std::cos(roll * 0.5)};
    auto qmul = [](const Quat& a, const Quat& b) -> Quat {
      return {
          a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
          a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
          a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
      };
    };
    rot_ = qmul(yaw_q, qmul(q_pitch, q_roll));
    const double qn = std::sqrt(rot_.x * rot_.x + rot_.y * rot_.y + rot_.z * rot_.z + rot_.w * rot_.w);
    if (qn > 1e-9) rot_ = {rot_.x / qn, rot_.y / qn, rot_.z / qn, rot_.w / qn};
    pos_ = Vec3{base_pos.x, avg_y, base_pos.z} + rotate(rot_, com_local_);
  } else {
    // Fallback: single-point center probe.
    Hit h{};
    double probe_top = base_pos.y + 1.8;
    if (ground.raycast({base_pos.x, probe_top, base_pos.z}, {0, -1, 0}, 8.0, h) && h.normal.y >= 0.45) {
      pos_ = Vec3{base_pos.x, probe_top - h.distance, base_pos.z} + rotate(rot_, com_local_);
    }
  }

  // Run brief silent damped static steps with brakes held so suspension springs settle to
  // exact static equilibrium on the tarmac, while pinning XZ to the grid slot.
  const double slot_x = base_pos.x;
  const double slot_z = base_pos.z;
  const Input hold{0.0, 0.0, 0.4, true};
  for (int i = 0; i < 36; ++i) {
    step(hold, ground);
    const Vec3 com_off = rotate(rot_, com_local_);
    pos_.x = slot_x + com_off.x;
    pos_.z = slot_z + com_off.z;
    vel_.x = 0.0;
    vel_.z = 0.0;
    vel_.y *= 0.80;
    ang_ = ang_ * 0.75;
    if (i >= 12 && std::fabs(vel_.y) < 0.005 && std::fabs(ang_.x) < 0.005 && std::fabs(ang_.z) < 0.005) break;
  }

  // Restore clean grid-start state while preserving settled ground height, road pitch/roll, and wheel contact.
  vel_ = ang_ = {};
  time_ = 0;
  rest_hold_ = true;
  rest_time_ = 0;
  gear_ = target_gear_ = gear_before_ = 1;
  state_ = GearState::kOpen;
  state_time_ = reverse_hold_time_ = manual_hold_timer_ = upshift_cooldown_ = 0;
  clutch_ = 0;
  locked_ = rev_matching_ = pedal_swap_ = false;
  engine_omega_ = p_.idle_rpm / kRpm + 0.1;
  prev_rpm_ = engine_omega_ * kRpm;
  spool_ = engine_throttle_ = driver_throttle_ = applied_throttle_ = 0;
  turbo_power_ = 0;
  boost_psi_ = p_.boost_min_psi;
  sc_psi_ = p_.boost_min_psi;
  bov_revmatch_timer_ = 0.0;
  tcs_cut_state_ = 1.0;
  steer_angle_ = steer_ang_vel_ = 0;
  wheel_scale_ = 1.0;
  wheel_scale_init_ = false;
  pad_narrow_blend_ = 1.0;
  body_free_time_ = 1.0;
  body_force_ = 0;
  strongest_ = {};
  impact_ = {};
  lateral_g_ = 0;
  hand_of_god_ = false;
  raw_ = shaped_ = {};
  for (int i = 0; i < kWheels; ++i) {
    w_[i].omega = 0;
    w_[i].spin = 0;
    w_[i].slip_ratio = 0;
    w_[i].slip_angle = 0;
    w_[i].steer = 0;
  }
}

Vec3 Vehicle::position() const { return pos_ - rotate(rot_, com_local_); }

Vehicle::Pose Vehicle::blend(const Pose& a, const Pose& b, double t) {
  t = std::clamp(t, 0.0, 1.0);
  const Vec3 d = b.pos - a.pos;
  const double dist2 = dot(d, d);
  // Teleport / reset guard at 250 m (allows smooth 2.5 s rewind scrubbing for fast cars).
  if (t >= 1.0 || dist2 > 62500.0) return b;
  if (t <= 0.0) return a;
  auto mix = [t](const Vec3& x, const Vec3& y) { return x + (y - x) * t; };
  Pose p = b;
  // Smooth cubic Hermite position interpolation using endpoint velocities so rewind
  // scrubbing across 2.5 s keyframes follows corners cleanly instead of cutting chords,
  // while reducing exactly to linear interpolation for constant-velocity steps.
  const double dist = std::sqrt(dist2);
  const double va = length(a.vel);
  const double vb = length(b.vel);
  const double v_avg = 0.5 * (va + vb);
  if (dist > 1e-4 && v_avg > 0.25 && std::isfinite(va) && std::isfinite(vb)) {
    double arc_scale = 1.0;
    if (va > 0.25 && vb > 0.25) {
      const double cos_ang = std::clamp(dot(a.vel, b.vel) / (va * vb), -1.0, 1.0);
      const double half_ang = 0.5 * std::acos(cos_ang);
      if (half_ang > 1e-3 && half_ang < 0.49 * kPi) {
        arc_scale = std::min(1.5, half_ang / std::sin(half_ang));
      }
    }
    const double dt_est = std::clamp((dist / v_avg) * arc_scale, 0.0, 2.5);
    Vec3 m0 = a.vel * dt_est;
    Vec3 m1 = b.vel * dt_est;
    const double max_m = 1.5 * dist;
    const double m0_len = length(m0);
    if (m0_len > max_m && m0_len > 1e-9) m0 = m0 * (max_m / m0_len);
    const double m1_len = length(m1);
    if (m1_len > max_m && m1_len > 1e-9) m1 = m1 * (max_m / m1_len);
    const double t2 = t * t;
    const double t3 = t2 * t;
    const double h00 = 2.0 * t3 - 3.0 * t2 + 1.0;
    const double h10 = t3 - 2.0 * t2 + t;
    const double h01 = -2.0 * t3 + 3.0 * t2;
    const double h11 = t3 - t2;
    p.pos = a.pos * h00 + m0 * h10 + b.pos * h01 + m1 * h11;
  } else {
    p.pos = mix(a.pos, b.pos);
  }
  p.vel = mix(a.vel, b.vel);
  p.ang = mix(a.ang, b.ang);
  // Shortest-arc spherical linear interpolation (slerp) for smooth large-angle scrubbing.
  double cos_theta = a.rot.x * b.rot.x + a.rot.y * b.rot.y + a.rot.z * b.rot.z + a.rot.w * b.rot.w;
  const double s = cos_theta < 0.0 ? -1.0 : 1.0;
  cos_theta = std::clamp(cos_theta * s, 0.0, 1.0);
  double w0 = 1.0 - t, w1 = t;
  if (cos_theta < 0.9995) {
    const double theta = std::acos(cos_theta);
    const double sin_theta = std::sin(theta);
    if (sin_theta > 1e-6) {
      w0 = std::sin((1.0 - t) * theta) / sin_theta;
      w1 = std::sin(t * theta) / sin_theta;
    }
  }
  Quat q{a.rot.x * w0 + s * b.rot.x * w1, a.rot.y * w0 + s * b.rot.y * w1,
         a.rot.z * w0 + s * b.rot.z * w1, a.rot.w * w0 + s * b.rot.w * w1};
  const double n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  p.rot = n > 1e-12 ? Quat{q.x / n, q.y / n, q.z / n, q.w / n} : b.rot;
  for (size_t i = 0; i < p.wheels.size(); ++i) {
    const WheelState &wa = a.wheels[i], &wb = b.wheels[i];
    WheelState& w = p.wheels[i];
    w.centre = mix(wa.centre, wb.centre);
    w.compression = wa.compression + (wb.compression - wa.compression) * t;
    w.steer = wa.steer + (wb.steer - wa.steer) * t;
    w.toe = wa.toe + (wb.toe - wa.toe) * t;
    w.spin = wa.spin + std::remainder(wb.spin - wa.spin, 2 * kPi) * t;
    w.omega = wa.omega + (wb.omega - wa.omega) * t;
    w.slip_ratio = wa.slip_ratio + (wb.slip_ratio - wa.slip_ratio) * t;
    w.slip_angle = wa.slip_angle + (wb.slip_angle - wa.slip_angle) * t;
    w.load = wa.load + (wb.load - wa.load) * t;
    w.brake = wa.brake + (wb.brake - wa.brake) * t;
    w.contact = (t < 0.5) ? wa.contact : wb.contact;
    w.surface = (t < 0.5) ? wa.surface : wb.surface;
  }
  return p;
}

double Vehicle::speed() const { return dot(vel_, rotate(rot_, {0, 0, 1})); }

double Vehicle::rpm() const { return engine_omega_ * kRpm; }

double Vehicle::ratio(int gear) const {
  if (gear >= 1 && size_t(gear) <= p_.gears.size()) return p_.gears[size_t(gear - 1)] * p_.final_drive;
  if (gear == -1) return -p_.reverse_gear * p_.final_drive;
  return 0;
}

double Vehicle::clutch_output_rpm() const { return ratio(gear_) * input_omega() * kRpm; }

double Vehicle::input_omega() const {
  double o = 0;
  for (int i = 0; i < kWheels; ++i) o += weight_[i] * w_[i].omega;
  return o;
}

void Vehicle::shape_input(const Input& raw, double dt) {
  // SPEC-CAR-PHYSICS, Throttle, brake and steering from the pad & Reverse
  // selection and pedal swap: when in reverse with pedal_swap active, pedals
  // swap upstream of control smoothing (AccelDelaySpeed = 5/s, BrakeDelaySpeed = 20/s).
  double gas_in = std::clamp(raw.throttle, 0.0, 1.0);
  double brake_in = std::clamp(raw.brake, 0.0, 1.0);
  if (assists_.shifting == 0 && gear_ == -1 && target_gear_ == -1 && pedal_swap_) {
    if (brake_in > 0.0 && gas_in == 0.0) {
      gas_in = brake_in;
      brake_in = 0.0;
    } else if (gas_in > 0.0) {
      brake_in = gas_in;
      gas_in = 0.0;
    }
  }
  if (ai_) {
    // The AI's controls skip the shaping: the road wheels at steer x
    // SteerMaxAngle at once.
    shaped_.throttle = gas_in;
    shaped_.brake = brake_in;
    shaped_.steer = std::clamp(raw.steer, -1.0, 1.0);
    shaped_.handbrake = raw.handbrake;
    shaped_.clutch = std::clamp(raw.clutch, 0.0, 1.0);
    shaped_.shift = raw.shift;
    handbrake_shaped_ = raw.handbrake ? 1.0 : 0.0;
    steer_angle_ = shaped_.steer * p_.max_steer;
    steer_ang_vel_ = 0.0;
    return;
  }
  // Q281, Q291: the original holds the player's stopped car on the brakes.
  // With no gas, about 0.5 s after the car comes to rest the brake control
  // reads 1.0 (traced on the 2.7 degree slope at the free-roam spawn, where
  // the car otherwise rolls); the gas lets go of it at once, and a car put
  // down at rest starts held. The rest speed and the delay are interims
  // (Q291). The reverse entry reads raw_, so the hold selects no reverse.
  // The gas is the ramped control, as traced: brake and gas let go
  // together leave the hold off while the gas ramps down, and the car
  // launches.
  shaped_.throttle = approach(shaped_.throttle, gas_in, p_.throttle_rate, dt);
  {
    const bool grounded = w_[0].contact || w_[1].contact || w_[2].contact || w_[3].contact;
    // Measure horizontal (planar) speed while grounded so vertical suspension
    // rebound after braking to a stop does not reset the rest-hold timer (Q291).
    const double v_rest = grounded ? std::hypot(vel_.x, vel_.z)
                                   : std::sqrt(vel_.x * vel_.x + vel_.y * vel_.y + vel_.z * vel_.z);
    // While actively braking or holding handbrake on a slope, tolerate minor
    // low-speed tyre creep (< 0.055 m/s ~= 0.20 km/h) so hill-hold engages
    // reliably as the pedal lifts; unbraked coasting uses p_.rest_hold_speed.
    const bool braking_to_stop = brake_in > 0.05 || raw.handbrake;
    const double speed_lim = braking_to_stop ? std::max(p_.rest_hold_speed, 0.055) : p_.rest_hold_speed;
    rest_time_ = (grounded && v_rest < speed_lim) ? rest_time_ + dt : 0.0;
    if (shaped_.throttle > 0.0 || (assists_.shifting == 0 && gear_ == -1 && raw.throttle > 0.08 && raw.brake < 0.15)) {
      // Let go at once (the trace's brake reads 0 on the first sample with
      // gas), not through the brake ramp.
      if (rest_hold_) shaped_.brake = std::min(shaped_.brake, brake_in);
      rest_hold_ = false;
    } else if (rest_time_ >= p_.rest_hold_delay) {
      rest_hold_ = true;
    }
    if (rest_hold_) brake_in = 1.0;
  }
  shaped_.brake = approach(shaped_.brake, brake_in, p_.brake_rate, dt);
  shaped_.steer = std::clamp(raw.steer, -1.0, 1.0);  // the traced steer control steps to the stick
  shaped_.handbrake = raw.handbrake;
  shaped_.clutch = std::clamp(raw.clutch, 0.0, 1.0);
  shaped_.shift = raw.shift;
  shaped_.linear_steer = raw.linear_steer;
  shaped_.input_is_keyboard = raw.input_is_keyboard;
  handbrake_shaped_ = approach(handbrake_shaped_, raw.handbrake ? 1.0 : 0.0, p_.handbrake_rate, dt);
  if (raw.linear_steer) {
    // A racing wheel skips the pad filter and goes through the WheelMapping
    // step (FEEL-15, Q70). The table is picked by the steering mode
    // (Simulation or not) and the 900-degree option. Its values are the
    // executable's built-in defaults; the shipped ini sets none of them.
    kb_steer_hold_time_ = 0.0;
    kb_steer_dir_ = 0.0;
    kb_steer_filtered_ = shaped_.steer;
    struct WheelMap {
      double speed0, speed1, scale0, scale1, input1, output1, countersteer_scale;
    };
    static constexpr WheelMap kMaps[4] = {
        {0, 30, 1.0, 0.35, 0.14, 0.07, 1.0},  // WheelMapping
        {0, 30, 1.0, 1.00, 0.14, 0.14, 1.5},  // WheelMapping900Degree
        {0, 30, 1.0, 0.35, 0.14, 0.07, 1.0},  // WheelMappingSimSteer
        {0, 30, 1.0, 1.00, 0.14, 0.14, 1.0},  // WheelMapping900DegreeSimSteer
    };
    const WheelMap& m = kMaps[(assists_.steering == 2 ? 2 : 0) + (raw.wheel_900 ? 1 : 0)];
    // The input's magnitude maps piecewise-linearly through (0, 0),
    // (NormSteerInput1, NormSteerOutput1) and (1, 1); the sign is kept.
    const double in = shaped_.steer;
    const double a = std::min(std::fabs(in), 1.0);
    const double mapped = a < m.input1 ? a * m.output1 / m.input1
                                       : lerp(m.output1, 1.0, (a - m.input1) / (1.0 - m.input1));
    // The scale: 1 below 2 m/s forward, and while the wheel is turned back
    // through centre; CounterSteerScale while countersteering; otherwise
    // SteerScale0 to SteerScale1 over |velocity| from SteerSpeed0 to 1.
    // The countersteer state (the same test as the pad's, Q231):
    // a front wheel's normalised slip against the road wheels' angle, wheel
    // 0 when the angle is positive and wheel 1 otherwise. The engine's
    // slip_angle has the other sign from the original's.
    const double forward = rotate_inverse(rot_, vel_).z;
    constexpr double kSteerDeadband = 0.005;
    constexpr double kSlipDeadband = 0.05;
    bool countersteer = false;
    if (steer_angle_ > kSteerDeadband) {
      countersteer = w_[0].slip_angle > kSlipDeadband;
    } else if (steer_angle_ < -kSteerDeadband) {
      countersteer = w_[1].slip_angle < -kSlipDeadband;
    } else if (in > 0.02) {
      countersteer = w_[0].slip_angle > kSlipDeadband;
    } else if (in < -0.02) {
      countersteer = w_[1].slip_angle < -kSlipDeadband;
    }
    const bool back_through_centre = (steer_angle_ > kSteerDeadband && in <= 0.0) ||
                                     (steer_angle_ < -kSteerDeadband && in >= 0.0) ||
                                     (std::fabs(steer_angle_) <= kSteerDeadband && std::fabs(in) <= 1e-6);
    double target_scale = 1.0;
    if (countersteer) {
      if (forward > 2.0) target_scale = m.countersteer_scale;
    } else if (forward >= 2.0 && !back_through_centre) {
      const double lo = std::min(m.speed0, m.speed1), hi = std::max(m.speed0, m.speed1);
      target_scale = lerp(m.scale0, m.scale1, std::clamp((length(vel_) - lo) / std::max(hi - lo, 1e-9), 0.0, 1.0));
    }
    // Smooth 50 ms gain transition across zero-crossing / countersteer transitions.
    if (!wheel_scale_init_ || dt <= 0.0) {
      wheel_scale_ = target_scale;
      wheel_scale_init_ = true;
    } else {
      wheel_scale_ += (target_scale - wheel_scale_) * std::min(1.0, dt / 0.05);
    }
    // The lock is SteerMaxAngle, capped by the mean steering-lock cap of
    // the surfaces under the wheels in contact (no speed narrowing here).
    const double lock = std::min(p_.max_steer, surf_steer_lock_cap_rad_);
    const double target = std::clamp(lock * wheel_scale_ * (in < 0 ? -mapped : mapped), -lock, lock);
    // The road wheels slew to the target at up to 4 pi rad/s.
    constexpr double kWheelSlew = 4 * kPi;
    const double delta = target - steer_angle_;
    steer_ang_vel_ = dt > 0 ? std::clamp(delta / dt, -kWheelSlew, kWheelSlew) : 0.0;
    steer_angle_ = dt > 0 ? steer_angle_ + steer_ang_vel_ * dt : target;
    return;
  }
  // The pad steering filter (SPEC-CAR-PHYSICS, Steering-at-speed filter and
  // Assisted / Normal / Simulation steering):
  // - the speed-sensitive lock (steer_lock) and the rate scaled across
  //   [SlowSpeed, FastSpeed] toward FastRateScale;
  // - the countersteer rate (SteerAngVelCountersteer) while the stick
  //   holds against a rear slide;
  // - the angular velocity ramped over SteerAccelTimeToMaxRate.
  // Engine extensions: a keyboard filter (the 360 has no keyboard), and the
  // opt-in steering helpers (lane centring, a countersteer bias and a front
  // peak-slip pull), off unless VehicleAssists::engine_steer_assist.
  const double v_abs = std::fabs(speed());
  // The lock (the steering model's vt+148): the mode's full lock capped by
  // the surfaces' mean lock cap; narrowed by the curve at |velocity| and
  // clamped between min(MinMaxAngle, lock) and the lock.
  const double cap = std::min(steer_full_lock(), surf_steer_lock_cap_rad_);
  const double lock = std::clamp(std::min(cap, steer_curve_at(length(vel_))), std::min(p_.steer_min_lock, cap),
                                 std::max(p_.steer_min_lock, cap));
  const Vec3 vl_cs = rotate_inverse(rot_, vel_);
  const Vec3 wl_cs = rotate_inverse(rot_, ang_);
  const double z_rear_rel = 0.5 * (p_.wheel_centres[2].z + p_.wheel_centres[3].z) - com_local_.z;
  const double vy_rear = vl_cs.x + wl_cs.y * z_rear_rel;
  const double rear_slip_rad = (vl_cs.z > 2.0) ? std::atan2(vy_rear, std::max(vl_cs.z, 1.0)) : 0.0;
  const double mean_rear_sa = 0.5 * (w_[2].slip_angle + w_[3].slip_angle);

  double eff_stick = shaped_.steer;
  bool kb_countersteering = false;
  double kb_tap_rate_scale = 1.0;
  if (raw.input_is_keyboard) {
    const double raw_s = shaped_.steer;
    const double dir = (raw_s > 0.05) ? 1.0 : (raw_s < -0.05 ? -1.0 : 0.0);
    kb_countersteering = dir != 0.0 && vl_cs.z > 5.0 &&
                         ((std::fabs(rear_slip_rad) > 5.0 * kPi / 180.0 && dir * rear_slip_rad > 0.0) ||
                          (std::fabs(mean_rear_sa) > 0.45 && dir * mean_rear_sa > 0.0));
    if (dir != 0.0) {
      if (dir != kb_steer_dir_) {
        kb_steer_dir_ = dir;
        kb_steer_hold_time_ = kb_countersteering ? 0.08 : 0.0;
      }
      kb_steer_hold_time_ = std::min(0.25, kb_steer_hold_time_ + dt);
      const double u_tap = std::clamp(kb_steer_hold_time_ / 0.12, 0.0, 1.0);
      double tap_mag = u_tap * (0.35 + 0.65 * u_tap);
      const double kb_spd_cap = kb_countersteering ? 1.0 : lerp(1.0, 0.45, ramp(v_abs, 15.0, 65.0));
      if (kb_countersteering) tap_mag = std::max(tap_mag, 0.85);
      else kb_tap_rate_scale = lerp(0.35, 1.0, u_tap);
      const double kb_tgt = dir * std::fabs(raw_s) * tap_mag * kb_spd_cap;
      kb_steer_filtered_ = approach(kb_steer_filtered_, kb_tgt, kb_countersteering ? 18.0 : 14.0, dt);
    } else {
      kb_steer_hold_time_ = 0.0;
      kb_steer_dir_ = 0.0;
      kb_steer_filtered_ = approach(kb_steer_filtered_, 0.0, 11.0, dt);
    }
    eff_stick = kb_steer_filtered_;
  } else {
    kb_steer_hold_time_ = 0.0;
    kb_steer_dir_ = 0.0;
    kb_steer_filtered_ = shaped_.steer;
  }

  // The decoded pad filter (SPEC_QUESTIONS Q69 and Q231). The
  // tyre slips are the load-weighted means of each axle's normalised slip
  // angle, in the original's sign: positive with the steer angle in an
  // ordinary turn (the engine's slip_angle has the other sign).
  double n_front = 0, s_front = 0, n_rear = 0, s_rear = 0;
  for (int i = 0; i < 4; ++i) {
    const double n = std::max(0.0, w_[i].load);
    (i < 2 ? n_front : n_rear) += n;
    (i < 2 ? s_front : s_rear) -= n * w_[i].slip_angle;
  }
  const double front_slip = s_front / std::max(n_front, 1e-7);
  const double rear_slip = s_rear / std::max(n_rear, 1e-7);
  // Countersteer states with symmetric deadband around steer_angle_ == 0:
  // a front wheel slipping against the steer angle, or rear slip past
  // NormRearSlipAngleToCountersteer or > 4 deg while actively counter-steering.
  constexpr double kSteerDeadband = 0.005;
  constexpr double kSlipDeadband = 0.05;
  const double stick = eff_stick;
  bool front_cs = false;
  if (steer_angle_ > kSteerDeadband) {
    front_cs = w_[0].slip_angle > kSlipDeadband;
  } else if (steer_angle_ < -kSteerDeadband) {
    front_cs = w_[1].slip_angle < -kSlipDeadband;
  } else if (stick > 0.02) {
    front_cs = w_[0].slip_angle > kSlipDeadband;
  } else if (stick < -0.02) {
    front_cs = w_[1].slip_angle < -kSlipDeadband;
  }
  const bool rear_cs_norm = std::fabs(rear_slip) > p_.steer_cs_rear_slip;
  const bool rear_cs_angle = vl_cs.z > 2.0 && std::fabs(rear_slip_rad) > 4.0 * kPi / 180.0 &&
                             stick * rear_slip_rad > 0.0;
  const bool rear_cs = rear_cs_norm || rear_cs_angle;
  const bool centered_straight = std::fabs(steer_angle_) <= kSteerDeadband && std::fabs(stick) <= 1e-6;
  const bool back_through_centre = (steer_angle_ > kSteerDeadband && stick <= 0.0) ||
                                   (steer_angle_ < -kSteerDeadband && stick >= 0.0) || centered_straight;
  // The speed-sensitive branch needs 2 m/s forward, the stick on the side
  // the road wheels already point, and neither countersteer state.
  // Otherwise the target is the stick times the full lock.
  const bool narrow = vl_cs.z >= 2.0 && !front_cs && !rear_cs && !back_through_centre;
  const double surf_rate = std::clamp(surf_steer_rate_mult_, 0.35, 2.0);
  const double speed_scale = p_.steer_speed_scale;
  // Keep narrowed lock armed when turning in or driving straight at speed so
  // initial turn-in targets the speed-sensitive lock immediately.
  const double narrow_tgt = (narrow || (centered_straight && vl_cs.z >= 2.0 && !front_cs && !rear_cs)) ? 1.0 : 0.0;
  if (narrow || front_cs || rear_cs || vl_cs.z < 2.0 || dt <= 0.0) {
    pad_narrow_blend_ = narrow_tgt;
  } else {
    pad_narrow_blend_ += (narrow_tgt - pad_narrow_blend_) * std::min(1.0, dt / 0.05);
  }
  double target = stick * lerp(cap, lock, pad_narrow_blend_);
  double rate_use = 0.0;
  bool ramped = true;  // the countersteer rate sets the angular velocity directly
  const double v_len = length(vel_);
  const double s_lo = std::min(p_.steer_slow_speed, p_.steer_fast_speed);
  const double s_hi = std::max(p_.steer_slow_speed, p_.steer_fast_speed);
  const double speed_rate_scale =
      v_len >= s_hi ? p_.steer_fast_rate_scale
                    : (v_len <= s_lo ? 1.0
                                     : 1.0 + (p_.steer_fast_rate_scale - 1.0) * (v_len - s_lo) / (s_hi - s_lo));
  if (narrow) {
    // The turning rate scales with the curve's share of the lock at SlowSpeed
    // (the speed clamped to [SlowSpeed, FastSpeed]) and toward FastRateScale.
    const double denom = std::min(cap, steer_curve_at(p_.steer_slow_speed));
    const double share = denom > 0 ? std::min(cap, steer_curve_at(std::clamp(v_len, s_lo, s_hi))) / denom : 1.0;
    rate_use = p_.steer_rate * speed_scale * surf_rate * share * speed_rate_scale;
    // Holding the stick at full (0.976) at the narrowed lock, with the fronts
    // under 1.05 of their peak slip, lets the target creep past the curve at
    // up to SteerAngVelDynFindPeak. The extension clears when the stick
    // drops, and the target never backs off the current angle while held.
    const bool holding = std::fabs(stick) >= 0.976;
    if (holding) {
      if (std::fabs(steer_angle_) >= lock - rate_use * dt && std::fabs(front_slip) < 1.05) {
        rate_use = std::min(rate_use, p_.steer_dyn_find_peak_rate * speed_scale);
        steer_lock_ext_ += (target >= 0 ? 1.0 : -1.0) * rate_use * dt;
      }
    } else {
      steer_lock_ext_ = 0.0;
    }
    target = std::clamp(steer_lock_ext_ + target, -cap, cap);
    if (holding) {
      if (stick > 0 && target < steer_angle_) target = steer_angle_;
      else if (stick < 0 && target > steer_angle_) target = steer_angle_;
    }
    // SteerFrictionClamp: fronts past it on the angle's side hold the target
    // to the current angle (or MinMaxAngle).
    if (std::fabs(front_slip) >= p_.steer_friction_clamp && steer_angle_ * front_slip > 0) {
      const double m = std::max(std::fabs(steer_angle_), p_.steer_min_lock);
      target = std::clamp(target, -m, m);
    }
  } else {
    steer_lock_ext_ = 0.0;
    if (front_cs || rear_cs) {
      rate_use = p_.steer_countersteer_rate * speed_scale * surf_rate;
      ramped = false;
    } else {
      const bool outward = (steer_angle_ >= 0 && target > steer_angle_) || (steer_angle_ <= 0 && target < steer_angle_);
      rate_use = (outward ? p_.steer_rate : p_.straighten_rate) * speed_scale * surf_rate;
      if (!outward && raw.input_is_keyboard) rate_use *= 1.45;  // keyboard filter (engine)
    }
  }

  const double stick_abs = std::fabs(eff_stick);
  if (kb_countersteering) {
    const double kb_cs_lock = std::min(p_.max_steer, std::max(lock, 0.35));
    target = eff_stick * kb_cs_lock;
    rate_use = std::max(rate_use, p_.steer_countersteer_rate * 1.25);
    ramped = false;
  } else if (raw.input_is_keyboard && narrow) {
    rate_use *= kb_tap_rate_scale;
  }
  const bool helpers = assists_.engine_steer_assist;
  // Steering helper (engine extra, opt-in): in Assisted steering, a gentle
  // road/lane centring bias when road guidance is provided on Input, fading
  // out when the player applies deliberate lock.
  if (helpers && assists_.steering == 0 && raw.has_assist_lane && v_abs > 3.0) {
    const double speed_fade = ramp(v_abs, 3.0, 12.0);
    const double player_fade = 1.0 - 0.65 * stick_abs;
    const double raw_bias = 0.45 * raw.assist_heading_error_rad - 0.08 * raw.assist_lateral_offset_m;
    const double max_bias = 0.35 * lock;
    const double lane_bias = std::clamp(raw_bias, -max_bias, max_bias) * speed_fade * player_fade;
    target = std::clamp(target + lane_bias, -lock, lock);
  }
  // Steering helper (engine extra, opt-in; Simulation stays raw): when rear
  // slip exceeds ~6 deg at > 8 m/s, a bounded countersteer bias that blends
  // out when holding the handbrake or actively steering past it.
  bool cs_assist_active = false;
  if (helpers && assists_.steering <= 1 && vl_cs.z > 8.0 && (w_[2].contact || w_[3].contact)) {
    constexpr double kCsSlipStart = 6.0 * kPi / 180.0;
    constexpr double kCsSlipFull = 10.0 * kPi / 180.0;
    if (std::fabs(rear_slip_rad) > kCsSlipStart) {
      const double slip_fade = ramp(std::fabs(rear_slip_rad), kCsSlipStart, kCsSlipFull);
      const double spd_fade = ramp(vl_cs.z, 8.0, 14.0);
      const double hb_fade = 1.0 - std::clamp(handbrake_shaped_, 0.0, 1.0);
      const double gain = (assists_.steering == 0) ? 0.90 : 0.75;
      const double cs_bias = std::clamp(rear_slip_rad * gain, -0.35, 0.35) * slip_fade * spd_fade * hb_fade;
      if (std::fabs(cs_bias) > 1e-5) {
        double cs_target = target;
        if (target * cs_bias > 0.0) {
          if (std::fabs(cs_bias) > std::fabs(target)) cs_target = cs_bias;
        } else {
          const double opp_fade = 1.0 - std::clamp(stick_abs, 0.0, 1.0);
          cs_target = target + cs_bias * opp_fade;
        }
        const double cs_cap = std::min(p_.max_steer, std::max(lock, std::fabs(cs_bias)));
        target = std::clamp(cs_target, -cs_cap, cs_cap);
        cs_assist_active = true;
        rate_use = std::max(rate_use, p_.steer_countersteer_rate);
      }
    }
  }
  // Steering helper (engine extra, opt-in): in Normal/Assisted (and not
  // during handbrake drift initiation), when the fronts wash past peak
  // lateral slip, pull the target toward peak front grip.
  const bool countersteering = front_cs || rear_cs || cs_assist_active || kb_countersteering;
  if (helpers && assists_.steering != 2 && !countersteering && handbrake_shaped_ < 0.1 && v_abs > 5.0 &&
      stick_abs > 0.05) {
    const double mean_front_sa = 0.5 * (std::fabs(w_[0].slip_angle) + std::fabs(w_[1].slip_angle));
    if (mean_front_sa > 1.2) {
      const double peak_pull = std::clamp(1.2 / mean_front_sa, 0.78, 1.0);
      target *= peak_pull;
      rate_use = std::max(rate_use, p_.steer_dyn_find_peak_rate * speed_rate_scale);
    }
  }
  if (dt <= 0.0) return;
  const double err = target - steer_angle_;
  if (!ramped) {
    // The countersteer rate: straight to the target, no acceleration ramp.
    steer_ang_vel_ = rate_use * dt < std::fabs(err) ? (err >= 0 ? rate_use : -rate_use) : err / dt;
  } else {
    // The move: the angular velocity restarts from zero when the
    // error changes side, gains rate / SteerAccelTimeToMaxRate per second up
    // to the rate, and lands on the target rather than overshoot.
    const double accel = p_.steer_accel_time > 1e-6 ? rate_use / p_.steer_accel_time : 1e12;
    // Only reset angular velocity on a meaningful direction reversal (>~0.85 deg),
    // preventing speed-curve micro-fluctuations mid-corner from zeroing steer_ang_vel_.
    if ((steer_ang_vel_ > 0) != (err > 0) && std::fabs(err) > 0.015) steer_ang_vel_ = 0.0;
    steer_ang_vel_ = std::clamp(steer_ang_vel_ + (err >= 0 ? accel : -accel) * dt, -rate_use, rate_use);
    if (std::fabs(steer_ang_vel_) * dt > std::fabs(err)) steer_ang_vel_ = err / dt;
  }
  steer_angle_ += steer_ang_vel_ * dt;
}

double Vehicle::steer_full_lock() const {
  return (!ai_ && assists_.steering != 2 && p_.max_steer_filtered > 0) ? std::min(p_.max_steer, p_.max_steer_filtered)
                                                                       : p_.max_steer;
}

double Vehicle::steer_lock() const {
  const double max_a = steer_full_lock();
  if (ai_) return max_a;
  // The decoded lock law (Q69): the smaller of the lock and the car's curve
  // at |velocity|, clamped between min(MinMaxAngle, lock) and the lock. The
  // same in every steering mode.
  const double curve = steer_curve_at(length(vel_));
  return std::clamp(std::min(max_a, curve), std::min(p_.steer_min_lock, max_a), max_a);
}

void Vehicle::update_boost(double dt, double throttle, double rpm_now) {
  auto apply_dropoff = [](double f, double rpm_val, double r0, double r1, double s0, double s1) {
    if (f <= 1.0 || r0 == r1) return f;
    const double lo = std::min(r0, r1), span = std::fabs(r1 - r0);
    const double u = std::clamp((rpm_val - lo) / span, 0.0, 1.0);
    const double excess = f - 1.0;
    return lerp(s0 * excess + 1.0, s1 * excess + 1.0, u);
  };
  double f_boost = 1.0;
  if (p_.has_turbo) {
    // 80 ms kRevMatch hysteresis prevents brief rev-match throttle blips from
    // chattering the blow-off valve open/closed during gear changes.
    if (state_ == GearState::kRevMatch) {
      bov_revmatch_timer_ += dt;
    } else {
      bov_revmatch_timer_ = 0.0;
    }
    const bool hold_bov = (state_ == GearState::kRevMatch && bov_revmatch_timer_ < 0.08);
    if (!hold_bov) {
      if (throttle > 0.05) bov_open_ = false;
      else if (throttle < 0.01) bov_open_ = true;
    }
    const double p_eng = engine_omega_ * engine_torque_prev_;
    const double p_target = bov_open_ ? 0.0 : std::clamp(p_eng, 7457.0, 745700.0);
    const double tau = std::max(1e-3, p_.turbo_tau);
    turbo_power_ = std::clamp(turbo_power_ + ((p_target - turbo_power_) / tau) * dt, 0.0, p_.turbo_power_max);
    double b_target = p_.boost_min_psi;
    if (!bov_open_) {
      const double u_p = ramp(turbo_power_, p_.turbo_power_min, p_.turbo_power_max);
      b_target = lerp(p_.boost_min_psi, p_.boost_max_psi, u_p);
    }
    boost_psi_ += (b_target - boost_psi_) * std::min(1.0, 15.0 * dt);
    const double b_lo = std::min(p_.boost_min_psi, p_.boost_max_psi);
    const double b_hi = std::max(p_.boost_min_psi, p_.boost_max_psi);
    const double u_b = b_hi > b_lo ? std::clamp((boost_psi_ - b_lo) / (b_hi - b_lo), 0.0, 1.0) : 0.0;
    f_boost = lerp(p_.boost_scale_min, p_.boost_scale_max, u_b);
    f_boost = apply_dropoff(f_boost, rpm_now, p_.turbo_dropoff_rpm0, p_.turbo_dropoff_rpm1, p_.turbo_dropoff_scale0,
                            p_.turbo_dropoff_scale1);
  }
  double f_sc = 1.0;
  if (p_.has_supercharger) {
    const double u_rpm = std::clamp(rpm_now / std::max(1.0, p_.redline_rpm), 0.0, 1.0);
    const double b_wot = lerp(p_.sc_zero_psi, p_.sc_redline_psi, u_rpm);
    const double b_target = lerp(3.675, b_wot, std::clamp(throttle, 0.0, 1.0));
    sc_psi_ += (b_target - sc_psi_) * std::min(1.0, 15.0 * dt);
    const double b_lo = std::min(3.675, p_.sc_redline_psi);
    const double b_hi = std::max(3.675, p_.sc_redline_psi);
    const double u_sc = b_hi > b_lo ? std::clamp((sc_psi_ - b_lo) / (b_hi - b_lo), 0.0, 1.0) : 0.0;
    f_sc = lerp(std::min(1.0, p_.sc_scale_zero), p_.sc_scale_redline, u_sc);
    f_sc = apply_dropoff(f_sc, rpm_now, p_.sc_dropoff_rpm0, p_.sc_dropoff_rpm1, p_.sc_dropoff_scale0,
                         p_.sc_dropoff_scale1);
  }
  boost_factor_ = 1.0 + (f_sc - 1.0) + (f_boost - 1.0);
}

double Vehicle::engine_torque(double rpm, double throttle) const {
  throttle = std::clamp(throttle, 0.0, 1.0);
  double full;
  if (p_.torque_curve.empty()) {
    // The synthetic car's curve: rising from idle, flat 2,000-5,500 rpm,
    // falling to the redline.
    const double r = std::max(rpm, 0.0);
    full = r < 2000 ? 0.6 + 0.4 * r / 2000 : r > 5500 ? 1 - 0.3 * ramp(r, 5500, p_.redline_rpm) : 1.0;
  } else {
    // Sample i at i x TorqueCurveMaxRPM / (NumTorqueValues - 1).
    const double slots = p_.torque_curve_slots > 0 ? p_.torque_curve_slots : double(p_.torque_curve.size() - 1);
    const double x = std::max(rpm, 0.0) / (p_.torque_curve_max_rpm / slots);
    const size_t last = p_.torque_curve.size() - 1;
    if (x >= double(last)) full = p_.torque_curve[last];
    else {
      const size_t i = size_t(x);
      full = lerp(p_.torque_curve[i], p_.torque_curve[i + 1], x - double(i));
    }
  }
  // No limiter here: the original's rev limiter zeroes the throttle before
  // the engine update (Vehicle::substep), so the curve itself runs on past
  // the redline to TorqueCurveMaxRPM.
  const double wot = full * p_.torque_scale * boost_factor_ * torque_factor_;
  // SPEC-CAR-PHYSICS, Engine item 1 (confirmed): for ICE, c_closed ramps
  // linearly 0 -> -1.0 from 800 rpm to peak-power RPM, stays flat -1.0
  // through RedlineRPM, and ramps -1.0 -> -2.63 above RedlineRPM toward
  // TorqueCurveMaxRPM (below 800 rpm, small positive idle-assist 0.10 -> 0).
  const double r_low = 800.0;
  const double r_peak = std::min(peak_power_rpm_, p_.redline_rpm);
  double c_closed = 0.0;
  if (rpm < r_low) {
    c_closed = 0.10 * (1.0 - std::max(0.0, rpm) / r_low);
  } else if (rpm < r_peak) {
    c_closed = -(rpm - r_low) / std::max(1.0, r_peak - r_low);
  } else if (rpm <= p_.redline_rpm) {
    c_closed = -1.0;
  } else {
    const double over_span = p_.torque_curve_max_rpm - p_.redline_rpm;
    c_closed = over_span > 1.0 ? -1.0 - 1.63 * std::clamp((rpm - p_.redline_rpm) / over_span, 0.0, 1.0) : -2.63;
  }
  const double closed = c_closed * p_.engine_braking;
  return throttle * (wot - closed) + closed;
}

double Vehicle::hold_throttle() const {
  const double r = rpm(), w = engine_omega_ * p_.game_torque_scale;
  const double p0 = engine_torque(r, 0) * w, p1 = engine_torque(r, 1) * w;
  // The forward drag at the forward speed (the step's aero terms; the
  // surface's drag scale is the step's own and is left out here).
  const double v = rotate_inverse(rot_, vel_).z, va = std::fabs(v);
  double f;
  if (p_.aero_drag_long > 0) {
    const double hs = lerp(p_.high_speed_drag_s0, p_.high_speed_drag_s1,
                           ramp(va, p_.high_speed_drag_v0, p_.high_speed_drag_v1));
    const double c = v >= 0 ? p_.aero_drag_long * hs * draft_.body_drag + p_.aero_part_drag_front * draft_.front_drag +
                                  p_.aero_part_drag_rear * draft_.rear_drag
                            : p_.aero_drag_long * hs;
    f = c * damage_.aero_drag * va * va;
  } else {
    f = p_.drag_quadratic * va * va + p_.drag_constant * std::min(1.0, va);
  }
  const double pd = f * va, lo = std::min(p0, p1), hi = std::max(p0, p1);
  if (hi - lo < 1e-9) return pd > lo ? 1.0 : 0.0;
  return std::clamp((pd - lo) / (hi - lo), 0.0, 1.0);
}

void Vehicle::update_gearbox(double dt) {
  // SPEC-CAR-PHYSICS, Clutch and gearbox states. clutch_ is the engagement
  // (the spec's c is 1 - clutch_). Reverse pedal swap already ran upstream
  // of smoothing in shape_input when pedal_swap_ is active.
  const double v = speed();
  const int shifting_mode = ai_ ? 0 : assists_.shifting;  // 0 Auto, 1 Manual, 2 Manual+Clutch
  const bool in_rev_drive = shifting_mode == 0 && gear_ == -1 && target_gear_ == -1;
  const bool swapped = in_rev_drive && pedal_swap_;
  const double drive_pedal = (in_rev_drive && !swapped) ? shaped_.brake : shaped_.throttle;
  const double brake_pedal = (in_rev_drive && !swapped) ? shaped_.throttle : shaped_.brake;
  // Legacy synthetic throttle lag (off on real cars where boost_lag == 0).
  const double trigger = std::clamp(in_rev_drive ? raw_.brake : raw_.throttle, 0.0, 1.0);
  if (p_.boost_lag > 0 && trigger > spool_) spool_ += (trigger - spool_) * (1 - std::exp(-dt / p_.boost_lag));
  else spool_ = trigger;
  // A sputter forces the throttle to 0 (Q72).
  const double driver = sputter_cut_ ? 0.0 : p_.boost_lag > 0 ? std::min(drive_pedal, spool_) : drive_pedal;
  driver_throttle_ = driver;
  const double rpm_now = rpm();
  const double rpm_rate = (rpm_now - prev_rpm_) / dt;
  prev_rpm_ = rpm_now;
  const double idle = p_.idle_rpm, start = p_.launch_rpm, red = p_.redline_rpm;
  const int top = int(p_.gears.size());
  downshift_cooldown_ = std::max(0.0, downshift_cooldown_ - dt);
  const bool pinned = shifting_mode == 0 && gear_ >= 1 && gear_ < top && state_ == GearState::kEngaged &&
                      rpm_now >= p_.upshift_fraction * red && drive_pedal > 0.5 && raw_.brake < 0.08;
  redline_pin_timer_ = pinned ? redline_pin_timer_ + dt : std::max(0.0, redline_pin_timer_ - 2.0 * dt);
  auto out_rpm = [&] { return ratio(gear_) * input_omega() * kRpm; };  // the clutch output, signed
  state_time_ += dt;
  auto enter = [&](GearState s) {
    state_ = s;
    state_time_ = 0;
  };
  auto open = [&] {
    enter(GearState::kOpen);
    clutch_ = 0;
  };
  auto start_shift = [&](int target) { begin_gear_shift(target); };
  auto next_manual_gear = [&](int dir) {
    if (dir > 0) return gear_ == -1 ? 1 : (gear_ < top ? gear_ + 1 : gear_);
    if (dir < 0) return gear_ == 1 ? -1 : (gear_ > 1 ? gear_ - 1 : gear_);
    return gear_;
  };
  // Manual with Clutch (Shifting == 2, SPEC-CAR-PHYSICS, Manual with Clutch):
  // direct pedal engagement curve f_clutch, shift dwell, shift-without-clutch
  // penalty + slower engagement rate, RWD/AWD handbrake disconnect, stall timer,
  // and emergent clutch-kick.
  if (shifting_mode == 2) {
    pedal_swap_ = false;
    reverse_hold_time_ = 0;
    upshift_cooldown_ = 0;
    queued_manual_shift_ = 0;
    const double c_pedal = std::clamp(raw_.clutch, 0.0, 1.0);
    const double dead = std::clamp(p_.clutch_pedal_dead, 0.0, 0.9);
    const double f_clutch =
        std::pow(std::clamp((1.0 - c_pedal - dead) / (1.0 - dead), 0.0, 1.0), std::max(0.1, p_.clutch_torque_exp));
    if (raw_.shift != 0) {
      const int tgt = next_manual_gear(raw_.shift);
      const bool rev_ok = (tgt != -1 || std::fabs(v) < p_.reverse_select_speed) &&
                          (gear_ != -1 || tgt < 1 || v > -p_.reverse_select_speed);
      if (tgt != gear_ && rev_ok) {
        gear_before_ = gear_;
        gear_ = target_gear_ = tgt;
        locked_ = false;
        clutch_ = 0.0;
        if (c_pedal <= 0.8) {
          shifted_without_clutch_ = true;
          if (damage_.mechanical_damage) {
            trans_damage_ = std::clamp(trans_damage_ + p_.shift_without_clutch_damage, 0.0, 1.0);
            clutch_damage_ = std::clamp(clutch_damage_ + p_.shift_without_clutch_damage * 1.2, 0.0, 1.0);
          }
          manual_shift_dwell_ = std::max(0.0, p_.gear_shift_time * damage_.shift_time_scale + damage_.shift_time_add + 0.25 * trans_damage_);
        } else {
          shifted_without_clutch_ = false;
          manual_shift_dwell_ = std::max(0.0, 0.35 * p_.gear_shift_time * damage_.shift_time_scale + damage_.shift_time_add);
        }
      }
    }
    if (manual_shift_dwell_ > 0.0) {
      manual_shift_dwell_ = std::max(0.0, manual_shift_dwell_ - dt);
      clutch_ = 0.0;
      locked_ = false;
      stall_timer_ = 0;
      state_ = GearState::kGearChange;
      engine_throttle_ = driver;
      return;
    }
    const bool hb_disconnect = handbrake_shaped_ > 0.5 &&
                               (p_.layout == CarParams::Layout::kRear || p_.layout == CarParams::Layout::kAll);
    const double target_clutch = hb_disconnect ? 0.0 : f_clutch;
    if (c_pedal > 0.1 || hb_disconnect) {
      locked_ = false;
      stall_timer_ = 0;
    }
    double vel = shifted_without_clutch_ ? p_.clutch_vel_no_clutch : p_.clutch_max_vel;
    if (target_clutch > clutch_) {
      // Smooth bite-zone engagement when releasing the clutch pedal.
      const double bite_smooth = clutch_ < 0.70 ? lerp(0.55, 1.0, clutch_ / 0.70) : 1.0;
      vel *= bite_smooth;
    } else if (hb_disconnect) {
      vel = std::max(vel, p_.clutch_max_vel);
    }
    clutch_ = approach(clutch_, target_clutch, vel, dt);
    if (clutch_ >= 0.99 && target_clutch >= 0.99) shifted_without_clutch_ = false;
    // Stall detection: engaged in gear near/at idle with car stopped.
    if (clutch_ > 0.5 && rpm_now <= idle + 20.0 && std::fabs(v) < 1.0 && drive_pedal < 0.05) {
      stall_timer_ += dt;
      if (stall_timer_ >= p_.clutch_stall_timeout) {
        clutch_ = 0;
        locked_ = false;
        state_ = GearState::kOpen;
      }
    } else {
      stall_timer_ = 0;
      state_ = clutch_ > 0.05 ? GearState::kEngaged : GearState::kOpen;
    }
    engine_throttle_ = driver;
    return;
  }
  const bool in_shift = state_ == GearState::kClutchIn || state_ == GearState::kGearChange ||
                        state_ == GearState::kRevMatch || state_ == GearState::kClutchOut;

  double driven_r_num = 0, driven_r_den = 0;
  for (int i = 0; i < kWheels; ++i) {
    if (weight_[i] > 0 && p_.tyre_radius[i] > 0) {
      driven_r_num += weight_[i] * p_.tyre_radius[i];
      driven_r_den += weight_[i];
    }
  }
  const double avg_driven_radius = driven_r_den > 0 ? (driven_r_num / driven_r_den) : std::max(1e-3, p_.tyre_radius[2]);
  // Reference wheel omega never collapses to 0 when braking/handbrake locks driven wheels.
  auto ref_wheel_omega = [&]() {
    const double w_body = std::max(0.0, v) / std::max(1e-3, avg_driven_radius);
    return std::max(std::max(0.0, input_omega()), w_body);
  };
  auto rev_target_rpm = [&]() {
    return gear_ > 0 ? std::max(out_rpm(), ref_wheel_omega() * ratio(gear_) * kRpm) : std::fabs(out_rpm());
  };
  auto rev_request = [&] { return std::clamp((rev_target_rpm() - rpm_now) / 200, 0.0, 1.0); };
  auto auto_gear_for_speed = [&]() {
    const double w_ref = ref_wheel_omega();
    const double cap_rpm = p_.downshift_brake_fraction * red;
    int best = 1;
    for (int g = 1; g <= top; ++g) {
      best = g;
      if (w_ref * ratio(g) * kRpm <= cap_rpm) break;
    }
    return best;
  };
  // Manual (Shifting == 1): explicit shift requests, no auto-shifts or reverse swap.
  // Accept rapid taps during kClutchOut and buffer 1 shift during kClutchIn..kRevMatch
  // so double-downshifts into corners never drop, while guarding 1 -> R on reverse_select_speed.
  if (shifting_mode == 1) {
    pedal_swap_ = false;
    reverse_hold_time_ = 0;
    manual_hold_timer_ = 0;
    upshift_cooldown_ = 0;
    const bool can_manual_shift = !in_shift || state_ == GearState::kClutchOut;
    if (raw_.shift != 0 && !can_manual_shift) {
      queued_manual_shift_ = raw_.shift;
    }
    const int req_shift = can_manual_shift ? (raw_.shift != 0 ? raw_.shift : queued_manual_shift_) : 0;
    if (can_manual_shift && req_shift != 0) {
      queued_manual_shift_ = 0;
      const int tgt = next_manual_gear(req_shift);
      const bool rev_ok = (tgt != -1 || std::fabs(v) < p_.reverse_select_speed) &&
                          (gear_ != -1 || tgt < 1 || v > -p_.reverse_select_speed);
      if (tgt != gear_ && rev_ok) start_shift(tgt);
    }
  } else {
    // Semi-automatic (Shifting == 0, default): shifts automatically while letting
    // the player override gears with Shift Up / Shift Down paddles or keys, like
    // a real dual-clutch / paddle-shift transmission. Accept rapid paddle taps
    // during kClutchOut as well so double-downshifts into corners never drop.
    manual_hold_timer_ = std::max(0.0, manual_hold_timer_ - dt);
    upshift_cooldown_ = std::max(0.0, upshift_cooldown_ - dt);
    queued_manual_shift_ = 0;
    bool paddle_shifted = false;
    const bool can_paddle_shift = !in_shift || state_ == GearState::kClutchOut;
    if (!ai_ && can_paddle_shift && raw_.shift != 0) {
      const int tgt = next_manual_gear(raw_.shift);
      if (tgt != gear_) {
        if (tgt == -1) {
          if (std::fabs(v) < p_.reverse_auto_enter_speed && manual_hold_timer_ <= 0.0) {
            gear_before_ = gear_;
            gear_ = target_gear_ = -1;
            pedal_swap_ = true;
            reverse_hold_time_ = 0;
            manual_hold_timer_ = 0;
            upshift_cooldown_ = 0;
            open();
            paddle_shifted = true;
          }
        } else if (gear_ == -1 && tgt >= 1) {
          if (raw_.brake < 0.15) {
            gear_before_ = gear_;
            gear_ = target_gear_ = 1;
            pedal_swap_ = false;
            reverse_hold_time_ = 0;
            manual_hold_timer_ = 2.0;
            upshift_cooldown_ = 0;
            open();
            paddle_shifted = true;
          }
        } else if (tgt >= 1 && tgt <= top) {
          const double proj_rpm = std::max(0.0, input_omega()) * ratio(tgt) * kRpm;
          const bool safe_down = raw_.shift > 0 || proj_rpm <= 1.05 * red;
          if (safe_down) {
            pedal_swap_ = false;
            reverse_hold_time_ = 0;
            manual_hold_timer_ = (raw_.shift < 0) ? 2.5 : 2.0;
            upshift_cooldown_ = 0;
            start_shift(tgt);
            paddle_shifted = true;
          }
        }
      }
    }
    if (!in_shift && !paddle_shifted) {
      // Automatic reverse selection and pedal swap (SPEC-CAR-PHYSICS):
      // requires all four conditions simultaneously.
      const bool want_rev = gear_ >= 1 && raw_.brake > 0.5 && raw_.throttle == 0.0 && v < p_.reverse_select_speed &&
                            std::fabs(v) < std::min(p_.reverse_auto_enter_speed, 0.35);
      if (want_rev) {
        reverse_hold_time_ += dt;
        if (reverse_hold_time_ >= p_.shift_reverse_pause) {
          gear_before_ = gear_;
          gear_ = target_gear_ = -1;
          pedal_swap_ = true;
          rest_hold_ = false;
          rest_time_ = 0;
          // Release brakes on reverse entry and ramp swapped reverse gas via AccelDelaySpeed.
          shaped_.brake = 0;
          shaped_.throttle = ai_ ? std::clamp(raw_.brake, 0.0, 1.0)
                                 : approach(shaped_.throttle, std::clamp(raw_.brake, 0.0, 1.0), p_.throttle_rate, dt);
          reverse_hold_time_ = manual_hold_timer_ = upshift_cooldown_ = 0;
          open();
        }
      } else {
        reverse_hold_time_ = 0;
        const double exit_rev_thr = v > -1.0 ? 0.08 : 0.25;
        if (gear_ == -1 && raw_.throttle > exit_rev_thr && raw_.brake < 0.15) {
          pedal_swap_ = false;
          shaped_.brake = 0;
          shaped_.throttle = ai_ ? std::clamp(raw_.throttle, 0.0, 1.0)
                                 : approach(shaped_.throttle, std::clamp(raw_.throttle, 0.0, 1.0), p_.throttle_rate, dt);
          manual_hold_timer_ = 0.65;
          upshift_cooldown_ = 0;
          start_shift(1);  // exit reverse through kClutchIn -> kGearChange -> 1st
        } else if (gear_ == 0) {
          gear_ = target_gear_ = 1;
          pedal_swap_ = false;
          open();
        }
      }
    } else if (in_shift) {
      reverse_hold_time_ = 0;
    }
  }

  const bool hb_disconnect = handbrake_shaped_ > 0.5 &&
                             (p_.layout == CarParams::Layout::kRear || p_.layout == CarParams::Layout::kAll);
  switch (state_) {
    case GearState::kOpen: {
      clutch_ = 0;
      engine_throttle_ = driver;
      // In automatic mode with clutch open, always downshift to the right gear
      // for current vehicle/wheel speed (gear 1 when stopped/slow) so post-crash or
      // post-spin stops never get stuck in a high gear, while handbrake lockup at
      // speed never snaps to 1st.
      if (shifting_mode == 0 && gear_ > 1) {
        const int best = auto_gear_for_speed();
        if (best < gear_) gear_ = target_gear_ = gear_before_ = best;
      }
      // Gate re-engagement on !hb_disconnect so handbrake + throttle stays cleanly
      // open instead of ping-ponging kOpen <-> kLaunch at 60 Hz; use ref_wheel_omega()
      // for forward gears so rolling re-engagement after handbrake lockup enters
      // kRevMatch in the speed-appropriate gear instead of slamming into 1st.
      if (drive_pedal > 0.1 && brake_pedal < 0.1 && !hb_disconnect) {
        const double s0 = idle + 0.2 * (start - idle);
        const double rolling_rpm = std::max(out_rpm(), gear_ > 0 ? ref_wheel_omega() * ratio(gear_) * kRpm : 0.0);
        if (rolling_rpm > p_.launch_max_output_rpm) {
          gear_before_ = target_gear_ = gear_;  // rolling: match the engine, then close
          rev_matching_ = true;
          enter(GearState::kRevMatch);
        } else if (rpm_now > lerp(s0, start, drive_pedal)) {
          enter(GearState::kLaunch);
        }
      }
      break;
    }
    case GearState::kLaunch: {
      engine_throttle_ = driver;
      // Only a brake above 0.1 returns to open (SPEC-CAR-PHYSICS, Launch): a
      // lift keeps the servo, which at zero gas holds the engine at the low
      // target and closes onto the wheels (the turn circle coasts in first
      // with the clutch locked). The handbrake disconnect is Manual with
      // Clutch's.
      if (brake_pedal > 0.1 || hb_disconnect) {
        open();
        break;
      }
      if (shifting_mode == 0 && gear_ > 1) {
        const int best = auto_gear_for_speed();
        if (best < gear_) gear_ = target_gear_ = gear_before_ = best;
      }
      const double tau = std::min(1.0, state_time_ / p_.launch_fall_time);
      const double high = lerp(start + 0.2 * (red - start), idle + 0.3 * (start - idle), tau);
      const double low = lerp(idle + 0.2 * (start - idle), idle + 0.01 * (start - idle), tau);
      const double target = lerp(low, high, drive_pedal);
      launch_target_ = target;
      // dc/dt = gain x (target - (rpm + lookahead x rpm rate)) / target.
      const double c_rate = p_.launch_gain * (target - (rpm_now + p_.launch_lookahead * rpm_rate)) / std::max(1.0, target);
      clutch_ = std::clamp(clutch_ - c_rate * dt, 0.0, 1.0);
      double slip = 0, n = 0;
      for (int i = 0; i < kWheels; ++i)
        if (weight_[i] > 0) slip += std::fabs(w_[i].slip_ratio), n += 1;
      if (n > 0) slip /= n;
      if (out_rpm() > target && slip < p_.launch_exit_slip) {
        rev_matching_ = false;
        enter(GearState::kClutchOut);
      }
      break;
    }
    case GearState::kEngaged: {
      engine_throttle_ = driver;
      // Pulling the handbrake disconnects driven rear wheels (RWD/AWD) via open clutch
      // so rear lockup does not drag or stall the engine (SPEC-CAR-PHYSICS).
      if (handbrake_shaped_ > 0.5 &&
          (p_.layout == CarParams::Layout::kRear || p_.layout == CarParams::Layout::kAll)) {
        open();
        break;
      }
      clutch_ = approach(clutch_, 1, 1 / p_.clutch_out_time, dt);
      const double road_signed = gear_ > 0 ? std::max(out_rpm(), ref_wheel_omega() * ratio(gear_) * kRpm) : out_rpm();
      if (road_signed < 0.9 * idle) {
        if (shifting_mode == 0 && gear_ > 1) {
          const int best = auto_gear_for_speed();
          if (best < gear_) {
            gear_ = target_gear_ = gear_before_ = best;
            manual_hold_timer_ = 0;
            upshift_cooldown_ = 0;
          }
        }
        open();  // the engine would be dragged under idle (ours)
        break;
      }
      if (shifting_mode == 0) automatic_shift(drive_pedal, brake_pedal, rpm_rate);
      break;
    }
    case GearState::kClutchIn:
      engine_throttle_ = 0;  // the power cut
      locked_ = false;       // SPEC-CAR-PHYSICS: kClutchIn unlocks driveline immediately
      clutch_ = std::max(0.0, clutch_ - dt / std::max(1e-3, p_.clutch_in_time));
      if (clutch_ <= 0) enter(GearState::kGearChange);
      break;
    case GearState::kGearChange:
      engine_throttle_ = 0;
      clutch_ = 0;
      if (state_time_ >= p_.gear_shift_time * damage_.shift_time_scale + damage_.shift_time_add + 0.35 * trans_damage_ - 1e-9) {
        gear_ = target_gear_;  // the gear number changes at the end
        // Under WOT kickdown, skip intermediate gears when speed dropped into a lower band.
        if (shifting_mode == 0 && !ai_ && manual_hold_timer_ <= 0.0 && target_gear_ < gear_before_ && gear_ > 1 &&
            drive_pedal > 0.85 && brake_pedal <= 0.04) {
          const double lower_ref = ref_wheel_omega() * ratio(gear_ - 1) * kRpm;
          if (lower_ref < 0.72 * red) {
            const int best = std::min(gear_, auto_gear_for_speed());
            if (best < gear_) gear_ = target_gear_ = best;
          }
        }
        const double rolling_gc = std::max(out_rpm(), gear_ > 0 ? ref_wheel_omega() * ratio(gear_) * kRpm : 0.0);
        if (shifting_mode == 0 && gear_ >= 1 && rolling_gc < 0.9 * idle) {
          if (gear_ > 1) {
            const int best = auto_gear_for_speed();
            if (best < gear_) gear_ = target_gear_ = gear_before_ = best;
          }
          open();
        } else {
          rev_matching_ = gear_ < gear_before_;
          enter(GearState::kRevMatch);
        }
      }
      break;
    case GearState::kRevMatch:
      clutch_ = 0;
      engine_throttle_ = rev_request();
      // Hold rev-match for at least rev_match_time; extend when transmission/shift damage
      // slows synchronization until RPM converges or the damaged timeout elapses.
      if (state_time_ >= p_.rev_match_time - 1e-9 &&
          (std::fabs(rpm_now - std::clamp(rev_target_rpm(), idle, red)) <= 180.0 ||
           state_time_ >= p_.rev_match_time + damage_.shift_time_add + 0.25 * trans_damage_ - 1e-9)) {
        enter(GearState::kClutchOut);
      }
      break;
    case GearState::kClutchOut: {
      const double rolling_out_rpm = std::max(out_rpm(), gear_ > 0 ? ref_wheel_omega() * ratio(gear_) * kRpm : 0.0);
      if (rolling_out_rpm < 0.9 * idle && rev_matching_) {
        if (shifting_mode == 0 && gear_ > 1) {
          const int best = auto_gear_for_speed();
          if (best < gear_) gear_ = target_gear_ = gear_before_ = best;
        }
        open();
        break;
      }
      // Under WOT kickdown, chain consecutive downshifts during kClutchOut; braking
      // downshifts complete kClutchOut -> kEngaged sequentially before requesting the next gear.
      if (shifting_mode == 0 && !ai_ && manual_hold_timer_ <= 0.0 && gear_ > 1 && rev_matching_ &&
          state_time_ >= 0.04 && drive_pedal > 0.85 && brake_pedal <= 0.04) {
        const double lower = out_rpm() * ratio(gear_ - 1) / ratio(gear_);
        if (lower < 0.70 * red) {
          start_shift(gear_ - 1);
          break;
        }
      }
      clutch_ = std::min(1.0, clutch_ + dt / std::max(1e-3, p_.clutch_out_time));
      // Power comes back as the clutch closes: lerp(driver, the box's
      // request, c). Out of a launch the box asks for nothing of its own.
      // Never choke driver throttle when stopped/stalling.
      const double request =
          rev_matching_ ? std::max(rev_request(), out_rpm() < idle ? driver : 0.0) : driver;
      engine_throttle_ = lerp(driver, request, 1 - clutch_);
      if (clutch_ >= 1) {
        if (gear_ > 0 && gear_ < gear_before_) downshift_cooldown_ = 0.65;
        enter(GearState::kEngaged);
      }
      break;
    }
  }
  if (sputter_cut_) engine_throttle_ = 0.0;
}

void Vehicle::update_sputter(double dt) {
  // The damage update, each step. The rate is EngineDamageMaxSputtersPerSec (halved
  // outside Simulation damage) x (damage - start) / (1 - start), with the
  // damage clamped to 0..1; none at or below the start level. A draw from
  // the car's generator below rate x dt starts (or restarts) a sputter,
  // which cuts the throttle until 0.08 s have passed.
  const double max_rate = p_.sputter_max_per_sec * (damage_.sputter_full_rate ? 1.0 : 0.5);
  const double start = p_.sputter_start_damage;
  const double lo = std::min(start, 1.0), hi = std::max(start, 1.0);
  const double d = std::clamp(damage_.engine_damage, 0.0, 1.0);
  double rate = 0.0;
  if (d > lo) rate = d >= hi ? max_rate : (d - lo) / (hi - lo) * max_rate;
  sputter_rng_ = sputter_rng_ * 1103515245u + 12345u;
  const double u = double((sputter_rng_ >> 16) & 0x7fffu) * (1.0 / 32767.0);
  if (u < rate * dt) {
    sputter_time_ = 0.0;
    if (!sputter_active_) ++sputter_count_;
    sputter_active_ = true;
  }
  sputter_cut_ = false;
  if (sputter_active_) {
    if (sputter_time_ > 0.08) {
      sputter_active_ = false;
    } else {
      sputter_cut_ = true;
      sputter_time_ += dt;
    }
  }
}

void Vehicle::step(const Input& input, const Ground& ground) {
  Input eff_input = input;
  if (!ai_ && assists_.braking == 0 && eff_input.has_auto_brake_target) {
    apply_auto_brake(eff_input, speed(), eff_input.auto_brake_target_speed);
  }
  raw_ = eff_input;
  shape_input(eff_input, kStep);
  update_sputter(kStep);
  update_gearbox(kStep);
  abs_flag_ = false;
  tcs_flag_ = false;
  stm_flag_ = false;
  tcs_amount_ = 0;
  stm_amount_ = 0;
  strongest_ = {};
  const double dt = kStep / substeps_;
  any_dirt_ = false;
  for (int s = 0; s < substeps_; ++s) substep(dt, ground);
  time_ += kStep;
  // The AI's grip on dirt for the next step (SPEC-CAR-PHYSICS).
  const double speed = std::sqrt(vel_.x * vel_.x + vel_.y * vel_.y + vel_.z * vel_.z);
  if (any_dirt_ && speed > 0.5) {
    if (!on_dirt_) dirt_time_ = 0;
    on_dirt_ = true;
    dirt_time_ += kStep;
    const double yaw = std::fabs(ang_.y);
    const double k_yaw = std::clamp((yaw - 0.3) / 0.3, 0.0, 1.0);
    const double k_time = dirt_time_ <= 1 ? 1.0 : dirt_time_ >= 3 ? 0.5 : 1 - 0.25 * (dirt_time_ - 1);
    dirt_k_ = speed < 10 ? 1.0 : k_yaw * k_time;
  } else {
    on_dirt_ = false;
    dirt_k_ = 0;
  }
}

void Vehicle::substep(double dt, const Ground& ground) {
  const Vec3 up = rotate(rot_, {0, 1, 0});
  const Vec3 down = up * -1.0;
  const CarParams& p = p_;
  Vec3 force{};
  Vec3 torque{};

  // 1. Suspension and contact.
  Vec3 contact[kWheels]{}, normal[kWheels]{};
  double grip[kWheels]{}, rate[kWheels]{};
  SurfaceTyre surf[kWheels]{};
  int off = 0;
  double max_bump_rumble = 0;
  for (int i = 0; i < kWheels; ++i) {
    WheelState& w = w_[i];
    const int a = axle_of(i);
    const double radius = p.tyre_radius[i];
    const double axle_rest = p.axle_rest_length(a);
    const Vec3 hard_local{p.wheel_centres[i].x, p.wheel_centres[i].y + p.rest_length, p.wheel_centres[i].z};
    const Vec3 hard = pos_ + rotate(rot_, hard_local - com_local_);
    // Ackermann (ours: the spec has no steering geometry): each front wheel
    // points at one turn centre on the rear axle's line, steer_angle_ being
    // the angle of a wheel on the centre line. The original's slip heading
    // has the steer angle and the inner wheel's extra lock but no toe
    // (FEEL-03), so static toe (Forza convention: + = toe-out, - = toe-in)
    // is kept for drawing the wheel only.
    const double toe_sign = (i % 2 == 0) ? -1.0 : 1.0;
    w.toe = toe_sign * p.static_toe_rad[a];
    w.steer = 0.0;
    const double eff_steer = std::clamp(steer_angle_ + damage_.steer_pull_rad, -p.max_steer, p.max_steer);
    if (a == 0 && std::fabs(eff_steer) > 1e-9) {
      const double z_rear = 0.5 * (p.wheel_centres[2].z + p.wheel_centres[3].z);
      const double base = p.wheel_centres[i].z - z_rear;
      const double centre_x = base / std::tan(eff_steer);
      w.steer = std::atan(base / (centre_x - p.wheel_centres[i].x));
      if (w.steer * eff_steer < 0) w.steer += eff_steer > 0 ? kPi : -kPi;  // past 90 degrees
    }
    Hit hit;
    const double reach = p.probe_height + std::max(p.rest_length, axle_rest) + droop_[i] + radius;
    const Vec3 probe = hard - down * p.probe_height;
    double compression = -droop_[i];
    w.contact = up.y > 0.2 && ground.raycast(probe, down, reach, hit);
    // The original's wheel query (SPEC_QUESTIONS Q101): the wheel sweeps
    // its tyre sphere from the top of its travel (the bump stop plus the
    // tyre's own maximum compression) down to where it is. A face whose
    // normal is within 0.17 of perpendicular to the car's up axis does not
    // carry a wheel, and neither does a face the sphere at the top of the
    // sweep is already more than 0.3 m into: such a step is the body
    // spheres' to meet. The ray looks past a face it skips.
    bool accepted = false;
    for (int pass = 0; w.contact && pass < 5; ++pass) {
      const double c = axle_rest - (hit.distance - p.probe_height - radius);
      const double nu = dot(hit.normal, up);
      const double top = p.bump_travel[a] + kTyreMaxCompression;
      const double into = radius - (radius - c + top) * std::max(0.0, nu);
      if (nu >= kWheelMinNormalUp && into <= kWheelMaxStepInto) {
        accepted = true;
        break;
      }
      if (pass == 4) break;
      const double skip = hit.distance + 1e-3;
      if (skip >= reach) {
        w.contact = false;
        break;
      }
      Hit next;
      w.contact = ground.raycast(probe + down * skip, down, reach - skip, next);
      if (w.contact) next.distance += skip, hit = next;
    }
    if (!accepted) w.contact = false;
    w.surface = w.contact ? hit.surface : -1;
    if (w.contact) {
      compression = axle_rest - (hit.distance - p.probe_height - radius);
      if (compression < -droop_[i]) w.contact = false, compression = -droop_[i];
    }
    if (w.contact) {
      normal[i] = hit.normal;
      grip[i] = hit.grip;
      surf[i] = hit.tyre;
      if (hit.tyre.off_roadness > 0) any_dirt_ = true;
      contact[i] = probe + down * hit.distance;
      // Bumpiness height & gradient perturbation + rumble (COLLISION.md).
      // Keep the surface-entry jump out of damper differentiation so rolling
      // onto dirt/kerb perturbs spring load and normal without launching the
      // wheel via a 359 Hz derivative spike.
      double bump_h = 0;
      if (surf[i].bump_noise_type > 0 && surf[i].bump_scale != 0) {
        const BumpSample bs = eval_surface_bumpiness(surf[i], contact[i].x, contact[i].z);
        bump_h = std::clamp(bs.height, -0.05, 0.05);
        const Vec3 n_pert = normalized(normal[i] - Vec3{bs.dh_dx, 0, bs.dh_dz});
        if (dot(n_pert, normal[i]) > 0.1) normal[i] = n_pert;
      }
      max_bump_rumble = std::max(max_bump_rumble, 2.0 * surf[i].bump_rumble);
      // Hand-of-God trigger on water / trigger surfaces or below world floor Y.
      if (surf[i].is_hand_of_god || contact[i].y < p.water_floor_y) hand_of_god_ = true;
      // Springiness soft-ground contact (COLLISION.md): slew-clamped deflection
      // and 3-sample moving-average ring buffer, gated by NormDepSpringNormYCutoff
      // and NormDepSpringSpeedCutoff.
      const double body_spd = length(vel_);
      const bool spring_active = surf[i].is_springy && surf[i].spring_k > 0 &&
                                 normal[i].y >= surf[i].spring_norm_y_cutoff &&
                                 body_spd >= surf[i].spring_speed_cutoff;
      if (spring_active) {
        const double target_defl = std::max(0.0, compression) *
                                   std::clamp(p.spring_rate[a] / (p.spring_rate[a] + surf[i].spring_k * p.mass), 0.0, 0.8);
        const double slew = (target_defl > spring_defl_[i] ? std::max(0.5, surf[i].spring_comp_d)
                                                           : std::max(0.5, surf[i].spring_reb_d)) *
                            dt;
        spring_defl_[i] = std::clamp(target_defl, spring_defl_[i] - slew, spring_defl_[i] + slew);
        spring_ring_[i][spring_ring_pos_] = spring_defl_[i];
        const double smooth_defl = (spring_ring_[i][0] + spring_ring_[i][1] + spring_ring_[i][2]) / 3.0;
        compression -= smooth_defl;
      } else if (spring_defl_[i] > 0.0 ||
                 (spring_ring_[i][0] + spring_ring_[i][1] + spring_ring_[i][2]) > 1e-9) {
        // Smoothly decay soft-ground deflection even after leaving springy ground
        // so dirt -> tarmac exits never trigger a single-substep 359 Hz damper spike.
        const double reb_d = surf[i].is_springy ? std::max(0.5, surf[i].spring_reb_d) : 1.0;
        const double slew = reb_d * dt;
        spring_defl_[i] = std::max(0.0, spring_defl_[i] - slew);
        spring_ring_[i][spring_ring_pos_] = spring_defl_[i];
        const double smooth_defl = (spring_ring_[i][0] + spring_ring_[i][1] + spring_ring_[i][2]) / 3.0;
        compression -= smooth_defl;
      } else {
        spring_defl_[i] = 0;
        spring_ring_[i][spring_ring_pos_] = 0;
      }
      // Suspension rate from geometric compression; low-pass filter bump_h
      // before adding to spring compression so rapid surface noise stays damped.
      const double bump_alpha = 1.0 - std::exp(-dt / 0.025);
      bump_h_filt_[i] += (bump_h - bump_h_filt_[i]) * bump_alpha;
      rate[i] = (compression - prev_compression_[i]) / dt;
      prev_compression_[i] = compression;
      compression += bump_h_filt_[i];
    } else {
      if (spring_defl_[i] > 0.0 ||
          (spring_ring_[i][0] + spring_ring_[i][1] + spring_ring_[i][2]) > 1e-9) {
        spring_defl_[i] = std::max(0.0, spring_defl_[i] - 1.0 * dt);
        spring_ring_[i][spring_ring_pos_] = spring_defl_[i];
      }
      bump_h_filt_[i] *= std::exp(-dt / 0.025);
      // Slew airborne droop extension smoothly (~2.5 m/s) instead of snapping to full droop in 1 substep.
      compression = std::max(-droop_[i], prev_compression_[i] - 2.5 * dt);
      rate[i] = (compression - prev_compression_[i]) / dt;
      prev_compression_[i] = compression;
    }
    w.compression = compression;
    off += !w.contact;
    double load = 0;
    if (w.contact) {
      const double susp_s = damage_.suspension_scale[size_t(i)];
      double damper = rate[i] * (rate[i] > 0 ? p.bump_rate[a] : p.rebound_rate[a]) * susp_s;
      // The bump stop as the original's suspension force has it (Q101): a
      // wheel the ground pushes past its travel stops there, and the
      // overflow drives BumpstopStiffness. BumpstopDamping acts on the
      // contact point's closing speed along the ground's normal (not on the
      // differentiated compression, which a step turns into a spike) and
      // joins the damper before the damper's clamp. Nothing else caps it:
      // the query's 0.3 m step rule above bounds the overflow.
      double bump_spring = 0;
      double bump_damper = 0;
      if (compression > p.bump_travel[a]) {
        const double over = compression - p.bump_travel[a];
        const double raw_bump = p.bumpstop_rate[a] * over;
        // Cap single-wheel bumpstop catapult force so a one-sided curb/berm
        // compresses progressively without launching the car into a barrel roll.
        const double max_bump_force = 2.5 * p.mass * p.gravity;
        bump_spring = std::min(raw_bump, max_bump_force);
        const Vec3 v_contact = vel_ + cross(ang_, contact[i] - pos_);
        // Apply bumpstop compression & progressive rebound damping AFTER regular
        // damper_clamp so jump landings dissipate energy without pogo bounce.
        const double v_n = dot(v_contact, normal[i]);
        if (v_n < 0.0) {
          bump_damper = std::clamp(p.bumpstop_damping[a] * (-v_n), 0.0, 1.5 * p.mass * p.gravity);
        } else if (v_n > 0.0) {
          const double prog = std::clamp(over / 0.04, 0.25, 1.0);
          bump_damper =
              -std::clamp(0.65 * p.bumpstop_damping[a] * prog * v_n, 0.0, bump_spring + 0.5 * p.mass * p.gravity);
        }
      }
      damper = std::clamp(damper, -p.rebound_damper_clamp[a], p.damper_clamp[a]) + bump_damper;
      // The suspension itself stops at its travel; only the overflow goes
      // to the bump stop.
      const double travel = std::min(compression, p.bump_travel[a]);
      load = preload_[i] + p.spring_rate[a] * susp_s * travel + bump_spring + damper;
    }
    w.load = load;
    w.centre = {p.wheel_centres[i].x,
                p.wheel_centres[i].y - p.ride_height_delta[a] + std::min(compression, p.bump_travel[a]),
                p.wheel_centres[i].z};
  }
  spring_ring_pos_ = (spring_ring_pos_ + 1) % 3;
  surface_bump_rumble_ = max_bump_rumble;
  // Track surface steering caps (MaxSteeringLockCap in degrees), chase cam
  // spring multiplier, steer torque scale, and linear/angular drag across grounded wheels.
  // Hold last grounded surface multipliers for ~0.25 s over airborne crests and
  // slew smoothly (tau ~ 0.08 s) across surface transitions.
  double surf_linear_drag = 0.0, surf_angular_drag = 0.0;
  {
    double lock_rad_sum = 0.0, rate_sum = 0.0, cam_sum = 0.0, torque_sum = 0.0;
    double lin_sum = 0.0, ang_sum = 0.0;
    int gcount = 0;
    for (int i = 0; i < kWheels; ++i) {
      if (w_[i].contact) {
        // Retail SurfaceTypes.xml stores MaxSteeringLockCap in degrees (> 1.0);
        // 0 or legacy 1.0 default means uncapped.
        const double raw_cap = surf[i].max_steering_lock_cap;
        const double wheel_cap_rad =
            (raw_cap > 1.0) ? std::min(p.max_steer, raw_cap * (kPi / 180.0)) : p.max_steer;
        lock_rad_sum += wheel_cap_rad;
        rate_sum += surf[i].steering_rate_mult;
        cam_sum += (surf[i].chase_cam_spring_mult > 0.0 ? surf[i].chase_cam_spring_mult : 1.0);
        torque_sum += (surf[i].steer_torque_scale > 0.0 ? surf[i].steer_torque_scale : 1.0);
        lin_sum += std::max(0.0, surf[i].linear_drag - 0.05);
        ang_sum += std::max(0.0, surf[i].angular_drag - 0.15);
        ++gcount;
      }
    }
    const double slew_a = 1.0 - std::exp(-dt / 0.08);
    if (gcount > 0) {
      surf_airborne_timer_ = 0.0;
      const double tgt_lock = lock_rad_sum / double(gcount);
      const double tgt_rate = rate_sum / double(gcount);
      const double tgt_cam = cam_sum / double(gcount);
      const double tgt_torque = torque_sum / double(gcount);
      if (surf_steer_lock_cap_rad_ > 1e6) {
        surf_steer_lock_cap_rad_ = tgt_lock;
        surf_steer_rate_mult_ = tgt_rate;
        surf_chase_cam_spring_mult_ = tgt_cam;
        surf_steer_torque_scale_ = tgt_torque;
      } else {
        surf_steer_lock_cap_rad_ += (tgt_lock - surf_steer_lock_cap_rad_) * slew_a;
        surf_steer_rate_mult_ += (tgt_rate - surf_steer_rate_mult_) * slew_a;
        surf_chase_cam_spring_mult_ += (tgt_cam - surf_chase_cam_spring_mult_) * slew_a;
        surf_steer_torque_scale_ += (tgt_torque - surf_steer_torque_scale_) * slew_a;
      }
      surf_linear_drag = lin_sum / double(kWheels);
      surf_angular_drag = ang_sum / double(kWheels);
    } else {
      surf_airborne_timer_ += dt;
      if (surf_airborne_timer_ > 0.25) {
        const double tgt_lock = p.max_steer;
        if (surf_steer_lock_cap_rad_ > 1e6) {
          surf_steer_lock_cap_rad_ = tgt_lock;
        } else {
          surf_steer_lock_cap_rad_ += (tgt_lock - surf_steer_lock_cap_rad_) * slew_a;
        }
        surf_steer_rate_mult_ += (1.0 - surf_steer_rate_mult_) * slew_a;
        surf_chase_cam_spring_mult_ += (1.0 - surf_chase_cam_spring_mult_) * slew_a;
        surf_steer_torque_scale_ += (1.0 - surf_steer_torque_scale_) * slew_a;
      }
    }
  }
  // Anti-roll bars: equal and opposite on an axle's two grounded wheels.
  for (int a = 0; a < 2; ++a) {
    const int l = 2 * a, r = 2 * a + 1;
    if (!w_[l].contact || !w_[r].contact) continue;
    const double f = p.antiroll_rate[a] * (w_[l].compression - w_[r].compression) +
                     p.antiroll_damping[a] * (rate[l] - rate[r]);
    w_[l].load += f;
    w_[r].load -= f;
  }
  for (auto& w : w_) w.load = std::max(0.0, w.load);

  const double g_scale = off == kWheels ? p.airborne_gravity_scale : std::pow(p.per_tyre_off_gravity_scale, off);
  force.y -= p.mass * p.gravity * g_scale;

  // 2. Brakes with ABS / No-ABS and STM (SPEC-CAR-PHYSICS, Brakes, ABS, STM).
  // The rev limiter (SPEC_QUESTIONS Q341), ahead of everything that reads
  // the throttle as in the original's drivetrain pre-step: above the cut
  // speed, halfway from RedlineRPM to TorqueCurveMaxRPM, it re-arms with its
  // timer at 0; while armed it holds the engine's throttle at 0 until the
  // timer passes 0.04 s. There is no rpm release.
  if (engine_omega_ * kRpm > rev_cut_rpm()) {
    rev_cut_active_ = true;
    rev_cut_timer_ = 0.0;
  }
  bool rev_cut_now = false;
  if (rev_cut_active_) {
    if (rev_cut_timer_ > 0.04) {
      rev_cut_active_ = false;
    } else {
      rev_cut_timer_ += dt;
      rev_cut_now = true;
    }
  }
  const double drive_in = rev_cut_now ? 0.0 : engine_throttle_;
  applied_throttle_ = drive_in;
  const bool auto_swap = (!ai_ && assists_.shifting == 0) || ai_;
  const double brake_in =
      (auto_swap && gear_ == -1 && target_gear_ == -1 && !pedal_swap_) ? shaped_.throttle : shaped_.brake;
  const bool abs_on = ai_ ? p.abs : (p.abs && assists_.braking != 2);
  const bool abs_off_boost = !ai_ && !abs_on;
  // Direct BrakeInputScale curve with NO / 0.81 normalization when using
  // per-car brake_const; synthetic fallback normalizes by kBrakeOut[3].
  double brake_curve_raw = 0;
  if (brake_in > 0) {
    for (int k = 0; k < 3; ++k) {
      if (brake_in <= p.brake_input_in[k + 1] || k == 2) {
        brake_curve_raw = lerp(p.brake_input_out[k], p.brake_input_out[k + 1],
                               ramp(brake_in, p.brake_input_in[k], p.brake_input_in[k + 1]));
        break;
      }
    }
  }
  const double decel_scale = p.use_per_car_brakes && !ai_ ? decel_table_at(speed()) : 1.0;
  const double brake_frac = p.use_per_car_brakes
                                ? (ai_ ? brake_in : brake_curve_raw * decel_scale)
                                : (ai_ ? brake_in * p.ai_brake_scale
                                       : brake_curve_raw / std::max(1e-6, p.brake_input_out[3]));
  // Stability control (STM, SPEC-CAR-PHYSICS, Stability control): asymmetric
  // outside-of-slide brake demand when moving forward above StabilityManageSpeed.
  double stm_wheel_delta[kWheels]{};
  // The AI-driven car runs it with the AI's window, [1.0, 2.0] (interim,
  // Q122: the decoded code has the AI's window; whether the AI's car has
  // STM on is open).
  const double stm_min = ai_ ? 1.0 : p.stm_slip_min, stm_max = ai_ ? 2.0 : p.stm_slip_max;
  if ((ai_ || assists_.stability_control) && speed() >= 0) {
    double surf_scale = 0;
    int grounded = 0;
    for (int i = 0; i < kWheels; ++i)
      if (w_[i].contact) surf_scale += surf[i].tcs_speed_scale, ++grounded;
    surf_scale = grounded > 0 ? surf_scale / grounded : 1.0;
    const double v_thresh = p.stm_speed_mph * 0.44704 * surf_scale;
    const double v2 = dot(vel_, vel_);
    if (v2 >= v_thresh * v_thresh) {
      const double mean_rear_sa = 0.5 * (w_[2].slip_angle + w_[3].slip_angle);
      if (std::fabs(mean_rear_sa) >= stm_min) {
        const double amt =
            std::clamp((std::fabs(mean_rear_sa) - stm_min) / std::max(1e-3, stm_max - stm_min), 0.0, 1.0);
        stm_flag_ = true;
        stm_amount_ = std::max(stm_amount_, amt);
        if (mean_rear_sa > 0) {
          stm_wheel_delta[1] = stm_wheel_delta[3] = amt;
          stm_wheel_delta[0] = stm_wheel_delta[2] = -0.5 * amt;
        } else {
          stm_wheel_delta[0] = stm_wheel_delta[2] = amt;
          stm_wheel_delta[1] = stm_wheel_delta[3] = -0.5 * amt;
        }
      }
    }
  }
  const double stick = std::fabs(shaped_.steer);
  const double G = ratio(gear_);
  double brake[kWheels]{};
  bool slowing[kWheels]{};
  const int hist_n = std::clamp(p.abs_smoothing, 1, 8);
  for (int i = 0; i < kWheels; ++i) {
    WheelState& w = w_[i];
    const int a = axle_of(i);
    // Cap STM wheel brake contribution near -0.9 slip even when ABS is Off so
    // stability control never locks the outside wheel solid mid-slide.
    double stm_delta = stm_wheel_delta[i];
    if (!abs_on && stm_delta > 0.0 && w.contact) {
      double mean_s = 0.0;
      for (int k = 0; k < hist_n; ++k) mean_s += slip_hist_[i][k];
      mean_s /= double(hist_n);
      const double slip_cur = std::min(w.slip_ratio, mean_s);
      if (slip_cur < -0.75) {
        const double stm_cap_scale = std::clamp((0.9 - (-slip_cur)) / 0.15, 0.0, 1.0);
        stm_delta *= stm_cap_scale;
      }
    }
    double frac = std::clamp(brake_frac + stm_delta, 0.0, 1.0);
    const bool no_abs_reg = !abs_on && !ai_ && brake_in >= p.no_abs_brake_travel;
    if ((abs_on || no_abs_reg) && frac > 0) {
      if (abs_timer_[i] <= 0 && w.contact) {
        double mean = 0;
        for (int k = 0; k < hist_n; ++k) mean += slip_hist_[i][k];
        mean /= hist_n;
        double release = 1.0;
        double dur = p.abs_duration;
        if (ai_) {
          release = p.abs_ai_release;
          dur = kStep;
        } else if (abs_on) {
          release = a == 0 ? lerp(p.abs_front_no_steer, p.abs_front_full_steer, stick)
                           : lerp(p.abs_rear_no_steer, p.abs_rear_full_steer, stick);
        } else {
          release = a == 0 ? lerp(p.no_abs_front_no_steer, p.no_abs_front_full_steer, stick)
                           : lerp(p.no_abs_rear_no_steer, p.no_abs_rear_full_steer, stick);
          dur = p.no_abs_disable_time;
        }
        if (mean < -release) abs_timer_[i] = dur > 0 ? dur : dt;
      }
      if (abs_timer_[i] > 0) {
        abs_scale_[i] = 0.0;
        frac = 0.0;
        if (abs_on) abs_flag_ = true;
      } else if (abs_scale_[i] < 1.0) {
        const double rec = (p.wheel_inertia / std::max(0.1, p.tyre_radius[i])) / 2.4516625;
        abs_scale_[i] = std::min(1.0, abs_scale_[i] + rec);
        frac *= abs_scale_[i];
      }
    } else {
      abs_scale_[i] = 1.0;
    }
    if (abs_timer_[i] > 0) abs_timer_[i] -= dt;
    w.brake = frac;
    const bool has_axle_brk = (damage_.brake_power_axle[0] < 0.9999 || damage_.brake_power_axle[1] < 0.9999);
    const double axle_brk_mod =
        std::clamp(has_axle_brk ? damage_.brake_power_axle[size_t(a)] : damage_.brake_power, 0.25, 1.0);
    const double rear_hb_mod =
        std::clamp(has_axle_brk ? damage_.brake_power_axle[1] : damage_.brake_power, 0.25, 1.0);
    if (p.use_per_car_brakes) {
      double t_trace = frac * brake_const_[a] * axle_brk_mod;
      if (a == 1 && handbrake_shaped_ > 0) t_trace += handbrake_const_ * handbrake_shaped_ * rear_hb_mod;
      brake[i] = p.mass * (kKgf / 4.0) * p.tyre_radius[i] * t_trace;
    } else {
      brake[i] = frac * (a == 0 ? p.front_brake_torque : p.rear_brake_torque) * axle_brk_mod;
      if (a == 1 && shaped_.handbrake) brake[i] += p.handbrake_torque * rear_hb_mod;
    }
    const double eng_est = clutch_ > 0.05 ? engine_torque(rpm(), drive_in) : 0.0;
    slowing[i] = brake_frac > 0 || brake[i] > 0 || eng_est * G * weight_[i] * w.omega < 0;
  }

  // 3. Tyres: forces at the current wheel speeds, with the longitudinal
  // force's slope against wheel speed for a linearised-implicit spin update.

  Vec3 fwd[kWheels]{}, lat[kWheels]{};
  double vx[kWheels]{}, vy[kWheels]{}, fx0[kWheels]{}, fy[kWheels]{}, slope[kWheels]{};
  auto tyre = [&](int i, double omega, double* fx_out, double* fy_out, double* sx_out, double* sy_out) {
    const int a = axle_of(i);
    const double n = w_[i].load, kgf = n / kKgf, stretch = p.sidewall_stretch[a];
    const double sig_pk = std::max(1e-4, p.longitudinal.peak_slip(kgf, stretch));
    const double alpha_pk = std::clamp(p.lateral.peak_slip(kgf, stretch), p.lateral_peak_min_deg, p.lateral_peak_max_deg);
    // An off-road surface moves the normalising peak towards its own; the
    // curve is still read at the road's (SPEC-CAR-PHYSICS, Off-road surfaces).
    const double alpha_norm = alpha_pk + surf[i].off_roadness * (surf[i].off_road_peak_sa - alpha_pk);
    const double denom = std::max(std::fabs(vx[i]), p.slip_speed_floor);
    const double slip_v = omega * p.tyre_radius[i] - vx[i];
    const bool brk_slip = std::fabs(vx[i]) > 1e-4 ? (slip_v * vx[i] < 0.0) : (brake[i] > 0.0 || slowing[i]);
    const double sigma = slip_v / slip_denom(denom, brk_slip || rest_hold_, p);
    // Below the floor speed the angle becomes the linear term v_y / v_min.
    const double alpha = std::atan2(vy[i], denom) * 180 / kPi;
    double sx = sigma / sig_pk;
    const double sy = alpha / std::max(alpha_norm, 1e-3);
    // Optional RWD Launch Assist: damp forward-spin slip toward 1.7 over 5..11 m/s when straight.
    if (!ai_ && p.enable_rwd_launch_assist && p.layout == CarParams::Layout::kRear && a == 1 && sx > 1.7 && omega > 0) {
      const double sf = 1.0 - std::min(1.0, std::fabs(steer_angle_) / std::max(1e-3, p.max_steer));
      sx = lerp(sx, 1.7, sf * ramp(length(vel_), 5.0, 11.0));
    }
    const double s = std::max(std::sqrt(sx * sx + sy * sy), 1e-4);
    // Each curve times its row's FrictionScale, blended by load, times the
    // width scale.
    const double mu_x = p.longitudinal.value(s * sig_pk, kgf, stretch, p.long_curve_scale) * p.width_scale[a];
    const double mu_y = p.lateral.value(s * alpha_pk, kgf, stretch, p.lat_curve_scale) * p.width_scale[a];
    const double rear = a == 1 ? surf[i].rear_grip : 1.0;
    // SPEC-CAR-PHYSICS, Handbrake: multiply rear k_x and k_y by the surface's
    // HandbrakeGripMultiplier while the handbrake is held.
    const double hb_grip =
        (a == 1 && handbrake_shaped_ > 0.0) ? lerp(1.0, surf[i].handbrake_grip, handbrake_shaped_) : 1.0;
    // AI dirt grip excess (rear 1.1x front), added to ai_grip_ and clamped [0, 2].
    const double dirt = ai_ && dirt_rule_ ? (a == 0 ? 0.5 : 0.55) * dirt_k_ : 0.0;
    const double ai = std::clamp(ai_grip_[a] + dirt, 0.0, 2.0);
    // Braking scale only when slip opposes motion (not forward wheelspin during rev cuts).
    double kx = grip[i] * rear * hb_grip * ai * p.long_scale[a] * p.long_misc_scale * p.tire_mod_friction_scale *
                damage_.tyre_grip[size_t(i)];
    kx *= brk_slip ? (p.brake_friction_scale * (abs_off_boost ? p.abs_off_braking_friction_scale : 1.0))
                   : lerp(p.accel_scale0, p.accel_scale1, ramp(std::fabs(vx[i]), p.accel_speed0, p.accel_speed1)) *
                         (1.0 - 0.043 * sliding_state_[i]);
    double ky = grip[i] * rear * hb_grip * ai * p.lat_scale[a] * p.lat_compound_scale * p.long_misc_scale *
                p.tire_mod_friction_scale * damage_.tyre_grip[size_t(i)];
    // Straight-line listing fix boosts the trailing axle (rear forward, front reverse).
    if (vx[i] >= 0.0 ? a == 1 : a == 0) {
      const double g = lerp(p.rear_fix_scale, 1.0, ramp(std::fabs(sy), p.fix_slip0, p.fix_slip1));
      const double d = ramp(std::fabs(steer_angle_) * 180 / kPi, p.fix_steer0, p.fix_steer1);
      ky *= g + d * (1 - g);
    }
    const double s_lat = (vx[i] < 0.0 && a == 0 && std::fabs(sx) > 1.0) ? std::hypot(1.0, sy) : s;
    if (fx_out) *fx_out = mu_x * (sx / s) * n * kx;
    if (fy_out) *fy_out = -mu_y * (sy / s_lat) * n * ky;
    if (sx_out) *sx_out = sx;
    if (sy_out) *sy_out = sy;
  };
  for (int i = 0; i < kWheels; ++i) {
    WheelState& w = w_[i];
    if (!w.contact || w.load <= 0) {
      w.slip_ratio = w.slip_angle = 0;
      continue;
    }
    const Vec3 heading_local{std::sin(w.steer), 0, std::cos(w.steer)};
    Vec3 f = rotate(rot_, heading_local);
    fwd[i] = normalized(f - normal[i] * dot(f, normal[i]));
    lat[i] = normalized(cross(normal[i], fwd[i]));  // +x on flat ground with fwd +z
    const Vec3 v_contact = vel_ + cross(ang_, contact[i] - pos_);
    vx[i] = dot(v_contact, fwd[i]);
    vy[i] = dot(v_contact, lat[i]);
    tyre(i, w.omega, &fx0[i], &fy[i], &w.slip_ratio, &w.slip_angle);
    const double d_omega = 1e-3 * std::max(1.0, std::fabs(w.omega));
    double fx1 = 0;
    tyre(i, w.omega + d_omega, &fx1, nullptr, nullptr, nullptr);
    slope[i] = std::max(0.0, (fx1 - fx0[i]) / d_omega);
  }
  for (int i = 0; i < kWheels; ++i) slip_hist_[i][slip_pos_] = w_[i].slip_ratio;
  slip_pos_ = (slip_pos_ + 1) % hist_n;

  // 4. Drivetrain: the engine, the clutch and the wheels. A locked clutch's
  // torque is solved so the engine and the diff-weighted wheel speed stay
  // together; past its capacity it slips at the capacity. GameTorqueScale
  // scales only the drive torque passed to the wheels (not T_engine or
  // open-clutch engine acceleration).
  // Traction control (TCS, SPEC-CAR-PHYSICS, Traction control): engine torque
  // cut (1 - tcs_amount) and launch wheel-omega trim when driven slip exceeds
  // the speed/steer/yaw-adjusted target.
  double tcs_cut_target = 1.0;
  double tcs_avg_slip = 0.0;
  const bool tcs_enabled = ai_ || assists_.traction_control;
  // The AI-driven car runs it with the ...AI keys and a takeoff slip of 1.0
  // (Q122: on the oracle lap the title's TCS amount was non-zero under the
  // AI).
  if (tcs_enabled && drive_in > 0.05 && G != 0) {
    double sum_sr = 0, sum_sa = 0, sum_surf = 0;
    int n_drv = 0;
    for (int i = 0; i < kWheels; ++i) {
      if (weight_[i] > 0 && w_[i].contact) {
        sum_sr += std::max(0.0, w_[i].slip_ratio * (G > 0 ? 1.0 : -1.0));
        sum_sa += std::fabs(w_[i].slip_angle);
        sum_surf += surf[i].tcs_speed_scale;
        ++n_drv;
      }
    }
    if (n_drv > 0) {
      const double avg_sr = sum_sr / n_drv;
      const double avg_sa = sum_sa / n_drv;
      const double avg_surf = sum_surf / n_drv;
      tcs_avg_slip = avg_sr;
      const double fric_diff = ai_ ? p.tcs_fric_diff_ai : p.tcs_fric_diff;
      const double v_thresh = (ai_ ? p.tcs_speed_mph_ai : p.tcs_speed_mph) * 0.44704 * avg_surf;
      const double v_mag = std::sqrt(dot(vel_, vel_));
      const double s_takeoff = ai_ ? 1.0 : p.tcs_slip_takeoff;
      const double u_speed = ramp(v_mag, 0.85 * v_thresh, 1.15 * v_thresh);
      const double s_base = lerp(s_takeoff, p.tcs_slip_moving, u_speed);
      const double steer_scale =
          p.layout == CarParams::Layout::kAll
              ? (ai_ ? p.tcs_steer_scale_awd_ai : p.tcs_steer_scale_awd)
              : p.layout == CarParams::Layout::kFront ? (ai_ ? p.tcs_steer_scale_fwd_ai : p.tcs_steer_scale_fwd)
                                                      : (ai_ ? p.tcs_steer_scale_rwd_ai : p.tcs_steer_scale_rwd);
      const double s_target = s_base * lerp(1.0, steer_scale, std::clamp(avg_sa, 0.0, 1.0)) + fric_diff * avg_surf;
      // Yaw angle fade over [YawMinAngleForTCS, YawMaxAngleForTCS].
      const Vec3 fwd_w = rotate(rot_, {0, 0, 1});
      const double sp_xz = std::hypot(vel_.x, vel_.z);
      double yaw_fade = 1.0;
      if (sp_xz > 1.0) {
        const double dot_fv = fwd_w.x * vel_.x + fwd_w.z * vel_.z;
        const double cos_y = std::clamp((G < 0 && dot_fv < 0.0 ? -dot_fv : dot_fv) / sp_xz, -1.0, 1.0);
        const double yaw_deg = std::acos(cos_y) * 180.0 / kPi;
        yaw_fade = 1.0 - ramp(yaw_deg, p.tcs_yaw_min_deg, p.tcs_yaw_max_deg);
      }
      const double amt =
          std::clamp((avg_sr - s_target) / std::max(0.1, fric_diff), 0.0, 1.0) * yaw_fade;
      tcs_cut_target = 1.0 - amt;
    }
  }
  if (!tcs_enabled) {
    tcs_cut_state_ = 1.0;
  } else {
    // Rate-limit TCS cut (fast ~15 ms attack, smoother ~45 ms recovery) to
    // eliminate 359 Hz torque chatter without delaying wheelspin intervention.
    const double tau_tcs = (tcs_cut_target < tcs_cut_state_) ? 0.015 : 0.045;
    tcs_cut_state_ += (tcs_cut_target - tcs_cut_state_) * std::min(1.0, dt / tau_tcs);
    tcs_cut_state_ = std::clamp(tcs_cut_state_, 0.0, 1.0);
  }
  const double tcs_cut = tcs_cut_state_;
  const double tcs_eff_amt = std::max(1.0 - tcs_cut_target, 1.0 - tcs_cut);
  if (tcs_enabled && tcs_eff_amt >= 0.1) tcs_flag_ = true;
  if (tcs_enabled) tcs_amount_ = std::max(tcs_amount_, tcs_eff_amt);

  // Feed pre-rev-cut throttle to update_boost() so 40 ms rev-limiter cuts do
  // not open the BOV and dump boost, and feed pre-TCS torque into turbine spool.
  update_boost(dt, engine_throttle_, rpm());
  const double local_clutch_cap = 1.0 - 0.55 * std::clamp(clutch_damage_, 0.0, 1.0);
  const double eff_clutch_cap = std::min(std::clamp(damage_.clutch_capacity, 0.25, 1.0), local_clutch_cap);
  const double cap = G != 0 ? p.clutch_max_torque * p.clutch_torque_factor * eff_clutch_cap * clutch_ : 0;
  const double je = p.engine_inertia;
  const double te_raw = engine_torque(rpm(), drive_in);
  const double te = te_raw > 0 ? te_raw * tcs_cut * damage_.engine_torque : te_raw;
  const double te_spool = rev_cut_now ? engine_torque(rpm(), engine_throttle_) : te_raw;
  engine_torque_prev_ = te_spool > 0 ? te_spool * damage_.engine_torque : te_spool;
  const double reflected = G != 0 ? p.gearbox_inertia * G * G + p.driveline_inertia * p.final_drive * p.final_drive : 0;
  double j_eff[kWheels]{}, resist[kWheels]{}, brake_eff[kWheels]{};
  const double v_fwd_abs = std::fabs(speed());
  for (int i = 0; i < kWheels; ++i) {
    // The tyre's torque back on the wheel is F_x x r (SPEC-CAR-PHYSICS);
    // align braking torque between resist[i] and the spin update via the
    // clamp(omega / pi, -1, 1) ramp while keeping full static hold at rest
    // and during rear handbrake lockup.
    const bool static_hold = rest_hold_ || (v_fwd_abs <= 0.25 && std::fabs(w_[i].omega) <= 0.25) ||
                             (axle_of(i) == 1 && handbrake_shaped_ > 0.5 && std::fabs(w_[i].omega) < kPi);
    const double brk_ramp = std::clamp(w_[i].omega / kPi, -1.0, 1.0);
    brake_eff[i] = static_hold ? brake[i] : std::fabs(brk_ramp) * brake[i];
    j_eff[i] = p.wheel_inertia + reflected * weight_[i] + dt * p.tyre_radius[i] * slope[i];
    resist[i] = p.tyre_radius[i] * fx0[i] + (static_hold ? sign(w_[i].omega) * brake[i] : brk_ramp * brake[i]);
  }
  // Locked clutch: (J_w + G^2 J_e) a_w = GameTorqueScale * G * T_e - R,
  // preserving full reflected engine inertia G^2 J_e while scaling T_e by
  // GameTorqueScale (SPEC-CAR-PHYSICS, Engine item 5).
  const double slip = engine_omega_ - G * input_omega();
  auto solve_clutch = [&](const double lsd_in[kWheels], double& tc_out, double& tc_ws_out, bool& lock_out) {
    double num = (p.game_torque_scale * te) / je, den = 1.0 / je;
    for (int i = 0; i < kWheels; ++i) {
      const double r_eff = resist[i] - lsd_in[i];
      num += G * weight_[i] * r_eff / j_eff[i];
      den += G * G * weight_[i] * weight_[i] / j_eff[i];
    }
    const double t_lock_ws = num / den;  // equivalent engine-side torque * GameTorqueScale
    const double t_lock = t_lock_ws / std::max(1e-6, p.game_torque_scale);
    tc_out = 0.0;
    tc_ws_out = 0.0;
    lock_out = false;
    if (cap > 0) {
      // Compare ClutchMaxTorque against unscaled engine-side torque t_lock
      // (SPEC-CAR-PHYSICS) so GameTorqueScale > 1 never chatters and < 1 never
      // inflates clutch capacity.
      if ((locked_ || std::fabs(slip) < 0.5) && std::fabs(t_lock) <= cap) {
        tc_out = t_lock;
        tc_ws_out = t_lock_ws;
        lock_out = true;
      } else {
        tc_out = (slip != 0 ? sign(slip) : sign(t_lock)) * cap;
        tc_ws_out = tc_out * p.game_torque_scale;
      }
    }
  };
  double lsd[kWheels]{};
  double tc = 0.0, tc_wheel_side = 0.0;
  bool lock_now = false;
  solve_clutch(lsd, tc, tc_wheel_side, lock_now);

  // Coupled simultaneous 4-wheel driveline/LSD solve (SPEC-CAR-PHYSICS, AWD
  // and LSDs): RelVelClamp is in rpm (* pi/30 -> rad/s), and every diff
  // evaluates against the same unsplit signed T_drive (reverse and engine
  // braking select T_decel). Solving the 4x4 implicit wheel system eliminates
  // sequential-pass oscillation across AWD center/front/rear lockup.
  auto lsd_t_max = [](const CarParams::LsdParams& d, double t_in) {
    if (d.accel <= 0.0 && d.decel <= 0.0) return 0.0;
    const double lo = std::min(0.0, d.accel_def_in);
    const double hi = std::max(0.0, d.accel_def_in);
    return (hi <= lo) ? d.accel : lerp(d.decel, d.accel, std::clamp((t_in - lo) / (hi - lo), 0.0, 1.0));
  };
  const bool use_front_lsd = (p.layout == CarParams::Layout::kAll || p.layout == CarParams::Layout::kFront) &&
                             (p.front_lsd.accel > 0.0 || p.front_lsd.decel > 0.0);
  const bool use_rear_lsd = (p.layout == CarParams::Layout::kAll || p.layout == CarParams::Layout::kRear) &&
                            (p.rear_lsd.accel > 0.0 || p.rear_lsd.decel > 0.0);
  const bool use_center_lsd =
      (p.layout == CarParams::Layout::kAll) && (p.center_lsd.accel > 0.0 || p.center_lsd.decel > 0.0);
  if (use_front_lsd || use_rear_lsd || use_center_lsd) {
    const double r_ratio = p.tyre_radius[2] > 1e-6 ? p.tyre_radius[0] / p.tyre_radius[2] : 1.0;
    const double clamp_f = std::max(1e-3, p.front_lsd.rel_vel_clamp / kRpm);
    const double clamp_r = std::max(1e-3, p.rear_lsd.rel_vel_clamp / kRpm);
    const double clamp_c = std::max(1e-3, p.center_lsd.rel_vel_clamp / kRpm);
    int sat_f = 0, sat_r = 0, sat_c = 0;  // 0 = linear, +1/-1 = saturated at +-t_max
    for (int outer = 0; outer < 2; ++outer) {
      const double t_in_total = G != 0 ? tc_wheel_side * G : 0.0;
      const double tmax_f = use_front_lsd ? lsd_t_max(p.front_lsd, t_in_total) : 0.0;
      const double tmax_r = use_rear_lsd ? lsd_t_max(p.rear_lsd, t_in_total) : 0.0;
      const double tmax_c = use_center_lsd ? lsd_t_max(p.center_lsd, t_in_total) : 0.0;
      if (tmax_f <= 0.0 && tmax_r <= 0.0 && tmax_c <= 0.0) {
        lsd[0] = lsd[1] = lsd[2] = lsd[3] = 0.0;
        break;
      }
      const double kf = tmax_f > 0.0 ? tmax_f / clamp_f : 0.0;
      const double kr = tmax_r > 0.0 ? tmax_r / clamp_r : 0.0;
      const double kc = tmax_c > 0.0 ? tmax_c / clamp_c : 0.0;
      double omega_sol[kWheels]{};
      double t_f = 0.0, t_r = 0.0, t_c = 0.0;
      for (int as_it = 0; as_it < 4; ++as_it) {
        double mat[4][4]{};
        double rhs[4]{};
        for (int i = 0; i < kWheels; ++i) {
          const double inv_dt_j = j_eff[i] / dt;
          mat[i][i] = inv_dt_j;
          rhs[i] = inv_dt_j * w_[i].omega + tc_wheel_side * G * weight_[i] - resist[i];
        }
        if (kf > 0.0) {
          if (sat_f == 0) {
            mat[0][0] += kf;
            mat[0][1] -= kf;
            mat[1][0] -= kf;
            mat[1][1] += kf;
          } else {
            rhs[0] -= double(sat_f) * tmax_f;
            rhs[1] += double(sat_f) * tmax_f;
          }
        }
        if (kr > 0.0) {
          if (sat_r == 0) {
            mat[2][2] += kr;
            mat[2][3] -= kr;
            mat[3][2] -= kr;
            mat[3][3] += kr;
          } else {
            rhs[2] -= double(sat_r) * tmax_r;
            rhs[3] += double(sat_r) * tmax_r;
          }
        }
        if (kc > 0.0) {
          if (sat_c == 0) {
            const double cf = 0.5 * r_ratio * kc;
            const double cr = 0.5 * kc;
            mat[0][0] += cf; mat[0][1] += cf; mat[0][2] -= cr; mat[0][3] -= cr;
            mat[1][0] += cf; mat[1][1] += cf; mat[1][2] -= cr; mat[1][3] -= cr;
            mat[2][0] -= cf; mat[2][1] -= cf; mat[2][2] += cr; mat[2][3] += cr;
            mat[3][0] -= cf; mat[3][1] -= cf; mat[3][2] += cr; mat[3][3] += cr;
          } else {
            const double tc_sat = double(sat_c) * tmax_c;
            rhs[0] -= tc_sat;
            rhs[1] -= tc_sat;
            rhs[2] += tc_sat;
            rhs[3] += tc_sat;
          }
        }
        if (!solve_4x4(mat, rhs, omega_sol)) {
          for (int i = 0; i < kWheels; ++i) {
            omega_sol[i] = w_[i].omega + dt * (tc_wheel_side * G * weight_[i] - resist[i]) / j_eff[i];
          }
          break;
        }
        const double dw_f = omega_sol[0] - omega_sol[1];
        const double dw_r = omega_sol[2] - omega_sol[3];
        const double dw_c = 0.5 * (omega_sol[0] + omega_sol[1]) * r_ratio - 0.5 * (omega_sol[2] + omega_sol[3]);
        int next_f = sat_f, next_r = sat_r, next_c = sat_c;
        if (kf > 0.0) {
          if (sat_f == 0 && std::fabs(dw_f) > clamp_f) next_f = dw_f > 0.0 ? 1 : -1;
          else if (sat_f != 0 && double(sat_f) * dw_f < clamp_f * 0.999) next_f = 0;
        }
        if (kr > 0.0) {
          if (sat_r == 0 && std::fabs(dw_r) > clamp_r) next_r = dw_r > 0.0 ? 1 : -1;
          else if (sat_r != 0 && double(sat_r) * dw_r < clamp_r * 0.999) next_r = 0;
        }
        if (kc > 0.0) {
          if (sat_c == 0 && std::fabs(dw_c) > clamp_c) next_c = dw_c > 0.0 ? 1 : -1;
          else if (sat_c != 0 && double(sat_c) * dw_c < clamp_c * 0.999) next_c = 0;
        }
        t_f = kf > 0.0 ? (sat_f != 0 ? double(sat_f) * tmax_f : std::clamp(kf * dw_f, -tmax_f, tmax_f)) : 0.0;
        t_r = kr > 0.0 ? (sat_r != 0 ? double(sat_r) * tmax_r : std::clamp(kr * dw_r, -tmax_r, tmax_r)) : 0.0;
        t_c = kc > 0.0 ? (sat_c != 0 ? double(sat_c) * tmax_c : std::clamp(kc * dw_c, -tmax_c, tmax_c)) : 0.0;
        if (next_f == sat_f && next_r == sat_r && next_c == sat_c) break;
        sat_f = next_f;
        sat_r = next_r;
        sat_c = next_c;
      }
      lsd[0] = -t_c - t_f;
      lsd[1] = -t_c + t_f;
      lsd[2] = t_c - t_r;
      lsd[3] = t_c + t_r;
      const double prev_tc_ws = tc_wheel_side;
      solve_clutch(lsd, tc, tc_wheel_side, lock_now);
      if (std::fabs(tc_wheel_side - prev_tc_ws) < 1e-3) break;
    }
  }
  double omega_e = engine_omega_ + dt * (te - tc) / je;
  double omega_new[kWheels];
  for (int i = 0; i < kWheels; ++i) {
    WheelState& w = w_[i];
    double o = w.omega + dt * (tc_wheel_side * G * weight_[i] + lsd[i] - p.tyre_radius[i] * fx0[i]) / j_eff[i];
    const double s_tgt = ai_ ? 1.0 : p.tcs_slip_takeoff, ow = vx[i] / p.tyre_radius[i];
    if (tcs_cut < 1.0 && state_ == GearState::kLaunch && weight_[i] > 0 && tcs_avg_slip > s_tgt && (o - ow) * G > 0) {
      const double trim = (1.0 - s_tgt / std::max(1e-3, tcs_avg_slip)) * std::fabs(tc_wheel_side * G * weight_[i]) *
                          dt / std::max(0.1, p.wheel_inertia);
      o = (G > 0) ? std::max(ow, o - trim) : std::min(ow, o + trim);
    }
    const double b = brake_eff[i] * dt / j_eff[i];
    o = std::fabs(o) <= b ? 0 : o - sign(o) * b;
    if (!w.contact) o *= 1 - 0.5 * dt;  // bearing drag in the air
    omega_new[i] = o;
  }
  double in_new = 0;
  for (int i = 0; i < kWheels; ++i) in_new += weight_[i] * omega_new[i];
  if (cap > 0 && !lock_now && sign(omega_e - G * in_new) != sign(slip)) lock_now = true;  // synchronised
  if (lock_now) omega_e = G * in_new;
  // SPEC-CAR-PHYSICS, StallRPM idle clamp: prevents T_closed < 0 at
  // throttle = 0 from stalling below StallRPM.
  const double w_stall = p.idle_rpm / kRpm;
  if (omega_e <= w_stall) {
    lock_now = false;
    clutch_ = 0;
    if (state_ == GearState::kEngaged || state_ == GearState::kClutchOut || state_ == GearState::kLaunch) {
      state_ = GearState::kOpen;
      state_time_ = 0;
    }
    omega_e = w_stall;
  }
  // The engine speed's ceiling is TorqueCurveMaxRPM (ICarDynamics +456, the
  // clamp in the original's engine-to-gearbox sync); the rev limiter keeps
  // the engine under it on its own (Q341).
  const double w_ceil = std::max(p.torque_curve_max_rpm, p.redline_rpm) / kRpm;
  if (!lock_now && omega_e > w_ceil) omega_e = w_ceil;
  locked_ = lock_now;
  engine_omega_ = omega_e;

  // 5. Forces on the body. The tyres' torque is also summed on its own for
  // the FrictionTorqueMod pass below.
  Vec3 tyre_torque{};
  for (int i = 0; i < kWheels; ++i) {
    WheelState& w = w_[i];
    if (w.contact && w.load > 0) {
      // The tyre at the new wheel speed: the linearisation only steadies
      // the spin update; past the curve's linear part it would overshoot.
      double fx = 0, fy_new = 0;
      tyre(i, omega_new[i], &fx, &fy_new, nullptr, nullptr);
      // Surface drag (SPEC-CAR-PHYSICS, VelDepFriction): slew-clamped
      // velocity-opposing forces along wheel local axes.
      if (p.aero_drag_long > 0) {
        const double u_x = ramp(std::fabs(vx[i]), surf[i].vel_peak0, surf[i].vel_peak);
        const double u_y = ramp(std::fabs(vy[i]), surf[i].vel_peak0, surf[i].vel_peak);
        const double cross_u = std::clamp(0.25 * (std::fabs(vx[i]) - 4.0), 0.0, 1.0);
        const double k_abs_off = (abs_off_boost && slowing[i]) ? p.abs_off_braking_friction_scale : 1.0;
        const double load_scale = p.tire_mod_friction_scale * damage_.tyre_grip[size_t(i)] * k_abs_off;
        const double tgt_long = lerp(surf[i].vel_long0, surf[i].vel_long, u_x) * load_scale;
        const double tgt_lat = lerp(surf[i].vel_lat0, surf[i].vel_lat, u_y) * cross_u * load_scale;
        vel_dep_long_[i] = approach(vel_dep_long_[i], tgt_long, p.max_vel_dep_coeff_vel, dt);
        vel_dep_lat_[i] = approach(vel_dep_lat_[i], tgt_lat, p.max_vel_dep_coeff_vel, dt);
        const double fx_vd = -sign(vx[i]) * std::min(1.0, std::fabs(vx[i]) / 0.2) * vel_dep_long_[i] * w.load;
        const double fy_vd = -sign(vy[i]) * std::min(1.0, std::fabs(vy[i]) / 0.2) * vel_dep_lat_[i] * w.load;
        fx += fx_vd;
        fy_new += fy_vd;
      }
      const Vec3 f = normal[i] * w.load + fwd[i] * fx + lat[i] * fy_new;
      w.fx = fx;
      force = force + f;
      // Suspension normal torque goes straight to body; tyre friction torque
      // strips TorqueFree* scales from the planar (yaw) lever (Q68/compound).
      torque = torque + cross(contact[i] - pos_, normal[i] * w.load);
      const double below_n = dot(pos_ - contact[i], normal[i]);
      const Vec3 r_planar = (contact[i] - pos_) + normal[i] * below_n;
      const bool brk_n = std::fabs(vx[i]) > 1e-4 ? ((omega_new[i] * p.tyre_radius[i] - vx[i]) * vx[i] < 0.0)
                                                 : (brake[i] > 0.0 || slowing[i]);
      const double k_long_tf = p.aero_drag_long > 0.0
                                   ? std::max(1.0, brk_n ? p.brake_friction_scale
                                                         : lerp(p.accel_scale0, p.accel_scale1,
                                                                ramp(std::fabs(vx[i]), p.accel_speed0, p.accel_speed1)))
                                   : 1.0;
      const double k_lat_tf = std::max(1.0, p.lat_compound_scale);
      const double pitch_arm =
          fx > 0.0 ? std::max(p.longitudinal_pitch_arm, 0.84 * com_local_.y) : p.longitudinal_pitch_arm;
      const double arm_x = (p.longitudinal_pitch_arm > 0 && below_n > pitch_arm) ? pitch_arm : below_n;
      const double arm_y = (p.lateral_roll_arm > 0 && below_n > p.lateral_roll_arm) ? p.lateral_roll_arm : below_n;
      tyre_torque = tyre_torque + cross(r_planar, fwd[i] * (fx / k_long_tf) + lat[i] * (fy_new / k_lat_tf)) +
                    cross(normal[i] * -arm_x, fwd[i] * fx) + cross(normal[i] * -arm_y, lat[i] * fy_new);
    } else if (p.aero_drag_long > 0) {
      vel_dep_long_[i] = approach(vel_dep_long_[i], 0.0, p.max_vel_dep_coeff_vel, dt);
      vel_dep_lat_[i] = approach(vel_dep_lat_[i], 0.0, p.max_vel_dep_coeff_vel, dt);
    }
    if (!w.contact || w.load <= 0) w.fx = 0;
    w.omega = omega_new[i];
    w.spin = std::fmod(w.spin + w.omega * dt, 2 * kPi);
    // Telemetry-only tyre temperature estimate (does not alter grip, FEEL-02).
    const double slip_mag = std::hypot(w.slip_ratio, w.slip_angle * 0.12);
    const double heat_in =
        (w.contact && slip_mag > 0.35)
            ? (slip_mag - 0.35) * std::min(std::fabs(vx[i]) + 4.0, 40.0) * 0.45 * p.heat_tire_scale
            : 0.0;
    const double cool_target = 75.0;
    const double cool_rate = (0.04 + 0.002 * std::fabs(vx[i])) * (tyre_temp_c_[size_t(i)] - cool_target);
    tyre_temp_c_[size_t(i)] = std::clamp(tyre_temp_c_[size_t(i)] + (heat_in - cool_rate) * dt, 25.0, 175.0);
    const double drive_sr = G < 0 ? -w.slip_ratio : w.slip_ratio;
    const double s_tgt = (!ai_ && w.contact && drive_sr > 1.8) ? ramp(drive_sr, 1.8, 4.0) : 0.0;
    sliding_state_[i] += (s_tgt - sliding_state_[i]) * std::min(1.0, dt / (s_tgt > sliding_state_[i] ? 0.35 : 0.50));
  }
  // FrictionTorqueMod (Q68): rescale and clamp tyres' yaw torque by slip cosine, speed, and off-road blend.
  {
    const double t_yaw = dot(tyre_torque, up);
    const Vec3 fwd_w = rotate(rot_, {0, 0, 1});
    const Vec3 v_flat = vel_ - up * dot(vel_, up);
    const double v_len = length(v_flat);
    const double dot_fv = dot(fwd_w, v_flat);
    const double yaw_r = dot(ang_, up);
    const bool rev_str = gear_ < 0 && dot_fv < 0.0 && yaw_r * t_yaw <= 0.0;
    const double cos_yaw = v_len > 0 ? (rev_str ? -dot_fv : dot_fv) / v_len : 0.0;
    double off_road_sum = 0.0;
    int grounded_n = 0;
    for (int i = 0; i < kWheels; ++i)
      if (w_[i].contact) off_road_sum += std::clamp(surf[i].off_roadness, 0.0, 1.0), ++grounded_n;
    const double off_road_weight = grounded_n > 0 ? (off_road_sum / double(grounded_n)) : 0.0;
    const int table = assists_.steering == 2 ? 2 : (assists_.steering == 0 ? 0 : 1);
    const double t_new = friction_torque_mod_yaw(p.friction_torque_mod, table, off_road_weight, p.mass, inertia_.y,
                                                 dot(vel_, vel_), cos_yaw, yaw_r, t_yaw);
    tyre_torque = tyre_torque + up * (t_new - t_yaw);
  }
  torque = torque + tyre_torque;
  // Per-surface LinearDrag & AngularDrag (SurfaceTypes.xml: deep mud/sand/water resistance).
  if (surf_linear_drag > 0.0) {
    const double lin_d = std::min(surf_linear_drag, 0.5 / std::max(dt, 1e-6));
    force = force - vel_ * (p.mass * lin_d);
  }
  if (surf_angular_drag > 0.0) {
    const double ang_d = std::min(surf_angular_drag, 0.5 / std::max(dt, 1e-6));
    const Vec3 wl_drag = rotate_inverse(rot_, ang_);
    const Vec3 t_drag_local{inertia_.x * wl_drag.x, inertia_.y * wl_drag.y, inertia_.z * wl_drag.z};
    torque = torque - rotate(rot_, t_drag_local) * ang_d;
  }

  // Aerodynamics (SPEC-CAR-PHYSICS, Aerodynamics): 3D body drag, lateral drag
  // at front/rear axles, vertical drag, front/rear downforce with pitch AoA
  // falloff, high-speed drag ramp, and active drafting multipliers.
  if (p.aero_drag_long > 0) {
    const Vec3 vl = rotate_inverse(rot_, vel_);
    const double hs = lerp(p.high_speed_drag_s0, p.high_speed_drag_s1,
                           ramp(std::fabs(vl.z), p.high_speed_drag_v0, p.high_speed_drag_v1));
    double surf_aero_drag = 1.0;
    {
      double ssum = 0.0;
      int sc = 0;
      for (int i = 0; i < kWheels; ++i) {
        if (w_[i].contact) {
          ssum += surf[i].aero_drag_scale;
          ++sc;
        }
      }
      if (sc > 0) surf_aero_drag = std::clamp(ssum / double(sc), 0.5, 4.0);
    }
    const double c_long = (vl.z >= 0 ? p.aero_drag_long * hs * draft_.body_drag +
                                           p.aero_part_drag_front * draft_.front_drag +
                                           p.aero_part_drag_rear * draft_.rear_drag
                                     : p.aero_drag_long * hs) *
                          damage_.aero_drag * surf_aero_drag;
    const double fz = -sign(vl.z) * c_long * vl.z * vl.z;
    const double fy_drag = -sign(vl.y) * p.aero_drag_vert * vl.y * vl.y;
    const double fx_f = -sign(vl.x) * (p.aero_drag_lat_front + p.aero_part_lat_drag_front) * vl.x * vl.x;
    const double fx_r = -sign(vl.x) * (p.aero_drag_lat_rear + p.aero_part_lat_drag) * vl.x * vl.x;
    double df_f = 0, df_r = 0;
    if (vl.z > 0.1) {
      const double alpha_pitch = std::atan2(vl.y, vl.z);
      const double aoa = std::max(0.0, 1.0 - std::fabs(alpha_pitch) / std::max(0.05, p.aero_zero_df_rad));
      df_f = (p.aero_df_front + p.aero_part_df_front) * aoa * vl.z * vl.z * draft_.front_df * damage_.aero_downforce * damage_.aero_downforce_front;
      df_r = (p.aero_df_rear + p.aero_part_df_rear) * aoa * vl.z * vl.z * draft_.rear_df * damage_.aero_downforce * damage_.aero_downforce_rear;
    }
    const double z_f = 0.5 * (p.wheel_centres[0].z + p.wheel_centres[1].z) - com_local_.z;
    const double z_r = 0.5 * (p.wheel_centres[2].z + p.wheel_centres[3].z) - com_local_.z;
    const Vec3 f_body_local{fx_f + fx_r, fy_drag - df_f - df_r, fz};
    force = force + rotate(rot_, f_body_local);
    // Axle-applied downforce pitches the body; axle-applied lateral drag damps yaw.
    const Vec3 t_aero_local{z_f * df_f + z_r * df_r, z_f * fx_f + z_r * fx_r, 0};
    torque = torque + rotate(rot_, t_aero_local);
  } else {
    // Fallback resistance for synthetic test CarParams.
    const double v_abs = length(vel_);
    if (v_abs > 1e-6) {
      const double r = p.drag_quadratic * v_abs * v_abs + p.drag_constant * std::min(1.0, v_abs);
      force = force - vel_ * (r / v_abs);
    }
  }

  // Record body-frame signed lateral G (+X right in a right turn) for FFB & telemetry.
  lateral_g_ = rotate_inverse(rot_, force * (1.0 / p.mass)).x / std::max(1.0, p.gravity);

  // Integrate (semi-implicit Euler): the velocities, then the body
  // contacts' impulses and push-out and GimbalLock on them, then the pose.
  vel_ = vel_ + force * (dt / p.mass);
  const Vec3 tl = rotate_inverse(rot_, torque);
  Vec3 wl = rotate_inverse(rot_, ang_);
  const Vec3 iw{inertia_.x * wl.x, inertia_.y * wl.y, inertia_.z * wl.z};
  const Vec3 gyro = cross(wl, iw);
  wl = wl + Vec3{(tl.x - gyro.x) / inertia_.x, (tl.y - gyro.y) / inertia_.y, (tl.z - gyro.z) / inertia_.z} * dt;
  ang_ = rotate(rot_, wl);
  body_contacts(dt, ground);
  gimbal_lock(dt);
  pos_ = pos_ + vel_ * dt;
  const Quat dq{ang_.x, ang_.y, ang_.z, 0};
  Quat q{rot_.x + 0.5 * dt * (dq.w * rot_.x + dq.x * rot_.w + dq.y * rot_.z - dq.z * rot_.y),
         rot_.y + 0.5 * dt * (dq.w * rot_.y - dq.x * rot_.z + dq.y * rot_.w + dq.z * rot_.x),
         rot_.z + 0.5 * dt * (dq.w * rot_.z + dq.x * rot_.y - dq.y * rot_.x + dq.z * rot_.w),
         rot_.w + 0.5 * dt * (dq.w * rot_.w - dq.x * rot_.x - dq.y * rot_.y - dq.z * rot_.z)};
  const double n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  rot_ = {q.x / n, q.y / n, q.z / n, q.w / n};
}

void Vehicle::body_contacts(double dt, const Ground& ground) {
  detail::BodyContactState state{pos_,        vel_,       ang_,    rot_,
                                 inertia_,    com_local_, w_,      prev_compression_,
                                 body_force_, strongest_, impact_, body_free_time_};
  detail::solve_body_contacts(p_, dt, kStep, ground, state);
}

void Vehicle::gimbal_lock(double dt) {
  // GimbalLock (SPEC_QUESTIONS Q101): past GimbalCosAngle0 of tilt, a spring
  // (GimbalSpringK, damped by DCompress tilting further, DRebound coming
  // back) on the spin about the horizontal tilt axis; past GimbalCosAngle1,
  // spin that tilts further is first reflected with GimbalAngImpulseElasticity.
  const auto& bc = p_.body_collision;
  if (!bc.gimbal_on) return;
  const Vec3 up = rotate(rot_, {0, 1, 0});
  const double c = up.y;
  if (!(c < bc.gimbal_cos0)) return;
  const double h = std::hypot(up.x, up.z);
  if (h < 1e-9) return;
  const Vec3 axis = cross(Vec3{0, 1, 0}, Vec3{up.x / h, 0, up.z / h});
  if (c < bc.gimbal_cos1) {
    const double wa = dot(ang_, axis);
    if (wa > 0) ang_ = ang_ - axis * ((1.0 + bc.gimbal_elasticity) * wa);
  }
  const double wa = dot(ang_, axis);
  const double d = wa > 0 ? bc.gimbal_d_compress : bc.gimbal_d_rebound;
  ang_ = ang_ + axis * ((-bc.gimbal_k * (bc.gimbal_cos0 - c) - d * wa) * dt);
}

void apply_auto_brake(Input& in, double current_speed, double target_speed) {
  if (target_speed <= 0.0) return;
  const double excess = current_speed - target_speed;
  if (excess <= 0.5) return;
  const double auto_brk = std::clamp((excess - 0.5) / 8.0, 0.0, 1.0);
  in.brake = std::max(in.brake, auto_brk);
  in.throttle *= (1.0 - std::clamp((excess - 0.5) / 3.0, 0.0, 1.0));
}

double auto_brake_target_for_curvature(double curvature_inv_m, double lateral_grip_g, double max_speed) {
  const double k = std::fabs(curvature_inv_m);
  if (k < 1e-5) return max_speed;
  const double a_lat = std::max(0.5, lateral_grip_g * kKgf);
  return std::min(max_speed, std::sqrt(a_lat / k));
}

DraftState compute_follower_draft(const DraftCar& follower, const DraftCar* leaders, size_t leader_count) {
  DraftState out;
  constexpr double kDraftSpeed0 = 17.8816;  // 40 mph
  constexpr double kDraftSpeed1 = 67.056;   // 150 mph
  if (follower.speed <= kDraftSpeed0 || !leaders || leader_count == 0) return out;
  const double u_v = std::clamp((follower.speed - kDraftSpeed0) / (kDraftSpeed1 - kDraftSpeed0), 0.0, 1.0);
  const double start_z_box = 5.0;
  const double start_z_fade = lerp(6.0, 9.0, u_v);
  const double end_z_fade = lerp(30.0, 60.0, u_v);
  const Vec3 fwd = normalized(follower.forward);
  const Vec3 right = normalized(cross({0, 1, 0}, fwd));
  double d = 0.0;
  for (size_t i = 0; i < leader_count; ++i) {
    const Vec3 rel = leaders[i].position - follower.position;
    const double z = dot(rel, fwd);
    if (z <= 0.0 || z >= end_z_fade) continue;
    const double x = std::fabs(dot(rel, right));
    const double narrow = z < start_z_box ? z / start_z_box : 1.0;
    const double start_x = 1.0 * leaders[i].width * narrow;
    const double end_x = 2.5 * leaders[i].width * narrow;
    if (x >= end_x || end_x <= start_x) continue;
    const double w_z = std::clamp((end_z_fade - z) / (end_z_fade - start_z_fade), 0.0, 1.0);
    const double w_x = std::clamp((end_x - x) / (end_x - start_x), 0.0, 1.0);
    d = std::max(d, w_z * w_x);
  }
  if (d <= 0.0) return out;
  out.strength = d;
  auto scale = [&](double s40, double s150) { return 1.0 + d * (lerp(s40, s150, u_v) - 1.0); };
  out.body_drag = scale(0.93, 0.72);
  out.front_drag = scale(0.93, 0.72);
  out.rear_drag = scale(0.93, 0.72);
  out.front_df = scale(0.93, 0.47);
  out.rear_df = scale(0.97, 0.61);
  const double v2 = follower.speed * follower.speed;
  const double df_saved =
      std::fabs(follower.front_df_coeff * v2 * (1.0 - out.front_df) + follower.rear_df_coeff * v2 * (1.0 - out.rear_df));
  out.score = std::clamp(df_saved, 0.0, 1000.0);
  return out;
}

DraftState compute_leader_draft(double strength, double speed) {
  DraftState out;
  constexpr double kDraftSpeed0 = 17.8816;  // 40 mph
  if (speed <= kDraftSpeed0 || strength <= 0.0) return out;
  const double d = std::clamp(strength, 0.0, 1.0);
  out.strength = d;
  out.body_drag = 1.0 + d * (0.96 - 1.0);
  out.front_drag = 1.0 + d * (0.96 - 1.0);
  out.rear_drag = 1.0 + d * (0.96 - 1.0);
  out.front_df = 1.0 + d * (0.99 - 1.0);
  out.rear_df = 1.0 + d * (0.95 - 1.0);
  return out;
}

std::string trace_header() {
  std::string h = "t,x,y,z,vx,vy,vz,speed,yaw,pitch,roll,rpm,gear,steer,throttle,brake,body,clutch,abs";
  for (int i = 0; i < kWheels; ++i) {
    const std::string n = std::to_string(i);
    h += ",comp" + n + ",omega" + n + ",load" + n + ",sx" + n + ",sy" + n + ",brk" + n + ",fx" + n;
  }
  return h;
}

std::string trace_row(const Vehicle& v) {
  char buf[128];
  std::string row;
  auto add = [&](double x) {
    std::snprintf(buf, sizeof buf, "%s%.9g", row.empty() ? "" : ",", x);
    row += buf;
  };
  const Vec3 p = v.position(), vel = v.velocity();
  const Vec3 fwd = rotate(v.orientation(), {0, 0, 1}), up = rotate(v.orientation(), {0, 1, 0});
  const Vec3 right = rotate(v.orientation(), {1, 0, 0});
  add(v.time());
  for (double x : {p.x, p.y, p.z, vel.x, vel.y, vel.z, v.speed()}) add(x);
  add(std::atan2(fwd.x, fwd.z));
  add(std::asin(std::clamp(fwd.y, -1.0, 1.0)));
  add(std::asin(std::clamp(right.y, -1.0, 1.0)) * (up.y < 0 ? -1 : 1));
  add(v.rpm());
  add(v.gear());
  add(v.shaped_input().steer);
  add(v.shaped_input().throttle);
  add(v.shaped_input().brake);
  add(v.body_contact_force());
  add(v.clutch());
  add(v.abs_active());
  for (const auto& w : v.wheels()) {
    add(w.compression);
    add(w.omega);
    add(w.load);
    add(w.slip_ratio);
    add(w.slip_angle);
    add(w.brake);
    add(w.fx);
  }
  return row;
}

std::string physics_trace_event(const Vehicle& v, int64_t car_id, double clock_hz, int mode) {
  // gear: 0 reverse, 1..8 forward, 9 neutral.
  const int gear = v.gear() == -1 ? 0 : v.gear() == 0 ? 9 : v.gear();
  char buf[320];
  std::snprintf(buf, sizeof buf,
                "{\"event\":\"fh1.physics_trace\",\"frame\":%lld,\"t_ms\":%.3f,\"mode\":%d,"
                "\"cars\":\"0:%lld:0:%.4f:%.1f:%d:%.4f:%.4f:%.4f\"}",
                static_cast<long long>(std::llround(v.time() * clock_hz)), v.time() * 1000, mode,
                static_cast<long long>(car_id), std::fabs(v.speed()), v.rpm(), gear, v.shaped_input().throttle,
                v.shaped_input().brake, v.shaped_input().steer);
  return buf;
}

bool parse_script(const std::string& text, std::vector<ScriptLine>& out, std::string* error) {
  out.clear();
  std::istringstream in(text);
  in.imbue(std::locale::classic());
  std::string line;
  int number = 0;
  while (std::getline(in, line)) {
    ++number;
    if (const auto hash = line.find('#'); hash != std::string::npos) line.resize(hash);
    std::istringstream l(line);
    l.imbue(std::locale::classic());
    ScriptLine s;
    if (!(l >> s.time)) continue;  // blank
    int hand = 0;
    if (!(l >> s.input.steer >> s.input.throttle >> s.input.brake)) {
      if (error) *error = "script line " + std::to_string(number) + ": need time steer throttle brake";
      return false;
    }
    if (l >> hand) s.input.handbrake = hand != 0;
    if (!out.empty() && s.time < out.back().time) {
      if (error) *error = "script line " + std::to_string(number) + ": times must not go back";
      return false;
    }
    out.push_back(s);
  }
  return true;
}

Input script_input(const std::vector<ScriptLine>& script, double time) {
  Input in;
  for (const auto& s : script) {
    if (s.time > time + 1e-9) break;
    in = s.input;
  }
  return in;
}

}  // namespace drive
