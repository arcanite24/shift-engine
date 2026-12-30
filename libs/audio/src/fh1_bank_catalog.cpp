#include "audio/fh1_bank_catalog.h"

#include <algorithm>
#include <array>
#include <string>
#include <system_error>

#include "audio/fev.h"
#include "audio/vfs_audio_bridge.h"
#include "cars/mods.h"
#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"
#include "shift/core/xbox_content_paths.h"

namespace audio {
namespace {

constexpr std::array<const char*, 51> kAllAmbienceFevs = {
    "AMB_Quads.fev",
    "AMB_Default.fev",
    "AMB_Festival_Ambience.fev",
    "AMB_Festival.fev",
    "AMB_Foothills.fev",
    "AMB_Main_Town.fev",
    "AMB_Mountains.fev",
    "AMB_Plains.fev",
    "AMB_Red_Rock.fev",
    "AMB_Redstone.fev",
    "AMB_Reservoir.fev",
    "Colorado_Festival.fev",
    "Colorado_Ambience.fev",
    "Triggerable_Events.fev",
    "AMB_Airfield.fev",
    "AMB_Amalfi.fev",
    "AMB_Amalifi_Coast.fev",
    "AMB_Castiglione.fev",
    "AMB_Docks.fev",
    "AMB_Golf_Course.fev",
    "AMB_Manarola.fev",
    "AMB_Nice.fev",
    "AMB_Park.fev",
    "AMB_Ruined_Abbey.fev",
    "AMB_SanGimino.fev",
    "AMB_Warehouses.fev",
    "AMB_FA_Autoshow.fev",
    "AMB_FA_Paintshop.fev",
    "AMB_FA_Workshop.fev",
    "Amalfi.fev",
    "AmalfiGP.fev",
    "Autopark.fev",
    "Catalunya.fev",
    "CrownJewel.fev",
    "FujimiKaido.fev",
    "LagunaSeca.fev",
    "LeMans.fev",
    "MapleValley.fev",
    "Motegi.fev",
    "Mugello.fev",
    "NewYork.fev",
    "Nurburgring.fev",
    "NurburgringF1.fev",
    "RoadAmerica.fev",
    "RoadAtlanta.fev",
    "Sebring.fev",
    "Silverstone.fev",
    "SunsetInfield.fev",
    "SunsetOval.fev",
    "Suzuka.fev",
    "Tsukuba.fev",
};

constexpr std::array<const char*, 6> kShortHornEvents = {
    "Horns/Horns/HornA_Short", "Horns/Horns/HornB_Short", "Horns/Horns/HornC_Short",
    "Horns/Horns/HornD_Short", "Horns/Horns/HornE_Short", "Horns/Horns/HornF_Short",
};

constexpr std::array<const char*, 6> kLongHornEvents = {
    "Horns/Horns/HornA_Long", "Horns/Horns/HornB_Long", "Horns/Horns/HornC_Long",
    "Horns/Horns/HornD_Long", "Horns/Horns/HornE_Long", "Horns/Horns/HornF_Long",
};

bool resolve_first_sounddef_entry(const FevProject& proj, const FevEvent& ev, std::filesystem::path& bank_out,
                                  uint32_t& sub_out) {
  auto pick = [&](const std::vector<FevSoundInstance>& insts) -> bool {
    std::error_code ec;
    for (const auto& si : insts) {
      if (si.sound_def_index >= proj.sound_defs.size()) continue;
      for (const auto& en : proj.sound_defs[si.sound_def_index].entries) {
        if (en.entry_type != 0 || en.wavebank_name.empty()) continue;
        const auto bank = cars::mods::resolve(proj.dir / (en.wavebank_name + ".fsb"));
        if (!io_exists(bank)) continue;
        bank_out = bank;
        sub_out = en.subsound_index;
        return true;
      }
    }
    return false;
  };
  if (pick(ev.simple_instances)) return true;
  for (const auto& ly : ev.layers) {
    if (pick(ly.instances)) return true;
  }
  return false;
}

}  // namespace

std::span<const char* const> fh1_ambience_fev_names() {
  return {kAllAmbienceFevs.data(), 13u};
}

std::span<const char* const> multititle_ambience_fev_names() {
  return kAllAmbienceFevs;
}

std::vector<std::filesystem::path> ambience_fev_search_dirs(const std::filesystem::path& game_root,
                                                            std::string_view world_key) {
  std::vector<std::filesystem::path> dirs;
  if (!world_key.empty()) {
    const std::string wk(world_key);
    const auto d_lo = game_root / "media" / "audio" / "tracks" / wk;
    const auto d_hi = game_root / "media" / "audio" / "Tracks" / wk;
    dirs.push_back(d_lo);
    dirs.push_back(d_hi);
    const std::string world_fev = wk + ".fev";
    if (io_exists(cars::mods::resolve(d_lo / world_fev)) || io_exists(cars::mods::resolve(d_hi / world_fev))) {
      dirs.push_back(game_root / "media" / "audio" / "ambience");
      return dirs;
    }
  }
  for (auto& d : shift::core::find_track_subdirs(game_root / "media" / "audio" / "Tracks")) {
    dirs.push_back(std::move(d));
  }
  dirs.push_back(game_root / "media" / "audio" / "ambience");
  return dirs;
}

std::vector<std::filesystem::path> collect_ambience_fev_paths(const std::filesystem::path& game_root,
                                                              std::string_view world_key) {
  std::vector<std::filesystem::path> out;
  if (game_root.empty()) return out;
  std::vector<std::string> seen;
  auto add_if_exists = [&](const std::filesystem::path& candidate) {
    const auto resolved = cars::mods::resolve(candidate);
    if (!io_exists(resolved)) return;
    const std::string key = shift::core::lower_ascii(resolved.generic_string());
    if (std::find(seen.begin(), seen.end(), key) != seen.end()) return;
    seen.push_back(key);
    out.push_back(resolved);
  };
  for (const auto& dir : ambience_fev_search_dirs(game_root, world_key)) {
    for (const char* fev_name : multititle_ambience_fev_names()) add_if_exists(dir / fev_name);
    if (!world_key.empty()) add_if_exists(dir / (std::string(world_key) + ".fev"));
  }
  return out;
}

int classify_ambience_bed_slot_index(std::string_view lp) {
  auto has = [&](std::string_view s) { return lp.find(s) != std::string_view::npos; };
  if (has("autoshow") || has("workshop") || has("paintshop")) return -1;
  if (has("w2d_wind")) return 6;
  if (has("crowd") || has("cheer") || has("w2d_prerace")) return 5;
  if (has("festival") || has("stage")) return 4;
  if (has("mountain") || has("forest") || has("alpine")) return 2;
  if (has("redrock") || has("canyon") || has("desert")) return 3;
  if (has("town") || has("urban") || has("city")) return 1;
  if (has("default") || has("plain") || has("rural") || has("countryside") || has("w2d_ambgen")) return 0;
  if (has("quad") && !has("hz2_sfx_amb_")) return 0;
  return -1;
}

int fh1_ambience_fev_priority(std::string_view filename) {
  for (size_t i = 0; i < kAllAmbienceFevs.size(); ++i) {
    if (shift::core::iequals_ascii(filename, kAllAmbienceFevs[i])) return static_cast<int>(i);
  }
  return static_cast<int>(kAllAmbienceFevs.size());
}

std::filesystem::path resolve_fh1_vo_fev(const std::filesystem::path& vo_dir, std::string_view lang) {
  if (vo_dir.empty()) return {};
  const std::string code = shift::core::upper_ascii(lang.empty() ? "EN" : lang);
  const std::array<std::filesystem::path, 5> candidates = {
      vo_dir / ("VO_" + code + ".fev"), vo_dir / "VO_EN.fev", vo_dir / code / "VO.fev",
      vo_dir / "EN" / "VO.fev",         vo_dir / "VO.fev",
  };
  for (const auto& c : candidates) {
    auto resolved = cars::mods::resolve(c);
    if (io_exists(resolved)) return resolved;
  }
  return {};
}

bool resolve_fh1_vo_wavebank(const std::filesystem::path& vo_dir, std::string_view lang,
                             std::filesystem::path& fsb_out) {
  const auto fev_path = resolve_fh1_vo_fev(vo_dir, lang);
  if (fev_path.empty()) return false;
  FevProject proj;
  if (load_fev(fev_path, proj, nullptr)) {
    for (const auto& wb : proj.wavebanks) {
      if (wb.name.empty()) continue;
      const auto cand = cars::mods::resolve(proj.dir / (wb.name + ".fsb"));
      if (io_exists(cand)) {
        fsb_out = cand;
        return true;
      }
    }
  }
  const auto sibling = cars::mods::resolve(fev_path.parent_path() / "VO.fsb");
  if (io_exists(sibling)) {
    fsb_out = sibling;
    return true;
  }
  return false;
}

bool resolve_fh1_horn_sample(const std::filesystem::path& game_root, int variant, bool long_horn,
                             std::filesystem::path& bank_out, uint32_t& sub_out) {
  if (game_root.empty()) return false;
  const auto fev_path = cars::mods::resolve(game_root / "media" / "audio" / "cars" / "Horns" / "Horns.fev");
  FevProject proj;
  if (!load_fev(fev_path, proj, nullptr)) return false;
  const size_t idx = static_cast<size_t>(std::clamp(variant, 0, 5));
  const char* target = long_horn ? kLongHornEvents[idx] : kShortHornEvents[idx];
  if (const FevEvent* ev = proj.find_event(target)) {
    if (resolve_first_sounddef_entry(proj, *ev, bank_out, sub_out)) return true;
  }
  for (const auto& ev : proj.events) {
    if (resolve_first_sounddef_entry(proj, ev, bank_out, sub_out)) return true;
  }
  return false;
}

}  // namespace audio
