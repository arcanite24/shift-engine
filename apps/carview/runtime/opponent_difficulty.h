#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace carview {

// Keep the existing live settings adapter. Its fifth choice is the engine's extra tier.
inline constexpr std::array<uint8_t, 5> kOpponentTiers{1, 3, 4, 6, 7};

inline uint8_t map_difficulty_tier(int difficulty) {
  return kOpponentTiers[static_cast<size_t>(std::clamp(difficulty, 0, 4))];
}

// Fold legacy intermediate tiers into the preceding choice. The four-choice
// menu writes only the canonical simulation tiers above.
inline int opponent_choice(uint8_t tier) {
  const auto end = kOpponentTiers.begin() + 4;
  return std::max(0, int(std::upper_bound(kOpponentTiers.begin(), end, tier) - kOpponentTiers.begin()) - 1);
}

}  // namespace carview
