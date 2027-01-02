// SfxEngine lifecycle, cache/FSB I/O helpers, SPSC sample queues, and opponent engine slots.
#include "sfx/sfx_internal.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <memory>
#include <system_error>

#include "audio/bake.h"
#include "audio/fsb4.h"
#include "audio/xma_decode.h"
#include "cars/mods.h"
#include "shift/core/io_utils.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__ANDROID__) || defined(__linux__)
#include <sys/resource.h>
#endif

namespace audio {
namespace {

template <typename T>
void release_owned_ptr(T*& p) {
  std::unique_ptr<T> owned(p);
  p = nullptr;
}

bool read_wav_pcm(const std::filesystem::path& p, PcmSample& out) {
  std::vector<uint8_t> raw;
  if (!shift::core::read_binary_file(p, raw) || raw.size() < 44) return false;
  if (std::memcmp(raw.data(), "RIFF", 4) != 0 || std::memcmp(raw.data() + 8, "WAVE", 4) != 0) return false;
  auto u16 = [&](size_t off) { return uint16_t(raw[off] | (uint16_t(raw[off + 1]) << 8)); };
  auto u32 = [&](size_t off) {
    return uint32_t(raw[off]) | (uint32_t(raw[off + 1]) << 8) | (uint32_t(raw[off + 2]) << 16) |
           (uint32_t(raw[off + 3]) << 24);
  };
  uint16_t fmt = 0;
  uint16_t ch = 1;
  uint16_t bits = 16;
  uint32_t rate = 48000;
  size_t pos = 12;
  while (pos + 8 <= raw.size()) {
    const uint32_t sz = u32(pos + 4);
    if (pos + 8 + sz > raw.size()) break;
    if (std::memcmp(raw.data() + pos, "fmt ", 4) == 0 && sz >= 16) {
      fmt = u16(pos + 8);
      ch = std::max<uint16_t>(1, u16(pos + 10));
      rate = u32(pos + 12);
      bits = u16(pos + 22);
    } else if (std::memcmp(raw.data() + pos, "data", 4) == 0 && fmt == 1 && bits == 16 && rate > 0) {
      const size_t frames = sz / (2 * size_t(ch));
      if (frames == 0 || frames > 48000u * 60u) return false;
      out.rate = int(rate);
      out.data.resize(frames);
      for (size_t i = 0; i < frames; ++i) {
        double acc = 0.0;
        for (size_t c = 0; c < ch; ++c) {
          const size_t at = pos + 8 + (i * ch + c) * 2;
          acc += double(int16_t(raw[at] | (raw[at + 1] << 8))) / 32768.0;
        }
        out.data[i] = float(acc / double(ch));
      }
      return true;
    }
    pos += 8 + sz + (sz & 1u);
  }
  return false;
}

bool pick_event_sample_from_insts(const FevProject& proj, const std::vector<FevSoundInstance>& insts,
                                  std::filesystem::path& bank_out, uint32_t& subsound_out) {
  for (const auto& si : insts) {
    if (si.sound_def_index >= proj.sound_defs.size()) continue;
    const FevSoundDef& sd = proj.sound_defs[si.sound_def_index];
    for (const auto& en : sd.entries) {
      if (en.entry_type == 0 && !en.wavebank_name.empty()) {
        bank_out = cars::mods::resolve(proj.dir / (en.wavebank_name + ".fsb"));
        subsound_out = en.subsound_index;
        return true;
      }
    }
  }
  return false;
}

void collect_event_samples_from_insts(const FevProject& proj, const std::vector<FevSoundInstance>& insts,
                                      size_t max_count, std::vector<std::pair<std::filesystem::path, uint32_t>>& out) {
  for (const auto& si : insts) {
    if (out.size() >= max_count) return;
    if (si.sound_def_index >= proj.sound_defs.size()) continue;
    const FevSoundDef& sd = proj.sound_defs[si.sound_def_index];
    for (const auto& en : sd.entries) {
      if (out.size() >= max_count) return;
      if (en.entry_type != 0 || en.wavebank_name.empty()) continue;
      const auto bank = cars::mods::resolve(proj.dir / (en.wavebank_name + ".fsb"));
      bool dup = false;
      for (const auto& p : out) {
        if (p.first == bank && p.second == en.subsound_index) dup = true;
      }
      if (!dup) out.emplace_back(bank, en.subsound_index);
    }
  }
}

}  // namespace

void sfx_lower_decoder_thread_priority() {
#ifdef _WIN32
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#elif defined(__ANDROID__) || defined(__linux__)
  setpriority(PRIO_PROCESS, 0, 10);
#endif
}

bool sfx_read_cached_stereo(const std::filesystem::path& p, PcmSample& out_l, PcmSample& out_r) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  int32_t rate = 0;
  uint32_t frames = 0;
  f.read(reinterpret_cast<char*>(&rate), 4);
  f.read(reinterpret_cast<char*>(&frames), 4);
  if (!f || rate <= 0 || frames == 0 || frames > 48000u * 60u) return false;
  std::vector<int16_t> s16(size_t(frames) * 2u);
  f.read(reinterpret_cast<char*>(s16.data()), std::streamsize(size_t(frames) * 4u));
  if (!f) return false;
  out_l.rate = rate;
  out_r.rate = rate;
  out_l.data.resize(frames);
  out_r.data.resize(frames);
  for (size_t i = 0; i < frames; ++i) {
    out_l.data[i] = float(s16[i * 2u]) / 32768.0f;
    out_r.data[i] = float(s16[i * 2u + 1u]) / 32768.0f;
  }
  return true;
}

void sfx_write_cached_stereo(const std::filesystem::path& p, const PcmSample& sl, const PcmSample& sr) {
  if (p.empty() || sl.rate <= 0 || sl.data.empty() || sr.data.size() != sl.data.size()) return;
  std::error_code ec;
  if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  if (!f) return;
  const int32_t rate = sl.rate;
  const uint32_t frames = uint32_t(sl.data.size());
  f.write(reinterpret_cast<const char*>(&rate), 4);
  f.write(reinterpret_cast<const char*>(&frames), 4);
  std::vector<int16_t> s16(size_t(frames) * 2u);
  for (size_t i = 0; i < frames; ++i) {
    s16[i * 2u] = int16_t(std::clamp(std::lround(double(sl.data[i]) * 32767.0), -32768l, 32767l));
    s16[i * 2u + 1u] = int16_t(std::clamp(std::lround(double(sr.data[i]) * 32767.0), -32768l, 32767l));
  }
  f.write(reinterpret_cast<const char*>(s16.data()), std::streamsize(size_t(frames) * 4u));
}

bool sfx_read_cached(const std::filesystem::path& p, PcmSample& out) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  int32_t rate = 0;
  uint32_t frames = 0;
  f.read(reinterpret_cast<char*>(&rate), 4);
  f.read(reinterpret_cast<char*>(&frames), 4);
  if (!f || rate <= 0 || frames == 0 || frames > 48000u * 60u) return false;
  std::vector<int16_t> s16(frames);
  f.read(reinterpret_cast<char*>(s16.data()), std::streamsize(frames * 2));
  if (!f) return false;
  out.rate = rate;
  out.data.resize(frames);
  for (size_t i = 0; i < frames; ++i) out.data[i] = float(s16[i]) / 32768.0f;
  return true;
}

void sfx_write_cached(const std::filesystem::path& p, const PcmSample& s) {
  if (p.empty() || s.rate <= 0 || s.data.empty()) return;
  std::error_code ec;
  if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  if (!f) return;
  const int32_t rate = s.rate;
  const uint32_t frames = uint32_t(s.data.size());
  f.write(reinterpret_cast<const char*>(&rate), 4);
  f.write(reinterpret_cast<const char*>(&frames), 4);
  std::vector<int16_t> s16(frames);
  for (size_t i = 0; i < frames; ++i) {
    s16[i] = int16_t(std::clamp(std::lround(double(s.data[i]) * 32767.0), -32768l, 32767l));
  }
  f.write(reinterpret_cast<const char*>(s16.data()), std::streamsize(frames * 2));
}

bool sfx_read_prebaked(const std::filesystem::path& cache_dir, const std::filesystem::path& game_root,
                       const std::string& stem_low, uint32_t subsound, PcmSample& out) {
  const std::string base = stem_low + "." + std::to_string(subsound);
  std::vector<std::filesystem::path> roots;
  if (!cache_dir.empty()) {
    roots.push_back(cache_dir / "sfx");
    roots.push_back(cache_dir);
  }
  if (!game_root.empty()) {
    roots.push_back(game_root / "play" / "sound" / "sfx");
    roots.push_back(game_root.parent_path() / "play" / "sound" / "sfx");
    roots.push_back(game_root / "sound" / "sfx");
  }
  for (const auto& dir : roots) {
    if (dir.empty()) continue;
    if (sfx_read_cached(dir / (base + ".s16"), out)) return true;
    if (read_wav_pcm(dir / (base + ".wav"), out)) return true;
  }
  return false;
}

bool sfx_resolve_event_sample(const FevProject& proj, std::string_view event_path, std::filesystem::path& bank_out,
                              uint32_t& subsound_out) {
  const FevEvent* ev = proj.find_event(event_path);
  if (!ev) return false;
  if (pick_event_sample_from_insts(proj, ev->simple_instances, bank_out, subsound_out)) return true;
  for (const auto& ly : ev->layers) {
    if (pick_event_sample_from_insts(proj, ly.instances, bank_out, subsound_out)) return true;
  }
  return false;
}

std::vector<std::pair<std::filesystem::path, uint32_t>> sfx_resolve_event_samples(const FevProject& proj,
                                                                                  std::string_view event_path,
                                                                                  size_t max_count) {
  std::vector<std::pair<std::filesystem::path, uint32_t>> out;
  const FevEvent* ev = proj.find_event(event_path);
  if (!ev || max_count == 0) return out;
  collect_event_samples_from_insts(proj, ev->simple_instances, max_count, out);
  for (const auto& ly : ev->layers) collect_event_samples_from_insts(proj, ly.instances, max_count, out);
  return out;
}

bool sfx_decode_fsb_subsound(const std::filesystem::path& bank_path, uint32_t subsound,
                             const std::filesystem::path& ffmpeg, const std::filesystem::path& temp_dir,
                             PcmSample& out) {
  return decode_fsb_subsound_mono(bank_path, subsound, out, ffmpeg, temp_dir);
}

bool sfx_decode_fsb_subsound_preserve_stereo(const std::filesystem::path& bank_path, uint32_t subsound,
                                             const std::filesystem::path& ffmpeg, const std::filesystem::path& temp_dir,
                                             PcmSample& out_l, PcmSample& out_r) {
  std::vector<float> interleaved;
  int rate = 0;
  if (!decode_fsb_subsound_stereo(bank_path, subsound, interleaved, rate, ffmpeg, temp_dir) || rate <= 0 ||
      interleaved.size() < 2u) {
    out_r = {};
    return decode_fsb_subsound_mono(bank_path, subsound, out_l, ffmpeg, temp_dir);
  }
  const size_t frames = interleaved.size() / 2u;
  float max_diff = 0.0f;
  for (size_t i = 0; i < frames; ++i) {
    max_diff = std::max(max_diff, std::fabs(interleaved[i * 2u] - interleaved[i * 2u + 1u]));
    if (max_diff > 1e-4f) break;
  }
  out_l.rate = rate;
  out_l.data.resize(frames);
  if (max_diff > 1e-4f) {
    out_r.rate = rate;
    out_r.data.resize(frames);
    for (size_t i = 0; i < frames; ++i) {
      out_l.data[i] = interleaved[i * 2u];
      out_r.data[i] = interleaved[i * 2u + 1u];
    }
  } else {
    out_r = {};
    for (size_t i = 0; i < frames; ++i) out_l.data[i] = 0.5f * (interleaved[i * 2u] + interleaved[i * 2u + 1u]);
  }
  return true;
}

SfxEngine::SfxEngine(int out_rate) : rate_(std::max(8000, out_rate)) {
  smooth_ = float(1.0 - std::exp(-1.0 / (0.015 * double(rate_))));
  samples_.fill(nullptr);
  samples_r_.fill(nullptr);
  ui_samples_.assign(size_t(kMaxUiSamples), nullptr);
  ui_samples_r_.assign(size_t(kMaxUiSamples), nullptr);
  event_samples_.assign(size_t(kMaxEventSamples), nullptr);
  tyre_events_.resize(size_t(kTyreGroups));
  tyre_lod2_defs_.resize(size_t(kTyreGroups));
  trans_events_.resize(4);
  turbo_events_.resize(3);
  sc_roots_events_.resize(3);
  sc_csc_events_.resize(3);
  engine_lfe_events_.resize(6);
  scrape_events_.resize(5);
  flange_pool_.resize(size_t(kMaxFlangeStates));
  one_shots_.resize(size_t(kMaxOneShots));
  other_engine_scratch_.assign(2 * 1024, 0.0f);
  event_scratch_.assign(2 * 1024, 0.0f);
}

SfxEngine::~SfxEngine() {
  stop_decoder_worker();
  drain_loaded();
  reclaim_retired();
  drain_other_engines();
  for (auto& oe : other_engines_) {
    release_owned_ptr(oe.player);
    oe = {};
  }
  reclaim_other_car_engines();
  for (PcmSample*& p : samples_) release_owned_ptr(p);
  for (PcmSample*& p : samples_r_) release_owned_ptr(p);
  for (PcmSample*& p : ui_samples_) release_owned_ptr(p);
  for (PcmSample*& p : ui_samples_r_) release_owned_ptr(p);
  for (PcmSample*& p : event_samples_) release_owned_ptr(p);
}

void SfxEngine::set_other_car_engine(uint32_t car_id, std::unique_ptr<EnginePlayer> player) {
  if (car_id == 0u) return;
  EnginePlayer* raw = player.release();
  std::lock_guard<std::mutex> lock(other_engine_mu_);
  reclaim_other_car_engines();
  if (!other_engine_q_.push({car_id, raw})) release_owned_ptr(raw);
}

void SfxEngine::reclaim_other_car_engines() {
  EnginePlayer* p = nullptr;
  while (other_engine_retired_q_.pop(p)) release_owned_ptr(p);
}

int SfxEngine::other_car_engine_count() const {
  return other_engine_count_.load(std::memory_order_acquire);
}

void SfxEngine::retire_other_engine(EnginePlayer* p) {
  if (p && !other_engine_retired_q_.push(p)) release_owned_ptr(p);
}

void SfxEngine::drain_other_engines() {
  OtherEngineMsg m;
  while (other_engine_q_.pop(m)) {
    OtherEngine* at = nullptr;
    OtherEngine* free_at = nullptr;
    for (auto& oe : other_engines_) {
      if (oe.car_id == m.car_id)
        at = &oe;
      else if (!free_at && oe.car_id == 0u)
        free_at = &oe;
    }
    if (at) {
      retire_other_engine(at->player);
      at->player = m.player;
      if (!m.player) at->car_id = 0u;
    } else if (m.player) {
      if (free_at) {
        free_at->car_id = m.car_id;
        free_at->player = m.player;
      } else {
        retire_other_engine(m.player);
      }
    }
  }
  int n = 0;
  for (const auto& oe : other_engines_) n += oe.player ? 1 : 0;
  other_engine_count_.store(n, std::memory_order_release);
}

EnginePlayer* SfxEngine::other_engine_for(uint32_t car_id) const {
  if (car_id == 0u) return nullptr;
  for (const auto& oe : other_engines_) {
    if (oe.car_id == car_id) return oe.player;
  }
  return nullptr;
}

void SfxEngine::mix_other_engine(PersistentOtherVoice& sl, EnginePlayer& ep, float gain, float left, float right,
                                 float* bus, int frames, float dist_drive) {
  const float g0 = sl.eng_gain;
  const float l0 = sl.eng_left;
  const float r0 = sl.eng_right;
  const float g1 = sfx_safe_clamp(gain, 0.0f, 4.0f, 0.0f);
  const float l1 = sfx_safe_clamp(left, 0.0f, 2.0f, 0.707f);
  const float r1 = sfx_safe_clamp(right, 0.0f, 2.0f, 0.707f);
  const float d0 = sl.eng_dist_drive;
  const float d1 = (ep.distortion_level() <= 1e-4) ? sfx_safe_clamp(dist_drive, 0.0f, 0.85f, 0.0f) : 0.0f;
  const int chunk_max = int(other_engine_scratch_.size() / 2);
  for (int done = 0; done < frames;) {
    const int n = std::min(chunk_max, frames - done);
    float* tmp = other_engine_scratch_.data();
    ep.render(tmp, n);
    if (bus) {
      for (int f = 0; f < n; ++f) {
        const float t = float(done + f + 1) / float(frames);
        const float g = g0 + (g1 - g0) * t;
        float sig = (tmp[2 * f] + tmp[2 * f + 1]) * 0.5f;
        if (!std::isfinite(sig)) continue;
        const float drv = d0 + (d1 - d0) * t;
        if (drv > 1e-3f) {
          const float k = 2.0f * drv / std::max(0.05f, 1.0f - drv);
          const float shaped = (1.0f + k) * sig / (1.0f + k * std::fabs(sig));
          sig = sig + drv * 0.45f * (shaped - sig);
        }
        const float m = sig * g;
        if (!std::isfinite(m)) continue;
        bus[2 * (done + f)] += m * (l0 + (l1 - l0) * t);
        bus[2 * (done + f) + 1] += m * (r0 + (r1 - r0) * t);
      }
    }
    done += n;
  }
  sl.eng_gain = g1;
  sl.eng_left = l1;
  sl.eng_right = r1;
  sl.eng_dist_drive = d1;
}

void SfxEngine::stop_decoder_worker() {
  std::lock_guard<std::mutex> lock(lifecycle_mu_);
  stop_worker_.store(true, std::memory_order_release);
  if (worker_.joinable()) worker_.join();
  stop_burble_worker_.store(true, std::memory_order_release);
  if (burble_worker_.joinable()) burble_worker_.join();
  stop_rally_worker_.store(true, std::memory_order_release);
  if (rally_worker_.joinable()) rally_worker_.join();
}

SfxSoundId SfxEngine::resolve_fallback(SfxSoundId preferred, SfxSoundId fallback) const {
  const size_t pi = size_t(preferred);
  if (pi < samples_.size() && samples_[pi] && !samples_[pi]->empty()) return preferred;
  return fallback;
}

void SfxEngine::reclaim_retired() {
  std::lock_guard<std::mutex> lock(reclaim_mu_);
  PcmSample* old = nullptr;
  while (retired_q_.pop(old)) release_owned_ptr(old);
}

void SfxEngine::drain_queue(SpscQueue<LoadedSample>& q) {
  auto retire_pcm = [&](PcmSample* p) {
    if (p && !retired_q_.push(p)) release_owned_ptr(p);
  };
  LoadedSample ls;
  while (q.pop(ls)) {
    if (ls.ui >= 0) {
      PcmSample* old = ls.pcm;
      PcmSample* old_r = ls.pcm_r;
      if (ls.ui < kMaxUiSamples) {
        std::swap(old, ui_samples_[size_t(ls.ui)]);
        std::swap(old_r, ui_samples_r_[size_t(ls.ui)]);
      }
      retire_pcm(old);
      retire_pcm(old_r);
      continue;
    }
    if (ls.ev >= 0) {
      PcmSample* old = ls.pcm;
      if (ls.ev < kMaxEventSamples) std::swap(old, event_samples_[size_t(ls.ev)]);
      retire_pcm(old);
      retire_pcm(ls.pcm_r);
      continue;
    }
    const size_t idx = size_t(ls.id);
    if (idx < samples_.size()) {
      PcmSample* old = samples_[idx];
      samples_[idx] = ls.pcm;
      retire_pcm(old);
      PcmSample* old_r = samples_r_[idx];
      samples_r_[idx] = ls.pcm_r;
      retire_pcm(old_r);
    } else {
      retire_pcm(ls.pcm);
      retire_pcm(ls.pcm_r);
    }
  }
}

void SfxEngine::drain_loaded() {
  drain_queue(loaded_q_);
  drain_queue(burble_loaded_q_);
  drain_queue(rally_loaded_q_);
  drain_queue(direct_loaded_q_);
}

void SfxEngine::set_sample(SfxSoundId id, PcmSample sample) {
  reclaim_retired();
  const size_t idx = size_t(id);
  if (idx >= samples_.size()) return;
  auto owned = std::make_unique<PcmSample>(std::move(sample));
  PcmSample* raw = owned.release();
  std::lock_guard<std::mutex> lock(direct_q_mu_);
  if (!direct_loaded_q_.push({id, raw})) release_owned_ptr(raw);
}

void SfxEngine::set_ui_sample(int sample_slot, PcmSample sample) {
  reclaim_retired();
  if (sample_slot < 0 || sample_slot >= kMaxUiSamples) return;
  auto owned = std::make_unique<PcmSample>(std::move(sample));
  PcmSample* raw = owned.release();
  std::lock_guard<std::mutex> lock(direct_q_mu_);
  if (!direct_loaded_q_.push({SfxSoundId::kUiAccept, raw, sample_slot})) release_owned_ptr(raw);
}

void SfxEngine::set_event_sample(int slot, PcmSample sample) {
  reclaim_retired();
  if (slot < 0 || slot >= kMaxEventSamples) return;
  auto owned = std::make_unique<PcmSample>(std::move(sample));
  PcmSample* raw = owned.release();
  std::lock_guard<std::mutex> lock(direct_q_mu_);
  if (!direct_loaded_q_.push({SfxSoundId::kWind, raw, -1, slot})) release_owned_ptr(raw);
}

int SfxEngine::tyre_event_count() const {
  int n = 0;
  for (const auto& g : tyre_events_) {
    for (const auto& w : g) {
      for (const auto& e : w) {
        if (e.ok) ++n;
      }
    }
  }
  return n;
}

int SfxEngine::loaded_ui_sample_count() const {
  int n = 0;
  for (const PcmSample* p : ui_samples_) {
    if (p && !p->empty()) ++n;
  }
  return n;
}

bool SfxEngine::is_ui_sample_active(int sample) const {
  for (const auto& o : one_shots_) {
    if (o.active && (o.ui == sample || (o.stealing && o.next_ui == sample))) return true;
  }
  return false;
}

void SfxEngine::populate_procedural_fallbacks() {
  procedural_mode_ = true;
  for (int i = 0; i < int(SfxSoundId::kCount); ++i) {
    const auto id = SfxSoundId(i);
    PcmSample pcm;
    if (sfx_synthesize_fallback(id, 24000, pcm) && !pcm.data.empty()) set_sample(id, std::move(pcm));
  }
}

bool SfxEngine::decoding() const {
  return decoders_running_.load(std::memory_order_acquire) > 0;
}

int SfxEngine::loaded_sample_count() const {
  int n = 0;
  for (const PcmSample* p : samples_) {
    if (p && !p->empty()) ++n;
  }
  return n;
}

int SfxEngine::active_one_shots() const {
  int n = 0;
  for (const auto& o : one_shots_) {
    if (o.active) ++n;
  }
  return n;
}

bool SfxEngine::is_one_shot_active(SfxSoundId id) const {
  for (const auto& o : one_shots_) {
    if (!o.active) continue;
    if (o.id == id || (o.stealing && o.next_id == id)) return true;
  }
  return false;
}

uint32_t SfxEngine::bound_other_car_id(int voice_slot) const {
  if (voice_slot < 0 || voice_slot >= VehicleAudioState::kMaxOtherCars) return 0u;
  return other_slots_[size_t(voice_slot)].bound_car_id;
}

float SfxEngine::wind_hpf_cutoff_hz(float top_speed_percent) {
  const float x = std::clamp(std::isfinite(top_speed_percent) ? top_speed_percent : 0.0f, 0.0f, 1.0f);
  const float t = std::clamp(x / 0.97489f, 0.0f, 1.0f);
  const float y = 0.50852f + (0.22141f - 0.50852f) * t;
  return fev_map_dsp_param(y, 10.0f, 22000.0f, 1u);
}

void SfxEngine::set_suspension_event_for_test(const FevEvent& ev, PcmSample sample) {
  susp_event_ = ImpactEvent{};
  susp_event_ok_ = false;
  if (!ev.is_complex()) return;
  const int slot = kMaxEventSamples - 1;
  set_event_sample(slot, std::move(sample));
  susp_event_.ev = ev;
  susp_event_.p_vel = int8_t(ev.find_param("Force"));
  if (susp_event_.p_vel < 0) susp_event_.p_vel = int8_t(ev.find_param("RelativeVelocity"));
  susp_event_.p_dist = int8_t(ev.find_param("(distance)"));
  int n = 0;
  for (const auto& ly : ev.layers) {
    for (size_t i = 0; i < ly.instances.size() && n < kMaxEventVoices; ++i) {
      auto& in = susp_event_.inst[size_t(n++)];
      in.slot.fill(-1);
      in.slot[0] = int16_t(slot);
      in.weight[0] = 100.0f;
      in.count = 1;
      in.tpl_gain = 1.0f;
      in.tpl_pitch = 1.0f;
    }
  }
  susp_event_.count = n;
  susp_event_ok_ = (n > 0);
}

}  // namespace audio
