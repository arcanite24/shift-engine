#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "race/race_director.h"

namespace carview {
struct GameSession;

bool prepare_race_field(GameSession& s, int route, const drive::Vec3& start, const race::AiLineFile& line,
                        std::string_view settings, race::RaceRulesConfig& rules);
void recover_race_field(GameSession& s);

// Rebuilds AI opponent slots 1..(target_cars-1) using up to max_distinct_models
// unique car models loaded from candidate_media (falling back to preloaded_pool
// and finally the player's car if no distinct candidate can be loaded).
void rebuild_race_ai_roster(GameSession& s, size_t target_cars, const std::vector<std::string>& candidate_media,
                            const std::vector<std::pair<size_t, std::string>>& preloaded_pool,
                            size_t max_distinct_models);

}  // namespace carview
