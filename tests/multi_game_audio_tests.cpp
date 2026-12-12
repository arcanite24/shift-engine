#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "audio/audio_engine.h"
#include "audio/live_multi_title_mixer.h"
#include "audio/multi_title_audio.h"
#include "audio/snapshot_routing.h"

#define SHIFT_VFS_AUDIO_PLAYBACK_ONLY
#include "../apps/carview/audio/vfs_audio_host.h"
#undef SHIFT_VFS_AUDIO_PLAYBACK_ONLY

namespace {

constexpr double kTwoPi = 6.283185307179586476925286766559;

int g_failures = 0;

void check(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check(static_cast<bool>(expr), #expr, __LINE__)

struct BlockMetrics {
  float peak = 0.0f;
  float rms = 0.0f;
  bool all_finite = true;
};

BlockMetrics analyze_stereo(const std::vector<float>& pcm) {
  BlockMetrics m{};
  double sum_sq = 0.0;
  for (float s : pcm) {
    if (!std::isfinite(s)) {
      m.all_finite = false;
      continue;
    }
    const float a = std::fabs(s);
    if (a > m.peak) m.peak = a;
    sum_sq += static_cast<double>(s) * static_cast<double>(s);
  }
  if (!pcm.empty()) {
    m.rms = static_cast<float>(std::sqrt(sum_sq / static_cast<double>(pcm.size())));
  }
  return m;
}

std::shared_ptr<const std::vector<float>> make_stereo_sine(int sample_rate, size_t frames, double freq_l_hz,
                                                           double freq_r_hz, float amp) {
  auto buf = std::make_shared<std::vector<float>>(frames * 2u, 0.0f);
  for (size_t i = 0; i < frames; ++i) {
    const double t = static_cast<double>(i) / static_cast<double>(sample_rate);
    (*buf)[i * 2u] = amp * static_cast<float>(std::sin(kTwoPi * freq_l_hz * t));
    (*buf)[i * 2u + 1u] = amp * static_cast<float>(std::sin(kTwoPi * freq_r_hz * t));
  }
  return buf;
}

void test_driving_states_and_limiter() {
  for (const char* game_id : {"fh2", "fm3"}) {
    audio::LiveMultiTitleMixer mixer;
    const auto profile = audio::audio_profile_for_game(game_id);
    mixer.configure(profile, 48000);
    using Mixer = audio::LiveMultiTitleMixer;
    CHECK(mixer.fev_version() == (std::string(game_id) == "fm3" ? Mixer::kFevVersionFm3 : Mixer::kFevVersionFh2));
    audio::MixSnapshotDef pause;
    pause.categories[size_t(audio::Category::kFocusCar)] = {.active = true, .dest_volume = 0, .fade_time = 0.05f};
    mixer.configure_pause_mix(&pause);

    constexpr size_t kFrames = 4800;  // 100 ms blocks
    std::vector<float> buf(kFrames * 2u, 0.0f);

    audio::LiveAudioTelemetry tel{};
    mixer.set_telemetry(tel);
    mixer.render_interleaved_f32(buf.data(), kFrames);
    const auto idle_m = analyze_stereo(buf);
    CHECK(idle_m.all_finite);
    CHECK(idle_m.peak <= 0.99f);
    CHECK(idle_m.rms > 0.01f);

    tel.rpm = 6200.0;
    tel.throttle = 1.0;
    tel.speed_mps = 55.0;
    tel.gear = 3;
    tel.active_aero = 0.85f;
    mixer.set_telemetry(tel);
    mixer.render_interleaved_f32(buf.data(), kFrames);
    const auto wot_m = analyze_stereo(buf);
    CHECK(wot_m.all_finite);
    CHECK(wot_m.peak <= 0.99f);
    CHECK(wot_m.rms > 0.05f);
    CHECK(wot_m.rms > idle_m.rms);

    mixer.trigger_gearshift_pop();
    mixer.render_interleaved_f32(buf.data(), kFrames);
    const auto pop_m = analyze_stereo(buf);
    CHECK(pop_m.all_finite && pop_m.peak <= 0.99f && pop_m.rms > 0.01f);

    tel.slip_mag = 0.95;
    tel.speed_mps = 32.0;
    tel.surface = 0;
    mixer.set_telemetry(tel);
    mixer.render_interleaved_f32(buf.data(), kFrames);
    const auto slip_asphalt_m = analyze_stereo(buf);
    CHECK(slip_asphalt_m.all_finite && slip_asphalt_m.peak <= 0.99f && slip_asphalt_m.rms > 0.01f);

    tel.surface = 3;  // curb rumble
    mixer.set_telemetry(tel);
    mixer.render_interleaved_f32(buf.data(), kFrames);
    const auto slip_curb_m = analyze_stereo(buf);
    CHECK(slip_curb_m.all_finite && slip_curb_m.peak <= 0.99f && slip_curb_m.rms > 0.01f);

    mixer.set_master_volume(2.0f);
    tel.rpm = 7450.0;  // near redline limiter
    tel.collision_impulse = 1.25;
    mixer.set_telemetry(tel);
    mixer.trigger_collision_thud(1.3f);
    mixer.render_interleaved_f32(buf.data(), kFrames);
    const auto col_m = analyze_stereo(buf);
    CHECK(col_m.all_finite);
    CHECK(col_m.peak <= 0.985f);
    CHECK(col_m.rms > 0.05f);

    const auto st = mixer.stats();
    CHECK(st.frames_rendered == kFrames * 6u);
    CHECK(st.peak_abs <= 0.985f);
    CHECK(st.rms > 0.01f);
    mixer.set_gameplay_paused(true);
    mixer.render_interleaved_f32(buf.data(), kFrames);
    CHECK(analyze_stereo(buf).rms > 0.01f);
    mixer.render_interleaved_f32(buf.data(), kFrames);
    CHECK(analyze_stereo(buf).peak < 1e-5f);
    mixer.set_gameplay_paused(false);
    mixer.render_interleaved_f32(buf.data(), kFrames);
    CHECK(analyze_stereo(buf).rms > 0.01f);
  }
}

void test_mute_zeroes_output() {
  audio::LiveMultiTitleMixer mixer;
  mixer.configure(audio::audio_profile_for_game("fm3"), 48000);

  auto music = make_stereo_sine(48000, 4800, 440.0, 550.0, 0.7f);
  mixer.set_music_pcm(music, 48000, "Track 1", "FM3 Soundtrack");
  mixer.set_music_volume(0.8f);

  audio::LiveAudioTelemetry tel{};
  tel.rpm = 5500.0;
  tel.throttle = 1.0;
  tel.speed_mps = 40.0;
  mixer.set_telemetry(tel);

  mixer.set_muted(true);
  CHECK(mixer.muted());

  std::vector<float> buf(2048u * 2u, 1.0f);
  mixer.render_interleaved_f32(buf.data(), 2048u);
  const auto muted_m = analyze_stereo(buf);
  CHECK(muted_m.all_finite);
  CHECK(muted_m.peak == 0.0f);
  CHECK(muted_m.rms == 0.0f);
  const auto st = mixer.stats();
  CHECK(st.peak_abs == 0.0f);
  CHECK(st.rms == 0.0f);
  CHECK(!st.music_playing);

  mixer.set_muted(false);
  CHECK(!mixer.muted());
  mixer.set_gameplay_paused(true);
  mixer.render_interleaved_f32(buf.data(), 2048u);
  const auto unmuted_m = analyze_stereo(buf);
  CHECK(unmuted_m.all_finite);
  CHECK(unmuted_m.rms > 0.05f);
  CHECK(unmuted_m.peak <= 0.985f);
}

void test_music_resampling_and_vo_ducking() {
  audio::LiveMultiTitleMixer mixer;
  mixer.configure(audio::audio_profile_for_game("fh2"), 48000);
  mixer.set_master_volume(1.0f);
  mixer.set_music_volume(0.80f);

  mixer.set_telemetry({.rpm = 0.0});
  std::vector<float> settle(4800u * 2u);
  mixer.render_interleaved_f32(settle.data(), 4800u);
  auto music_44k = make_stereo_sine(44100, 44100, 440.0, 660.0, 0.65f);
  mixer.set_music_pcm(music_44k, 44100, "Festival Drive", "Horizon Pulse");
  CHECK(mixer.current_music_title() == "Festival Drive");
  CHECK(mixer.current_music_station() == "Horizon Pulse");

  std::vector<float> unducked(4800u * 2u, 0.0f);
  mixer.render_interleaved_f32(unducked.data(), 4800u);
  const auto unducked_m = analyze_stereo(unducked);
  CHECK(unducked_m.all_finite);
  CHECK(unducked_m.peak <= 0.985f);
  CHECK(unducked_m.rms > 0.25f);
  CHECK(mixer.stats().music_playing);

  int crossings = 0;
  for (size_t i = 1; i < 4800u; ++i) {
    if (unducked[(i - 1u) * 2u] <= 0.0f && unducked[i * 2u] > 0.0f) {
      ++crossings;
    }
  }
  CHECK(crossings >= 42 && crossings <= 46);

  mixer.trigger_vo_duck(0.30f, "Turn left at the next junction.");
  CHECK(mixer.active_subtitle() == "Turn left at the next junction.");

  std::vector<float> attack(2400u * 2u, 0.0f);
  mixer.render_interleaved_f32(attack.data(), 2400u);
  CHECK(mixer.active_subtitle() == "Turn left at the next junction.");

  std::vector<float> ducked(4800u * 2u, 0.0f);
  mixer.render_interleaved_f32(ducked.data(), 4800u);
  const auto ducked_m = analyze_stereo(ducked);
  CHECK(ducked_m.all_finite);
  CHECK(ducked_m.rms > 0.05f);
  CHECK(ducked_m.rms < unducked_m.rms * 0.55f);

  std::vector<float> recovered(24000u * 2u);
  mixer.render_interleaved_f32(recovered.data(), 12000u);
  CHECK(mixer.active_subtitle().empty());
  mixer.render_interleaved_f32(recovered.data(), 24000u);
  CHECK(analyze_stereo(recovered).rms > ducked_m.rms * 1.6f);

  mixer.trigger_vo_duck(10.0f, "Interrupted DJ");
  mixer.render_interleaved_f32(settle.data(), 4800u);
  const auto nan = std::numeric_limits<float>::quiet_NaN();
  mixer.trigger_vo_duck(nan, {});
  mixer.set_music_pcm(nullptr, 48000, {}, "Radio Off");
  mixer.render_interleaved_f32(settle.data(), 4800u);
  CHECK(mixer.active_subtitle().empty() && !mixer.stats().music_playing);
  CHECK(analyze_stereo(settle).rms < 0.001f);
  mixer.set_music_volume(nan);
  mixer.set_music_pcm(music_44k, 44100, "Festival Drive", "Horizon Pulse");
  mixer.render_interleaved_f32(recovered.data(), 24000u);
  const auto resumed = analyze_stereo(recovered);
  CHECK(resumed.all_finite && resumed.rms > 0.10f && mixer.stats().music_playing);
}

void test_multithread_lock_free_stress() {
  audio::LiveMultiTitleMixer mixer;
  mixer.configure(audio::audio_profile_for_game("fm3"), 48000);
  mixer.set_master_volume(1.0f);
  mixer.set_music_volume(0.6f);

  std::vector<std::shared_ptr<const std::vector<float>>> buffers;
  buffers.push_back(make_stereo_sine(44100, 4410, 330.0, 440.0, 0.5f));
  buffers.push_back(make_stereo_sine(48000, 4800, 520.0, 620.0, 0.55f));
  buffers.push_back(make_stereo_sine(32000, 3200, 260.0, 390.0, 0.45f));
  buffers.push_back(make_stereo_sine(22050, 2205, 410.0, 510.0, 0.5f));
  const int rates[4] = {44100, 48000, 32000, 22050};

  constexpr int kRenderBlocks = 200;
  constexpr size_t kBlockFrames = 256;
  std::atomic<bool> rt_done{false};
  std::atomic<int> bad_samples{0};

  std::thread audio_thread([&]() {
    std::vector<float> out(kBlockFrames * 2u, 0.0f);
    for (int i = 0; i < kRenderBlocks; ++i) {
      mixer.render_interleaved_f32(out.data(), kBlockFrames);
      for (float s : out) {
        if (!std::isfinite(s) || std::fabs(s) > 0.99f) {
          bad_samples.fetch_add(1, std::memory_order_relaxed);
        }
      }
      if ((i & 7) == 0) {
        std::this_thread::yield();
      }
    }
    rt_done.store(true, std::memory_order_release);
  });

  int iter = 0;
  while (!rt_done.load(std::memory_order_acquire) || iter < 250) {
    audio::LiveAudioTelemetry tel{};
    tel.rpm = 1200.0 + static_cast<double>((iter * 97) % 6200);
    tel.redline_rpm = 7500.0;
    tel.throttle = static_cast<double>((iter * 13) % 100) / 100.0;
    tel.brake = ((iter % 11) == 0) ? 0.8 : 0.0;
    tel.speed_mps = static_cast<double>((iter * 5) % 85);
    tel.slip_mag = ((iter % 7) == 0) ? 0.85 : 0.05;
    tel.collision_impulse = ((iter % 29) == 0) ? 0.9 : 0.0;
    tel.gear = 1 + (iter % 6);
    tel.surface = static_cast<uint8_t>(iter % 6);
    tel.handbrake = ((iter % 19) == 0);
    tel.active_aero = static_cast<float>((iter % 10)) * 0.1f;
    mixer.set_telemetry(tel);

    if ((iter % 3) == 0) {
      const size_t idx = static_cast<size_t>(iter) % buffers.size();
      mixer.set_music_pcm(buffers[idx], rates[idx], "Track " + std::to_string(idx), "FM3 Soundtrack");
    } else if ((iter % 17) == 0) {
      mixer.set_music_pcm(nullptr, 48000, {}, {});
    }
    if ((iter % 13) == 0) mixer.trigger_gearshift_pop();
    if ((iter % 23) == 0) mixer.trigger_collision_thud(0.8f);
    if ((iter % 31) == 0) mixer.trigger_vo_duck(0.15f, "Approaching apex");
    (void)mixer.stats();
    ++iter;
    if (iter > 4000 && rt_done.load(std::memory_order_acquire)) break;
  }

  audio_thread.join();

  CHECK(bad_samples.load(std::memory_order_relaxed) == 0);
  const auto final_stats = mixer.stats();
  CHECK(final_stats.frames_rendered == static_cast<uint64_t>(kRenderBlocks) * kBlockFrames);
  CHECK(final_stats.peak_abs <= 0.99f);
}

std::vector<float> make_mono_sine(int sample_rate, size_t frames, double freq_hz, float amp) {
  std::vector<float> buf(frames, 0.0f);
  for (size_t i = 0; i < frames; ++i) {
    const double t = static_cast<double>(i) / static_cast<double>(sample_rate);
    buf[i] = amp * static_cast<float>(std::sin(kTwoPi * freq_hz * t));
  }
  return buf;
}

int count_left_zero_crossings(const std::vector<float>& stereo_pcm) {
  int crossings = 0;
  const size_t frames = stereo_pcm.size() / 2u;
  for (size_t i = 1; i < frames; ++i) {
    if (stereo_pcm[(i - 1u) * 2u] <= 0.0f && stereo_pcm[i * 2u] > 0.0f) {
      ++crossings;
    }
  }
  return crossings;
}

std::shared_ptr<audio::EngineSampleBank> make_synthetic_engine_bank(const std::string& name,
                                                                    bool include_off_load,
                                                                    float base_amp = 0.72f) {
  auto bank = std::make_shared<audio::EngineSampleBank>();
  bank->bank_name = name;

  const struct {
    float rpm;
    double freq_hz;
  } on_specs[] = {
      {1500.0f, 110.0},
      {4000.0f, 260.0},
      {6800.0f, 440.0},
  };
  for (const auto& sp : on_specs) {
    audio::EngineSampleLoop loop{};
    loop.mono_pcm = make_mono_sine(48000, 4800, sp.freq_hz, base_amp);
    loop.sample_rate = 48000;
    loop.nominal_rpm = sp.rpm;
    loop.loop_start = 0;
    loop.loop_end = static_cast<uint32_t>(loop.mono_pcm.size());
    loop.is_on_load = true;
    bank->on_load_loops.push_back(std::move(loop));
  }

  if (include_off_load) {
    const struct {
      float rpm;
      double freq_hz;
    } off_specs[] = {
        {2000.0f, 95.0},
        {5500.0f, 210.0},
    };
    for (const auto& sp : off_specs) {
      audio::EngineSampleLoop loop{};
      loop.mono_pcm = make_mono_sine(48000, 4800, sp.freq_hz, base_amp * 0.45f);
      loop.sample_rate = 48000;
      loop.nominal_rpm = sp.rpm;
      loop.loop_start = 0;
      loop.loop_end = static_cast<uint32_t>(loop.mono_pcm.size());
      loop.is_on_load = false;
      bank->off_load_loops.push_back(std::move(loop));
    }
  }

  bank->gearshift_pcm = make_mono_sine(48000, 3600, 320.0, 0.85f);
  bank->gearshift_rate = 48000;
  bank->turbo_blowoff_pcm = make_mono_sine(48000, 3600, 1450.0, 0.80f);
  bank->turbo_blowoff_rate = 48000;
  bank->tyre_screech_pcm = make_mono_sine(48000, 4800, 980.0, 0.78f);
  bank->tyre_screech_rate = 48000;
  return bank;
}

void test_engine_sample_bank_rpm_and_load_crossfade() {
  audio::LiveMultiTitleMixer mixer;
  mixer.configure(audio::audio_profile_for_game("fm3"), 48000);
  CHECK(!mixer.using_real_engine_samples());

  auto bank = make_synthetic_engine_bank("synthetic_v10", true);
  mixer.set_engine_sample_bank(bank);
  CHECK(mixer.using_real_engine_samples());
  CHECK(mixer.active_engine_bank_name() == "synthetic_v10");

  constexpr size_t kFrames = 4800;  // 100 ms
  std::vector<float> settle(kFrames * 2u, 0.0f);
  std::vector<float> low_rpm_buf(kFrames * 2u, 0.0f);
  std::vector<float> high_rpm_buf(kFrames * 2u, 0.0f);
  std::vector<float> throttle_on_buf(kFrames * 2u, 0.0f);
  std::vector<float> throttle_off_buf(kFrames * 2u, 0.0f);

  audio::LiveAudioTelemetry tel{};
  tel.rpm = 1600.0;
  tel.redline_rpm = 7500.0;
  tel.throttle = 1.0;
  tel.speed_mps = 15.0;
  tel.gear = 1;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(settle.data(), kFrames);
  mixer.render_interleaved_f32(low_rpm_buf.data(), kFrames);
  const auto low_m = analyze_stereo(low_rpm_buf);
  CHECK(low_m.all_finite);
  CHECK(low_m.peak <= 0.99f);
  CHECK(low_m.rms > 0.01f);
  CHECK(mixer.stats().using_real_engine_samples);

  tel.rpm = 6600.0;
  tel.throttle = 1.0;
  tel.speed_mps = 50.0;
  tel.gear = 4;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(settle.data(), kFrames);
  mixer.render_interleaved_f32(high_rpm_buf.data(), kFrames);
  const auto high_m = analyze_stereo(high_rpm_buf);
  CHECK(high_m.all_finite);
  CHECK(high_m.peak <= 0.99f);
  CHECK(high_m.rms > 0.01f);

  const int low_zc = count_left_zero_crossings(low_rpm_buf);
  const int high_zc = count_left_zero_crossings(high_rpm_buf);
  CHECK(high_zc > low_zc * 2);

  tel.rpm = 4000.0;
  tel.throttle = 1.0;
  tel.speed_mps = 30.0;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(settle.data(), kFrames);
  mixer.render_interleaved_f32(throttle_on_buf.data(), kFrames);
  const auto on_m = analyze_stereo(throttle_on_buf);

  tel.throttle = 0.0;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(settle.data(), kFrames);
  mixer.render_interleaved_f32(throttle_off_buf.data(), kFrames);
  const auto off_m = analyze_stereo(throttle_off_buf);
  CHECK(on_m.all_finite && off_m.all_finite);
  CHECK(on_m.peak <= 0.99f && off_m.peak <= 0.99f);
  CHECK(on_m.rms > 0.01f && off_m.rms > 0.01f);
  CHECK(on_m.rms > off_m.rms * 1.35f);

  auto on_only_bank = make_synthetic_engine_bank("synthetic_on_only", false);
  mixer.set_engine_sample_bank(on_only_bank);
  tel.rpm = 5500.0;
  tel.throttle = 1.0;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(settle.data(), kFrames);
  mixer.render_interleaved_f32(throttle_on_buf.data(), kFrames);
  const auto on_only_wot = analyze_stereo(throttle_on_buf);

  tel.throttle = 0.0;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(settle.data(), kFrames);
  mixer.render_interleaved_f32(throttle_off_buf.data(), kFrames);
  const auto on_only_coast = analyze_stereo(throttle_off_buf);
  CHECK(on_only_wot.all_finite && on_only_coast.all_finite);
  CHECK(on_only_coast.rms > 0.01f);
  CHECK(on_only_wot.rms > on_only_coast.rms * 1.25f);

  mixer.set_engine_sample_bank(nullptr);
  CHECK(!mixer.using_real_engine_samples());
  mixer.render_interleaved_f32(settle.data(), kFrames);
  CHECK(!mixer.stats().using_real_engine_samples);
  CHECK(analyze_stereo(settle).rms > 0.01f);
}

void test_engine_sample_bank_lock_free_hotswap() {
  audio::LiveMultiTitleMixer mixer;
  mixer.configure(audio::audio_profile_for_game("fh2"), 48000);

  std::vector<std::shared_ptr<const audio::EngineSampleBank>> banks;
  banks.push_back(make_synthetic_engine_bank("bank_a", true, 0.70f));
  banks.push_back(make_synthetic_engine_bank("bank_b", false, 0.60f));
  banks.push_back(make_synthetic_engine_bank("bank_c", true, 0.80f));
  banks.push_back(make_synthetic_engine_bank("bank_d", false, 0.50f));

  constexpr int kRenderBlocks = 240;
  constexpr size_t kBlockFrames = 256;
  std::atomic<bool> rt_done{false};
  std::atomic<int> bad_samples{0};

  std::thread audio_thread([&]() {
    std::vector<float> out(kBlockFrames * 2u, 0.0f);
    for (int i = 0; i < kRenderBlocks; ++i) {
      mixer.render_interleaved_f32(out.data(), kBlockFrames);
      for (float s : out) {
        if (!std::isfinite(s) || std::fabs(s) > 0.99f) {
          bad_samples.fetch_add(1, std::memory_order_relaxed);
        }
      }
      if ((i & 7) == 0) std::this_thread::yield();
    }
    rt_done.store(true, std::memory_order_release);
  });

  int iter = 0;
  while (!rt_done.load(std::memory_order_acquire) || iter < 240) {
    audio::LiveAudioTelemetry tel{};
    tel.rpm = 1100.0 + static_cast<double>((iter * 173) % 6400);
    tel.redline_rpm = 7500.0;
    tel.throttle = ((iter % 2) == 0) ? 0.95 : 0.08;
    tel.speed_mps = 35.0;
    tel.slip_mag = ((iter % 5) == 0) ? 0.8 : 0.0;
    tel.gear = 1 + (iter % 6);
    mixer.set_telemetry(tel);

    if ((iter % 9) == 0) {
      mixer.set_engine_sample_bank(nullptr);
    } else {
      mixer.set_engine_sample_bank(banks[static_cast<size_t>(iter) % banks.size()]);
    }
    if ((iter % 11) == 0) mixer.trigger_gearshift_pop();
    (void)mixer.using_real_engine_samples();
    (void)mixer.active_engine_bank_name();
    ++iter;
    if (iter > 4000 && rt_done.load(std::memory_order_acquire)) break;
  }

  audio_thread.join();
  CHECK(bad_samples.load(std::memory_order_relaxed) == 0);
}

void test_engine_bank_gearshift_turbo_and_tyre_samples() {
  audio::LiveMultiTitleMixer mixer;
  mixer.configure(audio::audio_profile_for_game("fm3"), 48000);

  // Quiet base engine loop so gearshift pop, turbo blowoff, and tyre screech stand out clearly.
  auto bank = make_synthetic_engine_bank("synthetic_turbo", true, 0.01f);
  mixer.set_engine_sample_bank(bank);

  constexpr size_t kFrames = 2400;  // 50 ms
  std::vector<float> buf(kFrames * 2u, 0.0f);

  // 1. Steady baseline at mid-high RPM, high throttle (keep gear=1 so no auto-shift triggers yet).
  audio::LiveAudioTelemetry tel{};
  tel.rpm = 5600.0;
  tel.redline_rpm = 7500.0;
  tel.throttle = 0.90;
  tel.speed_mps = 30.0;
  tel.slip_mag = 0.0;
  tel.gear = 1;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(buf.data(), kFrames);
  mixer.render_interleaved_f32(buf.data(), kFrames);
  const auto base_m = analyze_stereo(buf);
  CHECK(base_m.all_finite);
  CHECK(base_m.peak <= 0.99f);

  mixer.trigger_gearshift_pop();
  mixer.render_interleaved_f32(buf.data(), kFrames);
  const auto pop_m = analyze_stereo(buf);
  CHECK(pop_m.all_finite);
  CHECK(pop_m.peak <= 0.99f);
  CHECK(pop_m.rms > base_m.rms * 2.5f);

  mixer.render_interleaved_f32(buf.data(), kFrames);
  mixer.render_interleaved_f32(buf.data(), kFrames);

  tel.throttle = 0.10;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(buf.data(), kFrames);
  const auto turbo_m = analyze_stereo(buf);
  CHECK(turbo_m.all_finite);
  CHECK(turbo_m.peak <= 0.99f);

  mixer.render_interleaved_f32(buf.data(), kFrames);
  mixer.render_interleaved_f32(buf.data(), kFrames);
  const auto coast_after_m = analyze_stereo(buf);
  CHECK(turbo_m.rms > coast_after_m.rms * 2.5f);

  tel.slip_mag = 0.95;
  tel.speed_mps = 35.0;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(buf.data(), kFrames);
  const auto tyre_m = analyze_stereo(buf);
  CHECK(tyre_m.all_finite);
  CHECK(tyre_m.peak <= 0.99f);
  CHECK(tyre_m.rms > coast_after_m.rms * 2.0f);
}

void test_render_wav_capture() {
  std::vector<audio::LiveAudioTelemetry> frames;
  frames.reserve(30u);
  for (int i = 0; i < 30; ++i) {
    audio::LiveAudioTelemetry tel{};
    tel.rpm = 1800.0 + static_cast<double>(i) * 180.0;
    tel.redline_rpm = 7500.0;
    tel.throttle = (i < 22) ? 0.95 : 0.10;
    tel.speed_mps = 12.0 + static_cast<double>(i) * 1.5;
    tel.slip_mag = (i >= 10 && i <= 15) ? 0.75 : 0.05;
    tel.gear = (i < 15) ? 2 : 3;
    frames.push_back(tel);
  }

  auto bank = make_synthetic_engine_bank("wav_capture_bank", true);
  std::error_code ec;
  const auto wav_path = std::filesystem::temp_directory_path(ec) / "shift_multi_game_audio_test_capture.wav";
  std::filesystem::remove(wav_path, ec);

  audio::MultiTitleAudioStats wav_stats{};
  std::string err;
  const bool ok = audio::render_wav_capture(wav_path, audio::audio_profile_for_game("fh2"), frames, 1.0 / 60.0, bank,
                                            nullptr, 48000, 48000, &wav_stats, &err);
  CHECK(ok);
  CHECK(err.empty());
  CHECK(wav_stats.total_frames == 24000u);
  CHECK(wav_stats.sample_rate == 48000);
  CHECK(wav_stats.rms_left > 0.01);
  CHECK(wav_stats.rms_right > 0.01);
  CHECK(wav_stats.peak_abs > 0.02);
  CHECK(wav_stats.peak_abs <= 0.99);

  std::ifstream in(wav_path, std::ios::binary);
  CHECK(static_cast<bool>(in));
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  in.close();
  std::filesystem::remove(wav_path, ec);

  CHECK(bytes.size() == 44u + wav_stats.total_frames * 4u);
  if (bytes.size() >= 44u) {
    CHECK(std::memcmp(bytes.data() + 0, "RIFF", 4) == 0);
    CHECK(std::memcmp(bytes.data() + 8, "WAVE", 4) == 0);
    CHECK(std::memcmp(bytes.data() + 12, "fmt ", 4) == 0);
    CHECK(std::memcmp(bytes.data() + 36, "data", 4) == 0);
    const uint16_t audio_fmt = static_cast<uint16_t>(bytes[20] | (bytes[21] << 8));
    const uint16_t channels = static_cast<uint16_t>(bytes[22] | (bytes[23] << 8));
    const uint32_t rate = static_cast<uint32_t>(bytes[24] | (bytes[25] << 8) | (bytes[26] << 16) | (bytes[27] << 24));
    const uint16_t bits = static_cast<uint16_t>(bytes[34] | (bytes[35] << 8));
    CHECK(audio_fmt == 1u);
    CHECK(channels == 2u);
    CHECK(rate == 48000u);
    CHECK(bits == 16u);
  }
}

void test_vfs_radio_rollover_and_frame_dt() {
  using namespace carview::detail;
  audio::LiveMultiTitleMixer mixer;
  mixer.configure(audio::audio_profile_for_game("fm3"), 48000);
  mixer.set_engine_volume(0.0f);
  mixer.set_sfx_volume(0.0f);
  mixer.set_music_volume(1.0f);
  constexpr std::string_view stations[] = {"Pulse", "Pulse", "Bass", "Pulse"};
  size_t active = 0;
  RadioPlaybackClock clock;
  auto play = [&](size_t i) {
    if (stations[i] != stations[active] || i == 1u) return false;
    active = i;
    mixer.set_music_pcm(std::make_shared<const std::vector<float>>(8u, i == 0u ? 0.1f : 0.3f), 24000, {},
                        std::string(stations[i]));
    clock.reset(4u, 24000, mixer.sample_rate());
    return true;
  };
  CHECK(play(0u));
  float block[16]{};
  mixer.render_interleaved_f32(block, 7u);
  clock.advance(7u);
  CHECK(!clock.finished() && block[0] > 0.09f && block[0] < 0.11f);
  mixer.render_interleaved_f32(block, 1u);
  clock.advance(1u);
  CHECK(clock.finished() && visit_radio_tracks(4u, active + 1u, false, play) && active == 3u);
  mixer.render_interleaved_f32(block, 8u);
  clock.advance(8u);
  CHECK(block[0] > 0.28f && block[0] < 0.32f && clock.finished());
  CHECK(visit_radio_tracks(4u, active + 1u, false, play) && active == 0u && !clock.finished());
  audio::MultiTitleVoDirector vo;
  CHECK(vo.enqueue({.cue_id = "dj", .duration_s = 1.0}));
  const auto inf = std::numeric_limits<double>::infinity();
  for (const double dt : {std::numeric_limits<double>::quiet_NaN(), inf, -inf, -1.0, 0.0})
    vo.step(bounded_audio_frame_dt(dt));
  CHECK(vo.active_subtitle() && vo.active_subtitle()->remaining_s == 1.0);
  vo.step(bounded_audio_frame_dt(1000.0));
  CHECK(vo.active_subtitle() && vo.active_subtitle()->remaining_s == 0.75);
}

void test_fh2_radio_lst_parsing() {
  const std::string music_lst =
      "Z:\\Media\\Src\\Audio\\Radio\\music\\Blank.wav, quality=0, fsound_loop_off\r\n"
      "Z:\\Media\\Src\\Audio\\Radio\\music\\autoshow\\HZ2_AutoShow_DukeDumont_IGotU.wav, quality=0, fsound_loop_off\r\n"
      "Z:\\Media\\Src\\Audio\\Radio\\music\\r1\\HZ2_R1_Chvrches_TheMotherWeShare.wav, quality=0, fsound_loop_off\n"
      "Z:\\Media\\Src\\Audio\\Radio\\music\\r2\\HZ2_R2_EricPrydz_Liberate.wav, quality=0, fsound_loop_off\n"
      "Z:\\Media\\Src\\Audio\\Radio\\music\\Blank.wav, quality=0, fsound_loop_off\n"
      "Z:\\Media\\Src\\Audio\\Radio\\music\\r3\\HZ2_R3_TheClash_TrainInVain.wav, quality=0, fsound_loop_off\n"
      "Z:\\Media\\Src\\Audio\\Radio\\music\\r4\\HZ2_R4_LondonElektricity_JustOneSecond.wav, quality=0, fsound_loop_off\n"
      "Z:\\Media\\Src\\Audio\\Radio\\music\\r5\\HZ2_R5_DJShadow_SixDays.wav, quality=0, fsound_loop_off\n"
      "Z:\\Media\\Src\\Audio\\Radio\\music\\r6\\HZ2_R6_Vivaldi_FourSeasonsSpring.wav, quality=0, fsound_loop_off\n"
      "Z:\\Media\\Src\\Audio\\Radio\\music\\prerace\\HZ2_PreRace_M83_MidnightCity.wav, quality=0, fsound_loop_off\n"
      "Z:\\Media\\Src\\Audio\\Radio\\music\\paintshop\\HZ2_PaintShop_Phoenix_1901.wav, quality=0, fsound_loop_off\n";
  const auto tracks = audio::parse_fh2_radio_music_lst(music_lst);
  CHECK(tracks.size() == 9u);
  constexpr std::tuple<int, std::string_view, std::string_view, std::string_view> expected[] = {
      {1, "Festival Autoshow", "Duke Dumont", "I Got U"},
      {2, "Horizon Pulse", "Chvrches", "The Mother We Share"},
      {3, "Horizon Bass Arena", "Eric Prydz", "Liberate"},
      {5, "Horizon XS", "The Clash", "Train In Vain"},
      {6, "Hospital Records", "London Elektricity", "Just One Second"},
      {7, "Ninja Tune", "DJ Shadow", "Six Days"},
      {8, "Levante FM", "Vivaldi", "Four Seasons Spring"},
      {9, "Festival Pre-Race", "M83", "Midnight City"},
      {10, "Festival Paintshop", "Phoenix", "1901"},
  };
  if (tracks.size() == std::size(expected)) {
    for (size_t i = 0; i < tracks.size(); ++i) {
      const auto& [index, station, artist, title] = expected[i];
      const auto& track = tracks[i];
      CHECK(track.fsb_subsound_index == index && track.station == station && track.artist == artist &&
            track.title == title);
    }
  }
  const std::string vo_lst =
      "r1\\HZ2_VO_Stinger_HorizonPulse_01.wav, quality=0, fsound_loop_off\n"
      "Blank.wav, quality=0, fsound_loop_off\n"
      "r2\\HZ2_VO_Stinger_HorizonBassArena_01.wav, quality=0, fsound_loop_off\n"
      "festival\\HZ2_VO_Ben_RoadTripIntro_01.wav, quality=0, fsound_loop_off\n";
  const auto vo_cues = audio::parse_fh2_radio_vo_lst(vo_lst);
  CHECK(vo_cues.size() == 3u);
  if (vo_cues.size() == 3u) {
    CHECK(vo_cues[0].fsb_subsound_index == 0 && vo_cues[0].station == "Horizon Pulse" && vo_cues[0].is_stinger);
    CHECK(vo_cues[1].fsb_subsound_index == 2 && vo_cues[1].station == "Horizon Bass Arena" && vo_cues[1].is_stinger);
    CHECK(vo_cues[2].fsb_subsound_index == 3 && vo_cues[2].artist == "Ben" && !vo_cues[2].is_stinger);
  }
}
void test_fh2_offroad_gravel_and_traffic_doppler() {
  audio::LiveMultiTitleMixer mixer;
  mixer.configure(audio::audio_profile_for_game("fh2"), 48000);
  mixer.set_master_volume(1.0f);
  constexpr size_t kFrames = 4800;  // 100 ms
  std::vector<float> settle(kFrames * 2u, 0.0f);
  std::vector<float> buf(kFrames * 2u, 0.0f);
  // Isolate off-road & traffic layers with engine off and no music.
  audio::LiveAudioTelemetry tel{};
  tel.rpm = 0.0;
  tel.throttle = 0.0;
  tel.speed_mps = 0.0;
  tel.offroad_surface_01 = 0.0f;
  tel.traffic_passby_01 = 0.0f;
  tel.traffic_doppler_shift = 0.0f;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(settle.data(), kFrames);
  mixer.render_interleaved_f32(buf.data(), kFrames);
  const auto silent_m = analyze_stereo(buf);
  CHECK(silent_m.all_finite);
  CHECK(silent_m.rms < 1.0e-4f);
  tel.speed_mps = 26.0;
  tel.offroad_surface_01 = 0.90f;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(settle.data(), kFrames);
  mixer.render_interleaved_f32(buf.data(), kFrames);
  const auto gravel_m = analyze_stereo(buf);
  CHECK(gravel_m.all_finite);
  CHECK(gravel_m.peak <= 0.985f);
  CHECK(gravel_m.rms > 0.015f);

  double diff_sq = 0.0;
  for (size_t i = 0; i < kFrames; ++i) {
    const double d = static_cast<double>(buf[i * 2u] - buf[i * 2u + 1u]);
    diff_sq += d * d;
  }
  const double stereo_diff_rms = std::sqrt(diff_sq / static_cast<double>(kFrames));
  CHECK(stereo_diff_rms > 0.005);

  tel.offroad_surface_01 = 0.0f;
  tel.speed_mps = 0.0;
  tel.traffic_passby_01 = 0.90f;
  tel.traffic_doppler_shift = 0.85f;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(settle.data(), kFrames);
  std::vector<float> approach_buf(kFrames * 2u, 0.0f);
  mixer.render_interleaved_f32(approach_buf.data(), kFrames);
  const auto app_m = analyze_stereo(approach_buf);
  CHECK(app_m.all_finite);
  CHECK(app_m.peak <= 0.985f);
  CHECK(app_m.rms > 0.015f);

  tel.traffic_doppler_shift = -0.85f;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(settle.data(), kFrames);
  std::vector<float> recede_buf(kFrames * 2u, 0.0f);
  mixer.render_interleaved_f32(recede_buf.data(), kFrames);
  const auto rec_m = analyze_stereo(recede_buf);
  CHECK(rec_m.all_finite);
  CHECK(rec_m.peak <= 0.985f);
  CHECK(rec_m.rms > 0.015f);

  // Approaching traffic has higher Doppler pitch (more zero-crossings) and right-biased pan vs left-biased receding.
  const int app_zc = count_left_zero_crossings(approach_buf);
  const int rec_zc = count_left_zero_crossings(recede_buf);
  CHECK(app_zc > rec_zc);

  auto chan_rms = [](const std::vector<float>& stereo, size_t ch) {
    double s2 = 0.0;
    const size_t n = stereo.size() / 2u;
    for (size_t i = 0; i < n; ++i) {
      const double v = static_cast<double>(stereo[i * 2u + ch]);
      s2 += v * v;
    }
    return std::sqrt(s2 / static_cast<double>(std::max<size_t>(1u, n)));
  };
  CHECK(chan_rms(approach_buf, 1u) > chan_rms(approach_buf, 0u));
  CHECK(chan_rms(recede_buf, 0u) > chan_rms(recede_buf, 1u));

  auto bank = make_synthetic_engine_bank("fh2_huracan_v10", true);
  auto music = make_stereo_sine(48000, 4800, 392.0, 493.88, 0.55f);
  mixer.set_engine_sample_bank(bank);
  mixer.set_music_pcm(music, 48000, "Duke Dumont - I Got U", "Horizon Pulse");
  tel.rpm = 6400.0;
  tel.throttle = 1.0;
  tel.speed_mps = 42.0;
  tel.slip_mag = 0.55;
  tel.offroad_surface_01 = 0.85f;
  tel.traffic_passby_01 = 0.85f;
  tel.traffic_doppler_shift = 0.45f;
  mixer.set_telemetry(tel);
  mixer.render_interleaved_f32(buf.data(), kFrames);
  const auto full_m = analyze_stereo(buf);
  CHECK(full_m.all_finite);
  CHECK(full_m.peak <= 0.985f);
  CHECK(full_m.rms > 0.05f);
}

void test_fh2_engine_bank_signature_scoring() {
  const std::string kPrefix = "Media/Audio/cars/Engines/Soundbanks/LOD1/";
  const std::vector<std::string> catalog = {
      kPrefix + "4N3_2ZZ_v2_Exh.fsb",
      kPrefix + "Traffic_4N3_2ZZ_v2_Exh.fsb",
      kPrefix + "4T1_STI_Exh.fsb",
      kPrefix + "6N2_NSX_Exh.fsb",
      kPrefix + "6T0_2JZ_Exh.fsb",
      kPrefix + "6N0_VQ35_EngAmb.fsb",
      kPrefix + "6N3_ALFAGTV6_Exh.fsb",
      kPrefix + "8N2_430Scud_Exh.fsb",
      kPrefix + "8N0_S4V8_Exh.fsb",
      kPrefix + "8N1_SRT8_Exh.fsb",
      kPrefix + "8N2_GT500_Int.fsb",
      kPrefix + "8S2_LS2_EngAmb.fsb",
      kPrefix + "8T3_SR9_Exh.fsb",
      kPrefix + "10N3_E60M5_EngAmb.fsb",
      kPrefix + "10N3_ViperGTS_EngAmb.fsb",
      kPrefix + "10N1_M5_EngAmb.fsb",
      kPrefix + "12N2_F365_Exh.fsb",
      kPrefix + "12N3_DB7LB2_Int.fsb",
      kPrefix + "12N2_VanWallV12_EngAmb.fsb",
      kPrefix + "2RN3_FBRX7_EngAmb.fsb",
      kPrefix + "8N2_Corvette_Exh.fsb",
      kPrefix + "10N3_CHE_Corvette_60_slod_EngAmb.fsb",
  };
  auto best_bank = [&](std::string_view car, int cyl, char asp, bool rotary) -> std::string {
    std::string best;
    int best_score = -1000000;
    for (const auto& bank : catalog) {
      const int s = carview::score_fh2_engine_bank_candidate(bank, car, cyl, asp, rotary);
      if (s > best_score || (s == best_score && bank < best)) {
        best_score = s;
        best = bank;
      }
    }
    return best;
  };
  auto score = [&](const char* bank, const char* car, int cyl, char asp, bool rotary = false) {
    return carview::score_fh2_engine_bank_candidate(kPrefix + bank, car, cyl, asp, rotary);
  };
  const int integra_4n = score("4N3_2ZZ_v2_Exh.fsb", "ACU_IntegraR_01", 4, 'N');
  const int integra_12n = score("12N2_VanWallV12_EngAmb.fsb", "ACU_IntegraR_01", 4, 'N');
  const int integra_traffic = score("Traffic_4N3_2ZZ_v2_Exh.fsb", "ACU_IntegraR_01", 4, 'N');
  CHECK(integra_4n > integra_12n + 500);
  CHECK(integra_4n >= integra_traffic + 400);
  CHECK(best_bank("ACU_IntegraR_01", 4, 'N', false) == kPrefix + "4N3_2ZZ_v2_Exh.fsb");
  const int f40_8t = score("8T3_SR9_Exh.fsb", "FER_F40_87", 8, 'T');
  const int f40_8n = score("8N2_430Scud_Exh.fsb", "FER_F40_87", 8, 'T');
  const int f40_12n = score("12N2_VanWallV12_EngAmb.fsb", "FER_F40_87", 8, 'T');
  CHECK(f40_8t > f40_8n);
  CHECK(f40_8n > f40_12n);
  CHECK(best_bank("FER_F40_87", 8, 'T', false) == kPrefix + "8T3_SR9_Exh.fsb");
  const int huracan_10n = score("10N3_ViperGTS_EngAmb.fsb", "LAM_Huracan_14", 10, 'N');
  const int huracan_12n = score("12N2_VanWallV12_EngAmb.fsb", "LAM_Huracan_14", 10, 'N');
  CHECK(huracan_10n > huracan_12n + 500);
  CHECK(best_bank("LAM_Huracan_14", 10, 'N', false).find("/10N") != std::string::npos);
  const int m5_e60 = score("10N3_E60M5_EngAmb.fsb", "BMW_E60M5", 10, 'N');
  const int m5_viper = score("10N3_ViperGTS_EngAmb.fsb", "BMW_E60M5", 10, 'N');
  CHECK(m5_e60 > m5_viper);
  CHECK(best_bank("CHE_Corvette_60_slod", 8, 'N', false) == kPrefix + "8N2_Corvette_Exh.fsb");
  CHECK(best_bank("BMW_E60M5", 10, 'N', false) == kPrefix + "10N3_E60M5_EngAmb.fsb");
  const int enzo_match = score("12N2_Enzo_Exh.fsb", "FER_Enzo_02", 12, 'N');
  const int enzo_vanwall = score("12N2_VanWallV12_EngAmb.fsb", "FER_Enzo_02", 12, 'N');
  const int enzo_db7 = score("12N3_DB7LB2_Int.fsb", "FER_Enzo_02", 12, 'N');
  CHECK(enzo_match > enzo_vanwall && enzo_match > enzo_db7);
  CHECK(carview::score_fh2_engine_bank_candidate(kPrefix + "12N2_F365_Exh.fsb", "FER_Enzo_02", 12, 'N', false) >
        enzo_db7);
  const int rx7_rotary = score("2RN3_FBRX7_EngAmb.fsb", "MAZ_RX7_97", 2, 'N', true);
  const int rx7_4n = score("4N3_2ZZ_v2_Exh.fsb", "MAZ_RX7_97", 2, 'N', true);
  CHECK(rx7_rotary > rx7_4n + 800);
  CHECK(best_bank("MAZ_RX7_97", 2, 'N', true) == kPrefix + "2RN3_FBRX7_EngAmb.fsb");
  CHECK(best_bank("FOR_GT_05", 8, 'S', false) == kPrefix + "8S2_LS2_EngAmb.fsb");
  const int s_engamb = score("8N2_Test_EngAmb.fsb", "GEN_Car_01", 8, 'N');
  const int s_exh = score("8N2_Test_Exh.fsb", "GEN_Car_01", 8, 'N');
  const int s_int = score("8N2_Test_Int.fsb", "GEN_Car_01", 8, 'N');
  const int s_traffic = score("Traffic_8N2_Test_EngAmb.fsb", "GEN_Car_01", 8, 'N');
  CHECK(s_engamb > s_exh);
  CHECK(s_exh > s_int);
  CHECK(s_int > s_traffic);
}

void test_retail_bed_settings() {
  const auto root = std::filesystem::temp_directory_path() / "shift_retail_bed_settings";
  const auto bank = root / "media/audio/tracks/Anthem/AMB_Festival.fsb";
  std::filesystem::create_directories(bank.parent_path());
  std::ofstream(bank).put('0');
  CHECK(audio::find_track_audio_bank(root, "Anthem", "AMB_Festival.fsb") == bank);
  CHECK(audio::find_track_audio_bank(root, "Anthem", "missing.fsb").empty());
  std::ofstream(root / "media/audio/AudioEngineConfig.xml")
      << R"xml(<AudioEngineConfig gameOpponentEngine="0.30" gameTire="0.20" gameCarWind="0.90"/>)xml";
  using audio::Bus;
  audio::RetailMixLevels mix;
  mix.load(root);
  CHECK(mix.scale(Bus::kEngine, "FreeRoam") == 1.0f && mix.scale(Bus::kOtherCars) == 0.30f);
  CHECK(mix.scale(Bus::kTyres) == 0.20f && mix.scale(Bus::kWind) == 0.90f);
  CHECK(mix.scale(Bus::kAmbience, "FreeRoam") == 1.0f && mix.countdown[int(Bus::kTyres)] == 1.0f);
  mix.driving_bed_gain = 1.4f;
  float stereo[] = {1.0f, 1.0f};
  CHECK(std::abs(audio::apply_radio_duck(stereo, 1, 1.0f, true, {}, 100) - 0.93f) < 1e-5f);
  CHECK(std::abs(audio::apply_radio_duck(stereo, 1, 0.30f, false, {}, 100) - 0.314f) < 1e-5f);
  audio::AudioEngine engine(48000);
  CHECK(engine.load_snapshot_matrix_xml(R"xml(<AudioMixerSnapshots>
    <FreeRoam group="Gameplay"><GameMusic active="1" destvolume="1.0"/><FocusCar active="1" destvolume="0.35"/><AmbientStatic active="1" destvolume="1.0"/></FreeRoam>
    <UIExterior group="Gameplay"><GameMusic active="1" destvolume="0.22"/><FocusCar active="1" destvolume="0.175"/><AmbientStatic active="1" destvolume="0.5"/></UIExterior>
    <UIInterior group="Gameplay"><GameMusic active="1" destvolume="0.40"/><FocusCar active="1" destvolume="0"/><AmbientStatic active="1" destvolume="1.0"/></UIInterior>
    <Race group="Gameplay"><GameMusic active="1" destvolume="1.0"/><FocusCar active="1" destvolume="0.35"/><AmbientStatic active="1" destvolume="1.0"/></Race>
    <Loading group="Gameplay"><GameMusic active="1" destvolume="0.20"/><FocusCar active="1" destvolume="0"/><AmbientStatic active="1" destvolume="0"/></Loading>
  </AudioMixerSnapshots>)xml"));
  engine.set_master_dsp_config({.compressor_bypass = true, .saturator_bypass = true});
  engine.set_external_buses(
      [](void*, Bus bus, float* out, int frames) {
        if (bus != Bus::kMusic && bus != Bus::kAmbience) return false;
        for (int i = 0; i < frames; ++i) out[2 * i + (bus == Bus::kAmbience)] = 0.2f;
        return true;
      },
      nullptr, &mix);
  engine.set_bus_level(Bus::kMusic, 0.5f);
  engine.set_master_volume(0.5f);
  constexpr std::tuple<const char*, float, float, float> snapshots[] = {{"FreeRoam", 0.49f, 1.0f, 1.4f},
                                                                        {"UIExterior", 0.245f, 0.22f, 0.7f},
                                                                        {"UIInterior", 0.0f, 0.40f, 1.0f},
                                                                        {"Race", 0.49f, 1.0f, 1.4f},
                                                                        {"Loading", 0.0f, 0.20f, 0.0f}};
  for (float samples[4096 * 2]{}; const auto& [name, focus_gain, music_gain, ambient_gain] : snapshots) {
    engine.activate_matrix_snapshot(name);
    for (int i = 0; i < 4; ++i) engine.render_offline(samples, 4096);
    CHECK(std::abs(engine.matrix_bus_gain(Bus::kEngine) * mix.scale(Bus::kEngine, name) - focus_gain) < 1e-5f);
    CHECK(std::abs(samples[8190] - 0.05f * music_gain) < 1e-5f);
    CHECK(std::abs(samples[8191] - 0.1f * ambient_gain) < 1e-5f);
  }
  std::filesystem::remove_all(root);
}

}  // namespace

int main() {
  test_driving_states_and_limiter();
  test_mute_zeroes_output();
  test_music_resampling_and_vo_ducking();
  test_multithread_lock_free_stress();
  test_engine_sample_bank_rpm_and_load_crossfade();
  test_engine_sample_bank_lock_free_hotswap();
  test_engine_bank_gearshift_turbo_and_tyre_samples();
  test_render_wav_capture();
  test_vfs_radio_rollover_and_frame_dt();
  test_fh2_radio_lst_parsing();
  test_fh2_offroad_gravel_and_traffic_doppler();
  test_fh2_engine_bank_signature_scoring();
  test_retail_bed_settings();

  if (g_failures == 0) {
    std::printf("multi_game_audio_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "multi_game_audio_tests: %d FAILURE(S)\n", g_failures);
  return 1;
}
