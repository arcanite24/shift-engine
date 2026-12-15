#include "titles/fh2/fh2_director.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>

#include "race/event.h"
#include "race/route_grid_builder.h"
#include "runtime/game_session.h"
#include "runtime/gps_checkpoints.h"
#include "runtime/open_world_traffic_host.h"
#include "runtime/race_field.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_freeroam_activities.h"
#include "wave_d_physics_bridge.h"
#include "world/collision.h"
namespace carview {

namespace {

using shift::core::lower_ascii;
using shift::core::upper_ascii;

std::vector<std::string> build_division_candidates(const GameSession& s, const shift::games::fh2::Fh2Catalog& catalog,
                                                   const shift::games::fh2::Fh2CarBucketDef* bucket,
                                                   const shift::catalog::CatalogCar* player_car,
                                                   const std::function<bool(const shift::catalog::CatalogCar&)>& match,
                                                   size_t rotation_seed) {
  if (!s.catalog) return {};
  const std::string player_lo = lower_ascii(s.car_stats.media_name);
  const int player_pi = (player_car && player_car->performance_index > 0) ? player_car->performance_index : 650;
  const int64_t player_sub =
      (player_car && catalog.car_bucket_ids.contains(player_car->id)) ? catalog.car_bucket_ids.at(player_car->id) : 0;
  struct Cand {
    std::string media;
    int64_t make_id = 0;
    int tier = 1;
    int pi_delta = 0;
  };
  std::vector<Cand> cands;
  for (const auto& car : s.catalog->cars()) {
    if (!car.drivable || car.media_name.empty() || lower_ascii(car.media_name) == player_lo) continue;
    if (bucket && !match(car)) continue;
    const auto bit = catalog.car_bucket_ids.find(car.id);
    const bool same_sub = (player_sub > 0 && bit != catalog.car_bucket_ids.end() && bit->second == player_sub);
    const int pi = car.performance_index > 0 ? car.performance_index : player_pi;
    cands.push_back({car.media_name, car.make_id, same_sub ? 0 : 1, std::abs(pi - player_pi)});
  }
  std::ranges::sort(cands, [](const Cand& a, const Cand& b) {
    if (a.tier != b.tier) return a.tier < b.tier;
    if (a.pi_delta != b.pi_delta) return a.pi_delta < b.pi_delta;
    return a.media < b.media;
  });
  // Interleave by make inside each tier so race grids showcase varied manufacturers.
  std::vector<std::string> ordered;
  ordered.reserve(cands.size());
  for (int tier = 0; tier <= 1; ++tier) {
    std::vector<Cand> slice;
    for (const auto& c : cands)
      if (c.tier == tier) slice.push_back(c);
    if (slice.empty()) continue;
    std::map<int64_t, std::vector<std::string>> by_make;
    for (const auto& c : slice) by_make[c.make_id].push_back(c.media);
    std::vector<std::vector<std::string>> groups;
    for (auto& [mk, list] : by_make) groups.push_back(std::move(list));
    if (groups.size() > 1u) std::rotate(groups.begin(), groups.begin() + (rotation_seed % groups.size()), groups.end());
    size_t max_len = 0;
    for (const auto& g : groups) max_len = std::max(max_len, g.size());
    for (size_t row = 0; row < max_len; ++row) {
      for (const auto& g : groups) {
        if (row < g.size()) ordered.push_back(g[row]);
      }
    }
  }
  return ordered;
}

}  // namespace

void Fh2SessionDirector::ensure_race_ai_grid(GameSession& s, size_t desired_total_cars) {
  if (s.showroom_mode || s.sys.vehicles.empty() || !fh2_session_) return;
  const size_t target_cars = std::min<size_t>(desired_total_cars, 8u);
  const auto& catalog = fh2_session_->catalog();
  const auto* bucket = catalog.find_bucket(fh2_session_->championship().definition().car_bucket_id);
  if (!race_ui_flow_.division_name.empty() && race_ui_flow_.phase == Fh2RaceFlowPhase::kSavingLoading) {
    for (const auto& candidate : catalog.car_buckets) {
      if (shift::core::iequals_ascii(s.resolve_localized_text(candidate.name, candidate.name),
                                     race_ui_flow_.division_name)) {
        bucket = &candidate;
        break;
      }
    }
  }
  const auto matches_bucket = [&](const shift::catalog::CatalogCar& car) {
    if (!bucket) return true;
    return catalog.is_car_in_division(car.id, bucket->id) &&
           shift::games::fh2::check_car_bucket_eligibility(*bucket, build_eligibility_for_car(&car));
  };
  std::vector<std::pair<size_t, std::string>> preloaded;
  const std::string player_lo = lower_ascii(s.car_stats.media_name);
  for (size_t di = 0; di < drivatar_asset_indices_.size(); ++di) {
    const std::string& media = di < drivatar_asset_media_.size() ? drivatar_asset_media_[di] : s.car_stats.media_name;
    if (media.empty() || lower_ascii(media) == player_lo) continue;
    if (bucket && s.catalog) {
      const auto* car = s.catalog->find_car_by_media(media);
      if (!car || !matches_bucket(*car)) continue;
    }
    preloaded.emplace_back(drivatar_asset_indices_[di], media);
  }
  const auto* player_cc = s.catalog ? s.catalog->find_car_by_media(s.car_stats.media_name) : nullptr;
  const size_t seed = size_t(std::max<int64_t>(0, fh2_session_->championship().definition().id)) +
                      fh2_session_->championship().current_stage_index() * 3u;
  const auto candidates = build_division_candidates(s, catalog, bucket, player_cc, matches_bucket, seed);
  rebuild_race_ai_roster(s, target_cars, candidates, preloaded, s.caps.max_distinct_rivals);
}

shift::games::fh2::Fh2CarEligibilityInput Fh2SessionDirector::build_eligibility_for_car(
    const shift::catalog::CatalogCar* cc) const {
  shift::games::fh2::Fh2CarEligibilityInput elig{};
  if (cc) {
    elig.car_id = cc->id;
    elig.pi = (cc->performance_index > 0) ? cc->performance_index : 750;
    elig.class_id = (cc->class_id > 0) ? cc->class_id : 4;
    elig.props.year = (cc->year > 0) ? uint32_t(cc->year) : 0u;
    elig.props.value = (cc->base_cost > 0) ? uint32_t(cc->base_cost) : 0u;
    elig.props.make = (cc->make_id > 0) ? uint16_t(cc->make_id) : 0u;
    elig.props.drive_type = (cc->drive_type_id > 0) ? uint8_t(cc->drive_type_id) : 0u;
    elig.props.region = (cc->region_id > 0) ? uint8_t(cc->region_id) : 0u;
    elig.props.country = (cc->country_id > 0) ? uint8_t(cc->country_id) : 0u;
  } else {
    elig.pi = 750;
    elig.class_id = 4;
  }
  return elig;
}

bool Fh2SessionDirector::apply_event_entry_car(GameSession& s) {
  if (!race_ui_flow_.pending_car_id) return true;
  if (!fh2_session_ || !s.catalog) return false;
  auto& player_garage = fh2_session_->garage();
  const auto owned = std::ranges::find(player_garage.cars, race_ui_flow_.pending_car_id, &garage::Car::car_id);
  const auto* car = s.catalog->find_car(race_ui_flow_.pending_car_id);
  if (owned == player_garage.cars.end() || !car) return false;
  if (shift::core::iequals_ascii(car->media_name, s.car_stats.media_name)) return true;
  if (!s.hot_swap_player_car(car->media_name, /*apply_shell_upgrades=*/true) ||
      !shift::core::iequals_ascii(car->media_name, s.car_stats.media_name))
    return false;
  player_garage.selected = owned->id;
  return true;
}

bool Fh2SessionDirector::setup_championship_route(GameSession& s) {
  if (s.showroom_mode || !s.backend || !fh2_session_ || s.sys.vehicles.empty()) return false;
  auto& championship = fh2_session_->championship();
  const auto* stage = championship.current_stage();
  if (!stage || (stage->route_id > 0 && !championship.has_owt_route())) {
    abort_race_to_freeroam(s);
    return false;
  }
  drive::Vec3 p0 = s.sys.vehicles[0]->position();
  if (!has_freeroam_return_) store_freeroam_return(s);
  const race::GroundHeightSampler sampler = [&](double x, double z, double& hy) {
    return s.sys.ground && world::road_ground_height(*s.sys.ground, x, z, hy, hy);
  };

  const int target_route = std::max(0, stage->route_id);
  if (s.catalog && championship.current_stage_index() == 0)
    championship.set_rival_names(race::load_freeroam_ai_player_names(
        s.catalog->visual_database(), [&s](const std::string& raw) { return s.resolve_localized_text(raw, {}); }));
  if (championship.has_owt_route() && !championship.active_owt().points.empty()) {
    const auto& start = championship.active_owt().points.front();
    p0 = {start.x, start.y, start.z};
  }
  race::Route route_xml{};
  if (race::load_route(s.vfs, target_route, route_xml, "Anthem", "Ribbon_00")) {
    if (const auto* pole = route_xml.find("start_location_00")) p0 = {pole->x, pole->y, pole->z};
  }
  if (s.smash_world_loaded) s.smash_world.set_active_route(target_route);
  race::AiLineFile chosen_line = championship.has_owt_route() ? championship.active_owt() : race::AiLineFile{};
  race::align_racing_line_to_route(route_xml, chosen_line, active_roads_for_surface());
  auto gates = race::route_checkpoint_gates(route_xml, 4.0);
  race::RaceRulesConfig rcfg{};
  const auto settings = shift::core::iequals_ascii(stage->race_type, "Street") ? "streetrace" : "default";
  if (gates.empty() || !prepare_race_field(s, target_route, p0, chosen_line, settings, rcfg) ||
      !race::validate_and_ground_owt(sampler, p0.x, p0.z, chosen_line, 0.0)) {
    std::fprintf(stderr, "[Race] Invalid checkpoint or driving data for route %d\n", target_route);
    abort_race_to_freeroam(s);
    return false;
  }
  s.sys.owt_provider = std::make_unique<race::OwtRacingLineProvider>(std::move(chosen_line));
  s.sys.racing_line = s.sys.owt_provider.get();

  rcfg.mode =
      s.sys.racing_line->is_closed_circuit() ? race::RaceModeKind::kCircuitRace : race::RaceModeKind::kPointToPoint;
  rcfg.total_laps = s.sys.racing_line->is_closed_circuit() ? uint32_t(std::clamp(stage->laps, 1, 10)) : 1u;
  s.sys.director.configure(*s.sys.racing_line, rcfg, s.total_cars);
  s.sys.director.set_checkpoint_gates(std::move(gates));

  has_race_start_line_ = race::extract_route_start_line(route_xml, race_start_line_pos_, race_start_line_dir_);
  s.sys.grid = race::build_grid_from_route_slots(route_xml, s.total_cars, s.total_cars - 1u);
  if (s.sys.grid.size() < s.total_cars) {
    s.sys.grid = s.sys.director.build_starting_grid(s.total_cars, /*row_spacing_m=*/7.5, /*lateral_offset_m=*/2.0);
    if (!s.sys.grid.empty()) std::rotate(s.sys.grid.begin(), s.sys.grid.end() - 1, s.sys.grid.end());
  }
  race::ground_grid_poses(s.sys.grid, sampler);

  s.sys.brains.clear();
  std::vector<const drive::Vehicle*> vptrs;
  vptrs.reserve(s.total_cars);
  for (size_t i = 0; i < s.total_cars && i < s.sys.grid.size(); ++i) {
    s.sys.vehicles[i]->reset(drive::Vec3{s.sys.grid[i].x, s.sys.grid[i].y + 0.18, s.sys.grid[i].z},
                             s.sys.grid[i].heading_rad);
    s.sys.vehicles[i]->settle_on_ground(*s.sys.ground);
    drive::init_consumables(s.sys.consumables[i], s.sys.vehicles[i]->params(), s.sys.tuning, 55.0);
    s.sys.pit_ctrls[i] = drive::PitStopController{};
    race::AiDriverProfile prof{};
    prof.skill = 0.94;
    prof.preferred_lane = race::grid_lane_bias(s.sys.grid[i], s.sys.racing_line->ai_line());
    prof.hold_grid_lane = true;
    auto brain = std::make_unique<race::UnifiedSplineAiBrain>(*s.sys.racing_line, prof);
    brain->configure_for_vehicle(s.sys.vehicles[i]->params());
    s.sys.brains.push_back(std::move(brain));
    vptrs.push_back(s.sys.vehicles[i].get());
  }
  s.sys.director.step(vptrs, 1e-6);
  if (championship.definition().trophies_required) {
    if (race_ui_flow_.pending_tod_s > 0) apply_tod_hour(s, race_ui_flow_.pending_tod_s / 3600.0, true);
    s.tod_clock.paused = true;
  }
  if (!s.cfg->headless && race_ui_flow_.phase != Fh2RaceFlowPhase::kSavingLoading) {
    race_ui_flow_ = {};
    race_ui_flow_.phase = Fh2RaceFlowPhase::kPreRaceMenu;
    race_ui_flow_.hub_title = upper_ascii(active_hub_name(s));
    race_ui_flow_.event_title = upper_ascii(s.resolve_localized_text(stage->name, "Championship Event"));
    race_ui_flow_.grid_prepared = true;
    s.sys.race_flow.reset();
    s.sys.director.set_phase(race::RacePhase::kPreRace);
  }
  skill_chain_.clear_active_chain();
  skill_chain_.reset_race_skills_banked();
  champ_next_stage_ready_ = champ_stage_awarded_ = false;
  if (!championship.current_stage_index()) champ_last_completed_stage_ = 0;
  race_ui_flow_.point_to_point = stage->point_to_point;
  if (stage->point_to_point) {
    const auto& finish = *route_xml.find("finish_line");  // Validated by route_checkpoint_gates.
    race_ui_flow_.finish_pos = {finish.x, finish.y, finish.z};
    race_ui_flow_.finish_heading = std::atan2(finish.fx, finish.fz);
  }
  std::printf(
      "[FH2] championship-route: source=championship_owt route=%d pts=%zu len=%.1fm closed=%d laps=%u cars=%zu\n",
      target_route, s.sys.racing_line->ai_line().points.size(), s.sys.racing_line->lap_length_m(),
      s.sys.racing_line->is_closed_circuit() ? 1 : 0, rcfg.total_laps, s.total_cars);
  return true;
}

void Fh2SessionDirector::clear_active_side_modes(GameSession& s) {
  intro_active_ = false;
  if (h2h_.rival_vehicle()) s.reset_rewind_all();
  showdown_.active = false;
  car_meet_active_ = false;
  car_meet_cars_.clear();
  fnf_active_ = false;
  fnf_has_finish_ = false;
  if (showcase_dir_.active()) {
    showcase_dir_.reset();
    s.sys.gpu_host.clear_showcase_pgeo_model();
  }
}

static void start_headless_championship(GameSession& s, const shift::games::fh2::Fh2RaceStageDef& stage) {
  const uint32_t laps = s.sys.racing_line->is_closed_circuit() ? uint32_t(std::clamp(stage.laps, 1, 10)) : 1u;
  s.sys.director.start_countdown(RaceFlowController::kCountdownDurationSec);
  s.sys.race_flow.start_race(stage.name, laps, uint64_t(stage.base_credits), uint32_t(stage.base_xp), true);
}

bool Fh2SessionDirector::start_championship_live(GameSession& s, int64_t champ_id) {
  if (!fh2_session_ || fh2_session_->championship().is_active() || !s.backend || s.showroom_mode ||
      s.sys.vehicles.empty())
    return false;
  const auto& catalog = fh2_session_->catalog();
  const auto& trip = fh2_session_->road_trip();
  const auto* active_cc = s.catalog ? s.catalog->find_car_by_media(s.car_stats.media_name) : nullptr;
  const auto elig = build_eligibility_for_car(active_cc);
  const auto* def = catalog.find_championship(champ_id);
  if (!def && champ_id == 1 && trip.active_hub())
    def = catalog.find_hub_championship(trip.active_hub()->id, active_cc ? active_cc->id : 0,
                                        trip.completed_championship_ids());
  if (!def || (def->is_finale && !trip.state().finale_unlocked)) return false;
  std::string elig_reason;
  if (!fh2_session_->start_championship(def->id, elig, &elig_reason)) {
    board_toast_timer_ = 4.2f;
    board_toast_title_ = "CHAMPIONSHIP UNAVAILABLE";
    board_toast_detail_ = upper_ascii(elig_reason);
    return false;
  }
  clear_active_side_modes(s);
  ensure_race_ai_grid(s, 8u);
  if (!setup_championship_route(s)) return false;
  if (s.cfg->headless) start_headless_championship(s, *fh2_session_->championship().current_stage());
  return true;
}

void Fh2SessionDirector::settle_championship_stage(GameSession& s) {
  auto& series = fh2_session_->championship();
  const auto* rp0 = s.sys.director.racer(0);
  if (!series.is_active() || champ_stage_awarded_ || !rp0 || !rp0->finished) return;
  const int place = std::clamp(int(rp0->position), 1, 8), bonus = s.sys.game_shell.assist_cr_bonus_pct();
  std::vector<int> ai_places;
  for (size_t ri = 1; ri < s.total_cars; ++ri) {
    if (const auto* rpi = s.sys.director.racer(ri)) ai_places.push_back(std::clamp(int(rpi->position), 1, 8));
  }
  const auto& def = series.definition();
  if (def.trophies_required && has_freeroam_return_) {
    freeroam_return_tod_hour_ = s.tod_clock.hour();
    if (race_ui_flow_.point_to_point) {
      freeroam_return_pos_ = race_ui_flow_.finish_pos;
      freeroam_return_heading_ = race_ui_flow_.finish_heading;
    }
  }
  const auto& stage_title = series.current_stage() ? series.current_stage()->name : def.name;
  PostRaceSummary sum{};
  sum.event_title = s.resolve_localized_text(stage_title, stage_title);
  const auto* active_cc = s.catalog ? s.catalog->find_car_by_media(s.car_stats.media_name) : nullptr;
  const auto active_elig = build_eligibility_for_car(active_cc);
  const auto payout = fh2_session_->complete_championship_stage(place, ai_places, bonus,
                                                                skill_chain_.race_skills_banked(), &active_elig.props);
  champ_stage_awarded_ = true;
  const bool more = fh2_session_->advance_championship_stage();
  champ_next_stage_ready_ = more && !def.trophies_required;
  int64_t bonus_cr = 0;
  int bonus_xp = 0;
  char ctitle[160], cdet[160];
  if (more && def.trophies_required) {
    series.suspend();
  } else if (champ_next_stage_ready_) {
    champ_last_completed_stage_ = payout.stage_index + 1;
    std::snprintf(ctitle, sizeof(ctitle), "STAGE %d/%zu COMPLETE", champ_last_completed_stage_, series.total_stages());
    std::snprintf(cdet, sizeof(cdet), "P%d (+%d PTS) - NEXT STAGE READY", payout.place, payout.points_awarded);
    board_toast_timer_ = 5.5f;
    board_toast_title_ = ctitle;
    board_toast_detail_ = cdet;
  } else {
    const auto outcome = fh2_session_->finalize_championship();
    if (outcome.finished) {
      bonus_cr = outcome.bonus_credits;
      bonus_xp = outcome.bonus_xp;
      std::snprintf(cdet, sizeof(cdet), "CHAMPIONSHIP BONUS +%s CR  //  +%s XP",
                    format_comma_int(int(outcome.bonus_credits)).c_str(), format_comma_int(outcome.bonus_xp).c_str());
      board_toast_timer_ = 5.5f;
      board_toast_title_ = outcome.trophy_awarded || outcome.won ? "CHAMPIONSHIP TROPHY WON!" : "CHAMPIONSHIP FINISHED";
      board_toast_detail_ = cdet;
    }
  }
  if (def.trophies_required > 0) {
    sum.page = ResultPage::kRewards;
    const int earned = series.destination_results().podiums(def.destination_event_set_id);
    sum.event_title += "  PODIUMS " + std::to_string(earned) + "/" + std::to_string(def.trophies_required);
  }
  sum.finish_position = uint32_t(payout.place);
  sum.total_racers = uint32_t(std::max<size_t>(1u, s.total_cars));
  sum.best_lap_s = rp0->fastest_completed_lap_s();
  sum.clean_lap = !rp0->dirty_lap;
  sum.base_cr = uint64_t(std::max<int64_t>(0, payout.credits + bonus_cr));
  sum.assist_bonus_cr = sum.clean_bonus_cr = 0;
  sum.xp_earned = uint32_t(std::max(0, payout.xp + bonus_xp));
  sum.driver_level = uint32_t(std::max(1, fh2_session_->progression().driver_level()));
  if (!def.trophies_required)
    for (const auto& st : series.standings())
      sum.standings_rows.push_back(st.driver_name + " (" + std::to_string(st.total_points) + " PTS)");
  race_ui_flow_.phase = Fh2RaceFlowPhase::kNone;
  s.sys.race_flow.reset();
  s.sys.game_shell.set_committed_post_race(sum);
  if (!s.cfg->headless)
    s.sys.game_shell.open(ShellScreen::kPostRace);
  else if (!champ_next_stage_ready_)
    abort_race_to_freeroam(s);
  populate_shell_career_events(s);
  sync_shell_and_map_state(s);
  queue_async_save(s);
}

bool Fh2SessionDirector::launch_next_championship_stage(GameSession& s) {
  if (!fh2_session_ || !fh2_session_->championship().is_active() ||
      fh2_session_->championship().is_championship_complete()) {
    champ_next_stage_ready_ = false;
    return false;
  }
  const auto checkpoint = fh2_session_->championship().checkpoint();
  const auto* def = fh2_session_->catalog().find_championship(checkpoint.series_id);
  if (s.sys.vehicles.size() < 8u) ensure_race_ai_grid(s, 8u);
  if (!setup_championship_route(s)) {
    const bool preserved = def && fh2_session_->championship().restore_checkpoint(*def, checkpoint, &s.vfs);
    board_toast_timer_ = 5.0f;
    board_toast_title_ = "NEXT RACE UNAVAILABLE";
    board_toast_detail_ = preserved ? "CHAMPIONSHIP PROGRESS RETAINED" : "RETURN TO CAREER EVENTS TO TRY AGAIN";
    return false;
  }
  s.skid_sys.clear();
  s.prev_player_lap = 1u;
  s.prev_player_lap_s = s.player_last_lap_s = 0.0;
  const auto& ch = fh2_session_->championship();
  if (s.cfg->headless) start_headless_championship(s, *ch.current_stage());
  const int stg_num = std::min(int(ch.current_stage_index()) + 1, std::max(1, int(ch.total_stages())));
  const int stg_tot = std::max(1, int(ch.total_stages()));
  board_toast_timer_ = 3.8f;
  board_toast_title_ = "CHAMPIONSHIP STAGE " + std::to_string(stg_num) + "/" + std::to_string(stg_tot) + " STARTED";
  board_toast_detail_ = upper_ascii(s.resolve_localized_text(ch.current_stage()->name, "Championship Event"));
  return true;
}

bool Fh2SessionDirector::start_road_trip_live(GameSession& s, int hub_idx) {
  if (!fh2_session_ || s.sys.vehicles.empty()) return false;
  if (!fh2_session_->start_road_trip(hub_idx)) return false;
  if (h2h_.rival_vehicle()) s.reset_rewind_all();
  if (s.backend) s.backend->set_active_route(0);
  const auto& hub = *fh2_session_->road_trip().active_hub();
  map_waypoint_active_ = true;
  map_waypoint_pos_ = hub.position;
  const std::string up_hub = upper_ascii(hub.display_name);
  board_toast_timer_ = 4.0f;
  board_toast_title_ = "HORIZON ROAD TRIP  ->  " + up_hub;
  board_toast_detail_ = "FOLLOW CYAN GPS RIBBON TO " + up_hub + " FESTIVAL HUB";
  std::printf("[FH2] roadtrip started -> hub=%s (idx=%d)\n", hub.display_name.c_str(), hub_idx);
  return true;
}

bool Fh2SessionDirector::start_bucket_list_live_core(GameSession& s, int bl_id) {
  if (!fh2_session_ || s.sys.vehicles.empty()) return false;
  if (!fh2_session_->start_bucket_list(bl_id) && !fh2_session_->start_bucket_list(1)) return false;
  clear_active_side_modes(s);
  if (s.backend) s.backend->set_active_route(0);
  bl_was_active_ = fh2_session_->bucket_list().is_active();
  bl_active_id_ = fh2_session_->bucket_list().active_id();
  bl_peak_kmh_ = 0.0;
  if (const auto* def = fh2_session_->bucket_list().active_def()) {
    if (def->objective == shift::games::fh2::Fh2BucketListObjective::kTimeToDestination) {
      map_waypoint_active_ = true;
      map_waypoint_pos_ = def->end_pos;
      const drive::Vec3 p0 = s.sys.vehicles[0]->position();
      if (fh2_session_->navigation().ready()) {
        (void)fh2_session_->navigation().set_gps_destination(
            def->end_pos[0], def->end_pos[2], traffic::GpsDestKind::kFestivalRace, def->name, p0.x, p0.z);
      }
    }
    std::printf("[FH2] bucket-list started: #%d '%s' (hero=%s, limit=%.0fs)\n", def->id, def->name.c_str(),
                def->hero_car_media.c_str(), def->time_limit_s);
  }
  return true;
}

bool Fh2SessionDirector::start_bucket_list_live(GameSession& s, int bl_id) {
  if (!start_bucket_list_live_core(s, bl_id)) return false;
  if (const auto* bdef = fh2_session_ ? fh2_session_->bucket_list().active_def() : nullptr) {
    if (!bdef->hero_car_media.empty() && s.vfs.exists("media/cars/" + lower_ascii(bdef->hero_car_media) + ".zip")) {
      (void)s.hot_swap_player_car(bdef->hero_car_media, /*apply_shell_upgrades=*/false);
    }
    board_toast_timer_ = 3.6f;
    board_toast_title_ = "BUCKET LIST #" + std::to_string(bdef->id) + " STARTED";
    board_toast_detail_ = bdef->name + "  -  HERO CAR: " + s.active_car_label;
  }
  return true;
}

bool Fh2SessionDirector::start_h2h_live(GameSession& s, uint8_t h2h_ai_diff) {
  if (!fh2_session_ || s.sys.vehicles.empty() || is_traffic_suppressed(s) || garage_flow_.is_active() ||
      fh2_session_->bucket_list().is_active())
    return false;
  if (s.backend) s.backend->set_active_route(0);
  const drive::Vec3 p0 = s.sys.vehicles[0]->position();
  const drive::Vec3 f0 = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  const double h0 = std::atan2(f0.x, f0.z);

  uint32_t chosen_id = 0;
  std::string chosen_name = "L. ROSSI";
  std::string chosen_media;
  int64_t stake_cr = 5000;
  std::array<float, 3> chosen_paint{0.92f, 0.14f, 0.62f};
  OpenWorldH2hCandidate cand{};
  if (traffic_host_) {
    cand = traffic_host_->nearest_h2h_candidate(p0, h0, 140.0, s.sim_elapsed_sec);
    if (cand.valid) {
      chosen_id = cand.drivatar_id;
      if (!cand.driver_name.empty()) chosen_name = cand.driver_name;
      chosen_media = cand.car_media;
      if (cand.wager_credits > 0) stake_cr = cand.wager_credits;
      traffic_host_->set_hidden_drivatar(int(cand.drivatar_id));
    } else {
      traffic_host_->set_hidden_drivatar(-1);
    }
  }
  const traffic::Roads* roads_ptr =
      (fh2_session_->navigation().ready() && !fh2_session_->navigation().roads().roads().empty())
          ? &fh2_session_->navigation().roads()
          : nullptr;
  std::vector<GpsPathSample> h2h_path;
  double unused_phase = 0.0;
  bool unused_used = false;
  sample_nav_forward_chain(roads_ptr, p0, std::sin(h0), std::cos(h0), false, 0.0, 0.0, 650.0, 10.0, h2h_path,
                           unused_phase, unused_used);
  drive::Vec3 fin_pos{p0.x + std::sin(h0) * 650.0, p0.y, p0.z + std::cos(h0) * 650.0};
  std::vector<std::array<float, 3>> route_pts;
  route_pts.reserve(h2h_path.size());
  for (const auto& smp : h2h_path) {
    double hy = smp.y;
    (void)s.backend->collision().sample_height(smp.x, smp.z, hy);
    route_pts.push_back({float(smp.x), float(hy), float(smp.z)});
  }
  if (!route_pts.empty())
    fin_pos = {double(route_pts.back()[0]), double(route_pts.back()[1]), double(route_pts.back()[2])};

  std::string rival_media = s.car_stats.media_name;
  h2h_rival_asset_idx_ = s.player_asset_idx;
  bool matched_media = false;
  if (!chosen_media.empty()) {
    const std::string target_lo = lower_ascii(chosen_media);
    for (size_t i = 0; i < drivatar_asset_media_.size() && i < drivatar_asset_indices_.size(); ++i) {
      if (lower_ascii(drivatar_asset_media_[i]) == target_lo) {
        h2h_rival_asset_idx_ = drivatar_asset_indices_[i];
        rival_media = drivatar_asset_media_[i];
        matched_media = true;
        break;
      }
    }
    if (!matched_media) {
      for (size_t i = 0; i < traffic_asset_media_.size() && i < traffic_asset_indices_.size(); ++i) {
        if (lower_ascii(traffic_asset_media_[i]) == target_lo) {
          h2h_rival_asset_idx_ = traffic_asset_indices_[i];
          rival_media = traffic_asset_media_[i];
          matched_media = true;
          break;
        }
      }
    }
  }
  if (!matched_media) {
    const size_t fallback_slot = size_t(chosen_id);
    if (!drivatar_asset_indices_.empty()) {
      const size_t slot = fallback_slot % drivatar_asset_indices_.size();
      h2h_rival_asset_idx_ = drivatar_asset_indices_[slot];
      if (slot < drivatar_asset_media_.size()) rival_media = drivatar_asset_media_[slot];
    } else if (!traffic_asset_indices_.empty()) {
      const size_t slot = fallback_slot % traffic_asset_indices_.size();
      h2h_rival_asset_idx_ = traffic_asset_indices_[slot];
      if (slot < traffic_asset_media_.size()) rival_media = traffic_asset_media_[slot];
    }
  }
  h2h_rival_paint_ = resolve_oem_paint_for_car(s.catalog.get(), rival_media, chosen_paint);
  WaveDVehicleBuildDetails hdet{};
  const drive::CarParams rival_params = build_vehicle_params_from_catalog_detailed(
      s.catalog.get(), s.vfs, rival_media, nullptr, nullptr, s.sys.handling_policy.substep_hz, s.badge, &hdet);
  h2h_rival_extents_ = hdet.half_extents;
  h2h_rival_sim_damage_ = drive::Vehicle::DamageMods{};
  drive::Vec3 rival_start = cand.valid ? cand.position
                                       : drive::Vec3{p0.x + std::sin(h0) * 11.0 + std::cos(h0) * 3.2, p0.y,
                                                     p0.z + std::cos(h0) * 11.0 - std::sin(h0) * 3.2};
  const double rival_heading = cand.valid ? cand.heading_rad : h0;
  if (double rgy = rival_start.y; s.backend->collision().sample_height(rival_start.x, rival_start.z, rgy)) {
    rival_start.y = rgy + 0.18;
  }
  h2h_.start(rival_params, rival_start, rival_heading, fin_pos, route_pts, chosen_name, stake_cr, h2h_ai_diff);
  audio_bridge_.trigger_freeroam_stinger(audio::FreeroamStinger::kH2hStart);
  map_waypoint_active_ = false;
  map_waypoint_hub_idx_ = -1;
  if (fh2_session_->navigation().ready()) {
    (void)fh2_session_->navigation().set_gps_destination(fin_pos.x, fin_pos.z, traffic::GpsDestKind::kFestivalRace,
                                                         "H2H Finish", p0.x, p0.z);
  }
  board_toast_timer_ = 3.5f;
  board_toast_title_ = "HEAD-TO-HEAD VS " + chosen_name;
  board_toast_detail_ = "FIRST TO THE FINISH WINS +" + format_comma_int(int(stake_cr)) + " CR & +1,500 XP";
  std::printf("[FH2] head-to-head started vs %s (%s, dist=%.0fm)\n", chosen_name.c_str(), rival_media.c_str(),
              h2h_.total_distance_m());
  return true;
}

bool Fh2SessionDirector::enter_car_meet_live(GameSession& s, std::string_view hub_key) {
  if (s.showroom_mode || !fh2_session_ || s.sys.vehicles.empty()) return false;
  std::string key_lo = lower_ascii(hub_key);
  if (key_lo.empty()) key_lo = "nice";
  if (!fh2_session_->enter_car_meet(key_lo)) (void)fh2_session_->enter_car_meet("nice");
  clear_active_side_modes(s);
  if (s.backend) s.backend->set_active_route(0);
  car_meet_active_ = true;

  const drive::Vec3 p0 = s.sys.vehicles[0]->position();
  const drive::Vec3 f0 = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  const double h0 = std::atan2(f0.x, f0.z);
  const double fx = std::sin(h0), fz = std::cos(h0), rx = fz, rz = -fx;
  const double arc_cx = p0.x + fx * 17.0 - rx * 1.2;
  const double arc_cz = p0.z + fz * 17.0 - rz * 1.2;
  constexpr double kArcRadius = 6.2;
  static constexpr std::array<double, 5> kFanAngles = {-0.74, -0.37, 0.0, 0.37, 0.74};
  static constexpr std::array<std::array<float, 3>, 5> kMeetFallbackPaints{{
      {0.86f, 0.12f, 0.10f},
      {0.10f, 0.44f, 0.88f},
      {0.96f, 0.72f, 0.08f},
      {0.92f, 0.93f, 0.96f},
      {0.94f, 0.40f, 0.08f},
  }};
  for (size_t ci = 0; ci < 5u; ++ci) {
    const double a = h0 + kFanAngles[ci];
    const double px = arc_cx + std::sin(a) * kArcRadius;
    const double pz = arc_cz + std::cos(a) * kArcRadius;
    const double face_h = std::atan2(p0.x - px, p0.z - pz);
    double py = p0.y;
    drive::Quat pori{};
    ground_road_vehicle_4wheels(s.backend->collision(), px, pz, py, face_h, py, pori);

    size_t asset_idx = s.player_asset_idx;
    std::string_view media;
    if (ci < drivatar_asset_indices_.size()) {
      asset_idx = drivatar_asset_indices_[ci];
      if (ci < drivatar_asset_media_.size()) media = drivatar_asset_media_[ci];
    } else if (!traffic_asset_indices_.empty()) {
      const size_t ti = ci % traffic_asset_indices_.size();
      asset_idx = traffic_asset_indices_[ti];
      if (ti < traffic_asset_media_.size()) media = traffic_asset_media_[ti];
    } else if (!drivatar_asset_indices_.empty()) {
      const size_t di = ci % drivatar_asset_indices_.size();
      asset_idx = drivatar_asset_indices_[di];
      if (di < drivatar_asset_media_.size()) media = drivatar_asset_media_[di];
    }
    Fh2CarMeetShowcaseCar sc{};
    sc.position = {px, py, pz};
    sc.orientation = pori;
    sc.asset_index = asset_idx;
    sc.paint = resolve_oem_paint_for_car(s.catalog.get(), media, kMeetFallbackPaints[ci]);
    car_meet_cars_.push_back(sc);
  }
  std::printf("[FH2] car-meet entered: hub=%s showcase_cars=%zu (+player=6)\n", key_lo.c_str(), car_meet_cars_.size());
  return true;
}

bool Fh2SessionDirector::start_car_meet_showdown_live(GameSession& s) {
  if (s.showroom_mode || !fh2_session_ || s.sys.vehicles.empty()) return false;
  if (!fh2_session_->car_meets().in_car_meet()) (void)fh2_session_->enter_car_meet(active_hub_name(s));
  const auto& builds = fh2_session_->car_meets().showcase_builds();
  const size_t opp_idx = builds.empty() ? 0u : (showdown_.opponent_idx % builds.size());
  if (!fh2_session_->car_meets().start_showdown(opp_idx, 804.67)) return false;

  const drive::Vec3 p0 = s.sys.vehicles[0]->position();
  const drive::Vec3 f0 = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  const double h0 = std::atan2(f0.x, f0.z);
  const traffic::Roads* roads_ptr =
      (fh2_session_->navigation().ready() && !fh2_session_->navigation().roads().roads().empty())
          ? &fh2_session_->navigation().roads()
          : nullptr;
  std::vector<GpsPathSample> sd_path;
  double unused_phase = 0.0;
  bool unused_used = false;
  sample_nav_forward_chain(roads_ptr, p0, std::sin(h0), std::cos(h0), false, 0.0, 0.0, 804.67, 10.0, sd_path,
                           unused_phase, unused_used);
  std::array<double, 3> fin_pos{p0.x + std::sin(h0) * 804.67, p0.y, p0.z + std::cos(h0) * 804.67};
  float fin_head = float(h0);
  if (!sd_path.empty()) {
    const auto& last = sd_path.back();
    double hy = last.y;
    (void)s.backend->collision().sample_height(last.x, last.z, hy);
    fin_pos = {last.x, hy, last.z};
    fin_head = float(std::atan2(last.tx, last.tz));
  }

  car_meet_active_ = false;
  car_meet_cars_.clear();
  if (h2h_.rival_vehicle()) s.reset_rewind_all();
  if (s.backend) s.backend->set_active_route(0);
  showdown_ = Fh2LiveShowdownState{};
  showdown_.active = true;
  showdown_.opponent_idx = opp_idx;
  showdown_.opponent_name = (opp_idx < builds.size() && !builds[opp_idx].driver_name.empty())
                                ? builds[opp_idx].driver_name
                                : std::string("CAR MEET RIVAL");
  showdown_.start_pos = {p0.x, p0.y, p0.z};
  showdown_.finish_pos = fin_pos;
  showdown_.finish_heading_rad = fin_head;
  showdown_.distance_m = std::max(200.0, std::hypot(fin_pos[0] - p0.x, fin_pos[2] - p0.z));
  showdown_.elapsed_s = 0.0;

  map_waypoint_active_ = true;
  map_waypoint_pos_ = fin_pos;
  if (fh2_session_->navigation().ready()) {
    (void)fh2_session_->navigation().set_gps_destination(fin_pos[0], fin_pos[2], traffic::GpsDestKind::kFestivalRace,
                                                         "Car Meet Showdown Finish", p0.x, p0.z);
  }
  board_toast_timer_ = 4.0f;
  board_toast_title_ = "CAR MEET SHOWDOWN VS " + upper_ascii(showdown_.opponent_name);
  board_toast_detail_ = "HALF-MILE DRAG TO THE FINISH LINE  -  FLOOR IT!";
  std::printf("[FH2] car-meet showdown started vs %s (dist=%.0fm)\n", showdown_.opponent_name.c_str(),
              showdown_.distance_m);
  return true;
}

}  // namespace carview
