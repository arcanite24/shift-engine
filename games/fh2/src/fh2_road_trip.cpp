#include "games/fh2/fh2_road_trip.h"

#include <algorithm>
#include <cmath>

#include "games/fh2/fh2_session.h"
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

bool Fh2Catalog::is_car_in_division(int64_t car_id, int64_t bucket_id) const {
  return race::is_car_in_division(car_id, bucket_id, car_bucket_ids, car_buckets);
}

const Fh2ChampionshipDef* Fh2Catalog::find_hub_championship(int64_t hub_id, int64_t car_id,
                                                            const std::set<int64_t>& completed_ids,
                                                            int64_t event_set_id) const {
  const auto* division = find_car_division(car_id);
  const Fh2ChampionshipDef* open = nullptr;
  for (const auto& ch : championships) {
    if (ch.hub_id != hub_id || ch.is_finale || ch.stages.empty() || completed_ids.contains(ch.id) ||
        (event_set_id > 0 && ch.destination_event_set_id != event_set_id))
      continue;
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

int64_t Fh2ChampionshipSession::preferred_event(const Fh2ChampionshipDef& def) const {
  const size_t next = def.trophies_required > 0 ? results_.next(def) : 0;
  return next < def.stages.size() ? def.stages[next].id : 0;
}

bool Fh2ChampionshipSession::start(const Fh2ChampionshipDef& def, const Fh2CarBucketDef* bucket,
                                   const Fh2CarEligibilityInput& player_car, const shift::vfs::VirtualFileSystem* vfs,
                                   std::string* error, int first_event_id) {
  if (def.stages.empty()) {
    if (error) *error = "Championship has no stages";
    return false;
  }
  if (bucket && !check_car_bucket_eligibility(*bucket, player_car, error)) {
    return false;
  }

  if (def.trophies_required > 0) {
    const auto preferred = preferred_event(def);
    if (!preferred) return false;
    if (!first_event_id) first_event_id = static_cast<int>(preferred);
  }
  const auto first =
      first_event_id > 0 ? std::ranges::find(def.stages, first_event_id, &Fh2RaceStageDef::id) : def.stages.begin();
  if (first == def.stages.end()) return false;
  def_ = def;
  std::rotate(def_.stages.begin(), def_.stages.begin() + (first - def.stages.begin()), def_.stages.end());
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

race::SeriesCheckpoint Fh2ChampionshipSession::checkpoint() const {
  const auto* stage = current_stage();
  return stage && stage_index_ > 0 ? race::SeriesCheckpoint{def_.id, stage->id, stage_index_, standings_}
                                   : race::SeriesCheckpoint{};
}

bool Fh2ChampionshipSession::restore_checkpoint(const Fh2ChampionshipDef& def, const race::SeriesCheckpoint& checkpoint,
                                                const shift::vfs::VirtualFileSystem* vfs) {
  const size_t stage = checkpoint.stage_index;
  if (stage == 0 || stage >= def.stages.size() || def.id != checkpoint.series_id ||
      checkpoint.standings.size() != kFh2ChampionshipPoints.size())
    return false;
  const auto next = std::ranges::find(def.stages, checkpoint.next_event_id, &Fh2RaceStageDef::id);
  if (next == def.stages.end()) return false;
  const size_t first = (size_t(next - def.stages.begin()) + def.stages.size() - stage) % def.stages.size();
  if (!start(def, nullptr, {}, nullptr, nullptr, int(def.stages[first].id))) return false;
  stage_index_ = stage;
  standings_ = checkpoint.standings;
  race::sort_series_standings(standings_);
  return load_stage_route(vfs);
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

  has_owt_ =
      vfs && race::load_owt_route(*vfs, stg->route_id, "anthem", "ribbon_00", stg->owt_vpath, active_owt_, error);
  if (has_owt_)
    active_waypoints_ = race::centre_waypoints(active_owt_);
  else if (!stg->waypoints.empty())
    active_waypoints_ = stg->waypoints;
  else
    active_waypoints_ = {{0.0, 0.0, 0.0}, {600.0, 0.0, 0.0}, {1200.0, 0.0, 300.0}};
  return true;
}

Fh2StagePayout Fh2ChampionshipSession::complete_current_stage(int player_place, const std::vector<int>& ai_places,
                                                              double credits_mult, double xp_mult,
                                                              const shift::vfs::VirtualFileSystem* vfs,
                                                              int difficulty_percent) {
  Fh2StagePayout payout{};
  const Fh2RaceStageDef* stg = current_stage();
  if (!stg || player_place < 1 || player_place > int(standings_.size())) return payout;

  payout.stage_index = static_cast<int>(stage_index_);
  payout.race_type = parse_race_type(stg->race_type);
  payout.place = player_place;
  payout.points_awarded = championship_points_for_place(player_place);

  if (stg->distance_award) {
    payout.credits =
        race::distance_race_credits(stg->base_credits, int(standings_.size()), player_place, difficulty_percent);
    payout.xp = stg->base_xp;
  } else if (!def_.is_finale || !finale_replay_) {
    const double place_scale = std::max(0.25, 1.0 - 0.10 * static_cast<double>(player_place - 1));
    payout.credits = std::llround(stg->base_credits * place_scale * std::max(1.0, credits_mult));
    payout.xp = static_cast<int>(std::llround(stg->base_xp * place_scale * std::max(1.0, xp_mult)));
  }

  race::apply_series_stage_result(standings_, stage_index_, player_place, ai_places, kFh2ChampionshipPoints);
  if (def_.trophies_required > 0) {
    results_.record(def_.destination_event_set_id, stg->id, player_place);
    stage_index_ = results_.next(def_, stage_index_ + 1);
  } else {
    ++stage_index_;
  }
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

  race::sort_series_standings(standings_);
  out.finished = true;
  out.championship_id = def_.id;
  out.hub_id = def_.hub_id;
  out.is_finale = def_.is_finale;
  out.standings = standings_;
  out.final_position = player_standing_rank();
  out.player_points = standings_[size_t(out.final_position - 1)].total_points;
  out.podium = (out.final_position >= 1 && out.final_position <= 3);
  out.won = (out.final_position == 1);
  active_ = false;
  if (def_.is_finale && finale_replay_) return out;
  out.trophy_awarded = out.won;

  constexpr double scales[] = {0.25, 1.0, 0.70, 0.50};
  const double bonus_scale = scales[out.podium ? out.final_position : 0];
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

void Fh2RoadTripDirector::init(const std::vector<Fh2DestinationHub>& hubs, int finale_unlock_threshold) {
  hubs_ = hubs;
  progress_.clear();
  progress_.reserve(hubs_.size());
  for (size_t i = 0; i < hubs_.size(); ++i) {
    const auto& hub = hubs_[i];
    const bool visited = i == 0 || hub.is_festival_central;
    progress_.push_back({hub.id, hub.key, hub.display_name, visited, visited});
  }
  state_ = Fh2RoadTripState{};
  gps_pending_ = false;
  state_.active_hub_index = hubs_.empty() ? -1 : 0;
  if (finale_unlock_threshold != 6) state_.championships_required_for_finale = std::max(1, finale_unlock_threshold);
  completed_championships_.clear();
  won_championships_.clear();
  unlocked_event_sets_.clear();
  completed_road_trip_ids_.clear();
}

bool Fh2RoadTripDirector::start_road_trip(int hub_index, const traffic::P3& player_pos, Fh2NavigationSystem* nav,
                                          int64_t event_set_id) {
  if (hub_index < 0 || hub_index >= static_cast<int>(hubs_.size())) return false;
  if (state_.convoy_arrived && state_.active_hub_index == hub_index) return false;
  const auto& dest = hubs_[static_cast<size_t>(hub_index)];
  if (event_set_id > 0 || hub_index != state_.active_hub_index) state_.destination_event_set_id = event_set_id;
  state_.active = true;
  state_.active_hub_index = hub_index;
  state_.convoy_arrived = false;
  gps_pending_ = false;
  if (nav && nav->ready())
    (void)nav->set_gps_destination(dest.position[0], dest.position[2], traffic::GpsDestKind::kFestival,
                                   "Road Trip: " + dest.display_name, player_pos.x, player_pos.z);
  state_.distance_remaining_m = nav ? nav->gps_navigator().remaining_distance(player_pos) : 0.0;
  return true;
}

bool Fh2RoadTripDirector::update_convoy(const traffic::P3& player_pos, Fh2NavigationSystem* nav, double speed_mph) {
  if (!state_.active || state_.active_hub_index < 0 || state_.active_hub_index >= static_cast<int>(hubs_.size()))
    return false;
  if (gps_pending_) (void)start_road_trip(state_.active_hub_index, player_pos, nav);
  const auto& dest = hubs_[static_cast<size_t>(state_.active_hub_index)];
  const double direct_dist = std::hypot(player_pos.x - dest.position[0], player_pos.z - dest.position[2]);
  state_.distance_remaining_m = nav ? nav->gps_navigator().remaining_distance(player_pos) : 0.0;
  const bool authored = dest.area_trigger_max_mph > 0.0;
  const double trigger_dist = authored ? std::hypot(direct_dist, player_pos.y - dest.position[1]) : direct_dist;
  if (trigger_dist <= dest.radius_m && (!authored || std::abs(speed_mph) <= dest.area_trigger_max_mph)) {
    state_.active = false;
    state_.convoy_arrived = true;
    state_.choice_dismissed = false;
    state_.distance_remaining_m = 0.0;
    ++state_.road_trips_completed;
    auto& hp = progress_[static_cast<size_t>(state_.active_hub_index)];
    hp.unlocked = true;
    hp.visited = true;
    ++hp.visit_count;
    if (state_.destination_event_set_id > 0) unlocked_event_sets_.insert(state_.destination_event_set_id);
    if (nav) nav->clear_gps();
    return true;
  }
  return false;
}

void Fh2RoadTripDirector::record_championship_result(const Fh2ChampionshipOutcome& outcome,
                                                     std::span<const Fh2RoadTripDef> itinerary, int64_t event_set_id,
                                                     race::RoadTripAdvanceResult* advance_out) {
  if (advance_out) *advance_out = {};
  if (!outcome.finished || outcome.championship_id <= 0) return;
  if (outcome.is_finale) {
    if (state_.finale_unlocked && outcome.won) {
      state_.finale_won = true;
      state_.post_game_unlocked = true;
      state_.current_road_trip_order = -1;
      for (const auto& step : itinerary)
        if (step.event_set_id > 0) unlocked_event_sets_.insert(step.event_set_id);
    }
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
  if (!state_.convoy_arrived || !hub || hub->id != outcome.hub_id) return;
  if (!itinerary.empty()) {
    if (event_set_id <= 0 || event_set_id != state_.destination_event_set_id) return;
    unlocked_event_sets_.insert(event_set_id);
    auto adv = race::advance_road_trip_itinerary(itinerary, event_set_id);
    if (!adv.matched) return;
    if (adv.road_trip_finished && !completed_road_trip_ids_.insert(adv.completed_road_trip_id).second) {
      adv.reward_credits = 0;
      adv.reward_xp = 0;
    }
    if (advance_out) *advance_out = adv;
    if (adv.itinerary_finished) {
      state_.destination_event_set_id = 0;
      state_.current_road_trip_order = -1;
      state_.finale_unlocked = true;
      state_.choice_dismissed = true;
      return;
    }
    const auto next = std::ranges::find(hubs_, adv.next_hub_id, &Fh2DestinationHub::id);
    if (next == hubs_.end() || next->area_trigger_max_mph <= 0.0) return;
    state_.active_hub_index = static_cast<int>(next - hubs_.begin());
    state_.destination_event_set_id = adv.next_event_set_id;
    state_.current_road_trip_order = adv.next_road_trip_order;
  } else {
    if (!first_completion || state_.finale_unlocked || hubs_.size() <= 1) return;
    state_.active_hub_index = (state_.active_hub_index + 1) % static_cast<int>(hubs_.size());
  }
  state_.convoy_arrived = false;
  state_.active = gps_pending_ = true;
  state_.distance_remaining_m = 0.0;
}

bool Fh2RoadTripDirector::select_post_game_event_set(int64_t event_set_id, std::span<const Fh2RoadTripDef> itinerary) {
  if (event_set_id <= 0 || (!state_.is_post_game() && !unlocked_event_sets_.contains(event_set_id))) return false;
  const auto step = std::ranges::find(itinerary, event_set_id, &Fh2RoadTripDef::event_set_id);
  if (step == itinerary.end()) return false;
  const auto hub = std::ranges::find(hubs_, step->destination_hub_id, &Fh2DestinationHub::id);
  if (hub == hubs_.end()) return false;
  state_.active_hub_index = static_cast<int>(hub - hubs_.begin());
  state_.destination_event_set_id = event_set_id;
  state_.convoy_arrived = true;
  state_.active = false;
  state_.choice_dismissed = false;
  return true;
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
  gps_pending_ = st.active;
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
    auto cur = saved.key.empty() ? std::ranges::find(progress_, saved.hub_id, &Fh2HubProgress::hub_id)
                                 : std::ranges::find(progress_, saved.key, &Fh2HubProgress::key);
    if (cur == progress_.end()) continue;
    cur->unlocked = saved.unlocked;
    cur->visited = saved.visited;
    cur->championships_completed = saved.championships_completed;
    cur->championships_won = saved.championships_won;
    cur->visit_count = std::max(saved.visit_count, saved.visited ? 1 : 0);
  }
  state_.post_game_unlocked |= state_.finale_won;
  if (state_.destination_event_set_id > 0 && state_.convoy_arrived)
    unlocked_event_sets_.insert(state_.destination_event_set_id);
  evaluate_finale_unlock();
}

bool Fh2OpenWorldSession::start_championship(int64_t id, const Fh2CarEligibilityInput& player_car, std::string* error) {
  const Fh2ChampionshipDef* def = catalog_.find_championship(id);
  if (!def) {
    if (error) *error = "Championship id not found: " + std::to_string(id);
    return false;
  }
  if (def->is_finale && !road_trip_.state().finale_unlocked) {
    if (error) *error = "Horizon Finale is locked until required championships are completed";
    return false;
  }
  const Fh2CarBucketDef* bucket = catalog_.find_bucket(def->car_bucket_id);
  if (bucket && !catalog_.is_car_in_division(player_car.car_id, bucket->id)) {
    if (error) *error = "Car is not in " + bucket->name + " division";
    return false;
  }
  for (const auto& st : def->stages) {
    const auto er = catalog_.event_restrictions.find(st.id);
    if (er != catalog_.event_restrictions.end() && !shift::data::car_passes(er->second, player_car.props)) {
      if (error) *error = "Car does not meet event restrictions";
      return false;
    }
  }
  if (!championship_.start(*def, bucket, player_car, vfs_, error)) return false;
  road_trip_.dismiss_choice();
  championship_.set_finale_replay(def->is_finale &&
                                  (road_trip_.state().finale_won || road_trip_.won_championship_ids().contains(id)));
  return true;
}

const Fh2ChampionshipDef* Fh2OpenWorldSession::destination_championship(int64_t car_id) const {
  const auto* hub = road_trip_.active_hub();
  const auto& trip = road_trip_.state();
  if (!hub || !trip.convoy_arrived || trip.destination_event_set_id <= 0) return nullptr;
  return catalog_.find_hub_championship(hub->id, car_id, {}, trip.destination_event_set_id);
}

bool Fh2OpenWorldSession::destination_event_available(const Fh2EventTriggerDef& event,
                                                      const Fh2ChampionshipDef* series) const {
  const auto& trip = road_trip_.state();
  if (event.radius_m <= 0.0) return false;
  if (event.road_trip_event_type == Fh2RoadTripEventType::kFinale)
    return trip.finale_unlocked && !championship_.is_active();
  if (!trip.convoy_arrived || trip.destination_event_set_id <= 0 ||
      event.destination_event_set_id != trip.destination_event_set_id)
    return false;
  if (event.road_trip_event_type == Fh2RoadTripEventType::kShowcase)
    return !championship_.is_active() && showcase_unlocked(event.event_id);
  if (event.road_trip_event_type != Fh2RoadTripEventType::kCareerRace) return false;
  if (championship_.is_active()) {
    const auto* current = championship_.current_stage();
    return current && current->id == event.event_id;
  }
  return series && std::ranges::find(series->stages, event.event_id, &Fh2RaceStageDef::id) != series->stages.end();
}

Fh2StagePayout Fh2OpenWorldSession::complete_championship_stage(int player_place, const std::vector<int>& ai_places,
                                                                int difficulty_percent, int64_t race_skill_points,
                                                                const shift::data::CarProperties* player_car_props) {
  const auto* stage = championship_.current_stage();
  const bool distance_award = stage && stage->distance_award;
  const int64_t stage_id = stage ? stage->id : 0;
  const int64_t sponsor_id = stage ? stage->sponsorship_deal_id : 0;
  auto payout = championship_.complete_current_stage(player_place, ai_places, progression_.perks().credits_multiplier(),
                                                     progression_.perks().xp_multiplier(), vfs_, difficulty_percent);
  if (payout.credits > 0) progression_.add_credits(payout.credits, false);
  if (sponsor_id > 0 && player_car_props) {
    if (const auto* deal = catalog_.find_sponsorship_deal(sponsor_id)) {
      payout.sponsor_credits = progression_.try_complete_event_sponsor(stage_id, *deal, *player_car_props);
      payout.credits += payout.sponsor_credits;
    }
  }
  if (payout.xp > 0) {
    if (distance_award)
      payout.xp += std::min(INT32_MAX - payout.xp, catalog_.economy.event_skill_xp(race_skill_points));
    const auto gained = progression_.add_xp(payout.xp, false);
    if (distance_award) payout.credits += gained.level_up_credits;
  }
  return payout;
}

bool Fh2OpenWorldSession::advance_championship_stage() {
  return championship_.advance_to_next_stage(vfs_);
}

Fh2ChampionshipOutcome Fh2OpenWorldSession::finalize_championship() {
  auto out = championship_.finalize(progression_.perks().credits_multiplier(), progression_.perks().xp_multiplier());
  if (out.finished) {
    if (out.bonus_credits > 0) progression_.add_credits(out.bonus_credits, false);
    if (out.bonus_xp > 0) (void)progression_.add_xp(out.bonus_xp, false);
    const bool first_finish =
        out.is_finale ? completed_finales_.insert(out.championship_id).second && !road_trip_.state().finale_won
                      : !road_trip_.completed_championship_ids().contains(out.championship_id);
    race::RoadTripAdvanceResult adv{};
    road_trip_.record_championship_result(out, catalog_.road_trips, championship_.definition().destination_event_set_id,
                                          &adv);
    if (adv.road_trip_finished) {
      out.completed_road_trip_id = adv.completed_road_trip_id;
      out.road_trip_bonus_credits = adv.reward_credits;
      out.road_trip_bonus_xp = adv.reward_xp;
      if (adv.reward_credits > 0) progression_.add_credits(adv.reward_credits, false);
      if (adv.reward_xp > 0) (void)progression_.add_xp(adv.reward_xp, false);
    }
    out.post_game_unlocked = road_trip_.state().post_game_unlocked;
    (void)progression_.refresh_wristband(road_trip_.total_championships_completed());
    if (first_finish) (void)progression_.record_sponsor_action("championships", 1);
  }
  return out;
}

}  // namespace shift::games::fh2
