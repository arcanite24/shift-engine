#include "render/showroom_driver_variants.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace carview {
namespace {

std::atomic<uint8_t> g_driver_hands_mode{1u};      // 0=Race (red gloves + Driver02), 1=Free Roam (bare), 2=Rally
std::atomic<uint8_t> g_driver_wristband_tier{1u};  // 1..7 -> retail wristbandDiffuse1..7.xds (0 maps to 1)
std::mutex g_race_driver_mu;
std::unordered_map<const Showroom*, std::unique_ptr<DriverRaceVariant>> g_race_drivers;

}  // namespace

void set_driver_hands_mode(uint8_t mode) {
  g_driver_hands_mode.store(mode <= 2u ? mode : 1u, std::memory_order_relaxed);
}

uint8_t current_driver_hands_mode() {
  return g_driver_hands_mode.load(std::memory_order_relaxed);
}

void set_driver_wristband_tier(uint8_t tier) {
  const uint8_t resolved = (tier >= 1u && tier <= 7u) ? tier : 1u;
  g_driver_wristband_tier.store(resolved, std::memory_order_relaxed);
}

uint8_t current_driver_wristband_tier() {
  return g_driver_wristband_tier.load(std::memory_order_relaxed);
}

VkDescriptorSet select_driver_wristband_tex_set(const DriverRaceVariant* variant, uint8_t tier) {
  if (!variant) return VK_NULL_HANDLE;
  const size_t idx = (tier >= 1u && tier <= 7u) ? size_t(tier) : 1u;
  if (variant->wristband_tex_set[idx] != VK_NULL_HANDLE) return variant->wristband_tex_set[idx];
  if (variant->wristband_tex_set[1] != VK_NULL_HANDLE) return variant->wristband_tex_set[1];
  return variant->wristband_tex_set[0];
}

void compute_steering_wheel_pivot_and_axis(const std::vector<cars::bake::Vertex>& pool, std::array<float, 3>& out_pivot,
                                           std::array<float, 3>& out_axis, float& out_radius, bool& out_valid,
                                           bool* out_butterfly) {
  if (pool.size() < 3u) return;
  std::vector<std::array<float, 3>> pts;
  pts.reserve(pool.size());
  for (const auto& v : pool) pts.push_back(v.position);
  const SteeringWheelRigResult rig = compute_steering_wheel_rig(pts);
  if (!rig.valid) return;
  out_pivot = rig.pivot;
  out_axis = rig.axis;
  out_radius = rig.radius;
  out_valid = true;
  if (out_butterfly) *out_butterfly = rig.butterfly;
}

DriverRaceVariant& driver_race_variant(const Showroom* owner) {
  std::lock_guard<std::mutex> lk(g_race_driver_mu);
  auto& ptr = g_race_drivers[owner];
  if (!ptr) ptr = std::make_unique<DriverRaceVariant>();
  return *ptr;
}

const DriverRaceVariant* find_driver_race_variant(const Showroom* owner) {
  std::lock_guard<std::mutex> lk(g_race_driver_mu);
  auto it = g_race_drivers.find(owner);
  return (it != g_race_drivers.end()) ? it->second.get() : nullptr;
}

void set_driver_open_cockpit(const Showroom* owner, bool open_cockpit) {
  if (!owner) return;
  driver_race_variant(owner).open_cockpit = open_cockpit;
}

bool is_driver_open_cockpit(const Showroom* owner) {
  const auto* v = find_driver_race_variant(owner);
  return v && (v->open_cockpit || v->attribs.open_cockpit);
}

void set_driver_attribs(const Showroom* owner, const CarDriverAttribs& attribs) {
  if (!owner) return;
  auto& v = driver_race_variant(owner);
  v.attribs = attribs;
  if (attribs.open_cockpit) v.open_cockpit = true;
}

void set_driver_butterfly_wheel(const Showroom* owner, bool butterfly) {
  if (!owner) return;
  driver_race_variant(owner).attribs.butterfly_wheel = butterfly;
}

CarDriverAttribs driver_attribs(const Showroom* owner) {
  const auto* v = find_driver_race_variant(owner);
  return v ? v->attribs : CarDriverAttribs{};
}

void destroy_driver_race_variant(const Showroom* owner) {
  std::unique_ptr<DriverRaceVariant> doomed;
  {
    std::lock_guard<std::mutex> lk(g_race_driver_mu);
    auto it = g_race_drivers.find(owner);
    if (it != g_race_drivers.end()) {
      doomed = std::move(it->second);
      g_race_drivers.erase(it);
    }
  }
  if (doomed && doomed->destroy_tex) {
    doomed->destroy_tex();
  }
  if (doomed && doomed->destroy_hands_tex) {
    doomed->destroy_hands_tex();
  }
  if (doomed) {
    for (auto& dtor : doomed->destroy_wristband_tex) {
      if (dtor) dtor();
    }
  }
}

}  // namespace carview
