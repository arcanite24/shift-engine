#include "titles/fh2/fh2_audio_adapter.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "audio/vfs_audio_host.h"
#include "audio_host.h"
#include "games/fh2/fh2_catalog.h"
#include "runtime/asset_audit.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace {
std::atomic<Fh2LiveAudioAdapter*> g_active_adapter{nullptr};

bool is_near_fh2_festival_hub(const drive::Vec3& pos) {
  const auto& cat = shift::games::fh2::Fh2Catalog::active_or_canonical();
  for (const auto& h : cat.festival_hub_triggers) {
    const double r = (h.radius_m > 0.0) ? h.radius_m : 350.0;
    if (std::hypot(pos.x - h.position[0], pos.z - h.position[2]) <= r) return true;
  }
  for (const auto& h : cat.hubs) {
    const double r = (h.key == "castelletto") ? 65.0 : ((h.radius_m > 0.0) ? h.radius_m : 140.0);
    if (std::hypot(pos.x - h.position[0], pos.z - h.position[2]) <= r) return true;
  }
  return false;
}
}  // namespace

Fh2LiveAudioAdapter::~Fh2LiveAudioAdapter() {
  detach();
}

bool Fh2LiveAudioAdapter::external_render_trampoline(void* ctx, float* out_stereo, size_t frames) {
  auto* self = static_cast<Fh2LiveAudioAdapter*>(ctx);
  if (!self || !self->engine_ || !self->engine_->active()) return false;
  self->engine_->render_stereo_block(out_stereo, frames);
  return true;
}

void Fh2LiveAudioAdapter::pcm_tap_trampoline(void* ctx, const float* stereo, size_t frames) {
  auto* self = static_cast<Fh2LiveAudioAdapter*>(ctx);
  if (!self || !self->generic_tap_enabled_.load(std::memory_order_acquire)) return;
  const size_t cur = self->generic_tap_frames_.load(std::memory_order_relaxed);
  if (cur >= self->generic_tap_cap_frames_) return;
  const size_t avail = std::min(frames, self->generic_tap_cap_frames_ - cur);
  std::memcpy(self->generic_tap_pcm_.data() + cur * 2u, stereo, avail * 2u * sizeof(float));
  self->generic_tap_frames_.store(cur + avail, std::memory_order_release);
}

bool Fh2LiveAudioAdapter::attach_fh2(VfsAudioHost* host, const std::filesystem::path& disc_root,
                                     const std::filesystem::path& cache_dir, const std::string& car_media,
                                     const shift::games::fh2::Fh2ActiveCarUpgrades& upgrades, double idle_rpm,
                                     double redline_rpm, const drive::Vec3& spawn_pos, bool wait_for_sfx_decode,
                                     std::string* note) {
  detach();
  auto eng = std::make_unique<shift::games::fh2::Fh2LiveAudioEngine>();
  if (!eng->open(disc_root, cache_dir, car_media, upgrades, idle_rpm, redline_rpm, spawn_pos, wait_for_sfx_decode,
                 note)) {
    return false;
  }
  host_ = host;
  engine_ = std::move(eng);
  if (host_) {
    host_->set_external_renderer(&Fh2LiveAudioAdapter::external_render_trampoline, this);
    host_->set_radio_pcm_observer(
        [this](std::shared_ptr<const std::vector<float>> pcm, int rate) { sync_music_pcm(std::move(pcm), rate); });
  }
  g_active_adapter.store(this, std::memory_order_release);
  return true;
}

void Fh2LiveAudioAdapter::attach_tap_only(VfsAudioHost* host, const std::filesystem::path& wav_path,
                                          double max_seconds) {
  if (host_ && host_ != host) detach();
  host_ = host;
  generic_tap_enabled_.store(false, std::memory_order_release);
  generic_tap_path_ = wav_path;
  const double clamped_s = std::clamp(max_seconds, 1.0, 180.0);
  generic_tap_cap_frames_ = static_cast<size_t>(clamped_s * 48000.0);
  generic_tap_pcm_.assign(generic_tap_cap_frames_ * 2u, 0.0f);
  generic_tap_frames_.store(0u, std::memory_order_release);
  generic_tap_enabled_.store(!wav_path.empty(), std::memory_order_release);
  if (host_) host_->set_pcm_tap(&Fh2LiveAudioAdapter::pcm_tap_trampoline, this);
  g_active_adapter.store(this, std::memory_order_release);
}

void Fh2LiveAudioAdapter::enable_pcm_tap(const std::filesystem::path& wav_path, double max_seconds,
                                         bool include_preroll) {
  if (engine_) {
    engine_->enable_pcm_tap(wav_path, max_seconds, include_preroll);
  } else if (host_) {
    attach_tap_only(host_, wav_path, max_seconds);
  }
}

bool Fh2LiveAudioAdapter::flush_pcm_tap(std::string* summary) {
  if (engine_ && engine_->pcm_tap_enabled()) return engine_->flush_pcm_tap(summary);
  if (!generic_tap_enabled_.load(std::memory_order_acquire)) return false;
  generic_tap_enabled_.store(false, std::memory_order_release);
  const size_t n = std::min(generic_tap_frames_.load(std::memory_order_acquire), generic_tap_cap_frames_);
  if (n == 0u || generic_tap_path_.empty()) return false;
  const bool ok = shift::games::fh2::write_fh2_pcm16_stereo_wav(generic_tap_path_, 48000, generic_tap_pcm_.data(), n);
  if (ok && summary) {
    char buf[192];
    std::snprintf(buf, sizeof(buf), "live-audio-tap: wrote %s (%zu frames, %.3fs @ 48000 Hz, source=live_sdl_tap)",
                  generic_tap_path_.string().c_str(), n, double(n) / 48000.0);
    *summary = buf;
  }
  return ok;
}

bool Fh2LiveAudioAdapter::swap_car(const std::string& car_media,
                                   const shift::games::fh2::Fh2ActiveCarUpgrades& upgrades, double idle_rpm,
                                   double redline_rpm, std::string* note) {
  return engine_ ? engine_->swap_car(car_media, upgrades, idle_rpm, redline_rpm, note) : false;
}

void Fh2LiveAudioAdapter::push_vehicle(const drive::Vehicle& vehicle, bool muted, bool vo_ducking) {
  if (!engine_ || !engine_->active()) return;
  engine_->set_muted(muted);
  engine_->set_music_duck_gain(vo_ducking ? audio::LiveMultiTitleMixer::kVoDuckGainLinear : 1.0f);
  engine_->push_vehicle(vehicle);
}

void Fh2LiveAudioAdapter::sync_music_pcm(std::shared_ptr<const std::vector<float>> stereo_pcm, int src_rate) {
  if (engine_) engine_->set_music_pcm(std::move(stereo_pcm), src_rate);
}

bool Fh2LiveAudioAdapter::play_radio_vo_subsound(uint32_t subsound_idx, float gain) {
  return engine_ ? engine_->play_radio_vo_subsound(subsound_idx, gain) : false;
}

void Fh2LiveAudioAdapter::set_music_gain(float gain) {
  if (engine_) engine_->set_music_gain(gain);
}

void Fh2LiveAudioAdapter::apply_audio_config(const AudioConfig& cfg) {
  if (!engine_) return;
  engine_->set_muted(cfg.mute || !cfg.sound);
  engine_->set_master_gain(cfg.master_volume);
  engine_->set_engine_gain(cfg.bus_mix[static_cast<size_t>(audio::Bus::kEngine)]);
  const float sfx_gain = 0.25f * (cfg.bus_mix[static_cast<size_t>(audio::Bus::kTyres)] +
                                  cfg.bus_mix[static_cast<size_t>(audio::Bus::kWind)] +
                                  cfg.bus_mix[static_cast<size_t>(audio::Bus::kAmbience)] +
                                  cfg.bus_mix[static_cast<size_t>(audio::Bus::kOtherCars)]);
  engine_->set_sfx_gain(sfx_gain);
  const bool radio_enabled = cfg.radio_on && !(host_ && host_->radio_off());
  const float music_gain =
      radio_enabled ? (0.65f * cfg.radio_volume * cfg.bus_mix[static_cast<size_t>(audio::Bus::kMusic)]) : 0.0f;
  engine_->set_music_gain(music_gain);
}

void Fh2LiveAudioAdapter::set_snapshot_mode(shift::games::fh2::Fh2AudioSnapshotMode mode) {
  if (engine_) engine_->set_snapshot_mode(mode);
}
void Fh2LiveAudioAdapter::trigger_ui(audio::UiCue cue) {
  if (engine_) engine_->trigger_ui(cue);
}
void Fh2LiveAudioAdapter::set_biome_hint(shift::games::fh2::Fh2AmbienceBiome biome) {
  if (engine_) engine_->set_biome_hint(biome);
}
void Fh2LiveAudioAdapter::trigger_freeroam_stinger(shift::games::fh2::Fh2FreeroamStinger kind) {
  if (engine_) engine_->trigger_freeroam_stinger(kind);
}

void Fh2LiveAudioAdapter::sync_rewind_tape_cue(int rewind_mode, uint32_t rewind_step_seq) {
  if ((rewind_mode == 1 && last_rewind_mode_ != 1) || (rewind_mode == 1 && rewind_step_seq != last_rewind_step_seq_))
    trigger_freeroam_stinger(shift::games::fh2::Fh2FreeroamStinger::kRewindTapeStart);
  last_rewind_mode_ = rewind_mode, last_rewind_step_seq_ = rewind_step_seq;
}

void Fh2LiveAudioAdapter::step_offline_frames(size_t frames) {
  if (!engine_ || !engine_->active() || frames == 0u) return;
  if (offline_scratch_.size() < frames * 2u) offline_scratch_.resize(frames * 2u, 0.0f);
  engine_->render_stereo_block(offline_scratch_.data(), frames);
}

void Fh2LiveAudioAdapter::detach() {
  if (g_active_adapter.load(std::memory_order_acquire) == this) {
    g_active_adapter.store(nullptr, std::memory_order_release);
  }
  if (host_) {
    host_->set_external_renderer(nullptr, nullptr);
    host_->set_pcm_tap(nullptr, nullptr);
    host_->set_radio_pcm_observer({});
  }
  generic_tap_enabled_.store(false, std::memory_order_release);
  if (engine_) engine_->shutdown(), engine_.reset();
  host_ = nullptr;
}

Fh2LiveAudioAdapter* active_fh2_audio_adapter() {
  return g_active_adapter.load(std::memory_order_acquire);
}
void configure_vfs_audio_adapter(Fh2LiveAudioAdapter& adapter, VfsAudioHost& audio_host,
                                 const std::filesystem::path& game_root, const std::filesystem::path& sound_dir,
                                 const std::filesystem::path& audio_tap_path, std::string_view game_id,
                                 std::string_view badge, const std::string& car_media,
                                 const shift::games::fh2::Fh2ActiveCarUpgrades& upgrades,
                                 const drive::Vehicle* player_vehicle, bool headless, bool start_muted) {
  if (game_id == "fh2" && !game_root.empty() && !car_media.empty()) {
    const double idle_rpm = player_vehicle ? player_vehicle->params().idle_rpm : 850.0;
    const double redline_rpm = player_vehicle ? player_vehicle->params().redline_rpm : 7500.0;
    const drive::Vec3 pos = player_vehicle ? player_vehicle->position() : drive::Vec3{};
    std::string note;
    if (adapter.attach_fh2(&audio_host, game_root, sound_dir, car_media, upgrades, idle_rpm, redline_rpm, pos,
                           /*wait_for_sfx_decode=*/headless, &note)) {
      adapter.engine()->set_muted(start_muted);
      std::printf("[%.*s] %s\n", int(badge.size()), badge.data(), note.c_str());
    } else if (!note.empty()) {
      std::fprintf(stderr, "[%.*s] fh2-live-audio fallback: %s\n", int(badge.size()), badge.data(), note.c_str());
    }
  }
  if (audio_tap_path.empty()) return;
  if (headless && adapter.fh2_active())
    adapter.enable_pcm_tap(audio_tap_path, 90.0, /*include_preroll=*/false);
  else
    adapter.attach_tap_only(&audio_host, audio_tap_path, 90.0);
}

bool load_vfs_car_engine_audio(Fh2LiveAudioAdapter& adapter, VfsAudioHost& audio_host,
                               const shift::catalog::IRacingCatalog* catalog, std::string_view media_name,
                               double idle_rpm, double redline_rpm,
                               const shift::games::fh2::Fh2ActiveCarUpgrades& upgrades) {
  int cyl = 0;
  char asp = 'N';
  bool rot = false;
  if (catalog && !media_name.empty()) {
    std::string lk(media_name);
    if (shift::core::iends_with_ascii(lk, "_slod") && lk.size() > 5u) lk.resize(lk.size() - 5u);
    if (const auto* c = catalog->find_car_by_media(lk)) {
      cyl = static_cast<int>(c->cylinder_count);
      if (c->aspiration_code != '\0') asp = c->aspiration_code;
      rot = c->is_rotary;
    }
  }
  if (adapter.fh2_active()) {
    return adapter.swap_car(std::string(media_name), upgrades, idle_rpm, redline_rpm, nullptr);
  }
  return audio_host.load_car_engine_bank(media_name, redline_rpm, cyl, asp, rot);
}

shift::games::fh2::Fh2AmbienceBiome resolve_fh2_audio_biome(bool in_workshop,
                                                            shift::games::fh2::Fh2AudioSnapshotMode snap,
                                                            std::string_view hub_name) {
  using Snap = shift::games::fh2::Fh2AudioSnapshotMode;
  using Biome = shift::games::fh2::Fh2AmbienceBiome;
  if (in_workshop) return Biome::kWorkshopFestival;
  if (snap == Snap::kRace || snap == Snap::kUiExterior) return Biome::kFestival;
  const std::string hub_lo = shift::core::lower_ascii(hub_name);
  if (hub_lo == "nice" || hub_lo == "castelletto") return Biome::kSeashore;
  return Biome::kTown;
}

void apply_fh2_frame_audio_mix(Fh2LiveAudioAdapter& adapter, const AudioConfig& cfg, const drive::Vehicle& v,
                               const Fh2AudioFrameMixParams& p) {
  if (!adapter.fh2_active()) return;
  if (auto* eng = adapter.engine()) {
    using Snap = shift::games::fh2::Fh2AudioSnapshotMode;
    using Biome = shift::games::fh2::Fh2AmbienceBiome;
    const int eff_rewind = (p.snapshot_mode == Snap::kRewind) ? std::clamp(p.rewind_mode, 0, 2) : 0;
    const Biome eff_biome =
        (p.biome != Biome::kWorkshopFestival && is_near_fh2_festival_hub(v.position())) ? Biome::kFestival : p.biome;
    adapter.set_snapshot_mode(p.snapshot_mode);
    adapter.set_biome_hint(eff_biome);
    adapter.sync_rewind_tape_cue(eff_rewind, p.rewind_step_seq);
    const float base_eng = cfg.bus_mix[static_cast<size_t>(audio::Bus::kEngine)];
    const float eng_g = (eff_rewind >= 2 || p.snapshot_mode == Snap::kLoading || p.snapshot_mode == Snap::kUiInterior)
                            ? 0.0f
                            : (p.snapshot_mode == Snap::kUiExterior ? (0.08f * base_eng) : base_eng);
    const float sfx_g = 0.25f * (cfg.bus_mix[static_cast<size_t>(audio::Bus::kTyres)] +
                                 cfg.bus_mix[static_cast<size_t>(audio::Bus::kWind)] +
                                 cfg.bus_mix[static_cast<size_t>(audio::Bus::kAmbience)] +
                                 cfg.bus_mix[static_cast<size_t>(audio::Bus::kOtherCars)]);
    const bool ui_snap = (p.snapshot_mode == Snap::kUiInterior || p.snapshot_mode == Snap::kUiExterior);
    const bool allow_festival_music = ui_snap || (eff_biome == Biome::kFestival);
    const float music_bus = cfg.bus_mix[static_cast<size_t>(audio::Bus::kMusic)];
    const float music_g = (!p.radio_off && cfg.radio_on)
                              ? (0.42f * cfg.radio_volume * music_bus)
                              : (allow_festival_music ? ((ui_snap ? 0.85f : 0.55f) * music_bus) : 0.0f);
    eng->set_rewinding(eff_rewind == 1);
    eng->set_race_audio_state(p.race_mode, p.stinger_stage);
    eng->set_engine_gain(eng_g);
    eng->set_sfx_gain(sfx_g);
    eng->set_music_gain(music_g);
    eng->set_muted(p.host_muted);
    eng->set_music_duck_gain(p.vo_ducking ? audio::LiveMultiTitleMixer::kVoDuckGainLinear : 1.0f);
    eng->push_vehicle(v);
    return;
  }
  adapter.push_vehicle(v, p.host_muted, p.vo_ducking);
}

void shutdown_vfs_audio_adapter(Fh2LiveAudioAdapter& adapter, VfsAudioHost& audio_host, std::string_view badge,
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
