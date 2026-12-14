#include "shift/ui/ui4_director.h"

#include <algorithm>

namespace shift::ui::v4 {

void Ui4SceneDirector::set_title_id(std::string title_id) {
  title_id_ = std::move(title_id);
}

void Ui4SceneDirector::set_viewport(float width, float height, float safe_zone, float hud_scale, bool lock_16_9) {
  aspect_ = AspectLayout::compute(width, height, safe_zone, hud_scale, lock_16_9);
}

void Ui4SceneDirector::set_hdr_paper_white_nits(float nits) {
  hdr_cal_.paper_white_nits = HdrUiCalibration::clamp_paper_white_nits(nits);
}

DirectorScreenSlot* Ui4SceneDirector::layer_slot(DirectorLayer layer) {
  const size_t idx = static_cast<size_t>(layer);
  return idx < slots_.size() ? &slots_[idx] : nullptr;
}

const DirectorScreenSlot* Ui4SceneDirector::layer_slot(DirectorLayer layer) const {
  const size_t idx = static_cast<size_t>(layer);
  return idx < slots_.size() ? &slots_[idx] : nullptr;
}

void Ui4SceneDirector::activate_slot(DirectorScreenSlot& slot, std::string screen_id,
                                     std::shared_ptr<const AnarkSceneV4> asset, bool use_backdrop_blur,
                                     BackdropOverlayKind backdrop_kind, bool restore_focus, int focus_idx) {
  slot.screen_id = std::move(screen_id);
  slot.use_backdrop_blur = use_backdrop_blur;
  slot.backdrop_kind = backdrop_kind;
  slot.ready_to_dismiss = false;
  slot.phase_elapsed_sec = 0.0f;
  slot.visible_elapsed_sec = 0.0f;
  slot.visible = (asset != nullptr);
  if (!asset) {
    slot.phase = ScreenPhase::kIdle;
    return;
  }

  // Trigger ResPack epoch switch when ui_show_screens.xml maps this state to a resource package.
  if (const auto* st = show_screens_.find_state(slot.screen_id); st && !st->resource_package.empty()) {
    respack_.set_loaded_package(st->resource_package);
  }

  slot.instance.init(slot.screen_id, std::move(asset));
  slot.contracts.bind_scene(slot.instance);
  slot.behaviors.bind_scene(slot.instance);
  slot.min_slide_sec = slot.instance.read_float_attr("FLOAT_MIN_SECONDS_PER_SLIDE", 0.0f);
  slot.transition_sec = slot.instance.read_float_attr("FLOAT_SECONDS_PER_TRANSITION", 0.0f);

  // Enter INTRO slide if the root component defines one; otherwise jump to SHOWN/ACTIVE.
  if (slot.instance.element_count() > 0u && slot.instance.goto_slide_by_name(0u, "INTRO")) {
    slot.phase = ScreenPhase::kIntro;
  } else {
    if (slot.instance.element_count() > 0u) slot.instance.goto_slide_by_name(0u, "SHOWN");
    slot.phase = ScreenPhase::kActive;
  }

  if (restore_focus) {
    if (auto* stacker = slot.contracts.find_first(ContractKind::kSuperStacker)) {
      slot.contracts.set_focus(slot.instance, stacker->owner_elem_idx, focus_idx);
    }
  }
}

bool Ui4SceneDirector::mount_layer(DirectorLayer layer, std::string screen_id,
                                   std::shared_ptr<const AnarkSceneV4> asset, bool use_backdrop_blur,
                                   BackdropOverlayKind backdrop_kind) {
  auto* slot = layer_slot(layer);
  if (!slot || !asset) return false;
  slot->layer = layer;
  pending_[static_cast<size_t>(layer)].active = false;
  activate_slot(*slot, std::move(screen_id), std::move(asset), use_backdrop_blur, backdrop_kind, false, 0);
  return true;
}

void Ui4SceneDirector::begin_outro(DirectorScreenSlot& slot) {
  slot.phase = ScreenPhase::kOutro;
  slot.phase_elapsed_sec = 0.0f;
  if (slot.instance.element_count() > 0u) {
    if (!slot.instance.goto_slide_by_name(0u, "OUTRO")) {
      slot.instance.goto_slide_by_name(0u, "HIDE");
    }
  }
}

bool Ui4SceneDirector::transition_layer(DirectorLayer layer, std::string next_screen_id,
                                        std::shared_ptr<const AnarkSceneV4> next_asset, bool use_backdrop_blur,
                                        BackdropOverlayKind backdrop_kind) {
  auto* slot = layer_slot(layer);
  if (!slot) return false;
  slot->layer = layer;
  if (!slot->visible || !slot->instance.asset()) {
    return mount_layer(layer, std::move(next_screen_id), std::move(next_asset), use_backdrop_blur, backdrop_kind);
  }

  auto& p = pending_[static_cast<size_t>(layer)];
  p.active = true;
  p.layer = layer;
  p.next_screen_id = std::move(next_screen_id);
  p.next_asset = std::move(next_asset);
  p.next_use_backdrop_blur = use_backdrop_blur;
  p.next_backdrop_kind = backdrop_kind;
  p.restore_saved_focus = false;
  p.restore_focus_index = 0;

  begin_outro(*slot);
  finish_transition_if_ready(layer);
  return true;
}

bool Ui4SceneDirector::push_screen(std::string screen_id, std::shared_ptr<const AnarkSceneV4> asset,
                                   bool use_backdrop_blur, BackdropOverlayKind backdrop_kind) {
  auto* base = layer_slot(DirectorLayer::kScreenBase);
  if (!base || !asset) return false;
  if (base->visible && base->instance.asset()) {
    int saved_focus = 0;
    if (const auto* stacker = base->contracts.find_first(ContractKind::kSuperStacker)) {
      saved_focus = stacker->focus_index;
    }
    stack_.push_back(
        {base->screen_id, base->instance.asset_shared(), saved_focus, base->use_backdrop_blur, base->backdrop_kind});
  }
  return transition_layer(DirectorLayer::kScreenBase, std::move(screen_id), std::move(asset), use_backdrop_blur,
                          backdrop_kind);
}

bool Ui4SceneDirector::pop_screen() {
  if (stack_.empty()) {
    dismiss_layer(DirectorLayer::kScreenBase, false);
    return false;
  }
  StackFrame prev = std::move(stack_.back());
  stack_.pop_back();
  auto* base = layer_slot(DirectorLayer::kScreenBase);
  if (!base) return false;
  auto& p = pending_[static_cast<size_t>(DirectorLayer::kScreenBase)];
  p.active = true;
  p.layer = DirectorLayer::kScreenBase;
  p.next_screen_id = std::move(prev.screen_id);
  p.next_asset = std::move(prev.asset);
  p.next_use_backdrop_blur = prev.use_backdrop_blur;
  p.next_backdrop_kind = prev.backdrop_kind;
  p.restore_saved_focus = true;
  p.restore_focus_index = prev.saved_focus;
  begin_outro(*base);
  finish_transition_if_ready(DirectorLayer::kScreenBase);
  return true;
}

void Ui4SceneDirector::dismiss_layer(DirectorLayer layer, bool immediate) {
  auto* slot = layer_slot(layer);
  if (!slot || !slot->visible) return;
  auto& p = pending_[static_cast<size_t>(layer)];
  if (immediate) {
    p.active = false;
    slot->visible = false;
    slot->phase = ScreenPhase::kIdle;
    return;
  }
  p.active = true;
  p.layer = layer;
  p.next_screen_id.clear();
  p.next_asset.reset();
  begin_outro(*slot);
  finish_transition_if_ready(layer);
}

void Ui4SceneDirector::set_loading_ready(bool ready) {
  if (auto* load = layer_slot(DirectorLayer::kLoadingCurtain)) {
    load->ready_to_dismiss = ready;
  }
}

void Ui4SceneDirector::finish_transition_if_ready(DirectorLayer layer) {
  const size_t idx = static_cast<size_t>(layer);
  auto& slot = slots_[idx];
  auto& p = pending_[idx];
  if (!p.active || slot.phase != ScreenPhase::kOutro) return;
  const bool slide_done = (slot.instance.element_count() == 0u) || slot.instance.is_slide_finished(0u);
  const bool time_done = (slot.phase_elapsed_sec >= slot.transition_sec);
  if (!slide_done || !time_done) return;

  PendingTransition done = std::move(p);
  p.active = false;
  if (done.next_asset) {
    activate_slot(slot, std::move(done.next_screen_id), std::move(done.next_asset), done.next_use_backdrop_blur,
                  done.next_backdrop_kind, done.restore_saved_focus, done.restore_focus_index);
  } else {
    slot.visible = false;
    slot.phase = ScreenPhase::kIdle;
  }
}

void Ui4SceneDirector::tick(float dt_sec, const Ui4ViewModel* vm) {
  const float dt = std::max(0.0f, dt_sec);
  for (size_t i = 0; i < slots_.size(); ++i) {
    auto& slot = slots_[i];
    if (!slot.visible || !slot.instance.asset()) continue;

    slot.phase_elapsed_sec += dt;
    slot.visible_elapsed_sec += dt;
    slot.contracts.update(slot.instance, vm, dt);
    slot.instance.tick(dt, &audio_config_);
    slot.behaviors.apply(slot.instance, vm, &prompt_glyphs_);

    auto cues = slot.instance.drain_audio_events();
    pending_audio_.insert(pending_audio_.end(), std::make_move_iterator(cues.begin()),
                          std::make_move_iterator(cues.end()));

    if (slot.phase == ScreenPhase::kIntro && slot.instance.is_slide_finished(0u)) {
      slot.phase = ScreenPhase::kActive;
      slot.phase_elapsed_sec = 0.0f;
      slot.instance.goto_slide_by_name(0u, "SHOWN");
    } else if (i == static_cast<size_t>(DirectorLayer::kLoadingCurtain) && slot.phase == ScreenPhase::kActive &&
               slot.ready_to_dismiss && slot.phase_elapsed_sec >= slot.min_slide_sec) {
      dismiss_layer(DirectorLayer::kLoadingCurtain, false);
    } else if (slot.phase == ScreenPhase::kOutro) {
      finish_transition_if_ready(static_cast<DirectorLayer>(i));
    }
  }
}

void Ui4SceneDirector::emit_draw_list(const Ui4ViewModel* vm, Ui4DrawList& out) const {
  out.clear();
  out.aspect = aspect_;
  out.paper_white_nits = hdr_cal_.paper_white_nits;

  for (size_t i = 0; i < slots_.size(); ++i) {
    const auto& slot = slots_[i];
    if (!slot.visible || !slot.instance.asset()) continue;
    if (slot.use_backdrop_blur) {
      const auto prof = backdrop_blur_profile(title_id_, slot.backdrop_kind);
      const bool entering = (slot.phase != ScreenPhase::kOutro);
      const float elapsed = entering ? slot.visible_elapsed_sec : slot.phase_elapsed_sec;
      out.backdrop = prof;
      out.backdrop_alpha = prof.fade_alpha(elapsed, entering);
      out.has_backdrop_blur = (out.backdrop_alpha > 1e-3f);
    }
    slot.instance.emit_draw_list(aspect_, vm, &prompt_glyphs_, out);
  }
}

std::vector<Ui4AudioEvent> Ui4SceneDirector::drain_audio_events() {
  std::vector<Ui4AudioEvent> out;
  out.swap(pending_audio_);
  return out;
}

}  // namespace shift::ui::v4
