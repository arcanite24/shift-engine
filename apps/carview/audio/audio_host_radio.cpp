#include "audio/audio_host_internal.h"
#include "audio/audio_title_descriptor.h"
#include "audio/vfs_audio_host.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <system_error>

#include "shift/core/string_utils.h"

namespace carview {
namespace {

std::string default_dj_speaker(std::string_view game_id, std::string_view station) {
  const auto desc = audio::default_audio_title_descriptor(game_id);
  const std::string low = shift::core::lower_ascii(station);
  if (low.find("pulse") != std::string::npos && desc.dj_speakers.size() > 0u) return desc.dj_speakers[0];
  if (low.find("bass") != std::string::npos && desc.dj_speakers.size() > 1u) return desc.dj_speakers[1];
  if ((low.find("xs") != std::string::npos || low.find("rock") != std::string::npos) && desc.dj_speakers.size() > 2u) {
    return desc.dj_speakers[2];
  }
  if (!station.empty()) return std::string(station);
  return "Festival Radio";
}

}  // namespace

void VfsAudioHost::enqueue_station_switch_vo(std::string_view station) {
  if (station.empty()) return;
  std::vector<const audio::Fh2RadioLstEntry*> matches;
  for (const auto& cue : radio_vo_cues_) {
    if (cue.station == station && cue.is_stinger) matches.push_back(&cue);
  }
  if (matches.empty()) {
    for (const auto& cue : radio_vo_cues_) {
      if (cue.station == station) matches.push_back(&cue);
    }
  }
  if (matches.empty()) return;
  const auto* chosen = matches[radio_vo_rr_cursor_ % matches.size()];
  ++radio_vo_rr_cursor_;
  if (radio_vo_observer_) {
    if (chosen->fsb_subsound_index >= 0) radio_vo_observer_(uint32_t(chosen->fsb_subsound_index));
    return;
  }

  audio::VoCueRequest req{};
  req.cue_id = "radio_vo_" + std::to_string(chosen->fsb_subsound_index);
  req.speaker = !chosen->artist.empty() ? chosen->artist : default_dj_speaker(profile_.game_id, station);
  req.locale = "en";
  req.subtitle_text = req.speaker + ": You're listening to " + std::string(station);
  req.priority = audio::VoPriority::kNavigation;
  req.duration_s = 2.6;
  req.duck_music_gain = profile_.vo_duck_gain;
  if (vo_director_.enqueue(req)) {
    if (const auto* active = vo_director_.active_subtitle()) {
      last_vo_cue_id_ = active->cue_id;
      mixer_.trigger_vo_duck(static_cast<float>(active->remaining_s), active->text);
    }
  }
}

void AudioHost::init_runtime_radio(const std::filesystem::path& user_dir, const std::filesystem::path& play_dir) {
  std::filesystem::path resolved_user = user_dir;
  if (resolved_user.empty()) {
    if (!music_dir_.empty())
      resolved_user = music_dir_.parent_path();
    else if (const char* sr = std::getenv("SHIFT_STATE_ROOT"); sr && *sr)
      resolved_user = sr;
  }
  std::filesystem::path resolved_play = play_dir;
  if (resolved_play.empty()) {
    if (const char* pd = std::getenv("SHIFT_PLAY_DIR"); pd && *pd) {
      resolved_play = pd;
    } else {
      std::error_code ec;
      resolved_play = std::filesystem::current_path(ec);
    }
  }
  const std::filesystem::path user_cfg =
      resolved_user.empty() ? std::filesystem::path{} : (resolved_user / "radio_stations.json");
  const std::filesystem::path play_cfg =
      resolved_play.empty() ? std::filesystem::path{} : (resolved_play / "radio_stations.json");
  const std::filesystem::path cache_dir =
      resolved_user.empty() ? std::filesystem::path{} : (resolved_user / "radio_cache");

  runtime_radio_mgr_.configure(user_cfg, play_cfg, cache_dir);
  runtime_radio_mgr_.reload();
  runtime_radio_configured_ = true;
  last_radio_poll_ = std::chrono::steady_clock::now();
  sync_runtime_radio(true);
}

void AudioHost::ensure_runtime_radio_configured() {
  if (!runtime_radio_configured_) init_runtime_radio({});
}

void AudioHost::sync_runtime_radio(bool preserve_selection) {
  std::string prev_custom_id;
  int prev_station_idx = -1;
  if (preserve_selection) {
    if (active_custom_idx_ >= 0 && size_t(active_custom_idx_) < custom_stations_.size()) {
      prev_custom_id = custom_stations_[size_t(active_custom_idx_)].config.id;
    } else if (custom_stations_.empty() && radio_) {
      prev_station_idx = telemetry().radio_selected;
    } else if (!unified_cycle_.empty() && unified_pos_ >= 0 && size_t(unified_pos_) < unified_cycle_.size()) {
      prev_station_idx = unified_cycle_[size_t(unified_pos_)];
    }
  }

  custom_stations_ = runtime_radio_mgr_.enabled_stations();

  // Rebuild main-thread radio_data_ view: stock stations + enabled custom stations.
  radio_data_ = stock_radio_data_;
  stock_off_station_ = -1;
  std::vector<int> stock_music_cycle;
  for (int idx : stock_radio_data_.cycle) {
    if (idx >= 0 && size_t(idx) < stock_radio_data_.stations.size()) {
      if (stock_radio_data_.stations[size_t(idx)].off) {
        stock_off_station_ = idx;
      } else {
        stock_music_cycle.push_back(idx);
      }
    }
  }

  const int base_count = int(radio_data_.stations.size());
  unified_cycle_ = stock_music_cycle;
  for (size_t i = 0; i < custom_stations_.size(); ++i) {
    const auto& cs = custom_stations_[i];
    audio::RadioStation st;
    st.name = cs.config.name;
    st.off = false;
    st.is_3d = false;
    st.volume = double(cs.config.volume);
    audio::RadioTrack placeholder;
    if (!cs.tracks.empty()) {
      placeholder.title = cs.tracks[0].title;
      placeholder.artist = cs.tracks[0].artist;
    } else if (cs.youtube_pending) {
      placeholder.title = "Loading YouTube playlist...";
      placeholder.artist = cs.config.genre;
    } else {
      placeholder.title = cs.config.genre.empty() ? "No tracks" : cs.config.genre;
      placeholder.artist = cs.config.name;
    }
    st.tracks.push_back(std::move(placeholder));
    const int st_idx = base_count + int(i);
    radio_data_.stations.push_back(std::move(st));
    unified_cycle_.push_back(st_idx);
  }
  if (stock_off_station_ >= 0) {
    unified_cycle_.push_back(stock_off_station_);
  } else if (!custom_stations_.empty()) {
    audio::RadioStation off_st;
    off_st.name = "Radio4_Silent";
    off_st.off = true;
    stock_off_station_ = int(radio_data_.stations.size());
    radio_data_.stations.push_back(std::move(off_st));
    unified_cycle_.push_back(stock_off_station_);
  }
  radio_data_.cycle = unified_cycle_;

  // Build and install RuntimeRadioPlayer on AudioEngine.
  if (!custom_stations_.empty()) {
    auto player = std::make_unique<audio::RuntimeRadioPlayer>(
        kAudioRate, next_prng_seed(0x52554E54u, radio_non_blocking_), radio_non_blocking_);
    player->set_volume(cfg_.radio_on && std::isfinite(cfg_.radio_volume) ? cfg_.radio_volume : 0.0f);
    player->set_stations(custom_stations_, runtime_radio_mgr_.cache_dir());
    engine_.set_runtime_radio(std::move(player));
  } else {
    engine_.set_runtime_radio(nullptr);
  }

  // Restore selection cleanly.
  if (!prev_custom_id.empty()) {
    int found_custom = -1;
    for (size_t i = 0; i < custom_stations_.size(); ++i) {
      if (custom_stations_[i].config.id == prev_custom_id) {
        found_custom = int(i);
        break;
      }
    }
    if (found_custom >= 0) {
      const int target_st = base_count + found_custom;
      for (size_t p = 0; p < unified_cycle_.size(); ++p) {
        if (unified_cycle_[p] == target_st) {
          select_unified_station(int(p), false);
          return;
        }
      }
    }
    // Custom station was removed or disabled: fall back to first station or off.
    active_custom_idx_ = -1;
    active_custom_station_ = -1;
    if (!unified_cycle_.empty()) select_unified_station(0, false);
  } else if (prev_station_idx >= 0) {
    for (size_t p = 0; p < unified_cycle_.size(); ++p) {
      if (unified_cycle_[p] == prev_station_idx) {
        unified_pos_ = int(p);
        break;
      }
    }
  } else if (unified_pos_ < 0 || size_t(unified_pos_) >= unified_cycle_.size()) {
    unified_pos_ = 0;
  }
}

void AudioHost::select_unified_station(int unified_pos, bool show_popup) {
  if (unified_cycle_.empty()) return;
  const int n = int(unified_cycle_.size());
  unified_pos_ = ((unified_pos % n) + n) % n;
  const int st_idx = unified_cycle_[size_t(unified_pos_)];
  const int stock_count = int(stock_radio_data_.stations.size());

  if (st_idx >= stock_count && st_idx < stock_count + int(custom_stations_.size())) {
    const int custom_idx = st_idx - stock_count;
    active_custom_idx_ = custom_idx;
    active_custom_station_ = st_idx;
    if (radio_ && stock_off_station_ >= 0 && stock_off_station_ < stock_count) {
      engine_.radio_select(stock_off_station_, show_popup);
    }
    engine_.runtime_radio_select(custom_idx);
    engine_.runtime_radio_set_volume(cfg_.radio_on && std::isfinite(cfg_.radio_volume) ? cfg_.radio_volume : 0.0f);
    if (show_popup) {
      custom_popup_t0_ = std::chrono::steady_clock::now();
      custom_popup_active_ = true;
      custom_popup_station_ = st_idx;
    }
  } else {
    active_custom_idx_ = -1;
    active_custom_station_ = -1;
    engine_.runtime_radio_select(-1);
    if (radio_ && st_idx >= 0 && st_idx < stock_count) {
      engine_.radio_select(st_idx, show_popup);
    }
    if (show_popup) {
      custom_popup_t0_ = std::chrono::steady_clock::now();
      custom_popup_active_ = true;
      custom_popup_station_ = st_idx;
    } else {
      custom_popup_active_ = false;
    }
  }
}

double AudioHost::compute_custom_popup_alpha() const {
  if (!custom_popup_active_) return 0.0;
  const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - custom_popup_t0_).count();
  if (dt < 0.0 || dt >= audio::Radio::kPopupShow) return 0.0;
  if (dt < audio::Radio::kPopupFade) return dt / audio::Radio::kPopupFade;
  if (dt > audio::Radio::kPopupShow - audio::Radio::kPopupFade) {
    return (audio::Radio::kPopupShow - dt) / audio::Radio::kPopupFade;
  }
  return 1.0;
}

bool AudioHost::init_radio(const std::filesystem::path& game_root, std::string_view language,
                           std::string_view saved_station, bool non_blocking) {
  radio_non_blocking_ = non_blocking;
  if (!game_root.empty()) radio_game_root_ = game_root;
  ensure_runtime_radio_configured();
  if (!radio_tried_) {
    radio_tried_ = true;
    radio_language_ = std::string(language.empty() ? "EN" : language);
    std::string why;
    if (audio::load_radio(game_root, stock_radio_data_, &why, radio_language_)) {
      radio_ =
          std::make_unique<audio::Radio>(stock_radio_data_, next_prng_seed(0x52414449u, non_blocking), cfg_.radio_dj);
      int start_station = stock_radio_data_.cycle.empty() ? -1 : stock_radio_data_.cycle[0];
      if (!saved_station.empty()) {
        const int found = radio_->find_station(saved_station);
        if (found >= 0) start_station = found;
      }
      if (start_station >= 0) radio_->select(start_station);
      // A radio built after the first-time career set its states takes them
      // (the engine does not own it yet).
      radio_->set_dj_enabled(cfg_.radio_dj && !flow_dj_off_);
      radio_->set_switching_enabled(switching_enabled_);
      radio_->set_silent_idents(flow_silent_idents_);
      if (!flow_playlist_.empty()) radio_->set_playlist(flow_playlist_, flow_playlist_then_normal_);
      std::printf("radio: %zu stations in the cycle, %zu tracks, %zu voice clips (%s)\n",
                  stock_radio_data_.cycle.size(), stock_radio_data_.music.size(), stock_radio_data_.vo.size(),
                  stock_radio_data_.language.c_str());
    } else {
      std::fprintf(stderr, "carview: note: no radio: %s\n", why.c_str());
    }
    std::string dj_why;
    if (!audio::load_radio_dj_rules(game_root, radio_dj_rules_, &dj_why))
      std::fprintf(stderr, "carview: note: no radio DJ wristband lines: %s\n", dj_why.c_str());
  }
  sync_runtime_radio(false);
  if (!custom_stations_.empty()) {
    std::printf("runtime radio: %zu custom station(s) appended to cycle\n", custom_stations_.size());
  }
  if (radio_) {
    auto rp = std::make_unique<audio::RadioPlayer>(*radio_, kAudioRate, non_blocking);
    rp->master = kRadioMaster;
    rp->volume = cfg_.radio_on && std::isfinite(cfg_.radio_volume) ? double(cfg_.radio_volume) : 0.0;
    // Register canonical Colorado 3D location stations (Festival stages, Autoshow,
    // Workshop, Paintshop, Street Race Hubs, and Outposts).
    auto locs = audio::default_colorado_location_emitters(*radio_);
    if (!locs.empty()) rp->set_location_emitters(std::move(locs));
    engine_.set_radio(radio_.get(), std::move(rp));
  }
  if (!saved_station.empty()) {
    if (!radio_select_station_by_name(saved_station) && radio_) {
      const int sel = radio_->selected();
      for (size_t p = 0; p < unified_cycle_.size(); ++p) {
        if (unified_cycle_[p] == sel) {
          unified_pos_ = int(p);
          break;
        }
      }
    }
  } else if (radio_) {
    const int sel = radio_->selected();
    for (size_t p = 0; p < unified_cycle_.size(); ++p) {
      if (unified_cycle_[p] == sel) {
        unified_pos_ = int(p);
        break;
      }
    }
  } else if (!custom_stations_.empty()) {
    select_unified_station(0, false);
  }
  return has_radio();
}

bool AudioHost::reload_radio(std::string_view language, std::string_view saved_station) {
  if (radio_game_root_.empty()) return false;
  const std::string lang = std::string(language.empty() ? "EN" : language);
  if (radio_ && lang == radio_language_) return true;
  std::string current_station(saved_station);
  if (current_station.empty() && radio_) {
    const int sel = radio_->selected();
    if (sel >= 0 && size_t(sel) < stock_radio_data_.stations.size()) {
      current_station = stock_radio_data_.stations[size_t(sel)].name;
    }
  }
  const bool was_running = engine_.running();
  if (was_running) stop_device();
  engine_.set_radio(nullptr, nullptr);
  engine_.drain_commands_if_stopped();
  engine_.reclaim();
  radio_.reset();
  stock_radio_data_ = {};
  radio_tried_ = false;
  const bool ok = init_radio(radio_game_root_, lang, current_station, radio_non_blocking_);
  if (was_running) start_device();
  return ok;
}

void AudioHost::radio_set_time_of_day(double hour) {
  // The ambience events read it too (CurrentTime), radio or not.
  if (!std::isfinite(hour)) return;
  if (have_tod_sent_ && std::fabs(hour - last_tod_hour_) < 0.05) return;
  have_tod_sent_ = true;
  last_tod_hour_ = hour;
  engine_.radio_set_time_of_day(hour);
}

void AudioHost::note_radio_miss(audio::RadioChannel channel, std::string_view gameplay_event) {
  if (!radio_ || gameplay_event.empty() || audio::radio_has_event(stock_radio_data_, channel, gameplay_event)) return;
  for (const auto& m : radio_missed_)
    if (audio::iequals(m, gameplay_event)) return;
  radio_missed_.emplace_back(gameplay_event);
  std::fprintf(stderr, "carview: note: RadioSystem.xml has no %s line for gameplayEvent %.*s\n",
               channel == audio::RadioChannel::kSpecial     ? "special"
               : channel == audio::RadioChannel::kImmediate ? "immediate"
                                                            : "festival update",
               int(gameplay_event.size()), gameplay_event.data());
}

void AudioHost::radio_trigger_special(std::string_view gameplay_event) {
  note_radio_miss(audio::RadioChannel::kSpecial, gameplay_event);
  if (radio_) engine_.radio_trigger_special(gameplay_event);
}

void AudioHost::radio_trigger_immediate(std::string_view gameplay_event) {
  switch (audio::parse_radio_dj_state(gameplay_event)) {
    case audio::RadioDjState::kFestivalWristband:
      radio_wristband_awarded(0);
      return;
    case audio::RadioDjState::kSpecialWristband:
      radio_wristband_ready(0);
      return;
    case audio::RadioDjState::kPostRace:
      // Recognized empty radiodj.post_race state.
      return;
    case audio::RadioDjState::kCycleRadioLogos: {
      // CHudRadioCycleLogos (first_time_career Radio_Unlock): cycle through the
      // unlocked FM stations on the HUD radio popup strip.
      std::vector<int> stations;
      for (int idx : radio_data_.cycle) {
        if (idx >= 0 && size_t(idx) < radio_data_.stations.size() && !radio_data_.stations[size_t(idx)].off) {
          stations.push_back(idx);
        }
      }
      if (stations.empty()) {
        for (size_t i = 0; i < radio_data_.stations.size(); ++i) {
          if (!radio_data_.stations[i].off) stations.push_back(int(i));
        }
      }
      if (!stations.empty()) {
        std::lock_guard<std::mutex> lk(detail::logo_cycle_mutex());
        auto& st = detail::logo_cycles()[this];
        st.active = true;
        st.t0 = std::chrono::steady_clock::now();
        st.stations = std::move(stations);
      }
      return;
    }
    case audio::RadioDjState::kNone:
      break;
  }
  if (radio_) {
    audio::RadioChannel ch = audio::RadioChannel::kImmediate;
    if (audio::resolve_radio_event_channel(stock_radio_data_, audio::RadioChannel::kImmediate, gameplay_event, ch) &&
        ch != audio::RadioChannel::kImmediate) {
      if (ch == audio::RadioChannel::kFestivalUpdate) {
        radio_trigger_festival_update(gameplay_event);
      } else {
        radio_trigger_special(gameplay_event);
      }
      return;
    }
  }
  note_radio_miss(audio::RadioChannel::kImmediate, gameplay_event);
  if (radio_) engine_.radio_trigger_immediate(gameplay_event);
}

void AudioHost::radio_trigger_festival_update(std::string_view gameplay_event) {
  note_radio_miss(audio::RadioChannel::kFestivalUpdate, gameplay_event);
  if (radio_) engine_.radio_trigger_festival_update(gameplay_event);
}

void AudioHost::radio_cue(const audio::RadioDjCue& cue) {
  switch (cue.channel) {
    case audio::RadioChannel::kSpecial:
      radio_trigger_special(cue.event);
      break;
    case audio::RadioChannel::kImmediate:
      radio_trigger_immediate(cue.event);
      break;
    case audio::RadioChannel::kFestivalUpdate:
      radio_trigger_festival_update(cue.event);
      break;
  }
}

void AudioHost::radio_wristband_awarded(int level) {
  if (wristband_sting_pending_) {
    wristband_sting_pending_ = false;
    play_ui(audio::ui_wristband_unlock_play(level + 1));  // `level` is 0 based, the stings 01..07
  }
  bool cancel = false;
  const auto cues = radio_dj_wristbands_.on_awarded(level, &cancel);
  if (cancel && radio_) engine_.radio_cancel_festival_updates();
  for (const auto& c : cues) radio_cue(c);
}

void AudioHost::radio_wristband_ready(int level) {
  for (const auto& c : radio_dj_wristbands_.on_ready(level)) radio_cue(c);
}

void AudioHost::radio_festival_event_finished(int event_level, int position) {
  for (const auto& c : radio_dj_wristbands_.on_event_finished(event_level, position)) radio_cue(c);
}

void AudioHost::radio_schedule_special(std::string_view gameplay_event, double delay_s) {
  if (gameplay_event.empty() || !std::isfinite(delay_s)) return;
  if (delay_s <= 0.0) {
    radio_trigger_special(gameplay_event);
    return;
  }
  const auto now = std::chrono::steady_clock::now();
  if (delay_s >= std::chrono::duration<double>(std::chrono::steady_clock::time_point::max() - now).count()) return;
  radio_cancel_scheduled(gameplay_event);
  radio_scheduled_.push_back(
      {std::string(gameplay_event),
       now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(delay_s))});
}

void AudioHost::radio_cancel_scheduled(std::string_view gameplay_event) {
  std::erase_if(radio_scheduled_, [&](const ScheduledRadioLine& l) { return audio::iequals(l.event, gameplay_event); });
}

void AudioHost::radio_lock_viper_intro(bool lock) {
  viper_intro_locked_ = lock;
  if (radio_) engine_.radio_lock_viper_intro(lock);
}

bool AudioHost::radio_set_playlist(const std::vector<std::string>& fmodnames, bool then_normal) {
  if (fmodnames.empty()) return false;
  if (!radio_) {
    // Played once the radio is built.
    flow_playlist_ = fmodnames;
    flow_playlist_then_normal_ = then_normal;
    return false;
  }
  flow_playlist_.clear();
  // The station carrying the first track, selected here too so the station
  // cycle (custom stations included) agrees with the audio thread's pick.
  for (size_t i = 0; i < stock_radio_data_.stations.size(); ++i) {
    const auto& st = stock_radio_data_.stations[i];
    if (st.off) continue;
    const bool has = std::any_of(st.tracks.begin(), st.tracks.end(), [&](const audio::RadioTrack& t) {
      return t.name.size() == fmodnames[0].size() &&
             std::equal(t.name.begin(), t.name.end(), fmodnames[0].begin(), [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
             });
    });
    if (!has) continue;
    bool in_cycle = false;
    for (size_t p = 0; p < unified_cycle_.size(); ++p)
      if (unified_cycle_[p] == int(i)) {
        select_unified_station(int(p), false);
        in_cycle = true;
        break;
      }
    if (!in_cycle) {
      active_custom_idx_ = -1;
      active_custom_station_ = -1;
      engine_.runtime_radio_select(-1);
    }
    engine_.radio_set_playlist(fmodnames, then_normal);
    return true;
  }
  return false;
}

void AudioHost::radio_set_switching(bool on) {
  switching_enabled_ = on;
  if (radio_) engine_.radio_set_switching(on);
}

void AudioHost::radio_set_flow_dj(bool on) {
  flow_dj_off_ = !on;
  engine_.radio_set_dj(cfg_.radio_dj && !flow_dj_off_);
}

void AudioHost::radio_set_silent_idents(bool on) {
  flow_silent_idents_ = on;
  if (radio_) engine_.radio_set_silent_idents(on);
}

void AudioHost::radio_reset_flow() {
  flow_playlist_.clear();
  radio_set_flow_dj(true);
  radio_set_switching(true);
  radio_set_silent_idents(false);
  radio_cancel_playlist();
}

void AudioHost::radio_hold_popup(bool held) {
  if (radio_) engine_.radio_hold_popup(held);
}

void AudioHost::radio_stop_dj() {
  if (radio_) engine_.radio_stop_dj();
}

void AudioHost::radio_cancel_playlist() {
  if (radio_) engine_.radio_cancel_playlist();
}

bool AudioHost::radio_select_station_by_name(std::string_view substr) {
  if (!has_radio() || substr.empty()) return false;
  if (shift::core::iequals_ascii(substr, "Radio Off") && stock_off_station_ >= 0) {
    select_unified_station(int(unified_cycle_.size()) - 1, false);
    return true;
  }
  for (size_t i = 0; i < radio_data_.stations.size(); ++i) {
    if (shift::core::icontains_ascii(radio_data_.stations[i].name, substr)) {
      for (size_t p = 0; p < unified_cycle_.size(); ++p) {
        if (unified_cycle_[p] == int(i)) {
          select_unified_station(int(p), false);
          return true;
        }
      }
      if (radio_ && i < stock_radio_data_.stations.size()) {
        active_custom_idx_ = -1;
        active_custom_station_ = -1;
        engine_.runtime_radio_select(-1);
        engine_.radio_select(int(i));
        return true;
      }
    }
  }
  return false;
}

void AudioHost::init_user_music(const std::filesystem::path& music_dir, bool non_blocking) {
  music_dir_ = music_dir;
  user_music_non_blocking_ = non_blocking;
  if (music_dir_.empty()) return;
  std::error_code ec;
  if (cfg_.your_music) std::filesystem::create_directories(music_dir_, ec);
  auto um = std::make_unique<audio::UserMusicPlayer>(music_dir_, kAudioRate, next_prng_seed(0x554D5553u, non_blocking),
                                                     non_blocking);
  um->set_shuffle(cfg_.your_music_shuffle);
  um->set_volume(cfg_.your_music_volume);
  um->set_enabled(cfg_.your_music);
  const int count = um->track_count();
  if (count > 0 || cfg_.your_music)
    std::printf("your music: %d track(s) in %s (%s)\n", count, music_dir_.string().c_str(),
                cfg_.your_music ? "on" : "off");
  engine_.set_user_music(std::move(um));
  user_music_ready_ = count > 0;
}

void AudioHost::radio_press(int dir) {
  if (!has_radio() || viper_intro_locked_ || !switching_enabled_) return;
  if (custom_stations_.empty() && radio_) {
    engine_.radio_press(dir);
    return;
  }
  if (unified_cycle_.empty()) return;
  select_unified_station(unified_pos_ + (dir >= 0 ? 1 : -1), true);
}

void AudioHost::save_radio_state(drive::DriveSave& save) {
  const auto tel = telemetry();
  if (has_radio() && tel.radio_selected >= 0 && size_t(tel.radio_selected) < radio_data_.stations.size()) {
    save.radio_station = radio_data_.stations[size_t(tel.radio_selected)].name;
  } else if (radio_) {
    save.radio_station = radio_->selected_name();
  }
  save.radio_dj = cfg_.radio_dj;
  save.radio_volume = double(cfg_.radio_volume);
  save.satnav_enabled = cfg_.satnav_on;
}

}  // namespace carview
