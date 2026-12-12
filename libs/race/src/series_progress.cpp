#include "race/series_progress.h"

#include <algorithm>
#include <iomanip>
#include <istream>
#include <ostream>
#include <utility>

namespace race {

void SeriesGrid::set_rival_names(const std::vector<std::string>& names) {
  for (auto& row : standings_)
    if (!row.is_player && row.racer_index <= names.size()) row.driver_name = names[row.racer_index - 1u];
}

std::string_view SeriesGrid::rival_name(size_t racer_index) const {
  for (const auto& row : standings_)
    if (row.racer_index == racer_index) return row.driver_name;
  return "Drivatar";
}

int SeriesGrid::player_standing_rank() const {
  return series_standing_rank(standings_);
}

bool SeriesResults::record(int64_t set, int64_t event, int place) {
  if (set <= 0 || event <= 0 || place <= 0) return false;
  auto& previous = places_[{set, event}];
  if (previous && previous <= place) return false;
  previous = place;
  return true;
}

int SeriesResults::best(int64_t set, int64_t event) const {
  const auto it = places_.find({set, event});
  return it == places_.end() ? 0 : it->second;
}

int SeriesResults::podiums(int64_t set) const {
  return static_cast<int>(
      std::ranges::count_if(places_, [set](const auto& row) { return row.first.first == set && row.second <= 3; }));
}

bool SeriesResults::read(std::istream& in) {
  int64_t set, event;
  int place;
  return (in >> set >> event >> place) && !best(set, event) && record(set, event, place);
}

void SeriesResults::write(std::ostream& out) const {
  for (const auto& [key, place] : places_)
    out << "destination_result " << key.first << ' ' << key.second << ' ' << place << '\n';
}

bool SeriesCheckpoint::read(std::istream& in) {
  SeriesCheckpoint parsed;
  size_t count = 0;
  if (!(in >> parsed.series_id >> parsed.next_event_id >> parsed.stage_index >> count) || parsed.series_id <= 0 ||
      parsed.next_event_id <= 0 || parsed.stage_index == 0 || count == 0 || count > 64)
    return false;
  std::vector<bool> racers(count);
  std::vector<bool> places(count);
  for (size_t i = 0; i < count; ++i) {
    SeriesStanding row;
    if (!(in >> std::quoted(row.driver_name) >> row.racer_index >> row.total_points >> row.last_race_place >>
          row.wins) ||
        row.racer_index >= count || racers[row.racer_index] || row.last_race_place < 1 ||
        static_cast<size_t>(row.last_race_place) > count || places[static_cast<size_t>(row.last_race_place - 1)] ||
        row.total_points < 0 || row.wins < 0 || static_cast<size_t>(row.wins) > parsed.stage_index)
      return false;
    racers[row.racer_index] = true;
    places[static_cast<size_t>(row.last_race_place - 1)] = true;
    row.is_player = row.racer_index == 0;
    parsed.standings.push_back(std::move(row));
  }
  *this = std::move(parsed);
  return true;
}

void SeriesCheckpoint::write(std::ostream& out) const {
  out << series_id << ' ' << next_event_id << ' ' << stage_index << ' ' << standings.size();
  for (const auto& row : standings)
    out << ' ' << std::quoted(row.driver_name) << ' ' << row.racer_index << ' ' << row.total_points << ' '
        << row.last_race_place << ' ' << row.wins;
}

int series_standing_rank(std::span<const SeriesStanding> standings) {
  const auto player = std::ranges::find(standings, true, &SeriesStanding::is_player);
  return static_cast<int>(std::min(player - standings.begin() + 1, std::ssize(standings)));
}

void sort_series_standings(std::span<SeriesStanding> standings) {
  std::stable_sort(standings.begin(), standings.end(), [](const SeriesStanding& a, const SeriesStanding& b) {
    if (a.total_points != b.total_points) return a.total_points > b.total_points;
    if (a.wins != b.wins) return a.wins > b.wins;
    if (a.is_player != b.is_player) return a.is_player;
    return a.driver_name < b.driver_name;
  });
}

void apply_series_stage_result(std::span<SeriesStanding> standings, size_t stage_index, int player_place,
                               std::span<const int> ai_places, std::span<const int> points) {
  std::vector<int> remaining_places;
  for (int place = 1; place <= static_cast<int>(standings.size()); ++place)
    if (place != player_place) remaining_places.push_back(place);
  std::vector<int> rival_places(standings.size() - 1);
  for (size_t i = 0; i < std::min(ai_places.size(), rival_places.size()); ++i) {
    const auto place = std::ranges::find(remaining_places, ai_places[i]);
    if (place == remaining_places.end()) continue;
    rival_places[i] = *place;
    remaining_places.erase(place);
  }
  for (auto& standing : standings) {
    int place = player_place;
    if (!standing.is_player) {
      const size_t rival = standing.racer_index - 1;
      place = rival_places[rival];
      if (place == 0) {
        const size_t pick = (rival + stage_index) % remaining_places.size();
        place = remaining_places[pick];
        remaining_places.erase(remaining_places.begin() + static_cast<std::ptrdiff_t>(pick));
      }
    }
    standing.total_points += points[static_cast<size_t>(place - 1)];
    standing.last_race_place = place;
    if (place == 1) ++standing.wins;
  }
  sort_series_standings(standings);
}

}  // namespace race
