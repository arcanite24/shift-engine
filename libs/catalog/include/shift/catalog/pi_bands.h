// Shared ForzaTech CarClasses piecewise Performance Index (PI) band mapping (FH1 / FH2 / FM3 / FM4).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct sqlite3;

namespace shift::catalog {

struct PiClassBand {
  int32_t class_id = 0;
  double raw_max = 0.0;
  int32_t display_max = 0;
  std::string letter;
};

// Loads ordered CarClasses rows from an open SQLite catalog database.
// Returns true if at least one valid band was loaded; leaves `out` empty otherwise.
bool load_pi_class_bands(sqlite3* db, std::vector<PiClassBand>& out);

// Returns the retail FH2 7-band CarClasses table (D..X) as a fallback when no SQLite handle is passed.
const std::vector<PiClassBand>& fh2_default_pi_class_bands();

// Returns the classic 11-band Forza CarClasses table (F..R1/X used by FH1, FM3, and FM4).
const std::vector<PiClassBand>& forza_default_pi_class_bands();

// Returns the appropriate fallback CarClasses PI bands for a title id ("fh2" -> 7-band, others -> 11-band).
const std::vector<PiClassBand>& default_pi_class_bands_for_game(std::string_view game_id);

// Maps raw 0..1 ForzaTech PerformanceIndex to displayed integer PI (100..999) using CarClasses bands
// (matching libs/garage shown_index ceil-interpolation, with d0=100 for 7-band FH2 D..X and d0=0 for FH1 F..X).
// Falls back to lround(raw * 999.0) when bands is empty or raw > 1.5.
int32_t raw_pi_to_shown_pi(double raw, const std::vector<PiClassBand>& bands);

// Exact piecewise inverse of raw_pi_to_shown_pi: maps displayed integer PI (100..999) back to raw 0..1 PI.
double shown_pi_to_raw_pi(int32_t shown_pi, const std::vector<PiClassBand>& bands);

// Maps displayed integer PI (100..999) to its class letter ("D", "C", "B", "A", "S1", "S2", "X", etc.).
std::string class_letter_for_shown_pi(int32_t shown_pi, const std::vector<PiClassBand>& bands);

// Maps displayed integer PI (100..999) to its CarClasses Id (0..6 for FH2).
int32_t class_id_for_shown_pi(int32_t shown_pi, const std::vector<PiClassBand>& bands);

}  // namespace shift::catalog
