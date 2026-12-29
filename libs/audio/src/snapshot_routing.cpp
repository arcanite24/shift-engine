#include "audio/snapshot_routing.h"

#include <algorithm>
#include <cmath>

#include "audio/audio_engine.h"
#include "audio/vfs_audio_bridge.h"
#include "audio/xml.h"

namespace audio {

void RetailMixLevels::load(const std::filesystem::path& game_root) {
  XmlNode config;
  std::string xml = io_read_text(game_root / "media/audio/AudioEngineConfig.xml");
  if (xml.empty() || !parse_xml(xml, config, nullptr)) return;
  player = float(config.number("gamePlayerEngine", player));
  opponent = float(config.number("gameOpponentEngine", opponent));
  tyre = float(config.number("gameTire", tyre));
  collision = float(config.number("gameCollision", collision));
  wind = float(config.number("gameCarWind", wind));
  active_aero = float(config.number("gameActiveAero", active_aero));
  ambience = float(config.number("gameAmbient", ambience));
  if (!config.has("gameAmbient") && config.has("gameAmbientStatic")) {
    ambience = float(config.number("gameAmbientStatic", ambience));
  }
  music = float(config.number("gameMusic", music));
  speech_music = float(config.number("musicModifierDuringSpeech", speech_music));
  speech_engine = float(config.number("engineModifierDuringSpeech", speech_engine));
  speech_fade = float(config.number("speechFadeDuration", speech_fade));
  ambience_dynamic = float(config.number("gameAmbientDynamic", ambience_dynamic));
  xml = io_read_text(game_root / "media/audio/321VolumeConfig.xml");
  if (xml.empty() || !parse_xml(xml, config, nullptr)) return;
  if (const auto* shot = config.child("Shot")) {
    constexpr std::pair<Bus, const char*> fields[] = {
        {Bus::kTyres, "tireVolume"},
        {Bus::kTransmission, "transmissionVolume"},
        {Bus::kTurbo, "turboVolume"},
        {Bus::kSupercharger, "superChargerVolume"},
        {Bus::kSuspension, "suspensionVolume"},
        {Bus::kWind, "carWindVolume"},
        {Bus::kCollision, "collisionVolume"},
        {Bus::kAmbience, "ambientVolume"},
        {Bus::kOtherCars, "opponentVolume"},
    };
    for (const auto& [bus, attr] : fields) countdown[int(bus)] = float(shot->number(attr, 1.0));
  }
}

void RetailMixLevels::load_for_title(const std::filesystem::path& game_root, std::string_view game_id) {
  load(game_root);
  if (game_id == "fh1" || game_id == "fh2") {
    // Retail FH1 and FH2 share identical AudioEngineConfig.xml & AudioMixerSnapshots.xml schemas;
    // live mix comes solely from AudioMixerSnapshots.xml / guest CAudioDynamics category gains.
    player = kPlayerReference;
    opponent = 1.0f;
    tyre = 1.0f;
    collision = 1.0f;
    wind = 1.0f;
    active_aero = 1.0f;
    ambience = 1.0f;
    ambience_dynamic = 1.0f;
    music = kMusicReference;
    driving_bed_gain = 1.0f;
  } else {
    driving_bed_gain = 1.0f;
  }
}

float RetailMixLevels::scale(Bus bus, std::string_view gameplay) const {
  // EnginePlayer and external radio PCM use their own source levels. Apply only deviations from the retail reference.
  const bool driving = gameplay == "FreeRoam" || gameplay == "Race" || gameplay == "PreEvent" ||
                       gameplay == "RaceEncounter" || gameplay == "UIExterior";
  const float bed_gain = driving ? driving_bed_gain : 1.0f;
  switch (bus) {
    case Bus::kEngine:
      return (player / kPlayerReference) * bed_gain;
    case Bus::kOtherCars:
      return opponent;
    case Bus::kTyres:
      return tyre;
    case Bus::kCollision:
      return collision;
    case Bus::kWind:
      return wind;
    case Bus::kAmbience:
      return ambience * bed_gain;
    case Bus::kMusic:
      return music / kMusicReference;
    default:
      return 1.0f;
  }
}

std::filesystem::path find_track_audio_bank(const std::filesystem::path& game_root, std::string_view track,
                                            std::string_view bank) {
  const auto audio = game_root / "media/audio";
  for (const auto& dir : {audio / "tracks" / track, audio / "ambience", audio / "Ambience"}) {
    const auto path = dir / bank;
    if (std::filesystem::is_regular_file(path)) return path;
  }
  return {};
}

bool countdown_dsp_active(const GlobalDspConfig& config, double sequence_s) {
  return sequence_s >= config.countdown_start_s &&
         sequence_s <= std::max(config.countdown_end_s, config.countdown_start_s + 0.1f);
}

float apply_radio_duck(float* stereo, size_t frames, float gain, bool speaking, const RadioLevels& levels, int rate) {
  const float floor = float(std::clamp(levels.duck, 0.0, 1.0));
  const float step = (1.0f - floor) / float(std::max(0.01, speaking ? levels.duck_down : levels.duck_up) * rate);
  for (size_t i = 0; i < frames; ++i) {
    gain = speaking ? std::max(floor, gain - step) : std::min(1.0f, gain + step);
    stereo[2 * i] *= gain;
    stereo[2 * i + 1] *= gain;
  }
  return gain;
}

void mix_quad_bed(const float* bed, size_t frames, size_t& cursor, float& gain, float target, float* stereo,
                  size_t out_frames) {
  for (size_t i = 0; i < out_frames; ++i) {
    gain += (target - gain) * 0.002f;
    const size_t offset = 2 * (cursor++ % frames);
    stereo[2 * i] += bed[offset] * gain;
    stereo[2 * i + 1] += bed[offset + 1] * gain;
  }
}

void AudioEngine::set_external_buses(ExternalBusFn fn, void* ctx, const RetailMixLevels* levels) {
  external_bus_fn_ = fn;
  external_bus_ctx_ = ctx;
  external_mix_levels_ = levels;
  if (!use_matrix_ && levels) {
    Snapshot speech;
    speech.name = "Speech";
    speech.dest[int(Bus::kMusic)] = levels->speech_music;
    speech.dest[int(Bus::kEngine)] = levels->speech_engine;
    speech.fade = speech.return_fade = levels->speech_fade;
    snap_dialog_duck_ = mixer_.snapshots().add(std::move(speech));
  }
}

void AudioEngine::apply_music_highpass(float* stereo, int frames) {
  // DynamicsData MusicHighpass (SPEC-AUDIO-EVENTS Part 3): smooth 1-pole HPF
  // on Bus::kMusic while AverageSpeedEnter is active in SnapshotGroup::kSpeedZones.
  // fadeinrate / fadeoutrate are linear mix slew rates per second (3.0 / 33.0 s^-1).
  if (use_matrix_) {
    const auto& dyn = matrix_.dynamics();
    const bool hp_active = matrix_.active_name(SnapshotGroup::kSpeedZones) == "AverageSpeedEnter";
    const float target_mix = hp_active ? 1.0f : 0.0f;
    if (target_mix > 1e-4f || music_hp_mix_ > 1e-4f) {
      const float rate_per_s = std::max(0.05f, hp_active ? dyn.music_hp_fadein : dyn.music_hp_fadeout);
      const float mix_step = rate_per_s / float(rate_);
      const float fc = std::clamp(dyn.music_hp_cutoff, 20.0f, 4000.0f);
      const float rc = 1.0f / (2.0f * 3.14159265f * fc);
      const float alpha = rc / (rc + 1.0f / float(rate_));
      for (int i = 0; i < frames; ++i) {
        music_hp_mix_ = target_mix > music_hp_mix_ ? std::min(target_mix, music_hp_mix_ + mix_step)
                                                   : std::max(target_mix, music_hp_mix_ - mix_step);
        for (int ch = 0; ch < 2; ++ch) {
          const float sample = stereo[2 * size_t(i) + size_t(ch)];
          const float x = std::isfinite(sample) ? sample : 0.0f;
          float y = alpha * (music_hp_prev_out_[ch] + x - music_hp_prev_in_[ch]);
          if (!std::isfinite(y) || std::fabs(y) < 1e-20f) y = 0.0f;
          music_hp_prev_in_[ch] = x;
          music_hp_prev_out_[ch] = y;
          stereo[2 * size_t(i) + size_t(ch)] = x + (y - x) * music_hp_mix_;
        }
      }
    }
  }
}

float AudioEngine::external_mix_scale(Bus bus, bool dynamic_ambience) const {
  if (!external_mix_levels_ || matrix_.auth_mix_active()) return 1.0f;
  const auto& levels = *external_mix_levels_;
  const auto gameplay = matrix_.active_name(SnapshotGroup::kGameplay);
  float gain = dynamic_ambience ? levels.ambience_dynamic : levels.scale(bus, gameplay);
  if (car_dsp_mode_ == CarDspMode::kCountdown) gain *= levels.countdown[int(bus)];
  return gain;
}

bool AudioEngine::mix_external_bus(Bus bus, const float*& input, int frames) {
  if (!external_bus_fn_) return false;
  float* out = bus_bufs_[int(bus)].data();
  if (!input) std::fill_n(out, 2 * size_t(frames), 0.0f);
  if (bus == Bus::kVo) {
    float* dj = pa_scratch_buf_.data();
    std::fill_n(dj, 2 * size_t(frames), 0.0f);
    if (!external_bus_fn_(external_bus_ctx_, bus, dj, frames)) return false;
    const float level = use_matrix_ ? matrix_.gain(Category::kDJModifier) : 1.0f;
    for (size_t i = 0; i < 2 * size_t(frames); ++i) out[i] += dj[i] * level;
  } else if (!external_bus_fn_(external_bus_ctx_, bus, out, frames)) {
    return false;
  }
  input = out;
  return true;
}

void AudioEngine::render_offline(float* out, int frames) {
  int done = 0;
  while (done < frames) {
    const int n = std::min(frames - done, 4096);
    render_block(out + size_t(done) * 2, n);
    done += n;
  }
}

}  // namespace audio
