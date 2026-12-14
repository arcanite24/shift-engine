#include "screens/shell_host.h"
#include "titles/shared/shell_title_profiles.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <utility>

#include "race/rewards.h"
#include "runtime/opponent_difficulty.h"
#include "screens/shell_internal.h"
#include "shift/core/string_utils.h"

namespace carview {
using namespace shell_detail;
using shift::core::lower_ascii;
using shift::core::upper_ascii;
void MultiGameShell::init(std::string game_id, std::string badge, uint64_t start_credits, uint32_t start_level,
                          uint64_t start_xp) {
  game_id_ = lower_ascii(game_id.empty() ? std::string_view("fm3") : std::string_view(game_id));
  badge_ = upper_ascii(badge.empty() ? std::string_view(game_id_) : std::string_view(badge));
  credits_ = start_credits;
  driver_level_ = std::max<uint32_t>(1u, start_level);
  driver_xp_ = start_xp;
  screen_ = ShellScreen::kHidden;
  main_cursor_ = 0;
  event_cursor_ = 0;
  garage_tab_ = 0;
  garage_cursor_ = 0;
  upgrade_tab_ = 0;
  upgrade_cursor_ = 0;
  tuning_cursor_ = 0;
  prerace_tab_ = 0;
  prerace_cursor_ = 4;
  assist_list_cursor_ = 0;
  perk_cursor_ = 12;
  starter_cursor_ = 0;
  livery_idx_ = 0;
  dirty_physics_rebuild_ = false;
  default_available_upgrades_.clear();
  car_available_upgrades_.clear();
  post_race_claimed_ = false;
  status_banner_.clear();
  context_ = ShellContext{};
  fh2_career_events_.clear();
  fh2_starter_options_.clear();
  fh2_barn_finds_.clear();
  fh2_perks_.clear();
  fh2_pause_tab_ = 0;
  title_logo_uv_ = {0.0f, 0.0f, 0.0f, 0.0f};
  title_logo_aspect_ = 2.4f;
  has_title_logo_ = false;
  init_default_livery();

  if (events_.empty()) {
    events_ = default_events_for_game(is_fh2(), is_fm4());
    selected_event_idx_ = 0;
  }
  for (size_t i = 0; i < cars_.size(); ++i) {
    recompute_car_performance(i);
  }
  rebuild_garage_makes();
  clamp_cursors();
}

void MultiGameShell::set_catalog_cars(std::vector<ShellCarEntry> cars) {
  cars_ = std::move(cars);
  base_car_stats_.resize(cars_.size());
  car_upgrades_.assign(cars_.size(), CarFittedUpgrades{});

  size_t first_owned = cars_.size();
  for (size_t i = 0; i < cars_.size(); ++i) {
    cars_[i].base_pi = std::clamp(cars_[i].base_pi, 100, 999);
    cars_[i].current_pi = std::clamp(cars_[i].current_pi > 0 ? cars_[i].current_pi : cars_[i].base_pi, 100, 999);
    cars_[i].class_letter = class_letter_for_pi(game_id_, cars_[i].current_pi);
    for (float& st : cars_[i].stats_0_10) {
      st = std::isfinite(st) ? std::clamp(st, 1.0f, 10.0f) : 5.0f;
    }
    base_car_stats_[i] = cars_[i].stats_0_10;
    if (cars_[i].owned && first_owned == cars_.size()) {
      first_owned = i;
    }
  }
  active_car_idx_ = (first_owned < cars_.size()) ? first_owned : 0;
  rebuild_garage_makes();
  clamp_cursors();
}

void MultiGameShell::set_car_artwork(size_t car_idx, std::array<float, 4> thumb_uv, bool has_thumb,
                                     std::array<float, 4> make_logo_uv, bool has_make_logo) {
  if (car_idx >= cars_.size()) return;
  cars_[car_idx].thumb_uv = thumb_uv;
  cars_[car_idx].has_thumb = has_thumb && uv_rect_valid(thumb_uv);
  cars_[car_idx].make_logo_uv = make_logo_uv;
  cars_[car_idx].has_make_logo = has_make_logo && uv_rect_valid(make_logo_uv);
}

void MultiGameShell::set_car_side_thumb(size_t car_idx, std::array<float, 4> side_uv, bool has_side) {
  if (car_idx >= cars_.size()) return;
  cars_[car_idx].side_thumb_uv = side_uv;
  cars_[car_idx].has_side_thumb = has_side && uv_rect_valid(side_uv);
}

void MultiGameShell::set_title_logo(std::array<float, 4> logo_uv, float aspect_w_over_h) {
  if (!uv_rect_valid(logo_uv)) {
    title_logo_uv_ = {0.0f, 0.0f, 0.0f, 0.0f};
    has_title_logo_ = false;
    return;
  }
  title_logo_uv_ = logo_uv;
  title_logo_aspect_ =
      (std::isfinite(aspect_w_over_h) && aspect_w_over_h > 0.1f) ? std::clamp(aspect_w_over_h, 0.25f, 8.0f) : 2.4f;
  has_title_logo_ = true;
}

bool MultiGameShell::set_car_owned_by_media(std::string_view media_name, bool owned) {
  const std::string target = lower_ascii(media_name);
  if (target.empty()) return false;
  for (auto& c : cars_) {
    if (lower_ascii(c.media_name) == target) {
      c.owned = owned;
      return true;
    }
  }
  return false;
}

void MultiGameShell::set_events(std::vector<ShellEventEntry> events) {
  events_ = std::move(events);
  selected_event_idx_ = 0;
  event_cursor_ = 0;
  clamp_cursors();
}

void MultiGameShell::set_fh2_career_events(std::vector<Fh2CareerEventRow> rows) {
  fh2_career_events_ = std::move(rows);
  event_cursor_ = 0;
  clamp_cursors();
}

void MultiGameShell::set_fh2_starter_options(std::vector<Fh2StarterOption> opts) {
  fh2_starter_options_ = std::move(opts);
  for (auto& opt : fh2_starter_options_) {
    opt.pi = std::clamp(opt.pi, 100, 999);
    if (opt.class_letter.empty()) {
      opt.class_letter = class_letter_for_pi("fh2", opt.pi);
    }
  }
  starter_cursor_ = 0;
  clamp_cursors();
}

void MultiGameShell::set_fh2_barn_finds(std::vector<Fh2BarnFindRow> barns) {
  fh2_barn_finds_ = std::move(barns);
  for (auto& b : fh2_barn_finds_) {
    if (!std::isfinite(b.restore_pct)) b.restore_pct = 0.0f;
  }
}

void MultiGameShell::set_fh2_perks(std::vector<ShellFh2PerkEntry> perks) {
  fh2_perks_ = std::move(perks);
  for (auto& p : fh2_perks_) {
    p.cost_sp = std::max(1, p.cost_sp);
  }
}

void MultiGameShell::set_tuning(const drive::MotorsportTuning& tuning) {
  tuning_ = tuning;
}

void MultiGameShell::apply_tuning(const drive::MotorsportTuning& tuning) {
  tuning_ = tuning;
  dirty_physics_rebuild_ = true;
}

void MultiGameShell::set_assists(const DrivingAssistsConfig& assists) {
  assists_ = assists;
}

void MultiGameShell::set_available_upgrades(std::vector<ShellUpgradeOption> options) {
  default_available_upgrades_ = std::move(options);
}

void MultiGameShell::set_available_upgrades_for_car(const std::string& car_media,
                                                    std::vector<ShellUpgradeOption> options) {
  if (car_media.empty()) {
    default_available_upgrades_ = std::move(options);
    return;
  }
  car_available_upgrades_[car_media] = std::move(options);
}

const std::vector<ShellUpgradeOption>* MultiGameShell::active_car_upgrade_catalog() const {
  if (active_car_idx_ < cars_.size()) {
    const auto it = car_available_upgrades_.find(cars_[active_car_idx_].media_name);
    if (it != car_available_upgrades_.end() && !it->second.empty()) {
      return &it->second;
    }
  }
  return default_available_upgrades_.empty() ? nullptr : &default_available_upgrades_;
}

const std::vector<ShellUpgradeOption>& MultiGameShell::available_upgrades() const {
  if (const auto* active = active_car_upgrade_catalog()) return *active;
  return default_available_upgrades_;
}

std::vector<ShellUpgradeOption> MultiGameShell::available_upgrades_for_category(UpgradeCategory cat) const {
  std::vector<ShellUpgradeOption> out;
  if (const auto* catalog = active_car_upgrade_catalog()) {
    for (const auto& opt : *catalog) {
      if (opt.category == cat) {
        out.push_back(opt);
      }
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const ShellUpgradeOption& a, const ShellUpgradeOption& b) { return a.level < b.level; });
  }
  return out;
}

const char* MultiGameShell::upgrade_category_name(UpgradeCategory cat) {
  const size_t idx = static_cast<size_t>(cat);
  return idx < kUpgradeCategoryCount ? upgrade_specs()[idx].name : "UPGRADE";
}

bool MultiGameShell::is_conversion_category(UpgradeCategory cat) {
  return static_cast<size_t>(cat) >= kConversionCategoryStart && static_cast<size_t>(cat) < kUpgradeCategoryCount;
}

void MultiGameShell::set_post_race(const PostRaceSummary& summary) {
  post_race_ = summary;
  post_race_.level_progress_01 =
      std::isfinite(post_race_.level_progress_01) ? std::clamp(post_race_.level_progress_01, 0.0f, 1.0f) : 0.0f;
  post_race_claimed_ = false;
}

void MultiGameShell::set_context(const ShellContext& ctx) {
  context_ = ctx;
  context_.fm4_world_tour_max_seasons = std::max(1, context_.fm4_world_tour_max_seasons);
  context_.fm4_world_tour_season = std::clamp(context_.fm4_world_tour_season, 1, context_.fm4_world_tour_max_seasons);
  context_.fm4_affinity_level = std::clamp(context_.fm4_affinity_level, 0, 50);
  context_.fm4_affinity_discount_pct = std::clamp(context_.fm4_affinity_discount_pct, 0, 100);
  context_.fh2_skill_points = std::max(0, context_.fh2_skill_points);
  context_.fh2_pending_wheelspins = std::max(0, context_.fh2_pending_wheelspins);
  context_.fh2_bucket_lists_total = std::max(1, context_.fh2_bucket_lists_total);
  context_.fh2_bucket_lists_done = std::clamp(context_.fh2_bucket_lists_done, 0, context_.fh2_bucket_lists_total);
  context_.fh2_championships_done = std::max(0, context_.fh2_championships_done);
}

std::string MultiGameShell::format_fm4_status_line() const {
  const int max_s = std::max(1, context_.fm4_world_tour_max_seasons);
  const int cur_s = std::clamp(context_.fm4_world_tour_season, 1, max_s);
  const int aff_lv = std::clamp(context_.fm4_affinity_level, 0, 50);
  const int disc = std::clamp(context_.fm4_affinity_discount_pct, 0, 100);

  std::string out = "WORLD TOUR SEASON " + std::to_string(cur_s) + "/" + std::to_string(max_s);
  out += " | ";
  if (!context_.fm4_affinity_make.empty()) {
    out += upper_ascii(context_.fm4_affinity_make) + " ";
  }
  out += "AFFINITY LV " + std::to_string(aff_lv);
  if (disc >= 100) {
    out += " (100% FREE PARTS)";
  } else if (disc > 0) {
    out += " (-" + std::to_string(disc) + "% PARTS)";
  }
  if (context_.fm4_loyalty_imported) {
    out += " | FM3 LOYALTY";
  }
  return out;
}

void MultiGameShell::open(ShellScreen screen) {
  screen_ = screen;
  if (screen == ShellScreen::kPreRace) {
    prerace_tab_ = 0;
    prerace_cursor_ = 4;  // focus START RACE by default for fast launch
  } else if (screen == ShellScreen::kStarterCar) {
    starter_cursor_ = 0;
  }
  clamp_cursors();
}

void MultiGameShell::open_starter_car_picker() {
  open(ShellScreen::kStarterCar);
}

void MultiGameShell::open_from_arg(std::string_view arg) {
  const std::string key = lower_ascii(arg);
  if (key == "buy" || key == "autoshow" || key == "dealer" || key == "buycars") {
    garage_tab_ = 0;
    open(ShellScreen::kGarage);
    return;
  }
  if (key == "garage" || key == "mycars") {
    garage_tab_ = 1;
    open(ShellScreen::kGarage);
    return;
  }
  if (key == "tuning" || key == "tune") {
    upgrade_tab_ = 1;
    open(ShellScreen::kUpgradeTuning);
    return;
  }
  if (key == "upgrade" || key == "upgrades") {
    upgrade_tab_ = 0;
    open(ShellScreen::kUpgradeTuning);
    return;
  }
  if (key == "vinyl") {
    livery_tab_ = 1;
    open(ShellScreen::kLiveryEditor);
    return;
  }
  if (key == "paint" || key == "livery" || key == "editor" || key == "liveryeditor") {
    livery_tab_ = 0;
    open(ShellScreen::kLiveryEditor);
    return;
  }
  open(parse_screen_arg(arg));
}

void MultiGameShell::close() {
  screen_ = ShellScreen::kHidden;
}

ShellScreen MultiGameShell::parse_screen_arg(std::string_view s) {
  const std::string key = lower_ascii(s);
  if (key == "main" || key == "menu" || key == "home" || key == "hub") return ShellScreen::kMainMenu;
  if (key == "events" || key == "event" || key == "career" || key == "roadtrip") return ShellScreen::kEventPicker;
  if (key == "garage" || key == "buy" || key == "autoshow" || key == "mycars" || key == "cars")
    return ShellScreen::kGarage;
  if (key == "upgrade" || key == "upgrades" || key == "tuning" || key == "tune") return ShellScreen::kUpgradeTuning;
  if (key == "prerace" || key == "pre-race" || key == "pre_race" || key == "grid") return ShellScreen::kPreRace;
  if (key == "postrace" || key == "post-race" || key == "post_race" || key == "results" || key == "podium")
    return ShellScreen::kPostRace;
  if (key == "livery" || key == "paint" || key == "vinyl" || key == "editor" || key == "liveryeditor")
    return ShellScreen::kLiveryEditor;
  if (key == "perks" || key == "perk" || key == "skills" || key == "skill") return ShellScreen::kPerks;
  if (key == "wheelspin" || key == "wheelspins" || key == "spin") return ShellScreen::kWheelspin;
  if (key == "starter" || key == "startercar" || key == "starter_car" || key == "starter-car" || key == "firstcar")
    return ShellScreen::kStarterCar;
  return ShellScreen::kHidden;
}

const char* MultiGameShell::screen_name(ShellScreen s) {
  switch (s) {
    case ShellScreen::kHidden:
      return "HIDDEN";
    case ShellScreen::kMainMenu:
      return "MAIN MENU";
    case ShellScreen::kEventPicker:
      return "EVENT PICKER";
    case ShellScreen::kGarage:
      return "GARAGE";
    case ShellScreen::kUpgradeTuning:
      return "UPGRADE & TUNING";
    case ShellScreen::kPreRace:
      return "PRE-RACE";
    case ShellScreen::kPostRace:
      return "POST-RACE";
    case ShellScreen::kLiveryEditor:
      return "LIVERY EDITOR";
    case ShellScreen::kPerks:
      return "PERKS";
    case ShellScreen::kStarterCar:
      return "STARTER CAR";
    case ShellScreen::kWheelspin:
      return "WHEELSPIN";
  }
  return "HIDDEN";
}

std::string MultiGameShell::class_letter_for_pi(std::string_view game_id, int pi) {
  const int p = std::clamp(pi, 100, 999);
  if (shell_titles::title_uses_horizon_pi_scale(game_id)) {
    if (p <= 500) return "D";
    if (p <= 600) return "C";
    if (p <= 700) return "B";
    if (p <= 800) return "A";
    if (p <= 900) return "S1";
    if (p <= 998) return "S2";
    return "X";
  }
  if (p <= 200) return "F";
  if (p <= 275) return "E";
  if (p <= 350) return "D";
  if (p <= 425) return "C";
  if (p <= 500) return "B";
  if (p <= 600) return "A";
  if (p <= 700) return "S";
  if (p <= 800) return "R3";
  if (p <= 875) return "R2";
  return "R1";
}

bool MultiGameShell::is_fh2() const {
  return shell_titles::resolve_shell_title_profile(game_id_, badge_).is_horizon_festival;
}

bool MultiGameShell::has_fh2_career_events() const {
  return is_fh2() && !fh2_career_events_.empty();
}

const std::vector<Fh2StarterOption>& MultiGameShell::effective_starter_options() const {
  return fh2_starter_options_;
}

int MultiGameShell::first_claimable_barn_find_slot() const {
  for (size_t i = 0; i < fh2_barn_finds_.size(); ++i) {
    if (fh2_barn_finds_[i].restored && !fh2_barn_finds_[i].claimed) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

bool MultiGameShell::is_fm4() const {
  return shell_titles::resolve_shell_title_profile(game_id_, badge_).is_motorsport_v4;
}

uint32_t MultiGameShell::accent_color() const {
  return shell_titles::resolve_shell_title_profile(game_id_, badge_).accent_color;
}

uint32_t MultiGameShell::secondary_color() const {
  return shell_titles::resolve_shell_title_profile(game_id_, badge_).secondary_color;
}

uint32_t MultiGameShell::card_bg_top() const {
  return shell_titles::resolve_shell_title_profile(game_id_, badge_).card_bg_top;
}

uint32_t MultiGameShell::card_bg_bottom() const {
  return shell_titles::resolve_shell_title_profile(game_id_, badge_).card_bg_bottom;
}

uint32_t MultiGameShell::card_border_color() const {
  return shell_titles::resolve_shell_title_profile(game_id_, badge_).card_border;
}

int MultiGameShell::active_car_pi() const {
  if (active_car_idx_ < cars_.size()) return cars_[active_car_idx_].current_pi;
  return 500;
}

std::string MultiGameShell::active_car_media() const {
  if (active_car_idx_ < cars_.size()) return cars_[active_car_idx_].media_name;
  return {};
}

const ShellCarEntry* MultiGameShell::active_car() const {
  return active_car_idx_ < cars_.size() ? &cars_[active_car_idx_] : nullptr;
}

const ShellEventEntry* MultiGameShell::selected_event() const {
  return selected_event_idx_ < events_.size() ? &events_[selected_event_idx_] : nullptr;
}

int MultiGameShell::upgrade_tier(size_t cat) const {
  if (cat >= kUpgradeCategoryCount || active_car_idx_ >= car_upgrades_.size()) return 0;
  return car_upgrades_[active_car_idx_].levels[cat];
}

CarFittedUpgrades MultiGameShell::fitted_upgrades() const {
  return fitted_upgrades_for_car(active_car_idx_);
}

CarFittedUpgrades MultiGameShell::fitted_upgrades_for_car(size_t car_idx) const {
  if (car_idx >= car_upgrades_.size()) return CarFittedUpgrades{};
  return car_upgrades_[car_idx];
}

bool MultiGameShell::consume_dirty_physics_rebuild() {
  const bool was = dirty_physics_rebuild_;
  dirty_physics_rebuild_ = false;
  return was;
}

void MultiGameShell::set_upgrade_tab(int tab) {
  upgrade_tab_ = (tab == 1) ? 1 : 0;
}

void MultiGameShell::set_prerace_tab(int tab) {
  const int clamped = (tab == 1) ? 1 : 0;
  if (prerace_tab_ != clamped) {
    prerace_tab_ = clamped;
    prerace_cursor_ = (prerace_tab_ == 0) ? 4u : 5u;
  }
  clamp_cursors();
}

void MultiGameShell::set_garage_buy_mode(bool buy_mode) {
  garage_tab_ = buy_mode ? 0 : 1;
  clamp_cursors();
}

void MultiGameShell::set_main_cursor(size_t idx) {
  main_cursor_ = idx;
  clamp_cursors();
}

void MultiGameShell::set_event_cursor(size_t idx) {
  event_cursor_ = idx;
  clamp_cursors();
}

void MultiGameShell::set_garage_cursor(size_t idx) {
  garage_cursor_ = idx;
  clamp_cursors();
}

void MultiGameShell::set_upgrade_cursor(size_t idx) {
  upgrade_cursor_ = idx;
  clamp_cursors();
}

void MultiGameShell::set_tuning_cursor(size_t idx) {
  tuning_cursor_ = idx;
  clamp_cursors();
}

void MultiGameShell::set_prerace_cursor(size_t idx) {
  prerace_cursor_ = idx;
  clamp_cursors();
}

void MultiGameShell::set_perk_cursor(size_t idx) {
  perk_cursor_ = std::min<size_t>(idx, kFh2PerkCount - 1u);
}

void MultiGameShell::set_starter_cursor(size_t idx) {
  starter_cursor_ = idx;
  clamp_cursors();
}

void MultiGameShell::set_fh2_pause_tab(int tab) {
  const int clamped = std::clamp(tab, 0, 5);
  if (fh2_pause_tab_ != clamped) {
    fh2_pause_tab_ = clamped;
    main_cursor_ = 0;
  }
  clamp_cursors();
}

std::string MultiGameShell::garage_make_filter() const {
  if (garage_makes_.empty()) return "ALL";
  return garage_makes_[std::min(garage_make_idx_, garage_makes_.size() - 1u)];
}

void MultiGameShell::cycle_garage_make_filter(int delta) {
  if (garage_makes_.size() <= 1u) {
    garage_make_idx_ = 0;
    return;
  }
  const int n = static_cast<int>(garage_makes_.size());
  int next = (static_cast<int>(garage_make_idx_) + delta) % n;
  if (next < 0) next += n;
  garage_make_idx_ = static_cast<size_t>(next);
  garage_cursor_ = 0;
  clamp_cursors();
  status_banner_ = "MAKE FILTER: " + garage_make_filter();
}

void MultiGameShell::rebuild_garage_makes() {
  garage_makes_.clear();
  garage_makes_.push_back("ALL");
  std::vector<std::string> unique_makes;
  unique_makes.reserve(cars_.size());
  for (const auto& car : cars_) {
    const std::string mk = upper_ascii(sanitize_ui_text(car.make_name));
    if (!mk.empty()) {
      unique_makes.push_back(mk);
    }
  }
  std::sort(unique_makes.begin(), unique_makes.end());
  unique_makes.erase(std::unique(unique_makes.begin(), unique_makes.end()), unique_makes.end());
  garage_makes_.insert(garage_makes_.end(), unique_makes.begin(), unique_makes.end());
  garage_make_idx_ = 0;
}

namespace {
race::DifficultyAssists race_assists(const DrivingAssistsConfig& cfg) {
  race::DifficultyAssists d;
  d.braking = cfg.autobrake ? 0 : cfg.abs ? 1 : 2;
  d.steering = static_cast<int>(cfg.steering_mode);
  d.shifting = static_cast<int>(cfg.effective_shifting_mode());
  d.driving_line = static_cast<int>(cfg.suggested_line);
  d.tcs_on = cfg.tcs;
  d.rewind_on = cfg.rewind_enabled;
  return d;
}

// Split the combined braking bonus over the two independently adjustable controls.
int assist_contribution(std::string_view key, race::DifficultyAssists d) {
  const int total = race::assist_difficulty_bonus_percent(d);
  if (key == "abs") d.braking = std::min(1, d.braking);
  if (key == "autobrake") d.braking = std::max(0, d.braking - 1);
  if (key == "steering_mode") d.steering = 0;
  if (key == "shifting_mode") d.shifting = 0;
  if (key == "suggested_line") d.driving_line = 2;
  if (key == "tcs") d.tcs_on = true;
  if (key == "rewind_enabled") d.rewind_on = true;
  return total - race::assist_difficulty_bonus_percent(d);
}
}  // namespace

int MultiGameShell::difficulty_credit_bonus_pct() const {
  if (!shell_titles::resolve_shell_title_profile(game_id_, badge_).is_horizon_festival)
    return carview::difficulty_credit_bonus_pct(assists_);
  return race::total_difficulty_bonus_percent(opponent_choice(assists_.ai_difficulty), race_assists(assists_));
}

int MultiGameShell::assist_cr_bonus_pct() const {
  return difficulty_credit_bonus_pct();
}

void MultiGameShell::navigate_assist_list(ShellNavInput nav) {
  const auto rows = difficulty_assist_rows();
  if (rows.empty()) return;
  auto& cursor = assist_list_cursor_;
  if (nav == ShellNavInput::kUp || nav == ShellNavInput::kDown) {
    cursor = (cursor + (nav == ShellNavInput::kUp ? rows.size() - 1 : 1)) % rows.size();
  } else if (nav == ShellNavInput::kLeft || nav == ShellNavInput::kRight) {
    step_assist_setting(rows[cursor].key, nav == ShellNavInput::kRight ? 1 : -1);
  }
}

std::vector<AssistSettingRow> MultiGameShell::difficulty_assist_rows() const {
  const ShiftingMode sm = assists_.effective_shifting_mode();
  const int ai_tier = std::clamp(static_cast<int>(assists_.ai_difficulty), 0, 7);
  std::vector<AssistSettingRow> rows;
  rows.reserve(10);
  rows.push_back({"abs", "ABS BRAKING", assists_.abs ? "ON" : "OFF", (!assists_.autobrake && !assists_.abs) ? 10 : 0});
  rows.push_back({"tcs", "TRACTION CONTROL (TCS)", assists_.tcs ? "ON" : "OFF", assists_.tcs ? 0 : 10});
  rows.push_back({"stm", "STABILITY (STM)", assists_.stm ? "ON" : "OFF", assists_.stm ? 0 : 10});
  rows.push_back({"autobrake", "BRAKING ASSIST", assists_.autobrake ? "ASSISTED" : "OFF", assists_.autobrake ? 0 : 10});
  rows.push_back({"suggested_line", "BRAKING LINE", suggested_line_label(assists_.suggested_line),
                  assists_.suggested_line == SuggestedLineMode::kOff
                      ? 10
                      : (assists_.suggested_line == SuggestedLineMode::kBrakingOnly ? 5 : 0)});
  rows.push_back({"steering_mode", "STEERING", steering_assist_mode_name(assists_.steering_mode),
                  assists_.steering_mode == SteeringAssistMode::kSimulation
                      ? 10
                      : (assists_.steering_mode == SteeringAssistMode::kNormal ? 5 : 0)});
  rows.push_back({"shifting_mode", "SHIFTING", shifting_mode_name(sm),
                  sm == ShiftingMode::kManualWithClutch ? 10 : (sm == ShiftingMode::kManual ? 5 : 0)});
  rows.push_back(
      {"damage_mode", "DAMAGE & TIRE WEAR", damage_mode_name(assists_.damage_mode),
       assists_.damage_mode == DamageMode::kSimulation ? 10 : (assists_.damage_mode == DamageMode::kCosmetic ? 5 : 0)});
  rows.push_back(
      {"rewind_enabled", "REWIND", assists_.rewind_enabled ? "ON" : "OFF", assists_.rewind_enabled ? 0 : 15});
  rows.push_back(
      {"ai_difficulty", "DRIVATAR DIFFICULTY", ai_difficulty_name(static_cast<uint8_t>(ai_tier)), ai_tier * 5});
  if (shell_titles::resolve_shell_title_profile(game_id_, badge_).is_horizon_festival) {
    const auto d = race_assists(assists_);
    for (auto& row : rows) {
      if (row.key == "ai_difficulty") {
        static constexpr std::array names{"Easy", "Medium", "Hard", "Insane"};
        const int choice = opponent_choice(assists_.ai_difficulty);
        row = {row.key, "OPPONENT DIFFICULTY", names[size_t(choice)], race::difficulty_bonus_percent(choice)};
      } else {
        row.bonus_pct = assist_contribution(row.key, d);
      }
    }
  }
  return rows;
}

bool MultiGameShell::step_assist_setting(std::string_view key, int delta) {
  const int step = (delta < 0) ? -1 : 1;
  if (key == "abs") {
    assists_.abs = !assists_.abs;
    return true;
  }
  if (key == "tcs") {
    assists_.tcs = !assists_.tcs;
    return true;
  }
  if (key == "stm") {
    assists_.stm = !assists_.stm;
    return true;
  }
  if (key == "autobrake") {
    assists_.autobrake = !assists_.autobrake;
    return true;
  }
  if (key == "suggested_line") {
    const int cur = static_cast<int>(assists_.suggested_line);
    assists_.suggested_line = static_cast<SuggestedLineMode>((cur + (step > 0 ? 1 : 2)) % 3);
    return true;
  }
  if (key == "steering_mode") {
    const int cur = static_cast<int>(assists_.steering_mode);
    assists_.steering_mode = static_cast<SteeringAssistMode>((cur + (step > 0 ? 1 : 2)) % 3);
    return true;
  }
  if (key == "shifting_mode") {
    const int cur = static_cast<int>(assists_.effective_shifting_mode());
    assists_.set_shifting_mode(static_cast<ShiftingMode>((cur + (step > 0 ? 1 : 2)) % 3));
    return true;
  }
  if (key == "damage_mode") {
    const int cur = static_cast<int>(assists_.damage_mode);
    assists_.damage_mode = static_cast<DamageMode>((cur + (step > 0 ? 1 : 2)) % 3);
    return true;
  }
  if (key == "rewind_enabled") {
    assists_.rewind_enabled = !assists_.rewind_enabled;
    return true;
  }
  if (key == "ai_difficulty") {
    if (shell_titles::resolve_shell_title_profile(game_id_, badge_).is_horizon_festival) {
      const int choice = opponent_choice(assists_.ai_difficulty);
      assists_.ai_difficulty = map_difficulty_tier((choice + step + 4) % 4);
      return true;
    }
    const int cur = std::clamp(static_cast<int>(assists_.ai_difficulty), 0, 7);
    assists_.ai_difficulty = static_cast<uint8_t>((cur + (step > 0 ? 1 : 7)) % 8);
    return true;
  }
  return false;
}

std::string MultiGameShell::active_livery() const {
  const auto& list = is_fh2() ? fh2_liveries() : fm3_liveries();
  return list[livery_idx_ % list.size()];
}

}  // namespace carview
