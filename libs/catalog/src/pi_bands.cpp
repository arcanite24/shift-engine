#include "shift/catalog/pi_bands.h"

#include <sqlite3.h>

#include <algorithm>
#include <cmath>
#include <string_view>

namespace shift::catalog {
namespace {

std::string parse_letter_from_badge(std::string_view badge, int32_t class_id, size_t band_count) {
  if (badge.rfind("CLASS_", 0) == 0 && badge.size() > 6u) {
    return std::string(badge.substr(6u));
  }
  if (band_count <= 7u) {
    static constexpr const char* kFh2[7] = {"D", "C", "B", "A", "S1", "S2", "X"};
    if (class_id >= 0 && class_id < 7) return kFh2[class_id];
  }
  static constexpr const char* kFh1[11] = {"F", "E", "D", "C", "B", "A", "S", "R3", "R2", "R1", "X"};
  if (class_id >= 0 && class_id < 11) return kFh1[class_id];
  return "A";
}

double band_floor_display(size_t k, const std::vector<PiClassBand>& bands) {
  if (k > 0u) return static_cast<double>(bands[k - 1u].display_max);
  // FH2's lowest class (D: 100..500) starts at display PI 100; FH1's Class F starts at 0.
  return (bands.size() <= 7u && bands[0].display_max == 500) ? 100.0 : 0.0;
}

}  // namespace

bool load_pi_class_bands(sqlite3* db, std::vector<PiClassBand>& out) {
  out.clear();
  if (!db) return false;
  sqlite3_stmt* st = nullptr;
  const char* sql =
      "SELECT Id, MaxPerformanceIndex, MaxDisplayPerformanceIndex, BadgeTexturePathPrefix "
      "FROM CarClasses ORDER BY Id";
  if (sqlite3_prepare_v2(db, sql, -1, &st, nullptr) != SQLITE_OK) {
    sql = "SELECT Id, MaxPerformanceIndex, MaxDisplayPerformanceIndex, '' FROM CarClasses ORDER BY Id";
    if (sqlite3_prepare_v2(db, sql, -1, &st, nullptr) != SQLITE_OK) return false;
  }
  while (sqlite3_step(st) == SQLITE_ROW) {
    PiClassBand b{};
    b.class_id = sqlite3_column_int(st, 0);
    b.raw_max = sqlite3_column_double(st, 1);
    b.display_max = sqlite3_column_int(st, 2);
    const unsigned char* txt = sqlite3_column_text(st, 3);
    if (txt) b.letter = reinterpret_cast<const char*>(txt);
    if (std::isfinite(b.raw_max) && b.raw_max > 0.0 && b.display_max > 0) {
      out.push_back(std::move(b));
    }
  }
  sqlite3_finalize(st);
  for (auto& b : out) {
    b.letter = parse_letter_from_badge(b.letter, b.class_id, out.size());
  }
  return !out.empty();
}

const std::vector<PiClassBand>& fh2_default_pi_class_bands() {
  static const std::vector<PiClassBand> kFh2Bands = {
      {0, 0.525628, 500, "D"},  {1, 0.584622, 600, "C"},  {2, 0.659986, 700, "B"}, {3, 0.748432, 800, "A"},
      {4, 0.848113, 900, "S1"}, {5, 0.997086, 998, "S2"}, {6, 1.000000, 999, "X"},
  };
  return kFh2Bands;
}

const std::vector<PiClassBand>& forza_default_pi_class_bands() {
  static const std::vector<PiClassBand> kClassicBands = {
      {0, 0.200, 200, "F"},  {1, 0.275, 275, "E"},  {2, 0.350, 350, "D"},  {3, 0.425, 425, "C"},
      {4, 0.500, 500, "B"},  {5, 0.600, 600, "A"},  {6, 0.700, 700, "S"},  {7, 0.800, 800, "R3"},
      {8, 0.875, 875, "R2"}, {9, 0.998, 998, "R1"}, {10, 1.000, 999, "X"},
  };
  return kClassicBands;
}

const std::vector<PiClassBand>& default_pi_class_bands_for_game(std::string_view game_id) {
  if (game_id == "fh2" || game_id == "FH2") return fh2_default_pi_class_bands();
  return forza_default_pi_class_bands();
}

int32_t raw_pi_to_shown_pi(double raw, const std::vector<PiClassBand>& bands) {
  if (!std::isfinite(raw) || raw <= 0.0) return 0;
  if (raw > 1.5) return std::clamp(static_cast<int32_t>(std::lround(raw)), 100, 999);
  if (bands.empty()) {
    return std::clamp(static_cast<int32_t>(std::lround(raw * 999.0)), 100, 999);
  }
  size_t k = bands.size() - 1u;
  for (size_t i = 0; i < bands.size(); ++i) {
    if (bands[i].raw_max >= raw) {
      k = i;
      break;
    }
  }
  const double r0 = (k > 0u) ? bands[k - 1u].raw_max : 0.0;
  const double d0 = band_floor_display(k, bands);
  const double r1 = bands[k].raw_max;
  const double d1 = static_cast<double>(bands[k].display_max);
  const double shown = (r1 > r0) ? (d0 + (raw - r0) / (r1 - r0) * (d1 - d0)) : d1;
  return std::clamp(static_cast<int32_t>(std::ceil(shown - 1e-6)), 100, 999);
}

double shown_pi_to_raw_pi(int32_t shown_pi, const std::vector<PiClassBand>& bands) {
  const int32_t clamped = std::clamp(shown_pi, 100, 999);
  if (bands.empty()) return static_cast<double>(clamped) / 999.0;
  size_t k = bands.size() - 1u;
  for (size_t i = 0; i < bands.size(); ++i) {
    if (clamped <= bands[i].display_max) {
      k = i;
      break;
    }
  }
  const double r0 = (k > 0u) ? bands[k - 1u].raw_max : 0.0;
  const double d0 = band_floor_display(k, bands);
  const double r1 = bands[k].raw_max;
  const double d1 = static_cast<double>(bands[k].display_max);
  if (d1 <= d0) return r1;
  const double t = std::clamp((static_cast<double>(clamped) - d0) / (d1 - d0), 0.0, 1.0);
  return r0 + t * (r1 - r0);
}

std::string class_letter_for_shown_pi(int32_t shown_pi, const std::vector<PiClassBand>& bands) {
  const auto& b = bands.empty() ? fh2_default_pi_class_bands() : bands;
  for (const auto& band : b) {
    if (shown_pi <= band.display_max) return band.letter;
  }
  return b.back().letter;
}

int32_t class_id_for_shown_pi(int32_t shown_pi, const std::vector<PiClassBand>& bands) {
  const auto& b = bands.empty() ? fh2_default_pi_class_bands() : bands;
  for (const auto& band : b) {
    if (shown_pi <= band.display_max) return band.class_id;
  }
  return b.back().class_id;
}

}  // namespace shift::catalog
