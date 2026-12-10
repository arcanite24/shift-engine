// Title-agnostic ForzaTech engine bank signature parser & candidate scorer.
// Pure C++20 header (zero SDL3/VFS dependencies) so synthetic audio and
// gameplay tests can include it standalone.
#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

#include "shift/core/string_utils.h"

namespace carview {

namespace detail {

inline bool audio_host_ends_with(std::string_view s, std::string_view suffix) {
  return s.ends_with(suffix);
}

inline bool audio_host_is_all_digits(std::string_view s) {
  if (s.empty()) return false;
  for (char c : s) {
    if (!std::isdigit(static_cast<unsigned char>(c))) return false;
  }
  return true;
}

inline std::vector<std::string> audio_host_tokenize(std::string_view text) {
  std::vector<std::string> tokens;
  std::string cur;
  for (char raw_c : text) {
    const unsigned char uc = static_cast<unsigned char>(raw_c);
    if (std::isalnum(uc)) {
      cur.push_back(static_cast<char>(std::tolower(uc)));
    } else if (!cur.empty()) {
      if (cur.size() >= 2u) tokens.push_back(cur);
      cur.clear();
    }
  }
  if (cur.size() >= 2u) tokens.push_back(cur);
  return tokens;
}

struct EngineBankSignature {
  bool valid = false;
  bool is_traffic = false;
  int cylinders = 0;
  bool is_rotary = false;
  char aspiration = 'N';
  int variant_bonus = 0;
  std::string bank_code;
};

using Fh2EngineBankSignature = EngineBankSignature;

inline EngineBankSignature parse_engine_bank_signature(std::string_view low_vpath) {
  EngineBankSignature sig{};
  const size_t slash = low_vpath.find_last_of("/\\");
  std::string_view fname = (slash == std::string_view::npos) ? low_vpath : low_vpath.substr(slash + 1u);
  if (const size_t sep = fname.rfind("::"); sep != std::string_view::npos) {
    fname = fname.substr(sep + 2u);
  }

  sig.is_traffic = (fname.rfind("traffic_", 0) == 0u) || (low_vpath.find("/traffic/") != std::string_view::npos) ||
                   (low_vpath.find("\\traffic\\") != std::string_view::npos) ||
                   (low_vpath.find("_traffic_") != std::string_view::npos);

  std::string_view stem = fname;
  if (const size_t dot = stem.find_last_of('.'); dot != std::string_view::npos) {
    stem = stem.substr(0, dot);
  }

  std::string_view work = stem;
  if (work.rfind("traffic_", 0) == 0u) work = work.substr(8u);

  if (audio_host_ends_with(work, "_engamb")) {
    sig.variant_bonus = 45;
    work = work.substr(0, work.size() - 7u);
  } else if (audio_host_ends_with(work, "_exh")) {
    sig.variant_bonus = 40;
    work = work.substr(0, work.size() - 4u);
  } else if (audio_host_ends_with(work, "_int")) {
    sig.variant_bonus = 15;
    work = work.substr(0, work.size() - 4u);
  }

  size_t pos = 0u;
  while (pos < work.size() && std::isdigit(static_cast<unsigned char>(work[pos]))) ++pos;
  if (pos >= 1u && pos <= 2u) {
    int cyl = 0;
    for (size_t i = 0u; i < pos; ++i) cyl = cyl * 10 + (work[i] - '0');
    bool rotary = false;
    size_t p = pos;
    if (p < work.size() && work[p] == 'r') {
      rotary = true;
      ++p;
    }
    if (cyl >= 1 && cyl <= 16 && p < work.size() && (work[p] == 'n' || work[p] == 't' || work[p] == 's')) {
      const char asp = static_cast<char>(std::toupper(static_cast<unsigned char>(work[p])));
      ++p;
      size_t tier_digits = 0u;
      while (tier_digits < 2u && p < work.size() && std::isdigit(static_cast<unsigned char>(work[p]))) {
        ++p;
        ++tier_digits;
      }
      if (p == work.size() || work[p] == '_' || work[p] == '-') {
        sig.valid = true;
        sig.cylinders = cyl;
        sig.is_rotary = rotary;
        sig.aspiration = asp;
        if (p < work.size() && (work[p] == '_' || work[p] == '-')) sig.bank_code = std::string(work.substr(p + 1u));
        return sig;
      }
    }
  }
  sig.bank_code = std::string(work);
  return sig;
}

inline EngineBankSignature parse_fh2_engine_bank_signature(std::string_view low_vpath) {
  return parse_engine_bank_signature(low_vpath);
}

inline int score_engine_cylinder_match(std::string_view low, const EngineBankSignature& sig, int cylinder_count,
                                       char aspiration_code, bool is_rotary) {
  if (cylinder_count <= 0) return 0;
  char target_asp = static_cast<char>(std::toupper(static_cast<unsigned char>(aspiration_code)));
  if (target_asp != 'N' && target_asp != 'T' && target_asp != 'S') target_asp = 'N';
  if (sig.valid) {
    if (sig.cylinders == cylinder_count && sig.is_rotary == is_rotary) {
      return (sig.aspiration == target_asp) ? 600 : 220;
    }
    return -650;
  }
  int inferred_cyl = 0;
  bool inferred_rotary = false;
  if (low.find("rotary") != std::string_view::npos) {
    inferred_rotary = true;
    inferred_cyl = 2;
  } else if (low.find("v12") != std::string_view::npos) {
    inferred_cyl = 12;
  } else if (low.find("v10") != std::string_view::npos) {
    inferred_cyl = 10;
  } else if (low.find("v8") != std::string_view::npos) {
    inferred_cyl = 8;
  } else if (low.find("v6") != std::string_view::npos || low.find("i6") != std::string_view::npos ||
             low.find("flat6") != std::string_view::npos) {
    inferred_cyl = 6;
  } else if (low.find("i4") != std::string_view::npos || low.find("flat4") != std::string_view::npos) {
    inferred_cyl = 4;
  }
  if (inferred_cyl <= 0) return 0;
  return (inferred_cyl == cylinder_count && inferred_rotary == is_rotary) ? 300 : -150;
}

inline int score_car_token_affinity(std::string_view low, std::string_view low_car, std::string_view code_view) {
  if (low_car.empty()) return 0;
  int score = (low_car.size() >= 4u && low.find(low_car) != std::string_view::npos) ? 1000 : 0;
  const auto car_tokens = audio_host_tokenize(low_car);
  const auto bank_tokens = audio_host_tokenize(code_view);
  int affinity = 0;
  for (const auto& tok : car_tokens) {
    if (tok == "car" || tok == "veh" || tok == "the" || tok == "forza") continue;
    if (audio_host_is_all_digits(tok)) {
      if (tok.size() == 4u && low.find(tok) != std::string_view::npos) {
        score += 40;
      } else if (tok.size() == 3u && code_view.find(tok) != std::string_view::npos) {
        affinity = std::max(affinity, 300);
      }
      continue;
    }
    if (code_view == tok) {
      affinity = std::max(affinity, 350);
      continue;
    }
    if (std::find(bank_tokens.begin(), bank_tokens.end(), tok) != bank_tokens.end()) {
      affinity = std::max(affinity, 320);
      continue;
    }
    if (tok.size() >= 3u && code_view.find(tok) != std::string_view::npos) {
      affinity = std::max(affinity, 260);
      continue;
    }
    for (const auto& bt : bank_tokens) {
      if (bt.size() >= 3u && !audio_host_is_all_digits(bt) && bt != "v2" && bt != "v8" && bt != "v10" && bt != "v12" &&
          bt != "eng" && bt != "exh" && bt != "int" && bt != "amb" && tok.find(bt) != std::string::npos) {
        affinity = std::max(affinity, 240);
      }
    }
  }
  return score + affinity;
}

}  // namespace detail

inline int score_engine_bank_candidate(std::string_view candidate_vpath, std::string_view car_media_name,
                                       int cylinder_count, char aspiration_code, bool is_rotary) {
  std::string low = shift::core::lower_ascii(candidate_vpath);
  std::replace(low.begin(), low.end(), '\\', '/');
  const auto sig = detail::parse_engine_bank_signature(low);
  std::string low_car = shift::core::lower_ascii(car_media_name);
  if (low_car.ends_with("_slod")) low_car.resize(low_car.size() - 5u);

  int score = 10 + sig.variant_bonus;
  if (low.find("/cars/engines/") != std::string::npos || low.find("cars/engines/") != std::string::npos) {
    score += 220;
  } else if (low.find("/cars/exhnoise/") != std::string::npos || low.find("cars/exhnoise/") != std::string::npos) {
    score += 140;
  } else if (low.find("/cars/") != std::string::npos || low.find("/engines/") != std::string::npos ||
             low.find("/vehicles/") != std::string::npos) {
    score += 25;
  }
  if (low.find("/superchargers/") != std::string::npos || low.find("/turbo/") != std::string::npos ||
      low.find("/gearbox/") != std::string::npos || low.find("/transmission/") != std::string::npos) {
    score -= 120;
  }
  if (sig.is_traffic && !low_car.starts_with("traffic")) score -= 1000;
  score += detail::score_engine_cylinder_match(low, sig, cylinder_count, aspiration_code, is_rotary);
  if (!sig.valid) {
    static constexpr const char* kEngineKeywords[] = {
        "engine", "eng_", "exhaust", "car",   "veh",    "lmp",    "v8",   "v10",
        "v12",    "i4",   "i6",      "flat6", "muscle", "exotic", "race",
    };
    int kw_hits = 0;
    for (const char* kw : kEngineKeywords) {
      if (low.find(kw) != std::string::npos) ++kw_hits;
    }
    if (kw_hits > 0) score += 140 + std::min(kw_hits - 1, 3) * 35;
  }
  score += detail::score_car_token_affinity(low, low_car, sig.bank_code);
  return score;
}

inline int score_fh2_engine_bank_candidate(std::string_view candidate_vpath, std::string_view car_media_name,
                                           int cylinder_count, char aspiration_code, bool is_rotary) {
  return score_engine_bank_candidate(candidate_vpath, car_media_name, cylinder_count, aspiration_code, is_rotary);
}

}  // namespace carview
