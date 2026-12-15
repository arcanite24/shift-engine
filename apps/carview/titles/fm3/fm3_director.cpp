#include "titles/fm3/fm3_director.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>

#include "runtime/game_session.h"
#include "shift/catalog/pi_bands.h"
#include "shift/core/string_utils.h"
#include "shift/ui/ui_runtime.h"
#include "ui.h"

namespace carview {

namespace fs = std::filesystem;
namespace fm3 = shift::games::fm3;
using shift::core::iequals_ascii;
using shift::core::upper_ascii;

namespace {

fm3::Fm3RaceMode resolve_fm3_race_mode(std::string_view mode_lo) {
  if (mode_lo == "drag") return fm3::Fm3RaceMode::kDrag;
  if (mode_lo == "drift") return fm3::Fm3RaceMode::kDrift;
  if (mode_lo == "timetrial" || mode_lo == "hotlap") return fm3::Fm3RaceMode::kTimeTrial;
  if (mode_lo == "p2p" || mode_lo == "pointtopoint") return fm3::Fm3RaceMode::kPointToPoint;
  if (mode_lo == "multiclass") return fm3::Fm3RaceMode::kMultiClass;
  if (mode_lo == "freeplay") return fm3::Fm3RaceMode::kFreePlay;
  return fm3::Fm3RaceMode::kCircuitRace;
}

int64_t parse_fm3_event_id(std::string_view id) {
  constexpr std::string_view kPrefix = "fm3_ev_";
  if (id.size() <= kPrefix.size() || id.compare(0, kPrefix.size(), kPrefix) != 0) return 0;
  char* endp = nullptr;
  const long long v = std::strtoll(std::string(id.substr(kPrefix.size())).c_str(), &endp, 10);
  return (endp && *endp == '\0' && v > 0) ? static_cast<int64_t>(v) : 0;
}

std::string format_ribbon_suffix(int32_t ribbon_index) {
  char buf[24];
  std::snprintf(buf, sizeof(buf), "ribbon_%02d", std::max(0, int(ribbon_index)));
  return buf;
}

std::string resolve_requested_world_spec(const GameSession& s) {
  if (s.cfg->world_dir.empty()) return {};
  const auto parts = fm3::Fm3GameModule::parse_track_ribbon_spec(s.cfg->world_dir.generic_string());
  if (!parts.second.empty()) {
    const std::string parent_leaf = fs::path(parts.first).filename().string();
    if (!parent_leaf.empty()) return parent_leaf + "/" + parts.second;
  }
  const std::string leaf = s.cfg->world_dir.filename().string();
  return leaf.empty() ? s.cfg->world_dir.string() : leaf;
}

fm3::Fm3DifficultyConfig map_assists_to_fm3(const DrivingAssistsConfig& cfg) {
  fm3::Fm3DifficultyConfig out{};
  out.autobrake = cfg.autobrake;
  out.abs = cfg.abs;
  out.stm = cfg.stm;
  out.tcs = cfg.tcs;
  out.steering = (cfg.steering_mode == SteeringAssistMode::kAssisted) ? fm3::Fm3SteeringAssist::kAssisted
                                                                      : fm3::Fm3SteeringAssist::kNormal;
  out.shifting = (cfg.shifting_mode == ShiftingMode::kManualWithClutch)
                     ? fm3::Fm3ShiftingMode::kManualWithClutch
                     : (cfg.shifting_mode == ShiftingMode::kManual ? fm3::Fm3ShiftingMode::kManual
                                                                   : fm3::Fm3ShiftingMode::kAutomatic);
  out.suggested_line =
      (cfg.suggested_line == SuggestedLineMode::kOff)
          ? fm3::Fm3SuggestedLine::kOff
          : (cfg.suggested_line == SuggestedLineMode::kBrakingOnly ? fm3::Fm3SuggestedLine::kBrakingOnly
                                                                   : fm3::Fm3SuggestedLine::kFull);
  out.damage =
      (cfg.damage_mode == DamageMode::kSimulation) ? fm3::Fm3DamageMode::kSimulation : fm3::Fm3DamageMode::kCosmetic;
  out.ai_difficulty = (cfg.ai_difficulty >= 5)
                          ? fm3::Fm3AiDifficulty::kHard
                          : (cfg.ai_difficulty >= 2 ? fm3::Fm3AiDifficulty::kMedium : fm3::Fm3AiDifficulty::kEasy);
  return out;
}

void populate_drag_overlay(const GameSession& s, const fm3::Fm3MotorsportRaceSession& race, HudModeOverlay& ov) {
  if (race.drag_results().empty()) return;
  const auto& dr = race.drag_results()[0];
  const double target_m = fm3::drag_distance_meters(race.config().drag_distance);
  const char* dist_lbl = fm3::to_string(race.config().drag_distance);
  char title[96], detail[160];
  if (dr.red_light_dq) {
    std::snprintf(title, sizeof(title), "DRAG (%s) - RED LIGHT FOUL (DQ)", dist_lbl);
    std::snprintf(detail, sizeof(detail), "JUMPED THE TREE BEFORE GREEN - RESTART TO RE-STAGE");
    ov.banner_accent = ui::rgba(232, 46, 42, 255);
  } else if (dr.finished) {
    const double trap = s.live_metric_units ? (dr.trap_speed_ms * 3.6) : dr.trap_speed_mph;
    std::snprintf(title, sizeof(title), "DRAG (%s) FINISH - ET %.3fs", dist_lbl, dr.elapsed_time_s);
    std::snprintf(detail, sizeof(detail), "RT %.3fs | TRAP %.1f %s", dr.reaction_time_s, trap,
                  s.live_metric_units ? "KM/H" : "MPH");
    ov.banner_accent = ui::rgba(62, 212, 112, 255);
  } else {
    std::snprintf(title, sizeof(title), "DRAG (%s) - %s", dist_lbl,
                  upper_ascii(fm3::to_string(dr.light_state)).c_str());
    std::snprintf(detail, sizeof(detail), "DIST %.0f/%.0f M | RT %.3fs | ET %.2fs", dr.distance_m, target_m,
                  dr.reaction_time_s, dr.elapsed_time_s);
    const bool is_amber = dr.light_state == fm3::Fm3DragLightState::kAmber1 ||
                          dr.light_state == fm3::Fm3DragLightState::kAmber2 ||
                          dr.light_state == fm3::Fm3DragLightState::kAmber3;
    ov.banner_accent = (dr.light_state == fm3::Fm3DragLightState::kGreen)
                           ? ui::rgba(62, 212, 112, 255)
                           : (is_amber ? ui::rgba(248, 184, 42, 255) : ui::rgba(148, 172, 206, 255));
  }
  ov.show_banner = true;
  ov.banner_title = title;
  ov.banner_detail = detail;
  ov.banner_progress = (target_m > 1.0) ? std::clamp(static_cast<float>(dr.distance_m / target_m), 0.0f, 1.0f) : -1.0f;
}

void populate_drift_overlay(const fm3::Fm3MotorsportRaceSession& race, HudModeOverlay& ov) {
  if (race.drift_states().empty()) return;
  const auto& ds = race.drift_states()[0];
  char title[96], detail[160];
  if (ds.last_combo_cancelled) {
    std::snprintf(title, sizeof(title), "DRIFT - COMBO LOST (%lld PTS)",
                  static_cast<long long>(std::llround(ds.banked_points)));
    ov.banner_accent = ui::rgba(232, 56, 48, 255);
  } else {
    std::snprintf(title, sizeof(title), "DRIFT - %lld PTS", static_cast<long long>(std::llround(ds.total_points())));
    ov.banner_accent = (ds.current_combo_points > 1.0) ? ui::rgba(250, 172, 36, 255) : ui::rgba(220, 44, 40, 255);
  }
  std::snprintf(detail, sizeof(detail), "BANKED %lld | COMBO +%lld (%.1fX) | SLIP %.0f DEG",
                static_cast<long long>(std::llround(ds.banked_points)),
                static_cast<long long>(std::llround(ds.current_combo_points)), ds.current_multiplier,
                ds.current_slip_deg);
  ov.show_banner = true;
  ov.banner_title = title;
  ov.banner_detail = detail;
  ov.banner_progress = std::clamp(static_cast<float>((ds.current_multiplier - 1.0) / 4.0), 0.0f, 1.0f);
}

void populate_multiclass_overlay(const fm3::Fm3MotorsportSession& session, HudModeOverlay& ov) {
  const auto& standings = session.race().class_standings();
  if (standings.empty()) return;
  const fm3::Fm3ClassStanding* player = nullptr;
  std::set<int> distinct_classes;
  for (const auto& cs : standings) {
    distinct_classes.insert(cs.class_id);
    if (cs.car_index == 0) player = &cs;
  }
  if (!player) return;
  const auto same_cls = session.race().standings_for_class(player->class_id);
  const std::string cls_name = fm3::fm3_class_name(player->class_id, session.catalog().to_garage_class_bands());
  char title[96], detail[160];
  std::snprintf(title, sizeof(title), "MULTICLASS - CLASS %s P%u/%zu", cls_name.c_str(), player->class_position,
                std::max<size_t>(1u, same_cls.size()));
  std::snprintf(detail, sizeof(detail), "OVERALL P%u/%zu | %zu ACTIVE CLASSES ON TRACK", player->overall_position,
                standings.size(), distinct_classes.size());
  ov.show_banner = true;
  ov.banner_top_right = true;
  ov.banner_title = title;
  ov.banner_detail = detail;
  ov.banner_accent = ui::rgba(220, 44, 40, 255);
}

void populate_timetrial_overlay(const fm3::Fm3MotorsportRaceSession& race, HudModeOverlay& ov) {
  const auto& tt = race.time_trial();
  char title[96], detail[160];
  std::snprintf(title, sizeof(title), "TIME TRIAL - %s LAP (S%u)", tt.current_lap_dirty ? "DIRTY [!]" : "CLEAN",
                tt.current_sector + 1u);
  if (tt.best_clean_lap_s > 0.0) {
    std::snprintf(detail, sizeof(detail), "BEST CLEAN %.2fs | CLEAN LAPS: %u | GHOST: %s", tt.best_clean_lap_s,
                  tt.certified_clean_laps, race.best_ghost().valid() ? "ACTIVE" : "RECORDING");
  } else {
    std::snprintf(detail, sizeof(detail), "SET A CERTIFIED CLEAN LAP TO SAVE GHOST");
  }
  ov.show_banner = true;
  ov.banner_top_right = true;
  ov.banner_title = title;
  ov.banner_detail = detail;
  ov.banner_accent = tt.current_lap_dirty ? ui::rgba(232, 92, 42, 255) : ui::rgba(76, 188, 248, 255);
}

}  // namespace

TitleSessionCaps Fm3SessionDirector::caps() const {
  TitleSessionCaps c{};
  c.badge = "FM3";
  c.hud_accent_rgba = ui::rgba(220, 44, 40, 255);
  c.default_showroom_room = "UITrack";
  c.supports_tuning = true;
  c.load_disc_surface_xml = true;
  c.max_distinct_rivals = 7u;
  return c;
}

bool Fm3SessionDirector::mount_and_open_catalog(GameSession& s, int& out_exit_code) {
  if (s.game_root.empty()) {
    if (const char* env_root = std::getenv("SHIFT_FM3_ROOT"); env_root && *env_root) s.game_root = env_root;
  }
  if (s.game_root.empty()) {
    std::fprintf(stderr, "carview: --game %s requires --game-dir <disc-dir-or-iso>\n", s.game_id.c_str());
    out_exit_code = 2;
    return false;
  }
  fs::path disc2_root = s.cfg->disc2_path;
  if (disc2_root.empty()) {
    if (const char* env_d2 = std::getenv("SHIFT_FM3_DISC2"); env_d2 && *env_d2) disc2_root = env_d2;
  }
  const fs::path* d2_ptr = disc2_root.empty() ? nullptr : &disc2_root;
  std::string err;
  if (!fm3_mod_.mount_content(s.vfs, s.game_root, d2_ptr, &s.cfg->resolved_state_paths.root, &err)) {
    std::fprintf(stderr, "carview(fm3): mount failed: %s\n", err.c_str());
    out_exit_code = 1;
    return false;
  }
  if (d2_ptr) std::printf("[FM3] disc2: mounted STFS overlay (%s)\n", disc2_root.filename().string().c_str());
  auto sql_cat = fm3_mod_.open_catalog(s.vfs, &err);
  if (!sql_cat) {
    std::fprintf(stderr, "carview(fm3): catalog load failed: %s\n", err.c_str());
    out_exit_code = 1;
    return false;
  }
  s.catalog = std::move(sql_cat);
  return true;
}

std::string Fm3SessionDirector::resolve_ribbon(const GameSession& s, std::string_view track_name,
                                               std::string_view req_ribbon) const {
  const auto ribbons = fm3_mod_.discover_track_ribbons(s.vfs, track_name, s.catalog.get());
  std::string chosen = ribbons.empty() ? std::string("ribbon_00") : ribbons.front();
  if (!req_ribbon.empty()) {
    for (const auto& r : ribbons) {
      if (iequals_ascii(r, req_ribbon)) return r;
    }
  }
  return chosen;
}

bool Fm3SessionDirector::open_world_backend(GameSession& s, int& out_exit_code) {
  const std::string req_spec = resolve_requested_world_spec(s);
  auto [track_name, req_ribbon] = fm3::Fm3GameModule::parse_track_ribbon_spec(
      s.showroom_mode ? s.showroom_room : (req_spec.empty() ? s.default_world : req_spec));
  if (!s.showroom_mode) {
    const auto avail_tracks = fm3_mod_.discover_tracks(s.vfs, s.catalog.get());
    bool found = false;
    for (const auto& t : avail_tracks) {
      if (iequals_ascii(t, track_name)) {
        track_name = t;
        found = true;
        break;
      }
    }
    if (!found && !avail_tracks.empty()) track_name = avail_tracks.front();
    active_track_name_ = track_name;
    active_ribbon_name_ = resolve_ribbon(s, track_name, req_ribbon);
  } else {
    active_track_name_ = track_name;
    active_ribbon_name_ = "ribbon_00";
  }

  const auto manifest = s.showroom_mode ? fm3_mod_.showroom_manifest(track_name)
                                        : fm3_mod_.circuit_manifest(active_track_name_, active_ribbon_name_);
  std::string err;
  if (!s.open_circuit_track(manifest, active_track_name_, /*allow_collision_fallback=*/false, err)) {
    std::fprintf(stderr, "carview(fm3): track '%s/%s' load failed: %s\n", active_track_name_.c_str(),
                 active_ribbon_name_.c_str(), err.c_str());
    out_exit_code = 1;
    return false;
  }
  return true;
}

std::vector<std::string> Fm3SessionDirector::discover_hot_swap_tracks(const GameSession& s) const {
  std::vector<std::string> out;
  for (const auto& trk : fm3_mod_.discover_tracks(s.vfs, s.catalog.get())) {
    const auto ribbons = fm3_mod_.discover_track_ribbons(s.vfs, trk, s.catalog.get());
    if (ribbons.empty()) {
      out.push_back(trk);
      continue;
    }
    for (size_t i = 0; i < ribbons.size(); ++i) {
      out.push_back((i == 0 && iequals_ascii(ribbons[i], "ribbon_00")) ? trk : (trk + "/" + ribbons[i]));
    }
  }
  return out;
}

void Fm3SessionDirector::ensure_session_initialized(GameSession& s) {
  if (fm3_session_) return;
  fm3_session_ = std::make_unique<fm3::Fm3MotorsportSession>();
  std::string serr;
  if (!fm3_session_->init(s.vfs, s.base_state_root, &serr)) {
    std::fprintf(stderr, "[FM3] session init warning: %s\n", serr.c_str());
    fm3_session_.reset();
    return;
  }
  if (fm3_session_->career_save().garage.cars.empty() && s.catalog) {
    if (const auto* cc = s.catalog->find_car_by_media(s.car_stats.media_name)) {
      const auto& bands = shift::catalog::default_pi_class_bands_for_game("fm3");
      const double raw_pi =
          cc->performance_index >= 100 ? shift::catalog::shown_pi_to_raw_pi(cc->performance_index, bands) : 0.45;
      (void)fm3_session_->ensure_car_owned(cc->id, raw_pi, cc->class_id, /*is_prize=*/false, /*select_it=*/true);
      fm3_session_->mutable_progression().set_initial_car_id(cc->id);
    }
  }
}

void Fm3SessionDirector::evaluate_active_vehicle_pi(GameSession& s, bool log_summary) {
  if (!fm3_session_) return;
  last_benchmarks_ = fm3_session_->evaluate_vehicle_benchmarks(s.sys.base_params);
  has_benchmarks_ = true;
  if (log_summary) {
    std::printf("[FM3] pi-eval: %s class=%s PI=%d mlp=%.3f (vfs_mlp=%d) 0-60=%.2fs 1/4mi=%.2fs@%.1fmph\n",
                s.car_stats.media_name.c_str(), last_benchmarks_.class_label.c_str(), last_benchmarks_.pi.shown_pi,
                last_benchmarks_.mlp_perf_score, fm3_session_->has_vfs_perf_model() ? 1 : 0,
                last_benchmarks_.time_0_60_s, last_benchmarks_.quarter_mile_s, last_benchmarks_.quarter_mile_trap_mph);
  }
}

void Fm3SessionDirector::start_active_race_mode(GameSession& s, uint32_t target_laps) {
  if (s.showroom_mode || !fm3_session_ || !s.sys.mlp_provider) return;
  const fm3::Fm3RaceMode fm3_mode = resolve_fm3_race_mode(s.mode_lo);
  fm3::Fm3RaceConfig rcfg{};
  rcfg.track_name = active_track_name_.empty() ? s.track_label : active_track_name_;
  rcfg.ribbon_name = active_ribbon_name_.empty() ? std::string("ribbon_00") : active_ribbon_name_;
  rcfg.total_laps = std::max<uint32_t>(1u, target_laps);
  rcfg.grid_size = std::max<size_t>(1u, s.total_cars);
  rcfg.ai_difficulty = fm3_session_->progression().difficulty().ai_difficulty;
  if (s.catalog) {
    if (const auto* cc = s.catalog->find_car_by_media(s.car_stats.media_name)) rcfg.player_car_id = cc->id;
    if (fm3_mode == fm3::Fm3RaceMode::kMultiClass) {
      rcfg.car_classes.reserve(s.total_cars);
      for (size_t i = 0; i < s.total_cars; ++i) {
        int cls = (i < s.sys.grid_class_tiers.size()) ? s.sys.grid_class_tiers[i] : ((i % 2 == 0) ? 7 : 5);
        if (i < s.car_media_names.size()) {
          if (const auto* rc = s.catalog->find_car_by_media(s.car_media_names[i]); rc && rc->class_id >= 0) {
            cls = rc->class_id;
          }
        }
        rcfg.car_classes.push_back(cls);
      }
    }
  }
  (void)fm3_session_->start_mode(fm3_mode, *s.sys.mlp_provider, rcfg);
}

void Fm3SessionDirector::on_base_vehicle_params_ready(GameSession& s) {
  ensure_session_initialized(s);
  evaluate_active_vehicle_pi(s, /*log_summary=*/true);
}

void Fm3SessionDirector::on_world_and_grid_ready(GameSession& s) {
  ensure_session_initialized(s);
  if (!fm3_session_) return;
  fm3_session_->mutable_progression().mutable_difficulty() = map_assists_to_fm3(s.sys.assists_cfg);
  if (!s.showroom_mode) {
    start_active_race_mode(s, 3u);
    std::printf("[%s] career: %s (events=%zu, calendar_days=%zu, garage=%zu)\n", s.badge.c_str(),
                fm3_session_->hud_summary().c_str(), fm3_session_->catalog().events().size(),
                fm3_session_->calendar().days.size(), fm3_session_->career_save().garage.cars.size());
  }
}

void Fm3SessionDirector::get_initial_shell_progression(const GameSession& /*s*/, uint64_t& start_cr, uint32_t& start_lv,
                                                       uint64_t& start_xp) const {
  if (!fm3_session_) return;
  start_cr = std::max<uint64_t>(start_cr, uint64_t(std::max<int64_t>(0, fm3_session_->progression().credits())));
  start_lv = std::max<uint32_t>(1u, uint32_t(std::max(1, fm3_session_->progression().driver_level())));
  start_xp = uint64_t(std::max<int64_t>(0, fm3_session_->progression().driver_xp()));
}

bool Fm3SessionDirector::is_car_owned_in_garage(int64_t car_id) const {
  return fm3_session_ ? fm3_session_->owns_car(car_id) : false;
}

fm3::Fm3CarSpec Fm3SessionDirector::build_active_car_spec(const GameSession& s) const {
  fm3::Fm3CarSpec spec{};
  if (s.catalog) {
    if (const auto* cc = s.catalog->find_car_by_media(s.car_stats.media_name)) {
      if (fm3_session_) {
        if (const auto* cat_spec = fm3_session_->catalog().find_car(cc->id)) spec = *cat_spec;
      }
      if (spec.id <= 0) {
        spec.id = cc->id;
        spec.make_id = cc->make_id;
        spec.year = static_cast<uint32_t>(std::max(1950, cc->year));
        spec.class_id = std::max(0, cc->class_id);
        spec.shown_pi = cc->performance_index > 0 ? cc->performance_index : 400;
        spec.media_name = cc->media_name;
        spec.display_name = cc->display_name;
      }
    }
  }
  if (has_benchmarks_ && last_benchmarks_.pi.shown_pi >= 100) {
    spec.shown_pi = last_benchmarks_.pi.shown_pi;
    spec.class_id = last_benchmarks_.pi.class_id;
    spec.raw_pi = last_benchmarks_.pi.raw_pi;
  }
  return spec;
}

std::string Fm3SessionDirector::resolve_track_target(const GameSession& s, int64_t track_id, int32_t ribbon_index,
                                                     const std::vector<std::string>& avail_tracks,
                                                     size_t fallback_idx) const {
  std::string track_media;
  int32_t resolved_ribbon = ribbon_index;
  if (s.catalog && track_id > 0) {
    if (const auto* trk = s.catalog->find_track(track_id)) {
      track_media = trk->media_name.empty() ? trk->short_name : trk->media_name;
      if (resolved_ribbon <= 0 && trk->ribbon_index > 0) resolved_ribbon = trk->ribbon_index;
    }
  }
  if (!avail_tracks.empty()) {
    bool mounted = false;
    for (const auto& t : avail_tracks) {
      if (!track_media.empty() && iequals_ascii(t, track_media)) {
        track_media = t;
        mounted = true;
        break;
      }
    }
    if (!mounted) track_media = avail_tracks[fallback_idx % avail_tracks.size()];
  } else if (track_media.empty()) {
    track_media = active_track_name_.empty() ? s.default_world : active_track_name_;
  }
  const std::string chosen = resolve_ribbon(s, track_media, format_ribbon_suffix(resolved_ribbon));
  return iequals_ascii(chosen, "ribbon_00") ? track_media : (track_media + "/" + chosen);
}

ShellEventEntry Fm3SessionDirector::make_shell_event_entry(const GameSession& s, const fm3::Fm3EventDef& ev,
                                                           bool from_calendar,
                                                           const std::vector<std::string>& avail_tracks,
                                                           const std::vector<garage::ClassBand>& bands,
                                                           size_t fallback_idx) const {
  const auto races = fm3_session_->catalog().races_for_event(ev.id);
  const fm3::Fm3RaceDef* first_race = races.empty() ? nullptr : races.front();
  const std::string target = resolve_track_target(
      s, first_race ? first_race->track_id : 0, first_race ? first_race->ribbon_index : 0, avail_tracks, fallback_idx);
  const auto [trk_stem, rib_stem] = fm3::Fm3GameModule::parse_track_ribbon_spec(target);
  const std::string trk_lbl = s.resolve_track_label(trk_stem, trk_stem);
  const uint32_t laps = first_race ? uint32_t(std::max<int32_t>(1, first_race->laps)) : 3u;
  const std::string cls_lbl =
      (ev.target_class >= 0) ? ("Class " + fm3::fm3_class_name(ev.target_class, bands)) : std::string("Open");
  const fm3::Fm3Trophy trophy = fm3_session_->event_list().trophy_for(ev.id);
  const std::string base_title = s.resolve_localized_text(ev.name, ev.name);

  ShellEventEntry se{};
  se.id = "fm3_ev_" + std::to_string(ev.id);
  se.title =
      from_calendar
          ? ((ev.is_championship ? std::string("[CHAMPIONSHIP] ")
                                 : ("[SEASON WK " + std::to_string(fm3_session_->season().state().week + 1) + "] ")) +
             base_title)
          : base_title;
  se.subtitle = trk_lbl + (rib_stem.empty() ? std::string{} : (" (" + rib_stem + ")")) + " - " + std::to_string(laps) +
                " Laps - " + cls_lbl;
  if (trophy != fm3::Fm3Trophy::kNone) {
    se.subtitle += std::string(" [") + upper_ascii(fm3::to_string(trophy)) + "]";
  }
  se.world_or_hub = target;
  se.laps = laps;
  se.reward_cr = uint64_t(std::max<int64_t>(1500, ev.cash_prize));
  se.reward_xp = uint32_t(std::max<int64_t>(500, ev.cash_prize / 6));
  se.completed = (trophy != fm3::Fm3Trophy::kNone);
  return se;
}

std::vector<ShellEventEntry> Fm3SessionDirector::build_initial_shell_events(const GameSession& s) const {
  std::vector<ShellEventEntry> out;
  const auto avail_tracks = fm3_mod_.discover_tracks(s.vfs, s.catalog.get());
  if (fm3_session_) {
    const auto active_car = build_active_car_spec(s);
    const int drv_lv = fm3_session_->progression().driver_level();
    const auto bands = fm3_session_->catalog().to_garage_class_bands();
    std::set<int64_t> seen_ids;
    for (const auto* ev : fm3_session_->season().generate_weekly_choices(active_car, drv_lv, 3u)) {
      if (ev && seen_ids.insert(ev->id).second) {
        out.push_back(make_shell_event_entry(s, *ev, true, avail_tracks, bands, out.size()));
      }
    }
    for (const auto* ev : fm3_session_->event_list().unlocked_events(drv_lv)) {
      if (out.size() >= 12u) break;
      if (ev && seen_ids.insert(ev->id).second) {
        out.push_back(make_shell_event_entry(s, *ev, false, avail_tracks, bands, out.size()));
      }
    }
  }
  if (out.empty()) {
    const auto hot_tracks = discover_hot_swap_tracks(s);
    for (size_t i = 0; i < hot_tracks.size() && out.size() < 8u; ++i) {
      const auto [trk_stem, rib_stem] = fm3::Fm3GameModule::parse_track_ribbon_spec(hot_tracks[i]);
      const std::string trk_lbl = s.resolve_track_label(trk_stem, trk_stem);
      out.push_back({"fm3_trk_" + std::to_string(i),
                     trk_lbl + (rib_stem.empty() ? std::string(" Circuit") : (" " + rib_stem)),
                     trk_lbl + " - 3 Laps - Free Play", hot_tracks[i], 3u, 12000u, 1200u, false});
    }
  }
  return out;
}

void Fm3SessionDirector::on_shell_ready(GameSession& s) {
  if (!fm3_session_ || !s.catalog) return;
  const auto& bands = shift::catalog::default_pi_class_bands_for_game("fm3");
  for (const auto& gcar : fm3_session_->career_save().garage.cars) {
    const auto* cc = s.catalog->find_car(gcar.car_id);
    if (!cc || cc->media_name.empty()) continue;
    CarFittedUpgrades fitted{};
    (void)extract_garage_shell_upgrades(gcar, fitted);
    const int shown_pi =
        gcar.performance_index > 0.01 ? shift::catalog::raw_pi_to_shown_pi(gcar.performance_index, bands) : 0;
    s.sys.game_shell.apply_car_saved_state(cc->media_name, fitted, shown_pi, /*owned=*/true);
  }
}

void Fm3SessionDirector::sync_shell_garage_to_session(GameSession& s) {
  if (!fm3_session_ || !s.catalog) return;
  const auto& bands = shift::catalog::default_pi_class_bands_for_game("fm3");
  auto& g = fm3_session_->mutable_career_save().garage;
  const size_t n = s.sys.game_shell.catalog_car_count();
  for (size_t i = 0; i < n; ++i) {
    const ShellCarEntry* ce = s.sys.game_shell.catalog_car(i);
    if (!ce || !ce->owned || ce->ordinal <= 0) continue;
    const double raw_pi = shift::catalog::shown_pi_to_raw_pi(std::max(100, ce->current_pi), bands);
    const int cls_id = shift::catalog::class_id_for_shown_pi(std::max(100, ce->current_pi), bands);
    const bool is_active = iequals_ascii(ce->media_name, s.car_stats.media_name);
    (void)fm3_session_->ensure_car_owned(ce->ordinal, raw_pi, cls_id, /*is_prize=*/false, is_active);
    for (auto& gcar : g.cars) {
      if (gcar.car_id != ce->ordinal) continue;
      store_garage_shell_upgrades(s.sys.game_shell.fitted_upgrades_for_car(i), ce->current_pi, "fm3", gcar);
      if (is_active)
        gcar.tune = fm3::Fm3TuningStore::to_car_tune(s.sys.tuning, fm3_session_->catalog().tuning_options());
      break;
    }
  }
}

void Fm3SessionDirector::on_after_car_swap(GameSession& s, std::string_view /*media_name*/) {
  if (!fm3_session_) return;
  sync_shell_garage_to_session(s);
  evaluate_active_vehicle_pi(s, /*log_summary=*/true);
  s.sys.game_shell.set_events(build_initial_shell_events(s));
}

bool Fm3SessionDirector::reload_world_or_hub(GameSession& s, std::string_view target_name, uint32_t target_laps,
                                             bool& out_success) {
  auto [track_name, req_ribbon] = fm3::Fm3GameModule::parse_track_ribbon_spec(target_name);
  const std::string chosen_ribbon = resolve_ribbon(s, track_name, req_ribbon);
  const auto manifest = fm3_mod_.circuit_manifest(track_name, chosen_ribbon);
  const std::string display_target =
      iequals_ascii(chosen_ribbon, "ribbon_00") ? track_name : (track_name + "/" + chosen_ribbon);
  out_success = s.reload_circuit_track(manifest, display_target, target_laps, /*allow_collision_fallback=*/false);
  if (out_success) {
    active_track_name_ = track_name;
    active_ribbon_name_ = chosen_ribbon;
    start_active_race_mode(s, target_laps);
  }
  return true;
}

void Fm3SessionDirector::sync_assists(GameSession& s) {
  if (!fm3_session_) return;
  fm3_session_->mutable_progression().mutable_difficulty() = map_assists_to_fm3(s.sys.assists_cfg);
}

void Fm3SessionDirector::post_step_field(GameSession& s, bool /*interactive_player*/, const drive::Input& /*player_in*/,
                                         float dt_sec, const std::vector<drive::CarContactEvent>& /*car_contacts*/) {
  if (!fm3_session_ || !s.sys.mlp_provider) return;
  std::vector<drive::Vehicle*> mut_ptrs;
  mut_ptrs.reserve(s.sys.vehicles.size());
  for (auto& v : s.sys.vehicles) mut_ptrs.push_back(v.get());
  (void)fm3_session_->step(double(dt_sec), mut_ptrs, s.sys.consumables);
}

void Fm3SessionDirector::handle_shell_result(GameSession& s, const ShellStepResult& sres) {
  if (!fm3_session_) return;
  if (const auto* ev = s.sys.game_shell.selected_event()) {
    if (const int64_t parsed_id = parse_fm3_event_id(ev->id); parsed_id > 0) active_event_id_ = parsed_id;
  }
  if ((sres.start_race || sres.restart_race) && !s.showroom_mode) {
    if (active_event_id_ > 0) {
      if (const auto* ev_def = fm3_session_->catalog().find_event(active_event_id_);
          ev_def && ev_def->is_championship && !fm3_session_->season().state().active_championship) {
        (void)fm3_session_->mutable_season().start_championship(active_event_id_, int(s.total_cars));
      }
    }
    const auto* ev = s.sys.game_shell.selected_event();
    start_active_race_mode(s, ev ? ev->laps : 3u);
  }
}

std::string Fm3SessionDirector::build_career_status(const GameSession& /*s*/) const {
  if (!fm3_session_) return {};
  std::string out = fm3_session_->hud_summary();
  if (has_benchmarks_) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), " | %s %d", last_benchmarks_.class_label.c_str(), last_benchmarks_.pi.shown_pi);
    out += buf;
  }
  return out;
}

void Fm3SessionDirector::get_ui_progression(const GameSession& /*s*/, int64_t& credits, int64_t& xp, int& level) const {
  if (!fm3_session_) return;
  credits = fm3_session_->progression().credits();
  xp = fm3_session_->progression().driver_xp();
  level = fm3_session_->progression().driver_level();
}

void Fm3SessionDirector::augment_ui_view_model(const GameSession& /*s*/, shift::ui::UiViewModel& vm,
                                               double /*sim_time_s*/) const {
  if (!fm3_session_) return;
  vm.set_number("fm3_season_year", float(fm3_session_->season().state().year));
  vm.set_number("fm3_season_week", float(fm3_session_->season().state().week + 1));
  vm.set_string("fm3_ribbon", active_ribbon_name_);
  if (fm3_session_->race().active()) vm.set_string("fm3_race_mode", fm3::to_string(fm3_session_->race().config().mode));
  if (has_benchmarks_) {
    vm.set_number("fm3_pi", float(last_benchmarks_.pi.shown_pi));
    vm.set_string("fm3_class", last_benchmarks_.class_label);
    vm.set_number("fm3_mlp_score", float(last_benchmarks_.mlp_perf_score));
  }
}

void Fm3SessionDirector::populate_mode_overlay(const GameSession& s, bool capture_clean_photo,
                                               HudModeOverlay& ov) const {
  if (capture_clean_photo || ov.show_banner || s.showroom_mode || !fm3_session_ || !fm3_session_->race().active()) {
    return;
  }
  switch (fm3_session_->race().config().mode) {
    case fm3::Fm3RaceMode::kDrag:
      populate_drag_overlay(s, fm3_session_->race(), ov);
      break;
    case fm3::Fm3RaceMode::kDrift:
      populate_drift_overlay(fm3_session_->race(), ov);
      break;
    case fm3::Fm3RaceMode::kMultiClass:
      populate_multiclass_overlay(*fm3_session_, ov);
      break;
    case fm3::Fm3RaceMode::kTimeTrial:
      populate_timetrial_overlay(fm3_session_->race(), ov);
      break;
    default:
      break;
  }
}

void Fm3SessionDirector::on_post_race_award(GameSession& s, uint32_t finish_pos, uint32_t /*total_racers*/,
                                            uint64_t /*base_cr*/, uint64_t /*total_award_cr*/, uint32_t /*xp_earned*/,
                                            bool clean_lap) {
  if (!fm3_session_) return;
  fm3_session_->mutable_progression().mutable_difficulty() = map_assists_to_fm3(s.sys.assists_cfg);
  int64_t event_id = active_event_id_;
  if (event_id <= 0) {
    if (const auto* ev = s.sys.game_shell.selected_event()) event_id = parse_fm3_event_id(ev->id);
  }
  if (event_id <= 0) {
    const auto choices = fm3_session_->season().generate_weekly_choices(build_active_car_spec(s),
                                                                        fm3_session_->progression().driver_level(), 1u);
    if (!choices.empty()) event_id = choices.front()->id;
  }
  int64_t car_id = 0, make_id = 0;
  if (s.catalog) {
    if (const auto* cc = s.catalog->find_car_by_media(s.car_stats.media_name)) {
      car_id = cc->id;
      make_id = cc->make_id;
    }
  }
  const auto award = fm3_session_->complete_current_race(event_id, car_id, make_id,
                                                         int(std::max<uint32_t>(1u, finish_pos)), clean_lap ? 1 : 0);
  if (!fm3_session_->season().state().active_championship) (void)fm3_session_->mutable_season().advance_day();
  s.sys.game_shell.sync_progression(uint64_t(std::max<int64_t>(0, fm3_session_->progression().credits())),
                                    uint32_t(std::max(1, fm3_session_->progression().driver_level())),
                                    uint64_t(std::max<int64_t>(0, fm3_session_->progression().driver_xp())));
  if (s.catalog) {
    for (const auto& prize : award.prize_cars) {
      if (const auto* pc = s.catalog->find_car(prize.car_id)) {
        (void)s.sys.game_shell.set_car_owned_by_media(pc->media_name, true);
      }
    }
  }
  s.sys.game_shell.set_events(build_initial_shell_events(s));
  if (!s.cfg->no_save) (void)fm3_session_->save(nullptr);
}

void Fm3SessionDirector::on_shell_credits_mutated(GameSession& s, const ShellStepResult& sres) {
  if (!fm3_session_) return;
  fm3_session_->mutable_progression().set_credits(int64_t(s.sys.game_shell.credits()));
  fm3_session_->set_active_tuning(s.sys.tuning);
  sync_shell_garage_to_session(s);
  if (sres.apply_tuning || sres.dirty_physics_rebuild || sres.swap_car) {
    evaluate_active_vehicle_pi(s, /*log_summary=*/false);
  }
  if (!s.cfg->no_save) (void)fm3_session_->save(nullptr);
}

void Fm3SessionDirector::save_session(GameSession& s) {
  if (!s.cfg->no_save && fm3_session_) {
    sync_shell_garage_to_session(s);
    (void)fm3_session_->save(nullptr);
  }
}

}  // namespace carview
