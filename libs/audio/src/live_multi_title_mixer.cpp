#include "audio/live_multi_title_mixer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <system_error>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#define DR_MP3_NO_STDIO
#include "dr_mp3.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace audio {
namespace {

constexpr double kTwoPi = 6.283185307179586476925286766559;

std::string lower_ascii(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

uint32_t default_fev_version_for_profile(const AudioTitleProfile& profile) {
  const std::string id = lower_ascii(profile.game_id);
  if (id == "fm3" || id == "fm4" || profile.uses_loose_xma_music) {
    return LiveMultiTitleMixer::kFevVersionFm3;
  }
  return LiveMultiTitleMixer::kFevVersionFh2;
}

inline double sanitize_double(double v, double fallback) noexcept {
  return std::isfinite(v) ? v : fallback;
}

inline float sanitize_float(float v, float fallback) noexcept {
  return std::isfinite(v) ? v : fallback;
}

inline float flush_denormal(float x) noexcept {
  return (std::fabs(x) < 1.0e-20f) ? 0.0f : x;
}

inline float live_soft_limit(float x) noexcept {
  if (!std::isfinite(x)) return 0.0f;
  constexpr float kLim = LiveMultiTitleMixer::kMasterPeakLimit;
  const float y = kLim * std::tanh(x / kLim);
  return std::clamp(y, -kLim, kLim);
}

inline float next_noise(uint32_t& state) noexcept {
  // Fast deterministic xorshift32 PRNG in [-1, 1], zero allocations.
  uint32_t x = state;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  state = (x != 0u) ? x : 0x2468ACE1u;
  return (static_cast<float>((state >> 8) & 0xFFFFu) / 32767.5f) - 1.0f;
}

inline float sample_loop_linear(const EngineSampleLoop& loop,
                                double& phase,
                                double rpm,
                                double out_sr) noexcept {
  const size_t n = loop.mono_pcm.size();
  if (n == 0u) return 0.0f;
  uint32_t lstart = loop.loop_start;
  uint32_t lend = (loop.loop_end == 0u || loop.loop_end > n) ? static_cast<uint32_t>(n) : loop.loop_end;
  if (lstart >= lend) {
    lstart = 0u;
    lend = static_cast<uint32_t>(n);
  }
  const double start_d = static_cast<double>(lstart);
  const double end_d = static_cast<double>(lend);
  const double len_d = end_d - start_d;
  if (len_d <= 0.0) return 0.0f;

  if (!std::isfinite(phase) || phase < start_d || phase >= end_d) {
    phase = start_d;
  }
  const size_t i0 = static_cast<size_t>(phase);
  const size_t i1 = (i0 + 1u < static_cast<size_t>(lend)) ? (i0 + 1u) : static_cast<size_t>(lstart);
  const float frac = static_cast<float>(phase - static_cast<double>(i0));
  const float s0 = loop.mono_pcm[i0];
  const float s1 = loop.mono_pcm[i1];
  const float sample = s0 + (s1 - s0) * frac;

  const double nom_rpm = std::max(300.0, static_cast<double>(loop.nominal_rpm));
  const double ratio = std::clamp(rpm / nom_rpm, 0.35, 2.8);
  const double src_sr = static_cast<double>(std::clamp(loop.sample_rate, 8000, 192000));
  phase += ratio * (src_sr / out_sr);
  if (phase >= end_d) {
    phase = start_d + std::fmod(phase - start_d, len_d);
  }
  return std::isfinite(sample) ? sample : 0.0f;
}

inline float sample_sorted_loops(const std::vector<EngineSampleLoop>& loops,
                                 double (&phases)[2],
                                 int (&indices)[2],
                                 double rpm,
                                 double out_sr) noexcept {
  const int count = static_cast<int>(loops.size());
  if (count <= 0) return 0.0f;

  int lo = 0;
  int hi = 0;
  float w = 0.0f;

  if (count == 1 || rpm <= static_cast<double>(loops[0].nominal_rpm)) {
    lo = 0;
    hi = 0;
    w = 0.0f;
  } else if (rpm >= static_cast<double>(loops[static_cast<size_t>(count - 1)].nominal_rpm)) {
    lo = count - 1;
    hi = count - 1;
    w = 0.0f;
  } else {
    for (int k = 0; k < count - 1; ++k) {
      const double r0 = static_cast<double>(loops[static_cast<size_t>(k)].nominal_rpm);
      const double r1 = static_cast<double>(loops[static_cast<size_t>(k + 1)].nominal_rpm);
      if (rpm <= r1 || k == count - 2) {
        lo = k;
        hi = k + 1;
        const double span = std::max(1.0, r1 - r0);
        w = static_cast<float>(std::clamp((rpm - r0) / span, 0.0, 1.0));
        break;
      }
    }
  }

  if (lo == hi) {
    if (indices[1] == lo && indices[0] != lo) {
      std::swap(indices[0], indices[1]);
      std::swap(phases[0], phases[1]);
    }
    if (indices[0] != lo) {
      indices[0] = lo;
      phases[0] = static_cast<double>(loops[static_cast<size_t>(lo)].loop_start);
    }
    return sample_loop_linear(loops[static_cast<size_t>(lo)], phases[0], rpm, out_sr);
  }

  // Keep loop phase continuous when crossing a bracketing RPM boundary.
  if (indices[1] == lo && indices[0] != lo) {
    std::swap(indices[0], indices[1]);
    std::swap(phases[0], phases[1]);
  } else if (indices[0] == hi && indices[1] != hi) {
    std::swap(indices[0], indices[1]);
    std::swap(phases[0], phases[1]);
  }

  if (indices[0] != lo) {
    indices[0] = lo;
    phases[0] = static_cast<double>(loops[static_cast<size_t>(lo)].loop_start);
  }
  if (indices[1] != hi) {
    indices[1] = hi;
    phases[1] = static_cast<double>(loops[static_cast<size_t>(hi)].loop_start);
  }

  const float s_lo = sample_loop_linear(loops[static_cast<size_t>(lo)], phases[0], rpm, out_sr);
  const float s_hi = sample_loop_linear(loops[static_cast<size_t>(hi)], phases[1], rpm, out_sr);
  return s_lo * (1.0f - w) + s_hi * w;
}

inline float sample_oneshot_linear(const std::vector<float>& pcm,
                                   int src_rate,
                                   double out_sr,
                                   double& cursor,
                                   bool& active) noexcept {
  const size_t n = pcm.size();
  if (!active || n == 0u) {
    active = false;
    return 0.0f;
  }
  if (!std::isfinite(cursor) || cursor < 0.0 || cursor >= static_cast<double>(n)) {
    active = false;
    return 0.0f;
  }
  const size_t i0 = static_cast<size_t>(cursor);
  const size_t i1 = std::min(i0 + 1u, n - 1u);
  const float frac = static_cast<float>(cursor - static_cast<double>(i0));
  const float sample = pcm[i0] + (pcm[i1] - pcm[i0]) * frac;

  const double sr_clamped = static_cast<double>(std::clamp(src_rate, 8000, 192000));
  cursor += sr_clamped / out_sr;
  if (cursor >= static_cast<double>(n)) {
    active = false;
  }
  return std::isfinite(sample) ? sample : 0.0f;
}

inline float sample_tyre_loop_linear(const std::vector<float>& pcm,
                                     int src_rate,
                                     double pitch_mult,
                                     double out_sr,
                                     double& cursor) noexcept {
  const size_t n = pcm.size();
  if (n == 0u) return 0.0f;
  const double nd = static_cast<double>(n);
  if (!std::isfinite(cursor) || cursor < 0.0 || cursor >= nd) {
    cursor = 0.0;
  }
  const size_t i0 = static_cast<size_t>(cursor);
  const size_t i1 = (i0 + 1u < n) ? (i0 + 1u) : 0u;
  const float frac = static_cast<float>(cursor - static_cast<double>(i0));
  const float sample = pcm[i0] + (pcm[i1] - pcm[i0]) * frac;

  const double sr_clamped = static_cast<double>(std::clamp(src_rate, 8000, 192000));
  cursor += (sr_clamped / out_sr) * std::clamp(pitch_mult, 0.5, 2.0);
  if (cursor >= nd) {
    cursor = std::fmod(cursor, nd);
  }
  return std::isfinite(sample) ? sample : 0.0f;
}

bool bank_has_usable_loops(const EngineSampleBank* bank) {
  if (!bank || bank->on_load_loops.empty()) return false;
  for (const auto& loop : bank->on_load_loops) {
    if (!loop.mono_pcm.empty()) return true;
  }
  return false;
}

void write_u16_le(std::ostream& os, uint16_t v) {
  const char b[2] = {
      static_cast<char>(v & 0xFFu),
      static_cast<char>((v >> 8) & 0xFFu),
  };
  os.write(b, 2);
}

void write_u32_le(std::ostream& os, uint32_t v) {
  const char b[4] = {
      static_cast<char>(v & 0xFFu),
      static_cast<char>((v >> 8) & 0xFFu),
      static_cast<char>((v >> 16) & 0xFFu),
      static_cast<char>((v >> 24) & 0xFFu),
  };
  os.write(b, 4);
}

}  // namespace

bool decode_mp3_stereo_interleaved(std::span<const uint8_t> mp3_bytes,
                                   std::vector<float>& stereo_out,
                                   int& out_rate,
                                   std::string* error) {
  stereo_out.clear();
  out_rate = 0;
  if (mp3_bytes.empty()) {
    if (error) *error = "empty mp3 buffer";
    return false;
  }

  drmp3 dec{};
  if (drmp3_init_memory(&dec, mp3_bytes.data(), mp3_bytes.size(), nullptr) == 0) {
    if (error) *error = "failed to decode mp3 stream";
    return false;
  }

  const int ch = static_cast<int>(dec.channels);
  const int sr = static_cast<int>(dec.sampleRate);
  if (ch <= 0 || sr <= 0) {
    drmp3_uninit(&dec);
    if (error) *error = "invalid mp3 stream format";
    return false;
  }

  constexpr drmp3_uint64 kChunkFrames = 4096;
  std::vector<float> scratch(static_cast<size_t>(kChunkFrames) * static_cast<size_t>(ch));
  for (;;) {
    const drmp3_uint64 got = drmp3_read_pcm_frames_f32(&dec, kChunkFrames, scratch.data());
    if (got == 0) break;
    const size_t base = stereo_out.size();
    stereo_out.resize(base + static_cast<size_t>(got) * 2u);
    if (ch == 1) {
      for (drmp3_uint64 i = 0; i < got; ++i) {
        const float s = scratch[static_cast<size_t>(i)];
        stereo_out[base + static_cast<size_t>(i) * 2u] = s;
        stereo_out[base + static_cast<size_t>(i) * 2u + 1u] = s;
      }
    } else {
      for (drmp3_uint64 i = 0; i < got; ++i) {
        const size_t src = static_cast<size_t>(i) * static_cast<size_t>(ch);
        stereo_out[base + static_cast<size_t>(i) * 2u] = scratch[src];
        stereo_out[base + static_cast<size_t>(i) * 2u + 1u] = scratch[src + 1u];
      }
    }
  }
  drmp3_uninit(&dec);

  if (stereo_out.empty()) {
    if (error) *error = "mp3 stream decoded zero pcm frames";
    return false;
  }
  out_rate = sr;
  return true;
}

namespace {

std::string_view trim_ascii_ws(std::string_view sv) {
  while (!sv.empty() &&
         (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
    sv.remove_prefix(1u);
  }
  while (!sv.empty() &&
         (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
    sv.remove_suffix(1u);
  }
  return sv;
}

std::string split_camel_case_token(std::string_view tok) {
  std::string out;
  out.reserve(tok.size() + 8u);
  for (size_t i = 0; i < tok.size(); ++i) {
    const unsigned char cur = static_cast<unsigned char>(tok[i]);
    if (i > 0u) {
      const unsigned char prev = static_cast<unsigned char>(tok[i - 1u]);
      const bool has_next = (i + 1u < tok.size());
      const unsigned char next = has_next ? static_cast<unsigned char>(tok[i + 1u]) : 0u;
      const bool lower_to_upper = (std::islower(prev) != 0) && (std::isupper(cur) != 0);
      const bool acronym_to_word =
          (std::isupper(prev) != 0) && (std::isupper(cur) != 0) && has_next && (std::islower(next) != 0);
      const bool lower_to_digit = (std::islower(prev) != 0) && (std::isdigit(cur) != 0);
      const bool digit_to_upper = (std::isdigit(prev) != 0) && (std::isupper(cur) != 0);
      if (lower_to_upper || acronym_to_word || lower_to_digit || digit_to_upper) {
        out.push_back(' ');
      }
    }
    out.push_back(static_cast<char>(cur));
  }
  return out;
}

std::string map_fh2_station_token(std::string_view token) {
  const std::string low = lower_ascii(token);
  if (low == "r1" || low == "pulse" || low == "horizonpulse" || low == "horizon_pulse") {
    return "Horizon Pulse";
  }
  if (low == "r2" || low == "bass" || low == "bassarena" || low == "horizonbassarena" ||
      low == "horizon_bass_arena") {
    return "Horizon Bass Arena";
  }
  if (low == "r3" || low == "xs" || low == "horizonxs" || low == "horizon_xs") {
    return "Horizon XS";
  }
  if (low == "r4" || low == "hospital" || low == "hospitalrecords" || low == "hospital_records") {
    return "Hospital Records";
  }
  if (low == "r5" || low == "ninja" || low == "ninjatune" || low == "ninja_tune") {
    return "Ninja Tune";
  }
  if (low == "r6" || low == "levante" || low == "levantefm" || low == "levante_fm") {
    return "Levante FM";
  }
  if (low == "innovative" || low == "innovativeleisure" || low == "innovative_leisure") {
    return "Innovative Leisure";
  }
  if (low == "autoshow") return "Festival Autoshow";
  if (low == "prerace" || low == "pre_race") return "Festival Pre-Race";
  if (low == "paintshop" || low == "paint_shop") return "Festival Paintshop";
  return {};
}

std::string detect_fh2_station_from_path(std::string_view path,
                                         const std::vector<std::string_view>& stem_tokens,
                                         std::string_view fallback_station) {
  // 1. Check directory path segments from innermost parent outward.
  std::vector<std::string_view> segments;
  size_t pos = 0;
  while (pos < path.size()) {
    size_t sep = path.find_first_of("/\\", pos);
    if (sep == std::string_view::npos) break;  // final segment is filename
    if (sep > pos) {
      segments.push_back(path.substr(pos, sep - pos));
    }
    pos = sep + 1u;
  }
  for (size_t i = segments.size(); i > 0u; --i) {
    const std::string mapped = map_fh2_station_token(segments[i - 1u]);
    if (!mapped.empty()) return mapped;
  }

  // 2. Fallback: check underscore-delimited filename tokens.
  for (std::string_view tok : stem_tokens) {
    const std::string mapped = map_fh2_station_token(tok);
    if (!mapped.empty()) return mapped;
  }

  // 3. Substring fallback on full path for compound names (e.g. HorizonPulse / HospitalRecords).
  const std::string low = lower_ascii(path);
  if (low.find("horizonpulse") != std::string::npos || low.find("pulse") != std::string::npos) {
    return "Horizon Pulse";
  }
  if (low.find("bassarena") != std::string::npos || low.find("bass") != std::string::npos) {
    return "Horizon Bass Arena";
  }
  if (low.find("horizonxs") != std::string::npos) return "Horizon XS";
  if (low.find("hospital") != std::string::npos) return "Hospital Records";
  if (low.find("ninja") != std::string::npos) return "Ninja Tune";
  if (low.find("levante") != std::string::npos) return "Levante FM";
  if (low.find("autoshow") != std::string::npos) return "Festival Autoshow";
  if (low.find("prerace") != std::string::npos) return "Festival Pre-Race";
  if (low.find("paintshop") != std::string::npos) return "Festival Paintshop";
  return std::string(fallback_station);
}

bool is_music_prefix_token(std::string_view low) {
  static constexpr const char* kPrefixes[] = {
      "hz2",      "fh2",       "hz1",       "fh1",         "radio",    "music",   "r1",
      "r2",       "r3",        "r4",        "r5",          "r6",       "pulse",   "bass",
      "bassarena","xs",        "hospital",  "ninja",       "ninjatune","levante", "levantefm",
      "autoshow", "prerace",   "paintshop", "festival",    "menu",
  };
  for (const char* p : kPrefixes) {
    if (low == p) return true;
  }
  return false;
}

bool is_music_trailing_tech_token(std::string_view low) {
  return low == "loop" || low == "48k" || low == "44k" || low == "xma" || low == "stem";
}

std::vector<std::string_view> split_underscores(std::string_view stem) {
  std::vector<std::string_view> out;
  size_t pos = 0;
  while (pos < stem.size()) {
    size_t sep = stem.find('_', pos);
    if (sep == std::string_view::npos) {
      if (pos < stem.size()) out.push_back(stem.substr(pos));
      break;
    }
    if (sep > pos) out.push_back(stem.substr(pos, sep - pos));
    pos = sep + 1u;
  }
  return out;
}

std::vector<Fh2RadioLstEntry> parse_fh2_radio_lst_impl(std::string_view lst_text, bool is_vo) {
  std::vector<Fh2RadioLstEntry> result;
  if (lst_text.size() >= 3u && static_cast<unsigned char>(lst_text[0]) == 0xEFu &&
      static_cast<unsigned char>(lst_text[1]) == 0xBBu && static_cast<unsigned char>(lst_text[2]) == 0xBFu) {
    lst_text.remove_prefix(3u);
  }

  int subsound_index = 0;
  size_t pos = 0;
  while (pos < lst_text.size()) {
    size_t eol = lst_text.find('\n', pos);
    std::string_view raw_line =
        (eol == std::string_view::npos) ? lst_text.substr(pos) : lst_text.substr(pos, eol - pos);
    pos = (eol == std::string_view::npos) ? lst_text.size() : (eol + 1u);

    raw_line = trim_ascii_ws(raw_line);
    if (raw_line.empty()) continue;

    const int current_idx = subsound_index++;
    const size_t comma = raw_line.find(',');
    const std::string_view path_part =
        trim_ascii_ws((comma == std::string_view::npos) ? raw_line : raw_line.substr(0u, comma));
    if (path_part.empty()) continue;

    const size_t slash = path_part.find_last_of("/\\");
    std::string_view fname = (slash == std::string_view::npos) ? path_part : path_part.substr(slash + 1u);
    const size_t dot = fname.find_last_of('.');
    std::string_view stem = (dot == std::string_view::npos) ? fname : fname.substr(0u, dot);
    const std::string low_stem = lower_ascii(stem);
    if (low_stem.empty() || low_stem.find("blank") != std::string::npos) {
      continue;
    }

    auto tokens = split_underscores(stem);
    Fh2RadioLstEntry entry{};
    entry.fsb_subsound_index = current_idx;
    entry.raw_path = std::string(path_part);
    entry.station = detect_fh2_station_from_path(path_part, tokens, is_vo ? "Horizon Festival" : "Horizon Pulse");

    if (is_vo) {
      entry.is_stinger = (low_stem.find("stinger") != std::string::npos ||
                          low_stem.find("ident") != std::string::npos ||
                          low_stem.find("bumper") != std::string::npos ||
                          low_stem.find("sweeper") != std::string::npos ||
                          low_stem.find("jingle") != std::string::npos);
      // Strip leading game/category markers (HZ2/FH2/VO) for a readable VO title.
      size_t start = 0;
      while (start + 1u < tokens.size()) {
        const std::string lt = lower_ascii(tokens[start]);
        if (lt == "hz2" || lt == "fh2" || lt == "hz1" || lt == "fh1" || lt == "vo" || lt == "en") {
          ++start;
        } else {
          break;
        }
      }
      if (low_stem.find("ben") != std::string::npos && low_stem.find("ashley") != std::string::npos) {
        entry.artist = "Ben & Ashley";
      } else if (low_stem.find("ben_") != std::string::npos || low_stem.rfind("ben", 0) == 0) {
        entry.artist = "Ben";
      } else if (low_stem.find("ashley") != std::string::npos) {
        entry.artist = "Ashley";
      }
      std::string title;
      for (size_t i = start; i < tokens.size(); ++i) {
        if (!title.empty()) title.push_back(' ');
        title += split_camel_case_token(tokens[i]);
      }
      entry.title = title.empty() ? split_camel_case_token(stem) : std::move(title);
    } else {
      size_t start = 0;
      while (start + 1u < tokens.size() && is_music_prefix_token(lower_ascii(tokens[start]))) {
        ++start;
      }
      size_t end = tokens.size();
      while (end > start + 1u && is_music_trailing_tech_token(lower_ascii(tokens[end - 1u]))) {
        --end;
      }
      const size_t count = end - start;
      if (count >= 2u) {
        entry.artist = split_camel_case_token(tokens[start]);
        std::string title;
        for (size_t i = start + 1u; i < end; ++i) {
          if (!title.empty()) title.push_back(' ');
          title += split_camel_case_token(tokens[i]);
        }
        entry.title = std::move(title);
      } else if (count == 1u) {
        const std::string_view single = tokens[start];
        const size_t dash = single.find('-');
        if (dash != std::string_view::npos && dash > 0u && dash + 1u < single.size()) {
          entry.artist = split_camel_case_token(trim_ascii_ws(single.substr(0u, dash)));
          entry.title = split_camel_case_token(trim_ascii_ws(single.substr(dash + 1u)));
        } else {
          entry.title = split_camel_case_token(single);
        }
      } else {
        entry.title = split_camel_case_token(stem);
      }
    }

    result.push_back(std::move(entry));
  }
  return result;
}

}  // namespace

std::vector<Fh2RadioLstEntry> parse_fh2_radio_music_lst(std::string_view lst_text) {
  return parse_fh2_radio_lst_impl(lst_text, false);
}

std::vector<Fh2RadioLstEntry> parse_fh2_radio_vo_lst(std::string_view lst_text) {
  return parse_fh2_radio_lst_impl(lst_text, true);
}

LiveMultiTitleMixer::LiveMultiTitleMixer()
    : profile_buf_(ProfileParams{}), telemetry_buf_(LiveAudioTelemetry{}) {
  configure(audio_profile_for_game("fh2"), 48000);
}

LiveMultiTitleMixer::~LiveMultiTitleMixer() = default;

void LiveMultiTitleMixer::configure(const AudioTitleProfile& profile, int sample_rate) {
  const int sr = std::clamp(sample_rate, 8000, 192000);
  const uint32_t fev_ver = default_fev_version_for_profile(profile);

  ProfileParams p{};
  p.sample_rate = sr;
  p.fev_version = fev_ver;
  p.engine_intake_gain = std::clamp(profile.engine_intake_gain, 0.0f, 3.0f);
  p.engine_exhaust_gain = std::clamp(profile.engine_exhaust_gain, 0.0f, 3.0f);
  p.gearbox_whine_gain = std::clamp(profile.gearbox_whine_gain, 0.0f, 2.0f);
  p.tyre_screech_threshold = std::clamp(profile.tyre_screech_threshold, 0.02f, 1.5f);
  p.tyre_screech_gain = std::clamp(profile.tyre_screech_gain, 0.0f, 3.0f);
  p.curb_rumble_gain = std::clamp(profile.curb_rumble_gain, 0.0f, 3.0f);
  p.cockpit_reverb_wet = std::clamp(profile.cockpit_reverb_wet, 0.0f, 1.0f);
  p.pit_lane_ambience_gain = std::clamp(profile.pit_lane_ambience_gain, 0.0f, 2.0f);
  p.uses_loose_xma_music = profile.uses_loose_xma_music;

  configured_sample_rate_.store(sr, std::memory_order_release);
  configured_fev_version_.store(fev_ver, std::memory_order_release);
  music_volume_.store(std::clamp(profile.music_default_gain, 0.0f, 2.0f), std::memory_order_relaxed);
  profile_buf_.write(p);
}

void LiveMultiTitleMixer::set_fev_version(uint32_t fev_version) {
  configured_fev_version_.store(fev_version, std::memory_order_release);
}

uint32_t LiveMultiTitleMixer::fev_version() const {
  return configured_fev_version_.load(std::memory_order_acquire);
}

int LiveMultiTitleMixer::sample_rate() const {
  return configured_sample_rate_.load(std::memory_order_acquire);
}

void LiveMultiTitleMixer::set_telemetry(const LiveAudioTelemetry& tel) {
  telemetry_buf_.write(tel);
}

void LiveMultiTitleMixer::set_master_volume(float vol) {
  master_volume_.store(std::clamp(sanitize_float(vol, 1.0f), 0.0f, 2.0f), std::memory_order_relaxed);
}

float LiveMultiTitleMixer::master_volume() const {
  return master_volume_.load(std::memory_order_relaxed);
}

void LiveMultiTitleMixer::set_music_volume(float vol) {
  music_volume_.store(std::clamp(sanitize_float(vol, 0.4f), 0.0f, 2.0f), std::memory_order_relaxed);
}

float LiveMultiTitleMixer::music_volume() const {
  return music_volume_.load(std::memory_order_relaxed);
}

void LiveMultiTitleMixer::set_muted(bool muted) {
  muted_.store(muted, std::memory_order_release);
}

bool LiveMultiTitleMixer::muted() const {
  return muted_.load(std::memory_order_acquire);
}

void LiveMultiTitleMixer::set_music_pcm(std::shared_ptr<const std::vector<float>> interleaved_stereo,
                                        int src_rate,
                                        std::string title,
                                        std::string station) {
  {
    std::lock_guard<std::mutex> lk(meta_mu_);
    music_title_ = std::move(title);
    music_station_ = std::move(station);
  }

  std::lock_guard<std::mutex> writer_lk(music_writer_mu_);
  const size_t frames = (interleaved_stereo && src_rate > 0) ? (interleaved_stereo->size() / 2u) : 0u;
  if (frames == 0u) {
    active_music_slot_.store(-1, std::memory_order_seq_cst);
    const int pinned = rt_pinned_slot_.load(std::memory_order_seq_cst);
    for (int i = 0; i < kMusicSlots; ++i) {
      if (i != pinned) {
        music_slots_[static_cast<size_t>(i)] = MusicSlot{};
      }
    }
    return;
  }

  const int current_active = active_music_slot_.load(std::memory_order_acquire);
  const int pinned = rt_pinned_slot_.load(std::memory_order_seq_cst);
  int chosen = -1;
  for (int i = 0; i < kMusicSlots; ++i) {
    if (i != current_active && i != pinned) {
      chosen = i;
      break;
    }
  }
  if (chosen < 0) {
    // Impossible with kMusicSlots >= 3 (at most 2 slots are active/pinned).
    return;
  }

  auto& slot = music_slots_[static_cast<size_t>(chosen)];
  slot.owner = std::move(interleaved_stereo);
  slot.data = slot.owner->data();
  slot.frames = frames;
  slot.src_rate = std::clamp(src_rate, 8000, 192000);
  slot.generation = ++music_gen_counter_;

  // Publish new slot atomically; seq_cst pairs with RT hazard-slot validation.
  active_music_slot_.store(chosen, std::memory_order_seq_cst);

  // Reclaim stale owners in unpinned, inactive slots on the main thread so
  // memory is never freed on the RT audio thread.
  const int pinned_after = rt_pinned_slot_.load(std::memory_order_seq_cst);
  for (int i = 0; i < kMusicSlots; ++i) {
    if (i != chosen && i != pinned_after && music_slots_[static_cast<size_t>(i)].owner) {
      music_slots_[static_cast<size_t>(i)] = MusicSlot{};
    }
  }
}

void LiveMultiTitleMixer::set_engine_sample_bank(std::shared_ptr<const EngineSampleBank> bank) {
  const bool valid = bank_has_usable_loops(bank.get());
  {
    std::lock_guard<std::mutex> lk(meta_mu_);
    active_engine_bank_name_ = valid ? bank->bank_name : std::string{};
  }

  std::lock_guard<std::mutex> writer_lk(engine_bank_writer_mu_);
  if (!valid) {
    active_engine_bank_slot_.store(-1, std::memory_order_seq_cst);
    stat_using_real_engine_samples_.store(false, std::memory_order_relaxed);
    const int pinned = rt_pinned_engine_slot_.load(std::memory_order_seq_cst);
    for (int i = 0; i < kEngineBankSlots; ++i) {
      if (i != pinned) {
        engine_bank_slots_[static_cast<size_t>(i)] = EngineBankSlot{};
      }
    }
    return;
  }

  const int current_active = active_engine_bank_slot_.load(std::memory_order_acquire);
  const int pinned = rt_pinned_engine_slot_.load(std::memory_order_seq_cst);
  int chosen = -1;
  for (int i = 0; i < kEngineBankSlots; ++i) {
    if (i != current_active && i != pinned) {
      chosen = i;
      break;
    }
  }
  if (chosen < 0) {
    return;
  }

  auto& slot = engine_bank_slots_[static_cast<size_t>(chosen)];
  slot.owner = std::move(bank);
  slot.bank = slot.owner.get();
  slot.generation = ++engine_bank_gen_counter_;

  // Publish new slot atomically; seq_cst pairs with RT hazard-slot validation.
  active_engine_bank_slot_.store(chosen, std::memory_order_seq_cst);
  stat_using_real_engine_samples_.store(true, std::memory_order_relaxed);

  // Reclaim stale owners in unpinned, inactive slots on the main thread so
  // memory is never freed on the RT audio thread.
  const int pinned_after = rt_pinned_engine_slot_.load(std::memory_order_seq_cst);
  for (int i = 0; i < kEngineBankSlots; ++i) {
    if (i != chosen && i != pinned_after && engine_bank_slots_[static_cast<size_t>(i)].owner) {
      engine_bank_slots_[static_cast<size_t>(i)] = EngineBankSlot{};
    }
  }
}

bool LiveMultiTitleMixer::using_real_engine_samples() const {
  return active_engine_bank_slot_.load(std::memory_order_acquire) >= 0;
}

std::string LiveMultiTitleMixer::active_engine_bank_name() const {
  std::lock_guard<std::mutex> lk(meta_mu_);
  return active_engine_bank_name_;
}

void LiveMultiTitleMixer::trigger_vo_duck(float duration_sec, std::string subtitle) {
  const float clean_dur = std::max(0.0f, sanitize_float(duration_sec, 0.0f));
  {
    std::lock_guard<std::mutex> lk(meta_mu_);
    vo_subtitle_ = (clean_dur > 0.0f) ? std::move(subtitle) : std::string{};
  }
  vo_duck_duration_sec_.store(clean_dur, std::memory_order_relaxed);
  vo_duck_active_.store(clean_dur > 0.0f, std::memory_order_release);
  vo_duck_seq_.fetch_add(1u, std::memory_order_release);
}

std::string LiveMultiTitleMixer::active_subtitle() const {
  if (!vo_duck_active_.load(std::memory_order_acquire)) return {};
  std::lock_guard<std::mutex> lk(meta_mu_);
  return vo_subtitle_;
}

std::string LiveMultiTitleMixer::current_music_title() const {
  std::lock_guard<std::mutex> lk(meta_mu_);
  return music_title_;
}

std::string LiveMultiTitleMixer::current_music_station() const {
  std::lock_guard<std::mutex> lk(meta_mu_);
  return music_station_;
}

void LiveMultiTitleMixer::trigger_gearshift_pop() {
  gearshift_pop_seq_.fetch_add(1u, std::memory_order_release);
}

void LiveMultiTitleMixer::trigger_collision_thud(float strength) {
  const float clamped = std::clamp(sanitize_float(strength, 0.0f), 0.0f, 1.5f);
  if (clamped <= 0.01f) return;
  collision_pending_strength_.store(clamped, std::memory_order_relaxed);
  collision_seq_.fetch_add(1u, std::memory_order_release);
}

void LiveMultiTitleMixer::render_interleaved_f32(float* out_stereo, size_t frames) {
  if (!out_stereo || frames == 0u) return;

  const bool paused = gameplay_paused_.load(std::memory_order_relaxed);
  profile_buf_.read(rt_profile_);
  const bool fresh_tel = telemetry_buf_.read(rt_tel_);

  const int sr = std::clamp(rt_profile_.sample_rate, 8000, 192000);
  const double inv_sr = 1.0 / static_cast<double>(sr);
  const uint32_t fev_ver = configured_fev_version_.load(std::memory_order_relaxed);
  const bool is_fm3_profile = (fev_ver == kFevVersionFm3) || rt_profile_.uses_loose_xma_music;

  const bool is_muted = muted_.load(std::memory_order_acquire);
  const float master_vol = master_volume_.load(std::memory_order_relaxed);
  const float music_vol = music_volume_.load(std::memory_order_relaxed);
  const float engine_level = engine_volume_.load(std::memory_order_relaxed);
  const float effects_level = sfx_volume_.load(std::memory_order_relaxed);

  // 2. Consume VO ducking trigger.
  const uint32_t vo_seq = vo_duck_seq_.load(std::memory_order_acquire);
  if (vo_seq != rt_vo_duck_seq_) {
    rt_vo_duck_seq_ = vo_seq;
    const float dur = std::max(0.0f, vo_duck_duration_sec_.load(std::memory_order_relaxed));
    vo_duck_remaining_samples_ = static_cast<uint64_t>(std::llround(static_cast<double>(dur) * static_cast<double>(sr)));
  }

  // 3. Consume one-shot transient triggers + telemetry-driven shifts/impacts.
  bool trigger_pop = false;
  float trigger_pop_env = 0.0f;
  bool trigger_turbo = false;

  const uint32_t pop_seq = gearshift_pop_seq_.load(std::memory_order_acquire);
  if (pop_seq != rt_pop_seq_) {
    rt_pop_seq_ = pop_seq;
    trigger_pop = true;
    trigger_pop_env = 1.0f;
  }

  const uint32_t col_seq = collision_seq_.load(std::memory_order_acquire);
  if (col_seq != rt_collision_seq_) {
    rt_collision_seq_ = col_seq;
    const float s = std::clamp(collision_pending_strength_.load(std::memory_order_relaxed), 0.1f, 1.5f);
    thud_strength_ = std::max(thud_strength_, s);
    thud_env_ = 1.0f;
    phase_thud_ = 0.0;
  }

  const double raw_rpm = sanitize_double(rt_tel_.rpm, 900.0);
  const double raw_redline = std::clamp(sanitize_double(rt_tel_.redline_rpm, 7500.0), 3000.0, 16000.0);
  const double raw_throttle = std::clamp(sanitize_double(rt_tel_.throttle, 0.0), 0.0, 1.0);
  const double raw_brake = std::clamp(sanitize_double(rt_tel_.brake, 0.0), 0.0, 1.0);
  const double raw_speed = std::clamp(sanitize_double(rt_tel_.speed_mps, 0.0), 0.0, 140.0);
  const double raw_slip = std::clamp(sanitize_double(rt_tel_.slip_mag, 0.0), 0.0, 3.0);
  const double raw_col = std::clamp(sanitize_double(rt_tel_.collision_impulse, 0.0), 0.0, 2.0);
  const float raw_aero = std::clamp(sanitize_float(rt_tel_.active_aero, 0.0f), 0.0f, 1.0f);
  const float raw_offroad = std::clamp(sanitize_float(rt_tel_.offroad_surface_01, 0.0f), 0.0f, 1.0f);
  const float raw_traffic_passby = std::clamp(sanitize_float(rt_tel_.traffic_passby_01, 0.0f), 0.0f, 1.0f);
  const float raw_traffic_doppler = std::clamp(sanitize_float(rt_tel_.traffic_doppler_shift, 0.0f), -1.0f, 1.0f);

  if (fresh_tel) {
    if (rt_tel_.gear != prev_gear_) {
      if (prev_gear_ > 0 && rt_tel_.gear > 0 && raw_rpm > raw_redline * 0.45) {
        trigger_pop = true;
        trigger_pop_env = std::max(trigger_pop_env, 0.72f);
      }
      prev_gear_ = rt_tel_.gear;
    }
    if (prev_raw_throttle_ > 0.65 && raw_throttle < 0.25 && raw_rpm > raw_redline * 0.55) {
      trigger_turbo = true;
    }
    prev_raw_throttle_ = raw_throttle;

    if (raw_col > 0.08 && raw_col > prev_collision_impulse_ + 0.04) {
      thud_strength_ = std::max(thud_strength_, static_cast<float>(std::min(1.5, raw_col)));
      thud_env_ = 1.0f;
      phase_thud_ = 0.0;
    }
    prev_collision_impulse_ = raw_col;
  }

  // 4. Hazard-pin the active pre-decoded music slot (lock-free, zero allocations).
  int pinned_slot = -1;
  for (int attempt = 0; attempt < 8; ++attempt) {
    const int cand = active_music_slot_.load(std::memory_order_acquire);
    rt_pinned_slot_.store(cand, std::memory_order_seq_cst);
    if (active_music_slot_.load(std::memory_order_seq_cst) == cand) {
      pinned_slot = cand;
      break;
    }
    rt_pinned_slot_.store(-1, std::memory_order_release);
  }

  const float* music_data = nullptr;
  size_t music_frames = 0;
  int music_src_rate = sr;
  if (pinned_slot >= 0 && pinned_slot < kMusicSlots) {
    const auto& slot = music_slots_[static_cast<size_t>(pinned_slot)];
    if (slot.data != nullptr && slot.frames > 0u && slot.src_rate > 0) {
      music_data = slot.data;
      music_frames = slot.frames;
      music_src_rate = slot.src_rate;
      if (slot.generation != rt_music_gen_) {
        rt_music_gen_ = slot.generation;
        music_cursor_ = 0.0;
      }
    }
  }

  const double music_step =
      (music_frames > 0u) ? (static_cast<double>(music_src_rate) / static_cast<double>(sr)) : 0.0;

  // 4b. Hazard-pin the active real engine sample bank slot (lock-free, zero allocations).
  int pinned_engine_slot = -1;
  for (int attempt = 0; attempt < 8; ++attempt) {
    const int cand = active_engine_bank_slot_.load(std::memory_order_acquire);
    rt_pinned_engine_slot_.store(cand, std::memory_order_seq_cst);
    if (active_engine_bank_slot_.load(std::memory_order_seq_cst) == cand) {
      pinned_engine_slot = cand;
      break;
    }
    rt_pinned_engine_slot_.store(-1, std::memory_order_release);
  }

  const EngineSampleBank* engine_bank = nullptr;
  if (pinned_engine_slot >= 0 && pinned_engine_slot < kEngineBankSlots) {
    const auto& eslot = engine_bank_slots_[static_cast<size_t>(pinned_engine_slot)];
    if (eslot.bank != nullptr && !eslot.bank->on_load_loops.empty()) {
      engine_bank = eslot.bank;
      if (eslot.generation != rt_engine_bank_gen_) {
        rt_engine_bank_gen_ = eslot.generation;
        on_phase_[0] = on_phase_[1] = 0.0;
        on_loop_idx_[0] = on_loop_idx_[1] = -1;
        off_phase_[0] = off_phase_[1] = 0.0;
        off_loop_idx_[0] = off_loop_idx_[1] = -1;
        gearshift_sample_active_ = false;
        gearshift_sample_cursor_ = 0.0;
        turbo_sample_active_ = false;
        turbo_sample_cursor_ = 0.0;
        tyre_sample_cursor_ = 0.0;
      }
    }
  }
  const bool using_real_bank = (engine_bank != nullptr);

  if (trigger_pop) {
    if (using_real_bank && !engine_bank->gearshift_pcm.empty()) {
      gearshift_sample_active_ = true;
      gearshift_sample_cursor_ = 0.0;
    } else {
      pop_env_ = std::max(pop_env_, trigger_pop_env);
    }
  }
  if (trigger_turbo && using_real_bank && !engine_bank->turbo_blowoff_pcm.empty()) {
    turbo_sample_active_ = true;
    turbo_sample_cursor_ = 0.0;
  }

  // 5. Fast muted path: exact zero output while keeping VO timers and music cursor advancing.
  if (is_muted || master_vol <= 1.0e-6f) {
    std::memset(out_stereo, 0, frames * 2u * sizeof(float));
    if (vo_duck_remaining_samples_ > 0u) {
      vo_duck_remaining_samples_ =
          (vo_duck_remaining_samples_ > frames) ? (vo_duck_remaining_samples_ - frames) : 0u;
    }
    if (vo_duck_remaining_samples_ == 0u && vo_duck_seq_.load(std::memory_order_acquire) == rt_vo_duck_seq_) {
      vo_duck_active_.store(false, std::memory_order_release);
    }
    if (music_frames > 0u) {
      music_cursor_ += music_step * static_cast<double>(frames);
      const double mf = static_cast<double>(music_frames);
      if (music_cursor_ >= mf) {
        music_cursor_ = std::fmod(music_cursor_, mf);
      }
    }
    rt_pinned_slot_.store(-1, std::memory_order_release);
    rt_pinned_engine_slot_.store(-1, std::memory_order_release);
    stat_frames_rendered_.fetch_add(frames, std::memory_order_relaxed);
    stat_peak_abs_.store(0.0f, std::memory_order_relaxed);
    stat_rms_.store(0.0f, std::memory_order_relaxed);
    stat_music_playing_.store(false, std::memory_order_relaxed);
    stat_using_real_engine_samples_.store(using_real_bank, std::memory_order_relaxed);
    return;
  }

  // 6. Per-block filter coefficients (all scalar, stack-only).
  const double sr_d = static_cast<double>(sr);
  const double target_rpm =
      (raw_rpm > 50.0)
          ? (using_real_bank ? std::clamp(raw_rpm, 650.0, raw_redline * 1.08) : std::clamp(raw_rpm, 600.0, 14000.0))
          : 600.0;
  const float target_engine_on = (raw_rpm > 50.0) ? 1.0f : 0.0f;
  const double kSmoothFast = 1.0 - std::exp(-inv_sr / 0.012);
  const double kSmoothMed = 1.0 - std::exp(-inv_sr / 0.025);
  const float kDuckAttack = 1.0f - std::exp(static_cast<float>(-inv_sr / 0.020));
  const float kDuckRelease = 1.0f - std::exp(static_cast<float>(-inv_sr / 0.140));
  const float kPopDecay = std::exp(static_cast<float>(-inv_sr / 0.065));
  const float kThudDecay = std::exp(static_cast<float>(-inv_sr / 0.155));
  const float kExhaustLpAlpha = 1.0f - std::exp(static_cast<float>(-kTwoPi * (is_fm3_profile ? 1650.0 : 1250.0) * inv_sr));
  const float kCoastLpAlpha = 1.0f - std::exp(static_cast<float>(-kTwoPi * 720.0 * inv_sr));
  const float kWindLpAlpha = 1.0f - std::exp(static_cast<float>(-kTwoPi * 480.0 * inv_sr));
  const float kThudLpAlpha = 1.0f - std::exp(static_cast<float>(-kTwoPi * 190.0 * inv_sr));
  const float kPopLpAlpha = 1.0f - std::exp(static_cast<float>(-kTwoPi * 1400.0 * inv_sr));
  const float kReverbAlpha = 1.0f - std::exp(static_cast<float>(-kTwoPi * 360.0 * inv_sr));
  const float kGravelLpAlpha = 1.0f - std::exp(static_cast<float>(-kTwoPi * 950.0 * inv_sr));
  const float kGravelHiAlpha = 1.0f - std::exp(static_cast<float>(-kTwoPi * 4800.0 * inv_sr));
  const float kChassisLpAlpha = 1.0f - std::exp(static_cast<float>(-kTwoPi * 95.0 * inv_sr));
  const float kPebbleDecay = std::exp(static_cast<float>(-inv_sr / 0.014));

  // Title-specific harmonic voicing: FM3 (0x3700) motorsport circuit vs FH2 (0x4000) open-world.
  const double firing_mult = is_fm3_profile ? 2.5 : 2.0;
  const float h4_weight = is_fm3_profile ? 0.16f : 0.09f;
  const float h5_weight = is_fm3_profile ? 0.10f : 0.05f;
  const float sub_weight = is_fm3_profile ? 0.14f : 0.22f;
  const float exhaust_scale = is_fm3_profile ? 0.30f : 0.27f;
  const float intake_scale = is_fm3_profile ? 0.17f : 0.15f;

  // Tyre bandpass center frequency based on surface type.
  double tyre_center_hz = 860.0;
  float tyre_tonal_mix = 0.58f;
  switch (rt_tel_.surface) {
    case 1:  // dirt / gravel
      tyre_center_hz = 410.0;
      tyre_tonal_mix = 0.15f;
      break;
    case 2:  // grass
      tyre_center_hz = 620.0;
      tyre_tonal_mix = 0.10f;
      break;
    case 3:  // curb / cobble
      tyre_center_hz = 260.0;
      tyre_tonal_mix = 0.22f;
      break;
    case 4:  // metal / bridge
      tyre_center_hz = 520.0;
      tyre_tonal_mix = 0.45f;
      break;
    case 5:  // mud
      tyre_center_hz = 300.0;
      tyre_tonal_mix = 0.12f;
      break;
    default:  // asphalt
      tyre_center_hz = is_fm3_profile ? 940.0 : 820.0;
      tyre_tonal_mix = 0.58f;
      break;
  }
  const float tyre_f = std::clamp(static_cast<float>(2.0 * std::sin(0.5 * kTwoPi * tyre_center_hz * inv_sr)), 0.02f, 0.85f);
  const float tyre_q_damp = (rt_tel_.surface == 0u) ? 0.38f : 0.72f;

  double sum_sq = 0.0;
  float block_peak = 0.0f;

  for (size_t i = 0; i < frames; ++i) {
    // Smooth telemetry parameters.
    smooth_rpm_ += (target_rpm - smooth_rpm_) * kSmoothFast;
    smooth_throttle_ += (raw_throttle - smooth_throttle_) * kSmoothFast;
    smooth_speed_ += (raw_speed - smooth_speed_) * kSmoothMed;
    smooth_slip_ += (raw_slip - smooth_slip_) * kSmoothFast;
    smooth_engine_on_ += (target_engine_on - smooth_engine_on_) * static_cast<float>(kSmoothFast);
    const float prev_aero = smooth_aero_;
    smooth_aero_ += (raw_aero - smooth_aero_) * static_cast<float>(kSmoothMed);
    const float aero_vel = std::fabs(smooth_aero_ - prev_aero) * static_cast<float>(sr);
    smooth_offroad_ += (raw_offroad - smooth_offroad_) * static_cast<float>(kSmoothMed);
    smooth_traffic_passby_ += (raw_traffic_passby - smooth_traffic_passby_) * static_cast<float>(kSmoothFast);
    smooth_traffic_doppler_ += (raw_traffic_doppler - smooth_traffic_doppler_) * static_cast<float>(kSmoothFast);

    // --- Engine multi-harmonic synthesis (primary fallback / 15% reinforcement with real bank) ---
    const double fund_hz = (smooth_rpm_ / 60.0) * firing_mult;
    phase_eng_ += kTwoPi * fund_hz * inv_sr;
    phase_intake_ += kTwoPi * (fund_hz * 1.5) * inv_sr;
    if (phase_eng_ >= kTwoPi) phase_eng_ -= kTwoPi;
    if (phase_intake_ >= kTwoPi) phase_intake_ -= kTwoPi;

    // Rev-limiter fuel cut stutter near redline.
    float limiter_gate = 1.0f;
    if (smooth_rpm_ >= raw_redline * 0.965 && smooth_throttle_ > 0.35) {
      const double lim_hz = is_fm3_profile ? 21.0 : 17.5;
      phase_limiter_ += kTwoPi * lim_hz * inv_sr;
      if (phase_limiter_ >= kTwoPi) phase_limiter_ -= kTwoPi;
      limiter_gate = (phase_limiter_ < (kTwoPi * 0.58)) ? 1.0f : 0.14f;
    }

    const float rpm_norm = static_cast<float>(std::clamp((smooth_rpm_ - 700.0) / std::max(1000.0, raw_redline - 700.0), 0.0, 1.1));
    const float load_env = (0.30f + 0.70f * static_cast<float>(smooth_throttle_)) * limiter_gate;

    const float raw_exhaust =
        sub_weight * static_cast<float>(std::sin(phase_eng_ * 0.5)) +
        0.52f * static_cast<float>(std::sin(phase_eng_)) +
        0.30f * static_cast<float>(std::sin(phase_eng_ * 2.0)) +
        0.16f * static_cast<float>(std::sin(phase_eng_ * 3.0)) +
        h4_weight * static_cast<float>(std::sin(phase_eng_ * 4.0)) +
        h5_weight * static_cast<float>(std::sin(phase_eng_ * 5.0));

    // Load-shaped soft saturation + exhaust low-pass resonance.
    const float drive_amt = 1.0f + 1.35f * static_cast<float>(smooth_throttle_) + 0.55f * rpm_norm;
    const float shaped_exhaust = std::tanh(raw_exhaust * drive_amt * 0.65f);
    exhaust_lp_ += (shaped_exhaust - exhaust_lp_) * kExhaustLpAlpha;
    const float proc_exhaust = (0.55f * exhaust_lp_ + 0.45f * shaped_exhaust) *
                               rt_profile_.engine_exhaust_gain * load_env * exhaust_scale * smooth_engine_on_;

    const float intake_wave =
        0.62f * static_cast<float>(std::sin(phase_intake_)) +
        0.38f * static_cast<float>(std::sin(phase_intake_ * 2.0));
    const float proc_intake = intake_wave * rt_profile_.engine_intake_gain *
                              (0.22f + 0.78f * static_cast<float>(smooth_throttle_)) *
                              (0.45f + 0.55f * rpm_norm) * intake_scale * smooth_engine_on_;

    float exhaust = proc_exhaust;
    float intake = proc_intake;
    if (using_real_bank) {
      const float on_sample =
          sample_sorted_loops(engine_bank->on_load_loops, on_phase_, on_loop_idx_, smooth_rpm_, sr_d);
      coast_lp_ += (on_sample - coast_lp_) * kCoastLpAlpha;

      float sample_engine = on_sample;
      if (!engine_bank->off_load_loops.empty()) {
        const float off_sample =
            sample_sorted_loops(engine_bank->off_load_loops, off_phase_, off_loop_idx_, smooth_rpm_, sr_d);
        const float load_mix = static_cast<float>(std::clamp(0.18 + 0.82 * smooth_throttle_, 0.0, 1.0));
        sample_engine = off_sample * (1.0f - load_mix) + on_sample * load_mix;
      } else if (smooth_throttle_ < 0.15) {
        const float coast_t = static_cast<float>(std::clamp((0.15 - smooth_throttle_) / 0.15, 0.0, 1.0));
        sample_engine = on_sample * (1.0f - coast_t) + (coast_lp_ * 0.72f) * coast_t;
      }

      const float avg_eng_gain = 0.5f * (rt_profile_.engine_exhaust_gain + rt_profile_.engine_intake_gain);
      const float sample_env =
          0.52f * (0.48f + 0.52f * static_cast<float>(smooth_throttle_)) * limiter_gate * smooth_engine_on_;
      const float real_eng = sample_engine * avg_eng_gain * sample_env;
      exhaust = real_eng * 0.75f + proc_exhaust * 0.15f;
      intake = real_eng * 0.25f + proc_intake * 0.15f;
    }

    // Sequential gearbox whine proportional to speed + RPM.
    const double whine_hz = 290.0 + smooth_speed_ * 25.0 + smooth_rpm_ * 0.055;
    phase_whine_ += kTwoPi * whine_hz * inv_sr;
    if (phase_whine_ >= kTwoPi) phase_whine_ -= kTwoPi;
    const float whine_speed_env = static_cast<float>(std::clamp(smooth_speed_ / 40.0, 0.0, 1.0));
    const float whine = static_cast<float>(std::sin(phase_whine_)) * rt_profile_.gearbox_whine_gain *
                        whine_speed_env * (0.55f + 0.45f * static_cast<float>(smooth_throttle_)) * 0.09f *
                        smooth_engine_on_;

    // Gearshift pop / exhaust backfire crackle (real one-shot sample if present, else procedural).
    const float white = next_noise(rng_state_);
    float pop_sig = 0.0f;
    if (using_real_bank && gearshift_sample_active_ && !engine_bank->gearshift_pcm.empty()) {
      pop_sig = sample_oneshot_linear(engine_bank->gearshift_pcm, engine_bank->gearshift_rate, sr_d,
                                      gearshift_sample_cursor_, gearshift_sample_active_) *
                0.52f;
    } else if (pop_env_ > 1.0e-4f) {
      pop_lp_ += (white - pop_lp_) * kPopLpAlpha;
      const float crackle = (pop_env_ > 0.55f) ? (0.65f * white + 0.35f * pop_lp_) : pop_lp_;
      pop_sig = crackle * pop_env_ * pop_env_ * (is_fm3_profile ? 0.38f : 0.34f);
      pop_env_ *= kPopDecay;
    } else {
      pop_env_ = 0.0f;
    }

    // Turbo blowoff valve one-shot (from bank sample when throttle lifts at boost RPM).
    float turbo_sig = 0.0f;
    if (using_real_bank && turbo_sample_active_ && !engine_bank->turbo_blowoff_pcm.empty()) {
      turbo_sig = sample_oneshot_linear(engine_bank->turbo_blowoff_pcm, engine_bank->turbo_blowoff_rate, sr_d,
                                        turbo_sample_cursor_, turbo_sample_active_) *
                  0.46f;
    }

    // --- Tyre scrub / screech (real bank loop if present, else filtered noise + tonal) ---
    const double eff_slip = smooth_slip_ + ((rt_tel_.handbrake && smooth_speed_ > 2.5) ? 0.55 : 0.0) +
                            ((raw_brake > 0.75 && smooth_speed_ > 10.0) ? 0.18 : 0.0);
    float tyre_sig = 0.0f;
    if (eff_slip > static_cast<double>(rt_profile_.tyre_screech_threshold) && smooth_speed_ > 1.5) {
      const float slip_env = static_cast<float>(
          std::clamp((eff_slip - static_cast<double>(rt_profile_.tyre_screech_threshold)) * 1.65, 0.0, 1.0));
      if (using_real_bank && !engine_bank->tyre_screech_pcm.empty()) {
        const double pitch_mult = 0.85 + 0.30 * static_cast<double>(slip_env);
        tyre_sig = sample_tyre_loop_linear(engine_bank->tyre_screech_pcm, engine_bank->tyre_screech_rate,
                                           pitch_mult, sr_d, tyre_sample_cursor_) *
                   slip_env * rt_profile_.tyre_screech_gain * 0.34f;
      } else {
        // State-variable bandpass on noise.
        const float hp = white - tyre_bp_y2_ - tyre_q_damp * tyre_bp_y1_;
        tyre_bp_y1_ += tyre_f * hp;
        tyre_bp_y2_ += tyre_f * tyre_bp_y1_;
        phase_tyre_ += kTwoPi * (tyre_center_hz + 170.0 * static_cast<double>(slip_env)) * inv_sr;
        if (phase_tyre_ >= kTwoPi) phase_tyre_ -= kTwoPi;
        const float tonal = static_cast<float>(std::sin(phase_tyre_));
        tyre_sig = (tyre_tonal_mix * tonal + (1.0f - tyre_tonal_mix) * std::clamp(tyre_bp_y1_, -1.5f, 1.5f)) *
                   slip_env * rt_profile_.tyre_screech_gain * 0.20f;
      }
    }

    // Curb / cobble rumble when driving over surface 3.
    float curb_sig = 0.0f;
    if (rt_tel_.surface == 3u && smooth_speed_ > 1.5) {
      phase_curb_ += kTwoPi * (30.0 + smooth_speed_ * 0.95) * inv_sr;
      if (phase_curb_ >= kTwoPi) phase_curb_ -= kTwoPi;
      const float spd_env = static_cast<float>(std::clamp(smooth_speed_ / 25.0, 0.0, 1.0));
      curb_sig = static_cast<float>(std::sin(phase_curb_)) * spd_env * rt_profile_.curb_rumble_gain * 0.16f;
    }

    // --- Aerodynamic wind rush + active-aero servo whoosh ---
    const float speed_norm = static_cast<float>(std::clamp(smooth_speed_ / 75.0, 0.0, 1.35));
    const float wind_gain = speed_norm * speed_norm * 0.085f;
    wind_lp1_ += (white - wind_lp1_) * kWindLpAlpha;
    wind_lp2_ += (wind_lp1_ - wind_lp2_) * kWindLpAlpha;
    float wind_sig = wind_lp2_ * wind_gain;

    // Active aero servo / airflow modulation when wing moves or deploys at speed.
    if (aero_vel > 0.02f || (smooth_aero_ > 0.05f && smooth_speed_ > 18.0)) {
      const double aero_hz = 220.0 + 340.0 * static_cast<double>(smooth_aero_) + smooth_speed_ * 2.5;
      phase_aero_ += kTwoPi * aero_hz * inv_sr;
      if (phase_aero_ >= kTwoPi) phase_aero_ -= kTwoPi;
      const float servo_env = std::clamp(aero_vel * 0.25f, 0.0f, 1.0f);
      const float drag_env = smooth_aero_ * static_cast<float>(std::clamp(smooth_speed_ / 60.0, 0.0, 1.0));
      wind_sig += (static_cast<float>(std::sin(phase_aero_)) * servo_env * 0.06f) +
                  (wind_lp1_ * drag_env * 0.045f);
    }

    // --- Collision impulse low-pass thud ---
    float thud_sig = 0.0f;
    if (thud_env_ > 1.0e-4f) {
      const double thud_hz = 38.0 + 78.0 * static_cast<double>(thud_env_);
      phase_thud_ += kTwoPi * thud_hz * inv_sr;
      if (phase_thud_ >= kTwoPi) phase_thud_ -= kTwoPi;
      thud_lp_ += (white - thud_lp_) * kThudLpAlpha;
      const float impact_body = 0.72f * static_cast<float>(std::sin(phase_thud_)) + 0.28f * thud_lp_;
      thud_sig = impact_body * thud_env_ * std::min(1.2f, thud_strength_) * 0.48f;
      thud_env_ *= kThudDecay;
    } else {
      thud_env_ = 0.0f;
      thud_strength_ = 0.0f;
    }

    // --- Stereo off-road gravel/dirt tyre crunch & chassis rumble (FH2-27) ---
    float offroad_l = 0.0f;
    float offroad_r = 0.0f;
    if (smooth_offroad_ > 0.05f && smooth_speed_ > 2.0) {
      const float white_r = next_noise(rng_state_);
      const float spd_env = static_cast<float>(std::clamp((smooth_speed_ - 2.0) / 28.0, 0.0, 1.0));
      const float intensity = smooth_offroad_ * (0.28f + 0.72f * spd_env);

      // Stereo-decorrelated band-limited gravel spray (~950 Hz .. 4.8 kHz).
      gravel_lp_l_ += (white - gravel_lp_l_) * kGravelLpAlpha;
      gravel_lp_r_ += (white_r - gravel_lp_r_) * kGravelLpAlpha;
      const float hp_l = white - gravel_lp_l_;
      const float hp_r = white_r - gravel_lp_r_;
      gravel_hi_l_ += (hp_l - gravel_hi_l_) * kGravelHiAlpha;
      gravel_hi_r_ += (hp_r - gravel_hi_r_) * kGravelHiAlpha;

      // Sparse impulsive wheel-well pebble impacts scaled by road speed.
      const float pebble_thresh = 0.94f - 0.07f * spd_env;
      if (std::fabs(white) > pebble_thresh) {
        pebble_l_ = std::clamp(pebble_l_ + white * 0.65f, -1.2f, 1.2f);
      }
      if (std::fabs(white_r) > pebble_thresh) {
        pebble_r_ = std::clamp(pebble_r_ + white_r * 0.65f, -1.2f, 1.2f);
      }
      pebble_l_ *= kPebbleDecay;
      pebble_r_ *= kPebbleDecay;

      // Low-frequency dirt/vineyard chassis rumble (~45..95 Hz) + washboard thrum.
      chassis_lp_ += (0.5f * (white + white_r) - chassis_lp_) * kChassisLpAlpha;
      phase_gravel_ += kTwoPi * (14.0 + smooth_speed_ * 0.65) * inv_sr;
      if (phase_gravel_ >= kTwoPi) phase_gravel_ -= kTwoPi;
      const float chassis_rumble =
          (chassis_lp_ * 1.45f + 0.18f * static_cast<float>(std::sin(phase_gravel_))) * (0.45f + 0.55f * spd_env);

      offroad_l = (gravel_hi_l_ * 0.22f + pebble_l_ * 0.14f + chassis_rumble * 0.16f) * intensity;
      offroad_r = (gravel_hi_r_ * 0.22f + pebble_r_ * 0.14f + chassis_rumble * 0.14f) * intensity;
    }

    // --- Stereo Doppler passing-traffic air whoosh (FH2-27) ---
    float traffic_l = 0.0f;
    float traffic_r = 0.0f;
    if (smooth_traffic_passby_ > 0.05f) {
      const double d = static_cast<double>(smooth_traffic_doppler_);
      // Smooth approaching (+) -> receding (-) bandpass sweep (~1020 Hz -> 480 Hz -> 206 Hz).
      const double doppler_hz = std::clamp(480.0 * (1.0 + 0.85 * d + 0.28 * d * d), 180.0, 1100.0);
      const float traf_f =
          std::clamp(static_cast<float>(2.0 * std::sin(0.5 * kTwoPi * doppler_hz * inv_sr)), 0.015f, 0.72f);
      const float traf_src = next_noise(rng_state_);
      const float traf_hp = traf_src - traffic_bp_y2_ - 0.58f * traffic_bp_y1_;
      traffic_bp_y1_ += traf_f * traf_hp;
      traffic_bp_y2_ += traf_f * traffic_bp_y1_;
      const float whoosh = std::clamp(traffic_bp_y1_, -1.5f, 1.5f);

      const double hum_hz = std::clamp(145.0 * (1.0 + 0.45 * d), 70.0, 260.0);
      phase_traffic_ += kTwoPi * hum_hz * inv_sr;
      if (phase_traffic_ >= kTwoPi) phase_traffic_ -= kTwoPi;
      const float hum = static_cast<float>(std::sin(phase_traffic_));

      const float pass_sig = (whoosh * 0.24f + hum * 0.055f) * smooth_traffic_passby_;
      const float pan_r = std::clamp(0.5f + 0.36f * smooth_traffic_doppler_, 0.12f, 0.88f);
      traffic_l = pass_sig * (1.0f - pan_r) * 1.45f;
      traffic_r = pass_sig * pan_r * 1.45f;
    }

    // --- VO ducking envelope ---
    float duck_target = 1.0f;
    if (vo_duck_remaining_samples_ > 0u) {
      --vo_duck_remaining_samples_;
      duck_target = kVoDuckGainLinear;
    }
    const float duck_alpha = (duck_target < current_duck_) ? kDuckAttack : kDuckRelease;
    current_duck_ += (duck_target - current_duck_) * duck_alpha;

    const float radio_gain = music_pause_.advance(paused, float(inv_sr));
    float mus_l = 0.0f;
    float mus_r = 0.0f;
    if (music_frames > 0u && music_vol > 1.0e-5f) {
      const double mf = static_cast<double>(music_frames);
      while (music_cursor_ >= mf) music_cursor_ -= mf;
      if (music_cursor_ < 0.0) music_cursor_ = 0.0;
      const size_t i0 = static_cast<size_t>(music_cursor_);
      const size_t i1 = (i0 + 1u < music_frames) ? (i0 + 1u) : 0u;
      const float frac = static_cast<float>(music_cursor_ - static_cast<double>(i0));
      const float l0 = music_data[i0 * 2u];
      const float r0 = music_data[i0 * 2u + 1u];
      const float l1 = music_data[i1 * 2u];
      const float r1 = music_data[i1 * 2u + 1u];
      const float gain = music_vol * current_duck_ * radio_gain;
      mus_l = (l0 + (l1 - l0) * frac) * gain;
      mus_r = (r0 + (r1 - r0) * frac) * gain;
      music_cursor_ += music_step;
    }
    const float eng_vol = engine_level * vehicle_pause_.advance(paused, float(inv_sr));
    const float sfx_vol = effects_level * effects_pause_.advance(paused, float(inv_sr));
    const float eng_c = (exhaust + intake + whine + pop_sig + turbo_sig) * eng_vol;
    const float sfx_c = (tyre_sig + curb_sig + wind_sig + thud_sig) * sfx_vol;
    const float dry_l = eng_c + sfx_c + (intake * 0.14f - exhaust * 0.07f) * eng_vol +
                        (wind_sig * 0.18f + offroad_l + traffic_l) * sfx_vol;
    const float dry_r = eng_c + sfx_c + (exhaust * 0.07f - intake * 0.14f) * eng_vol +
                        (offroad_r + traffic_r - wind_sig * 0.18f) * sfx_vol;
    const float wet = rt_profile_.cockpit_reverb_wet * 0.16f;
    reverb_l_ += (dry_r - reverb_l_) * kReverbAlpha;
    reverb_r_ += (dry_l - reverb_r_) * kReverbAlpha;
    const float mix_l = live_soft_limit((dry_l + reverb_l_ * wet + mus_l) * master_vol);
    const float mix_r = live_soft_limit((dry_r + reverb_r_ * wet + mus_r) * master_vol);
    out_stereo[i * 2u] = mix_l;
    out_stereo[i * 2u + 1u] = mix_r;
    block_peak = std::max(block_peak, std::max(std::fabs(mix_l), std::fabs(mix_r)));
    sum_sq += static_cast<double>(mix_l) * static_cast<double>(mix_l) +
              static_cast<double>(mix_r) * static_cast<double>(mix_r);
  }

  // Flush any tiny filter denormals once per block.
  exhaust_lp_ = flush_denormal(exhaust_lp_);
  coast_lp_ = flush_denormal(coast_lp_);
  tyre_bp_y1_ = flush_denormal(tyre_bp_y1_);
  tyre_bp_y2_ = flush_denormal(tyre_bp_y2_);
  wind_lp1_ = flush_denormal(wind_lp1_);
  wind_lp2_ = flush_denormal(wind_lp2_);
  pop_lp_ = flush_denormal(pop_lp_);
  thud_lp_ = flush_denormal(thud_lp_);
  gravel_lp_l_ = flush_denormal(gravel_lp_l_);
  gravel_lp_r_ = flush_denormal(gravel_lp_r_);
  gravel_hi_l_ = flush_denormal(gravel_hi_l_);
  gravel_hi_r_ = flush_denormal(gravel_hi_r_);
  pebble_l_ = flush_denormal(pebble_l_);
  pebble_r_ = flush_denormal(pebble_r_);
  chassis_lp_ = flush_denormal(chassis_lp_);
  traffic_bp_y1_ = flush_denormal(traffic_bp_y1_);
  traffic_bp_y2_ = flush_denormal(traffic_bp_y2_);
  reverb_l_ = flush_denormal(reverb_l_);
  reverb_r_ = flush_denormal(reverb_r_);

  if (vo_duck_remaining_samples_ == 0u && vo_duck_seq_.load(std::memory_order_acquire) == rt_vo_duck_seq_) {
    vo_duck_active_.store(false, std::memory_order_release);
  }

  // Release hazard pins on music & engine bank slots.
  rt_pinned_slot_.store(-1, std::memory_order_release);
  rt_pinned_engine_slot_.store(-1, std::memory_order_release);

  // Publish RT metrics.
  const float block_rms = static_cast<float>(std::sqrt(sum_sq / static_cast<double>(frames * 2u)));
  stat_frames_rendered_.fetch_add(frames, std::memory_order_relaxed);
  stat_peak_abs_.store(block_peak, std::memory_order_relaxed);
  stat_rms_.store(block_rms, std::memory_order_relaxed);
  stat_music_playing_.store(music_frames > 0u && music_vol > 1.0e-5f, std::memory_order_relaxed);
  stat_using_real_engine_samples_.store(using_real_bank, std::memory_order_relaxed);
}

LiveMixerStats LiveMultiTitleMixer::stats() const {
  LiveMixerStats s{};
  s.frames_rendered = stat_frames_rendered_.load(std::memory_order_relaxed);
  s.peak_abs = stat_peak_abs_.load(std::memory_order_relaxed);
  s.rms = stat_rms_.load(std::memory_order_relaxed);
  s.music_playing = stat_music_playing_.load(std::memory_order_relaxed);
  s.using_real_engine_samples = stat_using_real_engine_samples_.load(std::memory_order_relaxed);
  return s;
}

bool render_wav_capture(const std::filesystem::path& wav_path,
                        const AudioTitleProfile& profile,
                        std::span<const LiveAudioTelemetry> frames,
                        double frame_dt_s,
                        std::shared_ptr<const EngineSampleBank> engine_bank,
                        std::shared_ptr<const std::vector<float>> music_pcm,
                        int music_rate,
                        int sample_rate,
                        MultiTitleAudioStats* out_stats,
                        std::string* error) {
  if (wav_path.empty() || frames.empty() || frame_dt_s <= 0.0 || sample_rate < 8000) {
    if (error) *error = "invalid wav capture parameters";
    return false;
  }

  const int sr = std::clamp(sample_rate, 8000, 192000);
  const double total_s = static_cast<double>(frames.size()) * frame_dt_s;
  const size_t total_samples = static_cast<size_t>(std::max(1.0, std::round(total_s * static_cast<double>(sr))));

  LiveMultiTitleMixer temp_mixer;
  temp_mixer.configure(profile, sr);
  temp_mixer.set_master_volume(1.0f);
  temp_mixer.set_muted(false);
  if (engine_bank) {
    temp_mixer.set_engine_sample_bank(std::move(engine_bank));
  }
  bool music_mixed = false;
  if (music_pcm && music_pcm->size() >= 2u && music_rate > 0) {
    temp_mixer.set_music_pcm(std::move(music_pcm), music_rate, "capture", profile.label);
    music_mixed = true;
  }

  std::vector<float> stereo_f32(total_samples * 2u, 0.0f);
  size_t written = 0u;
  for (size_t fi = 0; fi < frames.size(); ++fi) {
    const size_t target_end =
        (fi + 1u == frames.size())
            ? total_samples
            : std::min(total_samples,
                       static_cast<size_t>(std::llround(static_cast<double>(fi + 1u) * frame_dt_s * static_cast<double>(sr))));
    temp_mixer.set_telemetry(frames[fi]);
    if (target_end > written) {
      const size_t n = target_end - written;
      temp_mixer.render_interleaved_f32(stereo_f32.data() + written * 2u, n);
      written = target_end;
    }
  }
  if (written < total_samples) {
    temp_mixer.render_interleaved_f32(stereo_f32.data() + written * 2u, total_samples - written);
  }

  double sum_l2 = 0.0;
  double sum_r2 = 0.0;
  double peak = 0.0;
  std::vector<int16_t> pcm16(total_samples * 2u);
  for (size_t i = 0; i < total_samples; ++i) {
    const float l = std::clamp(sanitize_float(stereo_f32[i * 2u], 0.0f), -1.0f, 1.0f);
    const float r = std::clamp(sanitize_float(stereo_f32[i * 2u + 1u], 0.0f), -1.0f, 1.0f);
    sum_l2 += static_cast<double>(l) * static_cast<double>(l);
    sum_r2 += static_cast<double>(r) * static_cast<double>(r);
    peak = std::max(peak, std::max(std::fabs(static_cast<double>(l)), std::fabs(static_cast<double>(r))));
    pcm16[i * 2u] = static_cast<int16_t>(std::lrintf(l * 32767.0f));
    pcm16[i * 2u + 1u] = static_cast<int16_t>(std::lrintf(r * 32767.0f));
  }

  if (wav_path.has_parent_path()) {
    std::error_code ec;
    std::filesystem::create_directories(wav_path.parent_path(), ec);
  }
  std::ofstream f(wav_path, std::ios::binary);
  if (!f) {
    if (error) *error = "failed to open output wav: " + wav_path.string();
    return false;
  }

  const uint32_t data_bytes = static_cast<uint32_t>(pcm16.size() * sizeof(int16_t));
  f.write("RIFF", 4);
  write_u32_le(f, 36u + data_bytes);
  f.write("WAVE", 4);
  f.write("fmt ", 4);
  write_u32_le(f, 16u);
  write_u16_le(f, 1u);  // PCM
  write_u16_le(f, 2u);  // stereo
  write_u32_le(f, static_cast<uint32_t>(sr));
  write_u32_le(f, static_cast<uint32_t>(sr * 4));
  write_u16_le(f, 4u);
  write_u16_le(f, 16u);
  f.write("data", 4);
  write_u32_le(f, data_bytes);
  f.write(reinterpret_cast<const char*>(pcm16.data()), static_cast<std::streamsize>(data_bytes));
  if (!f.good()) {
    if (error) *error = "failed writing wav payload";
    return false;
  }

  if (out_stats) {
    out_stats->total_frames = total_samples;
    out_stats->sample_rate = sr;
    out_stats->rms_left = std::sqrt(sum_l2 / static_cast<double>(total_samples));
    out_stats->rms_right = std::sqrt(sum_r2 / static_cast<double>(total_samples));
    out_stats->peak_abs = peak;
    out_stats->music_mixed = music_mixed;
  }
  return true;
}

}  // namespace audio
