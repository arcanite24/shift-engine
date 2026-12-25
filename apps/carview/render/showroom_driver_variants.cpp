#include "render/showroom_driver_variants.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace carview {
namespace {

std::atomic<uint8_t> g_driver_hands_mode{1u};  // 0=Race (red gloves + Driver02), 1=Free Roam (bare), 2=Rally
std::mutex g_race_driver_mu;
std::unordered_map<const Showroom*, std::unique_ptr<DriverRaceVariant>> g_race_drivers;

}  // namespace

void set_driver_hands_mode(uint8_t mode) {
  g_driver_hands_mode.store(mode <= 2u ? mode : 1u, std::memory_order_relaxed);
}

uint8_t current_driver_hands_mode() {
  return g_driver_hands_mode.load(std::memory_order_relaxed);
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
  return v && v->open_cockpit;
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
}

}  // namespace carview
