// Forza Motorsport 4 Career & Progression Session:
// - 10-Season Adaptive World Tour (FM4-25)
// - Manufacturer Affinity Levels 1..50 with 100% Free Upgrade Parts at Level 4+ (FM4-26)
// - Driver Level 1..999 with Multi-Choice Gift Car Rewards (FM4-26)
// - Rivals Mode with Clean-vs-Dirty Lap Verification, Bounty Payouts, Next-Rival
//   Promotion & `.fm4ghost` Serialization (FM4-27)
// - FM3 -> FM4 Profile Loyalty Importer (FM4-26, FM4-29)
// - Atomic Save/Load Persistence under `games/fm4/saves/career.fm4save` (FM4-29)
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace shift::vfs {
class VirtualFileSystem;
}
namespace shift::catalog {
class IRacingCatalog;
}

namespace shift::games::fm4 {

struct Fm4CareerDataCatalog;

enum class Fm4EventMedal : uint8_t {
  kNone = 0,
  kBronze = 1,
  kSilver = 2,
  kGold = 3,
};

const char* to_string(Fm4EventMedal medal);

struct Fm4GarageCar {
  std::string media_name;
  std::string display_name;
  std::string make_name;
  int year = 2011;
  int32_t car_class = 3;  // 0=F .. 9=R1
  int pi = 400;
  std::string source = "starter";  // "starter", "level_gift", "fm3_loyalty", "purchased"
};

struct Fm4WorldTourEventCard {
  std::string event_id;
  std::string title;
  std::string category;     // "Manufacturer Cup", "Class Showcase", "Track Championship", "Season Championship"
  std::string track_media;  // e.g. "BerneseAlps", "Hockenheimring", "PhysicsTrack", "LagunaSeca", "LeMans", "TopGear"
  std::string track_display;
  int season = 1;      // 1..10
  int stop_index = 1;  // 1..stops_in_season
  bool is_championship_finale = false;
  int32_t target_class = 0;   // 0=F .. 9=R1
  std::string required_make;  // non-empty for Manufacturer Cup
  uint32_t laps = 3;
  int64_t base_cr_payout = 10000;
  int64_t driver_xp_reward = 1500;
  int64_t affinity_xp_reward = 1200;
};

struct ManufacturerAffinityState {
  std::string make_key;      // normalized lowercase make key (e.g. "porsche", "ferrari", "srt")
  std::string display_name;  // human-readable make name (e.g. "Porsche")
  int level = 0;             // 0..50
  int64_t xp = 0;
  int64_t total_bonus_cr_earned = 0;
};

struct GiftCarChoice {
  std::string media_name;
  std::string display_name;
  std::string make_name;
  int year = 2011;
  int32_t car_class = 3;
  int pi = 400;
};

struct DriverLevelRewardOffer {
  int driver_level = 2;
  std::vector<GiftCarChoice> choices;  // 3..4 selectable prize cars
  bool claimed = false;
  int chosen_index = -1;
  std::string claimed_car_media;
};

struct Fm4RaceResultInput {
  std::string event_id;
  int finish_position = 1;  // 1..12
  int total_racers = 12;
  std::string car_make;
  int64_t base_cr_payout = 12000;
  int64_t base_driver_xp = 2000;
  int64_t base_affinity_xp = 1500;
  int difficulty_bonus_pct = 0;  // 0..150
  bool clean_lap = true;
  bool advance_world_tour = true;
};

struct Fm4RaceResultSummary {
  Fm4EventMedal medal_awarded = Fm4EventMedal::kNone;
  int64_t base_cr = 0;
  int64_t difficulty_bonus_cr = 0;
  int64_t clean_bonus_cr = 0;
  int64_t affinity_level_bonus_cr = 0;
  int64_t total_cr_earned = 0;
  int64_t driver_xp_earned = 0;
  int64_t affinity_xp_earned = 0;
  int old_driver_level = 1;
  int new_driver_level = 1;
  int old_affinity_level = 0;
  int new_affinity_level = 0;
  int new_upgrade_discount_pct = 0;
  int old_season = 1;
  int new_season = 1;
  int old_stop = 1;
  int new_stop = 1;
  bool season_advanced = false;
  bool world_tour_completed = false;
  std::vector<DriverLevelRewardOffer> new_level_offers;
};

// -----------------------------------------------------------------------------
// Rivals Mode & `.fm4ghost` Records (FM4-27)
// -----------------------------------------------------------------------------

struct RivalsGhostSample {
  double time_s = 0.0;
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
  double yaw_rad = 0.0;
  double speed_ms = 0.0;
  double steer_rad = 0.0;
};

struct RivalsGhostRecord {
  std::string event_id;
  std::string track_media;
  std::string car_media;
  double lap_time_s = 0.0;
  bool clean_lap = true;
  std::string driver_tag;
  std::vector<RivalsGhostSample> samples;

  bool valid() const { return !event_id.empty() && !track_media.empty() && lap_time_s > 0.0 && samples.size() >= 2u; }
};

struct RivalsLeaderboardEntry {
  std::string driver_tag;
  std::string car_media;
  double lap_time_s = 0.0;
  bool clean_lap = true;
  int64_t bounty_cr = 5000;
  int64_t bounty_affinity_xp = 750;
};

struct RivalsEventLadder {
  std::string event_id;
  std::string title;
  std::string track_media;
  int32_t car_class = 5;
  // Ordered slowest -> fastest; active_rival_index steps upward on each rival defeated.
  std::vector<RivalsLeaderboardEntry> rivals;
  size_t active_rival_index = 0;
  bool has_player_best = false;
  double player_best_time_s = 0.0;
  bool player_best_clean = false;
  std::string player_best_car_media;
  int rivals_beaten = 0;
};

struct RivalsLapResult {
  bool accepted = false;
  bool new_personal_best = false;
  bool beat_rival = false;
  bool promoted_next_rival = false;
  bool ladder_cleared = false;
  std::string beaten_rival_tag;
  std::string next_rival_tag;
  double next_rival_time_s = 0.0;
  int64_t bounty_cr_earned = 0;
  int64_t affinity_xp_earned = 0;
  int64_t driver_xp_earned = 0;
};

// Clean laps ALWAYS beat dirty laps regardless of raw time; equal cleanliness compares raw time.
bool rivals_lap_beats(double cand_time_s, bool cand_clean, double target_time_s, bool target_clean);

std::string serialize_fm4_ghost(const RivalsGhostRecord& ghost);
bool parse_fm4_ghost(std::string_view text, RivalsGhostRecord& out, std::string* error = nullptr);
bool save_fm4_ghost(const std::filesystem::path& path, const RivalsGhostRecord& ghost, std::string* error = nullptr);
bool load_fm4_ghost(const std::filesystem::path& path, RivalsGhostRecord& out, std::string* error = nullptr);
bool sample_fm4_ghost(const RivalsGhostRecord& ghost, double time_s, RivalsGhostSample& out);

// -----------------------------------------------------------------------------
// FM3 -> FM4 Loyalty Import Result (FM4-26, FM4-29)
// -----------------------------------------------------------------------------

struct Fm4LoyaltyImportResult {
  bool ok = false;
  bool already_imported = false;
  int fm3_driver_level = 0;
  int64_t fm3_credits_read = 0;
  int64_t bonus_cr_awarded = 0;
  std::vector<Fm4GarageCar> gift_cars_awarded;
};

// -----------------------------------------------------------------------------
// Fm4CareerSession
// -----------------------------------------------------------------------------

class Fm4CareerSession {
 public:
  static constexpr int kSaveVersion = 1;
  static constexpr int kMinSeason = 1;
  static constexpr int kMaxSeason = 10;
  static constexpr int kStopsPerSeason = 5;  // 4 regular World Tour stops + 1 Season Championship finale
  static constexpr int kMaxAffinityLevel = 50;
  static constexpr int kMaxDriverLevel = 999;

  Fm4CareerSession();

  // Static progression helpers & tables.
  static const char* season_name(int season);
  static const char* class_name(int32_t class_id);
  static int stops_in_season(int season);
  static std::string normalize_make_key(std::string_view make);
  static std::string infer_make_from_car_media(std::string_view car_media);

  static int64_t affinity_xp_threshold(int level);        // levels 0..50, monotonically increasing
  static int compute_affinity_level(int64_t xp);          // 0..50
  static int64_t affinity_level_credit_bonus(int level);  // per-level CR bonus for levels 1..50
  static int upgrade_discount_for_level(int level);       // 0->0%, 1->25%, 2->50%, 3->75%, 4..50->100%

  static int64_t driver_xp_threshold(int level);  // levels 1..999, monotonically increasing
  static int compute_driver_level(int64_t xp);    // 1..999
  static DriverLevelRewardOffer build_level_reward_offer(int driver_level);

  // Isolated FM4 save path: `<state_root>/games/fm4/saves/career.fm4save`.
  static std::filesystem::path default_save_path(const std::filesystem::path& state_root);

  // Hydrates tracks, prize pools, events, and Rivals ladders from mounted VFS + gamedb.slt.
  bool load_from_mounted_catalog(const shift::vfs::VirtualFileSystem& vfs,
                                 const shift::catalog::IRacingCatalog* catalog, std::string* error = nullptr);
  bool has_mounted_catalog() const;
  const Fm4CareerDataCatalog* mounted_catalog() const { return mounted_data_.get(); }

  // 10-Season Adaptive World Tour (FM4-25).
  std::vector<Fm4WorldTourEventCard> build_adaptive_event_cards(int32_t current_car_class,
                                                                std::string_view current_car_make) const;

  Fm4RaceResultSummary record_world_tour_race_result(const Fm4RaceResultInput& input);
  Fm4RaceResultSummary record_world_tour_race_result(const Fm4WorldTourEventCard& card, int finish_position,
                                                     std::string_view car_make, int difficulty_bonus_pct = 0,
                                                     bool clean_lap = true);

  // Manufacturer Affinity (1..50) & Upgrade Discounts (FM4-26).
  int add_manufacturer_affinity_xp(std::string_view make, int64_t xp_delta, int64_t* out_bonus_cr = nullptr);
  int upgrade_discount_percent(std::string_view make) const;
  int64_t discounted_upgrade_price(std::string_view make, int64_t base_price_cr) const;
  const ManufacturerAffinityState* manufacturer_affinity(std::string_view make) const;
  const std::unordered_map<std::string, ManufacturerAffinityState>& all_affinities() const { return affinities_; }

  // Driver Level (1..999) & Multi-Choice Gift Car Rewards (FM4-26).
  std::vector<DriverLevelRewardOffer> add_driver_xp(int64_t xp_delta);
  bool claim_level_reward_car(size_t choice_index, int offer_level = 0, std::string* error = nullptr);
  std::vector<const DriverLevelRewardOffer*> pending_level_offers() const;
  const std::vector<DriverLevelRewardOffer>& level_reward_offers() const { return level_offers_; }

  // Rivals Mode (FM4-27).
  void register_rivals_event(RivalsEventLadder ladder);
  const RivalsEventLadder* find_rivals_event(std::string_view event_id) const;
  const std::vector<RivalsEventLadder>& rivals_events() const { return rivals_events_; }
  const RivalsLeaderboardEntry* active_rival(std::string_view event_id) const;
  RivalsLapResult submit_rivals_lap(std::string_view event_id, double lap_time_s, bool clean_lap,
                                    std::string_view car_media, std::string_view car_make = {},
                                    const RivalsGhostRecord* ghost = nullptr);
  const RivalsGhostRecord* best_rivals_ghost(std::string_view event_id) const;
  void set_rivals_ghost(std::string_view event_id, RivalsGhostRecord ghost);
  std::string rivals_summary_text() const;

  // FM3 -> FM4 Profile Loyalty Importer (FM4-26, FM4-29).
  bool import_fm3_loyalty(const std::filesystem::path& fm3_save_path, Fm4LoyaltyImportResult& out,
                          std::string* error = nullptr);

  // Garage management.
  bool add_garage_car(Fm4GarageCar car);
  bool owns_car(std::string_view media_name) const;
  const std::vector<Fm4GarageCar>& garage() const { return garage_; }
  const std::string& active_car_media() const { return active_car_media_; }
  void set_active_car_media(std::string media_name) { active_car_media_ = std::move(media_name); }

  // Atomic Save/Load Persistence (FM4-29).
  std::string serialize_to_text() const;
  bool parse_from_text(std::string_view text, std::string* error = nullptr);
  bool save(const std::filesystem::path& save_path, std::string* error = nullptr) const;
  bool load(const std::filesystem::path& save_path, std::string* error = nullptr);

  // Accessors.
  int64_t credits() const { return credits_; }
  void set_credits(int64_t cr) { credits_ = cr; }
  int64_t total_winnings() const { return total_winnings_; }
  int driver_level() const { return driver_level_; }
  int64_t driver_xp() const { return driver_xp_; }
  int world_tour_season() const { return world_tour_season_; }
  int world_tour_stop() const { return world_tour_stop_; }
  int world_tour_races_completed() const { return world_tour_races_completed_; }
  bool world_tour_completed() const { return world_tour_completed_; }
  int total_rivals_beaten() const { return total_rivals_beaten_; }

  Fm4EventMedal event_medal(std::string_view event_id) const;
  const std::unordered_map<std::string, Fm4EventMedal>& event_medals() const { return event_medals_; }

  bool loyalty_imported() const { return loyalty_imported_; }
  int loyalty_fm3_level() const { return loyalty_fm3_level_; }
  int64_t loyalty_bonus_cr() const { return loyalty_bonus_cr_; }

 private:
  void seed_default_rivals();
  void seed_starter_garage();
  DriverLevelRewardOffer build_session_level_reward_offer(int driver_level) const;
  RivalsEventLadder* find_rivals_event_mut(std::string_view event_id);

  std::shared_ptr<Fm4CareerDataCatalog> mounted_data_;

  int64_t credits_ = 25000;
  int64_t total_winnings_ = 0;
  int driver_level_ = 1;
  int64_t driver_xp_ = 0;
  int last_rewarded_level_ = 1;

  int world_tour_season_ = 1;
  int world_tour_stop_ = 1;
  int world_tour_races_completed_ = 0;
  bool world_tour_completed_ = false;

  bool loyalty_imported_ = false;
  int loyalty_fm3_level_ = 0;
  int64_t loyalty_bonus_cr_ = 0;

  int total_rivals_beaten_ = 0;

  std::string active_car_media_;
  std::vector<Fm4GarageCar> garage_;
  std::unordered_map<std::string, Fm4EventMedal> event_medals_;
  std::unordered_map<std::string, ManufacturerAffinityState> affinities_;
  std::vector<DriverLevelRewardOffer> level_offers_;
  std::vector<RivalsEventLadder> rivals_events_;
  std::unordered_map<std::string, RivalsGhostRecord> rivals_ghosts_;
};

}  // namespace shift::games::fm4
