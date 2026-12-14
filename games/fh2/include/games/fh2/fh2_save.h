#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "drive/motorsport_sim.h"
#include "games/fh2/fh2_collectibles.h"
#include "games/fh2/fh2_progression.h"
#include "games/fh2/fh2_road_trip.h"
#include "profile/profile_importer.h"
#include "profile/profiles.h"

namespace shift::games::fh2 {

struct Fh2SaveState {
  static constexpr int kVersion = 2;

  std::string active_car_media = "LAM_Huracan_15";
  std::array<double, 3> position{6276.0, 120.0, -5944.0};
  bool arrived_at_festival = false;
  bool opening_completed = false;
  bool seen_first_map_discovery = false;
  uint8_t flow_stage = 0u;
  int selected_starter_index = -1;
  std::string active_hub;
  std::array<float, 3> active_paint_rgb = {-1.0f, -1.0f, -1.0f};
  float tod_hour = -1.0f;
  double heading_rad = 0.0;
  double total_distance_m = 0.0;

  // Progression & economy
  int64_t credits = 25000;
  int driver_xp = 0;
  int driver_level = 1;
  int wristband_tier = 0;
  int skill_points = 0;
  int64_t skill_point_progress = 0;
  uint32_t perks_mask = (1u << 12);
  int pending_wheelspins = 0;
  uint64_t wheelspin_rng_state = 0x464832575350494EULL;
  int wheelspins_spun = 0;
  std::map<int64_t, int> make_affinity_xp;

  // Road Trips, Hubs, Championships
  Fh2RoadTripState road_trip{};
  std::vector<Fh2HubProgress> hubs;
  std::set<int64_t> unlocked_event_sets;
  std::set<int64_t> completed_road_trip_ids;
  std::set<int64_t> completed_championships;
  std::set<int64_t> won_championships;
  race::SeriesCheckpoint active_series;
  race::SeriesResults destination_results;
  std::set<int> completed_showcases;
  std::set<int> won_showcases;
  std::set<int64_t> reward_cars_awarded;

  // Challenges & Sponsorships
  std::set<int> completed_bucket_lists;
  std::map<int64_t, std::set<uint32_t>> completed_car_challenges;
  std::map<int64_t, int> sponsor_progress;
  std::set<int64_t> sponsor_claimed;
  std::set<int64_t> completed_sponsor_events;

  // Collectibles
  std::vector<uint8_t> bonus_boards_smashed;
  std::vector<Fh2BarnRuntime> barns;
  std::vector<std::pair<std::string, double>> speed_traps;
  std::vector<std::pair<std::string, double>> speed_zones;
  uint32_t road_discovery_nodes = 0;
  std::vector<uint32_t> road_discovery_words;

  // Garage & per-car MotorsportTuning setups (keyed by garage car id)
  garage::Garage garage;
  std::map<int64_t, drive::MotorsportTuning> car_tunes;
};

profile::profiles::TitleSavePaths resolve_fh2_save_paths(const std::filesystem::path& state_root);

std::string serialize_fh2_save(const Fh2SaveState& state);
bool parse_fh2_save(std::string_view text, Fh2SaveState& out, std::string* error = nullptr);

// Atomically persists career and garage together in `fh2_save.txt`.
bool save_fh2_state(const std::filesystem::path& state_root, const Fh2SaveState& state, std::string* error = nullptr);
// Version 1 profiles load their garage from the original `garage.txt` sidecar.
// Returns false with empty `error` when no save file exists yet.
bool load_fh2_state(const std::filesystem::path& state_root, Fh2SaveState& out, std::string* error = nullptr);

// Perk-discounted upgrade & Autoshow pricing helpers.
int64_t fh2_discounted_upgrade_price(int64_t base_price, const Fh2PerksTree& perks);
int64_t fh2_discounted_autoshow_price(int64_t base_price, const Fh2PerksTree& perks);
garage::FitResult fh2_fit_upgrade_with_perks(garage::Garage& g, int64_t garage_id, const cars::PartRow& part,
                                             const char* column, const Fh2PerksTree& perks, int64_t& credits);

// Read-only profile importer for decrypted FH2 profile exports (ForzaProfile.body + PlayerDatabase.sqlite).
class LavenderShiftProfileImporter final : public profile::IProfileImporter {
 public:
  std::string_view importer_id() const override { return "lavender_shift_fh2"; }
  std::string_view source_game_id() const override { return "fh2"; }
  bool can_import(const std::filesystem::path& export_dir) const override;
  profile::ProfileImportResult import_read_only(const std::filesystem::path& export_dir) const override;

  // Imports directly into a native Fh2SaveState (credits, XP, level, wristband, garage,
  // perks, bonus boards, barn finds, championships) without writing to `export_dir`.
  bool import_to_fh2_state(const std::filesystem::path& export_dir, Fh2SaveState& out,
                           std::vector<std::string>* notes = nullptr, std::string* error = nullptr) const;
};

}  // namespace shift::games::fh2
