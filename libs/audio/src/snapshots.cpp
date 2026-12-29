#include "audio/snapshots.h"
#include "audio/fm4_audio_contract.h"
#include "audio/vfs_audio_bridge.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>
#include <system_error>

#include "audio/xml.h"
#include "cars/mods.h"
#include "cars/sources.h"
#include "fh1data/archive.h"

namespace audio {
namespace {

constexpr const char* kCategoryNames[kCategories] = {
    "FocusCar",         "OppCar",         "Transmission",  "SuperCharger",
    "Turbo",            "EngineDamage",   "Backfire",      "Suspension",
    "CarWind",          "Tire",           "Collision",     "AmbientStatic",
    "AmbientDynamic",   "GameMusic",      "HomespaceAmbientDynamic", "HomespaceMusic",
    "MenuMusic",        "GameUI",         "VO",            "SatNav",
    "DJModifier",       "RallyCoDriver",
};

constexpr const char* kGroupNames[kSnapshotGroups] = {
    "Gameplay", "Location", "Speed", "Impact", "SpeedZones",
    "VO",       "Reverb",   "Radio", "SatNav", "RallyCoDriver",
};

std::string read_text_file(const std::filesystem::path& p) {
  return io_read_text(p);
}

std::string normalize_rel_path(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    if (c == '\\') c = '/';
    else c = char(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

std::string read_tu4_audio_xml(const std::filesystem::path& game_root, const std::filesystem::path& state_root,
                               std::string_view rel_under_media) {
  if (state_root.empty() || rel_under_media.empty()) return {};
  std::error_code ec;
  const std::string want = normalize_rel_path(rel_under_media);
  const std::string want_media = "media/" + want;
  const std::filesystem::path loose_candidates[] = {
      state_root / "title-update-v4" / "media" / rel_under_media,
      state_root / "title-update-v4" / rel_under_media,
  };
  for (const auto& p : loose_candidates) {
    if (std::filesystem::exists(p, ec)) {
      std::string txt = read_text_file(p);
      if (!txt.empty()) return txt;
    }
  }
  std::filesystem::path v4_zip;
  cars::Install inst;
  if (!game_root.empty() && cars::discover_install(game_root, state_root, {}, inst, nullptr) &&
      !inst.v4_media_zip.empty()) {
    v4_zip = inst.v4_media_zip;
  } else {
    const auto direct = state_root / "title-update-v4" / "media.zip";
    if (std::filesystem::exists(direct, ec)) v4_zip = direct;
  }
  if (v4_zip.empty() || !std::filesystem::exists(v4_zip, ec)) return {};
  if (auto z = fh1::Archive::open(v4_zip, nullptr)) {
    for (const auto& m : z->members()) {
      const std::string nm = normalize_rel_path(m.name);
      if (nm == want || nm == want_media) {
        const auto rr = z->read(m.name);
        if (rr.ok() && !rr.data.empty()) {
          return std::string(reinterpret_cast<const char*>(rr.data.data()), rr.data.size());
        }
      }
    }
  }
  return {};
}

float slew(float cur, float target, float max_step) {
  if (target > cur) return std::min(target, cur + max_step);
  return std::max(target, cur - max_step);
}

bool parse_bool_attr(const XmlNode& n, std::string_view attr, bool fallback) {
  if (!n.has(attr)) return fallback;
  const std::string v = n.attr(attr);
  if (iequals(v, "true") || v == "1") return true;
  if (iequals(v, "false") || v == "0") return false;
  return n.number(attr, fallback ? 1.0 : 0.0) != 0.0;
}

}  // namespace

const char* category_name(Category c) {
  return kCategoryNames[std::clamp(int(c), 0, kCategories - 1)];
}

bool category_from_name(std::string_view name, Category& out) {
  for (int i = 0; i < kCategories; ++i) {
    if (iequals(name, kCategoryNames[i])) {
      out = Category(i);
      return true;
    }
  }
  return false;
}

Bus category_to_bus(Category c) {
  switch (c) {
    case Category::kFocusCar: return Bus::kEngine;
    case Category::kTransmission: return Bus::kTransmission;
    case Category::kSuperCharger: return Bus::kSupercharger;
    case Category::kTurbo: return Bus::kTurbo;
    case Category::kEngineDamage: return Bus::kEngineDamage;
    case Category::kBackfire: return Bus::kBackfire;
    case Category::kSuspension: return Bus::kSuspension;
    case Category::kOppCar: return Bus::kOtherCars;
    case Category::kTire: return Bus::kTyres;
    case Category::kCarWind: return Bus::kWind;
    case Category::kCollision: return Bus::kCollision;
    case Category::kAmbientStatic:
    case Category::kAmbientDynamic: return Bus::kAmbience;
    case Category::kHomespaceAmbientDynamic: return Bus::kHomespaceAmbience;
    case Category::kGameMusic: return Bus::kMusic;
    case Category::kHomespaceMusic: return Bus::kHomespaceMusic;
    case Category::kMenuMusic: return Bus::kMenuMusic;
    case Category::kGameUI: return Bus::kUi;
    case Category::kVO:
    case Category::kDJModifier: return Bus::kVo;
    case Category::kSatNav: return Bus::kSatNav;
    case Category::kRallyCoDriver: return Bus::kRallyCoDriver;
  }
  return Bus::kAmbience;
}

const char* snapshot_group_name(SnapshotGroup g) {
  return kGroupNames[std::clamp(int(g), 0, kSnapshotGroups - 1)];
}

bool snapshot_group_from_name(std::string_view name, SnapshotGroup& out) {
  for (int i = 0; i < kSnapshotGroups; ++i) {
    if (iequals(name, kGroupNames[i])) {
      out = SnapshotGroup(i);
      return true;
    }
  }
  return false;
}

// ------------------------------------------------------------ SnapshotMatrix

SnapshotMatrix::SnapshotMatrix() { active_idx_.fill(-1); }

bool SnapshotMatrix::is_transient_gameplay(std::string_view name) {
  return iequals(name, "Paused") || iequals(name, "PausedMultiplayer") || iequals(name, "Loading") ||
         iequals(name, "Rewind") || iequals(name, "UIExterior") || iequals(name, "UIInterior") ||
         iequals(name, "PreEvent") || iequals(name, "Video") || iequals(name, "FadeOut") ||
         iequals(name, "FadeOutQuick") || iequals(name, "FadeOutWristbandReward") ||
         iequals(name, "Barnfind") || iequals(name, "OpeningCutscene") ||
         iequals(name, "OpeningCutsceneIntroCar");
}

bool SnapshotMatrix::parse(std::string_view xml, std::string* error) {
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  defs_.clear();
  dynamics_ = DynamicsData{};
  category_count_ = 21;
  for (auto& row : cells_)
    for (auto& c : row) c = Cell{};
  active_idx_.fill(-1);
  saved_gameplay_idx_ = -1;
  radio_rally_mode_ = false;
  has_rally_codriver_group_ = false;
  codriver_playing_ = false;
  radio_rally_gain_ = 1.0f;
  radio_rally_start_ = 1.0f;
  radio_rally_target_ = 1.0f;
  radio_rally_elapsed_ = 0.0f;
  radio_rally_duration_ = 0.0f;
  reset_dynamics();

  bool saw_rally = false;
  for (const auto& child : root.children) {
    if (consume_snapshot_dynamics_node(child, dynamics_)) continue;
    SnapshotGroup g{};
    if (!resolve_snapshot_node_group(child, dynamics_, g)) continue;
    if (g == SnapshotGroup::kRallyCoDriver) has_rally_codriver_group_ = true;
    MixSnapshotDef def;
    def.name = child.name;
    def.group = g;
    for (const auto& cat_node : child.children) {
      Category c{};
      if (!category_from_name(cat_node.name, c)) continue;
      if (c == Category::kRallyCoDriver) saw_rally = true;
      SnapshotEntry& e = def.categories[size_t(c)];
      e.active = cat_node.number("active", 0.0) != 0.0;
      e.dest_volume = float(cat_node.number("destvolume", 1.0));
      e.fade_time = float(std::max(0.0, cat_node.number("fadetime", 0.0)));
      e.return_time = float(std::max(0.0, cat_node.number("returntime", 0.0)));
      e.return_fade_time = float(std::max(0.0, cat_node.number("returnfadetime", 0.0)));
    }
    defs_.push_back(std::move(def));
  }
  category_count_ = saw_rally ? 22 : 21;
  if (defs_.empty()) {
    if (error) *error = "AudioMixerSnapshots.xml has no snapshots";
    return false;
  }
  // Initialize default group states on startup (SPEC-AUDIO-EVENTS Part 3).
  auto init_snap = [&](std::string_view name) {
    const int idx = find(name);
    if (idx < 0) return;
    const MixSnapshotDef& d = defs_[size_t(idx)];
    const size_t gi = size_t(d.group);
    active_idx_[gi] = idx;
    if (d.group == SnapshotGroup::kGameplay && !is_transient_gameplay(d.name)) saved_gameplay_idx_ = idx;
    for (size_t c = 0; c < kCategories; ++c) {
      if (!d.categories[c].active) continue;
      cells_[gi][c] = Cell{};
      cells_[gi][c].current = d.categories[c].dest_volume;
      cells_[gi][c].target = d.categories[c].dest_volume;
      cells_[gi][c].start = d.categories[c].dest_volume;
    }
  };
  init_snap("FreeRoam");
  init_snap("LowSpeed");
  init_snap("AverageSpeedExit");
  init_snap("VONotPlaying");
  init_snap("NotInTunnel");
  init_snap("RadioNormal");
  init_snap("SatNavNotPlaying");
  init_snap("RallyCoDriverNotPlaying");
  return true;
}

bool SnapshotMatrix::load(const std::filesystem::path& game_root, std::string* error,
                          const std::filesystem::path& state_root) {
  // Prefer v4 title-update media.zip when present (adds the 22nd RallyCoDriver category),
  // unless an explicit mod override exists for the base XML path.
  const auto base_rel = game_root / "media" / "audio" / "AudioMixerSnapshots.xml";
  const auto resolved = cars::mods::resolve(base_rel);
  const bool mod_overridden = (resolved != base_rel);
  if (!mod_overridden && !state_root.empty()) {
    cars::Install inst;
    if (cars::discover_install(game_root, state_root, {}, inst, nullptr) && !inst.v4_media_zip.empty()) {
      if (auto z = fh1::Archive::open(inst.v4_media_zip, nullptr)) {
        const auto rr = z->read("audio/AudioMixerSnapshots.xml");
        if (rr.ok() && !rr.data.empty()) {
          std::string_view sv(reinterpret_cast<const char*>(rr.data.data()), rr.data.size());
          if (parse(sv, error)) return true;
        }
      }
    }
  }
  const std::string text = read_text_file(resolved);
  if (text.empty()) {
    if (error) *error = "cannot read " + resolved.string();
    return false;
  }
  return parse(text, error);
}

int SnapshotMatrix::find(std::string_view name) const {
  for (size_t i = 0; i < defs_.size(); ++i)
    if (iequals(defs_[i].name, name)) return int(i);
  return -1;
}

std::string_view SnapshotMatrix::active_name(SnapshotGroup g) const {
  const int idx = active_idx_[size_t(g)];
  if (idx < 0 || size_t(idx) >= defs_.size()) return {};
  return defs_[size_t(idx)].name;
}

bool SnapshotMatrix::activate(std::string_view name) {
  if (auth_mix_active()) return false;
  const std::string_view gameplay = active_name(SnapshotGroup::kGameplay);
  const std::string_view vo = active_name(SnapshotGroup::kVO);
  const std::string_view radio = active_name(SnapshotGroup::kRadio);
  // Override rule 1: VOPlaying while Gameplay is UIExterior or Paused -> VOPlayingOnUIExterior.
  if (iequals(name, "VOPlaying") && (iequals(gameplay, "UIExterior") || iequals(gameplay, "Paused"))) {
    name = "VOPlayingOnUIExterior";
  }
  // Override rule 2: SatNavPlaying ignored while Radio is RadioDJSpeaking or RadioFestivalUpdate.
  if (iequals(name, "SatNavPlaying") &&
      (iequals(radio, "RadioDJSpeaking") || iequals(radio, "RadioFestivalUpdate"))) {
    return false;
  }
  // Override rule 3: while Barnfind is active, ordinary VOPlaying/VONotPlaying are blocked;
  // while VOPlayingInstant is active, ordinary VOPlaying is blocked, but VONotPlaying
  // is allowed so VOPlayingInstant clears cleanly instead of deadlocking (AUD-14).
  if (iequals(gameplay, "Barnfind") && (iequals(name, "VOPlaying") || iequals(name, "VONotPlaying"))) {
    return false;
  }
  if (iequals(vo, "VOPlayingInstant") && iequals(name, "VOPlaying")) {
    return false;
  }
  // Guard RadioRally: returning to RadioNormal during Rally stages restores RadioRally
  // instead of stomping it (AUD-14).
  if (iequals(name, "RadioNormal") && radio_rally_mode_ && find("RadioRally") >= 0) {
    name = "RadioRally";
  }

  const int idx = find(name);
  if (idx < 0) return false;
  apply_def(idx);
  return true;
}

void SnapshotMatrix::apply_def(int idx) {
  const MixSnapshotDef& d = defs_[size_t(idx)];
  const size_t gi = size_t(d.group);
  const int prev_idx = active_idx_[gi];
  const MixSnapshotDef* prev = (prev_idx >= 0 && size_t(prev_idx) < defs_.size()) ? &defs_[size_t(prev_idx)] : nullptr;

  if (d.group == SnapshotGroup::kGameplay && !is_transient_gameplay(d.name)) saved_gameplay_idx_ = idx;
  active_idx_[gi] = idx;

  for (size_t c = 0; c < kCategories; ++c) {
    const SnapshotEntry& e = d.categories[c];
    if (!e.active) continue;  // active = 0 leaves cell (g, c) untouched
    Cell& cell = cells_[gi][c];
    float fade = e.fade_time;
    if (fade <= 0.0f && prev && prev_idx != idx && prev->categories[c].return_fade_time > 0.0f) {
      fade = prev->categories[c].return_fade_time;
    }
    cell.hold_time = e.return_time;
    cell.return_fade = e.return_fade_time;
    if (fade <= 0.0f) {
      cell.current = e.dest_volume;
      cell.start = e.dest_volume;
      cell.target = e.dest_volume;
      cell.elapsed = 0.0f;
      cell.duration = 0.0f;
      cell.phase = e.return_time > 0.0f ? Phase::kHold : Phase::kIdle;
    } else {
      cell.start = cell.current;
      cell.target = e.dest_volume;
      cell.elapsed = 0.0f;
      cell.duration = fade;
      cell.phase = Phase::kFadeIn;
    }
  }
}

void SnapshotMatrix::restore_gameplay() {
  if (saved_gameplay_idx_ >= 0 && size_t(saved_gameplay_idx_) < defs_.size()) apply_def(saved_gameplay_idx_);
}

void SnapshotMatrix::set_radio_rally_mode(bool on, float fade_s) {
  radio_rally_mode_ = on;
  // When v4 SnapshotGroup::kRallyCoDriver is loaded, let retail RaceRally (0.75)
  // x RallyCoDriverPlaying (0.60) handle GameMusic ducking instead of crushing it
  // with a hardcoded 0.30x multiplier.
  const float target = (on && !has_rally_codriver_group_) ? 0.30f : 1.0f;
  // Also activate any Rally radio snapshot defined in v4 AudioMixerSnapshots.xml.
  if (on) {
    if (find("RadioRally") >= 0) activate("RadioRally");
  } else if (iequals(active_name(SnapshotGroup::kRadio), "RadioRally")) {
    activate("RadioNormal");
  }
  radio_rally_start_ = radio_rally_gain_;
  radio_rally_target_ = target;
  radio_rally_elapsed_ = 0.0f;
  radio_rally_duration_ = std::max(0.0f, fade_s);
  if (radio_rally_duration_ <= 1e-5f) {
    radio_rally_gain_ = target;
  }
}

void SnapshotMatrix::set_codriver_playing(bool playing) {
  if (playing == codriver_playing_) return;
  codriver_playing_ = playing;
  if (playing ? activate("RallyCoDriverPlaying") : activate("RallyCoDriverNotPlaying")) {
    return;
  }
  // Synthesize gentle retail-equivalent ducking (0.75 car/ambience, 0.60 music)
  // when v4 RallyCoDriverPlaying / RallyCoDriverNotPlaying were not present in XML.
  const size_t gi = size_t(SnapshotGroup::kRallyCoDriver);
  const float fade = playing ? 0.15f : 0.25f;
  auto set_cell = [&](Category c, float target) {
    Cell& cell = cells_[gi][size_t(c)];
    cell.start = cell.current;
    cell.target = target;
    cell.elapsed = 0.0f;
    cell.duration = fade;
    cell.hold_time = 0.0f;
    cell.return_fade = 0.0f;
    cell.phase = Phase::kFadeIn;
  };
  constexpr Category kCarCats[] = {
      Category::kFocusCar,      Category::kOppCar,      Category::kTransmission, Category::kSuperCharger,
      Category::kTurbo,         Category::kEngineDamage, Category::kBackfire,    Category::kSuspension,
      Category::kCarWind,       Category::kTire,        Category::kCollision,    Category::kAmbientStatic,
      Category::kAmbientDynamic,
  };
  for (Category c : kCarCats) set_cell(c, playing ? 0.75f : 1.0f);
  set_cell(Category::kGameMusic, playing ? 0.60f : 1.0f);
  set_cell(Category::kHomespaceMusic, playing ? 0.60f : 1.0f);
  set_cell(Category::kMenuMusic, playing ? 0.60f : 1.0f);
}

void SnapshotMatrix::reset_dynamics() {
  have_prev_speed_ = false;
  prev_speed_mph_ = 0.0f;
  crash_dt_accum_ = 0.0;
  crash_latched_ = false;
  crash_saw_slow_ = false;
  crash_calm_accum_ = 0.0;
  in_top_speed_ = false;
}

void SnapshotMatrix::update_dynamics(double dt, float focus_speed_mph, float car_top_speed_mph) {
  if (auth_mix_active()) return;
  if (car_top_speed_mph <= 1.0f) car_top_speed_mph = 140.0f;
  // CrashData trigger & latch evaluated on a 30 Hz (~33.3 ms) window (SPEC-AUDIO-EVENTS):
  // - When prev_mph > threshold (50 mph) and prev_mph - curr_mph > drop (10 mph),
  //   fire Impact/Crash and set crash_latched_ = true (latch is not tested in
  //   the trigger guard, so consecutive > 10 mph drops above 50 mph re-trigger).
  // - When crash_latched_ is set and curr_mph > 5.0 mph, clear latch to false.
  if (!have_prev_speed_) {
    prev_speed_mph_ = focus_speed_mph;
    have_prev_speed_ = true;
    crash_dt_accum_ = 0.0;
  } else if (dt > 0.0) {
    crash_dt_accum_ += dt;
    constexpr double kCrashWindowS = (1.0 / 30.0) - 0.001;
    if (crash_dt_accum_ >= kCrashWindowS) {
      const float speed_drop = prev_speed_mph_ - focus_speed_mph;
      if (crash_latched_ && focus_speed_mph > 5.0f) {
        crash_latched_ = false;
        crash_saw_slow_ = false;
        crash_calm_accum_ = 0.0;
      }
      if (prev_speed_mph_ > dynamics_.crash_threshold_mph && speed_drop > dynamics_.crash_drop_mph) {
        activate("Crash");
        crash_latched_ = true;
        crash_saw_slow_ = (focus_speed_mph <= 5.0f);
        crash_calm_accum_ = 0.0;
      }
      prev_speed_mph_ = focus_speed_mph;
      crash_dt_accum_ = 0.0;
    }
  }

  // TopSpeedData trigger.
  const bool want_top = focus_speed_mph > dynamics_.top_speed_threshold * car_top_speed_mph;
  if (want_top != in_top_speed_) {
    in_top_speed_ = want_top;
    activate(want_top ? "TopSpeed" : "LowSpeed");
  }
}

void SnapshotMatrix::advance(double dt) {
  if (dt <= 0.0) return;
  const float step = float(dt);
  for (auto& row : cells_) {
    for (Cell& cell : row) {
      float rem = step;
      while (rem > 0.0f && cell.phase != Phase::kIdle) {
        if (cell.phase == Phase::kFadeIn) {
          const float left = std::max(0.0f, cell.duration - cell.elapsed);
          const float take = std::min(rem, left);
          cell.elapsed += take;
          rem -= take;
          const float t = cell.duration > 0.0f ? std::clamp(cell.elapsed / cell.duration, 0.0f, 1.0f) : 1.0f;
          cell.current = cell.start + (cell.target - cell.start) * t;
          if (cell.elapsed >= cell.duration - 1e-6f) {
            cell.current = cell.target;
            cell.elapsed = 0.0f;
            cell.phase = cell.hold_time > 0.0f ? Phase::kHold : Phase::kIdle;
          }
        } else if (cell.phase == Phase::kHold) {
          const float left = std::max(0.0f, cell.hold_time - cell.elapsed);
          const float take = std::min(rem, left);
          cell.elapsed += take;
          rem -= take;
          if (cell.elapsed >= cell.hold_time - 1e-6f) {
            cell.elapsed = 0.0f;
            if (cell.return_fade > 0.0f) {
              cell.start = cell.current;
              cell.target = 1.0f;
              cell.duration = cell.return_fade;
              cell.phase = Phase::kReturnFade;
            } else {
              cell.current = 1.0f;
              cell.phase = Phase::kIdle;
            }
          }
        } else if (cell.phase == Phase::kReturnFade) {
          const float left = std::max(0.0f, cell.duration - cell.elapsed);
          const float take = std::min(rem, left);
          cell.elapsed += take;
          rem -= take;
          const float t = cell.duration > 0.0f ? std::clamp(cell.elapsed / cell.duration, 0.0f, 1.0f) : 1.0f;
          cell.current = cell.start + (cell.target - cell.start) * t;
          if (cell.elapsed >= cell.duration - 1e-6f) {
            cell.current = 1.0f;
            cell.phase = Phase::kIdle;
          }
        }
      }
    }
  }
  if (radio_rally_duration_ > 0.0f && radio_rally_elapsed_ < radio_rally_duration_) {
    radio_rally_elapsed_ = std::min(radio_rally_duration_, radio_rally_elapsed_ + step);
    const float t = std::clamp(radio_rally_elapsed_ / radio_rally_duration_, 0.0f, 1.0f);
    radio_rally_gain_ = radio_rally_start_ + (radio_rally_target_ - radio_rally_start_) * t;
    if (radio_rally_elapsed_ >= radio_rally_duration_ - 1e-6f) {
      radio_rally_gain_ = radio_rally_target_;
      radio_rally_duration_ = 0.0f;
    }
  }
}

float SnapshotMatrix::gain(Category c) const {
  const size_t ci = size_t(std::clamp(int(c), 0, kCategories - 1));
  if (auth_mix_active()) return auth_category_gain(ci);
  float prod = 1.0f;
  for (size_t g = 0; g < kSnapshotGroups; ++g) prod *= cells_[g][ci].current;
  if (c == Category::kGameMusic) prod *= radio_rally_gain_;
  return std::clamp(prod, 0.0f, 1.0f);
}
float SnapshotMatrix::gain_excluding_group(Category c, SnapshotGroup skip) const {
  const size_t ci = size_t(std::clamp(int(c), 0, kCategories - 1));
  if (auth_mix_active()) return auth_category_gain(ci);
  const size_t sg = size_t(skip);
  float prod = 1.0f;
  for (size_t g = 0; g < kSnapshotGroups; ++g) {
    if (g != sg) prod *= cells_[g][ci].current;
  }
  if (c == Category::kGameMusic) prod *= radio_rally_gain_;
  return std::clamp(prod, 0.0f, 1.0f);
}

float SnapshotMatrix::bus_gain(Bus b) const {
  switch (b) {
    case Bus::kEngine: return gain(Category::kFocusCar);
    case Bus::kOtherCars: return gain(Category::kOppCar);
    case Bus::kTyres: return gain(Category::kTire);
    case Bus::kWind: return gain(Category::kCarWind);
    case Bus::kAmbience: return std::min(gain(Category::kAmbientStatic), gain(Category::kAmbientDynamic));
    case Bus::kMusic: return gain(Category::kGameMusic);
    case Bus::kUi: return gain(Category::kGameUI);
    case Bus::kVo: return gain(Category::kVO);
    case Bus::kTransmission: return gain(Category::kTransmission);
    case Bus::kSupercharger: return gain(Category::kSuperCharger);
    case Bus::kTurbo: return gain(Category::kTurbo);
    case Bus::kEngineDamage: return gain(Category::kEngineDamage);
    case Bus::kBackfire: return gain(Category::kBackfire);
    case Bus::kSuspension: return gain(Category::kSuspension);
    case Bus::kCollision: return gain(Category::kCollision);
    case Bus::kSatNav: return gain(Category::kSatNav);
    case Bus::kRallyCoDriver: return gain(Category::kRallyCoDriver);
    case Bus::kHomespaceMusic: return gain(Category::kHomespaceMusic);
    case Bus::kMenuMusic: return gain(Category::kMenuMusic);
    case Bus::kHomespaceAmbience: return gain(Category::kHomespaceAmbientDynamic);
  }
  return 1.0f;
}

// ------------------------------------------------------------ GlobalDspConfig

bool GlobalDspConfig::parse(std::string_view xml, std::string* error) {
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  if (const XmlNode* r = root.child("RewindDSPConfig")) {
    rewind.bypass = parse_bool_attr(*r, "Bypass", true);
    rewind.gain = float(r->number("Gain", 1.0));
    rewind.bandwidth = float(r->number("Bandwidth", 1.0));
    rewind.center = float(r->number("Center", 1000.0));
  }
  if (const XmlNode* c =
          root.child("ThreeTwoOneDSPConfig") ? root.child("ThreeTwoOneDSPConfig") : root.child("321DSPConfig")) {
    countdown.bypass = parse_bool_attr(*c, "Bypass", true);
    countdown.gain = float(c->number("Gain", 1.0));
    countdown.bandwidth = float(c->number("Bandwidth", 1.0));
    countdown.center = float(c->number("Center", 1000.0));
    countdown_start_s = float(c->number("FilterStartTime", 6.5));
    countdown_end_s = float(c->number("FilterEndTime", 9.5));
  }
  if (const XmlNode* k = root.child("CockpitDSPConfig")) {
    for (int i = 0; i < 4; ++i) {
      const std::string sfx = i == 0 ? std::string{} : std::to_string(i);
      cockpit[size_t(i)].bypass = parse_bool_attr(*k, "Bypass" + sfx, true);
      cockpit[size_t(i)].gain = float(k->number("Gain" + sfx, 1.0));
      cockpit[size_t(i)].bandwidth = float(k->number("Bandwidth" + sfx, 1.0));
      cockpit[size_t(i)].center = float(k->number("Center" + sfx, 1000.0));
    }
  }
  return true;
}

bool GlobalDspConfig::load(const std::filesystem::path& game_root, std::string* error,
                           const std::filesystem::path& state_root) {
  const auto base_path = game_root / "media" / "audio" / "GlobalDSPConfig.xml";
  const auto path = cars::mods::resolve(base_path);
  const bool mod_overridden = (path != base_path);
  const std::string text = read_text_file(path);
  bool ok = !text.empty() && parse(text, error);
  if (!mod_overridden && !state_root.empty()) {
    const std::string tu4 = read_tu4_audio_xml(game_root, state_root, "audio/GlobalDSPConfig.xml");
    if (!tu4.empty()) ok = parse(tu4, ok ? nullptr : error) || ok;
  }
  if (!ok && error && error->empty()) *error = "cannot read " + path.string();
  return ok;
}

// ------------------------------------------------------------------ CarBusEq

void CarBusEq::prepare(int rate) {
  rate_ = std::max(8000, rate);
  z1_[0] = z1_[1] = z2_[0] = z2_[1] = 0.0f;
  update_coeffs();
}

void CarBusEq::set_target(const GlobalDspBand& band) {
  bypass_ = band.bypass;
  if (band.bypass) {
    // Confirmed SPEC-ENGINE-SOUND: bypassed car-bus filter slews to neutral
    // (Cutoff = 22000 Hz at 44000 Hz/s, Q/bw = 5.0 at 10 /s, Gain = 1.0 at 6 /s).
    target_center_ = std::clamp(22000.0f, 20.0f, 0.45f * float(rate_));
    target_bw_ = 5.0f;
    target_gain_ = 1.0f;
    return;
  }
  target_center_ = std::clamp(band.center, 20.0f, 0.45f * float(rate_));
  target_bw_ = std::clamp(band.bandwidth, 0.1f, 6.0f);
  target_gain_ = std::clamp(band.gain, 0.05f, 3.0f);
}

void CarBusEq::update_coeffs() {
  const double fc = std::clamp(double(center_), 20.0, 0.45 * double(rate_));
  const double bw = std::clamp(double(bandwidth_), 0.1, 6.0);
  // FMOD Ex ParamEQ takes linear Gain directly as RBJ A (peak = gain^2:
  // -20.9 dB at Gain=0.30, -40.0 dB at Gain=0.10), matching FocusPEQ.
  const double A = std::clamp(double(gain_), 0.05, 3.0);
  const double w0 = 2.0 * 3.14159265358979323846 * fc / double(rate_);
  const double sin_w0 = std::sin(w0);
  const double cos_w0 = std::cos(w0);
  const double alpha =
      sin_w0 > 1e-6 ? sin_w0 * std::sinh((0.6931471805599453 * 0.5) * bw * (w0 / sin_w0)) : 1e-6;
  const double a0 = 1.0 + alpha / A;
  b0_ = float((1.0 + alpha * A) / a0);
  b1_ = float((-2.0 * cos_w0) / a0);
  b2_ = float((1.0 - alpha * A) / a0);
  a1_ = float((-2.0 * cos_w0) / a0);
  a2_ = float((1.0 - alpha / A) / a0);
}

void CarBusEq::process(float* stereo, int frames) {
  if (frames <= 0) return;
  const float dt = float(frames) / float(rate_);
  const bool moving = std::fabs(center_ - target_center_) > 1e-2f || std::fabs(bandwidth_ - target_bw_) > 1e-4f ||
                      std::fabs(gain_ - target_gain_) > 1e-4f;
  if (moving) {
    center_ = slew(center_, target_center_, 44000.0f * dt);
    bandwidth_ = slew(bandwidth_, target_bw_, 10.0f * dt);
    gain_ = slew(gain_, target_gain_, 6.0f * dt);
    update_coeffs();
  }
  if (bypass_ && std::fabs(gain_ - 1.0f) < 1e-4f) return;
  for (int i = 0; i < frames; ++i) {
    for (int c = 0; c < 2; ++c) {
      const float x = stereo[2 * i + c];
      const float y = b0_ * x + z1_[c];
      z1_[c] = b1_ * x - a1_ * y + z2_[c];
      z2_[c] = b2_ * x - a2_ * y;
      stereo[2 * i + c] = y;
    }
  }
}

// ----------------------------------------------------------- MasterDspConfig

float MasterDspConfig::backfire_reverb_wet_send_linear() const {
  if (backfire_reverb_wet_send_mb <= -6500.0f) return 0.0f;
  return std::clamp(std::pow(10.0f, backfire_reverb_wet_send_mb / 2000.0f), 0.0f, 2.0f);
}

bool MasterDspConfig::parse(std::string_view xml, std::string* error) {
  XmlNode root;
  if (!parse_xml(xml, root, error)) return false;
  compressor_bypass = parse_bool_attr(root, "compressorBypass", compressor_bypass);
  compressor_bypass_tv = parse_bool_attr(root, "compressorBypassTV", compressor_bypass_tv);
  const bool has_sat = root.has("saturatorBypass") || root.has("saturatorLevel") || root.has("saturatorSaturation");
  saturator_bypass = has_sat ? parse_bool_attr(root, "saturatorBypass", saturator_bypass) : true;
  const std::pair<const char*, float*> kFields[] = {{"compressorLevel", &compressor_level},
                                                    {"compressorThreshold", &compressor_threshold},
                                                    {"compressorAttack", &compressor_attack},
                                                    {"compressorRelease", &compressor_release},
                                                    {"compressorRatio", &compressor_ratio},
                                                    {"compressorGainMakeup", &compressor_gain_makeup},
                                                    {"compressorLevelTV", &compressor_level_tv},
                                                    {"compressorThresholdTV", &compressor_threshold_tv},
                                                    {"compressorAttackTV", &compressor_attack_tv},
                                                    {"compressorReleaseTV", &compressor_release_tv},
                                                    {"compressorRatioTV", &compressor_ratio_tv},
                                                    {"compressorGainMakeupTV", &compressor_gain_makeup_tv},
                                                    {"saturatorLevel", &saturator_level},
                                                    {"saturatorSaturation", &saturator_saturation},
                                                    {"saturatorGain", &saturator_gain},
                                                    {"backfireReverbWetSendOverride", &backfire_reverb_wet_send_mb},
                                                    {"customRolloffVolumePercentage1", &rolloff_vol_pct1},
                                                    {"customRolloffVolumePercentage2", &rolloff_vol_pct2},
                                                    {"customRolloffVolumePercentage3", &rolloff_vol_pct3}};
  for (const auto& [k, p] : kFields) *p = float(root.number(k, *p));
  if (root.has("maxExhaustR")) max_exhaust_r = int(std::lround(root.number("maxExhaustR", double(max_exhaust_r))));
  if (root.has("maxTire")) max_tire = std::clamp(int(std::lround(root.number("maxTire", double(max_tire)))), 1, 4);
  auto cl = [&](const char* k, float v) { return std::clamp(float(root.number(k, v)), 0.05f, 4.0f); };
  listener_rolloff_scalar_focus = cl("listenerRolloffScalarFocusCar", listener_rolloff_scalar_focus);
  listener_rolloff_scalar_non_focus = cl("listenerRolloffScalarNonFocusCar", listener_rolloff_scalar_non_focus);
  return true;
}

bool MasterDspConfig::load(const std::filesystem::path& game_root, std::string* error,
                           const std::filesystem::path& state_root) {
  const auto base_path = game_root / "media" / "audio" / "AudioEngineConfig.xml";
  const auto path = cars::mods::resolve(base_path);
  const std::string text = read_text_file(path);
  bool ok = !text.empty() && parse(text, error);
  if (path == base_path && !state_root.empty()) {
    if (const std::string tu4 = read_tu4_audio_xml(game_root, state_root, "audio/AudioEngineConfig.xml"); !tu4.empty())
      ok = parse(tu4, ok ? nullptr : error) || ok;
  }
  if (!ok && error && error->empty()) *error = "cannot read " + path.string();
  return ok;
}
// ------------------------------------------------------------ MasterRmsStage
float master_saturate(float x, float level, float saturation, float gain) {
  const float t = 1.0f - saturation, a = std::fabs(x) * level;
  return (x < 0.0f ? -1.0f : 1.0f) * gain * ((a <= t) ? a : a / (1.0f + a - t));
}

void MasterRmsStage::prepare(int rate) {
  rate_ = std::max(8000, rate), rms_ring_.fill(0.0f);
  rms_pos_ = rms_accum_samples_ = rms_accum_frames_ = 0;
  rms_accum_sq_ = 0.0, prev_gain_ = target_gain_ = 1.0f, peak_ = 0.0f, beat_ = {};
}

void MasterRmsStage::set_config(const MasterDspConfig& cfg) { cfg_ = cfg; }

void MasterRmsStage::set_playback_system(PlaybackSystem mode) { playback_system_ = mode; }

float MasterRmsStage::gain_reduction_db() const {
  const float g = std::clamp(target_gain_, 1e-5f, 1.0f);
  return -20.0f * std::log10(g);
}

void MasterRmsStage::process(float* io, int frames, int channels, const float* lfe_mono) {
  if (frames <= 0 || channels <= 0) return;
  peak_ = 0.0f;
  int offset = 0;
  while (offset < frames) {
    // Feed uniform 256-sample sub-blocks into the 12-block RMS ring (AUD-28).
    const int rem_in_block = std::max(1, kBlockSize - rms_accum_frames_);
    const int n = std::min(frames - offset, rem_in_block);
    process_block(io + size_t(offset) * size_t(channels), n, channels, lfe_mono ? (lfe_mono + offset) : nullptr);
    offset += n;
  }
}

void MasterRmsStage::process_block(float* io, int n, int channels, const float* lfe_mono) {
  bool comp_bypass = full_range_ || playback_system_ == PlaybackSystem::kFullDynamicRange;
  float level = cfg_.compressor_level;
  float threshold = cfg_.compressor_threshold;
  float attack = cfg_.compressor_attack;
  float release = cfg_.compressor_release;
  float ratio = cfg_.compressor_ratio;
  float makeup = cfg_.compressor_gain_makeup;

  switch (playback_system_) {
    case PlaybackSystem::kTv:
      comp_bypass = comp_bypass || cfg_.compressor_bypass_tv;
      level = cfg_.compressor_level_tv;
      threshold = cfg_.compressor_threshold_tv;
      attack = cfg_.compressor_attack_tv;
      release = cfg_.compressor_release_tv;
      ratio = cfg_.compressor_ratio_tv;
      makeup = cfg_.compressor_gain_makeup_tv;
      break;
    case PlaybackSystem::kHeadphones:
      comp_bypass = comp_bypass || cfg_.compressor_bypass;
      threshold = cfg_.compressor_threshold * 1.45f;
      ratio = std::clamp(cfg_.compressor_ratio * 1.85f, 0.25f, 0.78f);
      release = cfg_.compressor_release * 0.80f;
      break;
    case PlaybackSystem::kCarAudio:
      comp_bypass = comp_bypass || cfg_.compressor_bypass_tv;
      level = cfg_.compressor_level_tv;
      threshold = cfg_.compressor_threshold_tv * 0.85f;
      attack = cfg_.compressor_attack_tv * 0.85f;
      release = cfg_.compressor_release_tv;
      ratio = std::clamp(std::min(cfg_.compressor_ratio, cfg_.compressor_ratio_tv * 1.25f), 0.10f, 0.30f);
      makeup = cfg_.compressor_gain_makeup_tv * 1.06f;
      break;
    case PlaybackSystem::kFullDynamicRange:
      comp_bypass = true;
      break;
    case PlaybackSystem::kHomeTheater:
    default:
      comp_bypass = comp_bypass || cfg_.compressor_bypass;
      break;
  }
  threshold = std::max(1e-5f, threshold);
  attack = std::max(1e-4f, attack);
  release = std::max(1e-4f, release);
  ratio = std::clamp(ratio, 0.0f, 1.0f);
  if (channels == 2 && !comp_bypass) stabilize_stereo_downmix(io, n);

  double sum_sq = 0.0;
  int count = 0;
  const float g0 = comp_bypass ? 1.0f : prev_gain_;
  const float g1 = comp_bypass ? 1.0f : target_gain_;
  const float inv_block = 1.0f / float(kBlockSize);

  for (int i = 0; i < n; ++i) {
    const float t = std::clamp(float(rms_accum_frames_ + i) * inv_block, 0.0f, 1.0f);
    const float g = g0 + (g1 - g0) * t;
    const float lfe = (lfe_mono && channels == 2) ? (lfe_mono[i] * 0.70710678f) : 0.0f;
    for (int c = 0; c < channels; ++c) {
      float& x = io[size_t(i) * size_t(channels) + size_t(c)];
      const bool is_lfe = (channels == 6 && c == 3);
      if (!is_lfe) {
        const float scaled = x * level;
        sum_sq += double(scaled) * double(scaled);
        ++count;
        if (!comp_bypass) x = x * g * level * makeup;
        x += lfe;
      }
      if (!cfg_.saturator_bypass) {
        x = master_saturate(x, cfg_.saturator_level, cfg_.saturator_saturation, cfg_.saturator_gain);
      } else {
        x = soft_limit(x);
      }
      peak_ = std::max(peak_, std::fabs(x));
    }
  }

  rms_accum_sq_ += sum_sq;
  rms_accum_samples_ += count;
  rms_accum_frames_ += n;

  // Update 12-block sliding RMS window and smoothed gain target on exact 256-sample boundaries.
  if (rms_accum_frames_ >= kBlockSize) {
    const float block_msq = rms_accum_samples_ > 0 ? float(rms_accum_sq_ / double(rms_accum_samples_)) : 0.0f;
    rms_ring_[size_t(rms_pos_)] = block_msq;
    rms_pos_ = (rms_pos_ + 1) % kRmsBlocks;
    double mean_sq = 0.0;
    for (float v : rms_ring_) mean_sq += double(v);
    const float rms = float(std::sqrt(mean_sq / double(kRmsBlocks))) * (channels == 2 ? 0.63245553f : 1.0f);
    const float desired =
        (!comp_bypass && rms > threshold) ? (threshold + (rms - threshold) * ratio) / rms : 1.0f;
    const float tc = desired < target_gain_ ? attack : release;
    const float alpha = float(std::exp(-double(kBlockSize) / (double(rate_) * double(tc))));
    prev_gain_ = target_gain_;
    target_gain_ = alpha * target_gain_ + (1.0f - alpha) * desired;
    rms_accum_sq_ = 0.0;
    rms_accum_samples_ = 0;
    rms_accum_frames_ = 0;
  }
}

}  // namespace audio
