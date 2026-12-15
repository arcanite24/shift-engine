#include "audio/audio_host_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <system_error>

#include "shift/core/string_utils.h"

namespace carview {

bool AudioHost::init_sfx(const std::filesystem::path& game_root, const std::filesystem::path& cache_dir,
                         const std::string& burble_bank, const std::filesystem::path& state_root) {
  if (game_root.empty()) return false;
  if (!mixer_configs_tried_) {
    mixer_configs_tried_ = true;
    const bool was_running = engine_.running();
    if (was_running) stop_device();
    std::string mnote;
    if (engine_.load_mixer_configs(game_root, &mnote, state_root)) {
      std::printf("%s\n", mnote.c_str());
      engine_.activate_matrix_snapshot("FreeRoam");
    }
    if (was_running) start_device();
  }
  if (!sfx_tried_) {
    sfx_tried_ = true;
    sfx_game_root_ = game_root;
    sfx_cache_dir_ = cache_dir;
    auto sfx = std::make_unique<audio::SfxEngine>(kAudioRate);
    std::string snote;
    if (sfx->load(game_root, cache_dir, burble_bank, &snote, state_root)) {
      std::printf("%s\n", snote.c_str());
      if (!state_root.empty()) {
        std::string rnote;
        if (sfx->load_rally_sfx(state_root, cache_dir, &rnote) && !rnote.empty()) {
          std::printf("%s\n", rnote.c_str());
        }
        rally_sfx_tried_ = true;
      }
      ui_catalog_ = sfx->ui_catalog();
      if (ui_catalog_)
        std::printf("sfx engine: ui4audio %zu events, %d samples\n", ui_catalog_->events().size(),
                    ui_catalog_->sample_count());
      engine_.set_sfx_engine(std::move(sfx));
      has_sfx_ = true;
    }
    tires_cfg_.load(game_root, nullptr, state_root);
    engine_.init_ui_music(game_root, cache_dir);
  }
  return has_sfx_;
}

bool AudioHost::init_satnav(const std::filesystem::path& game_root, const std::filesystem::path& cache_dir,
                            std::string_view language, bool metric) {
  if (game_root.empty()) return false;
  satnav_game_root_ = game_root;
  satnav_cache_dir_ = cache_dir;
  satnav_language_ = std::string(language.empty() ? "EN" : language);
  satnav_metric_ = metric;
  if (!satnav_tried_) {
    satnav_tried_ = true;
    auto sn = std::make_unique<audio::SatNavVoPlayer>(kAudioRate);
    sn->set_enabled(cfg_.satnav_on);
    std::string snote;
    if (sn->load(game_root, cache_dir, satnav_language_, satnav_metric_, &snote)) {
      std::printf("%s\n", snote.c_str());
      engine_.set_satnav_vo(std::move(sn));
      has_satnav_ = true;
    }
  }
  return has_satnav_;
}

bool AudioHost::reload_satnav(std::string_view language, bool metric) {
  if (satnav_game_root_.empty()) return false;
  const std::string lang = std::string(language.empty() ? "EN" : language);
  if (has_satnav_ && lang == satnav_language_ && metric == satnav_metric_) return true;
  satnav_language_ = lang;
  satnav_metric_ = metric;
  auto sn = std::make_unique<audio::SatNavVoPlayer>(kAudioRate);
  sn->set_enabled(cfg_.satnav_on);
  std::string snote;
  if (sn->load(satnav_game_root_, satnav_cache_dir_, satnav_language_, satnav_metric_, &snote)) {
    std::printf("%s\n", snote.c_str());
    engine_.set_satnav_vo(std::move(sn));
    has_satnav_ = true;
    return true;
  }
  return false;
}

void AudioHost::set_ui_music(audio::AudioEngine::UiMusicMode mode) {
  if (mode == last_ui_music_) return;
  last_ui_music_ = mode;
  engine_.set_ui_music(mode);
}

void AudioHost::set_boot_muted(bool muted) {
  if (muted == boot_muted_) return;
  boot_muted_ = muted;
  engine_.set_boot_muted(muted);
}

void AudioHost::set_blocking_load(bool on) {
  if (on) set_ui_music(audio::AudioEngine::UiMusicMode::kNone);
  last_loading_ = on;
  if (engine_.has_snapshot_matrix())
    sync_gameplay_snapshot();
  else
    engine_.set_snapshot(snap_loading_, on);
}

uint8_t AudioHost::map_tire_surface_group(std::string_view physics_surface) const {
  auto low = [](std::string_view sv) {
    std::string s(sv);
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
  };
  const std::string s = low(physics_surface);
  if (s.find("mud") != std::string::npos) return 5;
  if (const auto* e = tires_cfg_.find_surface(physics_surface)) {
    const std::string g = low(e->lod1_group);
    if (g.find("mud") != std::string::npos) return 5;
    if (g.find("offroad") != std::string::npos || g.find("dirt") != std::string::npos ||
        g.find("gravel") != std::string::npos || g.find("sand") != std::string::npos ||
        g.find("snow") != std::string::npos) {
      return 1;
    }
    if (g.find("grass") != std::string::npos || g.find("leaf") != std::string::npos ||
        g.find("leaves") != std::string::npos || g.find("foliage") != std::string::npos) {
      return 2;
    }
    if (g.find("brick") != std::string::npos || g.find("cobble") != std::string::npos ||
        g.find("rumble") != std::string::npos || g.find("curb") != std::string::npos ||
        g.find("kerb") != std::string::npos) {
      return 3;
    }
    if (g.find("trackway") != std::string::npos || g.find("wood") != std::string::npos ||
        g.find("metal") != std::string::npos || g.find("bridge") != std::string::npos ||
        g.find("steel") != std::string::npos || g.find("grate") != std::string::npos) {
      return 4;
    }
    return 0;
  }
  if (s.find("grass") != std::string::npos || s.find("leaf") != std::string::npos ||
      s.find("leaves") != std::string::npos || s.find("foliage") != std::string::npos) {
    return 2;
  }
  if (s.find("dirt") != std::string::npos || s.find("gravel") != std::string::npos ||
      s.find("sand") != std::string::npos || s.find("snow") != std::string::npos) {
    return 1;
  }
  if (s.find("brick") != std::string::npos || s.find("cobble") != std::string::npos ||
      s.find("rumble") != std::string::npos || s.find("curb") != std::string::npos ||
      s.find("kerb") != std::string::npos) {
    return 3;
  }
  if (s.find("wood") != std::string::npos || s.find("track") != std::string::npos ||
      s.find("metal") != std::string::npos || s.find("bridge") != std::string::npos ||
      s.find("steel") != std::string::npos || s.find("grate") != std::string::npos ||
      s.find("cattle") != std::string::npos) {
    return 4;
  }
  return 0;
}

int16_t AudioHost::map_tire_surface_index(std::string_view physics_surface) const {
  if (const auto* e = tires_cfg_.find_surface(physics_surface)) {
    return int16_t(e->surface_index);
  }
  std::string s(physics_surface);
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  if (s.find("leaf") != std::string::npos || s.find("leaves") != std::string::npos ||
      s.find("foliage") != std::string::npos) {
    return 51;
  }
  if (s.find("mud") != std::string::npos) return 20;
  if (s.find("grass") != std::string::npos) return 15;
  if (s.find("dirt") != std::string::npos || s.find("gravel") != std::string::npos ||
      s.find("sand") != std::string::npos || s.find("snow") != std::string::npos) {
    return 10;
  }
  if (s.find("brick") != std::string::npos || s.find("cobble") != std::string::npos ||
      s.find("rumble") != std::string::npos || s.find("curb") != std::string::npos ||
      s.find("kerb") != std::string::npos) {
    return 30;
  }
  if (s.find("wood") != std::string::npos || s.find("track") != std::string::npos ||
      s.find("metal") != std::string::npos || s.find("bridge") != std::string::npos ||
      s.find("steel") != std::string::npos || s.find("grate") != std::string::npos ||
      s.find("cattle") != std::string::npos) {
    return 40;
  }
  return 0;
}

bool AudioHost::init_codriver(const std::filesystem::path& rally_package_dir, const std::filesystem::path& cache_dir,
                              std::string_view language) {
  if (rally_package_dir.empty()) return false;
  if (!codriver_tried_) {
    codriver_tried_ = true;
    auto cd = std::make_unique<audio::CoDriverVoPlayer>(kAudioRate);
    std::string note;
    if (cd->load(rally_package_dir, cache_dir, language, &note)) {
      std::printf("%s\n", note.c_str());
      engine_.set_codriver_vo(std::move(cd));
      has_codriver_ = true;
    }
  }
  return has_codriver_;
}

bool AudioHost::init_vo(const std::filesystem::path& game_root, std::string_view language) {
  if (game_root.empty()) return false;
  vo_game_root_ = game_root;
  engine_.set_vo_base_root(game_root);
  if (!vo_tried_) {
    vo_tried_ = true;
    vo_language_ = std::string(language.empty() ? "EN" : language);
    auto vp = std::make_unique<audio::VoPlayer>(kAudioRate, true);
    std::string note;
    if (vp->load(game_root, vo_language_, &note)) {
      std::printf("%s\n", note.c_str());
      engine_.set_vo_player(std::move(vp));
      has_vo_ = true;
    }
  }
  return has_vo_;
}

bool AudioHost::reload_vo(std::string_view language) {
  if (vo_game_root_.empty()) return false;
  const std::string lang = std::string(language.empty() ? "EN" : language);
  if (has_vo_ && lang == vo_language_) return true;
  vo_language_ = lang;
  auto vp = std::make_unique<audio::VoPlayer>(kAudioRate, true);
  std::string note;
  if (vp->load(vo_game_root_, vo_language_, &note)) {
    std::printf("%s\n", note.c_str());
    engine_.set_vo_player(std::move(vp));
    has_vo_ = true;
    return true;
  }
  return false;
}

bool AudioHost::init_acoustics(const std::filesystem::path& game_root, const std::filesystem::path& cache_dir,
                               const std::filesystem::path& world_dir, const std::filesystem::path& rally_package,
                               bool async_soundscapes) {
  if (game_root.empty()) return false;
  const std::string wname =
      shift::core::lower_ascii(world_dir.filename().string().empty() ? world_dir.parent_path().filename().string()
                                                                     : world_dir.filename().string());
  const bool is_rally = wname.find("coloradodirt") != std::string::npos ||
                        shift::core::lower_ascii(world_dir.string()).find("coloradodirt") != std::string::npos;
  const std::string world_key = is_rally ? "coloradodirt" : "colorado";

  if (!acoustics_tried_) {
    acoustics_tried_ = true;
    std::string note;
    bool ok = false;
    {
      std::lock_guard<std::mutex> lk(acoustics_mu_);
      ok = acoustics_.load_configs(game_root, &note);
    }
    if (ok) {
      std::printf("%s\n", note.c_str());
      has_acoustics_.store(true, std::memory_order_release);
    }
    const int beds = engine_.load_ambience_beds(game_root, cache_dir);
    if (beds > 0) {
      std::printf("world acoustics: queued %d AMB_*.fev ambience beds for async decode\n", beds);
    }
    std::lock_guard<std::mutex> lk(acoustics_mu_);
    engine_.want_ambience_events(detail::placed_ambience_events(acoustics_));
  }
  if (!rally_acoustics_tried_ && !rally_package.empty()) {
    rally_acoustics_tried_ = true;
    std::string rnote;
    bool rok = false;
    {
      std::lock_guard<std::mutex> lk(acoustics_mu_);
      rok = acoustics_.load_rally_configs(rally_package, &rnote);
    }
    if (rok && !rnote.empty()) {
      std::printf("%s\n", rnote.c_str());
      has_acoustics_.store(true, std::memory_order_release);
    }
    const int rbeds = engine_.load_rally_ambience_beds(rally_package, cache_dir);
    if (rbeds > 0) {
      std::printf("world acoustics (rally): queued %d ColoradoDirt AMB_*.fev beds\n", rbeds);
    }
    std::string rvonote;
    if (engine_.load_rally_vo(rally_package, satnav_language_, &rvonote) && !rvonote.empty()) {
      std::printf("%s\n", rvonote.c_str());
    }
  }
  set_rally_world(is_rally);

  if (acoustics_world_key_ != world_key) {
    if (acoustics_loader_.joinable()) acoustics_loader_.join();
    uint64_t my_gen = 0;
    {
      std::lock_guard<std::mutex> lk(acoustics_mu_);
      acoustics_.clear_soundscapes();
      my_gen = ++acoustics_gen_;
    }
    last_in_tunnel_ = false;
    acoustics_world_key_ = world_key;
    std::error_code ec;
    const std::filesystem::path archive_path =
        detail::resolve_registered_world_acoustics_archive(game_root, world_dir, rally_package, is_rally);
    if (!archive_path.empty() && std::filesystem::exists(archive_path, ec)) {
      if (async_soundscapes) {
        audio::WorldAcousticsData base_copy;
        {
          std::lock_guard<std::mutex> lk(acoustics_mu_);
          base_copy = acoustics_;
        }
        acoustics_loader_ = std::thread([this, archive_path, world_key, my_gen, data = std::move(base_copy)]() mutable {
          const int tiles = data.load_soundscapes_from_archive(archive_path);
          if (tiles > 0) engine_.want_ambience_events(detail::placed_ambience_events(data));
          if (tiles > 0) {
            std::lock_guard<std::mutex> lk(acoustics_mu_);
            if (acoustics_gen_ == my_gen) {
              const size_t rz = data.reverb_zone_count();
              const size_t az = data.ambience_zone_count();
              acoustics_ = std::move(data);
              has_acoustics_.store(true, std::memory_order_release);
              std::printf("world acoustics (%s): loaded %d .soundscape tiles (%zu reverb zones, %zu ambience zones)\n",
                          world_key.c_str(), tiles, rz, az);
            }
          }
        });
      } else {
        int tiles = 0;
        size_t rz = 0, az = 0;
        {
          std::lock_guard<std::mutex> lk(acoustics_mu_);
          tiles = acoustics_.load_soundscapes_from_archive(archive_path);
          if (tiles > 0) engine_.want_ambience_events(detail::placed_ambience_events(acoustics_));
          rz = acoustics_.reverb_zone_count();
          az = acoustics_.ambience_zone_count();
        }
        if (tiles > 0) {
          has_acoustics_.store(true, std::memory_order_release);
          std::printf("world acoustics (%s): loaded %d .soundscape tiles (%zu reverb zones, %zu ambience zones)\n",
                      world_key.c_str(), tiles, rz, az);
        }
      }
    }
  }
  return has_acoustics_.load(std::memory_order_acquire);
}

void AudioHost::trigger_vo(std::string_view trigger_id, bool interrupt, int variant) {
  if (has_vo_) engine_.trigger_vo(trigger_id, interrupt, variant);
}

void AudioHost::skip_vo() {
  if (has_vo_) engine_.skip_vo();
}

void AudioHost::set_dialog_ducking(bool active) {
  if (active == last_dialog_duck_) return;
  last_dialog_duck_ = active;
  // Routed through AudioEngine so UI dialog ducking and VoPlayer::playing()
  // share a single unified ducking state and never cancel each other out.
  engine_.set_dialog_ducking(active);
}

void AudioHost::trigger_codriver(std::string_view cue_path, bool supersede) {
  if (has_codriver_) engine_.trigger_codriver(cue_path, supersede);
}

void AudioHost::clear_codriver() {
  if (has_codriver_) engine_.clear_codriver();
}

void AudioHost::update_world_acoustics(float x, float y, float z, float heading_rad) {
  if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(heading_rad)) return;
  const auto now = std::chrono::steady_clock::now();
  if (have_acoustics_sent_) {
    const float dx = x - last_acoustics_pos_[0];
    const float dy = y - last_acoustics_pos_[1];
    const float dz = z - last_acoustics_pos_[2];
    const float d2 = dx * dx + dy * dy + dz * dz;
    const float dh = std::fabs(heading_rad - last_acoustics_heading_);
    const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_acoustics_tp_).count();
    // Avoid 60-240 Hz SPSC command spam and per-frame emitter string allocations.
    if (d2 < 0.25f && dh < 0.02f && elapsed_ms < 50) return;
    if (elapsed_ms < 25 && d2 < 25.0f && dh < 0.15f) return;
  }
  have_acoustics_sent_ = true;
  last_acoustics_pos_ = {x, y, z};
  last_acoustics_heading_ = heading_rad;
  last_acoustics_tp_ = now;
  if (radio_) engine_.set_listener_pose({x, y, z}, heading_rad);
  if (has_acoustics_.load(std::memory_order_acquire)) {
    std::unique_lock<std::mutex> lk(acoustics_mu_, std::try_to_lock);
    if (lk.owns_lock()) {
      const auto sample = acoustics_.evaluate(x, y, z, heading_rad);
      last_in_tunnel_ = sample.in_tunnel;
      engine_.set_acoustics_sample(sample);
    }
  }
}

void AudioHost::set_rally_world(bool on) {
  const bool changed = (on != rally_world_);
  rally_world_ = on;
  acoustics_.set_rally_world(on);
  engine_.set_rally_world(on);
  if (changed && engine_.has_snapshot_matrix() && last_overlay_ == GameplayOverlay::kNone && last_in_race_) {
    engine_.activate_matrix_snapshot((on && engine_.find_matrix_snapshot("RaceRally") >= 0) ? "RaceRally" : "Race");
  }
}

void AudioHost::set_radio_rally_mode(bool on) {
  if (on == last_radio_rally_mode_) return;
  last_radio_rally_mode_ = on;
  engine_.set_radio_rally_mode(on);
}

void AudioHost::set_rally_hub_audio(bool active) {
  if (active == rally_hub_audio_active_) return;
  if (active) {
    rally_hub_audio_active_ = true;
    rally_hub_saved_flow_dj_off_ = flow_dj_off_;
    rally_hub_saved_silent_idents_ = flow_silent_idents_;
    rally_hub_saved_unified_pos_ = unified_pos_;
    rally_hub_saved_station_.clear();
    const auto tel = telemetry();
    if (has_radio() && tel.radio_selected >= 0 && size_t(tel.radio_selected) < radio_data_.stations.size()) {
      rally_hub_saved_station_ = radio_data_.stations[size_t(tel.radio_selected)].name;
    } else if (radio_) {
      rally_hub_saved_station_ = radio_->selected_name();
    }
    radio_set_silent_idents(true);
    radio_set_flow_dj(false);
    radio_stop_dj();
    if (!radio_select_station_by_name("Radio1") && !radio_select_station_by_name("bass_arena") &&
        !radio_select_station_by_name("Bass Arena")) {
      (void)radio_select_station_by_name("Bass");
    }
    set_ui_music(audio::AudioEngine::UiMusicMode::kNone);
    set_radio_rally_mode(false);
    engine_.set_radio_held(false);
    activate_mix_snapshot("UIExterior");
    sync_gameplay_snapshot();
  } else {
    rally_hub_audio_active_ = false;
    radio_set_flow_dj(!rally_hub_saved_flow_dj_off_);
    radio_set_silent_idents(rally_hub_saved_silent_idents_);
    bool restored = false;
    if (!rally_hub_saved_station_.empty() && has_radio()) {
      for (size_t i = 0; i < radio_data_.stations.size(); ++i) {
        if (radio_data_.stations[i].name != rally_hub_saved_station_) continue;
        const auto pos_it = std::find(unified_cycle_.begin(), unified_cycle_.end(), int(i));
        if (pos_it != unified_cycle_.end()) {
          select_unified_station(int(pos_it - unified_cycle_.begin()), false);
          restored = true;
        } else if (radio_ && i < stock_radio_data_.stations.size()) {
          active_custom_idx_ = -1;
          active_custom_station_ = -1;
          engine_.runtime_radio_select(-1);
          engine_.radio_select(int(i), false);
          restored = true;
        }
        break;
      }
      if (!restored) restored = radio_select_station_by_name(rally_hub_saved_station_);
    }
    if (!restored && rally_hub_saved_unified_pos_ >= 0 &&
        size_t(rally_hub_saved_unified_pos_) < unified_cycle_.size()) {
      select_unified_station(rally_hub_saved_unified_pos_, false);
    }
    rally_hub_saved_station_.clear();
    rally_hub_saved_unified_pos_ = -1;
    sync_gameplay_snapshot();
  }
}

void AudioHost::trigger_ui(audio::UiCue cue) {
  if (!ui_catalog_) {
    engine_.trigger_ui(cue);
    return;
  }
  if (cue == audio::UiCue::kWristbandUnlock) {
    // The sting is per wristband: radio_wristband_awarded(level) plays it.
    wristband_sting_pending_ = true;
    return;
  }
  if (const auto play = audio::ui_cue_play_name(cue, race_audio_kind_); !play.empty()) {
    play_ui(play);
    return;
  }
  if (const auto path = audio::ui_cue_event_path(cue); !path.empty()) {
    if (const auto* ev = ui_catalog_->event(ui_catalog_->find_event(path)); ev && ev->playable)
      engine_.trigger_ui_event(*ev);
  }
}

void AudioHost::set_ui_scene(std::string_view scene) {
  if (scene != ui_scene_) ui_scene_ = std::string(scene);
}

bool AudioHost::play_ui(std::string_view play) {
  return play_ui(play, ui_scene_);
}

bool AudioHost::play_ui(std::string_view play, std::string_view scene) {
  if (!ui_catalog_ || play.empty()) return false;
  const int at = ui_catalog_->resolve(play, scene);
  if (at == audio::UiAudioCatalog::kUnknown) {
    if (std::find(ui_unknown_.begin(), ui_unknown_.end(), play) == ui_unknown_.end()) {
      ui_unknown_.emplace_back(play);
      std::fprintf(stderr, "carview: note: ui4audio has no play name '%.*s'\n", int(play.size()), play.data());
    }
    return false;
  }
  const auto* ev = ui_catalog_->event(at);
  if (!ev) return false;  // Blank in this scene, or no sample
  engine_.trigger_ui_event(*ev);
  return true;
}

bool AudioHost::play_ui_event(std::string_view path) {
  if (!ui_catalog_ || path.empty()) return false;
  const int at = ui_catalog_->resolve_event(path);
  const auto* ev = ui_catalog_->event(at);
  if (!ev) return false;
  engine_.trigger_ui_event(*ev);
  return true;
}

void AudioHost::activate_mix_snapshot(std::string_view name) {
  if (!engine_.has_snapshot_matrix() || engine_.find_matrix_snapshot(name) < 0) return;
  engine_.activate_matrix_snapshot(name);
}

void AudioHost::trigger_satnav(audio::SatNavCue cue) {
  if (cfg_.satnav_on) engine_.trigger_satnav(cue);
}

void AudioHost::set_satnav_enabled(bool on) {
  cfg_.satnav_on = on;
  engine_.set_satnav_enabled(on);
}

}  // namespace carview
