#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace race {

// Personal bests belong to an event set, independent of the current grid or selected division.
class SeriesResults {
 public:
  bool record(int64_t set, int64_t event, int place);
  int best(int64_t set, int64_t event) const;
  int podiums(int64_t set) const;
  bool read(std::istream& in);
  void write(std::ostream& out) const;

  // Consider only events present in the current catalog. Try unplayed races before retries.
  template <class Series>
  size_t next(const Series& series, size_t start = 0) const {
    const size_t count = series.stages.size();
    size_t unplayed = count, retry = count;
    int trophies = 0;
    for (size_t offset = 0; offset < count; ++offset) {
      const size_t index = (start + offset) % count;
      const int place = best(series.destination_event_set_id, series.stages[index].id);
      if (!place && unplayed == count) unplayed = index;
      if (place > 3 && retry == count) retry = index;
      if (place > 0 && place <= 3) ++trophies;
    }
    if (trophies >= series.trophies_required) return count;
    return unplayed < count ? unplayed : retry;
  }

 private:
  std::map<std::pair<int64_t, int64_t>, int> places_;
};

struct SeriesStanding {
  std::string driver_name;
  bool is_player = false;
  int total_points = 0;
  int last_race_place = 0;
  int wins = 0;
  size_t racer_index = 0;
};

class SeriesGrid {
 public:
  const std::vector<SeriesStanding>& standings() const { return standings_; }
  void set_rival_names(const std::vector<std::string>& names);
  std::string_view rival_name(size_t racer_index) const;
  int player_standing_rank() const;

 protected:
  std::vector<SeriesStanding> standings_;
};

struct SeriesCheckpoint {
  int64_t series_id = 0;
  int64_t next_event_id = 0;
  size_t stage_index = 0;
  std::vector<SeriesStanding> standings;

  bool read(std::istream& in);
  void write(std::ostream& out) const;
};

int series_standing_rank(std::span<const SeriesStanding> standings);
void sort_series_standings(std::span<SeriesStanding> standings);
void apply_series_stage_result(std::span<SeriesStanding> standings, size_t stage_index, int player_place,
                               std::span<const int> ai_places, std::span<const int> points);

}  // namespace race
