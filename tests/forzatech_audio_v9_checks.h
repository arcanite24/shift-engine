// Audio ABI v9 (shift_audio_radio_select_track), FM3 surfaceTypes.xml HF gravel/barrier
// routing, and FM3 world-scoped stereo ambience bed parity + negative-control tests.
#pragma once

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "audio/audio_engine.h"
#include "audio/event_configs.h"
#include "audio/fh1_bank_catalog.h"
#include "audio/multi_title_audio.h"
#include "forzatech_audio_pass_b_checks.h"
#include "forzatech_audio_pass_e_checks.h"
#include "shift/forzatech_audio_api.h"

namespace forzatech_audio_v9_tests {

using CheckFn = void (*)(bool, const char*);

inline double compute_lr_corr(const std::vector<float>& stereo) {
  double sl = 0.0, sr = 0.0, slr = 0.0;
  for (size_t i = 0; i + 1u < stereo.size(); i += 2u) {
    const double l = stereo[i], r = stereo[i + 1u];
    sl += l * l;
    sr += r * r;
    slr += l * r;
  }
  const double d = std::sqrt(sl * sr);
  return d > 1e-12 ? (slr / d) : 0.0;
}

inline double compute_band_rms(const std::vector<float>& stereo, int f_lo_hz, int f_hi_hz) {
  const size_t n = std::min<size_t>(512u, stereo.size() / 2u);
  if (n < 64u) return 0.0;
  const size_t off = (stereo.size() / 2u) - n;
  const int k_lo = std::max(1, int(std::floor(double(f_lo_hz) * double(n) / 48000.0)));
  const int k_hi = std::min(int(n / 2u - 1u), int(std::ceil(double(f_hi_hz) * double(n) / 48000.0)));
  double power = 0.0;
  for (int k = k_lo; k <= k_hi; ++k) {
    double re = 0.0, im = 0.0;
    for (size_t i = 0; i < n; ++i) {
      const double w = 0.5 - 0.5 * std::cos(6.283185307179586 * double(i) / double(n));
      const double x = 0.5 * (double(stereo[2u * (off + i)]) + double(stereo[2u * (off + i) + 1u])) * w;
      const double a = 6.283185307179586 * double(k) * double(i) / double(n);
      re += x * std::cos(a);
      im -= x * std::sin(a);
    }
    power += (re * re + im * im) / (double(n) * double(n) * 0.25);
  }
  return std::sqrt(power);
}

inline audio::PcmSample make_test_tone(double hz, size_t frames, int rate, float amp) {
  audio::PcmSample s{};
  s.rate = rate;
  s.data.resize(frames);
  for (size_t i = 0; i < frames; ++i) {
    s.data[i] = amp * float(std::sin(6.283185307179586 * hz * double(i) / double(rate)));
  }
  return s;
}

inline void test_v9_radio_select_track(CheckFn check) {
  static_assert(SHIFT_FORZATECH_AUDIO_ABI_VERSION >= 9u, "Audio ABI must be >= v9");
  ShiftAudioContext* bad_ctx = nullptr;
  char err[128] = {};
  check(shift_audio_create(8u, &bad_ctx, err, sizeof(err)) != 0 && bad_ctx == nullptr,
        "NC: shift_audio_create rejects stale ABI v8");
  check(shift_audio_radio_select_track(nullptr, 0, "trk_a", 0, 0u, 0u) < 0,
        "NC: shift_audio_radio_select_track rejects null ctx");

  ShiftAudioContext* ctx = nullptr;
  check(shift_audio_create(SHIFT_FORZATECH_AUDIO_ABI_VERSION, &ctx, err, sizeof(err)) == 0 && ctx != nullptr,
        "shift_audio_create succeeds for ABI v9");
  check(shift_audio_radio_select_track(ctx, 0, "trk_a", 0, 0u, 0u) < 0,
        "NC: shift_audio_radio_select_track returns <0 before mount");
  shift_audio_destroy(ctx);

  audio::RadioData rd{};
  for (int i = 0; i < 5; ++i) {
    audio::RadioClip c{};
    c.sample = uint32_t(i);
    c.length = 200.0;
    rd.music.push_back(c);
  }
  audio::RadioStation pulse{};
  pulse.name = "Radio1";
  pulse.tracks = {
      {"trk_alpha", "Alpha", "ArtA", 0}, {"trk_beta", "Beta", "ArtB", 1}, {"trk_gamma", "Gamma", "ArtC", 2}};
  audio::RadioStation bass{};
  bass.name = "Radio2";
  bass.tracks = {{"bass_one", "One", "DJ1", 3}, {"bass_two", "Two", "DJ2", 4}};
  audio::RadioStation off{};
  off.name = "Radio4_Silent";
  off.off = true;
  rd.stations = {pulse, bass, off};
  rd.cycle = {0, 1, 2};

  audio::Radio radio(rd, 0x52414449u, false);
  radio.advance(10.0, true);
  double track_off = -1.0;
  check(radio.select_track(0, "TRK_BETA", -1, 45.0, false), "Radio::select_track matches case-insensitive key");
  const audio::RadioEvent* ev = radio.schedule(0)->track_at(radio.clock(), &track_off);
  check(radio.selected() == 0 && ev && ev->track == 1 && std::fabs(track_off - 45.0) < 0.05,
        "Radio::select_track locks exact track & seeks to 45s");

  check(radio.select_track(0, "media/audio/radio/TRK_GAMMA.mp3", -1, 12.5, false),
        "Radio::select_track strips path & extension stem");
  ev = radio.schedule(0)->track_at(radio.clock(), &track_off);
  check(ev && ev->track == 2 && std::fabs(track_off - 12.5) < 0.05,
        "Radio::select_track locks stem-matched track at 12.5s");

  check(radio.select_track(1, "", 1, 30.0, false), "Radio::select_track falls back to track_index");
  ev = radio.schedule(1)->track_at(radio.clock(), &track_off);
  check(radio.selected() == 1 && ev && ev->track == 1 && std::fabs(track_off - 30.0) < 0.05,
        "Radio::select_track switches station and locks track_index=1 at 30s");

  check(radio.select_track(2, "", -1, 0.0, false) && !radio.on(), "Radio::select_track selects off station cleanly");
  check(!radio.select_track(99, "trk_alpha", 0, 0.0, false), "NC: Radio::select_track rejects out-of-range station");
  check(!radio.select_track(0, "nonexistent_track_xyz", -1, 0.0, false),
        "NC: Radio::select_track rejects unknown track_key when track_index < 0");
  check(!radio.select_track(0, "", 99, 0.0, false), "NC: Radio::select_track rejects out-of-range track_index");

  audio::MultiTitleMusicDirector dir;
  std::vector<float> pcm(48000u * 4u, 0.25f);
  check(dir.load_pcm_track({"fm3_track_0", "IntroSong", "Art", "FM3", "media/audio/music/song_a.xma", true}, pcm, 2,
                           48000) &&
            dir.load_pcm_track({"fm3_track_1", "RaceSong", "Art", "FM3", "media/audio/music/song_b.xma", true}, pcm, 2,
                               48000),
        "MultiTitleMusicDirector loads 2 PCM tracks");
  check(dir.select_track_at("SONG_B", -1, 500u) && dir.current_track_index() == 1 &&
            std::fabs(dir.play_cursor_seconds() - 0.5) < 0.02,
        "MultiTitleMusicDirector::select_track_at matches .xma stem and seeks to 500ms");
  check(!dir.select_track_at("nonexistent_xma", -1, 0u),
        "NC: MultiTitleMusicDirector::select_track_at rejects invalid track_key");
}

inline void test_v9_fm3_surface_types_hf_and_collisions(CheckFn check) {
  static constexpr const char* kFm3TiresXml =
      "<TireTable>"
      "<SurfaceMap PhysicsSurface=\"Asphalt\" Lod1EventGroup=\"Asphalt\" Lod2EventGroup=\"HardSurface\"/>"
      "<SurfaceMap PhysicsSurface=\"Grass\" Lod1EventGroup=\"Grass\" Lod2EventGroup=\"SoftSurface\"/>"
      "<SurfaceMap PhysicsSurface=\"RumbleStrip\" Lod1EventGroup=\"RumbleStrip\" Lod2EventGroup=\"HardSurface\"/>"
      "<SurfaceMap PhysicsSurface=\"Gravel\" Lod1EventGroup=\"Gravel\" Lod2EventGroup=\"SoftSurface\"/>"
      "</TireTable>";
  static constexpr const char* kFm3SurfaceTypesXml =
      "<SurfaceTypes><Asphalt/><Dirt/><Grass/><GuardRail/><ConcreteBarrier/><TireWall/><RumbleStrip/>"
      "<S7/><S8/><S9/><Brick/><S11/><S12/><S13/><WireFence/><Wood/><S16/><S17/><S18/><S19/>"
      "<S20/><S21/><S22/><Gravel/><Sand/></SurfaceTypes>";

  audio::TiresConfig fm3_cfg;
  check(fm3_cfg.parse_tires(kFm3TiresXml) && fm3_cfg.apply_physics_surface_types_xml(kFm3SurfaceTypesXml) &&
            fm3_cfg.surface_index_from_physics_xml,
        "FM3 TiresConfig binds 0-based surfaceTypes.xml indices");
  const auto* gvl = fm3_cfg.find_surface_by_index(23);
  const auto* grs = fm3_cfg.find_surface_by_index(2);
  const auto* rbl = fm3_cfg.find_surface_by_index(6);
  check(gvl && gvl->physics_surface == "Gravel" && grs && grs->physics_surface == "Grass" && rbl &&
            rbl->physics_surface == "RumbleStrip",
        "FM3 TiresConfig maps index 23->Gravel, 2->Grass, 6->RumbleStrip");
  check(fm3_cfg.physics_surface_name_by_index(4) == "ConcreteBarrier" &&
            fm3_cfg.physics_surface_name_by_index(3) == "GuardRail" &&
            fm3_cfg.physics_surface_name_by_index(999).empty(),
        "FM3 TiresConfig resolves non-tire barrier surfaces 4=ConcreteBarrier, 3=GuardRail (+NC)");

  audio::SfxEngine sfx(48000);
  sfx.set_tires_config(fm3_cfg);
  check(sfx.map_surface_group("Gravel") == 1u && sfx.map_surface_group("Grass") == 2u &&
            sfx.map_surface_group("RumbleStrip") == 4u && sfx.map_surface_group("Asphalt") == 0u,
        "FM3 SfxEngine::map_surface_group routes Gravel=1, Grass=2, RumbleStrip=4, Asphalt=0");

  sfx.set_sample(audio::SfxSoundId::kTireRollOnRoad, make_test_tone(250.0, 4800, 48000, 0.35f));
  sfx.set_sample(audio::SfxSoundId::kTireSkidOnRoad, make_test_tone(300.0, 4800, 48000, 0.35f));
  sfx.set_sample(audio::SfxSoundId::kTireRollOffRoad, make_test_tone(9000.0, 4800, 48000, 0.40f));
  sfx.set_sample(audio::SfxSoundId::kTireSkidOffRoad, make_test_tone(9500.0, 4800, 48000, 0.40f));

  auto render_surf = [&](int16_t surf_idx) {
    audio::VehicleAudioState vs{};
    vs.speed_mph = 45.0f;
    for (int w = 0; w < 4; ++w) {
      auto& wh = vs.wheels[size_t(w)];
      wh.slip_combined = 0.9f;
      wh.wheel_rpm = 700.0f;
      wh.load = 1.0f;
      wh.surface_group = 0u;
      wh.surface_index = surf_idx;
    }
    std::vector<float> buf(4800u * 2u, 0.0f);
    float* buses[audio::kBuses]{};
    buses[int(audio::Bus::kTyres)] = buf.data();
    sfx.render(vs, buses, 4800);
    std::fill(buf.begin(), buf.end(), 0.0f);
    sfx.render(vs, buses, 4800);
    return compute_band_rms(buf, 7000, 12000);
  };
  const double hf_gravel = render_surf(23);
  const double hf_asphalt = render_surf(0);
  check(hf_gravel > 0.05 && hf_asphalt < hf_gravel * 0.1,
        "FM3 surface_group=0 + surface_index=23 (Gravel) renders 8-12kHz HF layer while idx=0 (Asphalt) NC stays low");

  audio::TiresConfig fh1_cfg;
  static constexpr const char* kFh1TiresXml =
      "<TireTable><SurfaceMap PhysicsSurface=\"Dirt\" Lod1EventGroup=\"OffRoad\" SurfaceIndex=\"10\"/></TireTable>";
  check(fh1_cfg.parse_tires(kFh1TiresXml) && fh1_cfg.apply_physics_surface_types_xml(kFm3SurfaceTypesXml) &&
            !fh1_cfg.surface_index_from_physics_xml && fh1_cfg.surfaces[0].surface_index == 10,
        "NC: FH1 explicit SurfaceIndex attributes are never overwritten by surfaceTypes.xml");
}

inline void test_v9_fm3_world_scoped_ambience_and_stereo_bed(CheckFn check) {
  namespace fs = std::filesystem;
  const fs::path tmp = fs::temp_directory_path() / "shift_audio_v9_amb_scope_test";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp / "media" / "audio" / "tracks" / "AmalfiGP", ec);
  fs::create_directories(tmp / "media" / "audio" / "tracks" / "CrownJewel", ec);
  { std::ofstream(tmp / "media" / "audio" / "tracks" / "AmalfiGP" / "AmalfiGP.fev") << "FEV1"; }
  { std::ofstream(tmp / "media" / "audio" / "tracks" / "CrownJewel" / "CrownJewel.fev") << "FEV1"; }
  const auto cj_fevs = audio::collect_ambience_fev_paths(tmp, "CrownJewel");
  const auto am_fevs = audio::collect_ambience_fev_paths(tmp, "AmalfiGP");
  check(cj_fevs.size() == 1u && cj_fevs[0].filename() == "CrownJewel.fev",
        "FM3 world_key=CrownJewel loads ONLY CrownJewel.fev (never hijacked by AmalfiGP.fev)");
  check(am_fevs.size() == 1u && am_fevs[0].filename() == "AmalfiGP.fev",
        "NC: FM3 world_key=AmalfiGP loads ONLY AmalfiGP.fev");
  fs::remove_all(tmp, ec);

  audio::AmbienceBedPlayer amb(48000);
  auto bed_l = make_test_tone(430.0, 22050, 22050, 0.35f);
  auto bed_r = make_test_tone(797.0, 22050, 22050, 0.35f);
  amb.set_bed_sample_stereo(audio::AmbienceBedSlot::kDefault, bed_l, bed_r);
  audio::AcousticsSample ac{};
  std::vector<float> out(9600u * 2u, 0.0f);
  amb.render(ac, 10.0f, out.data(), 9600);
  const double st_corr = std::fabs(compute_lr_corr(out));
  amb.set_bed_sample(audio::AmbienceBedSlot::kDefault, bed_l);
  std::fill(out.begin(), out.end(), 0.0f);
  amb.render(ac, 10.0f, out.data(), 9600);
  const double mono_corr = compute_lr_corr(out);
  check(st_corr < 0.15 && mono_corr > 0.99,
        "AmbienceBedPlayer true-stereo bed decorrelates L/R (<0.15) vs mono NC (>0.99)");
  check(audio::classify_ambience_bed_slot_index("crownjewel/trackambient/track3d/crwd_lrg_1") == -1 &&
            audio::classify_ambience_bed_slot_index("crownjewel/trackambient/track2d/w2d_prerace") == 5,
        "3D CRWD_LRG_1 does not steal slot 5 from 2D stereo W2D_PreRace");

  audio::WorldAcousticsData wa;
  audio::AmbientEmitter3D grandstand{};
  grandstand.object_name = "CRWD_LRG_1_i";
  grandstand.event_name = "CRWD_LRG_1";
  grandstand.pos1 = {-25.0f, 0.0f, 15.0f};
  grandstand.pos2 = {25.0f, 0.0f, 15.0f};
  grandstand.max_distance = 220.0f;
  wa.add_emitter(grandstand);
  const auto ac_line = wa.evaluate(0.0f, 0.0f, 0.0f, 0.0f);
  check(ac_line.active_emitters[0].active &&
            std::fabs(ac_line.active_emitters[0].pan2 - ac_line.active_emitters[0].pan) > 1.2f,
        "Grandstand line emitter spans opposite L/R endpoint pans (pan1..pan2)");

  audio::WorldAcousticsData wa_pt;
  audio::AmbientEmitter3D pt = grandstand;
  pt.pos2 = pt.pos1;
  wa_pt.add_emitter(pt);
  const auto ac_pt = wa_pt.evaluate(0.0f, 0.0f, 0.0f, 0.0f);
  check(ac_pt.active_emitters[0].active &&
            std::fabs(ac_pt.active_emitters[0].pan2 - ac_pt.active_emitters[0].pan) < 1e-4f,
        "NC: point emitter keeps pan1 == pan2");
}

inline void test_v9_fh2_ambience_parity_and_controls(CheckFn check) {
  check(audio::classify_ambience_bed_slot_index("hz2_sfx_amb_fl_autoshow_tone") == -1 &&
            audio::classify_ambience_bed_slot_index("hz2_sfx_amb_workshop") == -1 &&
            audio::classify_ambience_bed_slot_index("hz2_sfx_amb_paintshop") == -1,
        "NC: FH2 interior homespace tones never steal outdoor kDefault ambience slot");
  check(audio::classify_ambience_bed_slot_index("hz2_sfx_amb_ocean_quad") == -1 &&
            audio::classify_ambience_bed_slot_index("hz2_sfx_amb_rural_arid_tone") == 0 &&
            audio::classify_ambience_bed_slot_index("hz2_sfx_amb_countryside") == 0,
        "FH2 rural/countryside tone binds kDefault while generic hz2_sfx_amb_*_quad is rejected");
  check(audio::classify_ambience_bed_slot_index("amb_quad_loop") == 0,
        "FH1 non-hz2 quad ambience bed continues binding kDefault");

  auto render_amb_rms = [](float view_amb_scale) {
    audio::AudioEngine eng(48000);
    float gains[22];
    for (float& g : gains) g = 1.0f;
    eng.set_auth_category_gains(gains, 22u);
    eng.set_acoustics_sample(audio::AcousticsSample{});
    eng.set_ambience_bed_sample(audio::AmbienceBedSlot::kDefault, make_test_tone(400.0, 24000, 48000, 0.30f));
    audio::VehicleAudioState vs{};
    vs.view_ambience_scale = view_amb_scale;
    eng.set_vehicle_state(vs);
    std::vector<float> buf(9600u * 2u, 0.0f);
    for (int i = 0; i < 4; ++i) eng.render_offline(buf.data(), 9600);
    double sum_sq = 0.0;
    for (float x : buf) sum_sq += double(x) * double(x);
    return std::sqrt(sum_sq / double(buf.size()));
  };
  const double rms_unity = render_amb_rms(1.0f);
  const double rms_follow = render_amb_rms(0.60f);
  const double rms_muted = render_amb_rms(0.0f);
  const double ratio = rms_unity > 1e-6 ? (rms_follow / rms_unity) : 0.0;
  check(rms_unity > 0.01 && ratio > 0.56 && ratio < 0.64,
        "Bus::kAmbience honors _CMT AmbientVolume view_ambience_scale (0.60 Follow = -4.44 dB)");
  check(rms_muted < 1e-4, "NC: view_ambience_scale=0.0 mutes Bus::kAmbience completely");

  // 3D Track3D emitters split cleanly onto AmbientDynamic (out_dynamic_stereo), separate from AmbientStatic.
  audio::AmbienceBedPlayer amb_split(48000);
  amb_split.set_bed_sample(audio::AmbienceBedSlot::kDefault, make_test_tone(200.0, 24000, 48000, 0.25f));
  audio::AcousticsSample ac3{};
  ac3.active_emitters[0].active = true;
  ac3.active_emitters[0].id_hash = 0x12345678u;
  ac3.active_emitters[0].gain = 1.0f;
  ac3.active_emitters[0].kind = audio::AmbientEmitterKind::kCrowd;
  amb_split.set_bed_sample(audio::AmbienceBedSlot::kCrowd, make_test_tone(1500.0, 24000, 48000, 0.35f));
  std::vector<float> st_buf(4800u * 2u, 0.0f), dyn_buf(4800u * 2u, 0.0f);
  audio::AmbienceParams ap3{};
  amb_split.render(audio::RtAcousticsSample::from_sample(ac3), ap3, st_buf.data(), 4800, dyn_buf.data());
  const double st_hf = compute_band_rms(st_buf, 1200, 1800);
  const double dyn_hf = compute_band_rms(dyn_buf, 1200, 1800);
  check(dyn_hf > 0.005 && st_hf < dyn_hf * 0.1,
        "AmbienceBedPlayer splits 3D Track3D emitters strictly into AmbientDynamic buffer (not AmbientStatic)");
}

inline void run_forzatech_audio_v9_checks(CheckFn check) {
  test_v9_radio_select_track(check);
  test_v9_fm3_surface_types_hf_and_collisions(check);
  test_v9_fm3_world_scoped_ambience_and_stereo_bed(check);
  test_v9_fh2_ambience_parity_and_controls(check);
  forzatech_audio_pass_b_tests::run_forzatech_audio_pass_b_checks(check);
  forzatech_audio_pass_e_tests::run_forzatech_audio_pass_e_checks(check);
}

}  // namespace forzatech_audio_v9_tests
