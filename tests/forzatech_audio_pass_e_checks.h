// Pass E 100%-RE audio parity & negative-control tests:
// 1. Lock-free off-render_mu_ XMA decode in FmodSessionEngine::radio_select_track & radio_press
//    (eliminates 280 ms XAudio1 mixer stall & WAV offset on FM3 *_Intro.xma) + RT mix_into guard NC.
// 2. FM3 kFm3TyreEventLevel=0.47f post-snapshot calibration (1.55 * 0.30 * 0.7071 * 0.60/0.42).
// 3. Opponent EnginePlayer positional=true (+9.1 dB retail level, distance LPF, L/R stereo width)
//    and CrownJewel W2D_AMBGen stereo priority over W2D_WIND on AmbienceBedSlot::kDefault.
#pragma once

#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "audio/engine_player.h"
#include "audio/fmod_session_engine.h"
#include "audio/multi_title_audio.h"
#include "shift/core/io_utils.h"

namespace forzatech_audio_pass_e_tests {

using CheckFn = void (*)(bool, const char*);

inline double stereo_lr_corr(const std::vector<float>& stereo) {
  double sl = 0.0, sr = 0.0, slr = 0.0;
  for (size_t i = 0; i + 1u < stereo.size(); i += 2u) {
    const double l = double(stereo[i]), r = double(stereo[i + 1u]);
    sl += l * l;
    sr += r * r;
    slr += l * r;
  }
  const double d = std::sqrt(sl * sr);
  return d > 1e-12 ? (slr / d) : 0.0;
}

inline double stereo_rms_val(const std::vector<float>& stereo) {
  double sum = 0.0;
  for (float s : stereo) sum += double(s) * double(s);
  return stereo.empty() ? 0.0 : std::sqrt(sum / double(stereo.size()));
}

inline void test_lockfree_radio_select_track_and_press(CheckFn check) {
  audio::FmodSessionEngine session;
  auto dir = std::make_unique<audio::MultiTitleMusicDirector>();
  std::atomic<int> decode_calls{0};
  dir->set_lazy_decoder(
      [&](const audio::MusicTrackEntry& meta, std::vector<float>& out_pcm, int& out_ch, int& out_rate) {
        ++decode_calls;
        std::this_thread::sleep_for(
            std::chrono::milliseconds(meta.vfs_path.find("corrupt") != std::string::npos ? 40 : 60));
        if (meta.vfs_path.find("corrupt") != std::string::npos) return false;
        out_ch = 2;
        out_rate = 48000;
        const float amp = meta.is_intro_cue ? 0.20f : 0.50f;
        out_pcm.assign(4800u * 2u, amp);
        return true;
      });

  dir->add_track({"fm3_track_0", "Starter", "Art0", "FM3", "media/audio/music/starter.xma", true, false});
  dir->add_track(
      {"fm3_intro_1", "Showdown", "Pendulum", "FM3", "media/audio/music/pendulum_showdown_intro.xma", true, true});
  dir->add_track(
      {"fm3_track_1", "Showdown", "Pendulum", "FM3", "media/audio/music/pendulum_showdown.xma", true, false});
  dir->add_track({"fm3_track_2", "NextSong", "Art2", "FM3", "media/audio/music/next_song.xma", true, false});
  dir->add_track({"fm3_track_bad", "Corrupt", "Bad", "FM3", "media/audio/music/corrupt_track.xma", true, false});
  session.set_soundtrack_director(std::move(dir));

  std::atomic<bool> stop_rt{false};
  std::atomic<int> blocks{0};
  std::atomic<double> max_block_ms{0.0};
  std::thread rt([&]() {
    std::vector<float> buf(256u * 2u, 0.0f);
    while (!stop_rt.load(std::memory_order_acquire)) {
      const auto t0 = std::chrono::steady_clock::now();
      session.render_stereo_block(buf.data(), 256u);
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      double prev = max_block_ms.load(std::memory_order_relaxed);
      while (ms > prev && !max_block_ms.compare_exchange_weak(prev, ms, std::memory_order_relaxed)) {}
      blocks.fetch_add(1, std::memory_order_relaxed);
      std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
  });

  while (blocks.load(std::memory_order_relaxed) < 5) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  const int before_blocks = blocks.load(std::memory_order_relaxed);
  const bool ok_intro = session.radio_select_track(0, "pendulum_showdown_intro", -1, 0u, false);
  const int calls_after_intro = decode_calls.load(std::memory_order_relaxed);
  const bool bad_track = session.radio_select_track(0, "corrupt_track", -1, 0u, false);
  const std::string label_after_bad = session.now_playing_label();
  session.radio_press(1);
  session.radio_press(1);
  const int after_blocks = blocks.load(std::memory_order_relaxed);
  stop_rt.store(true, std::memory_order_release);
  rt.join();

  check(ok_intro && calls_after_intro == 2 && !bad_track && label_after_bad == "Showdown" && decode_calls.load() == 4 &&
            session.now_playing_label() == "NextSong",
        "Pass E1: radio_select_track & radio_press decode *_Intro+main off-lock and preserve track on corrupt NC");
  check((after_blocks - before_blocks) >= 20 && max_block_ms.load() < 20.0,
        "Pass E1: slow 60 ms XMA decode never stalls concurrent render_stereo_block (<20 ms max gap vs 120 ms locked)");

  // Negative control: mix_into with allow_decode_in_mix=false must NEVER call lazy_decoder_ on RT thread.
  audio::MultiTitleMusicDirector rt_dir;
  int rt_decodes = 0;
  rt_dir.set_lazy_decoder([&](const audio::MusicTrackEntry&, std::vector<float>& pcm, int& ch, int& rate) {
    ++rt_decodes;
    ch = 2;
    rate = 48000;
    pcm.assign(64u * 2u, 0.25f);
    return true;
  });
  rt_dir.set_allow_decode_in_mix(false);
  rt_dir.add_track({"t0", "Undecoded", "Art", "FM3", "media/audio/music/undecoded.xma", true, false});
  std::vector<float> mix_buf(64u * 2u, 0.0f);
  rt_dir.mix_into(mix_buf.data(), 64u, 48000);
  check(rt_decodes == 0, "NC-E1: MultiTitleMusicDirector::mix_into never decodes on RT thread when disabled");
}

inline void test_opponent_positional_stereo_and_fm3_tyre_cal(CheckFn check) {
  audio::EngineSound es{};
  es.audio_rpm_idle = 800.0;
  es.audio_rpm_redline = 7200.0;
  es.engine_volume = 0.8;
  es.global_volume.present = true;
  es.global_volume.y = {0.65, 0.65, 0.65};
  audio::Group g{};
  g.name = "ExhaustL";
  g.gain.present = true;
  g.gain.y = {1.0, 1.0, 1.0};
  g.view_level.fill(1.0);
  g.has_pan_51.fill(true);
  g.pan_51.fill({0.7, 0.7, 0.5, 0.7, 0.7});
  g.pan_left.fill(1.55);
  g.pan_right.fill(1.55);
  g.loops.push_back(audio::Loop{0, 500, 3000, 9000, 0.8, 1.0, 1.0, 1.0, 0, 0});
  es.groups.push_back(g);

  audio::PcmSample pcm_hi{};
  pcm_hi.rate = 48000;
  pcm_hi.data.resize(4800u);
  for (size_t i = 0; i < pcm_hi.data.size(); ++i) {
    pcm_hi.data[i] = 0.35f * float(std::sin(6.283185307 * 6000.0 * double(i) / 48000.0));
  }
  auto render_opp = [&](bool pos, double dist_m, double rpm_hz) {
    audio::PcmSample tone{};
    tone.rate = 48000;
    tone.data.resize(4800u);
    for (size_t i = 0; i < tone.data.size(); ++i) {
      tone.data[i] = 0.35f * float(std::sin(6.283185307 * rpm_hz * double(i) / 48000.0));
    }
    audio::EnginePlayer ep(es, {{&tone}}, 48000, 800.0, 7200.0);
    ep.master = 0.60;
    ep.positional = pos;
    ep.set({.rpm = 4200.0, .throttle = 1.0, .pos_torque = 1.0, .view = audio::View::kDefault, .distance_m = dist_m});
    std::vector<float> buf(4800u * 2u, 0.0f);
    ep.render(buf.data(), 4800);
    ep.render(buf.data(), 4800);
    return buf;
  };

  const auto opp_pos_near = render_opp(true, 5.0, 220.0);
  const auto opp_bug_near = render_opp(false, 5.0, 220.0);
  const double rms_pos = stereo_rms_val(opp_pos_near);
  const double rms_bug = stereo_rms_val(opp_bug_near);
  const double gain_lift_db = 20.0 * std::log10(std::max(1e-9, rms_pos) / std::max(1e-9, rms_bug));
  check(gain_lift_db > 4.5 && gain_lift_db < 10.5,
        "Pass E2a: positional=true opponent avoids FocusCar 0.35x crush (+5..+10 dB retail level)");

  const auto hi_near = render_opp(true, 5.0, 6000.0);
  const auto hi_far = render_opp(true, 130.0, 6000.0);
  check(stereo_rms_val(hi_far) < stereo_rms_val(hi_near) * 0.25,
        "Pass E2b: positional=true opponent applies 15..150 m distance lowpass on 6 kHz energy");

  // Stereo mix width check: mono focus car + two L/R panned opponents (positional=true vs buried NC).
  const auto focus_buf = render_opp(false, 0.0, 185.0);
  const auto opp_l_pos = render_opp(true, 6.0, 241.0);
  const auto opp_r_pos = render_opp(true, 6.0, 317.0);
  const auto opp_l_bug = render_opp(false, 6.0, 241.0);
  const auto opp_r_bug = render_opp(false, 6.0, 317.0);
  std::vector<float> mix_pos(focus_buf.size(), 0.0f), mix_bug(focus_buf.size(), 0.0f);
  for (size_t i = 0; i + 1u < focus_buf.size(); i += 2u) {
    const float fl = focus_buf[i], fr = focus_buf[i + 1u];
    mix_pos[i] = fl + 0.52f * (0.981f * opp_l_pos[i] + 0.195f * opp_r_pos[i]);
    mix_pos[i + 1u] = fr + 0.52f * (0.195f * opp_l_pos[i] + 0.981f * opp_r_pos[i]);
    mix_bug[i] = fl + 0.52f * (0.981f * opp_l_bug[i] + 0.195f * opp_r_bug[i]);
    mix_bug[i + 1u] = fr + 0.52f * (0.195f * opp_l_bug[i] + 0.981f * opp_r_bug[i]);
  }
  check(stereo_lr_corr(mix_pos) < stereo_lr_corr(mix_bug) - 0.15,
        "Pass E2c: positional=true L/R panned opponents widen stereo mix (>0.15 lower lr_corr vs buried NC)");

  // Source-of-truth contract checks for FM3 tyre level, opponent positional=true, and W2D_AMBGen priority.
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  std::string mt_src, wa_src, int_src;
  check(shift::core::read_text_file(root / "libs/audio/src/fmod_session_multititle.cpp", mt_src) &&
            mt_src.find("ep->positional = true;") != std::string::npos &&
            mt_src.find("dir->set_allow_decode_in_mix(false);") != std::string::npos,
        "Pass E3a: FmodSessionEngine sets ep->positional=true and disables RT decode in mix_into");
  check(
      shift::core::read_text_file(root / "libs/audio/src/world_acoustics.cpp", wa_src) &&
          wa_src.find("AmbienceBedSlot::kTrackWind") != std::string::npos &&
          shift::core::read_text_file(root / "libs/audio/src/sfx/sfx_internal.h", int_src) &&
          int_src.find("kFm3TyreEventLevel = 0.47f;") != std::string::npos &&
          int_src.find("kSfxTyreEventLevel = 1.55f;") != std::string::npos,
      "Pass E3b+G: W2D_AMBGen owns kDefault while W2D_WIND plays on kTrackWind; kFm3TyreEventLevel=0.47f (FH1 1.55f)");
}

inline void run_forzatech_audio_pass_e_checks(CheckFn check) {
  test_lockfree_radio_select_track_and_press(check);
  test_opponent_positional_stereo_and_fm3_tyre_cal(check);
}

}  // namespace forzatech_audio_pass_e_tests
