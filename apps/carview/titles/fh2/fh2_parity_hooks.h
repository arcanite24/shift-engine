// FH2-specific parity hooks: retail upgrade table loading, profile export,
// and live PCM tap / physics CG offset wiring for MultiGameHeadlessParityCallbacks.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "drive/vehicle.h"
#include "drive_cli.h"
#include "games/fh2/fh2_profile_export.h"
#include "runtime/parity_headless.h"

struct sqlite3;
namespace shift::vfs {
class VirtualFileSystem;
}

namespace carview {

void init_fh2_parity_runtime(const shift::vfs::VirtualFileSystem& vfs, sqlite3* catalog_db,
                             std::string_view locale_code);
void apply_fh2_profile_upgrades(const shift::games::fh2::Fh2ActiveCarUpgrades& u, drive::CarParams& params);
void export_fh2_profile_snapshot(shift::games::fh2::Fh2RetailProfileMirror& mirror, bool has_mirror,
                                 const std::string& active_car_label, double driven_m, double peak_spd_mps,
                                 const std::filesystem::path& out_dir, const std::filesystem::path& import_dir);

// Wires FH2 live audio tap, WAV mastering, and CG-height JSONL transform onto shared parity callbacks.
void attach_fh2_parity_hooks(MultiGameHeadlessParityCallbacks& cb);

}  // namespace carview
