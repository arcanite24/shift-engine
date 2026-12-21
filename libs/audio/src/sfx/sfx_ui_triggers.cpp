// UI cue/sample triggers and procedural firework burst spawner for SfxEngine.
#include "sfx/sfx_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace audio {
namespace {

struct UiCueEntry {
  UiCue cue;
  SfxSoundId primary;
  SfxSoundId fallback;
  SfxSoundId fallback2;
  float gain;
};

constexpr UiCueEntry kUiCueTable[] = {
    {UiCue::kAccept, SfxSoundId::kUiAccept, SfxSoundId::kUiAccept, SfxSoundId::kCount, 0.70f},
    {UiCue::kCancel, SfxSoundId::kUiCancel, SfxSoundId::kUiCancel, SfxSoundId::kCount, 0.70f},
    {UiCue::kMove, SfxSoundId::kUiMove, SfxSoundId::kUiMove, SfxSoundId::kCount, 0.45f},
    {UiCue::kError, SfxSoundId::kUiError, SfxSoundId::kUiError, SfxSoundId::kCount, 0.70f},
    {UiCue::kMenuOpen, SfxSoundId::kUiMenuOpen, SfxSoundId::kUiMenuOpen, SfxSoundId::kCount, 0.55f},
    {UiCue::kPause, SfxSoundId::kUiPause, SfxSoundId::kUiMenuOpen, SfxSoundId::kCount, 0.70f},
    {UiCue::kUnPause, SfxSoundId::kUiUnPause, SfxSoundId::kUiCancel, SfxSoundId::kCount, 0.70f},
    {UiCue::kVscroll, SfxSoundId::kUiVscroll, SfxSoundId::kUiMove, SfxSoundId::kCount, 0.45f},
    {UiCue::kRewindTapeStart, SfxSoundId::kRewindTapeStart, SfxSoundId::kRewindTapeStart, SfxSoundId::kCount, 0.85f},
    {UiCue::kRewindTapeStop, SfxSoundId::kRewindTapeStop, SfxSoundId::kRewindTapeStart, SfxSoundId::kCount, 0.80f},
    {UiCue::kCountdown321, SfxSoundId::kCountdown321, SfxSoundId::kCountdown321, SfxSoundId::kCount, 0.85f},
    {UiCue::kCountdownTick, SfxSoundId::kUiCountdownTick, SfxSoundId::kUiMove, SfxSoundId::kCount, 0.78f},
    {UiCue::kCountdownGo, SfxSoundId::kUiCountdownGo, SfxSoundId::kCountdown321, SfxSoundId::kCount, 0.90f},
    {UiCue::kCheckpoint, SfxSoundId::kUiCheckpoint, SfxSoundId::kUiAccept, SfxSoundId::kCount, 0.72f},
    {UiCue::kLap, SfxSoundId::kUiLap, SfxSoundId::kAchievementReward, SfxSoundId::kCount, 0.85f},
    {UiCue::kWristbandUnlock, SfxSoundId::kUiWristbandUnlock, SfxSoundId::kAchievementReward, SfxSoundId::kCount,
     0.92f},
    {UiCue::kRaceFinish, SfxSoundId::kUiRaceFinish, SfxSoundId::kAchievementReward, SfxSoundId::kCount, 0.90f},
    {UiCue::kSignSmash, SfxSoundId::kSignSmash, SfxSoundId::kSignSmash, SfxSoundId::kCount, 0.80f},
    {UiCue::kSkillAward, SfxSoundId::kUiSkillAward, SfxSoundId::kUiAccept, SfxSoundId::kCount, 0.70f},
    {UiCue::kSkillMultiplier, SfxSoundId::kUiSkillMulti, SfxSoundId::kUiSkillAward, SfxSoundId::kCount, 0.78f},
    {UiCue::kSkillBank, SfxSoundId::kUiSkillBank, SfxSoundId::kAchievementReward, SfxSoundId::kCount, 0.80f},
    {UiCue::kSkillBreak, SfxSoundId::kUiSkillBreak, SfxSoundId::kUiError, SfxSoundId::kCount, 0.75f},
    {UiCue::kRankUp, SfxSoundId::kUiRankUp, SfxSoundId::kAchievementReward, SfxSoundId::kCount, 0.88f},
    {UiCue::kAchievementReward, SfxSoundId::kAchievementReward, SfxSoundId::kSignSmash, SfxSoundId::kCount, 0.90f},
    {UiCue::kSpeedCamera, SfxSoundId::kUiSpeedCamera, SfxSoundId::kAchievementReward, SfxSoundId::kUiAccept, 0.85f},
    {UiCue::kPhotoShutter, SfxSoundId::kUiPhotoShutter, SfxSoundId::kUiAccept, SfxSoundId::kCount, 0.82f},
    {UiCue::kPurchase, SfxSoundId::kUiPurchase, SfxSoundId::kUiAccept, SfxSoundId::kCount, 0.82f},
    {UiCue::kCarAdded, SfxSoundId::kUiCarAdded, SfxSoundId::kAchievementReward, SfxSoundId::kCount, 0.85f},
    {UiCue::kH2hGo, SfxSoundId::kUiH2hGo, SfxSoundId::kUiCountdownGo, SfxSoundId::kCount, 0.85f},
    {UiCue::kH2hLoss, SfxSoundId::kUiH2hLoss, SfxSoundId::kUiSkillBreak, SfxSoundId::kCount, 0.80f},
};

}  // namespace

void SfxEngine::trigger_ui_sample(int sample, float gain, float left, float right) {
  drain_loaded();
  if (sample < 0 || sample >= kMaxUiSamples || !std::isfinite(gain)) return;
  int chosen = sample;
  bool is_countdown = false;
  if (size_t(sample) < ui_var_groups_.size()) {
    auto& vg = ui_var_groups_[size_t(sample)];
    is_countdown = vg.is_countdown;
    if (vg.count > 1) {
      float total_w = 0.0f;
      int avail = 0;
      for (int i = 0; i < vg.count; ++i) {
        const int s = vg.slots[size_t(i)];
        if (s < 0 || s >= kMaxUiSamples || !ui_samples_[size_t(s)] || ui_samples_[size_t(s)]->empty()) continue;
        if (s == vg.last_slot) continue;
        total_w += vg.weights[size_t(i)];
        ++avail;
      }
      if (avail > 0 && total_w > 0.0f) {
        float pick = float(std::uniform_real_distribution<double>(0.0, double(total_w))(rng_));
        for (int i = 0; i < vg.count; ++i) {
          const int s = vg.slots[size_t(i)];
          if (s < 0 || s >= kMaxUiSamples || !ui_samples_[size_t(s)] || ui_samples_[size_t(s)]->empty()) continue;
          if (s == vg.last_slot) continue;
          chosen = s;
          pick -= vg.weights[size_t(i)];
          if (pick <= 0.0f) break;
        }
        vg.last_slot = chosen;
      }
    }
  }
  OneShot* os =
      spawn_one_shot(SfxSoundId::kUiAccept, Bus::kUi, std::clamp(gain, 0.0f, 4.0f),
                     sfx_safe_clamp(left, 0.0f, 2.0f, 0.707f), sfx_safe_clamp(right, 0.0f, 2.0f, 0.707f), 1.0f, chosen);
  if (os && !os->stealing) os->is_countdown_ui = is_countdown;
}

void SfxEngine::play_firework_burst(float dist_m, float pan_lr, float gain) {
  drain_loaded();
  if (!std::isfinite(dist_m) || !std::isfinite(pan_lr) || !std::isfinite(gain)) return;
  const float d = std::max(0.0f, dist_m);
  const float g_in = std::clamp(gain, 0.0f, 4.0f);
  if (g_in <= 1e-4f || d > 1650.0f) return;
  const float inv_sq = 1.0f / (1.0f + (d / 180.0f) * (d / 180.0f));
  const float far_fade = (d <= 1200.0f) ? 1.0f : std::clamp((1600.0f - d) / 400.0f, 0.0f, 1.0f);
  const float eff_gain = 0.85f * g_in * inv_sq * far_fade;
  if (eff_gain <= 1e-4f) return;

  const float angle = (std::clamp(pan_lr, -1.0f, 1.0f) + 1.0f) * 0.25f * 3.14159265f;
  const float pitch = std::clamp(0.92f - d * 0.00025f, 0.65f, 1.05f);
  const SfxSoundId sid = resolve_fallback(SfxSoundId::kFireworkBurst,
                                          resolve_fallback(SfxSoundId::kBackfireLfe, SfxSoundId::kBackfirePop));
  spawn_one_shot(sid, Bus::kAmbience, eff_gain, std::cos(angle), std::sin(angle), pitch);
}

void SfxEngine::trigger_ui(UiCue cue) {
  drain_loaded();
  if (cue == UiCue::kCountdownTick) {
    for (const auto& o : one_shots_) {
      if (o.active && (o.id == SfxSoundId::kCountdown321 || (o.stealing && o.next_id == SfxSoundId::kCountdown321))) {
        return;
      }
    }
  }
  SfxSoundId id = SfxSoundId::kUiAccept;
  float gain = 0.7f;
  for (const auto& e : kUiCueTable) {
    if (e.cue != cue) continue;
    const SfxSoundId fb = (e.fallback2 != SfxSoundId::kCount) ? resolve_fallback(e.fallback, e.fallback2) : e.fallback;
    id = (e.primary == fb) ? e.primary : resolve_fallback(e.primary, fb);
    gain = e.gain;
    break;
  }
  spawn_one_shot(id, Bus::kUi, gain, 0.707f, 0.707f);
}

}  // namespace audio
