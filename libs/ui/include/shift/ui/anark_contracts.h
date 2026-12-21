#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "shift/ui/anark_evaluator.h"

namespace shift::ui::v4 {

enum class ContractKind : uint8_t {
  kUnknown = 0,
  kSuperStacker = 1,
  kSuperStackerLinkage = 2,
  kProgressBar = 3,
  kSpinner = 4,
  kPauseMenuButton = 5,
  kScrollBar = 6,
  kSlider = 7,
  kList = 8,
  kHudCombinedNotification = 9,
};

enum class StackerAxis : uint8_t {
  kVertical = 0,
  kHorizontal = 1,
};

struct NotificationEntry {
  std::string title;
  std::string body;
  std::string icon_texture;
  float duration_sec = 3.0f;
  float elapsed_sec = 0.0f;
};

struct ContractInstance {
  ContractKind kind = ContractKind::kUnknown;
  uint32_t owner_elem_idx = 0;
  std::string contract_name;
  std::string binding_key;
  StackerAxis axis = StackerAxis::kVertical;
  float spacing_px = 48.0f;
  float base_origin[2] = {0.0f, 0.0f};
  bool has_base_origin = false;
  int visible_slots = 6;
  int focus_index = 0;
  int scroll_offset = 0;
  int item_count = 0;
  float value_norm = 0.0f;  // PROGRESS_BAR / SLIDER / SCROLL_BAR [0..1]
  float step_norm = 0.05f;
  bool wrap_navigation = true;
  uint32_t linked_target_elem = 0;  // SUPER_STACKER_LINKAGE
  std::vector<uint32_t> child_elems;
};

// Live Anark Contract Engine covering all 9 retail ForzaTech UI4 contracts.
class AnarkContractEngine {
 public:
  void bind_scene(AnarkSceneInstance& scene);
  void clear();

  size_t contract_count() const { return contracts_.size(); }
  ContractInstance* find_by_element(uint32_t owner_elem_idx);
  ContractInstance* find_first(ContractKind kind);

  // Navigation & value manipulation (drives FOCUS/BLUR/SELECT/DISABLED/LOCKED slides).
  bool move_focus(AnarkSceneInstance& scene, uint32_t owner_elem_idx, int delta);
  bool set_focus(AnarkSceneInstance& scene, uint32_t owner_elem_idx, int index);
  bool activate_focused(AnarkSceneInstance& scene, uint32_t owner_elem_idx);
  bool set_progress(AnarkSceneInstance& scene, uint32_t owner_elem_idx, float norm_01);
  bool step_spinner(AnarkSceneInstance& scene, uint32_t owner_elem_idx, int delta);
  bool step_slider(AnarkSceneInstance& scene, uint32_t owner_elem_idx, int steps);

  // HUD_COMBINED_NOTIFICATION queue.
  void push_notification(NotificationEntry entry);
  const NotificationEntry* active_notification() const;
  size_t queued_notification_count() const { return notifications_.size(); }

  // Syncs contracts against ViewModel data, lays out stackers/scrollbars, and ticks notification queue.
  void update(AnarkSceneInstance& scene, const Ui4ViewModel* vm, float dt_sec);

  // Emits clip rect pushes around scrolling stackers/lists when needed.
  static ContractKind classify_contract(std::string_view token);

 private:
  void apply_stacker_layout(AnarkSceneInstance& scene, ContractInstance& c, const Ui4ViewModel* vm);
  void apply_progress_layout(AnarkSceneInstance& scene, const ContractInstance& c);
  void sync_linkage(AnarkSceneInstance& scene, const ContractInstance& link);

  std::vector<ContractInstance> contracts_;
  std::deque<NotificationEntry> notifications_;
};

// Native C++ implementations of the 4 standard Anark Lua behaviors:
// EventFire.lua, DataBoundText.lua, Localizable.lua, Behavior.lua.
class AnarkBehaviorRunner {
 public:
  void bind_scene(const AnarkSceneInstance& scene);
  void clear();

  size_t bound_behavior_count() const { return bindings_.size(); }

  // Resolves DataBoundText + Localizable bindings with rich markup & prompt glyphs,
  // and dispatches EventFire triggers on slide-enter/exit lists.
  void apply(AnarkSceneInstance& scene, const Ui4ViewModel* vm, const PromptGlyphMapper* glyphs);

 private:
  enum class BehaviorKind : uint8_t {
    kEventFire = 0,
    kDataBoundText = 1,
    kLocalizable = 2,
    kGeneric = 3,
  };
  struct Binding {
    uint32_t elem_idx = 0;
    BehaviorKind kind = BehaviorKind::kGeneric;
    std::string key;
    std::string event_name;
  };
  std::vector<Binding> bindings_;
};

}  // namespace shift::ui::v4
