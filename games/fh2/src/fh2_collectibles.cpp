#include "games/fh2/fh2_collectibles.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "freeroam/board_smash.h"
#include "shift/core/string_utils.h"

namespace shift::games::fh2 {
namespace {

using shift::core::lower_ascii;

double dist_xz(double ax, double az, double bx, double bz) {
  return std::hypot(bx - ax, bz - az);
}

using shift::core::iends_with_ascii;

bool advance_restoration(Fh2BarnRuntime& barn, double required_m, double moved_m) {
  if (moved_m > 0.0) barn.state = Fh2BarnState::kRestoring;
  barn.restore_progress_m = std::min(required_m, barn.restore_progress_m + moved_m);
  if (barn.restore_progress_m < required_m) return false;
  barn.state = Fh2BarnState::kReady;
  return true;
}

}  // namespace

const char* to_string(Fh2BarnState state) {
  switch (state) {
    case Fh2BarnState::kNotSpawned:
      return "NotSpawned";
    case Fh2BarnState::kPending:
      return "Pending";
    case Fh2BarnState::kRumour:
      return "Rumour";
    case Fh2BarnState::kFound:
      return "Found";
    case Fh2BarnState::kRestoring:
      return "Restoring";
    case Fh2BarnState::kReady:
      return "Ready";
    case Fh2BarnState::kCollected:
      return "Collected";
  }
  return "NotSpawned";
}

void Fh2CollectiblesSystem::init(const Fh2Catalog& catalog, const traffic::NavMap* nav) {
  boards_ = catalog.bonus_boards;
  const auto& tiers = catalog.economy.flyer_credit_tiers;
  if (tiers[0] > 0 || tiers[1] > 0 || tiers[2] > 0) {
    for (auto& b : boards_) {
      if (b.kind != Fh2BonusBoardKind::kXp || b.credit_value > 0) continue;
      const std::string low = lower_ascii(b.key);
      if (low.rfind("discount_board_credits_c_", 0) == 0)
        b.credit_value = tiers[2];
      else if (low.rfind("discount_board_credits_b_", 0) == 0)
        b.credit_value = tiers[1];
      else
        b.credit_value = tiers[0];
    }
  }
  fast_travel_base_cost_ =
      catalog.economy.fast_travel_cost > 0 ? catalog.economy.fast_travel_cost : kDefaultFastTravelBaseCost;
  fast_travel_discount_pct_per_board_ = catalog.economy.flyer_fast_travel_discount_pct;
  board_smashed_.assign(boards_.size(), 0u);
  barns_ = catalog.barn_finds;
  barn_runtime_.clear();
  barn_runtime_.reserve(barns_.size());
  for (const auto& b : barns_) {
    barn_runtime_.push_back(Fh2BarnRuntime{b.id, Fh2BarnState::kNotSpawned, 0.0, 0.0});
  }
  total_distance_m_ = 0.0;
  barn_min_speed_mps_ = catalog.barn_find_tuning.min_speed_before_spawn_mps > 0.0
                            ? catalog.barn_find_tuning.min_speed_before_spawn_mps
                            : 8.9408;

  speed_data_ = catalog.speed_activities;
  speed_tracker_ = std::make_unique<freeroam::SpeedActivityTracker>(speed_data_);

  road_discovery_.reset();
  if (nav && !nav->nodes.empty()) {
    (void)road_discovery_.build(*nav);
  }
}

Fh2CollectiblesStepResult Fh2CollectiblesSystem::step(double dt, double time_s, double prev_x, double prev_z,
                                                      const std::array<double, 3>& pos, double speed_mps,
                                                      double distance_delta_m, bool off_road, double heading_rad,
                                                      bool has_heading) {
  Fh2CollectiblesStepResult res{};
  const double moved = std::isfinite(distance_delta_m) ? std::max(0.0, distance_delta_m) : 0.0;
  total_distance_m_ = std::min(total_distance_m_ + moved, std::numeric_limits<double>::max());

  // 1. Bonus Boards swept-OBB physical smash detection (shared FH1-derived freeroam::test_board_obb_hit).
  if (std::fabs(speed_mps) > freeroam::kDefaultBoardBreakSpeedMps) {
    double fx = 0.0;
    double fz = 1.0;
    if (has_heading) {
      fx = std::sin(heading_rad);
      fz = std::cos(heading_rad);
    } else if (const double ml = std::hypot(pos[0] - prev_x, pos[2] - prev_z); ml > 1e-4) {
      fx = (pos[0] - prev_x) / ml;
      fz = (pos[2] - prev_z) / ml;
    }
    const freeroam::SweptCarFootprint fp{pos[0], pos[1], pos[2], fx, fz, 0.95, 2.25, speed_mps, moved};
    for (size_t i = 0; i < boards_.size(); ++i) {
      if (board_smashed_[i]) continue;
      const auto& b = boards_[i];
      const freeroam::BoardHitBox box =
          freeroam::make_board_hitbox_from_yaw(b.position[0], b.position[1], b.position[2], b.yaw_rad);
      if (freeroam::test_board_obb_hit(fp, box, freeroam::kDefaultBoardBreakSpeedMps)) {
        int xp = 0;
        int64_t cr = 0;
        if (smash_board(b.id, &xp, &cr)) {
          res.boards_smashed.push_back(b.id);
          res.xp_awarded += xp;
          res.credits_awarded += cr;
        }
      }
    }
  }

  // 2. Barn Finds state machine progression.
  for (size_t i = 0; i < barns_.size() && i < barn_runtime_.size(); ++i) {
    const auto& def = barns_[i];
    auto& rt = barn_runtime_[i];
    if (rt.state == Fh2BarnState::kNotSpawned && total_distance_m_ >= def.unlock_distance_m && moved > 0.0) {
      rt.state = Fh2BarnState::kPending;
      res.barns_pending.push_back(def.id);
    } else if (rt.state == Fh2BarnState::kPending && moved > 0.0 && std::fabs(speed_mps) >= barn_min_speed_mps_) {
      rt.state = Fh2BarnState::kRumour;
      res.barns_rumoured.push_back(def.id);
    } else if (rt.state == Fh2BarnState::kRumour) {
      const double max_mps = def.trigger_max_mph > 0.0 ? def.trigger_max_mph * 0.44704 : 1e9;
      if (dist_xz(pos[0], pos[2], def.position[0], def.position[2]) <= def.trigger_radius_m &&
          std::fabs(speed_mps) <= max_mps) {
        rt.state = Fh2BarnState::kFound;
        rt.found_at_distance_m = total_distance_m_;
        rt.restore_progress_m = 0.0;
        res.barns_found.push_back(def.id);
      }
    } else if (rt.state == Fh2BarnState::kFound || rt.state == Fh2BarnState::kRestoring) {
      if (rt.state == Fh2BarnState::kFound && moved > 0.0) res.barns_restoring.push_back(def.id);
      if (advance_restoration(rt, def.restore_distance_m, moved)) res.barns_ready.push_back(def.id);
    }
  }

  // 3. Speed Traps & Speed Zones.
  if (speed_tracker_) {
    speed_tracker_->set_off_road(off_road);
    res.speed_events = speed_tracker_->step(dt, time_s, prev_x, prev_z, pos[0], pos[2], std::fabs(speed_mps), pos[1]);
  }

  // 4. Road Discovery.
  if (road_discovery_.ready()) {
    res.road_events = road_discovery_.update(pos[0], pos[2], 28.0, pos[1]);
  }

  return res;
}

bool Fh2CollectiblesSystem::smash_board(int board_id, int* xp_out, int64_t* credits_out) {
  for (size_t i = 0; i < boards_.size(); ++i) {
    if (boards_[i].id == board_id) {
      if (board_smashed_[i]) return false;
      board_smashed_[i] = 1u;
      if (xp_out) *xp_out = (boards_[i].kind == Fh2BonusBoardKind::kXp) ? boards_[i].xp_value : 0;
      if (credits_out) *credits_out = (boards_[i].kind == Fh2BonusBoardKind::kXp) ? boards_[i].credit_value : 0;
      return true;
    }
  }
  return false;
}

bool Fh2CollectiblesSystem::is_board_smashed(int board_id) const {
  for (size_t i = 0; i < boards_.size(); ++i) {
    if (boards_[i].id == board_id) return board_smashed_[i] != 0u;
  }
  return false;
}

int Fh2CollectiblesSystem::boards_smashed() const {
  int count = 0;
  for (uint8_t b : board_smashed_) {
    if (b) ++count;
  }
  return count;
}

int Fh2CollectiblesSystem::xp_boards_total() const {
  int count = 0;
  for (const auto& b : boards_) {
    if (b.kind == Fh2BonusBoardKind::kXp) ++count;
  }
  return count;
}

int Fh2CollectiblesSystem::xp_boards_smashed() const {
  int count = 0;
  for (size_t i = 0; i < boards_.size(); ++i) {
    if (boards_[i].kind == Fh2BonusBoardKind::kXp && board_smashed_[i]) ++count;
  }
  return count;
}

int Fh2CollectiblesSystem::fast_travel_boards_total() const {
  int count = 0;
  for (const auto& b : boards_) {
    if (b.kind == Fh2BonusBoardKind::kFastTravel) ++count;
  }
  return count;
}

int Fh2CollectiblesSystem::fast_travel_boards_smashed() const {
  int count = 0;
  for (size_t i = 0; i < boards_.size(); ++i) {
    if (boards_[i].kind == Fh2BonusBoardKind::kFastTravel && board_smashed_[i]) ++count;
  }
  return count;
}

int64_t Fh2CollectiblesSystem::fast_travel_cost(int64_t base_cost) const {
  const int64_t base = base_cost < 0 ? fast_travel_base_cost_ : base_cost;
  if (base <= 0) return 0;
  const int smashed = fast_travel_boards_smashed();
  if (fast_travel_discount_pct_per_board_ > 0) {
    const int64_t pct_left = std::clamp<int64_t>(100 - int64_t(smashed) * fast_travel_discount_pct_per_board_, 0, 100);
    return (base / 100) * pct_left + ((base % 100) * pct_left + 50) / 100;
  }
  const int total_ft = fast_travel_boards_total();
  if (total_ft <= 0) return base;
  const int64_t remaining = total_ft - smashed;
  return (base / total_ft) * remaining + ((base % total_ft) * remaining + total_ft / 2) / total_ft;
}

void Fh2CollectiblesSystem::set_board_smashed_flags(const std::vector<uint8_t>& flags) {
  board_smashed_.assign(boards_.size(), 0u);
  for (size_t i = 0; i < board_smashed_.size() && i < flags.size(); ++i) {
    board_smashed_[i] = flags[i] ? 1u : 0u;
  }
}

bool Fh2CollectiblesSystem::trigger_barn_pending(int barn_id) {
  for (auto& rt : barn_runtime_) {
    if (rt.id == barn_id) {
      if (rt.state != Fh2BarnState::kNotSpawned) return false;
      rt.state = Fh2BarnState::kPending;
      return true;
    }
  }
  return false;
}

bool Fh2CollectiblesSystem::trigger_barn_rumour(int barn_id) {
  for (auto& rt : barn_runtime_) {
    if (rt.id == barn_id) {
      if (rt.state != Fh2BarnState::kPending && rt.state != Fh2BarnState::kNotSpawned) return false;
      rt.state = Fh2BarnState::kRumour;
      return true;
    }
  }
  return false;
}

bool Fh2CollectiblesSystem::discover_barn(int barn_id) {
  for (auto& rt : barn_runtime_) {
    if (rt.id == barn_id) {
      if (rt.state != Fh2BarnState::kRumour) return false;
      rt.state = Fh2BarnState::kFound;
      rt.found_at_distance_m = total_distance_m_;
      rt.restore_progress_m = 0.0;
      return true;
    }
  }
  return false;
}

bool Fh2CollectiblesSystem::begin_barn_restoration(int barn_id) {
  for (auto& rt : barn_runtime_) {
    if (rt.id == barn_id) {
      if (rt.state != Fh2BarnState::kFound) return false;
      rt.state = Fh2BarnState::kRestoring;
      return true;
    }
  }
  return false;
}

bool Fh2CollectiblesSystem::advance_barn_restoration(int barn_id, double driven_distance_m) {
  if (!std::isfinite(driven_distance_m) || driven_distance_m < 0.0) return false;
  for (size_t i = 0; i < barn_runtime_.size(); ++i) {
    auto& barn = barn_runtime_[i];
    if (barn.id != barn_id) continue;
    if (barn.state != Fh2BarnState::kFound && barn.state != Fh2BarnState::kRestoring) return false;
    return advance_restoration(barn, barns_[i].restore_distance_m, driven_distance_m);
  }
  return false;
}

bool Fh2CollectiblesSystem::collect_barn(int barn_id, garage::Garage* garage_out, int64_t* awarded_garage_id) {
  for (size_t i = 0; i < barns_.size() && i < barn_runtime_.size(); ++i) {
    if (barn_runtime_[i].id == barn_id) {
      if (barn_runtime_[i].state != Fh2BarnState::kReady) return false;
      if (garage_out &&
          !garage::award_prize_car(*garage_out, barns_[i].car_id, 0.65, 4, 0, {}, awarded_garage_id, false)) {
        return false;
      }
      barn_runtime_[i].state = Fh2BarnState::kCollected;
      return true;
    }
  }
  return false;
}

Fh2BarnState Fh2CollectiblesSystem::barn_state(int barn_id) const {
  for (const auto& rt : barn_runtime_) {
    if (rt.id == barn_id) return rt.state;
  }
  return Fh2BarnState::kNotSpawned;
}

int Fh2CollectiblesSystem::barns_found_count() const {
  int n = 0;
  for (const auto& rt : barn_runtime_) {
    if (rt.state >= Fh2BarnState::kFound) ++n;
  }
  return n;
}

int Fh2CollectiblesSystem::barns_collected_count() const {
  int n = 0;
  for (const auto& rt : barn_runtime_) {
    if (rt.state == Fh2BarnState::kCollected) ++n;
  }
  return n;
}

void Fh2CollectiblesSystem::set_barn_states(const std::vector<Fh2BarnRuntime>& states, double total_distance_m) {
  total_distance_m_ = std::clamp(total_distance_m, 0.0, std::numeric_limits<double>::max());
  if (!std::isfinite(total_distance_m_)) total_distance_m_ = 0.0;
  for (const auto& s : states) {
    for (auto& rt : barn_runtime_) {
      if (rt.id == s.id) {
        rt = s;
        if (!std::isfinite(rt.restore_progress_m)) rt.restore_progress_m = 0.0;
        rt.restore_progress_m = std::max(0.0, rt.restore_progress_m);
        break;
      }
    }
  }
}

std::string Fh2CollectiblesSystem::encode_boards_hex(const std::vector<uint8_t>& flags) {
  static constexpr char kHex[] = "0123456789abcdef";
  const size_t bytes = (flags.size() + 7u) / 8u;
  std::string out;
  out.reserve(bytes * 2u);
  for (size_t b = 0; b < bytes; ++b) {
    uint8_t byte = 0;
    for (size_t bit = 0; bit < 8u; ++bit) {
      const size_t idx = b * 8u + bit;
      if (idx < flags.size() && flags[idx] != 0u) byte |= static_cast<uint8_t>(1u << bit);
    }
    out.push_back(kHex[(byte >> 4) & 0xFu]);
    out.push_back(kHex[byte & 0xFu]);
  }
  return out;
}

bool Fh2CollectiblesSystem::decode_boards_hex(std::string_view hex, size_t board_count, std::vector<uint8_t>& out) {
  out.assign(board_count, 0u);
  if (hex.empty()) return true;
  if ((hex.size() % 2u) != 0u) return false;
  auto hex_val = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
  };
  const size_t bytes = hex.size() / 2u;
  for (size_t b = 0; b < bytes; ++b) {
    const int hi = hex_val(hex[b * 2u]);
    const int lo = hex_val(hex[b * 2u + 1u]);
    if (hi < 0 || lo < 0) return false;
    const uint8_t byte = static_cast<uint8_t>((hi << 4) | lo);
    for (size_t bit = 0; bit < 8u; ++bit) {
      const size_t idx = b * 8u + bit;
      if (idx < board_count) out[idx] = ((byte & (1u << bit)) != 0u) ? 1u : 0u;
    }
  }
  return true;
}

void Fh2CarMeetManager::init(const std::vector<Fh2DestinationHub>& hubs, const shift::vfs::VirtualFileSystem* vfs) {
  hubs_ = hubs;
  in_meet_ = false;
  active_hub_key_.clear();
  entries_.clear();
  showdown_ = {};
  (void)vfs;
}

bool Fh2CarMeetManager::enter_car_meet(std::string_view hub_key, const shift::vfs::VirtualFileSystem* vfs) {
  const std::string low = lower_ascii(hub_key);
  bool found = hubs_.empty();
  for (const auto& h : hubs_) {
    if (lower_ascii(h.key) == low || lower_ascii(h.display_name) == low) {
      found = true;
      break;
    }
  }
  if (!found) return false;

  in_meet_ = true;
  active_hub_key_ = low;
  showdown_ = {};
  entries_ = {
      {"Luca Rossi",
       2001,
       "LAM_Huracan_15",
       "2014 Lamborghini Huracan LP 610-4",
       880,
       "Twin-Turbo Street S1",
       "",
       {},
       false},
      {"Camille Laurent",
       2002,
       "FER_458Italia_09",
       "2009 Ferrari 458 Italia",
       860,
       "Riviera Grip Build",
       "",
       {},
       false},
      {"Matteo Conti",
       2003,
       "AUD_R8V10Plus_13",
       "2013 Audi R8 Coupe V10 plus",
       845,
       "AWD Autobahn Spec",
       "",
       {},
       false},
      {"Sophie Moreau", 2004, "BMW_M4_14", "2014 BMW M4 Coupe", 790, "Track Day Clubsport", "", {}, false},
  };
  load_hub_recordings(vfs);
  return true;
}

void Fh2CarMeetManager::leave_car_meet() {
  in_meet_ = false;
  active_hub_key_.clear();
  showdown_ = {};
}

void Fh2CarMeetManager::load_hub_recordings(const shift::vfs::VirtualFileSystem* vfs) {
  if (!vfs) return;
  std::vector<std::string> rec_paths;
  for (const std::string& p : vfs->list_files("media")) {
    if (iends_with_ascii(p, ".fcx") || iends_with_ascii(p, ".fcr")) {
      rec_paths.push_back(p);
      if (rec_paths.size() >= entries_.size()) break;
    }
  }
  for (size_t i = 0; i < rec_paths.size() && i < entries_.size(); ++i) {
    std::vector<uint8_t> bytes;
    if (vfs->read_file(rec_paths[i], bytes) && !bytes.empty()) {
      fh1::CarRecording rec;
      if (fh1::parse_car_recording(bytes, rec, nullptr) && !rec.frames.empty()) {
        entries_[i].recording_vpath = rec_paths[i];
        entries_[i].recording = std::move(rec);
        entries_[i].has_recording = true;
      }
    }
  }
}

bool Fh2CarMeetManager::attach_recording(size_t entry_index, std::span<const uint8_t> fcx_bytes, std::string* error) {
  if (entry_index >= entries_.size()) {
    if (error) *error = "car meet entry index out of range";
    return false;
  }
  fh1::CarRecording rec;
  if (!fh1::parse_car_recording(fcx_bytes, rec, error)) return false;
  entries_[entry_index].recording = std::move(rec);
  entries_[entry_index].has_recording = true;
  return true;
}

fh1::SampledCarRecordingPose Fh2CarMeetManager::sample_showcase_pose(size_t entry_index, float time_s) const {
  if (entry_index >= entries_.size() || !entries_[entry_index].has_recording) return {};
  return fh1::sample_car_recording(entries_[entry_index].recording, time_s);
}

bool Fh2CarMeetManager::start_showdown(size_t opponent_index, double distance_m) {
  if (!in_meet_ || opponent_index >= entries_.size()) return false;
  const auto& opp = entries_[opponent_index];
  showdown_ = Fh2ShowdownResult{};
  showdown_.active = true;
  showdown_.finished = false;
  showdown_.hub_key = active_hub_key_;
  showdown_.opponent_name = opp.driver_name;
  showdown_.distance_m = std::max(200.0, distance_m);
  // Estimate opponent drag time from PI (PI 880 runs ~16.5s half-mile, PI 790 ~18.5s).
  const double avg_speed_mps = std::clamp(32.0 + static_cast<double>(opp.pi - 500) * 0.045, 28.0, 68.0);
  showdown_.opponent_time_s = showdown_.distance_m / avg_speed_mps;
  return true;
}

Fh2ShowdownResult Fh2CarMeetManager::complete_showdown(double player_time_s, double credits_mult, double xp_mult,
                                                       bool car_meet_perk_active) {
  if (!showdown_.active) return showdown_;
  showdown_.active = false;
  showdown_.finished = true;
  showdown_.player_time_s = std::max(1.0, player_time_s);
  showdown_.player_won = (showdown_.player_time_s <= showdown_.opponent_time_s);

  const double perk_bonus = car_meet_perk_active ? 1.25 : 1.0;
  const int64_t base_cr = showdown_.player_won ? 15000 : 4000;
  const int base_xp = showdown_.player_won ? 2500 : 800;
  showdown_.reward_credits =
      static_cast<int64_t>(std::llround(static_cast<double>(base_cr) * std::max(1.0, credits_mult) * perk_bonus));
  showdown_.reward_xp =
      static_cast<int>(std::llround(static_cast<double>(base_xp) * std::max(1.0, xp_mult) * perk_bonus));
  return showdown_;
}

}  // namespace shift::games::fh2
