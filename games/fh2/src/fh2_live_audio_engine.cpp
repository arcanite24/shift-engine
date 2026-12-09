#include "games/fh2/fh2_live_audio_engine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>

#include "audio/engine_focus_dsp.h"
#include "audio/sfx_engine.h"
#include "audio/sources.h"
#include "audio/xma_decode.h"
#include "cars/sources.h"
#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"

namespace shift::games::fh2 {
namespace {

namespace fs = std::filesystem;

bool pcm_has_audio_peak(const std::vector<float>& pcm) {
  for (size_t i = 0; i < pcm.size(); i += 64u)
    if (std::fabs(pcm[i]) > 1e-3f) return true;
  for (float v : pcm)
    if (std::fabs(v) > 1e-3f) return true;
  return false;
}

void balance_single_exhaust_pan(audio::EngineSound& snd) {
  for (auto& g : snd.groups) {
    if (g.name != "ExhaustL") continue;
    for (int v = 0; v < audio::kViews; ++v) {
      g.pan_left[size_t(v)] = g.pan_right[size_t(v)] = 0.5 * (g.pan_left[size_t(v)] + g.pan_right[size_t(v)]);
      if (g.has_pan_51[size_t(v)]) {
        auto& p5 = g.pan_51[size_t(v)];
        p5[0] = p5[1] = 0.5 * (p5[0] + p5[1]);
        p5[3] = p5[4] = 0.5 * (p5[3] + p5[4]);
      }
    }
  }
}

void copy_et_cmt_scales(const audio::EngineSound& snd, audio::VehicleAudioState& vst) {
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
    const auto& ov = snd.other_volumes[static_cast<size_t>(audio::View::kFollow)];
    vst.view_wind_scale = float(ov.wind), vst.view_tyre_scale = float(ov.tires);
    vst.view_trans_scale = float(ov.transmission), vst.view_turbo_scale = float(ov.turbo);
    vst.view_sc_scale = float(ov.supercharger), vst.view_backfire_scale = float(ov.backfire);
    vst.view_burble_scale = float(ov.burble), vst.view_susp_scale = float(ov.suspension);
    vst.view_damage_scale = float(ov.engine_damage), vst.view_exh_noise_scale = float(ov.exhaust_noise);
    vst.view_ev_scale = float(ov.electric_motor), vst.view_lfe_scale = float(ov.engine_lfe);
    vst.view_refl_scale = float(ov.reflections);
  }
}

bool blend_fsb_subsound_48k(const fs::path& fsb, const fs::path& cache_dir, uint32_t sub, float gain,
                            std::vector<float>& out, bool clear_first, bool require_peak = false) {
  std::vector<float> src;
  int rate = 0;
  if (!audio::decode_fsb_subsound_stereo(fsb, sub, src, rate, {}, cache_dir) || src.size() < 2u || rate <= 0)
    return false;
  if (require_peak && !pcm_has_audio_peak(src)) return false;
  const size_t in_frames = src.size() / 2u;
  const double ratio = double(rate) / 48000.0;
  if (clear_first || out.empty())
    out.assign(std::max<size_t>(1u, static_cast<size_t>(std::llround(double(in_frames) / ratio))) * 2u, 0.0f);
  const size_t out_frames = out.size() / 2u;
  for (size_t i = 0; i < out_frames; ++i) {
    const double s = double(i) * ratio;
    const size_t i0 = static_cast<size_t>(s) % in_frames, i1 = (i0 + 1u) % in_frames;
    const float t = static_cast<float>(s - std::floor(s));
    const float l = src[i0 * 2u] * (1.0f - t) + src[i1 * 2u] * t;
    const float r = src[i0 * 2u + 1u] * (1.0f - t) + src[i1 * 2u + 1u] * t;
    out[i * 2u] = std::clamp(out[i * 2u] + gain * l, -1.0f, 1.0f);
    out[i * 2u + 1u] = std::clamp(out[i * 2u + 1u] + gain * r, -1.0f, 1.0f);
  }
  return true;
}

void decode_anthem_quad_pair(const fs::path& fsb, const fs::path& cache_dir, uint32_t front_sub, uint32_t rear_sub,
                             std::vector<float>& out) {
  out.clear();
  if (!blend_fsb_subsound_48k(fsb, cache_dir, front_sub, 1.0f, out, true)) return;
  if (rear_sub != ~uint32_t{0}) (void)blend_fsb_subsound_48k(fsb, cache_dir, rear_sub, 0.7071f, out, false);
}

struct SnapshotMeta {
  const char* name;
  float ambient_static;
  float game_music;
};

constexpr SnapshotMeta kSnapshotMeta[] = {
    {"FreeRoam", 1.0f, 1.0f}, {"Race", 1.0f, 1.0f},    {"UIExterior", 1.0f, 0.46f}, {"UIInterior", 1.0f, 0.40f},
    {"Loading", 0.0f, 0.20f}, {"Paused", 0.0f, 0.20f}, {"Rewind", 0.0f, 0.20f},     {"Video", 0.0f, 0.0f},
};

bool mix_stereo_resampled(const float* src, size_t src_frames, int src_rate, float gain, bool loop, double& cursor,
                          float* out, size_t frames) {
  const double step = double(src_rate) / double(Fh2LiveAudioEngine::kSampleRate);
  for (size_t i = 0; i < frames; ++i) {
    if (!loop && cursor >= double(src_frames - 1u)) return false;
    const size_t i0 = loop ? (static_cast<size_t>(cursor) % src_frames) : static_cast<size_t>(cursor);
    const size_t i1 = loop ? ((i0 + 1u) % src_frames) : (i0 + 1u);
    const float frac = static_cast<float>(cursor - std::floor(cursor));
    const float vl = src[i0 * 2u] * (1.0f - frac) + src[i1 * 2u] * frac;
    const float vr = src[i0 * 2u + 1u] * (1.0f - frac) + src[i1 * 2u + 1u] * frac;
    out[i * 2u] = std::clamp(out[i * 2u] + vl * gain, -1.0f, 1.0f);
    out[i * 2u + 1u] = std::clamp(out[i * 2u + 1u] + vr * gain, -1.0f, 1.0f);
    cursor += step;
    if (loop && cursor >= double(src_frames)) cursor -= double(src_frames);
  }
  return true;
}

const SnapshotMeta& snapshot_meta(Fh2AudioSnapshotMode mode) noexcept {
  const size_t idx = static_cast<size_t>(mode);
  return kSnapshotMeta[idx < std::size(kSnapshotMeta) ? idx : 0u];
}

bool fallback_ui_cue_from_name(std::string_view play_name, audio::UiCue& out) {
  const std::string low = shift::core::lower_ascii(play_name);
  static constexpr std::pair<const char*, audio::UiCue> kMap[] = {
      {"back", audio::UiCue::kCancel},    {"cancel", audio::UiCue::kCancel},   {"unpause", audio::UiCue::kUnPause},
      {"close", audio::UiCue::kUnPause},  {"pause", audio::UiCue::kPause},     {"open", audio::UiCue::kPause},
      {"error", audio::UiCue::kError},    {"deny", audio::UiCue::kError},      {"fail", audio::UiCue::kError},
      {"tab", audio::UiCue::kVscroll},    {"vscroll", audio::UiCue::kVscroll}, {"move", audio::UiCue::kMove},
      {"scroll", audio::UiCue::kMove},    {"accept", audio::UiCue::kAccept},   {"select", audio::UiCue::kAccept},
      {"confirm", audio::UiCue::kAccept},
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

const char* fh2_snapshot_name(Fh2AudioSnapshotMode mode) noexcept {
  return snapshot_meta(mode).name;
}

float fh2_snapshot_ambient_static_gain(Fh2AudioSnapshotMode mode) noexcept {
  return snapshot_meta(mode).ambient_static;
}

float fh2_snapshot_game_music_gain(Fh2AudioSnapshotMode mode) noexcept {
  return snapshot_meta(mode).game_music;
}

float fh2_quad_ambience_speed_atten(float speed_mph) noexcept {
  // Matches Anthem_ambience.xml: BackgroundStreamStartBelowSpeed=35.0, StopAboveSpeed=40.0.
  return std::clamp((40.0f - speed_mph) / 5.0f, 0.0f, 1.0f);
}

bool fh2_stinger_to_ui_cue(Fh2FreeroamStinger kind, audio::UiCue& out_cue) noexcept {
  static constexpr audio::UiCue kStingerCues[] = {
      audio::UiCue::kAccept,          audio::UiCue::kSignSmash,         audio::UiCue::kSpeedCamera,
      audio::UiCue::kSpeedCamera,     audio::UiCue::kAchievementReward, audio::UiCue::kAccept,
      audio::UiCue::kRewindTapeStart, audio::UiCue::kSpeedCamera,       audio::UiCue::kH2hGo,
      audio::UiCue::kRaceFinish,      audio::UiCue::kH2hLoss,
  };
  const size_t idx = static_cast<size_t>(kind);
  if (idx == 0u || idx >= std::size(kStingerCues)) return false;
  out_cue = kStingerCues[idx];
  return true;
}

bool write_fh2_pcm16_stereo_wav(const fs::path& path, int rate, const float* stereo, size_t frames) {
  std::error_code ec;
  if (!path.parent_path().empty()) fs::create_directories(path.parent_path(), ec);
  std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
  if (!ofs) return false;
  const uint32_t db = static_cast<uint32_t>(frames) * 4u, sr = static_cast<uint32_t>(rate), br = sr * 4u;
  const uint32_t h32[2] = {36u + db, 16u};
  const uint16_t h16[4] = {1u, 2u, 4u, 16u};
  ofs.write("RIFF", 4).write(reinterpret_cast<const char*>(&h32[0]), 4).write("WAVEfmt ", 8);
  ofs.write(reinterpret_cast<const char*>(&h32[1]), 4).write(reinterpret_cast<const char*>(&h16[0]), 4);
  ofs.write(reinterpret_cast<const char*>(&sr), 4).write(reinterpret_cast<const char*>(&br), 4);
  ofs.write(reinterpret_cast<const char*>(&h16[2]), 4).write("data", 4).write(reinterpret_cast<const char*>(&db), 4);
  std::vector<int16_t> s16(frames * 2u);
  for (size_t i = 0; i < s16.size(); ++i) {
    const float v = std::isfinite(stereo[i]) ? std::clamp(stereo[i], -1.0f, 1.0f) : 0.0f;
    s16[i] = static_cast<int16_t>(std::lrint(v * 32767.0f));
  }
  if (!s16.empty()) ofs.write(reinterpret_cast<const char*>(s16.data()), std::streamsize(s16.size() * 2u));
  return ofs.good();
}

Fh2LiveAudioEngine::Fh2LiveAudioEngine() = default;

Fh2LiveAudioEngine::~Fh2LiveAudioEngine() {
  shutdown();
}

void Fh2LiveAudioEngine::load_anthem_acoustics(const fs::path& disc_root, const fs::path& cache_dir,
                                               const drive::Vec3& spawn_pos) {
  std::string text;
  if (shift::core::read_text_file(disc_root / "media" / "tracks" / "Anthem" / "Anthem_reverb.xml", text)) {
    std::vector<audio::ReverbTemplate> revs;
    if (audio::parse_reverb_xml(text, revs, nullptr) && !revs.empty()) acoustics_.set_reverb_templates(std::move(revs));
  }
  text.clear();
  if (shift::core::read_text_file(disc_root / "media" / "tracks" / "Anthem" / "Anthem_ambience.xml", text)) {
    std::vector<audio::AmbienceTemplate> ambs;
    if (audio::parse_ambience_xml(text, ambs, nullptr) && !ambs.empty())
      acoustics_.set_ambience_templates(std::move(ambs));
  }
  for (auto& bed : quad_amb_beds_) bed.clear();
  const fs::path fsb = disc_root / "media" / "audio" / "tracks" / "Anthem" / "AMB_Quads_Stream.fsb";
  if (fs::is_regular_file(fsb)) {
    // Retail AMB_Quads_Stream.fsb Front/Rear pairs: Town 16/17, Festival 2/3, Seashore 14/15.
    decode_anthem_quad_pair(fsb, cache_dir, 16u, 17u, quad_amb_beds_[size_t(Fh2AmbienceBiome::kTown)]);
    decode_anthem_quad_pair(fsb, cache_dir, 2u, 3u, quad_amb_beds_[size_t(Fh2AmbienceBiome::kFestival)]);
    decode_anthem_quad_pair(fsb, cache_dir, 14u, 15u, quad_amb_beds_[size_t(Fh2AmbienceBiome::kSeashore)]);
  }
  fs::path fest_fsb = disc_root / "media" / "audio" / "ambience" / "AMB_Festival.fsb";
  if (!fs::is_regular_file(fest_fsb)) fest_fsb = disc_root / "media" / "audio" / "Ambience" / "AMB_Festival.fsb";
  if (fs::is_regular_file(fest_fsb)) {
    auto& fbed = quad_amb_beds_[size_t(Fh2AmbienceBiome::kFestival)];
    if (!blend_fsb_subsound_48k(fest_fsb, cache_dir, 7u, 0.35f, fbed, false, true))
      (void)blend_fsb_subsound_48k(fest_fsb, cache_dir, 10u, 0.35f, fbed, false, true);
  }
  auto& ws_bed = quad_amb_beds_[size_t(Fh2AmbienceBiome::kWorkshopFestival)];
  const fs::path paint_fsb = disc_root / "media" / "audio" / "tracks" / "UIPaintshop" / "AMB_FA_Paintshop.fsb";
  if (fs::is_regular_file(paint_fsb)) {
    decode_anthem_quad_pair(paint_fsb, cache_dir, 1u, ~uint32_t{0}, ws_bed);
    if (ws_bed.empty()) decode_anthem_quad_pair(paint_fsb, cache_dir, 0u, ~uint32_t{0}, ws_bed);
  }
  if (ws_bed.empty() && fs::is_regular_file(fsb)) decode_anthem_quad_pair(fsb, cache_dir, 20u, 21u, ws_bed);
  quad_amb_cursor_ = 0u;
  quad_amb_gain_smooth_ = 0.0f;
  quad_hpf_x_ = quad_hpf_y_ = {0.0f, 0.0f};
  engine_.set_acoustics_sample(acoustics_.evaluate(float(spawn_pos.x), float(spawn_pos.y), float(spawn_pos.z), 0.0f));
}

bool Fh2LiveAudioEngine::load_engine_player(const std::string& car_media, const Fh2ActiveCarUpgrades& upgrades,
                                            double idle_rpm, double redline_rpm, std::string* note) {
  cars::Install install{};
  std::string err;
  if (!cars::discover_install(disc_root_, {}, {}, install, &err))
    return (note ? (*note = "discover_install failed: " + err, false) : false);
  audio::SoundFiles files;
  if (!files.open(install, &err)) return (note ? (*note = "SoundFiles::open failed: " + err, false) : false);
  auto baked = std::make_shared<audio::BakedSound>();
  const audio::UpgradeLevels lvls{upgrades.intake_level, upgrades.exhaust_level};
  if (!audio::decode_engine_sound_runtime(files, car_media, cache_dir_, *baked, &err, lvls))
    return (note ? (*note = "decode_engine_sound_runtime(" + car_media + ") failed: " + err, false) : false);

  balance_single_exhaust_pan(baked->loaded.sound);
  const double safe_idle = std::clamp(idle_rpm > 100.0 ? idle_rpm : 850.0, 400.0, 2500.0);
  const double safe_red = std::clamp(redline_rpm > safe_idle + 1000.0 ? redline_rpm : 7500.0, 3500.0, 14000.0);
  auto ep = std::make_unique<audio::EnginePlayer>(baked->loaded.sound, baked->table(), kSampleRate, safe_idle, safe_red,
                                                  baked->intake_chuff());
  ep->master = kEngineMaster;
  ep->descriptor_scalar = audio::EnginePlayer::descriptor_dsp_scalar(upgrades.intake_level, upgrades.exhaust_level,
                                                                     upgrades.camshaft_level);
  ep->attach_owner(baked);
  engine_ptr_ = ep.get();
  baked_ = std::move(baked);
  upgrades_ = upgrades;
  active_car_media_ = car_media;
  engine_.set_engine_player(std::move(ep));
  if (note) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), "fh2-live-audio: car=%s L(%d/%d/%d) groups=%zu dsp=%.2f", car_media.c_str(),
                  upgrades.intake_level, upgrades.exhaust_level, upgrades.camshaft_level,
                  baked_->loaded.sound.groups.size(), engine_ptr_->descriptor_scalar);
    *note = buf;
  }
  return true;
}

bool Fh2LiveAudioEngine::open(const fs::path& disc_root, const fs::path& cache_dir, const std::string& car_media,
                              const Fh2ActiveCarUpgrades& upgrades, double idle_rpm, double redline_rpm,
                              const drive::Vec3& spawn_pos, bool wait_for_sfx_decode, std::string* note) {
  std::lock_guard<std::mutex> lk(control_mu_);
  active_.store(false, std::memory_order_release);
  disc_root_ = disc_root;
  cache_dir_ = cache_dir.empty() ? (fs::temp_directory_path() / "shift_fh2_audio_cache") : cache_dir;

  if (!load_engine_player(car_media, upgrades, idle_rpm, redline_rpm, note)) return false;
  (void)engine_.load_mixer_configs(disc_root_);
  engine_.set_playback_system(audio::PlaybackSystem::kHomeTheater);
  engine_.set_master_volume(1.0f);
  engine_.set_mute(false);
  engine_.set_boot_muted(false);
  engine_.set_title_screen(false);
  engine_.set_radio_held(true);
  engine_.set_bus_level(audio::Bus::kMusic, 0.0f);
  engine_.set_bus_level(audio::Bus::kEngine, engine_gain_.load(std::memory_order_relaxed));
  set_sfx_gain(sfx_gain_.load(std::memory_order_relaxed));
  snapshot_mode_.store(static_cast<uint8_t>(Fh2AudioSnapshotMode::kFreeRoam), std::memory_order_release);
  last_snapshot_mode_ = Fh2AudioSnapshotMode::kFreeRoam;
  engine_.activate_matrix_snapshot(fh2_snapshot_name(Fh2AudioSnapshotMode::kFreeRoam));
  engine_.set_car_bus_dsp_mode(audio::CarDspMode::kOff);

  auto sfx = std::make_unique<audio::SfxEngine>(kSampleRate);
  sfx->set_engine_lfe_level(0.0f);
  (void)sfx->load(disc_root_, cache_dir_, baked_->loaded.sound.burble.wavebank);
  ui_catalog_ = sfx->ui_catalog();
  engine_.set_sfx_engine(std::move(sfx));
  if (wait_for_sfx_decode) {
    const auto wait_start = std::chrono::steady_clock::now();
    while (engine_.sfx_decoding() && std::chrono::steady_clock::now() - wait_start <= std::chrono::seconds(45))
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  load_anthem_acoustics(disc_root_, cache_dir_, spawn_pos);
  if (active_music_slot_.load(std::memory_order_acquire) < 0) {
    fs::path radio_fsb = disc_root_ / "media" / "audio" / "radio" / "Radio_Music.fsb";
    if (!fs::is_regular_file(radio_fsb)) radio_fsb = disc_root_ / "media" / "audio" / "Radio" / "Radio_Music.fsb";
    if (fs::is_regular_file(radio_fsb)) {
      for (uint32_t sub : {7u, 8u, 9u, 2u, 3u, 4u}) {
        auto pcm = std::make_shared<std::vector<float>>();
        int rate = 0;
        if (audio::decode_fsb_subsound_stereo(radio_fsb, sub, *pcm, rate, {}, cache_dir_) && pcm->size() >= 2u &&
            rate > 0 && pcm_has_audio_peak(*pcm)) {
          install_music_pcm_locked(std::move(pcm), rate);
          break;
        }
      }
    }
  }
  engine_.drain_commands_if_stopped();
  audio::EnginePlayer::Update u0{};
  u0.rpm = std::max(500.0, idle_rpm), u0.throttle = 0.16, u0.pos_torque = 0.28, u0.view = audio::View::kFollow;
  audio::VehicleAudioState vst0{};
  vst0.rpm = float(u0.rpm), vst0.idle_rpm = float(idle_rpm), vst0.redline_rpm = float(redline_rpm), vst0.gear = 1;
  if (baked_) copy_et_cmt_scales(baked_->loaded.sound, vst0);
  std::vector<float> scratch(2u * 400u, 0.0f);
  for (int i = 0; i < 40; ++i) {
    engine_.set_engine_input(u0);
    engine_.set_vehicle_state(vst0);
    engine_.render_offline(scratch.data(), 400);
  }
  prev_gear_ = 1, last_countdown_stage_ = 0;
  active_.store(true, std::memory_order_release);
  return true;
}

bool Fh2LiveAudioEngine::swap_car(const std::string& car_media, const Fh2ActiveCarUpgrades& upgrades, double idle_rpm,
                                  double redline_rpm, std::string* note) {
  std::lock_guard<std::mutex> lk(control_mu_);
  if (disc_root_.empty() || !load_engine_player(car_media, upgrades, idle_rpm, redline_rpm, note)) return false;
  if (baked_) engine_.reload_sfx_burble(disc_root_, cache_dir_, baked_->loaded.sound.burble.wavebank);
  return true;
}

audio::EnginePlayer::Update Fh2LiveAudioEngine::build_engine_update(const drive::Vehicle& v) const {
  audio::EnginePlayer::Update u{};
  const double rpm = v.rpm();
  double thr = v.applied_throttle();
  if (v.shifting() && v.assists().shifting != 2) {
    thr = std::max(thr, v.shaped_input().throttle) * 0.75;
  }
  const double torque = v.engine_torque(rpm, thr);
  const double full = v.engine_torque(rpm, 1.0);
  const double closed = v.engine_torque(rpm, 0.0);
  u.rpm = rpm;
  u.throttle = thr;
  u.pos_torque = (torque > 0.0 && full > 0.0) ? (torque / full) : 0.0;
  u.neg_torque = (torque < 0.0 && closed < 0.0) ? (torque / closed) : 0.0;
  const double idle = std::max(1.0, v.params().idle_rpm);
  const double idle_blend =
      std::clamp((1.28 * idle - rpm) / (0.32 * idle), 0.0, 1.0) * (1.0 - std::clamp(thr, 0.0, 1.0));
  u.throttle = std::max(u.throttle, 0.16 * idle_blend);
  u.pos_torque = std::max(u.pos_torque, 0.28 * idle_blend);
  u.neg_torque *= std::clamp((rpm - 1.15 * idle) / (0.35 * idle), 0.0, 1.0);
  audio::reconcile_shift_fuel_cut(u.throttle, u.pos_torque, u.neg_torque, v.shifting(), float(v.applied_throttle()));
  u.view = audio::View::kFollow;
  u.clutch = 1.0 - v.clutch();
  const auto& vp = v.params();
  if (v.gear() >= 1 && static_cast<size_t>(v.gear() - 1) < vp.gears.size()) {
    u.gear_ratio = std::fabs(vp.gears[static_cast<size_t>(v.gear() - 1)] * vp.final_drive);
  }
  return u;
}

audio::VehicleAudioState Fh2LiveAudioEngine::build_vehicle_state(const drive::Vehicle& v,
                                                                 const audio::EnginePlayer::Update& u) const {
  audio::VehicleAudioState vst{};
  const auto& vp = v.params();
  const drive::Vec3 p = v.position();
  const drive::Vec3 vel = v.velocity();
  const drive::Vec3 right = drive::rotate(v.orientation(), {1.0, 0.0, 0.0});
  const Fh2AudioSnapshotMode snap = snapshot_mode();
  vst.speed_mph = float(std::fabs(v.speed()) * 2.2369363);
  vst.top_speed_mph = 215.0f;
  vst.rpm = float(v.rpm());
  vst.idle_rpm = float(vp.idle_rpm);
  vst.redline_rpm = float(vp.redline_rpm);
  vst.throttle = float(v.applied_throttle());
  vst.engine_load = float(std::clamp(std::max(u.pos_torque, std::fabs(u.neg_torque)), 0.0, 1.0));
  vst.gear = v.gear();
  vst.gear_ratio = float(u.gear_ratio);
  vst.shifting = v.shifting();
  vst.clutch_pos = float(1.0 - v.clutch());
  vst.forced_induction = vp.has_turbo ? 1 : (vp.has_supercharger ? 2 : 0);
  vst.trans_level = std::clamp(upgrades_.transmission_level, 0, 3);
  vst.backfire_level = std::clamp(upgrades_.exhaust_level, 0, 3);
  vst.in_race = (snap == Fh2AudioSnapshotMode::kRace);
  vst.rewinding = (snap == Fh2AudioSnapshotMode::kRewind) && rewinding_.load(std::memory_order_relaxed);
  vst.rewind_speed = vst.rewinding ? 1.0f : 0.0f;
  vst.sim_paused = (snap == Fh2AudioSnapshotMode::kPaused || snap == Fh2AudioSnapshotMode::kLoading ||
                    snap == Fh2AudioSnapshotMode::kVideo);
  vst.music_active = (music_gain_.load(std::memory_order_relaxed) > 1e-4f) &&
                     (active_music_slot_.load(std::memory_order_relaxed) >= 0);
  if (baked_) copy_et_cmt_scales(baked_->loaded.sound, vst);

  const auto& ws = v.wheels();
  for (int wi = 0; wi < 4; ++wi) {
    auto& wa = vst.wheels[static_cast<size_t>(wi)];
    const auto& w = ws[static_cast<size_t>(wi)];
    const double roll_dir = (w.omega != 0.0) ? w.omega : v.speed();
    wa.slip_ratio = float(roll_dir < 0.0 ? -w.slip_ratio : w.slip_ratio);
    wa.slip_angle = float(std::fabs(w.slip_angle));
    wa.slip_combined = float(std::hypot(w.slip_ratio, w.slip_angle));
    wa.wheel_rpm = float(w.omega * 9.5492966);
    const double sload = std::max(100.0, v.static_load(wi));
    wa.load = w.contact ? float(std::clamp(w.load / sload, 0.0, 2.0)) : 0.0f;
    wa.surface_group = 0;
    wa.surface_index = 0;
  }
  vst.listener_pos = {float(p.x), float(p.y), float(p.z)};
  vst.listener_vel = {float(vel.x), float(vel.y), float(vel.z)};
  vst.listener_right = {float(right.x), float(right.y), float(right.z)};
  vst.focus_car_pos = vst.listener_pos;
  vst.has_focus_car_pos = true;
  return vst;
}

void Fh2LiveAudioEngine::push_vehicle(const drive::Vehicle& vehicle) {
  if (!active_.load(std::memory_order_acquire)) return;
  const int cur_gear = vehicle.gear();
  if (engine_ptr_ && cur_gear != prev_gear_ && cur_gear >= 1 && prev_gear_ >= 1) {
    engine_ptr_->trigger_shift_boost(cur_gear > prev_gear_);
  }
  prev_gear_ = cur_gear;

  const auto u = build_engine_update(vehicle);
  if (engine_ptr_) {
    const Fh2AudioSnapshotMode snap = snapshot_mode();
    const bool drive_snap = (snap == Fh2AudioSnapshotMode::kFreeRoam || snap == Fh2AudioSnapshotMode::kRace);
    const double idle = std::max(1.0, vehicle.params().idle_rpm);
    const double ib = drive_snap ? (std::clamp((1.28 * idle - vehicle.rpm()) / (0.32 * idle), 0.0, 1.0) *
                                    (1.0 - std::clamp(vehicle.applied_throttle(), 0.0, 1.0)))
                                 : 0.0;
    engine_ptr_->master = kEngineMaster * (1.0 + 0.52 * ib);
  }
  const auto vst = build_vehicle_state(vehicle, u);
  last_speed_mph_.store(vst.speed_mph, std::memory_order_relaxed);
  engine_.set_engine_input(u);
  engine_.set_vehicle_state(vst);
  engine_.set_dynamics_speed(vst.speed_mph, vst.top_speed_mph);
  const drive::Vec3 p = vehicle.position();
  const drive::Vec3 f = drive::rotate(vehicle.orientation(), {0.0, 0.0, 1.0});
  const float hdg = float(std::atan2(f.x, f.z));
  engine_.set_listener_pose({float(p.x), float(p.y), float(p.z)}, hdg);
  engine_.set_acoustics_sample(acoustics_.evaluate(float(p.x), float(p.y), float(p.z), hdg));
}

void Fh2LiveAudioEngine::install_music_pcm_locked(std::shared_ptr<const std::vector<float>> stereo_pcm, int src_rate) {
  if (!stereo_pcm || stereo_pcm->size() < 2u || src_rate <= 0) {
    // Keep preloaded Radio_Music.fsb slot alive for Hub/Workshop PA playback; freeroam
    // RADIO OFF silence is governed by music_gain_ == 0.0f.
    return;
  }
  const int slot = next_music_slot_;
  next_music_slot_ = (next_music_slot_ + 1) % int(kMusicSlots);
  music_slots_[size_t(slot)] = {std::move(stereo_pcm), nullptr, 0u, src_rate};
  music_slots_[size_t(slot)].data = music_slots_[size_t(slot)].owner->data();
  music_slots_[size_t(slot)].frames = music_slots_[size_t(slot)].owner->size() / 2u;
  active_music_slot_.store(slot, std::memory_order_release);
}

void Fh2LiveAudioEngine::set_music_pcm(std::shared_ptr<const std::vector<float>> stereo_pcm, int src_rate) {
  std::lock_guard<std::mutex> lk(control_mu_);
  install_music_pcm_locked(std::move(stereo_pcm), src_rate);
}

bool Fh2LiveAudioEngine::play_radio_vo_subsound(uint32_t subsound_idx, float gain) {
  std::lock_guard<std::mutex> lk(control_mu_);
  if (disc_root_.empty()) return false;
  fs::path vo_fsb = disc_root_ / "media" / "audio" / "radio" / "Radio_VO_EN.fsb";
  if (!fs::is_regular_file(vo_fsb)) vo_fsb = disc_root_ / "media" / "audio" / "Radio" / "Radio_VO_EN.fsb";
  if (!fs::is_regular_file(vo_fsb)) return false;
  auto pcm = std::make_shared<std::vector<float>>();
  int rate = 0;
  if (!audio::decode_fsb_subsound_stereo(vo_fsb, subsound_idx, *pcm, rate, {}, cache_dir_) || pcm->size() < 2u ||
      rate <= 0 || !pcm_has_audio_peak(*pcm)) {
    return false;
  }
  const int slot = next_vo_slot_ & 1;
  next_vo_slot_ = (next_vo_slot_ + 1) & 1;
  vo_slots_[size_t(slot)] = {pcm, pcm->data(), pcm->size() / 2u, rate};
  vo_gain_.store(std::isfinite(gain) ? std::clamp(gain, 0.0f, 1.5f) : 0.90f, std::memory_order_release);
  active_vo_slot_.store(slot, std::memory_order_release);
  vo_gen_.fetch_add(1u, std::memory_order_acq_rel);
  vo_playing_.store(true, std::memory_order_release);
  engine_.set_bus_level(audio::Bus::kEngine, engine_gain_.load(std::memory_order_relaxed) * 0.40f);
  return true;
}

void Fh2LiveAudioEngine::set_master_gain(float gain) {
  master_gain_.store(std::isfinite(gain) ? std::clamp(gain, 0.0f, 2.0f) : 1.0f, std::memory_order_release);
}

void Fh2LiveAudioEngine::set_engine_gain(float gain) {
  const float g = std::isfinite(gain) ? std::clamp(gain, 0.0f, 2.0f) : 1.0f;
  engine_gain_.store(g, std::memory_order_release);
  engine_.set_bus_level(audio::Bus::kEngine, g * (vo_playing_.load(std::memory_order_acquire) ? 0.40f : 1.0f));
}

void Fh2LiveAudioEngine::set_sfx_gain(float gain) {
  const float g = std::isfinite(gain) ? std::clamp(gain, 0.0f, 2.0f) : 1.0f;
  sfx_gain_.store(g, std::memory_order_release);
  for (audio::Bus b :
       {audio::Bus::kOtherCars, audio::Bus::kTyres, audio::Bus::kWind, audio::Bus::kAmbience, audio::Bus::kUi,
        audio::Bus::kVo, audio::Bus::kTransmission, audio::Bus::kSupercharger, audio::Bus::kTurbo,
        audio::Bus::kEngineDamage, audio::Bus::kBackfire, audio::Bus::kSuspension, audio::Bus::kCollision}) {
    engine_.set_bus_level(b, g);
  }
}

void Fh2LiveAudioEngine::set_music_gain(float gain) {
  const float g = std::isfinite(gain) ? std::clamp(gain, 0.0f, 1.5f) : 0.0f;
  music_gain_.store(g, std::memory_order_release);
}

void Fh2LiveAudioEngine::set_snapshot_mode(Fh2AudioSnapshotMode mode) {
  snapshot_mode_.store(static_cast<uint8_t>(mode), std::memory_order_release);
  if (mode == last_snapshot_mode_) return;
  last_snapshot_mode_ = mode;
  engine_.activate_matrix_snapshot(fh2_snapshot_name(mode));
  engine_.set_car_bus_dsp_mode(mode == Fh2AudioSnapshotMode::kRewind ? audio::CarDspMode::kRewind
                                                                     : audio::CarDspMode::kOff);
}

void Fh2LiveAudioEngine::set_race_audio_state(int /*mode*/, int countdown_stage) {
  if (countdown_stage > last_countdown_stage_ && countdown_stage >= 1 && countdown_stage <= 3) {
    trigger_ui(countdown_stage == 3 ? audio::UiCue::kCountdownGo : audio::UiCue::kCountdownTick);
  }
  last_countdown_stage_ = std::max(0, countdown_stage);
}

void Fh2LiveAudioEngine::trigger_ui(audio::UiCue cue) {
  last_ui_cue_.store(static_cast<uint8_t>(cue), std::memory_order_release);
  ui_trigger_count_.fetch_add(1u, std::memory_order_acq_rel);
  engine_.trigger_ui(cue);
}

void Fh2LiveAudioEngine::play_ui_event(std::string_view play_name, std::string_view scene, float gain) {
  if (ui_catalog_) {
    const int idx = ui_catalog_->resolve(play_name, scene);
    if (idx >= 0 && static_cast<size_t>(idx) < ui_catalog_->events().size()) {
      ui_trigger_count_.fetch_add(1u, std::memory_order_acq_rel);
      engine_.trigger_ui_event(ui_catalog_->events()[static_cast<size_t>(idx)], gain);
      return;
    }
  }
  audio::UiCue cue = audio::UiCue::kAccept;
  if (fallback_ui_cue_from_name(play_name, cue)) trigger_ui(cue);
}

void Fh2LiveAudioEngine::trigger_freeroam_stinger(Fh2FreeroamStinger kind) {
  audio::UiCue cue = audio::UiCue::kAccept;
  if (fh2_stinger_to_ui_cue(kind, cue)) trigger_ui(cue);
}

void Fh2LiveAudioEngine::enable_pcm_tap(const fs::path& wav_path, double max_seconds, bool include_preroll) {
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

bool Fh2LiveAudioEngine::flush_pcm_tap(std::string* summary) {
  std::lock_guard<std::mutex> lk(control_mu_);
  tap_enabled_.store(false, std::memory_order_release);
  if (tap_wav_path_.empty()) return false;
  size_t written = std::min(tap_write_frames_.load(std::memory_order_acquire), tap_capacity_frames_);
  if (tap_trim_preroll_ && written > size_t(kPrerollFrames)) written -= size_t(kPrerollFrames);
  if (written == 0u || !write_fh2_pcm16_stereo_wav(tap_wav_path_, kSampleRate, tap_pcm_.data(), written)) return false;
  if (summary) {
    char buf[192];
    std::snprintf(buf, sizeof(buf), "fh2-live-tap: wrote %s (%zu frames, %.3fs @ %d Hz, source=live_sdl_tap)",
                  tap_wav_path_.string().c_str(), written, double(written) / double(kSampleRate), kSampleRate);
    *summary = buf;
  }
  return true;
}

void Fh2LiveAudioEngine::mix_quad_ambience(float* out_interleaved, size_t frames) {
  const size_t desired = std::min(static_cast<size_t>(biome_.load(std::memory_order_relaxed)), kBiomeCount - 1u);
  const std::vector<float>* bed = &quad_amb_beds_[desired];
  if (bed->empty()) {
    for (const auto& cand : quad_amb_beds_)
      if (!cand.empty()) {
        bed = &cand;
        break;
      }
  }
  if (bed->empty()) return;

  const float target_g = kQuadAmbienceMixGain *
                         fh2_quad_ambience_speed_atten(last_speed_mph_.load(std::memory_order_relaxed)) *
                         fh2_snapshot_ambient_static_gain(snapshot_mode()) * sfx_gain_.load(std::memory_order_relaxed);
  if (target_g <= 1e-4f && quad_amb_gain_smooth_ <= 1e-4f) {
    quad_amb_gain_smooth_ = 0.0f;
    quad_hpf_x_ = {0.0f, 0.0f};
    quad_hpf_y_ = {0.0f, 0.0f};
    return;
  }
  const size_t qframes = bed->size() / 2u;
  constexpr float kSmoothAlpha = 0.002f, kHpfAlpha = 0.9896f;  // ~80 Hz 1st-order HPF @ 48 kHz
  for (size_t i = 0; i < frames; ++i) {
    quad_amb_gain_smooth_ += (target_g - quad_amb_gain_smooth_) * kSmoothAlpha;
    const size_t qi = quad_amb_cursor_ % qframes;
    for (size_t ch = 0; ch < 2u; ++ch) {
      const float x = (*bed)[qi * 2u + ch];
      const float y = kHpfAlpha * (quad_hpf_y_[ch] + x - quad_hpf_x_[ch]);
      quad_hpf_x_[ch] = x;
      quad_hpf_y_[ch] = y;
      out_interleaved[i * 2u + ch] = std::clamp(out_interleaved[i * 2u + ch] + y * quad_amb_gain_smooth_, -1.0f, 1.0f);
    }
    ++quad_amb_cursor_;
  }
}

void Fh2LiveAudioEngine::mix_radio_music(float* out_interleaved, size_t frames) {
  const int slot = active_music_slot_.load(std::memory_order_acquire);
  if (slot < 0 || slot >= int(kMusicSlots)) return;
  const float g = music_gain_.load(std::memory_order_relaxed) * music_duck_gain_.load(std::memory_order_relaxed) *
                  fh2_snapshot_game_music_gain(snapshot_mode());
  if (g <= 1e-4f) return;
  const MusicSlot& ms = music_slots_[size_t(slot)];
  if (!ms.data || ms.frames < 2u || ms.src_rate <= 0) return;
  if (slot != rt_music_slot_) rt_music_slot_ = slot, rt_music_cursor_ = 0.0;
  (void)mix_stereo_resampled(ms.data, ms.frames, ms.src_rate, g, true, rt_music_cursor_, out_interleaved, frames);
}

void Fh2LiveAudioEngine::mix_radio_vo(float* out_interleaved, size_t frames) {
  const uint32_t gen = vo_gen_.load(std::memory_order_acquire);
  if (gen != rt_vo_gen_) {
    rt_vo_gen_ = gen, rt_vo_slot_ = active_vo_slot_.load(std::memory_order_acquire), rt_vo_cursor_ = 0.0;
  }
  if (rt_vo_slot_ < 0 || !vo_playing_.load(std::memory_order_acquire)) return;
  const MusicSlot& vs = vo_slots_[size_t(rt_vo_slot_)];
  const float g = vo_gain_.load(std::memory_order_relaxed) * sfx_gain_.load(std::memory_order_relaxed);
  if (!vs.data || vs.frames < 2u || vs.src_rate <= 0 ||
      !mix_stereo_resampled(vs.data, vs.frames, vs.src_rate, g, false, rt_vo_cursor_, out_interleaved, frames)) {
    vo_playing_.store(false, std::memory_order_release);
    rt_vo_slot_ = -1;
    engine_.set_bus_level(audio::Bus::kEngine, engine_gain_.load(std::memory_order_relaxed));
  }
}

void Fh2LiveAudioEngine::record_tap_frames(const float* stereo, size_t frames) {
  if (!tap_enabled_.load(std::memory_order_acquire) || tap_capacity_frames_ == 0u) return;
  const size_t cur = tap_write_frames_.load(std::memory_order_relaxed);
  if (cur >= tap_capacity_frames_) return;
  const size_t avail = std::min(frames, tap_capacity_frames_ - cur);
  std::memcpy(tap_pcm_.data() + cur * 2u, stereo, avail * 2u * sizeof(float));
  tap_write_frames_.store(cur + avail, std::memory_order_release);
}

void Fh2LiveAudioEngine::render_stereo_block(float* out_interleaved, size_t frames) {
  if (!out_interleaved || frames == 0u) return;
  const float mg = master_gain_.load(std::memory_order_acquire);
  if (!active_.load(std::memory_order_acquire) || muted_.load(std::memory_order_acquire) || mg <= 1e-5f) {
    std::memset(out_interleaved, 0, frames * 2u * sizeof(float));
    record_tap_frames(out_interleaved, frames);
    return;
  }
  engine_.render_offline(out_interleaved, static_cast<int>(frames));
  mix_quad_ambience(out_interleaved, frames);
  mix_radio_music(out_interleaved, frames);
  mix_radio_vo(out_interleaved, frames);
  if (std::fabs(mg - 1.0f) > 1e-5f) {
    for (size_t i = 0; i < frames * 2u; ++i) out_interleaved[i] = std::clamp(out_interleaved[i] * mg, -1.0f, 1.0f);
  }
  record_tap_frames(out_interleaved, frames);
}

void Fh2LiveAudioEngine::shutdown() {
  std::lock_guard<std::mutex> lk(control_mu_);
  active_.store(false, std::memory_order_release);
  tap_enabled_.store(false, std::memory_order_release);
  active_music_slot_.store(-1, std::memory_order_release);
  active_vo_slot_.store(-1, std::memory_order_release);
  vo_playing_.store(false, std::memory_order_release);
  engine_.stop();
  engine_ptr_ = nullptr;
  ui_catalog_.reset();
  baked_.reset();
  for (auto& bed : quad_amb_beds_) bed.clear();
  quad_hpf_x_ = quad_hpf_y_ = {0.0f, 0.0f};
}

}  // namespace shift::games::fh2
