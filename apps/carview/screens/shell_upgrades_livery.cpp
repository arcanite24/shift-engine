#include "screens/shell_host.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <utility>

#include "screens/shell_internal.h"
#include "shift/core/string_utils.h"

namespace carview {
using namespace shell_detail;
using shift::core::lower_ascii;
using shift::core::upper_ascii;
const ShellUpgradeOption* MultiGameShell::find_catalog_option(size_t cat, int level) const {
  if (cat >= kUpgradeCategoryCount || level <= 0) return nullptr;
  const auto* catalog = active_car_upgrade_catalog();
  if (!catalog) return nullptr;
  const UpgradeCategory target_cat = static_cast<UpgradeCategory>(cat);
  for (const auto& opt : *catalog) {
    if (opt.category == target_cat && opt.level == level) {
      return &opt;
    }
  }
  return nullptr;
}

int MultiGameShell::max_upgrade_level(size_t cat) const {
  if (cat >= kUpgradeCategoryCount) return 0;
  int max_lv = 0;
  if (const auto* catalog = active_car_upgrade_catalog()) {
    const UpgradeCategory target_cat = static_cast<UpgradeCategory>(cat);
    for (const auto& opt : *catalog) {
      if (opt.category == target_cat && opt.level > max_lv) {
        max_lv = opt.level;
      }
    }
  }
  return max_lv > 0 ? max_lv : kMaxUpgradeTier;
}

uint64_t MultiGameShell::next_upgrade_cost(size_t cat, int current_tier) const {
  const int max_lv = max_upgrade_level(cat);
  if (cat >= kUpgradeCategoryCount || current_tier < 0 || current_tier >= max_lv) return 0;
  uint64_t base = 0;
  if (const ShellUpgradeOption* opt = find_catalog_option(cat, current_tier + 1)) {
    base = opt->cost_cr;
  } else {
    const uint64_t mult = static_cast<uint64_t>(current_tier + 1);
    base = upgrade_specs()[cat].base_cost * mult;
  }
  if (is_fm4() && context_.fm4_affinity_discount_pct > 0) {
    bool make_matches = context_.fm4_affinity_make.empty();
    if (!make_matches) {
      if (const ShellCarEntry* car = active_car()) {
        make_matches = (lower_ascii(car->make_name) == lower_ascii(context_.fm4_affinity_make));
      }
    }
    if (make_matches) {
      const int disc = std::clamp(context_.fm4_affinity_discount_pct, 0, 100);
      if (disc >= 100) return 0;
      return (base * static_cast<uint64_t>(100 - disc)) / 100u;
    }
  }
  return base;
}

int MultiGameShell::next_upgrade_pi_delta(size_t cat, int current_tier) const {
  const int max_lv = max_upgrade_level(cat);
  if (cat >= kUpgradeCategoryCount || current_tier < 0 || current_tier >= max_lv) return 0;
  if (const ShellUpgradeOption* opt = find_catalog_option(cat, current_tier + 1)) {
    return opt->pi_delta;
  }
  const int prev_cum =
      (current_tier > 0) ? upgrade_specs()[cat].pi_deltas[static_cast<size_t>(std::min(current_tier - 1, 2))] : 0;
  const int next_cum = upgrade_specs()[cat].pi_deltas[static_cast<size_t>(std::min(current_tier, 2))];
  return next_cum - prev_cum;
}

void MultiGameShell::recompute_car_performance(size_t car_idx) {
  if (car_idx >= cars_.size()) return;
  auto& car = cars_[car_idx];
  const auto& base_stats = (car_idx < base_car_stats_.size()) ? base_car_stats_[car_idx] : car.stats_0_10;
  const auto& fitted = car_upgrades_[car_idx];

  int total_pi_delta = 0;
  std::array<float, 5> stats = base_stats;
  for (size_t c = 0; c < kUpgradeCategoryCount; ++c) {
    const int max_lv = max_upgrade_level(c);
    const int t = std::clamp(fitted.levels[c], 0, std::max(1, max_lv));
    if (t <= 0) continue;

    bool used_catalog = false;
    int cat_pi = 0;
    for (int lv = 1; lv <= t; ++lv) {
      if (const ShellUpgradeOption* opt = find_catalog_option(c, lv)) {
        cat_pi += opt->pi_delta;
        used_catalog = true;
      }
    }
    if (used_catalog) {
      total_pi_delta += cat_pi;
    } else {
      total_pi_delta += upgrade_specs()[c].pi_deltas[static_cast<size_t>(std::min(t - 1, 2))];
    }

    const float frac = static_cast<float>(std::min(t, kMaxUpgradeTier)) / static_cast<float>(kMaxUpgradeTier);
    for (size_t s = 0; s < 5; ++s) {
      stats[s] += upgrade_specs()[c].max_stat_bonus[s] * frac;
    }
  }
  for (float& st : stats) {
    st = std::clamp(st, 1.0f, 10.0f);
  }
  car.current_pi = std::clamp(car.base_pi + total_pi_delta, 100, 999);
  car.class_letter = class_letter_for_pi(game_id_, car.current_pi);
  car.stats_0_10 = stats;
}

void MultiGameShell::apply_upgrades_to_tuning(size_t car_idx) {
  if (car_idx >= car_upgrades_.size()) return;
  const auto& tiers = car_upgrades_[car_idx].levels;
  // Brakes (cat 3) -> brake pressure scale
  tuning_.brake_pressure_scale = std::clamp(1.0 + 0.12 * static_cast<double>(tiers[3]), 0.50, 2.00);
  // Suspension (cat 4) -> spring rates & ride height drop
  tuning_.spring_front_n_per_mm = std::clamp(95.0 + 18.0 * static_cast<double>(tiers[4]), 40.0, 260.0);
  tuning_.spring_rear_n_per_mm = std::clamp(82.0 + 16.0 * static_cast<double>(tiers[4]), 40.0, 260.0);
  tuning_.ride_height_front_m = std::clamp(-0.012 * static_cast<double>(tiers[4]), -0.06, 0.06);
  tuning_.ride_height_rear_m = std::clamp(-0.012 * static_cast<double>(tiers[4]), -0.06, 0.06);
  // Tyres (cat 5) -> optimize cold PSI slightly lower for wider contact patch
  if (tiers[5] > 0) {
    tuning_.tyre_psi_front = std::clamp(30.0 - 0.8 * static_cast<double>(tiers[5]), 15.0, 55.0);
    tuning_.tyre_psi_rear = std::clamp(29.5 - 0.8 * static_cast<double>(tiers[5]), 15.0, 55.0);
  }
  // Aero (cat 7) -> downforce front/rear
  tuning_.downforce_front_n = std::clamp(450.0 + 220.0 * static_cast<double>(tiers[7]), 100.0, 1800.0);
  tuning_.downforce_rear_n = std::clamp(680.0 + 320.0 * static_cast<double>(tiers[7]), 150.0, 2400.0);
  // Anti-Roll Bars (cat 9) -> stiffer ARB baseline
  if (tiers[9] > 0) {
    tuning_.arb_front = std::clamp(24.0 + 6.0 * static_cast<double>(tiers[9]), 1.0, 65.0);
    tuning_.arb_rear = std::clamp(18.0 + 5.0 * static_cast<double>(tiers[9]), 1.0, 65.0);
  }
  // Differential (cat 11) -> race lock baseline
  if (tiers[11] > 0) {
    tuning_.diff_accel_rear = std::clamp(0.45 + 0.10 * static_cast<double>(tiers[11]), 0.0, 1.0);
    tuning_.diff_decel_rear = std::clamp(0.25 + 0.08 * static_cast<double>(tiers[11]), 0.0, 1.0);
  }
  // Drivetrain swap (cat 14) -> AWD center torque split
  if (car_upgrades_[car_idx].fitted_drivetrain_swap == 2) {
    tuning_.diff_center_split = 0.65;
  }
}

bool MultiGameShell::buy_or_install_upgrade(size_t cat) {
  if (cat >= kUpgradeCategoryCount || active_car_idx_ >= cars_.size()) return false;
  auto& fitted = car_upgrades_[active_car_idx_];
  int& tier = fitted.levels[cat];
  const int max_lv = max_upgrade_level(cat);
  if (tier >= max_lv) {
    status_banner_ = std::string(upgrade_specs()[cat].name) + " ALREADY AT MAX TIER";
    return false;
  }
  const uint64_t cost = next_upgrade_cost(cat, tier);
  if (credits_ < cost) {
    status_banner_ = "INSUFFICIENT CREDITS FOR " + std::string(upgrade_specs()[cat].name);
    return false;
  }
  const int pi_before = cars_[active_car_idx_].current_pi;
  credits_ -= cost;
  ++tier;

  // Record DB part ID and conversion swap metadata when present (or fallback swap mapping).
  std::string installed_label;
  if (const ShellUpgradeOption* opt = find_catalog_option(cat, tier)) {
    fitted.part_ids[cat] = opt->part_id;
    installed_label = opt->label;
    if (cat == static_cast<size_t>(UpgradeCategory::kEngineSwap) && opt->swap_engine_id >= 0) {
      fitted.fitted_engine_swap_id = opt->swap_engine_id;
    }
    if (cat == static_cast<size_t>(UpgradeCategory::kDrivetrainSwap) && opt->swap_drivetrain >= 0) {
      fitted.fitted_drivetrain_swap = opt->swap_drivetrain;
    }
    if (cat == static_cast<size_t>(UpgradeCategory::kAspirationSwap) && opt->swap_aspiration >= 0) {
      fitted.fitted_aspiration_swap = opt->swap_aspiration;
    }
  } else {
    if (cat == static_cast<size_t>(UpgradeCategory::kEngineSwap)) {
      fitted.fitted_engine_swap_id = tier;
      installed_label = engine_swap_tier_names()[static_cast<size_t>(std::clamp(tier, 0, 3))];
    } else if (cat == static_cast<size_t>(UpgradeCategory::kDrivetrainSwap)) {
      fitted.fitted_drivetrain_swap = (tier == 1) ? 0 : 2;  // 1=RWD, 2+=AWD
      installed_label = drivetrain_swap_tier_names()[static_cast<size_t>(std::clamp(tier, 0, 3))];
    } else if (cat == static_cast<size_t>(UpgradeCategory::kAspirationSwap)) {
      fitted.fitted_aspiration_swap = (tier == 3) ? 2 : 1;  // 1/2=Turbo, 3=Supercharger
      installed_label = aspiration_swap_tier_names()[static_cast<size_t>(std::clamp(tier, 0, 3))];
    } else {
      installed_label = tier_names()[static_cast<size_t>(std::clamp(tier, 0, 3))];
    }
  }

  recompute_car_performance(active_car_idx_);
  apply_upgrades_to_tuning(active_car_idx_);
  dirty_physics_rebuild_ = true;
  const int pi_gain = cars_[active_car_idx_].current_pi - pi_before;

  char buf[128];
  std::snprintf(buf, sizeof(buf), "INSTALLED %s %s (+%d PI)", installed_label.c_str(), upgrade_specs()[cat].name,
                pi_gain);
  status_banner_ = buf;
  return true;
}

bool MultiGameShell::install_conversion_swap(UpgradeCategory swap_cat, int option_level) {
  const size_t cat = static_cast<size_t>(swap_cat);
  if (!is_conversion_category(swap_cat) || active_car_idx_ >= cars_.size()) return false;
  const int max_lv = max_upgrade_level(cat);
  if (option_level < 0 || option_level > max_lv) return false;
  auto& fitted = car_upgrades_[active_car_idx_];
  if (fitted.levels[cat] == option_level) return false;

  uint64_t cost = 0;
  const ShellUpgradeOption* opt = (option_level > 0) ? find_catalog_option(cat, option_level) : nullptr;
  if (option_level > 0) {
    cost = opt ? opt->cost_cr : (upgrade_specs()[cat].base_cost * static_cast<uint64_t>(option_level));
    if (credits_ < cost) {
      status_banner_ = "INSUFFICIENT CREDITS FOR " + std::string(upgrade_specs()[cat].name);
      return false;
    }
    credits_ -= cost;
  }

  fitted.levels[cat] = option_level;
  fitted.part_ids[cat] = opt ? opt->part_id : 0;
  if (swap_cat == UpgradeCategory::kEngineSwap) {
    fitted.fitted_engine_swap_id =
        (option_level == 0) ? -1 : (opt && opt->swap_engine_id >= 0 ? opt->swap_engine_id : option_level);
  } else if (swap_cat == UpgradeCategory::kDrivetrainSwap) {
    fitted.fitted_drivetrain_swap =
        (option_level == 0) ? -1
                            : (opt && opt->swap_drivetrain >= 0 ? opt->swap_drivetrain : (option_level == 1 ? 0 : 2));
  } else if (swap_cat == UpgradeCategory::kAspirationSwap) {
    fitted.fitted_aspiration_swap =
        (option_level == 0) ? -1
                            : (opt && opt->swap_aspiration >= 0 ? opt->swap_aspiration : (option_level == 3 ? 2 : 1));
  }

  recompute_car_performance(active_car_idx_);
  apply_upgrades_to_tuning(active_car_idx_);
  dirty_physics_rebuild_ = true;
  status_banner_ = "FITTED " + std::string(opt && !opt->label.empty() ? opt->label : upgrade_specs()[cat].name);
  return true;
}

bool MultiGameShell::set_active_car_by_media(std::string_view media_name) {
  if (media_name.empty()) return false;
  const std::string target_lo = lower_ascii(media_name);
  for (size_t i = 0; i < cars_.size(); ++i) {
    if (lower_ascii(cars_[i].media_name) == target_lo) {
      active_car_idx_ = i;
      return true;
    }
  }
  return false;
}

void MultiGameShell::apply_car_saved_state(std::string_view media_name, const CarFittedUpgrades& fitted, int saved_pi,
                                           bool owned) {
  if (media_name.empty()) return;
  const std::string target_lo = lower_ascii(media_name);
  for (size_t i = 0; i < cars_.size(); ++i) {
    if (lower_ascii(cars_[i].media_name) != target_lo) continue;
    if (owned) cars_[i].owned = true;
    if (i < car_upgrades_.size()) {
      car_upgrades_[i] = fitted;
    }
    recompute_car_performance(i);
    if (saved_pi >= 100) {
      const int clamped_pi = std::clamp(saved_pi, 100, 999);
      if (clamped_pi != cars_[i].current_pi) {
        const float delta_norm = std::clamp(float(clamped_pi - cars_[i].base_pi) / 300.0f, -0.5f, 1.5f);
        const auto& base_st = (i < base_car_stats_.size()) ? base_car_stats_[i] : cars_[i].stats_0_10;
        for (size_t s = 0; s < 5u; ++s) {
          cars_[i].stats_0_10[s] = std::clamp(base_st[s] + delta_norm * 2.2f, 1.0f, 10.0f);
        }
        cars_[i].current_pi = clamped_pi;
        cars_[i].class_letter = class_letter_for_pi(game_id_, clamped_pi);
      }
    }
    if (i == active_car_idx_) apply_upgrades_to_tuning(i);
    return;
  }
}

std::vector<size_t> MultiGameShell::visible_garage_indices() const {
  const std::string filter = garage_make_filter();
  const bool filter_active = (!filter.empty() && filter != "ALL");
  auto matches_make = [&](const ShellCarEntry& c) {
    if (!filter_active) return true;
    return upper_ascii(sanitize_ui_text(c.make_name)) == filter;
  };

  std::vector<size_t> out;
  out.reserve(cars_.size());
  if (garage_tab_ == 1) {
    for (size_t i = 0; i < cars_.size(); ++i) {
      if (cars_[i].owned && matches_make(cars_[i])) out.push_back(i);
    }
    if (!out.empty() || filter_active) return out;
  }
  for (size_t i = 0; i < cars_.size(); ++i) {
    if (garage_tab_ == 0 && !cars_[i].purchasable) continue;
    if (matches_make(cars_[i])) out.push_back(i);
  }
  if (garage_tab_ == 0 && garage_sort_by_pi_) {
    std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b) {
      if (cars_[a].current_pi != cars_[b].current_pi) return cars_[a].current_pi < cars_[b].current_pi;
      return cars_[a].make_name < cars_[b].make_name;
    });
  }
  return out;
}

void MultiGameShell::clamp_cursors() {
  fh2_pause_tab_ = std::clamp(fh2_pause_tab_, 0, 5);
  const size_t menu_count = is_fh2() ? fh2_pause_tab_items(fh2_pause_tab_).second : 8u;
  main_cursor_ = std::min<size_t>(main_cursor_, menu_count - 1u);
  if (has_fh2_career_events()) {
    event_cursor_ = std::min(event_cursor_, fh2_career_events_.size() - 1);
  } else if (!events_.empty()) {
    event_cursor_ = std::min(event_cursor_, events_.size() - 1);
  } else {
    event_cursor_ = 0;
  }
  if (!events_.empty()) {
    selected_event_idx_ = std::min(selected_event_idx_, events_.size() - 1);
  } else {
    selected_event_idx_ = 0;
  }
  const auto& starter_opts = effective_starter_options();
  if (!starter_opts.empty()) {
    starter_cursor_ = std::min(starter_cursor_, starter_opts.size() - 1);
  } else {
    starter_cursor_ = 0;
  }
  if (garage_makes_.empty()) {
    garage_makes_.push_back("ALL");
  }
  garage_make_idx_ = std::min(garage_make_idx_, garage_makes_.size() - 1u);
  const auto vis = visible_garage_indices();
  if (!vis.empty()) {
    garage_cursor_ = std::min(garage_cursor_, vis.size() - 1);
  } else {
    garage_cursor_ = 0;
  }
  if (!cars_.empty()) {
    active_car_idx_ = std::min(active_car_idx_, cars_.size() - 1);
  } else {
    active_car_idx_ = 0;
  }
  upgrade_cursor_ = std::min(upgrade_cursor_, kUpgradeCategoryCount - 1);
  tuning_cursor_ = std::min(tuning_cursor_, kTuningSliderCount - 1);
  prerace_tab_ = (prerace_tab_ == 1) ? 1 : 0;
  prerace_cursor_ = std::min<size_t>(prerace_cursor_, prerace_tab_ == 0 ? 4u : 5u);
  perk_cursor_ = std::min<size_t>(perk_cursor_, kFh2PerkCount - 1u);

  livery_tab_ = std::clamp(livery_tab_, 0, 2);
  livery_paint_row_ = std::min<size_t>(livery_paint_row_, 2u);
  livery_finish_idx_ = std::min(livery_finish_idx_, kPaintFinishCount - 1);
  livery_swatch_idx_ = std::min(livery_swatch_idx_, kPaintSwatchCount - 1);
  livery_preset_idx_ = std::min(livery_preset_idx_, kLiveryPresetCount - 1);
  livery_vinyl_row_ = std::min(livery_vinyl_row_, kLiveryVinylRowCount - 1);
  livery_shape_idx_ = std::min(livery_shape_idx_, kVinylShapeCount - 1);
  livery_ink_idx_ = std::min(livery_ink_idx_, kVinylInkCount - 1);
  if (!livery_doc_.layers.empty()) {
    livery_layer_cursor_ = std::min(livery_layer_cursor_, livery_doc_.layers.size() - 1);
  } else {
    livery_layer_cursor_ = 0;
  }
}

void MultiGameShell::init_default_livery() {
  livery_doc_ = cars::livery::LiveryDocument{};
  livery_doc_.name = is_fh2() ? "Horizon Custom" : (is_fm4() ? "Motorsport 4 Custom" : "Motorsport Custom");
  livery_doc_.base_paint_rgb = paint_swatches()[0].rgb;
  livery_doc_.base_finish = paint_finishes()[1].finish;

  // Two clean starter racing stripes across the top centerline.
  cars::livery::VinylLayer stripe_l{};
  stripe_l.side = cars::livery::VinylSide::kTop;
  stripe_l.shape = cars::livery::VinylShapeKind::kStripe;
  stripe_l.blend = cars::livery::VinylBlendMode::kAlpha;
  stripe_l.finish = cars::livery::VinylFinish::kGloss;
  stripe_l.x = 0.44f;
  stripe_l.y = 0.50f;
  stripe_l.scale_x = 0.09f;
  stripe_l.scale_y = 0.90f;
  stripe_l.rotation_deg = 0.0f;
  stripe_l.rgba = vinyl_inks()[0].rgba;
  stripe_l.visible = true;
  (void)livery_doc_.add_layer(stripe_l);

  cars::livery::VinylLayer stripe_r = stripe_l;
  stripe_r.x = 0.56f;
  (void)livery_doc_.add_layer(stripe_r);

  livery_tab_ = 0;
  livery_paint_row_ = 0;
  livery_finish_idx_ = 1;  // METALLIC
  livery_swatch_idx_ = 0;  // ROSSO CORSA
  livery_preset_idx_ = 0;  // MOTORSPORT
  livery_vinyl_row_ = 0;
  livery_shape_idx_ = 0;  // RACING STRIPE
  livery_ink_idx_ = 0;    // GLOSS WHITE
  livery_layer_cursor_ = 0;
  saved_livery_snapshot_.clear();
}

void MultiGameShell::set_livery_document(const cars::livery::LiveryDocument& doc) {
  livery_doc_ = doc;
  switch (livery_doc_.base_finish) {
    case cars::livery::VinylFinish::kGloss:
      livery_finish_idx_ = 0;
      break;
    case cars::livery::VinylFinish::kMetallic:
      livery_finish_idx_ = 1;
      break;
    case cars::livery::VinylFinish::kMatte:
      livery_finish_idx_ = 2;
      break;
    case cars::livery::VinylFinish::kChrome:
      livery_finish_idx_ = 3;
      break;
  }
  clamp_cursors();
}

void MultiGameShell::set_livery_tab(int tab) {
  livery_tab_ = std::clamp(tab, 0, 2);
  clamp_cursors();
}

std::string MultiGameShell::export_livery_text() const {
  return cars::livery::LiveryCompositor::serialize_livery(livery_doc_);
}

bool MultiGameShell::import_livery_text(std::string_view text) {
  cars::livery::LiveryDocument parsed;
  std::string err;
  if (!cars::livery::LiveryCompositor::parse_livery(text, parsed, &err)) {
    status_banner_ = "LIVERY IMPORT FAILED";
    return false;
  }
  set_livery_document(parsed);
  status_banner_ =
      "LOADED LIVERY: " + (livery_doc_.name.empty() ? std::string("CUSTOM") : upper_ascii(livery_doc_.name));
  return true;
}

void MultiGameShell::set_disc_vinyl_shapes(std::vector<std::string> shape_names) {
  disc_vinyl_shapes_ = std::move(shape_names);
}

void MultiGameShell::apply_livery_finish(size_t finish_idx) {
  livery_finish_idx_ = std::min(finish_idx, kPaintFinishCount - 1);
  livery_doc_.base_finish = paint_finishes()[livery_finish_idx_].finish;
  status_banner_ = std::string("PAINT FINISH: ") + paint_finishes()[livery_finish_idx_].name;
}

void MultiGameShell::apply_livery_swatch(size_t swatch_idx) {
  livery_swatch_idx_ = std::min(swatch_idx, kPaintSwatchCount - 1);
  livery_doc_.base_paint_rgb = paint_swatches()[livery_swatch_idx_].rgb;
  status_banner_ = std::string("BASE PAINT: ") + paint_swatches()[livery_swatch_idx_].full_name;
}

void MultiGameShell::load_livery_preset(size_t preset_idx) {
  livery_preset_idx_ = std::min(preset_idx, kLiveryPresetCount - 1);
  const auto& spec = livery_presets()[livery_preset_idx_];
  if (std::string_view(spec.key) == "clean") {
    cars::livery::LiveryDocument clean_doc{};
    clean_doc.name = "Clean Stock";
    clean_doc.base_paint_rgb = paint_swatches()[livery_swatch_idx_].rgb;
    clean_doc.base_finish = paint_finishes()[livery_finish_idx_].finish;
    livery_doc_ = std::move(clean_doc);
    livery_layer_cursor_ = 0;
  } else {
    set_livery_document(cars::livery::LiveryCompositor::make_preset_livery(spec.key));
  }
  status_banner_ = std::string("LOADED PRESET: ") + spec.label;
}

bool MultiGameShell::stamp_new_vinyl_layer() {
  const auto& shape_spec = vinyl_shapes()[std::min(livery_shape_idx_, kVinylShapeCount - 1)];
  const auto& ink_spec = vinyl_inks()[std::min(livery_ink_idx_, kVinylInkCount - 1)];

  cars::livery::VinylLayer layer{};
  layer.side = cars::livery::VinylSide::kLeft;
  layer.shape = shape_spec.shape;
  layer.blend = cars::livery::VinylBlendMode::kAlpha;
  layer.finish = cars::livery::VinylFinish::kGloss;
  layer.x = 0.50f;
  layer.y = 0.50f;
  layer.scale_x = shape_spec.default_scale_x;
  layer.scale_y = shape_spec.default_scale_y;
  layer.rotation_deg = 0.0f;
  layer.rgba = ink_spec.rgba;
  layer.number_value = (shape_spec.shape == cars::livery::VinylShapeKind::kNumberPlate) ? 27 : 0;
  layer.visible = true;

  if (!livery_doc_.add_layer(layer)) {
    status_banner_ = "SIDE LAYER LIMIT REACHED (1000)";
    return false;
  }
  livery_layer_cursor_ = livery_doc_.layers.size() - 1;
  char buf[96];
  std::snprintf(buf, sizeof(buf), "STAMPED %s (LAYER %zu)", shape_spec.full_name, livery_doc_.layers.size());
  status_banner_ = buf;
  return true;
}

bool MultiGameShell::mirror_active_vinyl_layer() {
  if (livery_doc_.layers.empty()) {
    status_banner_ = "NO ACTIVE LAYER TO MIRROR";
    return false;
  }
  const size_t idx = std::min(livery_layer_cursor_, livery_doc_.layers.size() - 1);
  const cars::livery::VinylLayer src = livery_doc_.layers[idx];
  cars::livery::VinylLayer mirrored = src;
  if (src.side == cars::livery::VinylSide::kLeft) {
    mirrored.side = cars::livery::VinylSide::kRight;
  } else if (src.side == cars::livery::VinylSide::kRight) {
    mirrored.side = cars::livery::VinylSide::kLeft;
  }
  mirrored.x = std::clamp(1.0f - src.x, 0.0f, 1.0f);
  float neg_rot = std::fmod(-src.rotation_deg, 360.0f);
  if (neg_rot < 0.0f) neg_rot += 360.0f;
  if (neg_rot >= 359.5f) neg_rot = 0.0f;
  mirrored.rotation_deg = neg_rot;
  mirrored.skew_x = -src.skew_x;
  mirrored.mirror_x = !src.mirror_x;

  if (!livery_doc_.add_layer(mirrored)) {
    status_banner_ = "MIRROR FAILED - 1000 LAYER LIMIT";
    return false;
  }
  livery_layer_cursor_ = livery_doc_.layers.size() - 1;
  char buf[96];
  std::snprintf(buf, sizeof(buf), "MIRRORED LAYER TO %s (%zu TOTAL)", vinyl_side_label(mirrored.side),
                livery_doc_.layers.size());
  status_banner_ = buf;
  return true;
}

bool MultiGameShell::delete_active_vinyl_layer() {
  if (livery_doc_.layers.empty()) {
    status_banner_ = "NO LAYER TO DELETE";
    return false;
  }
  const size_t idx = std::min(livery_layer_cursor_, livery_doc_.layers.size() - 1);
  livery_doc_.layers.erase(livery_doc_.layers.begin() + static_cast<std::ptrdiff_t>(idx));
  clamp_cursors();
  char buf[96];
  std::snprintf(buf, sizeof(buf), "DELETED LAYER (%zu REMAINING)", livery_doc_.layers.size());
  status_banner_ = buf;
  return true;
}

bool MultiGameShell::reorder_active_vinyl_layer(int delta) {
  if (livery_doc_.layers.size() < 2 || delta == 0) return false;
  const size_t idx = std::min(livery_layer_cursor_, livery_doc_.layers.size() - 1);
  if (delta < 0 && idx == 0) return false;
  if (delta > 0 && idx + 1 >= livery_doc_.layers.size()) return false;
  const size_t target = (delta < 0) ? (idx - 1) : (idx + 1);
  std::swap(livery_doc_.layers[idx], livery_doc_.layers[target]);
  livery_layer_cursor_ = target;
  char buf[96];
  std::snprintf(buf, sizeof(buf), "MOVED LAYER TO SLOT #%zu", target + 1);
  status_banner_ = buf;
  return true;
}

MultiGameShell::BenchmarkReadout MultiGameShell::compute_live_benchmarks(const ShellCarEntry* car) const {
  BenchmarkReadout b{};
  const int pi = car ? car->current_pi : 500;
  const float spd_stat = car ? car->stats_0_10[0] : 6.5f;
  const float hdl_stat = car ? car->stats_0_10[1] : 6.2f;
  const float acc_stat = car ? car->stats_0_10[2] : 6.8f;
  const float lch_stat = car ? car->stats_0_10[3] : 6.4f;

  // Responsive physics-aligned benchmark estimates driven by PI, stats, and live MotorsportTuning.
  const double fd_norm = (tuning_.final_drive - 3.70) / 1.50;
  const double aero_total = (tuning_.downforce_front_n + tuning_.downforce_rear_n) / 1000.0;
  const double psi_opt =
      1.0 - 0.012 * (std::fabs(tuning_.tyre_psi_front - 28.5) + std::fabs(tuning_.tyre_psi_rear - 28.0));
  const double diff_launch = 0.08 * (tuning_.diff_accel_rear - 0.45);

  const double base_0_100 = 7.4 - 0.36 * static_cast<double>(acc_stat) - 0.14 * static_cast<double>(lch_stat) -
                            0.0012 * static_cast<double>(pi - 500);
  b.zero_to_100_s = std::clamp(base_0_100 - 0.24 * fd_norm - diff_launch + (1.0 - psi_opt) * 0.45, 1.85, 11.5);

  const double base_top = 188.0 + 18.5 * static_cast<double>(spd_stat) + 0.075 * static_cast<double>(pi - 500);
  b.top_speed_kmh = std::clamp(base_top - 22.0 * fd_norm - 9.5 * (aero_total - 1.13), 150.0, 445.0);

  const double base_latg = 0.72 + 0.085 * static_cast<double>(hdl_stat) + 0.00035 * static_cast<double>(pi - 500);
  b.lat_g_120 = std::clamp((base_latg + 0.14 * (aero_total - 1.13)) * std::clamp(psi_opt, 0.80, 1.05), 0.75, 2.85);

  b.pi = pi;
  b.class_letter = class_letter_for_pi(game_id_, pi);
  return b;
}

}  // namespace carview
