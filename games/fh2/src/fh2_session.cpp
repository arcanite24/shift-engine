#include "games/fh2/fh2_session.h"
#include <algorithm>
#include <cmath>
#include <iterator>
namespace shift::games::fh2 {
namespace {
constexpr double kMpsToMph = 2.2369362920544;
constexpr double kMphToKmh = 1.609344;
// DestinationEvents, DestinationEventSets and Rewards_EventCars, ordered by tour and destination.
constexpr int kTrophiesPerDestination = 4;
struct ShowcaseMilestone {
  int event_id, destination, prize_car, prize_class;
  double prize_pi;
};
constexpr ShowcaseMilestone kShowcaseMilestones[] = {
    {561, 1, 513, 0, 0.522825},
    {544, 2, 1494, 3, 0.710951},
    {92, 5, 1093, 0, 0.506257},
    {210, 9, 1683, 4, 0.767595},
};
// Indexed by Fh2OpeningStage, in career order.
constexpr const char* kOpeningStageNames[] = {
    "SplashIntros",     "PressStart",       "ToneVideo", "HuracanArrivalDrive",
    "StarterCarChoice", "RoadTripBriefing", "Completed",
};
constexpr const char* kOpeningVideos[] = {"Media/ui/Videos/splash_intros/Forza_Intro.wmv",
                                          "Media/ui/Videos/PressStart.wmv",
                                          "Media/ui/Videos/anthem/ToneVideo.wmv",
                                          "",
                                          "",
                                          "Media/ui/Videos/anthem/FestivalArrive.wmv"};
int class_id_from_letter(std::string_view letter) {
  if (letter == "D") return 1;
  if (letter == "C") return 2;
  if (letter == "B") return 3;
  if (letter == "A") return 4;
  if (letter == "S1") return 5;
  if (letter == "S2") return 6;
  if (letter == "X") return 7;
  return 3;
}
}  // namespace
const char* to_string(Fh2OpeningStage stage) {
  return kOpeningStageNames[std::min(size_t(stage), std::size(kOpeningStageNames) - 1)];
}
Fh2OpeningSequence::Fh2OpeningSequence() {
  starter_options_ = {
      Fh2StarterCarOption{"CHE_CamaroSS_69", "1969 Chevrolet Camaro SS Coupe", "Chevrolet", 1969, 524, "D", 289},
      Fh2StarterCarOption{"TOY_SupraRZ_98", "1998 Toyota Supra RZ", "Toyota", 1998, 650, "B", 461},
      Fh2StarterCarOption{"BMW_Z4_11", "2011 BMW Z4 sDrive35is", "BMW", 2011, 674, "A", 1218},
  };
}
void Fh2OpeningSequence::reset() {
  stage_ = Fh2OpeningStage::kSplashIntros;
  selected_starter_index_ = -1;
}
void Fh2OpeningSequence::mark_completed() {
  stage_ = Fh2OpeningStage::kCompleted;
}
std::string Fh2OpeningSequence::video_vpath_for_stage(Fh2OpeningStage stage) {
  return size_t(stage) < std::size(kOpeningVideos) ? kOpeningVideos[size_t(stage)] : "";
}
std::string Fh2OpeningSequence::active_video_vpath() const {
  return video_vpath_for_stage(stage_);
}
const Fh2StarterCarOption* Fh2OpeningSequence::selected_starter() const {
  const auto index = static_cast<size_t>(selected_starter_index_);
  return index < starter_options_.size() ? &starter_options_[index] : nullptr;
}
bool Fh2OpeningSequence::advance_stage() {
  if (stage_ >= Fh2OpeningStage::kCompleted) return false;
  stage_ = static_cast<Fh2OpeningStage>(static_cast<int>(stage_) + 1);
  return true;
}
bool Fh2OpeningSequence::select_starter_car(size_t idx, bool complete_immediately) {
  if (idx >= starter_options_.size() || is_completed()) return false;
  selected_starter_index_ = static_cast<int>(idx);
  stage_ = complete_immediately ? Fh2OpeningStage::kCompleted : Fh2OpeningStage::kRoadTripBriefing;
  return true;
}
std::vector<Fh2FnfCampaignEvent> build_fnf_campaign_events() {
  return {
      Fh2FnfCampaignEvent{0, "Tej's Call: Charger Delivery", "DOD_ChargerRT_70_FnF",
                          "Drive the 1970 Dodge Charger R/T to Tej's Nice garage", 15000, false},
      Fh2FnfCampaignEvent{1, "Street Sprint: Supra Showdown", "TOY_Supra_98_FnF",
                          "Win the coastal street sprint in the 1998 Toyota Supra", 18000, false},
      Fh2FnfCampaignEvent{2, "Muscle Run: Road Runner", "PLY_RoadRunner_70_FnF",
                          "Outrun the rival crew in the 1970 Plymouth Road Runner", 20000, false},
      Fh2FnfCampaignEvent{3, "Midnight Skyline: GT-R", "NIS_GTR_12_FnF",
                          "Beat the Saint-Martin street circuit in the 2012 Nissan GT-R", 22000, false},
      Fh2FnfCampaignEvent{4, "Canyon Clash: Plymouth Cuda", "PLY_Cuda_70_FnF",
                          "Conquer the Sisteron mountain sprint in the 1970 Plymouth Cuda", 25000, false},
      Fh2FnfCampaignEvent{5, "Off-Road Rescue: Wrangler", "JEE_Wrangler_13_FnF",
                          "Run cross-country through the vineyards in the 2013 Jeep Wrangler Unlimited", 28000, false},
      Fh2FnfCampaignEvent{6, "Riviera Pursuit: Ghibli S", "MAS_GhibliS_14_FnF",
                          "Clear the coastal pursuit in the 2014 Maserati Ghibli S", 30000, false},
      Fh2FnfCampaignEvent{7, "Modern Muscle: 2015 Charger", "DOD_ChargerRT_15_FnF",
                          "Defeat the Nice highway racers in the 2015 Dodge Charger R/T", 35000, false},
      Fh2FnfCampaignEvent{8, "Airstrip Drag: Challenger R/T", "DOD_ChallengerRT_15_FnF",
                          "Win the airstrip showdown in the 2015 Dodge Challenger R/T", 40000, false},
      Fh2FnfCampaignEvent{9, "Horizon Finale: Veyron Heist", "BUG_VeyronSS_11_FnF",
                          "Beat the cargo plane finale in the 2011 Bugatti Veyron Super Sport", 100000, false},
  };
}
bool Fh2OpenWorldSession::init(const shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& state_root,
                               std::string* error) {
  initialized_ = false;
  has_loaded_save_ = false;
  arrived_at_festival_ = false;
  flow_stage_ = 0u;
  active_hub_.clear();
  active_paint_rgb_ = {-1.0f, -1.0f, -1.0f};
  last_pos_ = Fh2Catalog::kFestivalHubAnchor;
  last_heading_ = 0.0;
  tod_hour_ = -1.0f;
  vfs_ = &vfs;
  state_root_ = state_root;
  photographed_cars_.clear();
  completed_finales_.clear();
  session_time_s_ = 0.0;
  skill_song_active_ = false;
  active_skill_chain_pts_ = 0;
  active_skill_chain_mult_ = 1.0;
  skill_chain_idle_s_ = 0.0;
  has_last_pos_ = false;
  speed_zone_active_ = false;
  active_speed_zone_name_.clear();
  active_speed_zone_avg_kmh_ = 0.0;
  last_speed_event_label_.clear();
  last_speed_event_kmh_ = 0.0;
  last_speed_event_is_pb_ = false;
  last_road_discovered_name_.clear();
  last_speed_events_.clear();
  last_road_events_.clear();
  if (!catalog_.load_from_vfs(vfs, error)) return false;
  std::string nav_err;
  (void)navigation_.load_from_vfs(vfs, 2014, &nav_err);
  if (navigation_.ready() && !catalog_.speed_activities.zones.empty()) {
    freeroam::refine_speed_zone_paths(catalog_.speed_activities, navigation_.gps_solver());
  }
  road_trip_.init(catalog_.hubs, 6);
  bucket_list_.init(catalog_.bucket_lists);
  completed_showcases_.clear();
  won_showcases_.clear();
  car_challenges_.init(catalog_.car_challenges, catalog_.named_locations);
  progression_.init(catalog_, 0x464832575350494EULL);
  collectibles_.init(catalog_, navigation_.ready() ? &navigation_.nav() : nullptr);
  car_meets_.init(catalog_.hubs, &vfs);
  garage_ = garage::Garage{};
  car_tunes_.clear();
  opening_.reset();
  edition_ = detect_fh2_edition(vfs);
  if (edition_ == Fh2EditionKind::kFastAndFurious) {
    fnf_events_ = build_fnf_campaign_events();
    active_car_media_ = fnf_events_.front().hero_car_media;
  } else {
    fnf_events_.clear();
    active_car_media_ = "LAM_Huracan_15";
  }
  if (!catalog_.hubs.empty()) last_pos_ = catalog_.hubs.front().position;
  if (!state_root_.empty()) {
    Fh2SaveState loaded;
    std::string load_err;
    if (load_fh2_state(state_root_, loaded, &load_err)) {
      apply_save_state(loaded);
      has_loaded_save_ = true;
    } else if (!load_err.empty()) {
      if (error) *error = load_err;
      return false;
    }
  }
  if (garage_.cars.empty()) {
    (void)garage::award_prize_car(garage_, 2001, 0.86, 5, 0, {}, nullptr, true);
  }
  initialized_ = true;
  return true;
}
void Fh2OpenWorldSession::apply_save_state(const Fh2SaveState& s) {
  active_car_media_ = s.active_car_media;
  arrived_at_festival_ = s.arrived_at_festival;
  flow_stage_ = s.flow_stage;
  active_hub_ = s.active_hub;
  active_paint_rgb_ = s.active_paint_rgb;
  tod_hour_ = s.tod_hour;
  if (s.selected_starter_index >= 0) {
    (void)opening_.select_starter_car(static_cast<size_t>(s.selected_starter_index), false);
  }
  if (s.opening_completed) opening_.mark_completed();
  last_pos_ = s.position;
  last_heading_ = s.heading_rad;
  has_last_pos_ = true;
  progression_.restore_state(s.credits, s.driver_xp, s.driver_level, s.wristband_tier, s.skill_points,
                             s.skill_point_progress, s.perks_mask, s.pending_wheelspins, s.wheelspin_rng_state,
                             s.wheelspins_spun, s.sponsor_progress, s.sponsor_claimed);
  auto completed = s.completed_championships;
  for (const auto& def : catalog_.championships)
    if (def.is_finale && completed.erase(def.id)) completed_finales_.insert(def.id);
  road_trip_.restore_state(s.road_trip, s.hubs, completed, s.won_championships);
  if (s.road_trip.active && !s.road_trip.convoy_arrived) (void)start_road_trip(s.road_trip.active_hub_index);
  bucket_list_.set_completed_ids(s.completed_bucket_lists);
  completed_showcases_ = s.completed_showcases;
  won_showcases_ = s.won_showcases;
  completed_showcases_.insert(won_showcases_.begin(), won_showcases_.end());
  car_challenges_.set_completed_map(s.completed_car_challenges);
  if (!s.bonus_boards_smashed.empty()) collectibles_.set_board_smashed_flags(s.bonus_boards_smashed);
  collectibles_.set_barn_states(s.barns, s.total_distance_m);
  if (auto* tracker = collectibles_.speed_tracker()) tracker->load_records(s.speed_traps, s.speed_zones);
  if (s.road_discovery_nodes > 0 && !s.road_discovery_words.empty()) {
    collectibles_.road_discovery().load_words(s.road_discovery_nodes, s.road_discovery_words);
  }
  garage_ = s.garage;
  if (auto* car = garage_.find(garage_.selected);
      car && std::ranges::all_of(active_paint_rgb_, [](float v) { return v >= 0.0f && v <= 1.0f; })) {
    car->slots.try_emplace("ShellPaintR", std::lround(active_paint_rgb_[0] * 1000.0f));
    car->slots.try_emplace("ShellPaintG", std::lround(active_paint_rgb_[1] * 1000.0f));
    car->slots.try_emplace("ShellPaintB", std::lround(active_paint_rgb_[2] * 1000.0f));
  }
  car_tunes_ = s.car_tunes;
}
void Fh2OpenWorldSession::step(double dt, const drive::Vehicle& vehicle, bool skill_song_active,
                               bool freeze_pose_tracking) {
  step(dt, vehicle, 0.0, 0.0, 0, false, skill_song_active, freeze_pose_tracking);
}
void Fh2OpenWorldSession::step(double dt, const drive::Vehicle& vehicle, double skill_score_delta,
                               double drift_score_delta, int near_miss_delta, bool off_road, bool skill_song_active,
                               bool freeze_pose_tracking) {
  Fh2VehicleInput in{};
  const drive::Vec3 pos = vehicle.position();
  const drive::Vec3 vel = vehicle.velocity();
  const drive::Vec3 fwd = drive::rotate(vehicle.orientation(), {0.0, 0.0, 1.0});
  in.position = {pos.x, pos.y, pos.z};
  in.velocity = {vel.x, vel.y, vel.z};
  in.heading_rad = std::atan2(fwd.x, fwd.z);
  in.speed_mps = std::fabs(vehicle.speed());
  in.gear = vehicle.gear();
  int wheels_touching = 0;
  double max_slip = 0.0;
  for (const auto& w : vehicle.wheels()) {
    if (w.contact) ++wheels_touching;
    max_slip = std::max(max_slip, std::fabs(w.slip_angle));
  }
  in.in_air = (wheels_touching == 0);
  in.is_drifting = (in.speed_mps > 8.0 && max_slip > 1.2) || (drift_score_delta > 0.0);
  in.collided = (vehicle.body_contact_force() > 25000.0);
  in.off_road = off_road;
  in.skill_score_delta = skill_score_delta;
  in.drift_score_delta = drift_score_delta;
  in.near_miss_delta = near_miss_delta;
  step(dt, in, skill_song_active, freeze_pose_tracking);
}
void Fh2OpenWorldSession::step(double dt, const Fh2VehicleInput& in, bool skill_song_active,
                               bool freeze_pose_tracking) {
  if (!initialized_ || dt < 0.0) return;
  const double prev_x = has_last_pos_ ? last_pos_[0] : in.position[0];
  const double prev_z = has_last_pos_ ? last_pos_[2] : in.position[2];
  const double dist_delta =
      has_last_pos_ && !freeze_pose_tracking ? std::hypot(in.position[0] - prev_x, in.position[2] - prev_z) : 0.0;
  session_time_s_ += dt;
  skill_song_active_ = skill_song_active;
  if (!freeze_pose_tracking) {
    last_pos_ = in.position;
    last_heading_ = in.heading_rad;
    has_last_pos_ = true;
  }
  if (navigation_.ready()) {
    if (external_traffic_host_) {
      if (navigation_.gps_navigator().active()) {
        (void)navigation_.gps_navigator().update(in.position[0], in.position[2], in.heading_rad,
                                                 std::fabs(in.speed_mps), dt);
      }
    } else {
      const traffic::P3 p{in.position[0], in.position[1], in.position[2]};
      const traffic::P3 v{in.velocity[0], in.velocity[1], in.velocity[2]};
      const auto nav_res = navigation_.step(dt, session_time_s_, p, v, in.heading_rad, in.speed_mps, in.player_pi);
      last_traffic_count_ = nav_res.active_traffic_cars;
      last_drivatar_count_ = nav_res.active_drivatars;
      if (nav_res.h2h_finished && nav_res.h2h_result.won) {
        progression_.add_credits(nav_res.h2h_result.payout_credits, true);
        (void)progression_.add_xp(nav_res.h2h_result.driver_xp, true);
        (void)progression_.record_sponsor_action("h2h", 1);
      }
    }
  }
  if (road_trip_.state().active) {
    const traffic::P3 p{in.position[0], in.position[1], in.position[2]};
    if (road_trip_.update_convoy(p, navigation_.ready() ? &navigation_ : nullptr)) {
      (void)progression_.add_xp(1500, true);
    }
  }
  const auto col_res = collectibles_.step(dt, session_time_s_, prev_x, prev_z, in.position, in.speed_mps, dist_delta,
                                          in.off_road, in.heading_rad, /*has_heading=*/true);
  last_speed_events_ = col_res.speed_events;
  last_road_events_ = col_res.road_events;
  if (col_res.xp_awarded > 0) {
    (void)progression_.add_xp(col_res.xp_awarded, true);
  }
  if (!col_res.boards_smashed.empty()) {
    (void)progression_.record_sponsor_action("boards", static_cast<int>(col_res.boards_smashed.size()));
  }
  for (const auto& sev : col_res.speed_events) {
    if (sev.kind == freeroam::SpeedActivityEvent::kTrapTriggered) {
      last_speed_event_label_ = sev.label;
      last_speed_event_kmh_ = sev.speed_mph * kMphToKmh;
      last_speed_event_is_pb_ = sev.is_new_pb;
    } else if (sev.kind == freeroam::SpeedActivityEvent::kZoneEntered) {
      speed_zone_active_ = true;
      active_speed_zone_name_ = sev.label;
      active_speed_zone_avg_kmh_ = sev.speed_mph * kMphToKmh;
    } else if (sev.kind == freeroam::SpeedActivityEvent::kZoneCompleted) {
      speed_zone_active_ = false;
      active_speed_zone_name_.clear();
      active_speed_zone_avg_kmh_ = 0.0;
      last_speed_event_label_ = sev.label;
      last_speed_event_kmh_ = sev.speed_mph * kMphToKmh;
      last_speed_event_is_pb_ = sev.is_new_pb;
    } else if (sev.kind == freeroam::SpeedActivityEvent::kZoneCancelled) {
      speed_zone_active_ = false;
      active_speed_zone_name_.clear();
      active_speed_zone_avg_kmh_ = 0.0;
    }
  }
  if (const auto* st = collectibles_.speed_tracker()) {
    const auto shud = st->hud(session_time_s_);
    if (shud.zone_active) {
      speed_zone_active_ = true;
      active_speed_zone_name_ = shud.active_zone_id;
      if (shud.live_avg_mph > 0.0) {
        active_speed_zone_avg_kmh_ = shud.live_avg_mph * kMphToKmh;
      }
    } else {
      speed_zone_active_ = false;
      active_speed_zone_name_.clear();
      active_speed_zone_avg_kmh_ = 0.0;
    }
  }
  for (const auto& rev : col_res.road_events) {
    if (!rev.road_name.empty()) {
      last_road_discovered_name_ = rev.road_name;
    }
  }
  step_challenges(dt, in);
}
void Fh2OpenWorldSession::step_challenges(double dt, const Fh2VehicleInput& in) {
  const double effective_skill_delta =
      (in.skill_score_delta > 0.0) ? in.skill_score_delta : std::max(0.0, in.drift_score_delta);
  if (in.collided) {
    active_skill_chain_pts_ = 0;
    active_skill_chain_mult_ = 1.0;
    skill_chain_idle_s_ = 0.0;
  } else if (effective_skill_delta > 0.0) {
    active_skill_chain_pts_ += static_cast<int64_t>(std::llround(effective_skill_delta));
    active_skill_chain_mult_ =
        std::min(5.0 + progression_.perks().skill_chain_multiplier_bonus(), active_skill_chain_mult_ + 0.25);
    skill_chain_idle_s_ = 0.0;
  } else if (active_skill_chain_pts_ > 0) {
    skill_chain_idle_s_ += dt;
    if (skill_chain_idle_s_ >= 4.0) {
      (void)progression_.bank_skill_chain(active_skill_chain_pts_, active_skill_chain_mult_, skill_song_active_);
      (void)progression_.record_sponsor_action("skills", 1);
      active_skill_chain_pts_ = 0;
      active_skill_chain_mult_ = 1.0;
      skill_chain_idle_s_ = 0.0;
    }
  }
  if (bucket_list_.is_active()) {
    Fh2BucketListSample sample{};
    sample.dt = dt;
    sample.position = in.position;
    sample.speed_mph = in.speed_mps * kMpsToMph;
    sample.skill_score_delta = effective_skill_delta;
    sample.drift_score_delta = std::max(0.0, in.drift_score_delta);
    sample.near_miss_delta = std::max(0, in.near_miss_delta);
    Fh2BucketListOutcome out{};
    const auto status = bucket_list_.step(sample, &out);
    if (status == Fh2BucketListStatus::kPassed) {
      progression_.add_credits(out.credits_awarded, true);
      (void)progression_.add_xp(out.xp_awarded, true);
      if (out.newly_completed) {
        (void)progression_.record_sponsor_action("bucket_lists", 1);
      }
    }
  }
  if (car_challenges_.active_challenge_count() > 0) {
    freeroam::club::Signal sig{};
    sig.time = session_time_s_;
    sig.speed_mph = in.speed_mps * kMpsToMph;
    sig.gear = in.gear;
    sig.in_air = in.in_air;
    sig.is_drifting = in.is_drifting;
    sig.collided = in.collided;
    sig.x = in.position[0];
    sig.z = in.position[2];
    sig.skill_points = static_cast<double>(active_skill_chain_pts_) * active_skill_chain_mult_;
    for (const auto& ev : last_speed_events_) {
      if (ev.kind == freeroam::SpeedActivityEvent::kTrapTriggered ||
          ev.kind == freeroam::SpeedActivityEvent::kZoneCompleted) {
        freeroam::club::SpeedCameraHit hit{};
        hit.is_zone = (ev.kind == freeroam::SpeedActivityEvent::kZoneCompleted);
        hit.name = ev.id;
        hit.speed_mph = ev.speed_mph;
        sig.speed_cameras.push_back(std::move(hit));
      }
    }
    const auto passed = car_challenges_.step(sig);
    if (!passed.empty()) {
      (void)progression_.add_xp(static_cast<int>(passed.size()) * 1500, true);
    }
  }
}
bool Fh2OpenWorldSession::select_owned_car(int64_t car_id) {
  const auto car = std::ranges::find(garage_.cars, car_id, &garage::Car::car_id);
  if (car == garage_.cars.end()) return false;
  garage_.selected = car->id;
  active_paint_rgb_ = {-1.0f, -1.0f, -1.0f};
  const auto r = car->slots.find("ShellPaintR"), g = car->slots.find("ShellPaintG"), b = car->slots.find("ShellPaintB");
  if (r != car->slots.end() && g != car->slots.end() && b != car->slots.end())
    active_paint_rgb_ = {std::clamp(float(r->second) * 0.001f, 0.0f, 1.0f),
                         std::clamp(float(g->second) * 0.001f, 0.0f, 1.0f),
                         std::clamp(float(b->second) * 0.001f, 0.0f, 1.0f)};
  return true;
}
bool Fh2OpenWorldSession::save(std::string* error) {
  if (state_root_.empty()) {
    if (error) *error = "state_root is empty";
    return false;
  }
  return save_fh2_state(state_root_, export_save_state(), error);
}
Fh2SaveState Fh2OpenWorldSession::export_save_state() const {
  Fh2SaveState s{};
  s.active_car_media = active_car_media_;
  s.arrived_at_festival = arrived_at_festival_;
  s.opening_completed = opening_.is_completed();
  s.flow_stage = flow_stage_;
  s.selected_starter_index = opening_.selected_starter_index();
  s.active_hub = active_hub_;
  s.active_paint_rgb = active_paint_rgb_;
  s.tod_hour = tod_hour_;
  s.position = last_pos_;
  s.heading_rad = last_heading_;
  s.total_distance_m = collectibles_.total_distance_m();
  s.credits = progression_.credits();
  s.driver_xp = progression_.driver_xp();
  s.driver_level = progression_.driver_level();
  s.wristband_tier = progression_.wristband_tier();
  s.skill_points = progression_.skill_points();
  s.skill_point_progress = progression_.skill_point_progress();
  s.perks_mask = progression_.perks().unlocked_mask();
  s.pending_wheelspins = progression_.pending_wheelspins();
  s.wheelspin_rng_state = progression_.wheelspin_rng_state();
  s.wheelspins_spun = progression_.wheelspins_spun();
  s.road_trip = road_trip_.state();
  s.hubs = road_trip_.hub_progress();
  s.completed_championships = road_trip_.completed_championship_ids();
  s.completed_championships.insert(completed_finales_.begin(), completed_finales_.end());
  s.won_championships = road_trip_.won_championship_ids();
  s.completed_bucket_lists = bucket_list_.completed_ids();
  s.completed_showcases = completed_showcases_;
  s.won_showcases = won_showcases_;
  s.completed_car_challenges = car_challenges_.completed_map();
  s.sponsor_progress = progression_.sponsor_progress();
  s.sponsor_claimed = progression_.sponsor_claimed();
  s.bonus_boards_smashed = collectibles_.board_smashed_flags();
  s.barns = collectibles_.barn_states();
  if (collectibles_.speed_tracker()) {
    s.speed_traps = collectibles_.speed_tracker()->save_traps();
    s.speed_zones = collectibles_.speed_tracker()->save_zones();
  }
  s.road_discovery_nodes = collectibles_.road_discovery().node_count();
  s.road_discovery_words = collectibles_.road_discovery().words();
  s.garage = garage_;
  s.car_tunes = car_tunes_;
  return s;
}
Fh2HudSummary Fh2OpenWorldSession::hud_summary() const {
  Fh2HudSummary hud{};
  hud.credits = progression_.credits();
  hud.driver_xp = progression_.driver_xp();
  hud.driver_level = progression_.driver_level();
  hud.wristband_tier = progression_.wristband_tier();
  hud.wristband_name = progression_.wristband_name();
  hud.skill_points = progression_.skill_points();
  hud.pending_wheelspins = progression_.pending_wheelspins();
  hud.perks_unlocked = progression_.perks().unlocked_count();
  hud.skill_song_active = skill_song_active_;
  if (const auto* hub = road_trip_.active_hub()) hud.active_hub_name = hub->display_name;
  hud.road_trip_active = road_trip_.state().active;
  hud.road_trip_distance_m = road_trip_.state().distance_remaining_m;
  hud.hubs_visited = road_trip_.visited_hub_count();
  hud.total_hubs = static_cast<int>(road_trip_.hubs().size());
  hud.championships_completed = road_trip_.total_championships_completed();
  hud.finale_unlocked = road_trip_.state().finale_unlocked;
  hud.finale_won = road_trip_.state().finale_won;
  hud.championship_active = championship_.is_active();
  if (championship_.is_active()) {
    hud.active_championship_name = championship_.definition().name;
    hud.active_stage_index = static_cast<int>(championship_.current_stage_index());
    hud.total_stages = static_cast<int>(championship_.total_stages());
  }
  hud.bucket_list_active = bucket_list_.is_active();
  if (const auto* bl = bucket_list_.active_def()) {
    hud.active_bucket_list_name = bl->name;
    hud.bucket_list_time_remaining_s = bucket_list_.time_remaining_s();
  }
  hud.bucket_lists_completed = static_cast<int>(bucket_list_.completed_count());
  hud.bucket_lists_total = static_cast<int>(bucket_list_.total_count());
  hud.bonus_boards_smashed = collectibles_.boards_smashed();
  hud.bonus_boards_total = collectibles_.total_boards();
  hud.fast_travel_boards_smashed = collectibles_.fast_travel_boards_smashed();
  hud.fast_travel_boards_total = collectibles_.fast_travel_boards_total();
  hud.fast_travel_cost_cr = fast_travel_cost_cr();
  hud.fast_travel_anywhere = progression_.perks().fast_travel_anywhere();
  hud.barns_found = collectibles_.barns_found_count();
  hud.barns_collected = collectibles_.barns_collected_count();
  hud.barns_total = collectibles_.total_barns();
  hud.roads_discovered = collectibles_.road_discovery().discovered_count();
  hud.roads_total = collectibles_.road_discovery().total_roads();
  hud.last_road_discovered_name = last_road_discovered_name_;
  if (collectibles_.speed_tracker()) {
    hud.speed_traps_completed = collectibles_.speed_tracker()->traps_completed();
    hud.speed_zones_completed = collectibles_.speed_tracker()->zones_completed();
    hud.speed_traps_cleared = hud.speed_traps_completed;
    hud.speed_zones_cleared = hud.speed_zones_completed;
  }
  hud.speed_zone_active = speed_zone_active_;
  hud.active_speed_zone_name = active_speed_zone_name_;
  hud.active_speed_zone_avg_kmh = active_speed_zone_avg_kmh_;
  hud.last_speed_event_label = last_speed_event_label_;
  hud.last_speed_event_kmh = last_speed_event_kmh_;
  hud.last_speed_event_is_pb = last_speed_event_is_pb_;
  hud.championship_trophies = road_trip_.championship_trophies();
  if (navigation_.ready()) {
    hud.gps_active = navigation_.gps_navigator().active();
    hud.gps_distance_m = navigation_.gps_navigator().guidance().dist_to_dest_m;
    hud.gps_destination = navigation_.gps_navigator().guidance().dest_label;
    hud.h2h_active = navigation_.drivatars() && navigation_.drivatars()->h2h_active();
    hud.active_traffic_count = last_traffic_count_;
    hud.active_drivatar_count = last_drivatar_count_;
  }
  hud.in_car_meet = car_meets_.in_car_meet();
  hud.car_meet_hub = car_meets_.active_hub_key();
  hud.opening_stage = opening_.stage();
  hud.edition = edition_;
  hud.fnf_events_completed = static_cast<int>(fnf_completed_count());
  hud.fnf_events_total = static_cast<int>(fnf_events_.size());
  return hud;
}

void Fh2OpenWorldSession::start_opening_sequence() {
  opening_.reset();
  active_car_media_ = opening_.cover_car_media();
  last_pos_ = Fh2Catalog::kFestivalHubAnchor;
  last_heading_ = 0.0;
  has_last_pos_ = true;
}

bool Fh2OpenWorldSession::select_starter_car(size_t idx, bool auto_start_road_trip) {
  const auto& options = opening_.starter_options();
  return idx < options.size() && select_starter_car_with_id(idx, options[idx].car_id, auto_start_road_trip);
}

bool Fh2OpenWorldSession::select_starter_car_with_id(size_t idx, int32_t db_car_id, bool auto_start_road_trip) {
  if (db_car_id <= 0 || !opening_.select_starter_car(idx, true)) {
    return false;
  }
  const Fh2StarterCarOption* chosen = opening_.selected_starter();
  if (!chosen) return false;
  const double raw_pi = static_cast<double>(chosen->pi) / 1000.0;
  const int class_id = class_id_from_letter(chosen->class_letter);
  (void)garage::award_prize_car(garage_, db_car_id, raw_pi, class_id, 0, {}, nullptr, true);
  active_car_media_ = chosen->media_name;
  // Kick off the initial Horizon Road Trip to Nice.
  const auto& hubs = road_trip_.hubs();
  if (auto_start_road_trip && !hubs.empty()) {
    const auto nice = std::ranges::find_if(hubs, [](const Fh2DestinationHub& hub) { return hub.key == "nice"; });
    (void)start_road_trip(nice == hubs.end() ? 0 : static_cast<int>(nice - hubs.begin()));
  }
  return true;
}

bool Fh2OpenWorldSession::complete_fnf_event(int idx) {
  if (idx < 0 || static_cast<size_t>(idx) >= fnf_events_.size()) return false;
  auto& ev = fnf_events_[static_cast<size_t>(idx)];
  if (ev.completed) return false;
  ev.completed = true;
  if (ev.reward_cr > 0) progression_.add_credits(ev.reward_cr, true);
  (void)progression_.add_xp(2500, true);
  active_car_media_ = ev.hero_car_media;
  const int64_t hero_car_id = 9000 + static_cast<int64_t>(idx);
  if (!select_owned_car(hero_car_id))
    (void)garage::award_prize_car(garage_, hero_car_id, 0.78, 5, 0, {}, nullptr, true);
  return true;
}
size_t Fh2OpenWorldSession::fnf_completed_count() const {
  return static_cast<size_t>(std::ranges::count(fnf_events_, true, &Fh2FnfCampaignEvent::completed));
}

bool Fh2OpenWorldSession::fnf_campaign_completed() const {
  return !fnf_events_.empty() && fnf_completed_count() == fnf_events_.size();
}

bool Fh2OpenWorldSession::start_road_trip(int hub_idx) {
  const traffic::P3 p{last_pos_[0], last_pos_[1], last_pos_[2]};
  return road_trip_.start_road_trip(hub_idx, p, navigation_.ready() ? &navigation_ : nullptr);
}

size_t Fh2OpenWorldSession::record_photo(const std::vector<int>& car_ids) {
  const size_t before = photographed_cars_.size();
  for (const int id : car_ids)
    if (id > 0) photographed_cars_.insert(id);
  const size_t added = photographed_cars_.size() - before;
  const size_t milestones = photographed_cars_.size() / 10 - before / 10;
  if (added > 0) progression_.add_credits(1000 * int64_t(added) + 10000 * int64_t(milestones), false);
  if (milestones > 0) (void)progression_.add_xp(1000 * int(milestones), false);
  return added;
}

bool Fh2OpenWorldSession::start_bucket_list(int id) {
  return bucket_list_.start(id);
}

bool Fh2OpenWorldSession::showcase_unlocked(int event_id) const {
  if (showcase_completed(event_id)) return true;
  if (!opening_.is_completed()) return false;
  const auto milestone = std::ranges::find(kShowcaseMilestones, event_id, &ShowcaseMilestone::event_id);
  if (milestone != std::end(kShowcaseMilestones))
    return road_trip_.state().road_trips_completed >= milestone->destination ||
           road_trip_.total_championships_won() >= kTrophiesPerDestination * (milestone->destination - 1);
  const std::string_view hub = event_id == 560 ? "montellino" : event_id == 562 ? "saint_martin" : "";
  return !hub.empty() && std::ranges::any_of(road_trip_.hub_progress(), [hub](const Fh2HubProgress& progress) {
    return progress.visited && progress.key == hub;
  });
}

std::pair<int64_t, int> Fh2OpenWorldSession::complete_showcase(int event_id, bool won, int64_t reward_cr,
                                                               int reward_xp) {
  if (event_id <= 0 || won_showcases_.contains(event_id)) return {};
  const bool first_finish = completed_showcases_.insert(event_id).second;
  if (!won && !first_finish) return {};
  if (won) {
    won_showcases_.insert(event_id);
    const auto prize = std::ranges::find(kShowcaseMilestones, event_id, &ShowcaseMilestone::event_id);
    if (prize != std::end(kShowcaseMilestones))
      (void)garage::award_prize_car(garage_, prize->prize_car, prize->prize_pi, prize->prize_class, 1, {}, nullptr,
                                    false);
  }
  const int64_t credits = won ? reward_cr - (first_finish ? 0 : reward_cr / 4) : reward_cr / 4;
  const int xp = won ? reward_xp - (first_finish ? 0 : reward_xp / 4) : reward_xp / 4;
  progression_.add_credits(credits, true);
  (void)progression_.add_xp(xp, true);
  return {credits, xp};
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
  if (!championship_.start(*def, bucket, player_car, vfs_, error)) return false;
  championship_.set_finale_replay(def->is_finale &&
                                  (road_trip_.state().finale_won || road_trip_.won_championship_ids().contains(id)));
  return true;
}

Fh2StagePayout Fh2OpenWorldSession::complete_championship_stage(int player_place, const std::vector<int>& ai_places) {
  const auto payout = championship_.complete_current_stage(
      player_place, ai_places, progression_.perks().credits_multiplier(), progression_.perks().xp_multiplier(), vfs_);
  if (payout.credits > 0) progression_.add_credits(payout.credits, false);
  if (payout.xp > 0) (void)progression_.add_xp(payout.xp, false);
  return payout;
}

bool Fh2OpenWorldSession::advance_championship_stage() {
  return championship_.advance_to_next_stage(vfs_);
}

Fh2ChampionshipOutcome Fh2OpenWorldSession::finalize_championship() {
  const auto out =
      championship_.finalize(progression_.perks().credits_multiplier(), progression_.perks().xp_multiplier());
  if (out.finished) {
    if (out.bonus_credits > 0) progression_.add_credits(out.bonus_credits, false);
    if (out.bonus_xp > 0) (void)progression_.add_xp(out.bonus_xp, false);
    const bool first_finish =
        out.is_finale ? completed_finales_.insert(out.championship_id).second && !road_trip_.state().finale_won
                      : !road_trip_.completed_championship_ids().contains(out.championship_id);
    road_trip_.record_championship_result(out);
    (void)progression_.refresh_wristband(road_trip_.total_championships_completed());
    if (first_finish) (void)progression_.record_sponsor_action("championships", 1);
  }
  return out;
}

bool Fh2OpenWorldSession::start_head_to_head(uint32_t car_id) {
  if (!navigation_.ready()) return false;
  const traffic::P3 p{last_pos_[0], last_pos_[1], last_pos_[2]};
  return navigation_.start_head_to_head(p, last_heading_, session_time_s_, car_id);
}

bool Fh2OpenWorldSession::enter_car_meet(std::string_view hub_key) {
  return car_meets_.enter_car_meet(hub_key, vfs_);
}

void Fh2OpenWorldSession::leave_car_meet() {
  car_meets_.leave_car_meet();
}
int64_t Fh2OpenWorldSession::fast_travel_cost_cr() const {
  return collectibles_.fast_travel_cost();
}

bool Fh2OpenWorldSession::can_fast_travel(bool is_hub) const {
  return is_hub || progression_.perks().fast_travel_anywhere();
}

bool Fh2OpenWorldSession::fast_travel_to(const std::array<double, 3>& dest, bool is_hub, std::string* error) {
  if (!can_fast_travel(is_hub)) {
    if (error) *error = "Fast Travel Anywhere perk required for non-hub destinations";
    return false;
  }
  const int64_t cost = fast_travel_cost_cr();
  if (!progression_.spend_credits(cost)) {
    if (error) *error = "Insufficient credits for Fast Travel";
    return false;
  }
  last_pos_ = dest;
  has_last_pos_ = true;
  return true;
}
bool Fh2OpenWorldSession::cancel_active_speed_zone() {
  const bool was_active = speed_zone_active_;
  if (auto* st = collectibles_.speed_tracker()) st->cancel_active();
  speed_zone_active_ = false;
  active_speed_zone_name_.clear();
  active_speed_zone_avg_kmh_ = 0.0;
  return was_active;
}
}  // namespace shift::games::fh2
