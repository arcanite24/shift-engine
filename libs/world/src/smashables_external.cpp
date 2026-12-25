// Guest-authoritative Havok smashable rigid-body sync into SmashableWorld's .rmb.bin debris mesh builder.
#include "world/smashables_external.h"

#include <algorithm>
#include <cmath>

#include "world/smashables.h"

namespace world {

void SmashableWorld::sync_external_bodies(std::span<const ExternalSmashBody> bodies, std::vector<SmashEvent>& events) {
  dynamic_bodies_.clear();
  dynamic_bodies_.reserve(bodies.size());

  bool hidden_changed = false;
  for (const auto& ext : bodies) {
    const PropPhysicsDef* def = nullptr;
    int32_t member = ext.render_model_member;
    if (ext.global_index >= 0 && ext.child_index >= 0) {
      const uint32_t packed = (uint32_t(ext.global_index) << 16) | (uint32_t(ext.child_index) & 0xFFFFu);
      def = defs_.resolve_packed(packed);
      if (member < 0 && static_cast<size_t>(ext.global_index) < defs_.child_render_models.size()) {
        const auto& row = defs_.child_render_models[static_cast<size_t>(ext.global_index)];
        if (static_cast<size_t>(ext.child_index) < row.size() && row[static_cast<size_t>(ext.child_index)] >= 0) {
          member = row[static_cast<size_t>(ext.child_index)];
        }
      }
    }
    if (!def && ext.global_index >= 0 && static_cast<size_t>(ext.global_index) < defs_.global_to_list.size()) {
      const uint16_t li = defs_.global_to_list[static_cast<size_t>(ext.global_index)];
      if (li < defs_.definitions.size()) def = &defs_.definitions[li];
    }

    int32_t surf_idx = ext.surface_type_index;
    int8_t obj_type = def ? def->object_type_index : int8_t(-1);
    std::string stem = "prop";
    std::array<float, 3> half_ext{0.35f, 0.55f, 0.14f};
    std::array<float, 3> mesh_off{};
    float hide_r = std::clamp(ext.hide_radius, 0.8f, 4.5f);

    if (def) {
      if (surf_idx < 0) surf_idx = def->surface_type_index;
      if (member < 0 && def->legacy_render_model_index >= 0) member = def->legacy_render_model_index;
      half_ext = {std::max(0.08f, def->half_extents[0]), std::max(0.08f, def->half_extents[1]),
                  std::max(0.05f, def->half_extents[2])};
      mesh_off = def->graphics_offset;
    }

    // Match nearest static placed prop near origin_pos to inherit intact .rmb.bin member & mark broken.
    const PlacedProp* best_pp = nullptr;
    PlacedProp* best_pp_mut = nullptr;
    float best_d2 = 16.0f;
    for (int dz = -1; dz <= 1; ++dz) {
      for (int dx = -1; dx <= 1; ++dx) {
        const auto git =
            grid_.find(cell_key(ext.origin_pos[0] + float(dx) * 25.0f, ext.origin_pos[2] + float(dz) * 25.0f));
        if (git == grid_.end()) continue;
        for (uint32_t pi : git->second) {
          if (pi >= props_.size()) continue;
          auto& pp = props_[pi];
          const float px = pp.place.pos[0] - ext.origin_pos[0];
          const float py = pp.place.pos[1] - ext.origin_pos[1];
          const float pz = pp.place.pos[2] - ext.origin_pos[2];
          const float d2 = px * px + py * py + pz * pz;
          if (d2 < best_d2) {
            best_d2 = d2;
            best_pp = &pp;
            best_pp_mut = &pp;
          }
        }
      }
    }
    if (best_pp) {
      if (!best_pp->place.stem.empty()) stem = best_pp->place.stem;
      if (member < 0 && best_pp->intact_member >= 0) member = best_pp->intact_member;
      if (!def && best_pp->def) {
        def = best_pp->def;
        if (surf_idx < 0) surf_idx = def->surface_type_index;
        obj_type = def->object_type_index;
        half_ext = {std::max(0.08f, def->half_extents[0]), std::max(0.08f, def->half_extents[1]),
                    std::max(0.05f, def->half_extents[2])};
        mesh_off = def->graphics_offset;
      }
      hide_r = std::max(hide_r, hide_radius_for(*best_pp));
      if (best_pp_mut && !best_pp_mut->broken) {
        best_pp_mut->broken = true;
        hidden_changed = true;
      }
    }

    DynamicBody db{};
    db.pos = ext.pos;
    db.rot = ext.rot;
    db.half_extents = half_ext;
    db.mesh_offset = mesh_off;
    db.render_model_member = member;
    db.surface_type_index = surf_idx;
    db.object_type_index = obj_type;
    db.prop_stem = stem;
    db.colour = colour_for_prop(surf_idx, obj_type, stem);
    db.mass_kg = def ? std::max(1.0f, def->mass_kg()) : 10.0f;
    db.persistent_event_prop = ext.is_persistent;
    db.external_authoritative = true;
    dynamic_bodies_.push_back(std::move(db));

    if (ext.newly_broken) {
      if (ext.is_persistent) {
        record_hidden_prop(ext.origin_pos, hide_r);
      } else {
        hidden_changed = true;
      }
      SmashEvent ev{};
      ev.pos = ext.origin_pos;
      ev.impact_pos = ext.pos;
      ev.hide_radius = hide_r;
      ev.impulse_vel = {0.0f, 3.0f, 0.0f};
      ev.closing_speed_mps = 16.0f;
      ev.surface_type_index = surf_idx;
      ev.object_type_index = ext.is_persistent ? int8_t(1) : obj_type;
      ev.global_index = ext.global_index;
      ev.prop_stem = stem;
      ev.debris_spawned = 1;
      events.push_back(std::move(ev));
    }
  }
  if (hidden_changed) rebuild_broken_positions();
}

}  // namespace world
