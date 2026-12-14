#include "shift/ui/anark_contracts.h"

#include "shift/core/string_utils.h"

namespace shift::ui::v4 {
namespace {

PromptGlyphFamily to_markup_family(PromptFamily f) {
  switch (f) {
    case PromptFamily::kPlayStation:
      return PromptGlyphFamily::kPlayStation;
    case PromptFamily::kSteamDeck:
      return PromptGlyphFamily::kSteamDeck;
    case PromptFamily::kKeyboard:
      return PromptGlyphFamily::kKeyboard;
    default:
      return PromptGlyphFamily::kXbox360;
  }
}

std::string resolve_bound_text(std::string_view raw, const Ui4ViewModel& vm, const PromptGlyphMapper* glyphs) {
  const auto doc = parse_rich_str_markup(raw, {}, to_markup_family(vm.prompt_family()));
  if (!glyphs || doc.prompt_glyph_count <= 0) return doc.plain_text;
  std::string rendered;
  for (const auto& span : doc.spans) {
    if (span.is_prompt_glyph) {
      rendered += glyphs->resolve(span.prompt_token, vm.prompt_family(), vm.title_id()).bracketed;
    } else {
      rendered += span.text;
    }
  }
  return rendered;
}

}  // namespace

void AnarkBehaviorRunner::clear() {
  bindings_.clear();
}

void AnarkBehaviorRunner::bind_scene(const AnarkSceneInstance& scene) {
  bindings_.clear();
  const AnarkSceneV4* asset = scene.asset();
  if (!asset || !asset->has_bgf) return;

  const auto& bgf = asset->bgf;
  for (size_t i = 0; i < bgf.elements.size(); ++i) {
    const auto& el = bgf.elements[i];
    std::string script_name;
    std::string data_key;
    for (const auto& pv : el.properties) {
      if (pv.type != ValueType::kString || pv.str_value.empty()) continue;
      if (shift::core::icontains_ascii(pv.str_value, "eventfire.lua")) {
        script_name = pv.str_value;
      } else if (shift::core::icontains_ascii(pv.str_value, "databoundtext.lua")) {
        script_name = pv.str_value;
      } else if (shift::core::icontains_ascii(pv.str_value, "localizable.lua")) {
        script_name = pv.str_value;
      } else if (shift::core::icontains_ascii(pv.str_value, "behavior.lua") && script_name.empty()) {
        script_name = pv.str_value;
      } else if (pv.is_custom && data_key.empty()) {
        data_key = pv.str_value;
      }
    }
    if (script_name.empty()) continue;

    Binding b{};
    b.elem_idx = static_cast<uint32_t>(i);
    b.key = data_key;
    if (shift::core::icontains_ascii(script_name, "eventfire")) {
      b.kind = BehaviorKind::kEventFire;
      b.event_name = data_key.empty() ? "onSlideEnter" : data_key;
    } else if (shift::core::icontains_ascii(script_name, "databoundtext")) {
      b.kind = BehaviorKind::kDataBoundText;
    } else if (shift::core::icontains_ascii(script_name, "localizable")) {
      b.kind = BehaviorKind::kLocalizable;
    } else {
      b.kind = BehaviorKind::kGeneric;
    }
    bindings_.push_back(std::move(b));
  }
}

void AnarkBehaviorRunner::apply(AnarkSceneInstance& scene, const Ui4ViewModel* vm, const PromptGlyphMapper* glyphs) {
  const auto& entered = scene.last_frame_lists().slide_enter;
  for (const auto& b : bindings_) {
    auto* st = scene.mutable_element(b.elem_idx);
    if (!st) continue;

    if (b.kind == BehaviorKind::kDataBoundText && vm) {
      std::string raw;
      if (!b.key.empty()) {
        if (const auto* bound = vm->find_text(b.key)) raw = *bound;
      }
      if (raw.empty()) raw = st->text_string;
      if (!raw.empty()) st->text_string = resolve_bound_text(raw, *vm, glyphs);
    } else if (b.kind == BehaviorKind::kLocalizable && vm) {
      const std::string& src = b.key.empty() ? st->text_string : b.key;
      if (!src.empty()) st->text_string = vm->localize(src);
    } else if (b.kind == BehaviorKind::kEventFire) {
      for (uint32_t entered_elem : entered) {
        if (entered_elem == b.elem_idx) {
          scene.fire_event(b.elem_idx, hash31(b.event_name));
          break;
        }
      }
    }
  }
}

}  // namespace shift::ui::v4
