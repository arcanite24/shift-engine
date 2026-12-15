// FH1-specific FMV catalog discovery, DLC video scanning, and StringTables subtitle resolution.
#include "fmv/fmv_internal.h"

#include <iterator>
#include <system_error>
#include <utility>

#include "fh1data/fs_walk.h"
#include "fh1data/stringtables.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace {

std::string loc_str(std::string_view table, std::string_view id, const char* fallback) {
  const uint32_t packed = (uint32_t(fh1::string_hash(table)) << 16) | uint32_t(fh1::string_hash(id));
  const std::string ref = "_&" + std::to_string(packed);
  if (const auto fn = fmv_detail::get_subtitle_resolver()) {
    const std::string resolved = fn(ref);
    if (!resolved.empty() && resolved != ref && resolved.rfind("_&", 0) != 0) return resolved;
  }
  const std::string resolved = ui::lookup_text(ref);
  if (!resolved.empty() && resolved != ref && resolved.rfind("_&", 0) != 0) return resolved;
  return fallback;
}

std::string movie_relpath(FmvMovieId id) {
  switch (id) {
    case FmvMovieId::kT10MsCombined:
      return "splash_intros/T10_MS_Combined.wmv";
    case FmvMovieId::kMsgsLogo:
      return "splash_intros/MSGS_Logo.wmv";
    case FmvMovieId::kDolbyCorona:
      return "splash_intros/Dolby_Corona_Intro.wmv";
    case FmvMovieId::kForzaIntro:
      return "splash_intros/Forza_Intro.wmv";
    case FmvMovieId::kForzaTone:
      return "splash_intros/Forza_Tone.wmv";
    case FmvMovieId::kPressStart:
      return "PressStart.wmv";
    case FmvMovieId::kFmv01Opening:
      return "FMV_01.wmv";
    case FmvMovieId::kFmv02Ceremony:
      return "FMV_02.wmv";
    case FmvMovieId::kFmv04Credits:
      return "FMV_04.wmv";
    case FmvMovieId::kWristbandGet:
      return "WristbandGet.wmv";
    case FmvMovieId::kRallyBgLoop:
      return "Splash_Intros/BgLoop.wmv";
    case FmvMovieId::kRallyForzaTone:
      return "Splash_Intros/Forza_Tone_Rally.wmv";
    case FmvMovieId::kClubIntro:
      return "Splash_Intros/car_challenges_intro.wmv";
  }
  return "FMV_01.wmv";
}

std::filesystem::path check_videos_dir(const std::filesystem::path& vdir, const std::filesystem::path& rel,
                                       const std::string& fname_low) {
  std::error_code ec;
  if (vdir.empty() || !std::filesystem::is_directory(fh1::usable_path(vdir), ec)) return {};
  const std::filesystem::path direct[] = {
      vdir / rel,
      vdir / "Splash_Intros" / rel.filename(),
      vdir / rel.filename(),
  };
  for (const auto& c : direct) {
    if (std::filesystem::exists(fh1::usable_path(c), ec)) return fh1::short_path(c);
  }
  for (const auto& dir : {vdir / "Splash_Intros", vdir}) {
    std::error_code dec;
    const auto udir = fh1::usable_path(dir);
    if (!std::filesystem::is_directory(udir, dec) || dec) continue;
    std::filesystem::directory_iterator it(udir, std::filesystem::directory_options::skip_permission_denied, dec);
    for (const std::filesystem::directory_iterator end; !dec && it != end; it.increment(dec)) {
      if (shift::core::lower_ascii(it->path().filename().string()) == fname_low) return fh1::short_path(it->path());
    }
  }
  return {};
}

std::filesystem::path check_dlczips_dir(const std::filesystem::path& dlczips, const std::filesystem::path& rel,
                                        const std::string& fname_low) {
  std::error_code zec;
  const auto udlczips = fh1::usable_path(dlczips);
  if (!std::filesystem::is_directory(udlczips, zec) || zec) return {};
  std::filesystem::directory_iterator it(udlczips, std::filesystem::directory_options::skip_permission_denied, zec);
  for (const std::filesystem::directory_iterator end; !zec && it != end; it.increment(zec)) {
    std::error_code de;
    if (!it->is_directory(de) || de) continue;
    if (auto hit = check_videos_dir(it->path() / "Media" / "UI" / "Videos", rel, fname_low); !hit.empty()) return hit;
  }
  return {};
}

std::filesystem::path scan_dlc_root(const std::filesystem::path& dlc_root, const std::filesystem::path& rel,
                                    const std::string& fname_low) {
  std::error_code pec;
  const auto uroot = fh1::usable_path(dlc_root);
  if (dlc_root.empty() || !std::filesystem::is_directory(uroot, pec) || pec) return {};
  if (auto hit = check_dlczips_dir(dlc_root / "Media" / "DLCZips", rel, fname_low); !hit.empty()) return hit;
  std::filesystem::directory_iterator it(uroot, std::filesystem::directory_options::skip_permission_denied, pec);
  for (const std::filesystem::directory_iterator end; !pec && it != end; it.increment(pec)) {
    std::error_code de;
    if (!it->is_directory(de) || de) continue;
    if (auto hit = check_dlczips_dir(it->path() / "Media" / "DLCZips", rel, fname_low); !hit.empty()) return hit;
  }
  return {};
}

bool match_dlc_walk_entry(const std::filesystem::directory_entry& e, const std::filesystem::path& rel,
                          const std::string& fname_low, std::filesystem::path& found) {
  std::error_code fec;
  const auto p = e.path();
  const std::string name_low = shift::core::lower_ascii(p.filename().string());
  if (e.is_directory(fec) && !fec) {
    const std::string parent_low = shift::core::lower_ascii(p.parent_path().filename().string());
    if (name_low == "dlczips" && parent_low == "media") {
      if (auto hit = check_dlczips_dir(p, rel, fname_low); !hit.empty()) {
        found = std::move(hit);
        return false;
      }
    } else if (name_low == "videos" && parent_low == "ui") {
      if (auto hit = check_videos_dir(p, rel, fname_low); !hit.empty()) {
        found = std::move(hit);
        return false;
      }
    }
    return true;
  }
  if (e.is_regular_file(fec) && !fec && name_low == fname_low) {
    const std::string parent_low = shift::core::lower_ascii(p.parent_path().filename().string());
    if (parent_low == "videos" || parent_low == "splash_intros") {
      found = fh1::short_path(p);
      return false;
    }
  }
  return true;
}

std::filesystem::path scan_dlc_recursive(const std::filesystem::path& root, const std::filesystem::path& rel,
                                         const std::string& fname_low) {
  std::error_code rec;
  if (root.empty()) return {};
  const auto norm = root.lexically_normal();
  if (!std::filesystem::is_directory(fh1::usable_path(norm), rec) || rec) return {};
  std::filesystem::path found;
  fh1::walk_tree(
      norm, [&](const std::filesystem::directory_entry& e) { return match_dlc_walk_entry(e, rel, fname_low, found); },
      8);
  return found;
}

}  // namespace

namespace fmv_detail {

const char* fh1_movie_label(FmvMovieId id) {
  switch (id) {
    case FmvMovieId::kT10MsCombined:
      return "Turn 10 / Microsoft Studios";
    case FmvMovieId::kMsgsLogo:
      return "Microsoft Game Studios";
    case FmvMovieId::kDolbyCorona:
      return "Dolby Digital";
    case FmvMovieId::kForzaIntro:
      return "Forza Horizon Intro";
    case FmvMovieId::kForzaTone:
      return "Forza Horizon Tone";
    case FmvMovieId::kPressStart:
      return "Press Start";
    case FmvMovieId::kFmv01Opening:
      return "Horizon Festival Opening";
    case FmvMovieId::kFmv02Ceremony:
      return "Wristband Ceremony";
    case FmvMovieId::kFmv04Credits:
      return "Credits";
    case FmvMovieId::kWristbandGet:
      return "Wristband Unlocked";
    case FmvMovieId::kRallyBgLoop:
      return "Horizon Rally Background";
    case FmvMovieId::kRallyForzaTone:
      return "Horizon Rally Intro";
    case FmvMovieId::kClubIntro:
      return "1000 Club Intro";
  }
  return "FMV";
}

std::string resolve_fh1_subtitle_text(FmvMovieId movie_id, std::string_view title, int idx) {
  const char* prefix = nullptr;
  if (movie_id == FmvMovieId::kFmv01Opening || title == "FMV_01") {
    prefix = "IDS_FMV_01_";
  } else if (movie_id == FmvMovieId::kFmv02Ceremony || movie_id == FmvMovieId::kWristbandGet || title == "FMV_02") {
    prefix = "IDS_FMV_02_";
  } else if (movie_id == FmvMovieId::kFmv04Credits || title == "FMV_04") {
    prefix = "IDS_FMV_04_";
  } else {
    return {};
  }

  if (const auto fn = get_subtitle_resolver()) {
    const std::string key = std::string(prefix) + std::to_string(idx);
    const uint32_t packed = (uint32_t(fh1::string_hash("Subtitles")) << 16) | uint32_t(fh1::string_hash(key));
    const std::string ref = "_&" + std::to_string(packed);
    const std::string resolved = fn(ref);
    if (!resolved.empty() && resolved != ref && resolved.rfind("_&", 0) != 0) return resolved;
  }

  static const char* kFmv01Lines[] = {
      "SCOTT TYLER: Welcome to Colorado — the Horizon Festival is officially underway!",
      "ALICE HART: Cars, music, and the greatest open roads in America. Only 250 festival passes remain!",
      "SCOTT TYLER: Grab your keys and get to the Horizon Festival entrance before the gates close!",
  };
  static const char* kFmv02Lines[] = {
      "ALICE HART: You made it to Horizon — this wristband opens the roads of Colorado.",
      "ALICE HART: Win races, earn popularity, and climb all the way to Darius Flynt's Horizon Finale!",
  };
  static const char* kFmv04Lines[] = {
      "ALICE HART: Colorado has a new Horizon Champion — thank you for making this the greatest Festival ever!",
      "SCOTT TYLER: Turn up the radio and keep driving — the roads of Horizon Colorado are yours forever!",
  };
  if (movie_id == FmvMovieId::kFmv01Opening || title == "FMV_01") {
    return kFmv01Lines[size_t(idx) % std::size(kFmv01Lines)];
  }
  if (movie_id == FmvMovieId::kFmv02Ceremony || movie_id == FmvMovieId::kWristbandGet || title == "FMV_02") {
    return kFmv02Lines[size_t(idx) % std::size(kFmv02Lines)];
  }
  return kFmv04Lines[size_t(idx) % std::size(kFmv04Lines)];
}

std::string resolve_fh1_banner_subtitle() {
  return loc_str("InGame", "IDS_HorizonFestival", "HORIZON FESTIVAL CUTSCENE");
}

struct Fh1FmvSubtitleRegistrar {
  Fh1FmvSubtitleRegistrar() {
    FmvPlayer::set_movie_subtitle_provider(resolve_fh1_subtitle_text);
    FmvPlayer::set_banner_subtitle_provider(resolve_fh1_banner_subtitle);
  }
};
const Fh1FmvSubtitleRegistrar g_fh1_fmv_subtitle_registrar{};

}  // namespace fmv_detail

std::vector<FmvCatalogEntry> FmvPlayer::discover_movies(const std::filesystem::path& game_root,
                                                        const std::filesystem::path& state_root) {
  static constexpr std::pair<FmvMovieId, bool> kCatalog[] = {
      {FmvMovieId::kT10MsCombined, true}, {FmvMovieId::kMsgsLogo, true},       {FmvMovieId::kDolbyCorona, true},
      {FmvMovieId::kForzaIntro, true},    {FmvMovieId::kForzaTone, true},      {FmvMovieId::kPressStart, false},
      {FmvMovieId::kFmv01Opening, false}, {FmvMovieId::kFmv02Ceremony, false}, {FmvMovieId::kFmv04Credits, false},
      {FmvMovieId::kWristbandGet, false}, {FmvMovieId::kRallyBgLoop, false},   {FmvMovieId::kRallyForzaTone, true},
      {FmvMovieId::kClubIntro, true},
  };
  std::vector<FmvCatalogEntry> out;
  std::error_code ec;
  for (const auto& [id, splash] : kCatalog) {
    FmvCatalogEntry e;
    e.id = id;
    e.name = fmv_detail::fh1_movie_label(id);
    e.is_boot_splash = splash;
    e.path = resolve_movie(game_root, id, state_root);
    e.exists = !e.path.empty() && std::filesystem::exists(e.path, ec);
    out.push_back(std::move(e));
  }
  return out;
}

std::filesystem::path FmvPlayer::resolve_movie(const std::filesystem::path& game_root, FmvMovieId id,
                                               const std::filesystem::path& state_root) {
  std::error_code ec;
  const std::filesystem::path rel = movie_relpath(id);
  const std::string stem = rel.stem().string();
  const std::string fname_low = shift::core::lower_ascii(rel.filename().string());

  if (!game_root.empty()) {
    const auto vid_dir = game_root / "media" / "ui" / "videos";
    const auto mov_dir = game_root / "media" / "movies";
    const std::filesystem::path candidates[] = {
        vid_dir / rel,
        mov_dir / (stem + ".bik"),
        vid_dir / (stem + ".bik"),
        mov_dir / rel.filename(),
    };
    for (const auto& c : candidates) {
      if (std::filesystem::exists(c, ec)) return c;
    }
    if (id == FmvMovieId::kWristbandGet) {
      const std::filesystem::path fbs[] = {
          vid_dir / "FMV_02.wmv",
          mov_dir / "FMV_02.bik",
          mov_dir / "WristbandGet.bik",
      };
      for (const auto& fb : fbs) {
        if (std::filesystem::exists(fb, ec)) return fb;
      }
    }
  }

  if (!state_root.empty()) {
    const std::filesystem::path dlc_roots[] = {
        state_root / "user" / "0000000000000000" / "4D5309C9" / "00000002",
        state_root / "00000002",
        state_root / "dlc",
        state_root,
    };
    for (const auto& r : dlc_roots) {
      if (auto hit = scan_dlc_root(r, rel, fname_low); !hit.empty()) return hit;
    }
    if (auto hit = scan_dlc_recursive(state_root / "dlc", rel, fname_low); !hit.empty()) return hit;
  }
  if (!game_root.empty()) {
    if (auto hit = check_dlczips_dir(game_root / "media" / "DLCZips", rel, fname_low); !hit.empty()) return hit;
    const std::filesystem::path sibling_dlcs[] = {
        (game_root / ".." / "dlc").lexically_normal(),
        (game_root / ".." / ".." / "dlc").lexically_normal(),
    };
    for (const auto& r : sibling_dlcs) {
      if (auto hit = scan_dlc_recursive(r, rel, fname_low); !hit.empty()) return hit;
    }
  }
  return {};
}

}  // namespace carview
