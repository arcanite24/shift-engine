#include "audio/fmod_session_engine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

#include "audio/engine_focus_dsp.h"
#include "audio/multi_title_audio.h"
#include "audio/satnav_vo.h"
#include "audio/sfx_engine.h"
#include "audio/sources.h"
#include "audio/stream.h"
#include "audio/tire_spatial.h"
#include "audio/vo_player.h"
#include "audio/xma_decode.h"
#include "cars/sources.h"
#include "shift/core/string_utils.h"

namespace audio {
namespace {

namespace fs = std::filesystem;

void balance_single_exhaust_pan(EngineSound& snd) {
  for (auto& g : snd.groups) {
    if (g.name != "ExhaustL") continue;
    for (int v = 0; v < kViews; ++v) {
      g.pan_left[size_t(v)] = g.pan_right[size_t(v)] = 0.5 * (g.pan_left[size_t(v)] + g.pan_right[size_t(v)]);
      if (g.has_pan_51[size_t(v)]) {
        auto& p5 = g.pan_51[size_t(v)];
        p5[0] = p5[1] = 0.5 * (p5[0] + p5[1]);
        p5[3] = p5[4] = 0.5 * (p5[3] + p5[4]);
      }
    }
  }
}

void copy_et_cmt_scales(const EngineSound& snd, VehicleAudioState& vst, View view = View::kFollow) {
  vst.trans_vol_scale = float(snd.transmission_volume), vst.shift_vol_scale = float(snd.shift_volume);
  vst.turbo_vol_scale = float(snd.turbo_volume), vst.sc_vol_scale = float(snd.supercharger_volume);
  vst.backfire_vol_scale = float(snd.backfire_volume), vst.burble_vol_scale = float(snd.burble_volume);
  vst.exh_noise_vol_scale = float(snd.exhaust_noise_volume), vst.susp_vol_scale = float(snd.suspension_volume);
  vst.ev_vol_scale = float(snd.electric_motor_volume), vst.num_cylinders = snd.num_cylinders;
  vst.blowoff_level = snd.blowoff_level, vst.blowoff_choice = snd.blowoff_choice;
  vst.burble_min_time_ms = float(snd.burble.min_time_ms), vst.burble_max_time_ms = float(snd.burble.max_time_ms);
  vst.burble_min_norm_rpm = float(snd.burble.min_rpm), vst.burble_max_norm_rpm = float(snd.burble.max_rpm);
  vst.burble_silence_weight = float(snd.burble.silence_weighting);
  if (snd.has_other_volumes) {
    const auto& ov = snd.other_volumes[static_cast<size_t>(view)];
    vst.view_wind_scale = float(ov.wind), vst.view_tyre_scale = float(ov.tires);
    vst.view_trans_scale = float(ov.transmission), vst.view_turbo_scale = float(ov.turbo);
    vst.view_sc_scale = float(ov.supercharger), vst.view_backfire_scale = float(ov.backfire);
    vst.view_burble_scale = float(ov.burble), vst.view_susp_scale = float(ov.suspension);
    vst.view_damage_scale = float(ov.engine_damage), vst.view_exh_noise_scale = float(ov.exhaust_noise);
    vst.view_ev_scale = float(ov.electric_motor), vst.view_lfe_scale = float(ov.engine_lfe);
    vst.view_refl_scale = float(ov.reflections);
  }
}

View session_camera_view(uint8_t camera_view) {
  if (camera_view == 1u) return View::kCockpit;
  if (camera_view == 2u || camera_view == 3u) return View::kFront;
  return View::kFollow;
}

bool fallback_ui_cue_from_name(std::string_view play_name, UiCue& out) {
  const std::string low = shift::core::lower_ascii(play_name);
  static constexpr std::pair<const char*, UiCue> kMap[] = {
      {"back", UiCue::kCancel}, {"cancel", UiCue::kCancel}, {"unpause", UiCue::kUnPause}, {"close", UiCue::kUnPause},
      {"pause", UiCue::kPause}, {"open", UiCue::kPause},    {"error", UiCue::kError},     {"deny", UiCue::kError},
      {"fail", UiCue::kError},  {"tab", UiCue::kVscroll},   {"vscroll", UiCue::kVscroll}, {"move", UiCue::kMove},
      {"scroll", UiCue::kMove}, {"accept", UiCue::kAccept}, {"select", UiCue::kAccept},   {"confirm", UiCue::kAccept},
  };
  for (const auto& [needle, cue] : kMap) {
    if (low.find(needle) != std::string::npos) {
      out = cue;
      return true;
    }
  }
  return false;
}

}  // namespace

FmodSessionEngine::FmodSessionEngine() = default;

FmodSessionEngine::~FmodSessionEngine() {
  shutdown();
}

void FmodSessionEngine::load_world_acoustics(const fs::path& root, const fs::path& cache_dir,
                                             const std::array<float, 3>& spawn_pos) {
  const fs::path ac_root = !root.empty() ? root : disc_root_;
  const fs::path host_root = !disc_root_.empty() ? disc_root_ : root;
  if (!acoustics_.load_configs(ac_root, nullptr) && ac_root != host_root) {
    (void)acoustics_.load_configs(host_root, nullptr);
  }
  const bool is_rally = shift::core::iequals_ascii(desc_.world_key, "coloradodirt");
  acoustics_.set_rally_world(is_rally);
  engine_.set_rally_world(is_rally);
  if (is_rally) {
    if (!acoustics_.load_rally_configs(ac_root, nullptr) && ac_root != host_root) {
      (void)acoustics_.load_rally_configs(host_root, nullptr);
    }
  }
  if (!desc_.world_key.empty()) {
    const fs::path bin_zip = ac_root / "media" / "tracks" / desc_.world_key / "bin.zip";
    const fs::path host_zip = host_root / "media" / "tracks" / desc_.world_key / "bin.zip";
    std::error_code ec;
    if (fs::exists(bin_zip, ec)) {
      (void)acoustics_.load_soundscapes_from_archive(bin_zip);
    } else if (fs::exists(host_zip, ec)) {
      (void)acoustics_.load_soundscapes_from_archive(host_zip);
    }
    const std::string rev_txt =
        io_read_text(root / "media" / "tracks" / desc_.world_key / (desc_.world_key + "_reverb.xml"));
    if (!rev_txt.empty()) {
      std::vector<ReverbTemplate> revs;
      if (parse_reverb_xml(rev_txt, revs, nullptr) && !revs.empty()) acoustics_.set_reverb_templates(std::move(revs));
    }
    const std::string amb_txt =
        io_read_text(root / "media" / "tracks" / desc_.world_key / (desc_.world_key + "_ambience.xml"));
    if (!amb_txt.empty()) {
      std::vector<AmbienceTemplate> ambs;
      if (parse_ambience_xml(amb_txt, ambs, nullptr) && !ambs.empty())
        acoustics_.set_ambience_templates(std::move(ambs));
    }
    load_fm3_ribbon_acoustics();
  }
  if (!ac_root.empty() && engine_.load_ambience_beds(ac_root, cache_dir) == 0 && ac_root != host_root &&
      !host_root.empty()) {
    (void)engine_.load_ambience_beds(host_root, cache_dir);
  }
  if (!acoustics_.emitters().empty()) {
    std::vector<uint32_t> hashes;
    hashes.reserve(acoustics_.emitters().size());
    for (const auto& em : acoustics_.emitters()) {
      if (em.event_hash != 0u) hashes.push_back(em.event_hash);
    }
    std::sort(hashes.begin(), hashes.end());
    hashes.erase(std::unique(hashes.begin(), hashes.end()), hashes.end());
    if (!hashes.empty()) (void)engine_.want_ambience_events(hashes);
  }
  for (auto& bed : quad_amb_beds_) bed.clear();
  for (const auto& spec : desc_.quad_biomes) {
    const size_t bi = static_cast<size_t>(spec.biome);
    if (bi >= kBiomeCount || spec.fsb_vpath.empty()) continue;
    const fs::path fsb = root / fs::path(spec.fsb_vpath);
    if (!io_exists(fsb)) continue;
    auto& bed = quad_amb_beds_[bi];
    if (bed.empty()) {
      if (blend_fsb_subsound_48k(fsb, cache_dir, spec.sub_a, spec.gain_a, bed, true)) {
        if (spec.has_sub_b) (void)blend_fsb_subsound_48k(fsb, cache_dir, spec.sub_b, spec.gain_b, bed, false);
      } else if (spec.sub_b != spec.sub_a) {
        (void)blend_fsb_subsound_48k(fsb, cache_dir, spec.sub_b, spec.gain_b, bed, true);
      }
    } else if (spec.gain_a < 0.99f) {
      // Secondary overlay layer (e.g. festival crowd cheer layered onto festival quad bed).
      if (!blend_fsb_subsound_48k(fsb, cache_dir, spec.sub_a, spec.gain_a, bed, false, true) && spec.has_sub_b)
        (void)blend_fsb_subsound_48k(fsb, cache_dir, spec.sub_b, spec.gain_b, bed, false, true);
    }
  }
  quad_amb_cursor_ = 0u;
  quad_amb_gain_smooth_ = 0.0f;
  engine_.set_acoustics_sample(acoustics_.evaluate(spawn_pos[0], spawn_pos[1], spawn_pos[2], 0.0f));
}

bool FmodSessionEngine::load_engine_player(const std::string& car_media, const CarAudioUpgrades& upgrades,
                                           double idle_rpm, double redline_rpm, std::string* note) {
  std::string err;
  auto baked = std::make_shared<BakedSound>();
  const UpgradeLevels lvls{upgrades.intake_level, upgrades.exhaust_level};
  if (!load_baked_sound(cache_dir_, car_media, *baked, nullptr, lvls)) {
    SoundFiles files;
    bool opened = false;
    if (vfs_) {
      opened = files.open_from_vfs(*vfs_, root_, &err);
    } else if (!disc_root_.empty()) {
      cars::Install install{};
      opened = cars::discover_install(disc_root_, {}, {}, install, &err) && files.open(install, &err);
    }
    const bool upgraded = lvls.intake != 0 || lvls.exhaust != 0;
    const bool decoded = opened && decode_engine_sound_runtime(files, car_media, cache_dir_, *baked, &err, lvls);
    if (!decoded &&
        !(upgraded && (load_baked_sound(cache_dir_, car_media, *baked, nullptr) ||
                       (opened && decode_engine_sound_runtime(files, car_media, cache_dir_, *baked, &err))))) {
      if (note) *note = "engine sound for " + car_media + ": " + err;
      return false;
    }
  }

  balance_single_exhaust_pan(baked->loaded.sound);
  const double safe_idle = std::clamp(std::isfinite(idle_rpm) && idle_rpm > 100.0 ? idle_rpm : 850.0, 400.0, 2500.0);
  const double safe_red = std::clamp(
      std::isfinite(redline_rpm) && redline_rpm > safe_idle + 1000.0 ? redline_rpm : 7500.0, 3500.0, 14000.0);
  auto ep = std::make_unique<EnginePlayer>(baked->loaded.sound, baked->table(), kSampleRate, safe_idle, safe_red,
                                           baked->intake_chuff());
  ep->master = engine_base_master();
  ep->descriptor_scalar =
      EnginePlayer::descriptor_dsp_scalar(upgrades.intake_level, upgrades.exhaust_level, upgrades.cam_level);
  ep->attach_owner(baked);
  std::lock_guard<std::mutex> render_lock(render_mu_);
  engine_.reclaim();
  engine_ptr_ = ep.get();
  baked_ = std::move(baked);
  upgrades_ = upgrades;
  active_car_media_ = car_media;
  prev_gear_ = 0;
  engine_.set_open_cockpit(baked_->loaded.sound.open_cockpit);
  engine_.set_engine_input({.rpm = safe_idle});
  engine_.set_vehicle_state({.rpm = float(safe_idle), .idle_rpm = float(safe_idle), .redline_rpm = float(safe_red)});
  engine_.set_engine_player(std::move(ep));
  if (note) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), "fmod-session-audio: car=%s L(%d/%d/%d) groups=%zu dsp=%.2f", car_media.c_str(),
                  upgrades.intake_level, upgrades.exhaust_level, upgrades.cam_level, baked_->loaded.sound.groups.size(),
                  engine_ptr_->descriptor_scalar);
    *note = buf;
  }
  return true;
}

bool FmodSessionEngine::set_other_car_engine(uint32_t car_id, const std::string& car_media, double idle_rpm,
                                             double redline_rpm) {
  if (car_media.empty() || !active_.load(std::memory_order_acquire)) return false;
  std::string err;
  auto baked = std::make_shared<BakedSound>();
  if (!load_baked_sound(cache_dir_, car_media, *baked, nullptr)) {
    SoundFiles files;
    bool opened = false;
    if (vfs_) {
      opened = files.open_from_vfs(*vfs_, root_, &err);
    } else if (!disc_root_.empty()) {
      cars::Install install{};
      opened = cars::discover_install(disc_root_, {}, {}, install, &err) && files.open(install, &err);
    }
    if (!opened || !decode_engine_sound_runtime(files, car_media, cache_dir_, *baked, &err)) return false;
  }
  balance_single_exhaust_pan(baked->loaded.sound);
  const double safe_idle = std::clamp(std::isfinite(idle_rpm) && idle_rpm > 100.0 ? idle_rpm : 850.0, 400.0, 2500.0);
  const double safe_red = std::clamp(
      std::isfinite(redline_rpm) && redline_rpm > safe_idle + 1000.0 ? redline_rpm : 7500.0, 3500.0, 14000.0);
  auto ep = std::make_unique<EnginePlayer>(baked->loaded.sound, baked->table(), kSampleRate, safe_idle, safe_red,
                                           baked->intake_chuff());
  ep->master = engine_base_master();
  ep->attach_owner(baked);
  engine_.set_other_car_engine(car_id, std::move(ep));
  engine_.set_other_car_engines_owned(true);
  return true;
}

bool FmodSessionEngine::open(const shift::vfs::VirtualFileSystem* vfs, const fs::path& disc_root,
                             const fs::path& cache_dir, const AudioTitleDescriptor& desc, const std::string& car_media,
                             const CarAudioUpgrades& upgrades, double idle_rpm, double redline_rpm,
                             const std::array<float, 3>& spawn_pos, bool wait_for_sfx_decode, std::string* note) {
  std::lock_guard<std::mutex> lk(control_mu_);
  active_.store(false, std::memory_order_release);
  vfs_ = vfs;
  desc_ = desc;
  disc_root_ = disc_root;
  vfs_mount_.reset();
  if (vfs_) {
    vfs_mount_ = std::make_unique<ScopedVfsAudioMount>(vfs_);
    root_ = vfs_mount_->root();
  } else {
    root_ = disc_root_;
  }
  cache_dir_ = cache_dir.empty() ? (fs::temp_directory_path() / "shift_fmod_audio_cache") : cache_dir;

  if (!load_engine_player(car_media, upgrades, idle_rpm, redline_rpm, note)) return false;
  (void)engine_.load_mixer_configs(root_);
  engine_.set_playback_system(PlaybackSystem::kHomeTheater);
  engine_.set_master_volume(master_gain());
  engine_.set_mute(muted());
  engine_.set_boot_muted(false);
  engine_.set_title_screen(false);
  mix_levels_.load_for_title(root_, desc_.game_id);
  for (auto bus : {Bus::kOtherCars, Bus::kTyres, Bus::kWind, Bus::kAmbience}) set_mix_bus_gain(bus, 1.0f);
  set_engine_gain(engine_gain());

  // Native retail RadioSystem.xml + Radio_Music.fsb + Radio_VO_EN.fsb, VoPlayer, and SatNavVoPlayer.
  init_native_radio_and_vo(wait_for_sfx_decode);
  engine_.init_ui_music(root_, cache_dir_);

  snapshot_mode_.store(static_cast<uint8_t>(AudioSnapshotMode::kFreeRoam), std::memory_order_release);
  last_snapshot_mode_ = AudioSnapshotMode::kFreeRoam;
  engine_.activate_matrix_snapshot(audio_snapshot_name(AudioSnapshotMode::kFreeRoam));
  engine_.set_car_bus_dsp_mode(CarDspMode::kOff);

  auto sfx = std::make_unique<SfxEngine>(kSampleRate);
  const auto& init_burble = baked_->loaded.sound.burble;
  (void)sfx->load(root_, cache_dir_, init_burble.wavebank);
  if (shift::core::iequals_ascii(desc_.world_key, "coloradodirt")) {
    (void)sfx->load_rally_sfx(root_, cache_dir_);
  }
  ui_catalog_ = sfx->ui_catalog();
  engine_.set_sfx_engine(std::move(sfx));
  if (!init_burble.wavebank.empty() && (init_burble.burbles > 0 || init_burble.backfires > 0)) {
    engine_.reload_sfx_burble(root_, cache_dir_, init_burble.wavebank, init_burble.burbles, init_burble.backfires);
  }
  if (wait_for_sfx_decode) {
    const auto wait_start = std::chrono::steady_clock::now();
    while (engine_.sfx_decoding() && std::chrono::steady_clock::now() - wait_start <= std::chrono::seconds(45))
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }

  load_world_acoustics(root_, cache_dir_, spawn_pos);
  engine_.drain_commands_if_stopped();

  EnginePlayer::Update u0{};
  u0.rpm = std::max(500.0, idle_rpm), u0.throttle = 0.16, u0.pos_torque = 0.28, u0.view = View::kFollow;
  VehicleAudioState vst0{};
  vst0.rpm = float(u0.rpm), vst0.idle_rpm = float(idle_rpm), vst0.redline_rpm = float(redline_rpm), vst0.gear = 1;
  if (baked_) copy_et_cmt_scales(baked_->loaded.sound, vst0, View::kFollow);
  std::vector<float> scratch(2u * 400u, 0.0f);
  for (int i = 0; i < 40; ++i) {
    engine_.set_engine_input(u0);
    engine_.set_vehicle_state(vst0);
    engine_.render_offline(scratch.data(), 400);
  }
  prev_gear_ = 1, last_race_mode_ = last_countdown_stage_ = 0;
  countdown_started_ = {};
  active_.store(true, std::memory_order_release);
  if (note) {
    *note += " radio=" + std::string(radio_ ? "native" : "external") + " vo=" + (has_vo_ ? "1" : "0") +
             " satnav=" + (has_satnav_ ? "1" : "0");
  }
  return true;
}

bool FmodSessionEngine::swap_car(const std::string& car_media, const CarAudioUpgrades& upgrades, double idle_rpm,
                                 double redline_rpm, std::string* note) {
  std::lock_guard<std::mutex> lk(control_mu_);
  if (root_.empty()) return false;
  const bool loaded = load_engine_player(car_media, upgrades, idle_rpm, redline_rpm, note);
  std::lock_guard<std::mutex> render_lock(render_mu_);
  if (loaded) {
    const auto& burble = baked_->loaded.sound.burble;
    engine_.reload_sfx_burble(root_, cache_dir_, burble.wavebank, burble.burbles, burble.backfires);
  } else {
    engine_.set_engine_player(nullptr);
    engine_.set_open_cockpit(false);
    engine_ptr_ = nullptr;
    baked_.reset();
    active_car_media_.clear();
    upgrades_ = {};
    prev_gear_ = 0;
  }
  return loaded;
}

EnginePlayer::Update FmodSessionEngine::build_engine_update(const SessionVehicleFrame& f) const {
  EnginePlayer::Update u{};
  const double idle = std::isfinite(f.idle_rpm) ? std::max(1.0, f.idle_rpm) : 850.0;
  const double rpm = std::isfinite(f.rpm) ? f.rpm : idle;
  double thr = std::isfinite(f.throttle) ? f.throttle : 0.0;
  if (f.shifting && !f.manual_clutch_assist) thr = std::max(thr, f.shaped_throttle) * 0.75;
  u.rpm = rpm;
  u.throttle = thr;
  u.pos_torque = (f.engine_torque > 0.0 && f.full_torque > 0.0) ? (f.engine_torque / f.full_torque) : 0.0;
  u.neg_torque = (f.engine_torque < 0.0 && f.closed_torque < 0.0) ? (f.engine_torque / f.closed_torque) : 0.0;
  const double idle_blend =
      std::clamp((1.28 * idle - rpm) / (0.32 * idle), 0.0, 1.0) * (1.0 - std::clamp(thr, 0.0, 1.0));
  u.throttle = std::max(u.throttle, 0.06 * idle_blend);
  u.pos_torque = std::max(u.pos_torque, 0.10 * idle_blend);
  u.neg_torque *= std::clamp((rpm - 1.15 * idle) / (0.35 * idle), 0.0, 1.0);
  reconcile_shift_fuel_cut(u.throttle, u.pos_torque, u.neg_torque, f.shifting, float(f.throttle));
  u.view = session_camera_view(f.camera_view);
  u.clutch = 1.0 - f.clutch;
  u.gear_ratio = f.gear_ratio;
  return u;
}

VehicleAudioState FmodSessionEngine::build_vehicle_state(const SessionVehicleFrame& f,
                                                         const EnginePlayer::Update& u) const {
  VehicleAudioState vst{};
  const AudioSnapshotMode snap = snapshot_mode();
  vst.speed_mph = float(std::fabs(f.speed_mps) * 2.2369363);
  vst.top_speed_mph = (f.top_speed_mph > 40.0f) ? f.top_speed_mph : 215.0f;
  vst.rpm = float(f.rpm);
  vst.idle_rpm = float(f.idle_rpm);
  vst.redline_rpm = float(f.redline_rpm);
  vst.throttle = float(f.throttle);
  vst.engine_load = float(std::clamp(std::max(u.pos_torque, std::fabs(u.neg_torque)), 0.0, 1.0));
  vst.gear = f.gear;
  vst.gear_ratio = float(u.gear_ratio);
  vst.shifting = f.shifting;
  vst.clutch_pos = float(1.0 - f.clutch);
  vst.forced_induction = f.has_turbo ? 1 : (f.has_supercharger ? 2 : 0);
  const int asp_lv = std::clamp(upgrades_.aspiration_level > 0 ? upgrades_.aspiration_level : 1, 1, 3);
  vst.turbo_level = f.has_turbo ? asp_lv : 0;
  vst.sc_level = f.has_supercharger ? asp_lv : 0;
  vst.turbo_psi = std::max(0.0f, f.turbo_psi);
  vst.turbo_norm_rpm = std::clamp(f.turbo_norm_rpm, 0.0f, 1.3f);
  vst.bov_open = f.bov_open;
  vst.supercharger_norm_rpm = std::clamp(f.supercharger_norm_rpm, 0.0f, 1.3f);
  vst.sc_is_centrifugal = f.sc_is_centrifugal;
  vst.trans_level = std::clamp(upgrades_.transmission_level, 0, 3);
  vst.backfire_level = std::clamp(std::max(upgrades_.exhaust_level, upgrades_.cam_level), 0, 3);
  vst.hub_ambience = static_cast<uint8_t>(std::clamp(homespace_mode_, 0, 3));
  vst.rally_mode = shift::core::iequals_ascii(desc_.world_key, "coloradodirt");
  vst.in_race = (snap == AudioSnapshotMode::kRace);
  vst.rewinding = (snap == AudioSnapshotMode::kRewind) && rewinding_.load(std::memory_order_relaxed);
  vst.rewind_speed = vst.rewinding ? 1.0f : 0.0f;
  vst.sim_paused =
      (snap == AudioSnapshotMode::kPaused || snap == AudioSnapshotMode::kLoading || snap == AudioSnapshotMode::kVideo);
  vst.cockpit_view = (f.camera_view == 1u);
  vst.is_electric = f.is_electric;
  vst.engine_damage = std::clamp(f.engine_damage, 0.0f, 1.0f);
  vst.drivetrain_damage = std::clamp(f.drivetrain_damage, 0.0f, 1.0f);
  vst.active_aero_deploy = std::clamp(f.active_aero_deploy, 0.0f, 1.0f);
  vst.showcase = showcase_;
  vst.music_active = has_native_radio() ? !is_radio_off() : (music_gain() > 1e-4f && bool(music_.samples));
  if (baked_) copy_et_cmt_scales(baked_->loaded.sound, vst, u.view);

  for (size_t wi = 0; wi < 4u; ++wi) {
    auto& wa = vst.wheels[wi];
    const auto& w = f.wheels[wi];
    wa.slip_ratio = w.slip_ratio;
    wa.slip_angle = w.slip_angle;
    wa.slip_combined = w.slip_combined;
    wa.wheel_rpm = w.wheel_rpm;
    wa.load = w.load;
    wa.bottom_out_force = w.bottom_out_force;
    wa.surface_group = w.surface_group;
    wa.surface_index = w.surface_index;
    std::memcpy(wa.surface_name, w.surface_name, sizeof(wa.surface_name));
    wa.surface_name[sizeof(wa.surface_name) - 1u] = '\0';
    vst.wheel_susp_vel[wi] = w.susp_vel;
  }
  const auto& lpos = f.has_camera_pose ? f.camera_position : f.position;
  const auto& lright = f.has_camera_pose ? f.camera_right : f.right;
  vst.listener_pos = {lpos[0], lpos[1], lpos[2]};
  vst.listener_vel = {f.velocity[0], f.velocity[1], f.velocity[2]};
  vst.listener_right = {lright[0], lright[1], lright[2]};
  const auto tc = compute_tire_camera_basis(vst.listener_right, {f.right[0], f.right[1], f.right[2]},
                                            {f.forward[0], f.forward[1], f.forward[2]});
  vst.tire_cam_rel_right = tc.rel_right;
  vst.tire_cam_rel_fwd = tc.rel_fwd;
  vst.focus_car_pos = {f.position[0], f.position[1], f.position[2]};
  vst.has_focus_car_pos = true;
  vst.other_cars = other_cars_;
  return vst;
}

void FmodSessionEngine::push_vehicle_frame(const SessionVehicleFrame& f) {
  if (!active()) return;
  const float hdg = std::atan2(f.forward[0], f.forward[2]);
  const auto ac = acoustics_.evaluate(f.position[0], f.position[1], f.position[2], hdg);
  last_speed_mph_.store(float(std::fabs(f.speed_mps) * 2.2369363), std::memory_order_relaxed);
  std::lock_guard<std::mutex> lock(telemetry_mu_);
  pending_vehicle_ = f;
  pending_acoustics_ = ac;
  pending_vehicle_dirty_.store(true, std::memory_order_release);
}

void FmodSessionEngine::push_other_cars(std::span<const OtherCarAudio> cars) {
  std::lock_guard<std::mutex> lock(telemetry_mu_);
  pending_other_cars_.fill(OtherCarAudio{});
  const size_t n = std::min(cars.size(), pending_other_cars_.size());
  for (size_t i = 0; i < n; ++i) pending_other_cars_[i] = cars[i];
  pending_other_cars_dirty_.store(true, std::memory_order_release);
}

void FmodSessionEngine::push_showcase(const ShowcaseAudioState& showcase) {
  std::lock_guard<std::mutex> lock(telemetry_mu_);
  pending_showcase_ = showcase;
  pending_showcase_dirty_.store(true, std::memory_order_release);
}

void FmodSessionEngine::flush_pending_telemetry_locked() {
  const bool dv = pending_vehicle_dirty_.load(std::memory_order_acquire);
  const bool dc = pending_other_cars_dirty_.load(std::memory_order_acquire);
  const bool ds = pending_showcase_dirty_.load(std::memory_order_acquire);
  if (!dv && !dc && !ds) return;
  SessionVehicleFrame f{};
  AcousticsSample ac{};
  {
    std::lock_guard<std::mutex> lk(telemetry_mu_);
    if (dv) {
      f = pending_vehicle_;
      ac = pending_acoustics_;
      pending_vehicle_dirty_.store(false, std::memory_order_relaxed);
    }
    if (dc) {
      other_cars_ = pending_other_cars_;
      pending_other_cars_dirty_.store(false, std::memory_order_relaxed);
    }
    if (ds) {
      showcase_ = pending_showcase_;
      pending_showcase_dirty_.store(false, std::memory_order_relaxed);
    }
  }
  if (!dv) return;
  if (engine_ptr_ && f.gear != prev_gear_ && f.gear >= 1 && prev_gear_ >= 1) {
    engine_ptr_->trigger_shift_boost(f.gear > prev_gear_);
  }
  prev_gear_ = f.gear;
  const auto u = build_engine_update(f);
  if (engine_ptr_) {
    const double base_m = engine_base_master();
    const double idle = std::max(1.0, std::isfinite(f.idle_rpm) ? f.idle_rpm : 850.0);
    const double thr = std::clamp(std::isfinite(f.throttle) ? f.throttle : 0.0, 0.0, 1.0);
    engine_ptr_->master =
        base_m * (1.0 + 0.55 * std::clamp((1.28 * idle - u.rpm) / (0.32 * idle), 0.0, 1.0) * (1.0 - thr));
  }
  const float hdg = std::atan2(f.forward[0], f.forward[2]);
  auto vst = build_vehicle_state(f, u);
  vst.wall_prox_left = std::clamp(ac.reflection_proximity_l, 0.0f, 1.0f);
  vst.wall_prox_right = std::clamp(ac.reflection_proximity_r, 0.0f, 1.0f);
  vst.reflection_proximity = std::max(vst.wall_prox_left, vst.wall_prox_right);
  engine_.set_engine_input(u);
  engine_.set_vehicle_state(vst);
  engine_.set_dynamics_speed(vst.speed_mph, vst.top_speed_mph);
  engine_.set_ambience_state(f.in_race ? 1.0f : 0.0f, last_pre_race_ambience_, vst.cockpit_view ? 1.0f : 0.0f,
                             last_crowd_excitement_);
  engine_.set_listener_pose(f.has_camera_pose ? f.camera_position : f.position,
                            f.has_camera_pose ? std::atan2(f.camera_forward[0], f.camera_forward[2]) : hdg);
  engine_.set_acoustics_sample(ac);
}

void FmodSessionEngine::trigger_firework(float dist_m, float pan_lr, float gain) {
  std::lock_guard<std::mutex> lock(render_mu_);
  engine_.play_firework_burst(dist_m, pan_lr, gain);
}

void FmodSessionEngine::set_master_gain(float gain) {
  const float level = std::isfinite(gain) ? std::clamp(gain, 0.0f, 2.0f) : 1.0f;
  if (master_gain_.load(std::memory_order_acquire) == level) return;
  std::lock_guard<std::mutex> lock(render_mu_);
  if (master_gain_.exchange(level, std::memory_order_relaxed) != level) engine_.set_master_volume(level);
}

void FmodSessionEngine::set_engine_gain(float gain) {
  const float g = std::isfinite(gain) ? std::clamp(gain, 0.0f, 2.0f) : 1.0f;
  engine_gain_.store(g, std::memory_order_release);
  set_mix_bus_gain(Bus::kEngine, g);
}

void FmodSessionEngine::set_mix_bus_gain(Bus bus, float gain) {
  const float level = std::isfinite(gain) ? std::clamp(gain, 0.0f, 2.0f) : 1.0f;
  if (engine_.bus_level(bus) == level) return;
  std::lock_guard<std::mutex> lock(render_mu_);
  if (engine_.bus_level(bus) != level) engine_.set_bus_level(bus, level);
}

void FmodSessionEngine::set_music_gain(float gain) {
  const float g = std::isfinite(gain) ? std::clamp(gain, 0.0f, 1.5f) : 0.0f;
  if (std::fabs(music_gain_.load(std::memory_order_acquire) - g) <= 1e-5f) return;
  std::lock_guard<std::mutex> lock(render_mu_);
  const float prev = music_gain_.exchange(g, std::memory_order_release);
  if (radio_ && std::fabs(prev - g) > 1e-5f) engine_.radio_set_volume(g);
}

void FmodSessionEngine::set_full_dynamic_range(bool on) {
  std::lock_guard<std::mutex> lock(render_mu_);
  engine_.set_playback_system(on ? PlaybackSystem::kFullDynamicRange : PlaybackSystem::kHomeTheater);
}

void FmodSessionEngine::set_snapshot_mode(AudioSnapshotMode mode) {
  if (snapshot_mode_.load(std::memory_order_acquire) == static_cast<uint8_t>(mode)) return;
  std::lock_guard<std::mutex> lock(render_mu_);
  snapshot_mode_.store(static_cast<uint8_t>(mode), std::memory_order_release);
  if (mode == last_snapshot_mode_) return;
  last_snapshot_mode_ = mode;
  engine_.activate_matrix_snapshot(audio_snapshot_name(mode));
  engine_.set_car_bus_dsp_mode(mode == AudioSnapshotMode::kRewind ? CarDspMode::kRewind : CarDspMode::kOff);
  if (radio_) engine_.set_radio_held(mode == AudioSnapshotMode::kVideo);
}

void FmodSessionEngine::set_race_audio_state(int mode, int countdown_stage, UiRaceKind kind, double sequence_s) {
  const auto now = std::chrono::steady_clock::now();
  const bool countdown = mode == 2;
  const bool starting = countdown && countdown_started_ == std::chrono::steady_clock::time_point{};
  const bool going = mode == 3 && last_race_mode_ == 2;
  if (mode != last_race_mode_ && snapshot_mode() == AudioSnapshotMode::kRace) {
    if (mode == 3)
      engine_.activate_matrix_snapshot("Race");
    else if (mode == 2 || (mode == 1 && last_race_mode_ == 0))
      engine_.activate_matrix_snapshot("PreEvent");
  }
  last_race_mode_ = mode;
  if (starting) countdown_started_ = now;
  const auto& config = engine_.global_dsp();
  if (countdown && sequence_s < 0.0)
    sequence_s = config.countdown_start_s + std::chrono::duration<double>(now - countdown_started_).count();
  const bool dsp = countdown && countdown_dsp_active(config, sequence_s);
  engine_.set_car_bus_dsp_mode(snapshot_mode() == AudioSnapshotMode::kRewind ? CarDspMode::kRewind
                               : dsp                                         ? CarDspMode::kCountdown
                                                                             : CarDspMode::kOff);
  if (starting || going || (countdown && countdown_stage > last_countdown_stage_)) {
    const auto cue = starting ? UiCue::kCountdown321 : going ? UiCue::kCountdownGo : UiCue::kCountdownTick;
    const bool blank_tick = kind == UiRaceKind::kStreet && cue == UiCue::kCountdownTick;
    const auto play = blank_tick ? std::string_view("321CountStreet") : ui_cue_play_name(cue, kind);
    if (ui_catalog_ && ui_catalog_->resolve(play) >= 0)
      play_ui_event(play);
    else if (!blank_tick)
      trigger_ui(cue);
  }
  if (!countdown) countdown_started_ = {};
  last_countdown_stage_ = countdown_stage;
}

void FmodSessionEngine::set_homespace_mode(int mode) {
  if (mode == homespace_mode_) return;
  homespace_mode_ = mode;
  engine_.set_homespace_mode(mode);
  using Music = AudioEngine::UiMusicMode;
  engine_.set_ui_music(mode == 0 ? Music::kNone : Music::kHomespace);
  if (mode == 1)
    engine_.trigger_vo("AutoshowGreet");
  else if (mode == 3)
    engine_.trigger_vo("GarageGreet");
}

void FmodSessionEngine::trigger_ui(UiCue cue) {
  last_ui_cue_.store(static_cast<uint8_t>(cue), std::memory_order_release);
  ui_trigger_count_.fetch_add(1u, std::memory_order_acq_rel);
  engine_.trigger_ui(cue);
}

void FmodSessionEngine::play_ui_event(std::string_view play_name, std::string_view scene, float gain) {
  if (ui_catalog_) {
    const int idx = ui_catalog_->resolve(play_name, scene);
    if (idx == UiAudioCatalog::kSilent) return;
    if (idx >= 0 && static_cast<size_t>(idx) < ui_catalog_->events().size()) {
      ui_trigger_count_.fetch_add(1u, std::memory_order_acq_rel);
      engine_.trigger_ui_event(ui_catalog_->events()[static_cast<size_t>(idx)], gain);
      return;
    }
  }
  if (UiCue cue = UiCue::kAccept; fallback_ui_cue_from_name(play_name, cue)) trigger_ui(cue);
}

void FmodSessionEngine::trigger_freeroam_stinger(FreeroamStinger kind) {
  if (kind == FreeroamStinger::kPerkUnlock && ui_catalog_ && ui_catalog_->resolve("Perks_Activate") >= 0) {
    play_ui_event("Perks_Activate");
    return;
  }
  UiCue cue = UiCue::kAccept;
  if (freeroam_stinger_to_ui_cue(kind, cue)) trigger_ui(cue);
}

void FmodSessionEngine::enable_pcm_tap(const fs::path& wav_path, double max_seconds, bool include_preroll) {
  std::lock_guard<std::mutex> lk(control_mu_);
  tap_enabled_.store(false, std::memory_order_release);
  tap_wav_path_ = wav_path, tap_trim_preroll_ = include_preroll;
  tap_capacity_frames_ = static_cast<size_t>(std::llround(std::clamp(max_seconds, 1.0, 180.0) * double(kSampleRate)));
  tap_pcm_.assign(tap_capacity_frames_ * 2u, 0.0f);
  const size_t init_f =
      (include_preroll && tap_capacity_frames_ > size_t(kPrerollFrames)) ? size_t(kPrerollFrames) : 0u;
  tap_write_frames_.store(init_f, std::memory_order_release);
  tap_enabled_.store(!wav_path.empty(), std::memory_order_release);
}

bool FmodSessionEngine::flush_pcm_tap(std::string* summary) {
  std::lock_guard<std::mutex> lk(control_mu_);
  tap_enabled_.store(false, std::memory_order_release);
  if (tap_wav_path_.empty()) return false;
  size_t written = std::min(tap_write_frames_.load(std::memory_order_acquire), tap_capacity_frames_);
  if (tap_trim_preroll_ && written > size_t(kPrerollFrames)) written -= size_t(kPrerollFrames);
  if (written == 0u || !write_pcm16_stereo_wav(tap_wav_path_, kSampleRate, tap_pcm_.data(), written)) return false;
  if (summary) {
    char buf[192];
    std::snprintf(buf, sizeof(buf), "fmod-live-tap: wrote %s (%zu frames, %.3fs @ %d Hz, source=live_sdl_tap)",
                  tap_wav_path_.string().c_str(), written, double(written) / double(kSampleRate), kSampleRate);
    *summary = buf;
  }
  return true;
}

bool FmodSessionEngine::mix_quad_ambience(float* out, size_t frames) {
  const size_t desired = std::min(size_t(biome_.load(std::memory_order_relaxed)), kBiomeCount - 1);
  const auto& bed = quad_amb_beds_[desired];
  const auto fallback =
      std::find_if(quad_amb_beds_.begin(), quad_amb_beds_.end(), [](const auto& pcm) { return !pcm.empty(); });
  if (bed.empty() && fallback == quad_amb_beds_.end()) return false;
  const auto& pcm = bed.empty() ? *fallback : bed;
  const float target = kQuadAmbienceMixGain * quad_ambience_speed_atten(last_speed_mph_.load());
  mix_quad_bed(pcm.data(), pcm.size() / 2, quad_amb_cursor_, quad_amb_gain_smooth_, target, out, frames);
  return true;
}

bool FmodSessionEngine::mix_radio_music(float* out, size_t frames) {
  if (!music_.samples) return mix_soundtrack_music(out, frames);
  const auto& levels = radio_data_.levels;
  const float gain = float(levels.music * levels.master) * music_gain();
  if (!std::isfinite(gain) || gain <= 1e-4f || snapshot_mode() == AudioSnapshotMode::kVideo) return false;
  mix_stereo_resampled(music_.samples->data(), music_.samples->size() / 2u, music_.rate, kSampleRate, gain, true,
                       music_.cursor, out, frames, false);
  radio_duck_ = apply_radio_duck(out, frames, radio_duck_, radio_vo_playing_, levels, kSampleRate);
  return true;
}

bool FmodSessionEngine::mix_radio_vo(float* out, size_t frames) {
  if (!radio_vo_playing_ || !radio_vo_.samples) return false;
  const auto& levels = radio_data_.levels;
  const float gain = vo_gain_ * float(levels.dialogue * levels.master);
  radio_vo_playing_ = snapshot_mode() != AudioSnapshotMode::kVideo && std::isfinite(gain) && gain > 0.0f;
  if (!radio_vo_playing_) return false;
  radio_vo_playing_ = mix_stereo_resampled(radio_vo_.samples->data(), radio_vo_.samples->size() / 2u, radio_vo_.rate,
                                           kSampleRate, gain, false, radio_vo_.cursor, out, frames, false);
  return true;
}

void FmodSessionEngine::record_tap_frames(const float* stereo, size_t frames) {
  if (!tap_enabled_.load(std::memory_order_acquire) || tap_capacity_frames_ == 0u) return;
  const size_t cur = tap_write_frames_.load(std::memory_order_relaxed);
  if (cur >= tap_capacity_frames_) return;
  const size_t avail = std::min(frames, tap_capacity_frames_ - cur);
  std::memcpy(tap_pcm_.data() + cur * 2u, stereo, avail * 2u * sizeof(float));
  tap_write_frames_.store(cur + avail, std::memory_order_release);
}

void FmodSessionEngine::render_stereo_block(float* out_interleaved, size_t frames) {
  if (!out_interleaved || frames == 0u) return;
  std::lock_guard<std::mutex> lock(render_mu_);
  flush_pending_telemetry_locked();
  const float mg = master_gain_.load(std::memory_order_acquire);
  if (!active_.load(std::memory_order_acquire) || muted_.load(std::memory_order_acquire) || mg <= 1e-5f) {
    std::memset(out_interleaved, 0, frames * 2u * sizeof(float));
    record_tap_frames(out_interleaved, frames);
    return;
  }
  engine_.render_offline(out_interleaved, static_cast<int>(frames));
  record_tap_frames(out_interleaved, frames);
}

void FmodSessionEngine::shutdown() {
  std::lock_guard<std::mutex> lk(control_mu_);
  active_.store(false, std::memory_order_release);
  tap_enabled_.store(false, std::memory_order_release);
  std::lock_guard<std::mutex> render_lock(render_mu_);
  music_ = radio_vo_ = {};
  radio_vo_playing_ = false;
  engine_.stop();
  engine_ptr_ = nullptr;
  ui_catalog_.reset(), baked_.reset();
  radio_.reset(), soundtrack_.reset();
  has_vo_ = has_satnav_ = false;
  for (auto& bed : quad_amb_beds_) bed.clear();
  vfs_mount_.reset();
  vfs_ = nullptr;
}

}  // namespace audio
