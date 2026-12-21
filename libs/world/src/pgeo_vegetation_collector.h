// Emits retail FH1 kind-2 CProceduralVegetation ground-grass billboard batches
// from decoded PgeoTile::vegetation into tight per-tile WorldVisualBatches.
#pragma once

#include <vector>

#include "fh1data/placements.h"
#include "world/world_backend.h"

namespace world {

void append_pgeo_vegetation_tile(const fh1::PgeoTile& tile, const fh1::PvsObjectTable& pvs_table, double focus_x,
                                 double focus_z, std::vector<WorldVisualBatch>& out_batches);

}  // namespace world
