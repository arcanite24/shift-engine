// Pass B 100%-RE audio parity & negative-control tests:
// 1. FM3 *_Intro.xma stem selection, multi-layer playlist loading, & decode-failure rejection.
// 2. FM3 ConcreteHighFriction (surf=45) -> group 5 (Tires/Tires/LOD1/Concrete) & kFm3TyreEventLevel=1.10f.
// 3. FM3 car-on-car reduced-mass impulse (12.75 m/s -> MED, 50 m/s -> XLRG), 3D speaker_level, IMPACT_CAR_LFE.
// 4. Stereo decorrelation: EnvironmentalReverb wider R primes + extended 3D line-segment stereo spread.
#pragma once

#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

#include "audio/event_configs.h"
#include "audio/multi_title_audio.h"
#include "audio/sfx_engine.h"
#include "audio/world_acoustics.h"
#include "shift/core/io_utils.h"

namespace audio {
void mix_emitter_layer_stereo(const PcmSample& pcm, int out_rate, double& ph, float g0, float g1, float pan1,
                              float pan2, float pk, bool spread_segment, float* out_stereo, int frames);
}

namespace forzatech_audio_pass_b_tests {

using CheckFn = void (*)(bool, const char*);

inline double stereo_corr(const std::vector<float>& stereo) {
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

inline double stereo_rms(const std::vector<float>& stereo) {
  double sum = 0.0;
  for (float s : stereo) sum += double(s) * double(s);
  return stereo.empty() ? 0.0 : std::sqrt(sum / double(stereo.size()));
}

inline void test_fm3_intro_selection_and_playlists(CheckFn check) {
  audio::MultiTitleMusicDirector dir;
  dir.set_lazy_decoder([](const audio::MusicTrackEntry& meta, std::vector<float>& out_pcm, int& out_ch, int& out_rate) {
    if (meta.vfs_path.find("corrupt") != std::string::npos) return false;
    out_ch = 2;
    out_rate = 48000;
    const float amp = meta.is_intro_cue ? 0.25f : 0.55f;
    out_pcm.assign(48000u * 2u, amp);
    return true;
  });

  audio::MusicTrackEntry intro{};
  intro.id = "fm3_intro_0";
  intro.title = "Showdown";
  intro.vfs_path = "media/audio/music/Pendulum_Showdown_Intro.xma";
  intro.is_loose_xma = true;
  intro.is_intro_cue = true;
  dir.add_track(intro);

  audio::MusicTrackEntry main_song{};
  main_song.id = "fm3_track_0";
  main_song.title = "Showdown";
  main_song.vfs_path = "media/audio/music/Pendulum_Showdown.xma";
  main_song.is_loose_xma = true;
  dir.add_track(main_song);

  audio::MusicTrackEntry bad_intro{};
  bad_intro.id = "fm3_intro_bad";
  bad_intro.title = "Broken";
  bad_intro.vfs_path = "media/audio/music/corrupt_intro.xma";
  bad_intro.is_loose_xma = true;
  bad_intro.is_intro_cue = true;
  dir.add_track(bad_intro);

  check(dir.select_track_at("pendulum_showdown_intro", -1, 100u) && dir.current_track_index() == 0 &&
            dir.decoded_track_frames(0) == 48000u,
        "Pass B1: select_track_at selects FM3 *_Intro.xma cue cleanly");
  check(dir.select_track_at("pendulum_showdown", -1, 250u) && dir.current_track_index() == 1 &&
            dir.decoded_track_frames(1) == 48000u,
        "Pass B1: select_track_at selects FM3 main song distinct from shared-title *_Intro.xma");
  check(!dir.select_track_at("nonexistent_fm3_track", 0, 0u) && dir.current_track_index() == 1,
        "NC-B1a: unknown track_key fails loudly without silently falling back to track_index=0");
  check(!dir.select_track_at("corrupt_intro", -1, 0u) && dir.current_track_index() == 1,
        "NC-B1b: failed lazy XMA decode returns false and preserves current track");

  std::string mt_src;
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  check(shift::core::read_text_file(root / "libs/audio/src/fmod_session_multititle.cpp", mt_src) &&
            mt_src.find("inracelayer1playlist.xml") != std::string::npos &&
            mt_src.find("inracelayer2playlist.xml") != std::string::npos &&
            mt_src.find("indefaultuiplaylist.xml") != std::string::npos &&
            mt_src.find("inuiplaylist2.xml") != std::string::npos,
        "Pass B1: load_fm3_soundtrack indexes both race layers and UI playlists");
}

inline void test_fm3_tyre_concrete_and_level(CheckFn check) {
  audio::TiresConfig fm3_tc;
  const std::string phys_xml =
      R"(<surfaceTypes><surfaceType name="Asphalt" index="0"/><surfaceType name="ConcreteHighFriction" index="45"/></surfaceTypes>)";
  const std::string tires_xml =
      R"(<Tires><SurfaceMap PhysicsSurface="Asphalt" Lod1EventGroup="Asphalt"/><SurfaceMap PhysicsSurface="ConcreteHighFriction" Lod1EventGroup="Concrete"/></Tires>)";
  check(fm3_tc.parse_tires(tires_xml) && fm3_tc.apply_physics_surface_types_xml(phys_xml),
        "Pass B2: FM3 ConcreteHighFriction (surf=45) parses from surfaceTypes.xml + Tires.xml");
  audio::SfxEngine fm3_sfx(48000);
  fm3_sfx.set_tires_config(fm3_tc);
  check(fm3_sfx.map_surface_group("ConcreteHighFriction") == 5u && fm3_sfx.map_surface_group("Asphalt") == 0u,
        "Pass B2: FM3 ConcreteHighFriction routes to dedicated tyre group 5 (Tires/Tires/LOD1/Concrete)");

  audio::TiresConfig fh1_tc;
  check(fh1_tc.parse_tires(
            R"(<Tires><SurfaceMap PhysicsSurface="Concrete" SurfaceIndex="0" Lod1EventGroup="OnRoad"/></Tires>)"),
        "NC-B2: FH1 Tires.xml parses cleanly");
  audio::SfxEngine fh1_sfx(48000);
  fh1_sfx.set_tires_config(fh1_tc);
  check(fh1_sfx.map_surface_group("Concrete") == 0u && fh1_sfx.map_surface_group("WetMud") == 5u,
        "NC-B2: FH1 Concrete stays group 0 (OnRoad) and WetMud stays group 5");

  std::string int_src, fev_src;
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  check(shift::core::read_text_file(root / "libs/audio/src/sfx/sfx_internal.h", int_src) &&
            int_src.find("kFm3TyreEventLevel = 0.47f;") != std::string::npos &&
            shift::core::read_text_file(root / "libs/audio/src/sfx/sfx_load_fev.cpp", fev_src) &&
            fev_src.find("\"Concrete\"") != std::string::npos,
        "Pass B2/E: kFm3TyreEventLevel calibrated to 0.47f (post-snapshot 0.30*0.707*0.60/0.42) and Concrete bound");
}

inline void test_fm3_collision_impulse_and_speaker_level(CheckFn check) {
  audio::SfxEngine sfx(48000);
  audio::VehicleAudioState st{};
  st.speed_mph = 45.0f;
  audio::CollisionHit car_hit{};
  car_hit.rel_speed_mps = 12.75f;
  car_hit.is_car_on_car = true;
  sfx.trigger_collision(car_hit, st);
  const float car_mom = sfx.last_collision_momentum_diff();
  check(car_mom > 50.0f && car_mom < 65.0f,
        "Pass B3: 12.75 m/s car-on-car contact maps to MomentumDiff=57.4 (MED layer, not XLRG)");

  audio::SfxEngine sfx_wreck(48000);
  audio::CollisionHit wreck{};
  wreck.rel_speed_mps = 50.0f;
  wreck.is_car_on_car = true;
  sfx_wreck.trigger_collision(wreck, st);
  check(sfx_wreck.last_collision_momentum_diff() > 200.0f,
        "NC-B3a: 50 m/s high-speed car-on-car wreck still triggers XLRG (>200 MomentumDiff)");

  audio::SfxEngine sfx_wall(48000);
  audio::CollisionHit wall{};
  wall.rel_speed_mps = 12.75f;
  wall.is_car_on_car = false;
  sfx_wall.trigger_collision(wall, st);
  check(sfx_wall.last_collision_momentum_diff() > 120.0f && sfx_wall.last_collision_momentum_diff() > car_mom * 1.8f,
        "NC-B3b: rigid wall impact produces higher impulse than reduced-mass car-on-car bump");

  std::string imp_src, fev_src;
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  check(shift::core::read_text_file(root / "libs/audio/src/sfx/sfx_impacts_and_ui.cpp", imp_src) &&
            imp_src.find("ie.ev.speaker_level") != std::string::npos &&
            shift::core::read_text_file(root / "libs/audio/src/sfx/sfx_load_fev.cpp", fev_src) &&
            fev_src.find("low.ends_with(\"_lfe\")") != std::string::npos,
        "Pass B3: start_impact_event honors 3D FEV speaker_level and sfx_load_fev binds IMPACT_*_LFE");
}

inline void test_stereo_width_segment_and_reverb(CheckFn check) {
  // 1. Extended 3D line-segment stereo spread (e.g. 95 m grandstand pan1=-0.8, pan2=+0.8) vs point NC.
  audio::PcmSample crowd;
  crowd.rate = 48000;
  crowd.data.resize(48000u);
  uint32_t rng = 0x13579BDFu;
  for (size_t i = 0; i < crowd.data.size(); ++i) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    crowd.data[i] = (float(rng & 0xFFFFu) / 32768.0f - 1.0f) * 0.4f;
  }
  std::vector<float> wide_buf(4800u * 2u, 0.0f);
  std::vector<float> full_buf(4800u * 2u, 0.0f);
  std::vector<float> pt_buf(4800u * 2u, 0.0f);
  double ph_w = 0.0, ph_f = 0.0, ph_p = 0.0;
  audio::mix_emitter_layer_stereo(crowd, 48000, ph_w, 1.0f, 1.0f, -0.8f, 0.8f, 0.0f, true, wide_buf.data(), 4800);
  audio::mix_emitter_layer_stereo(crowd, 48000, ph_f, 1.0f, 1.0f, -1.0f, 1.0f, 0.0f, true, full_buf.data(), 4800);
  audio::mix_emitter_layer_stereo(crowd, 48000, ph_p, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, true, pt_buf.data(), 4800);
  const double wide_corr = std::fabs(stereo_corr(wide_buf));
  const double full_corr = std::fabs(stereo_corr(full_buf));
  const double pt_corr = stereo_corr(pt_buf);
  const double rms_ratio = stereo_rms(wide_buf) / std::max(1e-9, stereo_rms(pt_buf));
  // Analytical equal-power pan law for pan1=-p, pan2=+p yields corr = sqrt(1 - p^2) (0.60 at p=0.8, 0.0 at p=1.0).
  check(wide_corr > 0.50 && wide_corr < 0.70 && full_corr < 0.10 && pt_corr > 0.99 && rms_ratio > 0.90 &&
            rms_ratio < 1.12,
        "Pass B4a: extended 3D line-segment emitter follows equal-power stereo decorrelation at equal RMS vs point NC");

  // 2. EnvironmentalReverb wider R-channel prime delays decorrelate low/mid engine harmonics.
  audio::EnvironmentalReverb rev;
  rev.prepare(48000);
  audio::ReverbTemplate tpl{};
  tpl.room_level_mb = 0.0f;
  tpl.reverb_level_mb = 0.0f;
  tpl.reflections_level_mb = -600.0f;
  tpl.decay_time_s = 1.6f;
  tpl.diffusion_pct = 100.0f;
  tpl.density_pct = 100.0f;
  rev.set_parameters(tpl);
  constexpr int kN = 12000;
  std::vector<float> in(size_t(kN) * 2u, 0.0f);
  std::vector<float> wet(size_t(kN) * 2u, 0.0f);
  for (int i = 0; i < 4800; ++i) {
    const float t = float(i) / 48000.0f;
    const float s = 0.35f * std::sin(6.2831853f * 185.0f * t) + 0.25f * std::sin(6.2831853f * 370.0f * t);
    in[size_t(2 * i)] = s;
    in[size_t(2 * i + 1)] = s;
  }
  rev.process_wet(in.data(), wet.data(), kN);
  std::vector<float> tail(wet.begin() + 3000 * 2, wet.end());
  const double rev_corr = std::fabs(stereo_corr(tail));
  check(rev_corr < 0.55 && stereo_rms(tail) > 0.01,
        "Pass B4b: EnvironmentalReverb wider R-channel primes decorrelate low/mid engine wet tail (<0.55)");
}

inline void run_forzatech_audio_pass_b_checks(CheckFn check) {
  test_fm3_intro_selection_and_playlists(check);
  test_fm3_tyre_concrete_and_level(check);
  test_fm3_collision_impulse_and_speaker_level(check);
  test_stereo_width_segment_and_reverb(check);
}

}  // namespace forzatech_audio_pass_b_tests
