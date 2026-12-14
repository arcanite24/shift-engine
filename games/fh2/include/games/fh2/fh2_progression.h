// FH2-26: 5x5 (25-Perk) Unlock Grid with adjacency & Skill Point costs, Skill Chain banking
// with Skill Song 2x multiplier, Driver XP -> Level-up -> deterministic seeded Horizon Wheelspin
// prize reel (credits & car rewards), Wristband tiers, and Sponsorship Deals.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "games/fh2/fh2_catalog.h"

namespace shift::catalog {
class IRacingCatalog;
}

namespace shift::games::fh2 {

class Fh2PerksTree {
 public:
  static constexpr int kGridRows = 5;
  static constexpr int kGridCols = 5;
  static constexpr int kTotalPerks = 25;

  void init(const std::vector<Fh2PerkDef>& perks);

  bool is_unlocked(int perk_id) const;
  bool is_adjacent_to_unlocked(int perk_id) const;
  bool can_unlock(int perk_id, int available_skill_points) const;
  bool unlock(int perk_id, int& skill_points);

  uint32_t unlocked_mask() const { return unlocked_mask_; }
  void set_unlocked_mask(uint32_t mask);
  int unlocked_count() const;

  const std::vector<Fh2PerkDef>& perks() const { return perks_; }
  const Fh2PerkDef* find_perk(int perk_id) const;
  const Fh2PerkDef* find_perk_by_key(std::string_view key) const;

  // Gameplay modifiers derived directly from unlocked perks.
  bool fast_travel_anywhere() const;
  int upgrade_discount_pct() const;
  int autoshow_discount_pct() const;
  double xp_multiplier() const;
  double credits_multiplier() const;
  double skill_chain_multiplier_bonus() const;
  bool car_meet_perk_active() const;
  double wristband_bonus_multiplier() const;
  double sponsor_bonus_multiplier() const;
  double difficulty_bonus_multiplier() const;
  int grid_position_boost() const;
  double skill_chain_grace_sec() const;
  double skill_chain_speed_multiplier() const;
  double bounty_bonus_multiplier() const;
  double challenge_bonus_multiplier() const;

 private:
  double effect_total(Fh2PerkEffect effect) const;
  std::vector<Fh2PerkDef> perks_;
  uint32_t unlocked_mask_ = 0;
  int root_perk_id_ = 12;  // center (2, 2)
};

struct Fh2WheelspinPrize {
  enum class Kind : uint8_t {
    kCredits = 0,
    kCar,
  };
  Kind kind = Kind::kCredits;
  int64_t credits = 0;
  int64_t car_id = 0;
  std::string car_media;
  std::string label;
  int rarity = 0;  // 0=Common, 1=Rare, 2=Epic, 3=Legendary
};

struct Fh2SkillBankResult {
  int64_t raw_points = 0;
  double applied_multiplier = 1.0;
  bool skill_song_active = false;
  int64_t banked_points = 0;
  int skill_points_earned = 0;
  int xp_awarded = 0;
};

struct Fh2XpAwardResult {
  int xp_added = 0;
  int levels_gained = 0;
  int new_level = 1;
  int wheelspins_earned = 0;
  bool wristband_upgraded = false;
  int new_wristband_tier = 0;
  int64_t level_up_credits = 0;
  int64_t wristband_credits = 0;
};

struct Fh2AffinityAwardResult {
  int old_level = 0;
  int new_level = 0;
  int64_t bonus_credits = 0;
  double discount = 0.0;
};

struct Fh2SponsorCompletion {
  int64_t deal_id = 0;
  std::string name;
  int64_t credits_awarded = 0;
  int xp_awarded = 0;
};

class Fh2ProgressionSystem {
 public:
  static constexpr int64_t kSkillScorePerPoint = 20000;
  static constexpr int kXpPerDriverLevel = 15000;

  void init(const Fh2Catalog& catalog, uint64_t wheelspin_seed = 0x464832575350494EULL);

  // Event chains still earn spendable points. The race pays XP on the combined banked score.
  Fh2SkillBankResult bank_skill_chain(int64_t base_points, double chain_multiplier, bool skill_song_active = false,
                                      bool defer_event_xp = false);

  // Awards Driver XP, pays CreditsBonusPerXPLevel on level-up, and updates Wristband tier & bonus credits.
  Fh2XpAwardResult add_xp(int raw_xp, bool apply_perk_mult = true);

  // Retired: FH2 Xbox 360 has no Wheelspin mechanic; always returns false.
  bool spin_wheelspin(Fh2WheelspinPrize& out_prize, const shift::catalog::IRacingCatalog* cars = nullptr);

  // Manufacturer Affinity (AffinityLevelDef: 51 levels, upgrade discount + level-up bonus credits).
  Fh2AffinityAwardResult add_make_affinity_xp(int64_t make_id, int xp_delta);
  int make_affinity_level(int64_t make_id) const;
  double make_affinity_discount(int64_t make_id) const;
  const std::map<int64_t, int>& make_affinity_xp() const { return make_affinity_xp_; }
  void set_make_affinity_xp(std::map<int64_t, int> xp) { make_affinity_xp_ = std::move(xp); }

  // Updates Wristband tier from current level / XP / championships completed.
  bool refresh_wristband(int championships_completed = 0, int64_t* bonus_credits_out = nullptr);

  // Advances any active Sponsorship Deals matching `objective_type` and pays out newly completed deals.
  std::vector<Fh2SponsorCompletion> record_sponsor_action(std::string_view objective_type, int delta = 1);

  // Retail per-event Sponsorship Deal settlement (DestinationEvents.SponsorshipDealID + SponsorDealComplete).
  int64_t try_complete_event_sponsor(int64_t event_id, const Fh2SponsorshipDealDef& deal,
                                     const shift::data::CarProperties& car_props);
  bool is_event_sponsor_complete(int64_t event_id) const { return completed_sponsor_events_.contains(event_id); }
  const std::set<int64_t>& completed_sponsor_events() const { return completed_sponsor_events_; }
  void set_completed_sponsor_events(std::set<int64_t> ids) { completed_sponsor_events_ = std::move(ids); }

  void add_credits(int64_t raw_credits, bool apply_perk_mult = false);
  bool spend_credits(int64_t amount);
  bool unlock_perk(int perk_id);

  // Accessors & persistence hooks
  int64_t credits() const { return credits_; }
  int driver_xp() const { return driver_xp_; }
  int driver_level() const { return driver_level_; }
  int wristband_tier() const { return wristband_tier_; }
  std::string wristband_name() const;
  int skill_points() const { return skill_points_; }
  int64_t skill_point_progress() const { return skill_point_progress_; }
  int pending_wheelspins() const { return pending_wheelspins_; }
  uint64_t wheelspin_rng_state() const { return wheelspin_rng_state_; }
  int wheelspins_spun() const { return wheelspins_spun_; }
  Fh2PerksTree& perks() { return perks_; }
  const Fh2PerksTree& perks() const { return perks_; }
  const std::vector<Fh2WristbandDef>& wristbands() const { return wristbands_; }
  const std::vector<Fh2SponsorshipDealDef>& sponsorship_deals() const { return sponsors_; }
  const std::map<int64_t, int>& sponsor_progress() const { return sponsor_progress_; }
  const std::set<int64_t>& sponsor_claimed() const { return sponsor_claimed_; }

  void set_credits(int64_t cr) { credits_ = cr < 0 ? 0 : cr; }
  void set_skill_points(int sp) { skill_points_ = sp < 0 ? 0 : sp; }
  void set_pending_wheelspins(int w) { pending_wheelspins_ = w; }
  void restore_state(int64_t credits, int driver_xp, int driver_level, int wristband_tier, int skill_points,
                     int64_t skill_point_progress, uint32_t perks_mask, int pending_wheelspins,
                     uint64_t wheelspin_rng_state, int wheelspins_spun,
                     const std::map<int64_t, int>& sponsor_progress, const std::set<int64_t>& sponsor_claimed);

 private:
  int64_t credits_ = 25000;
  int driver_xp_ = 0;
  int driver_level_ = 1;
  int wristband_tier_ = 0;
  int skill_points_ = 0;
  int64_t skill_point_progress_ = 0;
  int pending_wheelspins_ = 0;
  uint64_t wheelspin_rng_state_ = 0x464832575350494EULL;
  int wheelspins_spun_ = 0;

  Fh2PerksTree perks_;
  race::ProgressionTables levels_;
  race::OfflineEconomy economy_;
  std::map<int64_t, int> make_affinity_xp_;
  std::vector<Fh2WristbandDef> wristbands_;
  std::vector<Fh2SponsorshipDealDef> sponsors_;
  std::map<int64_t, int> sponsor_progress_;
  std::set<int64_t> sponsor_claimed_;
  std::set<int64_t> completed_sponsor_events_;
};

}  // namespace shift::games::fh2
