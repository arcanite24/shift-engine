#include "shift/ui/anark_evaluator.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "shift/core/string_utils.h"

namespace shift::ui::v4 {

bool AnarkSceneInstance::init(std::string scene_name, std::shared_ptr<const AnarkSceneV4> asset) {
  scene_name_ = std::move(scene_name);
  asset_ = std::move(asset);
  states_.clear();
  live_curves_.clear();
  owner_slides_.clear();
  native_to_elem_.clear();
  fbf_obj_index_.clear();
  model_materials_.clear();
  material_textures_.clear();
  cmd_queue_.clear();
  frame_lists_.clear();
  pending_audio_slide_enters_.clear();
  pending_audio_.clear();

  if (!asset_) return false;

  if (asset_->has_fbf) {
    for (size_t i = 0; i < asset_->fbf.objects.size(); ++i) {
      const auto& o = asset_->fbf.objects[i];
      fbf_obj_index_[o.object_id] = static_cast<int>(i);
      if (o.kind == 5u && o.material.owner_model_id != 0u) {
        model_materials_[o.material.owner_model_id].push_back(static_cast<int>(i));
      } else if (o.kind == 7u && o.texture.owner_material_id != 0u) {
        material_textures_[o.texture.owner_material_id].push_back(static_cast<int>(i));
      }
    }
  }

  const size_t elem_count = asset_->has_bgf ? asset_->bgf.elements.size() : asset_->bsg.nodes.size();
  states_.resize(elem_count);
  owner_slides_.resize(elem_count);

  if (asset_->has_bgf) {
    live_curves_ = asset_->bgf.curves;
    for (size_t i = 0; i < asset_->bgf.elements.size(); ++i) {
      const auto& el = asset_->bgf.elements[i];
      states_[i].active = el.initially_active;
      if (el.native_id != 0u) native_to_elem_[el.native_id] = static_cast<uint32_t>(i);
    }
    for (size_t s = 0; s < asset_->bgf.slides.size(); ++s) {
      const uint32_t owner = asset_->bgf.slides[s].owner_elem_idx;
      if (owner < owner_slides_.size()) {
        owner_slides_[owner].push_back(static_cast<int>(s));
        states_[owner].owns_slides = true;
      }
    }
  }

  // Seed rest transforms & text defaults from BSG + FBF FIRST, then apply BGF element
  // rest properties on top so BGF positions/pivots/scales/camera params override stale BSG data.
  if (asset_->has_bsg) {
    for (size_t i = 0; i < asset_->bsg.nodes.size(); ++i) {
      const auto& bn = asset_->bsg.nodes[i];
      uint32_t idx = static_cast<uint32_t>(i);
      if (asset_->has_bgf) {
        const auto it = native_to_elem_.find(bn.object_id);
        if (it == native_to_elem_.end()) continue;
        idx = it->second;
      }
      if (idx >= states_.size()) continue;
      auto& st = states_[idx];
      st.pos = bn.pos;
      st.rot = bn.rot;
      st.scale = bn.scale;
      st.pivot = bn.pivot;
      st.opacity = bn.opacity;
      if (const auto oit = fbf_obj_index_.find(bn.object_id); oit != fbf_obj_index_.end()) {
        const auto& obj = asset_->fbf.objects[static_cast<size_t>(oit->second)];
        if (obj.kind == 1u && st.text_string.empty()) st.text_string = obj.text.default_text;
      }
    }
  }

  if (asset_->has_bgf) {
    for (size_t i = 0; i < asset_->bgf.elements.size(); ++i) {
      for (const auto& pv : asset_->bgf.elements[i].properties) apply_property(static_cast<uint32_t>(i), pv);
    }
  }
  return true;
}

void AnarkSceneInstance::apply_property(uint32_t elem_idx, const PropertyValue& pv) {
  if (elem_idx >= states_.size()) return;
  auto& st = states_[elem_idx];
  switch (pv.attr_hash) {
    case prop_hash::kStartTime:
      st.start_time_ms = pv.as_int();
      break;
    case prop_hash::kEndTime:
      st.end_time_ms = pv.as_int();
      break;
    case prop_hash::kTimeOffset:
      st.time_offset_ms = pv.as_int();
      break;
    case prop_hash::kEyeball:
      st.eyeball = pv.as_bool();
      break;
    case prop_hash::kOrthographic:
      st.cam_orthographic = (pv.type == ValueType::kFloat) ? (pv.as_float() != 0.0f) : pv.as_bool();
      break;
    case prop_hash::kFov: {
      const float fv = pv.as_number();
      if (fv > 1.0f && fv < 179.0f) st.cam_fov_deg = fv;
      break;
    }
    case prop_hash::kClipNear: {
      const float cn = pv.as_number();
      if (cn > 0.0f) st.cam_clip_near = cn;
      break;
    }
    case prop_hash::kClipFar: {
      const float cf = pv.as_number();
      if (cf > 0.0f) st.cam_clip_far = cf;
      break;
    }
    case prop_hash::kTextString:
      st.text_string = pv.str_value;
      break;
    default:
      apply_numeric_attr(elem_idx, pv.attr_hash, pv.as_number());
      break;
  }
}

void AnarkSceneInstance::apply_numeric_attr(uint32_t elem_idx, uint32_t attr_hash, float value) {
  if (elem_idx >= states_.size()) return;
  auto& st = states_[elem_idx];
  switch (attr_hash) {
    case prop_hash::kOpacity:
      st.opacity = std::clamp(value * 0.01f, 0.0f, 1.0f);
      break;
    case prop_hash::kPosX:
      st.pos[0] = value;
      break;
    case prop_hash::kPosY:
      st.pos[1] = value;
      break;
    case prop_hash::kPosZ:
      st.pos[2] = value;
      break;
    case prop_hash::kRotX:
      st.rot[0] = value;
      break;
    case prop_hash::kRotY:
      st.rot[1] = value;
      break;
    case prop_hash::kRotZ:
      st.rot[2] = value;
      break;
    case prop_hash::kScaleX:
      st.scale[0] = value;
      break;
    case prop_hash::kScaleY:
      st.scale[1] = value;
      break;
    case prop_hash::kScaleZ:
      st.scale[2] = value;
      break;
    case prop_hash::kPivotX:
      st.pivot[0] = value;
      break;
    case prop_hash::kPivotY:
      st.pivot[1] = value;
      break;
    case prop_hash::kPivotZ:
      st.pivot[2] = value;
      break;
    case prop_hash::kDiffuseR:
      st.diffuse[0] = std::clamp(value / 255.0f, 0.0f, 1.0f);
      break;
    case prop_hash::kDiffuseG:
      st.diffuse[1] = std::clamp(value / 255.0f, 0.0f, 1.0f);
      break;
    case prop_hash::kDiffuseB:
      st.diffuse[2] = std::clamp(value / 255.0f, 0.0f, 1.0f);
      break;
    case prop_hash::kDiffuseA:
      st.diffuse[3] = std::clamp(value / 255.0f, 0.0f, 1.0f);
      break;
    case prop_hash::kTextColorR:
      st.text_color[0] = std::clamp(value / 255.0f, 0.0f, 1.0f);
      break;
    case prop_hash::kTextColorG:
      st.text_color[1] = std::clamp(value / 255.0f, 0.0f, 1.0f);
      break;
    case prop_hash::kTextColorB:
      st.text_color[2] = std::clamp(value / 255.0f, 0.0f, 1.0f);
      break;
    case prop_hash::kTextColorA:
      st.text_color[3] = std::clamp(value / 255.0f, 0.0f, 1.0f);
      break;
    case prop_hash::kUvPosU:
      st.uv_pos_u = value;
      break;
    case prop_hash::kUvPosV:
      st.uv_pos_v = value;
      break;
    case prop_hash::kUvScaleU:
      st.uv_scale_u = value;
      break;
    case prop_hash::kUvScaleV:
      st.uv_scale_v = value;
      break;
    case prop_hash::kUvRot:
      st.uv_rot = value;
      break;
    case prop_hash::kFov:
      if (value > 1.0f && value < 179.0f) st.cam_fov_deg = value;
      break;
    case prop_hash::kClipNear:
      if (value > 0.0f) st.cam_clip_near = value;
      break;
    case prop_hash::kClipFar:
      if (value > 0.0f) st.cam_clip_far = value;
      break;
    case prop_hash::kOrthographic:
      st.cam_orthographic = (value != 0.0f);
      break;
    default:
      break;
  }
}

float AnarkSceneInstance::read_numeric_attr(uint32_t elem_idx, uint32_t attr_hash) const {
  if (elem_idx >= states_.size()) return 0.0f;
  const auto& st = states_[elem_idx];
  switch (attr_hash) {
    case prop_hash::kOpacity:
      return st.opacity * 100.0f;
    case prop_hash::kPosX:
      return st.pos[0];
    case prop_hash::kPosY:
      return st.pos[1];
    case prop_hash::kPosZ:
      return st.pos[2];
    case prop_hash::kRotX:
      return st.rot[0];
    case prop_hash::kRotY:
      return st.rot[1];
    case prop_hash::kRotZ:
      return st.rot[2];
    case prop_hash::kScaleX:
      return st.scale[0];
    case prop_hash::kScaleY:
      return st.scale[1];
    case prop_hash::kScaleZ:
      return st.scale[2];
    case prop_hash::kDiffuseR:
      return st.diffuse[0] * 255.0f;
    case prop_hash::kDiffuseG:
      return st.diffuse[1] * 255.0f;
    case prop_hash::kDiffuseB:
      return st.diffuse[2] * 255.0f;
    case prop_hash::kDiffuseA:
      return st.diffuse[3] * 255.0f;
    case prop_hash::kFov:
      return st.cam_fov_deg;
    case prop_hash::kClipNear:
      return st.cam_clip_near;
    case prop_hash::kClipFar:
      return st.cam_clip_far;
    case prop_hash::kOrthographic:
      return st.cam_orthographic ? 1.0f : 0.0f;
    default:
      return 0.0f;
  }
}

void AnarkSceneInstance::apply_slide_tracks(uint32_t /*owner_elem_idx*/, int global_slide_idx, bool capture_dynamic) {
  if (!asset_ || global_slide_idx < 0 || static_cast<size_t>(global_slide_idx) >= asset_->bgf.slides.size()) return;
  const auto& sl = asset_->bgf.slides[static_cast<size_t>(global_slide_idx)];
  for (const auto& tr : sl.tracks) {
    if (tr.target_elem_idx >= states_.size()) continue;
    states_[tr.target_elem_idx].active = tr.active;
    for (const auto& ov : tr.overrides) apply_property(tr.target_elem_idx, ov);
    if (!capture_dynamic) continue;
    for (const auto& ref : tr.refs) {
      if (ref.ref_type == 0u && ref.enabled && ref.ref_index < live_curves_.size()) {
        auto& curve = live_curves_[ref.ref_index];
        if (curve.dynamic_start && curve.element_index < states_.size()) {
          restart_dynamic_curve_v4(curve, read_numeric_attr(curve.element_index, curve.attr_hash));
        }
      }
    }
  }
}

bool AnarkSceneInstance::goto_slide(uint32_t owner_elem_idx, int slide_local_idx, bool fire_exit) {
  if (owner_elem_idx >= owner_slides_.size()) return false;
  const auto& list = owner_slides_[owner_elem_idx];
  // Slide 0 is master; valid active slides are 1 <= idx < slideCount (or 0 if single-slide).
  const int min_idx = (list.size() > 1u) ? 1 : 0;
  if (slide_local_idx < min_idx || static_cast<size_t>(slide_local_idx) >= list.size()) return false;

  auto& owner = states_[owner_elem_idx];
  if (fire_exit && owner.current_slide_local >= 0) {
    frame_lists_.slide_exit.push_back(owner_elem_idx);
    fire_event(owner_elem_idx, event_hash::kOnSlideExit);
  }

  // Apply master slide (index 0) first, then target slide delta.
  if (list.size() > 1u) apply_slide_tracks(owner_elem_idx, list[0], /*capture_dynamic=*/false);
  const int global_idx = list[static_cast<size_t>(slide_local_idx)];
  apply_slide_tracks(owner_elem_idx, global_idx, /*capture_dynamic=*/true);

  owner.prev_slide_local = owner.current_slide_local;
  owner.current_slide_local = slide_local_idx;
  const auto& sl = asset_->bgf.slides[static_cast<size_t>(global_idx)];
  owner.clock.time_ms = 0.0f;
  owner.clock.duration_ms =
      static_cast<float>(sl.duration_ms > sl.start_ms ? (sl.duration_ms - sl.start_ms) : sl.duration_ms);
  owner.clock.flags = sl.flags;
  owner.clock.paused = false;
  owner.clock.reversed = false;
  owner.clock.cycles_completed = 0;
  owner.clock.completed = false;
  frame_lists_.slide_enter.push_back(owner_elem_idx);
  pending_audio_slide_enters_.push_back(owner_elem_idx);
  fire_event(owner_elem_idx, event_hash::kOnSlideEnter);
  return true;
}

bool AnarkSceneInstance::goto_slide_by_name(uint32_t owner_elem_idx, std::string_view slide_name) {
  if (owner_elem_idx >= owner_slides_.size() || !asset_) return false;
  const auto& list = owner_slides_[owner_elem_idx];
  for (size_t i = 0; i < list.size(); ++i) {
    const auto& sl = asset_->bgf.slides[static_cast<size_t>(list[i])];
    if (shift::core::iequals_ascii(sl.name, slide_name)) {
      return goto_slide(owner_elem_idx, static_cast<int>(i), /*fire_exit=*/true);
    }
  }
  return false;
}

bool AnarkSceneInstance::goto_next_slide(uint32_t owner_elem_idx, int step) {
  if (owner_elem_idx >= owner_slides_.size()) return false;
  const int count = static_cast<int>(owner_slides_[owner_elem_idx].size());
  if (count <= 1) return false;
  const int cur = std::max(1, states_[owner_elem_idx].current_slide_local);
  const int target = std::clamp(cur + step, 1, count - 1);
  if (target == states_[owner_elem_idx].current_slide_local) return false;
  return goto_slide(owner_elem_idx, target, /*fire_exit=*/true);
}

bool AnarkSceneInstance::goto_previous_slide(uint32_t owner_elem_idx, int step) {
  return goto_next_slide(owner_elem_idx, -step);
}

bool AnarkSceneInstance::back_slide(uint32_t owner_elem_idx) {
  if (owner_elem_idx >= states_.size()) return false;
  const int prev = states_[owner_elem_idx].prev_slide_local;
  return prev >= 1 && goto_slide(owner_elem_idx, prev, /*fire_exit=*/true);
}

void AnarkSceneInstance::fire_event(uint32_t owner_elem_idx, uint32_t evt_hash) {
  if (!asset_ || !asset_->has_bgf) return;
  for (const auto& lo : asset_->bgf.logic) {
    if (lo.owner_elem_idx != owner_elem_idx) continue;
    for (const auto& ev : lo.events) {
      if (ev.event_hash != evt_hash) continue;
      for (const auto& act : ev.actions) {
        cmd_queue_.push_back({act.target_elem_idx, act.command_hash, act.arg1, act.arg2, act.arg2_str});
      }
    }
  }
}

void AnarkSceneInstance::emit_audio_cue(std::string_view play_name, const Ui4AudioConfig* audio_cfg) {
  if (play_name.empty()) return;
  Ui4AudioEvent ev{};
  ev.scene_name = scene_name_;
  ev.play_name = std::string(play_name);
  if (audio_cfg) {
    if (const auto spec = audio_cfg->resolve(scene_name_, play_name)) {
      ev.fmod_group = spec->group;
      ev.fmod_cue = spec->cue;
      ev.is_looping = spec->is_looping;
      ev.duration_sec = spec->duration_sec;
    }
  }
  pending_audio_.push_back(std::move(ev));
}

void AnarkSceneInstance::process_command_queue(const Ui4AudioConfig* audio_cfg) {
  constexpr size_t kLoopGuard = 6700u;
  size_t executed = 0;
  size_t cursor = 0;
  while (cursor < cmd_queue_.size() && executed < kLoopGuard) {
    const QueuedCommand cmd = cmd_queue_[cursor++];
    ++executed;
    if (cmd.command_hash == cmd_hash::kSetProperty) {
      PropertyValue pv{};
      pv.attr_hash = cmd.arg1 & 0x07FFFFFFu;
      pv.type = static_cast<ValueType>((cmd.arg1 >> 27) & 0x7u);
      pv.is_custom = (cmd.arg1 >> 31) != 0u;
      pv.raw_u32 = cmd.arg2;
      pv.str_value = cmd.arg2_str;
      apply_property(cmd.target_elem, pv);
    } else if (cmd.command_hash == cmd_hash::kGotoSlide) {
      goto_slide(cmd.target_elem, static_cast<int>(cmd.arg1), true);
    } else if (cmd.command_hash == cmd_hash::kGotoSlideName) {
      if (cmd.target_elem < owner_slides_.size() && asset_) {
        for (size_t i = 0; i < owner_slides_[cmd.target_elem].size(); ++i) {
          const auto& sl = asset_->bgf.slides[static_cast<size_t>(owner_slides_[cmd.target_elem][i])];
          if (hash31(sl.name) == cmd.arg1 || attr_hash27(sl.name) == (cmd.arg1 & 0x07FFFFFFu)) {
            goto_slide(cmd.target_elem, static_cast<int>(i), true);
            break;
          }
        }
      }
    } else if (cmd.command_hash == cmd_hash::kGotoNextSlide) {
      goto_next_slide(cmd.target_elem, 1);
    } else if (cmd.command_hash == cmd_hash::kGotoPreviousSlide) {
      goto_previous_slide(cmd.target_elem, 1);
    } else if (cmd.command_hash == cmd_hash::kBackSlide) {
      back_slide(cmd.target_elem);
    } else if (cmd.command_hash == cmd_hash::kGotoTime && cmd.target_elem < states_.size()) {
      states_[cmd.target_elem].clock.time_ms = static_cast<float>(cmd.arg1);
    } else if (cmd.command_hash == cmd_hash::kPlay && cmd.target_elem < states_.size()) {
      states_[cmd.target_elem].clock.paused = false;
    } else if (cmd.command_hash == cmd_hash::kPause && cmd.target_elem < states_.size()) {
      states_[cmd.target_elem].clock.paused = true;
    } else if (cmd.command_hash == cmd_hash::kFireEvent) {
      fire_event(cmd.target_elem, cmd.arg1);
    }
  }
  cmd_queue_.clear();

  // Emit ui4audio cues for all slide transitions since the previous tick (including external move_focus / goto_slide).
  if (audio_cfg && asset_) {
    for (uint32_t owner : pending_audio_slide_enters_) {
      const std::string sname = current_slide_name(owner);
      if (!sname.empty() && audio_cfg->resolve(scene_name_, sname).has_value()) {
        emit_audio_cue(sname, audio_cfg);
      }
    }
  }
  pending_audio_slide_enters_.clear();
}

void AnarkSceneInstance::tick(float dt_sec, const Ui4AudioConfig* audio_cfg) {
  frame_lists_.clear();
  if (!asset_) return;
  const float dt_ms = std::max(0.0f, dt_sec * 1000.0f);

  // 1. Child auto-enter: inactive -> active elements owning slides auto-enter slide 1 (fireExit = false).
  for (size_t i = 0; i < states_.size(); ++i) {
    auto& st = states_[i];
    if (st.active && !st.ever_activated) {
      st.ever_activated = true;
      frame_lists_.activation.push_back(static_cast<uint32_t>(i));
      if (st.owns_slides && st.current_slide_local < 0) {
        const int initial_idx = (owner_slides_[i].size() > 1u) ? 1 : 0;
        goto_slide(static_cast<uint32_t>(i), initial_idx, /*fire_exit=*/false);
      }
    }
  }

  // 2. Advance active slide clocks, evaluate active slide curves, and queue finite completion.
  for (size_t i = 0; i < states_.size(); ++i) {
    auto& st = states_[i];
    if (!st.active || !st.owns_slides || st.current_slide_local < 0) continue;
    const bool finished = st.clock.advance(dt_ms);
    const int global_idx = owner_slides_[i][static_cast<size_t>(st.current_slide_local)];
    const auto& sl = asset_->bgf.slides[static_cast<size_t>(global_idx)];
    for (const auto& tr : sl.tracks) {
      for (const auto& ref : tr.refs) {
        if (ref.ref_type == 0u && ref.enabled && ref.ref_index < live_curves_.size()) {
          const auto& curve = live_curves_[ref.ref_index];
          if (curve.enabled && curve.element_index < states_.size()) {
            const float local_t = st.clock.time_ms - static_cast<float>(states_[curve.element_index].time_offset_ms);
            apply_numeric_attr(curve.element_index, curve.attr_hash, evaluate_curve_v4(curve, local_t));
          }
        }
      }
    }
    if (finished && (st.auto_advance_on_end || st.clock.should_play_through())) {
      cmd_queue_.push_back({static_cast<uint32_t>(i), cmd_hash::kGotoNextSlide, 0u, 0u, {}});
    }
  }

  // 3. Process queued commands & slide-enter audio cues.
  process_command_queue(audio_cfg);
}

bool AnarkSceneInstance::is_element_time_active(uint32_t elem_idx) const {
  if (elem_idx >= states_.size()) return false;
  const auto& st = states_[elem_idx];
  if (!st.active || !st.eyeball) return false;
  if (!asset_ || !asset_->has_bgf) return true;

  // Walk parent chain to find nearest owning slide clock for start/end time window checks.
  int32_t p = asset_->bgf.elements[elem_idx].parent_index;
  while (p >= 0 && static_cast<size_t>(p) < states_.size()) {
    if (states_[static_cast<size_t>(p)].owns_slides && states_[static_cast<size_t>(p)].current_slide_local >= 0) {
      const float t = states_[static_cast<size_t>(p)].clock.time_ms - static_cast<float>(st.time_offset_ms);
      if (t < static_cast<float>(st.start_time_ms)) return false;
      if (st.end_time_ms >= 0 && t > static_cast<float>(st.end_time_ms)) return false;
      break;
    }
    p = asset_->bgf.elements[static_cast<size_t>(p)].parent_index;
  }
  return true;
}

std::string AnarkSceneInstance::current_slide_name(uint32_t owner_elem_idx) const {
  if (!asset_ || owner_elem_idx >= owner_slides_.size()) return {};
  const int local = states_[owner_elem_idx].current_slide_local;
  if (local < 0 || static_cast<size_t>(local) >= owner_slides_[owner_elem_idx].size()) return {};
  return asset_->bgf.slides[static_cast<size_t>(owner_slides_[owner_elem_idx][static_cast<size_t>(local)])].name;
}

bool AnarkSceneInstance::is_slide_finished(uint32_t owner_elem_idx) const {
  if (owner_elem_idx >= states_.size()) return true;
  const auto& c = states_[owner_elem_idx].clock;
  return c.duration_ms <= 0.0f || c.time_ms >= c.duration_ms;
}

float AnarkSceneInstance::read_float_attr(std::string_view attr_name, float fallback) const {
  if (!asset_ || !asset_->has_bgf) return fallback;
  const uint32_t h = attr_hash27(attr_name);
  for (const auto& el : asset_->bgf.elements) {
    for (const auto& pv : el.properties) {
      if (pv.attr_hash == h) return pv.as_number();
    }
  }
  return fallback;
}

ElementRuntimeState* AnarkSceneInstance::mutable_element(uint32_t elem_idx) {
  return elem_idx < states_.size() ? &states_[elem_idx] : nullptr;
}

const ElementRuntimeState* AnarkSceneInstance::element(uint32_t elem_idx) const {
  return elem_idx < states_.size() ? &states_[elem_idx] : nullptr;
}

std::vector<Ui4AudioEvent> AnarkSceneInstance::drain_audio_events() {
  std::vector<Ui4AudioEvent> out;
  out.swap(pending_audio_);
  return out;
}

}  // namespace shift::ui::v4
