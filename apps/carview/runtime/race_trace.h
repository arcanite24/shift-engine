#pragma once

#include <span>

namespace race {
class RaceDirector;
}

namespace drive {
class Vehicle;
struct CarContactEvent;
}  // namespace drive

namespace carview {

// Optional observation after contact resolution and scoring, before title-specific finish handling.
void trace_race_step(const race::RaceDirector& director, std::span<const drive::Vehicle* const> field,
                     std::span<const drive::CarContactEvent> contacts);

}  // namespace carview
