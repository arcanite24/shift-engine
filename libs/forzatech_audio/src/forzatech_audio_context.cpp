// Symbol-isolated C ABI wrapper around shift-engine's native audio::FmodSessionEngine.
#include "shift/forzatech_audio_api.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "audio/audio_title_descriptor.h"
#include "audio/fmod_session_engine.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace {

void copy_str(const std::string& s, char* dst, size_t cap) {
  if (!dst || cap == 0) return;
  const size_t n = std::min(s.size(), cap - 1);
  if (n > 0) std::memcpy(dst, s.data(), n);
  dst[n] = '\0';
}

bool mount_audio_vfs(shift::vfs::VirtualFileSystem& vfs, const ShiftAudioMountDesc& desc, std::string& err) {
  namespace fs = std::filesystem;
  const fs::path root(desc.game_root);
  std::error_code ec;
  if (!fs::exists(root, ec)) {
    err = "game_root does not exist: " + root.string();
    return false;
  }
  auto base_dir = shift::vfs::DirectoryMount::open(root);
  if (!base_dir) {
    err = "failed to open game_root directory mount";
    return false;
  }
  vfs.mount(std::move(base_dir), shift::vfs::MountLayer::kBaseDisc, 0);

  // Mount key base media zips (media.zip, etc.) if present under root.
  const fs::path media_dir = root / "media";
  if (fs::exists(media_dir, ec)) {
    for (const char* zname : {"media.zip", "audio.zip"}) {
      const fs::path zp = media_dir / zname;
      if (fs::exists(zp, ec)) {
        std::string zerr;
        if (auto zm = shift::vfs::ZipArchiveMount::open(zp, &zerr)) {
          vfs.mount(std::move(zm), shift::vfs::MountLayer::kBaseDisc, 1);
        }
      }
    }
  }
  if (desc.tu_path && *desc.tu_path) {
    const fs::path tp(desc.tu_path);
    if (fs::is_directory(tp, ec)) {
      if (auto dm = shift::vfs::DirectoryMount::open(tp)) {
        vfs.mount(std::move(dm), shift::vfs::MountLayer::kTitleUpdate, 0);
      }
    } else if (fs::exists(tp, ec)) {
      std::string zerr;
      if (auto sm = shift::vfs::StfsMount::open(tp, &zerr)) {
        vfs.mount(std::move(sm), shift::vfs::MountLayer::kTitleUpdate, 0);
      } else if (auto zm = shift::vfs::ZipArchiveMount::open(tp, &zerr)) {
        vfs.mount(std::move(zm), shift::vfs::MountLayer::kTitleUpdate, 0);
      }
    }
  }
  if (desc.dlc_dir && *desc.dlc_dir) {
    const fs::path dp(desc.dlc_dir);
    if (fs::is_directory(dp, ec)) {
      if (auto dm = shift::vfs::DirectoryMount::open(dp)) {
        vfs.mount(std::move(dm), shift::vfs::MountLayer::kDlc, 0);
      }
    }
  }
  const uint32_t nmods = std::min<uint32_t>(desc.mod_root_count, SHIFT_AUDIO_MAX_EXTRA_ROOTS);
  for (uint32_t i = 0; i < nmods; ++i) {
    if (desc.mod_roots[i] && *desc.mod_roots[i]) {
      if (auto dm = shift::vfs::DirectoryMount::open(fs::path(desc.mod_roots[i]))) {
        vfs.mount(std::move(dm), shift::vfs::MountLayer::kUserMod, int32_t(i));
      }
    }
  }
  return true;
}

}  // namespace

struct ShiftAudioContext {
  shift::vfs::VirtualFileSystem vfs;
  std::unique_ptr<audio::FmodSessionEngine> session;
  std::mutex control_mutex;
  std::atomic<bool> ready{false};
  std::atomic<uint64_t> rendered_blocks{0};
  std::vector<audio::OtherCarAudio> other_scratch;
  std::string current_car;
  double last_tod_hour = -1.0;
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
  ctx->session = std::make_unique<audio::FmodSessionEngine>();
  *out_ctx = ctx.release();
  return 0;
}

SHIFT_AUDIO_API void shift_audio_destroy(ShiftAudioContext* ctx) {
  if (!ctx) return;
  std::unique_ptr<ShiftAudioContext> owned(ctx);
  owned->ready.store(false, std::memory_order_release);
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
  if (!mount_audio_vfs(ctx->vfs, *desc, err)) {
    copy_str(err, err_buf, err_cap);
    return -2;
  }
  audio::AudioTitleDescriptor adesc = audio::default_audio_title_descriptor("fh1");
  if (desc->world_name && *desc->world_name) {
    adesc.world_key = shift::core::lower_ascii(desc->world_name);
  }
  const std::filesystem::path disc_root(desc->game_root);
  const std::filesystem::path cache_dir = (desc->cache_dir && *desc->cache_dir) ? std::filesystem::path(desc->cache_dir)
                                                                                : (disc_root / ".shift_audio_cache");
  const std::string car_media =
      (desc->initial_car_media && *desc->initial_car_media) ? std::string(desc->initial_car_media) : "MAZ_MX5_94";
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
  ctx->session->set_snapshot_mode(audio::AudioSnapshotMode::kFreeRoam);
  ctx->ready.store(true, std::memory_order_release);
  return 0;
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
    copy_str(note, err_buf, err_cap);
    return -3;
  }
  ctx->current_car = car_media;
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
  if (vf.throttle > 0.04) {
    vf.engine_torque = std::clamp(vf.throttle * (0.55 + 0.45 * rpm_norm), 0.0, 1.0);
  } else if (f->speed_mps > 2.5 && vf.rpm > vf.idle_rpm * 1.35) {
    vf.engine_torque = -std::clamp(rpm_norm * 0.85, 0.0, 1.0);
  } else {
    vf.engine_torque = 0.08;
  }
  vf.speed_mps = f->speed_mps;
  vf.gear = f->gear;
  vf.gear_ratio = (f->gear >= 1 && f->gear <= 8) ? (3.6 / double(f->gear)) : 0.0;
  vf.clutch = (f->gear == 0 || f->shifting != 0u) ? 0.0 : 1.0;
  vf.shifting = f->shifting != 0u;
  vf.has_turbo = f->has_turbo != 0u;
  vf.has_supercharger = f->has_supercharger != 0u;
  for (size_t i = 0; i < 4; ++i) {
    vf.wheels[i].slip_ratio = f->wheels[i].slip_ratio;
    vf.wheels[i].slip_angle = f->wheels[i].slip_angle;
    vf.wheels[i].slip_combined = std::hypot(f->wheels[i].slip_ratio, f->wheels[i].slip_angle);
    vf.wheels[i].wheel_rpm = f->wheels[i].wheel_rpm;
    vf.wheels[i].load = f->wheels[i].load;
    vf.wheels[i].surface_group = f->wheels[i].surface_group;
    vf.wheels[i].surface_index = f->wheels[i].surface_index;
  }
  ctx->session->push_vehicle_frame(vf);
  if (std::isfinite(f->time_of_day_hours) && std::fabs(double(f->time_of_day_hours) - ctx->last_tod_hour) > 0.05) {
    ctx->session->set_radio_time_of_day(double(f->time_of_day_hours));
    ctx->last_tod_hour = double(f->time_of_day_hours);
  }
  ctx->session->audio_engine().set_ambience_state(f->in_race ? 1.0f : 0.0f, 0.0f, f->is_cockpit ? 1.0f : 0.0f, 0.25f);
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
  }
  ctx->session->push_other_cars(ctx->other_scratch);
}

SHIFT_AUDIO_API void shift_audio_set_snapshot_mode(ShiftAudioContext* ctx, uint32_t mode) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  if (mode <= uint32_t(audio::AudioSnapshotMode::kVideo)) {
    ctx->session->set_snapshot_mode(static_cast<audio::AudioSnapshotMode>(mode));
  }
}

SHIFT_AUDIO_API void shift_audio_set_master_gain(ShiftAudioContext* ctx, float gain) {
  if (!ctx || !ctx->session) return;
  ctx->session->set_master_gain(std::clamp(gain, 0.0f, 2.0f));
}

SHIFT_AUDIO_API void shift_audio_radio_press(ShiftAudioContext* ctx, int32_t dir) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->radio_press(dir);
}

SHIFT_AUDIO_API void shift_audio_set_radio_off(ShiftAudioContext* ctx, uint8_t off) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->set_radio_off(off != 0u);
}

SHIFT_AUDIO_API void shift_audio_trigger_ui(ShiftAudioContext* ctx, uint32_t cue) {
  if (!ctx || !ctx->ready.load(std::memory_order_acquire) || !ctx->session) return;
  ctx->session->trigger_ui(static_cast<audio::UiCue>(cue));
}

SHIFT_AUDIO_API int32_t shift_audio_render_stereo(ShiftAudioContext* ctx, float* out_interleaved_lr, int32_t frames) {
  if (!ctx || !out_interleaved_lr || frames <= 0) return 0;
  if (!ctx->ready.load(std::memory_order_acquire) || !ctx->session) {
    std::memset(out_interleaved_lr, 0, size_t(frames) * 2u * sizeof(float));
    return 0;
  }
  ctx->session->render_stereo_block(out_interleaved_lr, size_t(frames));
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
  out_stats->peak = t.peak;
  out_stats->avg_block_ms = t.avg_block_ms;
  copy_str(ctx->session->active_car_media(), out_stats->active_car, sizeof(out_stats->active_car));
  copy_str(ctx->session->now_playing_label(), out_stats->now_playing, sizeof(out_stats->now_playing));
  return 0;
}

}  // extern "C"
