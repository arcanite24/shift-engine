#include "audio/fh1_bank_catalog.h"

#include <algorithm>
#include <array>
#include <string>
#include <system_error>

#include "audio/fev.h"
#include "audio/vfs_audio_bridge.h"
#include "cars/mods.h"
#include "shift/core/string_utils.h"

namespace audio {
namespace {

constexpr std::array<const char*, 38> kAllAmbienceFevs = {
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

int fh1_ambience_fev_priority(std::string_view filename) {
  for (size_t i = 0; i < kAllAmbienceFevs.size(); ++i) {
    if (shift::core::iequals_ascii(filename, kAllAmbienceFevs[i])) return static_cast<int>(i);
  }
  return static_cast<int>(kAllAmbienceFevs.size());
}

std::filesystem::path resolve_fh1_vo_fev(const std::filesystem::path& vo_dir, std::string_view lang) {
  if (vo_dir.empty()) return {};
  const std::string code = shift::core::upper_ascii(lang.empty() ? "EN" : lang);
  auto fev = cars::mods::resolve(vo_dir / ("VO_" + code + ".fev"));
  if (io_exists(fev)) return fev;
  auto fallback = cars::mods::resolve(vo_dir / "VO_EN.fev");
  if (io_exists(fallback)) return fallback;
  return {};
}

bool resolve_fh1_vo_wavebank(const std::filesystem::path& vo_dir, std::string_view lang,
                             std::filesystem::path& fsb_out) {
  const auto fev_path = resolve_fh1_vo_fev(vo_dir, lang);
  if (fev_path.empty()) return false;
  FevProject proj;
  if (!load_fev(fev_path, proj, nullptr)) return false;
  std::error_code ec;
  for (const auto& wb : proj.wavebanks) {
    if (wb.name.empty()) continue;
    const auto cand = cars::mods::resolve(proj.dir / (wb.name + ".fsb"));
    if (io_exists(cand)) {
      fsb_out = cand;
      return true;
    }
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
