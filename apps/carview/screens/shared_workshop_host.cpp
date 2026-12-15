#include "screens/shared_workshop_host.h"

#include <algorithm>
#include <cstdio>

#include "runtime/vfs_workshop_context.h"

namespace carview {
namespace {

const cars::UpgradeSlot* find_upgrade_slot(int part_enum) {
  for (const auto& s : cars::upgrade_slots()) {
    if (s.part_enum == part_enum) return &s;
  }
  return nullptr;
}

WorkshopCategory classify_part_enum(int part_enum) {
  if (part_enum == 0 || part_enum == 1 || (part_enum >= 24 && part_enum <= 29)) return WorkshopCategory::kConversions;
  if (part_enum == 2 || (part_enum >= 34 && part_enum <= 37)) return WorkshopCategory::kAeroAppearance;
  if (part_enum == 3 || part_enum == 4 || part_enum == 38 || part_enum == 39 || part_enum == 40 || part_enum == 41 ||
      part_enum == SharedWorkshopHost::kWheelPartEnum) {
    return WorkshopCategory::kTiresAndRims;
  }
  if (part_enum == 5 || (part_enum >= 8 && part_enum <= 11)) return WorkshopCategory::kPlatformHandling;
  if (part_enum == 6 || part_enum == 7 || part_enum == 30 || part_enum == 31 || part_enum == 32 || part_enum == 33) {
    return WorkshopCategory::kDrivetrain;
  }
  return WorkshopCategory::kEngine;
}

std::string default_level_label(int level, const char* col) {
  static constexpr const char* kLevels[] = {"Stock", "Street", "Sport", "Race", "Pro", "Rally"};
  const char* tier = (level >= 0 && level < 6) ? kLevels[level] : "Upgrade";
  return std::string(tier) + " " + (col ? std::string(col) : std::string("Part"));
}

}  // namespace

const char* workshop_category_name(WorkshopCategory cat) {
  switch (cat) {
    case WorkshopCategory::kEngine:
      return "Engine";
    case WorkshopCategory::kPlatformHandling:
      return "Platform & Handling";
    case WorkshopCategory::kDrivetrain:
      return "Drivetrain";
    case WorkshopCategory::kTiresAndRims:
      return "Tires & Rims";
    case WorkshopCategory::kAeroAppearance:
      return "Aero & Appearance";
    case WorkshopCategory::kConversions:
      return "Conversions";
    default:
      return "Upgrades";
  }
}

void SharedWorkshopHost::bind(const VfsWorkshopContext* ctx, garage::Garage* garage, int64_t garage_id,
                              const shift::catalog::StringTableResolver* loc, int discount_percent) {
  ctx_ = ctx;
  garage_ = garage;
  garage_id_ = garage_id;
  loc_ = loc;
  set_discount_percent(discount_percent);
}

void SharedWorkshopHost::set_discount_percent(int pct) {
  discount_percent_ = std::clamp(pct, 0, 100);
}

std::vector<cars::UpgradeSlot> SharedWorkshopHost::slots_for_category(WorkshopCategory cat) const {
  std::vector<cars::UpgradeSlot> out;
  for (const auto& s : cars::upgrade_slots()) {
    if (classify_part_enum(s.part_enum) == cat) out.push_back(s);
  }
  if (cat == WorkshopCategory::kTiresAndRims) {
    out.push_back(cars::UpgradeSlot{kWheelPartEnum, "WheelStyle", "List_Wheels", 0});
  }
  return out;
}

std::vector<WorkshopPartItem> SharedWorkshopHost::options_for_slot(int part_enum) const {
  std::vector<WorkshopPartItem> out;
  if (!ready() || !ctx_->ready()) return out;
  const garage::Car* gcar = garage_->find(garage_id_);
  if (!gcar) return out;

  if (part_enum == kWheelPartEnum) {
    const auto it = gcar->slots.find("WheelStyle");
    const int64_t fitted_wheel = (it != gcar->slots.end()) ? it->second : 0;
    WorkshopPartItem stock{};
    stock.part_enum = kWheelPartEnum;
    stock.column = "WheelStyle";
    stock.table = "List_Wheels";
    stock.part_id = 0;
    stock.owned = true;
    stock.fitted = (fitted_wheel <= 0);
    stock.is_wheel = true;
    stock.label = "Stock Rims";
    out.push_back(std::move(stock));
    for (const auto& w : ctx_->aftermarket_wheels()) {
      WorkshopPartItem item{};
      item.part_enum = kWheelPartEnum;
      item.column = "WheelStyle";
      item.table = "List_Wheels";
      item.part_id = w.id;
      item.level = 1;
      item.base_price = w.price;
      item.effective_price = garage::discounted_price(w.price, discount_percent_);
      item.owned = w.is_stock || garage_->owns_part(gcar->id, kWheelPartEnum, w.id);
      item.fitted = (fitted_wheel == w.id);
      item.is_wheel = true;
      item.manufacturer = VfsWorkshopContext::resolve_label(loc_, w.manufacturer_key, w.manufacturer_key);
      item.label = VfsWorkshopContext::resolve_label(loc_, w.display_name, w.media_name);
      out.push_back(std::move(item));
    }
    return out;
  }

  const cars::UpgradeSlot* slot = find_upgrade_slot(part_enum);
  if (!slot) return out;
  std::vector<cars::PartRow> all_rows;
  if (!ctx_->db()->options(gcar->car_id, garage::fitted(*gcar), all_rows, nullptr)) return out;

  const auto cur_it = gcar->slots.find(slot->column);
  const int64_t fitted_id = (cur_it != gcar->slots.end()) ? cur_it->second : -1;
  for (const auto& r : all_rows) {
    if (r.part_enum != part_enum) continue;
    WorkshopPartItem item{};
    item.part_enum = r.part_enum;
    item.column = slot->column;
    item.table = r.table;
    item.part_id = r.id;
    item.level = r.level;
    item.base_price = r.price;
    item.effective_price = garage::discounted_price(r.price, discount_percent_);
    item.owned = r.is_stock || garage_->owns_part(gcar->id, part_enum, r.id);
    item.fitted = (fitted_id == r.id) || (fitted_id < 0 && r.is_stock);
    item.label = default_level_label(r.level, slot->column);
    out.push_back(std::move(item));
  }
  return out;
}

WorkshopPreviewDiff SharedWorkshopHost::preview_part(int part_enum, int64_t part_id) const {
  WorkshopPreviewDiff diff{};
  if (!ready() || !ctx_->ready()) return diff;
  const garage::Car* gcar = garage_->find(garage_id_);
  if (!gcar) return diff;
  if (!ctx_->evaluate_pi_and_stats(*gcar, diff.current_pi)) return diff;

  garage::Car preview_car = *gcar;
  if (part_enum == kWheelPartEnum) {
    preview_car.slots["WheelStyle"] = std::max<int64_t>(0, part_id);
  } else if (const cars::UpgradeSlot* slot = find_upgrade_slot(part_enum)) {
    preview_car.slots[slot->column] = part_id;
  } else {
    return diff;
  }
  if (!ctx_->evaluate_pi_and_stats(preview_car, diff.preview_pi)) return diff;
  diff.valid = true;
  return diff;
}

bool SharedWorkshopHost::purchase_and_fit(int part_enum, int64_t part_id, int64_t& credits, std::string* error) {
  if (!ready() || !ctx_->ready()) {
    if (error) *error = "workshop context not ready";
    return false;
  }
  garage::Car* gcar = garage_->find(garage_id_);
  if (!gcar) {
    if (error) *error = "garage car not found";
    return false;
  }

  if (part_enum == kWheelPartEnum) {
    const bool owned = (part_id <= 0) || garage_->owns_part(gcar->id, kWheelPartEnum, part_id);
    int64_t cost = 0;
    if (!owned) {
      for (const auto& w : ctx_->aftermarket_wheels()) {
        if (w.id == part_id) {
          cost = garage::discounted_price(w.price, discount_percent_);
          break;
        }
      }
      if (credits < cost) {
        if (error) *error = "insufficient credits";
        return false;
      }
      credits -= cost;
      garage_->bought.push_back(garage::Bought{gcar->id, kWheelPartEnum, part_id, 0, cost});
    }
    gcar->slots["WheelStyle"] = std::max<int64_t>(0, part_id);
    (void)garage::refresh_car_pi(*gcar, *ctx_->db(), ctx_->physics_settings(), ctx_->pi_config(), ctx_->class_bands());
    return true;
  }

  const cars::UpgradeSlot* slot = find_upgrade_slot(part_enum);
  if (!slot) {
    if (error) *error = "unknown upgrade slot";
    return false;
  }
  std::vector<cars::PartRow> rows;
  if (!ctx_->db()->options(gcar->car_id, garage::fitted(*gcar), rows, error)) return false;
  const cars::PartRow* chosen = nullptr;
  for (const auto& r : rows) {
    if (r.part_enum == part_enum && r.id == part_id) {
      chosen = &r;
      break;
    }
  }
  if (!chosen) {
    if (error) *error = "part option not found";
    return false;
  }
  const garage::FitResult res =
      garage::fit_part_full(*garage_, *ctx_->db(), garage_id_, *chosen, slot->column, discount_percent_, credits,
                            &ctx_->physics_settings(), &ctx_->pi_config(), &ctx_->class_bands());
  if (!res.ok && error) *error = "unable to purchase or fit part";
  return res.ok;
}

garage::AutoUpgradePlan SharedWorkshopHost::plan_auto_upgrade(int target_class) const {
  if (!ready() || !ctx_->ready()) return {};
  return ctx_->plan_auto_upgrade(*garage_, garage_id_, target_class, discount_percent_);
}

bool SharedWorkshopHost::apply_auto_upgrade(const garage::AutoUpgradePlan& plan, int64_t& credits, std::string* error) {
  if (!ready() || !ctx_->ready()) {
    if (error) *error = "workshop context not ready";
    return false;
  }
  return garage::apply_auto_upgrade(*garage_, *ctx_->db(), garage_id_, plan, discount_percent_, credits,
                                    ctx_->physics_settings(), ctx_->pi_config(), ctx_->class_bands(), error);
}

std::vector<garage::TuneSlider> SharedWorkshopHost::build_tune_sliders(bool metric_units) const {
  if (!ready() || !ctx_->ready()) return {};
  const garage::Car* gcar = garage_->find(garage_id_);
  if (!gcar) return {};
  drive::CarParams params{};
  cars::CarPhysics phys{};
  if (!ctx_->build_fitted_params(*gcar, params, &phys)) return {};
  return garage::build_tune_sliders(phys, gcar->tune, metric_units);
}

bool SharedWorkshopHost::apply_tune_slider(const std::string& key, double value, bool metric_units) {
  if (!ready() || !ctx_->ready()) return false;
  garage::Car* gcar = garage_->find(garage_id_);
  if (!gcar) return false;
  drive::CarParams params{};
  cars::CarPhysics phys{};
  if (!ctx_->build_fitted_params(*gcar, params, &phys)) return false;
  return garage::set_tune_slider(gcar->tune, phys, key, value, metric_units);
}

void SharedWorkshopHost::reset_tuning() {
  if (!ready()) return;
  if (garage::Car* gcar = garage_->find(garage_id_)) garage::reset_tune(gcar->tune);
}

bool SharedWorkshopHost::resolve_preview_visual(cars::VisualSetup& out, int override_part_enum,
                                                int64_t override_part_id) const {
  if (!ready() || !ctx_->ready()) return false;
  const garage::Car* gcar = garage_->find(garage_id_);
  if (!gcar) return false;
  garage::Car tmp = *gcar;
  if (override_part_enum == kWheelPartEnum && override_part_id >= 0) {
    tmp.slots["WheelStyle"] = override_part_id;
  } else if (override_part_enum >= 0 && override_part_id >= 0) {
    if (const cars::UpgradeSlot* slot = find_upgrade_slot(override_part_enum)) {
      tmp.slots[slot->column] = override_part_id;
    }
  }
  return ctx_->resolve_visual(tmp, out);
}

}  // namespace carview
