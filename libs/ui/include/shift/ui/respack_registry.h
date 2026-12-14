#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace shift::ui::v4 {

enum class ResourceTagKind : uint8_t {
  kTexture = 0,
  kScene = 1,
  kFont = 2,
  kPackage = 3,
  kVideo = 4,
  kXml = 5,
  kFile = 6,
  kDynamic = 7,
};

struct ResourceEntry {
  ResourceTagKind kind = ResourceTagKind::kFile;
  std::string path;
  uint32_t font_size = 0;
};

struct ResourcePackage {
  std::string name;  // lowercased canonical key
  std::string use_heap;
  bool has_explicit_heap = false;
  std::vector<ResourceEntry> resources;
  std::vector<std::string> dependencies;  // lowercased nested <package> names
  uint64_t global_epoch = 0;
  uint64_t loaded_epoch = 0;
  bool loaded = false;
};

// Title-agnostic ForzaTech UI4 ResPack.xml registry & epoch-GC package manager.
class ResPackRegistry {
 public:
  bool parse_xml(std::string_view xml, std::string* error = nullptr);
  void clear();

  size_t package_count() const { return packages_.size(); }
  const ResourcePackage* find_package(std::string_view name) const;

  // Resolves transitive package closure in dependency order (cycle-safe).
  std::vector<std::string> collect_closure(std::string_view root_name) const;

  // Epoch-GC package lifecycle: pins global package closure against unload.
  bool set_global_package(std::string_view name, std::vector<std::string>* newly_loaded = nullptr);

  // Switches active loaded package closure, returning newly loaded and unloaded package names.
  bool set_loaded_package(std::string_view name, std::vector<std::string>* newly_loaded = nullptr,
                          std::vector<std::string>* unloaded = nullptr);

  const std::string& active_loaded_package() const { return active_loaded_; }
  bool is_package_loaded(std::string_view name) const;

 private:
  void collect_recursive(const std::string& lower_name, std::unordered_set<std::string>& visited,
                         std::vector<std::string>& out) const;

  std::unordered_map<std::string, ResourcePackage> packages_;
  std::vector<std::string> package_order_;
  uint64_t global_epoch_ = 0;
  uint64_t loaded_epoch_ = 0;
  std::string active_loaded_;
};

// ---------------- ui_show_screens.xml ----------------

struct ShowScreenBehaviour {
  std::string id;
  std::string type;
  std::string display_mode;
  std::string cutscene;
  bool done_on_cutscene_finish = false;
  bool wait_for_requests = false;
};

struct ShowScreenTransition {
  std::string event_id;
  std::string target_state;
};

struct ShowScreenState {
  std::string id;
  std::string resource_package;
  float screen_delay_sec = 0.0f;
  std::unordered_map<std::string, std::string> attributes;
  std::vector<ShowScreenBehaviour> behaviours;
  std::vector<ShowScreenTransition> transitions;
};

class UiShowScreensRegistry {
 public:
  bool parse_xml(std::string_view xml, std::string* error = nullptr);
  void clear();

  const std::string& group_id() const { return group_id_; }
  size_t state_count() const { return states_.size(); }
  const ShowScreenState* find_state(std::string_view state_id) const;
  std::string resolve_transition(std::string_view state_id, std::string_view event_id) const;
  const std::vector<std::string>& state_order() const { return state_order_; }

 private:
  std::string group_id_;
  std::unordered_map<std::string, ShowScreenState> states_;
  std::vector<std::string> state_order_;
};

// ---------------- ui4audio.xml ----------------

struct Ui4AudioCueSpec {
  std::string play_name;
  std::string group;
  std::string cue;
  bool is_looping = false;
  float duration_sec = 0.0f;
};

class Ui4AudioConfig {
 public:
  // Parses retail ui4audio.xml (including tolerating unclosed XML header comments)
  // with optional groupPrefix prepended as "prefix/" to event groups.
  bool parse_xml(std::string_view xml, std::string_view group_prefix = {}, std::string* error = nullptr);
  void clear();

  size_t default_event_count() const { return defaults_.size(); }
  size_t override_table_count() const { return overrides_.size(); }
  size_t scene_override_count() const { return scene_overrides_.size(); }

  // Resolves a UI4 play event for the active scene (checking scene override table first, then defaults).
  std::optional<Ui4AudioCueSpec> resolve(std::string_view scene_name, std::string_view play_name) const;

 private:
  std::unordered_map<std::string, Ui4AudioCueSpec> defaults_;
  std::unordered_map<std::string, std::unordered_map<std::string, Ui4AudioCueSpec>> overrides_;
  std::unordered_map<std::string, std::string> scene_overrides_;
};

}  // namespace shift::ui::v4
