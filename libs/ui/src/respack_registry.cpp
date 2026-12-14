#include "shift/ui/respack_registry.h"

#include <algorithm>
#include <cstdlib>

#include "shift/core/string_utils.h"

namespace shift::ui::v4 {
namespace {

struct XmlTag {
  std::string name;
  bool is_closing = false;
  bool self_closing = false;
  std::unordered_map<std::string, std::string> attrs;  // lowercased attribute keys
};

// Strips standard XML comments and tolerates retail ui4audio.xml's unclosed
// header comment before the root <ui4audio> tag.
std::string sanitize_xml(std::string_view raw) {
  std::string out;
  out.reserve(raw.size());
  size_t i = 0;
  while (i < raw.size()) {
    if (i + 4u <= raw.size() && raw.substr(i, 4u) == "<!--") {
      const size_t close = raw.find("-->", i + 4u);
      if (close != std::string_view::npos) {
        i = close + 3u;
        continue;
      }
      // Malformed unclosed comment: advance to the next '<' opening tag if present.
      const size_t next_tag = raw.find('<', i + 4u);
      if (next_tag == std::string_view::npos) break;
      i = next_tag;
      continue;
    }
    if (i + 2u <= raw.size() && raw.substr(i, 2u) == "<?") {
      const size_t close = raw.find("?>", i + 2u);
      i = (close == std::string_view::npos) ? raw.size() : close + 2u;
      continue;
    }
    out.push_back(raw[i++]);
  }
  return out;
}

bool parse_next_tag(std::string_view xml, size_t& pos, XmlTag& tag) {
  tag = XmlTag{};
  const size_t lt = xml.find('<', pos);
  if (lt == std::string_view::npos) return false;
  size_t i = lt + 1u;
  if (i >= xml.size()) return false;
  if (xml[i] == '/') {
    tag.is_closing = true;
    ++i;
  }
  const size_t name_start = i;
  while (i < xml.size() && xml[i] != '>' && xml[i] != '/' && !std::isspace(static_cast<unsigned char>(xml[i]))) {
    ++i;
  }
  tag.name = shift::core::lower_ascii(xml.substr(name_start, i - name_start));

  while (i < xml.size()) {
    while (i < xml.size() && std::isspace(static_cast<unsigned char>(xml[i]))) ++i;
    if (i >= xml.size()) return false;
    if (xml[i] == '>') {
      pos = i + 1u;
      return !tag.name.empty();
    }
    if (xml[i] == '/' && i + 1u < xml.size() && xml[i + 1u] == '>') {
      tag.self_closing = true;
      pos = i + 2u;
      return !tag.name.empty();
    }
    const size_t k_start = i;
    while (i < xml.size() && xml[i] != '=' && xml[i] != '>' && !std::isspace(static_cast<unsigned char>(xml[i]))) {
      ++i;
    }
    const std::string key = shift::core::lower_ascii(xml.substr(k_start, i - k_start));
    while (i < xml.size() && std::isspace(static_cast<unsigned char>(xml[i]))) ++i;
    if (i >= xml.size() || xml[i] != '=') continue;
    ++i;
    while (i < xml.size() && std::isspace(static_cast<unsigned char>(xml[i]))) ++i;
    if (i >= xml.size()) return false;
    const char quote = xml[i];
    if (quote == '"' || quote == '\'') {
      ++i;
      const size_t v_start = i;
      while (i < xml.size() && xml[i] != quote) ++i;
      tag.attrs[key] = std::string(xml.substr(v_start, i - v_start));
      if (i < xml.size()) ++i;
    } else {
      const size_t v_start = i;
      while (i < xml.size() && xml[i] != '>' && !std::isspace(static_cast<unsigned char>(xml[i]))) ++i;
      tag.attrs[key] = std::string(xml.substr(v_start, i - v_start));
    }
  }
  return false;
}

std::string attr_or(const XmlTag& tag, std::string_view key) {
  const auto it = tag.attrs.find(std::string(key));
  return it != tag.attrs.end() ? it->second : std::string{};
}

bool attr_bool(const XmlTag& tag, std::string_view key) {
  const std::string v = shift::core::lower_ascii(attr_or(tag, key));
  return v == "true" || v == "1" || v == "yes";
}

float attr_float(const XmlTag& tag, std::string_view key, float fallback = 0.0f) {
  const std::string v = attr_or(tag, key);
  if (v.empty()) return fallback;
  char* end = nullptr;
  const float parsed = std::strtof(v.c_str(), &end);
  return (end && end != v.c_str()) ? parsed : fallback;
}

bool tag_kind_of(std::string_view name, ResourceTagKind& out) {
  if (name == "texture") {
    out = ResourceTagKind::kTexture;
    return true;
  }
  if (name == "scene") {
    out = ResourceTagKind::kScene;
    return true;
  }
  if (name == "font") {
    out = ResourceTagKind::kFont;
    return true;
  }
  if (name == "video") {
    out = ResourceTagKind::kVideo;
    return true;
  }
  if (name == "xml") {
    out = ResourceTagKind::kXml;
    return true;
  }
  if (name == "file") {
    out = ResourceTagKind::kFile;
    return true;
  }
  if (name == "dynamic") {
    out = ResourceTagKind::kDynamic;
    return true;
  }
  return false;
}

}  // namespace

// ---------------- ResPackRegistry ----------------

void ResPackRegistry::clear() {
  packages_.clear();
  package_order_.clear();
  global_epoch_ = 0;
  loaded_epoch_ = 0;
  active_loaded_.clear();
}

bool ResPackRegistry::parse_xml(std::string_view xml, std::string* error) {
  clear();
  const std::string clean = sanitize_xml(xml);
  size_t pos = 0;
  XmlTag tag;
  bool seen_root = false;
  std::string current_pkg;
  int pkg_depth = 0;

  while (parse_next_tag(clean, pos, tag)) {
    if (tag.name == "resource") {
      seen_root = true;
      continue;
    }
    if (tag.name == "package") {
      if (tag.is_closing) {
        if (pkg_depth > 0) --pkg_depth;
        if (pkg_depth == 0) current_pkg.clear();
        continue;
      }
      const std::string pkg_name = shift::core::lower_ascii(attr_or(tag, "name"));
      if (pkg_name.empty()) continue;
      if (pkg_depth == 0) {
        auto [it, inserted] = packages_.try_emplace(pkg_name);
        if (inserted) package_order_.push_back(pkg_name);
        it->second.name = pkg_name;
        const std::string heap = shift::core::lower_ascii(attr_or(tag, "useheap"));
        if (!heap.empty()) {
          it->second.use_heap = heap;
          it->second.has_explicit_heap = true;
        }
        if (!tag.self_closing) {
          current_pkg = pkg_name;
          pkg_depth = 1;
        }
      } else {
        auto it = packages_.find(current_pkg);
        if (it != packages_.end()) it->second.dependencies.push_back(pkg_name);
        if (!tag.self_closing) ++pkg_depth;
      }
      continue;
    }
    if (pkg_depth == 1 && !tag.is_closing && !current_pkg.empty()) {
      ResourceTagKind kind = ResourceTagKind::kFile;
      if (!tag_kind_of(tag.name, kind)) continue;
      ResourceEntry entry{};
      entry.kind = kind;
      entry.path = attr_or(tag, "path");
      if (kind == ResourceTagKind::kFont) {
        entry.font_size = static_cast<uint32_t>(std::strtoul(attr_or(tag, "size").c_str(), nullptr, 10));
      }
      packages_[current_pkg].resources.push_back(std::move(entry));
    }
  }

  if (!seen_root || packages_.empty()) {
    if (error) *error = "ResPack XML missing <resource> or <package> entries";
    return false;
  }
  return true;
}

const ResourcePackage* ResPackRegistry::find_package(std::string_view name) const {
  const auto it = packages_.find(shift::core::lower_ascii(name));
  return it != packages_.end() ? &it->second : nullptr;
}

void ResPackRegistry::collect_recursive(const std::string& lower_name, std::unordered_set<std::string>& visited,
                                        std::vector<std::string>& out) const {
  if (!visited.insert(lower_name).second) return;
  const auto it = packages_.find(lower_name);
  if (it == packages_.end()) return;
  for (const auto& dep : it->second.dependencies) {
    collect_recursive(dep, visited, out);
  }
  out.push_back(lower_name);
}

std::vector<std::string> ResPackRegistry::collect_closure(std::string_view root_name) const {
  std::unordered_set<std::string> visited;
  std::vector<std::string> out;
  collect_recursive(shift::core::lower_ascii(root_name), visited, out);
  return out;
}

bool ResPackRegistry::set_global_package(std::string_view name, std::vector<std::string>* newly_loaded) {
  const std::string key = shift::core::lower_ascii(name);
  if (packages_.find(key) == packages_.end()) return false;
  ++global_epoch_;
  const auto closure = collect_closure(key);
  for (const auto& pkg_name : closure) {
    auto it = packages_.find(pkg_name);
    if (it == packages_.end()) continue;
    it->second.global_epoch = global_epoch_;
    if (!it->second.loaded) {
      it->second.loaded = true;
      if (newly_loaded) newly_loaded->push_back(pkg_name);
    }
  }
  return true;
}

bool ResPackRegistry::set_loaded_package(std::string_view name, std::vector<std::string>* newly_loaded,
                                         std::vector<std::string>* unloaded) {
  const std::string key = shift::core::lower_ascii(name);
  if (packages_.find(key) == packages_.end()) return false;
  if (key == active_loaded_) return true;

  ++loaded_epoch_;
  const auto closure = collect_closure(key);
  for (const auto& pkg_name : closure) {
    auto it = packages_.find(pkg_name);
    if (it == packages_.end()) continue;
    it->second.loaded_epoch = loaded_epoch_;
    if (!it->second.loaded) {
      it->second.loaded = true;
      if (newly_loaded) newly_loaded->push_back(pkg_name);
    }
  }

  for (const auto& pkg_name : package_order_) {
    auto it = packages_.find(pkg_name);
    if (it == packages_.end() || !it->second.loaded) continue;
    const bool keep_loaded = (it->second.loaded_epoch == loaded_epoch_);
    const bool keep_global = (global_epoch_ > 0u && it->second.global_epoch == global_epoch_);
    if (!keep_loaded && !keep_global) {
      it->second.loaded = false;
      if (unloaded) unloaded->push_back(pkg_name);
    }
  }
  active_loaded_ = key;
  return true;
}

bool ResPackRegistry::is_package_loaded(std::string_view name) const {
  const auto* p = find_package(name);
  return p != nullptr && p->loaded;
}

// ---------------- UiShowScreensRegistry ----------------

void UiShowScreensRegistry::clear() {
  group_id_.clear();
  states_.clear();
  state_order_.clear();
}

bool UiShowScreensRegistry::parse_xml(std::string_view xml, std::string* error) {
  clear();
  const std::string clean = sanitize_xml(xml);
  size_t pos = 0;
  XmlTag tag;
  std::string current_state;

  while (parse_next_tag(clean, pos, tag)) {
    if (tag.name == "stategroup" && !tag.is_closing) {
      group_id_ = attr_or(tag, "id");
      continue;
    }
    if (tag.name == "state") {
      if (tag.is_closing) {
        current_state.clear();
        continue;
      }
      const std::string id = attr_or(tag, "id");
      if (id.empty()) continue;
      const std::string key = shift::core::lower_ascii(id);
      auto [it, inserted] = states_.try_emplace(key);
      if (inserted) state_order_.push_back(key);
      it->second.id = id;
      if (!tag.self_closing) current_state = key;
      continue;
    }
    if (current_state.empty() || tag.is_closing) continue;
    auto& st = states_[current_state];
    if (tag.name == "behaviour") {
      ShowScreenBehaviour b{};
      b.id = attr_or(tag, "id");
      b.type = attr_or(tag, "type");
      b.display_mode = attr_or(tag, "display_mode");
      b.cutscene = attr_or(tag, "cutscene");
      b.done_on_cutscene_finish = attr_bool(tag, "doneoncutscenefinish");
      b.wait_for_requests = attr_bool(tag, "waitforrequests");
      st.behaviours.push_back(std::move(b));
    } else if (tag.name == "transition") {
      ShowScreenTransition tr{};
      tr.event_id = attr_or(tag, "id");
      tr.target_state = attr_or(tag, "target");
      st.transitions.push_back(std::move(tr));
    } else if (tag.name == "attribute") {
      const std::string k = shift::core::lower_ascii(attr_or(tag, "id"));
      const std::string v = attr_or(tag, "value");
      if (!k.empty()) {
        st.attributes[k] = v;
        if (k == "resource_package") st.resource_package = v;
        if (k == "screen_delay") st.screen_delay_sec = attr_float(tag, "value", 0.0f);
      }
    }
  }

  if (states_.empty()) {
    if (error) *error = "ui_show_screens XML has no <State> entries";
    return false;
  }
  return true;
}

const ShowScreenState* UiShowScreensRegistry::find_state(std::string_view state_id) const {
  const auto it = states_.find(shift::core::lower_ascii(state_id));
  return it != states_.end() ? &it->second : nullptr;
}

std::string UiShowScreensRegistry::resolve_transition(std::string_view state_id, std::string_view event_id) const {
  const auto* st = find_state(state_id);
  if (!st) return {};
  for (const auto& tr : st->transitions) {
    if (shift::core::iequals_ascii(tr.event_id, event_id)) return tr.target_state;
  }
  return {};
}

// ---------------- Ui4AudioConfig ----------------

void Ui4AudioConfig::clear() {
  defaults_.clear();
  overrides_.clear();
  scene_overrides_.clear();
}

bool Ui4AudioConfig::parse_xml(std::string_view xml, std::string_view group_prefix, std::string* error) {
  clear();
  const std::string clean = sanitize_xml(xml);
  size_t pos = 0;
  XmlTag tag;
  bool seen_root = false;
  bool in_defaults = false;
  bool in_scene_overrides = false;
  std::string active_override;

  while (parse_next_tag(clean, pos, tag)) {
    if (tag.name == "ui4audio") {
      seen_root = true;
      continue;
    }
    if (tag.name == "defaults") {
      in_defaults = !tag.is_closing && !tag.self_closing;
      continue;
    }
    if (tag.name == "override") {
      if (tag.is_closing) {
        active_override.clear();
      } else if (!tag.self_closing) {
        active_override = shift::core::lower_ascii(attr_or(tag, "name"));
      }
      continue;
    }
    if (tag.name == "scene_overrides") {
      in_scene_overrides = !tag.is_closing && !tag.self_closing;
      continue;
    }
    if (tag.name == "scene" && in_scene_overrides && !tag.is_closing) {
      const std::string sname = shift::core::lower_ascii(attr_or(tag, "name"));
      const std::string oname = shift::core::lower_ascii(attr_or(tag, "override"));
      if (!sname.empty() && !oname.empty()) scene_overrides_[sname] = oname;
      continue;
    }
    if (tag.name == "event" && !tag.is_closing) {
      Ui4AudioCueSpec spec{};
      spec.play_name = attr_or(tag, "play");
      if (spec.play_name.empty()) continue;
      spec.group = attr_or(tag, "group");
      if (!group_prefix.empty() && !spec.group.empty()) {
        spec.group = std::string(group_prefix) + "/" + spec.group;
      }
      spec.cue = attr_or(tag, "cue");
      spec.is_looping = attr_bool(tag, "islooping");
      spec.duration_sec = attr_float(tag, "duration", 0.0f);
      const std::string key = shift::core::lower_ascii(spec.play_name);
      if (in_defaults) {
        defaults_[key] = std::move(spec);
      } else if (!active_override.empty()) {
        overrides_[active_override][key] = std::move(spec);
      }
    }
  }

  if (!seen_root || (defaults_.empty() && overrides_.empty())) {
    if (error) *error = "ui4audio XML missing <ui4audio> or <event> entries";
    return false;
  }
  return true;
}

std::optional<Ui4AudioCueSpec> Ui4AudioConfig::resolve(std::string_view scene_name, std::string_view play_name) const {
  const std::string play_key = shift::core::lower_ascii(play_name);
  if (!scene_name.empty()) {
    const auto sit = scene_overrides_.find(shift::core::lower_ascii(scene_name));
    if (sit != scene_overrides_.end()) {
      const auto oit = overrides_.find(sit->second);
      if (oit != overrides_.end()) {
        const auto eit = oit->second.find(play_key);
        if (eit != oit->second.end()) return eit->second;
      }
    }
  }
  const auto dit = defaults_.find(play_key);
  if (dit != defaults_.end()) return dit->second;
  return std::nullopt;
}

}  // namespace shift::ui::v4
