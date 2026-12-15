#include "games/fm3/fm3_session.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace shift::games::fm3 {

bool Fm3MotorsportSession::init(const shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& state_root,
                                std::string* err) {
  state_root_ = state_root;

  // 1. Load calendar.cal from VFS (or synthetic fallback when running without disc assets).
  std::vector<uint8_t> cal_bytes;
  if (vfs.read_file("Media/ProfileSchema/calendar.cal", cal_bytes, nullptr) ||
      vfs.read_file("media/profileschema/calendar.cal", cal_bytes, nullptr)) {
    std::string cal_err;
    if (!parse_calendar_cal(cal_bytes, calendar_, &cal_err)) {
      if (err) *err = cal_err;
      return false;
    }
  } else {
    calendar_ = Fm3Calendar::make_synthetic();
  }

  // 2. Load FM3 career database from VFS (or synthetic fallback).
  if (vfs.exists("Media/DB/gamedb.slt") || vfs.exists("media/db/gamedb.slt")) {
    if (!catalog_.load_from_vfs(vfs, err)) return false;
  } else {
    catalog_ = Fm3CareerCatalog::make_synthetic();
  }

  // 3. Load carperfpred.bin MLP (optional).
  has_vfs_perf_model_ = false;
  std::vector<uint8_t> mlp_bytes;
  if (vfs.read_file("Media/AI/PerfPrediction/carperfpred.bin", mlp_bytes, nullptr) ||
      vfs.read_file("media/ai/perfprediction/carperfpred.bin", mlp_bytes, nullptr)) {
    has_vfs_perf_model_ = parse_car_perf_pred(mlp_bytes, perf_model_, nullptr) && perf_model_.valid();
  }
  if (!perf_model_.valid()) {
    perf_model_ = Fm3CarPerfPredModel::make_synthetic();
  }

  // 4. Load PI.xml (or synthetic fallback).
  if (!load_fm3_pi_config_from_vfs(vfs, pi_config_, nullptr)) {
    pi_config_ = garage::synthetic_pi_config();
  }

  // 5. Wire career subsystems.
  season_.configure(&calendar_, &catalog_);
  event_list_.bind_catalog(&catalog_);

  // 6. Restore existing FM3 career save from state_root if present.
  if (!state_root_.empty()) {
    std::string load_err;
    if (load_fm3_career(state_root_, career_save_, &load_err)) {
      career_save_.apply_to(season_, event_list_, progression_);
    } else if (!load_err.empty()) {
      if (err) *err = load_err;
      return false;
    }
  }

  initialized_ = true;
  return true;
}

bool Fm3MotorsportSession::start_mode(Fm3RaceMode mode, const race::IRacingLineProvider& line_provider,
                                      Fm3RaceConfig config) {
  config.mode = mode;
  // Pre-load matching best ghost from career_save_ when entering Time Trial / Hot Lap.
  if (mode == Fm3RaceMode::kTimeTrial) {
    const std::string track_key = config.track_name + "/" + config.ribbon_name;
    for (const auto& g : career_save_.ghosts) {
      if (g.track_id == track_key && g.valid()) {
        race_.set_best_ghost(g);
        break;
      }
    }
  }
  last_step_ = Fm3RaceStepOutput{};
  return race_.start(line_provider, config);
}

Fm3RaceStepOutput Fm3MotorsportSession::step(double dt_seconds, std::span<drive::Vehicle* const> vehicles,
                                             std::span<drive::ConsumablesState> consumables) {
  last_step_ = race_.step(dt_seconds, vehicles, consumables, &active_tuning_);
  if (!vehicles.empty() && vehicles[0] && dt_seconds > 0.0) {
    const double spd = std::fabs(vehicles[0]->speed());
    career_save_.stats.total_distance_m += spd * dt_seconds;
    if (spd > career_save_.stats.top_speed_ms) career_save_.stats.top_speed_ms = spd;
  }
  return last_step_;
}

Fm3RaceAwardResult Fm3MotorsportSession::complete_current_race(int64_t event_id, int64_t car_id, int64_t make_id,
                                                               int finish_place_override, int clean_lap_override) {
  const int finish_place = (finish_place_override > 0)
                               ? finish_place_override
                               : static_cast<int>(std::max<uint32_t>(1u, last_step_.player_position));
  const Fm3EventDef* ev = catalog_.find_event(event_id);
  const Fm3EventScoring* scoring = ev ? catalog_.find_scoring(ev->scoring_id) : catalog_.find_scoring(0);

  Fm3RacePayoutInput payout_in;
  payout_in.event_cash_prize = ev ? ev->cash_prize : 2500;
  payout_in.scoring_share = scoring ? scoring->cash_share_for_place(finish_place) : 1.0;
  payout_in.winnings_scalar = 1.0;
  if (ev) {
    const auto races = catalog_.races_for_event(ev->id);
    if (!races.empty()) payout_in.winnings_scalar = races.front()->winnings_scalar;
  }
  payout_in.difficulty = progression_.difficulty();
  if (const auto* cp = progression_.car_progress(car_id)) {
    payout_in.car_level = cp->level;
  }
  payout_in.clean_lap = (clean_lap_override >= 0) ? (clean_lap_override != 0) : !last_step_.player_dirty_lap;
  payout_in.finish_place = finish_place;

  // Handle active Championship Cup progression and Series Prize.
  if (season_.state().active_championship && season_.state().active_championship_event_id == event_id) {
    const auto champ_out = season_.record_championship_race(finish_place);
    if (champ_out.championship_finished) {
      payout_in.championship_series_prize = champ_out.series_prize_awarded;
      event_list_.record_event_result(event_id, champ_out.overall_standing, ev ? ev->number_of_races : 1,
                                      ev ? ev->number_of_races : 1);
    }
  } else if (event_id > 0) {
    event_list_.record_event_result(event_id, finish_place, 1, ev ? ev->number_of_races : 1);
    season_.mark_event_completed(event_id);
  }

  // Update career counters.
  career_save_.stats.num_races += 1;
  if (finish_place == 1) career_save_.stats.num_victories += 1;
  if (finish_place <= 3) career_save_.stats.num_podiums += 1;

  // Capture any newly recorded best ghost from Time Trial / Hot Lap.
  if (race_.best_ghost().valid()) {
    bool replaced = false;
    for (auto& g : career_save_.ghosts) {
      if (g.track_id == race_.best_ghost().track_id) {
        g = race_.best_ghost();
        replaced = true;
        break;
      }
    }
    if (!replaced) career_save_.ghosts.push_back(race_.best_ghost());
  }

  Fm3RaceAwardResult award = progression_.apply_race_completion(payout_in, car_id, make_id, catalog_);
  for (const auto& prize : award.prize_cars) {
    if (prize.car_id <= 0) continue;
    const Fm3CarSpec* spec = catalog_.find_car(prize.car_id);
    const double raw_pi = (spec && spec->raw_pi > 0.0) ? spec->raw_pi : 0.45;
    const int cls = spec ? spec->class_id : 3;
    (void)ensure_car_owned(prize.car_id, raw_pi, cls, /*is_prize=*/true, /*select_it=*/false);
  }
  return award;
}

Fm3BenchmarkStats Fm3MotorsportSession::evaluate_vehicle_benchmarks(const drive::CarParams& params,
                                                                    const cars::CarPhysics* phys) const {
  const cars::CarPhysics empty_phys{};
  const auto bands = catalog_.to_garage_class_bands();
  return compute_fm3_benchmarks(params, phys ? *phys : empty_phys, pi_config_, bands,
                                perf_model_.valid() ? &perf_model_ : nullptr);
}

bool Fm3MotorsportSession::owns_car(int64_t car_id) const {
  if (car_id <= 0) return false;
  for (const auto& c : career_save_.garage.cars) {
    if (c.car_id == car_id) return true;
  }
  for (int64_t pid : progression_.awarded_prize_cars()) {
    if (pid == car_id) return true;
  }
  return false;
}

bool Fm3MotorsportSession::ensure_car_owned(int64_t car_id, double raw_pi, int class_id, bool is_prize,
                                            bool select_it) {
  if (car_id <= 0) return false;
  for (const auto& c : career_save_.garage.cars) {
    if (c.car_id == car_id) {
      if (select_it) career_save_.garage.selected = c.id;
      return false;
    }
  }
  int64_t new_id = 0;
  const std::map<std::string, int64_t> empty_stock;
  if (!garage::award_prize_car(career_save_.garage, car_id, std::clamp(raw_pi, 0.05, 1.0), std::max(0, class_id), 0,
                               empty_stock, &new_id, select_it)) {
    return false;
  }
  if (!is_prize) {
    if (auto* gcar = career_save_.garage.find(new_id)) gcar->is_prize = false;
  }
  return true;
}

bool Fm3MotorsportSession::save(std::string* err) {
  if (state_root_.empty()) {
    if (err) *err = "Fm3MotorsportSession state_root is empty";
    return false;
  }
  career_save_.capture_from(season_, event_list_, progression_);
  return save_fm3_career(state_root_, career_save_, err);
}

std::string Fm3MotorsportSession::hud_summary() const {
  std::ostringstream os;
  os.imbue(std::locale::classic());
  os << "FM3 | Yr " << season_.state().year << " Wk " << (season_.state().week + 1) << " ("
     << Fm3SeasonPlayDirector::season_class_name(season_.state().year) << ")";
  os << " | Lv " << progression_.driver_level() << " | " << progression_.credits() << " CR";
  if (race_.active()) {
    os << " | " << to_string(race_.config().mode);
    if (race_.config().mode == Fm3RaceMode::kDrag) {
      os << " [" << to_string(last_step_.drag_light) << "]";
    } else if (race_.config().mode == Fm3RaceMode::kDrift) {
      os << " | Drift " << static_cast<int64_t>(std::llround(last_step_.player_drift_total));
    } else {
      os << " | P" << last_step_.player_position << "/" << race_.config().grid_size << " L" << last_step_.player_lap
         << "/" << race_.config().total_laps;
      if (last_step_.player_dirty_lap) os << " [!]";
    }
  }
  return os.str();
}

}  // namespace shift::games::fm3
