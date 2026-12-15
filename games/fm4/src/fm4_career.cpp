#include "games/fm4/fm4_career.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <utility>

#include "drive/save.h"
#include "games/fm4/fm4_career_data.h"
#include "profile/profiles.h"
#include "shift/core/string_utils.h"

namespace shift::games::fm4 {
namespace fs = std::filesystem;

namespace {

using shift::core::lower_ascii;
using shift::core::trim_ascii;

constexpr std::array<const char*, 10> kSeasonNames = {
    "Rookie", "Amateur",      "Clubman", "Sportsman",    "Semi-Pro",
    "Expert", "Professional", "Master",  "Championship", "World Champion",
};

constexpr std::array<const char*, 10> kClassNames = {
    "F", "E", "D", "C", "B", "A", "S", "R3", "R2", "R1",
};

std::string encode_token(std::string_view s) {
  if (s.empty()) return "-";
  std::string out;
  out.reserve(s.size() + 8);
  for (unsigned char c : s) {
    if (c == '%' || c <= 32u || c > 126u) {
      char buf[4];
      std::snprintf(buf, sizeof(buf), "%%%02X", static_cast<unsigned int>(c));
      out += buf;
    } else {
      out.push_back(static_cast<char>(c));
    }
  }
  return out;
}

std::string decode_token(std::string_view s) {
  if (s == "-") return {};
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size()) {
      auto hex_val = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
        if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
        return -1;
      };
      const int hi = hex_val(s[i + 1]);
      const int lo = hex_val(s[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
        continue;
      }
    }
    out.push_back(s[i]);
  }
  return out;
}

bool read_all_text(const fs::path& p, std::string& out) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

double position_cr_multiplier(int finish_position) {
  switch (finish_position) {
    case 1:
      return 1.00;
    case 2:
      return 0.78;
    case 3:
      return 0.62;
    case 4:
      return 0.50;
    case 5:
      return 0.42;
    case 6:
      return 0.35;
    default:
      return 0.25;
  }
}

double position_xp_multiplier(int finish_position) {
  switch (finish_position) {
    case 1:
      return 1.00;
    case 2:
      return 0.85;
    case 3:
      return 0.74;
    case 4:
      return 0.62;
    case 5:
      return 0.54;
    default:
      return 0.45;
  }
}

Fm4EventMedal medal_for_position(int finish_position) {
  if (finish_position == 1) return Fm4EventMedal::kGold;
  if (finish_position == 2) return Fm4EventMedal::kSilver;
  if (finish_position == 3) return Fm4EventMedal::kBronze;
  return Fm4EventMedal::kNone;
}

Fm4GarageCar make_garage_car_from_choice(const GiftCarChoice& c, std::string source) {
  Fm4GarageCar g{};
  g.media_name = c.media_name;
  g.display_name = c.display_name;
  g.make_name = c.make_name;
  g.year = c.year;
  g.car_class = c.car_class;
  g.pi = c.pi;
  g.source = std::move(source);
  return g;
}

bool parse_i64_strict(std::string_view sv, int64_t& out) {
  const std::string s(trim_ascii(sv));
  if (s.empty()) return false;
  char* endp = nullptr;
  const long long v = std::strtoll(s.c_str(), &endp, 10);
  if (endp == s.c_str() || (endp && *endp != '\0')) return false;
  out = static_cast<int64_t>(v);
  return true;
}

}  // namespace

const char* to_string(Fm4EventMedal medal) {
  switch (medal) {
    case Fm4EventMedal::kNone:
      return "None";
    case Fm4EventMedal::kBronze:
      return "Bronze";
    case Fm4EventMedal::kSilver:
      return "Silver";
    case Fm4EventMedal::kGold:
      return "Gold";
  }
  return "None";
}

// =============================================================================
// Rivals Mode Helpers & `.fm4ghost` Serialization (FM4-27)
// =============================================================================

bool rivals_lap_beats(double cand_time_s, bool cand_clean, double target_time_s, bool target_clean) {
  if (!std::isfinite(cand_time_s) || cand_time_s <= 0.0) return false;
  if (!std::isfinite(target_time_s) || target_time_s <= 0.0) return true;
  if (cand_clean != target_clean) {
    // Certified clean laps ALWAYS beat dirty laps regardless of raw time.
    return cand_clean;
  }
  return cand_time_s < target_time_s;
}

std::string serialize_fm4_ghost(const RivalsGhostRecord& ghost) {
  std::ostringstream os;
  os.imbue(std::locale::classic());
  os << std::fixed << std::setprecision(6);
  os << "shift-fm4-ghost 1\n";
  os << "event " << encode_token(ghost.event_id) << "\n";
  os << "track " << encode_token(ghost.track_media) << "\n";
  os << "car " << encode_token(ghost.car_media) << "\n";
  os << "driver " << encode_token(ghost.driver_tag) << "\n";
  os << "lap " << ghost.lap_time_s << " " << (ghost.clean_lap ? 1 : 0) << "\n";
  os << "samples " << ghost.samples.size() << "\n";
  for (const auto& s : ghost.samples) {
    os << "s " << s.time_s << " " << s.x << " " << s.y << " " << s.z << " " << s.yaw_rad << " " << s.speed_ms << " "
       << s.steer_rad << "\n";
  }
  return os.str();
}

bool parse_fm4_ghost(std::string_view text, RivalsGhostRecord& out, std::string* error) {
  out = RivalsGhostRecord{};
  std::istringstream is{std::string(text)};
  is.imbue(std::locale::classic());

  std::string line;
  if (!std::getline(is, line)) {
    if (error) *error = "empty .fm4ghost payload";
    return false;
  }
  if (!line.empty() && line.back() == '\r') line.pop_back();
  {
    std::istringstream hdr(line);
    hdr.imbue(std::locale::classic());
    std::string magic;
    int ver = 0;
    if (!(hdr >> magic >> ver) || magic != "shift-fm4-ghost") {
      if (error) *error = "invalid .fm4ghost header";
      return false;
    }
    if (ver < 1 || ver > 1) {
      if (error) *error = "unsupported .fm4ghost version " + std::to_string(ver);
      return false;
    }
  }

  while (std::getline(is, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    std::istringstream ls(line);
    ls.imbue(std::locale::classic());
    std::string key;
    if (!(ls >> key)) continue;

    if (key == "event") {
      std::string tok;
      if (ls >> tok) out.event_id = decode_token(tok);
    } else if (key == "track") {
      std::string tok;
      if (ls >> tok) out.track_media = decode_token(tok);
    } else if (key == "car") {
      std::string tok;
      if (ls >> tok) out.car_media = decode_token(tok);
    } else if (key == "driver") {
      std::string tok;
      if (ls >> tok) out.driver_tag = decode_token(tok);
    } else if (key == "lap") {
      int clean_i = 1;
      if (ls >> out.lap_time_s >> clean_i) {
        out.clean_lap = (clean_i != 0);
      }
    } else if (key == "samples") {
      size_t count = 0;
      if (ls >> count) {
        out.samples.reserve(std::min<size_t>(count, 200000u));
      }
    } else if (key == "s") {
      RivalsGhostSample smp{};
      if (ls >> smp.time_s >> smp.x >> smp.y >> smp.z >> smp.yaw_rad >> smp.speed_ms >> smp.steer_rad) {
        out.samples.push_back(smp);
      }
    }
  }

  if (!out.valid()) {
    if (error) *error = "incomplete .fm4ghost record";
    return false;
  }
  return true;
}

bool save_fm4_ghost(const fs::path& path, const RivalsGhostRecord& ghost, std::string* error) {
  if (!ghost.valid()) {
    if (error) *error = "cannot save invalid .fm4ghost record";
    return false;
  }
  return drive::atomic_write_file(path, serialize_fm4_ghost(ghost), error);
}

bool load_fm4_ghost(const fs::path& path, RivalsGhostRecord& out, std::string* error) {
  std::string text;
  if (!read_all_text(path, text)) {
    if (error) *error = "failed to read .fm4ghost file";
    return false;
  }
  return parse_fm4_ghost(text, out, error);
}

bool sample_fm4_ghost(const RivalsGhostRecord& ghost, double time_s, RivalsGhostSample& out) {
  if (ghost.samples.empty() || !std::isfinite(time_s)) return false;
  if (ghost.samples.size() == 1u || time_s <= ghost.samples.front().time_s) {
    out = ghost.samples.front();
    return true;
  }
  if (time_s >= ghost.samples.back().time_s) {
    out = ghost.samples.back();
    return true;
  }
  auto it = std::lower_bound(ghost.samples.begin(), ghost.samples.end(), time_s,
                             [](const RivalsGhostSample& s, double t) { return s.time_s < t; });
  if (it == ghost.samples.begin()) {
    out = *it;
    return true;
  }
  const auto& b = *it;
  const auto& a = *(it - 1);
  const double span = b.time_s - a.time_s;
  const double alpha = (span > 1e-9) ? std::clamp((time_s - a.time_s) / span, 0.0, 1.0) : 0.0;
  out.time_s = time_s;
  out.x = a.x + (b.x - a.x) * alpha;
  out.y = a.y + (b.y - a.y) * alpha;
  out.z = a.z + (b.z - a.z) * alpha;
  out.yaw_rad = a.yaw_rad + (b.yaw_rad - a.yaw_rad) * alpha;
  out.speed_ms = a.speed_ms + (b.speed_ms - a.speed_ms) * alpha;
  out.steer_rad = a.steer_rad + (b.steer_rad - a.steer_rad) * alpha;
  return true;
}

// =============================================================================
// Fm4CareerSession Static Tables & Helpers
// =============================================================================

Fm4CareerSession::Fm4CareerSession() {
  seed_starter_garage();
  seed_default_rivals();
}

const char* Fm4CareerSession::season_name(int season) {
  const int idx = std::clamp(season, kMinSeason, kMaxSeason) - 1;
  return kSeasonNames[static_cast<size_t>(idx)];
}

const char* Fm4CareerSession::class_name(int32_t class_id) {
  const int idx = std::clamp(static_cast<int>(class_id), 0, 9);
  return kClassNames[static_cast<size_t>(idx)];
}

int Fm4CareerSession::stops_in_season(int /*season*/) {
  return kStopsPerSeason;
}

std::string Fm4CareerSession::normalize_make_key(std::string_view make) {
  return lower_ascii(trim_ascii(make));
}

std::string Fm4CareerSession::infer_make_from_car_media(std::string_view car_media) {
  const std::string low = lower_ascii(trim_ascii(car_media));
  const size_t us = low.find('_');
  const std::string prefix = (us == std::string::npos) ? low : low.substr(0, us);
  if (prefix == "por") return "Porsche";
  if (prefix == "fer") return "Ferrari";
  if (prefix == "vip" || prefix == "srt") return "SRT";
  if (prefix == "bmw") return "BMW";
  if (prefix == "aud") return "Audi";
  if (prefix == "for") return "Ford";
  if (prefix == "hon") return "Honda";
  if (prefix == "maz") return "Mazda";
  if (prefix == "nis") return "Nissan";
  if (prefix == "sub") return "Subaru";
  if (prefix == "che") return "Chevrolet";
  if (prefix == "lam") return "Lamborghini";
  if (prefix == "mcl") return "McLaren";
  if (prefix == "ast") return "Aston Martin";
  if (prefix == "peu") return "Peugeot";
  if (prefix == "acu") return "Acura";
  if (prefix == "vw") return "Volkswagen";
  return {};
}

int64_t Fm4CareerSession::affinity_xp_threshold(int level) {
  const int lv = std::clamp(level, 0, kMaxAffinityLevel);
  if (lv <= 0) return 0;
  int64_t total = 0;
  for (int k = 1; k <= lv; ++k) {
    if (k == 1) {
      total += 1000;
    } else if (k == 2) {
      total += 1500;
    } else if (k == 3) {
      total += 2500;
    } else if (k == 4) {
      total += 3500;
    } else {
      total += 3500 + static_cast<int64_t>(k - 4) * 1500;
    }
  }
  return total;
}

int Fm4CareerSession::compute_affinity_level(int64_t xp) {
  if (xp <= 0) return 0;
  int lo = 0;
  int hi = kMaxAffinityLevel;
  while (lo < hi) {
    const int mid = lo + (hi - lo + 1) / 2;
    if (affinity_xp_threshold(mid) <= xp) {
      lo = mid;
    } else {
      hi = mid - 1;
    }
  }
  return lo;
}

int64_t Fm4CareerSession::affinity_level_credit_bonus(int level) {
  const int lv = std::clamp(level, 0, kMaxAffinityLevel);
  if (lv <= 0) return 0;
  // Monotonically increasing CR bonus: Lv 1 -> 2,000 CR, Lv 4 -> 8,000 CR, Lv 50 -> 100,000 CR.
  return static_cast<int64_t>(lv) * 2000;
}

int Fm4CareerSession::upgrade_discount_for_level(int level) {
  if (level <= 0) return 0;
  if (level == 1) return 25;
  if (level == 2) return 50;
  if (level == 3) return 75;
  return 100;  // 100% free upgrade parts at Affinity Level 4..50 matching FM4
}

int64_t Fm4CareerSession::driver_xp_threshold(int level) {
  const int lv = std::clamp(level, 1, kMaxDriverLevel);
  if (lv <= 1) return 0;
  if (lv <= 50) {
    const int64_t n = static_cast<int64_t>(lv - 1);
    return 1500 * n + 500 * n * (n - 1);
  }
  // Level 50 threshold = 1500 * 49 + 500 * 49 * 48 = 1,249,500.
  constexpr int64_t kLv50Xp = 1249500;
  const int64_t m = static_cast<int64_t>(lv - 50);
  return kLv50Xp + 50000 * m + 250 * m * (m + 1);
}

int Fm4CareerSession::compute_driver_level(int64_t xp) {
  if (xp <= 0) return 1;
  int lo = 1;
  int hi = kMaxDriverLevel;
  while (lo < hi) {
    const int mid = lo + (hi - lo + 1) / 2;
    if (driver_xp_threshold(mid) <= xp) {
      lo = mid;
    } else {
      hi = mid - 1;
    }
  }
  return lo;
}

DriverLevelRewardOffer Fm4CareerSession::build_level_reward_offer(int driver_level) {
  return build_fm4_level_reward_offer(driver_level, fm4_default_fallback_prize_cars());
}

DriverLevelRewardOffer Fm4CareerSession::build_session_level_reward_offer(int driver_level) const {
  if (mounted_data_ && !mounted_data_->prize_cars.empty()) {
    return build_fm4_level_reward_offer(driver_level, mounted_data_->prize_cars);
  }
  return build_level_reward_offer(driver_level);
}

bool Fm4CareerSession::has_mounted_catalog() const {
  return mounted_data_ && mounted_data_->loaded_from_mounted_data;
}

bool Fm4CareerSession::load_from_mounted_catalog(const shift::vfs::VirtualFileSystem& vfs,
                                                 const shift::catalog::IRacingCatalog* catalog, std::string* error) {
  auto next = std::make_shared<Fm4CareerDataCatalog>();
  if (!load_fm4_career_data_from_mounted(vfs, catalog, *next, error)) return false;

  // Preserve any existing per-event Rivals progress when switching to mounted ladders.
  if (!next->rivals_events.empty()) {
    std::unordered_map<std::string, RivalsEventLadder> prev_by_id;
    for (const auto& ev : rivals_events_) prev_by_id.emplace(ev.event_id, ev);
    rivals_events_ = next->rivals_events;
    for (auto& ev : rivals_events_) {
      if (auto it = prev_by_id.find(ev.event_id); it != prev_by_id.end()) {
        ev.active_rival_index = std::min(it->second.active_rival_index, ev.rivals.size());
        ev.rivals_beaten = it->second.rivals_beaten;
        ev.has_player_best = it->second.has_player_best;
        ev.player_best_time_s = it->second.player_best_time_s;
        ev.player_best_clean = it->second.player_best_clean;
        ev.player_best_car_media = it->second.player_best_car_media;
      }
    }
  }

  // If still on untouched default starter garage, seed starter from mounted prize pool if absent.
  if (garage_.size() == 1u && garage_[0].source == "starter" && !next->prize_cars.empty()) {
    const std::string want = lower_ascii(garage_[0].media_name);
    const bool found = std::any_of(next->prize_cars.begin(), next->prize_cars.end(),
                                   [&](const Fm4PrizeCarDef& c) { return lower_ascii(c.media_name) == want; });
    if (!found) {
      const auto& sc = next->prize_cars.front();
      garage_[0] = Fm4GarageCar{sc.media_name, sc.display_name, sc.make_name, sc.year, sc.car_class, sc.pi, "starter"};
      active_car_media_ = sc.media_name;
    }
  }

  mounted_data_ = std::move(next);
  return true;
}

fs::path Fm4CareerSession::default_save_path(const fs::path& state_root) {
  return profile::profiles::resolve_title_save_paths(state_root, "fm4", false).default_save_dir / "career.fm4save";
}

// =============================================================================
// Initialization & Seeding
// =============================================================================

void Fm4CareerSession::seed_starter_garage() {
  garage_.clear();
  Fm4GarageCar starter{};
  starter.media_name = "FOR_FiestaZetecS_09";
  starter.display_name = "2009 Ford Fiesta Zetec S";
  starter.make_name = "Ford";
  starter.year = 2009;
  starter.car_class = 0;
  starter.pi = 195;
  starter.source = "starter";
  active_car_media_ = starter.media_name;
  garage_.push_back(std::move(starter));
}

void Fm4CareerSession::seed_default_rivals() {
  rivals_events_ = fm4_default_fallback_rivals();
}

// =============================================================================
// 10-Season Adaptive World Tour (FM4-25)
// =============================================================================

std::vector<Fm4WorldTourEventCard> Fm4CareerSession::build_adaptive_event_cards(
    int32_t current_car_class, std::string_view current_car_make) const {
  const int season = std::clamp(world_tour_season_, kMinSeason, kMaxSeason);
  const int stop = std::clamp(world_tour_stop_, 1, stops_in_season(season));
  const bool is_finale = (stop >= stops_in_season(season));
  const int32_t clamped_cls = std::clamp<int32_t>(current_car_class, 0, 9);
  const std::string clean_make(trim_ascii(current_car_make));
  const std::string make_disp = clean_make.empty() ? std::string("Factory") : clean_make;
  const std::string cls_str = class_name(clamped_cls);
  const std::string s_name = season_name(season);

  // Choose 3 distinct tracks from mounted catalog (or fallback when unmounted).
  const auto& active_tracks =
      (mounted_data_ && !mounted_data_->tracks.empty()) ? mounted_data_->tracks : fm4_default_fallback_tracks();
  const size_t base_track = static_cast<size_t>((season - 1) * 3 + (stop - 1) * 2) % active_tracks.size();
  const auto& trk0 = active_tracks[base_track % active_tracks.size()];
  const auto& trk1 = active_tracks[(base_track + 1u) % active_tracks.size()];
  const auto& trk2 = active_tracks[(base_track + 2u) % active_tracks.size()];

  const int64_t season_cr_base =
      8000 + static_cast<int64_t>(season - 1) * 4500 + static_cast<int64_t>(clamped_cls) * 1500;
  const int64_t season_xp_base = 1200 + static_cast<int64_t>(season - 1) * 450;
  const int64_t season_aff_base = 1100 + static_cast<int64_t>(season - 1) * 350;

  std::vector<Fm4WorldTourEventCard> cards;
  cards.reserve(3);

  auto make_id = [&](const char* kind_tag) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "wt_s%02d_e%02d_%s", season, stop, kind_tag);
    return std::string(buf);
  };

  if (!is_finale) {
    // Card 0: Manufacturer Cup tailored to current car's make.
    Fm4WorldTourEventCard c0{};
    c0.event_id = make_id("mfg");
    c0.title = make_disp + " Cup - " + trk0.display;
    c0.category = "Manufacturer Cup";
    c0.track_media = trk0.media;
    c0.track_display = trk0.display;
    c0.season = season;
    c0.stop_index = stop;
    c0.is_championship_finale = false;
    c0.target_class = clamped_cls;
    c0.required_make = make_disp;
    c0.laps = trk0.base_laps;
    c0.base_cr_payout = season_cr_base;
    c0.driver_xp_reward = season_xp_base;
    c0.affinity_xp_reward = (season_aff_base * 13) / 10;  // +30% affinity focus
    cards.push_back(std::move(c0));

    // Card 1: Class Showcase tailored to current car's class.
    Fm4WorldTourEventCard c1{};
    c1.event_id = make_id("class");
    c1.title = "Class " + cls_str + " Showcase - " + trk1.display;
    c1.category = "Class Showcase";
    c1.track_media = trk1.media;
    c1.track_display = trk1.display;
    c1.season = season;
    c1.stop_index = stop;
    c1.is_championship_finale = false;
    c1.target_class = clamped_cls;
    c1.laps = trk1.base_laps;
    c1.base_cr_payout = (season_cr_base * 11) / 10;
    c1.driver_xp_reward = (season_xp_base * 11) / 10;
    c1.affinity_xp_reward = season_aff_base;
    cards.push_back(std::move(c1));

    // Card 2: Track Championship (higher laps & CR payout).
    const int32_t champ_cls = std::clamp<int32_t>(std::max<int32_t>(clamped_cls, season - 1), 0, 9);
    Fm4WorldTourEventCard c2{};
    c2.event_id = make_id("track");
    c2.title = s_name + " Track Championship - " + trk2.display;
    c2.category = "Track Championship";
    c2.track_media = trk2.media;
    c2.track_display = trk2.display;
    c2.season = season;
    c2.stop_index = stop;
    c2.is_championship_finale = false;
    c2.target_class = champ_cls;
    c2.laps = trk2.base_laps + 1u;
    c2.base_cr_payout = (season_cr_base * 13) / 10;
    c2.driver_xp_reward = (season_xp_base * 125) / 100;
    c2.affinity_xp_reward = (season_aff_base * 115) / 100;
    cards.push_back(std::move(c2));
  } else {
    // Season Championship Finale stop (3 tailored championship options).
    const int64_t finale_cr = (season_cr_base * 18) / 10;
    const int64_t finale_xp = (season_xp_base * 16) / 10;
    const int64_t finale_aff = (season_aff_base * 16) / 10;

    Fm4WorldTourEventCard f0{};
    f0.event_id = make_id("champ_main");
    f0.title = s_name + " Championship Finale - " + trk0.display;
    f0.category = "Season Championship";
    f0.track_media = trk0.media;
    f0.track_display = trk0.display;
    f0.season = season;
    f0.stop_index = stop;
    f0.is_championship_finale = true;
    f0.target_class = clamped_cls;
    f0.laps = trk0.base_laps + 2u;
    f0.base_cr_payout = finale_cr;
    f0.driver_xp_reward = finale_xp;
    f0.affinity_xp_reward = finale_aff;
    cards.push_back(std::move(f0));

    Fm4WorldTourEventCard f1{};
    f1.event_id = make_id("champ_mfg");
    f1.title = make_disp + " " + s_name + " Finale - " + trk1.display;
    f1.category = "Season Championship";
    f1.track_media = trk1.media;
    f1.track_display = trk1.display;
    f1.season = season;
    f1.stop_index = stop;
    f1.is_championship_finale = true;
    f1.target_class = clamped_cls;
    f1.required_make = make_disp;
    f1.laps = trk1.base_laps + 2u;
    f1.base_cr_payout = (finale_cr * 105) / 100;
    f1.driver_xp_reward = finale_xp;
    f1.affinity_xp_reward = (finale_aff * 13) / 10;
    cards.push_back(std::move(f1));

    Fm4WorldTourEventCard f2{};
    f2.event_id = make_id("champ_enduro");
    f2.title = "Class " + cls_str + " " + s_name + " Endurance Finale - " + trk2.display;
    f2.category = "Season Championship";
    f2.track_media = trk2.media;
    f2.track_display = trk2.display;
    f2.season = season;
    f2.stop_index = stop;
    f2.is_championship_finale = true;
    f2.target_class = std::clamp<int32_t>(std::max<int32_t>(clamped_cls, season - 1), 0, 9);
    f2.laps = trk2.base_laps + 3u;
    f2.base_cr_payout = (finale_cr * 12) / 10;
    f2.driver_xp_reward = (finale_xp * 12) / 10;
    f2.affinity_xp_reward = (finale_aff * 115) / 100;
    cards.push_back(std::move(f2));
  }

  if (mounted_data_ && !mounted_data_->events.empty()) {
    enrich_fm4_cards_from_mounted_events(*mounted_data_, season, stop, cards);
  }
  return cards;
}

Fm4RaceResultSummary Fm4CareerSession::record_world_tour_race_result(const Fm4RaceResultInput& input) {
  Fm4RaceResultSummary out{};
  out.old_driver_level = driver_level_;
  out.old_season = world_tour_season_;
  out.old_stop = world_tour_stop_;

  const int total_racers = std::max(1, input.total_racers);
  const int pos = std::clamp(input.finish_position, 1, total_racers);
  out.medal_awarded = medal_for_position(pos);

  // Record Event List medal without downgrading an existing higher medal.
  if (!input.event_id.empty() && out.medal_awarded != Fm4EventMedal::kNone) {
    auto& slot = event_medals_[input.event_id];
    if (static_cast<uint8_t>(out.medal_awarded) > static_cast<uint8_t>(slot)) {
      slot = out.medal_awarded;
    }
  }

  // Payout calculation.
  const double cr_mult = position_cr_multiplier(pos);
  out.base_cr =
      std::max<int64_t>(0, static_cast<int64_t>(std::llround(static_cast<double>(input.base_cr_payout) * cr_mult)));
  const int diff_pct = std::clamp(input.difficulty_bonus_pct, 0, 150);
  out.difficulty_bonus_cr = (out.base_cr * static_cast<int64_t>(diff_pct)) / 100;
  out.clean_bonus_cr = (input.clean_lap && out.base_cr > 0) ? std::max<int64_t>(500, (out.base_cr * 10) / 100) : 0;

  // Driver XP & level-ups (1..999).
  const double xp_mult = position_xp_multiplier(pos) * (input.clean_lap ? 1.10 : 1.0);
  out.driver_xp_earned =
      std::max<int64_t>(0, static_cast<int64_t>(std::llround(static_cast<double>(input.base_driver_xp) * xp_mult)));
  out.new_level_offers = add_driver_xp(out.driver_xp_earned);
  out.new_driver_level = driver_level_;

  // Manufacturer Affinity XP & per-level CR bonuses.
  const std::string make_key = normalize_make_key(input.car_make);
  if (!make_key.empty()) {
    if (const auto* prev = manufacturer_affinity(make_key)) {
      out.old_affinity_level = prev->level;
    }
    out.affinity_xp_earned =
        std::max<int64_t>(0, static_cast<int64_t>(std::llround(static_cast<double>(input.base_affinity_xp) * xp_mult)));
    int64_t aff_bonus = 0;
    out.new_affinity_level = add_manufacturer_affinity_xp(input.car_make, out.affinity_xp_earned, &aff_bonus);
    out.affinity_level_bonus_cr = aff_bonus;
    out.new_upgrade_discount_pct = upgrade_discount_percent(make_key);
  }

  // Apply race credits (note: affinity_level_bonus_cr was already added inside add_manufacturer_affinity_xp).
  const int64_t race_cr = out.base_cr + out.difficulty_bonus_cr + out.clean_bonus_cr;
  credits_ += race_cr;
  total_winnings_ += race_cr;
  out.total_cr_earned = race_cr + out.affinity_level_bonus_cr;

  // Advance World Tour stop & season progression (1..10).
  if (input.advance_world_tour) {
    ++world_tour_races_completed_;
    const int stops = stops_in_season(world_tour_season_);
    if (world_tour_stop_ < stops) {
      ++world_tour_stop_;
    } else if (world_tour_season_ < kMaxSeason) {
      ++world_tour_season_;
      world_tour_stop_ = 1;
      out.season_advanced = true;
    } else {
      world_tour_completed_ = true;
    }
  }

  out.new_season = world_tour_season_;
  out.new_stop = world_tour_stop_;
  out.world_tour_completed = world_tour_completed_;
  return out;
}

Fm4RaceResultSummary Fm4CareerSession::record_world_tour_race_result(const Fm4WorldTourEventCard& card,
                                                                     int finish_position, std::string_view car_make,
                                                                     int difficulty_bonus_pct, bool clean_lap) {
  Fm4RaceResultInput in{};
  in.event_id = card.event_id;
  in.finish_position = finish_position;
  in.total_racers = 12;
  in.car_make = car_make.empty() ? card.required_make : std::string(car_make);
  in.base_cr_payout = card.base_cr_payout;
  in.base_driver_xp = card.driver_xp_reward;
  in.base_affinity_xp = card.affinity_xp_reward;
  in.difficulty_bonus_pct = difficulty_bonus_pct;
  in.clean_lap = clean_lap;
  in.advance_world_tour = true;
  return record_world_tour_race_result(in);
}

// =============================================================================
// Manufacturer Affinity (1..50) & Upgrade Discounts (FM4-26)
// =============================================================================

int Fm4CareerSession::add_manufacturer_affinity_xp(std::string_view make, int64_t xp_delta, int64_t* out_bonus_cr) {
  if (out_bonus_cr) *out_bonus_cr = 0;
  const std::string key = normalize_make_key(make);
  if (key.empty()) return 0;

  auto& st = affinities_[key];
  if (st.make_key.empty()) {
    st.make_key = key;
    st.display_name = trim_ascii(make);
  }
  if (xp_delta <= 0) return st.level;

  const int old_lvl = st.level;
  st.xp += xp_delta;
  const int new_lvl = compute_affinity_level(st.xp);
  st.level = std::max(old_lvl, new_lvl);

  int64_t bonus_cr = 0;
  for (int lv = old_lvl + 1; lv <= st.level; ++lv) {
    bonus_cr += affinity_level_credit_bonus(lv);
  }
  if (bonus_cr > 0) {
    st.total_bonus_cr_earned += bonus_cr;
    credits_ += bonus_cr;
    total_winnings_ += bonus_cr;
  }
  if (out_bonus_cr) *out_bonus_cr = bonus_cr;
  return st.level;
}

int Fm4CareerSession::upgrade_discount_percent(std::string_view make) const {
  const auto* st = manufacturer_affinity(make);
  return upgrade_discount_for_level(st ? st->level : 0);
}

int64_t Fm4CareerSession::discounted_upgrade_price(std::string_view make, int64_t base_price_cr) const {
  if (base_price_cr <= 0) return 0;
  const int disc = std::clamp(upgrade_discount_percent(make), 0, 100);
  if (disc >= 100) return 0;
  return (base_price_cr * static_cast<int64_t>(100 - disc)) / 100;
}

const ManufacturerAffinityState* Fm4CareerSession::manufacturer_affinity(std::string_view make) const {
  const std::string key = normalize_make_key(make);
  if (key.empty()) return nullptr;
  auto it = affinities_.find(key);
  return (it != affinities_.end()) ? &it->second : nullptr;
}

// =============================================================================
// Driver Level (1..999) & Multi-Choice Gift Car Rewards (FM4-26)
// =============================================================================

std::vector<DriverLevelRewardOffer> Fm4CareerSession::add_driver_xp(int64_t xp_delta) {
  std::vector<DriverLevelRewardOffer> created;
  if (xp_delta <= 0) return created;

  const int64_t max_xp = driver_xp_threshold(kMaxDriverLevel);
  driver_xp_ = std::min(max_xp, driver_xp_ + xp_delta);
  const int computed_lvl = compute_driver_level(driver_xp_);
  driver_level_ = std::max(driver_level_, computed_lvl);

  if (driver_level_ > last_rewarded_level_) {
    created.reserve(static_cast<size_t>(driver_level_ - last_rewarded_level_));
    for (int lv = last_rewarded_level_ + 1; lv <= driver_level_; ++lv) {
      DriverLevelRewardOffer offer = build_session_level_reward_offer(lv);
      level_offers_.push_back(offer);
      created.push_back(std::move(offer));
    }
    last_rewarded_level_ = driver_level_;
  }
  return created;
}

bool Fm4CareerSession::claim_level_reward_car(size_t choice_index, int offer_level, std::string* error) {
  DriverLevelRewardOffer* target = nullptr;
  for (auto& offer : level_offers_) {
    if (offer.claimed) continue;
    if (offer_level == 0 || offer.driver_level == offer_level) {
      target = &offer;
      break;
    }
  }
  if (!target) {
    if (error) *error = "no unclaimed driver level reward offer found";
    return false;
  }
  if (choice_index >= target->choices.size()) {
    if (error) *error = "gift car choice index out of range";
    return false;
  }

  const auto& chosen = target->choices[choice_index];
  (void)add_garage_car(make_garage_car_from_choice(chosen, "level_gift"));
  target->claimed = true;
  target->chosen_index = static_cast<int>(choice_index);
  target->claimed_car_media = chosen.media_name;
  return true;
}

std::vector<const DriverLevelRewardOffer*> Fm4CareerSession::pending_level_offers() const {
  std::vector<const DriverLevelRewardOffer*> out;
  for (const auto& offer : level_offers_) {
    if (!offer.claimed) out.push_back(&offer);
  }
  return out;
}

// =============================================================================
// Rivals Mode (FM4-27)
// =============================================================================

void Fm4CareerSession::register_rivals_event(RivalsEventLadder ladder) {
  if (ladder.event_id.empty()) return;
  if (auto* existing = find_rivals_event_mut(ladder.event_id)) {
    *existing = std::move(ladder);
    return;
  }
  rivals_events_.push_back(std::move(ladder));
}

const RivalsEventLadder* Fm4CareerSession::find_rivals_event(std::string_view event_id) const {
  for (const auto& ev : rivals_events_) {
    if (ev.event_id == event_id) return &ev;
  }
  return nullptr;
}

RivalsEventLadder* Fm4CareerSession::find_rivals_event_mut(std::string_view event_id) {
  for (auto& ev : rivals_events_) {
    if (ev.event_id == event_id) return &ev;
  }
  return nullptr;
}

const RivalsLeaderboardEntry* Fm4CareerSession::active_rival(std::string_view event_id) const {
  const auto* ev = find_rivals_event(event_id);
  if (!ev || ev->active_rival_index >= ev->rivals.size()) return nullptr;
  return &ev->rivals[ev->active_rival_index];
}

RivalsLapResult Fm4CareerSession::submit_rivals_lap(std::string_view event_id, double lap_time_s, bool clean_lap,
                                                    std::string_view car_media, std::string_view car_make,
                                                    const RivalsGhostRecord* ghost) {
  RivalsLapResult res{};
  auto* ev = find_rivals_event_mut(event_id);
  if (!ev || !std::isfinite(lap_time_s) || lap_time_s <= 0.0) {
    return res;
  }

  res.accepted = true;

  // Update player's personal best (clean always beats dirty).
  if (!ev->has_player_best || rivals_lap_beats(lap_time_s, clean_lap, ev->player_best_time_s, ev->player_best_clean)) {
    ev->has_player_best = true;
    ev->player_best_time_s = lap_time_s;
    ev->player_best_clean = clean_lap;
    ev->player_best_car_media = std::string(car_media);
    res.new_personal_best = true;
    if (ghost && ghost->valid()) {
      rivals_ghosts_[ev->event_id] = *ghost;
    }
  }

  // Evaluate against the currently active rival on the ladder.
  if (ev->active_rival_index < ev->rivals.size()) {
    const auto& rival = ev->rivals[ev->active_rival_index];
    if (rivals_lap_beats(lap_time_s, clean_lap, rival.lap_time_s, rival.clean_lap)) {
      res.beat_rival = true;
      res.beaten_rival_tag = rival.driver_tag;
      res.bounty_cr_earned = rival.bounty_cr;
      res.affinity_xp_earned = rival.bounty_affinity_xp;
      res.driver_xp_earned = std::max<int64_t>(600, rival.bounty_cr / 8);

      credits_ += res.bounty_cr_earned;
      total_winnings_ += res.bounty_cr_earned;
      (void)add_driver_xp(res.driver_xp_earned);

      const std::string resolved_make = car_make.empty() ? infer_make_from_car_media(car_media) : std::string(car_make);
      if (!resolved_make.empty() && res.affinity_xp_earned > 0) {
        (void)add_manufacturer_affinity_xp(resolved_make, res.affinity_xp_earned);
      }

      ++ev->rivals_beaten;
      ++total_rivals_beaten_;
      ++ev->active_rival_index;

      if (ev->active_rival_index < ev->rivals.size()) {
        res.promoted_next_rival = true;
        res.next_rival_tag = ev->rivals[ev->active_rival_index].driver_tag;
        res.next_rival_time_s = ev->rivals[ev->active_rival_index].lap_time_s;
      } else {
        res.ladder_cleared = true;
      }
    }
  }

  return res;
}

const RivalsGhostRecord* Fm4CareerSession::best_rivals_ghost(std::string_view event_id) const {
  auto it = rivals_ghosts_.find(std::string(event_id));
  return (it != rivals_ghosts_.end()) ? &it->second : nullptr;
}

void Fm4CareerSession::set_rivals_ghost(std::string_view event_id, RivalsGhostRecord ghost) {
  if (event_id.empty() || !ghost.valid()) return;
  rivals_ghosts_[std::string(event_id)] = std::move(ghost);
}

std::string Fm4CareerSession::rivals_summary_text() const {
  char buf[96];
  std::snprintf(buf, sizeof(buf), "RIVALS BEATEN: %d (%zu EVENTS)", total_rivals_beaten_, rivals_events_.size());
  return buf;
}

// =============================================================================
// FM3 -> FM4 Profile Loyalty Importer (FM4-26, FM4-29)
// =============================================================================

bool Fm4CareerSession::import_fm3_loyalty(const fs::path& fm3_save_path, Fm4LoyaltyImportResult& out,
                                          std::string* error) {
  out = Fm4LoyaltyImportResult{};

  // Strictly idempotent: importing twice never duplicates CR or gift cars.
  if (loyalty_imported_) {
    out.ok = true;
    out.already_imported = true;
    out.fm3_driver_level = loyalty_fm3_level_;
    out.bonus_cr_awarded = 0;
    return true;
  }

  std::error_code ec;
  fs::path resolved = fm3_save_path;
  if (fs::is_directory(resolved, ec)) {
    if (fs::is_regular_file(resolved / "career.fm3save", ec)) {
      resolved = resolved / "career.fm3save";
    } else if (fs::is_regular_file(resolved / "fm3_career.txt", ec)) {
      resolved = resolved / "fm3_career.txt";
    }
  }

  if (!fs::is_regular_file(resolved, ec)) {
    if (error) *error = "FM3 save file not found";
    return false;
  }

  std::string text;
  if (!read_all_text(resolved, text) || text.empty()) {
    if (error) *error = "failed to read FM3 save file";
    return false;
  }

  bool parsed_any_field = false;
  bool is_fm3_career_header = false;
  int fm3_level = 0;
  int64_t fm3_credits = 0;

  std::istringstream is(text);
  is.imbue(std::locale::classic());
  std::string line;
  bool first_line = true;
  while (std::getline(is, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const std::string trimmed(trim_ascii(line));
    if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') continue;

    if (first_line) {
      first_line = false;
      std::istringstream hdr(trimmed);
      hdr.imbue(std::locale::classic());
      std::string magic;
      int ver = 0;
      if ((hdr >> magic >> ver) && magic == "shift-fm3-career" && ver >= 1) {
        is_fm3_career_header = true;
        parsed_any_field = true;
        continue;
      }
    }

    // Format 1: `key=value` (e.g. `career.fm3save`).
    const size_t eq = trimmed.find('=');
    if (eq != std::string::npos) {
      const std::string k = lower_ascii(trim_ascii(trimmed.substr(0, eq)));
      const std::string v(trim_ascii(trimmed.substr(eq + 1)));
      int64_t num = 0;
      if ((k == "driver_level" || k == "level" || k == "driverlevel") && parse_i64_strict(v, num)) {
        fm3_level = static_cast<int>(std::clamp<int64_t>(num, 0, 50));
        parsed_any_field = true;
      } else if ((k == "credits" || k == "cr") && parse_i64_strict(v, num)) {
        fm3_credits = std::max<int64_t>(0, num);
        parsed_any_field = true;
      } else if (k == "driver_xp" || k == "xp" || k == "total_winnings" || k == "version" || k == "game") {
        parsed_any_field = true;
      }
      continue;
    }

    // Format 2: `fm3_career.txt` space-separated records (`driver <level> <xp> ...`, `credits <cr> <win>`).
    std::istringstream ls(trimmed);
    ls.imbue(std::locale::classic());
    std::string key;
    if (!(ls >> key)) continue;
    const std::string kl = lower_ascii(key);
    if (kl == "driver") {
      int lv = 0;
      if (ls >> lv) {
        fm3_level = std::clamp(lv, 0, 50);
        parsed_any_field = true;
      }
    } else if (kl == "credits") {
      int64_t cr = 0;
      if (ls >> cr) {
        fm3_credits = std::max<int64_t>(0, cr);
        parsed_any_field = true;
      }
    } else if (kl == "driver_level" || kl == "level") {
      int lv = 0;
      if (ls >> lv) {
        fm3_level = std::clamp(lv, 0, 50);
        parsed_any_field = true;
      }
    }
  }

  if (!parsed_any_field && !is_fm3_career_header) {
    if (error) *error = "unrecognized FM3 save file format";
    return false;
  }

  const int clamped_lvl = std::clamp(fm3_level, 1, 50);
  const int64_t bonus_cr = std::max<int64_t>(25000, static_cast<int64_t>(clamped_lvl) * 10000);

  // Milestone FM3 Loyalty Gift Cars scaled by FM3 Driver Level.
  struct LoyaltyMilestone {
    int min_level;
    Fm4GarageCar car;
  };
  const std::array<LoyaltyMilestone, 5> milestones = {{
      {1, {"SUB_ImprezaWRXSTI_08", "2008 Subaru Impreza WRX STI", "Subaru", 2008, 3, 412, "fm3_loyalty"}},
      {5, {"VW_GolfR_10", "2010 Volkswagen Golf R", "Volkswagen", 2010, 3, 418, "fm3_loyalty"}},
      {10, {"BMW_M3E92_08", "2008 BMW M3", "BMW", 2008, 5, 535, "fm3_loyalty"}},
      {25, {"FER_458Italia_10", "2010 Ferrari 458 Italia", "Ferrari", 2010, 6, 623, "fm3_loyalty"}},
      {50, {"PEU_908_09", "2009 Peugeot #9 Team Total 908", "Peugeot", 2009, 9, 965, "fm3_loyalty"}},
  }};

  std::vector<Fm4GarageCar> awarded;
  for (const auto& m : milestones) {
    if (clamped_lvl >= m.min_level) {
      if (add_garage_car(m.car)) {
        awarded.push_back(m.car);
      }
    }
  }

  credits_ += bonus_cr;
  total_winnings_ += bonus_cr;
  loyalty_imported_ = true;
  loyalty_fm3_level_ = clamped_lvl;
  loyalty_bonus_cr_ = bonus_cr;

  out.ok = true;
  out.already_imported = false;
  out.fm3_driver_level = clamped_lvl;
  out.fm3_credits_read = fm3_credits;
  out.bonus_cr_awarded = bonus_cr;
  out.gift_cars_awarded = std::move(awarded);
  return true;
}

// =============================================================================
// Garage & Event Medals
// =============================================================================

bool Fm4CareerSession::add_garage_car(Fm4GarageCar car) {
  if (car.media_name.empty()) return false;
  if (owns_car(car.media_name)) return false;
  if (active_car_media_.empty()) active_car_media_ = car.media_name;
  garage_.push_back(std::move(car));
  return true;
}

bool Fm4CareerSession::owns_car(std::string_view media_name) const {
  const std::string want = lower_ascii(media_name);
  for (const auto& c : garage_) {
    if (lower_ascii(c.media_name) == want) return true;
  }
  return false;
}

Fm4EventMedal Fm4CareerSession::event_medal(std::string_view event_id) const {
  auto it = event_medals_.find(std::string(event_id));
  return (it != event_medals_.end()) ? it->second : Fm4EventMedal::kNone;
}

// =============================================================================
// Atomic Save/Load Persistence (`career.fm4save`) (FM4-29)
// =============================================================================

std::string Fm4CareerSession::serialize_to_text() const {
  std::ostringstream os;
  os.imbue(std::locale::classic());
  os << std::fixed << std::setprecision(6);
  os << "shift-fm4-career " << kSaveVersion << "\n";
  os << "credits " << credits_ << " " << total_winnings_ << "\n";
  os << "driver " << driver_level_ << " " << driver_xp_ << " " << last_rewarded_level_ << "\n";
  os << "world_tour " << world_tour_season_ << " " << world_tour_stop_ << " " << world_tour_races_completed_ << " "
     << (world_tour_completed_ ? 1 : 0) << "\n";
  os << "loyalty " << (loyalty_imported_ ? 1 : 0) << " " << loyalty_fm3_level_ << " " << loyalty_bonus_cr_ << "\n";
  os << "rivals_total " << total_rivals_beaten_ << "\n";
  os << "active_car " << encode_token(active_car_media_) << "\n";

  for (const auto& c : garage_) {
    os << "garage_car " << encode_token(c.media_name) << " " << c.year << " " << c.car_class << " " << c.pi << " "
       << encode_token(c.source) << " " << encode_token(c.make_name) << " " << encode_token(c.display_name) << "\n";
  }

  // Deterministic sorted output for maps.
  std::vector<std::pair<std::string, Fm4EventMedal>> medals(event_medals_.begin(), event_medals_.end());
  std::sort(medals.begin(), medals.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  for (const auto& [eid, med] : medals) {
    os << "event_medal " << encode_token(eid) << " " << static_cast<int>(med) << "\n";
  }

  std::vector<ManufacturerAffinityState> affs;
  affs.reserve(affinities_.size());
  for (const auto& [_, st] : affinities_) affs.push_back(st);
  std::sort(affs.begin(), affs.end(), [](const auto& a, const auto& b) { return a.make_key < b.make_key; });
  for (const auto& st : affs) {
    os << "affinity " << encode_token(st.make_key) << " " << st.level << " " << st.xp << " " << st.total_bonus_cr_earned
       << " " << encode_token(st.display_name) << "\n";
  }

  for (const auto& off : level_offers_) {
    os << "level_offer " << off.driver_level << " " << (off.claimed ? 1 : 0) << " " << off.chosen_index << " "
       << encode_token(off.claimed_car_media) << "\n";
  }

  for (const auto& ev : rivals_events_) {
    os << "rivals_progress " << encode_token(ev.event_id) << " " << ev.active_rival_index << " " << ev.rivals_beaten
       << " " << (ev.has_player_best ? 1 : 0) << " " << ev.player_best_time_s << " " << (ev.player_best_clean ? 1 : 0)
       << " " << encode_token(ev.player_best_car_media) << "\n";
  }

  return os.str();
}

bool Fm4CareerSession::parse_from_text(std::string_view text, std::string* error) {
  std::istringstream is{std::string(text)};
  is.imbue(std::locale::classic());

  std::string line;
  if (!std::getline(is, line)) {
    if (error) *error = "empty career.fm4save";
    return false;
  }
  if (!line.empty() && line.back() == '\r') line.pop_back();
  {
    std::istringstream hdr(line);
    hdr.imbue(std::locale::classic());
    std::string magic;
    int ver = 0;
    if (!(hdr >> magic >> ver) || magic != "shift-fm4-career") {
      if (error) *error = "invalid career.fm4save header";
      return false;
    }
    if (ver < 1 || ver > kSaveVersion) {
      if (error) *error = "unsupported career.fm4save version " + std::to_string(ver);
      return false;
    }
  }

  Fm4CareerSession next;
  next.mounted_data_ = mounted_data_;
  if (mounted_data_ && !mounted_data_->rivals_events.empty()) {
    next.rivals_events_ = mounted_data_->rivals_events;
  }
  next.garage_.clear();
  next.active_car_media_.clear();
  next.event_medals_.clear();
  next.affinities_.clear();
  next.level_offers_.clear();

  while (std::getline(is, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    std::istringstream ls(line);
    ls.imbue(std::locale::classic());
    std::string key;
    if (!(ls >> key)) continue;

    if (key == "credits") {
      ls >> next.credits_ >> next.total_winnings_;
    } else if (key == "driver") {
      ls >> next.driver_level_ >> next.driver_xp_ >> next.last_rewarded_level_;
      next.driver_level_ = std::clamp(next.driver_level_, 1, kMaxDriverLevel);
      next.last_rewarded_level_ = std::clamp(next.last_rewarded_level_, 1, kMaxDriverLevel);
    } else if (key == "world_tour") {
      int done = 0;
      if (ls >> next.world_tour_season_ >> next.world_tour_stop_ >> next.world_tour_races_completed_ >> done) {
        next.world_tour_season_ = std::clamp(next.world_tour_season_, kMinSeason, kMaxSeason);
        next.world_tour_stop_ = std::clamp(next.world_tour_stop_, 1, stops_in_season(next.world_tour_season_));
        next.world_tour_completed_ = (done != 0);
      }
    } else if (key == "loyalty") {
      int imp = 0;
      if (ls >> imp >> next.loyalty_fm3_level_ >> next.loyalty_bonus_cr_) {
        next.loyalty_imported_ = (imp != 0);
      }
    } else if (key == "rivals_total") {
      ls >> next.total_rivals_beaten_;
    } else if (key == "active_car") {
      std::string tok;
      if (ls >> tok) next.active_car_media_ = decode_token(tok);
    } else if (key == "garage_car") {
      std::string media_t, src_t, make_t, disp_t;
      Fm4GarageCar c{};
      if (ls >> media_t >> c.year >> c.car_class >> c.pi >> src_t >> make_t >> disp_t) {
        c.media_name = decode_token(media_t);
        c.source = decode_token(src_t);
        c.make_name = decode_token(make_t);
        c.display_name = decode_token(disp_t);
        if (!c.media_name.empty()) next.garage_.push_back(std::move(c));
      }
    } else if (key == "event_medal") {
      std::string eid_t;
      int med_i = 0;
      if (ls >> eid_t >> med_i) {
        next.event_medals_[decode_token(eid_t)] = static_cast<Fm4EventMedal>(std::clamp(med_i, 0, 3));
      }
    } else if (key == "affinity") {
      std::string key_t, disp_t;
      ManufacturerAffinityState st{};
      if (ls >> key_t >> st.level >> st.xp >> st.total_bonus_cr_earned >> disp_t) {
        st.make_key = normalize_make_key(decode_token(key_t));
        st.display_name = decode_token(disp_t);
        st.level = std::clamp(st.level, 0, kMaxAffinityLevel);
        if (!st.make_key.empty()) next.affinities_[st.make_key] = std::move(st);
      }
    } else if (key == "level_offer") {
      int lv = 2;
      int claimed_i = 0;
      int chosen = -1;
      std::string car_t;
      if (ls >> lv >> claimed_i >> chosen >> car_t) {
        DriverLevelRewardOffer off = next.build_session_level_reward_offer(lv);
        off.claimed = (claimed_i != 0);
        off.chosen_index = chosen;
        off.claimed_car_media = decode_token(car_t);
        next.level_offers_.push_back(std::move(off));
      }
    } else if (key == "rivals_progress") {
      std::string eid_t, car_t;
      size_t active_idx = 0;
      int beaten = 0;
      int has_best_i = 0;
      double best_t = 0.0;
      int best_clean_i = 0;
      if (ls >> eid_t >> active_idx >> beaten >> has_best_i >> best_t >> best_clean_i >> car_t) {
        const std::string eid = decode_token(eid_t);
        if (auto* ev = next.find_rivals_event_mut(eid)) {
          ev->active_rival_index = std::min(active_idx, ev->rivals.size());
          ev->rivals_beaten = std::max(0, beaten);
          ev->has_player_best = (has_best_i != 0);
          ev->player_best_time_s = best_t;
          ev->player_best_clean = (best_clean_i != 0);
          ev->player_best_car_media = decode_token(car_t);
        }
      }
    }
  }

  if (next.garage_.empty()) {
    next.seed_starter_garage();
  } else if (next.active_car_media_.empty()) {
    next.active_car_media_ = next.garage_.front().media_name;
  }

  *this = std::move(next);
  return true;
}

bool Fm4CareerSession::save(const fs::path& save_path, std::string* error) const {
  return drive::atomic_write_file(save_path, serialize_to_text(), error);
}

bool Fm4CareerSession::load(const fs::path& save_path, std::string* error) {
  std::error_code ec;
  if (!fs::exists(save_path, ec)) {
    if (error) error->clear();
    return false;
  }
  std::string text;
  if (!read_all_text(save_path, text)) {
    if (error) *error = "failed to read career.fm4save";
    return false;
  }
  return parse_from_text(text, error);
}

}  // namespace shift::games::fm4
