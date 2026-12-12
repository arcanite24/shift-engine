#pragma once

#include <algorithm>
#include <span>
#include <string>
#include <string_view>

#include "game_hud.h"
#include "hud_screen.h"
#include "screens/shell_types.h"
#include "shift/core/string_utils.h"

namespace carview {

// The summary can also describe an unmeasured challenge with preformatted standings.
class ResultTable {
 public:
  struct Row {
    int place;
    bool player;
    std::string driver, detail, total;
  };

  ResultTable(std::span<const RaceHudRow> grid, const PostRaceSummary* summary, std::string_view player,
              std::string_view award, bool completion)
      : grid_(grid),
        summary_(summary),
        player_(player),
        award_(award),
        completion_(completion),
        measured_(std::ranges::any_of(grid, &RaceHudRow::finished)) {}

  bool measured() const { return measured_; }
  size_t size() const { return use_summary() ? summary_->standings_rows.size() : grid_.size(); }

  Row row(size_t index) const {
    if (use_summary()) return summary_row(index);
    const auto& racer = grid_[index];
    Row out{racer.place, racer.player, racer.name, "--:--.---", "--:--.---"};
    if (!measured_) {
      out.total = racer.player ? award_ : "";
      return out;
    }
    if (summary_ && !racer.player) {
      const auto& rows = summary_->standings_rows;
      const auto it = std::ranges::find_if(rows, [&](const auto& text) { return text.starts_with(racer.name + " ("); });
      if (it != rows.end()) out.driver = *it;
    }
    if (racer.finished && racer.time > 0) out.total = hud_clock(racer.time);
    if (completion_) {
      out.detail = racer.progress_01 >= 0 ? std::to_string(int(std::min(1.0, racer.progress_01) * 100)) + "%" : "--";
    } else if (racer.best_lap > 0) {
      out.detail = hud_clock(racer.best_lap);
    }
    return out;
  }

 private:
  bool use_summary() const { return !measured_ && summary_ && !summary_->standings_rows.empty(); }

  Row summary_row(size_t index) const {
    const auto& raw = summary_->standings_rows[index];
    const bool player = index + 1 == summary_->finish_position || shift::core::icontains_ascii(raw, "player") ||
                        (!player_.empty() && shift::core::icontains_ascii(raw, player_));
    Row out{int(index + 1), player, raw, "--:--.---", std::string(player ? award_ : "")};
    if (const auto dot = raw.find(". "); dot <= 2) out.driver.erase(0, dot + 2);
    if (const auto dash = out.driver.rfind(" - "); dash != std::string::npos) {
      out.detail = out.driver.substr(dash + 3);
      out.driver.resize(dash);
    } else if (player && summary_->best_lap_s > 0.01) {
      out.detail = hud_clock(summary_->best_lap_s);
    }
    if (player && !player_.empty()) out.driver = player_;
    return out;
  }

  std::span<const RaceHudRow> grid_;
  const PostRaceSummary* summary_;
  std::string_view player_, award_;
  bool completion_, measured_;
};

}  // namespace carview
