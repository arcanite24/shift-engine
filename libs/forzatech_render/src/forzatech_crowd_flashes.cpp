// Retail crowd camera-flash billboard spawner driven by GR_CameraFlash_DIFF.xds.
#include "forzatech_crowd_flashes.h"

#include <algorithm>
#include <cmath>

namespace shift::forzatech_render {
namespace {

constexpr float kMinDistM = 20.0f;
constexpr float kMaxDistM = 500.0f;
constexpr size_t kMaxCandidates = 1250u;
constexpr float kMinCandidateCount = 75.0f;
constexpr float kMaxCandidateCount = 220.0f;
constexpr float kMinFlashRate = 0.1f;
constexpr float kMaxFlashRate = 24.0f;
constexpr float kFlashLifetimeSec = 0.144f;
constexpr size_t kMaxActiveFlashes = 25u;
constexpr float kBillboardWidthM = 2.4f;  // Full quad diameter matching retail particle.vert.
constexpr float kBillboardHeightM = 3.05f;
constexpr float kTwoPi = 6.28318530717958647692f;

// Evaluates retail TimeOfDayA.xml SwitchOnLights curve (0 daytime, 1 overnight).
float eval_switch_on_lights(float tod_hour) {
  const float mins = std::fmod(std::fmod(tod_hour, 24.0f) + 24.0f, 24.0f) * 60.0f;
  if (mins <= 460.0f || mins >= 1174.0f) return 1.0f;
  if (mins < 482.0f) return 1.0f - (mins - 460.0f) / 22.0f;
  if (mins > 1130.0f) return (mins - 1130.0f) / 44.0f;
  return 0.0f;
}

bool flash_in_frustum(const world::SpectatorFrustum* frustum, const std::array<float, 3>& pos) {
  if (!frustum || !frustum->active) return true;
  const float sx = float(double(pos[0]) - frustum->origin_x);
  const float sz = float(double(pos[2]) - frustum->origin_z);
  for (const auto& pl : frustum->planes) {
    if (pl[0] * sx + pl[1] * pos[1] + pl[2] * sz + pl[3] < -1.5f) return false;
  }
  return true;
}

}  // namespace

void ForzaTechCrowdFlashes::reset() {
  candidates_.clear();
  active_.clear();
  spawn_timer_ = 1.0f;
  tex_slot_ = 0u;
  tex_resolved_ = false;
}

uint32_t ForzaTechCrowdFlashes::next_rng() {
  uint32_t x = rng_state_;
  x ^= x << 13u;
  x ^= x >> 17u;
  x ^= x << 5u;
  rng_state_ = x ? x : 0x51F15E2Du;
  return rng_state_;
}

void ForzaTechCrowdFlashes::advance_and_spawn(float dt) {
  if (dt > 0.0f && !active_.empty()) {
    size_t write = 0u;
    for (size_t i = 0u; i < active_.size(); ++i) {
      active_[i].age_sec += dt;
      if (active_[i].age_sec < kFlashLifetimeSec) {
        if (write != i) active_[write] = active_[i];
        ++write;
      }
    }
    active_.resize(write);
  }
  if (dt <= 0.0f || candidates_.empty()) return;
  const float t = std::clamp(
      (float(candidates_.size()) - kMinCandidateCount) / (kMaxCandidateCount - kMinCandidateCount), 0.0f, 1.0f);
  const float rate = kMinFlashRate + t * (kMaxFlashRate - kMinFlashRate);
  spawn_timer_ -= rate * dt;
  while (spawn_timer_ <= 0.0f && active_.size() < kMaxActiveFlashes) {
    spawn_timer_ += 1.0f;
    const size_t pick = size_t(next_rng()) % candidates_.size();
    const float spin = float(next_rng() & 0xFFFFu) * (kTwoPi / 65535.0f);
    active_.push_back({candidates_[pick], 0.0f, spin});
  }
  if (spawn_timer_ < 0.0f) spawn_timer_ = 0.0f;
}

void ForzaTechCrowdFlashes::emit_active_sprites(float tod_hour,
                                                std::vector<world::ParticleSprite>& out_add_sprites) const {
  if (active_.empty()) return;
  const float emissive_scale = 0.4f + 0.6f * eval_switch_on_lights(tod_hour);
  out_add_sprites.reserve(out_add_sprites.size() + active_.size());
  for (const auto& fl : active_) {
    const float u = std::clamp(fl.age_sec / kFlashLifetimeSec, 0.0f, 1.0f);
    const float env = (u < 0.20f) ? (u / 0.20f) : (1.0f - (u - 0.20f) / 0.80f);
    const float intensity = emissive_scale * env;
    if (intensity <= 1e-3f) continue;

    world::ParticleSprite sp{};
    sp.pos = fl.pos;
    sp.size_x = kBillboardWidthM;
    sp.size_y = kBillboardHeightM;
    sp.spin_rad = fl.spin_rad;
    sp.soft_depth_m = 0.0f;
    sp.rgba = {intensity, intensity, intensity, intensity};
    sp.light_influence = {0.0f, 0.0f, 0.0f, 0.0f};
    sp.headlight_power = 0.0f;
    sp.max_screen_size = 0.25f;
    sp.texture_slot = tex_slot_;
    sp.additive = true;
    sp.dynamic_lighting = false;
    sp.render_in_mirror = false;
    out_add_sprites.push_back(sp);
  }
}

void ForzaTechCrowdFlashes::update_and_emit(const std::vector<world::CrowdCluster>& crowds,
                                            const std::array<double, 3>& eye_d, float tod_hour, float dt,
                                            world::ParticleSystem& particle_sys,
                                            std::vector<world::ParticleSprite>& out_add_sprites) {
  if (!tex_resolved_) {
    tex_slot_ = particle_sys.resolve_texture_slot("gr_cameraflash_diff.xds");
    tex_resolved_ = true;
  }
  candidates_.clear();
  if (dt > 0.0f && !crowds.empty()) {
    const double min_d2 = double(kMinDistM) * double(kMinDistM);
    const double max_d2 = double(kMaxDistM) * double(kMaxDistM);
    for (const auto& cl : crowds) {
      if (candidates_.size() >= kMaxCandidates) break;
      const double dx = double(cl.origin[0]) - eye_d[0];
      const double dy = double(cl.origin[1]) + 1.45 - eye_d[1];
      const double dz = double(cl.origin[2]) - eye_d[2];
      const double d2 = dx * dx + dy * dy + dz * dz;
      if (d2 < min_d2 || d2 > max_d2) continue;
      if (double(cl.face_x) * (-dx) + double(cl.face_z) * (-dz) <= 0.0) continue;
      candidates_.push_back({cl.origin[0], cl.origin[1] + 1.45f, cl.origin[2]});
    }
  }
  advance_and_spawn(dt);
  emit_active_sprites(tod_hour, out_add_sprites);
}

void ForzaTechCrowdFlashes::update_and_emit_guest(std::span<const world::GuestCrowdSpectator> guests,
                                                  const std::array<double, 3>& eye_d,
                                                  const world::SpectatorFrustum* frustum, float tod_hour, float dt,
                                                  world::ParticleSystem& particle_sys,
                                                  std::vector<world::ParticleSprite>& out_add_sprites) {
  if (!tex_resolved_) {
    tex_slot_ = particle_sys.resolve_texture_slot("gr_cameraflash_diff.xds");
    tex_resolved_ = true;
  }
  candidates_.clear();
  if (dt > 0.0f && !guests.empty()) {
    const double min_d2 = double(kMinDistM) * double(kMinDistM);
    const double max_d2 = double(kMaxDistM) * double(kMaxDistM);
    for (const auto& g : guests) {
      if (candidates_.size() >= kMaxCandidates) break;
      const std::array<float, 3> fpos{g.pos[0], g.pos[1] + 1.45f, g.pos[2]};
      const double dx = double(fpos[0]) - eye_d[0];
      const double dy = double(fpos[1]) - eye_d[1];
      const double dz = double(fpos[2]) - eye_d[2];
      const double d2 = dx * dx + dy * dy + dz * dz;
      if (d2 < min_d2 || d2 > max_d2) continue;
      const double fx = std::sin(double(g.yaw_rad));
      const double fz = std::cos(double(g.yaw_rad));
      if (fx * (-dx) + fz * (-dz) <= 0.0) continue;
      if (!flash_in_frustum(frustum, fpos)) continue;
      candidates_.push_back(fpos);
    }
  }
  advance_and_spawn(dt);
  emit_active_sprites(tod_hour, out_add_sprites);
}

}  // namespace shift::forzatech_render
