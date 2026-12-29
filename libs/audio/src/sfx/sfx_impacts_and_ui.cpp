// One-shot voice allocation, surface mapping, collision/landing triggers, UI cues, and fireworks.
#include "sfx/sfx_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "shift/core/string_utils.h"

namespace audio {
namespace {

const SfxEngineOps::ImpactEvent* find_fev_by_tokens(const std::vector<SfxEngineOps::ImpactEvent>& events,
                                                    const std::vector<std::string>& paths, std::string_view tok1,
                                                    std::string_view tok2) {
  for (size_t i = 0; i < paths.size(); ++i) {
    const std::string& p = paths[i];
    if (!tok1.empty() && p.find(tok1) == std::string::npos) continue;
    if (!tok2.empty() && p.find(tok2) == std::string::npos) continue;
    return &events[i];
  }
  return nullptr;
}

const char* smash_material_token(SmashMaterial mat, bool for_break) {
  switch (mat) {
    case SmashMaterial::kWood:
      return "wood";
    case SmashMaterial::kFence:
      return for_break ? "wood" : "metal";
    case SmashMaterial::kMetal:
      return "metal";
    case SmashMaterial::kPlastic:
      return "plastic";
    case SmashMaterial::kGlass:
      return "glass";
    case SmashMaterial::kStone:
      return "stone";
    case SmashMaterial::kFoliage:
      return for_break ? "bush" : "wood";
    default:
      return for_break ? "" : "wood";
  }
}

std::string_view smash_surface_for_hit(const CollisionHit& hit) {
  switch (hit.surface_type_index) {
    case 60:
      return "SmashableWood";
    case 61:
    case 66:
    case 67:
      return "SmashableMetal";
    case 62:
      return "SmashableGlass";
    case 63:
    case 65:
      return "SmashablePlastic";
    case 64:
      return "SmashableCone";
    default:
      break;
  }
  switch (hit.smash_material) {
    case SmashMaterial::kWood:
    case SmashMaterial::kFence:
      return "SmashableWood";
    case SmashMaterial::kMetal:
      return "SmashableMetal";
    case SmashMaterial::kGlass:
      return "SmashableGlass";
    case SmashMaterial::kPlastic:
      return "SmashablePlastic";
    case SmashMaterial::kFoliage:
      return "SmashableFoliage";
    case SmashMaterial::kStone:
      return "SmashableStone";
    default:
      return {};
  }
}

float fallback_smash_volume(SmashMaterial mat) {
  switch (mat) {
    case SmashMaterial::kPlastic:
      return 0.14f;
    case SmashMaterial::kMetal:
    case SmashMaterial::kFence:
      return 0.18f;
    case SmashMaterial::kFoliage:
      return 0.22f;
    case SmashMaterial::kGlass:
      return 0.26f;
    case SmashMaterial::kWood:
    case SmashMaterial::kStone:
      return 0.30f;
    default:
      return 0.28f;
  }
}

bool is_break_sound_id(SfxSoundId oid) {
  return oid == SfxSoundId::kBreakProp || oid == SfxSoundId::kBreakWood || oid == SfxSoundId::kBreakMetal ||
         oid == SfxSoundId::kBreakGlass || oid == SfxSoundId::kBreakPlastic || oid == SfxSoundId::kBreakFoliage ||
         oid == SfxSoundId::kBreakStone || oid == SfxSoundId::kBreakFence;
}

const CollisionEventSpec* resolve_solid_collision_pair(const CollisionAudioConfig& coll_cfg,
                                                       const TiresConfig& tires_cfg, const CollisionHit& hit,
                                                       const VehicleAudioState& st) {
  if (hit.is_car_on_car) return coll_cfg.find_pair("CarAluminum", "CarAluminum");
  const std::string_view hit_sname = sfx_fixed_cstr(hit.surface_name, sizeof(hit.surface_name));
  if (!hit_sname.empty()) {
    if (const auto* p = coll_cfg.find_pair(hit_sname, "CarAluminum")) return p;
  }
  const std::string_view st_sname = sfx_fixed_cstr(st.collision_surface_name, sizeof(st.collision_surface_name));
  if (!st_sname.empty()) {
    if (const auto* p = coll_cfg.find_pair(st_sname, "CarAluminum")) return p;
  }
  if (hit.surface_type_index >= 0) {
    if (const auto* ts = tires_cfg.find_surface_by_index(hit.surface_type_index)) {
      if (const auto* p = coll_cfg.find_pair(ts->physics_surface, "CarAluminum")) return p;
    }
    const std::string_view pname = tires_cfg.physics_surface_name_by_index(hit.surface_type_index);
    if (!pname.empty()) {
      if (const auto* p = coll_cfg.find_pair(pname, "CarAluminum")) return p;
    }
  }
  std::string_view surf_name = "Asphalt";
  if (hit.surface_hint == 1)
    surf_name = "CarAluminum";
  else if (hit.surface_hint == 2)
    surf_name = "Dirt";
  else if (hit.surface_hint == 3)
    surf_name = "GuardRail";
  else if (hit.surface_hint == 4)
    surf_name = "Wood";
  return coll_cfg.find_pair(surf_name, "CarAluminum");
}

using CollisionTriggerParams = SfxCollisionParams;

}  // namespace

SfxEngine::OneShot* SfxEngine::spawn_one_shot(SfxSoundId id, Bus bus, float gain, float left, float right, float pitch,
                                              int ui, int ev) {
  if (gain <= 1e-4f) return nullptr;
  if (ev >= 0) {
    ui = -1;
    if (ev >= kMaxEventSamples || !event_samples_[size_t(ev)] || event_samples_[size_t(ev)]->empty()) return nullptr;
  } else if (ui >= 0) {
    if (ui >= kMaxUiSamples || !ui_samples_[size_t(ui)] || ui_samples_[size_t(ui)]->empty()) return nullptr;
  } else {
    const size_t idx = size_t(id);
    if (idx >= samples_.size() || !samples_[idx] || samples_[idx]->empty()) return nullptr;
  }
  const uint8_t prio = ui >= 0 ? uint8_t(100) : sfx_one_shot_priority(id);
  const float clamped_pitch = std::clamp(pitch, 0.25f, 4.0f);
  OneShot* slot = nullptr;
  for (auto& o : one_shots_) {
    if (!o.active) {
      slot = &o;
      break;
    }
  }
  if (slot) {
    slot->active = true;
    slot->id = id;
    slot->ui = ui;
    slot->ev = ev;
    slot->bus = bus;
    slot->phase = 0.0;
    slot->gain = gain;
    slot->left = left;
    slot->right = right;
    slot->pitch = clamped_pitch;
    slot->priority = prio;
    slot->spawn_seq = ++one_shot_seq_;
    slot->pan_sweep = false;
    slot->pan_elapsed_frames = 0;
    slot->pan_dur_frames = 0;
    slot->is_countdown_ui = false;
    slot->lpf_z_l = 0.0f;
    slot->lpf_z_r = 0.0f;
    slot->stealing = false;
    slot->fade_rem_frames = 0;
    slot->fade_total_frames = 0;
    last_one_shot_id_.store(id, std::memory_order_release);
    last_one_shot_gain_.store(gain, std::memory_order_release);
    last_one_shot_pitch_.store(clamped_pitch, std::memory_order_release);
    return slot;
  }

  OneShot* victim = nullptr;
  uint8_t best_prio = 255;
  uint64_t best_seq = UINT64_MAX;
  for (auto& o : one_shots_) {
    const uint8_t eff_prio = o.stealing ? o.next_priority : o.priority;
    const uint64_t eff_seq = o.stealing ? o.next_spawn_seq : o.spawn_seq;
    if (eff_prio > prio) continue;
    if (!victim || eff_prio < best_prio || (eff_prio == best_prio && eff_seq < best_seq)) {
      victim = &o;
      best_prio = eff_prio;
      best_seq = eff_seq;
    }
  }
  if (!victim) return nullptr;

  const int fade_frames = std::max(1, int(std::lround(0.005 * double(rate_))));
  if (!victim->stealing) {
    victim->stealing = true;
    victim->fade_total_frames = fade_frames;
    victim->fade_rem_frames = fade_frames;
  }
  victim->next_id = id;
  victim->next_ui = ui;
  victim->next_ev = ev;
  victim->next_bus = bus;
  victim->next_gain = gain;
  victim->next_left = left;
  victim->next_right = right;
  victim->next_pitch = clamped_pitch;
  victim->next_priority = prio;
  victim->next_spawn_seq = ++one_shot_seq_;
  last_one_shot_id_.store(id, std::memory_order_release);
  last_one_shot_gain_.store(gain, std::memory_order_release);
  last_one_shot_pitch_.store(clamped_pitch, std::memory_order_release);
  return victim;
}

int16_t SfxEngine::map_surface_index(std::string_view physics_surface) const {
  if (const auto* entry = tires_cfg_.find_surface(physics_surface)) return int16_t(entry->surface_index);
  if (shift::core::icontains_ascii(physics_surface, "leaf") ||
      shift::core::icontains_ascii(physics_surface, "leaves") ||
      shift::core::icontains_ascii(physics_surface, "foliage")) {
    return 51;
  }
  if (shift::core::icontains_ascii(physics_surface, "mud")) return 20;
  if (shift::core::icontains_ascii(physics_surface, "grass")) return 15;
  if (shift::core::icontains_ascii(physics_surface, "dirt") ||
      shift::core::icontains_ascii(physics_surface, "gravel") ||
      shift::core::icontains_ascii(physics_surface, "sand")) {
    return 10;
  }
  if (shift::core::icontains_ascii(physics_surface, "brick") ||
      shift::core::icontains_ascii(physics_surface, "cobble") ||
      shift::core::icontains_ascii(physics_surface, "rumble") ||
      shift::core::icontains_ascii(physics_surface, "curb") || shift::core::icontains_ascii(physics_surface, "kerb")) {
    return 30;
  }
  if (shift::core::icontains_ascii(physics_surface, "wood") || shift::core::icontains_ascii(physics_surface, "track") ||
      shift::core::icontains_ascii(physics_surface, "metal") ||
      shift::core::icontains_ascii(physics_surface, "bridge")) {
    return 40;
  }
  return 0;
}

uint8_t SfxEngine::map_surface_group(std::string_view physics_surface) const {
  if (shift::core::icontains_ascii(physics_surface, "mud")) return 5;
  std::string_view s = physics_surface;
  if (const auto* entry = tires_cfg_.find_surface(physics_surface)) {
    s = !entry->lod1_group_low.empty() ? std::string_view(entry->lod1_group_low) : std::string_view(entry->lod1_group);
    if (shift::core::icontains_ascii(s, "mud")) return 5;
  }
  if (shift::core::icontains_ascii(s, "offroad") || shift::core::icontains_ascii(s, "dirt") ||
      shift::core::icontains_ascii(s, "gravel") || shift::core::icontains_ascii(s, "sand")) {
    return 1;
  }
  if (shift::core::icontains_ascii(s, "grass")) return 2;
  if (tires_cfg_.surface_index_from_physics_xml && shift::core::icontains_ascii(s, "concrete")) return 5;
  if (tires_cfg_.surface_index_from_physics_xml && shift::core::icontains_ascii(s, "rumble")) return 4;
  if (shift::core::icontains_ascii(s, "brick") || shift::core::icontains_ascii(s, "cobble") ||
      shift::core::icontains_ascii(s, "rumble") || shift::core::icontains_ascii(s, "curb") ||
      shift::core::icontains_ascii(s, "kerb")) {
    return 3;
  }
  if (shift::core::icontains_ascii(s, "trackway") || shift::core::icontains_ascii(s, "wood") ||
      shift::core::icontains_ascii(s, "metal") || shift::core::icontains_ascii(s, "bridge")) {
    return 4;
  }
  return 0;
}

const SfxEngine::ImpactEvent* SfxEngine::find_impact_event(std::string_view path) const noexcept {
  if (path.empty()) return nullptr;
  for (size_t i = 0; i < impact_event_paths_.size(); ++i) {
    if (shift::core::iequals_ascii(impact_event_paths_[i], path)) return &impact_events_[i];
  }
  return nullptr;
}

int SfxEngine::start_impact_event(const ImpactEvent& ie, float mph, float dist_m, float left, float right,
                                  SfxSoundId id, ImpactShot* out, int cap, bool ai_only, float car_speed_mph,
                                  float momentum_diff, float break_state, Bus target_bus, float gain_scale) {
  std::array<float, 16> raw{};
  const size_t np = std::min(ie.ev.params.size(), raw.size());
  for (size_t i = 0; i < np; ++i) raw[i] = ie.ev.params[i].min_val;
  auto set = [&](int8_t p, float v) {
    if (p >= 0 && size_t(p) < np) raw[size_t(p)] = v;
  };
  set(ie.p_vel, mph);
  set(ie.p_dist, dist_m);
  set(ie.p_ai, ai_only ? 1.0f : 0.0f);
  if (car_speed_mph >= 0.0f) set(ie.p_car_speed, car_speed_mph);
  if (momentum_diff >= 0.0f) set(ie.p_momentum, momentum_diff);
  if (break_state >= 0.0f) set(ie.p_break_state, break_state);
  std::array<FevInstanceLevel, kMaxEventVoices> lv{};
  const int n = std::min(evaluate_fev_event(ie.ev, raw.data(), np, lv.data(), kMaxEventVoices), ie.count);
  const float ev_pitch = std::exp2(ie.ev.pitch * kFevPitchOctaves);
  // Honor retail 3D FEV speaker_level (e.g. FM3 Collisions.fev 0.7071 = -3.01 dB vs FH1 1.0).
  const float spk_lr = ie.ev.is_3d() ? std::max(ie.ev.speaker_level[1], ie.ev.speaker_level[2]) : 1.0f;
  const float spk_scale = (spk_lr > 1e-3f && spk_lr < 0.999f) ? spk_lr : 1.0f;
  const float gs = (std::isfinite(gain_scale) ? std::max(0.0f, gain_scale) : 1.0f) * spk_scale;
  int started = 0;
  for (int i = 0; i < n; ++i) {
    const auto& in = ie.inst[size_t(i)];
    const float g = lv[size_t(i)].gain * in.tpl_gain * gs;
    if (g <= 1e-4f || in.count == 0) continue;
    float total_w = 0.0f;
    for (int e = 0; e < in.count; ++e) total_w += in.weight[size_t(e)];
    float pick = float(std::uniform_real_distribution<double>(0.0, double(std::max(total_w, 1e-6f)))(rng_));
    int e = 0;
    for (; e < in.count - 1; ++e) {
      pick -= in.weight[size_t(e)];
      if (pick < 0.0f) break;
    }
    float p = ev_pitch * in.tpl_pitch;
    if (lv[size_t(i)].has_pitch_env) p *= std::exp2((lv[size_t(i)].pitch_env - 0.5f) * kFevPitchEnvOctaves);
    const int slot = in.slot[size_t(e)];
    if (out && started < cap) out[started] = {slot, g, p};
    if (!out) spawn_one_shot(id, target_bus, g, left, right, p, -1, slot);
    ++started;
  }
  return started;
}

int SfxEngine::impact_event_shots(std::string_view event_path, float mph, float dist_m, ImpactShot* out, int cap,
                                  bool ai_only) {
  const ImpactEvent* ie = find_impact_event(event_path);
  return ie ? start_impact_event(*ie, mph, dist_m, 0.707f, 0.707f, SfxSoundId::kImpact3d, out, cap, ai_only) : 0;
}

void SfxEngineOps::dispatch_smash_collision(SfxEngine& eng, const CollisionHit& hit, const SfxCollisionParams& cp) {
  const std::string_view stem = sfx_fixed_cstr(hit.prop_stem.data(), hit.prop_stem.size());
  const SfxSoundId mat_id = smash_material_sound_id(hit.smash_material, hit.surface_hint);
  if (hit.break_kind == 2 || hit.break_kind == 1) {
    const char* pfx = (hit.break_kind == 2) ? "debris" : "ndg_";
    const char* tok = smash_material_token(hit.smash_material, false);
    const auto* ie = find_fev_by_tokens(eng.impact_events_, eng.impact_event_paths_, pfx, tok);
    if (!ie) ie = find_fev_by_tokens(eng.impact_events_, eng.impact_event_paths_, pfx, "");
    const float v = (hit.break_kind == 2) ? std::min(cp.mph, 35.0f) : cp.mph;
    const float d = (hit.break_kind == 2) ? cp.dist : cp.impact_dist;
    if (ie && eng.start_impact_event(*ie, v, d, cp.pl, cp.pr, mat_id, nullptr, 0, hit.ai_only, cp.car_mph, cp.mom_diff,
                                     cp.brk_state) > 0) {
      return;
    }
    const SfxSoundId fb = eng.resolve_fallback(mat_id, SfxSoundId::kBreakProp);
    const float g = (hit.break_kind == 2) ? 0.08f : 0.11f;
    const float pm = (hit.break_kind == 2) ? 1.12f : 0.85f;
    eng.spawn_one_shot(fb, Bus::kCollision, g * cp.intensity * cp.atten, cp.pl, cp.pr, cp.pitch_var * pm);
    return;
  }

  const CollisionEventSpec* bspec = !stem.empty() ? eng.coll_cfg_.find_break(stem) : nullptr;
  if (!bspec) {
    if (const std::string_view surf = smash_surface_for_hit(hit); !surf.empty()) {
      bspec = eng.coll_cfg_.find_pair(surf, "CarAluminum");
    }
  }
  int started_fev = 0;
  if (bspec && !bspec->impact3d.empty()) {
    if (const auto* ie = eng.find_impact_event(bspec->impact3d)) {
      started_fev = eng.start_impact_event(*ie, cp.mph, cp.impact_dist, cp.pl, cp.pr, mat_id, nullptr, 0, hit.ai_only,
                                           cp.car_mph, cp.mom_diff, cp.brk_state);
    }
  }
  if (started_fev == 0) {
    const char* tok = smash_material_token(hit.smash_material, true);
    const auto* ie =
        tok[0] ? find_fev_by_tokens(eng.impact_events_, eng.impact_event_paths_, "/smashables/", tok) : nullptr;
    if (!ie && hit.smash_material == SmashMaterial::kFoliage) {
      ie = find_fev_by_tokens(eng.impact_events_, eng.impact_event_paths_, "/smashables/", "foliage");
    }
    if (!ie && hit.smash_material == SmashMaterial::kFence) {
      ie = find_fev_by_tokens(eng.impact_events_, eng.impact_event_paths_, "/smashables/", "fence");
    }
    if (ie) {
      started_fev = eng.start_impact_event(*ie, cp.mph, cp.impact_dist, cp.pl, cp.pr, mat_id, nullptr, 0, hit.ai_only,
                                           cp.car_mph, cp.mom_diff, cp.brk_state);
    }
  }
  if (cp.mph >= 18.0f) {
    bool whoosh_ok = false;
    if (bspec && !bspec->whoosh3d.empty()) {
      if (const auto* wie = eng.find_impact_event(bspec->whoosh3d)) {
        whoosh_ok = eng.start_impact_event(*wie, cp.mph, cp.impact_dist, cp.pl, cp.pr, SfxSoundId::kWhoosh3d, nullptr,
                                           0, hit.ai_only, cp.car_mph, cp.mom_diff, cp.brk_state) > 0;
      }
    }
    if (!whoosh_ok && cp.mph >= 28.0f) {
      eng.spawn_one_shot(SfxSoundId::kWhoosh3d, Bus::kCollision, 0.14f * cp.intensity * cp.atten, cp.pl, cp.pr,
                         cp.pitch_var);
    }
  }
  if (started_fev > 0) return;

  SfxSoundId break_id = eng.resolve_fallback(mat_id, SfxSoundId::kBreakProp);
  if ((mat_id == SfxSoundId::kBreakFence || mat_id == SfxSoundId::kBreakFoliage) &&
      break_id == SfxSoundId::kBreakProp) {
    break_id = eng.resolve_fallback(SfxSoundId::kBreakWood, SfxSoundId::kBreakProp);
  }
  if (mat_id == SfxSoundId::kBreakGlass && break_id == SfxSoundId::kBreakProp) {
    break_id = eng.resolve_fallback(SfxSoundId::kGlassShatter, SfxSoundId::kBreakProp);
  }
  eng.spawn_one_shot(break_id, Bus::kCollision, fallback_smash_volume(hit.smash_material) * cp.intensity * cp.atten,
                     cp.pl, cp.pr, cp.pitch_var);
}

void SfxEngineOps::dispatch_solid_collision(SfxEngine& eng, const CollisionHit& hit, const VehicleAudioState& st,
                                            const SfxCollisionParams& cp) {
  const CollisionEventSpec* pair = resolve_solid_collision_pair(eng.coll_cfg_, eng.tires_cfg_, hit, st);
  const std::string_view def_path = hit.is_car_on_car
                                        ? std::string_view("Collisions/Collisions/CarAluminum/CarAluminum/IMPACT_3D")
                                        : std::string_view("Collisions/Collisions/Asphalt/CarAluminum/IMPACT_3D");
  if (const auto* ie3d =
          eng.find_impact_event(pair && !pair->impact3d.empty() ? std::string_view(pair->impact3d) : def_path)) {
    const int s3d = eng.start_impact_event(*ie3d, cp.mph, cp.impact_dist, cp.pl, cp.pr, SfxSoundId::kImpact3d, nullptr,
                                           0, hit.ai_only, cp.car_mph, cp.mom_diff, cp.brk_state);
    const bool lfe_none = pair && (pair->impact_lfe_silent || pair->impact_lfe.empty() ||
                                   shift::core::iequals_ascii(pair->impact_lfe, "none") ||
                                   shift::core::iequals_ascii(pair->impact_lfe, "silent"));
    int slfe = 0;
    if (!lfe_none) {
      const auto* lfe = eng.find_impact_event(pair ? std::string_view(pair->impact_lfe)
                                                   : std::string_view("Collisions/Collisions/LFE/IMPACT_LFE"));
      if (lfe) {
        slfe = eng.start_impact_event(*lfe, cp.mph, cp.lfe_dist, 0.707f, 0.707f, SfxSoundId::kImpactLfe, nullptr, 0,
                                      hit.ai_only, cp.car_mph, cp.mom_diff, cp.brk_state);
      }
    }
    if (s3d > 0 || slfe > 0) return;
  }

  SfxSoundId imp_id = SfxSoundId::kImpact3d;
  bool emit_lfe = true;
  if (pair && !pair->impact3d.empty()) {
    const std::string_view ev_sv = pair->impact3d;
    if (shift::core::icontains_ascii(ev_sv, "caraluminum") && (hit.is_car_on_car || hit.surface_hint == 1)) {
      imp_id = eng.resolve_fallback(SfxSoundId::kImpactCarOnCar, SfxSoundId::kImpact3d);
    } else if (shift::core::icontains_ascii(ev_sv, "dirt") || shift::core::icontains_ascii(ev_sv, "grass") ||
               shift::core::icontains_ascii(ev_sv, "gravel") || shift::core::icontains_ascii(ev_sv, "sand")) {
      imp_id = eng.resolve_fallback(SfxSoundId::kImpactDirt, SfxSoundId::kImpact3d);
    } else if (shift::core::icontains_ascii(ev_sv, "metal") || shift::core::icontains_ascii(ev_sv, "guard") ||
               shift::core::icontains_ascii(ev_sv, "steel")) {
      imp_id = eng.resolve_fallback(SfxSoundId::kImpactMetal, SfxSoundId::kImpact3d);
    } else if (shift::core::icontains_ascii(ev_sv, "wood") || shift::core::icontains_ascii(ev_sv, "tree")) {
      imp_id = eng.resolve_fallback(SfxSoundId::kImpactWood, SfxSoundId::kImpact3d);
    }
    if (pair->impact_lfe_silent || pair->impact_lfe.empty() || shift::core::iequals_ascii(pair->impact_lfe, "none") ||
        shift::core::iequals_ascii(pair->impact_lfe, "silent")) {
      emit_lfe = false;
    }
  } else {
    if (hit.is_car_on_car || hit.surface_hint == 1)
      imp_id = eng.resolve_fallback(SfxSoundId::kImpactCarOnCar, SfxSoundId::kImpact3d);
    else if (hit.surface_hint == 2)
      imp_id = eng.resolve_fallback(SfxSoundId::kImpactDirt, SfxSoundId::kImpact3d);
    else if (hit.surface_hint == 3)
      imp_id = eng.resolve_fallback(SfxSoundId::kImpactMetal, SfxSoundId::kImpact3d);
    else if (hit.surface_hint == 4)
      imp_id = eng.resolve_fallback(SfxSoundId::kImpactWood, SfxSoundId::kImpact3d);
  }
  const float ai_scale = hit.ai_only ? 0.31622777f : 1.0f;
  eng.spawn_one_shot(imp_id, Bus::kCollision, 0.85f * cp.intensity * cp.atten * ai_scale, cp.pl, cp.pr, cp.pitch_var);
  if (emit_lfe && !hit.ai_only && cp.lfe_dist < 5.0f) {
    const float lfe_atten = cp.lfe_dist <= 4.0f ? 1.0f : std::clamp(5.0f - cp.lfe_dist, 0.0f, 1.0f);
    eng.spawn_one_shot(SfxSoundId::kImpactLfe, Bus::kCollision, 0.65f * cp.intensity * lfe_atten, 0.707f, 0.707f);
  }
}

void SfxEngine::trigger_collision(const CollisionHit& hit, const VehicleAudioState& st) {
  drain_loaded();
  CollisionTriggerParams cp{};
  cp.mph = std::clamp(hit.rel_speed_mps * 2.2369f, 0.0f, 299.0f);
  cp.car_mph = std::clamp(st.speed_mph, 0.0f, 299.0f);
  // Two-body car-on-car reduced mass m_eff = m/2 (and glancing race contact < 1.0 closing transfer)
  // produces smaller impulse than striking an immovable concrete wall (m_eff = m).
  cp.mom_diff = hit.momentum_diff > 0.0f
                    ? collision_momentum_diff_from_si(hit.momentum_diff)
                    : collision_momentum_diff_from_si(hit.rel_speed_mps * (hit.is_car_on_car ? 450.0f : 1000.0f));
  last_collision_momentum_diff_ = cp.mom_diff;
  cp.brk_state = hit.break_state > 0.0f ? hit.break_state : (hit.is_break ? 1.0f : (hit.break_kind == 2 ? 2.0f : 0.0f));

  const bool is_smash = hit.is_break || hit.break_kind != 0;
  if (is_smash) {
    if (hit.break_kind == 2) {
      if (cp.mph < 1.2f || time_s_ - last_debris_bounce_s_ < 0.080) return;
      last_debris_bounce_s_ = time_s_;
    } else if (hit.break_kind == 1) {
      if (cp.mph < 0.8f || time_s_ - last_nudge_s_ < 0.120) return;
      last_nudge_s_ = time_s_;
    } else {
      if (cp.mph < 0.5f || time_s_ - last_smash_s_ < 0.050) return;
      int active_smash = 0;
      for (const auto& o : one_shots_) {
        if (o.active && is_break_sound_id(o.stealing ? o.next_id : o.id)) ++active_smash;
      }
      if (active_smash >= 4) return;
      last_smash_s_ = time_s_;
    }
  } else {
    if (time_s_ - last_collision_s_ < coll_cfg_.ms_between_diff_collisions * 0.001 || cp.mph < 1.5f) return;
    last_collision_s_ = time_s_;
  }

  cp.intensity = std::clamp(cp.mph / 45.0f, 0.15f, 1.0f);
  compute_stereo_pan(st.listener_pos, st.listener_right, hit.pos, cp.pl, cp.pr);
  cp.dist = std::hypot(hit.pos.x - st.listener_pos.x, hit.pos.y - st.listener_pos.y, hit.pos.z - st.listener_pos.z);
  if (st.has_focus_car_pos) {
    cp.lfe_dist =
        std::hypot(hit.pos.x - st.focus_car_pos.x, hit.pos.y - st.focus_car_pos.y, hit.pos.z - st.focus_car_pos.z);
  } else if (hit.ai_only) {
    cp.lfe_dist = cp.dist;
  }
  cp.impact_dist = (!hit.ai_only && st.has_focus_car_pos) ? std::min(cp.dist, cp.lfe_dist) : cp.dist;
  cp.atten = car_rolloff_.chassis_ambient.eval(cp.dist, 1.0f);
  cp.pitch_var = 0.92f + 0.16f * float(std::uniform_real_distribution<double>(0.0, 1.0)(rng_));

  if (is_smash) {
    SfxEngineOps::dispatch_smash_collision(*this, hit, cp);
  } else {
    SfxEngineOps::dispatch_solid_collision(*this, hit, st, cp);
  }
}

void SfxEngine::trigger_landing(const LandingHit& hit, const VehicleAudioState& st) {
  drain_loaded();
  if (time_s_ - last_landing_s_ < 0.12) return;
  const float speed = std::max(0.0f, std::isfinite(hit.impact_speed_mps) ? hit.impact_speed_mps : 0.0f);
  const float air = std::max(0.0f, std::isfinite(hit.air_time_s) ? hit.air_time_s : 0.0f);
  if (speed < 1.2f && air < 0.15f) return;
  last_landing_s_ = time_s_;
  const float intensity = std::clamp(std::max(speed / 8.0f, air / 1.0f), 0.22f, 1.0f);
  float pl = 0.707f;
  float pr = 0.707f;
  compute_stereo_pan(st.listener_pos, st.listener_right, hit.pos, pl, pr);
  const float susp_scale =
      sfx_safe_clamp(st.susp_vol_scale, 0.0f, 2.5f, 1.0f) * sfx_safe_clamp(st.view_susp_scale, 0.0f, 2.5f, 1.0f);
  const float pitch_var = 0.94f + 0.12f * float(std::uniform_real_distribution<double>(0.0, 1.0)(rng_));
  const bool heavy = (speed >= 5.5f || air >= 0.70f);
  SfxSoundId preferred = SfxSoundId::kCarLandingLight;
  if (heavy)
    preferred = SfxSoundId::kCarLandingHeavy;
  else if (hit.surface_hint >= 1)
    preferred = SfxSoundId::kCarLandingDirt;
  const SfxSoundId land_id =
      resolve_fallback(preferred, resolve_fallback(SfxSoundId::kCarLandingLight, SfxSoundId::kSuspensionBottom));
  spawn_one_shot(land_id, Bus::kSuspension, 0.80f * intensity * susp_scale, pl, pr, pitch_var);
  if (heavy) {
    spawn_one_shot(resolve_fallback(SfxSoundId::kSuspensionBottom, SfxSoundId::kImpactLfe), Bus::kSuspension,
                   0.60f * intensity * susp_scale, 0.707f, 0.707f, 0.92f);
  }
}

}  // namespace audio
