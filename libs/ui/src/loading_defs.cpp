#include "shift/ui/loading_defs.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

#include "shift/core/string_utils.h"

namespace shift::ui {
namespace {

using shift::core::lower_ascii;
using shift::core::trim_ascii;

constexpr float kDefaultTipDisplayTimeSec = 8.0f;
constexpr float kMinTipDisplayTimeSec = 1.0f;

std::string extract_xml_attr_ci(std::string_view tag, std::string_view attr_lo) {
  const std::string tag_lo = lower_ascii(tag);
  size_t pos = 0;
  while ((pos = tag_lo.find(attr_lo, pos)) != std::string::npos) {
    if (pos > 0 && (std::isalnum(static_cast<unsigned char>(tag_lo[pos - 1])) || tag_lo[pos - 1] == '_')) {
      pos += attr_lo.size();
      continue;
    }
    size_t i = pos + attr_lo.size();
    while (i < tag.size() && std::isspace(static_cast<unsigned char>(tag[i]))) ++i;
    if (i >= tag.size() || tag[i] != '=') {
      pos = i;
      continue;
    }
    ++i;
    while (i < tag.size() && std::isspace(static_cast<unsigned char>(tag[i]))) ++i;
    if (i >= tag.size() || (tag[i] != '"' && tag[i] != '\'')) return {};
    const char quote = tag[i++];
    const size_t end = tag.find(quote, i);
    if (end == std::string_view::npos) return {};
    return std::string(tag.substr(i, end - i));
  }
  return {};
}

bool tag_matches_ci(std::string_view tag, std::string_view expected_lo) {
  if (tag.size() < expected_lo.size() + 1u || tag[0] != '<') return false;
  const std::string head = lower_ascii(tag.substr(1, expected_lo.size()));
  if (head != expected_lo) return false;
  const size_t next = expected_lo.size() + 1u;
  if (next >= tag.size()) return true;
  const unsigned char c = static_cast<unsigned char>(tag[next]);
  return std::isspace(c) || c == '>' || c == '/';
}

LoadingTipEntry parse_tip_tag(std::string_view tag) {
  LoadingTipEntry tip{};
  const std::string layout_s = extract_xml_attr_ci(tag, "layout");
  if (!layout_s.empty()) {
    tip.layout = std::max(1, std::atoi(layout_s.c_str()));
  }
  const std::string dt_s = extract_xml_attr_ci(tag, "displaytime");
  if (!dt_s.empty()) {
    const float parsed = static_cast<float>(std::atof(dt_s.c_str()));
    tip.display_time_s =
        (std::isfinite(parsed) && parsed > 0.0f) ? std::max(kMinTipDisplayTimeSec, parsed) : kDefaultTipDisplayTimeSec;
  }
  tip.title_raw = extract_xml_attr_ci(tag, "title");
  tip.message_raw = extract_xml_attr_ci(tag, "message");
  tip.texture_path = extract_xml_attr_ci(tag, "texture");
  if (!tip.title_raw.empty()) {
    auto [tbl, id] = split_loading_string_key(tip.title_raw, "Tips");
    tip.title_table = std::move(tbl);
    tip.title_id = std::move(id);
  }
  if (!tip.message_raw.empty()) {
    auto [tbl, id] = split_loading_string_key(tip.message_raw, "Tips");
    tip.message_table = std::move(tbl);
    tip.message_id = std::move(id);
  }
  return tip;
}

}  // namespace

std::pair<std::string, std::string> split_loading_string_key(std::string_view raw, std::string_view default_table) {
  const std::string_view trimmed = trim_ascii(raw);
  if (trimmed.empty()) return {};
  const size_t colon = trimmed.find(':');
  if (colon == std::string_view::npos) {
    return {std::string(default_table), std::string(trimmed)};
  }
  const std::string_view tbl = trim_ascii(trimmed.substr(0, colon));
  const std::string_view id = trim_ascii(trimmed.substr(colon + 1));
  return {tbl.empty() ? std::string(default_table) : std::string(tbl), std::string(id)};
}

void LoadingDefsCatalog::clear() {
  groups_.clear();
}

bool LoadingDefsCatalog::parse_xml(std::string_view xml) {
  groups_.clear();
  if (xml.empty()) return false;

  LoadingTipGroup* current = nullptr;
  size_t pos = 0;
  while (pos < xml.size()) {
    const size_t lt = xml.find('<', pos);
    if (lt == std::string_view::npos) break;
    if (xml.compare(lt, 4, "<!--") == 0) {
      const size_t cend = xml.find("-->", lt + 4);
      if (cend == std::string_view::npos) break;
      pos = cend + 3;
      continue;
    }
    if (xml.compare(lt, 9, "<![CDATA[") == 0) {
      const size_t cend = xml.find("]]>", lt + 9);
      if (cend == std::string_view::npos) break;
      pos = cend + 3;
      continue;
    }
    const size_t gt = xml.find('>', lt + 1);
    if (gt == std::string_view::npos) break;
    const std::string_view tag = xml.substr(lt, gt - lt + 1);
    pos = gt + 1;

    if (tag_matches_ci(tag, "/loadinggroup")) {
      current = nullptr;
      continue;
    }
    if (tag_matches_ci(tag, "loadinggroup")) {
      LoadingTipGroup g{};
      g.name = lower_ascii(trim_ascii(extract_xml_attr_ci(tag, "name")));
      if (g.name.empty()) g.name = "freeroam";
      const std::string tc_s = extract_xml_attr_ci(tag, "tipcount");
      if (!tc_s.empty()) g.tip_count = std::max(1, std::atoi(tc_s.c_str()));
      const std::string ord_s = lower_ascii(trim_ascii(extract_xml_attr_ci(tag, "order")));
      g.sequential = (ord_s == "sequential");
      const bool self_closing = (tag.size() >= 2u && tag[tag.size() - 2u] == '/');
      groups_.push_back(std::move(g));
      current = self_closing ? nullptr : &groups_.back();
      continue;
    }
    if (tag_matches_ci(tag, "tip")) {
      LoadingTipEntry tip = parse_tip_tag(tag);
      if (tip.title_raw.empty() && tip.message_raw.empty()) continue;
      if (!current) {
        LoadingTipGroup fallback{};
        fallback.name = "freeroam";
        groups_.push_back(std::move(fallback));
        current = &groups_.back();
      }
      current->tips.push_back(std::move(tip));
    }
  }

  groups_.erase(std::remove_if(groups_.begin(), groups_.end(), [](const LoadingTipGroup& g) { return g.tips.empty(); }),
                groups_.end());
  return !groups_.empty();
}

size_t LoadingDefsCatalog::total_tip_count() const {
  size_t total = 0;
  for (const auto& g : groups_) total += g.tips.size();
  return total;
}

const LoadingTipGroup* LoadingDefsCatalog::find_group(std::string_view group_name) const {
  if (group_name.empty()) return nullptr;
  const std::string key = lower_ascii(trim_ascii(group_name));
  for (const auto& g : groups_) {
    if (g.name == key) return &g;
  }
  return nullptr;
}

const LoadingTipEntry* LoadingDefsCatalog::select_tip(std::string_view group_name, double elapsed_s) const {
  if (groups_.empty()) return nullptr;
  const LoadingTipGroup* grp = find_group(group_name);
  if (!grp || grp->tips.empty()) grp = find_group("freeroam");
  if (!grp || grp->tips.empty()) {
    for (const auto& cand : groups_) {
      if (!cand.tips.empty()) {
        grp = &cand;
        break;
      }
    }
  }
  if (!grp || grp->tips.empty()) return nullptr;

  double cycle_s = 0.0;
  for (const auto& t : grp->tips) {
    cycle_s += double(std::max(kMinTipDisplayTimeSec, t.display_time_s));
  }
  if (cycle_s <= 0.0) return &grp->tips.front();

  const double safe_elapsed = (std::isfinite(elapsed_s) && elapsed_s > 0.0) ? elapsed_s : 0.0;
  double rem = std::fmod(safe_elapsed, cycle_s);
  for (const auto& t : grp->tips) {
    const double dur = double(std::max(kMinTipDisplayTimeSec, t.display_time_s));
    if (rem < dur) return &t;
    rem -= dur;
  }
  return &grp->tips.back();
}

const LoadingTipEntry* LoadingDefsCatalog::tip_at_flat_index(size_t index) const {
  const size_t total = total_tip_count();
  if (total == 0u) return nullptr;
  size_t rem = index % total;
  for (const auto& g : groups_) {
    if (rem < g.tips.size()) return &g.tips[rem];
    rem -= g.tips.size();
  }
  return nullptr;
}

}  // namespace shift::ui
