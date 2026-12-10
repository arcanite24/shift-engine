#include "games/fh2/fh2_road_trip.h"

#include <algorithm>
#include <cmath>

#include "shift/core/string_utils.h"

namespace shift::games::fh2 {
using shift::core::lower_ascii;

const Fh2DestinationHub* Fh2Catalog::find_nearby_hub_trigger(double x, double z, double speed_mph) const {
  const Fh2DestinationHub* best = nullptr;
  double best_d = 1e18;
  for (const auto* list : {&festival_hub_triggers, &hubs}) {
    for (const auto& h : *list) {
      if (h.hub_trigger_radius_m <= 0.0 || speed_mph > h.hub_trigger_max_mph) continue;
      if (const double d = std::hypot(x - h.position[0], z - h.position[2]); d <= h.hub_trigger_radius_m && d < best_d)
        best_d = d, best = &h;
    }
  }
  return best;
}

const Fh2CarBucketDef* Fh2Catalog::find_bucket(int64_t id) const {
  const auto it = std::ranges::find(car_buckets, id, &Fh2CarBucketDef::id);
  return it == car_buckets.end() ? nullptr : &*it;
}

const Fh2CarBucketDef* Fh2Catalog::find_car_division(int64_t car_id) const {
  const auto it = car_bucket_ids.find(car_id);
  const auto* bucket = it == car_bucket_ids.end() ? nullptr : find_bucket(it->second);
  return bucket && !bucket->is_division() ? find_bucket(bucket->parent_bucket_id) : bucket;
}

const Fh2ChampionshipDef* Fh2Catalog::find_hub_championship(int64_t hub_id, int64_t car_id,
                                                            const std::set<int64_t>& completed_ids) const {
  const auto* division = find_car_division(car_id);
  const Fh2ChampionshipDef* open = nullptr;
  for (const auto& ch : championships) {
    if (ch.hub_id != hub_id || ch.is_finale || ch.stages.empty() || completed_ids.contains(ch.id)) continue;
    if (division && ch.car_bucket_id == division->id) return &ch;
    if (ch.car_bucket_id == 0 && !open) open = &ch;
  }
  return open;
}

const char* to_string(Fh2RaceType type) {
  static constexpr std::array names = {"Circuit", "Sprint", "CrossCountry", "Street"};
  const auto index = static_cast<size_t>(type);
  return index < names.size() ? names[index] : "Sprint";
}

Fh2RaceType parse_race_type(std::string_view text) {
  const std::string low = lower_ascii(text);
  if (low.find("circuit") != std::string::npos || low.find("lap") != std::string::npos) {
    return Fh2RaceType::kCircuit;
  }
  if (low.find("cross") != std::string::npos || low.find("xc") != std::string::npos ||
      low.find("offroad") != std::string::npos) {
    return Fh2RaceType::kCrossCountry;
  }
  if (low.find("street") != std::string::npos) {
    return Fh2RaceType::kStreet;
  }
  return Fh2RaceType::kSprint;
}

int championship_points_for_place(int place_1_based) {
  if (place_1_based <= 0) return 0;
  if (place_1_based <= static_cast<int>(kFh2ChampionshipPoints.size())) {
    return kFh2ChampionshipPoints[static_cast<size_t>(place_1_based - 1)];
  }
  return (place_1_based == 9) ? 2 : 1;
}

Fh2ChampionshipDef make_sisteron_citadel_championship_def(const Fh2Catalog& catalog) {
  Fh2ChampionshipDef def{};
  def.id = 2;
  def.hub_id = 2;
  def.name = "Sisteron Supercars Championship";
  def.championship_bonus_credits = 45000;
  def.championship_bonus_xp = 8000;
  const auto trigger = std::ranges::find(catalog.event_triggers, 443, &Fh2EventTriggerDef::event_id);
  if (trigger != catalog.event_triggers.end()) {
    if (const auto* entry = catalog.find_championship(trigger->championship_id)) {
      def.id = entry->id;
      def.hub_id = entry->hub_id;
      if (entry->id == 2) def = *entry;
    }
  }
  if (def.name.empty()) def.name = "Sisteron Supercars Championship";
  static constexpr std::array<const char*, 4> kStageNames = {"Citadel Circuit", "Sisteron Valley Circuit",
                                                             "Sisteron Hilltop Circuit", "Sisteron Mountain Sprint"};
  static constexpr std::array<const char*, 4> kStageTypes = {"Circuit", "Circuit", "Circuit", "Sprint"};
  static constexpr std::array<int, 4> kStageRoutes = {411, 412, 413, 2412};
  static constexpr std::array<int, 4> kStageLaps = {3, 3, 3, 1};
  def.stages.resize(4u);
  for (size_t i = 0; i < 4u; ++i) {
    auto& stg = def.stages[i];
    stg.id = def.id * 10 + static_cast<int64_t>(i + 1u);
    stg.championship_id = def.id;
    stg.stage_index = static_cast<int>(i);
    stg.name = kStageNames[i];
    stg.race_type = kStageTypes[i];
    stg.laps = kStageLaps[i];
    if (stg.route_id != kStageRoutes[i]) stg.owt_vpath.clear();
    stg.route_id = kStageRoutes[i];
    if (stg.base_credits <= 0) stg.base_credits = 15000;
    if (stg.base_xp <= 0) stg.base_xp = 2500;
  }
  return def;
}

bool check_car_bucket_eligibility(const Fh2CarBucketDef& bucket, const Fh2CarEligibilityInput& car,
                                  std::string* reason) {
  if (!shift::data::car_passes(bucket.restrictions, car.props)) {
    if (reason) *reason = "Car does not meet " + bucket.name + " division restrictions";
    return false;
  }
  if (car.pi < bucket.min_pi || car.pi > bucket.max_pi) {
    if (reason) {
      *reason = "Car PI " + std::to_string(car.pi) + " outside " + bucket.name + " range [" +
                std::to_string(bucket.min_pi) + ", " + std::to_string(bucket.max_pi) + "]";
    }
    return false;
  }
  if (bucket.target_class >= 0 && car.class_id != bucket.target_class) {
    if (reason) *reason = "Car class does not match " + bucket.name + " target class";
    return false;
  }
  return true;
}

bool Fh2ChampionshipSession::start(const Fh2ChampionshipDef& def, const Fh2CarBucketDef* bucket,
                                   const Fh2CarEligibilityInput& player_car, const shift::vfs::VirtualFileSystem* vfs,
                                   std::string* error) {
  if (def.stages.empty()) {
    if (error) *error = "Championship has no stages";
    return false;
  }
  if (bucket && !check_car_bucket_eligibility(*bucket, player_car, error)) {
    return false;
  }

  def_ = def;
  stage_index_ = 0;
  stage_just_advanced_ = false;
  active_ = true;
  finale_replay_ = false;
  standings_ = {{"Player", true}};
  for (size_t i = 1; i < 8; ++i) standings_.push_back({"Drivatar " + std::to_string(i), false, 0, 0, 0, i});

  (void)load_stage_route(vfs, nullptr);
  return true;
}

void Fh2ChampionshipSession::cancel() {
  def_ = {};
  active_ = false;
  stage_index_ = 0;
  stage_just_advanced_ = false;
  has_owt_ = false;
  active_owt_ = {};
  active_waypoints_.clear();
  standings_.clear();
}

bool Fh2ChampionshipSession::load_stage_route(const shift::vfs::VirtualFileSystem* vfs, std::string* error) {
  has_owt_ = false;
  active_owt_ = {};
  active_waypoints_.clear();

  const Fh2RaceStageDef* stg = current_stage();
  if (!stg) {
    if (error) *error = "No active stage";
    return false;
  }

  if (vfs) {
    std::vector<uint8_t> owt_bytes;
    bool found = false;
    if (stg->route_id > 0) {
      found = race::read_owt_route(*vfs, stg->route_id, "anthem", "ribbon_00", owt_bytes);
    }
    if (!found && !stg->owt_vpath.empty()) found = vfs->read_file(stg->owt_vpath, owt_bytes);
    if (found && !owt_bytes.empty()) {
      race::AiLineFile parsed;
      if (race::parse_owt(owt_bytes, parsed, error)) {
        active_owt_ = std::move(parsed);
        has_owt_ = true;
        active_waypoints_.reserve(active_owt_.points.size());
        for (const auto& pt : active_owt_.points) {
          active_waypoints_.push_back(
              {static_cast<double>(pt.x), static_cast<double>(pt.y), static_cast<double>(pt.z)});
        }
        return true;
      }
    }
  }

  active_waypoints_ = stg->waypoints;
  if (active_waypoints_.empty()) {
    active_waypoints_ = {{0.0, 0.0, 0.0}, {600.0, 0.0, 0.0}, {1200.0, 0.0, 300.0}};
  }
  return true;
}

Fh2StagePayout Fh2ChampionshipSession::complete_current_stage(int player_place, const std::vector<int>& ai_places,
                                                              double credits_mult, double xp_mult,
                                                              const shift::vfs::VirtualFileSystem* vfs) {
  Fh2StagePayout payout{};
  const Fh2RaceStageDef* stg = current_stage();
  if (!stg) return payout;

  const int clamped_place = std::clamp(player_place, 1, static_cast<int>(standings_.size()));
  const int player_pts = championship_points_for_place(clamped_place);
  payout.stage_index = static_cast<int>(stage_index_);
  payout.race_type = parse_race_type(stg->race_type);
  payout.place = clamped_place;
  payout.points_awarded = player_pts;

  // Stage payout scales cleanly with finishing position and perk multipliers.
  const double place_scale = std::max(0.25, 1.0 - 0.10 * static_cast<double>(clamped_place - 1));
  if (!def_.is_finale || !finale_replay_) {
    payout.credits = std::llround(stg->base_credits * place_scale * std::max(1.0, credits_mult));
    payout.xp = static_cast<int>(std::llround(stg->base_xp * place_scale * std::max(1.0, xp_mult)));
  }

  std::vector<int> remaining_places;
  for (int p = 1; p <= static_cast<int>(standings_.size()); ++p) {
    if (p != clamped_place) remaining_places.push_back(p);
  }
  std::vector<int> rival_places(standings_.size() - 1u);
  for (size_t i = 0; i < std::min(ai_places.size(), rival_places.size()); ++i) {
    const auto place = std::ranges::find(remaining_places, ai_places[i]);
    if (place == remaining_places.end()) continue;
    rival_places[i] = *place;
    remaining_places.erase(place);
  }
  for (auto& st : standings_) {
    if (st.is_player) {
      st.total_points += player_pts;
      st.last_race_place = clamped_place;
      if (clamped_place == 1) ++st.wins;
    } else {
      const size_t ai_cursor = st.racer_index - 1u;
      int p = rival_places[ai_cursor];
      if (p == 0) {
        // Rotate AI consistency across stages so standings stay competitive.
        const size_t pick = (ai_cursor + stage_index_) % remaining_places.size();
        p = remaining_places[pick];
        remaining_places.erase(remaining_places.begin() + static_cast<std::ptrdiff_t>(pick));
      }
      st.total_points += championship_points_for_place(p);
      st.last_race_place = p;
      if (p == 1) ++st.wins;
    }
  }

  sort_standings();
  ++stage_index_;
  stage_just_advanced_ = true;
  (void)load_stage_route(vfs, nullptr);
  return payout;
}

bool Fh2ChampionshipSession::advance_to_next_stage(const shift::vfs::VirtualFileSystem* vfs) {
  if (!active_ || !stage_just_advanced_) return false;
  stage_just_advanced_ = false;
  if (stage_index_ >= def_.stages.size()) return false;
  if (vfs && !has_owt_) (void)load_stage_route(vfs, nullptr);
  return true;
}

Fh2ChampionshipOutcome Fh2ChampionshipSession::finalize(double credits_mult, double xp_mult) {
  Fh2ChampionshipOutcome out{};
  if (!is_complete()) return out;

  sort_standings();
  out.finished = true;
  out.championship_id = def_.id;
  out.hub_id = def_.hub_id;
  out.is_finale = def_.is_finale;
  out.standings = standings_;
  out.final_position = player_standing_rank();
  for (const auto& s : standings_) {
    if (s.is_player) {
      out.player_points = s.total_points;
      break;
    }
  }
  out.podium = (out.final_position >= 1 && out.final_position <= 3);
  out.won = (out.final_position == 1);
  active_ = false;
  if (def_.is_finale && finale_replay_) return out;
  out.trophy_awarded = out.won;

  double bonus_scale = 0.25;
  if (out.final_position == 1) {
    bonus_scale = 1.0;
  } else if (out.final_position == 2) {
    bonus_scale = 0.70;
  } else if (out.final_position == 3) {
    bonus_scale = 0.50;
  }
  out.bonus_credits = static_cast<int64_t>(
      std::llround(static_cast<double>(def_.championship_bonus_credits) * bonus_scale * std::max(1.0, credits_mult)));
  out.bonus_xp = static_cast<int>(
      std::llround(static_cast<double>(def_.championship_bonus_xp) * bonus_scale * std::max(1.0, xp_mult)));

  return out;
}

const Fh2RaceStageDef* Fh2ChampionshipSession::current_stage() const {
  if (!active_ || stage_index_ >= def_.stages.size()) return nullptr;
  return &def_.stages[stage_index_];
}

Fh2RaceType Fh2ChampionshipSession::current_race_type() const {
  const Fh2RaceStageDef* stg = current_stage();
  return stg ? parse_race_type(stg->race_type) : Fh2RaceType::kSprint;
}

double Fh2ChampionshipSession::active_route_length_m() const {
  if (has_owt_) return race::centre_length(active_owt_);
  double total = 0.0;
  for (size_t i = 1; i < active_waypoints_.size(); ++i) {
    const auto& a = active_waypoints_[i - 1];
    const auto& b = active_waypoints_[i];
    total += std::sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
  }
  return total;
}

void Fh2ChampionshipSession::set_rival_names(const std::vector<std::string>& names) {
  for (auto& row : standings_)
    if (!row.is_player && row.racer_index <= names.size()) row.driver_name = names[row.racer_index - 1u];
}

std::string_view Fh2ChampionshipSession::rival_name(size_t racer_index) const {
  for (const auto& row : standings_)
    if (row.racer_index == racer_index) return row.driver_name;
  return "Drivatar";
}

int Fh2ChampionshipSession::player_standing_rank() const {
  for (size_t i = 0; i < standings_.size(); ++i) {
    if (standings_[i].is_player) return static_cast<int>(i + 1);
  }
  return static_cast<int>(standings_.size());
}

void Fh2ChampionshipSession::sort_standings() {
  std::stable_sort(standings_.begin(), standings_.end(),
                   [](const Fh2ChampionshipStanding& a, const Fh2ChampionshipStanding& b) {
                     if (a.total_points != b.total_points) return a.total_points > b.total_points;
                     if (a.wins != b.wins) return a.wins > b.wins;
                     if (a.is_player != b.is_player) return a.is_player;
                     return a.driver_name < b.driver_name;
                   });
}

void Fh2RoadTripDirector::init(const std::vector<Fh2DestinationHub>& hubs, int finale_unlock_threshold) {
  hubs_ = hubs;
  progress_.clear();
  progress_.reserve(hubs_.size());
  for (size_t i = 0; i < hubs_.size(); ++i) {
    Fh2HubProgress hp;
    hp.hub_id = hubs_[i].id;
    hp.key = hubs_[i].key;
    hp.display_name = hubs_[i].display_name;
    hp.unlocked = (i == 0 || hubs_[i].is_festival_central);
    hp.visited = (i == 0 || hubs_[i].is_festival_central);
    progress_.push_back(std::move(hp));
  }
  state_ = Fh2RoadTripState{};
  state_.active_hub_index = hubs_.empty() ? -1 : 0;
  // Older session callers request the original six-championship default.
  if (finale_unlock_threshold != 6) state_.championships_required_for_finale = std::max(1, finale_unlock_threshold);
  completed_championships_.clear();
  won_championships_.clear();
}

bool Fh2RoadTripDirector::start_road_trip(int hub_index, const traffic::P3& player_pos, Fh2NavigationSystem* nav) {
  if (hub_index < 0 || hub_index >= static_cast<int>(hubs_.size())) return false;
  if (state_.convoy_arrived && state_.active_hub_index == hub_index) return false;
  const auto& dest = hubs_[static_cast<size_t>(hub_index)];
  state_.active = true;
  state_.active_hub_index = hub_index;
  state_.convoy_arrived = false;
  state_.distance_remaining_m = std::hypot(player_pos.x - dest.position[0], player_pos.z - dest.position[2]);

  if (nav && nav->ready()) {
    (void)nav->set_gps_destination(dest.position[0], dest.position[2], traffic::GpsDestKind::kFestival,
                                   "Road Trip: " + dest.display_name, player_pos.x, player_pos.z);
    if (nav->gps_navigator().active() && nav->gps_navigator().guidance().dist_to_dest_m > 0.0) {
      state_.distance_remaining_m = nav->gps_navigator().guidance().dist_to_dest_m;
    }
  }
  return true;
}

bool Fh2RoadTripDirector::update_convoy(const traffic::P3& player_pos, Fh2NavigationSystem* nav) {
  if (!state_.active || state_.active_hub_index < 0 || state_.active_hub_index >= static_cast<int>(hubs_.size())) {
    return false;
  }
  if (state_.distance_remaining_m == 0.0) (void)start_road_trip(state_.active_hub_index, player_pos, nav);
  const auto& dest = hubs_[static_cast<size_t>(state_.active_hub_index)];
  const double direct_dist = std::hypot(player_pos.x - dest.position[0], player_pos.z - dest.position[2]);
  if (nav && nav->ready() && nav->gps_navigator().active() && nav->gps_navigator().guidance().dist_to_dest_m > 0.0) {
    state_.distance_remaining_m = std::min(direct_dist, nav->gps_navigator().guidance().dist_to_dest_m);
  } else {
    state_.distance_remaining_m = direct_dist;
  }

  if (direct_dist <= dest.radius_m) {
    state_.active = false;
    state_.convoy_arrived = true;
    state_.distance_remaining_m = 0.0;
    ++state_.road_trips_completed;
    auto& hp = progress_[static_cast<size_t>(state_.active_hub_index)];
    hp.unlocked = true;
    hp.visited = true;
    if (nav) nav->clear_gps();
    return true;
  }
  return false;
}

void Fh2RoadTripDirector::record_championship_result(const Fh2ChampionshipOutcome& outcome) {
  if (!outcome.finished || outcome.championship_id <= 0) return;
  if (outcome.is_finale) {
    if (state_.finale_unlocked && outcome.won) state_.finale_won = true;
    return;
  }
  const bool first_completion = completed_championships_.insert(outcome.championship_id).second;
  const bool first_win = outcome.won && won_championships_.insert(outcome.championship_id).second;

  for (auto& hp : progress_) {
    if (hp.hub_id == outcome.hub_id) {
      hp.unlocked = true;
      hp.visited = true;
      if (first_completion) ++hp.championships_completed;
      if (first_win) ++hp.championships_won;
      break;
    }
  }

  evaluate_finale_unlock();
  const auto* hub = active_hub();
  if (first_completion && !state_.finale_unlocked && state_.convoy_arrived && hubs_.size() > 1 && hub &&
      hub->id == outcome.hub_id) {
    state_.active_hub_index = (state_.active_hub_index + 1) % static_cast<int>(hubs_.size());
    state_.convoy_arrived = false;
    state_.active = true;
  }
}

void Fh2RoadTripDirector::evaluate_finale_unlock() {
  state_.finale_unlocked |=
      state_.finale_won || total_championships_completed() >= state_.championships_required_for_finale;
}

const Fh2DestinationHub* Fh2RoadTripDirector::active_hub() const {
  if (state_.active_hub_index < 0 || state_.active_hub_index >= static_cast<int>(hubs_.size())) return nullptr;
  return &hubs_[static_cast<size_t>(state_.active_hub_index)];
}

int Fh2RoadTripDirector::completed_destination_events(const Fh2DestinationHub& hub) const {
  return static_cast<int>(
      std::ranges::count_if(hub.event_ids, [this](int64_t id) { return completed_championships_.contains(id); }));
}

int Fh2RoadTripDirector::total_championships_completed() const {
  int total = 0;
  for (const auto& hp : progress_) total += hp.championships_completed;
  return std::max(total, static_cast<int>(completed_championships_.size()));
}

int Fh2RoadTripDirector::total_championships_won() const {
  int total = 0;
  for (const auto& hp : progress_) total += hp.championships_won;
  return std::max(total, static_cast<int>(won_championships_.size()));
}

int Fh2RoadTripDirector::visited_hub_count() const {
  return static_cast<int>(std::ranges::count(progress_, true, &Fh2HubProgress::visited));
}

void Fh2RoadTripDirector::restore_state(const Fh2RoadTripState& st, const std::vector<Fh2HubProgress>& prog,
                                        const std::set<int64_t>& completed_ids, const std::set<int64_t>& won_ids) {
  const int threshold = state_.championships_required_for_finale;
  state_ = st;
  state_.championships_required_for_finale = threshold;
  if (st.championships_required_for_finale == 6 && threshold == 15) state_.finale_unlocked = state_.finale_won;
  if (!active_hub()) {
    state_.active_hub_index = hubs_.empty() ? -1 : 0;
    state_.active = state_.convoy_arrived = false;
  }
  if (state_.convoy_arrived) state_.active = false;
  completed_championships_ = completed_ids;
  won_championships_ = won_ids;
  for (const auto& saved : prog) {
    for (auto& cur : progress_) {
      if (cur.hub_id == saved.hub_id || (!saved.key.empty() && cur.key == saved.key)) {
        cur.unlocked = saved.unlocked;
        cur.visited = saved.visited;
        cur.championships_completed = saved.championships_completed;
        cur.championships_won = saved.championships_won;
        break;
      }
    }
  }
  evaluate_finale_unlock();
}

}  // namespace shift::games::fh2
