#include "games/fm4/fm4_career_data.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

#include "shift/catalog/pi_bands.h"
#include "shift/core/string_utils.h"

namespace shift::games::fm4 {
namespace {

using shift::core::iends_with_ascii;
using shift::core::iequals_ascii;
using shift::core::istarts_with_ascii;
using shift::core::lower_ascii;
using shift::core::trim_ascii;

bool is_fm4_showroom_stem(std::string_view stem) {
  return iequals_ascii(stem, "homespace") || iequals_ascii(stem, "uitrack") || iequals_ascii(stem, "uiautoshow") ||
         iequals_ascii(stem, "uiworkshop") || iequals_ascii(stem, "uipaintshop");
}

std::string normalize_ribbon_name(std::string_view raw) {
  const std::string lo = lower_ascii(trim_ascii(raw));
  if (lo.empty()) return {};
  if (lo.rfind("ribbon_", 0) == 0 && lo.size() > 7u) return lo;
  for (char c : lo) {
    if (!std::isdigit(static_cast<unsigned char>(c))) return lo;
  }
  char buf[24];
  std::snprintf(buf, sizeof(buf), "ribbon_%02d", std::atoi(lo.c_str()));
  return buf;
}

uint32_t laps_for_track_length(double length_m) {
  if (length_m >= 8500.0) return 2u;
  if (length_m > 0.0 && length_m <= 2800.0) return 4u;
  return 3u;
}

int32_t resolve_fm4_class_from_pi(int32_t class_id, int32_t pi) {
  if (class_id >= 0 && class_id <= 9) return class_id;
  if (pi <= 200) return 0;
  if (pi <= 275) return 1;
  if (pi <= 350) return 2;
  if (pi <= 425) return 3;
  if (pi <= 500) return 4;
  if (pi <= 600) return 5;
  if (pi <= 700) return 6;
  if (pi <= 800) return 7;
  if (pi <= 875) return 8;
  return 9;
}

std::set<std::string> collect_vfs_car_stems(const shift::vfs::VirtualFileSystem& vfs) {
  constexpr std::string_view kPrefix = "media/cars/";
  std::set<std::string> stems;
  for (const auto& vpath : vfs.list_files("media/cars")) {
    if (vpath.size() <= kPrefix.size() || !istarts_with_ascii(vpath, kPrefix)) continue;
    const std::string_view tail = std::string_view(vpath).substr(kPrefix.size());
    const size_t slash = tail.find('/');
    if (slash == std::string_view::npos) {
      if (iends_with_ascii(tail, ".zip") && tail.size() > 4u) {
        const std::string stem = lower_ascii(tail.substr(0, tail.size() - 4u));
        if (stem != "shared" && !iends_with_ascii(stem, "_slod")) stems.insert(stem);
      }
    } else {
      const std::string dir = lower_ascii(tail.substr(0, slash));
      const std::string_view member = tail.substr(slash + 1);
      if (dir.empty() || dir == "shared" || iends_with_ascii(dir, "_slod")) continue;
      if (iends_with_ascii(member, ".carbin") || iequals_ascii(member, "carattribs.xml")) stems.insert(dir);
    }
  }
  return stems;
}

void load_mounted_tracks(const shift::vfs::VirtualFileSystem& vfs, const shift::catalog::IRacingCatalog* catalog,
                         std::vector<Fm4TrackDef>& out_tracks) {
  constexpr std::string_view kPrefix = "media/tracks/";
  std::map<std::string, const shift::catalog::CatalogTrack*> cat_by_lo;
  if (catalog) {
    for (const auto& t : catalog->tracks()) {
      if (t.is_homespace) continue;
      const std::string key = lower_ascii(t.media_name.empty() ? t.short_name : t.media_name);
      if (!key.empty() && cat_by_lo.find(key) == cat_by_lo.end()) cat_by_lo.emplace(key, &t);
    }
  }

  std::map<std::string, std::string> vfs_racing;
  std::map<std::string, std::string> vfs_showroom;
  for (const auto& vpath : vfs.list_files("media/tracks")) {
    if (vpath.size() <= kPrefix.size() || !istarts_with_ascii(vpath, kPrefix)) continue;
    const std::string_view tail = std::string_view(vpath).substr(kPrefix.size());
    const size_t slash = tail.find('/');
    if (slash == std::string_view::npos) continue;
    const std::string_view trk = tail.substr(0, slash);
    const std::string_view rest = tail.substr(slash + 1);
    if (trk.empty()) continue;
    if (!iequals_ascii(rest, "bin.zip") && !iends_with_ascii(rest, ".col") && !iends_with_ascii(rest, ".pvs")) continue;
    const std::string lo = lower_ascii(trk);
    if (is_fm4_showroom_stem(trk)) {
      vfs_showroom.emplace(lo, std::string(trk));
    } else {
      vfs_racing.emplace(lo, std::string(trk));
    }
  }

  const auto& vfs_chosen = !vfs_racing.empty() ? vfs_racing : vfs_showroom;
  if (!vfs_chosen.empty()) {
    for (const auto& [lo, raw_name] : vfs_chosen) {
      Fm4TrackDef td{};
      auto cit = cat_by_lo.find(lo);
      if (cit != cat_by_lo.end() && cit->second) {
        const auto* ct = cit->second;
        td.media = ct->media_name.empty() ? raw_name : ct->media_name;
        td.display = !ct->display_name.empty() ? ct->display_name : td.media;
        td.length_meters = (ct->length_meters > 200.0) ? ct->length_meters : 4200.0;
      } else {
        td.media = raw_name;
        td.display = raw_name;
      }
      td.base_laps = laps_for_track_length(td.length_meters);
      td.ribbons = discover_fm4_track_ribbons(vfs, td.media, catalog);
      out_tracks.push_back(std::move(td));
    }
    return;
  }

  if (catalog) {
    for (const auto& [_, ct] : cat_by_lo) {
      if (!ct || !ct->active) continue;
      Fm4TrackDef td{};
      td.media = ct->media_name.empty() ? ct->short_name : ct->media_name;
      if (td.media.empty()) continue;
      td.display = !ct->display_name.empty() ? ct->display_name : td.media;
      td.length_meters = (ct->length_meters > 200.0) ? ct->length_meters : 4200.0;
      td.base_laps = laps_for_track_length(td.length_meters);
      td.ribbons = discover_fm4_track_ribbons(vfs, td.media, catalog);
      out_tracks.push_back(std::move(td));
    }
  }
}

void load_mounted_prize_cars(const shift::vfs::VirtualFileSystem& vfs, const shift::catalog::IRacingCatalog* catalog,
                             std::vector<Fm4PrizeCarDef>& out_cars) {
  if (!catalog || catalog->cars().empty()) return;
  const auto vfs_stems = collect_vfs_car_stems(vfs);
  const bool filter_by_vfs = !vfs_stems.empty();

  for (const auto& c : catalog->cars()) {
    if (c.media_name.empty() || iequals_ascii(c.media_name, "null")) continue;
    if (!c.selectable || !c.drivable || c.unicorn) continue;
    if (filter_by_vfs && vfs_stems.count(lower_ascii(c.media_name)) == 0u) continue;

    Fm4PrizeCarDef p{};
    p.media_name = c.media_name;
    p.display_name = !c.display_name.empty() ? c.display_name : c.media_name;
    if (const auto* mk = catalog->find_make(c.make_id); mk && !mk->display_name.empty()) {
      p.make_name = mk->display_name;
    } else {
      p.make_name = Fm4CareerSession::infer_make_from_car_media(c.media_name);
    }
    p.year = (c.year > 1900) ? c.year : 2011;
    p.pi = (c.performance_index >= 100) ? std::clamp<int>(c.performance_index, 100, 999) : 400;
    p.car_class = resolve_fm4_class_from_pi(c.class_id, p.pi);
    p.base_cost = (c.base_cost > 0) ? int64_t(c.base_cost) : int64_t(std::max(10000, p.pi * 120));
    out_cars.push_back(std::move(p));
  }

  std::sort(out_cars.begin(), out_cars.end(), [](const Fm4PrizeCarDef& a, const Fm4PrizeCarDef& b) {
    if (a.car_class != b.car_class) return a.car_class < b.car_class;
    if (a.pi != b.pi) return a.pi < b.pi;
    return a.media_name < b.media_name;
  });
}

void load_mounted_events(const shift::catalog::IRacingCatalog* catalog, const std::vector<Fm4TrackDef>& tracks,
                         std::vector<Fm4CatalogEventDef>& out_events) {
  if (!catalog || catalog->events().empty() || tracks.empty()) return;
  for (size_t i = 0; i < catalog->events().size(); ++i) {
    const auto& ce = catalog->events()[i];
    const auto& trk = tracks[i % tracks.size()];
    Fm4CatalogEventDef ev{};
    ev.event_id = "fm4_db_ev_" + std::to_string(ce.id > 0 ? ce.id : int64_t(i + 1));
    ev.title = !ce.name.empty() ? ce.name : ("World Tour " + trk.display);
    ev.category = (ce.number_of_races > 1) ? "Championship" : "World Tour Event";
    ev.track_media = trk.media;
    ev.track_display = trk.display;
    ev.ribbon_name = trk.ribbons.empty() ? std::string("ribbon_00") : trk.ribbons.front();
    ev.target_class = std::clamp<int32_t>(ce.target_class >= 0 ? ce.target_class : int32_t((i % 8u) + 1u), 0, 9);
    ev.level_req = std::max<int32_t>(1, ce.level);
    ev.laps = trk.base_laps;
    ev.base_cr_payout = (ce.cash_prize > 0) ? int64_t(ce.cash_prize) : (9000 + int64_t(ev.target_class) * 2500);
    ev.driver_xp_reward = std::max<int64_t>(1000, ev.base_cr_payout / 6);
    ev.affinity_xp_reward = std::max<int64_t>(900, ev.base_cr_payout / 8);
    ev.is_championship = (ce.number_of_races > 1);
    out_events.push_back(std::move(ev));
  }
}

void build_mounted_rivals(const std::vector<Fm4TrackDef>& tracks, const std::vector<Fm4PrizeCarDef>& cars,
                          std::vector<RivalsEventLadder>& out_rivals) {
  if (tracks.empty()) return;
  static constexpr std::array<const char*, 4> kRivalDrivers = {"M. ROSSI", "A. TAKAHASHI", "K. WEBER", "L. LAURENT"};
  static constexpr std::array<int32_t, 5> kTierClasses = {5, 6, 4, 7, 9};

  const size_t count = std::min<size_t>(tracks.size(), 8u);
  for (size_t i = 0; i < count; ++i) {
    const auto& trk = tracks[i];
    const int32_t cls = kTierClasses[i % kTierClasses.size()];
    const std::string cls_str = Fm4CareerSession::class_name(cls);

    std::vector<std::string> class_cars;
    for (const auto& c : cars) {
      if (std::abs(c.car_class - cls) <= 1) class_cars.push_back(c.media_name);
    }
    if (class_cars.empty()) {
      for (const auto& c : cars) class_cars.push_back(c.media_name);
    }

    const double base_speed_ms = 34.0 + double(cls) * 2.4;
    const double base_lap_s = std::clamp(trk.length_meters / base_speed_ms, 58.0, 235.0);

    RivalsEventLadder ladder{};
    ladder.event_id = "rivals_" + lower_ascii(trk.media) + "_" + lower_ascii(cls_str);
    ladder.title = trk.display + " Class " + cls_str + " Rivals";
    ladder.track_media = trk.media;
    ladder.car_class = cls;
    const size_t n_tiers = (i == 0u) ? 4u : 3u;
    for (size_t r = 0; r < n_tiers; ++r) {
      RivalsLeaderboardEntry ent{};
      ent.driver_tag = kRivalDrivers[(i + r) % kRivalDrivers.size()];
      ent.car_media =
          class_cars.empty() ? std::string("FER_458Italia_10") : class_cars[(i * 3u + r) % class_cars.size()];
      ent.lap_time_s = std::round((base_lap_s * (1.06 - 0.032 * double(r))) * 100.0) / 100.0;
      ent.clean_lap = (r > 0u || i > 0u);
      ent.bounty_cr = (6500 + int64_t(cls) * 1400) * int64_t(r + 1u);
      ent.bounty_affinity_xp = (850 + int64_t(cls) * 120) * int64_t(r + 1u);
      ladder.rivals.push_back(std::move(ent));
    }
    out_rivals.push_back(std::move(ladder));
  }
}

}  // namespace

std::pair<std::string, std::string> parse_fm4_track_ribbon_spec(std::string_view spec) {
  const std::string s(trim_ascii(spec));
  const size_t sep = s.find_first_of("/:#");
  if (sep == std::string::npos) return {s, {}};
  return {s.substr(0, sep), normalize_ribbon_name(std::string_view(s).substr(sep + 1))};
}

std::vector<std::string> discover_fm4_track_ribbons(const shift::vfs::VirtualFileSystem& vfs,
                                                    std::string_view track_name,
                                                    const shift::catalog::IRacingCatalog* catalog) {
  const std::string tlo = lower_ascii(track_name);
  if (tlo.empty()) return {"ribbon_00"};
  std::set<std::string> ribbons;

  const std::string prefix = "media/tracks/" + tlo + "/";
  for (const auto& vpath : vfs.list_files("media/tracks/" + tlo)) {
    if (!istarts_with_ascii(vpath, prefix)) continue;
    const std::string_view tail = std::string_view(vpath).substr(prefix.size());
    const size_t slash = tail.find('/');
    if (slash == std::string_view::npos) continue;
    const std::string_view sub = tail.substr(0, slash);
    const std::string_view file = tail.substr(slash + 1);
    if (!istarts_with_ascii(sub, "ribbon_")) continue;
    if (iends_with_ascii(file, ".col") || iends_with_ascii(file, ".pvs")) ribbons.insert(lower_ascii(sub));
  }

  const std::string geo_prefix = "media/ai/tracks/" + tlo + "_";
  for (const auto& vpath : vfs.list_files("media/ai/tracks")) {
    if (!istarts_with_ascii(vpath, geo_prefix) || !iends_with_ascii(vpath, ".geo")) continue;
    const std::string_view num =
        std::string_view(vpath).substr(geo_prefix.size(), vpath.size() - geo_prefix.size() - 4u);
    const std::string norm = normalize_ribbon_name(num);
    if (!norm.empty()) ribbons.insert(norm);
  }

  if (catalog && ribbons.empty()) {
    for (const auto& t : catalog->tracks()) {
      if (!iequals_ascii(t.media_name, track_name) && !iequals_ascii(t.short_name, track_name)) continue;
      if (t.ribbon_index >= 0) {
        char buf[24];
        std::snprintf(buf, sizeof(buf), "ribbon_%02d", int(t.ribbon_index));
        ribbons.insert(buf);
      }
    }
  }
  if (ribbons.empty()) ribbons.insert("ribbon_00");
  return {ribbons.begin(), ribbons.end()};
}

std::vector<std::string> discover_fm4_track_ribbon_targets(const shift::vfs::VirtualFileSystem& vfs,
                                                           const std::vector<std::string>& tracks,
                                                           const shift::catalog::IRacingCatalog* catalog) {
  std::vector<std::string> out;
  for (const auto& trk : tracks) {
    const auto ribbons = discover_fm4_track_ribbons(vfs, trk, catalog);
    if (ribbons.empty()) {
      out.push_back(trk);
      continue;
    }
    for (size_t i = 0; i < ribbons.size(); ++i) {
      out.push_back((i == 0 && iequals_ascii(ribbons[i], "ribbon_00")) ? trk : (trk + "/" + ribbons[i]));
    }
  }
  return out;
}

std::pair<std::string, std::string> resolve_fm4_track_and_ribbon(const shift::vfs::VirtualFileSystem& vfs,
                                                                 const std::vector<std::string>& avail_tracks,
                                                                 const shift::catalog::IRacingCatalog* catalog,
                                                                 std::string_view spec, bool showroom_mode) {
  auto [track_name, req_ribbon] = parse_fm4_track_ribbon_spec(spec);
  if (!avail_tracks.empty()) {
    bool exists = false;
    for (const auto& t : avail_tracks) {
      if (iequals_ascii(t, track_name)) {
        track_name = t;
        exists = true;
        break;
      }
    }
    if (!exists && !showroom_mode) {
      track_name = avail_tracks.front();
      for (const auto& t : avail_tracks) {
        if (iequals_ascii(t, "physicstrack")) {
          track_name = t;
          break;
        }
      }
    }
  }
  if (showroom_mode) return {track_name, "ribbon_00"};
  const auto ribbons = discover_fm4_track_ribbons(vfs, track_name, catalog);
  std::string chosen = ribbons.empty() ? std::string("ribbon_00") : ribbons.front();
  if (!req_ribbon.empty()) {
    for (const auto& r : ribbons) {
      if (iequals_ascii(r, req_ribbon)) {
        chosen = r;
        break;
      }
    }
  }
  return {track_name, chosen};
}

std::string sanitize_fm4_ghost_filename(std::string_view event_id) {
  std::string out;
  out.reserve(event_id.size() + 9u);
  for (char c : event_id) {
    const unsigned char uc = static_cast<unsigned char>(c);
    out.push_back((std::isalnum(uc) || c == '_' || c == '-') ? static_cast<char>(std::tolower(uc)) : '_');
  }
  return out + ".fm4ghost";
}

size_t load_fm4_rivals_ghosts_dir(const std::filesystem::path& ghosts_dir, Fm4CareerSession& session) {
  std::error_code ec;
  if (!std::filesystem::is_directory(ghosts_dir, ec)) return 0u;
  size_t loaded = 0u;
  for (const auto& ev : session.rivals_events()) {
    const auto gp = ghosts_dir / sanitize_fm4_ghost_filename(ev.event_id);
    if (!std::filesystem::is_regular_file(gp, ec)) continue;
    RivalsGhostRecord rec{};
    if (load_fm4_ghost(gp, rec, nullptr)) {
      session.set_rivals_ghost(ev.event_id, std::move(rec));
      ++loaded;
    }
  }
  return loaded;
}

bool save_fm4_rivals_ghost_in_dir(const std::filesystem::path& ghosts_dir, const RivalsGhostRecord& rec) {
  if (ghosts_dir.empty() || !rec.valid()) return false;
  return save_fm4_ghost(ghosts_dir / sanitize_fm4_ghost_filename(rec.event_id), rec, nullptr);
}

bool load_fm4_career_data_from_mounted(const shift::vfs::VirtualFileSystem& vfs,
                                       const shift::catalog::IRacingCatalog* catalog, Fm4CareerDataCatalog& out,
                                       std::string* error) {
  out = Fm4CareerDataCatalog{};
  load_mounted_tracks(vfs, catalog, out.tracks);
  load_mounted_prize_cars(vfs, catalog, out.prize_cars);
  load_mounted_events(catalog, out.tracks, out.events);
  build_mounted_rivals(out.tracks, out.prize_cars, out.rivals_events);

  out.loaded_from_mounted_data = !out.tracks.empty() || !out.prize_cars.empty() || !out.events.empty();
  if (!out.loaded_from_mounted_data) {
    if (error) *error = "no mounted FM4 tracks, cars, or events found in VFS/catalog";
    return false;
  }
  return true;
}

DriverLevelRewardOffer build_fm4_level_reward_offer(int driver_level, const std::vector<Fm4PrizeCarDef>& pool) {
  const int lv = std::clamp(driver_level, 2, Fm4CareerSession::kMaxDriverLevel);
  DriverLevelRewardOffer offer{};
  offer.driver_level = lv;
  const auto& src = pool.empty() ? fm4_default_fallback_prize_cars() : pool;
  if (src.empty()) return offer;

  int32_t min_cls = 0, max_cls = 1;
  if (lv <= 5) {
    min_cls = 0;
    max_cls = 1;
  } else if (lv <= 15) {
    min_cls = 2;
    max_cls = 3;
  } else if (lv <= 30) {
    min_cls = 4;
    max_cls = 5;
  } else if (lv <= 45) {
    min_cls = 6;
    max_cls = 6;
  } else if (lv <= 60) {
    min_cls = 7;
    max_cls = 8;
  } else {
    min_cls = 9;
    max_cls = 9;
  }

  std::vector<const Fm4PrizeCarDef*> tier_cars;
  for (const auto& c : src) {
    if (c.car_class >= min_cls && c.car_class <= max_cls) tier_cars.push_back(&c);
  }
  if (tier_cars.size() < 3u) {
    tier_cars.clear();
    for (const auto& c : src) tier_cars.push_back(&c);
  }

  const size_t want = (lv % 2 == 0) ? 3u : 4u;
  const size_t count = std::min(want, tier_cars.size());
  const size_t rot = static_cast<size_t>(lv) % tier_cars.size();
  offer.choices.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    const auto& tpl = *tier_cars[(rot + i) % tier_cars.size()];
    offer.choices.push_back(
        GiftCarChoice{tpl.media_name, tpl.display_name, tpl.make_name, tpl.year, tpl.car_class, tpl.pi});
  }
  return offer;
}

void enrich_fm4_cards_from_mounted_events(const Fm4CareerDataCatalog& data, int season, int stop,
                                          std::vector<Fm4WorldTourEventCard>& cards) {
  if (data.events.empty() || cards.empty()) return;
  const size_t base = static_cast<size_t>((std::max(1, season) - 1) * 5 + std::max(1, stop) - 1);
  for (size_t i = 0; i < cards.size(); ++i) {
    const auto& db_ev = data.events[(base + i) % data.events.size()];
    if (!db_ev.title.empty()) cards[i].title = db_ev.title;
    if (db_ev.base_cr_payout > 0) cards[i].base_cr_payout = std::max(cards[i].base_cr_payout, db_ev.base_cr_payout);
    if (!db_ev.track_media.empty()) {
      cards[i].track_media = db_ev.track_media;
      cards[i].track_display = db_ev.track_display.empty() ? db_ev.track_media : db_ev.track_display;
    }
    if (!db_ev.ribbon_name.empty() && !iequals_ascii(db_ev.ribbon_name, "ribbon_00")) {
      cards[i].track_media += "/" + db_ev.ribbon_name;
    }
  }
}

const std::vector<Fm4TrackDef>& fm4_default_fallback_tracks() {
  static const std::vector<Fm4TrackDef> kTracks = {
      {"BerneseAlps", "Bernese Alps", 3, 5800.0, {"ribbon_00"}},
      {"Hockenheimring", "Hockenheimring", 3, 4574.0, {"ribbon_00"}},
      {"PhysicsTrack", "Benchmark High Speed Ring", 4, 3200.0, {"ribbon_00"}},
      {"LagunaSeca", "Mazda Raceway Laguna Seca", 3, 3602.0, {"ribbon_00"}},
      {"LeMans", "Circuit de la Sarthe (Le Mans)", 2, 13629.0, {"ribbon_00"}},
      {"TopGear", "Top Gear Test Track", 4, 2820.0, {"ribbon_00"}},
      {"Infineon", "Infineon Raceway", 3, 4050.0, {"ribbon_00"}},
      {"Indianapolis", "Indianapolis Motor Speedway", 4, 4023.0, {"ribbon_00"}},
      {"Silverstone", "Silverstone Racing Circuit", 3, 5141.0, {"ribbon_00"}},
      {"Suzuka", "Suzuka Circuit", 3, 5807.0, {"ribbon_00"}},
      {"Mugello", "Mugello Autodromo Internazionale", 3, 5245.0, {"ribbon_00"}},
      {"Sebring", "Sebring International Raceway", 3, 5955.0, {"ribbon_00"}},
  };
  return kTracks;
}

const std::vector<Fm4PrizeCarDef>& fm4_default_fallback_prize_cars() {
  static const std::vector<Fm4PrizeCarDef> kPool = {
      {"FOR_FiestaZetecS_09", "2009 Ford Fiesta Zetec S", "Ford", 2009, 0, 195, 14000},
      {"HON_FitSport_09", "2009 Honda Fit Sport", "Honda", 2009, 0, 185, 13500},
      {"VW_Fox_11", "2011 Volkswagen Fox", "Volkswagen", 2011, 0, 175, 12000},
      {"NIS_VersaSL_09", "2009 Nissan Versa SL", "Nissan", 2009, 0, 188, 13000},
      {"MAZ_MX5Superlight_10", "2010 Mazda MX-5 Superlight", "Mazda", 2010, 2, 340, 28000},
      {"HON_CivicSi_06", "2006 Honda Civic Si Coupe", "Honda", 2006, 2, 332, 22000},
      {"SUB_ImprezaWRXSTI_08", "2008 Subaru Impreza WRX STI", "Subaru", 2008, 3, 412, 34000},
      {"VW_GolfR_10", "2010 Volkswagen Golf R", "Volkswagen", 2010, 3, 418, 36000},
      {"BMW_M3E92_08", "2008 BMW M3", "BMW", 2008, 5, 535, 62000},
      {"POR_997GT3_07", "2007 Porsche 911 GT3", "Porsche", 2007, 5, 585, 110000},
      {"AUD_R8_08", "2008 Audi R8 4.2 FSI", "Audi", 2008, 5, 555, 118000},
      {"CHE_CamaroSS_10", "2010 Chevrolet Camaro SS", "Chevrolet", 2010, 4, 488, 36000},
      {"FER_458Italia_10", "2010 Ferrari 458 Italia", "Ferrari", 2010, 6, 623, 240000},
      {"VIP_Viper_13", "2013 SRT Viper GTS", "SRT", 2013, 6, 638, 120000},
      {"LAM_GallardoLP570_11", "2011 Lamborghini Gallardo LP570-4", "Lamborghini", 2011, 6, 645, 250000},
      {"MCL_MP412C_11", "2011 McLaren MP4-12C", "McLaren", 2011, 6, 665, 230000},
      {"POR_045_GT3RSR_11", "2011 Porsche #45 Flying Lizard 911 GT3-RSR", "Porsche", 2011, 7, 790, 900000},
      {"FER_458GTE_11", "2011 Ferrari #62 Risi Competizione 458", "Ferrari", 2011, 7, 795, 950000},
      {"BMW_M3GT2_09", "2009 BMW #92 Rahal Letterman M3 GT2", "BMW", 2009, 7, 785, 850000},
      {"AST_DBR9_08", "2008 Aston Martin #009 DBR9", "Aston Martin", 2008, 8, 845, 1100000},
      {"PEU_908_09", "2009 Peugeot #9 Team Total 908", "Peugeot", 2009, 9, 965, 2200000},
      {"AUD_R15Plus_11", "2011 Audi #2 Audi Sport Team Joest R15++", "Audi", 2011, 9, 975, 2400000},
      {"AST_LolaB0960_09", "2009 Aston Martin #007 Lola", "Aston Martin", 2009, 9, 960, 2000000},
      {"ACU_15_ARX01B_08", "2008 Acura #15 Lowe's Fernandez ARX-01b", "Acura", 2008, 9, 940, 1800000},
  };
  return kPool;
}

std::vector<RivalsEventLadder> fm4_default_fallback_rivals() {
  return {
      {"rivals_alps_a",
       "Bernese Alps Class A Rivals",
       "BerneseAlps",
       5,
       {{"M. ROSSI", "AUD_R8_08", 118.500, false, 6000, 800},
        {"A. TAKAHASHI", "BMW_M3E92_08", 114.200, true, 9000, 1100},
        {"K. WEBER", "POR_997GT3_07", 110.800, true, 14000, 1500},
        {"L. LAURENT", "FER_458Italia_10", 107.400, true, 22000, 2200}},
       0,
       false,
       0.0,
       false,
       {},
       0},
      {"rivals_hockenheim_s",
       "Hockenheimring Supercar Rivals",
       "Hockenheimring",
       6,
       {{"S. MORETTI", "FER_458Italia_10", 108.900, true, 10000, 1200},
        {"D. VANCE", "VIP_Viper_13", 105.400, true, 15000, 1600},
        {"R. SATO", "MCL_MP412C_11", 102.100, true, 24000, 2400}},
       0,
       false,
       0.0,
       false,
       {},
       0},
      {"rivals_topgear_b",
       "Top Gear Test Track Power Lap",
       "TopGear",
       4,
       {{"STIG BENCHMARK", "SUB_ImprezaWRXSTI_08", 86.500, true, 7500, 950},
        {"T. CLARK", "CHE_CamaroSS_10", 83.200, true, 12000, 1300},
        {"J. HAMMOND", "POR_997GT3_07", 79.800, true, 18000, 1900}},
       0,
       false,
       0.0,
       false,
       {},
       0},
      {"rivals_benchmark_a",
       "Benchmark High Speed Ring Rivals",
       "PhysicsTrack",
       5,
       {{"TEST DRIVER", "BMW_M3E92_08", 92.400, true, 8000, 1000},
        {"PRO ENGINEER", "POR_997GT3_07", 88.900, true, 13500, 1450},
        {"FACTORY ACE", "VIP_Viper_13", 85.100, true, 20000, 2100}},
       0,
       false,
       0.0,
       false,
       {},
       0},
      {"rivals_lemans_r1",
       "Le Mans Prototype Rivals",
       "LeMans",
       9,
       {{"H. MULLER", "AST_LolaB0960_09", 214.000, true, 18000, 1800},
        {"T. KRISTEN", "AUD_R15Plus_11", 206.500, true, 28000, 2600},
        {"S. BOURDAIS", "PEU_908_09", 199.800, true, 42000, 3500}},
       0,
       false,
       0.0,
       false,
       {},
       0},
  };
}

}  // namespace shift::games::fm4
