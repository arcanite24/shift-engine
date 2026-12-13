#include "ui/ui4_screen_stack.h"

#include <algorithm>

namespace carview {

void Ui4ScreenStack::clear() {
  layers_.clear();
}

void Ui4ScreenStack::push(Ui4ScreenLayer layer) {
  if (!layer.id.empty()) {
    (void)pop_id(layer.id);
  }
  layers_.push_back(std::move(layer));
}

bool Ui4ScreenStack::pop() {
  if (layers_.empty()) return false;
  layers_.pop_back();
  return true;
}

bool Ui4ScreenStack::pop_id(std::string_view id) {
  const auto it = std::find_if(layers_.begin(), layers_.end(), [&](const Ui4ScreenLayer& l) { return l.id == id; });
  if (it == layers_.end()) return false;
  layers_.erase(it);
  return true;
}

const Ui4ScreenLayer* Ui4ScreenStack::top() const {
  return layers_.empty() ? nullptr : &layers_.back();
}

Ui4ScreenLayer* Ui4ScreenStack::find(std::string_view id) {
  for (auto& l : layers_) {
    if (l.id == id) return &l;
  }
  return nullptr;
}

const Ui4ScreenLayer* Ui4ScreenStack::find(std::string_view id) const {
  for (const auto& l : layers_) {
    if (l.id == id) return &l;
  }
  return nullptr;
}

const Ui4ScreenLayer* Ui4ScreenStack::input_owner() const {
  for (auto it = layers_.rbegin(); it != layers_.rend(); ++it) {
    if (it->blocks_input) return &(*it);
  }
  return nullptr;
}

const Ui4ScreenLayer* Ui4ScreenStack::footer_owner() const {
  for (auto it = layers_.rbegin(); it != layers_.rend(); ++it) {
    if (it->owns_footer) return &(*it);
    if (it->suppresses_footer_below) return nullptr;
  }
  return nullptr;
}

bool Ui4ScreenStack::should_draw_footer(std::string_view layer_id) const {
  const Ui4ScreenLayer* owner = footer_owner();
  return owner != nullptr && owner->id == layer_id;
}

void Ui4ScreenStack::set_layer_work_ready(std::string_view id, bool ready) {
  if (Ui4ScreenLayer* layer = find(id)) {
    layer->work_ready = ready;
  }
}

std::vector<std::string> Ui4ScreenStack::advance(double dt_s) {
  const double dt = std::max(0.0, dt_s);
  std::vector<std::string> completed;
  for (auto& l : layers_) {
    l.elapsed_s += dt;
  }
  auto it = layers_.begin();
  while (it != layers_.end()) {
    if (it->kind == Ui4LayerKind::kLoading && it->work_ready && it->elapsed_s >= it->min_display_s) {
      completed.push_back(it->id);
      it = layers_.erase(it);
    } else {
      ++it;
    }
  }
  return completed;
}

bool Ui4ScreenStack::has_active_loading() const {
  for (const auto& l : layers_) {
    if (l.kind == Ui4LayerKind::kLoading) return true;
  }
  return false;
}

void Ui4WorkTransition::begin(double min_floor_s) {
  active = true;
  work_executed = false;
  work_ready = false;
  frames_presented = 0u;
  elapsed_s = 0.0;
  min_display_s = std::max(0.0, min_floor_s);
}

void Ui4WorkTransition::reset() {
  active = false;
  work_executed = false;
  work_ready = false;
  frames_presented = 0u;
  elapsed_s = 0.0;
}

void Ui4WorkTransition::mark_work_done() {
  work_executed = true;
  work_ready = true;
}

bool Ui4WorkTransition::step(double dt_s) {
  if (!active) return false;
  ++frames_presented;
  elapsed_s += std::max(0.0, dt_s);
  if (work_ready && elapsed_s >= min_display_s) {
    active = false;
    return true;
  }
  return false;
}

}  // namespace carview
