#pragma once

#include <string_view>

#include "race/race_director.h"

namespace carview {
struct GameSession;

bool prepare_race_field(GameSession& s, int route, const drive::Vec3& start, const race::AiLineFile& line,
                        std::string_view settings, race::RaceRulesConfig& rules);
void recover_race_field(GameSession& s);

}  // namespace carview
