#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "fh1data/placements.h"
#include "world/open_world_async_streamer.h"
#include "world/world_anim.h"

namespace shift::vfs {
class StreamingZipArchive;
}

namespace world {

using ResolvePgeoNameFn = std::function<std::string(uint32_t pgeo_id)>;

// Collects kind-3 (crowds), kind-4 (world-space animated object), kind-5 (animated
// scene placements referencing kind-4 objects), and kind-6 (static light glows) from
// a parsed `.pgeo` tile into `out_extras`.
void collect_pgeo_extra_tile(const fh1::PgeoTile& tile, double focus_x, double focus_z, double prop_rad,
                             const ResolvePgeoNameFn& resolve_pgeo_name, StreamedPgeoExtras& out_extras);

// Scans and publishes kind-3/4/5/6 `.pgeo` extras from an interior showroom `bin.zip`.
void publish_showroom_pgeo_extras_from_zip(const shift::vfs::StreamingZipArchive& bin_zip, double focus_x,
                                           double focus_z);

// Clears per-world sync tracking so switching worlds always re-applies published extras.
void reset_streamed_pgeo_sync_state(const void* state_key);

// Synchronizes the latest published kind-3/4/5/6 `.pgeo` extras into an
// AnimatedWorldSystem's dynamic placements & crowd clusters (idempotent per generation).
// Returns true if `crowds` was modified (caller should invalidate crowd ground cache).
bool sync_streamed_pgeo_to_anim_state(const void* state_key, const SpectatorCatalog& cat,
                                      std::vector<AnimatedWorldPlacement>& pgeo_placements,
                                      std::vector<CrowdCluster>& crowds);

}  // namespace world
