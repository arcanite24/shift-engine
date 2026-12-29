// Async FSB4 decoder workers and top-level load entry points for SfxEngine.
#include "sfx/sfx_internal.h"

#include <memory>
#include <system_error>

#include "audio/bake.h"
#include "audio/fsb4.h"
#include "audio/snapshots.h"
#include "audio/vfs_audio_bridge.h"
#include "audio/xma_decode.h"
#include "cars/mods.h"
#include "shift/core/string_utils.h"
#include "shift/core/xbox_content_paths.h"

namespace audio {
namespace {

using DecodeJob = SfxEngineOps::DecodeJob;
using LoadedSample = SfxEngineOps::LoadedSample;

void run_decode_batch(const std::vector<DecodeJob>& jobs, const std::filesystem::path& cache_dir,
                      const std::filesystem::path& game_root, const std::string& cache_subdir,
                      const std::string& temp_prefix, bool use_prebaked, const std::atomic<bool>& stop_flag,
                      SpscQueue<LoadedSample>& out_q) {
  sfx_lower_decoder_thread_priority();
  const std::filesystem::path ffmpeg = has_inprocess_xma2_decoder() ? std::filesystem::path{} : find_ffmpeg();
  std::error_code ec;
  const std::filesystem::path sfx_cache = cache_dir.empty() ? std::filesystem::path{} : (cache_dir / cache_subdir);
  const std::filesystem::path temp_dir = std::filesystem::temp_directory_path(ec) / temp_prefix;
  std::filesystem::create_directories(temp_dir, ec);

  for (const auto& job : jobs) {
    if (stop_flag.load(std::memory_order_acquire)) break;
    const std::string stem_low = shift::core::lower_ascii(job.bank_path.stem().string());
    const std::filesystem::path cache_file =
        sfx_cache.empty() ? std::filesystem::path{}
                          : (sfx_cache / (stem_low + "." + std::to_string(job.subsound) + ".s16"));
    const std::filesystem::path stereo_cache =
        sfx_cache.empty() ? std::filesystem::path{}
                          : (sfx_cache / (stem_low + "." + std::to_string(job.subsound) + ".s16st"));
    auto pcm = std::make_unique<PcmSample>();
    std::unique_ptr<PcmSample> pcm_r;
    bool ok = false;
    if (job.preserve_stereo) {
      auto r_tmp = std::make_unique<PcmSample>();
      if (!stereo_cache.empty() && sfx_read_cached_stereo(stereo_cache, *pcm, *r_tmp)) {
        ok = true;
        pcm_r = std::move(r_tmp);
      } else {
        ok = sfx_decode_fsb_subsound_preserve_stereo(job.bank_path, job.subsound, ffmpeg, temp_dir, *pcm, *r_tmp);
        if (ok && !r_tmp->empty()) {
          if (!stereo_cache.empty()) sfx_write_cached_stereo(stereo_cache, *pcm, *r_tmp);
          pcm_r = std::move(r_tmp);
        } else if (ok && !cache_file.empty()) {
          sfx_write_cached(cache_file, *pcm);
        }
      }
    } else {
      ok = use_prebaked ? sfx_read_prebaked(cache_dir, game_root, stem_low, job.subsound, *pcm)
                        : (!cache_file.empty() && sfx_read_cached(cache_file, *pcm));
      if (!ok) {
        ok = sfx_decode_fsb_subsound(job.bank_path, job.subsound, ffmpeg, temp_dir, *pcm);
        if (ok && !cache_file.empty()) sfx_write_cached(cache_file, *pcm);
      }
    }
    if (!ok && job.ui < 0 && job.ev < 0) ok = sfx_synthesize_fallback(job.id, 24000, *pcm);
    if (ok && !pcm->empty()) {
#ifdef __ANDROID__
      pcm->compact_to_s16();
      if (pcm_r && !pcm_r->empty()) pcm_r->compact_to_s16();
#endif
      PcmSample* raw = pcm.release();
      PcmSample* raw_r = (pcm_r && !pcm_r->empty()) ? pcm_r.release() : nullptr;
      if (!out_q.push({job.id, raw, job.ui, job.ev, raw_r})) {
        std::unique_ptr<PcmSample> drop_l(raw);
        std::unique_ptr<PcmSample> drop_r(raw_r);
      }
    }
  }
  std::filesystem::remove_all(temp_dir, ec);
}

void collect_rally_audio_roots(const std::filesystem::path& root, std::vector<std::filesystem::path>& out) {
  std::error_code ec;
  auto push_if_dir = [&](const std::filesystem::path& p) {
    if (!p.empty() && std::filesystem::is_directory(p, ec)) out.push_back(p);
  };
  push_if_dir(root);
  push_if_dir(root / "audio");
  push_if_dir(root / "Media" / "audio");
  push_if_dir(root / "media" / "audio");
  auto scan_dlczips = [&](const std::filesystem::path& dz) {
    if (!std::filesystem::is_directory(dz, ec)) return;
    for (const auto& z : std::filesystem::directory_iterator(dz, ec)) {
      if (!z.is_directory(ec)) continue;
      push_if_dir(z.path() / "Media" / "audio");
      push_if_dir(z.path() / "media" / "audio");
    }
  };
  scan_dlczips(root / "Media" / "DLCZips");
  for (const auto& pr : shift::core::find_xbox_dlc_package_roots(root)) {
    for (const auto& pkg : std::filesystem::directory_iterator(pr, ec)) {
      if (pkg.is_directory(ec)) scan_dlczips(pkg.path() / "Media" / "DLCZips");
    }
  }
}

template <typename Fn>
void scan_rally_bank(const std::filesystem::path& fev_p, const std::filesystem::path& fsb_p, Fn&& classify) {
  std::error_code ec;
  FevProject proj;
  if (!fev_p.empty() && std::filesystem::exists(fev_p, ec) && load_fev(fev_p, proj, nullptr)) {
    for (const auto& ev : proj.events) {
      std::filesystem::path bank;
      uint32_t sub = 0;
      if (sfx_resolve_event_sample(proj, ev.path, bank, sub)) classify(shift::core::lower_ascii(ev.path), bank, sub);
    }
  }
  if (!fsb_p.empty() && std::filesystem::exists(fsb_p, ec)) {
    std::vector<FsbSample> fsb_s;
    if (read_fsb4_file_headers(fsb_p, fsb_s, nullptr)) {
      for (uint32_t i = 0; i < fsb_s.size(); ++i) classify(shift::core::lower_ascii(fsb_s[i].name), fsb_p, i);
    }
  }
}

}  // namespace

bool SfxEngine::load(const std::filesystem::path& game_root, const std::filesystem::path& cache_dir,
                     const std::string& burble_bank, std::string* note, const std::filesystem::path& state_root) {
  stop_decoder_worker();
  reclaim_retired();
  if (game_root.empty()) return false;
  const auto audio_dir = game_root / "media" / "audio";

  tires_cfg_.load(game_root, nullptr, state_root);
  coll_cfg_.load(game_root, nullptr, state_root);
  ui_map_.load(game_root, nullptr);
  ui_catalog_.reset();
  backfire_cfg_.load(game_root, nullptr);
  car_rolloff_.load(game_root, false, false, nullptr);
  traffic_rolloff_.load(game_root, true, false, nullptr);
  MasterDspConfig engine_cfg;
  if (engine_cfg.load(game_root, nullptr, state_root)) {
    car_rolloff_.set_volume_percentages(engine_cfg.rolloff_vol_pct1, engine_cfg.rolloff_vol_pct2,
                                        engine_cfg.rolloff_vol_pct3);
    traffic_rolloff_.set_volume_percentages(engine_cfg.rolloff_vol_pct1, engine_cfg.rolloff_vol_pct2,
                                            engine_cfg.rolloff_vol_pct3);
    focus_rolloff_scalar_.store(std::clamp(engine_cfg.listener_rolloff_scalar_focus, 0.05f, 4.0f),
                                std::memory_order_release);
  }

  std::vector<DecodeJob> jobs;
  std::vector<DecodeJob> ui_jobs;
  SfxEngineOps::load_core_vehicle_banks(audio_dir, jobs);
  SfxEngineOps::load_ev_exh_and_damage(*this, audio_dir, jobs);
  SfxEngineOps::load_all_event_loops(*this, audio_dir, jobs);
  SfxEngineOps::load_collisions_and_glass(*this, audio_dir, jobs);
  SfxEngineOps::load_ui_and_hub_banks(*this, audio_dir, jobs, ui_jobs);
  SfxEngineOps::load_burble_and_opponents(audio_dir, burble_bank, jobs);
  SfxEngineOps::load_showcase_banks(audio_dir, jobs);

  const size_t sound_jobs = jobs.size();
  jobs.insert(jobs.end(), ui_jobs.begin(), ui_jobs.end());
  if (note) {
    *note = "sfx engine: queued " + std::to_string(sound_jobs) + " FEV/FSB4 sounds and " +
            std::to_string(ui_jobs.size()) + " ui4audio samples for async decode";
  }
  if (sound_jobs == 0) populate_procedural_fallbacks();
  if (!jobs.empty()) start_decoder_worker(std::move(jobs), cache_dir, game_root);
  if (!state_root.empty()) load_rally_sfx(state_root, cache_dir, nullptr);
  return true;
}

bool SfxEngine::load_rally_sfx(const std::filesystem::path& rally_root_or_state_root,
                               const std::filesystem::path& cache_dir, std::string* note) {
  reclaim_retired();
  if (rally_root_or_state_root.empty()) return false;
  std::error_code ec;
  std::vector<std::filesystem::path> audio_roots;
  collect_rally_audio_roots(rally_root_or_state_root, audio_roots);

  std::vector<DecodeJob> jobs;
  auto push_job = [&](SfxSoundId id, const std::filesystem::path& bank, uint32_t sub) {
    if (!sfx_jobs_contain(jobs, id) && !bank.empty() && std::filesystem::exists(bank, ec)) {
      jobs.push_back({id, bank, sub});
    }
  };
  for (const auto& ar : audio_roots) {
    for (const auto& d : {ar / "cars" / "Tires", ar / "cars" / "Rally_Tires", ar / "Tires", ar}) {
      const auto fev_p = d / "Rally_Tires.fev";
      const auto fsb_p = d / "Rally_Tires.fsb";
      if (!std::filesystem::exists(fev_p, ec) && !std::filesystem::exists(fsb_p, ec)) continue;
      scan_rally_bank(fev_p, fsb_p, [&](const std::string& nm, const std::filesystem::path& b, uint32_t sub) {
        const bool skid = (nm.find("skid") != std::string::npos || nm.find("slip") != std::string::npos ||
                           nm.find("slide") != std::string::npos);
        if (nm.find("mud") != std::string::npos || nm.find("wet") != std::string::npos) {
          push_job(skid ? SfxSoundId::kRallyTireSkidMud : SfxSoundId::kRallyTireRollMud, b, sub);
        } else if (nm.find("gravel") != std::string::npos || nm.find("loose") != std::string::npos) {
          push_job(skid ? SfxSoundId::kRallyTireSkidGravel : SfxSoundId::kRallyTireRollGravel, b, sub);
        } else if (nm.find("dirt") != std::string::npos || nm.find("offroad") != std::string::npos ||
                   nm.find("sand") != std::string::npos) {
          push_job(skid ? SfxSoundId::kRallyTireSkidDirt : SfxSoundId::kRallyTireRollDirt, b, sub);
        } else if (nm.find("tarmac") != std::string::npos || nm.find("asphalt") != std::string::npos ||
                   nm.find("onroad") != std::string::npos) {
          push_job(skid ? SfxSoundId::kRallyTireSkidTarmac : SfxSoundId::kRallyTireRollTarmac, b, sub);
        } else {
          push_job(skid ? SfxSoundId::kRallyTireSkidGravel : SfxSoundId::kRallyTireRollGravel, b, sub);
        }
      });
    }
    for (const auto& d :
         {ar / "cars" / "Car_Landings", ar / "cars" / "Suspension", ar / "cars", ar / "collisions", ar}) {
      const auto fev_p = d / "Car_Landings.fev";
      const auto fsb_p = d / "Car_Landings.fsb";
      if (!std::filesystem::exists(fev_p, ec) && !std::filesystem::exists(fsb_p, ec)) continue;
      scan_rally_bank(fev_p, fsb_p, [&](const std::string& nm, const std::filesystem::path& b, uint32_t sub) {
        if (nm.find("heavy") != std::string::npos || nm.find("hard") != std::string::npos ||
            nm.find("large") != std::string::npos || nm.find("big") != std::string::npos) {
          push_job(SfxSoundId::kCarLandingHeavy, b, sub);
        } else if (nm.find("dirt") != std::string::npos || nm.find("gravel") != std::string::npos ||
                   nm.find("offroad") != std::string::npos || nm.find("mud") != std::string::npos) {
          push_job(SfxSoundId::kCarLandingDirt, b, sub);
        } else {
          push_job(SfxSoundId::kCarLandingLight, b, sub);
        }
      });
      if (std::filesystem::exists(fsb_p, ec)) push_job(SfxSoundId::kCarLandingLight, fsb_p, 0);
    }
  }
  if (jobs.empty()) {
    if (note) *note = "rally sfx: no Rally_Tires or Car_Landings banks found";
    return false;
  }

  std::lock_guard<std::mutex> lock(lifecycle_mu_);
  stop_rally_worker_.store(true, std::memory_order_release);
  if (rally_worker_.joinable()) rally_worker_.join();
  stop_rally_worker_.store(false, std::memory_order_release);
  const size_t n_jobs = jobs.size();
  decoders_running_.fetch_add(1, std::memory_order_acq_rel);
  rally_worker_ = std::thread([this, jobs = std::move(jobs), cache_dir]() {
    const DecoderRunning running{decoders_running_};
    const std::string tmp = "shift-rally-sfx-decode-" + std::to_string(reinterpret_cast<uintptr_t>(this));
    run_decode_batch(jobs, cache_dir, {}, "sfx_rally", tmp, false, stop_rally_worker_, rally_loaded_q_);
  });
  if (note) *note = "rally sfx: queued " + std::to_string(n_jobs) + " Rally_Tires/Car_Landings sounds";
  return true;
}

void SfxEngine::reload_burble_bank(const std::filesystem::path& game_root, const std::filesystem::path& cache_dir,
                                   const std::string& burble_bank, int burble_count, int backfire_count) {
  reclaim_retired();
  if (game_root.empty() || burble_bank.empty()) return;
  std::lock_guard<std::mutex> lock(lifecycle_mu_);
  stop_burble_worker_.store(true, std::memory_order_release);
  if (burble_worker_.joinable()) burble_worker_.join();

  const auto bpath =
      cars::mods::resolve(game_root / "media" / "audio" / "cars" / "Engines" / "Soundbanks" / "Burbles" / burble_bank);
  if (!io_exists(bpath)) return;

  std::vector<DecodeJob> jobs;
  sfx_partition_burble_bank(bpath, burble_count, backfire_count, jobs);
  if (jobs.empty()) return;

  stop_burble_worker_.store(false, std::memory_order_release);
  decoders_running_.fetch_add(1, std::memory_order_acq_rel);
  burble_worker_ = std::thread([this, jobs = std::move(jobs), cache_dir, game_root]() {
    const DecoderRunning running{decoders_running_};
    const std::string tmp = "shift-burble-decode-" + std::to_string(reinterpret_cast<uintptr_t>(this));
    run_decode_batch(jobs, cache_dir, game_root, "sfx", tmp, true, stop_burble_worker_, burble_loaded_q_);
  });
}

void SfxEngine::start_decoder_worker(std::vector<DecodeJob> jobs, std::filesystem::path cache_dir,
                                     std::filesystem::path game_root) {
  std::lock_guard<std::mutex> lock(lifecycle_mu_);
  stop_worker_.store(true, std::memory_order_release);
  if (worker_.joinable()) worker_.join();
  stop_worker_.store(false, std::memory_order_release);
  decoders_running_.fetch_add(1, std::memory_order_acq_rel);
  worker_ =
      std::thread([this, jobs = std::move(jobs), cache_dir = std::move(cache_dir), game_root = std::move(game_root)]() {
        const DecoderRunning running{decoders_running_};
        const std::string tmp = "shift-sfx-decode-" + std::to_string(reinterpret_cast<uintptr_t>(this));
        run_decode_batch(jobs, cache_dir, game_root, "sfx", tmp, true, stop_worker_, loaded_q_);
      });
}

}  // namespace audio
