#include "audio/audio_host_internal.h"
#include "audio/snapshot_routing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace carview {
namespace detail {

// The events the map's placements play (the bed player decodes only these).
std::vector<uint32_t> placed_ambience_events(const audio::WorldAcousticsData& d) {
  std::vector<uint32_t> out;
  out.reserve(64);
  for (const auto& em : d.emitters())
    if (em.playable) out.push_back(em.event_hash != 0u ? em.event_hash : audio::ambience_event_hash(em.event_name));
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

std::mutex& logo_cycle_mutex() {
  static std::mutex mu;
  return mu;
}

std::map<const AudioHost*, RadioLogoCycleState>& logo_cycles() {
  static std::map<const AudioHost*, RadioLogoCycleState> map;
  return map;
}

}  // namespace detail

AudioHost::AudioHost() {
  snap_paused_ = engine_.find_snapshot("Paused");
  snap_menu_ = engine_.find_snapshot("Menu");
  snap_title_ = engine_.find_snapshot("Title");
  snap_loading_ = engine_.find_snapshot("Loading");
}

AudioHost::~AudioHost() {
  {
    std::lock_guard<std::mutex> lk(detail::logo_cycle_mutex());
    detail::logo_cycles().erase(this);
  }
  if (acoustics_loader_.joinable()) acoustics_loader_.join();
  stop_other_worker();
  stop_device();
  engine_.set_radio(nullptr, nullptr);
  engine_.drain_commands_if_stopped();
  engine_.reclaim();
  radio_.reset();
  clear_car();
}

void AudioHost::apply_config(const AudioConfig& cfg, const std::filesystem::path& music_dir) {
  const bool enabling_music = cfg.your_music && (!cfg_.your_music || !user_music_ready_);
  cfg_ = cfg;
  if (!music_dir.empty()) music_dir_ = music_dir;
  engine_.set_master_volume(cfg_.master_volume);
  engine_.set_mute(cfg_.mute || !cfg_.sound || window_minimized_);
  engine_.set_playback_system(cfg_.full_dynamic_range ? audio::PlaybackSystem::kFullDynamicRange
                                                      : cfg_.playback_system);
  engine_.set_full_dynamic_range(cfg_.full_dynamic_range);
  // Propagate the 8 top-level UI mix sliders so Mixer applies each slider cleanly to its sub-buses.
  for (int b = 0; b < audio::kUiSliderBuses; ++b) engine_.set_bus_level(audio::Bus(b), cfg_.bus_mix[size_t(b)]);
  engine_.radio_set_dj(cfg_.radio_dj && !flow_dj_off_);
  engine_.radio_set_volume(cfg_.radio_on ? cfg_.radio_volume : 0.0f);
  engine_.runtime_radio_set_volume(cfg_.radio_on ? cfg_.radio_volume : 0.0f);
  engine_.set_satnav_enabled(cfg_.satnav_on);
  if (!music_dir_.empty() && !runtime_radio_configured_) {
    init_runtime_radio(music_dir_.parent_path());
  }
  if (enabling_music && !music_dir_.empty()) init_user_music(music_dir_, user_music_non_blocking_);
  engine_.user_music_enable(cfg_.your_music);
  engine_.user_music_set_shuffle(cfg_.your_music_shuffle);
  engine_.user_music_set_volume(cfg_.your_music_volume);
}

void AudioHost::set_deterministic_seed(uint32_t seed) {
  deterministic_seed_enabled_ = true;
  deterministic_seed_ = (seed != 0u) ? seed : 0x51F7A0D1u;
}

uint32_t AudioHost::next_prng_seed(uint32_t salt, bool non_blocking) const {
  const char* env_seed = std::getenv("SHIFT_DETERMINISTIC_SEED");
  const bool use_det = deterministic_seed_enabled_ || !non_blocking || (env_seed && *env_seed);
  if (!use_det) {
    std::random_device rd;
    return rd();
  }
  uint32_t base = deterministic_seed_ != 0u ? deterministic_seed_ : 0x51F7A0D1u;
  if (env_seed && *env_seed) {
    char* end = nullptr;
    const unsigned long parsed = std::strtoul(env_seed, &end, 0);
    if (end != env_seed && parsed != 0ul) base = uint32_t(parsed);
  }
  uint32_t z = base ^ salt;
  z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
  z = (z ^ (z >> 13)) * 0xC2B2AE35u;
  z ^= (z >> 16);
  return z != 0u ? z : 1u;
}

bool AudioHost::wait_sfx_decode(double timeout_s, double* elapsed_s) const {
  const auto t0 = std::chrono::steady_clock::now();
  const double limit_s = (std::isfinite(timeout_s) && timeout_s > 0.0) ? timeout_s : 240.0;
  const auto deadline =
      t0 + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(limit_s));
  while (engine_.sfx_decoding() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
  }
  const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  if (elapsed_s) *elapsed_s = dt;
  const bool still_decoding = engine_.sfx_decoding();
  sfx_decode_timed_out_ = still_decoding;
  if (still_decoding) {
    std::fprintf(stderr, "carview: error: SFX bank decode timed out after %.1f s (banks incomplete)\n", dt);
    return false;
  }
  return true;
}

bool AudioHost::music_active() const {
  if (music_active_synced_) return music_active_;
  if (!cfg_.sound || cfg_.mute) return false;
  if (cfg_.your_music && user_music_ready_ && cfg_.your_music_volume > 0.01f) return true;
  if (last_ui_music_ != audio::AudioEngine::UiMusicMode::kNone) return true;
  if (cfg_.radio_on && cfg_.radio_volume > 0.01f) {
    if (active_custom_idx_ >= 0) return true;
    if (radio_ && !unified_cycle_.empty() && unified_pos_ >= 0 && size_t(unified_pos_) < unified_cycle_.size()) {
      return unified_cycle_[size_t(unified_pos_)] != stock_off_station_;
    }
  }
  return false;
}

void AudioHost::start_device() {
  if (stream_ || engine_.running() || !cfg_.sound || !has_audio()) return;
  last_device_try_tp_ = std::chrono::steady_clock::now();
  const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, kAudioRate};
  stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  if (!stream_) {
    if (!device_open_failed_) {
      std::fprintf(stderr, "carview: no audio device: %s\n", SDL_GetError());
    }
    device_open_failed_ = true;
    return;
  }
  device_open_failed_ = false;
  if (!SDL_ResumeAudioStreamDevice(stream_)) {
    std::fprintf(stderr, "carview: failed to resume audio device: %s\n", SDL_GetError());
  }
  audio::AudioEngine::Sink sink;
#ifdef __ANDROID__
  sink.target_buffer_frames = int(0.045 * kAudioRate);  // 45 ms ahead: snappy AAudio latency without underruns
  sink.block_frames = 240;                              // 5 ms render blocks
#else
  sink.target_buffer_frames = int(0.10 * kAudioRate);  // 100 ms ahead for hitch-immune playback
  sink.block_frames = 480;                             // 10 ms render blocks
#endif
  SDL_AudioStream* s = stream_;
  sink.queued_frames = [s]() {
    const int bytes = SDL_GetAudioStreamQueued(s);
    if (bytes < 0) return -1;
    return bytes / int(2 * sizeof(float));
  };
  sink.write = [s](const float* stereo, int frames) {
    if (frames > 0) SDL_PutAudioStreamData(s, stereo, frames * 2 * int(sizeof(float)));
  };
  engine_.start(std::move(sink));
}

void AudioHost::ensure_device_started() {
  if (stream_ || engine_.running() || !cfg_.sound || !has_audio()) return;
  if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) == 0) return;
  if (device_open_failed_) {
    const auto now = std::chrono::steady_clock::now();
    if (now - last_device_try_tp_ < std::chrono::seconds(2)) return;
  }
  start_device();
}

void AudioHost::set_fmv_audio(audio::AudioEngine::FmvAudioFn fn, void* ctx) {
  const bool next = (fn != nullptr);
  const bool changed = (next != has_fmv_audio_);
  has_fmv_audio_ = next;
  engine_.set_fmv_audio(fn, ctx);
  if (has_fmv_audio_) ensure_device_started();
  if (changed && engine_.has_snapshot_matrix()) sync_gameplay_snapshot();
}

void AudioHost::start_benchmark_device() {
  deterministic_seed_enabled_ = true;
  if (engine_.running() || !cfg_.sound || !has_audio()) return;
  auto start_tp = std::make_shared<std::chrono::steady_clock::time_point>(std::chrono::steady_clock::now());
  auto written = std::make_shared<int64_t>(0);
  audio::AudioEngine::Sink sink;
  sink.target_buffer_frames = int(0.04 * kAudioRate);  // 40 ms virtual queue
  sink.block_frames = 480;                             // 10 ms render blocks
  sink.queued_frames = [start_tp, written]() {
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - *start_tp).count();
    const int64_t played = int64_t(elapsed * double(kAudioRate));
    const int64_t queued = *written - played;
    return queued > 0 ? int(std::min<int64_t>(queued, kAudioRate)) : 0;
  };
  sink.write = [written](const float* /*stereo*/, int frames) { *written += frames; };
  engine_.start(std::move(sink));
}

void AudioHost::stop_device() {
  engine_.stop();
  if (stream_) {
    SDL_DestroyAudioStream(stream_);
    stream_ = nullptr;
  }
  device_open_failed_ = false;
}

void AudioHost::sync_gameplay_snapshot() {
  if (!engine_.has_snapshot_matrix()) return;
  const bool interior_active = (homespace_mode_ > 0 || last_hub_ambience_ > 0);
  const GameplayOverlay want = last_loading_                                               ? GameplayOverlay::kLoading
                               : has_fmv_audio_                                            ? GameplayOverlay::kVideo
                               : last_rewinding_                                           ? GameplayOverlay::kRewind
                               : barnfind_active_                                          ? GameplayOverlay::kBarnfind
                               : last_paused_                                              ? GameplayOverlay::kPaused
                               : interior_active                                           ? GameplayOverlay::kInterior
                               : pre_event_active_                                         ? GameplayOverlay::kPreEvent
                               : (last_on_title_ || last_menu_ || rally_hub_audio_active_) ? GameplayOverlay::kMenu
                               : race_encounter_active_ ? GameplayOverlay::kRaceEncounter
                                                        : GameplayOverlay::kNone;
  const auto gameplay_snap = [&]() -> std::string_view {
    if (!last_in_race_) return "FreeRoam";
    if (rally_world_ && engine_.find_matrix_snapshot("RaceRally") >= 0) return "RaceRally";
    return "Race";
  };
  if (want != last_overlay_) {
    last_overlay_ = want;
    switch (want) {
      case GameplayOverlay::kLoading:
        engine_.activate_matrix_snapshot("Loading");
        break;
      case GameplayOverlay::kVideo:
        engine_.activate_matrix_snapshot("Video");
        break;
      case GameplayOverlay::kRewind:
        engine_.activate_matrix_snapshot("Rewind");
        break;
      case GameplayOverlay::kBarnfind:
        engine_.activate_matrix_snapshot("Barnfind");
        break;
      case GameplayOverlay::kPaused:
        engine_.activate_matrix_snapshot("Paused");
        break;
      case GameplayOverlay::kInterior:
        engine_.activate_matrix_snapshot("UIInterior");
        break;
      case GameplayOverlay::kPreEvent:
        engine_.activate_matrix_snapshot("PreEvent");
        break;
      case GameplayOverlay::kMenu:
        engine_.activate_matrix_snapshot("UIExterior");
        break;
      case GameplayOverlay::kRaceEncounter:
        engine_.activate_matrix_snapshot("RaceEncounter");
        break;
      case GameplayOverlay::kNone:
        if (last_in_race_ != applied_in_race_) {
          applied_in_race_ = last_in_race_;
          engine_.activate_matrix_snapshot(gameplay_snap());
        } else {
          engine_.restore_gameplay_snapshot();
        }
        break;
    }
  } else if (want == GameplayOverlay::kNone && last_in_race_ != applied_in_race_) {
    applied_in_race_ = last_in_race_;
    engine_.activate_matrix_snapshot(gameplay_snap());
  }
}

void AudioHost::update_frame(const audio::EnginePlayer::Update& u, bool paused, bool menu_open, bool on_title,
                             bool loading) {
  // Ensure the SDL playback stream and audio render thread are running during interactive sessions
  // (no-op when already started, in benchmark mode, or when SDL_INIT_AUDIO is not active).
  ensure_device_started();
  if (!radio_scheduled_.empty()) {
    const auto now = std::chrono::steady_clock::now();
    std::vector<std::string> due;
    std::erase_if(radio_scheduled_, [&](const ScheduledRadioLine& l) {
      if (l.due > now) return false;
      due.push_back(l.event);
      return true;
    });
    for (const auto& ev : due) radio_trigger_special(ev);
  }
  audio::EnginePlayer::Update clean_u = u;
  if (!std::isfinite(clean_u.rpm)) clean_u.rpm = 0.0;
  if (!std::isfinite(clean_u.throttle)) clean_u.throttle = 0.0;
  if (!std::isfinite(clean_u.pos_torque)) clean_u.pos_torque = 0.0;
  if (!std::isfinite(clean_u.neg_torque)) clean_u.neg_torque = 0.0;
  if (car_audio_muted_) {
    clean_u.throttle = 0.0;
    clean_u.pos_torque = 0.0;
    clean_u.neg_torque = 0.0;
    clean_u.muted = true;
  }
  last_audio_view_ = clean_u.view;
  engine_.set_engine_input(clean_u);
  if (!have_on_title_ || on_title != last_on_title_) {
    have_on_title_ = true;
    last_on_title_ = on_title;
    // The own Title snapshot only without the game's matrix; with it the
    // title is the matrix's UIExterior state (sync_gameplay_snapshot).
    engine_.set_snapshot(snap_title_, on_title && !engine_.has_snapshot_matrix());
  }
  engine_.set_title_screen(on_title);
  if (on_title) ever_entered_world_ = false;
  if (!on_title && !loading && !boot_muted_ && !has_fmv_audio_) {
    ever_entered_world_ = true;
  }
  engine_.set_radio_held(!ever_entered_world_ && (on_title || loading || boot_muted_));

  // Hot-reload radio_stations.json and drain async YouTube playlist resolutions (~1 Hz).
  if (runtime_radio_configured_) {
    const auto now = std::chrono::steady_clock::now();
    if (now - last_radio_poll_ >= std::chrono::seconds(1)) {
      last_radio_poll_ = now;
      if (runtime_radio_mgr_.poll_updates()) {
        sync_runtime_radio(true);
      }
    }
  }

  last_loading_ = loading;
  last_paused_ = paused;
  last_menu_ = menu_open;
  {
    const auto tel = engine_.telemetry();
    const bool radio_playing_station =
        cfg_.radio_on && cfg_.radio_volume > 0.01f &&
        ((active_custom_idx_ >= 0) ||
         (radio_ && tel.radio_selected >= 0 && size_t(tel.radio_selected) < stock_radio_data_.stations.size() &&
          !stock_radio_data_.stations[size_t(tel.radio_selected)].off));
    const bool user_music_playing = cfg_.your_music && tel.user_music_active && cfg_.your_music_volume > 0.01f;
    const bool ui_music_playing = (last_ui_music_ != audio::AudioEngine::UiMusicMode::kNone);
    music_active_ = cfg_.sound && !cfg_.mute && (radio_playing_station || user_music_playing || ui_music_playing);
    music_active_synced_ = true;
  }
  if (engine_.has_snapshot_matrix()) {
    sync_gameplay_snapshot();
  } else {
    engine_.set_snapshot(snap_paused_, paused);
    engine_.set_snapshot(snap_menu_, menu_open);
    engine_.set_snapshot(snap_loading_, loading);
  }
}

namespace {

void apply_default_cockpit_mix(audio::VehicleAudioState& eff, bool open_cockpit) {
  eff.view_wind_scale = open_cockpit ? 0.96f : 0.72f;
  eff.view_tyre_scale = open_cockpit ? 0.92f : 0.78f;
  eff.view_trans_scale = 1.12f;
  eff.view_turbo_scale = open_cockpit ? 0.94f : 0.85f;
  eff.view_sc_scale = open_cockpit ? 0.96f : 0.90f;
  eff.view_backfire_scale = open_cockpit ? 0.92f : 0.72f;
  eff.view_burble_scale = open_cockpit ? 0.92f : 0.72f;
  eff.view_susp_scale = 1.05f;
  eff.view_ambience_scale = open_cockpit ? 0.96f : 0.68f;
  eff.view_other_cars_scale = open_cockpit ? 0.96f : 0.68f;
  eff.view_damage_scale = 1.10f;
  eff.view_exh_noise_scale = open_cockpit ? 0.92f : 0.72f;
  eff.view_refl_scale = open_cockpit ? 0.95f : 0.68f;
}

void apply_vehicle_mix_scales(audio::VehicleAudioState& eff, const audio::BakedSound* baked_sound,
                              audio::View active_view, bool cockpit_view, bool open_cockpit) {
  if (!baked_sound) {
    if (cockpit_view) apply_default_cockpit_mix(eff, open_cockpit);
    return;
  }
  const auto& es = baked_sound->loaded.sound;
  eff.trans_vol_scale = float(es.transmission_volume);
  eff.shift_vol_scale = float(es.shift_volume);
  eff.turbo_vol_scale = float(es.turbo_volume);
  eff.sc_vol_scale = float(es.supercharger_volume);
  eff.backfire_vol_scale = float(es.backfire_volume);
  eff.burble_vol_scale = float(es.burble_volume > 0.0 ? es.burble_volume : es.backfire_volume);
  eff.exh_noise_vol_scale = float(es.exhaust_noise_volume > 0.0 ? es.exhaust_noise_volume : 1.0);
  eff.susp_vol_scale = float(es.suspension_volume);
  eff.ev_vol_scale = float(es.electric_motor_volume);
  eff.num_cylinders = es.num_cylinders;
  eff.blowoff_level = es.blowoff_level;
  eff.blowoff_choice = es.blowoff_choice;
  if (es.burble.max_time_ms > 0.0) {
    const double span = std::max(500.0, es.audio_rpm_redline - es.audio_rpm_idle);
    const auto to_norm = [&](double r) -> float {
      if (r <= 2.0) return float(std::clamp(r, 0.0, 1.25));
      return float(std::clamp((r - es.audio_rpm_idle) / span, 0.0, 1.25));
    };
    eff.burble_min_norm_rpm = to_norm(es.burble.min_rpm);
    eff.burble_max_norm_rpm = to_norm(es.burble.max_rpm > 0.0 ? es.burble.max_rpm : 1.0);
    eff.burble_min_time_ms = float(es.burble.min_time_ms);
    eff.burble_max_time_ms = float(es.burble.max_time_ms);
    eff.burble_silence_weight = float(es.burble.silence_weighting);
  }
  if (es.has_other_volumes) {
    const auto& ov = es.other_volumes[size_t(active_view)];
    eff.view_wind_scale = float(ov.wind);
    eff.view_tyre_scale = float(ov.tires);
    eff.view_trans_scale = float(ov.transmission);
    eff.view_turbo_scale = float(ov.turbo);
    eff.view_sc_scale = float(ov.supercharger);
    eff.view_backfire_scale = float(ov.backfire);
    eff.view_burble_scale = float(ov.burble);
    eff.view_susp_scale = float(ov.suspension);
    eff.view_ambience_scale = float(ov.reflections);
    eff.view_other_cars_scale =
        (active_view == audio::View::kCockpit && !open_cockpit) ? float(std::min(ov.wind, ov.reflections)) : 1.0f;
    eff.view_damage_scale = float(ov.engine_damage);
    eff.view_exh_noise_scale = float(ov.exhaust_noise);
    eff.view_ev_scale = float(ov.electric_motor);
    eff.view_lfe_scale = float(ov.engine_lfe);
    eff.view_refl_scale = float(ov.reflections);
  } else if (cockpit_view) {
    apply_default_cockpit_mix(eff, open_cockpit);
  }
}

}  // namespace

void AudioHost::update_vehicle(const audio::VehicleAudioState& st, bool in_race, bool rewinding, bool countdown_active,
                               int countdown_digit, float countdown_seq_elapsed_s) {
  audio::VehicleAudioState eff = st;
  const audio::View active_view =
      st.cockpit_view ? audio::View::kCockpit
                      : (last_audio_view_ == audio::View::kFront ? audio::View::kFront : audio::View::kFollow);
  apply_vehicle_mix_scales(eff, baked_sound_.get(), active_view, st.cockpit_view, car_open_cockpit_);
  // AUD-17: subtle per-submode acoustic trims distinguishing FollowLow vs FollowHigh and Hood vs Bumper.
  [&](auto& vs) {
    if constexpr (requires { vs.camera_submode; }) {
      const int submode = int(vs.camera_submode);
      if (submode == 1) {
        // FollowHigh: higher/farther from exhaust tips, slightly more open wind exposure.
        vs.view_wind_scale *= 1.06f;
        vs.view_backfire_scale *= 0.92f;
        vs.view_burble_scale *= 0.92f;
        vs.view_exh_noise_scale *= 0.92f;
      } else if (submode == 3) {
        // Bumper: low to the road surface — heightened tyre/wind presence, slightly reduced cabin trans whine.
        vs.view_tyre_scale *= 1.10f;
        vs.view_wind_scale *= 1.08f;
        vs.view_trans_scale *= 0.92f;
      }
    }
  }(eff);
  // AUD-26: resolve countdown sequence elapsed time from explicit argument or VehicleAudioState.
  float eff_countdown_seq_s = countdown_seq_elapsed_s;
  if (eff_countdown_seq_s < 0.0f) {
    [&](const auto& vs) {
      if constexpr (requires { vs.countdown_seq_elapsed_s; }) {
        if (vs.countdown_seq_elapsed_s > 0.0f) eff_countdown_seq_s = vs.countdown_seq_elapsed_s;
      }
    }(st);
  }
  if (countdown_active && eff_countdown_seq_s > 0.0f) {
    [&](auto& vs) {
      if constexpr (requires { vs.countdown_seq_elapsed_s; }) {
        vs.countdown_seq_elapsed_s = eff_countdown_seq_s;
      }
    }(eff);
  }
  eff.rally_mode = eff.rally_mode || rally_world_;
  if (homespace_mode_ > 0 && eff.hub_ambience == 0) {
    eff.hub_ambience = uint8_t(homespace_mode_);
  }
  last_hub_ambience_ = int(eff.hub_ambience);
  last_cockpit_view_ = st.cockpit_view;
  engine_.set_vehicle_state(eff);
  set_radio_rally_mode(in_race && rally_world_);

  // Rewind snapshot + TapeStart / TapeStop transitions (plus clearing stale Co-Driver queue).
  if (rewinding != last_rewinding_) {
    if (rewinding) {
      trigger_ui(audio::UiCue::kRewindTapeStart);
      clear_codriver();
    } else {
      trigger_ui(audio::UiCue::kRewindTapeStop);
    }
  }
  last_rewinding_ = rewinding;
  last_in_race_ = in_race;
  sync_ambience_state(in_race);
  if (engine_.has_snapshot_matrix()) {
    sync_gameplay_snapshot();
  }

  // ThreeTwoOneDSPConfig windowing: honor GlobalDSPConfig [countdown_start_s, countdown_end_s].
  bool countdown_dsp_in_window = false;
  if (countdown_active) {
    const auto& gdsp = engine_.global_dsp();
    const double start_s = double(gdsp.countdown_start_s);
    if (eff_countdown_seq_s >= 0.0f) {
      countdown_dsp_in_window = audio::countdown_dsp_active(gdsp, eff_countdown_seq_s);
    } else {
      if (!last_countdown_active_) countdown_t0_ = std::chrono::steady_clock::now();
      const double elapsed_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - countdown_t0_).count();
      const double seq_s = start_s + elapsed_s;
      countdown_dsp_in_window = audio::countdown_dsp_active(gdsp, seq_s);
    }
  }

  // Confirmed SPEC-ENGINE-SOUND: opencockpit bypasses Cockpit GlobalDSP in Cockpit view
  // (bypass_cockpit_filter = (camera_view != 2) || (opencockpit != 0)).
  const audio::CarDspMode dsp = rewinding                                 ? audio::CarDspMode::kRewind
                                : countdown_dsp_in_window                 ? audio::CarDspMode::kCountdown
                                : (st.cockpit_view && !car_open_cockpit_) ? audio::CarDspMode::kCockpit
                                                                          : audio::CarDspMode::kOff;
  if (dsp != last_dsp_mode_) {
    last_dsp_mode_ = dsp;
    engine_.set_car_bus_dsp_mode(dsp);
  }

  // Trigger the pre-race 3-2-1 countdown track ONCE at countdown start; subsequent digits use
  // short kCountdownTick (suppressed while kCountdown321 plays), followed by a single kCountdownGo.
  if (countdown_active) {
    if (!last_countdown_active_) {
      last_countdown_digit_ = countdown_digit;
      trigger_ui(countdown_digit <= 0 ? audio::UiCue::kCountdownGo : audio::UiCue::kCountdown321);
    } else if (countdown_digit != last_countdown_digit_) {
      last_countdown_digit_ = countdown_digit;
      trigger_ui(countdown_digit <= 0 ? audio::UiCue::kCountdownGo : audio::UiCue::kCountdownTick);
    }
  } else if (last_countdown_active_) {
    if (last_countdown_digit_ == 1) trigger_ui(audio::UiCue::kCountdownGo);
    last_countdown_digit_ = -1;
  }
  last_countdown_active_ = countdown_active;
}

void AudioHost::set_homespace_mode(int mode) {
  const int clamped = std::clamp(mode, 0, 3);
  if (clamped == homespace_mode_) return;
  homespace_mode_ = clamped;
  engine_.set_homespace_mode(clamped);
  if (engine_.has_snapshot_matrix()) sync_gameplay_snapshot();
}

void AudioHost::set_speed_zone_active(bool active) {
  if (active == speed_zone_active_) return;
  speed_zone_active_ = active;
  if (engine_.has_snapshot_matrix()) {
    engine_.activate_matrix_snapshot(active ? "AverageSpeedEnter" : "AverageSpeedExit");
  }
}

void AudioHost::trigger_speed_cam() {
  if (engine_.has_snapshot_matrix()) {
    engine_.activate_matrix_snapshot("SpeedCam");
  }
  trigger_ui(audio::UiCue::kSpeedCamera);
}

void AudioHost::set_window_minimized(bool minimized) {
  if (minimized == window_minimized_) return;
  window_minimized_ = minimized;
  engine_.set_mute(cfg_.mute || !cfg_.sound || window_minimized_);
}

void AudioHost::sync_ambience_state(bool in_race) {
  // InRace: active race state; CameraType: 1.0 in closed cockpit, 0.0 in exterior or open-top cars.
  const float camera_type = (last_cockpit_view_ && !car_open_cockpit_) ? 1.0f : 0.0f;
  const float want[4] = {in_race ? 1.0f : 0.0f, amb_pre_race_, camera_type, amb_crowd_};
  if (std::equal(std::begin(want), std::end(want), std::begin(amb_sent_))) return;
  std::copy(std::begin(want), std::end(want), std::begin(amb_sent_));
  engine_.set_ambience_state(want[0], want[1], want[2], want[3]);
}

void AudioHost::set_pre_race_ambience(float v) {
  amb_pre_race_ = std::clamp(std::isfinite(v) ? v : 0.0f, 0.0f, 1.0f);
}

void AudioHost::set_crowd_excitement(float v) {
  amb_crowd_ = std::clamp(std::isfinite(v) ? v : 0.0f, 0.0f, 1.0f);
}

void AudioHost::set_pre_event(bool active) {
  if (active == pre_event_active_) return;
  pre_event_active_ = active;
  if (engine_.has_snapshot_matrix()) sync_gameplay_snapshot();
}

void AudioHost::set_barnfind_active(bool active) {
  if (active == barnfind_active_) return;
  barnfind_active_ = active;
  if (engine_.has_snapshot_matrix()) sync_gameplay_snapshot();
}

void AudioHost::set_race_encounter_active(bool active) {
  if (active == race_encounter_active_) return;
  race_encounter_active_ = active;
  if (engine_.has_snapshot_matrix()) sync_gameplay_snapshot();
}

void AudioHost::trigger_collision(const audio::CollisionHit& hit) {
  engine_.trigger_collision(hit);
}

void AudioHost::trigger_landing(const audio::LandingHit& hit) {
  engine_.trigger_landing(hit);
}

void AudioHost::play_firework_burst(float dist_m, float pan_lr, float gain) {
  const float d = std::isfinite(dist_m) ? std::max(0.0f, dist_m) : 80.0f;
  const float pan = std::isfinite(pan_lr) ? std::clamp(pan_lr, -1.0f, 1.0f) : 0.0f;
  const float g = std::isfinite(gain) ? std::clamp(gain, 0.0f, 2.0f) : 1.0f;
  [&](auto& eng) {
    if constexpr (requires { eng.play_firework_burst(d, pan, g); }) {
      eng.play_firework_burst(d, pan, g);
    }
  }(engine_);
}

bool AudioHost::handle_key(SDL_Keycode key, SDL_Keymod mod, std::string& notice) {
  if (key == SDLK_F9) {
    const bool shift = (mod & SDL_KMOD_SHIFT) != 0;
    const auto tel = engine_.telemetry();
    if (tel.user_music_active) {
      if (shift)
        engine_.user_music_prev();
      else
        engine_.user_music_next();
      notice = std::string("your music: ") + (shift ? "previous track" : "next track");
    } else if (active_custom_idx_ >= 0) {
      if (shift)
        engine_.runtime_radio_prev();
      else
        engine_.runtime_radio_next();
      custom_popup_t0_ = std::chrono::steady_clock::now();
      custom_popup_active_ = true;
      custom_popup_station_ = active_custom_station_;
      notice = std::string("custom radio: ") + (shift ? "previous track" : "next track");
    } else {
      notice = "your music: off (enable in settings, add mp3/wav to music folder)";
    }
    return true;
  }
  return false;
}

audio::AudioTelemetry AudioHost::telemetry() {
  audio::AudioTelemetry tel = engine_.telemetry();
  if (active_custom_idx_ >= 0 && active_custom_station_ >= 0 &&
      size_t(active_custom_station_) < radio_data_.stations.size()) {
    auto& st = radio_data_.stations[size_t(active_custom_station_)];
    if (st.tracks.empty()) st.tracks.emplace_back();
    if (tel.runtime_radio_title[0] != '\0') {
      st.tracks[0].title = tel.runtime_radio_title.data();
      st.tracks[0].artist = tel.runtime_radio_artist.data();
    }
    if (tel.runtime_radio_track_seq != 0 && tel.runtime_radio_track_seq != last_custom_track_seq_) {
      last_custom_track_seq_ = tel.runtime_radio_track_seq;
      custom_popup_t0_ = std::chrono::steady_clock::now();
      custom_popup_active_ = true;
      custom_popup_station_ = active_custom_station_;
    }
    tel.radio_selected = active_custom_station_;
    const double alpha = compute_custom_popup_alpha();
    if (alpha > 0.0) {
      tel.radio_popup.station = active_custom_station_;
      tel.radio_popup.track = 0;
      tel.radio_popup.alpha = alpha;
    } else {
      tel.radio_popup = {};
    }
  } else if (custom_popup_active_ && custom_popup_station_ >= 0 &&
             size_t(custom_popup_station_) < radio_data_.stations.size()) {
    const double alpha = compute_custom_popup_alpha();
    if (alpha > 0.0 && tel.radio_popup.alpha < alpha) {
      tel.radio_popup.station = custom_popup_station_;
      tel.radio_popup.track = tel.radio_popup.station == custom_popup_station_ ? tel.radio_popup.track : -1;
      tel.radio_popup.alpha = alpha;
    } else if (alpha <= 0.0) {
      custom_popup_active_ = false;
    }
  }
  {
    std::lock_guard<std::mutex> lk(detail::logo_cycle_mutex());
    if (auto it = detail::logo_cycles().find(this); it != detail::logo_cycles().end() && it->second.active) {
      auto& st = it->second;
      constexpr double kStepS = 1.1;
      constexpr double kFadeS = 0.2;
      const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - st.t0).count();
      const double total = kStepS * double(st.stations.size());
      if (elapsed >= 0.0 && elapsed < total && !st.stations.empty()) {
        const size_t idx = std::min(st.stations.size() - 1, size_t(elapsed / kStepS));
        double alpha = 1.0;
        if (elapsed < kFadeS)
          alpha = elapsed / kFadeS;
        else if (elapsed > total - kFadeS)
          alpha = (total - elapsed) / kFadeS;
        tel.radio_popup.station = st.stations[idx];
        tel.radio_popup.track = -1;
        tel.radio_popup.alpha = std::clamp(alpha, 0.0, 1.0);
        tel.radio_popup.press = true;
      } else {
        st.active = false;
      }
    }
  }
  return tel;
}

void AudioHost::render_offline(const audio::EnginePlayer::Update& u, float* out, int frames) {
  if (engine_.sfx_decoding() && !sfx_decode_timed_out_) {
    (void)wait_sfx_decode(240.0);
  }
  engine_.set_engine_input(u);
  engine_.render_offline(out, frames);
}

}  // namespace carview
