#include "titles/fh2/fh2_world_fx.h"

#include <algorithm>
#include <cmath>

#include "drive/contact.h"
#include "games/fh2/fh2_session.h"
#include "games/fh2/fh2_showcases.h"
#include "render/scene_types.h"
#include "shift/core/string_utils.h"
#include "traffic/roads.h"
#include "ui.h"
#include "world/smashables.h"
#include "world/vfx.h"
#include "world/world_backend.h"

namespace carview {

bool fh2_perks_has_extra_life(const shift::games::fh2::Fh2OpenWorldSession* session) {
  if (!session) return false;
  const auto& tree = session->progression().perks();
  const uint32_t mask = tree.unlocked_mask();
  static thread_local const void* s_last_tree = nullptr;
  static thread_local uint32_t s_last_mask = 0xFFFFFFFFu;
  static thread_local bool s_last_result = false;
  if (s_last_tree == &tree && s_last_mask == mask) return s_last_result;
  bool found = false;
  for (const auto& p : tree.perks()) {
    if (!tree.is_unlocked(p.id)) continue;
    const std::string k = shift::core::lower_ascii(p.key + " " + p.name + " " + p.description);
    if (k.find("extra_life") != std::string::npos || k.find("extra life") != std::string::npos ||
        k.find("second_chance") != std::string::npos || k.find("second chance") != std::string::npos) {
      found = true;
      break;
    }
  }
  s_last_tree = &tree;
  s_last_mask = mask;
  s_last_result = found;
  return found;
}

uint32_t fh2_class_badge_color(std::string_view cls, uint8_t alpha) {
  if (cls == "S2") return ui::rgba(36, 118, 246, alpha);
  if (cls == "S1") return ui::rgba(164, 62, 224, alpha);
  if (cls == "A") return ui::rgba(224, 44, 48, alpha);
  if (cls == "B") return ui::rgba(244, 126, 26, alpha);
  if (cls == "C") return ui::rgba(232, 186, 28, alpha);
  if (cls == "D") return ui::rgba(56, 164, 232, alpha);
  return ui::rgba(48, 206, 112, alpha);
}

void spawn_board_splinter_burst(std::vector<BoardDebrisParticle>& board_debris, uint64_t& rng_state,
                                const std::array<float, 3>& origin, const std::array<float, 3>& impact_vel,
                                float ground_y) {
  auto next_u32 = [&rng_state]() -> uint32_t {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return static_cast<uint32_t>(rng_state & 0xFFFFFFFFULL);
  };
  auto rand01 = [&next_u32]() -> float { return float(next_u32() & 0xFFFFu) / 65535.0f; };
  constexpr float kTwoPi = 6.28318530718f;
  board_debris.reserve(board_debris.size() + 32u);
  for (int i = 0; i < 32; ++i) {
    const float ang = (float(i) / 32.0f) * kTwoPi + (rand01() - 0.5f) * 0.35f;
    const float horiz_spd = 3.2f + rand01() * 7.8f;
    const float up_spd = 4.2f + rand01() * 6.4f;
    BoardDebrisParticle bp{};
    bp.pos = {origin[0] + (rand01() - 0.5f) * 0.65f, origin[1] + (rand01() - 0.2f) * 0.70f,
              origin[2] + (rand01() - 0.5f) * 0.65f};
    bp.vel = {std::cos(ang) * horiz_spd + impact_vel[0] * 0.38f, up_spd + std::max(0.0f, impact_vel[1] * 0.25f),
              std::sin(ang) * horiz_spd + impact_vel[2] * 0.38f};
    bp.spin = rand01() * kTwoPi;
    bp.spin_rate = (rand01() < 0.5f ? -1.0f : 1.0f) * (6.0f + rand01() * 11.0f);
    bp.is_gold = (i % 2 == 0);
    bp.size_x = bp.is_gold ? (0.12f + rand01() * 0.08f) : (0.10f + rand01() * 0.09f);
    bp.size_y = bp.is_gold ? (0.24f + rand01() * 0.14f) : (0.28f + rand01() * 0.18f);
    bp.age = 0.0f;
    bp.life = 1.25f + rand01() * 0.95f;
    bp.ground_y = ground_y;
    board_debris.push_back(bp);
  }
  if (board_debris.size() > 256u) {
    const auto excess = static_cast<std::vector<BoardDebrisParticle>::difference_type>(board_debris.size() - 256u);
    board_debris.erase(board_debris.begin(), board_debris.begin() + excess);
  }
}

void advance_board_debris(std::vector<BoardDebrisParticle>& board_debris, float step_dt_f) {
  size_t write_idx = 0;
  for (size_t i = 0; i < board_debris.size(); ++i) {
    BoardDebrisParticle& bp = board_debris[i];
    bp.age += step_dt_f;
    if (bp.age >= bp.life) continue;
    bp.vel[1] -= 13.5f * step_dt_f;
    const float drag = std::max(0.0f, 1.0f - 0.55f * step_dt_f);
    bp.vel[0] *= drag;
    bp.vel[2] *= drag;
    bp.pos[0] += bp.vel[0] * step_dt_f;
    bp.pos[1] += bp.vel[1] * step_dt_f;
    bp.pos[2] += bp.vel[2] * step_dt_f;
    bp.spin += bp.spin_rate * step_dt_f;
    if (bp.pos[1] < bp.ground_y + 0.06f) {
      bp.pos[1] = bp.ground_y + 0.06f;
      if (bp.vel[1] < -0.5f) {
        bp.vel[1] = -bp.vel[1] * 0.36f;
        bp.vel[0] *= 0.65f;
        bp.vel[2] *= 0.65f;
      } else {
        bp.vel[1] = 0.0f;
      }
    }
    board_debris[write_idx++] = bp;
  }
  board_debris.resize(write_idx);
}

RewindAuxSnapshot build_fh2_rewind_aux(const race::IRacingLineProvider* racing_line, const race::RaceDirector& director,
                                       const freeroam::SkillTracker& skill_chain, double sim_time_s,
                                       const Fh2HeadToHeadDuel& h2h,
                                       const shift::games::fh2::Fh2ShowcaseDirector& showcase_dir) {
  RewindAuxSnapshot aux{};
  if (const auto* rp0 = racing_line ? director.racer(0) : nullptr) {
    aux.race_timer_s = director.race_clock_s();
    aux.current_lap = rp0->lap;
    aux.current_checkpoint = rp0->next_checkpoint_index;
    aux.race_position = rp0->position;
    aux.clean_lap = !rp0->dirty_lap;
  }
  const auto sk_hud = skill_chain.hud();
  aux.skill_chain_points = double(sk_hud.chain_points);
  aux.skill_chain_multiplier = double(skill_chain.effective_multiplier());
  aux.skill_chain_timer_s = skill_chain.chain_remaining_s(sim_time_s);
  aux.h2h_active = h2h.active();
  aux.h2h_elapsed_s = h2h.elapsed_s();
  aux.h2h_distance_remaining_m = h2h.player_dist_to_finish_m();
  aux.showcase_active = showcase_dir.active();
  aux.showcase_elapsed_s = showcase_dir.elapsed_sec();
  return aux;
}

WaveDRewindSidecarEntry capture_fh2_rewind_sidecar(
    double sim_time_s, const race::IRacingLineProvider* racing_line, const race::RaceDirector& director,
    const std::vector<std::unique_ptr<race::UnifiedSplineAiBrain>>& brains, const OpenWorldTrafficHost* traffic_host,
    const Fh2HeadToHeadDuel& h2h, const freeroam::SkillTracker& skill_chain, double showcase_elapsed_s) {
  WaveDRewindSidecarEntry se{};
  se.sim_time_s = sim_time_s;
  if (racing_line) {
    se.has_race_snapshot = true;
    se.race_snapshot = director.capture_snapshot();
    se.brain_snapshots.reserve(brains.size());
    for (const auto& b : brains) {
      se.brain_snapshots.push_back(b ? b->capture_snapshot() : race::AiBrainSnapshot{});
    }
  }
  if (traffic_host) se.traffic_host = traffic_host->capture_rewind();
  se.h2h = h2h.capture_snapshot();
  se.skill_chain = skill_chain.capture_rewind();
  se.showcase_elapsed_s = showcase_elapsed_s;
  return se;
}

void restore_fh2_rewind_sidecar(const WaveDRewindSidecarEntry* se, const race::IRacingLineProvider* racing_line,
                                race::RaceDirector& director,
                                std::vector<std::unique_ptr<race::UnifiedSplineAiBrain>>& brains,
                                OpenWorldTrafficHost* traffic_host, Fh2HeadToHeadDuel& h2h,
                                freeroam::SkillTracker& skill_chain) {
  if (!se) return;
  if (se->has_race_snapshot && racing_line) {
    director.restore_snapshot(se->race_snapshot);
    for (size_t bi = 0; bi < brains.size() && bi < se->brain_snapshots.size(); ++bi) {
      if (brains[bi]) brains[bi]->restore_snapshot(se->brain_snapshots[bi]);
    }
  }
  if (traffic_host) traffic_host->restore_rewind(se->traffic_host);
  h2h.restore_snapshot(se->h2h);
  skill_chain.restore_rewind(se->skill_chain);
}

namespace {

freeroam::SkillInput build_fh2_skill_input(const drive::Vehicle& player,
                                           const std::vector<OpenWorldNearMissActor>& road_actors,
                                           const std::vector<const drive::Vehicle*>& opponents, double sim_time,
                                           double max_car_impact_ms, bool smash_world_loaded,
                                           const std::vector<world::SmashEvent>& smash_events, bool has_extra_life) {
  freeroam::SkillInput in{};
  in.dt = drive::Vehicle::kStep;
  in.time = sim_time;
  in.has_extra_life = has_extra_life;
  const drive::Vec3 pos = player.position();
  const drive::Vec3 vel = player.velocity();
  const drive::Vec3 fwd = drive::rotate(player.orientation(), {0.0, 0.0, 1.0});
  const drive::Vec3 rgt = drive::rotate(player.orientation(), {1.0, 0.0, 0.0});
  in.forward_speed_ms = vel.x * fwd.x + vel.z * fwd.z;
  in.lateral_speed_ms = vel.x * rgt.x + vel.z * rgt.z;
  in.speed_ms = std::max(std::fabs(player.speed()), std::hypot(vel.x, vel.z));
  in.yaw_rate = player.angular_velocity().y;
  in.handbrake = player.shaped_input().handbrake;
  in.wheels_on_ground = 0;
  for (int wi = 0; wi < drive::kWheels; ++wi) {
    const auto& w = player.wheels()[size_t(wi)];
    if (!w.contact) continue;
    ++in.wheels_on_ground;
    const double tr = std::max(0.25, player.params().tyre_radius[size_t(wi)]);
    in.wheel_spin = std::max(in.wheel_spin, std::fabs(w.omega) * tr - std::fabs(in.forward_speed_ms));
  }
  static thread_local const drive::Vehicle* s_last_veh = nullptr;
  static thread_local uint64_t s_last_imp_cnt = 0;
  const auto& imp = player.last_body_impact();
  if (s_last_veh != &player) {
    s_last_veh = &player;
    s_last_imp_cnt = imp.count;
  } else if (imp.count != s_last_imp_cnt) {
    s_last_imp_cnt = imp.count;
    in.world_impact_ms = imp.speed;
  }
  in.car_impact_ms = max_car_impact_ms;

  const double phw = 0.5 * player.params().size.x, phl = 0.5 * player.params().size.z;
  auto check_other = [&](const drive::Vec3& opos, double ofx, double ofz, double ospd, double ohw, double ohl) {
    const drive::Vec3 d = opos - pos;
    if (std::fabs(d.y) > 2.8) return;
    const double lat = std::fabs(d.x * rgt.x + d.z * rgt.z);
    const double lon = d.x * fwd.x + d.z * fwd.z;
    const double gap = std::hypot(std::max(0.0, lat - (phw + ohw)), std::max(0.0, std::fabs(lon) - (phl + ohl)));
    in.nearest_car_dist = std::min(in.nearest_car_dist, gap);
    if (ospd >= 15.0 && (fwd.x * ofx + fwd.z * ofz) >= 0.65 && lon >= 2.5 && lon <= 18.0 && lat <= 2.6) {
      in.draft_factor = std::max(in.draft_factor, std::clamp(1.0 - (lon - 2.5) / 18.0, 0.2, 1.0));
    }
  };
  for (const auto& a : road_actors) {
    check_other(a.position, std::sin(a.heading_rad), std::cos(a.heading_rad), a.speed_mps, a.half_extents.x,
                a.half_extents.z);
  }
  for (const drive::Vehicle* opp : opponents) {
    if (!opp || opp == &player) continue;
    const drive::Vec3 ofwd = drive::rotate(opp->orientation(), {0.0, 0.0, 1.0});
    const double ospd = std::max(std::fabs(opp->speed()), std::hypot(opp->velocity().x, opp->velocity().z));
    check_other(opp->position(), ofwd.x, ofwd.z, ospd, 0.5 * opp->params().size.x, 0.5 * opp->params().size.z);
  }
  if (smash_world_loaded && !smash_events.empty()) {
    in.smashed_object = true;
    int sc = 0;
    for (const auto& sev : smash_events) {
      if (sc >= int(in.smashed_types.size())) break;
      const std::string lo = shift::core::lower_ascii(sev.prop_stem);
      const bool is_land = lo.find("bush") != std::string::npos || lo.find("tree") != std::string::npos ||
                           lo.find("hedge") != std::string::npos || lo.find("vine") != std::string::npos ||
                           lo.find("plant") != std::string::npos;
      in.smashed_types[size_t(sc++)] =
          is_land ? freeroam::SmashObjectType::kFence : freeroam::SmashObjectType::kGeneric;
    }
    in.smashed_count = sc;
  }
  return in;
}

}  // namespace

Fh2SkillStepSummary step_fh2_road_and_skills(std::vector<std::unique_ptr<drive::Vehicle>>& vehicles, size_t total_cars,
                                             OpenWorldTrafficHost* traffic_host, Fh2HeadToHeadDuel& fh2_h2h,
                                             freeroam::SkillTracker& fh2_skill_chain, const drive::Ground& ground,
                                             double sim_time, double tod_sec, bool traffic_suppressed,
                                             bool reset_ghost_active, bool smash_world_loaded,
                                             const std::vector<world::SmashEvent>& smash_events,
                                             const std::vector<drive::CarContactEvent>& car_contacts,
                                             const shift::games::fh2::Fh2OpenWorldSession* fh2_session,
                                             bool skill_song_active, world::ParticleSystem& particle_sys) {
  thread_local std::vector<drive::Vehicle*> ai_ptrs;
  thread_local std::vector<const drive::Vehicle*> opp_const_ptrs;
  thread_local std::vector<OpenWorldNearMissActor> road_actors;
  ai_ptrs.clear();
  opp_const_ptrs.clear();
  road_actors.clear();
  for (size_t i = 1; i < total_cars; ++i) {
    ai_ptrs.push_back(vehicles[i].get());
    opp_const_ptrs.push_back(vehicles[i].get());
  }
  if (fh2_h2h.active() && fh2_h2h.rival_vehicle()) {
    ai_ptrs.push_back(fh2_h2h.rival_vehicle());
    opp_const_ptrs.push_back(fh2_h2h.rival_vehicle());
  }

  double max_car_impact_ms = 0.0;
  if (traffic_host) {
    const OpenWorldTrafficStepResult step_res =
        traffic_host->step(drive::Vehicle::kStep, sim_time, *vehicles[0], ground, ai_ptrs, reset_ghost_active, tod_sec,
                           traffic_suppressed);
    const drive::Vec3 ppos = vehicles[0]->position();
    const drive::Vec3 pfwd = drive::rotate(vehicles[0]->orientation(), {0.0, 0.0, 1.0});
    const drive::Vec3 pv = vehicles[0]->velocity();
    if (step_res.traffic_player_impulse > 1.0 || step_res.traffic_player_closing_speed > 0.5) {
      max_car_impact_ms = std::max(max_car_impact_ms, step_res.traffic_player_closing_speed);
      if (step_res.traffic_player_closing_speed > 3.0) {
        particle_sys.spawn_collision_impact(
            {float(ppos.x + pfwd.x * 1.8), float(ppos.y + 0.55), float(ppos.z + pfwd.z * 1.8)},
            {float(-pfwd.x), 0.35f, float(-pfwd.z)}, {float(pv.x), float(pv.y), float(pv.z)},
            float(std::max(4.0, step_res.traffic_player_closing_speed)), true);
      }
    }
    const auto& fcol = step_res.festival_collision;
    if (fcol.hit && fcol.impulse_magnitude > 1.0) {
      max_car_impact_ms = std::max(max_car_impact_ms, fcol.closing_speed_mps);
      if (fcol.closing_speed_mps > 3.0) {
        particle_sys.spawn_collision_impact(
            {float(fcol.contact_point[0]), float(fcol.contact_point[1]), float(fcol.contact_point[2])},
            {float(-pfwd.x), 0.35f, float(-pfwd.z)}, {float(pv.x), float(pv.y), float(pv.z)},
            float(std::max(4.0, fcol.closing_speed_mps)), true);
      }
    }
    if (!traffic_suppressed) traffic_host->collect_near_miss_actors(road_actors);
  }
  for (const auto& ce : car_contacts) {
    if (ce.vehicle_a == 0u || ce.vehicle_b == 0u) max_car_impact_ms = std::max(max_car_impact_ms, ce.relative_speed_ms);
  }

  const float perk_bonus =
      fh2_session ? float(fh2_session->progression().perks().skill_chain_multiplier_bonus()) : 0.0f;
  fh2_skill_chain.set_max_multiplier_bonus(perk_bonus);
  fh2_skill_chain.set_skill_song_active(skill_song_active);
  const int64_t prev_base_pts = fh2_skill_chain.hud().chain_points;
  const double prev_base_mult = double(fh2_skill_chain.chain_multiplier());

  const freeroam::SkillInput in =
      build_fh2_skill_input(*vehicles[0], road_actors, opp_const_ptrs, sim_time, max_car_impact_ms, smash_world_loaded,
                            smash_events, fh2_perks_has_extra_life(fh2_session));
  const auto events = fh2_skill_chain.step(in);

  Fh2SkillStepSummary sum{};
  sum.skill_song_active = skill_song_active;
  for (const auto& ev : events) {
    if (ev.kind == freeroam::SkillEvent::kSkillAwarded) {
      sum.step_skill_delta += double(ev.points);
      if (ev.skill_id == "Drift" || ev.skill_id == "EDrift") sum.step_drift_delta += double(ev.points);
      if (ev.skill_id == "NearMiss") ++sum.step_near_miss_delta;
    } else if (ev.kind == freeroam::SkillEvent::kChainBanked) {
      sum.banked = true;
      sum.base_score = (prev_base_pts > 0) ? prev_base_pts : ev.points;
      sum.base_multiplier = prev_base_mult;
      sum.total_banked_score = ev.points;
    } else if (ev.kind == freeroam::SkillEvent::kChainLost) {
      sum.chain_lost = true;
    } else if (ev.kind == freeroam::SkillEvent::kExtraLifeSaved) {
      sum.extra_life_saved = true;
    }
  }
  return sum;
}

void build_fh2_gps_ribbon_mesh(const std::vector<Fh2GpsPathSample>& samples, const world::ICollisionWorld& col,
                               double near_m, double far_m, float time_sec, std::vector<world::SkidVertex>& out_tris) {
  if (samples.size() < 2u || far_m <= near_m + 1.0) return;

  constexpr double kStepM = 3.8;
  constexpr double kHalfWidthM = 1.15;
  constexpr double kArrowLenM = 2.45;
  constexpr double kLiftY = 0.14;
  constexpr float kBaseR = 0.18f;
  constexpr float kBaseG = 0.94f;
  constexpr float kBaseB = 0.24f;
  constexpr float kBaseA = 0.86f;

  auto smoothstep01 = [](float t) -> float {
    const float c = std::clamp(t, 0.0f, 1.0f);
    return c * c * (3.0f - 2.0f * c);
  };
  auto to_u8 = [](float v) -> uint8_t { return static_cast<uint8_t>(std::clamp(v * 255.0f, 0.0f, 255.0f)); };
  double track_y = samples.front().y;
  {
    double h0 = track_y;
    if (col.sample_height(samples.front().x, samples.front().z, h0) && std::isfinite(h0)) track_y = h0;
  }
  auto safe_y = [&](double x, double z) -> float {
    double hy = track_y;
    if (col.sample_height(x, z, hy) && std::isfinite(hy)) {
      if (std::fabs(hy - track_y) <= 4.5) return float(hy + kLiftY);
      return float(std::clamp(hy, track_y - 2.5, track_y + 2.5) + kLiftY);
    }
    return float(track_y + kLiftY);
  };

  const double eff_far = std::min(far_m, samples.back().s_m - kArrowLenM);
  if (eff_far <= near_m + 1.0) return;

  size_t si = 0u;
  for (double s = near_m; s <= eff_far; s += kStepM) {
    while (si + 2u < samples.size() && samples[si + 1u].s_m < s) ++si;
    const auto& a = samples[si];
    const auto& b = samples[si + 1u];
    const double seg = std::max(1e-4, b.s_m - a.s_m);
    const double u = std::clamp((s - a.s_m) / seg, 0.0, 1.0);
    const double px = a.x + (b.x - a.x) * u;
    const double pz = a.z + (b.z - a.z) * u;
    {
      double cy = track_y;
      if (col.sample_height(px, pz, cy) && std::isfinite(cy) && std::fabs(cy - track_y) <= 4.5) track_y = cy;
    }
    double tx = a.tx + (b.tx - a.tx) * u;
    double tz = a.tz + (b.tz - a.tz) * u;
    const double tl = std::hypot(tx, tz);
    if (tl > 1e-5) {
      tx /= tl;
      tz /= tl;
    } else {
      tx = 0.0;
      tz = 1.0;
    }
    const auto rgt = traffic::right_of(tx, tz);
    const double rx = rgt[0] * kHalfWidthM;
    const double rz = rgt[1] * kHalfWidthM;

    const float fade_near = smoothstep01(float((s - near_m + 2.5) / 5.5));
    const float fade_far = smoothstep01(float((eff_far - s) / 28.0));
    const float pulse = 0.92f + 0.08f * std::sin(float(s) * 0.45f - time_sec * 5.0f);
    const std::array<uint8_t, 4> col_u8{to_u8(kBaseR * pulse), to_u8(kBaseG * pulse), to_u8(kBaseB * pulse),
                                        to_u8(kBaseA * fade_near * fade_far)};

    const double tip_x = px + tx * kArrowLenM;
    const double tip_z = pz + tz * kArrowLenM;
    const double base_lx = px - rx;
    const double base_lz = pz - rz;
    const double base_rx = px + rx;
    const double base_rz = pz + rz;

    world::SkidVertex v_tip{
        {float(tip_x), safe_y(tip_x, tip_z), float(tip_z)}, {0.0f, 1.0f, 0.0f}, {0.5f, 1.0f}, col_u8};
    world::SkidVertex v_l{
        {float(base_lx), safe_y(base_lx, base_lz), float(base_lz)}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}, col_u8};
    world::SkidVertex v_r{
        {float(base_rx), safe_y(base_rx, base_rz), float(base_rz)}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}, col_u8};
    out_tris.push_back(v_l);
    out_tris.push_back(v_r);
    out_tris.push_back(v_tip);
  }
}

void append_fh2_checkpoint_smoke_flares(const std::vector<CheckpointArchGpuPose>& checkpoints,
                                        const world::ICollisionWorld& col, const std::array<float, 3>& player_pos,
                                        float time_sec, std::vector<world::ParticleSprite>& alpha_sprites,
                                        std::vector<world::ParticleSprite>& add_sprites) {
  if (checkpoints.empty()) return;
  constexpr float kMaxFlareRangeM = 420.0f;
  constexpr int kSmokePuffsPerPylon = 10;
  constexpr float kTwoPi = 6.28318530718f;

  alpha_sprites.reserve(alpha_sprites.size() + checkpoints.size() * 2u * size_t(kSmokePuffsPerPylon));
  add_sprites.reserve(add_sprites.size() + checkpoints.size() * 4u);

  for (size_t ci = 0; ci < checkpoints.size(); ++ci) {
    const auto& cp = checkpoints[ci];
    const float dist = std::hypot(cp.center[0] - player_pos[0], cp.center[2] - player_pos[2]);
    if (dist > kMaxFlareRangeM) continue;
    const float dist_fade = std::clamp((kMaxFlareRangeM - dist) / 85.0f, 0.0f, 1.0f);

    const float fx = std::sin(cp.heading_rad);
    const float fz = std::cos(cp.heading_rad);
    const float rx = fz;
    const float rz = -fx;
    const float half_w = std::max(4.0f, cp.width_m * 0.5f);
    const std::array<float, 3> flare_rgb =
        (cp.is_finish && cp.accent_rgb[2] < 0.45f) ? std::array<float, 3>{1.0f, 0.66f, 0.14f} : cp.accent_rgb;

    for (int side_idx = 0; side_idx < 2; ++side_idx) {
      const float side = (side_idx == 0) ? -1.0f : 1.0f;
      const float bx = cp.center[0] + rx * (side * half_w);
      const float bz = cp.center[2] + rz * (side * half_w);
      double by_d = double(cp.center[1]);
      if (col.sample_height(double(bx), double(bz), by_d) && std::isfinite(by_d)) {
        by_d = std::clamp(by_d, double(cp.center[1]) - 2.5, double(cp.center[1]) + 2.5);
      } else {
        by_d = double(cp.center[1]);
      }
      const float by = float(by_d);

      for (int k = 0; k < kSmokePuffsPerPylon; ++k) {
        float phase = std::fmod(
            time_sec * 0.34f + float(k) / float(kSmokePuffsPerPylon) + float(ci) * 0.19f + float(side_idx) * 0.37f,
            1.0f);
        if (phase < 0.0f) phase += 1.0f;

        const float rise_h = 0.45f + phase * 12.8f;
        const float drift_x =
            phase * phase * 2.35f + std::sin(phase * kTwoPi + time_sec * 1.35f + float(k) * 0.9f) * 0.34f * phase;
        const float drift_z =
            phase * phase * 1.15f + std::cos(phase * 5.2f + time_sec * 1.10f + float(k) * 1.1f) * 0.28f * phase;
        const float sz = 0.65f + phase * 2.45f;
        const float alpha =
            0.56f * std::clamp(phase / 0.11f, 0.0f, 1.0f) * std::clamp((1.0f - phase) / 0.52f, 0.0f, 1.0f) * dist_fade;
        const float mix = phase * 0.42f;

        world::ParticleSprite sp{};
        sp.pos = {bx + drift_x, by + rise_h, bz + drift_z};
        sp.vel = {0.8f, 3.6f, 0.4f};
        sp.size_x = sz;
        sp.size_y = sz * 1.08f;
        sp.spin_rad = (side * 0.7f) * (time_sec * 0.65f + float(k) * 0.83f);
        sp.soft_depth_m = 0.95f;
        sp.rgba = {std::clamp(flare_rgb[0] * (1.0f - mix) + 0.98f * mix, 0.0f, 1.0f),
                   std::clamp(flare_rgb[1] * (1.0f - mix) + 0.90f * mix, 0.0f, 1.0f),
                   std::clamp(flare_rgb[2] * (1.0f - mix) + 0.80f * mix, 0.0f, 1.0f), alpha};
        sp.dynamic_lighting = true;
        sp.render_in_mirror = true;
        alpha_sprites.push_back(sp);
      }

      const float flicker = 0.88f + 0.12f * std::sin(time_sec * 17.0f + float(ci * 3 + side_idx) * 2.1f);
      for (int g = 0; g < 2; ++g) {
        world::ParticleSprite gl{};
        gl.pos = {bx, by + ((g == 0) ? 0.36f : 1.05f), bz};
        gl.vel = {0.0f, 2.2f, 0.0f};
        gl.size_x = (g == 0) ? 1.15f : 1.55f;
        gl.size_y = gl.size_x * 1.15f;
        gl.spin_rad = time_sec * (g == 0 ? 1.2f : -0.9f);
        gl.soft_depth_m = 0.40f;
        gl.rgba = {
            std::clamp(flare_rgb[0] * 0.65f + 0.35f, 0.0f, 1.0f), std::clamp(flare_rgb[1] * 0.65f + 0.32f, 0.0f, 1.0f),
            std::clamp(flare_rgb[2] * 0.55f + 0.25f, 0.0f, 1.0f), ((g == 0) ? 0.88f : 0.46f) * flicker * dist_fade};
        gl.additive = true;
        gl.render_in_mirror = true;
        add_sprites.push_back(gl);
      }
    }
  }
}

}  // namespace carview
