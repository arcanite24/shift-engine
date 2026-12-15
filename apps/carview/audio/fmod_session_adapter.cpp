#include "audio/fmod_session_adapter.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

#include "audio/vfs_audio_host.h"
#include "audio_host.h"
#include "runtime/asset_audit.h"
#include "settings.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace {

std::atomic<FmodSessionAdapter*> g_active_adapter{nullptr};

audio::SatNavCue roundabout_exit_cue(int exit_num) noexcept {
  switch (exit_num) {
    case 1:
      return audio::SatNavCue::kRoundaboutExit1;
    case 2:
      return audio::SatNavCue::kRoundaboutExit2;
    case 3:
      return audio::SatNavCue::kRoundaboutExit3;
    default:
      return audio::SatNavCue::kRoundaboutExit4;
  }
}

bool map_turn_cue(traffic::GpsPromptEvent::Kind kind, traffic::GpsTurnKind turn, audio::SatNavCue& out) noexcept {
  using K = traffic::GpsPromptEvent::Kind;
  using T = traffic::GpsTurnKind;
  if (turn == T::kUTurn) {
    out = audio::SatNavCue::kUTurn;
    return true;
  }
  static constexpr audio::SatNavCue kTable[5][6] = {
      {audio::SatNavCue::kTurnLeft, audio::SatNavCue::kTurnRight, audio::SatNavCue::kBearLeft,
       audio::SatNavCue::kBearRight, audio::SatNavCue::kSharpLeft, audio::SatNavCue::kSharpRight},
      {audio::SatNavCue::kNextJuncLeft, audio::SatNavCue::kNextJuncRight, audio::SatNavCue::kNextJuncBearLeft,
       audio::SatNavCue::kNextJuncBearRight, audio::SatNavCue::kNextJuncSharpLeft,
       audio::SatNavCue::kNextJuncSharpRight},
      {audio::SatNavCue::kNearLeft, audio::SatNavCue::kNearRight, audio::SatNavCue::kNearBearLeft,
       audio::SatNavCue::kNearBearRight, audio::SatNavCue::kNearSharpLeft, audio::SatNavCue::kNearSharpRight},
      {audio::SatNavCue::kFarLeft, audio::SatNavCue::kFarRight, audio::SatNavCue::kFarBearLeft,
       audio::SatNavCue::kFarBearRight, audio::SatNavCue::kFarSharpLeft, audio::SatNavCue::kFarSharpRight},
      {audio::SatNavCue::kExtendedLeft, audio::SatNavCue::kExtendedRight, audio::SatNavCue::kExtendedBearLeft,
       audio::SatNavCue::kExtendedBearRight, audio::SatNavCue::kExtendedSharpLeft,
       audio::SatNavCue::kExtendedSharpRight},
  };
  int row = -1;
  if (kind == K::kTurnNow)
    row = 0;
  else if (kind == K::kTurnNextJunction)
    row = 1;
  else if (kind == K::kTurnNear)
    row = 2;
  else if (kind == K::kTurnFar)
    row = 3;
  else if (kind == K::kTurnExtended)
    row = 4;
  int col = -1;
  if (turn == T::kLeft)
    col = 0;
  else if (turn == T::kRight)
    col = 1;
  else if (turn == T::kBearLeft)
    col = 2;
  else if (turn == T::kBearRight)
    col = 3;
  else if (turn == T::kSharpLeft)
    col = 4;
  else if (turn == T::kSharpRight)
    col = 5;
  if (row < 0 || col < 0) return false;
  out = kTable[row][col];
  return true;
}

audio::SessionVehicleFrame build_session_vehicle_frame(const drive::Vehicle& v) {
  audio::SessionVehicleFrame f{};
  const auto& vp = v.params();
  const drive::Vec3 p = v.position();
  const drive::Vec3 vel = v.velocity();
  const drive::Vec3 right = drive::rotate(v.orientation(), {1.0, 0.0, 0.0});
  const drive::Vec3 fwd = drive::rotate(v.orientation(), {0.0, 0.0, 1.0});
  f.position = {float(p.x), float(p.y), float(p.z)};
  f.velocity = {float(vel.x), float(vel.y), float(vel.z)};
  f.right = {float(right.x), float(right.y), float(right.z)};
  f.forward = {float(fwd.x), float(fwd.y), float(fwd.z)};
  f.rpm = v.rpm();
  f.idle_rpm = vp.idle_rpm;
  f.redline_rpm = vp.redline_rpm;
  f.throttle = v.applied_throttle();
  f.shaped_throttle = v.shaped_input().throttle;
  f.engine_torque = v.engine_torque(v.rpm(), f.throttle);
  f.full_torque = v.engine_torque(v.rpm(), 1.0);
  f.closed_torque = v.engine_torque(v.rpm(), 0.0);
  f.speed_mps = v.speed();
  f.gear = v.gear();
  f.shifting = v.shifting();
  f.manual_clutch_assist = (v.assists().shifting == 2);
  f.clutch = v.clutch();
  f.has_turbo = vp.has_turbo;
  f.has_supercharger = vp.has_supercharger;
  if (f.gear >= 1 && static_cast<size_t>(f.gear - 1) < vp.gears.size()) {
    f.gear_ratio = std::fabs(vp.gears[static_cast<size_t>(f.gear - 1)] * vp.final_drive);
  }
  const auto& ws = v.wheels();
  for (int wi = 0; wi < 4; ++wi) {
    auto& wf = f.wheels[size_t(wi)];
    const auto& w = ws[size_t(wi)];
    const double roll_dir = (w.omega != 0.0) ? w.omega : v.speed();
    wf.slip_ratio = float(roll_dir < 0.0 ? -w.slip_ratio : w.slip_ratio);
    wf.slip_angle = float(std::fabs(w.slip_angle));
    wf.slip_combined = float(std::hypot(w.slip_ratio, w.slip_angle));
    wf.wheel_rpm = float(w.omega * 9.5492966);
    const double sload = std::max(100.0, v.static_load(wi));
    wf.load = w.contact ? float(std::clamp(w.load / sload, 0.0, 2.0)) : 0.0f;
  }
  return f;
}

bool probe_writable_dir(const std::filesystem::path& dir) {
  if (dir.empty()) return false;
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (ec || !std::filesystem::is_directory(dir, ec)) return false;
  const auto probe = dir / ".shift_audio_write_probe";
  {
    std::ofstream out(probe, std::ios::binary | std::ios::trunc);
    if (!out.good()) return false;
    out.put('1');
    if (!out.good()) return false;
  }
  std::filesystem::remove(probe, ec);
  return true;
}

std::filesystem::path resolve_writable_sound_dir(const std::filesystem::path& requested) {
  if (probe_writable_dir(requested)) return requested;
  const auto user_dir = default_user_dir();
  if (!user_dir.empty()) {
    const auto fallback = user_dir / "sound-cache";
    if (probe_writable_dir(fallback)) return fallback;
  }
  std::error_code ec;
  const auto tmp = std::filesystem::temp_directory_path(ec);
  if (!ec && !tmp.empty()) {
    const auto fallback = tmp / "shift_fmod_audio_cache";
    if (probe_writable_dir(fallback)) return fallback;
  }
  return requested;
}

}  // namespace

bool satnav_cue_for_gps_event(const traffic::GpsPromptEvent& gev, audio::SatNavCue& out_cue) noexcept {
  using K = traffic::GpsPromptEvent::Kind;
  using T = traffic::GpsTurnKind;
  using D = traffic::GpsDestKind;
  if (gev.kind == K::kNone) return false;
  if (gev.kind == K::kDestinationSet) {
    switch (gev.dest_kind) {
      case D::kFestival:
        out_cue = audio::SatNavCue::kDestFestival;
        return true;
      case D::kFestivalRace:
        out_cue = audio::SatNavCue::kDestFestivalRace;
        return true;
      case D::kShowcase:
        out_cue = audio::SatNavCue::kDestShowcase;
        return true;
      case D::kOutpost:
        out_cue = audio::SatNavCue::kDestOutpost;
        return true;
      case D::kWorkshop:
        out_cue = audio::SatNavCue::kDestWorkshop;
        return true;
      case D::kAutoshow:
        out_cue = audio::SatNavCue::kDestAutoshow;
        return true;
      case D::kPaintShop:
        out_cue = audio::SatNavCue::kDestPaintShop;
        return true;
      case D::kRaceCentral:
        out_cue = audio::SatNavCue::kDestRaceCentral;
        return true;
      case D::kStreetRace:
        out_cue = audio::SatNavCue::kDestStreetRace;
        return true;
      default:
        out_cue = audio::SatNavCue::kDestGeneric;
        return true;
    }
  }
  if (gev.kind == K::kDestinationCannotBeSet) {
    out_cue = audio::SatNavCue::kDestCannotBeSet;
    return true;
  }
  if (gev.kind == K::kRecalculating) {
    out_cue = audio::SatNavCue::kRecalculating;
    return true;
  }
  if (gev.kind == K::kUTurn) {
    out_cue = audio::SatNavCue::kUTurn;
    return true;
  }
  if (gev.kind == K::kArrivedExtended) {
    out_cue = audio::SatNavCue::kExtendedDestination;
    return true;
  }
  if (gev.kind == K::kArrivedFar) {
    out_cue = audio::SatNavCue::kFarDestination;
    return true;
  }
  if (gev.kind == K::kArrivedNear) {
    out_cue = audio::SatNavCue::kNearDestination;
    return true;
  }
  if (gev.kind == K::kArrived) {
    out_cue = audio::SatNavCue::kArrived;
    return true;
  }
  const bool is_roundabout = (gev.turn == T::kRoundabout && gev.roundabout_exit >= 1 && gev.roundabout_exit <= 4);
  if (is_roundabout) {
    out_cue = roundabout_exit_cue(gev.roundabout_exit);
    return true;
  }
  const T eff_turn =
      (gev.turn == T::kRoundabout) ? (gev.exit_turn != T::kNone ? gev.exit_turn : T::kBearRight) : gev.turn;
  return map_turn_cue(gev.kind, eff_turn, out_cue);
}

const char* route_vo_trigger_for_dest_kind(traffic::GpsDestKind kind) noexcept {
  using D = traffic::GpsDestKind;
  switch (kind) {
    case D::kFestival:
      return "ANNARouteFestival";
    case D::kFestivalRace:
    case D::kStreetRace:
    case D::kRaceCentral:
      return "ANNARouteEvent";
    case D::kShowcase:
      return "ANNARouteShowcase";
    case D::kWorkshop:
      return "ANNARouteGarage";
    case D::kAutoshow:
      return "ANNARouteAutoshow";
    case D::kPaintShop:
      return "ANNARouteGarage";
    default:
      return nullptr;
  }
}

FmodSessionAdapter::~FmodSessionAdapter() {
  detach();
}

bool FmodSessionAdapter::external_render_trampoline(void* ctx, float* out_stereo, size_t frames) {
  auto* self = static_cast<FmodSessionAdapter*>(ctx);
  if (!self || !self->engine_ || !self->engine_->active()) return false;
  self->engine_->render_stereo_block(out_stereo, frames);
  return true;
}

void FmodSessionAdapter::pcm_tap_trampoline(void* ctx, const float* stereo, size_t frames) {
  auto* self = static_cast<FmodSessionAdapter*>(ctx);
  if (!self || !self->generic_tap_enabled_.load(std::memory_order_acquire)) return;
  const size_t cur = self->generic_tap_frames_.load(std::memory_order_relaxed);
  if (cur >= self->generic_tap_cap_frames_) return;
  const size_t avail = std::min(frames, self->generic_tap_cap_frames_ - cur);
  std::memcpy(self->generic_tap_pcm_.data() + cur * 2u, stereo, avail * 2u * sizeof(float));
  self->generic_tap_frames_.store(cur + avail, std::memory_order_release);
}

bool FmodSessionAdapter::attach(VfsAudioHost* host, const shift::vfs::VirtualFileSystem* vfs,
                                const std::filesystem::path& disc_root, const std::filesystem::path& cache_dir,
                                const audio::AudioTitleDescriptor& desc, const std::string& car_media,
                                const audio::CarAudioUpgrades& upgrades, double idle_rpm, double redline_rpm,
                                const drive::Vec3& spawn_pos, bool wait_for_sfx_decode, std::string* note) {
  detach();
  auto eng = std::make_unique<audio::FmodSessionEngine>();
  const std::array<float, 3> sp{float(spawn_pos.x), float(spawn_pos.y), float(spawn_pos.z)};
  if (!eng->open(vfs, disc_root, cache_dir, desc, car_media, upgrades, idle_rpm, redline_rpm, sp, wait_for_sfx_decode,
                 note)) {
    return false;
  }
  host_ = host;
  engine_ = std::move(eng);
  if (host_) {
    auto& mixer = engine_->audio_engine();
    if (!mixer.has_snapshot_matrix() && mixer.load_snapshot_matrix_xml(host_->mixer_snapshots()))
      mixer.activate_matrix_snapshot(audio::audio_snapshot_name(engine_->snapshot_mode()));
    host_->set_external_renderer(&FmodSessionAdapter::external_render_trampoline, this);
    if (engine_->has_native_radio()) {
      VfsAudioHost::NativeRadioHooks hooks{};
      hooks.press_station = [this](int dir) {
        if (engine_) engine_->radio_press(dir);
      };
      hooks.set_off = [this](bool off) {
        if (engine_) engine_->set_radio_off(off);
      };
      hooks.is_off = [this]() { return engine_ ? engine_->is_radio_off() : true; };
      hooks.now_playing = [this]() { return engine_ ? engine_->now_playing_label() : std::string{}; };
      hooks.active_vo = [this]() { return engine_ ? engine_->active_vo_subtitle() : std::string{}; };
      host_->set_native_radio_hooks(std::move(hooks));
    } else {
      host_->set_radio_pcm_observer(
          [this](std::shared_ptr<const std::vector<float>> pcm, int rate) { sync_music_pcm(std::move(pcm), rate); });
      host_->set_radio_vo_observer([this](uint32_t subsound) {
        if (radio_dj_enabled_) (void)play_radio_vo_subsound(subsound, 1.0f);
      });
    }
  }
  g_active_adapter.store(this, std::memory_order_release);
  return true;
}

void FmodSessionAdapter::attach_tap_only(VfsAudioHost* host, const std::filesystem::path& wav_path,
                                         double max_seconds) {
  if (host_ && host_ != host) detach();
  host_ = host;
  if (host_) host_->set_pcm_tap(nullptr, nullptr);
  generic_tap_enabled_.store(false, std::memory_order_release);
  generic_tap_path_ = wav_path;
  const double clamped_s = std::isfinite(max_seconds) ? std::clamp(max_seconds, 1.0, 180.0) : 60.0;
  generic_tap_cap_frames_ = static_cast<size_t>(clamped_s * 48000.0);
  generic_tap_pcm_.assign(generic_tap_cap_frames_ * 2u, 0.0f);
  generic_tap_frames_.store(0u, std::memory_order_release);
  generic_tap_enabled_.store(!wav_path.empty(), std::memory_order_release);
  if (host_) host_->set_pcm_tap(&FmodSessionAdapter::pcm_tap_trampoline, this);
  g_active_adapter.store(this, std::memory_order_release);
}

void FmodSessionAdapter::enable_pcm_tap(const std::filesystem::path& wav_path, double max_seconds,
                                        bool include_preroll) {
  if (engine_) {
    engine_->enable_pcm_tap(wav_path, max_seconds, include_preroll);
  } else if (host_) {
    attach_tap_only(host_, wav_path, max_seconds);
  }
}

bool FmodSessionAdapter::flush_pcm_tap(std::string* summary) {
  if (engine_ && engine_->pcm_tap_enabled()) return engine_->flush_pcm_tap(summary);
  if (!generic_tap_enabled_.load(std::memory_order_acquire)) return false;
  if (host_) host_->set_pcm_tap(nullptr, nullptr);
  generic_tap_enabled_.store(false, std::memory_order_release);
  const size_t n = std::min(generic_tap_frames_.load(std::memory_order_acquire), generic_tap_cap_frames_);
  if (n == 0u || generic_tap_path_.empty()) return false;
  const bool ok = audio::write_pcm16_stereo_wav(generic_tap_path_, 48000, generic_tap_pcm_.data(), n);
  if (ok && host_) (void)host_->write_pcm_tap_clock(generic_tap_path_, n);
  if (ok && summary) {
    char buf[192];
    std::snprintf(buf, sizeof(buf), "live-audio-tap: wrote %s (%zu frames, %.3fs @ 48000 Hz, source=live_sdl_tap)",
                  generic_tap_path_.string().c_str(), n, double(n) / 48000.0);
    *summary = buf;
  }
  return ok;
}

bool FmodSessionAdapter::swap_car(const std::string& car_media, const audio::CarAudioUpgrades& upgrades,
                                  double idle_rpm, double redline_rpm, std::string* note) {
  return engine_ ? engine_->swap_car(car_media, upgrades, idle_rpm, redline_rpm, note) : false;
}

void FmodSessionAdapter::push_vehicle(const drive::Vehicle& vehicle, bool muted) {
  if (!engine_ || !engine_->active()) return;
  engine_->set_muted(muted);
  engine_->push_vehicle_frame(build_session_vehicle_frame(vehicle));
}

void FmodSessionAdapter::push_other_cars(std::span<const audio::OtherCarAudio> cars) {
  if (engine_ && engine_->active()) engine_->push_other_cars(cars);
}

void FmodSessionAdapter::sync_music_pcm(std::shared_ptr<const std::vector<float>> stereo_pcm, int src_rate) {
  if (engine_) engine_->set_music_pcm(std::move(stereo_pcm), src_rate);
}

bool FmodSessionAdapter::play_radio_vo_subsound(uint32_t subsound_idx, float gain) {
  return engine_ ? engine_->play_radio_vo_subsound(subsound_idx, gain) : false;
}

void FmodSessionAdapter::set_music_gain(float gain) {
  if (engine_) engine_->set_music_gain(gain);
}

void FmodSessionAdapter::apply_audio_config(const AudioConfig& cfg, bool host_muted) {
  if (!engine_) return;
  engine_->set_muted(host_muted || cfg.mute || !cfg.sound);
  radio_dj_enabled_ = cfg.radio_dj;
  engine_->set_radio_dj_enabled(cfg.radio_dj);
  engine_->set_satnav_enabled(cfg.satnav_on);
  engine_->set_master_gain(cfg.master_volume);
  engine_->set_engine_gain(cfg.bus_mix[static_cast<size_t>(audio::Bus::kEngine)]);
  for (auto bus : {audio::Bus::kOtherCars, audio::Bus::kTyres, audio::Bus::kWind, audio::Bus::kAmbience,
                   audio::Bus::kMusic, audio::Bus::kUi, audio::Bus::kVo}) {
    engine_->set_mix_bus_gain(bus, cfg.bus_mix[static_cast<size_t>(bus)]);
  }
  const bool radio_enabled = cfg.radio_on && !(host_ && host_->radio_off());
  engine_->set_music_gain(radio_enabled ? cfg.radio_volume : 0.0f);
}

void FmodSessionAdapter::set_snapshot_mode(audio::AudioSnapshotMode mode) {
  if (engine_) engine_->set_snapshot_mode(mode);
}
void FmodSessionAdapter::set_biome_hint(audio::AmbienceBiome biome) {
  if (engine_) engine_->set_biome_hint(biome);
}
void FmodSessionAdapter::trigger_ui(audio::UiCue cue) {
  if (engine_) engine_->trigger_ui(cue);
}
void FmodSessionAdapter::play_ui_event(std::string_view play_name, std::string_view scene, float gain) {
  if (engine_) engine_->play_ui_event(play_name, scene, gain);
}
void FmodSessionAdapter::trigger_freeroam_stinger(audio::FreeroamStinger kind) {
  if (engine_) engine_->trigger_freeroam_stinger(kind);
}
void FmodSessionAdapter::trigger_vo(std::string_view trigger_id, bool interrupt, int variant) {
  if (engine_) engine_->trigger_vo(trigger_id, interrupt, variant);
}
void FmodSessionAdapter::trigger_satnav(audio::SatNavCue cue) {
  if (engine_) engine_->trigger_satnav(cue);
}
void FmodSessionAdapter::trigger_gps_prompt(const traffic::GpsPromptEvent& gev) {
  if (!engine_) return;
  audio::SatNavCue cue = audio::SatNavCue::kDestGeneric;
  if (satnav_cue_for_gps_event(gev, cue)) engine_->trigger_satnav(cue);
}
void FmodSessionAdapter::radio_trigger_immediate(std::string_view gameplay_event) {
  if (engine_) engine_->radio_trigger_immediate(gameplay_event);
}
void FmodSessionAdapter::radio_trigger_special(std::string_view gameplay_event) {
  if (engine_) engine_->radio_trigger_special(gameplay_event);
}
void FmodSessionAdapter::radio_trigger_festival_update(std::string_view gameplay_event) {
  if (engine_) engine_->radio_trigger_festival_update(gameplay_event);
}

void FmodSessionAdapter::sync_rewind_tape_cue(int rewind_mode, uint32_t rewind_step_seq) {
  if ((rewind_mode == 1 && last_rewind_mode_ != 1) || (rewind_mode == 1 && rewind_step_seq != last_rewind_step_seq_))
    trigger_freeroam_stinger(audio::FreeroamStinger::kRewindTapeStart);
  last_rewind_mode_ = rewind_mode, last_rewind_step_seq_ = rewind_step_seq;
}

void FmodSessionAdapter::step_offline_frames(size_t frames) {
  if (!engine_ || !engine_->active() || frames == 0u) return;
  if (offline_scratch_.size() < frames * 2u) offline_scratch_.resize(frames * 2u, 0.0f);
  engine_->render_stereo_block(offline_scratch_.data(), frames);
}

void FmodSessionAdapter::detach() {
  if (g_active_adapter.load(std::memory_order_acquire) == this) {
    g_active_adapter.store(nullptr, std::memory_order_release);
  }
  if (host_) {
    host_->set_external_renderer(nullptr, nullptr);
    host_->set_pcm_tap(nullptr, nullptr);
    host_->set_radio_pcm_observer({});
    host_->set_radio_vo_observer({});
    host_->set_native_radio_hooks({});
  }
  generic_tap_enabled_.store(false, std::memory_order_release);
  if (engine_) engine_->shutdown(), engine_.reset();
  host_ = nullptr;
  radio_dj_enabled_ = true;
}

FmodSessionAdapter* active_fmod_audio_adapter() {
  return g_active_adapter.load(std::memory_order_acquire);
}

void configure_session_audio_adapter(FmodSessionAdapter& adapter, VfsAudioHost& audio_host,
                                     const shift::vfs::VirtualFileSystem* vfs, const std::filesystem::path& game_root,
                                     const std::filesystem::path& sound_dir,
                                     const std::filesystem::path& audio_tap_path, std::string_view game_id,
                                     std::string_view badge, const std::string& car_media,
                                     const audio::CarAudioUpgrades& upgrades, const drive::Vehicle* player_vehicle,
                                     bool headless, bool start_muted) {
  if ((vfs || !game_root.empty()) && !car_media.empty()) {
    const double idle_rpm = player_vehicle ? player_vehicle->params().idle_rpm : 850.0;
    const double redline_rpm = player_vehicle ? player_vehicle->params().redline_rpm : 7500.0;
    const drive::Vec3 pos = player_vehicle ? player_vehicle->position() : drive::Vec3{};
    const auto desc = audio::default_audio_title_descriptor(game_id);
    const auto effective_sound_dir = resolve_writable_sound_dir(sound_dir);
    std::string note;
    if (adapter.attach(&audio_host, vfs, game_root, effective_sound_dir, desc, car_media, upgrades, idle_rpm,
                       redline_rpm, pos, /*wait_for_sfx_decode=*/headless, &note)) {
      adapter.engine()->set_muted(start_muted);
      std::printf("[%.*s] %s\n", int(badge.size()), badge.data(), note.c_str());
    } else if (!note.empty()) {
      std::fprintf(stderr, "[%.*s] fmod-session-audio fallback: %s\n", int(badge.size()), badge.data(), note.c_str());
    }
  }
  if (audio_tap_path.empty()) return;
  if (headless && adapter.active())
    adapter.enable_pcm_tap(audio_tap_path, 90.0, /*include_preroll=*/false);
  else
    adapter.attach_tap_only(&audio_host, audio_tap_path, 90.0);
}

bool load_session_car_engine_audio(FmodSessionAdapter& adapter, VfsAudioHost& audio_host,
                                   const shift::catalog::IRacingCatalog* catalog, std::string_view media_name,
                                   double idle_rpm, double redline_rpm, const audio::CarAudioUpgrades& upgrades) {
  std::string media(media_name);
  if (shift::core::iends_with_ascii(media, "_slod")) media.resize(media.size() - 5u);
  if (adapter.active()) return adapter.swap_car(media, upgrades, idle_rpm, redline_rpm, nullptr);
  const auto* car = catalog && !media.empty() ? catalog->find_car_by_media(media) : nullptr;
  return audio_host.load_car_engine_bank(media, redline_rpm, car ? car->cylinder_count : 0,
                                         car ? car->aspiration_code : 'N', car && car->is_rotary);
}

void apply_session_frame_audio_mix(FmodSessionAdapter& adapter, const AudioConfig& cfg, const drive::Vehicle& v,
                                   const SessionAudioFrameMixParams& p) {
  if (!adapter.active()) return;
  auto& eng = *adapter.engine();
  const int eff_rewind = p.snapshot_mode == audio::AudioSnapshotMode::kRewind ? std::clamp(p.rewind_mode, 0, 2) : 0;
  adapter.set_snapshot_mode(p.snapshot_mode);
  adapter.set_biome_hint(p.biome);
  adapter.sync_rewind_tape_cue(eff_rewind, p.rewind_step_seq);
  adapter.apply_audio_config(cfg, p.host_muted);
  if (p.radio_off) eng.set_music_gain(0.0f);
  eng.set_radio_time_of_day(p.time_of_day_hour);
  eng.set_rewinding(eff_rewind == 1);
  eng.set_race_audio_state(p.race_mode, p.stinger_stage);
  adapter.push_vehicle(v, p.host_muted || cfg.mute || !cfg.sound);
}

void shutdown_session_audio_adapter(FmodSessionAdapter& adapter, VfsAudioHost& audio_host, std::string_view badge,
                                    const std::filesystem::path& audit_out_path) {
  std::string tap_sum;
  if (adapter.flush_pcm_tap(&tap_sum)) std::printf("[%.*s] %s\n", int(badge.size()), badge.data(), tap_sum.c_str());
  if (!audit_out_path.empty()) {
    std::string aerr;
    (void)write_asset_audit_json(audit_out_path, active_multi_game_asset_audit(), aerr);
  }
  adapter.detach();
  audio_host.shutdown();
}

}  // namespace carview
