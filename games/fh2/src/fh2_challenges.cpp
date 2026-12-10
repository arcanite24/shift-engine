#include "games/fh2/fh2_challenges.h"

#include <algorithm>
#include <cmath>

#include "shift/core/string_utils.h"

namespace shift::games::fh2 {
namespace {

using shift::core::lower_ascii;

double dist_xz(const std::array<double, 3>& a, const std::array<double, 3>& b) {
  return std::hypot(b[0] - a[0], b[2] - a[2]);
}

}  // namespace

void Fh2BucketListSession::init(const std::vector<Fh2BucketListDef>& defs) {
  defs_ = defs;
  cancel();
}

int Fh2BucketListSession::find_nearby_trigger(const std::array<double, 3>& pos) const {
  int best_id = 0;
  double best_dist = 1e30;
  for (const auto& d : defs_) {
    const double dist = dist_xz(pos, d.start_pos);
    if (dist <= d.trigger_radius_m && dist < best_dist) {
      best_dist = dist;
      best_id = d.id;
    }
  }
  return best_id;
}

bool Fh2BucketListSession::start(int challenge_id) {
  if (is_active() || challenge_id <= 0) return false;
  for (size_t i = 0; i < defs_.size(); ++i) {
    if (defs_[i].id == challenge_id) {
      active_index_ = static_cast<int>(i);
      status_ = Fh2BucketListStatus::kActive;
      elapsed_s_ = 0.0;
      current_value_ = 0.0;
      start_to_end_dist_m_ = std::max(1.0, dist_xz(defs_[i].start_pos, defs_[i].end_pos));
      return true;
    }
  }
  return false;
}

void Fh2BucketListSession::cancel() {
  status_ = Fh2BucketListStatus::kIdle;
  active_index_ = -1;
  elapsed_s_ = 0.0;
  current_value_ = 0.0;
  start_to_end_dist_m_ = 1.0;
}

Fh2BucketListStatus Fh2BucketListSession::step(const Fh2BucketListSample& sample, Fh2BucketListOutcome* outcome_out) {
  if (outcome_out) *outcome_out = {};
  if (!is_active() || !std::isfinite(sample.dt) || sample.dt <= 0.0) return status_;

  const Fh2BucketListDef& def = defs_[static_cast<size_t>(active_index_)];
  elapsed_s_ += sample.dt;

  bool passed = false;
  switch (def.objective) {
    case Fh2BucketListObjective::kSpeed:
      current_value_ = std::max(current_value_, sample.speed_mph);
      passed = (current_value_ >= def.target_value);
      break;
    case Fh2BucketListObjective::kSkillScore:
      current_value_ += std::max(0.0, sample.skill_score_delta);
      passed = (current_value_ >= def.target_value);
      break;
    case Fh2BucketListObjective::kTimeToDestination: {
      const double distance = dist_xz(sample.position, def.end_pos);
      if (!std::isfinite(distance)) break;
      current_value_ = std::clamp(1.0 - distance / start_to_end_dist_m_, 0.0, 1.0);
      passed = distance <= def.trigger_radius_m;
      break;
    }
    case Fh2BucketListObjective::kDrift:
      current_value_ += std::max(0.0, sample.drift_score_delta);
      passed = (current_value_ >= def.target_value);
      break;
    case Fh2BucketListObjective::kNearMiss:
      current_value_ += static_cast<double>(std::max(0, sample.near_miss_delta));
      passed = (current_value_ >= def.target_value);
      break;
  }

  const bool won = passed && elapsed_s_ <= def.time_limit_s;
  if (!won && elapsed_s_ < def.time_limit_s) return status_;

  status_ = won ? Fh2BucketListStatus::kPassed : Fh2BucketListStatus::kFailed;
  const bool first_time = won && completed_ids_.insert(def.id).second;
  if (outcome_out) {
    *outcome_out = {def.id,
                    def.name,
                    def.hero_car_media,
                    def.objective,
                    won,
                    first_time,
                    std::min(elapsed_s_, def.time_limit_s),
                    current_value_,
                    first_time ? def.reward_credits : 0,
                    first_time ? def.reward_xp : 0};
  }
  active_index_ = -1;
  return status_;
}

int Fh2BucketListSession::active_id() const {
  const Fh2BucketListDef* d = active_def();
  return d ? d->id : 0;
}

const Fh2BucketListDef* Fh2BucketListSession::active_def() const {
  if (active_index_ < 0 || active_index_ >= static_cast<int>(defs_.size())) return nullptr;
  return &defs_[static_cast<size_t>(active_index_)];
}

double Fh2BucketListSession::time_remaining_s() const {
  const Fh2BucketListDef* d = active_def();
  if (!d) return 0.0;
  return std::max(0.0, d->time_limit_s - elapsed_s_);
}

double Fh2BucketListSession::progress_ratio() const {
  const Fh2BucketListDef* d = active_def();
  if (!d) return 0.0;
  if (d->objective == Fh2BucketListObjective::kTimeToDestination) {
    return std::clamp(current_value_, 0.0, 1.0);
  }
  if (d->target_value <= 1e-6) return 1.0;
  return std::clamp(current_value_ / d->target_value, 0.0, 1.0);
}

void Fh2CarChallengeRunner::init(const std::vector<Fh2CarChallengeEntry>& entries,
                                 const freeroam::club::Locations& locations) {
  entries_ = entries;
  locations_ = locations;
  active_car_id_ = 0;
  active_entry_index_ = -1;
  active_runs_.clear();
}

bool Fh2CarChallengeRunner::add_car_xml(int64_t car_id, std::string_view car_media, std::string_view xml,
                                        std::string* error) {
  std::vector<freeroam::club::Challenge> parsed;
  if (!freeroam::club::parse_challenges(xml, parsed, error) || parsed.empty()) {
    return false;
  }
  Fh2CarChallengeEntry entry;
  entry.car_id = car_id;
  entry.car_media = std::string(car_media);
  entry.xml_member = "inline_" + entry.car_media + ".xml";
  entry.challenges = std::move(parsed);
  entries_.push_back(std::move(entry));
  if (active_car_id_ == car_id) {
    active_entry_index_ = static_cast<int>(entries_.size() - 1);
    rebuild_active_runs();
  }
  return true;
}

bool Fh2CarChallengeRunner::select_car(int64_t car_id) {
  for (size_t i = 0; i < entries_.size(); ++i) {
    if (entries_[i].car_id == car_id) {
      active_car_id_ = car_id;
      active_entry_index_ = static_cast<int>(i);
      rebuild_active_runs();
      return true;
    }
  }
  active_car_id_ = car_id;
  active_entry_index_ = -1;
  active_runs_.clear();
  return false;
}

bool Fh2CarChallengeRunner::select_car_by_media(std::string_view car_media) {
  const std::string target = lower_ascii(car_media);
  for (size_t i = 0; i < entries_.size(); ++i) {
    if (lower_ascii(entries_[i].car_media) == target) {
      active_car_id_ = entries_[i].car_id;
      active_entry_index_ = static_cast<int>(i);
      rebuild_active_runs();
      return true;
    }
  }
  active_entry_index_ = -1;
  active_runs_.clear();
  return false;
}

void Fh2CarChallengeRunner::rebuild_active_runs() {
  active_runs_.clear();
  if (active_entry_index_ < 0 || active_entry_index_ >= static_cast<int>(entries_.size())) return;
  const auto& entry = entries_[static_cast<size_t>(active_entry_index_)];
  active_runs_.reserve(entry.challenges.size());
  for (const auto& ch : entry.challenges) {
    active_runs_.emplace_back(ch, locations_);
  }
}

std::vector<uint32_t> Fh2CarChallengeRunner::step(const freeroam::club::Signal& signal) {
  std::vector<uint32_t> newly_passed;
  if (active_entry_index_ < 0 || active_entry_index_ >= static_cast<int>(entries_.size())) return newly_passed;
  const auto& entry = entries_[static_cast<size_t>(active_entry_index_)];
  auto& done_set = completed_[entry.car_id];

  for (size_t i = 0; i < active_runs_.size() && i < entry.challenges.size(); ++i) {
    const uint32_t hash = entry.challenges[i].definition_hash;
    if (done_set.count(hash) > 0) continue;
    if (active_runs_[i].step(signal)) {
      done_set.insert(hash);
      newly_passed.push_back(hash);
    }
  }
  return newly_passed;
}

size_t Fh2CarChallengeRunner::total_challenges() const {
  size_t total = 0;
  for (const auto& e : entries_) total += e.challenges.size();
  return total;
}

size_t Fh2CarChallengeRunner::completed_for_car(int64_t car_id) const {
  auto it = completed_.find(car_id);
  return (it == completed_.end()) ? 0 : it->second.size();
}

size_t Fh2CarChallengeRunner::total_completed() const {
  size_t total = 0;
  for (const auto& [cid, set] : completed_) {
    (void)cid;
    total += set.size();
  }
  return total;
}

void Fh2CarChallengeRunner::set_completed_map(const std::map<int64_t, std::set<uint32_t>>& m) { completed_ = m; }

}  // namespace shift::games::fh2
