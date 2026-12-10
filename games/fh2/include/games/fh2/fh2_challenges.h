// FH2-25: Bucket List 30-challenge session (5 objective types + completion badges)
// and Car Challenge runner over carchallenges.zip via freeroam::club::parse_challenges / Run.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "freeroam/club.h"
#include "games/fh2/fh2_catalog.h"

namespace shift::games::fh2 {

enum class Fh2BucketListStatus : uint8_t {
  kIdle = 0,
  kActive,
  kPassed,
  kFailed,
};

struct Fh2BucketListSample {
  double dt = 0.0;
  std::array<double, 3> position{0.0, 0.0, 0.0};
  double speed_mph = 0.0;
  double skill_score_delta = 0.0;
  double drift_score_delta = 0.0;
  int near_miss_delta = 0;
};

struct Fh2BucketListOutcome {
  int id = 0;
  std::string name;
  std::string hero_car_media;
  Fh2BucketListObjective objective = Fh2BucketListObjective::kSpeed;
  bool passed = false;
  bool newly_completed = false;
  double elapsed_s = 0.0;
  double achieved_value = 0.0;
  int64_t credits_awarded = 0;
  int xp_awarded = 0;
};

class Fh2BucketListSession {
 public:
  void init(const std::vector<Fh2BucketListDef>& defs);

  // Returns the id of any Bucket List whose start trigger radius encloses `pos`, or 0 if none.
  int find_nearby_trigger(const std::array<double, 3>& pos) const;

  bool start(int challenge_id);
  void cancel();

  Fh2BucketListStatus step(const Fh2BucketListSample& sample, Fh2BucketListOutcome* outcome_out = nullptr);

  bool is_active() const { return status_ == Fh2BucketListStatus::kActive && active_index_ >= 0; }
  Fh2BucketListStatus status() const { return status_; }
  int active_id() const;
  const Fh2BucketListDef* active_def() const;

  double elapsed_s() const { return elapsed_s_; }
  double time_remaining_s() const;
  double current_value() const { return current_value_; }
  double progress_ratio() const;

  bool is_completed(int challenge_id) const { return completed_ids_.count(challenge_id) > 0; }
  size_t completed_count() const { return completed_ids_.size(); }
  size_t total_count() const { return defs_.size(); }
  const std::vector<Fh2BucketListDef>& definitions() const { return defs_; }
  const std::set<int>& completed_ids() const { return completed_ids_; }
  void set_completed_ids(const std::set<int>& ids) { completed_ids_ = ids; }

 private:
  std::vector<Fh2BucketListDef> defs_;
  std::set<int> completed_ids_;
  Fh2BucketListStatus status_ = Fh2BucketListStatus::kIdle;
  int active_index_ = -1;
  double elapsed_s_ = 0.0;
  double current_value_ = 0.0;
  double start_to_end_dist_m_ = 1.0;
};

class Fh2CarChallengeRunner {
 public:
  void init(const std::vector<Fh2CarChallengeEntry>& entries, const freeroam::club::Locations& locations = {});

  // Adds a car's challenges parsed directly from XML text using freeroam::club::parse_challenges.
  bool add_car_xml(int64_t car_id, std::string_view car_media, std::string_view xml, std::string* error = nullptr);

  bool select_car(int64_t car_id);
  bool select_car_by_media(std::string_view car_media);
  int64_t active_car_id() const { return active_car_id_; }

  // Steps all active challenges for the selected car and returns definition_hashes newly passed.
  std::vector<uint32_t> step(const freeroam::club::Signal& signal);

  size_t total_cars() const { return entries_.size(); }
  size_t total_challenges() const;
  size_t active_challenge_count() const { return active_runs_.size(); }
  size_t completed_for_car(int64_t car_id) const;
  size_t total_completed() const;

  const std::map<int64_t, std::set<uint32_t>>& completed_map() const { return completed_; }
  void set_completed_map(const std::map<int64_t, std::set<uint32_t>>& m);

 private:
  void rebuild_active_runs();

  std::vector<Fh2CarChallengeEntry> entries_;
  freeroam::club::Locations locations_;
  int64_t active_car_id_ = 0;
  int active_entry_index_ = -1;
  std::vector<freeroam::club::Run> active_runs_;
  std::map<int64_t, std::set<uint32_t>> completed_;
};

}  // namespace shift::games::fh2
