// Title-agnostic ForzaTech LoadingDefs.xml catalog & group-aware tip selector.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace shift::ui {

struct LoadingTipEntry {
  int layout = 1;
  float display_time_s = 8.0f;
  std::string title_table;
  std::string title_id;
  std::string message_table;
  std::string message_id;
  std::string title_raw;
  std::string message_raw;
  std::string texture_path;
};

struct LoadingTipGroup {
  std::string name;
  int tip_count = 1;
  bool sequential = false;
  std::vector<LoadingTipEntry> tips;
};

// Splits "Table:IDS_Key" into {table, id}. Defaults table to default_table ("Tips") when ':' is absent.
std::pair<std::string, std::string> split_loading_string_key(std::string_view raw,
                                                             std::string_view default_table = "Tips");

class LoadingDefsCatalog {
 public:
  bool parse_xml(std::string_view xml);
  void clear();

  bool empty() const { return groups_.empty(); }
  size_t group_count() const { return groups_.size(); }
  size_t total_tip_count() const;

  const LoadingTipGroup* find_group(std::string_view group_name) const;

  // Selects a tip from `group_name` (case-insensitive), falling back to "freeroam"
  // and then the first non-empty group. Honors each tip's display_time_s (default 8.0 s).
  const LoadingTipEntry* select_tip(std::string_view group_name, double elapsed_s) const;

  // Returns the tip at a flat index across all parsed groups (for legacy indexed callers).
  const LoadingTipEntry* tip_at_flat_index(size_t index) const;

  const std::vector<LoadingTipGroup>& groups() const { return groups_; }

 private:
  std::vector<LoadingTipGroup> groups_;
};

}  // namespace shift::ui
