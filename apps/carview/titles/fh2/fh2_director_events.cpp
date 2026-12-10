#include "titles/fh2/fh2_director.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "race/event.h"
#include "race/route_grid_builder.h"
#include "runtime/game_session.h"
#include "runtime/open_world_traffic_host.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_gps_checkpoints.h"
#include "wave_d_physics_bridge.h"

namespace carview {

namespace {

using shift::core::lower_ascii;
using shift::core::upper_ascii;

static constexpr std::array<std::array<float, 3>, 8> kFh2GridPaints{{
    {0.80f, 0.10f, 0.12f},
    {0.10f, 0.36f, 0.86f},
    {0.94f, 0.72f, 0.08f},
    {0.92f, 0.92f, 0.94f},
    {0.14f, 0.64f, 0.28f},
    {0.95f, 0.42f, 0.08f},
    {0.22f, 0.24f, 0.28f},
    {0.58f, 0.14f, 0.76f},
}};

bool probe_closest_owt_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const world::IWorldBackend& backend,
                                const drive::Vec3& p0, race::AiLineFile& out_line, std::string& out_source) {
  shift::vfs::StreamingZipArchive owt_zip;
  if (!owt_zip.open(vfs, "media/aiopenworld.zip", nullptr)) return false;
  const auto members = owt_zip.list_members_with_suffix(".owt");
  const race::GroundHeightSampler sampler = [&](double x, double z, double& hy) {
    return backend.collision().sample_height(x, z, hy);
  };
  double best_dist = 1e30;
  std::string best_member;
  race::AiLineFile best_cand;
  const size_t scan_limit = std::min<size_t>(members.size(), 64u);
  const size_t stride = std::max<size_t>(1u, members.size() / std::max<size_t>(1u, scan_limit));
  std::vector<uint8_t> bytes;
  for (size_t mi = 0; mi < members.size(); mi += stride) {
    bytes.clear();
    if (!owt_zip.read_member(members[mi], bytes, nullptr)) continue;
    race::AiLineFile parsed{};
    if (!race::parse_owt(bytes, parsed, nullptr) || parsed.points.size() < 16u) continue;
    if (race::centre_length(parsed) < 260.0) continue;
    const auto& spt = parsed.points.front();
    const double d = std::hypot(double(spt.x) - p0.x, double(spt.z) - p0.z);
    if (d < best_dist && race::validate_and_ground_owt(sampler, p0.x, p0.z, parsed, 480.0)) {
      best_dist = d;
      best_member = members[mi];
      best_cand = std::move(parsed);
    }
  }
  if (best_cand.points.empty()) return false;
  out_line = std::move(best_cand);
  out_source = std::move(best_member);
  return true;
}

void build_nav_fallback_owt(const world::IWorldBackend& backend, const traffic::Roads* roads_ptr, const drive::Vec3& p0,
                            double h0, race::AiLineFile& out_line, std::string& out_source) {
  std::vector<Fh2GpsPathSample> nav_samples;
  double unused_phase = 0.0;
  bool used_roads = false;
  sample_fh2_nav_forward_chain(roads_ptr, p0, std::sin(h0), std::cos(h0), false, 0.0, 0.0, 1400.0, 10.0, nav_samples,
                               unused_phase, used_roads);
  out_line = race::AiLineFile{};
  out_line.version = 1;
  out_line.closed = false;
  out_line.points.reserve(nav_samples.size());
  for (const auto& smp : nav_samples) {
    double hy = smp.y;
    (void)backend.collision().sample_height(smp.x, smp.z, hy);
    const double tl = std::max(1e-5, std::hypot(smp.tx, smp.tz));
    const double tx = smp.tx / tl;
    const double tz = smp.tz / tl;
    constexpr float kHalfW = 6.5f;
    race::AiLinePoint pt{};
    pt.x = float(smp.x);
    pt.y = float(hy);
    pt.z = float(smp.z);
    pt.lx = float(-tz * double(kHalfW));
    pt.ly = 0.0f;
    pt.lz = float(tx * double(kHalfW));
    pt.offset = 0.0f;
    out_line.points.push_back(pt);
  }
  out_source = used_roads ? "anthem_nav_spline" : "forward_spline";
}

}  // namespace

void Fh2SessionDirector::ensure_race_ai_grid(GameSession& s, size_t desired_total_cars) {
  if (s.showroom_mode || s.sys.vehicles.empty()) return;
  const size_t target_cars = std::clamp<size_t>(desired_total_cars, s.sys.vehicles.size(), 8u);
  if (s.sys.vehicles.size() >= target_cars) {
    s.total_cars = s.sys.vehicles.size();
    if (s.sys.field_fx.size() < s.total_cars) s.sys.field_fx.resize(s.total_cars);
    return;
  }

  std::vector<std::pair<size_t, std::string>> loaded_pool;
  auto add_pool_entry = [&](size_t aidx, std::string_view media) {
    for (const auto& ex : loaded_pool) {
      if (ex.first == aidx) return;
    }
    loaded_pool.emplace_back(aidx, media.empty() ? s.car_stats.media_name : std::string(media));
  };
  for (size_t di = 0; di < drivatar_asset_indices_.size(); ++di) {
    add_pool_entry(drivatar_asset_indices_[di],
                   di < drivatar_asset_media_.size() ? drivatar_asset_media_[di] : s.car_stats.media_name);
  }
  // Prefer high-LOD performance cars (drivatars + player model in distinct OEM paints) over
  // low-LOD traffic models (e.g. traffic AUD_S4_04) on championship starting grids.
  add_pool_entry(s.player_asset_idx, s.car_stats.media_name);

  const drive::Vec3 p0 = s.sys.vehicles[0]->position();
  const drive::Vec3 f0 = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  const double h0 = std::atan2(f0.x, f0.z);

  while (s.sys.vehicles.size() < target_cars) {
    const size_t i = s.sys.vehicles.size();
    const auto& entry = loaded_pool[(i - 1u) % loaded_pool.size()];
    s.car_asset_indices.push_back(entry.first);
    s.car_media_names.push_back(entry.second);
    s.sys.car_paints.push_back(
        resolve_oem_paint_for_car(s.catalog.get(), entry.second, kFh2GridPaints[i % kFh2GridPaints.size()]));
    s.sys.grid_class_tiers.push_back(0);

    WaveDVehicleBuildDetails rdet{};
    const drive::CarParams rival_params = build_vehicle_params_from_catalog_detailed(
        s.catalog.get(), s.vfs, entry.second, nullptr, nullptr, s.sys.handling_policy.substep_hz, s.badge, &rdet);
    s.sys.car_half_extents.push_back(rdet.half_extents);
    s.sys.car_offroad_front_grip.push_back(rdet.offroad_front_grip);
    s.sys.car_offroad_rear_grip.push_back(rdet.offroad_rear_grip);
    s.sys.car_offroad_power.push_back(rdet.offroad_power);
    s.sys.car_sim_damage.push_back(drive::Vehicle::DamageMods{});

    auto veh = std::make_unique<drive::Vehicle>(rival_params);
    const double sx = p0.x + ((i % 2u == 0u) ? -2.0 : 2.0);
    const double sz = p0.z + double(i) * 6.5;
    double gy = p0.y;
    (void)s.backend->collision().sample_height(sx, sz, gy);
    veh->reset(drive::Vec3{sx, gy + 0.18, sz}, h0);
    veh->settle_on_ground(*s.sys.ground);
    s.sys.vehicles.push_back(std::move(veh));

    drive::ConsumablesState cs{};
    drive::init_consumables(cs, rival_params, s.sys.tuning, 55.0);
    s.sys.consumables.push_back(cs);
    s.sys.pit_ctrls.push_back(drive::PitStopController{});
    s.sys.field_fx.push_back(VehicleVisualEffectsState{});

    if (s.sys.racing_line) {
      race::AiDriverProfile prof{};
      prof.skill = std::clamp(0.84 + double(i % 4) * 0.04, 0.78, 0.98);
      prof.preferred_lane = (i % 2 == 0) ? -0.22 : 0.22;
      auto brain = std::make_unique<race::UnifiedSplineAiBrain>(*s.sys.racing_line, prof);
      brain->configure_for_vehicle(s.sys.vehicles.back()->params());
      s.sys.brains.push_back(std::move(brain));
    }
  }

  s.total_cars = s.sys.vehicles.size();
  if (s.sys.racing_line) {
    race::RaceRulesConfig rcfg{};
    rcfg.mode =
        s.sys.racing_line->is_closed_circuit() ? race::RaceModeKind::kCircuitRace : race::RaceModeKind::kPointToPoint;
    rcfg.total_laps = s.sys.racing_line->is_closed_circuit() ? 3u : 1u;
    s.sys.director.configure(*s.sys.racing_line, rcfg, s.total_cars);
    configure_race_director_checkpoints(s.sys.director, *s.sys.racing_line, /*is_cross_country=*/false);
  }
  std::printf("[FH2] dynamic-ai-grid: spawned championship field -> total_cars=%zu (pool=%zu loaded models)\n",
              s.total_cars, loaded_pool.size());
}

shift::games::fh2::Fh2CarEligibilityInput Fh2SessionDirector::build_eligibility_for_car(
    const shift::catalog::CatalogCar* cc) const {
  shift::games::fh2::Fh2CarEligibilityInput elig{};
  if (cc) {
    elig.pi = (cc->performance_index > 0) ? cc->performance_index : 750;
    elig.class_id = (cc->class_id > 0) ? cc->class_id : 4;
    elig.props.year = (cc->year > 0) ? uint32_t(cc->year) : 0u;
    elig.props.value = (cc->base_cost > 0) ? uint32_t(cc->base_cost) : 0u;
    elig.props.make = (cc->make_id > 0) ? uint16_t(cc->make_id) : 0u;
    elig.props.drive_type = (cc->drive_type_id > 0) ? uint8_t(cc->drive_type_id) : 0u;
  } else {
    elig.pi = 750;
    elig.class_id = 4;
  }
  return elig;
}

bool Fh2SessionDirector::setup_championship_route(GameSession& s) {
  if (s.showroom_mode || s.sys.vehicles.empty()) return false;
  const drive::Vec3 p0 = s.sys.vehicles[0]->position();
  const drive::Vec3 f0 = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  const double h0 = std::atan2(f0.x, f0.z);
  const race::GroundHeightSampler sampler = [&](double x, double z, double& hy) {
    return s.backend->collision().sample_height(x, z, hy);
  };

  int target_route = 0;
  int stg_laps = 3;
  if (fh2_session_ && fh2_session_->championship().is_active()) {
    auto& championship = fh2_session_->championship();
    if (s.catalog && championship.current_stage_index() == 0)
      championship.set_rival_names(race::load_freeroam_ai_player_names(
          s.catalog->visual_database(), [&s](const std::string& raw) { return s.resolve_localized_text(raw, {}); }));
    if (const auto* stg = championship.current_stage()) {
      if (stg->route_id > 0) target_route = stg->route_id;
      if (stg->laps > 0) stg_laps = stg->laps;
    }
  }
  if (s.smash_world_loaded) s.smash_world.set_active_route(target_route);
  if (s.backend && s.backend->active_route() != target_route) {
    const drive::Ground* pending_g = nullptr;
    bool swapped = false;
    (void)s.sys.gpu_host.poll_async_world_stream(pending_g, &swapped);
    if (pending_g) s.sys.ground = pending_g;
    s.sys.renderer.wait_idle();
    s.backend->set_active_route(target_route);
    if (s.backend->update_streaming(p0.x, p0.z, 500.0)) {
      if (const drive::Ground* cg = s.backend->collision().ground()) s.sys.ground = cg;
    }
    size_t ntris = 0, ntex = 0;
    std::string werr;
    (void)s.sys.gpu_host.upload_world(*s.backend, s.mat_profile, nullptr, s.vfs, ntris, ntex, werr);
    s.uploaded_world_gen = s.backend->visual_generation();
  }

  race::AiLineFile chosen_line{};
  std::string route_source;
  if (fh2_session_ && fh2_session_->championship().has_owt_route()) {
    race::AiLineFile cand = fh2_session_->championship().active_owt();
    if (race::validate_and_ground_owt(sampler, p0.x, p0.z, cand, 600.0)) {
      chosen_line = std::move(cand);
      route_source = "championship_owt";
    }
  }
  if (chosen_line.points.empty()) (void)probe_closest_owt_from_vfs(s.vfs, *s.backend, p0, chosen_line, route_source);
  if (chosen_line.points.empty()) {
    const traffic::Roads* roads_ptr =
        (fh2_session_ && fh2_session_->navigation().ready() && !fh2_session_->navigation().roads().roads().empty())
            ? &fh2_session_->navigation().roads()
            : nullptr;
    build_nav_fallback_owt(*s.backend, roads_ptr, p0, h0, chosen_line, route_source);
  }
  if (chosen_line.points.size() < 4u) return false;

  s.sys.owt_provider = std::make_unique<race::OwtRacingLineProvider>(std::move(chosen_line));
  s.sys.racing_line = s.sys.owt_provider.get();

  race::RaceRulesConfig rcfg{};
  rcfg.mode =
      s.sys.racing_line->is_closed_circuit() ? race::RaceModeKind::kCircuitRace : race::RaceModeKind::kPointToPoint;
  rcfg.total_laps = s.sys.racing_line->is_closed_circuit() ? uint32_t(std::clamp(stg_laps, 1, 10)) : 1u;
  s.sys.director.configure(*s.sys.racing_line, rcfg, s.total_cars);
  bool is_cc_route = false;
  if (fh2_session_ && fh2_session_->championship().is_active()) {
    const auto& ch = fh2_session_->championship();
    const std::string rname =
        lower_ascii(ch.definition().name + " " + (ch.current_stage() ? ch.current_stage()->name : std::string()));
    is_cc_route = (rname.find("cross") != std::string::npos || rname.find("country") != std::string::npos ||
                   rname.find("offroad") != std::string::npos || rname.find("rally") != std::string::npos);
  }
  configure_race_director_checkpoints(s.sys.director, *s.sys.racing_line, is_cc_route);

  race::Route route_xml{};
  has_race_start_line_ = false;
  s.sys.grid.clear();
  if (race::load_route(s.vfs, target_route, route_xml, "Anthem", "Ribbon_00")) {
    has_race_start_line_ = race::extract_route_start_line(route_xml, race_start_line_pos_, race_start_line_dir_);
    s.sys.grid = race::build_grid_from_route_slots(route_xml, s.total_cars, s.total_cars - 1u);
  }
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
    prof.skill = (i == 0) ? 0.96 : std::clamp(0.84 + double(i % 4) * 0.04, 0.78, 0.98);
    prof.preferred_lane = race::grid_lane_bias(s.sys.grid[i], s.sys.racing_line->ai_line());
    auto brain = std::make_unique<race::UnifiedSplineAiBrain>(*s.sys.racing_line, prof);
    brain->configure_for_vehicle(s.sys.vehicles[i]->params());
    s.sys.brains.push_back(std::move(brain));
    vptrs.push_back(s.sys.vehicles[i].get());
  }
  s.sys.director.step(vptrs, 1e-6);
  std::printf("[FH2] championship-route: source=%s route=%d pts=%zu len=%.1fm closed=%d laps=%u cars=%zu\n",
              route_source.c_str(), target_route, s.sys.racing_line->ai_line().points.size(),
              s.sys.racing_line->lap_length_m(), s.sys.racing_line->is_closed_circuit() ? 1 : 0, rcfg.total_laps,
              s.total_cars);
  return true;
}

void Fh2SessionDirector::clear_active_side_modes(GameSession& s) {
  intro_active_ = false;
  h2h_.cancel();
  if (traffic_host_) traffic_host_->set_hidden_drivatar(-1);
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

bool Fh2SessionDirector::start_championship_live(GameSession& s, int64_t champ_id) {
  if (!fh2_session_) return false;
  const auto* def = fh2_session_->catalog().find_championship(champ_id);
  if (!def && !fh2_session_->catalog().championships.empty()) def = &fh2_session_->catalog().championships.front();
  if (!def) return false;

  const auto* active_cc = s.catalog ? s.catalog->find_car_by_media(s.car_stats.media_name) : nullptr;
  const shift::games::fh2::Fh2CarEligibilityInput elig = build_eligibility_for_car(active_cc);
  const auto* bucket = fh2_session_->catalog().find_bucket(def->car_bucket_id);

  std::string elig_reason;
  bool bucket_fallback_used = false;
  bool started = false;
  if (!bucket || shift::games::fh2::check_car_bucket_eligibility(*bucket, elig, &elig_reason)) {
    std::string cerr;
    started = fh2_session_->start_championship(def->id, elig, &cerr);
    if (!started && !cerr.empty()) {
      board_toast_timer_ = 4.2f;
      board_toast_title_ = "CHAMPIONSHIP UNAVAILABLE";
      board_toast_detail_ = upper_ascii(cerr);
      return false;
    }
  } else {
    std::string owned_elig_label;
    if (s.catalog) {
      for (const auto& gc : fh2_session_->garage().cars) {
        for (const auto& cc : s.catalog->cars()) {
          if (int64_t(cc.id) != gc.car_id) continue;
          if (lower_ascii(cc.media_name) == lower_ascii(s.car_stats.media_name)) break;
          if (shift::games::fh2::check_car_bucket_eligibility(*bucket, build_eligibility_for_car(&cc), nullptr)) {
            owned_elig_label = s.resolve_car_label(cc.media_name);
            if (owned_elig_label.empty()) owned_elig_label = cc.media_name;
          }
          break;
        }
        if (!owned_elig_label.empty()) break;
      }
    }
    if (!owned_elig_label.empty()) {
      board_toast_timer_ = 4.8f;
      board_toast_title_ = "INELIGIBLE CAR FOR " + upper_ascii(bucket->name);
      board_toast_detail_ = "SWITCH TO " + upper_ascii(owned_elig_label) + " IN GARAGE TO ENTER";
      std::printf("[FH2] championship blocked by CarBuckets (%s): %s (owned eligible: %s)\n", bucket->name.c_str(),
                  elig_reason.c_str(), owned_elig_label.c_str());
      return false;
    }
    std::string cerr;
    started = fh2_session_->championship().start(*def, nullptr, elig, &s.vfs, &cerr);
    bucket_fallback_used = started;
  }
  if (!started) return false;

  clear_active_side_modes(s);
  champ_stage_awarded_ = false;
  champ_next_stage_ready_ = false;
  champ_last_completed_stage_ = 0;
  if (s.backend) s.backend->set_active_route(0);
  if (s.smash_world_loaded) s.smash_world.set_active_route(0);
  ensure_race_ai_grid(s, 8u);
  (void)setup_championship_route(s);
  if (!s.showroom_mode && s.sys.racing_line) {
    const auto* stg = fh2_session_->championship().current_stage();
    const uint32_t laps =
        s.sys.racing_line->is_closed_circuit() ? uint32_t(std::clamp(stg ? stg->laps : 3, 1, 10)) : 1u;
    s.sys.director.start_countdown(RaceFlowController::kCountdownDurationSec);
    s.sys.race_flow.start_race(stg ? stg->name : def->name, laps, uint64_t(stg ? stg->base_credits : 15000),
                               uint32_t(stg ? stg->base_xp : 2500), /*countdown=*/true);
  }
  if (bucket_fallback_used && bucket) {
    board_toast_timer_ = 4.6f;
    board_toast_title_ = "OPEN DIVISION FALLBACK  //  " + upper_ascii(bucket->name);
    board_toast_detail_ = "NO ELIGIBLE CAR OWNED (" + upper_ascii(elig_reason) + ") - ENTERING OPEN CLASS";
  }
  std::printf("[FH2] championship started: '%s' (stages=%zu, cars=%zu, fallback=%d)\n", def->name.c_str(),
              def->stages.size(), s.total_cars, bucket_fallback_used ? 1 : 0);
  return true;
}

bool Fh2SessionDirector::launch_next_championship_stage(GameSession& s) {
  if (!fh2_session_ || !fh2_session_->championship().is_active() ||
      fh2_session_->championship().is_championship_complete()) {
    champ_next_stage_ready_ = false;
    return false;
  }
  champ_next_stage_ready_ = false;
  champ_stage_awarded_ = false;
  ensure_race_ai_grid(s, 8u);
  if (!setup_championship_route(s)) return false;
  s.skid_sys.clear();
  s.prev_player_lap = 1u;
  s.prev_player_lap_s = 0.0;
  s.player_last_lap_s = 0.0;
  const auto& ch = fh2_session_->championship();
  if (!s.showroom_mode && s.sys.racing_line) {
    const auto* stg = ch.current_stage();
    const uint32_t laps =
        s.sys.racing_line->is_closed_circuit() ? uint32_t(std::clamp(stg ? stg->laps : 3, 1, 10)) : 1u;
    s.sys.director.start_countdown(RaceFlowController::kCountdownDurationSec);
    s.sys.race_flow.start_race(stg ? stg->name : ch.definition().name, laps, uint64_t(stg ? stg->base_credits : 15000),
                               uint32_t(stg ? stg->base_xp : 2500), /*countdown=*/true);
  }
  const int stg_num = std::min(int(ch.current_stage_index()) + 1, std::max(1, int(ch.total_stages())));
  const int stg_tot = std::max(1, int(ch.total_stages()));
  board_toast_timer_ = 3.8f;
  board_toast_title_ = "CHAMPIONSHIP STAGE " + std::to_string(stg_num) + "/" + std::to_string(stg_tot) + " STARTED";
  board_toast_detail_ = upper_ascii(ch.current_stage() ? ch.current_stage()->name : ch.definition().name);
  std::printf("[FH2] championship next stage launched: %d/%d '%s' (cars=%zu)\n", stg_num, stg_tot,
              ch.current_stage() ? ch.current_stage()->name.c_str() : ch.definition().name.c_str(), s.total_cars);
  return true;
}

bool Fh2SessionDirector::start_road_trip_live(GameSession& s, int hub_idx) {
  if (!fh2_session_ || s.sys.vehicles.empty()) return false;
  const auto& hubs = fh2_session_->catalog().hubs;
  if (hubs.empty()) return false;
  if (s.backend) s.backend->set_active_route(0);
  const int clamped_idx = std::clamp(hub_idx, 0, int(hubs.size()) - 1);
  (void)fh2_session_->start_road_trip(clamped_idx);
  const auto& hub = hubs[size_t(clamped_idx)];
  map_waypoint_active_ = true;
  map_waypoint_pos_ = hub.position;
  const drive::Vec3 p0 = s.sys.vehicles[0]->position();
  if (fh2_session_->navigation().ready()) {
    (void)fh2_session_->navigation().set_gps_destination(hub.position[0], hub.position[2],
                                                         traffic::GpsDestKind::kFestival, hub.display_name, p0.x, p0.z);
  }
  const std::string up_hub = upper_ascii(hub.display_name);
  board_toast_timer_ = 4.0f;
  board_toast_title_ = "HORIZON ROAD TRIP  ->  " + up_hub;
  board_toast_detail_ = "FOLLOW CYAN GPS RIBBON TO " + up_hub + " FESTIVAL HUB";
  std::printf("[FH2] roadtrip started -> hub=%s (idx=%d)\n", hub.display_name.c_str(), clamped_idx);
  return true;
}

bool Fh2SessionDirector::start_bucket_list_live_core(GameSession& s, int bl_id) {
  if (!fh2_session_ || s.sys.vehicles.empty()) return false;
  if (!fh2_session_->start_bucket_list(bl_id)) {
    if (!fh2_session_->start_bucket_list(1)) return false;
  }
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
  if (s.showroom_mode || !fh2_session_ || s.sys.vehicles.empty()) return false;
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
  (void)fh2_session_->start_head_to_head(chosen_id);

  const traffic::Roads* roads_ptr =
      (fh2_session_->navigation().ready() && !fh2_session_->navigation().roads().roads().empty())
          ? &fh2_session_->navigation().roads()
          : nullptr;
  std::vector<Fh2GpsPathSample> h2h_path;
  double unused_phase = 0.0;
  bool unused_used = false;
  sample_fh2_nav_forward_chain(roads_ptr, p0, std::sin(h0), std::cos(h0), false, 0.0, 0.0, 650.0, 10.0, h2h_path,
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
  audio_bridge_.trigger_freeroam_stinger(shift::games::fh2::Fh2FreeroamStinger::kH2hStart);
  map_waypoint_active_ = true;
  map_waypoint_pos_ = {fin_pos.x, fin_pos.y, fin_pos.z};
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
  std::vector<Fh2GpsPathSample> sd_path;
  double unused_phase = 0.0;
  bool unused_used = false;
  sample_fh2_nav_forward_chain(roads_ptr, p0, std::sin(h0), std::cos(h0), false, 0.0, 0.0, 804.67, 10.0, sd_path,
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
  h2h_.cancel();
  if (traffic_host_) traffic_host_->set_hidden_drivatar(-1);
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
