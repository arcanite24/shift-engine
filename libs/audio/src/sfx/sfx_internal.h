// Internal helpers and decomposed subsystem operations for audio::SfxEngine.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "audio/sfx_engine.h"

namespace audio {

inline float sfx_safe_clamp(float v, float lo, float hi, float fallback = 0.0f) {
  return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}

inline std::string_view sfx_fixed_cstr(const char* buf, size_t cap) noexcept {
  size_t n = 0;
  while (n < cap && buf[n] != '\0') ++n;
  return std::string_view(buf, n);
}

inline constexpr float kSfxTyreEventLevel = 1.55f;
// Retail FM3 has no AudioMixerSnapshots.xml (Bus::kTyres = 1.0 vs FH1 <Tire destvolume="0.30"/>),
// Tires.fev speaker_level = 0.7071 vs FH1 1.0, and kEngineMaster = 0.60 vs FH1 1.20 * 0.35 = 0.42:
// 1.55 * 0.30 * 0.70710678 * (0.60 / 0.42) = 0.4697f -> 0.47f.
inline constexpr float kFm3TyreEventLevel = 0.47f;
inline constexpr float kSfxOffRoadSkidScale = 0.81f;

struct SfxCamSubAcoustics {
  float pan_l[4];
  float pan_r[4];
  float front_tyre;
  float rear_tyre;
  float wind_scale;
  float exh_prox;
};

struct SfxRenderCtx {
  const VehicleAudioState& st;
  float* const* buses = nullptr;
  int frames = 0;
  double dt = 0.0;
  double prev_time_s = 0.0;
  bool sim_live = true;
  EnginePlayer* focus_engine = nullptr;
  float* lfe_out = nullptr;
  float view_wind = 1.0f;
  float view_tyre = 1.0f;
  float view_trans = 1.0f;
  float view_turbo = 1.0f;
  float view_sc = 1.0f;
  float view_backfire = 1.0f;
  float view_burble = 1.0f;
  float view_susp = 1.0f;
  float view_amb = 1.0f;
  float view_other = 1.0f;
  float view_damage = 1.0f;
  float view_exh_noise = 1.0f;
  float view_ev = 1.0f;
  float view_lfe = 1.0f;
  float view_refl = 1.0f;
  SfxCamSubAcoustics cam_ac{};
};

void sfx_lower_decoder_thread_priority();
uint8_t sfx_one_shot_priority(SfxSoundId id);
bool sfx_synthesize_fallback(SfxSoundId id, int rate, PcmSample& out);

bool sfx_read_cached(const std::filesystem::path& p, PcmSample& out);
void sfx_write_cached(const std::filesystem::path& p, const PcmSample& s);
bool sfx_read_cached_stereo(const std::filesystem::path& p, PcmSample& out_l, PcmSample& out_r);
void sfx_write_cached_stereo(const std::filesystem::path& p, const PcmSample& sl, const PcmSample& sr);
bool sfx_read_prebaked(const std::filesystem::path& cache_dir, const std::filesystem::path& game_root,
                       const std::string& stem_low, uint32_t subsound, PcmSample& out);

bool sfx_resolve_event_sample(const FevProject& proj, std::string_view event_path, std::filesystem::path& bank_out,
                              uint32_t& subsound_out);
std::vector<std::pair<std::filesystem::path, uint32_t>> sfx_resolve_event_samples(const FevProject& proj,
                                                                                  std::string_view event_path,
                                                                                  size_t max_count);
bool sfx_decode_fsb_subsound(const std::filesystem::path& bank_path, uint32_t subsound,
                             const std::filesystem::path& ffmpeg, const std::filesystem::path& temp_dir,
                             PcmSample& out);
bool sfx_decode_fsb_subsound_preserve_stereo(const std::filesystem::path& bank_path, uint32_t subsound,
                                             const std::filesystem::path& ffmpeg, const std::filesystem::path& temp_dir,
                                             PcmSample& out_l, PcmSample& out_r);

struct SfxCollisionParams {
  float mph = 0.0f;
  float car_mph = 0.0f;
  float mom_diff = 0.0f;
  float brk_state = 0.0f;
  float intensity = 0.0f;
  float pl = 0.707f;
  float pr = 0.707f;
  float dist = 0.0f;
  float lfe_dist = 0.0f;
  float impact_dist = 0.0f;
  float atten = 1.0f;
  float pitch_var = 1.0f;
};

struct SfxEngineOps {
  using DecodeJob = SfxEngine::DecodeJob;
  using LoadedSample = SfxEngine::LoadedSample;
  using EventLoop = SfxEngine::EventLoop;
  using ImpactEvent = SfxEngine::ImpactEvent;
  using TyreLod2Def = SfxEngine::TyreLod2Def;
  using EvParam = SfxEngine::EvParam;
  using OneShot = SfxEngine::OneShot;
  using OtherCarSlot = SfxEngine::PersistentOtherVoice;
  static constexpr int kMaxEventSamples = SfxEngine::kMaxEventSamples;

  struct EventSlotAllocator {
    std::vector<std::pair<std::filesystem::path, uint32_t>> slots;
    std::vector<DecodeJob>& jobs;

    int slot_of(const std::filesystem::path& bank, uint32_t sub) {
      for (size_t i = 0; i < slots.size(); ++i) {
        if (slots[i].first == bank && slots[i].second == sub) return int(i);
      }
      if (slots.size() >= size_t(kMaxEventSamples)) return -1;
      slots.emplace_back(bank, sub);
      DecodeJob j;
      j.bank_path = bank;
      j.subsound = sub;
      j.ev = int(slots.size() - 1);
      jobs.push_back(j);
      return j.ev;
    }
  };

  static void load_core_vehicle_banks(const std::filesystem::path& audio_dir, std::vector<DecodeJob>& jobs);
  static void load_ev_exh_and_damage(SfxEngine& eng, const std::filesystem::path& audio_dir,
                                     std::vector<DecodeJob>& jobs);
  static void bind_vehicle_subsystems(SfxEngine& eng, const std::filesystem::path& audio_dir, EventSlotAllocator& alloc,
                                      int& next_flange, int max_flange);
  static void load_all_event_loops(SfxEngine& eng, const std::filesystem::path& audio_dir,
                                   std::vector<DecodeJob>& jobs);
  static void load_collisions_and_glass(const SfxEngine& eng, const std::filesystem::path& audio_dir,
                                        std::vector<DecodeJob>& jobs);
  static void build_ui_catalog_jobs(SfxEngine& eng, const std::filesystem::path& audio_dir, const FevProject& ui_fev,
                                    std::vector<DecodeJob>& ui_jobs);
  static void load_ui_and_hub_banks(SfxEngine& eng, const std::filesystem::path& audio_dir,
                                    std::vector<DecodeJob>& jobs, std::vector<DecodeJob>& ui_jobs);
  static void load_burble_and_opponents(const std::filesystem::path& audio_dir, const std::string& burble_bank,
                                        std::vector<DecodeJob>& jobs);
  static void load_showcase_banks(const std::filesystem::path& audio_dir, std::vector<DecodeJob>& jobs);

  static void dispatch_smash_collision(SfxEngine& eng, const CollisionHit& hit, const SfxCollisionParams& cp);
  static void dispatch_solid_collision(SfxEngine& eng, const CollisionHit& hit, const VehicleAudioState& st,
                                       const SfxCollisionParams& cp);

  static void run_event_spawns(SfxEngine& eng, EventLoop& el, const FevInstanceLevel* lv, int n, float gain,
                               float ev_pitch, float eff_left, float eff_right, int frames);
  static void mix_event_with_dsp(SfxEngine& eng, EventLoop& el, const float* raw, size_t np, const float* tg,
                                 const float* tp, float eff_left, float eff_right, float* bus, int frames);

  static SfxSoundId roll_for_surface(const SfxEngine& eng, bool rally_mode, uint8_t sgrp);
  static SfxSoundId skid_for_surface(const SfxEngine& eng, bool rally_mode, uint8_t sgrp);

  static void render_wind(SfxEngine& eng, const SfxRenderCtx& ctx);
  static void render_wheel_surface_change(SfxEngine& eng, const SfxRenderCtx& ctx, int w, float pl, float pr,
                                          float axle_scale);
  static void render_wheel_suspension(SfxEngine& eng, const SfxRenderCtx& ctx, int w, float pl, float pr,
                                      int& crest_touchdowns, float& max_crest_air);
  static void render_wheel_tyres(SfxEngine& eng, const SfxRenderCtx& ctx, int w, float pl, float pr, float axle_scale,
                                 float tire_temp, bool tyre_events_loaded, float* tyre_bus, bool wheel_active = true);
  static void render_tyres_and_suspension(SfxEngine& eng, const SfxRenderCtx& ctx);

  static void render_transmission(SfxEngine& eng, const SfxRenderCtx& ctx, float norm_rpm, float cur_thr,
                                  bool shift_rising);
  static void render_turbo_and_sc(SfxEngine& eng, const SfxRenderCtx& ctx, float cur_thr, bool rev_limiter_cut);
  static void render_lfe_and_exh(SfxEngine& eng, const SfxRenderCtx& ctx, float norm_rpm, float cur_thr);
  static void render_ev_and_damage(SfxEngine& eng, const SfxRenderCtx& ctx, float norm_rpm, float cur_thr);
  static void render_powertrain(SfxEngine& eng, const SfxRenderCtx& ctx, float& norm_rpm_out, float& cur_thr_out,
                                bool& shift_rising_out, bool& hard_liftoff_out, bool& rev_limiter_cut_out);
  static void render_backfire_and_burble(SfxEngine& eng, const SfxRenderCtx& ctx, float norm_rpm, float cur_thr,
                                         bool shift_rising, bool hard_liftoff, bool rev_limiter_cut);
  static void render_scrape_and_hub(SfxEngine& eng, const SfxRenderCtx& ctx);
  static void render_env_and_misc(SfxEngine& eng, const SfxRenderCtx& ctx, float norm_rpm, float cur_thr);

  static void assign_other_car_slots(SfxEngine& eng, const VehicleAudioState& st, const Vec3f& lp,
                                     std::array<uint32_t, VehicleAudioState::kMaxOtherCars>& eff_ids,
                                     std::array<float, VehicleAudioState::kMaxOtherCars>& car_dists,
                                     std::array<int, VehicleAudioState::kMaxOtherCars>& slot_car);
  static void fade_inactive_other_slot(SfxEngine& eng, const SfxRenderCtx& ctx, OtherCarSlot& sl, float* other_bus);
  static void render_other_car_engine(SfxEngine& eng, const SfxRenderCtx& ctx, OtherCarSlot& sl,
                                      const OtherCarAudio& car, uint32_t eff_id, float dist, float atten, float doppler,
                                      float pl, float pr, float crowd_scale, float* other_bus);
  static void render_other_car_tyres_and_whoosh(SfxEngine& eng, const SfxRenderCtx& ctx, OtherCarSlot& sl,
                                                const OtherCarAudio& car, float rx, float ry, float rz, float dist,
                                                float doppler, float pl, float pr, float* other_bus);
  static void render_other_cars(SfxEngine& eng, const SfxRenderCtx& ctx);
  static void render_showcase_and_fireworks(SfxEngine& eng, const SfxRenderCtx& ctx);
  static void render_one_shots(SfxEngine& eng, const SfxRenderCtx& ctx);
};

void sfx_partition_burble_bank(const std::filesystem::path& bpath, int burble_count, int backfire_count,
                               std::vector<SfxEngineOps::DecodeJob>& jobs);
bool sfx_jobs_contain(const std::vector<SfxEngineOps::DecodeJob>& jobs, SfxSoundId id);

}  // namespace audio
