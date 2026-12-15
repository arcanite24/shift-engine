#include "audio/vfs_audio_host.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <unordered_set>

#include "audio/async_radio_decoder.h"
#include "radio_stream_decoder.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace {
using shift::core::icontains_ascii;
using shift::core::iends_with_ascii;
using shift::core::lower_ascii;

std::string stem_from_vpath(std::string_view vpath) {
  const size_t slash = vpath.find_last_of("/\\");
  std::string_view name = (slash == std::string_view::npos) ? vpath : vpath.substr(slash + 1u);
  const size_t dot = name.find_last_of('.');
  if (dot != std::string_view::npos) name = name.substr(0, dot);
  std::string out(name);
  for (char& c : out) {
    if (c == '_' || c == '-') c = ' ';
  }
  return out;
}

std::string infer_station_name(const audio::AudioTitleProfile& profile, std::string_view vpath) {
  if (!profile.default_soundtrack_label.empty()) return profile.default_soundtrack_label;
  const std::string low = lower_ascii(vpath);
  static constexpr std::pair<const char*, const char*> kStationKeywords[] = {
      {"pulse", "Horizon Pulse"},       {"bass", "Horizon Bass Arena"}, {"xs", "Horizon XS"},
      {"hospital", "Hospital Records"}, {"ninja", "Ninja Tune"},        {"innovative", "Innovative Leisure"},
      {"levante", "Levante FM"},        {"rock", "Horizon Rocks"},
  };
  for (const auto& [kw, label] : kStationKeywords) {
    if (low.find(kw) != std::string::npos) return label;
  }
  const size_t slash = vpath.find_last_of('/');
  if (slash != std::string_view::npos && slash > 0u) {
    const size_t prev_slash = vpath.find_last_of('/', slash - 1u);
    const std::string_view parent = (prev_slash == std::string_view::npos)
                                        ? vpath.substr(0, slash)
                                        : vpath.substr(prev_slash + 1u, slash - prev_slash - 1u);
    const std::string low_parent = lower_ascii(parent);
    if (!low_parent.empty() && low_parent != "music" && low_parent != "radio" && low_parent != "audio" &&
        low_parent != "media") {
      std::string nice(parent);
      for (char& c : nice) {
        if (c == '_' || c == '-') c = ' ';
      }
      if (!nice.empty()) nice[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(nice[0])));
      return nice;
    }
  }
  return profile.default_stations.empty() ? std::string("Radio") : profile.default_stations.front();
}

std::string format_track_display_title(const audio::MusicTrackEntry& meta) {
  if (!meta.artist.empty() && !meta.title.empty()) return meta.artist + " - " + meta.title;
  return meta.title;
}

}  // namespace

VfsAudioHost::~VfsAudioHost() {
  shutdown();
}

void VfsAudioHost::set_fmv_audio(FmvAudioFn fn, void* ctx) {
  fmv_audio_fn_.store(nullptr, std::memory_order_release);
  fmv_audio_ctx_.store(ctx, std::memory_order_release);
  fmv_audio_fn_.store(fn, std::memory_order_release);
}

void VfsAudioHost::set_gameplay_audio_suppressed(bool suppressed) {
  gameplay_audio_suppressed_.store(suppressed, std::memory_order_release);
}

void VfsAudioHost::set_external_renderer(ExternalRenderFn fn, void* ctx) {
  if (stream_ && !SDL_LockAudioStream(stream_)) return;
  external_render_ctx_.store(ctx, std::memory_order_release);
  external_render_fn_.store(fn, std::memory_order_release);
  if (stream_) SDL_UnlockAudioStream(stream_);
}

void VfsAudioHost::set_pcm_tap(PcmTapFn fn, void* ctx) {
  if (stream_ && !SDL_LockAudioStream(stream_)) return;
  if (fn) pcm_tap_clock_.reset();
  pcm_tap_fn_ = fn;
  pcm_tap_ctx_ = ctx;
  if (stream_) SDL_UnlockAudioStream(stream_);
}

void VfsAudioHost::set_radio_pcm_observer(RadioPcmObserverFn fn) {
  radio_pcm_observer_ = std::move(fn);
  if (radio_pcm_observer_ && radio_track_active_) {
    const auto& track = tracks_[current_track_index_];
    publish_radio_pcm(&track, track.meta.station);
  }
}

void VfsAudioHost::set_native_radio_hooks(NativeRadioHooks hooks) {
  native_radio_ = std::move(hooks);
  if (native_radio_.press_station && radio_decoder_) radio_decoder_->cancel_pending();
}

void SDLCALL VfsAudioHost::sdl_audio_callback(void* userdata, SDL_AudioStream* stream, int additional_amount,
                                              int /*total_amount*/) {
  if (!userdata || !stream || additional_amount <= 0) return;
  auto& self = *static_cast<VfsAudioHost*>(userdata);
  constexpr int kChunkFrames = 512;
  constexpr int kFrameBytes = static_cast<int>(2u * sizeof(float));
  float chunk[kChunkFrames * 2];
  int bytes_remaining = additional_amount;
  while (bytes_remaining > 0) {
    const int needed_frames = (bytes_remaining + kFrameBytes - 1) / kFrameBytes;
    const int frames = std::min(kChunkFrames, needed_frames);
    const auto tap_fn = self.pcm_tap_fn_;
    if (tap_fn) self.pcm_tap_clock_.record(size_t(frames), bytes_remaining == additional_amount);
    const auto fmv_fn = self.fmv_audio_fn_.load(std::memory_order_acquire);
    if (fmv_fn) {
      std::memset(chunk, 0, static_cast<size_t>(frames) * 2u * sizeof(float));
      fmv_fn(self.fmv_audio_ctx_.load(std::memory_order_acquire), chunk, frames);
    } else if (self.gameplay_audio_suppressed_.load(std::memory_order_acquire)) {
      std::memset(chunk, 0, static_cast<size_t>(frames) * 2u * sizeof(float));
    } else {
      const auto ext_fn = self.external_render_fn_.load(std::memory_order_acquire);
      const bool master_muted = self.mixer_.muted() || self.mixer_.master_volume() <= 1.0e-6f;
      const bool has_music_gain = self.mixer_.music_volume() > 1.0e-5f;
      const bool external =
          ext_fn && ext_fn(self.external_render_ctx_.load(std::memory_order_acquire), chunk, size_t(frames));
      if (!external) self.mixer_.render_interleaved_f32(chunk, size_t(frames));
      // The mixer advances under master mute. External renderers expose only block completion.
      if (external ? (!master_muted && has_music_gain) : (master_muted || has_music_gain)) {
        self.radio_clock_.advance(size_t(frames));
      }
    }
    if (tap_fn) tap_fn(self.pcm_tap_ctx_, chunk, size_t(frames));
    SDL_PutAudioStreamData(stream, chunk, frames * kFrameBytes);
    bytes_remaining -= frames * kFrameBytes;
  }
}

VfsAudioHost::VfsAudioHost() = default;

bool VfsAudioHost::init(const shift::vfs::VirtualFileSystem& vfs, std::string_view game_id, bool start_muted,
                        bool headless, std::string* error, bool start_radio_off) {
  shutdown();
  vfs_ = &vfs;
  headless_ = headless;
  profile_ = audio::audio_profile_for_game(game_id);
  mixer_.configure(profile_, kSampleRate);
  std::vector<uint8_t> snapshots;
  audio::SnapshotMatrix matrix;
  mixer_snapshots_.clear();
  if (vfs.read_file("media/audio/AudioMixerSnapshots.xml", snapshots) && !snapshots.empty()) {
    const std::string_view xml(reinterpret_cast<const char*>(snapshots.data()), snapshots.size());
    if (matrix.parse(xml)) mixer_snapshots_ = xml;
  }
  mixer_.configure_pause_mix(matrix.def(matrix.find("Paused")));
  mixer_.set_muted(start_muted);
  prev_gear_ = 1;
  prev_collision_ = 0.0;
  last_vo_cue_id_.clear();

  discover_music_tracks(vfs);
  if (!headless_) {
    radio_decoder_ = std::make_unique<AsyncRadioDecoder>();
    radio_decoder_->start(&vfs);
  }
  set_radio_off(start_radio_off);

  (void)load_car_engine_bank("", 7500.0);

  if (!headless_) {
    if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) == 0u) {
      if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        sdl_audio_inited_by_us_ = true;
      } else {
        const std::string msg = std::string("SDL_InitSubSystem(SDL_INIT_AUDIO) failed: ") + SDL_GetError();
        if (error) *error = msg;
        std::fprintf(stderr, "carview(audio): %s\n", msg.c_str());
        return true;
      }
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, kSampleRate};
    stream_ =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &VfsAudioHost::sdl_audio_callback, this);
    if (!stream_) {
      const std::string msg = std::string("SDL_OpenAudioDeviceStream failed: ") + SDL_GetError();
      if (error) *error = msg;
      std::fprintf(stderr, "carview(audio): no playback device (%s)\n", msg.c_str());
      device_active_ = false;
      return true;
    }
    if (!SDL_ResumeAudioStreamDevice(stream_)) {
      const std::string msg = std::string("SDL_ResumeAudioStreamDevice failed: ") + SDL_GetError();
      if (error) *error = msg;
      std::fprintf(stderr, "carview(audio): %s\n", msg.c_str());
      SDL_DestroyAudioStream(stream_);
      stream_ = nullptr;
      device_active_ = false;
      return true;
    }
    device_active_ = true;
  }
  return true;
}

void VfsAudioHost::discover_loose_xma_tracks(const shift::vfs::VirtualFileSystem& vfs) {
  std::vector<std::string> candidates = vfs.list_files("media/audio/music");
  if (candidates.empty()) candidates = vfs.list_files("audio/music");
  const std::string station =
      profile_.default_soundtrack_label.empty() ? std::string("Soundtrack") : profile_.default_soundtrack_label;
  std::unordered_set<std::string> seen;
  for (const auto& vpath : candidates) {
    if (!seen.insert(vpath).second || !iends_with_ascii(vpath, ".xma") || icontains_ascii(vpath, "_intro")) continue;
    DiscoveredTrack tr{};
    tr.meta.id = vpath;
    tr.meta.title = stem_from_vpath(vpath);
    tr.meta.station = station;
    tr.meta.vfs_path = vpath;
    tr.meta.is_loose_xma = true;
    tr.format = TrackFormat::kLooseXma;
    tracks_.push_back(std::move(tr));
  }
}

void VfsAudioHost::discover_radio_bank_tracks(const shift::vfs::VirtualFileSystem& vfs) {
  static constexpr const char* kRadioPrefixes[] = {"media/audio/radio", "audio/radio"};
  for (const char* rpref : kRadioPrefixes) {
    const std::string vo_lst_vpath = std::string(rpref) + "/radio_vo_en.lst";
    if (radio_vo_cues_.empty() && vfs.exists(vo_lst_vpath)) {
      std::vector<uint8_t> vo_bytes;
      if (vfs.read_file(vo_lst_vpath, vo_bytes, nullptr) && !vo_bytes.empty()) {
        radio_vo_cues_ = audio::parse_fh2_radio_vo_lst(
            std::string_view(reinterpret_cast<const char*>(vo_bytes.data()), vo_bytes.size()));
      }
    }
  }
  for (const char* rpref : kRadioPrefixes) {
    const std::string lst_vpath = std::string(rpref) + "/radio_music.lst";
    const std::string fsb_vpath = std::string(rpref) + "/radio_music.fsb";
    if (!vfs.exists(lst_vpath) || !vfs.exists(fsb_vpath)) continue;
    std::vector<uint8_t> lst_bytes;
    if (!vfs.read_file(lst_vpath, lst_bytes, nullptr) || lst_bytes.empty()) continue;
    auto entries = audio::parse_fh2_radio_music_lst(
        std::string_view(reinterpret_cast<const char*>(lst_bytes.data()), lst_bytes.size()));
    if (entries.empty()) continue;
    tracks_.reserve(entries.size());
    for (auto& e : entries) {
      DiscoveredTrack tr{};
      tr.meta.id = fsb_vpath + "#" + std::to_string(e.fsb_subsound_index);
      tr.meta.station = std::move(e.station);
      tr.meta.artist = std::move(e.artist);
      tr.meta.title = std::move(e.title);
      tr.meta.vfs_path = fsb_vpath;
      tr.format = TrackFormat::kFsb4Subsound;
      tr.fsb_subsound_index = e.fsb_subsound_index;
      tracks_.push_back(std::move(tr));
    }
    return;
  }

  std::unordered_set<std::string> seen;
  std::vector<DiscoveredTrack> mp3_tracks, bank_tracks;
  for (const char* prefix : {"media/audio/music", "media/audio/radio", "audio/music", "audio/radio"}) {
    for (const auto& vpath : vfs.list_files(prefix)) {
      if (!seen.insert(vpath).second) continue;
      if (iends_with_ascii(vpath, ".mp3")) {
        DiscoveredTrack tr{};
        tr.meta = {vpath, stem_from_vpath(vpath), {}, infer_station_name(profile_, vpath), vpath, false, false};
        tr.format = TrackFormat::kMp3;
        mp3_tracks.push_back(std::move(tr));
      } else if (iends_with_ascii(vpath, ".fsb") || iends_with_ascii(vpath, ".fev")) {
        DiscoveredTrack tr{};
        tr.meta = {vpath, stem_from_vpath(vpath), {}, infer_station_name(profile_, vpath), vpath, false, false};
        tr.format = TrackFormat::kBankMetadata;
        bank_tracks.push_back(std::move(tr));
      }
    }
  }
  tracks_ = !mp3_tracks.empty() ? std::move(mp3_tracks) : std::move(bank_tracks);
}

void VfsAudioHost::discover_music_tracks(const shift::vfs::VirtualFileSystem& vfs) {
  tracks_.clear();
  stations_.clear();
  radio_vo_cues_.clear();
  radio_vo_rr_cursor_ = 0u;
  cached_radio_fsb_vpath_.clear();
  cached_radio_fsb_size_ = 0u;
  cached_radio_fsb_samples_.clear();
  radio_fsb_headers_loaded_ = false;
  current_track_index_ = current_station_index_ = 0u;

  if (profile_.uses_loose_xma_music)
    discover_loose_xma_tracks(vfs);
  else
    discover_radio_bank_tracks(vfs);

  std::unordered_set<std::string> present_stations, seen_stations;
  for (const auto& tr : tracks_) {
    if (!tr.meta.station.empty()) present_stations.insert(tr.meta.station);
  }
  for (const auto& canonical : profile_.default_stations) {
    if (present_stations.count(canonical) != 0u && seen_stations.insert(canonical).second) {
      stations_.push_back(canonical);
    }
  }
  for (const auto& tr : tracks_) {
    if (!tr.meta.station.empty() && seen_stations.insert(tr.meta.station).second) stations_.push_back(tr.meta.station);
  }
  if (stations_.empty()) stations_ = profile_.default_stations;
}

bool VfsAudioHost::ensure_radio_fsb_headers_loaded(std::string_view fsb_vpath) {
  if (!vfs_ || fsb_vpath.empty()) return false;
  if (radio_fsb_headers_loaded_ && cached_radio_fsb_vpath_ == fsb_vpath) return !cached_radio_fsb_samples_.empty();
  cached_radio_fsb_vpath_ = std::string(fsb_vpath);
  cached_radio_fsb_size_ = 0u;
  cached_radio_fsb_samples_.clear();
  radio_fsb_headers_loaded_ = true;

  std::string err;
  const auto fsz = vfs_->file_size(fsb_vpath);
  if (fsz && *fsz >= 48ull) {
    std::vector<uint8_t> head;
    if (vfs_->read_file_range(fsb_vpath, 0u, 48u, head, &err) && head.size() == 48u && head[0] == 'F' &&
        head[1] == 'S' && head[2] == 'B' && head[3] == '4') {
      const uint32_t header_bytes = static_cast<uint32_t>(head[8]) | (static_cast<uint32_t>(head[9]) << 8) |
                                    (static_cast<uint32_t>(head[10]) << 16) | (static_cast<uint32_t>(head[11]) << 24);
      constexpr uint32_t kMaxHeaderBytes = 16u * 1024u * 1024u;
      if (header_bytes <= kMaxHeaderBytes && 48ull + static_cast<uint64_t>(header_bytes) <= *fsz) {
        std::vector<uint8_t> hdr_buf;
        if (vfs_->read_file_range(fsb_vpath, 0u, 48u + static_cast<size_t>(header_bytes), hdr_buf, &err) &&
            hdr_buf.size() == 48u + static_cast<size_t>(header_bytes) &&
            audio::read_fsb4(hdr_buf, cached_radio_fsb_samples_, &err, *fsz) && !cached_radio_fsb_samples_.empty()) {
          cached_radio_fsb_size_ = *fsz;
          return true;
        }
      }
    }
  }
  if (!fsz || *fsz <= 64ull * 1024ull * 1024ull) {
    std::vector<uint8_t> full;
    if (vfs_->read_file(fsb_vpath, full, &err) && full.size() >= 48u &&
        audio::read_fsb4(full, cached_radio_fsb_samples_, &err, static_cast<uint64_t>(full.size())) &&
        !cached_radio_fsb_samples_.empty()) {
      cached_radio_fsb_size_ = static_cast<uint64_t>(full.size());
      return true;
    }
  }
  return false;
}

void VfsAudioHost::ensure_track_decoded(DiscoveredTrack& track) {
  if (track.decode_attempted || !vfs_) return;
  track.decode_attempted = true;
  if (track.format == TrackFormat::kFsb4Subsound) {
    if (track.fsb_subsound_index < 0 || !ensure_radio_fsb_headers_loaded(track.meta.vfs_path)) return;
    const size_t idx = static_cast<size_t>(track.fsb_subsound_index);
    if (idx >= cached_radio_fsb_samples_.size()) return;
    std::vector<float> stereo;
    int rate = kSampleRate;
    if (!decode_full_fsb4_radio_track(*vfs_, track.meta.vfs_path, cached_radio_fsb_size_,
                                      cached_radio_fsb_samples_[idx], kSampleRate, stereo, rate, nullptr)) {
      return;
    }
    if (stereo.size() < 4u || rate <= 0) return;
    track.decoded_pcm = std::make_shared<const std::vector<float>>(std::move(stereo));
    track.decoded_rate = rate;
    return;
  }
  if (track.format == TrackFormat::kLooseXma) {
    std::vector<uint8_t> raw;
    std::string err;
    if (!vfs_->read_file(track.meta.vfs_path, raw, &err) || raw.empty()) return;
    music_director_.clear_playlist();
    if (!music_director_.load_loose_xma_track(track.meta, raw, &err)) return;
    const size_t frames = music_director_.decoded_track_frames(0);
    const int rate = music_director_.decoded_track_rate(0);
    if (frames < 2u || rate <= 0) return;
    auto pcm = std::make_shared<std::vector<float>>(frames * 2u, 0.0f);
    music_director_.set_volume(1.0f);
    music_director_.set_duck_gain(1.0f);
    music_director_.set_paused(false);
    music_director_.select_track(0);
    music_director_.mix_into(pcm->data(), frames, rate);
    music_director_.clear_playlist();
    track.decoded_pcm = std::move(pcm);
    track.decoded_rate = rate;
    return;
  }
  if (track.format == TrackFormat::kMp3) {
    std::vector<uint8_t> raw;
    std::string err;
    if (!vfs_->read_file(track.meta.vfs_path, raw, &err) || raw.empty()) return;
    std::vector<float> stereo;
    int rate = 0;
    if (!audio::decode_mp3_stereo_interleaved(raw, stereo, rate, &err) || stereo.size() < 4u || rate <= 0) return;
    track.decoded_pcm = std::make_shared<const std::vector<float>>(std::move(stereo));
    track.decoded_rate = rate;
  }
}

void VfsAudioHost::activate_track(size_t index) {
  const auto& track = tracks_[index];
  if (!publish_radio_pcm(&track, track.meta.station)) return;
  if (index != current_track_index_) {
    // Keep one decoded song resident. Remember failed decodes for this mount.
    auto& previous = tracks_[current_track_index_];
    if (previous.decoded_pcm) {
      previous.decoded_pcm.reset();
      previous.decode_attempted = false;
    }
    current_track_index_ = index;
  }
}

bool VfsAudioHost::publish_radio_pcm(const DiscoveredTrack* track, std::string_view station) {
  std::string title = track ? format_track_display_title(track->meta) : std::string{};
  std::string station_label(station);
  const auto pcm = track ? track->decoded_pcm : nullptr;
  const int rate = track ? track->decoded_rate : kSampleRate;
  if (stream_ && !SDL_LockAudioStream(stream_)) return false;
  const std::unique_ptr<SDL_AudioStream, decltype(&SDL_UnlockAudioStream)> lock(stream_, SDL_UnlockAudioStream);
  mixer_.set_music_pcm(pcm, rate, std::move(title), std::move(station_label));
  if (radio_pcm_observer_) radio_pcm_observer_(pcm, rate);
  radio_track_active_ = bool(pcm);
  radio_clock_.reset(pcm ? pcm->size() / 2u : 0u, std::clamp(rate, 8000, 192000), kSampleRate);
  return true;
}

void VfsAudioHost::play_station_from(size_t first, bool reverse) {
  if (stations_.empty()) return;
  const auto& station = stations_[current_station_index_];
  if (!headless_ && radio_decoder_) {
    async_radio_reverse_ = reverse;
    size_t picked = tracks_.size();
    (void)detail::visit_radio_tracks(tracks_.size(), first, reverse, [&](size_t i) {
      const auto& tr = tracks_[i];
      if (tr.meta.station != station) return false;
      if (tr.decode_attempted && !tr.decoded_pcm) return false;
      picked = i;
      return true;
    });
    if (picked >= tracks_.size()) {
      radio_decoder_->cancel_pending();
      publish_radio_pcm(nullptr, station);
      return;
    }
    auto& tr = tracks_[picked];
    if (tr.decoded_pcm) {
      radio_decoder_->cancel_pending();
      activate_track(picked);
      return;
    }
    if (picked != current_track_index_ && current_track_index_ < tracks_.size()) {
      auto& prev = tracks_[current_track_index_];
      if (prev.decoded_pcm) {
        prev.decoded_pcm.reset();
        prev.decode_attempted = false;
      }
    }
    current_track_index_ = picked;
    publish_radio_pcm(nullptr, station);
    RadioDecodeRequest req{};
    req.track_index = picked;
    req.meta = tr.meta;
    req.fsb_subsound_index = tr.fsb_subsound_index;
    req.default_rate = kSampleRate;
    if (tr.format == TrackFormat::kFsb4Subsound)
      req.format = RadioDecodeFormat::kFsb4Subsound;
    else if (tr.format == TrackFormat::kLooseXma)
      req.format = RadioDecodeFormat::kLooseXma;
    else if (tr.format == TrackFormat::kMp3)
      req.format = RadioDecodeFormat::kMp3;
    (void)radio_decoder_->request(std::move(req));
    return;
  }
  if (!detail::visit_radio_tracks(tracks_.size(), first, reverse, [&](size_t i) {
        auto& track = tracks_[i];
        if (track.meta.station != station) return false;
        ensure_track_decoded(track);
        if (!track.decoded_pcm) return false;
        activate_track(i);
        return true;
      })) {
    publish_radio_pcm(nullptr, station);
  }
}

void VfsAudioHost::drain_async_radio_decode() {
  if (!radio_decoder_) return;
  RadioDecodeResult res{};
  if (!radio_decoder_->take_ready(res)) return;
  if (radio_off_ || res.track_index >= tracks_.size()) return;
  auto& tr = tracks_[res.track_index];
  tr.decode_attempted = true;
  if (res.pcm && res.pcm->size() >= 4u && res.rate > 0) {
    tr.decoded_pcm = std::move(res.pcm);
    tr.decoded_rate = res.rate;
    activate_track(res.track_index);
    return;
  }
  const size_t next = async_radio_reverse_ ? (res.track_index + tracks_.size() - 1u) : (res.track_index + 1u);
  play_station_from(next, async_radio_reverse_);
}

void VfsAudioHost::update(const audio::LiveAudioTelemetry& tel, float dt) {
  if (!native_radio_.press_station) {
    drain_async_radio_decode();
    if (!radio_off_ && radio_track_active_ && radio_clock_.finished()) play_station_from(current_track_index_ + 1u);
  }
  mixer_.set_telemetry(tel);
  if (tel.gear != prev_gear_) {
    if (prev_gear_ > 0 && tel.gear > 0 && tel.rpm > tel.redline_rpm * 0.45) mixer_.trigger_gearshift_pop();
    prev_gear_ = tel.gear;
  }
  if (tel.collision_impulse > 0.12 && tel.collision_impulse > prev_collision_ + 0.05) {
    mixer_.trigger_collision_thud(static_cast<float>(tel.collision_impulse));
  }
  prev_collision_ = tel.collision_impulse;
  if (const double step_dt = detail::bounded_audio_frame_dt(dt); step_dt > 0.0) {
    vo_director_.step(step_dt);
    if (const auto* sub = vo_director_.active_subtitle()) {
      if (sub->cue_id != last_vo_cue_id_) {
        last_vo_cue_id_ = sub->cue_id;
        mixer_.trigger_vo_duck(static_cast<float>(sub->remaining_s), sub->text);
      }
    } else {
      last_vo_cue_id_.clear();
    }
  }
}

void VfsAudioHost::set_radio_off(bool off) {
  radio_off_ = off;
  if (native_radio_.set_off) {
    if (radio_decoder_) radio_decoder_->cancel_pending();
    native_radio_.set_off(off);
    return;
  }
  if (radio_off_) {
    if (radio_decoder_) radio_decoder_->cancel_pending();
    publish_radio_pcm(nullptr, "Radio Off");
  } else {
    play_station_from(current_track_index_);
  }
}

void VfsAudioHost::switch_station_delta(int delta) {
  if (native_radio_.press_station) {
    native_radio_.press_station(delta);
    radio_off_ = native_radio_.is_off ? native_radio_.is_off() : false;
    return;
  }
  if (profile_.uses_loose_xma_music || stations_.empty()) {
    if (!tracks_.empty()) delta >= 0 ? next_track() : prev_track();
    return;
  }
  // Cycle through discovered stations plus one explicit "Radio Off" slot at index stations_.size().
  const size_t total = stations_.size() + 1u;
  const size_t cur_slot = radio_off_ ? stations_.size() : (current_station_index_ % stations_.size());
  const size_t step = (delta >= 0) ? 1u : (total - 1u);
  const size_t next_slot = (cur_slot + step) % total;
  if (next_slot == stations_.size()) {
    set_radio_off(true);
    return;
  }
  radio_off_ = false;
  current_station_index_ = next_slot;
  const std::string& target_station = stations_[current_station_index_];
  play_station_from(0u);
  enqueue_station_switch_vo(target_station);
}

void VfsAudioHost::next_track() {
  if (tracks_.empty()) {
    next_station();
    return;
  }
  radio_off_ = false;
  play_station_from(current_track_index_ + 1u);
}

void VfsAudioHost::prev_track() {
  if (tracks_.empty()) {
    prev_station();
    return;
  }
  radio_off_ = false;
  play_station_from(current_track_index_ + tracks_.size() - 1u, true);
}

void VfsAudioHost::next_station() {
  switch_station_delta(1);
}
void VfsAudioHost::prev_station() {
  switch_station_delta(-1);
}
void VfsAudioHost::toggle_mute() {
  mixer_.set_muted(!mixer_.muted());
}
void VfsAudioHost::set_master_volume(float vol) {
  mixer_.set_master_volume(vol);
}
void VfsAudioHost::set_music_volume(float vol) {
  mixer_.set_music_volume(vol);
}
void VfsAudioHost::set_engine_volume(float vol) {
  mixer_.set_engine_volume(vol);
}
void VfsAudioHost::set_sfx_volume(float vol) {
  mixer_.set_sfx_volume(vol);
}
void VfsAudioHost::set_muted(bool muted) {
  mixer_.set_muted(muted);
}
bool VfsAudioHost::muted() const {
  return mixer_.muted();
}
bool VfsAudioHost::device_active() const {
  return device_active_;
}
bool VfsAudioHost::using_real_xma_engine() const {
  return mixer_.using_real_engine_samples();
}
std::string VfsAudioHost::active_engine_bank_name() const {
  return mixer_.active_engine_bank_name();
}
size_t VfsAudioHost::loaded_engine_loops() const {
  return loaded_engine_loops_;
}
size_t VfsAudioHost::discovered_track_count() const {
  return tracks_.size();
}

std::string VfsAudioHost::now_playing_label() const {
  if (native_radio_.now_playing) {
    if (std::string lbl = native_radio_.now_playing(); !lbl.empty()) return lbl;
  }
  if (radio_off_) return "Radio Off";
  if (current_track_index_ < tracks_.size() &&
      (radio_track_active_ || (!headless_ && radio_decoder_ && !stations_.empty()))) {
    const auto& tr = tracks_[current_track_index_];
    const std::string& st = tr.meta.station.empty() ? std::string("Radio") : tr.meta.station;
    const std::string track_desc = format_track_display_title(tr.meta);
    if (!track_desc.empty()) return st + " - " + track_desc;
    return st + " - Track " + std::to_string(current_track_index_ + 1u) + "/" + std::to_string(tracks_.size());
  }
  if (!stations_.empty() && current_station_index_ < stations_.size()) return stations_[current_station_index_];
  return "Radio Off";
}

std::string VfsAudioHost::active_vo_subtitle() const {
  if (native_radio_.active_vo) {
    if (std::string sub = native_radio_.active_vo(); !sub.empty()) return sub;
  }
  std::string sub = mixer_.active_subtitle();
  if (!sub.empty()) return sub;
  if (const auto* active = vo_director_.active_subtitle()) return active->text;
  return {};
}

bool VfsAudioHost::render_wav_capture(const std::filesystem::path& wav_path,
                                      std::span<const audio::LiveAudioTelemetry> frames, double frame_dt_s,
                                      audio::MultiTitleAudioStats* out_stats, std::string* error) {
  frame_dt_s = detail::bounded_audio_frame_dt(frame_dt_s);
  if (frame_dt_s == 0.0) {
    if (error) *error = "Invalid audio capture frame delta";
    return false;
  }
  std::shared_ptr<const std::vector<float>> music_pcm;
  int music_rate = kSampleRate;
  if (!muted() && !radio_off_ && radio_track_active_) {
    auto& tr = tracks_[current_track_index_];
    music_pcm = tr.decoded_pcm;
    music_rate = tr.decoded_rate;
  }
  return audio::render_wav_capture(wav_path, profile_, frames, frame_dt_s, engine_bank_, music_pcm, music_rate,
                                   kSampleRate, out_stats, error);
}

void clear_vfs_engine_bank_cache(const VfsAudioHost* host);

void VfsAudioHost::shutdown() {
  clear_vfs_engine_bank_cache(this);
  if (radio_decoder_) {
    radio_decoder_->stop();
    radio_decoder_.reset();
  }
  if (stream_) {
    SDL_DestroyAudioStream(stream_);
    stream_ = nullptr;
  }
  if (sdl_audio_inited_by_us_) {
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    sdl_audio_inited_by_us_ = false;
  }
  device_active_ = false;
  vfs_ = nullptr;
  mixer_.set_music_pcm(nullptr, kSampleRate, {}, {});
  mixer_.set_engine_sample_bank(nullptr);
  engine_bank_.reset();
  loaded_engine_loops_ = 0u;
  tracks_.clear();
  stations_.clear();
  radio_vo_cues_.clear();
  radio_vo_rr_cursor_ = 0u;
  cached_radio_fsb_vpath_.clear();
  cached_radio_fsb_size_ = 0u;
  cached_radio_fsb_samples_.clear();
  radio_fsb_headers_loaded_ = false;
  current_track_index_ = current_station_index_ = 0u;
  radio_off_ = false;
  radio_track_active_ = false;
  native_radio_ = {};
  last_vo_cue_id_.clear();
}

}  // namespace carview
