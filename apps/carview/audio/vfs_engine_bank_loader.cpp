#include "audio/vfs_audio_host.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "audio/xma_decode.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace {
using shift::core::iends_with_ascii;
using shift::core::lower_ascii;

std::string stem_from_vpath(std::string_view vpath) {
  const size_t slash = vpath.find_last_of("/\\");
  std::string_view name = (slash == std::string_view::npos) ? vpath : vpath.substr(slash + 1u);
  const size_t dot = name.find_last_of('.');
  if (dot != std::string_view::npos) name = name.substr(0, dot);
  std::string out(name);
  for (char& c : out) {
    if (c == '_' || c == '-') c = ' ';
  }
  return out;
}

bool is_excluded_non_engine_bank(std::string_view vpath) {
  const std::string low = lower_ascii(vpath);
  static constexpr const char* kExcludedSubstrings[] = {
      "music", "radio",    "voice",    "vo_",    "dialogue",  "speech",    "menu",
      "crowd", "ambience", "frontend", "sfx_ui", "narration", "announcer",
  };
  for (const char* kw : kExcludedSubstrings) {
    if (low.find(kw) != std::string::npos) return true;
  }
  const size_t slash = low.find_last_of("/\\");
  const std::string_view fname =
      (slash == std::string::npos) ? std::string_view(low) : std::string_view(low).substr(slash + 1u);
  return low.find("/ui/") != std::string::npos || low.find("/ui_") != std::string::npos ||
         low.find("_ui_") != std::string::npos || low.find("_ui.") != std::string::npos || fname == "ui.fsb" ||
         fname.rfind("ui_", 0) == 0 || fname.rfind("ui-", 0) == 0;
}

std::string format_engine_signature_tag(int cylinder_count, char aspiration_code, bool is_rotary,
                                        std::string_view matched_label) {
  if (cylinder_count > 0) {
    char asp = static_cast<char>(std::toupper(static_cast<unsigned char>(aspiration_code)));
    if (asp != 'N' && asp != 'T' && asp != 'S') asp = 'N';
    std::string out = std::to_string(cylinder_count);
    if (is_rotary) out.push_back('R');
    out.push_back(asp);
    return out;
  }
  const auto parsed = detail::parse_engine_bank_signature(lower_ascii(matched_label));
  if (parsed.valid) {
    std::string out = std::to_string(parsed.cylinders);
    if (parsed.is_rotary) out.push_back('R');
    out.push_back(parsed.aspiration);
    return out;
  }
  return "auto";
}

float parse_nominal_rpm_from_name(std::string_view name) {
  const std::string low = lower_ascii(name);
  std::vector<std::string> num_tokens;
  std::string cur;
  for (char c : low) {
    if (std::isdigit(static_cast<unsigned char>(c))) {
      cur.push_back(c);
    } else if (!cur.empty()) {
      num_tokens.push_back(cur);
      cur.clear();
    }
  }
  if (!cur.empty()) num_tokens.push_back(cur);
  for (const auto& t : num_tokens) {
    if (t.size() == 4u || t.size() == 5u) {
      const int v = std::atoi(t.c_str());
      if (v >= 600 && v <= 18000) return static_cast<float>(v);
    }
  }
  if (low.find("idle") != std::string::npos) return 950.0f;
  if (low.find("low") != std::string::npos) return 2200.0f;
  if (low.find("mid") != std::string::npos) return 4500.0f;
  if (low.find("high") != std::string::npos) return 6800.0f;
  for (const auto& t : num_tokens) {
    if (t.size() == 3u) {
      const int v = std::atoi(t.c_str());
      if (v >= 600 && v <= 999) return static_cast<float>(v);
    }
  }
  for (const auto& t : num_tokens) {
    if (t.size() == 2u) {
      const int v = std::atoi(t.c_str());
      if (v >= 1 && v <= 15) return static_cast<float>(v * 1000);
      if (v >= 16 && v <= 99) return static_cast<float>(v * 100);
    }
  }
  return 0.0f;
}

void assign_missing_rpms_and_sort(std::vector<audio::EngineSampleLoop>& loops, double redline_rpm) {
  if (loops.empty()) return;
  std::vector<size_t> missing_indices;
  for (size_t i = 0; i < loops.size(); ++i) {
    if (loops[i].nominal_rpm <= 0.0f) missing_indices.push_back(i);
  }
  const float min_rpm = 1200.0f;
  const float max_rpm = static_cast<float>(std::max(2400.0, redline_rpm * 0.96));
  const size_t mcount = missing_indices.size();
  for (size_t k = 0; k < mcount; ++k) {
    const float t = (mcount > 1u) ? (static_cast<float>(k) / static_cast<float>(mcount - 1u)) : 0.35f;
    loops[missing_indices[k]].nominal_rpm = min_rpm + t * (max_rpm - min_rpm);
  }
  std::sort(loops.begin(), loops.end(), [](const audio::EngineSampleLoop& a, const audio::EngineSampleLoop& b) {
    return a.nominal_rpm < b.nominal_rpm;
  });
}

bool pcm_has_signal(const std::vector<float>& pcm) {
  for (float s : pcm) {
    if (std::isfinite(s) && std::fabs(s) > 1.0e-4f) return true;
  }
  return false;
}

struct BankCandidate {
  std::string vfs_path;
  std::string zip_member;
  std::string label;
  int score = 0;
};

std::vector<BankCandidate> collect_engine_bank_candidates(const shift::vfs::VirtualFileSystem& vfs,
                                                          std::string_view car_media_name, int cylinder_count,
                                                          char aspiration_code, bool is_rotary) {
  std::vector<std::string> audio_files;
  std::unordered_set<std::string> seen_paths;
  for (const char* pref : {"media/audio/cars/engines", "media/audio/cars/exhnoise", "audio/cars/engines",
                           "audio/cars/exhnoise", "media/audio", "audio"}) {
    for (auto& f : vfs.list_files(pref)) {
      if (seen_paths.insert(f).second) audio_files.push_back(std::move(f));
    }
  }
  std::vector<BankCandidate> candidates;
  std::vector<std::string> zip_archives;
  candidates.reserve(64u);
  for (const auto& vpath : audio_files) {
    if (iends_with_ascii(vpath, ".fsb")) {
      if (is_excluded_non_engine_bank(vpath)) continue;
      if (const auto sz = vfs.file_size(vpath); sz && *sz > 32ull * 1024ull * 1024ull) continue;
      candidates.push_back(
          {vpath,
           {},
           vpath,
           score_engine_bank_candidate(vpath, car_media_name, cylinder_count, aspiration_code, is_rotary)});
    } else if (iends_with_ascii(vpath, ".zip") && !is_excluded_non_engine_bank(vpath)) {
      zip_archives.push_back(vpath);
    }
  }
  for (const auto& zip_vpath : zip_archives) {
    shift::vfs::StreamingZipArchive zarch;
    if (!zarch.open(vfs, zip_vpath, nullptr)) continue;
    for (const auto& member : zarch.list_members_with_suffix(".fsb")) {
      if (is_excluded_non_engine_bank(member)) continue;
      std::string label = zip_vpath + "::" + member;
      const int sc = score_engine_bank_candidate(label, car_media_name, cylinder_count, aspiration_code, is_rotary);
      candidates.push_back({zip_vpath, member, std::move(label), sc});
    }
  }
  std::sort(candidates.begin(), candidates.end(), [](const BankCandidate& a, const BankCandidate& b) {
    return a.score != b.score ? (a.score > b.score) : (a.label < b.label);
  });
  return candidates;
}

std::shared_ptr<audio::EngineSampleBank> decode_candidate_bank(const shift::vfs::VirtualFileSystem& vfs,
                                                               const BankCandidate& cand, double clamped_redline) {
  std::vector<uint8_t> raw_bank;
  std::string err;
  bool read_ok = false;
  if (cand.zip_member.empty()) {
    read_ok = vfs.read_file(cand.vfs_path, raw_bank, &err);
  } else {
    shift::vfs::StreamingZipArchive zarch;
    if (zarch.open(vfs, cand.vfs_path, &err)) read_ok = zarch.read_member(cand.zip_member, raw_bank, &err);
  }
  if (!read_ok || raw_bank.size() < 48u || raw_bank.size() > 32ull * 1024ull * 1024ull) return nullptr;
  std::vector<audio::FsbSample> samples;
  if (!audio::read_fsb4(raw_bank, samples, &err) || samples.empty()) return nullptr;

  auto bank = std::make_shared<audio::EngineSampleBank>();
  bank->bank_name = cand.zip_member.empty() ? stem_from_vpath(cand.vfs_path) : stem_from_vpath(cand.zip_member);
  if (bank->bank_name.empty()) bank->bank_name = cand.label;

  constexpr size_t kMaxDecodedSubsounds = 16u;
  constexpr uint32_t kMaxSubsoundSamples = 192000u;
  constexpr size_t kMaxSubsoundXmaBytes = 98304u;
  size_t decoded_count = 0u;
  for (size_t si = 0; si < samples.size() && decoded_count < kMaxDecodedSubsounds; ++si) {
    const auto& s = samples[si];
    if (!s.xma() || s.bytes < 2048u || s.offset + static_cast<uint64_t>(s.bytes) > raw_bank.size()) continue;
    const int rate = (s.rate > 0) ? std::clamp<int>(s.rate, 8000, 192000) : VfsAudioHost::kSampleRate;
    const uint32_t max_frames = std::min<uint32_t>(kMaxSubsoundSamples, static_cast<uint32_t>(rate * 4));
    audio::FsbSample dec_sample = s;
    size_t payload_bytes = static_cast<size_t>(s.bytes);
    if (dec_sample.frames > max_frames) {
      dec_sample.frames = max_frames;
      if (payload_bytes > kMaxSubsoundXmaBytes) payload_bytes = (kMaxSubsoundXmaBytes / 2048u) * 2048u;
    } else if (payload_bytes > kMaxSubsoundXmaBytes * 2u) {
      payload_bytes = ((kMaxSubsoundXmaBytes * 2u) / 2048u) * 2048u;
    }
    audio::PcmSample pcm{};
    const std::span<const uint8_t> raw_xma(raw_bank.data() + static_cast<size_t>(s.offset), payload_bytes);
    if (!audio::decode_xma2_mono(dec_sample, raw_xma, pcm, &err) || pcm.data.empty()) continue;
    if (pcm.data.size() > max_frames) pcm.data.resize(max_frames);
    if (!pcm_has_signal(pcm.data)) continue;
    ++decoded_count;

    const int pcm_rate = (pcm.rate > 0) ? pcm.rate : rate;
    const std::string low_name = lower_ascii(s.name);
    if (low_name.find("shift") != std::string::npos || low_name.find("gear") != std::string::npos ||
        low_name.find("backfire") != std::string::npos || low_name.find("pop") != std::string::npos) {
      if (bank->gearshift_pcm.empty()) {
        bank->gearshift_pcm = std::move(pcm.data);
        bank->gearshift_rate = pcm_rate;
      }
      continue;
    }
    if (low_name.find("turbo") != std::string::npos || low_name.find("bov") != std::string::npos ||
        low_name.find("blowoff") != std::string::npos || low_name.find("waste") != std::string::npos) {
      if (bank->turbo_blowoff_pcm.empty()) {
        bank->turbo_blowoff_pcm = std::move(pcm.data);
        bank->turbo_blowoff_rate = pcm_rate;
      }
      continue;
    }
    if (low_name.find("skid") != std::string::npos || low_name.find("tyre") != std::string::npos ||
        low_name.find("tire") != std::string::npos || low_name.find("screech") != std::string::npos) {
      if (bank->tyre_screech_pcm.empty()) {
        bank->tyre_screech_pcm = std::move(pcm.data);
        bank->tyre_screech_rate = pcm_rate;
      }
      continue;
    }
    const bool is_off = low_name.find("off") != std::string::npos || low_name.find("decel") != std::string::npos ||
                        low_name.find("coast") != std::string::npos;
    const uint32_t n_frames = static_cast<uint32_t>(pcm.data.size());
    audio::EngineSampleLoop loop{};
    loop.mono_pcm = std::move(pcm.data);
    loop.sample_rate = pcm_rate;
    loop.nominal_rpm = parse_nominal_rpm_from_name(s.name);
    loop.loop_start = (s.loop_start < n_frames) ? s.loop_start : 0u;
    loop.loop_end = (s.loop_end > loop.loop_start && s.loop_end <= n_frames) ? s.loop_end : n_frames;
    loop.is_on_load = !is_off;
    (is_off ? bank->off_load_loops : bank->on_load_loops).push_back(std::move(loop));
  }

  if (bank->on_load_loops.empty() && !bank->off_load_loops.empty()) {
    for (auto& loop : bank->off_load_loops) loop.is_on_load = true;
    bank->on_load_loops = std::move(bank->off_load_loops);
    bank->off_load_loops.clear();
  }
  if (bank->on_load_loops.empty()) return nullptr;
  assign_missing_rpms_and_sort(bank->on_load_loops, clamped_redline);
  assign_missing_rpms_and_sort(bank->off_load_loops, clamped_redline);
  return bank;
}

std::mutex& engine_bank_cache_mutex() {
  static std::mutex mu;
  return mu;
}

using EngineBankCacheMap = std::unordered_map<std::string, std::shared_ptr<audio::EngineSampleBank>>;

std::unordered_map<const VfsAudioHost*, EngineBankCacheMap>& engine_bank_cache() {
  static std::unordered_map<const VfsAudioHost*, EngineBankCacheMap> map;
  return map;
}

}  // namespace

void clear_vfs_engine_bank_cache(const VfsAudioHost* host) {
  std::lock_guard<std::mutex> lk(engine_bank_cache_mutex());
  engine_bank_cache().erase(host);
}

bool VfsAudioHost::load_car_engine_bank(std::string_view car_media_name, double redline_rpm, int cylinder_count,
                                        char aspiration_code, bool is_rotary) {
  if (!vfs_) return false;
  const double clamped_redline = std::isfinite(redline_rpm) ? std::clamp(redline_rpm, 3000.0, 16000.0) : 7500.0;
  const int redline_bucket = int(std::lround(clamped_redline / 100.0)) * 100;
  const auto candidates =
      collect_engine_bank_candidates(*vfs_, car_media_name, cylinder_count, aspiration_code, is_rotary);
  const size_t limit = std::min<size_t>(candidates.size(), 24u);
  for (size_t ci = 0; ci < limit; ++ci) {
    const std::string cache_key = lower_ascii(candidates[ci].vfs_path) + "|" + lower_ascii(candidates[ci].zip_member) +
                                  "@" + std::to_string(redline_bucket);
    std::shared_ptr<audio::EngineSampleBank> bank;
    {
      std::lock_guard<std::mutex> lk(engine_bank_cache_mutex());
      const auto hit = engine_bank_cache().find(this);
      if (hit != engine_bank_cache().end()) {
        const auto bit = hit->second.find(cache_key);
        if (bit != hit->second.end()) bank = bit->second;
      }
    }
    const bool cache_hit = (bank != nullptr);
    if (!bank) {
      bank = decode_candidate_bank(*vfs_, candidates[ci], clamped_redline);
      if (!bank) continue;
      std::lock_guard<std::mutex> lk(engine_bank_cache_mutex());
      auto& host_map = engine_bank_cache()[this];
      if (host_map.size() >= 12u) host_map.clear();
      host_map[cache_key] = bank;
    }
    prev_gear_ = 0;
    prev_collision_ = 0.0;
    loaded_engine_loops_ = bank->on_load_loops.size() + bank->off_load_loops.size();
    engine_bank_ = bank;
    mixer_.set_engine_sample_bank(bank);
    if (!cache_hit) {
      const std::string sig_tag =
          format_engine_signature_tag(cylinder_count, aspiration_code, is_rotary, candidates[ci].label);
      std::fprintf(stderr,
                   "carview(audio): loaded engine bank '%s' (%s) [sig=%s score=%d] -- %zu XMA2 loops (on=%zu off=%zu, "
                   "shift=%d turbo=%d tyre=%d)\n",
                   bank->bank_name.c_str(), candidates[ci].label.c_str(), sig_tag.c_str(), candidates[ci].score,
                   loaded_engine_loops_, bank->on_load_loops.size(), bank->off_load_loops.size(),
                   bank->gearshift_pcm.empty() ? 0 : 1, bank->turbo_blowoff_pcm.empty() ? 0 : 1,
                   bank->tyre_screech_pcm.empty() ? 0 : 1);
    }
    return true;
  }
  loaded_engine_loops_ = 0;
  engine_bank_.reset();
  mixer_.set_engine_sample_bank(nullptr);
  return false;
}

}  // namespace carview
