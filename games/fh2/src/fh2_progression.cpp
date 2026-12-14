#include "games/fh2/fh2_progression.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"

namespace shift::games::fh2 {
namespace {

using shift::core::lower_ascii;

constexpr uint32_t kAllPerksMask = (1u << Fh2PerksTree::kTotalPerks) - 1u;

}  // namespace

void Fh2PerksTree::init(const std::vector<Fh2PerkDef>& perks) {
  perks_ = perks;
  unlocked_mask_ = 0;
  root_perk_id_ = 12;
  for (const auto& p : perks_) {
    if (p.id >= 0 && p.id < kTotalPerks && p.unlocked_by_default) {
      unlocked_mask_ |= (1u << static_cast<uint32_t>(p.id));
      root_perk_id_ = p.id;
    }
  }
  if (unlocked_mask_ == 0 && !perks_.empty()) {
    const int fallback = (perks_.size() > 12) ? 12 : perks_.front().id;
    if (fallback >= 0 && fallback < kTotalPerks) {
      root_perk_id_ = fallback;
      unlocked_mask_ |= (1u << static_cast<uint32_t>(fallback));
    }
  }
}

bool Fh2PerksTree::is_unlocked(int perk_id) const {
  if (perk_id < 0 || perk_id >= kTotalPerks) return false;
  return (unlocked_mask_ & (1u << static_cast<uint32_t>(perk_id))) != 0u;
}

bool Fh2PerksTree::is_adjacent_to_unlocked(int perk_id) const {
  const Fh2PerkDef* target = find_perk(perk_id);
  if (!target) return false;
  if (unlocked_mask_ == 0u) return perk_id == root_perk_id_;
  for (const auto& p : perks_) {
    if (!is_unlocked(p.id)) continue;
    const int dr = std::abs(p.row - target->row);
    const int dc = std::abs(p.col - target->col);
    if (dr + dc == 1) return true;
  }
  return false;
}

bool Fh2PerksTree::can_unlock(int perk_id, int available_skill_points) const {
  const Fh2PerkDef* target = find_perk(perk_id);
  if (!target || perk_id < 0 || perk_id >= kTotalPerks || is_unlocked(perk_id)) return false;
  if (target->skill_point_cost < 0 || available_skill_points < target->skill_point_cost) return false;
  return is_adjacent_to_unlocked(perk_id);
}

bool Fh2PerksTree::unlock(int perk_id, int& skill_points) {
  const Fh2PerkDef* target = find_perk(perk_id);
  if (!target || !can_unlock(perk_id, skill_points)) return false;
  skill_points -= target->skill_point_cost;
  unlocked_mask_ |= (1u << static_cast<uint32_t>(perk_id));
  return true;
}

void Fh2PerksTree::set_unlocked_mask(uint32_t mask) { unlocked_mask_ = mask & kAllPerksMask; }

int Fh2PerksTree::unlocked_count() const {
  int n = 0;
  for (int i = 0; i < kTotalPerks; ++i) {
    if (is_unlocked(i)) ++n;
  }
  return n;
}

const Fh2PerkDef* Fh2PerksTree::find_perk(int perk_id) const {
  for (const auto& p : perks_) {
    if (p.id == perk_id) return &p;
  }
  return nullptr;
}

const Fh2PerkDef* Fh2PerksTree::find_perk_by_key(std::string_view key) const {
  const std::string low = lower_ascii(key);
  for (const auto& p : perks_) {
    if (lower_ascii(p.key) == low) return &p;
  }
  return nullptr;
}

bool Fh2PerksTree::fast_travel_anywhere() const {
  for (const auto& p : perks_) {
    if (is_unlocked(p.id) && p.effect == Fh2PerkEffect::kFastTravelAnywhere) return true;
  }
  return false;
}

double Fh2PerksTree::effect_total(Fh2PerkEffect effect) const {
  double total = 0;
  for (const auto& p : perks_)
    if (p.effect == effect && is_unlocked(p.id)) total += p.effect_value;
  return std::max(0.0, total);
}

int Fh2PerksTree::upgrade_discount_pct() const {
  return std::min(100, int(std::llround(effect_total(Fh2PerkEffect::kUpgradeDiscount))));
}

int Fh2PerksTree::autoshow_discount_pct() const {
  return std::min(100, int(std::llround(effect_total(Fh2PerkEffect::kAutoshowDiscount))));
}

double Fh2PerksTree::xp_multiplier() const {
  return 1.0 + effect_total(Fh2PerkEffect::kXpBonus);
}

double Fh2PerksTree::credits_multiplier() const {
  return 1.0 + effect_total(Fh2PerkEffect::kCreditsBonus);
}

double Fh2PerksTree::skill_chain_multiplier_bonus() const {
  return effect_total(Fh2PerkEffect::kSkillMultiplierCap);
}

bool Fh2PerksTree::car_meet_perk_active() const {
  for (const auto& p : perks_) {
    if (is_unlocked(p.id) && p.effect == Fh2PerkEffect::kCarMeetBonus) return true;
  }
  return false;
}

double Fh2PerksTree::wristband_bonus_multiplier() const {
  return 1.0 + effect_total(Fh2PerkEffect::kWristbandBonus);
}
double Fh2PerksTree::sponsor_bonus_multiplier() const {
  return 1.0 + effect_total(Fh2PerkEffect::kSponsorBonus);
}
double Fh2PerksTree::difficulty_bonus_multiplier() const {
  return 1.0 + effect_total(Fh2PerkEffect::kDifficultyBonus);
}
int Fh2PerksTree::grid_position_boost() const {
  return int(std::llround(effect_total(Fh2PerkEffect::kGridBoost)));
}
double Fh2PerksTree::skill_chain_grace_sec() const {
  return effect_total(Fh2PerkEffect::kSkillChainGrace);
}
double Fh2PerksTree::skill_chain_speed_multiplier() const {
  return 1.0 + effect_total(Fh2PerkEffect::kSkillChainSpeed);
}
double Fh2PerksTree::bounty_bonus_multiplier() const {
  return 1.0 + effect_total(Fh2PerkEffect::kBountyBonus);
}
double Fh2PerksTree::challenge_bonus_multiplier() const {
  return 1.0 + effect_total(Fh2PerkEffect::kChallengeBonus);
}

void Fh2ProgressionSystem::init(const Fh2Catalog& catalog, uint64_t wheelspin_seed) {
  economy_ = catalog.economy;
  credits_ = economy_.has_initial_credits ? economy_.initial_credits : 25000;
  driver_xp_ = 0;
  driver_level_ = 1;
  wristband_tier_ = 0;
  skill_points_ = 0;
  skill_point_progress_ = 0;
  pending_wheelspins_ = 0;
  wheelspin_rng_state_ = (wheelspin_seed != 0) ? wheelspin_seed : 0x464832575350494EULL;
  wheelspins_spun_ = 0;
  perks_.init(catalog.perks);
  levels_ = catalog.levels;
  make_affinity_xp_.clear();
  wristbands_ = catalog.wristbands;
  sponsors_ = catalog.sponsorship_deals;
  sponsor_progress_.clear();
  sponsor_claimed_.clear();
  completed_sponsor_events_.clear();
}

Fh2SkillBankResult Fh2ProgressionSystem::bank_skill_chain(int64_t base_points, double chain_multiplier,
                                                          bool skill_song_active, bool defer_event_xp) {
  Fh2SkillBankResult res{};
  if (base_points <= 0 || !std::isfinite(chain_multiplier)) return res;

  const double max_cap = 5.0 + perks_.skill_chain_multiplier_bonus();
  const double clamped_mult = std::clamp(chain_multiplier, 1.0, max_cap);
  const double song_mult = skill_song_active ? 2.0 : 1.0;

  res.raw_points = base_points;
  res.skill_song_active = skill_song_active;
  res.applied_multiplier = clamped_mult * song_mult;
  const double points = static_cast<double>(base_points) * res.applied_multiplier;
  constexpr int64_t kMaxScore = std::numeric_limits<int64_t>::max();
  constexpr int kMaxPoints = std::numeric_limits<int>::max();
  res.banked_points = points >= static_cast<double>(kMaxScore) ? kMaxScore : std::llround(points);
  const int64_t remainder = res.banked_points % kSkillScorePerPoint + skill_point_progress_ % kSkillScorePerPoint;
  const int64_t earned = res.banked_points / kSkillScorePerPoint + skill_point_progress_ / kSkillScorePerPoint +
                         remainder / kSkillScorePerPoint;
  skill_point_progress_ = remainder % kSkillScorePerPoint;
  res.skill_points_earned = static_cast<int>(std::min<int64_t>(earned, kMaxPoints - skill_points_));
  skill_points_ += res.skill_points_earned;

  if (!defer_event_xp)
    res.xp_awarded = add_xp(int(std::clamp<int64_t>(res.banked_points / 10, 50, kMaxPoints)), true).xp_added;
  return res;
}

Fh2XpAwardResult Fh2ProgressionSystem::add_xp(int raw_xp, bool apply_perk_mult) {
  Fh2XpAwardResult res{};
  if (raw_xp <= 0) {
    res.new_level = driver_level_;
    res.new_wristband_tier = wristband_tier_;
    return res;
  }

  const double mult = apply_perk_mult ? perks_.xp_multiplier() : 1.0;
  constexpr int kMax = std::numeric_limits<int>::max();
  const int added = static_cast<int>(std::llround(std::min(double(raw_xp) * mult, double(kMax - driver_xp_))));
  driver_xp_ += added;
  res.xp_added = added;

  const int prev_level = driver_level_;
  const int computed_level =
      levels_.driver_levels.empty() ? 1 + driver_xp_ / kXpPerDriverLevel : levels_.driver_level_for_xp(driver_xp_);
  if (computed_level > prev_level) {
    res.levels_gained = computed_level - prev_level;
    driver_level_ = computed_level;
    if (economy_.credits_per_level > 0) {
      res.level_up_credits = int64_t(res.levels_gained) * economy_.credits_per_level;
      add_credits(res.level_up_credits, false);
    }
  }
  res.new_level = driver_level_;
  res.wristband_upgraded = refresh_wristband(0, &res.wristband_credits);
  res.new_wristband_tier = wristband_tier_;
  return res;
}

bool Fh2ProgressionSystem::spin_wheelspin(Fh2WheelspinPrize&, const shift::catalog::IRacingCatalog*) {
  return false;
}

Fh2AffinityAwardResult Fh2ProgressionSystem::add_make_affinity_xp(int64_t make_id, int xp_delta) {
  Fh2AffinityAwardResult res{};
  if (make_id <= 0 || xp_delta <= 0) return res;
  int& cur = make_affinity_xp_[make_id];
  res.old_level = levels_.affinity_level_for_xp(cur);
  cur += std::min(xp_delta, std::numeric_limits<int>::max() - cur);
  res.new_level = levels_.affinity_level_for_xp(cur);
  res.discount = levels_.affinity_discount_for_xp(cur);
  for (int lv = res.old_level + 1; lv <= res.new_level; ++lv) {
    const int64_t bonus = levels_.affinity_bonus_for_level(lv);
    if (bonus > 0) {
      res.bonus_credits += bonus;
      add_credits(bonus, false);
    }
  }
  return res;
}

int Fh2ProgressionSystem::make_affinity_level(int64_t make_id) const {
  const auto it = make_affinity_xp_.find(make_id);
  return it == make_affinity_xp_.end() ? 0 : levels_.affinity_level_for_xp(it->second);
}

double Fh2ProgressionSystem::make_affinity_discount(int64_t make_id) const {
  const auto it = make_affinity_xp_.find(make_id);
  return it == make_affinity_xp_.end() ? 0.0 : levels_.affinity_discount_for_xp(it->second);
}

bool Fh2ProgressionSystem::refresh_wristband(int championships_completed, int64_t* bonus_credits_out) {
  if (bonus_credits_out) *bonus_credits_out = 0;
  int best_tier = wristband_tier_;
  for (const auto& w : wristbands_) {
    const bool meets_level = driver_level_ >= w.min_level;
    const bool meets_xp = driver_xp_ >= w.min_xp;
    const bool meets_ch = (championships_completed > 0) ? (championships_completed >= w.min_championships) : false;
    if ((meets_level && meets_xp) || (w.min_championships > 0 && meets_ch)) {
      best_tier = std::max(best_tier, w.tier);
    }
  }
  if (best_tier > wristband_tier_) {
    int64_t paid = 0;
    for (const auto& w : wristbands_) {
      if (w.tier > wristband_tier_ && w.tier <= best_tier && w.bonus_credits > 0) paid += w.bonus_credits;
    }
    wristband_tier_ = best_tier;
    if (paid > 0) {
      paid = std::llround(double(paid) * perks_.wristband_bonus_multiplier());
      add_credits(paid, false);
    }
    if (bonus_credits_out) *bonus_credits_out = paid;
    return true;
  }
  return false;
}

std::string Fh2ProgressionSystem::wristband_name() const {
  for (const auto& w : wristbands_) {
    if (w.tier == wristband_tier_) return w.name;
  }
  return "Wristband Tier " + std::to_string(wristband_tier_);
}

std::vector<Fh2SponsorCompletion> Fh2ProgressionSystem::record_sponsor_action(std::string_view objective_type,
                                                                              int delta) {
  std::vector<Fh2SponsorCompletion> completions;
  if (delta <= 0) return completions;
  const std::string target = lower_ascii(objective_type);
  for (const auto& deal : sponsors_) {
    if (sponsor_claimed_.count(deal.id) > 0) continue;
    if (lower_ascii(deal.objective_type) != target) continue;
    int& cur = sponsor_progress_[deal.id];
    cur += std::min(delta, std::numeric_limits<int>::max() - std::max(0, cur));
    if (cur >= deal.target_count) {
      sponsor_claimed_.insert(deal.id);
      const int64_t old_credits = credits_;
      add_credits(deal.reward_credits, true);
      const int64_t paid_cr = credits_ - old_credits;
      const auto xp_res = add_xp(deal.reward_xp, true);
      completions.push_back(Fh2SponsorCompletion{deal.id, deal.name, paid_cr, xp_res.xp_added});
    }
  }
  return completions;
}

int64_t Fh2ProgressionSystem::try_complete_event_sponsor(int64_t event_id, const Fh2SponsorshipDealDef& deal,
                                                         const shift::data::CarProperties& car_props) {
  if (event_id <= 0 || deal.reward_credits <= 0 || completed_sponsor_events_.contains(event_id)) return 0;
  if (deal.restrictions.empty() || !shift::data::car_passes(deal.restrictions, car_props)) return 0;
  completed_sponsor_events_.insert(event_id);
  const int64_t paid = std::llround(double(deal.reward_credits) * perks_.sponsor_bonus_multiplier());
  add_credits(paid, false);
  return paid;
}

void Fh2ProgressionSystem::add_credits(int64_t raw_credits, bool apply_perk_mult) {
  if (raw_credits <= 0) return;
  const double mult = apply_perk_mult ? perks_.credits_multiplier() : 1.0;
  const int64_t room = std::numeric_limits<int64_t>::max() - credits_;
  const double payout = static_cast<double>(raw_credits) * mult;
  credits_ += payout >= static_cast<double>(room) ? room : std::llround(payout);
}

bool Fh2ProgressionSystem::spend_credits(int64_t amount) {
  if (amount < 0 || credits_ < amount) return false;
  credits_ -= amount;
  return true;
}

bool Fh2ProgressionSystem::unlock_perk(int perk_id) { return perks_.unlock(perk_id, skill_points_); }

void Fh2ProgressionSystem::restore_state(int64_t credits, int driver_xp, int driver_level, int wristband_tier,
                                         int skill_points, int64_t skill_point_progress, uint32_t perks_mask,
                                         int pending_wheelspins, uint64_t wheelspin_rng_state, int wheelspins_spun,
                                         const std::map<int64_t, int>& sponsor_progress,
                                         const std::set<int64_t>& sponsor_claimed) {
  set_credits(credits);
  driver_xp_ = std::max(0, driver_xp);
  driver_level_ = std::max(levels_.driver_level_for_xp(driver_xp_), driver_level);
  wristband_tier_ = std::max(0, wristband_tier);
  set_skill_points(skill_points);
  skill_point_progress_ = std::max<int64_t>(0, skill_point_progress);
  perks_.set_unlocked_mask(perks_mask);
  pending_wheelspins_ = std::max(0, pending_wheelspins);
  wheelspin_rng_state_ = (wheelspin_rng_state != 0) ? wheelspin_rng_state : 0x464832575350494EULL;
  wheelspins_spun_ = std::max(0, wheelspins_spun);
  sponsor_progress_ = sponsor_progress;
  sponsor_claimed_ = sponsor_claimed;
}

}  // namespace shift::games::fh2
