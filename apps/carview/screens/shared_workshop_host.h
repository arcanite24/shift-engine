// Title-agnostic DB-driven Workshop controller (PartsDb upgrades, aftermarket rims,
// conversions, Auto Upgrade wizard, live virtual-lap PI & 5-stat preview, 35-slider Tuning).
// Clean-room C++20; zero Vulkan/SDL/fh1data dependencies; shared across FH1, FH2, FM3, FM4.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "cars/physics.h"
#include "cars/visual_setup.h"
#include "garage/garage.h"
#include "garage/pi_calc.h"
#include "garage/tuning.h"

namespace shift::catalog {
class StringTableResolver;
}

namespace carview {

class VfsWorkshopContext;

enum class WorkshopCategory : int {
  kEngine = 0,
  kPlatformHandling = 1,
  kDrivetrain = 2,
  kTiresAndRims = 3,
  kAeroAppearance = 4,
  kConversions = 5,
  kCount = 6,
};

const char* workshop_category_name(WorkshopCategory cat);

struct WorkshopPartItem {
  int part_enum = 0;
  std::string column;
  std::string table;
  int64_t part_id = 0;
  int level = 0;
  int64_t base_price = 0;
  int64_t effective_price = 0;
  bool owned = false;
  bool fitted = false;
  bool is_wheel = false;
  std::string label;
  std::string manufacturer;
};

struct WorkshopPreviewDiff {
  garage::PiResult current_pi{};
  garage::PiResult preview_pi{};
  bool valid = false;
};

class SharedWorkshopHost {
 public:
  static constexpr int kWheelPartEnum = 43;

  void bind(const VfsWorkshopContext* ctx, garage::Garage* garage, int64_t garage_id,
            const shift::catalog::StringTableResolver* loc = nullptr, int discount_percent = 0);

  bool ready() const { return ctx_ != nullptr && garage_ != nullptr && garage_id_ > 0; }
  void set_discount_percent(int pct);
  int discount_percent() const { return discount_percent_; }

  // Lists all retail UpgradeSlots belonging to `cat`.
  std::vector<cars::UpgradeSlot> slots_for_category(WorkshopCategory cat) const;

  // Lists all upgrade options (including List_Wheels when `part_enum == kWheelPartEnum`).
  std::vector<WorkshopPartItem> options_for_slot(int part_enum) const;

  // Evaluates live PI and 5-stat diff when previewing `(part_enum, part_id)`.
  WorkshopPreviewDiff preview_part(int part_enum, int64_t part_id) const;

  // Purchases (if not owned) and fits `(part_enum, part_id)` onto the bound car; debits `credits`.
  bool purchase_and_fit(int part_enum, int64_t part_id, int64_t& credits, std::string* error = nullptr);

  // Plans & applies Auto Upgrade to `target_class` (using UpgradeWizardParts).
  garage::AutoUpgradePlan plan_auto_upgrade(int target_class) const;
  bool apply_auto_upgrade(const garage::AutoUpgradePlan& plan, int64_t& credits, std::string* error = nullptr);

  // Builds the 35 physics-unlocked tuning sliders for the bound car's current fitted state.
  std::vector<garage::TuneSlider> build_tune_sliders(bool metric_units = true) const;
  bool apply_tune_slider(const std::string& key, double value, bool metric_units = true);
  void reset_tuning();

  // Resolves current visual setup (rims, bodykits, ride height, brakes) for 3D preview.
  bool resolve_preview_visual(cars::VisualSetup& out, int override_part_enum = -1, int64_t override_part_id = -1) const;

 private:
  const VfsWorkshopContext* ctx_ = nullptr;
  garage::Garage* garage_ = nullptr;
  int64_t garage_id_ = 0;
  const shift::catalog::StringTableResolver* loc_ = nullptr;
  int discount_percent_ = 0;
};

}  // namespace carview
