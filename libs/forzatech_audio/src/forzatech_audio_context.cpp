// Symbol-isolated C ABI wrapper around shift-engine's native audio::FmodSessionEngine.
#include "shift/forzatech_audio_api.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "audio/audio_title_descriptor.h"
#include "audio/fm4_audio_contract.h"
#include "audio/fmod_session_engine.h"
#include "forzatech_audio_mount.h"
#include "forzatech_audio_session.h"
#include "shift/core/session_ledger.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace {

void copy_str(const std::string& s, char* dst, size_t cap) {
  if (!dst || cap == 0) return;
  const size_t n = std::min(s.size(), cap - 1);
  if (n > 0) std::memcpy(dst, s.data(), n);
  dst[n] = '\0';
}

// Retail ForzaTech normalizes wheel load into corner-weight units [0..3.0] = clamp(Fz * 4 / (m*g), 0, 3).
// Callers forwarding raw Newtons (e.g. FM3 CWheel Fz_a+Fz_b, ~1500-8000 N/wheel) otherwise peg Tires.fev
// Load envelopes to 3.0; normalized callers (FH1/FH2, <= 20.0) pass through unchanged.
void normalize_wheel_loads_for_tyres(const ShiftAudioVehicleFrame& f, float& static_weight_n, float out_load[4]) {
  float raw[4]{};
  float max_load = 0.0f;
  float load_sum = 0.0f;
  int grounded_cnt = 0;
  for (size_t i = 0; i < 4; ++i) {
    if (f.wheels[i].contact != 0u && std::isfinite(f.wheels[i].load) && f.wheels[i].load > 0.0f) {
      raw[i] = f.wheels[i].load;
      max_load = std::max(max_load, raw[i]);
      load_sum += raw[i];
      ++grounded_cnt;
    }
  }
  if (max_load <= 20.0f) {
    for (size_t i = 0; i < 4; ++i) out_load[i] = raw[i];
    return;
  }
  if (grounded_cnt == 4 && load_sum > 2000.0f) {
    static_weight_n = (static_weight_n <= 0.0f) ? load_sum : (static_weight_n + (load_sum - static_weight_n) * 0.01f);
  } else if (static_weight_n <= 0.0f && grounded_cnt > 0 && load_sum > 500.0f) {
    static_weight_n = load_sum * (4.0f / float(grounded_cnt));
  }
  const float denom = std::max(4000.0f, static_weight_n);
  for (size_t i = 0; i < 4; ++i) {
    out_load[i] = std::clamp(raw[i] * 4.0f / denom, 0.0f, 3.0f);
  }
}

}  // namespace

struct OtherEngineLoadReq {
  uint32_t car_id = 0;
  std::string media_name;
  double idle_rpm = 850.0;
  double redline_rpm = 7000.0;
};

struct ShiftAudioContext {
  shift::vfs::VirtualFileSystem vfs;
  std::unique_ptr<audio::FmodSessionEngine> session;
  std::mutex control_mutex;
  std::atomic<bool> ready{false};
  std::atomic<uint64_t> rendered_blocks{0};
  std::vector<audio::OtherCarAudio> other_scratch;
  std::string game_id;
  std::string current_car;
  int32_t next_track_zip_pri = -30;
  double last_tod_hour = -1.0;
  float raw_wheel_weight_n = 0.0f;
  std::array<int32_t, SHIFT_AUDIO_MAX_GROUPS> last_dyn_snapshots{};
  int32_t last_auth_dsp_mode = -1;
  std::unordered_map<uint32_t, std::string> queued_other_cars;
  std::mutex other_engine_mu;
  std::condition_variable other_engine_cv;
  std::deque<OtherEngineLoadReq> other_engine_queue;
  bool other_engine_stop = false;
  std::thread other_engine_thread;
  shift::forzatech_audio::LockFreePcmRing pcm_ring;
  std::atomic<uint64_t> frame_seq{0u};
  uint64_t last_recorded_stalls = 0u;
  uint64_t last_recorded_underruns = 0u;
  uint32_t sample_rate_hz = 48000u;
};

extern "C" {

SHIFT_AUDIO_API int32_t shift_audio_create(uint32_t abi_version, ShiftAudioContext** out_ctx, char* err_buf,
                                           size_t err_cap) {
  if (!out_ctx) {
    copy_str("null out_ctx", err_buf, err_cap);
    return -1;
  }
  if (abi_version != SHIFT_FORZATECH_AUDIO_ABI_VERSION) {
    copy_str("ABI version mismatch in shift_audio_create", err_buf, err_cap);
    return -2;
  }
  auto ctx = std::make_unique<ShiftAudioContext>();
  ctx->last_dyn_snapshots.fill(-1);
  ctx->session = std::make_unique<audio::FmodSessionEngine>();
  *out_ctx = ctx.release();
  return 0;
}

SHIFT_AUDIO_API void shift_audio_destroy(ShiftAudioContext* ctx) {
  if (!ctx) return;
  std::unique_ptr<ShiftAudioContext> owned(ctx);
  owned->ready.store(false, std::memory_order_release);
  {
    std::lock_guard<std::mutex> lk(owned->other_engine_mu);
    owned->other_engine_stop = true;
    owned->other_engine_queue.clear();
  }
  owned->other_engine_cv.notify_all();
  if (owned->other_engine_thread.joinable()) owned->other_engine_thread.join();
  if (owned->session) {
    owned->session->shutdown();
    owned->session.reset();
  }
}

SHIFT_AUDIO_API int32_t shift_audio_mount_and_open(ShiftAudioContext* ctx, const ShiftAudioMountDesc* desc,
                                                   char* err_buf, size_t err_cap) {
  if (!ctx || !desc || !desc->game_root || !*desc->game_root) {
    copy_str("invalid mount descriptor", err_buf, err_cap);
    return -1;
  }
  std::lock_guard<std::mutex> lock(ctx->control_mutex);
  ctx->ready.store(false, std::memory_order_release);
  std::string err;
  if (!shift::forzatech_audio::mount_audio_vfs(ctx->vfs, *desc, err)) {
    copy_str(err, err_buf, err_cap);
    return -2;
  }
  const std::string gid = shift::forzatech_audio::resolve_audio_game_id(ctx->vfs, *desc);
  ctx->game_id = gid;
  audio::AudioTitleDescriptor adesc = audio::default_audio_title_descriptor(gid);
  if (desc->world_name && *desc->world_name) {
    adesc.world_key = shift::core::lower_ascii(desc->world_name);
  } else if (!adesc.world_key.empty()) {
    (void)shift::forzatech_audio::mount_track_audio_zip(ctx->vfs, adesc.world_key, ctx->next_track_zip_pri);
    ctx->next_track_zip_pri -= 2;
  }
  const std::filesystem::path disc_root(desc->game_root);
  std::error_code cache_ec;
  const std::filesystem::path cache_dir =
      (desc->cache_dir && *desc->cache_dir)
          ? std::filesystem::path(desc->cache_dir)
          : (std::filesystem::is_directory(disc_root, cache_ec)
                 ? (disc_root / ".shift_audio_cache")
                 : (std::filesystem::temp_directory_path(cache_ec) / "shift_audio_cache"));
  const char* default_car = (gid == "fh2")
                                ? "LAM_Huracan_15"
                                : ((gid == "fm4") ? "FER_458Italia_10" : ((gid == "fm3") ? "AUD_R8_08" : "MAZ_MX5_94"));
  const std::string car_media =
      (desc->initial_car_media && *desc->initial_car_media) ? std::string(desc->initial_car_media) : default_car;
  const double idle = (desc->idle_rpm > 200.0) ? desc->idle_rpm : 850.0;
  const double red = (desc->redline_rpm > 1500.0) ? desc->redline_rpm : 7000.0;
  const std::array<float, 3> spawn{desc->spawn_pos[0], desc->spawn_pos[1], desc->spawn_pos[2]};
  audio::CarAudioUpgrades upgrades{};
  std::string note;
  if (!ctx->session->open(&ctx->vfs, disc_root, cache_dir, adesc, car_media, upgrades, idle, red, spawn, false,
                          &note)) {
    copy_str(note.empty() ? "FmodSessionEngine::open failed" : note, err_buf, err_cap);
    return -3;
  }
  ctx->current_car = car_media;
  ctx->raw_wheel_weight_n = 0.0f;
  ctx->sample_rate_hz = (desc->sample_rate >= 8000u) ? desc->sample_rate : 48000u;
  ctx->session->set_snapshot_mode(audio::AudioSnapshotMode::kFreeRoam);
  ctx->ready.store(true, std::memory_order_release);
  if (!ctx->other_engine_thread.joinable()) {
    ctx->other_engine_stop = false;
    ctx->other_engine_thread = std::thread([ctx]() {
      for (;;) {
        OtherEngineLoadReq req{};
        {
          std::unique_lock<std::mutex> lk(ctx->other_engine_mu);
          ctx->other_engine_cv.wait(lk, [&]() { return ctx->other_engine_stop || !ctx->other_engine_queue.empty(); });
          if (ctx->other_engine_stop) break;
          req = std::move(ctx->other_engine_queue.front());
          ctx->other_engine_queue.pop_front();
        }
        if (ctx->ready.load(std::memory_order_acquire) && ctx->session) {
          (void)ctx->session->set_other_car_engine(req.car_id, req.media_name, req.idle_rpm, req.redline_rpm);
        }
      }
    });
  }
  return 0;
}

SHIFT_AUDIO_API int32_t shift_audio_set_world(ShiftAudioContext* ctx, const char* world_name, const char* ribbon_name,
                                              const float spawn_pos[3]) {
  if (!ctx || !world_name || !*world_name) return -1;
  std::lock_guard<std::mutex> lock(ctx->control_mutex);
  if (!ctx->ready.load(std::memory_order_acquire) || !ctx->session) return -2;
  (void)shift::forzatech_audio::mount_track_audio_zip(ctx->vfs, world_name, ctx->next_track_zip_pri);
  ctx->next_track_zip_pri -= 2;
  const std::array<float, 3> spawn = spawn_pos ? std::array<float, 3>{spawn_pos[0], spawn_pos[1], spawn_pos[2]}
                                               : std::array<float, 3>{0.0f, 0.0f, 0.0f};
  const std::string_view rib =
      (ribbon_name && *ribbon_name) ? std::string_view(ribbon_name) : std::string_view("Ribbon_00");
  const bool ok = ctx->session->set_world(world_name, rib, spawn);
  if (!ok) {
    shift::forzatech_audio::record_audio_session_event(SHIFT_AUDIO_MISSING_REVERB_XML, world_name, "set_world_failed");
  }
  return ok ? 0 : -3;
}

SHIFT_AUDIO_API int32_t shift_audio_swap_car(ShiftAudioContext* ctx, const char* car_media, double idle_rpm,
                                             double redline_rpm, uint8_t has_turbo, uint8_t has_supercharger,
                                             char* err_buf, size_t err_cap) {
  if (!ctx || !car_media || !*car_media) return -1;
  std::lock_guard<std::mutex> lock(ctx->control_mutex);
  if (!ctx->ready.load(std::memory_order_acquire) || !ctx->session) return -2;
  if (ctx->current_car == car_media) return 0;
  audio::CarAudioUpgrades up{};
  up.turbo = has_turbo != 0u;
  up.supercharger = has_supercharger != 0u;
  const double idle = (idle_rpm > 200.0) ? idle_rpm : 850.0;
  const double red = (redline_rpm > 1500.0) ? redline_rpm : 7000.0;
  std::string note;
  if (!ctx->session->swap_car(car_media, up, idle, red, &note)) {
    shift::forzatech_audio::record_audio_session_event(SHIFT_AUDIO_MISSING_FSB_WAVE, car_media,
                                                       note.empty() ? "swap_car_failed" : note);
    copy_str(note, err_buf, err_cap);
    return -3;
  }
  ctx->current_car = car_media;
  ctx->raw_wheel_weight_n = 0.0f;
  return 0;
}

SHIFT_AUDIO_API void shift_audio_push_vehicle_frame(ShiftAudioContext* ctx, const ShiftAudioVehicleFrame* f) {
  if (!ctx || !f || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  audio::SessionVehicleFrame vf{};
  vf.position = {f->position[0], f->position[1], f->position[2]};
  vf.velocity = {f->velocity[0], f->velocity[1], f->velocity[2]};
  vf.right = {f->right[0], f->right[1], f->right[2]};
  vf.forward = {f->forward[0], f->forward[1], f->forward[2]};
  vf.rpm = f->rpm;
  vf.idle_rpm = (f->idle_rpm > 200.0) ? f->idle_rpm : 850.0;
  vf.redline_rpm = (f->redline_rpm > 1500.0) ? f->redline_rpm : 7000.0;
  vf.throttle = std::clamp(f->throttle, 0.0, 1.0);
  vf.shaped_throttle = vf.throttle;
  // Synthesize on-throttle / overrun torque balance from live throttle & RPM so
  // EnginePlayer's pos_torque / neg_torque harmonic load crossfade matches retail
  // driving load instead of staying at 0.0.
  const double rpm_norm = std::clamp((vf.rpm - vf.idle_rpm) / std::max(500.0, vf.redline_rpm - vf.idle_rpm), 0.0, 1.0);
  vf.full_torque = 1.0;
  vf.closed_torque = -1.0;
  if (f->has_engine_torque != 0u && std::isfinite(f->engine_torque)) {
    // Guest-authoritative normalized engine torque [-1..1] (ABI v8+; retires synthetic curve).
    vf.engine_torque = std::clamp(double(f->engine_torque), -1.0, 1.0);
  } else if (vf.throttle > 0.04) {
    vf.engine_torque = std::clamp(vf.throttle * (0.55 + 0.45 * rpm_norm), 0.0, 1.0);
  } else if (f->speed_mps > 2.5 && vf.rpm > vf.idle_rpm * 1.35) {
    vf.engine_torque = -std::clamp(rpm_norm * 0.85, 0.0, 1.0);
  } else {
    vf.engine_torque = 0.08;
  }
  vf.speed_mps = f->speed_mps;
  vf.gear = f->gear;
  vf.gear_ratio = (f->gear_ratio > 0.05f) ? double(f->gear_ratio)
                                          : ((f->gear >= 1 && f->gear <= 8) ? (3.6 / double(f->gear)) : 0.0);
  vf.clutch = (f->clutch_pos >= 0.0f && f->clutch_pos <= 1.0f && (f->clutch_pos > 0.0f || f->gear != 0))
                  ? double(1.0f - f->clutch_pos)
                  : ((f->gear == 0 || f->shifting != 0u) ? 0.0 : 1.0);
  vf.shifting = f->shifting != 0u;
  vf.has_turbo = f->has_turbo != 0u;
  vf.has_supercharger = f->has_supercharger != 0u;
  vf.turbo_psi = std::max(0.0f, f->turbo_psi);
  vf.turbo_norm_rpm = std::clamp(f->turbo_norm_rpm, 0.0f, 1.3f);
  vf.bov_open = f->bov_open != 0u;
  vf.supercharger_norm_rpm = std::clamp(f->supercharger_norm_rpm, 0.0f, 1.3f);
  vf.sc_is_centrifugal = f->sc_is_centrifugal != 0u;
  vf.top_speed_mph = (f->top_speed_mph > 40.0f) ? f->top_speed_mph : 215.0f;
  vf.camera_view = f->camera_view ? f->camera_view : (f->is_cockpit ? 1u : 0u);
  vf.in_race = f->in_race != 0u;
  vf.is_electric = f->is_electric != 0u;
  vf.engine_damage = f->engine_damage;
  vf.drivetrain_damage = f->drivetrain_damage;
  vf.active_aero_deploy = f->active_aero_deploy;
  vf.has_camera_pose = f->has_camera_pose != 0u;
  if (vf.has_camera_pose) {
    vf.camera_position = {f->camera_position[0], f->camera_position[1], f->camera_position[2]};
    vf.camera_right = {f->camera_right[0], f->camera_right[1], f->camera_right[2]};
    vf.camera_forward = {f->camera_forward[0], f->camera_forward[1], f->camera_forward[2]};
  }
  // Guest slip_ratio follows the car's forward axis, so reverse wheelspin is negative;
  // flip to travel direction so Tires.fev PeelOut (positive SlipRatio) plays when reversing.
  const float travel_dir = (f->gear < 0) ? -1.0f : 1.0f;
  float norm_load[4]{};
  normalize_wheel_loads_for_tyres(*f, ctx->raw_wheel_weight_n, norm_load);
  for (size_t i = 0; i < 4; ++i) {
    const bool contact = f->wheels[i].contact != 0u;
    const float sr = contact ? (f->wheels[i].slip_ratio * travel_dir) : 0.0f;
    const float sa = contact ? f->wheels[i].slip_angle : 0.0f;
    vf.wheels[i].slip_ratio = sr;
    vf.wheels[i].slip_angle = sa;
    vf.wheels[i].slip_combined = std::hypot(sr, sa);
    vf.wheels[i].wheel_rpm = f->wheels[i].wheel_rpm;
    vf.wheels[i].load = norm_load[i];
    vf.wheels[i].bottom_out_force = std::max(0.0f, f->wheels[i].bottom_out_force);
    vf.wheels[i].susp_vel = f->wheels[i].susp_vel;
    vf.wheels[i].surface_group = f->wheels[i].surface_group;
    vf.wheels[i].surface_index = f->wheels[i].surface_index;
  }
  ctx->session->push_vehicle_frame(vf);
  const uint64_t seq = ctx->frame_seq.fetch_add(1u, std::memory_order_relaxed) + 1u;
  if (shift::core::audio_session_ledger().enabled()) {
    shift::core::audio_session_ledger().set_frame_context(seq, f->position, 0);
  }
  if (std::isfinite(f->time_of_day_hours) && std::fabs(double(f->time_of_day_hours) - ctx->last_tod_hour) > 0.05) {
    ctx->session->set_radio_time_of_day(double(f->time_of_day_hours));
    ctx->last_tod_hour = double(f->time_of_day_hours);
  }
}

SHIFT_AUDIO_API void shift_audio_push_other_cars(ShiftAudioContext* ctx, const ShiftAudioOtherCar* cars,
                                                 uint32_t count) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  const uint32_t n = std::min(count, 32u);
  ctx->other_scratch.resize(n);
  for (uint32_t i = 0; i < n; ++i) {
    auto& dst = ctx->other_scratch[i];
    const auto& src = cars[i];
    dst = {};
    dst.active = true;
    dst.is_traffic = src.is_traffic != 0u;
    dst.car_id = src.car_id;
    dst.pos = {src.position[0], src.position[1], src.position[2]};
    dst.vel = {src.velocity[0], src.velocity[1], src.velocity[2]};
    dst.rpm = src.rpm;
    dst.speed_mph = src.speed_mph;
    dst.throttle = src.throttle;
    dst.slip = src.slip;
    dst.archetype = src.archetype;
    dst.surface_group = src.surface_group;
    if (src.media_name[0] != '\0' && src.car_id != 0u) {
      std::string_view mv(src.media_name, strnlen(src.media_name, sizeof(src.media_name)));
      auto it = ctx->queued_other_cars.find(src.car_id);
      if (it == ctx->queued_other_cars.end() || it->second != mv) {
        if (ctx->queued_other_cars.size() >= 32u) ctx->queued_other_cars.clear();
        ctx->queued_other_cars[src.car_id] = std::string(mv);
        {
          std::lock_guard<std::mutex> lk(ctx->other_engine_mu);
          if (ctx->other_engine_queue.size() < 24u) {
            ctx->other_engine_queue.push_back(
                OtherEngineLoadReq{src.car_id, std::string(mv), src.idle_rpm > 200.0f ? double(src.idle_rpm) : 850.0,
                                   src.redline_rpm > 1500.0f ? double(src.redline_rpm) : 7000.0});
          }
        }
        ctx->other_engine_cv.notify_one();
      }
    }
  }
  ctx->session->push_other_cars(ctx->other_scratch);
}

SHIFT_AUDIO_API void shift_audio_set_snapshot_mode(ShiftAudioContext* ctx, uint32_t mode) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  if (mode <= uint32_t(audio::AudioSnapshotMode::kVideo)) {
    ctx->session->set_snapshot_mode(static_cast<audio::AudioSnapshotMode>(mode));
    ctx->last_dyn_snapshots[2] = -1;
  }
}

SHIFT_AUDIO_API void shift_audio_set_race_audio_state(ShiftAudioContext* ctx, int32_t race_mode,
                                                      int32_t countdown_stage, int32_t race_kind, double sequence_s) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  const auto kind =
      (race_kind >= 0 && race_kind <= 2) ? static_cast<audio::UiRaceKind>(race_kind) : audio::UiRaceKind::kFestival;
  ctx->session->set_race_audio_state(race_mode, countdown_stage, kind, sequence_s);
}

SHIFT_AUDIO_API void shift_audio_set_master_gain(ShiftAudioContext* ctx, float gain) {
  if (!ctx || !ctx->session) return;
  ctx->session->set_master_gain(std::clamp(gain, 0.0f, 2.0f));
}

SHIFT_AUDIO_API void shift_audio_set_bus_gains(ShiftAudioContext* ctx, float engine, float opponents, float tyres,
                                               float wind, float ambience, float music) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->set_engine_gain(std::clamp(engine, 0.0f, 2.0f));
  ctx->session->set_mix_bus_gain(audio::Bus::kOtherCars, std::clamp(opponents, 0.0f, 2.0f));
  ctx->session->set_mix_bus_gain(audio::Bus::kTyres, std::clamp(tyres, 0.0f, 2.0f));
  ctx->session->set_mix_bus_gain(audio::Bus::kWind, std::clamp(wind, 0.0f, 2.0f));
  ctx->session->set_mix_bus_gain(audio::Bus::kAmbience, std::clamp(ambience, 0.0f, 2.0f));
  ctx->session->set_music_gain(std::clamp(music, 0.0f, 1.5f));
}

SHIFT_AUDIO_API void shift_audio_set_full_dynamic_range(ShiftAudioContext* ctx, uint8_t on) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->set_full_dynamic_range(on != 0u);
}

SHIFT_AUDIO_API void shift_audio_radio_press(ShiftAudioContext* ctx, int32_t dir) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->radio_press(dir);
}

SHIFT_AUDIO_API void shift_audio_radio_select(ShiftAudioContext* ctx, int32_t station, uint8_t user_change) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->radio_select(station, user_change != 0u);
}

SHIFT_AUDIO_API int32_t shift_audio_radio_select_track(ShiftAudioContext* ctx, int32_t station, const char* track_key,
                                                       int32_t track_index, uint32_t position_ms, uint8_t user_change) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return -1;
  const std::string_view key = (track_key && *track_key) ? std::string_view(track_key) : std::string_view{};
  const bool ok = ctx->session->radio_select_track(station, key, track_index, position_ms, user_change != 0u);
  if (!ok && !key.empty()) {
    shift::forzatech_audio::record_audio_session_event(SHIFT_AUDIO_MISSING_XMA_MUSIC, key, "radio_select_track_failed");
  }
  return ok ? 0 : -2;
}

SHIFT_AUDIO_API void shift_audio_set_radio_off(ShiftAudioContext* ctx, uint8_t off) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->set_radio_off(off != 0u);
}

SHIFT_AUDIO_API void shift_audio_trigger_ui(ShiftAudioContext* ctx, uint32_t cue) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->trigger_ui(static_cast<audio::UiCue>(cue));
}

SHIFT_AUDIO_API void shift_audio_play_ui_event(ShiftAudioContext* ctx, const char* play_name, const char* scene,
                                               float gain) {
  if (!ctx || !play_name || !*play_name || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->play_ui_event(play_name, scene ? std::string_view(scene) : std::string_view{},
                              std::clamp(gain, 0.0f, 2.0f));
}

SHIFT_AUDIO_API void shift_audio_trigger_vo(ShiftAudioContext* ctx, const char* trigger_id, uint8_t interrupt,
                                            int32_t variant) {
  if (!ctx || !trigger_id || !*trigger_id || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->trigger_vo(trigger_id, interrupt != 0u, variant);
}

SHIFT_AUDIO_API void shift_audio_trigger_satnav(ShiftAudioContext* ctx, uint32_t cue_id) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->trigger_satnav(static_cast<audio::SatNavCue>(cue_id));
}

SHIFT_AUDIO_API void shift_audio_trigger_freeroam_stinger(ShiftAudioContext* ctx, uint32_t kind) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->trigger_freeroam_stinger(static_cast<audio::FreeroamStinger>(kind));
}

SHIFT_AUDIO_API void shift_audio_set_homespace_mode(ShiftAudioContext* ctx, int32_t mode) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->set_homespace_mode(std::clamp(mode, 0, 3));
}

SHIFT_AUDIO_API void shift_audio_set_rewinding(ShiftAudioContext* ctx, uint8_t active) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->set_rewinding(active != 0u);
}

SHIFT_AUDIO_API void shift_audio_radio_trigger(ShiftAudioContext* ctx, uint32_t kind, const char* gameplay_event) {
  if (!ctx || !gameplay_event || !*gameplay_event || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) {
    return;
  }
  if (kind == 0u) {
    ctx->session->radio_trigger_immediate(gameplay_event);
  } else if (kind == 1u) {
    ctx->session->radio_trigger_special(gameplay_event);
  } else {
    ctx->session->radio_trigger_festival_update(gameplay_event);
  }
}

SHIFT_AUDIO_API void shift_audio_trigger_collision(ShiftAudioContext* ctx, float rel_speed_mps, const float pos[3],
                                                   uint8_t is_car_on_car, uint8_t is_break, int16_t surface_type_index,
                                                   const char* prop_stem) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  audio::CollisionHit hit{};
  hit.rel_speed_mps = std::max(0.0f, rel_speed_mps);
  if (pos) hit.pos = {pos[0], pos[1], pos[2]};
  hit.is_car_on_car = is_car_on_car != 0u;
  hit.is_break = is_break != 0u;
  hit.surface_hint = is_car_on_car ? 1u : 0u;
  hit.surface_type_index = surface_type_index;
  if (prop_stem && *prop_stem) {
    const std::string lo = shift::core::lower_ascii(prop_stem);
    const size_t n = std::min(lo.size(), hit.prop_stem.size() - 1u);
    std::memcpy(hit.prop_stem.data(), lo.data(), n);
    hit.prop_stem[n] = '\0';
  }
  ctx->session->audio_engine().trigger_collision(hit);
}

SHIFT_AUDIO_API void shift_audio_trigger_landing(ShiftAudioContext* ctx, float impact_speed_mps, float air_time_s,
                                                 const float pos[3], uint8_t surface_hint) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  audio::LandingHit hit{};
  hit.impact_speed_mps = std::max(0.0f, impact_speed_mps);
  hit.air_time_s = std::max(0.0f, air_time_s);
  if (pos) hit.pos = {pos[0], pos[1], pos[2]};
  hit.surface_hint = surface_hint;
  ctx->session->audio_engine().trigger_landing(hit);
}

SHIFT_AUDIO_API void shift_audio_sync_dynamics_snapshots(ShiftAudioContext* ctx, const int32_t group_snapshot_ids[9]) {
  if (!ctx || !group_snapshot_ids || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  auto& ae = ctx->session->audio_engine();
  if (!ae.has_snapshot_matrix()) return;
  for (size_t g = 0; g < 9u; ++g) {
    const int32_t sid = group_snapshot_ids[g];
    if (sid < 0 || sid >= 64 || sid == ctx->last_dyn_snapshots[g]) continue;
    ctx->last_dyn_snapshots[g] = sid;
    ae.activate_matrix_snapshot_idx(sid);
  }
}

SHIFT_AUDIO_API void shift_audio_sync_auth_mix(ShiftAudioContext* ctx, const ShiftAudioAuthMixDesc* mix) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  auto& ae = ctx->session->audio_engine();
  if (!mix || !mix->valid) {
    ae.clear_auth_category_gains();
    ctx->last_auth_dsp_mode = -1;
    return;
  }
  const size_t n_cats = std::min<size_t>(mix->category_count ? mix->category_count : SHIFT_AUDIO_CATEGORY_COUNT,
                                         SHIFT_AUDIO_MAX_CATEGORIES);
  if (ctx->game_id == "fm4" &&
      (n_cats == audio::kFm4AudioCategoryCount || n_cats == audio::kFm4AudioCategoryCount + 1u)) {
    const float vo_duck =
        (n_cats > audio::kFm4AudioCategoryCount) ? mix->category_gains[audio::kFm4AudioCategoryCount] : 1.0f;
    std::array<float, audio::kCategories> mapped{};
    audio::map_fm4_auth_category_gains(std::span<const float>(mix->category_gains, audio::kFm4AudioCategoryCount),
                                       vo_duck, mapped);
    ae.set_auth_category_gains(mapped.data(), mapped.size());
  } else {
    ae.set_auth_category_gains(mix->category_gains, n_cats);
  }
  const int32_t dsp = (mix->car_dsp_mode <= 3u) ? int32_t(mix->car_dsp_mode) : 0;
  if (dsp != ctx->last_auth_dsp_mode) {
    ctx->last_auth_dsp_mode = dsp;
    ae.set_car_bus_dsp_mode(static_cast<audio::CarDspMode>(dsp));
  }
  const size_t n_groups =
      std::min<size_t>(mix->group_count ? mix->group_count : SHIFT_AUDIO_GROUP_COUNT, SHIFT_AUDIO_MAX_GROUPS);
  for (size_t g = 0; g < n_groups; ++g) {
    const int32_t sid = mix->group_snapshot_ids[g];
    if (sid < 0 || sid >= 64 || sid == ctx->last_dyn_snapshots[g]) continue;
    ctx->last_dyn_snapshots[g] = sid;
  }
}

SHIFT_AUDIO_API void shift_audio_set_dialog_ducking(ShiftAudioContext* ctx, uint8_t active) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->audio_engine().set_dialog_ducking(active != 0u);
}

SHIFT_AUDIO_API void shift_audio_set_ambience_state(ShiftAudioContext* ctx, float in_race, float pre_race,
                                                    float camera_type, float crowd_excitement) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->set_ambience_state(std::clamp(in_race, 0.0f, 1.0f), std::clamp(pre_race, 0.0f, 1.0f),
                                   std::clamp(camera_type, 0.0f, 1.0f), std::clamp(crowd_excitement, 0.0f, 1.0f));
}

SHIFT_AUDIO_API void shift_audio_push_showcase(ShiftAudioContext* ctx, const ShiftAudioShowcaseState* sc) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  audio::ShowcaseAudioState st{};
  if (sc && sc->active) {
    st.active = true;
    st.kind = sc->kind;
    st.pos = {sc->position[0], sc->position[1], sc->position[2]};
    st.vel = {sc->velocity[0], sc->velocity[1], sc->velocity[2]};
    st.speed_mps = sc->speed_mps;
    st.bank = sc->bank_rad;
    st.pitch = sc->pitch_rad;
  }
  ctx->session->push_showcase(st);
}

SHIFT_AUDIO_API void shift_audio_trigger_firework(ShiftAudioContext* ctx, float dist_m, float pan_lr, float gain) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->trigger_firework(dist_m, pan_lr, gain);
}

SHIFT_AUDIO_API void shift_audio_set_pa_emitter(ShiftAudioContext* ctx, uint8_t active, const float pos[3],
                                                float min_dist, float max_dist) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  const std::array<float, 3> p = (pos && std::isfinite(pos[0]) && std::isfinite(pos[1]) && std::isfinite(pos[2]))
                                     ? std::array<float, 3>{pos[0], pos[1], pos[2]}
                                     : std::array<float, 3>{0.0f, 0.0f, 0.0f};
  ctx->session->set_live_pa_emitter(active != 0u, p, min_dist, max_dist);
}

SHIFT_AUDIO_API int32_t shift_audio_render_stereo(ShiftAudioContext* ctx, float* out_interleaved_lr, int32_t frames) {
  if (!ctx || !out_interleaved_lr || frames <= 0) return 0;
  if (!ctx->ready.load(std::memory_order_acquire) || !ctx->session) {
    std::memset(out_interleaved_lr, 0, size_t(frames) * 2u * sizeof(float));
    return 0;
  }
  ctx->session->render_stereo_block(out_interleaved_lr, size_t(frames));
  ctx->pcm_ring.push_stereo(out_interleaved_lr, static_cast<uint32_t>(frames));
  ctx->rendered_blocks.fetch_add(1u, std::memory_order_relaxed);
  return frames;
}

SHIFT_AUDIO_API int32_t shift_audio_get_stats(ShiftAudioContext* ctx, ShiftAudioStats* out_stats) {
  if (!ctx || !out_stats) return -1;
  *out_stats = {};
  const bool rdy = ctx->ready.load(std::memory_order_acquire);
  out_stats->ready = rdy ? 1u : 0u;
  out_stats->blocks_rendered = ctx->rendered_blocks.load(std::memory_order_relaxed);
  if (!rdy || !ctx->session) return 0;
  const audio::AudioTelemetry t = ctx->session->audio_engine().telemetry();
  out_stats->sfx_decoding = ctx->session->audio_engine().sfx_decoding() ? 1u : 0u;
  out_stats->in_tunnel = t.in_tunnel ? 1u : 0u;
  out_stats->radio_off = ctx->session->is_radio_off() ? 1u : 0u;
  out_stats->radio_station = t.radio_selected;
  out_stats->stalls = t.stalls;
  out_stats->underruns = t.underruns;
  if (shift::core::audio_session_ledger().enabled()) {
    if (t.stalls > ctx->last_recorded_stalls) {
      shift::forzatech_audio::record_audio_session_event(SHIFT_AUDIO_STALL_DROPOUT, "audio:render_stall",
                                                         "stalls=" + std::to_string(t.stalls));
      ctx->last_recorded_stalls = t.stalls;
    }
    if (t.underruns > ctx->last_recorded_underruns) {
      shift::forzatech_audio::record_audio_session_event(SHIFT_AUDIO_STALL_DROPOUT, "audio:buffer_underrun",
                                                         "underruns=" + std::to_string(t.underruns));
      ctx->last_recorded_underruns = t.underruns;
    }
  }
  out_stats->peak = t.peak;
  out_stats->avg_block_ms = t.avg_block_ms;
  copy_str(ctx->session->active_car_media(), out_stats->active_car, sizeof(out_stats->active_car));
  copy_str(ctx->session->now_playing_label(), out_stats->now_playing, sizeof(out_stats->now_playing));
  const auto rh = ctx->session->radio_hud_info();
  out_stats->radio_popup_alpha = rh.popup_alpha;
  out_stats->radio_popup_is_press = rh.is_press ? 1u : 0u;
  if (rh.station_idx >= 0) out_stats->radio_station = rh.station_idx;
  out_stats->radio_off = rh.off ? 1u : 0u;
  copy_str(rh.station_name, out_stats->radio_station_name, sizeof(out_stats->radio_station_name));
  copy_str(rh.track_title, out_stats->radio_track, sizeof(out_stats->radio_track));
  copy_str(rh.track_artist, out_stats->radio_artist, sizeof(out_stats->radio_artist));
  return 0;
}

SHIFT_AUDIO_API void shift_audio_set_session_recording(ShiftAudioContext* ctx, uint8_t enabled) {
  if (!ctx) return;
  auto& ledger = shift::core::audio_session_ledger();
  if (enabled != 0u && !ledger.enabled()) ledger.clear();
  ledger.set_enabled(enabled != 0u);
  ctx->pcm_ring.set_recording(enabled != 0u, ctx->sample_rate_hz);
}

SHIFT_AUDIO_API uint32_t shift_audio_copy_recent_pcm(ShiftAudioContext* ctx, float* out_interleaved_lr,
                                                     uint32_t max_frames, uint32_t* out_sample_rate) {
  if (!ctx) {
    if (out_sample_rate) *out_sample_rate = 48000u;
    return 0u;
  }
  return ctx->pcm_ring.copy_recent(out_interleaved_lr, max_frames, out_sample_rate);
}

SHIFT_AUDIO_API uint32_t shift_audio_drain_missing_events(ShiftAudioContext* ctx, ShiftAudioMissingEvent* out_events,
                                                          uint32_t max_events) {
  if (!ctx) return 0u;
  return shift::forzatech_audio::drain_audio_session_events(out_events, max_events);
}

}  // extern "C"
