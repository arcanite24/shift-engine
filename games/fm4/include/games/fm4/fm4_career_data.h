// Mounted FM4 gamedb.slt + VFS career data catalog: tracks, alternate ribbons,
// tiered prize-car pools, events, and Rivals ladders (retiring hardcoded tables).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "games/fm4/fm4_career.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/vfs/vfs.h"

namespace shift::games::fm4 {

struct Fm4TrackDef {
  std::string media;
  std::string display;
  uint32_t base_laps = 3;
  double length_meters = 4200.0;
  std::vector<std::string> ribbons;  // e.g. {"ribbon_00", "ribbon_01"}
};

struct Fm4PrizeCarDef {
  std::string media_name;
  std::string display_name;
  std::string make_name;
  int year = 2011;
  int32_t car_class = 3;  // 0=F .. 9=R1
  int pi = 400;
  int64_t base_cost = 25000;
};

struct Fm4CatalogEventDef {
  std::string event_id;
  std::string title;
  std::string category;
  std::string track_media;
  std::string track_display;
  std::string ribbon_name = "ribbon_00";
  int32_t target_class = 3;
  int32_t level_req = 1;
  uint32_t laps = 3;
  int64_t base_cr_payout = 10000;
  int64_t driver_xp_reward = 1500;
  int64_t affinity_xp_reward = 1200;
  bool is_championship = false;
};

struct Fm4CareerDataCatalog {
  std::vector<Fm4TrackDef> tracks;
  std::vector<Fm4PrizeCarDef> prize_cars;
  std::vector<Fm4CatalogEventDef> events;
  std::vector<RivalsEventLadder> rivals_events;
  bool loaded_from_mounted_data = false;
};

// Splits `"Track/ribbon_01"`, `"Track:ribbon_01"`, or `"Track#01"` into `{track, ribbon}`.
std::pair<std::string, std::string> parse_fm4_track_ribbon_spec(std::string_view spec);

// Discovers mounted FM4 ribbons (`ribbon_00`, `ribbon_01`, ...) for `track_name` from VFS and catalog.
std::vector<std::string> discover_fm4_track_ribbons(const shift::vfs::VirtualFileSystem& vfs,
                                                    std::string_view track_name,
                                                    const shift::catalog::IRacingCatalog* catalog = nullptr);

// Discovers all mounted FM4 tracks and alternate ribbons formatted as `<track>` / `<track>/<ribbon>`.
std::vector<std::string> discover_fm4_track_ribbon_targets(const shift::vfs::VirtualFileSystem& vfs,
                                                           const std::vector<std::string>& tracks,
                                                           const shift::catalog::IRacingCatalog* catalog = nullptr);

// Resolves a requested `"Track[/ribbon_XX]"` spec against mounted tracks & ribbons.
std::pair<std::string, std::string> resolve_fm4_track_and_ribbon(const shift::vfs::VirtualFileSystem& vfs,
                                                                 const std::vector<std::string>& avail_tracks,
                                                                 const shift::catalog::IRacingCatalog* catalog,
                                                                 std::string_view spec, bool showroom_mode);

// Loads/saves `.fm4ghost` files under `ghosts_dir` keyed by sanitized Rivals event ID.
std::string sanitize_fm4_ghost_filename(std::string_view event_id);
size_t load_fm4_rivals_ghosts_dir(const std::filesystem::path& ghosts_dir, Fm4CareerSession& session);
bool save_fm4_rivals_ghost_in_dir(const std::filesystem::path& ghosts_dir, const RivalsGhostRecord& rec);

// Loads FM4 tracks, alternate ribbons, tiered prize cars, events, and Rivals ladders from
// mounted VFS assets + `gamedb.slt` / `Fm4DlcCatalog`.
bool load_fm4_career_data_from_mounted(const shift::vfs::VirtualFileSystem& vfs,
                                       const shift::catalog::IRacingCatalog* catalog, Fm4CareerDataCatalog& out,
                                       std::string* error = nullptr);

// Builds a 3..4 car multi-choice Driver Level reward offer from `pool`.
DriverLevelRewardOffer build_fm4_level_reward_offer(int driver_level, const std::vector<Fm4PrizeCarDef>& pool);

// Enriches adaptive World Tour cards with mounted gamedb.slt event titles/payouts/tracks when available.
void enrich_fm4_cards_from_mounted_events(const Fm4CareerDataCatalog& data, int season, int stop,
                                          std::vector<Fm4WorldTourEventCard>& cards);

// Fallback synthetic tables used strictly when no mounted disc/catalog is loaded (tests / headless).
const std::vector<Fm4TrackDef>& fm4_default_fallback_tracks();
const std::vector<Fm4PrizeCarDef>& fm4_default_fallback_prize_cars();
std::vector<RivalsEventLadder> fm4_default_fallback_rivals();

}  // namespace shift::games::fm4
