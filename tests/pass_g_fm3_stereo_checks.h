// Pass G 100%-RE FM3 Stereo Width & XMA1 Unit + Negative-Control Checks.
#pragma once

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "audio/engine_player.h"
#include "audio/event_configs.h"
#include "audio/fh1_bank_catalog.h"
#include "audio/sfx_engine.h"
#include "audio/snapshots.h"
#include "audio/world_acoustics.h"
#include "audio/xma_decode.h"
#include "shift/core/io_utils.h"

namespace pass_g_fm3_checks {

using CheckFn = void (*)(bool, const char*);

struct StereoStats {
  double l_rms = 0.0;
  double r_rms = 0.0;
  double rms = 0.0;
  double lr_corr = 0.0;
};

inline StereoStats measure_stereo(const std::vector<float>& lr) {
  StereoStats s{};
  const size_t n = lr.size() / 2u;
  if (n == 0u) return s;
  double sl = 0.0, sr = 0.0, slr = 0.0;
  for (size_t i = 0; i < n; ++i) {
    const double l = double(lr[2u * i]), r = double(lr[2u * i + 1u]);
    sl += l * l, sr += r * r, slr += l * r;
  }
  s.l_rms = std::sqrt(sl / double(n)), s.r_rms = std::sqrt(sr / double(n));
  s.rms = std::sqrt(0.5 * (sl + sr) / double(n));
  s.lr_corr = (sl > 1e-18 && sr > 1e-18) ? (slr / std::sqrt(sl * sr)) : 0.0;
  return s;
}

inline audio::PcmSample make_sine(double hz, size_t n, int rate, float amp = 0.4f) {
  audio::PcmSample s{};
  s.rate = rate;
  s.data.resize(n);
  for (size_t i = 0; i < n; ++i) {
    s.data[i] = amp * float(std::sin(6.283185307179586 * hz * double(i) / double(rate)));
  }
  return s;
}

inline void test_g1_xma1_extradata_and_64frame_flush(CheckFn check) {
  // Synthesize minimal RIFF/WAVE 0x0165 (XMAWAVEFORMAT: 12B hdr + 1x20B stream = 32B fmt chunk).
  std::vector<uint8_t> wav(64, 0u);
  auto put4 = [&](size_t off, const char* s) {
    for (size_t i = 0; i < 4; ++i) wav[off + i] = uint8_t(s[i]);
  };
  auto put16 = [&](size_t off, uint16_t v) { wav[off] = uint8_t(v & 0xFFu), wav[off + 1] = uint8_t((v >> 8) & 0xFFu); };
  auto put32 = [&](size_t off, uint32_t v) {
    for (size_t i = 0; i < 4; ++i) wav[off + i] = uint8_t((v >> (8u * i)) & 0xFFu);
  };
  put4(0, "RIFF"), put32(4, 56u), put4(8, "WAVE"), put4(12, "fmt "), put32(16, 32u);
  put16(20, 0x0165u), put16(22, 16u), put16(28, 1u), put32(36, 48000u);
  wav[32 + 17] = 2u;  // stream[0].channels = 2
  put4(52, "data"), put32(56, 4u);

  audio::RiffXmaInfo info{};
  check(audio::parse_riff_xma_header(wav, info, nullptr) && info.format_tag == 0x0165u && info.channels == 2 &&
            info.sample_rate == 48000 && info.xma1_extradata.size() == 28u && info.xma1_extradata[4] == 1u &&
            info.xma1_extradata[8 + 17] == 2u,
        "Pass G1: 0x0165 XMA1 RIFF header extracts exact 28-byte XMAWAVEFORMAT extradata");

  // Negative control: truncated 0x0165 fmt chunk (< 32B) fails cleanly.
  put32(16, 20u);
  audio::RiffXmaInfo bad{};
  check(!audio::parse_riff_xma_header(wav, bad, nullptr), "Pass G1 NC: truncated 0x0165 fmt chunk is rejected");

  // Verify CMake registers ff_xma1_decoder and patches FFmpeg 4.4 64-frame quiet-packet overflow.
  std::string ff_cmake;
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  check(shift::core::read_text_file(root / "cmake/FFmpegXma2.cmake", ff_cmake) &&
            ff_cmake.find("&ff_xma1_decoder,") != std::string::npos &&
            ff_cmake.find("s->offset[s->current_stream] >= 64") != std::string::npos,
        "Pass G1: FFmpegXma2.cmake registers ff_xma1_decoder and flushes >=64-frame XMA packets");

  // Optional mounted-disc verification: Logistics_Cosmonaut_Intro.xma decodes full 9.6s (~462k frames, not 272k).
  const std::filesystem::path fm3_intro(
      "C:/Users/neri/code/cobalt-shift/.local/game/disc/media/audio/Music/Logistics_Cosmonaut_Intro.xma");
  std::error_code ec;
  if (std::filesystem::exists(fm3_intro, ec)) {
    std::vector<float> pcm;
    int ch = 0, rate = 0;
    const bool ok = audio::decode_loose_xma_file(fm3_intro, pcm, ch, rate, nullptr);
    const auto st = measure_stereo(pcm);
    check(ok && ch == 2 && rate == 48000 && (pcm.size() / 2u) >= 460000u && st.lr_corr < 0.0,
          "Pass G1 (mounted FM3): Logistics_Cosmonaut_Intro.xma decodes full >=460k wide-stereo frames");
  }
}

inline void test_g2_reverb_entries_and_circuit_wet_return(CheckFn check) {
  const std::string fm3_rev_xml = R"(<?xml version="1.0"?>
<TrackReverb>
  <ReverbTemplates>
    <Template Name="0_RaceTrackOpen" DecayTimeSec="0.9" RoomLevelmB="-800" ReverbLevelmB="-500"
              NearDist="10" FarDist="60" NearDry="1.0" NearWet="0.30" FarDry="0.8" FarWet="0.80"/>
    <Template Name="1_TrackBarrier" DecayTimeSec="1.2" RoomLevelmB="-800" ReverbLevelmB="100"
              NearDist="10" FarDist="60" NearDry="1.0" NearWet="0.30" FarDry="0.8" FarWet="0.80"/>
    <Template Name="2_TrackGrandstandSide" DecayTimeSec="1.6" RoomLevelmB="-800" ReverbLevelmB="500"
              NearDist="10" FarDist="60" NearDry="1.0" NearWet="0.30" FarDry="0.8" FarWet="0.80"/>
  </ReverbTemplates>
  <ReverbEntries>
    <ReverbEntry Index="2" Distance="0.057"/>
    <ReverbEntry Index="0" Distance="0.210"/>
  </ReverbEntries>
</TrackReverb>)";
  const std::string fh_rev_xml = R"(<?xml version="1.0"?>
<TrackReverb>
  <ReverbTemplates>
    <Template Name="0_TrackOpen" DecayTimeSec="1.0" RoomLevelmB="-800" ReverbLevelmB="1500"
              NearDist="10" FarDist="60" NearDry="1.0" NearWet="0.0" FarDry="0.8" FarWet="0.80"/>
  </ReverbTemplates>
</TrackReverb>)";
  std::error_code ec;
  const auto tmp = std::filesystem::temp_directory_path(ec) / "shift_pass_g2_reverb_test";
  std::filesystem::remove_all(tmp, ec);
  const auto fm3_dir = tmp / "media" / "audio" / "tracks" / "TestCircuit" / "Ribbon_00";
  const auto fh_dir = tmp / "media" / "tracks" / "TestOpenWorld";
  std::filesystem::create_directories(fm3_dir, ec);
  std::filesystem::create_directories(fh_dir, ec);
  {
    std::ofstream f1(fm3_dir / "testcircuitribbon_00reverb.xml", std::ios::binary);
    f1 << fm3_rev_xml;
    std::ofstream f2(fh_dir / "TestOpenWorld_reverb.xml", std::ios::binary);
    f2 << fh_rev_xml;
  }

  audio::WorldAcousticsData ac_fm3;
  check(ac_fm3.load_configs(tmp, nullptr, "TestCircuit", "Ribbon_00") && ac_fm3.reverb_templates().size() == 3u &&
            ac_fm3.default_reverb_index() == 2,
        "Pass G2: WorldAcousticsData::load_configs parses <ReverbEntries> start index 2");
  const auto sample = ac_fm3.evaluate(0.0f, 0.0f, 0.0f);
  check(
      sample.reverb_template_idx == 2 && sample.reverb.name == "2_TrackGrandstandSide" && sample.reverb.circuit_reverb,
      "Pass G2: evaluate starts at <ReverbEntries> template 2_TrackGrandstandSide with circuit_reverb=true");

  // Negative control: FH1/FH2 reverb XML without <ReverbEntries> keeps default_idx=0 and circuit_reverb=false.
  audio::WorldAcousticsData ac_fh;
  check(ac_fh.load_configs(tmp, nullptr, "TestOpenWorld") && ac_fh.default_reverb_index() == 0,
        "Pass G2 NC: FH1/FH2 reverb XML without <ReverbEntries> keeps default_reverb_index=0");
  const auto fh_sample = ac_fh.evaluate(0.0f, 0.0f, 0.0f);
  check(fh_sample.reverb_template_idx == 0 && !fh_sample.reverb.circuit_reverb,
        "Pass G2 NC: FH1/FH2 reverb keeps circuit_reverb=false");
  std::filesystem::remove_all(tmp, ec);

  // Verify EnvironmentalReverb stereo wet lift on mid-band & I3DL2 RoomHF high-shelf when circuit_reverb=true.
  const auto tone250 = make_sine(250.0, 24000, 48000, 0.25f);
  const auto tone8k = make_sine(8000.0, 24000, 48000, 0.25f);
  std::vector<float> in250(24000 * 2u, 0.0f), in8k(24000 * 2u, 0.0f);
  for (size_t i = 0; i < 24000u; ++i) {
    in250[2u * i] = in250[2u * i + 1u] = tone250.data[i];
    in8k[2u * i] = in8k[2u * i + 1u] = tone8k.data[i];
  }
  auto run_rev = [](const audio::ReverbTemplate& tmpl, const std::vector<float>& in) {
    audio::EnvironmentalReverb rev;
    rev.prepare(48000);
    rev.set_parameters(tmpl);
    std::vector<float> out(in.size(), 0.0f);
    rev.process_wet(in.data(), out.data(), int(in.size() / 2u));
    rev.process_wet(in.data(), out.data(), int(in.size() / 2u));
    return measure_stereo(out);
  };
  auto t_circuit = sample.reverb;
  t_circuit.room_hf_level_mb = -1500.0f, t_circuit.hf_reference_hz = 6260.0f, t_circuit.decay_hf_ratio = 2.0f;
  auto t_circuit_0 = t_circuit;
  t_circuit_0.room_hf_level_mb = 0.0f;
  auto t_circuit_damped = t_circuit_0;
  t_circuit_damped.decay_hf_ratio = 0.25f;
  auto t_legacy = t_circuit;
  t_legacy.circuit_reverb = false;
  const auto c250 = run_rev(t_circuit, in250), c250_0 = run_rev(t_circuit_0, in250), o250 = run_rev(t_legacy, in250);
  const auto c8k = run_rev(t_circuit, in8k), c8k_0 = run_rev(t_circuit_0, in8k), o8k = run_rev(t_legacy, in8k);
  const auto c8k_damp = run_rev(t_circuit_damped, in8k);
  const double mid_loss_db = 20.0 * std::log10((c250_0.rms + 1e-9) / (c250.rms + 1e-9));
  const double hf_shelf_db = 20.0 * std::log10((c8k_0.rms + 1e-9) / (c8k.rms + 1e-9));
  const double hf_decay_damp_db = 20.0 * std::log10((c8k_0.rms + 1e-9) / (c8k_damp.rms + 1e-9));
  check(c250.rms > o250.rms * 2.0 && c250.lr_corr < 0.0,
        "Pass G2: circuit_reverb delivers >2x (+6 dB) mid-band decorrelated wet return vs legacy cap");
  check(mid_loss_db < 0.6 && hf_shelf_db >= 7.0 && hf_shelf_db <= 11.0,
        "Pass G2.2: I3DL2 RoomHF high-shelf (-15 dB @ 6260 Hz) preserves 250 Hz (<0.6 dB) & trims 8 kHz (7..11 dB)");
  check(c8k_0.rms > c250_0.rms * 0.70 && hf_decay_damp_db >= 4.0,
        "Pass G2.3: DecayHFRatio=2.0 avoids comb double-damping while DecayHFRatio=0.25 damps 8 kHz >=4 dB");
  auto t_legacy_0 = t_legacy;
  t_legacy_0.room_hf_level_mb = 0.0f;
  check(std::fabs(run_rev(t_legacy_0, in8k).rms - o8k.rms) < 0.02,
        "Pass G2.2 NC: circuit_reverb=false (FH1/FH2) bypasses RoomHF high-shelf cleanly");
}

inline void test_g3_track_wind_slot_and_simultaneous_mix(CheckFn check) {
  check(audio::classify_ambience_bed_slot_index("crownjewel/trackambient/track2d/w2d_wind") ==
                int(audio::AmbienceBedSlot::kTrackWind) &&
            audio::classify_ambience_bed_slot_index("crownjewel/trackambient/track2d/w2d_ambgen") ==
                int(audio::AmbienceBedSlot::kDefault),
        "Pass G3: W2D_WIND maps to dedicated kTrackWind without overwriting W2D_AMBGen on kDefault");

  auto run_beds = [](bool with_wind) {
    audio::AmbienceBedPlayer player(48000);
    auto mono = make_sine(210.0, 4800, 48000, 0.35f);
    player.set_bed_sample(audio::AmbienceBedSlot::kDefault, mono);
    if (with_wind) {
      auto wl = make_sine(480.0, 4800, 48000, 0.35f);
      auto wr = wl;
      for (float& x : wr.data) x = -x;
      player.set_bed_sample_stereo(audio::AmbienceBedSlot::kTrackWind, std::move(wl), std::move(wr));
    }
    audio::RtAcousticsSample ac{};
    std::vector<float> buf(9600 * 2u, 0.0f);
    player.render(ac, 10.0f, buf.data(), 9600);
    std::fill(buf.begin(), buf.end(), 0.0f);
    player.render(ac, 10.0f, buf.data(), 9600);
    return measure_stereo(buf);
  };
  const auto with_w = run_beds(true);
  const auto without_w = run_beds(false);
  check(with_w.rms > without_w.rms * 1.15 && with_w.lr_corr < 0.50,
        "Pass G3: kTrackWind stereo bed renders simultaneously with kDefault and widens ambience");
  check(without_w.lr_corr > 0.99,
        "Pass G3 NC: omitting kTrackWind (FH1/FH2) preserves kDefault mono correlation untouched");
  const std::filesystem::path fm3_disc("C:/Users/neri/code/cobalt-shift/.local/game/disc");
  std::error_code ec;
  if (std::filesystem::exists(fm3_disc / "media/audio/tracks/CrownJewel/CrownJewel.fev", ec)) {
    audio::FevProject cj;
    const bool ok = audio::load_fev(fm3_disc / "media/audio/tracks/CrownJewel/CrownJewel.fev", cj, nullptr);
    const auto* w2d = ok ? cj.find_event("CrownJewel/TrackAmbient/Track2D/W2D_WIND") : nullptr;
    check(w2d && std::fabs(w2d->speaker_level[1] - 0.40f) < 0.02f && !w2d->params.empty() &&
              w2d->params[0].velocity > 0.01f,
          "Pass G3.2 (mounted FM3): CrownJewel W2D_WIND carries 0.40 front speaker_level & Timer1 velocity");
  }
}

inline void test_g4_fm3_51_pan_and_opponent_phase_seed(CheckFn check) {
  auto run_pan = [](bool fm3_51) {
    audio::SfxEngine sfx(48000);
    sfx.set_fm3_51_pan(fm3_51);
    sfx.set_sample(audio::SfxSoundId::kOtherCarLoop, make_sine(260.0, 4800, 48000, 0.5f));
    audio::VehicleAudioState vs{};
    vs.listener_pos = {0.0f, 1.5f, 0.0f};
    vs.listener_right = {1.0f, 0.0f, 0.0f};
    vs.other_cars[0].active = true;
    vs.other_cars[0].car_id = 101u;
    vs.other_cars[0].pos = {3.5f, 1.5f, 6.0f};  // +30.2 deg right (sin >= 0.50 -> hard FR in 5.1)
    vs.other_cars[0].rpm = 2800.0f;
    std::vector<float> buf(4800 * 2u, 0.0f);
    float* buses[audio::kBuses]{};
    buses[int(audio::Bus::kOtherCars)] = buf.data();
    sfx.render(vs, buses, 4800);
    std::fill(buf.begin(), buf.end(), 0.0f);
    sfx.render(vs, buses, 4800);
    return measure_stereo(buf);
  };
  const auto st_51 = run_pan(true);
  const auto st_20 = run_pan(false);
  check(st_51.r_rms > 0.02 && st_51.l_rms < st_51.r_rms * 0.05,
        "Pass G4: fm3_51_pan projects >=30 deg flanking car cleanly onto FR with zero FL bleed");
  check(st_20.r_rms > 0.02 && st_20.l_rms > st_20.r_rms * 0.35,
        "Pass G4 NC: fm3_51_pan=false preserves exact FH1/FH2 2.0 +-90 deg stereo pan");

  // Positional EnginePlayer phase_seed decorrelates identical opponent cars while seed=0 stays bit-identical.
  audio::EngineSound es{};
  es.audio_rpm_idle = 800.0, es.audio_rpm_redline = 7000.0, es.engine_volume = 1.0;
  es.global_volume.present = true, es.global_volume.y = {1.0, 1.0, 1.0};
  audio::Group grp{};
  grp.name = "ExhaustL", grp.gain.present = true, grp.gain.y = {1.0, 1.0, 1.0};
  grp.view_level.fill(1.0), grp.pan_left.fill(1.0), grp.pan_right.fill(1.0);
  grp.loops.push_back(audio::Loop{0, 500, 3000, 8000, 1.0, 1.0, 1.0, 1.0, 0, 0});
  es.groups.push_back(grp);
  auto pcm = make_sine(180.0, 4800, 48000, 0.5f);
  auto render_ep = [&](uint32_t seed) {
    audio::EnginePlayer ep(es, {{&pcm}}, 48000, 800.0, 7000.0);
    ep.positional = true, ep.phase_seed = seed;
    ep.set({.rpm = 3000.0, .throttle = 0.5, .pos_torque = 0.5, .view = audio::View::kDefault});
    std::vector<float> out(2048 * 2u, 0.0f);
    ep.render(out.data(), 2048);
    return out;
  };
  const auto a = render_ep(101u), b = render_ep(102u), z0 = render_ep(0u), z1 = render_ep(0u);
  double diff_ab = 0.0, diff_zz = 0.0;
  for (size_t i = 0; i < a.size(); ++i) {
    diff_ab += std::fabs(double(a[i] - b[i]));
    diff_zz += std::fabs(double(z0[i] - z1[i]));
  }
  check(diff_ab > 50.0, "Pass G4: positional opponent phase_seed decorrelates identical cars");
  check(diff_zz == 0.0, "Pass G4 NC: phase_seed=0 (focus car & FH1/FH2) stays bit-identical");
}

inline void test_g5_fm3_rolloff_focus_scalar_and_321_pan3d(CheckFn check) {
  audio::MasterDspConfig fm3_cfg{}, fh1_cfg{};
  check(fm3_cfg.parse(R"(<AudioEngineConfig maxTire="2" listenerRolloffScalarFocusCar="0.45"
      listenerRolloffScalarNonFocusCar="0.45" customRolloffVolumePercentage1="0.60"
      customRolloffVolumePercentage2="0.35" customRolloffVolumePercentage3="0.25"/>)") &&
            fm3_cfg.max_tire == 2 && std::fabs(fm3_cfg.listener_rolloff_scalar_focus - 0.45f) < 1e-4f &&
            std::fabs(fm3_cfg.rolloff_vol_pct1 - 0.60f) < 1e-4f,
        "Pass G5: MasterDspConfig parses FM3 listenerRolloffScalarFocusCar=0.45 and customRolloff 0.60/0.35/0.25");
  check(fh1_cfg.parse(R"(<AudioEngineConfig maxTire="4" customRolloffVolumePercentage1="0.35"
      customRolloffVolumePercentage2="0.1" customRolloffVolumePercentage3="0.05"/>)") &&
            fh1_cfg.max_tire == 4 && std::fabs(fh1_cfg.listener_rolloff_scalar_focus - 1.0f) < 1e-4f,
        "Pass G5 NC: FH1/FH2 AudioEngineConfig keeps listenerRolloffScalarFocusCar=1.0 and maxTire=4");

  audio::RolloffConfig rc_fm3{}, rc_fh1{};
  rc_fm3.set_volume_percentages(0.60f, 0.35f, 0.25f);
  check(rc_fm3.chassis_exhaust_l.eval(30.0f) > 0.59f && rc_fh1.chassis_exhaust_l.eval(30.0f) < 0.36f,
        "Pass G5: FM3 RolloffCurve evaluates 0.60 at 30 m vs FH1 0.35 (+4.7 dB)");

  // FM3 grid opponents: no 0.52x/crowd_scale crush & no startup mute; all 4 focus tyres stay active.
  auto run_grid = [&](bool fm3_mode, float focus_scalar) {
    audio::SfxEngine sfx(48000);
    sfx.set_fm3_51_pan(fm3_mode);
    sfx.set_listener_rolloff_scalar_focus(focus_scalar);
    sfx.set_other_car_engines_owned(true);
    sfx.set_sample(audio::SfxSoundId::kOtherCarLoop, make_sine(240.0, 4800, 48000, 0.4f));
    sfx.set_sample(audio::SfxSoundId::kTireRollOnRoad, make_sine(420.0, 4800, 48000, 0.3f));
    audio::VehicleAudioState vs{};
    vs.speed_mph = 55.0f;
    vs.listener_pos = {0.0f, 1.5f, 0.0f};
    vs.listener_right = {1.0f, 0.0f, 0.0f};
    for (int w = 0; w < 4; ++w) vs.wheels[size_t(w)].load = 1.0f;
    for (int c = 0; c < 4; ++c) {
      vs.other_cars[size_t(c)].active = true;
      vs.other_cars[size_t(c)].car_id = uint32_t(200 + c);
      vs.other_cars[size_t(c)].pos = {(c & 1) ? 4.5f : -4.5f, 1.5f, 4.5f + 2.0f * float(c / 2)};
      vs.other_cars[size_t(c)].rpm = 2600.0f + 350.0f * float(c);
    }
    std::vector<float> obuf(4800 * 2u, 0.0f), tbuf(4800 * 2u, 0.0f);
    float* buses[audio::kBuses]{};
    buses[int(audio::Bus::kOtherCars)] = obuf.data();
    buses[int(audio::Bus::kTyres)] = tbuf.data();
    sfx.render(vs, buses, 4800);
    std::fill(obuf.begin(), obuf.end(), 0.0f), std::fill(tbuf.begin(), tbuf.end(), 0.0f);
    sfx.render(vs, buses, 4800);
    return std::pair{measure_stereo(obuf), measure_stereo(tbuf)};
  };
  const auto [opp_fm3, tyr_fm3] = run_grid(true, 0.45f);
  const auto [opp_fh1, tyr_fh1] = run_grid(false, 1.0f);
  check(opp_fm3.rms > 0.05 && opp_fm3.lr_corr < 0.20,
        "Pass G5: FM3 grid opponents stay audible while decoding and deliver wide stereo Side");
  check(opp_fh1.rms < 1e-4, "Pass G5 NC: FH1/FH2 owned_mode=true keeps unloaded opponents silent");
  check(tyr_fm3.rms > 0.005 && std::fabs(tyr_fm3.rms - tyr_fh1.rms) < 1e-4,
        "Pass G5: all 4 grounded player tyres remain active on FM3 (no 2-wheel mute)");

  // Pass G6: FM3 3-2-1 detached camera <Default> Pan3d=1.0 pans focus car 3D with preserved stereo power.
  audio::EngineSound es{};
  es.audio_rpm_idle = 800.0, es.audio_rpm_redline = 7000.0, es.engine_volume = 1.0;
  es.global_volume.present = true, es.global_volume.y = {1.0, 1.0, 1.0};
  audio::Group grp{};
  grp.name = "ExhaustL", grp.gain.present = true, grp.gain.y = {1.0, 1.0, 1.0};
  grp.view_level.fill(1.0), grp.pan_left.fill(0.7), grp.pan_right.fill(0.7);
  grp.has_pan_51.fill(true);
  grp.pan_51[size_t(audio::View::kFollow)] = {0.7, 0.7, 0.6, 0.3, 0.3};
  grp.pan_51[size_t(audio::View::kDefault)] = {0.5, 0.0, 0.5, 1.0, 0.0};
  grp.pan_3d[size_t(audio::View::kFollow)] = 0.0;
  grp.pan_3d[size_t(audio::View::kDefault)] = 1.0;
  grp.chassis.present = true, grp.chassis.pos = {0.0, -0.2, -2.25};
  grp.loops.push_back(audio::Loop{0, 500, 3000, 8000, 1.0, 1.0, 1.0, 1.0, 0, 0});
  es.groups.push_back(grp);
  auto pcm = make_sine(190.0, 4800, 48000, 0.4f);
  auto run_focus = [&](audio::View vw, bool use_pan, double pan_x) {
    audio::EnginePlayer ep(es, {{&pcm}}, 48000, 800.0, 7000.0);
    audio::EnginePlayer::Update u{.rpm = 3000.0, .throttle = 0.8, .pos_torque = 0.8, .view = vw};
    u.has_listener_local = use_pan, u.listener_local = {-5.0, 0.5, -2.0};
    u.has_listener_pan_x = use_pan, u.listener_pan_x = pan_x;
    ep.set(u);
    std::vector<float> out(4096 * 2u, 0.0f);
    ep.render(out.data(), 4096), ep.render(out.data(), 4096);
    return measure_stereo(out);
  };
  const auto st_321 = run_focus(audio::View::kDefault, true, 1.0);
  const auto st_follow = run_focus(audio::View::kFollow, false, 0.0);
  check(st_321.r_rms > 0.05 && st_321.l_rms < st_321.r_rms * 0.05 && st_321.lr_corr < 0.15 &&
            st_321.rms > st_follow.rms * 0.65,
        "Pass G6: FM3 3-2-1 <Default> Pan3d=1.0 pans revving focus car cleanly to side with preserved energy");
  check(st_follow.lr_corr > 0.99 && std::fabs(st_follow.l_rms - st_follow.r_rms) < 1e-4,
        "Pass G6 NC: <Follow> Pan3d=0.0 keeps focus car centered and FH1/FH2 untouched");
}

inline void run_pass_g_checks(CheckFn check) {
  test_g1_xma1_extradata_and_64frame_flush(check);
  test_g2_reverb_entries_and_circuit_wet_return(check);
  test_g3_track_wind_slot_and_simultaneous_mix(check);
  test_g4_fm3_51_pan_and_opponent_phase_seed(check);
  test_g5_fm3_rolloff_focus_scalar_and_321_pan3d(check);
}

}  // namespace pass_g_fm3_checks
