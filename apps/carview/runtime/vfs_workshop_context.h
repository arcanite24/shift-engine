// Shared title-agnostic VFS workshop, parts database, PI calculator, special colors,
// aftermarket wheels, and visual setup context for GameSession across all ForzaTech 360 titles.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "cars/physics.h"
#include "cars/shader_settings.h"
#include "cars/visual_setup.h"
#include "drive/vehicle.h"
#include "garage/garage.h"
#include "garage/pi_calc.h"

namespace shift::vfs {
class VirtualFileSystem;
}
namespace shift::catalog {
class StringTableResolver;
}

namespace carview {

class VfsWorkshopContext {
 public:
  VfsWorkshopContext() = default;
  ~VfsWorkshopContext() = default;
  VfsWorkshopContext(const VfsWorkshopContext&) = delete;
  VfsWorkshopContext& operator=(const VfsWorkshopContext&) = delete;

  // Loads gamedb.slt, PhysicsSettings.ini, PI.xml, class bands, special colors,
  // and aftermarket wheels from VFS once (idempotent).
  bool ensure(const shift::vfs::VirtualFileSystem& vfs, std::string_view game_id);
  void reset();

  bool ready() const { return db_ && db_->is_open(); }
  const cars::PartsDb* db() const { return db_.get(); }
  const cars::PhysicsSettings& physics_settings() const { return phys_settings_; }
  bool has_physics_settings() const { return has_phys_settings_; }
  const garage::PiConfig& pi_config() const { return pi_cfg_; }
  const std::vector<garage::ClassBand>& class_bands() const { return bands_; }
  const std::vector<cars::SpecialColorRow>& special_colors() const { return special_colors_; }
  const std::vector<cars::WheelRow>& aftermarket_wheels() const { return wheels_; }

  // Builds real CarParams for a garage car using its fitted upgrades + PartsDb + PhysicsSettings.
  bool build_fitted_params(const garage::Car& gcar, drive::CarParams& out_params,
                           cars::CarPhysics* out_phys = nullptr) const;

  // Computes virtual-lap PI and 5-bar stats for a garage car.
  bool evaluate_pi_and_stats(const garage::Car& gcar, garage::PiResult& out_pi,
                             garage::CarStats* out_stats = nullptr) const;

  // Resolves aftermarket rims, body kits, brakes, ride height, and paint exceptions.
  bool resolve_visual(const garage::Car& gcar, cars::VisualSetup& out) const;

  // Plans an Auto Upgrade to `target_class` using retail UpgradeWizardParts tables.
  garage::AutoUpgradePlan plan_auto_upgrade(const garage::Garage& g, int64_t garage_id, int target_class,
                                            int discount_percent = 0) const;

  // Resolves localized part/make/color strings cleanly via StringTableResolver.
  static std::string resolve_label(const shift::catalog::StringTableResolver* loc, std::string_view raw,
                                   std::string_view fallback);

 private:
  bool attempted_ = false;
  std::string game_id_;
  std::unique_ptr<cars::PartsDb> db_;
  cars::PhysicsSettings phys_settings_{};
  bool has_phys_settings_ = false;
  garage::PiConfig pi_cfg_{};
  std::vector<garage::ClassBand> bands_;
  std::vector<cars::SpecialColorRow> special_colors_;
  std::vector<cars::WheelRow> wheels_;
};

}  // namespace carview
