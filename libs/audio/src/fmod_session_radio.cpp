#include "audio/fmod_session_engine.h"

#include <algorithm>
#include <cmath>

#include "audio/multi_title_audio.h"
#include "audio/satnav_vo.h"
#include "audio/vo_player.h"
#include "audio/xma_decode.h"
#include "shift/core/session_ledger.h"
#include "shift/core/string_utils.h"

namespace audio {
namespace fs = std::filesystem;

void FmodSessionEngine::init_native_radio_and_vo(bool wait_for_sfx_decode) {
  radio_.reset();
  off_station_idx_ = -1;
  last_music_station_ = 0;
  const std::string lang = desc_.language.empty() ? std::string("EN") : desc_.language;
  if (load_radio(root_, radio_data_, nullptr, lang) || load_radio_with_lst_fallback(lang)) {
    auto& levels = radio_data_.levels;
    const RadioLevels defaults;
    if (!std::isfinite(levels.master)) levels.master = defaults.master;
    if (!std::isfinite(levels.music)) levels.music = defaults.music;
    if (!std::isfinite(levels.dialogue)) levels.dialogue = defaults.dialogue;
    if (!std::isfinite(levels.duck)) levels.duck = defaults.duck;
    radio_ = std::make_unique<Radio>(radio_data_, 0x52414449u, /*dj=*/true);
    for (int i = 0; i < int(radio_data_.stations.size()); ++i) {
      if (radio_data_.stations[size_t(i)].off ||
          shift::core::iequals_ascii(radio_data_.stations[size_t(i)].name, desc_.off_station_name)) {
        off_station_idx_ = i;
      }
    }
    for (int idx : radio_data_.cycle) {
      if (idx >= 0 && size_t(idx) < radio_data_.stations.size() && !radio_data_.stations[size_t(idx)].off) {
        last_music_station_ = idx;
        break;
      }
    }
    auto rp = std::make_unique<RadioPlayer>(*radio_, kSampleRate, !wait_for_sfx_decode);
    if (desc_.game_id == "fh1") {
      rp->set_location_emitters(default_colorado_location_emitters(*radio_));
    } else if (desc_.game_id == "fh2") {
      init_fh2_location_radio_emitters(*rp);
    }
    rp->volume = double(music_gain() > 1e-4f ? music_gain() : 1.0f);
    radio_player_ptr_ = rp.get();
    engine_.set_radio_held(false);
    engine_.set_radio(radio_.get(), std::move(rp));
  } else {
    radio_player_ptr_ = nullptr;
    engine_.set_radio_held(true);
    (void)load_fm3_soundtrack(desc_.world_key);
  }

  engine_.set_external_buses(
      [](void* ctx, Bus bus, float* out, int frames) {
        auto& self = *static_cast<FmodSessionEngine*>(ctx);
        if (bus == Bus::kMusic) return self.mix_radio_music(out, size_t(frames));
        if (bus == Bus::kVo) return self.mix_radio_vo(out, size_t(frames));
        return self.mix_quad_ambience(out, size_t(frames));
      },
      this, &mix_levels_);

  has_vo_ = false;
  auto vo = std::make_unique<VoPlayer>(kSampleRate, !wait_for_sfx_decode);
  if (vo->load(root_, lang)) {
    engine_.set_vo_player(std::move(vo));
    has_vo_ = true;
  }

  has_satnav_ = false;
  auto sn = std::make_unique<SatNavVoPlayer>(kSampleRate);
  if (sn->load(root_, cache_dir_, lang, desc_.metric_units)) {
    engine_.set_satnav_vo(std::move(sn));
    has_satnav_ = true;
  }
}

namespace {

struct PendingTrackDecode {
  int index = -1;
  MusicTrackEntry meta{};
  MultiTitleMusicDirector::LazyDecodeFn decoder;
  std::vector<float> pcm;
  int channels = 0;
  int rate = 0;
  bool decoded = false;
};

void run_pending_decode_off_lock(PendingTrackDecode& job) {
  if (job.index >= 0 && job.decoder) {
    job.decoded =
        job.decoder(job.meta, job.pcm, job.channels, job.rate) && !job.pcm.empty() && job.channels > 0 && job.rate > 0;
  }
}

void install_pending_decode_locked(MultiTitleMusicDirector& dir, PendingTrackDecode& job) {
  if (job.index < 0 || !job.decoder) return;
  if (job.decoded) {
    (void)dir.install_decoded_pcm(job.index, std::move(job.pcm), job.channels, job.rate);
  } else {
    shift::core::audio_session_ledger().record_in_context(3u, job.meta.vfs_path, "xma_decode_failed");
    dir.mark_decode_attempted(job.index);
  }
}

}  // namespace

void FmodSessionEngine::radio_press(int dir) {
  MultiTitleMusicDirector* dir_ptr = nullptr;
  int next_idx = -1;
  PendingTrackDecode job0{};
  PendingTrackDecode job1{};
  {
    std::lock_guard<std::mutex> lock(render_mu_);
    if (radio_) {
      last_radio_off_ = false;
      engine_.radio_press(dir >= 0 ? 1 : -1);
      return;
    }
    if (!soundtrack_ || soundtrack_->track_count() == 0u) return;
    next_idx = soundtrack_->resolve_next_track_index();
    if (next_idx < 0) return;
    dir_ptr = soundtrack_.get();
    if (soundtrack_->prepare_track_decode(next_idx, job0.meta, job0.decoder)) job0.index = next_idx;
    if (soundtrack_->is_track_intro_cue(next_idx) &&
        soundtrack_->prepare_track_decode(next_idx + 1, job1.meta, job1.decoder)) {
      job1.index = next_idx + 1;
    }
  }
  run_pending_decode_off_lock(job0);
  run_pending_decode_off_lock(job1);
  std::lock_guard<std::mutex> lock(render_mu_);
  if (radio_ || soundtrack_.get() != dir_ptr) return;
  install_pending_decode_locked(*soundtrack_, job0);
  install_pending_decode_locked(*soundtrack_, job1);
  (void)soundtrack_->select_resolved_at_no_decode(next_idx, 0u);
}

void FmodSessionEngine::radio_select(int station, bool user_change) {
  std::lock_guard<std::mutex> lock(render_mu_);
  if (!radio_ || station < 0 || size_t(station) >= radio_data_.stations.size()) return;
  const bool is_off = radio_data_.stations[size_t(station)].off;
  if (!is_off) last_music_station_ = station;
  last_radio_off_ = is_off;
  engine_.radio_select(station, user_change);
}

bool FmodSessionEngine::radio_select_track(int station, std::string_view track_key, int track_index,
                                           uint32_t position_ms, bool user_change) {
  MultiTitleMusicDirector* dir_ptr = nullptr;
  int resolved = -1;
  PendingTrackDecode job0{};
  PendingTrackDecode job1{};
  {
    std::lock_guard<std::mutex> lock(render_mu_);
    if (radio_) {
      if (station < 0 || size_t(station) >= radio_data_.stations.size()) return false;
      engine_.drain_commands_if_stopped();
      if (!radio_->select_track(station, track_key, track_index, double(position_ms) * 0.001, user_change)) {
        return false;
      }
      const bool is_off = radio_data_.stations[size_t(station)].off;
      if (!is_off) last_music_station_ = station;
      last_radio_off_ = is_off;
      engine_.set_radio_held(is_off || snapshot_mode() == AudioSnapshotMode::kVideo);
      return true;
    }
    if (!soundtrack_) return false;
    resolved = soundtrack_->resolve_track_index(track_key, track_index);
    if (resolved < 0) return false;
    dir_ptr = soundtrack_.get();
    if (soundtrack_->prepare_track_decode(resolved, job0.meta, job0.decoder)) job0.index = resolved;
    if (soundtrack_->is_track_intro_cue(resolved) &&
        soundtrack_->prepare_track_decode(resolved + 1, job1.meta, job1.decoder)) {
      job1.index = resolved + 1;
    }
  }
  // Decode loose XMA tracks completely outside render_mu_ so render_stereo_block on the
  // real-time audio thread never stalls (e.g. ~280 ms FM3 *_Intro.xma decode at race start).
  run_pending_decode_off_lock(job0);
  run_pending_decode_off_lock(job1);
  std::lock_guard<std::mutex> lock(render_mu_);
  if (radio_ || soundtrack_.get() != dir_ptr) return false;
  install_pending_decode_locked(*soundtrack_, job0);
  install_pending_decode_locked(*soundtrack_, job1);
  return soundtrack_->select_resolved_at_no_decode(resolved, position_ms);
}

void FmodSessionEngine::set_radio_off(bool off) {
  if (!radio_) {
    if (off) set_music_gain(0.0f);
    return;
  }
  std::lock_guard<std::mutex> lock(render_mu_);
  if (off == last_radio_off_) return;
  last_radio_off_ = off;
  const auto tel = engine_.telemetry();
  if (tel.radio_selected >= 0 && size_t(tel.radio_selected) < radio_data_.stations.size() &&
      !radio_data_.stations[size_t(tel.radio_selected)].off) {
    last_music_station_ = tel.radio_selected;
  }
  if (off) {
    if (off_station_idx_ >= 0) {
      engine_.radio_select(off_station_idx_, false);
    } else {
      engine_.set_radio_held(true);
    }
  } else {
    engine_.set_radio_held(snapshot_mode() == AudioSnapshotMode::kVideo);
    if (last_music_station_ >= 0 && size_t(last_music_station_) < radio_data_.stations.size()) {
      engine_.radio_select(last_music_station_, false);
    }
  }
}

bool FmodSessionEngine::is_radio_off() const {
  if (!radio_) return music_gain() <= 1e-4f;
  const auto tel = engine_.telemetry();
  if (tel.radio_selected < 0 || size_t(tel.radio_selected) >= radio_data_.stations.size()) return true;
  return radio_data_.stations[size_t(tel.radio_selected)].off;
}

void FmodSessionEngine::set_radio_dj_enabled(bool on) {
  if (!on) stop_radio_vo();
  if (radio_ && on != last_radio_dj_) {
    last_radio_dj_ = on;
    engine_.radio_set_dj(on);
  }
}

void FmodSessionEngine::set_radio_time_of_day(double hour) {
  std::lock_guard<std::mutex> lock(render_mu_);
  if (radio_ && std::isfinite(hour)) engine_.radio_set_time_of_day(hour);
}

void FmodSessionEngine::radio_trigger_immediate(std::string_view gameplay_event) {
  if (radio_ && !gameplay_event.empty()) engine_.radio_trigger_immediate(gameplay_event);
}

void FmodSessionEngine::radio_trigger_special(std::string_view gameplay_event) {
  if (radio_ && !gameplay_event.empty()) engine_.radio_trigger_special(gameplay_event);
}

void FmodSessionEngine::radio_trigger_festival_update(std::string_view gameplay_event) {
  if (radio_ && !gameplay_event.empty()) engine_.radio_trigger_festival_update(gameplay_event);
}

std::string FmodSessionEngine::format_station_display_name(std::string_view raw_name) const {
  const std::string low = shift::core::lower_ascii(raw_name);
  if (desc_.game_id == "fh1") {
    if (low == "radio1" || low.find("bass") != std::string::npos) return "Horizon Bass Arena";
    if (low == "radio2" || low.find("pulse") != std::string::npos) return "Horizon Pulse";
    if (low == "radio3" || low.find("rocks") != std::string::npos) return "Horizon Rocks";
    return std::string(raw_name);
  }
  if (low == "radio1" || low.find("pulse") != std::string::npos) return "Horizon Pulse";
  if (low == "radio2" || low.find("bass") != std::string::npos) return "Horizon Bass Arena";
  if (low == "radio3" || low.find("xs") != std::string::npos || low.find("rocks") != std::string::npos) {
    return "Horizon XS";
  }
  return std::string(raw_name);
}

std::string FmodSessionEngine::now_playing_label() const {
  if (!radio_) {
    std::lock_guard<std::mutex> lock(render_mu_);
    return (soundtrack_ && soundtrack_->track_count() > 0u) ? soundtrack_->current_track_title() : std::string{};
  }
  const auto tel = engine_.telemetry();
  if (tel.radio_selected < 0 || size_t(tel.radio_selected) >= radio_data_.stations.size()) return "Radio Off";
  const auto& st = radio_data_.stations[size_t(tel.radio_selected)];
  if (st.off) return "Radio Off";
  const std::string st_label = format_station_display_name(st.name);
  int tr_idx = (tel.radio_popup.station == tel.radio_selected) ? tel.radio_popup.track : -1;
  if (tr_idx < 0) {
    std::lock_guard<std::mutex> lock(render_mu_);
    if (radio_) {
      if (auto* sched = radio_->schedule(tel.radio_selected)) {
        if (const RadioEvent* ev = sched->track_at(radio_->clock())) tr_idx = ev->track;
      }
    }
  }
  if (tr_idx >= 0 && size_t(tr_idx) < st.tracks.size()) {
    const auto& tr = st.tracks[size_t(tr_idx)];
    if (!tr.artist.empty() && !tr.title.empty()) return st_label + " | " + tr.artist + " - " + tr.title;
    if (!tr.title.empty()) return st_label + " | " + tr.title;
  }
  return st_label;
}

FmodSessionEngine::RadioHudInfo FmodSessionEngine::radio_hud_info() const {
  RadioHudInfo out{};
  if (!radio_) {
    std::lock_guard<std::mutex> lock(render_mu_);
    if (soundtrack_ && soundtrack_->track_count() > 0u) {
      out.station_idx = soundtrack_->current_track_index();
      out.off = music_gain() <= 1e-4f;
      out.station_name = audio_profile_for_game(desc_.game_id).default_soundtrack_label;
      out.track_title = soundtrack_->current_track_title();
    }
    return out;
  }
  const auto tel = engine_.telemetry();
  out.station_idx = tel.radio_selected;
  out.popup_alpha = float(std::clamp(tel.radio_popup.alpha, 0.0, 1.0));
  out.is_press = tel.radio_popup.press;
  int st_idx = (tel.radio_popup.station >= 0) ? tel.radio_popup.station : tel.radio_selected;
  if (st_idx < 0) {
    std::lock_guard<std::mutex> lock(render_mu_);
    if (radio_) st_idx = radio_->selected();
  }
  if (st_idx < 0 || size_t(st_idx) >= radio_data_.stations.size()) {
    out.off = true;
    out.station_name = "Radio Off";
    return out;
  }
  const auto& st = radio_data_.stations[size_t(st_idx)];
  out.station_idx = st_idx;
  out.off = st.off;
  out.station_name = st.off ? std::string("Radio Off") : format_station_display_name(st.name);
  if (st.off) return out;
  int tr_idx = (tel.radio_popup.station == st_idx) ? tel.radio_popup.track : -1;
  if (tr_idx < 0) {
    std::lock_guard<std::mutex> lock(render_mu_);
    if (radio_) {
      if (auto* sched = radio_->schedule(st_idx)) {
        if (const RadioEvent* ev = sched->track_at(radio_->clock())) tr_idx = ev->track;
      }
    }
  }
  if (tr_idx >= 0 && size_t(tr_idx) < st.tracks.size()) {
    out.track_title = st.tracks[size_t(tr_idx)].title;
    out.track_artist = st.tracks[size_t(tr_idx)].artist;
  }
  return out;
}

void FmodSessionEngine::trigger_vo(std::string_view trigger_id, bool interrupt, int variant) {
  if (has_vo_ && !trigger_id.empty()) {
    engine_.trigger_vo(trigger_id, interrupt, variant);
  } else if (!trigger_id.empty()) {
    shift::core::audio_session_ledger().record_in_context(4u, trigger_id, "vo_player_unavailable");
  }
}

void FmodSessionEngine::trigger_satnav(SatNavCue cue) {
  if (has_satnav_) {
    engine_.trigger_satnav(cue);
  } else if (shift::core::audio_session_ledger().enabled()) {
    shift::core::audio_session_ledger().record_in_context(4u, "satnav:" + std::to_string(int(cue)),
                                                          "satnav_unavailable");
  }
}

void FmodSessionEngine::set_satnav_enabled(bool on) {
  if (has_satnav_ && on != last_satnav_enabled_) {
    last_satnav_enabled_ = on;
    engine_.set_satnav_enabled(on);
  }
}

std::string FmodSessionEngine::active_vo_subtitle() const {
  const auto tel = engine_.telemetry();
  if (tel.vo_playing && tel.vo_active_trigger[0] != '\0') return std::string(tel.vo_active_trigger.data());
  return {};
}

void FmodSessionEngine::set_music_pcm(std::shared_ptr<const std::vector<float>> stereo_pcm, int src_rate) {
  std::lock_guard<std::mutex> lock(render_mu_);
  music_ =
      stereo_pcm && stereo_pcm->size() >= 4u && src_rate > 0 ? RadioPcm{std::move(stereo_pcm), src_rate} : RadioPcm{};
}

void FmodSessionEngine::set_soundtrack_director(std::unique_ptr<MultiTitleMusicDirector> dir) {
  std::lock_guard<std::mutex> lock(render_mu_);
  if (dir) dir->set_allow_decode_in_mix(false);
  soundtrack_ = std::move(dir);
}

bool FmodSessionEngine::play_radio_vo_subsound(uint32_t subsound_idx, float gain) {
  std::lock_guard<std::mutex> lk(control_mu_);
  stop_radio_vo();
  if (root_.empty()) return false;
  const std::string lang = desc_.language.empty() ? std::string("EN") : desc_.language;
  fs::path vo_fsb = root_ / "media" / "audio" / "radio" / ("Radio_VO_" + lang + ".fsb");
  if (!io_exists(vo_fsb)) vo_fsb = root_ / "media" / "audio" / "Radio" / ("Radio_VO_" + lang + ".fsb");
  if (!io_exists(vo_fsb)) vo_fsb = root_ / "media" / "audio" / "radio" / "Radio_VO_EN.fsb";
  if (!io_exists(vo_fsb)) return false;
  auto pcm = std::make_shared<std::vector<float>>();
  int rate = 0;
  if (!decode_fsb_subsound_stereo(vo_fsb, subsound_idx, *pcm, rate, {}, cache_dir_) || pcm->size() < 4u || rate <= 0 ||
      !pcm_has_audio_peak(*pcm)) {
    return false;
  }
  std::lock_guard<std::mutex> render_lock(render_mu_);
  radio_vo_ = {std::move(pcm), rate};
  vo_gain_ = std::isfinite(gain) ? std::clamp(gain, 0.0f, 1.5f) : 0.90f;
  radio_vo_playing_ = vo_gain_ > 0.0f;
  return true;
}

void FmodSessionEngine::stop_radio_vo() {
  std::lock_guard<std::mutex> lock(render_mu_);
  radio_vo_playing_ = false;
}

}  // namespace audio
