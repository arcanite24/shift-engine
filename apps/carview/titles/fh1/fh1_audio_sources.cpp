#include "titles/fh1/fh1_audio_sources.h"

#include <string>
#include <system_error>
#include <vector>

#include "audio/audio_host_internal.h"
#include "cars/mods.h"
#include "cars/sources.h"

namespace carview::titles::fh1 {

std::unique_ptr<audio::SoundFiles> open_fh1_sound_files(const std::filesystem::path& game_root,
                                                        const std::filesystem::path& state_root) {
  if (game_root.empty()) return nullptr;
  cars::Install install;
  std::string err;
  if (!cars::discover_install(game_root, state_root, {}, install, &err)) return nullptr;
  auto sf = std::make_unique<audio::SoundFiles>();
  if (!sf->open(install, &err)) return nullptr;
  return sf;
}

std::filesystem::path resolve_fh1_world_acoustics_archive(const std::filesystem::path& game_root,
                                                          const std::filesystem::path& world_dir,
                                                          const std::filesystem::path& rally_package, bool is_rally) {
  std::error_code ec;
  if (is_rally) {
    std::vector<std::filesystem::path> cands;
    if (!rally_package.empty()) {
      cands.push_back(rally_package / "Media" / "DLCZips" / "ColoradoDirt_pri_65.zip");
      cands.push_back(rally_package / "media" / "dlczips" / "ColoradoDirt_pri_65.zip");
    }
    if (!world_dir.empty()) {
      cands.push_back(world_dir / "ColoradoDirt_pri_65.zip");
      cands.push_back(world_dir.parent_path().parent_path().parent_path().parent_path() / "ColoradoDirt_pri_65.zip");
      cands.push_back(world_dir / "bin.zip");
      cands.push_back(world_dir / "Bin.zip");
    }
    cands.push_back(cars::mods::resolve(game_root / "media" / "tracks" / "coloradodirt" / "bin.zip"));
    for (const auto& c : cands) {
      if (!c.empty() && std::filesystem::exists(c, ec)) return c;
    }
    return {};
  }
  const auto bin_lower = cars::mods::resolve(game_root / "media" / "tracks" / "colorado" / "bin.zip");
  const auto bin_upper = cars::mods::resolve(game_root / "media" / "tracks" / "colorado" / "Bin.zip");
  return std::filesystem::exists(bin_lower, ec) ? bin_lower : bin_upper;
}

namespace {
const bool kFh1AudioSourcesRegistered = []() {
  carview::detail::register_title_audio_source_hooks(&open_fh1_sound_files, &resolve_fh1_world_acoustics_archive);
  return true;
}();
}  // namespace

}  // namespace carview::titles::fh1
