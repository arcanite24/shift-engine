#include "shift/ui/anark_contracts.h"

#include <algorithm>
#include <cmath>

#include "shift/core/string_utils.h"

namespace shift::ui::v4 {

ContractKind AnarkContractEngine::classify_contract(std::string_view token) {
  const std::string up = shift::core::upper_ascii(token);
  if (up.find("SUPER_STACKER_LINKAGE") != std::string::npos) return ContractKind::kSuperStackerLinkage;
  if (up.find("SUPER_STACKER") != std::string::npos) return ContractKind::kSuperStacker;
  if (up.find("PROGRESS_BAR") != std::string::npos) return ContractKind::kProgressBar;
  if (up.find("SPINNER") != std::string::npos) return ContractKind::kSpinner;
  if (up.find("PAUSE_MENU_BUTTON") != std::string::npos) return ContractKind::kPauseMenuButton;
  if (up.find("SCROLL_BAR") != std::string::npos) return ContractKind::kScrollBar;
  if (up.find("SLIDER") != std::string::npos) return ContractKind::kSlider;
  if (up.find("HUD_COMBINED_NOTIFICATION") != std::string::npos) return ContractKind::kHudCombinedNotification;
  if (up == "LIST" || up.find("_LIST") != std::string::npos || up.find("LIST_") != std::string::npos) {
    return ContractKind::kList;
  }
  return ContractKind::kUnknown;
}

void AnarkContractEngine::clear() {
  contracts_.clear();
  notifications_.clear();
}

void AnarkContractEngine::bind_scene(AnarkSceneInstance& scene) {
  contracts_.clear();
  const AnarkSceneV4* asset = scene.asset();
  if (!asset || !asset->has_bgf) return;

  const auto& bgf = asset->bgf;
  for (const auto& c : bgf.contracts) {
    if (c.element_index >= bgf.elements.size()) continue;
    ContractKind kind = ContractKind::kUnknown;
    std::string cname;
    for (const auto& token : c.entries) {
      const ContractKind k = classify_contract(token);
      if (k != ContractKind::kUnknown) {
        kind = k;
        cname = token;
        break;
      }
    }
    if (kind == ContractKind::kUnknown) continue;

    ContractInstance inst{};
    inst.kind = kind;
    inst.owner_elem_idx = c.element_index;
    inst.contract_name = cname;
    inst.binding_key = cname;

    // Collect direct children of this contract owner in BGF order.
    for (size_t i = 0; i < bgf.elements.size(); ++i) {
      if (bgf.elements[i].parent_index == static_cast<int32_t>(c.element_index)) {
        inst.child_elems.push_back(static_cast<uint32_t>(i));
      }
    }
    inst.item_count = static_cast<int>(inst.child_elems.size());
    if (!inst.child_elems.empty()) {
      inst.visible_slots = static_cast<int>(inst.child_elems.size());
      if (const auto* e0 = scene.element(inst.child_elems[0])) {
        inst.base_origin[0] = e0->pos[0];
        inst.base_origin[1] = e0->pos[1];
        inst.has_base_origin = true;
      }
    }

    // Infer spacing & axis from first two children if present.
    if (inst.child_elems.size() >= 2u) {
      const auto* e0 = scene.element(inst.child_elems[0]);
      const auto* e1 = scene.element(inst.child_elems[1]);
      if (e0 && e1) {
        const float dx = e1->pos[0] - e0->pos[0];
        const float dy = e1->pos[1] - e0->pos[1];
        if (std::fabs(dx) > std::fabs(dy)) {
          inst.axis = StackerAxis::kHorizontal;
          inst.spacing_px = (std::fabs(dx) > 1.0f) ? dx : 160.0f;
        } else {
          inst.axis = StackerAxis::kVertical;
          inst.spacing_px = (std::fabs(dy) > 1.0f) ? dy : -48.0f;
        }
      }
    }
    contracts_.push_back(std::move(inst));
  }

  // Pair SUPER_STACKER_LINKAGE to first SUPER_STACKER if unlinked.
  const auto* primary_stacker = find_first(ContractKind::kSuperStacker);
  if (primary_stacker) {
    for (auto& c : contracts_) {
      if (c.kind == ContractKind::kSuperStackerLinkage) {
        c.linked_target_elem = primary_stacker->owner_elem_idx;
      }
    }
  }
}

ContractInstance* AnarkContractEngine::find_by_element(uint32_t owner_elem_idx) {
  for (auto& c : contracts_) {
    if (c.owner_elem_idx == owner_elem_idx) return &c;
  }
  return nullptr;
}

ContractInstance* AnarkContractEngine::find_first(ContractKind kind) {
  for (auto& c : contracts_) {
    if (c.kind == kind) return &c;
  }
  return nullptr;
}

bool AnarkContractEngine::set_focus(AnarkSceneInstance& scene, uint32_t owner_elem_idx, int index) {
  auto* c = find_by_element(owner_elem_idx);
  if (!c || c->item_count <= 0) return false;
  const int clamped = std::clamp(index, 0, c->item_count - 1);
  if (clamped == c->focus_index && !c->child_elems.empty()) {
    const int local = clamped - c->scroll_offset;
    if (local >= 0 && static_cast<size_t>(local) < c->child_elems.size()) {
      scene.goto_slide_by_name(c->child_elems[static_cast<size_t>(local)], "FOCUS");
    }
    return true;
  }
  c->focus_index = clamped;
  if (c->visible_slots > 0) {
    if (c->focus_index < c->scroll_offset) c->scroll_offset = c->focus_index;
    if (c->focus_index >= c->scroll_offset + c->visible_slots) {
      c->scroll_offset = c->focus_index - c->visible_slots + 1;
    }
  }
  for (size_t i = 0; i < c->child_elems.size(); ++i) {
    const uint32_t child = c->child_elems[i];
    const int logical_idx = c->scroll_offset + static_cast<int>(i);
    if (logical_idx == c->focus_index) {
      if (!scene.goto_slide_by_name(child, "FOCUS")) scene.goto_slide_by_name(child, "HIGHLIGHT");
      scene.fire_event(child, event_hash::kOnFocus);
    } else {
      if (!scene.goto_slide_by_name(child, "BLUR")) scene.goto_slide_by_name(child, "UNHIGHLIGHT");
      scene.fire_event(child, event_hash::kOnBlur);
    }
  }
  return true;
}

bool AnarkContractEngine::move_focus(AnarkSceneInstance& scene, uint32_t owner_elem_idx, int delta) {
  auto* c = find_by_element(owner_elem_idx);
  if (!c || c->item_count <= 0) return false;
  int next = c->focus_index + delta;
  if (c->wrap_navigation) {
    next = ((next % c->item_count) + c->item_count) % c->item_count;
  } else {
    next = std::clamp(next, 0, c->item_count - 1);
  }
  return set_focus(scene, owner_elem_idx, next);
}

bool AnarkContractEngine::activate_focused(AnarkSceneInstance& scene, uint32_t owner_elem_idx) {
  auto* c = find_by_element(owner_elem_idx);
  if (!c || c->child_elems.empty()) return false;
  const int local = c->focus_index - c->scroll_offset;
  if (local < 0 || static_cast<size_t>(local) >= c->child_elems.size()) return false;
  const uint32_t child = c->child_elems[static_cast<size_t>(local)];
  scene.goto_slide_by_name(child, "SELECT");
  scene.fire_event(child, event_hash::kOnSelect);
  return true;
}

bool AnarkContractEngine::set_progress(AnarkSceneInstance& scene, uint32_t owner_elem_idx, float norm_01) {
  auto* c = find_by_element(owner_elem_idx);
  if (!c) return false;
  c->value_norm = std::clamp(norm_01, 0.0f, 1.0f);
  apply_progress_layout(scene, *c);
  return true;
}

bool AnarkContractEngine::step_spinner(AnarkSceneInstance& scene, uint32_t owner_elem_idx, int delta) {
  auto* c = find_by_element(owner_elem_idx);
  if (!c || c->item_count <= 0) return false;
  c->focus_index = ((c->focus_index + delta) % c->item_count + c->item_count) % c->item_count;
  scene.goto_slide_by_name(owner_elem_idx, delta >= 0 ? "NEXT" : "PREV");
  return true;
}

bool AnarkContractEngine::step_slider(AnarkSceneInstance& scene, uint32_t owner_elem_idx, int steps) {
  auto* c = find_by_element(owner_elem_idx);
  if (!c) return false;
  return set_progress(scene, owner_elem_idx, c->value_norm + static_cast<float>(steps) * c->step_norm);
}

void AnarkContractEngine::push_notification(NotificationEntry entry) {
  notifications_.push_back(std::move(entry));
}

const NotificationEntry* AnarkContractEngine::active_notification() const {
  return notifications_.empty() ? nullptr : &notifications_.front();
}

void AnarkContractEngine::apply_stacker_layout(AnarkSceneInstance& scene, ContractInstance& c, const Ui4ViewModel* vm) {
  const std::vector<Ui4ListItem>* items = vm ? vm->find_list(c.binding_key) : nullptr;
  if (items) c.item_count = static_cast<int>(items->size());
  if (c.child_elems.empty()) return;

  if (!c.has_base_origin) {
    if (const auto* first_el = scene.element(c.child_elems[0])) {
      c.base_origin[0] = first_el->pos[0];
      c.base_origin[1] = first_el->pos[1];
      c.has_base_origin = true;
    }
  }
  const float origin_x = c.base_origin[0];
  const float origin_y = c.base_origin[1];

  for (size_t slot = 0; slot < c.child_elems.size(); ++slot) {
    auto* el = scene.mutable_element(c.child_elems[slot]);
    if (!el) continue;
    const int idx = c.scroll_offset + static_cast<int>(slot);
    const bool in_range = (idx >= 0 && idx < c.item_count);
    el->active = in_range;
    if (!in_range) continue;

    if (c.axis == StackerAxis::kHorizontal) {
      el->pos[0] = origin_x + static_cast<float>(slot) * c.spacing_px;
    } else {
      el->pos[1] = origin_y + static_cast<float>(slot) * c.spacing_px;
    }
    if (items) {
      const auto& item = (*items)[static_cast<size_t>(idx)];
      el->text_string = item.label;
      el->texture_override = item.icon_texture;
      if (item.locked) {
        scene.goto_slide_by_name(c.child_elems[slot], "LOCKED");
      } else if (!item.enabled) {
        scene.goto_slide_by_name(c.child_elems[slot], "DISABLED");
      } else if (idx == c.focus_index) {
        if (!scene.goto_slide_by_name(c.child_elems[slot], "FOCUS")) {
          scene.goto_slide_by_name(c.child_elems[slot], "HIGHLIGHT");
        }
      } else {
        if (!scene.goto_slide_by_name(c.child_elems[slot], "BLUR")) {
          scene.goto_slide_by_name(c.child_elems[slot], "UNHIGHLIGHT");
        }
      }
    }
  }
}

void AnarkContractEngine::apply_progress_layout(AnarkSceneInstance& scene, const ContractInstance& c) {
  if (auto* owner = scene.mutable_element(c.owner_elem_idx)) {
    if (c.kind == ContractKind::kProgressBar || c.kind == ContractKind::kSlider) {
      owner->scale[0] = std::max(0.001f, c.value_norm);
    } else if (c.kind == ContractKind::kScrollBar && !c.child_elems.empty()) {
      if (auto* thumb = scene.mutable_element(c.child_elems[0])) {
        thumb->pos[1] = -c.value_norm * c.spacing_px;
      }
    }
  }
}

void AnarkContractEngine::sync_linkage(AnarkSceneInstance& scene, const ContractInstance& link) {
  const auto* src = find_by_element(link.linked_target_elem);
  if (!src || src->item_count <= 1) return;
  const float norm = static_cast<float>(src->focus_index) / static_cast<float>(src->item_count - 1);
  // Prefer scrollbar owned by the linkage element itself; otherwise fall back to first scrollbar.
  for (auto& c : contracts_) {
    if (c.kind == ContractKind::kScrollBar && c.owner_elem_idx == link.owner_elem_idx) {
      c.value_norm = norm;
      apply_progress_layout(scene, c);
      return;
    }
  }
  if (auto* sb = find_first(ContractKind::kScrollBar)) {
    sb->value_norm = norm;
    apply_progress_layout(scene, *sb);
  }
}

void AnarkContractEngine::update(AnarkSceneInstance& scene, const Ui4ViewModel* vm, float dt_sec) {
  for (auto& c : contracts_) {
    switch (c.kind) {
      case ContractKind::kSuperStacker:
      case ContractKind::kList:
        apply_stacker_layout(scene, c, vm);
        break;
      case ContractKind::kProgressBar:
      case ContractKind::kSlider:
        if (vm) c.value_norm = std::clamp(vm->find_number(c.binding_key, c.value_norm), 0.0f, 1.0f);
        apply_progress_layout(scene, c);
        break;
      case ContractKind::kScrollBar:
        apply_progress_layout(scene, c);
        break;
      case ContractKind::kSuperStackerLinkage:
        sync_linkage(scene, c);
        break;
      case ContractKind::kHudCombinedNotification:
        if (!notifications_.empty()) {
          auto& front = notifications_.front();
          front.elapsed_sec += std::max(0.0f, dt_sec);
          if (auto* el = scene.mutable_element(c.owner_elem_idx)) {
            el->active = true;
            el->text_string = front.title;
          }
          if (front.elapsed_sec >= front.duration_sec) {
            scene.goto_slide_by_name(c.owner_elem_idx, "OUTRO");
            notifications_.pop_front();
          }
        }
        break;
      default:
        break;
    }
  }
}

}  // namespace shift::ui::v4
