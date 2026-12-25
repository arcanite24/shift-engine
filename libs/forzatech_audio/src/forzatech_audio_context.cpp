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
  if (fs::is_regular_file(root, ec) && shift::core::iends_with_ascii(root.filename().string(), ".iso")) {
    auto iso = shift::vfs::XisoMount::open(root, &err);
    if (!iso) return false;
    vfs.mount(std::move(iso), shift::vfs::MountLayer::kBaseDisc, 0);
  } else {
    auto base_dir = shift::vfs::DirectoryMount::open(root);
    if (!base_dir) {
      err = "failed to open game_root directory mount";
      return false;
    }
    const std::string prefix = shift::core::iequals_ascii(root.filename().string(), "media") ? "media" : "";
    vfs.mount(std::move(base_dir), shift::vfs::MountLayer::kBaseDisc, 0, prefix);
  }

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
    // Mount track bin.zip archives under media/audio/ambience (lower priority than loose files)
    // so AmbienceBedPlayer discovers the 8 bin.zip-only Colorado biome .fev/.fsb banks
    // (AMB_Festival, AMB_Foothills, AMB_Main_Town, AMB_Mountains, AMB_Plains, AMB_Red_Rock,
    // AMB_Redstone, AMB_Reservoir) and homespace ambience banks automatically.
    const char* track_zips[] = {"colorado", "anthem", "uiautoshow", "uiworkshop", "uipaintshop"};
    int32_t tpri = -10;
    const fs::path tracks_dir = media_dir / "tracks";
    for (const char* tdir : track_zips) {
      fs::path zp = tracks_dir / tdir / "bin.zip";
      if (!fs::exists(zp, ec) && fs::is_directory(tracks_dir, ec)) {
        for (const auto& te : fs::directory_iterator(tracks_dir, ec)) {
          if (te.is_directory(ec) && shift::core::iequals_ascii(te.path().filename().string(), tdir)) {
            zp = te.path() / "bin.zip";
            break;
          }
        }
      }
      if (!fs::exists(zp, ec)) continue;
      std::string zerr;
      if (auto zm = shift::vfs::ZipArchiveMount::open(zp, &zerr)) {
        vfs.mount(zm, shift::vfs::MountLayer::kBaseDisc, tpri, "media/audio/ambience");
        vfs.mount(std::move(zm), shift::vfs::MountLayer::kBaseDisc, tpri - 1,
                  std::string("media/audio/tracks/") + tdir);
        tpri -= 2;
      }
    }
  }
  if (desc.tu_path && *desc.tu_path) {
    const fs::path tp(desc.tu_path);
    if (fs::is_directory(tp, ec)) {
      if (auto dm = shift::vfs::DirectoryMount::open(tp)) {
        vfs.mount(std::move(dm), shift::vfs::MountLayer::kTitleUpdate, 0);
      }
      for (const fs::path& zcand : {tp / "media.zip", tp / "media" / "media.zip"}) {
        if (fs::exists(zcand, ec)) {
          std::string zerr;
          if (auto zm = shift::vfs::ZipArchiveMount::open(zcand, &zerr)) {
            vfs.mount(std::move(zm), shift::vfs::MountLayer::kTitleUpdate, 1);
          }
        }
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
    size_t disc2_pkgs = 0u;
    (void)shift::vfs::mount_disc2_stfs_directory_or_iso(vfs, dp, shift::vfs::MountPriority::kDisc2, &disc2_pkgs,
                                                        nullptr);
    if (disc2_pkgs == 0u && fs::is_directory(dp, ec)) {
      if (auto dm = shift::vfs::DirectoryMount::open(dp)) {
        vfs.mount(std::move(dm), shift::vfs::MountLayer::kDlc, 0);
      }
      int32_t pri = 1;
      for (const auto& entry : fs::recursive_directory_iterator(dp, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const std::string ext = shift::core::lower_ascii(entry.path().extension().string());
        if (ext != ".zip") continue;
        std::string zerr;
        if (auto zm = shift::vfs::ZipArchiveMount::open(entry.path(), &zerr)) {
          vfs.mount(std::move(zm), shift::vfs::MountLayer::kDlc, pri++);
        }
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
  std::string current_car;
  double last_tod_hour = -1.0;
  std::array<int32_t, 10> last_dyn_snapshots{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
  int32_t last_auth_dsp_mode = -1;
  std::unordered_map<uint32_t, std::string> queued_other_cars;
  std::mutex other_engine_mu;
  std::condition_variable other_engine_cv;
  std::deque<OtherEngineLoadReq> other_engine_queue;
  bool other_engine_stop = false;
  std::thread other_engine_thread;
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
  if (!mount_audio_vfs(ctx->vfs, *desc, err)) {
    copy_str(err, err_buf, err_cap);
    return -2;
  }
  std::string gid = (desc->game_id && *desc->game_id) ? shift::core::lower_ascii(desc->game_id) : std::string();
  if (gid.empty()) {
    if ((desc->world_name && shift::core::iequals_ascii(desc->world_name, "anthem")) ||
        ctx->vfs.exists("media/tracks/anthem/bin.zip")) {
      gid = "fh2";
    } else if (ctx->vfs.exists("media/digitalgauges") || ctx->vfs.exists("media/tracks/lagunaseca/bin.zip") ||
               ctx->vfs.exists("media/tracks/amalfigp/bin.zip")) {
      gid = "fm3";
    } else {
      gid = "fh1";
    }
  }
  audio::AudioTitleDescriptor adesc = audio::default_audio_title_descriptor(gid);
  if (desc->world_name && *desc->world_name) {
    adesc.world_key = shift::core::lower_ascii(desc->world_name);
  }
  const std::filesystem::path disc_root(desc->game_root);
  const std::filesystem::path cache_dir = (desc->cache_dir && *desc->cache_dir) ? std::filesystem::path(desc->cache_dir)
                                                                                : (disc_root / ".shift_audio_cache");
  const char* default_car = (gid == "fh2") ? "LAM_Huracan_15" : ((gid == "fm3") ? "AUD_R8_08" : "MAZ_MX5_94");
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
  for (size_t i = 0; i < 4; ++i) {
    const bool contact = f->wheels[i].contact != 0u;
    const float sr = contact ? (f->wheels[i].slip_ratio * travel_dir) : 0.0f;
    const float sa = contact ? f->wheels[i].slip_angle : 0.0f;
    vf.wheels[i].slip_ratio = sr;
    vf.wheels[i].slip_angle = sa;
    vf.wheels[i].slip_combined = std::hypot(sr, sa);
    vf.wheels[i].wheel_rpm = f->wheels[i].wheel_rpm;
    vf.wheels[i].load = contact ? f->wheels[i].load : 0.0f;
    vf.wheels[i].bottom_out_force = std::max(0.0f, f->wheels[i].bottom_out_force);
    vf.wheels[i].susp_vel = f->wheels[i].susp_vel;
    vf.wheels[i].surface_group = f->wheels[i].surface_group;
    vf.wheels[i].surface_index = f->wheels[i].surface_index;
  }
  ctx->session->push_vehicle_frame(vf);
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
    const int32_t prev_sid = ctx->last_dyn_snapshots[g];
    ctx->last_dyn_snapshots[g] = sid;
    ae.activate_matrix_snapshot_idx(sid);
    // Group 4 tracks SpeedZone / AverageSpeed transitions (AverageSpeedEnter=23, AverageSpeedExit=24).
    if (g == 4u && prev_sid >= 0) {
      if (sid == 23 && prev_sid != 23) {
        ctx->session->play_ui_event("AverageStart", {}, 0.9f);
      } else if (sid == 24 && prev_sid == 23) {
        ctx->session->play_ui_event("AverageEnd", {}, 0.9f);
      }
    }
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
                                         SHIFT_AUDIO_CATEGORY_COUNT);
  ae.set_auth_category_gains(mix->category_gains, n_cats);
  const int32_t dsp = (mix->car_dsp_mode <= 3u) ? int32_t(mix->car_dsp_mode) : 0;
  if (dsp != ctx->last_auth_dsp_mode) {
    ctx->last_auth_dsp_mode = dsp;
    ae.set_car_bus_dsp_mode(static_cast<audio::CarDspMode>(dsp));
  }
  const size_t n_groups =
      std::min<size_t>(mix->group_count ? mix->group_count : SHIFT_AUDIO_GROUP_COUNT, SHIFT_AUDIO_GROUP_COUNT);
  for (size_t g = 0; g < n_groups; ++g) {
    const int32_t sid = mix->group_snapshot_ids[g];
    if (sid < 0 || sid >= 64 || sid == ctx->last_dyn_snapshots[g]) continue;
    const int32_t prev_sid = ctx->last_dyn_snapshots[g];
    ctx->last_dyn_snapshots[g] = sid;
    if (g == 4u && prev_sid >= 0) {
      if (sid == 23 && prev_sid != 23) {
        ctx->session->play_ui_event("AverageStart", {}, 0.9f);
      } else if (sid == 24 && prev_sid == 23) {
        ctx->session->play_ui_event("AverageEnd", {}, 0.9f);
      }
    }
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

}  // extern "C"
