// FEV bank discovery and complex EventLoop / ImpactEvent / TyreLod2Def binding for SfxEngine.
#include "sfx/sfx_internal.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <system_error>

#include "audio/fsb4.h"
#include "audio/vfs_audio_bridge.h"
#include "cars/mods.h"
#include "shift/core/string_utils.h"

namespace audio {
namespace {

using DecodeJob = SfxEngineOps::DecodeJob;
using EventLoop = SfxEngineOps::EventLoop;
using ImpactEvent = SfxEngineOps::ImpactEvent;
using TyreLod2Def = SfxEngineOps::TyreLod2Def;
using EvParam = SfxEngineOps::EvParam;
using EventSlotAllocator = SfxEngineOps::EventSlotAllocator;

void add_from_fev(const std::filesystem::path& audio_dir, const std::filesystem::path& fev_rel, SfxSoundId id,
                  std::string_view ev_path, std::vector<DecodeJob>& jobs) {
  FevProject proj;
  if (!load_fev(audio_dir / fev_rel, proj, nullptr)) return;
  std::filesystem::path bank;
  uint32_t sub = 0;
  if (sfx_resolve_event_sample(proj, ev_path, bank, sub)) jobs.push_back({id, bank, sub});
}

void add_batch_fev(const std::filesystem::path& audio_dir, const std::filesystem::path& fev_rel,
                   std::initializer_list<std::pair<SfxSoundId, std::string_view>> items, std::vector<DecodeJob>& jobs) {
  FevProject proj;
  if (!load_fev(audio_dir / fev_rel, proj, nullptr)) return;
  for (const auto& [id, ev_path] : items) {
    std::filesystem::path bank;
    uint32_t sub = 0;
    if (sfx_resolve_event_sample(proj, ev_path, bank, sub)) jobs.push_back({id, bank, sub});
  }
}

bool add_first_fev_or_fsb(const std::filesystem::path& audio_dir, const char* fev_rel, SfxSoundId id,
                          std::vector<DecodeJob>& jobs) {
  const auto fev_path = cars::mods::resolve(audio_dir / fev_rel);
  FevProject proj;
  if (load_fev(fev_path, proj, nullptr)) {
    for (const auto& ev : proj.events) {
      std::filesystem::path bank;
      uint32_t sub = 0;
      if (sfx_resolve_event_sample(proj, ev.path, bank, sub)) {
        jobs.push_back({id, bank, sub});
        return true;
      }
    }
  }
  const auto dir = fev_path.parent_path();
  for (const auto& p : io_list_dir(dir)) {
    if (shift::core::lower_ascii(p.extension().string()) == ".fsb") {
      jobs.push_back({id, p, 0});
      return true;
    }
  }
  return false;
}

int8_t find_ev_param_any(const FevEvent& ev, std::initializer_list<const char*> names) {
  for (const char* nm : names) {
    const int idx = ev.find_param(nm);
    if (idx >= 0) return int8_t(idx);
  }
  return -1;
}

int8_t find_ev_param(const FevEvent& ev, EvParam p) {
  switch (p) {
    case EvParam::kSlipAngle:
      return find_ev_param_any(ev, {"SlipAngle"});
    case EvParam::kSlipRatio:
      return find_ev_param_any(ev, {"SlipRatio"});
    case EvParam::kSurfaceIndex:
      return find_ev_param_any(ev, {"SurfaceIndex"});
    case EvParam::kTireRpm:
      return find_ev_param_any(ev, {"TireRPM"});
    case EvParam::kLoad:
      return find_ev_param_any(ev, {"Load", "EngineLoad", "TorqueLoad", "TorqueAtClutch", "Torque"});
    case EvParam::kCombinedSlip:
      return find_ev_param_any(ev, {"CombinedSlip"});
    case EvParam::kSpeed:
      return find_ev_param_any(ev, {"Speed", "CarSpeedMph", "CarSpeed", "VehicleSpeed"});
    case EvParam::kTireVelocity:
      return find_ev_param_any(ev, {"TireVelocity"});
    case EvParam::kTopSpeedPercent:
      return find_ev_param_any(ev, {"TopSpeedPercent"});
    case EvParam::kBoostCarWindAudio:
      return find_ev_param_any(ev, {"BoostCarWindAudio"});
    case EvParam::kMusicActive:
      return find_ev_param_any(ev, {"MusicActive"});
    case EvParam::kTireTemperature:
      return find_ev_param_any(ev, {"TireTemperature", "TireTemp"});
    case EvParam::kNormRpm:
      return find_ev_param_any(ev, {"NormRPM", "RPMNorm", "NormalizedRPM"});
    case EvParam::kEngineRpm:
      return find_ev_param_any(ev, {"RPM", "Engine_RPM", "EngineRPM", "TransmissionRPM", "ElectricRPM"});
    case EvParam::kThrottle:
      return find_ev_param_any(ev, {"Throttle", "Gas"});
    case EvParam::kTurboPsi:
      return find_ev_param_any(ev, {"TurboPSI", "BoostPSI", "PSI", "Boost"});
    case EvParam::kTurboNormRpm:
      return find_ev_param_any(ev, {"TurboNormRPM", "TurboRPM", "TurboAccel"});
    case EvParam::kScNormRpm:
      return find_ev_param_any(ev, {"SuperChargerNormRPM", "SuperchargerRPM", "SCRPM"});
    case EvParam::kGear:
      return find_ev_param_any(ev, {"Gear", "GearRatio"});
    case EvParam::kClutch:
      return find_ev_param_any(ev, {"Clutch", "ClutchPos"});
    case EvParam::kScrapeIntensity:
      return find_ev_param_any(ev, {"RelativeVelocity", "ScrapeIntensity", "ScrapeSpeed"});
    case EvParam::kSuspensionForce:
      return find_ev_param_any(ev, {"Force", "SuspensionForce", "Compression"});
    case EvParam::kDistance:
      return find_ev_param_any(ev, {"(distance)", "Distance", "3dpandist"});
    case EvParam::kReflectionProx:
      return find_ev_param_any(ev, {"Proximity", "WallProximity"});
    default:
      return -1;
  }
}

void bind_dsp_envelopes(EventLoop& el, const FevEvent& ev, int& next_flange_slot, int max_flange_states) {
  if (ev.layers.empty()) return;
  const auto& envs = ev.layers.front().envelopes;
  for (size_t e = 0; e < envs.size(); ++e) {
    std::string_view dname = envs[e].dsp_name;
    if (dname.empty() && envs[e].parent_index >= 0 && size_t(envs[e].parent_index) < envs.size()) {
      dname = envs[size_t(envs[e].parent_index)].dsp_name;
    }
    if (dname.empty()) continue;
    const uint32_t pi = envs[e].dsp_param_index;
    if (shift::core::iequals_ascii(dname, "fmod highpass")) {
      if (pi == 0 && el.hp_env < 0)
        el.hp_env = int(e);
      else if (pi == 1 && el.hp_res_env < 0)
        el.hp_res_env = int(e);
    } else if (shift::core::iequals_ascii(dname, "fmod lowpass simple")) {
      if (pi == 0 && el.lp_simple_env < 0) el.lp_simple_env = int(e);
    } else if (shift::core::iequals_ascii(dname, "fmod lowpass")) {
      if (pi == 0 && el.lp_env < 0)
        el.lp_env = int(e);
      else if (pi == 1 && el.lp_res_env < 0)
        el.lp_res_env = int(e);
    } else if (shift::core::iequals_ascii(dname, "fmod tremolo")) {
      if (pi == 0 && el.trem_freq_env < 0)
        el.trem_freq_env = int(e);
      else if (pi == 1 && el.trem_depth_env < 0)
        el.trem_depth_env = int(e);
    } else if (shift::core::iequals_ascii(dname, "fmod flange")) {
      if (pi == 0 && el.flange_mix_env < 0)
        el.flange_mix_env = int(e);
      else if (pi == 1 && el.flange_depth_env < 0)
        el.flange_depth_env = int(e);
      else if (pi == 2 && el.flange_rate_env < 0)
        el.flange_rate_env = int(e);
      if (el.flange_slot < 0 && next_flange_slot < max_flange_states) el.flange_slot = int8_t(next_flange_slot++);
    } else if (shift::core::iequals_ascii(dname, "speaker level")) {
      if (pi < el.spk_env.size() && el.spk_env[pi] < 0) {
        el.spk_env[pi] = int(e);
        el.has_spk_env = true;
      }
    }
  }
}

void bind_spawn_def(EventLoop& el, int inst_idx, const FevProject& proj, const FevSoundDef& sd,
                    const FevSoundDefTemplate* t, EventSlotAllocator& alloc) {
  if (el.spawn_count >= int(el.spawns.size())) return;
  auto& sp = el.spawns[size_t(el.spawn_count)];
  sp.inst_idx = inst_idx;
  sp.tpl_gain = el.tpl_gain[size_t(inst_idx)];
  sp.tpl_pitch = el.tpl_pitch[size_t(inst_idx)];
  sp.min_ms = t && t->spawn_min_ms > 0 ? float(t->spawn_min_ms) : 95.0f;
  sp.max_ms = t && t->spawn_max_ms > 0 ? float(std::max(t->spawn_max_ms, t->spawn_min_ms + 30u)) : 360.0f;
  sp.timer_ms = sp.min_ms;
  sp.slots.fill(-1);
  sp.weights.fill(100.0f);
  sp.count = 0;
  for (const auto& en : sd.entries) {
    if (sp.count >= int(sp.slots.size())) break;
    if (en.entry_type != 0 || en.wavebank_name.empty()) continue;
    const int s = alloc.slot_of(cars::mods::resolve(proj.dir / (en.wavebank_name + ".fsb")), en.subsound_index);
    if (s < 0) continue;
    sp.slots[size_t(sp.count)] = int16_t(s);
    sp.weights[size_t(sp.count)] = std::max(1.0f, float(en.weight));
    ++sp.count;
  }
  if (sp.count > 0) ++el.spawn_count;
}

void bind_event_loop(EventLoop& el, const FevProject& proj, const FevEvent* ev, bool capture_spawns,
                     EventSlotAllocator& alloc, int& next_flange_slot, int max_flange_states) {
  el = EventLoop{};
  if (!ev || !ev->is_complex()) return;
  el.ev = *ev;
  for (int p = 0; p < int(EvParam::kCount); ++p) el.param[size_t(p)] = find_ev_param(*ev, EvParam(p));
  el.slot.fill(-1);
  el.tpl_gain.fill(1.0f);
  el.tpl_pitch.fill(1.0f);
  int n = 0;
  for (const auto& ly : ev->layers) {
    for (const auto& si : ly.instances) {
      if (n >= SfxEngine::kMaxEventVoices) break;
      if (si.sound_def_index < proj.sound_defs.size()) {
        const auto& sd = proj.sound_defs[si.sound_def_index];
        const auto* t = proj.template_of(sd);
        if (t) {
          el.tpl_gain[size_t(n)] = t->volume;
          el.tpl_pitch[size_t(n)] = std::exp2(t->pitch * kFevPitchOctaves);
        }
        const bool one_shots = t && (t->spawned() || (t->play_mode == 6 && sd.entries.size() > 1));
        if (one_shots) {
          if (capture_spawns) bind_spawn_def(el, n, proj, sd, t, alloc);
        } else {
          for (const auto& en : sd.entries) {
            if (en.entry_type != 0 || en.wavebank_name.empty()) continue;
            el.slot[size_t(n)] =
                int16_t(alloc.slot_of(cars::mods::resolve(proj.dir / (en.wavebank_name + ".fsb")), en.subsound_index));
            break;
          }
        }
      }
      ++n;
    }
  }
  el.count = n;
  el.ok = n > 0;
  bind_dsp_envelopes(el, *ev, next_flange_slot, max_flange_states);
}

void bind_tyre_lod2(TyreLod2Def& def, const FevProject& proj, const FevEvent* ev, EventSlotAllocator& alloc) {
  def = TyreLod2Def{};
  if (!ev || !ev->is_complex()) return;
  def.ev = *ev;
  for (int p = 0; p < int(EvParam::kCount); ++p) def.param[size_t(p)] = find_ev_param(*ev, EvParam(p));
  int n = 0;
  for (const auto& ly : ev->layers) {
    for (const auto& si : ly.instances) {
      if (n >= 4) break;
      if (si.sound_def_index < proj.sound_defs.size()) {
        const auto& sd = proj.sound_defs[si.sound_def_index];
        const auto* t = proj.template_of(sd);
        if (t) {
          def.tpl_gain[size_t(n)] = t->volume;
          def.tpl_pitch[size_t(n)] = std::exp2(t->pitch * kFevPitchOctaves);
        }
        const bool one_shots = t && (t->spawned() || (t->play_mode == 6 && sd.entries.size() > 1));
        for (const auto& en : sd.entries) {
          if (one_shots) break;
          if (en.entry_type != 0 || en.wavebank_name.empty()) continue;
          def.slot[size_t(n)] =
              int16_t(alloc.slot_of(cars::mods::resolve(proj.dir / (en.wavebank_name + ".fsb")), en.subsound_index));
          break;
        }
      }
      ++n;
    }
  }
  def.count = n;
  def.ok = n > 0;
}

bool bind_impact_event(ImpactEvent& ie, const FevProject& proj, const FevEvent& ev, EventSlotAllocator& alloc) {
  ie = ImpactEvent{};
  if (!ev.is_complex()) return false;
  ie.ev = ev;
  ie.p_vel = int8_t(ev.find_param("RelativeVelocity"));
  if (ie.p_vel < 0) ie.p_vel = int8_t(ev.find_param("Force"));
  ie.p_dist = int8_t(ev.find_param("(distance)"));
  ie.p_ai = int8_t(ev.find_param("AIOnlyCollision"));
  ie.p_car_speed = int8_t(ev.find_param("CarSpeedMph"));
  if (ie.p_car_speed < 0) ie.p_car_speed = int8_t(ev.find_param("CarSpeed"));
  ie.p_momentum = int8_t(ev.find_param("MomentumDiff"));
  ie.p_break_state = int8_t(ev.find_param("BreakState"));
  int n = 0;
  for (const auto& ly : ev.layers) {
    for (const auto& si : ly.instances) {
      if (n >= SfxEngine::kMaxEventVoices) break;
      auto& in = ie.inst[size_t(n++)];
      in.slot.fill(-1);
      if (si.sound_def_index >= proj.sound_defs.size()) continue;
      const auto& sd = proj.sound_defs[si.sound_def_index];
      if (const auto* t = proj.template_of(sd)) {
        in.tpl_gain = t->volume;
        in.tpl_pitch = std::exp2(t->pitch * kFevPitchOctaves);
      }
      for (const auto& en : sd.entries) {
        if (in.count >= int(in.slot.size())) break;
        if (en.entry_type != 0 || en.wavebank_name.empty()) continue;
        const int s = alloc.slot_of(cars::mods::resolve(proj.dir / (en.wavebank_name + ".fsb")), en.subsound_index);
        if (s < 0) continue;
        in.slot[size_t(in.count)] = int16_t(s);
        in.weight[size_t(in.count)] = std::max(0.0f, float(en.weight));
        ++in.count;
      }
    }
  }
  ie.count = n;
  return n > 0;
}

const FevEvent* find_lod2_tyre_event(const FevProject& tires, const char* grp, const char* kind) {
  if (const FevEvent* ev = tires.find_event(std::string("Tires/Tires/LOD2/") + grp + "/" + kind)) return ev;
  if (const FevEvent* ev = tires.find_event(std::string("Tires/Tires/LOD2/") + grp + "/" + kind + "_LF")) return ev;
  const std::string want_grp = std::string("/lod2/") + shift::core::lower_ascii(grp) + "/";
  const std::string want_kind = shift::core::lower_ascii(kind);
  for (const auto& ev : tires.events) {
    const std::string lp = shift::core::lower_ascii(ev.path);
    if (lp.find(want_grp) != std::string::npos && lp.find(want_kind) != std::string::npos) return &ev;
  }
  return nullptr;
}

void bind_first_complex_event(EventLoop& el, const FevProject& proj, EventSlotAllocator& alloc, int& next_flange,
                              int max_flange) {
  for (const auto& ev : proj.events) {
    if (!ev.is_complex()) continue;
    bind_event_loop(el, proj, &ev, false, alloc, next_flange, max_flange);
    if (el.ok) break;
  }
}

}  // namespace

void SfxEngineOps::bind_vehicle_subsystems(SfxEngine& eng, const std::filesystem::path& audio_dir,
                                           EventSlotAllocator& alloc, int& next_flange, int max_flange) {
  FevProject tr_fev;
  if (load_fev(cars::mods::resolve(audio_dir / "cars/Transmissions/Transmissions.fev"), tr_fev, nullptr)) {
    for (int lvl = 0; lvl < 4; ++lvl) {
      const std::string ls = "L" + std::to_string(lvl);
      bind_event_loop(eng.trans_events_[size_t(lvl)], tr_fev, tr_fev.find_event("Transmissions/Transmissions/" + ls),
                      false, alloc, next_flange, max_flange);
      const auto ss = sfx_resolve_event_samples(tr_fev, "Transmissions/Transmissions/ShiftStart/" + ls, 6);
      for (size_t i = 0; i < ss.size() && i < 6; ++i) {
        if (const int s = alloc.slot_of(ss[i].first, ss[i].second); s >= 0) {
          eng.shift_start_slots_[size_t(lvl)][size_t(eng.shift_start_counts_[size_t(lvl)]++)] = int16_t(s);
        }
      }
      const auto sc = sfx_resolve_event_samples(tr_fev, "Transmissions/Transmissions/ShiftComplete/" + ls, 6);
      for (size_t i = 0; i < sc.size() && i < 6; ++i) {
        if (const int s = alloc.slot_of(sc[i].first, sc[i].second); s >= 0) {
          eng.shift_done_slots_[size_t(lvl)][size_t(eng.shift_done_counts_[size_t(lvl)]++)] = int16_t(s);
        }
      }
    }
  }
  FevProject tb_fev;
  if (load_fev(cars::mods::resolve(audio_dir / "cars/Turbos/Turbos.fev"), tb_fev, nullptr)) {
    static constexpr const char* kTbFh[3] = {"Turbos/Turbos/L1 Group/L1", "Turbos/Turbos/L2 Group/L2",
                                             "Turbos/Turbos/L3 Group/L3"};
    static constexpr const char* kTbFm3[3] = {"Turbos/Turbos/L1", "Turbos/Turbos/L2", "Turbos/Turbos/L3"};
    for (int lvl = 0; lvl < 3; ++lvl) {
      const FevEvent* ev = tb_fev.find_event(kTbFh[lvl]);
      if (!ev) ev = tb_fev.find_event(kTbFm3[lvl]);
      bind_event_loop(eng.turbo_events_[size_t(lvl)], tb_fev, ev, false, alloc, next_flange, max_flange);
    }
  }
  FevProject sc_fev;
  if (load_fev(cars::mods::resolve(audio_dir / "cars/SuperChargers/SuperChargers.fev"), sc_fev, nullptr)) {
    for (int lvl = 0; lvl < 3; ++lvl) {
      const std::string ls = "L" + std::to_string(lvl + 1);
      bind_event_loop(eng.sc_roots_events_[size_t(lvl)], sc_fev,
                      sc_fev.find_event("SuperChargers/SuperChargers/Roots_TwinScrew/" + ls), false, alloc, next_flange,
                      max_flange);
      bind_event_loop(eng.sc_csc_events_[size_t(lvl)], sc_fev,
                      sc_fev.find_event("SuperChargers/SuperChargers/CSC/" + ls), false, alloc, next_flange,
                      max_flange);
    }
  }
  FevProject lfe_fev;
  if (load_fev(cars::mods::resolve(audio_dir / "cars/EngineLFE/EngineLFE.fev"), lfe_fev, nullptr)) {
    static constexpr const char* kLfePaths[6] = {
        "EngineLFE/EngineLFE/EngineLFE",       "EngineLFE/EngineLFE/EngineLFE_4cyl",
        "EngineLFE/EngineLFE/EngineLFE_6cyl",  "EngineLFE/EngineLFE/EngineLFE_8cyl",
        "EngineLFE/EngineLFE/EngineLFE_10cyl", "EngineLFE/EngineLFE/EngineLFE_12cyl"};
    for (int i = 0; i < 6; ++i) {
      const FevEvent* ev = lfe_fev.find_event(kLfePaths[i]);
      if (!ev && i == 0) ev = lfe_fev.find_event("EngineLFE/EngineLFE/EngineLFE_8cyl");
      bind_event_loop(eng.engine_lfe_events_[size_t(i)], lfe_fev, ev, false, alloc, next_flange, max_flange);
    }
  }
  FevProject exh_fev;
  if (load_fev(cars::mods::resolve(audio_dir / "cars/ExhNoise/ExhNoise.fev"), exh_fev, nullptr) ||
      load_fev(cars::mods::resolve(audio_dir / "cars/ExhaustNoise/ExhNoise.fev"), exh_fev, nullptr)) {
    bind_first_complex_event(eng.exh_noise_event_, exh_fev, alloc, next_flange, max_flange);
  }
  FevProject ev_fev;
  if (load_fev(cars::mods::resolve(audio_dir / "cars/ElectricMotor/ElectricEngine.fev"), ev_fev, nullptr)) {
    bind_first_complex_event(eng.electric_event_, ev_fev, alloc, next_flange, max_flange);
  }
  FevProject ref_fev;
  if (load_fev(cars::mods::resolve(audio_dir / "cars/Reflections/Reflections.fev"), ref_fev, nullptr)) {
    bind_first_complex_event(eng.reflection_event_, ref_fev, alloc, next_flange, max_flange);
  }
}

void SfxEngineOps::load_core_vehicle_banks(const std::filesystem::path& audio_dir, std::vector<DecodeJob>& jobs) {
  add_from_fev(audio_dir, "cars/Wind/Wind.fev", SfxSoundId::kWind, "Wind/Wind/Wind", jobs);
  add_batch_fev(audio_dir, "cars/Tires/Tires.fev",
                {{SfxSoundId::kTireRollOnRoad, "Tires/Tires/LOD1/OnRoad/Roll_LF"},
                 {SfxSoundId::kTireSkidOnRoad, "Tires/Tires/LOD1/OnRoad/Skid_LF"},
                 {SfxSoundId::kTireRollOffRoad, "Tires/Tires/LOD1/OffRoad/Roll_LF"},
                 {SfxSoundId::kTireSkidOffRoad, "Tires/Tires/LOD1/OffRoad/Skid_LF"},
                 {SfxSoundId::kTireRollGrass, "Tires/Tires/LOD1/Grass/Roll_LF"},
                 {SfxSoundId::kTireSkidGrass, "Tires/Tires/LOD1/Grass/Skid_LF"},
                 {SfxSoundId::kTireRollBrick, "Tires/Tires/LOD1/Brick/Roll_LF"},
                 {SfxSoundId::kTireSkidBrick, "Tires/Tires/LOD1/Brick/Skid_LF"},
                 {SfxSoundId::kTireRollTrackway, "Tires/Tires/LOD1/Trackway/Roll_LF"},
                 {SfxSoundId::kTireSkidTrackway, "Tires/Tires/LOD1/Trackway/Skid_LF"},
                 {SfxSoundId::kSurfaceHardToHard, "Tires/Tires/SurfaceChanges/HardToHard"},
                 {SfxSoundId::kSurfaceDirtToHard, "Tires/Tires/SurfaceChanges/DirtToHard"},
                 {SfxSoundId::kSurfaceLeavesOn, "Tires/Tires/SurfaceChanges/Leaves_On"},
                 {SfxSoundId::kSurfaceLeavesOff, "Tires/Tires/SurfaceChanges/Leaves_Off"}},
                jobs);
  if (!sfx_jobs_contain(jobs, SfxSoundId::kTireRollOnRoad)) {
    add_batch_fev(audio_dir, "cars/Tires/Tires.fev",
                  {{SfxSoundId::kTireRollOnRoad, "Tires/Tires/LOD1/Asphalt/LF"},
                   {SfxSoundId::kTireSkidOnRoad, "Tires/Tires/LOD1/Asphalt/LF"},
                   {SfxSoundId::kTireRollOffRoad, "Tires/Tires/LOD1/Gravel/LF"},
                   {SfxSoundId::kTireSkidOffRoad, "Tires/Tires/LOD1/Gravel/LF"},
                   {SfxSoundId::kTireRollGrass, "Tires/Tires/LOD1/Grass/LF"},
                   {SfxSoundId::kTireSkidGrass, "Tires/Tires/LOD1/Grass/LF"},
                   {SfxSoundId::kTireRollBrick, "Tires/Tires/LOD1/Brick/LF"},
                   {SfxSoundId::kTireSkidBrick, "Tires/Tires/LOD1/Brick/LF"},
                   {SfxSoundId::kTireRollTrackway, "Tires/Tires/LOD1/RumbleStrip/LF"},
                   {SfxSoundId::kTireSkidTrackway, "Tires/Tires/LOD1/RumbleStrip/LF"}},
                  jobs);
  }
  add_batch_fev(audio_dir, "cars/Transmissions/Transmissions.fev",
                {{SfxSoundId::kTransWhine, "Transmissions/Transmissions/L0"},
                 {SfxSoundId::kTransWhineL1, "Transmissions/Transmissions/L1"},
                 {SfxSoundId::kTransWhineL2, "Transmissions/Transmissions/L2"},
                 {SfxSoundId::kTransWhineL3, "Transmissions/Transmissions/L3"},
                 {SfxSoundId::kShiftStart, "Transmissions/Transmissions/ShiftStart/L0"},
                 {SfxSoundId::kShiftStartL1, "Transmissions/Transmissions/ShiftStart/L1"},
                 {SfxSoundId::kShiftStartL2, "Transmissions/Transmissions/ShiftStart/L2"},
                 {SfxSoundId::kShiftStartL3, "Transmissions/Transmissions/ShiftStart/L3"},
                 {SfxSoundId::kShiftComplete, "Transmissions/Transmissions/ShiftComplete/L0"},
                 {SfxSoundId::kShiftCompleteL1, "Transmissions/Transmissions/ShiftComplete/L1"},
                 {SfxSoundId::kShiftCompleteL2, "Transmissions/Transmissions/ShiftComplete/L2"},
                 {SfxSoundId::kShiftCompleteL3, "Transmissions/Transmissions/ShiftComplete/L3"}},
                jobs);
  FevProject turbo_fev;
  if (load_fev(audio_dir / "cars/Turbos/Turbos.fev", turbo_fev, nullptr)) {
    auto add_turbo = [&](SfxSoundId id, std::string_view ev_path) {
      std::filesystem::path bank;
      uint32_t sub = 0;
      if (sfx_resolve_event_sample(turbo_fev, ev_path, bank, sub)) jobs.push_back({id, bank, sub});
    };
    auto add_turbo_alt = [&](SfxSoundId id, std::string_view p1, std::string_view p2) {
      std::filesystem::path bank;
      uint32_t sub = 0;
      if (sfx_resolve_event_sample(turbo_fev, p1, bank, sub) || sfx_resolve_event_sample(turbo_fev, p2, bank, sub)) {
        jobs.push_back({id, bank, sub});
      }
    };
    add_turbo_alt(SfxSoundId::kTurboSpool, "Turbos/Turbos/L1 Group/L1", "Turbos/Turbos/L1");
    add_turbo_alt(SfxSoundId::kTurboSpoolL2, "Turbos/Turbos/L2 Group/L2", "Turbos/Turbos/L2");
    add_turbo_alt(SfxSoundId::kTurboSpoolL3, "Turbos/Turbos/L3 Group/L3", "Turbos/Turbos/L3");
    for (int lvl = 1; lvl <= 3; ++lvl) {
      const std::string grp = "Turbos/Turbos/L" + std::to_string(lvl) + " Group/L" + std::to_string(lvl) + "_BlowOff_";
      for (int ch = 1; ch <= 5; ++ch) {
        const std::string pfx = grp + std::to_string(ch);
        add_turbo(turbo_bov_sound_id(lvl, ch, false), pfx + "_Lo");
        add_turbo(turbo_bov_sound_id(lvl, ch, true), pfx + "_Hi");
      }
    }
  }
  add_batch_fev(audio_dir, "cars/SuperChargers/SuperChargers.fev",
                {{SfxSoundId::kScWhine, "SuperChargers/SuperChargers/Roots_TwinScrew/L1"},
                 {SfxSoundId::kScWhineL2, "SuperChargers/SuperChargers/Roots_TwinScrew/L2"},
                 {SfxSoundId::kScWhineL3, "SuperChargers/SuperChargers/Roots_TwinScrew/L3"},
                 {SfxSoundId::kScCscL1, "SuperChargers/SuperChargers/CSC/L1"},
                 {SfxSoundId::kScCscL2, "SuperChargers/SuperChargers/CSC/L2"},
                 {SfxSoundId::kScCscL3, "SuperChargers/SuperChargers/CSC/L3"}},
                jobs);
  add_from_fev(audio_dir, "cars/Suspension/Suspension.fev", SfxSoundId::kSuspensionBottom,
               "Suspension/Suspension/BottomOut", jobs);
  add_batch_fev(audio_dir, "cars/EngineLFE/EngineLFE.fev",
                {{SfxSoundId::kBackfireLfe, "EngineLFE/Backfire/IMPACT_LFE"},
                 {SfxSoundId::kEngineLfeLoop, "EngineLFE/EngineLFE/EngineLFE"},
                 {SfxSoundId::kEngineLfe4, "EngineLFE/EngineLFE/EngineLFE_4cyl"},
                 {SfxSoundId::kEngineLfe6, "EngineLFE/EngineLFE/EngineLFE_6cyl"},
                 {SfxSoundId::kEngineLfe8, "EngineLFE/EngineLFE/EngineLFE_8cyl"},
                 {SfxSoundId::kEngineLfe10, "EngineLFE/EngineLFE/EngineLFE_10cyl"},
                 {SfxSoundId::kEngineLfe12, "EngineLFE/EngineLFE/EngineLFE_12cyl"}},
                jobs);
}

void SfxEngineOps::load_ev_exh_and_damage(SfxEngine& eng, const std::filesystem::path& audio_dir,
                                          std::vector<DecodeJob>& jobs) {
  static constexpr SfxSoundId kEvBands[3] = {SfxSoundId::kElectricMotor, SfxSoundId::kElectricMotorMid,
                                             SfxSoundId::kElectricMotorHigh};
  const auto ev_fev_path = cars::mods::resolve(audio_dir / "cars/ElectricMotor/ElectricEngine.fev");
  std::vector<std::pair<std::filesystem::path, uint32_t>> ev_samples;
  auto push_unique = [&](const std::filesystem::path& bank, uint32_t sub) {
    if (ev_samples.size() >= 3) return;
    for (const auto& p : ev_samples) {
      if (p.first == bank && p.second == sub) return;
    }
    ev_samples.emplace_back(bank, sub);
  };
  FevProject ev_proj;
  if (load_fev(ev_fev_path, ev_proj, nullptr)) {
    for (const auto& sd : ev_proj.sound_defs) {
      for (const auto& en : sd.entries) {
        if (en.entry_type != 0 || en.wavebank_name.empty()) continue;
        const auto bp = cars::mods::resolve(ev_proj.dir / (en.wavebank_name + ".fsb"));
        if (io_exists(bp)) push_unique(bp, en.subsound_index);
      }
    }
  }
  if (ev_samples.empty()) {
    const auto dir = ev_fev_path.parent_path();
    for (const auto& p : io_list_dir(dir)) {
      if (shift::core::lower_ascii(p.extension().string()) != ".fsb") continue;
      std::vector<FsbSample> fsb_s;
      const uint32_t n =
          read_fsb4_file_headers(p, fsb_s, nullptr) ? std::min<uint32_t>(3u, uint32_t(fsb_s.size())) : 1u;
      for (uint32_t bi = 0; bi < n; ++bi) push_unique(p, bi);
      break;
    }
  }
  for (size_t i = 0; i < ev_samples.size() && i < 3; ++i) {
    jobs.push_back({kEvBands[i], ev_samples[i].first, ev_samples[i].second});
  }

  if (!add_first_fev_or_fsb(audio_dir, "cars/ExhNoise/ExhNoise.fev", SfxSoundId::kExhNoise, jobs)) {
    add_first_fev_or_fsb(audio_dir, "cars/ExhaustNoise/ExhNoise.fev", SfxSoundId::kExhNoise, jobs);
  }

  auto dmg_fev = cars::mods::resolve(audio_dir / "cars/Engines/Damage/Damage.fev");
  if (!io_exists(dmg_fev)) {
    const auto alt_fev = cars::mods::resolve(audio_dir / "cars/Damage/Damage.fev");
    if (io_exists(alt_fev)) dmg_fev = alt_fev;
  }
  eng.damage_event_ = FevEvent{};
  eng.damage_event_ok_ = false;
  FevProject dmg_proj;
  if (load_fev(dmg_fev, dmg_proj, nullptr)) {
    for (const auto& ev : dmg_proj.events) {
      if (!ev.is_complex() || ev.layers.empty()) continue;
      static constexpr SfxSoundId kDamageIds[SfxEngine::kDamageInstances] = {SfxSoundId::kEngineDamageLoop,
                                                                             SfxSoundId::kEngineDamageFast};
      eng.damage_sound_ids_.fill(SfxSoundId::kCount);
      int slot = 0;
      for (const auto& si : ev.layers.front().instances) {
        if (slot >= SfxEngine::kDamageInstances || si.sound_def_index >= dmg_proj.sound_defs.size()) break;
        for (const auto& en : dmg_proj.sound_defs[si.sound_def_index].entries) {
          if (en.entry_type != 0 || en.wavebank_name.empty()) continue;
          jobs.push_back(
              {kDamageIds[slot], cars::mods::resolve(dmg_proj.dir / (en.wavebank_name + ".fsb")), en.subsound_index});
          eng.damage_sound_ids_[size_t(slot)] = kDamageIds[slot];
          break;
        }
        ++slot;
      }
      eng.damage_event_ = ev;
      eng.damage_event_.layers.resize(1);
      eng.damage_param_damage_ = ev.find_param("Damage");
      eng.damage_param_rpm_ = ev.find_param("NormRPM");
      eng.damage_param_throttle_ = ev.find_param("Throttle");
      eng.damage_event_ok_ = slot > 0;
      break;
    }
  }
  add_first_fev_or_fsb(audio_dir, "cars/Reflections/Reflections.fev", SfxSoundId::kRoadsideReflection, jobs);
  add_first_fev_or_fsb(audio_dir, "cars/ActiveAero/ActiveAero.fev", SfxSoundId::kActiveAero, jobs);
}

void SfxEngineOps::load_all_event_loops(SfxEngine& eng, const std::filesystem::path& audio_dir,
                                        std::vector<DecodeJob>& jobs) {
  eng.next_flange_slot_ = 0;
  for (auto& fs : eng.flange_pool_) fs = SfxEngine::FlangeState{};
  for (auto& g : eng.tyre_events_) {
    for (auto& w : g) {
      for (auto& e : w) e = EventLoop{};
    }
  }
  for (auto& g : eng.tyre_lod2_defs_) {
    for (auto& d : g) d = TyreLod2Def{};
  }
  eng.wind_event_ = EventLoop{};
  for (auto& e : eng.trans_events_) e = EventLoop{};
  for (auto& e : eng.turbo_events_) e = EventLoop{};
  for (auto& e : eng.sc_roots_events_) e = EventLoop{};
  for (auto& e : eng.sc_csc_events_) e = EventLoop{};
  for (auto& e : eng.engine_lfe_events_) e = EventLoop{};
  eng.exh_noise_event_ = EventLoop{};
  eng.electric_event_ = EventLoop{};
  eng.reflection_event_ = EventLoop{};
  for (auto& e : eng.scrape_events_) e = EventLoop{};
  eng.susp_event_ = ImpactEvent{};
  eng.susp_event_ok_ = false;
  for (auto& arr : eng.shift_start_slots_) arr.fill(-1);
  eng.shift_start_counts_.fill(0);
  for (auto& arr : eng.shift_done_slots_) arr.fill(-1);
  eng.shift_done_counts_.fill(0);

  EventSlotAllocator alloc{{}, jobs};
  FevProject tires;
  if (load_fev(cars::mods::resolve(audio_dir / "cars/Tires/Tires.fev"), tires, nullptr)) {
    static constexpr const char* kGroups[SfxEngine::kTyreGroups] = {"OnRoad", "OffRoad",  "Grass",
                                                                    "Brick",  "Trackway", nullptr};
    static constexpr const char* kFm3Groups[SfxEngine::kTyreGroups] = {"Asphalt", "Gravel",      "Grass",
                                                                       "Brick",   "RumbleStrip", "Concrete"};
    static constexpr const char* kWheels[4] = {"LF", "RF", "LR", "RR"};
    static constexpr const char* kKinds[2] = {"Roll", "Skid"};
    for (int g = 0; g < SfxEngine::kTyreGroups; ++g) {
      const bool allow_spawns = (g == 1 || g == 2);
      for (int w = 0; w < 4; ++w) {
        const FevEvent* fm3_ev = tires.find_event(std::string("Tires/Tires/LOD1/") + kFm3Groups[g] + "/" + kWheels[w]);
        for (int k = 0; k < 2; ++k) {
          const FevEvent* ev =
              kGroups[g]
                  ? tires.find_event(std::string("Tires/Tires/LOD1/") + kGroups[g] + "/" + kKinds[k] + "_" + kWheels[w])
                  : nullptr;
          if (!ev && k == 0) ev = fm3_ev;
          bind_event_loop(eng.tyre_events_[size_t(g)][size_t(w)][size_t(k)], tires, ev, allow_spawns, alloc,
                          eng.next_flange_slot_, SfxEngine::kMaxFlangeStates);
        }
      }
      const FevEvent* fm3_l2 =
          tires.find_event((g == 1 || g == 2) ? "Tires/Tires/LOD2/SoftSurface" : "Tires/Tires/LOD2/HardSurface");
      for (int k = 0; k < 2; ++k) {
        const FevEvent* l2ev = kGroups[g] ? find_lod2_tyre_event(tires, kGroups[g], kKinds[k]) : nullptr;
        if (!l2ev && k == 0) l2ev = fm3_l2;
        if (l2ev) bind_tyre_lod2(eng.tyre_lod2_defs_[size_t(g)][size_t(k)], tires, l2ev, alloc);
      }
    }
  }

  FevProject wind;
  if (load_fev(cars::mods::resolve(audio_dir / "cars/Wind/Wind.fev"), wind, nullptr)) {
    bind_event_loop(eng.wind_event_, wind, wind.find_event("Wind/Wind/Wind"), false, alloc, eng.next_flange_slot_,
                    SfxEngine::kMaxFlangeStates);
  }
  bind_vehicle_subsystems(eng, audio_dir, alloc, eng.next_flange_slot_, SfxEngine::kMaxFlangeStates);

  FevProject susp_fev;
  if (load_fev(cars::mods::resolve(audio_dir / "cars/Suspension/Suspension.fev"), susp_fev, nullptr)) {
    const FevEvent* sev = susp_fev.find_event("Suspension/Suspension/BottomOut");
    if (!sev) {
      for (const auto& ev : susp_fev.events) {
        if (ev.is_complex()) {
          sev = &ev;
          break;
        }
      }
    }
    if (sev) eng.susp_event_ok_ = bind_impact_event(eng.susp_event_, susp_fev, *sev, alloc);
  }

  eng.impact_events_.clear();
  eng.impact_event_paths_.clear();
  FevProject coll;
  if (load_fev(cars::mods::resolve(audio_dir / "collisions/Collisions.fev"), coll, nullptr)) {
    for (const auto& ev : coll.events) {
      const std::string low = shift::core::lower_ascii(ev.path);
      const bool is_lfe =
          low.ends_with("/impact_lfe") || (low.find("/impact_") != std::string::npos && low.ends_with("_lfe"));
      const bool impact =
          low.size() > 10 && (low.ends_with("/impact_3d") || is_lfe || low.ends_with("/whoosh_3d") ||
                              low.find("whoosh") != std::string::npos || low.find("/ndg_") != std::string::npos ||
                              low.find("debris") != std::string::npos || low.find("/smashables/") != std::string::npos);
      if (!impact || !ev.is_complex()) continue;
      ImpactEvent ie;
      if (!bind_impact_event(ie, coll, ev, alloc)) continue;
      eng.impact_events_.push_back(std::move(ie));
      eng.impact_event_paths_.push_back(low);
    }
    static constexpr std::pair<const char*, const char*> kScrapePairs[5] = {
        {"Asphalt", "CarAluminum"},   {"CarAluminum", "CarAluminum"}, {"Dirt", "CarAluminum"},
        {"GuardRail", "CarAluminum"}, {"Wood", "CarAluminum"},
    };
    for (size_t i = 0; i < 5; ++i) {
      if (const auto* cp = eng.coll_cfg_.find_pair(kScrapePairs[i].first, kScrapePairs[i].second);
          cp && !cp->scrape3d.empty()) {
        bind_event_loop(eng.scrape_events_[i], coll, coll.find_event(cp->scrape3d), false, alloc, eng.next_flange_slot_,
                        SfxEngine::kMaxFlangeStates);
      }
    }
  }
}

}  // namespace audio
