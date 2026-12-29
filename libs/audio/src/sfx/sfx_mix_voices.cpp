// Loop voice mixing (AVX2/NEON + scalar), crossfades, LOD2 tyre mix, and FEV EventLoop DSP.
#include "sfx/sfx_internal.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "fh1data/cpu_features.h"

#if defined(SHIFT_HAVE_X64_ASM) || defined(SHIFT_HAVE_ARM64_ASM)
namespace {
struct MixLoopParams {
  const void* pcm;
  float* out_bus;
  uint64_t pcm_len;
  double phase;
  double rate_ratio;
  int32_t frames;
  int32_t is_mono;
  float gain;
  float target_gain;
  float pitch;
  float target_pitch;
  float left;
  float target_left;
  float right;
  float target_right;
  float smooth;
  float smooth8;
};
static_assert(offsetof(MixLoopParams, pcm) == 0);
static_assert(offsetof(MixLoopParams, out_bus) == 8);
static_assert(offsetof(MixLoopParams, pcm_len) == 16);
static_assert(offsetof(MixLoopParams, phase) == 24);
static_assert(offsetof(MixLoopParams, rate_ratio) == 32);
static_assert(offsetof(MixLoopParams, frames) == 40);
static_assert(offsetof(MixLoopParams, is_mono) == 44);
static_assert(offsetof(MixLoopParams, gain) == 48);
static_assert(offsetof(MixLoopParams, target_gain) == 52);
static_assert(offsetof(MixLoopParams, pitch) == 56);
static_assert(offsetof(MixLoopParams, target_pitch) == 60);
static_assert(offsetof(MixLoopParams, left) == 64);
static_assert(offsetof(MixLoopParams, target_left) == 68);
static_assert(offsetof(MixLoopParams, right) == 72);
static_assert(offsetof(MixLoopParams, target_right) == 76);
static_assert(offsetof(MixLoopParams, smooth) == 80);
static_assert(offsetof(MixLoopParams, smooth8) == 84);
}  // namespace

extern "C" {
#if defined(SHIFT_HAVE_X64_ASM)
void shift_mix_loop_f32_avx2(MixLoopParams* params);
void shift_mix_loop_s16_avx2(MixLoopParams* params);
#elif defined(SHIFT_HAVE_ARM64_ASM)
void shift_mix_loop_f32_neon(MixLoopParams* params);
void shift_mix_loop_s16_neon(MixLoopParams* params);
#endif
}
#endif

namespace audio {
namespace {

constexpr float kTwoPiF = 6.283185307f;

float eval_env0(const FevEvent& ev, const float* raw, size_t np, int env_idx, float fallback) {
  if (env_idx < 0 || ev.layers.empty()) return fallback;
  const auto& envs = ev.layers.front().envelopes;
  if (size_t(env_idx) >= envs.size()) return fallback;
  const FevEnvelope& e = envs[size_t(env_idx)];
  const size_t pi = e.param_index;
  const float x = pi < np ? fev_normalize(ev.params[pi], raw[pi]) : 0.0f;
  return e.eval(x);
}

uint32_t eval_env0_flags(const FevEvent& ev, int env_idx) {
  if (env_idx < 0 || ev.layers.empty()) return 1u;
  const auto& envs = ev.layers.front().envelopes;
  if (size_t(env_idx) >= envs.size()) return 1u;
  return envs[size_t(env_idx)].mapping_flags;
}

struct EventDspCoeffs {
  float hp_b0 = 1.0f, hp_b1 = 0.0f, hp_b2 = 0.0f, hp_a1 = 0.0f, hp_a2 = 0.0f;
  float lp_simple_a = 1.0f;
  float lp_b0 = 1.0f, lp_b1 = 0.0f, lp_b2 = 0.0f, lp_a1 = 0.0f, lp_a2 = 0.0f;
  bool run_trem = false;
  float trem_depth = 0.0f;
  double trem_step = 0.0;
  bool run_flange = false;
  float flange_mix = 0.0f;
  double flange_step = 0.0;
  float flange_max_delay = 0.0f;
};

EventDspCoeffs compute_event_dsp_coeffs(const FevEvent& ev, const float* raw, size_t np, int rate, int hp_env,
                                        int hp_res_env, int lp_simple_env, int lp_env, int lp_res_env,
                                        int trem_freq_env, int trem_depth_env, int flange_slot, int max_flange_states,
                                        int flange_mix_env, int flange_depth_env, int flange_rate_env,
                                        int flange_buf_len) {
  EventDspCoeffs c{};
  if (hp_env >= 0) {
    const float fc = std::clamp(
        fev_map_dsp_param(eval_env0(ev, raw, np, hp_env, 0.0f), 10.0f, 22000.0f, eval_env0_flags(ev, hp_env)), 10.0f,
        0.45f * float(rate));
    const float q =
        hp_res_env >= 0
            ? std::clamp(1.0f + 9.0f * std::clamp(eval_env0(ev, raw, np, hp_res_env, 0.0f), 0.0f, 1.0f), 0.707f, 10.0f)
            : 1.0f;
    const float w0 = kTwoPiF * fc / float(rate);
    const float alpha = std::sin(w0) / (2.0f * q);
    const float cw = std::cos(w0);
    const float a0 = 1.0f + alpha;
    c.hp_b0 = (1.0f + cw) / 2.0f / a0;
    c.hp_b1 = -(1.0f + cw) / a0;
    c.hp_b2 = c.hp_b0;
    c.hp_a1 = -2.0f * cw / a0;
    c.hp_a2 = (1.0f - alpha) / a0;
  }
  if (lp_simple_env >= 0) {
    const float fc = std::clamp(fev_map_dsp_param(eval_env0(ev, raw, np, lp_simple_env, 1.0f), 10.0f, 22000.0f,
                                                  eval_env0_flags(ev, lp_simple_env)),
                                10.0f, 0.45f * float(rate));
    c.lp_simple_a = std::clamp(1.0f - std::exp(-kTwoPiF * fc / float(rate)), 0.001f, 1.0f);
  }
  if (lp_env >= 0) {
    const float fc = std::clamp(
        fev_map_dsp_param(eval_env0(ev, raw, np, lp_env, 1.0f), 10.0f, 22000.0f, eval_env0_flags(ev, lp_env)), 10.0f,
        0.45f * float(rate));
    const float q =
        lp_res_env >= 0
            ? std::clamp(1.0f + 9.0f * std::clamp(eval_env0(ev, raw, np, lp_res_env, 0.0f), 0.0f, 1.0f), 0.707f, 10.0f)
            : 1.0f;
    const float w0 = kTwoPiF * fc / float(rate);
    const float alpha = std::sin(w0) / (2.0f * q);
    const float cw = std::cos(w0);
    const float a0 = 1.0f + alpha;
    c.lp_b0 = (1.0f - cw) / 2.0f / a0;
    c.lp_b1 = (1.0f - cw) / a0;
    c.lp_b2 = c.lp_b0;
    c.lp_a1 = -2.0f * cw / a0;
    c.lp_a2 = (1.0f - alpha) / a0;
  }
  c.run_trem = (trem_freq_env >= 0 || trem_depth_env >= 0);
  if (c.run_trem) {
    const float tf =
        std::clamp(0.1f + 19.9f * std::clamp(eval_env0(ev, raw, np, trem_freq_env, 0.25f), 0.0f, 1.0f), 0.1f, 20.0f);
    c.trem_depth = std::clamp(eval_env0(ev, raw, np, trem_depth_env, 0.5f), 0.0f, 1.0f);
    c.trem_step = double(kTwoPiF) * double(tf) / double(rate);
  }
  c.run_flange = (flange_slot >= 0 && flange_slot < max_flange_states &&
                  (flange_mix_env >= 0 || flange_depth_env >= 0 || flange_rate_env >= 0));
  if (c.run_flange) {
    c.flange_mix = std::clamp(eval_env0(ev, raw, np, flange_mix_env, 0.5f), 0.0f, 1.0f);
    const float fdepth = std::clamp(eval_env0(ev, raw, np, flange_depth_env, 0.4f), 0.01f, 1.0f);
    const float frate =
        std::clamp(20.0f * std::clamp(eval_env0(ev, raw, np, flange_rate_env, 0.05f), 0.0f, 1.0f), 0.05f, 20.0f);
    c.flange_step = double(kTwoPiF) * double(frate) / double(rate);
    c.flange_max_delay = std::min(float(flange_buf_len - 4), 0.008f * float(rate) * fdepth);
  }
  return c;
}

void apply_biquad_channel(float* tmp, int c, int ch, float* z, float b0, float b1, float b2, float a1, float a2) {
  for (int k = 0; k < c; ++k) {
    const float x = tmp[2 * k + ch];
    const float y = b0 * x + b1 * z[0] + b2 * z[1] - a1 * z[2] - a2 * z[3];
    z[1] = z[0];
    z[0] = x;
    z[3] = z[2];
    z[2] = std::isfinite(y) ? y : 0.0f;
    tmp[2 * k + ch] = z[2];
  }
}

void apply_speaker_level_mod(const FevEvent& ev, const float* raw, size_t np, const std::array<int, 6>& spk_env,
                             float& eff_left, float& eff_right) {
  int count_ch = 0;
  for (int e : spk_env) {
    if (e >= 0) ++count_ch;
  }
  if (count_ch == 1 && spk_env[0] >= 0) {
    const float g_sp = std::clamp(eval_env0(ev, raw, np, spk_env[0], 1.0f), 0.0f, 2.0f);
    eff_left *= g_sp;
    eff_right *= g_sp;
    return;
  }
  const float fl = spk_env[0] >= 0 ? std::clamp(eval_env0(ev, raw, np, spk_env[0], 1.0f), 0.0f, 2.0f) : 0.0f;
  const float fr = spk_env[1] >= 0 ? std::clamp(eval_env0(ev, raw, np, spk_env[1], 1.0f), 0.0f, 2.0f) : 0.0f;
  const float cc = spk_env[2] >= 0 ? std::clamp(eval_env0(ev, raw, np, spk_env[2], 1.0f), 0.0f, 2.0f) : 0.0f;
  const float lfe = spk_env[3] >= 0 ? std::clamp(eval_env0(ev, raw, np, spk_env[3], 1.0f), 0.0f, 2.0f) : 0.0f;
  const float rl = spk_env[4] >= 0 ? std::clamp(eval_env0(ev, raw, np, spk_env[4], 1.0f), 0.0f, 2.0f) : 0.0f;
  const float rr = spk_env[5] >= 0 ? std::clamp(eval_env0(ev, raw, np, spk_env[5], 1.0f), 0.0f, 2.0f) : 0.0f;
  eff_left *= std::clamp(fl + 0.70710678f * (cc + lfe + rl), 0.0f, 2.0f);
  eff_right *= std::clamp(fr + 0.70710678f * (cc + lfe + rr), 0.0f, 2.0f);
}

}  // namespace

void SfxEngine::mix_loop(LoopVoice& v, SfxSoundId id, float target_gain, float target_pitch, float target_l,
                         float target_r, float* bus, int frames) {
  const size_t idx = size_t(id);
  mix_loop_pcm(v, idx < samples_.size() ? samples_[idx] : nullptr, target_gain, target_pitch, target_l, target_r, bus,
               frames);
}

void SfxEngine::mix_loop_crossfade(SwappableLoopVoice& sv, SfxSoundId id, float target_gain, float target_pitch,
                                   float target_l, float target_r, float* bus, int frames) {
  if (sv.cur_id != SfxSoundId::kCount && sv.cur_id != id) {
    if (sv.cur.gain > 1e-4f) {
      sv.old = sv.cur;
      sv.old_id = sv.cur_id;
      sv.xfade_total = std::max(1, int(std::lround(0.008 * double(rate_))));
      sv.xfade_rem = sv.xfade_total;
      sv.cur = LoopVoice{};
      sv.cur.pitch = sfx_safe_clamp(target_pitch, 0.25f, 4.0f, 1.0f);
      sv.cur.left = sfx_safe_clamp(target_l, 0.0f, 2.0f, 0.707f);
      sv.cur.right = sfx_safe_clamp(target_r, 0.0f, 2.0f, 0.707f);
    }
    sv.cur_id = id;
  } else if (sv.cur_id == SfxSoundId::kCount) {
    sv.cur_id = id;
  }
  if (sv.old_id != SfxSoundId::kCount) {
    const float saved_smooth = smooth_;
    smooth_ = float(1.0 - std::exp(-1.0 / (0.0025 * double(rate_))));
    mix_loop(sv.old, sv.old_id, 0.0f, sv.old.pitch, sv.old.left, sv.old.right, bus, frames);
    smooth_ = saved_smooth;
    sv.xfade_rem -= frames;
    if (sv.xfade_rem <= 0 && sv.old.gain <= 1e-4f) {
      sv.old_id = SfxSoundId::kCount;
      sv.old.gain = 0.0f;
      sv.xfade_rem = 0;
    }
  }
  mix_loop(sv.cur, sv.cur_id, target_gain, target_pitch, target_l, target_r, bus, frames);
}

void SfxEngine::mix_loop_mono_crossfade(SwappableLoopVoice& sv, SfxSoundId id, float target_gain, float target_pitch,
                                        float* mono_out, int frames) {
  if (sv.cur_id != SfxSoundId::kCount && sv.cur_id != id) {
    if (sv.cur.gain > 1e-4f) {
      sv.old = sv.cur;
      sv.old_id = sv.cur_id;
      sv.xfade_total = std::max(1, int(std::lround(0.008 * double(rate_))));
      sv.xfade_rem = sv.xfade_total;
      sv.cur = LoopVoice{};
      sv.cur.pitch = sfx_safe_clamp(target_pitch, 0.25f, 4.0f, 1.0f);
    }
    sv.cur_id = id;
  } else if (sv.cur_id == SfxSoundId::kCount) {
    sv.cur_id = id;
  }
  if (sv.old_id != SfxSoundId::kCount) {
    const float saved_smooth = smooth_;
    smooth_ = float(1.0 - std::exp(-1.0 / (0.0025 * double(rate_))));
    mix_loop_mono(sv.old, sv.old_id, 0.0f, sv.old.pitch, mono_out, frames);
    smooth_ = saved_smooth;
    sv.xfade_rem -= frames;
    if (sv.xfade_rem <= 0 && sv.old.gain <= 1e-4f) {
      sv.old_id = SfxSoundId::kCount;
      sv.old.gain = 0.0f;
      sv.xfade_rem = 0;
    }
  }
  mix_loop_mono(sv.cur, sv.cur_id, target_gain, target_pitch, mono_out, frames);
}

bool SfxEngine::event_loop_ready(const EventLoop& el) const noexcept {
  if (!el.ok) return false;
  for (int i = 0; i < el.count; ++i) {
    const int s = el.slot[size_t(i)];
    if (s >= 0 && s < kMaxEventSamples && event_samples_[size_t(s)] && !event_samples_[size_t(s)]->empty()) return true;
  }
  return false;
}

bool SfxEngine::tyre_lod2_ready(const TyreLod2Def& def) const noexcept {
  if (!def.ok) return false;
  for (int i = 0; i < def.count; ++i) {
    const int s = def.slot[size_t(i)];
    if (s >= 0 && s < kMaxEventSamples && event_samples_[size_t(s)] && !event_samples_[size_t(s)]->empty()) return true;
  }
  return false;
}

void SfxEngine::mix_tyre_lod2(const TyreLod2Def& def, std::array<LoopVoice, 4>& voices,
                              const std::array<float, int(EvParam::kCount)>& in, float gain, float pitch, float left,
                              float right, float* bus, int frames) {
  if (!def.ok || !bus) return;
  std::array<float, 16> raw{};
  const size_t np = std::min(def.ev.params.size(), raw.size());
  for (size_t i = 0; i < np; ++i) raw[i] = def.ev.params[i].min_val;
  for (int p = 0; p < int(EvParam::kCount); ++p) {
    const int pi = def.param[size_t(p)];
    if (pi >= 0 && size_t(pi) < np) raw[size_t(pi)] = in[size_t(p)];
  }
  std::array<FevInstanceLevel, 4> lv{};
  const int n = gain > 0.0f ? evaluate_fev_event(def.ev, raw.data(), np, lv.data(), 4) : 0;
  const float ev_pitch = std::exp2(def.ev.pitch * kFevPitchOctaves) * pitch;
  for (int i = 0; i < def.count; ++i) {
    const float g = i < n ? lv[size_t(i)].gain * def.tpl_gain[size_t(i)] * gain : 0.0f;
    float p = ev_pitch * def.tpl_pitch[size_t(i)];
    if (i < n && lv[size_t(i)].has_pitch_env) p *= std::exp2((lv[size_t(i)].pitch_env - 0.5f) * kFevPitchEnvOctaves);
    if (i >= n) p = voices[size_t(i)].pitch;
    const int s = def.slot[size_t(i)];
    mix_loop_pcm(voices[size_t(i)], s >= 0 ? event_samples_[size_t(s)] : nullptr, g, p, left, right, bus, frames);
  }
}

void SfxEngineOps::run_event_spawns(SfxEngine& eng, EventLoop& el, const FevInstanceLevel* lv, int n, float gain,
                                    float ev_pitch, float eff_left, float eff_right, int frames) {
  const float dt_ms = 1000.0f * float(frames) / float(eng.rate_);
  for (int si = 0; si < el.spawn_count; ++si) {
    auto& sp = el.spawns[size_t(si)];
    if (sp.inst_idx < 0 || sp.inst_idx >= n || sp.count <= 0) continue;
    const float sg = lv[size_t(sp.inst_idx)].gain * sp.tpl_gain * gain;
    if (sg <= 1e-3f) continue;
    sp.timer_ms -= dt_ms;
    if (sp.timer_ms > 0.0f) continue;
    const float rate_scale = std::clamp(1.0f / std::max(0.35f, sg), 0.45f, 2.2f);
    const float lo_ms = std::max(45.0f, sp.min_ms * rate_scale);
    const float hi_ms = std::max(lo_ms + 20.0f, sp.max_ms * rate_scale);
    sp.timer_ms = float(std::uniform_real_distribution<double>(double(lo_ms), double(hi_ms))(eng.rng_));
    float total_w = 0.0f;
    for (int e = 0; e < sp.count; ++e) {
      if (sp.count == 1 || e != sp.last_idx) total_w += sp.weights[size_t(e)];
    }
    int chosen_e = 0;
    if (total_w > 0.0f) {
      float pick = float(std::uniform_real_distribution<double>(0.0, double(total_w))(eng.rng_));
      for (int e = 0; e < sp.count; ++e) {
        if (sp.count > 1 && e == sp.last_idx) continue;
        chosen_e = e;
        pick -= sp.weights[size_t(e)];
        if (pick <= 0.0f) break;
      }
    }
    sp.last_idx = chosen_e;
    float sp_pitch = ev_pitch * sp.tpl_pitch;
    if (lv[size_t(sp.inst_idx)].has_pitch_env) {
      sp_pitch *= std::exp2((lv[size_t(sp.inst_idx)].pitch_env - 0.5f) * kFevPitchEnvOctaves);
    }
    sp_pitch *= 0.92f + 0.16f * float(std::uniform_real_distribution<double>(0.0, 1.0)(eng.rng_));
    eng.spawn_one_shot(SfxSoundId::kSurfaceDirtToHard, Bus::kTyres, std::min(sg * 0.55f, 0.45f), eff_left, eff_right,
                       sp_pitch, -1, sp.slots[size_t(chosen_e)]);
  }
}

void SfxEngineOps::mix_event_with_dsp(SfxEngine& eng, EventLoop& el, const float* raw, size_t np, const float* tg,
                                      const float* tp, float eff_left, float eff_right, float* bus, int frames) {
  const EventDspCoeffs dc = compute_event_dsp_coeffs(
      el.ev, raw, np, eng.rate_, el.hp_env, el.hp_res_env, el.lp_simple_env, el.lp_env, el.lp_res_env, el.trem_freq_env,
      el.trem_depth_env, el.flange_slot, SfxEngine::kMaxFlangeStates, el.flange_mix_env, el.flange_depth_env,
      el.flange_rate_env, SfxEngine::FlangeState::kBufLen);
  const int chunk_max = int(eng.event_scratch_.size() / 2);
  for (int done = 0; done < frames;) {
    const int c = std::min(chunk_max, frames - done);
    float* tmp = eng.event_scratch_.data();
    std::fill(tmp, tmp + 2 * c, 0.0f);
    for (int i = 0; i < el.count; ++i) {
      const int s = el.slot[size_t(i)];
      eng.mix_loop_pcm(el.voices[size_t(i)], s >= 0 ? eng.event_samples_[size_t(s)] : nullptr, tg[size_t(i)],
                       tp[size_t(i)], eff_left, eff_right, tmp, c);
    }
    for (int ch = 0; ch < 2; ++ch) {
      if (el.hp_env >= 0) {
        apply_biquad_channel(tmp, c, ch, el.hp_z.data() + 4 * ch, dc.hp_b0, dc.hp_b1, dc.hp_b2, dc.hp_a1, dc.hp_a2);
      }
      if (el.lp_simple_env >= 0) {
        float z1 = el.lp_simple_z[size_t(ch)];
        for (int k = 0; k < c; ++k) {
          z1 += (tmp[2 * k + ch] - z1) * dc.lp_simple_a;
          if (!std::isfinite(z1)) z1 = 0.0f;
          tmp[2 * k + ch] = z1;
        }
        el.lp_simple_z[size_t(ch)] = z1;
      }
      if (el.lp_env >= 0) {
        apply_biquad_channel(tmp, c, ch, el.lp_z.data() + 4 * ch, dc.lp_b0, dc.lp_b1, dc.lp_b2, dc.lp_a1, dc.lp_a2);
      }
    }
    if (dc.run_trem && dc.trem_depth > 1e-4f) {
      for (int k = 0; k < c; ++k) {
        const float mod = 1.0f - dc.trem_depth * 0.5f * (1.0f - std::sin(float(el.trem_phase)));
        el.trem_phase += dc.trem_step;
        if (el.trem_phase > double(kTwoPiF)) el.trem_phase -= double(kTwoPiF);
        tmp[2 * k] *= mod;
        tmp[2 * k + 1] *= mod;
      }
    }
    if (dc.run_flange && dc.flange_mix > 1e-4f) {
      auto& fl = eng.flange_pool_[size_t(el.flange_slot)];
      constexpr int kMask = SfxEngine::FlangeState::kBufLen - 1;
      for (int k = 0; k < c; ++k) {
        const float in_l = tmp[2 * k];
        const float in_r = tmp[2 * k + 1];
        fl.buf_l[size_t(fl.write_pos)] = in_l;
        fl.buf_r[size_t(fl.write_pos)] = in_r;
        const float lfo = 0.5f * (1.0f + std::sin(float(fl.lfo_phase)));
        fl.lfo_phase += dc.flange_step;
        if (fl.lfo_phase > double(kTwoPiF)) fl.lfo_phase -= double(kTwoPiF);
        const float ds = 1.0f + dc.flange_max_delay * lfo;
        const int di = int(ds);
        const float df = ds - float(di);
        const int r0 = (fl.write_pos - di) & kMask;
        const int r1 = (r0 - 1) & kMask;
        const float dl = fl.buf_l[size_t(r0)] + (fl.buf_l[size_t(r1)] - fl.buf_l[size_t(r0)]) * df;
        const float dr = fl.buf_r[size_t(r0)] + (fl.buf_r[size_t(r1)] - fl.buf_r[size_t(r0)]) * df;
        tmp[2 * k] = in_l * (1.0f - 0.5f * dc.flange_mix) + dl * (0.5f * dc.flange_mix);
        tmp[2 * k + 1] = in_r * (1.0f - 0.5f * dc.flange_mix) + dr * (0.5f * dc.flange_mix);
        fl.write_pos = (fl.write_pos + 1) & kMask;
      }
    }
    for (int k = 0; k < c; ++k) {
      bus[2 * (done + k)] += tmp[2 * k];
      bus[2 * (done + k) + 1] += tmp[2 * k + 1];
    }
    done += c;
  }
}

float SfxEngine::mix_event(EventLoop& el, const std::array<float, int(EvParam::kCount)>& in, float gain, float pitch,
                           float left, float right, float* bus, int frames) {
  if (!el.ok) return 0.0f;
  std::array<float, 16> raw{};
  const size_t np = std::min(el.ev.params.size(), raw.size());
  for (size_t i = 0; i < np; ++i) raw[i] = el.ev.params[i].min_val;
  for (int p = 0; p < int(EvParam::kCount); ++p) {
    const int pi = el.param[size_t(p)];
    if (pi >= 0 && size_t(pi) < np) raw[size_t(pi)] = in[size_t(p)];
  }
  std::array<FevInstanceLevel, kMaxEventVoices> lv{};
  const int n = gain > 0.0f ? evaluate_fev_event(el.ev, raw.data(), np, lv.data(), kMaxEventVoices) : 0;
  const float ev_pitch = std::exp2(el.ev.pitch * kFevPitchOctaves) * pitch;

  float eff_left = left;
  float eff_right = right;
  if (el.has_spk_env) apply_speaker_level_mod(el.ev, raw.data(), np, el.spk_env, eff_left, eff_right);

  if (el.spawn_count > 0 && gain > 1e-3f && frames > 0) {
    SfxEngineOps::run_event_spawns(*this, el, lv.data(), n, gain, ev_pitch, eff_left, eff_right, frames);
  }

  std::array<float, kMaxEventVoices> tg{};
  std::array<float, kMaxEventVoices> tp{};
  float total = 0.0f;
  bool audible = false;
  for (int i = 0; i < el.count; ++i) {
    const float g = i < n ? lv[size_t(i)].gain * el.tpl_gain[size_t(i)] * gain : 0.0f;
    float p = ev_pitch * el.tpl_pitch[size_t(i)];
    if (i < n && lv[size_t(i)].has_pitch_env) p *= std::exp2((lv[size_t(i)].pitch_env - 0.5f) * kFevPitchEnvOctaves);
    if (i >= n) p = el.voices[size_t(i)].pitch;
    tg[size_t(i)] = g;
    tp[size_t(i)] = p;
    total += g;
    audible = audible || g > 1e-4f || el.voices[size_t(i)].gain > 1e-4f;
  }
  const bool has_dsp =
      (el.hp_env >= 0 || el.lp_simple_env >= 0 || el.lp_env >= 0 || el.trem_freq_env >= 0 || el.trem_depth_env >= 0 ||
       (el.flange_slot >= 0 && (el.flange_mix_env >= 0 || el.flange_depth_env >= 0 || el.flange_rate_env >= 0)));
  if (!has_dsp || !bus) {
    for (int i = 0; i < el.count; ++i) {
      const int s = el.slot[size_t(i)];
      mix_loop_pcm(el.voices[size_t(i)], s >= 0 ? event_samples_[size_t(s)] : nullptr, tg[size_t(i)], tp[size_t(i)],
                   eff_left, eff_right, bus, frames);
    }
    return total;
  }
  if (!audible) {
    el.hp_z.fill(0.0f);
    el.lp_simple_z.fill(0.0f);
    el.lp_z.fill(0.0f);
    return total;
  }

  SfxEngineOps::mix_event_with_dsp(*this, el, raw.data(), np, tg.data(), tp.data(), eff_left, eff_right, bus, frames);
  return total;
}

void SfxEngine::mix_loop_pcm(LoopVoice& v, const PcmSample* pcm, float target_gain, float target_pitch, float target_l,
                             float target_r, float* bus, int frames) {
  const float tg = sfx_safe_clamp(target_gain, 0.0f, 4.0f, 0.0f);
  const float tl = sfx_safe_clamp(target_l, 0.0f, 2.0f, 0.707f);
  const float tr = sfx_safe_clamp(target_r, 0.0f, 2.0f, 0.707f);
  if (!std::isfinite(v.gain) || v.gain < 0.0f) v.gain = 0.0f;
  if (!std::isfinite(v.pitch) || v.pitch < 0.25f) v.pitch = 1.0f;
  if (!std::isfinite(v.left)) v.left = tl;
  if (!std::isfinite(v.right)) v.right = tr;
  if (!std::isfinite(v.phase) || v.phase < 0.0) v.phase = 0.0;
  if (!bus || !pcm || pcm->empty() || (tg <= 1e-4f && v.gain <= 1e-4f)) {
    v.gain = 0.0f;
    return;
  }
  const size_t n = pcm->frame_count();
  const double rate_ratio = double(std::max(1, pcm->rate)) / double(rate_);
  const float p_clamped = sfx_safe_clamp(target_pitch, 0.25f, 4.0f, 1.0f);
  // Retail FMOD Ex (FH1/FH2/FM3) uses linear resampling (FMOD_DSP_RESAMPLER_LINEAR); keeping
  // linear preserves 16 kHz energy on 20-30 kHz FH2 Transmissions/Tires banks and AVX2/NEON SIMD.
#if defined(SHIFT_HAVE_X64_ASM) || defined(SHIFT_HAVE_ARM64_ASM)
  if (fh1::use_asm_kernels() && frames > 0 && n > 0 && n < 0x7FFFFFF0ull) {
    const float one_m = 1.0f - smooth_;
    const float one_m2 = one_m * one_m;
    const float one_m4 = one_m2 * one_m2;
    MixLoopParams p{};
    p.pcm = !pcm->data.empty() ? static_cast<const void*>(pcm->data.data()) : static_cast<const void*>(pcm->s16.data());
    p.out_bus = bus;
    p.pcm_len = uint64_t(n);
    p.phase = v.phase;
    p.rate_ratio = rate_ratio;
    p.frames = frames;
    p.is_mono = 0;
    p.gain = v.gain;
    p.target_gain = tg;
    p.pitch = v.pitch;
    p.target_pitch = p_clamped;
    p.left = v.left;
    p.target_left = tl;
    p.right = v.right;
    p.target_right = tr;
    p.smooth = smooth_;
    p.smooth8 = 1.0f - one_m4 * one_m4;
    if (!pcm->data.empty()) {
#if defined(SHIFT_HAVE_X64_ASM)
      shift_mix_loop_f32_avx2(&p);
#else
      shift_mix_loop_f32_neon(&p);
#endif
    } else {
#if defined(SHIFT_HAVE_X64_ASM)
      shift_mix_loop_s16_avx2(&p);
#else
      shift_mix_loop_s16_neon(&p);
#endif
    }
    v.phase = p.phase;
    v.gain = p.gain < 1e-18f ? 0.0f : p.gain;
    v.pitch = p.pitch;
    v.left = p.left;
    v.right = p.right;
    return;
  }
#endif
  for (int i = 0; i < frames; ++i) {
    v.gain += (tg - v.gain) * smooth_;
    v.pitch += (p_clamped - v.pitch) * smooth_;
    v.left += (tl - v.left) * smooth_;
    v.right += (tr - v.right) * smooth_;
    if (v.gain > 1e-5f) {
      const size_t k = size_t(v.phase);
      const double frac = v.phase - double(k);
      const float a = pcm->sample_at(k % n);
      const float b = pcm->sample_at((k + 1) % n);
      const float s = (a + (b - a) * float(frac)) * v.gain;
      if (std::isfinite(s)) {
        bus[2 * i] += s * v.left;
        bus[2 * i + 1] += s * v.right;
      }
    }
    v.phase += double(v.pitch) * rate_ratio;
    if (v.phase >= double(n)) v.phase = std::fmod(v.phase, double(n));
  }
  if (v.gain < 1e-18f) v.gain = 0.0f;
}

void SfxEngine::mix_loop_mono(LoopVoice& v, SfxSoundId id, float target_gain, float target_pitch, float* mono_out,
                              int frames) {
  const size_t idx = size_t(id);
  const PcmSample* pcm = idx < samples_.size() ? samples_[idx] : nullptr;
  const float tg = sfx_safe_clamp(target_gain, 0.0f, 4.0f, 0.0f);
  if (!std::isfinite(v.gain) || v.gain < 0.0f) v.gain = 0.0f;
  if (!std::isfinite(v.pitch) || v.pitch < 0.25f) v.pitch = 1.0f;
  if (!std::isfinite(v.phase) || v.phase < 0.0) v.phase = 0.0;
  if (!mono_out || !pcm || pcm->empty() || (tg <= 1e-4f && v.gain <= 1e-4f)) {
    v.gain = 0.0f;
    return;
  }
  const size_t n = pcm->frame_count();
  const double rate_ratio = double(std::max(1, pcm->rate)) / double(rate_);
  const float p_clamped = sfx_safe_clamp(target_pitch, 0.25f, 4.0f, 1.0f);
#if defined(SHIFT_HAVE_X64_ASM) || defined(SHIFT_HAVE_ARM64_ASM)
  if (fh1::use_asm_kernels() && frames > 0 && n > 0 && n < 0x7FFFFFF0ull) {
    const float one_m = 1.0f - smooth_;
    const float one_m2 = one_m * one_m;
    const float one_m4 = one_m2 * one_m2;
    MixLoopParams p{};
    p.pcm = !pcm->data.empty() ? static_cast<const void*>(pcm->data.data()) : static_cast<const void*>(pcm->s16.data());
    p.out_bus = mono_out;
    p.pcm_len = uint64_t(n);
    p.phase = v.phase;
    p.rate_ratio = rate_ratio;
    p.frames = frames;
    p.is_mono = 1;
    p.gain = v.gain;
    p.target_gain = tg;
    p.pitch = v.pitch;
    p.target_pitch = p_clamped;
    p.left = 1.0f;
    p.target_left = 1.0f;
    p.right = 1.0f;
    p.target_right = 1.0f;
    p.smooth = smooth_;
    p.smooth8 = 1.0f - one_m4 * one_m4;
    if (!pcm->data.empty()) {
#if defined(SHIFT_HAVE_X64_ASM)
      shift_mix_loop_f32_avx2(&p);
#else
      shift_mix_loop_f32_neon(&p);
#endif
    } else {
#if defined(SHIFT_HAVE_X64_ASM)
      shift_mix_loop_s16_avx2(&p);
#else
      shift_mix_loop_s16_neon(&p);
#endif
    }
    v.phase = p.phase;
    v.gain = p.gain < 1e-18f ? 0.0f : p.gain;
    v.pitch = p.pitch;
    return;
  }
#endif
  for (int i = 0; i < frames; ++i) {
    v.gain += (tg - v.gain) * smooth_;
    v.pitch += (p_clamped - v.pitch) * smooth_;
    if (v.gain > 1e-5f) {
      const size_t k = size_t(v.phase);
      const double frac = v.phase - double(k);
      const float a = pcm->sample_at(k % n);
      const float b = pcm->sample_at((k + 1) % n);
      const float s = (a + (b - a) * float(frac)) * v.gain;
      if (std::isfinite(s)) mono_out[i] += s;
    }
    v.phase += double(v.pitch) * rate_ratio;
    if (v.phase >= double(n)) v.phase = std::fmod(v.phase, double(n));
  }
  if (v.gain < 1e-18f) v.gain = 0.0f;
}

}  // namespace audio
