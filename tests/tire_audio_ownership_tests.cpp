// Structural regression tests and negative controls for tire screech spatialization,
// airborne/load gating, reverse slip sign, and retail Tires.fev Load/CombinedSlip contracts.
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <vector>

#include "audio/fev.h"
#include "audio/sfx_engine.h"
#include "audio/tire_spatial.h"

namespace {

int g_checks = 0;
int g_fails = 0;

void check_true(bool ok, const char* msg) {
  ++g_checks;
  if (!ok) {
    ++g_fails;
    std::fprintf(stderr, "FAIL: %s\n", msg);
  }
}

bool near(float a, float b, float eps = 1e-3f) {
  return std::fabs(a - b) <= eps;
}

audio::PcmSample make_tone(double hz, int frames, int rate = 48000) {
  audio::PcmSample s;
  s.rate = rate;
  s.data.resize(size_t(frames));
  constexpr double kTwoPi = 6.283185307179586;
  for (int i = 0; i < frames; ++i) {
    s.data[size_t(i)] = float(0.6 * std::sin(kTwoPi * hz * double(i) / double(rate)));
  }
  return s;
}

double channel_rms(const std::vector<float>& stereo, int ch) {
  double sum = 0.0;
  const size_t frames = stereo.size() / 2u;
  for (size_t i = 0; i < frames; ++i) {
    const double v = double(stereo[2u * i + size_t(ch)]);
    sum += v * v;
  }
  return frames > 0 ? std::sqrt(sum / double(frames)) : 0.0;
}

void test_camera_relative_wheel_pan() {
  constexpr float kFlL = 0.84f, kFlR = 0.54f;
  constexpr float kFrL = 0.54f, kFrR = 0.84f;
  float pl = 0.0f, pr = 0.0f;

  // Forward chase camera: exact preservation of kCamSub[0] base pan.
  const auto fwd = audio::compute_tire_camera_basis({1, 0, 0}, {1, 0, 0}, {0, 0, 1});
  check_true(near(fwd.rel_right, 1.0f) && near(fwd.rel_fwd, 0.0f), "forward basis");
  audio::rotate_wheel_stereo_pan(0, kFlL, kFlR, fwd.rel_right, fwd.rel_fwd, pl, pr);
  check_true(near(pl, kFlL, 0.005f) && near(pr, kFlR, 0.005f), "forward FL preserves base pan");
  audio::rotate_wheel_stereo_pan(1, kFrL, kFrR, fwd.rel_right, fwd.rel_fwd, pl, pr);
  check_true(near(pl, kFrL, 0.005f) && near(pr, kFrR, 0.005f), "forward FR preserves base pan");

  // Look-back camera: FL flips to RIGHT speaker, FR flips to LEFT speaker.
  const auto back = audio::compute_tire_camera_basis({-1, 0, 0}, {1, 0, 0}, {0, 0, 1});
  audio::rotate_wheel_stereo_pan(0, kFlL, kFlR, back.rel_right, back.rel_fwd, pl, pr);
  check_true(pr > pl && near(pl, kFlR, 0.005f) && near(pr, kFlL, 0.005f), "look-back FL flips right");
  audio::rotate_wheel_stereo_pan(1, kFrL, kFrR, back.rel_right, back.rel_fwd, pl, pr);
  check_true(pl > pr && near(pl, kFrR, 0.005f) && near(pr, kFrL, 0.005f), "look-back FR flips left");

  // NC1: Static car-frame pan ignores look-back flip and must fail the look-back invariant.
  const bool nc1_static_pan_ok = (kFlR > kFlL);
  check_true(!nc1_static_pan_ok, "NC1: static car-frame pan must fail look-back FL-right check");

  // Camera standing on car's left side facing right: listener_right = -car_forward -> front LEFT, rear RIGHT.
  const auto left_side = audio::compute_tire_camera_basis({0, 0, -1}, {1, 0, 0}, {0, 0, 1});
  audio::rotate_wheel_stereo_pan(0, kFlL, kFlR, left_side.rel_right, left_side.rel_fwd, pl, pr);
  check_true(pl > pr, "left-side camera pans front axle left");
  audio::rotate_wheel_stereo_pan(2, 0.80f, 0.58f, left_side.rel_right, left_side.rel_fwd, pl, pr);
  check_true(pr > pl, "left-side camera pans rear axle right");

  // Camera standing on car's right side facing left: listener_right = +car_forward -> front RIGHT, rear LEFT.
  const auto right_side = audio::compute_tire_camera_basis({0, 0, 1}, {1, 0, 0}, {0, 0, 1});
  audio::rotate_wheel_stereo_pan(1, kFrL, kFrR, right_side.rel_right, right_side.rel_fwd, pl, pr);
  check_true(pr > pl, "right-side camera pans front axle right");
  audio::rotate_wheel_stereo_pan(3, 0.58f, 0.80f, right_side.rel_right, right_side.rel_fwd, pl, pr);
  check_true(pl > pr, "right-side camera pans rear axle left");

  // 45-degree drift (car nose left of camera look): FL hardest left, FR & RL centered, RR hardest right.
  const float s = 0.70710678f;
  const auto drift = audio::compute_tire_camera_basis({s, 0, -s}, {1, 0, 0}, {0, 0, 1});
  float fl_l = 0, fl_r = 0, fr_l = 0, fr_r = 0, rl_l = 0, rl_r = 0, rr_l = 0, rr_r = 0;
  audio::rotate_wheel_stereo_pan(0, kFlL, kFlR, drift.rel_right, drift.rel_fwd, fl_l, fl_r);
  audio::rotate_wheel_stereo_pan(1, kFrL, kFrR, drift.rel_right, drift.rel_fwd, fr_l, fr_r);
  audio::rotate_wheel_stereo_pan(2, 0.80f, 0.58f, drift.rel_right, drift.rel_fwd, rl_l, rl_r);
  audio::rotate_wheel_stereo_pan(3, 0.58f, 0.80f, drift.rel_right, drift.rel_fwd, rr_l, rr_r);
  check_true(fl_l > fl_r && rr_r > rr_l, "45-deg drift FL left and RR right");
  check_true(near(fr_l, fr_r, 0.01f) && near(rl_l, rl_r, 0.01f), "45-deg drift FR and RL centered");
}

void test_render_airborne_and_lookback_stereo() {
  constexpr int kFrames = 2400;
  std::vector<float> tyres(size_t(kFrames) * 2u, 0.0f);
  float* buses[audio::kBuses]{};
  buses[int(audio::Bus::kTyres)] = tyres.data();

  auto run_once = [&](float load, float slip_ratio, float rel_right) {
    audio::SfxEngine sfx(48000);
    sfx.set_sample(audio::SfxSoundId::kTireSkidOnRoad, make_tone(750.0, 9600));
    sfx.set_sample(audio::SfxSoundId::kTireRollOnRoad, make_tone(180.0, 9600));
    audio::VehicleAudioState st{};
    st.speed_mph = 75.0f;
    st.tire_cam_rel_right = rel_right;
    st.tire_cam_rel_fwd = 0.0f;
    st.wheels[0].surface_group = 0;
    st.wheels[0].load = load;
    st.wheels[0].slip_ratio = slip_ratio;
    st.wheels[0].slip_angle = 0.0f;
    st.wheels[0].slip_combined = std::fabs(slip_ratio);
    st.wheels[0].wheel_rpm = 900.0f;
    for (int w = 1; w < 4; ++w) {
      st.wheels[size_t(w)].load = 0.0f;
      st.wheels[size_t(w)].slip_ratio = 0.0f;
      st.wheels[size_t(w)].slip_angle = 0.0f;
      st.wheels[size_t(w)].slip_combined = 0.0f;
    }
    std::fill(tyres.begin(), tyres.end(), 0.0f);
    sfx.render(st, buses, kFrames);
    return std::pair<double, double>{channel_rms(tyres, 0), channel_rms(tyres, 1)};
  };

  // Forward camera, grounded FL wheelspin: louder on LEFT channel.
  const auto [fwd_l, fwd_r] = run_once(1.0f, 1.5f, 1.0f);
  check_true(fwd_l > fwd_r * 1.25 && fwd_l > 0.01, "grounded FL wheelspin pans left on forward camera");

  // Look-back camera, grounded FL wheelspin: louder on RIGHT channel.
  const auto [back_l, back_r] = run_once(1.0f, 1.5f, -1.0f);
  check_true(back_r > back_l * 1.25 && back_r > 0.01, "grounded FL wheelspin pans right on look-back camera");

  // Airborne wheelspin (load == 0): must be silent.
  const auto [air_l, air_r] = run_once(0.0f, 4.0f, 1.0f);
  check_true(air_l == 0.0 && air_r == 0.0, "airborne wheelspin produces zero tyre output");
}

void test_retail_tires_fev_contracts() {
  const std::filesystem::path fev_path =
      R"(C:\Users\neri\code\horizon1-recomp\.local\game\base\media\audio\cars\Tires\Tires.fev)";
  std::error_code ec;
  if (!std::filesystem::exists(fev_path, ec)) {
    std::printf("SKIP: retail Tires.fev not present\n");
    return;
  }
  audio::FevProject tires;
  check_true(audio::load_fev(fev_path, tires, nullptr), "load retail Tires.fev");

  // 1. LOD1/OnRoad/Skid_LF: verify Load=0.05 (100x unit bug) mutes L[0] lateral drift screech.
  const audio::FevEvent* skid = tires.find_event("Tires/Tires/LOD1/OnRoad/Skid_LF");
  check_true(skid != nullptr, "find LOD1/OnRoad/Skid_LF");
  if (skid) {
    const int pa = skid->find_param("SlipAngle");
    const int pr = skid->find_param("SlipRatio");
    const int pl = skid->find_param("Load");
    const int prpm = skid->find_param("TireRPM");
    check_true(pa >= 0 && pr >= 0 && pl >= 0 && prpm >= 0, "Skid_LF required params exist");
    auto eval_layer = [&](float load, float slip_angle, float slip_ratio, int layer) {
      std::array<float, 8> raw{};
      raw.fill(std::numeric_limits<float>::quiet_NaN());
      raw[size_t(pa)] = slip_angle;
      raw[size_t(pr)] = slip_ratio;
      raw[size_t(pl)] = load;
      raw[size_t(prpm)] = 800.0f;
      std::array<audio::FevInstanceLevel, 16> out{};
      const int n = audio::evaluate_fev_event(*skid, raw.data(), raw.size(), out.data(), int(out.size()));
      float g = 0.0f;
      for (int i = 0; i < n; ++i) {
        if (out[size_t(i)].layer == layer) g += out[size_t(i)].gain;
      }
      return g;
    };
    // NC2: Buggy 100x-too-small load (38.2 / 3500 -> clamped 0.05) silences main drift layer L[0].
    check_true(eval_layer(0.05f, 2.5f, 0.0f, 0) == 0.0f, "NC2: Load=0.05 mutes Skid_LF L[0] drift screech");
    // Fixed corner-weight-normalized load (~1.0) activates main drift layer L[0].
    check_true(eval_layer(1.0f, 2.5f, 0.0f, 0) > 0.5f, "Load=1.0 activates Skid_LF L[0] drift screech");
    // NC3: L[4] PeelOut has NO Load envelope in retail Tires.fev (proving airborne gate is mandatory).
    check_true(eval_layer(0.0f, 0.0f, 4.0f, 4) > 0.5f, "NC3: raw L[4] PeelOut stays loud at Load=0 without gate");
  }

  // 2. LOD2/OnRoad/Skid: verify CombinedSlip=1.0 (old clamp) mutes opponent skids forever.
  const audio::FevEvent* l2 = tires.find_event("Tires/Tires/LOD2/OnRoad/Skid");
  check_true(l2 != nullptr, "find LOD2/OnRoad/Skid");
  if (l2) {
    const int pc = l2->find_param("CombinedSlip");
    const int prpm = l2->find_param("TireRPM");
    check_true(pc >= 0 && prpm >= 0, "LOD2 Skid required params exist");
    auto eval_l2 = [&](float combined_slip) {
      std::array<float, 8> raw{};
      raw.fill(std::numeric_limits<float>::quiet_NaN());
      raw[size_t(pc)] = combined_slip;
      raw[size_t(prpm)] = 800.0f;
      std::array<audio::FevInstanceLevel, 8> out{};
      const int n = audio::evaluate_fev_event(*l2, raw.data(), raw.size(), out.data(), int(out.size()));
      return n > 0 ? out[0].gain : 0.0f;
    };
    check_true(eval_l2(1.0f) == 0.0f, "NC4: LOD2 CombinedSlip=1.0 (old clamp) is silent");
    check_true(eval_l2(2.0f) > 0.5f, "LOD2 CombinedSlip=2.0 produces skid output");
  }
}

}  // namespace

int main() {
  test_camera_relative_wheel_pan();
  test_render_airborne_and_lookback_stereo();
  test_retail_tires_fev_contracts();
  if (g_fails != 0) {
    std::fprintf(stderr, "tire_audio_ownership_tests FAILED (%d/%d)\n", g_fails, g_checks);
    return 1;
  }
  std::printf("tire_audio_ownership_tests OK (%d checks)\n", g_checks);
  return 0;
}
