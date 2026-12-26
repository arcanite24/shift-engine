// Internal FM4 `.carbin` binary reader hooks shared between carbin.cpp and carbin_fm4.cpp.
#pragma once

#include <span>
#include <vector>

#include "fh1data/bytes.h"
#include "fh1data/carbin.h"

namespace fh1::detail {

CarbinPool read_pool_fm4(BeReader& r);
CarbinSubsection read_subsection_fm4(BeReader& r);
void read_part_fm4_body(BeReader& r, CarbinPart& part);
std::vector<CarbinLampPoint> parse_fm4_carbin_lamp_points(std::span<const uint8_t> data);

}  // namespace fh1::detail
