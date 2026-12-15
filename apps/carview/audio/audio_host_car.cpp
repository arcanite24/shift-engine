#include "audio/audio_host_internal.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>

#include "cars/mods.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace detail {
namespace {
std::atomic<OpenSoundFilesFn> g_open_sf{nullptr};
std::atomic<ResolveWorldAcousticsArchiveFn> g_resolve_acoustics{nullptr};
}  // namespace

void register_title_audio_source_hooks(OpenSoundFilesFn open_sf, ResolveWorldAcousticsArchiveFn resolve_acoustics) {
  if (open_sf) g_open_sf.store(open_sf, std::memory_order_release);
  if (resolve_acoustics) g_resolve_acoustics.store(resolve_acoustics, std::memory_order_release);
}

std::unique_ptr<audio::SoundFiles> open_registered_sound_files(const std::filesystem::path& game_root,
                                                               const std::filesystem::path& state_root) {
  if (auto fn = g_open_sf.load(std::memory_order_acquire)) return fn(game_root, state_root);
  return nullptr;
}

std::filesystem::path resolve_registered_world_acoustics_archive(const std::filesystem::path& game_root,
                                                                 const std::filesystem::path& world_dir,
                                                                 const std::filesystem::path& rally_package,
                                                                 bool is_rally) {
  if (auto fn = g_resolve_acoustics.load(std::memory_order_acquire))
    return fn(game_root, world_dir, rally_package, is_rally);
  return {};
}
}  // namespace detail

void AudioHost::start_other_worker() {
  if (other_worker_.joinable()) return;
  const auto sound_dir = other_sound_dir_, game_root = other_game_root_, state_root = other_state_root_;
  other_worker_ = std::thread([this, sound_dir, game_root, state_root]() {
    std::unique_ptr<audio::SoundFiles> files;  // the worker's own: archives are not shared across threads
    if (!game_root.empty()) {
      files = detail::open_registered_sound_files(game_root, state_root);
    }
    const std::filesystem::path cache =
        !sound_dir.empty() ? sound_dir : (!state_root.empty() ? state_root / "sound-cache" : std::filesystem::path{});
    for (;;) {
      std::string media;
      {
        std::unique_lock<std::mutex> lk(other_mu_);
        other_cv_.wait(lk, [&] { return other_stop_ || !other_jobs_.empty(); });
        if (other_stop_) return;
        media = other_jobs_.front();
        other_jobs_.erase(other_jobs_.begin());
      }
      auto baked = std::make_shared<audio::BakedSound>();
      std::string err;
      bool ok = !sound_dir.empty() && audio::load_baked_sound(sound_dir, media, *baked, &err);
      if (!ok && files) ok = audio::decode_engine_sound_runtime(*files, media, cache, *baked, &err);
      if (!ok) std::fprintf(stderr, "carview: note: no engine sound for %s: %s\n", media.c_str(), err.c_str());
      std::lock_guard<std::mutex> lk(other_mu_);
      auto& s = other_sounds_[shift::core::lower_ascii(media)];
      s.done = true;
      s.ok = ok;
      if (ok) s.baked = std::move(baked);
      --other_pending_;
      other_cv_.notify_all();
    }
  });
}

void AudioHost::stop_other_worker() {
  {
    std::lock_guard<std::mutex> lk(other_mu_);
    other_stop_ = true;
  }
  other_cv_.notify_all();
  if (other_worker_.joinable()) other_worker_.join();
}

void AudioHost::prefetch_other_car_sound(std::string_view media) {
  if (media.empty() || (other_game_root_.empty() && other_sound_dir_.empty())) return;
  const std::string key = shift::core::lower_ascii(media);
  {
    std::lock_guard<std::mutex> lk(other_mu_);
    auto [it, fresh] = other_sounds_.try_emplace(key);
    it->second.last_use = other_frame_;
    if (!fresh) return;
    other_jobs_.push_back(std::string(media));
    ++other_pending_;
  }
  start_other_worker();
  other_cv_.notify_all();
}

void AudioHost::wait_other_car_sounds() {
  std::unique_lock<std::mutex> lk(other_mu_);
  other_cv_.wait(lk, [&] { return other_pending_ <= 0 || other_stop_; });
}

void AudioHost::bind_other_car_sound(uint32_t car_id, std::string_view media, double idle_rpm, double redline_rpm) {
  if (car_id == 0u || media.empty()) return;
  if (other_game_root_.empty() && other_sound_dir_.empty()) return;
  auto& b = other_bindings_[car_id];
  const std::string key = shift::core::lower_ascii(media);
  if (b.media != key) {
    if (b.attached) engine_.set_other_car_engine(car_id, nullptr);
    b = {};
    b.media = key;
    prefetch_other_car_sound(media);
  }
  b.idle = idle_rpm;
  b.redline = redline_rpm;
  b.last_frame = other_frame_;
}

void AudioHost::update_other_car_sounds() {
  ++other_frame_;
  if (other_game_root_.empty() && other_sound_dir_.empty()) return;
  if (!other_owned_ && has_sfx_) {
    // From here a car plays its own sound or, while that loads, nothing.
    engine_.set_other_car_engines_owned(true);
    other_owned_ = true;
  }
  constexpr uint64_t kReleaseFrames = 120;  // about two seconds unbound
  int attached = 0;
  for (auto it = other_bindings_.begin(); it != other_bindings_.end();) {
    auto& [id, b] = *it;
    if (other_frame_ - b.last_frame > kReleaseFrames) {
      if (b.attached) engine_.set_other_car_engine(id, nullptr);
      it = other_bindings_.erase(it);
      continue;
    }
    if (!b.attached) {
      std::shared_ptr<audio::BakedSound> baked;
      {
        std::lock_guard<std::mutex> lk(other_mu_);
        const auto s = other_sounds_.find(b.media);
        if (s != other_sounds_.end() && s->second.done && s->second.ok) baked = s->second.baked;
        if (s != other_sounds_.end()) s->second.last_use = other_frame_;
      }
      if (baked && !baked->loaded.sound.groups.empty()) {
        const auto& snd = baked->loaded.sound;
        const double idle = b.idle > 0 ? b.idle : snd.audio_rpm_idle;
        const double redline = b.redline > idle ? b.redline : std::max(snd.audio_rpm_redline, idle + 1000.0);
        auto ep = std::make_unique<audio::EnginePlayer>(snd, baked->table(), kAudioRate, idle, redline, nullptr);
        ep->master = kEngineMaster;
        if (focus_descriptor_scalar_ >= 0) ep->descriptor_scalar = focus_descriptor_scalar_;
        ep->positional = true;  // a 3D point source; SfxEngine places it
        ep->attach_owner(baked);
        engine_.set_other_car_engine(id, std::move(ep));
        b.attached = true;
      }
    } else {
      std::lock_guard<std::mutex> lk(other_mu_);
      if (const auto s = other_sounds_.find(b.media); s != other_sounds_.end()) s->second.last_use = other_frame_;
    }
    attached += b.attached ? 1 : 0;
    ++it;
  }
  other_attached_ = attached;
  // Keep the decoded sounds of the last minute of cars; the attached players
  // pin their own.
  std::lock_guard<std::mutex> lk(other_mu_);
  constexpr uint64_t kKeepFrames = 3600;
  for (auto s = other_sounds_.begin(); s != other_sounds_.end();) {
    if (s->second.done && other_frame_ - s->second.last_use > kKeepFrames)
      s = other_sounds_.erase(s);
    else
      ++s;
  }
}

bool AudioHost::load_car(const std::filesystem::path& sound_dir, const std::filesystem::path& game_root,
                         const std::filesystem::path& state_root, const std::string& car, audio::UpgradeLevels levels,
                         double idle_rpm, double redline_rpm, std::string* note) {
  // Decode and prepare the new car completely off the audio thread before swapping live,
  // avoiding stop_device()/start_device() dropouts and keeping radio/ambience continuous.
  if (!other_worker_.joinable()) {
    // The other cars' sounds come from the same files.
    other_sound_dir_ = sound_dir;
    other_game_root_ = game_root;
    other_state_root_ = state_root;
  }
  auto baked = std::make_shared<audio::BakedSound>();
  std::string err;
  bool ok = !sound_dir.empty() && audio::load_baked_sound(sound_dir, car, *baked, &err, levels);
  if (!ok && !game_root.empty()) {
    if (!sound_files_tried_) {
      sound_files_tried_ = true;
      sound_files_ = detail::open_registered_sound_files(game_root, state_root);
    }
    if (sound_files_) {
      const std::filesystem::path cache =
          !sound_dir.empty() ? sound_dir : (!state_root.empty() ? state_root / "sound-cache" : std::filesystem::path{});
      ok = audio::decode_engine_sound_runtime(*sound_files_, car, cache, *baked, &err, levels);
    }
  }
  if (!ok && (levels.intake > 0 || levels.exhaust > 0) && !sound_dir.empty()) {
    // Fallback to stock baked loops if runtime decode failed (e.g. no ffmpeg).
    ok = audio::load_baked_sound(sound_dir, car, *baked, &err, {0, 0});
  }
  if (ok && !baked->loaded.sound.groups.empty()) {
    if (!std::isfinite(idle_rpm) || idle_rpm <= 0.0) idle_rpm = baked->loaded.sound.audio_rpm_idle;
    if (!std::isfinite(redline_rpm) || redline_rpm <= idle_rpm)
      redline_rpm = std::max(baked->loaded.sound.audio_rpm_redline, idle_rpm + 1000.0);
    auto ep = std::make_unique<audio::EnginePlayer>(baked->loaded.sound, baked->table(), kAudioRate, idle_rpm,
                                                    redline_rpm, baked->intake_chuff());
    ep->master = kEngineMaster;
    if (focus_descriptor_scalar_ >= 0) ep->descriptor_scalar = focus_descriptor_scalar_;
    // Pin `baked` to the EnginePlayer so any previous car's BakedSound stays alive until
    // the audio thread retires and the main thread reclaims the old EnginePlayer.
    ep->attach_owner(baked);
    baked_sound_ = baked;
    engine_.set_engine_input({.rpm = idle_rpm});
    engine_.set_engine_player(std::move(ep));
    has_car_ = true;
    car_open_cockpit_ = baked_sound_->loaded.sound.open_cockpit;
    engine_.set_open_cockpit(car_open_cockpit_);
    if (has_sfx_ && !sfx_game_root_.empty()) {
      const auto& burble = baked_sound_->loaded.sound.burble;
      if (!burble.wavebank.empty()) {
        engine_.reload_sfx_burble(sfx_game_root_, sfx_cache_dir_, burble.wavebank, burble.burbles, burble.backfires);
      }
    }
    if (note) {
      *note = "engine sound: " + std::to_string(baked_sound_->loaded.sound.groups.size()) + " groups (L" +
              std::to_string(levels.intake) + "/L" + std::to_string(levels.exhaust) + ") from " +
              cars::mods::resolve(sound_dir / audio::baked_sound_key(car, levels)).string();
    }
  } else {
    clear_car();
    if (note) *note = err.empty() ? "no loops" : err;
  }
  return has_car_;
}

void AudioHost::clear_car() {
  engine_.set_engine_player(nullptr);
  if (!engine_.running()) engine_.reclaim();
  baked_sound_.reset();
  has_car_ = false;
  car_open_cockpit_ = false;
  engine_.set_open_cockpit(false);
}

std::string AudioHost::car_burble_bank() const {
  return baked_sound_ ? baked_sound_->loaded.sound.burble.wavebank : std::string{};
}

}  // namespace carview
