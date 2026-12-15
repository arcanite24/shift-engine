#include "titles/fh2/fh2_director.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "runtime/game_session.h"
#include "runtime/parity_headless.h"
#include "screens/map/ui4_map_tiles.h"
#include "shift/catalog/pi_bands.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_freeroam_activities.h"
#include "titles/fh2/fh2_parity_hooks.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "ui/ui4_map_hud_widgets.h"
#include "ui/ui4_retail_types.h"

namespace carview {

namespace {

using shift::core::lower_ascii;
using shift::core::upper_ascii;

std::string_view showcase_map_activity(const shift::games::fh2::Fh2ShowcaseSpec& showcase) {
  if (showcase.slug == "helicopter") return "exhibition_heli";
  if (showcase.slug == "train") return "exhibition_train";
  if (showcase.slug == "jets") return "exhibition_jet";
  if (showcase.slug == "crop_duster" || showcase.slug == "cargo_plane") return "exhibition_plane";
  return {};
}

void append_fh2_map_pois(const GameSession& s, const shift::games::fh2::Fh2OpenWorldSession& sess,
                         RetailMenuContext& mctx) {
  const auto& cat = sess.catalog();
  const auto* st = sess.collectibles().speed_tracker();
  const auto& hub_prog = sess.road_trip().hub_progress();
  const auto& barn_defs = sess.collectibles().barn_defs();
  const auto& barn_states = sess.collectibles().barn_states();
  const auto& boards = cat.bonus_boards;
  const auto& smashed = sess.collectibles().board_smashed_flags();
  mctx.map_pois.reserve(cat.hubs.size() + cat.festival_hub_triggers.size() + cat.event_triggers.size() +
                        cat.speed_activities.traps.size() + cat.speed_activities.zones.size() + barn_defs.size() +
                        boards.size() + cat.bucket_lists.size());
  for (size_t hi = 0; hi < cat.hubs.size(); ++hi) {
    const auto& hub = cat.hubs[hi];
    const int tot = int(hub.event_ids.size());
    std::string det = tot > 0 ? (std::to_string(sess.road_trip().completed_destination_events(hub)) + "/" +
                                 std::to_string(tot) + " Events")
                              : "";
    RetailMapPoi p{hub.position[0],
                   hub.position[2],
                   uint8_t(hub.is_festival_central ? 6u : 0u),
                   hi < hub_prog.size() && hub_prog[hi].visited,
                   s.resolve_localized_text(hub.display_name, hub.display_name),
                   0,
                   int(hi)};
    p.detail = std::move(det);
    mctx.map_pois.push_back(std::move(p));
  }
  for (const auto& hub : cat.festival_hub_triggers)
    mctx.map_pois.push_back({hub.position[0], hub.position[2], 6u, false, hub.display_name});
  const auto* car = s.catalog ? s.catalog->find_car_by_media(s.car_stats.media_name) : nullptr;
  const auto* series = sess.destination_championship(car ? car->id : 0);
  for (const auto& event : cat.event_triggers) {
    if (!sess.destination_event_available(event, series)) continue;
    const auto* showcase = cat.find_showcase_by_event_id(event.event_id);
    if (showcase && mctx.map_reveal) continue;
    const int best = sess.championship().destination_results().best(event.destination_event_set_id, event.event_id);
    const bool done = showcase ? sess.showcase_completed(event.event_id) : best > 0 && best <= 3;
    const auto style = showcase                                                                         ? 5u
                       : event.road_trip_event_type == shift::games::fh2::Fh2RoadTripEventType::kFinale ? 4u
                       : event.map_activity_type == "streetrace"                                        ? 3u
                       : event.laps > 1                                                                 ? 1u
                                                                                                        : 2u;
    RetailMapPoi p{event.position[0],
                   event.position[2],
                   8u,
                   done,
                   s.resolve_localized_text(event.event_name, event.event_name),
                   event.route_id,
                   -1,
                   showcase ? 0 : event.event_id,
                   event.position[1],
                   showcase ? showcase_map_activity(*showcase) : event.map_activity_type,
                   uint8_t(style),
                   showcase ? done : best > 0};
    p.detail = done ? "Completed" : (best > 0 ? ("Best Finish: P" + std::to_string(best)) : "New Event");
    mctx.map_pois.push_back(std::move(p));
  }
  for (const auto& t : cat.speed_activities.traps)
    mctx.map_pois.push_back({t.gate.center[0], t.gate.center[2], 1u, st != nullptr && st->best_trap_mph(t.id) > 0.0,
                             t.display_name.empty() ? "Speed Trap" : t.display_name});
  for (const auto& z : cat.speed_activities.zones)
    mctx.map_pois.push_back({z.midpoint[0], z.midpoint[2], 7u, st != nullptr && st->best_zone_mph(z.id) > 0.0,
                             z.display_name.empty() ? "Speed Zone" : z.display_name});
  for (size_t bi = 0; bi < barn_defs.size(); ++bi) {
    const auto& b = barn_defs[bi];
    const auto bst = (bi < barn_states.size()) ? barn_states[bi].state : shift::games::fh2::Fh2BarnState::kNotSpawned;
    if (bst < shift::games::fh2::Fh2BarnState::kFound) continue;
    std::string lbl = s.resolve_car_label(b.car_media);
    mctx.map_pois.push_back({b.position[0], b.position[2], 2u, bst == shift::games::fh2::Fh2BarnState::kCollected,
                             lbl.empty() ? b.car_name : std::move(lbl)});
  }
  for (size_t bi = 0; bi < boards.size(); ++bi) {
    const auto& bd = boards[bi];
    const bool is_ft = (bd.kind == shift::games::fh2::Fh2BonusBoardKind::kFastTravel);
    mctx.map_pois.push_back({bd.position[0], bd.position[2], uint8_t(is_ft ? 4u : 3u),
                             bi < smashed.size() && smashed[bi] != 0, is_ft ? "Fast Travel Board" : "XP Board"});
  }
  for (const auto& bl : cat.bucket_lists) {
    const auto* bc =
        (bl.hero_car_media.empty() && bl.hero_car_id > 0 && s.catalog) ? s.catalog->find_car(bl.hero_car_id) : nullptr;
    const std::string car_lbl = s.resolve_car_label(bc ? bc->media_name : bl.hero_car_media);
    const bool done = sess.bucket_list().is_completed(bl.id);
    const std::string target_lbl = ui4hud::format_bucket_list_target(
        static_cast<uint8_t>(bl.objective), bl.target_value, bl.time_limit_s, s.live_metric_units);
    RetailMapPoi p{
        bl.start_pos[0], bl.start_pos[2], 5u, done,
        ui4hud::substitute_activity_car_token(s.resolve_localized_text(bl.name, bl.name), car_lbl, target_lbl)};
    p.detail = done ? "Completed" : car_lbl;
    mctx.map_pois.push_back(std::move(p));
  }
}

void populate_fh2_grid_rows(const GameSession& s, const shift::games::fh2::Fh2ChampionshipSession* championship,
                            RetailMenuContext& mctx) {
  const size_t n_grid = std::max<size_t>(1u, s.total_cars);
  mctx.grid_rows.reserve(n_grid);
  const double length = s.sys.racing_line ? s.sys.racing_line->lap_length_m() : 0.0;
  for (size_t i = 0; i < n_grid; ++i) {
    auto& e = mctx.grid_rows.emplace_back();
    const auto* rp = (s.sys.racing_line && i < s.total_cars) ? s.sys.director.racer(i) : nullptr;
    e.place = rp ? int(rp->position) : int(i + 1);
    e.finished = rp && rp->finished;
    if (rp) {
      e.best_lap = rp->fastest_completed_lap_s();
      if (e.finished) e.time = rp->total_race_s;
      if (length > 0) e.progress_01 = e.finished ? 1.0 : std::clamp(rp->lap_distance_m / length, 0.0, 1.0);
    }
    e.player = (i == 0);
    e.name = i == 0 ? std::string_view(mctx.player_name) : championship ? championship->rival_name(i) : "Drivatar";
    const std::string cmedia = i < s.car_media_names.size() ? s.car_media_names[i] : std::string{};
    e.car = (i == 0) ? s.active_car_label : s.resolve_car_label(cmedia);
    const auto* car = s.catalog ? s.catalog->find_car_by_media(cmedia) : nullptr;
    e.pi = (i == 0) ? mctx.car_pi : car ? car->performance_index : 0;
    if (e.pi > 0) e.car_class = MultiGameShell::class_letter_for_pi(s.game_id, e.pi);
  }
  std::ranges::stable_sort(mctx.grid_rows, {}, &RaceHudRow::place);
}

void award_fh2_catalog_car(const GameSession& s, garage::Garage& g, int64_t car_id, int fallback_pi,
                           bool is_prize = true) {
  const auto& bands = shift::catalog::fh2_default_pi_class_bands();
  const auto* cc = s.catalog ? s.catalog->find_car(car_id) : nullptr;
  const int shown_pi = (cc && cc->performance_index >= 100) ? cc->performance_index : std::clamp(fallback_pi, 100, 999);
  const int cls = (cc && cc->class_id >= 0 && cc->class_id < int(bands.size()))
                      ? cc->class_id
                      : shift::catalog::class_id_for_shown_pi(shown_pi, bands);
  (void)garage::award_prize_car(g, car_id, shift::catalog::shown_pi_to_raw_pi(shown_pi, bands), cls, 0, {}, nullptr,
                                true);
  if (!is_prize) {
    if (auto* nc = g.find(g.selected)) nc->is_prize = false;
  }
}

}  // namespace

void Fh2SessionDirector::get_initial_shell_progression(const GameSession& /*s*/, uint64_t& start_cr, uint32_t& start_lv,
                                                       uint64_t& start_xp) const {
  if (!fh2_session_) return;
  const auto hs = fh2_session_->hud_summary();
  start_cr = uint64_t(std::max<int64_t>(0, hs.credits));
  start_lv = std::max<uint32_t>(1u, uint32_t(std::max(1, hs.driver_level)));
  start_xp = uint64_t(std::max<int64_t>(0, hs.driver_xp));
}

bool Fh2SessionDirector::is_car_owned_in_garage(int64_t car_id) const {
  return fh2_is_car_owned_in_garage(fh2_session_.get(), nullptr, car_id);
}

void Fh2SessionDirector::on_shell_ready(GameSession& s) {
  // Fresh profiles default to Imperial (MPH / MI); saved profiles hydrate Metric unless overridden.
  s.live_metric_units = (have_retail_mirror_ || (has_preloaded_save_ && preloaded_save_.opening_completed));
  last_shell_credits_ = s.sys.game_shell.credits();
  sync_shell_and_map_state(s);
  if (fh2_session_) {
    populate_shell_career_events(s);
    populate_shell_starter_options(s);
    populate_shell_barn_finds(s);
    populate_shell_perks(s);
  }
  ensure_title_shell_artwork(s);
}

void Fh2SessionDirector::ensure_title_shell_artwork(GameSession& s) {
  const Ui4AtlasSlot slot = s.sys.ui_bridge.resolve_horizon_sprite(&s.sys.renderer, s.vfs, "E3/LogoMedium.xds", 256);
  if (slot.valid && slot.h > 0) {
    logo_slot_ = slot;
    s.sys.game_shell.set_title_logo(slot.uv, float(slot.w) / float(slot.h));
  }
}

void Fh2SessionDirector::sync_shell_and_map_state(GameSession& s, std::string_view wheelspin_label_override) {
  if (fh2_session_) {
    if (s.sys.game_shell.credits() < last_shell_credits_) {
      (void)fh2_session_->progression().spend_credits(int64_t(last_shell_credits_ - s.sys.game_shell.credits()));
    }
    const auto hs = fh2_session_->hud_summary();
    s.sys.game_shell.sync_progression(uint64_t(std::max<int64_t>(0, hs.credits)),
                                      uint32_t(std::max(1, hs.driver_level)),
                                      uint64_t(std::max<int64_t>(0, hs.driver_xp)));
    last_shell_credits_ = s.sys.game_shell.credits();
    const auto& prog = fh2_session_->progression();
    ShellContext ctx = s.sys.game_shell.context();
    std::string raw_wb = !hs.wristband_name.empty() ? hs.wristband_name : prog.wristband_name();
    std::string resolved_wb = s.loc.resolve(raw_wb).value_or(raw_wb);
    if (resolved_wb.empty() || resolved_wb.rfind("_&", 0) == 0) {
      static constexpr std::array<const char*, 7> kWbNames = {
          "Yellow Wristband", "Green Wristband",  "Blue Wristband", "Pink Wristband",
          "Orange Wristband", "Purple Wristband", "Gold Wristband",
      };
      const size_t widx = size_t(std::clamp(prog.wristband_tier(), 0, int(kWbNames.size() - 1)));
      resolved_wb = kWbNames[widx];
    }
    ctx.fh2_wristband_name = resolved_wb;
    ctx.fh2_skill_points = prog.skill_points();
    ctx.fh2_pending_wheelspins = prog.pending_wheelspins();
    ctx.fh2_perks_mask = prog.perks().unlocked_mask();
    ctx.fh2_bucket_lists_done = hs.bucket_lists_completed;
    ctx.fh2_bucket_lists_total = hs.bucket_lists_total;
    ctx.fh2_championships_done = hs.championships_completed;
    if (!wheelspin_label_override.empty()) ctx.fh2_last_wheelspin_label = std::string(wheelspin_label_override);
    s.sys.game_shell.set_context(ctx);

    auto& ms = s.sys.ui4_host.fh2_map_state();
    ms.fast_travel_cost_cr = fh2_session_->fast_travel_cost_cr();
    ms.fast_travel_free = ms.fast_travel_cost_cr == 0;
  } else if (!wheelspin_label_override.empty()) {
    ShellContext ctx = s.sys.game_shell.context();
    ctx.fh2_last_wheelspin_label = std::string(wheelspin_label_override);
    s.sys.game_shell.set_context(ctx);
  }
}

void Fh2SessionDirector::populate_shell_career_events(GameSession& s, bool open_destination_picker) {
  if (!fh2_session_) return;
  const auto& cat = fh2_session_->catalog();
  std::vector<Fh2CareerEventRow> rows;
  rows.reserve(cat.championships.size() + cat.hubs.size() + std::min<size_t>(cat.bucket_lists.size(), 30u) + 8u);
  const auto& trip = fh2_session_->road_trip();
  const auto& done_champs = trip.completed_championship_ids();
  const auto set = trip.state().destination_event_set_id;
  const auto& series = fh2_session_->championship();
  const auto* car = s.catalog ? s.catalog->find_car_by_media(s.car_stats.media_name) : nullptr;
  const auto* destination = fh2_session_->destination_championship(car ? car->id : 0);
  if (open_destination_picker && (series.is_active() || !destination)) return;
  for (const auto& ch : cat.championships) {
    if ((open_destination_picker || ch.trophies_required > 0) && &ch != destination) continue;
    if (set > 0 && ch.destination_event_set_id > 0 && !ch.is_finale &&
        (!trip.state().convoy_arrived || ch.destination_event_set_id != set))
      continue;
    std::string hub_lbl = "SOUTHERN EUROPE";
    if (const auto* hub = cat.find_hub_by_id(ch.hub_id))
      hub_lbl = upper_ascii(s.resolve_localized_text(hub->display_name, hub->display_name));
    std::string b_lbl = "OPEN CLASS";
    if (const auto* b = cat.find_bucket(ch.car_bucket_id); b && !b->name.empty())
      b_lbl = upper_ascii(s.resolve_localized_text(b->name, b->name));
    const auto preferred = series.preferred_event(ch);
    const auto stage = std::ranges::find(ch.stages, preferred, &shift::games::fh2::Fh2RaceStageDef::id);
    const auto& label = &ch == destination && stage != ch.stages.end() ? stage->name : ch.name;
    const auto total = ch.trophies_required > 0 ? size_t(ch.trophies_required) : ch.stages.size();
    const auto earned = ch.trophies_required > 0 ? size_t(series.destination_results().podiums(set)) : 0u;
    rows.push_back({"championship", ch.id, "CHAMPIONSHIP", s.resolve_localized_text(label, label),
                    hub_lbl + " // " + std::to_string(std::max<size_t>(1u, ch.stages.size())) + " STAGES // " + b_lbl,
                    format_comma_int(int(ch.championship_bonus_credits)) + " CR", done_champs.contains(ch.id),
                    stage == ch.stages.end() ? std::string{} : stage->ticket_image_key, total, earned});
  }
  if (open_destination_picker) {
    s.sys.game_shell.set_fh2_career_events(std::move(rows));
    s.sys.game_shell.set_event_cursor(0);
    s.sys.game_shell.open(ShellScreen::kEventPicker);
    return;
  }

  const auto& hub_prog = fh2_session_->road_trip().hub_progress();
  for (size_t hi = 0; hi < cat.hubs.size(); ++hi) {
    const auto& hub = cat.hubs[hi];
    const std::string hub_disp = s.resolve_localized_text(hub.display_name, hub.display_name);
    rows.push_back({"roadtrip", int64_t(hi), "ROAD TRIP", "Road Trip: " + hub_disp,
                    upper_ascii(hub_disp) + " // CONVOY GPS // HORIZON HUB", "1,500 XP",
                    hi < hub_prog.size() && hub_prog[hi].visited});
  }

  const size_t bl_limit = std::min<size_t>(cat.bucket_lists.size(), 30u);
  for (size_t bi = 0; bi < bl_limit; ++bi) {
    const auto& bl = cat.bucket_lists[bi];
    static constexpr const char* kObjTags[] = {"SPEED TARGET", "SKILL SCORE", "TIME RUN", "DRIFT SCORE", "NEAR MISS"};
    const size_t oi = size_t(bl.objective);
    const char* obj_tag = (oi < 5u) ? kObjTags[oi] : "SPEED";
    const std::string car_lbl = s.resolve_car_label(bl.hero_car_media);
    char sub[144];
    std::snprintf(sub, sizeof(sub), "%s // %s // %.0FS",
                  upper_ascii(car_lbl.empty() ? bl.hero_car_media : car_lbl).c_str(), obj_tag, bl.time_limit_s);
    rows.push_back({"bucketlist", int64_t(bl.id), "BUCKET LIST", s.resolve_localized_text(bl.name, bl.name), sub,
                    format_comma_int(int(bl.reward_credits)) + " CR", fh2_session_->bucket_list().is_completed(bl.id)});
  }

  const auto showcase_save = fh2_session_->export_save_state();
  for (const auto& sc : showcase_dir_.events()) {
    const bool done = fh2_session_->showcase_completed(sc.event_id);
    const char* status = showcase_save.won_showcases.contains(sc.event_id) ? "WON"
                         : done                                            ? "COMPLETED"
                         : fh2_session_->showcase_unlocked(sc.event_id)    ? "AVAILABLE"
                                                                           : "LOCKED";
    rows.push_back({"showcase", int64_t(sc.id), "SHOWCASE", s.resolve_localized_text(sc.title, sc.title),
                    upper_ascii(s.resolve_localized_text(sc.hub, sc.hub)) + " // VS " +
                        upper_ascii(s.resolve_localized_text(sc.rival_vehicle, sc.rival_vehicle)) + " // " + status,
                    format_comma_int(int(sc.reward_cr)) + " CR", done});
  }
  const auto hub_now = active_hub_name(s);
  rows.push_back({"carmeet", 0, "CAR MEET", "Horizon Car Meet (" + s.resolve_localized_text(hub_now, hub_now) + ")",
                  "6 SHOWCASE CARS // SHOWDOWN & DRAG", "", fh2_session_->car_meets().in_car_meet()});
  for (const auto& fev : fh2_session_->fnf_events())
    rows.push_back({"fnf", int64_t(fev.index), "FAST & FURIOUS", fev.title, upper_ascii(fev.objective),
                    format_comma_int(int(fev.reward_cr)) + " CR", fev.completed});
  s.sys.game_shell.set_fh2_career_events(std::move(rows));
}

void Fh2SessionDirector::populate_shell_starter_options(GameSession& s) {
  if (!fh2_session_) return;
  const auto& src = fh2_session_->opening().starter_options();
  std::vector<Fh2StarterOption> opts;
  opts.reserve(src.size());
  for (size_t i = 0; i < src.size(); ++i) {
    Fh2StarterOption o{};
    o.media_name = src[i].media_name;
    o.display_name = s.resolve_car_label(src[i].media_name);
    if (o.display_name.empty()) o.display_name = src[i].display_name;
    if (const auto* cc = s.catalog ? s.catalog->find_car_by_media(src[i].media_name) : nullptr)
      o.make_name = s.resolve_make_label(cc->make_id, cc->media_name);
    if (o.make_name.empty()) o.make_name = s.resolve_localized_text(src[i].make_name, src[i].make_name);
    o.year = src[i].year;
    o.pi = src[i].pi;
    o.class_letter = src[i].class_letter;
    static constexpr const char* kStarterDesc[3] = {
        "CLASSIC AMERICAN V8 MUSCLE - REAR-WHEEL DRIVE",
        "LEGENDARY JDM GRAND TOURER - HIGH-RPM BOOST",
        "TWIN-TURBO GERMAN ROADSTER - BALANCED HANDLING",
    };
    o.desc = kStarterDesc[std::min<size_t>(i, 2u)];
    opts.push_back(std::move(o));
  }
  s.sys.game_shell.set_fh2_starter_options(std::move(opts));
}

void Fh2SessionDirector::populate_shell_barn_finds(GameSession& s) {
  if (!fh2_session_) return;
  const auto& defs = fh2_session_->collectibles().barn_defs();
  const auto& states = fh2_session_->collectibles().barn_states();
  const auto& hubs = fh2_session_->catalog().hubs;
  std::vector<Fh2BarnFindRow> rows;
  rows.reserve(defs.size());
  for (size_t i = 0; i < defs.size(); ++i) {
    const auto& d = defs[i];
    using BSt = shift::games::fh2::Fh2BarnState;
    const auto st = (i < states.size()) ? states[i].state : BSt::kNotSpawned;
    const double prog_m = (i < states.size()) ? states[i].restore_progress_m : 0.0;
    Fh2BarnFindRow r{};
    r.index = d.id;
    r.name = s.resolve_car_label(d.car_media);
    if (r.name.empty()) r.name = d.car_name;
    r.car_media = d.car_media;
    std::string nearest_hub = "Southern Europe";
    double best_d = 1e30;
    for (const auto& h : hubs) {
      if (const double hd = std::hypot(d.position[0] - h.position[0], d.position[2] - h.position[2]); hd < best_d) {
        best_d = hd;
        nearest_hub = s.resolve_localized_text(h.display_name, h.display_name);
      }
    }
    r.hub_name = nearest_hub;
    r.discovered = (static_cast<int>(st) >= static_cast<int>(BSt::kFound));
    r.restored = (st == BSt::kReady || st == BSt::kCollected);
    r.claimed = (st == BSt::kCollected);
    if (r.restored)
      r.restore_pct = 100.0f;
    else if (st == BSt::kRestoring || st == BSt::kFound)
      r.restore_pct = float(std::clamp((prog_m / std::max(1.0, d.restore_distance_m)) * 100.0, 0.0, 99.0));
    rows.push_back(std::move(r));
  }
  s.sys.game_shell.set_fh2_barn_finds(std::move(rows));
}

void Fh2SessionDirector::sync_garage_ownership_to_shell(GameSession& s) {
  if (!fh2_session_) return;
  const size_t n = s.sys.game_shell.catalog_car_count();
  for (size_t i = 0; i < n; ++i) {
    if (const ShellCarEntry* c = s.sys.game_shell.catalog_car(i)) {
      const bool owned = is_car_owned_in_garage(int64_t(c->ordinal));
      if (c->owned != owned) (void)s.sys.game_shell.set_car_owned_by_media(c->media_name, owned);
    }
  }
}

RetailMenuContext Fh2SessionDirector::build_retail_menu_ctx(const GameSession& s, double anim_time_sec) const {
  RetailMenuContext mctx{};
  init_fh2_retail_menu_ctx(s.sys.ui4_host, boot_flow_, retail_ui_cb_, mctx);
  mctx.hub_name = active_hub_name(s);
  mctx.car_name = s.active_car_label;
  mctx.car_pi = s.sys.game_shell.active_car_pi();
  mctx.car_class = MultiGameShell::class_letter_for_pi(s.game_id, mctx.car_pi);
  mctx.player_name = "User";
  mctx.credits = fh2_session_ ? fh2_session_->progression().credits() : int64_t(s.sys.game_shell.credits());
  mctx.driver_level = fh2_session_ ? fh2_session_->progression().driver_level() : int(s.sys.game_shell.driver_level());
  const auto* cc = s.catalog ? s.catalog->find_car_by_media(s.car_stats.media_name) : nullptr;
  const drive::Vec3 vp0 = s.sys.vehicles.empty() ? drive::Vec3{} : s.sys.vehicles[0]->position();
  apply_fh2_mirror_to_menu_ctx(retail_mirror_, have_retail_mirror_, cc ? cc->year : 0, vp0.x, vp0.z, mctx);
  mctx.anim_time = anim_time_sec;
  mctx.lang = s.canonical_lang;
  mctx.vfs = &s.vfs;
  mctx.loc = &s.loc;
  mctx.pause_racing = race_ui_flow_.phase == Fh2RaceFlowPhase::kRacing;
  mctx.pause_tab = s.sys.game_shell.fh2_pause_tab();
  mctx.pause_tile = int(s.sys.game_shell.main_cursor());
  mctx.post_race = &s.sys.game_shell.post_race();
  mctx.speed_traps_total = int(speed_traps_.size());
  mctx.map_player_x = float(vp0.x);
  mctx.map_player_z = float(vp0.z);
  if (fh2_session_) {
    const auto hs = fh2_session_->hud_summary();
    mctx.wristband_tier = std::max(1, fh2_session_->progression().wristband_tier() + 1);
    mctx.boards_smashed = hs.bonus_boards_smashed,
    mctx.boards_total = std::max(1, fh2_session_->collectibles().total_boards());
    mctx.barns_found = hs.barns_collected, mctx.barns_total = std::max(1, fh2_session_->collectibles().total_barns());
    mctx.speed_traps_cleared = int(hs.speed_traps_cleared);
    mctx.speed_traps_total = int(fh2_session_->catalog().speed_activities.traps.size());
    if (!fh2_session_->catalog().championships.empty())
      mctx.championships_total = int(fh2_session_->catalog().championships.size());
    const auto* hub = fh2_session_->catalog().find_hub_by_key(mctx.hub_name);
    if (const auto* ch = fh2_session_->destination_championship(cc ? cc->id : 0); ch && ch->trophies_required > 0) {
      const auto& results = fh2_session_->championship().destination_results();
      mctx.hub_events_completed = results.podiums(ch->destination_event_set_id);
      mctx.hub_events_total = ch->trophies_required;
    } else if (hub && !hub->event_ids.empty()) {
      mctx.hub_events_completed = fh2_session_->road_trip().completed_destination_events(*hub);
      mctx.hub_events_total = int(hub->event_ids.size());
    }
    mctx.fast_travel_cost_cr = fh2_session_->fast_travel_cost_cr();
    mctx.fast_travel_free = mctx.fast_travel_cost_cr == 0;
    if (fh2_session_->navigation().ready() && !fh2_session_->navigation().roads().roads().empty())
      mctx.nav_roads = &fh2_session_->navigation().roads();
    if (race_ui_flow_.phase == Fh2RaceFlowPhase::kNone && fh2_session_->navigation().gps_navigator().active())
      fh2_session_->navigation().gps_navigator().remaining_polyline(mctx.gps_route);
    mctx.map_course_preview = &freeroam_ui_.map_course_preview;
    mctx.map_snapped_poi_idx = freeroam_ui_.map_snapped ? freeroam_ui_.map_snapped_poi_idx : -1;
    if (freeroam_ui_.map_destination_arrival_open) mctx.map_reveal = &freeroam_ui_.map_reveal;
    append_fh2_map_pois(s, *fh2_session_, mctx);
  }
  mctx.hubs_unlocked = std::max(1, s.sys.game_shell.context().fh2_championships_done + 1);
  mctx.championships_won = s.sys.game_shell.context().fh2_championships_done;
  mctx.skill_points_avail = s.sys.game_shell.context().fh2_skill_points;
  fh2ui::set_fh2_live_perks_mask(s.sys.game_shell.context().fh2_perks_mask);
  mctx.loading_group = garage_flow_.in_workshop_bay
                           ? (garage_flow_.entered_workshop_paint ? "paintshop" : "workshop")
                           : ((race_ui_flow_.phase != Fh2RaceFlowPhase::kNone) ? "festivalevent" : "freeroam");
  const size_t tip_cnt = s.sys.ui4_host.loading_tip_count(), interval = size_t(std::max(0.0, anim_time_sec / 8.0));
  mctx.loading_tip_index = tip_cnt > 0u ? int(interval % tip_cnt) : 0;
  mctx.loading_bg_index = size_t(interval);
  auto resolve_loading_str = [&](std::string_view tbl, std::string_view id, std::string_view raw) -> std::string {
    if (auto r = id.empty() ? std::nullopt : s.loc.resolve_in_table(tbl, id); r && !r->empty()) return *r;
    if (auto r = raw.empty() ? std::nullopt : s.loc.resolve(raw); r && !r->empty()) return *r;
    return {};
  };
  if (const auto* entry = s.sys.ui4_host.select_loading_tip(mctx.loading_group, anim_time_sec)) {
    mctx.loading_layout = std::clamp(entry->layout, 1, 3);
    mctx.loading_title = resolve_loading_str(entry->title_table, entry->title_id, entry->title_raw);
    mctx.loading_tip = resolve_loading_str(entry->message_table, entry->message_id, entry->message_raw);
  } else if (tip_cnt > 0u) {
    const auto [tk, bk] = s.sys.ui4_host.loading_tip_keys(size_t(mctx.loading_tip_index));
    mctx.loading_title = resolve_loading_str({}, {}, tk);
    mctx.loading_tip = resolve_loading_str({}, {}, bk);
  }
  mctx.loading_event = race_ui_flow_.event_title;
  mctx.result_by_completion = race_ui_flow_.point_to_point;
  populate_fh2_grid_rows(s, fh2_session_ ? &fh2_session_->championship() : nullptr, mctx);
  mctx.post_race_time_s = race_ui_flow_.phase == Fh2RaceFlowPhase::kRacing && race_ui_flow_.crossed_start_line
                              ? race_ui_flow_.lap_clock_s
                              : -1.0;
  return mctx;
}

bool Fh2SessionDirector::render_title_shell_screen(GameSession& s, double anim_time_s, uint32_t fb_w, uint32_t fb_h,
                                                   ui::List& out_ui) {
  fh2ui::prefetch_fh2_buy_car_thumbnails(s);
  const RetailMenuContext mctx = build_retail_menu_ctx(s, anim_time_s);
  if (s.sys.game_shell.active_screen() == ShellScreen::kPerks)
    return fh2ui::draw_fh2_retail_perks_grid(s.sys.game_shell, mctx, &freeroam_ui_, float(std::max<uint32_t>(1u, fb_w)),
                                             float(std::max<uint32_t>(1u, fb_h)), out_ui);
  return draw_retail_shell_screen(s.sys.game_shell, mctx, fb_w, fb_h, out_ui);
}

void Fh2SessionDirector::handle_shell_launch_mode(GameSession& s, const ShellStepResult& sres) {
  const std::string lmode = lower_ascii(sres.launch_fh2_mode);
  if (lmode == "showcase") {
    const auto& events = showcase_dir_.events();
    const auto sc = std::ranges::find(events, sres.launch_fh2_id, &shift::games::fh2::Fh2ShowcaseEventDef::id);
    if (sc == events.end() || showdown_.active || !fh2_session_->showcase_unlocked(sc->event_id) ||
        !showcase_dir_.start_showcase(int(sc - events.begin()), &festival_anchor_, festival_anchor_heading_)) {
      s.sys.game_shell.open(ShellScreen::kEventPicker);
      return;
    }
  }
  s.sys.game_shell.close();
  s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
  if (lmode == "championship") {
    board_toast_timer_ = 0.0f;
    if (start_championship_live(s, (sres.launch_fh2_id > 0) ? sres.launch_fh2_id : 1)) {
      s.reset_rewind_all();
      if (s.sys.racing_line) {
        s.sys.replay_dir.set_track_cameras(
            MultiGameReplayDirector::build_trackside_tv_cameras(*s.sys.racing_line, 210.0f));
        s.sys.replay_dir.set_lap_length(float(s.sys.racing_line->lap_length_m()));
      }
      if (board_toast_timer_ <= 0.0f) {
        board_toast_timer_ = 3.8f;
        board_toast_title_ = "HORIZON CHAMPIONSHIP STARTED";
        board_toast_detail_ = fh2_session_->championship().definition().name;
      }
    }
  } else if (lmode == "roadtrip") {
    (void)start_road_trip_live(s, (sres.launch_fh2_id >= 0) ? int(sres.launch_fh2_id) : 0);
  } else if (lmode == "bucketlist") {
    if (fh2_session_->catalog().find_bucket_list(int(sres.launch_fh2_id)))
      (void)start_bucket_list_live(s, int(sres.launch_fh2_id));
  } else if (lmode == "showcase") {
    if (h2h_.active()) s.reset_rewind_all();
    sync_showcase_pgeo_model(s);
    intro_active_ = car_meet_active_ = false;
    car_meet_cars_.clear();
    fh2_session_->leave_car_meet();
  } else if (lmode == "carmeet") {
    if (showdown_.active || car_meet_active_ || !s.backend || !enter_car_meet_live(s, active_hub_name(s)) ||
        !fh2_session_->car_meets().in_car_meet())
      return;
    board_toast_timer_ = 3.6f;
    board_toast_title_ = "ENTERED HORIZON CAR MEET";
    board_toast_detail_ = active_hub_name(s) + "  -  PRESS [X] FOR HALF-MILE SHOWDOWN";
  } else if (lmode == "fnf") {
    fnf_active_ = true;
    fnf_event_idx_ = (sres.launch_fh2_id >= 0) ? int(sres.launch_fh2_id) : 0;
    if (!fh2_session_->fnf_events().empty()) {
      const size_t fi = size_t(std::clamp(fnf_event_idx_, 0, int(fh2_session_->fnf_events().size()) - 1));
      const auto& fev = fh2_session_->fnf_events()[fi];
      if (!fev.hero_car_media.empty() && s.vfs.exists("media/cars/" + lower_ascii(fev.hero_car_media) + ".zip")) {
        (void)s.hot_swap_player_car(fev.hero_car_media, /*apply_shell_upgrades=*/false);
      }
    }
    setup_fnf_finish_waypoint(s);
  }
  sync_shell_and_map_state(s);
}

void Fh2SessionDirector::handle_shell_result(GameSession& s, const ShellStepResult& sres) {
  if (sres.accept_race_result && fh2_session_) return settle_championship_stage(s);
  if (s.sys.game_shell.active_screen() == ShellScreen::kMainMenu && fh2_session_ &&
      fh2_session_->road_trip().state().awaiting_choice()) {
    fh2_session_->road_trip().dismiss_choice();
    queue_async_save(s);
  }
  if (h2h_.active() && s.sys.game_shell.active_screen() == ShellScreen::kGarage) s.reset_rewind_all();
  if (champ_stage_awarded_ && s.sys.game_shell.active_screen() == ShellScreen::kMainMenu) {
    bool handled = false;
    try_handle_restart_race(s, handled);
    return;
  }
  if (sres.swap_car && !sres.selected_car_media.empty() && fh2_session_) {
    const auto* ac = s.sys.game_shell.active_car();
    const auto* cc = s.catalog ? s.catalog->find_car_by_media(sres.selected_car_media) : nullptr;
    const int64_t cid = (ac && ac->ordinal > 0) ? int64_t(ac->ordinal) : (cc ? cc->id : 0);
    if (cid > 0) {
      auto& player_garage = fh2_session_->garage();
      const auto owned = std::ranges::find(player_garage.cars, cid, &garage::Car::car_id);
      if (owned != player_garage.cars.end() && owned->id > 0)
        player_garage.selected = owned->id;
      else
        award_fh2_catalog_car(s, player_garage, cid, s.sys.game_shell.active_car_pi(), /*is_prize=*/false);
    }
  }
  if (!sres.starter_car_media.empty()) {
    if (fh2_session_) {
      size_t starter_idx = 0;
      const auto& opts = fh2_session_->opening().starter_options();
      const std::string target_lo = lower_ascii(sres.starter_car_media);
      for (size_t i = 0; i < opts.size(); ++i) {
        if (lower_ascii(opts[i].media_name) == target_lo) {
          starter_idx = i;
          break;
        }
      }
      if (fh2_session_->opening().is_completed()) fh2_session_->start_opening_sequence();
      (void)fh2_session_->select_starter_car(starter_idx);
    }
    (void)s.hot_swap_player_car(sres.starter_car_media, /*apply_shell_upgrades=*/false);
    intro_active_ = false;
    s.sys.game_shell.close();
    board_toast_timer_ = 4.5f;
    board_toast_title_ = "STARTER CAR SELECTED - WELCOME TO HORIZON!";
    board_toast_detail_ = s.active_car_label + " ADDED TO YOUR HORIZON GARAGE";
    if (fh2_session_) {
      populate_shell_career_events(s);
      sync_shell_and_map_state(s);
      if (!s.cfg->no_save) queue_async_save(s);
    }
    std::printf("[FH2] starter car selected: %s (%s)\n", sres.starter_car_media.c_str(), s.active_car_label.c_str());
  }
  if (sres.claim_barn_find_idx >= 0 && fh2_session_) {
    int64_t awarded_gid = 0;
    const auto* bdef = fh2_session_->catalog().find_barn_find(sres.claim_barn_find_idx);
    if (fh2_session_->collectibles().collect_barn(sres.claim_barn_find_idx, &fh2_session_->garage(), &awarded_gid)) {
      const std::string bname = bdef ? s.resolve_car_label(bdef->car_media) : std::string("BARN FIND CLASSIC");
      if (bdef && !bdef->car_media.empty() && s.vfs.exists("media/cars/" + lower_ascii(bdef->car_media) + ".zip")) {
        (void)s.hot_swap_player_car(bdef->car_media, /*apply_shell_upgrades=*/false);
      }
      board_toast_timer_ = 4.5f;
      board_toast_title_ = "BARN FIND COLLECTED - ADDED TO GARAGE!";
      board_toast_detail_ = bname;
      populate_shell_barn_finds(s);
      sync_garage_ownership_to_shell(s);
      sync_shell_and_map_state(s);
      if (!s.cfg->no_save) queue_async_save(s);
    }
  }
  if (!sres.launch_fh2_mode.empty() && fh2_session_) {
    const std::string lm = lower_ascii(sres.launch_fh2_mode);
    if (!s.cfg->headless && !freeroam_ui_.shell_launch_tx.active &&
        (lm == "championship" || lm == "roadtrip" || lm == "bucketlist")) {
      s.sys.game_shell.close();
      s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
      freeroam_ui_.pending_shell_mode = lm;
      freeroam_ui_.pending_shell_id = sres.launch_fh2_id;
      freeroam_ui_.shell_launch_tx.begin(0.35);
    } else {
      handle_shell_launch_mode(s, sres);
    }
  }
  if (sres.unlock_fh2_perk_id >= 0 && fh2_session_) {
    if (fh2_session_->progression().unlock_perk(sres.unlock_fh2_perk_id))
      audio_bridge_.trigger_freeroam_stinger(audio::FreeroamStinger::kPerkUnlock);
    sync_shell_and_map_state(s);
  }
  if (sres.spin_fh2_wheelspin && fh2_session_) {
    shift::games::fh2::Fh2WheelspinPrize prize{};
    if (s.catalog && fh2_session_->progression().spin_wheelspin(prize, s.catalog.get())) {
      if (prize.kind == shift::games::fh2::Fh2WheelspinPrize::Kind::kCar) {
        award_fh2_catalog_car(s, fh2_session_->garage(), prize.car_id, 850);
        sync_garage_ownership_to_shell(s);
      }
      sync_shell_and_map_state(s, prize.car_id > 0 ? s.resolve_car_label(prize.car_media) : prize.label);
      if (!s.cfg->no_save) queue_async_save(s);
    } else {
      sync_shell_and_map_state(
          s, fh2_session_->progression().pending_wheelspins() > 0 ? "REWARD UNAVAILABLE" : "NO WHEELSPINS AVAILABLE");
    }
  }
  if (sres.open_fh2_world_map) {
    s.sys.game_shell.close();
    s.sys.ui4_host.set_screen(MultiGameUiScreen::kMapOrSeason);
    on_toggle_map_opened(s);
  }
  if (sres.open_fh2_showroom) {
    s.sys.game_shell.close();
    s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
    if (!s.showroom_mode) s.sys.cam_rig.set_mode(DriveCameraMode::kOrbit);
  }
}

void Fh2SessionDirector::on_shell_credits_mutated(GameSession& s, const ShellStepResult& sres) {
  if (!fh2_session_) return;
  if (!sres.spin_fh2_wheelspin && sres.unlock_fh2_perk_id < 0 && s.sys.game_shell.credits() < last_shell_credits_) {
    (void)fh2_session_->progression().spend_credits(int64_t(last_shell_credits_ - s.sys.game_shell.credits()));
  }
  sync_fh2_shell_persistence(s, *fh2_session_, sres);
  last_shell_credits_ = s.sys.game_shell.credits();
  if (!s.cfg->no_save) queue_async_save(s);
}

void Fh2SessionDirector::try_handle_restart_race(GameSession& s, bool& out_handled) {
  const bool retry = !champ_stage_awarded_ && fh2_session_ && fh2_session_->championship().is_active() &&
                     s.sys.game_shell.post_race().page == ResultPage::kRestartPrompt;
  out_handled = champ_stage_awarded_ || retry;
  if (!out_handled) return;
  s.sys.game_shell.close();
  s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
  if (retry ? setup_championship_route(s) : champ_next_stage_ready_ && launch_next_championship_stage(s)) {
    s.sync_assists_to_runtime();
    s.sys.cam_rig.reset_smoothing(*s.sys.vehicles[0]);
    s.sys.drive_cam.reset();
    s.sys.drive_cam_stepped = s.sys.has_vehicle_poses_before = false;
    s.reset_rewind_all();
  } else if (!retry) {
    abort_race_to_freeroam(s);
  }
}

void Fh2SessionDirector::save_session(GameSession& s) {
  if (fh2_session_) sync_fh2_exit_state(s, *fh2_session_);
  queue_async_save(s);
  if (async_save_) async_save_->flush_and_stop();
}

void Fh2SessionDirector::export_profile(const GameSession& s, const std::filesystem::path& out_dir, double driven_m,
                                        double peak_spd_mps) {
  export_fh2_profile_snapshot(retail_mirror_, have_retail_mirror_, s.active_car_label, driven_m, peak_spd_mps, out_dir,
                              s.cfg->import_dir);
}

void Fh2SessionDirector::attach_parity_hooks(GameSession& /*s*/, MultiGameHeadlessParityCallbacks& cb) {
  attach_shared_fmod_parity_hooks(cb);
}

std::string Fh2SessionDirector::build_career_status(const GameSession& s) const {
  if (!fh2_session_) return {};
  const auto hs = fh2_session_->hud_summary();
  char buf[192];
  std::string display_hub = upper_ascii(!s.current_hub_name.empty() ? s.current_hub_name : hs.active_hub_name);
  std::snprintf(buf, sizeof(buf), "FH2 %s - CR %lld - LVL %d - BOARDS %d/%d - BARNS %d/%d",
                hs.road_trip_active
                    ? (std::string("ROAD TRIP: ") + display_hub).c_str()
                    : (hs.bucket_list_active ? hs.active_bucket_list_name.c_str() : display_hub.c_str()),
                static_cast<long long>(hs.credits), hs.driver_level, hs.bonus_boards_smashed, hs.bonus_boards_total,
                hs.barns_collected, hs.barns_total);
  return buf;
}

std::string Fh2SessionDirector::active_hub_name(const GameSession& s) const {
  if (!s.current_hub_name.empty()) return s.current_hub_name;
  if (fh2_session_ && !fh2_session_->hud_summary().active_hub_name.empty())
    return fh2_session_->hud_summary().active_hub_name;
  return "Nice";
}

void Fh2SessionDirector::get_ui_progression(const GameSession& /*s*/, int64_t& credits, int64_t& xp, int& level) const {
  if (!fh2_session_) return;
  const auto hs = fh2_session_->hud_summary();
  credits = hs.credits, xp = hs.driver_xp, level = hs.driver_level;
}

}  // namespace carview
